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
constexpr int32_t SAY_WH_INTRO = 2973;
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
    if (!hd && player_) if (Entity* h = nearestOfEntry(3975, 1965.09f, -431.61f, 150.0f)) { hd = h; ek_.herod = h->guid; }
    if (hd && hd->alive()) {
        const bool fighting = hd->victim != 0;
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
        if (nowMs < tr.startAt || t->victim || tr.step > 7) continue;
        const float* pt = tr.step == 7 ? nullptr : (tr.group == 1 ? kFile1 : kFile2)[tr.step];
        const float tx = pt ? pt[0] : 1965.04f, ty = pt ? pt[1] : -431.73f;
        Brain& b = brain(*t, nowMs);
        if (std::hypot(t->x - tx, t->y - ty) < 1.5f) { ++tr.step; continue; }
        if (!b.idleMoving) { b.idleMoving = true; b.idleX = tx; b.idleY = ty; }
    }
    if (!ek_.mograine || !entity(ek_.mograine)) if (Entity* m = nearestOfEntry(NPC_MOGRAINE, 1153.9f, 1398.4f, 400.0f)) ek_.mograine = m->guid;
    if (!ek_.whitemane || !entity(ek_.whitemane)) if (Entity* w = nearestOfEntry(NPC_WHITEMANE, 1202.1f, 1399.1f, 400.0f)) ek_.whitemane = w->guid;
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
