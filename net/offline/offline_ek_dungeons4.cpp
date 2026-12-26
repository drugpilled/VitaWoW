// offline_ek_dungeons4.cpp - the Eastern Kingdoms dungeons' events, part 4 (see offline_ek_dungeons.cpp):
//   Blackrock Depths (instance_blackrock_depths, go_shadowforge_brazier, boss_doomrel, go_thunderbrew_laguer_keg,
//     go_relic_coffer_door, go_bar_ale_mug; with offline_instances.cpp's Ring of Law): the two Shadowforge Braziers lit
//     open the Iron Hall (Magmus's yell); Magmus shuts it while he fights and his death opens the throne room. The Tomb
//     of the Seven: challenged at Doom'rel (in-house: his option), the tomb shuts and the dwarves come one every 30 s,
//     Doom'rel last; dead - the Chest of the Seven and both doors open, a wipe puts them back. The three Thunderbrew Lager
//     Kegs broken bring Hurley Blackbreath and his cronies; the twelve Relic Coffers opened bring Watchman Doomgrip,
//     whose death opens the Secret Door. Three ales or boars taken from the bar - Plugger Spazzring comes for you; his
//     death turns the Grim Guzzler's patrons on you.
//   Blackrock Spire (instance_blackrock_spire, go_father_flame, at_blackrock_spire, at_ubrs_the_beast;
//     boss_pyroguard_emberseer / npc_geolier_main_noire in-house): the room runes (the alcoves' Blackhand mobs dead light
//     their rune; all seven open Emberseer's room); the Blackrock Altar - the Blackhand Incarcerators turn on you, and
//     with them dead Pyroguard Emberseer breaks free; his death opens both doors. The Seal of Ascension at the door to
//     Upper Blackrock lights the braziers and opens it. The stadium: Lord Victor Nefarius's speech, seven waves of
//     dragonkin and handlers a minute apart, then Rend's line and Gyth - Rend jumps down at 20 % (Gyth's own script) -
//     both dead, Nefarius's line and the exit opens. Father Flame: two hatchers, four mixed waves of the rookery, then
//     Solakar Flamewreath. The Beast charges whoever reaches his hall. Drakkisath's death opens his doors.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "offline_core.hpp"

namespace w3n {
namespace offline {
const char* gmGossipText(const Entity& e, uint32_t grubbisState);   // (offline_ek_dungeons.cpp)

namespace {
constexpr uint32_t kMapBRS = 229, kMapBRD = 230;
constexpr uint32_t NOT_STARTED = 0, IN_PROGRESS = 1, FAIL = 2, DONE = 3, SPECIAL = 4;
constexpr int kYell = 14;
constexpr uint32_t FL_IMMUNE_TO_PLAYER = 0x100u;
// ---- Blackrock Depths
constexpr uint32_t BRD_TOMB = 3, BRD_LYCEUM = 4, BRD_IRON_HALL = 5, BRD_THUNDERBREW = 6, BRD_RELIC = 7, BRD_DOOMGRIP = 8, BRD_PLUGGER = 34;
constexpr uint32_t NPC_MAGMUS = 9938, NPC_DOOMREL = 9039, NPC_HURLEY = 9537, NPC_HURLEY_CRONY = 9541, NPC_DOOMGRIP = 9476, NPC_PLUGGER = 9499;
constexpr uint32_t NPC_JAIL_DUGHAL = 9022, NPC_JAIL_TOBIAS = 9679, NPC_JAIL_OGRABISI = 9677, NPC_JAIL_SHILL = 9678,
                   NPC_JAIL_CREST = 9680, NPC_JAIL_JAZ = 9681;
constexpr uint32_t kSeven[7] = {9035, 9038, 9040, 9037, 9036, 9034, 9039};   // Anger'rel, Seeth'rel, Dope'rel, Gloom'rel, Vile'rel, Hate'rel, Doom'rel
constexpr uint32_t kPatrons[3] = {9545, 9547, 9554};
constexpr uint32_t GO_GOLEM_ROOM_N = 170573, GO_GOLEM_ROOM_S = 170574, GO_THRONE_ROOM = 170575, GO_TOMB_ENTER = 170576, GO_TOMB_EXIT = 170577,
                   GO_CHEST_SEVEN = 169243, GO_SECRET_DOOR = 174553, GO_THUNDERBREW_KEG = 164911, GO_ALE_MUG = 165738, GO_BOAR = 165739;
constexpr int32_t YELL_MAGMUS = 5430;
constexpr uint32_t FACTION_DARK_IRON = 54;
// ---- Blackrock Spire
constexpr uint32_t BRS_ROOM_EVENT = 0, BRS_EMBERSEER = 1, BRS_STADIUM = 3, BRS_UBRS_DOOR = 5, BRS_SOLAKAR = 6, BRS_DRAKKISATH = 7;
constexpr uint32_t NPC_NEFARIUS = 10162, NPC_REND = 10429, NPC_GYTH = 10339, NPC_SOLAKAR = 10264, NPC_ROOKERY_GUARDIAN = 10258,
                   NPC_ROOKERY_HATCHER = 10683, NPC_DRAKKISATH = 10363, NPC_THE_BEAST = 10430, NPC_CHROMATIC_WHELP = 10442,
                   NPC_CHROMATIC_DRAGON = 10447, NPC_BLACKHAND_HANDLER = 10742, NPC_EMBERSEER = 9816, NPC_INCARCERATOR = 10316,
                   NPC_BLACKHAND_SUMMONER = 9818, NPC_BLACKHAND_VETERAN = 9819;
constexpr uint32_t NPC_BLACKHAND_ELITE = 10317;
constexpr uint32_t GO_EMBERSEER_IN = 175244, GO_EMBERSEER_OUT = 175153, GO_GYTH_ENTRY_DOOR = 164726, GO_GYTH_COMBAT_DOOR = 175185,
                   GO_GYTH_EXIT_DOOR = 175186, GO_DRAKKISATH_DOOR1 = 175946, GO_DRAKKISATH_DOOR2 = 175947, GO_BLACKROCK_ALTAR = 175706,
                   GO_FATHER_FLAME = 175245, GO_DOOR_UBRS = 164725;
constexpr uint32_t kRoomRunes[7] = {175197, 175199, 175195, 175200, 175198, 175196, 175194};   // rooms 1-7
constexpr uint32_t kBraziers[6] = {175528, 175529, 175530, 175531, 175532, 175533};
constexpr uint32_t AT_ENTER_UBRS = 2046, AT_STADIUM = 2026, AT_THE_BEAST = 2066, ITEM_SEAL_OF_ASCENSION = 12344;
constexpr int32_t SAY_NEFARIUS_INTRO_1 = 5635, SAY_NEFARIUS_INTRO_2 = 5640, SAY_NEFARIUS_LOSE1 = 5709, SAY_REND_ATTACK = 5722,
                  SAY_NEFARIUS_WARCHIEF = 5720, SAY_NEFARIUS_PACING = 5721, SAY_NEFARIUS_VICTORY = 5824, SAY_ROOKERY_EVENT_START = 5538;
constexpr uint32_t kStadiumWaves[7][5] = {
    {NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_DRAGON, 0},
    {NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_DRAGON, 0},
    {NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_DRAGON, NPC_BLACKHAND_HANDLER, 0},
    {NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_DRAGON, NPC_BLACKHAND_HANDLER, 0},
    {NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_DRAGON, NPC_BLACKHAND_HANDLER},
    {NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_DRAGON, NPC_CHROMATIC_DRAGON, NPC_BLACKHAND_HANDLER},
    {NPC_CHROMATIC_WHELP, NPC_CHROMATIC_WHELP, NPC_CHROMATIC_DRAGON, NPC_CHROMATIC_DRAGON, NPC_BLACKHAND_HANDLER}};
struct StadiumSpectator { uint32_t entry; float sx, sy, sz, so, tx, ty, tz, to; };
constexpr StadiumSpectator kStadiumSpectators[12] = {
    {NPC_BLACKHAND_VETERAN, 163.3209f,-340.9818f,111.0216f,4.818223f,160.619f,-395.826f,121.9752f,-1.502597f},
    {NPC_BLACKHAND_VETERAN, 164.2471f,-339.0313f,111.0368f,1.413717f,162.1428f,-395.1175f,121.9751f,-1.67753f},
    {NPC_BLACKHAND_VETERAN, 161.124f,-339.5178f,111.0381f,3.001966f,158.6822f,-395.7097f,121.9753f,-1.787977f},
    {NPC_BLACKHAND_ELITE, 162.5045f,-337.8101f,111.0367f,4.13643f,164.384f,-395.3787f,121.9751f,-1.502597f},
    {NPC_BLACKHAND_VETERAN, 160.9896f,-337.7715f,111.0368f,1.117011f,156.9669f,-395.2188f,121.9752f,-1.678662f},
    {NPC_BLACKHAND_VETERAN, 161.8347f,-335.7923f,111.0352f,2.286381f,166.2515f,-395.0366f,121.975f,-1.791467f},
    {NPC_BLACKHAND_VETERAN, 113.9726f,-366.0805f,116.9195f,6.252025f,143.814f,-396.7092f,121.9753f,-1.40136f},
    {NPC_BLACKHAND_VETERAN, 112.7245f,-368.9635f,116.9307f,4.677482f,145.3893f,-396.1959f,121.9752f,-1.419479f},
    {NPC_BLACKHAND_VETERAN, 110.5757f,-368.2123f,116.9278f,4.310963f,142.1598f,-396.0284f,121.9752f,-1.661444f},
    {NPC_BLACKHAND_ELITE, 109.3343f,-366.4785f,116.9261f,2.740167f,147.7274f,-396.3042f,121.9753f,-1.40136f},
    {NPC_BLACKHAND_VETERAN, 110.1331f,-363.9824f,116.9272f,0.5235988f,139.9446f,-396.7277f,121.9753f,-1.428414f},
    {NPC_BLACKHAND_VETERAN, 111.9971f,-363.0948f,116.929f,5.951573f,149.3754f,-395.7497f,121.9753f,-1.714769f}};
}  // namespace

bool World::ekMap4(uint32_t map) { return map == kMapBRS || map == kMapBRD || ekMap5(map); }

void World::ekInstanceData4(uint32_t type, uint32_t value, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapBRD) {
        if (type == BRD_LYCEUM && value == DONE) {
            ekObjectState(GO_GOLEM_ROOM_N, 0); ekObjectState(GO_GOLEM_ROOM_S, 0);
            if (Entity* m = nearestOfEntry(NPC_MAGMUS, player_ ? player_->x : 1380.0f, player_ ? player_->y : -550.0f, 400.0f)) aiSay(*m, YELL_MAGMUS, kYell, nullptr);
        }
        if (type == BRD_IRON_HALL) {
            if (value == IN_PROGRESS) { ekObjectState(GO_GOLEM_ROOM_N, 1); ekObjectState(GO_GOLEM_ROOM_S, 1); }
            else { ekObjectState(GO_GOLEM_ROOM_N, 0); ekObjectState(GO_GOLEM_ROOM_S, 0); if (value == DONE) ekObjectState(GO_THRONE_ROOM, 0); }
        }
        if (type == BRD_TOMB) {
            if (value == IN_PROGRESS) ekObjectState(GO_TOMB_ENTER, 1);
            else if (value == FAIL) ekObjectState(GO_TOMB_ENTER, 0);
            else if (value == DONE) {
                ekRespawnObject(GO_CHEST_SEVEN, 1270.0f, -284.5f, 20.0f, nowMs);   // (vMaNGOS moved it in 2023)
                ekObjectState(GO_TOMB_EXIT, 0); ekObjectState(GO_TOMB_ENTER, 0);
            }
        }
        if (type == BRD_DOOMGRIP && value == DONE) ekObjectState(GO_SECRET_DOOR, 0);
        return;
    }
    if (map == kMapBRS) {
        if (type == BRS_ROOM_EVENT && value == DONE) ekObjectState(GO_EMBERSEER_IN, 0);
        if (type == BRS_DRAKKISATH && value == DONE) { ekObjectState(GO_DRAKKISATH_DOOR1, 0); ekObjectState(GO_DRAKKISATH_DOOR2, 0); }
        if (type == BRS_EMBERSEER) {
            if (value == IN_PROGRESS) ekObjectState(GO_EMBERSEER_IN, 1);
            else { ekObjectState(GO_EMBERSEER_IN, 0); if (value == DONE) ekObjectState(GO_EMBERSEER_OUT, 0); }
        }
        if (type == BRS_STADIUM) {
            if (value == IN_PROGRESS) {
                ekObjectState(GO_GYTH_ENTRY_DOOR, 1);
                ek_.brsStage = 1; ek_.brsAt = nowMs + 1000; ek_.brsWave = 0; ek_.brsMobs.clear(); ek_.brsGyth = ek_.brsRend = 0; ek_.brsRendWait = 0;
                ek_.brsSpectators.clear(); ek_.brsSpectatorsSpawned = false;
            } else if (value == DONE) {
                ekObjectState(GO_GYTH_ENTRY_DOOR, 0); ekObjectState(GO_GYTH_EXIT_DOOR, 0);
                for (uint64_t g : ek_.brsSpectators) if (Entity* s = entity(g)) s->despawnMs = nowMs + 1;
                ek_.brsSpectators.clear();
                ek_.brsStage = 0;
            } else if (value == FAIL) {   // a wipe: everyone summoned goes, the door opens again
                ekObjectState(GO_GYTH_ENTRY_DOOR, 0);
                for (uint64_t g : ek_.brsMobs) if (Entity* m = entity(g)) if (m->alive()) m->despawnMs = nowMs + 1;
                for (uint64_t g : {ek_.brsGyth, ek_.brsRend}) if (Entity* m = entity(g)) m->despawnMs = nowMs + 1;
                for (uint64_t g : ek_.brsSpectators) if (Entity* s = entity(g)) s->despawnMs = nowMs + 1;
                ek_.brsSpectators.clear(); ek_.brsSpectatorsSpawned = false;
                ek_.brsMobs.clear(); ek_.brsStage = 0;
                instData_[map][BRS_STADIUM] = NOT_STARTED;
            }
        }
        if (type == BRS_UBRS_DOOR && value == DONE) { ek_.brsDoorStep = 1; ek_.brsDoorAt = nowMs + 2000; }
        return;
    }
    ekInstanceData5(type, value, nowMs);
}

void World::ekObjectUse4(Entity& go, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapBRD && instData(38) == 1 &&
        (go.entry == 170562 || go.entry == 170566 || go.entry == 170567 || go.entry == 170568 || go.entry == 170569 || go.entry == 170561))
        instData_[map][go.entry] = 1;   // Jailbreak: the clicked cell / supply door
    if (map == kMapBRD && go.entry == 164819 && !instanceFlag(9437)) {   // go_dark_keeper_portrait: one Dark Keeper (the vault's key), his nameplate
        setInstanceFlag(9437);   // (TYPE_VAULT DONE)
        ek_.darkKeeper = 1 + rng_.below(6);   // (summoned once you come near him: the world is kept around you)
        const uint32_t k = ek_.darkKeeper - 1;
        summonObject(164820 + k, 831.54f, -339.529f, -46.682f, 0.802851f, 0, nowMs);
        return;
    }
    if (map == kMapBRD) {
        if (go.entry == 174744 || go.entry == 174745) {   // go_shadowforge_brazier: the first lit - in progress, the second - done
            if (std::find(ek_.brdBraziers.begin(), ek_.brdBraziers.end(), go.entry) != ek_.brdBraziers.end()) return;
            ek_.brdBraziers.push_back(go.entry);
            setInstData(BRD_LYCEUM, instData(BRD_LYCEUM) == IN_PROGRESS ? DONE : IN_PROGRESS, nowMs);
        }
        if (go.entry == GO_THUNDERBREW_KEG && instData(BRD_THUNDERBREW) != DONE &&
            std::find(ek_.brdKegs.begin(), ek_.brdKegs.end(), go.guid) == ek_.brdKegs.end()) {
            ek_.brdKegs.push_back(go.guid);
            if (ek_.brdKegs.size() >= 3) {   // Hurley Blackbreath and four cronies come for the beer
                instData_[map][BRD_THUNDERBREW] = DONE;
                // go_thunderbrew_laguer_keg (remainders 45): Hurley runs his waypoint
                // path in (MoveWaypoint, not walking) with the cronies in formation
                // round him (3 yd, quarter turns, move/aggro/evade together) - he
                // does not appear already attacking whoever broke the third keg
                if (Entity* h = summonCreature(NPC_HURLEY, 856.087f, -149.747f, -49.672f, 0.059f, 300000, nowMs)) {
                    h->homeX = h->x; h->homeY = h->y; h->homeZ = h->z; h->homeO = h->o;
                    if (data_) {
                        auto it = data_->waypointsByEntry.find(NPC_HURLEY);
                        if (it != data_->waypointsByEntry.end() && !it->second.empty()) {
                            Brain& b = brain(*h, nowMs);
                            b.path = &it->second; b.wp = 0; b.pathOnce = true;
                            b.pathRun = true; b.wpWaitUntil = nowMs + 1000;
                        }
                    }
                    for (int i = 0; i < 4; ++i) {
                        const float a = (float)rng_.below(628) / 100.0f, r = (float)rng_.below(200) / 100.0f;
                        if (Entity* c = summonCreature(NPC_HURLEY_CRONY, 856.087f + std::cos(a) * r, -149.747f + std::sin(a) * r, -49.672f, 0.059f, 0, nowMs)) {
                            c->homeX = c->x; c->homeY = c->y; c->homeZ = c->z; c->homeO = c->o;
                            joinCreatureGroup(*c, *h, 3.0f, (float)i * 1.5708f, 0x001u | 0x002u | 0x004u);
                        }
                    }
                }
            }
        }
        if (go.entry >= 174554 && go.entry <= 174566 && go.entry != 174565 && instData(BRD_RELIC) != DONE &&
            std::find(ek_.brdCoffers.begin(), ek_.brdCoffers.end(), go.entry) == ek_.brdCoffers.end()) {
            ek_.brdCoffers.push_back(go.entry);
            size_t all = 0;   // (twelve in the original; as many as the pack has)
            if (data_) for (const GoSpawn& sp : data_->goSpawns) if (sp.map == kMapBRD && sp.entry >= 174554 && sp.entry <= 174566 && sp.entry != 174565) ++all;
            if (ek_.brdCoffers.size() >= std::min<size_t>(12, std::max<size_t>(all, 1))) {   // all of them: Watchman Doomgrip
                instData_[map][BRD_RELIC] = DONE;
                if (Entity* d = summonCreature(NPC_DOOMGRIP, 819.45f, -348.96f, -50.49f, 0.35f, 300000, nowMs)) ekHostileTo(*d, *player_);
            }
        }
        if ((go.entry == GO_ALE_MUG || go.entry == GO_BOAR) && instData(BRD_PLUGGER) != IN_PROGRESS && instData(BRD_PLUGGER) != DONE) {
            // go_bar_ale_mug / go_roasted_boar: Plugger warns the thief twice, then comes for them
            Entity* pl = nearestOfEntry(NPC_PLUGGER, go.x, go.y, 80.0f);
            if (pl && player_) pl->o = std::atan2(player_->y - pl->y, player_->x - pl->x);   // SetFacingToObject
            if (++ek_.brdStolen >= 3) {   // AttackThief
                instData_[map][BRD_PLUGGER] = IN_PROGRESS;
                if (pl) {
                    aiSay(*pl, rng_.below(2) ? 5267 : 5060, kYell, nullptr);   // YELL_AGRRO_1 / _2
                    pl->faction = FACTION_DARK_IRON; emit(SimEvent::UnitField, pl->guid, 0, 35, (int32_t)pl->faction, 0, 0);
                    ekHostileTo(*pl, *player_);
                }
            } else if (pl) {   // WarnThief
                static const int32_t kWarn[3] = {5054, 5053, 5055};   // YELL_STOLEN_1..3
                aiSay(*pl, kWarn[rng_.below(3)], kYell, nullptr);
            }
        }
        return;
    }
    if (map == kMapBRS) {
        if (go.entry == GO_BLACKROCK_ALTAR && instData(BRS_EMBERSEER) != IN_PROGRESS && instData(BRS_EMBERSEER) != DONE) {   // the incarcerators turn on you
            setInstData(BRS_EMBERSEER, IN_PROGRESS, nowMs);
            for (Entity& e : pool_)
                if (e.used && e.objType == 3 && e.alive() && e.entry == NPC_INCARCERATOR && std::hypot(e.x - 144.4f, e.y + 258.0f) < 50.0f) ekHostileTo(e, *player_);
        }
        if (go.entry == GO_FATHER_FLAME && instData(BRS_SOLAKAR) != IN_PROGRESS && instData(BRS_SOLAKAR) != DONE) {
            Entity* dr = nearestOfEntry(NPC_DRAKKISATH, go.x, go.y, 600.0f);
            if (!dr || dr->alive()) { setInstData(BRS_SOLAKAR, IN_PROGRESS, nowMs); ek_.brsFlameAt = nowMs + 5000; ek_.brsFlameWave = 0; }
        }
        return;
    }
    ekObjectUse5(go, nowMs);
}

void World::ekDied4(Entity& e, uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == 229 && e.entry == 10220 && !instanceFlag(10268)) {   // boss_halycon JustDied: Gizrul the Slavener comes for you
        setInstanceFlag(10268);
        // (her emote is a literal in the script, no broadcast text: not shown)
        if (Entity* gz = summonCreature(10268, -167.58f, -382.41f, 64.401f, 1.563f, 0, nowMs)) {
            gz->homeX = -172.633f; gz->homeY = -324.253f; gz->homeZ = 64.401f; gz->homeO = 4.74f;
            if (Entity* t = raidVictim()) sendAt(*gz, *t);
        }
    }
    if (map == kMapBRD) {
        if ((e.entry == 9023 || e.entry == 9682) && instData(38) == 1) {
            failQuest(4322);
            setInstData(38, 2, nowMs);   // vMaNGOS FAIL
        }
        if (e.entry == NPC_MAGMUS) setInstData(BRD_IRON_HALL, DONE, nowMs);
        if (e.entry == NPC_DOOMREL && instData(BRD_TOMB) == IN_PROGRESS) setInstData(BRD_TOMB, DONE, nowMs);
        if (e.entry == NPC_DOOMGRIP) setInstData(BRD_DOOMGRIP, DONE, nowMs);
        if (e.entry == NPC_PLUGGER) {   // the bar turns on you
            instData_[map][BRD_PLUGGER] = DONE;
            for (Entity& p : pool_)
                if (p.used && p.objType == 3 && p.alive() && std::find(std::begin(kPatrons), std::end(kPatrons), p.entry) != std::end(kPatrons)) {
                    p.faction = FACTION_DARK_IRON; emit(SimEvent::UnitField, p.guid, 0, 35, (int32_t)p.faction, 0, 0);
                    if (p.standState) setStandState(p, 0);
                }
        }
        return;
    }
    if (map == kMapBRS) {
        if (e.entry == NPC_EMBERSEER) setInstData(BRS_EMBERSEER, DONE, nowMs);
        if (e.entry == NPC_DRAKKISATH) setInstData(BRS_DRAKKISATH, DONE, nowMs);
        if ((e.entry == NPC_BLACKHAND_SUMMONER || e.entry == NPC_BLACKHAND_VETERAN) && instData(BRS_ROOM_EVENT) == IN_PROGRESS) {
            for (int i = 0; i < 7; ++i) {   // its alcove empty: the room's rune goes out
                auto& room = ek_.brsRooms[i];
                if (room.empty()) continue;
                room.erase(std::remove(room.begin(), room.end(), e.guid), room.end());
                if (room.empty()) ekObjectState(kRoomRunes[i], 0);
            }
            bool any = false;
            for (auto& room : ek_.brsRooms) any = any || !room.empty();
            if (!any) setInstData(BRS_ROOM_EVENT, DONE, nowMs);
        }
        return;
    }
    ekDied5(e, nowMs);
}

void World::ekTick4(uint32_t nowMs) {
    const uint32_t map = inst_.map;
    if (map == kMapBRD) { tickBlackrockDepths(nowMs); return; }
    if (map == kMapBRS) { tickBlackrockSpire(nowMs); return; }
    ekTick5(nowMs);
}

const char* World::ekGossipText2(const Entity& e) const { return ekGossipText4(e); }
bool World::ekGossipSelect2(Entity& e, uint32_t nowMs) { return ekGossipSelect4(e, nowMs); }
void World::ekAreaTrigger2(uint32_t id, uint32_t nowMs) { ekAreaTrigger4(id, nowMs); }

const char* World::ekGossipText4(const Entity& e) const {
    if (inst_.map == 90) if (const char* t = gmGossipText(e, instData(0))) return t;
    if (inst_.map == kMapBRD && e.entry == NPC_JAIL_DUGHAL && e.alive() && instData(38) == 1 && instData(170562))
        return "I will follow you out of this cell.";
    if (inst_.map == kMapBRD && e.entry == NPC_JAIL_TOBIAS && e.alive() && instData(38) == 1 && instData(170566))
        return "Come with us, Tobias.";
    if (inst_.map == kMapBRD && e.entry == NPC_DOOMREL && e.alive() && instData(BRD_TOMB) != IN_PROGRESS && instData(BRD_TOMB) != DONE)
        return "Your bondage is at an end, Doom'rel. I challenge you!";
    return ekGossipText5(e);
}

bool World::ekGossipSelect4(Entity& e, uint32_t nowMs) {
    if (inst_.map == 90 && gmGossipText(e, instData(0))) { gmStart(e, nowMs); return true; }
    if (inst_.map == kMapBRD && e.entry == NPC_JAIL_DUGHAL && ekGossipText4(e)) {
        if (!data_) return true;
        auto it = data_->escorts.find(NPC_JAIL_DUGHAL);
        if (it == data_->escorts.end() || it->second.empty()) return true;
        e.npcFlags &= ~1u;
        emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
        startEscort(e, it->second.front(), nowMs);
        return true;
    }
    if (inst_.map == kMapBRD && e.entry == NPC_JAIL_TOBIAS && ekGossipText4(e)) {
        if (!data_) return true;
        auto it = data_->escorts.find(NPC_JAIL_TOBIAS);
        if (it == data_->escorts.end() || it->second.empty()) return true;
        e.npcFlags &= ~1u;
        emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
        startEscort(e, it->second.front(), nowMs);
        return true;
    }
    if (inst_.map == kMapBRD && e.entry == NPC_DOOMREL && ekGossipText4(e)) {   // the Seven, one every 30 s
        setInstData(BRD_TOMB, IN_PROGRESS, nowMs);
        ek_.brdSeven = 0; ek_.brdSevenAt = nowMs; ek_.brdSevenCheck = nowMs + 25000;
        return true;
    }
    return ekGossipSelect5(e, nowMs);
}

void World::ekAreaTrigger4(uint32_t id, uint32_t nowMs) {
    if (inst_.map == kMapBRS) {
        if (id == AT_ENTER_UBRS) {
            if (instData(BRS_ROOM_EVENT) == NOT_STARTED) {   // DoSortRoomEventMobs: the alcoves' Blackhand mobs within 10 yd of each rune
                for (int i = 0; i < 7; ++i) {
                    ek_.brsRooms[i].clear();
                    Entity* rune = ekObject(kRoomRunes[i], player_->x, player_->y, 400.0f);
                    if (!rune) continue;
                    for (Entity& m : pool_)
                        if (m.used && m.objType == 3 && m.alive() && (m.entry == NPC_BLACKHAND_SUMMONER || m.entry == NPC_BLACKHAND_VETERAN) &&
                            std::hypot(m.x - rune->x, m.y - rune->y) < 10.0f)
                            ek_.brsRooms[i].push_back(m.guid);
                }
                instData_[inst_.map][BRS_ROOM_EVENT] = IN_PROGRESS;
            }
            if (hasItemInBags(ITEM_SEAL_OF_ASCENSION) && instData(BRS_UBRS_DOOR) != DONE) setInstData(BRS_UBRS_DOOR, DONE, nowMs);
        }
        if (id == AT_STADIUM && instData(BRS_STADIUM) != IN_PROGRESS && instData(BRS_STADIUM) != DONE) setInstData(BRS_STADIUM, IN_PROGRESS, nowMs);
        if (id == AT_THE_BEAST)
            if (Entity* b = nearestOfEntry(NPC_THE_BEAST, player_->x, player_->y, 200.0f)) if (b->alive() && !b->victim) ekHostileTo(*b, *player_);
        return;
    }
    ekAreaTrigger5(id, nowMs);
}

namespace {
const float kKeepers[6][5] = {{9437, 815.60f, -168.54f, -49.75f, 5.97f}, {9438, 846.66f, -317.18f, -50.29f, 3.90f},
                              {9439, 963.27f, -343.73f, -71.74f, 2.22f}, {9441, 545.49f, -162.49f, -35.46f, 5.86f},
                              {9442, 681.52f, -11.55f, -60.06f, 1.98f}, {9443, 803.64f, -248.00f, -43.30f, 2.60f}};
}

void World::tickBlackrockDepths(uint32_t nowMs) {
    // the Dark Keeper the portrait chose: at his post until he dies
    if (ek_.darkKeeper && ek_.darkKeeper < 7) {
        const float* k = kKeepers[ek_.darkKeeper - 1];
        Entity* dk = ek_.darkKeeperGuid ? entity(ek_.darkKeeperGuid) : nullptr;
        if (dk && dk->dead) ek_.darkKeeper = 7;
        else if (!dk && std::hypot(player_->x - k[1], player_->y - k[2]) < 100.0f)
            if (Entity* n = summonCreature((uint32_t)k[0], k[1], k[2], k[3], k[4], 0, nowMs)) ek_.darkKeeperGuid = n->guid;
    }
    if (instData(38) == 1) {   // Jailbreak: the freed prisoners are gone once their walk is done (npc_dughal_stormwing / npc_tobias_seecher UpdateEscortAI: SetVisibility OFF)
        auto gone = [&](uint32_t entry, uint32_t flag) {
            if (instData(flag) != 3) return;
            if (Entity* n = nearestOfEntry(entry, player_->x, player_->y, 300.0f)) if (!n->hidden) { n->hidden = true; emit(SimEvent::Vanish, n->guid, 0, 0, 0); }
        };
        gone(NPC_JAIL_DUGHAL, 39); gone(NPC_JAIL_TOBIAS, 41);
    }
    if (instData(38) == 1 && ek_.brdJailWindsor) {   // Marshal Windsor's Aggro: one of three lines
        if (Entity* w = entity(ek_.brdJailWindsor)) {
            if (w->victim && !ek_.brdWindsorFight) {
                const uint32_t pick = rng_.below(3);
                aiSay(*w, pick == 0 ? 5253 : pick == 1 ? 5252 : 5250, -1, pick == 2 ? player_ : nullptr);
            }
            ek_.brdWindsorFight = w->victim != 0;
        }
    }
    if (instData(38) == 1 && ek_.brdJailReginald) {   // Reginald's EnterCombat: Windsor's Frenzy and the line for what he fights; EnterEvadeMode ends the Frenzy
        if (Entity* r = entity(ek_.brdJailReginald)) {
            if (r->victim && !ek_.brdReginaldFight) {
                castSpell(*r, 15167, r->guid, nullptr, nowMs, true, 0);
                if (const Entity* v = entity(r->victim)) {
                    if (v->entry == NPC_JAIL_OGRABISI || v->entry == NPC_JAIL_JAZ) aiSay(*r, 5265, -1, nullptr);
                    else if (v->entry == NPC_JAIL_CREST || v->entry == NPC_JAIL_SHILL) aiSay(*r, 5249, -1, nullptr);
                }
            } else if (!r->victim && ek_.brdReginaldFight && !brain(*r, nowMs).inCombat) removeSpellAura(*r, 15167, 0);
            ek_.brdReginaldFight = r->victim != 0;
        }
    }
    if (instData(38) == 1 && ek_.brdJailWindsor) {
        if (Entity* w = entity(ek_.brdJailWindsor)) {
            Brain& b = brain(*w, nowMs);
            if (b.wpWaitUntil == UINT32_MAX && instData(170562) && !ek_.brdJailDoorReacted) {
                aiSay(*w, 5230, -1, nullptr);
                ek_.brdJailDoorReacted = true;
            }
            if (b.wpWaitUntil == UINT32_MAX && instData(39) == 1) {
                aiSay(*w, 5213, -1, player_);
                b.wpWaitUntil = nowMs;
            }
        }
    }
    if (instData(38) == 1 && ek_.brdJailReginald) {
        Entity* r = entity(ek_.brdJailReginald);
        if (!r || !r->alive()) { ek_.brdJailReginaldPause = 0; }
        else {
            Brain& b = brain(*r, nowMs);
            auto resume = [&]() { b.wpWaitUntil = nowMs; ek_.brdJailReginaldPause = 0; ek_.brdJailFightStarted = false; };
            const uint32_t door = ek_.brdJailReginaldPause == 7 ? 170568 : ek_.brdJailReginaldPause == 11 ? 170569 : 170567;
            if (ek_.brdJailReginaldPause == 23) {
                if (instData(41) == 1) resume();
            } else if (ek_.brdJailReginaldPause && b.wpWaitUntil == UINT32_MAX) {
                Entity* a = nullptr; Entity* c = nullptr;
                if (ek_.brdJailReginaldPause == 7) { a = nearestOfEntry(NPC_JAIL_JAZ, r->x, r->y, 200.0f); c = nearestOfEntry(NPC_JAIL_OGRABISI, r->x, r->y, 200.0f); }
                else if (ek_.brdJailReginaldPause == 11) a = nearestOfEntry(NPC_JAIL_SHILL, r->x, r->y, 200.0f);
                else if (ek_.brdJailReginaldPause == 20) a = nearestOfEntry(NPC_JAIL_CREST, r->x, r->y, 200.0f);
                if (!ek_.brdJailFightStarted && instData(door)) {
                    if (a && a->alive()) { setFactionOf(*a, FACTION_DARK_IRON); ekHostileTo(*a, *r); ekHostileTo(*r, *a); }
                    if (c && c->alive()) { setFactionOf(*c, FACTION_DARK_IRON); ekHostileTo(*c, *r); ekHostileTo(*r, *c); aiSay(*c, 5199, kYell, nullptr); }
                    if (ek_.brdJailReginaldPause == 11 && a && a->alive()) aiSay(*a, 5203, kYell, nullptr);
                    if (ek_.brdJailReginaldPause == 20 && a && a->alive()) aiSay(*a, 5258, kYell, nullptr);
                    instData_[inst_.map][door] = 0;
                    ek_.brdJailFightStarted = true;
                }
                if (ek_.brdJailFightStarted && (!a || !a->alive()) && (!c || !c->alive())) resume();
            }
        }
    }
    // Magmus: his fight shuts the Iron Hall
    if (Entity* m = nearestOfEntry(NPC_MAGMUS, player_->x, player_->y, 120.0f)) {
        if (m->alive() && m->victim && instData(BRD_IRON_HALL) != IN_PROGRESS && instData(BRD_IRON_HALL) != DONE) setInstData(BRD_IRON_HALL, IN_PROGRESS, nowMs);
        else if (m->alive() && !m->victim && !brain(*m, nowMs).inCombat && instData(BRD_IRON_HALL) == IN_PROGRESS) setInstData(BRD_IRON_HALL, FAIL, nowMs);
    }
    // Plugger Spazzring (boss_plugger_spazzring): idle lines every 30-35 s, Demon Armor kept
    // up out of combat, a pickpocket noticed 5 s later (yell, Dark Iron faction, no more idle
    // lines), and his fight on the script's timers - the extracted list had Shadow Bolt every
    // 1 s (upstream 3.6-6.3), Banish/Curse repeats from the pull timers, and Demon Armor cast
    // in combat; this port owns all five casts and the list is pruned of them
    if (Entity* pl = ek_.plugger ? entity(ek_.plugger) : nearestOfEntry(NPC_PLUGGER, player_->x, player_->y, 150.0f)) {
        if (ek_.plugger != pl->guid) {
            ek_.plugger = pl->guid;
            ek_.plugSayAt = nowMs + 10000;   // m_uiOocSayTimer
            ek_.plugArmorAt = nowMs + 1000;  // m_uiDemonArmorTimer
            ek_.plugPickAt = 0;
            ek_.plugAggro = ek_.plugPickSeen = false;
        }
        if (pl->alive()) {
            Brain& pb = brain(*pl, nowMs);
            pb.spells.erase(std::remove_if(pb.spells.begin(), pb.spells.end(),
                                           [](const Brain::Spell& sp) {
                                               return sp.e && (sp.e->spell == 8994 || sp.e->spell == 13338 || sp.e->spell == 13787 ||
                                                               sp.e->spell == 12742 || sp.e->spell == 12739);
                                           }),
                            pb.spells.end());
            if (pl->pickpocketed && !ek_.plugPickSeen) {   // SpellHit SPELL_PICKPOCKET
                ek_.plugPickSeen = true;
                ek_.plugPickAt = nowMs + 5000;
            }
            if (pl->victim) {
                if (!ek_.plugAggro) {   // Aggro: the pull timers
                    ek_.plugAggro = true;
                    ek_.plugBanishAt = nowMs + 9000 + rng_.below(6001);
                    ek_.plugImmolateAt = nowMs + 5000 + rng_.below(3001);
                    ek_.plugBoltAt = nowMs + 1000;
                    ek_.plugCurseAt = nowMs + 14000;
                }
                auto randomThreat = [&](bool notVictim, bool manaOnly) -> Entity* {
                    Entity* pick = nullptr;
                    int n = 0;
                    for (int i = 0; i < pl->threatCount; ++i) {
                        Entity* o = entity(pl->threat[i].who);
                        if (!o || !o->alive() || (notVictim && o->guid == pl->victim) || (manaOnly && o->powerType != 0)) continue;
                        if (rng_.below((uint32_t)++n) == 0) pick = o;
                    }
                    return pick;
                };
                if (nowMs >= ek_.plugBanishAt) {   // Banish: a random attacker but his victim
                    if (Entity* t = randomThreat(true, false)) {
                        if (aiTryCast(*pl, t, 8994, 0, 100, nowMs) == 0) ek_.plugBanishAt = nowMs + (26 + rng_.below(3)) * 1000;
                        else ek_.plugBanishAt = nowMs + 1000;
                    } else ek_.plugBanishAt = nowMs + 1000;   // (nobody to banish: the timer stays due)
                }
                if (nowMs >= ek_.plugImmolateAt) {
                    if (Entity* v = entity(pl->victim); v && aiTryCast(*pl, v, 12742, 0, 100, nowMs) == 0)
                        ek_.plugImmolateAt = nowMs + 25000;
                    else ek_.plugImmolateAt = nowMs + 1000;
                }
                if (nowMs >= ek_.plugBoltAt) {
                    if (Entity* v = entity(pl->victim); v && aiTryCast(*pl, v, 12739, 0, 100, nowMs) == 0)
                        ek_.plugBoltAt = nowMs + (36 + rng_.below(28)) * 100;   // urand(36, 63) * 100
                    else ek_.plugBoltAt = nowMs + 1000;
                }
                if (nowMs >= ek_.plugCurseAt) {   // Curse of Tongues: a random mana user
                    if (Entity* t = randomThreat(false, true)) {
                        if (aiTryCast(*pl, t, 13338, 0, 100, nowMs) == 0) ek_.plugCurseAt = nowMs + (19 + rng_.below(13)) * 1000;
                        else ek_.plugCurseAt = nowMs + 1000;
                    } else ek_.plugCurseAt = nowMs + 1000;
                }
            } else {
                ek_.plugAggro = false;
                if (ek_.plugSayAt && ek_.plugSayAt != UINT32_MAX && nowMs >= ek_.plugSayAt) {
                    static const int32_t kOoc[4] = {5310, 5308, 5307, 5309};   // SAY_OOC_1..4
                    aiSay(*pl, kOoc[rng_.below(4)], -1, nullptr);
                    ek_.plugSayAt = nowMs + 30000 + rng_.below(5001);
                }
                if (ek_.plugPickAt && nowMs >= ek_.plugPickAt) {
                    ek_.plugPickAt = 0;
                    aiSay(*pl, 5266, kYell, nullptr);   // YELL_PICKPOCKETED
                    pl->faction = FACTION_DARK_IRON; emit(SimEvent::UnitField, pl->guid, 0, 35, (int32_t)pl->faction, 0, 0);
                    ek_.plugSayAt = UINT32_MAX;   // m_uiOocSayTimer = 0: no more idle lines
                }
                if (nowMs >= ek_.plugArmorAt)   // Demon Armor, kept up out of combat
                    ek_.plugArmorAt = aiTryCast(*pl, pl, 13787, 0, 100, nowMs) == 0 ? nowMs + 300000 : nowMs + 1000;
            }
        }
    }
    // the Tomb of the Seven
    if (instData(BRD_TOMB) == IN_PROGRESS) {
        if (ek_.brdSeven < 7 && nowMs >= ek_.brdSevenAt) {   // CallToFight: the next dwarf
            if (Entity* d = nearestOfEntry(kSeven[ek_.brdSeven], 1275.0f, -280.0f, 120.0f)) if (d->alive()) {
                d->unitFlags &= ~FL_IMMUNE_TO_PLAYER; emit(SimEvent::UnitField, d->guid, 0, 46, (int32_t)d->unitFlags, 0, 0);
                d->faction = 54; emit(SimEvent::UnitField, d->guid, 0, 35, 54, 0, 0);
                d->npcFlags = 0; emit(SimEvent::UnitField, d->guid, 0, 147, 0, 0, 0);
                ekHostileTo(*d, *player_);
            }
            ++ek_.brdSeven;
            ek_.brdSevenAt = nowMs + 30000;
            ek_.brdSevenCheck = nowMs + 25000;
        }
        if (nowMs >= ek_.brdSevenCheck && ek_.brdSeven > 0) {   // the last called still standing with no one to fight: a wipe
            ek_.brdSevenCheck = nowMs + 50000;
            Entity* d = nearestOfEntry(kSeven[ek_.brdSeven - 1], 1275.0f, -280.0f, 120.0f);
            if (d && d->alive() && !d->victim) {
                setInstData(BRD_TOMB, FAIL, nowMs);
                for (uint32_t s : kSeven)
                    if (Entity* x = nearestOfEntry(s, 1275.0f, -280.0f, 120.0f)) if (x->alive()) {
                        x->faction = 35; emit(SimEvent::UnitField, x->guid, 0, 35, 35, 0, 0);
                        x->victim = x->target = 0; x->threatCount = 0;
                        if (s == NPC_DOOMREL) { x->npcFlags = 1; emit(SimEvent::UnitField, x->guid, 0, 147, 1, 0, 0); }
                    }
                ek_.brdSeven = 0;
            }
        }
    }
}

void World::tickBlackrockSpire(uint32_t nowMs) {
    // Pyroguard Emberseer: held in his cage until the incarcerators are dead
    if (Entity* em = nearestOfEntry(NPC_EMBERSEER, 144.4f, -258.0f, 120.0f)) {
        const uint32_t st = instData(BRS_EMBERSEER);
        bool inc = false;
        for (Entity& e : pool_) if (e.used && e.objType == 3 && e.alive() && e.entry == NPC_INCARCERATOR && std::hypot(e.x - 144.4f, e.y + 258.0f) < 50.0f) inc = true;
        if (em->alive() && st != DONE) {
            if (st != IN_PROGRESS || inc) { if (!ekFrozen(*em)) ekFreeze(*em, true, nowMs); }
            else if (ekFrozen(*em)) { ekFreeze(*em, false, nowMs); ekHostileTo(*em, *player_); }   // free: at you
        }
        if (st == IN_PROGRESS && em->alive() && !ekFrozen(*em) && !em->victim && !brain(*em, nowMs).inCombat) setInstData(BRS_EMBERSEER, FAIL, nowMs);
    }
    // the door to Upper Blackrock: the braziers in pairs, then the door
    if (ek_.brsDoorStep && nowMs >= ek_.brsDoorAt) {
        if (ek_.brsDoorStep <= 3) {
            ekObjectState(kBraziers[(ek_.brsDoorStep - 1) * 2], 0); ekObjectState(kBraziers[(ek_.brsDoorStep - 1) * 2 + 1], 0);
            ++ek_.brsDoorStep; ek_.brsDoorAt = nowMs + 3000;
        } else { ekObjectState(GO_DOOR_UBRS, 0); ek_.brsDoorStep = 0; }
    }
    // Father Flame: the rookery's waves, then Solakar
    if (instData(BRS_SOLAKAR) == IN_PROGRESS && ek_.brsFlameAt && nowMs >= ek_.brsFlameAt) {
        auto spawn = [&](uint32_t entry, float x, float y, float z) -> Entity* {
            Entity* m = summonCreature(entry, x, y, z, 5.0f, 3600000, nowMs);
            if (m) ekHostileTo(*m, *player_);
            return m;
        };
        if (ek_.brsFlameWave == 0) {
            if (Entity* h = spawn(NPC_ROOKERY_HATCHER, 55.232342f, -265.751282f, 93.883f)) aiSay(*h, SAY_ROOKERY_EVENT_START, -1, nullptr);
            spawn(NPC_ROOKERY_HATCHER, 60.011333f, -263.914703f, 94.022f);
        } else if (ek_.brsFlameWave < 5) {
            const uint32_t r = rng_.below(3);
            spawn(r == 1 ? NPC_ROOKERY_HATCHER : NPC_ROOKERY_GUARDIAN, 55.232342f, -265.751282f, 93.883f);
            spawn(r == 0 ? NPC_ROOKERY_GUARDIAN : NPC_ROOKERY_HATCHER, 60.011333f, -263.914703f, 94.022f);
        } else {
            spawn(NPC_SOLAKAR, 43.7685f, -259.82f, 91.6483f);
            setInstData(BRS_SOLAKAR, DONE, nowMs);
        }
        ++ek_.brsFlameWave;
        ek_.brsFlameAt = instData(BRS_SOLAKAR) == DONE ? 0 : nowMs + 30000 + rng_.below(10000);
    }
    // the stadium (Rend's arena)
    if (!ek_.brsStage || nowMs < ek_.brsAt) return;
    Entity* nef = nearestOfEntry(NPC_NEFARIUS, 163.2f, -444.2f, 120.0f);
    Entity* rend = ek_.brsRend ? entity(ek_.brsRend) : nearestOfEntry(NPC_REND, 159.3f, -443.6f, 120.0f);
    auto alive = [&]() { int n = 0; for (uint64_t g : ek_.brsMobs) if (Entity* m = entity(g)) n += m->alive() ? 1 : 0; return n; };
    if (ek_.brsStage >= 3 && ek_.brsStage < 20 && !raidVictim()) { setInstData(BRS_STADIUM, FAIL, nowMs); return; }   // (a wipe)
    switch (ek_.brsStage) {
        case 1: if (nef) aiSay(*nef, SAY_NEFARIUS_INTRO_1, kYell, nullptr); ek_.brsStage = 2; ek_.brsAt = nowMs + 7000; break;
        case 2: if (nef) aiSay(*nef, SAY_NEFARIUS_INTRO_2, kYell, nullptr); ek_.brsStage = 3; ek_.brsAt = nowMs + 5000; break;
        case 3: {   // a wave a minute, or the next as soon as one is cleared
            // (OnCreatureDeath: the last of a wave sends the next, and every wave
            // death rolls 5 % for a Nefarius taunt and 5 % for a Rend taunt -
            // remainders 47; only the minute timer ran before, and no taunts)
            const int nowAlive = alive();
            if (ek_.brsPrevAlive >= 0 && nowAlive < ek_.brsPrevAlive) {
                static const int32_t kNefTaunts[8] = {5665, 5671, 5666, 5667, 5668, 5669, 5664, 5719};
                static const int32_t kRendTaunts[4] = {5672, 5678, 5673, 5674};
                for (int d = 0; d < ek_.brsPrevAlive - nowAlive; ++d) {
                    if (nef && rng_.below(101) < 5) aiSay(*nef, kNefTaunts[rng_.below(8)], kYell, nullptr);
                    if (rend && rng_.below(101) < 5) aiSay(*rend, kRendTaunts[rng_.below(4)], kYell, nullptr);
                }
            }
            ek_.brsPrevAlive = nowAlive;
            if (!ek_.brsSpectatorsSpawned) {
                ek_.brsSpectatorsSpawned = true;
                for (const StadiumSpectator& spec : kStadiumSpectators) {
                    if (Entity* s = summonCreature(spec.entry, spec.sx, spec.sy, spec.sz, spec.so, 0, nowMs)) {
                        s->aggroOverride = 1.0f;
                        s->homeX = spec.tx; s->homeY = spec.ty; s->homeZ = spec.tz; s->homeO = spec.to;
                        moveEntity(*s, spec.tx, spec.ty, nowMs);
                        ek_.brsSpectators.push_back(s->guid);
                    }
                }
            }
            if (ek_.brsWave < 7) {
                if (ek_.brsWave == 0 || nowMs >= ek_.brsWaveSent + 60000 || !alive()) {
                    for (uint32_t entry : kStadiumWaves[ek_.brsWave]) {
                        if (!entry) continue;
                        const float a = 1.5708f + (float)rng_.below(314) / 100.0f, r = (float)rng_.below(700) / 100.0f;
                        if (Entity* m = summonCreature(entry, std::min(210.0f, 210.0f + std::cos(a) * r), -420.3f + std::sin(a) * r, 110.94f, 3.14f, 0, nowMs)) {
                            ek_.brsMobs.push_back(m->guid);
                            ekHostileTo(*m, *player_);
                        }
                    }
                    ekObjectState(GO_GYTH_COMBAT_DOOR, 0);
                    ++ek_.brsWave;
                    ek_.brsWaveSent = nowMs;
                }
            } else if (!alive()) ek_.brsStage = 4;
            ek_.brsPrevAlive = alive();
            ek_.brsAt = nowMs + 1000;
            break;
        }
        case 4: if (nef) aiSay(*nef, SAY_NEFARIUS_LOSE1, kYell, nullptr); ek_.brsStage = 5; ek_.brsAt = nowMs + 3000; break;
        case 5: if (rend) aiSay(*rend, SAY_REND_ATTACK, kYell, nullptr); ek_.brsStage = 6; ek_.brsAt = nowMs + 2000; break;
        case 6:
            if (nef) aiSay(*nef, SAY_NEFARIUS_WARCHIEF, kYell, nullptr);
            if (rend && !rend->summoned) { rend->hidden = true; emit(SimEvent::Vanish, rend->guid, 0, 0, 0); }   // (to his mount)
            ek_.brsStage = 7; ek_.brsAt = nowMs + 3000;
            break;
        case 7: if (nef) aiSay(*nef, SAY_NEFARIUS_PACING, kYell, nullptr); ek_.brsStage = 8; ek_.brsAt = nowMs + 27000; break;
        case 8:   // Gyth
            if (Entity* g = summonCreature(NPC_GYTH, 211.762f, -397.58f, 111.18f, 4.74f, 0, nowMs)) { ek_.brsGyth = g->guid; ekHostileTo(*g, *player_); }
            ekObjectState(GO_GYTH_COMBAT_DOOR, 0);
            ek_.brsStage = 10; ek_.brsAt = nowMs + 1000;
            break;
        case 10: {   // Gyth: his own script brings Rend down at 20 % (Summon Rend Blackhand); if Gyth falls without him, Rend comes anyway
            Entity* g = entity(ek_.brsGyth);
            if (!ek_.brsRend) {
                for (Entity& e : pool_)
                    if (e.used && e.objType == 3 && e.summoned && e.entry == NPC_REND && e.alive()) { ek_.brsRend = e.guid; if (!e.victim) ekHostileTo(e, *player_); }
                if (!ek_.brsRend && (!g || !g->alive())) {
                    if (!ek_.brsRendWait) ek_.brsRendWait = nowMs + 3000;
                    else if (nowMs >= ek_.brsRendWait) {
                        const float x = g ? g->x : 163.62f, y = g ? g->y : -420.33f, z = g ? g->z : 110.47f;
                        if (Entity* r = summonCreature(NPC_REND, x + 2.0f, y, z, 0, 0, nowMs)) { ek_.brsRend = r->guid; ekHostileTo(*r, *player_); }
                    }
                }
            }
            Entity* r = entity(ek_.brsRend);
            if (ek_.brsRend && (!g || !g->alive()) && (!r || !r->alive())) ek_.brsStage = 20;   // both dead
            ek_.brsAt = nowMs + 1000;
            break;
        }
        case 20:   // both dead: Nefarius's victory line, the way out
            if (nef) aiSay(*nef, SAY_NEFARIUS_VICTORY, kYell, nullptr);
            setInstData(BRS_STADIUM, DONE, nowMs);
            if (nef) { nef->hidden = true; emit(SimEvent::Vanish, nef->guid, 0, 0, 0); }
            break;
        default: break;
    }
}

}  // namespace offline
}  // namespace w3n
