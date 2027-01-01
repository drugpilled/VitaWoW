// offline_scourge.cpp - the Scourge Invasion, stages 1-5 (vMaNGOS HardcodedEvents::ScourgeInvasionEvent +
// scripts/world/scourge_invasion.cpp/.h; docs/PARITY_REMAINING.md section 3 item 10).
//
// What runs here: the six attacked zones (Winterspring, Tanaris, Azshara, the Blasted Lands, the Eastern
// Plaguelands, the Burning Steppes) in rotation, for a level 60 character only (the owner's decision; the six
// low-level "Investigate the Scourge of ..." quests 9260-9265 are cut and never offered - questEventOpen). A zone
// under attack has its Mouth of Kel'Thuzad (zone yells), 2-3 Necropolises overhead, and three Necrotic Shard
// camps under each: the shard spawns minions at its finder points (camp type rolled per camp: ghost/ghoul,
// ghost/skeleton or ghoul/skeleton, a rare 1 in 217), a dead minion zaps its shard for 15 (EventAI's Zap
// Crystal), and only same-faction damage hurts a shard at all (NecroticShard::DamageTaken), so the minions are
// how a camp is worn down. A dead shard leaves a Damaged Necrotic Shard, which keeps spawning minions; its death
// sends the death bolt camp -> relay -> proxy -> Necropolis health, and the third camp's bolt brings the
// Necropolis down (remaining--). The last Necropolis down wins the zone: victories++, the Mouth's parting yell,
// and the zone's next attack is rolled 45-60 minutes out. At most two zones are under attack once a victory is
// on the board (upstream's cap; the first enable attacks all six). State is upstream's saved variables
// (17000+zone attack time, 17000+event remaining, 17000 victories, 17001 last zone), persisted in the save like
// the Dragons of Nightmare's; a camp's stage (shard / damaged / dead, and its camp type) is a WoWVita variable
// (30200+zone*16+camp) because the offline world only materializes a camp near the player.
//
// Stage 2: a Damaged Necrotic Shard gets its four Cultist Engineers (SummonCultists: in the summoning circle,
// a Summoner Shield each, channeling Buttress Channel on the shard a second after they arrive). Every hour the
// damaged shard is refilled to full health, a Shadow of Doom still standing out of combat is dismissed and the
// cultists are summoned afresh (EVENT_SHARD_MINION_SPAWNER_BUTTRESS). A dead cultist hurts its shard (Damage
// Crystal, 100) and ends the channel aura; its shield goes with it. Talking to a cultist with 8 Necrotic Runes
// offers the database gossip option (menu 7166, condition: 8 runes) whose script (gossip script 7166, command
// 85) summons the Shadow of Doom at the cultist: immune to players for 5 s, a random line, Spawn Smoke, the
// runes are taken and the cultist kills itself (Quiet Suicide) - which hurts the shard like any cultist death.
// The Shadow then attacks its summoner, Mind Flays (first at 2 s, then every 6.5-13 s) and Fears (first at 2 s,
// then every 14.5 s); its death zaps the damaged shard for a quarter of its maximum health (Zap Crystal Corpse
// -> NecroticShard::SpellHit). Its loot (30 Necrotic Runes) is the template's, already in the pack, as are the
// cultists' gossip menu/option/script and the runes the minions drop.
//
// Stage 3: the city attacks (HandleActiveCity / StartNewCityAttackIfTime / SummonPallid + PallidHorrorAI +
// ScourgeMinion's Flameshocker). Each city is due on its own saved variable (171497 Undercity, 171519
// Stormwind); a Pallid Horror or Patchwork Terror is summoned at one of the city's two spots and walks its
// special waypoint path (149701/149702, 151901/151902 - already in the pack), wearing Aura of Fear, yelling
// every 65-300 s, striking its victim with Damage vs Guards, and ringed by 5-9 Flameshockers in formation.
// Every 2 s, while fewer than 30 stand, another Flameshocker appears beside a random city defender who has
// none near (and that one fades after a minute out of combat); a Flameshocker's touch lands every 30-45 s
// and its death answers with Flameshocker's Revenge. Guards and bosses who see the Pallid or a Flameshocker
// attack it. Its death kills its Flameshockers, leaves a Cracked (Stormwind) or Faint (Undercity) Necrotic
// Crystal, Bolvar or Sylvanas yells the all-clear if near, and the next attack is rolled 45-60 minutes out.
//
// Stage 4: the Argent Dawn. The emissaries (Argent Emissary 16285 in the Alliance capitals and at Light's
// Hope, Argent Messenger 16359 in the Horde capitals - event 17's spawns) stand while the invasion runs and
// answer npc_argent_emissary's gossip tree (offline_server.cpp): what's happening, what to do, which zones
// are under attack and how many necropolises remain there, and how many battles have been won. Those counts
// are upstream's world states (2219 battles won, 2279-2284 remaining per zone - UpdateWorldState, and the
// emissary hello re-sends them); this client has no world-state packet or map-icon layer, so the server
// substitutes the $2219W-style counts into the npc text itself and the map icons stay unmodelled. At 50 /
// 100 / 150 victories HandleDefendedZones swaps the capital champions (events 96 / 97 / 98: Paladin/Initiate,
// then Crusader/Cleric, then Champion/Priest), whose database gossip menu 7230 hands out a Mark of the Dawn
// (the Lesser / plain / Greater spell its condition picks by entry - the database's pairing, kept as-is).
// At 150 the invasions are done (event 99): the zone and city attacks stop, the emissaries leave, and the
// Argent Quartermasters/Outfitters and their banners stand in the capitals (their turn-in quests are the
// later quest stage). Argent spawns materialize near the player like the camps.
//
// In-house, and said so in the PR: camps materialize within ~130 yd of the player and go away beyond ~170
// (upstream's active objects keep them up zone-wide; a shard's health is session state, its stage persists);
// the communique bolts are visuals on the upstream cadences, not the spell chain that drives upstream's state
// machine; a zone victory is processed when the last Necropolis falls rather than on the next 20 s check; no
// storm weather (the engine has no scripted-weather hook) and no world-state map icons yet. The cultists and
// their Shadow materialize and dematerialize with their camp (the hourly refill runs while the camp is up; a
// camp that comes back damaged summons its cultists then, as upstream's damaged shard does on spawn), and a
// cultist's shield is placed directly so it can be removed with him (upstream spell-summons it, 28132). A city
// attack likewise materializes when the player comes within 250 yd of a summoning spot (upstream's Pallid
// walks the city whether anyone watches; here it then stays up until slain, and leaving the map or dropping
// below 60 dismisses it unharmed, the attack still due), and its extra Flameshockers pick from the defenders
// actually materialized near the player.
//
// Stage 5: the instance bosses of game event 81 ("Boss in instance activation", a plain database event
// upstream, not hardcoded): Sever in Shadowfang Keep, Lady Falther'ess in Razorfen Downs, Revanchion in
// Dire Maul, Lord Blackwood in Scholomance and Balzaphon in Stratholme, at their dumped spawns, for a
// level 60 character only like the rest of the event here. Their kit is the database's own - creature_spells
// lists and EventAI (Sever's enrage emote at 30%, Falther'ess's transform yell and aura drop on reaching
// home, Balzaphon's fear at 30%) - carried in the pack's CAI1/CSPL/EVAI/EVSC rows. The event's sixth row
// (guid 2350, Scorn of the Scarlet Monastery) has no creature spawn in the dump, so he does not appear;
// upstream has the same hole. A boss materializes within ~130 yd like a camp and goes away beyond ~170
// out of combat; killed, he stays dead for that instance save (instanceDone_, the scripted-boss lockout),
// so a fresh instance brings him back - upstream's 7-day spawn time inside a saved instance amounts to
// the same for a player. At 150 victories, when stage 4 ends the invasions, a standing boss is dismissed
// and none materializes again. Not in this stage: minion combat abilities beyond EventAI, the event
// quests, the map icons and the storm weather - the item stays Outstanding for those.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <ctime>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
// scourge_invasion.h (the entries this stage names; the exporter keeps their templates by these constants)
constexpr uint32_t NPC_MOUTH_OF_KELTHUZAD = 16995;
constexpr uint32_t NPC_NECROTIC_SHARD = 16136, NPC_DAMAGED_NECROTIC_SHARD = 16172;
constexpr uint32_t NPC_SCOURGE_INVASION_MINION_FINDER = 16356;
constexpr uint32_t NPC_NECROPOLIS = 16401, NPC_NECROPOLIS_HEALTH = 16421;
constexpr uint32_t NPC_NECROPOLIS_PROXY = 16398, NPC_NECROPOLIS_RELAY = 16386;
constexpr uint32_t NPC_SKELETAL_SHOCKTROOPER = 16299, NPC_GHOUL_BERSERKER = 16141, NPC_SPECTRAL_SOLDIER = 16298;
constexpr uint32_t NPC_LUMBERING_HORROR = 14697, NPC_BONE_WITCH = 16380, NPC_SPIRIT_OF_THE_DAMNED = 16379;
constexpr uint32_t NPC_CULTIST_ENGINEER = 16230, NPC_SHADOW_OF_DOOM = 16143;
constexpr uint32_t NPC_PALLID_HORROR = 16394, NPC_PATCHWORK_TERROR = 16382, NPC_FLAMESHOCKER = 16383;
// stage 5: the event 81 instance bosses (their templates / spell lists / EventAI ride by these constants)
constexpr uint32_t NPC_SEVER = 14682, NPC_LADY_FALTHERESS = 14686, NPC_REVANCHION = 14690,
                   NPC_LORD_BLACKWOOD = 14695, NPC_BALZAPHON = 14684;
constexpr uint32_t NPC_CRACKED_NECROTIC_CRYSTAL = 16431, NPC_FAINT_NECROTIC_CRYSTAL = 16531;
constexpr uint32_t NPC_HIGHLORD_BOLVAR_FORDRAGON = 1748, NPC_LADY_SYLVANAS_WINDRUNNER = 10181;
// stage 4 (scourge_invasion.h + the database events): the emissaries and the victory-tier Argent Dawn
constexpr uint32_t NPC_ARGENT_EMISSARY = 16285, NPC_ARGENT_MESSENGER = 16359;
constexpr uint32_t NPC_ARGENT_DAWN_INITIATE = 16384, NPC_ARGENT_DAWN_PALADIN = 16395;    // event 96 (50 victories)
constexpr uint32_t NPC_ARGENT_DAWN_CLERIC = 16435, NPC_ARGENT_DAWN_CRUSADER = 16433;     // event 97 (100)
constexpr uint32_t NPC_ARGENT_DAWN_PRIEST = 16436, NPC_ARGENT_DAWN_CHAMPION = 16434;     // event 98 (150)
constexpr uint32_t NPC_ARGENT_QUARTERMASTER = 16786, NPC_ARGENT_OUTFITTER = 16787;       // event 99 (done)
constexpr uint32_t ITEM_NECROTIC_RUNE = 22484;
constexpr uint32_t GO_NECROPOLIS_TINY = 181154, GO_NECROPOLIS_SMALL = 181373, GO_NECROPOLIS_MEDIUM = 181374,
                   GO_NECROPOLIS_BIG = 181215, GO_NECROPOLIS_HUGE = 181223, GO_SUMMON_CIRCLE = 181136,
                   GO_SUMMONER_SHIELD = 181142;
// spells (scourge_invasion.h)
constexpr uint32_t SPELL_ZAP_NECROPOLIS = 28386, SPELL_COMMUNIQUE_NECROPOLIS_TO_PROXIES = 28373,
                   SPELL_COMMUNIQUE_PROXY_TO_NECROPOLIS = 28367, SPELL_COMMUNIQUE_PROXY_TO_RELAY = 28366,
                   SPELL_COMMUNIQUE_RELAY_TO_PROXY = 28365, SPELL_COMMUNIQUE_RELAY_TO_CAMP = 28326,
                   SPELL_CAMP_RECEIVES_COMMUNIQUE = 28449, SPELL_SOUL_REVIVAL = 28681,
                   SPELL_CAMP_TYPE_GHOST_SKELETON = 28197, SPELL_CAMP_TYPE_GHOST_GHOUL = 28198,
                   SPELL_CAMP_TYPE_GHOUL_SKELETON = 28199, SPELL_COMMUNIQUE_CAMP_TO_RELAY = 28281,
                   SPELL_COMMUNIQUE_CAMP_TO_RELAY_DEATH = 28351, SPELL_MINION_SPAWN_IN = 28234;
// stage 2 spells (scourge_invasion.h): the cultists' channel and shield, the ritual and the Shadow's kit
constexpr uint32_t SPELL_BUTTRESS_CHANNEL = 28078, SPELL_CREATE_SUMMONER_SHIELD = 28132,
                   SPELL_DAMAGE_CRYSTAL = 28041, SPELL_QUIET_SUICIDE = 3617, SPELL_SPAWN_SMOKE = 10389,
                   SPELL_ZAP_CRYSTAL_CORPSE = 28056, SPELL_MINDFLAY = 16568, SPELL_FEAR = 12542;
constexpr int32_t kShadowTexts[4] = {12420, 12421, 12422, 12243};   // BCT_SHADOW_OF_DOOM_TEXT_0..3
// stage 3 spells (scourge_invasion.h): the Pallid's fear aura and guard strike, its crystal, the Flameshocker's kit
constexpr uint32_t SPELL_AURA_OF_FEAR = 28313, SPELL_DAMAGE_VS_GUARDS = 28364,
                   SPELL_SUMMON_CRACKED_NECROTIC_CRYSTAL = 28424, SPELL_SUMMON_FAINT_NECROTIC_CRYSTAL = 28699,
                   SPELL_FLAMESHOCKERS_TOUCH = 28314, SPELL_FLAMESHOCKERS_TOUCH2 = 28329,
                   SPELL_FLAMESHOCKERS_REVENGE = 28323, SPELL_DESPAWNER_SELF = 28091;
constexpr int32_t kPallidYells[8] = {12329, 12327, 12326, 12342, 12343, 12330, 12328, 12325};  // BCT_PALLID_HORROR_YELL1..8
constexpr int32_t kBolvarAllClear = 12318, kSylvanasAllClear = 12331;   // BCT_STORMWIND_BOLVAR_2 / BCT_UNDERCITY_SYLVANAS_1
// IsGuardOrBoss (scourge_invasion.cpp): who turns on the Pallid / a Flameshocker on sight
constexpr uint32_t kGuardOrBoss[] = {13839, 1756, 16432, 5624, 7980, 68, 1748, 10181, 2425};
// broadcast texts: the Mouth's zone yells (MouthAI)
constexpr int32_t kMouthStart[2] = {13121, 13125};
constexpr int32_t kMouthEnd[3] = {13165, 13164, 13163};
constexpr int32_t kMouthRandom[4] = {13126, 13124, 13122, 13123};

struct ZoneDef {
    uint32_t zoneId, eventId;
    uint8_t map, necroAmount;
    float mouthX, mouthY, mouthZ, mouthO;
};
// HardcodedEvents::ScourgeInvasionEvent's invasionPoints, in its order
constexpr ZoneDef kZones[6] = {
    {618, 90, 1, 3, 7736.56f, -4033.75f, 696.327f, 5.51524f},      // Winterspring
    {440, 91, 1, 3, -8352.68f, -3972.68f, 10.0753f, 2.14675f},     // Tanaris
    {16, 92, 1, 2, 3273.75f, -4276.98f, 125.509f, 5.44543f},       // Azshara
    {4, 93, 0, 2, -11429.3f, -3327.82f, 7.73628f, 1.0821f},        // Blasted Lands
    {139, 94, 0, 2, 2014.55f, -4934.52f, 73.9846f, 0.0698132f},    // Eastern Plaguelands
    {46, 95, 0, 2, -8229.53f, -1118.11f, 144.012f, 6.17846f},      // Burning Steppes
};
struct CityDef {
    uint32_t zoneId, timeVar;   // VARIABLE_SI_<city>_TIME = 17 * 10000 + zoneId
    float x[2], y[2], z[2], o[2];
    uint32_t path[2];           // creature_movement_special ids (SummonPallid)
};
// HardcodedEvents' attackPoints, in its order: Undercity, then Stormwind
constexpr CityDef kCities[2] = {
    {1497, 171497, {1595.87f, 1659.2f}, {440.539f, 265.988f}, {-46.3349f, -62.1788f},
     {2.28207f, 3.64283f}, {149702, 149701}},   // Royal Quarter, Trade Quarter
    {1519, 171519, {-8578.15f, -8578.15f}, {886.382f, 886.382f}, {87.3148f, 87.3148f},
     {0.586275f, 0.586275f}, {151901, 151902}}, // Stormwind Keep / Trade District (one spot, two paths)
};
constexpr uint32_t kVarVictories = 17000, kVarLastZone = 17001;    // VARIABLE_SI_ATTACK_COUNT / _LAST_ATTACK_ZONE
uint32_t attackVar(int z) { return 17000 + kZones[z].zoneId; }     // VARIABLE_<zone>_ATTACK_TIME
uint32_t remainingVar(int z) { return 17000 + kZones[z].eventId; } // VARIABLE_SI_<zone>_REMAINING
uint32_t campVar(int z, int c) { return 30200 + (uint32_t)z * 16 + (uint32_t)c; }   // WoWVita: camp stage | type << 2
constexpr uint32_t kAttackTimerMin = 45 * 60, kAttackTimerMax = 60 * 60;   // ZONE_ATTACK_TIMER_MIN/MAX
constexpr float kCampAppear = 130.0f, kCampVanish = 170.0f, kNecroAppear = 300.0f, kNecroVanish = 380.0f;

bool isNecropolisGo(uint32_t e) {
    return e == GO_NECROPOLIS_TINY || e == GO_NECROPOLIS_SMALL || e == GO_NECROPOLIS_MEDIUM ||
           e == GO_NECROPOLIS_BIG || e == GO_NECROPOLIS_HUGE;
}
float dist2(const WorldData::ScourgeSpawn& a, const WorldData::ScourgeSpawn& b) {
    const float dx = a.x - b.x, dy = a.y - b.y;
    return dx * dx + dy * dy;
}
}  // namespace

uint32_t World::scourgeRemaining(int zone) const {
    if (zone < 0 || zone >= 6) return 0;
    auto it = savedVariables_.find(remainingVar(zone));
    return it == savedVariables_.end() ? 0 : it->second;
}
uint32_t World::scourgeVictories() const {
    auto it = savedVariables_.find(kVarVictories);
    return it == savedVariables_.end() ? 0 : it->second;
}

// HandleDefendedZones: which victory tier stands (0 = none yet; 99 joins 98 at 150, the invasions done)
int World::scourgeArgentTier() const {
    const uint32_t v = scourgeVictories();
    return v >= 150 ? 98 : v >= 100 ? 97 : v >= 50 ? 96 : 0;
}

// UpdateWorldState's counts (WorldStates.h): 2219 battles won, 2279-2284 necropolises remaining by zone
// (Azshara, Blasted Lands, Burning Steppes, Eastern Plaguelands, Tanaris, Winterspring - kZones indices
// 2, 3, 5, 4, 1, 0). The invaded map icons (2259-2264) have no client layer here.
uint32_t World::scourgeWorldState(uint32_t id) const {
    switch (id) {
        case 2219: return scourgeVictories();
        case 2279: return scourgeRemaining(2);
        case 2280: return scourgeRemaining(3);
        case 2281: return scourgeRemaining(5);
        case 2282: return scourgeRemaining(4);
        case 2283: return scourgeRemaining(1);
        case 2284: return scourgeRemaining(0);
        default: return 0;
    }
}

// GossipSelect_npc_argent_emissary's "how many battles" answer: urand(0, 2), 1 / 2 / else
uint32_t World::scourgeBattlesWonText() {
    const uint32_t roll = rng_.below(3);
    return roll == 1 ? 8551 : roll == 2 ? 8554 : 8555;
}

// Stage 4 materialization, like the camps: an Argent spawn stands while its event is the current one
// (17 emissaries until the invasions are done, the tier event, 99 once done), the player is level 60 and
// near; it goes away beyond the vanish radius, on another map, or when its tier is superseded.
void World::scourgeArgentMaterialize(uint32_t nowMs) {
    if (!data_ || !player_) return;
    const auto& sp = data_->scourgeSpawns;
    const int tier = scourgeArgentTier();
    const bool done = scourgeVictories() >= 150;
    auto eventUp = [&](uint16_t ev) {
        if (player_->level < 60) return false;
        if (ev == 17) return !done;
        if (ev == 99) return done;
        return ev == tier;
    };
    for (int i = 0; i < (int)sp.size(); ++i) {
        const auto& s = sp[(size_t)i];
        if (s.event != 17 && (s.event < 96 || s.event > 99)) continue;
        auto it = scourgeArgent_.find(i);
        const float d = std::hypot(player_->x - s.x, player_->y - s.y);
        const bool want = eventUp(s.event) && s.map == currentMap() && d < kCampAppear;
        if (it == scourgeArgent_.end() && want) {
            uint64_t guid = 0;
            if (s.isGo) {
                if (Entity* go = summonObject(s.entry, s.x, s.y, s.z, s.o, 0, nowMs)) {
                    guid = go->guid;
                    go->despawnMs = 0;   // a banner stands while its event does
                }
            } else if (Entity* e = summonCreature(s.entry, s.x, s.y, s.z, s.o, 0, nowMs)) {
                guid = e->guid;
                e->reactState = 0;   // they stand their post and talk; they do not fight
                e->speed = 0.0f;
                e->homeX = s.x; e->homeY = s.y; e->homeZ = s.z; e->homeO = s.o;
            }
            if (guid) scourgeArgent_[i] = guid;
        } else if (it != scourgeArgent_.end() &&
                   (!eventUp(s.event) || s.map != currentMap() || d > kCampVanish)) {
            scourgeDespawn(it->second, nowMs);
            scourgeArgent_.erase(it);
        }
    }
}

// Group the SCIN spawns: a camp is a summoning circle with its nearest relay/proxy, the finders and doodads
// within 60 yd of it (DespawnEventDoodads' radius), under its nearest Necropolis.
void World::scourgeBuild() {
    scourgeBuilt_ = true;
    if (!data_) return;
    const auto& sp = data_->scourgeSpawns;
    int boss = 0;
    for (int i = 0; i < (int)sp.size() && boss < 5; ++i)
        if (sp[i].event == 81 && !sp[i].isGo) scourgeBosses_[boss++].spawn = i;
    for (int z = 0; z < 6; ++z) {
        ScourgeZone& zone = scourgeZones_[z];
        for (int i = 0; i < (int)sp.size(); ++i) {
            if (sp[i].event != kZones[z].eventId) continue;
            if (sp[i].isGo && isNecropolisGo(sp[i].entry)) {
                ScourgeNecro n; n.zone = z; n.go = i;
                zone.necros.push_back(n);
            } else if (sp[i].isGo && sp[i].entry == GO_SUMMON_CIRCLE) {
                ScourgeCamp c; c.zone = z; c.circle = i;
                zone.camps.push_back(std::move(c));
            }
        }
        for (ScourgeNecro& n : zone.necros)
            for (int i = 0; i < (int)sp.size(); ++i) {
                if (sp[i].event != kZones[z].eventId || sp[i].isGo) continue;
                if (sp[i].entry == NPC_NECROPOLIS && dist2(sp[i], sp[n.go]) < 1.0f) n.npc = i;
                if (sp[i].entry == NPC_NECROPOLIS_HEALTH && dist2(sp[i], sp[n.go]) < 1.0f) n.health = i;
            }
        for (ScourgeCamp& c : zone.camps) {
            float bestRelay = 1e18f, bestProxy = 1e18f, bestNecro = 1e18f;
            for (int i = 0; i < (int)sp.size(); ++i) {
                if (sp[i].event != kZones[z].eventId) continue;
                const float d = dist2(sp[i], sp[c.circle]);
                if (!sp[i].isGo && sp[i].entry == NPC_NECROPOLIS_RELAY && d < bestRelay) { bestRelay = d; c.relay = i; }
                if (!sp[i].isGo && sp[i].entry == NPC_NECROPOLIS_PROXY && d < bestProxy) { bestProxy = d; c.proxy = i; }
                if (!sp[i].isGo && sp[i].entry == NPC_SCOURGE_INVASION_MINION_FINDER && d < 60.0f * 60.0f)
                    c.finders.push_back(i);
                if (sp[i].isGo && i != c.circle && !isNecropolisGo(sp[i].entry) && d < 60.0f * 60.0f)
                    c.doodads.push_back(i);
            }
            for (int n = 0; n < (int)zone.necros.size(); ++n) {
                const float d = dist2(sp[zone.necros[n].go], sp[c.circle]);
                if (d < bestNecro) { bestNecro = d; c.necro = n; }
            }
            // a finder nearer another camp of the zone is that camp's (the circles' 60 yd rings overlap)
            std::vector<int> own;
            for (int f : c.finders) {
                bool mine = true;
                for (const ScourgeCamp& o : zone.camps)
                    if (&o != &c && dist2(sp[f], sp[o.circle]) < dist2(sp[f], sp[c.circle])) mine = false;
                if (mine) own.push_back(f);
            }
            c.finders = std::move(own);
            c.finderReadyMs.assign(c.finders.size(), 0);
        }
    }
}

void World::scourgeDespawn(uint64_t guid, uint32_t nowMs) {
    if (Entity* e = entity(guid)) e->despawnMs = nowMs + 1;
}

void World::scourgeDematerializeZone(int zone, uint32_t nowMs) {
    ScourgeZone& z = scourgeZones_[zone];
    if (z.mouthGuid) { scourgeDespawn(z.mouthGuid, nowMs); z.mouthGuid = 0; }
    for (ScourgeNecro& n : z.necros) {
        if (n.goGuid) scourgeDespawn(n.goGuid, nowMs);
        if (n.npcGuid) scourgeDespawn(n.npcGuid, nowMs);
        if (n.healthGuid) scourgeDespawn(n.healthGuid, nowMs);
        n.goGuid = n.npcGuid = n.healthGuid = 0;
        n.materialized = false;
    }
    for (ScourgeCamp& c : z.camps) {
        if (Entity* shard = entity(c.shardGuid); shard && shard->alive()) c.shardHp = shard->hp;
        if (c.shardGuid) scourgeDespawn(c.shardGuid, nowMs);
        if (c.relayGuid) scourgeDespawn(c.relayGuid, nowMs);
        if (c.proxyGuid) scourgeDespawn(c.proxyGuid, nowMs);
        if (c.circleGuid) scourgeDespawn(c.circleGuid, nowMs);
        for (uint64_t g : c.doodadGuids) scourgeDespawn(g, nowMs);
        for (auto& [g, f] : c.minions) scourgeDespawn(g, nowMs);
        scourgeClearCultists(c, nowMs);
        if (c.shadowGuid) scourgeDespawn(c.shadowGuid, nowMs);
        c.shadowGuid = 0;
        c.shardGuid = c.relayGuid = c.proxyGuid = c.circleGuid = 0;
        c.doodadGuids.clear();
        c.minions.clear();
        c.pending.clear();
        c.materialized = false;
    }
}

void World::scourgeStartZone(int zone, uint32_t nowMs, int64_t unixNow, bool resumed) {
    ScourgeZone& z = scourgeZones_[zone];
    z.active = true;
    z.announced = resumed;   // a resumed attack does not yell its start again
    if (!resumed) {
        savedVariables_[remainingVar(zone)] = kZones[zone].necroAmount;
        for (int c = 0; c < (int)z.camps.size(); ++c) savedVariables_[campVar(zone, c)] = 0;
        for (ScourgeCamp& c : z.camps) c.shardHp = -1;
    }
    (void)nowMs; (void)unixNow;
}

// HandleActiveZone's victory branch, run when the last Necropolis falls (see the header note)
void World::scourgeZoneWon(int zone, uint32_t nowMs, int64_t unixNow) {
    ScourgeZone& z = scourgeZones_[zone];
    savedVariables_[attackVar(zone)] = (uint32_t)(unixNow + kAttackTimerMin +
        (kAttackTimerMax > kAttackTimerMin ? rng_.below(kAttackTimerMax - kAttackTimerMin + 1) : 0));
    savedVariables_[kVarVictories] = scourgeVictories() + 1;
    savedVariables_[kVarLastZone] = kZones[zone].zoneId;
    if (Entity* mouth = entity(z.mouthGuid)) aiSay(*mouth, kMouthEnd[rng_.below(3)], -1, nullptr);
    scourgeDematerializeZone(zone, nowMs);
    z.active = false;
    z.announced = false;
}

// A camp's Damaged Necrotic Shard died: the death bolt, and the Necropolis health's third zap
void World::scourgeCampDied(int zone, int camp, uint32_t nowMs, int64_t unixNow) {
    ScourgeZone& z = scourgeZones_[zone];
    ScourgeCamp& c = z.camps[(size_t)camp];
    const uint32_t state = savedVariables_[campVar(zone, camp)];
    savedVariables_[campVar(zone, camp)] = (state & ~3u) | 2u;   // dead
    if (Entity* shard = entity(c.shardGuid)) {
        if (data_ && data_->spellInfo(SPELL_SOUL_REVIVAL))
            castSpell(*shard, SPELL_SOUL_REVIVAL, shard->guid, nullptr, nowMs, true);
        if (Entity* relay = entity(c.relayGuid); relay && data_ && data_->spellInfo(SPELL_COMMUNIQUE_CAMP_TO_RELAY_DEATH))
            castSpell(*shard, SPELL_COMMUNIQUE_CAMP_TO_RELAY_DEATH, relay->guid, nullptr, nowMs, true);
    }
    // how many of this Necropolis's camps are dead now (NecropolisHealthAI::m_zapped)
    int dead = 0, camps = 0;
    for (int i = 0; i < (int)z.camps.size(); ++i)
        if (z.camps[(size_t)i].necro == c.necro) {
            ++camps;
            auto it = savedVariables_.find(campVar(zone, i));
            if (it != savedVariables_.end() && (it->second & 3u) == 2u) ++dead;
        }
    if (dead < camps) return;
    // the Necropolis falls: DespawnNecropolis + remaining--
    if (c.necro >= 0 && c.necro < (int)z.necros.size()) {
        ScourgeNecro& n = z.necros[(size_t)c.necro];
        if (Entity* health = entity(n.healthGuid); health && data_ && data_->spellInfo(SPELL_ZAP_NECROPOLIS))
            castSpell(*health, SPELL_ZAP_NECROPOLIS, health->guid, nullptr, nowMs, true);
        if (n.goGuid) scourgeDespawn(n.goGuid, nowMs);
        if (n.npcGuid) scourgeDespawn(n.npcGuid, nowMs);
        if (n.healthGuid) scourgeDespawn(n.healthGuid, nowMs);
        n.goGuid = n.npcGuid = n.healthGuid = 0;
        n.materialized = false;
    }
    const uint32_t left = scourgeRemaining(zone);
    savedVariables_[remainingVar(zone)] = left ? left - 1 : 0;
    if (left <= 1) scourgeZoneWon(zone, nowMs, unixNow);
}

// HardcodedEvents::Update, the zone part: resume, start what's due, hold the rest back. Level 60 only.
void World::scourgeCheck(uint32_t nowMs, int64_t unixNow) {
    if (!scourgeBuilt_) scourgeBuild();
    if (!player_ || player_->level < 60) {
        for (int z = 0; z < 6; ++z)
            if (scourgeZones_[z].active) { scourgeDematerializeZone(z, nowMs); scourgeZones_[z].active = false; }
        return;
    }
    if (scourgeVictories() >= 150) {
        // HandleDefendedZones at 150: the invasions are done (event 99) - Disable stops the zone attacks
        // and clears what remains; the champions/quartermasters stand instead (scourgeArgentMaterialize)
        for (int z = 0; z < 6; ++z) {
            if (scourgeZones_[z].active) { scourgeDematerializeZone(z, nowMs); scourgeZones_[z].active = false; }
            savedVariables_[remainingVar(z)] = 0;
        }
        return;
    }
    int active = 0;
    for (int z = 0; z < 6; ++z) if (scourgeZones_[z].active) ++active;
    for (int z = 0; z < 6; ++z) {
        ScourgeZone& zone = scourgeZones_[z];
        if (zone.active) continue;
        if (scourgeRemaining(z) > 0) {   // OnEnable: remaining necropolises - resume the attack
            scourgeStartZone(z, nowMs, unixNow, true);
            ++active;
            continue;
        }
        // StartNewInvasionIfTime: due, not the last zone attacked, and the two-zone cap once a victory is in
        auto it = savedVariables_.find(attackVar(z));
        const int64_t due = it == savedVariables_.end() ? 0 : (int64_t)it->second;
        if (unixNow < due) continue;
        if (savedVariables_[kVarLastZone] == kZones[z].zoneId && scourgeVictories() > 0) continue;
        if (active > 1 && scourgeVictories() > 0) {
            // HandleActiveZone: more than one zone already attacked - push this one out by a fresh roll
            if (due < unixNow)
                savedVariables_[attackVar(z)] = (uint32_t)(unixNow + kAttackTimerMin +
                    rng_.below(kAttackTimerMax - kAttackTimerMin + 1));
            continue;
        }
        savedVariables_[attackVar(z)] = (uint32_t)unixNow;   // the attack's start (upstream leaves its due time)
        scourgeStartZone(z, nowMs, unixNow, false);
        ++active;
    }
}

// NecroticShard::DamageTaken: only its own faction's damage counts (the minions' Zap Crystal)
bool World::scourgeDamageGate(const Entity& src, const Entity& dst) const {
    if (dst.entry != NPC_NECROTIC_SHARD && dst.entry != NPC_DAMAGED_NECROTIC_SHARD) return false;
    return src.faction != dst.faction;
}

namespace {
Entity* helper(World& w, uint32_t entry, const WorldData::ScourgeSpawn& sp, uint32_t nowMs) {
    Entity* e = w.summonCreature(entry, sp.x, sp.y, sp.z, sp.o, 0, nowMs);
    if (!e) return nullptr;
    e->hidden = true;          // the invisible machinery (proxy / relay / finder / necropolis helpers)
    e->reactState = 0;
    e->unitFlags |= 0x02000000u;   // UNIT_FLAG_NOT_SELECTABLE
    return e;
}
}  // namespace

void World::scourgeMaterialize(uint32_t nowMs) {
    if (!data_ || !player_) return;
    const auto& sp = data_->scourgeSpawns;
    const uint32_t map = currentMap();
    for (int z = 0; z < 6; ++z) {
        ScourgeZone& zone = scourgeZones_[z];
        if (!zone.active || kZones[z].map != map) {
            bool any = zone.mouthGuid != 0;
            for (const ScourgeCamp& c : zone.camps) any = any || c.materialized;
            for (const ScourgeNecro& n : zone.necros) any = any || n.materialized;
            if (any) scourgeDematerializeZone(z, nowMs);
            continue;
        }
        // the Mouth of Kel'Thuzad, while the player is in earshot of its spot
        const float mouthDist = std::hypot(player_->x - kZones[z].mouthX, player_->y - kZones[z].mouthY);
        if (!zone.mouthGuid && mouthDist < 400.0f) {
            if (Entity* m = summonCreature(NPC_MOUTH_OF_KELTHUZAD, kZones[z].mouthX, kZones[z].mouthY,
                                           kZones[z].mouthZ, kZones[z].mouthO, 0, nowMs)) {
                m->hidden = true;
                m->reactState = 0;
                m->unitFlags |= 0x02000000u;
                zone.mouthGuid = m->guid;
                if (!zone.announced) {   // EVENT_MOUTH_OF_KELTHUZAD_ZONE_START's yell
                    aiSay(*m, kMouthStart[rng_.below(2)], -1, nullptr);
                    zone.announced = true;
                }
                zone.yellAtMs = nowMs + 150000 + rng_.below(3600000 - 150000);
            }
        } else if (zone.mouthGuid && mouthDist > 500.0f) {
            scourgeDespawn(zone.mouthGuid, nowMs);
            zone.mouthGuid = 0;
        }
        for (ScourgeNecro& n : zone.necros) {
            // a Necropolis whose camps are all dead has fallen; it does not come back
            bool fallen = true;
            for (int i = 0; i < (int)zone.camps.size(); ++i)
                if (zone.camps[(size_t)i].necro == (int)(&n - &zone.necros[0])) {
                    auto it = savedVariables_.find(campVar(z, i));
                    if (it == savedVariables_.end() || (it->second & 3u) != 2u) fallen = false;
                }
            const auto& anchor = sp[(size_t)n.go];
            const float d = std::hypot(player_->x - anchor.x, player_->y - anchor.y);
            if (!n.materialized && !fallen && d < kNecroAppear) {
                if (Entity* go = summonObject(anchor.entry, anchor.x, anchor.y, anchor.z, anchor.o, 0, nowMs)) {
                    n.goGuid = go->guid;
                    go->despawnMs = 0;   // summonObject's default life does not apply to a Necropolis
                }
                if (n.npc >= 0) if (Entity* e = helper(*this, NPC_NECROPOLIS, sp[(size_t)n.npc], nowMs)) n.npcGuid = e->guid;
                if (n.health >= 0) if (Entity* e = helper(*this, NPC_NECROPOLIS_HEALTH, sp[(size_t)n.health], nowMs)) n.healthGuid = e->guid;
                n.materialized = n.goGuid != 0;
                n.communiqueMs = nowMs + 15000;
            } else if (n.materialized && (d > kNecroVanish || fallen)) {
                if (n.goGuid) scourgeDespawn(n.goGuid, nowMs);
                if (n.npcGuid) scourgeDespawn(n.npcGuid, nowMs);
                if (n.healthGuid) scourgeDespawn(n.healthGuid, nowMs);
                n.goGuid = n.npcGuid = n.healthGuid = 0;
                n.materialized = false;
            }
        }
        for (int ci = 0; ci < (int)zone.camps.size(); ++ci) {
            ScourgeCamp& c = zone.camps[(size_t)ci];
            const auto& anchor = sp[(size_t)c.circle];
            const float d = std::hypot(player_->x - anchor.x, player_->y - anchor.y);
            const uint32_t saved = savedVariables_[campVar(z, ci)];
            const uint32_t stage = saved & 3u;
            if (!c.materialized && stage != 2 && d < kCampAppear) {
                if (Entity* go = summonObject(GO_SUMMON_CIRCLE, anchor.x, anchor.y, anchor.z, anchor.o, 0, nowMs)) {
                    c.circleGuid = go->guid;
                    go->despawnMs = 0;
                }
                for (int di : c.doodads)
                    if (Entity* go = summonObject(sp[(size_t)di].entry, sp[(size_t)di].x, sp[(size_t)di].y,
                                                  sp[(size_t)di].z, sp[(size_t)di].o, 0, nowMs)) {
                        go->despawnMs = 0;
                        c.doodadGuids.push_back(go->guid);
                    }
                if (c.relay >= 0) if (Entity* e = helper(*this, NPC_NECROPOLIS_RELAY, sp[(size_t)c.relay], nowMs)) c.relayGuid = e->guid;
                if (c.proxy >= 0) if (Entity* e = helper(*this, NPC_NECROPOLIS_PROXY, sp[(size_t)c.proxy], nowMs)) c.proxyGuid = e->guid;
                // the shard itself (GoCircle casts Create Crystal; the camp type is chosen on the first communique)
                const uint32_t entry = stage == 1 ? NPC_DAMAGED_NECROTIC_SHARD : NPC_NECROTIC_SHARD;
                if (Entity* shard = summonCreature(entry, anchor.x, anchor.y, anchor.z, anchor.o, 0, nowMs)) {
                    shard->reactState = 0;   // it does not chase or swing; the minions are the fight
                    shard->noRegen = true;   // NecroticShard::HealedBy: no healing, no regeneration
                    shard->speed = 0.0f;
                    shard->homeX = anchor.x; shard->homeY = anchor.y; shard->homeZ = anchor.z;
                    if (c.shardHp > 0) shard->hp = std::min<int32_t>(c.shardHp, (int32_t)shard->maxHp);
                    c.shardGuid = shard->guid;
                    uint32_t type = (saved >> 2) & 3u;
                    if (!type) {   // SPELL_CHOOSE_CAMP_TYPE, once per camp
                        type = 1 + rng_.below(3);
                        savedVariables_[campVar(z, ci)] = stage | (type << 2);
                    }
                    const uint32_t aura = type == 1 ? SPELL_CAMP_TYPE_GHOST_GHOUL
                                        : type == 2 ? SPELL_CAMP_TYPE_GHOST_SKELETON : SPELL_CAMP_TYPE_GHOUL_SKELETON;
                    if (data_->spellInfo(aura)) castSpell(*shard, aura, shard->guid, nullptr, nowMs, true);
                }
                c.materialized = c.shardGuid != 0;
                c.nextSpawnMs = nowMs;
                c.communiqueMs = nowMs + 35000;
            } else if (c.materialized && d > kCampVanish) {
                ScourgeZone& zz = zone;
                if (Entity* shard = entity(c.shardGuid); shard && shard->alive()) c.shardHp = shard->hp;
                if (c.shardGuid) scourgeDespawn(c.shardGuid, nowMs);
                if (c.relayGuid) scourgeDespawn(c.relayGuid, nowMs);
                if (c.proxyGuid) scourgeDespawn(c.proxyGuid, nowMs);
                if (c.circleGuid) scourgeDespawn(c.circleGuid, nowMs);
                for (uint64_t g : c.doodadGuids) scourgeDespawn(g, nowMs);
                for (auto& [g, f] : c.minions) scourgeDespawn(g, nowMs);
                scourgeClearCultists(c, nowMs);
                if (c.shadowGuid) scourgeDespawn(c.shadowGuid, nowMs);
                c.shadowGuid = 0;
                (void)zz;
                c.shardGuid = c.relayGuid = c.proxyGuid = c.circleGuid = 0;
                c.doodadGuids.clear();
                c.minions.clear();
                c.pending.clear();
                c.materialized = false;
            }
        }
    }
}

// SummonCultists: four Cultist Engineers in the summoning circle, facing the shard, for an hour; each with
// his Summoner Shield (placed directly - upstream casts Create Summoner Shield 28132 - so it goes with him)
// and the minion spawn-in visual. The channel starts a second later (EVENT_CULTIST_CHANNELING).
void World::scourgeSummonCultists(int zone, int camp, uint32_t nowMs) {
    ScourgeCamp& c = scourgeZones_[zone].camps[(size_t)camp];
    const auto& anchor = data_->scourgeSpawns[(size_t)c.circle];
    scourgeClearCultists(c, nowMs);   // upstream's old cultists have just timed out; ours go with the shields
    for (int i = 0; i < 4; ++i) {
        const float angle = (float)i * 1.5707963f + anchor.o;   // i * (M_PI / 2) + the circle's orientation
        const float x = anchor.x + 6.95f * std::cos(angle);
        const float y = anchor.y + 6.75f * std::sin(angle);
        Entity* cultist = summonCreature(NPC_CULTIST_ENGINEER, x, y, anchor.z, angle - 3.14159265f,
                                         3600000, nowMs);
        if (!cultist) continue;
        cultist->reactState = 0;   // he channels; he does not fight (npc_cultist_engineer has no combat)
        cultist->speed = 0.0f;
        cultist->homeX = x; cultist->homeY = y; cultist->homeZ = anchor.z; cultist->homeO = cultist->o;
        c.cultistGuids.push_back(cultist->guid);
        uint64_t shield = 0;
        if (Entity* go = summonObject(GO_SUMMONER_SHIELD, x, y, anchor.z, cultist->o, 3600000, nowMs))
            shield = go->guid;
        c.shieldGuids.push_back(shield);
        if (data_->spellInfo(SPELL_MINION_SPAWN_IN))
            castSpell(*cultist, SPELL_MINION_SPAWN_IN, cultist->guid, nullptr, nowMs, true);
    }
    c.cultistsUp = true;
    c.channelMs = nowMs + 1000;
    c.buttressMs = nowMs + 3600000;
}

void World::scourgeClearCultists(ScourgeCamp& c, uint32_t nowMs) {
    for (uint64_t g : c.cultistGuids) scourgeDespawn(g, nowMs);
    for (uint64_t g : c.shieldGuids) if (g) scourgeDespawn(g, nowMs);
    c.cultistGuids.clear();
    c.shieldGuids.clear();
    c.cultistsUp = false;
    c.channelMs = 0;
}

// npc_cultist_engineer's gossip script (7166, command 85): the Shadow of Doom at the cultist, immune to
// players for 5 s, its line and smoke; 8 Necrotic Runes taken; the cultist kills himself. Upstream sends
// Summon Boss (31315) as a visual only (SendSpellGo) - the summon and the reagents are the script's, as here.
void World::scourgeRitual(Entity& cultist, Entity* player, uint32_t nowMs) {
    if (!player || cultist.entry != NPC_CULTIST_ENGINEER || !cultist.alive()) return;
    ScourgeCamp* camp = nullptr;
    for (int z = 0; z < 6 && !camp; ++z)
        for (ScourgeCamp& c : scourgeZones_[z].camps)
            for (uint64_t g : c.cultistGuids) if (g == cultist.guid) camp = &c;
    if (Entity* shadow = summonCreature(NPC_SHADOW_OF_DOOM, cultist.x, cultist.y, cultist.z, cultist.o,
                                        3600000, nowMs)) {
        shadow->unitFlags |= 0x100u;   // UNIT_FLAG_IMMUNE_TO_PLAYER, for 5 s (EVENT_DOOM_START_ATTACK)
        shadow->reactState = 0;
        shadow->o = std::atan2(player->y - shadow->y, player->x - shadow->x);   // SetFacingToObject
        shadow->homeX = shadow->x; shadow->homeY = shadow->y; shadow->homeZ = shadow->z;
        aiSay(*shadow, kShadowTexts[rng_.below(4)], -1, player);
        if (data_ && data_->spellInfo(SPELL_SPAWN_SMOKE))
            castSpell(*shadow, SPELL_SPAWN_SMOKE, shadow->guid, nullptr, nowMs, true);
        removeItemsEverywhere(ITEM_NECROTIC_RUNE, 8);   // DestroyItemCount
        if (camp) {
            camp->shadowGuid = shadow->guid;
            camp->shadowAttackMs = nowMs + 5000;
            camp->shadowMindflayMs = nowMs + 2000;      // ScourgeMinion::Reset
            camp->shadowFearMs = nowMs + 2000;
        }
    }
    if (data_ && data_->spellInfo(SPELL_QUIET_SUICIDE))
        castSpell(cultist, SPELL_QUIET_SUICIDE, cultist.guid, nullptr, nowMs, true);
    if (cultist.alive()) onDeath(cultist, cultist, nowMs);   // the suicide, if the spell did not land
}

// npc_cultist_engineer::JustDied / ScourgeMinion::JustDied (the Shadow) / PallidHorrorAI::JustDied /
// ScourgeMinion::JustDied (the Flameshocker)
void World::scourgeDied(Entity& e, uint32_t nowMs) {
    for (ScourgeBoss& b : scourgeBosses_) {   // stage 5: dead for this instance save (see the header)
        if (!b.guid || b.guid != e.guid || b.spawn < 0 || !data_) continue;
        auto& done = instanceDone_[data_->scourgeSpawns[(size_t)b.spawn].map];
        if (std::find(done.begin(), done.end(), e.entry) == done.end()) done.push_back(e.entry);
        b.guid = 0;
        return;
    }
    if (e.entry == NPC_FLAMESHOCKER) {
        for (ScourgeCity& city : scourgeCities_) {
            auto it = std::find(city.flameshockers.begin(), city.flameshockers.end(), e.guid);
            if (it == city.flameshockers.end()) continue;
            if (data_ && data_->spellInfo(SPELL_FLAMESHOCKERS_REVENGE))
                castSpell(e, SPELL_FLAMESHOCKERS_REVENGE, e.guid, nullptr, nowMs, true);
            city.flameshockers.erase(it);
            city.flameTouchMs.erase(e.guid);
            city.flameDespawnMs.erase(e.guid);
            return;
        }
        return;
    }
    if (e.entry == NPC_PALLID_HORROR || e.entry == NPC_PATCHWORK_TERROR) {
        for (int ci = 0; ci < 2; ++ci) {
            ScourgeCity& city = scourgeCities_[ci];
            if (city.pallidGuid != e.guid) continue;
            // Bolvar / Sylvanas yell the all-clear, if they stand near (FindNearestCreature, normal visibility)
            const uint32_t boss = ci == 0 ? NPC_LADY_SYLVANAS_WINDRUNNER : NPC_HIGHLORD_BOLVAR_FORDRAGON;
            for (Entity& o : pool_)
                if (o.used && o.objType == 3 && o.entry == boss && o.alive() &&
                    std::hypot(o.x - e.x, o.y - e.y) < 100.0f) {
                    aiSay(o, ci == 0 ? kSylvanasAllClear : kBolvarAllClear, -1, &e);
                    break;
                }
            const std::vector<uint64_t> flames = city.flameshockers;
            for (uint64_t g : flames)
                if (Entity* f = entity(g); f && f->alive()) onDeath(*f, *f, nowMs);   // DoKillUnit (revenge and all)
            city = ScourgeCity{};
            // SPELL_SUMMON_<crystal> (28424 / 28699): placed directly, as a dead caster cannot cast here
            const uint32_t crystal = ci == 0 ? NPC_FAINT_NECROTIC_CRYSTAL : NPC_CRACKED_NECROTIC_CRYSTAL;
            if (Entity* c = summonCreature(crystal, e.x, e.y, e.z, e.o, 3600000, nowMs)) {
                c->reactState = 0;
                c->speed = 0.0f;
                c->homeX = e.x; c->homeY = e.y; c->homeZ = e.z; c->homeO = e.o;
            }
            removeAurasOf(e, SPELL_AURA_OF_FEAR, nowMs);
            e.corpseDoneMs = nowMs + 10000;   // SetCorpseDelay(10)
            savedVariables_[kCities[ci].timeVar] = (uint32_t)(std::time(nullptr) + kAttackTimerMin +
                rng_.below(kAttackTimerMax - kAttackTimerMin + 1));   // CITY_ATTACK_TIMER 45-60 min
            return;
        }
        return;
    }
    for (int z = 0; z < 6; ++z) {
        for (ScourgeCamp& c : scourgeZones_[z].camps) {
            if (e.entry == NPC_CULTIST_ENGINEER) {
                for (size_t i = 0; i < c.cultistGuids.size(); ++i) {
                    if (c.cultistGuids[i] != e.guid) continue;
                    if (Entity* shard = entity(c.shardGuid);
                        shard && shard->alive() && shard->entry == NPC_DAMAGED_NECROTIC_SHARD) {
                        if (data_ && data_->spellInfo(SPELL_DAMAGE_CRYSTAL))
                            castSpell(*shard, SPELL_DAMAGE_CRYSTAL, shard->guid, nullptr, nowMs, true);
                        removeAurasOf(*shard, SPELL_BUTTRESS_CHANNEL, nowMs);
                        if (UnitSpellState* st = spellStateIfMutable(*shard)) st->channelSpell = 0;
                    }
                    if (i < c.shieldGuids.size() && c.shieldGuids[i]) {
                        scourgeDespawn(c.shieldGuids[i], nowMs);
                        c.shieldGuids[i] = 0;
                    }
                    return;
                }
            } else if (e.entry == NPC_SHADOW_OF_DOOM && c.shadowGuid == e.guid) {
                if (data_ && data_->spellInfo(SPELL_ZAP_CRYSTAL_CORPSE))
                    castSpell(e, SPELL_ZAP_CRYSTAL_CORPSE, e.guid, nullptr, nowMs, true);
                if (Entity* shard = entity(c.shardGuid);
                    shard && shard->alive() && shard->entry == NPC_DAMAGED_NECROTIC_SHARD) {
                    // DealDamage(max / 4, DIRECT_DAMAGE): the full quarter, no armour reduction
                    const int32_t zap = (int32_t)(shard->maxHp / 4);
                    shard->hp -= zap;
                    shard->lastDamageMs = nowMs;
                    emit(SimEvent::Damage, shard->guid, shard->guid, SPELL_ZAP_CRYSTAL_CORPSE, zap, 0);
                    if (shard->hp <= 0) { shard->hp = 0; onDeath(*shard, *shard, nowMs); }
                }
                c.shadowGuid = 0;
                return;
            }
        }
    }
}

// HandleActiveCity + PallidHorrorAI + ScourgeMinion's Flameshocker, for both cities. An attack that is due
// materializes when the player nears a summoning spot (see the header note); once up it stays up.
void World::scourgeCityTick(uint32_t nowMs, int64_t unixNow) {
    if (!data_ || !player_) return;
    for (int ci = 0; ci < 2; ++ci) {
        ScourgeCity& city = scourgeCities_[ci];
        const CityDef& def = kCities[ci];
        Entity* pallid = city.pallidGuid ? entity(city.pallidGuid) : nullptr;
        if (city.pallidGuid && (!pallid || !pallid->alive() || currentMap() != 0 || player_->level < 60 ||
                                scourgeVictories() >= 150)) {   // stage 4: done at 150, Disable removes it
            // gone without dying here (a map change, a level drop): the attack stays due, unharmed
            if (pallid && pallid->alive()) scourgeDespawn(pallid->guid, nowMs);
            for (uint64_t g : city.flameshockers) scourgeDespawn(g, nowMs);
            city = ScourgeCity{};
            pallid = nullptr;
        }
        if (!city.pallidGuid) {
            if (currentMap() != 0 || player_->level < 60 || !player_->alive() || scourgeVictories() >= 150) continue;
            auto it = savedVariables_.find(def.timeVar);
            if (it != savedVariables_.end() && (int64_t)it->second > unixNow) continue;   // not yet time
            int loc = -1;
            for (int i = 0; i < 2; ++i)
                if (std::hypot(player_->x - def.x[i], player_->y - def.y[i]) < 250.0f) loc = i;
            if (loc < 0) continue;
            loc = (int)rng_.below(2);   // StartNewCityAttackIfTime rolls the spot
            const uint32_t entry = rng_.below(2) ? NPC_PALLID_HORROR : NPC_PATCHWORK_TERROR;
            pallid = summonCreature(entry, def.x[loc], def.y[loc], def.z[loc], def.o[loc], 0, nowMs);
            if (!pallid) continue;
            pallid->homeX = def.x[loc]; pallid->homeY = def.y[loc]; pallid->homeZ = def.z[loc]; pallid->homeO = def.o[loc];
            pallid->activePinned = true;
            city.pallidGuid = pallid->guid;
            if (const SpellInfo* fear = data_->spellInfo(SPELL_AURA_OF_FEAR))   // PallidHorrorAI::Reset: AddAura
                for (int k = 0; k < 3; ++k)
                    if (fear->effect[k] == 6)
                        addEngineAura(*pallid, *pallid, *fear, k, effectValue(*pallid, *fear, k, 0), nowMs, false, false);
            Brain& b = brain(*pallid, nowMs);
            auto wp = data_->waypointsSpecial.find(def.path[loc]);
            if (wp != data_->waypointsSpecial.end() && !wp->second.empty()) {
                b.path = &wp->second; b.wp = 0; b.pathOnce = true; b.wpWaitUntil = nowMs;
            }
            const uint32_t amount = 5 + rng_.below(5);   // urand(5, 9) Flameshockers in a ring
            for (uint32_t i = 0; i < amount; ++i) {
                Entity* f = summonCreature(NPC_FLAMESHOCKER, pallid->x, pallid->y, pallid->z, 0.0f, 3600000, nowMs);
                if (!f) continue;
                const float angle = (float)i * (3.14159265f / ((float)amount / 2.0f)) + pallid->o;
                joinCreatureGroup(*f, *pallid, 5.0f, angle - 3.14159265f, 0x001u);   // OPTION_FORMATION_MOVE
                if (data_->spellInfo(SPELL_MINION_SPAWN_IN))
                    castSpell(*f, SPELL_MINION_SPAWN_IN, f->guid, nullptr, nowMs, true);
                city.flameshockers.push_back(f->guid);
                city.flameTouchMs[f->guid] = nowMs + 2000;
            }
            city.yellMs = city.guardMs = city.summonMs = nowMs + 5000;
            continue;
        }
        if (!pallid) continue;
        // prune Flameshockers that died or timed out (SummonedCreatureJustDied / Despawn)
        for (auto it = city.flameshockers.begin(); it != city.flameshockers.end();) {
            Entity* f = entity(*it);
            if (f && f->alive()) { ++it; continue; }
            city.flameTouchMs.erase(*it);
            city.flameDespawnMs.erase(*it);
            it = city.flameshockers.erase(it);
        }
        if (nowMs >= city.yellMs) {
            city.yellMs = nowMs + 65000 + rng_.below(235001);   // urand(65, 300) seconds
            aiSay(*pallid, kPallidYells[rng_.below(8)], -1, nullptr);
        }
        if (nowMs >= city.guardMs) {
            city.guardMs = nowMs + 11000 + rng_.below(70001);   // urand(11000, 81000)
            if (Entity* v = pallid->victim ? entity(pallid->victim) : nullptr;
                v && v->alive() && data_->spellInfo(SPELL_DAMAGE_VS_GUARDS))
                castSpell(*pallid, SPELL_DAMAGE_VS_GUARDS, v->guid, nullptr, nowMs, true);
        }
        if (nowMs >= city.summonMs) {
            city.summonMs = nowMs + 2000;
            if (city.flameshockers.size() < 30) {
                // SelectRandomFlameshockerSpawnTarget: a random unfriendly city defender with no
                // Flameshocker near, from those materialized here
                std::vector<Entity*> targets;
                for (Entity& o : pool_) {
                    if (!o.used || o.objType != 3 || !o.alive() || o.summoned || o.hidden) continue;
                    if (std::hypot(o.x - pallid->x, o.y - pallid->y) > 120.0f) continue;
                    if (!canAttack(*pallid, o)) continue;
                    bool near = false;
                    for (uint64_t g : city.flameshockers)
                        if (Entity* f = entity(g); f && std::hypot(f->x - o.x, f->y - o.y) < 10.0f) near = true;
                    if (!near) targets.push_back(&o);
                }
                if (!targets.empty()) {
                    Entity* t = targets[rng_.below((uint32_t)targets.size())];
                    const float x = t->x + 5.0f * std::cos(t->o), y = t->y + 5.0f * std::sin(t->o);
                    if (Entity* f = summonCreature(NPC_FLAMESHOCKER, x, y, t->z, t->o, 3600000, nowMs)) {
                        if (data_->spellInfo(SPELL_MINION_SPAWN_IN))
                            castSpell(*f, SPELL_MINION_SPAWN_IN, f->guid, nullptr, nowMs, true);
                        city.flameshockers.push_back(f->guid);
                        city.flameTouchMs[f->guid] = nowMs + 2000;
                        city.flameDespawnMs[f->guid] = nowMs + 60000;   // OnScriptEventHappened
                    }
                }
            }
        }
        for (uint64_t g : city.flameshockers) {
            Entity* f = entity(g);
            if (!f || !f->alive()) continue;
            if (auto it = city.flameTouchMs.find(g); it != city.flameTouchMs.end() && nowMs >= it->second) {
                it->second = nowMs + 30000 + rng_.below(15001);   // urand(30000, 45000)
                const uint32_t spell = rng_.below(2) ? SPELL_FLAMESHOCKERS_TOUCH : SPELL_FLAMESHOCKERS_TOUCH2;
                if (Entity* v = f->victim ? entity(f->victim) : nullptr;
                    v && v->alive() && data_->spellInfo(spell))
                    castSpell(*f, spell, v->guid, nullptr, nowMs, true);
            }
            if (auto it = city.flameDespawnMs.find(g); it != city.flameDespawnMs.end() && nowMs >= it->second) {
                it->second = nowMs + 60000;
                if (!f->victim && data_->spellInfo(SPELL_DESPAWNER_SELF))
                    castSpell(*f, SPELL_DESPAWNER_SELF, f->guid, nullptr, nowMs, true);
            }
        }
        // MoveInLineOfSight: a guard or boss with no victim who sees the Pallid or a Flameshocker attacks it
        if (nowMs >= city.guardScanMs) {
            city.guardScanMs = nowMs + 500;
            for (Entity& o : pool_) {
                if (!o.used || o.objType != 3 || !o.alive() || o.victim) continue;
                bool guard = false;
                for (uint32_t e : kGuardOrBoss) if (o.entry == e) guard = true;
                if (!guard) continue;
                Entity* prey = nullptr;
                if (std::hypot(o.x - pallid->x, o.y - pallid->y) < 30.0f && canAttack(o, *pallid)) prey = pallid;
                for (uint64_t g : city.flameshockers) {
                    if (prey) break;
                    if (Entity* f = entity(g); f && f->alive() &&
                        std::hypot(o.x - f->x, o.y - f->y) < 30.0f && canAttack(o, *f)) prey = f;
                }
                if (prey) { o.victim = o.target = prey->guid; addThreat(o, prey->guid, 1); }
            }
        }
    }
}

// Stage 5: an event 81 boss stands in its instance for a level 60 character, materialized near the
// player like a camp; leaving the map, dropping below 60 or walking away out of combat dismisses it
// unharmed, and a kill locks it out of the instance save (scourgeDied). At 150 victories stage 4
// ends the invasions, so a standing boss is dismissed and none materializes again.
void World::scourgeBossTick(uint32_t nowMs) {
    if (!data_ || !player_) return;
    if (!scourgeBuilt_) scourgeBuild();
    for (ScourgeBoss& b : scourgeBosses_) {
        if (b.spawn < 0) continue;
        const auto& sp = data_->scourgeSpawns[(size_t)b.spawn];
        Entity* boss = b.guid ? entity(b.guid) : nullptr;
        if (b.guid && !boss) b.guid = 0;   // gone some other way; it may materialize again
        const float d = std::hypot(player_->x - sp.x, player_->y - sp.y);
        const bool here = player_->level >= 60 && currentMap() == sp.map && scourgeVictories() < 150;
        if (boss && boss->alive()) {
            if (!here || (d > kCampVanish && !boss->victim)) {
                scourgeDespawn(boss->guid, nowMs);
                b.guid = 0;
            }
            continue;
        }
        if (boss || !here || d >= kCampAppear) continue;
        const auto done = instanceDone_.find(sp.map);
        if (done != instanceDone_.end() &&
            std::find(done->second.begin(), done->second.end(), sp.entry) != done->second.end())
            continue;   // already beaten in this instance save
        if (Entity* e = summonCreature(sp.entry, sp.x, sp.y, sp.z, sp.o, 0, nowMs)) {
            e->homeX = sp.x; e->homeY = sp.y; e->homeZ = sp.z; e->homeO = sp.o;
            e->activePinned = true;
            b.guid = e->guid;
        }
    }
}

void World::tickScourge(uint32_t nowMs) {
    if (!data_ || data_->scourgeSpawns.empty() || !player_) return;
    if (nowMs >= scourgeNextCheckMs_) {   // HardcodedEvents::GetNextUpdateDelay: 20 s
        scourgeNextCheckMs_ = nowMs + 20000;
        scourgeCheck(nowMs, (int64_t)std::time(nullptr));
    }
    scourgeCityTick(nowMs, (int64_t)std::time(nullptr));   // stage 3 (its own level/map gates)
    scourgeBossTick(nowMs);                                // stage 5 (its own level/map/victory gates)
    if (nowMs >= scourgeNextMatMs_) {
        scourgeNextMatMs_ = nowMs + 1000;
        scourgeArgentMaterialize(nowMs);   // stage 4 (gates itself on level/tier, so a drop dismisses them)
        if (player_->level >= 60) scourgeMaterialize(nowMs);
    }
    if (player_->level < 60) return;
    const auto& sp = data_->scourgeSpawns;
    const int64_t unixNow = (int64_t)std::time(nullptr);
    for (int z = 0; z < 6; ++z) {
        ScourgeZone& zone = scourgeZones_[z];
        if (!zone.active) continue;
        if (Entity* mouth = entity(zone.mouthGuid); mouth && nowMs >= zone.yellAtMs) {
            aiSay(*mouth, kMouthRandom[rng_.below(4)], -1, nullptr);   // MouthAI's random yell, 150 s - 1 h
            zone.yellAtMs = nowMs + 150000 + rng_.below(3600000 - 150000);
        }
        // the Necropolis communique visual, every 15 s (SPELL_COMMUNIQUE_TIMER_NECROPOLIS)
        for (ScourgeNecro& n : zone.necros) {
            if (!n.materialized || nowMs < n.communiqueMs) continue;
            n.communiqueMs = nowMs + 15000;
            Entity* npc = entity(n.npcGuid);
            if (!npc || !data_->spellInfo(SPELL_COMMUNIQUE_NECROPOLIS_TO_PROXIES)) continue;
            for (const ScourgeCamp& c : zone.camps)
                if (c.necro == (int)(&n - &zone.necros[0]))
                    if (Entity* proxy = entity(c.proxyGuid))
                        castSpell(*npc, SPELL_COMMUNIQUE_NECROPOLIS_TO_PROXIES, proxy->guid, nullptr, nowMs, true);
        }
        for (int ci = 0; ci < (int)zone.camps.size(); ++ci) {
            ScourgeCamp& c = zone.camps[(size_t)ci];
            if (!c.materialized) continue;
            Entity* shard = entity(c.shardGuid);
            const uint32_t saved = savedVariables_[campVar(z, ci)];
            const uint32_t stage = saved & 3u;
            if (!shard || !shard->alive()) {
                if (stage == 2) continue;
                if (stage == 0) {
                    // JustDied: the Damaged Necrotic Shard stands in its place, camp type kept
                    savedVariables_[campVar(z, ci)] = (saved & ~3u) | 1u;
                    const auto& anchor = sp[(size_t)c.circle];
                    if (shard) scourgeDespawn(shard->guid, nowMs);
                    c.shardGuid = 0;
                    c.shardHp = -1;
                    if (Entity* d = summonCreature(NPC_DAMAGED_NECROTIC_SHARD, anchor.x, anchor.y, anchor.z,
                                                   anchor.o, 0, nowMs)) {
                        d->reactState = 0;
                        d->speed = 0.0f;
                        d->noRegen = true;
                        d->homeX = anchor.x; d->homeY = anchor.y; d->homeZ = anchor.z;
                        c.shardGuid = d->guid;
                        const uint32_t type = (saved >> 2) & 3u;
                        const uint32_t aura = type == 1 ? SPELL_CAMP_TYPE_GHOST_GHOUL
                                            : type == 2 ? SPELL_CAMP_TYPE_GHOST_SKELETON
                                                        : SPELL_CAMP_TYPE_GHOUL_SKELETON;
                        if (type && data_->spellInfo(aura)) castSpell(*d, aura, d->guid, nullptr, nowMs, true);
                    }
                    c.nextSpawnMs = nowMs;   // the damaged shard spawns minions at once, as upstream
                } else {
                    scourgeCampDied(z, ci, nowMs, unixNow);
                    if (!zone.active) break;   // the zone was won inside
                    // the camp is spent: its doodads and helpers go (DespawnEventDoodads), minions stay to fight;
                    // the cultists go too (JustDied's DespawnCultists - a Shadow still up stays, as upstream)
                    if (c.shardGuid) scourgeDespawn(c.shardGuid, nowMs);
                    if (c.relayGuid) scourgeDespawn(c.relayGuid, nowMs);
                    if (c.proxyGuid) scourgeDespawn(c.proxyGuid, nowMs);
                    if (c.circleGuid) scourgeDespawn(c.circleGuid, nowMs);
                    for (uint64_t g : c.doodadGuids) scourgeDespawn(g, nowMs);
                    scourgeClearCultists(c, nowMs);
                    c.shardGuid = c.relayGuid = c.proxyGuid = c.circleGuid = 0;
                    c.doodadGuids.clear();
                    c.materialized = false;
                }
                continue;
            }
            c.shardHp = shard->hp;
            // stage 2: a damaged shard's cultists, the hourly refill and the Shadow of Doom
            if (stage == 1) {
                if (!c.cultistsUp) {
                    scourgeSummonCultists(z, ci, nowMs);
                } else if (nowMs >= c.buttressMs) {
                    // EVENT_SHARD_MINION_SPAWNER_BUTTRESS: full health, an idle Shadow dismissed, cultists afresh
                    shard->hp = (int32_t)shard->maxHp;
                    c.shardHp = shard->hp;
                    if (Entity* shadow = entity(c.shadowGuid);
                        shadow && shadow->alive() && !shadow->victim) {
                        scourgeDespawn(shadow->guid, nowMs);
                        c.shadowGuid = 0;
                    }
                    scourgeSummonCultists(z, ci, nowMs);
                }
                if (c.channelMs && nowMs >= c.channelMs) {
                    c.channelMs = 0;
                    for (uint64_t g : c.cultistGuids)
                        if (Entity* cultist = entity(g); cultist && cultist->alive() &&
                            data_->spellInfo(SPELL_BUTTRESS_CHANNEL))
                            castSpell(*cultist, SPELL_BUTTRESS_CHANNEL, shard->guid, nullptr, nowMs, false);
                    // the shard wears the channel aura while all four channel (upstream sets it outright)
                    if (data_->spellInfo(SPELL_BUTTRESS_CHANNEL) && !hasAuraFrom(*shard, SPELL_BUTTRESS_CHANNEL))
                        castSpell(*shard, SPELL_BUTTRESS_CHANNEL, shard->guid, nullptr, nowMs, true);
                }
            }
            if (Entity* shadow = entity(c.shadowGuid); shadow && shadow->alive()) {
                if (c.shadowAttackMs && nowMs >= c.shadowAttackMs) {
                    c.shadowAttackMs = 0;
                    shadow->unitFlags &= ~0x100u;
                    shadow->reactState = 2;
                    if (player_ && player_->alive()) {   // it attacks its summoner (SetInCombatWith)
                        addThreat(*shadow, player_->guid, 1);
                        if (!shadow->victim) shadow->victim = shadow->target = player_->guid;
                    }
                }
                Entity* victim = shadow->victim ? entity(shadow->victim) : nullptr;
                if (victim && victim->alive()) {
                    if (nowMs >= c.shadowMindflayMs) {
                        c.shadowMindflayMs = nowMs + 6500 + rng_.below(6501);   // urand(6500, 13000)
                        if (data_->spellInfo(SPELL_MINDFLAY))
                            castSpell(*shadow, SPELL_MINDFLAY, victim->guid, nullptr, nowMs, false);
                    }
                    if (nowMs >= c.shadowFearMs) {
                        c.shadowFearMs = nowMs + 14500;
                        if (data_->spellInfo(SPELL_FEAR))
                            castSpell(*shadow, SPELL_FEAR, victim->guid, nullptr, nowMs, false);
                    }
                }
            }
            // a dead minion zaps the shard itself (its EventAI death event casts Zap Crystal 28032,
            // 15 damage before the shard's armour; NecroticShard::DamageTaken counts that same-faction
            // damage and refuses the player's). Here the dead are only struck off the camp's list.
            for (auto it = c.minions.begin(); it != c.minions.end();) {
                Entity* m = entity(it->first);
                if (m && m->alive()) { ++it; continue; }
                it = c.minions.erase(it);
            }
            if (!shard->alive()) continue;
            // the camp communique visual, every 35 s (SPELL_COMMUNIQUE_TIMER_CAMP -> relay -> proxy -> necropolis)
            if (nowMs >= c.communiqueMs) {
                c.communiqueMs = nowMs + 35000;
                if (Entity* relay = entity(c.relayGuid)) {
                    if (data_->spellInfo(SPELL_COMMUNIQUE_CAMP_TO_RELAY))
                        castSpell(*shard, SPELL_COMMUNIQUE_CAMP_TO_RELAY, relay->guid, nullptr, nowMs, true);
                    if (Entity* proxy = entity(c.proxyGuid); proxy && data_->spellInfo(SPELL_COMMUNIQUE_RELAY_TO_PROXY))
                        castSpell(*relay, SPELL_COMMUNIQUE_RELAY_TO_PROXY, proxy->guid, nullptr, nowMs, true);
                    if (data_->spellInfo(SPELL_COMMUNIQUE_RELAY_TO_CAMP))
                        castSpell(*relay, SPELL_COMMUNIQUE_RELAY_TO_CAMP, shard->guid, nullptr, nowMs, true);
                    if (data_->spellInfo(SPELL_CAMP_RECEIVES_COMMUNIQUE))
                        castSpell(*shard, SPELL_CAMP_RECEIVES_COMMUNIQUE, shard->guid, nullptr, nowMs, true);
                }
                if (Entity* proxy = entity(c.proxyGuid); proxy && data_->spellInfo(SPELL_COMMUNIQUE_PROXY_TO_RELAY))
                    if (Entity* relay = entity(c.relayGuid))
                        castSpell(*proxy, SPELL_COMMUNIQUE_PROXY_TO_RELAY, relay->guid, nullptr, nowMs, true);
                if (Entity* proxy = entity(c.proxyGuid); proxy && data_->spellInfo(SPELL_COMMUNIQUE_PROXY_TO_NECROPOLIS))
                    if (c.necro >= 0 && c.necro < (int)zone.necros.size())
                        if (Entity* npc = entity(zone.necros[(size_t)c.necro].npcGuid))
                            castSpell(*proxy, SPELL_COMMUNIQUE_PROXY_TO_NECROPOLIS, npc->guid, nullptr, nowMs, true);
            }
            // EVENT_SHARD_MINION_SPAWNER_SMALL, every 5 s: up to three finders, nearest first, each without a
            // minion already at it; a used finder is gone 150-200 s and its minion stands there 2 s later
            if (nowMs >= c.nextSpawnMs) {
                c.nextSpawnMs = nowMs + 5000;
                std::vector<int> order(c.finders.size());
                for (int i = 0; i < (int)order.size(); ++i) order[(size_t)i] = i;
                std::sort(order.begin(), order.end(), [&](int a, int b) {
                    return dist2(sp[(size_t)c.finders[(size_t)a]], sp[(size_t)c.circle]) <
                           dist2(sp[(size_t)c.finders[(size_t)b]], sp[(size_t)c.circle]);
                });
                const uint32_t type = (saved >> 2) & 3u;
                int spawned = 0;
                for (int fi : order) {
                    if (spawned >= 3) break;
                    if (nowMs < c.finderReadyMs[(size_t)fi]) continue;
                    const auto& fsp = sp[(size_t)c.finders[(size_t)fi]];
                    bool occupied = false;
                    for (auto& [g, f] : c.minions)
                        if (Entity* m = entity(g); m && m->alive() && std::hypot(m->x - fsp.x, m->y - fsp.y) < 5.0f)
                            occupied = true;
                    for (const auto& p : c.pending) if (p.finder == fi) occupied = true;
                    if (occupied) continue;
                    // MinionspawnerAI: the camp type's pair, a rare instead 1 in 217 (UncommonMinionspawner)
                    const bool rare = rng_.below(217) == 0;
                    uint32_t entry;
                    if (type == 1)       // ghost / ghoul
                        entry = rare ? (rng_.below(2) ? NPC_SPIRIT_OF_THE_DAMNED : NPC_LUMBERING_HORROR)
                                     : (rng_.below(2) ? NPC_SPECTRAL_SOLDIER : NPC_GHOUL_BERSERKER);
                    else if (type == 2)  // ghost / skeleton
                        entry = rare ? (rng_.below(2) ? NPC_SPIRIT_OF_THE_DAMNED : NPC_BONE_WITCH)
                                     : (rng_.below(2) ? NPC_SPECTRAL_SOLDIER : NPC_SKELETAL_SHOCKTROOPER);
                    else                 // ghoul / skeleton
                        entry = rare ? (rng_.below(2) ? NPC_LUMBERING_HORROR : NPC_BONE_WITCH)
                                     : (rng_.below(2) ? NPC_GHOUL_BERSERKER : NPC_SKELETAL_SHOCKTROOPER);
                    c.pending.push_back({nowMs + 2000, fi, entry});
                    c.finderReadyMs[(size_t)fi] = nowMs + (150 + rng_.below(51)) * 1000;
                    ++spawned;
                }
            }
            for (auto it = c.pending.begin(); it != c.pending.end();) {
                if (nowMs < it->atMs) { ++it; continue; }
                const auto& fsp = sp[(size_t)c.finders[(size_t)it->finder]];
                if (Entity* m = summonCreature(it->entry, fsp.x, fsp.y, fsp.z, fsp.o, 3600000, nowMs)) {
                    m->homeX = fsp.x; m->homeY = fsp.y; m->homeZ = fsp.z; m->homeO = fsp.o;
                    c.minions[m->guid] = it->finder;
                    if (data_->spellInfo(SPELL_MINION_SPAWN_IN))
                        castSpell(*m, SPELL_MINION_SPAWN_IN, m->guid, nullptr, nowMs, true);
                }
                it = c.pending.erase(it);
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
