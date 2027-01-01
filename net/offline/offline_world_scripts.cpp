// offline_world_scripts.cpp - three open-world / raid scripts vMaNGOS drives by ScriptName and the engine had no
// code for (docs/PARITY_SCRIPTS_TRIAGE.md):
//   LazyPeons (kalimdor/durotar/durotar.cpp): a Lazy Peon sleeps under Peon Sleeping (17743); Awaken Peon (19938,
//     the Foreman's Blackjack) credits Lazy Peons (5441), and after 3 s the sleep comes off, 2 s later he says his
//     line and walks to the nearest Lumber Pile, works there 2 minutes, walks home and sleeps again.
//   boss_mushgog (kalimdor/feralas/feralas.cpp): Mushgog's Spore Cloud / Roots / Thorn Volley timers, Enrage under
//     20 %, the Invocation that pulls a player standing above z 142 down onto him, Griniblix the Spectator's yell on
//     the pull, and a 1-in-6 Black Lotus where he falls.
//   npc_jinxed_voodoo_pile (eastern_kingdoms/stranglethorn_vale/zulgurub/zulgurub_trash.cpp): the Jinxed Hoodoo Pile
//     casts Will of Hakkar (24178) on the nearest player within 5 yd, puts the zone in combat, and kills itself
//     once the charm is gone. The dump has no spawn of 15047, so no player meets one until a pack rebuild adds
//     spawns; the script is tested by summoning it.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t UF_EMOTE = 79;
constexpr uint32_t NPC_LAZY_PEON = 10556, NPC_MUSHGOG = 11447, NPC_GRINIBLIX = 14395, NPC_JINXED_PILE = 15047;
constexpr uint32_t GO_LUMBER_PILE = 175784, GO_BLACK_LOTUS = 176589;
constexpr uint32_t SPELL_PEON_SLEEPING = 17743, SPELL_AWAKEN_PEON = 19938, SPELL_WILL_OF_HAKKAR = 24178;
constexpr uint32_t SPELL_SPORE_CLOUD = 22948, SPELL_ROOTS = 12747, SPELL_THORN_VOLLEY = 21748, SPELL_ENRAGE = 8599,
                   SPELL_INVOCATION_VISUAL = 25681;   // SendSpellGo only upstream; SPELL_INVOCATION 26446 is never cast
constexpr int32_t SAY_PEON_WOKEN = 5774, SAY_GRINIBLIX_MUSHGOG = 9502;
constexpr uint32_t EMOTE_WORKING = 234;
constexpr int kYell = 14;

// LazyPeonAI::States
constexpr uint8_t PEON_SLEEPING = 0, PEON_START_MOVING = 1, PEON_MOVING_TO_PILE = 2, PEON_WORKING = 3,
                  PEON_MOVING_BACK = 4, PEON_WAKEUP = 5;

float dist3(const Entity& a, const Entity& b) {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
}  // namespace

// ---------------------------------------------------------------- a spell that hit a creature
void World::worldScriptsSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs) {
    // LazyPeonAI::SpellHit + peon_wake_up (the dummy effect): only a sleeping peon wakes, and only a player's
    // cast is credited (KilledMonsterCredit for Lazy Peons 5441, whose objective is the peon entry itself)
    if (target.entry != NPC_LAZY_PEON || spell != SPELL_AWAKEN_PEON || !target.alive()) return;
    if (!hasAura(target, SPELL_PEON_SLEEPING)) return;
    if (caster.self) questCredit(NPC_LAZY_PEON, target.guid);
    WorldScriptAux& a = worldScripts_[target.guid];
    a.g = caster.guid;
    if (a.stage != PEON_WAKEUP) {   // a second hit while he is waking keeps the first timer, as upstream
        a.stage = PEON_WAKEUP;
        a.t = nowMs + 3000;   // timer_before_working
    }
}

// ---------------------------------------------------------------- a scripted creature died
void World::worldScriptsDied(Entity& e, uint32_t nowMs) {
    if (e.entry == NPC_MUSHGOG) {   // MushgogAI::JustDied: urand(0, 5) == 0 leaves a Black Lotus
        if (rng_.below(6) == 0)
            summonObject(GO_BLACK_LOTUS, e.x, e.y - 5.0f, e.z - 0.5f, 0.0f, 7u * 24u * 3600u * 1000u, nowMs);
            // upstream: not spawned by default, respawn 9999999 s - it stays until gathered
    }
    if (e.entry == NPC_LAZY_PEON || e.entry == NPC_MUSHGOG || e.entry == NPC_JINXED_PILE)
        worldScripts_.erase(e.guid);   // a fresh life starts from Reset
}

// ---------------------------------------------------------------- the tick
void World::tickWorldScripts(uint32_t nowMs) {
    if (!player_ || !data_) return;
    if (nowMs < worldScriptsNext_) return;
    worldScriptsNext_ = nowMs + 100;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive()) continue;
        if (e.entry == NPC_LAZY_PEON) {
            WorldScriptAux& a = worldScripts_[e.guid];
            switch (a.stage) {
                case PEON_SLEEPING:
                    if (!hasAura(e, SPELL_PEON_SLEEPING)) aiTryCast(e, &e, SPELL_PEON_SLEEPING, 0, 100, nowMs);
                    break;
                case PEON_WAKEUP:
                    if (nowMs >= a.t) {
                        removeSpellAura(e, SPELL_PEON_SLEEPING);
                        a.stage = PEON_START_MOVING;
                        a.t = nowMs + 2000;   // timer_before_moving_to_lumberpile
                    }
                    break;
                case PEON_START_MOVING:
                    if (nowMs >= a.t) {
                        if (Entity* pile = nearestGo(GO_LUMBER_PILE, e.x, e.y, 20.0f)) {
                            // GetContactPoint: stand off the pile toward where he slept
                            const float dx = e.x - pile->x, dy = e.y - pile->y;
                            const float d = std::max(0.01f, std::hypot(dx, dy));
                            a.x = pile->x + dx / d * 1.7f;
                            a.y = pile->y + dy / d * 1.7f;
                            Brain& b = brain(e, nowMs);
                            b.runMode = 0;   // SetWalk(true); it is never unset upstream, so he walks home too
                            b.scriptMove = 1; b.scriptX = a.x; b.scriptY = a.y; b.scriptHasZ = false;
                        }
                        if (Entity* p = entity(a.g)) aiSay(e, SAY_PEON_WOKEN, -1, p);
                        a.stage = PEON_MOVING_TO_PILE;   // upstream moves on even with no pile in reach
                    }
                    break;
                case PEON_MOVING_TO_PILE: {   // MovementInform(POINT_MOTION_TYPE, 1)
                    Brain& b = brain(e, nowMs);
                    if (b.scriptMove == 2) {
                        a.stage = PEON_WORKING;
                        a.t = nowMs + 120000;   // WORKING_DURATION
                        if (Entity* pile = nearestGo(GO_LUMBER_PILE, e.x, e.y, 20.0f))
                            e.o = std::atan2(pile->y - e.y, pile->x - e.x);   // SetFacingToObject
                        e.emoteState = EMOTE_WORKING;
                        emit(SimEvent::UnitField, e.guid, 0, UF_EMOTE, (int32_t)EMOTE_WORKING, 0, 0);
                    }
                    break;
                }
                case PEON_WORKING:
                    if (nowMs >= a.t) {
                        a.stage = PEON_MOVING_BACK;
                        e.emoteState = 0;
                        emit(SimEvent::UnitField, e.guid, 0, UF_EMOTE, 0, 0, 0);
                        Brain& b = brain(e, nowMs);
                        b.scriptMove = 1; b.scriptX = e.homeX; b.scriptY = e.homeY; b.scriptHasZ = false;
                    }
                    break;
                case PEON_MOVING_BACK: {   // MovementInform again: home, sleep
                    Brain& b = brain(e, nowMs);
                    if (b.scriptMove == 2) {
                        b.scriptMove = 0;
                        a.stage = PEON_SLEEPING;
                        aiTryCast(e, &e, SPELL_PEON_SLEEPING, 0, 100, nowMs);
                    }
                    break;
                }
                default: a.stage = PEON_SLEEPING; break;
            }
        } else if (e.entry == NPC_MUSHGOG) {
            WorldScriptAux& a = worldScripts_[e.guid];
            Entity* victim = e.victim ? entity(e.victim) : nullptr;
            if (!victim || !victim->alive()) {   // SelectHostileTarget fails: UpdateAI does nothing; evade resets
                if (a.stage) a = WorldScriptAux();
                continue;
            }
            if (!a.stage) {   // Reset's timers, and Aggro's one announcement
                a.stage = 1;
                a.t = nowMs + 6000;    // Spore Cloud
                a.t2 = nowMs + 2000;   // Roots
                a.t3 = nowMs + 3500;   // Thorn Volley
                a.t4 = nowMs + 1000;   // Invocation
                a.flag = false;
                if (!a.flag2) {
                    if (Entity* g = nearestAlive(NPC_GRINIBLIX, e.x, e.y, 120.0f))
                        aiSay(*g, SAY_GRINIBLIX_MUSHGOG, kYell, nullptr);   // MonsterYell
                    a.flag2 = true;
                }
            }
            auto randomAttacker = [&]() -> Entity* {   // SelectAttackingTarget(ATTACKING_TARGET_RANDOM, 0)
                Entity* cand[16];
                int n = 0;
                for (int i = 0; i < e.threatCount && n < 16; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive()) cand[n++] = t;
                return n ? cand[rng_.below((uint32_t)n)] : victim;
            };
            // a timer rearms only on CAST_OK upstream; a failed cast retries next tick
            if (nowMs >= a.t && aiTryCast(e, randomAttacker(), SPELL_SPORE_CLOUD, 0, 100, nowMs) == 0)
                a.t = nowMs + 7500 + rng_.below(4501);
            if (!e.used || !e.alive()) continue;
            if (nowMs >= a.t2 && aiTryCast(e, victim, SPELL_ROOTS, 0, 100, nowMs) == 0)
                a.t2 = nowMs + 8000 + rng_.below(4001);
            if (!e.used || !e.alive()) continue;
            if (nowMs >= a.t3 && aiTryCast(e, victim, SPELL_THORN_VOLLEY, 0, 100, nowMs) == 0)
                a.t3 = nowMs + 5000 + rng_.below(4001);
            if (!e.used || !e.alive()) continue;
            if (e.maxHp && e.hp * 5 < (int32_t)e.maxHp && !a.flag) {   // under 20 %: Enrage, once (cast result ignored upstream)
                aiTryCast(e, &e, SPELL_ENRAGE, 0, 100, nowMs);
                a.flag = true;
            }
            if (nowMs >= a.t4) {   // Invocation: a player above the arena floor is pulled down onto Mushgog
                Entity* t = randomAttacker();
                if (t && t->z > 142.0f) {
                    emit(SimEvent::CastFinished, e.guid, t->guid, SPELL_INVOCATION_VISUAL, 0, 0);   // SendSpellGo
                    const float o = t->o;
                    setPosition(*t, e.x, e.y, e.z + 5.0f, o);   // NearTeleportTo
                    if (t->self) { profiles_[0].x = t->x; profiles_[0].y = t->y; profiles_[0].z = t->z; profiles_[0].o = o; }
                    emit(SimEvent::Message, t->guid, e.guid, SPELL_INVOCATION_VISUAL, 0, 0, 0xFD);
                    a.t4 = nowMs + 5000 + rng_.below(5001);
                }
            }
        } else if (e.entry == NPC_JINXED_PILE) {
            WorldScriptAux& a = worldScripts_[e.guid];
            if (a.stage) {   // m_castedMindControl: once the charm is gone (or never landed), the pile dies
                Entity* t = entity(a.g);
                if (!t || !t->alive() || !hasAura(*t, SPELL_WILL_OF_HAKKAR)) {
                    worldScripts_.erase(e.guid);
                    e.hp = 0;
                    onDeath(e, e, nowMs);   // DoKillUnit
                }
                continue;
            }
            Entity* nearest = nullptr;   // FindNearestPlayer(5)
            float bd = 5.0f;
            auto consider = [&](Entity* p) {
                if (!p || !p->alive()) return;
                const float d = dist3(e, *p);
                if (d <= bd) { bd = d; nearest = p; }
            };
            consider(player_);
            for (Entity* b : bots_) consider(b);
            if (nearest && castSpell(e, SPELL_WILL_OF_HAKKAR, nearest->guid, nullptr, nowMs, false, 0) == 0) {
                a.stage = 1;
                a.g = nearest->guid;
                zoneCombatPulse(e, true);   // SetInCombatWithZone(true)
                // a charmed companion turns on the group, as with the other boss mind controls; the player
                // keeps their own hands (the aura is on them either way)
                if (nearest->bot && hasAura(*nearest, SPELL_WILL_OF_HAKKAR))
                    if (const SpellInfo* s = data_->spellInfo(SPELL_WILL_OF_HAKKAR))
                        turnCompanion(*nearest, SPELL_WILL_OF_HAKKAR,
                                      (uint32_t)std::max<int32_t>(0, data_->durationMs(*s, e.level)), nowMs);
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
