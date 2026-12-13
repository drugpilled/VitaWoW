// offline_raid.cpp — WoWVita batch H: raids in single player.
//   Everyday mercenaries use the four standard party slots. A separate 15-member contract is saved in the raid reserve
//   and deployed only inside raid instances, up to the instance's Raid.Size. Realm rules also control whether the
//   contract deploys (Raid.Allies) and whether bosses remain dead until the raid's reset (Raid.Lockouts).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>

#include "offline_options.hpp"
#include "offline_server.hpp"

namespace w3n {
namespace offline {

namespace {
// names for allies: two syllables, so raid members differ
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
    return std::max(5, std::min({limit, kRaidPartyLimit, (int)std::lround(g_realm.raidSize)}));
}

void OfflineSession::releaseRaidAllies() {
    syncQuestCompanions();
    int n = 0;
    for (int i = kRaidAlly0; i < kMaxGroup; ++i) {
        const Entity* b = world_.bot(i);
        if (!b) continue;
        if (target_ == b->guid) target_ = 0;
        if (!world_.botProfile(i).skinLook[2] && world_.botProfile(i).skinLook[0] != kCompanionProfileStartWithFour && i - kRaidAlly0 < kRaidReserveCount) {
            world_.syncProfileFromEntity(i + 1);
            save_.raidParty[(size_t)(i - kRaidAlly0)] = world_.botProfile(i);
        }
        world_.dismissBot(i);
        ++n;
    }
    if (n && trace) trace(("raid party leaves: " + std::to_string(n)).c_str());
}

bool OfflineSession::hasRaidParty() const {
    return std::any_of(save_.raidParty.begin(), save_.raidParty.end(), [](const CharacterProfile& p) { return p.used; });
}

// A raid contract reserves 15 generated raiders; player + four everyday companions + reserve = a 20-person raid.
bool OfflineSession::hireRaidParty(uint16_t level, uint32_t nowMs) {
    (void)nowMs;
    auto say = [&](const std::string& t) { sendChat(0x0A, 0, t); };
    if (hasRaidParty()) { say("Raid: you already hold a raiding-party contract."); return false; }
    const Entity* me = world_.player();
    if (!me || !data_) return false;
    if (!level || level > me->level) level = me->level;
    const uint32_t cost = raidPartyHireCost(level);
    if (me->money < cost) { say("Raid: the 15-member contract costs " + money(cost) + "; you do not have enough."); return false; }

    const bool horde = playerHorde();
    static const uint8_t tank[] = {1, 1, 11, 1};
    static const uint8_t healA[] = {5, 2, 11, 5}, healH[] = {5, 7, 11, 5};
    static const uint8_t meleeA[] = {4, 1, 4, 2, 11}, meleeH[] = {4, 1, 4, 7, 11};
    static const uint8_t ranged[] = {8, 9, 3, 8, 5};
    std::vector<Want> plan;
    size_t ti = 0, hi = 0, mi = 0, ri = 0;
    const size_t tankCount = 2, healCount = 4, meleeCount = 5, rangedCount = 4;
    while (plan.size() < kRaidActiveReserveCount) {
        if (ti < tankCount && plan.size() < kRaidActiveReserveCount) plan.push_back({tank[ti++ % 4], Role::Tank});
        if (hi < healCount && plan.size() < kRaidActiveReserveCount) { plan.push_back({horde ? healH[hi % 4] : healA[hi % 4], Role::Healer}); ++hi; }
        if (mi < meleeCount && plan.size() < kRaidActiveReserveCount) { plan.push_back({horde ? meleeH[mi % 5] : meleeA[mi % 5], Role::Dps}); ++mi; }
        if (ri < rangedCount && plan.size() < kRaidActiveReserveCount) { plan.push_back({ranged[ri % 5], Role::Caster}); ++ri; }
    }
    save_.raidParty.fill(CharacterProfile());
    for (int i = 0; i < kRaidActiveReserveCount; ++i) {
        const Want& w = plan[(size_t)i];
        const Role role = companionCanFill(w.cls, w.role) ? w.role : companionDefaultRole(w.cls);
        const unsigned seed = (unsigned)(i * 7 + w.cls * 13);
        const std::string name = std::string(kHead[seed % 25]) + kTail[(seed / 25 + (unsigned)i) % 14] + std::to_string(i + 1);
        CharacterProfile p;
        if (!companionProfile(*data_, w.cls, role, 0, (uint8_t)(i & 1), level, name, p, -1, horde)) {
            save_.raidParty.fill(CharacterProfile());
            say("Raid: the pack could not prepare the complete raiding party.");
            return false;
        }
        p.skinLook[0] = kCompanionProfileMercenary;
        p.equipment.fill(0);
        p.bagCount = 0;
        const CharacterProfile& playerProfile = world_.playerProfile();
        p.mapId = playerProfile.mapId;
        p.zoneId = playerProfile.zoneId;
        save_.raidParty[(size_t)i] = p;
    }
    world_.player()->money -= cost;
    sendSelfFields();
    say("Raid: a generated 15-member raiding party is under contract for " + money(cost) + ". They join only inside raid locations.");
    saveSoon_ = true;
    if (trace) trace(("raid party hired: 15 mercenaries at level " + std::to_string(level)).c_str());
    return true;
}

void OfflineSession::endRaidParty(uint32_t nowMs) {
    syncQuestCompanions();
    for (int i = kRaidAlly0; i < kMaxGroup; ++i) {
        const Entity* b = world_.bot(i);
        if (!b || world_.botProfile(i).skinLook[2]) continue;
        const uint64_t guid = b->guid;
        if (target_ == guid) target_ = 0;
        world_.dismissBot(i);
        Writer w; w.u64(guid); send(0x0AA, w.b);
    }
    save_.raidParty.fill(CharacterProfile());
    sendPartyList();
    sendPartyStats();
    sendChat(0x0A, 0, "Raid: the raiding-party contract has ended.");
    saveSoon_ = true;
}

// Deploy the hired reserve up to the raid's size
int OfflineSession::fillRaidAllies(uint32_t map, uint32_t nowMs) {
    const int size = raidSizeFor(map);
    if (!size || !g_realm.raidAllies) return 0;
    const Entity* me = world_.player();
    if (!me) return 0;
    int made = 0;
    for (const auto& q : save_.rosterCompanions[save_.active]) {
        if (q.companionAssignment != 2 || 1 + world_.groupCount() >= size) continue;
        bool present=false;
        for(int i=0;i<kMaxGroup;++i) if(world_.bot(i) && world_.botProfile(i).skinLook[2]==q.skinLook[2]) present=true;
        if(present) continue;
        for(int slot=kRaidAlly0;slot<kRaidAlly0+kRaidActiveReserveCount;++slot) if(!world_.bot(slot) && !world_.pseudoplayer(slot)) {
            if(world_.hireBot(slot,q,nowMs,false)) ++made;
            break;
        }
    }

    for (int i = 0; i < kRaidActiveReserveCount && 1 + world_.groupCount() < size; ++i) {
        if (!save_.raidParty[(size_t)i].used) continue;
        int slot = -1;
        for (int s = kRaidAlly0; s < kRaidAlly0 + kRaidActiveReserveCount; ++s)
            if (!world_.bot(s) && !world_.pseudoplayer(s)) { slot = s; break; }
        if (slot < 0) break;
        if (!world_.hireBot(slot, save_.raidParty[(size_t)i], nowMs, true)) break;
        if (Entity* b = world_.bot(slot)) {
            const float ring = 4.0f + 2.5f * (float)(i / 8), a = (float)(i % 8) * 0.785f + 0.4f * (float)(i / 8);
            world_.setPosition(*b, me->x + std::cos(a) * ring, me->y + std::sin(a) * ring, me->z, me->o);
        }
        ++made;
    }
    if (made) sendChat(0x0A, 0, "Raid: " + std::to_string(made) + " contracted raiders join you (" +
                                    std::to_string(1 + world_.groupCount()) + " of " + std::to_string(size) + ").");
    if (trace) trace(("raid contract deployed: " + std::to_string(made) + " for map " + std::to_string(map)).c_str());
    return made;
}

// Called after a map change (and at login): deploy the reserve inside raids, save it back outside
void OfflineSession::raidAlliesForMap(uint32_t map, uint32_t nowMs) {
    releaseRaidAllies();
    if (!raidSizeFor(map)) return;
    fillRaidAllies(map, nowMs);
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

// vMaNGOS resets raids at a fixed hour on fixed days, counted from a common start; here: the next multiple of the
// period's days from 2005-01-04 (a Tuesday) 09:00 local
int64_t OfflineSession::raidResetTime(uint32_t map, int64_t now) const {
    const uint32_t days = raidResetDays(map);
    if (!days) return 0;
    const int64_t base = 1104829200;   // 2005-01-04 09:00 UTC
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
    if (!g_realm.raidLockouts || !raidResetDays(map)) return;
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

