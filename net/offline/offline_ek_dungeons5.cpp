// offline_ek_dungeons5.cpp - the Eastern Kingdoms dungeons' events, part 5 (see offline_ek_dungeons.cpp):
//   Zul'Gurub (instance_zulgurub, boss_marli): Hakkar carries a stack of Hakkar's Power for every High Priest(ess) still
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
struct ZgPriest { uint32_t entry, type; };
constexpr ZgPriest kPriests[5] = {{14515, 1}, {14517, 2}, {14507, 3}, {14510, 4}, {14509, 6}};   // Arlokk, Jeklik, Venoxis, Mar'li, Thekal
constexpr uint32_t kMarliTrash[4] = {14880, 14532, 11338, 11370};
}  // namespace

bool World::ekMap5(uint32_t map) { return map == kMapZG; }
void World::ekInstanceData5(uint32_t type, uint32_t value, uint32_t nowMs) { (void)type; (void)value; (void)nowMs; }
void World::ekObjectUse5(Entity& go, uint32_t nowMs) { (void)go; (void)nowMs; }

void World::ekDied5(Entity& e, uint32_t nowMs) {
    (void)nowMs;
    if (inst_.map != kMapZG) return;
    for (const ZgPriest& p : kPriests) if (e.entry == p.entry && !e.summoned) instData_[kMapZG][p.type] = DONE;
    ek_.zgPowerAt = 0;   // (UpdateHakkarPowerStacks now)
}

void World::ekTick5(uint32_t nowMs) {
    if (inst_.map != kMapZG || !player_) return;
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
        return;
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
