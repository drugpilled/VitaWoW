// offline_mobs_epl.cpp - the Eastern Plaguelands caravan, Smokey's explosives, and the Ahn'Qiraj sandworm base (vMaNGOS scripts/eastern_kingdoms/eastern_plaguelands: npc_caravan_mule, npc_guard_didier,
// go_mark_of_detonation; boss_ouro: go_sandworm_base):
//   the caravan: the mule stands passive; hit, the whole caravan (its creature group) turns on the attacker. When the mule
//   dies, Guard Didier walks home, says his line, cries, offers his second gossip and the rest of the caravan is gone 90 s
//   later; if Didier dies they all go.
//   Mark of Detonation: Smokey's explosives (19250) on it kill the nearest Scourge Structure trigger within 8 yd, credit the
//   quest and light its ten fires for 3 minutes; the mark is gone.
//   the Sandworm Base plays its animation on the first use and is gone on the second.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t NPC_MULE = 16232, NPC_DIDIER = 16226, NPC_SCOURGE_STRUCTURE = 12247;
constexpr uint32_t GO_MARK_OF_DETONATION = 177668, GO_SANDWORM_BASE = 180795;
constexpr uint32_t SPELL_PLACING_EXPLOSIVES = 19250, SPELL_MARK_OF_DIDIER = 28114;
constexpr int32_t SAY_MULE_DIED = 12118;
constexpr uint32_t GOSSIP_NOT_STARTED = 7165, GOSSIP_MULE_DIED = 7168;
// the fire objects each Scourge Structure spawn lights (by database guid)
struct FireSet { uint32_t npc; uint32_t go[10]; };
constexpr FireSet kFires[] = {
    {53157, {35947, 35948, 35949, 35950, 35951, 35952, 35953, 35954, 35955, 35956}},
    {53168, {35936, 35937, 35938, 35939, 35940, 35941, 35942, 35943, 35944, 35945}},
    {54270, {35903, 35904, 35905, 35906, 35907, 35908, 35909, 35910, 35911, 35912}},
    {54271, {35892, 35893, 35894, 35895, 35896, 35897, 35898, 35899, 35900, 35901}},
    {56689, {35958, 35959, 35960, 35961, 35962, 35963, 35964, 35965, 35966, 35967}},
    {92232, {35881, 35882, 35883, 35884, 35885, 35886, 35887, 35888, 35889, 35890}},
    {92254, {35925, 35926, 35927, 35928, 35929, 35930, 35931, 35932, 35933, 35934}},
    {92262, {35914, 35915, 35916, 35917, 35918, 35919, 35920, 35921, 35922, 35923}},
};
}  // namespace

// Smokey's explosives on the Mark of Detonation (EffectDummyGameObj_go_mark_of_detonation)
bool World::mobsEplScriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs) {
    if (s.id != SPELL_PLACING_EXPLOSIVES || k != 0 || !t || t->objType != 5 || t->entry != GO_MARK_OF_DETONATION || !caster.self) return false;
    Entity* st = nullptr;
    float best = 8.0f;
    for (Entity& c : pool_) {
        if (!c.used || c.objType != 3 || !c.alive() || c.entry != NPC_SCOURGE_STRUCTURE) continue;
        const float d = std::hypot(c.x - t->x, c.y - t->y);
        if (d <= best) { best = d; st = &c; }
    }
    if (st) {
        questCredit(st->entry, st->guid);
        for (const FireSet& f : kFires)
            if (ekIsSpawn(*st, f.npc))
                for (uint32_t goGuid : f.go) {   // RESPAWN_GAMEOBJECT: each stays 180 s
                    auto it = data_->goSpawnByGuid.find(goGuid);
                    if (it == data_->goSpawnByGuid.end() || it->second >= data_->goSpawns.size()) continue;
                    const uint32_t idx = it->second;
                    if (idx < goEnabled_.size() && goEnabled_[idx] && !(idx < goRespawnAt_.size() && goRespawnAt_[idx] > nowMs)) continue;
                    if (idx < goEnabled_.size()) { goEnabled_[idx] = 1; goRespawnAt_[idx] = 0; }
                    updateGoActivation(nowMs, false);
                    for (Entity& go : goPool_)
                        if (go.used && go.goSpawn == (int32_t)idx) { go.goLootState = 0; go.despawnMs = nowMs + 180000u; break; }
                }
        st->hp = 0; onDeath(*st, *st, nowMs);   // DealDamage(itself, its health)
    }
    if (t->goSpawn >= 0) objectGone(*t, nowMs); else t->despawnMs = nowMs + 1;   // Despawn()
    return true;
}

// the sandworm base: the first use plays its animation, the second removes it
bool World::mobsEplObject(Entity& go, uint32_t nowMs) {
    if (go.entry != GO_SANDWORM_BASE) return false;
    MobAux& a = mobs_[go.guid];
    if (a.stage == 0) {
        a.stage = 1;
        emit(SimEvent::GameObjectCustomAnim, go.guid, 0, 0, 0, 0, 0);
    } else {
        mobs_.erase(go.guid);
        if (go.goSpawn >= 0) objectGone(go, nowMs); else go.despawnMs = nowMs + 1;   // Delete()
    }
    return true;
}

// Guard Didier / the mule: the group's reaction and the way the caravan ends
void World::mobsEplDied(Entity& e, uint32_t nowMs) {
    if (e.entry == NPC_DIDIER) {   // JustDied: the caravan goes with him
        for (Entity* m : groupMembersOf(e)) if (m != &e && m->alive()) m->despawnMs = nowMs + 1;
        return;
    }
    if (e.entry == NPC_MULE)
        for (Entity* m : groupMembersOf(e))
            if (m->entry == NPC_DIDIER && m->alive()) { MobAux& a = mobs_[m->guid]; a.t3 = 1; }   // GroupMemberJustDied: the mule died
}

void World::tickMobsEpl(uint32_t nowMs) {
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3) continue;
        if (e.entry == NPC_MULE || e.entry == NPC_DIDIER) {
            if (!e.alive()) continue;
            MobAux& a = mobs_[e.guid];
            if (a.stage == 0) {   // Reset / JustRespawned: passive; Didier offers his first menu
                a.stage = 1; a.t2 = (uint32_t)e.hp;
                e.reactState = 0;
                if (e.entry == NPC_DIDIER) setGossipMenu(e.guid, GOSSIP_NOT_STARTED);
            }
            if (a.stage == 1) {
                // DamageTaken while passive: the whole caravan takes up arms against the attacker
                if ((uint32_t)e.hp < a.t2 && e.reactState != 2) {
                    Entity* att = nullptr;
                    if (e.threatCount) att = entity(e.threat[0].who);
                    if (!att && player_ && player_->alive() && std::hypot(player_->x - e.x, player_->y - e.y) < 60.0f) att = player_;
                    if (att)
                        for (Entity* m : groupMembersOf(e)) {
                            if (!m->alive() || m->reactState == 2) continue;
                            m->reactState = 2;
                            sendAt(*m, *att);
                        }
                    e.reactState = 2;
                }
                a.t2 = (uint32_t)e.hp;
                // JustReachedHome after the mule died: Didier tells, cries, offers the second menu; the caravan is gone in 90 s
                if (e.entry == NPC_DIDIER && a.t3 == 1 && !e.victim && std::hypot(e.x - e.homeX, e.y - e.homeY) < 3.0f) {
                    a.t3 = 2;
                    e.moving = false;
                    aiSay(e, SAY_MULE_DIED, -1, nullptr);
                    emit(SimEvent::Emote, e.guid, 0, 18, 0, 0, 0);   // EMOTE_ONESHOT_CRY
                    setGossipMenu(e.guid, GOSSIP_MULE_DIED);
                    e.npcFlags |= 0x1u;   // UNIT_NPC_FLAG_GOSSIP
                    emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
                    for (Entity* m : groupMembersOf(e)) {
                        if (!m->alive()) continue;
                        removeAurasOf(*m, SPELL_MARK_OF_DIDIER, nowMs);
                        m->despawnMs = nowMs + 90000u;
                    }
                    e.despawnMs = nowMs + 90000u;
                }
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
