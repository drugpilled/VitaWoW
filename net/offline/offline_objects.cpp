// offline_objects.cpp — WoWVita: world objects in the offline core. Doors, chests, quest objects, quest givers,
// decorations ... from the pack's GOBJ section, around the player only (their own pool, like the creatures' grid).
// Pooled spawns (chests, herbs, ore) show max_limit of each pool at a time; a looted one goes and another member of its
// pool comes after its respawn time. Using one: loot, a quest credit, its quest windows, or a door / button turning.
#include <algorithm>
#include <cmath>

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

Entity* World::gameObject(uint64_t guid) {
    if (!guid) return nullptr;
    for (Entity& e : goPool_)
        if (e.used && e.guid == guid) return &e;
    return nullptr;
}

void World::buildGoCells() {
    goCells_.clear();
    goPoolMembers_.clear();
    goCellsFor_ = data_;
    const size_t n = data_ ? data_->goSpawns.size() : 0;
    goRespawnAt_.assign(n, 0);
    goActive_.assign(n, 0);
    goEnabled_.assign(n, 1);
    goCellsMap_ = currentMap();
    for (uint32_t i = 0; i < (uint32_t)n; ++i) {
        const GoSpawn& sp = data_->goSpawns[i];
        if ((sp.map == 0xFFFF ? data_->mapId : sp.map) != goCellsMap_) continue;   // WoWVita: only the player's continent (0xFFFF: the pack's)
        goCells_[goKey(goCellOf(sp.x), goCellOf(sp.y))].push_back(i);
        if (sp.pool) goPoolMembers_[sp.pool].push_back(i);
        if (sp.entry == 179703 || sp.entry == 181366) goEnabled_[i] = 0;   // (and the Four Horsemen Chest: offline_naxx.cpp)
        if (sp.state & 0x80) goEnabled_[i] = 0;   // (Kalimdor dungeons: despawned until a script respawns it - spawntimesecs < 0)
    }
    // a pool shows max_limit of its members at a time (which ones: the world seed)
    for (auto& [pool, members] : goPoolMembers_) {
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
        for (size_t k = order.size(); k > 1; --k) std::swap(order[k - 1], order[(size_t)r.below((uint32_t)k)]);
        for (size_t k = 0; k < keep; ++k) goEnabled_[order[k]] = 1;
    }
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
        if (e.goSpawn >= 0 && (size_t)e.goSpawn < goActive_.size()) goActive_[(size_t)e.goSpawn] = 0;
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
        e.hidden = !t->displayId || (t->type == 6 && t->data[8]);   // (a server-only trap, an object with no model: the client never sees it)
        if (fortuneChestHidden(t->entry)) e.hidden = true;   // (shown with its quest: OfflineSession::refreshObjectFlags)
        if (t->type == 6) {   // a database trap: its level, armed after its start delay (GameObject::Update GO_NOT_READY)
            e.level = (uint8_t)std::min<uint32_t>(t->data[1] ? t->data[1] : 1, 63);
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
        e.goSpawn = (int32_t)c.idx;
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
        const std::vector<uint8_t> drop = rollLootList(lt->second.items);   // (parity pass: loot groups)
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
    auto qt = data_->goQuestLoot.find(lid);
    if (qt != data_->goQuestLoot.end())
        for (const LootItem& li : qt->second) {
            if (e.lootCount >= kMaxLoot) break;
            const int32_t qc = (int32_t)std::min(10000L, std::lround((float)std::max<uint16_t>(1, li.chance) * std::max(0.01f, g_realm.dropItems)));
            if (!questWantsItem(li.item) || (int32_t)rng_.below(10000) >= qc) continue;
            LootSlotState& s = e.loot[e.lootCount++];
            s.item = li.item;
            s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
            s.taken = false;
            s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
        }
    if (!e.lootCount && !e.lootMoney) e.looted = true;
}

uint32_t World::goDynFlags(const Entity& go) const {
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (!t) return 0;
    if (go.goType == kGoGoober || go.goType == kGoChest || go.goType == kGoButton) {
        // an objective "use this object" of a quest in the log that is not done yet
        for (const QuestLogEntry& e : questLog_) {
            const QuestDef* q = data_->quest(e.id);
            if (!q) continue;
            for (int k = 0; k < 4; ++k)
                if (q->killEntry[(size_t)k] == (0x80000000u | go.entry) && e.kills[k] < q->killCount[(size_t)k]) return 1;
        }
        const uint32_t questId = go.goType == kGoGoober ? t->data[1] : go.goType == kGoChest ? t->data[8] : 0;
        if (questId && questInLog(questId)) return 1;
        if (go.goType == kGoChest) {   // a chest with an item a quest in the log still wants
            auto qt = data_->goQuestLoot.find(t->data[1]);
            if (qt != data_->goQuestLoot.end())
                for (const LootItem& li : qt->second)
                    if (questWantsItem(li.item)) return 1;
        }
    }
    return 0;
}

World::GoUse World::useGameObject(Entity& go, uint32_t nowMs) {
    if (!player_ || !go.used || go.objType != 5) return GoGone;
    if (d2(player_->x, player_->y, go.x, go.y) > kGoUseRange) return GoTooFar;
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (!t) return GoNothing;
    questEventObject(go, nowMs);   // batch I: a C++ script's object (the Brazier of the Herald ...)
    if (inst_.map == 469 && go.entry == 177808) return GoNothing;   // (go_orb_of_domination: the script alone, not its spell)
    if (go.goType == 1 || go.goType == 10) triggerLinkedTrap(go, *player_, nowMs);   // (GameObject::Use, BUTTON / GOOBER: the linked trap)
    switch (go.goType) {
        case 7: {   // GAMEOBJECT_TYPE_CHAIR (vMaNGOS GameObject::Use): sit on it: seat at the chair, SIT_LOW_CHAIR + the chair's height
            if (!player_->alive() || player_->inCombat()) return GoNothing;
            const uint8_t st = (uint8_t)(4 + std::min<uint32_t>(t->data[1], 6));   // 4..10: UNIT_STAND_STATE_SIT_LOW_CHAIR .. SIT_HIGH_CHAIR
            teleportPlayer(go.x, go.y, go.z, go.o);
            setStandState(*player_, st);
            return GoNothing;
        }
        case kGoQuestGiver:
            return GoQuestGiver;
        case kGoChest: {
            if (t->gather == 1) return GoNeedsHerbalism;
            if (t->gather == 2) return GoNeedsMining;
            if (t->data[8] && !questInLog(t->data[8])) return GoNeedsQuest;
            const bool credit = goDynFlags(go) && t->data[1] == 0;   // a quest chest without loot: using it counts
            questUseObject(go.entry);
            if (player_) triggerLinkedTrap(go, *player_, nowMs);   // (GameObject::Use, CHEST: its linked trap)
            if (credit) return GoQuestCredit;
            if (!go.goRolled) rollGoLoot(go);
            return GoLoot;
        }
        case kGoGoober: {
            if (t->data[1] && !questInLog(t->data[1])) return GoNeedsQuest;
            questUseObject(go.entry);
            go.goState = go.goState ? 0 : 1;
            // GAMEOBJECT_TYPE_GOOBER: the object's spell (data 10) is cast on the user - quest pickups, crates and tablets give their
            // item through it (GameObject::Use)
            if (t->data[10] && data_->spellInfo(t->data[10])) castSpell(*player_, t->data[10], player_->guid, nullptr, nowMs, true, 0);
            return GoQuestCredit;
        }
        case 22: {   // GAMEOBJECT_TYPE_SPELLCASTER: data 0 the spell, data 1 the charges (0: no limit)
            // data 1: the charges (a Lightwell's 5 / 6 / 7 ...): each use takes one, the object goes with the last (GameObject::Use)
            if (t->data[1] && go.goCharges < 0) go.goCharges = (int16_t)t->data[1];
            if (t->data[1] && go.goCharges == 0) return GoNothing;
            if (t->data[0] && data_->spellInfo(t->data[0])) castSpell(*player_, t->data[0], player_->guid, nullptr, nowMs, true, 0);
            if (t->data[1] && --go.goCharges <= 0 && go.owner) go.despawnMs = nowMs + 100;
            questUseObject(go.entry);
            return GoNothing;
        }
        case kGoDoor:
            // issue #70, as vMaNGOS: HandleGameObjectUseOpcode refuses GO_FLAG_NO_INTERACT (0x10) only - LOCKED (0x2, a tooltip) and
            // NODESPAWN (0x20, every dungeon door) do not; GameObject::PlayerCanUse checks the lock's (data 1) key items alone
            if (t->flags & 0x10u) return GoNeedsQuest;
            if (const std::vector<w3n::LockCase>* lock = t->data[1] ? data_->locks.lock(t->data[1]) : nullptr)
                for (const w3n::LockCase& c : *lock)
                    if (c.type == 1 && c.index && !hasItemInBags(c.index)) return GoNeedsQuest;
            [[fallthrough]];
        case kGoButton:
            questUseObject(go.entry);
            go.goState = go.goState ? 0 : 1;
            return GoToggled;
        default:
            questUseObject(go.entry);
            return GoNothing;
    }
}

void World::gameObjectLooted(Entity& go, uint32_t nowMs) {
    if (go.objType != 5 || go.goType != kGoChest) return;
    bool left = go.lootMoney != 0;
    for (int i = 0; i < go.lootCount; ++i) left = left || !go.loot[(size_t)i].taken;
    if (left) return;
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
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
            return;
        }
    }
    objectGone(go, nowMs);
}

// a spawned object goes, and comes back (or another of its pool does) after its respawn time
void World::objectGone(Entity& go, uint32_t nowMs) {
    const int32_t idx = go.goSpawn;
    const uint64_t guid = go.guid;
    if (idx >= 0 && (size_t)idx < goActive_.size()) {
        const GoSpawn& sp = data_->goSpawns[(size_t)idx];
        goActive_[(size_t)idx] = 0;
        if (sp.pool) {
            auto it = goPoolMembers_.find(sp.pool);
            std::vector<uint32_t> off;
            if (it != goPoolMembers_.end())
                for (uint32_t m : it->second)
                    if (!goEnabled_[m]) off.push_back(m);
            if (!off.empty()) {
                const uint32_t next = off[(size_t)rng_.below((uint32_t)off.size())];
                goEnabled_[(size_t)idx] = 0;
                goEnabled_[next] = 1;
                goRespawnAt_[next] = nowMs + sp.respawnMs;
            } else {
                goRespawnAt_[(size_t)idx] = nowMs + sp.respawnMs;
            }
        } else {
            goRespawnAt_[(size_t)idx] = nowMs + sp.respawnMs;
        }
    }
    go = Entity();
    emit(SimEvent::Vanish, guid, 0, 0, 0);
}

// ---------------------------------------------------------------- object quests
void World::questUseObject(uint32_t goEntry) {
    if (!data_) return;
    const uint32_t key = 0x80000000u | goEntry;
    for (QuestLogEntry& e : questLog_) {
        const QuestDef* q = data_->quest(e.id);
        if (!q || e.complete || e.failed) continue;   // parity audit Q2: a failed quest gains no progress
        for (int k = 0; k < 4; ++k) {
            if (q->killEntry[(size_t)k] != key || e.kills[k] >= q->killCount[(size_t)k]) continue;
            if (spellCastObjective(e.id, k)) continue;   // (batch B: a spell cast on it counts, not using it)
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
