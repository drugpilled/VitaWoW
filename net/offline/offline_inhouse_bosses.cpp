// offline_inhouse_bosses.cpp - bosses whose vMaNGOS fight lives in C++ scripts the core no longer carries (the 2026 database gives
// them no spell list): Chromaggus, Arlokk, Jin'do, Buru. In-house: the spells and their rhythm follow ScriptDev's boss scripts as
// remembered (the spell ids are checked against the database's spell names); the details a script has beyond the casts (Chromaggus's
// shimmer vulnerability, Arlokk's vanishing, Jin'do's skeleton room, Buru's eggs and fixate) are not ported.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapZG = 309, kMapBWL = 469, kMapAQ20 = 509;
constexpr uint32_t NPC_CHROMAGGUS = 14020, NPC_ARLOKK = 14515, NPC_JINDO = 11380, NPC_BURU = 15370;
constexpr uint32_t kBreaths[5] = {23308 /*Incinerate*/, 23310 /*Time Lapse*/, 23313 /*Corrosive Acid*/, 23315 /*Ignite Flesh*/, 23187 /*Frost Burn*/};
constexpr uint32_t kAfflictions[5] = {23153 /*Blue*/, 23154 /*Black*/, 23155 /*Red*/, 23169 /*Green*/, 23170 /*Bronze*/};
}  // namespace

void World::tickInHouseBosses(uint32_t nowMs) {
    if (!player_ || (inst_.map != kMapZG && inst_.map != kMapBWL && inst_.map != kMapAQ20)) return;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.summoned) continue;
        if (e.entry != NPC_CHROMAGGUS && e.entry != NPC_ARLOKK && e.entry != NPC_JINDO && e.entry != NPC_BURU) continue;
        auto it = ihBoss_.find(e.guid);
        if (!e.alive() || !e.victim) {   // out of the fight: Reset
            if (it != ihBoss_.end()) {
                if (e.entry == NPC_ARLOKK && e.alive()) { removeAurasOf(e, 24190, nowMs); e.unitFlags &= ~0x02000002u; }
                if (e.entry == NPC_CHROMAGGUS && e.alive()) for (uint32_t sp = 22277; sp <= 22281; ++sp) removeAurasOf(e, sp, nowMs);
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
            case NPC_CHROMAGGUS: {   // two of the five breaths (random each pull), one every 30 s alternating; an affliction every 10 s
                if (fresh) {
                    s.pick[0] = (uint8_t)rng_.below(5);
                    do s.pick[1] = (uint8_t)rng_.below(5); while (s.pick[1] == s.pick[0]);
                }
                auto shimmer = [&]() {   // Shimmer: his Elemental Shield turns to a random school after each breath (and at the pull)
                    for (uint32_t sp = 22277; sp <= 22281; ++sp) removeAurasOf(e, sp, nowMs);
                    cast(22277 + rng_.below(5), e.guid);
                };
                if (fresh) shimmer();
                if (due(0, 30000, 60000)) { cast(kBreaths[s.pick[0]], e.victim); shimmer(); }
                if (due(1, 60000, 60000)) { cast(kBreaths[s.pick[1]], e.victim); shimmer(); }
                if (due(2, 10000, 10000)) cast(kAfflictions[rng_.below(5)], randomRaid());
                break;
            }
            case NPC_ARLOKK: {   // the troll (Shadow Word: Pain, Gouge, the Mark), then a panther for 30 s (Ravage, Whirlwind, her panthers)
                if (s.phase == 0) {
                    if (due(0, 8000, 18000)) cast(24212, e.victim);
                    if (due(1, 12000, 17000)) cast(24698, e.victim);
                    if (due(2, 20000, 30000)) cast(24210, randomRaid());
                    if (s.t[3] == 0) s.t[3] = nowMs + 60000;
                    if (nowMs >= s.t[3]) {   // Vanish: out of sight and reach for 6 s while her prowlers come
                        s.phase = 2; s.t[3] = nowMs + 6000;
                        e.unitFlags |= 0x02000002u;
                        emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
                        cast(24699, e.guid);
                        cast(24247, e.guid);   // Summon Zulian Prowlers
                    }
                } else if (s.phase == 2) {
                    if (nowMs >= s.t[3]) {     // back as the panther
                        e.unitFlags &= ~0x02000002u;
                        emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
                        removeAurasOf(e, 24699, nowMs);
                        s.phase = 1; s.t[3] = nowMs + 30000; s.t[4] = nowMs + 2000; s.t[5] = nowMs + 8000;
                        cast(24190, e.guid);   // Arlokk Transform
                    }
                } else {
                    if (s.t[4] && nowMs >= s.t[4]) { s.t[4] = nowMs + 10000; cast(24213, e.victim); }    // Ravage
                    if (s.t[5] && nowMs >= s.t[5]) { s.t[5] = nowMs + 15000; cast(24236, e.guid); }     // Whirlwind
                    if (nowMs >= s.t[3]) {
                        s.phase = 0; s.t[3] = nowMs + 60000; s.t[4] = s.t[5] = 0;
                        removeAurasOf(e, 24190, nowMs);
                    }
                }
                break;
            }
            case NPC_JINDO: {   // Hex, Delusions of Jin'do, his Brain Wash Totem and Powerful Healing Ward, and a Shade now and then
                if (due(0, 12000, 15000)) cast(24053, e.victim);
                if (due(1, 8000, 10000)) cast(24306, randomRaid());
                if (due(2, 18000, 20000)) cast(24262, e.guid);
                if (due(3, 14000, 20000)) cast(24309, e.guid);
                if (due(4, 30000, 40000)) cast(24308, e.guid);
                break;
            }
            case NPC_BURU: {   // Dismember on the tank
                if (due(0, 5000, 5000)) cast(96, e.victim);
                if (due(1, 25000, 25000)) { uint64_t t = randomRaid(); if (t) { e.victim = e.target = t; } }   // fixates on one player at a time
                break;
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
