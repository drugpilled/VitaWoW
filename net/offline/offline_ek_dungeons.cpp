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
constexpr uint32_t NPC_MR_SMITE = 646, NPC_SNEED = 643, NPC_RHAHKZOR = 644, NPC_GILNID = 1763, NPC_DEFIAS_OVERSEER = 634;
constexpr uint32_t GO_FACTORY_DOOR = 13965, GO_HEAVY_DOOR = 17153, GO_IRON_CLAD = 16397, GO_DEFIAS_CANNON = 16398, GO_GUNPOWDER = 17155,
                   GO_SMITE_CHEST = 144111;
constexpr int32_t DM_SAY_ALARM1 = 1148, DM_SAY_ALARM2 = 1149, SMITE_SAY_PHASE_2 = 1344, SMITE_SAY_PHASE_3 = 1345;
constexpr uint32_t SPELL_SMITE_SLAM = 6435, SPELL_SMITE_STOMP = 6432, SPELL_SMITE_HAMMER = 6436, SPELL_NIMBLE_REFLEXES = 6433,
                   SPELL_DUAL_WIELD = 6440, SPELL_THRASH = 3391;
constexpr uint32_t kAlarmRunners[3] = {79289, 79290, 79292};   // (creature.guid: the pirates at the Iron Clad Door)
// ---- Shadowfang Keep
constexpr uint32_t SFK_FREE_NPC = 1, SFK_NANDOS = 4, SFK_VOIDWALKER = 6;
constexpr uint32_t GO_COURTYARD_DOOR = 18895, GO_SORCERER_DOOR = 18972, GO_ARUGAL_DOOR = 18971;
// ---- Scarlet Monastery
constexpr uint32_t SM_MOGRAINE_WHITE = 1;
constexpr uint32_t ST_NOT_STARTED = 0, ST_IN_PROGRESS = 1, ST_DIED_ONCE = 2, ST_REVIVED = 3, ST_DONE = 4;
constexpr uint32_t NPC_MOGRAINE = 3976, NPC_WHITEMANE = 3977, GO_INQUISITOR_DOOR = 104600;
constexpr uint32_t kScarletHelpers[6] = {4299, 4300, 4301, 4302, 4303, 4540};   // chaplain, wizard, centurion, champion, abbot, monk
constexpr int32_t SAY_MO_AGGRO = 2847, SAY_MO_KILL = 6197, SAY_MO_REVIVED = 6533, SAY_WH_INTRO = 2973, SAY_WH_AGGRO = 2626, SAY_WH_KILL = 6198,
                  SAY_WH_RESURRECT = 6532;
constexpr uint32_t SPELL_CRUSADER_STRIKE = 14518, SPELL_HAMMER_OF_JUSTICE = 5589, SPELL_RETRIBUTION_AURA = 8990, SPELL_LAY_ON_HANDS = 9257,
                   SPELL_DEEP_SLEEP = 9256, SPELL_SCARLET_RESURRECTION = 9232, SPELL_HOLY_SMITE = 9481, SPELL_HEAL = 12039,
                   SPELL_PW_SHIELD = 22187, SPELL_DOMINATE_MIND = 14515;
// ---- Gnomeregan
constexpr uint32_t GN_THERMAPLUGG = 1;
constexpr uint32_t NPC_THERMAPLUGG = 7800, NPC_WALKING_BOMB = 7915, GO_FINAL_CHAMBER = 142207;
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
        if (type == DM_SNEED) ekObjectState(GO_HEAVY_DOOR, 0, -290.3f, -537.0f, 3.0f);
        if (type == DM_GILNID) ekObjectState(GO_HEAVY_DOOR, 0, -168.5f, -579.9f, 3.0f);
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
        if (e.entry == NPC_RHAHKZOR) setInstData(DM_RHAHKZOR, DONE, nowMs);
        if (e.entry == NPC_SNEED) setInstData(DM_SNEED, DONE, nowMs);
        if (e.entry == NPC_GILNID) setInstData(DM_GILNID, DONE, nowMs);
        if (e.entry == NPC_MR_SMITE) ek_.smite = 0;
        return;
    }
    if (map == kMapSM) {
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
        if (e.entry == NPC_THERMAPLUGG) setInstData(GN_THERMAPLUGG, DONE, nowMs);
        if (e.entry == NPC_WALKING_BOMB) ek_.gnBombs.erase(std::remove(ek_.gnBombs.begin(), ek_.gnBombs.end(), e.guid), ek_.gnBombs.end());
        return;
    }
    ekDied2(e, nowMs);
}

void World::ekTick(uint32_t nowMs) {
    if (!player_) return;
    const uint32_t map = inst_.map;
    if (map == kMapDM) tickDeadmines(nowMs);
    else if (map == kMapSM) tickScarletMonastery(nowMs);
    else if (map == kMapGnome) tickGnomeregan(nowMs);
    else ekTick2(nowMs);
}

const char* World::ekGossipText(const Entity& e) const { return ekGossipText2(e); }
bool World::ekGossipSelect(Entity& e, uint32_t nowMs) { return ekGossipSelect2(e, nowMs); }
void World::ekAreaTrigger(uint32_t id, uint32_t nowMs) { ekAreaTrigger2(id, nowMs); }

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
    if (!s->victim && !ek_.smiteStep) {   // (Reset: out of the fight he is himself again)
        if (ek_.smitePhase != 1 && !b.inCombat) {
            ek_.smitePhase = 1;
            removeAurasOf(*s, SPELL_DUAL_WIELD, nowMs); removeAurasOf(*s, SPELL_SMITE_HAMMER, nowMs);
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
        case 4:   // PhaseEquipProcess: below 33 % his hammer, else the two axes
            if (hpPct < 33) { removeAurasOf(*s, SPELL_DUAL_WIELD, nowMs); castSpell(*s, SPELL_SMITE_HAMMER, s->guid, nullptr, nowMs, true, 0); }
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

// ---------------------------------------------------------------- Scarlet Monastery: Mograine and Whitemane (in-house)
void World::smEventData(uint32_t value, uint32_t nowMs) {
    Entity* mo = entity(ek_.mograine);
    Entity* wh = entity(ek_.whitemane);
    if (value == ST_IN_PROGRESS || value == ST_NOT_STARTED) {
        ekObjectState(GO_INQUISITOR_DOOR, 1);
        if (value == ST_IN_PROGRESS && mo && mo->victim)   // the cathedral's Scarlets within 82 yd join him
            if (Entity* v = entity(mo->victim))
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.alive() && !e.victim && std::hypot(e.x - mo->x, e.y - mo->y) < 82.0f &&
                        std::find(std::begin(kScarletHelpers), std::end(kScarletHelpers), e.entry) != std::end(kScarletHelpers))
                        ekHostileTo(e, *v);
    } else if (value == ST_DIED_ONCE) {
        ekObjectState(GO_INQUISITOR_DOOR, 0);
        if (wh && wh->alive()) {
            aiSay(*wh, SAY_WH_INTRO, -1, nullptr);
            if (mo) { Brain& b = brain(*wh, nowMs); b.scriptMove = 1; b.scriptX = mo->x - 2.0f; b.scriptY = mo->y; }   // to him, then at you
            ek_.whComing = true; ek_.whAt = nowMs + 8000;
        }
    } else if (value == ST_REVIVED) {
        if (mo && mo->alive() && !mo->victim) ekHostileTo(*mo, *player_);
        if (wh && wh->alive() && !wh->victim) ekHostileTo(*wh, *player_);
    }
}

void World::tickScarletMonastery(uint32_t nowMs) {
    if (!ek_.mograine || !entity(ek_.mograine)) if (Entity* m = nearestOfEntry(NPC_MOGRAINE, 1153.9f, 1398.4f, 400.0f)) ek_.mograine = m->guid;
    if (!ek_.whitemane || !entity(ek_.whitemane)) if (Entity* w = nearestOfEntry(NPC_WHITEMANE, 1202.1f, 1399.1f, 400.0f)) ek_.whitemane = w->guid;
    Entity* mo = entity(ek_.mograine);
    Entity* wh = entity(ek_.whitemane);
    const uint32_t st = instData(SM_MOGRAINE_WHITE);
    if (st == ST_DONE) return;
    if (mo && mo->alive()) {
        Brain& b = brain(*mo, nowMs);
        if (st == ST_NOT_STARTED && mo->victim) {   // Aggro
            aiSay(*mo, SAY_MO_AGGRO, -1, nullptr);
            castSpell(*mo, SPELL_RETRIBUTION_AURA, mo->guid, nullptr, nowMs, true, 0);
            b.invincibleHp = 1;   // (he falls, he does not die - the first time)
            ek_.moStrikeAt = nowMs + 10000; ek_.moHammerAt = nowMs + 10000;
            setInstData(SM_MOGRAINE_WHITE, ST_IN_PROGRESS, nowMs);
        } else if (st == ST_IN_PROGRESS && mo->hp <= 1) {   // his fall: dead to the eye, the door opens
            mo->victim = mo->target = 0; mo->threatCount = 0;
            b.scriptMove = 2;
            removeAurasOf(*mo, SPELL_RETRIBUTION_AURA, nowMs);
            setStandState(*mo, 7);   // (dead)
            mo->unitFlags |= FL_NOT_SELECTABLE | FL_PASSIVE;
            emit(SimEvent::UnitField, mo->guid, 0, UF_FLAGS_, (int32_t)mo->unitFlags, 0, 0);
            setInstData(SM_MOGRAINE_WHITE, ST_DIED_ONCE, nowMs);
        } else if (st == ST_IN_PROGRESS && !mo->victim && !b.inCombat) {   // the party ran / died: back to the start
            b.invincibleHp = 0;
            mo->hp = (int32_t)mo->maxHp;
            setInstData(SM_MOGRAINE_WHITE, ST_NOT_STARTED, nowMs);
        } else if ((st == ST_IN_PROGRESS || st == ST_REVIVED) && mo->victim) {
            if (nowMs >= ek_.moStrikeAt) { castSpell(*mo, SPELL_CRUSADER_STRIKE, mo->victim, nullptr, nowMs, false, 0); ek_.moStrikeAt = nowMs + 10000; }
            if (nowMs >= ek_.moHammerAt) { castSpell(*mo, SPELL_HAMMER_OF_JUSTICE, mo->victim, nullptr, nowMs, false, 0); ek_.moHammerAt = nowMs + 60000; }
            if (st == ST_REVIVED && !ek_.moLoh && wh && wh->alive() && wh->hp < (int32_t)wh->maxHp / 4) {   // Lay on Hands for his lady
                ek_.moLoh = true;
                castSpell(*mo, SPELL_LAY_ON_HANDS, wh->guid, nullptr, nowMs, true, 0);
            }
        }
    }
    if (!wh || !wh->alive()) return;
    Brain& wb = brain(*wh, nowMs);
    if (ek_.whComing) {   // at his side (or 8 s on): she turns on you
        if (wb.scriptMove != 1 || nowMs >= ek_.whAt) {
            ek_.whComing = false;
            wb.scriptMove = 0;
            wh->homeX = wh->x; wh->homeY = wh->y; wh->homeZ = wh->z;   // (her fight starts here: no leash back to her room)
            wb.startX = wh->x; wb.startY = wh->y; wb.startZ = wh->z;
            aiSay(*wh, SAY_WH_AGGRO, -1, nullptr);
            ekHostileTo(*wh, *player_);
            ek_.whSmiteAt = nowMs + 2000; ek_.whHealAt = nowMs + 10000;
        }
        return;
    }
    if (!wh->victim && (st == ST_DIED_ONCE || st == ST_REVIVED) && player_->alive() && std::hypot(wh->x - player_->x, wh->y - player_->y) < 60.0f) {
        wb.evading = false;   // (the fight is hers until it ends: SetInCombatWithZone)
        ekHostileTo(*wh, *player_);
    }
    if (!wh->victim) return;
    if (ek_.whResStep == 0 && st == ST_DIED_ONCE && wh->hp <= (int32_t)wh->maxHp / 2) {   // Deep Sleep, then she raises him
        castSpell(*wh, SPELL_DEEP_SLEEP, wh->guid, nullptr, nowMs, true, 0);
        ek_.whResStep = 1; ek_.whAt = nowMs + 2000;
        wb.scriptMove = 2;
        return;
    }
    if (ek_.whResStep == 1 && nowMs >= ek_.whAt) {
        ek_.whResStep = 2;
        wb.scriptMove = 0;
        if (mo && mo->alive()) {
            castSpell(*wh, SPELL_SCARLET_RESURRECTION, mo->guid, nullptr, nowMs, true, 0);
            aiSay(*wh, SAY_WH_RESURRECT, -1, nullptr);
            Brain& b = brain(*mo, nowMs);
            b.invincibleHp = 0; b.scriptMove = 0;
            mo->hp = (int32_t)mo->maxHp;
            mo->unitFlags &= ~(FL_NOT_SELECTABLE | FL_PASSIVE);
            emit(SimEvent::UnitField, mo->guid, 0, UF_FLAGS_, (int32_t)mo->unitFlags, 0, 0);
            setStandState(*mo, 0);
            aiSay(*mo, SAY_MO_REVIVED, -1, nullptr);
            castSpell(*mo, SPELL_RETRIBUTION_AURA, mo->guid, nullptr, nowMs, true, 0);
            ek_.moStrikeAt = nowMs + 5000; ek_.moHammerAt = nowMs + 15000;
            setInstData(SM_MOGRAINE_WHITE, ST_REVIVED, nowMs);
        }
        return;
    }
    if (nowMs >= ek_.whSmiteAt) { castSpell(*wh, SPELL_HOLY_SMITE, wh->victim, nullptr, nowMs, false, 0); ek_.whSmiteAt = nowMs + 6000; }
    if (!ek_.whShield && wh->hp < (int32_t)wh->maxHp * 3 / 4) { ek_.whShield = true; castSpell(*wh, SPELL_PW_SHIELD, wh->guid, nullptr, nowMs, true, 0); }
    if (nowMs >= ek_.whHealAt && wh->hp < (int32_t)wh->maxHp * 3 / 5) {
        Entity* t = wh;
        if (mo && mo->alive() && st == ST_REVIVED && mo->hp * 100 / (int32_t)std::max<uint32_t>(1, mo->maxHp) < wh->hp * 100 / (int32_t)std::max<uint32_t>(1, wh->maxHp)) t = mo;
        castSpell(*wh, SPELL_HEAL, t->guid, nullptr, nowMs, false, 0);
        ek_.whHealAt = nowMs + 13000;
    }
}

// ---------------------------------------------------------------- Gnomeregan: Mekgineer Thermaplugg's bomb faces
void World::gnFace(int i, bool on, uint32_t nowMs) {
    if (i < 0 || i >= 6 || (ek_.gnFace[i] != 0) == on) return;
    ek_.gnFace[i] = on ? nowMs + 3000 : 0;   // (the first bomb 3 s after it opens)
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
    for (int i = 0; i < 6; ++i) {   // each open face: a Walking Bomb every 10-25 s (six at most), dropping in and coming for him
        if (!ek_.gnFace[i] || nowMs < ek_.gnFace[i]) continue;
        ek_.gnFace[i] = nowMs + 10000 + rng_.below(15000);
        int alive = 0;
        for (uint64_t g : ek_.gnBombs) if (Entity* x = entity(g)) alive += x->alive() ? 1 : 0;
        if (alive >= 6) continue;
        float fx = ek_.tpX, fy = ek_.tpY;
        if (Entity* face = ekObject(kGnomeFaces[i], ek_.tpX, ek_.tpY, 250.0f)) { fx = 0.35f * ek_.tpX + 0.65f * face->x; fy = 0.35f * ek_.tpY + 0.65f * face->y; }
        const float lx = 0.2f * ek_.tpX + 0.8f * fx, ly = 0.2f * ek_.tpY + 0.8f * fy;
        if (Entity* bomb = summonCreature(NPC_WALKING_BOMB, lx, ly, std::max(kBombZ, ek_.tpZ), 0, 0, nowMs)) {
            ek_.gnBombs.push_back(bomb->guid);
            if (Entity* v = entity(t->victim)) ekHostileTo(*bomb, *v);
        }
    }
}

}  // namespace offline
}  // namespace w3n
