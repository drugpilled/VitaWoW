#include <algorithm>
#include "client.hpp"
#include "../common/identity_sanitize.h"

#include <cstring>

#include "coords.hpp"
#include "wire.hpp"

namespace w3n {

namespace {

// Vanilla 1.12.1 opcodes (WoWee Data/expansions/classic/opcodes.json).
enum : uint16_t {
    CMSG_CHAR_CREATE = 0x036, CMSG_CHAR_DELETE = 0x038, SMSG_CHAR_CREATE = 0x03A, SMSG_CHAR_DELETE = 0x03C,
    CMSG_CHAR_ENUM = 0x037, SMSG_CHAR_ENUM = 0x03B, CMSG_PLAYER_LOGIN = 0x03D, SMSG_CHARACTER_LOGIN_FAILED = 0x041,
    CMSG_LOGOUT_REQUEST = 0x04B, SMSG_LOGOUT_RESPONSE = 0x04C, SMSG_LOGOUT_COMPLETE = 0x04D, CMSG_LOGOUT_CANCEL = 0x04E,
    CMSG_PING = 0x1DC, SMSG_PONG = 0x1DD, SMSG_AUTH_CHALLENGE = 0x1EC, CMSG_AUTH_SESSION = 0x1ED,
    SMSG_AUTH_RESPONSE = 0x1EE, SMSG_LOGIN_VERIFY_WORLD = 0x236, SMSG_WARDEN_DATA = 0x2E6,
    SMSG_TRIGGER_CINEMATIC = 0x0FA, CMSG_COMPLETE_CINEMATIC = 0x0FC,
};
const uint8_t AUTH_OK = 0x0C, AUTH_WAIT_QUEUE = 0x1B;

// S3-B03/S6-A05: the receive pump is budgeted per update() and the buffer
// it fills is capped, so a flooding server can neither grow memory without
// bound nor starve framing, ping, timeouts and rendering: whatever does not
// fit stays in the kernel / the buffer and is drained on later frames
// (backpressure), at a rate a real realm never approaches. The world cap
// holds several maximum-size (64 KiB) packets; the auth cap holds a
// maximum-size realm list with room to spare.
const size_t kAuthRecvBudget = 32 * 1024, kAuthBufCap = 128 * 1024;
const size_t kWorldRecvBudget = 64 * 1024, kWorldBufCap = 256 * 1024;
const size_t kDispatchPackets = 128;          // packets framed+handled per update()
const size_t kDispatchBytes = 256 * 1024;     // ... and their total wire size

// Reads at most 'budget' bytes, never growing buf past 'cap' (buf may
// already hold 'used' consumed-but-not-compacted bytes at its front).
// Returns false when the connection closed; 'got' counts bytes read.
bool pump(TcpSocket& s, Bytes& buf, size_t used, size_t budget, size_t cap, size_t& got) {
    uint8_t tmp[4096];
    got = 0;
    while (got < budget && buf.size() - used < cap) {
        const size_t want = std::min({sizeof tmp, budget - got, cap - (buf.size() - used)});
        int n = s.recvSome(tmp, want);
        if (n > 0) { buf.insert(buf.end(), tmp, tmp + n); got += (size_t)n; continue; }
        return n == 0;   // false: connection closed
    }
    return true;
}

const uint64_t kTimeoutMs = 15000;
const uint64_t kConnectMs = 15000;   // 6.55: the TCP connect

}  // namespace

// ================================================================== realmd
void AuthClient::fail(const std::string& e) {
    err_ = e;
    state_ = State::Failed;
    sock_.close();
}

bool AuthClient::start(const std::string& hostPort, const std::string& account, const std::string& password,
                       const ClientVersion& ver) {
    sock_.close();
    state_ = State::Idle;
    err_.clear(); buf_.clear(); K_.clear(); M2_.clear(); realms_.clear();
    t_ = Timings{};
    ver_ = ver;
    account_ = upper(account);
    password_ = password;
    if (!identity::validAccount(account_)) { fail("bad account name"); return false; }
    std::string host;
    uint16_t port;
    if (!splitHostPort(hostPort, 3724, host, port)) { fail("bad server address"); return false; }
    t0_ = nowMs();
    if (!sock_.beginConnect(host, port, err_)) { state_ = State::Failed; return false; }
    state_ = State::Connecting;   // 6.55: update() waits for it
    deadline_ = nowMs() + kConnectMs;
    return true;
}

bool AuthClient::sendChallenge() {
    t_.authConnect = (double)(nowMs() - t0_);
    // CMD_AUTH_LOGON_CHALLENGE
    Writer w;
    w.u8(0x00);
    w.u8(ver_.authProtocol);
    w.u16((uint16_t)(30 + account_.size()));   // account_ is capped by validAccount: no wrap
    w.fourcc("WoW");
    w.u8(ver_.major); w.u8(ver_.minor); w.u8(ver_.patch);
    w.u16(ver_.build);
    w.fourcc("x86");
    w.fourcc("Win");
    w.fourcc(ver_.locale);
    w.u32(0);            // timezone bias
    w.u32(0);            // client IP (servers don't rely on it)
    w.u8((uint8_t)account_.size());
    w.raw(account_.data(), account_.size());
    if (!sock_.sendAll(w.b.data(), w.b.size())) { fail("connection lost"); return false; }
    state_ = State::WaitChallenge;
    deadline_ = nowMs() + kTimeoutMs;
    return true;
}

void AuthClient::update() {
    if (state_ == State::Idle || state_ == State::Done || state_ == State::Failed) return;
    if (state_ == State::Connecting) {   // 6.55
        const int r = sock_.pollConnect(err_);
        if (r < 0) { fail(err_); return; }
        if (r == 0) {
            if (nowMs() > deadline_) fail("the login server does not answer (" + std::to_string(kConnectMs / 1000) + " s)");
            return;
        }
        sendChallenge();
        return;
    }
    if (!sock_.flushSend()) { fail("connection lost"); return; }   // S3-A11: drain the outbound queue
    size_t got = 0;
    bool alive = pump(sock_, buf_, 0, kAuthRecvBudget, kAuthBufCap, got);
    for (;;) {
        bool progressed = false;
        switch (state_) {
            case State::WaitChallenge: progressed = handleChallenge(); break;
            case State::WaitProof: progressed = handleProof(); break;
            case State::WaitRealms: progressed = handleRealms(); break;
            default: break;
        }
        if (!progressed || state_ == State::Failed || state_ == State::Done) break;
    }
    if (state_ == State::Failed || state_ == State::Done) return;
    if (!alive) fail("server closed the connection");
    else if (nowMs() > deadline_) fail("timed out waiting for the login server");
}

bool AuthClient::handleChallenge() {
    if (buf_.size() < 3) return false;
    if (buf_[0] != 0x00) { fail("unexpected reply to logon challenge"); return true; }
    uint8_t result = buf_[2];
    if (result != 0) { fail(std::string("login refused: ") + authResultText(result)); return true; }
    // cmd, unk, result, B[32], gLen, g, nLen, N, salt[32], crcSalt[16], securityFlags [+extra]
    if (buf_.size() < 36) return false;
    // S6-A01: the stock group has fixed wire sizes (1-byte g, 32-byte N);
    // anything else is refused here, before any bignum work, so a hostile
    // challenge cannot make login burn CPU on oversized parameters.
    // srpCompute additionally pins the exact stock values.
    size_t gLen = buf_[35];
    if (gLen != 1) { fail("invalid SRP parameters from server"); return true; }
    if (buf_.size() < 37 + gLen) return false;
    size_t nLen = buf_[36 + gLen];
    if (nLen != 32) { fail("invalid SRP parameters from server"); return true; }
    size_t base = 37 + gLen + nLen + 32 + 16 + 1;
    if (buf_.size() < base) return false;
    uint8_t sec = buf_[base - 1];
    size_t extra = ((sec & 1) ? 20 : 0) + ((sec & 2) ? 12 : 0) + ((sec & 4) ? 1 : 0);
    if (buf_.size() < base + extra) return false;
    if (sec) { fail("the account needs a PIN/authenticator, not supported yet"); return true; }

    Reader r(buf_, 3);
    Bytes B = r.bytes(32);
    r.skip(1);
    Bytes g = r.bytes(gLen);
    r.skip(1);
    Bytes N = r.bytes(nLen);
    Bytes salt = r.bytes(32);
    buf_.erase(buf_.begin(), buf_.begin() + (long)(base + extra));

    uint64_t s0 = nowMs();
    Bytes a = forcedA;
    if (a.empty()) {
        a.resize(19);
        if (!randomBytes(a.data(), a.size())) { fail("no random source"); return true; }
    }
    SrpResult srp;
    bool ok = srpCompute(account_, password_, B, g, N, salt, a, srp);
    std::fill(password_.begin(), password_.end(), '\0');
    password_.clear();
    t_.srp = (double)(nowMs() - s0);
    if (!ok) { fail("invalid SRP parameters from server"); return true; }
    K_ = srp.K;
    M2_ = srp.M2;

    // CMD_AUTH_LOGON_PROOF: A, M1, crc_hash[20], number_of_keys, securityFlags
    Writer w;
    w.u8(0x01);
    w.raw(srp.A);
    w.raw(srp.M1);
    for (int i = 0; i < 20; ++i) w.u8(0);
    w.u8(0);
    w.u8(0);
    if (!sock_.sendAll(w.b.data(), w.b.size())) { fail("connection lost"); return true; }
    tProof_ = nowMs();
    state_ = State::WaitProof;
    deadline_ = nowMs() + kTimeoutMs;
    return true;
}

bool AuthClient::handleProof() {
    if (buf_.size() < 2) return false;
    if (buf_[0] != 0x01) { fail("unexpected reply to logon proof"); return true; }
    if (buf_[1] != 0) { fail(std::string("login refused: ") + authResultText(buf_[1])); return true; }
    // build < 6299: cmd, error, M2[20], surveyId(u32) = 26 bytes
    if (buf_.size() < 26) return false;
    Bytes M2(buf_.begin() + 2, buf_.begin() + 22);
    buf_.erase(buf_.begin(), buf_.begin() + 26);
    if (M2 != M2_) { fail("server proof mismatch (wrong server?)"); return true; }
    t_.authTotal = (double)(nowMs() - t0_);

    Writer w;   // CMD_REALM_LIST
    w.u8(0x10);
    w.u32(0);
    if (!sock_.sendAll(w.b.data(), w.b.size())) { fail("connection lost"); return true; }
    tRealms_ = nowMs();
    state_ = State::WaitRealms;
    deadline_ = nowMs() + kTimeoutMs;
    return true;
}

bool AuthClient::handleRealms() {
    if (buf_.size() < 3) return false;
    if (buf_[0] != 0x10) { fail("unexpected reply to realm list"); return true; }
    size_t size = buf_[1] | (buf_[2] << 8);
    if (buf_.size() < 3 + size) return false;
    Bytes body(buf_.begin() + 3, buf_.begin() + 3 + (long)size);
    buf_.erase(buf_.begin(), buf_.begin() + 3 + (long)size);
    Reader r(body);
    r.u32();
    // Vanilla layout: uint8 count; per realm uint32 icon, uint8 flags, name, address,
    // float population, uint8 characters, uint8 timezone, uint8 id
    uint8_t count = r.u8();
    // S6-A03: the list commits whole or not at all. A body that ends before
    // the announced count is a plain failure, never a usable prefix (a
    // truncated list must not present one realm that then auto-joins);
    // unusable entries (bad name/address) are still filtered as before,
    // and exact duplicates collapse to one.
    std::vector<Realm> list;
    for (uint8_t i = 0; i < count; ++i) {
        Realm rl;
        rl.icon = r.u32();
        rl.flags = r.u8();
        // Server-supplied identity: sanitized and capped here, at ingest, so nothing
        // downstream (login.cfg, the auto-join match, the connect) ever sees a raw
        // newline, a control byte or an unbounded string from the wire. A raw
        // name/address beyond the cap is unusable, not silently truncated
        // into a different realm's identity.
        const std::string rawName = r.cstr();
        const std::string rawAddress = r.cstr();
        rl.name = identity::sanitizeDisplayName(rawName, identity::kMaxRealmNameBytes);
        rl.address = rawAddress;
        rl.population = r.f32();
        rl.characters = r.u8();
        rl.timezone = r.u8();
        rl.id = r.u8();
        if (rl.flags & 0x04) r.skip(5);   // version info (build-specific realms)
        if (r.bad) break;
        std::string canonical;
        if (rawName.size() <= identity::kMaxRealmNameBytes && rawAddress.size() <= identity::kMaxAddressBytes &&
            !rl.name.empty() && identity::canonicalHostPort(rl.address, 8085, canonical)) {
            rl.address = canonical;   // one spelling: what is shown is what is connected to
            bool dup = false;
            for (const Realm& have : list) dup |= have.id == rl.id && have.name == rl.name && have.address == rl.address;
            if (!dup) list.push_back(rl);
        }
    }
    if (r.bad) { fail("the server sent a truncated realm list"); return true; }
    realms_ = std::move(list);
    t_.realmList = (double)(nowMs() - tRealms_);
    sock_.close();   // realmd is done; the world server is a new connection
    state_ = realms_.empty() ? State::Failed : State::Done;
    if (realms_.empty()) err_ = "the server lists no usable realms";
    return true;
}

// ================================================================== world
void WorldClient::fail(const std::string& e) {
    err_ = wardenSeen_ ? e + " (the server uses Warden anticheat, which this client does not answer)" : e;
    state_ = State::Failed;
    sock_.close();
}

bool WorldClient::start(const std::string& hostPort, const std::string& account, const Bytes& sessionKey,
                        const ClientVersion& ver) {
    sock_.close();
    state_ = State::Idle;
    err_.clear(); inBuf_.clear(); inOff_ = 0; chars_.clear(); opCounts_.clear();
    cipher_ = HeaderCipher{};
    headerDecrypted_ = 0;
    queuePos_ = map_ = pingSeq_ = latency_ = 0;
    pongs_ = latMin_ = latMax_ = 0;
    latSum_ = 0;
    lastPing_ = pingSent_ = 0;
    bytesIn_ = packetsIn_ = packetsOut_ = bytesOut_ = 0;
    lastRecvMs_ = 0;
    wardenSeen_ = false;
    createResult_ = deleteResult_ = -1;
    createPending_ = deletePending_ = false;
    t_ = Timings{};
    ver_ = ver;
    account_ = upper(account);
    if (!identity::validAccount(account_)) { fail("bad account name"); return false; }
    K_ = sessionKey;
    std::string host;
    uint16_t port;
    if (!splitHostPort(hostPort, 8085, host, port)) { fail("bad realm address"); return false; }
    t0_ = nowMs();
    if (!sock_.beginConnect(host, port, err_)) { state_ = State::Failed; return false; }
    state_ = State::Connecting;   // 6.55: update() waits for it
    deadline_ = nowMs() + kConnectMs;
    return true;
}

void WorldClient::send(uint32_t opcode, const Bytes& payload) {
    if (packetSink) {   // offline / test: the internal server-equivalent consumes it
        ++packetsOut_;
        bytesOut_ += payload.size() + 4;
        packetSink((uint16_t)opcode, payload);
        return;
    }
    if (!sock_.isOpen()) return;
    if (payload.size() + 4 > 0xFFFF) return;   // the size field cannot say it; never wrap it into a corrupt packet
    Bytes pkt(6);
    uint16_t size = (uint16_t)(payload.size() + 4);
    pkt[0] = (uint8_t)(size >> 8);   // size is big-endian
    pkt[1] = (uint8_t)size;
    pkt[2] = (uint8_t)opcode; pkt[3] = (uint8_t)(opcode >> 8);
    pkt[4] = (uint8_t)(opcode >> 16); pkt[5] = (uint8_t)(opcode >> 24);
    cipher_.encrypt(pkt.data(), 6);
    pkt.insert(pkt.end(), payload.begin(), payload.end());
    ++packetsOut_;
    bytesOut_ += pkt.size();
    if (!sock_.sendAll(pkt.data(), pkt.size())) fail("connection lost");
}

void WorldClient::requestCharacters() {
    // S6-A04: only from a stage that legitimately leads to the character
    // list (auth just accepted / queue drained, create/delete answered,
    // logout-to-characters completed). A stray call mid-world must not
    // re-request the list and drop the session back to character select.
    if (state_ != State::WaitAuthResponse && state_ != State::InQueue && state_ != State::CharSelect &&
        state_ != State::WaitCharEnum && state_ != State::LoggingOut)
        return;
    tStep_ = nowMs();
    send(CMSG_CHAR_ENUM, {});
    state_ = State::WaitCharEnum;
    deadline_ = nowMs() + kTimeoutMs;
}

void WorldClient::createCharacter(const CharCreateInfo& c) {
    if (state_ != State::CharSelect) return;   // S6-A04: character management lives at character select
    if (!validWireField(c.name, 48)) { createResult_ = -1; return; }
    Writer w;
    w.cstr(c.name);
    w.u8(c.race); w.u8(c.cls); w.u8(c.gender);
    w.u8(c.skin); w.u8(c.face); w.u8(c.hairStyle); w.u8(c.hairColor); w.u8(c.facialHair); w.u8(c.outfit);
    // 6.99: the 1.12.1 client (and Turtle WoW's) sends four more zero bytes after the outfit; servers that check the length
    // (Turtle WoW / OctoWoW) drop a shorter packet without a word - "the server did not answer" (as WoWee's CharCreatePacket)
    w.u32(0);
    createResult_ = -1;
    createPending_ = true;
    send(CMSG_CHAR_CREATE, w.b);
    deadline_ = nowMs() + kTimeoutMs;
}

void WorldClient::deleteCharacter(uint64_t guid) {
    if (state_ != State::CharSelect || !guid) return;
    Writer w;
    w.u64(guid);
    deleteResult_ = -1;
    deletePending_ = true;
    send(CMSG_CHAR_DELETE, w.b);
    deadline_ = nowMs() + kTimeoutMs;
}

void WorldClient::login(uint64_t guid) {
    // S6-A04: only a character the server actually listed, from character select.
    if (state_ != State::CharSelect || !guid) return;
    bool listed = false;
    for (const Character& c : chars_) listed |= c.guid == guid;
    if (!listed) return;
    Writer w;
    w.u64(guid);
    playerGuid_ = guid;
    tStep_ = nowMs();
    send(CMSG_PLAYER_LOGIN, w.b);
    state_ = State::WaitLogin;
    deadline_ = nowMs() + 30000;
}

// ---------------------------------------------------------------- offline / test bootstrap
void WorldClient::beginOffline(uint64_t playerGuid, std::vector<Character> chars, uint32_t mapId, const float pos[3],
                               float orient) {
    sock_.close();
    err_.clear();
    inBuf_.clear();
    inOff_ = 0;
    cipher_ = HeaderCipher{};
    headerDecrypted_ = 0;
    chars_ = std::move(chars);
    playerGuid_ = playerGuid;
    map_ = mapId;
    pos_[0] = pos[0]; pos_[1] = pos[1]; pos_[2] = pos[2];
    orient_ = orient;
    wardenSeen_ = false;
    lastPing_ = nowMs();
    deadline_ = 0;
    state_ = State::InWorld;
}

void WorldClient::offlineSetCharacters(std::vector<Character> chars) { chars_ = std::move(chars); }

void WorldClient::logout(bool toCharacters) {
    if (state_ != State::InWorld) { sock_.close(); state_ = State::Done; return; }
    send(CMSG_LOGOUT_REQUEST, {});
    state_ = State::LoggingOut;
    logoutToChars_ = toCharacters;
    logoutRefused_ = false;
    deadline_ = nowMs() + 25000;   // 20 s logout timer outside inns, plus slack
}

// The logout timer is running: the character stays in the world, nothing else changes.
bool WorldClient::cancelLogout() {
    if (state_ != State::LoggingOut || !logoutToChars_) return false;
    send(CMSG_LOGOUT_CANCEL, {});
    logoutToChars_ = false;
    state_ = State::InWorld;
    return true;
}

void WorldClient::update() {
    if (packetSink) return;   // offline transport: no socket, no ping, no silence to time out
    if (state_ == State::Idle || state_ == State::Done || state_ == State::Failed) return;
    if (state_ == State::Connecting) {   // 6.55
        const int r = sock_.pollConnect(err_);
        if (r < 0) { fail(err_); return; }
        if (r == 0) {
            if (nowMs() > deadline_) fail("the realm does not answer (" + std::to_string(kConnectMs / 1000) + " s)");
            return;
        }
        t_.worldConnect = (double)(nowMs() - t0_);
        state_ = State::WaitChallenge;
        deadline_ = nowMs() + kTimeoutMs;
        lastRecvMs_ = nowMs();
        return;
    }
    if (!sock_.flushSend()) { fail("connection lost"); return; }   // S3-A11: drain the outbound queue, bounded
    size_t got = 0;
    bool alive = pump(sock_, inBuf_, inOff_, kWorldRecvBudget, kWorldBufCap, got);   // S3-B03: budgeted, capped
    if (got) lastRecvMs_ = nowMs();   // bytes arriving count as life even before they are framed
    // Frame packets: server header = uint16 size (BE, includes opcode) + uint16 opcode,
    // the 4 header bytes encrypted once the session is authenticated.
    // S6-A05: at most kDispatchPackets / kDispatchBytes per update; the rest
    // stay buffered for later frames. Consumed bytes are tracked with an
    // offset and compacted once, never memmoved per packet.
    size_t dispatched = 0, dispatchedBytes = 0;
    while (dispatched < kDispatchPackets && dispatchedBytes < kDispatchBytes) {
        if (pendingBytes() < 4) break;
        if (headerDecrypted_ < 4) {
            cipher_.decrypt(inBuf_.data() + inOff_ + headerDecrypted_, 4 - headerDecrypted_);
            headerDecrypted_ = 4;
        }
        size_t size = ((size_t)inBuf_[inOff_] << 8) | inBuf_[inOff_ + 1];
        if (size < 2) { fail("corrupt packet header"); return; }
        if (pendingBytes() < 2 + size) break;
        Packet p;
        p.opcode = (uint16_t)(inBuf_[inOff_ + 2] | (inBuf_[inOff_ + 3] << 8));
        p.data.assign(inBuf_.begin() + (long)inOff_ + 4, inBuf_.begin() + (long)inOff_ + 2 + (long)size);
        inOff_ += 2 + size;
        headerDecrypted_ = 0;
        bytesIn_ += 2 + size;
        lastRecvMs_ = nowMs();
        ++packetsIn_;
        ++dispatched;
        dispatchedBytes += 2 + size;
        opCounts_[p.opcode]++;
        const State before = state_;
        handle(p);
        if (state_ == State::Failed || state_ == State::Done) return;
        // Entering the world: the server sends the first update objects right behind
        // LOGIN_VERIFY_WORLD, often in the same TCP read. Stop here so the caller can
        // attach the game layer (onPacket) before they are dispatched. Compaction
        // still runs so the buffered burst is framed from the front next time.
        if (before != State::InWorld && state_ == State::InWorld) break;
    }
    if (inOff_ == inBuf_.size()) { inBuf_.clear(); inOff_ = 0; }
    else if (inOff_ >= 65536) {
        inBuf_.erase(inBuf_.begin(), inBuf_.begin() + (long)inOff_);
        inOff_ = 0;
    }
    if (!sock_.flushSend()) { fail("connection lost"); return; }   // replies queued by handle() go out now
    uint64_t now = nowMs();
    if ((state_ == State::InWorld || state_ == State::InQueue) && now - lastPing_ > pingIntervalMs) {
        // keep-alive, as the real client (in queue too: the session is
        // authenticated there, and the pong is what proves it still lives)
        Writer w;
        w.u32(++pingSeq_);
        w.u32(latency_);
        send(CMSG_PING, w.b);
        lastPing_ = pingSent_ = now;
        if (state_ == State::Failed) return;   // send() failed the session
    }
    if (!alive) {
        if (state_ == State::LoggingOut) { fail("logged out"); return; }
        // 6.66: say why - the exact socket error, how long the server had been silent, how many hiccups were ridden out
        std::string why = sock_.closeReason().empty() ? "server closed the connection" : sock_.closeReason();
        why += " (silent " + std::to_string(lastRecvMs_ ? (nowMs() - lastRecvMs_) / 1000 : 0) + " s, last ping " +
               std::to_string(latency_) + " ms, " + std::to_string(sock_.transientErrors()) + " socket hiccups)";
        fail(why);
        return;
    }
    bool waiting = state_ == State::WaitChallenge || state_ == State::WaitAuthResponse ||
                   state_ == State::WaitCharEnum || state_ == State::WaitLogin || state_ == State::LoggingOut ||
                   (state_ == State::CharSelect && (createPending_ || deletePending_));
    if (waiting && deadline_ && now > deadline_) {
        if (state_ == State::LoggingOut) { sock_.close(); state_ = State::Done; }
        else fail("timed out waiting for the world server");
        return;
    }
    // S3-A12: a half-open / silently dead connection in world or in queue
    // times out instead of freezing the player in a dead world forever.
    // Pings go out every pingIntervalMs and any packet (the pong at least)
    // refreshes lastRecvMs_; three missed intervals plus slack is dead.
    // Character select is exempt: idling there is legitimate and silent.
    if ((state_ == State::InWorld || state_ == State::InQueue) && lastRecvMs_) {
        const uint64_t silenceLimit = (uint64_t)pingIntervalMs * 3 + std::min<uint64_t>(15000, std::max<uint64_t>(1000, pingIntervalMs / 2));
        if (now - lastRecvMs_ > silenceLimit)
            fail("the connection timed out (the server stopped answering for " +
                 std::to_string((now - lastRecvMs_) / 1000) + " s)");
    }
}

void WorldClient::completeCinematic() {   // 7.04
    send(CMSG_COMPLETE_CINEMATIC, {});
    ++cinematicsPlayed_;
}

void WorldClient::receiveCinematic(const Bytes& payload) {
    if (playCinematics && payload.size() >= 4) {
        Reader r(payload);
        cinematicPending_ = r.u32();
        if (!cinematicPending_) cinematicPending_ = ~0u;
        return;
    }
    send(CMSG_COMPLETE_CINEMATIC, {});
    ++cinematicsSkipped_;
}

void WorldClient::handle(Packet& p) {
    Reader r(p.data);
    switch (p.opcode) {
        case SMSG_AUTH_CHALLENGE: {
            if (state_ != State::WaitChallenge) return;   // S6-A04: session packets only in their stage
            uint32_t serverSeed = r.u32();
            if (r.bad) { fail("the server sent a truncated auth challenge"); return; }
            uint32_t clientSeed;
            randomBytes((uint8_t*)&clientSeed, 4);
            // digest = SHA1(account | 0u32 | clientSeed | serverSeed | K)
            Writer hin;
            hin.raw(account_.data(), account_.size());
            hin.u32(0);
            hin.u32(clientSeed);
            hin.u32(serverSeed);
            hin.raw(K_);
            Bytes digest = sha1(hin.b);
            // Addon list as the stock 1.12 client sends it (CMaNGOS fingerprints it).
            static const char* addons[] = {"Blizzard_AuctionUI", "Blizzard_BattlefieldMinimap", "Blizzard_BindingUI",
                                           "Blizzard_CombatText", "Blizzard_CraftUI", "Blizzard_GMSurveyUI",
                                           "Blizzard_InspectUI", "Blizzard_MacroUI", "Blizzard_RaidUI",
                                           "Blizzard_TalentUI", "Blizzard_TradeSkillUI", "Blizzard_TrainerUI"};
            Writer ad;
            for (const char* a : addons) { ad.cstr(a); ad.u8(1); ad.u32(0x4C1C776D); ad.u32(0); }
            Writer w;
            w.u32(ver_.worldBuild ? ver_.worldBuild : ver_.build);
            w.u32(0);   // server id
            w.cstr(account_);
            w.u32(clientSeed);
            w.raw(digest);
            w.u32((uint32_t)ad.b.size());
            w.raw(zlibStored(ad.b));
            send(CMSG_AUTH_SESSION, w.b);
            cipher_.init(K_);   // everything after AUTH_SESSION has encrypted headers
            tStep_ = nowMs();
            state_ = State::WaitAuthResponse;
            deadline_ = nowMs() + kTimeoutMs;
            return;
        }
        case SMSG_AUTH_RESPONSE: {
            // S6-A04: only while awaiting it (queue position updates repeat
            // it in queue); a replay mid-world changes nothing.
            if (state_ != State::WaitAuthResponse && state_ != State::InQueue) return;
            uint8_t code = r.u8();
            if (r.bad) { fail("the server sent a truncated auth response"); return; }
            if (code == AUTH_OK) {
                t_.worldAuth = (double)(nowMs() - tStep_);
                requestCharacters();
            } else if (code == AUTH_WAIT_QUEUE) {
                const uint32_t pos = r.u32();   // position in the login queue
                if (r.bad) { fail("the server sent a truncated auth response"); return; }
                queuePos_ = pos;
                if (state_ != State::InQueue) lastPing_ = nowMs();
                state_ = State::InQueue;
            } else {
                fail(std::string("world server refused: ") + worldAuthResultText(code));
            }
            return;
        }
        case SMSG_CHAR_ENUM: {
            if (state_ != State::WaitCharEnum) return;   // S6-A04
            uint8_t count = r.u8();
            // S6-A03: the list commits whole or not at all: a truncated
            // body, a zero/duplicate GUID or an over-long name is a plain
            // failure and the previous list stands, never a usable prefix.
            std::vector<Character> list;
            bool ok = !r.bad && count <= 64;
            for (uint8_t i = 0; ok && i < count; ++i) {
                Character c;
                c.guid = r.u64();
                const std::string rawName = r.cstr();
                c.name = identity::sanitizeDisplayName(rawName, identity::kMaxCharacterNameBytes);
                if (c.name.empty()) c.name = "Unknown";   // still selectable by guid, never blank
                c.race = r.u8(); c.cls = r.u8(); c.gender = r.u8();
                c.skin = r.u8(); c.face = r.u8(); c.hairStyle = r.u8(); c.hairColor = r.u8(); c.facialHair = r.u8();
                c.level = r.u8();
                c.zone = r.u32(); c.map = r.u32();
                c.x = r.f32(); c.y = r.f32(); c.z = r.f32();
                c.guild = r.u32(); c.flags = r.u32();
                c.firstLogin = r.u8() != 0;
                r.skip(12);   // pet display, level, family
                for (int k = 0; k < 20; ++k) { c.equipDisplay[k] = r.u32(); c.equipInv[k] = r.u8(); }
                if (!validPosition(c.x, c.y, c.z)) c.x = c.y = c.z = 0;   // display only; never carry a NaN pose into login
                if (r.bad || !c.guid || rawName.size() > identity::kMaxCharacterNameBytes) { ok = false; break; }
                for (const Character& have : list)
                    if (have.guid == c.guid) ok = false;
                if (ok) list.push_back(c);
            }
            if (!ok) { fail("the server sent a malformed character list"); return; }
            chars_ = std::move(list);
            t_.charEnum = (double)(nowMs() - tStep_);
            state_ = State::CharSelect;
            deadline_ = 0;
            return;
        }
        case SMSG_CHAR_CREATE: {   // u8 result; a new character: the list again
            if (state_ != State::CharSelect || !createPending_) return;   // S6-A04: unsolicited/replayed
            createPending_ = false;
            createResult_ = r.u8();
            if (r.bad) { createResult_ = -1; fail("the server sent a truncated character-create result"); return; }
            if (createResult_ == CHAR_CREATE_SUCCESS) requestCharacters();
            else deadline_ = 0;
            return;
        }
        case SMSG_CHAR_DELETE: {
            if (state_ != State::CharSelect || !deletePending_) return;
            deletePending_ = false;
            deleteResult_ = r.u8();
            if (r.bad) { deleteResult_ = -1; fail("the server sent a truncated character-delete result"); return; }
            if (deleteResult_ == CHAR_DELETE_SUCCESS) requestCharacters();
            else deadline_ = 0;
            return;
        }
        case SMSG_CHARACTER_LOGIN_FAILED:
            if (state_ != State::WaitLogin) return;
            fail("character login failed (code " + std::to_string(r.u8()) + ")");
            return;
        case SMSG_LOGIN_VERIFY_WORLD: {
            if (state_ != State::WaitLogin) return;   // S6-A04: a replay must not re-enter the world at map 0
            const uint32_t loginMap = r.u32();
            const float lx = r.f32(), ly = r.f32(), lz = r.f32(), lo = r.f32();
            if (r.bad || !validPose(lx, ly, lz, lo)) { fail("the server sent an invalid position"); return; }
            map_ = loginMap;
            pos_[0] = lx; pos_[1] = ly; pos_[2] = lz;
            orient_ = lo;
            t_.enterWorld = (double)(nowMs() - tStep_);
            state_ = State::InWorld;
            lastPing_ = nowMs();
            return;
        }
        case SMSG_TRIGGER_CINEMATIC:
            // 6.86: a new character's intro. We do not play it: say it is over at once. Until CMSG_COMPLETE_CINEMATIC the server
            // (vmangos Player::UpdateCinematic) keeps the player's view on a camera far away along the intro's path, so the
            // creatures next to the player behave as if he were not there: they evade and heal at once when attacked. Relogging
            // "fixed" it because the intro only plays on the first login.
            // 7.04: a client that plays intros (playCinematics, the 3DS with cinematics.txt) takes the sequence id and says
            // it is over itself (completeCinematic) - when the flight ends or is skipped
            if (state_ != State::InWorld && state_ != State::WaitLogin) return;   // S6-A04
            receiveCinematic(p.data);
            break;   // passed on to onPacket too
        case SMSG_WARDEN_DATA:
            wardenSeen_ = true;
            break;   // passed on to onPacket; deliberately not answered
        case SMSG_PONG: {
            const uint32_t seq = r.u32();
            if (!r.bad && pingSent_ && seq == pingSeq_) {
                latency_ = (uint32_t)(nowMs() - pingSent_);
                latMin_ = pongs_ ? std::min(latMin_, latency_) : latency_;
                latMax_ = std::max(latMax_, latency_);
                latSum_ += latency_;
                ++pongs_;
                pingSent_ = 0;
            }
            return;
        }
        case SMSG_LOGOUT_RESPONSE: {
            if (state_ != State::LoggingOut) return;   // (a late answer after a cancel)
            const uint32_t logoutCode = r.u32();
            if (r.bad) return;
            if (logoutCode != 0) {
                state_ = State::InWorld;
                logoutToChars_ = false;
                logoutRefused_ = true;
                err_ = "logout refused (in combat?)";
            }
            return;
        }
        case SMSG_LOGOUT_COMPLETE:
            if (state_ != State::LoggingOut) return;
            if (logoutToChars_) {
                // Back at character select on the same connection: ask for the list again.
                logoutToChars_ = false;
                requestCharacters();
                return;
            }
            sock_.close();
            state_ = State::Done;
            return;
        default:
            break;
    }
    if (onPacket) onPacket(p);
}

// ================================================================== text
const char* raceName(uint8_t r) {
    static const char* n[] = {"?", "Human", "Orc", "Dwarf", "Night Elf", "Undead", "Tauren", "Gnome", "Troll", "Goblin", "High Elf"};
    return r < 11 ? n[r] : "?";
}

const char* className(uint8_t c) {
    static const char* n[] = {"?", "Warrior", "Paladin", "Hunter", "Rogue", "Priest", "?", "Shaman", "Mage", "Warlock", "?", "Druid"};
    return c < 12 ? n[c] : "?";
}

const char* authResultText(uint8_t code) {
    switch (code) {
        case 0x03: return "account banned";
        case 0x04: return "unknown account";
        case 0x05: return "incorrect password";
        case 0x06: return "account already online";
        case 0x07: return "no game time";
        case 0x08: return "server busy";
        case 0x09: return "client version not accepted (try the other Protocol setting: 1.12 / Turtle 1.18)";
        case 0x0A: return "client needs an update";
        case 0x0C: return "account suspended";
        case 0x0D: return "access denied";
        default: return "login failed";
    }
}

const char* charCreateResultText(uint8_t code) {
    switch (code) {
        case 0x2D: return "Creating character...";
        case 0x2E: return "Character created";
        case 0x2F: return "Error creating character";
        case 0x30: return "Character creation failed";
        case 0x31: return "That name is unavailable";
        case 0x32: return "Creation of that race and/or class is currently disabled";
        case 0x33: return "You cannot have characters of both factions on a PvP realm";
        case 0x34: return "The server has reached its character limit";
        case 0x35: return "You already have the maximum number of characters";
        case 0x36: return "The server is currently queued";
        case 0x37: return "Only players who have characters on this realm may create here";
        case 0x45: return "Enter a name for your character";
        case 0x46: return "Names must be at least 2 characters long";
        case 0x47: return "Names must be no more than 12 characters long";
        case 0x48: return "Names can only contain letters";
        case 0x49: return "Names must contain only one language";
        case 0x4A: return "That name contains mature language";
        case 0x4B: return "That name is unavailable";
        case 0x4C: return "You cannot use an apostrophe";
        case 0x4D: return "You can only have one apostrophe";
        case 0x4E: return "You cannot use the same letter three times consecutively";
        case 0x4F: return "You cannot use spaces in names";
        default: return "Character creation failed";
    }
}

const char* charDeleteResultText(uint8_t code) {
    switch (code) {
        case 0x39: return "Character deleted";
        case 0x3A: return "Character deletion failed";
        case 0x3B: return "Character is locked for transfer";
        default: return "Character deletion failed";
    }
}

const char* worldAuthResultText(uint8_t code) {
    switch (code) {
        case 0x0D: return "auth failed";
        case 0x0E: return "rejected";
        case 0x0F: return "bad server proof";
        case 0x10: return "realm unavailable";
        case 0x11: return "system error";
        case 0x14: return "version mismatch";
        case 0x15: return "unknown account";
        case 0x16: return "incorrect password";
        case 0x17: return "session expired";
        case 0x18: return "server shutting down";
        case 0x19: return "already logging in";
        case 0x1C: return "banned";
        case 0x1D: return "already online";
        case 0x1F: return "database busy";
        case 0x20: return "suspended";
        default: return "refused";
    }
}

}  // namespace w3n
