// offline_inhouse_bosses.cpp - bosses whose vMaNGOS fight lives in C++ scripts the core no longer carries (the 2026 database gives
// them no spell list): Chromaggus, Buru. In-house: the spells and their rhythm follow ScriptDev's boss scripts as
// remembered (the spell ids are checked against the database's spell names); the details a script has beyond the casts (Chromaggus's
// shimmer vulnerability, Buru's eggs and fixate) are not ported. (Arlokk and Jin'do were ported from their
// scripts in remainders 36: offline_ek_dungeons5.cpp.)
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapBWL = 469, kMapAQ20 = 509;
constexpr uint32_t NPC_CHROMAGGUS = 14020, NPC_BURU = 15370;
constexpr uint32_t kBreaths[5] = {23308 /*Incinerate*/, 23310 /*Time Lapse*/, 23313 /*Corrosive Acid*/, 23315 /*Ignite Flesh*/, 23187 /*Frost Burn*/};
constexpr uint32_t kAfflictions[5] = {23153 /*Blue*/, 23154 /*Black*/, 23155 /*Red*/, 23169 /*Green*/, 23170 /*Bronze*/};
}  // namespace

void World::tickInHouseBosses(uint32_t nowMs) {
    if (!player_ || (inst_.map != kMapBWL && inst_.map != kMapAQ20)) return;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.summoned) continue;
        if (e.entry != NPC_CHROMAGGUS && e.entry != NPC_BURU) continue;
        auto it = ihBoss_.find(e.guid);
        if (!e.alive() || !e.victim) {   // out of the fight: Reset
            if (it != ihBoss_.end()) {
                if (e.entry == NPC_CHROMAGGUS && e.alive()) for (uint32_t sp = 22277; sp <= 22281; ++sp) removeAurasOf(e, sp, nowMs);
                ihBoss_.erase(it);
            }
            continue;
        }
        const bool fresh = it == ihBoss_.end();
        if (fresh && e.entry == NPC_BURU) ihEggs_.clear();
        IhBoss& s = ihBoss_[e.guid];
        auto due = [&](int k, uint32_t first, uint32_t repeat) {   // timer k: first at `first` ms after the pull, then every `repeat`
            if (fresh && s.t[k] == 0) s.t[k] = nowMs + first;
            if (s.t[k] && nowMs >= s.t[k]) { s.t[k] = nowMs + repeat; return true; }
            return false;
        };
        auto cast = [&](uint32_t spell, uint64_t target) { castSpell(e, spell, target, nullptr, nowMs, true, 0); };
        auto randomRaid = [&]() -> uint64_t { Entity* v = raidVictim(); return v ? v->guid : e.victim; };
        switch (e.entry) {
            case NPC_CHROMAGGUS: {   // (cmangos boss_chromaggus) two random breaths, 30 s and 60 s in, each every 60 s; Elemental Shield every 45 s
                if (fresh) {                      // from the pull; Brood Affliction every 7 s, Frenzy every 15 s, Enrage under 20 %
                    s.pick[0] = (uint8_t)rng_.below(5);
                    do s.pick[1] = (uint8_t)rng_.below(5); while (s.pick[1] == s.pick[0]);
                }
                if (due(3, 0, 45000)) {
                    for (uint32_t sp = 22277; sp <= 22281; ++sp) removeAurasOf(e, sp, nowMs);
                    cast(22277 + rng_.below(5), e.guid);
                }
                if (due(0, 30000, 60000)) cast(kBreaths[s.pick[0]], e.victim);
                if (due(1, 60000, 60000)) cast(kBreaths[s.pick[1]], e.victim);
                if (due(2, 7000, 7000)) cast(kAfflictions[rng_.below(5)], randomRaid());
                if (due(4, 15000, 15000)) cast(23128, e.guid);
                if (e.hp * 5 < (int32_t)e.maxHp && !s.t[5]) { s.t[5] = 1; cast(23537, e.guid); }
                break;
            }
            case NPC_BURU: {   // (cmangos boss_buru) Thorns; a random player holds his threat until they die or an egg bursts; Dismember 5 s;
                               // Gathering Speed 9 s, Full Speed after 60 s; under 20 % he transforms and Creeping Plague every 6 s
                if (fresh) { cast(25640, e.guid); s.t[5] = 0; s.t[1] = nowMs; }
                const Entity* held = s.target ? entity(s.target) : nullptr;
                if (s.phase == 0) {
                    if (!held || !held->alive() || s.refocus) {
                        s.refocus = false;
                        if (Entity* v = raidVictim()) { s.target = v->guid; e.victim = e.target = v->guid; }
                        removeAurasOf(e, 1557, nowMs); removeAurasOf(e, 1834, nowMs);
                        s.t[2] = nowMs + 9000; s.t[3] = nowMs + 60000;
                    } else { e.victim = e.target = s.target; }
                    if (due(0, 5000, 5000)) cast(96, e.victim);
                    if (s.t[2] && nowMs >= s.t[2]) { s.t[2] = nowMs + 9000; cast(1834, e.guid); }
                    if (s.t[3] && nowMs >= s.t[3]) { s.t[3] = 0; s.t[2] = 0; cast(1557, e.guid); removeAurasOf(e, 1834, nowMs); }
                    if (e.hp * 5 < (int32_t)e.maxHp) { s.phase = 1; removeAurasOf(e, 25640, nowMs); cast(24721, e.guid); cast(1557, e.guid); }
                } else if (due(4, 0, 6000)) cast(20512, e.guid);   // Creeping Plague
                // eggs: one that dies bursts (Explode): 100-500 to players within 25 yd by nearness, Buru loses 15 % and picks a new target
                for (Entity& egg : pool_) {
                    if (!egg.used || egg.entry != 15514 || egg.alive() || !ihEggs_.insert(egg.guid).second) continue;
                    const float db = std::hypot(e.x - egg.x, e.y - egg.y);
                    if (db <= 25.0f && s.phase == 0) { applyDamage(egg, e, (int32_t)e.maxHp * 15 / 100, 5255, 0, nowMs); s.refocus = true; }
                    for (Entity* pl : naxxGroup()) {
                        const float d = std::hypot(pl->x - egg.x, pl->y - egg.y);
                        if (pl->alive() && d <= 25.0f) applyDamage(egg, *pl, 100 + (int32_t)((25.0f - d) / 25.0f * 400.0f), 5255, 0, nowMs);
                    }
                    summonCreature(15521, egg.x, egg.y, egg.z, egg.o, 0, nowMs);   // a Hive'Zara Hatchling
                }
                break;
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
