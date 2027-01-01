// offline_escorts.cpp - the four escorts vMaNGOS scripts in C++ that the generic escort (ESCT / ESC2) cannot carry alone.
//
//   Shakes O'Breen (arathi_highlands.cpp npc_shakes_o_breen, "Death From Below" 667): he stays where he stands. Every 20 s the
//   Daggerspine naga come out of the sea - two raiders and a sorceress, two raiders, then (after his shout) two raiders and a
//   sorceress again - and go for him; once the third wave is dead the quest is done and he is a quest giver again.
//   Captured Arko'narin (felwood.cpp npc_captured_arkonarin, "Rescue From Jaedenar" 5203): the cage opens, at her chest she
//   kneels, strengthens herself and changes into Arko'narin, Jaedenar legionnaires ambush, Trey Lightforge's spirit waits at
//   the top; she fights with Mortal Strike and Cleave once she has her gear.
//   Cork Gizelton (desolace.cpp npc_cork_gizelton, "Bodyguard for Hire" 5821 / "Gizelton Caravan" 5943): the caravan of two
//   kodos, Rigger and Cork walks its round of Desolace for ever - camps (a vendor out for ten minutes), calls for a bodyguard,
//   and when one takes the quest it is ambushed three times on the way to the Kolkar village or Mannoroc Coven.
//   The Plains Vision (mulgore.cpp npc_plains_vision): Inducing Vision (Water of the Seers) calls it; it walks its path alone
//   and is gone at the end.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
// ---- Shakes O'Breen
constexpr uint32_t NPC_SHAKES = 2610, NPC_DAGGERSPINE_RAIDER = 2595, NPC_DAGGERSPINE_SORCERESS = 2596, QUEST_DEATH_FROM_BELOW = 667;
constexpr int32_t BREEN_YELL_1 = 6372, NAGA_YELL_1 = 854, BREEN_SAY_2 = 863;
constexpr float kNagaCoord[4][4] = {
    {-2154.049f, -1969.738f, 15.371f, 5.54f}, {-2157.606f, -1972.530f, 15.552f, 5.54f},
    {-2157.533f, -1968.904f, 15.410f, 5.54f}, {-2109.839f, -2017.029f, 6.0080f, 5.54f}};

// ---- Captured Arko'narin
constexpr uint32_t NPC_ARKO_CAPTURED = 11016, NPC_ARKO_NARIN = 11018, NPC_SPIRIT_TREY = 11141, NPC_JAEDENAR_LEGIONNAIRE = 9862;
constexpr uint32_t QUEST_RESCUE_JAEDENAR = 5203, GO_ARKONARIN_CHEST = 176225, GO_ARKONARIN_CAGE = 176306;
constexpr uint32_t SPELL_MORTAL_STRIKE = 16856, SPELL_CLEAVE = 15496;
constexpr int32_t SAY_TREY_BETRAYER = 6466, SAY_TREY_ATTACK = 6802, SAY_AGGRO_ARKO = 6801;
constexpr uint32_t FACTION_ESCORT_N_NEUTRAL_ACTIVE = 250, FACTION_ESCORT_N_FRIEND_ACTIVE = 495;
constexpr uint32_t EMOTE_ONESHOT_KNEEL = 68;
constexpr uint32_t UF_FLAGS = 46, UNIT_FLAG_IMMUNE_TO_NPC = 0x200u;

// ---- Cork Gizelton
constexpr uint32_t NPC_RIGGER = 11626, NPC_CORK = 11625, NPC_SUPER_SELLER_680 = 12246, NPC_VENDOR_TRON_1000 = 12245, NPC_CARAVAN_KODO = 11564;
constexpr uint32_t NPC_DOOMWARDER = 4677, NPC_NETHER_SORCERESS = 4684, NPC_LESSER_INFERNAL = 4676, NPC_KOLKAR_AMBUSHER = 12977, NPC_KOLKAR_WAYLAYER = 12976;
constexpr uint32_t POINT_BOT_CAMP = 279, POINT_BOT_ANNOUNCE = 14, POINT_BOT_AMBUSH_0 = 28, POINT_BOT_AMBUSH_1 = 34, POINT_BOT_AMBUSH_2 = 40,
                   POINT_BOT_COMPLETE = 42, POINT_TOP_CAMP = 141, POINT_TOP_ANNOUNCE = 164, POINT_TOP_AMBUSH_0 = 173, POINT_TOP_AMBUSH_1 = 181,
                   POINT_TOP_AMBUSH_2 = 188, POINT_TOP_COMPLETE = 195, POINT_END = 281;
constexpr uint32_t QUEST_BOTTOM = 5943, QUEST_TOP = 5821;
struct GizeltonTalk { int32_t onLeave, onAnnounce, onAmbush0, onAmbush1, onAmbush2, onComplete; };
constexpr GizeltonTalk kCaravanTalk[2] = {{7506, 7475, 7330, 7331, 7332, 7333}, {7505, 7474, 7310, 7311, 7312, 7334}};
struct CoordsEntry { uint32_t entry; float x, y, z; };
constexpr CoordsEntry kAmbusher[15] = {
    {NPC_DOOMWARDER, -1814.41f, 1983.18f, 58.9549f}, {NPC_NETHER_SORCERESS, -1814.41f, 1983.18f, 58.9549f}, {NPC_LESSER_INFERNAL, -1814.41f, 1983.18f, 58.9549f},
    {NPC_DOOMWARDER, -1751.9f, 1917.2f, 59.0003f}, {NPC_NETHER_SORCERESS, -1751.9f, 1917.2f, 59.0003f}, {NPC_LESSER_INFERNAL, -1751.9f, 1917.2f, 59.0003f},
    {NPC_DOOMWARDER, -1684.12f, 1872.66f, 59.0354f}, {NPC_NETHER_SORCERESS, -1684.12f, 1872.66f, 59.0354f}, {NPC_LESSER_INFERNAL, -1684.12f, 1872.66f, 59.0354f},
    {NPC_KOLKAR_AMBUSHER, -792.515f, 1177.07f, 98.8327f}, {NPC_KOLKAR_WAYLAYER, -792.515f, 1177.07f, 98.8327f},
    {NPC_KOLKAR_AMBUSHER, -931.15f, 1182.17f, 91.8346f}, {NPC_KOLKAR_WAYLAYER, -931.15f, 1182.17f, 91.8346f},
    {NPC_KOLKAR_AMBUSHER, -1073.62f, 1186.33f, 89.7398f}, {NPC_KOLKAR_WAYLAYER, -1073.62f, 1186.33f, 89.7398f}};
struct CaravanMember { uint32_t entry; float x, y, z, o, dist, angle; };
constexpr CaravanMember kCaravan[3] = {{NPC_CARAVAN_KODO, -1887.26f, 2465.12f, 59.8224f, 4.48f, 26.0f, 3.14f},
                                       {NPC_RIGGER, -1883.63f, 2471.68f, 59.8224f, 4.48f, 18.0f, 3.14f},
                                       {NPC_CARAVAN_KODO, -1882.11f, 2476.80f, 59.8224f, 4.48f, 8.0f, 3.14f}};
constexpr uint32_t kGroupFlags = 0x001u | 0x002u;   // OPTION_FORMATION_MOVE | OPTION_AGGRO_TOGETHER

constexpr uint32_t kHugeMs = 0x7FFFFFFFu;   // a paused path: the wait never ends until the script resumes it

}  // namespace

// ================================================================ quest accepted
bool World::escortsQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs) {
    if (!data_ || !player_) return false;
    // Shakes O'Breen: QuestAccept_npc_shakes_o_breen - he yells, the escort starts and is paused at once (he does not walk)
    if (quest == QUEST_DEATH_FROM_BELOW && giver && giver->entry == NPC_SHAKES && giver->alive()) {
        auto it = data_->escorts.find(NPC_SHAKES);
        if (it == data_->escorts.end()) return false;
        for (const EscortDef& d : it->second) {
            if (d.quest != quest) continue;
            aiSay(*giver, BREEN_YELL_1, -1, player_);   // MonsterYell
            startEscort(*giver, d, nowMs);
            if (!escortActive(giver->guid)) return true;   // (in combat: no start, no event)
            Brain& b = brain(*giver, nowMs);
            b.path = nullptr; b.pathOnce = false; b.wpWaitUntil = 0;   // Start, then SetEscortPaused(true): he stays
            giver->moving = false;
            giver->o = 2.67f;   // SetOrientation(2.67)
            shakes_ = ShakesEvent();
            shakes_.active = true; shakes_.shakes = giver->guid; shakes_.nextAt = nowMs + 20000;
            return true;
        }
        return false;
    }
    // Captured Arko'narin: QuestAccept_npc_captured_arkonarin - she stands up, is no longer immune to NPCs and the cage opens
    // (the generic escort starts her on her 112 points right after)
    if (quest == QUEST_RESCUE_JAEDENAR && giver && giver->entry == NPC_ARKO_CAPTURED && giver->alive()) {
        arko_ = ArkoRun();
        arko_.active = true; arko_.arko = giver->guid;
        arko_.strikeAt = nowMs + 5000 + rng_.below(2001); arko_.cleaveAt = nowMs + 1000 + rng_.below(3001);
        if (giver->standState) setStandState(*giver, 0);
        giver->unitFlags &= ~UNIT_FLAG_IMMUNE_TO_NPC;
        emit(SimEvent::UnitField, giver->guid, 0, UF_FLAGS, (int32_t)giver->unitFlags, 0, 0);
        for (Entity& go : goPool_)
            if (go.used && go.entry == GO_ARKONARIN_CAGE && std::hypot(go.x - giver->x, go.y - giver->y) <= 5.0f && go.goState != 0)
                scriptUseObject(go, *giver, nowMs);   // pCage->Use: the goober's own auto-close (10 s in the pack) shuts it again, not the escort's end
        return false;
    }
    // Galen Goodward (parity r12, swamp_of_sorrows.cpp WaypointStart(0)): his cage opens and he is no longer
    // immune to NPCs as he sets out; the generic escort then walks him (faction 495 is set in startEscort)
    if (quest == 1393 && giver && giver->entry == 5391 && giver->alive()) {
        giver->unitFlags &= ~UNIT_FLAG_IMMUNE_TO_NPC;
        emit(SimEvent::UnitField, giver->guid, 0, UF_FLAGS, (int32_t)giver->unitFlags, 0, 0);
        for (Entity& go : goPool_)
            if (go.used && go.entry == 37118 && std::hypot(go.x - giver->x, go.y - giver->y) <= 5.0f && go.goState != 0)
                scriptUseObject(go, *giver, nowMs);   // pCage->UseDoorOrButton (its auto-close is 3 s in the pack)
        return false;
    }
    // Cork Gizelton / Rigger Gizelton: the caravan waits for its bodyguard; accepting sends it on its way in ten seconds
    if ((quest == QUEST_TOP && giver && giver->entry == NPC_CORK) || (quest == QUEST_BOTTOM && giver && giver->entry == NPC_RIGGER)) {
        if (cork_.active) corkResume(player_, nowMs);
        return true;
    }
    return false;
}

bool World::escortsOwnsSummon(const Entity& npc, uint32_t summonEntry) const {
    return (npc.entry == NPC_ARKO_CAPTURED || npc.entry == NPC_ARKO_NARIN) && (summonEntry == NPC_JAEDENAR_LEGIONNAIRE || summonEntry == NPC_SPIRIT_TREY);
}

// ================================================================ waypoint actions of Arko'narin
void World::escortsPointReached(Entity& npc, uint32_t pid, uint32_t nowMs) {
    if (npc.entry == NPC_CORK) { if (cork_.active && cork_.cork == npc.guid) corkPoint(npc, pid, nowMs); return; }
    // parity r12: the WaypointStart hooks the generic escort cannot carry. A start hook for point N runs
    // here at point N-1's arrival, as the escortee sets off for N (the closest the generic walk gets).
    if (npc.entry == 3439) {   // Wizzlecrank's Shredder (the_barrens.cpp WaypointStart 9 / 18)
        if (pid == 8) aiSay(npc, 1032, -1, player_);                    // SAY_STARTUP2, starting for point 9
        if (pid == 17) { aiSay(npc, 1033, -1, player_); brain(npc, nowMs).pathRun = true; }   // SAY_PROGRESS_1 + SetRun, starting for 18
        return;
    }
    if (npc.entry == 5391) {   // Galen Goodward (swamp_of_sorrows.cpp WaypointReached 0 / WaypointStart 21)
        if (pid == 0)   // ResetDoorOrButton: his cage shuts behind him
            for (Entity& go : goPool_)
                if (go.used && go.entry == 37118 && std::hypot(go.x - npc.x, go.y - npc.y) <= 10.0f && go.goState == 0) {
                    setObjectState(go, 1); go.goLootState = 0; go.goCooldownMs = 0; go.goFlags &= ~0x01u;
                }
        if (pid == 20) {   // starting for the last point: immune again, and his disappear line
            npc.unitFlags |= UNIT_FLAG_IMMUNE_TO_NPC;
            emit(SimEvent::UnitField, npc.guid, 0, UF_FLAGS, (int32_t)npc.unitFlags, 0, 0);
            aiSay(npc, 1856, -1, nullptr);   // EMOTE_DISAPPEAR
        }
        return;
    }
    if ((npc.entry != NPC_ARKO_CAPTURED && npc.entry != NPC_ARKO_NARIN) || !arko_.active || arko_.arko != npc.guid) return;
    auto faceThe = [&](Entity& who) { npc.o = std::atan2(who.y - npc.y, who.x - npc.x); };
    switch (pid) {
        case 38: {   // the equipment chest: used, and she kneels
            for (Entity& go : goPool_)
                if (go.used && go.entry == GO_ARKONARIN_CHEST && std::hypot(go.x - npc.x, go.y - npc.y) <= 5.0f && go.goState != 0) { scriptUseObject(go, npc, nowMs); break; }   // pChest->Use: auto-closes on its own timer
            emit(SimEvent::Emote, npc.guid, 0, EMOTE_ONESHOT_KNEEL, 0, 0, 0);
            break;
        }
        case 40:   // SAY_FOUND_EQUIPMENT (the generic escort says it): she faces her rescuer, can fight and becomes Arko'narin
            faceThe(*player_);
            arko_.canAttack = true;
            updateCreatureEntry(npc, NPC_ARKO_NARIN);
            npc.npcFlags = 0;   // (an escort is no quest giver while it walks)
            emit(SimEvent::UnitField, npc.guid, 0, 147, 0, 0, 0);
            if (data_ && data_->factionTpl(FACTION_ESCORT_N_NEUTRAL_ACTIVE)) setFactionOf(npc, FACTION_ESCORT_N_NEUTRAL_ACTIVE);   // SetFactionTemporary(RESTORE_RESPAWN)
            npc.unitFlags &= ~UNIT_FLAG_IMMUNE_TO_NPC;
            emit(SimEvent::UnitField, npc.guid, 0, UF_FLAGS, (int32_t)npc.unitFlags, 0, 0);
            break;
        case 41:   // SAY_ESCAPE_DEMONS (generic): the legionnaires come for her
            for (int i = 0; i < 3; ++i) {
                static const float kLegion[3][4] = {{5082.068f, -490.084f, 296.856f, 5.15f}, {5084.135f, -489.187f, 296.832f, 5.15f}, {5085.676f, -488.518f, 296.824f, 5.15f}};
                if (Entity* m = summonCreature(NPC_JAEDENAR_LEGIONNAIRE, kLegion[i][0], kLegion[i][1], kLegion[i][2], kLegion[i][3], 0, nowMs)) {
                    m->summonType = 1; m->summonLifeMs = 120000;   // TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, 2 minutes
                    m->victim = m->target = npc.guid;              // pSummoned->AI()->AttackStart(m_creature)
                    addThreat(*m, npc.guid, 10);
                }
            }
            break;
        case 105:  // Trey's spirit rises at the top and calls her a betrayer
            if (Entity* t = summonCreature(NPC_SPIRIT_TREY, 4844.839f, -395.763f, 350.603f, 6.25f, 0, nowMs)) {
                t->summonType = 1; t->summonLifeMs = 120000;
                arko_.trey = t->guid;
                aiSay(*t, SAY_TREY_BETRAYER, -1, player_);
            }
            break;
        case 107:  // AttackStart(Trey)
            if (Entity* t = arko_.trey ? entity(arko_.trey) : nullptr; t && t->alive()) {
                npc.victim = npc.target = t->guid;
                addThreat(npc, t->guid, 10);
            }
            break;
        case 108: faceThe(*player_); break;   // SetFacingToObject(player), SAY_ESCORT_COMPLETE
        default: break;
    }
}

// ================================================================ the Plains Vision
bool World::escortsSummonWild(Entity& caster, uint32_t entry, uint32_t nowMs) {
    if (entry != 2983 || !data_) return false;
    auto it = data_->escorts.find(entry);
    if (it == data_->escorts.end() || it->second.empty() || it->second.front().path.empty()) return false;   // (a pack without its path: the old way)
    Entity* v = summonCreature(entry, caster.x, caster.y, caster.z, caster.o, 0, nowMs);
    if (!v) return true;
    v->keepFar = true;   // it walks to its end whether or not anyone follows
    Brain& b = brain(*v, nowMs);
    b.path = &it->second.front().path; b.wp = 0; b.pathOnce = true; b.pathRun = false;   // Start(false, 0, nullptr, false)
    b.wpWaitUntil = nowMs + 2500;   // m_uiDelayBeforeTheFirstWaypoint
    b.despawnAtEnd = true;
    b.idleMoving = false;
    return true;
}

// ================================================================ Shakes O'Breen, Arko'narin: their timers
void World::tickEscortScripts(uint32_t nowMs) {
    if (shakes_.active) {
        Entity* s = entity(shakes_.shakes);
        if (!s || !s->alive() || !escortActive(shakes_.shakes)) shakes_.active = false;   // died, left behind: the generic escort failed the quest
        else if (nowMs >= shakes_.nextAt) {
            auto alive = [&]() {
                int n = 0;
                for (uint64_t g : shakes_.nagas) if (Entity* m = entity(g); m && m->alive()) ++n;
                return n;
            };
            if (shakes_.wave < 3) {   // DoWaveSummon
                ++shakes_.wave;
                if (shakes_.wave == 3) aiSay(*s, BREEN_SAY_2, -1, player_);   // MonsterSay
                auto doSummon = [&](uint32_t entry, int index) {
                    const bool first = shakes_.wave == 1 && entry == NPC_DAGGERSPINE_RAIDER && alive() == 0;
                    Entity* m = summonCreature(entry, kNagaCoord[index][0], kNagaCoord[index][1], kNagaCoord[index][2], kNagaCoord[index][3], 0, nowMs);
                    if (!m) return;
                    m->summonType = 1; m->summonLifeMs = 60000;   // TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, a minute
                    m->noXp = true; m->noLoot = true;             // SetNoXP, loot.clear() when it dies
                    m->summoner = s->guid;
                    if (first) aiSay(*m, NAGA_YELL_1, -1, player_);   // MonsterYell
                    shakes_.nagas.push_back(m->guid);
                    // MovePoint to the cannon's foot, then mutual threat 10 with Shakes: they come for him
                    m->victim = m->target = s->guid;
                    addThreat(*m, s->guid, 10);
                    addThreat(*s, m->guid, 10);
                    brain(*m, nowMs).pathRun = true;
                };
                if (shakes_.wave == 2) { doSummon(NPC_DAGGERSPINE_RAIDER, 0); doSummon(NPC_DAGGERSPINE_RAIDER, 1); }
                else { doSummon(NPC_DAGGERSPINE_RAIDER, 0); doSummon(NPC_DAGGERSPINE_RAIDER, 1); doSummon(NPC_DAGGERSPINE_SORCERESS, 2); }
                shakes_.nextAt = nowMs + 20000;
            } else if (alive() > 0) {
                shakes_.nextAt = nowMs + 1000;
            } else {   // FinishEvent(true): GroupEventHappens, then RemoveEscortState and Reset - he is a quest giver again
                for (size_t i = 0; i < escorts_.size(); ++i)
                    if (escorts_[i].npc == s->guid) {
                        if (!escorts_[i].completed && questInLog(QUEST_DEATH_FROM_BELOW) && escortCreditNear(*s)) questEventHappens(QUEST_DEATH_FROM_BELOW);
                        escorts_[i].completed = true;
                        endEscort(i, true, nowMs, true);
                        break;
                    }
                shakes_.active = false;
            }
        }
    }
    if (arko_.active) {
        Entity* a = entity(arko_.arko);
        if (!a || !a->alive() || !escortActive(arko_.arko)) {   // the escort is over (parity r12: the cage and chest
            arko_ = ArkoRun();                                  // shut on their own GO timers, as upstream, not here)
        } else {
            const bool fighting = a->victim != 0;
            if (fighting && !arko_.fighting) {   // Aggro: SAY_TREY_ATTACK against Trey, else a quarter of the time SAY_AGGRO
                Entity* v = entity(a->victim);
                if (v && v->entry == NPC_SPIRIT_TREY) aiSay(*a, SAY_TREY_ATTACK, -1, nullptr);
                else if (rng_.below(100) < 25) aiSay(*a, SAY_AGGRO_ARKO, -1, v);
            }
            arko_.fighting = fighting;
            if (fighting && arko_.canAttack) {   // UpdateEscortAI: Mortal Strike and Cleave once she has her gear
                // her neutral-active faction (250) is not "attackable" to the engine's spell hostility check, though the script has
                // the legionnaires fight her: the strikes go out under the player's own faction, which the legionnaires fight
                const uint32_t fac = a->faction; if (player_) a->faction = player_->faction;
                if (nowMs >= arko_.strikeAt && data_->spellInfo(SPELL_MORTAL_STRIKE) && aiTryCast(*a, entity(a->victim), SPELL_MORTAL_STRIKE, 0x004 /*CF_FORCE_CAST*/, 100, nowMs) == 0)
                    arko_.strikeAt = nowMs + 7000 + rng_.below(3001);
                if (a->used && nowMs >= arko_.cleaveAt && data_->spellInfo(SPELL_CLEAVE) && aiTryCast(*a, entity(a->victim), SPELL_CLEAVE, 0x004 /*CF_FORCE_CAST*/, 100, nowMs) == 0)
                    arko_.cleaveAt = nowMs + 3000 + rng_.below(3001);
                if (a->used) a->faction = fac;
            }
        }
    }
    if (cork_.active) {
        Entity* c = entity(cork_.cork);
        if (!c || !c->alive()) { corkFail(nowMs); return; }   // JustDied: FailEscort
        for (uint64_t g : cork_.caravan) {   // SummonedCreatureJustDied: a dead Rigger or kodo fails it
            if (g == cork_.cork) continue;
            const Entity* m = entity(g);
            if (!m || !m->alive()) { corkFail(nowMs); return; }
        }
        if (!cork_.enemies.empty()) {   // the ambushers: the caravan goes on when the last is down (or gone)
            bool any = false;
            for (uint64_t g : cork_.enemies) if (Entity* m = entity(g); m && m->alive()) any = true;
            if (!any) {
                cork_.enemies.clear();
                brain(*c, nowMs).wpWaitUntil = nowMs;   // SetEscortPaused(false)
            }
        }
    }
}

// ================================================================ Cork Gizelton and the Gizelton Caravan
void World::corkDespawn(uint32_t nowMs) {
    for (uint64_t g : cork_.caravan) {
        if (g == cork_.cork) continue;
        if (Entity* m = entity(g)) m->despawnMs = nowMs + 1;   // DespawnOrUnsummon
    }
    for (uint64_t g : cork_.enemies) if (Entity* m = entity(g); m && m->alive() && !m->victim) m->despawnMs = nowMs + 1;
    if (Entity* c = entity(cork_.cork)) {   // ForcedDespawn: he is back at his own spawn when its time comes
        c->npcFlags = 0;
        auto bit = brains_.find(c->guid);
        if (bit != brains_.end()) { bit->second.path = nullptr; bit->second.pathOnce = false; bit->second.escortQuest = 0; }
        c->keepFar = false;
        if (!despawnUntilRespawn(*c, nowMs)) c->despawnMs = nowMs + 1;
    }
    cork_ = CorkRun();
}

void World::corkFail(uint32_t nowMs) {
    const uint32_t quest = cork_.rigger ? QUEST_BOTTOM : QUEST_TOP;
    const bool hadPlayer = cork_.player != 0;
    corkDespawn(nowMs);
    if (hadPlayer) failQuest(quest);   // GroupEventFailHappens
}

void World::corkResume(Entity* player, uint32_t nowMs) {   // ResumePath
    if (!cork_.active || !cork_.waitPlayer) return;
    Entity* c = entity(cork_.cork);
    if (!c) return;
    cork_.waitPlayer = false;
    cork_.waitDepart = true;
    cork_.announceCount = 0;
    if (player) cork_.player = player->guid;
    cork_.departAt = nowMs + 10000;   // m_uiDepartTimer: ten seconds more, and the caravan goes
    Entity* giver = cork_.rigger ? entity(cork_.riggerG) : c;   // GiveQuest(false)
    if (giver) { giver->npcFlags &= ~2u; emit(SimEvent::UnitField, giver->guid, 0, 147, (int32_t)giver->npcFlags, 0, 0); }
}

void World::corkPoint(Entity& cork, uint32_t pid, uint32_t nowMs) {
    Brain& b = brain(cork, nowMs);
    auto talker = [&]() -> Entity* { return cork_.rigger ? entity(cork_.riggerG) : &cork; };
    auto say = [&](int32_t text, bool) { if (Entity* t = talker()) aiSay(*t, text, -1, nullptr); };
    auto vendor = [&](bool visible) {
        const uint32_t ve = cork_.rigger ? NPC_SUPER_SELLER_680 : NPC_VENDOR_TRON_1000;
        Entity* best = nullptr; float bd = 100.0f;
        for (Entity& o : pool_)
            if (o.used && o.objType == 3 && o.entry == ve && !o.summoned) {
                const float d = std::hypot(o.x - cork.x, o.y - cork.y);
                if (d < bd) { bd = d; best = &o; }
            }
        if (best && best->hidden == visible) {
            best->hidden = !visible;
            emit(visible ? SimEvent::Appear : SimEvent::Vanish, best->guid, 0, 0, 0);
            if (visible && player_) sendAt(*best, *player_);
        }
    };
    auto giveQuest = [&](bool give) {
        Entity* g = talker();
        if (!g) return;
        if (give) g->npcFlags |= 2u; else g->npcFlags &= ~2u;
        emit(SimEvent::UnitField, g->guid, 0, 147, (int32_t)g->npcFlags, 0, 0);
    };
    auto ambush = [&](uint32_t point) {
        auto summonAmbusher = [&](int index) {
            float x = kAmbusher[index].x, y = kAmbusher[index].y;
            const float a = (float)rng_.below(628) / 100.0f, r = std::sqrt((float)rng_.below(1000) / 1000.0f) * 20.0f;   // GetWalkRandomPosition(20)
            x += std::cos(a) * r; y += std::sin(a) * r;
            Entity* m = summonCreature(kAmbusher[index].entry, x, y, kAmbusher[index].z, 0.0f, 0, nowMs);
            if (!m) return;
            m->summonType = 1; m->summonLifeMs = 30000;   // TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, 30 s
            cork_.enemies.push_back(m->guid);
            // JustSummoned: it goes for a random member of the caravan
            const uint64_t target = cork_.caravan[rng_.below((uint32_t)cork_.caravan.size())];
            if (Entity* t = entity(target)) { m->victim = m->target = t->guid; addThreat(*m, t->guid, 10); }
        };
        const GizeltonTalk& tk = kCaravanTalk[cork_.rigger ? 0 : 1];
        switch (point) {
            case POINT_BOT_AMBUSH_0: summonAmbusher(0); summonAmbusher(1); summonAmbusher(2); say(tk.onAmbush0, false); break;
            case POINT_BOT_AMBUSH_1: summonAmbusher(3); summonAmbusher(4); summonAmbusher(5); say(tk.onAmbush1, false); break;
            case POINT_BOT_AMBUSH_2: summonAmbusher(6); summonAmbusher(7); summonAmbusher(8); say(tk.onAmbush2, false); break;
            case POINT_TOP_AMBUSH_0: summonAmbusher(9); summonAmbusher(10); summonAmbusher(9); summonAmbusher(10); say(tk.onAmbush0, false); break;
            case POINT_TOP_AMBUSH_1: summonAmbusher(11); summonAmbusher(12); summonAmbusher(11); summonAmbusher(12); say(tk.onAmbush1, false); break;
            case POINT_TOP_AMBUSH_2: summonAmbusher(13); summonAmbusher(14); summonAmbusher(13); summonAmbusher(14); say(tk.onAmbush2, false); break;
            default: break;
        }
    };
    auto caravanFaction = [&](bool apply) {
        auto one = [&](Entity& m) {
            if (apply) {
                if (data_->factionTpl(FACTION_ESCORT_N_FRIEND_ACTIVE)) setFactionOf(m, FACTION_ESCORT_N_FRIEND_ACTIVE);
                m.unitFlags &= ~UNIT_FLAG_IMMUNE_TO_NPC;
            } else {
                if (const CreatureTemplate* t = data_->creature(m.entry)) setFactionOf(m, t->faction);   // ClearTemporaryFaction
                m.unitFlags |= UNIT_FLAG_IMMUNE_TO_NPC;
            }
            emit(SimEvent::UnitField, m.guid, 0, UF_FLAGS, (int32_t)m.unitFlags, 0, 0);
        };
        for (uint64_t g : cork_.caravan) if (Entity* m = entity(g)) one(*m);
        one(cork);
    };
    switch (pid) {
        case POINT_BOT_CAMP: case POINT_TOP_CAMP:   // the camp: ten minutes, the vendor is out
            b.wpWaitUntil = nowMs + kHugeMs;
            b.pathRun = false;
            cork_.campAt = nowMs + 10u * 60u * 1000u;
            cork_.camp = true;
            vendor(true);
            break;
        case POINT_BOT_ANNOUNCE: case POINT_TOP_ANNOUNCE:   // waits for a bodyguard, calling every three minutes
            b.wpWaitUntil = nowMs + kHugeMs;
            giveQuest(true);
            cork_.announceAt = 0;
            cork_.waitPlayer = true;
            break;
        case POINT_BOT_AMBUSH_0: case POINT_BOT_AMBUSH_1: case POINT_BOT_AMBUSH_2:
        case POINT_TOP_AMBUSH_0: case POINT_TOP_AMBUSH_1: case POINT_TOP_AMBUSH_2:
            if (cork_.player) { b.wpWaitUntil = nowMs + kHugeMs; ambush(pid); }
            break;
        case POINT_BOT_COMPLETE: case POINT_TOP_COMPLETE: {
            Entity* pl = cork_.player ? player_ : nullptr;
            if (pl) {
                say(kCaravanTalk[cork_.rigger ? 0 : 1].onComplete, false);
                const uint32_t quest = cork_.rigger ? QUEST_BOTTOM : QUEST_TOP;
                if (std::hypot(pl->x - cork.x, pl->y - cork.y) <= 100.0f && questInLog(quest)) questEventHappens(quest);   // GroupEventHappens
            }
            cork_.player = 0;
            caravanFaction(false);
            b.pathRun = true;   // CaravanWalk(false): it runs again
            cork_.rigger = !cork_.rigger;
            break;
        }
        case POINT_END: corkDespawn(nowMs); break;
        default: break;
    }
}

void World::tickCork(Entity& cork, uint32_t nowMs) {
    if (!data_ || !cork.alive()) return;
    if (!cork_.active) {   // a fresh Cork: ResetCreature, then the init delay
        auto it = data_->escorts.find(NPC_CORK);
        if (it == data_->escorts.end() || it->second.empty() || it->second.front().path.empty()) return;   // (a pack without his path)
        cork_ = CorkRun();
        cork_.active = true; cork_.cork = cork.guid; cork_.initAt = nowMs + 2000;
        return;
    }
    if (cork_.cork != cork.guid) return;
    Brain& b = brain(cork, nowMs);
    if (!cork_.init) {   // just summoned, do init: SummonCaravan, then Start()
        if (nowMs < cork_.initAt) return;
        const EscortDef& def = data_->escorts.find(NPC_CORK)->second.front();
        cork_.caravan.push_back(cork.guid);
        bool ok = true;
        for (const CaravanMember& m : kCaravan) {
            Entity* e = summonCreature(m.entry, m.x, m.y, m.z, m.o, 0, nowMs);
            if (!e) { ok = false; break; }
            e->keepFar = true;   // it goes round whether or not anyone is there to see it
            joinCreatureGroup(*e, cork, m.dist, m.angle, kGroupFlags);
            cork_.caravan.push_back(e->guid);
            if (m.entry == NPC_RIGGER) {   // JustSummoned: Rigger is no quest giver until the caravan calls for a bodyguard
                cork_.riggerG = e->guid;
                e->npcFlags &= ~2u;
                emit(SimEvent::UnitField, e->guid, 0, 147, (int32_t)e->npcFlags, 0, 0);
            }
        }
        if (!ok) { corkDespawn(nowMs); return; }   // "Failed to summon caravan. Self-despawn."
        cork_.init = true;
        cork.keepFar = true;
        cork.npcFlags = 0;   // Start(): UNIT_NPC_FLAG_NONE
        emit(SimEvent::UnitField, cork.guid, 0, 147, 0, 0, 0);
        b.path = &def.path; b.wp = 0; b.pathOnce = true; b.pathRun = false;
        b.wpWaitUntil = nowMs + 2500;   // m_uiDelayBeforeTheFirstWaypoint
        b.escortQuest = 0xFFFFFFFFu;    // (an escort no quest starts: its points reach escortPointReached)
        for (Entity& o : pool_)         // the vendors are out only at a camp
            if (o.used && o.objType == 3 && !o.summoned && (o.entry == NPC_SUPER_SELLER_680 || o.entry == NPC_VENDOR_TRON_1000) &&
                std::hypot(o.x - cork.x, o.y - cork.y) < 2500.0f && !o.hidden) { o.hidden = true; emit(SimEvent::Vanish, o.guid, 0, 0, 0); }
        return;
    }
    if (cork_.camp) {   // the caravan is at its camp, the vendor is available
        if (nowMs >= cork_.campAt) {
            cork_.camp = false;
            const uint32_t ve = cork_.rigger ? NPC_SUPER_SELLER_680 : NPC_VENDOR_TRON_1000;
            if (Entity* t = cork_.rigger ? entity(cork_.riggerG) : &cork) aiSay(*t, kCaravanTalk[cork_.rigger ? 0 : 1].onLeave, -1, nullptr);
            for (Entity& o : pool_)
                if (o.used && o.objType == 3 && o.entry == ve && !o.summoned && !o.hidden && std::hypot(o.x - cork.x, o.y - cork.y) < 100.0f) { o.hidden = true; emit(SimEvent::Vanish, o.guid, 0, 0, 0); }
            b.wpWaitUntil = nowMs;   // SetEscortPaused(false)
        }
        return;
    }
    if (cork_.waitPlayer) {   // at the waiting point, announcing every three minutes
        if (nowMs >= cork_.announceAt) {
            if (++cork_.announceCount > 5) { corkResume(nullptr, nowMs); return; }   // fifteen minutes waiting for help
            if (Entity* t = cork_.rigger ? entity(cork_.riggerG) : &cork) aiSay(*t, kCaravanTalk[cork_.rigger ? 0 : 1].onAnnounce, -1, nullptr);   // MonsterYellToZone
            cork_.announceAt = nowMs + 3u * 60u * 1000u;
        }
        return;
    }
    if (cork_.waitDepart) {   // the bodyguard is here: ten seconds more, and the caravan goes
        if (nowMs >= cork_.departAt) {
            cork_.waitDepart = false;
            for (uint64_t g : cork_.caravan) {   // CaravanFaction(true)
                Entity* m = g == cork.guid ? &cork : entity(g);
                if (!m) continue;
                if (data_->factionTpl(FACTION_ESCORT_N_FRIEND_ACTIVE)) setFactionOf(*m, FACTION_ESCORT_N_FRIEND_ACTIVE);
                m->unitFlags &= ~UNIT_FLAG_IMMUNE_TO_NPC;
                emit(SimEvent::UnitField, m->guid, 0, UF_FLAGS, (int32_t)m->unitFlags, 0, 0);
            }
            b.wpWaitUntil = nowMs;   // SetEscortPaused(false)
        }
    }
}

}  // namespace offline
}  // namespace w3n
