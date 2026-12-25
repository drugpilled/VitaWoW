// offline_ek_dungeons2.cpp - the Eastern Kingdoms dungeons' events, part 2 (see offline_ek_dungeons.cpp):
//   Uldaman (instance_uldaman, boss_archaedas, mob_archaedas_minions, mob_stone_keeper, go_keystone_chamber): the stone
//     dwarves stand frozen until woken. The Altar of the Keepers wakes the Stone Keepers one at a time (each death the
//     next); all dead - the temple door opens. The Keystone opens the Seal of Khaz'Mul and Ironaya wakes 27 s later. The
//     Altar of Archaedas: the temple door shuts, Archaedas wakes, a wall minion every 10 s, the six Earthen Guardians at
//     66 %, the two Vault Warders at 33 %, Ground Tremor; dead - the doors open, the Ancient Treasure; a wipe - he and his
//     minions turn to stone again. (In-house: one player can work the altars - the core asks for 1 since 3.0.8, the 2021
//     database 3.)
//   The Sunken Temple (instance_sunken_temple): the Atal'ai statues in their order (S, N, SW, SE, NW, NE) light up one by
//     one; all six - the big lights and the Idol of Hakkar, and Atal'alarion is there. The six troll protectors dead -
//     Jammal'an's forcefield falls and he and Ogom can be fought; Jammal'an dead - Dreamscythe and Weaver appear and the
//     Shade of Eranikus wakes; the Atal'ai near Jammal'an and the Nightmare dragonkin near Eranikus join those fights;
//     a wrong statue uses its nearby database trap against Atal'alarion.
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
constexpr uint32_t kMapUlda = 70, kMapST = 109;
constexpr uint32_t NOT_STARTED = 0, IN_PROGRESS = 1, FAIL = 2, DONE = 3, SPECIAL = 4;
constexpr uint32_t UF_FLAGS_ = 46, UF_FACTION_ = 35;
constexpr uint32_t FL_FROZEN = 0x100u | 0x200u | 0x02000000u;   // IMMUNE_TO_PLAYER | IMMUNE_TO_NPC | NOT_SELECTABLE
constexpr uint32_t FL_IMMUNE_TO_PLAYER = 0x100u;
// ---- Uldaman
constexpr uint32_t UL_IRONAYA_DOOR = 0, UL_STONE_KEEPERS = 1, UL_ARCHAEDAS = 2;
constexpr uint32_t NPC_ARCHAEDAS = 2748, NPC_STONE_KEEPER = 4857, NPC_HALLSHAPER = 7077, NPC_GUARDIAN = 7076, NPC_IRONAYA = 7228,
                   NPC_CUSTODIAN = 7309, NPC_VAULT_WARDER = 10120;
constexpr uint32_t GO_ALTAR_ARCHAEDAS = 133234, GO_ALTAR_KEEPERS = 130511, GO_IRONAYA_SEAL = 124372, GO_ARCHAEDAS_TEMPLE_DOOR = 141869,
                   GO_KEEPERS_TEMPLE_DOOR = 124367, GO_ANCIENT_VAULT_DOOR = 124369, GO_KEYSTONE = 124371, GO_ANCIENT_TREASURE = 141979;
constexpr uint32_t SPELL_GROUND_TREMOR = 6524, SPELL_STONE_DWARF_AWAKEN = 10254, SPELL_STONED = 10255, SPELL_AWAKEN_EARTHEN_DWARF = 10259,
                   SPELL_ARCHAEDAS_AWAKEN = 10347, SPELL_AWAKEN_EARTHEN_GUARDIAN = 10252, SPELL_AWAKEN_VAULT_WARDER = 10258,
                   SPELL_TRAMPLE = 5568, SPELL_RECONSTRUCT = 10260;
constexpr int32_t ARCH_SAY_AGGRO = 3400, ARCH_SAY_SUMMON = 6536, ARCH_SAY_SUMMON_2 = 6537;
constexpr float kArchX = 104.338f, kArchY = 272.31f;
// ---- the Sunken Temple
constexpr uint32_t ST_SECRET_CIRCLE = 4, ST_PROTECTORS = 5, ST_JAMMALAN = 6, ST_AVATAR = 7, ST_MALFURION = 8, ST_ERANIKUS = 9;
constexpr uint32_t NPC_ATALARION = 8580, NPC_DREAMSCYTH = 5721, NPC_WEAVER = 5720, NPC_JAMMALAN = 5710, NPC_SHADE_OF_ERANIKUS = 5709,
                   NPC_OGOM = 5711;
constexpr uint32_t NPC_SHADE_AVATAR = 8440, NPC_AVATAR = 8443, NPC_HAKKARI_MINION = 8437, NPC_HAKKARI_BLOODKEEPER = 8438, NPC_SUPPRESSOR = 8497;
constexpr uint32_t kProtectors[6] = {5712, 5713, 5714, 5715, 5716, 5717};
constexpr uint32_t kStatues[6] = {148830, 148831, 148832, 148833, 148834, 148835};   // (their order: S, N, SW, SE, NW, NE)
constexpr uint32_t GO_IDOL_OF_HAKKAR = 148838, GO_ATALAI_LIGHT = 148883, GO_ATALAI_LIGHT_BIG = 148937, GO_JAMMALAN_BARRIER = 149431;
constexpr uint32_t kAtalaiTraps[3] = {177484, 177485, 148837};
constexpr uint32_t GO_ETERNAL_FLAMES[4] = {148418, 148419, 148420, 148421}, GO_EVIL_CIRCLE = 148998;
constexpr uint32_t SPELL_AVATAR_SUMMON = 12639, SPELL_BLOODKEEPER_SUPPRESSION = 12623, SPELL_SPIRIT_SPAWN_IN = 17321;
constexpr int32_t SAY_JAMMALAN_INTRO = 4490, SAY_DREAMSCYTHE_INTRO = 4364, SAY_DREAMSCYTHE_AGGRO = 6220, SAY_ATALALARION_AGGRO = 6216,
                  SAY_ATALALARION_SPAWN = 4485;
}  // namespace

bool World::ekMap2(uint32_t map) { return map == kMapUlda || map == kMapST || ekMap3(map); }

// a script's object respawns (DoRespawnGameObject): the spawns of an entry within r yards of (x, y)
void World::ekRespawnObject(uint32_t goEntry, float x, float y, float r, uint32_t nowMs) {
    if (!data_) return;
    const uint32_t map = currentMap();
    bool any = false;
    for (uint32_t i = 0; i < data_->goSpawns.size() && i < goEnabled_.size(); ++i) {
        const GoSpawn& sp = data_->goSpawns[i];
        if (sp.entry != goEntry || (sp.map != 0xFFFF && sp.map != map)) continue;
        if (r >= 0 && std::hypot(sp.x - x, sp.y - y) > r) continue;
        goEnabled_[i] = 1; goRespawnAt_[i] = 0;
        any = true;
    }
    if (any) updateGoActivation(nowMs, false);
}

// a stone dwarf of Uldaman: frozen (stoned, passive, not to be touched) or awake
void World::ekFreeze(Entity& e, bool frozen, uint32_t nowMs) {
    if (frozen) {
        if ((e.unitFlags & FL_FROZEN) == FL_FROZEN && e.reactState == 0) return;
        e.unitFlags |= FL_FROZEN;
        e.reactState = 0; e.victim = e.target = 0; e.threatCount = 0;
        if (!hasAura(e, SPELL_STONED)) castSpell(e, SPELL_STONED, e.guid, nullptr, nowMs, true, 0);
    } else {
        if (!(e.unitFlags & FL_FROZEN) && e.reactState == 2) return;
        e.unitFlags &= ~FL_FROZEN;
        e.reactState = 2;
        removeAurasOf(e, SPELL_STONED, nowMs);
    }
    emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS_, (int32_t)e.unitFlags, 0, 0);
}

bool World::ekFrozen(const Entity& e) const { return (e.unitFlags & FL_FROZEN) == FL_FROZEN; }

void World::ekInstanceData2(uint32_t type, uint32_t value, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapUlda) {
        if (type == UL_IRONAYA_DOOR && value == DONE) ek_.ulIronayaAt = nowMs + 27000;   // (the seal's animation)
        if (type == UL_STONE_KEEPERS) {
            if (value == IN_PROGRESS) {   // the next keeper wakes (none awake and alive); none left - done
                Entity* next = nullptr;
                bool awake = false, any = false;
                for (Entity& e : pool_) {
                    if (!e.used || e.objType != 3 || e.entry != NPC_STONE_KEEPER || !e.alive() || e.summoned) continue;
                    any = true;
                    if (!ekFrozen(e)) awake = true;
                    else if (!next) next = &e;
                }
                if (awake) return;
                if (next) {
                    ekFreeze(*next, false, nowMs);
                    next->faction = 470; emit(SimEvent::UnitField, next->guid, 0, UF_FACTION_, 470, 0, 0);
                    ekHostileTo(*next, *player_);
                    ek_.ulKeeper = next->guid;
                } else if (any || allSpawnsDead(NPC_STONE_KEEPER)) setInstData(UL_STONE_KEEPERS, DONE, nowMs);
            } else if (value == DONE) {
                ekObjectState(GO_KEEPERS_TEMPLE_DOOR, 0, 137.7f, 288.1f, 3.0f);
                ekObjectState(GO_ALTAR_KEEPERS, 0);
            } else if (value == FAIL) {   // the living keepers turn back to stone
                for (Entity& e : pool_) if (e.used && e.objType == 3 && e.entry == NPC_STONE_KEEPER && e.alive()) { ekFreeze(e, true, nowMs); e.hp = (int32_t)e.maxHp; }
                ekObjectState(GO_ALTAR_KEEPERS, 1);
                ek_.ulKeeper = 0;
            }
        }
        if (type == UL_ARCHAEDAS) {
            Entity* a = nearestOfEntry(NPC_ARCHAEDAS, kArchX, kArchY, 80.0f);
            if (value == IN_PROGRESS && !ek_.ulArchOn) {
                ek_.ulArchOn = true;
                ekObjectState(GO_ARCHAEDAS_TEMPLE_DOOR, 1);
                if (a && a->alive()) {
                    castSpell(*a, SPELL_ARCHAEDAS_AWAKEN, a->guid, nullptr, nowMs, true, 0);
                    aiSay(*a, ARCH_SAY_AGGRO, -1, nullptr);
                    ek_.ulArch = a->guid; ek_.ulArchAt = nowMs + 4000;
                    ek_.ulMinionAt = nowMs + 14000; ek_.ulTremorAt = nowMs + 64000;
                    ek_.ulGuardians = ek_.ulWarders = false;
                }
            } else if (value == FAIL) {   // a wipe: the door opens, everything to stone again
                ek_.ulArchOn = false;
                ekObjectState(GO_ARCHAEDAS_TEMPLE_DOOR, 0);
                ekObjectState(GO_ALTAR_ARCHAEDAS, 1);
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.alive() && (e.entry == NPC_ARCHAEDAS || e.entry == NPC_CUSTODIAN || e.entry == NPC_HALLSHAPER ||
                                                                  e.entry == NPC_GUARDIAN || e.entry == NPC_VAULT_WARDER) &&
                        std::hypot(e.x - kArchX, e.y - kArchY) < 60.0f) {
                        ekFreeze(e, true, nowMs);
                        e.hp = (int32_t)e.maxHp;
                        if (!e.summoned) setPosition(e, e.homeX, e.homeY, e.homeZ, e.homeO);
                    }
            } else if (value == DONE) {   // the vault, the treasure; what still stands is gone
                ek_.ulArchOn = false;
                ekObjectState(GO_ARCHAEDAS_TEMPLE_DOOR, 0);
                ekObjectState(GO_ANCIENT_VAULT_DOOR, 0);
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.alive() && ekFrozen(e) && (e.entry == NPC_CUSTODIAN || e.entry == NPC_HALLSHAPER ||
                                                                                 e.entry == NPC_GUARDIAN || e.entry == NPC_VAULT_WARDER) &&
                        std::hypot(e.x - kArchX, e.y - kArchY) < 60.0f)
                        e.despawnMs = nowMs + 1;
                summonObject(GO_ANCIENT_TREASURE, 153.39f, 289.091f, -52.2262f, 2.68781f, 3600000, nowMs);
            }
        }
        return;
    }
    if (map == kMapST) {
        if (type == ST_AVATAR) {
            if (value == IN_PROGRESS && instData(ST_AVATAR) != DONE) {
                instData_[map][ST_AVATAR] = IN_PROGRESS;
                ek_.stAvatarFlames = 0; ek_.stAvatarUsedFlames.clear(); ek_.stAvatarBloodkeeper = false; ek_.stAvatarFirstWave = true;
                ek_.stAvatarAt = nowMs + 3000; ek_.stAvatarSuppressAt = ek_.stAvatarFailAt = 0; ek_.stAvatarGuid = 0;
                ekObjectState(149432, 1); ekObjectState(149433, 1);
                ekRespawnObject(GO_EVIL_CIRCLE, 0, 0, -1, nowMs);
                if (Entity* shade = summonCreature(NPC_SHADE_AVATAR, -466.8673f, 272.31204f, -90.7441f, 3.5255f, 0, nowMs))
                    ek_.stAvatarGuid = shade->guid;
            } else if (value == SPECIAL && instData(ST_AVATAR) == IN_PROGRESS) {
                Entity* shade = entity(ek_.stAvatarGuid);
                if (shade && hasAura(*shade, SPELL_BLOODKEEPER_SUPPRESSION)) {
                    ek_.stAvatarFailAt = nowMs + 20000;
                } else {
                    ++ek_.stAvatarFlames;
                    if (shade) aiSay(*shade, -1109005 - (int32_t)ek_.stAvatarFlames, -1, nullptr);
                    if (ek_.stAvatarFlames < 4) {
                        ek_.stAvatarSuppressAt = nowMs + 15000 + rng_.below(30001);
                    } else if (shade) {
                        castSpell(*shade, SPELL_AVATAR_SUMMON, shade->guid, nullptr, nowMs, true, 0);
                        ek_.stAvatarAt = 0;
                    }
                }
            } else if (value == DONE || value == FAIL) {
                instData_[map][ST_AVATAR] = value;
                ek_.stAvatarAt = ek_.stAvatarSuppressAt = ek_.stAvatarFailAt = 0;
                ek_.stAvatarUsedFlames.clear();
                ekObjectState(149432, 0); ekObjectState(149433, 0);
                if (value == FAIL) {
                    for (Entity& e : pool_) if (e.used && e.objType == 3 && e.alive() && e.summoned &&
                        (e.entry == NPC_SHADE_AVATAR || e.entry == NPC_AVATAR)) e.despawnMs = nowMs + 1;
                }
                for (Entity& go : goPool_) if (go.used && go.entry == GO_EVIL_CIRCLE) objectGone(go, nowMs);
            }
            return;
        }
        if (type == ST_MALFURION && value == IN_PROGRESS) {
            if (ek_.stMalfurionGuid) return;
            if (Entity* malfurion = summonCreature(15362, -660.5277f, -16.7117f, -90.8357f, 1.6055f, 0, nowMs)) {
                ek_.stMalfurionGuid = malfurion->guid; ek_.stMalfurionSpeech = 0; ek_.stMalfurionAt = nowMs + 3000;
                malfurion->npcFlags &= ~2u; emit(SimEvent::UnitField, malfurion->guid, 0, 147, (int32_t)malfurion->npcFlags, 0, 0);
                castSpell(*malfurion, SPELL_SPIRIT_SPAWN_IN, malfurion->guid, nullptr, nowMs, true, 0);
            }
            return;
        }
        if (type == ST_SECRET_CIRCLE && value == DONE) {   // the big lights, the idol; Atal'alarion is there
            ekRespawnObject(GO_ATALAI_LIGHT_BIG, -467.0f, 95.0f, 60.0f, nowMs);
            ekRespawnObject(GO_IDOL_OF_HAKKAR, -478.0f, 96.0f, 30.0f, nowMs);   // (vMaNGOS moved it in 2023)
            if (Entity* a = nearestOfEntry(NPC_ATALARION, -473.182f, 96.5247f, 60.0f)) {
                if (a->hidden) { a->hidden = false; emit(SimEvent::Appear, a->guid, 0, 0, 0); }
                a->unitFlags &= ~FL_IMMUNE_TO_PLAYER; a->reactState = 2;
                emit(SimEvent::UnitField, a->guid, 0, UF_FLAGS_, (int32_t)a->unitFlags, 0, 0);
                aiSay(*a, SAY_ATALALARION_SPAWN, -1, nullptr);
            }
        }
        if (type == ST_PROTECTORS && value == DONE) {
            bool all = true;
            for (uint32_t p : kProtectors) all = all && allSpawnsDead(p);
            if (all && !instData(100)) {
                instData_[map][100] = 1;
                ekObjectState(GO_JAMMALAN_BARRIER, 0);
                for (uint32_t who : {NPC_JAMMALAN, NPC_OGOM})
                    if (Entity* j = nearestOfEntry(who, -426.7f, -85.7f, 120.0f)) {
                        j->unitFlags &= ~FL_IMMUNE_TO_PLAYER; j->reactState = 2;
                        emit(SimEvent::UnitField, j->guid, 0, UF_FLAGS_, (int32_t)j->unitFlags, 0, 0);
                        if (who == NPC_JAMMALAN) aiSay(*j, SAY_JAMMALAN_INTRO, -1, nullptr);
                    }
            }
        }
        if (type == ST_JAMMALAN) {
            if (value == IN_PROGRESS) {   // the Atal'ai within 150 yd join in
                if (Entity* j = nearestOfEntry(NPC_JAMMALAN, -426.7f, -85.7f, 200.0f))
                    if (Entity* v = entity(j->victim))
                        for (Entity& e : pool_)
                            if (e.used && e.objType == 3 && e.alive() && !e.summoned && !e.victim && (e.entry == 5263 || e.entry == 5271 || e.entry == 5273) &&
                                std::hypot(e.x - j->x, e.y - j->y) < 150.0f)
                                ekHostileTo(e, *v);
            } else if (value == DONE) {
                if (Entity* s = nearestOfEntry(NPC_SHADE_OF_ERANIKUS, -658.4f, -35.8f, 200.0f)) {
                    s->unitFlags &= ~FL_IMMUNE_TO_PLAYER; s->reactState = 2;
                    emit(SimEvent::UnitField, s->guid, 0, UF_FLAGS_, (int32_t)s->unitFlags, 0, 0);
                }
                for (uint32_t who : {NPC_DREAMSCYTH, NPC_WEAVER})
                    if (Entity* d = nearestOfEntry(who, -467.0f, 95.0f, 200.0f)) {
                        if (d->hidden) { d->hidden = false; emit(SimEvent::Appear, d->guid, 0, 0, 0); }
                        d->unitFlags &= ~FL_IMMUNE_TO_PLAYER; d->reactState = 2;
                        emit(SimEvent::UnitField, d->guid, 0, UF_FLAGS_, (int32_t)d->unitFlags, 0, 0);
                        if (who == NPC_DREAMSCYTH) aiSay(*d, SAY_DREAMSCYTHE_INTRO, -1, nullptr);
                    }
            }
        }
        if (type == ST_ERANIKUS && value == IN_PROGRESS)   // the Nightmare dragonkin within 300 yd join in
            if (Entity* s = nearestOfEntry(NPC_SHADE_OF_ERANIKUS, -658.4f, -35.8f, 200.0f))
                if (Entity* v = entity(s->victim))
                    for (Entity& e : pool_)
                        if (e.used && e.objType == 3 && e.alive() && !e.summoned && !e.victim &&
                            (e.entry == 5277 || e.entry == 5280 || e.entry == 8319 || e.entry == 5283) && std::hypot(e.x - s->x, e.y - s->y) < 300.0f)
                            ekHostileTo(e, *v);
        return;
    }
    ekInstanceData3(type, value, nowMs);
}

void World::ekObjectUse2(Entity& go, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapUlda) {
        if (go.entry == GO_ALTAR_KEEPERS && instData(UL_STONE_KEEPERS) != DONE && !ek_.ulKeeper) {
            ekObjectState(GO_ALTAR_KEEPERS, 0);
            setInstData(UL_STONE_KEEPERS, IN_PROGRESS, nowMs);
        }
        if (go.entry == GO_ALTAR_ARCHAEDAS && instData(UL_ARCHAEDAS) != DONE && !ek_.ulArchOn) {
            ekObjectState(GO_ALTAR_ARCHAEDAS, 0);
            setInstData(UL_ARCHAEDAS, IN_PROGRESS, nowMs);
        }
        if (go.entry == GO_KEYSTONE && instData(UL_IRONAYA_DOOR) != DONE) setInstData(UL_IRONAYA_DOOR, DONE, nowMs);
        return;
    }
    if (map == kMapST) {
        for (uint32_t flame : GO_ETERNAL_FLAMES) if (go.entry == flame) {
            if (instData(ST_AVATAR) != IN_PROGRESS) return;
            if (Entity* shade = entity(ek_.stAvatarGuid); shade && hasAura(*shade, SPELL_BLOODKEEPER_SUPPRESSION)) {
                ekInstanceData2(ST_AVATAR, SPECIAL, nowMs);
                return;
            }
            if (std::find(ek_.stAvatarUsedFlames.begin(), ek_.stAvatarUsedFlames.end(), go.guid) != ek_.stAvatarUsedFlames.end()) return;
            ek_.stAvatarUsedFlames.push_back(go.guid);
            ekInstanceData2(ST_AVATAR, SPECIAL, nowMs);
            return;
        }
        int idx = -1;
        for (int i = 0; i < 6; ++i) if (go.entry == kStatues[i]) idx = i;
        if (idx < 0 || instData(ST_SECRET_CIRCLE) == DONE) return;
        if (instData(ST_SECRET_CIRCLE) != IN_PROGRESS) setInstData(ST_SECRET_CIRCLE, IN_PROGRESS, nowMs);
        if ((int)instData(101) == idx) {   // the right one: its green light
            instData_[map][101] = (uint32_t)idx + 1;
            ekRespawnObject(GO_ATALAI_LIGHT, go.x, go.y, 5.0f, nowMs);
            if (idx + 1 == 6) setInstData(ST_SECRET_CIRCLE, DONE, nowMs);
        } else if (Entity* atal = nearestOfEntry(NPC_ATALARION, go.x, go.y, 150.0f)) {
            // ProcessStatueUsed: a randomly selected nearby trap is activated by Atal'alarion.
            const uint32_t trapEntry = kAtalaiTraps[rng_.below(3)];
            if (Entity* trap = ekObject(trapEntry, go.x, go.y, 5.0f))
                if (const GoTemplate* t = data_ ? data_->gameObject(trap->entry) : nullptr; t && t->type == 6 && t->data[3])
                    castSpell(*atal, t->data[3], atal->guid, nullptr, nowMs, true, 0);
        }
        return;
    }
    ekObjectUse3(go, nowMs);
}

void World::ekDied2(Entity& e, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapUlda) {
        if (e.entry == NPC_STONE_KEEPER && !e.summoned) { ek_.ulKeeper = 0; setInstData(UL_STONE_KEEPERS, IN_PROGRESS, nowMs); }
        if (e.entry == NPC_ARCHAEDAS) setInstData(UL_ARCHAEDAS, DONE, nowMs);
        return;
    }
    if (map == kMapST) {
        if (e.entry == NPC_AVATAR) ekInstanceData2(ST_AVATAR, DONE, nowMs);
        if (e.entry == NPC_SUPPRESSOR && instData(ST_AVATAR) == IN_PROGRESS) {
            ek_.stAvatarBloodkeeper = true;
            if (Entity* shade = entity(ek_.stAvatarGuid)) removeAurasOf(*shade, SPELL_BLOODKEEPER_SUPPRESSION, nowMs);
            ek_.stAvatarFailAt = 0;
        }
        for (uint32_t p : kProtectors) if (e.entry == p && instData(ST_PROTECTORS) == DONE) ekInstanceData2(ST_PROTECTORS, DONE, nowMs);
        return;
    }
    ekDied3(e, nowMs);
}

void World::ekTick2(uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapUlda) { tickUldaman(nowMs); return; }
    if (map == kMapST) { tickSunkenTemple(nowMs); return; }
    ekTick3(nowMs);
}

void World::tickUldaman(uint32_t nowMs) {
    // the stone dwarves still asleep keep their stone (OnCreatureCreate: SetFrozenState)
    if (nowMs >= ek_.ulScanAt) {
        ek_.ulScanAt = nowMs + 1000;
        const bool keepersDone = instData(UL_STONE_KEEPERS) == DONE, archDone = instData(UL_ARCHAEDAS) == DONE;
        for (Entity& e : pool_) {
            if (!e.used || e.objType != 3 || !e.alive() || e.summoned) continue;
            bool freeze = false;
            if (e.entry == NPC_STONE_KEEPER) freeze = !keepersDone && e.guid != ek_.ulKeeper && !ek_.ulAwake.count(e.guid);
            else if (e.entry == NPC_IRONAYA) freeze = instData(UL_IRONAYA_DOOR) != DONE || ek_.ulIronayaAt;
            else if (e.entry == NPC_ARCHAEDAS) freeze = !archDone && !ek_.ulArchOn;
            else if (e.entry == NPC_CUSTODIAN || e.entry == NPC_HALLSHAPER || e.entry == NPC_GUARDIAN ||
                     (e.entry == NPC_VAULT_WARDER && std::hypot(e.x - kArchX, e.y - kArchY) < 35.0f))
                freeze = !archDone && !ek_.ulAwake.count(e.guid) && std::hypot(e.x - kArchX, e.y - kArchY) < 60.0f;
            else continue;
            if (freeze && !ekFrozen(e)) ekFreeze(e, true, nowMs);
        }
    }
    // the Stone Keeper awake with no one to fight: back to stone (EnterEvadeMode: FAIL)
    if (Entity* k = ek_.ulKeeper ? entity(ek_.ulKeeper) : nullptr) {
        ek_.ulAwake.insert(k->guid);
        if (k->alive() && !k->victim && !brain(*k, nowMs).inCombat) { ek_.ulAwake.clear(); setInstData(UL_STONE_KEEPERS, FAIL, nowMs); }
    }
    // the Keystone: Ironaya wakes and the seal opens
    if (ek_.ulIronayaAt && nowMs >= ek_.ulIronayaAt) {
        ek_.ulIronayaAt = 0;
        ekObjectState(GO_IRONAYA_SEAL, 0);
        if (Entity* i = nearestOfEntry(NPC_IRONAYA, -235.7f, 309.6f, 80.0f)) {
            ekFreeze(*i, false, nowMs);
            i->faction = 415; emit(SimEvent::UnitField, i->guid, 0, UF_FACTION_, 415, 0, 0);
            // go_keystone_chamber stores the user as her first victim: she comes for them on waking
            if (player_ && player_->alive()) { ekHostileTo(*i, *player_); aiSay(*i, 3261, -1, nullptr); }   // SAY_AGGRO
        }
    }
    // Ironaya in the fight (boss_ironaya): Arcing Smash (8374) on herself at once, then every
    // 13 s (her Arcing_Timer is never seeded in Reset, so the first tick casts); Knockaway
    // (10101) once under 50 %, wiping that victim's threat and turning to the next on the list;
    // War Stomp (11876) once under 25 %. Reset (evade) re-arms the two once-only casts.
    if (Entity* ir = ek_.ulIronaya ? entity(ek_.ulIronaya) : nearestOfEntry(NPC_IRONAYA, -235.7f, 309.6f, 80.0f)) {
        if (ek_.ulIronaya != ir->guid) {
            ek_.ulIronaya = ir->guid;
            ek_.ulIronayaArcingAt = 0; ek_.ulIronayaKnock = ek_.ulIronayaStomp = false;
        }
        if (ir->alive() && ir->victim && !ek_.ulIronayaAt) {
            const int hpPct = (int)((int64_t)ir->hp * 100 / std::max<uint32_t>(1, ir->maxHp));
            if (!ek_.ulIronayaKnock && hpPct < 50) {
                ek_.ulIronayaKnock = true;
                if (Entity* v = entity(ir->victim)) {
                    castSpell(*ir, 10101, v->guid, nullptr, nowMs, true, 0);   // SPELL_KNOCKAWAY
                    for (int i = 0; i < ir->threatCount; ++i)
                        if (ir->threat[i].who == v->guid) ir->threat[i].value = ir->threat[i].temp = 0;   // modifyThreatPercent(-100)
                    Entity* next = nullptr; int32_t best = 0;
                    for (int i = 0; i < ir->threatCount; ++i) {
                        if (ir->threat[i].who == v->guid || ir->threat[i].value <= best) continue;
                        if (Entity* o = entity(ir->threat[i].who); o && o->alive()) { next = o; best = ir->threat[i].value; }
                    }
                    if (next) { ir->victim = ir->target = next->guid; }
                }
            }
            if (nowMs >= ek_.ulIronayaArcingAt) {
                aiTryCast(*ir, ir, 8374, 0, 100, nowMs);   // SPELL_ARCINGSMASH, DoCastSpellIfCan on herself
                ek_.ulIronayaArcingAt = nowMs + 13000;
            }
            if (!ek_.ulIronayaStomp && hpPct < 25) {
                ek_.ulIronayaStomp = true;
                aiTryCast(*ir, ir, 11876, 0, 100, nowMs);   // SPELL_WSTOMP
            }
        } else if (ir->alive() && !ir->victim && !brain(*ir, nowMs).inCombat) {
            ek_.ulIronayaKnock = ek_.ulIronayaStomp = false;   // Reset
        }
    }
    // Archaedas's extracted copies: the pack's spell list carries his Ground Tremor (60 s, then
    // every 45 s) and its health events cast Awaken Earthen Guardians / Vault Warder at 66 / 33 %
    // with his summon lines - all of which the script below already does on the same timers, so
    // both fired twice. Strip the extracted copies at runtime (the shipped pack is fixed too);
    // the exporter now keeps them out via HANDPORTED_CASTS, landing with the bundle rebuild.
    if (Entity* a0 = nearestOfEntry(NPC_ARCHAEDAS, kArchX, kArchY, 80.0f); a0 && a0->alive()) {
        Brain& ab = brain(*a0, nowMs);
        ab.spells.erase(std::remove_if(ab.spells.begin(), ab.spells.end(),
                                       [](const Brain::Spell& sp) { return sp.e && sp.e->spell == SPELL_GROUND_TREMOR; }),
                        ab.spells.end());
        ab.events.erase(std::remove_if(ab.events.begin(), ab.events.end(), [&](const Brain::Holder& h) {
                            if (!h.ev || h.ev->type != 2 || !data_) return false;   // EV_HP
                            for (uint32_t act : h.ev->action) {
                                auto it = data_->aiScripts.find(act);
                                if (it == data_->aiScripts.end()) continue;
                                for (const ScriptStep& st : it->second)
                                    if (st.command == 15 && (st.datalong[0] == SPELL_AWAKEN_EARTHEN_GUARDIAN ||
                                                             st.datalong[0] == SPELL_AWAKEN_VAULT_WARDER)) return true;
                            }
                            return false;
                        }),
                        ab.events.end());
    }
    // Archaedas and his minions
    if (!ek_.ulArchOn) return;
    Entity* a = entity(ek_.ulArch);
    if (!a || !a->alive()) return;
    if (ek_.ulArchAt) {   // the awakening: 4 s, then at the nearest
        if (nowMs < ek_.ulArchAt) return;
        ek_.ulArchAt = 0;
        ekFreeze(*a, false, nowMs);
        ekHostileTo(*a, *player_);
        return;
    }
    Brain& b = brain(*a, nowMs);
    const bool outside = std::hypot(a->x - kArchX, a->y - kArchY) > 38.0f ||
                         (a->victim && entity(a->victim) && std::hypot(entity(a->victim)->x - kArchX, entity(a->victim)->y - kArchY) > 38.0f);
    if ((!a->victim && !b.inCombat) || outside) { setInstData(UL_ARCHAEDAS, FAIL, nowMs); a->victim = a->target = 0; a->threatCount = 0; return; }
    auto wake = [&](Entity& m, uint32_t spell) {
        castSpell(*a, spell, m.guid, nullptr, nowMs, true, 0);
        ek_.ulAwake.insert(m.guid);
        ek_.ulWaking.push_back({m.guid, nowMs + 3000});
    };
    if (nowMs >= ek_.ulMinionAt) {   // a wall minion
        ek_.ulMinionAt = nowMs + 10000;
        for (Entity& m : pool_)
            if (m.used && m.objType == 3 && m.alive() && (m.entry == NPC_CUSTODIAN || m.entry == NPC_HALLSHAPER) && ekFrozen(m) &&
                !ek_.ulAwake.count(m.guid) && std::hypot(m.x - kArchX, m.y - kArchY) < 60.0f) { wake(m, SPELL_AWAKEN_EARTHEN_DWARF); break; }
    }
    const int hpPct = (int)((int64_t)a->hp * 100 / std::max<uint32_t>(1, a->maxHp));
    if (!ek_.ulGuardians && hpPct <= 66) {
        ek_.ulGuardians = true;
        aiSay(*a, ARCH_SAY_SUMMON, -1, nullptr);
        for (Entity& m : pool_)
            if (m.used && m.objType == 3 && m.alive() && m.entry == NPC_GUARDIAN && std::hypot(m.x - kArchX, m.y - kArchY) < 60.0f) wake(m, SPELL_AWAKEN_EARTHEN_GUARDIAN);
    }
    if (!ek_.ulWarders && hpPct <= 33) {
        ek_.ulWarders = true;
        aiSay(*a, ARCH_SAY_SUMMON_2, -1, nullptr);
        for (Entity& m : pool_)
            if (m.used && m.objType == 3 && m.alive() && m.entry == NPC_VAULT_WARDER && std::hypot(m.x - kArchX, m.y - kArchY) < 35.0f) {
                m.faction = 415; emit(SimEvent::UnitField, m.guid, 0, UF_FACTION_, 415, 0, 0);
                wake(m, SPELL_AWAKEN_VAULT_WARDER);
            }
    }
    if (nowMs >= ek_.ulTremorAt && a->victim) { castSpell(*a, SPELL_GROUND_TREMOR, a->victim, nullptr, nowMs, false, 0); ek_.ulTremorAt = nowMs + 45000; }
    for (size_t i = 0; i < ek_.ulWaking.size();) {   // (the stone falls off: they join the fight)
        if (nowMs < ek_.ulWaking[i].second) { ++i; continue; }
        if (Entity* m = entity(ek_.ulWaking[i].first)) if (m->alive()) {
            castSpell(*m, SPELL_STONE_DWARF_AWAKEN, m->guid, nullptr, nowMs, true, 0);
            ekFreeze(*m, false, nowMs);
            if (Entity* v = entity(a->victim)) ekHostileTo(*m, *v);
        }
        ek_.ulWaking.erase(ek_.ulWaking.begin() + (long)i);
    }
    if (nowMs >= ek_.ulMinionSpellAt) {   // the custodians mend him under half health; the warders trample
        ek_.ulMinionSpellAt = nowMs + 10000;
        for (Entity& m : pool_) {
            if (!m.used || m.objType != 3 || !m.alive() || ekFrozen(m) || !ek_.ulAwake.count(m.guid)) continue;
            if (m.entry == NPC_CUSTODIAN && hpPct < 50) castSpell(m, SPELL_RECONSTRUCT, a->guid, nullptr, nowMs, false, 0);
            if (m.entry == NPC_VAULT_WARDER && m.victim) castSpell(m, SPELL_TRAMPLE, m.victim, nullptr, nowMs, false, 0);
        }
    }
}

// instance_sunken_temple::OnCreatureCreate: an encounter already past - its creature's immunity off (the tick below keeps
// the others out of reach until theirs)
void World::ekCreatureCreated(Entity& e) {
    if (ekMap5(inst_.map)) { ekCreatureCreated5(e); return; }
    if (inst_.map != kMapST) return;
    const bool circle = instData(ST_SECRET_CIRCLE) == DONE, prot = instData(100) != 0, jam = instData(ST_JAMMALAN) == DONE;
    const bool past = (e.entry == NPC_ATALARION && circle) || ((e.entry == NPC_JAMMALAN || e.entry == NPC_OGOM) && prot) ||
                      ((e.entry == NPC_SHADE_OF_ERANIKUS || e.entry == NPC_DREAMSCYTH || e.entry == NPC_WEAVER) && jam);
    if (past) e.unitFlags &= ~FL_IMMUNE_TO_PLAYER;
}

void World::tickSunkenTemple(uint32_t nowMs) {
    tickSunkenTempleAvatar(nowMs);
    if (player_ && !ek_.stMalfurionSceneDone && !ek_.stMalfurionGuid && questDone(8555) && questInLog(8733) && !questDone(8733) &&
        std::hypot(player_->x + 660.5277f, player_->y + 16.7117f) < 20.0f)
        ekInstanceData2(ST_MALFURION, IN_PROGRESS, nowMs);
    if (ek_.stMalfurionGuid && nowMs >= ek_.stMalfurionAt) {
        Entity* m = entity(ek_.stMalfurionGuid);
        if (!m || !m->alive()) { ek_.stMalfurionGuid = 0; ek_.stMalfurionSpeech = -1; ek_.stMalfurionSceneDone = true; }
        else {
            static const int32_t lines[] = {-1109001, -1109002, -1109003, -1109004};
            if (ek_.stMalfurionSpeech < 4) {
                aiSay(*m, lines[ek_.stMalfurionSpeech], -1, nullptr);
                ++ek_.stMalfurionSpeech;
                ek_.stMalfurionAt = nowMs + (ek_.stMalfurionSpeech == 1 ? 12000 : ek_.stMalfurionSpeech == 2 ? 12000 : ek_.stMalfurionSpeech == 3 ? 11000 : 4000);
            } else {
                m->npcFlags |= 2u; emit(SimEvent::UnitField, m->guid, 0, 147, (int32_t)m->npcFlags, 0, 0);
                ek_.stMalfurionGuid = 0; ek_.stMalfurionSpeech = -1; ek_.stMalfurionSceneDone = true;
            }
        }
    }
    if (nowMs < ek_.stScanAt) return;
    ek_.stScanAt = nowMs + 1000;
    const bool circle = instData(ST_SECRET_CIRCLE) == DONE, prot = instData(100) != 0, jam = instData(ST_JAMMALAN) == DONE;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.summoned) continue;
        auto hide = [&](bool h) {
            if (h && !e.hidden) { e.hidden = true; e.reactState = 0; e.victim = e.target = 0; emit(SimEvent::Vanish, e.guid, 0, 0, 0); }
        };
        auto immune = [&](bool im) {
            if (im && !(e.unitFlags & FL_IMMUNE_TO_PLAYER)) {
                e.unitFlags |= FL_IMMUNE_TO_PLAYER; e.reactState = 0; e.victim = e.target = 0; e.threatCount = 0;
                emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS_, (int32_t)e.unitFlags, 0, 0);
            }
        };
        if (e.entry == NPC_ATALARION && !circle) { hide(true); immune(true); }
        if ((e.entry == NPC_JAMMALAN || e.entry == NPC_OGOM) && !prot) immune(true);
        if (e.entry == NPC_SHADE_OF_ERANIKUS && !jam) { immune(true); if (e.standState != 3) setStandState(e, 3); }
        if (e.entry == NPC_SHADE_OF_ERANIKUS && jam && e.victim && e.standState) setStandState(e, 0);
        if ((e.entry == NPC_DREAMSCYTH || e.entry == NPC_WEAVER) && !jam) { hide(true); immune(true); }
        if (e.entry == NPC_DREAMSCYTH && e.victim && !ek_.stDreamAggro) { ek_.stDreamAggro = true; aiSay(e, SAY_DREAMSCYTHE_AGGRO, -1, nullptr); }
        if (e.entry == NPC_ATALARION && e.victim && !ek_.stAtalAggro) { ek_.stAtalAggro = true; aiSay(e, SAY_ATALALARION_AGGRO, -1, nullptr); }
    }
}

void World::sunkenTempleEvent(uint32_t eventId, uint32_t nowMs) {
    if (inst_.map != kMapST || eventId != 8502) return;
    if (instData(ST_AVATAR) != DONE && instData(ST_AVATAR) != IN_PROGRESS)
        ekInstanceData2(ST_AVATAR, IN_PROGRESS, nowMs);
}

void World::tickSunkenTempleAvatar(uint32_t nowMs) {
    if (instData(ST_AVATAR) != IN_PROGRESS) return;
    Entity* shade = entity(ek_.stAvatarGuid);
    if (ek_.stAvatarFailAt && nowMs >= ek_.stAvatarFailAt && shade && hasAura(*shade, SPELL_BLOODKEEPER_SUPPRESSION)) {
        aiSay(*shade, -1109015, -1, nullptr);
        ekInstanceData2(ST_AVATAR, FAIL, nowMs);
        return;
    }
    if (ek_.stAvatarSuppressAt && nowMs >= ek_.stAvatarSuppressAt && ek_.stAvatarFlames > 0 && ek_.stAvatarFlames < 4) {
        ek_.stAvatarSuppressAt = 0;
        const bool left = rng_.below(2) != 0;
        Entity* suppressor = summonCreature(NPC_SUPPRESSOR, left ? -420.629f : -512.015f, left ? 276.682f : 276.134f, -90.827f, 0, 0, nowMs);
        if (suppressor && shade && shade->alive()) {
            ekHostileTo(*suppressor, *player_);
            castSpell(*suppressor, SPELL_BLOODKEEPER_SUPPRESSION, shade->guid, nullptr, nowMs, true, 0);
        }
    }
    if (!ek_.stAvatarAt || nowMs < ek_.stAvatarAt || !shade || !shade->alive()) return;
    ek_.stAvatarAt = nowMs + 50000;
    std::vector<const Entity*> circles;
    for (const Entity& go : goPool_) if (go.used && go.entry == GO_EVIL_CIRCLE) circles.push_back(&go);
    if (circles.empty()) circles.push_back(nullptr);
    for (size_t i = 0; i < circles.size(); ++i) {
        const Entity* circle = circles[i];
        const float x = circle ? circle->x : -466.8673f, y = circle ? circle->y : 272.31204f, z = circle ? circle->z : -90.7441f;
        if (Entity* mob = summonCreature(NPC_HAKKARI_MINION, x, y, z, 0, 0, nowMs)) ekHostileTo(*mob, *player_);
    }
    if (ek_.stAvatarFirstWave || ek_.stAvatarBloodkeeper) {
        const Entity* circle = circles[rng_.below((uint32_t)circles.size())];
        if (Entity* mob = summonCreature(NPC_HAKKARI_BLOODKEEPER, circle ? circle->x : shade->x, circle ? circle->y : shade->y,
                                         circle ? circle->z : shade->z, 0, 0, nowMs)) ekHostileTo(*mob, *player_);
        ek_.stAvatarBloodkeeper = false; ek_.stAvatarFirstWave = false;
    }
}

}  // namespace offline
}  // namespace w3n
