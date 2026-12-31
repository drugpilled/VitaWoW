// packet_flood_test — Tier 0 G08 hostile-server fixtures: SRP size caps
// (S6-A01), session-stage gating (S6-A04), recv/dispatch budgets
// (S3-B03/S6-A05), outbound queue (S3-A11), in-world silence timeout
// (S3-A12), realm/char list atomicity (S6-A03), compressed-size caps
// (S6-A07), update-object atomicity (S6-A08), SELF-flag validation
// (S6-A10) and truncated-list atomicity (S6-A13).
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <functional>
#include <initializer_list>
#include <string>
#include <thread>
#include <vector>

#include "../client.hpp"
#include "../game.hpp"
#include "../inflate.hpp"
#include "../objects.hpp"

using namespace w3n;
static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// ---------------------------------------------------------------- loopback
struct Listener {
    int fd = -1;
    uint16_t port = 0;
    Listener() {
        fd = ::socket(AF_INET, SOCK_STREAM, 0);
        int one = 1;
        setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        sockaddr_in sa{};
        sa.sin_family = AF_INET;
        sa.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        ::bind(fd, (sockaddr*)&sa, sizeof sa);
        ::listen(fd, 4);
        socklen_t n = sizeof sa;
        getsockname(fd, (sockaddr*)&sa, &n);
        port = ntohs(sa.sin_port);
    }
    ~Listener() { if (fd >= 0) ::close(fd); }
    int accept() { return ::accept(fd, nullptr, nullptr); }
    std::string addr() const { return "127.0.0.1:" + std::to_string(port); }
};

static bool recvExact(int fd, void* buf, size_t n) {
    char* p = (char*)buf;
    while (n) {
        ssize_t r = ::recv(fd, p, n, 0);
        if (r <= 0) return false;
        p += r;
        n -= (size_t)r;
    }
    return true;
}
static void sendAllFd(int fd, const Bytes& b) {
    size_t off = 0;
    while (off < b.size()) {
        ssize_t r = ::send(fd, b.data() + off, b.size() - off, MSG_NOSIGNAL);
        if (r <= 0) return;
        off += (size_t)r;
    }
}
// Read one client world packet (6-byte header). After AUTH_SESSION the
// client encrypts headers; the same HeaderCipher object decrypts them
// (its send/recv states are independent).
static Bytes readClientPacket(int fd, HeaderCipher* cipher = nullptr) {
    uint8_t hdr[6];
    if (!recvExact(fd, hdr, 6)) return {};
    if (cipher) cipher->decrypt(hdr, 6);
    size_t size = ((size_t)hdr[0] << 8) | hdr[1];
    if (size < 4 || size > 65535) return {};
    Bytes body(size - 4);
    if (!body.empty() && !recvExact(fd, body.data(), body.size())) return {};
    return body;
}
static Bytes serverPacket(uint16_t op, const Bytes& payload, HeaderCipher* cipher) {
    Bytes pkt(4);
    uint16_t size = (uint16_t)(payload.size() + 2);
    pkt[0] = (uint8_t)(size >> 8);
    pkt[1] = (uint8_t)size;
    pkt[2] = (uint8_t)op;
    pkt[3] = (uint8_t)(op >> 8);
    if (cipher) cipher->encrypt(pkt.data(), 4);
    pkt.insert(pkt.end(), payload.begin(), payload.end());
    return pkt;
}
template <typename F>
static bool driveUntil(F&& step, int rounds = 2000) {
    for (int i = 0; i < rounds; ++i) {
        if (step()) return true;
        sleepMs(1);
    }
    return step();
}

// ------------------------------------------------------------------ fields
static void fields(Writer& w, std::initializer_list<std::pair<int, uint32_t>> f) {
    uint32_t mask[64] = {};
    int top = 0;
    for (auto& p : f) { mask[p.first / 32] |= 1u << (p.first % 32); top = std::max(top, p.first / 32 + 1); }
    w.u8((uint8_t)top);
    for (int i = 0; i < top; ++i) w.u32(mask[i]);
    for (int b = 0; b < top; ++b)
        for (int bit = 0; bit < 32; ++bit)
            for (auto& p : f) if (p.first == b * 32 + bit) w.u32(p.second);
}
static void createBlock(Writer& w, uint64_t guid, uint8_t type, bool selfFlag,
                        std::initializer_list<std::pair<int, uint32_t>> f) {
    w.u8(3);   // CREATE2
    w.packedGuid(guid);
    w.u8(type);
    w.u8((uint8_t)(0x20 | (selfFlag ? 0x01 : 0)));   // LIVING | SELF?
    w.u32(0); w.u32(0);
    w.f32(1); w.f32(2); w.f32(3); w.f32(0.5f);
    w.u32(0);   // fall time
    for (int k = 0; k < 6; ++k) w.f32(7);
    fields(w, f);
}
static Bytes updatePacket(std::initializer_list<std::function<void(Writer&)>> blocks) {
    Writer w;
    w.u32((uint32_t)blocks.size());
    w.u8(0);
    for (auto& b : blocks) b(w);
    return w.b;
}

int main() {
    // ------------------------------------------------ S6-A01: SRP sizes
    for (int variant = 0; variant < 3; ++variant) {
        Listener lis;
        std::thread server([&] {
            int c = lis.accept();
            if (c < 0) return;
            uint8_t buf[256];
            ::recv(c, buf, sizeof buf, 0);   // logon challenge
            Bytes pkt = {0, 0, 0};
            pkt.insert(pkt.end(), 32, 3);    // B
            if (variant == 0) pkt.push_back(200);                    // gLen huge
            else if (variant == 1) { pkt.push_back(32); pkt.insert(pkt.end(), 32, 7); }   // gLen non-stock
            else { pkt.push_back(1); pkt.push_back(7); pkt.push_back(255); }              // nLen huge
            sendAllFd(c, pkt);
            sleepMs(300);
            ::close(c);
        });
        AuthClient auth;
        CHECK(auth.start(lis.addr(), "ACCOUNT", "PASSWORD"), "auth start variant %d", variant);
        driveUntil([&] { auth.update(); return auth.state() == AuthClient::State::Failed; }, 500);
        CHECK(auth.state() == AuthClient::State::Failed, "SRP variant %d refused (%s)", variant, auth.error().c_str());
        CHECK(auth.error().find("SRP") != std::string::npos, "SRP variant %d error: %s", variant, auth.error().c_str());
        server.join();
    }
    {   // srpCompute itself refuses non-stock wire sizes before bignum work
        SrpResult out;
        Bytes salt(32, 1), a(19, 2), B(32, 3);
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", B, Bytes(32, 7), Bytes(32, 9), salt, a, out), "srp g 32 bytes refused");
        CHECK(!srpCompute("ACCOUNT", "PASSWORD", B, Bytes{7}, Bytes(31, 9), salt, a, out), "srp N 31 bytes refused");
        // ...and the actual stock group is accepted (regression: the pinned
        // modulus must be the MaNGOS one the fake server sends).
        const BigNum stockN = BigNum::fromHex("894B645E89E1535BBDAD5B8B290650530801B18EBFBF5E8FAB3C82872A3E9BB7");
        Bytes smallB(32, 0);
        smallB[0] = 0x39; smallB[1] = 0x30;   // B = 12345 < N
        CHECK(srpCompute("ACCOUNT", "PASSWORD", smallB, Bytes{7}, stockN.toLE(32), salt, a, out),
              "stock SRP group accepted");
    }

    // --------------------------------------- S3-A11: outbound queue, no wait
    {
        Listener lis;
        int peer = -1;
        std::thread server([&] {
            peer = lis.accept();
            int rcv = 4096;
            if (peer >= 0) setsockopt(peer, SOL_SOCKET, SO_RCVBUF, &rcv, sizeof rcv);
            sleepMs(2000);   // never reads
            if (peer >= 0) ::close(peer);
        });
        TcpSocket s;
        std::string err;
        CHECK(s.beginConnect("127.0.0.1", lis.port, err), "queue connect begin: %s", err.c_str());
        driveUntil([&] { return s.pollConnect(err) > 0; });
        Bytes chunk(16384, 0xAB);
        const uint64_t t0 = nowMs();
        bool ok = true;
        size_t queuedPeak = 0;
        for (int i = 0; i < 1024 && ok; ++i) {   // up to 16 MiB at a peer that never reads
            ok = s.sendAll(chunk.data(), chunk.size());
            queuedPeak = std::max(queuedPeak, s.pendingSendBytes());
        }
        const uint64_t took = nowMs() - t0;
        CHECK(!ok, "send queue eventually refuses instead of growing/freezing");
        CHECK(queuedPeak <= 256 * 1024, "queued bytes capped (%zu)", queuedPeak);
        CHECK(took < 1000, "queueing never busy-waited (%llu ms)", (unsigned long long)took);
        s.close();
        server.join();
    }

    // ----------------------- S6-A04/S3-B03/S6-A05/S3-A12: world session
    {
        Listener lis;
        Bytes key(40, 0x5A);
        std::thread server([&] {
            int c = lis.accept();
            if (c < 0) return;
            HeaderCipher cipher;
            cipher.init(key);
            Writer seed;
            seed.u32(12345);
            sendAllFd(c, serverPacket(0x1EC, seed.b, nullptr));   // AUTH_CHALLENGE (plain)
            readClientPacket(c);                                   // AUTH_SESSION
            sendAllFd(c, serverPacket(0x1EE, Bytes{0x0C}, &cipher));   // AUTH_RESPONSE ok
            readClientPacket(c, &cipher);                          // CHAR_ENUM request
            // Truncated char enum first: announced 2, body holds 1 entry.
            auto charEntry = [](Writer& w, uint64_t guid, const char* name) {
                w.u64(guid); w.cstr(name);
                w.u8(1); w.u8(1); w.u8(0);
                w.u8(0); w.u8(0); w.u8(0); w.u8(0); w.u8(0);
                w.u8(10); w.u32(1); w.u32(0);
                w.f32(1); w.f32(2); w.f32(3);
                w.u32(0); w.u32(0); w.u8(0);
                
                for (int i = 0; i < 12; ++i) w.u8(0);
                for (int i = 0; i < 20; ++i) { w.u32(0); w.u8(0); }
            };
            Writer w;
            w.u8(2);
            charEntry(w, 0x77, "Hero");
            sendAllFd(c, serverPacket(0x03B, w.b, &cipher));
            sleepMs(500);
            ::close(c);
        });
        WorldClient wc;
        CHECK(wc.start(lis.addr(), "ACCOUNT", key), "world start (truncated enum)");
        driveUntil([&] { wc.update(); return wc.state() == WorldClient::State::Failed; }, 500);
        CHECK(wc.state() == WorldClient::State::Failed, "truncated char enum is a plain failure (%s)", wc.error().c_str());
        CHECK(wc.characters().empty(), "truncated char enum committed no prefix");
        server.join();

        // Second session: gating replays, flood budgets, then silence.
        Listener lis2;
        std::thread srv([&] {
            int c = lis2.accept();
            if (c < 0) return;
            HeaderCipher cipher;
            cipher.init(key);
            Writer seed;
            seed.u32(999);
            sendAllFd(c, serverPacket(0x1EC, seed.b, nullptr));
            readClientPacket(c);
            sendAllFd(c, serverPacket(0x1EE, Bytes{0x0C}, &cipher));
            readClientPacket(c, &cipher);
            Writer w;
            w.u8(1);
            w.u64(0x77); w.cstr("Hero");
            w.u8(1); w.u8(1); w.u8(0); w.u8(0); w.u8(0); w.u8(0); w.u8(0); w.u8(0);
            w.u8(10); w.u32(1); w.u32(0); w.f32(1); w.f32(2); w.f32(3);
            w.u32(0); w.u32(0); w.u8(0);
            for (int i = 0; i < 12; ++i) w.u8(0);
            for (int i = 0; i < 20; ++i) { w.u32(0); w.u8(0); }
            sendAllFd(c, serverPacket(0x03B, w.b, &cipher));
            Writer verify;
            verify.u32(0); verify.f32(0); verify.f32(0); verify.f32(0); verify.f32(0);
            sendAllFd(c, serverPacket(0x236, verify.b, &cipher));   // replay at char select
            readClientPacket(c, &cipher);   // PLAYER_LOGIN
            Writer good;
            good.u32(1); good.f32(10); good.f32(20); good.f32(30); good.f32(1);
            sendAllFd(c, serverPacket(0x236, good.b, &cipher));
            sendAllFd(c, serverPacket(0x1EE, Bytes{0x1B, 5, 0, 0, 0}, &cipher));   // replayed queue
            Writer empty;
            empty.u8(0);
            sendAllFd(c, serverPacket(0x03B, empty.b, &cipher));                    // replayed enum
            sendAllFd(c, serverPacket(0x236, verify.b, &cipher));                   // replayed verify
            Bytes flood;
            for (int i = 0; i < 5000; ++i) {
                Bytes p = serverPacket(0x2AA, Bytes{1, 2, 3, 4}, &cipher);
                flood.insert(flood.end(), p.begin(), p.end());
            }
            sendAllFd(c, flood);
            uint8_t buf[4096];
            while (::recv(c, buf, sizeof buf, 0) > 0) {}
            ::close(c);
        });
        WorldClient w2;
        w2.pingIntervalMs = 200;   // silence limit: 3*200 + 1000 ms
        int seen = 0;
        w2.onPacket = [&](const Packet& p) { if (p.opcode == 0x2AA) ++seen; };
        CHECK(w2.start(lis2.addr(), "ACCOUNT", key), "world start (flood)");
        driveUntil([&] { w2.update(); return w2.state() == WorldClient::State::CharSelect; }, 500);
        CHECK(w2.state() == WorldClient::State::CharSelect, "char select reached, replayed verify ignored");
        CHECK(w2.characters().size() == 1 && w2.characters()[0].guid == 0x77, "one character listed");
        // Let the replayed verify arrive and be ignored at character
        // select before logging in (otherwise it could land in WaitLogin).
        for (int i = 0; i < 200; ++i) { w2.update(); sleepMs(1); }
        CHECK(w2.state() == WorldClient::State::CharSelect, "still at character select after replay");
        w2.login(0x999);   // not listed: refused client-side
        CHECK(w2.state() == WorldClient::State::CharSelect, "login with unlisted guid refused");
        w2.login(0x77);
        driveUntil([&] { w2.update(); return w2.state() == WorldClient::State::InWorld; }, 500);
        CHECK(w2.state() == WorldClient::State::InWorld, "entered world");
        CHECK(w2.mapId() == 1 && w2.position()[0] == 10, "verify position kept (map %u x %f)", w2.mapId(), w2.position()[0]);
        // One update must not dispatch the whole flood.
        const uint64_t u0 = nowMs();
        w2.update();
        const int firstBatch = seen;
        CHECK(firstBatch <= 128, "dispatch budget per update (%d)", firstBatch);
        CHECK(nowMs() - u0 < 500, "flood update returned promptly (%llu ms)", (unsigned long long)(nowMs() - u0));
        driveUntil([&] { w2.update(); return seen >= 5000; }, 5000);
        CHECK(seen == 5000, "whole flood eventually dispatched (%d)", seen);
        CHECK(w2.state() == WorldClient::State::InWorld, "replays in world changed no state");
        CHECK(w2.mapId() == 1 && w2.position()[0] == 10, "replayed verify did not move the player (map %u x %f)", w2.mapId(), w2.position()[0]);
        CHECK(w2.characters().size() == 1, "replayed char enum did not clear the list");
        // S3-A12: the server now stays silent (socket open, pings swallowed);
        // the client must declare the connection dead on its own.
        driveUntil([&] { w2.update(); return w2.state() == WorldClient::State::Failed; }, 5000);
        CHECK(w2.state() == WorldClient::State::Failed, "silent in-world connection timed out (%s)", w2.error().c_str());
        CHECK(w2.error().find("timed out") != std::string::npos, "silence error wording: %s", w2.error().c_str());
        srv.join();
    }

    // ------------------------- S6-A08/S6-A10: update atomicity + SELF flag
    {
        ObjectTable ot;
        ot.setSelf(0x77);
        Bytes good = updatePacket({
            [](Writer& w) { createBlock(w, 0x77, 4, true, {{UF::UNIT_HEALTH, 100}, {UF::UNIT_MAXHEALTH, 100}}); },
            [](Writer& w) { createBlock(w, 0x99, 3, true, {{UF::UNIT_HEALTH, 50}}); },   // spoofed SELF
        });
        CHECK(ot.parseUpdate(good.data(), good.size(), 1000), "baseline update parses");
        const WorldObject* me = ot.find(0x77);
        const WorldObject* foe = ot.find(0x99);
        CHECK(me && me->self, "real self flagged");
        CHECK(foe && !foe->self, "spoofed SELF on another GUID ignored");
        // VALUES half-write + truncated tail block: nothing commits.
        Writer bad;
        bad.u32(2); bad.u8(0);
        bad.u8(0); bad.packedGuid(0x77);   // VALUES
        fields(bad, {{UF::UNIT_HEALTH, 1}, {UF::UNIT_LEVEL, 60}});
        bad.u8(3); bad.packedGuid(0x55); bad.u8(3); bad.u8(0x20);   // CREATE, then truncated
        bad.u32(0);
        CHECK(!ot.parseUpdate(bad.b.data(), bad.b.size(), 2000), "truncated update rejected");
        me = ot.find(0x77);
        CHECK(me && me->health() == 100 && me->level() == 0, "VALUES half-write rolled back (hp %u lvl %u)",
              me ? me->health() : 0, me ? me->level() : 0);
        CHECK(!ot.find(0x55), "failed CREATE left no object");
        // Failed re-CREATE of an existing object keeps the old object whole.
        Writer bad2;
        bad2.u32(1); bad2.u8(0);
        bad2.u8(3); bad2.packedGuid(0x99); bad2.u8(3); bad2.u8(0x20);
        bad2.u32(0);   // truncated movement
        CHECK(!ot.parseUpdate(bad2.b.data(), bad2.b.size(), 3000), "truncated re-create rejected");
        foe = ot.find(0x99);
        CHECK(foe && foe->health() == 50, "existing object survived failed re-create");
        // Self morph: CREATE self GUID as a unit rejects the packet.
        Bytes morph = updatePacket({
            [](Writer& w) { createBlock(w, 0x77, 3, true, {{UF::UNIT_HEALTH, 5}}); },
        });
        CHECK(!ot.parseUpdate(morph.data(), morph.size(), 4000), "self type morph rejected");
        me = ot.find(0x77);
        CHECK(me && me->type == ObjType::Player && me->health() == 100, "self unchanged after morph attempt");
        // Clean re-create: stale fields absent from the new mask are gone.
        ot.takeCreated();
        Bytes recreate = updatePacket({
            [](Writer& w) { createBlock(w, 0x99, 3, false, {{UF::OBJECT_ENTRY, 123}, {UF::UNIT_MAXHEALTH, 80}}); },
        });
        CHECK(ot.parseUpdate(recreate.data(), recreate.size(), 5000), "re-create parses");
        foe = ot.find(0x99);
        CHECK(foe && foe->health() == 0 && foe->maxHealth() == 80, "re-create starts from clean fields");
        CHECK(ot.takeCreated() == std::vector<uint64_t>{0x99}, "re-create with a new entry re-queries its template");
        // Out-of-range in a packet that later truncates: removal rolls back.
        Writer bad3;
        bad3.u32(2); bad3.u8(0);
        bad3.u8(4); bad3.u32(1); bad3.packedGuid(0x99);   // OUT_OF_RANGE foe
        bad3.u8(9);                                        // bogus block type
        CHECK(!ot.parseUpdate(bad3.b.data(), bad3.b.size(), 6000), "bad tail block rejected");
        CHECK(ot.find(0x99) != nullptr, "out-of-range removal rolled back");
    }

    // ------------------------------------------- S6-A07: compressed caps
    {
        ObjectTable ot;
        ot.setSelf(0x77);
        Writer w;
        w.u32(8u << 20);   // announced 8 MiB
        Bytes stream = zlibStored(Bytes(64, 0));
        w.raw(stream);
        ot.handle(0x1F6, w.b, 1000);   // SMSG_COMPRESSED_UPDATE_OBJECT
        CHECK(ot.stats.failedPackets == 1, "oversized announced update refused");
        Writer w2;
        w2.u32(8u << 20);
        w2.raw(stream);
        ot.handle(0x2FB, w2.b, 1000);  // SMSG_COMPRESSED_MOVES
        CHECK(ot.stats.lastError.find("inflate") != std::string::npos, "oversized announced moves refused: %s",
              ot.stats.lastError.c_str());
        // zlibInflate does not reserve the announced size: a tiny stream
        // announcing the cap still fails cleanly on size mismatch.
        Bytes out;
        CHECK(!zlibInflate(stream.data(), stream.size(), out, 1u << 20, 1u << 20), "announced-size mismatch refused");
    }

    // ------------------------------------ S6-A13: truncated lists (session)
    {
        GameSession s;
        const uint64_t me = 0x77;
        s.objects.setSelf(me);
        // Friend list: good, then truncated (announced 2, one present).
        Writer good;
        good.u8(1); good.u64(0x1234); good.u8(0);
        s.handle(0x067, good.b, 1000);
        CHECK(s.friends.size() == 1 && s.friendsSeen, "friend list committed");
        Writer bad;
        bad.u8(2); bad.u64(0x9999); bad.u8(0);
        s.handle(0x067, bad.b, 2000);
        CHECK(s.friends.size() == 1 && s.friends[0].guid == 0x1234, "truncated friend list dropped whole");
        // Ignore list truncated.
        Writer ig;
        ig.u8(1); ig.u64(0x5555);
        s.handle(0x06B, ig.b, 1000);
        Writer igBad;
        igBad.u8(3); igBad.u64(0x6666);
        s.handle(0x06B, igBad.b, 2000);
        CHECK(s.ignored.size() == 1 && s.ignored[0] == 0x5555, "truncated ignore list dropped whole");
        // Mail list truncated mid-entry.
        auto mailEntry = [](Writer& w, uint32_t id) {
            w.u32(id); w.u8(5); w.cstr("Subject"); w.u32(0); w.u32(0); w.u32(0); w.u32(0);
            w.u32(0); w.u32(0); w.u32(0); w.u8(0); w.u32(0); w.u32(0); w.u32(0);
            w.u32(10); w.u32(0); w.u32(0); w.f32(5); w.u32(0);
        };
        Writer mail;
        mail.u8(1); mailEntry(mail, 42);
        s.openMailbox(0xB0B, 1000);   // Tier0 G10: the list only into the open mailbox
        s.handle(0x23B, mail.b, 1000);
        CHECK(s.mail.mails.size() == 1 && s.mail.listed, "mail list committed");
        Writer mailBad;
        mailBad.u8(2); mailEntry(mailBad, 43); mailBad.u32(44);   // second entry truncated
        s.handle(0x23B, mailBad.b, 2000);
        CHECK(s.mail.mails.size() == 1 && s.mail.mails[0].id == 42, "truncated mail list dropped whole");
        // Auction list: count > 50 and truncated both drop whole.
        s.auction.results.push_back(AuctionItem{});
        s.auction.results[0].id = 7;
        s.auction.waiting = true;
        Writer ah;
        ah.u32(51);
        s.handle(0x25C, ah.b, 1000);
        CHECK(s.auction.results.size() == 1 && s.auction.results[0].id == 7 && s.auction.waiting,
              "auction count > 50 dropped whole");
        Writer ahBad;
        ahBad.u32(1); ahBad.u32(9);   // entry truncated
        s.handle(0x25C, ahBad.b, 2000);
        CHECK(s.auction.results.size() == 1 && s.auction.waiting, "truncated auction list dropped whole");
        // Trade extended truncated with gold set: prior offer stands.
        s.trade.theirs.gold = 111;
        Writer tr;
        tr.u8(1); tr.u32(0); tr.u32(0); tr.u32(999); tr.u32(0);
        tr.u8(0); tr.u32(1234);   // slot entry truncated
        s.handle(0x121, tr.b, 1000);
        CHECK(s.trade.theirs.gold == 111, "truncated trade offer (gold) dropped whole");
        // A whole extended offer keeps the instance fields (enchant, random
        // property, durability) that tell twins of one entry apart.
        s.trade.phase = TradeState::Phase::Open;
        Writer trFull;
        trFull.u8(1); trFull.u32(0); trFull.u32(0); trFull.u32(222); trFull.u32(0);
        for (int i = 0; i < 7; ++i) {
            trFull.u8((uint8_t)i);
            trFull.u32(i == 0 ? 1234 : 0); trFull.u32(55); trFull.u32(1);   // entry, display, count
            trFull.u32(0); trFull.u64(0);                                   // wrapped, gift creator
            trFull.u32(i == 0 ? 77 : 0); trFull.u64(0);                     // enchant, creator
            trFull.u32(0); trFull.u32(0);                                   // charges, suffix factor
            trFull.u32(i == 0 ? 88 : 0); trFull.u32(0);                     // random property, lock
            trFull.u32(i == 0 ? 50 : 0); trFull.u32(i == 0 ? 40 : 0);       // max durability, durability
        }
        s.handle(0x121, trFull.b, 1000);
        CHECK(s.trade.theirs.gold == 222 && s.trade.theirs.slots[0].entry == 1234 &&
              s.trade.theirs.slots[0].enchant == 77 && s.trade.theirs.slots[0].randomProperty == 88 &&
              s.trade.theirs.slots[0].maxDurability == 50 && s.trade.theirs.slots[0].durability == 40,
              "trade instance fields parsed");
        s.trade.phase = TradeState::Phase::None;
        // #367: a cooldown list that does not parse costs its cooldowns, never the pet's bar.
        auto petSpells = [](uint64_t guid, bool truncateCd) {
            Writer w;
            w.u64(guid); w.u32(0); w.u8(1); w.u8(1); w.u8(0); w.u8(0);
            for (int i = 0; i < 10; ++i) w.u32(0);
            w.u8(0);                 // no book spells
            w.u8(1);                 // one cooldown
            w.u16(17253); w.u16(0);
            if (!truncateCd) { w.u32(5000); w.u32(0); }
            return w.b;
        };
        s.handle(0x179, petSpells(0xABC, false), 1000);
        CHECK(s.pet.active && s.pet.guid == 0xABC, "pet bar committed");
        s.handle(0x179, petSpells(0xDEF, true), 2000);
        CHECK(s.pet.active && s.pet.guid == 0xDEF && !s.petCooldownLeftMs(17253, 2000), "truncated cooldowns: the bar stands without them");
    }

    std::printf("packet_flood: %d checks ok, %d failures\n", g_ok, g_fail);
    return g_fail != 0;
}
