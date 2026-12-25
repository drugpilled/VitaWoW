// offline_ek_dungeons5.cpp - the Eastern Kingdoms dungeons' events, part 5 (see offline_ek_dungeons.cpp):
//   Zul'Gurub (instance_zulgurub, boss_thekal, boss_marli): Thekal and his Zealots feign and resurrect; Hakkar carries a stack of Hakkar's Power for every High Priest(ess) still
//     alive - Jeklik, Venoxis, Mar'li, Thekal, Arlokk - and loses one with each death; Mar'li's pull brings the spiders
//     and shadowcasters of her temple.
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
constexpr uint32_t kMapZG = 309;
constexpr uint32_t DONE = 3;
constexpr uint32_t NPC_HAKKAR = 14834, NPC_MARLI = 14510, SPELL_HAKKAR_POWER = 24692;
constexpr uint32_t TYPE_GAHZRANKA = 12, NPC_GAHZRANKA = 15114;
constexpr uint32_t SPELL_GAHZ_FROST_BREATH = 16099, SPELL_GAHZ_MASSIVE_GEYSER = 22421, SPELL_GAHZ_SLAM = 24326;
constexpr uint32_t NPC_THEKAL = 14509, NPC_LORKHAN = 11347, NPC_ZATH = 11348;
constexpr uint32_t SPELL_PACIFY_SELF = 19951, SPELL_THEKAL_TIGER_FORM = 24169, SPELL_THEKAL_RESURRECT = 24173,
                   SPELL_THEKAL_RESURRECT_VISUAL = 24171, SPELL_THEKAL_ENRAGE = 8269;
constexpr uint32_t UF_FLAGS = 46, FLAG_NOT_SELECTABLE = 0x02000000u;
struct ZgPriest { uint32_t entry, type; };
constexpr ZgPriest kPriests[5] = {{14515, 1}, {14517, 2}, {14507, 3}, {14510, 4}, {14509, 6}};   // Arlokk, Jeklik, Venoxis, Mar'li, Thekal
constexpr uint32_t kMarliTrash[4] = {14880, 14532, 11338, 11370};
}  // namespace

bool World::ekMap5(uint32_t map) { return map == kMapZG; }
void World::ekInstanceData5(uint32_t type, uint32_t value, uint32_t nowMs) {
    if (inst_.map != kMapZG || type != TYPE_GAHZRANKA) return;
    if (value == 1 && !ek_.zgGahzTriggered && !scriptedBossLocked(NPC_GAHZRANKA)) {   // TYPE_GAHZRANKA: event_scripts starts the lure encounter
        ek_.zgGahzTriggered = true;
        ek_.zgGahzAt = nowMs + 2500;   // let the database event respawn its configured creature first
        ek_.zgGahzSpellAt[0] = nowMs + 8000;
        ek_.zgGahzSpellAt[1] = nowMs + 25000;
        ek_.zgGahzSpellAt[2] = nowMs + 17000;
    } else if (value == DONE) {
        ek_.zgGahzTriggered = true;
        ek_.zgGahzAt = 0;
    }
}
void World::ekObjectUse5(Entity& go, uint32_t nowMs) { (void)go; (void)nowMs; }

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
    for (const ZgPriest& p : kPriests) if (e.entry == p.entry && !e.summoned) instData_[kMapZG][p.type] = DONE;
    ek_.zgPowerAt = 0;   // (UpdateHakkarPowerStacks now)
}

bool World::ekDamage5(Entity& e, int32_t& damage, uint32_t nowMs) {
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
            if (g->victim) {
                if (nowMs >= ek_.zgGahzSpellAt[0]) {
                    castSpell(*g, SPELL_GAHZ_FROST_BREATH, g->victim, nullptr, nowMs, false, 0);
                    ek_.zgGahzSpellAt[0] = nowMs + 8000 + rng_.below(12001);
                }
                if (nowMs >= ek_.zgGahzSpellAt[1]) {
                    if (Entity* t = raidVictim()) {
                        castSpell(*g, SPELL_GAHZ_MASSIVE_GEYSER, t->guid, nullptr, nowMs, false, 0);
                        g->threatCount = 0; ekHostileTo(*g, *t);
                    }
                    ek_.zgGahzSpellAt[1] = nowMs + 16000 + rng_.below(8001);
                }
                if (nowMs >= ek_.zgGahzSpellAt[2]) {
                    castSpell(*g, SPELL_GAHZ_SLAM, g->victim, nullptr, nowMs, false, 0);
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

const char* World::ekGossipText5(const Entity& e) const { (void)e; return nullptr; }
bool World::ekGossipSelect5(Entity& e, uint32_t nowMs) { (void)e; (void)nowMs; return false; }
void World::ekAreaTrigger5(uint32_t id, uint32_t nowMs) { (void)id; (void)nowMs; }

}  // namespace offline
}  // namespace w3n
