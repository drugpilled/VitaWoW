#include "socket.hpp"
#include "../common/identity_sanitize.h"

#include <atomic>
#include <mutex>
#if !defined(__vita__) && !defined(__3DS__)
#include <thread>
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
typedef SOCKET sock_t;
#define W3N_WOULDBLOCK(e) ((e) == WSAEWOULDBLOCK)
#define W3N_TRANSIENT(e) ((e) == WSAEINTR || (e) == WSAENOBUFS)
static int lastErr() { return WSAGetLastError(); }
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
typedef int sock_t;
#define W3N_WOULDBLOCK(e) ((e) == EAGAIN || (e) == EWOULDBLOCK)
#define W3N_TRANSIENT(e) ((e) == EINTR || (e) == ENOBUFS || (e) == ENOMEM)   // 6.66: the 3DS socket service runs out of buffers under load
static int lastErr() { return errno; }
#endif

#if defined(__3DS__)
#include <3ds.h>
#include <malloc.h>
#elif defined(__vita__)
// PS Vita (VitaSDK): newlib maps the BSD socket calls onto SceNet and initialises SceNet / SceNetCtl itself on the
// first socket call (_vita_net_init). We only make sure the NET system module is loaded and ask NetCtl whether the
// Wi-Fi is actually connected, so a missing connection gives a clear error instead of a resolver failure.
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/net/net.h>
#include <psp2/net/netctl.h>
#include <psp2/sysmodule.h>
#endif

namespace w3n {


static bool g_netUp = false;
#if defined(__3DS__)
static u32* g_socBuf = nullptr;
// 5.35d: Wi-Fi only for us while the game runs. The system otherwise keeps scanning for StreetPass and lets SpotPass /
// friends / eShop daemons use the radio in the background: latency spikes of tens to hundreds of ms. As ftpd does
// (exclusive infrastructure state, locked), plus the background daemons suspended; all undone in netShutdown.
static bool g_ndmUp = false, g_ndmLocked = false, g_ndmSuspended = false;
#endif

bool netRadioExclusive() {
#if defined(__3DS__)
    return g_ndmLocked;
#else
    return false;
#endif
}

bool netInit() {
    if (g_netUp) return true;
#if defined(_WIN32)
    WSADATA wsa;
    g_netUp = WSAStartup(MAKEWORD(2, 2), &wsa) == 0;
#elif defined(__3DS__)
    const u32 kSocBufSize = 0x100000;   // 1 MB, must be 0x1000-aligned
    g_socBuf = (u32*)memalign(0x1000, kSocBufSize);
    if (g_socBuf && R_SUCCEEDED(socInit(g_socBuf, kSocBufSize))) g_netUp = true;
    else { free(g_socBuf); g_socBuf = nullptr; }
    if (g_netUp && R_SUCCEEDED(ndmuInit())) {
        g_ndmUp = true;
        if (R_SUCCEEDED(NDMU_EnterExclusiveState(NDM_EXCLUSIVE_STATE_INFRASTRUCTURE))) {
            if (R_SUCCEEDED(NDMU_LockState())) g_ndmLocked = true;
            else NDMU_LeaveExclusiveState();
        }
        g_ndmSuspended = R_SUCCEEDED(NDMU_SuspendDaemons(NDM_DAEMON_MASK_ALL));
    }
#elif defined(__vita__)
    if (sceSysmoduleIsLoaded(SCE_SYSMODULE_NET) != SCE_SYSMODULE_LOADED &&
        sceSysmoduleLoadModule(SCE_SYSMODULE_NET) < 0)
        return false;
    // A throwaway socket runs newlib's lazy SceNet / SceNetCtl initialisation now rather than inside connect().
    int probe = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (probe >= 0) ::close(probe);
    int state = 0;
    g_netUp = probe >= 0 && sceNetCtlInetGetState(&state) >= 0 && state == SCE_NETCTL_STATE_CONNECTED;
#else
    g_netUp = true;
#endif
    return g_netUp;
}

void netShutdown() {
    if (!g_netUp) return;
#if defined(_WIN32)
    WSACleanup();
#elif defined(__3DS__)
    if (g_ndmUp) {
        if (g_ndmSuspended) NDMU_ResumeDaemons(NDM_DAEMON_MASK_ALL);
        if (g_ndmLocked) { NDMU_UnlockState(); NDMU_LeaveExclusiveState(); }
        ndmuExit();
        g_ndmUp = g_ndmLocked = g_ndmSuspended = false;
    }
    socExit();
    free(g_socBuf);
    g_socBuf = nullptr;
#endif
    g_netUp = false;
}

static void closeSock(sock_t s) {
#if defined(_WIN32)
    closesocket(s);
#else
    ::close(s);
#endif
}

// A name lookup in flight. The resolver thread only ever touches this shared state, so
// close() can abandon it (cancelled, result discarded) without waiting for a hostile or
// broken name to time out in getaddrinfo.
struct TcpSocket::ResolveState {
    using Endpoint = TcpSocket::Endpoint;
    std::atomic<bool> done{false};
    std::atomic<bool> cancelled{false};
    std::mutex m;
    bool ok = false;
    std::vector<TcpSocket::Endpoint> endpoints;
    std::string error;
};

namespace {
// Resolve one host name to its TCP endpoints. Runs on the resolver thread where
// there is one; on Vita/3DS (no worker thread here, see socket.hpp) it runs inline.
template <typename State>
void resolveName(const std::string& host, uint16_t port, State& st) {
    char portStr[8];
    snprintf(portStr, sizeof portStr, "%u", port);
    addrinfo hints{};
#if defined(__vita__) || defined(__3DS__)
    hints.ai_family = AF_INET;   // those socket stacks are IPv4-only
#else
    hints.ai_family = AF_UNSPEC;
#endif
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* res = nullptr;
    const int gai = getaddrinfo(host.c_str(), portStr, &hints, &res);
    std::lock_guard<std::mutex> g(st.m);
    // Every distinct endpoint, in resolver order: a name that answers IPv6 first for
    // an IPv4-only realm (or the reverse) still connects on the next one.
    for (addrinfo* ai = res; ai && st.endpoints.size() < 8; ai = ai->ai_next) {
        if (!ai->ai_addr || ai->ai_addrlen > 128) continue;
        typename State::Endpoint ep;
        ep.family = ai->ai_family;
        ep.addrLen = (size_t)ai->ai_addrlen;
        std::memcpy(ep.addr, ai->ai_addr, ep.addrLen);
        bool dup = false;
        for (const auto& have : st.endpoints)
            dup |= have.family == ep.family && have.addrLen == ep.addrLen &&
                   std::memcmp(have.addr, ep.addr, ep.addrLen) == 0;
        if (!dup) st.endpoints.push_back(ep);
    }
    if (gai != 0 || st.endpoints.empty()) st.error = "cannot resolve " + host;
    else st.ok = true;
    if (res) freeaddrinfo(res);
    st.done = true;
}
}  // namespace

bool TcpSocket::startConnect(int family, const unsigned char* addr, size_t addrLen, std::string& err) {
    sock_t s = ::socket(family, SOCK_STREAM, IPPROTO_TCP);
    if ((long long)s < 0
#if defined(_WIN32)
        || s == INVALID_SOCKET
#endif
    ) {
        err = "socket() failed";
        return false;
    }
#if defined(_WIN32)
    u_long nb = 1;
    ioctlsocket(s, FIONBIO, &nb);
#elif defined(__vita__)
    // newlib's fcntl() does not reach SceNet sockets; SO_NONBLOCK maps onto SCE_NET_SO_NBIO.
    int one = 1;
    setsockopt(s, SOL_SOCKET, SO_NONBLOCK, (const char*)&one, sizeof one);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    if (addrLen > sizeof addr_) { closeSock(s); err = "bad address"; return false; }
    std::memcpy(addr_, addr, addrLen);
    addrLen_ = addrLen;
    if (::connect(s, (const sockaddr*)addr_, (int)addrLen_) == 0) {
        connected_ = true;
    } else {
        const int e = lastErr();
#if defined(_WIN32)
        const bool pending = e == WSAEWOULDBLOCK || e == WSAEINPROGRESS;
#else
        const bool pending = e == EINPROGRESS || e == EWOULDBLOCK || e == EAGAIN || e == EALREADY;
#endif
        if (!pending) {
            char buf[320];
            snprintf(buf, sizeof buf, "cannot connect to %s (error %d)", target_.c_str(), e);
            err = buf;
            closeSock(s);
            return false;
        }
        connected_ = false;
    }
    fd_ = (long long)s;
    if (connected_) {
        int one = 1;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
    }
    return true;
}

int TcpSocket::tryPending(std::string& err) {
    while (!pending_.empty()) {
        const Endpoint ep = pending_.front();
        pending_.erase(pending_.begin());
        if (startConnect(ep.family, ep.addr, ep.addrLen, err)) return connected_ ? 1 : 0;
        // refused at once: fall through to the next endpoint, if there is one
    }
    return -1;
}

bool TcpSocket::beginConnect(const std::string& host, uint16_t port, std::string& err) {
    close();
    if (!netInit()) { err = "network init failed (is Wi-Fi on?)"; return false; }
    target_ = (host.find(':') != std::string::npos ? "[" + host + "]" : host) + ":" + std::to_string(port);
    // A numeric address needs no lookup and connects at once.
    sockaddr_in sa{};
    sa.sin_family = AF_INET;
    sa.sin_port = htons(port);
    if (inet_pton(AF_INET, host.c_str(), &sa.sin_addr) == 1)
        return startConnect(AF_INET, (const unsigned char*)&sa, sizeof sa, err);
    if (host.find(':') != std::string::npos) {   // an IPv6 literal
#if defined(__vita__) || defined(__3DS__)
        err = "IPv6 addresses are not supported on this device";
        return false;
#else
        sockaddr_in6 sa6{};
        sa6.sin6_family = AF_INET6;
        sa6.sin6_port = htons(port);
        if (inet_pton(AF_INET6, host.c_str(), &sa6.sin6_addr) != 1) { err = "bad address " + host; return false; }
        return startConnect(AF_INET6, (const unsigned char*)&sa6, sizeof sa6, err);
#endif
    }
    // A name: resolve it without blocking the caller where a worker thread is safe.
    auto st = std::make_shared<ResolveState>();
#if defined(__vita__) || defined(__3DS__)
    resolveName(host, port, *st);
    if (!st->ok) { err = st->error; return false; }
    pending_ = st->endpoints;
    return tryPending(err) >= 0;
#else
    resolve_ = st;
    try {
        std::thread([st, host, port] { resolveName(host, port, *st); }).detach();
    } catch (...) {
        resolve_.reset();
        resolveName(host, port, *st);   // no thread to be had: the old inline lookup
        if (!st->ok) { err = st->error; return false; }
        pending_ = st->endpoints;
        return tryPending(err) >= 0;
    }
    return true;
#endif
}

int TcpSocket::pollConnect(std::string& err) {
    if (resolve_) {   // the name lookup: still running, failed, or ready to connect
        if (!resolve_->done) return 0;
        auto st = resolve_;
        resolve_.reset();
        {
            std::lock_guard<std::mutex> g(st->m);
            if (!st->ok) { err = st->error; return -1; }
            pending_ = st->endpoints;
        }
        return tryPending(err);
    }
    if (fd_ < 0) { if (err.empty()) err = "not connected"; return -1; }
    if (connected_) return 1;
    const sock_t s = (sock_t)fd_;
    int soErr = 0;
#if defined(__3DS__) || defined(W3N_CONNECT_RETRY)   // (W3N_CONNECT_RETRY: the same path on the PC, for connect_test)
    // 6.55b: the 3DS's poll() says "writable" while the connect is still under way and SO_ERROR then holds the system's own
    // code for "in progress" (-26: the first build failed every login with "error -26"). As ftpd does: connect() again tells
    // the state - EISCONN connected, EINPROGRESS / EALREADY still waiting, anything else the error.
    if (::connect(s, (const sockaddr*)addr_, (int)addrLen_) == 0) soErr = 0;
    else {
        const int e = errno;
        if (e == EISCONN) soErr = 0;
        else if (e == EINPROGRESS || e == EALREADY || e == EAGAIN || e == EWOULDBLOCK || e == EINTR) return 0;
        else soErr = e;
    }
    if (soErr != 0 && soErr != ECONNREFUSED && soErr != ETIMEDOUT && soErr != EHOSTUNREACH && soErr != ENETUNREACH &&
        soErr != ENETDOWN && soErr != ECONNRESET) {
        // an answer this code does not expect from the system: once more the way 0.3.x connected (blocking), not a failed login
        const int first = soErr;
        std::vector<Endpoint> rest;
        rest.swap(pending_);
        close();
        pending_.swap(rest);
        sock_t b = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if ((long long)b >= 0 && ::connect(b, (const sockaddr*)addr_, (int)addrLen_) == 0) {
            fcntl(b, F_SETFL, fcntl(b, F_GETFL, 0) | O_NONBLOCK);
            fd_ = (long long)b;
            connected_ = true;
            int one = 1;
            setsockopt(b, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
            return 1;
        }
        const int e2 = errno;
        if ((long long)b >= 0) closeSock(b);
        char buf[128];
        snprintf(buf, sizeof buf, "cannot connect to %s (error %d, then %d)", target_.c_str(), first, e2);
        err = buf;
        if (!pending_.empty()) return tryPending(err);
        return -1;
    }
#else
    bool ready = false, failed = false;
#if defined(_WIN32)
    fd_set wr, ex;
    FD_ZERO(&wr); FD_ZERO(&ex);
    FD_SET(s, &wr); FD_SET(s, &ex);
    timeval tv{0, 0};
    const int n = ::select(0, nullptr, &wr, &ex, &tv);
    if (n > 0) { ready = FD_ISSET(s, &wr) != 0; failed = FD_ISSET(s, &ex) != 0; }
    else if (n < 0) failed = true;
#else
    pollfd p{};
    p.fd = s;
    p.events = POLLOUT;
    const int n = ::poll(&p, 1, 0);
    if (n > 0) { ready = (p.revents & POLLOUT) != 0; failed = (p.revents & (POLLERR | POLLHUP | POLLNVAL)) != 0; }
    else if (n < 0) failed = true;
#endif
    if (!ready && !failed) return 0;
    socklen_t len = sizeof soErr;
    if (getsockopt(s, SOL_SOCKET, SO_ERROR, (char*)&soErr, &len) != 0) soErr = failed ? -1 : 0;
#if defined(_WIN32)
    if (soErr == WSAEWOULDBLOCK || soErr == WSAEINPROGRESS || soErr == WSAEALREADY) return 0;   // (still under way)
#else
    if (soErr == EINPROGRESS || soErr == EALREADY) return 0;
#endif
    if (failed && soErr == 0) soErr = -1;
#endif
    if (soErr != 0) {
        char buf[320];
        snprintf(buf, sizeof buf, "cannot connect to %s (error %d)", target_.c_str(), soErr);
        err = buf;
        const sock_t fd = (sock_t)fd_;
        fd_ = -1;
        connected_ = false;
        closeSock(fd);
        if (!pending_.empty()) return tryPending(err);   // the name had another endpoint
        return -1;
    }
    connected_ = true;
    int one = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
    return 1;
}

bool TcpSocket::connect(const std::string& host, uint16_t port, std::string& err, int timeoutMs) {
    if (!beginConnect(host, port, err)) return false;
    const uint64_t until = nowMs() + (uint64_t)timeoutMs;
    for (;;) {
        const int r = pollConnect(err);
        if (r > 0) return true;
        if (r < 0) return false;
        if (nowMs() > until) {
            err = "cannot connect to " + target_ + " (no answer)";
            close();
            return false;
        }
        sleepMs(5);
    }
}

void TcpSocket::close() {
    if (resolve_) { resolve_->cancelled = true; resolve_.reset(); }
    pending_.clear();
    outBuf_.clear();
    outOff_ = 0;
    if (fd_ < 0) { connected_ = false; return; }
#if defined(_WIN32)
    closesocket((sock_t)fd_);
#else
    ::close((sock_t)fd_);
#endif
    fd_ = -1;
    connected_ = false;
}

// S3-A11: outbound queue cap. Client packets are small (the world header's
// size field caps one at 64 KiB); 256 KiB of backlog already means the peer
// stopped reading, so the connection is dropped instead of growing or
// freezing the frame in a busy-wait.
static const size_t kMaxQueuedSend = 256 * 1024;

bool TcpSocket::sendAll(const void* data, size_t len) {
    if (fd_ < 0) return false;
    if (len > kMaxQueuedSend || pendingSendBytes() + len > kMaxQueuedSend) {
        reason_ = "the server stopped reading (send queue full)";
        close();
        return false;
    }
    if (outOff_ == outBuf_.size()) { outBuf_.clear(); outOff_ = 0; }
    const unsigned char* p = (const unsigned char*)data;
    outBuf_.insert(outBuf_.end(), p, p + len);
    return flushSend();
}

bool TcpSocket::flushSend(size_t budget) {
    size_t sent = 0;
    while (pendingSendBytes() > 0 && sent < budget) {
        if (fd_ < 0) return false;
        const size_t want = std::min({pendingSendBytes(), budget - sent, (size_t)65536});
#if defined(MSG_NOSIGNAL) && !defined(__vita__) && !defined(__3DS__) && !defined(_WIN32)
        const int n = (int)::send((sock_t)fd_, outBuf_.data() + outOff_, (int)want, MSG_NOSIGNAL);
#else
        const int n = (int)::send((sock_t)fd_, (const char*)outBuf_.data() + outOff_, (int)want, 0);
#endif
        if (n > 0) { outOff_ += (size_t)n; sent += (size_t)n; continue; }
        const int e = n < 0 ? lastErr() : 0;
        if (n < 0 && W3N_WOULDBLOCK(e)) break;             // kernel buffer full: keep the rest queued
        if (n < 0 && W3N_TRANSIENT(e)) { ++transient_; break; }   // try again next frame
        reason_ = n < 0 ? "send error " + std::to_string(e) : "send returned 0";
        close();
        return false;
    }
    if (outOff_ == outBuf_.size()) { outBuf_.clear(); outOff_ = 0; }
    else if (outOff_ >= 65536 && outOff_ * 2 >= outBuf_.size()) {
        outBuf_.erase(outBuf_.begin(), outBuf_.begin() + (long)outOff_);
        outOff_ = 0;
    }
    return fd_ >= 0;
}

int TcpSocket::recvSome(void* buf, size_t max) {
    if (fd_ < 0) return -1;
    int n = (int)::recv((sock_t)fd_, (char*)buf, (int)max, 0);
    if (n > 0) return n;
    const int e = n < 0 ? lastErr() : 0;
    if (n < 0 && W3N_WOULDBLOCK(e)) return 0;
    if (n < 0 && W3N_TRANSIENT(e)) { ++transient_; return 0; }   // 6.66: try again next frame
    reason_ = n < 0 ? "receive error " + std::to_string(e) : "the server closed the connection";
    close();   // n == 0: orderly shutdown by the peer
    return -1;
}

bool splitHostPort(const std::string& in, uint16_t defPort, std::string& host, uint16_t& port) {
    return identity::parseHostPort(in, defPort, host, port);
}

uint64_t nowMs() {
#if defined(__3DS__)
    return osGetTime();
#elif defined(__vita__)
    return (uint64_t)sceKernelGetProcessTimeWide() / 1000;   // microseconds since process start
#elif defined(_WIN32)
    return GetTickCount64();
#else
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

void sleepMs(int ms) {
#if defined(__3DS__)
    svcSleepThread((s64)ms * 1000000);
#elif defined(__vita__)
    sceKernelDelayThread((SceUInt)ms * 1000);
#elif defined(_WIN32)
    Sleep(ms);
#else
    usleep(ms * 1000);
#endif
}

}  // namespace w3n
