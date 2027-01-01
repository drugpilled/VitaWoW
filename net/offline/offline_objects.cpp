// offline_objects.cpp — WoWVita: world objects in the offline core. Doors, chests, quest objects, quest givers,
// decorations ... from the pack's GOBJ section, around the player only (their own pool, like the creatures' grid).
// Pooled spawns (chests, herbs, ore) show max_limit of each pool at a time; a looted one goes and another member of its
// pool comes after its respawn time. Using one: loot, a quest credit, its quest windows, or a door / button turning.
#include <algorithm>
#include <cmath>
#include <ctime>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr float kGoCell = 64.0f;
constexpr float kGoAppear = 100.0f, kGoVanish = 130.0f;
// Issue #28 item 4: vMaNGOS GameObject::IsAtInteractDistance measures to the object's display box, which the server here does
// not have; the client measures to the drawn model's box (GameSession::objectReach), so the server only refuses what is
// clearly out of reach of any object's footprint (a lever or chest set in a wall, a big crate: their origin is metres
// from where you stand).
constexpr float kGoUseRange = 11.0f;
inline bool tramCarriage(uint32_t entry) { return entry >= 176080 && entry <= 176085; }
inline int64_t goKey(int cx, int cy) { return ((int64_t)cx << 32) ^ (int64_t)(uint32_t)cy; }
inline int goCellOf(float v) { return (int)std::floor(v / kGoCell); }
inline float d2(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
constexpr uint32_t kGoQuestGiver = 2, kGoChest = 3, kGoGoober = 10, kGoDoor = 0, kGoButton = 1;
}  // namespace

bool World::goUseRequirementMet(const Entity& go) {
    if (!data_ || go.goSpawn < 0 || (size_t)go.goSpawn >= data_->goSpawnGuid.size()) return true;
    const auto it = data_->goRequirements.find(data_->goSpawnGuid[(size_t)go.goSpawn]);
    if (it == data_->goRequirements.end()) return true;
    if (it->second.type == 0) {   // GOBJ_REQUIRE_DEAD_CREATURE: refused while that creature lives (unloaded: met, as upstream)
        Entity* crea = spawnEntity(it->second.reqGuid);
        return !crea || !crea->alive();
    }
    if (it->second.type == 1) {   // GOBJ_REQUIRE_ACTIVE_OBJECT: refused until that object is GO_STATE_ACTIVE (0)
        const auto gi = data_->goSpawnByGuid.find(it->second.reqGuid);
        if (gi == data_->goSpawnByGuid.end()) return true;
        for (Entity& e : goPool_)
            if (e.used && e.objType == 5 && e.goSpawn == (int32_t)gi->second) return e.goState == 0;
        return true;   // not loaded: upstream's GetGameObject misses the same way
    }
    return true;
}

int World::pickGoPoolMember(const std::vector<uint32_t>& candidates, uint32_t pool, Rng& r) const {
    if (candidates.empty() || !data_) return -1;
    const auto pm = data_->goPools.find(pool);
    const uint16_t maxLimit = pm != data_->goPools.end() ? pm->second : 1;
    auto chanceOf = [&](uint32_t idx) {
        if (idx >= data_->goSpawnGuid.size()) return 0.0f;
        const auto it = data_->goPoolExtra.find(data_->goSpawnGuid[idx]);
        return it != data_->goPoolExtra.end() ? it->second.chance : 0.0f;
    };
    // PoolGroup::AddEntry: explicit chances only count in a one-at-a-time pool
    if (maxLimit == 1) {
        bool anyExplicit = false;
        for (uint32_t c : candidates) anyExplicit = anyExplicit || chanceOf(c) != 0;
        if (anyExplicit) {
            float roll = (float)r.below(100000) / 1000.0f;   // rand_chance()
            for (uint32_t c : candidates) {
                const float ch = chanceOf(c);
                if (!ch) continue;
                roll -= ch;
                if (roll < 0) return (int)c;
            }
            std::vector<uint32_t> equal;
            for (uint32_t c : candidates) if (!chanceOf(c)) equal.push_back(c);
            if (equal.empty()) return -1;   // the roll fell past every explicit chance
            return (int)equal[(size_t)r.below((uint32_t)equal.size())];
        }
    }
    return (int)candidates[(size_t)r.below((uint32_t)candidates.size())];
}

uint32_t World::goRespawnDelayMs(uint32_t spawnIdx) {
    if (!data_ || spawnIdx >= data_->goSpawns.size()) return 300000;
    const uint32_t lo = data_->goSpawns[spawnIdx].respawnMs;
    uint32_t hi = 0;
    if (spawnIdx < data_->goSpawnGuid.size()) {
        const auto it = data_->goPoolExtra.find(data_->goSpawnGuid[spawnIdx]);
        if (it != data_->goPoolExtra.end()) hi = it->second.respawnMaxMs;
    }
    if (hi <= lo) return lo;
    return lo + rng_.below(hi - lo + 1);   // urand(spawntimesecsmin, spawntimesecsmax)
}

Entity* World::gameObject(uint64_t guid) {
    if (!guid) return nullptr;
    for (Entity& e : goPool_)
        if (e.used && e.guid == guid) return &e;
    return nullptr;
}

void World::buildGoCells() {
    const size_t n = data_ ? data_->goSpawns.size() : 0;
    // T5: a same-pack rebuild (continent hop) keeps respawn timers, pool draws and script disables;
    // only the cell index is per-map. A fresh pack/world starts clean.
    const bool preserve = goCellsFor_ == data_ && n && goRespawnAt_.size() == n && goEnabled_.size() == n;
    goCells_.clear();
    goPoolMembers_.clear();
    goCellsFor_ = data_;
    goActive_.assign(n, 0);   // the pool is cleared on a map change/reset; a preserved active flag would stick spawns off
    if (!preserve) {
        goRespawnAt_.assign(n, 0);
        goEnabled_.assign(n, 1);
        goTouched_.clear();
    }
    const bool mapInit = preserve && goTouched_.count(0xFFFF0000u | (uint32_t)currentMap());   // sentinel: this map was initialised
    goCellsMap_ = currentMap();
    for (uint32_t i = 0; i < (uint32_t)n; ++i) {
        const GoSpawn& sp = data_->goSpawns[i];
        if ((sp.map == 0xFFFF ? data_->mapId : sp.map) != goCellsMap_) continue;   // WoWVita: only the player's continent (0xFFFF: the pack's)
        goCells_[goKey(goCellOf(sp.x), goCellOf(sp.y))].push_back(i);
        if (sp.pool) goPoolMembers_[sp.pool].push_back(i);
        if (!mapInit && (sp.entry == 179703 || sp.entry == 181366)) goEnabled_[i] = 0;   // (and the Four Horsemen Chest: offline_naxx.cpp)
        if (!mapInit && (sp.state & 0x80)) goEnabled_[i] = 0;   // (Kalimdor dungeons: despawned until a script respawns it - spawntimesecs < 0)
    }
    // a pool shows max_limit of its members at a time (which ones: the world seed)
    for (auto& [pool, members] : goPoolMembers_) {
        if (mapInit) break;   // T5: the draw stands when returning to a map
        auto it = data_->goPools.find(pool);
        const size_t keep = std::min<size_t>(members.size(), it != data_->goPools.end() ? std::max<uint16_t>(1, it->second) : 1);
        for (uint32_t m : members) goEnabled_[m] = 0;
        std::vector<uint32_t> order = members;
        // WoWVita: a pool of a holiday's objects only draws from its own stream, so the world's random stream (and every roll
        // after it) is the same as in a pack without the holidays
        bool holiday = !data_->goSpawnEvent.empty();
        for (uint32_t m : members) holiday = holiday && m < data_->goSpawnEvent.size() && data_->goSpawnEvent[m] != 0;
        Rng own;
        own.seed(pool * 2654435761u ^ 0x5EA50Au);
        Rng& r = holiday ? own : rng_;
        for (size_t k = 0; k < keep && !order.empty(); ++k) {   // PoolGroup::RollOne, without replacement
            const int pick = pickGoPoolMember(order, pool, r);
            if (pick < 0) break;
            goEnabled_[(size_t)pick] = 1;
            order.erase(std::remove(order.begin(), order.end(), (uint32_t)pick), order.end());
        }
    }
    if (!mapInit && !pendingGoState_.empty()) {   // save 47: what the last session left (respawn timers, pool draws)
        const int64_t unixNow = (int64_t)std::time(nullptr);
        std::vector<SavedGoState> keep;
        for (const SavedGoState& s : pendingGoState_) {
            if (s.spawn >= n) continue;
            const GoSpawn& sp = data_->goSpawns[s.spawn];
            if ((sp.map == 0xFFFF ? data_->mapId : sp.map) != goCellsMap_) { keep.push_back(s); continue; }
            if (sp.pool) goEnabled_[s.spawn] = s.enabled ? 1 : 0;
            if (s.expireUnix && (int64_t)s.expireUnix > unixNow) {
                const int64_t left = ((int64_t)s.expireUnix - unixNow) * 1000;
                goRespawnAt_[s.spawn] = now_ + (uint32_t)std::min<int64_t>(left, 0x7FFFFFFF);
            }
        }
        pendingGoState_.swap(keep);
    }
    goTouched_[0xFFFF0000u | (uint32_t)currentMap()] = GoTouched{};
}

std::vector<SavedGoState> World::savedGoState(int64_t unixNow) const {
    std::vector<SavedGoState> out;
    if (!data_) return out;
    const size_t n = data_->goSpawns.size();
    auto open = [&](uint32_t i) { const uint16_t m = data_->goSpawns[i].map; return !data_->isInstance(m == 0xFFFF ? data_->mapId : m); };
    std::unordered_set<uint32_t> pools, seen;
    if (goRespawnAt_.size() == n)
        for (uint32_t i = 0; i < (uint32_t)n; ++i) {
            const uint32_t at = goRespawnAt_[i];
            if (!at || at == 0xFFFFFFFFu || at <= now_ || !open(i)) continue;
            SavedGoState s; s.spawn = i;
            s.expireUnix = (uint32_t)std::min<int64_t>(unixNow + (int64_t)(at - now_) / 1000 + 1, 0xFFFFFFFFll);
            s.enabled = (data_->goSpawns[i].pool && i < goEnabled_.size()) ? goEnabled_[i] : 1;
            out.push_back(s); seen.insert(i);
            if (data_->goSpawns[i].pool) pools.insert(data_->goSpawns[i].pool);
        }
    // a pool with a used member: every member's draw, so the same ones are showing on return
    if (!pools.empty() && goEnabled_.size() == n)
        for (uint32_t i = 0; i < (uint32_t)n; ++i) {
            const uint32_t p = data_->goSpawns[i].pool;
            if (!p || !pools.count(p) || !open(i)) continue;
            if (seen.insert(i).second) { SavedGoState s; s.spawn = i; s.enabled = goEnabled_[i]; out.push_back(s); }
        }
    // what is still waiting to be applied (another continent's) is kept
    for (const SavedGoState& s : pendingGoState_) {
        if (seen.insert(s.spawn).second) out.push_back(s);
    }
    if (out.size() > 20000) out.resize(20000);
    return out;
}

void World::updateGoActivation(uint32_t nowMs, bool initial) {
    if (!data_ || !player_ || data_->goSpawns.empty()) return;
    if (goCellsFor_ != data_ || goActive_.size() != data_->goSpawns.size() || goCellsMap_ != currentMap()) buildGoCells();
    const float px = player_->x, py = player_->y;
    int used = 0;
    for (Entity& e : goPool_) {
        if (!e.used) continue;
        ++used;
        if (currentMap() == 369 && e.goType == 11 && tramCarriage(e.entry)) continue;
        // WoWVita: a holiday's object goes when its holiday ends (vMaNGOS GameEventUnspawn)
        const bool eventGone = e.goSpawn >= 0 && !goSpawnEventOpen((uint32_t)e.goSpawn);
        if (!eventGone && d2(e.x, e.y, px, py) <= kGoVanish) continue;
        if (!eventGone && e.goSpawn < 0 && e.despawnMs && !initial) continue;   // (a summoned object stays until its time: a script's crystal, a brazier)
        if (e.goSpawn >= 0 && (size_t)e.goSpawn < goActive_.size()) {
            goActive_[(size_t)e.goSpawn] = 0;
            // T5: mutable state survives leaving range (opened chest loot, half-mined vein, door, charges)
            GoTouched& tc = goTouched_[(uint32_t)e.goSpawn];
            tc.goState = e.goState; tc.goHomeState = e.goHomeState; tc.goLootState = e.goLootState;
            tc.goFlags = e.goFlags; tc.goCooldownMs = e.goCooldownMs; tc.goCharges = e.goCharges;
            tc.goUses = e.goUses; tc.goMaxUses = e.goMaxUses; tc.gatherSkillup = e.gatherSkillup;
            tc.goRolled = e.goRolled; tc.looted = e.looted; tc.lootCount = e.lootCount; tc.lootMoney = e.lootMoney;
            for (int k = 0; k < kMaxLoot; ++k) tc.loot[k] = e.loot[k];
        }
        if (!initial) emit(SimEvent::Vanish, e.guid, 0, 0, 0);
        e = Entity();
        --used;
    }
    struct Cand { float d; uint32_t idx; };
    std::vector<Cand> cands;
    const int r = (int)std::ceil(kGoAppear / kGoCell);
    const int cx0 = goCellOf(px), cy0 = goCellOf(py);
    for (int cy = cy0 - r; cy <= cy0 + r; ++cy)
        for (int cx = cx0 - r; cx <= cx0 + r; ++cx) {
            auto it = goCells_.find(goKey(cx, cy));
            if (it == goCells_.end()) continue;
            for (uint32_t idx : it->second) {
                if (goActive_[idx] || !goEnabled_[idx]) continue;
                if (goRespawnAt_[idx] && nowMs < goRespawnAt_[idx]) continue;
                if (!goSpawnEventOpen(idx)) continue;   // WoWVita: a holiday's, while it does not run
                const GoSpawn& sp = data_->goSpawns[idx];
                const float d = d2(sp.x, sp.y, px, py);
                if (currentMap() == 369 && tramCarriage(sp.entry)) continue; // handled map-wide below
                if (d <= kGoAppear) cands.push_back(Cand{d, idx});
            }
        }
    // Six moving carriages must exist throughout map 369, independent of their stationary origins.
    if (currentMap() == 369) {
        for (uint32_t idx = 0; idx < data_->goSpawns.size(); ++idx) {
            const GoSpawn& sp = data_->goSpawns[idx];
            if (sp.map != 369 || !tramCarriage(sp.entry) || goActive_[idx] || !goEnabled_[idx]) continue;
            if (goRespawnAt_[idx] && nowMs < goRespawnAt_[idx]) continue;
            const GoTemplate* t = data_->gameObject(sp.entry);
            if (t && t->type == 11) cands.push_back(Cand{-1.0f, idx});
        }
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
    for (const Cand& c : cands) {
        if (used >= kMaxGameObjects) break;
        const GoSpawn& sp = data_->goSpawns[c.idx];
        const GoTemplate* t = data_->gameObject(sp.entry);
        if (!t) { goActive_[c.idx] = 1; continue; }
        Entity* slot = nullptr;
        for (Entity& e : goPool_)
            if (!e.used) { slot = &e; break; }
        if (!slot) break;
        Entity& e = *slot;
        e = Entity();
        e.used = true;
        e.objType = 5;
        e.guid = 0xF110000000000000ull | ((uint64_t)(t->entry & 0xFFFFFF) << 24) | (uint64_t)(c.idx + 1);
        e.entry = t->entry;
        e.x = e.homeX = sp.x; e.y = e.homeY = sp.y; e.z = sp.z; e.o = sp.o;
        e.displayId = t->displayId;
        e.faction = t->faction;
        e.scale = t->size;
        e.goType = (uint8_t)t->type;
        e.goState = sp.state & 0x7F;
        e.goFlags = t->flags;
        if (t->type == 11) e.goFlags |= 0x08u | 0x20u;   // GO_FLAG_TRANSPORT | GO_FLAG_NODESPAWN (GameObject::Create)
        e.hidden = t->neverSeen();
        if (fortuneChestHidden(t->entry)) e.hidden = true;   // (shown with its quest: OfflineSession::refreshObjectFlags)
        if (t->type == 6) {   // a database trap: its level, armed after its start delay (GameObject::Update GO_NOT_READY)
            e.level = (uint8_t)std::min<uint32_t>(t->data[1] ? t->data[1] : 60, 63);
            e.trapArmMs = nowMs + t->data[7] * 1000u;
        }
        if (!goEntryState_.empty()) {   // batch H: a door a boss's death left open
            auto m = goEntryState_.find(currentMap());
            if (m != goEntryState_.end()) { auto st = m->second.find(e.entry); if (st != m->second.end()) e.goState = st->second; }
        }
        if (!goSpawnState_.empty()) {   // (EK dungeons: one door of several of its kind)
            auto m = goSpawnState_.find(currentMap());
            if (m != goSpawnState_.end()) { auto st = m->second.find(c.idx); if (st != m->second.end()) e.goState = st->second; }
        }
        e.goHomeState = e.goState;
        e.goSpawn = (int32_t)c.idx;
        if (auto tc = goTouched_.find(c.idx); tc != goTouched_.end()) {   // T5: as it was left
            e.goState = tc->second.goState; e.goHomeState = tc->second.goHomeState; e.goLootState = tc->second.goLootState;
            e.goFlags = tc->second.goFlags; e.goCooldownMs = tc->second.goCooldownMs; e.goCharges = tc->second.goCharges;
            e.goUses = tc->second.goUses; e.goMaxUses = tc->second.goMaxUses; e.gatherSkillup = tc->second.gatherSkillup;
            e.goRolled = tc->second.goRolled; e.looted = tc->second.looted; e.lootCount = tc->second.lootCount;
            e.lootMoney = tc->second.lootMoney;
            for (int k = 0; k < kMaxLoot; ++k) e.loot[k] = tc->second.loot[k];
        }
        // a script-set state (boss door opened while we were away) wins over the touched restore
        bool scriptState = false;
        if (!goEntryState_.empty()) {
            auto m = goEntryState_.find(currentMap());
            if (m != goEntryState_.end()) { auto st = m->second.find(e.entry); if (st != m->second.end()) { e.goState = st->second; scriptState = true; } }
        }
        if (!goSpawnState_.empty()) {
            auto m = goSpawnState_.find(currentMap());
            if (m != goSpawnState_.end()) { auto st = m->second.find(c.idx); if (st != m->second.end()) { e.goState = st->second; scriptState = true; } }
        }
        if (scriptState) { e.goHomeState = e.goState; e.goLootState = 0; e.goCooldownMs = 0; e.goFlags &= ~0x01u; }
        if (e.entry >= 176146 && e.entry <= 176148) aqGateObjectSpawned(e);   // (Silithus: the Ahn'Qiraj gate, open once the gong was rung)
        e.dead = true;   // (the loot code's "a corpse may be looted")
        goActive_[c.idx] = 1;
        goRespawnAt_[c.idx] = 0;
        ++used;
        if (!initial) emit(SimEvent::Appear, e.guid, 0, 0, 0);
    }
}

void World::rollGoLoot(Entity& e) {
    e.lootCount = 0;
    e.lootMoney = 0;
    e.looted = false;
    e.goRolled = true;
    const GoTemplate* t = data_ ? data_->gameObject(e.entry) : nullptr;
    if (!t) return;
    if (t->moneyMax) e.lootMoney = (uint32_t)((float)rng_.range((int32_t)t->moneyMin, (int32_t)std::max(t->moneyMin, t->moneyMax)) * g_realm.dropMoney);
    const uint32_t lid = t->data[1];
    auto lt = data_->goLoot.find(lid);
    if (lt != data_->goLoot.end()) {
        const std::vector<uint8_t> drop = rollLootList(lt->second.items, true, &e);   // (parity pass: loot groups)
        for (size_t k = 0; k < lt->second.items.size(); ++k) {
            const LootItem& li = lt->second.items[k];
            if (e.lootCount >= kMaxLoot) break;
            if (!drop[k] || lootStartQuestSuppressed(li.item)) continue;
            LootSlotState& s = e.loot[e.lootCount++];
            s.item = li.item;
            s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
            s.taken = false;
            s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
        }
    }
    topUpGoQuestLoot(e);
    if (!e.lootCount && !e.lootMoney) e.looted = true;
}

// T5: quest loot is per-player and topped up on each open (Loot::FillNotNormalLootItems), so opening a
// chest before taking the quest does not bake the quest item out of it. An untaken copy already there
// is not duplicated.
void World::topUpGoQuestLoot(Entity& e) {
    const GoTemplate* t = data_ ? data_->gameObject(e.entry) : nullptr;
    if (!t) return;
    auto qt = data_->goQuestLoot.find(t->data[1]);
    if (qt == data_->goQuestLoot.end()) return;
    for (const LootItem& li : qt->second) {
        if (e.lootCount >= kMaxLoot) break;
        bool present = false;
        for (int i = 0; i < e.lootCount; ++i) present = present || (e.loot[i].item == li.item && !e.loot[i].taken);
        if (present || !questWantsItem(li.item)) continue;
        if (li.condition && !conditionMet(li.condition, player_, &e)) continue;   // pack6: condition_id
        const int32_t qc = (int32_t)std::min(10000L, std::lround((float)std::max<uint16_t>(1, li.chance) * std::max(0.01f, g_realm.dropItems)));
        if ((int32_t)rng_.below(10000) >= qc) continue;
        LootSlotState& s = e.loot[e.lootCount++];
        s.item = li.item;
        s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
        s.taken = false;
        s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;
        e.looted = false;
    }
}

uint32_t World::goDynFlags(const Entity& go) const {
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (!t) return 0;
    // T5: quest sparkle (GO_DYNFLAG_LO_ACTIVATE) - an unfinished "use this object" objective of any
    // type (door/text/chair included), the object's own quest while incomplete, a questgiver with
    // something to give or take, or a chest holding an item a quest still wants. Completed quests
    // no longer sparkle.
    for (const QuestLogEntry& e : questLog_) {
        if (e.complete || e.failed) continue;
        const QuestDef* q = data_->quest(e.id);
        if (!q) continue;
        for (int k = 0; k < 4; ++k)
            if (q->killEntry[(size_t)k] == (0x80000000u | go.entry) && e.kills[k] < q->killCount[(size_t)k]) return 1;
    }
    const uint32_t questId = go.goType == kGoGoober ? t->data[1] : go.goType == kGoChest ? t->data[8] : go.goType == 5 ? t->data[5] : 0;
    if (questId && questId != 0xFFFFFFFFu && questInLog(questId) && !questComplete(questId) && !questFailed(questId)) return 1;
    if (go.goType == kGoQuestGiver &&
        (!const_cast<World*>(this)->questsOfferedByObject(go.entry).empty() ||
         !const_cast<World*>(this)->questsEndedByObject(go.entry).empty())) return 1;
    if (go.goType == kGoChest) {
        auto qt = data_->goQuestLoot.find(t->data[1]);
        if (qt != data_->goQuestLoot.end())
            for (const LootItem& li : qt->second)
                if (questWantsItem(li.item)) return 1;
    }
    return 0;
}

// GameObject::GetClosestChairSlotPosition: the slots lie on a line across the chair, size apart; the closest to the user
void World::chairSlot(const Entity& go, const GoTemplate& t, float ux, float uy, float& ox, float& oy) const {
    ox = go.x; oy = go.y;
    const uint32_t slots = t.data[0];
    if (!slots) return;
    float lowest = 90.0f;   // DEFAULT_VISIBILITY_DISTANCE
    const float orth = go.o + 1.5707964f;
    for (uint32_t i = 0; i < slots; ++i) {
        const float rel = t.size * (float)i - t.size * (float)(slots - 1) / 2.0f;
        const float x = go.x + rel * std::cos(orth), y = go.y + rel * std::sin(orth);
        const float dist = d2(ux, uy, x, y);
        if (dist <= lowest) { lowest = dist; ox = x; oy = y; }
    }
}

World::GoUse World::useGameObject(Entity& go, uint32_t nowMs) {
    if (!player_ || !go.used || go.objType != 5) return GoGone;
    if (!player_->alive()) return GoNothing;   // T5: the dead use nothing (HandleGameObjectUseOpcode)
    if (d2(player_->x, player_->y, go.x, go.y) > kGoUseRange) return GoTooFar;
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (!t) return GoNothing;
    if (!goUseRequirementMet(go)) return GoNeedsQuest;   // PlayerCanUse: IsUseRequirementMet
    if (mobsUseBlocked(go)) return GoNothing;   // (parity scripts: OnUse answering true - the Deadmines lever with its door open)
    if (mobsScriptUse(go, nowMs)) return GoToggled;   // (parity scripts: OnUse answering true - the Suppression Device, Herod's lever)
    questEventObject(go, nowMs);   // batch I: a C++ script's object (the Brazier of the Herald ...);
                                   // script hooks run first: scripts here do not toggle NO_INTERACT
                                   // on their objects (the Eternal Flames), as upstream scripts do
    // T5: GO_FLAG_NO_INTERACT refuses every type, not only doors
    if ((go.goFlags | t->flags) & 0x10u) return GoNeedsQuest;
    if (go.entry == 181126 && inst_.map == 533) anubDoorFirstUse(go, nowMs);   // go_anub_door: the greeting (and no second use)
    if (go.entry == 181356 && inst_.map == 533 && sapphironBirthUse(go, nowMs)) return GoToggled;   // go_sapphiron_birth: OnUse
    if (inst_.map == 469 && go.entry == 177808) return GoNothing;   // (go_orb_of_domination: the script alone, not its spell)
    if (go.goType == 5) return GoNothing;   // T5: generic objects grant no quest credit (GameObject::Use default refuses)
    // T5: CannotBeUsedUnderImmunity - chests always; door/button/questgiver/goober by their data flag
    const bool immuneGate = go.goType == kGoChest || (go.goType == kGoDoor && t->data[3]) ||
                            (go.goType == kGoButton && t->data[4]) || (go.goType == kGoQuestGiver && t->data[5]) ||
                            (go.goType == kGoGoober && t->data[11]);
    if (immuneGate && unitSchoolImmune(*player_, 0x7Fu)) return GoNothing;
    // T5: IsUsableMounted - mailbox always; questgiver/text/goober/spellcaster by allowMounted.
    // Anything else dismounts the user first instead of working from the saddle.
    const bool allowMounted = go.goType == 19 || (go.goType == kGoQuestGiver && t->data[8]) ||
                              (go.goType == 9 && t->data[3]) || (go.goType == kGoGoober && t->data[17]) ||
                              (go.goType == 22 && t->data[3]);
    if (!allowMounted && entityMounted(*player_)) dismount(*player_, nowMs);
    if (go.goType == 7) {   // GAMEOBJECT_TYPE_CHAIR (12b): the player goes to the nearest slot and sits (GameObject::Use)
        float sx, sy;
        chairSlot(go, *t, player_->x, player_->y, sx, sy);
        if (std::hypot(d2(sx, sy, player_->x, player_->y), go.z - player_->z) > 3.0f) return GoNothing;   // MAX_SITCHAIRUSE_DISTANCE
        setPosition(*player_, sx, sy, go.z, go.o);
        emit(SimEvent::Message, player_->guid, 0, 0, 0, 0, 0xFD);   // the client is put there (MSG_MOVE_TELEPORT_ACK)
        setStandState(*player_, (uint8_t)(4 + std::min<uint32_t>(t->data[1], 2)));   // UNIT_STAND_STATE_SIT_LOW_CHAIR + chair.height
        return GoNothing;
    }
    auto questGate = [&](uint32_t questId) {
        return !questId || questId == 0xFFFFFFFFu ||
               (questInLog(questId) && !questComplete(questId) && !questFailed(questId));
    };
    auto activate = [&](uint32_t resetMs) {   // GO_READY -> GO_ACTIVATED, IN_USE until tickGameObjects resets it
        go.goState = go.goHomeState ? 0 : 1;
        go.goLootState = 1;
        go.goFlags |= 0x01u;   // GO_FLAG_IN_USE
        go.goCooldownMs = resetMs ? nowMs + resetMs : 0;
    };
    switch (go.goType) {
        case 7: {   // GAMEOBJECT_TYPE_CHAIR: sit on it (combat does not forbid sitting)
            const uint8_t st = (uint8_t)(4 + std::min<uint32_t>(t->data[1], 6));   // 4..10: SIT_LOW_CHAIR .. SIT_HIGH_CHAIR
            teleportPlayer(go.x, go.y, go.z, go.o);
            setStandState(*player_, st);
            questUseObject(go);
            return GoNothing;
        }
        case kGoQuestGiver:
            questUseObject(go);
            return GoQuestGiver;
        case kGoChest: {
            // Remainders 54 (go_warpwood_pod): the pod's script replaces the chest use - it casts
            // its linked trap's spell straight on the user from the trap template (no spawned trap
            // stands by the pods, so the generic linked-trap path never fired) and deactivates.
            // No loot is rolled. The trap template rides the pack from the bundle rebuild
            // (exporter linked_traps); until then this falls through to the old chest use.
            if (t->name == "Warpwood Pod" && t->data[7]) {
                const GoTemplate* tt = data_->gameObject(t->data[7]);
                if (tt && tt->type == 6 && tt->data[3] && data_->spellInfo(tt->data[3])) {
                    if (go.goLootState == 1) return GoNothing;
                    questUseObject(go);
                    castSpell(*player_, tt->data[3], player_->guid, nullptr, nowMs, true, 0);   // (pUser casts it on himself upstream)
                    go.goLootState = 1;
                    if (go.goSpawn >= 0) objectGone(go, nowMs);   // GO_JUST_DEACTIVATED: back on its respawn timer
                    return GoNothing;
                }
            }
            if (t->gather == 1) return GoNeedsHerbalism;
            if (t->gather == 2) return GoNeedsMining;
            if (!questGate(t->data[8])) return GoNeedsQuest;
            if (go.goLootState == 2) return GoNothing;   // T5: restocking
            // T5: a locked chest opened by hand needs its key; a skill lock needs Pick Lock/gathering.
            // (Button/questgiver direct use ignoring locks matches upstream and is left alone.)
            if (const std::vector<w3n::LockCase>* lock = t->data[0] ? data_->locks.lock(t->data[0]) : nullptr) {
                bool hasKey = false, skillLock = false;
                for (const w3n::LockCase& c : *lock) {
                    if (c.type == 1 && c.index && hasItemInBags(c.index)) hasKey = true;
                    if (c.type == 2) skillLock = true;
                }
                if (skillLock && !hasKey) return GoNeedsQuest;
                if (!lock->empty() && !hasKey && !skillLock) return GoNeedsQuest;
            }
            const bool firstOpen = go.goLootState == 0;
            const bool credit = goDynFlags(go) && t->data[1] == 0;   // a quest chest without loot: using it counts
            questUseObject(go);
            if (firstOpen) triggerLinkedTrap(go, *player_, nowMs);   // (GameObject::Use, CHEST: its linked trap, once)
            if (credit) { activate(0); return GoQuestCredit; }
            if (!go.goRolled) rollGoLoot(go);
            else topUpGoQuestLoot(go);   // T5: quest item appears if the quest was taken after first open
            go.goState = 0;               // T5: the lid shows open
            go.goLootState = 1;
            go.goFlags |= 0x01u;
            go.goCooldownMs = 0;          // reopening cancels the partial-loot expiry
            return GoLoot;
        }
        case kGoGoober: {
            if (!questGate(t->data[1])) return GoNeedsQuest;   // T5: data1 -1 means no quest required
            if (go.goLootState == 1) return GoNothing;         // T5: already activated - no spell/item farming
            questUseObject(go);
            triggerLinkedTrap(go, *player_, nowMs);
            // autoCloseTime is packed seconds<<16; cooldown is plain seconds (signed)
            const uint32_t resetMs = std::max(t->data[3] / 0x10000u,
                                              (int32_t)t->data[6] > 0 ? t->data[6] : 0u) * 1000u;
            activate(resetMs);
            // remainders 19 (GameObject::Use): the spell's caster is the object itself, not the
            // user - no +healing/+damage scaling or threat from whoever clicked it
            if (t->data[10] && data_->spellInfo(t->data[10])) castSpell(go, t->data[10], player_->guid, nullptr, nowMs, true, 0);
            return GoQuestCredit;
        }
        case 22: {   // GAMEOBJECT_TYPE_SPELLCASTER: data 0 the spell, data 1 the charges (0: no limit)
            // T5: partyOnly (data 2 - Lightwell, mage portals): only the owner's party may use it
            // (GameObject::Use). Here the party is the player and companions; a creature's object
            // refuses, and so does a summoned one with no owner to be in a party with. A spawned
            // world object (the Maraudon portal) has no owner upstream either and its group id is
            // never set there, which would brick it - spawned ones stay usable.
            if (t->data[2]) {
                const Entity* owner = go.owner ? entity(go.owner) : nullptr;
                if (owner) {
                    if (!owner->self && !owner->bot) return GoNothing;
                } else if (go.goSpawn < 0) return GoNothing;
            }
            if (t->data[1] && go.goCharges < 0) go.goCharges = (int16_t)t->data[1];
            if (t->data[1] && go.goCharges == 0) return GoNothing;
            if (t->data[0] && data_->spellInfo(t->data[0])) castSpell(go, t->data[0], player_->guid, nullptr, nowMs, true, 0);   // remainders 19: caster is the object (Lightwell/portal)
            questUseObject(go);
            if (t->data[1] && --go.goCharges <= 0) {   // T5: spent - summoned goes, spawned respawns
                if (go.owner) go.despawnMs = nowMs + 100;
                else if (go.goSpawn >= 0) objectGone(go, nowMs);
            }
            return GoNothing;
        }
        case kGoDoor: {
            // issue #70, as vMaNGOS: NO_INTERACT (above) refuses; LOCKED/NODESPAWN do not;
            // PlayerCanUse checks the lock's (data 1) key items alone
            if (const std::vector<w3n::LockCase>* lock = t->data[1] ? data_->locks.lock(t->data[1]) : nullptr)
                for (const w3n::LockCase& c : *lock)
                    if (c.type == 1 && c.index && !hasItemInBags(c.index)) return GoNeedsQuest;
            [[fallthrough]];
        }
        case kGoButton: {
            const uint32_t autoCloseMs = (t->data[2] / 0x10000u) * 1000u;
            if (autoCloseMs) {   // T5: timed door/button activates once, then resets itself
                if (go.goLootState == 1) return GoNothing;
                questUseObject(go);
                if (go.goType == kGoButton) triggerLinkedTrap(go, *player_, nowMs);
                activate(autoCloseMs);
                return GoToggled;
            }
            // Deliberate deviation, kept from issue #70: an autoClose=0 door/button toggles by hand
            // (strict upstream would stay toggled until a script reset it, trapping the player).
            questUseObject(go);
            if (go.goType == kGoButton) triggerLinkedTrap(go, *player_, nowMs);
            go.goState = go.goState ? 0 : 1;
            return GoToggled;
        }
        default:
            questUseObject(go);
            return GoNothing;
    }
}

// N9 remainders 17: ACTIVATE_OBJECT is GameObject::Use(user) - the object does what using it
// does, for a creature user too, with no range or NO_INTERACT gate (those are the player opcode's).
// It used to just toggle the object's state whatever its type: a goober cast nothing, a button
// sprang no trap and ran no script, a spellcaster cast nothing, a generic object stayed.
void World::scriptUseObject(Entity& go, Entity& user, uint32_t nowMs) {
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (!t || !go.used) return;
    auto objectScript = [&]() {
        if (go.goSpawn >= 0 && (size_t)go.goSpawn < data_->goSpawnGuid.size())
            runDbScript(kScriptObject, data_->goSpawnGuid[(size_t)go.goSpawn], &user, &go, nowMs);
    };
    switch (go.goType) {
        case kGoDoor: case kGoButton: {   // UseDoorOrButton: only from ready, toggles, resets after autoClose
            if (go.goLootState == 1) return;
            setObjectState(go, go.goState ? 0 : 1);
            go.goLootState = 1;
            go.goFlags |= 0x01u;   // GO_FLAG_IN_USE
            go.goCooldownMs = nowMs + (t->data[2] / 0x10000u) * 1000u;
            objectScript();
            if (go.goType == kGoButton) triggerLinkedTrap(go, user, nowMs);
            return;
        }
        case kGoGoober: {
            if (user.self) {   // the quest gate and event script are the player's alone upstream
                if (t->data[1] && t->data[1] != 0xFFFFFFFFu && !(questInLog(t->data[1]) && !questComplete(t->data[1]))) return;
                questUseObject(go);
                if (t->data[2]) runDbScript(kScriptEvent, t->data[2], &user, &go, nowMs);
                else objectScript();
            }
            triggerLinkedTrap(go, user, nowMs);
            go.goFlags |= 0x01u;
            go.goLootState = 1;
            setObjectState(go, go.goHomeState ? 0 : 1);
            const uint32_t resetMs = std::max(t->data[3] / 0x10000u,
                                              (int32_t)t->data[6] > 0 ? t->data[6] : 0u) * 1000u;
            go.goCooldownMs = resetMs ? nowMs + resetMs : 0;
            if (t->data[10] && data_->spellInfo(t->data[10])) castSpell(go, t->data[10], user.guid, nullptr, nowMs, true, 0);   // remainders 19: caster is the object
            return;
        }
        case 22: {   // SPELLCASTER: its spell on the user, charges spent as in useGameObject
            if (t->data[2] && !user.self && !user.bot) return;   // partyOnly
            if (t->data[1] && go.goCharges < 0) go.goCharges = (int16_t)t->data[1];
            if (t->data[1] && go.goCharges == 0) return;
            if (t->data[0] && data_->spellInfo(t->data[0])) castSpell(go, t->data[0], user.guid, nullptr, nowMs, true, 0);   // remainders 19: caster is the object
            if (user.self) questUseObject(go);
            if (t->data[1] && --go.goCharges <= 0) {
                if (go.owner) go.despawnMs = nowMs + 100;
                else if (go.goSpawn >= 0) objectGone(go, nowMs);
            }
            return;
        }
        case 6: {   // TRAP: its spell on the user, gone after its charges
            if (t->data[3] && data_->spellInfo(t->data[3])) castSpell(go, t->data[3], user.guid, nullptr, nowMs, true, 0);
            if (t->data[4] && ++go.goUses >= t->data[4]) {
                go.goUses = 0;
                if (go.goSpawn >= 0) objectGone(go, nowMs);
                else go.despawnMs = nowMs + 100;
            }
            return;
        }
        case 8:   // SPELL_FOCUS: only its linked trap
            triggerLinkedTrap(go, user, nowMs);
            return;
        case 5:   // GENERIC: just deactivated (it goes, and respawns on its timer)
            if (go.goSpawn >= 0) objectGone(go, nowMs);
            else go.despawnMs = nowMs + 100;
            return;
        default:   // questgiver / chest / chair / camera / fishing: the player's use, nothing for a creature
            if (user.self) useGameObject(go, nowMs);
            return;
    }
}

void World::gameObjectLooted(Entity& go, uint32_t nowMs) {
    if (go.objType != 5 || go.goType != kGoChest) return;
    bool left = go.lootMoney != 0;
    for (int i = 0; i < go.lootCount; ++i) left = left || !go.loot[(size_t)i].taken;
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (left) {
        // T5: a partly looted chest closes and expires after five minutes (GO_ACTIVATED cooldown),
        // instead of standing half-full forever; reopening cancels it (useGameObject).
        go.goState = go.goHomeState;
        go.goFlags &= ~0x01u;
        if (go.goLootState == 1 && !go.goCooldownMs) go.goCooldownMs = nowMs + 300000u;
        return;
    }
    if (t && t->data[6] && player_) runDbScript(kScriptEvent, t->data[6], player_, &go, nowMs);   // T5: lootedEvent, once, on empty
    if (t && t->gather) {   // a vein or herb with several successful opens (chest data4 min, data5 max): the loot rolls again
        if (!go.goMaxUses) {
            const uint32_t lo = std::max<uint32_t>(1, t->data[4]), hi = std::max(lo, t->data[5]);
            go.goMaxUses = (uint8_t)std::min<uint32_t>(255, lo + rng_.below(hi - lo + 1));
        }
        if (++go.goUses < go.goMaxUses) {
            go.goRolled = false;
            go.looted = false;
            go.lootCount = 0;
            go.lootMoney = 0;
            go.goState = go.goHomeState;
            go.goLootState = 0;
            go.goFlags &= ~0x01u;
            go.goCooldownMs = 0;
            return;
        }
    }
    // T5: chestRestockTime (data2) refills in place unless consumable (data3); otherwise the
    // emptied chest despawns for its spawn respawn time, as before.
    if (t && t->data[2] && !t->data[3] && go.goSpawn >= 0) {
        go.goState = go.goHomeState;
        go.goLootState = 2;   // GO_JUST_DEACTIVATED: restocking, not usable
        go.goFlags &= ~0x01u;
        go.goCooldownMs = nowMs + t->data[2] * 1000u;
        return;
    }
    objectGone(go, nowMs);
}

// Q2: an object's identity for quest-use credit - its spawn, so the same brazier reappearing
// after a vanish is still the same brazier; a summoned object is its guid.
static uint64_t goCreditIdentity(const Entity& go) {
    return go.goSpawn >= 0 ? (0x8000000000000000ull | (uint32_t)go.goSpawn) : go.guid;
}

// T5: GameObject::Update loot-state timers - timed doors/buttons/goobers reset to their spawn
// state (consumable goobers despawn instead), restocking chests refill, partly looted chests expire.
void World::tickGameObjects(uint32_t nowMs) {
    for (Entity& e : goPool_) {
        if (!e.used || e.objType != 5 || !e.goCooldownMs || nowMs < e.goCooldownMs) continue;
        const GoTemplate* t = data_ ? data_->gameObject(e.entry) : nullptr;
        e.goCooldownMs = 0;
        if (e.goType == kGoChest && e.goLootState == 2) {   // restock: fresh roll next open
            e.goLootState = 0;
            e.goRolled = false;
            e.looted = false;
            e.lootCount = 0;
            e.lootMoney = 0;
            e.goState = e.goHomeState;
            e.goFlags &= ~0x01u;
            goQuestCredited_.erase(goCreditIdentity(e));   // Q2: restocked, it may credit again
        } else if (e.goType == kGoChest && e.goLootState == 1) {   // partial-loot expiry
            objectGone(e, nowMs);
        } else if (e.goType == kGoGoober && t && t->data[5]) {     // consumable: used up
            if (e.goSpawn >= 0) objectGone(e, nowMs);
            else e.despawnMs = nowMs;
        } else {   // door/button/goober auto-close/cooldown reset
            e.goLootState = 0;
            e.goState = e.goHomeState;
            e.goFlags &= ~0x01u;
            goQuestCredited_.erase(goCreditIdentity(e));   // Q2: reset, it may credit again
        }
    }
}

// a spawned object goes, and comes back (or another of its pool does) after its respawn time
void World::objectGone(Entity& go, uint32_t nowMs) {
    const int32_t idx = go.goSpawn;
    const uint64_t guid = go.guid;
    if (idx >= 0) goTouched_.erase((uint32_t)idx);   // T5: it comes back fresh
    goQuestCredited_.erase(goCreditIdentity(go));   // Q2: its respawn may credit again
    if (idx >= 0 && (size_t)idx < goActive_.size()) {
        const GoSpawn& sp = data_->goSpawns[(size_t)idx];
        goActive_[(size_t)idx] = 0;
        if (sp.pool) {
            auto it = goPoolMembers_.find(sp.pool);
            std::vector<uint32_t> off;
            if (it != goPoolMembers_.end())
                for (uint32_t m : it->second) {
                    const GoSpawn& ms = data_->goSpawns[m];
                    // T5: never draw a script-disabled / holiday-closed member as the replacement
                    if (!goEnabled_[m] && !(ms.state & 0x80) && ms.entry != 179703 && ms.entry != 181366 &&
                        goSpawnEventOpen(m)) off.push_back(m);
                }
            off.push_back((uint32_t)idx);   // RollOne may re-roll the trigger itself
            const int pick = pickGoPoolMember(off, sp.pool, rng_);
            if (pick >= 0) {
                const uint32_t next = (uint32_t)pick;
                goEnabled_[(size_t)idx] = next == (uint32_t)idx ? 1 : 0;
                goEnabled_[next] = 1;
                goRespawnAt_[next] = nowMs + goRespawnDelayMs(next);   // the replacement's own respawn range
            } else {   // the roll fell past every chance: nothing new, this one returns on its timer
                goEnabled_[(size_t)idx] = 1;
                goRespawnAt_[(size_t)idx] = nowMs + goRespawnDelayMs((uint32_t)idx);
            }
        } else {
            goRespawnAt_[(size_t)idx] = nowMs + goRespawnDelayMs((uint32_t)idx);
        }
    }
    go = Entity();
    emit(SimEvent::Vanish, guid, 0, 0, 0);
}

// ---------------------------------------------------------------- object quests
void World::questUseObject(const Entity& go) {
    if (!data_) return;
    const uint32_t key = 0x80000000u | go.entry;
    // Q2: one credit per object per objective. Upstream a goober's credit
    // (GameObject::Use -> RewardPlayerAndGroupAtCast) is gated by the object's own
    // cooldown/activation, so a quest wanting four objects means four objects; here
    // plain-use credit also comes from chests, spellcasters, doors and the like, which
    // have no such gate, and clicking the same one four times completed the quest.
    // The mark clears when the object resets, restocks or respawns (tickGameObjects /
    // objectGone), so a reusable object on its cooldown credits again, as upstream.
    std::vector<uint32_t>& credited = goQuestCredited_[goCreditIdentity(go)];
    // a quest abandoned and retaken starts at zero: its old marks no longer apply
    credited.erase(std::remove_if(credited.begin(), credited.end(), [&](uint32_t mark) {
        for (const QuestLogEntry& e : questLog_)
            if (e.id == (mark >> 2)) return e.kills[mark & 3] == 0;
        return true;
    }), credited.end());
    for (QuestLogEntry& e : questLog_) {
        const QuestDef* q = data_->quest(e.id);
        if (!q || e.complete || e.failed) continue;   // parity audit Q2: a failed quest gains no progress
        for (int k = 0; k < 4; ++k) {
            if (q->killEntry[(size_t)k] != key || e.kills[k] >= q->killCount[(size_t)k]) continue;
            if (spellCastObjective(e.id, k)) continue;   // (batch B: a spell cast on it counts, not using it)
            const uint32_t mark = (e.id << 2) | (uint32_t)k;
            if (std::find(credited.begin(), credited.end(), mark) != credited.end()) continue;
            credited.push_back(mark);
            ++e.kills[k];
            emit(SimEvent::QuestProgress, player_ ? player_->guid : 0, 0, e.id, e.kills[k], 0, (uint8_t)k);
            break;
        }
        updateQuestComplete(e, *q);
    }
}

std::vector<uint32_t> World::questsOfferedByObject(uint32_t goEntry) const {
    std::vector<uint32_t> out;
    if (!data_) return out;
    auto it = data_->questsByGoGiver.find(goEntry);
    if (it == data_->questsByGoGiver.end()) return out;
    for (uint32_t id : it->second)
        if (const QuestDef* q = data_->quest(id))
            if (questBlock(*q) == QuestOk) out.push_back(id);
    return out;
}

std::vector<uint32_t> World::questsEndedByObject(uint32_t goEntry) const {
    std::vector<uint32_t> out;
    if (!data_) return out;
    for (const QuestLogEntry& e : questLog_)
        if (!e.failed)   // parity audit Q4: offered again instead
            if (const QuestDef* q = data_->quest(e.id))
                if (std::find(q->goEnders.begin(), q->goEnders.end(), goEntry) != q->goEnders.end()) out.push_back(q->id);
    return out;
}

}  // namespace offline
}  // namespace w3n
