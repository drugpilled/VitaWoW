// socket.hpp — minimal TCP client socket (Windows / POSIX / 3DS libctru).
// 6.55: beginConnect() starts the connect without waiting (the socket is non-blocking from the start) and pollConnect() is
// asked each frame - the login screen keeps drawing and can be cancelled while the server does not answer (a blocking connect
// waited for the system's own timeout: minutes on the 3DS, a black screen). connect() is the blocking form, for the tools.
// A host name is resolved on a worker thread where the platform allows one (not Vita/3DS, whose
// thread history is in offline_save.cpp): a hostile or broken name cannot hang the login screen,
// and pollConnect()/close() stay in charge of the deadline and cancellation.
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace w3n {

bool netInit();       // WSAStartup / socInit (3DS); safe to call repeatedly
void netShutdown();
bool netRadioExclusive();   // 3DS: the Wi-Fi is ours alone (no StreetPass scans / SpotPass), see netInit

class TcpSocket {
public:
    TcpSocket() = default;
    ~TcpSocket() { close(); }
    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;

    bool connect(const std::string& host, uint16_t port, std::string& err, int timeoutMs = 15000);
    // Starts resolving the name (a numeric address needs no lookup) and then the connect.
    // false: failed already (err). A name that does not resolve fails in pollConnect().
    bool beginConnect(const std::string& host, uint16_t port, std::string& err);
    // 1 connected, 0 still waiting, -1 failed (err; the socket closed). The caller keeps the time.
    int pollConnect(std::string& err);
    bool connecting() const { return resolve_ != nullptr || (fd_ >= 0 && !connected_); }
    void close();
    bool isOpen() const { return fd_ >= 0; }
    // Queues the bytes for sending and tries to flush at once; never waits.
    // A full send buffer keeps the rest in a capped outbound queue that
    // flushSend() drains a bounded amount at a time, so a stalled peer
    // cannot freeze the frame (S3-A11). false = connection lost (including
    // a queue that overflowed its cap: the peer is not reading).
    bool sendAll(const void* data, size_t len);
    // Sends up to 'budget' queued bytes without waiting. false = lost.
    bool flushSend(size_t budget = 65536);
    size_t pendingSendBytes() const { return outBuf_.size() - outOff_; }
    // >0 bytes read, 0 nothing available, -1 closed / error.
    int recvSome(void* buf, size_t max);
    // 6.66: why the last close() happened ("recv errno 104", "peer closed", "send errno 32"), and how many transient errors were ridden out
    const std::string& closeReason() const { return reason_; }
    unsigned transientErrors() const { return transient_; }

private:
    struct ResolveState;   // defined in socket.cpp; shared with the resolver thread
    struct Endpoint { int family = 0; unsigned char addr[128] = {}; size_t addrLen = 0; };
    bool startConnect(int family, const unsigned char* addr, size_t addrLen, std::string& err);
    int tryPending(std::string& err);   // start the next resolved endpoint, if any is left
    long long fd_ = -1;
    bool connected_ = false;
    unsigned char addr_[128] = {};   // the sockaddr being connected to (6.55b: the 3DS asks connect() again for the state)
    size_t addrLen_ = 0;
    std::shared_ptr<ResolveState> resolve_;   // a name lookup still running (or just finished)
    std::vector<Endpoint> pending_;   // further resolved endpoints, tried in order on failure
    std::string reason_;
    unsigned transient_ = 0;
    std::vector<unsigned char> outBuf_;   // outbound queue (S3-A11), capped in socket.cpp
    size_t outOff_ = 0;                   // bytes of outBuf_ already sent
    std::string target_;   // "host:port", for the messages
};

// "host", "host:port", "[ipv6]", "[ipv6]:port" or a bare IPv6 address -> parts (host without
// brackets). Strict (common/identity_sanitize.h): trailing junk, whitespace, userinfo/path
// characters and out-of-range ports are refused, never half-parsed into another endpoint.
bool splitHostPort(const std::string& in, uint16_t defPort, std::string& host, uint16_t& port);
uint64_t nowMs();     // monotonic milliseconds
void sleepMs(int ms);

}  // namespace w3n
