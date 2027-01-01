// offline_mobs_pets.cpp - the engineering toys and novelty pets whose ScriptNames (vMaNGOS scripts/world/npcs_special.cpp,
// stranglethorn_vale.cpp) the engine had no code for:
//   npc_target_dummy (2673 / 2674 / 12426 / 16111: a spawn effect, a permanent passive aura, dead after 15 s, a corpse),
//   npc_goblin_land_mine (7527: armed after 10 s, Detonation 0.5 s after an enemy comes within 5 yd, gone after 70 s),
//   npc_goblin_bomb_dispenser (8937: the passive bomb aura, Explosion after a minute),
//   npc_gnomish_battle_chicken (8836: Chicken Fury when hurt, once in 25 s; Battle Squawk once, 30-80 s in),
//   npc_emerald_dragon_whelp (8776: Acid Spit every 2 s at its victim), npc_oozeling_jubjub (14878 / 15429: the Dark Iron
//   Mug: Attract Jubjub sends it to the mug, it guzzles for 3 s and the mug goes), npc_pats_hellfire_guy (15073: the
//   Hellfire visual 2 s after it appears).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t NPC_DUMMY = 2673, NPC_ADV_DUMMY = 2674, NPC_MASTER_DUMMY = 12426, NPC_SPECTRAL_DUMMY = 16111,
                   NPC_MINE = 7527, NPC_BOMB = 8937, NPC_CHICKEN = 8836, NPC_WHELP = 8776, NPC_JUBJUB = 14878,
                   NPC_JUBJUB2 = 15429, NPC_HELLFIRE = 15073;
constexpr uint32_t GO_DARK_IRON_MUG = 165578;
constexpr uint32_t CF_TRIGGERED = 0x2u;
}  // namespace

bool World::mobsScriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs) {
    if (!t || k < 0 || s.effect[k] != 3) return false;   // SPELL_EFFECT_DUMMY
    if (s.id == 23845 && (t->entry == NPC_JUBJUB || t->entry == NPC_JUBJUB2)) {   // Attract Jubjub: to the mug within 3 yd of the caster
        if (Entity* mug = nearestGo(GO_DARK_IRON_MUG, caster.x, caster.y, 3.0f)) jubjubTo(*t, *mug, nowMs);
        return true;
    }
    if (s.id == 14813 && t->objType == 3 && caster.objType == 5 && !hasAuraFrom(*t, 14823)) {   // Dark Iron Drunk Mug: what it hits walks to the mug
        jubjubTo(*t, caster, nowMs);
        return true;
    }
    return false;
}

void World::jubjubTo(Entity& j, Entity& mug, uint32_t nowMs) {
    MobAux& a = mobs_[j.guid];
    a.stage = 10; a.g = mug.guid;
    Brain& b = brain(j, nowMs);
    b.scriptMove = 1; b.scriptX = mug.x; b.scriptY = mug.y; b.scriptZ = mug.z;
}

void World::tickMobPets(uint32_t nowMs) {
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3) continue;
        switch (e.entry) {
            case NPC_DUMMY: case NPC_ADV_DUMMY: case NPC_MASTER_DUMMY: case NPC_SPECTRAL_DUMMY: {
                if (!e.alive()) break;
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) {   // the constructor: no combat movement, the passive aura, the spawn effect
                    a.stage = 1; a.t = nowMs + 15000;
                    e.reactState = 0;
                    Brain& b = brain(e, nowMs);
                    b.combatMovement = false;
                    e.moving = false;
                    const bool plain = e.entry != NPC_ADV_DUMMY && e.entry != NPC_MASTER_DUMMY;
                    const uint32_t passive = e.entry == NPC_ADV_DUMMY ? 4048 : e.entry == NPC_MASTER_DUMMY ? 19809 : 4044;
                    if (data_->spellInfo(passive)) castSpell(e, passive, e.guid, nullptr, nowMs, true, 0);
                    const uint32_t spawnFx = plain ? 4507 : 4092;
                    if (data_->spellInfo(spawnFx)) castSpell(e, spawnFx, e.guid, nullptr, nowMs, false, 0);
                } else if (a.stage == 1 && nowMs >= a.t) {   // it leaves a corpse
                    a.stage = 2;
                    e.victim = e.target = 0; e.threatCount = 0;
                    e.hp = 0; onDeath(e, e, nowMs);   // DoKillUnit
                }
                break;
            }
            case NPC_MINE: {
                if (!e.alive()) break;
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) { a.stage = 1; a.t = nowMs + 10000; a.t2 = nowMs + 70000; }   // arming, then the 70 s
                if (a.stage < 3 && nowMs >= a.t2) { e.despawnMs = nowMs + 1; break; }
                if (a.stage == 1 && nowMs >= a.t) a.stage = 2;   // armed
                if (a.stage == 2) {   // MoveInLineOfSight: an enemy within 5 yd
                    bool hit = false;
                    if (player_ && player_->alive() && std::hypot(player_->x - e.x, player_->y - e.y) < 5.0f && hostileTowards(*player_, e)) hit = true;
                    for (Entity& o : pool_)
                        if (!hit && o.used && o.objType == 3 && o.alive() && &o != &e && std::hypot(o.x - e.x, o.y - e.y) < 5.0f && hostileTowards(o, e)) hit = true;
                    if (hit) { a.stage = 3; a.t3 = nowMs + 500; }
                } else if (a.stage == 3 && nowMs >= a.t3) {   // Detonation, then out with a little delay for the spell to go
                    castSpell(e, 4043, e.guid, nullptr, nowMs, false, 0);
                    a.stage = 4; a.t3 = nowMs + 500;
                } else if (a.stage == 4 && nowMs >= a.t3) { e.despawnMs = nowMs + 1; a.stage = 5; }
                break;
            }
            case NPC_BOMB: {
                if (!e.alive()) break;
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) {   // ResetCreature: the passive bomb aura, a minute to live
                    a.stage = 1; a.t = nowMs + 60000;
                    if (data_->spellInfo(13260)) castSpell(e, 13260, e.guid, nullptr, nowMs, true, 0);
                } else if (a.stage == 1 && nowMs >= a.t) {
                    a.stage = 2;
                    if (data_->spellInfo(13259)) castSpell(e, 13259, e.guid, nullptr, nowMs, true, 0);   // SPELL_EXPLOSION
                }
                break;
            }
            case NPC_CHICKEN: {
                if (!e.alive()) break;
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) { a.stage = 1; a.t = nowMs + 30000 + rng_.below(50001); a.t3 = (uint32_t)e.hp; a.t2 = 0; }
                const bool hurt = (uint32_t)e.hp < a.t3;
                a.t3 = (uint32_t)e.hp;
                if (a.stage & 1) {   // Battle Squawk once
                    if (nowMs >= a.t) { if (aiTryCast(e, &e, 23060, CF_TRIGGERED, 100, nowMs) == 0) a.stage |= 2; }
                }
                if (hurt && nowMs >= a.t2) {   // Chicken Fury when hurt; ready again after 25 s
                    if (aiTryCast(e, &e, 13168, CF_TRIGGERED, 100, nowMs) == 0) a.t2 = nowMs + 25000;
                }
                if (a.stage & 2) a.stage = 2; else a.stage = 1;
                break;
            }
            case NPC_WHELP: {
                if (!e.alive()) break;
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) { a.stage = 1; a.t = nowMs + 1000; e.reactState = 1; }
                Entity* v = e.victim ? entity(e.victim) : nullptr;
                if (v && v->alive() && nowMs >= a.t && aiTryCast(e, v, 9591, 0, 100, nowMs) == 0) a.t = nowMs + 2000;
                break;
            }
            case NPC_HELLFIRE: {
                if (!e.alive()) break;
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) { a.stage = 1; a.t = nowMs + 2000; }
                else if (a.stage == 1 && nowMs >= a.t) {
                    a.stage = 2;
                    if (data_->spellInfo(24207)) castSpell(e, 24207, e.guid, nullptr, nowMs, false, 0);
                }
                break;
            }
            case NPC_JUBJUB: case NPC_JUBJUB2: {
                auto it = mobs_.find(e.guid);
                if (it == mobs_.end() || !e.alive()) break;
                MobAux& a = it->second;
                Entity* mug = a.g ? entity(a.g) : nullptr;
                if (a.stage == 10) {   // on its way to the mug: the arrival is MovementInform
                    if (!mug || !mug->used) { a = MobAux(); brain(e, nowMs).scriptMove = 0; break; }
                    if (std::hypot(e.x - mug->x, e.y - mug->y) <= 2.0f) {
                        aiSay(e, 10167, -1, nullptr);   // EMOTE_GUZZLE_ALE
                        brain(e, nowMs).scriptMove = 2; e.moving = false;   // rooted
                        a.stage = 11; a.t = nowMs + 3000;
                    }
                } else if (a.stage == 11 && nowMs >= a.t) {   // the mug is gone, it is free again
                    brain(e, nowMs).scriptMove = 0;
                    if (mug && mug->used) { mug->despawnMs = nowMs + 1; if (mug->goSpawn >= 0) objectGone(*mug, nowMs); }
                    a = MobAux();
                }
                break;
            }
            default: break;
        }
    }
}

}  // namespace offline
}  // namespace w3n
