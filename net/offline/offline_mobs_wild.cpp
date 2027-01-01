// offline_mobs_wild.cpp - more vMaNGOS ScriptNames with no engine code (docs/PARITY_SCRIPTS_TRIAGE.md), round 3:
//   npc_mistress_nagmara (Blackrock Depths, with Rocknot's second walk: Potion of Love - the gossip once quest 4201 is
//   handed in, or the hand-in itself; she follows Rocknot, says her two lines, gives him the potion, they walk to the stair
//   under the bar and kiss for ever; TYPE_NAGMARA rides the instance save), npc_rocknot's quest-4295 barrel walk with
//   mob_phalanx and the bar patrol (blackrock_depths.cpp / instance_blackrock_depths.cpp), mob_maws (Azshara: the patrol
//   ronde round the Swirling Maelstrom, Rampage / Frenzy, Dark Water under 20 %, the 30 s no-damage reset, his death
//   broadcast), npc_mission_possible_but_not_probable (Barrens: Venture Co. mobs that take an extra
//   spell from a rogue's Garrote / Rupture / Eviscerate / Ambush).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t CF_TRIGGERED_W = 0x2u;   // CastFlags (aiTryCast)

// Blackrock Depths
constexpr uint32_t NPC_NAGMARA = 9500, NPC_ROCKNOT = 9503, NPC_PHALANX = 9502, GO_BAR_DOOR = 170571, QUEST_POTION_LOVE = 4201;
constexpr uint32_t QUEST_ROCKNOT_ALE = 4295, GO_KEG = 170607, GO_KEG_TRAP = 171941;
constexpr uint32_t TYPE_ROCKNOT = 2, TYPE_PATROL = 31, TYPE_PLUGGER = 34, MAP_BRD = 230;
constexpr uint32_t ENC_NOT_STARTED = 0, ENC_IN_PROGRESS = 1, ENC_DONE = 3;
constexpr int32_t SAY_GOT_BEER = 5172, SAY_MORE_BEER = 5166, SAY_BARREL_1 = 5167, SAY_BARREL_2 = 5168, SAY_BARREL_3 = 5169;
constexpr int32_t SAY_PISSED_1 = 5263, SAY_PISSED_2 = 5265, SAY_PISSED_3 = 5264, SAY_ROCKNOT_DESPAWN = 5281;
constexpr int32_t YELL_PHALANX = 5300, YELL_PATROL_1 = 5389, YELL_PATROL_2 = 5390;
constexpr uint32_t SPELL_DRUNKEN_RAGE = 14872, SPELL_THUNDERCLAP = 15588, SPELL_FIREBALL_VOLLEY = 15285, SPELL_MIGHTY_BLOW = 14099;
constexpr uint32_t SPELL_NAGMARA_VANISH = 15341;
constexpr uint32_t kBarPatrons[3] = {9545, 9547, 9554};
constexpr uint32_t TYPE_NAGMARA = 32;   // blackrock_depths.h (its slot 13 in the instance script's save)
constexpr uint32_t NOT_STARTED = 0, IN_PROGRESS = 1, DONE = 3, SPECIAL = 4;
constexpr uint32_t SAY_NAGMARA_1 = 5000, SAY_NAGMARA_2 = 5001, TEXTEMOTE_NAGMARA = 5002, TEXTEMOTE_ROCKNOT = 5003;
constexpr uint32_t SPELL_POTION_LOVE = 14928, SPELL_NAGMARA_ROCKNOT = 15064;
constexpr float kNagmaraHome[3] = {878.1779f, -222.0662f, -49.96714f};   // aPosNagmaraRocknot
// Rocknot's escort (script_waypoint 9503): point 0, then (the Nagmara branch, setCurrentWP(9)) points 9 to 33
struct RockPt { float x, y, z; uint32_t waitMs; };
constexpr RockPt kRock[] = {
    {885.185f, -194.007f, -43.4584f, 0},     {876.935f, -189.007f, -43.4584f, 0},   {885.185f, -194.007f, -43.4584f, 0},
    {869.124f, -202.852f, -43.7088f, 0},     {869.465f, -202.878f, -43.4588f, 0},   {864.244f, -210.826f, -43.459f, 0},
    {866.824f, -220.959f, -43.4472f, 0},     {867.074f, -221.959f, -43.4472f, 0},   {870.419f, -225.675f, -43.5566f, 2000},
    {872.169f, -227.425f, -43.5566f, 0},     {872.919f, -228.175f, -43.5566f, 0},   {875.919f, -230.925f, -43.5566f, 0},
    {876.919f, -230.175f, -43.5566f, 0},     {877.919f, -229.425f, -43.5566f, 0},   {882.395f, -225.949f, -46.7405f, 0},
    {885.895f, -223.699f, -49.2405f, 0},     {887.645f, -222.449f, -49.2405f, 0},   {885.937f, -223.351f, -49.2954f, 0},
    {887.437f, -222.351f, -49.2954f, 0},     {888.937f, -221.601f, -49.5454f, 0},   {887.687f, -220.101f, -49.5454f, 0},
    {886.687f, -218.851f, -49.5454f, 0},     {887.567f, -220.04f, -49.7059f, 0},    {886.567f, -218.79f, -49.7059f, 0},
    {886.067f, -218.29f, -49.7059f, 0},      {880.825f, -221.389f, -49.9562f, 1000}};
constexpr int kRockN = (int)(sizeof(kRock) / sizeof(kRock[0]));   // index 0 = point 0, index k = point k + 8
constexpr int kRockDoor = 8, kRockLast = kRockN - 1;              // point 16 opens the bar door; point 33 is the stair
constexpr RockPt kBarrel[] = {   // script_waypoint 9503 points 0-8 (the barrel walk; 9-33 are Nagmara's, in kRock)
    {885.185f, -194.007f, -43.4584f, 0}, {885.185f, -194.007f, -43.4584f, 0},
    {872.764f, -185.606f, -43.7037f, 5000}, {867.923f, -188.006f, -43.7037f, 5000},
    {863.296f, -190.795f, -43.7037f, 5000}, {856.14f, -194.653f, -43.7037f, 5000},
    {851.879f, -196.928f, -43.7037f, 15000}, {877.035f, -187.048f, -43.7037f, 0},
    {891.198f, -197.924f, -43.6204f, 0}};
constexpr int kBarrelN = (int)(sizeof(kBarrel) / sizeof(kBarrel[0]));

// the Barrens
constexpr uint32_t NPC_DRONE = 7310, NPC_PATROLLER = 7308, NPC_LOOKOUT = 7307, NPC_PUZIK = 7288;
constexpr uint32_t SPELL_JUGGLER_VEIN_RUPTURE = 10265, SPELL_LUNG_PUNCTURE = 10266, SPELL_SLUSH = 10267, SPELL_DECIMATE = 10268;
constexpr uint32_t FAMILY_ROGUE = 8;
constexpr uint64_t CF_ROGUE_GARROTE = 1ull << 8, CF_ROGUE_AMBUSH = 1ull << 9, CF_ROGUE_EVISCERATE = 1ull << 17, CF_ROGUE_RUPTURE = 1ull << 20;

inline float dist2dE(const Entity& a, const Entity& b) { return std::hypot(a.x - b.x, a.y - b.y); }
}  // namespace

// ---------------------------------------------------------------- Nagmara: DoPotionOfLoveIfCan
void World::nagmaraStart(Entity& nag, uint32_t nowMs) {
    (void)nowMs;
    if (nagmara_.phase || nagmara_.done) return;   // (the event runs once; its gossip is gone with her flags)
    Entity* rock = nullptr;
    for (Entity& e : pool_) if (e.used && e.objType == 3 && e.entry == NPC_ROCKNOT && e.alive()) { rock = &e; break; }
    if (!rock) return;   // no Rocknot in the instance: nothing happens
    nag.npcFlags &= ~3u;      // UNIT_NPC_FLAG_GOSSIP | UNIT_NPC_FLAG_QUESTGIVER
    rock->npcFlags &= ~2u;    // Rocknot is no quest giver meanwhile
    emit(SimEvent::UnitField, nag.guid, 0, 147, (int32_t)nag.npcFlags, 0, 0);
    emit(SimEvent::UnitField, rock->guid, 0, 147, (int32_t)rock->npcFlags, 0, 0);
    nagmara_ = NagmaraEvent();
    nagmara_.nagmara = nag.guid; nagmara_.rocknot = rock->guid;
    nagmara_.phase = 1;
    nag.scriptFollowTarget = rock->guid; nag.scriptFollowDist = 2.0f; nag.scriptFollowAngle = 0.0f; nag.scriptFollowAny = true;   // MoveFollow(Rocknot, 2, 0)
}

void World::tickNagmara(uint32_t nowMs) {
    NagmaraEvent& n = nagmara_;
    if (!n.phase && !n.walking) {
        // instance_blackrock_depths Load / OnObjectCreate: TYPE_NAGMARA is in the instance
        // save (instData_, exported with the bound instance), so it outlives the session.
        // DONE re-opens the bar door on the way back in (the lovers themselves stand at
        // their spawns again with their flags, as upstream, and the event can run again);
        // IN_PROGRESS loads as NOT_STARTED; SPECIAL survives the load and Rocknot's
        // UpdateEscortAI starts the walk from it.
        const auto mi = instData_.find(MAP_BRD);
        const uint32_t saved = mi != instData_.end() && mi->second.count(TYPE_NAGMARA) ? mi->second.at(TYPE_NAGMARA) : NOT_STARTED;
        if (saved == DONE && !n.doorRestored) {
            for (Entity& go : goPool_)
                if (go.used && go.entry == GO_BAR_DOOR) { if (go.goState != 0) setObjectState(go, 0); n.doorRestored = true; }
        } else if (saved == IN_PROGRESS && !n.done) {
            instData_[MAP_BRD][TYPE_NAGMARA] = NOT_STARTED;   // Load: IN_PROGRESS -> NOT_STARTED
        } else if (saved == SPECIAL) {
            Entity* nag = nullptr;
            for (Entity& e : pool_) if (e.used && e.objType == 3 && e.entry == NPC_NAGMARA && e.alive()) { nag = &e; break; }
            if (nag) nagmaraStart(*nag, nowMs);   // (the walk itself is set going below, in phase 3's place)
            if (nagmara_.phase == 1) {
                nagmara_.phase = 0;
                nagmara_.walking = true; nagmara_.walkIdx = -1; nagmara_.walkAt = nowMs;
                instData_[MAP_BRD][TYPE_NAGMARA] = IN_PROGRESS;
            }
        }
        return;
    }
    Entity* nag = entity(n.nagmara);
    Entity* rock = entity(n.rocknot);
    if (!nag || !rock || !nag->used || !rock->used || !nag->alive() || !rock->alive()) {   // (one is gone: the instance left / reset)
        n = NagmaraEvent();
        return;
    }
    auto face = [&](Entity& a, const Entity& b) { a.o = std::atan2(b.y - a.y, b.x - a.x); };
    // Rocknot's walk (npc_rocknotAI: SPECIAL -> IN_PROGRESS, Start; point 0 jumps to point 9; point 16 opens the bar door;
    // point 33 stops him and hands Nagmara her spot under the stair)
    if (n.walking && nowMs >= n.walkAt) {
        Brain& b = brain(*rock, nowMs);
        if (n.walkIdx < 0) {   // Start: the first point is point 0
            instData_[MAP_BRD][TYPE_NAGMARA] = IN_PROGRESS;   // Rocknot's UpdateEscortAI takes SPECIAL to IN_PROGRESS
            n.walkIdx = 0;
            b.scriptMove = 1; b.scriptHasZ = false; b.scriptX = kRock[0].x; b.scriptY = kRock[0].y; b.scriptZ = kRock[0].z;
            n.arrived = false;
        } else if (b.scriptMove == 2 || (!rock->moving && b.scriptMove == 1 && std::hypot(rock->x - b.scriptX, rock->y - b.scriptY) <= 1.0f)) {
            if (!n.arrived) {
                n.arrived = true;
                n.walkAt = nowMs + kRock[n.walkIdx].waitMs;
                if (n.walkIdx == kRockDoor) {   // WaypointReached(16): the bar's back door opens, when it is closed
                    if (Entity* d = nearestGo(GO_BAR_DOOR, rock->x, rock->y, 40.0f); d && d->goState != 0) setObjectState(*d, 0);
                    nag->scriptFollowTarget = rock->guid;
                }
                if (n.walkIdx == kRockLast) {   // WaypointReached(33): Nagmara to her spot, phase 4; he stays
                    nag->scriptFollowTarget = 0;
                    Brain& nb = brain(*nag, nowMs);
                    nb.scriptMove = 1; nb.scriptHasZ = false; nb.scriptX = kNagmaraHome[0]; nb.scriptY = kNagmaraHome[1]; nb.scriptZ = kNagmaraHome[2];
                    n.phase = 4; n.timerAt = nowMs + 5000;
                    n.walking = false;
                    b.scriptMove = 2; rock->moving = false;
                    return;
                }
            } else if (nowMs >= n.walkAt) {
                n.walkIdx = n.walkIdx == 0 ? 1 : n.walkIdx + 1;   // point 0 -> point 9 -> ... -> point 33
                n.arrived = false;
                b.scriptMove = 1; b.scriptHasZ = false;
                b.scriptX = kRock[n.walkIdx].x; b.scriptY = kRock[n.walkIdx].y; b.scriptZ = kRock[n.walkIdx].z;
            }
        } else if (b.scriptMove == 0) {
            b.scriptMove = 1; b.scriptHasZ = false; b.scriptX = kRock[n.walkIdx].x; b.scriptY = kRock[n.walkIdx].y; b.scriptZ = kRock[n.walkIdx].z;
        }
    }
    if (nowMs < n.timerAt) return;
    n.timerAt = 0;
    switch (n.phase) {
        case 1:   // Nagmara is moving towards Rocknot
            if (dist2dE(*nag, *rock) <= 5.0f) {
                nag->scriptFollowTarget = 0; nag->moving = false;   // MoveIdle
                face(*nag, *rock); face(*rock, *nag);
                aiSay(*nag, (int32_t)SAY_NAGMARA_1, -1, player_);
                n.phase = 2; n.timerAt = nowMs + 5000;
            } else {
                nag->scriptFollowTarget = rock->guid;
            }
            break;
        case 2:   // she "seduces" Rocknot
            aiSay(*nag, (int32_t)SAY_NAGMARA_2, -1, player_);
            n.phase = 3; n.timerAt = nowMs + 4000;
            break;
        case 3:   // the potion; Rocknot's escort takes over from here
            if (!data_ || !data_->spellInfo(SPELL_POTION_LOVE) || aiTryCast(*nag, nag, SPELL_POTION_LOVE, 0, 100, nowMs) == 0) {
                n.phase = 0;
                instData_[MAP_BRD][TYPE_NAGMARA] = SPECIAL;   // SetData(TYPE_NAGMARA, SPECIAL): Rocknot starts from this
                nag->scriptFollowTarget = rock->guid;
                n.walking = true; n.walkIdx = -1; n.walkAt = nowMs + 2500;   // SetData(SPECIAL), then Start after its 2.5 s delay
            }
            break;
        case 4:   // the lovers face each other; the event is DONE
            instData_[MAP_BRD][TYPE_NAGMARA] = DONE;   // SetData(TYPE_NAGMARA, DONE): the save upstream writes
            face(*nag, *rock); face(*rock, *nag);
            n.timerAt = nowMs + 4000;
            n.phase = 5;
            n.done = true;
            break;
        case 5:   // under the stair, kissing (this phase repeats endlessly)
            aiSay(*nag, (int32_t)TEXTEMOTE_NAGMARA, -1, player_);
            aiSay(*rock, (int32_t)TEXTEMOTE_ROCKNOT, -1, player_);
            if (data_ && data_->spellInfo(SPELL_NAGMARA_ROCKNOT)) {
                aiTryCast(*nag, nag, SPELL_NAGMARA_ROCKNOT, 0, 100, nowMs);
                aiTryCast(*rock, rock, SPELL_NAGMARA_ROCKNOT, CF_TRIGGERED_W, 100, nowMs);   // pRocknot->CastSpell(self, spell, false)
            }
            n.timerAt = nowMs + 12000;
            break;
        default: break;
    }
}

// ---------------------------------------------------------------- gossip (Nagmara: after quest 4201, the potion)
const char* World::mobsWildGossipText(const Entity& e) const {
    if (e.entry == NPC_NAGMARA && e.alive() && !nagmara_.phase && !nagmara_.walking && !nagmara_.done &&
        std::binary_search(questsDone_.begin(), questsDone_.end(), QUEST_POTION_LOVE))
        return "Why don't you and Rocknot go find somewhere private...";   // GOSSIP_ITEM_NAGMARA (broadcast text 5040)
    return nullptr;
}

bool World::mobsWildGossipSelect(Entity& e, uint32_t nowMs) {
    if (!mobsWildGossipText(e)) return false;
    nagmaraStart(e, nowMs);
    return true;
}


// ---------------------------------------------------------------- Rocknot's barrel walk, Phalanx, the patrol
namespace {
uint32_t barDataOf(const World& w, uint32_t type) {
    auto m = w.instData_.find(MAP_BRD);
    if (m == w.instData_.end()) return ENC_NOT_STARTED;
    auto t = m->second.find(type);
    return t == m->second.end() ? ENC_NOT_STARTED : t->second;
}
}  // namespace

void World::phalanxActivate(Entity& ph, uint32_t nowMs) {
    BarEvent& b = bar_;
    if (b.phalanxActive || !ph.alive()) return;   // mob_phalanxAI::Activate runs once
    b.phalanxActive = true; b.phalanx = ph.guid; b.phalanxMove = 1;
    const uint32_t plugger = barDataOf(*this, TYPE_PLUGGER);
    if (plugger == ENC_DONE || plugger == ENC_IN_PROGRESS) {
        b.patrolAt = nowMs + 10000;               // m_uiCallPatrolTimer
        instData_[MAP_BRD][TYPE_PLUGGER] = ENC_DONE;
    }
    aiSay(ph, YELL_PHALANX, 14, nullptr);
    ph.homeX = 868.122f; ph.homeY = -223.884f; ph.homeZ = -43.695f; ph.homeO = 2.06059f;
    ph.faction = 14; emit(SimEvent::UnitField, ph.guid, 0, 35, 14, 0, 0);
    Brain& br = brain(ph, nowMs);
    br.scriptMove = 1; br.scriptHasZ = false; br.scriptX = 865.555f; br.scriptY = -219.056f; br.scriptZ = -43.70f;
    b.thunderAt = nowMs + 12000; b.volleyAt = nowMs + 15000; b.blowAt = nowMs + 15000;
}

void World::pluggerDiedBar(uint32_t nowMs) {
    instData_[MAP_BRD][TYPE_PLUGGER] = ENC_IN_PROGRESS;
    for (Entity& p : pool_)   // the patrons turn hostile and stand
        if (p.used && p.objType == 3 && p.alive() &&
            std::find(std::begin(kBarPatrons), std::end(kBarPatrons), p.entry) != std::end(kBarPatrons)) {
            p.faction = 54; emit(SimEvent::UnitField, p.guid, 0, 35, 54, 0, 0);   // Dark Iron
            if (p.standState) setStandState(p, 0);
        }
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive()) continue;
        if (e.entry == NPC_ROCKNOT) {
            if (!hasAuraFrom(e, SPELL_NAGMARA_ROCKNOT)) aiSay(e, SAY_ROCKNOT_DESPAWN, -1, player_);
            e.despawnMs = nowMs + 1;
        } else if (e.entry == NPC_NAGMARA) {
            if (data_ && data_->spellInfo(SPELL_NAGMARA_VANISH)) aiTryCast(e, &e, SPELL_NAGMARA_VANISH, CF_TRIGGERED_W, 100, nowMs);
            e.despawnMs = nowMs + 1000;
        }
    }
    nagmara_ = NagmaraEvent();
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.entry == NPC_PHALANX && e.alive()) { phalanxActivate(e, nowMs); break; }
}

void World::tickRocknotBar(uint32_t nowMs) {
    BarEvent& b = bar_;
    Entity* rock = entity(b.rocknot);
    // the hand-in emote timer: cheer for beers 1-2, the barrel walk on the third
    if (b.emoteAt && nowMs >= b.emoteAt) {
        b.emoteAt = 0;
        if (rock && rock->alive()) {
            if (b.ale >= 3) {
                aiSay(*rock, SAY_MORE_BEER, -1, player_);
                b.walking = true; b.walkIdx = -1; b.arrived = false; b.walkAt = nowMs;
            } else creatureEmote(*rock, 4);   // EMOTE_ONESHOT_CHEER
        }
    }
    // the escort walk, points 0-8
    if (b.walking && rock && rock->alive() && nowMs >= b.walkAt) {
        Brain& br = brain(*rock, nowMs);
        auto goTo = [&](int idx) {
            b.walkIdx = idx; b.arrived = false;
            br.scriptMove = 1; br.scriptHasZ = false;
            br.scriptX = kBarrel[idx].x; br.scriptY = kBarrel[idx].y; br.scriptZ = kBarrel[idx].z;
        };
        if (b.walkIdx < 0) goTo(0);
        else if (br.scriptMove == 2 || (!rock->moving && br.scriptMove == 1 &&
                 std::hypot(rock->x - br.scriptX, rock->y - br.scriptY) <= 1.0f)) {
            if (!b.arrived) {
                b.arrived = true;
                b.walkAt = nowMs + kBarrel[b.walkIdx].waitMs;
                switch (b.walkIdx) {   // WaypointReached
                    case 2: case 5: aiSay(*rock, SAY_BARREL_1, -1, player_); break;
                    case 3: case 4: aiSay(*rock, SAY_BARREL_2, -1, player_); break;
                    case 6:
                        if (data_ && data_->spellInfo(SPELL_DRUNKEN_RAGE))
                            aiTryCast(*rock, rock, SPELL_DRUNKEN_RAGE, CF_TRIGGERED_W, 100, nowMs);
                        b.breakKegAt = nowMs + 2000;
                        break;
                    case 8:   // home: the escort pauses, facing his spot
                        b.walking = false; br.scriptMove = 2; rock->moving = false; rock->o = 3.21141f;
                        break;
                    default: break;
                }
            } else if (nowMs >= b.walkAt && b.walkIdx + 1 < kBarrelN) goTo(b.walkIdx + 1);
        } else if (br.scriptMove == 0) goTo(b.walkIdx);
    }
    // the keg breaks, then the door and the trap, then the bar reacts
    if (b.breakKegAt && nowMs >= b.breakKegAt) {
        b.breakKegAt = 0; b.doorAt = nowMs + 1000; b.reactAt = nowMs + 5000;
        if (Entity* keg = nearestGo(GO_KEG, 848.3f, -197.2f, 40.0f)) setObjectState(*keg, 0);   // GO_STATE_ACTIVE
    }
    if (b.doorAt && nowMs >= b.doorAt) {
        b.doorAt = 0;
        if (Entity* door = nearestGo(GO_BAR_DOOR, 870.7f, -228.9f, 60.0f); door && door->goState == 1)
            setObjectState(*door, 2);   // GO_STATE_ACTIVE_ALTERNATIVE, when closed
        if (rock && rock->alive()) aiSay(*rock, SAY_BARREL_3, -1, player_);
        if (Entity* trap = nearestGo(GO_KEG_TRAP, 848.1f, -194.9f, 40.0f)) setObjectState(*trap, 0);
    }
    if (b.reactAt && nowMs >= b.reactAt) {
        b.reactAt = 0;
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.entry == NPC_PHALANX && e.alive()) { phalanxActivate(e, nowMs); break; }
        instData_[MAP_BRD][TYPE_ROCKNOT] = ENC_DONE;
        for (Entity& p : pool_) {   // patrons near the barrel complain (18 yd of the trap, not below it)
            if (!p.used || p.objType != 3 || !p.alive() ||
                std::find(std::begin(kBarPatrons), std::end(kBarPatrons), p.entry) == std::end(kBarPatrons)) continue;
            if (std::hypot(p.x - 848.1f, p.y + 194.9f) > 18.0f || p.z <= -43.7f - 1.0f) continue;
            const uint32_t roll = rng_.below(5);
            aiSay(p, roll < 2 ? SAY_PISSED_1 : roll < 4 ? SAY_PISSED_2 : SAY_PISSED_3, -1, player_);
        }
    }
    // Phalanx: walk to his post, then his fight timers
    if (b.phalanxActive) if (Entity* ph = entity(b.phalanx); ph && ph->alive()) {
        Brain& br = brain(*ph, nowMs);
        if (b.phalanxMove == 1 && (br.scriptMove == 2 ||
            (!ph->moving && br.scriptMove == 1 && std::hypot(ph->x - br.scriptX, ph->y - br.scriptY) <= 1.0f))) {
            b.phalanxMove = 2;
            br.scriptMove = 1; br.scriptHasZ = false; br.scriptX = ph->homeX; br.scriptY = ph->homeY; br.scriptZ = ph->homeZ;
        } else if (b.phalanxMove == 2 && (br.scriptMove == 2 ||
                   (!ph->moving && br.scriptMove == 1 && std::hypot(ph->x - br.scriptX, ph->y - br.scriptY) <= 1.0f))) {
            b.phalanxMove = 0; br.scriptMove = 2; ph->moving = false; ph->o = ph->homeO;
        }
        Entity* victim = entity(ph->victim);
        if (victim && victim->alive() && !br.evading) {
            if (nowMs >= b.thunderAt && aiTryCast(*ph, ph, SPELL_THUNDERCLAP, 0, 100, nowMs) == 0) b.thunderAt = nowMs + 10000;
            if (ph->maxHp && ph->hp * 100 < (int32_t)ph->maxHp * 51 && nowMs >= b.volleyAt &&
                aiTryCast(*ph, victim, SPELL_FIREBALL_VOLLEY, 0, 100, nowMs) == 0) b.volleyAt = nowMs + 15000;
            if (nowMs >= b.blowAt && aiTryCast(*ph, victim, SPELL_MIGHTY_BLOW, 0, 100, nowMs) == 0) b.blowAt = nowMs + 10000;
        }
    }
    // the bar patrol, 10 s after Phalanx was called
    if (b.patrolAt && nowMs >= b.patrolAt) {
        b.patrolAt = 0; b.patrolStage = 1; b.patrolYellAt = nowMs + 20000;   // fallback if the walk stalls
        instData_[MAP_BRD][TYPE_PATROL] = ENC_IN_PROGRESS;
        if (Entity* door = nearestGo(GO_BAR_DOOR, 870.7f, -228.9f, 60.0f); door && door->goState != 0)
            setObjectState(*door, 0);
        auto jitter = [&] { return (float)rng_.below(401) / 100.0f - 2.0f; };
        const struct { uint32_t entry; } kPatrol[3] = {{8911}, {8895}, {8895}};
        for (const auto& m : kPatrol) {
            Entity* e = summonCreature(m.entry, 872.706f + jitter(), -232.549f + jitter(), -43.7525f, 0, 0, nowMs);
            if (!e) continue;
            e->homeX = 865.565f + jitter(); e->homeY = -219.747f + jitter(); e->homeZ = -43.7033f; e->homeO = 0;
            Brain& br = brain(*e, nowMs);
            br.scriptMove = 1; br.scriptHasZ = false; br.scriptX = e->homeX; br.scriptY = e->homeY; br.scriptZ = e->homeZ;
            if (m.entry == 8895 && !b.patrolOfficer) b.patrolOfficer = e->guid;
        }
    }
    if (b.patrolStage == 1) {
        Entity* off = entity(b.patrolOfficer);
        const bool arrived = off && std::hypot(off->x - 865.565f, off->y + 219.747f) <= 4.0f;
        if (arrived || nowMs >= b.patrolYellAt) {
            if (off && off->alive()) aiSay(*off, YELL_PATROL_1, 14, nullptr);
            b.patrolStage = 2; b.patrolYellAt = nowMs + 3000;
        }
    } else if (b.patrolStage == 2 && nowMs >= b.patrolYellAt) {
        if (Entity* off = entity(b.patrolOfficer); off && off->alive()) aiSay(*off, YELL_PATROL_2, 14, nullptr);
        b.patrolStage = 0;
        instData_[MAP_BRD][TYPE_PATROL] = ENC_DONE;
    }
}

// ---------------------------------------------------------------- quest rewarded: Nagmara's potion quest
void World::mobsWildQuestRewarded(uint32_t id, Entity* ender, uint32_t nowMs) {
    if (id == QUEST_POTION_LOVE && ender && ender->objType == 3 && ender->entry == NPC_NAGMARA && ender->alive())
        nagmaraStart(*ender, nowMs);   // QuestRewarded_npc_mistress_nagmara
    if (id == QUEST_ROCKNOT_ALE && ender && ender->objType == 3 && ender->entry == NPC_ROCKNOT && ender->alive()) {
        // QuestRewarded_npc_rocknot: each hand-in is a beer; the third (GetData SPECIAL) starts the barrel walk
        if (barDataOf(*this, TYPE_ROCKNOT) == ENC_DONE || bar_.ale >= 3) return;
        if (barDataOf(*this, TYPE_ROCKNOT) == ENC_NOT_STARTED && !bar_.walking) bar_.ale = 0;   // a fresh instance
        instData_[MAP_BRD][TYPE_ROCKNOT] = ENC_IN_PROGRESS;
        if (player_) ender->o = std::atan2(player_->y - ender->y, player_->x - ender->x);
        aiSay(*ender, SAY_GOT_BEER, -1, player_);
        bar_.rocknot = ender->guid;
        bar_.emoteAt = nowMs + 1500;
        ++bar_.ale;
    }
}

// ---------------------------------------------------------------- a spell that hit a creature: Mission: Possible But Not Probable
void World::mobsWildSpellHit(Entity& target, uint32_t spell, uint32_t nowMs) {
    if (target.objType != 3 || !target.alive() || !data_) return;
    uint32_t cast = 0;
    const SpellInfo* s = data_->spellInfo(spell);
    if (!s || s->family != FAMILY_ROGUE) return;
    switch (target.entry) {
        case NPC_DRONE: if (s->familyFlags & (CF_ROGUE_GARROTE | CF_ROGUE_AMBUSH)) cast = SPELL_JUGGLER_VEIN_RUPTURE; break;
        case NPC_PATROLLER: if (s->familyFlags & CF_ROGUE_RUPTURE) cast = SPELL_LUNG_PUNCTURE; break;
        case NPC_LOOKOUT: if (s->familyFlags & CF_ROGUE_EVISCERATE) cast = SPELL_SLUSH; break;
        case NPC_PUZIK: if (s->familyFlags & CF_ROGUE_AMBUSH) cast = SPELL_DECIMATE; break;
        default: return;
    }
    if (cast && data_->spellInfo(cast)) aiTryCast(target, &target, cast, 0, 100, nowMs);   // DoCastSpellIfCan(self, spellId)
}

// ---------------------------------------------------------------- Maws (mob_maws, Azshara)
// The giant shark of the Blue Scepter Shard, summoned at the Swirling Maelstrom. Until now
// only the extracted spell list ran him: Frenzy every 25 s and Dark Water every 15 s from
// the pull, at any health. The script's own timers, patrol and reset are hand-run here and
// the extracted copies are stripped each tick, as with the Shade of Jin'do.
namespace {
constexpr uint32_t NPC_MAWS = 15571;
constexpr uint32_t SPELL_DARK_WATER = 25743, SPELL_FRENZY = 19812, SPELL_RAMPAGE = 25744;
constexpr int32_t EMOTE_THE_BEAST_RETURNS = 11160;
constexpr uint32_t FACTION_MONSTER = 14;
// ronde[]: the out-of-combat patrol round the maelstrom (point 0 is never used)
constexpr float kRonde[][3] = {
    {3525.413330f, -6673.905273f, -20.0f}, {3561.725098f, -6647.203613f, -7.5f}, {3569.491211f, -6601.534668f, -7.5f},
    {3567.581787f, -6601.534668f, -7.5f},  {3556.089844f, -6580.337402f, -7.5f}, {3535.929199f, -6566.029785f, -7.5f},
    {3512.707275f, -6560.118164f, -7.5f},  {3481.141113f, -6564.093262f, -7.5f}, {3471.087158f, -6577.640137f, -7.5f},
    {3457.589844f, -6601.105957f, -7.5f},  {3455.857666f, -6626.840820f, -7.5f}, {3464.808838f, -6650.078613f, -7.5f},
    {3482.844238f, -6667.317383f, -7.5f},  {3506.620361f, -6675.020020f, -7.5f}, {3525.413330f, -6673.905273f, -7.5f}};
}  // namespace

void World::tickMaws(uint32_t nowMs) {
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.entry != NPC_MAWS || !e.alive()) continue;
        kdStripExtracted(e, SPELL_FRENZY, nowMs);
        kdStripExtracted(e, SPELL_DARK_WATER, nowMs);
        MawsAux& a = maws_[e.guid];
        Brain& b = brain(e, nowMs);
        auto reset = [&]() {   // mob_mawsAI::Reset
            a.phaseTwo = false;
            a.inCombat = false;
            if (auto it = spellState_.find(e.guid); it != spellState_.end()) {
                UnitSpellState& st = it->second;
                for (int i = st.auraCount - 1; i >= 0; --i) removeEngineAura(e, i, false, nowMs);   // RemoveAllAuras
                st.castSpell = st.channelSpell = 0;
                st.auraFieldsDirty = true;
                recalcStats(e);
            }
            e.victim = e.target = 0;
            e.threatCount = 0;   // DeleteThreatList
            e.playerDmgTaken = e.otherDmgTaken = 0; e.partyTapped = false;   // CombatStop: SetLootRecipient(nullptr)
            b.inCombat = false; b.evading = false;
            a.leaveAt = nowMs + 30000;
            a.rampageMax = 120000;
            a.rampageAt = nowMs + (20 + rng_.below(101)) * 1000;   // urand(20, 120) s
            a.frenzyMax = 25000;
            a.frenzyAt = nowMs + 25000;
            a.darkWaterAt = nowMs + 15000;
            a.outSince = nowMs;   // the timers above only count down in combat (UpdateAI)
            a.lastHp = e.hp;
            b.runMode = e.faction == FACTION_MONSTER ? 0 : 1;   // SetWalk(faction == FACTION_MONSTER)
            b.scriptMove = 1; b.scriptHasZ = true;
            b.scriptX = kRonde[a.lastWp][0]; b.scriptY = kRonde[a.lastWp][1]; b.scriptZ = kRonde[a.lastWp][2];
        };
        if (!a.init) { a.init = true; reset(); continue; }   // the constructor: LastWayPoint 2, then Reset
        if (e.hp < a.lastHp) a.leaveAt = nowMs + 30000;   // DamageTaken: 30 s without a hit and he leaves combat
        a.lastHp = e.hp;
        if (!a.inCombat) {
            if (e.victim) {   // UpdateAI out of combat: a victim puts him in combat; the timers
                // were frozen on patrol, so shift their deadlines by the time spent out
                const uint32_t shift = nowMs - a.outSince;
                a.rampageAt += shift; a.frenzyAt += shift; a.darkWaterAt += shift; a.leaveAt += shift;
                a.inCombat = true;
                b.scriptMove = 0;   // the patrol point gives way to the chase
                e.moving = false;
            } else {
                // MovementInform: point to point round the ronde; at 14 he turns monster
                // (TEMPFACTION_RESTORE_RESPAWN) and heads back to point 1
                if (b.scriptMove == 2 || (b.scriptMove == 1 && !e.moving &&
                        std::hypot(e.x - b.scriptX, e.y - b.scriptY) <= 1.0f)) {
                    if (a.lastWp == 14) {
                        if (e.faction != FACTION_MONSTER) setFactionOf(e, FACTION_MONSTER);
                        a.lastWp = 1;
                    } else if (a.lastWp < 14) {
                        ++a.lastWp;
                    }
                    b.runMode = e.faction == FACTION_MONSTER ? 0 : 1;
                    b.scriptMove = 1; b.scriptHasZ = true;
                    b.scriptX = kRonde[a.lastWp][0]; b.scriptY = kRonde[a.lastWp][1]; b.scriptZ = kRonde[a.lastWp][2];
                } else if (b.scriptMove == 0) {
                    b.scriptMove = 1; b.scriptHasZ = true;
                    b.scriptX = kRonde[a.lastWp][0]; b.scriptY = kRonde[a.lastWp][1]; b.scriptZ = kRonde[a.lastWp][2];
                }
                continue;
            }
        }
        // in combat
        Entity* v = entity(e.victim);
        if (!v || !v->alive() || nowMs >= a.leaveAt) { reset(); continue; }
        if (!a.phaseTwo && e.maxHp && e.hp * 100 < (int32_t)e.maxHp * 20) {   // GetHealthPercent() < 20
            a.phaseTwo = true;
            a.rampageMax = 12000;
            a.frenzyMax = 15000;
            if (a.rampageAt > nowMs + a.rampageMax) a.rampageAt = nowMs + a.rampageMax;
            if (a.frenzyAt > nowMs + a.frenzyMax) a.frenzyAt = nowMs + a.frenzyMax;
            a.darkWaterAt = nowMs + 15000;   // DarkWaterTimer only counts down in phase two
        }
        if (nowMs >= a.rampageAt) {
            aiTryCast(e, v, SPELL_RAMPAGE, 0, 100, nowMs);   // DoCastSpellIfCan(victim, SPELL_RAMPAGE), result ignored
            if (!a.phaseTwo) a.rampageMax = (20 + rng_.below(101)) * 1000;   // urand(20, 120) s, rolled after the cast
            a.rampageAt = nowMs + a.rampageMax;
        }
        if (nowMs >= a.frenzyAt) {
            aiTryCast(e, &e, SPELL_FRENZY, 0, 100, nowMs);
            a.frenzyAt = nowMs + a.frenzyMax;
        }
        if (a.phaseTwo && nowMs >= a.darkWaterAt) {
            aiTryCast(e, &e, SPELL_DARK_WATER, 0, 100, nowMs);
            a.darkWaterAt = nowMs + 15000;
        }
    }
}

void World::mawsDied(Entity& e, uint32_t nowMs) {
    (void)nowMs;
    if (e.entry != NPC_MAWS) return;
    maws_.erase(e.guid);
    // JustDied: SendBroadcastTextToWorld(EMOTE_THE_BEAST_RETURNS). (Deleting the Bay of
    // Storms object beside him is the go_bay_of_storms side, not done here.)
    aiSay(e, EMOTE_THE_BEAST_RETURNS, -1, player_);
}

// ---------------------------------------------------------------- the tick
void World::tickMobsWild(uint32_t nowMs) {
    if (!player_ || !data_) return;
    tickNagmara(nowMs);
    tickMaws(nowMs);
    tickRocknotBar(nowMs);
}

}  // namespace offline
}  // namespace w3n
