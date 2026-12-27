// offline_ek_dungeons.cpp - the Eastern Kingdoms dungeons' events, ported by hand from vMaNGOS's ScriptDev
// (src/scripts/eastern_kingdoms/...) and, where the 2021 database still names a C++ script the core has since dropped,
// in-house from the script's documented behaviour (marked "in-house"). The instance scripts' data (SET_INST_DATA,
// CONDITION_INSTANCE_DATA) works here as in the Kalimdor dungeons (offline_kalimdor_dungeons.cpp).
//   The Deadmines (instance_deadmines, go_defias_cannon, go_defias_gunpowder, boss_mr_smite): Rhahk'zor, Sneed and Gilnid
//     open their doors; the Defias Cannon blows the Iron Clad Door, Mr. Smite calls the alarm and the pirates at the door
//     run to it; the gunpowder brings an overseer; Mr. Smite stomps at 66 % and 33 %, kneels at his chest and comes back
//     with two axes (Dual Wield), then his hammer (Smite's Hammer).
//   Shadowfang Keep (instance_shadowfang_keep): the prisoners' walk opens the courtyard door (their database scripts set
//     the data), Arugal's four voidwalkers dead open the Sorcerer's Gate, Wolf Master Nandos dead opens Arugal's Lair.
//   Scarlet Monastery (instance_scarlet_monastery; boss_scarlet_commander_mograine / boss_high_inquisitor_whitemane
//     in-house): Mograine's fall opens the High Inquisitor's Door - Whitemane comes, and at half health puts you to sleep
//     and raises him; the cathedral's Scarlets join his fight.
//   Gnomeregan (instance_gnomeregan, boss_thermaplugg, go_gnomeface_button): Thermaplugg's bomb faces - every face he
//     activates drops Walking Bombs until its button is pressed; the final chamber shuts during the fight.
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
constexpr uint32_t kMapSFK = 33, kMapDM = 36, kMapGnome = 90, kMapSM = 189;
constexpr uint32_t NOT_STARTED = 0, IN_PROGRESS = 1, FAIL = 2, DONE = 3, SPECIAL = 4;
constexpr uint32_t UF_FLAGS_ = 46, UF_FACTION_ = 35, UF_NPCFLAGS_ = 147;
constexpr uint32_t FL_PASSIVE = 0x2u, FL_NOT_SELECTABLE = 0x02000000u;
// ---- the Deadmines
constexpr uint32_t DM_RHAHKZOR = 0, DM_SNEED = 1, DM_GILNID = 2, DM_ENDDOOR = 3, DM_GUNPOWDER = 5000;
constexpr uint32_t NPC_MR_SMITE = 646, NPC_SNEED = 643, NPC_RHAHKZOR = 644, NPC_GILNID = 1763, NPC_DEFIAS_OVERSEER = 634,
                   NPC_SNEEDS_SHREDDER = 642;
// remainders 48: the boss-death patrols (creature.guid; linked FLAG_CANT_SPAWN_IF_BOSS_ALIVE, so they
// wait dead until the boss dies - instance_deadmines DelayPatrolSpawn then holds them back a while)
constexpr uint32_t kRhahkPatrol[2] = {79189, 79188}, kSneedPatrol[2] = {79177, 79170};
constexpr uint32_t GO_FACTORY_DOOR = 13965, GO_DOOR_SNEED = 16400, GO_DOOR_GILNID = 16399, GO_IRON_CLAD = 16397, GO_DEFIAS_CANNON = 16398, GO_GUNPOWDER = 17155,
                   GO_SMITE_CHEST = 144111;
constexpr int32_t DM_SAY_ALARM1 = 1148, DM_SAY_ALARM2 = 1149, SMITE_SAY_PHASE_2 = 1344, SMITE_SAY_PHASE_3 = 1345;
constexpr uint32_t SPELL_SMITE_SLAM = 6435, SPELL_SMITE_STOMP = 6432, SPELL_SMITE_HAMMER = 6436, SPELL_NIMBLE_REFLEXES = 6433,
                   SPELL_DUAL_WIELD = 6440, SPELL_THRASH = 3391;
constexpr uint32_t kAlarmRunners[3] = {79289, 79290, 79292};   // (creature.guid: the pirates at the Iron Clad Door)
// ---- Shadowfang Keep
constexpr uint32_t SFK_FREE_NPC = 1, SFK_NANDOS = 4, SFK_VOIDWALKER = 6;
constexpr uint32_t NPC_BARON_SILVERLAINE = 3887, NPC_CMD_SPRINGVALE = 4278, NPC_WOLF_GUARD = 3854;   // remainders 48
constexpr uint32_t GO_COURTYARD_DOOR = 18895, GO_SORCERER_DOOR = 18972, GO_ARUGAL_DOOR = 18971;
// ---- Scarlet Monastery
constexpr uint32_t SM_MOGRAINE_WHITE = 1;
constexpr uint32_t ST_NOT_STARTED = 0, ST_IN_PROGRESS = 1, ST_DIED_ONCE = 2, ST_REVIVED = 3, ST_DONE = 4;
constexpr uint32_t NPC_MOGRAINE = 3976, NPC_WHITEMANE = 3977, GO_INQUISITOR_DOOR = 104600;
constexpr uint32_t kScarletHelpers[6] = {4299, 4300, 4301, 4302, 4303, 4540};   // chaplain, wizard, centurion, champion, abbot, monk
constexpr int32_t SAY_WH_INTRO = 2973;
// ---- Gnomeregan
constexpr uint32_t GN_THERMAPLUGG = 1, GN_VISCOUS_FALLOUT = 2, GN_ELECTROCUTIONER = 3, GN_CROWD_PUMMELER = 4;
constexpr uint32_t NPC_THERMAPLUGG = 7800, NPC_WALKING_BOMB = 7915, GO_FINAL_CHAMBER = 142207;
constexpr uint32_t NPC_VISCOUS_FALLOUT = 7079, NPC_ELECTROCUTIONER = 6235, NPC_CROWD_PUMMELER = 6229;   // remainders 48
constexpr uint32_t kGnomeFaces[6] = {142211, 142210, 142209, 142208, 142213, 142212};
constexpr uint32_t kGnomeButtons[6] = {142214, 142215, 142216, 142217, 142218, 142219};
constexpr int32_t TP_SAY_AGGRO = 6173, TP_SAY_PHASE = 6174, TP_SAY_BOMB = 6176;
constexpr uint32_t SPELL_KNOCK_AWAY = 10101, SPELL_KNOCK_AWAY_AOE = 11130;
constexpr float kBombZ = -316.2625f;
}  // namespace

bool World::ekMap(uint32_t map) { return map == kMapSFK || map == kMapDM || map == kMapGnome || map == kMapSM || ekMap2(map); }
bool World::scriptedMap(uint32_t map) { return kdMap(map) || ekMap(map); }

// ---------------------------------------------------------------- helpers
Entity* World::ekCreatureByDbGuid(uint32_t dbGuid) {
    if (!data_) return nullptr;
    auto it = data_->spawnByGuid.find(dbGuid);
    if (it == data_->spawnByGuid.end()) return nullptr;
    const uint64_t low = (uint64_t)it->second + 1;
    for (Entity& e : pool_) if (e.used && e.objType == 3 && !e.summoned && (e.guid & 0xFFFFFF) == low) return &e;
    return nullptr;
}

// the spawns of an object entry within r yards of (x, y) (all of them: r < 0) take this state - those in the world now and
// those that appear later, until the instance resets
void World::ekObjectState(uint32_t goEntry, uint8_t state, float x, float y, float r) {
    if (!data_) return;
    const uint32_t map = currentMap();
    for (uint32_t i = 0; i < data_->goSpawns.size(); ++i) {
        const GoSpawn& sp = data_->goSpawns[i];
        if (sp.entry != goEntry || (sp.map != 0xFFFF && sp.map != map)) continue;
        if (r >= 0 && std::hypot(sp.x - x, sp.y - y) > r) continue;
        goSpawnState_[map][i] = state;
    }
    for (Entity& o : goPool_)
        if (o.used && o.entry == goEntry && (r < 0 || std::hypot(o.x - x, o.y - y) <= r) && o.goState != state) setObjectState(o, state);
}

Entity* World::ekObject(uint32_t goEntry, float x, float y, float r) {
    Entity* best = nullptr;
    float bd = r;
    for (Entity& o : goPool_) {
        if (!o.used || o.entry != goEntry) continue;
        const float d = std::hypot(o.x - x, o.y - y);
        if (d <= bd) { bd = d; best = &o; }
    }
    return best;
}

void World::ekHostileTo(Entity& e, Entity& who) {
    if (!e.alive()) return;
    e.victim = e.target = who.guid;
    addThreat(e, who.guid, 10);
}

// the instance's dead the hard way: every creature of an entry (spawned in this map) dead or a summon of it gone
bool World::ekAllDead(uint32_t entry) const { return allSpawnsDead(entry); }

// ---------------------------------------------------------------- the hooks
void World::ekEnter(uint32_t nowMs) {
    (void)nowMs;
    ek_ = EKDungeon();
}

void World::ekInstanceData(uint32_t type, uint32_t value, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapDM) {
        if (value != DONE) return;
        if (type == DM_RHAHKZOR) ekObjectState(GO_FACTORY_DOOR, 0, -191.4f, -457.4f, 3.0f);
        if (type == DM_SNEED) ekObjectState(GO_DOOR_SNEED, 0, -290.3f, -537.0f, 3.0f);
        if (type == DM_GILNID) ekObjectState(GO_DOOR_GILNID, 0, -168.5f, -579.9f, 3.0f);
        if (type == DM_ENDDOOR) {   // (the cannon: the door blows, the alarm a second later)
            ekObjectState(GO_IRON_CLAD, 0, -100.5f, -668.8f, 5.0f);
            ek_.dmAlarm = 1; ek_.dmAlarmAt = nowMs + 1000;
        }
    } else if (map == kMapSFK) {
        if (type == SFK_FREE_NPC && value == DONE) ekObjectState(GO_COURTYARD_DOOR, 0);
        if (type == SFK_NANDOS && value == DONE) ekObjectState(GO_ARUGAL_DOOR, 0);
        if (type == SFK_VOIDWALKER && value == DONE) {   // (each voidwalker's death: DONE; the fourth opens the gate)
            const uint32_t n = ++instData_[map][100];
            if (n > 3) ekObjectState(GO_SORCERER_DOOR, 0);
        }
    } else if (map == kMapSM) {
        if (type == SM_MOGRAINE_WHITE) smEventData(value, nowMs);
    } else if (map == kMapGnome) {
        if (type == GN_THERMAPLUGG) {
            if (value == IN_PROGRESS) {
                ekObjectState(GO_FINAL_CHAMBER, 1);
                for (int i = 0; i < 6; ++i) ek_.gnFace[i] = 0;
                gnFace(2, true, nowMs);   // (the third face is always the first)
            } else if (value == DONE || value == FAIL) {
                ekObjectState(GO_FINAL_CHAMBER, 0);
                for (int i = 0; i < 6; ++i) gnFace(i, false, nowMs);
                // instance_gnomeregan::SetData: the bombs are despawned only on FAIL; on DONE they are left standing
                if (value == FAIL)
                    for (uint64_t g : ek_.gnBombs) if (Entity* b = entity(g)) if (b->alive()) b->despawnMs = nowMs + 1;
                ek_.gnBombs.clear();
            }
        }
    } else ekInstanceData2(type, value, nowMs);
}

void World::ekObjectUse(Entity& go, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapDM) {
        if (go.entry == GO_DEFIAS_CANNON && instData(DM_ENDDOOR) != DONE) setInstData(DM_ENDDOOR, DONE, nowMs);
        if (go.entry == GO_GUNPOWDER && !instData(DM_GUNPOWDER)) {   // the overseer comes to see what that was
            instData_[map][DM_GUNPOWDER] = 1;
            if (Entity* o = summonCreature(NPC_DEFIAS_OVERSEER, -130.7757f, -605.4729f, 15.23518f, 5.445427f, 310000, nowMs)) {
                o->homeX = -115.263672f; o->homeY = -617.396118f; o->homeZ = 13.579387f;
                Brain& b = brain(*o, nowMs); b.idleMoving = true; b.idleX = o->homeX; b.idleY = o->homeY;
            }
        }
        return;
    }
    if (map == kMapGnome) {
        for (int i = 0; i < 6; ++i) if (go.entry == kGnomeButtons[i]) gnFace(i, false, nowMs);   // its face stops
        return;
    }
    ekObjectUse2(go, nowMs);
}

void World::ekDied(Entity& e, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapDM) {
        // remainders 48: DelayPatrolSpawn - the patrol is linked to the boss and would spawn at the next
        // update after his death; a respawn time set in the same tick holds it back (45 s / an hour / 4 s)
        auto delayPatrol = [&](const uint32_t (&guids)[2], uint32_t seconds) {
            if (!data_) return;
            for (uint32_t g : guids) {
                auto it = data_->spawnByGuid.find(g);
                if (it == data_->spawnByGuid.end() || it->second >= spawnRespawnAt_.size()) continue;
                if (Entity* patrol = ekCreatureByDbGuid(g); patrol && !patrol->alive())
                    patrol->respawnAtMs = nowMs + seconds * 1000u;
                else if (!ekCreatureByDbGuid(g))
                    spawnRespawnAt_[it->second] = nowMs + seconds * 1000u;
            }
        };
        if (e.entry == NPC_RHAHKZOR) { setInstData(DM_RHAHKZOR, DONE, nowMs); delayPatrol(kRhahkPatrol, 45); }
        if (e.entry == NPC_SNEEDS_SHREDDER) delayPatrol(kSneedPatrol, 3600);   // (Sneed is a summon: his patrol comes after Sneed)
        if (e.entry == NPC_SNEED) { setInstData(DM_SNEED, DONE, nowMs); delayPatrol(kSneedPatrol, 4); }
        if (e.entry == NPC_GILNID) setInstData(DM_GILNID, DONE, nowMs);
        if (e.entry == NPC_MR_SMITE) ek_.smite = 0;
        return;
    }
    if (map == kMapSFK) {
        // remainders 48: OnCreatureDeath - the Wolf Guard patrol shows itself 6 s later (tickShadowfangKeep)
        if (e.entry == NPC_BARON_SILVERLAINE && !ek_.sfkPatrolShown[0]) ek_.sfkPatrolAt[0] = nowMs + 6000;
        if (e.entry == NPC_CMD_SPRINGVALE && !ek_.sfkPatrolShown[1]) ek_.sfkPatrolAt[1] = nowMs + 6000;
        return;
    }
    if (map == kMapSM) {
        if (e.entry == 3975) {   // boss_herod JustDied: his idle Myrmidons go, 20 Trainees, the door open
            for (uint64_t g : ek_.myrmidons) if (Entity* m = entity(g)) if (m->alive() && !m->victim) m->despawnMs = nowMs + 1;
            ek_.myrmidons.clear();
            for (int i = 0; i < 20; ++i)
                if (Entity* t = summonCreature(6575, 1939.18f, -431.58f, 17.09f, 6.22f, 180000, nowMs)) {
                    if (i == 0) aiSay(*t, 2842, -1, nullptr);   // SAY_TRAINEE_SPAWN
                    ek_.trainees.push_back({t->guid, i < 10 ? 1 : 2, 0, nowMs + 1000 + rng_.below(5000)});
                }
            ekObjectState(101854, 0);
        }
        if (e.entry == NPC_MOGRAINE || e.entry == NPC_WHITEMANE) {
            Entity* mo = entity(ek_.mograine);
            Entity* wh = entity(ek_.whitemane);
            const bool moDead = e.entry == NPC_MOGRAINE || !mo || !mo->alive();
            const bool whDead = e.entry == NPC_WHITEMANE || !wh || !wh->alive();
            if (moDead && whDead) setInstData(SM_MOGRAINE_WHITE, ST_DONE, nowMs);
        }
        return;
    }
    if (map == kMapGnome) {
        // remainders 48: OnCreatureDeath - every boss reports DONE, and stays dead for the instance
        // (bossLockoutDone); only Thermaplugg's type was ever set, so the other three could respawn
        if (e.entry == NPC_THERMAPLUGG) setInstData(GN_THERMAPLUGG, DONE, nowMs);
        if (e.entry == NPC_VISCOUS_FALLOUT) setInstData(GN_VISCOUS_FALLOUT, DONE, nowMs);
        if (e.entry == NPC_ELECTROCUTIONER) setInstData(GN_ELECTROCUTIONER, DONE, nowMs);
        if (e.entry == NPC_CROWD_PUMMELER) setInstData(GN_CROWD_PUMMELER, DONE, nowMs);
        if (e.entry == NPC_WALKING_BOMB) ek_.gnBombs.erase(std::remove(ek_.gnBombs.begin(), ek_.gnBombs.end(), e.guid), ek_.gnBombs.end());
        return;
    }
    ekDied2(e, nowMs);
}

void World::ekTick(uint32_t nowMs) {
    if (!player_) return;
    const uint32_t map = inst_.map;
    if (map == kMapDM) tickDeadmines(nowMs);
    else if (map == kMapSFK) tickShadowfangKeep(nowMs);
    else if (map == kMapSM) tickScarletMonastery(nowMs);
    else if (map == kMapGnome) { tickGrubbis(nowMs); tickGnomeregan(nowMs); }
    else ekTick2(nowMs);
}

const char* World::ekGossipText(const Entity& e) const { return ekGossipText2(e); }
bool World::ekGossipSelect(Entity& e, uint32_t nowMs) { return ekGossipSelect2(e, nowMs); }
void World::ekAreaTrigger(uint32_t id, uint32_t nowMs) {
    // vMaNGOS area trigger 2187 runs areatrigger_scripts id 2187, whose START_SCRIPT
    // command starts generic_scripts 1091702 on Aurius (entry 10917).
    if (inst_.map == 329 && id == 2187 && player_ && nowMs >= ek_.strAuriusTriggerAt) {
        if (Entity* aurius = nearestOfEntry(10917, player_->x, player_->y, 30.0f); aurius && aurius->alive()) {
            ek_.strAuriusTriggerAt = nowMs + 30000;
            runDbScript(1, 2187, aurius, player_, nowMs);
        }
        return;
    }
    if (inst_.map == kMapSM && id == 4089 && player_ && hasAura(*player_, 28282) && instData(2) == NOT_STARTED) {
        setInstData(2, IN_PROGRESS, nowMs);   // at_cathedral_entrance: Call of the Ashbringer
        if (Entity* mo = ek_.mograine ? entity(ek_.mograine) : nearestOfEntry(NPC_MOGRAINE, 1153.9f, 1398.4f, 100.0f))
            if (mo->alive()) aiSay(*mo, 12389, -1, player_);
        return;
    }
    ekAreaTrigger2(id, nowMs);
}

// ---------------------------------------------------------------- Shadowfang Keep
// remainders 48 (instance_shadowfang_keep): the two Wolf Guards are created invisible and friendly
// (VISIBILITY_OFF, faction 35) and show themselves, hostile (faction 17), 6 s after Baron Silverlaine
// (respawn delay 7201) / Commander Springvale (7202) die, once. They stood visible and hostile from
// the start, in rooms the player reaches before either boss.
void World::tickShadowfangKeep(uint32_t nowMs) {
    if (!data_) return;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.entry != NPC_WOLF_GUARD || e.summoned || !e.alive()) continue;
        const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
        if (idx < 1 || idx > data_->spawns.size()) continue;
        const uint32_t delay = data_->spawns[idx - 1].respawnMs;
        const int which = delay == 7201000u ? 0 : delay == 7202000u ? 1 : -1;
        if (which < 0) continue;
        if (ek_.sfkPatrolShown[which]) {
            if (e.hidden) { e.hidden = false; emit(SimEvent::Appear, e.guid, 0, 0, 0); }
            if (e.faction != 17) { e.faction = 17; emit(SimEvent::UnitField, e.guid, 0, UF_FACTION_, 17, 0, 0); }
        } else if (ek_.sfkPatrolAt[which] && nowMs >= ek_.sfkPatrolAt[which]) {
            ek_.sfkPatrolShown[which] = true;   // (do it only once)
            e.hidden = false; emit(SimEvent::Appear, e.guid, 0, 0, 0);
            e.faction = 17; emit(SimEvent::UnitField, e.guid, 0, UF_FACTION_, 17, 0, 0);
        } else {
            if (!e.hidden) { e.hidden = true; e.victim = e.target = 0; e.threatCount = 0; emit(SimEvent::Vanish, e.guid, 0, 0, 0); }
            if (e.faction != 35) { e.faction = 35; emit(SimEvent::UnitField, e.guid, 0, UF_FACTION_, 35, 0, 0); }
        }
    }
}

// ---------------------------------------------------------------- the Deadmines
void World::tickDeadmines(uint32_t nowMs) {
    // the Iron Clad Door's alarm: Mr. Smite's two lines, the pirates by the door run to it and then come for you
    if (ek_.dmAlarm && nowMs >= ek_.dmAlarmAt) {
        Entity* smite = nearestOfEntry(NPC_MR_SMITE, -22.8f, -797.3f, 200.0f);
        if (ek_.dmAlarm == 1) {
            if (smite) aiSay(*smite, DM_SAY_ALARM1, -1, nullptr);
            for (uint32_t g : kAlarmRunners)
                if (Entity* r = ekCreatureByDbGuid(g)) if (r->alive() && !r->victim) {
                    Brain& b = brain(*r, nowMs); b.idleMoving = true; b.idleX = -99.6611f; b.idleY = -671.071655f;
                    r->homeX = -99.6611f; r->homeY = -671.071655f; r->homeZ = 7.42241f;
                }
            ek_.dmAlarm = 2; ek_.dmAlarmAt = nowMs + 15000;
        } else {
            if (smite) aiSay(*smite, DM_SAY_ALARM2, -1, nullptr);
            for (uint32_t g : kAlarmRunners)
                if (Entity* r = ekCreatureByDbGuid(g)) if (r->alive() && !r->victim) ekHostileTo(*r, *player_);
            ek_.dmAlarm = 0;
        }
    }
    // Mr. Smite (boss_mr_smite): at 66 % and 33 % War Stomp, to his chest, a new weapon, back into the fight
    Entity* s = ek_.smite ? entity(ek_.smite) : nullptr;
    if (!s) {
        s = nearestOfEntry(NPC_MR_SMITE, player_->x, player_->y, 120.0f);
        if (!s || !s->alive()) return;
        ek_.smite = s->guid; ek_.smitePhase = 1; ek_.smiteStep = 0;
    }
    if (!s->alive()) { ek_.smite = 0; return; }
    Brain& b = brain(*s, nowMs);
    // boss_mr_smite: Thrash is phase 2 only and Smite Slam phase 3 only (EVENT_THRASH / EVENT_SLAM, scheduled in
    // PhaseEquipEnd) - the extracted spell list would cast each once in phase 1, so this port owns them instead
    b.spells.erase(std::remove_if(b.spells.begin(), b.spells.end(),
                                  [](const Brain::Spell& sp) { return sp.e && (sp.e->spell == SPELL_THRASH || sp.e->spell == SPELL_SMITE_SLAM); }),
                   b.spells.end());
    if (!s->victim && !ek_.smiteStep) {   // (Reset: out of the fight he is himself again)
        if (ek_.smitePhase != 1 && !b.inCombat) {
            ek_.smitePhase = 1;
            removeAurasOf(*s, SPELL_DUAL_WIELD, nowMs); removeAurasOf(*s, SPELL_SMITE_HAMMER, nowMs);
            loadDefaultEquipment(*s, s->summoned ? -1 : (int)(s->guid & 0xFFFFFF) - 1);   // Reset: LoadEquipment(equipment_id, true)
            sendVirtualItems(*s);
        }
        return;
    }
    const int hpPct = (int)((int64_t)s->hp * 100 / std::max<uint32_t>(1, s->maxHp));
    if (!ek_.smiteStep && ((ek_.smitePhase == 1 && hpPct < 66) || (ek_.smitePhase == 2 && hpPct < 33))) {
        castSpell(*s, SPELL_SMITE_STOMP, s->guid, nullptr, nowMs, true, 0);
        ek_.smiteVictim = s->victim;
        b.scriptMove = 2;   // (AttackStop: he holds)
        if (ek_.smitePhase == 1) { ek_.smiteStep = 1; ek_.smiteAt = nowMs + 2000; }   // (the line 2 s later, the chest at 5)
        else { aiSay(*s, SMITE_SAY_PHASE_3, -1, nullptr); emit(SimEvent::Emote, s->guid, 0, 15, 0, 0, 0); ek_.smiteStep = 2; ek_.smiteAt = nowMs + 3000; }
        return;
    }
    if (!ek_.smiteStep && ek_.smitePhase > 1 && s->victim && nowMs >= ek_.smiteSpellAt) {   // EVENT_THRASH (6-16 s) / EVENT_SLAM (6-15 s)
        if (ek_.smitePhase == 2) { castSpell(*s, SPELL_THRASH, s->guid, nullptr, nowMs, true, 0); ek_.smiteSpellAt = nowMs + 6000 + rng_.below(10001); }
        else { castSpell(*s, SPELL_SMITE_SLAM, s->victim, nullptr, nowMs, false, 0); ek_.smiteSpellAt = nowMs + 6000 + rng_.below(9001); }
    }
    if (!ek_.smiteStep || nowMs < ek_.smiteAt) return;
    switch (ek_.smiteStep) {
        case 1:   // EVENT_SAY_PHASE_2
            aiSay(*s, SMITE_SAY_PHASE_2, -1, nullptr);
            emit(SimEvent::Emote, s->guid, 0, 21, 0, 0, 0);   // (applaud)
            ek_.smiteStep = 2; ek_.smiteAt = nowMs + 3000;
            break;
        case 2: {   // to the chest
            Entity* chest = ekObject(GO_SMITE_CHEST, s->x, s->y, 150.0f);
            const float cx = chest ? chest->x : 2.69086f, cy = chest ? chest->y : -781.633f;
            b.scriptMove = 1; b.scriptX = cx - 1.5f; b.scriptY = cy;
            ek_.smiteStep = 3; ek_.smiteAt = nowMs + 500;
            break;
        }
        case 3:   // there: he kneels at it (or gives up walking after 8 s)
            if (b.scriptMove == 1 && nowMs < ek_.smiteAt + 8000) return;
            b.scriptMove = 2;
            setStandState(*s, 8);   // (kneel)
            if (ek_.smitePhase == 1) { removeAurasOf(*s, SPELL_NIMBLE_REFLEXES, nowMs); castSpell(*s, SPELL_DUAL_WIELD, s->guid, nullptr, nowMs, true, 0); }
            ek_.smiteStep = 4; ek_.smiteAt = nowMs + 3000;
            break;
        case 4:   // PhaseEquipProcess: below 33 % his hammer (10756, off hand emptied), else the two axes (2183 in each hand)
            if (hpPct < 33) {
                setVirtualItem(*s, 0, 10756); setVirtualItem(*s, 1, 0); setVirtualItem(*s, 2, 0);
                removeAurasOf(*s, SPELL_DUAL_WIELD, nowMs); castSpell(*s, SPELL_SMITE_HAMMER, s->guid, nullptr, nowMs, true, 0);
            } else {
                setVirtualItem(*s, 0, 2183); setVirtualItem(*s, 1, 2183); setVirtualItem(*s, 2, 0);
            }
            sendVirtualItems(*s);
            setStandState(*s, 0);
            ek_.smiteStep = 5; ek_.smiteAt = nowMs + 1000;
            break;
        case 5: {   // PhaseEquipEnd: back at whoever he hated most
            ek_.smitePhase = hpPct < 33 ? 3 : 2;
            ek_.smiteStep = 0;
            b.scriptMove = 0;
            Entity* v = entity(ek_.smiteVictim);
            if (!v || !v->alive()) v = player_;
            ekHostileTo(*s, *v);
            ek_.smiteSpellAt = nowMs + (ek_.smitePhase == 2 ? 4000 : 5000);
            break;
        }
        default: ek_.smiteStep = 0; break;
    }
}

// ---------------------------------------------------------------- Scarlet Monastery: Mograine and Whitemane
// (instance_scarlet_monastery: the fight itself - his fall at 1 HP, her Deep Sleep at half health, the resurrection - is
// the database's EventAI since 2023; this is the instance script's part of it)
void World::smEventData(uint32_t value, uint32_t nowMs) {
    Entity* mo = entity(ek_.mograine);
    Entity* wh = entity(ek_.whitemane);
    const uint32_t was = ek_.smState;
    ek_.smState = value;
    if (value == ST_NOT_STARTED && ((mo && !mo->alive()) || (wh && !wh->alive()))) {   // one of them already dead: no second go
        for (Entity* x : {mo, wh}) if (x && x->alive()) { emit(SimEvent::Vanish, x->guid, 0, 0, 0); x->dead = true; x->respawnAtMs = 0; }
        instData_[inst_.map][SM_MOGRAINE_WHITE] = ek_.smState = ST_DONE;
        return;
    }
    if (value == ST_IN_PROGRESS || value == ST_NOT_STARTED) {
        ekObjectState(GO_INQUISITOR_DOOR, 1);
        if (value == ST_NOT_STARTED && was == ST_DIED_ONCE && wh && wh->alive()) {   // she was on her way to him: back to the start
            wh->dead = true; wh->hp = 0;
            respawn(*wh, nowMs);
            brains_.erase(wh->guid); chase_.erase(wh->guid);
        }
        if (value == ST_IN_PROGRESS && mo && mo->victim)   // the cathedral's Scarlets within 82 yd join him
            if (Entity* v = entity(mo->victim))
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.alive() && !e.victim && std::hypot(e.x - mo->x, e.y - mo->y) < 82.0f &&
                        std::find(std::begin(kScarletHelpers), std::end(kScarletHelpers), e.entry) != std::end(kScarletHelpers))
                        ekHostileTo(e, *v);
    } else if (value == ST_DIED_ONCE) {
        ekObjectState(GO_INQUISITOR_DOOR, 0);
        if (wh && wh->alive()) {   // her yell, and she runs to him (MovePoint 100: her EventAI takes it from there)
            aiSay(*wh, SAY_WH_INTRO, -1, nullptr);
            if (mo) { Brain& b = brain(*wh, nowMs); b.idleMoving = true; b.idleX = mo->x; b.idleY = mo->y; b.movePoint = 100; }
        }
    } else if (value == ST_REVIVED) {   // SetInCombatWithZone
        for (Entity* x : {mo, wh})
            if (x && x->alive() && !x->victim && player_ && player_->alive()) { brain(*x, nowMs).evading = false; ekHostileTo(*x, *player_); }
    }
}

// InstanceData::GetData64 of a creature: Scarlet Monastery's DATA_MOGRAINE (2) / DATA_WHITEMANE (3); the scripts that ask
// another instance by a creature's entry (Blackwing Lair's Nefarius) get the nearest of it
Entity* World::instDataCreature(uint32_t id, const Entity& near) {
    if (const uint64_t guid = instData64(id))   // SET_INST_DATA64 stored this creature (or object)
        if (Entity* e = entity(guid)) return e;
    if (inst_.map == kMapSM && (id == 2 || id == 3)) {
        tickScarletMonastery(0);
        return entity(id == 2 ? ek_.mograine : ek_.whitemane);
    }
    if (id > 1000) return nearestOfEntry(id, near.x, near.y, 500.0f);
    return nullptr;
}

void World::tickScarletMonastery(uint32_t nowMs) {
    if (ek_.smAshStep && nowMs >= ek_.smAshAt) {
        Entity* mo = entity(ek_.mograine);
        Entity* highlord = entity(ek_.smAshHighlord);
        switch (ek_.smAshStep) {
            case 1:   // the player proc: kneel and summon Alexandros
                if (mo && mo->alive()) setStandState(*mo, 8);
                if (Entity* h = summonCreature(16062, 1034.9252f, 1399.0653f, 27.393204f, 6.257957f, 400000, nowMs)) {
                    ek_.smAshHighlord = h->guid; highlord = h;
                    setFactionOf(*h, 35); h->displayId = 16180;
                    emit(SimEvent::UnitField, h->guid, 0, 131, 16180, 0, 0);
                    castSpell(*h, 28688, h->guid, nullptr, nowMs, true, 0);
                    h->homeX = 1150.3911f; h->homeY = 1398.723f; h->homeZ = 32.54613f;
                    Brain& b = brain(*h, nowMs); b.idleMoving = true; b.idleX = h->homeX; b.idleY = h->homeY;
                }
                ek_.smAshAt = nowMs + 2500; ek_.smAshStep = 2; break;
            case 2:
                if (mo && mo->alive()) aiSay(*mo, 12390, -1, entity(ek_.smAshWielder));
                ek_.smAshAt = nowMs + 46000; ek_.smAshStep = 3; break;
            case 3:
                if (highlord && highlord->alive()) aiSay(*highlord, 12469, -1, nullptr);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 4; break;
            case 4:
                if (mo && mo->alive()) setStandState(*mo, 0);
                ek_.smAshAt = nowMs + 2000; ek_.smAshStep = 5; break;
            case 5:
                if (mo && mo->alive()) aiSay(*mo, 12470, -1, nullptr);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 6; break;
            case 6:
                if (highlord && highlord->alive()) aiSay(*highlord, 12471, -1, nullptr);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 7; break;
            case 7:
                if (highlord && highlord->alive()) emit(SimEvent::Emote, highlord->guid, 0, 6, 0, 0, 0);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 8; break;
            case 8:
                if (highlord && highlord->alive()) emit(SimEvent::Emote, highlord->guid, 0, 25, 0, 0, 0);
                ek_.smAshAt = nowMs + 3000; ek_.smAshStep = 9; break;
            case 9:
                if (highlord && highlord->alive()) emit(SimEvent::Emote, highlord->guid, 0, 15, 0, 0, 0);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 10; break;
            case 10:
                if (mo && mo->alive()) aiSay(*mo, 12472, -1, nullptr);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 11; break;
            case 11:
                if (highlord && highlord->alive()) castSpell(*highlord, 28697, mo ? mo->guid : 0, nullptr, nowMs, true, 0);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 12; break;
            case 12:
                if (highlord && highlord->alive()) aiSay(*highlord, 12473, -1, nullptr);
                ek_.smAshAt = nowMs + 4000; ek_.smAshStep = 13; break;
            default:
                if (highlord) highlord->despawnMs = nowMs + 1;
                ek_.smAshHighlord = ek_.smAshWielder = 0; ek_.smAshAt = 0; ek_.smAshStep = 0;
                break;
        }
    }
    // Herod: his Myrmidons on his pull (four, idle by the door); joining him once his target leaves the armory; gone again
    // when he resets
    Entity* hd = ek_.herod ? entity(ek_.herod) : nullptr;
    if (!hd && player_) if (Entity* h = nearestOfEntry(3975, 1965.09f, -431.61f, 150.0f)) {
        hd = h; ek_.herod = h->guid;
        ek_.herodWwUntil = 0; ek_.herodWw = ek_.herodEnraged = ek_.herodAggro = false;
    }
    if (hd && hd->alive()) {
        const bool fighting = hd->victim != 0;
        // boss_herod's own fight, over the extracted spell list (its timers match the script):
        // Rushing Charge on the pull and afterwards only at a victim beyond melee + 10 yd (the
        // list cast it in melee too), Whirlwind roots him for its 11 s with his line (he chased
        // you spinning, and kept cleaving through it), Frenzy at half health gets its line as
        // well as the extracted emote
        Brain& hb = brain(*hd, nowMs);
        if (fighting && !ek_.herodAggro) {
            ek_.herodAggro = true;
            aiTryCast(*hd, hd, 8260, 0, 100, nowMs);   // SPELL_RUSHINGCHARGE, Aggro
        }
        if (!fighting && !hb.inCombat) {   // Reset / EnterEvadeMode
            ek_.herodAggro = ek_.herodEnraged = ek_.herodWw = false;
            ek_.herodWwUntil = 0;
            hb.combatMovement = hb.meleeAttack = true;
        }
        if (fighting) {
            Entity* v = entity(hd->victim);
            const bool rushWanted = v && std::hypot(hd->x - v->x, hd->y - v->y) > meleeReachOf(*hd, *v) + 10.0f;
            bool rushListed = false;
            for (const Brain::Spell& sp : hb.spells) if (sp.e && sp.e->spell == 8260) rushListed = true;
            if (!rushWanted && rushListed)
                hb.spells.erase(std::remove_if(hb.spells.begin(), hb.spells.end(),
                                               [](const Brain::Spell& sp) { return sp.e && sp.e->spell == 8260; }),
                                hb.spells.end());
            else if (rushWanted && !rushListed && data_)
                if (const CreatureAIInfo* ai = data_->creatureAIInfo(3975); ai && ai->spellList)
                    if (auto it = data_->spellLists.find(ai->spellList); it != data_->spellLists.end())
                        for (const AISpellEntry& s : it->second)
                            if (s.spell == 8260) hb.spells.push_back({&s, 0});   // (its timer stayed expired in melee)
            const bool ww = hasAura(*hd, 8989);   // SPELL_WHIRLWIND
            if (ww && !ek_.herodWw) {
                ek_.herodWw = true;
                ek_.herodWwUntil = nowMs + 11000;   // m_uiRootTimer
                aiSay(*hd, 6534, -1, nullptr);   // SAY_WHIRLWIND
                hb.combatMovement = hb.meleeAttack = false;
                hb.castingDelay = 11000;   // UpdateAI returns: his other timers wait too
                hd->moving = false;
            }
            if (!ek_.herodEnraged && hasAura(*hd, 8269)) {   // SPELL_FRENZY, once at half health
                ek_.herodEnraged = true;
                aiSay(*hd, 6195, -1, nullptr);   // SAY_ENRAGE (the emote rides the extracted event)
            }
        }
        if (ek_.herodWw && nowMs >= ek_.herodWwUntil) {
            ek_.herodWw = false;
            ek_.herodWwUntil = 0;
            hb.combatMovement = hb.meleeAttack = true;
        }
        if (fighting && ek_.myrmidons.empty())
            for (int i = 0; i < 4; ++i)
                if (Entity* m = summonCreature(4295, 1926.03f + ((float)rng_.below(600) - 300.0f) / 100.0f, -370.61f + ((float)rng_.below(600) - 300.0f) / 100.0f,
                                               18.0f, 0.05f, 0, nowMs)) ek_.myrmidons.push_back(m->guid);
        if (fighting) {
            if (std::hypot(hd->x - 1965.09f, hd->y + 431.61f) > 32.0f)   // EngageMyrmidons
                if (Entity* v = entity(hd->victim))
                    for (uint64_t g : ek_.myrmidons) if (Entity* m = entity(g)) if (m->alive() && !m->victim) ekHostileTo(*m, *v);
        } else if (!ek_.myrmidons.empty() && !brain(*hd, nowMs).inCombat) {   // EnterEvadeMode: DespawnMyrmidons
            for (uint64_t g : ek_.myrmidons) if (Entity* m = entity(g)) if (m->alive() && !m->victim) m->despawnMs = nowMs + 1;
            ek_.myrmidons.clear();
        }
    }
    // the Trainees: 1-6 s, then down the hall (two files) - fighting what they meet
    static const float kFile1[7][2] = {{1946.43f, -435.96f}, {1952.83f, -447.51f}, {1965.59f, -451.15f}, {1982.69f, -441.51f},
                                       {1978.06f, -428.55f}, {1971.45f, -419.63f}, {1964.35f, -418.63f}};
    static const float kFile2[7][2] = {{1940.26f, -434.45f}, {1953.06f, -416.11f}, {1965.37f, -412.15f}, {1980.91f, -421.01f},
                                       {1979.14f, -434.86f}, {1972.04f, -442.57f}, {1964.69f, -444.22f}};
    for (size_t i = 0; i < ek_.trainees.size();) {
        auto& tr = ek_.trainees[i];
        Entity* t = entity(tr.guid);
        if (!t || !t->alive()) { ek_.trainees.erase(ek_.trainees.begin() + (long)i); continue; }
        ++i;
        // mob_scarlet_trainee: under 15 % health in a fight, he flees (once)
        if (!tr.fled && t->victim && t->maxHp && t->hp * 100 < (int32_t)t->maxHp * 15) {
            tr.fled = true;
            fleeForAssistance(*t, brain(*t, nowMs), nowMs, false);
            continue;
        }
        if (nowMs < tr.startAt || t->victim || tr.step > 7) continue;
        const float* pt = tr.step == 7 ? nullptr : (tr.group == 1 ? kFile1 : kFile2)[tr.step];
        const float tx = pt ? pt[0] : 1965.04f, ty = pt ? pt[1] : -431.73f;
        Brain& b = brain(*t, nowMs);
        if (std::hypot(t->x - tx, t->y - ty) < 1.5f) { ++tr.step; continue; }
        if (!b.idleMoving) { b.idleMoving = true; b.idleX = tx; b.idleY = ty; }
    }
    // Arcanist Doan (boss_arcanist_doan, remainders 32 D1): the extracted list had his
    // Polymorph / Silence / Arcane Explosion timers but not the Arcane Bubble at half
    // health, the fire detonation that follows it, or his timers waiting while the
    // bubble is up. Hand-run the rotation; timers rearm landed or not, as upstream.
    // The 9435 fire spell is absent from the shipped pack (EK_SPELLS carries it for
    // the converter-bundle rebuild), so the detonation lands with that rebuild
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 6487) continue;
        kdStripExtracted(e, 13323, nowMs);
        kdStripExtracted(e, 8988, nowMs);
        kdStripExtracted(e, 9433, nowMs);
        if (e.victim) {
            if (!ek_.doanPolyAt) {
                ek_.doanPolyAt = nowMs + 20000;
                ek_.doanSilenceAt = nowMs + 15000;
                ek_.doanExplAt = nowMs + 3000;
                ek_.doanShielded = ek_.doanDetonate = false;
            }
            if (ek_.doanShielded && ek_.doanDetonate) {
                aiSay(e, 6200, -1, nullptr);   // SAY_BURN_IN_FIRE
                aiTryCast(e, &e, 9435, 0, 100, nowMs);
                ek_.doanDetonate = false;
            }
            if (!hasAura(e, 9438)) {   // inside the bubble his other timers wait
                if (!ek_.doanShielded && e.maxHp && e.hp * 2 <= (int32_t)e.maxHp && !busyCasting(e)) {
                    aiTryCast(e, &e, 9438, 0, 100, nowMs);
                    ek_.doanDetonate = true;
                    ek_.doanShielded = true;
                }
                if (nowMs >= ek_.doanPolyAt) {
                    std::vector<Entity*> cand;
                    for (int i = 0; i < e.threatCount; ++i)
                        if (Entity* t = entity(e.threat[i].who); t && t->alive() && t->guid != e.victim) cand.push_back(t);
                    if (!cand.empty()) aiTryCast(e, cand[rng_.below((uint32_t)cand.size())], 13323, 0, 100, nowMs);
                    ek_.doanPolyAt = nowMs + 20000;
                }
                if (nowMs >= ek_.doanSilenceAt) {
                    if (Entity* v = entity(e.victim)) aiTryCast(e, v, 8988, 0, 100, nowMs);
                    ek_.doanSilenceAt = nowMs + 15000 + rng_.below(5001);
                }
                if (nowMs >= ek_.doanExplAt) {
                    if (Entity* v = entity(e.victim)) aiTryCast(e, v, 9433, 0, 100, nowMs);
                    ek_.doanExplAt = nowMs + 8000;
                }
            }
        } else if (!e.threatCount) {
            ek_.doanPolyAt = ek_.doanSilenceAt = ek_.doanExplAt = 0;
            ek_.doanShielded = ek_.doanDetonate = false;
        }
        break;
    }
    // Houndmaster Loksey (boss_houndmaster_loksey, remainders 32 D1): only Bloodlust
    // was extracted - he never released a hound. The summon is on the pull (Aggro),
    // Bloodlust every 20 s, rearming landed or not
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 3974) continue;
        kdStripExtracted(e, 6742, nowMs);
        if (e.victim) {
            if (!ek_.lokAggro) {
                ek_.lokAggro = true;
                ek_.lokBloodAt = nowMs + 20000;
                aiTryCast(e, &e, 17164, 0, 100, nowMs);   // Summon Scarlet Hound
            }
            if (nowMs >= ek_.lokBloodAt) {
                aiTryCast(e, &e, 6742, 0, 100, nowMs);
                ek_.lokBloodAt = nowMs + 20000;
            }
        } else if (!e.threatCount) { ek_.lokAggro = false; ek_.lokBloodAt = 0; }
        break;
    }
    // High Inquisitor Fairbanks (boss_high_inquisitor_fairbanks, remainders 32 D1):
    // his database spell list is a different set entirely, so none of his script
    // rotation ran. Strip that list and hand-run the script: Curse of Blood, Fear at
    // a random non-victim, Sleep on his victim, Dispel Magic at a random attacker,
    // and under 25 % a Heal on its timer plus one Power Word: Shield. Timers rearm
    // landed or not (the script's Dispel/Heal timer-variable slips are not reproduced)
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.entry != 4543) continue;
        kdStripExtracted(e, 8053, nowMs);
        kdStripExtracted(e, 8814, nowMs);
        kdStripExtracted(e, 9613, nowMs);
        kdStripExtracted(e, 12470, nowMs);
        if (e.victim) {
            if (!ek_.fairCurseAt) {
                ek_.fairCurseAt = nowMs + 10000;
                ek_.fairDispelAt = nowMs + 20000;
                ek_.fairFearAt = nowMs + 40000;
                ek_.fairHealAt = nowMs + 30000;
                ek_.fairSleepAt = nowMs + 30000;
                ek_.fairShielded = false;
            }
            const bool low = e.maxHp && e.hp * 4 <= (int32_t)e.maxHp;
            if (low && !busyCasting(e) && nowMs >= ek_.fairHealAt) {
                aiTryCast(e, &e, 12039, 0, 100, nowMs);
                ek_.fairHealAt = nowMs + 30000;
            }
            if (nowMs >= ek_.fairFearAt) {
                std::vector<Entity*> cand;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive() && t->guid != e.victim) cand.push_back(t);
                if (!cand.empty()) aiTryCast(e, cand[rng_.below((uint32_t)cand.size())], 12096, 0, 100, nowMs);
                ek_.fairFearAt = nowMs + 40000;
            }
            if (nowMs >= ek_.fairSleepAt) {
                if (Entity* v = entity(e.victim)) aiTryCast(e, v, 8399, 0, 100, nowMs);
                ek_.fairSleepAt = nowMs + 30000;
            }
            if (!ek_.fairShielded && low) {
                aiTryCast(e, &e, 11647, 0, 100, nowMs);
                ek_.fairShielded = true;
            }
            if (nowMs >= ek_.fairDispelAt) {
                std::vector<Entity*> cand;
                for (int i = 0; i < e.threatCount; ++i)
                    if (Entity* t = entity(e.threat[i].who); t && t->alive()) cand.push_back(t);
                if (!cand.empty()) aiTryCast(e, cand[rng_.below((uint32_t)cand.size())], 15090, 0, 100, nowMs);
                ek_.fairDispelAt = nowMs + 30000;
            }
            if (nowMs >= ek_.fairCurseAt) {
                if (Entity* v = entity(e.victim)) aiTryCast(e, v, 8282, 0, 100, nowMs);
                ek_.fairCurseAt = nowMs + 25000;
            }
        } else if (!e.threatCount) {
            ek_.fairCurseAt = ek_.fairDispelAt = ek_.fairFearAt = ek_.fairHealAt = ek_.fairSleepAt = 0;
            ek_.fairShielded = false;
        }
        break;
    }
    if (!ek_.mograine || !entity(ek_.mograine)) if (Entity* m = nearestOfEntry(NPC_MOGRAINE, 1153.9f, 1398.4f, 400.0f)) ek_.mograine = m->guid;
    if (!ek_.whitemane || !entity(ek_.whitemane)) if (Entity* w = nearestOfEntry(NPC_WHITEMANE, 1202.1f, 1399.1f, 400.0f)) ek_.whitemane = w->guid;
}


// ---------------------------------------------------------------- Gnomeregan: Blastmaster Emi Shortfuse and Grubbis
// (gnomeregan.cpp npc_blastmaster_emi_shortfuse + instance_gnomeregan: the phases tick only out of combat, the walk is her
// 19 script_waypoint points, the charges are the four Explosive Charge objects, two for each cave-in)
namespace {
constexpr uint32_t NPC_EMI = 7998, NPC_GRUBBIS = 7361, NPC_CHOMPER = 6215, NPC_CD_BURROWER = 6206, NPC_CD_AMBUSHER = 6207;
constexpr uint32_t GO_CAVE_IN_NORTH = 146085, GO_CAVE_IN_SOUTH = 146086, GO_CHARGE = 144065, GO_RED_ROCKET = 103820;
constexpr uint32_t GN_GRUBBIS = 0;
constexpr int32_t EM_START = 4050, EM_INTRO_1 = 4051, EM_INTRO_2 = 4052, EM_INTRO_3 = 4129, EM_INTRO_4 = 4130, EM_LOOK_1 = 4131, EM_HEAR_1 = 4132,
    EM_AGGRO_1 = 5161, EM_AGGRO_2 = 5164, EM_CHARGE_1 = 4133, EM_CHARGE_2 = 4134, EM_BLOW_1_10 = 4135, EM_BLOW_1_5 = 4136, EM_BLOW_1 = 4137,
    EM_FINISH_1 = 4206, EM_LOOK_2 = 4207, EM_HEAR_2 = 4208, EM_CHARGE_3 = 4209, EM_CHARGE_4 = 4325, EM_BLOW_2_10 = 4326, EM_BLOW_2_5 = 4327,
    EM_BLOW_SOON = 4329, EM_FINISH_2 = 4446, EM_GRUBBIS_SPAWN = 4328;
constexpr uint32_t SPELL_EXPLOSION_NORTH = 12158, SPELL_EXPLOSION_SOUTH = 12159, SPELL_FIREWORKS_RED = 11542;
struct GmSummon { int pack; uint32_t entry; float x, y, z, o; };
const GmSummon kGmSummons[] = {
    {1, NPC_CD_AMBUSHER, -566.8114f, -111.7036f, -151.1891f, 5.986479f}, {1, NPC_CD_AMBUSHER, -568.5875f, -113.7559f, -151.1869f, 0.06981317f},
    {1, NPC_CD_AMBUSHER, -570.2333f, -116.8126f, -151.2272f, 0.296706f}, {1, NPC_CD_AMBUSHER, -550.6331f, -108.7592f, -153.965f, 0.8901179f},
    {1, NPC_CD_AMBUSHER, -558.9717f, -115.0669f, -151.8799f, 0.5235988f}, {1, NPC_CD_AMBUSHER, -556.6719f, -112.0526f, -152.8255f, 0.4886922f},
    {1, NPC_CD_AMBUSHER, -552.6419f, -113.4385f, -153.0727f, 0.8028514f}, {1, NPC_CD_AMBUSHER, -549.1248f, -112.1469f, -153.7987f, 0.7504916f},
    {1, NPC_CD_AMBUSHER, -546.7435f, -112.3051f, -154.2225f, 0.9250245f},
    {2, NPC_CD_AMBUSHER, -571.4071f, -108.7721f, -150.6547f, 5.480334f}, {2, NPC_CD_AMBUSHER, -573.797f, -106.5265f, -150.4106f, 5.550147f},
    {2, NPC_CD_AMBUSHER, -576.3784f, -108.0483f, -150.4227f, 5.585053f}, {2, NPC_CD_AMBUSHER, -576.697f, -111.7413f, -150.6484f, 5.759586f},
    {3, NPC_CD_AMBUSHER, -571.3161f, -114.4412f, -151.0931f, 6.021386f}, {3, NPC_CD_AMBUSHER, -570.3127f, -111.7964f, -151.04f, 2.042035f},
    {4, NPC_CD_AMBUSHER, -474.5954f, -104.074f, -146.0483f, 2.338741f}, {4, NPC_CD_AMBUSHER, -477.9396f, -108.6563f, -145.7394f, 1.553343f},
    {4, NPC_CD_AMBUSHER, -475.6625f, -97.12168f, -146.5959f, 1.291544f}, {4, NPC_CD_AMBUSHER, -480.5233f, -88.40702f, -146.3772f, 3.001966f},
    {5, NPC_CD_AMBUSHER, -474.2943f, -105.2212f, -145.9747f, 2.251475f}, {5, NPC_CD_AMBUSHER, -481.1831f, -101.4225f, -146.377f, 2.146755f},
    {5, NPC_CD_BURROWER, -475.0871f, -100.016f, -146.4382f, 2.303835f}, {5, NPC_CD_AMBUSHER, -478.8562f, -106.9321f, -145.8533f, 1.658063f},
    {6, NPC_CD_AMBUSHER, -473.8762f, -107.4022f, -145.838f, 2.024582f}, {6, NPC_CD_AMBUSHER, -490.5134f, -92.72843f, -148.0954f, 3.054326f},
    {6, NPC_CD_AMBUSHER, -491.401f, -88.25341f, -148.0358f, 3.560472f}, {6, NPC_CD_AMBUSHER, -479.1431f, -106.227f, -145.9097f, 1.727876f},
    {6, NPC_CD_AMBUSHER, -475.3185f, -101.4804f, -146.2717f, 2.234021f}, {6, NPC_CD_AMBUSHER, -485.1559f, -89.57419f, -146.9299f, 3.071779f},
    {6, NPC_CD_AMBUSHER, -482.2516f, -96.80614f, -146.6596f, 2.303835f}, {6, NPC_CD_AMBUSHER, -477.9874f, -92.82047f, -146.6944f, 3.124139f},
    {7, NPC_GRUBBIS, -476.3761f, -108.1901f, -145.7763f, 1.919862f}, {7, NPC_CHOMPER, -473.1326f, -103.0901f, -146.1155f, 2.042035f}};
// the four Explosive Charges sorted as the instance does (east to west, then by the nearer cave-in): two south, two north
const float kGmCharges[4][2] = {{-535.176f, -105.624f}, {-541.866f, -98.5281f}, {-503.869f, -97.2345f}, {-506.603f, -88.8375f}};
// Emi's script_waypoint (ids 1-19; the waits are in gmWaypoint)
const float kGmPath[19][3] = {{-510.13f, -132.69f, -152.5f}, {-511.099f, -129.74f, -153.845f}, {-511.79f, -127.476f, -155.551f}, {-512.969f, -124.926f, -156.115f},
    {-513.972f, -120.236f, -156.116f}, {-514.388f, -115.19f, -156.117f}, {-514.304f, -111.478f, -155.52f}, {-514.84f, -107.663f, -154.893f},
    {-518.994f, -101.416f, -154.648f}, {-526.998f, -98.1488f, -155.625f}, {-534.569f, -105.41f, -155.989f}, {-535.534f, -104.695f, -155.971f},
    {-541.63f, -98.6583f, -155.858f}, {-535.092f, -99.9175f, -155.974f}, {-519.01f, -101.51f, -154.677f}, {-504.466f, -97.848f, -150.955f},
    {-506.907f, -89.1474f, -151.083f}, {-512.758f, -101.902f, -153.198f}, {-519.988f, -124.848f, -156.128f}};
const EscortDef& gmDef() {
    static EscortDef d;
    if (d.path.empty()) {
        for (int i = 0; i < 19; ++i) { WaypointNode n; n.x = kGmPath[i][0]; n.y = kGmPath[i][1]; n.z = kGmPath[i][2]; d.path.push_back(n); d.pointIds.push_back((uint32_t)i + 1); }
        d.run = 0;
    }
    return d;
}
void gmFace(Entity& e, float x, float y) { e.o = std::atan2(y - e.y, x - e.x); }
}  // namespace

const char* gmGossipText(const Entity& e, uint32_t grubbisState) {
    return e.entry == NPC_EMI && e.alive() && (grubbisState == NOT_STARTED || grubbisState == FAIL) ? "I am ready to begin." : nullptr;
}

void World::gmCharge(int which, bool on, uint32_t nowMs) {   // 0..3: the charge object shown (Respawn) or gone (Use)
    const float x = kGmCharges[which][0], y = kGmCharges[which][1];
    if (on) { ekRespawnObject(GO_CHARGE, x, y, 1.5f, nowMs); return; }
    if (Entity* g = ekObject(GO_CHARGE, x, y, 1.5f)) objectGone(*g, nowMs);
}

void World::gmSummonPack(Entity& npc, int pack, uint32_t nowMs) {
    for (const GmSummon& s : kGmSummons) {
        if (s.pack != pack) continue;
        if (Entity* m = summonCreature(s.entry, s.x, s.y, s.z, s.o, 0, nowMs)) {
            ek_.gmSummons.push_back(m->guid);
            if (s.entry == NPC_GRUBBIS) ek_.gmGrubbis = m->guid;
            if (player_) ekHostileTo(*m, *player_);
        }
    }
    (void)npc;
}

void World::gmStart(Entity& npc, uint32_t nowMs) {
    ek_.gmEmi = npc.guid;
    ek_.gmPhase = 1; ek_.gmTimer = 1000; ek_.gmLast = nowMs;
    ek_.gmResumeAt = 0; ek_.gmStartNext = 0;
    ek_.gmSouthOpen = ek_.gmNorthOpen = ek_.gmAggroSaid = false;
    ek_.gmSummons.clear(); ek_.gmGrubbis = 0;
    setInstData(GN_GRUBBIS, IN_PROGRESS, nowMs);
}

void World::gmFail(uint32_t nowMs) {   // JustDied: the cave-ins close, what she called goes, the charges are gone
    if (ek_.gmSouthOpen) { ekObjectState(GO_CAVE_IN_SOUTH, 1); ek_.gmSouthOpen = false; }
    if (ek_.gmNorthOpen) { ekObjectState(GO_CAVE_IN_NORTH, 1); ek_.gmNorthOpen = false; }
    for (uint64_t g : ek_.gmSummons) if (Entity* m = entity(g)) if (m->alive()) m->despawnMs = nowMs + 1;
    ek_.gmSummons.clear(); ek_.gmGrubbis = 0;
    for (int i = 0; i < 4; ++i) gmCharge(i, false, nowMs);
    ek_.gmPhase = 0; ek_.gmTimer = 0; ek_.gmResumeAt = 0;
    setInstData(GN_GRUBBIS, FAIL, nowMs);
}

void World::gmWaypointStart(Entity& npc, uint32_t point, uint32_t nowMs) {
    if (point == 10 && !ek_.gmSouthOpen) { ekObjectState(GO_CAVE_IN_SOUTH, 0); ek_.gmSouthOpen = true; }
    else if (point == 12) aiSay(npc, EM_CHARGE_1, -1, nullptr);
    else if (point == 16) {
        aiSay(npc, EM_CHARGE_3, -1, nullptr);
        if (!ek_.gmNorthOpen) { ekObjectState(GO_CAVE_IN_NORTH, 0); ek_.gmNorthOpen = true; }
    }
    (void)nowMs;
}

bool World::gmWaypoint(Entity& npc, uint32_t point, uint32_t nowMs) {
    if (ek_.gmEmi != npc.guid || !ek_.gmPhase) return false;
    Brain& b = brain(npc, nowMs);
    uint32_t hold = 0;
    switch (point) {
        case 4: ek_.gmTimer = 1000; hold = 5000; break;
        case 9: ek_.gmTimer = 2000; hold = 27000; break;
        case 11: npc.emoteState = 69; emit(SimEvent::UnitField, npc.guid, 0, 148, 69, 0, 0); ek_.gmTimer = 15000; hold = 30000; break;
        case 13: npc.emoteState = 69; emit(SimEvent::UnitField, npc.guid, 0, 148, 69, 0, 0); ek_.gmTimer = 10000; hold = 25000; break;
        case 15:
            if (Entity* d = ekObject(GO_CAVE_IN_SOUTH, npc.x, npc.y, 200.0f)) gmFace(npc, d->x, d->y);
            aiSay(npc, EM_BLOW_1_10, -1, nullptr);
            ek_.gmTimer = 5000; hold = UINT32_MAX; break;   // paused until the north walk
        case 16: npc.emoteState = 69; emit(SimEvent::UnitField, npc.guid, 0, 148, 69, 0, 0); ek_.gmTimer = 15000; hold = 30000; break;
        case 17: npc.emoteState = 69; emit(SimEvent::UnitField, npc.guid, 0, 148, 69, 0, 0); ek_.gmTimer = 10000; hold = 23000; break;
        case 19: ek_.gmTimer = 2000; hold = UINT32_MAX; break;   // and kept paused from now on
        default: return true;
    }
    b.wpWaitUntil = UINT32_MAX;
    if (hold != UINT32_MAX) { ek_.gmResumeAt = nowMs + hold; ek_.gmStartNext = point + 1; }
    return true;
}

void World::gmPhaseStep(Entity& npc, uint32_t nowMs) {
    auto toward = [&](uint32_t go) { if (Entity* d = ekObject(go, npc.x, npc.y, 200.0f)) gmFace(npc, d->x, d->y); };
    auto emoteOff = [&]() { npc.emoteState = 0; emit(SimEvent::UnitField, npc.guid, 0, 148, 0, 0, 0); };
    Brain& b = brain(npc, nowMs);
    switch (ek_.gmPhase) {
        case 1:
            aiSay(npc, EM_START, -1, nullptr);
            npc.faction = player_->faction; emit(SimEvent::UnitField, npc.guid, 0, 35, npc.faction, 0, 0);
            npc.npcFlags = 0; emit(SimEvent::UnitField, npc.guid, 0, 147, 0, 0, 0);
            ek_.gmTimer = 5000; break;
        case 2: aiSay(npc, EM_INTRO_1, -1, nullptr); ek_.gmTimer = 3500; break;
        case 3: startEscort(npc, gmDef(), nowMs); ek_.gmTimer = 0; break;
        case 4: aiSay(npc, EM_INTRO_2, -1, nullptr); ek_.gmTimer = 0; break;
        case 5: aiSay(npc, EM_INTRO_3, -1, nullptr); ek_.gmTimer = 6000; break;
        case 6: aiSay(npc, EM_INTRO_4, -1, nullptr); ek_.gmTimer = 9000; break;
        case 7: toward(GO_CAVE_IN_SOUTH); ek_.gmTimer = 2000; break;
        case 8: aiSay(npc, EM_LOOK_1, -1, nullptr); ek_.gmTimer = 5000; break;
        case 9: aiSay(npc, EM_HEAR_1, -1, nullptr); ek_.gmTimer = 2000; break;
        case 10: gmSummonPack(npc, 1, nowMs); ek_.gmTimer = 0; break;
        case 11: gmSummonPack(npc, 2, nowMs); gmCharge(0, true, nowMs); emoteOff(); ek_.gmTimer = 1; break;
        case 12: ek_.gmTimer = 0; break;
        case 13: gmSummonPack(npc, 3, nowMs); gmCharge(1, true, nowMs); emoteOff(); ek_.gmTimer = 11000; break;
        case 14: ek_.gmTimer = 1; break;
        case 15: if (player_) gmFace(npc, player_->x, player_->y); aiSay(npc, EM_CHARGE_2, -1, nullptr); ek_.gmTimer = 0; break;
        case 16: aiSay(npc, EM_BLOW_1_5, -1, nullptr); ek_.gmTimer = 5000; break;
        case 17: aiSay(npc, EM_BLOW_1, -1, nullptr); ek_.gmTimer = 1000; break;
        case 18: castSpell(npc, SPELL_EXPLOSION_SOUTH, npc.guid, nullptr, nowMs, true, 0); ek_.gmTimer = 500; break;
        case 19:   // the southern cave-in closes and the charges go off
            ekObjectState(GO_CAVE_IN_SOUTH, 1); ek_.gmSouthOpen = false;
            gmCharge(0, false, nowMs); gmCharge(1, false, nowMs);
            ek_.gmTimer = 5000; break;
        case 20: emit(SimEvent::Emote, npc.guid, 0, 21, 0, 0, 0); ek_.gmTimer = 6000; break;
        case 21: aiSay(npc, EM_FINISH_1, -1, nullptr); ek_.gmTimer = 6000; break;
        case 22: aiSay(npc, EM_LOOK_2, -1, nullptr); ek_.gmTimer = 3000; break;
        case 23: toward(GO_CAVE_IN_NORTH); ek_.gmTimer = 3000; break;
        case 24: aiSay(npc, EM_HEAR_2, -1, nullptr); ek_.gmTimer = 8000; break;
        case 25:   // the walk on to the north
            b.wpWaitUntil = nowMs;
            gmSummonPack(npc, 4, nowMs);
            gmWaypointStart(npc, 16, nowMs);
            ek_.gmTimer = 0; break;
        case 26: gmSummonPack(npc, 5, nowMs); gmCharge(2, true, nowMs); emoteOff(); ek_.gmTimer = 1; break;
        case 27: ek_.gmTimer = 0; break;
        case 28: gmSummonPack(npc, 6, nowMs); gmCharge(3, true, nowMs); emoteOff(); ek_.gmTimer = 10000; break;
        case 29: ek_.gmTimer = 1; break;
        case 30: aiSay(npc, EM_CHARGE_4, -1, nullptr); ek_.gmTimer = 0; break;
        case 31: toward(GO_CAVE_IN_NORTH); aiSay(npc, EM_BLOW_2_10, -1, nullptr); ek_.gmTimer = 5000; break;
        case 32: aiSay(npc, EM_BLOW_2_5, -1, nullptr); ek_.gmTimer = 1000; break;
        case 33: gmSummonPack(npc, 7, nowMs); ek_.gmTimer = 1000; break;
        case 34:
            if (Entity* g = ek_.gmGrubbis ? entity(ek_.gmGrubbis) : nullptr) aiSay(*g, EM_GRUBBIS_SPAWN, -1, nullptr);
            ek_.gmTimer = 0; break;
        case 35: toward(GO_CAVE_IN_NORTH); emit(SimEvent::Emote, npc.guid, 0, 21, 0, 0, 0); ek_.gmTimer = 5000; break;
        case 36: aiSay(npc, EM_BLOW_SOON, -1, nullptr); ek_.gmTimer = 5000; break;
        case 37: aiSay(npc, EM_BLOW_1, -1, nullptr); ek_.gmTimer = 2000; break;
        case 38: emit(SimEvent::Emote, npc.guid, 0, 25, 0, 0, 0); ek_.gmTimer = 1000; break;
        case 39: castSpell(npc, SPELL_EXPLOSION_NORTH, npc.guid, nullptr, nowMs, true, 0); ek_.gmTimer = 500; break;
        case 40:
            ekObjectState(GO_CAVE_IN_NORTH, 1); ek_.gmNorthOpen = false;
            gmCharge(2, false, nowMs); gmCharge(3, false, nowMs);
            ek_.gmTimer = 8000; break;
        case 41:
            castSpell(npc, SPELL_FIREWORKS_RED, npc.guid, nullptr, nowMs, true, 0);
            aiSay(npc, EM_FINISH_2, -1, nullptr);
            ek_.gmTimer = 0; break;
        default: ek_.gmTimer = 0; break;
    }
    ++ek_.gmPhase;
}

void World::tickGrubbis(uint32_t nowMs) {
    Entity* emi = ek_.gmEmi ? entity(ek_.gmEmi) : nullptr;
    if (!emi) {
        emi = nearestOfEntry(NPC_EMI, player_->x, player_->y, 400.0f);
        if (emi && (!ek_.gmEmi || ek_.gmEmi != emi->guid)) ek_.gmEmi = emi->guid;
    }
    const uint32_t st = instData(GN_GRUBBIS);
    if (emi && emi->alive() && st == DONE && emi->npcFlags) { emi->npcFlags = 0; emit(SimEvent::UnitField, emi->guid, 0, 147, 0, 0, 0); }   // (a finished encounter: no more gossip)
    if (st != IN_PROGRESS) { ek_.gmLast = nowMs; return; }
    if (!emi || !emi->alive()) { gmFail(nowMs); return; }
    const uint32_t dt = nowMs - ek_.gmLast; ek_.gmLast = nowMs;
    // AttackedBy: her one line a fight
    if (emi->victim && !ek_.gmAggroSaid) { ek_.gmAggroSaid = true; if (!rng_.below(3)) aiSay(*emi, rng_.below(2) ? EM_AGGRO_1 : EM_AGGRO_2, -1, nullptr); }
    if (!emi->victim) ek_.gmAggroSaid = false;
    // Grubbis dead: DONE, the fireworks, and 1 s later her cheer
    if (ek_.gmGrubbis) {
        Entity* g = entity(ek_.gmGrubbis);
        if (!g || !g->alive()) {
            ek_.gmGrubbis = 0;
            setInstData(GN_GRUBBIS, DONE, nowMs);
            ekRespawnObject(GO_RED_ROCKET, 0, 0, -1.0f, nowMs);
            ek_.gmTimer = 1000;
            return;
        }
    }
    if (ek_.gmResumeAt && nowMs >= ek_.gmResumeAt && !emi->victim) {   // the wait at her point is over: the walk goes on
        ek_.gmResumeAt = 0;
        if (ek_.gmStartNext) gmWaypointStart(*emi, ek_.gmStartNext, nowMs);
        brain(*emi, nowMs).wpWaitUntil = nowMs;
    }
    if (ek_.gmTimer > 0 && !emi->victim) {
        ek_.gmTimer -= (int32_t)dt;
        if (ek_.gmTimer <= 0) { ek_.gmTimer = 0; gmPhaseStep(*emi, nowMs); }
    }
}

// ---------------------------------------------------------------- Gnomeregan: Mekgineer Thermaplugg's bomb faces
void World::gnFace(int i, bool on, uint32_t nowMs) {
    if (i < 0 || i >= 6 || (ek_.gnFace[i] != 0) == on) return;
    ek_.gnFace[i] = on ? nowMs + 500 + rng_.below(2001) : 0;   // (DoActivateBombFace: the first bomb 0.5-2.5 s after it opens)
    ekObjectState(kGnomeFaces[i], on ? 0 : 1);
}

void World::tickGnomeregan(uint32_t nowMs) {
    Entity* t = ek_.therm ? entity(ek_.therm) : nullptr;
    if (!t) { t = nearestOfEntry(NPC_THERMAPLUGG, player_->x, player_->y, 150.0f); if (t) ek_.therm = t->guid; }
    if (!t || !t->alive()) return;
    Brain& b = brain(*t, nowMs);
    const uint32_t st = instData(GN_THERMAPLUGG);
    if (st != IN_PROGRESS) {
        if (t->victim) {   // Aggro
            aiSay(*t, TP_SAY_AGGRO, -1, nullptr);
            ek_.tpX = t->x; ek_.tpY = t->y; ek_.tpZ = t->z;
            ek_.tpPhase2 = false;
            ek_.tpKnockAt = nowMs + 17000 + rng_.below(3000); ek_.tpBombAt = nowMs + 10000 + rng_.below(5000);
            setInstData(GN_THERMAPLUGG, IN_PROGRESS, nowMs);
        }
        return;
    }
    if (!t->victim && !b.inCombat) { setInstData(GN_THERMAPLUGG, FAIL, nowMs); return; }   // (JustReachedHome)
    if (!t->victim) return;
    if (!ek_.tpPhase2 && t->hp < (int32_t)t->maxHp / 2) { ek_.tpPhase2 = true; aiSay(*t, TP_SAY_PHASE, -1, nullptr); }
    if (nowMs >= ek_.tpKnockAt) {
        if (ek_.tpPhase2) { castSpell(*t, SPELL_KNOCK_AWAY_AOE, t->guid, nullptr, nowMs, false, 0); ek_.tpKnockAt = nowMs + 12000; }
        else { castSpell(*t, SPELL_KNOCK_AWAY, t->victim, nullptr, nowMs, false, 0); ek_.tpKnockAt = nowMs + 17000 + rng_.below(3000); }
    }
    if (nowMs >= ek_.tpBombAt) {   // Activate Bomb: a random face opens
        gnFace((int)rng_.below(6), true, nowMs);
        if (!rng_.below(6)) aiSay(*t, TP_SAY_BOMB, -1, nullptr);
        ek_.tpBombAt = nowMs + (ek_.tpPhase2 ? 6000 + rng_.below(6000) : 12000 + rng_.below(5000));
    }
    for (int i = 0; i < 6; ++i) {   // each open face: a Walking Bomb every 21 s (six at most), dropping in and coming for him
        if (!ek_.gnFace[i] || nowMs < ek_.gnFace[i]) continue;
        ek_.gnFace[i] = nowMs + 21000;   // (instance_gnomeregan::Update: m_events.Repeat(Seconds(21)))
        int alive = 0;
        for (uint64_t g : ek_.gnBombs) if (Entity* x = entity(g)) alive += x->alive() ? 1 : 0;
        if (alive >= 6) continue;
        // DoSummonBomb: on the ledge in front of its face, 35 % of the way from the face to the boss's home, at fBombSpawnZ
        float lx = t->homeX, ly = t->homeY;
        if (Entity* face = ekObject(kGnomeFaces[i], t->homeX, t->homeY, 250.0f)) { lx = 0.35f * t->homeX + 0.65f * face->x; ly = 0.35f * t->homeY + 0.65f * face->y; }
        if (Entity* bomb = summonCreature(NPC_WALKING_BOMB, lx, ly, kBombZ, 0, 0, nowMs)) {
            ek_.gnBombs.push_back(bomb->guid);
            if (Entity* v = entity(t->victim)) ekHostileTo(*bomb, *v);
        }
    }
}

}  // namespace offline
}  // namespace w3n
