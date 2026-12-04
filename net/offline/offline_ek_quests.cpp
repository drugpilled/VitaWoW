// offline_ek_quests.cpp - the Eastern Kingdoms audit: quest events only ScriptDev's C++ runs, ported by hand from
// vMaNGOS (src/scripts/eastern_kingdoms/...):
//   The Scourge Cauldrons of the Western Plaguelands (npc_the_scourge_cauldron): with a "Target: ..." quest of its field
//     in the log, coming near the cauldron calls its Cauldron Lord (Bilemaw, Razarch, Malvinious, Soulwrath) - the key
//     is his; ten minutes before the cauldron can call him again.
//   Witch Doctor Unbagwa (npc_witch_doctor_unbagwa, Stranglethorn Fever): handed the gorilla fangs, he calls the apes -
//     three Enraged Silverbacks, then four and Konda, then five and Mokk the Savage (his heart for the quest), each wave
//     10 s after the last is dead.
//   Kernobee (npc_kernobee, A Fine Mess - offline_kalimdor.cpp's followers): he follows you out of the Clockwerk Run.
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
struct Cauldron { uint32_t dbGuid, lord, questA, questB; };
constexpr Cauldron kCauldrons[4] = {{45419, 11075, 5216, 5229}, {45420, 11076, 5222, 5233}, {45421, 11078, 5225, 5235}, {45422, 11077, 5219, 5231}};
constexpr uint32_t NPC_UNBAGWA = 1449, NPC_SILVERBACK = 1511, NPC_KONDA = 1516, NPC_MOKK = 1514, QUEST_STRANGLETHORN_FEVER = 349;
constexpr float kApes[4] = {-13773.6231f, -3.8856f, 41.5641f, 5.7f};
}  // namespace

void World::ekQuestRewarded(uint32_t quest, Entity* ender, uint32_t nowMs) {
    if (quest == QUEST_STRANGLETHORN_FEVER && ender && ender->entry == NPC_UNBAGWA && !ekq_.unbagwaWave) {   // StartEvent
        ekq_.unbagwa = ender->guid;
        ekq_.unbagwaWave = 1;
        ekq_.unbagwaAt = nowMs + 10000;
        ekq_.apes.clear();
    }
}

void World::tickEkQuests(uint32_t nowMs) {
    if (!player_ || !data_ || nowMs < ekq_.scanAt) return;
    ekq_.scanAt = nowMs + 1000;
    // the Scourge Cauldrons
    if (currentMap() == 0)
        for (const Cauldron& c : kCauldrons) {
            if (!((questInLog(c.questA) && !questComplete(c.questA)) || (questInLog(c.questB) && !questComplete(c.questB)))) continue;
            auto it = data_->spawnByGuid.find(c.dbGuid);
            if (it == data_->spawnByGuid.end()) continue;
            const Spawn& sp = data_->spawns[it->second];
            if (std::hypot(player_->x - sp.x, player_->y - sp.y) > 20.0f) continue;
            uint32_t& at = ekq_.cauldronAt[c.dbGuid];
            if (at && nowMs < at) continue;
            at = nowMs + 600000;
            if (Entity* l = summonCreature(c.lord, sp.x, sp.y, sp.z, 0, 600000, nowMs)) ekHostileTo(*l, *player_);
        }
    // Unbagwa's apes
    if (ekq_.unbagwaWave) {
        Entity* u = entity(ekq_.unbagwa);
        int alive = 0;
        for (uint64_t g : ekq_.apes) if (Entity* a = entity(g)) alive += a->alive() ? 1 : 0;
        if (!u || !u->alive() || ekq_.unbagwaWave > 3) { if (!alive) { ekq_.unbagwaWave = 0; ekq_.apes.clear(); } return; }
        if (alive) { ekq_.unbagwaAt = nowMs + 10000; return; }
        if (nowMs < ekq_.unbagwaAt) return;
        const int n = ekq_.unbagwaWave == 1 ? 3 : ekq_.unbagwaWave == 2 ? 5 : 6;
        for (int i = 0; i < n; ++i) {
            uint32_t entry = NPC_SILVERBACK;
            if (ekq_.unbagwaWave > 1 && i == n - 1) entry = ekq_.unbagwaWave == 2 ? NPC_KONDA : NPC_MOKK;
            const float dx = (float)rng_.below(600) / 100.0f - 3.0f, dy = (float)rng_.below(600) / 100.0f - 3.0f;
            if (Entity* a = summonCreature(entry, kApes[0] + dx, kApes[1] + dy, kApes[2], kApes[3], 180000, nowMs)) {
                ekq_.apes.push_back(a->guid);
                ekHostileTo(*a, *u);   // (they come for the witch doctor)
            }
        }
        ++ekq_.unbagwaWave;
        ekq_.unbagwaAt = nowMs + 10000;
    }
}

}  // namespace offline
}  // namespace w3n
