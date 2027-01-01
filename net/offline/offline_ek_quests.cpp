// offline_ek_quests.cpp - the Eastern Kingdoms audit: quest events only ScriptDev's C++ runs, ported by hand from
// vMaNGOS (src/scripts/eastern_kingdoms/...):
//   The Scourge Cauldrons of the Western Plaguelands (npc_the_scourge_cauldron): with a "Target: ..." quest of its field
//     in the log, coming near the cauldron calls its Cauldron Lord (Bilemaw, Razarch, Malvinious, Soulwrath) - the key
//     is his; ten minutes before the cauldron can call him again.
//   Witch Doctor Unbagwa (npc_witch_doctor_unbagwa, Stranglethorn Fever): handed the gorilla fangs, he calls the apes -
//     three Enraged Silverbacks, then four and Konda, then five and Mokk the Savage (his heart for the quest), each wave
//     10 s after the last is dead.
//   Kernobee (npc_kernobee, A Fine Mess - offline_kalimdor.cpp's followers): he follows you out of the Clockwerk Run.
//   Bartleby (npc_bartleby, Beat Bartleby): the quest taken, he fights; under 15 % he gives up (the quest done).
//   Triage (npc_doctor, npc_injured_patient - Doctor Gregory Victor at Hammerfall, Doctor Gustaf VanHowzen at Theramore):
//     the quest taken, a wounded soldier on a free bunk every 10 s (21 at most) losing 50 health a second; a Triage
//     Bandage stands one up (15 saved: the quest done), six dead or the player gone off: failed.
//   Rise, Obsidion! (npc_obsidion, npc_dying_archaeologist): the quest taken, Dorius comes to the broken golem and talks;
//     Dorius is Lathoric the Black - his line, and Obsidion stands up and both fight (Ground Smash, Knock Away).
//   Melding of Influences (mob_captured_felwood_ooze, Merging Oozes): the released Felwood ooze goes to a Primal Ooze within
//     30 yd (else it is gone); at 5 yd they merge into a Gargantuan Ooze (its sample for the quest).
//   Lard Lost His Lunch (go_lards_picnic_basket): the basket opened - three Vilebranch Kidnappers (one has the lunch); not
//     again for five minutes.
//   Urok Doomhowl (go_urok_challenge, Lower Blackrock Spire): Omokk's Head on Urok's Tribute Pile puts up the Challenge
//     to Urok (event 4845, the database's); six summoning circles, then ogres three at a time - each one dead, another at
//     the next circle - and after the eighth, Urok himself (Warosh's Mojo).
//   The Missing Diplomat 11 (npc_mikhail, npc_tapoke_slim_jahn): the quest taken, Tapoke "Slim" Jahn slips out of the inn
//     (Stealth), attackable from the mailbox on; in a fight he calls a friend; under 20 % he gives up, talks, and the quest
//     is done; at the gate he is away - the quest failed.
//   Dashel Stonefist (npc_dashel_stonefist, The Missing Diplomat part 8): two Old Town Thugs and him; at 20 % he yields,
//     goes home, sends the thugs off, and the quest is done - his fight lost or left, the quest failed.
//   Eris Havenfire (npc_eris_havenfire, The Balance of Light and Shadow): peasants walk to the light in waves
//     while archers shoot them from the hills and warriors come for them and for you; 50 through is done, 15 dead fails.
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
constexpr uint32_t NPC_BARTLEBY = 6090, QUEST_BEAT = 1640, FACTION_BARTLEBY_ENEMY = 168;
constexpr uint32_t NPC_DASHEL = 4961, NPC_THUG = 4969, QUEST_DIPLO_8 = 1447, FACTION_DASHEL = 122, FACTION_DASHEL_FIGHT = 189,
                   FACTION_FRIENDLY_ALL = 35, UF_NPCFLAGS = 147;
constexpr int32_t SAY_DAS_1 = 1961, SAY_DAS_2 = 1712, SAY_DAS_3 = 1713, SAY_THUG_4 = 1716, SAY_THUG_5 = 1715;
constexpr float kThugSpawn[2][4] = {{-8676.075195f, 443.744019f, 99.632210f, 3.981758f}, {-8685.416992f, 443.130829f, 99.526917f, 5.759635f}};
constexpr float kThugAway[2][3] = {{-8669.338867f, 448.362976f, 99.740005f}, {-8686.397461f, 447.595703f, 99.994408f}};
constexpr uint32_t DOCTOR_ALLIANCE = 12939, DOCTOR_HORDE = 12920, QUEST_TRIAGE_H = 6622, QUEST_TRIAGE_A = 6624, SPELL_TRIAGE_BANDAGE = 20804;
constexpr int32_t SAY_DOC[3] = {8355, 8359, 8361};
constexpr float kAllianceBunks[7][4] = {{-3757.38f, -4533.05f, 14.16f, 3.62f}, {-3754.36f, -4539.13f, 14.16f, 5.13f}, {-3749.54f, -4540.25f, 14.28f, 3.34f},
                                        {-3742.10f, -4536.85f, 14.28f, 3.64f}, {-3755.89f, -4529.07f, 14.05f, 0.57f}, {-3749.51f, -4527.08f, 14.07f, 5.26f},
                                        {-3746.37f, -4525.35f, 14.16f, 5.22f}};
constexpr float kHordeBunks[6][4] = {{-1013.75f, -3492.59f, 62.62f, 4.34f}, {-1017.72f, -3490.92f, 62.62f, 4.34f}, {-1015.77f, -3497.15f, 62.82f, 4.34f},
                                     {-1019.51f, -3495.49f, 62.82f, 4.34f}, {-1017.25f, -3500.85f, 62.98f, 4.34f}, {-1020.95f, -3499.21f, 62.98f, 4.34f}};
constexpr uint32_t kAllianceSoldiers[3] = {12938, 12936, 12937}, kHordeSoldiers[3] = {12923, 12924, 12925};
constexpr float kAllianceRunTo[2] = {-3742.96f, -4531.52f}, kHordeRunTo[2] = {-1016.44f, -3508.48f};
constexpr uint32_t QUEST_RISE_OBSIDION = 3566, NPC_DYING_ARCH = 8417, NPC_OBSIDION = 8400, NPC_DORIUS_OB = 8421, NPC_LATHORIC = 8391,
                   SPELL_GROUND_SMASH = 12734, SPELL_KNOCK_AWAY_OB = 10101;
constexpr int32_t SAY_DORIUS1 = 4393, SAY_DORIUS6 = 4398, SAY_LATHORIC1 = 4391, SAY_LATHORIC2 = 4392;
constexpr uint32_t GO_CHALLENGE_UROK = 175584, GO_UROK_CIRCLE = 175571, NPC_UROK = 10584, NPC_UROK_ENFORCER = 10601, NPC_UROK_MAGUS = 10602;
constexpr float kUrokRunes[6][4] = {{-13.7275f, -384.816f, 48.9746f, 3.68265f}, {-27.8804f, -385.891f, 48.5067f, 3.7001f}, {-24.8824f, -369.619f, 49.7059f, 3.4034f},
                                    {-12.3689f, -376.475f, 49.335f, 5.044f}, {-34.5437f, -370.233f, 50.3396f, 5.35816f}, {-47.9095f, -369.089f, 51.5425f, 1.37881f}};
constexpr uint8_t kUrokRuneOrder[10] = {0, 2, 3, 1, 4, 5, 1, 2, 3, 5};
constexpr uint32_t NPC_TAPOKE = 4962, NPC_MIKHAIL = 4963, NPC_SLIMS_FRIEND = 4971, QUEST_DIPLO_11 = 1249;
constexpr uint32_t NPC_MARSHAL_WINDSOR = 9023, QUEST_JAIL_BREAK = 4322, BRD_JAIL_QUEST_STATE = 38;
constexpr uint32_t NPC_DUGHAL = 9022, NPC_REGINALD_WINDSOR = 9682, NPC_TOBIAS = 9679, GO_JAIL_SUPPLY_DOOR = 170561, GO_JAIL_SUPPLY_CRATE = 166872;
constexpr int32_t SAY_DUGHAL_FREE = 5210, SAY_WINDSOR_1 = 5205, SAY_WINDSOR_4_1 = 5207, SAY_WINDSOR_4_2 = 5230,
                  SAY_WINDSOR_4_3 = 5213, SAY_WINDSOR_6 = 5214, SAY_WINDSOR_9 = 5215, SAY_REGINALD_0_1 = 5216,
                  SAY_REGINALD_0_2 = 5217, SAY_REGINALD_5_1 = 5222, SAY_REGINALD_5_2 = 5223, SAY_REGINALD_7_1 = 5224,
                  SAY_REGINALD_7_2 = 5225, SAY_REGINALD_7_3 = 5227, SAY_REGINALD_13_1 = 5228, SAY_REGINALD_13_3 = 5229,
                  SAY_REGINALD_14_1 = 5230, SAY_REGINALD_14_2 = 5221, SAY_REGINALD_20_1 = 5231, SAY_REGINALD_20_2 = 5232,
                  SAY_TOBIAS_FREE = 5218, SAY_SHILL_DINGER = 5203, SAY_CREST_KILLER = 5258, SAY_OGRABISI = 5199;
constexpr float kTapokePath[10][3] = {{-3804.22f, -830.536f, 10.0931f}, {-3803.93f, -833.711f, 10.0823f}, {-3802.19f, -836.116f, 10.0776f},
                                      {-3795.98f, -836.212f, 10.0776f}, {-3766.63f, -838.984f, 11.0411f}, {-3730.4f, -840.066f, 12.0595f},
                                      {-3707.9f, -851.156f, 10.7113f}, {-3685.95f, -846.704f, 10.129f}, {-3663.17f, -837.297f, 9.89928f},
                                      {-3659.13f, -839.593f, 9.89778f}};
// pack4: The Balance of Light and Shadow (7622, eastern_plaguelands.cpp npc_eris_havenfire)
constexpr uint32_t NPC_ERIS = 14494, NPC_PEASANT_INJURED = 14484, NPC_PEASANT_PLAGUED = 14485, NPC_ERIS_WARRIOR = 14486,
                   NPC_ERIS_ARCHER = 14489, GO_ERIS_LIGHT = 179693, QUEST_BALANCE = 7622;
constexpr uint32_t SPELL_SEETHING_PLAGUE = 23072, SPELL_ERIS_SHOOT = 23073, SPELL_BLESSING_OF_NORDRASSIL = 23108;
constexpr float kErisPos[13][4] = {
    {3358.1096f, -3049.8063f, 166.226f, 1.87f},   // peasants depart
    {3327.0f, -2970.0f, 161.0f, 0.0f},            // and arrive (the light)
    {3366.0f, -3045.0f, 166.0f, 3.3f}, {3345.0f, -3054.0f, 167.0f, 0.4f}, {3364.0f, -3057.0f, 166.0f, 2.0f},   // warriors
    {3327.076f, -3017.9831f, 171.5497f, 5.777f}, {3313.686f, -3038.0459f, 168.5863f, 0.072f}, {3333.0f, -3052.0f, 175.0f, 0.61f},
    {3380.0f, -3040.0f, 174.0f, 3.3885f}, {3381.0f, -3060.0f, 184.0f, 2.5991f}, {3371.4809f, -3070.0302f, 175.166f, 1.952f},
    {3347.1079f, -3071.3110f, 177.910f, 1.356f}, {3358.7299f, -3075.9846f, 174.794f, 1.575f}};   // the eight archers
struct ErisPost { uint32_t entry; float x, y, z, o; };
constexpr ErisPost kErisPosts[14] = {   // deathPostSpawnPositions: a post and slain peasants round the light, one per death
    {179694, 3355.48f, -3010.68f, 175.212f, 5.06146f}, {179698, 3352.82f, -3007.79f, 177.409f, 2.53072f},
    {179695, 3353.07f, -3009.16f, 176.615f, 3.01941f}, {179699, 3354.08f, -3010.35f, 172.769f, 2.46091f},
    {179696, 3353.87f, -3007.88f, 171.79f, 5.18363f}, {179696, 3353.28f, -3013.75f, 173.584f, 1.20428f},
    {179696, 3353.34f, -3009.84f, 173.532f, 1.98967f}, {179698, 3353.8f, -3009.6f, 175.499f, 0.802851f},
    {179699, 3355.88f, -3014.61f, 173.609f, 5.58505f}, {179699, 3354.33f, -3012.57f, 173.045f, 5.06146f},
    {179696, 3354.29f, -3011.48f, 171.916f, 2.80997f}, {179695, 3354.74f, -3013.16f, 176.816f, 2.61799f},
    {179698, 3355.1f, -3013.5f, 176.482f, 0.139625f}, {179699, 3351.66f, -3007.61f, 175.0f, 4.53786f}};
}  // namespace

void World::ekQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs) {
    swQuestAccepted(quest, giver, nowMs);
    if (quest == 1090 && giver && giver->entry == 4276 && !ekq_.piznik && player_) {   // QuestAccept_npc_piznik: StartEvent
        ekq_.piznik = giver->guid; ekq_.piznikAt = nowMs; ekq_.piznikTimer = 0; ekq_.piznikPhase = 0;
        setFactionOf(*giver, 495);   // FACTION_ESCORT_N_FRIEND_ACTIVE
        giver->reactState = 1;   // AttackStart is refused during the event: he fights back, never starts it
    }
    if (!giver || !player_ || giver->objType != 3 || !giver->alive()) return;
    if (inst_.map == 230 && quest == QUEST_JAIL_BREAK && giver->entry == NPC_MARSHAL_WINDSOR &&
        instData(BRD_JAIL_QUEST_STATE) == 0) {
        setInstData(BRD_JAIL_QUEST_STATE, 1, nowMs);  // vMaNGOS TYPE_QUEST_JAIL_BREAK: IN_PROGRESS
    }
    if (quest == QUEST_BEAT && giver->entry == NPC_BARTLEBY) {   // QuestAccept_npc_bartleby
        ekq_.bartleby = giver->guid;
        setFactionOf(*giver, FACTION_BARTLEBY_ENEMY);
        brain(*giver, nowMs).invincibleHp = std::max<uint32_t>(1, giver->maxHp * 15 / 100);   // (DamageTaken: under 15 % - he gives up)
        ekHostileTo(*giver, *player_);
    }
    if (quest == QUEST_BALANCE && giver->entry == NPC_ERIS) erisBegin(*giver, nowMs);   // QuestAccept_npc_eris_havenfire: BeginEvent
    if ((quest == QUEST_TRIAGE_H || quest == QUEST_TRIAGE_A) && (giver->entry == DOCTOR_ALLIANCE || giver->entry == DOCTOR_HORDE)) {   // BeginEvent
        for (const auto& pt : ekq_.patients) if (Entity* e = entity(pt.guid)) e->despawnMs = nowMs + 1;
        ekq_.patients.clear();
        ekq_.doctor = giver->guid; ekq_.docQuest = quest;
        ekq_.docSummonAt = nowMs + 10000; ekq_.docLastMs = nowMs;
        ekq_.docSummoned = ekq_.docDied = ekq_.docSaved = 0;
    }
    if (quest == QUEST_RISE_OBSIDION && giver->entry == NPC_DYING_ARCH) {   // QuestAccept_npc_dying_archaeologist: StartEvent
        Entity* ob = nearestOfEntry(NPC_OBSIDION, giver->x, giver->y, 100.0f);
        if (ob && ob->alive() && !ekq_.obsRunning) {
            ekq_.obsidion = ob->guid; ekq_.obsRunning = true;
            ekq_.obsNext = SAY_DORIUS1; ekq_.obsTalkAt = nowMs + 5000;
            ekq_.obsSmashAt = nowMs + 8000; ekq_.obsKnockAt = nowMs + 12000;
            Entity* d = summonCreature(NPC_DORIUS_OB, -6460.25f, -1244.86f, 180.36f, 3.04f, 180000, nowMs);
            ekq_.dorius = d ? d->guid : 0;
        }
    }
    if (quest == QUEST_DIPLO_11 && giver->entry == NPC_MIKHAIL && !ekq_.tapokePhase) {   // QuestAccept_npc_mikhail: Start
        if (Entity* t = nearestOfEntry(NPC_TAPOKE, giver->x, giver->y, 20.0f)) {
            if (t->alive()) {
                ekq_.tapoke = t->guid; ekq_.tapokeWp = 0; ekq_.tapokePhase = 1; ekq_.tapokeAt = nowMs + 750;
                castSpell(*t, 6634, t->guid, nullptr, nowMs, true, 0);   // JustStartedEscort: Stealth
            }
        }
    }
    if (quest == QUEST_DIPLO_8 && giver->entry == NPC_DASHEL && !ekq_.dashelPhase) {   // QuestAccept_npc_dashel_stonefist
        ekq_.dashel = giver->guid;
        aiSay(*giver, SAY_DAS_1, -1, player_);
        setFactionOf(*giver, FACTION_DASHEL_FIGHT);
        giver->npcFlags &= ~2u;
        emit(SimEvent::UnitField, giver->guid, 0, UF_NPCFLAGS, (int32_t)giver->npcFlags, 0, 0);
        for (int i = 0; i < 2; ++i) {
            ekq_.thugs[i] = 0;
            if (Entity* t = summonCreature(NPC_THUG, kThugSpawn[i][0], kThugSpawn[i][1], kThugSpawn[i][2], kThugSpawn[i][3], 30000, nowMs)) {
                ekq_.thugs[i] = t->guid;
                t->unitFlags &= ~0x200u;   // (not IMMUNE_TO_NPC)
                ekHostileTo(*t, *player_);
            }
        }
        brain(*giver, nowMs).invincibleHp = std::max<uint32_t>(1, giver->maxHp / 5);   // (DamageTaken: under 20 % - he yields)
        ekHostileTo(*giver, *player_);
        ekq_.dashelPhase = 1;
    }
}

// ---------------------------------------------------------------- The Balance of Light and Shadow (7622)
//   eastern_plaguelands.cpp npc_eris_havenfire + npc_eris_havenfire_peasant: BeginEvent puts eight archers on
//   the hills and the light (179693) at the peasants' destination. Peasant waves at 10 s then every 80 s
//   (12, 12, 12, 13, 16 - the first few of each plagued, Seething Plague on themselves), walking at 1.0 yd/s
//   injured / 1.7 plagued by way of a rally point; warriors 2-6 at a time from 100 s, then every 10-14 s
//   (85 %), threatening every peasant and mostly the player; the archers Shoot a random peasant every
//   3-4.4 s (an archer's hit is urand(80, 105) - applyDamage/engineDamage - and 1 in 11 puts Death's Door on
//   the peasant - ekSpellHit); Eris casts Blessing of Nordrassil at 95 s and every 75-90 s with her heal line.
//   A peasant through: counted, sometimes a line, gone. 50 through completes it; a dead peasant leaves a death
//   post / slain peasant by the light (the first 14), and 15 dead fails it and Eris disappears. In-house: the
//   Cleaner anti-help summon (another player or a pet in sight, or another player's spell on a peasant) is not
//   ported - offline there is no outside help to police, and a companion or pet would trip it by existing.
void World::erisBegin(Entity& eris, uint32_t nowMs) {
    auto& ev = ekq_.eris;
    if (ev.active) return;
    ev = EkQuests::ErisEvent();
    ev.active = true;
    ev.eris = eris.guid;
    ev.peasantAt = nowMs + 10000;
    ev.warriorAt = nowMs + 100000;
    ev.buffAt = nowMs + 95000;
    for (int i = 0; i < 8; ++i) {
        const float* p = kErisPos[5 + i];
        if (Entity* a = summonCreature(NPC_ERIS_ARCHER, p[0], p[1], p[2], p[3], 0, nowMs)) {   // TEMPSUMMON_DEAD_DESPAWN
            ev.archers[i] = a->guid;
            a->sheathState = 2;   // SHEATH_STATE_RANGED
            a->reactState = 1;    // defensive: they shoot peasants on Eris's timer, they do not chase
            a->keepFar = true;
        }
        ev.archerAt[i] = nowMs + 5000;
    }
    for (Entity& o : goPool_)
        if (o.used && o.entry == GO_ERIS_LIGHT && std::hypot(o.x - eris.x, o.y - eris.y) <= 100.0f) ev.light = o.guid;
    if (!ev.light)
        if (Entity* l = summonObject(GO_ERIS_LIGHT, 3327.0f, -2970.0f, 160.034f, 5.2135f, 3600000, nowMs)) ev.light = l->guid;
}

void World::erisEnd(bool complete, bool despawnEris, uint32_t nowMs, bool silent) {
    auto& ev = ekq_.eris;
    if (!ev.active) return;
    Entity* eris = entity(ev.eris);
    if (!silent) {
        if (complete) {
            if (questInLog(QUEST_BALANCE) && !questComplete(QUEST_BALANCE) && !questFailed(QUEST_BALANCE))
                questEventHappens(QUEST_BALANCE);   // AreaExploredOrEventHappens
            if (eris && eris->alive()) aiSay(*eris, 9728, -1, nullptr);   // SAY_ERIS_END
        } else {
            if (questInLog(QUEST_BALANCE) && !questComplete(QUEST_BALANCE) && !questFailed(QUEST_BALANCE))
                failQuest(QUEST_BALANCE);
            if (eris && eris->alive()) aiSay(*eris, rng_.below(2) ? 9648 : 9649, -1, nullptr);   // SAY_ERIS_FAIL_1/2
        }
    }
    // DespawnAll: the peasants, warriors and archers still up, and the death posts
    auto gone = [&](uint64_t guid, bool object) {
        Entity* e = object ? gameObject(guid) : entity(guid);
        if (e && e->used && (object || e->alive())) { e->despawnMs = nowMs + 1; emit(SimEvent::Vanish, e->guid, 0, 0, 0); }
    };
    for (const auto& p : ev.peasants) gone(p.guid, false);
    for (uint64_t g : ev.warriors) gone(g, false);
    for (uint64_t g : ev.archers) if (g) gone(g, false);
    for (uint64_t g : ev.posts) if (g) gone(g, true);
    gone(ev.light, true);
    if (eris) {
        eris->victim = eris->target = 0; eris->threatCount = 0;   // CombatStop
        if (despawnEris && eris->alive() && !despawnUntilRespawn(*eris, nowMs)) eris->despawnMs = nowMs + 1;   // DisappearAndDie
    }
    ev = EkQuests::ErisEvent();
}

void World::tickEris(uint32_t nowMs) {
    auto& ev = ekq_.eris;
    if (!ev.active) return;
    Entity* eris = entity(ev.eris);
    if (!eris || !eris->alive()) { erisEnd(false, false, nowMs, true); return; }   // her AI stops with her; the quest is left as it stands
    auto randomPoint = [&](float cx, float cy, float r, float& x, float& y) {
        const float a = (float)rng_.below(6283) / 1000.0f, d = r * std::sqrt((float)rng_.below(1000) / 1000.0f);
        x = cx + std::cos(a) * d; y = cy + std::sin(a) * d;
    };
    if (nowMs >= ev.peasantAt) {   // NewWave(true)
        ev.peasantAt = nowMs + 80000;
        const int count = ev.wave > 4 ? 0 : ev.wave == 3 ? 13 : ev.wave == 4 ? 16 : 12;   // GenerateWaveNumber
        const int plagued = 1 + (int)rng_.below(4);
        bool yelled = false;
        for (int i = 0; i < count; ++i) {
            const uint32_t entry = i >= plagued ? NPC_PEASANT_INJURED : NPC_PEASANT_PLAGUED;
            float x, y;
            randomPoint(kErisPos[0][0], kErisPos[0][1], 6.0f, x, y);
            Entity* p = summonCreature(entry, x, y, kErisPos[0][2], 0, 0, nowMs);
            if (!p) continue;
            EkQuests::ErisEvent::Peasant ps;
            ps.guid = p->guid;
            ps.cx = 3347.801025f + (float)rng_.below(13);
            ps.cy = -3048.161865f + (float)rng_.below(13);
            ps.dx = 3324.0f + (float)rng_.below(7);
            ps.dy = -2973.0f + (float)rng_.below(7);
            ps.sayAt = nowMs + 10000 + rng_.below(20001);
            ev.peasants.push_back(ps);
            p->speed = entry == NPC_PEASANT_INJURED ? 1.0f : 1.7f;   // MovePoint's velocity, walking
            p->reactState = 0;   // they never fight (SetCombatMovement(false), no MoveInLineOfSight)
            p->keepFar = true;
            p->unitFlags |= 0x1000u;   // UNIT_FLAG_PVP
            emit(SimEvent::UnitField, p->guid, 0, 46, (int32_t)p->unitFlags, 0, 0);
            if (entry == NPC_PEASANT_PLAGUED && data_ && data_->spellInfo(SPELL_SEETHING_PLAGUE))
                castSpell(*p, SPELL_SEETHING_PLAGUE, p->guid, nullptr, nowMs, true, 0);
            if (!yelled) {   // the wave counts, and its first peasant speaks
                yelled = true;
                ++ev.wave;
                aiSay(*p, 9712 + (int32_t)rng_.below(4), -1, nullptr);   // SAY_PEASANT_SPAWN_1..4
            }
        }
    }
    if (nowMs >= ev.warriorAt) {   // NewWave(false), 85 % of the time
        ev.warriorAt = nowMs + 10000 + rng_.below(4001);
        if (rng_.below(7) > 0) {
            const int count = 2 + (int)rng_.below(5);
            for (int i = 0; i < count; ++i) {
                const float* sp = kErisPos[2 + rng_.below(3)];
                float x, y;
                randomPoint(sp[0], sp[1], 5.0f, x, y);
                Entity* w = summonCreature(NPC_ERIS_WARRIOR, x, y, sp[2], 0, 0, nowMs);
                if (!w) continue;
                ev.warriors.push_back(w->guid);
                w->keepFar = true;
                // SetAttackOnPeasantOrPlayer: threat on every living peasant, some on the player,
                // and three times in four he comes for the player outright
                for (const auto& ps : ev.peasants)
                    if (Entity* p = entity(ps.guid); p && p->alive() && !ps.counted)
                        addThreat(*w, p->guid, 100 + (int32_t)rng_.below(101));
                if (player_ && player_->alive()) {
                    addThreat(*w, player_->guid, 50);
                    if (rng_.below(4) > 0) {
                        addThreat(*w, player_->guid, 200);
                        w->victim = w->target = player_->guid;
                    }
                }
            }
        }
    }
    if (nowMs >= ev.buffAt) {   // Blessing of Nordrassil on herself, with her heal line
        if (data_ && data_->spellInfo(SPELL_BLESSING_OF_NORDRASSIL) &&
            castSpell(*eris, SPELL_BLESSING_OF_NORDRASSIL, eris->guid, nullptr, nowMs, false, 0) == 0) {
            aiSay(*eris, 9655, -1, player_);   // SAY_ERIS_HEAL
            ev.buffAt = nowMs + 75000 + rng_.below(15001);
        } else
            ev.buffAt = nowMs + 5000;
    }
    for (int i = 0; i < 8; ++i) {   // the archers Shoot a random living peasant
        if (!ev.archers[i] || nowMs < ev.archerAt[i]) continue;
        Entity* a = entity(ev.archers[i]);
        if (!a || !a->alive()) continue;
        std::vector<Entity*> living;
        for (const auto& ps : ev.peasants)
            if (!ps.counted) if (Entity* p = entity(ps.guid); p && p->alive()) living.push_back(p);
        if (living.empty()) continue;   // no target: the timer stays due, as upstream
        Entity* t = living[rng_.below((uint32_t)living.size())];
        a->o = std::atan2(t->y - a->y, t->x - a->x);
        if (data_ && data_->spellInfo(SPELL_ERIS_SHOOT))
            castSpell(*a, SPELL_ERIS_SHOOT, t->guid, nullptr, nowMs, true, 0);
        ev.archerAt[i] = nowMs + 3000 + rng_.below(1401);
    }
    for (auto& ps : ev.peasants) {
        if (ps.counted) continue;
        Entity* p = entity(ps.guid);
        if (!p || !p->used) { ps.counted = true; continue; }
        if (!p->alive()) {   // SummonedCreatureJustDied: a death post by the light, and the count towards failing
            ps.counted = true;
            if (ev.died < 14) {
                const ErisPost& post = kErisPosts[ev.died];
                if (Entity* o = summonObject(post.entry, post.x, post.y, post.z, post.o, 1200000, nowMs))
                    ev.posts[ev.died] = o->guid;
            }
            if (++ev.died >= 15) { erisEnd(false, true, nowMs); return; }
            continue;
        }
        if (nowMs >= ps.sayAt) {   // a random line, 3 in 30
            const uint32_t r = rng_.below(30);
            if (r < 3) aiSay(*p, r == 0 ? 9682 : r == 1 ? 9680 : 9683, -1, nullptr);
            ps.sayAt = nowMs + 20000 + rng_.below(30001);
        }
        p->victim = p->target = 0; p->threatCount = 0;
        Brain& b = brain(*p, nowMs);
        const float tx = ps.stage == 0 ? ps.cx : ps.dx, ty = ps.stage == 0 ? ps.cy : ps.dy;
        if (std::hypot(p->x - tx, p->y - ty) <= 1.2f) {   // MovementInform(POINT_MOTION_TYPE, ...)
            b.scriptMove = 0;
            if (ps.stage == 0) {
                ps.stage = 1;
            } else {   // through to the light: survived, sometimes a line, gone
                ps.counted = true;
                const uint32_t r = rng_.below(15);
                if (r < 4) aiSay(*p, r == 0 ? 9654 : r == 1 ? 9652 : r == 2 ? 9650 : 9653, -1, nullptr);
                p->despawnMs = nowMs + 1;
                emit(SimEvent::Vanish, p->guid, 0, 0, 0);
                if (++ev.survived >= 50) { erisEnd(true, false, nowMs); return; }
            }
            continue;
        }
        b.scriptMove = 1; b.scriptX = tx; b.scriptY = ty;
        p->speed = p->entry == NPC_PEASANT_INJURED ? 1.0f : 1.7f;
    }
    ev.warriors.erase(std::remove_if(ev.warriors.begin(), ev.warriors.end(),
                                     [&](uint64_t g) { Entity* e = entity(g); return !e || !e->used; }),
                      ev.warriors.end());
}

// npc_piznik (Gerenzo's Orders): three waves of Venture Co. against him; his death fails it.
// D4: EventTimer only advances while he has no victim - the waves and the finish are timed in
// out-of-combat seconds, so a long fight pushes everything back (UpdateAI's else branch).
void World::tickPiznik(uint32_t nowMs) {
    Entity* pz = entity(ekq_.piznik);
    if (!pz || !pz->alive()) {
        if (questInLog(1090) && !questComplete(1090)) failQuest(1090);
        ekq_.piznik = 0; ekq_.piznikPhase = 0; return;
    }
    if (pz->victim) { ekq_.piznikAt = nowMs; return; }   // fighting: the event clock is paused
    ekq_.piznikTimer += nowMs - ekq_.piznikAt;
    ekq_.piznikAt = nowMs;
    auto wave = [&](uint32_t e, float x, float y, float z, float o) {
        if (Entity* m = summonCreature(e, x, y, z, o, 120000, nowMs)) {
            Brain& b = brain(*m, nowMs); b.idleMoving = true; b.idleX = 959.93f; b.idleY = -261.39f;
            m->homeX = 959.931335f; m->homeY = -261.39f; m->homeZ = -5.74659f;
        }
    };
    const uint32_t t = ekq_.piznikTimer;
    if (ekq_.piznikPhase == 0) {   // EVENT_PHASE_INIT: the first wave, on the first out-of-combat update
        wave(3998, 935.6930f, -262.0789f, -2.1552f, 0.5f); wave(4001, 931.6735f, -261.3967f, -2.0203f, 6.5f);
        ekq_.piznikPhase = 1;
    } else if (ekq_.piznikPhase == 1 && t > 60000) {
        wave(3998, 935.6930f, -262.0789f, -2.1552f, 0.5f); wave(4001, 931.6735f, -261.3967f, -2.0203f, 6.5f); wave(3998, 930.4216f, -266.4603f, -1.6689f, 0.5f);
        ekq_.piznikPhase = 2;
    } else if (ekq_.piznikPhase == 2 && t > 120000) {
        wave(3998, 935.6930f, -262.0789f, -2.1552f, 0.5f); wave(4001, 931.6735f, -261.3967f, -2.0203f, 6.5f); wave(4003, 930.4216f, -266.4603f, -1.6689f, 0.5f);
        ekq_.piznikPhase = 3;
    } else if (ekq_.piznikPhase == 3 && t > 180000) {
        if (questInLog(1090)) questEventHappens(1090);
        if (const CreatureTemplate* ct = data_->creature(4276)) setFactionOf(*pz, ct->faction);   // RestoreFaction
        pz->reactState = 2;
        ekq_.piznik = 0; ekq_.piznikPhase = 0;
    }
}

void World::ekQuestRewarded(uint32_t quest, Entity* ender, uint32_t nowMs) {
    if (quest == 553 && player_ && !nearestAlive(2433, -741.982f, -621.186f, 300.0f))   // QuestRewarded_go_helcular_s_grave: Helcular's Remains
        summonCreature(2433, -741.982f, -621.186f, 18.3853f, 2.05043f, 0, nowMs);
    if (quest == 401 && ender && ender->entry == 268 && data_) {   // QuestRewarded_npc_sirra_vonindi: SummonStitches
        Entity* s = ekq_.stitches ? entity(ekq_.stitches) : nullptr;
        auto it = data_->escorts.find(412);
        if (!(s && s->alive()) && nowMs >= ekq_.stitchesFreeAt && it != data_->escorts.end() && !it->second.empty())
            if (Entity* st = summonCreature(412, -10277.63f, 54.27f, 42.2f, 4.22f, 0, nowMs)) {
                st->scale = 2.0f;   // (SetObjectScale: before the client sees him)
                st->keepFar = true;
                ekq_.stitches = st->guid; ekq_.stitchesWp = 0; ekq_.stitchesFought = false; ekq_.watchmen.clear();
                Brain& b = brain(*st, nowMs);   // npc_escortAI::Start: his path, once
                b.path = &it->second.front().path; b.wp = 0; b.pathOnce = true; b.wpWaitUntil = nowMs + 1000;
                b.pathRun = false;
            }
    }
    if (quest == QUEST_STRANGLETHORN_FEVER && ender && ender->entry == NPC_UNBAGWA && !ekq_.unbagwaWave) {   // StartEvent
        ekq_.unbagwa = ender->guid;
        ekq_.unbagwaWave = 1;
        ekq_.unbagwaAt = nowMs + 10000;
        ekq_.apes.clear(); ekq_.apesAlive.clear();
        // D4: StartEvent - the quest-giver mark goes and he stands passive (FACTION_ESCORT_N_NEUTRAL_PASSIVE)
        // while the apes come for him; ResetCreature puts both back when the waves are done.
        ekq_.unbagwaFlags = ender->npcFlags;
        ender->npcFlags &= ~2u;
        emit(SimEvent::UnitField, ender->guid, 0, 147, (int32_t)ender->npcFlags, 0, 0);
        setFactionOf(*ender, 113);
        ender->reactState = 1;   // he answers the apes (their threat is on him), he starts nothing
    }
}

// ---------------------------------------------------------------- Loch Modan (loch_modan.cpp)
// npc_miran WaypointReached 19: two Dark Iron Raiders come for him (the first says its line); all dead - SAY_MIRAN_2
bool World::ekEscortPoint(Entity& npc, uint32_t point, uint32_t nowMs) {
    if (inst_.map == 90 && npc.entry == 7998) return gmWaypoint(npc, point, nowMs);   // Emi Shortfuse's walk (Grubbis)
    if (inst_.map == 230 && instData(BRD_JAIL_QUEST_STATE) == 1) {   // Blackrock Depths' Jailbreak
        if (npc.entry == NPC_MARSHAL_WINDSOR) {
            if (point == 1) aiSay(npc, SAY_WINDSOR_1, -1, nullptr);
            if (point == 7) {
                ek_.brdJailWindsor = npc.guid;
                if (!instData(170562)) {
                    aiSay(npc, SAY_WINDSOR_4_1, -1, player_);
                    emit(SimEvent::Emote, npc.guid, 0, 25, 0, 0, 0);   // point
                }
                if (Entity* dughal = nearestOfEntry(NPC_DUGHAL, npc.x, npc.y, 200.0f)) {
                    dughal->npcFlags |= 1;
                    emit(SimEvent::UnitField, dughal->guid, 0, 147, (int32_t)dughal->npcFlags, 0, 0);
                }
                brain(npc, nowMs).wpWaitUntil = UINT32_MAX;   // waits for Dughal to begin his walk
            }
            if (point == 12) { aiSay(npc, SAY_WINDSOR_6, -1, player_); setInstData(40, 1, nowMs); }
            if (point == 14 && !instData(GO_JAIL_SUPPLY_DOOR)) ekObjectState(GO_JAIL_SUPPLY_DOOR, 0);
            if (point == 16) aiSay(npc, SAY_WINDSOR_9, -1, nullptr);
            if (point == 18) if (Entity* crate = ekObject(GO_JAIL_SUPPLY_CRATE, npc.x, npc.y, 100.0f)) objectGone(*crate, nowMs);
            if (point == 19) {
                npc.hidden = true; emit(SimEvent::Vanish, npc.guid, 0, 0, 0);
                npc.unitFlags |= 0x02000000u; emit(SimEvent::UnitField, npc.guid, 0, 46, (int32_t)npc.unitFlags, 0, 0);
                if (Entity* reginald = summonCreature(NPC_REGINALD_WINDSOR, npc.x, npc.y, npc.z, 3.6f, 0, nowMs)) {
                    setInstData(40, 3, nowMs);
                    if (data_) {
                        auto it = data_->escorts.find(NPC_REGINALD_WINDSOR);
                        if (it != data_->escorts.end() && !it->second.empty()) startEscort(*reginald, it->second.front(), nowMs);
                    }
                }
            }
            return true;
        }
        if (npc.entry == NPC_DUGHAL) {
            if (point == 0) aiSay(npc, SAY_DUGHAL_FREE, -1, player_);
            if (point == 1) setInstData(39, 1, nowMs);
            if (point == 2) setInstData(39, 3, nowMs);
            return true;
        }
        if (npc.entry == NPC_TOBIAS) {
            if (point == 0) aiSay(npc, SAY_TOBIAS_FREE, -1, nullptr);
            if (point == 2) setInstData(41, 1, nowMs);
            if (point == 4) setInstData(41, 3, nowMs);
            return true;
        }
        if (npc.entry == NPC_REGINALD_WINDSOR) {
            if (point == 0) aiSay(npc, SAY_REGINALD_0_1, -1, player_);
            if (point == 1) aiSay(npc, SAY_REGINALD_0_2, -1, nullptr);
            if (point == 7) {
                if (!instData(170568)) { aiSay(npc, SAY_REGINALD_5_1, -1, nullptr); emit(SimEvent::Emote, npc.guid, 0, 25, 0, 0, 0); }
                ek_.brdJailReginald = npc.guid; ek_.brdJailReginaldPause = 7; ek_.brdJailFightStarted = false;
                brain(npc, nowMs).wpWaitUntil = UINT32_MAX;
            }
            if (point == 8) aiSay(npc, SAY_REGINALD_5_2, -1, nullptr);
            if (point == 11) {
                if (!instData(170569)) { aiSay(npc, SAY_REGINALD_7_1, -1, nullptr); emit(SimEvent::Emote, npc.guid, 0, 25, 0, 0, 0); }
                ek_.brdJailReginald = npc.guid; ek_.brdJailReginaldPause = 11; ek_.brdJailFightStarted = false;
                brain(npc, nowMs).wpWaitUntil = UINT32_MAX;
            }
            if (point == 12) aiSay(npc, SAY_REGINALD_7_2, -1, nullptr);
            if (point == 13) aiSay(npc, SAY_REGINALD_7_3, -1, nullptr);
            if (point == 20) {
                if (!instData(170567)) { aiSay(npc, SAY_REGINALD_13_1, -1, nullptr); emit(SimEvent::Emote, npc.guid, 0, 25, 0, 0, 0); }
                ek_.brdJailReginald = npc.guid; ek_.brdJailReginaldPause = 20; ek_.brdJailFightStarted = false;
                brain(npc, nowMs).wpWaitUntil = UINT32_MAX;
            }
            if (point == 21) aiSay(npc, SAY_REGINALD_13_3, -1, nullptr);
            if (point == 23) {
                if (!instData(170566)) { aiSay(npc, SAY_REGINALD_14_1, -1, nullptr); emit(SimEvent::Emote, npc.guid, 0, 25, 0, 0, 0); }
                if (Entity* tobias = nearestOfEntry(NPC_TOBIAS, npc.x, npc.y, 200.0f)) {
                    tobias->npcFlags |= 1;
                    emit(SimEvent::UnitField, tobias->guid, 0, 147, (int32_t)tobias->npcFlags, 0, 0);
                }
                ek_.brdJailReginald = npc.guid; ek_.brdJailReginaldPause = 23;
                brain(npc, nowMs).wpWaitUntil = UINT32_MAX;
            }
            if (point == 24) aiSay(npc, SAY_REGINALD_14_2, -1, player_);
            if (point == 31) aiSay(npc, SAY_REGINALD_20_1, -1, nullptr);
            if (point == 32) { aiSay(npc, SAY_REGINALD_20_2, -1, nullptr); questEventHappens(QUEST_JAIL_BREAK); setInstData(BRD_JAIL_QUEST_STATE, 3, nowMs); }
            return true;
        }
    }
    if (npc.entry == 1379 && point == 19) {
        static const float kAmbush[2][4] = {{-5691.93f, -3745.91f, 319.159f, 2.21f}, {-5706.98f, -3745.39f, 318.728f, 1.04f}};
        ekq_.miran = npc.guid; ekq_.miranRaiders.clear();
        for (const auto& a : kAmbush)
            if (Entity* r = summonCreature(2149, a[0], a[1], a[2], a[3], 0, nowMs)) {
                if (ekq_.miranRaiders.empty()) aiSay(*r, 1936, -1, nullptr);
                ekq_.miranRaiders.push_back(r->guid);
                ekHostileTo(*r, npc);
            }
    }
    if (npc.entry == 4484 && (point == 14 || point == 20 || point == 29)) {   // npc_feero_ironhand: his three ambushes
        auto come = [&](uint32_t entry, float x, float y, float z, float o) -> Entity* {
            Entity* m = summonCreature(entry, x, y, z, o, 0, nowMs);
            if (!m) return nullptr;
            ekq_.ambush.push_back(m->guid);
            if (player_ && player_->alive()) ekHostileTo(*m, *player_);
            return m;
        };
        ekq_.ambushNpc = npc.guid; ekq_.ambush.clear();
        if (point == 14) {   // DoSpawnMob: four Dark Strand Assassins, 30 yd away
            for (int i = 0; i < 4; ++i) { const float a = 1.25f - 3.14159265f / 4 * (float)i; come(3879, npc.x + 30.0f * std::cos(a), npc.y + 30.0f * std::sin(a), npc.z, 0); }
            ekq_.ambushEndText = 1294;
        } else if (point == 20) {   // three Forsaken Scouts, 15 yd away (the second one speaks)
            for (int i = 0; i < 3; ++i) {
                const float a = 0.95f - 3.14159265f / 3 * (float)i;
                if (Entity* m = come(3893, npc.x + 15.0f * std::cos(a), npc.y + 15.0f * std::sin(a), npc.z, 0)) if (i == 1) aiSay(*m, 1309, -1, &npc);
            }
            ekq_.ambushEndText = 1310;
        } else {   // Balizar, Aligar, Caedakar
            static const float kElite[3][4] = {{4243.12f, 108.22f, 38.12f, 3.62f}, {4240.95f, 114.04f, 38.35f, 3.56f}, {4235.78f, 118.09f, 38.08f, 4.12f}};
            static const uint32_t kWho[3] = {3899, 3898, 3900};
            for (int i = 0; i < 3; ++i) if (Entity* m = come(kWho[i], kElite[i][0], kElite[i][1], kElite[i][2], kElite[i][3])) if (i == 0) aiSay(*m, 1313, -1, nullptr);
            ekq_.ambushEndText = 1315; ekq_.feeroYelled = false;
        }
    }
    if (npc.entry == 12277) {   // npc_melizza_brimbuzzle: the Maraudine come; out of the camp, the quest done
        auto near = [&](uint32_t entry, float x, float y, float z, float r) {
            const float a = (float)rng_.below(6283) / 1000.0f, d = r * (float)rng_.below(1001) / 1000.0f;
            if (Entity* m = summonCreature(entry, x + std::cos(a) * d, y + std::sin(a) * d, z, 0, 25000, nowMs)) ekHostileTo(*m, npc);
        };
        if (point == 4) {
            static const float kMar[2][3] = {{-1291.492f, 2644.650f, 111.556f}, {-1306.730f, 2675.163f, 111.561f}};
            for (const auto& p : kMar) for (int j = 0; j < 2; ++j) near(4659, p[0], p[1], p[2], 7.0f);
        } else if (point == 9) {
            for (int i = 0; i < 3; ++i) { near(4660, -1393.194f, 2429.465f, 88.689f, 10.0f); near(4655, -1393.194f, 2429.465f, 88.689f, 10.0f); }
        } else if (point == 12 && questInLog(6132) && !questComplete(6132)) {
            aiSay(npc, 7544, -1, player_);
            questEventHappens(6132);
        }
    }
    return false;   // (its own lines: the escort's actions)
}

// at_huldar_miran (Resupplying the Excavation): the quest done; Saean turns, two Dark Iron Ambushers - all on Miran
void World::ekAreaTriggerWorld(uint32_t id, uint32_t nowMs) {
    if (id != 171 || !player_ || !questInLog(273) || questComplete(273)) return;
    questEventHappens(273);   // (CompleteQuest: done even if they are not there)
    Entity* huldar = nearestOfEntry(2057, player_->x, player_->y, 60.0f);
    Entity* miran = nearestOfEntry(1379, player_->x, player_->y, 60.0f);
    if (!huldar || !huldar->alive() || !miran || !miran->alive() || escortActive(miran->guid)) return;
    if (miran->victim || huldar->victim) return;
    Entity* saean = nearestOfEntry(1380, player_->x, player_->y, 60.0f);
    if (!saean || !saean->alive() || nearestAlive(1981, saean->x, saean->y, 100.0f)) return;
    setFactionOf(*saean, 54);
    static const float kAmb[2][4] = {{-5759.852051f, -3441.279053f, 305.573212f, 2.174024f}, {-5757.629883f, -3437.680908f, 304.265106f, 2.610265f}};
    for (const auto& a : kAmb) if (Entity* m = summonCreature(1981, a[0], a[1], a[2], a[3], 0, nowMs)) ekHostileTo(*m, *miran);
    ekHostileTo(*saean, *miran);
    ekHostileTo(*miran, *saean);
    ekHostileTo(*huldar, *saean);
}

// ---------------------------------------------------------------- The Battle of Darrowshire (eastern_plaguelands.cpp)
// go_darrowshire_trigger (the Relic Bundle at Darrowshire): the Scourge and Darrowshire's defenders fight on for about ten
// minutes - Davil Lightfire against Horgus, Captain Redpath, Marduk the Black, Redpath the Corrupted; Joseph Redpath at the end
namespace {
constexpr float kDarrow[8][4] = {{1500.04f, -3662.67f, 82.832f, 3.70805f}, {1506.17f, -3686.72f, 82.8769f, 5.75945f},
                                 {1512.81f, -3724.64f, 87.12099f, 1.64164f}, {1537.6f, -3677.1f, 88.7f, 3.14884f},
                                 {1484.68f, -3668.74f, 80.6953f, 0.236567f}, {1493.53f, -3695.01f, 80.1347f, 0.264055f},
                                 {1505.28f, -3718.83f, 83.343f, 1.36911f}, {1446.8f, -3694.27f, 76.5966f, 0.401503f}};
constexpr uint32_t kScourge[6] = {10951, 10952, 10953, 10954, 10946, 10938};
constexpr uint32_t kDefenders[5] = {10948, 10949, 10950, 10944, 10937};
bool isOf(uint32_t e, const uint32_t* list, int n) { for (int i = 0; i < n; ++i) if (list[i] == e) return true; return false; }
}

void World::darrowDespawnAll(uint32_t nowMs) {
    for (uint64_t g : ekq_.dsMobs)
        if (Entity* c = entity(g)) if (c->alive() && c->entry != 10936 && c->entry != 10945) c->despawnMs = nowMs + 5000;
    for (uint64_t* g : {&ekq_.dsMarduk, &ekq_.dsRedpath, &ekq_.dsCorrupted, &ekq_.dsDavil, &ekq_.dsHorgus}) {
        if (Entity* c = entity(*g)) if (c->alive()) c->despawnMs = nowMs + 1;
        *g = 0;
    }
    ekq_.dsMobs.clear();
    for (Entity& g : goPool_) if (g.used && g.entry == 177526) g.despawnMs = nowMs + 1;
    ekq_.dsOn = false;
}

void World::tickDarrowshire(uint32_t nowMs) {
    // the trigger: a Relic Bundle put down
    if (!ekq_.dsOn) {
        for (Entity& g : goPool_)
            if (g.used && g.entry == 177526 && g.guid != ekq_.dsTrigger) {
                ekq_.dsTrigger = g.guid; ekq_.dsOn = true;
                ekq_.dsFaction = 0;   // (the defenders: the player's own side, when the quest is on)
                if (player_ && player_->alive() && std::hypot(player_->x - g.x, player_->y - g.y) < 20.0f && questInLog(5721) && !questComplete(5721))
                    ekq_.dsFaction = player_->faction;
                ekq_.dsStep = 0; ekq_.dsPhaseAt = nowMs + 6000;
                for (uint32_t& t : ekq_.dsMob) t = 0;
                ekq_.dsMob[0] = nowMs + 15000; ekq_.dsMob[1] = nowMs + 17000;
                ekq_.dsMobs.clear();
                break;
            }
        if (!ekq_.dsOn) return;
    }
    auto summon = [&](uint32_t entry, float x, float y, float z, float r) -> Entity* {
        const float a = (float)rng_.below(6283) / 1000.0f, d = r * (float)rng_.below(1001) / 1000.0f;
        Entity* c = summonCreature(entry, x + std::cos(a) * d, y + std::sin(a) * d, z, 0, 120000, nowMs);
        if (!c) return nullptr;
        c->keepFar = true;
        ekq_.dsMobs.push_back(c->guid);
        if (isOf(entry, kDefenders, 5) && ekq_.dsFaction) setFactionOf(*c, ekq_.dsFaction);
        return c;
    };
    auto moveTo = [&](Entity* c, int i, bool home) {
        if (!c) return;
        Brain& b = brain(*c, nowMs); b.idleMoving = true; b.idleX = kDarrow[i][0]; b.idleY = kDarrow[i][1];
        if (home) { c->homeX = kDarrow[i][0]; c->homeY = kDarrow[i][1]; c->homeZ = kDarrow[i][2]; }
    };
    auto defenderNear = [&]() -> Entity* {
        Entity* best = nullptr; float bd = 100.0f;
        for (uint64_t g : ekq_.dsMobs) if (Entity* c = entity(g)) if (c->alive() && c->entry == 10948) {
            const float d = std::hypot(c->x - kDarrow[7][0], c->y - kDarrow[7][1]); if (d < bd) { bd = d; best = c; }
        }
        return best;
    };
    auto say = [&](int32_t text) { if (Entity* d = defenderNear()) aiSay(*d, text, -1, nullptr); };
    // SummonedCreatureJustDied
    Entity* horgus = entity(ekq_.dsHorgus); Entity* davil = entity(ekq_.dsDavil);
    Entity* redpath = entity(ekq_.dsRedpath); Entity* corrupted = entity(ekq_.dsCorrupted);
    // D4: the named phase NPCs are TIMED_OR_DEAD summons upstream - their 120 s timer only counts out
    // of combat and resets in combat (TemporarySummon), which is how Redpath survives to his 300-350 s
    // phase. A flat absolute timer despawned him at 120 s and the battle stalled forever (waves kept
    // spawning, Marduk never came). Keep their timers topped up while the battle runs, and treat a
    // phase NPC that is simply gone as a failed battle instead of a stall.
    for (Entity* named : {horgus, davil, redpath, corrupted})
        if (named && named->alive() && named->despawnMs && named->despawnMs < nowMs + 120000) named->despawnMs = nowMs + 120000;
    if ((ekq_.dsDavil && !davil && ekq_.dsStep < 3) || (ekq_.dsRedpath && !redpath && ekq_.dsStep < 5) ||
        (ekq_.dsCorrupted && !corrupted)) { darrowDespawnAll(nowMs); return; }
    if (ekq_.dsHorgus && (!horgus || !horgus->alive())) { say(7368); ekq_.dsHorgus = 0; ekq_.dsStep = 3; ekq_.dsPhaseAt = nowMs + 8000; }
    if (ekq_.dsDavil && davil && !davil->alive() && ekq_.dsStep < 3) { say(7366); darrowDespawnAll(nowMs); return; }
    if (ekq_.dsRedpath && redpath && !redpath->alive() && ekq_.dsStep < 5) { say(7369); darrowDespawnAll(nowMs); return; }
    if (ekq_.dsCorrupted && corrupted && !corrupted->alive()) {   // the Scourge defeated: Joseph Redpath, Davil Crokford
        say(7407);
        if (Entity* j = summonCreature(10936, kDarrow[7][0], kDarrow[7][1], kDarrow[7][2], 0, 600000, nowMs)) ekq_.josephGuid = j->guid;
        summonCreature(10945, 1465.43f, -3678.48f, 78.0816f, 0.0402176f, 120000, nowMs);
        darrowDespawnAll(nowMs);
        return;
    }
    // the battle: the Scourge and the defenders take each other on in reach
    if (((nowMs / 250) & 3) == 0)
        for (uint64_t g : ekq_.dsMobs) {
            Entity* a = entity(g);
            if (!a || !a->alive() || a->victim || !isOf(a->entry, kScourge, 6) || brain(*a, nowMs).inCombat) continue;
            Entity* best = nullptr; float bd = 25.0f;
            for (uint64_t h : ekq_.dsMobs) if (Entity* d = entity(h)) if (d->alive() && isOf(d->entry, kDefenders, 5)) {
                const float dd = std::hypot(d->x - a->x, d->y - a->y); if (dd < bd) { bd = dd; best = d; }
            }
            if (best) { ekHostileTo(*a, *best); if (!best->victim) ekHostileTo(*best, *a); }
        }
    // the waves
    for (int i = 0; i < 7; ++i) {
        if (!ekq_.dsMob[i] || nowMs < ekq_.dsMob[i]) continue;
        switch (i) {
            case 0:   // the Marauding Corpses and Skeletons
                for (int j = 0; j < 3; ++j) for (int k = 0, n = 1 + (int)rng_.below(2); k < n; ++k)
                    summon(rng_.below(2) ? 10951 : 10952, kDarrow[j][0], kDarrow[j][1], kDarrow[j][2], 5.0f);
                ekq_.dsMob[i] = nowMs + 25000; break;
            case 1:   // the Darrowshire Defenders
                for (int j = 4; j < 7; ++j) summon(10948, kDarrow[j][0], kDarrow[j][1], kDarrow[j][2], 5.0f);
                ekq_.dsMob[i] = nowMs + 45000; break;
            case 2:   // the Servants of Horgus (with Davil)
                if (ekq_.dsStep != 2) { ekq_.dsMob[i] = 0; break; }
                for (int j = 0; j < 3; ++j) for (int k = 0, n = 1 + (int)rng_.below(2); k < n; ++k) summon(10953, kDarrow[j][0], kDarrow[j][1], kDarrow[j][2], 5.0f);
                ekq_.dsMob[i] = nowMs + 35000; break;
            case 3:   // the Silverhand Disciples
                if (ekq_.dsStep <= 2) { ekq_.dsMob[i] = 0; break; }
                for (int j = 4; j < 7; ++j) summon(10949, kDarrow[j][0], kDarrow[j][1], kDarrow[j][2], 5.0f);
                ekq_.dsMob[i] = nowMs + 45000; break;
            case 4:   // the Bloodletters
                for (int j = 0; j < 3; ++j) if (Entity* b = summon(10954, kDarrow[3][0], kDarrow[3][1], kDarrow[3][2], 5.0f)) moveTo(b, 5, true);
                ekq_.dsMob[i] = nowMs + 35000; break;
            case 5: {   // the Redpath Militia (one of them shouts)
                if (ekq_.dsStep <= 4) { ekq_.dsMob[i] = 0; break; }
                bool yelled = false;
                for (int j = 4; j < 7; ++j) if (Entity* m = summon(10950, kDarrow[j][0], kDarrow[j][1], kDarrow[j][2], 6.0f)) if (!yelled) { aiSay(*m, 7347 + (int32_t)rng_.below(8), -1, nullptr); yelled = true; }
                ekq_.dsMob[i] = nowMs + 45000; break;
            }
            case 6:   // Davil, Redpath, the Bloodletters patrol the village
                for (uint64_t g : ekq_.dsMobs) if (Entity* c = entity(g))
                    if ((c->entry == 10954 || c->entry == 10944 || c->entry == 10937) && c->alive() && !c->victim && !brain(*c, nowMs).idleMoving) {
                        static const int kPts[4] = {5, 7, 4, 6};
                        moveTo(c, kPts[rng_.below(4)], false);
                    }
                ekq_.dsMob[i] = nowMs + 5000; break;
        }
    }
    // the phases
    if (!ekq_.dsPhaseAt || nowMs < ekq_.dsPhaseAt) return;
    switch (ekq_.dsStep) {
        case 0:   // the first defender runs in
            if (Entity* d = summon(10948, kDarrow[7][0], kDarrow[7][1], kDarrow[7][2], 0)) {
                aiSay(*d, 7358, -1, nullptr);
                moveTo(d, 4, true);
                ekq_.dsPhaseAt = nowMs + 120000 + rng_.below(60001); ekq_.dsStep = 1;
            }
            break;
        case 1:   // Davil Lightfire
            if (Entity* d = summon(10944, kDarrow[7][0], kDarrow[7][1], kDarrow[7][2], 0)) {
                aiSay(*d, 7343, -1, nullptr);
                moveTo(d, 4, true);
                ekq_.dsDavil = d->guid;
                ekq_.dsPhaseAt = nowMs + 60000; ekq_.dsMob[2] = nowMs + 4000; ekq_.dsMob[3] = nowMs + 6000; ekq_.dsMob[6] = nowMs + 10000;
                ekq_.dsStep = 2;
            }
            break;
        case 2: {   // Horgus the Ravager comes for Davil
            if (!davil) break;
            if (horgus && horgus->alive()) { aiSay(*davil, 7346, -1, nullptr); ekq_.dsPhaseAt = 0; break; }
            if (Entity* h = summon(10946, davil->x, davil->y, davil->z, 6.0f)) {
                ekHostileTo(*h, *davil);
                ekq_.dsHorgus = h->guid;
                aiSay(*h, 7344, -1, nullptr);
                ekq_.dsPhaseAt = nowMs + 3000;
            }
            break;
        }
        case 3:   // Horgus slain: Davil goes, Captain Redpath comes
            if (davil && davil->alive()) {
                aiSay(*davil, 7227, -1, nullptr);
                davil->despawnMs = nowMs + 2000; ekq_.dsDavil = 0;
                ekq_.dsPhaseAt = nowMs + 10000;
                break;
            }
            if (Entity* r = summon(10937, kDarrow[7][0], kDarrow[7][1], kDarrow[7][2], 0)) {
                aiSay(*r, 7355, -1, nullptr);
                moveTo(r, 4, true);
                ekq_.dsRedpath = r->guid;
                ekq_.dsPhaseAt = nowMs + 300000 + rng_.below(50001); ekq_.dsStep = 4;
                ekq_.dsMob[4] = nowMs + 4000; ekq_.dsMob[5] = nowMs + 6000;
            }
            break;
        case 4: {   // Marduk the Black: Redpath falls - and rises corrupted
            Entity* marduk = entity(ekq_.dsMarduk);
            if (marduk && marduk->alive()) {
                if (redpath && redpath->alive()) {
                    ekq_.dsStep = 5; ekq_.dsPhaseAt = 0;
                    applyDamage(*marduk, *redpath, redpath->hp + 10, 0, 1, nowMs);
                    if (Entity* c = summon(10938, redpath->x, redpath->y, redpath->z, 0)) {
                        aiSay(*c, 7357, -1, nullptr);
                        ekq_.dsCorrupted = c->guid;
                    }
                }
                break;
            }
            if (redpath && redpath->alive())
                if (Entity* m = summon(10939, redpath->x, redpath->y, redpath->z, 10.0f)) {
                    m->unitFlags |= 0x02000000u | 0x200u; emit(SimEvent::UnitField, m->guid, 0, 46, (int32_t)m->unitFlags, 0, 0);   // (not selectable, immune to NPCs)
                    m->despawnMs = nowMs + 12000;
                    aiSay(*m, 7471, -1, nullptr);
                    ekq_.dsMarduk = m->guid;
                    ekq_.dsPhaseAt = nowMs + 5000;
                }
            break;
        }
        default: break;
    }
}

// npc_joseph_redpath: talked to - the quest's credit, and his last words with Pamela
void World::josephHello(Entity& j, uint32_t nowMs) {
    if (j.entry != 10936 || !questInLog(5721) || questComplete(5721)) return;
    questCredit(10936, j.guid);
    if (!ekq_.josephStep) { ekq_.josephGuid = j.guid; ekq_.josephStep = 1; ekq_.josephAt = nowMs + 30000; }
}

void World::tickJoseph(uint32_t nowMs) {
    Entity* j = entity(ekq_.josephGuid);
    if (!j || !j->alive()) { ekq_.josephStep = 0; return; }
    if (!ekq_.josephStep || nowMs < ekq_.josephAt) return;
    Entity* pam = nearestOfEntry(10926, j->x, j->y, 300.0f);
    auto walk = [&](Entity* c, float x, float y) { if (!c) return; Brain& b = brain(*c, nowMs); b.idleMoving = true; b.idleX = x; b.idleY = y; };
    switch (ekq_.josephStep++) {
        case 1: j->npcFlags &= ~1u; emit(SimEvent::UnitField, j->guid, 0, 147, (int32_t)j->npcFlags, 0, 0); walk(j, 1431.501f, -3684.229f); ekq_.josephAt = nowMs + 8000; break;
        case 2: walk(j, 1434.22f, -3668.756f); ekq_.josephAt = nowMs + 8000; break;
        case 3: aiSay(*j, 7397, -1, nullptr); walk(j, 1438.526f, -3632.733f);
                if (pam) { aiSay(*pam, 7399, -1, nullptr); walk(pam, 1450.733f, -3599.974f); }
                ekq_.josephAt = nowMs + 12000; break;
        case 4: if (pam) { aiSay(*pam, 7400, -1, nullptr); walk(j, pam->x - 1.0f, pam->y); } ekq_.josephAt = nowMs + 8000; break;
        case 5: if (pam) aiSay(*pam, 7401, -1, nullptr); ekq_.josephAt = nowMs + 5000; break;
        case 6: aiSay(*j, 7398, -1, nullptr); ekq_.josephAt = nowMs + 3000; break;
        case 7: if (pam) aiSay(*pam, 7402, -1, nullptr); ekq_.josephAt = nowMs + 4000; break;
        case 8: aiSay(*j, 7403, -1, nullptr); j->npcFlags |= 1u; emit(SimEvent::UnitField, j->guid, 0, 147, (int32_t)j->npcFlags, 0, 0);
                j->despawnMs = nowMs + 6000; if (pam && pam->summoned) pam->despawnMs = nowMs + 4000;
                ekq_.josephStep = 0; break;
        default: ekq_.josephStep = 0; break;
    }
}

// ---------------------------------------------------------------- Stave of the Ancients (the hunters' four demons)
// npc_artorius (Winterspring), npc_solenor (Silithus), npc_klinfran (Burning Steppes), npc_simone_the_inconspicuous
// (Un'Goro): asked to show its real face, the friendly one turns into the demon 10 s later. The demon fights one hunter
// alone: anyone else on its threat list - it goes, and the Cleaner comes for them. 20 minutes idle: it goes
namespace {
struct StaveDemon { uint32_t friendly, demon; float hx, hy, hz, ho; };
constexpr StaveDemon kStave[4] = {{14531, 14535, 7909.71f, -4598.67f, 710.008f, 0.606013f},   // Artorius
                                  {14536, 14530, -7724.21f, 1676.43f, 7.0571f, 4.80044f},     // Nelson / Solenor
                                  {14529, 14534, 0, 0, 0, 0},                                  // Franklin / Klinfran
                                  {14527, 14533, 0, 0, 0, 0}};                                 // Simone
const StaveDemon* staveOf(uint32_t entry) { for (const StaveDemon& d : kStave) if (d.friendly == entry || d.demon == entry) return &d; return nullptr; }
}

const char* World::worldGossipText(const Entity& e) const {
    if (const char* t = swGossipText(e)) return t;
    if (const char* t = mobsGossipText(e)) return t;   // (parity scripts: Threshwackonator's key, Nagmara's potion)
    if (const char* t = silGossipText(e)) return t;    // (parity scripts: Krug Skullsplit's Field Duty Papers)
    if ((e.entry == 14527 || e.entry == 14529) && questInLog(7636) && !questComplete(7636) && !e.victim) return "Show me your real face, demon.";
    return nullptr;
}

bool World::worldGossipSelect(Entity& e, uint32_t nowMs) {
    if (swGossipText(e)) return swGossipSelect(e, nowMs);
    if (mobsGossipText(e) || mobsWildGossipText(e)) return mobsGossipSelect(e, nowMs);
    if (silGossipText(e)) return silGossipSelect(e, nowMs);
    if (!worldGossipText(e)) return false;
    staveBegin(e, nowMs);
    return true;
}

void World::staveBegin(Entity& e, uint32_t nowMs) {   // BeginEvent: it stops, no more gossip; 10 s
    const StaveDemon* d = staveOf(e.entry);
    if (!d || e.entry != d->friendly || !player_) return;
    for (const auto& s : ekq_.stave) if (s.guid == e.guid) return;
    EkQuests::Stave s; s.guid = e.guid; s.transformAt = nowMs + 10000; s.hunter = player_->guid;
    ekq_.stave.push_back(s);
    e.npcFlags = 0; emit(SimEvent::UnitField, e.guid, 0, 147, 0, 0, 0);
    Brain& b = brain(e, nowMs); b.wpWaitUntil = nowMs + 15000; b.idleMoving = false; e.moving = false;
    if (e.entry == 14527) emit(SimEvent::Emote, e.guid, 0, 11, 0, 0, 0);   // (EMOTE_ONESHOT_LAUGH)
}

void World::staveDespawn(EkQuests::Stave& s, Entity& d, bool cleaner, uint32_t nowMs) {   // DemonDespawn
    if (cleaner)
        if (Entity* c = summonCreature(14503, d.x, d.y, d.z, d.o, 20u * 60000u, nowMs)) {
            for (uint8_t i = 0; i < d.threatCount; ++i) if (Entity* u = entity(d.threat[i].who)) if (u->alive()) { addThreat(*c, u->guid, 1); if (!c->victim) ekHostileTo(*c, *u); }
            if (Entity* pr = entity(s.precious)) for (uint8_t i = 0; i < pr->threatCount; ++i) if (Entity* u = entity(pr->threat[i].who)) if (u->alive()) addThreat(*c, u->guid, 1);
        }
    if (Entity* pr = entity(s.precious)) pr->despawnMs = nowMs + 1;
    if (d.summoned) { d.despawnMs = nowMs + 1; return; }
    // a spawn (Artorius, Nelson, Franklin): back to its friendly self at home (its 15 minutes' respawn, at once)
    const StaveDemon* sd = staveOf(d.entry);
    d.victim = d.target = 0; d.threatCount = 0;
    if (sd) { ekUpdateEntry(d, sd->friendly); if (sd->hx != 0) { d.homeX = sd->hx; d.homeY = sd->hy; d.homeZ = sd->hz; } setPosition(d, d.homeX, d.homeY, d.homeZ, sd->ho); }
    brains_.erase(d.guid); chase_.erase(d.guid);
}

void World::tickStave(uint32_t nowMs) {
    for (size_t i = 0; i < ekq_.stave.size();) {
        EkQuests::Stave& s = ekq_.stave[i];
        Entity* e = entity(s.guid);
        auto unhide = [&]() {   // (Simone and Precious back: their respawn, at once)
            for (uint64_t g : {s.hiddenFriend, s.hiddenPet}) if (Entity* h = entity(g)) if (h->hidden) { h->hidden = false; h->npcFlags = data_->creature(h->entry) ? data_->creature(h->entry)->npcFlags : h->npcFlags; emit(SimEvent::Respawn, h->guid, 0, 0, 0); }
        };
        if (!e || !e->alive()) { if (Entity* pr = entity(s.precious)) if (pr->alive()) pr->despawnMs = nowMs + 1; unhide(); ekq_.stave.erase(ekq_.stave.begin() + (long)i); continue; }
        const StaveDemon* d = staveOf(e->entry);
        if (s.transformAt) {   // Transform
            if (nowMs < s.transformAt) { ++i; continue; }
            s.transformAt = 0;
            if (e->entry == 14527) {   // Simone: the Seductress in her place, Precious the Devourer in his
                Entity* dm = summonCreature(14533, e->x, e->y, e->z, e->o, 0, nowMs);
                Entity* pc = nearestOfEntry(14528, e->x, e->y, 100.0f);
                if (!pc) pc = summonCreature(14528, e->x + 1.5f, e->y, e->z, e->o, 0, nowMs);   // (her Reset: Precious at her side)
                if (dm) {
                    s.guid = dm->guid;
                    if (pc) { if (Entity* dv = summonCreature(14538, pc->x, pc->y, pc->z, pc->o, 0, nowMs)) s.precious = dv->guid; if (pc->summoned) pc->despawnMs = nowMs + 1; else { pc->hidden = true; emit(SimEvent::Vanish, pc->guid, 0, 0, 0); s.hiddenPet = pc->guid; } }
                    e->hidden = true; emit(SimEvent::Vanish, e->guid, 0, 0, 0); s.hiddenFriend = e->guid;
                    e = dm;
                }
            } else if (d) {
                ekUpdateEntry(*e, d->demon);
                e->homeX = e->x; e->homeY = e->y; e->homeZ = e->z;
                brains_.erase(e->guid);
                if (e->entry == 14530) castSpell(*e, 23272, e->guid, nullptr, nowMs, true, 0);   // (Soul Flame)
            }
            s.despawnAt = nowMs + 20u * 60000u;
            s.t1 = nowMs + 3000 + rng_.below(3001); s.t2 = nowMs + 3000 + rng_.below(3001);
            if (e->entry == 14530) { s.t1 = nowMs + 3000 + rng_.below(3001); s.t2 = nowMs + 10000 + rng_.below(5001); }
            if (e->entry == 14535) { s.t1 = nowMs + 5000 + rng_.below(3001); s.t2 = nowMs + 7500; }   // D4: Artorius
            if (e->entry == 14534) { s.t1 = nowMs + 5000; }                                            // D4: Klinfran
            ++i; continue;
        }
        // the demon
        if (!e->victim && !brain(*e, nowMs).inCombat) {
            if (nowMs >= s.despawnAt) { staveDespawn(s, *e, false, nowMs); unhide(); ekq_.stave.erase(ekq_.stave.begin() + (long)i); continue; }
            ++i; continue;
        }
        Entity* v = entity(e->victim);
        bool alone = e->threatCount <= 1 && (!v || (v->self && profiles_[0].cls == 3));
        if (Entity* pr = entity(s.precious)) if (pr->threatCount > 1) alone = false;
        if (!alone) { staveDespawn(s, *e, true, nowMs); unhide(); ekq_.stave.erase(ekq_.stave.begin() + (long)i); continue; }
        if (Entity* pr = entity(s.precious)) if (pr->alive() && !pr->victim && v) ekHostileTo(*pr, *v);
        if (e->entry == 14533 && v) {   // Simone the Seductress: Temptress' Kiss, Chain Lightning
            if (nowMs >= s.t1) { castSpell(*e, 23205, v->guid, nullptr, nowMs, false, 0); s.t1 = nowMs + 45000; }
            if (nowMs >= s.t2) { castSpell(*e, 23206, v->guid, nullptr, nowMs, false, 0); s.t2 = nowMs + 8000 + rng_.below(4001); }
        } else if (e->entry == 14535 && v) {   // D4 Artorius the Doombringer: Demonic Frenzy (5-8 s, then 15-20 s), Demonic Doom (7.5 s)
            if (nowMs >= s.t1) { castSpell(*e, 23257, e->guid, nullptr, nowMs, false, 0); s.t1 = nowMs + 15000 + rng_.below(5001); }
            if (nowMs >= s.t2) { castSpell(*e, 23298, v->guid, nullptr, nowMs, false, 0); s.t2 = nowMs + 7500; }
        } else if (e->entry == 14534 && v) {   // D4 Klinfran the Crazed: Demonic Frenzy (5 s, then 15 s; Scorpid Sting removes it)
            if (nowMs >= s.t1) { castSpell(*e, 23257, e->guid, nullptr, nowMs, false, 0); aiSay(*e, 7797, -1, nullptr); s.t1 = nowMs + 15000; }
        } else if (e->entry == 14530 && v) {   // Solenor the Slayer: Creeping Doom, Dreadful Fright (beyond 5 yd)
            if (nowMs >= s.t1) { castSpell(*e, 23589, e->guid, nullptr, nowMs, false, 0); s.t1 = nowMs + 15000; }
            if (nowMs >= s.t2 && std::hypot(v->x - e->x, v->y - e->y) > 5.0f) { castSpell(*e, 23275, v->guid, nullptr, nowMs, false, 0); s.t2 = nowMs + 15000 + rng_.below(5001); }
            if (hasAura(*e, 23272) && hasAura(*e, 13810)) removeAurasOf(*e, 23272, nowMs);   // (Frost Trap puts out the Soul Flame)
        }
        ++i;
    }
    // a demon that died comes back as its friendly self (Creature::Respawn: the spawn's own entry)
    if (((nowMs / 1000) & 7) == 0)
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && !e.summoned && e.alive() && (e.entry == 14535 || e.entry == 14530 || e.entry == 14534)) {
                bool tracked = false; for (const auto& s : ekq_.stave) tracked = tracked || s.guid == e.guid;
                if (!tracked) if (const StaveDemon* sd = staveOf(e.entry)) ekUpdateEntry(e, sd->friendly);
            }
}

// the stings they answer: Serpent Sting (Artorius), Wing Clip (Solenor), Scorpid Sting (Klinfran), Viper Sting (Simone)
void World::staveSpellHit(Entity& t, uint32_t spell, uint32_t nowMs) {
    if (t.entry == 14535 && (spell == 13555 || spell == 25295)) { castSpell(t, 23299, t.guid, nullptr, nowMs, true, 0); aiSay(t, 9786, -1, nullptr); }
    else if (t.entry == 14530 && spell == 14268) { castSpell(t, 23279, t.guid, nullptr, nowMs, true, 0); aiSay(t, 9785, -1, nullptr); }
    else if (t.entry == 14534 && spell == 14277) { removeAurasOf(t, 23257, nowMs); castSpell(t, 23260, t.guid, nullptr, nowMs, true, 0); }
    else if (t.entry == 14533 && spell == 14280) { castSpell(t, 23207, t.guid, nullptr, nowMs, true, 0); aiSay(t, 9762, -1, nullptr); }
}

// ---------------------------------------------------------------- Stitches (duskwood.cpp)
namespace {
struct Watch { uint32_t entry; float x, y, z, o; };
constexpr Watch kWatchman[9] = {{1001, -10912.09f, -394.11f, 41.11f, 5.93f}, {1000, -10909.53f, -397.48f, 41.14f, 5.93f},
                                {1436, -10910.27f, -519.03f, 52.99f, 5.93f}, {1100, -10618.22f, -1185.36f, 28.58f, 5.93f},
                                {1099, -10618.90f, -1182.15f, 28.57f, 5.93f}, {1098, -10616.64f, -1181.67f, 28.49f, 5.93f},
                                {1101, -10615.99f, -1184.56f, 28.46f, 5.93f}, {1203, -10574.31f, -1179.06f, 28.03f, 3.05f},
                                {1204, -10575.13f, -1170.07f, 28.25f, 3.61f}};
}

void World::stitchesDied(Entity& s, uint32_t nowMs) {
    (void)s;
    if (Entity* c = nearestOfEntry(468, -10600.0f, -1100.0f, 3000.0f)) if (c->alive()) aiSay(*c, 93, 14, nullptr);   // TOWNCRIER_YELL_5
    for (uint64_t g : ekq_.watchmen) if (Entity* w = entity(g)) if (w->summoned) w->despawnMs = nowMs + 1;   // DespawnWatchers
    if (Entity* d = ekq_.dodds ? entity(ekq_.dodds) : nullptr) if (d->alive() && !d->victim && data_) {   // Blomberg gone: Dodds back
        if (const CreatureTemplate* t = data_->creature(888)) { setFactionOf(*d, t->faction); d->npcFlags = t->npcFlags; emit(SimEvent::UnitField, d->guid, 0, 147, (int32_t)d->npcFlags, 0, 0); }
    }
    ekq_.watchmen.clear(); ekq_.stitches = 0; ekq_.selkin = 0; ekq_.dodds = 0; ekq_.blombergSayAt = 0;
    ekq_.stitchesFreeAt = nowMs + 10u * 60000u;   // (Sirra: ten minutes before the next)
}

void World::tickStitches(uint32_t nowMs) {
    Entity* s = entity(ekq_.stitches);
    if (!s || !s->alive()) { if (s) stitchesDied(*s, nowMs); else { ekq_.stitches = 0; ekq_.watchmen.clear(); } return; }
    auto crier = [&](int32_t text) { if (Entity* c = nearestOfEntry(468, -10600.0f, -1100.0f, 3000.0f)) if (c->alive()) aiSay(*c, text, 14, nullptr); };
    auto summonWatch = [&](int i) -> Entity* {
        const Watch& w = kWatchman[i];
        Entity* m = summonCreature(w.entry, w.x, w.y, w.z, w.o, 0, nowMs);
        if (m) { ekq_.watchmen.push_back(m->guid); m->keepFar = true; }   // (summoned as active objects, like him)
        return m;
    };
    auto walkTo = [&](Entity* m, float x, float y, float z) {
        if (!m) return;
        Brain& b = brain(*m, nowMs); b.idleMoving = true; b.idleX = x; b.idleY = y;
        m->homeX = x; m->homeY = y; m->homeZ = z;
    };
    Brain& sb = brain(*s, nowMs);
    // his waypoints (WaypointReached)
    while (sb.path && ekq_.stitchesWp < sb.wp) {
        const auto it = data_->escorts.find(412);
        const EscortDef& d = it->second.front();
        const int idx = ekq_.stitchesWp++;
        const uint32_t pid = (size_t)idx < d.pointIds.size() ? d.pointIds[(size_t)idx] : (uint32_t)idx;
        switch (pid) {
            case 10: case 29: aiSay(*s, 277, 14, nullptr); break;   // STITCHES_YELL_1
            case 30: crier(89); break;
            case 31: walkTo(summonWatch(0), -10905.52f, -374.1f, 39.88f);
                     walkTo(summonWatch(1), -10902.211914f, -375.488495f, 40.000954f); ekq_.blombergSayAt = nowMs + 3000; break;
            case 34: if (Entity* c = nearestOfEntry(1436, s->x, s->y, 300.0f)) {   // (Watcher Cutford, if there is one)
                         ekq_.watchmen.push_back(c->guid);
                         if (std::hypot(c->x - s->x, c->y - s->y) > 40.0f) walkTo(c, -10904.632f, -425.087f, 42.189217f);
                         else ekHostileTo(*c, *s);
                     }
                     break;
            case 35: crier(90); break;
            case 39: {   // Watcher Selkin and his three, running his own path
                Entity* l = summonWatch(3);
                for (int i = 4; i <= 6; ++i) summonWatch(i);
                if (l) {
                    ekq_.selkin = l->guid;
                    auto jt = data_->escorts.find(1100);
                    if (jt != data_->escorts.end() && !jt->second.empty()) {
                        Brain& lb = brain(*l, nowMs); lb.path = &jt->second.front().path; lb.wp = 0; lb.pathOnce = true; lb.pathRun = true;
                    }
                }
                break;
            }
            case 61: aiSay(*s, 277, 14, nullptr); summonWatch(7); summonWatch(8); crier(92); break;
            case 65: s->homeX = s->x; s->homeY = s->y; s->homeZ = s->z; s->o = 1.64f; sb.path = nullptr; break;   // Stop: he stays
            default: break;
        }
        if (!sb.path) break;
    }
    // Watcher Blomberg: "Look alive!" - Dodds and Paige come
    if (ekq_.blombergSayAt && nowMs >= ekq_.blombergSayAt) {
        ekq_.blombergSayAt = 0;
        for (uint64_t g : ekq_.watchmen) if (Entity* b = entity(g)) if (b->entry == 1000 && b->alive()) aiSay(*b, 16, -1, nullptr);
        if (Entity* d = nearestOfEntry(888, -10903.0f, -377.5f, 200.0f)) {
            d->npcFlags = 0; emit(SimEvent::UnitField, d->guid, 0, 147, 0, 0, 0);
            setFactionOf(*d, 56);
            walkTo(d, -10903.043945f, -377.539124f, 40.065773f);
            ekq_.dodds = d->guid; ekq_.watchmen.push_back(d->guid);
        }
        if (Entity* pg = nearestOfEntry(499, -10906.0f, -376.0f, 200.0f)) { walkTo(pg, -10906.221680f, -375.957214f, 39.960278f); ekq_.watchmen.push_back(pg->guid); }
    }
    // Selkin's three in formation (4 yd behind him)
    if (Entity* l = ekq_.selkin ? entity(ekq_.selkin) : nullptr) {
        if (l->alive() && !l->victim) {
            int k = 0;
            for (uint64_t g : ekq_.watchmen)
                if (Entity* m = entity(g)) if (m->alive() && !m->victim && m->entry >= 1098 && m->entry <= 1101 && m != l) {
                    const float a = l->o + 3.14159f + (float)(k++ - 1) * 0.7f;
                    walkTo(m, l->x + std::cos(a) * 4.0f, l->y + std::sin(a) * 4.0f, l->z);
                }
        } else if (!l->alive()) { crier(91); ekq_.selkin = 0; }   // KilledUnit (Watcher Selkin)
    }
    // the Night Watch and Stitches take each other on in reach
    for (uint64_t g : ekq_.watchmen)
        if (Entity* w = entity(g)) if (w->alive() && !w->victim && std::hypot(w->x - s->x, w->y - s->y) < 25.0f) {
            ekHostileTo(*w, *s);
            if (!s->victim) ekHostileTo(*s, *w);
        }
    // in a fight: the yell (one in four), Aura of Rot every 3 s
    if (s->victim) {
        if (!ekq_.stitchesFought) { ekq_.stitchesFought = true; if (rng_.below(4) == 0) aiSay(*s, 278, 14, nullptr); }
        if (nowMs >= ekq_.stitchesRotAt) { ekq_.stitchesRotAt = nowMs + 3000; castSpell(*s, 3106, s->victim, nullptr, nowMs, false, 0); }
    } else ekq_.stitchesFought = false;
}

void World::tickEkQuests(uint32_t nowMs) {
    if (!player_ || !data_) return;
    // npc_sickly_critter: 1.5 s after Apply Salve the critter is cured (entry and model by the
    // player's team, the sickly aura off, the quest credited); at 10 s it is gone (ForcedDespawn)
    // and its spawn comes back sickly on the respawn timer.
    for (size_t i = 0; i < ekq_.sickly.size();) {
        auto& sk = ekq_.sickly[i];
        Entity* e = entity(sk.guid);
        if (!e) { ekq_.sickly.erase(ekq_.sickly.begin() + (long)i); continue; }
        if (!sk.done && nowMs >= sk.cureAt) {
            sk.done = true;
            updateCreatureEntry(*e, sk.cured);
            e->displayId = sk.display;   // SetDisplayId: the cured model, whatever the template says
            emit(SimEvent::UnitField, e->guid, 0, 131, (int32_t)e->displayId, 0, 0);
            removeAurasOf(*e, 19502, nowMs);   // SPELL_SICKY_CRITTER_AURA
            questCredit(sk.cured, e->guid);   // RewardPlayerAndGroupAtCast
        }
        if (nowMs >= sk.goneAt) {
            if (e->alive() && !despawnUntilRespawn(*e, nowMs)) e->despawnMs = nowMs + 1;
            ekq_.sickly.erase(ekq_.sickly.begin() + (long)i);
            continue;
        }
        ++i;
    }
    if (ekq_.landmarkFreeAt && nowMs >= ekq_.landmarkFreeAt) {   // (the landmark ready again)
        ekq_.landmarkFreeAt = 0;
        for (Entity& o : goPool_) if (o.used && o.entry == 142189 && o.goState == 0) setObjectState(o, 1);
    }
    if (ekq_.basketFreeAt && nowMs >= ekq_.basketFreeAt) {   // (the basket ready again)
        ekq_.basketFreeAt = 0;
        for (Entity& o : goPool_) if (o.used && o.entry == 179910 && o.goState == 0) setObjectState(o, 1);
    }
    // Bartleby: under 15 % he gives up (AreaExploredOrEventHappens), evades, his faction back
    if (Entity* b = ekq_.bartleby ? entity(ekq_.bartleby) : nullptr) {
        if (!b->alive()) ekq_.bartleby = 0;
        else if (b->hp <= (int32_t)(b->maxHp * 15 / 100) + 1) {
            if (player_->alive()) questEventHappens(QUEST_BEAT);
            Brain& bb = brain(*b, nowMs);
            bb.invincibleHp = 0;
            setFactionOf(*b, data_->creature(NPC_BARTLEBY) ? data_->creature(NPC_BARTLEBY)->faction : 12);
            aiEnterEvade(*b, bb, nowMs);
            ekq_.bartleby = 0;
        } else if (!b->victim && !brain(*b, nowMs).inCombat) {   // (Reset: he lost his fight)
            setFactionOf(*b, data_->creature(NPC_BARTLEBY) ? data_->creature(NPC_BARTLEBY)->faction : 12);
            brain(*b, nowMs).invincibleHp = 0;
            ekq_.bartleby = 0;
        }
    }
    if (ekq_.stitches) tickStitches(nowMs);
    if (ekq_.piznik) tickPiznik(nowMs);
    if (ekq_.eris.active) tickEris(nowMs);
    if (!inst_.map && (ekq_.dsOn || ((nowMs / 500) & 1))) tickDarrowshire(nowMs);
    if (ekq_.josephStep) tickJoseph(nowMs);
    tickStave(nowMs);
    if (!inst_.map) tickStormwind(nowMs);
    if (!ekq_.ambush.empty()) {   // SummonedCreatureJustDied: the last of an ambush; AttackedBy Balizar: Feero's yell
        bool up = false;
        Entity* n = entity(ekq_.ambushNpc);
        for (uint64_t g : ekq_.ambush) if (Entity* r = entity(g)) {
            up = up || r->alive();
            if (n && r->alive() && r->entry == 3899 && r->victim == n->guid && !ekq_.feeroYelled) { ekq_.feeroYelled = true; aiSay(*n, 1499, -1, nullptr); }
        }
        if (!up) { if (n && n->alive()) aiSay(*n, ekq_.ambushEndText, -1, nullptr); ekq_.ambush.clear(); }
    }
    if (!ekq_.miranRaiders.empty()) {   // SummonedCreatureJustDied: the last raider down
        bool up = false;
        for (uint64_t g : ekq_.miranRaiders) if (Entity* r = entity(g)) up = up || r->alive();
        if (!up) { if (Entity* m = entity(ekq_.miran)) if (m->alive()) aiSay(*m, 511, -1, nullptr); ekq_.miranRaiders.clear(); }
    }
    if (ekq_.dashelPhase) tickDashel(nowMs);
    if (ekq_.tapokePhase) tickTapoke(nowMs);
    if (ekq_.doctor) tickTriage(nowMs);
    tickObsidion(nowMs);
    tickOozes(nowMs);
    if (currentMap() == 229) tickUrok(nowMs);
    if (nowMs < ekq_.scanAt) return;
    ekq_.scanAt = nowMs + 1000;
    // D4 The Manor, Ravenholdt (6681): at_ravenholdt credits 13936 on reaching the manor; the trigger
    // id is not in the pack, so credit by proximity to the quest ender's spawn (Fahrad, map 0).
    if (currentMap() == 0 && player_->alive() && !playerGhost && questInLog(6681) && !questComplete(6681) &&
        std::hypot(player_->x - 0.7f, player_->y + 1581.2f) < 50.0f)
        questCredit(13936, 0);
    // D4 All Along the Watchtowers (5097/5098): npc_andorhal_tower credits its entry when a Beacon
    // Torch (176093, summoned by the torch item) stands within 20 yd of the tower.
    if (currentMap() == 0 && player_->alive() &&
        ((questInLog(5097) && !questComplete(5097)) || (questInLog(5098) && !questComplete(5098)))) {
        static const struct { uint32_t entry; float x, y; } kTowers[4] = {
            {10902, 1314.1f, -1305.3f}, {10903, 1467.7f, -1403.5f}, {10904, 1553.5f, -1488.1f}, {10905, 1329.9f, -1588.0f}};
        for (const auto& tw : kTowers)
            for (Entity& g : goPool_)
                if (g.used && g.entry == 176093 && std::hypot(g.x - tw.x, g.y - tw.y) < 20.0f) { questCredit(tw.entry, 0); break; }
    }
    // the Scourge Cauldrons (npc_the_scourge_cauldron::MoveInLineOfSight)
    if (currentMap() == 0)
        for (const Cauldron& c : kCauldrons) {
            // the lord is a timed-or-dead summon: his 10 min does not run out mid-fight
            if (Entity* lord = ekq_.cauldronLord.count(c.dbGuid) ? entity(ekq_.cauldronLord[c.dbGuid]) : nullptr)
                if (lord->alive() && lord->victim && lord->despawnMs && lord->despawnMs < nowMs + 600000)
                    lord->despawnMs = nowMs + 600000;
            if (!((questInLog(c.questA) && !questComplete(c.questA) && !questFailed(c.questA)) ||
                  (questInLog(c.questB) && !questComplete(c.questB) && !questFailed(c.questB)))) continue;
            auto it = data_->spawnByGuid.find(c.dbGuid);
            if (it == data_->spawnByGuid.end()) continue;
            const Spawn& sp = data_->spawns[it->second];
            if (!player_->alive() || playerGhost || player_->flying) continue;   // a corpse/ghost, or a taxi flight over it, calls no lord
            if (std::hypot(player_->x - sp.x, player_->y - sp.y) > 20.0f) continue;
            // D4: MoveInLineOfSight is a sight event (CallAIMoveLOS / IsVisibleForOrDetect): through a
            // wall or a hillside the cauldron never sees you, and a stealthed player it cannot detect
            // does not trigger it either.
            const uint64_t cauldronGuid = 0xF130000000000000ull | ((uint64_t)(sp.entry & 0xFFFFFF) << 24) | (uint64_t)(it->second + 1);
            if (Entity* cauldron = entity(cauldronGuid)) {
                if (!cauldron->alive() || stealthHidden(*cauldron, *player_, nowMs) || !lineOfSight(*cauldron, *player_)) continue;
            } else if (losFn && !losFn(sp.x, sp.y, sp.z + 1.6f, player_->x, player_->y, player_->z + 1.6f)) continue;
            uint32_t& at = ekq_.cauldronAt[c.dbGuid];
            if (at && nowMs < at) continue;
            if (Entity* l = summonCreature(c.lord, sp.x, sp.y, sp.z, 0, 600000, nowMs)) {
                at = nowMs + 600000;   // the cooldown starts on a successful summon, not a failed one (DoDie: respawn at least 600 s)
                ekq_.cauldronLord[c.dbGuid] = l->guid;
                ekHostileTo(*l, *player_);
            }
        }
    // Unbagwa's apes
    if (ekq_.unbagwaWave) {
        Entity* u = entity(ekq_.unbagwa);
        int alive = 0;
        bool despawnedAlive = false;   // SummonedCreatureDespawn: an ape that timed out alive resets the event
        std::vector<EkQuests::ApeSeen> stillAlive;
        for (uint64_t g : ekq_.apes) {
            Entity* a = entity(g);
            if (a && a->alive()) {
                ++alive;
                if (a->victim && a->despawnMs && a->despawnMs < nowMs + 180000) a->despawnMs = nowMs + 180000;   // timed-or-dead
                stillAlive.push_back({g, a->despawnMs});
            }
        }
        // gone before its despawn time is a corpse cleaned up (or out of activation range), not a timeout
        for (const auto& seen : ekq_.apesAlive) if (!entity(seen.guid) && seen.despawnMs && nowMs >= seen.despawnMs) despawnedAlive = true;
        ekq_.apesAlive = stillAlive;
        auto resetUnbagwa = [&]() {   // ResetCreature: quest-giver mark and his own faction back
            if (u && u->alive()) {
                u->npcFlags = ekq_.unbagwaFlags;
                emit(SimEvent::UnitField, u->guid, 0, 147, (int32_t)u->npcFlags, 0, 0);
                if (const CreatureTemplate* ct = data_->creature(NPC_UNBAGWA)) setFactionOf(*u, ct->faction);
                u->reactState = 2;
            }
            ekq_.unbagwaWave = 0; ekq_.apes.clear(); ekq_.apesAlive.clear();
        };
        if (despawnedAlive && u && u->alive()) { resetUnbagwa(); return; }
        if (!u || !u->alive() || ekq_.unbagwaWave > 3) { if (!alive) resetUnbagwa(); return; }
        if (alive) { ekq_.unbagwaAt = nowMs + 10000; return; }
        if (nowMs < ekq_.unbagwaAt) return;
        const int n = ekq_.unbagwaWave == 1 ? 3 : ekq_.unbagwaWave == 2 ? 5 : 6;
        for (int i = 0; i < n; ++i) {
            uint32_t entry = NPC_SILVERBACK;
            if (ekq_.unbagwaWave > 1 && i == n - 1) entry = ekq_.unbagwaWave == 2 ? NPC_KONDA : NPC_MOKK;
            const float dx = (float)rng_.below(600) / 100.0f - 3.0f, dy = (float)rng_.below(600) / 100.0f - 3.0f;
            if (Entity* a = summonCreature(entry, kApes[0] + dx, kApes[1] + dy, kApes[2], kApes[3], 180000, nowMs)) {
                ekq_.apes.push_back(a->guid);
                ekq_.apesAlive.push_back({a->guid, a->despawnMs});
                addThreat(*u, a->guid, 5);   // JustSummoned: his threat on each ape, so he answers them
                ekHostileTo(*a, *u);   // (they come for the witch doctor)
            }
        }
        ++ekq_.unbagwaWave;
        ekq_.unbagwaAt = nowMs + 10000;
    }
}

// npc_obsidionAI: lying broken and out of reach until the event (Reset); Dorius's talk every 6 s, Dorius is Lathoric, his
// line, then the fight
void World::tickObsidion(uint32_t nowMs) {
    if (currentMap() != 0) return;
    Entity* ob = ekq_.obsidion ? entity(ekq_.obsidion) : nullptr;
    if (!ob) {
        if (std::hypot(player_->x + 6461.9f, player_->y + 1254.6f) > 150.0f) return;
        ob = nearestOfEntry(NPC_OBSIDION, -6461.91f, -1254.6f, 30.0f);
        if (!ob) return;
        ekq_.obsidion = ob->guid;
    }
    Brain& b = brain(*ob, nowMs);
    Entity* d = ekq_.dorius ? entity(ekq_.dorius) : nullptr;
    // D4: Dorius/Lathoric is a timed-or-dead summon upstream; his 180 s must not run out mid-talk/fight
    if (d && d->alive() && ekq_.obsRunning && d->despawnMs && d->despawnMs < nowMs + 180000) d->despawnMs = nowMs + 180000;
    if (!ob->alive()) { ekq_.obsRunning = false; return; }
    if (!ekq_.obsRunning || (ekq_.obsRunning && !d && !ob->victim && !b.inCombat)) {   // Reset (and Lathoric gone, the fight not on)
        ekq_.obsRunning = false;
        if (d) d->despawnMs = nowMs + 1;
        ekq_.dorius = 0;
        if (!ob->victim && !b.inCombat) {
            if (ob->standState != 7) setStandState(*ob, 7);
            if (!(ob->unitFlags & 0x100u)) { ob->unitFlags |= 0x100u; emit(SimEvent::UnitField, ob->guid, 0, 46, (int32_t)ob->unitFlags, 0, 0); }
        }
        return;
    }
    if (!ob->victim && !b.inCombat) {   // the talk (out of combat only)
        if (ekq_.obsNext == SAY_LATHORIC1 && d && d->entry != NPC_LATHORIC) ekUpdateEntry(*d, NPC_LATHORIC);
        if (ekq_.obsNext >= SAY_LATHORIC1 && ekq_.obsNext <= SAY_DORIUS6 && nowMs >= ekq_.obsTalkAt) {
            if (d) aiSay(*d, ekq_.obsNext, -1, nullptr);
            ++ekq_.obsNext;
            if (ekq_.obsNext > SAY_DORIUS6) ekq_.obsNext = SAY_LATHORIC1;
            if (ekq_.obsNext == SAY_DORIUS1) ekq_.obsNext += 10;
            ekq_.obsTalkAt = nowMs + 6000;
        }
        if (ekq_.obsNext == SAY_LATHORIC2 && player_->alive()) {   // the talk over: the fight
            setStandState(*ob, 0);
            ob->unitFlags &= ~0x100u; emit(SimEvent::UnitField, ob->guid, 0, 46, (int32_t)ob->unitFlags, 0, 0);
            ekHostileTo(*ob, *player_);
            if (d) { d->unitFlags &= ~0x100u; emit(SimEvent::UnitField, d->guid, 0, 46, (int32_t)d->unitFlags, 0, 0); ekHostileTo(*d, *player_); }
        }
        return;
    }
    if (!ob->victim) return;
    if (nowMs >= ekq_.obsSmashAt) { castSpell(*ob, SPELL_GROUND_SMASH, ob->victim, nullptr, nowMs, false, 0); ekq_.obsSmashAt = nowMs + 8000; }
    if (nowMs >= ekq_.obsKnockAt) { castSpell(*ob, SPELL_KNOCK_AWAY_OB, ob->victim, nullptr, nowMs, false, 0); ekq_.obsKnockAt = nowMs + 12000; }
}

bool World::ekQuestObject(Entity& go, uint32_t nowMs) {
    if (go.entry == 142189) {   // GOHello_go_inconspicuous_landmark (Cuergo's Gold): the pirates come
        if (nowMs < ekq_.landmarkFreeAt || !player_) return true;
        ekq_.landmarkFreeAt = nowMs + 600000;
        setObjectState(go, 0);
        if (questInLog(2882) && !questComplete(2882)) {
            static const uint32_t kPir[3] = {7899, 7901, 7902};
            static const float kAt[5][4] = {{-10119.85f, -4068.36f, 4.55f, 1.35f}, {-10109.80f, -4054.45f, 5.64f, 3.17f}, {-10127.80f, -4047.04f, 4.50f, 5.07f},
                                            {-10113.952148f, -4040.484375f, 5.174251f, 4.300828f}, {-10136.779297f, -4063.175049f, 4.787039f, 0.526417f}};
            for (int i = 0; i < 5; ++i) {
                const uint32_t e = i < 3 ? kPir[i] : kPir[rng_.below(3)];
                if (Entity* m = summonCreature(e, kAt[i][0], kAt[i][1], kAt[i][2], kAt[i][3], 310000, nowMs)) ekHostileTo(*m, *player_);
            }
        }
        return true;
    }
    // D4 GOHello_go_stone_of_binding (blasted_lands.cpp): using a stone calls its servant. The summon
    // spells (10805/10834/10835/10836) are not in the pack, so summon the servant directly.
    {
        static const struct { uint32_t go, servant; } kStones[4] = {
            {141812, 7668}, {141857, 7669}, {141858, 7670}, {141859, 7671}};
        for (const auto& st : kStones) if (go.entry == st.go) {
            if (!player_) return true;
            if (!nearestAlive(st.servant, go.x, go.y, 60.0f))
                if (Entity* m = summonCreature(st.servant, go.x + 2.0f, go.y, go.z, go.o, 600000, nowMs)) ekHostileTo(*m, *player_);
            return true;
        }
    }
    if (go.entry == 179910) {   // GOHello_go_lards_picnic_basket
        if (nowMs < ekq_.basketFreeAt || !player_) return true;
        ekq_.basketFreeAt = nowMs + 300000;
        setObjectState(go, 0);
        for (int i = 0; i < 3; ++i)
            if (Entity* k = summonCreature(14748, player_->x, player_->y, player_->z, 0, 30000, nowMs)) ekHostileTo(*k, *player_);
        return true;
    }
    return false;
}

// go_urok_challengeAI: the Challenge up - the six circles; 3 s later a magus and two enforcers; each dead one another (the
// rune order), the eighth: Urok at the last circle, the circles gone
void World::tickUrok(uint32_t nowMs) {
    Entity* ch = ekq_.urokChallenge ? gameObject(ekq_.urokChallenge) : nullptr;
    if (!ch) {
        ekq_.urokChallenge = 0;
        for (Entity& o : goPool_) if (o.used && o.entry == GO_CHALLENGE_UROK) { ch = &o; break; }
        if (!ch) return;
        ekq_.urokChallenge = ch->guid; ekq_.urokStep = 0; ekq_.urokDead = 0; ekq_.urokAt = nowMs;
        for (auto& g : ekq_.urokOgres) g = 0;
    }
    auto attack = [&](Entity& c) { if (player_ && player_->alive()) ekHostileTo(c, *player_); };
    auto atRune = [&](int rune, uint32_t entry) -> Entity* {
        const float* r = kUrokRunes[rune];
        Entity* c = summonCreature(entry, r[0], r[1], r[2], 0, entry == NPC_UROK ? 0 : 400000, nowMs);
        if (c) attack(*c);
        return c;
    };
    if (ekq_.urokStep == 0) {
        for (int i = 0; i < 6; ++i) {
            const float* r = kUrokRunes[i];
            Entity* g = summonObject(GO_UROK_CIRCLE, r[0], r[1], r[2], r[3], 0, nowMs);
            ekq_.urokRunes[i] = g ? g->guid : 0;
        }
        ekq_.urokStep = 1; ekq_.urokAt = nowMs + 3000;
        return;
    }
    if (ekq_.urokStep == 1) {
        if (nowMs < ekq_.urokAt) return;
        const uint32_t first[3] = {NPC_UROK_MAGUS, NPC_UROK_ENFORCER, NPC_UROK_ENFORCER};
        const int runes[3] = {0, 2, 3};
        for (int i = 0; i < 3; ++i) { Entity* c = atRune(runes[i], first[i]); ekq_.urokOgres[i] = c ? c->guid : 0; }
        ekq_.urokStep = 2;
        return;
    }
    if (ekq_.urokStep == 2) {   // UrokUnderlingDied
        for (int i = 0; i < 3; ++i) {
            Entity* c = ekq_.urokOgres[i] ? entity(ekq_.urokOgres[i]) : nullptr;
            if (!ekq_.urokOgres[i] || (c && c->alive())) continue;
            ekq_.urokOgres[i] = 0;
            ++ekq_.urokDead;
            if (ekq_.urokDead < 8) {
                Entity* n = atRune(kUrokRuneOrder[ekq_.urokDead + 2], rng_.below(2) ? NPC_UROK_MAGUS : NPC_UROK_ENFORCER);
                ekq_.urokOgres[i] = n ? n->guid : 0;
            } else if (ekq_.urokDead == 8) {   // SpawnBoss
                atRune(5, NPC_UROK);
                for (uint64_t g : ekq_.urokRunes) if (Entity* r = gameObject(g)) r->despawnMs = nowMs + 1;
                ekq_.urokStep = 3;
            }
        }
    }
}

// mob_captured_felwood_oozeAI: every 2 s to the nearest Primal Ooze (30 yd) - none: gone; within 5 yd: Merging Oozes
// (Spell::EffectDummy 16032: a Gargantuan Ooze, both oozes gone)
void World::tickOozes(uint32_t nowMs) {
    for (Entity& o : pool_) {
        if (!o.used || o.objType != 3 || o.entry != 10290 || !o.alive() || !o.summoned) continue;
        Entity* pr = nearestOfEntry(6557, o.x, o.y, 30.0f);
        if (!pr || !pr->alive()) { if (o.despawnMs == 0 || o.despawnMs > nowMs + 500) o.despawnMs = nowMs + 1; continue; }
        if (std::hypot(pr->x - o.x, pr->y - o.y) <= 5.0f) {
            summonCreature(9621, o.x, o.y, o.z, o.o, 420000, nowMs);
            o.despawnMs = nowMs + 1;
            pr->hp = 0; pr->dead = true; pr->respawnAtMs = nowMs + 300000;
            emit(SimEvent::Vanish, pr->guid, 0, 0, 0);
            continue;
        }
        Brain& b = brain(o, nowMs);
        b.idleMoving = true; b.idleX = pr->x; b.idleY = pr->y;
    }
}

// Triage: npc_doctorAI::UpdateAI and npc_injured_patientAI
void World::tickTriage(uint32_t nowMs) {
    Entity* doc = entity(ekq_.doctor);
    const bool ally = doc && doc->entry == DOCTOR_ALLIANCE;
    auto end = [&](bool success) {   // EndEvent
        if (questInLog(ekq_.docQuest) && !questComplete(ekq_.docQuest)) { if (success) questEventHappens(ekq_.docQuest); else failQuest(ekq_.docQuest); }
        for (const auto& pt : ekq_.patients) if (Entity* e = entity(pt.guid)) if (!pt.saved) e->despawnMs = nowMs + 1;
        ekq_.patients.clear();
        ekq_.doctor = 0;
    };
    if (!doc || !doc->alive() || !player_->alive() || std::hypot(player_->x - doc->x, player_->y - doc->y) > 100.0f) { end(false); return; }
    if (ekq_.docSummoned >= 21) { end(true); return; }   // (the worst case: 5 dead and 15 saved)
    const uint32_t dt = nowMs > ekq_.docLastMs ? nowMs - ekq_.docLastMs : 0;
    ekq_.docLastMs = nowMs;
    // the wounded: 0.05 health a millisecond until they are bandaged or dead
    for (size_t i = 0; i < ekq_.patients.size();) {
        auto& pt = ekq_.patients[i];
        Entity* e = entity(pt.guid);
        if (!e) { ekq_.patients.erase(ekq_.patients.begin() + (long)i); continue; }
        if (pt.saved) { ++i; continue; }
        pt.hpLeft -= 0.05f * (float)dt;
        e->hp = std::max<int32_t>(1, (int32_t)pt.hpLeft);
        if (pt.hpLeft <= 1.0f) {   // PatientDied
            e->hp = 0; e->dead = true; e->despawnMs = nowMs + 5000;
            emit(SimEvent::Death, e->guid, 0, 0, 0);
            ekq_.patients.erase(ekq_.patients.begin() + (long)i);
            if (++ekq_.docDied > 5) { end(false); return; }
            continue;
        }
        ++i;
    }
    if (nowMs < ekq_.docSummonAt) return;
    ekq_.docSummonAt = nowMs + 10000;
    std::vector<const float*> free;   // GetPatientSpawnPosition: a bunk no one lies on
    const int nb = ally ? 7 : 6;
    for (int k = 0; k < nb; ++k) {
        const float* pos = ally ? kAllianceBunks[k] : kHordeBunks[k];
        bool taken = false;
        for (const auto& pt : ekq_.patients) if (const Entity* e = entity(pt.guid)) taken = taken || (!pt.saved && std::hypot(e->x - pos[0], e->y - pos[1]) < 1.0f);
        if (!taken) free.push_back(pos);
    }
    if (free.empty()) return;
    const float* pos = free[rng_.below((uint32_t)free.size())];
    const uint32_t entry = (ally ? kAllianceSoldiers : kHordeSoldiers)[rng_.below(3)];
    if (Entity* e = summonCreature(entry, pos[0], pos[1], pos[2], pos[3], 0, nowMs)) {
        const float frac = (entry == 12923 || entry == 12938) ? 0.75f : (entry == 12924 || entry == 12936) ? 0.5f : 0.25f;
        e->hp = (int32_t)((float)e->maxHp * frac);
        e->reactState = 0;
        setStandState(*e, 7);   // (face down)
        ekq_.patients.push_back({e->guid, false, (float)e->hp});
        ++ekq_.docSummoned;
    }
}

void World::ekSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs) {
    ghostSpellHit(target, caster, spell, nowMs);
    if (inst_.map == 189 && spell == 28441 && caster.self && target.objType == 3 && target.entry == 3976 && target.alive() &&
        instData(2) == 1 && !ek_.smAshStep) {   // instance_scarlet_monastery: SPELL_AB_EFFECT_000 on Mograine
        ek_.mograine = target.guid;
        ek_.smAshWielder = caster.guid;
        ek_.smAshAt = nowMs + 20;
        ek_.smAshStep = 1;
    }
    if (target.objType == 3 && target.alive() && target.entry >= 14530 && target.entry <= 14535) staveSpellHit(target, spell, nowMs);
    // pack4: npc_eris_havenfire_peasantAI::SpellHit - an archer's Shoot (23073) sometimes puts Death's Door on the peasant
    if (spell == 23073 && target.objType == 3 && target.alive() && (target.entry == 14484 || target.entry == 14485) &&
        !rng_.below(11) && data_ && data_->spellInfo(23127))
        castSpell(target, 23127, target.guid, nullptr, nowMs, true, 0);
    if (spell != SPELL_TRIAGE_BANDAGE || !caster.self || target.objType != 3 || !target.alive()) return;
    for (auto& pt : ekq_.patients) {
        if (pt.guid != target.guid || pt.saved) continue;
        pt.saved = true;   // PatientSaved: up, a line, off to the door
        if (questInLog(ekq_.docQuest) && !questComplete(ekq_.docQuest) && ++ekq_.docSaved >= 15) {
            questEventHappens(ekq_.docQuest);
            for (const auto& o : ekq_.patients) if (Entity* e = entity(o.guid)) if (!o.saved) e->despawnMs = nowMs + 1;
            ekq_.doctor = 0;
        }
        setStandState(target, 0);
        aiSay(target, SAY_DOC[rng_.below(3)], -1, nullptr);
        const bool ally = target.entry == 12936 || target.entry == 12937 || target.entry == 12938;
        Brain& b = brain(target, nowMs);
        b.idleMoving = true; b.idleX = (ally ? kAllianceRunTo : kHordeRunTo)[0]; b.idleY = (ally ? kAllianceRunTo : kHordeRunTo)[1];
        target.despawnMs = nowMs + 8000;
        break;
    }
}

// (ForcedDespawn and back at the inn 2 s later - his own faction again: JustRespawned)
void World::tapokeHome(Entity& t, uint32_t nowMs) {
    emit(SimEvent::Vanish, t.guid, 0, 0, 0);
    t.dead = true; t.hp = 0; t.respawnAtMs = nowMs + 2000;
    if (const CreatureTemplate* ct = data_->creature(NPC_TAPOKE)) t.faction = ct->faction;
    brain(t, nowMs).invincibleHp = 0;
}

// npc_tapoke_slim_jahnAI (an escort the other way: he runs, the player stops him)
void World::tickTapoke(uint32_t nowMs) {
    Entity* t = entity(ekq_.tapoke);
    Entity* fr = ekq_.tapokeFriend ? entity(ekq_.tapokeFriend) : nullptr;
    auto dropFriend = [&]() { if (fr) fr->despawnMs = nowMs + 1; ekq_.tapokeFriend = 0; };
    auto stop = [&]() { dropFriend(); ekq_.tapokePhase = 0; ekq_.tapoke = 0; ekq_.tapokeWp = -1; };
    if (!t || !t->alive()) { stop(); return; }   // (JustDied: the escort failed with him)
    Brain& b = brain(*t, nowMs);
    if (ekq_.tapokePhase == 1) {
        if (!player_->alive() || std::hypot(player_->x - t->x, player_->y - t->y) > 100.0f) {   // (the escort's player gone)
            failQuest(QUEST_DIPLO_11); stop(); return;
        }
        if (t->victim || b.inCombat) {
            if (!fr && t->victim) {   // Aggro: he calls a friend (Call Friends - his guardian)
                if (Entity* f = summonCreature(NPC_SLIMS_FRIEND, t->x + 1, t->y, t->z, t->o, 0, nowMs)) {
                    ekq_.tapokeFriend = f->guid;
                    if (Entity* v = entity(t->victim)) ekHostileTo(*f, *v);
                    aiSay(*t, 5827, -1, nullptr);
                }
            }
            if (t->hp <= (int32_t)(t->maxHp / 5) + 1) {   // DamageTaken: beaten
                if (fr && fr->alive()) { fr->victim = fr->target = 0; fr->threatCount = 0; aiSay(*fr, 5828, -1, nullptr); fr->reactState = 0; }
                setFactionOf(*t, 35);
                t->victim = t->target = 0; t->threatCount = 0;
                b.invincibleHp = 0; b.idleMoving = false;
                ekq_.tapokePhase = 2; ekq_.tapokeAt = nowMs + 2000;
            }
            return;
        }
        if (nowMs < ekq_.tapokeAt || ekq_.tapokeWp < 0) return;
        const float* w = kTapokePath[ekq_.tapokeWp];
        if (std::hypot(t->x - w[0], t->y - w[1]) > 1.5f) { b.idleMoving = true; b.idleX = w[0]; b.idleY = w[1]; return; }
        if (ekq_.tapokeWp == 3) {   // WAYPOINT_MAILBOX: he runs, attackable
            setFactionOf(*t, 189);
            b.invincibleHp = std::max<uint32_t>(1, t->maxHp / 5);
        }
        if (ekq_.tapokeWp == 9) {   // WAYPOINT_GATE: away
            failQuest(QUEST_DIPLO_11);
            tapokeHome(*t, nowMs);
            stop(); return;
        }
        ++ekq_.tapokeWp;
        return;
    }
    if (nowMs < ekq_.tapokeAt) return;
    switch (ekq_.tapokePhase) {   // the talk
        case 2: dropFriend(); aiSay(*t, 1743, -1, nullptr); ekq_.tapokePhase = 3; ekq_.tapokeAt = nowMs + 4000; break;
        case 3: aiSay(*t, 1744, -1, nullptr); ekq_.tapokePhase = 4; ekq_.tapokeAt = nowMs + 6000; break;
        case 4:   // GroupEventHappens; back at the inn (despawned, respawned 2 s on)
            if (player_->alive()) questEventHappens(QUEST_DIPLO_11);
            tapokeHome(*t, nowMs);
            stop();
            break;
        default: stop(); break;
    }
}

// npc_dashel_stonefist: the fight (1); at 20 % he yields - friendly, home, the thugs too (2); at home the talk if the thugs
// stand (3..6), then the quest (7) and he is himself again
void World::tickDashel(uint32_t nowMs) {
    Entity* d = entity(ekq_.dashel);
    auto thug = [&](int i) { Entity* t = ekq_.thugs[i] ? entity(ekq_.thugs[i]) : nullptr; return t && t->alive() ? t : nullptr; };
    auto reset = [&]() {
        if (d) {
            setFactionOf(*d, FACTION_DASHEL);
            d->npcFlags |= 2u;
            emit(SimEvent::UnitField, d->guid, 0, UF_NPCFLAGS, (int32_t)d->npcFlags, 0, 0);
            brain(*d, nowMs).invincibleHp = 0;
        }
        ekq_.dashelPhase = 0; ekq_.dashel = 0;
    };
    if (!d || !d->alive()) {   // (JustDied: the thugs go)
        for (int i = 0; i < 2; ++i) if (Entity* t = thug(i)) t->despawnMs = nowMs + 1;
        ekq_.dashelPhase = 0; ekq_.dashel = 0;
        return;
    }
    Brain& db = brain(*d, nowMs);
    if (ekq_.dashelPhase == 1) {
        // D4: the thugs are timed-or-dead summons; 30 s must not run out mid-fight
        for (int i = 0; i < 2; ++i) if (Entity* t = thug(i)) if (t->despawnMs && t->despawnMs < nowMs + 30000) t->despawnMs = nowMs + 30000;
        if (d->hp <= (int32_t)(d->maxHp / 5) + 1) {   // DamageTaken: he yields
            aiSay(*d, SAY_DAS_2, -1, nullptr);
            setFactionOf(*d, FACTION_FRIENDLY_ALL);
            d->victim = d->target = 0; d->threatCount = 0;
            db.invincibleHp = 0;
            aiEnterEvade(*d, db, nowMs);
            ekq_.thugsAlive = false;
            for (int i = 0; i < 2; ++i)
                if (Entity* t = thug(i)) {
                    setFactionOf(*t, FACTION_FRIENDLY_ALL);
                    t->victim = t->target = 0; t->threatCount = 0;
                    aiEnterEvade(*t, brain(*t, nowMs), nowMs);
                    t->despawnMs = 0;
                    ekq_.thugsAlive = true;
                }
            ekq_.dashelPhase = 2;
        } else if (!d->victim && !db.inCombat) {   // Reset during the fight: the quest failed, the thugs go
            failQuest(QUEST_DIPLO_8);
            for (int i = 0; i < 2; ++i) if (Entity* t = thug(i)) t->despawnMs = nowMs + 1;
            reset();
        }
        return;
    }
    if (ekq_.dashelPhase == 2) {   // JustReachedHome
        if (db.evading || std::hypot(d->x - d->homeX, d->y - d->homeY) > 2.0f) return;
        ekq_.dashelPhase = ekq_.thugsAlive ? 3 : 7;
        ekq_.dashelAt = nowMs + (ekq_.thugsAlive ? 3000 : 1000);
        return;
    }
    if (nowMs < ekq_.dashelAt) return;
    switch (ekq_.dashelPhase) {
        case 3: aiSay(*d, SAY_DAS_3, -1, nullptr); ekq_.dashelPhase = 4; ekq_.dashelAt = nowMs + 3000; break;
        case 4: if (Entity* t = thug(0)) aiSay(*t, SAY_THUG_4, -1, nullptr); ekq_.dashelPhase = 5; ekq_.dashelAt = nowMs + 1500; break;
        case 5: if (Entity* t = thug(1)) aiSay(*t, SAY_THUG_5, -1, nullptr); ekq_.dashelPhase = 6; ekq_.dashelAt = nowMs + 1000; break;
        case 6: case 8: {   // the thugs walk off (1.5 s apart) and are gone 3 s later
            const int i = ekq_.dashelPhase == 6 ? 0 : 1;
            if (Entity* t = thug(i)) {
                Brain& tb = brain(*t, nowMs);
                tb.idleMoving = true; tb.idleX = kThugAway[i][0]; tb.idleY = kThugAway[i][1];
                t->despawnMs = nowMs + 3000;
            }
            ekq_.dashelPhase = i == 0 ? 8 : 7; ekq_.dashelAt = nowMs + (i == 0 ? 1500 : 1000);
            break;
        }
        case 7:   // the quest done (GroupEventHappens), and he is himself again
            if (player_->alive()) questEventHappens(QUEST_DIPLO_8);
            reset();
            break;
        default: break;
    }
}

}  // namespace offline
}  // namespace w3n
