// offline_mobs_wild.cpp - more vMaNGOS ScriptNames with no engine code (docs/PARITY_SCRIPTS_TRIAGE.md), round 3:
//   npc_mistress_nagmara (Blackrock Depths, with Rocknot's second walk: Potion of Love - the gossip once quest 4201 is
//   handed in, or the hand-in itself; she follows Rocknot, says her two lines, gives him the potion, they walk to the stair
//   under the bar and kiss for ever), npc_mission_possible_but_not_probable (Barrens: Venture Co. mobs that take an extra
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
constexpr uint32_t NPC_NAGMARA = 9500, NPC_ROCKNOT = 9503, GO_BAR_DOOR = 170571, QUEST_POTION_LOVE = 4201;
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
    if (!n.phase && !n.walking) return;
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
                nag->scriptFollowTarget = rock->guid;
                n.walking = true; n.walkIdx = -1; n.walkAt = nowMs + 2500;   // SetData(SPECIAL), then Start after its 2.5 s delay
            }
            break;
        case 4:   // the lovers face each other; the event is DONE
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

// ---------------------------------------------------------------- quest rewarded: Nagmara's potion quest
void World::mobsWildQuestRewarded(uint32_t id, Entity* ender, uint32_t nowMs) {
    if (id == QUEST_POTION_LOVE && ender && ender->objType == 3 && ender->entry == NPC_NAGMARA && ender->alive())
        nagmaraStart(*ender, nowMs);   // QuestRewarded_npc_mistress_nagmara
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

// ---------------------------------------------------------------- the tick
void World::tickMobsWild(uint32_t nowMs) {
    if (!player_ || !data_) return;
    tickNagmara(nowMs);
}

}  // namespace offline
}  // namespace w3n
