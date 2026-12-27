// offline_inhouse_bosses.cpp - bosses whose vMaNGOS fight lives in C++ scripts the core no longer carries (the 2026 database gives
// them no spell list): Chromaggus. In-house: the spells and their rhythm follow ScriptDev's boss scripts as
// remembered (the spell ids are checked against the database's spell names); Chromaggus's shimmer/affliction/mutation details were ported in remainders 44; lever/door staging is not. (Arlokk and Jin'do were ported from their
// scripts in remainders 36: offline_ek_dungeons5.cpp. Buru was ported in remainders 31, but this in-house
// copy kept running beside it until remainders 55 retired it: his fight is offline_kalimdor_dungeons.cpp's.)
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapBWL = 469;
constexpr uint32_t NPC_CHROMAGGUS = 14020;
constexpr uint32_t kBreaths[5] = {23308 /*Incinerate*/, 23310 /*Time Lapse*/, 23313 /*Corrosive Acid*/, 23315 /*Ignite Flesh*/, 23187 /*Frost Burn*/};
constexpr uint32_t kAfflictions[5] = {23153 /*Blue*/, 23154 /*Black*/, 23155 /*Red*/, 23169 /*Green*/, 23170 /*Bronze*/};
}  // namespace

void World::tickInHouseBosses(uint32_t nowMs) {
    if (!player_ || inst_.map != kMapBWL) return;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.summoned) continue;
        if (e.entry != NPC_CHROMAGGUS) continue;
        auto it = ihBoss_.find(e.guid);
        if (!e.alive() || !e.victim) {   // out of the fight: Reset
            if (it != ihBoss_.end()) {
                if (e.entry == NPC_CHROMAGGUS && e.alive()) {
                    for (uint32_t sp = 22277; sp <= 22281; ++sp) removeAurasOf(e, sp, nowMs);
                    for (uint64_t g : it->second.mut)   // Reset: mutated players lose the buffs and die
                        if (Entity* t = entity(g)) { removeAurasOf(*t, 23175, nowMs); removeAurasOf(*t, 23177, nowMs);
                                                     if (t->alive()) applyDamage(*t, *t, t->hp, 23174, 0, nowMs); }
                }
                ihBoss_.erase(it);
            }
            continue;
        }
        const bool fresh = it == ihBoss_.end();
        IhBoss& s = ihBoss_[e.guid];
        auto due = [&](int k, uint32_t first, uint32_t repeat) {   // timer k: first at `first` ms after the pull, then every `repeat`
            if (fresh && s.t[k] == 0) s.t[k] = nowMs + first;
            if (s.t[k] && nowMs >= s.t[k]) { s.t[k] = nowMs + repeat; return true; }
            return false;
        };
        auto cast = [&](uint32_t spell, uint64_t target) { castSpell(e, spell, target, nullptr, nowMs, true, 0); };
        auto randomRaid = [&]() -> uint64_t { Entity* v = raidVictim(); return v ? v->guid : e.victim; };
        switch (e.entry) {
            case NPC_CHROMAGGUS: {   // boss_chromaggus: two breaths (30/60 s, then 60 s), shimmer vulnerability every 20 s,
                                     // Brood Affliction one colour 11-15 times every 7.5 s, Frenzy 15 s, Enrage (28747) under 20 %
                if (fresh) {
                    s.pick[0] = (uint8_t)rng_.below(5);
                    do s.pick[1] = (uint8_t)rng_.below(5); while (s.pick[1] == s.pick[0]);
                }
                if (due(3, 0, 20000)) {
                    for (uint32_t sp = 22277; sp <= 22281; ++sp) removeAurasOf(e, sp, nowMs);
                    cast(22277 + rng_.below(5), e.guid);
                }
                if (due(0, 30000, 60000)) cast(kBreaths[s.pick[0]], e.guid);
                if (due(1, 60000, 60000)) cast(kBreaths[s.pick[1]], e.guid);
                if (due(2, 7500, 7500)) {
                    const uint32_t aff = kAfflictions[rng_.below(5)];
                    if (aff == 23155) s.red.clear();
                    for (uint32_t i = 0, n = 11 + rng_.below(5); i < n; ++i) {
                        Entity* t = entity(randomRaid());
                        if (!t || !t->alive() || hasAura(*t, 23174)) continue;   // mutated players are skipped
                        cast(aff, t->guid);
                        if (aff == 23155 && t == player_) s.red.push_back(t->guid);
                        bool all = true;
                        for (uint32_t a : kAfflictions) if (!hasAura(*t, a)) all = false;
                        if (all) {   // Chromatic Mutation: afflictions consumed, player mutated, pet dies
                            for (uint32_t a : kAfflictions) removeAurasOf(*t, a, nowMs);
                            if (t == player_) {
                                cast(23174, t->guid); cast(23175, t->guid); cast(23177, t->guid);
                                s.mut.push_back(t->guid);
                            } else applyDamage(e, *t, t->hp, 23174, 0, nowMs);
                        }
                    }
                }
                // a red-afflicted or mutated player dying heals him 150000 (23168)
                for (auto* list : {&s.red, &s.mut})
                    for (auto it = list->begin(); it != list->end();) {
                        Entity* t = entity(*it);
                        if (t && t->alive() && (list == &s.mut || hasAura(*t, 23155))) { ++it; continue; }
                        if (!t || !t->alive()) { cast(23168, e.guid); it = list->erase(it); break; }
                        it = list->erase(it);
                    }
                if (due(4, 15000, 15000)) cast(23128, e.guid);
                if (e.hp * 5 < (int32_t)e.maxHp && !s.t[5]) { s.t[5] = 1; cast(28747, e.guid); }
                break;
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
