// offline_kalimdor_dungeons.cpp - the Kalimdor dungeons' events, ported by hand from vMaNGOS's ScriptDev
// (src/scripts/kalimdor/...), and the instance scripts' data their database scripts read and write:
//   SET_INST_DATA (creature_ai_scripts / the other script tables, command 37) and CONDITION_INSTANCE_DATA (34) keep a
//     value per type for the instance, until it resets.
//   Blackfathom Deeps (instance_blackfathom_deeps, go_fire_of_akumai): Twilight Lord Kelris dead, each Fire of Aku'mai
//     lit brings a wave 3 s later (snapjaws, servants, barbed crustaceans, softshells, from both sides - a random one
//     of the waves not yet summoned, TakeRandomWave); all four lit and the waves dead - the Portal of Aku'mai opens.
//   Wailing Caverns (instance_wailing_caverns, npc_disciple_of_naralex): the four Fanglords dead, the Disciple calls
//     out and offers to begin; he walks to Naralex - the Mark of the Wild, raptors at the first turn, the vipers while
//     he cleanses the circle, and at Naralex the moccasins, the ectoplasms 40 s later and Mutanus the Devourer; Mutanus
//     dead, the nightmare's creatures go, Naralex wakes, the two speak and leave. The Evolving Ectoplasm (school
//     immunity for 10 s after a spell of a school).
//   Razorfen Kraul (instance_razorfen_kraul, npc_snufflenose_gopher): the Ward Keepers dead - Agathelos's ward opens;
//     the Snufflenose Command at the gopher uncovers the nearest Blueleaf Tuber (hidden until then).
//   Razorfen Downs (npc_belnistrasz, go_gong / instance_razorfen_downs): Extinguishing the Idol - at the idol
//     Belnistrasz holds the ritual for 4 min while the quilboar come in waves (Plaguemaw the Rotting the last), then
//     the fires go out, his brazier stands there and the quest is done; the gong - seven Tomb Fiends and one more,
//     then (rung again) three Tomb Reavers and one, then Tuten'kash.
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
constexpr uint32_t kMapWC = 43, kMapRFK = 47, kMapBFD = 48, kMapRFD = 129;
constexpr uint32_t NPC_SPEWED_LARVA = 13533;   // remainders 46 (instance_maraudon)
constexpr uint32_t NOT_STARTED = 0, IN_PROGRESS = 1, DONE = 3, SPECIAL = 4;
// Blackfathom Deeps
constexpr uint32_t TYPE_KELRIS = 10, TYPE_SHRINE = 11, NPC_KELRIS = 4832, GO_PORTAL_DOOR = 21117;
constexpr uint32_t NPC_AKUMAI_SNAPJAW = 4825, NPC_AKUMAI_SERVANT = 4978, NPC_BARBED_CRUSTACEAN = 4823, NPC_MURKSHALLOW_SOFTSHELL = 4977;
constexpr uint32_t SPELL_SUMMONED_DEMON = 7741;
constexpr float kBfdSpawn[6][4] = {{-768.949f, -174.413f, -25.87f, 3.09f}, {-768.888f, -164.238f, -25.87f, 3.09f}, {-768.951f, -153.911f, -25.88f, 3.09f},
                                   {-867.782f, -174.352f, -25.87f, 6.27f}, {-867.875f, -164.089f, -25.87f, 6.27f}, {-867.859f, -153.927f, -25.88f, 6.27f}};
struct BfdWave { int wave; uint32_t entry; int count[3], pos[3]; };
constexpr BfdWave kBfdWaves[] = {
    {0, NPC_AKUMAI_SNAPJAW, {1, 1, 1}, {0, 1, 5}}, {0, NPC_AKUMAI_SNAPJAW, {1, 0, 0}, {4, 0, 0}},
    {1, NPC_AKUMAI_SERVANT, {1, 1, 0}, {1, 4, 0}},
    {2, NPC_BARBED_CRUSTACEAN, {1, 1, 0}, {0, 2, 0}}, {2, NPC_BARBED_CRUSTACEAN, {1, 1, 0}, {3, 4, 0}},   // (SCRIPT_WAVE_CRUSTACEANS; the instance tracks temporary 4823s)
    {3, NPC_MURKSHALLOW_SOFTSHELL, {2, 1, 1}, {0, 1, 2}}, {3, NPC_MURKSHALLOW_SOFTSHELL, {1, 1, 2}, {3, 4, 5}}};
// Wailing Caverns
constexpr uint32_t TYPE_ANACONDRA = 0, TYPE_COBRAHN = 1, TYPE_PYTHAS = 2, TYPE_SERPENTIS = 3, TYPE_DISCIPLE = 4, TYPE_MUTANUS = 5;
constexpr uint32_t NPC_DISCIPLE = 3678, NPC_NARALEX = 3679, NPC_SERPENTIS = 3673, NPC_KRESH = 3653;
constexpr uint32_t MOB_DEVIATE_RAPTOR = 3636, MOB_DEVIATE_VIPER = 5755, MOB_DEVIATE_MOCCASIN = 5762, MOB_NIGHTMARE_ECTOPLASM = 5763,
                   MOB_MUTANUS = 3654, NPC_EVOLVING_ECTOPLASM = 3640;
constexpr uint32_t SPELL_MARK = 5232, SPELL_SLEEP = 1090, SPELL_POTION = 8141, SPELL_CLEANSING = 6270, SPELL_AWAKENING = 6271, SPELL_SHAPESHIFT = 8153;
constexpr int32_t SAY_CAST_MARK = 1255, SAY_1ST_WP = 1256, SAY_AFTER_1ST_TRASH = 1257, SAY_BEFORE_CIRCLE = 1258, SAY_AFTER_CIRCLE = 1259,
                  SAY_BEFORE_CHAMBER = 1263, SAY_BEFORE_RITUAL = 1264, EMOTE_DISCIPLE_1 = 1265, EMOTE_NARALEX_1 = 1268, SAY_ATTACKED = 1273,
                  EMOTE_NARALEX_2 = 1269, SAY_MUTANUS_SPAWNED = 1276, SAY_NARALEX_AWAKEN = 1271, SAY_DISCIPLE_FINAL = 1267,
                  SAY_NARALEX_FINAL1 = 1272, SAY_NARALEX_FINAL2 = 2103, YELL_AFTER_GOSSIP = 2101, SERPENTIS_YELL = 2102;
constexpr uint32_t GOSSIP_DISCIPLE_SPECIAL = 202;
constexpr float kWcPos[10][3] = {{-52.9f, 269.8f, -92.8f}, {-58.5f, 279.8f, -92.8f}, {-49.6f, 278.2f, -92.8f}, {142.7f, 254.0f, -102.2f},
                                 {140.5f, 219.8f, -102.4f}, {92.2f, 261.9f, -101.5f}, {100.3f, 268.6f, -102.2f}, {123.8f, 271.9f, -102.4f},
                                 {151.9f, 234.3f, -102.5f}, {127.6f, 200.8f, -101.8f}};
constexpr uint32_t kEctoTransform[4] = {7943, 7944, 7945, 7946}, kEctoImmune[4] = {7942, 7940, 7941, 7743};   // fire, frost, nature, shadow
// Razorfen Kraul
constexpr uint32_t TYPE_AGATHELOS = 1, NPC_WARD_KEEPER = 4625, NPC_AGATHELOS = 4422, GO_AGATHELOS_WARD = 21099, NPC_GOPHER = 4781, GO_BLUELEAF_TUBER = 20920,
                   SPELL_SNUFFLENOSE_COMMAND = 8283;
constexpr int32_t SAY_GOPHER_COMMAND = 1591, SAY_GOPHER_FOUND = 1592;
// Razorfen Downs
constexpr uint32_t DATA_GONG_WAVES = 1, GO_GONG = 148917, NPC_TOMB_FIEND = 7349, NPC_TOMB_REAVER = 7351, NPC_TUTEN_KASH = 7355;
constexpr uint32_t NPC_BELNISTRASZ = 8516, QUEST_EXTINGUISHING_THE_IDOL = 3525, NPC_BATTLE_BOAR = 7333, NPC_QUILGUARD = 7329,
                   NPC_GEOMANCER = 7335, NPC_PLAGUEMAW = 7356, GO_BRAZIER = 152097, GO_OVEN_FIRE = 151951, GO_MOUTH_FIRE = 151973,
                   GO_CUP_FIRE = 151952, SPELL_IDOL_SHUTDOWN = 12774;
constexpr int32_t SAY_BEL_START_RIT = 4501, SAY_BEL_AGGRO_1 = 9008, SAY_BEL_AGGRO_2 = 9007, SAY_BEL_3_MIN = 4504, SAY_BEL_2_MIN = 4505,
                  SAY_BEL_1_MIN = 4506, SAY_BEL_FINISH = 4507;
constexpr float kBelSpawner[3][4] = {{2582.79f, 954.392f, 52.4821f, 3.78736f}, {2569.42f, 956.380f, 52.2732f, 5.42797f}, {2570.62f, 942.393f, 53.7433f, 0.71558f}};
constexpr uint32_t kHold = 0xFFFFFFF0u;
constexpr uint32_t kWeakness[5] = {25177, 25178, 25180, 25183, 25181};   // Ossirian's crystals: fire, frost, nature, shadow, arcane   // an escort held at its point (the script resumes it)
}  // namespace

bool World::kdMap(uint32_t map) { return map == kMapWC || map == kMapRFK || map == kMapBFD || map == kMapRFD || map == 209 || map == 349 || map == 429 || map == 509; }

uint32_t World::instData(uint32_t type) const {
    auto m = instData_.find(inst_.map ? inst_.map : currentMap());
    if (m == instData_.end()) return 0;
    auto t = m->second.find(type);
    return t == m->second.end() ? 0 : t->second;
}

void World::setInstData(uint32_t type, uint32_t value, uint32_t nowMs) {
    instData_[inst_.map ? inst_.map : currentMap()][type] = value;
    kdInstanceData(type, value, nowMs);
}

uint64_t World::instData64(uint32_t type) const {
    auto m = instData64_.find(inst_.map ? inst_.map : currentMap());
    if (m == instData64_.end()) return 0;
    auto t = m->second.find(type);
    return t == m->second.end() ? 0 : t->second;
}

void World::setInstData64(uint32_t type, uint64_t value) {
    instData64_[inst_.map ? inst_.map : currentMap()][type] = value;
}

void World::kdOpenDoor(uint32_t goEntry) {
    goEntryState_[currentMap()][goEntry] = 0;   // (open, and left open for this instance)
    for (Entity& o : goPool_) if (o.used && o.entry == goEntry && o.goState != 0) setObjectState(o, 0);
}

void World::kdEnter(uint32_t nowMs) {
    kd_ = KDungeon();
    // remainders 49 (instance_blackfathom_deeps): the shrine's state is the instance's, not
    // the visit's - the fires stay lit (locked once the shrine is done), the portal stays
    // open, and a wave still standing still counts. Before, leaving and coming back reset
    // the fires, so the waves could be summoned again for another kill.
    if (inst_.map == kMapBFD) {
        const uint32_t shrine = instData(TYPE_SHRINE);
        kd_.firesLit = (int)std::min<uint32_t>(4, instData(15));   // DATA_FIRES_LIT
        for (uint32_t i = 0; i < 4; ++i)
            if (instData(100 + i) || shrine == DONE) kd_.litFires.push_back(21118 + i);
        if (shrine == DONE) {
            kd_.firesLit = 4;
            for (int w = 0; w < 4; ++w) kd_.waveAt[w] = 1;
            kdOpenDoor(GO_PORTAL_DOOR);   // OnObjectCreate: the portal stands active
            for (uint32_t i = 0; i < 4; ++i) ekObjectState(21118 + i, 0);   // the fires stay lit
        } else if (kd_.firesLit) {
            for (int w = 0; w < kd_.firesLit && w < 4; ++w) kd_.waveAt[w] = 1;   // those waves already came
            for (Entity& e : pool_)   // OnCreatureCreate: only the fires' temporary summons count
                if (e.used && e.objType == 3 && e.alive() && e.summoned &&
                    (e.entry == NPC_BARBED_CRUSTACEAN || e.entry == NPC_AKUMAI_SNAPJAW ||
                     e.entry == NPC_MURKSHALLOW_SOFTSHELL || e.entry == NPC_AKUMAI_SERVANT))
                    kd_.waveMobs.push_back(e.guid);
            kd_.checkMs = nowMs + 1000;
        }
    }
}

// ---- what the instance scripts do when a type's value changes (SetData)
void World::kdInstanceData(uint32_t type, uint32_t value, uint32_t nowMs) {
    if (ekMap(inst_.map)) { ekInstanceData(type, value, nowMs); return; }
    const uint32_t map = inst_.map;
    if (map == 469 && type == 0 && value == 1 && inst_.razStage == 0) inst_.razPullMs = nowMs;   // (Grethok's pull: TYPE_RAZORGORE IN_PROGRESS)
    if (map == kMapBFD) {
        // SetData(TYPE_SHRINE, DONE) opens the portal on its own (remainders 49: it also
        // waited for TYPE_KELRIS, which the script does not)
        if (type == TYPE_SHRINE && value == DONE) kdOpenDoor(GO_PORTAL_DOOR);
        if (type == 15 && (int)value > kd_.firesLit) kd_.firesLit = (int)std::min<uint32_t>(4, value);   // DATA_FIRES_LIT, from a wave script
    } else if (map == kMapWC) {
        if (type == 9) {   // DATA_DISCIPLE_REGEN: 0 while the players protect him (circle, ritual), 1 after
            if (Entity* d = kd_.disciple ? entity(kd_.disciple) : nearestOfEntry(NPC_DISCIPLE, player_ ? player_->x : 0, player_ ? player_->y : 0, 1000.0f))
                d->noRegen = value == 0;
        }
        if ((type == TYPE_ANACONDRA || type == TYPE_COBRAHN || type == TYPE_PYTHAS) && value == DONE && !instData(100)) {
            instData_[map][100] = 1;   // (Assaulted: Serpentis's yell, once)
            if (Entity* s = nearestOfEntry(NPC_SERPENTIS, player_ ? player_->x : 0, player_ ? player_->y : 0, 1000.0f)) aiSay(*s, SERPENTIS_YELL, -1, nullptr);
        }
        if (type == TYPE_MUTANUS && value == DONE) {   // the nightmare ends: its creatures go
            for (Entity& e : pool_) {
                if (!e.used || e.objType != 3 || e.self || e.bot || e.petOwner || e.faction == 35 || e.entry == NPC_KRESH || e.entry == MOB_MUTANUS ||
                    e.entry == NPC_DISCIPLE || e.entry == NPC_NARALEX) continue;
                const CreatureTemplate* c = data_ ? data_->creature(e.entry) : nullptr;
                if (c && c->creatureType == 8) continue;   // (critters stay)
                if (e.alive() || !e.lootCount) e.despawnMs = nowMs + 1;
            }
        }
        if (type <= TYPE_SERPENTIS && instData(TYPE_ANACONDRA) == DONE && instData(TYPE_COBRAHN) == DONE && instData(TYPE_PYTHAS) == DONE &&
            instData(TYPE_SERPENTIS) == DONE && instData(TYPE_DISCIPLE) == NOT_STARTED) {
            instData_[map][TYPE_DISCIPLE] = SPECIAL;   // (the tick gives him his menu and his call, wherever he is)
        }
    } else if (map == 429) {   // Dire Maul (instance_dire_maul::SetData)
        if (type == 5 && value == DONE) kdOpenDoor(181496);   // TYPE_SPEAK_ECORCEFER: Old Ironbark opens the way to Alzzin
        if (type == 6 && value == SPECIAL) {   // TYPE_GORDOK_TRIBUTE: a guard down (EventAI and the instance's own death hook)
            --kd_.dmGuards;
            instData_[map][6] = IN_PROGRESS;
        }
        if (type == 6 && value == DONE && !instData(102)) {   // the tribute: the chest appears (once)
            instData_[map][102] = 1;
            instData_[map][15] = (uint32_t)std::max(0, kd_.dmGuards);   // DATA_FINAL_GUARD_ALIVE_COUNT
            if (data_ && goEnabled_.size() == data_->goSpawns.size())
                for (size_t i = 0; i < data_->goSpawns.size(); ++i)
                    if (data_->goSpawns[i].entry == 179564 && (data_->goSpawns[i].map == 0xFFFF ? data_->mapId : data_->goSpawns[i].map) == currentMap()) { goEnabled_[i] = 1; goRespawnAt_[i] = 0; }
            updateGoActivation(nowMs, false);
        }
        if (type == 11 && value == SPECIAL) kdOpenDoor(177220);   // TYPE_ALZZIN: the Crumble Wall at 45 %
        if (type == 11 && value == DONE) {   // (and the corrupt vine at his death)
            kdOpenDoor(179502);
            // remainders 46 (instance_dire_maul TYPE_ALZZIN DONE): the Felvine Shards appear -
            // they start despawned and only his death respawns them; they never appeared before
            ekRespawnObject(179559, 0, 0, -1.0f, nowMs);
        }
        if (type == 1 && value == DONE) {   // TYPE_CRISTAL_EVENT: the force field down, Immol'thar free, his guardians on him
            kdOpenDoor(179503); kdOpenDoor(179506);
            Entity* im = nearestOfEntry(11496, player_ ? player_->x : 0, player_ ? player_->y : 0, 2000.0f);
            if (im) { im->unitFlags &= ~0x02008000u; emit(SimEvent::UnitField, im->guid, 0, 46, im->unitFlags, 0, 0); }
            bool yelled = false;
            for (Entity& g : pool_) {
                if (!g.used || g.objType != 3 || !g.alive() || g.entry != 11466 || !im || std::hypot(g.x - im->x, g.y - im->y) > 100.0f) continue;
                g.faction = 100; emit(SimEvent::UnitField, g.guid, 0, 35, 100, 0, 0);
                if (!yelled) { aiSay(g, 9364, -1, nullptr); yelled = true; }
                sendAt(g, *im);
                addThreat(*im, g.guid, 1);
            }
        }
        // (TYPE_IMMOL_THAR DONE: Prince Tortheldrin turns on you - the tick, wherever he is)
    } else if (map == 349) {   // Maraudon (instance_maraudon::SetData, remainders 46)
        if (type == 0) {   // TYPE_LARVA_SPEWER
            if (value == IN_PROGRESS) {
                // the old larva goes (DisappearAndDie) and the spewer spews a new one: its
                // animation now, the larva back 4 s later (SpewLarva / Update). Before, a dead
                // larva simply waited out its database respawn and the spewer did nothing.
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.entry == NPC_SPEWED_LARVA && e.alive()) {
                        e.keepFar = true;
                        if (!despawnUntilRespawn(e, nowMs)) e.despawnMs = nowMs + 1;
                    }
                bool spewerReady = true;   // (the instance script runs wherever you stand)
                for (Entity& o : goPool_)
                    if (o.used && o.entry == 178559) {
                        spewerReady = o.goState == 1;   // GO_STATE_READY: a working spewer
                        if (spewerReady) emit(SimEvent::GameObjectCustomAnim, o.guid, 0, 0, 0, 0, 0);
                    }
                if (spewerReady) kd_.larvaAt = nowMs + 4000;
            } else if (value == DONE) {
                // the spewer destroyed: it stands in its alternative (destroyed) state and no
                // larva is spewed again (OnCreatureCreate/Respawn kill it while DONE)
                ekObjectState(178559, 2);
                kd_.larvaAt = 0;
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.entry == NPC_SPEWED_LARVA && e.alive() && !despawnUntilRespawn(e, nowMs))
                        e.despawnMs = nowMs + 1;
            }
        }
        // TYPE_CELEBRAS (1) DONE shows the Redeemed - the tick already does that
    } else if (map == kMapRFK) {
        if (type == TYPE_AGATHELOS && allSpawnsDead(NPC_WARD_KEEPER)) {   // (the last Ward Keeper)
            kdOpenDoor(GO_AGATHELOS_WARD);
            // instance_razorfen_kraul::SetData: Agathelos runs his waypoint path out of the ward (SetWalk(false),
            // WAYPOINT_MOTION_TYPE, MoveWaypoint) - he does not stand in the ward waiting to be pulled
            if (data_) if (Entity* a = nearestOfEntry(NPC_AGATHELOS, player_ ? player_->x : 0, player_ ? player_->y : 0, 2000.0f)) {
                Brain& b = brain(*a, nowMs);
                if (!b.path) {
                    const uint32_t idx = (uint32_t)(a->guid & 0xFFFFFF);
                    const SpawnExtra* sx = (!a->summoned && idx >= 1 && idx <= data_->spawnExtra.size()) ? &data_->spawnExtra[idx - 1] : nullptr;
                    auto pick = [&](const std::unordered_map<uint32_t, std::vector<WaypointNode>>& m, uint32_t key) {
                        auto it = m.find(key);
                        return it == m.end() || it->second.empty() ? nullptr : &it->second;
                    };
                    b.path = sx ? pick(data_->waypointsByGuid, sx->guid) : nullptr;
                    if (!b.path) b.path = pick(data_->waypointsByEntry, NPC_AGATHELOS);
                    if (b.path) { b.wp = 0; b.pathRun = true; b.wpWaitUntil = nowMs; }
                }
            }
        }
    } else if (map == kMapRFD && type == DATA_GONG_WAVES) {
        if (value != 1 && value != 10 && value != 15) return;
        const uint32_t entry = value == 1 ? NPC_TOMB_FIEND : value == 10 ? NPC_TOMB_REAVER : NPC_TUTEN_KASH;
        const int extra = value == 1 ? 7 : value == 10 ? 3 : 0;
        Entity* go = nullptr;
        for (Entity& o : goPool_) if (o.used && o.entry == GO_GONG) go = &o;
        Entity* first = summonCreature(entry, 2502.635f, 844.140f, 46.896f, 0.633f, 0, nowMs);
        auto send = [&](Entity* m) {
            if (!m) return;
            Brain& b = brain(*m, nowMs);
            b.idleMoving = true;
            b.idleX = 2533.479f + (float)((int)rng_.below(11) - 5); b.idleY = 870.020f + (float)((int)rng_.below(11) - 5);
            m->moveX = b.idleX; m->moveY = b.idleY;
        };
        for (int i = 0; i < extra && first; ++i) {
            const bool a = i % 2 == 1;
            send(summonCreature(entry, (a ? 2502.635f : 2546.33f) + (float)((int)rng_.below(11) - 5), (a ? 844.140f : 887.455f) + (float)((int)rng_.below(11) - 5),
                                a ? 46.896f : 47.69f, 0.633f, 0, nowMs));
        }
        send(first);
        (void)go;
    }
}

// ---- a game object used (GOHello / GameObjectAI::OnUse)
void World::kdObjectUse(Entity& go, uint32_t nowMs) {
    if (inst_.map == 429 && go.entry >= 179672 && go.entry <= 179674) {   // go_ritual_node: up again (the use toggles it: ready first)
        kd_.dsUp[go.entry - 179672] = true;
        setObjectState(go, 1);
        return;
    }
    if (inst_.map == kMapBFD && go.entry >= 21118 && go.entry <= 21121) {   // go_fire_of_akumai
        if (instData(TYPE_KELRIS) != DONE || instData(TYPE_SHRINE) == DONE) return;
        if (std::find(kd_.litFires.begin(), kd_.litFires.end(), go.entry) != kd_.litFires.end() || kd_.firesLit >= 4) return;
        kd_.litFires.push_back(go.entry);
        setObjectState(go, 0);
        // TakeRandomWave: any fire runs any wave - a random one of those not yet summoned (waveAt 0; 1 once it has come)
        int left[4], nLeft = 0;
        for (int w = 0; w < 4; ++w) if (!kd_.waveAt[w]) left[nLeft++] = w;
        if (nLeft) kd_.waveAt[left[rng_.below((uint32_t)nLeft)]] = nowMs + 3000;
        ++kd_.firesLit;
        kd_.checkMs = nowMs + 5000;
        instData_[inst_.map][TYPE_SHRINE] = IN_PROGRESS;
        // remainders 49: the wave scripts increment DATA_FIRES_LIT (15) after summoning;
        // mirror it (and which fire) in the instance data so a re-entry restores the shrine
        instData_[inst_.map][15] = (uint32_t)kd_.firesLit;
        instData_[inst_.map][100 + (go.entry - 21118)] = 1;
        return;
    }
    if (inst_.map == 209 && go.entry >= 141070 && go.entry <= 141074 && instData(1) == 0) {   // go_troll_cage: Bly's crew freed
        setInstData(1, 1, nowMs);   // PYRAMID_CAGES_OPEN
        static const float kTo[5][4] = {{7604, 1887.17f, 1263.72f, 41.484f}, {7605, 1890.76f, 1265.82f, 41.43f}, {7606, 1883.3f, 1272.53f, 41.87f},
                                        {7607, 1883.87f, 1263.49f, 41.55f}, {7608, 1886.48f, 1272.76f, 41.76f}};
        for (const auto& t : kTo)
            if (Entity* c = nearestOfEntry((uint32_t)t[0], go.x, go.y, 60.0f)) {
                c->faction = player_ ? player_->faction : c->faction;   // (FACTION_FREED: on the party's side)
                emit(SimEvent::UnitField, c->guid, 0, 35, c->faction, 0, 0);
                c->homeX = t[1]; c->homeY = t[2]; c->homeZ = t[3];
                Brain& b = brain(*c, nowMs); b.idleMoving = true; b.idleX = t[1]; b.idleY = t[2];
            }
        kd_.zfWeegliMs = nowMs + 25000;
        return;
    }
    if (inst_.map == 209 && go.entry == 128403 && std::find(kd_.zfGraves.begin(), kd_.zfGraves.end(), go.guid) == kd_.zfGraves.end()) {
        kd_.zfGraves.push_back(go.guid);   // go_shallow_grave, its first opening: a zombie (65 %) or a dead hero (10 %)
        const uint32_t r = rng_.below(101);
        const uint32_t e = r < 65 ? 7286u : r < 75 ? 7276u : 0u;
        if (e) if (Entity* m = summonCreature(e, go.x, go.y, go.z, 0, 30000, nowMs)) if (player_) sendAt(*m, *player_);
        return;
    }
    if (inst_.map == 349 && go.entry == 178965 && questInLog(7046) && !questComplete(7046)) {   // go_book_celebras: read
        kd_.celRead = true;
        if (kd_.celAt > nowMs + 1000) kd_.celAt = nowMs + 1000;
        objectGone(go, nowMs);
        return;
    }
    if (inst_.map == 509 && go.entry == 180619) {   // ossirian_crystal: a weakness on Ossirian (if he fights), two new crystals
        auto it = std::find(kd_.crystals.begin(), kd_.crystals.end(), go.guid);
        int used = 0;
        if (it != kd_.crystals.end()) { const size_t k = (size_t)(it - kd_.crystals.begin()); used = k < kd_.crystalIdx.size() ? kd_.crystalIdx[k] : 0;
                                         kd_.crystals.erase(it); if (k < kd_.crystalIdx.size()) kd_.crystalIdx.erase(kd_.crystalIdx.begin() + (long)k); }
        const float gx = go.x, gy = go.y;   // (objectGone clears the object)
        objectGone(go, nowMs);
        aq20SpawnCrystals(used, nowMs);
        Entity* o = nearestOfEntry(15339, gx, gy, 300.0f);
        if (o && o->victim) {
            castSpell(*o, kWeakness[rng_.below(5)], o->guid, nullptr, nowMs, true, 0);
            removeAurasOf(*o, 25176, nowMs);   // (SpellHit: the Strength goes, back in 45 s)
            kd_.ossStrong = false; kd_.ossStrengthAt = nowMs + 45000;
        }
        return;
    }
    if (inst_.map == kMapRFD && go.entry == GO_GONG) {   // go_gong: usable at the start, after the fiends, after the reavers
        const uint32_t w = instData(DATA_GONG_WAVES);
        if (w == 0 || w == 9 || w == 14) setInstData(DATA_GONG_WAVES, w + 1, nowMs);
    }
}

void World::kdDied(Entity& e, uint32_t nowMs) {
    // remainders 48 (instance_wailing_caverns OnCreatureDeath): Kresh, Skum and Verdan report DONE
    // (the four lords report by EventAI); a beaten boss then stays dead for the instance
    // (bossLockoutDone) instead of respawning over his encounter type
    if (inst_.map == kMapWC) {
        if (e.entry == NPC_KRESH) setInstData(6, DONE, nowMs);        // TYPE_KRESH
        if (e.entry == 3674) setInstData(7, DONE, nowMs);             // TYPE_SKUM
        if (e.entry == 5775) setInstData(8, DONE, nowMs);             // TYPE_VERDAN
    }
    // remainders 48 (instance_blackfathom_deeps OnCreatureDeath): Baron Aquanis reports TYPE_AQUANIS
    // DONE, so the Fathom Stone (condition 502 needs NOT_STARTED) cannot summon him again this instance;
    // nothing set it, so he could be farmed by re-using the stone
    if (inst_.map == kMapBFD && e.entry == 12876) setInstData(12, DONE, nowMs);   // TYPE_AQUANIS
    if (inst_.map == 429 && e.entry == 14502)   // boss_xorothian_dreadsteed JustDied: Summon Dreadsteed Spirit
        summonCreature(14504, e.x, e.y, e.z, e.o, 0, nowMs);
    if (inst_.map == 509) {   // Ruins of Ahn'Qiraj
        switch (e.entry) {
            case 15348:   // Kurinnaxx: "the breach" (Ossirian's line, to the map)
                if (Entity* o = nearestOfEntry(15339, e.x, e.y, 3000.0f)) aiSay(*o, 11720, 14, nullptr);
                instData_[inst_.map][0] = DONE;
                break;
            case 15341: {   // General Rajaxx (GiveRepAfterRajaxxDeath): Cenarion Circle rep, 3x50 for the kill
                            // plus 45 per helper still alive (Andorov counts); dead Andorov, his elites go
                instData_[inst_.map][2] = DONE;   // TYPE_RAJAXX
                Entity* andorov = nearestOfEntry(15471, e.x, e.y, 400.0f);
                const bool andorovAlive = andorov && andorov->alive();
                int helpers = andorovAlive ? 1 : 0;
                for (Entity& x : pool_)
                    if (x.used && x.objType == 3 && x.entry == 15473 && x.alive() &&
                        std::hypot(x.x - e.x, x.y - e.y) < 400.0f) {
                        ++helpers;
                        if (!andorovAlive) x.despawnMs = nowMs + 1;
                    }
                if (repRank(609) <= 7) {   // (not exalted: rank 8)
                    for (int i = 0; i < 3; ++i) modifyReputation(609, 50);
                    for (int i = 0; i < helpers; ++i) modifyReputation(609, 45);
                }
                break;
            }
            case 15340: instData_[inst_.map][4] = DONE; castSpell(e, 27631, e.guid, nullptr, nowMs, true, 0);   // TYPE_MOAM for (uint64_t g : kd_.fiends) if (Entity* f = entity(g)) f->despawnMs = nowMs + 1; kd_.fiends.clear(); break;   // Moam: Drop Obsidian
            case 15514: {   // a Buru Egg: Egg Explosion (players 100-500 by distance, Buru 15 % and his fixation dropped), a hatchling
                Entity* buru = nearestOfEntry(15370, e.x, e.y, 25.0f);
                std::vector<Entity*> hit;
                if (player_ && player_->alive()) hit.push_back(player_);
                for (Entity* b : bots_) if (b && b->alive()) hit.push_back(b);
                for (Entity* t : hit) {
                    const float d = std::hypot(t->x - e.x, t->y - e.y);
                    if (d <= 25.0f) applyDamage(e, *t, (int32_t)(100.0f + (25.0f - d) / 25.0f * 400.0f), 5255, 3, nowMs);
                }
                if (buru && buru->alive() && kd_.buruPhase == 0) {
                    applyDamage(e, *buru, std::max(1, buru->hp * 15 / 100), 5255, 3, nowMs);
                    kd_.buruFix = 0; buru->threatCount = 0;   // (modifyThreatPercent -100: he picks someone new)
                }
                if (Entity* hch = summonCreature(15521, e.x, e.y, e.z, 0, 30000, nowMs)) if (Entity* v = raidVictim()) sendAt(*hch, *v);
                break;
            }
            case 15370: {   // TYPE_BURU DONE; Creeping Plague fades off the raid with him (JustDied)
                instData_[inst_.map][3] = DONE;
                if (player_) removeAurasOf(*player_, 20512, nowMs);
                for (Entity* b : bots_) if (b) removeAurasOf(*b, 20512, nowMs);
                for (uint64_t& g : kd_.buruEggs) { if (Entity* x = entity(g)) x->despawnMs = nowMs + 1; g = 0; }
                break;
            }
            case 15369:
                instData_[inst_.map][5] = DONE;
                if (kd_.ayaRelocated) { ayaLand(e); e.z = kd_.ayaZ; kd_.ayaRelocated = false; }   // dead in the air: down on the ground
                break;   // TYPE_AYAMISS (remainders 55: never set)
            case 15355:   // mob_anubisath_guardian JustDied: a Small Obsidian Chunk where he fell
                summonObject(181068, e.x, e.y, e.z, 0, 345600000, nowMs);
                kd_.anu.erase(e.guid);
                break;
            case 15333:   // mob_silicate_feeder JustDied: Cloud of Disease
                castSpell(e, 17742, e.guid, nullptr, nowMs, true, 0);
                break;
            case 15324: kd_.gladDown = true; break;   // a Gladiator down: the others Vengeance
            case 15339:   // Ossirian: his line, the tornadoes and crystals go
                instData_[inst_.map][6] = DONE;   // TYPE_OSSIRIAN (remainders 55: never set)
                aiSay(e, 11451, -1, nullptr);
                for (uint64_t g : kd_.tornadoes) if (Entity* t = entity(g)) t->despawnMs = nowMs + 1;
                for (uint64_t g : kd_.crystals) if (Entity* c = gameObject(g)) objectGone(*c, nowMs);
                kd_.tornadoes.clear(); kd_.crystals.clear(); kd_.crystalIdx.clear();
                kd_.ossOn = false;
                break;
            default: break;
        }
        return;
    }
    if (inst_.map == 429) {   // Dire Maul (instance_dire_maul::OnCreatureDeath, the bosses' JustDied)
        switch (e.entry) {
            case 11489:   // Tendris Warpwood JustDied: the Ancient Equine Spirit at his killer (the paladin mount quest), 60 s
                if (player_) summonCreature(14566, player_->x, player_->y, player_->z, player_->o, 60000, nowMs);
                else summonCreature(14566, e.x, e.y, e.z, e.o, 60000, nowMs);
                break;
            case 11492: setInstData(11, DONE, nowMs); break;   // Alzzin
            case 11496:   // Immol'thar
                if (Entity* t = nearestOfEntry(11486, e.x, e.y, 2000.0f)) aiSay(*t, 9407, 14, nullptr);
                setInstData(2, DONE, nowMs);
                break;
            case 14326: setInstData(10, DONE, nowMs); if (instData(6) != DONE) setInstData(6, SPECIAL, nowMs);
                        else { e.lootCount = 0; e.lootMoney = 0; e.noLoot = true; } break;   // Mol'dar
            case 14321: case 14323: case 14325:
                        if (instData(6) != DONE) setInstData(6, SPECIAL, nowMs);
                        else { e.lootCount = 0; e.lootMoney = 0; e.noLoot = true; } break;   // (remainders 47: no loot after the tribute)
            case 14324: if (instData(6) != DONE) setInstData(6, SPECIAL, nowMs); break;
            case 11501:   // King Gordok: Mizzle comes; Cho'Rush yields
                if (Entity* m = summonCreature(14353, 693.44f, 480.806f, 28.175f, 0.02757f, 3000000, nowMs)) {
                    kd_.dmMizzle = m->guid; kd_.dmMizzleStep = 1;
                    m->npcFlags = 0; emit(SimEvent::UnitField, m->guid, 0, 147, 0, 0, 0);
                    aiSay(*m, 9348, -1, nullptr);
                    Brain& b = brain(*m, nowMs); b.idleMoving = true; b.idleX = 816.30f; b.idleY = 481.80f;
                    m->homeX = 816.30f; m->homeY = 481.80f; m->homeZ = 37.30f;
                }
                if (Entity* c = nearestOfEntry(14324, e.x, e.y, 200.0f)) {
                    c->faction = 35; emit(SimEvent::UnitField, c->guid, 0, 35, 35, 0, 0);
                    c->victim = c->target = 0; c->threatCount = 0;
                    kd_.dmChorushAt = nowMs + 5000;
                }
                break;
            default: break;
        }
        // the crystals: the room's guardians all dead - its crystal goes out; all five - the force field (SetData64)
        if ((e.entry == 11483 || e.entry == 11480) && instData(1) != DONE) {
            if (!kd_.dmSorted) kdSortCrystals();
            int left = 0;
            static const uint32_t kCrystals[5] = {177259, 177257, 177258, 179504, 179505};
            for (int i = 0; i < 5; ++i) {
                auto& room = kd_.dmRoom[i];
                if (room.empty() && instData(110 + (uint32_t)i)) continue;   // (out already)
                room.erase(std::remove(room.begin(), room.end(), e.guid), room.end());
                if (room.empty()) {
                    if (!instData(110 + (uint32_t)i)) {
                        instData_[inst_.map][110 + (uint32_t)i] = 1;
                        for (Entity& o : goPool_) if (o.used && o.entry == kCrystals[i]) setObjectState(o, o.goState ? 0 : 1);
                        goEntryState_[currentMap()][kCrystals[i]] = 0;
                    }
                } else ++left;
            }
            if (!left) setInstData(1, DONE, nowMs);
        }
        return;
    }
    if (e.guid == kd_.disciple) kdDiscipleReset(nowMs);   // JustDied: the event can begin again
}

// ---- SEND_SCRIPT_EVENT: "Let the event begin!" at the Disciple of Naralex (gossip_scripts 202)
void World::kdScriptEvent(Entity* src, Entity* target, uint32_t nowMs) {
    (void)target;
    if (!src || src->entry != NPC_DISCIPLE || inst_.map != kMapWC || instData(TYPE_DISCIPLE) != SPECIAL || !data_ || !player_) return;
    auto it = data_->escorts.find(NPC_DISCIPLE);
    if (it == data_->escorts.end() || it->second.empty() || escortActive(src->guid)) return;
    kd_.disciple = src->guid;
    kd_.point = -1; kd_.phase = 0; kd_.eventAt = 0; kd_.yelled = false;
    kd_.potionAt = nowMs + 5000;
    startEscort(*src, it->second.front(), nowMs);
}

// ---- an escort at one of its points (npc_escortAI::WaypointReached)
bool World::kdEscortPoint(Entity& npc, uint32_t point, uint32_t nowMs) {
    Brain& b = brain(npc, nowMs);
    if (npc.entry == NPC_DISCIPLE && inst_.map == kMapWC) {
        switch (point) {
            case 0: aiSay(npc, SAY_CAST_MARK, -1, nullptr); kd_.eventAt = nowMs + 5000; break;
            case 7: aiSay(npc, SAY_1ST_WP, -1, nullptr); kd_.eventAt = nowMs + 6000; break;
            case 15: kd_.eventAt = nowMs + 2000; break;
            case 26: npc.o = 6.24f; aiSay(npc, SAY_BEFORE_CHAMBER, -1, nullptr); kd_.eventAt = nowMs + 2000; break;
            case 30: {
                if (Entity* n = nearestOfEntry(NPC_NARALEX, npc.x, npc.y, 100.0f)) { kd_.naralex = n->guid; npc.o = std::atan2(n->y - npc.y, n->x - npc.x); }
                instData_[inst_.map][TYPE_DISCIPLE] = IN_PROGRESS;
                kd_.eventAt = nowMs + 1000;
                break;
            }
            default: return false;
        }
        kd_.point = (int)point; kd_.phase = 0;
        b.wpWaitUntil = kHold;
        return true;
    }
    if (npc.entry == 13716 && inst_.map == 349) {   // celebrasSpiritAI::WaypointReached
        kd_.celebras = npc.guid;
        switch (point) {
            case 0: npc.o = 5.342044f; break;
            case 1: aiSay(npc, 8953, -1, nullptr); b.pathRun = false; break;
            case 3: aiSay(npc, 8954, -1, player_); kd_.celAt = nowMs + 4000; break;
            case 4: npc.o = 3.009412f; b.wpWaitUntil = kHold; break;
            case 5:
                aiSay(npc, 8949, -1, nullptr);
                if (Entity* a = summonObject(178964, 652.463013f, 74.085098f, -85.335297f, 3.054616f, 600000, nowMs)) kd_.celAura = a->guid;
                break;
            case 6:
                aiSay(npc, 8955, -1, nullptr);
                for (Entity& o : goPool_) if (o.used && o.entry == 178560 && std::hypot(o.x - npc.x, o.y - npc.y) < 40.0f) setObjectState(o, 0);
                break;
            case 9: if (Entity* a = gameObject(kd_.celAura)) objectGone(*a, nowMs); break;
            case 13: b.wpWaitUntil = kHold; kd_.celAt = nowMs + 3000; break;
            default: break;
        }
        return true;
    }
    if (npc.entry == 4500 && inst_.map == kMapRFK && (point == 14 || point == 44)) {
        // npc_willix_the_importer (remainders 45): two Raging Agamars ambush him on
        // the path and again near the end. The escort extractor dropped the
        // spawn-array summons, so the shipped pack's ESC2 has only his lines;
        // hand-run the points (returning true keeps a rebuilt pack's extracted
        // summons from doubling them). His other lines/complete stay extracted.
        static const float kBoars[2][2][3] = {{{2151.420f, 1733.18f, 52.10f}, {2144.463f, 1726.89f, 51.93f}},
                                              {{1956.433f, 1597.97f, 81.75f}, {1958.971f, 1599.01f, 81.44f}}};
        aiSay(npc, point == 14 ? 1486 : 1490, -1, player_);
        for (const auto& bp : kBoars[point == 14 ? 0 : 1])
            if (Entity* m = summonCreature(4514, bp[0], bp[1], bp[2], 0, 300000, nowMs)) {
                m->victim = m->target = npc.guid;   // JustSummoned: AttackStart(Willix)
                addThreat(*m, npc.guid, 10);
            }
        return true;
    }
    if (npc.entry == NPC_BELNISTRASZ && inst_.map == kMapRFD && point == 24) {
        aiSay(npc, SAY_BEL_START_RIT, -1, nullptr);
        kd_.belnistrasz = npc.guid;
        kd_.ritual = 0; kd_.ritualAt = nowMs + 1000;
        b.wpWaitUntil = kHold;
        return true;
    }
    return false;
}

void World::kdEscortStarted(Entity& npc, uint32_t nowMs) {
    if (npc.entry == 13716 && inst_.map == 349) {   // celebrasSpiritAI: QuestAccepted / JustStartedEscort - his line, 5 s, then off
        aiSay(npc, 8952, -1, nullptr);
        kd_.celebras = npc.guid; kd_.celPhase = 1; kd_.celAt = nowMs + 5000; kd_.celRead = false;
        brain(npc, nowMs).wpWaitUntil = kHold;
    }
}

void World::kdEscortEnded(Entity& npc, bool success, uint32_t nowMs) {
    if (npc.guid == kd_.belnistrasz) { kd_.belnistrasz = 0; kd_.ritual = -1; }
    if (npc.guid == kd_.disciple && !success) kdDiscipleReset(nowMs);
}

// Remainders 50 (D2, instance_wailing_caverns): the Disciple event retries after a
// failure anywhere on the walk. Death or a distance-fail at/after waypoint 30 left
// TYPE_DISCIPLE IN_PROGRESS with nothing resetting it, so the unlock (NOT_STARTED),
// the gossip tick and kdScriptEvent (both SPECIAL) could never fire again and
// Mutanus was unreachable for the instance's life. Upstream's Load resets a saved
// IN_PROGRESS/SPECIAL to NOT_STARTED and CheckUnlockEscort re-unlocks (and re-yells);
// here the four lords are already DONE, so go straight back to SPECIAL and clear the
// yell latch. His summons go, the ritual state clears; respawn/gossip/faction are
// already restored by endEscort/despawnUntilRespawn and the SPECIAL tick.
void World::kdDiscipleReset(uint32_t nowMs) {
    for (uint64_t g : kd_.attackers) if (Entity* a = entity(g)) if (a->alive()) a->despawnMs = nowMs + 1;
    kd_.attackers.clear();
    if (Entity* d = entity(kd_.disciple)) {
        d->noRegen = false;
        removeAurasOf(*d, SPELL_AWAKENING, nowMs);
    }
    kd_.disciple = 0; kd_.point = -1; kd_.phase = 0; kd_.eventAt = 0;
    kd_.sleepAt = 0; kd_.potionAt = 0; kd_.yelled = false;
    if (inst_.map == kMapWC && instData(TYPE_DISCIPLE) != DONE) {
        instData_[inst_.map][TYPE_DISCIPLE] = SPECIAL;
        instData_[inst_.map][101] = 0;   // he calls out again on the retry, as upstream re-yells
    }
}

// ---- spells: the Snufflenose Command at the gopher, the Evolving Ectoplasm's school immunity
void World::kdSpellLanded(Entity& caster, const SpellInfo& s, Entity* target, uint32_t nowMs) {
    if (s.id == SPELL_SNUFFLENOSE_COMMAND && target && target->entry == NPC_GOPHER && inst_.map == kMapRFK && data_) {
        aiSay(*target, SAY_GOPHER_COMMAND, -1, &caster);
        // DoFindNewTuber: the nearest hidden tuber within 60 yd, 15 yd above or below, not one found before
        if (goActive_.size() != data_->goSpawns.size()) return;
        int best = -1; float bd = 60.0f;
        for (size_t i = 0; i < data_->goSpawns.size(); ++i) {
            const GoSpawn& sp = data_->goSpawns[i];
            if (sp.entry != GO_BLUELEAF_TUBER || goEnabled_[i] || std::find(kd_.tubers.begin(), kd_.tubers.end(), (uint32_t)i) != kd_.tubers.end()) continue;
            if ((sp.map == 0xFFFF ? data_->mapId : sp.map) != currentMap() || std::fabs(sp.z - caster.z) > 15.0f) continue;
            const float d = std::hypot(sp.x - target->x, sp.y - target->y);
            if (d < bd) { bd = d; best = (int)i; }
        }
        if (best < 0) return;
        aiSay(*target, SAY_GOPHER_FOUND, -1, nullptr);
        kd_.tubers.push_back((uint32_t)best);
        goEnabled_[(size_t)best] = 1;
        goRespawnAt_[(size_t)best] = 0;
        updateGoActivation(nowMs, false);
        return;
    }
    if (target && target->entry == NPC_EVOLVING_ECTOPLASM && target->alive() && inst_.map == kMapWC) {
        const int k = s.school == 2 ? 0 : s.school == 4 ? 1 : s.school == 3 ? 2 : s.school == 5 ? 3 : -1;
        if (k < 0) return;
        for (const auto& [g, until] : kd_.ecto) if (g == target->guid && nowMs < until) return;   // (already immune)
        castSpell(*target, kEctoTransform[k], target->guid, nullptr, nowMs, true, 0);
        castSpell(*target, kEctoImmune[k], target->guid, nullptr, nowMs, true, 0);
        kd_.ecto.erase(std::remove_if(kd_.ecto.begin(), kd_.ecto.end(), [&](const std::pair<uint64_t, uint32_t>& p) { return p.first == target->guid; }), kd_.ecto.end());
        kd_.ecto.push_back({target->guid, nowMs + 10000});
    }
}

// ---- the events' timers
void World::tickKalimdorDungeons(uint32_t nowMs) {
    if (!player_) return;
    // remainders 46: the Felvine Shards start despawned (instance_dire_maul respawns them at
    // Alzzin's death); the shipped pack still spawns them, so hold them down until then - the
    // exporter marks them despawned for the bundle rebuild, after which this is a no-op.
    if (inst_.map == 429 && !kd_.felvineOff && instData(11) != DONE && data_) {
        kd_.felvineOff = true;
        for (uint32_t i = 0; i < data_->goSpawns.size() && i < goEnabled_.size(); ++i)
            if (data_->goSpawns[i].entry == 179559 && (data_->goSpawns[i].map == 0xFFFF || data_->goSpawns[i].map == 429)) {
                goEnabled_[i] = 0;
                goRespawnAt_[i] = 0xFFFFFFFFu;
            }
        for (Entity& o : goPool_) if (o.used && o.entry == 179559) objectGone(o, nowMs);
        // objectGone re-arms a respawn time; the hold above is what stands
        for (uint32_t i = 0; i < data_->goSpawns.size() && i < goEnabled_.size(); ++i)
            if (data_->goSpawns[i].entry == 179559) { goEnabled_[i] = 0; goRespawnAt_[i] = 0xFFFFFFFFu; }
    }
    // Blackfathom Deeps: the waves, and their end
    if (inst_.map == kMapBFD && kd_.firesLit) {
        for (int w = 0; w < 4; ++w) {
            if (kd_.waveAt[w] <= 1 || nowMs < kd_.waveAt[w]) continue;   // (0 not lit yet, 1 already come)
            kd_.waveAt[w] = 1;
            for (const BfdWave& bw : kBfdWaves) {
                if (bw.wave != w) continue;
                for (int j = 0; j < 3; ++j)
                    for (int k = 0; k < bw.count[j]; ++k) {
                        const float* p = kBfdSpawn[bw.pos[j]];
                        float y = p[1];
                        if (bw.count[j] > 1) y = y - 2.5f + (float)k * 5.0f / (float)bw.count[j];   // (INTERACTION_DISTANCE spread)
                        if (Entity* m = summonCreature(bw.entry, p[0], y, p[2], p[3], 0, nowMs)) {
                            castSpell(*m, SPELL_SUMMONED_DEMON, m->guid, nullptr, nowMs, true, 0);
                            if (Entity* v = raidVictim()) sendAt(*m, *v);   // SetInCombatWithZone
                            kd_.waveMobs.push_back(m->guid);
                        }
                    }
            }
        }
        if (kd_.firesLit >= 4 && instData(TYPE_SHRINE) == IN_PROGRESS && nowMs >= kd_.checkMs) {
            kd_.checkMs = nowMs + 1000;
            bool alive = false;
            for (int w = 0; w < 4; ++w) alive = alive || kd_.waveAt[w] > 1;   // (a wave still to come)
            for (uint64_t g : kd_.waveMobs) if (Entity* m = entity(g)) alive = alive || m->alive();
            if (!alive) setInstData(TYPE_SHRINE, DONE, nowMs);
        }
    }
    // Wailing Caverns: the Disciple of Naralex
    for (size_t i = 0; i < kd_.ecto.size();) {
        if (nowMs < kd_.ecto[i].second) { ++i; continue; }
        if (Entity* e = entity(kd_.ecto[i].first)) for (int k = 0; k < 4; ++k) { removeAurasOf(*e, kEctoTransform[k], nowMs); removeAurasOf(*e, kEctoImmune[k], nowMs); }
        kd_.ecto.erase(kd_.ecto.begin() + (long)i);
    }
    if (inst_.map == kMapWC && instData(TYPE_DISCIPLE) == SPECIAL && !kd_.disciple && nowMs >= kd_.checkMs) {
        kd_.checkMs = nowMs + 1000;
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.entry == NPC_DISCIPLE && e.alive() && gossipMenuOf(e) != GOSSIP_DISCIPLE_SPECIAL) {
                setGossipMenu(e.guid, GOSSIP_DISCIPLE_SPECIAL);
                if (!instData(101)) { instData_[inst_.map][101] = 1; aiSay(e, YELL_AFTER_GOSSIP, -1, nullptr); }
            }
    }
    if (inst_.map == kMapWC && kd_.disciple) tickNaralex(nowMs);
    if (inst_.map == kMapRFD && kd_.belnistrasz && kd_.ritual >= 0) tickBelnistrasz(nowMs);
    if (inst_.map == 209) tickZulFarrak(nowMs);
    if (inst_.map == 349) tickMaraudon(nowMs);
    if (inst_.map == 429) tickDireMaul(nowMs);
    if (inst_.map == 509) tickRuinsAQ(nowMs);
}

void World::ayaLand(Entity& a) {
    a.scriptFly = false; a.vertMove = false;
    if (auto it = brains_.find(a.guid); it != brains_.end()) { it->second.scriptMove = 0; it->second.scriptHasZ = false; }
}

// ---- Ruins of Ahn'Qiraj (boss_kurinnaxx, boss_moam, boss_buru, boss_ayamiss, boss_ossirian, instance_ruins_of_ahnqiraj)
namespace {
constexpr float kBuruEggs[6][3] = {{-9312.73f, 1281.51f, -63.56f}, {-9300.03f, 1304.52f, -63.25f}, {-9263.38f, 1293.48f, -63.84f},
                                   {-9245.11f, 1280.30f, -63.33f}, {-9234.96f, 1244.95f, -63.05f}, {-9267.78f, 1249.26f, -63.58f}};
constexpr float kBuruPop[3][3] = {{-9312.0f, 1281.0f, -62.0f}, {-9268.0f, 1249.0f, -62.0f}, {-9263.0f, 1292.0f, -63.0f}};
constexpr float kLarva[2][3] = {{-9700.200195f, 1567.980835f, 23.901463f}, {-9659.252930f, 1530.876587f, 22.336987f}};
constexpr float kLarvaMove[4][3] = {{-9696.986328f, 1537.282959f, 21.444189f}, {-9703.679688f, 1530.602783f, 21.444435f},
                                    {-9711.226562f, 1523.762695f, 27.463711f}, {-9715.258789f, 1519.577881f, 27.468229f}};
constexpr float kCrystalSpawn[11][3] = {{-9407.164062f, 1959.240845f, 85.558998f}, {-9357.931641f, 1930.596802f, 85.556198f}, {-9383.113281f, 2011.042725f, 85.556389f},
    {-9243.36f, 1979.04f, 85.556f}, {-9281.68f, 1886.66f, 85.5558f}, {-9241.8f, 1806.39f, 85.5557f}, {-9366.78f, 1781.76f, 85.5561f},
    {-9297.668945f, 1747.256348f, 85.5566f}, {-9430.37f, 1786.86f, 85.557f}, {-9187.087891f, 1940.501099f, 85.5564f}, {-9406.73f, 1863.13f, 85.5558f}};
}  // namespace

// SpawnNewCrystals: two crystals near the last used one (not the same, a short history for variety)
void World::aq20SpawnCrystals(int used, uint32_t nowMs) {
    kd_.crystalHist.insert(kd_.crystalHist.begin(), used);
    if (kd_.crystalHist.size() > 3) kd_.crystalHist.resize(3);
    const float* prev = kCrystalSpawn[used];
    float maxD = 100.0f, minD = 50.0f;   // (OSSIRIAN_CRYSTAL_INITIAL_DIST)
    if (!kd_.crystalIdx.empty()) { maxD *= 0.75f; minD *= 0.75f; prev = kCrystalSpawn[kd_.crystalIdx.front()]; kd_.crystalHist.insert(kd_.crystalHist.begin(), kd_.crystalIdx.front()); }
    std::vector<int> cand;
    for (int i = 1; i < 11; ++i) {
        if (std::find(kd_.crystalHist.begin(), kd_.crystalHist.end(), i) != kd_.crystalHist.end()) continue;
        if (std::find(kd_.crystalIdx.begin(), kd_.crystalIdx.end(), i) != kd_.crystalIdx.end()) continue;
        cand.push_back(i);
    }
    for (size_t k = cand.size(); k > 1; --k) std::swap(cand[k - 1], cand[rng_.below((uint32_t)k)]);
    for (int attempt = 0; kd_.crystalIdx.size() < 2 && attempt < 40 && !cand.empty(); ++attempt) {
        if (attempt >= 4) { minD *= 0.9f; maxD *= 1.1f; }
        for (size_t k = 0; k < cand.size() && kd_.crystalIdx.size() < 2;) {
            const float* c = kCrystalSpawn[cand[k]];
            const float d = std::hypot(c[0] - prev[0], c[1] - prev[1]);
            if (d > maxD || d < minD) { ++k; continue; }
            if (Entity* g = summonObject(180619, c[0], c[1], c[2], 0, 3600000, nowMs)) { kd_.crystals.push_back(g->guid); kd_.crystalIdx.push_back(cand[k]); }
            maxD *= 0.5f; minD *= 0.5f; prev = c;
            cand.erase(cand.begin() + (long)k);
        }
    }
}

void World::tickRuinsAQ(uint32_t nowMs) {
    auto boss = [&](uint32_t entry) -> Entity* {
        for (Entity& e : pool_) if (e.used && e.objType == 3 && e.alive() && e.entry == entry && !e.hidden) return &e;
        return nullptr;
    };
    // General Rajaxx's waves (instance_ruins_of_ahnqiraj::OnCreatureEnterCombat, 1.10): pulling a
    // wave captain/major/colonel (or a needler/warrior) brings Lieutenant General Andorov and his
    // Kaldorei Elites in at once - his start script (154710, in the pack) sets TYPE_GENERAL_ANDOROV
    // in progress and walks the squad in. Saving them for Rajaxx himself no longer works.
    if (instData(2) != DONE && (instData(1) == NOT_STARTED || instData(1) == 2)) {   // TYPE_RAJAXX / TYPE_GENERAL_ANDOROV (2 = FAIL)
        static const uint32_t kWave[9] = {15391, 15392, 15389, 15390, 15386, 15388, 15385, 15344, 15387};
        bool wavePulled = false;
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.alive() && e.victim &&
                std::find(std::begin(kWave), std::end(kWave), e.entry) != std::end(kWave)) { wavePulled = true; break; }
        if (wavePulled) {
            Entity* andorov = boss(15471);
            if (!andorov && data_) {   // (the squad stands at the entrance, far from the wave: bring them in)
                for (const Spawn& sp : data_->spawns)
                    if (sp.map == 509 && (sp.entry == 15471 || sp.entry == 15473))
                        if (Entity* s = summonCreature(sp.entry, sp.x, sp.y, sp.z, sp.o, 0, nowMs); s && sp.entry == 15471) andorov = s;
            }
            if (andorov) aiStartGeneric(*andorov, 154710, andorov, nowMs);
        }
    }
    // Kurinnaxx (boss_kurinnaxx, remainders 37): Mortal Wound / Wide Slash /
    // Thrash timers in the extracted list already match upstream; the Sand
    // Trap cast in it (26524) is a script effect with no engine script, so
    // it landed as a no-op next to the hand-run trap below - stripped, the
    // hand trap is the spell. Its target is a random attacker (upstream
    // SelectAttackingTarget), not any raid member. The 30 % Enrage was a
    // synthesised health event with no emote; hand-run it with EMOTE_FRENZY.
    if (Entity* k = boss(15348)) {
        kdStripExtracted(*k, 26524, nowMs);
        if (k->victim) {
            if (!kd_.kurTrapAt) kd_.kurTrapAt = nowMs + 8000;
            if (nowMs >= kd_.kurTrapAt) {
                kd_.kurTrapAt = nowMs + 8000;
                std::vector<Entity*> cand;
                for (int t = 0; t < k->threatCount; ++t)
                    if (Entity* x = entity(k->threat[t].who); x && x->alive()) cand.push_back(x);
                Entity* t = cand.empty() ? entity(k->victim) : cand[rng_.below((uint32_t)cand.size())];
                if (t && t->alive()) {
                    Entity* g = summonObject(180647, t->x, t->y, t->z, 0, 5000, nowMs);
                    // GO 180647 (trap): startDelay 4 s on whole seconds (GameObject::Update compares time(nullptr) >=
                    // cooldown), so it arms 4-5 s after it is put down, and the script deletes it at 5 s: a one-second window
                    kd_.sandTraps.push_back({g ? g->guid : 0, nowMs + 5000 - rng_.below(1000), nowMs + 5000, t->x, t->y, t->z});
                }
            }
            for (auto& tr : kd_.sandTraps) {
                Entity* g = tr.go ? gameObject(tr.go) : nullptr;
                if ((tr.go && (!g || !g->used)) || !tr.armAt || nowMs < tr.armAt) continue;
                const float tx = g ? g->x : tr.x, ty = g ? g->y : tr.y;
                std::vector<Entity*> who;
                if (player_ && player_->alive()) who.push_back(player_);
                for (Entity* b : bots_) if (b && b->alive()) who.push_back(b);
                // trap radius 15 (data2, the full value; the spell's own area does not cap it: its range is not self-only), plus
                // the player's bounding radius (SizeFactor::BoundingRadius), in 3D; the spell (25656, an area at the trap's own
                // place) goes off once - the trap's cooldown outlasts the 5 s it has left
                const float tz = g ? g->z : tr.z;
                for (Entity* w : who)
                    if (std::sqrt((w->x - tx) * (w->x - tx) + (w->y - ty) * (w->y - ty) + (w->z - tz) * (w->z - tz)) <= 15.0f + w->boundingRadius) {
                        const float at[3] = {tx, ty, tz};
                        castSpell(*k, 25656, w->guid, at, nowMs, true, 0); tr.armAt = 0; break;
                    }
            }
            if (!kd_.kurEnraged && k->maxHp && (int64_t)k->hp * 10 <= (int64_t)k->maxHp * 3) {
                if (aiTryCast(*k, k, 26527, 0x20u, 100, nowMs) == 0) {   // CF_AURA_NOT_PRESENT
                    kd_.kurEnraged = true;
                    aiSay(*k, 2384, 14, nullptr);   // EMOTE_FRENZY, zone emote
                } else if (hasAura(*k, 26527)) kd_.kurEnraged = true;   // (the pack's health event landed it first)
            }
        } else if (!k->threatCount && !brain(*k, nowMs).inCombat) { kd_.kurTrapAt = 0; kd_.kurEnraged = false; }   // Reset
    } else { kd_.kurTrapAt = 0; kd_.kurEnraged = false; }
    kd_.sandTraps.erase(std::remove_if(kd_.sandTraps.begin(), kd_.sandTraps.end(), [&](const KDungeon::Trap& t) { return nowMs >= t.until; }), kd_.sandTraps.end());
    // Moam (boss_moam, remainders 37): Arcane Eruption at 25000 mana; every
    // 90 s three Mana Fiends and stone (Energize) until full, 90 s, or the
    // fiends are dead. Trample / Double Attack / Drain Mana were extracted
    // casts: Drain Mana (25754) is a script effect with no engine script,
    // so it never drained anyone and Moam never gained mana outside stone
    // form, and all three kept casting while he was stone (upstream
    // UpdateAI returns). Hand-run all three, timers frozen in stone form.
    if (Entity* m = boss(15340)) {
        for (uint32_t sp : {15550u, 18941u, 25754u, 25684u}) kdStripExtracted(*m, sp, nowMs);   // remainders 55: Summon Mana Fiends too (the hand stone form owns it)
        if (!m->victim && !m->threatCount) {   // (inCombat can linger after a wipe; victim+threat gone is the evade)
            // Reset / JustReachedHome: fiends gone, stone over, mana reset -
            // an evade in stone form used to leave him stone with his fiends
            // up, then send him back at the raid on the stone timer
            if (kd_.moamAggro || kd_.moamStone) {
                for (uint64_t g : kd_.fiends) if (Entity* f = entity(g)) f->despawnMs = nowMs + 1;
                kd_.fiends.clear();
                kd_.moamStone = 0; kd_.moamAggro = false; kd_.moamStoneAt = 0;
                Brain& mb = brain(*m, nowMs); mb.combatMovement = true; mb.meleeAttack = true;
                removeAurasOf(*m, 25685, nowMs);
                m->power = 0;   // SPELL_RESET_MANA
            }
        } else {
            if (!kd_.moamAggro && m->victim) {   // Aggro
                kd_.moamAggro = true;
                kd_.moamStoneAt = nowMs + 90000; m->power = 0;   // SPELL_RESET_MANA
                kd_.moamTrampleAt = nowMs + 11000 + rng_.below(2001);
                kd_.moamDoubleAt = nowMs + 8000 + rng_.below(5001);
                kd_.moamDrainAt = nowMs + 6000;
                aiSay(*m, 11441, 14, nullptr);   // EMOTE_AGGRO, zone emote
            }
            kd_.fiends.erase(std::remove_if(kd_.fiends.begin(), kd_.fiends.end(), [&](uint64_t g) { const Entity* f = entity(g); return !f || !f->alive(); }), kd_.fiends.end());
            if (kd_.moamStone) {   // (stone: still in combat, not fighting; Energize - 500 mana a second)
                Brain& mb = brain(*m, nowMs); mb.combatMovement = false; mb.meleeAttack = false;
                const uint32_t dt = kd_.moamLastMs && nowMs > kd_.moamLastMs ? nowMs - kd_.moamLastMs : 0;
                kd_.moamTrampleAt += dt; kd_.moamDoubleAt += dt; kd_.moamDrainAt += dt;   // timers freeze in stone
                m->power = std::min<int32_t>((int32_t)m->maxPower, kd_.moamPower + (int32_t)(dt / 2));
                kd_.moamPower = m->power;
                if ((m->maxPower && m->power >= (int32_t)m->maxPower) || nowMs >= kd_.moamBackAt || kd_.fiends.empty()) {   // ExitStoneForm
                    kd_.moamStone = 0;
                    mb.combatMovement = true; mb.meleeAttack = true;
                    removeAurasOf(*m, 25685, nowMs);
                    if (Entity* v = entity(kd_.moamVictim); v && v->alive()) sendAt(*m, *v); else if (Entity* v2 = raidVictim()) sendAt(*m, *v2);
                    kd_.moamStoneAt = nowMs + 90000;
                }
            } else if (m->victim) {
                Entity* v = entity(m->victim);
                // remainders 55 (boss_moam UpdateAI): the timers are independent - the else-if
                // chain let a due Eruption/Drain starve Trample and Double Attack that tick
                if (m->power >= 25000 && v && v->alive()) {
                    // the spell's own 25000 cost is deducted by the cast; the
                    // remainder stays (it used to be zeroed, and the emote
                    // fired whether the cast landed or not)
                    if (aiTryCast(*m, v, 25672, 0, 100, nowMs) == 0) aiSay(*m, 11473, 14, nullptr);
                }
                if (nowMs >= kd_.moamDrainAt) {
                    kd_.moamDrainAt = nowMs + 6000;   // rearm landed or not, as upstream
                    // 25754 -> 25671 on up to six mana users with mana to
                    // take (AQ20DrainManaScript), Moam gains what was drained
                    std::vector<Entity*> cand;
                    for (int t = 0; t < m->threatCount; ++t)
                        if (Entity* x = entity(m->threat[t].who); x && x->alive() && x->powerType == 0 &&
                            x->maxPower && (int64_t)x->power * 100 >= (int64_t)x->maxPower) cand.push_back(x);
                    for (size_t t = cand.size(); t > 1; --t) std::swap(cand[t - 1], cand[rng_.below((uint32_t)t)]);
                    if (cand.size() > 6) cand.resize(6);
                    for (Entity* x : cand) {
                        const int32_t before = x->power;
                        castSpell(*m, 25671, x->guid, nullptr, nowMs, true, 0);
                        if (x->power < before)
                            m->power = std::min<int32_t>((int32_t)m->maxPower, m->power + (before - x->power));
                    }
                }
                if (v && v->alive() && nowMs >= kd_.moamTrampleAt) {
                    if (aiTryCast(*m, v, 15550, 0, 100, nowMs) == 0) kd_.moamTrampleAt = nowMs + 11000 + rng_.below(2001);
                }
                if (nowMs >= kd_.moamDoubleAt) {
                    if (aiTryCast(*m, m, 18941, 0, 100, nowMs) == 0) kd_.moamDoubleAt = nowMs + 8000 + rng_.below(5001);
                }
                if (kd_.moamStoneAt && nowMs >= kd_.moamStoneAt) {
                    for (int i = 0; i < 3; ++i) {
                        const float a = m->o + (i == 0 ? 0.0f : i == 1 ? 1.5708f : -1.5708f);
                        if (Entity* f = summonCreature(15527, m->x + std::cos(a) * 10.0f, m->y + std::sin(a) * 10.0f, m->z, a, 0, nowMs)) {
                            kd_.fiends.push_back(f->guid);
                            // Random Aggro (25680): a random attacker from
                            // Moam's threat list, with threat on it - not any
                            // raid member
                            std::vector<Entity*> cand;
                            for (int t = 0; t < m->threatCount; ++t)
                                if (Entity* x = entity(m->threat[t].who); x && x->alive()) cand.push_back(x);
                            if (!cand.empty()) {
                                Entity* t = cand[rng_.below((uint32_t)cand.size())];
                                addThreat(*f, t->guid, 100);
                                sendAt(*f, *t);
                            }
                        }
                    }
                    castSpell(*m, 25685, m->guid, nullptr, nowMs, true, 0);
                    aiSay(*m, 11474, 14, nullptr);
                    kd_.moamVictim = m->victim;
                    kd_.moamPower = m->power;
                    kd_.moamStone = 1; ++kd_.moamStones;
                    kd_.moamBackAt = nowMs + 90000;
                }
            }
        }
    }
    kd_.moamLastMs = nowMs;
    // Buru: six eggs (each back 2 min after it breaks), a fixation on someone; under 20 % - the eggs gone, transformed
    // Remainders 55: this port ran beside the old in-house Buru (retired now) and the
    // extracted list was never stripped, so Thorns/Gain Speed/Creeping Plague/Transform
    // could all double-fire (Plague from the pull, Transform at the pull)
    if (Entity* b = boss(15370)) {
        for (uint32_t sp : {1834u, 20512u, 24721u, 96u, 25640u}) kdStripExtracted(*b, sp, nowMs);
        if (kd_.buruPhase == 0)
            for (int i = 0; i < 6; ++i) {
                Entity* egg = entity(kd_.buruEggs[i]);
                if (!egg || !egg->alive()) {
                    if (!kd_.buruEggAt[i]) kd_.buruEggAt[i] = kd_.buruEggs[i] ? nowMs + 120000 : nowMs;
                    if (nowMs >= kd_.buruEggAt[i]) {
                        if (Entity* ne = summonCreature(15514, kBuruEggs[i][0], kBuruEggs[i][1], kBuruEggs[i][2], 0, 0, nowMs)) { kd_.buruEggs[i] = ne->guid; ne->reactState = 0; }
                        kd_.buruEggAt[i] = 0;
                    }
                }
            }
        // remainders 55 (mob_buru_egg DamageTaken): hurting an egg pulls Buru
        if (!b->victim && player_ && player_->alive())
            for (uint64_t g : kd_.buruEggs)
                if (Entity* egg = entity(g); egg && egg->alive() && egg->maxHp && egg->hp < (int32_t)egg->maxHp) { sendAt(*b, *player_); break; }
        if (b->victim) {
            // remainders 31 (boss_buru): Thorns on the pull (EnterCombat) and Dismember
            // every 6 s until he transforms - neither was in the extracted list at all
            if (!kd_.buruOn) {
                kd_.buruOn = true;
                castSpell(*b, 25640, b->guid, nullptr, nowMs, true, 0);   // Thorns (EnterCombat; armor 20000 below)
                if (!kd_.buruArmor) kd_.buruArmor = spellState(*b).bArmor;
                spellState(*b).bArmor = 20000; b->armor = 20000;   // SetArmor (bArmor: the aura recalc reads it)
                kd_.buruDismemberAt = nowMs + 1000;
                setInstData(3, 1, nowMs);   // TYPE_BURU IN_PROGRESS
            }
            if (kd_.buruPhase == 0 && nowMs >= kd_.buruDismemberAt) {
                if (Entity* v = entity(b->victim); v && aiTryCast(*b, v, 96, 0, 100, nowMs) == 0)
                    kd_.buruDismemberAt = nowMs + 6000;   // Dismember, CAST_OK only
            }
            if (!kd_.buruSpeedAt) kd_.buruSpeedAt = nowMs + 30000;
            if (kd_.buruPhase == 0 && b->maxHp && b->hp < (int32_t)(b->maxHp / 5)) {   // the change
                kd_.buruPhase = 1; kd_.buruTransformAt = nowMs + 200;
                for (uint64_t& g : kd_.buruEggs) { if (Entity* x = entity(g)) x->despawnMs = nowMs + 1; g = 0; }
                removeAurasOf(*b, 1834, nowMs);
                spellState(*b).bArmor = 0; b->armor = 0;   // remainders 55: SetArmor(0) at the change (20000 on the pull)
                b->threatCount = 0;
                brain(*b, nowMs).combatMovement = false; brain(*b, nowMs).meleeAttack = false;
            }
            if (kd_.buruPhase == 0) {
                Entity* fx = entity(kd_.buruFix);
                if (!fx || !fx->alive())
                    if (Entity* t = raidVictim()) {   // EMOTE_TARGET: his eyes on someone
                        kd_.buruFix = t->guid;
                        aiSay(*b, 11074, -1, t);
                        sendAt(*b, *t); addThreat(*b, t->guid, 1000000);   // remainders 55: THREAT_LOCK is added, the rest of the list stays
                        removeAurasOf(*b, 1834, nowMs);
                        kd_.buruSpeedAt = nowMs + 30000;
                    }
                if (Entity* f2 = entity(kd_.buruFix); f2 && f2->alive()) b->victim = b->target = f2->guid;
            } else if (kd_.buruPhase == 1 && nowMs >= kd_.buruTransformAt) {
                if (!kd_.buruPlagueAt) {   // RemoveAllAuras, Buru Transform, 5 s; then Full Speed and the fight again
                    removeAurasOf(*b, 25640, nowMs);   // remainders 55: Thorns goes with the transform (RemoveAllAuras)
                    castSpell(*b, 24721, b->guid, nullptr, nowMs, true, 0);
                    kd_.buruPlagueAt = nowMs + 11000; kd_.buruTransformAt = nowMs + 5000;   // plague timer (6 s) only ticks after the transition
                } else {
                    castSpell(*b, 1557, b->guid, nullptr, nowMs, true, 0);
                    brain(*b, nowMs).combatMovement = true; brain(*b, nowMs).meleeAttack = true;
                    for (const auto& pp : kBuruPop) if (Entity* hch = summonCreature(15521, pp[0], pp[1], pp[2], 0, 30000, nowMs)) if (Entity* v = raidVictim()) sendAt(*hch, *v);
                    kd_.buruPhase = 2;
                    if (Entity* v = raidVictim()) sendAt(*b, *v);
                }
            } else if (kd_.buruPhase == 2 && nowMs >= kd_.buruPlagueAt) {
                castSpell(*b, 20512, b->guid, nullptr, nowMs, true, 0);   // Creeping Plague every 6 s
                kd_.buruPlagueAt = nowMs + 6000;
            }
            if (nowMs >= kd_.buruSpeedAt) { castSpell(*b, 1834, b->guid, nullptr, nowMs, true, 0); kd_.buruSpeedAt = nowMs + 30000; }
        } else if (!b->threatCount && !kd_.buruPhase) kd_.buruOn = false;   // Reset: Thorns/Dismember re-seed
        else if (!b->threatCount && kd_.buruPhase) {
            kd_.buruOn = false;
            // remainders 25 (D2): evade Reset - a Buru kited off under 20 % and re-pulled at full
            // health stayed transformed, with no eggs to break and the plague still ticking; the
            // phase/fixation/timers re-seed and the eggs come back through the phase-0 loop above
            kd_.buruPhase = 0; kd_.buruFix = 0;
            kd_.buruSpeedAt = kd_.buruPlagueAt = kd_.buruTransformAt = 0;
            for (uint32_t& at : kd_.buruEggAt) at = 0;
            removeAurasOf(*b, 24721, nowMs);   // Buru Transform
            removeAurasOf(*b, 1557, nowMs);    // Full Speed (remainders 55: this removed 1834, mislabelled)
            removeAurasOf(*b, 1834, nowMs);    // Gain Speed
            removeAurasOf(*b, 25640, nowMs);   // Thorns
            if (kd_.buruArmor) { spellState(*b).bArmor = kd_.buruArmor; b->armor = kd_.buruArmor; }
            setInstData(3, 0, nowMs);          // TYPE_BURU NOT_STARTED
            brain(*b, nowMs).combatMovement = true; brain(*b, nowMs).meleeAttack = true;
        }
    }
    // Ayamiss: in the air until 70 % (out of reach, her stingers), Paralyze someone every 15 s for a larva to feed on at the
    // altar, twenty swarmers every 60 s; at 70 % she lands (threat wiped); Frenzy at 20 %
    if (Entity* a = boss(15369)) {
        // remainders 31 (boss_ayamiss): the extracted list cast every spell in both
        // phases - Poison Stinger is air-only, Lash/Thrash ground-only, Stinger Spray
        // both; the port owns them now and strips the extracted copies
        for (uint32_t sp : {25749u, 25748u, 3391u, 25852u, 25725u}) kdStripExtracted(*a, sp, nowMs);   // remainders 55: Paralyze too (a second one, no larva, no threat hold)
        if (a->victim) {
            if (!kd_.ayaParalyzeAt) {
                kd_.ayaParalyzeAt = nowMs + 10000; kd_.ayaSwarmAt = nowMs + 60000;
                kd_.ayaStingAt = nowMs + 5000; kd_.ayaSprayAt = nowMs + 10000;
                kd_.ayaLashAt = nowMs + 15000; kd_.ayaThrashAt = nowMs + 10000;
                kd_.ayaRelocAt = nowMs + 5000;   // m_uiRelocate_Timer
            }
            if (Entity* v = entity(a->victim)) {
                if (!kd_.ayaGround) {
                    if (nowMs >= kd_.ayaStingAt && aiTryCast(*a, v, 25748, 0, 100, nowMs) == 0)
                        kd_.ayaStingAt = nowMs + 3000;   // Poison Stinger, air only
                } else {
                    if (nowMs >= kd_.ayaLashAt && aiTryCast(*a, v, 25852, 0, 100, nowMs) == 0)
                        kd_.ayaLashAt = nowMs + 10000 + rng_.below(10000);   // Lash, ground only
                    if (nowMs >= kd_.ayaThrashAt && aiTryCast(*a, v, 3391, 0, 100, nowMs) == 0)
                        kd_.ayaThrashAt = nowMs + 10000 + rng_.below(10000);   // Thrash, ground only
                }
                if (nowMs >= kd_.ayaSprayAt && aiTryCast(*a, v, 25749, 0, 100, nowMs) == 0)
                    kd_.ayaSprayAt = nowMs + 10000 + rng_.below(5001);   // Stinger Spray, both phases
            }
            // the Paralyze victim's threat is held and handed back 10 s on, unless she
            // had already landed when it hit (SpellHitTarget / m_uiSacrifice_Timer)
            if (kd_.ayaSacGuid && nowMs >= kd_.ayaSacAt) {
                if (!kd_.ayaSacGround) {
                    Entity* t = player_ && player_->guid == kd_.ayaSacGuid ? player_ : entity(kd_.ayaSacGuid);
                    if (!t) for (Entity* b : bots_) if (b && b->guid == kd_.ayaSacGuid) t = b;
                    if (t && t->alive()) addThreat(*a, t->guid, kd_.ayaSacThreat);
                }
                kd_.ayaSacGuid = 0; kd_.ayaSacThreat = 0;
            }
            Brain& b = brain(*a, nowMs);
            if (!kd_.ayaGround) {
                b.combatMovement = false; b.meleeAttack = false;
                kd_.ayaUp = true;   // (in the air: out of melee reach - inMeleeRange)
                if (!kd_.ayaRelocated && nowMs >= kd_.ayaRelocAt) {
                    // Relocate: SetFly(true) in Reset, then five seconds into the fight MovePoint 20 yd straight up (the
                    // move is a jump here: the client is told the flying flag and the new height together)
                    kd_.ayaRelocated = true; kd_.ayaZ = a->z;
                    a->scriptFly = true;
                    b.scriptMove = 1; b.scriptHasZ = true; b.scriptX = a->x; b.scriptY = a->y; b.scriptZ = a->z + 20.0f;   // timed, at her speed
                }
                if (kd_.ayaRelocated && b.scriptMove == 2) { b.scriptMove = 0; b.scriptHasZ = false; }   // arrived: the AI goes on (her victim, her turns)
                if (a->maxHp && a->hp <= (int32_t)(a->maxHp * 7 / 10)) {
                    kd_.ayaGround = true; kd_.ayaUp = false;
                    if (kd_.ayaRelocated) { ayaLand(*a); a->z = kd_.ayaZ; kd_.ayaRelocated = false; }   // she comes down to chase
                    b.combatMovement = true; b.meleeAttack = true;
                    a->threatCount = 0;
                    if (Entity* v = raidVictim()) sendAt(*a, *v);
                }
            }
            if (!kd_.ayaFrenzy && a->maxHp && a->hp <= (int32_t)(a->maxHp / 5)) { kd_.ayaFrenzy = true; castSpell(*a, 8269, a->guid, nullptr, nowMs, true, 0); aiSay(*a, 10645, -1, nullptr); }
            if (nowMs >= kd_.ayaSwarmAt) {
                kd_.ayaSwarmAt = nowMs + 60000;
                for (int i = 0; i < 20; ++i)
                    // TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 15000: the clock below only
                    // runs while a swarmer is not fighting (it was a flat 60 s)
                    if (Entity* sw = summonCreature(15546, -9650.0f + (float)rng_.below(10), 1577.0f + (float)rng_.below(10), 47.0f, 0, 15000, nowMs)) {
                        kd_.ayaSwarmers.push_back(sw->guid);
                        if (Entity* v = raidVictim()) sendAt(*sw, *v);
                    }
            }
            if (nowMs >= kd_.ayaParalyzeAt) {
                Entity* t = nullptr;   // SelectAttackingTarget(RANDOM): anyone on her threat list
                {
                    std::vector<Entity*> cand;
                    for (int i = 0; i < a->threatCount; ++i)
                        if (Entity* c = entity(a->threat[i].who); c && c->alive()) cand.push_back(c);
                    t = cand.empty() ? raidVictim() : cand[rng_.below((uint32_t)cand.size())];
                }
                if (t) {
                    castSpell(*a, 25725, t->guid, nullptr, nowMs, true, 0);   // (Paralyze: to the altar, held)
                    kd_.ayaSacGuid = t->guid; kd_.ayaSacGround = kd_.ayaGround;
                    kd_.ayaSacThreat = 0; kd_.ayaSacAt = nowMs + 10000;
                    for (int i = 0; i < a->threatCount; ++i)
                        if (a->threat[i].who == t->guid) {
                            kd_.ayaSacThreat = a->threat[i].value;
                            a->threat[i].value = a->threat[i].temp = 0;   // modifyThreatPercent(-100)
                        }
                    const float* lp = kLarva[rng_.below(2)];
                    if (Entity* l = summonCreature(15555, lp[0], lp[1], lp[2], 0, 15000, nowMs)) {
                        l->reactState = 0;
                        kd_.larvae.push_back({l->guid, t->guid, 0, nowMs + 2000});
                    }
                    kd_.ayaParalyzeAt = nowMs + 15000;
                }
            }
        } else {
            kd_.ayaParalyzeAt = 0;
            if (!a->threatCount) {
                // remainders 25 (D2): evade Reset - an Ayamiss kited off after landing (or after
                // her 20 % Frenzy) and re-pulled at full health started grounded and meleeing,
                // with no air phase and no Frenzy left; the latches re-seed, she flies again
                kd_.ayaSwarmAt = 0;
                kd_.ayaGround = kd_.ayaFrenzy = kd_.ayaUp = false;
                kd_.ayaSacGuid = 0; kd_.ayaSacThreat = 0;
                if (kd_.ayaRelocated) { ayaLand(*a); a->z = kd_.ayaZ; kd_.ayaRelocated = false; }
                for (uint64_t g : kd_.ayaSwarmers)   // Reset despawns swarmers and larvae
                    if (Entity* sw = entity(g); sw && sw->alive()) sw->despawnMs = nowMs + 1;
                kd_.ayaSwarmers.clear();
                removeAurasOf(*a, 8269, nowMs);   // Frenzy
                Brain& b = brain(*a, nowMs); b.combatMovement = false; b.meleeAttack = false;
            }
        }
    }
    {   // the swarmers' 15 s despawn clock only runs out of combat
        const uint32_t delta = kd_.ayaOocLast && nowMs > kd_.ayaOocLast && nowMs - kd_.ayaOocLast <= 5000
                                   ? nowMs - kd_.ayaOocLast : 0;
        kd_.ayaOocLast = nowMs;
        if (delta)
            for (uint64_t g : kd_.ayaSwarmers)
                if (Entity* sw = entity(g); sw && sw->alive() && sw->despawnMs &&
                    (sw->victim || sw->threatCount || brain(*sw, nowMs).inCombat))
                    sw->despawnMs += delta;
        kd_.ayaSwarmers.erase(std::remove_if(kd_.ayaSwarmers.begin(), kd_.ayaSwarmers.end(),
                                             [&](uint64_t g) { const Entity* sw = entity(g); return !sw || !sw->alive(); }),
                              kd_.ayaSwarmers.end());
    }
    for (size_t i = 0; i < kd_.larvae.size();) {   // mob_zara_larvaAI: along the path to the altar, then Feed on the held one
        auto& L = kd_.larvae[i];
        Entity* l = entity(L.guid);
        Entity* v = entity(L.victim);
        if (!l || !l->alive() || !v || !v->alive() || !hasAuraFrom(*v, 25725)) { kd_.larvae.erase(kd_.larvae.begin() + (long)i); continue; }
        if (nowMs < L.readyAt) { ++i; continue; }   // Active = 2000: it stands for two seconds first
        Brain& b = brain(*l, nowMs);
        if (!b.idleMoving) {
            if (L.wp < 4) { b.idleMoving = true; b.idleX = kLarvaMove[L.wp][0]; b.idleY = kLarvaMove[L.wp][1]; ++L.wp; }
            else { castSpell(*l, 25721, v->guid, nullptr, nowMs, true, 0); kd_.larvae.erase(kd_.larvae.begin() + (long)i); continue; }
        }
        ++i;
    }
    // Ossirian: the Strength of Ossirian until a crystal's weakness takes it (back 45 s later); two Sand Vortices; two crystals at
    // a time - one used: a weakness on him, two more spawn near it. Remainders 30 (D3): his
    // rotation was missing - Curse of Tongues, War Stomp and Enveloping Winds never fired
    // (boss_ossirian timers, CAST_OK only), Enveloping Winds holds the victim's threat and
    // hands it back when the aura ends, and he speeds up over the first 10 s of the fight
    if (Entity* o = boss(15339)) {
        kdStripExtracted(*o, 25195, nowMs);
        kdStripExtracted(*o, 25188, nowMs);
        kdStripExtracted(*o, 25189, nowMs);
        if (o->victim && !kd_.ossOn) {   // Aggro (Reset's seeds)
            kd_.ossOn = true; kd_.ossStrong = true;
            kd_.ossCurseAt = nowMs + 30000; kd_.ossStompAt = nowMs + 25000; kd_.ossWindsAt = nowMs + 20000;
            kd_.ossPullAt = nowMs; kd_.ossBaseSpeed = o->speed; kd_.ossThreat.clear();
            aiSay(*o, 11449, -1, nullptr);
            castSpell(*o, 25176, o->guid, nullptr, nowMs, true, 0);
            static const float kTornado[2][3] = {{-9444.0f, 1857.0f, 85.55f}, {-9352.0f, 2012.0f, 85.55f}};
            for (const auto& tp : kTornado)
                if (Entity* t = summonCreature(15428, tp[0], tp[1], tp[2], 0, 0, nowMs)) {
                    castSpell(*t, 25160, t->guid, nullptr, nowMs, true, 0);
                    t->unitFlags |= 0x02000000u;
                    kd_.tornadoes.push_back(t->guid);
                    if (Entity* v = entity(o->victim)) sendAt(*t, *v);   // remainders 55: AttackStart on his victim
                }
            if (kd_.crystals.empty()) aq20SpawnCrystals(0, nowMs);
        }
        if (o->victim) {
            if (!kd_.ossStrong && nowMs >= kd_.ossStrengthAt) { castSpell(*o, 25176, o->guid, nullptr, nowMs, true, 0); kd_.ossStrong = true; }
            {   // m_uiSpeed_Timer: run rate 1.0 at the pull, 2.0 ten seconds in
                const uint32_t el = nowMs > kd_.ossPullAt ? nowMs - kd_.ossPullAt : 0;
                if (kd_.ossBaseSpeed > 0) o->speed = kd_.ossBaseSpeed * (el >= 10000 ? 2.0f : 1.0f + (float)el / 10000.0f);
            }
            if (Entity* v = entity(o->victim)) {
                if (nowMs >= kd_.ossCurseAt && aiTryCast(*o, v, 25195, 0, 100, nowMs) == 0)
                    kd_.ossCurseAt = nowMs + 10000 + rng_.below(10000);   // 10000 + rand() % 10000
                if (nowMs >= kd_.ossWindsAt && aiTryCast(*o, v, 25189, 0, 100, nowMs) == 0) {
                    kd_.ossWindsAt = nowMs + 15000;
                    // SpellHitTarget: the winds victim's threat is held, then restored
                    for (int i = 0; i < o->threatCount; ++i)
                        if (o->threat[i].who == v->guid) { kd_.ossThreat.push_back({v->guid, o->threat[i].value}); o->threat[i].value = o->threat[i].temp = 0; }
                }
            }
            if (nowMs >= kd_.ossStompAt && aiTryCast(*o, o, 25188, 0, 100, nowMs) == 0)
                kd_.ossStompAt = nowMs + 25000 + rng_.below(10000);   // 25000 + rand() % 10000
            for (size_t i = 0; i < kd_.ossThreat.size();) {   // the aura gone: the threat comes back
                Entity* t = entity(kd_.ossThreat[i].who);
                if (t && t->alive() && hasAuraFrom(*t, 25189)) { ++i; continue; }
                if (t && t->alive()) addThreat(*o, t->guid, kd_.ossThreat[i].value);
                kd_.ossThreat.erase(kd_.ossThreat.begin() + (long)i);
            }
            for (uint64_t g : kd_.tornadoes)   // generic_random_move: drift about, now and then at someone
                if (Entity* t = entity(g)) {
                    Brain& tb = brain(*t, nowMs);
                    if (!tb.idleMoving && rng_.below(8) == 0) {
                        if (rng_.below(3) == 0) { if (Entity* v = raidVictim()) { tb.idleX = v->x; tb.idleY = v->y; } }
                        else { const float ang = (float)rng_.below(628) / 100.0f; tb.idleX = t->x + std::cos(ang) * 25.0f; tb.idleY = t->y + std::sin(ang) * 25.0f; }
                        tb.idleMoving = true;
                    }
                    // remainders 55 (OssirianTornadoAI + Aggro AttackStart): they hunt his victim, not drift victimless
                    if (Entity* v = entity(o->victim); v && v->alive() && t->victim != v->guid) sendAt(*t, *v);
                }
        } else if (kd_.ossOn && !o->threatCount) {   // a wipe (remainders 55: a one-tick victim gap - tank death, Winds - is not one): tornadoes/crystals go, Reset re-seeds
            kd_.ossOn = false;
            kd_.ossCurseAt = kd_.ossStompAt = kd_.ossWindsAt = kd_.ossPullAt = 0;
            kd_.ossThreat.clear();
            if (kd_.ossBaseSpeed > 0) o->speed = kd_.ossBaseSpeed;
            for (uint64_t g : kd_.tornadoes) if (Entity* t = entity(g)) t->despawnMs = nowMs + 1;
            for (uint64_t g : kd_.crystals) if (Entity* c = gameObject(g)) objectGone(*c, nowMs);
            kd_.tornadoes.clear(); kd_.crystals.clear(); kd_.crystalIdx.clear(); kd_.crystalHist.clear();
        }
    }
    // ---- AQ20 trash (ruins_of_ahnqiraj.cpp, remainders 45): the Anubisath Guardian and
    // the Silicate Feeder had no extracted script at all; the Flesh Hunter's Consume
    // damage was a plain 1 s cast on his victim; a Gladiator's Vengeance and Tuubid's
    // mark (with his warriors/needlers following it) were missing. Hive'Zara
    // Soldier/Stinger, the Swarmguard's Sundering Cleave and the Gladiator's
    // Trample/Uppercut extracted timers already match their scripts.
    {
        auto randomAttacker = [&](Entity& e) -> Entity* {
            std::vector<Entity*> cand;
            for (int t = 0; t < e.threatCount; ++t)
                if (Entity* x = entity(e.threat[t].who); x && x->alive()) cand.push_back(x);
            return cand.empty() ? entity(e.victim) : cand[rng_.below((uint32_t)cand.size())];
        };
        for (Entity& e : pool_) {
            if (!e.used || e.objType != 3 || !e.alive()) continue;
            if (e.entry == 15355) {   // mob_anubisath_guardian: five rolls per Reset
                for (uint32_t sp : {24340u, 22997u, 26546u, 26554u, 13022u, 19595u, 8269u, 25698u, 25699u})
                    kdStripExtracted(e, sp, nowMs);
                auto& st = kd_.anu[e.guid];
                if (!e.victim && !e.threatCount) { st.on = false; continue; }
                if (!e.victim) continue;
                if (!st.on) {   // Reset's rolls + Aggro's reflect shield
                    st.on = true; st.enraged = st.exploding = false; st.summons.clear();
                    st.spell1 = rng_.below(2) ? 24340 : 22997;    // Meteor / Plague
                    st.spell2 = rng_.below(2) ? 26546 : 26554;    // Shadow Storm / Thunderclap
                    st.spell3 = rng_.below(2) ? 13022 : 19595;    // reflect arcane+fire / fire+shadow+frost
                    st.spell4 = rng_.below(2) ? 8269 : 25698;     // Enrage / Explode (init)
                    st.summonEntry = rng_.below(2) ? 15537 : 15538;   // Anubisath Warrior / Swarmguard
                    st.t1 = nowMs + 10000; st.t2 = nowMs + 20000; st.tSummon = nowMs + 10000; st.tExplode = 0;
                    aiTryCast(e, &e, st.spell3, 0x2u, 100, nowMs);
                }
                if (st.exploding && nowMs >= st.tExplode &&
                    aiTryCast(e, &e, 25699, 0x2u, 100, nowMs) == 0)   // Explode, then every 15 s
                    st.tExplode = nowMs + 15000;
                if (nowMs >= st.t1) {
                    if (Entity* t = randomAttacker(e); t && aiTryCast(e, t, st.spell1, 0, 100, nowMs) == 0)
                        st.t1 = nowMs + 15000;
                }
                if (nowMs >= st.t2) {
                    if (Entity* v = entity(e.victim); v && aiTryCast(e, v, st.spell2, 0, 100, nowMs) == 0)
                        st.t2 = nowMs + 15000;
                }
                if (nowMs >= st.tSummon) {
                    st.summons.erase(std::remove_if(st.summons.begin(), st.summons.end(),
                        [&](uint64_t g) { const Entity* s = entity(g); return !s || !s->alive(); }), st.summons.end());
                    if (st.summons.size() < 4)   // at most four of his summons up
                        if (Entity* s = summonCreature(st.summonEntry, e.x, e.y, e.z, e.o, 60000, nowMs)) {
                            st.summons.push_back(s->guid);
                            if (Entity* v = entity(e.victim)) sendAt(*s, *v);
                        }
                    st.tSummon = nowMs + 15000;
                }
                // DamageTaken under 10 %: Enrage (with its emote) or start exploding.
                // Upstream casts Enrage at his victim; the spell is a self frenzy, so
                // that slip is not reproduced.
                if (!st.enraged && !st.exploding && e.maxHp && (int64_t)e.hp * 10 < (int64_t)e.maxHp) {
                    if (st.spell4 == 8269) {
                        if (aiTryCast(e, &e, 8269, 0x2u, 100, nowMs) == 0) aiSay(e, 10677, -1, nullptr);
                        st.enraged = true;
                    } else {
                        aiTryCast(e, &e, 25698, 0x2u, 100, nowMs);
                        st.exploding = true;
                        st.tExplode = nowMs + 6000;
                    }
                }
            } else if (e.entry == 15333) {   // mob_silicate_feeder: neutral until attacked
                if (e.victim || e.threatCount) {
                    if (e.faction != 14) { e.faction = 14; emit(SimEvent::UnitField, e.guid, 0, 35, 14, 0, 0); naxxZone(e); }
                } else if (e.faction != 7) { e.faction = 7; emit(SimEvent::UnitField, e.guid, 0, 35, 7, 0, 0); }
            } else if (e.entry == 15335) {   // mob_flesh_hunter: Consume and what follows it
                for (uint32_t sp : {25371u, 25373u, 25383u, 25378u, 3391u}) kdStripExtracted(e, sp, nowMs);
                auto& st = kd_.flesh[e.guid];
                if (!e.victim && !e.threatCount) { st.on = false; st.victim = 0; st.charged = false; continue; }
                if (!e.victim) continue;
                if (!st.on) {
                    st.on = true; st.charged = false; st.victim = 0;
                    st.consumeAt = nowMs + 3000; st.dmgAt = 0; st.thrashAt = nowMs + 5000;
                    naxxZone(e);   // Aggro: SetInCombatWithZone
                }
                if (nowMs >= st.thrashAt) {
                    if (Entity* v = entity(e.victim); v && aiTryCast(e, v, 3391, 0, 100, nowMs) == 0)
                        st.thrashAt = nowMs + 5000 + rng_.below(2000);   // 5000 + rand() % 2000
                }
                if (nowMs >= st.consumeAt) {
                    if (Entity* v = entity(e.victim); v && aiTryCast(e, v, 25371, 0, 100, nowMs) == 0) {
                        st.victim = v->guid; st.charged = false; st.dmgAt = nowMs + 1000;
                        st.consumeAt = nowMs + 30000;
                    }
                }
                if (Entity* cv = st.victim ? entity(st.victim) : nullptr) {
                    if (cv->alive() && hasAuraFrom(*cv, 25371)) {
                        if (nowMs >= st.dmgAt && aiTryCast(e, cv, 25373, 0, 100, nowMs) == 0) {
                            for (int t = 0; t < e.threatCount; ++t)
                                if (e.threat[t].who == cv->guid) e.threat[t].value = e.threat[t].temp = 0;
                            st.dmgAt = nowMs + 1000;
                            st.charged = true;
                            cv->hp = std::max<int32_t>(1, cv->hp - (int32_t)(cv->maxHp / 10));
                            emit(SimEvent::UnitField, cv->guid, 0, 22, cv->hp, 0, 0);
                        }
                    } else if (!cv->alive()) {   // the consumed one died in him: he is whole again
                        e.hp = (int32_t)e.maxHp;
                        emit(SimEvent::UnitField, e.guid, 0, 22, e.hp, 0, 0);
                        aiTryCast(e, &e, 25378, 0x2u, 100, nowMs);   // Consume Heal (KilledUnit)
                        st.victim = 0; st.charged = false;
                    } else if (st.charged) {   // spat back out: Split
                        if (aiTryCast(e, cv, 25383, 0, 100, nowMs) == 0) { st.charged = false; st.victim = 0; }
                    }
                }
            } else if (e.entry == 15324) {   // mob_qiraji_gladiator: Vengeance for a fallen partner
                kdStripExtracted(e, 25164, nowMs);
                if (e.victim) {
                    naxxZone(e);
                    if (kd_.gladDown && !hasAuraFrom(e, 25164))
                        aiTryCast(e, &e, 25164, 0x2u, 100, nowMs);
                }
            } else if (e.entry == 15392) {   // boss_tuubid: Attack Order marks someone for his pack
                kdStripExtracted(e, 25471, nowMs);
                if (!e.victim && !e.threatCount) { kd_.tuubidMark = 0; kd_.tuubidMarkAt = 0; continue; }
                if (!e.victim) continue;
                if (!kd_.tuubidMarkAt) kd_.tuubidMarkAt = nowMs + 5000;
                else if (nowMs >= kd_.tuubidMarkAt) {
                    if (Entity* t = randomAttacker(e)) {
                        if (Entity* old = kd_.tuubidMark ? entity(kd_.tuubidMark) : nullptr)
                            removeAurasOf(*old, 25471, nowMs);
                        if (aiTryCast(e, t, 25471, 0, 100, nowMs) == 0) {
                            kd_.tuubidMark = t->guid;
                            aiSay(e, 1900117, -1, t);   // SAY_TUUBID_KILL
                        }
                        kd_.tuubidMarkAt = nowMs + 9000;   // rearm landed or not, as upstream
                    }
                }
            } else if (e.entry == 15387 || e.entry == 15391) {   // Qiraji Warrior / Swarmguard Needler
                if (!e.victim && !e.threatCount) { kd_.warriorEnraged[e.guid] = false; continue; }
                if (!e.victim) continue;
                naxxZone(e);
                // they go for Tuubid's marked target while he lives (upstream
                // checks every 1.4 s and skips threat calculation entirely, so
                // the mark stays the victim whatever the threat list says;
                // pinning it here reaches the same state)
                Entity* tuubid = nullptr;
                for (Entity& x : pool_)
                    if (x.used && x.objType == 3 && x.alive() && x.entry == 15392) { tuubid = &x; break; }
                if (tuubid && kd_.tuubidMark)
                    if (Entity* m = entity(kd_.tuubidMark); m && m->alive() && e.victim != m->guid) {
                        e.threatCount = 0;
                        addThreat(e, m->guid, 1000);
                        e.victim = e.target = m->guid;
                        kd_.markFollowAt[e.guid] = nowMs + 1400;
                    }
                if (e.entry == 15387 && !kd_.warriorEnraged[e.guid] && e.maxHp &&
                    (int64_t)e.hp * 5 <= (int64_t)e.maxHp) {   // Enrage at 20 %
                    aiTryCast(e, &e, 8599, 0x2u, 100, nowMs);
                    kd_.warriorEnraged[e.guid] = true;
                }
            }
        }
        // the Gladiators' shared flag resets once none of them is fighting
        // (upstream Reset/Aggro clears TYPE_QIRAJI_GLADIATOR)
        if (kd_.gladDown) {
            bool anyFighting = false;
            for (Entity& e : pool_)
                if (e.used && e.objType == 3 && e.alive() && e.entry == 15324 && e.victim) anyFighting = true;
            if (!anyFighting) kd_.gladDown = false;
        }
    }
}

// ---- Dire Maul
void World::kdSortCrystals() {   // DoSortCristalsEventMobs: the Mana Remnants and Arcane Aberrations within 20 yd of each crystal
    kd_.dmSorted = true;
    if (!data_) return;
    static const uint32_t kCrystals[5] = {177259, 177257, 177258, 179504, 179505};
    for (int i = 0; i < 5; ++i) {
        const GoSpawn* c = nullptr;
        for (const GoSpawn& sp : data_->goSpawns) if (sp.entry == kCrystals[i] && (sp.map == 0xFFFF ? data_->mapId : sp.map) == currentMap()) { c = &sp; break; }
        if (!c) continue;
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.alive() && (e.entry == 11483 || e.entry == 11480) && std::hypot(e.x - c->x, e.y - c->y) < 20.0f && std::fabs(e.z - c->z) < 20.0f)
                kd_.dmRoom[i].push_back(e.guid);
        if (kd_.dmRoom[i].empty()) {   // (a room with no living guardian - already cleared, or not loaded: by the database's spawns)
            for (uint32_t k = 0; k < data_->spawns.size(); ++k) {
                const Spawn& sp = data_->spawns[k];
                if ((sp.entry != 11483 && sp.entry != 11480) || sp.map != currentMap() || std::hypot(sp.x - c->x, sp.y - c->y) >= 20.0f) continue;
                const bool dead = (k < spawnRespawnAt_.size() && spawnRespawnAt_[k] && now_ < spawnRespawnAt_[k]) || lockedSpawns.count(k);
                if (!dead) kd_.dmRoom[i].push_back(0xF130000000000000ull | ((uint64_t)sp.entry << 24) | (uint64_t)(k + 1));
            }
        }
    }
}

// ---------------------------------------------------------------- Dire Maul: the Dreadsteed ritual (dreadsteed_ritual.cpp)
namespace {
constexpr float kPed[3] = {-38.94f, 812.86f, -29.53f};   // the Pedestal of Immol'thar
constexpr uint32_t kNodes[3] = {179672, 179673, 179674};   // the wheel, the candle, the bell
constexpr uint32_t kNodeAura[3] = {23120, 23226, 23117};
// the glyphs, guid 99774 + i (GOBJ_RUNE_TYPE_3 - i % 3)
constexpr float kGlyph[9][2] = {{-20.693f, 807.962f}, {-37.3899f, 793.225f}, {-28.8647f, 828.021f}, {-38.9241f, 831.486f}, {-21.8534f, 820.043f},
                                {-57.1792f, 812.96f}, {-53.5593f, 801.216f}, {-50.8857f, 826.376f}, {-25.8848f, 798.921f}};
constexpr float kJeevee[5][4] = {{-38.939999f, 812.849976f, -29.530002f, 3500}, {-27.768442f, 812.457703f, -29.535814f, 4000},
                                 {-45.293509f, 822.046747f, -29.535671f, 3000}, {-44.074763f, 802.921135f, -29.535734f, 3000},
                                 {-38.939999f, 812.849976f, -29.530002f, 4000}};
}

void World::dsDespawnObjects(uint32_t entry, float x, float y, float r) {
    for (Entity& g : goPool_) {
        if (!g.used || g.entry != entry || (r >= 0 && std::hypot(g.x - x, g.y - y) > r)) continue;
        if (g.goSpawn >= 0 && (size_t)g.goSpawn < goEnabled_.size()) { goEnabled_[(size_t)g.goSpawn] = 0; goActive_[(size_t)g.goSpawn] = 0; }
        emit(SimEvent::Vanish, g.guid, 0, 0, 0);
        g = Entity();
    }
    if (!data_) return;
    for (uint32_t i = 0; i < data_->goSpawns.size() && i < goEnabled_.size(); ++i) {
        const GoSpawn& sp = data_->goSpawns[i];
        if (sp.entry == entry && sp.map == 429 && (r < 0 || std::hypot(sp.x - x, sp.y - y) <= r)) goEnabled_[i] = 0;
    }
}

// event_dreadsteed_ritual_start (Release J'eevee at the pedestal) and _second_part (the Xorothian Glyphs on the dark circle)
bool World::dreadsteedEvent(uint32_t eventId, uint32_t nowMs) {
    if (eventId != 8420 && eventId != 8428) return false;
    if (inst_.map != 429 || !player_) return true;
    if (eventId == 8420) {   // EventStart
        if (kd_.dsPhase != 0) return true;
        kd_.dsPhase = 1; kd_.dsGobjAt = nowMs + 9000; kd_.dsGobjStep = 0;
        kd_.dsWaveStep = 0; kd_.dsWaveAt = 0;
        const uint32_t nt = 15000 + rng_.below(15001);
        kd_.dsNodeTrack = 390000 - (int64_t)nt; kd_.dsNodeNb = 0;
        kd_.dsNodeAt = nt;   // (counted from the waves' start: the node timer runs in phase 2 only)
        for (bool& u : kd_.dsUp) u = false;
        if (Entity* j = summonCreature(14500, kJeevee[0][0], kJeevee[0][1], kJeevee[0][2], 4.890318f, 420000, nowMs)) {
            aiSay(*j, 9705, -1, nullptr);   // SHOUT_J_EEVEE_FREEDOM
            kd_.dsJeevee = j->guid; kd_.dsJeeveeAt = nowMs + (uint32_t)kJeevee[0][3]; kd_.dsJeeveeStep = 0;
        }
        return true;
    }
    if (kd_.dsPhase != 3) return true;   // EventSecondPartStart
    kd_.dsPhase = 4; kd_.dsWaveAt = nowMs + 8000; kd_.dsWaveStep = 0;
    dsDespawnObjects(179668, kPed[0], kPed[1], 30.0f);   // (the ritual circle)
    ekRespawnObject(179681, kPed[0], kPed[1], 10.0f, nowMs);   // (the portal)
    kd_.dsGobjAt = nowMs + 10000;
    return true;
}

void World::dsEnd(bool success, uint32_t nowMs) {
    dsDespawnObjects(179681, kPed[0], kPed[1], 80.0f);   // the fel fires (and the portal)
    if (success) ekObjectState(179668, 0, kPed[0], kPed[1], 30.0f);
    else {
        for (uint32_t e = 179669; e <= 179671; ++e) dsDespawnObjects(e, kPed[0], kPed[1], 30.0f);
        dsDespawnObjects(179668, kPed[0], kPed[1], 30.0f);
        for (uint32_t e : kNodes) dsDespawnObjects(e, kPed[0], kPed[1], 30.0f);
    }
    for (Entity& e : pool_)   // the imps and the guards: SAY_DEMON_DESPAWN, gone
        if (e.used && e.objType == 3 && (e.entry == 14482 || e.entry == 14483) && std::hypot(e.x - kPed[0], e.y - kPed[1]) < 30.0f) {
            if (e.alive()) aiSay(e, 9768, -1, nullptr);
            e.despawnMs = nowMs + 1;
        }
    if (success) kd_.dsPhase = 3;
    else { kd_.dsPhase = 0; for (bool& u : kd_.dsUp) u = false; }
}

void World::tickDreadsteed(uint32_t nowMs) {
    if (!player_ || !kd_.dsPhase) return;
    // J'eevee: round the circle, an object at each point, then away
    if (kd_.dsJeevee) {
        Entity* j = entity(kd_.dsJeevee);
        if (!j || !j->alive()) kd_.dsJeevee = 0;
        else if (nowMs >= kd_.dsJeeveeAt) {
            const uint32_t st = kd_.dsJeeveeStep;
            if (st < 4) {
                if (st < 3) aiSay(*j, 9702 + st, -1, nullptr);
                ++kd_.dsJeeveeStep;
                Brain& b = brain(*j, nowMs); b.idleMoving = true; b.idleX = kJeevee[st + 1][0]; b.idleY = kJeevee[st + 1][1];
                kd_.dsJeeveeAt = nowMs + 3000 + (uint32_t)kJeevee[st + 1][3];
                if (st == 3) aiSay(*j, 9706, -1, nullptr);
            } else { j->despawnMs = nowMs + 1; kd_.dsJeevee = 0; }
        }
    }
    // the nodes up: their auras on the ritual's player every 5 s
    if (nowMs >= kd_.dsAuraAt) {
        kd_.dsAuraAt = nowMs + 5000;
        for (int i = 0; i < 3; ++i)
            for (Entity& g : goPool_)
                if (g.used && g.entry == kNodes[i] && g.goState == 0) { castSpell(*player_, kNodeAura[i], player_->guid, nullptr, nowMs, true, 0); break; }
    }
    auto summonDemon = [&](uint32_t entry, float x, float y, float z) {
        if (Entity* c = summonCreature(entry, x, y, z, 0, 600000, nowMs)) {
            c->homeX = kPed[0]; c->homeY = kPed[1]; c->homeZ = kPed[2];
            Brain& b = brain(*c, nowMs); b.idleMoving = true; b.idleX = kPed[0]; b.idleY = kPed[1];
        }
    };
    auto imp = [&]() { const uint32_t i = rng_.below(18); summonDemon(14482, kd_.dsPts[i][0], kd_.dsPts[i][1], -28.0f); };
    auto guard = [&]() { const uint32_t i = rng_.below(18); summonDemon(14483, kd_.dsPts[i][0], kd_.dsPts[i][1], -28.0f); };
    // gobjNextStep
    if ((kd_.dsPhase == 1 || kd_.dsPhase == 2 || kd_.dsPhase == 4) && kd_.dsGobjAt && nowMs >= kd_.dsGobjAt) {
        if (kd_.dsPhase == 1) {
            static const int kOrder[3] = {2, 0, 1};   // the bell, the wheel, the candle
            static const uint32_t kNext[3] = {5000, 6000, 7000};
            if (kd_.dsGobjStep < 3) {
                const int n = kOrder[kd_.dsGobjStep];
                ekRespawnObject(kNodes[n], kPed[0], kPed[1], 30.0f, nowMs);
                ekObjectState(kNodes[n], 0, kPed[0], kPed[1], 30.0f);
                kd_.dsUp[n] = true;
                kd_.dsGobjAt = nowMs + kNext[kd_.dsGobjStep++];
            } else {   // phase 2 at once
                kd_.dsPhase = 2; kd_.dsGobjStep = 0; kd_.dsGobjAt = nowMs; kd_.dsWaveAt = nowMs; kd_.dsNodeAt += nowMs;
            }
        } else if (kd_.dsPhase == 2) {
            const uint32_t st = kd_.dsGobjStep;
            if (st == 0) {   // the fel fires, the circle
                for (int i = 1; i <= 18; ++i) {
                    const float a = (float)(i * 2 * M_PI / 18) + 0.2f;
                    summonObject(179681, kPed[0] + 56.7f * std::cos(a), kPed[1] + 56.7f * std::sin(a), -29.8f, 0, 480000, nowMs);
                }
                ekRespawnObject(179668, kPed[0], kPed[1], 30.0f, nowMs);
                ekObjectState(179668, 1, kPed[0], kPed[1], 30.0f);
                kd_.dsGobjAt = nowMs + 45000; ++kd_.dsGobjStep;
            } else if (st <= 9) {   // a glyph every 45 s
                const uint32_t i = st - 1;
                ekRespawnObject(179671 - (i % 3), kGlyph[i][0], kGlyph[i][1], 1.0f, nowMs);
                kd_.dsGobjAt = st == 9 ? nowMs : nowMs + 45000; ++kd_.dsGobjStep;
            } else {   // all nine: success once the three nodes are up (checked every 20 s)
                if (kd_.dsUp[0] && kd_.dsUp[1] && kd_.dsUp[2]) { dsEnd(true, nowMs); return; }
                kd_.dsGobjAt = nowMs + 20000;
            }
        } else {   // phase 4: the portal goes
            dsDespawnObjects(179681, kPed[0], kPed[1], 10.0f);
            kd_.dsGobjAt = 0;
        }
    }
    // WaveSpawn
    if ((kd_.dsPhase == 2 || kd_.dsPhase == 4) && kd_.dsWaveAt && nowMs >= kd_.dsWaveAt) {
        if (kd_.dsPhase == 2) {
            // the 23 waves after the first (imps I, guards G; the next wave's delay)
            static const char* kWaves[23] = {"IIG", "III", "IG", "III", "III", "IG", "II", "IIII", "G", "I", "I", "G", "III", "G", "I", "G", "I", "I", "IG", "IG", "I", "I", ""};
            static const uint32_t kDelay[23] = {11000, 9000, 10000, 28000, 20000, 8000, 19000, 12000, 20000, 23000, 5000, 25000, 28000, 39000, 4000,
                                                20000, 20000, 12000, 50000, 20000, 4000, 8000, 0};
            if (kd_.dsWaveStep == 0) {   // eighteen imps round the circle (the original's points: x, y keep the last offset)
                float x = kPed[0], y = kPed[1];
                for (int i = 1; i <= 18; ++i) {
                    const float a = (float)(i * 2 * M_PI / 18) + 0.2f;
                    x += 63.0f * std::cos(a); y += 63.0f * std::sin(a);
                    kd_.dsPts[i - 1][0] = x; kd_.dsPts[i - 1][1] = y;
                    summonDemon(14482, x, y, -28.0f);
                }
                kd_.dsWaveAt = nowMs + 60000; kd_.dsWaveStep = 1;
            } else if (kd_.dsWaveStep <= 23) {
                const uint32_t w = kd_.dsWaveStep - 1;
                for (const char* c = kWaves[w]; *c; ++c) { if (*c == 'I') imp(); else guard(); }
                kd_.dsWaveAt = kDelay[w] ? nowMs + kDelay[w] : 0;
                if (kDelay[w]) ++kd_.dsWaveStep;
            }
        } else {
            if (kd_.dsWaveStep == 0) {   // the horse
                summonCreature(14502, -39.0447f, 812.591f, -29.4525f, 1.39626f, 0, nowMs);
                kd_.dsWaveAt = nowMs + 10000; kd_.dsWaveStep = 1;
            } else if (kd_.dsWaveStep == 1) {   // Lord Hel'nurath (attackable 5 s later)
                if (Entity* h = summonCreature(14506, -39.5763f, 812.786f, -29.4525f, 2.26893f, 0, nowMs)) {
                    aiSay(*h, 9727, -1, nullptr);
                    kd_.dsJeeveeStep = 100; kd_.dsJeeveeAt = nowMs + 5000; kd_.dsJeevee = 0;
                    kd_.dsWaveAt = 0; kd_.dsWaveStep = 2;
                }
            }
        }
    }
    if (kd_.dsPhase == 4 && kd_.dsJeeveeStep == 100 && nowMs >= kd_.dsJeeveeAt) {   // (UNIT_FLAG_IMMUNE_TO_PLAYER off)
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.entry == 14506 && e.alive()) { e.unitFlags &= ~0x100u; emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0); }
        kd_.dsJeeveeStep = 101;
    }
    // BreakNode
    if (kd_.dsPhase == 2 && nowMs >= kd_.dsNodeAt) {
        int ok = 0; for (bool u : kd_.dsUp) ok += u;
        if (ok < 2) { dsEnd(false, nowMs); return; }
        uint32_t pick = rng_.below((uint32_t)ok), n = 0;
        int which = -1;
        for (int i = 0; i < 3; ++i) if (kd_.dsUp[i]) { if (n == pick) { which = i; break; } ++n; }
        if (ok == 3) which = (int)pick;   // (the original: with three up, the index itself)
        uint32_t next;
        if (kd_.dsNodeNb < 4) next = 35000 + rng_.below(10001);
        else if (kd_.dsNodeNb < 8) next = (kd_.dsNodeTrack > (int64_t)(7 - kd_.dsNodeNb) * 41000 + 71000 && rng_.below(2)) ? 70000 : 41000;
        else next = 41000;
        if (kd_.dsNodeNb < 8) kd_.dsNodeTrack -= next;
        kd_.dsNodeAt = nowMs + next;
        kd_.dsUp[which] = false;
        ekObjectState(kNodes[which], 1, kPed[0], kPed[1], 30.0f);
        ++kd_.dsNodeNb;
    }
}

void World::tickDireMaul(uint32_t nowMs) {
    tickDreadsteed(nowMs);
    if (!kd_.dmSorted && instData(1) != DONE && player_) {   // the crystals' rooms, once the player is in the west wing
        for (Entity& e : pool_) if (e.used && e.objType == 3 && (e.entry == 11483 || e.entry == 11480)) { kdSortCrystals(); break; }
    }
    // Immol'thar unselectable until the force field is down
    if (instData(1) != DONE)
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.entry == 11496 && !(e.unitFlags & 0x02000000u)) { e.unitFlags |= 0x02008000u; emit(SimEvent::UnitField, e.guid, 0, 46, e.unitFlags, 0, 0); }
    // Immol'thar dead: Prince Tortheldrin hostile (wherever he is when he comes into reach)
    if (instData(2) == DONE)
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.alive() && e.entry == 11486 && e.faction != 14) {
                e.unitFlags &= ~0x100u; emit(SimEvent::UnitField, e.guid, 0, 46, e.unitFlags, 0, 0);
                e.faction = 14; emit(SimEvent::UnitField, e.guid, 0, 35, 14, 0, 0);
            }
    // Alzzin evaded and whole again: Reset clears m_bSummoned, so the next pull under 45 % summons the minions again
    // (the crumbled wall stays open - TYPE_ALZZIN SPECIAL is not reset upstream either)
    if (kd_.dmAlzzinAdds)
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.alive() && e.entry == 11492 && !e.victim && e.maxHp && e.hp >= (int32_t)e.maxHp) kd_.dmAlzzinAdds = false;
    // Alzzin under 45 %: the wall crumbles, fifteen minions
    if (!kd_.dmAlzzinAdds)
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.alive() && e.entry == 11492 && e.victim && e.maxHp && e.hp < (int32_t)((uint64_t)e.maxHp * 45 / 100)) {
                kd_.dmAlzzinAdds = true;
                if (instData(11) != SPECIAL) setInstData(11, SPECIAL, nowMs);
                static const float kMin[15][4] = {{258.87f, -356.773f, -106.255f, 4.93928f}, {261.65f, -358.587f, -105.996f, 5.88176f}, {260.443f, -357.273f, -106.288f, 3.56047f},
                    {261.335f, -354.319f, -105.331f, 1.44862f}, {263.817f, -354.068f, -105.126f, 6.02139f}, {252.266f, -365.229f, -109.915f, 4.20624f},
                    {254.409f, -365.498f, -109.99f, 1.8675f}, {253.869f, -362.235f, -108.675f, 0.331613f}, {255.764f, -362.91f, -108.83f, 5.09636f},
                    {258.411f, -360.927f, -107.782f, 4.88692f}, {250.652f, -370.499f, -112.237f, 4.20624f}, {253.022f, -371.107f, -112.171f, 1.8675f},
                    {250.207f, -372.675f, -112.839f, 0.331613f}, {252.79f, -372.777f, -112.676f, 5.09636f}, {251.389f, -374.372f, -113.371f, 4.88692f}};
                Entity* v = entity(e.victim);
                for (const auto& m : kMin) if (Entity* a = summonCreature(11460, m[0], m[1], m[2], m[3], 20000, nowMs)) if (v) sendAt(*a, *v);
                break;
            }
    // ---- remainders 29 (D2): the Dire Maul boss rotations the extraction flattened.
    // The extracted spell lists merged every form's spells (Alzzin), kept one spell of five
    // (Tendris) and none at all (Cho'Rush, whose set is rolled per instance), so these ports
    // own the casts and strip the extracted copies at runtime (HANDPORTED_CASTS for the bundle).
    {
        auto strip = [&](Entity& e, std::initializer_list<uint32_t> spells) {
            Brain& b = brain(e, nowMs);
            b.spells.erase(std::remove_if(b.spells.begin(), b.spells.end(),
                                          [&](const Brain::Spell& sp) {
                                              return sp.e && std::find(spells.begin(), spells.end(), sp.e->spell) != spells.end();
                                          }),
                           b.spells.end());
        };
        auto ur = [&](uint32_t lo, uint32_t hi) { return nowMs + lo + (hi > lo ? rng_.below(hi - lo + 1) : 0); };
        constexpr uint32_t CF_AURA_NOT_PRESENT_ = 0x020;
        // Alzzin the Wildshaper: satyr / wolf / tree, a new form every 12-15 s, each form's
        // own spells only (boss_alzzin_the_wildshaper ChangeForm + the phase switch)
        if (Entity* a = nearestOfEntry(11492, player_->x, player_->y, 2000.0f)) {
            strip(*a, {22128, 22691, 22661, 10101, 22689, 19319, 7948, 22662});
            if (!a->victim && !a->threatCount) {
                if (kd_.alzOn) {   // Reset: satyr again, timers re-seed on the next pull
                    kd_.alzOn = false; kd_.alzPhase = 0;
                    removeAurasOf(*a, 22660, nowMs); removeAurasOf(*a, 22688, nowMs);
                    kd_.alzOocPhase = 0; kd_.alzOocAt = ur(30000, 45000); kd_.alzOocWalking = false;
                }
                if (kd_.alzPhase == 0 && !hasAura(*a, 22128) && nowMs >= kd_.alzT[0] &&
                    aiTryCast(*a, a, 22128, 0, 100, nowMs) == 0)
                    kd_.alzT[0] = ur(10000, 15000);   // Thorns up out of combat (Reset / AuraRemoved)
                // remainders 48: his out-of-combat walk (boss_alzzin_the_wildshaper m_uiOOCPhase /
                // m_uiOOCTimer + MovementInform) - every 30-45 s he walks to his channeling point,
                // faces 6.13 and channels Dark Channeling (21157) for 10-30 s, then walks back to
                // the other point and waits 30-45 s. He stood at his spawn doing nothing.
                {
                    static const float kOoc[2][3] = {{274.844f, -427.251f, -119.962f}, {262.298f, -445.57f, -119.962f}};
                    Brain& ab = brain(*a, nowMs);
                    if (!kd_.alzOocAt && !kd_.alzOocWalking) kd_.alzOocAt = ur(30000, 45000);   // Reset's seed
                    else if (kd_.alzOocWalking && !ab.idleMoving) {   // MovementInform(POINT_MOTION_TYPE, point)
                        kd_.alzOocWalking = false;
                        if (kd_.alzOocPhase == 1) {   // arrived at point 0: channel
                            a->o = 6.13f;
                            aiTryCast(*a, a, 21157, 0, 100, nowMs);   // SPELL_DARK_CHANNELING
                            kd_.alzOocAt = ur(10000, 30000);
                        } else kd_.alzOocAt = ur(30000, 45000);   // arrived back at point 1
                    } else if (!kd_.alzOocWalking && kd_.alzOocAt && nowMs >= kd_.alzOocAt) {
                        if (busyCasting(*a)) cancelSpellCast(*a, 35, nowMs);   // InterruptNonMeleeSpells(false)
                        ab.idleMoving = true;
                        ab.idleX = kOoc[kd_.alzOocPhase][0]; ab.idleY = kOoc[kd_.alzOocPhase][1];
                        ab.idleZ = kOoc[kd_.alzOocPhase][2]; ab.idleHasZ = true;
                        kd_.alzOocPhase ^= 1;
                        kd_.alzOocAt = 0;
                        kd_.alzOocWalking = true;
                    }
                }
            } else if (a->victim) {
                if (kd_.alzOocWalking) {   // the fight takes him off his walk
                    kd_.alzOocWalking = false; kd_.alzOocAt = 0;
                    brain(*a, nowMs).idleMoving = false;
                }
                if (!kd_.alzOn) {
                    kd_.alzOn = true; kd_.alzPhase = 0;
                    kd_.alzPhaseAt = ur(12000, 15000); kd_.alzEvadeAt = nowMs + 3000;
                    kd_.alzT[0] = ur(1000, 3000); kd_.alzT[1] = ur(5000, 10000); kd_.alzT[2] = ur(5000, 10000);
                    kd_.alzT[3] = ur(6000, 11000); kd_.alzT[4] = ur(3000, 7000); kd_.alzT[5] = ur(5000, 10000);
                    kd_.alzT[6] = ur(5000, 8000); kd_.alzT[7] = ur(2000, 5000);
                }
                Entity* v = entity(a->victim);
                if (nowMs >= kd_.alzEvadeAt) {   // the evade zone: 40 yd from his channeling point
                    kd_.alzEvadeAt = nowMs + 3000;
                    const float dx = a->x - 274.844f, dy = a->y + 427.251f, dz = a->z + 119.962f;
                    if (dx * dx + dy * dy + dz * dz > 40.0f * 40.0f) aiEnterEvade(*a, brain(*a, nowMs), nowMs);
                }
                if (kd_.alzOn && nowMs >= kd_.alzPhaseAt) {   // ChangeForm: one of the other two, 50/50
                    static const int kMask[3][2] = {{1, 2}, {0, 2}, {0, 1}};
                    kd_.alzPhase = kMask[kd_.alzPhase][rng_.below(2)];
                    kd_.alzPhaseAt = ur(12000, 15000);
                    if (kd_.alzPhase == 1) { aiTryCast(*a, a, 22660, 0, 100, nowMs); removeAurasOf(*a, 22688, nowMs); }
                    else if (kd_.alzPhase == 2) { aiTryCast(*a, a, 22688, 0, 100, nowMs); removeAurasOf(*a, 22660, nowMs); }
                    else { removeAurasOf(*a, 22660, nowMs); removeAurasOf(*a, 22688, nowMs); }
                }
                if (kd_.alzOn && v) {
                    if (kd_.alzPhase == 0) {
                        if (!hasAura(*a, 22128) && nowMs >= kd_.alzT[0] && aiTryCast(*a, a, 22128, 0, 100, nowMs) == 0)
                            kd_.alzT[0] = ur(10000, 15000);
                        if (nowMs >= kd_.alzT[7] && aiTryCast(*a, v, 22662, CF_AURA_NOT_PRESENT_, 100, nowMs) == 0)
                            kd_.alzT[7] = ur(8000, 10000);   // Wither
                        if (nowMs >= kd_.alzT[2]) {   // Enervate: a random mana-using player
                            Entity* t = nullptr;
                            std::vector<Entity*> mana;
                            if (player_->alive() && player_->powerType == 0) mana.push_back(player_);
                            for (Entity* b : bots_) if (b && b->alive() && b->powerType == 0) mana.push_back(b);
                            if (!mana.empty()) t = mana[rng_.below((uint32_t)mana.size())];
                            if (t && aiTryCast(*a, t, 22661, 0, 100, nowMs) == 0) kd_.alzT[2] = ur(12000, 15000);
                        }
                    } else if (kd_.alzPhase == 1) {
                        if (nowMs >= kd_.alzT[4] && aiTryCast(*a, v, 22689, CF_AURA_NOT_PRESENT_, 100, nowMs) == 0)
                            kd_.alzT[4] = ur(8000, 10000);   // Mangle
                        if (nowMs >= kd_.alzT[5] && aiTryCast(*a, v, 19319, 0, 100, nowMs) == 0)
                            kd_.alzT[5] = ur(8000, 15000);   // Vicious Bite
                    } else {
                        if (nowMs >= kd_.alzT[3] && aiTryCast(*a, v, 10101, 0, 100, nowMs) == 0)
                            kd_.alzT[3] = ur(16000, 20000);   // Knock Away
                        if (nowMs >= kd_.alzT[1] && aiTryCast(*a, v, 22691, 0, 100, nowMs) == 0)
                            kd_.alzT[1] = ur(16000, 20000);   // Disarm
                        if (nowMs >= kd_.alzT[6] && a->maxHp && a->hp < (int32_t)(a->maxHp / 2) &&
                            aiTryCast(*a, a, 7948, CF_AURA_NOT_PRESENT_, 100, nowMs) == 0)
                            kd_.alzT[6] = ur(10000, 15000);   // Wild Regeneration, under 50 % only
                    }
                }
            }
        }
        // Tendris Warpwood: Trample / Uppercut / Grasping Vines on the script's timers,
        // Enrage under 30 %, the protectors called (1.10), and a victim who keeps his
        // distance is pulled in front of him and entangled (boss_tendris_warpwood)
        if (Entity* t = nearestOfEntry(11489, player_->x, player_->y, 2000.0f)) {
            strip(*t, {5568, 22916, 22924, 22994});   // remainders 50: the DB list double-ran Trample/Uppercut/Vines beside the hand timers
            if (!t->victim && !t->threatCount) { kd_.tenOn = false; kd_.tenProtectors = false; }
            else if (t->victim) {
                if (!kd_.tenOn) {
                    kd_.tenOn = true;
                    kd_.tenTrampleAt = ur(5000, 9000); kd_.tenUpperAt = ur(2000, 4000);
                    kd_.tenVinesAt = ur(9000, 12000); kd_.tenInvokeAt = nowMs;   // m_uiInvocation_Timer = 0
                }
                kd_.tenProtectors = true;   // Aggro: any Ironbark Protector still alive joins
                for (Entity& e : pool_)   // (SetInCombatWithZone; repeated so one that loads mid-fight joins too)
                    if (e.used && e.objType == 3 && e.alive() && e.entry == 11459 && !e.victim)
                        if (Entity* rv = raidVictim()) sendAt(e, *rv);
                Entity* v = entity(t->victim);
                if (nowMs >= kd_.tenTrampleAt) { aiTryCast(*t, t, 5568, 0, 100, nowMs); kd_.tenTrampleAt = ur(9000, 14000); }
                if (v && nowMs >= kd_.tenUpperAt) { aiTryCast(*t, v, 22916, 0, 100, nowMs); kd_.tenUpperAt = ur(12000, 15000); }
                if (nowMs >= kd_.tenVinesAt) { aiTryCast(*t, t, 22924, 0, 100, nowMs); kd_.tenVinesAt = ur(17000, 22000); }
                if (t->maxHp && t->hp * 10 < (int32_t)t->maxHp * 3 && !hasAura(*t, 8269))
                    castSpell(*t, 8269, t->guid, nullptr, nowMs, true, 0);   // Enrage under 30 %
                if (v && nowMs >= kd_.tenInvokeAt && std::hypot(v->x - t->x, v->y - t->y) > 7.0f) {
                    kd_.tenInvokeAt = ur(10000, 15000);
                    if (v == player_) teleport_ = Teleport{inst_.map, t->x, t->y, t->z + 1.0f, v->o, true};
                    else setPosition(*v, t->x, t->y, t->z + 1.0f, v->o);
                    aiTryCast(*t, v, 22994, 0, 100, nowMs);   // Enchevetrement
                }
            }
        }
        // King Gordok + Cho'Rush the Observer: the King cannot be split from his observer
        // (1.9.3 link check both ways, every 2.5 s), Sunder Armor rests at five stacks,
        // Berserker Charge picks a player who is not his victim, and Cho'Rush fights as
        // the mage / shaman / priest his rolled equipment set says (boss_gordok_king)
        Entity* king = nearestOfEntry(11501, player_->x, player_->y, 2000.0f);
        Entity* cho = nearestOfEntry(14324, player_->x, player_->y, 2000.0f);
        if (king) {
            strip(*king, {16727, 15708, 15572, 22886});
            if (!king->victim && !king->threatCount) kd_.gorOn = false;
            else if (king->victim) {
                if (!kd_.gorOn) {
                    kd_.gorOn = true; kd_.gorLinkAt = nowMs + 2500;
                    kd_.gorT[0] = ur(4000, 8000); kd_.gorT[1] = ur(15000, 25000);
                    kd_.gorT[2] = ur(7000, 8000); kd_.gorT[3] = ur(9000, 12000);
                }
                Entity* v = entity(king->victim);
                if (v && nowMs >= kd_.gorT[0]) {   // Sunder Armor: at five stacks he rests 15-25 s
                    aiTryCast(*king, v, 15572, 0, 100, nowMs);
                    uint8_t stacks = 0;
                    hasAuraNamed(*v, "Sunder Armor", 0, &stacks);
                    kd_.gorT[0] = stacks >= 5 ? ur(15000, 25000) : ur(5000, 15000);
                }
                if (v && nowMs >= kd_.gorT[1] && aiTryCast(*king, v, 15708, 0, 100, nowMs) == 0)
                    kd_.gorT[1] = ur(12000, 20000);   // Mortal Strike
                if (nowMs >= kd_.gorT[2] && aiTryCast(*king, king, 16727, 0, 100, nowMs) == 0)
                    kd_.gorT[2] = ur(20000, 30000);   // War Stomp
                if (nowMs >= kd_.gorT[3]) {   // Berserker Charge: a random player, not the victim
                    std::vector<Entity*> who;
                    if (player_->alive() && player_->guid != king->victim) who.push_back(player_);
                    for (Entity* b : bots_) if (b && b->alive() && b->guid != king->victim) who.push_back(b);
                    if (!who.empty() && aiTryCast(*king, who[rng_.below((uint32_t)who.size())], 22886, 0, 100, nowMs) == 0)
                        kd_.gorT[3] = ur(25000, 30000);
                }
                if (nowMs >= kd_.gorLinkAt) {
                    kd_.gorLinkAt = nowMs + 2500;
                    if (cho && cho->faction != 35 && !cho->victim && !brain(*cho, nowMs).inCombat)
                        if (Entity* kv = entity(king->victim)) sendAt(*cho, *kv);
                }
            }
        }
        if (cho && cho->faction != 35) {
            if (!instData(9)) instData_[inst_.map][9] = 1 + rng_.below(3);   // TYPE_CHORUSH_EQUIPMENT, rolled once
            if (!kd_.choEquipped) {   // LoadEquipment(12072 mage / 12071 shaman / 12070 priest)
                kd_.choEquipped = true;
                loadEquipment(*cho, instData(9) == 1 ? 12072 : instData(9) == 2 ? 12071 : 12070);
                sendVirtualItems(*cho);
            }
            if (!cho->victim && !cho->threatCount) {
                kd_.choOn = false; kd_.choMelee = true;
                Brain& cb = brain(*cho, nowMs); cb.combatMovement = true; cb.meleeAttack = true;
            } else if (cho->victim) {
                if (!kd_.choOn) {
                    kd_.choOn = true; kd_.choMelee = true; kd_.choLinkAt = nowMs + 2500;
                    for (uint32_t& at : kd_.choT) at = ur(1000, 2000);
                }
                Entity* v = entity(cho->victim);
                Brain& cb = brain(*cho, nowMs);
                const float dist = v ? std::hypot(v->x - cho->x, v->y - cho->y) : 0;
                const bool manaLow = cho->maxPower && cho->power * 20 < (int32_t)cho->maxPower;   // under 5 %
                if (v && !kd_.choMelee && (dist < 5.0f || dist > 30.0f || !lineOfSight(*cho, *v) || manaLow)) {
                    kd_.choMelee = true; cb.combatMovement = true; cb.meleeAttack = true;
                } else if (v && kd_.choMelee && dist >= 5.0f && dist <= 30.0f && lineOfSight(*cho, *v) && !manaLow) {
                    kd_.choMelee = false; cb.combatMovement = false; cb.meleeAttack = false;
                }
                auto meleeNear = [&](float r) {
                    for (Entity& e : pool_)
                        if (e.used && e.objType == 3 && e.alive() && e.victim == cho->guid &&
                            std::hypot(e.x - cho->x, e.y - cho->y) <= r) return true;
                    return false;
                };
                auto lowestFriendly = [&](float r, int32_t missing) -> Entity* {
                    Entity* best = nullptr; int32_t worst = missing;
                    for (Entity& e : pool_) {
                        if (!e.used || e.objType != 3 || !e.alive() || (e.entry != 11501 && e.guid != cho->guid)) continue;
                        if (std::hypot(e.x - cho->x, e.y - cho->y) > r) continue;
                        const int32_t miss = (int32_t)e.maxHp - e.hp;
                        if (miss > worst) { worst = miss; best = &e; }
                    }
                    return best;
                };
                if (v) {
                    const uint32_t set = instData(9);
                    if (set == 1) {   // mage: Fireball, Arcane Explosion, Frost Nova, Bloodlust
                        if (nowMs >= kd_.choT[0] && aiTryCast(*cho, v, 17290, 0, 100, nowMs) == 0)
                            kd_.choT[0] = kd_.choMelee ? ur(7000, 10000) : ur(3000, 4000);
                        if (nowMs >= kd_.choT[1] && meleeNear(8.0f) && aiTryCast(*cho, cho, 13745, 0, 100, nowMs) == 0)
                            kd_.choT[1] = kd_.choMelee ? ur(9000, 13000) : ur(15000, 25000);
                        if (nowMs >= kd_.choT[2] && meleeNear(8.0f) && aiTryCast(*cho, cho, 15331, 0, 100, nowMs) == 0)
                            kd_.choT[2] = ur(20000, 30000);
                        if (nowMs >= kd_.choT[3]) {
                            Entity* t = hasAura(*cho, 16170) ? nullptr : cho;
                            if (king && !hasAura(*king, 16170) && rng_.below(2)) t = king;
                            if (t && aiTryCast(*cho, t, 16170, 0, 100, nowMs) == 0) kd_.choT[3] = ur(10000, 20000);
                        }
                    } else if (set == 2) {   // shaman: Lightning Bolt, Chain Lightning, Earthgrab, Healing Wave
                        if (nowMs >= kd_.choT[0] && aiTryCast(*cho, v, 15234, 0, 100, nowMs) == 0)
                            kd_.choT[0] = kd_.choMelee ? ur(7000, 10000) : ur(3000, 4000);
                        if (nowMs >= kd_.choT[1] && aiTryCast(*cho, v, 15305, 0, 100, nowMs) == 0)
                            kd_.choT[1] = ur(15000, 25000);
                        if (nowMs >= kd_.choT[2] && meleeNear(6.0f) && aiTryCast(*cho, cho, 8376, 0, 100, nowMs) == 0)
                            kd_.choT[2] = ur(20000, 30000);
                        if (nowMs >= kd_.choT[3]) {
                            Entity* t = lowestFriendly(40.0f, 15000);
                            if (!t && cho->maxHp && cho->hp * 2 < (int32_t)cho->maxHp) t = cho;
                            if (t && aiTryCast(*cho, t, 15982, 0, 100, nowMs) == 0) kd_.choT[3] = ur(10000, 15000);
                        }
                    } else {   // priest: Mind Blast, Power Word: Shield, Psychic Scream, Heal
                        if (nowMs >= kd_.choT[0] && aiTryCast(*cho, v, 17194, 0, 100, nowMs) == 0)
                            kd_.choT[0] = kd_.choMelee ? ur(7000, 10000) : ur(2000, 3000);
                        if (nowMs >= kd_.choT[1]) {
                            if (Entity* t = lowestFriendly(40.0f, 0))
                                if (aiTryCast(*cho, t, 17139, 0, 100, nowMs) == 0) kd_.choT[1] = ur(17000, 22000);
                        }
                        if (nowMs >= kd_.choT[2] && meleeNear(8.0f) && aiTryCast(*cho, cho, 22884, 0, 100, nowMs) == 0)
                            kd_.choT[2] = ur(15000, 20000);
                        if (nowMs >= kd_.choT[3]) {
                            Entity* t = lowestFriendly(40.0f, 15000);
                            if (!t && cho->maxHp && cho->hp * 2 < (int32_t)cho->maxHp) t = cho;
                            if (t && aiTryCast(*cho, t, 22883, 0, 100, nowMs) == 0) kd_.choT[3] = ur(10000, 15000);
                        }
                    }
                }
                if (nowMs >= kd_.choLinkAt) {
                    kd_.choLinkAt = nowMs + 2500;
                    if (king && !king->victim && !brain(*king, nowMs).inCombat)
                        if (Entity* cv = entity(cho->victim)) sendAt(*king, *cv);
                }
            }
        }
    }
    // Magister Kalendris (boss_magister_kalendris, remainders 31): Shadow Word: Pain
    // only when absent, Mind Flay, Mind Blast repeating 2-3 s at range and 7-10 s in
    // melee (the extracted repeat was ten minutes), Dominate Mind on a random player
    // who is not his victim, and the melee/range stance; Shadowform under 50 % already
    // rides the extracted health event. The extracted copies are stripped.
    if (Entity* k = nearestOfEntry(11487, player_->x, player_->y, 2000.0f)) {
        for (uint32_t sp : {17146u, 22919u, 17287u, 7645u}) kdStripExtracted(*k, sp, nowMs);
        Brain& kb = brain(*k, nowMs);
        if (!k->victim && !k->threatCount) {
            kd_.kalOn = false; kd_.kalMelee = true;
            kb.combatMovement = true; kb.meleeAttack = true;
        } else if (k->victim) {
            auto ur = [&](uint32_t lo, uint32_t hi) { return nowMs + lo + rng_.below(hi - lo + 1); };
            if (!kd_.kalOn) {
                kd_.kalOn = true; kd_.kalMelee = true;
                kd_.kalT[0] = ur(5000, 10000); kd_.kalT[1] = ur(10000, 20000);
                kd_.kalT[2] = nowMs; kd_.kalT[3] = ur(20000, 30000);
            }
            Entity* v = entity(k->victim);
            const float dist = v ? std::hypot(v->x - k->x, v->y - k->y) : 0;
            const bool manaLow = k->maxPower && k->power * 20 < (int32_t)k->maxPower;   // under 5 %
            if (v && !kd_.kalMelee && (dist < 5.0f || dist > 30.0f || !lineOfSight(*k, *v) || manaLow)) {
                kd_.kalMelee = true; kb.combatMovement = true; kb.meleeAttack = true;
            } else if (v && kd_.kalMelee && dist >= 5.0f && dist <= 30.0f && lineOfSight(*k, *v) && !manaLow) {
                kd_.kalMelee = false; kb.combatMovement = false; kb.meleeAttack = false;
            }
            if (v) {
                constexpr uint32_t CF_AURA_NOT_PRESENT_ = 0x020;
                if (nowMs >= kd_.kalT[0] && aiTryCast(*k, v, 17146, CF_AURA_NOT_PRESENT_, 100, nowMs) == 0)
                    kd_.kalT[0] = ur(9000, 11000);   // Shadow Word: Pain
                if (nowMs >= kd_.kalT[1] && aiTryCast(*k, v, 22919, 0, 100, nowMs) == 0)
                    kd_.kalT[1] = ur(18000, 23000);   // Mind Flay
                if (nowMs >= kd_.kalT[2] && aiTryCast(*k, v, 17287, 0, 100, nowMs) == 0)
                    kd_.kalT[2] = kd_.kalMelee ? ur(7000, 10000) : ur(2000, 3000);   // Mind Blast
                if (nowMs >= kd_.kalT[3]) {   // Dominate Mind: a random player, not his victim
                    std::vector<Entity*> who;
                    if (player_->alive() && player_->guid != k->victim) who.push_back(player_);
                    for (Entity* b : bots_) if (b && b->alive() && b->guid != k->victim) who.push_back(b);
                    if (!who.empty() && aiTryCast(*k, who[rng_.below((uint32_t)who.size())], 7645, 0, 100, nowMs) == 0)
                        kd_.kalT[3] = ur(25000, 35000);
                }
            }
        }
    }
    // Ferra (boss_ferra, remainders 50): her Charge/Maul timers already ride the
    // extracted list on the script's values; what was missing is the aggro rule -
    // a targetable player within 80 yd in line of sight (and not more than 10 yd
    // below her: "don't aggro people through the floor") is attacked, and she
    // never calls for assistance (Reset: SetNoCallAssistance). Illyanna and the
    // other DB-driven DM bosses (Hydrospawn, Lethtendris/Pimgib, Tsu'zee,
    // Pusillin) have no upstream C++ - their EventAI/spell lists are in the
    // shipped pack and run generically, verified in the remainders 50 test.
    if (Entity* f = nearestOfEntry(14308, player_->x, player_->y, 2000.0f)) {
        if (!f->victim && !f->threatCount) {
            brain(*f, nowMs).noCallAssist = true;
            if (player_->alive() && !(player_->unitFlags & 0x02000000u) &&
                std::hypot(player_->x - f->x, player_->y - f->y) <= 80.0f &&
                f->z - player_->z < 10.0f && lineOfSight(*f, *player_))
                sendAt(*f, *player_);
        }
    }
    // Zevrim Thornhoof (boss_zevrim): Intense Pain already rides the extracted list on the
    // script's timers; Sacrifice picks a random attacker (no totems) and is never cast on a
    // pet - a pet pick does not rearm the timer, he re-rolls next tick. The extracted copy
    // could sacrifice the pet, so the pick is hand-done here
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 11490) continue;
        kdStripExtracted(e, 22651, nowMs);
        if (e.victim && !busyCasting(e)) {
            if (!kd_.zevSacAt) kd_.zevSacAt = nowMs + 9000 + rng_.below(3001);   // urand(9000, 12000)
            else if (nowMs >= kd_.zevSacAt) {
                std::vector<Entity*> cand;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive() && t->petKind != 3 && t->creatureType != 11)
                        cand.push_back(t);
                if (!cand.empty()) {
                    Entity* t = cand[rng_.below((uint32_t)cand.size())];
                    if (t->petKind != 1) {   // !pTarget->IsPet(): only a landed pick rearms
                        castSpell(e, 22651, t->guid, nullptr, nowMs, false, 0);
                        kd_.zevSacAt = nowMs + 15000 + rng_.below(3001);   // urand(15000, 18000)
                    }
                }
            }
        } else if (!e.victim && !e.threatCount) kd_.zevSacAt = 0;   // Reset
        break;
    }
    // Immol'thar (boss_immol_thar): only his Enrage was extracted; Trample, Infected Bite,
    // the Eye summon and the Portal teleport were missing entirely. Timers are the script's;
    // a wipe removes his Eyes (RemoveGuardians) and re-seeds. The 25681 spell-go visual is
    // not in the shipped pack (exporter wanted set now carries it for the bundle rebuild)
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 11496) continue;
        kdStripExtracted(e, 8269, nowMs);
        if (e.victim && !busyCasting(e)) {
            if (!kd_.immTrampleAt) {   // Reset's seeds, on the pull
                kd_.immTrampleAt = nowMs + 5000 + rng_.below(4001);
                kd_.immBiteAt = nowMs + 2000 + rng_.below(2001);
                kd_.immEyeAt = nowMs + 7000 + rng_.below(5001);
                kd_.immPortalAt = nowMs + 10000 + rng_.below(4001);
                kd_.immEnrageAt = nowMs + 50000;
            }
            if (nowMs >= kd_.immTrampleAt) {
                castSpell(e, 5568, e.guid, nullptr, nowMs, false, 0);
                kd_.immTrampleAt = nowMs + 9000 + rng_.below(5001);
            }
            if (nowMs >= kd_.immBiteAt) {
                if (Entity* v = entity(e.victim)) castSpell(e, 16128, v->guid, nullptr, nowMs, false, 0);
                kd_.immBiteAt = nowMs + 8000 + rng_.below(4001);
            }
            if (nowMs >= kd_.immEyeAt) {
                if (Entity* eye = summonCreature(14396, e.x, e.y, e.z, e.o, 0, nowMs)) {
                    kd_.immEyes.push_back(eye->guid);
                    if (Entity* v = entity(e.victim)) sendAt(*eye, *v);
                }
                kd_.immEyeAt = nowMs + 15000 + rng_.below(7001);
            }
            if (nowMs >= kd_.immPortalAt) {
                std::vector<Entity*> cand;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive()) cand.push_back(t);
                if (!cand.empty()) {
                    Entity* t = cand[rng_.below((uint32_t)cand.size())];
                    const float o = t->o;
                    setPosition(*t, e.x, e.y, e.z + 1.0f, o);   // NearTeleportTo in front of him
                    if (t->self) { profiles_[0].x = t->x; profiles_[0].y = t->y; profiles_[0].z = t->z; profiles_[0].o = o; }
                    emit(SimEvent::Message, t->guid, e.guid, 22950, 0, 0, 0xFD);   // (put there)
                    for (int i = 0; i < e.threatCount; ++i)
                        if (e.threat[i].who == t->guid) e.threat[i].value = e.threat[i].temp = 0;   // modifyThreatPercent(-100)
                }
                kd_.immPortalAt = nowMs + 17000 + rng_.below(7001);
            }
            if (nowMs >= kd_.immEnrageAt && !hasAura(e, 8269))
                castSpell(e, 8269, e.guid, nullptr, nowMs, true, 0);   // (triggered; the timer stays spent)
        } else if (!e.victim && !e.threatCount && kd_.immTrampleAt) {
            kd_.immTrampleAt = kd_.immBiteAt = kd_.immEyeAt = kd_.immPortalAt = kd_.immEnrageAt = 0;
            for (uint64_t g : kd_.immEyes) if (Entity* eye = entity(g)) eye->despawnMs = nowMs + 1;
            kd_.immEyes.clear();
            removeAurasOf(e, 8269, nowMs);
        }
        break;
    }
    // Prince Tortheldrin (boss_prince_tortheldrin, remainders 30 D2): his rotation was
    // unported - Summon, Whirlwind only with a melee attacker in 7 yd, Arcane Blast
    // wiping his threat, Counterspell only at a mana user mid-cast, Thrash kept up.
    // Timers rearm only on CAST_OK (the script's rule)
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 11486) continue;
        kdStripExtracted(e, 22920, nowMs);
        kdStripExtracted(e, 20537, nowMs);
        kdStripExtracted(e, 22995, nowMs);
        kdStripExtracted(e, 8876, nowMs);
        kdStripExtracted(e, 15589, nowMs);
        if (e.victim) {
            if (!kd_.tortBlastAt) {   // Reset's seeds, on the pull
                kd_.tortBlastAt = nowMs + 15000 + rng_.below(5001);
                kd_.tortCounterAt = nowMs + 10000 + rng_.below(10001);
                kd_.tortSummonAt = nowMs + rng_.below(3001);
                kd_.tortWhirlAt = nowMs + 14000 + rng_.below(8001);
            }
            if (!hasAuraFrom(e, 8876)) castSpell(e, 8876, e.guid, nullptr, nowMs, true, 0);   // Thrash (CF_TRIGGERED | CF_AURA_NOT_PRESENT)
            Entity* v = entity(e.victim);
            if (v && nowMs >= kd_.tortSummonAt && aiTryCast(e, v, 22995, 0, 100, nowMs) == 0)
                kd_.tortSummonAt = nowMs + 13000 + rng_.below(7001);
            if (nowMs >= kd_.tortWhirlAt) {
                bool melee = false;
                for (int i = 0; i < e.threatCount && !melee; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive() && std::hypot(t->x - e.x, t->y - e.y) <= 7.0f) melee = true;
                if (melee && aiTryCast(e, &e, 15589, 0, 100, nowMs) == 0)
                    kd_.tortWhirlAt = nowMs + 10000 + rng_.below(10001);
            }
            if (v && nowMs >= kd_.tortBlastAt && aiTryCast(e, v, 22920, 0, 100, nowMs) == 0) {
                e.threatCount = 0;   // DoResetThreat
                kd_.tortBlastAt = nowMs + 10000 + rng_.below(5001);
            }
            if (nowMs >= kd_.tortCounterAt) {
                std::vector<Entity*> cand;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive() && (t->self || t->bot) && t->powerType == 0) cand.push_back(t);
                if (!cand.empty()) {
                    Entity* t = cand[rng_.below((uint32_t)cand.size())];
                    if (busyCasting(*t) && aiTryCast(e, t, 20537, 0, 100, nowMs) == 0)
                        kd_.tortCounterAt = nowMs + 25000 + rng_.below(5001);
                }
            }
        } else if (!e.threatCount) kd_.tortBlastAt = kd_.tortCounterAt = kd_.tortSummonAt = kd_.tortWhirlAt = 0;   // Reset
        break;
    }
    // remainders 49 (D2): Dire Maul's scripted trash. The west wing's arcane trio and the
    // north's Gordok Brute run C++ scripts upstream (instance_dire_maul.cpp), but the pack
    // gave the Mana Remnant no spells at all (the extractor filed his under the instance
    // script's name), the Residual Monstrosity a database list on the wrong timers, and the
    // Brute only his Pummel - so the rotations are hand-run here and the database copies
    // stripped. What already matched: the trio's arcane immunity (the template mask), the
    // Arcane Aberration's Arcane Bolt timers, and the Residual's death summon (its EventAI
    // death event casts Summon Mana Bursts, as JustDied does).
    {
        auto ur = [&](uint32_t lo, uint32_t hi) { return nowMs + lo + (hi > lo ? rng_.below(hi - lo + 1) : 0); };
        auto state = [&](Entity& e) -> KDungeon::DmTrash& {
            for (auto& s : kd_.dmTrash) if (s.guid == e.guid) return s;
            kd_.dmTrash.push_back(KDungeon::DmTrash());
            kd_.dmTrash.back().guid = e.guid;
            return kd_.dmTrash.back();
        };
        for (Entity& e : pool_) {
            if (!e.used || e.objType != 3 || !e.alive()) continue;
            if (e.entry != 11483 && e.entry != 11480 && e.entry != 11484 && e.entry != 11441) continue;
            if (e.entry == 11484) { kdStripExtracted(e, 15230, nowMs); kdStripExtracted(e, 22940, nowMs); }
            if (e.entry == 11441) kdStripExtracted(e, 15615, nowMs);
            KDungeon::DmTrash& s = state(e);
            Entity* v = e.victim ? entity(e.victim) : nullptr;
            if (!e.victim && !e.threatCount) {   // Reset
                if (s.on && e.entry == 11441 && data_) {   // his club back in hand
                    auto it = data_->creatureEquipment.find(e.entry);
                    loadEquipment(e, it == data_->creatureEquipment.end() ? 0 : it->second);
                    sendVirtualItems(e);
                }
                s.on = false; s.done = false; s.prevHp = -1;
                if (e.entry == 11484) {   // UpdateFormationSpeed: keep station in the patrol
                    float before = 45.0f, behind = 45.0f;
                    for (Entity& o : pool_) {
                        if (!o.used || o.objType != 3 || !o.alive() || o.entry != 11484 || o.guid == e.guid) continue;
                        const float d = std::hypot(o.x - e.x, o.y - e.y);
                        if (d > 45.0f) continue;
                        const float arc = std::fabs(std::atan2(o.y - e.y, o.x - e.x) - e.o);
                        const bool inFront = arc < 1.5708f || arc > 4.7124f;   // HasInArc
                        if (inFront) behind = std::min(behind, d); else before = std::min(before, d);
                    }
                    brain(e, nowMs).walkRate = (before > 36.0f && behind < 32.0f) ? 2.20f
                                               : (before < 32.0f && behind > 36.0f) ? 1.00f : 1.79f;
                }
                continue;
            }
            if (!v || busyCasting(e)) continue;   // IsNonMeleeSpellCasted: the timers wait
            if (!s.on) {   // Reset's seeds, on the pull (the timers only run in combat)
                s.on = true; s.done = false; s.prevHp = e.hp;
                if (e.entry == 11483) { s.t[0] = ur(12000, 23000); s.t[1] = ur(2000, 6000); }        // Blink, Chain Lightning
                else if (e.entry == 11484) { s.t[0] = ur(0, 400); s.t[1] = ur(1000, 2500); }          // Arcane Bolt, Arcane Blast
                else if (e.entry == 11441) { s.t[0] = nowMs + 2000; s.t[1] = nowMs; s.t[2] = nowMs + 6000; s.t[3] = nowMs + 5000; }   // Backhand, Uppercut, Bruising Blow, Pummel
            }
            if (e.entry == 11483) {   // npc_reste_mana: Blink first, one cast a tick, timers rearm landed or not
                if (nowMs >= s.t[0]) { aiTryCast(e, v, 14514, 0, 100, nowMs); s.t[0] = nowMs + 6000; }
                else if (nowMs >= s.t[1]) { aiTryCast(e, v, 15659, 0, 100, nowMs); s.t[1] = nowMs + 6000; }
            } else if (e.entry == 11480) {   // npc_arcane_aberration: Mana Burn once, on a hit taken at 5 % or under
                if (!s.done && e.maxHp && s.prevHp >= 0 && e.hp < s.prevHp &&
                    (int64_t)s.prevHp * 20 <= (int64_t)e.maxHp) {
                    aiTryCast(e, &e, 22936, 0, 100, nowMs);
                    s.done = true;
                }
                s.prevHp = e.hp;
            } else if (e.entry == 11484) {   // npc_residual_montruosity
                if (nowMs >= s.t[0]) { aiTryCast(e, v, 13748, 0, 100, nowMs); s.t[0] = ur(2400, 3800); }
                else if (nowMs >= s.t[1]) { aiTryCast(e, &e, 22940, 0, 100, nowMs); s.t[1] = ur(3800, 5200); }
            } else {   // npc_gordok_brute: Bruising Blow / Pummel above 30 %, Enrage and Backhand under it
                const bool above30 = e.maxHp && (int64_t)e.hp * 10 > (int64_t)e.maxHp * 3;
                const bool below30 = e.maxHp && (int64_t)e.hp * 10 < (int64_t)e.maxHp * 3;   // enrage/Backhand are strict < 30 % upstream
                if (above30 && nowMs >= s.t[2] && aiTryCast(e, v, 22572, 0, 100, nowMs) == 0) s.t[2] = ur(3000, 8000);
                if (above30 && nowMs >= s.t[3] && busyCasting(*v) && aiTryCast(e, v, 15615, 0, 100, nowMs) == 0) s.t[3] = ur(8000, 10000);
                if (below30 && !s.done) {   // puts his club away and swings wildly (the literal emote has no broadcast text)
                    s.done = true;
                    loadEquipment(e, 0);
                    sendVirtualItems(e);
                    aiTryCast(e, &e, 15716, 0, 100, nowMs);
                }
                if (below30 && s.done && nowMs >= s.t[0] && aiTryCast(e, v, 6253, 0, 100, nowMs) == 0) s.t[0] = ur(5000, 9000);
                if (nowMs >= s.t[1] && aiTryCast(e, v, 18072, 0, 100, nowMs) == 0) s.t[1] = ur(6000, 10000);
            }
        }
    }
    // Captain Kromcrush (boss_kromcrush, remainders 47): Mortal Cleave and
    // Intimidating Shout on the script's timers, Retaliation once under 25 %,
    // and under 50 % he calls two Gordok Reavers from the nearer muster point.
    // The extracted copies are stripped; his aggro line is the script's.
    if (Entity* k = nearestOfEntry(14325, player_->x, player_->y, 2000.0f)) {
        for (uint32_t sp : {22859u, 19134u, 22857u}) kdStripExtracted(*k, sp, nowMs);
        if (kd_.kromRunPoint >= 0) {   // remainders 53: the run to Fengus (MovementInform points)
            static const float kRun[6][3] = {{501.971f, 482.321f, 29.463f}, {536.947f, 535.784f, 27.917f},
                                             {533.410f, 591.445f, -4.755f}, {538.760f, 540.026f, -25.403f},
                                             {386.963f, 515.853f, -12.788f}, {383.887f, 258.610f, 11.440f}};
            k->victim = k->target = 0; k->threatCount = 0;
            Brain& b = brain(*k, nowMs);
            if (!b.idleMoving) {
                if (++kd_.kromRunPoint >= 6) {   // arrived: his line, selectable again, home is here
                    kd_.kromRunPoint = -1;
                    aiSay(*k, 9424, -1, nullptr);   // SAY_FIND_FURGUS
                    k->unitFlags &= ~0x02000002u; emit(SimEvent::UnitField, k->guid, 0, 46, (int32_t)k->unitFlags, 0, 0);
                    k->homeX = kRun[5][0]; k->homeY = kRun[5][1]; k->homeZ = kRun[5][2];
                } else {
                    const float* pt = kRun[kd_.kromRunPoint];
                    b.idleMoving = true; b.idleX = pt[0]; b.idleY = pt[1];
                    k->homeX = pt[0]; k->homeY = pt[1]; k->homeZ = pt[2];
                }
            }
        }
        if (!k->victim && !k->threatCount) kd_.kromOn = false;
        else if (k->victim) {
            auto ur = [&](uint32_t lo, uint32_t hi) { return nowMs + lo + rng_.below(hi - lo + 1); };
            if (!kd_.kromOn) {
                kd_.kromOn = true; kd_.kromRetal = false; kd_.kromReavers = false;
                kd_.kromT[0] = ur(7000, 13000); kd_.kromT[1] = nowMs + 10000;
                if (Entity* v = entity(k->victim)) aiSay(*k, 9418, -1, v);   // SAY_AGGRO
            }
            Entity* v = entity(k->victim);
            if (v && nowMs >= kd_.kromT[0] && aiTryCast(*k, v, 22859, 0, 100, nowMs) == 0)
                kd_.kromT[0] = ur(15000, 20000);   // Mortal Cleave
            if (v && nowMs >= kd_.kromT[1] && aiTryCast(*k, v, 19134, 0, 100, nowMs) == 0)
                kd_.kromT[1] = ur(30000, 35000);   // Intimidating Shout
            if (!kd_.kromRetal && k->maxHp && k->hp * 4 < (int32_t)k->maxHp) {
                aiTryCast(*k, k, 22857, 0, 100, nowMs);   // Retaliation
                aiSay(*k, 9477, -1, nullptr);   // EMOTE_RETALIATION
                kd_.kromRetal = true;
            }
            if (!kd_.kromReavers && k->maxHp && k->hp * 2 < (int32_t)k->maxHp) {
                aiSay(*k, 9478, -1, nullptr);   // SAY_CALL_HELP
                const bool near = std::hypot(k->x - 495.395f, k->y - 482.309f) < 75.0f;
                for (int i = 0; i < 2; ++i)
                    if (Entity* r = summonCreature(11450, near ? 495.395f : 633.437f, 482.309f, near ? 29.4627f : 29.4653f,
                                                   near ? 6.267f : 3.198f, 300000, nowMs))
                        if (v) sendAt(*r, *v);   // JustSummoned: a random attacker (his victim here)
                kd_.kromReavers = true;
            }
        }
    }
    // The Gordok guards (boss_guards, remainders 47): Fengus, Slip'kik and
    // Mol'dar share one rotation - Shield Charge at the farthest player in
    // sight, Shield Bash only at a caster mid-cast, Strike, Knock Away
    // (halving its victim's threat), and Enrage under 50 % with a call for
    // help. The extracted copies are stripped.
    {
        static const uint32_t kGuards[3] = {14321, 14323, 14326};
        for (int gi = 0; gi < 3; ++gi) {
            Entity* g = nearestOfEntry(kGuards[gi], player_->x, player_->y, 2000.0f);
            if (!g) continue;
            for (uint32_t sp : {10101u, 15749u, 14516u, 11972u, 8269u}) kdStripExtracted(*g, sp, nowMs);
            if (!g->victim && !g->threatCount) { kd_.guardOn[gi] = false; continue; }
            if (!g->victim) continue;
            auto ur = [&](uint32_t lo, uint32_t hi) { return nowMs + lo + rng_.below(hi - lo + 1); };
            if (!kd_.guardOn[gi]) {
                kd_.guardOn[gi] = true; kd_.guardEnrage[gi] = false;
                kd_.guardT[gi][0] = nowMs + 500; kd_.guardT[gi][1] = ur(8000, 15000);
                kd_.guardT[gi][2] = ur(10000, 20000); kd_.guardT[gi][3] = ur(20000, 30000);
            }
            Entity* v = entity(g->victim);
            if (nowMs >= kd_.guardT[gi][0]) {   // Shield Charge: farthest player in line of sight
                Entity* far = nullptr; float fd = -1;
                auto consider = [&](Entity* t) {
                    if (!t || !t->alive() || !lineOfSight(*g, *t)) return;
                    const float d = std::hypot(t->x - g->x, t->y - g->y);
                    if (d > fd) { fd = d; far = t; }
                };
                consider(player_);
                for (Entity* b : bots_) consider(b);
                if (far && aiTryCast(*g, far, 15749, 0, 100, nowMs) == 0)
                    kd_.guardT[gi][0] = ur(12000, 16000);
            }
            if (v && nowMs >= kd_.guardT[gi][1] && busyCasting(*v) &&
                aiTryCast(*g, v, 11972, 0, 100, nowMs) == 0)
                kd_.guardT[gi][1] = ur(10000, 15000);   // Shield Bash
            if (v && nowMs >= kd_.guardT[gi][2] && aiTryCast(*g, v, 14516, 0, 100, nowMs) == 0)
                kd_.guardT[gi][2] = ur(10000, 15000);   // Strike
            if (v && nowMs >= kd_.guardT[gi][3] && aiTryCast(*g, v, 10101, 0, 100, nowMs) == 0) {
                for (int i = 0; i < g->threatCount; ++i)   // SpellHitTarget: -50 % threat
                    if (g->threat[i].who == v->guid) g->threat[i].value = g->threat[i].temp = g->threat[i].value / 2;
                kd_.guardT[gi][3] = ur(20000, 30000);   // Knock Away
            }
            if (!kd_.guardEnrage[gi] && g->maxHp && g->hp * 2 < (int32_t)g->maxHp) {
                aiTryCast(*g, g, 8269, 0, 100, nowMs);   // Enrage
                aiSay(*g, 9413, -1, nullptr);   // EMOTE_ENRAGE
                callForHelp(*g, 50.0f, nowMs);
                kd_.guardEnrage[gi] = true;
            }
        }
    }
    // Knot Thimblejack walks out once freed (npc_knot_thimblejack MovementInform:
    // thirteen points, then ForcedDespawn(5000))
    if (kd_.dmKnotStep >= 1 && kd_.dmKnotStep <= 13) {
        static const float kKnot[13][3] = {{518.325f, 542.00f, -23.901f}, {470.225372f, 542.596065f, -25.363186f},
            {465.367096f, 542.843689f, -23.911942f}, {453.346649f, 544.004456f, -23.900503f},
            {435.055573f, 542.503967f, -18.395958f}, {412.700775f, 537.009277f, -18.343367f},
            {401.076355f, 524.250061f, -12.787789f}, {390.540833f, 502.830505f, -12.675946f},
            {386.112335f, 483.010040f, -7.232251f}, {385.963501f, 442.606476f, -7.193601f},
            {385.531738f, 416.619385f, -1.703543f}, {385.355988f, 375.940430f, -1.623023f},
            {385.620300f, 350.467163f, 3.825020f}};
        Entity* k = entity(kd_.dmKnot);
        if (!k || !k->alive()) kd_.dmKnotStep = 14;
        else if (kd_.dmKnotAt) { if (nowMs >= kd_.dmKnotAt) { k->despawnMs = nowMs + 1; kd_.dmKnotStep = 14; } }
        else if (!brain(*k, nowMs).idleMoving) {
            if (kd_.dmKnotStep >= 13) kd_.dmKnotAt = nowMs + 5000;
            else {
                const float* p = kKnot[kd_.dmKnotStep];   // the next point (step is 1-based, point 1 already walked)
                Brain& b = brain(*k, nowMs);
                b.idleMoving = true; b.idleX = p[0]; b.idleY = p[1]; b.idleZ = p[2]; b.idleHasZ = true;
                k->homeX = p[0]; k->homeY = p[1]; k->homeZ = p[2];
                ++kd_.dmKnotStep;
            }
        }
    }
    // The fixed trap springs on Slip'kik (go_fixed_trap UpdateAI: within 2 yd he
    // stops, drops his threat, turns immune and freezes in Ice Lock; the trap goes)
    if (kd_.dmTrapArmed) {
        if (Entity* s = nearestOfEntry(14323, kd_.dmTrapX, kd_.dmTrapY, 60.0f);
            s && s->alive() && std::hypot(s->x - kd_.dmTrapX, s->y - kd_.dmTrapY) < 2.0f) {
            s->victim = s->target = 0; s->threatCount = 0;
            if (data_ && data_->spellInfo(22856)) castSpell(*s, 22856, s->guid, nullptr, nowMs, true, 0);
            if (s->stunnedUntilMs <= nowMs) s->stunnedUntilMs = nowMs + 3600000;   // frozen either way (the aura is the visual)
            s->unitFlags |= 0x80u | 0x2u | 0x100u;   // IMMUNE_TO_NPC | SPAWNING | IMMUNE_TO_PLAYER
            emit(SimEvent::UnitField, s->guid, 0, 46, s->unitFlags, 0, 0);
            kd_.guardOn[1] = false;
            if (Entity* t = gameObject(kd_.dmFixedTrap)) objectGone(*t, nowMs);
            kd_.dmFixedTrap = 0; kd_.dmTrapArmed = false;
        }
    }
    // Mizzle the Crafty walks to the throne; there he speaks and can be talked to
    if (kd_.dmMizzleStep == 1) {
        Entity* m = entity(kd_.dmMizzle);
        if (!m || !m->alive()) kd_.dmMizzleStep = 0;
        else if (!brain(*m, nowMs).idleMoving) {
            aiSay(*m, 9411, -1, nullptr);
            m->npcFlags = 1; emit(SimEvent::UnitField, m->guid, 0, 147, 1, 0, 0);
            m->o = 3.170f;
            kd_.dmMizzleStep = 2;
        }
    }
    if (kd_.dmChorushAt && nowMs >= kd_.dmChorushAt) {
        kd_.dmChorushAt = 0;
        if (Entity* c = nearestOfEntry(14324, player_ ? player_->x : 0, player_ ? player_->y : 0, 400.0f)) aiSay(*c, 9472, -1, nullptr);
    }
}

// ---- Zul'Farrak (instance_zulfarrak, npc_sergeant_bly, npc_weegli_blastfuse, ward_zumrah, at_zumrah)
namespace {
constexpr uint32_t EVENT_PYRAMID = 1, EVENT_END_DOOR = 3, EVENT_ZUMRAH = 4;
constexpr uint32_t PYR_NOT_STARTED = 0, PYR_CAGES_OPEN = 1, PYR_AT_STAIR = 2, PYR_WAVE_1 = 3, PYR_PRE_WAVE_2 = 4, PYR_WAVE_2 = 5, PYR_PRE_WAVE_3 = 6,
                   PYR_WAVE_3 = 7, PYR_KILLED_ALL = 8;
constexpr uint32_t ZF_BLY = 7604, ZF_RAVEN = 7605, ZF_ORO = 7606, ZF_WEEGLI = 7607, ZF_MURTA = 7608, ZF_UKORZ = 7267, ZF_ZUMRAH = 7271,
                   ZF_WARD = 7785, GO_END_DOOR = 146084, GO_EXPLOSIVE = 144065;
struct ZfSpawn { int wave; uint32_t entry; float x, y; };
constexpr ZfSpawn kPyramid[] = {
    {1, 7789, 1894.64f, 1206.29f}, {1, 7787, 1890.08f, 1218.68f}, {1, 8876, 1883.76f, 1222.3f}, {1, 7789, 1874.18f, 1221.24f}, {1, 7787, 1892.28f, 1225.49f},
    {1, 7788, 1889.94f, 1212.21f}, {1, 7787, 1879.02f, 1223.06f}, {1, 7789, 1874.45f, 1204.44f}, {1, 8876, 1898.23f, 1217.97f}, {1, 7787, 1882.07f, 1225.7f},
    {1, 8877, 1896.46f, 1205.62f}, {1, 7787, 1886.97f, 1225.86f}, {1, 7787, 1894.72f, 1221.91f}, {1, 7787, 1883.5f, 1218.25f}, {1, 7787, 1886.93f, 1221.4f},
    {1, 8876, 1889.82f, 1222.51f}, {1, 7788, 1893.07f, 1215.26f}, {1, 7788, 1878.57f, 1214.16f}, {1, 7788, 1883.74f, 1212.35f}, {1, 8877, 1877.0f, 1207.27f},
    {1, 8877, 1873.63f, 1204.65f}, {1, 8876, 1877.4f, 1216.41f}, {1, 8877, 1899.63f, 1202.52f},
    {2, 7789, 1902.83f, 1223.41f}, {2, 8876, 1889.82f, 1222.51f}, {2, 7787, 1883.5f, 1218.25f}, {2, 7788, 1883.74f, 1212.35f}, {2, 8877, 1877.0f, 1207.27f},
    {2, 7787, 1890.08f, 1218.68f}, {2, 7789, 1894.64f, 1206.29f}, {2, 8876, 1877.4f, 1216.41f}, {2, 7787, 1892.28f, 1225.49f}, {2, 7788, 1893.07f, 1215.26f},
    {2, 8877, 1896.46f, 1205.62f}, {2, 7789, 1874.45f, 1204.44f}, {2, 7789, 1874.18f, 1221.24f}, {2, 7787, 1879.02f, 1223.06f}, {2, 8876, 1898.23f, 1217.97f},
    {2, 7787, 1882.07f, 1225.7f}, {2, 8877, 1873.63f, 1204.65f}, {2, 7787, 1886.97f, 1225.86f}, {2, 7788, 1878.57f, 1214.16f}, {2, 7787, 1894.72f, 1221.91f},
    {2, 7787, 1886.93f, 1221.4f}, {2, 8876, 1883.76f, 1222.3f}, {2, 7788, 1889.94f, 1212.21f}, {2, 8877, 1899.63f, 1202.52f},
    {3, 7788, 1878.57f, 1214.16f}, {3, 7787, 1894.72f, 1221.91f}, {3, 7787, 1886.93f, 1221.4f}, {3, 8876, 1883.76f, 1222.3f}, {3, 7788, 1889.94f, 1212.21f},
    {3, 7275, 1889.23f, 1207.72f}, {3, 7796, 1879.77f, 1207.96f}};
}  // namespace

// remainders 52 (D2): Knot Thimblejack and Slip'kik's trap (instance_dire_maul
// npc_knot_thimblejack / go_broken_trap / go_fixed_trap). Freeing Knot (5525 /
// 7429) deletes his ball and chain and walks him out along the script's thirteen
// points, despawning 5 s after the last; he stood chained forever. Fixing the
// broken trap (1193) sets TYPE_BROKEN_TRAP DONE and stands the fixed trap in its
// place; Slip'kik within 2 yd of it stops, drops his threat, turns immune and
// freezes in Ice Lock while the trap springs and goes. The fixed trap's template
// (179512), Ice Lock (22856) and the learn spells (22814/22816) are in the
// shipped pack; the trap is also tracked by position and Slip'kik frozen by flag.
void World::kdQuestRewarded(uint32_t quest, Entity* ender, uint32_t nowMs) {
    if (inst_.map != 429 || !ender) return;
    if ((quest == 5525 || quest == 7429) && ender->entry == 14338) {   // Free Knot!
        for (Entity& o : goPool_)
            if (o.used && o.entry == 179511 && std::hypot(o.x - ender->x, o.y - ender->y) < 20.0f) objectGone(o, nowMs);
        ender->npcFlags &= ~0x3u;   // UNIT_NPC_FLAG_GOSSIP | UNIT_NPC_FLAG_QUESTGIVER
        emit(SimEvent::UnitField, ender->guid, 0, 147, ender->npcFlags, 0, 0);
        kd_.dmKnot = ender->guid; kd_.dmKnotStep = 1; kd_.dmKnotAt = 0;
        Brain& b = brain(*ender, nowMs);
        b.idleMoving = true; b.idleX = 518.325f; b.idleY = 542.00f; b.idleZ = -23.901f; b.idleHasZ = true;
        ender->homeX = 518.325f; ender->homeY = 542.00f; ender->homeZ = -23.901f;
    } else if (quest == 1193 && ender->entry == 179485) {   // A Broken Trap
        setInstData(7, DONE, nowMs);   // TYPE_BROKEN_TRAP
        kd_.dmTrapArmed = true;
        kd_.dmTrapX = ender->x; kd_.dmTrapY = ender->y; kd_.dmTrapZ = ender->z;
        if (Entity* t = summonObject(179512, ender->x, ender->y, ender->z, ender->o, 43200000, nowMs))
            kd_.dmFixedTrap = t->guid;
        objectGone(*ender, nowMs);   // the broken trap is deleted, the fixed one stands
    }
}

const char* World::kdGossipText(const Entity& e) const {
    // remainders 53 (boss_kromcrush gossip): in the ogre suit (he is not
    // hostile to you) Captain Kromcrush can be talked into running to
    // Fengus; once the tribute is done he instead offers the king's task.
    // The database menus 6913-6920 are bundle material; the lines ride here.
    if (inst_.map == 429 && e.entry == 14325 && e.alive() && kd_.kromRunPoint < 0 &&
        player_ && !hostileTowards(*player_, e)) {
        if (instData(6) == DONE)
            return kd_.kromGossip ? "This sounds like a task worthy of the new king!"
                                  : "So, now that I'm the king... what have you got for me?!";
        return kd_.kromGossip ? "Er... that's how I found them. I wanted to show the king that they were a threat. Say Captain... I overheard Guard Fengus calling you a fat, useless knoll lover."
                              : "Um, I'm taking some prisoners we found outside before the king for punishment.";
    }
    if (inst_.map == 429 && e.entry == 14338 && e.alive() && !kd_.dmKnotStep)
        return "Why should I bother fixing the trap? Why not just eliminate the guard the old fashioned way?";
    if (inst_.map == 209 && instData(EVENT_PYRAMID) == PYR_KILLED_ALL) {
        if (e.entry == ZF_BLY && !kd_.zfBly) return "That's it! I'm tired of helping you out.  It's time we settled things on the battlefield!";
        if (e.entry == ZF_WEEGLI && !kd_.zfWeegli) return "Will you blow up that door now?";
    }
    return nullptr;
}

// Knot's teach option (GossipHello_npc_knot_thimblejack): the Gordok Ogre Suit
// quest rewarded, Leatherworking or Tailoring 275+, suit not yet known. Picking
// it casts the learn spell on the player (22816 teaches the leatherworking
// recipe 22815, 22814 the tailoring recipe 22813), as upstream.
const char* World::kdGossipText2(const Entity& e) const {
    if (inst_.map != 429 || e.entry != 14338 || !e.alive() || kd_.dmKnotStep || !questDone(5518)) return nullptr;
    const auto lw = skills().find(165), tl = skills().find(197);
    if (lw != skills().end() && lw->second.value >= 275 && !knowsWholeSpell(22815))
        return "Please teach me how to make a Gordok Ogre Suit!";
    if (tl != skills().end() && tl->second.value >= 275 && !knowsWholeSpell(22813))
        return "Please teach me how to make a Gordok Ogre Suit!";
    return nullptr;
}

bool World::kdGossipSelect2(Entity& e, uint32_t nowMs) {
    if (!kdGossipText2(e) || !player_) return false;
    const auto lw = skills().find(165);
    const uint32_t learn = (lw != skills().end() && lw->second.value >= 275 && !knowsWholeSpell(22815)) ? 22816 : 22814;
    castSpell(*player_, learn, player_->guid, nullptr, nowMs, true, 0);
    return true;
}

bool World::kdGossipSelect(Entity& e, uint32_t nowMs) {
    if (inst_.map == 429 && e.entry == 14325 && e.alive() && kd_.kromRunPoint < 0) {
        if (!kd_.kromGossip) { kd_.kromGossip = 1; return true; }   // first line: he answers, ask again
        kd_.kromGossip = 0;
        if (instData(6) == DONE) {   // the king's task: he becomes a questgiver
            e.npcFlags |= 0x2u; emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
            return true;
        }
        // goToFengus: TYPE_GORDOK_OGRE_SUIT done, his line, Enrage, and he
        // runs the six points unselectable with his gossip gone. He never
        // ran before - the suit trick did nothing and he stayed to fight.
        setInstData(8, DONE, nowMs);
        aiSay(e, 9416, -1, nullptr);   // SAY_GO_FURGUS
        aiTryCast(e, &e, 8269, 0x2u, 100, nowMs);   // SPELL_ENRAGE
        e.unitFlags |= 0x02000002u; emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
        e.npcFlags &= ~0x1u; emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
        e.victim = e.target = 0; e.threatCount = 0;
        kd_.kromRunPoint = 0;
        Brain& b = brain(e, nowMs);
        b.idleMoving = true; b.idleX = 501.971f; b.idleY = 482.321f;
        e.homeX = 501.971f; e.homeY = 482.321f; e.homeZ = 29.463f;
        return true;
    }
    if (inst_.map == 429 && e.entry == 14338) return true;   // menu 6883's text is bundle material; the option itself is his
    if (inst_.map != 209) return false;
    auto weegliGo = [&](Entity& w) {   // DestroyDoor: to the end door with his charge
        if (kd_.zfWeegli || !w.alive()) return;
        kd_.zfWeegli = 1;
        w.faction = 35; emit(SimEvent::UnitField, w.guid, 0, 35, 35, 0, 0);
        w.victim = w.target = 0;
        Brain& b = brain(w, nowMs); b.idleMoving = true; b.idleX = 1858.57f; b.idleY = 1146.35f;
        w.homeX = 1858.57f; w.homeY = 1146.35f; w.homeZ = 14.745f;
        aiSay(w, 3785, -1, nullptr);   // SAY_WEEGLI_OK_I_GO
    };
    if (e.entry == ZF_BLY && !kd_.zfBly) { kd_.zfBly = 1; kd_.zfBlyAt = nowMs; return true; }
    if (e.entry == ZF_WEEGLI) { weegliGo(e); return true; }
    return false;
}

void World::kdAreaTrigger(uint32_t id, uint32_t nowMs) {
    if (inst_.map == 209 && id == 962 && player_) {   // at_zumrah: Zum'rah turns on you
        Entity* z = nearestOfEntry(ZF_ZUMRAH, player_->x, player_->y, 30.0f);
        if (!z || z->faction == 37) return;
        instData_[inst_.map][EVENT_ZUMRAH] = IN_PROGRESS;
        z->unitFlags &= ~0x100u;   // (UNIT_FLAG_IMMUNE_TO_PLAYER)
        emit(SimEvent::UnitField, z->guid, 0, 46, z->unitFlags, 0, 0);
        z->faction = 37; emit(SimEvent::UnitField, z->guid, 0, 35, 37, 0, 0);
        aiSay(*z, 3622, -1, nullptr);
    }
    if (inst_.map == 209 && id == 1447 && player_ && !instanceFlag(8138)) {   // at_antusul: the Sul'lithuz Broodlings hatch, Antu'sul comes down
        Entity* a = nearestOfEntry(8127, player_->x, player_->y, 100.0f);
        if (!a || !a->alive() || a->victim || brain(*a, nowMs).inCombat) return;
        setInstanceFlag(8138);   // (EVENT_ANTUSUL IN_PROGRESS)
        aiSay(*a, 4166, -1, nullptr);
        static const float kBrood[4][4] = {{1823.415161f, 748.297485f, 20.794931f, 3.944444f}, {1786.019165f, 743.399048f, 15.481779f, 6.108652f},
                                           {1827.460571f, 738.032410f, 19.131363f, 3.385939f}, {1810.196533f, 749.873230f, 17.597878f, 4.555309f}};
        for (const auto& b : kBrood)   // (patch 1.12: four at a time)
            if (Entity* s = summonCreature(8138, b[0], b[1], b[2], b[3], 0, nowMs)) sendAt(*s, *player_);
        Brain& ab = brain(*a, nowMs); ab.idleMoving = true; ab.idleX = 1805.133667f; ab.idleY = 740.349304f;
    }
}

void World::tickZulFarrak(uint32_t nowMs) {
    auto crew = [&](uint32_t entry) -> Entity* { return nearestOfEntry(entry, 1886.0f, 1230.0f, 400.0f); };
    auto moveTo = [&](uint32_t entry, float x, float y, float z) {
        if (Entity* c = crew(entry)) { Brain& b = brain(*c, nowMs); b.idleMoving = true; b.idleX = x; b.idleY = y; c->homeX = x; c->homeY = y; c->homeZ = z; }
    };
    auto allDead = [&]() {
        for (uint64_t g : kd_.zfBase) if (Entity* a = entity(g)) if (a->alive()) return false;
        for (uint64_t g : kd_.zfMoved) if (Entity* a = entity(g)) if (a->alive()) return false;
        return true;
    };
    auto spawnWave = [&](int wave) {
        for (const ZfSpawn& z : kPyramid)
            if (z.wave == wave) if (Entity* m = summonCreature(z.entry, z.x, z.y, 8.87f, 0, 0, nowMs)) kd_.zfBase.push_back(m->guid);
    };
    auto sendUp = [&](uint32_t n) {   // SendAddsUpStairs: a few at a time run up the stairs
        for (uint32_t k = 0; k < n && !kd_.zfBase.empty(); ++k) {
            if (Entity* a = entity(kd_.zfBase.front()); a && a->alive()) {
                Brain& b = brain(*a, nowMs); b.idleMoving = true; b.idleX = 1880.0f + (float)rng_.below(11); b.idleY = 1274.0f;
                kd_.zfMoved.push_back(a->guid);
            }
            kd_.zfBase.erase(kd_.zfBase.begin());
        }
    };
    const uint32_t ph = instData(EVENT_PYRAMID);
    switch (ph) {
        case PYR_CAGES_OPEN: {   // Weegli at the top of the stairs (MovementInform 1)
            Entity* w = crew(ZF_WEEGLI);
            if (w && (std::hypot(w->x - 1883.87f, w->y - 1263.49f) < 2.0f || nowMs >= kd_.zfWeegliMs)) {
                setInstData(EVENT_PYRAMID, PYR_AT_STAIR, nowMs);
                aiSay(*w, 3744, -1, nullptr);   // SAY_WEEGLI_OHNO
                moveTo(ZF_WEEGLI, 1883.27f, 1268.72f, 41.73f);
            }
            break;
        }
        case PYR_AT_STAIR:
            spawnWave(1);
            setInstData(EVENT_PYRAMID, PYR_WAVE_1, nowMs);
            kd_.zfMajor = nowMs + 120000; kd_.zfMinor = nowMs; kd_.zfGroup = 2;
            break;
        case PYR_WAVE_1: case PYR_WAVE_2:
            if (allDead()) {
                if (ph == PYR_WAVE_1) { setInstData(EVENT_PYRAMID, PYR_PRE_WAVE_2, nowMs); kd_.zfMajor = nowMs + 10000; }
                else { spawnWave(3); setInstData(EVENT_PYRAMID, PYR_PRE_WAVE_3, nowMs); kd_.zfMajor = nowMs + 5000; }
            } else if (nowMs >= kd_.zfMinor) { sendUp(kd_.zfGroup++); kd_.zfMinor = nowMs + 10000; }
            break;
        case PYR_PRE_WAVE_2:
            if (nowMs >= kd_.zfMajor) { spawnWave(2); setInstData(EVENT_PYRAMID, PYR_WAVE_2, nowMs); kd_.zfMinor = nowMs; kd_.zfGroup = 2; }
            break;
        case PYR_PRE_WAVE_3:
            if (nowMs >= kd_.zfMajor) {   // the crew down to the foot of the stairs
                moveTo(ZF_BLY, 1887.92f, 1228.179f, 9.98f); moveTo(ZF_MURTA, 1891.57f, 1228.68f, 9.69f); moveTo(ZF_ORO, 1897.23f, 1228.34f, 9.43f);
                moveTo(ZF_RAVEN, 1883.68f, 1227.95f, 9.543f); moveTo(ZF_WEEGLI, 1878.02f, 1227.65f, 9.485f);
                setInstData(EVENT_PYRAMID, PYR_WAVE_3, nowMs);
            }
            break;
        case PYR_WAVE_3:
            if (allDead()) {
                setInstData(EVENT_PYRAMID, PYR_KILLED_ALL, nowMs);
                moveTo(ZF_BLY, 1883.82f, 1200.83f, 8.87f); moveTo(ZF_MURTA, 1891.83f, 1201.45f, 8.87f); moveTo(ZF_ORO, 1894.50f, 1204.40f, 8.87f);
                moveTo(ZF_RAVEN, 1874.11f, 1206.17f, 8.87f); moveTo(ZF_WEEGLI, 1877.52f, 1199.63f, 8.87f);
            }
            break;
        case PYR_KILLED_ALL:
            if (!kd_.zfRegen) {   // (Weegli's regen: the crew whole again)
                kd_.zfRegen = true;
                for (uint32_t c : {ZF_BLY, ZF_RAVEN, ZF_ORO, ZF_WEEGLI, ZF_MURTA}) if (Entity* x = crew(c)) x->hp = (int32_t)x->maxHp;
            }
            break;
        default: break;
    }
    // Sergeant Bly's betrayal: his two lines 5 s apart, then the crew turns hostile; Weegli goes for the door
    if (kd_.zfBly >= 1 && kd_.zfBly <= 3 && nowMs >= kd_.zfBlyAt) {
        Entity* bly = crew(ZF_BLY);
        if (kd_.zfBly == 1 && bly) aiSay(*bly, 3882, -1, nullptr);
        else if (kd_.zfBly == 2 && bly) aiSay(*bly, 3884, -1, nullptr);
        else if (kd_.zfBly == 3) {
            for (uint32_t c : {ZF_BLY, ZF_RAVEN, ZF_ORO, ZF_MURTA})
                if (Entity* x = crew(c); x && x->alive()) {
                    x->faction = 14; emit(SimEvent::UnitField, x->guid, 0, 35, 14, 0, 0);
                    x->npcFlags = 0; emit(SimEvent::UnitField, x->guid, 0, 147, 0, 0, 0);
                    if (player_ && player_->alive()) sendAt(*x, *player_);
                }
            if (Entity* w = crew(ZF_WEEGLI); w && w->alive() && !kd_.zfWeegli) { aiSay(*w, 3811, -1, nullptr); kdGossipSelect(*w, nowMs); }
        }
        ++kd_.zfBly;
        kd_.zfBlyAt = nowMs + 5000;
    }
    // Weegli's charge: at the door - the charge; back off - it blows the door; then he runs off and is gone
    if (kd_.zfWeegli && kd_.zfWeegli < 4) {
        Entity* w = crew(ZF_WEEGLI);
        if (!w || !w->alive()) kd_.zfWeegli = 4;
        else if (!brain(*w, nowMs).idleMoving) {
            Brain& b = brain(*w, nowMs);
            if (kd_.zfWeegli == 1) {
                summonObject(GO_EXPLOSIVE, 1856.314209f, 1144.990479f, 15.486275f, 5.6635f, 120000, nowMs);
                b.idleMoving = true; b.idleX = 1863.77f; b.idleY = 1176.99f;
                kd_.zfWeegli = 2;
            } else if (kd_.zfWeegli == 2) {
                for (Entity& o : goPool_) if (o.used && o.entry == GO_EXPLOSIVE) objectGone(o, nowMs);
                kdOpenDoor(GO_END_DOOR);
                setInstData(EVENT_END_DOOR, DONE, nowMs);
                if (Entity* u = nearestOfEntry(ZF_UKORZ, w->x, w->y, 400.0f)) aiSay(*u, 6067, -1, nullptr);
                b.idleMoving = true; b.idleX = 1827.1f; b.idleY = 1184.0f;
                kd_.zfWeegli = 3;
            } else { w->despawnMs = nowMs + 1; kd_.zfWeegli = 4; }
        }
    }
    // the Wards of Zum'rah raise a skeleton every 5 s (ward_zumrahAI Reset seeds 5 s: no instant
    // first cast, and a failed cast retries instead of waiting out the timer)
    bool wardUp = false;
    for (Entity& e : pool_) if (e.used && e.objType == 3 && e.alive() && e.entry == ZF_WARD) wardUp = true;
    if (wardUp && !kd_.zfWardMs) kd_.zfWardMs = nowMs + 5000;   // first sight of a ward: its Reset seed
    else if (wardUp && nowMs >= kd_.zfWardMs) {
        bool cast = false;
        for (Entity& e : pool_) if (e.used && e.objType == 3 && e.alive() && e.entry == ZF_WARD)
            cast = castSpell(e, 11088, e.guid, nullptr, nowMs, true, 0) == 0 || cast;
        if (cast) kd_.zfWardMs = nowMs + 5000;
    }
}

// remainders 28 (D2): the extracted spell list carries a boss cast whose condition the
// extraction cannot express; the hand port below casts it, so the extracted copy goes
// (the exporter keeps it out via HANDPORTED_CASTS, landing with the bundle rebuild)
void World::kdStripExtracted(Entity& e, uint32_t spell, uint32_t nowMs) {
    Brain& b = brain(e, nowMs);
    b.spells.erase(std::remove_if(b.spells.begin(), b.spells.end(),
                                  [spell](const Brain::Spell& sp) { return sp.e && sp.e->spell == spell; }),
                   b.spells.end());
}

// ---- Maraudon: Noxxion (boss_noxxion: Toxic Volley, Uppercut, and the split - he vanishes
// for 15 s while five of his spawns fight, every 40 s of visible combat after the first 19 s)
void World::tickMaraudon(uint32_t nowMs) {
    // Celebras the Cursed (celebras_the_cursedAI, remainders 30 D2): Wrath at a random
    // attacker every 8 s, Entangling Roots on his victim, and Corrupt Forces interrupts
    // his own cast first; all three timers rearm whether the cast lands or not, which
    // the extracted list could not express (it also aimed Wrath at the victim only)
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 12225) continue;
        kdStripExtracted(e, 21807, nowMs);
        kdStripExtracted(e, 12747, nowMs);
        kdStripExtracted(e, 21968, nowMs);
        if (e.victim) {
            if (!kd_.celWrathAt) { kd_.celWrathAt = nowMs + 8000; kd_.celRootsAt = nowMs + 2000; kd_.celCorruptAt = nowMs + 30000; }
            if (nowMs >= kd_.celWrathAt) {
                std::vector<Entity*> cand;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive()) cand.push_back(t);
                if (!cand.empty()) aiTryCast(e, cand[rng_.below((uint32_t)cand.size())], 21807, 0, 100, nowMs);
                kd_.celWrathAt = nowMs + 8000;
            }
            if (nowMs >= kd_.celRootsAt) {
                if (Entity* v = entity(e.victim)) aiTryCast(e, v, 12747, 0, 100, nowMs);
                kd_.celRootsAt = nowMs + 20000;
            }
            if (nowMs >= kd_.celCorruptAt) {
                if (busyCasting(e)) cancelSpellCast(e, 35, nowMs);   // InterruptNonMeleeSpells(false)
                aiTryCast(e, &e, 21968, 0, 100, nowMs);
                kd_.celCorruptAt = nowMs + 20000;
            }
        } else if (!e.threatCount) kd_.celWrathAt = kd_.celRootsAt = kd_.celCorruptAt = 0;   // Reset
        break;
    }
    // Landslide (boss_landslide): Knock Away / Trample already ride the extracted list on the
    // script's timers; Summon Shardlings is gated under 50 % health there, which the extraction
    // lost - it fired on the pull at full health. Hand-cast it: interrupt, cast, 60 s; the
    // timer only runs while he is under half (Reset re-arms it for the next pull)
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 12203) continue;
        kdStripExtracted(e, 21808, nowMs);
        if (e.victim && e.maxHp && e.hp * 2 < (int32_t)e.maxHp && nowMs >= kd_.landShardAt) {
            if (busyCasting(e)) cancelSpellCast(e, 35, nowMs);   // InterruptNonMeleeSpells
            castSpell(e, 21808, e.guid, nullptr, nowMs, false, 0);
            kd_.landShardAt = nowMs + 60000;
        } else if (!e.victim && !e.threatCount) kd_.landShardAt = 0;
        break;
    }
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.entry != 13282) continue;   // Noxxion
        Brain& b = brain(e, nowMs);
        auto restore = [&](uint32_t faction, uint32_t display) {
            e.faction = faction; emit(SimEvent::UnitField, e.guid, 0, 35, (int32_t)faction, 0, 0);
            e.unitFlags &= ~0x02000000u;   // UNIT_FLAG_NOT_SELECTABLE
            emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
            e.displayId = display; emit(SimEvent::UnitField, e.guid, 0, 131, (int32_t)display, 0, 0);
            b.combatMovement = true; b.meleeAttack = true;
            kd_.noxInvis = false;
        };
        if (!e.alive()) {   // JustDied: demorph, his own faction back, selectable
            if (kd_.noxInvis) restore(kd_.noxFaction, 11172);
            kd_.noxOn = false;
            break;
        }
        if (kd_.noxInvis) {
            if (nowMs >= kd_.noxInvisUntil) {
                restore(14, 11172);   // upstream hardcodes faction 14 on the return
                // the volley/uppercut timers stood still while he was gone
                if (kd_.noxVolleyAt) kd_.noxVolleyAt += 15000;
                if (kd_.noxUpperAt) kd_.noxUpperAt += 15000;
                if (Entity* v = raidVictim()) sendAt(e, *v);
            }
            break;
        }
        if (!e.victim && !e.threatCount) {
            if (kd_.noxOn) kd_.noxOn = false;   // evaded: Reset re-seeds on the next pull
            break;
        }
        if (!kd_.noxOn) {
            kd_.noxOn = true; kd_.noxFaction = e.faction;
            kd_.noxVolleyAt = nowMs + 7000; kd_.noxUpperAt = nowMs + 16000; kd_.noxAddsAt = nowMs + 19000;
        }
        Entity* v = entity(e.victim);
        if (v && nowMs >= kd_.noxVolleyAt && aiTryCast(e, v, 21687, 0, 100, nowMs) == 0) kd_.noxVolleyAt = nowMs + 9000;
        if (v && nowMs >= kd_.noxUpperAt && aiTryCast(e, v, 22916, 0, 100, nowMs) == 0) kd_.noxUpperAt = nowMs + 12000;
        if (nowMs >= kd_.noxAddsAt) {
            cancelSpellCast(e, 35, nowMs);
            e.faction = 35; emit(SimEvent::UnitField, e.guid, 0, 35, 35, 0, 0);
            e.unitFlags |= 0x02000000u;
            emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
            e.displayId = 11686; emit(SimEvent::UnitField, e.guid, 0, 131, 11686, 0, 0);
            b.combatMovement = false; b.meleeAttack = false;
            for (int i = 0; i < 5; ++i) {   // DoSpawnCreature(13456, 8 yd, 90 s)
                const float ang = (float)rng_.below(628) / 100.0f;
                if (Entity* s = summonCreature(13456, e.x + 8.0f * std::cos(ang), e.y + 8.0f * std::sin(ang), e.z, 0, 90000, nowMs))
                    if (v) sendAt(*s, *v);
            }
            e.victim = e.target = 0;
            kd_.noxInvis = true; kd_.noxInvisUntil = nowMs + 15000;
            kd_.noxAddsAt = kd_.noxInvisUntil + 40000;   // the 40 s counts visible combat only
        }
        break;
    }
    // remainders 46 (instance_maraudon::Update): the spewed larva returns 4 s after the
    // spewer's animation; while the spewer is destroyed (DONE) no larva stands; a healed
    // Celebrian vine summoned over its corrupted twin removes the corrupted one.
    if (kd_.larvaAt && nowMs >= kd_.larvaAt) {
        kd_.larvaAt = 0;
        if (instData(0) != DONE)
            for (Entity& e : pool_)
                if (e.used && e.objType == 3 && e.entry == NPC_SPEWED_LARVA && !e.alive()) { respawn(e, nowMs); break; }
    }
    if (instData(0) == DONE)
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.entry == NPC_SPEWED_LARVA && e.alive() && !despawnUntilRespawn(e, nowMs))
                e.despawnMs = nowMs + 1;
    for (Entity& o : goPool_) {
        if (!o.used || o.entry != 178904 || o.guid == kd_.vineHealed) continue;   // GO_HEALED_CELEBRIAN_VINE
        kd_.vineHealed = o.guid;
        for (Entity& v : goPool_)
            if (v.used && v.entry == 178905 && std::hypot(v.x - o.x, v.y - o.y) <= 5.0f) {   // GO_VYLESTEM_VINE, INTERACTION_DISTANCE
                const int32_t idx = v.goSpawn;
                objectGone(v, nowMs);
                if (idx >= 0 && (size_t)idx < goEnabled_.size()) {   // AddObjectToRemoveList: gone for the instance
                    goEnabled_[(size_t)idx] = 0;
                    goRespawnAt_[(size_t)idx] = 0xFFFFFFFFu;
                }
                break;
            }
        break;
    }
    // ---- Maraudon: Celebras the Redeemed (instance_maraudon: hidden until Celebras the Cursed is dead; celebrasSpiritAI)
    const bool cursedDead = instData(1) == DONE || allSpawnsDead(12225);
    if (cursedDead && instData(1) != DONE) instData_[inst_.map][1] = DONE;   // (TYPE_CELEBRAS)
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.entry != 13716) continue;
        if (!cursedDead && !e.hidden) { e.hidden = true; emit(SimEvent::Vanish, e.guid, 0, 0, 0); }
        else if (cursedDead && e.hidden) { e.hidden = false; emit(SimEvent::Appear, e.guid, 0, 0, 0); }
    }
    Entity* c = entity(kd_.celebras);
    if (!c || !c->alive() || !kd_.celAt || nowMs < kd_.celAt || c->victim) return;
    Brain& b = brain(*c, nowMs);
    kd_.celAt = 0;
    switch (kd_.celPhase) {
        case 1: b.wpWaitUntil = nowMs; break;   // (JustStartedEscort: 5 s, then off)
        case 2: aiSay(*c, 8950, -1, nullptr); kd_.celAt = nowMs + 1000; break;
        case 3: summonObject(178965, 652.431f, 74.7087f, -85.3355f, 6.16101f, 600000, nowMs); kd_.celAt = nowMs + 1000; break;
        case 4: aiSay(*c, 8951, 16, nullptr); b.wpWaitUntil = kHold; kd_.celAt = nowMs + (kd_.celRead ? 1000 : 30000); break;
        case 5:
            if (!kd_.celRead) {   // ResetEscort: the book not read in time
                for (size_t i = 0; i < escorts_.size(); ++i) if (escorts_[i].npc == c->guid) { endEscort(i, false, nowMs); break; }
                for (Entity& o : goPool_) if (o.used && o.entry == 178965) objectGone(o, nowMs);
                kd_.celebras = 0; kd_.celPhase = 0;
                return;
            }
            aiSay(*c, 8948, -1, nullptr); kd_.celAt = nowMs + 1000;
            break;
        case 6: b.wpWaitUntil = nowMs; break;
        case 7:
            for (EscortRun& r : escorts_) if (r.npc == c->guid && !r.completed) { if (questInLog(7046)) questEventHappens(7046); r.completed = true; }
            b.wpWaitUntil = nowMs;
            break;
        default: break;
    }
    ++kd_.celPhase;
}

void World::tickNaralex(uint32_t nowMs) {
    Entity* d = entity(kd_.disciple);
    if (!d || !d->alive()) return;
    Entity* nx = entity(kd_.naralex);
    if (!nx) if ((nx = nearestOfEntry(NPC_NARALEX, d->x, d->y, 300.0f))) kd_.naralex = nx->guid;
    Brain& b = brain(*d, nowMs);
    auto resume = [&]() { b.wpWaitUntil = nowMs; kd_.eventAt = 0; d->reactState = 2; };
    auto summon = [&](uint32_t entry, float x, float y, float z) {
        if (Entity* m = summonCreature(entry, x, y, z, 0, 0, nowMs)) { kd_.attackers.push_back(m->guid); sendAt(*m, *d); }
    };
    // the summons alive (SummonedCreatureJustDied keeps only those)
    kd_.attackers.erase(std::remove_if(kd_.attackers.begin(), kd_.attackers.end(), [&](uint64_t g) { const Entity* a = entity(g); return !a || !a->alive(); }),
                        kd_.attackers.end());
    for (uint64_t g : kd_.attackers) if (Entity* a = entity(g)) if (!a->victim) sendAt(*a, *d);
    // AttackedBy: his line, once per fight (not at Naralex)
    if (d->victim && kd_.point != 30 && !kd_.yelled) { kd_.yelled = true; aiSay(*d, SAY_ATTACKED, -1, entity(d->victim)); }
    if (!d->victim) kd_.yelled = false;
    // the Druid's Potion under 80 % every 45 s; Sleep on someone in the fight every 30 s
    if (nowMs >= kd_.potionAt) {
        kd_.potionAt = nowMs + 45000;
        if (d->maxHp && (float)d->hp / (float)d->maxHp < 0.8f) castSpell(*d, SPELL_POTION, d->guid, nullptr, nowMs, false, 0);
    }
    if (d->victim && nowMs >= kd_.sleepAt) {
        kd_.sleepAt = nowMs + 30000;
        for (uint64_t g : kd_.attackers) if (Entity* a = entity(g); a && a->guid != d->victim && a->alive()) { castSpell(*d, SPELL_SLEEP, a->guid, nullptr, nowMs, false, 0); break; }
    }
    if (!kd_.eventAt || nowMs < kd_.eventAt) return;
    switch (kd_.point) {
        case 0: {   // the Mark of the Wild on those within 30 yd
            std::vector<Entity*> who;
            if (player_->alive() && std::hypot(player_->x - d->x, player_->y - d->y) < 30.0f) who.push_back(player_);
            for (Entity* bt : bots_) if (bt && bt->alive() && std::hypot(bt->x - d->x, bt->y - d->y) < 30.0f) who.push_back(bt);
            for (Entity* w : who) castSpell(*d, SPELL_MARK, w->guid, nullptr, nowMs, true, 0);
            resume();
            break;
        }
        case 7:
            if (kd_.phase == 0) {
                d->o = 5.86f;
                summon(MOB_DEVIATE_RAPTOR, -67.851196f, 214.383102f, -93.499001f);
                summon(MOB_DEVIATE_RAPTOR, -69.769707f, 211.342804f, -93.450737f);
                kd_.phase = 1; kd_.eventAt = nowMs + 2000;
            } else if (kd_.phase == 1) {
                if (kd_.attackers.empty()) { aiSay(*d, SAY_AFTER_1ST_TRASH, -1, nullptr); kd_.phase = 2; kd_.eventAt = nowMs + 5000; }
                else kd_.eventAt = nowMs + 1000;
            } else resume();
            break;
        case 15:
            if (kd_.phase == 0) { aiSay(*d, SAY_BEFORE_CIRCLE, -1, nullptr); kd_.phase = 1; kd_.eventAt = nowMs + 2000; }
            else if (kd_.phase == 1) {   // the cleansing: rooted, not fighting back
                d->reactState = 0; d->victim = d->target = 0;
                castSpell(*d, SPELL_CLEANSING, d->guid, nullptr, nowMs, false, 0);
                kd_.castEnd = nowMs + 15000;
                kd_.phase = 2; kd_.eventAt = nowMs + 15000;
            } else if (kd_.phase == 2) {
                for (int i = 0; i < 3; ++i) summon(MOB_DEVIATE_VIPER, kWcPos[i][0], kWcPos[i][1], kWcPos[i][2]);
                kd_.phase = 3; kd_.eventAt = nowMs + 1000;
            } else if (kd_.phase == 3) { d->reactState = 2; kd_.phase = 4; kd_.eventAt = nowMs + 1000; }
            else if (kd_.phase == 4) {
                if (!d->victim && !player_->victim && kd_.attackers.empty()) { aiSay(*d, SAY_AFTER_CIRCLE, -1, nullptr); d->noRegen = false; kd_.phase = 5; }
                kd_.eventAt = nowMs + 2000;
            } else resume();
            break;
        case 26: resume(); break;
        case 30: {
            d->reactState = 0;   // (OnCastWaypoint: no attack)
            d->victim = d->target = 0;
            switch (kd_.phase) {
                case 0: aiSay(*d, SAY_BEFORE_RITUAL, -1, nullptr); d->noRegen = true; kd_.phase = 1; kd_.eventAt = nowMs + 2000; break;
                case 1:
                    castSpell(*d, SPELL_AWAKENING, d->guid, nullptr, nowMs, true, 0);
                    aiSay(*d, EMOTE_DISCIPLE_1, -1, nullptr);
                    kd_.phase = 2; kd_.eventAt = nowMs + 4000;
                    break;
                case 2: if (nx) aiSay(*nx, EMOTE_NARALEX_1, -1, nullptr); kd_.phase = 3; kd_.eventAt = nowMs + 5000; break;
                case 3:
                    for (int i = 7; i < 10; ++i) summon(MOB_DEVIATE_MOCCASIN, kWcPos[i][0], kWcPos[i][1], kWcPos[i][2]);
                    kd_.phase = 4; kd_.eventAt = nowMs + 40000;
                    break;
                case 4:
                    for (int i = 3; i < 10; ++i) summon(MOB_NIGHTMARE_ECTOPLASM, kWcPos[i][0], kWcPos[i][1], kWcPos[i][2]);
                    kd_.phase = 5; kd_.eventAt = nowMs + 40000;
                    break;
                case 5: if (nx) aiSay(*nx, EMOTE_NARALEX_2, -1, nullptr); kd_.phase = 6; kd_.eventAt = nowMs + 10000; break;
                case 6: summon(MOB_MUTANUS, kWcPos[3][0], kWcPos[3][1], kWcPos[3][2]); kd_.phase = 7; kd_.eventAt = nowMs + 2000; break;
                case 7:
                    if (Entity* m = nearestOfEntry(MOB_MUTANUS, nx ? nx->x : d->x, nx ? nx->y : d->y, 100.0f)) aiSay(*d, SAY_MUTANUS_SPAWNED, -1, m);
                    kd_.phase = 8; kd_.eventAt = nowMs + 2000;
                    break;
                case 8:
                    if (instData(TYPE_MUTANUS) == DONE) {
                        if (nx) aiSay(*nx, SAY_NARALEX_AWAKEN, -1, nullptr);
                        removeAurasOf(*d, SPELL_AWAKENING, nowMs);
                        d->noRegen = false;
                        instData_[inst_.map][TYPE_DISCIPLE] = DONE;
                        kd_.phase = 9;
                    }
                    kd_.eventAt = nowMs + 2000;
                    break;
                case 9: aiSay(*d, SAY_DISCIPLE_FINAL, -1, nullptr); kd_.phase = 10; kd_.eventAt = nowMs + 5000; break;
                case 10: if (nx) aiSay(*nx, SAY_NARALEX_FINAL1, -1, nullptr); kd_.phase = 11; kd_.eventAt = nowMs + 8000; break;
                case 11:
                    if (nx) { aiSay(*nx, SAY_NARALEX_FINAL2, -1, nullptr); castSpell(*nx, SPELL_SHAPESHIFT, nx->guid, nullptr, nowMs, true, 0); }
                    castSpell(*d, SPELL_SHAPESHIFT, d->guid, nullptr, nowMs, true, 0);
                    kd_.phase = 12; kd_.eventAt = nowMs + 8000;
                    break;
                default: {   // they fly off and are gone (12 h)
                    if (nx) nx->despawnMs = nowMs + 3000;
                    const uint64_t dg = d->guid;
                    for (size_t i = 0; i < escorts_.size(); ++i) if (escorts_[i].npc == dg) { escorts_.erase(escorts_.begin() + (long)i); break; }
                    d->despawnMs = nowMs + 3000;
                    kd_.disciple = 0; kd_.eventAt = 0;
                    break;
                }
            }
            break;
        }
        default: kd_.eventAt = 0; break;
    }
}

void World::tickBelnistrasz(uint32_t nowMs) {
    Entity* bel = entity(kd_.belnistrasz);
    if (!bel || !bel->alive()) { kd_.belnistrasz = 0; kd_.ritual = -1; return; }
    Brain& b = brain(*bel, nowMs);
    // while the ritual goes on he does not fight back (AttackStart ignored, no combat movement); attacked: a line, once
    b.combatMovement = false; b.meleeAttack = false;
    if (bel->victim || [&]() { for (const Entity& o : pool_) if (o.used && o.objType == 3 && o.alive() && o.victim == bel->guid) return true; return false; }()) {
        if (!kd_.belAggro) { kd_.belAggro = true; aiSay(*bel, rng_.below(2) ? SAY_BEL_AGGRO_1 : SAY_BEL_AGGRO_2, -1, nullptr); }
    }
    bel->victim = bel->target = 0;
    if (nowMs < kd_.ritualAt) return;
    auto wave = [&]() {   // DoSummonRandom: an Idol Room Spawner at one of three places, its quilboar about it
        const float* p = kBelSpawner[rng_.below(3)];
        auto add = [&](uint32_t entry) {
            const float a = (float)rng_.below(628) / 100.0f;
            if (Entity* m = summonCreature(entry, p[0] + std::cos(a) * 2.0f, p[1] + std::sin(a) * 2.0f, p[2], p[3], 60000, nowMs)) {
                sendAt(*m, *bel);
                kd_.ritualMobs.push_back(m->guid);
            }
        };
        if (kd_.ritual > 7) { add(NPC_PLAGUEMAW); return; }
        add(NPC_BATTLE_BOAR); add(NPC_BATTLE_BOAR); add(NPC_QUILGUARD); add(NPC_GEOMANCER);
    };
    switch (kd_.ritual) {
        case 0: castSpell(*bel, SPELL_IDOL_SHUTDOWN, bel->guid, nullptr, nowMs, true, 0); kd_.ritualAt = nowMs + 1000; break;
        case 1: wave(); kd_.ritualAt = nowMs + 39000; break;
        case 2: wave(); kd_.ritualAt = nowMs + 20000; break;
        case 3: aiSay(*bel, SAY_BEL_3_MIN, -1, bel); kd_.ritualAt = nowMs + 20000; break;
        case 4: wave(); kd_.ritualAt = nowMs + 40000; break;
        case 5: wave(); aiSay(*bel, SAY_BEL_2_MIN, -1, bel); kd_.ritualAt = nowMs + 40000; break;
        case 6: wave(); kd_.ritualAt = nowMs + 20000; break;
        case 7: aiSay(*bel, SAY_BEL_1_MIN, -1, bel); kd_.ritualAt = nowMs + 40000; break;
        case 8: wave(); kd_.ritualAt = nowMs + 20000; break;
        case 9: aiSay(*bel, SAY_BEL_FINISH, -1, bel); kd_.ritualAt = nowMs + 3000; break;
        default: {   // the idol is out: the quest, his brazier, the fires gone; he walks on
            for (EscortRun& r : escorts_)
                if (r.npc == bel->guid && !r.completed) { if (questInLog(QUEST_EXTINGUISHING_THE_IDOL)) questEventHappens(QUEST_EXTINGUISHING_THE_IDOL); r.completed = true; }
            removeAurasOf(*bel, SPELL_IDOL_SHUTDOWN, nowMs);
            summonObject(GO_BRAZIER, 2577.196f, 947.0781f, 53.16757f, 2.356195f, 3600000, nowMs);
            for (Entity& o : goPool_)
                if (o.used && (o.entry == GO_OVEN_FIRE || o.entry == GO_MOUTH_FIRE || o.entry == GO_CUP_FIRE) && std::hypot(o.x - bel->x, o.y - bel->y) < 50.0f)
                    objectGone(o, nowMs);
            b.combatMovement = true; b.meleeAttack = true;
            b.wpWaitUntil = nowMs;
            kd_.ritual = -1; kd_.belnistrasz = 0;
            return;
        }
    }
    ++kd_.ritual;
}

}  // namespace offline
}  // namespace w3n
