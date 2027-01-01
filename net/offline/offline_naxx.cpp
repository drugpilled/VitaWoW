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
constexpr uint32_t NPC_EYE_STALK = 16236;   // remainders 54 (boss_loatheb WhackAStalk; the name carries the template into the bundle pack)
// eyeStalkPossitions (naxxramas.h): the twenty spots round Heigan's room
constexpr float kEyeStalks[20][4] = {{2761.28f,-3765.37f,275.08f,1.24f},{2770.17f,-3782.11f,275.08f,1.33f},{2798.11f,-3788.94f,275.08f,2.35f},
    {2797.91f,-3776.86f,275.08f,2.25f},{2792.06f,-3762.52f,275.08f,2.9f},{2789.87f,-3752.15f,275.08f,2.74f},{2804.21f,-3757.96f,275.08f,3.9f},
    {2821.16f,-3759.75f,275.08f,4.47f},{2834.64f,-3751.23f,275.08f,4.27f},{2843.54f,-3768.08f,275.08f,3.06f},{2862.4f,-3758.3f,275.08f,4.8f},
    {2877.8f,-3762.46f,275.08f,4.8f},{2894.11f,-3757.89f,275.08f,4.56f},{2895.25f,-3779.5f,275.08f,2.4f},{2881.59f,-3782.22f,275.08f,2.79f},
    {2867.2f,-3778.21f,275.08f,3.01f},{2851.39f,-3776.54f,275.08f,2.69f},{2846.16f,-3789.13f,275.08f,1.79f},{2830.09f,-3776.49f,275.08f,0.94f},
    {2813.34f,-3780.97f,275.08f,1.84f}};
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
// the Military Quarter and the Frostwyrm Lair
constexpr uint32_t NPC_RAZUVIOUS = 16061, NPC_UNDERSTUDY = 16803, NPC_GOTHIK = 16060, NPC_UNREL_TRAINEE = 16124, NPC_UNREL_DK = 16125,
                   NPC_UNREL_RIDER = 16126, NPC_SPECT_TRAINEE = 16127, NPC_SPECT_DK = 16148, NPC_SPECT_RIDER = 16150, NPC_SPECT_HORSE = 16149,
                   NPC_MOGRAINE = 16062, NPC_ZELIEK = 16063, NPC_THANE = 16064, NPC_BLAUMEUX = 16065, NPC_VOID_ZONE = 16697,
                   NPC_SAPPHIRON = 15989, NPC_SAPPH_BLIZZARD = 16474, NPC_WING_BUFFET = 17025, NPC_KELTHUZAD = 15990, NPC_KT_SOLDIER = 16427,
                   NPC_KT_ABOM = 16428, NPC_KT_WEAVER = 16429, NPC_KT_GUARDIAN = 16441;
constexpr float kUnderstudies[4][4] = {{2757.48f, -3111.52f, 267.768f, 3.92699f}, {2762.05f, -3084.47f, 267.768f, 2.1293f},
                                       {2778.91f, -3114.14f, 267.768f, 5.28835f}, {2781.87f, -3088.19f, 267.768f, 0.907571f}};
constexpr float kGothGateY = -3360.78f;
constexpr float kGothLive[4][3] = {{2669.58f, -3428.86f, 268.646f}, {2714.56f, -3430.61f, 268.646f}, {2692.21f, -3428.78f, 268.646f}, {2692.16f, -3430.75f, 268.646f}};
constexpr float kGothDead[5][3] = {{2725.82f, -3309.57f, 267.769f}, {2700.27f, -3322.35f, 267.768f}, {2683.89f, -3304.21f, 267.768f},
                                   {2733.46f, -3349.39f, 267.768f}, {2664.87f, -3340.75f, 267.767f}};
// Gothik's waves (boss_gothik auiSummonData: who, and the wait after)
constexpr uint32_t kGothWaves[18][4] = {{16124, 0, 0, 20000}, {16124, 0, 0, 20000}, {16124, 0, 0, 10000}, {16125, 0, 0, 10000}, {16124, 0, 0, 15000},
                                        {16125, 0, 0, 5000}, {16124, 0, 0, 20000}, {16125, 16124, 0, 10000}, {16126, 0, 0, 10000}, {16124, 0, 0, 5000},
                                        {16125, 0, 0, 15000}, {16124, 16126, 0, 10000}, {16125, 0, 0, 10000}, {16124, 0, 0, 10000}, {16126, 0, 0, 5000},
                                        {16125, 0, 0, 5000}, {16124, 0, 0, 20000}, {16126, 16125, 16124, 50000}};
constexpr float kSapphLift[3] = {3521.300f, -5237.560f, 138.261f};
constexpr float kKtAlcoves[7][2] = {{3768.40f, -5072.00f}, {3729.30f, -5044.10f}, {3683.00f, -5054.05f}, {3654.15f, -5093.48f},
                                    {3664.55f, -5140.50f}, {3704.00f, -5170.00f}, {3751.95f, -5158.90f}};
constexpr float kKtAlcoveZ = 143.5f;
constexpr float kKtWindows[4][2] = {{3760.57f, -5173.93f}, {3700.14f, -5185.68f}, {3732.62f, -5027.67f}, {3783.36f, -5062.35f}};
constexpr uint32_t kKtAboms[14] = {44000, 72000, 100000, 130000, 153000, 176000, 193000, 212000, 232000, 252000, 268000, 285000, 300000, 318000};
constexpr uint32_t kKtWeavers[14] = {44000, 68000, 97000, 130000, 155000, 170000, 190000, 213000, 235000, 256000, 271000, 285000, 294000, 300000};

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
    if (e.entry == NPC_SAPPHIRON && e.summoned) {   // summoned boss: scripted lockout like Ouro/Razorgore
        instanceDone_[inst_.map].push_back(NPC_SAPPHIRON);
        scriptedBossDied_.push_back(NPC_SAPPHIRON);
    }
    // a Naxxramas Worshipper dying by Faerlina: Widow's Embrace (her enrage gone, 30 s before the next)
    if (e.entry == NPC_WORSHIPPER)
        if (Entity* f = aqBossNear(NPC_FAERLINA, 200.0f); f && dxy(e, *f) < 15.0f) {
            castSpell(e.alive() ? e : *f, 28732, f->guid, nullptr, nowMs, true, 0);
            removeAurasOf(*f, 28798, nowMs);
            n.faerEnrage = std::max(n.faerEnrage, nowMs + 30000);
        }
    // a dead Crypt Guard: no scarabs yet - its corpse waits for Anub'Rekhan's Corpse Explosion timer (tickNaxx;
    // boss_anubrekhan SummonedCreatureJustDied only records the corpse, ExplodeOneDeadCryptGuard does the rest)
    // a Maexxna web wrap killed: its victim free
    if (e.entry == NPC_WEB_WRAP)
        for (size_t i = 0; i < n.wraps.size(); ++i)
            if (n.wraps[i].guid == e.guid) {
                if (Entity* v = entity(n.wraps[i].at64)) { removeAurasOf(*v, 28622, nowMs); v->stunnedUntilMs = 0; }
                n.wraps.erase(n.wraps.begin() + (long)i);
                break;
            }
    // remainders 54: an eye stalk killed (not submerged) waits 1-5 s + 20 s extra (SummonedCreatureJustDied)
    if (e.entry == NPC_EYE_STALK)
        for (auto& st : n.stalks) if (st.guid == e.guid && st.state == 1) {
            st.state = 0; st.guid = 0; st.idx = -1; st.at = nowMs + 21000 + rng_.below(4001);
        }
    // a Loatheb spore: Fungal Bloom on those near it
    if (e.entry == NPC_SPORE)
        for (Entity* m : naxxGroup()) if (dxy(*m, e) < 8.0f) castSpell(*m, 29232, m->guid, nullptr, nowMs, true, 0);
    // Gothik's living dead: their spirits rise on the dead side
    if (e.entry == 16124 || e.entry == 16125 || e.entry == 16126) {
        const uint32_t sp = e.entry == 16124 ? 16127 : e.entry == 16125 ? 16148 : 16150;
        const auto& p = kGothDead[rng_.below(5)];
        if (Entity* s = summonCreature(sp, p[0], p[1], p[2], 0, 0, nowMs)) { n.gothAdds.push_back(s->guid); if (Entity* t = raidVictim()) sendAt(*s, *t); }
        if (e.entry == 16126) if (Entity* hs = summonCreature(16149, p[0] + 2.0f, p[1], p[2], 0, 0, nowMs)) { n.gothAdds.push_back(hs->guid); if (Entity* t = raidVictim()) sendAt(*hs, *t); }
    }
    // a Horseman dies: his spirit (the mark goes on)
    if (e.entry >= 16062 && e.entry <= 16065) {
        const uint32_t spirit = e.entry == 16062 ? 16775 : e.entry == 16063 ? 16777 : e.entry == 16064 ? 16778 : 16776;
        if (Entity* s = summonCreature(spirit, e.x, e.y, e.z, e.o, 0, nowMs)) { s->unitFlags |= FLAG_NOT_SELECTABLE | FLAG_PASSIVE; brain(*s, nowMs).combatMovement = false; brain(*s, nowMs).meleeAttack = false; }
        const int32_t death[4] = {13054, 13098, 13035, 13011};
        aiSay(e, death[e.entry - 16062], -1, nullptr);
        int dead = 0;   // the four down: the Four Horsemen Chest (GO_CHEST_HORSEMEN_NORM, respawned at DONE)
        for (uint32_t h : {16062u, 16063u, 16064u, 16065u}) {
            bool d = false;
            for (const Entity& o : pool_) if (o.used && o.objType == 3 && o.entry == h && !o.summoned && o.dead) d = true;
            dead += d || scriptedBossLocked(h) ? 1 : 0;
        }
        if (dead >= 4) {
            const GoSpawn* cs = nullptr;
            for (const GoSpawn& g : data_->goSpawns) if (g.entry == 181366) cs = &g;
            if (cs) summonObject(181366, cs->x, cs->y, cs->z, cs->o, 3600000, nowMs);
        }
    }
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
                // a previous attempt's corpses are gone before the pull (JustReachedHome despawns them), so the
                // Corpse Explosion timer below can only pick a guard killed this attempt
                for (uint64_t gg : n.cryptGuards) if (Entity* g = entity(gg); g && !g->alive()) g->despawnMs = nowMs + 1;
                n.cryptGuards.erase(std::remove_if(n.cryptGuards.begin(), n.cryptGuards.end(),
                                                   [&](uint64_t gg) { Entity* g = entity(gg); return !g || !g->alive(); }),
                                    n.cryptGuards.end());
                for (int i = 0; i < 2; ++i)
                    if (Entity* g = summonCreature(NPC_CRYPT_GUARD, kCryptGuards[i][0], kCryptGuards[i][1], kCryptGuards[i][2], kCryptGuards[i][3], 0, nowMs)) {
                        n.cryptGuards.push_back(g->guid);
                        if (Entity* t = raidVictim()) sendAt(*g, *t);
                    }
                n.aT[0] = nowMs + 12000 + rng_.below(6000); n.aT[1] = nowMs + 80000 + rng_.below(40000);
                n.cgT[a->guid][0] = nowMs + 20000 + rng_.below(60001);   // Corpse Explosion (boss_anubrekhan Reset: urand(20000, 80000); kept in cgT under his own guid, no guard shares it)
            }
            // Impale (boss_anubrekhan): the timer pauses while Locust Swarm is up or he is mid-cast, and only
            // rearms once a target is picked (upstream picks at random from the threat list, tank included;
            // naxxNotTank already keeps it off his current target, which stays)
            if (!hasAuraFrom(*a, 28785) && !busyCasting(*a) && n.aT[0] && nowMs >= n.aT[0])
                if (Entity* t = naxxNotTank(*a)) { n.aT[0] = nowMs + 12000 + rng_.below(6001); aiTryCast(*a, t, 28783, 0, 100, nowMs); }
            // Locust Swarm: the timer and the extra Crypt Guard only happen on a successful cast (CAST_OK);
            // a failed cast leaves the timer expired to retry, no free guard
            if (n.aT[1] && nowMs >= n.aT[1] && aiTryCast(*a, a, 28785, 0, 100, nowMs) == 0) {
                n.aT[1] = nowMs + 90000 + rng_.below(20001);
                if (Entity* g = summonCreature(NPC_CRYPT_GUARD, kCryptGuards[2][0], kCryptGuards[2][1], kCryptGuards[2][2], kCryptGuards[2][3], 0, nowMs)) {
                    n.cryptGuards.push_back(g->guid);
                    if (Entity* t = raidVictim()) sendAt(*g, *t);
                }
            }
            // Corpse Explosion (ExplodeOneDeadCryptGuard): one dead guard bursts into 10 Corpse Scarabs and is
            // gone; no corpse waiting, the timer retries in 10-20 s instead of the full 20-80 s
            if (uint32_t& corpseAt = n.cgT[a->guid][0]; corpseAt && nowMs >= corpseAt) {
                std::vector<Entity*> dead;
                for (uint64_t gg : n.cryptGuards) if (Entity* g = entity(gg); g && !g->alive()) dead.push_back(g);
                if (dead.empty()) corpseAt = nowMs + 10000 + rng_.below(10001);
                else {
                    Entity* cg = dead[rng_.below((uint32_t)dead.size())];
                    for (int i = 0; i < 10; ++i)
                        if (Entity* s = summonCreature(NPC_CORPSE_SCARAB, cg->x + (float)(i % 5 - 2), cg->y + (float)(i / 5), cg->z, 0, 0, nowMs))
                            if (Entity* t = raidVictim()) { sendAt(*s, *t); addThreat(*s, t->guid, 5000); }   // (they stick to their target)
                    cg->despawnMs = nowMs + 250;
                    n.cryptGuards.erase(std::remove(n.cryptGuards.begin(), n.cryptGuards.end(), cg->guid), n.cryptGuards.end());
                    corpseAt = nowMs + 20000 + rng_.below(60001);
                }
            }
        } else if (n.anubOn && group.empty()) n.anubOn = false;
    } else n.anubOn = false;
    for (uint64_t gg : n.cryptGuards) {   // a Crypt Guard: Web, Acid Spit, Cleave, enraged at half health
        Entity* g = entity(gg);
        if (!g || !g->alive()) continue;
        // remainders 52: the extracted generic list carried the same four spells, so each
        // double-cast beside the hand timers below; strip them (HANDPORTED_CASTS mob_cryptguards
        // for the bundle rebuild, this fixes the shipped pack too)
        for (uint32_t sp : {28991u, 28969u, 26350u, 28747u}) kdStripExtracted(*g, sp, nowMs);
        if (!g->victim) continue;
        auto& ct = n.cgT[gg];
        Entity* v = entity(g->victim);
        // mob_cryptguards: each timer rearms only on CAST_OK, and a landed Web resets the guard's threat
        if (!ct[0]) ct[0] = nowMs + 12000;
        else if (nowMs >= ct[0] && aiTryCast(*g, g, 28991, 0, 100, nowMs) == 0) { ct[0] = nowMs + 12000; aqResetThreat(*g); }
        if (!ct[1]) ct[1] = nowMs + 5000;
        else if (v && nowMs >= ct[1] && aiTryCast(*g, v, 28969, 0, 100, nowMs) == 0) ct[1] = nowMs + 5000;
        if (!ct[2]) ct[2] = nowMs + 6000;
        else if (v && nowMs >= ct[2] && aiTryCast(*g, v, 26350, 0, 100, nowMs) == 0) ct[2] = nowMs + 6000;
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
                // boss_noth Summon4Champions: one from each alcove group, the fourth from the
                // seven locations left - the old pick drew the fourth from all ten, so two
                // champions could pour out of the same alcove (upstream's inclusive urand can
                // also re-pick the first champion; its own comment says the remaining seven)
                const uint32_t c1 = kNothChampions[rng_.below(4)], c2 = kNothChampions[4 + rng_.below(4)], c3 = kNothChampions[8 + rng_.below(2)];
                uint32_t left[7]; int ln = 0;
                for (uint32_t sp : kNothChampions) if (sp != c1 && sp != c2 && sp != c3) left[ln++] = sp;
                const uint32_t c4 = left[rng_.below(7)];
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
            n.heigOn = true; n.heigDance = false; n.heigPhase = 0; n.heigPorted.clear();
            h->keepFar = true;   // (the port sends three of the raid to the far corridor: the boss must not leave the pool with nobody near)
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
            auto port = [&]() {   // three (not the tank) to the far corridor, nobody twice in one rotation (portedPlayersThisPhase)
                std::vector<Entity*> c;
                for (Entity* x : group)
                    if (x->guid != h->victim && std::find(n.heigPorted.begin(), n.heigPorted.end(), x->guid) == n.heigPorted.end()) c.push_back(x);
                for (int i = 0; i < 3 && !c.empty(); ++i) {
                    const uint32_t k = rng_.below((uint32_t)c.size());
                    n.heigPorted.push_back(c[k]->guid);
                    aqMove(*c[k], kHeiganPort[0], kHeiganPort[1], kHeiganPort[2], kHeiganPort[3]);
                    c.erase(c.begin() + k);
                }
            };
            if (n.hT[4] && nowMs >= n.hT[4]) { port(); n.hT[4] = n.hT[5]; n.hT[5] = 0; }
            if (nowMs >= n.hT[1]) {   // the dance: to the platform, Plague Cloud, 45 s
                aiTryCast(*h, h, 30211, 0x2u | 0x4u, 100, nowMs);
                aiTryCast(*h, h, 29350, 0x2u, 100, nowMs);
                aiSay(*h, 13049, -1, nullptr);
                h->victim = h->target = 0; h->threatCount = 0;
                brain(*h, nowMs).combatMovement = false; brain(*h, nowMs).meleeAttack = false;
                n.heigDance = true; n.heigPhase = 0; n.heigPorted.clear();   // EventStartDance: a fresh rotation after the dance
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
        if (group.empty()) { n.heigOn = false; h->keepFar = false; }
    } else {
        n.heigOn = false;
        if (Entity* hb = aqBossNear(NPC_HEIGAN, 200.0f)) hb->keepFar = false;
    }

    // ---- Remainders 54: Loatheb's eye stalks (boss_loatheb WhackAStalk + mob_eyeStalk). Six slots
    // cycle through the twenty spots whether or not Loatheb is engaged: a stalk rises after
    // 0-10 s at first, stands 15-20 s rooted and Mind Flaying (29407) whoever comes within
    // 19 yd (not in its first 3 s), then submerges (26234) and the slot cools 1-5 s; killed,
    // it waits 20 s more. No stalks ever rose before. The template is absent from the shipped
    // pack, so this is inert until the bundle rebuild carries NPC_EYE_STALK.
    if (Entity* l = aqBossNear(NPC_LOATHEB, 400.0f); l && l->alive()) {
        if (!n.stalksInit) {
            n.stalksInit = true;
            for (auto& st : n.stalks) { st.state = 0; st.guid = 0; st.idx = -1; st.at = nowMs + rng_.below(10001); }
        }
        for (auto& st : n.stalks) {
            if (st.state == 0 && nowMs >= st.at) {
                bool used[20] = {};
                for (auto& o : n.stalks) if (o.state == 1 && o.idx >= 0) used[o.idx] = true;
                int free_[20], nf = 0;
                for (int i = 0; i < 20; ++i) if (!used[i]) free_[nf++] = i;
                if (!nf) { st.at = nowMs + 1000; continue; }
                const int idx = free_[rng_.below((uint32_t)nf)];
                const auto& pos = kEyeStalks[idx];
                if (Entity* e = summonCreature(NPC_EYE_STALK, pos[0], pos[1], pos[2], pos[3], 0, nowMs)) {
                    st.state = 1; st.guid = e->guid; st.idx = idx; st.born = nowMs;
                    st.at = nowMs + 15000 + rng_.below(5001);
                    brain(*e, nowMs).combatMovement = false;
                    brain(*e, nowMs).noCallAssist = true;
                } else st.at = nowMs + 5000;   // template not in this pack yet (bundle rebuild)
            } else if (st.state == 1) {
                Entity* e = entity(st.guid);
                if (!e || !e->alive()) {   // gone some other way: cool as a submerge
                    if (st.guid) { st.state = 0; st.guid = 0; st.idx = -1; st.at = nowMs + 1000 + rng_.below(4001); }
                    continue;
                }
                brain(*e, nowMs).combatMovement = false;
                brain(*e, nowMs).noCallAssist = true;
                if (!e->victim && nowMs - st.born >= 3000)   // mob_eyeStalk MoveInLineOfSight: 19 yd
                    for (Entity* m : naxxGroup()) if (m->alive() && dxy(*m, *e) < 19.0f) { sendAt(*e, *m); break; }
                if (e->victim) {
                    Entity* v = entity(e->victim);
                    if (v && v->alive() && dxy(*v, *e) < 35.0f && data_ && data_->spellInfo(29407))
                        aiTryCast(*e, v, 29407, 0, 100, nowMs);   // Mind Flay
                }
                if (nowMs >= st.at && !spellState(*e).channelSpell && !spellState(*e).castSpell) {
                    if (data_ && data_->spellInfo(26234)) aiTryCast(*e, e, 26234, 0x2u, 100, nowMs);   // submerge
                    e->victim = e->target = 0; e->threatCount = 0;
                    e->despawnMs = nowMs + 1100;
                    st.state = 0; st.guid = 0; st.idx = -1; st.at = nowMs + 1000 + rng_.below(4001);
                }
            }
        }
    }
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
            n.thadT[1] = nowMs + 10000; n.thadT[2] = nowMs + 5000 + rng_.below(2000); n.thadT[3] = nowMs + 300000; n.thadT[4] = 0; n.thadT[5] = nowMs + 5000; n.thadT[6] = 0;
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
            if (Entity* v = entity(th->victim)) {   // ball lightning (m_uiBallLightningTimer): 1 s of grace out of melee
                if (inMeleeRange(*th, *v)) n.thadT[6] = 0;   // reach him and the grace starts over
                else if (!n.thadT[6]) n.thadT[6] = nowMs + 1000;
                else if (nowMs >= n.thadT[6] && aiTryCast(*th, v, 28299, 0, 100, nowMs) == 0) n.thadT[6] = nowMs + 1500;
            }
            if (group.empty()) { n.thadPhase = 0; n.charges.clear(); }
        }
    }
    tickNaxxTrash(nowMs);
    tickNaxx2(nowMs);
}

// ---------------------------------------------------------------- parity r2/r5: the small scripts of the wings
// instance_naxxramas.cpp / boss_loatheb.cpp / boss_kelthuzad.cpp trash AIs: mob_rottingMaggotAI (Rotting / Diseased Maggot),
// mob_shadow_fissureAI, mob_spiritOfNaxxramasAI (the portal; its Shadow Bolt Volley is the pack's spell list),
// mob_naxxramasPlagueSlimeAI, mob_dark_touched_warriorAI, mob_naxxramasGarboyleAI (Stoneskin / Plagued Gargoyle),
// mob_toxic_tunnelAI (the Toxic Tunnel)
void World::tickNaxxTrash(uint32_t nowMs) {
    constexpr uint32_t NPC_ROT_MAGGOT = 16057, NPC_DIS_MAGGOT = 16056, NPC_FISSURE = 16129, NPC_SPIRIT = 16449, NPC_SHADE = 16164,
                       NPC_PORTAL = 16420, NPC_DT_WARRIOR = 16156, NPC_STEED = 16067, NPC_GARGOYLE = 16168, NPC_PLAGUED_GARGOYLE = 16446,
                       NPC_TOXIC_TUNNEL = 16400;
    constexpr uint32_t SPELL_RETCHING_PLAGUE = 30079, SPELL_VOID_BLAST = 27812, SPELL_PORTAL_OF_SHADOWS = 28384, SPELL_STEALTH_DETECT = 18950,
                       SPELL_PORTAL_VISUAL = 28383, SPELL_STONEFORM = 29153, SPELL_STONESKIN = 28995, SPELL_ACID_VOLLEY = 29325,
                       SPELL_TOXIC_AURA = 28370;
    auto& n = inst_.naxx;
    for (Entity& o : pool_) {
        if (!o.used || o.objType != 3 || o.petOwner) continue;
        if (o.entry != 16056 && o.entry != 16057 && o.entry != 16129 && o.entry != 16449 && o.entry != 16164 && o.entry != 16243 &&
            o.entry != 16783 && o.entry != 16784 && o.entry != 16785 && o.entry != 16156 && o.entry != NPC_GARGOYLE &&
            o.entry != NPC_PLAGUED_GARGOYLE && o.entry != NPC_TOXIC_TUNNEL) continue;
        // (a creature's own tick makes its brain, whose spell timers roll random numbers: waiting for it here keeps the
        // boss fights' random stream where it was)
        Brain* bp = nullptr;
        if (auto bi = brains_.find(o.guid); bi != brains_.end() && bi->second.init) bp = &bi->second;
        if (!bp) continue;
        switch (o.entry) {
            case NPC_ROT_MAGGOT: case NPC_DIS_MAGGOT: {
                if (!o.alive()) break;
                // MoveInLineOfSight: only within 1.5 yd; SetNoCallAssistance(true) in the constructor and on every aggro
                o.aggroOverride = 1.5f;
                Brain& b = *bp;
                b.noCallAssist = true;
                if (!b.inCombat || !o.victim) break;
                if (o.entry == NPC_DIS_MAGGOT && !hasAuraFrom(o, SPELL_RETCHING_PLAGUE))
                    castSpell(o, SPELL_RETCHING_PLAGUE, o.guid, nullptr, nowMs, true, 0);
                // GetDistance(aggroPossition) > 40 yd: EnterEvadeMode (the aggro position is where the fight began)
                if (std::sqrt((o.x - b.startX) * (o.x - b.startX) + (o.y - b.startY) * (o.y - b.startY) + (o.z - b.startZ) * (o.z - b.startZ)) > 40.0f)
                    aiEnterEvade(o, b, nowMs);
                break;
            }
            case NPC_FISSURE: {   // 3 s after it appears Void Blast, gone 2.25 s later; it never fights
                if (!o.alive()) break;
                auto& t = n.trash[o.guid];
                Brain& b = *bp;
                b.combatMovement = false; b.meleeAttack = false;
                o.aggroOverride = 0.1f;   // (MoveInLineOfSight and AttackStart do nothing)
                if (!t[0]) { t[0] = nowMs + 3000; t[2] = 0; }
                if (!t[2] && nowMs >= t[0]) {
                    t[2] = 1;
                    castSpell(o, SPELL_VOID_BLAST, o.guid, nullptr, nowMs, true, 0);
                    o.despawnMs = nowMs + 2250;   // ForcedDespawn(2250)
                }
                break;
            }
            case NPC_SPIRIT: case NPC_SHADE: {
                auto& t = n.trash[o.guid];
                uint64_t& portal = n.spiritPortal[o.guid];
                auto despawnPortal = [&]() {
                    if (!portal) return;
                    if (Entity* p = entity(portal); p && p->used) p->despawnMs = nowMs + 1;
                    portal = 0;
                };
                if (!o.alive()) { despawnPortal(); t[0] = 0; break; }   // JustDied: DespawnPortal
                if (!t[2]) { t[2] = 1; castSpell(o, SPELL_STEALTH_DETECT, o.guid, nullptr, nowMs, true, 0); }   // the constructor
                const Brain& b = *bp;
                if (!b.inCombat || !o.victim) { despawnPortal(); t[0] = 0; break; }   // Reset: the portal timer starts over
                if (!t[0]) t[0] = nowMs + 5000;
                if (t[0] != 1 && nowMs >= t[0] && !portal) {
                    // summon the Portal of Shadows for a minute; it casts 28384 on itself, and the Spirit
                    // sends 28383's visual only (SendSpellGo: casting it here would summon a second portal)
                    if (Entity* p = summonCreature(NPC_PORTAL, o.x, o.y, o.z, 0, 60000, nowMs)) {
                        emit(SimEvent::CastFinished, o.guid, o.guid, SPELL_PORTAL_VISUAL, 0, 0);
                        portal = p->guid;
                        castSpell(*p, SPELL_PORTAL_OF_SHADOWS, p->guid, nullptr, nowMs, true, 0);
                        t[0] = 1;   // once per fight (portalTimer = 0)
                    } else t[0] = nowMs + 1000;
                }
                break;
            }
            case 16243: case 16783: case 16784: case 16785: {   // Plague Slime: a new colour every 9-12 s, calls for help in 10 yd
                if (!o.alive()) break;
                auto& t = n.trash[o.guid];
                // (a hash of the guid and the clock, not rng_: the wing's many slimes must not move the bosses' random stream)
                auto mix = [&]() { uint64_t z = (o.guid ^ ((uint64_t)nowMs * 0x9E3779B97F4A7C15ull)) + 0x9E3779B97F4A7C15ull; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return (uint32_t)((z ^ (z >> 31)) >> 16); };
                auto changeColor = [&]() {
                    const uint32_t spell = 28987u + (mix() >> 7) % 4u;
                    // ChangeColor: UpdateEntry(spell->EffectMiscValue[0]) first - the named slime's own
                    // template (faction, damage, attack speed), health percent kept - then the old colour
                    // aura off, the new one on (its transform is the look)
                    if (const SpellInfo* si = data_ ? data_->spellInfo(spell) : nullptr; si && si->miscValue[0] > 0)
                        updateCreatureEntry(o, (uint32_t)si->miscValue[0]);
                    if (t[1]) removeAurasOf(o, t[1], nowMs);
                    castSpell(o, spell, o.guid, nullptr, nowMs, true, 0);   // the look of the slime the spell names
                    t[1] = spell;
                    if (o.scale != 2.0f) {   // SetObjectScale(2.0f): UpdateEntry and the spells screw up the scale
                        o.scale = 2.0f;
                        emit(SimEvent::UnitField, o.guid, 0, 4, (int32_t)std::bit_cast<uint32_t>(o.scale), 0, 0);
                    }
                };
                const Brain& b = *bp;
                const bool fighting = b.inCombat && o.victim;
                if (!t[2]) { t[2] = 1; changeColor(); }   // Reset() in the constructor
                if (!fighting) {
                    if (t[0]) { t[0] = 0; changeColor(); t[2] = 1; }   // the fight ended: Reset() again
                    t[2] &= ~2u;   // (no call for help pending: the next fight calls once)
                    break;
                }
                if (!(t[2] & 2u)) { t[2] |= 2u; callForHelp(o, 10.0f, nowMs); }   // Aggro: CallForHelp(10)
                if (!t[0] || nowMs >= t[0]) {   // colorChangeTimer starts at 0 and runs in combat only
                    t[0] = nowMs + 9000 + (mix() >> 5) % 3001u;
                    changeColor();
                }
                break;
            }
            case NPC_DT_WARRIOR: {   // at 50 % health flees (once) to the nearest Skeletal Steed within 100 yd
                if (!o.alive()) break;
                auto& t = n.trash[o.guid];
                Brain& b = *bp;
                if (!b.inCombat || !o.victim) { t[2] = 0; break; }   // Reset: hasFled = false
                if (t[2] || pctOf(o) >= 50.0f) break;
                t[2] = 1;
                Entity* v = entity(o.victim);
                const UnitSpellState* st = spellStateIf(o);
                if (!v || hasAuraTypeRaw(o, 92) || (st && st->confused)) break;   // SPELL_AURA_PREVENTS_FLEEING
                Entity* horse = nullptr; float bd = 100.0f;
                for (Entity& h : pool_)
                    if (h.used && h.objType == 3 && h.entry == NPC_STEED && h.alive()) {
                        const float d = std::sqrt((o.x - h.x) * (o.x - h.x) + (o.y - h.y) * (o.y - h.y) + (o.z - h.z) * (o.z - h.z));
                        if (d < bd) { bd = d; horse = &h; }
                    }
                if (!horse) break;
                b.seekAssist = true; b.fleePause = false;   // MoveSeekAssistance(the horse's position), run
                b.fleeX = horse->x; b.fleeY = horse->y;
                b.fleeFrom = v->guid;
                b.fleeUntilMs = nowMs + 30000;
                o.target = 0;   // SetTargetGuid(0)
                cancelSpellCast(o, 35, nowMs);
                break;
            }
            case NPC_GARGOYLE: case NPC_PLAGUED_GARGOYLE: {   // mob_naxxramasGarboyleAI + spell_gargoyle_stoneform (29153)
                if (!o.alive()) break;
                auto& t = n.trash[o.guid];
                Brain& b = *bp;
                // (a hash of the guid, not rng_: the wing's gargoyles must not move the bosses' random stream)
                auto mix = [&]() { uint64_t z = o.guid + 0x9E3779B97F4A7C15ull; z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return (uint32_t)((z ^ (z >> 31)) >> 16); };
                const bool idleStoneskin = o.entry == NPC_GARGOYLE && !b.path && b.defaultMove != 2;   // IDLE_MOTION_TYPE, entry 16168 only
                auto enterStoneform = [&]() {   // EnterStoneform + the aura script's apply (stand state, not selectable)
                    if (!idleStoneskin || hasAuraFrom(o, SPELL_STONEFORM)) return;
                    castSpell(o, SPELL_STONEFORM, o.guid, nullptr, nowMs, true, 0);
                    setStandState(o, 10);   // MAX_UNIT_STAND_STATE
                    if (!(o.unitFlags & FLAG_NOT_SELECTABLE)) {
                        o.unitFlags |= FLAG_NOT_SELECTABLE;
                        emit(SimEvent::UnitField, o.guid, 0, UF_FLAGS, (int32_t)o.unitFlags, 0, 0);
                    }
                };
                if (!(t[1] & 1u)) {   // the constructor: Reset (Acid Volley in 2.8-6.5 s), stoneform, stealth detection
                    t[1] |= 1u;
                    t[0] = nowMs + 2800 + mix() % 3701u;
                    enterStoneform();
                    if (idleStoneskin) castSpell(o, SPELL_STEALTH_DETECT, o.guid, nullptr, nowMs, true, 0);
                }
                const bool fighting = b.inCombat && o.victim;
                if (!fighting) {
                    if (t[1] & 2u) {   // the fight ended: Reset's timer again, and JustReachedHome's stoneform
                        t[1] &= ~2u;
                        t[0] = nowMs + 2800 + mix() % 3701u;
                        if (!b.evading) enterStoneform();
                    }
                    // MoveInLineOfSight in stoneform: a player within 17 yd in sight wakes it (not feigning,
                    // not unattackable); the generic aggro range does not apply to a statue
                    if (hasAuraFrom(o, SPELL_STONEFORM)) {
                        o.aggroOverride = 0.1f;
                        if (player_ && player_->alive() && !b.inCombat &&
                            std::hypot(player_->x - o.x, player_->y - o.y) <= 17.0f && lineOfSight(o, *player_) &&
                            !hasAuraTypeRaw(*player_, 66) && !hasAuraTypeRaw(*player_, 93))   // FEIGN_DEATH, MOD_UNATTACKABLE
                            sendAt(o, *player_);   // AttackStart
                    }
                    break;
                }
                t[1] |= 2u;
                if (hasAuraFrom(o, SPELL_STONEFORM)) {   // Aggro: the stoneform aura (and its script's flags) go
                    removeAurasOf(o, SPELL_STONEFORM, nowMs);
                    setStandState(o, 0);
                    if (o.unitFlags & FLAG_NOT_SELECTABLE) {
                        o.unitFlags &= ~FLAG_NOT_SELECTABLE;
                        emit(SimEvent::UnitField, o.guid, 0, UF_FLAGS, (int32_t)o.unitFlags, 0, 0);
                    }
                    o.aggroOverride = 0;
                }
                // gargoyles cannot leave the plague wing (plagueWingEntrancePos, IsPointLeftOfLine)
                if ((-13.13f) * (o.y - (-3481.36f)) - 13.19f * (o.x - 2971.66f) <= 0) { aiEnterEvade(o, b, nowMs); break; }
                if (pctOf(o) < 30.0f && !busyCasting(o) && !hasAuraFrom(o, SPELL_STONESKIN)) {
                    if (aiTryCast(o, &o, SPELL_STONESKIN, 0, 100, nowMs) == 0) {   // CAST_OK: cast again triggered, and the noise
                        castSpell(o, SPELL_STONESKIN, o.guid, nullptr, nowMs, true, 0);
                        aiSay(o, 10755, -1, nullptr);   // BCT_STRANGE_NOISE
                    }
                }
                if (nowMs >= t[0] && !busyCasting(o)) {
                    // Acid Volley every 8 s; the first gargoyle in the wing (db guid 88095) never does it
                    if (ekIsSpawn(o, 88095) || aiTryCast(o, &o, SPELL_ACID_VOLLEY, 0, 100, nowMs) == 0)
                        t[0] = nowMs + 8000;
                }
                break;
            }
            case NPC_TOXIC_TUNNEL: {   // mob_toxic_tunnelAI: it never attacks; its poison aura is kept up
                if (!o.alive()) break;
                auto& t = n.trash[o.guid];
                Brain& b = *bp;
                b.combatMovement = false; b.meleeAttack = false;   // AttackStart / MoveInLineOfSight do nothing
                o.aggroOverride = 0.1f;
                if (!t[0] || nowMs >= t[0]) {   // checktime: every 5 s, the aura (28370) back on if it fell off
                    t[0] = nowMs + 5000;
                    if (!hasAuraFrom(o, SPELL_TOXIC_AURA))
                        castSpell(o, SPELL_TOXIC_AURA, o.guid, nullptr, nowMs, true, 0);
                }
                // EnterCombat (its aura hurt someone): evade 5 s later, dropping combat
                if (b.inCombat || o.victim || o.threatCount) {
                    if (!t[1]) t[1] = nowMs + 5000;
                    else if (nowMs >= t[1]) { t[1] = 0; aiEnterEvade(o, b, nowMs); }
                } else t[1] = 0;
                break;
            }
            default: break;
        }
    }
}

// go_anub_door (boss_anubrekhan.cpp anub_doorAI::OnUse): the first use makes Anub'Rekhan greet or taunt; the door then takes no more uses
void World::anubDoorFirstUse(Entity& go, uint32_t nowMs) {
    if (go.goFlags & 0x10u) return;
    if (Entity* a = aqBossNear(NPC_ANUB, 400.0f); a && a->alive()) {
        constexpr int32_t kSay[5] = {13004, 13006, 13007, 13008, 13009};   // SAY_GREET, SAY_TAUNT1..4 (PickRandomValue)
        aiSay(*a, kSay[rng_.below(5)], -1, nullptr);
    }
    go.goFlags |= 0x10u;   // GO_FLAG_NO_INTERACT: the first use still opens it (the flag is read before OnUse), the next is refused
    (void)nowMs;
}

// go_sapphiron_birth (boss_sapphiron.cpp sapphiron_birthAI::OnUse): a living player uses the bones, the
// encounter goes SPECIAL and Sapphiron is born SPAWN_ANIM_TIMER (22 s) later; the bones play their despawn
// animation and go. The proximity start in tickNaxx2 stays as a fallback: the pack's template is a trap, so
// whether the client offers a use cursor for it is a device question, and Sapphiron must not become
// unreachable if it does not.
bool World::sapphironBirthUse(Entity& go, uint32_t nowMs) {
    auto& n = inst_.naxx;
    if (!player_ || !player_->alive()) return false;
    if (n.sapOn || n.sapBorn || n.sapBirthAt) return false;   // TYPE_SAPPHIRON is not NOT_STARTED any more
    if (scriptedBossLocked(NPC_SAPPHIRON) || aqBossNear(NPC_SAPPHIRON, 400.0f)) return false;
    n.sapBirthAt = nowMs + 22000;
    if (go.goSpawn >= 0) objectGone(go, nowMs);   // SendObjectDeSpawnAnim: the bones assemble into him and are gone
    else go.despawnMs = nowMs + 1;
    return true;
}

// mob_craftsman_omarion: LearnCraftIfCan - Argent Dawn (529) at least minRank (6 Revered, 7 Exalted), 300 in the craft, not known yet
bool World::omarionCraftOption(uint16_t skill, uint32_t learnSpell, uint32_t knowSpell, uint8_t minRank, uint32_t nowMs) {
    if (!player_ || repRank(529) < minRank || skillValue(skill) < 300 || knowsWholeSpell(knowSpell)) return false;
    castSpell(*player_, learnSpell, player_->guid, nullptr, nowMs, true, 0);
    return true;
}

bool World::omarionBook(uint32_t nowMs) {
    if (!player_ || countPlayerItem(22719, true) >= 1) return false;   // HasItemCount(22719, 1, true)
    addItemToPlayer(22719, 1, nowMs);
    return true;
}


// ---------------------------------------------------------------- wave 2: the Military Quarter, the Frostwyrm Lair
void World::tickNaxx2(uint32_t nowMs) {
    auto& n = inst_.naxx;
    std::vector<Entity*> group = naxxGroup();
    auto due = [&](uint32_t& at, uint32_t lo, uint32_t hi) { return aqDue(at, lo, hi, nowMs); };
    auto engaged = [&](Entity& e) {
        const Brain& b = brain(e, nowMs);
        const bool on = (e.victim || b.inCombat || e.threatCount) && !b.evading && !group.empty();
        if (on) naxxZone(e);
        return on;
    };
    auto setFlags = [&](Entity& e, bool reachable) {
        if (reachable) e.unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_PASSIVE); else e.unitFlags |= FLAG_NOT_SELECTABLE | FLAG_PASSIVE;
        emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, (int32_t)e.unitFlags, 0, 0);
    };

    // ---- Instructor Razuvious: four Death Knight Understudies, Unbalancing Strike, Disrupting Shout
    if (Entity* r = aqBossNear(NPC_RAZUVIOUS, 150.0f)) {
        if (!n.razuvAdds) {
            n.razuvAdds = true;
            for (const auto& p : kUnderstudies)
                if (Entity* u = summonCreature(NPC_UNDERSTUDY, p[0], p[1], p[2], p[3], 0, nowMs)) n.understudies.push_back(u->guid);
        }
        if (engaged(*r)) {
            if (!n.razOn) { n.razOn = true; n.rT[0] = nowMs + 30000; n.rT[1] = nowMs + 15000; n.rT[2] = nowMs + 40000; aiSay(*r, 13072 + (int32_t)rng_.below(3), -1, nullptr); }
            for (uint64_t ug : n.understudies) if (Entity* u = entity(ug); u && u->alive() && !u->victim) if (Entity* t = raidVictim()) sendAt(*u, *t);
            // in-house (batch K): a companion priest Mind Controls a Death Knight Understudy - the vanilla way to tank him
            // (Unbalancing Strike is for the understudies' shields) - and it taunts him, Bone Barrier when it gets low
            Entity* held = nullptr;
            for (uint64_t ug : n.understudies)
                if (Entity* u = entity(ug); u && u->alive() && u->charmedBy)
                    if (Entity* c = entity(u->charmedBy); c && c->bot) held = u;
            if (!held && nowMs >= n.mcTryMs) {
                n.mcTryMs = nowMs + 5000;
                Entity* priest = nullptr;
                for (Entity* m : group) if (m->bot && m->alive() && m->level >= 30 && profileOf(*m).cls == 5 && !charmOf(*m) && !m->turnedUntilMs) priest = m;
                Entity* u = nullptr; float bd = 1e9f;
                if (priest)
                    for (uint64_t ug : n.understudies)
                        if (Entity* c = entity(ug); c && c->alive() && !c->charmedBy && std::hypot(priest->x - c->x, priest->y - c->y) < 30.0f && std::hypot(priest->x - c->x, priest->y - c->y) < bd) { bd = std::hypot(priest->x - c->x, priest->y - c->y); u = c; }
                if (priest && u) {
                    const uint32_t mc = priest->level >= 58 ? 10912 : priest->level >= 44 ? 10911 : 605;
                    forceHit_ = true;
                    castSpell(*priest, mc, u->guid, nullptr, nowMs, true, 0);
                    forceHit_ = false;
                }
            }
            if (held) {
                if (Entity* pr = entity(held->charmedBy); pr && spellState(*pr).channelSpell) { pr->pausedUntilMs = std::max(pr->pausedUntilMs, nowMs + 1500); pr->moving = false; }   // (it holds still: moving breaks the channel)
                held->victim = held->target = r->guid;
                if (r->victim != held->guid && nowMs >= n.tauntMs) { aiTryCast(*held, r, 29060, 0x2u | 0x4u, 100, nowMs); n.tauntMs = nowMs + (hasAuraFrom(*r, 29060) ? 20000 : 1500); }   // (a taunt that missed is tried again a moment later)
                if (held->hp < (int32_t)held->maxHp / 2 && nowMs >= n.boneMs) { aiTryCast(*held, held, 29061, 0x2u | 0x4u, 100, nowMs); n.boneMs = nowMs + 30000; }
            }
            if (Entity* v = entity(r->victim); v && due(n.rT[0], 30000, 30000)) aiTryCast(*r, v, 26613, 0, 100, nowMs);
            if (due(n.rT[1], 25000, 25000)) aiTryCast(*r, r, 29107, 0, 100, nowMs);
            if (due(n.rT[2], 30000, 60000)) aiSay(*r, 13075 + (int32_t)rng_.below(4), -1, nullptr);   // SAY_COMMAND (to the understudies)
        } else n.razOn = false;
    }

    // ---- Gothik the Harvester: his waves on the living side (their spirits rise on the dead side), then down himself
    if (Entity* g = aqBossNear(NPC_GOTHIK, 200.0f)) {
        if (!n.gothOn) {
            bool near = false;
            for (Entity* m : group) near = near || std::hypot(m->x - 2692.0f, m->y - kGothGateY) < 60.0f;
            if (near || engaged(*g)) {
                n.gothOn = true; n.gothPhase = 0; n.gothWave = 0; n.gothTps = 0; n.gothGate = false; n.gothSpeech = 0;
                n.goT[0] = nowMs + 20000;   // the speech, then the waves
                aiSay(*g, 13029, -1, nullptr);
                setFlags(*g, false);
                aiTryCast(*g, g, 29230, 0x2u, 100, nowMs);
                brain(*g, nowMs).combatMovement = false; brain(*g, nowMs).meleeAttack = false;
            }
        } else if (group.empty()) {   // a wipe: the adds go, he is back on his balcony
            for (uint64_t a : n.gothAdds) if (Entity* e = entity(a)) e->despawnMs = nowMs + 1;
            n.gothAdds.clear(); n.gothOn = false;
            setFlags(*g, true);
            removeAurasOf(*g, 29230, nowMs);
        } else if (n.gothPhase == 0) {
            if (n.gothWave == 0 && nowMs + 15000 >= n.goT[0] && n.gothSpeech < 1) { aiSay(*g, 13031, -1, nullptr); n.gothSpeech = 1; }
            if (n.gothWave == 0 && nowMs + 10000 >= n.goT[0] && n.gothSpeech < 2) { aiSay(*g, 13032, -1, nullptr); n.gothSpeech = 2; }
            if (n.gothWave == 0 && nowMs + 5000 >= n.goT[0] && n.gothSpeech < 3) { aiSay(*g, 13033, -1, nullptr); n.gothSpeech = 3; }
            if (nowMs >= n.goT[0]) {
                if (n.gothWave >= 18) {   // to the fray
                    aiSay(*g, 13028, -1, nullptr);   // SAY_TELEPORT
                    aiTryCast(*g, g, 28026, 0x2u | 0x4u, 100, nowMs);
                    removeAurasOf(*g, 29230, nowMs);
                    setFlags(*g, true);
                    brain(*g, nowMs).combatMovement = true; brain(*g, nowMs).meleeAttack = true;
                    aqResetThreat(*g);
                    n.gothPhase = 1; n.gothRight = true;
                    n.goT[1] = nowMs + 15000; n.goT[2] = nowMs + 1000; n.goT[3] = nowMs + 1000;   // boss_gothik Reset: first teleport 15 s in, Harvest Soul 1 s into the ground phase
                } else {
                    for (int k = 0; k < 3; ++k) {
                        const uint32_t who = kGothWaves[n.gothWave][k];
                        if (!who) continue;
                        const int many = who == NPC_UNREL_DK ? 2 : who == NPC_UNREL_TRAINEE ? 3 : 1;
                        for (int i = 0; i < many; ++i) {
                            const auto& p = kGothLive[rng_.below(4)];
                            if (Entity* a = summonCreature(who, p[0] + (float)i, p[1], p[2], 0, 0, nowMs)) {
                                n.gothAdds.push_back(a->guid);
                                if (Entity* t = raidVictim()) sendAt(*a, *t);
                            }
                        }
                    }
                    n.goT[0] = nowMs + kGothWaves[n.gothWave][3];
                    ++n.gothWave;
                }
            }
        } else if (g->alive()) {
            auto openGate = [&]() {
                if (n.gothGate) return;
                n.gothGate = true;
                for (Entity& o : goPool_) if (o.used && o.entry == 181170) setObjectState(o, 0);
            };
            if (!n.gothGate && nowMs >= n.goT[1] &&
                aiTryCast(*g, g, n.gothRight ? 28025 : 28026, 0x2u | 0x4u, 100, nowMs) == 0) {   // the other side, every 15-20 s until the gate opens; only on CAST_OK
                n.gothRight = !n.gothRight;
                aqResetThreat(*g);
                n.goT[1] = nowMs + 15000 + rng_.below(5001); n.goT[2] = nowMs + 1300;   // Shadow Bolt 1 s after a teleport + 300 ms cast delay
                if (n.goT[3] < nowMs + 300) n.goT[3] = nowMs + 300;   // the same cast delay holds Harvest Soul
                if (++n.gothTps >= 4) openGate();
            }
            if (!n.gothGate && pctOf(*g) < 30.0f) openGate();
            // boss_gothik: no casts in the last 3 s before a teleport (the cast delay), Shadow Bolt at a
            // random threat-list target in line of sight and spell range, and both timers rearm only on
            // CAST_OK - no target or a failed cast leaves the timer expired to retry
            const bool castDelay = !n.gothGate && n.goT[1] <= nowMs + 3000;
            if (!castDelay && nowMs >= n.goT[2]) {
                const SpellInfo* sb = data_ ? data_->spellInfo(29317) : nullptr;
                const float range = sb && data_ && data_->rangeMax(*sb) > 0 ? data_->rangeMax(*sb) : 30.0f;
                std::vector<Entity*> cand;
                for (int i = 0; i < g->threatCount; ++i)
                    if (Entity* m = entity(g->threat[i].who); m && m->alive() && dxy(*g, *m) <= range && lineOfSight(*g, *m)) cand.push_back(m);
                if (!cand.empty() && aiTryCast(*g, cand[rng_.below((uint32_t)cand.size())], 29317, 0, 100, nowMs) == 0)
                    n.goT[2] = nowMs + 1600 + rng_.below(401);
            }
            if (!castDelay && n.goT[3] && nowMs >= n.goT[3] && aiTryCast(*g, g, 28679, 0, 100, nowMs) == 0) {   // Harvest Soul repeats every 20 s
                n.goT[3] = nowMs + 20000;
                if (!n.gothGate && n.goT[1] <= nowMs + 1000) n.goT[1] += 1200;   // a teleport due within 1 s waits out the cast
            }
        }
    }

    // ---- the Four Horsemen: their marks every 12 s (stacks hurt), shield walls at 50 / 20 %, each his own ability
    {
        const uint32_t hm[4] = {NPC_MOGRAINE, NPC_ZELIEK, NPC_THANE, NPC_BLAUMEUX};
        const uint32_t marks[4] = {28834, 28835, 28832, 28833}, spirits[4] = {28928, 28934, 28932, 28931};
        Entity* h4[4] = {};
        bool any = false;
        for (int i = 0; i < 4; ++i) { h4[i] = entity(n.horse[i]); if (!h4[i] || h4[i]->entry != hm[i]) { h4[i] = aqBossNear(hm[i], 200.0f); n.horse[i] = h4[i] ? h4[i]->guid : 0; } }
        for (Entity* e : h4) if (e && e->alive() && engaged(*e)) any = true;
        if (any) {
            if (!n.horseOn) {
                n.horseOn = true;
                for (int i = 0; i < 4; ++i) { n.hoT[i][0] = nowMs + 20000; n.hoT[i][1] = nowMs + (i == 2 ? 30000 : 12000); n.hoSW[i] = 0; n.hoSWAt[i] = 0; }
                if (h4[0]) aiTryCast(*h4[0], h4[0], 28881, 0x2u, 100, nowMs);   // Mograine's Righteous Fire
                const int32_t aggro[4] = {13051 + (int32_t)rng_.below(3), 13097, 13034, 13010};
                for (int i = 0; i < 4; ++i) if (h4[i]) aiSay(*h4[i], aggro[i], -1, nullptr);
                n.marks.clear();
            }
            for (int i = 0; i < 4; ++i) {
                Entity* e = h4[i];
                if (!e || !e->alive()) continue;
                // the extracted spell list carries Zeliek's Holy Wrath / Korth'azz's Meteor too;
                // this port owns those timers (CAST_OK rearm above), so the list copy would double-cast
                if (i == 1 || i == 2) {
                    auto& sp = brain(*e, nowMs).spells;
                    sp.erase(std::remove_if(sp.begin(), sp.end(),
                                            [](const Brain::Spell& s) { return s.e && (s.e->spell == 28883 || s.e->spell == 28884); }),
                             sp.end());
                }
                if (!e->victim) if (Entity* t = raidVictim()) sendAt(*e, *t);   // (they come together)
                if (nowMs >= n.hoT[i][0] && aiTryCast(*e, e, marks[i], 0x2u, 100, nowMs) == 0) {   // the mark, only on CAST_OK: on everyone near, the stacks' damage, threat halved
                    for (Entity* m : group) {
                        if (dxy(*m, *e) > 45.0f) continue;
                        const int st = ++n.marks[marks[i]][m->guid];
                        const int32_t dmg = st == 2 ? 250 : st == 3 ? 1000 : st == 4 ? 3000 : st > 4 ? 1000 * st : 0;
                        if (dmg) applyDamage(*e, *m, dmg, 28836, 5, nowMs);
                    }
                    for (int k = 0; k < e->threatCount; ++k) e->threat[k].value /= 2;
                    n.hoT[i][0] = nowMs + 12000;
                }
                // boss_four_horsemen_shared: Shield Wall at 50 %, and again at 20 % only if that took
                // 30 s or more - taken from 50 % to 20 % faster, the second wall never triggers (and
                // either wall is spent only on CAST_OK)
                if (n.hoSW[i] == 0 && pctOf(*e) < 50.0f) {
                    if (aiTryCast(*e, e, 29061, 0x2u, 100, nowMs) == 0) { n.hoSW[i] = 1; n.hoSWAt[i] = nowMs; }
                } else if (n.hoSW[i] == 1 && pctOf(*e) < 20.0f) {
                    if (nowMs - n.hoSWAt[i] < 30000) n.hoSW[i] = 2;
                    else if (aiTryCast(*e, e, 29061, 0x2u, 100, nowMs) == 0) n.hoSW[i] = 2;
                }
                Entity* t = raidVictim();
                if (i == 3 && t && nowMs >= n.hoT[i][1]) {   // Blaumeux: a Void Zone under someone
                    if (Entity* vz = summonCreature(NPC_VOID_ZONE, t->x, t->y, t->z, 0, 90000, nowMs)) { brain(*vz, nowMs).combatMovement = false; vz->unitFlags |= FLAG_NOT_SELECTABLE; }
                    n.hoT[i][1] = nowMs + 12000;
                }
                if (i == 2 && t && nowMs >= n.hoT[i][1] && aiTryCast(*e, t, 28884, 0, 100, nowMs) == 0) n.hoT[i][1] = nowMs + 12000 + rng_.below(4) * 1000;   // Korth'azz: Meteor, urand(12,15) s, rearm on CAST_OK
                if (i == 1 && t && nowMs >= n.hoT[i][1] && aiTryCast(*e, t, 28883, 0, 100, nowMs) == 0) n.hoT[i][1] = nowMs + 10000 + rng_.below(5) * 1000;   // Zeliek: Holy Wrath, urand(10,14) s, rearm on CAST_OK
            }
        } else if (n.horseOn && group.empty()) n.horseOn = false;
        (void)spirits;
    }

    // ---- Sapphiron's birth (sapphiron_birth, EVENT_SPAWN_SAPPHIRON): someone at his bones - TYPE_SAPPHIRON SPECIAL, and
    // 22 s later he is there (the database's spawn of him went in 2023)
    if (!n.sapOn && !n.sapBorn && !scriptedBossLocked(NPC_SAPPHIRON) && !aqBossNear(NPC_SAPPHIRON, 400.0f)) {
        constexpr float kSapp[4] = {3522.56f, -5236.76f, 137.626f, 4.4855f};
        if (!n.sapBirthAt) {
            for (Entity* g : group)
                if (g && g->alive() && std::hypot(g->x - kSapp[0], g->y - kSapp[1]) < 30.0f) { n.sapBirthAt = nowMs + 22000; break; }
        } else if (nowMs >= n.sapBirthAt) {
            summonCreature(NPC_SAPPHIRON, kSapp[0], kSapp[1], kSapp[2], kSapp[3], 0, nowMs);
            n.sapBirthAt = 0; n.sapBorn = true;
        }
    }
    // ---- Sapphiron: Life Drain, Blizzard, Tail Sweep, Cleave on the ground; in the air five Ice Bolts, then Frost Breath
    if (Entity* sp = aqBossNear(NPC_SAPPHIRON, 200.0f); sp && engaged(*sp)) {
        Brain& sb = brain(*sp, nowMs);
        if (!n.sapOn) {
            n.sapOn = true; n.sapAir = 0;
            n.sT[0] = nowMs + 12000; n.sT[1] = nowMs + 10000; n.sT[2] = nowMs + 12000; n.sT[3] = nowMs + 5000; n.sT[4] = nowMs + 40000; n.sT[5] = nowMs + 900000;
            aiTryCast(*sp, sp, 28529, 0x2u, 100, nowMs);   // Frost Aura
        }
        if (n.sapAir == 0) {
            if (due(n.sT[0], 24000, 24000)) aiTryCast(*sp, sp, 28542, 0, 100, nowMs);
            if (nowMs >= n.sT[1]) {
                if (Entity* t = raidVictim()) {
                    const float a = (float)rng_.below(628) / 100.0f;
                    if (Entity* bz = summonCreature(NPC_SAPPH_BLIZZARD, t->x + std::cos(a) * 5.0f, t->y + std::sin(a) * 5.0f, t->z, 0, 30000, nowMs)) {
                        bz->unitFlags |= FLAG_NOT_SELECTABLE; bz->faction = sp->faction;
                        aiTryCast(*bz, bz, 28534, 0x2u, 100, nowMs);
                    }
                }
                n.sT[1] = nowMs + 20000;
            }
            if (due(n.sT[2], 7000, 10000)) aiTryCast(*sp, sp, 15847, 0, 100, nowMs);
            if (Entity* v = entity(sp->victim); v && due(n.sT[3], 5000, 10000)) aiTryCast(*sp, v, 19983, 0, 100, nowMs);
            if (n.sT[4] && nowMs >= n.sT[4]) {   // EVENT_MOVE_TO_FLY: he does not lift below 10 %, and the event is spent either way
                n.sT[4] = 0;
                if (pctOf(*sp) > 10.0f) {   // up: over the room
                    aqMove(*sp, kSapphLift[0], kSapphLift[1], kSapphLift[2] + 15.0f, sp->o);
                    sb.combatMovement = false; sb.meleeAttack = false;
                    n.sapAir = 1; n.sapBolts = 0; n.iceBlocked.clear();
                    n.sT[6] = nowMs + 6000;
                    if (Entity* wb = summonCreature(NPC_WING_BUFFET, sp->x, sp->y, sp->z, 0, 0, nowMs)) { n.wingBuffet = wb->guid; wb->unitFlags |= FLAG_NOT_SELECTABLE; aiTryCast(*wb, wb, 29327, 0x2u, 100, nowMs); }
                }
            }
        } else if (n.sapAir == 1 && nowMs >= n.sT[6]) {
            if (n.sapBolts < 5) {   // Ice Bolt: someone in a block of ice (safe from the breath)
                std::vector<Entity*> c;
                for (Entity* m : group) if (std::find(n.iceBlocked.begin(), n.iceBlocked.end(), m->guid) == n.iceBlocked.end()) c.push_back(m);
                if (!c.empty()) { Entity* t = c[rng_.below((uint32_t)c.size())]; aiTryCast(*sp, t, 28522, 0x2u, 100, nowMs); n.iceBlocked.push_back(t->guid); }
                ++n.sapBolts;
                n.sT[6] = nowMs + (n.sapBolts < 5 ? 3500 : 1500);   // RescheduleIcebolt: the breath dummy 1.5 s after the fifth bolt
            } else {   // Frost Breath dummy (30101); the breath itself is a 7 s cast starting 0.5 s later (28524)
                if (Entity* wb = entity(n.wingBuffet)) wb->despawnMs = nowMs + 1;
                aiTryCast(*sp, sp, 30101, 0x2u, 100, nowMs);
                n.sapAir = 2; n.sT[6] = nowMs + 500 + 7000;
            }
        } else if (n.sapAir == 2 && nowMs >= n.sT[6]) {   // the breath lands: all but those in ice, then EVENT_LAND / EVENT_LANDED 4 s on
            for (Entity* m : group)
                if (std::find(n.iceBlocked.begin(), n.iceBlocked.end(), m->guid) == n.iceBlocked.end()) applyDamage(*sp, *m, 100000, 28524, 4, nowMs);
            aqMove(*sp, kSapphLift[0], kSapphLift[1], kSapphLift[2], sp->o);   // down where he hovered, at the lift point's ground height
            n.sapAir = 3; n.sT[6] = nowMs + 4000;
        } else if (n.sapAir == 3 && nowMs >= n.sT[6]) {   // EVENT_LANDED: the ground timers start over
            sb.combatMovement = true; sb.meleeAttack = true;
            aqResetThreat(*sp);
            n.sapAir = 0; n.iceBlocked.clear();
            n.sT[0] = nowMs + 3000; n.sT[1] = nowMs + 1000; n.sT[2] = nowMs + 12000; n.sT[3] = nowMs + 5000; n.sT[4] = nowMs + 50000 + rng_.below(20000);
        }
        if (n.sT[5] && nowMs >= n.sT[5]) { aiTryCast(*sp, sp, 26662, 0x2u, 100, nowMs); n.sT[5] = nowMs + 300000; }   // boss_sapphiron: berserk recasts every 5 min
    } else if (Entity* sp = aqBossNear(NPC_SAPPHIRON, 200.0f);
               !sp || group.empty() || !(sp->victim || sp->threatCount || brain(*sp, nowMs).inCombat))
        n.sapOn = false;   // a real reset (gone, wipe, evaded): a victim flicker mid-fight must not restart his timers

    // ---- Kel'Thuzad: 5 min 20 s of his minions from the alcoves, then he fights; at 40 % the Guardians of Icecrown
    if (Entity* kt = aqBossNear(NPC_KELTHUZAD, 200.0f); kt && kt->alive()) {
        if (n.ktPhase >= 1 && n.ktEnrageAt && nowMs >= n.ktEnrageAt) {   // berserk (28498), recast every 5 min
            aiTryCast(*kt, kt, 28498, 0x2u, 100, nowMs);
            n.ktEnrageAt = nowMs + 300000;
        }
        if (n.ktPhase == 0) {
            setFlags(*kt, false);
            brain(*kt, nowMs).combatMovement = false; brain(*kt, nowMs).meleeAttack = false;
            kt->victim = 0;
            for (Entity* m : group)
                if (dxy(*m, *kt) < 35.0f) {   // the circle entered: it begins
                    n.ktPhase = 1; n.ktStart = nowMs; n.ktSkel = 0; n.ktAb = 0; n.ktWv = 0; n.ktGuard = 0;
                    n.ktEnrageAt = nowMs + 19u * 60u * 1000u;   // boss_kelthuzad: 19 min enrage from the pull, berserk recast every 5 min
                    n.kT[0] = nowMs + 20000;
                    aiSay(*kt, 12999, -1, nullptr);
                    aiTryCast(*kt, kt, 29423, 0x2u, 100, nowMs);
                    break;
                }
        } else if (n.ktPhase == 1) {
            auto send = [&](uint32_t who) {
                const auto& al = kKtAlcoves[rng_.below(7)];
                if (Entity* a = summonCreature(who, al[0], al[1], kKtAlcoveZ, 0, 0, nowMs)) { n.ktAdds.push_back(a->guid); if (Entity* t = raidVictim()) sendAt(*a, *t); }
            };
            const uint32_t el = nowMs - n.ktStart;
            if (nowMs >= n.kT[0] && n.ktSkel < 120) { send(NPC_KT_SOLDIER); n.kT[0] = nowMs + std::max<uint32_t>(3750 - 25 * (uint32_t)n.ktSkel, 2000); ++n.ktSkel; }
            while (n.ktAb < 14 && el >= kKtAboms[n.ktAb]) { send(NPC_KT_ABOM); ++n.ktAb; }
            while (n.ktWv < 14 && el >= kKtWeavers[n.ktWv]) { send(NPC_KT_WEAVER); ++n.ktWv; }
            if (el >= 320000 + 15000) {   // phase 2
                removeAurasOf(*kt, 29423, nowMs);
                setFlags(*kt, true);
                brain(*kt, nowMs).combatMovement = true; brain(*kt, nowMs).meleeAttack = true;
                aiSay(*kt, 12995 + (int32_t)rng_.below(3), -1, nullptr);
                if (Entity* t = raidVictim()) sendAt(*kt, *t);
                n.ktPhase = 2;
                n.kT[1] = nowMs + 10000; n.kT[2] = nowMs + 14000; n.kT[3] = nowMs + 20000; n.kT[4] = nowMs + 30000; n.kT[5] = nowMs + 50000; n.kT[7] = nowMs + 60000;
            }
            if (group.empty()) {   // a wipe
                for (uint64_t a : n.ktAdds) if (Entity* e = entity(a)) e->despawnMs = nowMs + 1;
                n.ktAdds.clear(); n.ktPhase = 0; n.ktEnrageAt = 0;
                removeAurasOf(*kt, 29423, nowMs);
            }
        } else {
            Entity* v = entity(kt->victim);
            if (v && due(n.kT[1], 5000, 7000)) aiTryCast(*kt, v, 28478, 0, 100, nowMs);
            if (due(n.kT[2], 15000, 20000)) if (Entity* t = raidVictim()) aiTryCast(*kt, t, 27810, 0, 100, nowMs);
            if (due(n.kT[3], 20000, 25000)) {
                std::vector<Entity*> c;
                for (Entity* m : group) if (m->powerType == 0 && m->maxPower > 0) c.push_back(m);
                if (!c.empty()) aiTryCast(*kt, c[rng_.below((uint32_t)c.size())], 27819, 0, 100, nowMs);
            }
            if (due(n.kT[4], 15000, 17000)) aiTryCast(*kt, kt, 28479, 0, 100, nowMs);
            if (due(n.kT[5], 30000, 60000)) if (Entity* t = raidVictim()) { aiTryCast(*kt, t, 27808, 0, 100, nowMs); aiSay(*kt, 13020, -1, nullptr); }
            if (nowMs >= n.kT[7]) {   // Chains of Kel'Thuzad: up to three companions his for 20 s
                std::vector<Entity*> c;
                for (Entity* bt : bots_) if (bt && bt->alive() && !turned(*bt)) c.push_back(bt);
                for (int i = 0; i < 3 && !c.empty(); ++i) { const uint32_t k = rng_.below((uint32_t)c.size()); turnCompanion(*c[k], 28410, 20000, nowMs); c.erase(c.begin() + k); }
                aiSay(*kt, 13017 + (int32_t)rng_.below(2), -1, nullptr);
                n.kT[7] = nowMs + 60000 + rng_.below(15000);
            }
            if (n.ktPhase == 2 && pctOf(*kt) < 40.0f) { aiSay(*kt, 12998, -1, nullptr); n.ktPhase = 3; n.kT[6] = nowMs + 5000; }
            if (n.ktPhase == 3 && n.ktGuard < 5 && nowMs >= n.kT[6]) {
                const auto& wp = kKtWindows[rng_.below(4)];
                if (Entity* gd = summonCreature(NPC_KT_GUARDIAN, wp[0], wp[1], kKtAlcoveZ, 0, 0, nowMs)) { n.ktAdds.push_back(gd->guid); if (Entity* t = raidVictim()) sendAt(*gd, *t); }
                ++n.ktGuard; n.kT[6] = nowMs + 7000;
            }
            if (group.empty()) {
                for (uint64_t a : n.ktAdds) if (Entity* e = entity(a)) e->despawnMs = nowMs + 1;
                n.ktAdds.clear(); n.ktPhase = 0; n.ktEnrageAt = 0;
                kt->hp = (int32_t)kt->maxHp;
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
