// offline_raid.cpp — WoWVita batch H: raids in single player.
//   Companions stay four (hired, saved). A raid instead fills, as you enter it, with temporary raid allies: a mix of
//   tanks, healers and damage dealers at your level, in groups of five after yours (World slots 4..38). They are not
//   saved and leave when you leave the raid (a wipe and a run back in brings a fresh raid). Realm rules: Raid.Allies
//   (on), Raid.Size (the most the raid holds, the raid's own player limit at most) and Raid.Lockouts (off: a raid
//   resets like a dungeon; on: its bosses stay dead until the raid's 7 / 5 / 3 day reset).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>

#include "offline_options.hpp"
#include "offline_server.hpp"

namespace w3n {
namespace offline {

namespace {
// names for allies: two syllables, so 35 differ
const char* const kHead[] = {"Ar", "Bel", "Cor", "Dra", "El", "Fen", "Gor", "Hal", "Ith", "Jor", "Kel", "Lor", "Mar", "Nor",
                             "Or", "Per", "Quel", "Ran", "Sol", "Tor", "Ul", "Val", "Wyn", "Yor", "Zan"};
const char* const kTail[] = {"ak", "ion", "eth", "rin", "dor", "wen", "ras", "ith", "mar", "ul", "eon", "ira", "an", "us"};

struct Want { uint8_t cls; Role role; };
}  // namespace

std::vector<OfflineSaveData::RaidLock>& OfflineSession::locks() { return save_.rosterLocks[(size_t)std::min<int>(3, std::max<int>(0, save_.active))]; }
const std::vector<OfflineSaveData::RaidLock>& OfflineSession::locks() const { return save_.rosterLocks[(size_t)std::min<int>(3, std::max<int>(0, save_.active))]; }

// The raid a map is (0: none) and how many it holds here
int OfflineSession::raidSizeFor(uint32_t map) const {
    if (!data_) return 0;
    auto mi = data_->mapInfo.find(map);
    if (mi == data_->mapInfo.end() || mi->second.type != 2) return 0;
    const int limit = mi->second.playerLimit ? mi->second.playerLimit : 40;
    return std::max(5, std::min(limit, (int)std::lround(g_realm.raidSize)));
}

void OfflineSession::releaseRaidAllies() {
    int n = 0;
    for (int i = kRaidAlly0; i < kMaxGroup; ++i) {
        const Entity* b = world_.bot(i);
        if (!b) continue;
        if (target_ == b->guid) target_ = 0;
        world_.dismissBot(i);
        ++n;
    }
    if (n && trace) trace(("raid allies leave: " + std::to_string(n)).c_str());
}

// Fill the raid to its size: tanks, healers, then melee and ranged damage, by what the party already has
int OfflineSession::fillRaidAllies(uint32_t map, uint32_t nowMs) {
    const int size = raidSizeFor(map);
    if (!size || !g_realm.raidAllies || !data_) return 0;
    const Entity* me = world_.player();
    if (!me) return 0;
    const bool horde = playerHorde();
    int have = 1 + world_.groupCount();
    if (have >= size) return 0;
    // what the group has
    int tanks = 0, heals = 0, melee = 0;
    for (int i = 0; i < kMaxGroup; ++i)
        if (const Entity* b = world_.bot(i)) {
            tanks += b->botRole == (uint8_t)Role::Tank;
            heals += b->botRole == (uint8_t)Role::Healer;
            melee += b->botRole == (uint8_t)Role::Dps;
        }
    {   // the player by class (a warrior tanks in a raid less often than it fights; count healers' classes as healers)
        const uint8_t c = world_.playerProfile().cls;
        if (c == 5) ++heals;
    }
    const int wantTanks = std::max(1, size / 10), wantHeals = std::max(2, size / 4);
    const int wantMelee = (size - wantTanks - wantHeals) / 2;
    std::vector<Want> plan;
    static const uint8_t kHealA[] = {5, 2, 11, 5}, kHealH[] = {5, 7, 11, 5};
    static const uint8_t kMeleeA[] = {4, 1, 4, 2, 11}, kMeleeH[] = {4, 1, 4, 7, 11};
    static const uint8_t kRanged[] = {8, 9, 3, 8, 5};
    int k = 0;
    for (; tanks < wantTanks && have + (int)plan.size() < size; ++tanks) plan.push_back({(uint8_t)(k++ % 4 == 3 ? 11 : 1), Role::Tank});
    k = 0;
    for (; heals < wantHeals && have + (int)plan.size() < size; ++heals) { const uint8_t c = horde ? kHealH[k % 4] : kHealA[k % 4]; ++k; plan.push_back({c, Role::Healer}); }
    k = 0;
    for (; melee < wantMelee && have + (int)plan.size() < size; ++melee) { const uint8_t c = horde ? kMeleeH[k % 5] : kMeleeA[k % 5]; ++k; plan.push_back({c, Role::Dps}); }
    k = 0;
    while (have + (int)plan.size() < size) plan.push_back({kRanged[k++ % 5], Role::Caster});
    int made = 0, slot = kRaidAlly0;
    for (const Want& w : plan) {
        while (slot < kMaxGroup && world_.bot(slot)) ++slot;
        if (slot >= kMaxGroup) break;
        Role r = w.role;
        if (!companionCanFill(w.cls, r)) r = companionDefaultRole(w.cls);
        const unsigned seed = (unsigned)(slot * 7 + w.cls * 13 + (unsigned)(map & 0xFF));
        std::string name = std::string(kHead[seed % 25]) + kTail[(seed / 25 + slot) % 14];
        bool taken = world_.playerProfile().name == name;
        for (int i = 0; i < kMaxGroup && !taken; ++i) taken = world_.bot(i) && world_.botProfile(i).name == name;
        if (taken) name += kTail[(unsigned)slot % 14];
        CharacterProfile p;
        if (!companionProfile(*data_, w.cls, r, 0, (uint8_t)(slot & 1), me->level, name, p, -1, horde)) continue;
        if (!world_.hireBot(slot, p, nowMs)) break;
        world_.botProfile(slot).skinLook[0] = 3;   // (a raid ally: not saved, leaves with the raid)
        if (Entity* b = world_.bot(slot)) {   // a raid's ranks around the door: rings of eight behind us
            const int at = slot - kRaidAlly0;
            const float ring = 4.0f + 2.5f * (float)(at / 8), a = (float)(at % 8) * 0.785f + 0.4f * (float)(at / 8);
            world_.setPosition(*b, me->x + std::cos(a) * ring, me->y + std::sin(a) * ring, me->z, me->o);
        }
        ++made;
    }
    if (made) sendChat(0x0A, 0, "Raid: " + std::to_string(made) + " allies join you for this raid (" +
                                    std::to_string(1 + world_.groupCount()) + " of " + std::to_string(size) +
                                    "). They leave when you leave.");
    if (trace) trace(("raid allies: " + std::to_string(made) + " for map " + std::to_string(map)).c_str());
    return made;
}

// Called after a map change (and at login): allies for a raid, gone elsewhere
void OfflineSession::raidAlliesForMap(uint32_t map, uint32_t nowMs) {
    if (!raidSizeFor(map)) { releaseRaidAllies(); raidWarnMap_ = 0; raidWarned_ = 0; return; }
    fillRaidAllies(map, nowMs);
    sendRaidResetWarning(map, true);   // remainders 21: the welcome / warning on zoning in
}

// remainders 21 (T6): SMSG_RAID_INSTANCE_MESSAGE - on entering a raid the original says when it
// resets (Player::SendInstanceResetWarning: welcome past an hour, then hour/minute warnings),
// and the reset scheduler warns again at 3600 / 900 / 300 / 60 s left while you are inside
// (DungeonResetScheduler::resetEventTypeDelay). The client already renders the packet; the
// offline server never sent it. Only with Raid.Lockouts on: with the rule off there is no
// saved instance to warn about.
int64_t OfflineSession::raidResetAt(uint32_t map, int64_t now) const {
    for (const OfflineSaveData::RaidLock& l : locks())
        if (l.map == map && l.resetAt > now) return l.resetAt;   // a saved lock's own expiry
    return raidResetTime(map, now);
}

void OfflineSession::sendRaidResetWarning(uint32_t map, bool entry) {
    if (!g_realm.raidLockouts || !raidResetDays(map)) return;
    const int64_t now = (int64_t)std::time(nullptr);
    const int64_t left = raidResetAt(map, now) - now;
    if (left <= 0) return;
    uint32_t type;
    if (left > 3600) type = 4;         // RAID_INSTANCE_WELCOME
    else if (left > 900) type = 1;     // RAID_INSTANCE_WARNING_HOURS
    else if (left > 300) type = 2;     // RAID_INSTANCE_WARNING_MIN
    else type = 3;                     // RAID_INSTANCE_WARNING_MIN_SOON
    if (entry) {   // thresholds already inside are covered by this message, not repeated
        raidWarnMap_ = map;
        raidWarned_ = 0;
        const int64_t thr[4] = {3600, 900, 300, 60};
        for (int i = 0; i < 4; ++i) if (left <= thr[i]) raidWarned_ |= (uint8_t)(1u << i);
    }
    Writer w;
    w.u32(type); w.u32(map); w.u32((uint32_t)left);
    send(0x2FA, w.b);
}

void OfflineSession::raidResetTick() {
    if (!g_realm.raidLockouts || raidWarnMap_ != mapId_ || !raidResetDays(mapId_)) return;
    const int64_t now = (int64_t)std::time(nullptr);
    const int64_t left = raidResetAt(mapId_, now) - now;
    if (left <= 0) { raidWarned_ = 0xF; return; }
    const int64_t thr[4] = {3600, 900, 300, 60};
    for (int i = 0; i < 4; ++i)
        if (left <= thr[i] && !(raidWarned_ & (1u << i))) {
            raidWarned_ |= (uint8_t)(1u << i);
            sendRaidResetWarning(mapId_, false);
        }
}

void OfflineSession::applyRaidLocks(uint32_t map) {
    world_.lockedSpawns.clear();
    world_.scriptedDone_.clear();
    if (!g_realm.raidLockouts) return;
    const int64_t now = (int64_t)std::time(nullptr);
    for (const OfflineSaveData::RaidLock& l : locks())
        if (l.map == map && l.resetAt > now)
            for (uint32_t x : l.dead) {
                if (x & 0x80000000u) world_.scriptedDone_.push_back(x & 0x7FFFFFFFu);   // a scripted boss (its entry)
                else world_.lockedSpawns.insert(x);
            }
}

// Parity item 9: what the save keeps of the instances. The World gathers the state; a raid's save expires at its reset
// day (the lock's own expiry, or the next global reset), like vMaNGOS' weekly / 3 / 5 day raid reset, and not when the
// 30 minute soft rule says; the soft time stays in softAt (trash and doors).
std::vector<SavedInstance> OfflineSession::exportInstances() {
    const int64_t now = (int64_t)std::time(nullptr);
    std::vector<SavedInstance> v = world_.exportInstances(world_.nowMs(), now);
    for (SavedInstance& s : v)
        if (raidResetDays(s.map)) s.resetAt = raidResetAt(s.map, now);
    return v;
}

// after the map change: the doors of the bosses under a lockout stay open
void OfflineSession::openLockedDoors() {
    if (!data_) return;
    for (uint32_t idx : world_.lockedSpawns)
        if (idx < data_->spawns.size()) world_.openBossDoors(data_->spawns[idx].entry);
}

// ---- lockouts (Raid.Lockouts): the raid's bosses that died, until its reset
uint32_t OfflineSession::raidResetDays(uint32_t map) const {
    if (!data_) return 0;
    auto mi = data_->mapInfo.find(map);
    if (mi == data_->mapInfo.end() || mi->second.type != 2) return 0;
    return mi->second.resetDelay ? mi->second.resetDelay : 7;
}

// vMaNGOS resets raids at Instance.ResetTimeHour (stock 4) on fixed days, counted from a common
// start (DungeonResetScheduler: the day boundary plus that hour); here: the next multiple of the
// period's days from 2005-01-04 (a Tuesday) 04:00 UTC - remainders 21 moved it from 09:00, which
// matched no stock setting. Locks already saved keep their own expiry.
int64_t OfflineSession::raidResetTime(uint32_t map, int64_t now) const {
    const uint32_t days = raidResetDays(map);
    if (!days) return 0;
    const int64_t base = 1104811200;   // 2005-01-04 04:00 UTC
    const int64_t period = (int64_t)days * 86400;
    return base + ((now - base) / period + 1) * period;
}

bool OfflineSession::raidBossLocked(uint32_t map, uint32_t spawnIndex) const {
    if (!g_realm.raidLockouts) return false;
    const int64_t now = (int64_t)std::time(nullptr);
    for (const OfflineSaveData::RaidLock& l : locks())
        if (l.map == map && l.resetAt > now && std::find(l.dead.begin(), l.dead.end(), spawnIndex) != l.dead.end()) return true;
    return false;
}

void OfflineSession::raidBossDied(uint32_t map, uint32_t spawnIndex) {
    // T6: record the kill even with Raid.Lockouts off, so turning the rule on binds the bosses already
    // dead this reset (retro-binding); applyRaidLocks/raidBossLocked stay gated on the rule itself.
    if (!raidResetDays(map)) return;
    const int64_t now = (int64_t)std::time(nullptr);
    locks().erase(std::remove_if(locks().begin(), locks().end(),
                                         [&](const OfflineSaveData::RaidLock& l) { return l.resetAt <= now; }),
                          locks().end());
    OfflineSaveData::RaidLock* lk = nullptr;
    for (OfflineSaveData::RaidLock& l : locks()) if (l.map == map) lk = &l;
    if (!lk) { locks().push_back(OfflineSaveData::RaidLock{map, raidResetTime(map, now), {}}); lk = &locks().back(); }
    if (std::find(lk->dead.begin(), lk->dead.end(), spawnIndex) == lk->dead.end()) lk->dead.push_back(spawnIndex);
    saveSoon_ = true;
}

std::string OfflineSession::raidLockText() const {
    const int64_t now = (int64_t)std::time(nullptr);
    std::string out;
    for (const OfflineSaveData::RaidLock& l : locks()) {
        if (l.resetAt <= now) continue;
        auto mi = data_ ? data_->mapInfo.find(l.map) : decltype(data_->mapInfo.end()){};
        const std::string nm = data_ && mi != data_->mapInfo.end() ? mi->second.name : std::to_string(l.map);
        const int64_t left = l.resetAt - now;
        char b[128];
        snprintf(b, sizeof b, "%s: %u boss%s dead, resets in %dd %dh", nm.c_str(), (unsigned)l.dead.size(),
                 l.dead.size() == 1 ? "" : "es", (int)(left / 86400), (int)(left % 86400 / 3600));
        out += (out.empty() ? "" : "; ") + std::string(b);
    }
    return out.empty() ? "No raid lockouts." : out;
}

}  // namespace offline
}  // namespace w3n
