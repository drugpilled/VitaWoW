// offline_ek_dungeons3.cpp - the Eastern Kingdoms dungeons' events, part 3 (see offline_ek_dungeons.cpp):
//   Scholomance (instance_scholomance): the six bosses of the rooms dead (Theolen, Malicia, Illucia and Alexei Barov,
//     Polkelt, the Ravenian) - Darkmaster Gandling comes to his room.
//   Stratholme (instance_stratholme, mobs_cristal_zuggurat, go_gauntlet_gate, npc_crimson_guardsman,
//     boss_dathrohan_balnazzar; with offline_instances.cpp's Ramstein and postboxes): the Baroness, Nerub'enkan and Maleki
//     open their ziggurats; each Ash'ari Crystal toppled is called out, all three open the gauntlet and the Slaughterhouse
//     ports; the abominations dead bring Ramstein (the Baron's line, the ziggurat opens and shuts behind him); Ramstein
//     dead - the Mindless Undead pour out, and a minute later five Black Guard Sentries and the way to the Baron; the
//     sentries dead - the Baron's challenge. The Gauntlet Gate starts the Baron run: Ysida in her cage, the Baron's
//     Ultimatum (45, 10, 5, 1 min) and his lines; the Baron dead in time - the cage opens, Dead Man's Plea is done and
//     Ysida thanks you; too late - she dies. The Crimson Guardsman at the square's gate calls Timmy the Cruel when he
//     falls; Grand Crusader Dathrohan turns into Balnazzar at 40 % and his death raises skeletons.
//   The small scripts of both (scholo_trash.cpp, boss_vectus.cpp's student, stratholme.cpp, boss_cannon_master_willey.cpp's
//     cannon): Unstable Corpse (Dark Plague on the pull, Explosion in death), Reanimated Corpse (Dark Plague; at a lethal
//     blow it feigns death 10 s, Full Heal, once), Spectral Projection (Projection Leech feeds the caster 1000 and it is
//     gone), Vectus's students (the room and both bosses turn hostile on the pull; a transformed one's last death breaks
//     the group), the Ghost Hunting quest (Egan's Blaster tags a Restless Soul / Spectral or Ghostly Citizen, dead 5 s
//     later; the soul leaves a Freed Soul who follows, a citizen leaves 0-4 Restless Souls; Citizens curse with Haunting
//     Phantoms every 20 s and answer emotes), the plagued Supply Crates and the player's Scarlet cannon.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapScholo = 289, kMapStrat = 329;
constexpr uint32_t NOT_STARTED = 0, IN_PROGRESS = 1, FAIL = 2, DONE = 3, SPECIAL = 4;
constexpr int kYell = 14;
// ---- Scholomance
constexpr uint32_t SC_GANDLING = 0, SC_THEOLEN = 1, SC_MALICIA = 2, SC_ILLUCIA = 3, SC_ALEXEI = 4, SC_POLKELT = 5, SC_RAVENIAN = 6,
                   SC_KIRTONOS = 7, SC_VIEWING_DOOR = 14, SC_DARKREAVER = 15;
constexpr uint32_t NPC_GANDLING = 1853, NPC_KIRTONOS = 10506;
constexpr uint32_t GO_GATE_KIRTONOS = 175570, GO_BRAZIER_KIRTONOS = 175564, GO_VIEWING_ROOM_DOOR = 175167;
constexpr uint32_t kScholoRoomGates[6] = {177371, 177372, 177373, 177375, 177376, 177377};   // Illucia/Ravenian/Barov/Malicia/Polkelt/Theolen
struct ScholoBoss { uint32_t entry, type; };
constexpr ScholoBoss kScholoBosses[6] = {{11261, SC_THEOLEN}, {10505, SC_MALICIA}, {10502, SC_ILLUCIA}, {10504, SC_ALEXEI},
                                         {10901, SC_POLKELT}, {10507, SC_RAVENIAN}};
// ---- Stratholme
constexpr uint32_t STR_BARON_RUN = 0, STR_BARONESS = 1, STR_NERUB = 2, STR_PALLID = 3, STR_RAMSTEIN = 4, STR_BARON = 5, STR_CRYSTALS = 6;
constexpr uint32_t NPC_CRYSTAL = 10415, NPC_BARON = 10440, NPC_YSIDA = 16031, NPC_TIMMY = 10808, NPC_DATHROHAN = 10812, NPC_BALNAZZAR = 10813,
                   NPC_RAMSTEIN = 10439, NPC_BLACK_GUARD = 10394, NPC_MINDLESS_UNDEAD = 11030, NPC_SKEL_BERSERKER = 10391,
                   NPC_SKEL_GUARDIAN = 10390;
constexpr uint32_t GO_GAUNTLET_GATE = 175357, GO_ZIGGURAT1 = 175380, GO_ZIGGURAT2 = 175379, GO_ZIGGURAT3 = 175381, GO_ZIGGURAT4 = 175405,
                   GO_ZIGGURAT5 = 175796, GO_PORT_GAUNTLET = 175374, GO_PORT_SLAUGHTER = 175373, GO_CAGE_YSIDA = 181071;
constexpr int32_t SAY_CRYSTAL_DESTROYED = 6527, SAY_ALL_CRYSTALS_DESTROYED = 6289, RIVENDARE_YELL_45MIN = 11812, RIVENDARE_YELL_10MIN = 11813,
                  RIVENDARE_YELL_5MIN = 11815, YSIDA_YELL_5MIN = 11816, RIVENDARE_YELL_FAILED = 11814, RIVENDARE_YELL_RAMMSTEIN = 6398,
                  RAMMSTEIN_YELL_SPAWN = 6425, BLACKGUARD_YELL_SPAWN = 6415, RIVENDARE_YELL_READY = 6401, YSIDA_YELL_FAILED = 11817,
                  YSIDA_SAY_REWARD = 11931, TIMMY_SAY_SPAWN = 6150, SAY_DATHROHAN_AGGRO = 6441, SAY_DATHROHAN_TRANSFORM = 6447,
                  SAY_DATHROHAN_DEATH = 6442;
constexpr uint32_t SPELL_ULTIMATUM_45 = 27861, SPELL_ULTIMATUM_10 = 27863, SPELL_ULTIMATUM_5 = 27864, SPELL_ULTIMATUM_1 = 27865,
                   SPELL_BALNAZZAR_TRANSFORM = 17288;
constexpr uint32_t QUEST_DEAD_MANS_PLEA = 8945, GUID_TIMMY_SPAWNER = 54070;
constexpr uint32_t kRunMs = 45u * 60u * 1000u;
}  // namespace

bool World::ekMap3(uint32_t map) { return map == kMapScholo || map == kMapStrat || ekMap4(map); }

// Creature::UpdateEntry (as the UPDATE_ENTRY script command): another template's name, model, faction
void World::ekUpdateEntry(Entity& e, uint32_t entry) {
    const CreatureTemplate* t = data_ ? data_->creature(entry) : nullptr;
    if (!t) return;
    e.entry = t->entry;
    e.displayId = t->displayId;
    e.faction = t->faction;
    e.npcFlags = t->npcFlags;
    emit(SimEvent::UnitField, e.guid, 0, 3, (int32_t)e.entry, 0, 0);   // OBJECT_FIELD_ENTRY (the client asks for the new name)
    emit(SimEvent::UnitField, e.guid, 0, 131, (int32_t)e.displayId, 0, 0);
    emit(SimEvent::UnitField, e.guid, 0, 35, (int32_t)e.faction, 0, 0);
    emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
}

bool World::ekIsSpawn(const Entity& e, uint32_t dbGuid) const {
    if (!data_ || e.summoned) return false;
    auto it = data_->spawnByGuid.find(dbGuid);
    return it != data_->spawnByGuid.end() && (e.guid & 0xFFFFFF) == (uint64_t)it->second + 1;
}

void World::ekInstanceData3(uint32_t type, uint32_t value, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapScholo) {
        // remainders 46 (instance_scholomance::SetData): Kirtonos summoned - his gate shuts behind
        // you; a wipe (FAIL) opens it and resets the brazier so he can be called again; his death
        // opens it (OnCreatureDeath). The viewing-room door, once used, stays open for the
        // instance (go_viewing_room_door saves DONE; OnGameObjectCreate reopens it). Gandling
        // done or failed opens the six room gates again. TYPE_DARKREAVER (15) is storage only
        // upstream too - his summon is a database script, and the generic store already keeps it.
        if (type == SC_KIRTONOS) {
            if (value == IN_PROGRESS) ekObjectState(GO_GATE_KIRTONOS, 1);
            else if (value == FAIL) { ekObjectState(GO_GATE_KIRTONOS, 0); ekObjectState(GO_BRAZIER_KIRTONOS, 1); }
            else if (value == DONE) ekObjectState(GO_GATE_KIRTONOS, 0);
        }
        if (type == SC_DARKREAVER) return;   // storage only, as upstream
        if (type == SC_VIEWING_DOOR && value == DONE) ekObjectState(GO_VIEWING_ROOM_DOOR, 0);
        if (type == SC_GANDLING && (value == FAIL || value == DONE))
            for (uint32_t g : kScholoRoomGates) ekObjectState(g, 0);
        if (type >= SC_THEOLEN && type <= SC_RAVENIAN && value == DONE && instData(SC_GANDLING) == NOT_STARTED) {
            bool all = true;
            for (const ScholoBoss& b : kScholoBosses) all = all && instData(b.type) == DONE;
            if (all) {   // SummonGandlingIfPossible
                instData_[map][SC_GANDLING] = IN_PROGRESS;
                summonCreature(NPC_GANDLING, 180.771f, -5.4286f, 75.5702f, 1.29154f, 0, nowMs);
            }
        }
        return;
    }
    if (map == kMapStrat) {
        if (type == STR_BARONESS && value == DONE) ekObjectState(GO_ZIGGURAT1, 0);
        if (type == STR_NERUB && value == DONE) ekObjectState(GO_ZIGGURAT2, 0);
        if (type == STR_PALLID && value == DONE) ekObjectState(GO_ZIGGURAT3, 0);
        if (type == STR_BARON) {   // (the Baron's EventAI: IN_PROGRESS on his pull, FAIL on his evade)
            if (value == IN_PROGRESS) { ekObjectState(GO_ZIGGURAT4, 1); ekObjectState(GO_ZIGGURAT5, 1); }
            else { ekObjectState(GO_ZIGGURAT4, 0); ekObjectState(GO_ZIGGURAT5, 0); }
        }
        return;
    }
    ekInstanceData4(type, value, nowMs);
}

void World::ekObjectUse3(Entity& go, uint32_t nowMs) {
    ghostObjectUse(go, nowMs);
    if (inst_.map == kMapScholo) {
        // go_viewing_room_door::OnUse: save the door open (the use itself proceeds as normal)
        if (go.entry == GO_VIEWING_ROOM_DOOR && instData(SC_VIEWING_DOOR) != DONE) setInstData(SC_VIEWING_DOOR, DONE, nowMs);
        return;
    }
    if (inst_.map == kMapStrat) {
        if (go.entry == GO_GAUNTLET_GATE && instData(STR_BARON_RUN) == NOT_STARTED) {   // go_gauntlet_gate: the Baron run
            instData_[inst_.map][STR_BARON_RUN] = IN_PROGRESS;
            ek_.strRunEnd = nowMs + kRunMs;
            ek_.strRunPhase = 0;
            ek_.ysida = 0;   // (she is summoned in her cage once you are near it: the world is kept around you)
        }
        return;
    }
    ekObjectUse4(go, nowMs);
}

void World::ekDied3(Entity& e, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    ghostDied(e, nowMs);
    if (map == kMapScholo) {
        for (const ScholoBoss& b : kScholoBosses) if (e.entry == b.entry) setInstData(b.type, DONE, nowMs);
        if (e.entry == NPC_KIRTONOS) setInstData(SC_KIRTONOS, DONE, nowMs);   // remainders 46: gate opens, brazier spent
        if (e.entry == NPC_GANDLING) setInstData(SC_GANDLING, DONE, nowMs);   // remainders 46: the room gates open
        return;
    }
    if (map != kMapStrat) { ekDied4(e, nowMs); return; }
    switch (e.entry) {
        case 10436: setInstData(STR_BARONESS, DONE, nowMs); break;
        case 10437: setInstData(STR_NERUB, DONE, nowMs); break;
        case 10438: setInstData(STR_PALLID, DONE, nowMs); break;
        case NPC_CRYSTAL: {   // the crystal is called out; all three - the Slaughterhouse is open to you
            aiSay(e, SAY_CRYSTAL_DESTROYED, kYell, nullptr);
            if (allSpawnsDead(NPC_CRYSTAL) && instData(STR_CRYSTALS) != DONE) {
                instData_[map][STR_CRYSTALS] = DONE;
                ekObjectState(GO_PORT_GAUNTLET, 0);
                ekObjectState(GO_PORT_SLAUGHTER, 0);
                aiSay(e, SAY_ALL_CRYSTALS_DESTROYED, kYell, nullptr);
            }
            break;
        }
        case NPC_RAMSTEIN:   // the Mindless Undead pour out; a minute later the sentries
            if (!e.summoned) break;
            instData_[map][STR_RAMSTEIN] = DONE;
            for (int i = 0; i < 34; ++i) {
                const float a = (float)rng_.below(628) / 100.0f, r = (float)rng_.below(1000) / 100.0f;
                if (Entity* u = summonCreature(NPC_MINDLESS_UNDEAD, 3929.6f + (float)rng_.below(300) / 100.0f, -3384.3f + (float)rng_.below(300) / 100.0f,
                                               120.0f, 4.88f, 1800000, nowMs)) {
                    u->homeX = 4012.0f + std::cos(a) * r; u->homeY = -3418.92f + std::sin(a) * r; u->homeZ = 117.294f;
                    Brain& b = brain(*u, nowMs); b.idleMoving = true; b.idleX = 3941.29f; b.idleY = -3394.84f;
                }
            }
            ek_.strSentriesAt = nowMs + 60000;
            break;
        case NPC_BLACK_GUARD:
            if (e.summoned && ++ek_.strGuardsDead == 5)
                if (Entity* b = nearestOfEntry(NPC_BARON, 4032.8f, -3333.0f, 300.0f)) aiSay(*b, RIVENDARE_YELL_READY, kYell, nullptr);
            break;
        case NPC_BARON:   // the run: in time - Ysida is free
            if (instData(STR_BARON_RUN) == IN_PROGRESS) {
                for (uint32_t s : {SPELL_ULTIMATUM_45, SPELL_ULTIMATUM_10, SPELL_ULTIMATUM_5, SPELL_ULTIMATUM_1}) removeAurasOf(*player_, s, nowMs);
                if (questInLog(QUEST_DEAD_MANS_PLEA) && !questComplete(QUEST_DEAD_MANS_PLEA)) questEventHappens(QUEST_DEAD_MANS_PLEA);
                instData_[map][STR_BARON_RUN] = DONE;
                ek_.strRunEnd = 0;
                ekObjectState(GO_CAGE_YSIDA, 0);
                if (Entity* y = entity(ek_.ysida)) {
                    y->npcFlags = 0x1u | 0x2u; emit(SimEvent::UnitField, y->guid, 0, 147, (int32_t)y->npcFlags, 0, 0);
                    Brain& b = brain(*y, nowMs); b.idleMoving = true; b.idleX = 4041.2f; b.idleY = -3339.0f;
                    y->homeX = 4041.2f; y->homeY = -3339.0f; y->homeZ = 115.1f;
                    y->despawnMs = 0;
                }
                ek_.strRewardAt = nowMs + 5000;
            }
            setInstData(STR_BARON, DONE, nowMs);
            break;
        case 10418:   // the Crimson Guardsman at the square's gate: Timmy
            if (ekIsSpawn(e, GUID_TIMMY_SPAWNER) && !instData(100)) {
                instData_[map][100] = 1;
                if (Entity* t = summonCreature(NPC_TIMMY, 3614.7f, -3187.64f, 131.406f, 0, 0, nowMs)) aiSay(*t, TIMMY_SAY_SPAWN, kYell, nullptr);
            }
            break;
        case NPC_BALNAZZAR: case NPC_DATHROHAN: {   // his death: his line, and the skeletons rise in eight groups of four
            aiSay(e, SAY_DATHROHAN_DEATH, -1, nullptr);
            // boss_dathrohan_balnazzarAI::JustDied: m_aSummonPoint, each point a Berserker or a Guardian at random,
            // left where they stand (they take whoever comes by), an hour at most
            static const float kSkelPoints[32][4] = {
                {3444.156f, -3090.626f, 135.002f, 2.240f}, {3449.123f, -3087.009f, 135.002f, 2.240f},
                {3446.246f, -3093.466f, 135.002f, 2.240f}, {3451.160f, -3089.904f, 135.002f, 2.240f},
                {3457.995f, -3080.916f, 135.002f, 3.784f}, {3454.302f, -3076.330f, 135.002f, 3.784f},
                {3460.975f, -3078.901f, 135.002f, 3.784f}, {3457.338f, -3073.979f, 135.002f, 3.784f},
                {3479.995f, -3062.916f, 135.002f, 3.784f}, {3476.302f, -3058.330f, 135.002f, 3.784f},
                {3482.975f, -3060.901f, 135.002f, 3.784f}, {3479.338f, -3055.979f, 135.002f, 3.784f},
                {3501.995f, -3074.916f, 134.997f, 3.784f}, {3498.302f, -3070.330f, 134.997f, 3.784f},
                {3504.975f, -3072.901f, 134.997f, 3.784f}, {3501.338f, -3067.979f, 134.997f, 3.784f},
                {3530.995f, -3053.916f, 134.997f, 3.784f}, {3527.302f, -3049.330f, 134.997f, 3.784f},
                {3533.975f, -3051.901f, 134.997f, 3.784f}, {3530.338f, -3046.979f, 134.997f, 3.784f},
                {3559.995f, -3065.916f, 134.997f, 3.784f}, {3556.302f, -3061.330f, 134.997f, 3.784f},
                {3562.975f, -3063.901f, 134.997f, 3.784f}, {3559.338f, -3058.979f, 134.997f, 3.784f},
                {3591.995f, -3085.916f, 135.664f, 3.784f}, {3588.302f, -3081.330f, 135.664f, 3.784f},
                {3594.975f, -3083.901f, 135.664f, 3.784f}, {3591.338f, -3078.979f, 135.664f, 3.784f},
                {3624.995f, -3091.916f, 134.122f, 3.784f}, {3621.302f, -3087.330f, 134.122f, 3.784f},
                {3627.975f, -3089.901f, 134.122f, 3.784f}, {3624.338f, -3084.979f, 134.122f, 3.784f}};
            for (const auto& pt : kSkelPoints)
                if (Entity* s = summonCreature(rng_.below(2) ? NPC_SKEL_GUARDIAN : NPC_SKEL_BERSERKER, pt[0], pt[1], pt[2], pt[3], 3600000, nowMs))
                    s->keepFar = true;   // (the far groups wait where they rose, past the world's keep-around-you range)
            ek_.dathrohan = 0;
            break;
        }
        default: break;
    }
}

void World::ekTick3(uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapScholo || map == kMapStrat) tickGhosts(nowMs);
    if (map == kMapScholo) { tickScholomance(nowMs); return; }
    if (map == kMapStrat) { tickStratholme(nowMs); return; }
    ekTick4(nowMs);
}

// Scholomance room bosses (remainders 33 D1). Illucia / Alexei Barov and the
// Ravenian were checked in passing: their extracted timers and targets already
// match their scripts, so no port is needed for them.
void World::tickScholomance(uint32_t nowMs) {
    // Doctor Theolen Krastinov (boss_doctor_theolen_krastinov): Rend and Backhand
    // timers matched extraction, but Frenzy was extracted ungated (it fired a
    // second into the pull instead of under 26 % health) and Backhand's threat
    // wipe was missing. Timers rearm landed or not, as upstream; the Frenzy
    // timer only runs while he is under 26 %, and rearms only on a landed cast
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 11261) continue;
        kdStripExtracted(e, 16509, nowMs);
        kdStripExtracted(e, 18103, nowMs);
        kdStripExtracted(e, 8269, nowMs);
        if (e.victim) {
            if (!ek_.theoRendAt) {
                ek_.theoRendAt = nowMs + 8000;
                ek_.theoBackAt = nowMs + 9000;
                ek_.theoFrenzyIn = 1000;
                ek_.theoLast = nowMs;
            }
            if (nowMs >= ek_.theoRendAt) {
                if (Entity* v = entity(e.victim)) aiTryCast(e, v, 16509, 0, 100, nowMs);
                ek_.theoRendAt = nowMs + 10000;
            }
            if (nowMs >= ek_.theoBackAt) {
                if (Entity* v = entity(e.victim)) {
                    aiTryCast(e, v, 18103, 0, 100, nowMs);
                    for (int i = 0; i < e.threatCount; ++i)
                        if (e.threat[i].who == v->guid) e.threat[i].value = e.threat[i].temp = 0;   // DoModifyThreatPercent(-100)
                }
                ek_.theoBackAt = nowMs + 10000;
            }
            if (e.maxHp && (int64_t)e.hp * 100 < (int64_t)e.maxHp * 26) {
                const uint32_t elapsed = nowMs - ek_.theoLast;
                if (elapsed >= ek_.theoFrenzyIn) {
                    if (aiTryCast(e, &e, 8269, 0, 100, nowMs) == 0) {
                        aiSay(e, 7797, -1, nullptr);   // EMOTE_GENERIC_FRENZY_KILL
                        ek_.theoFrenzyIn = 120000;
                    } else ek_.theoFrenzyIn = 0;
                } else ek_.theoFrenzyIn -= elapsed;
            }
            ek_.theoLast = nowMs;
        } else if (!e.threatCount) ek_.theoRendAt = ek_.theoBackAt = 0;
        break;
    }
    // Instructor Malicia (boss_instructor_malicia): Call of Graves, Corruption
    // and Renew matched extraction, but her heals come in bursts - three Flash
    // Heals 5 s apart, three Healing Touches 5.5 s apart, then a 30 s rest -
    // where extraction flattened both to a plain 30 s repeat. (Upstream's
    // Healing Touch burst checks the timer variable instead of the counter;
    // that slip is not reproduced.) Timers rearm landed or not, as upstream
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 10505) continue;
        kdStripExtracted(e, 17831, nowMs);
        kdStripExtracted(e, 11672, nowMs);
        kdStripExtracted(e, 10917, nowMs);
        kdStripExtracted(e, 10929, nowMs);
        kdStripExtracted(e, 9889, nowMs);
        if (e.victim) {
            if (!ek_.malGravesAt) {
                ek_.malGravesAt = nowMs + 4000;
                ek_.malCorrAt = nowMs + 8000;
                ek_.malRenewAt = nowMs + 15000;
                ek_.malFlashAt = nowMs + 22000;
                ek_.malTouchAt = nowMs + 25000;
                ek_.malFlashCount = ek_.malTouchCount = 0;
            }
            if (nowMs >= ek_.malGravesAt) {
                if (Entity* v = entity(e.victim)) aiTryCast(e, v, 17831, 0, 100, nowMs);
                ek_.malGravesAt = nowMs + 65000;
            }
            if (nowMs >= ek_.malCorrAt) {
                std::vector<Entity*> cand;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive()) cand.push_back(t);
                if (!cand.empty()) aiTryCast(e, cand[rng_.below((uint32_t)cand.size())], 11672, 0, 100, nowMs);
                ek_.malCorrAt = nowMs + 24000;
            }
            if (nowMs >= ek_.malRenewAt) {
                aiTryCast(e, &e, 10929, 0, 100, nowMs);
                ek_.malRenewAt = nowMs + 10000;
            }
            if (nowMs >= ek_.malFlashAt) {
                aiTryCast(e, &e, 10917, 0, 100, nowMs);
                if (ek_.malFlashCount < 2) { ek_.malFlashAt = nowMs + 5000; ++ek_.malFlashCount; }
                else { ek_.malFlashCount = 0; ek_.malFlashAt = nowMs + 30000; }
            }
            if (nowMs >= ek_.malTouchAt) {
                aiTryCast(e, &e, 9889, 0, 100, nowMs);
                if (ek_.malTouchCount < 2) { ek_.malTouchAt = nowMs + 5500; ++ek_.malTouchCount; }
                else { ek_.malTouchCount = 0; ek_.malTouchAt = nowMs + 30000; }
            }
        } else if (!e.threatCount) ek_.malGravesAt = ek_.malCorrAt = ek_.malRenewAt = ek_.malFlashAt = ek_.malTouchAt = 0;
        break;
    }
    // Lorekeeper Polkelt (boss_lorekeeper_polkelt): his three timed casts
    // matched extraction, but the Dark Plague aura he puts on himself on the
    // pull was never extracted, so it never ran
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 10901) continue;
        if (e.victim) {
            if (!ek_.polkAggro) {
                ek_.polkAggro = true;
                aiTryCast(e, &e, 12038, 0x2u | 0x20u, 100, nowMs);   // CF_TRIGGERED | CF_AURA_NOT_PRESENT
            }
        } else if (!e.threatCount) ek_.polkAggro = false;
        break;
    }
}

void World::tickStratholme(uint32_t nowMs) {
    // instance_stratholme::Update: the Unforgiven and his phantoms, the first time someone comes by
    if (!ek_.strUnforgiven && player_ && player_->alive() && std::hypot(player_->x - 3712.607f, player_->y + 3429.338f) < 10.0f &&
        std::fabs(player_->z - 131.0f) < 10.0f) {
        ek_.strUnforgiven = true;
        static const float kUnf[5][5] = {{10516, 3719.82f, -3426.25f, 131.844f, 3.3412f}, {10387, 3715.85f, -3428.25f, 131.442f, 3.57792f},
                                         {10387, 3714.14f, -3423.75f, 131.673f, 3.61283f}, {10387, 3721.93f, -3429.88f, 131.844f, 3.33358f},
                                         {10387, 3718.09f, -3432.27f, 131.306f, 4.3381f}};
        for (const auto& u : kUnf) summonCreature((uint32_t)u[0], u[1], u[2], u[3], u[4], 0, nowMs);
    }
    // the gate traps (the Scarlet side, the undead side): both portcullises down, 30 plagued critters, up again in 20 s
    static const float kTrap[2][3] = {{3612.29f, -3335.39f, 124.077f}, {3919.88f, -3547.34f, 134.269f}};
    static const uint32_t kGates[2][2] = {{175351, 175350}, {175355, 175354}};
    for (int i = 0; i < 2; ++i) {
        uint32_t* tm = ek_.strTrap[i];
        if (tm[0] && nowMs >= tm[0]) tm[0] = 0;
        if (!tm[0] && player_ && player_->alive() && std::hypot(player_->x - kTrap[i][0], player_->y - kTrap[i][1]) < 5.5f) {   // DoGateTrap
            for (uint32_t g : kGates[i]) ekObjectState(g, 1, kTrap[i][0], kTrap[i][1], 30.0f);
            tm[0] = nowMs + 30u * 60000u; tm[1] = nowMs + 20000; tm[2] = nowMs + 2000;
        }
        if (tm[1] && nowMs >= tm[1]) { for (uint32_t g : kGates[i]) ekObjectState(g, 0, kTrap[i][0], kTrap[i][1], 30.0f); tm[1] = 0; }
        if (tm[2] && nowMs >= tm[2]) {   // DoSpawnPlaguedCritters
            tm[2] = 0;
            static const uint32_t kCritters[3] = {10441, 10536, 10461};
            const uint32_t entry = kCritters[rng_.below(3)];
            for (int k = 0; k < 30; ++k) {
                const float a = (float)rng_.below(6283) / 1000.0f, d = (float)rng_.below(800) / 100.0f;
                if (Entity* c = summonCreature(entry, kTrap[i][0] + std::cos(a) * d, kTrap[i][1] + std::sin(a) * d, kTrap[i][2], a, 0, nowMs))
                    if (player_ && player_->alive()) ekHostileTo(*c, *player_);
            }
        }
    }
    // Ramstein (offline_instances.cpp summons him when the abominations are dead): the Baron's line, the ziggurat opens
    // and shuts behind him, his own line
    if (instanceFlag(NPC_RAMSTEIN) && !ek_.strRamsteinSeen) {
        ek_.strRamsteinSeen = true;
        if (instData(STR_RAMSTEIN) != DONE) {
            if (Entity* b = nearestOfEntry(NPC_BARON, 4032.8f, -3333.0f, 300.0f)) aiSay(*b, RIVENDARE_YELL_RAMMSTEIN, kYell, nullptr);
            ekObjectState(GO_ZIGGURAT4, 0);
            ek_.strRamsteinAt = nowMs + 5000;
        }
    }
    if (ek_.strRamsteinAt && nowMs >= ek_.strRamsteinAt) {
        ek_.strRamsteinAt = 0;
        ekObjectState(GO_ZIGGURAT4, 1);
        if (Entity* r = nearestOfEntry(NPC_RAMSTEIN, 4032.0f, -3400.0f, 200.0f)) aiSay(*r, RAMMSTEIN_YELL_SPAWN, kYell, nullptr);
    }
    if (ek_.strSentriesAt && nowMs >= ek_.strSentriesAt) {   // five Black Guard Sentries, the way to the Baron
        ek_.strSentriesAt = 0;
        ek_.strGuardsDead = 0;
        for (int i = 0; i < 5; ++i)
            if (Entity* g = summonCreature(NPC_BLACK_GUARD, 4032.84f + (float)rng_.below(3), -3380.567f + (float)rng_.below(3), 119.739571f, 4.7614f, 1800000, nowMs)) {
                g->homeX = 4033.34f; g->homeY = -3419.75f; g->homeZ = 116.35f;
                Brain& b = brain(*g, nowMs); b.idleMoving = true; b.idleX = g->homeX; b.idleY = g->homeY;
                if (i == 0) aiSay(*g, BLACKGUARD_YELL_SPAWN, kYell, nullptr);
            }
        ekObjectState(GO_ZIGGURAT4, 0);
        ekObjectState(GO_ZIGGURAT5, 0);
    }
    // Ysida in her cage (summoned when the run starts - here when you come near: the world is kept around you)
    if (instData(STR_BARON_RUN) == IN_PROGRESS && !entity(ek_.ysida) && std::hypot(player_->x - 4044.163f, player_->y + 3334.2f) < 150.0f)
        if (Entity* y = summonCreature(NPC_YSIDA, 4044.163f, -3334.2f, 115.0596f, 4.2f, 3600000, nowMs)) {
            ek_.ysida = y->guid;
            y->npcFlags = 0; emit(SimEvent::UnitField, y->guid, 0, 147, 0, 0, 0);
        }
    // the Baron run
    if (ek_.strRunEnd && instData(STR_BARON_RUN) == IN_PROGRESS) {
        const uint32_t left = ek_.strRunEnd > nowMs ? ek_.strRunEnd - nowMs : 0;
        Entity* baron = nearestOfEntry(NPC_BARON, 4032.8f, -3333.0f, 400.0f);
        auto ultimatum = [&](uint32_t spell) { if (player_ && !hasAura(*player_, spell)) castSpell(*player_, spell, player_->guid, nullptr, nowMs, true, 0); };
        if (ek_.strRunPhase == 0) { ++ek_.strRunPhase; if (baron) aiSay(*baron, RIVENDARE_YELL_45MIN, kYell, nullptr); ultimatum(SPELL_ULTIMATUM_45); }
        if (ek_.strRunPhase == 1 && left <= 10u * 60000u) { ++ek_.strRunPhase; if (baron) aiSay(*baron, RIVENDARE_YELL_10MIN, kYell, nullptr); ultimatum(SPELL_ULTIMATUM_10); }
        if (ek_.strRunPhase == 2 && left <= 5u * 60000u) { ++ek_.strRunPhase; if (baron) aiSay(*baron, RIVENDARE_YELL_5MIN, kYell, nullptr); ultimatum(SPELL_ULTIMATUM_5); }
        if (ek_.strRunPhase == 3 && left + 3000 <= 5u * 60000u) { ++ek_.strRunPhase; if (Entity* y = entity(ek_.ysida)) aiSay(*y, YSIDA_YELL_5MIN, kYell, nullptr); }
        if (ek_.strRunPhase == 4 && left <= 60000u) { ++ek_.strRunPhase; ultimatum(SPELL_ULTIMATUM_1); }
        if (!left) {   // too late: Ysida dies
            ek_.strRunEnd = 0;
            instData_[inst_.map][STR_BARON_RUN] = FAIL;
            if (baron) aiSay(*baron, RIVENDARE_YELL_FAILED, kYell, nullptr);
            ekObjectState(GO_CAGE_YSIDA, 0);
            if (Entity* y = entity(ek_.ysida)) { aiSay(*y, YSIDA_YELL_FAILED, kYell, nullptr); applyDamage(*y, *y, y->hp + 10, 5, 0, nowMs); }
        }
    }
    if (ek_.strRewardAt && nowMs >= ek_.strRewardAt) {
        ek_.strRewardAt = 0;
        if (Entity* y = entity(ek_.ysida)) aiSay(*y, YSIDA_SAY_REWARD, -1, nullptr);
    }
    // Grand Crusader Dathrohan: his line at the pull, Balnazzar under 40 %
    Entity* d = ek_.dathrohan ? entity(ek_.dathrohan) : nullptr;
    if (!d) { d = nearestOfEntry(NPC_DATHROHAN, player_->x, player_->y, 80.0f); if (d) { ek_.dathrohan = d->guid; ek_.dathPhase = 0; ek_.dathSayAt = 0; } }
    // boss_dathrohan_balnazzarAI::Reset: a wipe puts him back as Dathrohan (entry, model, faction), to transform again
    if (d && d->alive() && d->entry == NPC_BALNAZZAR && !d->victim && !brain(*d, nowMs).inCombat) {
        ekUpdateEntry(*d, NPC_DATHROHAN);
        ek_.dathPhase = 0;
        ek_.dathSayAt = 0;
    }
    if (d && d->alive()) {
        // The extracted spell list carries both forms' casts (the script's timers, merged):
        // Dathrohan was casting Shadow Shock / Psychic Scream / Sleep / Mind Control before
        // the transform and Balnazzar kept Crusader's Hammer / Strike / Holy Strike after it.
        // Gate the list to the form he is in (Mind Blast is both); the other form's timers
        // only start counting once he is that form, as upstream. During the 4 s transform
        // pause he casts nothing at all.
        static const uint32_t kDathSpells[] = {17286, 17281, 17284, 17287};            // Hammer, Crusader Strike, Holy Strike, Mind Blast
        static const uint32_t kBalnSpells[] = {17287, 17399, 13704, 12098, 17405};    // Mind Blast, Shadow Shock, Psychic Scream, Sleep, Mind Control
        const bool transforming = ek_.dathSayAt && nowMs < ek_.dathSayAt;
        const uint32_t* allow = transforming ? nullptr : d->entry == NPC_BALNAZZAR ? kBalnSpells : kDathSpells;
        const size_t nAllow = transforming ? 0 : d->entry == NPC_BALNAZZAR ? 5 : 4;
        Brain& db = brain(*d, nowMs);
        bool gated = db.spells.size() == nAllow;
        if (gated) for (const Brain::Spell& sp : db.spells)
            if (!sp.e || std::find(allow, allow + nAllow, sp.e->spell) == allow + nAllow) gated = false;
        if (!gated && data_) {
            std::vector<Brain::Spell> kept;
            if (const CreatureAIInfo* ai = data_->creatureAIInfo(NPC_DATHROHAN); ai && ai->spellList)
                if (auto it = data_->spellLists.find(ai->spellList); it != data_->spellLists.end())
                    for (const AISpellEntry& s : it->second) {
                        if (std::find(allow, allow + nAllow, s.spell) == allow + nAllow) continue;
                        uint32_t cd = s.initMin;   // (the script's Reset timer for this cast)
                        for (const Brain::Spell& sp : db.spells) if (sp.e && sp.e->spell == s.spell) cd = sp.cooldown;
                        kept.push_back({&s, cd});
                    }
            db.spells = std::move(kept);
        }
        if (transforming) db.combatMovement = db.meleeAttack = false;   // UpdateAI returns through the pause
        if (ek_.dathSayAt && nowMs >= ek_.dathSayAt) {   // m_uiTransform_Timer out: his line, then the fight resumes
            ek_.dathSayAt = 0;
            db.combatMovement = db.meleeAttack = true;
            aiSay(*d, SAY_DATHROHAN_TRANSFORM, -1, nullptr);
        }
    }
    if (d && d->alive() && d->victim) {
        if (ek_.dathPhase == 0) { ek_.dathPhase = 1; aiSay(*d, SAY_DATHROHAN_AGGRO, -1, nullptr); }
        if (ek_.dathPhase == 1 && d->entry == NPC_DATHROHAN && (int64_t)d->hp * 100 < (int64_t)d->maxHp * 40) {
            ek_.dathPhase = 2;
            cancelSpellCast(*d, 35, nowMs);   // InterruptNonMeleeSpells(false)
            castSpell(*d, SPELL_BALNAZZAR_TRANSFORM, d->guid, nullptr, nowMs, true, 0);
            ekUpdateEntry(*d, NPC_BALNAZZAR);
            d->hp = (int32_t)d->maxHp;   // (the transform spell restores him whole)
            ek_.dathSayAt = nowMs + 4000;
        }
    }
}


// ---------------------------------------------------------------- the small scripts (parity r2)
namespace {
constexpr uint32_t NPC_UNSTABLE_CORPSE = 10480, NPC_REANIMATED_CORPSE = 10481, NPC_SPECTRAL_PROJECTION = 11263, NPC_STUDENT = 10475,
                   NPC_MARDUK = 10433, NPC_VECTUS = 10432, NPC_RESTLESS_SOUL = 11122, NPC_FREED_SOUL = 11136,
                   NPC_SPECTRAL_CITIZEN = 10384, NPC_GHOSTLY_CITIZEN = 10385;
constexpr uint32_t SPELL_DARK_PLAGUE_AURA = 12038, SPELL_FULL_HEAL = 17683, SPELL_EXPLOSION = 17689, SPELL_PROJECTION_LEECH = 17652,
                   SPELL_STUDENT_TRANSFORM = 18115, SPELL_EGAN_BLASTER = 17368, SPELL_SOUL_FREED = 17370, SPELL_HAUNTING_PHANTOM = 16336,
                   SPELL_SLAP = 6754, SPELL_CANNON_FIRE = 17278;
constexpr uint32_t QUEST_RESTLESS_SOUL = 5282, GO_DAWNS_GAMBIT = 177304;
constexpr int32_t VECTUS_SPEECH_GAMBIT = 6883;
constexpr uint32_t CF_TRIGGERED_ = 0x2u, CF_AURA_NOT_PRESENT_ = 0x20u;
constexpr uint32_t UF_FACTION = 35, UF_HEALTH_ = 22, UF_DYNAMIC_FLAGS = 143, UF_EMOTE_STATE = 148;
constexpr uint32_t DYNFLAG_DEAD = 0x20;
constexpr uint32_t TEXTEMOTE_BOW = 17, TEXTEMOTE_DANCE = 34, TEXTEMOTE_KISS = 58, TEXTEMOTE_RUDE = 77, TEXTEMOTE_WAVE = 101;
constexpr uint32_t FACTION_MONSTER = 16;
constexpr uint32_t kSupplyCrates[3] = {176307, 176308, 176309};
}  // namespace

void World::tickGhosts(uint32_t nowMs) {
    if (!player_) return;
    const bool scholo = inst_.map == kMapScholo;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive()) continue;
        const uint32_t en = e.entry;
        if (scholo ? (en != NPC_UNSTABLE_CORPSE && en != NPC_REANIMATED_CORPSE && en != NPC_STUDENT && en != NPC_VECTUS)
                   : (en != NPC_RESTLESS_SOUL && en != NPC_SPECTRAL_CITIZEN && en != NPC_GHOSTLY_CITIZEN && en != NPC_FREED_SOUL))
            continue;
        auto ins = ghost_.try_emplace(e.guid);
        GhostState& st = ins.first->second;
        const uint32_t diff = ins.second || !st.last ? 0 : nowMs - st.last;
        st.last = nowMs;
        const bool fighting = e.victim != 0;
        const bool anyThreat = fighting || e.threatCount > 0;
        const bool fresh = ins.second;
        if (fresh && en == NPC_FREED_SOUL) {   // mob_freed_soulAI::Reset: one of five lines
            static const int32_t kLines[5] = {6451, 6452, 6453, 6454, 6455};
            aiSay(e, kLines[rng_.below(5)], -1, nullptr);
        }
        // Reset (evade / respawn): the script's own state starts over
        if (st.combat && !anyThreat && !st.healAt) {
            st.combat = false; st.aggro = false; st.ressed = false; st.evaded = false;
            st.tagged = false; st.dieLeft = 5000; st.hauntLeft = 20000;
            if (en == NPC_STUDENT && st.transformed && !hasAura(e, SPELL_STUDENT_TRANSFORM))   // EnterEvadeMode: the transform comes back
                castSpell(e, SPELL_STUDENT_TRANSFORM, e.guid, nullptr, nowMs, true, 0);
        }
        if (anyThreat) st.combat = true;
        switch (en) {
            case NPC_UNSTABLE_CORPSE:
                if (fighting && !st.aggro) {   // Aggro
                    st.aggro = true;
                    aiTryCast(e, &e, SPELL_DARK_PLAGUE_AURA, CF_TRIGGERED_ | CF_AURA_NOT_PRESENT_, 100, nowMs);
                }
                break;
            case NPC_REANIMATED_CORPSE: {
                Brain& b = brain(e, nowMs);
                if (fresh || (!st.combat && !st.ressed && !st.healAt && !b.invincibleHp)) b.invincibleHp = 1;   // Reset: SetInvincibilityHpThreshold(1)
                if (fighting && !st.aggro) {
                    st.aggro = true;
                    aiTryCast(e, &e, SPELL_DARK_PLAGUE_AURA, CF_TRIGGERED_ | CF_AURA_NOT_PRESENT_, 100, nowMs);
                }
                // DamageTaken: a blow that would kill (health held at 1 by the invincibility threshold) - down for 10 s
                if (!st.ressed && !st.healAt && st.combat && e.hp <= 1) {
                    e.hp = 1;
                    b.scriptMove = 2;   // MoveIdle: it holds (its threat stays: it is still in the fight)
                    setStandState(e, 7);
                    emit(SimEvent::UnitField, e.guid, 0, UF_DYNAMIC_FLAGS, (int32_t)DYNFLAG_DEAD, 0, 0);
                    st.healAt = nowMs + 10000;
                    st.feigned = true;
                }
                if (st.healAt && nowMs >= st.healAt) {   // Resurrect
                    castSpell(e, SPELL_FULL_HEAL, e.guid, nullptr, nowMs, true, 0);
                    if (e.hp < (int32_t)e.maxHp) e.hp = (int32_t)e.maxHp;
                    setStandState(e, 0);
                    emit(SimEvent::UnitField, e.guid, 0, UF_DYNAMIC_FLAGS, 0, 0, 0);
                    b.invincibleHp = 0;
                    b.scriptMove = 0;
                    st.healAt = 0; st.ressed = true; st.feigned = false;   // (AttackStop: it takes its target from the threat again)
                }
                break;
            }
            case NPC_STUDENT: {
                if (hasAura(e, SPELL_STUDENT_TRANSFORM)) st.transformed = true;   // SpellHit
                if (fighting && !st.aggro) {   // Aggro: the viewing room and both bosses turn hostile
                    st.aggro = true;
                    auto hostile = [&](Entity& o) {
                        if (o.faction == FACTION_MONSTER) return;
                        o.faction = FACTION_MONSTER;
                        emit(SimEvent::UnitField, o.guid, 0, UF_FACTION, (int32_t)FACTION_MONSTER, 0, 0);
                    };
                    for (Entity& o : pool_)
                        if (o.used && o.objType == 3 && o.alive() && o.entry == NPC_STUDENT && std::hypot(o.x - e.x, o.y - e.y) <= 100.0f) hostile(o);
                    if (Entity* m = nearestOfEntry(NPC_MARDUK, e.x, e.y, 100.0f)) hostile(*m);
                    if (Entity* v = nearestOfEntry(NPC_VECTUS, e.x, e.y, 100.0f)) hostile(*v);
                }
                break;
            }
            case NPC_VECTUS: {
                // boss_vectusAI::UpdateAI, the Gambit event (Nostalrius): the Dawn's Gambit trap (spell 17045, the quest item) is found
                // within 100 yd, 2 s later it is deleted, and 12 s after that the room turns: Marduk hostile and aggressive, every
                // student casts the transform on itself, leaves its group, turns hostile (faction 16) and aggressive, Vectus yells 6883
                // and turns hostile. (Used here: tagger 0/1/2 = looking / found / deleted, healAt the timer, transformed = done.)
                if (st.transformed) break;
                if (st.healAt && nowMs < st.healAt) break;
                if (st.tagger == 0) {
                    if (nearestGo(GO_DAWNS_GAMBIT, e.x, e.y, 100.0f)) { st.tagger = 1; st.healAt = nowMs + 2000; }
                } else if (st.tagger == 1) {
                    if (Entity* g = nearestGo(GO_DAWNS_GAMBIT, e.x, e.y, 100.0f)) g->despawnMs = nowMs + 1;   // pGambit->Delete()
                    st.tagger = 2; st.healAt = nowMs + 12000;
                } else {
                    auto turn = [&](Entity& o) {
                        if (o.faction != FACTION_MONSTER) {
                            o.faction = FACTION_MONSTER;
                            emit(SimEvent::UnitField, o.guid, 0, UF_FACTION, (int32_t)FACTION_MONSTER, 0, 0);
                        }
                        o.reactState = 2;
                    };
                    if (Entity* m = nearestOfEntry(NPC_MARDUK, e.x, e.y, 100.0f)) turn(*m);
                    for (Entity& o : pool_) {
                        if (!o.used || o.objType != 3 || !o.alive() || o.entry != NPC_STUDENT || std::hypot(o.x - e.x, o.y - e.y) > 100.0f) continue;
                        castSpell(o, SPELL_STUDENT_TRANSFORM, o.guid, nullptr, nowMs, true, 0);
                        ghost_[o.guid].transformed = true;
                        leaveCreatureGroup(o);
                        turn(o);
                    }
                    aiSay(e, VECTUS_SPEECH_GAMBIT, -1, nullptr);
                    turn(e);
                    st.transformed = true; st.healAt = 0;
                }
                break;
            }
            case NPC_RESTLESS_SOUL:
                if (st.tagged) {
                    if (st.dieLeft > diff) st.dieLeft -= diff;
                    else {   // UpdateAI: its tagger gets the credit, it dies by its own hand
                        questCredit(e.entry, e.guid);
                        applyDamage(e, e, e.hp, 0, 0, nowMs);
                    }
                }
                break;
            case NPC_SPECTRAL_CITIZEN: case NPC_GHOSTLY_CITIZEN:
                if (st.tagged) {
                    if (st.dieLeft > diff) st.dieLeft -= diff;
                    else { applyDamage(e, e, e.hp, 0, 0, nowMs); break; }
                }
                if (fighting) {   // Haunting Phantoms every 20 s on its victim
                    if (st.hauntLeft > diff) st.hauntLeft -= diff;
                    else {
                        if (Entity* v = entity(e.victim)) castSpell(e, SPELL_HAUNTING_PHANTOM, v->guid, nullptr, nowMs, false, 0);
                        st.hauntLeft = 20000;
                    }
                }
                break;
            default: break;
        }
    }
    // the dead and the gone leave no state behind
    for (auto it = ghost_.begin(); it != ghost_.end();) {
        Entity* e = entity(it->first);
        if (!e || !e->used) it = ghost_.erase(it); else ++it;
    }
}

void World::ghostSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs) {
    if (target.objType != 3 || !target.alive()) return;
    const uint32_t en = target.entry;
    if (spell == SPELL_PROJECTION_LEECH && en == NPC_SPECTRAL_PROJECTION) {
        // npc_spectral_projectionAI::SpellHit: the life leech is hacked - the caster heals 1000 - and the projection is removed
        // from the world for good (or it would respawn)
        if (caster.alive()) {
            caster.hp = (int32_t)std::min<uint32_t>(caster.maxHp, (uint32_t)caster.hp + 1000u);
            emit(SimEvent::UnitField, caster.guid, 0, UF_HEALTH_, caster.hp, 0, 0);
        }
        emit(SimEvent::Vanish, target.guid, 0, 0, 0);
        target.victim = target.target = 0; target.threatCount = 0;
        target.dead = true; target.hp = 0;
        target.respawnAtMs = nowMs + 0x40000000u;
        return;
    }
    if (spell == SPELL_STUDENT_TRANSFORM && en == NPC_STUDENT) {
        GhostState& st = ghost_[target.guid];
        st.transformed = true;
        // npc_scholomance_studentAI::SpellHit: the one student (spawn guid 48949) is despawned
        // and respawned on the transform - gone, then back fresh at its spawn with the
        // transform re-added (JustRespawned's AddAura, which is no SpellHit: studentRespawned
        // stands for that, and for EnterEvadeMode's re-add, so neither despawns it again).
        // The event code that follows the cast (leave the group, turn hostile) still lands
        // on it, as upstream, where the faction set after the cast survives the respawn.
        if (ekIsSpawn(target, 48949) && !st.studentRespawned) {
            st.studentRespawned = true;
            const uint32_t faction = target.faction;
            const uint8_t react = target.reactState;
            emit(SimEvent::Vanish, target.guid, 0, 0, 0);   // ForcedDespawn
            respawn(target, nowMs);                          // Respawn: fresh, at its spawn
            brains_.erase(target.guid); chase_.erase(target.guid);
            target.faction = faction; target.reactState = react;
            emit(SimEvent::UnitField, target.guid, 0, UF_FACTION, (int32_t)target.faction, 0, 0);
            castSpell(target, SPELL_STUDENT_TRANSFORM, target.guid, nullptr, nowMs, true, 0);   // JustRespawned
            emit(SimEvent::Appear, target.guid, 0, 0, 0);
        }
        return;
    }
    if (spell != SPELL_EGAN_BLASTER) return;
    if (en == NPC_RESTLESS_SOUL) {   // tagged by a player on the quest
        GhostState& st = ghost_[target.guid];
        if (!st.tagged && caster.self && questInLog(QUEST_RESTLESS_SOUL) && !questComplete(QUEST_RESTLESS_SOUL)) { st.tagged = true; st.tagger = caster.guid; }
    } else if (en == NPC_SPECTRAL_CITIZEN || en == NPC_GHOSTLY_CITIZEN) {
        GhostState& st = ghost_[target.guid];
        st.tagged = true;
    }
}

void World::ghostEmote(Entity& c, Entity& who, uint32_t textEmote, uint32_t nowMs) {
    if (c.entry != NPC_SPECTRAL_CITIZEN && c.entry != NPC_GHOSTLY_CITIZEN) return;
    GhostState& st = ghost_[c.guid];
    auto oneshot = [&](uint32_t anim) { emit(SimEvent::Emote, c.guid, 0, anim, 0, 0, 0); };
    switch (textEmote) {
        case TEXTEMOTE_DANCE:
            if (c.victim && !st.evaded) { aiEnterEvade(c, brain(c, nowMs), nowMs); st.evaded = true; }   // EnterEvadeMode, once
            else { c.emoteState = 10; emit(SimEvent::UnitField, c.guid, 0, UF_EMOTE_STATE, 10, 0, 0); }   // EMOTE_STATE_DANCE
            break;
        case TEXTEMOTE_RUDE:
            if (inMeleeRange(c, who)) castSpell(c, SPELL_SLAP, who.guid, nullptr, nowMs, false, 0);
            else oneshot(14);   // EMOTE_ONESHOT_RUDE
            break;
        case TEXTEMOTE_WAVE: oneshot(3); break;    // EMOTE_ONESHOT_WAVE
        case TEXTEMOTE_BOW: oneshot(2); break;     // EMOTE_ONESHOT_BOW
        case TEXTEMOTE_KISS: oneshot(23); break;   // EMOTE_ONESHOT_FLEX
        default: break;
    }
}

void World::ghostDied(Entity& e, uint32_t nowMs) {
    const uint32_t en = e.entry;
    if (en == NPC_UNSTABLE_CORPSE) {   // JustDied: the Explosion
        // (the engine's hostility test refuses a dead caster, the core's does not: it stands for the cast)
        const bool wasDead = e.dead; const int32_t hp0 = e.hp;
        // (Explosion's second effect is damage to the caster itself: held at 1 health, it must not die a second time)
        Brain& xb = brain(e, nowMs); const uint32_t inv0 = xb.invincibleHp;
        e.dead = false; e.hp = 1; xb.invincibleHp = 1;
        castSpell(e, SPELL_EXPLOSION, e.guid, nullptr, nowMs, true, 0);
        e.dead = wasDead; e.hp = hp0; brain(e, nowMs).invincibleHp = inv0;
    } else if (en == NPC_RESTLESS_SOUL) {
        auto it = ghost_.find(e.guid);
        if (it != ghost_.end() && it->second.tagged) {   // JustDied: a Freed Soul, five minutes, who follows the tagger
            const uint64_t tagger = it->second.tagger;
            if (Entity* f = summonCreature(NPC_FREED_SOUL, e.x, e.y, e.z, e.o, 300000, nowMs)) {
                castSpell(*f, SPELL_SOUL_FREED, f->guid, nullptr, nowMs, false, 0);   // JustSummoned
                if (Entity* t = entity(tagger)) {
                    f->scriptFollowTarget = t->guid; f->scriptFollowDist = 1.0f; f->scriptFollowAngle = 1.57079633f; f->scriptFollowAny = true;
                }
            }
        }
    } else if (en == NPC_SPECTRAL_CITIZEN || en == NPC_GHOSTLY_CITIZEN) {
        auto it = ghost_.find(e.guid);
        if (it != ghost_.end() && it->second.tagged) {   // 100 %, 50 %, 33 %, 25 % for each of four Restless Souls, within 20 yards
            for (uint32_t i = 1; i <= 4; ++i) {
                const float a = (float)rng_.below(6283) / 1000.0f, d = std::sqrt((float)rng_.below(1000) / 1000.0f) * 20.0f;
                if (rng_.below(i) == 0)
                    summonCreature(NPC_RESTLESS_SOUL, e.x + std::cos(a) * d, e.y + std::sin(a) * d, e.z, 0, 600000, nowMs);
            }
        }
    } else if (en == NPC_STUDENT) {
        auto it = ghost_.find(e.guid);
        const bool transformed = it != ghost_.end() && it->second.transformed;
        if (transformed) {   // JustDied: the last one down frees Vectus and Marduk from each other, and it is gone
            bool other = false;
            for (const Entity& o : pool_)
                if (o.used && o.objType == 3 && o.alive() && o.entry == NPC_STUDENT && o.guid != e.guid && std::hypot(o.x - e.x, o.y - e.y) <= 100.0f) other = true;
            Entity* v = nearestOfEntry(NPC_VECTUS, e.x, e.y, 400.0f);
            Entity* m = nearestOfEntry(NPC_MARDUK, e.x, e.y, 400.0f);
            if (!other && v && m) {
                const uint64_t gv = groupLeaderOf(*v);
                if (gv && gv == groupLeaderOf(*m)) { leaveCreatureGroup(*v); ghost_.erase(e.guid); }
            }
            e.despawnMs = nowMs + 1;   // ForcedDespawn
        }
        if (it != ghost_.end()) { GhostState keep; keep.transformed = transformed; it->second = keep; }
        return;
    }
    ghost_.erase(e.guid);
}

void World::ghostObjectUse(Entity& go, uint32_t nowMs) {
    if (!player_) return;
    if (go.entry == kSupplyCrates[0] || go.entry == kSupplyCrates[1] || go.entry == kSupplyCrates[2]) {
        // go_supply_crateAI::OnUse: one to four of the same plagued creature, a rat, an insect or a maggot, at the opener's feet
        const uint32_t n = 1 + rng_.below(4);
        static const uint32_t kKinds[3] = {10441, 10461, 10536};
        const uint32_t kind = kKinds[rng_.below(3)];
        for (uint32_t i = 0; i < n; ++i)
            summonCreature(kind, player_->x + (float)rng_.below(3), player_->y + (float)rng_.below(3), player_->z, 1.0f, 3600000, nowMs);
        return;
    }
    if (go.entry == 176216 || go.entry == 176217) {   // GO_scarlet_cannon: the cannonball is fired (Cannon Fire at its spell_target_position)
        static const float kCannonDest[3] = {3538.09f, -2963.12f, 125.001f};
        castSpell(*player_, SPELL_CANNON_FIRE, 0, kCannonDest, nowMs, true, 0);
    }
}

}  // namespace offline
}  // namespace w3n
