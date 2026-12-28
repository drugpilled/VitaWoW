// identity_test.cpp — hostile-server identity boundary (audit rows S3-B01, S4-C01,
// S6-A02, S3-B02, S6-A06, S6-B09, S6-B10): server-supplied realm/character names and
// addresses are sanitized, capped and validated at ingest, login.cfg cannot be
// injected into, export names stay in their folder, SRP only runs in the stock
// group, and address parsing refuses malformed endpoints instead of half-parsing
// them into different ones.
#include "../../common/identity_sanitize.h"
#include "../../common/save_paths.h"
#include "../../game/source/char_key.hpp"
#include "../crypto.hpp"
#include "../socket.hpp"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

using namespace w3n;
static int g_fail = 0, g_count = 0;
#define CHECK(c, ...) do { ++g_count; if (!(c)) { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static bool hasControl(const std::string& s) {
    for (unsigned char c : s)
        if (c < 0x20 || c == 0x7F) return true;
    return false;
}

// One listening loopback socket; returns fd and fills the chosen port.
static int listenOn(int family, uint16_t& port) {
    int fd = ::socket(family, SOCK_STREAM, 0);
    if (fd < 0) return -1;
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (family == AF_INET) {
        sockaddr_in sa{};
        sa.sin_family = AF_INET;
        sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::bind(fd, (sockaddr*)&sa, sizeof sa) != 0 || ::listen(fd, 4) != 0) { ::close(fd); return -1; }
        socklen_t n = sizeof sa;
        getsockname(fd, (sockaddr*)&sa, &n);
        port = ntohs(sa.sin_port);
    } else {
        sockaddr_in6 sa{};
        sa.sin6_family = AF_INET6;
        sa.sin6_addr = in6addr_loopback;
        if (::bind(fd, (sockaddr*)&sa, sizeof sa) != 0 || ::listen(fd, 4) != 0) { ::close(fd); return -1; }
        socklen_t n = sizeof sa;
        getsockname(fd, (sockaddr*)&sa, &n);
        port = ntohs(sa.sin6_port);
    }
    return fd;
}

static bool connectAndPoll(const std::string& host, uint16_t port, std::string& err) {
    TcpSocket s;
    if (!s.beginConnect(host, port, err)) return false;
    for (int i = 0; i < 2000; ++i) {
        const int r = s.pollConnect(err);
        if (r > 0) return s.isOpen() && !s.connecting();
        if (r < 0) return false;
        sleepMs(2);
    }
    err = "timed out in test";
    return false;
}

int main() {
    using namespace identity;

    // ---- display names: injection lines become one harmless line value
    CHECK(sanitizeDisplayName("Foo\nserver=evil.example", kMaxRealmNameBytes) == "Foo server=evil.example",
          "realm newline injection: %s", sanitizeDisplayName("Foo\nserver=evil.example", 64).c_str());
    CHECK(sanitizeDisplayName("Foo\r\naccount=evil", 64).find('\n') == std::string::npos, "CRLF injection");
    CHECK(sanitizeDisplayName(std::string("A\0B\tC\x7f""D", 7), 64) == "A B C D", "controls become spaces");
    CHECK(sanitizeDisplayName("  spaced   out  ", 64) == "spaced out", "trim/collapse");
    CHECK(!hasControl(sanitizeDisplayName("x\ny\rz\0w", 64)), "no controls survive");
    {   // length cap, UTF-8 boundary kept
        std::string longName(200, 'a');
        CHECK(sanitizeDisplayName(longName, kMaxRealmNameBytes).size() == kMaxRealmNameBytes, "realm cap");
        std::string utf8;
        for (int i = 0; i < 40; ++i) utf8 += "\xD0\x96";   // Cyrillic Zhe, 2 bytes each
        const std::string capped = sanitizeDisplayName(utf8, kMaxCharacterNameBytes);
        CHECK(capped.size() == kMaxCharacterNameBytes && ((unsigned char)capped.back() & 0xC0) == 0x80,
              "utf8 cap on boundary: %zu", capped.size());
        const std::string odd = sanitizeDisplayName(utf8, 47);
        CHECK(odd.size() == 46, "utf8 cap drops partial sequence: %zu", odd.size());
    }

    // ---- export names: one token, inside the folder
    CHECK(sanitizeTokenName("Victim\nmoney 999999", 48) == "Victim_money_999999", "export name line injection");
    CHECK(safeFileStem("../../etc/passwd") == "_.._etc_passwd" || safeFileStem("../../etc/passwd").find('/') == std::string::npos,
          "path escape stem: %s", safeFileStem("../../etc/passwd").c_str());
    CHECK(safeFileStem("..\\..\\evil").find('\\') == std::string::npos, "backslash stem");
    CHECK(safeFileStem("..").empty(), "dotdot stem refused");
    CHECK(safeFileStem("...").empty(), "dots stem refused");
    CHECK(safeFileStem("").empty(), "empty stem refused");
    CHECK(safeFileStem("CON") == "CON_", "windows device stem");
    CHECK(safeFileStem("Foo:Bar*Baz?") == "Foo_Bar_Baz_", "wildcard stem: %s", safeFileStem("Foo:Bar*Baz?").c_str());
    CHECK(safeFileStem("Normalname") == "Normalname", "ordinary stem unchanged");
    CHECK(safeFileStem(std::string(100, 'x')).size() == kMaxCharacterNameBytes, "stem cap");

    // ---- export index lines
    CHECK(savepaths::exportIndexEntrySafe("Normalname.wchar"), "index ordinary");
    CHECK(!savepaths::exportIndexEntrySafe("../evil.wchar"), "index dotdot");
    CHECK(!savepaths::exportIndexEntrySafe("sub/B.wchar"), "index slash");
    CHECK(!savepaths::exportIndexEntrySafe("sub\\B.wchar"), "index backslash");
    CHECK(!savepaths::exportIndexEntrySafe("C:evil.wchar"), "index colon");
    CHECK(!savepaths::exportIndexEntrySafe(".hidden.wchar"), "index leading dot");
    {
        size_t dropped = 0;
        auto entries = savepaths::exportIndexEntries("A.wchar\n../evil.wchar\nsub/B.wchar\nC\\D.wchar\n", &dropped);
        CHECK(entries.size() == 1 && dropped == 3, "index entries %zu dropped %zu", entries.size(), dropped);
    }

    // ---- account token
    CHECK(validAccount("PLAYER1"), "account ok");
    CHECK(!validAccount(""), "account empty");
    CHECK(!validAccount("has space"), "account space");
    CHECK(!validAccount("bad\naccount=evil"), "account newline");
    CHECK(!validAccount(std::string(65, 'a')), "account overlong wraps nothing");
    CHECK(validAccount(std::string(64, 'a')), "account at cap");

    // ---- host:port parsing (S6-B09)
    std::string host;
    uint16_t port = 0;
    auto parses = [&](const char* in, uint16_t def, const char* wantHost, uint16_t wantPort) {
        const bool ok = parseHostPort(in, def, host, port);
        CHECK(ok && host == wantHost && port == wantPort, "parse %s -> %s:%u", in, host.c_str(), port);
    };
    auto refuses = [&](const std::string& in) {
        CHECK(!parseHostPort(in, 3724, host, port), "refuse %s (got %s:%u)", in.c_str(), host.c_str(), port);
    };
    parses("play.example.com", 3724, "play.example.com", 3724);
    parses("play.example.com:3724", 3724, "play.example.com", 3724);
    parses("127.0.0.1:8085", 3724, "127.0.0.1", 8085);
    parses("[::1]:8085", 3724, "::1", 8085);
    parses("[2001:db8::1]", 8085, "2001:db8::1", 8085);
    parses("::1", 8085, "::1", 8085);                       // bare IPv6, not host ":" port 1
    parses("example.com.", 3724, "example.com.", 3724);     // fully-qualified trailing dot
    refuses("host:3724evil");                               // trailing junk after the port
    refuses("host:3724\nserver=evil");
    refuses("host:0");
    refuses("host:65536");
    refuses("host:-1");
    refuses("host:+3724");
    refuses("host:");
    refuses(":3724");
    refuses("");
    refuses("ho st:3724");
    refuses("user@host:3724");
    refuses("host/path:3724");
    refuses("999.1.1.1");
    refuses("2130706433");
    refuses("0x7f000001");
    refuses("010.0.0.1");
    refuses("[::1");
    refuses("[::1]junk");
    refuses("[not-an-ip]:3724");
    refuses("a..b.example");
    refuses("-bad.example");
    refuses(std::string(64, 'a') + ".example");             // label over 63
    {
        std::string canonical;
        CHECK(canonicalHostPort("Play.Example.COM", 8085, canonical) && canonical == "play.example.com:8085",
              "canonical host: %s", canonical.c_str());
        CHECK(canonicalHostPort("[::1]", 8085, canonical) && canonical == "[::1]:8085",
              "canonical v6: %s", canonical.c_str());
        CHECK(!canonicalHostPort("host:3724evil", 8085, canonical), "canonical refuses junk");
    }
    // splitHostPort is the same strict parser
    CHECK(splitHostPort("[::1]:3724", 8085, host, port) && host == "::1" && port == 3724, "split v6");
    CHECK(!splitHostPort("host:3724evil", 3724, host, port), "split trailing junk");

    // ---- char key stays a bounded file name
    {
        const std::string key = makeCharKey(false, std::string(200, 's'), std::string(64, 'r'),
                                            std::string(64, 'a'), std::string(48, 'n'), 1, 1);
        CHECK(key.size() <= 160 && key.find('/') == std::string::npos, "char key bounded: %zu", key.size());
        CHECK(makeCharKey(false, "play.example.com:3724", "Realm", "acct", "X", 5, 4) ==
                  "online_play_example_com_3724_realm_acct_x_r5c4",
              "ordinary char key unchanged");
    }

    // ---- SRP: stock group only (S6-A02)
    {
        const BigNum N = BigNum::fromHex("894B645E89E1535BBDAD5B8B290650530801B18EBFBF5E8FAB3C82872A3E9BB7");
        const BigNum g(7), k(3);
        Bytes salt(32, 0x2A), a(19, 0x11);
        // Server side: x from the same formula, v = g^x, B = k*v + g^b (mod N).
        Sha1 h;
        h.update(salt);
        h.update(sha1(std::string("ACCOUNT:PASSWORD")));
        const BigNum x = BigNum::fromLE(h.final());
        const BigNum v = BigNum::modPow(g, x, N);
        const BigNum b = BigNum::fromLE(Bytes(19, 0x07));
        const BigNum B = BigNum::mod(BigNum::add(BigNum::mul(k, v), BigNum::modPow(g, b, N)), N);
        SrpResult out;
        CHECK(srpCompute("ACCOUNT", "PASSWORD", B.toLE(32), g.toLE(), N.toLE(32), salt, a, out),
              "stock SRP accepted");
        CHECK(out.K.size() == 40 && out.M1.size() == 20 && out.A.size() == 32, "stock SRP sizes");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", B.toLE(32), BigNum(1).toLE(), N.toLE(32), salt, a, out),
              "g == 1 refused");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", B.toLE(32), BigNum(2).toLE(), N.toLE(32), salt, a, out),
              "non-stock g refused");
        const BigNum smallN = BigNum::fromHex("FFFFFFFFFFFFFFFF");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", Bytes(32, 3), g.toLE(), smallN.toLE(), salt, a, out),
              "tiny N refused");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", Bytes(32, 0), g.toLE(), N.toLE(32), salt, a, out),
              "B == 0 refused");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", N.toLE(32), g.toLE(), N.toLE(32), salt, a, out),
              "B == N refused");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", B.toLE(32), g.toLE(), N.toLE(32), Bytes(16, 1), a, out),
              "short salt refused");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", Bytes(16, 3), g.toLE(), N.toLE(32), salt, a, out),
              "short B refused");
    }

    // ---- sockets: numeric, named (async resolve) and IPv6 loopback all connect;
    //      an unresolvable name fails through pollConnect, not by hanging beginConnect
    {
        uint16_t p4 = 0;
        const int l4 = listenOn(AF_INET, p4);
        CHECK(l4 >= 0, "ipv4 listener");
        std::string err;
        if (l4 >= 0) {
            CHECK(connectAndPoll("127.0.0.1", p4, err), "ipv4 connect: %s", err.c_str());
            const uint64_t t0 = nowMs();
            CHECK(connectAndPoll("localhost", p4, err), "named connect: %s", err.c_str());
            CHECK(nowMs() - t0 < 5000, "named connect took %llu ms", (unsigned long long)(nowMs() - t0));
            ::close(l4);
        }
        uint16_t p6 = 0;
        const int l6 = listenOn(AF_INET6, p6);
        if (l6 >= 0) {
            err.clear();
            CHECK(connectAndPoll("::1", p6, err), "ipv6 connect: %s", err.c_str());
            ::close(l6);
        } else {
            std::printf("note: no IPv6 loopback here, connect check skipped\n");
        }
        TcpSocket s;
        err.clear();
        const uint64_t t0 = nowMs();
        const bool began = s.beginConnect("no-such-host.invalid", 3724, err);
        CHECK(nowMs() - t0 < 200, "beginConnect waited %llu ms on DNS", (unsigned long long)(nowMs() - t0));
        if (began) {
            int r = 0;
            for (int i = 0; i < 5000 && r == 0; ++i) { r = s.pollConnect(err); if (!r) sleepMs(2); }
            // A wildcard resolver may answer for any name and even accept; what must
            // hold is that the lookup finished through pollConnect with a verdict.
            CHECK(r != 0 && (r > 0 || !err.empty()), "bad name verdict in poll: %d %s", r, err.c_str());
        } else {
            CHECK(!err.empty(), "bad name refused at once with a reason");
        }
        // Cancelling a lookup: close() must not wait for the resolver.
        TcpSocket c;
        err.clear();
        if (c.beginConnect("no-such-host.invalid", 3724, err)) {
            const uint64_t c0 = nowMs();
            c.close();
            CHECK(nowMs() - c0 < 200 && !c.connecting(), "close during DNS waited");
        }
    }

    std::printf("identity: %d checks, %d failures\n", g_count, g_fail);
    return g_fail != 0;
}
