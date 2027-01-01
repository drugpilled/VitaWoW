// offline_ek_dungeons5.cpp - the Eastern Kingdoms dungeons' events, part 5 (see offline_ek_dungeons.cpp):
//   Zul'Gurub (instance_zulgurub, boss_thekal, boss_marli, boss_arlokk, boss_hakkar, boss_jindo): Thekal and his Zealots feign and resurrect; Hakkar carries a stack of Hakkar's Power for every High Priest(ess) still
//     alive - Jeklik, Venoxis, Mar'li, Thekal, Arlokk - and loses one with each death; Mar'li's pull brings the spiders
//     and shadowcasters of her temple. Remainders 35 adds the Jeklik, Mandokir and Renataki rotations
//     (boss_jeklik, boss_mandokir, boss_renataki), which were not ported at all. Remainders 36: Arlokk answers the Gong of Bethekk, marks a player for her prowlers and
//     vanishes into her panther form; Hakkar siphons blood and borrows each living priest's Aspect; Jin'do hexes,
//     deludes, banishes and raises his totems and shades. Remainders 57 adds the Edge of Madness: Gurubashi Mojo
//     Madness at the Brazier of Madness summons one of Gri'lek / Hazza'rah / Renataki / Wushoolay at random.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapZG = 309;
constexpr uint32_t DONE = 3;
constexpr uint32_t NPC_HAKKAR = 14834, NPC_MARLI = 14510, SPELL_HAKKAR_POWER = 24692;
constexpr uint32_t NPC_VENOXIS = 14507, NPC_VENOXIS_SERPENT = 14884;   // remainders 34 (boss_venoxis)
constexpr uint32_t TYPE_GAHZRANKA = 12, NPC_GAHZRANKA = 15114;
constexpr uint32_t SPELL_GAHZ_FROST_BREATH = 16099, SPELL_GAHZ_MASSIVE_GEYSER = 22421, SPELL_GAHZ_SLAM = 24326;
constexpr uint32_t NPC_THEKAL = 14509, NPC_LORKHAN = 11347, NPC_ZATH = 11348;
constexpr uint32_t SPELL_PACIFY_SELF = 19951, SPELL_THEKAL_TIGER_FORM = 24169, SPELL_THEKAL_RESURRECT = 24173,
                   SPELL_THEKAL_RESURRECT_VISUAL = 24171, SPELL_THEKAL_ENRAGE = 8269;
constexpr uint32_t UF_FLAGS = 46, FLAG_NOT_SELECTABLE = 0x02000000u, FLAG_SPAWNING = 0x00000002u;
constexpr uint32_t NPC_ARLOKK = 14515, NPC_PROWLER = 15101, GO_GONG_OF_BETHEKK = 180526, GO_ARLOKK_FORCE_FIELD = 180497;
constexpr uint32_t NPC_JINDO = 11380, NPC_SHADE_OF_JINDO = 14986, NPC_BRAINWASH_TOTEM = 15112, NPC_HEALING_WARD = 14987;
struct ZgPriest { uint32_t entry, type; };
constexpr ZgPriest kPriests[5] = {{14515, 1}, {14517, 2}, {14507, 3}, {14510, 4}, {14509, 6}};   // Arlokk, Jeklik, Venoxis, Mar'li, Thekal
constexpr uint32_t kMarliTrash[4] = {14880, 14532, 11338, 11370};
// remainders 35
constexpr uint32_t NPC_JEKLIK = 14517, NPC_MANDOKIR = 11382, NPC_OHGAN = 14988, NPC_RENATAKI = 15084;
// remainders 51 (zulgurub_trash)
constexpr uint32_t NPC_WITCH_DOCTOR = 11831, NPC_VOODOO_SPIRIT = 15009, NPC_JUNGLE_TOAD = 15010,
                   NPC_GURUBASHI_BERSERKER = 11352, NPC_SON_OF_HAKKAR = 11357;
constexpr uint32_t NPC_BAT = 11368, NPC_BATRIDER = 14965, NPC_CHAINED_SPIRIT = 15117, NPC_VILEBRANCH = 11391;
// remainders 57 (Edge of Madness): the four rotating bosses, the brazier, the mojo
constexpr uint32_t NPC_GRILEK = 15082, NPC_HAZZARAH = 15083, NPC_WUSHOOLAY = 15085, NPC_NIGHTMARE_ILLUSION = 15163;
constexpr uint32_t GO_BRAZIER_OF_MADNESS = 180327, ITEM_MOJO_MADNESS = 19931, TYPE_RANDOM_BOSS = 10;
constexpr float kMadBrazierX = -11887.1f, kMadBrazierY = -1889.8f;   // the brazier's pack spawn
constexpr uint32_t kMadBosses[4] = {NPC_GRILEK, NPC_HAZZARAH, NPC_RENATAKI, NPC_WUSHOOLAY};
constexpr uint32_t FLAG_PACIFIED = 0x00020000u, FLAG_IMMUNE_PLAYER = 0x100u;
}  // namespace

bool World::ekMap5(uint32_t map) { return map == kMapZG; }
void World::ekInstanceData5(uint32_t type, uint32_t value, uint32_t nowMs) {
    if (inst_.map != kMapZG || type != TYPE_GAHZRANKA) return;
    if (value == 1 && !ek_.zgGahzTriggered && !scriptedBossLocked(NPC_GAHZRANKA)) {   // TYPE_GAHZRANKA: event_scripts starts the lure encounter
        ek_.zgGahzTriggered = true;
        ek_.zgGahzAt = nowMs + 2500;   // let the database event respawn its configured creature first
        // remainders 37 (boss_gahzranka Reset): the spell timers seed on the
        // pull, not here - a raid that lured him and waited got all three
        // casts the moment it engaged
    } else if (value == DONE) {
        ek_.zgGahzTriggered = true;
        ek_.zgGahzAt = 0;
    }
}
void World::ekObjectUse5(Entity& go, uint32_t nowMs) {
    if (inst_.map != kMapZG) return;
    // remainders 57: the Brazier of Madness - using it with a Gurubashi Mojo
    // Madness in the bags extinguishes it and calls the boss (using the mojo
    // itself near the brazier does the same, offline_professions.cpp)
    if (go.entry == GO_BRAZIER_OF_MADNESS) {
        if (hasItemInBags(ITEM_MOJO_MADNESS) && zgSummonMadness(nowMs)) removePlayerItems(ITEM_MOJO_MADNESS, 1);
        return;
    }
    // go_gong_of_bethekk: the gong calls Arlokk (she has no spawn in the shipped
    // pack and the gong did nothing, so she could never be fought at all)
    if (go.entry != GO_GONG_OF_BETHEKK) return;
    if (instData(1) == DONE || instData(1) == 1) return;   // TYPE_ARLOKK done or in progress
    for (Entity& e : pool_) if (e.used && e.entry == NPC_ARLOKK && e.alive()) return;
    instData_[kMapZG][1] = 1;   // IN_PROGRESS
    if (Entity* a = summonCreature(NPC_ARLOKK, -11530.0f, -1628.0f, 41.4f, 3.14f, 0, nowMs)) {
        a->homeX = a->x; a->homeY = a->y; a->homeZ = a->z;
        ek_.arlGuid = a->guid;
        if (player_ && player_->alive()) ekHostileTo(*a, *player_);
    }
}

void World::ekCreatureCreated5(Entity& e) {
    if (e.entry != NPC_GAHZRANKA || e.summoned || ek_.zgGahzTriggered || instData(TYPE_GAHZRANKA) == 1) return;
    e.hidden = true;
    e.victim = e.target = 0;
    e.threatCount = 0;
}

void World::ekDied5(Entity& e, uint32_t nowMs) {
    if (inst_.map != kMapZG) return;
    if (e.entry == NPC_THEKAL && ek_.zgThekalTiger) ek_.zgThekalDone = true;
    if (e.entry == NPC_GAHZRANKA) {
        instData_[kMapZG][TYPE_GAHZRANKA] = DONE; ek_.zgGahzGuid = 0; ek_.zgGahzAt = 0;
        instanceDone_[kMapZG].push_back(NPC_GAHZRANKA);   // scripted lockout (he is lured, not a plain spawn kill)
        scriptedBossDied_.push_back(NPC_GAHZRANKA);
    }
    if (e.entry == NPC_VENOXIS && !e.summoned)   // boss_venoxis JustDied: a last Poison Cloud
        castSpell(e, 23861, e.guid, nullptr, nowMs, true, 0);
    if (e.entry == NPC_ARLOKK) {   // boss_arlokk JustDied (gong-summoned)
        aiSay(e, 10450, -1, nullptr);   // SAY_DEATH
        removeAurasOf(e, 24190, nowMs);
        e.hidden = false;
        e.unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_SPAWNING);
        emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, (int32_t)e.unitFlags, 0, 0);
        e.scale = 1.0f;
        emit(SimEvent::UnitField, e.guid, 0, 4, (int32_t)std::bit_cast<uint32_t>(e.scale), 0, 0);
        ekObjectState(GO_ARLOKK_FORCE_FIELD, 0);
        for (auto& [g, at] : ek_.arlProwlers) if (Entity* pr = entity(g); pr && pr->alive()) pr->despawnMs = nowMs + 1;
        ek_.arlProwlers.clear();
        ek_.arlAggro = ek_.arlPhase2 = ek_.arlVanished = false;
    }
    if (e.entry == NPC_HAKKAR && !e.summoned) instData_[kMapZG][9] = DONE;   // TYPE_HAKKAR
    if (e.entry == NPC_JINDO && !e.summoned) {   // boss_jindo JustDied: DespawnAllSummons
        instData_[kMapZG][11] = DONE;   // TYPE_JINDO
        for (uint64_t g : ek_.jinSummons) if (Entity* s = entity(g); s && s->alive()) s->despawnMs = nowMs + 1;
        ek_.jinSummons.clear();
        ek_.jinAggro = false;
    }
    for (const ZgPriest& p : kPriests) if (e.entry == p.entry && (!e.summoned || p.entry == NPC_ARLOKK)) instData_[kMapZG][p.type] = DONE;   // (Arlokk is gong-summoned)
    if (e.entry == NPC_OHGAN) ek_.manOhganDead = true;   // boss_mandokir: TYPE_OHGAN DONE, his enrage follows
    // remainders 57 (instance_zulgurub OnCreatureDeath): an Edge of Madness
    // boss's death is TYPE_RANDOM_BOSS DONE - no second boss this lockout
    if (std::find(std::begin(kMadBosses), std::end(kMadBosses), e.entry) != std::end(kMadBosses)) {
        instData_[kMapZG][TYPE_RANDOM_BOSS] = DONE;
        instanceDone_[kMapZG].push_back(e.entry);   // scripted lockout (he is summoned, not a plain spawn kill)
        scriptedBossDied_.push_back(e.entry);
        if (ek_.zgMadGuid == e.guid) ek_.zgMadGuid = 0;
        ek_.zgMadAggro = false;
        for (Entity& ill : pool_)
            if (ill.used && ill.objType == 3 && ill.entry == NPC_NIGHTMARE_ILLUSION && ill.alive()) ill.despawnMs = nowMs + 1;
    }
    if (e.entry == NPC_WITCH_DOCTOR && !e.summoned) {   // npc_hakkari_doctor JustDied: the voodoo spirit hunts the killer
        if (player_ && player_->alive())
            if (Entity* s = summonCreature(NPC_VOODOO_SPIRIT, e.x, e.y, e.z, e.o, 25000, nowMs)) sendAt(*s, *player_);
    }
    if (e.entry == NPC_SON_OF_HAKKAR && !e.summoned)   // npc_fils_hakkar JustDied: Poisonous Blood
        castSpell(e, 24320, e.guid, nullptr, nowMs, true, 0);
    ek_.zgTrash.erase(e.guid);
    ek_.zgPowerAt = 0;   // (UpdateHakkarPowerStacks now)
}

bool World::ekDamage5(Entity& src, Entity& e, int32_t& damage, uint32_t nowMs) {
    // mob_shade_of_jindo DamageTaken: only the deluded can hurt a Shade
    if (e.entry == NPC_SHADE_OF_JINDO && src.guid != ek_.jinDelusionGuid && !hasAura(src, 24306)) {
        damage = 0;
        return true;
    }
    if (e.objType != 3 || e.summoned || ek_.zgThekalDone) return false;
    int index = e.entry == NPC_THEKAL ? 0 : e.entry == NPC_LORKHAN ? 1 : e.entry == NPC_ZATH ? 2 : -1;
    if (index < 0 || (index == 0 && ek_.zgThekalTiger)) return false;
    if (ek_.zgThekalFeigned[index]) { damage = 0; return true; }
    if (damage < e.hp) return false;

    // boss_thekalBaseAI::JustPreventedDeath: the lethal blow becomes a feign, not a death.
    damage = std::max(0, e.hp - 1);
    ek_.zgThekalGuid[index] = e.guid;
    ek_.zgThekalFeigned[index] = true;
    ek_.zgThekalReviveAt[index] = nowMs + 10000;
    e.unitFlags |= FLAG_NOT_SELECTABLE;
    emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, (int32_t)e.unitFlags, 0, 0);
    setStandState(e, 7);   // UNIT_STAND_STATE_DEAD
    castSpell(e, SPELL_PACIFY_SELF, e.guid, nullptr, nowMs, true, 0);
    e.victim = e.target = 0;
    e.threatCount = 0;
    e.moving = false;
    e.aiState = 0;
    brain(e, nowMs).inCombat = false;
    return true;
}

void World::ekTick5(uint32_t nowMs) {
    if (inst_.map != kMapZG || !player_) return;
    tickThekal(nowMs);
    tickJeklik(nowMs);
    tickMandokir(nowMs);
    tickRenataki(nowMs);
    tickMadness(nowMs);
    tickZgTrash(nowMs);
    tickArlokk(nowMs);
    tickHakkar(nowMs);
    tickJindo(nowMs);
    if (!ek_.zgGahzTriggered && instData(TYPE_GAHZRANKA) != DONE) {
        if (Entity* g = nearestOfEntry(NPC_GAHZRANKA, -11709.35f, -1749.97f, 600.0f); g && g->alive() && !g->hidden) {
            g->hidden = true; g->victim = g->target = 0; g->threatCount = 0;
            emit(SimEvent::Vanish, g->guid, 0, 0, 0);
        }
    }
    if (ek_.zgGahzTriggered && instData(TYPE_GAHZRANKA) != DONE) {
        Entity* g = ek_.zgGahzGuid ? entity(ek_.zgGahzGuid) : nullptr;
        if (!g || !g->alive()) {
            g = nullptr;
            for (Entity& candidate : pool_) if (candidate.used && candidate.objType == 3 && candidate.entry == NPC_GAHZRANKA && candidate.alive())
                if (!candidate.hidden || candidate.summoned) { g = &candidate; break; }
            if (!g && ek_.zgGahzAt && nowMs >= ek_.zgGahzAt) {
                for (Entity& candidate : pool_) if (candidate.used && candidate.objType == 3 && candidate.entry == NPC_GAHZRANKA && candidate.alive()) { g = &candidate; break; }
                if (!g) g = summonCreature(NPC_GAHZRANKA, -11709.3476f, -1749.965f, 8.733f, 5.3478f, 0, nowMs);
                if (g) {
                    g->homeX = -11688.95f; g->homeY = -1777.21f; g->homeZ = 12.593f;
                    moveEntity(*g, g->homeX, g->homeY, nowMs);
                }
                ek_.zgGahzAt = 0;
            }
        }
        if (g && g->alive()) {
            if (ek_.zgGahzGuid != g->guid) {
                g->homeX = -11688.95f; g->homeY = -1777.21f; g->homeZ = 12.593f;
                if (std::hypot(g->x - g->homeX, g->y - g->homeY) > 2.0f) moveEntity(*g, g->homeX, g->homeY, nowMs);
            }
            ek_.zgGahzGuid = g->guid;
            if (g->hidden) { g->hidden = false; emit(SimEvent::Appear, g->guid, 0, 0, 0); }
            // a lure fired before his pack spawn loaded summons him; the
            // spawn loading later must not leave a second Gahz'ranka up
            for (Entity& other : pool_)
                if (other.used && other.objType == 3 && other.entry == NPC_GAHZRANKA && other.alive() &&
                    other.guid != g->guid && !other.hidden) {
                    other.hidden = true; other.victim = other.target = 0; other.threatCount = 0;
                    emit(SimEvent::Vanish, other.guid, 0, 0, 0);
                }
            // remainders 37 (boss_gahzranka): the extracted list carried the
            // same three casts on the same timers as this hand-run rotation,
            // so every spell landed twice; the hand port runs it alone, with
            // timers seeded on the pull and rearmed only on a landed cast
            // (CAST_OK), and Massive Geyser's threat wipe only when it lands
            for (uint32_t sp : {SPELL_GAHZ_FROST_BREATH, SPELL_GAHZ_MASSIVE_GEYSER, SPELL_GAHZ_SLAM})
                kdStripExtracted(*g, sp, nowMs);
            if (!g->victim) {
                if (ek_.zgGahzAggro && !brain(*g, nowMs).inCombat) ek_.zgGahzAggro = false;   // Reset: re-seed next pull
            } else {
                if (!ek_.zgGahzAggro) {
                    ek_.zgGahzAggro = true;
                    ek_.zgGahzSpellAt[0] = nowMs + 8000;
                    ek_.zgGahzSpellAt[1] = nowMs + 25000;
                    ek_.zgGahzSpellAt[2] = nowMs + 17000;
                }
                Entity* v = entity(g->victim);
                if (v && v->alive() && nowMs >= ek_.zgGahzSpellAt[0]) {
                    if (aiTryCast(*g, v, SPELL_GAHZ_FROST_BREATH, 0, 100, nowMs) == 0)
                        ek_.zgGahzSpellAt[0] = nowMs + 8000 + rng_.below(12001);
                } else if (nowMs >= ek_.zgGahzSpellAt[1]) {
                    std::vector<Entity*> cand;
                    for (int i = 0; i < g->threatCount; ++i)
                        if (Entity* t = entity(g->threat[i].who); t && t->alive()) cand.push_back(t);
                    if (!cand.empty()) {
                        Entity* t = cand[rng_.below((uint32_t)cand.size())];
                        if (aiTryCast(*g, t, SPELL_GAHZ_MASSIVE_GEYSER, 0, 100, nowMs) == 0) {
                            ek_.zgGahzSpellAt[1] = nowMs + 16000 + rng_.below(8001);
                            g->threatCount = 0; ekHostileTo(*g, *t);   // DoResetThreat
                        }
                    }
                } else if (v && v->alive() && nowMs >= ek_.zgGahzSpellAt[2]) {
                    if (aiTryCast(*g, v, SPELL_GAHZ_SLAM, 0, 100, nowMs) == 0)
                        ek_.zgGahzSpellAt[2] = nowMs + 12000 + rng_.below(8001);
                }
            }
        }
    }
    // Hakkar's Power: one stack per living priest (UpdateHakkarPowerStacks)
    if (nowMs >= ek_.zgPowerAt) {
        ek_.zgPowerAt = nowMs + 2000;
        if (Entity* h = nearestOfEntry(NPC_HAKKAR, player_->x, player_->y, 600.0f)) if (h->alive()) {
            int need = 0;
            for (const ZgPriest& p : kPriests) need += instData(p.type) == DONE || allSpawnsDead(p.entry) ? 0 : 1;
            if (need != ek_.zgStacks || (need && !hasAura(*h, SPELL_HAKKAR_POWER))) {
                removeAurasOf(*h, SPELL_HAKKAR_POWER, nowMs);
                for (int i = 0; i < need; ++i) castSpell(*h, SPELL_HAKKAR_POWER, h->guid, nullptr, nowMs, true, 0);
                ek_.zgStacks = need;
            }
        }
    }
    // Mar'li's pull: her temple's spiders and shadowcasters join in
    if (Entity* m = nearestOfEntry(NPC_MARLI, player_->x, player_->y, 150.0f)) {
        if (m->alive() && m->victim && !ek_.zgMarliPulled) {
            ek_.zgMarliPulled = true;
            if (Entity* v = entity(m->victim))
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.alive() && !e.victim && !e.summoned && std::hypot(e.x - m->x, e.y - m->y) < 80.0f &&
                        std::find(std::begin(kMarliTrash), std::end(kMarliTrash), e.entry) != std::end(kMarliTrash))
                        ekHostileTo(e, *v);
        } else if (m->alive() && !m->victim && !brain(*m, nowMs).inCombat) ek_.zgMarliPulled = false;
        tickMarli(*m, nowMs);
    }
    // High Priest Venoxis (boss_venoxis, remainders 34 D3): the extracted list merged
    // both phases, so the troll cast Venom Spit / Poison Cloud and the snake kept
    // Holy Fire / Renew / Holy Wrath; Parasitic Serpent also rearmed every 1 s and
    // summoned nothing. Hand-run the rotation phase-gated (the 50 % Snake Form and
    // 20 % Frenzy stay the extracted health events); phase-one timers rearm landed or
    // not, phase-two only on CAST_OK, as upstream. The transform interrupts his cast,
    // resets threat and doubles his scale; an evade despawns his serpents (the
    // Razzashi Cobras' respawn at home is not ported).
    if (Entity* vx = nearestOfEntry(NPC_VENOXIS, player_->x, player_->y, 150.0f); vx && vx->alive() && !vx->summoned) {
        static const uint32_t kVenSpells[9] = {23858, 23859, 23860, 23895, 23979, 23861, 3391, 23862, 23865};
        for (uint32_t s : kVenSpells) kdStripExtracted(*vx, s, nowMs);
        if (vx->victim && (vx->z > 43.0f || vx->z < 27.0f)) {   // the anti-exploit evade
            aiEnterEvade(*vx, brain(*vx, nowMs), nowMs);
        } else if (vx->victim) {
            // the transform itself is hand-run too: the extracted health event only
            // lands where the database gave him no AI of its own, so on the shipped
            // pack he never changed form at all
            if (!ek_.venPhase2 && vx->maxHp && vx->hp * 2 < (int32_t)vx->maxHp) {
                aiSay(*vx, 10026, -1, nullptr);   // SAY_TRANSFORM
                aiTryCast(*vx, vx, 23849, 0x2u, 100, nowMs);   // SPELL_SNAKE_FORM, triggered
            }
            if (vx->maxHp && vx->hp * 5 < (int32_t)vx->maxHp)   // Frenzy under 20 %
                aiTryCast(*vx, vx, 8269, 0x20u, 100, nowMs);   // CF_AURA_NOT_PRESENT
            const bool snake = ek_.venPhase2 || hasAura(*vx, 23849);
            if (snake && !ek_.venPhase2) {
                ek_.venPhase2 = true;
                cancelSpellCast(*vx, 35, nowMs);
                vx->threatCount = 0; vx->victim = vx->target = 0;
                vx->scale *= 2.0f;
                emit(SimEvent::UnitField, vx->guid, 0, 4, (int32_t)std::bit_cast<uint32_t>(vx->scale), 0, 0);
                if (Entity* t = raidVictim()) ekHostileTo(*vx, *t);
            }
            Entity* v = entity(vx->victim);
            auto randomAttacker = [&]() -> Entity* {
                std::vector<Entity*> cand;
                for (int i = 0; i < vx->threatCount; ++i)
                    if (Entity* t = entity(vx->threat[i].who); t && t->alive()) cand.push_back(t);
                return cand.empty() ? nullptr : cand[rng_.below((uint32_t)cand.size())];
            };
            // seed on first sight of each timer (Reset values), then phase-gated casts
            static const uint32_t kVenInit[9] = {7500, 35000, 10000, 30500, 30000, 2000, 5000, 5500, 10000};
            for (int i = 0; i < 9; ++i) if (!ek_.venT[i]) ek_.venT[i] = nowMs + kVenInit[i];
            if (!snake) {
                struct P1 { int i; uint32_t spell, lo, hi; bool self; };
                for (const P1& c : {P1{0, 23858, 14000, 16000, true}, P1{1, 23859, 16000, 18000, true},
                                    P1{2, 23860, 8000, 12000, false}, P1{3, 23895, 20000, 22000, true},
                                    P1{4, 23979, 15000, 25000, false}}) {
                    if (nowMs < ek_.venT[c.i]) continue;
                    aiTryCast(*vx, c.self ? vx : v, c.spell, 0, 100, nowMs);
                    ek_.venT[c.i] = nowMs + c.lo + rng_.below(c.hi - c.lo + 1);
                }
            } else {
                struct P2 { int i; uint32_t spell, lo, hi; int who; };   // who: 0 victim, 1 random attacker
                for (const P2& c : {P2{5, 23861, 7000, 10000, 0}, P2{6, 3391, 10000, 20000, 0},
                                    P2{7, 23862, 15000, 20000, 1}, P2{8, 23865, 10000, 10000, 1}}) {
                    if (nowMs < ek_.venT[c.i]) continue;
                    Entity* t = c.who ? randomAttacker() : v;
                    if (!t) { if (c.i == 8) ek_.venT[c.i] = nowMs + 1000; continue; }
                    if (aiTryCast(*vx, t, c.spell, 0, 100, nowMs) != 0) continue;
                    ek_.venT[c.i] = nowMs + c.lo + rng_.below(c.hi - c.lo + 1);
                    if (c.i == 8)   // Parasitic Serpent: the serpent itself joins on its host
                        if (Entity* s = summonCreature(NPC_VENOXIS_SERPENT, t->x, t->y, t->z, 0, 0, nowMs)) {
                            ek_.venAdds.push_back(s->guid);
                            ekHostileTo(*s, *t);
                        }
                }
            }
        } else if (!vx->threatCount) {   // Reset / evade home
            if (ek_.venPhase2) {
                vx->scale /= 2.0f;
                emit(SimEvent::UnitField, vx->guid, 0, 4, (int32_t)std::bit_cast<uint32_t>(vx->scale), 0, 0);
            }
            ek_.venPhase2 = false;
            for (uint32_t& t : ek_.venT) t = 0;
            for (uint64_t g : ek_.venAdds) if (Entity* s = entity(g); s && s->alive()) s->despawnMs = nowMs + 1;
            ek_.venAdds.clear();
        }
    }
}

void World::tickThekal(uint32_t nowMs) {
    if (ek_.zgThekalDone) return;
    bool allFeigning = true;
    for (bool feigned : ek_.zgThekalFeigned) allFeigning = allFeigning && feigned;
    for (int i = 0; i < 3; ++i)   // a feigned brother stays at 1 health: no regeneration or heals while he lies there (the pack's creature stats gave them regeneration)
        if (ek_.zgThekalFeigned[i])
            if (Entity* f = entity(ek_.zgThekalGuid[i]); f && f->alive() && f->hp > 1) f->hp = 1;

    if (ek_.zgThekalTigerPending && nowMs >= ek_.zgThekalTigerAt) {
        Entity* thekal = entity(ek_.zgThekalGuid[0]);
        if (thekal && thekal->alive()) {
            thekal->unitFlags &= ~FLAG_NOT_SELECTABLE;
            emit(SimEvent::UnitField, thekal->guid, 0, UF_FLAGS, (int32_t)thekal->unitFlags, 0, 0);
            setStandState(*thekal, 0);
            removeAurasOf(*thekal, SPELL_PACIFY_SELF, nowMs);
            thekal->hp = (int32_t)thekal->maxHp;
            castSpell(*thekal, SPELL_THEKAL_TIGER_FORM, thekal->guid, nullptr, nowMs, true, 0);
            castSpell(*thekal, SPELL_THEKAL_RESURRECT, thekal->guid, nullptr, nowMs, true, 0);
            brain(*thekal, nowMs).invincibleHp = 0;   // (his template is UNKILLABLE - the 1 HP floor held him up in the Tiger phase; the script lets him die there)
            ek_.zgThekalTiger = true;
            ek_.zgThekalTigerPending = false;
            ek_.zgThekalFeigned[0] = false;
            ek_.zgThekalEnraged = false;
            if (player_->alive()) ekHostileTo(*thekal, *player_);
            else for (Entity* b : bots_) if (b && b->alive()) { ekHostileTo(*thekal, *b); break; }
        }
    }

    for (int i = 0; i < 3; ++i) {
        if (!ek_.zgThekalFeigned[i] || !ek_.zgThekalReviveAt[i] || nowMs < ek_.zgThekalReviveAt[i]) continue;
        if (allFeigning) {
            // Both Zealots stay down; Thekal's resurrect timer begins his Tiger phase.
            ek_.zgThekalReviveAt[i] = 0;
            if (i == 0 && !ek_.zgThekalTigerPending && !ek_.zgThekalTiger) {
                if (Entity* thekal = entity(ek_.zgThekalGuid[0]); thekal && thekal->alive()) {
                    thekal->hp = (int32_t)thekal->maxHp;
                    thekal->unitFlags |= FLAG_NOT_SELECTABLE;
                    emit(SimEvent::UnitField, thekal->guid, 0, UF_FLAGS, (int32_t)thekal->unitFlags, 0, 0);
                    setStandState(*thekal, 0);
                    removeAurasOf(*thekal, SPELL_PACIFY_SELF, nowMs);
                    castSpell(*thekal, SPELL_THEKAL_RESURRECT_VISUAL, thekal->guid, nullptr, nowMs, true, 0);
                    ek_.zgThekalTigerPending = true;
                    ek_.zgThekalTigerAt = nowMs + 5000;
                }
            }
            continue;
        }
        Entity* unit = entity(ek_.zgThekalGuid[i]);
        if (!unit || !unit->alive()) { ek_.zgThekalFeigned[i] = false; ek_.zgThekalReviveAt[i] = 0; continue; }
        ek_.zgThekalFeigned[i] = false;
        ek_.zgThekalReviveAt[i] = 0;
        unit->unitFlags &= ~FLAG_NOT_SELECTABLE;
        emit(SimEvent::UnitField, unit->guid, 0, UF_FLAGS, (int32_t)unit->unitFlags, 0, 0);
        setStandState(*unit, 0);
        removeAurasOf(*unit, SPELL_PACIFY_SELF, nowMs);
        unit->hp = (int32_t)unit->maxHp;
        unit->victim = unit->target = 0;
        unit->threatCount = 0;
        castSpell(*unit, SPELL_THEKAL_RESURRECT, unit->guid, nullptr, nowMs, true, 0);
        if (player_->alive()) ekHostileTo(*unit, *player_);
        else for (Entity* b : bots_) if (b && b->alive()) { ekHostileTo(*unit, *b); break; }
    }

    if (ek_.zgThekalTiger && !ek_.zgThekalEnraged) {
        if (Entity* thekal = entity(ek_.zgThekalGuid[0]); thekal && thekal->alive() && thekal->hp * 100 < (int32_t)thekal->maxHp * 11) {
            castSpell(*thekal, SPELL_THEKAL_ENRAGE, thekal->guid, nullptr, nowMs, true, 0);
            ek_.zgThekalEnraged = true;
        }
    }
}

// boss_marli: the pull hatches four eggs (the nearest ready ones), the troll every 20-30 s one to four more; her spider form
// (her own cast every 35 s) - Enveloping Webs on her target, a Charge on the next, and after 35 s back to the troll; Reset:
// the eggs ready again, her spawn gone
void World::tickMarli(Entity& m, uint32_t nowMs) {
    auto hatch = [&](int n) {
        for (int i = 0; i < n; ++i) {
            Entity* best = nullptr; float bd = 1e9f;
            for (Entity& g : goPool_)
                if (g.used && g.entry == 179985 && g.goState == 1) { const float d = std::hypot(g.x - m.x, g.y - m.y); if (d < bd) { bd = d; best = &g; } }
            if (!best) return;
            setObjectState(*best, 0);
            if (Entity* sp = summonCreature(15041, best->x, best->y, best->z, 0, 0, nowMs)) {
                std::vector<Entity*> grp; for (Entity* x : naxxGroup()) if (x && x->alive()) grp.push_back(x);
                if (!grp.empty()) ekHostileTo(*sp, *grp[rng_.below((uint32_t)grp.size())]);
            }
        }
    };
    if (!m.alive() || brain(m, nowMs).evading || (!m.victim && !ek_.marliHatched)) {   // Reset (her evade)
        if (ek_.marliHatched) {
            for (Entity& g : goPool_) if (g.used && g.entry == 179985 && g.goState == 0) setObjectState(g, 1);
            if (m.alive()) for (Entity& e : pool_) if (e.used && e.summoned && e.entry == 15041 && e.alive()) e.despawnMs = nowMs + 1;
        }
        ek_.marliHatched = false; ek_.marliSpiderAt = ek_.marliTrollAt = 0; ek_.marliWebAt = ek_.marliChargeAt = 0;
        ek_.marliCdInit = false;   // Reset re-seeds her cast timers
        if (m.alive()) brain(m, nowMs).spells.clear();   // (the gate below rebuilds the troll list at the pull)
        return;
    }
    // The extracted spell list carries both forms' casts (the script's timers, merged): the troll
    // was casting Corrosive Poison / Thrash and the spider kept Poison Bolt Volley / Drain Life /
    // Enlarge. Gate the list to the form she is in; each form's timers keep their remaining time
    // across the change, as upstream (they only tick in their own phase).
    {
        static const uint32_t kMarliSpells[5] = {24099, 24300, 24109, 24111, 3391};   // troll: Volley, Drain Life, Enlarge; spider: Corrosive Poison, Thrash
        const bool spiderForm = hasAura(m, 24084);
        const size_t lo = spiderForm ? 3 : 0, hi = spiderForm ? 5 : 3;
        Brain& mb = brain(m, nowMs);
        if (!ek_.marliCdInit && data_) {
            ek_.marliCdInit = true;
            if (const CreatureAIInfo* ai = data_->creatureAIInfo(NPC_MARLI); ai && ai->spellList)
                if (auto it = data_->spellLists.find(ai->spellList); it != data_->spellLists.end())
                    for (size_t i = 0; i < 5; ++i)
                        for (const AISpellEntry& e : it->second) if (e.spell == kMarliSpells[i]) ek_.marliCd[i] = e.initMin;
        }
        bool gated = mb.spells.size() == hi - lo;
        if (gated) for (const Brain::Spell& sp : mb.spells) {
            bool in = false;
            for (size_t i = lo; i < hi; ++i) in = in || (sp.e && sp.e->spell == kMarliSpells[i]);
            if (!in) gated = false;
        }
        if (!gated && data_) {
            for (const Brain::Spell& sp : mb.spells)   // the outgoing form's timers, kept for her return
                for (size_t i = 0; i < 5; ++i) if (sp.e && sp.e->spell == kMarliSpells[i]) ek_.marliCd[i] = sp.cooldown;
            std::vector<Brain::Spell> kept;
            if (const CreatureAIInfo* ai = data_->creatureAIInfo(NPC_MARLI); ai && ai->spellList)
                if (auto it = data_->spellLists.find(ai->spellList); it != data_->spellLists.end())
                    for (size_t i = lo; i < hi; ++i)
                        for (const AISpellEntry& e : it->second)
                            if (e.spell == kMarliSpells[i]) kept.push_back({&e, ek_.marliCd[i]});
            mb.spells = std::move(kept);
        }
    }
    if (!ek_.marliHatched) {   // Aggro
        ek_.marliHatched = true;
        castSpell(m, 24083, m.guid, nullptr, nowMs, true, 0);   // (Hatch, the visual)
        hatch(4);
        ek_.marliSpawnAt = nowMs + 20000; ek_.marliTrollAt = nowMs;
    }
    const bool spider = hasAura(m, 24084);
    if (spider && !ek_.marliSpiderAt) { ek_.marliSpiderAt = nowMs; ek_.marliWebAt = nowMs + 5000; ek_.marliChargeAt = 0; }
    if (!spider) {
        ek_.marliSpiderAt = 0;
        if (!ek_.marliTrollAt) ek_.marliTrollAt = nowMs;
        if (nowMs >= ek_.marliTrollAt + 35000) {   // the spider (SAY_TRANSFORM, Spider Form)
            aiSay(m, 10443, -1, nullptr);
            castSpell(m, 24084, m.guid, nullptr, nowMs, true, 0);
            ek_.marliTrollAt = 0;
            return;
        }
        if (nowMs >= ek_.marliSpawnAt) { hatch(1 + (int)rng_.below(4)); ek_.marliSpawnAt = nowMs + 20000 + rng_.below(10000); }
        return;
    }
    if (ek_.marliWebAt && nowMs >= ek_.marliWebAt && m.victim) {   // Enveloping Webs, then the Charge 1 s later
        castSpell(m, 24110, m.victim, nullptr, nowMs, false, 0);
        ek_.marliWebAt = 0; ek_.marliChargeAt = nowMs + 1000;
    }
    if (ek_.marliChargeAt && nowMs >= ek_.marliChargeAt) {
        ek_.marliChargeAt = 0; ek_.marliWebAt = nowMs + 10000 + rng_.below(10000);
        std::vector<Entity*> grp; for (Entity* x : naxxGroup()) if (x && x->alive() && x->guid != m.victim) grp.push_back(x);
        if (!grp.empty()) { Entity* t = grp[rng_.below((uint32_t)grp.size())]; castSpell(m, 22911, t->guid, nullptr, nowMs, true, 0); m.threatCount = 0; ekHostileTo(m, *t); }
    }
    if (nowMs >= ek_.marliSpiderAt + 35000) {   // back to the troll
        removeAurasOf(m, 24084, nowMs);
        castSpell(m, 24085, m.guid, nullptr, nowMs, true, 0);
        ek_.marliSpiderAt = 0; ek_.marliTrollAt = nowMs;
    }
}

// boss_jeklik (remainders 35): none of her rotation was ported - the extracted
// list merged both forms and the bat summons never happened. Bat form over
// 50 % (Charge at the nearest attacker 10-40 yd away, Screech, Sonic Burst,
// Swoop, Pierce Armor; six ground bats every 65 s), humanoid under it (the
// change wipes threat; Shadow Word: Pain, Great Heal with no health gate,
// Mind Flay, Curse of Blood; a flying batrider every 10 s). Timers rearm only
// on a landed cast, one ability a second, as upstream; the Screech-failure
// slip that overwrote the Charge timer is not reproduced. Her idle Green
// Channeling / scale changes are presentation and stay out.
void World::tickJeklik(uint32_t nowMs) {
    Entity* j = nearestOfEntry(NPC_JEKLIK, player_->x, player_->y, 300.0f);
    if (!j || !j->alive() || j->summoned) return;
    for (uint32_t s : {24408u, 6605u, 23918u, 23919u, 12097u, 23952u, 23954u, 23953u, 16098u})
        kdStripExtracted(*j, s, nowMs);
    if (!j->victim) {   // Reset / evade: re-seed, bats gone
        if (ek_.jekAggro) {
            ek_.jekAggro = ek_.jekPhase2 = false;
            removeAurasOf(*j, 23966, nowMs);
            for (Entity& e : pool_)
                if (e.used && e.summoned && e.alive() && (e.entry == NPC_BAT || e.entry == NPC_BATRIDER)) e.despawnMs = nowMs + 1;
        }
        return;
    }
    if (!ek_.jekAggro) {   // Aggro
        ek_.jekAggro = true; ek_.jekPhase2 = false;
        aiSay(*j, 10027, -1, nullptr);
        castSpell(*j, 23966, j->guid, nullptr, nowMs, true, 0);   // Bat Form
        ek_.jekChargeAt = nowMs + 10000; ek_.jekScreechAt = nowMs + 12000;
        ek_.jekSonicAt = nowMs + 12000; ek_.jekSwoopAt = nowMs + 8000;
        ek_.jekPierceAt = nowMs + 9000; ek_.jekGroundBatAt = nowMs + 40000;
        ek_.jekPainAt = ek_.jekHealAt = ek_.jekFlayAt = ek_.jekCurseAt = ek_.jekFlyBatAt = 0;
        ek_.jekGcdUntil = 0;
    }
    auto randomAttacker = [&]() -> Entity* {
        std::vector<Entity*> cand;
        for (int i = 0; i < j->threatCount; ++i)
            if (Entity* t = entity(j->threat[i].who); t && t->alive()) cand.push_back(t);
        return cand.empty() ? nullptr : cand[rng_.below((uint32_t)cand.size())];
    };
    const bool overHalf = j->maxHp && (int64_t)j->hp * 2 > (int64_t)j->maxHp;
    if (!ek_.jekPhase2 && j->maxHp && (int64_t)j->hp * 2 < (int64_t)j->maxHp) {   // under 50 %: humanoid, threat wiped
        ek_.jekPhase2 = true;
        removeAurasOf(*j, 23966, nowMs);
        for (int i = 0; i < j->threatCount; ++i) j->threat[i].value = j->threat[i].temp = 0;
        ek_.jekFlayAt = nowMs + 2000; ek_.jekPainAt = nowMs + 9000;
        ek_.jekHealAt = nowMs + 20000; ek_.jekCurseAt = nowMs + 26000;
        ek_.jekFlyBatAt = nowMs + 10000;
    }
    // summons tick before the casting gate, as upstream
    if (overHalf && nowMs >= ek_.jekGroundBatAt) {
        ek_.jekGroundBatAt = nowMs + 65000;
        aiSay(*j, 10370, -1, nullptr);
        for (int i = 0; i < 6; ++i)
            if (Entity* b = summonCreature(NPC_BAT, -12294.0f + (float)rng_.below(500) / 100.0f,
                                           -1382.0f + (float)rng_.below(500) / 100.0f, 144.8304f, 5.483f, 0, nowMs))
                if (Entity* t = randomAttacker()) ekHostileTo(*b, *t);
    }
    if (ek_.jekPhase2 && ek_.jekFlyBatAt && nowMs >= ek_.jekFlyBatAt) {
        ek_.jekFlyBatAt = nowMs + 10000;
        if (Entity* t = randomAttacker())
            if (Entity* b = summonCreature(NPC_BATRIDER, t->x, t->y, t->z + 15.0f, 0, 0, nowMs)) {
                b->unitFlags |= FLAG_NOT_SELECTABLE;
                emit(SimEvent::UnitField, b->guid, 0, UF_FLAGS, (int32_t)b->unitFlags, 0, 0);
                brain(*b, nowMs).nextIdleMove = nowMs + 2000;   // mob_batrider bomb clock
                aiSay(*j, 10369, -1, nullptr);
            }
    }
    // batriders bomb a random attacker (mob_batrider: 2 s, then every 5-10 s;
    // the throw is tracked per rider by its despawn-free bomb clock in brain)
    for (Entity& b : pool_) {
        if (!b.used || !b.summoned || !b.alive() || b.entry != NPC_BATRIDER) continue;
        Brain& bb = brain(b, nowMs);
        if (!bb.nextIdleMove) bb.nextIdleMove = nowMs + 2000;
        if (nowMs >= bb.nextIdleMove) {
            bb.nextIdleMove = nowMs + 5000 + rng_.below(5001);
            if (Entity* t = randomAttacker()) aiTryCast(b, t, 23970, 0x2u, 100, nowMs);   // Throw Liquid Fire, triggered
        }
        b.victim = b.target = 0; b.moving = false;   // it never moves or melees
    }
    if (nowMs < ek_.jekGcdUntil) return;
    Entity* v = entity(j->victim);
    if (!v || !v->alive()) return;
    if (!ek_.jekPhase2) {   // Charge > Screech > Sonic Burst > Swoop > Pierce Armor
        if (nowMs >= ek_.jekChargeAt) {
            Entity* best = nullptr; float bd = 1e9f;
            for (int i = 0; i < j->threatCount; ++i)
                if (Entity* t = entity(j->threat[i].who); t && t->alive()) {
                    const float d = std::hypot(t->x - j->x, t->y - j->y);
                    if (d >= 10.0f && d <= 40.0f && d < bd) { bd = d; best = t; }
                }
            if (!best) { ek_.jekChargeAt = nowMs + 2000; return; }
            if (aiTryCast(*j, best, 24408, 0, 100, nowMs) == 0) {
                ek_.jekChargeAt = nowMs + 15000 + rng_.below(15001);
                ek_.jekGcdUntil = nowMs + 1000;
            }
            return;
        }
        if (nowMs >= ek_.jekScreechAt) {
            if (aiTryCast(*j, v, 6605, 0, 100, nowMs) == 0) { ek_.jekScreechAt = nowMs + 30000; ek_.jekGcdUntil = nowMs + 1000; }
            return;
        }
        if (nowMs >= ek_.jekSonicAt) {
            if (aiTryCast(*j, v, 23918, 0, 100, nowMs) == 0) { ek_.jekSonicAt = nowMs + 20000 + rng_.below(4001); ek_.jekGcdUntil = nowMs + 1000; }
            return;
        }
        if (nowMs >= ek_.jekSwoopAt) {
            if (aiTryCast(*j, v, 23919, 0, 100, nowMs) == 0) { ek_.jekSwoopAt = nowMs + 12000 + rng_.below(3001); ek_.jekGcdUntil = nowMs + 1000; }
            return;
        }
        if (nowMs >= ek_.jekPierceAt) {
            if (aiTryCast(*j, v, 12097, 0, 100, nowMs) == 0) { ek_.jekPierceAt = nowMs + 16000 + rng_.below(2001); ek_.jekGcdUntil = nowMs + 1000; }
            return;
        }
        return;
    }
    // Shadow Word: Pain > Great Heal > Mind Flay > Curse of Blood
    if (nowMs >= ek_.jekPainAt) {
        if (Entity* t = randomAttacker(); t && aiTryCast(*j, t, 23952, 0, 100, nowMs) == 0) {
            ek_.jekPainAt = nowMs + 8000 + rng_.below(4001);
            ek_.jekGcdUntil = nowMs + 1000;
        }
        return;
    }
    if (nowMs >= ek_.jekHealAt) {
        if (aiTryCast(*j, j, 23954, 0, 100, nowMs) == 0) {
            aiSay(*j, 10494, -1, nullptr);
            ek_.jekHealAt = nowMs + 20000 + rng_.below(5001);
        }
        return;
    }
    if (nowMs >= ek_.jekFlayAt) {
        if (Entity* t = randomAttacker(); t && aiTryCast(*j, t, 23953, 0, 100, nowMs) == 0)
            ek_.jekFlayAt = nowMs + 25000 + rng_.below(5001);
        return;
    }
    if (nowMs >= ek_.jekCurseAt) {
        if (Entity* t = randomAttacker(); t && aiTryCast(*j, t, 16098, 0, 100, nowMs) == 0)
            ek_.jekCurseAt = nowMs + 25000 + rng_.below(5001);
        return;
    }
}

// boss_mandokir (remainders 35): none of his rotation was ported. He waits
// pacified while the Vilebranch speaker lives, aggros at 40 yd, summons Ohgan
// (Sunder / Thrash / Execute) and the nineteen chained spirits, and fights
// with Watch > Decapitate > Charge > Fear (only after a Charge, on arrival)
// > Whirlwind > Mortal Strike (victim under 50 %). Watch keeps upstream's
// target rule - a random player who is not his current victim - so alone
// with him it never picks you, exactly as upstream; moving or gaining threat
// under the gaze is a guaranteed Decapitate. Killing Ohgan enrages him once;
// killing a player levels him up and a spirit offers the resurrection.
// Timers rearm only on a landed cast. Ohgan's Execute timer underflow and
// the stale watch-target soft-lock are not reproduced.
void World::tickMandokir(uint32_t nowMs) {
    Entity* m = nearestOfEntry(NPC_MANDOKIR, player_->x, player_->y, 300.0f);
    if (!m || !m->alive() || m->summoned) return;
    for (uint32_t s : {24408u, 19134u, 13736u, 16856u, 24318u, 24314u, 24315u})
        kdStripExtracted(*m, s, nowMs);
    if (!ek_.manVileDead) {   // the speaker gate
        Entity* vb = nearestOfEntry(NPC_VILEBRANCH, m->x, m->y, 100.0f);
        if (vb && vb->alive()) {
            if (!(m->unitFlags & FLAG_PACIFIED)) {
                m->unitFlags |= FLAG_PACIFIED | FLAG_SPAWNING | FLAG_NOT_SELECTABLE | FLAG_IMMUNE_PLAYER;
                emit(SimEvent::UnitField, m->guid, 0, UF_FLAGS, (int32_t)m->unitFlags, 0, 0);
                m->victim = m->target = 0; m->threatCount = 0;
            }
            return;
        }
        ek_.manVileDead = true;
        m->unitFlags &= ~(FLAG_PACIFIED | FLAG_SPAWNING | FLAG_NOT_SELECTABLE | FLAG_IMMUNE_PLAYER);
        emit(SimEvent::UnitField, m->guid, 0, UF_FLAGS, (int32_t)m->unitFlags, 0, 0);
        m->homeX = -12195.0f; m->homeY = -1948.0f; m->homeZ = 130.0f;
    }
    if (ek_.manVileDead && (m->unitFlags & (FLAG_PACIFIED | FLAG_IMMUNE_PLAYER))) {   // (the template itself carries the immunity)
        m->unitFlags &= ~(FLAG_PACIFIED | FLAG_SPAWNING | FLAG_NOT_SELECTABLE | FLAG_IMMUNE_PLAYER);
        emit(SimEvent::UnitField, m->guid, 0, UF_FLAGS, (int32_t)m->unitFlags, 0, 0);
    }
    if (!m->victim && player_->alive() && std::hypot(player_->x - m->x, player_->y - m->y) < 40.0f &&
        std::fabs(player_->z - m->z) < 20.0f)
        ekHostileTo(*m, *player_);   // MoveInLineOfSight: 40 yd
    if (!m->victim) {   // Reset / evade
        if (ek_.manAggro) {
            ek_.manAggro = ek_.manEnraged = ek_.manOhganDead = ek_.manKillSeen = false;
            ek_.manWatchGuid = ek_.manKillGuid = ek_.manFearGuid = ek_.manSpiritGuid = 0;
            m->level = 63;
            for (Entity& e : pool_)
                if (e.used && e.summoned && e.alive() && (e.entry == NPC_OHGAN || e.entry == NPC_CHAINED_SPIRIT))
                    e.despawnMs = nowMs + 1;
            ek_.manOhganGuid = 0;
        }
        return;
    }
    if (!ek_.manAggro) {   // Aggro
        ek_.manAggro = true; ek_.manEnraged = ek_.manOhganDead = ek_.manKillSeen = false;
        aiSay(*m, 10446, -1, nullptr);
        ek_.manWatchAt = nowMs + 33000; ek_.manChargeAt = nowMs + 15000;
        ek_.manWwAt = nowMs + 20000; ek_.manMsAt = nowMs + 1000;
        ek_.manGcdUntil = 0; ek_.manWatchGuid = ek_.manKillGuid = ek_.manFearGuid = 0;
        static const float kSpirits[19][4] = {
            {-12150.9f, -1956.24f, 133.407f, 2.578f}, {-12157.1f, -1972.78f, 133.947f, 2.649f},
            {-12172.3f, -1982.63f, 134.061f, 1.487f}, {-12194.0f, -1979.54f, 132.194f, 1.459f},
            {-12211.3f, -1978.49f, 133.580f, 1.357f}, {-12228.4f, -1977.10f, 132.728f, 1.255f},
            {-12250.0f, -1964.78f, 135.066f, 0.929f}, {-12264.0f, -1953.08f, 134.072f, 0.627f},
            {-12289.0f, -1924.00f, 132.620f, 5.378f}, {-12267.3f, -1902.26f, 131.328f, 5.327f},
            {-12255.3f, -1893.53f, 134.026f, 5.064f}, {-12229.9f, -1891.39f, 134.704f, 4.400f},
            {-12215.9f, -1889.09f, 137.273f, 4.703f}, {-12200.5f, -1890.69f, 135.777f, 4.844f},
            {-12186.0f, -1890.12f, 134.261f, 4.365f}, {-12246.3f, -1890.09f, 135.475f, 4.734f},
            {-12170.7f, -1894.85f, 133.852f, 3.517f}, {-12279.0f, -1931.92f, 136.130f, 0.042f},
            {-12266.1f, -1940.72f, 132.606f, 0.709f}};
        for (const auto& sp : kSpirits)
            if (Entity* s = summonCreature(NPC_CHAINED_SPIRIT, sp[0], sp[1], sp[2], sp[3], 0, nowMs)) {
                s->faction = 35; s->victim = s->target = 0; s->keepFar = true;
            }
    }
    // Ohgan joins on the first combat tick and fights his own rotation
    Entity* ohg = ek_.manOhganGuid ? entity(ek_.manOhganGuid) : nullptr;
    if (!ohg && !ek_.manOhganDead) {
        ohg = summonCreature(NPC_OHGAN, m->x, m->y, m->z, m->o, 0, nowMs);
        if (ohg) {
            ek_.manOhganGuid = ohg->guid;
            ek_.ohgSunderAt = nowMs + 5000;
            ek_.ohgThrashAt = nowMs + 5000 + rng_.below(4001);
            ek_.ohgExecAt = nowMs + 1000;
            if (Entity* v = entity(m->victim)) ekHostileTo(*ohg, *v);
        }
    }
    if (ohg && ohg->alive() && ohg->victim) {
        for (uint32_t s : {24317u, 3391u, 7160u}) kdStripExtracted(*ohg, s, nowMs);
        Entity* v = entity(ohg->victim);
        if (v && v->alive()) {
            if (nowMs >= ek_.ohgSunderAt) { aiTryCast(*ohg, v, 24317, 0, 100, nowMs); ek_.ohgSunderAt = nowMs + 10000 + rng_.below(5000); }
            if (nowMs >= ek_.ohgThrashAt) { aiTryCast(*ohg, ohg, 3391, 0, 100, nowMs); ek_.ohgThrashAt = nowMs + 5000 + rng_.below(4001); }
            if (nowMs >= ek_.ohgExecAt && v->maxHp && (int64_t)v->hp * 5 <= (int64_t)v->maxHp) {
                aiTryCast(*ohg, v, 7160, 0, 100, nowMs);
                ek_.ohgExecAt = nowMs + 10000;
            }
        }
    }
    if (ek_.manOhganDead && !ek_.manEnraged) {   // CheckRaptor: the enrage, once
        if (aiTryCast(*m, m, 24318, 0x20u, 100, nowMs) == 0) { aiSay(*m, 10545, -1, nullptr); ek_.manEnraged = true; }
    }
    // a player death: Level Up, the ding, and a spirit walks to the corpse
    if (!player_->alive() && !ek_.manKillSeen) {
        ek_.manKillSeen = true;
        castSpell(*m, 24312, m->guid, nullptr, nowMs, true, 0);
        m->level += 1;
        aiSay(*m, 10505, -1, nullptr);
        if (!rng_.below(3)) aiSay(*m, 10601, -1, nullptr);   // Jin'do's congratulations (from him when he is up)
        Entity* best = nullptr; float bd = 1e9f;
        for (Entity& e : pool_)
            if (e.used && e.summoned && e.alive() && e.entry == NPC_CHAINED_SPIRIT) {
                const float d = std::hypot(e.x - player_->x, e.y - player_->y);
                if (d < bd) { bd = d; best = &e; }
            }
        if (best) {
            ek_.manSpiritGuid = best->guid;
            ek_.manSpiritAt = 0;
            best->homeX = player_->x; best->homeY = player_->y; best->homeZ = player_->z;
            moveEntity(*best, player_->x, player_->y, nowMs);
        }
    }
    if (player_->alive()) ek_.manKillSeen = false;
    if (ek_.manSpiritGuid) {
        Entity* s = entity(ek_.manSpiritGuid);
        if (!s || !s->alive() || player_->alive()) ek_.manSpiritGuid = 0;
        else if (std::hypot(s->x - player_->x, s->y - player_->y) < 5.0f) {
            if (!ek_.manSpiritAt) ek_.manSpiritAt = nowMs + 2500;
            else if (nowMs >= ek_.manSpiritAt) {
                castSpell(*s, 24341, player_->guid, nullptr, nowMs, true, 0);   // Revive
                playerResOffer = ResOffer{s->guid, 24341, 100, s->x, s->y, s->z};
                s->despawnMs = nowMs + 1;
                ek_.manSpiritGuid = 0;
            }
        }
    }
    // Watch tracking: moved over 2 yd or gained threat under the gaze
    if (ek_.manWatchGuid && nowMs >= ek_.manWatchCheckAt) {
        Entity* w = entity(ek_.manWatchGuid);
        if (!w || !w->alive()) ek_.manWatchGuid = 0;
        else if (hasAura(*w, 24314)) {
            if (hasAura(*w, 19134)) { ek_.manWatchX = w->x; ek_.manWatchY = w->y; }   // feared movement is forgiven
            else if (std::hypot(w->x - ek_.manWatchX, w->y - ek_.manWatchY) > 2.0f) ek_.manWatchMoved = true;
            for (int i = 0; i < m->threatCount; ++i)
                if (m->threat[i].who == w->guid && m->threat[i].value > ek_.manWatchThreat) ek_.manWatchActed = true;
        } else {
            if (ek_.manWatchMoved || ek_.manWatchActed) ek_.manKillGuid = w->guid;
            ek_.manWatchGuid = 0;
        }
    }
    if (ek_.manWwUntil && nowMs >= ek_.manWwUntil) {
        ek_.manWwUntil = 0;
        if (spellState(*m).channelSpell == 13736) cancelSpellCast(*m, 35, nowMs);
    }
    Entity* v = entity(m->victim);
    if (!v || !v->alive()) return;
    const bool watchBusy = ek_.manWatchGuid || ek_.manKillGuid;
    if (nowMs >= ek_.manGcdUntil && !ek_.manWatchGuid && nowMs >= ek_.manWatchAt) {   // Watch
        std::vector<Entity*> cand;
        for (int i = 0; i < m->threatCount; ++i)
            if (Entity* t = entity(m->threat[i].who); t && t->alive() && (t->self || t->bot) && t->guid != m->victim)
                cand.push_back(t);
        if (!cand.empty()) {
            Entity* t = cand[rng_.below((uint32_t)cand.size())];
            if (aiTryCast(*m, t, 24314, 0, 100, nowMs) == 0) {
                aiSay(*m, 10604, -1, t);
                aiSay(*m, 10628, -1, t);
                ek_.manWatchGuid = t->guid;
                ek_.manWatchX = t->x; ek_.manWatchY = t->y;
                ek_.manWatchMoved = ek_.manWatchActed = false;
                ek_.manWatchThreat = 0;
                for (int i = 0; i < m->threatCount; ++i)
                    if (m->threat[i].who == t->guid) ek_.manWatchThreat = m->threat[i].value;
                ek_.manWatchCheckAt = nowMs + 1000;
                ek_.manWatchAt = nowMs + 20000;
                if (ek_.manChargeAt < nowMs + 9000) ek_.manChargeAt = nowMs + 9000;
                return;
            }
        }
    }
    if (nowMs >= ek_.manGcdUntil && ek_.manKillGuid) {   // Decapitate: guaranteed
        Entity* t = entity(ek_.manKillGuid);
        ek_.manKillGuid = 0;
        if (t && t->alive()) {
            for (int i = 0; i < m->threatCount; ++i)
                if (m->threat[i].who == t->guid) m->threat[i].value = m->threat[i].temp = 0;
            ekHostileTo(*m, *t);
            castSpell(*m, 24315, t->guid, nullptr, nowMs, true, 0);
            if (t->alive()) applyDamage(*m, *t, t->hp + 100000, 24315, 0, nowMs);
            ek_.manGcdUntil = nowMs + 1000;
            return;
        }
    }
    if (nowMs >= ek_.manGcdUntil && !watchBusy && nowMs >= ek_.manChargeAt) {   // Charge the farthest 8-40 yd
        Entity* best = nullptr; float bd = 0;
        for (int i = 0; i < m->threatCount; ++i)
            if (Entity* t = entity(m->threat[i].who); t && t->alive()) {
                const float d = std::hypot(t->x - m->x, t->y - m->y);
                if (d > 8.0f && d < 40.0f && d > bd) { bd = d; best = t; }
            }
        if (!best) ek_.manChargeAt = nowMs + 5000 + rng_.below(5001);
        else if (aiTryCast(*m, best, 24408, 0, 100, nowMs) == 0) {
            ek_.manChargeAt = nowMs + 30000 + rng_.below(5001);
            ek_.manFearGuid = best->guid;   // Fear arms on arrival
            ek_.manGcdUntil = nowMs + 1000;
            return;
        }
    }
    if (ek_.manFearGuid) {   // Fear, no GCD check, once he reaches the charged player
        Entity* t = entity(ek_.manFearGuid);
        if (!t || !t->alive()) { ek_.manFearGuid = 0; ek_.manGcdUntil = nowMs + 500; }
        else if (std::hypot(t->x - m->x, t->y - m->y) < 4.0f) {
            aiTryCast(*m, t, 19134, 0, 100, nowMs);
            ek_.manFearGuid = 0;
            ek_.manGcdUntil = nowMs + 500;
            return;
        }
    }
    if (nowMs >= ek_.manGcdUntil && !watchBusy && nowMs >= ek_.manWwAt) {   // Whirlwind
        if (aiTryCast(*m, m, 13736, 0, 100, nowMs) == 0) {
            ek_.manWwAt = nowMs + 18000;
            ek_.manGcdUntil = nowMs + 3000;
            ek_.manWwUntil = nowMs + 3000;   // (the channel has no end in the pack's spell data)
            return;
        }
    }
    if (nowMs >= ek_.manGcdUntil && nowMs >= ek_.manMsAt && v->maxHp && (int64_t)v->hp * 2 < (int64_t)v->maxHp) {
        if (aiTryCast(*m, v, 16856, 0, 100, nowMs) == 0) {   // Mortal Strike
            ek_.manMsAt = nowMs + 15000;
            ek_.manGcdUntil = nowMs + 500;
        }
    }
}

// boss_renataki (remainders 35, Edge of Madness): none of his rotation was
// ported. Thousand Blades (always rearmed, landed or not), Gouge (only on a
// landed cast), an aggro shuffle that halves his victim's threat and turns
// to a random other attacker, Frenzy under 30 %, Thrash on a third of his
// swings, and every 30-42 s a 20 s vanish - threat wiped, unselectable -
// ending in an Ambush from behind a random attacker. The other timers freeze
// while he is vanished; the encounter is silent upstream, so no lines. The
// reset-while-invisible and SPAWNING-flag slips are not reproduced.
void World::tickRenataki(uint32_t nowMs) {
    Entity* r = nearestOfEntry(NPC_RENATAKI, player_->x, player_->y, 300.0f);
    if (!r || !r->alive()) return;   // (remainders 57: summoned by the mojo, his rotation still runs)
    for (uint32_t s : {3391u, 8269u, 24337u, 24649u, 24698u}) kdStripExtracted(*r, s, nowMs);
    if (!ek_.renLight) {   // Red Lightning, once, before the pull
        ek_.renLight = true;
        castSpell(*r, 24240, r->guid, nullptr, nowMs, true, 0);
    }
    if (ek_.renInvisible) {
        if (r->maxHp && (int64_t)r->hp * 10 < (int64_t)r->maxHp * 3)
            aiTryCast(*r, r, 8269, 0x20u, 100, nowMs);   // Frenzy, even vanished
        if (nowMs < ek_.renVisibleAt) return;
        // Ambush: behind a random attacker (the player, alone)
        std::vector<Entity*> cand;
        for (int i = 0; i < r->threatCount; ++i)
            if (Entity* t = entity(r->threat[i].who); t && t->alive()) cand.push_back(t);
        Entity* t = cand.empty() ? (player_->alive() ? player_ : nullptr)
                                 : cand[rng_.below((uint32_t)cand.size())];
        ek_.renInvisible = false;
        r->hidden = false;
        r->unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_SPAWNING);
        emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, (int32_t)r->unitFlags, 0, 0);
        emit(SimEvent::Appear, r->guid, 0, 0, 0);
        if (t) {
            const float bx = t->x - std::cos(t->o) * 4.0f, by = t->y - std::sin(t->o) * 4.0f;
            setPosition(*r, bx, by, t->z, std::atan2(t->y - by, t->x - bx));
            castSpell(*r, 24337, t->guid, nullptr, nowMs, true, 0);
            ekHostileTo(*r, *t);
        }
        return;
    }
    if (!r->victim) {   // Reset / evade
        ek_.renAggro = false;
        return;
    }
    if (!ek_.renAggro) {
        ek_.renAggro = true;
        ek_.renBladesAt = nowMs + 4000 + rng_.below(4001);
        ek_.renGougeAt = nowMs + 9000 + rng_.below(2001);
        ek_.renShuffleAt = nowMs + 15000 + rng_.below(10001);
        ek_.renVanishAt = nowMs + 28000 + rng_.below(4001);
        ek_.renThrashAt = nowMs;
    }
    Entity* v = entity(r->victim);
    if (!v || !v->alive()) return;
    if (r->maxHp && (int64_t)r->hp * 10 < (int64_t)r->maxHp * 3)
        aiTryCast(*r, r, 8269, 0x20u, 100, nowMs);   // Frenzy under 30 %
    if (nowMs >= ek_.renGougeAt) {   // Gouge, landed casts only
        if (aiTryCast(*r, r, 24698, 0, 100, nowMs) == 0) ek_.renGougeAt = nowMs + 9000 + rng_.below(2001);
    }
    if (nowMs >= ek_.renVanishAt) {   // Vanish for 20 s, threat wiped
        ek_.renVanishAt = nowMs + 30000 + rng_.below(12001);
        ek_.renVisibleAt = nowMs + 20000;
        ek_.renInvisible = true;
        for (int i = 0; i < r->threatCount; ++i) r->threat[i].value = r->threat[i].temp = 0;
        r->victim = r->target = 0;
        r->moving = false;
        r->hidden = true;
        r->unitFlags |= FLAG_NOT_SELECTABLE | FLAG_SPAWNING;
        emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, (int32_t)r->unitFlags, 0, 0);
        emit(SimEvent::Vanish, r->guid, 0, 0, 0);
        // the other timers freeze while he is gone
        const uint32_t freeze = 20000;
        ek_.renBladesAt += freeze; ek_.renGougeAt += freeze;
        ek_.renShuffleAt += freeze; ek_.renThrashAt += freeze;
        return;
    }
    if (nowMs >= ek_.renShuffleAt) {   // aggro shuffle
        ek_.renShuffleAt = nowMs + 7000 + rng_.below(13001);
        std::vector<Entity*> cand;
        for (int i = 0; i < r->threatCount; ++i)
            if (Entity* t = entity(r->threat[i].who); t && t->alive() && t->guid != r->victim) cand.push_back(t);
        for (int i = 0; i < r->threatCount; ++i)
            if (r->threat[i].who == v->guid) r->threat[i].value /= 2;
        if (!cand.empty()) ekHostileTo(*r, *cand[rng_.below((uint32_t)cand.size())]);
    }
    if (nowMs >= ek_.renBladesAt) {   // Thousand Blades, always rearmed
        ek_.renBladesAt = nowMs + 7000 + rng_.below(5001);
        aiTryCast(*r, v, 24649, 0, 100, nowMs);
    }
    if (nowMs >= ek_.renThrashAt) {   // Thrash on a third of his swings
        ek_.renThrashAt = nowMs + 2000;
        if (std::hypot(v->x - r->x, v->y - r->y) < 8.0f && !rng_.below(3))
            castSpell(*r, 3391, r->guid, nullptr, nowMs, true, 0);
    }
}

// Edge of Madness (remainders 57). Upstream cannot be ported 1:1: its
// SpawnRandomBoss is deactivated (an early return), GenerateRandomBoss picks
// by a two-week rotation whose modulo only ever reaches three of the four
// bosses, and SetData picks by game events 29-32 instead - three contradictory
// fragments, and no spawn rows for 15082-15085 (their templates and loot are
// in the shipped pack). Best-fit Vanilla behaviour, as directed: Gurubashi
// Mojo Madness (19931, its Extinguish spell 24264) used at the Brazier of
// Madness (180327) summons one of Gri'lek / Hazza'rah / Renataki /
// Wushoolay at random, at the deactivated script's own spawn point, with the
// green-ghost visual (25039, absent from the shipped pack, rides EK_SPELLS
// for the bundle rebuild). One boss per lockout: his death is
// TYPE_RANDOM_BOSS DONE. A wipe leaves him standing at the brazier to be
// re-pulled, so the mojo is not wasted. Renataki's rotation is boss_renataki
// (remainders 35); the other three have no upstream script, so theirs are
// approximated from the spell cluster the pack carries for them (Avatar /
// Entangling Roots 24646/24648, Chain Burn / Sleep / Summon Nightmare
// Illusions / Earth Shock 24684/24664/24681/24685, Chain Lightning / Forked
// Lightning / Lightning Cloud 24680/24682/24683) and the known Vanilla
// fight: Gri'lek grows and fixates, Hazza'rah burns mana, sleeps the raid
// and calls three illusions, Wushoolay throws lightning.
bool World::zgSummonMadness(uint32_t nowMs) {
    if (inst_.map != kMapZG || !player_ || !player_->alive()) return false;
    if (std::hypot(player_->x - kMadBrazierX, player_->y - kMadBrazierY) > 40.0f) return false;   // at the brazier
    if (instData(TYPE_RANDOM_BOSS) == DONE) return false;
    for (uint32_t entry : kMadBosses) {
        if (scriptedBossLocked(entry)) return false;   // beaten this lockout (also after re-entering)
        if (Entity* up = nearestOfEntry(entry, kMadBrazierX, kMadBrazierY, 300.0f); up && up->alive()) return false;
    }
    const uint32_t entry = kMadBosses[rng_.below(4)];
    Entity* b = summonCreature(entry, -11901.45f, -1906.337f, 65.37f, 0.7853982f, 0, nowMs);
    if (!b) return false;
    b->homeX = b->x; b->homeY = b->y; b->homeZ = b->z; b->homeO = b->o;
    b->keepFar = true;
    ek_.zgMadGuid = b->guid;
    ek_.zgMadAggro = false;
    ek_.renAggro = ek_.renInvisible = ek_.renLight = false;   // Renataki's rotation seeds fresh
    if (data_ && data_->spellInfo(25039)) castSpell(*b, 25039, b->guid, nullptr, nowMs, true, 0);
    return true;
}

void World::tickMadness(uint32_t nowMs) {
    Entity* b = ek_.zgMadGuid ? entity(ek_.zgMadGuid) : nullptr;
    if (!b || !b->alive() || b->entry == NPC_RENATAKI) {   // Renataki runs in tickRenataki
        b = nullptr;
        for (uint32_t entry : {NPC_GRILEK, NPC_HAZZARAH, NPC_WUSHOOLAY})
            if (Entity* e = nearestOfEntry(entry, player_->x, player_->y, 300.0f); e && e->alive()) { b = e; break; }
        if (!b) return;
        if (ek_.zgMadGuid != b->guid) { ek_.zgMadGuid = b->guid; ek_.zgMadAggro = false; }
    }
    if (!b->victim) { ek_.zgMadAggro = false; return; }   // Reset / evade: timers re-seed on the next pull
    Entity* v = entity(b->victim);
    if (!v || !v->alive()) return;
    auto randomFoe = [&]() -> Entity* {
        std::vector<Entity*> cand;
        for (int i = 0; i < b->threatCount; ++i)
            if (Entity* t = entity(b->threat[i].who); t && t->alive()) cand.push_back(t);
        return cand.empty() ? v : cand[rng_.below((uint32_t)cand.size())];
    };
    if (!ek_.zgMadAggro) {
        ek_.zgMadAggro = true;
        if (b->entry == NPC_GRILEK) ek_.zgMadAt[0] = nowMs + 10000;                    // Avatar
        else if (b->entry == NPC_HAZZARAH) {
            ek_.zgMadAt[0] = nowMs + 8000;    // Chain Burn
            ek_.zgMadAt[1] = nowMs + 20000;   // Sleep
            ek_.zgMadAt[2] = nowMs + 15000;   // Nightmare Illusions
            ek_.zgMadAt[3] = nowMs + 6000;    // Earth Shock
        } else {
            ek_.zgMadAt[0] = nowMs + 8000;    // Chain Lightning
            ek_.zgMadAt[1] = nowMs + 12000;   // Forked Lightning
            ek_.zgMadAt[2] = nowMs + 18000;   // Lightning Cloud
        }
    }
    if (b->entry == NPC_GRILEK) {
        if (nowMs >= ek_.zgMadAt[0]) {   // Avatar: he grows, roots and fixates a random attacker
            ek_.zgMadAt[0] = nowMs + 25000 + rng_.below(10001);
            castSpell(*b, 24646, b->guid, nullptr, nowMs, true, 0);
            if (Entity* t = randomFoe()) {
                aiTryCast(*b, t, 24648, 0, 100, nowMs);   // Entangling Roots on his prey
                for (int i = 0; i < b->threatCount; ++i) b->threat[i].value = b->threat[i].temp = 0;
                ekHostileTo(*b, *t);
            }
        }
    } else if (b->entry == NPC_HAZZARAH) {
        if (nowMs >= ek_.zgMadAt[0]) {   // Chain Burn: only while he has mana to burn with
            ek_.zgMadAt[0] = nowMs + 8000 + rng_.below(4001);
            if (b->power > 0) aiTryCast(*b, randomFoe(), 24684, 0, 100, nowMs);
        }
        if (nowMs >= ek_.zgMadAt[1]) {   // Sleep: the whole raid
            ek_.zgMadAt[1] = nowMs + 20000 + rng_.below(10001);
            aiTryCast(*b, b, 24664, 0, 100, nowMs);
        }
        if (nowMs >= ek_.zgMadAt[2]) {   // three Nightmare Illusions, one onto a random attacker each
            ek_.zgMadAt[2] = nowMs + 25000 + rng_.below(10001);
            for (int i = 0; i < 3; ++i)
                if (Entity* ill = summonCreature(NPC_NIGHTMARE_ILLUSION, b->x + 3.0f * (float)(i - 1), b->y + 3.0f, b->z, b->o, 60000, nowMs))
                    sendAt(*ill, *randomFoe());
        }
        if (nowMs >= ek_.zgMadAt[3]) {   // Earth Shock on his victim
            ek_.zgMadAt[3] = nowMs + 10000 + rng_.below(5001);
            aiTryCast(*b, v, 24685, 0, 100, nowMs);
        }
    } else {   // Wushoolay
        if (nowMs >= ek_.zgMadAt[0]) {
            ek_.zgMadAt[0] = nowMs + 8000 + rng_.below(4001);
            aiTryCast(*b, randomFoe(), 24680, 0, 100, nowMs);   // Chain Lightning
        }
        if (nowMs >= ek_.zgMadAt[1]) {
            ek_.zgMadAt[1] = nowMs + 12000 + rng_.below(6001);
            aiTryCast(*b, v, 24682, 0, 100, nowMs);   // Forked Lightning
        }
        if (nowMs >= ek_.zgMadAt[2]) {
            ek_.zgMadAt[2] = nowMs + 20000 + rng_.below(10001);
            aiTryCast(*b, randomFoe(), 24683, 0, 100, nowMs);   // Lightning Cloud
        }
    }
}

// zulgurub_trash (remainders 51 D1): the scripted trash was only partly
// extracted - the witch doctor's two casts aimed at his victim and he never
// called his frogs or left a voodoo spirit, the berserker's knockback/fear
// kept his threat, and the Son of Hakkar had no rotation at all. The axe
// thrower's script is commented out upstream, so his extraction stands.
// Timers seed on the pull (upstream seeds in Reset and only ticks them in
// combat) and rearm as upstream: the doctor's casts and the Son's rearm
// whether they land or not, the berserker's only on a landed cast. The
// doctor's farthest-target casts hold (timer stays due) with nobody
// 10-20 yd away; frog liberation (24065) is absent from the shipped pack,
// so that cast is inert until the bundle rebuild while the toad still goes.
void World::tickZgTrash(uint32_t nowMs) {
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive()) continue;
        if (e.entry == NPC_VOODOO_SPIRIT) {   // npc_esprit_vaudou: untouchable, bursts on contact
            if (!(e.unitFlags & FLAG_NOT_SELECTABLE)) {
                e.unitFlags |= FLAG_NOT_SELECTABLE | FLAG_SPAWNING;
                emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, (int32_t)e.unitFlags, 0, 0);
            }
            if (Entity* v = entity(e.victim); v && v->alive() && std::hypot(v->x - e.x, v->y - e.y) < 5.0f) {
                castSpell(*v, 24050, v->guid, nullptr, nowMs, true, 0);   // Spirit Burst, cast by the victim
                e.despawnMs = nowMs + 1;
            }
            continue;
        }
        if (e.entry != NPC_WITCH_DOCTOR && e.entry != NPC_GURUBASHI_BERSERKER && e.entry != NPC_SON_OF_HAKKAR) continue;
        if (e.entry == NPC_WITCH_DOCTOR) for (uint32_t s : {24053u, 17289u}) kdStripExtracted(e, s, nowMs);
        if (e.entry == NPC_GURUBASHI_BERSERKER) for (uint32_t s : {11130u, 15588u, 16508u, 8269u}) kdStripExtracted(e, s, nowMs);
        if (e.entry == NPC_SON_OF_HAKKAR) for (uint32_t s : {3391u, 16790u}) kdStripExtracted(e, s, nowMs);
        auto& st = ek_.zgTrash[e.guid];
        if (!e.victim) { st.on = false; st.enraged = false; continue; }   // Reset
        Entity* v = entity(e.victim);
        if (!v || !v->alive()) continue;
        if (!st.on) {
            st.on = true; st.enraged = false;
            if (e.entry == NPC_WITCH_DOCTOR) { st.t[0] = nowMs + 5000; st.t[1] = nowMs + 15000; st.t[2] = nowMs + 15000; st.t[3] = nowMs + 4000; }
            else if (e.entry == NPC_GURUBASHI_BERSERKER) { st.t[0] = nowMs + 10000; st.t[1] = nowMs + 5000; st.t[2] = nowMs + 15000; }
            else { st.t[0] = nowMs + 10000; st.t[1] = nowMs + 5000; }
        }
        if (e.entry == NPC_WITCH_DOCTOR) {
            auto farthest = [&]() -> Entity* {   // GetFarthestVictimInRange(10, 20)
                Entity* best = nullptr; float bd = 0;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive()) {
                        const float d = std::hypot(t->x - e.x, t->y - e.y);
                        if (d >= 10.0f && d <= 20.0f && d > bd) { bd = d; best = t; }
                    }
                return best;
            };
            if (nowMs >= st.t[0]) if (Entity* t = farthest()) {   // Hex
                aiTryCast(e, t, 24053, 0, 100, nowMs);
                st.t[0] = nowMs + 20000 + rng_.below(20001);
            }
            if (nowMs >= st.t[1]) if (Entity* t = farthest()) {   // four Jungle Toads onto him
                for (int i = 0; i < 4; ++i)
                    if (Entity* f = summonCreature(NPC_JUNGLE_TOAD, e.x, e.y, e.z, e.o, 25000, nowMs)) sendAt(*f, *t);
                st.t[1] = nowMs + (10 + rng_.below(31)) * 1000;
            }
            if (nowMs >= st.t[2]) {   // frog liberation: the nearest toad bursts and goes
                Entity* frog = nullptr; float bd = 40.0f;
                for (Entity& f : pool_)
                    if (f.used && f.objType == 3 && f.alive() && f.entry == NPC_JUNGLE_TOAD) {
                        const float d = std::hypot(f.x - e.x, f.y - e.y);
                        if (d < bd) { bd = d; frog = &f; }
                    }
                if (frog) {
                    if (data_ && data_->spellInfo(24065)) castSpell(*frog, 24065, frog->guid, nullptr, nowMs, true, 0);
                    frog->despawnMs = nowMs + 1;
                }
                st.t[2] = nowMs + 1000;
            }
            if (nowMs >= st.t[3]) if (Entity* t = farthest()) {   // Shadow Shock
                castSpell(e, 17289, t->guid, nullptr, nowMs, true, 0);
                st.t[3] = nowMs + 5000 + rng_.below(15001);
            }
        } else if (e.entry == NPC_GURUBASHI_BERSERKER) {
            if (nowMs >= st.t[0] && aiTryCast(e, v, 11130, 0, 100, nowMs) == 0) {   // Knock Away
                e.threatCount = 0;   // DoResetThreat
                st.t[0] = nowMs + 10000;
            }
            if (nowMs >= st.t[1] && aiTryCast(e, v, 15588, 0, 100, nowMs) == 0)   // Thunderclap
                st.t[1] = nowMs + 14000 + rng_.below(2001);
            if (nowMs >= st.t[2] && aiTryCast(e, v, 16508, 0, 100, nowMs) == 0) {   // Intimidating Roar
                st.t[2] = nowMs + 25000 + rng_.below(5001);
                e.threatCount = 0;   // DoResetThreat
            }
            if (!st.enraged && e.maxHp && (int64_t)e.hp * 2 < (int64_t)e.maxHp) {
                castSpell(e, 8269, e.guid, nullptr, nowMs, true, 0);   // Enrage under 50 %
                st.enraged = true;
            }
        } else {   // Son of Hakkar
            if (nowMs >= st.t[1]) {   // Thrash
                castSpell(e, 3391, e.guid, nullptr, nowMs, true, 0);
                st.t[1] = nowMs + 20000 + rng_.below(20001);
            }
            if (nowMs >= st.t[0]) {   // Knockdown
                castSpell(e, 16790, v->guid, nullptr, nowMs, true, 0);
                st.t[0] = nowMs + 5000 + rng_.below(5001);
            }
        }
    }
}

// boss_arlokk + mob_prowler (remainders 36 D3): she had no spawn and no spell
// list in the shipped pack and the gong did nothing, so the in-house rotation
// in offline_inhouse_bosses.cpp could never run; its rhythm was also invented
// (panther at 30 s for 120 s, prowlers by spell). The script: troll casts
// (Shadow Word: Pain, Backstab, Mark of Arlokk on a random player - the
// prowlers hunt the marked one), vanish at 35 s for 35-50 s, then the panther
// (Thrash, Ravage, Gouge wiping 80 % of the victim's threat, Whirlwind) for
// 45 s, back to troll, vanish again 30 s later. Two prowlers every 5 s from
// the sides of the room, at most 30 alive. Timers rearm only on a landed cast
// and only tick in their own phase. The panther's +35 % damage is the default
// range + 35 % each time (not compounding), and (as upstream) it and her 1.7
// scale stay when she turns back to the troll, until Reset.
void World::tickArlokk(uint32_t nowMs) {
    Entity* a = ek_.arlGuid ? entity(ek_.arlGuid) : nullptr;
    if (!a || !a->alive()) {
        for (Entity& e : pool_) if (e.used && e.entry == NPC_ARLOKK && e.alive()) { a = &e; break; }
        if (!a) return;
        ek_.arlGuid = a->guid;
    }
    {   // prowlers despawn 15 s after they leave combat: push the deadline out by each tick spent fighting
        const uint32_t delta = ek_.arlOocLast && nowMs > ek_.arlOocLast && nowMs - ek_.arlOocLast <= 5000 ? nowMs - ek_.arlOocLast : 0;
        ek_.arlOocLast = nowMs;
        if (delta) for (auto& [g, at] : ek_.arlProwlers)
            if (Entity* e = entity(g); e && e->alive() && e->despawnMs && (e->victim || e->threatCount || brain(*e, nowMs).inCombat))
                e->despawnMs += delta;
    }
    // mob_prowler: retarget the marked player every 2 s; gone with Arlokk
    for (size_t i = 0; i < ek_.arlProwlers.size();) {
        Entity* pr = entity(ek_.arlProwlers[i].first);
        if (!pr || !pr->alive()) { ek_.arlProwlers.erase(ek_.arlProwlers.begin() + (long)i); continue; }
        if (nowMs >= ek_.arlProwlers[i].second) {
            ek_.arlProwlers[i].second = nowMs + 2000;
            // (DoModifyThreatPercent(victim, -100) runs whether or not someone is marked)
            if (pr->victim) for (int k = 0; k < pr->threatCount; ++k)
                if (pr->threat[k].who == pr->victim) pr->threat[k].value = pr->threat[k].temp = 0;
            if (Entity* marked = entity(ek_.arlMarked); marked && marked->alive()) {
                ekHostileTo(*pr, *marked);
                castSpell(*pr, 22766, pr->guid, nullptr, nowMs, true, 0);   // Sneak
            }
        }
        ++i;
    }
    if (!a->victim && !ek_.arlVanished) {
        if (ek_.arlAggro && !a->threatCount) {   // JustReachedHome: she despawns, the gong resets
            if (instData(1) != DONE) instData_[kMapZG][1] = 0;
            ekObjectState(GO_ARLOKK_FORCE_FIELD, 0);
            ekObjectState(GO_GONG_OF_BETHEKK, 1);
            for (auto& [g, at] : ek_.arlProwlers) if (Entity* pr = entity(g); pr && pr->alive()) pr->despawnMs = nowMs + 1;
            ek_.arlProwlers.clear();
            removeAurasOf(*a, 24190, nowMs);
            a->scale = 1.0f;
            if (ek_.arlDmgMax > 0) { a->dmgMin = ek_.arlDmgMin; a->dmgMax = ek_.arlDmgMax; }
            a->despawnMs = nowMs + 1;
            ek_.arlAggro = ek_.arlPhase2 = ek_.arlVanished = ek_.arlPanthered = false;
            ek_.arlGuid = 0; ek_.arlMarked = 0;
        }
        return;
    }
    Entity* v = entity(a->victim);
    auto randomAttacker = [&]() -> Entity* {
        std::vector<Entity*> cand;
        for (int i = 0; i < a->threatCount; ++i)
            if (Entity* t = entity(a->threat[i].who); t && t->alive()) cand.push_back(t);
        return cand.empty() ? nullptr : cand[rng_.below((uint32_t)cand.size())];
    };
    if (!ek_.arlAggro) {   // Aggro + Reset timers
        ek_.arlAggro = true; ek_.arlPhase2 = false; ek_.arlVanished = false; ek_.arlMarked = 0;
        aiSay(*a, 10461, -1, nullptr);   // SAY_AGGRO
        naxxZone(*a);                    // SetInCombatWithZone
        ekObjectState(GO_ARLOKK_FORCE_FIELD, 1);
        ek_.arlPainAt = nowMs + 8000; ek_.arlBackAt = nowMs + 6000; ek_.arlMarkAt = nowMs + 35000;
        ek_.arlThrashAt = 5000 + rng_.below(4001); ek_.arlRavageAt = 15000;   // (panther timers: remaining, tick in phase)
        ek_.arlGougeAt = 14000; ek_.arlWwAt = 4000;
        ek_.arlVanishAt = nowMs + 35000; ek_.arlSummonAt = nowMs + 5000;
        ek_.arlDmgMin = a->dmgMin; ek_.arlDmgMax = a->dmgMax;
    }
    if (!ek_.arlPhase2 && !ek_.arlVanished) {   // troll
        if (nowMs >= ek_.arlPainAt && aiTryCast(*a, v, 24212, 0, 100, nowMs) == 0) ek_.arlPainAt = nowMs + 15000;
        if (nowMs >= ek_.arlBackAt && aiTryCast(*a, v, 15582, 0, 100, nowMs) == 0) ek_.arlBackAt = nowMs + 6000 + rng_.below(6001);
        if (nowMs >= ek_.arlMarkAt) {
            if (Entity* t = randomAttacker()) {
                Entity* marked = (t->self || t->bot) ? t : entity(t->petOwner);
                if (marked && (marked->self || marked->bot)) {
                    if (Entity* old = entity(ek_.arlMarked)) removeAurasOf(*old, 24210, nowMs);
                    if (aiTryCast(*a, marked, 24210, 0, 100, nowMs) == 0) {
                        ek_.arlMarked = marked->guid;
                        aiSay(*a, 10472, -1, marked);   // SAY_FEAST_PANTHER
                        ek_.arlMarkAt = nowMs + 15000;
                    }
                }
            }
        }
    } else if (!ek_.arlVanished) {   // panther
        if (nowMs >= ek_.arlThrashAt && aiTryCast(*a, a, 3391, 0, 100, nowMs) == 0) ek_.arlThrashAt = nowMs + 5000 + rng_.below(4001);
        if (nowMs >= ek_.arlRavageAt && aiTryCast(*a, v, 24213, 0, 100, nowMs) == 0) ek_.arlRavageAt = nowMs + 16000;
        if (nowMs >= ek_.arlGougeAt && aiTryCast(*a, v, 12540, 0, 100, nowMs) == 0) {
            for (int i = 0; i < a->threatCount; ++i)
                if (a->threat[i].who == a->victim) a->threat[i].value = a->threat[i].value / 5;   // modifyThreatPercent(-80)
            ek_.arlGougeAt = nowMs + 17000 + rng_.below(10001);
        }
        if (nowMs >= ek_.arlWwAt && aiTryCast(*a, v, 15589, 0, 100, nowMs) == 0) ek_.arlWwAt = nowMs + 16000;
    }
    if (ek_.arlProwlers.size() < 30 && nowMs >= ek_.arlSummonAt) {   // two prowlers, on the marked player
        ek_.arlSummonAt = nowMs + 5000;
        Entity* marked = entity(ek_.arlMarked);
        Entity* target = (marked && marked->alive()) ? marked : randomAttacker();
        const float spots[2][3] = {{-11532.7998f, -1649.6734f, 41.48f}, {-11532.9970f, -1606.4840f, 41.2979f}};
        for (const auto& s : spots)
            // TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 15000: the clock only runs while the prowler is not fighting
            if (Entity* pr = summonCreature(NPC_PROWLER, s[0], s[1], s[2], 0, 15000, nowMs)) {
                ek_.arlProwlers.push_back({pr->guid, nowMs + 2000});
                castSpell(*pr, 22766, pr->guid, nullptr, nowMs, true, 0);   // Reset: Sneak
                if (target) ekHostileTo(*pr, *target);
            }
    }
    if (nowMs >= ek_.arlVanishAt && !ek_.arlVanished) {   // EnterVanish: threat wiped, gone 35-50 s
        removeAurasOf(*a, 24190, nowMs);
        if (ek_.arlPhase2) {   // freeze the panther timers
            ek_.arlThrashAt -= nowMs; ek_.arlRavageAt -= nowMs; ek_.arlGougeAt -= nowMs; ek_.arlWwAt -= nowMs;
        } else {               // freeze the troll timers
            ek_.arlPainAt -= nowMs; ek_.arlBackAt -= nowMs; ek_.arlMarkAt -= nowMs;
        }
        ek_.arlVanished = true;
        ek_.arlVisibleAt = nowMs + 35000 + rng_.below(15001);
        ek_.arlVanishAt = nowMs + 1000000000u;   // DISABLE_TIMER
        for (int i = 0; i < a->threatCount; ++i) a->threat[i].value = a->threat[i].temp = 0;
        a->victim = a->target = 0;
        a->moving = false;
        a->hidden = true;
        a->unitFlags |= FLAG_NOT_SELECTABLE | FLAG_SPAWNING;
        emit(SimEvent::UnitField, a->guid, 0, UF_FLAGS, (int32_t)a->unitFlags, 0, 0);
        emit(SimEvent::Vanish, a->guid, 0, 0, 0);
        return;
    }
    if (ek_.arlVanished) {
        if (nowMs < ek_.arlVisibleAt) return;
        // the panther: transform, scale, +35 % damage, Ambush a random attacker
        castSpell(*a, 24190, a->guid, nullptr, nowMs, false, 0);
        a->scale = 1.7f; ek_.arlPanthered = true;
        emit(SimEvent::UnitField, a->guid, 0, 4, (int32_t)std::bit_cast<uint32_t>(a->scale), 0, 0);
        a->dmgMin = ek_.arlDmgMin * 1.35f; a->dmgMax = ek_.arlDmgMax * 1.35f;
        ek_.arlThrashAt += nowMs; ek_.arlRavageAt += nowMs; ek_.arlGougeAt += nowMs; ek_.arlWwAt += nowMs;
        ek_.arlPhase2 = true;
        ek_.arlVanished = false;
        ek_.arlTrollAt = nowMs + 45000;
        ek_.arlVanishAt = ek_.arlTrollAt + 30000;
        a->hidden = false;
        a->unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_SPAWNING);
        emit(SimEvent::UnitField, a->guid, 0, UF_FLAGS, (int32_t)a->unitFlags, 0, 0);
        emit(SimEvent::Appear, a->guid, 0, 0, 0);
        Entity* t = randomAttacker();
        if (!t && player_->alive()) t = player_;
        if (t) {
            const float bx = t->x - std::cos(t->o) * 4.0f, by = t->y - std::sin(t->o) * 4.0f;
            setPosition(*a, bx, by, t->z, std::atan2(t->y - by, t->x - bx));
            castSpell(*a, 15582, t->guid, nullptr, nowMs, true, 0);   // Ambush (Backstab)
            ekHostileTo(*a, *t);
        }
        return;
    }
    if (ek_.arlPanthered && !ek_.arlPhase2 && !ek_.arlVanished && (a->scale < 1.69f || a->dmgMax < ek_.arlDmgMax * 1.34f)) {
        // (the aura's removal recalculates her stats: put the panther's back)
        a->scale = 1.7f; a->dmgMin = ek_.arlDmgMin * 1.35f; a->dmgMax = ek_.arlDmgMax * 1.35f;
        emit(SimEvent::UnitField, a->guid, 0, 4, (int32_t)std::bit_cast<uint32_t>(a->scale), 0, 0);
    }
    if (ek_.arlPhase2 && nowMs >= ek_.arlTrollAt) {   // back to the troll
        // the switch to troll only removes the transform: her scale (1.7) and the panther's +35 % damage stay until Reset
        // (boss_arlokk never restores them in UpdateAI; the panther damage is the default range + 35 %, not compounding)
        removeAurasOf(*a, 24190, nowMs);
        ek_.arlThrashAt -= nowMs; ek_.arlRavageAt -= nowMs; ek_.arlGougeAt -= nowMs; ek_.arlWwAt -= nowMs;
        ek_.arlPainAt += nowMs; ek_.arlBackAt += nowMs; ek_.arlMarkAt += nowMs;
        ek_.arlPhase2 = false;
    }
}

// boss_hakkar (remainders 36 D3): the extracted list carried his timers but
// cast every Aspect whether its priest lived or not, Aspect of Arlokk was
// missing from it, Cause Insanity never held and handed back the victim's
// threat, and the z-band anti-exploit evade was not ported. Hand-run the
// rotation; timers rearm only on a landed cast, and freeze while he casts.
void World::tickHakkar(uint32_t nowMs) {
    Entity* h = nearestOfEntry(NPC_HAKKAR, player_->x, player_->y, 600.0f);
    if (!h || !h->alive() || h->summoned) return;
    static const uint32_t kHakSpells[9] = {24324, 24328, 24327, 27680, 24687, 24688, 24686, 24689, 24690};
    for (uint32_t s : kHakSpells) kdStripExtracted(*h, s, nowMs);
    if (!h->victim) {
        if (ek_.hakAggro && !h->threatCount) {   // Reset
            ek_.hakAggro = false;
            ek_.hakInsaneGuid = 0;
            if (instData(9) != DONE) instData_[kMapZG][9] = 0;
        }
        return;
    }
    if (h->z > 57.28f || h->z < 45.8f) {   // anti-exploit evade
        aiEnterEvade(*h, brain(*h, nowMs), nowMs);
        return;
    }
    Entity* v = entity(h->victim);
    auto randomAttacker = [&]() -> Entity* {
        std::vector<Entity*> cand;
        for (int i = 0; i < h->threatCount; ++i)
            if (Entity* t = entity(h->threat[i].who); t && t->alive()) cand.push_back(t);
        return cand.empty() ? nullptr : cand[rng_.below((uint32_t)cand.size())];
    };
    if (!ek_.hakAggro) {   // Aggro + Reset timers
        ek_.hakAggro = true;
        instData_[kMapZG][9] = 1;   // TYPE_HAKKAR IN_PROGRESS
        aiSay(*h, 10447, -1, nullptr);   // SAY_AGGRO
        ek_.hakSiphonAt = nowMs + 90000; ek_.hakCorruptAt = nowMs + 15000;
        ek_.hakInsaneAt = nowMs + 17000; ek_.hakBerserkAt = nowMs + 600000;
        ek_.hakAspectAt[0] = nowMs + 4000; ek_.hakAspectAt[1] = nowMs + 7000;
        ek_.hakAspectAt[2] = nowMs + 12000; ek_.hakAspectAt[3] = nowMs + 8000;
        ek_.hakAspectAt[4] = nowMs + 18000;
        ek_.hakInsaneGuid = 0;
    }
    if (ek_.hakInsaneGuid && nowMs >= ek_.hakInsaneCheckAt) {   // the insanity threat hand-back
        Entity* t = entity(ek_.hakInsaneGuid);
        if (!t || !hasAura(*t, 24327)) {
            if (t && t->alive()) {
                for (int i = 0; i < h->threatCount; ++i)
                    if (h->threat[i].who == t->guid) h->threat[i].value = h->threat[i].temp = 0;
                addThreat(*h, t->guid, ek_.hakInsaneThreat);
            }
            ek_.hakInsaneGuid = 0;
        }
    }
    const UnitSpellState* ss = spellStateIf(*h);
    if (ss && (ss->castSpell || ss->channelSpell)) return;   // IsNonMeleeSpellCasted
    if (nowMs >= ek_.hakSiphonAt && aiTryCast(*h, h, 24324, 0, 100, nowMs) == 0) ek_.hakSiphonAt = nowMs + 90000;
    if (nowMs >= ek_.hakCorruptAt)
        if (Entity* t = randomAttacker(); t && aiTryCast(*h, t, 24328, 0, 100, nowMs) == 0)
            ek_.hakCorruptAt = nowMs + 14000 + rng_.below(2001);
    if (nowMs >= ek_.hakInsaneAt && v) {
        ek_.hakInsaneGuid = v->guid;
        ek_.hakInsaneThreat = threatOf(*h, v->guid);
        if (aiTryCast(*h, v, 24327, 0, 100, nowMs) == 0) {
            ek_.hakInsaneCheckAt = nowMs + 4000;
            ek_.hakInsaneAt = nowMs + 20000 + rng_.below(5001);
        } else ek_.hakInsaneGuid = 0;
    }
    if (nowMs >= ek_.hakBerserkAt && aiTryCast(*h, h, 27680, 0x20u, 100, nowMs) == 0) ek_.hakBerserkAt = nowMs + 2000;
    // Aspects, only while their priest lives (types: Jeklik 2, Venoxis 3, Mar'li 4, Thekal 6, Arlokk 1)
    struct Aspect { int i; uint32_t spell, type, lo, hi; bool self; };
    for (const Aspect& asp : {Aspect{0, 24687, 2, 10000, 14000, false}, Aspect{1, 24688, 3, 8000, 8000, false},
                              Aspect{2, 24686, 4, 10000, 10000, false}, Aspect{3, 24689, 6, 15000, 15000, true},
                              Aspect{4, 24690, 1, 10000, 15000, false}}) {
        if (instData(asp.type) == DONE || nowMs < ek_.hakAspectAt[asp.i]) continue;
        if (aiTryCast(*h, asp.self ? h : v, asp.spell, 0, 100, nowMs) == 0)
            ek_.hakAspectAt[asp.i] = nowMs + asp.lo + rng_.below(asp.hi - asp.lo + 1);
    }
}

// boss_jindo + mob_shade_of_jindo + mob_brain_wash (remainders 36 D3): he had
// no extracted spell list, and the in-house rotation's casts (Brain Wash
// Totem, Healing Ward, Delusions, Shade, Banish) are all absent from the
// shipped pack, so none of them ever happened - only Hex landed, on invented
// timers, without the threat hold. Hand-run the script timers; the summons
// and the banish are placed directly (their spells and the Brain Wash Totem
// template ride the exporter wanted sets for the converter-bundle rebuild),
// and the delusion target is tracked here so the Shades can be hurt by the
// right player until the aura itself lands with the bundle.
void World::tickJindo(uint32_t nowMs) {
    // mob_shade_of_jindo, hand-run (it ran from the extracted spell list, whose casting-delay
    // gate, target pick and retry-on-failure are not the script's): Reset seeds Shadow Shock
    // (24458) at 1 s and the invisible aura (24307); UpdateAI then casts it at the Shade's own
    // victim and rearms 2 s whether the cast landed or not (DoCastSpellIfCan's result is
    // ignored), the timer holding while it has no victim, and a hexed victim's threat is wiped
    // every tick. Melee stays with the generic AI, as upstream's DoMeleeAttackIfReady.
    for (Entity& s : pool_) {
        if (!s.used || s.objType != 3 || s.entry != NPC_SHADE_OF_JINDO || !s.alive()) continue;
        kdStripExtracted(s, 24458, nowMs);
        MobAux& a = mobs_[s.guid];
        if (a.stage == 0) {   // Reset
            a.stage = 1;
            a.t = nowMs + 1000;
            a.t2 = nowMs;
            if (!hasAura(s, 24307)) castSpell(s, 24307, s.guid, nullptr, nowMs, true, 0);
            continue;
        }
        const uint32_t dt = nowMs >= a.t2 ? nowMs - a.t2 : 0;
        a.t2 = nowMs;
        if (!s.victim) { a.t += dt; continue; }   // no victim: UpdateAI returns, the timer holds
        Entity* sv = entity(s.victim);
        if (!sv || !sv->alive()) { a.t += dt; continue; }
        if (hasAura(*sv, 17172))   // the hexed victim's threat, wiped
            for (int i = 0; i < s.threatCount; ++i)
                if (s.threat[i].who == sv->guid) s.threat[i].value = s.threat[i].temp = 0;
        if (nowMs >= a.t) {
            aiTryCast(s, sv, 24458, 0, 100, nowMs);
            a.t = nowMs + 2000;   // rearmed on the attempt, landed or not
        }
    }
    Entity* j = nearestOfEntry(NPC_JINDO, player_->x, player_->y, 600.0f);
    if (!j || !j->alive() || j->summoned) return;
    auto despawnSummons = [&]() {
        for (uint64_t g : ek_.jinSummons) if (Entity* s = entity(g); s && s->alive()) s->despawnMs = nowMs + 1;
        ek_.jinSummons.clear();
    };
    if (!j->victim) {
        if (ek_.jinAggro && !j->threatCount) {   // Reset
            despawnSummons();
            ek_.jinAggro = false;
            ek_.jinHexGuid = ek_.jinDelusionGuid = ek_.jinWashedGuid = 0;
            if (instData(11) != DONE) instData_[kMapZG][11] = 0;
        }
        return;
    }
    Entity* v = entity(j->victim);
    auto attackers = [&](bool playersOnly) {
        std::vector<Entity*> cand;
        for (int i = 0; i < j->threatCount; ++i)
            if (Entity* t = entity(j->threat[i].who); t && t->alive() && (!playersOnly || t->self || t->bot)) cand.push_back(t);
        return cand;
    };
    auto holdThreat = [&](Entity& t, int32_t& held) {
        held = threatOf(*j, t.guid);
        for (int i = 0; i < j->threatCount; ++i)
            if (j->threat[i].who == t.guid) j->threat[i].value = j->threat[i].temp = 0;
    };
    auto restoreThreat = [&](uint64_t guid, int32_t held) {
        if (Entity* t = entity(guid); t && t->alive()) {
            for (int i = 0; i < j->threatCount; ++i)
                if (j->threat[i].who == guid) j->threat[i].value = j->threat[i].temp = 0;
            addThreat(*j, guid, held);
        }
    };
    if (!ek_.jinAggro) {   // Aggro + Reset timers
        ek_.jinAggro = true;
        instData_[kMapZG][11] = 1;   // TYPE_JINDO IN_PROGRESS
        aiSay(*j, 10449, -1, nullptr);   // SAY_AGGRO
        ek_.jinBrainAt = nowMs + (10 + rng_.below(11)) * 1000;
        ek_.jinWardAt = nowMs + (20 + rng_.below(11)) * 1000;
        ek_.jinHexAt = nowMs + (20 + rng_.below(31)) * 1000;
        ek_.jinDelusionAt = nowMs + (3 + rng_.below(4)) * 1000;
        ek_.jinShadeAt = nowMs + (6 + rng_.below(3)) * 1000;
        ek_.jinBanishAt = nowMs + (15 + rng_.below(16)) * 1000;
        ek_.jinHexGuid = ek_.jinDelusionGuid = ek_.jinWashedGuid = 0;
    }
    // the hexed / brain-washed player's threat comes back when the aura ends
    if (ek_.jinHexGuid) {
        Entity* t = entity(ek_.jinHexGuid);
        if (!t || !hasAura(*t, 17172)) { restoreThreat(ek_.jinHexGuid, ek_.jinHexThreat); ek_.jinHexGuid = 0; }
    }
    if (ek_.jinWashedGuid && nowMs >= ek_.jinWashCheckAt) {
        ek_.jinWashCheckAt = nowMs + 1000;
        Entity* t = entity(ek_.jinWashedGuid);
        if (!t || !t->alive() || !hasAura(*t, 24261)) {
            if (t && t->alive()) restoreThreat(ek_.jinWashedGuid, ek_.jinWashedThreat);
            ek_.jinWashedGuid = 0;
        }
    }
    // Brain Wash Totem: mind-controls a random attacker (needs two on the list)
    Entity* totem = nullptr;
    for (uint64_t g : ek_.jinSummons)
        if (Entity* s = entity(g); s && s->alive() && s->entry == NPC_BRAINWASH_TOTEM) totem = s;
    if (totem && !ek_.jinWashedGuid && attackers(false).size() >= 2) {
        std::vector<Entity*> cand;
        for (Entity* t : attackers(true)) if (!hasAura(*t, 17172) && !hasAura(*t, 24261)) cand.push_back(t);
        if (!cand.empty()) {
            Entity* t = cand[rng_.below((uint32_t)cand.size())];
            holdThreat(*t, ek_.jinWashedThreat);
            if (aiTryCast(*totem, t, 24261, 0, 100, nowMs) == 0) {
                ek_.jinWashedGuid = t->guid;
                ek_.jinWashCheckAt = nowMs + 1000;
            } else restoreThreat(t->guid, ek_.jinWashedThreat);
        }
    }
    if (nowMs >= ek_.jinBrainAt && attackers(false).size() >= 2) {
        if (Entity* t = summonCreature(NPC_BRAINWASH_TOTEM, j->x, j->y, j->z, 0, 0, nowMs)) {
            ek_.jinSummons.push_back(t->guid);
            castSpell(*t, 23198, t->guid, nullptr, nowMs, true, 0);   // Avoidance
            ek_.jinBrainAt = nowMs + (10 + rng_.below(21)) * 1000;
        }
    }
    if (nowMs >= ek_.jinWardAt) {
        bool wardUp = false;
        for (Entity& e : pool_) if (e.used && e.entry == NPC_HEALING_WARD && e.alive() && std::hypot(e.x - j->x, e.y - j->y) < 200.0f) wardUp = true;
        if (!wardUp) {
            if (Entity* w = summonCreature(NPC_HEALING_WARD, j->x, j->y, j->z, 0, 0, nowMs)) ek_.jinSummons.push_back(w->guid);
            ek_.jinWardAt = nowMs + (20 + rng_.below(11)) * 1000;
        }
    }
    if (nowMs >= ek_.jinHexAt && v && aiTryCast(*j, v, 17172, 0, 100, nowMs) == 0) {
        ek_.jinHexGuid = v->guid;
        holdThreat(*v, ek_.jinHexThreat);
        ek_.jinHexAt = nowMs + (20 + rng_.below(41)) * 1000;
    }
    if (nowMs >= ek_.jinDelusionAt) {
        std::vector<Entity*> cand = attackers(true);
        if (!cand.empty()) {
            Entity* t = cand[rng_.below((uint32_t)cand.size())];
            if (aiTryCast(*j, t, 24306, 0, 100, nowMs) == 0) {   // delusion guid and timer only on CAST_OK
                ek_.jinDelusionGuid = t->guid;
                ek_.jinDelusionAt = nowMs + (3 + rng_.below(7)) * 1000;
            }
        }
    }
    if (nowMs >= ek_.jinShadeAt) {
        if (Entity* t = entity(ek_.jinDelusionGuid); t && t->alive()) {
            if (Entity* s = summonCreature(NPC_SHADE_OF_JINDO, t->x, t->y, t->z, 0, 0, nowMs)) {
                ek_.jinSummons.push_back(s->guid);
                castSpell(*s, 24307, s->guid, nullptr, nowMs, true, 0);   // Shade passive (invisible)
                MobAux& sa = mobs_[s->guid];   // mob_shade_of_jindo Reset: Shadow Shock in 1 s
                sa.stage = 1; sa.t = nowMs + 1000; sa.t2 = nowMs;
                for (int i = 0; i < j->threatCount; ++i)   // AddThreatsOf
                    if (Entity* at = entity(j->threat[i].who); at && at->alive()) addThreat(*s, at->guid, j->threat[i].value);
                ekHostileTo(*s, *t);
            }
            ek_.jinShadeAt = nowMs + (7 + rng_.below(2)) * 1000;
        }
    }
    if (nowMs >= ek_.jinBanishAt) {
        std::vector<Entity*> cand = attackers(true);
        if (!cand.empty()) {
            Entity* t = cand[rng_.below((uint32_t)cand.size())];
            // Spell 24466 (Banish, TELEPORT_UNITS_FACE_CASTER to spell_target_position: the skeleton room where the
            // Sacrificed Trolls wait); the timer only rearms when the cast lands (DoCastSpellIfCan == CAST_OK)
            if (aiTryCast(*j, t, 24466, 0, 100, nowMs) == 0) ek_.jinBanishAt = nowMs + (15 + rng_.below(21)) * 1000;
        }
    }
}


const char* World::ekGossipText5(const Entity& e) const { (void)e; return nullptr; }
bool World::ekGossipSelect5(Entity& e, uint32_t nowMs) { (void)e; (void)nowMs; return false; }
void World::ekAreaTrigger5(uint32_t id, uint32_t nowMs) { (void)id; (void)nowMs; }

}  // namespace offline
}  // namespace w3n
