// offline_naxx.cpp - Naxxramas's bosses, the parts vMaNGOS does in C++ (ScriptDev's naxxramas/*.cpp). Wave 1: the
//   Arachnid Quarter (Anub'Rekhan, Grand Widow Faerlina, Maexxna), the Plague Quarter (Noth the Plaguebringer, Heigan
//   the Unclean, Loatheb) and the Construct Quarter (Patchwerk, Grobbulus, Gluth, Thaddius with Stalagg and Feugen).
//   Each boss: his own timed casts (the EventMaps), his adds and the mechanic that makes the fight.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapNaxx = 533;
constexpr uint32_t UF_HEALTH = 22, UF_FLAGS = 46;
constexpr uint32_t FLAG_NOT_SELECTABLE = 0x02000000u, FLAG_PASSIVE = 0x2u;
// the Arachnid Quarter
constexpr uint32_t NPC_ANUB = 15956, NPC_CRYPT_GUARD = 16573, NPC_CORPSE_SCARAB = 16698, NPC_FAERLINA = 15953, NPC_WORSHIPPER = 16506,
                   NPC_MAEXXNA = 15952, NPC_WEB_WRAP = 16486;
constexpr float kCryptGuards[3][4] = {{3291.26f, -3502.08f, 287.26f, 2.14f}, {3285.29f, -3446.64f, 287.26f, 4.2f}, {3316.46f, -3476.23f, 287.26f, 3.18f}};
constexpr float kWebWrapLoc[6][3] = {{3562.40f, -3890.35f, 314.30f}, {3560.78f, -3878.10f, 316.18f}, {3554.95f, -3863.24f, 314.46f},
                                     {3549.02f, -3855.07f, 311.58f}, {3538.34f, -3844.68f, 314.21f}, {3528.0f, -3840.0f, 314.0f}};
// the Plague Quarter
constexpr uint32_t NPC_NOTH = 15954, NPC_HEIGAN = 15936, NPC_LOATHEB = 16011, NPC_SPORE = 16286;
constexpr uint32_t kNothChampions[10] = {29217, 29224, 29225, 29227, 29238, 29255, 29267, 29257, 29258, 29262};
constexpr float kHeiganPort[4] = {2917.43f, -3769.18f, 273.62f, 3.1415f};
[[maybe_unused]] constexpr float kHeiganStalks[6][4] = {{2761.28f, -3765.37f, 275.08f, 1.24f}, {2770.17f, -3782.11f, 275.08f, 1.33f}, {2798.11f, -3788.94f, 275.08f, 2.35f},
                                       {2797.91f, -3776.86f, 275.08f, 2.25f}, {2792.06f, -3762.52f, 275.08f, 2.9f}, {2789.87f, -3752.15f, 275.08f, 2.74f}};
constexpr float kSporeLocs[2][3] = {{2951.0f, -4016.0f, 274.0f}, {2870.0f, -3978.0f, 274.0f}};
// the Construct Quarter
constexpr uint32_t NPC_PATCHWERK = 16028, NPC_GROBBULUS = 15931, NPC_FALLOUT_SLIME = 16290, NPC_GROB_CLOUD = 16363, NPC_GLUTH = 15932,
                   NPC_ZOMBIE_CHOW = 16360, NPC_THADDIUS = 15928, NPC_STALAGG = 15929, NPC_FEUGEN = 15930;
constexpr float kZombieLocs[3][3] = {{3267.9f, -3172.1f, 297.42f}, {3253.2f, -3132.3f, 297.42f}, {3308.3f, -3185.8f, 297.42f}};
constexpr float kThadAdds[2][4] = {{3449.03f, -2934.74f, 312.18f, 5.41f}, {3508.85f, -2994.08f, 312.18f, 2.33f}};

// generated from the vMaNGOS gameobject table: Heigan's plague fissures by section (instance_naxxramas)
constexpr float kHeiganFissures0[][3] = {{2793.24f, -3664.13f, 274.32f}, {2802.51f, -3664.73f, 274.32f}, {2812.00f, -3671.98f, 274.07f}, {2810.56f, -3680.58f, 274.32f}, {2800.15f, -3682.71f, 274.35f}, {2805.96f, -3691.67f, 274.32f}, {2795.81f, -3677.56f, 274.07f}, {2792.33f, -3684.13f, 274.32f}, {2807.49f, -3668.25f, 273.64f}, {2819.54f, -3677.43f, 273.64f}, {2808.35f, -3685.41f, 273.64f}, {2802.32f, -3659.69f, 273.63f}, {2795.44f, -3687.74f, 273.62f}, {2821.09f, -3691.97f, 275.80f}, {2818.81f, -3672.17f, 273.63f}, {2787.77f, -3674.88f, 273.67f}, {2793.97f, -3656.83f, 273.64f}, {2789.24f, -3668.48f, 273.67f}, {2793.00f, -3646.92f, 273.62f}, {2813.31f, -3699.76f, 273.62f}, {2817.40f, -3684.56f, 273.62f}, {2786.82f, -3647.31f, 273.63f}, {2817.31f, -3687.08f, 273.62f}, {2803.58f, -3675.67f, 273.67f}, {2815.57f, -3697.73f, 273.62f}, {2811.57f, -3663.93f, 273.62f}, {2796.98f, -3671.73f, 273.67f}};
constexpr float kHeiganFissures1[][3] = {{2782.40f, -3660.40f, 274.31f}, {2787.25f, -3654.13f, 274.32f}, {2778.43f, -3651.31f, 274.32f}, {2755.24f, -3649.90f, 274.32f}, {2757.84f, -3659.56f, 274.32f}, {2774.30f, -3660.66f, 274.32f}, {2763.55f, -3654.04f, 274.32f}, {2783.36f, -3688.36f, 274.38f}, {2781.56f, -3671.00f, 274.35f}, {2777.41f, -3677.64f, 274.39f}, {2769.25f, -3671.42f, 274.42f}, {2763.33f, -3680.53f, 274.35f}, {2758.16f, -3667.13f, 274.35f}, {2749.33f, -3662.21f, 274.35f}, {2754.01f, -3673.77f, 274.39f}, {2771.37f, -3681.64f, 273.67f}, {2753.28f, -3643.09f, 273.62f}, {2766.39f, -3642.32f, 273.85f}, {2779.17f, -3684.18f, 273.67f}, {2765.45f, -3663.31f, 273.67f}, {2746.33f, -3649.14f, 273.62f}, {2783.05f, -3681.86f, 273.67f}, {2771.77f, -3652.75f, 273.66f}, {2776.29f, -3642.56f, 273.96f}, {2746.20f, -3658.67f, 273.62f}, {2771.85f, -3665.62f, 273.67f}, {2761.93f, -3648.03f, 273.63f}, {2771.63f, -3642.94f, 274.38f}, {2762.27f, -3672.94f, 273.67f}, {2752.57f, -3655.19f, 273.63f}, {2782.95f, -3641.68f, 273.59f}, {2759.67f, -3641.10f, 273.59f}, {2752.82f, -3666.02f, 273.65f}};
constexpr float kHeiganFissures2[][3] = {{2743.09f, -3671.32f, 274.32f}, {2737.17f, -3675.17f, 274.32f}, {2747.13f, -3684.35f, 274.35f}, {2740.49f, -3692.13f, 274.39f}, {2738.40f, -3703.13f, 274.38f}, {2752.93f, -3706.52f, 274.32f}, {2746.13f, -3700.19f, 274.32f}, {2752.92f, -3693.02f, 274.32f}, {2760.58f, -3688.31f, 274.39f}, {2764.29f, -3698.09f, 274.42f}, {2772.08f, -3692.15f, 274.35f}, {2774.96f, -3701.13f, 274.32f}, {2735.92f, -3697.26f, 273.65f}, {2778.21f, -3694.98f, 273.64f}, {2747.86f, -3676.92f, 273.66f}, {2745.50f, -3666.69f, 273.64f}, {2755.71f, -3682.96f, 273.67f}, {2768.83f, -3701.38f, 273.67f}, {2747.20f, -3693.01f, 273.67f}, {2734.93f, -3688.94f, 273.63f}, {2766.62f, -3687.92f, 273.66f}, {2729.20f, -3673.43f, 273.62f}, {2729.52f, -3697.78f, 273.62f}, {2729.02f, -3684.86f, 274.37f}, {2734.00f, -3663.36f, 273.62f}, {2740.54f, -3681.25f, 273.64f}, {2761.62f, -3693.18f, 273.66f}, {2752.93f, -3699.58f, 273.67f}, {2737.57f, -3710.51f, 273.62f}, {2731.62f, -3706.18f, 273.62f}};
constexpr float kHeiganFissures3[][3] = {{2772.29f, -3711.44f, 274.42f}, {2761.82f, -3711.92f, 274.31f}, {2754.19f, -3718.12f, 274.32f}, {2765.76f, -3718.73f, 274.32f}, {2776.16f, -3721.79f, 274.39f}, {2765.33f, -3728.61f, 274.31f}, {2774.99f, -3731.79f, 274.39f}, {2784.17f, -3724.73f, 274.38f}, {2749.96f, -3724.48f, 273.62f}, {2745.57f, -3720.84f, 273.65f}, {2771.05f, -3717.31f, 273.67f}, {2757.50f, -3708.95f, 273.67f}, {2766.44f, -3708.41f, 273.67f}, {2760.50f, -3732.28f, 273.63f}, {2791.41f, -3726.31f, 273.62f}, {2787.40f, -3731.16f, 273.62f}, {2779.75f, -3728.21f, 273.64f}, {2771.59f, -3736.93f, 273.62f}, {2745.73f, -3711.43f, 273.62f}, {2759.15f, -3718.01f, 273.67f}, {2759.64f, -3724.62f, 273.66f}, {2771.05f, -3727.31f, 273.67f}, {2781.85f, -3735.08f, 273.62f}, {2755.07f, -3728.92f, 273.63f}, {2781.35f, -3720.31f, 273.64f}};
inline float pctOf(const Entity& e) { return e.maxHp ? 100.0f * (float)e.hp / (float)e.maxHp : 0.0f; }
inline float dxy(const Entity& a, const Entity& b) { return std::hypot(a.x - b.x, a.y - b.y); }
}  // namespace

std::vector<Entity*> World::naxxGroup() {   // the player and the companions still standing
    std::vector<Entity*> g;
    if (player_ && player_->alive()) g.push_back(player_);
    for (Entity* b : bots_) if (b && b->alive()) g.push_back(b);
    return g;
}

void World::naxxZone(Entity& boss) {   // SetInCombatWithZone: the whole group on its threat list
    for (Entity* m : naxxGroup()) {
        bool in = false;
        for (int i = 0; i < boss.threatCount; ++i) in = in || boss.threat[i].who == m->guid;
        if (!in) addThreat(boss, m->guid, 1);
    }
}

Entity* World::naxxNotTank(Entity& boss) {   // someone other than the boss's target (else the target)
    std::vector<Entity*> v;
    for (Entity* m : naxxGroup()) if (m->guid != boss.victim) v.push_back(m);
    if (v.empty()) return boss.victim ? entity(boss.victim) : nullptr;
    return v[rng_.below((uint32_t)v.size())];
}

void World::naxxDied(Entity& e, uint32_t nowMs) {
    auto& n = inst_.naxx;
    // a Naxxramas Worshipper dying by Faerlina: Widow's Embrace (her enrage gone, 30 s before the next)
    if (e.entry == NPC_WORSHIPPER)
        if (Entity* f = aqBossNear(NPC_FAERLINA, 200.0f); f && dxy(e, *f) < 15.0f) {
            castSpell(e.alive() ? e : *f, 28732, f->guid, nullptr, nowMs, true, 0);
            removeAurasOf(*f, 28798, nowMs);
            n.faerEnrage = std::max(n.faerEnrage, nowMs + 30000);
        }
    // a dead Crypt Guard: corpse scarabs (Anub'Rekhan's Corpse Explosion; here when it dies)
    if (e.entry == NPC_CRYPT_GUARD && n.anubOn)
        for (int i = 0; i < 5; ++i)
            if (Entity* s = summonCreature(NPC_CORPSE_SCARAB, e.x + (float)(i - 2), e.y, e.z, 0, 0, nowMs)) if (Entity* t = raidVictim()) sendAt(*s, *t);
    // a Maexxna web wrap killed: its victim free
    if (e.entry == NPC_WEB_WRAP)
        for (size_t i = 0; i < n.wraps.size(); ++i)
            if (n.wraps[i].guid == e.guid) {
                if (Entity* v = entity(n.wraps[i].at64)) { removeAurasOf(*v, 28622, nowMs); v->stunnedUntilMs = 0; }
                n.wraps.erase(n.wraps.begin() + (long)i);
                break;
            }
    // a Loatheb spore: Fungal Bloom on those near it
    if (e.entry == NPC_SPORE)
        for (Entity* m : naxxGroup()) if (dxy(*m, e) < 8.0f) castSpell(*m, 29232, m->guid, nullptr, nowMs, true, 0);
    // Stalagg / Feugen: both within 5 s, or the other rises again
    if (e.entry == NPC_STALAGG || e.entry == NPC_FEUGEN) {
        const uint64_t other = e.entry == NPC_STALAGG ? n.feugen : n.stalagg;
        Entity* o = entity(other);
        if (o && !o->alive() && nowMs < n.addDiedAt + 5000) { n.thadPhase = 2; n.thadT[0] = nowMs + 10000; }   // both: Thaddius wakes
        else { n.addDiedAt = nowMs; n.reviveWho = e.guid; }
    }
}

void World::tickNaxx(uint32_t nowMs) {
    if (inst_.map != kMapNaxx || !player_) return;
    auto& n = inst_.naxx;
    auto due = [&](uint32_t& at, uint32_t lo, uint32_t hi) { return aqDue(at, lo, hi, nowMs); };
    std::vector<Entity*> group = naxxGroup();
    auto engaged = [&](Entity& e) {
        const Brain& b = brain(e, nowMs);
        const bool on = (e.victim || b.inCombat || e.threatCount) && !b.evading && !group.empty();
        if (on) naxxZone(e);
        return on;
    };   // (a moment without a target is not the fight's end)

    // ---- Anub'Rekhan: Impale, Locust Swarm (and a Crypt Guard with it), two Crypt Guards at the pull
    if (Entity* a = aqBossNear(NPC_ANUB, 150.0f)) {
        if (engaged(*a)) {
            if (!n.anubOn) {
                n.anubOn = true;
                for (int i = 0; i < 2; ++i)
                    if (Entity* g = summonCreature(NPC_CRYPT_GUARD, kCryptGuards[i][0], kCryptGuards[i][1], kCryptGuards[i][2], kCryptGuards[i][3], 0, nowMs)) {
                        n.cryptGuards.push_back(g->guid);
                        if (Entity* t = raidVictim()) sendAt(*g, *t);
                    }
                n.aT[0] = nowMs + 12000 + rng_.below(6000); n.aT[1] = nowMs + 80000 + rng_.below(40000);
            }
            if (due(n.aT[0], 12000, 18000)) if (Entity* t = naxxNotTank(*a)) aiTryCast(*a, t, 28783, 0, 100, nowMs);
            if (due(n.aT[1], 90000, 110000)) {
                aiTryCast(*a, a, 28785, 0, 100, nowMs);
                if (Entity* g = summonCreature(NPC_CRYPT_GUARD, kCryptGuards[2][0], kCryptGuards[2][1], kCryptGuards[2][2], kCryptGuards[2][3], 0, nowMs)) {
                    n.cryptGuards.push_back(g->guid);
                    if (Entity* t = raidVictim()) sendAt(*g, *t);
                }
            }
        } else if (n.anubOn && group.empty()) n.anubOn = false;
    } else n.anubOn = false;
    for (uint64_t gg : n.cryptGuards) {   // a Crypt Guard: Web, Acid Spit, Cleave, enraged at half health
        Entity* g = entity(gg);
        if (!g || !g->alive() || !g->victim) continue;
        auto& ct = n.cgT[gg];
        Entity* v = entity(g->victim);
        if (due(ct[0], 12000, 12000)) aiTryCast(*g, g, 28991, 0, 100, nowMs);
        if (v && due(ct[1], 5000, 5000)) aiTryCast(*g, v, 28969, 0, 100, nowMs);
        if (v && due(ct[2], 6000, 6000)) aiTryCast(*g, v, 26350, 0, 100, nowMs);
        if (!ct[3] && pctOf(*g) <= 50.0f) { aiTryCast(*g, g, 28747, 0x2u, 100, nowMs); ct[3] = 1; }
    }

    // ---- Grand Widow Faerlina: Poison Bolt Volley, Rain of Fire, an enrage every 60 s
    if (Entity* f = aqBossNear(NPC_FAERLINA, 150.0f); f && engaged(*f)) {
        if (!n.faerOn) { n.faerOn = true; n.fT[0] = nowMs + 8000; n.fT[1] = nowMs + 16000; n.faerEnrage = nowMs + 60000; }
        if (!hasAuraFrom(*f, 28732)) {
            if (due(n.fT[0], 10000, 12000)) aiTryCast(*f, f, 28796, 0, 100, nowMs);
            if (nowMs >= n.faerEnrage) { aiTryCast(*f, f, 28798, 0, 100, nowMs); aiSay(*f, 12857 + (int32_t)rng_.below(3), -1, nullptr); n.faerEnrage = nowMs + 60000; }
        }
        if (due(n.fT[1], 8000, 12000)) if (Entity* t = raidVictim()) aiTryCast(*f, t, 28794, 0, 100, nowMs);
    } else n.faerOn = false;

    // ---- Maexxna: Web Wrap (three to the walls), Web Spray, Poison Shock, Necrotic Poison, spiderlings, enraged at 30 %
    if (Entity* m = aqBossNear(NPC_MAEXXNA, 150.0f); m && engaged(*m)) {
        if (!n.maexOn) {
            n.maexOn = true;
            n.mT[0] = nowMs + 20000; n.mT[1] = nowMs + 40000; n.mT[2] = nowMs + 9000 + rng_.below(2000); n.mT[3] = nowMs + 15000; n.mT[4] = nowMs + 30000;
            n.maexEnraged = false;
        }
        Entity* v = entity(m->victim);
        if (due(n.mT[0], 40000, 40000)) {
            std::vector<Entity*> c;
            for (Entity* x : group) if (x->guid != m->victim && !hasAuraFrom(*x, 28622)) c.push_back(x);
            for (int i = 0; i < 3 && !c.empty(); ++i) {
                const uint32_t k = rng_.below((uint32_t)c.size());
                Entity* x = c[k]; c.erase(c.begin() + k);
                const auto& p = kWebWrapLoc[rng_.below(6)];
                aqMove(*x, p[0], p[1], p[2], 0);
                castSpell(*m, 28622, x->guid, nullptr, nowMs, true, 0);
                x->stunnedUntilMs = nowMs + 60000;
                if (Entity* w = summonCreature(NPC_WEB_WRAP, p[0], p[1], p[2], 0, 57000, nowMs)) {
                    brain(*w, nowMs).combatMovement = false; brain(*w, nowMs).meleeAttack = false;
                    InstanceRun::NaxxTimed t; t.guid = w->guid; t.at64 = x->guid;
                    n.wraps.push_back(t);
                }
            }
        }
        if (v && due(n.mT[1], 40000, 40000)) aiTryCast(*m, v, 29484, 0, 100, nowMs);
        if (v && due(n.mT[2], 9000, 11000)) aiTryCast(*m, v, 28741, 0, 100, nowMs);
        if (v && due(n.mT[3], 5000, 10000)) aiTryCast(*m, v, 28776, 0, 100, nowMs);
        if (due(n.mT[4], 40000, 40000)) aiTryCast(*m, m, 29434, 0x2u, 100, nowMs);
        if (!n.maexEnraged && pctOf(*m) < 30.0f) { aiTryCast(*m, m, 28747, 0x2u, 100, nowMs); n.maexEnraged = true; }
    } else n.maexOn = false;
    for (const auto& w : n.wraps) if (Entity* x = entity(w.at64); x && x->alive()) x->stunnedUntilMs = std::max(x->stunnedUntilMs, nowMs + 500);

    // ---- Noth the Plaguebringer: his curse, blinks, warriors; to the balcony (champions, guardians, constructs) and back
    if (Entity* no = aqBossNear(NPC_NOTH, 150.0f); no && (engaged(*no) || n.nothBalc)) {
        if (!n.nothOn) {
            n.nothOn = true; n.nothPhase = 0; n.nothBalc = false;
            n.nT[0] = nowMs + 8000 + rng_.below(4000); n.nT[1] = nowMs + 30000 + rng_.below(10000); n.nT[2] = nowMs + 10000; n.nT[3] = nowMs + 90000;
            aiSay(*no, 13061 + (int32_t)rng_.below(3), -1, nullptr);
        }
        if (!n.nothBalc) {
            if (Entity* v = entity(no->victim); v && due(n.nT[0], 50000, 60000)) aiTryCast(*no, v, 29213, 0, 100, nowMs);
            if (due(n.nT[1], 30000, 40000)) {
                aiTryCast(*no, no, 29212, 0x2u | 0x4u, 100, nowMs);
                aiTryCast(*no, no, 29208 + rng_.below(4), 0x2u | 0x4u, 100, nowMs);
                aqResetThreat(*no);
            }
            if (due(n.nT[2], 30000, 30000)) {
                aiSay(*no, 13067, -1, nullptr);
                for (uint32_t sp : {29247u, 29248u, 29249u}) aiTryCast(*no, no, sp, 0x2u, 100, nowMs);
            }
            if (nowMs >= n.nT[3]) {   // to the balcony: immune, his adds come
                aiTryCast(*no, no, 29216, 0x2u | 0x4u, 100, nowMs);
                aiTryCast(*no, no, 29230, 0x2u, 100, nowMs);
                no->victim = no->target = 0; no->threatCount = 0;
                brain(*no, nowMs).combatMovement = false; brain(*no, nowMs).meleeAttack = false;
                n.nothBalc = true;
                const uint32_t first = 5000 + rng_.below(2000);
                n.nT[4] = nowMs + first;
                n.nT[5] = nowMs + first + (n.nothPhase == 0 ? 25000 : n.nothPhase == 1 ? 44000 : 57000) + rng_.below(5000);
                n.nT[6] = nowMs + 70000 + 25000 * (uint32_t)n.nothPhase;
            }
        } else {
            auto balcAdds = [&]() {
                aiSay(*no, 13067, -1, nullptr);
                const uint32_t c1 = kNothChampions[rng_.below(4)], c2 = kNothChampions[4 + rng_.below(4)], c3 = kNothChampions[8 + rng_.below(2)];
                uint32_t c4 = kNothChampions[rng_.below(10)];
                for (uint32_t sp : {c1, c2, c3, c4}) aiTryCast(*no, no, sp, 0x2u, 100, nowMs);
                if (n.nothPhase >= 1) { aiTryCast(*no, no, rng_.below(2) ? 29256u : 29268u, 0x2u, 100, nowMs); aiTryCast(*no, no, rng_.below(2) ? 29226u : 29239u, 0x2u, 100, nowMs); }
                if (n.nothPhase >= 2) {
                    const float cs[3][3] = {{2649.0f, -3456.0f, 264.0f}, {2727.0f, -3458.0f, 263.5f}, {2727.0f, -3534.0f, 268.0f}};
                    for (const auto& p : cs) if (Entity* c = summonCreature(16982, p[0], p[1], p[2], 0, 0, nowMs)) if (Entity* t = raidVictim()) sendAt(*c, *t);
                }
            };
            if (n.nT[4] && nowMs >= n.nT[4]) { balcAdds(); n.nT[4] = 0; }
            if (n.nT[5] && nowMs >= n.nT[5]) { balcAdds(); n.nT[5] = 0; }
            if (nowMs >= n.nT[6]) {   // back to the ground, vulnerable 2 s later
                aiTryCast(*no, no, 29231, 0x2u | 0x4u, 100, nowMs);
                removeAurasOf(*no, 29230, nowMs);
                brain(*no, nowMs).combatMovement = true; brain(*no, nowMs).meleeAttack = true;
                aqResetThreat(*no);
                n.nothBalc = false;
                ++n.nothPhase;
                n.nT[0] = nowMs + 2000 + rng_.below(8000); n.nT[1] = nowMs + 2000 + rng_.below(8000); n.nT[2] = nowMs + 2000 + rng_.below(8000);
                n.nT[3] = nowMs + (n.nothPhase == 1 ? 110000 : 180000);
            }
        }
        if (group.empty()) n.nothOn = false;
    } else n.nothOn = false;

    // ---- Heigan the Unclean: Decrepit Fever, the eruptions (the room's four sections in turn), the dance on the platform
    if (Entity* h = aqBossNear(NPC_HEIGAN, 200.0f); h && (engaged(*h) || n.heigDance)) {
        if (!n.heigOn) {
            n.heigOn = true; n.heigDance = false; n.heigPhase = 0;
            n.hT[0] = nowMs + 30000; n.hT[1] = nowMs + 90000; n.hT[2] = nowMs + 15000; n.hT[3] = nowMs + 15000; n.hT[4] = nowMs + 40000; n.hT[5] = 0;
            aiSay(*h, 13041 + (int32_t)rng_.below(3), -1, nullptr);
        }
        auto erupt = [&]() {   // UpdateEruption: every section but the safe one(s) this time
            const int ph = n.heigPhase % 6;
            const float (*sec[4])[3] = {kHeiganFissures0, kHeiganFissures1, kHeiganFissures2, kHeiganFissures3};
            const size_t cnt[4] = {sizeof(kHeiganFissures0) / sizeof(kHeiganFissures0[0]), sizeof(kHeiganFissures1) / sizeof(kHeiganFissures1[0]),
                                   sizeof(kHeiganFissures2) / sizeof(kHeiganFissures2[0]), sizeof(kHeiganFissures3) / sizeof(kHeiganFissures3[0])};
            for (Entity* x : group) {
                int best = -1; float bd = 1e9f;
                for (int s = 0; s < 4; ++s)
                    for (size_t i = 0; i < cnt[s]; ++i) { const float d = std::hypot(sec[s][i][0] - x->x, sec[s][i][1] - x->y); if (d < bd) { bd = d; best = s; } }
                if (best < 0 || bd > 6.0f || best == ph || best == 6 - ph) continue;
                engineDamage(*h, *x, 3500, 29371, 3, nowMs, 0, false);   // Eruption (the fissure under them)
            }
            ++n.heigPhase;
        };
        if (!n.heigDance) {
            if (due(n.hT[0], 20000, 25000)) aiTryCast(*h, h, 29998, 0, 100, nowMs);
            if (nowMs >= n.hT[2]) { erupt(); n.hT[2] = nowMs + 10000; }
            if (nowMs >= n.hT[3]) {   // Mana Burn when a mana user is within 28 yd
                bool mana = false;
                for (Entity* x : group) mana = mana || (x->powerType == 0 && x->maxPower > 0 && dxy(*x, *h) < 28.0f);
                if (mana) { aiTryCast(*h, h, 29310, 0, 100, nowMs); n.hT[3] = nowMs + 3000; } else n.hT[3] = nowMs + 1000;
            }
            auto port = [&]() {   // three (not the tank) to the far corridor
                std::vector<Entity*> c;
                for (Entity* x : group) if (x->guid != h->victim) c.push_back(x);
                for (int i = 0; i < 3 && !c.empty(); ++i) { const uint32_t k = rng_.below((uint32_t)c.size()); aqMove(*c[k], kHeiganPort[0], kHeiganPort[1], kHeiganPort[2], kHeiganPort[3]); c.erase(c.begin() + k); }
            };
            if (n.hT[4] && nowMs >= n.hT[4]) { port(); n.hT[4] = n.hT[5]; n.hT[5] = 0; }
            if (nowMs >= n.hT[1]) {   // the dance: to the platform, Plague Cloud, 45 s
                aiTryCast(*h, h, 30211, 0x2u | 0x4u, 100, nowMs);
                aiTryCast(*h, h, 29350, 0x2u, 100, nowMs);
                aiSay(*h, 13049, -1, nullptr);
                h->victim = h->target = 0; h->threatCount = 0;
                brain(*h, nowMs).combatMovement = false; brain(*h, nowMs).meleeAttack = false;
                n.heigDance = true; n.heigPhase = 0;
                n.hT[1] = nowMs + 45000; n.hT[2] = nowMs + 4000;
            }
        } else {
            if (nowMs >= n.hT[2]) { erupt(); n.hT[2] = nowMs + 3000; }
            if (nowMs >= n.hT[1]) {   // back to the fight
                removeAurasOf(*h, 29350, nowMs);
                brain(*h, nowMs).combatMovement = true; brain(*h, nowMs).meleeAttack = true;
                aqResetThreat(*h);
                n.heigDance = false; n.heigPhase = 0;
                n.hT[0] = nowMs + 5000; n.hT[1] = nowMs + 90000; n.hT[2] = nowMs + 10000; n.hT[3] = nowMs + 10000;
                n.hT[4] = nowMs + 18000; n.hT[5] = nowMs + 48000;
            }
        }
        if (group.empty()) n.heigOn = false;
    } else n.heigOn = false;

    // ---- Loatheb: spores every 13 s, Corrupted Mind, Poisonous Aura, Inevitable Doom, Remove Curse
    if (Entity* l = aqBossNear(NPC_LOATHEB, 150.0f); l && engaged(*l)) {
        if (!n.loaOn) { n.loaOn = true; n.lT[0] = nowMs + 13000; n.lT[1] = nowMs + 5000; n.lT[2] = nowMs + 5000; n.lT[3] = nowMs + 120000; n.lT[4] = nowMs + 5000; n.loaStart = nowMs; n.sporeN = 0; }
        if (nowMs >= n.lT[0]) {
            const auto& p = kSporeLocs[n.sporeN++ % 2];
            if (Entity* s = summonCreature(NPC_SPORE, p[0], p[1], p[2], 0, 0, nowMs)) if (Entity* t = raidVictim()) sendAt(*s, *t);
            n.lT[0] = nowMs + 13000;
        }
        if (due(n.lT[1], 10000, 10000)) aiTryCast(*l, l, 29201, 0, 100, nowMs);
        if (due(n.lT[2], 12000, 12000)) aiTryCast(*l, l, 29865, 0, 100, nowMs);
        if (nowMs >= n.lT[3]) { aiTryCast(*l, l, 29204, 0, 100, nowMs); n.lT[3] = nowMs + (nowMs - n.loaStart > 300000 ? 15000 : 30000); }
        if (due(n.lT[4], 30000, 30000)) aiTryCast(*l, l, 30281, 0x2u, 100, nowMs);
    } else n.loaOn = false;

    // ---- Patchwerk: Hateful Strike every 1.2 s on the healthiest in reach (not the tank), berserk at 7 min, enraged at 5 %
    if (Entity* p = aqBossNear(NPC_PATCHWERK, 150.0f); p && engaged(*p)) {
        if (!n.patchOn) { n.patchOn = true; n.pT[0] = nowMs + 1200; n.pT[1] = nowMs + 420000; n.pT[2] = nowMs + 450000; n.patchEnraged = false; aiSay(*p, 13068 + (int32_t)rng_.below(2), -1, nullptr); }
        if (nowMs >= n.pT[0]) {
            Entity* best = nullptr;
            for (Entity* x : group) if (x->guid != p->victim && inMeleeRange(*p, *x) && (!best || x->hp > best->hp)) best = x;
            if (!best) best = entity(p->victim);
            if (best) aiTryCast(*p, best, 28308, 0x2u, 100, nowMs);
            n.pT[0] = nowMs + 1200;
        }
        if (n.pT[1] && nowMs >= n.pT[1]) { aiTryCast(*p, p, 27680, 0x2u, 100, nowMs); aiSay(*p, 4428, -1, nullptr); n.pT[1] = 0; }
        if (nowMs >= n.pT[2]) { if (Entity* v = entity(p->victim)) aiTryCast(*p, v, 32309, 0, 100, nowMs); n.pT[2] = nowMs + 5000; }
        if (!n.patchEnraged && pctOf(*p) < 5.0f) { aiTryCast(*p, p, 28131, 0x2u, 100, nowMs); aiSay(*p, 2384, -1, nullptr); n.patchEnraged = true; }
    } else n.patchOn = false;

    // ---- Grobbulus: Mutating Injection (it bursts into a cloud), Poison Cloud, Slime Spray (fallout slimes), Slime Stream
    if (Entity* g = aqBossNear(NPC_GROBBULUS, 150.0f); g && engaged(*g)) {
        if (!n.grobOn) { n.grobOn = true; n.gT[0] = nowMs + 12000; n.gT[1] = nowMs + 15000; n.gT[2] = nowMs + 20000 + rng_.below(10000); n.gT[3] = nowMs + 720000; n.gT[4] = nowMs + 5000; }
        if (nowMs >= n.gT[0]) {
            std::vector<Entity*> c;
            for (Entity* x : group) if (!hasAuraFrom(*x, 28169)) c.push_back(x);
            if (!c.empty()) {
                Entity* x = c[rng_.below((uint32_t)c.size())];
                aiTryCast(*g, x, 28169, 0x2u, 100, nowMs);
                InstanceRun::NaxxTimed t; t.at64 = x->guid; t.at = nowMs + 10000;
                n.injected.push_back(t);
            }
            n.gT[0] = nowMs + (pctOf(*g) > 30.0f ? 7000 + rng_.below(6000) : 3000 + rng_.below(4000));
        }
        if (due(n.gT[1], 15000, 15000)) aiTryCast(*g, g, 28240, 0x2u, 100, nowMs);
        if (Entity* v = entity(g->victim); v && due(n.gT[2], 30000, 35000)) {
            aiTryCast(*g, v, 28157, 0, 100, nowMs);
            for (Entity* x : group) if (dxy(*x, *g) < 20.0f) if (Entity* s = summonCreature(NPC_FALLOUT_SLIME, x->x, x->y, x->z, 0, 0, nowMs)) sendAt(*s, *x);
        }
        if (n.gT[3] && nowMs >= n.gT[3]) { aiTryCast(*g, g, 26662, 0x2u, 100, nowMs); n.gT[3] = 0; }
        if (Entity* v = entity(g->victim); v && !inMeleeRange(*g, *v) && nowMs >= n.gT[4]) { aiTryCast(*g, g, 28137, 0x2u, 100, nowMs); n.gT[4] = nowMs + 1500; }
    } else n.grobOn = false;
    for (size_t i = 0; i < n.injected.size();) {   // the injection's end: Mutagen Explosion, a poison cloud where they stand
        if (nowMs < n.injected[i].at) { ++i; continue; }
        if (Entity* x = entity(n.injected[i].at64); x && x->alive()) {
            if (Entity* g = aqBossNear(NPC_GROBBULUS, 300.0f)) aiTryCast(*g, x, 28206, 0x2u | 0x4u, 100, nowMs);
            if (Entity* c = summonCreature(NPC_GROB_CLOUD, x->x, x->y, x->z, 0, 75000, nowMs)) { c->unitFlags |= FLAG_NOT_SELECTABLE; brain(*c, nowMs).combatMovement = false; }
        }
        n.injected.erase(n.injected.begin() + (long)i);
    }

    // ---- Gluth: Mortal Wound, Decimate (all to 5 %), Frenzy, Terrifying Roar, zombies to eat, berserk
    if (Entity* gl = aqBossNear(NPC_GLUTH, 150.0f); gl && engaged(*gl)) {
        if (!n.gluthOn) { n.gluthOn = true; n.uT[0] = nowMs + 10000; n.uT[1] = nowMs + 105000; n.uT[2] = nowMs + 10000; n.uT[3] = nowMs + 6000; n.uT[4] = nowMs + 330000; n.uT[5] = nowMs + 20000; n.uT[6] = nowMs + 3000; }
        if (Entity* v = entity(gl->victim); v && due(n.uT[0], 10000, 10000)) aiTryCast(*gl, v, 25646, 0, 100, nowMs);
        if (due(n.uT[1], 105000, 105000)) {
            aiTryCast(*gl, gl, 28374, 0x2u, 100, nowMs);
            auto toFive = [&](Entity& x) {
                const int32_t five = (int32_t)(x.maxHp / 20);
                if (x.hp > five) { x.hp = five; emit(SimEvent::UnitField, x.guid, 0, UF_HEALTH, x.hp, 0, 0); }
            };
            for (Entity* x : group) toFive(*x);
            for (uint64_t z : n.zombies) if (Entity* ze = entity(z); ze && ze->alive()) { toFive(*ze); ze->victim = ze->target = gl->guid; ze->faction = 35; }
        }
        if (due(n.uT[2], 10000, 10000)) aiTryCast(*gl, gl, 28371, 0, 100, nowMs);
        if (nowMs >= n.uT[3]) {
            const auto& p = kZombieLocs[rng_.below(3)];
            if (Entity* z = summonCreature(NPC_ZOMBIE_CHOW, p[0] + (float)rng_.below(14) - 7.0f, p[1] + (float)rng_.below(14) - 7.0f, p[2], 0, 300000, nowMs)) {
                n.zombies.push_back(z->guid);
                if (Entity* t = raidVictim()) sendAt(*z, *t);
            }
            n.uT[3] = nowMs + 6000;
        }
        if (n.uT[4] && nowMs >= n.uT[4]) { aiTryCast(*gl, gl, 26662, 0x2u, 100, nowMs); n.uT[4] = 0; }
        if (due(n.uT[5], 20000, 20000)) aiTryCast(*gl, gl, 29685, 0, 100, nowMs);
        if (nowMs >= n.uT[6]) {   // DoSearchZombieChow: those within 15 yd are eaten, 5 % each
            for (uint64_t z : n.zombies)
                if (Entity* ze = entity(z); ze && ze->alive() && dxy(*ze, *gl) < 15.0f) {
                    applyDamage(*gl, *ze, ze->hp + 1, 0, 0, nowMs);
                    gl->hp = std::min<int32_t>((int32_t)gl->maxHp, gl->hp + (int32_t)(gl->maxHp / 20));
                    emit(SimEvent::UnitField, gl->guid, 0, UF_HEALTH, gl->hp, 0, 0);
                }
            for (uint64_t z : n.zombies)   // the decimated walk to him
                if (Entity* ze = entity(z); ze && ze->alive() && ze->faction == 35) moveToward(*ze, gl->x, gl->y, nowMs, 2.0f);
            n.uT[6] = nowMs + 3000;
        }
        for (uint64_t z : n.zombies) if (Entity* ze = entity(z); ze && ze->alive() && ze->faction == 35 && dxy(*ze, *gl) > 2.0f) moveToward(*ze, gl->x, gl->y, nowMs, 2.0f);
    } else if (n.gluthOn && group.empty()) { n.gluthOn = false; for (uint64_t z : n.zombies) if (Entity* ze = entity(z)) ze->despawnMs = nowMs + 1; n.zombies.clear(); }

    // ---- Thaddius: Stalagg and Feugen first (both within 5 s), then Thaddius - Polarity Shift, Chain Lightning, Ball Lightning
    if (Entity* th = aqBossNear(NPC_THADDIUS, 200.0f)) {
        if (n.thadPhase == 0) {   // asleep: unreachable, his two at their platforms
            th->unitFlags |= FLAG_NOT_SELECTABLE | FLAG_PASSIVE;
            emit(SimEvent::UnitField, th->guid, 0, UF_FLAGS, (int32_t)th->unitFlags, 0, 0);
            brain(*th, nowMs).combatMovement = false; brain(*th, nowMs).meleeAttack = false;
            th->victim = 0;
            if (!entity(n.stalagg)) if (Entity* s = summonCreature(NPC_STALAGG, kThadAdds[0][0], kThadAdds[0][1], kThadAdds[0][2], kThadAdds[0][3], 0, nowMs)) n.stalagg = s->guid;
            if (!entity(n.feugen)) if (Entity* f = summonCreature(NPC_FEUGEN, kThadAdds[1][0], kThadAdds[1][1], kThadAdds[1][2], kThadAdds[1][3], 0, nowMs)) n.feugen = f->guid;
            n.thadPhase = 1;
        }
        Entity* st = entity(n.stalagg);
        Entity* fe = entity(n.feugen);
        if (n.thadPhase == 1) {
            for (Entity* a : {st, fe}) {
                if (!a || !a->alive() || !a->victim) continue;
                auto& t = a == st ? n.stT : n.feT;
                if (due(t[0], 15000, 20000)) aiTryCast(*a, a, 28125, 0, 100, nowMs);
                if (a == st && due(t[1], 25000, 30000)) aiTryCast(*a, a, 28134, 0, 100, nowMs);
                if (a == fe && due(t[1], 6000, 6000)) aiTryCast(*a, a, 28135, 0, 100, nowMs);
            }
            if (st && fe && st->alive() && fe->alive() && (st->victim || fe->victim)) {   // they come together
                if (!st->victim) if (Entity* t = raidVictim()) sendAt(*st, *t);
                if (!fe->victim) if (Entity* t = raidVictim()) sendAt(*fe, *t);
            }
            if (n.reviveWho && nowMs >= n.addDiedAt + 5000) {   // only one died: back on its feet
                if (Entity* r = entity(n.reviveWho); r && !r->alive()) {
                    const bool isSt = r->entry == NPC_STALAGG;
                    const auto& p = kThadAdds[isSt ? 0 : 1];
                    r->despawnMs = nowMs + 1;
                    if (Entity* nw = summonCreature(r->entry, p[0], p[1], p[2], p[3], 0, nowMs)) {
                        (isSt ? n.stalagg : n.feugen) = nw->guid;
                        if (Entity* t = raidVictim()) sendAt(*nw, *t);
                    }
                }
                n.reviveWho = 0;
            }
            if (group.empty()) {   // a wipe: the two again
                for (Entity* a : {st, fe}) if (a) a->despawnMs = nowMs + 1;
                n.stalagg = n.feugen = 0; n.thadPhase = 0; n.reviveWho = 0;
            }
        } else if (n.thadPhase == 2 && nowMs >= n.thadT[0]) {   // the coils overload: Thaddius wakes
            th->unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_PASSIVE);
            emit(SimEvent::UnitField, th->guid, 0, UF_FLAGS, (int32_t)th->unitFlags, 0, 0);
            brain(*th, nowMs).combatMovement = true; brain(*th, nowMs).meleeAttack = true;
            aiSay(*th, 13086 + (int32_t)rng_.below(3), -1, nullptr);
            if (Entity* t = raidVictim()) sendAt(*th, *t);
            n.thadPhase = 3;
            n.thadT[1] = nowMs + 10000; n.thadT[2] = nowMs + 5000 + rng_.below(2000); n.thadT[3] = nowMs + 300000; n.thadT[4] = 0; n.thadT[5] = nowMs + 5000;
        } else if (n.thadPhase == 3 && th->alive()) {
            if (nowMs >= n.thadT[1]) {   // Polarity Shift: each a charge, 3 s later
                aiTryCast(*th, th, 28089, 0x1u, 100, nowMs);
                aiSay(*th, 13090, -1, nullptr);
                n.thadT[4] = nowMs + 3000;
                n.thadT[1] = nowMs + 30000;
            }
            if (n.thadT[4] && nowMs >= n.thadT[4]) {
                n.charges.clear();
                for (Entity* x : group) {
                    const bool pos = rng_.below(2) != 0;
                    removeAurasOf(*x, 28059, nowMs); removeAurasOf(*x, 28084, nowMs); removeAurasOf(*x, 29659, nowMs); removeAurasOf(*x, 29660, nowMs);
                    castSpell(*x, pos ? 28059 : 28084, x->guid, nullptr, nowMs, true, 0);
                    n.charges[x->guid] = pos ? 1 : 2;
                }
                n.thadT[4] = 0;
            }
            if (nowMs >= n.thadT[5]) {   // the charges: an opposite one near hurts both, the same one near helps
                for (Entity* x : group) {
                    auto cx = n.charges.find(x->guid);
                    if (cx == n.charges.end()) continue;
                    bool same = false;
                    for (Entity* y : group) {
                        if (y == x || dxy(*x, *y) > 13.0f) continue;
                        auto cy = n.charges.find(y->guid);
                        if (cy == n.charges.end()) continue;
                        if (cy->second != cx->second) applyDamage(*th, *x, 2000, cx->second == 1 ? 28062 : 28085, 3, nowMs);
                        else same = true;
                    }
                    const uint32_t amp = cx->second == 1 ? 29659 : 29660;
                    if (same && !hasAuraFrom(*x, amp)) castSpell(*x, amp, x->guid, nullptr, nowMs, true, 0);
                    if (!same) removeAurasOf(*x, amp, nowMs);
                }
                n.thadT[5] = nowMs + 5000;
            }
            if (nowMs >= n.thadT[2]) { if (Entity* t = raidVictim()) aiTryCast(*th, t, 28167, 0, 100, nowMs); n.thadT[2] = nowMs + 5000 + rng_.below(2000); }
            if (n.thadT[3] && nowMs >= n.thadT[3]) { aiTryCast(*th, th, 27680, 0x2u, 100, nowMs); n.thadT[3] = 0; }
            if (Entity* v = entity(th->victim); v && !inMeleeRange(*th, *v)) aiTryCast(*th, v, 28299, 0, 100, nowMs);
            if (group.empty()) { n.thadPhase = 0; n.charges.clear(); }
        }
    }
}

}  // namespace offline
}  // namespace w3n
