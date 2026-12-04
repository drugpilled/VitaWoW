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
    }
}

const char* World::ekGossipText5(const Entity& e) const { (void)e; return nullptr; }
bool World::ekGossipSelect5(Entity& e, uint32_t nowMs) { (void)e; (void)nowMs; return false; }
void World::ekAreaTrigger5(uint32_t id, uint32_t nowMs) { (void)id; (void)nowMs; }

}  // namespace offline
}  // namespace w3n
