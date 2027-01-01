// offline_instances.cpp — WoWVita batch H: the raid encounters the database cannot run by itself, ported by hand from
// vMaNGOS's ScriptDev (src/scripts): Molten Core's Majordomo Executus and Ragnaros (instance_molten_core,
// boss_majordomo_executus, boss_ragnaros) and Onyxia's three phases (boss_onyxia). The rest of the bosses' timed casts
// and lines come from extract_boss_scripts.py (spell lists / EventAI in the pack); this file is the logic around them:
//   Molten Core: the seven rune bosses dead -> Majordomo and his eight Flamewakers come; Majordomo cannot die - when his
//     adds are dead he yields, the Cache of the Firelord appears, he goes to Ragnaros's lair and, talked to, summons
//     Ragnaros (who kills him). Ragnaros stays in his lava; three minutes into the fight he submerges and eight Sons of
//     Flame come up (90 s, or until they are dead). (Dousing the runes with Aqual Quintessence is not required here:
//     the bosses' deaths are enough.)
//   Onyxia: at 65 % she takes off (fireballs at random targets, Deep Breath, whelps from the two caves), at 40 % she
//     lands and Bellowing Roars (and fights as on the ground before).
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapMC = 409, kMapOnyxia = 249;
constexpr uint32_t NPC_MAJORDOMO = 12018, NPC_RAGNAROS = 11502, NPC_FLAMEWAKER_HEALER = 11663, NPC_FLAMEWAKER_ELITE = 11664,
                   NPC_SON_OF_FLAME = 12143, NPC_ONYXIA = 10184, NPC_ONYXIAN_WHELP = 11262;
constexpr uint32_t GO_FIRELORD_CACHE = 179703;
// the rune bosses: Magmadar, Gehennas, Garr, Shazzrah, Geddon, Sulfuron, Golemagg
constexpr uint32_t kRuneBosses[7] = {11982, 12259, 12057, 12264, 12056, 12098, 11988};
struct Loc { uint32_t entry; float x, y, z, o; };
constexpr Loc kDomoAdds[8] = {
    {NPC_FLAMEWAKER_ELITE, 737.945f, -1156.48f, -118.945f, 4.46804f}, {NPC_FLAMEWAKER_ELITE, 752.520f, -1191.02f, -118.218f, 2.49582f},
    {NPC_FLAMEWAKER_ELITE, 752.953f, -1163.94f, -118.869f, 3.70010f}, {NPC_FLAMEWAKER_ELITE, 738.814f, -1197.40f, -118.018f, 1.83260f},
    {NPC_FLAMEWAKER_HEALER, 746.939f, -1194.87f, -118.016f, 2.21657f}, {NPC_FLAMEWAKER_HEALER, 747.132f, -1158.87f, -118.897f, 4.03171f},
    {NPC_FLAMEWAKER_HEALER, 757.116f, -1170.12f, -118.793f, 3.40339f}, {NPC_FLAMEWAKER_HEALER, 755.910f, -1184.46f, -118.449f, 2.80998f}};
constexpr Loc kDomoSpawn = {NPC_MAJORDOMO, 758.089f, -1176.71f, -118.640f, 3.12414f};
constexpr Loc kDomoLair = {NPC_MAJORDOMO, 847.103f, -816.153f, -229.775f, 4.344f};
constexpr Loc kRagSpawn = {NPC_RAGNAROS, 838.308f, -831.466f, -232.185f, 2.19911f};
constexpr float kWhelpCaves[2][3] = {{-30.127f, -254.463f, -89.440f}, {-30.817f, -177.106f, -89.258f}};
// boss_onyxia aMoveData (remainders 53): her eight air-phase lane points, each
// with the Deep Breath spell she casts flying from it to the opposite point
struct OnyLane { uint32_t spell; float x, y, z; };
constexpr OnyLane kOnyLanes[8] = {
    {18617, 10.2191f, -247.912f, -65.896f},    // north-east, breath SE->NW
    {18576, -31.4963f, -250.123f, -65.1278f},  // east, breath E->W
    {18564, -63.5156f, -240.096f, -65.477f},   // south-east, breath SW->NE
    {18351, -65.8444f, -213.809f, -65.2985f},  // south, breath S->N
    {18596, -58.2509f, -189.020f, -65.790f},   // south-west, breath NW->SE
    {18609, -33.5561f, -182.682f, -65.9457f},  // west, breath W->E
    {18584, 6.8951f, -180.246f, -65.896f},     // north-west, breath NE->SW
    {17086, 22.8763f, -217.152f, -65.0548f}};  // north, breath N->S
// texts (broadcast_text)
constexpr int32_t SAY_RUNES_DESTROYED = 7566, SAY_DOMO_AGGRO = 7612, SAY_DEFEAT1 = 7561, SAY_DEFEAT2 = 7567, SAY_DEFEAT3 = 7568,
                  SAY_SUMMON_MAJ = 7657, SAY_ARRIVAL1_RAG = 7636, SAY_ARRIVAL3_RAG = 7662, SAY_REINFORCEMENTS1 = 8572,
                  SAY_REINFORCEMENTS2 = 8573, SAY_LAST_ADD = 8545, SAY_WRATH = 9427, SAY_HAND = 9426,
                  SAY_ONY_PHASE2 = 8288, SAY_ONY_PHASE3 = 8290;
// spells
constexpr uint32_t SPELL_MAGIC_REFLECTION = 20619, SPELL_DAMAGE_SHIELD = 21075, SPELL_TELEPORT_RANDOM = 20618,
                   SPELL_TELEPORT_TARGET = 20534, SPELL_AEGIS = 20620, SPELL_ENCOURAGEMENT = 21086,
                   SPELL_IMMUNITY = 21087, SPELL_CHAMPION = 21090, SPELL_SEPARATION_ANXIETY = 21094,
                   SPELL_WRATH_RAG = 20566, SPELL_MIGHT_RAG = 21154, SPELL_MAGMA_BLAST = 20565,
                   SPELL_MELT_WEAPON = 21387, SPELL_ELEMENTAL_FIRE_AURA = 20563,
                   SPELL_SUBMERGE_VISUAL = 20567, SPELL_SUBMERGE_EFFECT = 21859, SPELL_EMERGE_VISUAL = 20568,
                   SPELL_ELEMENTAL_FIRE = 19773, SPELL_FLAMEBREATH = 18435, SPELL_CLEAVE = 19983, SPELL_WINGBUFFET = 18500,
                   SPELL_KNOCK_AWAY = 19633, SPELL_TAILSWEEP = 15847, SPELL_FIREBALL = 18392, SPELL_DEEP_BREATH = 18351,
                   SPELL_BELLOWING_ROAR = 18431;
constexpr uint32_t UF_FLAGS = 46, UF_FACTION = 35, UF_NPC_FLAGS = 147;
constexpr uint32_t FLAG_NOT_SELECTABLE = 0x02000000u, FLAG_PASSIVE = 0x2u;
}  // namespace

// T6: InstanceData::IsEncounterInProgress. Only seven raid scripts override it upstream
// (Molten Core, Blackwing Lair, Onyxia's Lair, Zul'Gurub, both Ahn'Qiraj raids, Naxxramas);
// each scans its m_auiEncounter slots for IN_PROGRESS (1), most also for SPECIAL (4) -
// Blackwing Lair scans only slots 0..7 (before TYPE_VAEL_EVENT, so the scepter run in slot 9
// never counts) and Onyxia's Lair and Blackwing Lair do not count SPECIAL. The engine keeps
// those slots in instData_ where its scripts maintain them (Zul'Gurub does; most raids do
// not), so a boss-rank creature of that map in combat with the party counts too.
bool World::encounterInProgress(uint32_t map) const {
    struct Raid { uint32_t map, slots; bool special; };
    static constexpr Raid kRaids[] = {
        {249, 1, false},    // Onyxia's Lair: DATA_ONYXIA_EVENT
        {309, 13, true},    // Zul'Gurub
        {409, 10, true},    // Molten Core
        {469, 8, false},    // Blackwing Lair: slots before TYPE_VAEL_EVENT
        {509, 7, true},     // Ruins of Ahn'Qiraj
        {531, 10, true},    // Temple of Ahn'Qiraj
        {533, 15, true},    // Naxxramas
    };
    const Raid* raid = nullptr;
    for (const Raid& r : kRaids) if (r.map == map) raid = &r;
    if (!raid) return false;
    if (auto it = instData_.find(map); it != instData_.end())
        for (const auto& [type, value] : it->second)
            if (type < raid->slots && (value == 1 || (raid->special && value == 4))) return true;
    if (currentMap() != map || !player_) return false;
    for (const Entity& e : pool_) {
        if (!e.used || !e.alive() || e.objType != 3 || e.self || e.bot || e.playerLike || e.rank != 3) continue;
        if (e.victim == player_->guid || isCompanion(e.victim)) return true;
        for (int i = 0; i < e.threatCount; ++i)
            if (e.threat[i].who == player_->guid || isCompanion(e.threat[i].who)) return true;
    }
    return false;
}

// T6: DungeonMap::CanEnter's encounter block (patch 1.11 anti graveyard-rush): a living
// player may not zone into a raid while an encounter is in progress and a group member is
// in combat inside that instance (Group::InCombatToInstance); the transfer aborts with
// TRANSFER_ABORT_ZONE_IN_COMBAT. Zoning out, combat resurrection, soulstones and
// reincarnate are not gated by it upstream, and neither are they here. Offline the
// companions leave with the player, so nobody is left fighting inside while the player is
// out - the block then simply never fires, exactly as upstream's group check would not.
bool World::encounterBlocksEntry(uint32_t map) const {
    if (!data_) return false;
    const auto mi = data_->mapInfo.find(map);
    if (mi == data_->mapInfo.end() || mi->second.type != 2) return false;   // raids only (IsRaid)
    if (!encounterInProgress(map)) return false;
    if (currentMap() != map || !player_) return false;   // nobody of the group is inside
    if (inCombatWith(*player_)) return true;
    for (int i = 0; i < kMaxGroup; ++i)
        if (const Entity* b = bot(i); b && b->alive() && inCombatWith(*b)) return true;
    return false;
}

bool World::scriptedBossLocked(uint32_t entry) const {
    if (std::find(scriptedDone_.begin(), scriptedDone_.end(), entry) != scriptedDone_.end()) return true;
    auto it = instanceDone_.find(inst_.map);
    return it != instanceDone_.end() && std::find(it->second.begin(), it->second.end(), entry) != it->second.end();
}

// remainders 48 (D1): creature_linking's passive spawn conditions, which the pack carries (CLNK) but
// nothing read - a boss-death patrol stood in the dungeon from the start, and a slave whose master must
// live spawned over his corpse. CreatureLinkingHolder::CanSpawn, map-wide case (the pack's links name
// the master by spawn guid): FLAG_CANT_SPAWN_IF_BOSS_DEAD (0x400) spawns only while the master is
// respawn-ready (alive), FLAG_CANT_SPAWN_IF_BOSS_ALIVE (0x800) only while he is not.
bool World::linkedSpawnAllowed(uint32_t spawnIdx, uint32_t nowMs) const {
    if (!data_ || spawnIdx >= data_->spawnExtra.size()) return true;
    const auto link = data_->links.find(data_->spawnExtra[spawnIdx].guid);
    if (link == data_->links.end() || !(link->second.flag & 0xC00u)) return true;
    const auto master = data_->spawnByGuid.find(link->second.master);
    if (master == data_->spawnByGuid.end() || master->second >= data_->spawns.size()) return true;
    const Spawn& ms = data_->spawns[master->second];
    if ((ms.map == 0xFFFF ? data_->mapId : ms.map) != currentMap()) return true;   // (not this map's master)
    bool masterDead = master->second < spawnRespawnAt_.size() && spawnRespawnAt_[master->second] > nowMs;
    if (!masterDead)
        for (const Entity& e : pool_)
            if (e.used && e.objType == 3 && !e.summoned && (e.guid & 0xFFFFFF) == (uint64_t)master->second + 1)
                masterDead = e.dead;
    // (upstream checks CANT_SPAWN_IF_BOSS_DEAD first: a slave carrying both bits, like Faerlina's
    // worshippers at 0x4c07, spawns while the master lives)
    return (link->second.flag & 0x400u) ? !masterDead : masterDead;
}

// remainders 48 (D1/D2): a killed instance boss stays dead for the life of the instance, also after
// his respawn time (instance_gnomeregan / instance_wailing_caverns OnCreatureRespawn: a boss whose
// encounter type is DONE is removed on respawn). The types are the scripts' own indexes.
bool World::bossLockoutDone(uint32_t entry) const {
    struct BossType { uint32_t map, entry, type; };
    static constexpr BossType kBosses[] = {
        {90, 7800, 1}, {90, 7079, 2}, {90, 6235, 3}, {90, 6229, 4},   // Gnomeregan: Thermaplugg, Viscous Fallout, Electrocutioner 6000, Crowd Pummeler
        {43, 3671, 0}, {43, 3669, 1}, {43, 3670, 2}, {43, 3673, 3},   // Wailing Caverns: Anacondra, Cobrahn, Pythas, Serpentis
        {43, 3653, 6}, {43, 3674, 7}, {43, 5775, 8},                  // Kresh, Skum, Verdan the Everliving
    };
    for (const BossType& b : kBosses)
        if (b.map == currentMap() && b.entry == entry) return instData(b.type) == 3;   // DONE
    return false;
}

// go_rune_MC: a rune, its boss dead, doused with Aqual Quintessence (used up) or Eternal Quintessence; all seven - Majordomo
constexpr uint32_t kRunes[7] = {176956, 176957, 176955, 176953, 176952, 176951, 176954};   // (kRuneBosses' order: Kress .. Theri)
constexpr uint32_t kRuneFlag = 0xF0000100u;
bool World::runesDoused() const {
    if (!g_realm.mcRunes) return true;
    for (int i = 0; i < 7; ++i) if (!scriptedBossLocked(kRuneFlag + (uint32_t)i)) return false;
    return true;
}

void World::mcRuneUsed(Entity& go, uint32_t nowMs) {
    if (!player_) return;
    int i = -1;
    for (int k = 0; k < 7; ++k) if (kRunes[k] == go.entry) i = k;
    if (i < 0 || scriptedBossLocked(kRuneFlag + (uint32_t)i)) return;
    if (!runeBossDead(kRuneBosses[i])) return;   // (its guardian still lives: nothing happens)
    const bool eternal = hasItemInBags(22754);
    if (!eternal && !hasItemInBags(17333)) { emit(SimEvent::Message, player_->guid, 0, 0, 17333, 0, 0xE5); return; }   // (Requires Aqual Quintessence)
    if (!eternal) removePlayerItems(17333, 1);
    instanceDone_[inst_.map].push_back(kRuneFlag + (uint32_t)i);
    setObjectState(go, 0);
    if (inst_.runeBossesDead >= 7 && runesDoused() && !entity(inst_.domo) && !scriptedBossLocked(NPC_RAGNAROS))
        summonMajordomo(scriptedBossLocked(NPC_MAJORDOMO), nowMs);
}

void World::instanceEnter(uint32_t map, uint32_t nowMs) {
    inst_ = InstanceRun();
    inst_.map = map;
    // Ramstein / Ouro / Postmaster flags are set on summon, not death: leaving mid-attempt used to
    // lose the encounter until a full reset. On entry, a flag whose boss is not locked-dead is
    // cleared so it can trigger again (the kill sets it again, and lockouts keep it via scriptedDone_).
    {
        const uint32_t summonFlags[] = {10439, 15517, 0xF0000002u};   // Ramstein, Ouro, Postmaster done
        auto& done = instanceDone_[map];
        for (uint32_t f : summonFlags)
            if (std::find(scriptedDone_.begin(), scriptedDone_.end(), f) == scriptedDone_.end())
                done.erase(std::remove(done.begin(), done.end(), f), done.end());
    }
    if (kdMap(map)) { kdEnter(nowMs); return; }
    if (ekMap(map)) ekEnter(nowMs);   // (Eastern Kingdoms dungeons: BRD and Stratholme keep their own events below too)
    if (map == 469 && scriptedBossLocked(11583)) inst_.nefStage = 3;   // (Nefarian beaten here: no second event)
    if (map == kMapMC && !scriptedBossLocked(NPC_RAGNAROS)) {
        // the rune bosses already dead in this instance (or under a lockout): Majordomo is waiting
        int dead = 0;
        for (uint32_t b : kRuneBosses) dead += runeBossDead(b) ? 1 : 0;
        inst_.runeBossesDead = dead;
        if (dead >= 7 && runesDoused()) summonMajordomo(scriptedBossLocked(NPC_MAJORDOMO), nowMs);
    }
}

bool World::runeBossDead(uint32_t entry) const {
    if (!data_) return false;
    for (const Entity& e : pool_) if (e.used && e.objType == 3 && e.entry == entry && !e.summoned && e.dead) return true;
    for (uint32_t i = 0; i < data_->spawns.size(); ++i) {
        const Spawn& s = data_->spawns[i];
        if (s.entry != entry || s.map != kMapMC) continue;
        if (lockedSpawns.count(i)) return true;
        if (i < spawnRespawnAt_.size() && spawnRespawnAt_[i] && now_ < spawnRespawnAt_[i]) return true;
    }
    return false;
}

void World::summonMajordomo(bool inLair, uint32_t nowMs) {
    const Loc& at = inLair ? kDomoLair : kDomoSpawn;
    Entity* d = summonCreature(NPC_MAJORDOMO, at.x, at.y, at.z, at.o, 0, nowMs);
    if (!d) return;
    inst_.domo = d->guid;
    brain(*d, nowMs).invincibleHp = std::max<uint32_t>(1, d->maxHp / 100);   // (he yields; he never dies)
    if (inLair) { domoYielded(*d, nowMs, true); return; }
    for (const Loc& a : kDomoAdds)
        if (Entity* e = summonCreature(a.entry, a.x, a.y, a.z, a.o, 0, nowMs)) inst_.domoAdds.push_back(e->guid);
    aiSay(*d, SAY_RUNES_DESTROYED, -1, nullptr);
    inst_.stage = 1;
}

// Majordomo gives up: friendly, out of the fight, the cache; later in Ragnaros's lair with his gossip
void World::domoYielded(Entity& d, uint32_t nowMs, bool alreadyInLair) {
    d.faction = 35;
    emit(SimEvent::UnitField, d.guid, 0, UF_FACTION, d.faction, 0, 0);
    d.victim = 0; d.target = 0;
    d.threatCount = 0;
    for (Entity& o : pool_) if (o.used) { if (o.victim == d.guid) o.victim = 0; if (o.target == d.guid) o.target = 0; }
    Brain& b = brain(d, nowMs);
    b.inCombat = false;
    b.castingDelay = 0x7FFFFFFF;
    if (alreadyInLair) {
        d.npcFlags = 1;   // UNIT_NPC_FLAG_GOSSIP: "Summon Ragnaros"
        emit(SimEvent::UnitField, d.guid, 0, UF_NPC_FLAGS, d.npcFlags, 0, 0);
        inst_.stage = 4;
        return;
    }
    aiSay(d, SAY_DEFEAT1, -1, nullptr);
    summonObject(GO_FIRELORD_CACHE, 766.605f, -1175.82f, -119.313f, 3.45152f, 3600000, nowMs);
    instanceDone_[inst_.map].push_back(NPC_MAJORDOMO);
    scriptedBossDied_.push_back(NPC_MAJORDOMO);   // (the session: his lockout)
    inst_.stage = 2;
    inst_.atMs = nowMs + 6000;
}

// The gossip option: Ragnaros comes
bool World::summonRagnaros(uint32_t nowMs) {
    Entity* d = entity(inst_.domo);
    if (!d || inst_.stage != 4 || entity(inst_.rag)) return false;
    d->npcFlags = 0;
    emit(SimEvent::UnitField, d->guid, 0, UF_NPC_FLAGS, 0, 0, 0);
    aiSay(*d, SAY_SUMMON_MAJ, -1, nullptr);
    Entity* r = summonCreature(NPC_RAGNAROS, kRagSpawn.x, kRagSpawn.y, kRagSpawn.z, kRagSpawn.o, 0, nowMs);
    if (!r) return false;
    inst_.rag = r->guid;
    r->unitFlags |= FLAG_NOT_SELECTABLE | FLAG_PASSIVE;   // (rising from the lava)
    emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
    Brain& b = brain(*r, nowMs);
    b.combatMovement = false;   // (he stays in his lava)
    inst_.stage = 5;
    inst_.atMs = nowMs + 8000;
    return true;
}

bool World::majordomoGossip(const Entity& e) const {
    return e.entry == NPC_MAJORDOMO && e.guid == inst_.domo && inst_.stage == 4;
}

// ---------------------------------------------------------------- Blackwing Lair (boss_vaelastrasz, boss_victor_nefarius)
namespace {
constexpr uint32_t kMapBWL = 469;
constexpr uint32_t NPC_VAEL = 13020, NPC_NEFARIUS = 10162, NPC_NEFARIAN = 11583, NPC_CHROMATIC = 14302;
constexpr uint32_t kDrakes[5] = {14263, 14261, 14264, 14262, 14265};   // bronze, blue, red, green, black drakonids
constexpr int32_t SAY_VAEL_1 = 9886, SAY_VAEL_2 = 9887, SAY_VAEL_3 = 9888, SAY_GAMES_1 = 9907, SAY_GAMES_2 = 9845;
constexpr int32_t SAY_NEF_CORRUPT_1 = 9794, SAY_NEF_CORRUPT_2 = 9844;   // remainders 54 (boss_vaelastrasz intro)
constexpr uint32_t SPELL_NEFARIUS_BARRIER = 22663, SPELL_ESSENCE_OF_THE_RED = 23513,
                   SPELL_BURNING_ADRENALINE = 23620, SPELL_BA_EXPLOSION = 23478;
constexpr int32_t SAY_VAEL_HALF = 9965;
// remainders 55 (boss_vaelastrasz QuestAccept / boss_victor_nefarius scepter run):
// quest 8730 Nefarius's Corruption, TYPE_SCEPTER_RUN 9 in instData_[469]
// (0 NOT_STARTED, 1 IN_PROGRESS, 2 FAIL, 3 DONE, 4 SPECIAL), champion in
// instData64_[469][24], deadline [25], next taunt [26] (session clock)
constexpr uint32_t QUEST_NEFARIUS_CORRUPTION = 8730, TYPE_SCEPTER_RUN = 9;
constexpr int32_t SAY_SCEPTER_START = 11267, SAY_SCEPTER_FAIL = 11219, SAY_SCEPTER_LAUGH = 11231;
constexpr int32_t kScepterTaunts[4] = {11214, 11215, 11216, 11217};   // 25/75/125/175 min (+laughter 11230 on the first; 225 min is 11218)
constexpr float kDrakeSpawn[2][3] = {{-7599.32f, -1191.72f, 475.545f}, {-7526.27f, -1135.04f, 473.445f}};
constexpr int32_t SAY_NEF_AGGRO = 9973, SAY_NEF_SHADOWFLAME = 9974, SAY_NEF_RAISE = 9883, SAY_NEF_SLAY = 9972, SAY_NEF_DEATH = 9971;
constexpr uint32_t SPELL_SHADOWFLAME = 22539, SPELL_NEF_ROAR = 22686, SPELL_VEIL_OF_SHADOW = 22687, SPELL_NEF_CLEAVE = 20691,
                   SPELL_TAIL_LASH = 23364, SPELL_SHADOWFLAME_PASSIVE = 22992, SPELL_POLYMORPH_WILD = 23603;
constexpr uint32_t NPC_BONE_CONSTRUCT = 14605, NPC_CORRUPTED_INFERNAL = 14668;
constexpr uint32_t kCorruptedTotems[4] = {14662, 14663, 14664, 14666};   // fire nova, stoneskin, healing stream, windfury
// the class calls: class, yell, spell (boss_nefarian HandleClassCall)
struct ClassCall { uint8_t cls; int32_t yell; uint32_t spell; };
constexpr ClassCall kClassCalls[9] = {{1, 9855, 23397}, {2, 9853, 23418}, {3, 9849, 23436}, {4, 9856, 23414}, {5, 9848, 23401},
                                      {7, 9854, 23425}, {8, 9850, 23410}, {9, 9852, 23427}, {11, 9851, 23398}};
constexpr float kNefarianSpawn[3] = {-7515.644f, -1222.698f, 534.7169f}, kNefarianLand[3] = {-7502.002f, -1256.503f, 486.758f};
}  // namespace

const char* World::instanceGossipText(const Entity& e) const {
    if (!inst_.map) return worldGossipText(e);   // (the open world's C++ gossip: Stave of the Ancients)
    if (kdMap(inst_.map)) return kdGossipText(e);
    if (ekMap(inst_.map)) if (const char* t = ekGossipText(e)) return t;
    if (majordomoGossip(e)) return "Tell me more.";
    if (inst_.map == kMapBWL && e.entry == NPC_VAEL && e.alive() && inst_.vaelStage == 0 && inst_.vaelIntro >= 4) return "Vaelastrasz, no!!!";   // remainders 54: not until Nefarius has corrupted him
    if (inst_.map == kMapBWL && e.entry == NPC_NEFARIUS && e.alive() && inst_.nefStage == 0) return "Let the games begin!";
    return nullptr;
}

const char* World::instanceGossipText2(const Entity& e) const {
    if (inst_.map && kdMap(inst_.map)) return kdGossipText2(e);
    return nullptr;
}

bool World::instanceGossipSelect2(Entity& e, uint32_t nowMs) {
    if (inst_.map && kdMap(inst_.map)) return kdGossipSelect2(e, nowMs);
    return false;
}

bool World::instanceGossipSelect(Entity& e, uint32_t nowMs) {
    if (!inst_.map) return worldGossipSelect(e, nowMs);
    if (kdMap(inst_.map)) return kdGossipSelect(e, nowMs);
    if (ekMap(inst_.map) && ekGossipSelect(e, nowMs)) return true;
    if (majordomoGossip(e)) return summonRagnaros(nowMs);
    if (inst_.map != kMapBWL) return false;
    if (e.entry == NPC_VAEL && inst_.vaelStage == 0 && inst_.vaelIntro >= 4) {   // his speech, then the fight
        // remainders 55 (BeginSpeech): nobody took Nefarius's Corruption in time - the run fails
        if (instData(TYPE_SCEPTER_RUN) == 0) setInstData(TYPE_SCEPTER_RUN, 2, nowMs);
        inst_.vael = e.guid;
        e.npcFlags = 0;
        emit(SimEvent::UnitField, e.guid, 0, 147, 0, 0, 0);
        aiSay(e, SAY_VAEL_1, -1, nullptr);
        inst_.vaelStage = 1;
        inst_.vaelTalker = player_ ? player_->guid : 0;   // (he attacks the one who talked, boss_vaelastrasz)
        inst_.vaelMs = nowMs + 10000;   // line1 ->10 s-> line2 ->16 s-> line3 ->10 s-> attack
        return true;
    }
    if (e.entry == NPC_NEFARIUS && inst_.nefStage == 0) {
        inst_.nefarius = e.guid;
        e.npcFlags = 0;
        emit(SimEvent::UnitField, e.guid, 0, 147, 0, 0, 0);
        aiSay(e, SAY_GAMES_1, -1, nullptr);
        inst_.nefStage = 1;
        inst_.nefMs = nowMs + 5000;
        inst_.drakeA = kDrakes[rng_.below(5)];
        do inst_.drakeB = kDrakes[rng_.below(5)]; while (inst_.drakeB == inst_.drakeA);
        return true;
    }
    return false;
}

Entity* World::raidVictim() {   // a random member of the group that still stands (the player otherwise)
    std::vector<Entity*> v;
    if (player_ && player_->alive()) v.push_back(player_);
    for (Entity* b : bots_) if (b && b->alive()) v.push_back(b);
    return v.empty() ? nullptr : v[rng_.below((uint32_t)v.size())];
}

void World::tickBlackwingLair(uint32_t nowMs) {
    // remainders 55 (boss_victor_nefarius HandleScepterRun): once the quest is taken
    // (SPECIAL) the run starts - 5 h to kill Nefarian, taunts at 25/75/125/175/225
    // min, expiry fails the run (not the quest: it stays incomplete in the log).
    // The yell texts are bundle material (exporter wanted-set); aiSay no-ops until then.
    {
        const uint32_t run = instData(TYPE_SCEPTER_RUN);
        Entity* nef = inst_.nefarius ? entity(inst_.nefarius)
                                     : nearestAlive(NPC_NEFARIUS, player_ ? player_->x : 0, player_ ? player_->y : 0, 2000.0f);
        if (run == 4) {   // SPECIAL -> IN_PROGRESS (StartScepterRun)
            setInstData(TYPE_SCEPTER_RUN, 1, nowMs);
            setInstData64(25, nowMs + 5u * 3600u * 1000u);
            setInstData64(26, nowMs + 25u * 60u * 1000u);
            if (nef) aiSay(*nef, SAY_SCEPTER_START, -1, nullptr);
        } else if (run == 1) {
            const uint64_t deadline = instData64(25), tauntAt = instData64(26);
            if (deadline && nowMs >= deadline) {
                setInstData(TYPE_SCEPTER_RUN, 2, nowMs);   // FailScepterRun
                if (nef) { aiSay(*nef, SAY_SCEPTER_FAIL, -1, nullptr); aiSay(*nef, SAY_SCEPTER_LAUGH, -1, nullptr); }
            } else if (tauntAt && nowMs >= tauntAt) {
                const uint64_t elapsedMin = deadline > nowMs ? (5u * 3600u * 1000u - (deadline - nowMs)) / 60000u : 300;
                const int idx = elapsedMin >= 225 ? 4 : elapsedMin >= 175 ? 3 : elapsedMin >= 125 ? 2 : elapsedMin >= 75 ? 1 : 0;
                if (nef) {
                    aiSay(*nef, idx == 4 ? 11218 : kScepterTaunts[idx], -1, nullptr);
                    if (idx == 0) aiSay(*nef, 11230, -1, nullptr);   // laughter
                }
                setInstData64(26, nowMs + 50u * 60u * 1000u);
            }
        }
    }
    tickRazorgore(nowMs);
    tickBroodlord(nowMs);
    tickBwlDrakes(nowMs);
    // Remainders 54 (boss_vaelastrasz + at_enter_vael_room): entering his room first brings
    // Nefarius to the throne - he channels Banishment of the Scale, lays Nefarius' Corruption
    // (23642) on Vaelastrasz and speaks twice (9794, then 9844 after 15.75 s); only 8.25 s after
    // the second line does Vaelastrasz become talkable. He used to be talkable on sight, with
    // no corruption scene at all. Proximity stands in for the area trigger.
    if (inst_.vaelStage == 0 && inst_.vaelIntro < 4) {
        Entity* v = nearestAlive(NPC_VAEL, player_ ? player_->x : 0, player_ ? player_->y : 0, 400.0f);
        if (v && inst_.vaelIntro == 0 && player_ && std::hypot(player_->x - v->x, player_->y - v->y) < 60.0f) {
            inst_.vael = v->guid;
            setStandState(*v, 7);   // lying where he fell until the corruption takes hold
            if (Entity* nef = summonCreature(NPC_NEFARIUS, -7466.16f, -1040.80f, 412.053f, 2.14675f, 25000, nowMs)) {
                inst_.vaelNef = nef->guid;
                nef->unitFlags |= 0x02000000u;   // NOT_SELECTABLE
                brain(*nef, nowMs).nullAi = true;
                brain(*nef, nowMs).combatMovement = false;
                brain(*nef, nowMs).meleeAttack = false;
            }
            inst_.vaelIntro = 1;
            inst_.vaelIntroMs = nowMs + 1000;
        } else if (inst_.vaelIntro == 1 && nowMs >= inst_.vaelIntroMs) {
            if (Entity* nef = entity(inst_.vaelNef)) {
                aiSay(*nef, SAY_NEF_CORRUPT_1, -1, nullptr);
                if (v && data_ && data_->spellInfo(23642)) aiTryCast(*nef, v, 23642, 0x2u, 100, nowMs);   // Nefarius' Corruption
            }
            inst_.vaelIntro = 2;
            inst_.vaelIntroMs = nowMs + 15750;
        } else if (inst_.vaelIntro == 2 && nowMs >= inst_.vaelIntroMs) {
            if (Entity* nef = entity(inst_.vaelNef)) aiSay(*nef, SAY_NEF_CORRUPT_2, -1, nullptr);
            if (v) setStandState(*v, 0);
            inst_.vaelIntro = 3;
            inst_.vaelIntroMs = nowMs + 8250;
        } else if (inst_.vaelIntro == 3 && nowMs >= inst_.vaelIntroMs) {
            inst_.vaelIntro = 4;   // talkable now (quest giver / gossip flags upstream)
        }
    }
    // Vaelastrasz: friendly and dying (30 %) until spoken to; then his lines, Essence of the Red and the fight
    if (inst_.vaelStage == 0 && !inst_.vaelHurt) {
        if (Entity* v = nearestAlive(NPC_VAEL, player_ ? player_->x : 0, player_ ? player_->y : 0, 400.0f)) {
            v->hp = std::max<int32_t>(1, (int32_t)v->maxHp * 3 / 10);
            inst_.vaelHurt = true;
        }
    }
    if (inst_.vaelStage >= 1 && inst_.vaelStage < 4 && nowMs >= inst_.vaelMs) {
        Entity* v = entity(inst_.vael);
        if (!v || !v->alive()) { inst_.vaelStage = 3; }
        else if (inst_.vaelStage == 1) { aiSay(*v, SAY_VAEL_2, -1, nullptr); inst_.vaelStage = 2; inst_.vaelMs = nowMs + 16000; }
        else if (inst_.vaelStage == 2) { aiSay(*v, SAY_VAEL_3, -1, nullptr); inst_.vaelStage = 3; inst_.vaelMs = nowMs + 10000; }
        else {
            setFactionOf(*v, 14);   // FACTION_MONSTER
            aiTryCast(*v, v, SPELL_ESSENCE_OF_THE_RED, 0x2u, 100, nowMs);
            Entity* t = entity(inst_.vaelTalker);
            if (!t || !t->alive()) t = raidVictim();
            if (t) sendAt(*v, *t);
            inst_.vaelStage = 4;
            inst_.vaelOn = true; inst_.vaelHalf = false;
            inst_.vaelT[0] = nowMs + 15000; inst_.vaelT[1] = nowMs + 45000;   // Burning Adrenaline timers
        }
    }
    // Vaelastrasz in combat (boss_vaelastrasz): Burning Adrenaline - a random mana user every 15 s,
    // the current victim every 45 s (timer held while the victim already burns); half-life yell under 15 %.
    // 23620 is absent from the shipped pack (bundle); the cast is guarded so this is inert until it lands.
    if (inst_.vaelStage == 4) {
        Entity* v = entity(inst_.vael);
        if (v && v->alive() && brain(*v, nowMs).inCombat) {
            if (!inst_.vaelOn) {   // a re-pull after a wipe: Essence and timers again (Aggro)
                inst_.vaelOn = true; inst_.vaelHalf = false;
                aiTryCast(*v, v, SPELL_ESSENCE_OF_THE_RED, 0x2u, 100, nowMs);
                inst_.vaelT[0] = nowMs + 15000; inst_.vaelT[1] = nowMs + 45000;
            }
            kdStripExtracted(*v, SPELL_ESSENCE_OF_THE_RED, nowMs);   // (hand-cast once; the extracted copy re-fired it)
            if (!inst_.vaelHalf && v->maxHp && (int64_t)v->hp * 100 < (int64_t)v->maxHp * 15) {
                inst_.vaelHalf = true; aiSay(*v, SAY_VAEL_HALF, -1, nullptr);
            }
            if (data_ && data_->spellInfo(SPELL_BURNING_ADRENALINE)) {
                if (nowMs >= inst_.vaelT[0]) {
                    std::vector<Entity*> pool;
                    for (int i = 0; i < v->threatCount; ++i) {
                        Entity* t = entity(v->threat[i].who);
                        if (t && t->alive() && t->powerType == 0 && !hasAuraFrom(*t, SPELL_BURNING_ADRENALINE)) pool.push_back(t);
                    }
                    if (!pool.empty()) {
                        Entity* t = pool[rng_.below((uint32_t)pool.size())];
                        castSpell(*t, SPELL_BURNING_ADRENALINE, t->guid, nullptr, nowMs, true, 0);
                    }
                    inst_.vaelT[0] = nowMs + 15000;
                }
                if (nowMs >= inst_.vaelT[1]) {
                    Entity* t = entity(v->victim);
                    if (t && t->alive() && !hasAuraFrom(*t, SPELL_BURNING_ADRENALINE)) {
                        castSpell(*t, SPELL_BURNING_ADRENALINE, t->guid, nullptr, nowMs, true, 0);
                        inst_.vaelT[1] = nowMs + 45000;
                    }
                }
            }
        } else if (v && v->alive() && inst_.vaelOn && !v->victim) {   // a wipe: Reset restores 30 %
            inst_.vaelOn = false;
            v->hp = std::max<int32_t>(1, (int32_t)v->maxHp * 3 / 10);
        }
    }
    // Lord Victor Nefarius: the drakonids from both sides (two kinds, a chromatic now and then); 40 down - Nefarian
    if (inst_.nefStage == 1 && nowMs >= inst_.nefMs) {
        Entity* n = entity(inst_.nefarius);
        if (!n) { inst_.nefStage = 0; return; }
        aiSay(*n, SAY_GAMES_2, -1, nullptr);
        aiTryCast(*n, n, SPELL_NEFARIUS_BARRIER, 0x2u, 100, nowMs);
        setFactionOf(*n, 14);
        brain(*n, nowMs).combatMovement = false;
        if (Entity* t = raidVictim()) sendAt(*n, *t);
        inst_.nefStage = 2;
        inst_.nefMs = nowMs + 2000;
        inst_.chromaMs = nowMs + 7000 + rng_.below(2001);   // first chromatic pair 7-9 s, then 35 s
    }
    if (inst_.nefStage == 2) {
        if (Entity* n = entity(inst_.nefarius)) { kdStripExtracted(*n, 17507, nowMs); kdStripExtracted(*n, SPELL_NEFARIUS_BARRIER, nowMs); }
        if (inst_.drakesKilled >= 40) {   // Nefarian comes down; Nefarius goes
            if (Entity* n = entity(inst_.nefarius)) { n->despawnMs = nowMs + 1; }
            if (Entity* nf = summonCreature(NPC_NEFARIAN, kNefarianSpawn[0], kNefarianSpawn[1], kNefarianSpawn[2], 1.798f, 0, nowMs)) {
                inst_.nefarian = nf->guid;
                setPosition(*nf, kNefarianLand[0], kNefarianLand[1], kNefarianLand[2], 1.798f);
                nf->netMoveState = 1;
                if (Entity* t = raidVictim()) sendAt(*nf, *t);
            }
            inst_.nefStage = 3;
            inst_.nefLand = 1;
            inst_.nefLandMs = nowMs + 100; inst_.nefMs = nowMs + 6000;
            return;
        }
        if (nowMs >= inst_.nefMs) {
            for (int k = 0; k < 2; ++k)
                if (Entity* d = summonCreature(k ? inst_.drakeB : inst_.drakeA, kDrakeSpawn[k][0], kDrakeSpawn[k][1], kDrakeSpawn[k][2], 5.0f, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*d, *t);
            inst_.nefMs = nowMs + 6000 + rng_.below(1000);
        }
        if (nowMs >= inst_.chromaMs) {
            for (int k = 0; k < 2; ++k)
                if (Entity* d = summonCreature(NPC_CHROMATIC, kDrakeSpawn[k][0], kDrakeSpawn[k][1], kDrakeSpawn[k][2], 5.0f, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*d, *t);
            inst_.chromaMs = nowMs + 35000;
        }
        // a wipe: it all resets
        if (!raidVictim()) { inst_.nefStage = 0; if (Entity* n = entity(inst_.nefarius)) { setFactionOf(*n, 35); n->npcFlags = 1; emit(SimEvent::UnitField, n->guid, 0, 147, 1, 0, 0); } inst_.drakesKilled = 0; }
    }
    if (inst_.nefStage == 3 && inst_.drakesKilled < 42 && raidVictim()) {   // adds keep coming until 42 down
        if (nowMs >= inst_.nefMs) {
            for (int k = 0; k < 2; ++k)
                if (Entity* d = summonCreature(k ? inst_.drakeB : inst_.drakeA, kDrakeSpawn[k][0], kDrakeSpawn[k][1], kDrakeSpawn[k][2], 5.0f, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*d, *t);
            inst_.nefMs = nowMs + 6000 + rng_.below(1000);
        }
        if (nowMs >= inst_.chromaMs) {
            for (int k = 0; k < 2; ++k)
                if (Entity* d = summonCreature(NPC_CHROMATIC, kDrakeSpawn[k][0], kDrakeSpawn[k][1], kDrakeSpawn[k][2], 5.0f, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*d, *t);
            inst_.chromaMs = nowMs + 35000;
        }
    }
    if (inst_.nefStage == 3 && inst_.nefarian) {
        Entity* nf = entity(inst_.nefarian);
        if (nf && nf->alive()) {
            if (!raidVictim()) {   // a wipe: he goes (EnterEvadeMode: DeleteLater), Nefarius on his throne again
                nf->despawnMs = nowMs + 1;
                inst_.nefarian = 0; inst_.nefStage = 0; inst_.drakesKilled = 0; inst_.drakeBones.clear(); inst_.nefPhase3 = false;
                if (!entity(inst_.nefarius) || !entity(inst_.nefarius)->alive()) {
                    for (uint32_t i = 0; data_ && i < data_->spawns.size(); ++i)
                        if (data_->spawns[i].entry == NPC_NEFARIUS && data_->spawns[i].map == kMapBWL) {
                            const Spawn& sp = data_->spawns[i];
                            if (Entity* n = summonCreature(NPC_NEFARIUS, sp.x, sp.y, sp.z, sp.o, 0, nowMs)) inst_.nefarius = n->guid;
                        }
                }
            } else tickNefarian(*nf, nowMs);
        }
    }
}

// ---- Razorgore the Untamed: the Orb of Domination puts him in your hands (possess: his bar, Destroy Egg); 30 eggs
//   broken while Blackwing troops come every 15 s from four sides (the first after 45 s); then he is free, the troops
//   flee and he fights; dead before the eggs are all broken - everyone dies (Explosion) and it all resets
namespace {
constexpr uint32_t NPC_RAZORGORE = 12435, NPC_GRETHOK = 12557, NPC_BW_GUARDSMAN = 14456, NPC_BW_LEGIONNAIRE = 12416,
                   NPC_BW_MAGE = 12420, NPC_DT_DRAGONSPAWN = 12422, GO_EGG = 177807, GO_ORB = 177808;
constexpr uint32_t SPELL_POSSESS = 19832, SPELL_MIND_EXHAUSTION = 23958, SPELL_DESTROY_EGG = 19873, SPELL_WARMING_FLAMES = 23040,
                   SPELL_EXPLOSION = 20038, SPELL_RAZ_CLEAVE = 19632, SPELL_WARSTOMP = 24375, SPELL_FIREBALL_VOLLEY = 22425,
                   SPELL_CONFLAGRATION = 23023;
constexpr int32_t SAY_EGGS_BROKEN[3] = {9961, 9962, 9963}, SAY_RAZ_FREE = 7980, EMOTE_TROOPS_FLEE = 9592, SAY_RAZ_DEATH = 9591;
constexpr int kEggsCount = 30;
constexpr float kAddSpawn[4][2][3] = {
    {{-7530.4072f, -1062.4177f, 407.2f}, {-7547.8886f, -1041.3544f, 407.206f}},
    {{-7659.7128f, -1043.3569f, 407.2f}, {-7643.7973f, -1065.2515f, 407.207f}},
    {{-7607.4643f, -1116.4702f, 407.2f}, {-7599.5878f, -1101.1846f, 407.207f}},
    {{-7584.3247f, -990.5787f, 407.2f}, {-7593.3627f, -1003.9014f, 407.206f}}};
}  // namespace

void World::razorgoreOrb(uint32_t nowMs) {   // go_orb_of_domination
    if (!player_ || !player_->alive() || hasAuraFrom(*player_, SPELL_MIND_EXHAUSTION) || inst_.razStage >= 2) return;
    Entity* r = entity(inst_.raz);
    if (!r) r = nearestAlive(NPC_RAZORGORE, player_->x, player_->y, 200.0f);
    if (!r || !r->alive() || r->charmedBy) return;
    inst_.raz = r->guid;
    if (inst_.razStage != 1) return;   // (only once the fight is on: pCreature->IsInCombat())
    castSpell(*player_, SPELL_MIND_EXHAUSTION, player_->guid, nullptr, nowMs, true, 0);
    forceHit_ = true;
    castSpell(*player_, SPELL_POSSESS, r->guid, nullptr, nowMs, true, 0);
    forceHit_ = false;
    if (r->charmedBy == player_->guid) { inst_.razPossessor = player_->guid; r->maxHp = 225000; r->hp = std::min<int32_t>(r->hp, (int32_t)r->maxHp); petDirty_ = true; }
}

uint8_t World::razorgoreDestroyEgg(Entity& raz, uint32_t nowMs) {   // his Destroy Egg: the nearest egg, walked to if need be
    const Entity* best = nullptr; float bd = 1e9f;
    for (const Entity& g : goPool_) {
        if (!g.used || g.entry != GO_EGG) continue;
        const float d = std::hypot(g.x - raz.x, g.y - raz.y);
        if (d < bd) { bd = d; best = &g; }
    }
    if (!best || bd > 120.0f) return 12;   // SPELL_FAILED_BAD_TARGETS
    inst_.eggTask = best->guid;
    inst_.eggCastEnd = 0;
    (void)nowMs;
    return 0;
}

bool World::razorgoreEggTick(Entity& raz, uint32_t nowMs) {
    if (!inst_.eggTask) return false;
    Entity* egg = nullptr;
    for (Entity& g : goPool_) if (g.used && g.guid == inst_.eggTask) egg = &g;
    if (!egg) { inst_.eggTask = 0; return false; }
    const float d = std::hypot(egg->x - raz.x, egg->y - raz.y);
    if (d > 5.0f) { moveAround(raz, egg->x, egg->y, egg->z, nowMs, 3.5f); return true; }   // (a controlled unit paths round walls too)
    raz.moving = false;
    if (!inst_.eggCastEnd) {
        const SpellInfo* s = data_ ? data_->spellInfo(SPELL_DESTROY_EGG) : nullptr;
        inst_.eggCastEnd = nowMs + (uint32_t)std::max<int32_t>(500, s ? data_->castTimeMs(*s, raz.level) : 3000);
        raz.o = std::atan2(egg->y - raz.y, egg->x - raz.x);
        return true;
    }
    if (nowMs < inst_.eggCastEnd) return true;
    // go_egg_raz: the egg breaks (gone for this attempt)
    const int32_t idx = egg->goSpawn;
    if (idx >= 0 && (size_t)idx < goRespawnAt_.size()) { goActive_[(size_t)idx] = 0; goRespawnAt_[(size_t)idx] = 0xFFFFFFFFu; }
    const uint64_t eg = egg->guid;
    *egg = Entity();
    emit(SimEvent::Vanish, eg, 0, 0, 0);
    inst_.eggTask = 0; inst_.eggCastEnd = 0;
    const uint32_t say = rng_.below(6);
    if (say < 3) aiSay(raz, SAY_EGGS_BROKEN[say], -1, nullptr);
    if (++inst_.eggs >= kEggsCount) {   // all broken: he is free (PhaseSwitch)
        charmBreak(raz, nowMs);
        if (auto it = spellState_.find(raz.guid); it != spellState_.end())   // (RemoveAllAuras)
            for (int i = it->second.auraCount - 1; i >= 0; --i) removeEngineAura(raz, i, false, nowMs);
        castSpell(raz, SPELL_WARMING_FLAMES, raz.guid, nullptr, nowMs, true, 0);
        for (uint64_t g : inst_.razAdds)
            if (Entity* a = entity(g); a && a->alive()) { aiSay(*a, EMOTE_TROOPS_FLEE, -1, nullptr); a->despawnMs = nowMs + 3000; a->victim = a->target = 0; }
        inst_.razAdds.clear();
        inst_.razStage = 2;
        raz.maxHp = 450000;   // (full health pool again once free; hp itself is not healed)
        Brain& b = brain(raz, nowMs);
        b.combatMovement = b.meleeAttack = true;
        if (Entity* who = entity(inst_.razPossessor); who && who->alive()) { sendAt(raz, *who); addThreat(raz, who->guid, 1000000); }
        else if (Entity* t = raidVictim()) sendAt(raz, *t);
        inst_.razT[0] = nowMs + 9000; inst_.razT[1] = nowMs + 22000; inst_.razT[2] = nowMs + 7000; inst_.razT[3] = nowMs + 12000;
    }
    return true;
}

void World::razorgoreReset(uint32_t nowMs) {   // a wipe or a failure: the eggs back, the troops gone, the orb ready again
    for (uint64_t g : inst_.razAdds) if (Entity* a = entity(g)) a->despawnMs = nowMs + 1;
    inst_.razAdds.clear();
    if (data_)
        for (uint32_t i = 0; i < data_->goSpawns.size() && i < goRespawnAt_.size(); ++i)
            if (data_->goSpawns[i].entry == GO_EGG && goRespawnAt_[i] == 0xFFFFFFFFu) goRespawnAt_[i] = 0;
    // Remainders 50 (boss_razorgore SituationInitiale): Grethok and his guardsmen
    // stand again, and Razorgore himself is whole at his place - the possessed
    // 225k pool, spent health, threat and auras used to carry into the next pull.
    if (data_)   // (a dead guard's entity may already be recycled, so stand them up from their spawns)
        for (const Spawn& sp : data_->spawns) {
            if (sp.map != 469 || (sp.entry != NPC_GRETHOK && sp.entry != NPC_BW_GUARDSMAN)) continue;
            bool standing = false;
            for (const Entity& e : pool_)
                if (e.used && e.objType == 3 && e.alive() && e.entry == sp.entry &&
                    std::hypot(e.x - sp.x, e.y - sp.y) < 30.0f) standing = true;
            if (!standing) summonCreature(sp.entry, sp.x, sp.y, sp.z, sp.o, 0, nowMs);
        }
    if (Entity* r = entity(inst_.raz)) {
        if (r->charmedBy) charmBreak(*r, nowMs);
        Brain& b = brain(*r, nowMs); b.combatMovement = b.meleeAttack = true;
        if (r->alive()) {
            r->maxHp = 450000; r->hp = (int32_t)r->maxHp;
            r->threatCount = 0; r->victim = r->target = 0;
            if (auto it = spellState_.find(r->guid); it != spellState_.end())
                for (int i = it->second.auraCount - 1; i >= 0; --i) removeEngineAura(*r, i, false, nowMs);
            setPosition(*r, r->homeX, r->homeY, r->homeZ, r->homeO);
        }
    }
    inst_.razStage = 0; inst_.eggs = 0; inst_.eggTask = 0; inst_.razPossessor = 0; inst_.razFailMs = 0; inst_.razPullMs = 0;
    petDirty_ = true;
}

void World::tickRazorgore(uint32_t nowMs) {
    if (inst_.razStage == 3 || !player_) return;
    if (inst_.orbUse) { inst_.orbUse = false; razorgoreOrb(nowMs); }
    Entity* r = entity(inst_.raz);
    if (!r || r->entry != NPC_RAZORGORE) {
        r = nearestAlive(NPC_RAZORGORE, player_->x, player_->y, 400.0f);
        if (!r) return;
        inst_.raz = r->guid;
    }
    if (inst_.razFailMs) {   // (Razorgore again, at his place, a moment after a failure)
        if (nowMs < inst_.razFailMs) return;
        razorgoreReset(nowMs);
        return;
    }
    if (inst_.razStage == 0) {
        // the room is pulled (him or his guards in a fight): the troops start coming
        bool fight = (r->alive() && brain(*r, nowMs).inCombat) || inst_.razPullMs;
        for (const Entity& o : pool_)
            if (!fight && o.used && o.objType == 3 && o.alive() && (o.entry == NPC_GRETHOK || o.entry == NPC_BW_GUARDSMAN) && o.victim &&
                std::hypot(o.x - r->x, o.y - r->y) < 150.0f) fight = true;
        if (!fight) return;
        inst_.razStage = 1;
        inst_.razPopMs = nowMs + 45000;
        if (r->alive() && !r->victim) if (Entity* t = raidVictim()) { addThreat(*r, t->guid, 1); r->victim = r->target = t->guid; }   // SetInCombatWithZone
    }
    if (inst_.razStage == 1) {
        kdStripExtracted(*r, SPELL_RAZ_CLEAVE, nowMs); kdStripExtracted(*r, SPELL_WARSTOMP, nowMs);
        kdStripExtracted(*r, SPELL_FIREBALL_VOLLEY, nowMs); kdStripExtracted(*r, SPELL_CONFLAGRATION, nowMs);
        if (r->charmedBy) razorgoreEggTick(*r, nowMs);   // (steered units skip tickCreature; Destroy Egg must still walk/break)
        Brain& b = brain(*r, nowMs);
        if (!r->charmedBy) {   // between possessions he stands over his eggs (held by the orb's channel) unless he was let go
            const bool loose = inst_.razPossessor && entity(inst_.razPossessor) && entity(inst_.razPossessor)->alive();
            b.combatMovement = b.meleeAttack = loose;
            if (loose && !r->victim) if (Entity* who = entity(inst_.razPossessor)) sendAt(*r, *who);
        }
        if (r->charmedBy)   // transfer adds' Razorgore threat to the channeler (boss_razorgore trigger tick)
            for (uint64_t g : inst_.razAdds)
                if (Entity* a = entity(g); a && a->alive())
                    for (int i = 0; i < a->threatCount; ++i)
                        if (a->threat[i].who == r->guid && a->threat[i].value > 0) {
                            addThreat(*a, r->charmedBy, a->threat[i].value);
                            a->threat[i].value = 0;
                            if (a->victim == r->guid) a->victim = a->target = r->charmedBy;
                        }
        if (nowMs >= inst_.razPopMs) {   // PopAdd for the four sides
            int alive = 0;
            for (uint64_t g : inst_.razAdds) if (const Entity* a = entity(g); a && a->alive()) ++alive;
            for (int side = 0; side < 4 && alive < 12; ++side) {
                const uint32_t kind = rng_.below(3);
                const uint32_t id = kind == 0 ? NPC_BW_LEGIONNAIRE : kind == 1 ? NPC_BW_MAGE : NPC_DT_DRAGONSPAWN;
                const int n = (kind < 2 && rng_.below(2)) ? 2 : 1;
                const int first = n == 2 ? 0 : (int)rng_.below(2);
                for (int k = 0; k < n; ++k) {
                    const float* at = kAddSpawn[side][first + k];
                    if (Entity* a = summonCreature(id, at[0], at[1], at[2], 0, 0, nowMs)) {
                        inst_.razAdds.push_back(a->guid);
                        ++alive;
                        // upstream: adds spawn attacking Razorgore; their threat transfers to the channeler
                        Entity* who = r->charmedBy ? entity(r->charmedBy) : nullptr;
                        if (who && who->alive()) sendAt(*a, *who);
                        else { a->victim = a->target = r->guid; addThreat(*a, r->guid, 10); }
                    }
                }
            }
            inst_.razPopMs = nowMs + 15000;
        }
    }
    if (inst_.razStage == 2 && r->alive() && r->victim) {
        kdStripExtracted(*r, SPELL_RAZ_CLEAVE, nowMs); kdStripExtracted(*r, SPELL_WARSTOMP, nowMs);
        kdStripExtracted(*r, SPELL_FIREBALL_VOLLEY, nowMs); kdStripExtracted(*r, SPELL_CONFLAGRATION, nowMs);
        auto due = [&](uint32_t& at, uint32_t lo, uint32_t hi) { return nowMs >= at; };
        auto rearm = [&](uint32_t& at, uint32_t lo, uint32_t hi) { at = nowMs + lo + rng_.below(hi - lo + 1); };
        Entity* v = entity(r->victim);
        if (v && due(inst_.razT[0], 5000, 10000) && aiTryCast(*r, v, SPELL_RAZ_CLEAVE, 0, 100, nowMs) == 0) rearm(inst_.razT[0], 5000, 10000);
        if (due(inst_.razT[1], 25000, 45000) && aiTryCast(*r, r, SPELL_WARSTOMP, 0, 100, nowMs) == 0) {
            rearm(inst_.razT[1], 25000, 45000);
            for (int i = 0; i < r->threatCount; ++i) {   // SpellHitTarget: -30 % threat (approximated: all entries)
                r->threat[i].value = r->threat[i].value * 7 / 10; r->threat[i].temp = r->threat[i].temp * 7 / 10;
            }
        }
        if (due(inst_.razT[2], 15000, 20000) && aiTryCast(*r, r, SPELL_FIREBALL_VOLLEY, 0, 100, nowMs) == 0) rearm(inst_.razT[2], 15000, 20000);
        if (due(inst_.razT[3], 15000, 25000) && aiTryCast(*r, r, SPELL_CONFLAGRATION, 0, 100, nowMs) == 0) rearm(inst_.razT[3], 15000, 25000);
    }
    if (inst_.razStage >= 1 && !raidVictim()) { razorgoreReset(nowMs); if (r->alive()) aiSay(*r, SAY_RAZ_FREE, -1, nullptr); }
    // Remainders 50 (boss_razorgore JustReachedHome): he evaded home while the raid
    // still lives elsewhere - the encounter resets instead of broken eggs and troop
    // pops carrying on. (Stage 1 between possessions he is charmed or his possessor
    // is in combat with the troops, so neither reads as reached-home.)
    else if (inst_.razStage >= 1 && r->alive() && !r->charmedBy &&
             std::hypot(r->x - r->homeX, r->y - r->homeY) < 5.0f) {
        // (his own victim may be a troop or Grethok's channel - what matters is
        // whether the raid is still engaged with him or his troops)
        auto raid = [&](uint64_t g) {
            if (player_ && g == player_->guid) return true;
            for (const Entity* bt : bots_) if (bt && g == bt->guid) return true;
            return false;
        };
        bool raidEngaged = raid(r->victim);
        for (int i = 0; i < r->threatCount; ++i) raidEngaged = raidEngaged || raid(r->threat[i].who);
        for (uint64_t g : inst_.razAdds) if (const Entity* a = entity(g); a && a->alive() && raid(a->victim)) raidEngaged = true;
        if (!raidEngaged) {
            razorgoreReset(nowMs);
            aiSay(*r, SAY_RAZ_FREE, -1, nullptr);
        }
    }
}

uint8_t World::memberClass(const Entity& e) const {
    if (&e == player_) return profiles_[0].cls;
    for (int i = 0; i < kMaxGroup; ++i) if (bots_[i] == &e) return profiles_[1 + i].cls;
    return 0;
}

// boss_nefarianAI: he lands (Shadow Flame on the way), then his casts on their timers, a class call every 25-35 s,
//   at 20 % the drakonids' bones rise (Raise Drakonids); a wipe - he goes and Nefarius waits again
void World::tickNefarian(Entity& nf, uint32_t nowMs) {
    Brain& b = brain(nf, nowMs);
    for (uint32_t sp : {SPELL_SHADOWFLAME, SPELL_NEF_ROAR, SPELL_VEIL_OF_SHADOW, SPELL_NEF_CLEAVE, SPELL_TAIL_LASH, SPELL_SHADOWFLAME_PASSIVE})
        kdStripExtracted(nf, sp, nowMs);   // extracted list double-ran the hand rotation (22992 every 1 s)
    if (inst_.nefLand && nowMs >= inst_.nefLandMs) {
        if (inst_.nefLand == 1) {
            aiSay(nf, SAY_NEF_AGGRO, -1, nullptr);
            b.combatMovement = false;
            inst_.nefLand = 2; inst_.nefLandMs = nowMs + 2500;
        } else if (inst_.nefLand == 2) {
            aiSay(nf, SAY_NEF_SHADOWFLAME, -1, nullptr);
            inst_.nefLand = 3; inst_.nefLandMs = nowMs + 1000;
        } else {
            b.combatMovement = true;
            if (Entity* t = raidVictim()) { sendAt(nf, *t); aiTryCast(nf, entity(nf.victim) ? entity(nf.victim) : t, SPELL_SHADOWFLAME_PASSIVE, 0x2u, 100, nowMs); }
            inst_.nefLand = 0;
            inst_.nefT[0] = nowMs + 18000 + rng_.below(7000); inst_.nefT[1] = nowMs + 25000 + rng_.below(5000);
            inst_.nefT[2] = nowMs + 15000; inst_.nefT[3] = nowMs + 7000 + rng_.below(3000); inst_.nefT[4] = nowMs + 10000;
            inst_.nefT[5] = nowMs + 25000 + rng_.below(10000); inst_.nefT[6] = nowMs + 5000;
            inst_.nefCalls.clear();
            for (const ClassCall& c : kClassCalls) inst_.nefCalls.push_back(c.cls);
        }
        return;
    }
    if (inst_.nefLand || !nf.victim) return;
    Entity* victim = entity(nf.victim);
    auto due = [&](uint32_t& at, uint32_t lo, uint32_t hi, bool ok) { if (nowMs < at || !ok) return false; at = nowMs + lo + rng_.below(hi - lo + 1); return true; };
    if (due(inst_.nefT[0], 18000, 25000, true)) aiTryCast(nf, &nf, SPELL_SHADOWFLAME, 0, 100, nowMs);
    if (due(inst_.nefT[1], 25000, 30000, true)) aiTryCast(nf, &nf, SPELL_NEF_ROAR, 0, 100, nowMs);
    if (victim && due(inst_.nefT[2], 10000, 15000, true)) aiTryCast(nf, victim, SPELL_VEIL_OF_SHADOW, 0, 100, nowMs);
    if (victim && due(inst_.nefT[3], 7000, 10000, true)) aiTryCast(nf, victim, SPELL_NEF_CLEAVE, 0, 100, nowMs);
    if (due(inst_.nefT[4], 4000, 8000, true)) aiTryCast(nf, &nf, SPELL_TAIL_LASH, 0, 100, nowMs);
    // the class call: a random class of those not yet found missing; everyone of it takes its curse
    if (nowMs >= inst_.nefT[5] && !inst_.nefCalls.empty()) {
        const uint32_t k = rng_.below((uint32_t)inst_.nefCalls.size());
        const uint8_t cls = inst_.nefCalls[k];
        const ClassCall* cc = nullptr;
        for (const ClassCall& c : kClassCalls) if (c.cls == cls) cc = &c;
        std::vector<Entity*> hit;
        if (player_ && player_->alive() && memberClass(*player_) == cls) hit.push_back(player_);
        for (Entity* m : bots_) if (m && m->alive() && memberClass(*m) == cls) hit.push_back(m);
        if (hit.empty() || !cc) { inst_.nefCalls.erase(inst_.nefCalls.begin() + k); }
        else {
            aiSay(nf, cc->yell, -1, nullptr);
            ++inst_.nefCallsMade;
            for (Entity* m : hit) {
                if (cls == 4) {   // rogues: pulled to him (NefarianClassCallRogueScript), then paralyzed
                    const float a = (float)rng_.below(628) / 100.0f;
                    const float tx = nf.x + std::cos(a) * 5.0f, ty = nf.y + std::sin(a) * 5.0f;
                    if (m == player_) teleport_ = Teleport{inst_.map, tx, ty, nf.z, a - 3.14159f, true};
                    else setPosition(*m, tx, ty, nf.z, a - 3.14159f);
                }
                // class-call spells target caster/enemy-AoE implicitly: apply aura effects directly on the
                // member (upstream AddAura), cast the rest from Nefarian at the member
                if (const SpellInfo* cs = data_ ? data_->spellInfo(cc->spell) : nullptr) {
                    bool aura = false;
                    for (int k = 0; k < 3; ++k) if (cs->effect[k] == 6) { aura = true;
                        addEngineAura(nf, *m, *cs, k, effectValue(nf, *cs, k, 0), nowMs, true); }
                    if (!aura) castSpell(nf, cc->spell, m->guid, nullptr, nowMs, true, 0);
                }
                if (cls == 9)   // warlocks: two Corrupted Infernals each (NefarianClassCallWarlockScript)
                    for (int i = 0; i < 2; ++i)
                        if (Entity* inf = summonCreature(NPC_CORRUPTED_INFERNAL, m->x + (i ? 2.0f : -2.0f), m->y, m->z, 0, 0, nowMs)) sendAt(*inf, *m);
                if (cls == 7) inst_.nefShamanMs = nowMs;   // totems tick every 4 s while the call aura is up
            }
            inst_.nefT[5] = nowMs + 25000 + rng_.below(10000);
        }
    }
    if (nowMs >= inst_.nefShamanMs) {   // shaman call: a corrupted totem every 4 s per called shaman
        inst_.nefShamanMs = nowMs + 4000;
        std::vector<Entity*> group;
        if (player_ && player_->alive()) group.push_back(player_);
        for (Entity* m : bots_) if (m && m->alive()) group.push_back(m);
        for (Entity* m : group) if (hasAuraFrom(*m, 23425))
            if (Entity* tt = summonCreature(kCorruptedTotems[rng_.below(4)], m->x + 1.5f, m->y, m->z, 0, 0, nowMs)) {
                Brain& tb = brain(*tt, nowMs); tb.combatMovement = false; tb.meleeAttack = false;
                aqSetMaxHp(*tt, 200 + rng_.below(1801), 100.0f);
                tt->despawnMs = nowMs + 30000;
                inst_.nefTotems.push_back(tt->guid);
            }
    }
    // the corrupted totems: Fire Nova once (then gone); Stoneskin, Healing Stream, Windfury on Nefarian every second
    for (size_t i = 0; i < inst_.nefTotems.size();) {
        Entity* tt = entity(inst_.nefTotems[i]);
        if (!tt || !tt->alive()) { inst_.nefTotems.erase(inst_.nefTotems.begin() + (long)i); continue; }
        ++i;
        if (tt->entry == 14662) { aiTryCast(*tt, tt, 11311, 0x2u, 100, nowMs); tt->despawnMs = nowMs + 500; continue; }
        if (nowMs < inst_.nefTotemMs) continue;
        const uint32_t aura = tt->entry == 14663 ? 10405 : tt->entry == 14664 ? 10461 : 10612;
        if (std::hypot(tt->x - nf.x, tt->y - nf.y) < 30.0f && !hasAuraFrom(nf, aura)) aiTryCast(*tt, &nf, aura, 0x2u | 0x4u, 100, nowMs);
    }
    if (nowMs >= inst_.nefTotemMs) inst_.nefTotemMs = nowMs + 1000;
    // a mage's Wild Magic: every 5 s someone within 60 yd is polymorphed (NefarianClassCallMageAuraScript)
    if (nowMs >= inst_.nefT[6]) {
        inst_.nefT[6] = nowMs + 5000;
        std::vector<Entity*> group;
        if (player_ && player_->alive()) group.push_back(player_);
        for (Entity* m : bots_) if (m && m->alive()) group.push_back(m);
        for (Entity* mage : group) {
            if (!hasAuraFrom(*mage, 23410) || hasAuraFrom(*mage, SPELL_POLYMORPH_WILD)) continue;
            std::vector<Entity*> near;
            for (Entity* t : group) if (!hasAuraFrom(*t, SPELL_POLYMORPH_WILD) && std::hypot(t->x - mage->x, t->y - mage->y) <= 60.0f) near.push_back(t);
            if (!near.empty()) castSpell(*mage, SPELL_POLYMORPH_WILD, near[rng_.below((uint32_t)near.size())]->guid, nullptr, nowMs, true, 0);
        }
    }
    if (!inst_.nefPhase3 && nf.hp < (int32_t)(nf.maxHp / 5)) {
        inst_.nefPhase3 = true;
        aiSay(nf, SAY_NEF_RAISE, -1, nullptr);
        for (const auto& at : inst_.drakeBones)
            if (Entity* bc = summonCreature(NPC_BONE_CONSTRUCT, at[0], at[1], at[2], 0, 0, nowMs))
                if (Entity* t = raidVictim()) sendAt(*bc, *t);
        inst_.drakeBones.clear();
    }
}

// boss_golemagg + mob_core_rager (remainders 38 D3): the extracted list cast Earthquake every
// 5 s from the pull and Golemagg's Trust on Golemagg himself every 2 s. Upstream Earthquake
// only starts under 10 % health (Attract Rager first, the first quake 5 s later), and Trust is
// the aura script on Golemagg (20556, absent from the shipped pack): his Core Ragers within
// 30 yd carry the Trust buff (20553), the rest do not - the pack had it as a permanent template
// aura on the ragers. A rager beaten under 50 % heals to full (17683, also absent: done
// directly, with its emote) while Golemagg lives, and dragging a rager 100 yd from him evades
// the encounter. Pyroblast's extracted timer/target already matched.
void World::tickGolemagg(uint32_t nowMs) {
    Entity* g = nullptr;
    std::vector<Entity*> ragers;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive()) continue;
        if (e.entry == 11988 && !e.summoned) g = &e;
        if (e.entry == 11672) ragers.push_back(&e);
    }
    if (!g) {   // dead (instanceDied took the ragers with him) or not spawned here
        inst_.golOn = false; inst_.golEnraged = false;
        return;
    }
    kdStripExtracted(*g, 19798, nowMs);   // Earthquake: gated below
    kdStripExtracted(*g, 20553, nowMs);   // Golemagg's Trust: on the ragers, not on him
    if (!g->victim) {
        if (inst_.golOn && !g->threatCount) {   // Reset / evade: the ragers reset with him
            inst_.golOn = false; inst_.golEnraged = false; inst_.golQuakeAt = 0;
            for (Entity* r : ragers) {
                removeAurasOf(*r, 20553, nowMs);
                if (r->victim) aiEnterEvade(*r, brain(*r, nowMs), nowMs);
            }
        }
        return;
    }
    if (!inst_.golOn) { inst_.golOn = true; inst_.golEnraged = false; inst_.golQuakeAt = 0; inst_.golTrustAt = nowMs; }
    // Golemagg's Trust (spell_golemaggs_trust): ragers tanked within 30 yd are buffed (the aura
    // is applied directly: 20553's implicit target is area-enemy, so a cast at the rager misses him)
    if (nowMs >= inst_.golTrustAt) {
        inst_.golTrustAt = nowMs + 2000;
        for (Entity* r : ragers) {
            if (std::hypot(r->x - g->x, r->y - g->y) <= 30.0f) {
                if (!hasAuraFrom(*r, 20553)) {
                    if (const SpellInfo* ts = data_ ? data_->spellInfo(20553) : nullptr)
                        for (int k = 0; k < 3; ++k)
                            if (ts->effect[k] == 6) addEngineAura(*g, *r, *ts, k, effectValue(*g, *ts, k, 0), nowMs, true);
                    if (!hasAuraFrom(*r, 20553)) inst_.golTrustAt = nowMs + 500;   // (mid-cast: try again shortly)
                }
            } else removeAurasOf(*r, 20553, nowMs);
        }
    }
    for (Entity* r : ragers) {
        // mob_core_rager DamageTaken: under 50 % he heals to full while Golemagg lives
        if (r->maxHp && r->hp * 2 < (int32_t)r->maxHp) {
            aiSay(*r, 7865, -1, nullptr);   // EMOTE_LOWHP
            r->hp = (int32_t)r->maxHp;
        }
        // EVENT_CHECK_LEASH: a rager dragged 100 yd from Golemagg evades him
        if (r->victim && std::hypot(r->x - g->x, r->y - g->y) > 100.0f) {
            aiEnterEvade(*g, brain(*g, nowMs), nowMs);
            return;
        }
    }
    // DamageTaken under 10 %: Attract Rager (20544 is absent from the shipped pack, so the
    // ragers are sent in directly; the exporter wanted set carries it for the bundle rebuild),
    // then Earthquake every 5 s
    if (!inst_.golEnraged && g->maxHp && g->hp * 10 < (int32_t)g->maxHp) {
        inst_.golEnraged = true;
        inst_.golQuakeAt = nowMs + 5000;
        if (data_ && data_->spellInfo(20544)) castSpell(*g, 20544, g->guid, nullptr, nowMs, true, 0);
        if (Entity* v = entity(g->victim))
            for (Entity* r : ragers) sendAt(*r, *v);
    }
    if (inst_.golEnraged && nowMs >= inst_.golQuakeAt)
        if (Entity* v = entity(g->victim); v && aiTryCast(*g, v, 19798, 0, 100, nowMs) == 0)
            inst_.golQuakeAt = nowMs + 5000;
}

// boss_lucifron (remainders 40 D3): the extracted list carried the same three casts on the
// same timers, but not the EventMap's failure rules - Impending Doom and Lucifron's Curse
// retry 100 ms after a failed cast, while Shadow Shock's event is only repeated on CAST_OK:
// its target is picked from the whole threat list with no range filter, so one pick beyond
// the spell's reach (or any other failed cast) ends Shadow Shock for the rest of the attempt.
// His Flamewaker Protectors (Dominate Mind / Cleave, the aggro zone pulse) and the
// SetInCombatWithZone static flag already matched.
void World::tickLucifron(uint32_t nowMs) {
    Entity* l = nullptr;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.alive() && e.entry == 12118 && !e.summoned) { l = &e; break; }
    if (!l) { inst_.lucOn = false; return; }
    kdStripExtracted(*l, 19702, nowMs);   // Impending Doom: hand-run for the retry rule
    kdStripExtracted(*l, 19703, nowMs);   // Lucifron's Curse: same
    kdStripExtracted(*l, 19460, nowMs);   // Shadow Shock: consumed by a failed cast
    if (!l->victim) {
        if (inst_.lucOn && !l->threatCount) inst_.lucOn = false;   // Reset: the next pull starts over
        return;
    }
    if (!inst_.lucOn) {   // Reset's schedule, ticking from the pull (UpdateAI needs a victim)
        inst_.lucOn = true;
        inst_.lucShockDone = false;
        inst_.lucT[0] = nowMs + 10000;
        inst_.lucT[1] = nowMs + 20000;
        inst_.lucT[2] = nowMs + 6000;
    }
    if (nowMs >= inst_.lucT[0])
        inst_.lucT[0] = aiTryCast(*l, l, 19702, 0, 100, nowMs) == 0 ? nowMs + 20000 : nowMs + 100;
    if (nowMs >= inst_.lucT[1])
        inst_.lucT[1] = aiTryCast(*l, l, 19703, 0, 100, nowMs) == 0 ? nowMs + 15000 : nowMs + 100;
    if (!inst_.lucShockDone && nowMs >= inst_.lucT[2]) {
        // SelectAttackingTarget(ATTACKING_TARGET_RANDOM, 0): no spell, so no range filter
        Entity* t = aiTarget(*l, l, 4, 0, 0, nullptr);
        if (t && aiTryCast(*l, t, 19460, 0, 100, nowMs) == 0) inst_.lucT[2] = nowMs + 6000;
        else inst_.lucShockDone = true;   // the event is spent, cast or not
    }
}

// boss_sulfuron Inspire (remainders 40 D3, substituted for Gehennas, whose extracted
// rotation already matched upstream): the extracted list cast Inspire on Sulfuron's
// victim - buffing the tank - where upstream buffs a random friendly in combat within
// 45 yd who is missing it (himself included in the pool) and then himself, the timer
// (13 s, then 20-26 s) rearming only when the self cast lands; a failed friendly cast
// leaves the timer expired. Dark Strike / Demoralizing Shout / Hand of Ragnaros /
// Flame Spear extracted timers and targets already matched.
void World::tickSulfuron(uint32_t nowMs) {
    Entity* s = nullptr;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.alive() && e.entry == 12098 && !e.summoned) { s = &e; break; }
    if (!s) { inst_.sulfOn = false; return; }
    kdStripExtracted(*s, 19779, nowMs);   // Inspire: on his friends, not his victim
    if (!s->victim) {
        if (inst_.sulfOn && !s->threatCount) inst_.sulfOn = false;   // Reset
        return;
    }
    if (!inst_.sulfOn) { inst_.sulfOn = true; inst_.sulfInspireAt = nowMs + 13000; }
    if (nowMs < inst_.sulfInspireAt) return;
    const UnitSpellState* ss = spellStateIf(*s);
    if (ss && (ss->castSpell || ss->channelSpell)) return;   // DoCastSpellIfCan fails; the timer stays expired
    std::vector<Entity*> pool;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || (e.unitFlags & FLAG_NOT_SELECTABLE)) continue;
        if (!inCombatWith(e) || !isNotHostileTo(*s, e)) continue;
        if (std::hypot(e.x - s->x, e.y - s->y) > 45.0f || hasAuraFrom(e, 19779)) continue;
        pool.push_back(&e);
    }
    if (!pool.empty()) {
        Entity* t = pool[rng_.below((uint32_t)pool.size())];
        if (aiTryCast(*s, t, 19779, 0, 100, nowMs) != 0) return;   // upstream returns; no self cast, no rearm
    }
    if (aiTryCast(*s, s, 19779, 0, 100, nowMs) == 0)
        inst_.sulfInspireAt = nowMs + 20000 + rng_.below(6001);
}

// boss_broodlord (remainders 38 D3): the extracted list cast the pre-1.8 Mortal Strike copy
// (23847, removed from the data in 1.8) instead of the 1.12 spell (24573, in the pack), Knock
// Away never cut its victim's threat, and the suppression-room mobs kept fighting through his
// encounter instead of standing deactivated. Cleave/Blast Wave timers already matched.
void World::tickBroodlord(uint32_t nowMs) {
    Entity* b = nullptr;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.alive() && e.entry == 12017 && !e.summoned) { b = &e; break; }
    auto setSuppressed = [&](bool on) {
        if (inst_.broodSuppressed == on) return;
        inst_.broodSuppressed = on;
        static const uint32_t kMobs[4] = {12459, 13996, 12457, 12461};   // warlock, technician, spellbinder, overseer
        for (Entity& e : pool_) {
            if (!e.used || e.objType != 3 || !e.alive()) continue;
            if (std::find(std::begin(kMobs), std::end(kMobs), e.entry) == std::end(kMobs)) continue;
            if (b && std::hypot(e.x - b->x, e.y - b->y) > 300.0f) continue;
            if (on) e.unitFlags |= FLAG_NOT_SELECTABLE | FLAG_PASSIVE | 0x200u;   // NOT_SELECTABLE | SPAWNING | IMMUNE_TO_NPC
            else e.unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_PASSIVE | 0x200u);
            emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, e.unitFlags, 0, 0);
        }
    };
    if (!b) { setSuppressed(false); inst_.broodOn = false; return; }
    kdStripExtracted(*b, 23847, nowMs);   // the removed Mortal Strike copy
    kdStripExtracted(*b, 18670, nowMs);   // Knock Away: hand-run for the threat cut
    if (!b->victim) {
        if (inst_.broodOn && !b->threatCount) {   // Reset (JustReachedHome: his leash line)
            inst_.broodOn = false;
            aiSay(*b, 9968, -1, nullptr);   // SAY_LEASH
            setSuppressed(false);
        }
        return;
    }
    if (!inst_.broodOn) {   // Aggro: the suppression room stands down
        inst_.broodOn = true;
        inst_.broodMsAt = nowMs + 25000;
        inst_.broodKnockAt = nowMs + 20000 + rng_.below(5001);
        setSuppressed(true);
    }
    const UnitSpellState* ss = spellStateIf(*b);
    if (ss && (ss->castSpell || ss->channelSpell)) return;   // IsNonMeleeSpellCasted
    Entity* v = entity(b->victim);
    if (v && nowMs >= inst_.broodMsAt && aiTryCast(*b, v, 24573, 0, 100, nowMs) == 0)
        inst_.broodMsAt = nowMs + 20000 + rng_.below(10001);
    if (v && nowMs >= inst_.broodKnockAt && aiTryCast(*b, v, 18670, 0, 100, nowMs) == 0) {
        inst_.broodKnockAt = nowMs + 12000 + rng_.below(13001);
        for (int i = 0; i < b->threatCount; ++i)   // SpellHitTarget: modifyThreatPercent -50
            if (b->threat[i].who == v->guid) { b->threat[i].value /= 2; b->threat[i].temp /= 2; }
    }
}

// boss_firemaw / boss_ebonroc / boss_flamegor (remainders 41 D3): the extracted
// Shadow Flame and Firemaw's Flame Buffet timers/targets already matched the
// scripts. What never happened: Wing Buffet's victim losing half their threat
// (SpellHitTarget, all three drakes), Shadow of Ebonroc recasting over itself
// (upstream CF_AURA_NOT_PRESENT), Flamegor's frenzy emote, the Thrash roll on
// their swings, and zone combat on the pull. Firemaw's script also gates its
// Thrash roll on IsNonMeleeSpellCasted - the other two drakes do not, and his
// casts are instant, so that slip is not reproduced.
void World::tickBwlDrakes(uint32_t nowMs) {
    static const uint32_t kDrakes[3] = {11983, 14601, 11981};   // Firemaw, Ebonroc, Flamegor
    for (int i = 0; i < 3; ++i) {
        Entity* d = nullptr;
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.alive() && e.entry == kDrakes[i] && !e.summoned) { d = &e; break; }
        if (!d) { inst_.drakeOn[i] = false; continue; }
        kdStripExtracted(*d, 23339, nowMs);   // Wing Buffet: hand-run for the threat cut
        if (i == 1) kdStripExtracted(*d, 23340, nowMs);   // Shadow of Ebonroc: aura-not-present below
        if (i == 2) kdStripExtracted(*d, 23342, nowMs);   // Frenzy: hand-run for its emote
        if (!d->victim) {
            if (inst_.drakeOn[i] && !d->threatCount) inst_.drakeOn[i] = false;   // Reset
            continue;
        }
        if (!inst_.drakeOn[i]) {   // Aggro: zone combat, the script timers from the pull
            inst_.drakeOn[i] = true;
            inst_.drakeWingAt[i] = nowMs + 30000;
            inst_.drakeThrashAt[i] = nowMs + (d->attackMs ? d->attackMs : 2000);
            if (i == 1) inst_.ebonShadowAt = nowMs + 8000;
            if (i == 2) inst_.flameFrenzyAt = nowMs + 10000;
            zoneCombatPulse(*d, false);   // SetInCombatWithZone
        }
        Entity* v = entity(d->victim);
        if (!v) continue;
        if (nowMs >= inst_.drakeWingAt[i] && aiTryCast(*d, v, 23339, 0, 100, nowMs) == 0) {
            inst_.drakeWingAt[i] = nowMs + 30000;
            if (v->self || v->bot)   // SpellHitTarget: a hit player loses half their threat
                for (int k = 0; k < d->threatCount; ++k)
                    if (d->threat[k].who == v->guid) { d->threat[k].value /= 2; d->threat[k].temp /= 2; }
        }
        if (i == 1 && nowMs >= inst_.ebonShadowAt &&
            aiTryCast(*d, v, 23340, 0x20u, 100, nowMs) == 0)   // CF_AURA_NOT_PRESENT
            inst_.ebonShadowAt = nowMs + 8000;
        if (i == 2 && nowMs >= inst_.flameFrenzyAt && aiTryCast(*d, d, 23342, 0, 100, nowMs) == 0) {
            inst_.flameFrenzyAt = nowMs + 10000;
            aiSay(*d, 1191, -1, nullptr);   // EMOTE_GENERIC_FRENZY
        }
        if (nowMs >= inst_.drakeThrashAt[i]) {   // Thrash on a third of his swings
            inst_.drakeThrashAt[i] = nowMs + (d->attackMs ? d->attackMs : 2000);
            if (std::hypot(v->x - d->x, v->y - d->y) < 8.0f && !rng_.below(3)) {
                ++inst_.drakeThrashCasts[i];
                castSpell(*d, 3391, d->guid, nullptr, nowMs, true, 0);
            }
        }
    }
}

// boss_garr + mob_firesworn (remainders 39 D3): the extracted list had Antimagic Pulse and
// Magma Shackles on the script's timers, but its third cast was the eruption trigger (20482)
// aimed at Garr's victim every 20 s after six minutes - upstream it picks a random Firesworn,
// which then massively erupts (20483) and dies. Separation Anxiety (23487), the Enrage stack
// per dead Firesworn (19515 -> 19516) and the Firesworn's death Eruption (19497) never
// happened at all; those four spells are absent from the shipped pack, so they are run
// directly here and the exporter wanted set carries them for the converter-bundle rebuild.
void World::fireswornEruption(Entity& add, bool massive, uint32_t nowMs) {
    const uint32_t spell = massive ? 20483 : 19497;
    if (data_ && data_->spellInfo(spell)) { castSpell(add, spell, add.guid, nullptr, nowMs, true, 0); return; }
    // (absent from the shipped pack: Eruption's 2000 fire within 15 yd done directly; the
    // knockback and Massive Eruption's own numbers land with the spells in the bundle)
    std::vector<Entity*> group;
    if (player_ && player_->alive()) group.push_back(player_);
    for (Entity* b : bots_) if (b && b->alive()) group.push_back(b);
    for (Entity& o : pool_)
        if (o.used && o.petOwner && o.alive())
            if (Entity* ow = entity(o.petOwner); ow && (ow->self || ow->bot)) group.push_back(&o);
    for (Entity* m : group)
        if (std::hypot(m->x - add.x, m->y - add.y) <= 15.0f) applyDamage(add, *m, 2000, spell, 2, nowMs);
}

void World::tickGarr(uint32_t nowMs) {
    Entity* g = nullptr;
    std::vector<Entity*> adds;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || e.summoned) continue;
        if (e.entry == 12057) g = &e;
        if (e.entry == 12099) adds.push_back(&e);
    }
    if (!g) { inst_.garrOn = false; return; }
    kdStripExtracted(*g, 20482, nowMs);   // the eruption trigger: hand-run below, on an add
    // mob_firesworn Aggro: Thrash and zone combat, once per pull of each add
    for (Entity* a : adds) {
        if (!a->victim) {
            auto& th = inst_.garrThrash;
            th.erase(std::remove(th.begin(), th.end(), a->guid), th.end());
            continue;
        }
        if (std::find(inst_.garrThrash.begin(), inst_.garrThrash.end(), a->guid) == inst_.garrThrash.end()) {
            inst_.garrThrash.push_back(a->guid);
            aiTryCast(*a, a, 3391, 0x2u | 0x20u, 100, nowMs);   // CF_TRIGGERED | CF_AURA_NOT_PRESENT
            zoneCombatPulse(*a, false);
        }
    }
    if (!g->victim) {
        if (inst_.garrOn && !g->threatCount) {   // Reset
            inst_.garrOn = false; inst_.garrEnrage = 0;
            inst_.garrAdds.clear(); inst_.garrForced.clear();
            for (Entity* a : adds) removeAurasOf(*a, 23492, nowMs);
        }
        return;
    }
    if (!inst_.garrOn) {   // Aggro: zone combat, the adds within 150 yd are his, Separation Anxiety on each
        inst_.garrOn = true; inst_.garrEnrage = 0;
        inst_.garrEruptAt = nowMs + 360000;
        inst_.garrSepAt = nowMs + 5000;
        inst_.garrAdds.clear(); inst_.garrForced.clear();
        zoneCombatPulse(*g, false);
        for (Entity* a : adds)
            if (std::hypot(a->x - g->x, a->y - g->y) <= 150.0f) {
                inst_.garrAdds.push_back(a->guid);
                if (data_ && data_->spellInfo(23487)) aiTryCast(*g, a, 23487, 0x2u | 0x20u, 100, nowMs);
            }
    }
    // Enrage while 19516 is absent: each dead Firesworn is +9 % attack speed (up to ten)
    if (!(data_ && data_->spellInfo(19516)) && inst_.garrEnrage > 0)
        if (const CreatureTemplate* t = data_ ? data_->creature(12057) : nullptr; t && t->attackMs)
            g->attackMs = (uint32_t)std::max(500.0f, (float)t->attackMs / (1.0f + 0.09f * (float)std::min(10, inst_.garrEnrage)));
    // Separation Anxiety's 5 s tick (SpellAuras 23487): an add too far from Garr gains the
    // +300 % damage / CC-immune buff (23492, in the pack); it refreshes while separated and
    // expires on its own once the add is back in range. The radius is the spell's own once
    // the bundle carries 23487; 45 yd until then.
    if (nowMs >= inst_.garrSepAt) {
        inst_.garrSepAt = nowMs + 5000;
        float radius = 45.0f;
        if (const SpellInfo* s = data_ ? data_->spellInfo(23487) : nullptr; s && data_->radius(*s, 0) > 0)
            radius = data_->radius(*s, 0);
        for (uint64_t guid : inst_.garrAdds)
            if (Entity* a = entity(guid); a && a->alive() && std::hypot(a->x - g->x, a->y - g->y) > radius)
                castSpell(*a, 23492, a->guid, nullptr, nowMs, true, 0);
    }
    // Massive Eruption: from six minutes, every 20 s a random tracked Firesworn that is not
    // stunned explodes (the timer repeats whether one went off or not)
    if (nowMs >= inst_.garrEruptAt) {
        inst_.garrEruptAt = nowMs + 20000;
        std::vector<Entity*> alive;
        for (uint64_t guid : inst_.garrAdds)
            if (Entity* a = entity(guid); a && a->alive()) alive.push_back(a);
        if (!alive.empty()) {
            Entity* a = alive[rng_.below((uint32_t)alive.size())];
            const UnitSpellState* ss = spellStateIf(*a);
            if (a->stunnedUntilMs <= nowMs && !(ss && ss->stunned)) {
                aiSay(*g, 8254, -1, nullptr);   // EMOTE_MASSIVE_ERUPTION (text absent shipped; wanted for the bundle)
                inst_.garrForced.push_back(a->guid);
                fireswornEruption(*a, true, nowMs);
                applyDamage(*g, *a, a->hp + 1, 20482, 2, nowMs);   // the add explodes: it dies (enrage, no second eruption)
            }
        }
    }
}

// boss_baron_geddon (remainders 39 D3): Ignite Mana and Living Bomb timers/targets already
// matched the script. Inferno was an extracted self-cast whose periodic trigger is a dummy
// (18947) with no script, so it dealt no damage and its root/pacify aura ran the pack's 30 s
// fallback instead of 8 s; upstream pulses 19698 (absent from the shipped pack) eight times
// for 500/500/1000/1000/2000/2000/3000/5000, rooted, no melee. Armageddon was an extracted
// health event that left him meleeing and casting through it; upstream interrupts, stops,
// says his line and does nothing else.
void World::tickGeddon(uint32_t nowMs) {
    Entity* g = nullptr;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.alive() && e.entry == 12056 && !e.summoned) { g = &e; break; }
    if (!g) { inst_.gedOn = false; inst_.gedInfernoCount = -1; return; }
    kdStripExtracted(*g, 19695, nowMs);   // Inferno: hand-run below
    for (auto& h : brain(*g, nowMs).events)   // the extracted Armageddon health event: hand-run below
        if (h.ev && h.ev->type == 2) h.enabled = false;
    Brain& b = brain(*g, nowMs);
    if (!g->victim) {
        if (inst_.gedOn && !g->threatCount) {   // Reset
            inst_.gedOn = false; inst_.gedArmageddon = false; inst_.gedInfernoCount = -1;
            b.combatMovement = true; b.meleeAttack = true;
            removeAurasOf(*g, 19695, nowMs); removeAurasOf(*g, 20478, nowMs);
        }
        return;
    }
    if (!inst_.gedOn) {
        inst_.gedOn = true; inst_.gedArmageddon = false; inst_.gedInfernoCount = -1;
        inst_.gedInfernoAt = nowMs + 18000 + rng_.below(6001);
        zoneCombatPulse(*g, false);   // SetInCombatWithZone
    }
    if (inst_.gedArmageddon) {
        b.combatMovement = false; b.meleeAttack = false; b.castingDelay = 1000;
        if (nowMs >= inst_.gedArmaAt) removeAurasOf(*g, 20478, nowMs);   // one explosion (8 s aura), not the 30 s fallback's repeats
        return;
    }
    if (g->maxHp && g->hp * 20 < (int32_t)g->maxHp) {   // under 5 %: Armageddon
        inst_.gedArmageddon = true; inst_.gedInfernoCount = -1;
        inst_.gedArmaAt = nowMs + 8000;
        if (busyCasting(*g)) cancelSpellCast(*g, 35, nowMs);   // InterruptNonMeleeSpells(true)
        b.combatMovement = false; b.meleeAttack = false;
        castSpell(*g, 20478, g->guid, nullptr, nowMs, true, 0);
        aiSay(*g, 8253, -1, nullptr);   // EMOTE_SERVICE
        return;
    }
    if (inst_.gedInfernoCount >= 0) {
        b.combatMovement = false; b.meleeAttack = false; b.castingDelay = 1000;   // pacified: no other casts
        if (nowMs >= inst_.gedTickAt) {
            static const int32_t kPulse[8] = {500, 500, 1000, 1000, 2000, 2000, 3000, 5000};
            const int32_t dmg = kPulse[std::min(7, inst_.gedInfernoCount)];
            if (data_ && data_->spellInfo(19698)) castCustom(*g, 19698, g->guid, dmg, nowMs);
            else {   // (19698 absent shipped: the pulse done directly, 10 yd - the engine's area fallback)
                std::vector<Entity*> group;
                if (player_ && player_->alive()) group.push_back(player_);
                for (Entity* x : bots_) if (x && x->alive()) group.push_back(x);
                for (Entity& o : pool_)
                    if (o.used && o.petOwner && o.alive())
                        if (Entity* ow = entity(o.petOwner); ow && (ow->self || ow->bot)) group.push_back(&o);
                for (Entity* m : group)
                    if (std::hypot(m->x - g->x, m->y - g->y) <= 10.0f) applyDamage(*g, *m, dmg, 19698, 2, nowMs);
            }
            ++inst_.gedInfernoCount;
            inst_.gedTickAt = nowMs + 1000;
            if (inst_.gedInfernoCount >= 8) {   // the eighth pulse ends it: root/pacify off
                inst_.gedInfernoCount = -1;
                b.combatMovement = true; b.meleeAttack = true; b.castingDelay = 0;
                removeAurasOf(*g, 19695, nowMs);
            }
        }
        return;
    }
    if (nowMs >= inst_.gedInfernoAt && !busyCasting(*g)) {
        if (aiTryCast(*g, g, 19695, 0, 100, nowMs) == 0) {
            inst_.gedInfernoAt = nowMs + 18000 + rng_.below(6001);
            inst_.gedInfernoCount = 0;
            inst_.gedTickAt = nowMs;   // upstream's first pulse is immediate (Tick seeded 1000)
            b.combatMovement = false; b.meleeAttack = false;
        }
    }
}

// boss_shazzrah (remainders 39 D3): Arcane Explosion, Deaden Magic and Counterspell timers
// already matched the script. His Gate (23138) was an extracted self-cast of a dummy effect
// with no script beside it, so he never blinked; upstream teleports him to a random player,
// resets his threat and attacks that player. Shazzrah's Curse also recast over itself -
// upstream casts it only while the victim does not already carry it (CF_AURA_NOT_PRESENT).
void World::tickShazzrah(uint32_t nowMs) {
    Entity* s = nullptr;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.alive() && e.entry == 12264 && !e.summoned) { s = &e; break; }
    if (!s) { inst_.shazOn = false; return; }
    kdStripExtracted(*s, 23138, nowMs);   // Gate of Shazzrah: hand-run below
    kdStripExtracted(*s, 19713, nowMs);   // Shazzrah's Curse: aura-not-present below
    if (!s->victim) {
        if (inst_.shazOn && !s->threatCount) inst_.shazOn = false;   // Reset
        return;
    }
    if (!inst_.shazOn) {
        inst_.shazOn = true;
        inst_.shazCurseAt = nowMs + 10000;
        inst_.shazBlinkAt = nowMs + 25000 + rng_.below(5001);
    }
    if (busyCasting(*s)) return;
    Entity* v = entity(s->victim);
    if (v && nowMs >= inst_.shazCurseAt &&
        aiTryCast(*s, v, 19713, 0x20u, 100, nowMs) == 0)   // CF_AURA_NOT_PRESENT
        inst_.shazCurseAt = nowMs + 20000;
    if (nowMs >= inst_.shazBlinkAt) {
        std::vector<Entity*> cand;
        for (int i = 0; i < s->threatCount; ++i)
            if (Entity* t = entity(s->threat[i].who); t && t->alive() && (t->self || t->bot)) cand.push_back(t);
        if (!cand.empty() && aiTryCast(*s, s, 23138, 0x2u, 100, nowMs) == 0) {   // CF_TRIGGERED
            Entity* t = cand[rng_.below((uint32_t)cand.size())];
            inst_.shazBlinkAt = nowMs + 25000 + rng_.below(10001);
            setPosition(*s, t->x, t->y, t->z, s->o);   // NearTeleportTo the random player
            s->threatCount = 0; s->victim = s->target = 0;   // DoResetThreat
            addThreat(*s, t->guid, 1000);
            sendAt(*s, *t);
        }
    }
}

void World::instanceDied(Entity& e, uint32_t nowMs) {
    // Burning Adrenaline: dying under it explodes (SpellAuras: 23478 on the dying unit)
    if (inst_.map == kMapBWL && hasAuraFrom(e, SPELL_BURNING_ADRENALINE))
        castSpell(e, SPELL_BA_EXPLOSION, e.guid, nullptr, nowMs, true, 0);
    // Death markers for the flag-on-summon encounters (see instanceEnter): instData outlives the
    // summon flag, so a killed Ramstein/Ouro/Postmaster is not re-triggered on re-entry.
    if (e.entry == 12017 && inst_.map == kMapBWL) instData_[469][2] = 3;   // TYPE_LASHLAYER DONE (go_suppression never rearms after)
    if (e.entry == 10439) instData_[329][4] = 3;          // Ramstein (STR_RAMSTEIN DONE, also set by ekDied3)
    if (e.entry == 15517) instData_[531][15517] = 3;      // Ouro
    if (e.entry == 11143) instData_[329][7] = 3;          // Postmaster Malown
    if (kdMap(inst_.map)) { kdDied(e, nowMs); return; }
    if (ekMap(inst_.map)) ekDied(e, nowMs);
    if (inst_.map == 533) naxxDied(e, nowMs);
    if (inst_.map == 531) {
        aqDied(e, nowMs);
        if (e.entry == 15517 && e.summoned) { instanceDone_[inst_.map].push_back(15517); scriptedBossDied_.push_back(15517); }   // Ouro's lockout
    }
    if (inst_.map == kMapBWL && e.entry == NPC_RAZORGORE && e.guid == inst_.raz) {
        if (inst_.razStage == 2) {   // the eggs broken: he is beaten
            aiSay(e, SAY_RAZ_DEATH, -1, nullptr);
            inst_.razStage = 3;
            if (e.summoned) { instanceDone_[inst_.map].push_back(NPC_RAZORGORE); scriptedBossDied_.push_back(NPC_RAZORGORE); }
        } else if (inst_.razStage <= 1) {   // MortPhaseUn (whenever the eggs are not done): dead too soon - everyone dies, and he is back
            std::vector<Entity*> all;
            if (player_ && player_->alive()) all.push_back(player_);
            for (Entity* b : bots_) if (b && b->alive()) all.push_back(b);
            for (Entity* m : all) castSpell(*m, SPELL_EXPLOSION, m->guid, nullptr, nowMs, true, 0);
            if (data_)
                for (const Spawn& sp : data_->spawns)
                    if (sp.entry == NPC_RAZORGORE && sp.map == kMapBWL)
                        if (Entity* nr = summonCreature(NPC_RAZORGORE, sp.x, sp.y, sp.z, sp.o, 0, nowMs)) inst_.raz = nr->guid;
            inst_.razFailMs = nowMs + 1000;
        }
    }
    if (inst_.map == kMapBWL && e.entry == NPC_NEFARIAN && e.guid == inst_.nefarian) {   // his lockout (a summon: by entry)
        instanceDone_[inst_.map].push_back(NPC_NEFARIAN);
        scriptedBossDied_.push_back(NPC_NEFARIAN);
    }
    if (inst_.map == kMapBWL && (inst_.nefStage == 2 || inst_.nefStage == 3) && e.summoned &&
        (e.entry == NPC_CHROMATIC || std::find(std::begin(kDrakes), std::end(kDrakes), e.entry) != std::end(kDrakes))) {
        ++inst_.drakesKilled;
        inst_.drakeBones.push_back({e.x, e.y, e.z});   // (their bones rise at Nefarian's 20 %)
    }
    if (inst_.map == kMapBWL && e.entry == NPC_NEFARIAN && e.guid == inst_.nefarian) {
        aiSay(e, SAY_NEF_DEATH, -1, nullptr);
        // remainders 55 (SummonedCreatureJustDied): the scepter run resolves - DONE
        // only if a run was active and the champion still holds 8730 incomplete;
        // anything else is FAIL (the desk letter drops instead of the shard)
        const uint32_t run = instData(TYPE_SCEPTER_RUN);
        const bool won = (run == 1 || run == 4) && instData64(24) && player_ &&
                         instData64(24) == player_->guid && questInLog(QUEST_NEFARIUS_CORRUPTION) &&
                         !questComplete(QUEST_NEFARIUS_CORRUPTION) && !questFailed(QUEST_NEFARIUS_CORRUPTION);
        setInstData(TYPE_SCEPTER_RUN, won ? 3 : 2, nowMs);
    }
    if (inst_.map == kMapMC) {
        if (e.entry == 11988 && !e.summoned)   // Golemagg JustDied: KillAdds(false) - the ragers go with him
            for (Entity& x : pool_)
                if (x.used && x.objType == 3 && x.entry == 11672 && x.alive()) x.despawnMs = nowMs + 1;
        if (e.entry == 12099 && !e.summoned) {   // mob_firesworn JustDied (remainders 39)
            auto& adds = inst_.garrAdds;
            adds.erase(std::remove(adds.begin(), adds.end(), e.guid), adds.end());
            const bool forced = std::find(inst_.garrForced.begin(), inst_.garrForced.end(), e.guid) != inst_.garrForced.end();
            auto& fo = inst_.garrForced;
            fo.erase(std::remove(fo.begin(), fo.end(), e.guid), fo.end());
            if (Entity* g = nearestAlive(12057, e.x, e.y, 400.0f)) {   // Garr enrages per dead Firesworn
                ++inst_.garrEnrage;
                if (data_ && data_->spellInfo(19516)) castSpell(*g, 19516, g->guid, nullptr, nowMs, true, 0);
            }
            if (!forced) fireswornEruption(e, false, nowMs);   // a forced explosion already erupted
        }
        if (inst_.stage == 1 && std::find(inst_.domoAdds.begin(), inst_.domoAdds.end(), e.guid) != inst_.domoAdds.end()) {
            // boss_majordomo SummonedCreatureJustDied (remainders 42): every dead add
            // encourages the rest; at half strength they gain Immunity, and the last
            // one is his Champion (with the yell)
            if (Entity* d = entity(inst_.domo)) {
                auto buffAdd = [&](Entity* a, uint32_t spell, uint32_t flags) {
                    // these buffs' implicit targets do not reach a friendly add through
                    // a plain cast (area-enemy/self rows): apply the aura directly
                    if (aiTryCast(*d, a, spell, flags, 100, nowMs) != 0 || !hasAuraFrom(*a, spell))
                        if (const SpellInfo* bs = data_ ? data_->spellInfo(spell) : nullptr)
                            for (int k = 0; k < 3; ++k)
                                if (bs->effect[k] == 6) addEngineAura(*d, *a, *bs, k, effectValue(*d, *bs, k, 0), nowMs, true);
                };
                std::vector<Entity*> left;
                for (uint64_t g : inst_.domoAdds) if (Entity* a = entity(g); a && a->alive()) left.push_back(a);
                for (Entity* a : left) buffAdd(a, SPELL_ENCOURAGEMENT, 0);
                if (left.size() <= 4)
                    for (Entity* a : left) buffAdd(a, SPELL_IMMUNITY, 0x2u | 0x20u);
                if (left.size() == 1) {
                    aiSay(*d, SAY_LAST_ADD, -1, nullptr);
                    buffAdd(left[0], SPELL_CHAMPION, 0x2u);
                }
            }
        }
        if (std::find(std::begin(kRuneBosses), std::end(kRuneBosses), e.entry) != std::end(kRuneBosses) && !e.summoned) {
            if (++inst_.runeBossesDead >= 7 && runesDoused() && !entity(inst_.domo) && !scriptedBossLocked(NPC_RAGNAROS))
                summonMajordomo(scriptedBossLocked(NPC_MAJORDOMO), nowMs);
        }
        if (e.entry == NPC_RAGNAROS && e.guid == inst_.rag) {
            instanceDone_[inst_.map].push_back(NPC_RAGNAROS);
            scriptedBossDied_.push_back(NPC_RAGNAROS);
            for (uint64_t g : inst_.sons) if (Entity* s = entity(g)) if (s->alive()) s->despawnMs = nowMs + 1000;
            inst_.stage = 7;
        }
    }
}

void World::instanceTick(uint32_t nowMs) {
    tickInHouseBosses(nowMs);   // (Chromaggus)
    if (kdMap(inst_.map)) { tickKalimdorDungeons(nowMs); return; }
    if (ekMap(inst_.map)) ekTick(nowMs);
    if (inst_.map == kMapBWL) { tickBlackwingLair(nowMs); return; }
    if (inst_.map == 230 || inst_.map == 329 || inst_.map == 531) { tickDungeonEvents(nowMs); return; }
    if (inst_.map == 533) { tickNaxx(nowMs); return; }
    if (inst_.map == kMapMC) {
        // mob_ancient_core_hound (remainders 42, substituted for Gehennas, already
        // matched in remainders 40): each hound carries one of six random debuffs
        // (12-15 s first, 14-24 s repeat) - the extracted list had only Cone of
        // Fire and Bite, whose timers already matched. Vicious Bite is his melee.
        for (Entity& e : pool_) {
            if (!e.used || e.objType != 3 || !e.alive() || e.entry != 11673 || e.summoned || !e.victim) continue;
            auto& hd = inst_.houndDebuff[e.guid];
            if (!hd.first) {
                static const uint32_t kDebuffs[6] = {19364, 19365, 19366, 19367, 19369, 19372};
                hd = {kDebuffs[rng_.below(6)], 0};
            }
            if (!hd.second) hd.second = nowMs + 12000 + rng_.below(3001);
            if (nowMs >= hd.second && aiTryCast(e, &e, hd.first, 0, 100, nowMs) == 0)
                hd.second = nowMs + 14000 + rng_.below(10001);
        }
        tickLucifron(nowMs);
        tickSulfuron(nowMs);
        tickGolemagg(nowMs);
        tickGarr(nowMs);
        tickGeddon(nowMs);
        tickShazzrah(nowMs);
        Entity* d = entity(inst_.domo);
        if (inst_.stage == 1 && d && d->alive()) {
            // boss_majordomo (remainders 42): the shields go on his adds, not himself;
            // the teleport picks his victim or a random player and resets his threat;
            // Aegis heals him on the pull and under half health; Separation Anxiety
            // keeps the adds near him. (The extracted list carried no spells at all.)
            Brain& b = brain(*d, nowMs);
            auto buffAdd = [&](Entity* a, uint32_t spell, uint32_t flags) {
                // these buffs' implicit targets do not reach a friendly add through
                // a plain cast (area-enemy/self rows): apply the aura directly
                if (aiTryCast(*d, a, spell, flags, 100, nowMs) != 0 || !hasAuraFrom(*a, spell))
                    if (const SpellInfo* bs = data_ ? data_->spellInfo(spell) : nullptr)
                        for (int k = 0; k < 3; ++k)
                        if (bs->effect[k] == 6) addEngineAura(*d, *a, *bs, k, effectValue(*d, *bs, k, 0), nowMs, true);
            };
            if (d->victim) b.inCombat = true;
            if (b.inCombat && !inst_.domoAggro) {
                inst_.domoAggro = true;
                aiSay(*d, SAY_DOMO_AGGRO, -1, nullptr);
                for (uint64_t g : inst_.domoAdds)
                    if (Entity* a = entity(g); a && a->alive())
                        buffAdd(a, SPELL_SEPARATION_ANXIETY, 0x2u | 0x20u);
                aiTryCast(*d, d, SPELL_AEGIS, 0x2u, 100, nowMs);
                inst_.domoReflectAt = nowMs + 30000;
                inst_.domoTeleportAt = nowMs + 10000 + rng_.below(20001);
            }
            if (!b.inCombat && !d->victim && inst_.domoAggro && !d->threatCount) inst_.domoAggro = false;   // Reset: a fresh pull
            if (b.inCombat && d->maxHp && d->hp * 2 < (int32_t)d->maxHp)
                aiTryCast(*d, d, SPELL_AEGIS, 0, 100, nowMs);
            if (b.inCombat && nowMs >= inst_.domoReflectAt) {
                const uint32_t shield = rng_.below(2) ? SPELL_MAGIC_REFLECTION : SPELL_DAMAGE_SHIELD;
                for (uint64_t g : inst_.domoAdds)
                    if (Entity* a = entity(g); a && a->alive()) buffAdd(a, shield, 0);
                inst_.domoReflectAt = nowMs + 30000;
            }
            if (b.inCombat && nowMs >= inst_.domoTeleportAt) {
                Entity* t = nullptr;
                uint32_t spell = SPELL_TELEPORT_TARGET;
                if (rng_.below(2)) {
                    spell = SPELL_TELEPORT_RANDOM;
                    std::vector<Entity*> cand;
                    for (int i = 0; i < d->threatCount; ++i)
                        if (Entity* x = entity(d->threat[i].who); x && x->alive() && (x->self || x->bot)) cand.push_back(x);
                    if (!cand.empty()) t = cand[rng_.below((uint32_t)cand.size())];
                } else if (Entity* v = entity(d->victim); v && (v->self || v->bot)) t = v;
                if (t && aiTryCast(*d, t, spell, 0, 100, nowMs) == 0) {
                    d->threatCount = 0; d->victim = d->target = 0;   // DoResetThreat
                    if (Entity* v = raidVictim()) sendAt(*d, *v);
                    inst_.domoTeleportAt = nowMs + 20000 + rng_.below(10001);
                }
            }
            bool addsAlive = false;
            for (uint64_t g : inst_.domoAdds) if (const Entity* a = entity(g)) addsAlive = addsAlive || a->alive();
            if (!addsAlive) domoYielded(*d, nowMs, false);
        } else if (inst_.stage == 2 && d && nowMs >= inst_.atMs) {
            aiSay(*d, SAY_DEFEAT2, -1, nullptr);
            inst_.stage = 3; inst_.atMs = nowMs + 26000;
        } else if (inst_.stage == 3 && d && nowMs >= inst_.atMs) {
            aiSay(*d, SAY_DEFEAT3, -1, nullptr);   // he teleports away: gone here, waiting in Ragnaros's lair
            d->despawnMs = nowMs + 1;
            inst_.domo = 0;
            summonMajordomo(true, nowMs);
        } else if (inst_.stage == 5 && nowMs >= inst_.atMs) {   // Ragnaros up: Majordomo burns, then the fight
            Entity* r = entity(inst_.rag);
            if (r) aiSay(*r, SAY_ARRIVAL1_RAG, -1, nullptr);
            if (r && d) aiTryCast(*r, d, SPELL_ELEMENTAL_FIRE, 0x2u, 100, nowMs);   // (triggered)
            if (d) d->despawnMs = nowMs + 2500;
            inst_.stage = 6; inst_.atMs = nowMs + 6000;
        } else if (inst_.stage == 6) {
            Entity* r = entity(inst_.rag);
            if (!r || !r->alive()) return;
            // boss_ragnaros (remainders 42): the extracted list cast Magma Blast at a
            // random target every 2.5 s whether anyone was in melee or not, Might of
            // Ragnaros on his victim instead of a random mana user, Wrath with no
            // threat reset or yell, and Emerge Visual every 90 s. Hand-run now.
            kdStripExtracted(*r, SPELL_MAGMA_BLAST, nowMs);
            kdStripExtracted(*r, SPELL_WRATH_RAG, nowMs);
            kdStripExtracted(*r, SPELL_MIGHT_RAG, nowMs);
            kdStripExtracted(*r, SPELL_EMERGE_VISUAL, nowMs);
            Brain& b = brain(*r, nowMs);
            if (r->unitFlags & FLAG_NOT_SELECTABLE && !inst_.submerged && nowMs >= inst_.atMs) {
                aiSay(*r, SAY_ARRIVAL3_RAG, -1, nullptr);
                r->unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_PASSIVE | 0x100u);   // (and IMMUNE_TO_PLAYER, his static flag: Aggro)
                emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
                if (!r->victim) if (Entity* t = raidVictim()) sendAt(*r, *t);   // (SetInCombatWithZone)
                aiTryCast(*r, r, SPELL_MELT_WEAPON, 0x2u | 0x20u, 100, nowMs);          // Aggro auras
                aiTryCast(*r, r, SPELL_ELEMENTAL_FIRE_AURA, 0x2u | 0x20u, 100, nowMs);
                inst_.nextA = nowMs + 180000;   // (submerges three minutes in)
                inst_.ragT[0] = nowMs + 25000 + rng_.below(5001);   // Wrath
                inst_.ragT[1] = nowMs + 10000 + rng_.below(5001);   // Might
                inst_.ragT[2] = nowMs + 2000;                       // Magma Blast
                inst_.ragT[3] = nowMs + 10000 + rng_.below(5001);   // Lava Burst
                inst_.ragT[4] = 0; inst_.ragLavaWave = 0;
                inst_.ragSubmergedOnce = false; inst_.ragMagmaYelled = false;
            }
            if (!inst_.submerged && ((!b.inCombat && !r->victim) || (r->unitFlags & FLAG_NOT_SELECTABLE))) return;
            // Lava Burst waves of three (also while submerged, upstream UpdateLavaBurstAI)
            if (b.inCombat || inst_.submerged) {
                static const float kLava[9][3] = {{812, -821, -232}, {832, -798, -232}, {820, -745, -232},
                                                  {865, -807, -232}, {894, -792, -232}, {874, -839, -232},
                                                  {862, -869, -232}, {827, -873, -231.3f}, {760, -827, -232}};
                auto lavaBurst = [&] {
                    const float* at = kLava[rng_.below(9)];
                    summonObject(178088, at[0], at[1], at[2], 0, 0, nowMs);   // GO_LAVA_BURST
                };
                if (inst_.ragT[3] && nowMs >= inst_.ragT[3]) {
                    lavaBurst();
                    inst_.ragT[3] = nowMs + 15000 + rng_.below(5001);
                    inst_.ragT[4] = nowMs + 2000 + rng_.below(2001);
                    inst_.ragLavaWave = 2;
                } else if (inst_.ragLavaWave && inst_.ragT[4] && nowMs >= inst_.ragT[4]) {
                    lavaBurst();
                    if (--inst_.ragLavaWave) inst_.ragT[4] = nowMs + 2000 + rng_.below(2001);
                    else inst_.ragT[4] = 0;
                }
            }
            if (!inst_.submerged && nowMs >= inst_.nextA) {   // under the lava: the Sons of Flame
                inst_.submerged = true;
                aiSay(*r, inst_.ragSubmergedOnce ? SAY_REINFORCEMENTS2 : SAY_REINFORCEMENTS1, -1, nullptr);
                inst_.ragSubmergedOnce = true;
                aiTryCast(*r, r, SPELL_SUBMERGE_EFFECT, 0x2u, 100, nowMs);
                aiTryCast(*r, r, SPELL_SUBMERGE_VISUAL, 0x2u, 100, nowMs);
                r->unitFlags |= FLAG_NOT_SELECTABLE;
                emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
                b.castingDelay = 0x7FFFFFFF;
                b.meleeAttack = false;
                inst_.sons.clear();
                static const float kSons[8][4] = {{811.448f, -814.058f, -233.177f, 0}, {819.699f, -894.288f, -231.258f, 1.28281f},
                                                  {825.412f, -869.328f, -231.759f, 1.24253f}, {842.542f, -797.822f, -233.340f, 0},
                                                  {866.345f, -891.080f, -231.449f, 2.01042f}, {870.668f, -821.862f, -232.938f, 0},
                                                  {871.282f, -858.217f, -231.855f, 2.46003f}, {887.501f, -791.383f, -231.108f, 3.54988f}};
                for (const auto& at : kSons) {
                    if (Entity* s = summonCreature(NPC_SON_OF_FLAME, at[0], at[1], at[2], at[3], 0, nowMs)) {
                        inst_.sons.push_back(s->guid);
                        // threat copied from Ragnaros, then a random attacker at +90 %
                        for (int i = 0; i < r->threatCount; ++i) addThreat(*s, r->threat[i].who, r->threat[i].value);
                        if (Entity* v = aiTarget(*r, r, 4, 0, 0, nullptr)) {
                            addThreat(*s, v->guid, threatOf(*s, v->guid) * 9 / 10 + 10);
                            s->victim = v->guid;
                        }
                    }
                }
                inst_.nextB = nowMs + 90000;
            } else if (inst_.submerged) {
                bool sons = false;
                for (uint64_t g : inst_.sons) if (const Entity* s = entity(g)) sons = sons || s->alive();
                if (!sons || nowMs >= inst_.nextB) {   // back up (early when the Sons are dead)
                    inst_.submerged = false;
                    removeAurasOf(*r, SPELL_SUBMERGE_VISUAL, nowMs);
                    removeAurasOf(*r, SPELL_SUBMERGE_EFFECT, nowMs);
                    aiTryCast(*r, r, SPELL_EMERGE_VISUAL, 0, 100, nowMs);
                    r->unitFlags &= ~FLAG_NOT_SELECTABLE;
                    emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
                    b.castingDelay = 0;
                    b.meleeAttack = true;
                    inst_.nextA = nowMs + 180000;
                    inst_.ragT[2] = nowMs + 3000;   // Magma Blast grace on emerge
                    inst_.ragMagmaYelled = false;
                }
            }
            if (!inst_.submerged && b.inCombat && r->victim) {
                // Wrath of Ragnaros: knockback, threat reset, yell
                if (nowMs >= inst_.ragT[0] && aiTryCast(*r, r, SPELL_WRATH_RAG, 0, 100, nowMs) == 0) {
                    r->threatCount = 0; r->victim = r->target = 0;
                    if (Entity* v = raidVictim()) sendAt(*r, *v);
                    aiSay(*r, SAY_WRATH, -1, nullptr);
                    inst_.ragT[0] = nowMs + 25000 + rng_.below(5001);
                }
                // Might of Ragnaros: a random mana user, not his victim
                if (nowMs >= inst_.ragT[1]) {
                    std::vector<Entity*> mana;
                    if (player_ && player_->alive() && player_->powerType == 0) mana.push_back(player_);
                    for (Entity* m : bots_) if (m && m->alive() && m->powerType == 0) mana.push_back(m);
                    if (!mana.empty()) {
                        Entity* t = mana[rng_.below((uint32_t)mana.size())];
                        if (aiTryCast(*r, t, SPELL_MIGHT_RAG, 0, 100, nowMs) == 0) {
                            inst_.ragT[1] = nowMs + 9000 + rng_.below(5001);
                            if (rng_.below(2)) aiSay(*r, SAY_HAND, -1, nullptr);
                        }
                    }
                }
                // Magma Blast only when nobody is in melee reach (3 s grace after)
                bool melee = false;
                auto inReach = [&](Entity* x) {
                    return x && x->alive() && std::hypot(x->x - r->x, x->y - r->y) <= 10.0f;
                };
                melee = inReach(player_);
                for (Entity* m : bots_) melee = melee || inReach(m);
                if (melee) {
                    if (inst_.ragMagmaYelled) { inst_.ragMagmaYelled = false; inst_.ragT[2] = nowMs + 3000; }
                } else if (nowMs >= inst_.ragT[2]) {
                    Entity* t = aiTarget(*r, r, 4, 0, 0, nullptr);
                    if (t && aiTryCast(*r, t, SPELL_MAGMA_BLAST, 0, 100, nowMs) == 0) {
                        inst_.ragMagmaYelled = true;
                        inst_.ragT[2] = nowMs + 2500;
                    }
                }
            }
        }
        return;
    }
    if (inst_.map == kMapOnyxia) {
        // Remainders 55 (instance_onyxia_lair OnObjectCreate): each Whelp Spawner
        // (176510, an invisible generic in the egg pits) casts Summon Whelp 17646 -
        // stepping into the eggs hatches whelps, in any phase, pulled or not. The
        // shipped pack carries the template but zero spawns (the exporter's
        // no-model filter dropped them; fixed for the bundle rebuild), so until
        // then the two cave mouths stand in: inside 10 yd (the spell's range) a
        // whelp hatches every 2 s (its cast time), 2 min life (its duration).
        {
            if (inst_.onyEggSpawners < 0) {
                inst_.onyEggSpawners = 0;
                if (data_) for (const GoSpawn& sp : data_->goSpawns)
                    if (sp.entry == 176510 && sp.map == kMapOnyxia) { inst_.onyEggSpawners = 1; break; }
            }
            auto hatch = [&](float x, float y, float z, Entity* who) {
                if (Entity* w = summonCreature(NPC_ONYXIAN_WHELP, x, y, z, 0, 120000, nowMs)) {
                    inst_.onyWhelps.push_back(w->guid);
                    if (who) sendAt(*w, *who);
                }
            };
            auto nearWho = [&](float x, float y, float z) -> Entity* {
                auto near = [&](Entity* e) {
                    return e && e->alive() && std::hypot(e->x - x, e->y - y) <= 10.0f && std::fabs(e->z - z) <= 10.0f;
                };
                if (near(player_)) return player_;
                for (Entity* b : bots_) if (near(b)) return b;
                return nullptr;
            };
            if (inst_.onyEggSpawners) {
                for (Entity& g : goPool_) {
                    if (!g.used || g.entry != 176510 || nowMs < g.goCooldownMs) continue;
                    if (Entity* who = nearWho(g.x, g.y, g.z)) {
                        hatch(g.x, g.y, g.z, who);
                        const uint32_t respawn = data_ && g.goSpawn >= 0 && (size_t)g.goSpawn < data_->goSpawns.size()
                                                     ? data_->goSpawns[(size_t)g.goSpawn].respawnMs : 120000;
                        g.goCooldownMs = nowMs + std::max(120000u, respawn);
                    }
                }
            } else {
                for (int c = 0; c < 2; ++c) {
                    if (nowMs < inst_.onyEggAt[c]) continue;
                    if (Entity* who = nearWho(kWhelpCaves[c][0], kWhelpCaves[c][1], kWhelpCaves[c][2])) {
                        hatch(kWhelpCaves[c][0], kWhelpCaves[c][1], kWhelpCaves[c][2], who);
                        inst_.onyEggAt[c] = nowMs + 2000;
                    }
                }
            }
        }
        Entity* o = nullptr;
        for (Entity& e : pool_) if (e.used && e.objType == 3 && e.entry == NPC_ONYXIA) { o = &e; break; }
        if (!o || !o->alive()) return;
        Brain& b = brain(*o, nowMs);
        auto seedGround = [&](bool landing) {   // boss_onyxia Reset / landing timers
            inst_.t[0] = nowMs + (landing ? 10000 : 10000) + rng_.below(landing ? 5000 : 10000);   // Flame Breath
            inst_.t[1] = nowMs + 2000 + rng_.below(3000);                                          // Cleave 2-5 s
            inst_.t[2] = nowMs + 10000 + rng_.below(10000);                                        // Wing Buffet
            inst_.onyKnockAt = nowMs + (landing ? 10000 : 15000) + rng_.below(landing ? 10000 : 10000);  // Knock Away
            inst_.t[3] = nowMs + 5000;                                                             // Tail Sweep (then fixed 3.5 s)
        };
        // Remainders 50 (boss_onyxia): the 58 yd aggro-radius check every second
        // (her chamber's front never sent MoveInLineOfSight upstream), stealth
        // stripped on the pull; dead Onyxian Warders stand again on the aggro.
        if (!b.inCombat && !o->victim && nowMs >= inst_.onyAggroAt) {
            inst_.onyAggroAt = nowMs + 1000;
            Entity* who = nullptr;
            auto inRange = [&](Entity* e) {
                if (!e || !e->alive() || (e->unitFlags & 0x02000000u)) return false;
                const float dx = e->x - o->x, dy = e->y - o->y, dz = e->z - o->z;
                return dx * dx + dy * dy + dz * dz <= 58.0f * 58.0f;
            };
            if (inRange(player_)) who = player_;
            else for (Entity* bt : bots_) if (inRange(bt)) { who = bt; break; }
            if (who) {
                for (uint32_t st : {1784u, 1785u, 1786u, 1787u, 5215u, 6783u, 9913u}) removeAurasOf(*who, st, nowMs);
                sendAt(*o, *who);
            }
        }
        if (!b.inCombat && !o->victim) {   // (a reset: on the ground, phase 1, whelps gone, timers reseeded)
            if (inst_.onyPhase != 1 || inst_.onyOn) {
                if (inst_.onyPhase == 2) { setPosition(*o, inst_.groundX, inst_.groundY, inst_.groundZ, o->o); o->netMoveState = 1; }
                inst_.onyPhase = 1; b.combatMovement = true; b.meleeAttack = true;
                b.scriptMove = 0; inst_.onyPoint = 7; inst_.onyBreathAt = 0;
                if (inst_.onyBaseSpeed > 0) o->speed = inst_.onyBaseSpeed;
                for (uint64_t g : inst_.onyWhelps) if (Entity* w = entity(g)) w->despawnMs = nowMs + 1;
                inst_.onyWhelps.clear(); inst_.onyWhelpLeft = 0;
                seedGround(false);
                inst_.onyOn = false;
            }
            return;
        }
        if (!inst_.onyOn) {   // the pull (Reset timers, not all at once)
            inst_.onyOn = true; seedGround(false);
            if (data_)   // Aggro: dead warders within 200 yd respawn (from their spawns;
                for (const Spawn& sp : data_->spawns) {   // a dead warder's entity may be recycled)
                    if (sp.map != kMapOnyxia || sp.entry != 12129 ||
                        std::hypot(sp.x - o->x, sp.y - o->y) >= 200.0f) continue;
                    bool standing = false;
                    for (const Entity& e : pool_)
                        if (e.used && e.objType == 3 && e.alive() && e.entry == 12129 &&
                            std::hypot(e.x - sp.x, e.y - sp.y) < 30.0f) standing = true;
                    if (!standing) summonCreature(12129, sp.x, sp.y, sp.z, sp.o, 0, nowMs);
                }
        }
        // Remainders 50: the leash (x < -95, checked every 3.5 s, she evades) and
        // the out-of-reach summon (victim to the chamber centre every 3 s: airborne
        // and still when the victim is past x -105, on the ground past 90 yd).
        if (nowMs >= inst_.onyLeashAt) {
            inst_.onyLeashAt = nowMs + 3500;
            if (o->x < -95.0f) { aiEnterEvade(*o, b, nowMs); return; }
        }
        if (nowMs >= inst_.onySummonAt) {
            inst_.onySummonAt = nowMs + 3000;
            if (Entity* v = entity(o->victim)) {
                const bool summon = inst_.onyPhase == 2 ? v->x < -105.0f
                                                        : std::hypot(v->x - o->x, v->y - o->y) > 90.0f;
                if (summon) {
                    if (v == player_) teleport_ = Teleport{inst_.map, -12.866907f, -216.626007f, -88.057808f, 0.0f, true};
                    else setPosition(*v, -12.866907f, -216.626007f, -88.057808f, 0.0f);
                }
            }
        }
        const float hpPct = o->maxHp ? (float)std::max<int32_t>(0, o->hp) * 100.0f / (float)o->maxHp : 100.0f;
        auto due = [&](uint32_t at) { return nowMs >= at; };
        auto rearm = [&](uint32_t& at, uint32_t lo, uint32_t hi) { at = nowMs + lo + (hi > lo ? rng_.below(hi - lo) : 0); };
        Entity* victim = entity(o->victim);
        if (inst_.onyPhase == 1 && hpPct < 65.0f) {   // takes off
            inst_.onyPhase = 2;
            aiSay(*o, SAY_ONY_PHASE2, -1, nullptr);
            b.combatMovement = false; b.meleeAttack = false;
            o->moving = false;
            inst_.groundX = o->x; inst_.groundY = o->y; inst_.groundZ = o->z;
            o->homeX = inst_.groundX; o->homeY = inst_.groundY; o->homeZ = inst_.groundZ;
            // remainders 53 (boss_onyxia PhaseTwo/DoMovement): she flies the
            // eight lane points - north first, a move every 15-25 s, 35 %
            // clockwise, 35 % counter, 30 % Deep Breath across to the
            // opposite point. She used to hover where she took off and
            // breathe in place every 35-45 s.
            if (inst_.onyBaseSpeed <= 0) inst_.onyBaseSpeed = o->speed;
            o->speed = inst_.onyBaseSpeed * 1.28571f;   // ONYXIA_NORMAL_SPEED
            inst_.onyPoint = 7; inst_.onyBreathAt = 0;
            o->z = kOnyLanes[7].z;
            b.scriptMove = 1; b.scriptX = kOnyLanes[7].x; b.scriptY = kOnyLanes[7].y;
            inst_.onyMoveAt = nowMs + 20000;   // m_uiMovementTimer (Reset)
            inst_.t[5] = nowMs + 3000; inst_.t[6] = 0;   // Fireball (Reset), no breath timer of its own
            inst_.onyWhelpAt = nowMs + 5000; inst_.onyWhelpLeft = 16;   // first wave: 16, a pair a second
            inst_.t[7] = 0;
        } else if (inst_.onyPhase == 2 && hpPct < 40.0f) {   // lands: threat reset, immediate roar, reseeded timers
            inst_.onyPhase = 3;
            aiSay(*o, SAY_ONY_PHASE3, -1, nullptr);
            setPosition(*o, inst_.groundX, inst_.groundY, inst_.groundZ, o->o);
            o->netMoveState = 1;
            b.scriptMove = 0; inst_.onyBreathAt = 0;
            if (inst_.onyBaseSpeed > 0) o->speed = inst_.onyBaseSpeed;
            b.combatMovement = true; b.meleeAttack = true;
            for (int i = 0; i < o->threatCount; ++i) { o->threat[i].value = 0; o->threat[i].temp = 0; }
            if (victim) addThreat(*o, victim->guid, 1);
            aiTryCast(*o, o, SPELL_BELLOWING_ROAR, 0x2u, 100, nowMs);
            inst_.t[4] = nowMs + 15000 + rng_.below(15000);
            seedGround(true);
            inst_.onyWhelpAt = nowMs + 1000 + rng_.below(9000); inst_.onyWhelpLeft = 0;   // P3 trickle
        }
        auto summonWhelp = [&](int cave, uint32_t despawnMs) {
            const float* c = kWhelpCaves[cave & 1];
            if (Entity* w = summonCreature(NPC_ONYXIAN_WHELP, c[0], c[1], c[2], 0, despawnMs, nowMs)) {
                inst_.onyWhelps.push_back(w->guid);
                if (Entity* t = aiTarget(*o, o, 4, 0, 0, nullptr)) sendAt(*w, *t);
            }
        };
        if (inst_.onyPhase == 2) {
            // remainders 53: the movement timer (DoMovement) - step to the
            // next lane point, or Deep Breath: emote, the lane's breath
            // spell, five seconds facing the far point, then across at
            // breath speed with the egg pits heated
            if (inst_.onyBreathAt && nowMs >= inst_.onyBreathAt) {
                inst_.onyBreathAt = 0;
                o->speed = inst_.onyBaseSpeed * 3.0f;   // ONYXIA_BREATH_SPEED
                const OnyLane& dest = kOnyLanes[inst_.onyPoint];
                o->z = dest.z;
                b.scriptMove = 1; b.scriptX = dest.x; b.scriptY = dest.y;
                aiTryCast(*o, o, 22191, 0x2u, 100, nowMs);   // Heated Ground east
                aiTryCast(*o, o, 22197, 0x2u, 100, nowMs);   // Heated Ground west
            } else if (!inst_.onyBreathAt && nowMs >= inst_.onyMoveAt) {
                const uint32_t roll = rng_.below(100);
                if (roll < 70) {   // clockwise / counter-clockwise one point
                    inst_.onyPoint = (inst_.onyPoint + (roll < 35 ? 1 : 7)) % 8;
                    o->speed = inst_.onyBaseSpeed * 1.28571f;
                    const OnyLane& dest = kOnyLanes[inst_.onyPoint];
                    o->z = dest.z;
                    b.scriptMove = 1; b.scriptX = dest.x; b.scriptY = dest.y;
                    rearm(inst_.onyMoveAt, 15000, 25000);
                    inst_.t[5] = nowMs + 5000;
                } else {   // Deep Breath to the opposite point
                    aiSay(*o, 7213, -1, nullptr);   // EMOTE_BREATH
                    aiTryCast(*o, o, kOnyLanes[inst_.onyPoint].spell, 0x2u, 100, nowMs);
                    inst_.onyPoint = (inst_.onyPoint + 4) % 8;
                    const OnyLane& dest = kOnyLanes[inst_.onyPoint];
                    o->o = std::atan2(dest.y - o->y, dest.x - o->x);
                    o->target = 0;
                    b.scriptMove = 2; o->moving = false;   // holds while casting
                    inst_.onyBreathAt = nowMs + 5000;
                    rearm(inst_.onyMoveAt, 20000, 25000);
                    inst_.t[5] = nowMs + 10000;
                }
            }
            // Fireball: fixed 3 s at her victim, wiping that target's threat
            // (rotates around the raid) - only stopped, not mid-move or
            // mid-breath, and not within 3.5 s of the next move (upstream)
            if (victim && due(inst_.t[5]) && b.scriptMove != 1 && !inst_.onyBreathAt &&
                inst_.onyMoveAt > nowMs + 3500 && aiTryCast(*o, victim, SPELL_FIREBALL, 0, 100, nowMs) == 0) {
                inst_.t[5] = nowMs + 3000;
                for (int i = 0; i < o->threatCount; ++i)
                    if (o->threat[i].who == victim->guid) { o->threat[i].value = 0; o->threat[i].temp = 0; }
            }
            if (nowMs >= inst_.onyWhelpAt) {
                if (inst_.onyWhelpLeft > 0) {   // a pair a second until the wave count is met
                    summonWhelp(0, 300000); summonWhelp(1, 300000);
                    inst_.onyWhelpLeft -= 2;
                    inst_.onyWhelpAt = nowMs + 1000;
                    if (inst_.onyWhelpLeft <= 0) inst_.t[7] = nowMs + 30000;   // then a 30 s pause
                } else if (inst_.t[7] && nowMs >= inst_.t[7]) {
                    inst_.onyWhelpLeft = 5 + (int)rng_.below(3);   // later waves 5-7 (pairs overshoot)
                    if (inst_.onyWhelpLeft & 1) ++inst_.onyWhelpLeft;
                    inst_.onyWhelpAt = nowMs;
                    inst_.t[7] = 0;
                }
            }
            return;
        }
        // on the ground (1 and 3): both Wing Buffet and Knock Away run in both phases
        const bool meleeReach = victim && std::hypot(victim->x - o->x, victim->y - o->y) <= 12.0f;
        if (victim && due(inst_.t[0]) && aiTryCast(*o, victim, SPELL_FLAMEBREATH, 0, 100, nowMs) == 0) rearm(inst_.t[0], 10000, 20000);
        if (victim && due(inst_.t[1]) && aiTryCast(*o, victim, SPELL_CLEAVE, 0, 100, nowMs) == 0) rearm(inst_.t[1], 2000, 5000);
        if (victim && meleeReach && due(inst_.t[2]) && aiTryCast(*o, victim, SPELL_WINGBUFFET, 0, 100, nowMs) == 0) rearm(inst_.t[2], 15000, 30000);
        if (victim && meleeReach && due(inst_.onyKnockAt) && aiTryCast(*o, victim, SPELL_KNOCK_AWAY, 0, 100, nowMs) == 0) {
            rearm(inst_.onyKnockAt, 15000, 30000);
            for (int i = 0; i < o->threatCount; ++i)   // modifyThreatPercent(victim, -25)
                if (o->threat[i].who == victim->guid) { o->threat[i].value = o->threat[i].value * 3 / 4; o->threat[i].temp = o->threat[i].temp * 3 / 4; }
        }
        if (due(inst_.t[3]) && aiTryCast(*o, o, SPELL_TAILSWEEP, 0, 100, nowMs) == 0) inst_.t[3] = nowMs + 3500;
        if (inst_.onyPhase == 3) {
            if (due(inst_.t[4]) && aiTryCast(*o, o, SPELL_BELLOWING_ROAR, 0x2u, 100, nowMs) == 0) rearm(inst_.t[4], 15000, 30000);
            if (nowMs >= inst_.onyWhelpAt) {   // one whelp at a random cave every 1-10 s
                summonWhelp((int)rng_.below(2), 120000);
                inst_.onyWhelpAt = nowMs + 1000 + rng_.below(9000);
            }
        }
    }
}

// ---------------------------------------------------------------- batch I: dungeon and AQ events (ScriptDev)
//   Blackrock Depths' Ring of Law (at_ring_of_law, npc_grimstone): the arena, entered - waves of beasts, then one of six
//     champions; Stratholme: Ramstein when the slaughterhouse's abominations are dead (instance_stratholme), the
//     postboxes (go_stratholme_postbox: three postmen each, the Postmaster at the third); Ahn'Qiraj: the Ouro Spawner
//     (npc_ouro_spawner: Ouro rises at 25 yd), C'Thun (the Eye first; the body, out of reach till then, fights after)
namespace {
constexpr uint32_t kMapBRD = 230, kMapStrat = 329, kMapAQ40 = 531;
constexpr uint32_t AT_RING_OF_LAW = 1526;
constexpr uint32_t kRingMob[6] = {8925, 8926, 8927, 8928, 8933, 8932}, kRingBoss[6] = {9027, 9028, 9029, 9030, 9031, 9032};
constexpr uint32_t NPC_RAMSTEIN = 10439, NPC_BILE_SPEWER = 10416, NPC_VENOM_BELCHER = 10417, NPC_POSTMAN = 11142,
                   NPC_MALOWN = 11143, NPC_OURO = 15517, NPC_OURO_SPAWNER = 15957, NPC_CTHUN = 15727, NPC_EYE_OF_CTHUN = 15589;
constexpr uint32_t kPostboxes[6] = {176346, 176349, 176350, 176351, 176352, 176353};
constexpr uint32_t kRingDone = 0xF0000001u, kPostmasterDone = 0xF0000002u;
}  // namespace

bool World::instanceFlag(uint32_t f) const { return scriptedBossLocked(f); }
void World::setInstanceFlag(uint32_t f) { if (!instanceFlag(f)) instanceDone_[inst_.map].push_back(f); }

bool World::allSpawnsDead(uint32_t entry) const {
    if (!data_) return false;
    bool any = false;
    for (uint32_t i = 0; i < data_->spawns.size(); ++i) {
        const Spawn& sp = data_->spawns[i];
        if (sp.entry != entry || sp.map != inst_.map) continue;
        any = true;
        const bool deadNow = (i < spawnRespawnAt_.size() && spawnRespawnAt_[i] && now_ < spawnRespawnAt_[i]) || lockedSpawns.count(i);
        if (deadNow) continue;
        bool corpse = false;
        for (const Entity& e : pool_) if (e.used && e.objType == 3 && !e.summoned && e.entry == entry && (e.guid & 0xFFFFFF) == i + 1) corpse = e.dead;
        if (!corpse) return false;
    }
    return any;
}

void World::dungeonEventObject(Entity& go, uint32_t nowMs) {
    if (kdMap(inst_.map)) { kdObjectUse(go, nowMs); return; }
    if (ekMap(inst_.map)) ekObjectUse(go, nowMs);
    if (inst_.map == kMapMC) { mcRuneUsed(go, nowMs); return; }
    if (inst_.map == 469 && go.entry == 177808) { inst_.orbUse = true; return; }   // the Orb of Domination (at the next tick: after the use itself)
    if (!player_ || inst_.map != kMapStrat) return;
    if (std::find(std::begin(kPostboxes), std::end(kPostboxes), go.entry) == std::end(kPostboxes) || instanceFlag(kPostmasterDone) || instData_[kMapStrat][7] == 3) return;
    if (std::find(inst_.postboxes.begin(), inst_.postboxes.end(), go.entry) != inst_.postboxes.end()) return;
    inst_.postboxes.push_back(go.entry);
    for (int k = 0; k < 3; ++k) {
        const float a = (float)k * 2.1f;
        if (Entity* m = summonCreature(NPC_POSTMAN, player_->x + std::cos(a) * 5.0f, player_->y + std::sin(a) * 5.0f, player_->z, a, 0, nowMs)) sendAt(*m, *player_);
    }
    if (inst_.postboxes.size() >= 3) {
        if (Entity* pm = summonCreature(NPC_MALOWN, 3681.64f, -3504.43f, 135.951f, 2.42968f, 0, nowMs)) sendAt(*pm, *player_);
        setInstanceFlag(kPostmasterDone);
    }
}

void World::dungeonEventAreaTrigger(uint32_t id, uint32_t nowMs) {
    if (kdMap(inst_.map)) { kdAreaTrigger(id, nowMs); return; }
    if (ekMap(inst_.map)) ekAreaTrigger(id, nowMs);
    if (inst_.map == kMapAQ40) { cthunAreaTrigger(id, nowMs); return; }
    if (id != AT_RING_OF_LAW || inst_.map != kMapBRD || inst_.ringStage || instanceFlag(kRingDone) || !player_ || !player_->alive()) return;
    inst_.ringStage = 1;
    inst_.ringMs = nowMs + 3000;
    inst_.ringMob = kRingMob[rng_.below(6)];
    // High Justice Grimstone on his balcony (npc_grimstone): his lines through the event
    if (Entity* g = summonCreature(10096, 625.559f, -205.618f, -52.735f, 2.609f, 0, nowMs)) {
        inst_.grimstone = g->guid;
        g->faction = 35; g->npcFlags = 0;
        g->unitFlags |= 0x2u;
        brain(*g, nowMs).combatMovement = false; brain(*g, nowMs).meleeAttack = false;
        aiSay(*g, 5441, -1, nullptr);   // SAY_GRIMSTONE_ARENA1
    }
}

void World::tickDungeonEvents(uint32_t nowMs) {
    if (inst_.map == kMapBRD && inst_.ringStage) {
        if (nowMs < inst_.ringMs) return;
        auto mob = [&](int n) {
            for (int k = 0; k < n; ++k)
                if (Entity* m = summonCreature(inst_.ringMob, 608.960f + (float)k, -235.322f, -53.907f, 1.857f, 0, nowMs)) {
                    inst_.ringAdds.push_back(m->guid);
                    if (Entity* t = raidVictim()) sendAt(*m, *t);
                }
        };
        // the waves (npc_grimstone: 1, 2, 1, a new kind, 1, 2, 1), then the champion once they are all down
        static const int kWave[8] = {0, 1, 2, 1, 1, 2, 1, 0};
        static const uint32_t kGap[8] = {0, 3000, 4000, 12000, 3000, 4000, 3000, 0};
        if (inst_.ringStage >= 1 && inst_.ringStage <= 6) {
            if (inst_.ringStage == 4) inst_.ringMob = kRingMob[rng_.below(6)];
            if (Entity* g = entity(inst_.grimstone)) { if (inst_.ringStage == 1) aiSay(*g, 5442, -1, nullptr); if (inst_.ringStage == 4) aiSay(*g, 5443, -1, nullptr); }
            mob(kWave[inst_.ringStage]);
            inst_.ringMs = nowMs + kGap[inst_.ringStage + 1 < 8 ? inst_.ringStage + 1 : 7];
            ++inst_.ringStage;
            return;
        }
        if (inst_.ringStage == 7) {
            for (uint64_t g : inst_.ringAdds) if (const Entity* a = entity(g)) if (a->alive()) { inst_.ringMs = nowMs + 1000; return; }
            if (Entity* g = entity(inst_.grimstone)) { aiSay(*g, 5444, -1, nullptr); aiSay(*g, 5445, -1, nullptr); }
            if (inst_.theldren == 1) {   // SummonRingBoss with the Banner of Provocation down: Theldren, a healer and three more
                static const uint32_t kHealers[2] = {16053, 16055}, kDps[6] = {16058, 16051, 16052, 16049, 16050, 16054};
                if (Entity* hl = summonCreature(kHealers[rng_.below(2)], 644.300f + 3, -175.989f - 1, -53.739f - 1, 3.418f, 0, nowMs)) {
                    inst_.ringAdds.push_back(hl->guid);
                    if (Entity* t = raidVictim()) sendAt(*hl, *t);
                }
                for (int i = 0; i < 3; ++i)
                    if (Entity* d = summonCreature(kDps[rng_.below(6)], 644.300f + 1.5f, -175.989f - 3 + 3 * i, -53.739f, 3.418f, 0, nowMs)) {
                        inst_.ringAdds.push_back(d->guid);
                        if (Entity* t = raidVictim()) sendAt(*d, *t);
                        if (d->entry == 16052)   // npc_malgen_longspear EnterCombat: his pet, Gnashjaw
                            if (Entity* pet = summonCreature(16095, d->x, d->y, d->z, 0, 0, nowMs))
                                if (Entity* t = raidVictim()) sendAt(*pet, *t);
                    }
                if (Entity* b = summonCreature(16059, 644.300f, -175.989f, -53.739f, 3.418f, 0, nowMs)) {
                    inst_.ringBoss = b->guid;
                    if (Entity* t = raidVictim()) sendAt(*b, *t);
                }
            } else if (Entity* b = summonCreature(kRingBoss[rng_.below(6)], 644.300f, -175.989f, -53.739f, 3.418f, 0, nowMs)) {
                inst_.ringBoss = b->guid;
                if (Entity* t = raidVictim()) sendAt(*b, *t);
            }
            inst_.ringStage = 8;
            inst_.ringMs = nowMs + 1000;
            return;
        }
        const Entity* b = entity(inst_.ringBoss);
        bool addsUp = false;
        if (inst_.theldren == 1) for (uint64_t g : inst_.ringAdds) if (const Entity* a = entity(g)) addsUp = addsUp || a->alive();
        if ((!b || !b->alive()) && !addsUp) {
            setInstanceFlag(kRingDone); inst_.ringStage = 0;
            if (inst_.theldren == 1) {   // DATA_THELDREN DONE: the kill credit for The Challenge, the Arena Spoils
                inst_.theldren = 2;
                questCredit(16166, 0);
                for (uint32_t i = 0; data_ && i < data_->goSpawns.size() && i < goEnabled_.size(); ++i)
                    if (data_->goSpawns[i].entry == 181074 && data_->goSpawns[i].map == kMapBRD) goEnabled_[i] = 1;
            }
            if (Entity* g = entity(inst_.grimstone)) { aiSay(*g, 5446, -1, nullptr); aiTryCast(*g, g, 6422, 0x2u, 100, nowMs); g->despawnMs = nowMs + 2000; }   // (he teleports away)
        }
        else inst_.ringMs = nowMs + 1000;
        if (!raidVictim()) inst_.ringStage = 0;   // (a wipe: the arena again)
        return;
    }
    if (inst_.map == kMapStrat && nowMs >= inst_.checkMs) {
        inst_.checkMs = nowMs + 2000;
        if (!instanceFlag(NPC_RAMSTEIN) && instData_[kMapStrat][4] != 3 && allSpawnsDead(NPC_BILE_SPEWER) && allSpawnsDead(NPC_VENOM_BELCHER)) {
            setInstanceFlag(NPC_RAMSTEIN);
            if (Entity* r = summonCreature(NPC_RAMSTEIN, 4032.35f, -3380.567f, 119.739571f, 4.7614f, 0, nowMs))
                if (Entity* t = raidVictim()) sendAt(*r, *t);
        }
        return;
    }
    if (inst_.map == kMapAQ40 && player_) {
        if (inst_.ouroWiped) {   // RestoreOuroSpawnTrigger: the spawner waits again
            inst_.ouroWiped = false;
            auto& d = instanceDone_[inst_.map];
            d.erase(std::remove(d.begin(), d.end(), NPC_OURO), d.end());
        }
        if (!instanceFlag(NPC_OURO) && instData_[kMapAQ40][NPC_OURO] != 3 && !scriptedBossLocked(NPC_OURO) && !entity(inst_.aq.ouro))
            if (Entity* sp = nearestAlive(NPC_OURO_SPAWNER, player_->x, player_->y, 25.0f)) {
                setInstanceFlag(NPC_OURO);
                if (Entity* o = summonCreature(NPC_OURO, sp->x, sp->y, sp->z, sp->o, 0, nowMs)) {
                    inst_.aq.ouro = o->guid;
                    aiTryCast(*o, o, 26262, 0x2u, 100, nowMs);   // Birth
                    if (Entity* t = raidVictim()) sendAt(*o, *t);
                }
            }
        tickCthunWhispers(nowMs);
        tickCthun(nowMs);
        tickAQ(nowMs);
    }
}

// ---- C'Thun (boss_cthun.cpp, instance_temple_of_ahnqiraj's stomach)
//   Phase 1, the Eye: Eye Beam every 3 s on someone; every 45 s Dark Glare - 38 s of a beam sweeping round the room;
//   a Claw Tentacle by someone every 5 s, a ring of eight Eye Tentacles every 45 s. The Eye dead: the body emerges
//   (4 + 8 s) under its Carapace; Giant Claw / Giant Eye Tentacles every 60 s, the ring every 30 s, every 10 s someone
//   swallowed (3.25 s, then the stomach: Digestive Acid stacking every 5 s, two Flesh Tentacles). Both Flesh Tentacles
//   dead: weakened for 45 s (he can be hurt), then the Carapace again and two new Flesh Tentacles. Out of the stomach:
//   the trigger on its floor throws you up to the middle of the room 3 s later.
namespace {
constexpr uint32_t NPC_EYE_TENTACLE = 15726, NPC_CLAW_TENTACLE = 15725, NPC_GIANT_CLAW = 15728, NPC_GIANT_EYE = 15334,
                   NPC_FLESH_TENTACLE = 15802;
constexpr uint32_t SPELL_EYE_BEAM = 26134, SPELL_DARK_GLARE = 26029, SPELL_MIND_FLAY_T = 26143, SPELL_HAMSTRING_T = 26141,
                   SPELL_RUPTURE_PHYS = 26139, SPELL_RUPTURE_NATURE = 26478, SPELL_THRASH = 3391, SPELL_GROUND_TREMOR = 6524,
                   SPELL_CTHUN_VULNERABLE = 26235, SPELL_DIGESTIVE_ACID = 26476, SPELL_EXIT_STOMACH = 26230;
constexpr int32_t EMOTE_WEAKENED = 11476;
constexpr uint32_t AT_STOMACH_GROUND = 4033, AT_STOMACH_AIR = 4034;
constexpr float kStomachPort[4] = {-8562.0f, 2037.0f, -96.0f, 5.05f};
constexpr float kCthunCenter[3] = {-8578.0f, 1986.8f, 100.4f};
constexpr float kFleshPos[2][4] = {{-8571.0f, 1990.0f, -98.0f, 1.22f}, {-8525.0f, 1994.0f, -98.0f, 2.12f}};
constexpr float kEyeTentaclePos[8][3] = {
    {-8547.269531f, 1986.939941f, 100.490351f}, {-8556.047852f, 2008.144653f, 100.598129f}, {-8577.246094f, 2016.939941f, 100.320351f},
    {-8598.457031f, 2008.178467f, 100.320351f}, {-8607.269531f, 1986.987671f, 100.490351f}, {-8598.525391f, 1965.769043f, 100.490351f},
    {-8577.340820f, 1956.940063f, 100.536636f}, {-8556.115234f, 1965.667725f, 100.598129f}};
}  // namespace

void World::removeAurasOf(Entity& e, uint32_t spell, uint32_t nowMs) {
    auto it = spellState_.find(e.guid);
    if (it == spellState_.end()) return;
    for (int i = it->second.auraCount - 1; i >= 0; --i) if (it->second.auras[i].spell == spell) removeEngineAura(e, i, false, nowMs);
}

bool World::inStomach(uint64_t g) const {
    for (const auto& s : inst_.stomach) if (s.guid == g) return true;
    return false;
}

Entity* World::cthunVictim() {   // SelectRandomAliveNotStomach
    std::vector<Entity*> v;
    if (player_ && player_->alive() && !inStomach(player_->guid)) v.push_back(player_);
    for (Entity* b : bots_) if (b && b->alive() && !inStomach(b->guid)) v.push_back(b);
    return v.empty() ? nullptr : v[rng_.below((uint32_t)v.size())];
}

void World::cthunTentacle(uint32_t entry, float x, float y, float z, Entity* at, uint32_t nowMs) {
    Entity* t = summonCreature(entry, x, y, z, 0, 0, nowMs);
    if (!t) return;
    Brain& b = brain(*t, nowMs);
    b.spells.clear();   // giant eye's extracted Eye Beam list double-cast beside the hand timer
    b.combatMovement = false;
    const bool eye = entry == NPC_EYE_TENTACLE || entry == NPC_GIANT_EYE;
    b.meleeAttack = !eye && entry != NPC_FLESH_TENTACLE;
    InstanceRun::Tent tn;
    tn.guid = t->guid; tn.entry = entry; tn.bornMs = nowMs; tn.t1 = nowMs + 3000; tn.t2 = nowMs + 3000 + rng_.below(6000);
    tn.reachMs = nowMs + 5000;
    inst_.tents.push_back(tn);
    if (at) sendAt(*t, *at);
    if (entry == NPC_CLAW_TENTACLE || entry == NPC_EYE_TENTACLE) aiTryCast(*t, t, SPELL_RUPTURE_PHYS, 0x2u, 100, nowMs);
    if (entry == NPC_GIANT_CLAW || entry == NPC_GIANT_EYE) aiTryCast(*t, t, SPELL_RUPTURE_NATURE, 0x2u, 100, nowMs);
    if (entry != NPC_FLESH_TENTACLE) aiTryCast(*t, t, 26262, 0x2u, 100, nowMs);   // Birth
}

void World::cthunReset(uint32_t nowMs) {   // a wipe: the tentacles go, the Eye again, the body back under the ground
    for (const auto& t : inst_.tents) if (Entity* e = entity(t.guid)) e->despawnMs = nowMs + 1;
    for (uint64_t g : inst_.flesh) if (Entity* e = entity(g)) e->despawnMs = nowMs + 1;
    if (Entity* e = entity(inst_.eye)) e->despawnMs = nowMs + 1;
    for (auto& bl : inst_.stomach) if (Entity* m = entity(bl.guid)) removeAurasOf(*m, SPELL_DIGESTIVE_ACID, nowMs);
    if (Entity* body = entity(inst_.cthun)) { brain(*body, nowMs).invincibleHp = 0; body->victim = 0;
        removeAurasOf(*body, SPELL_CTHUN_VULNERABLE, nowMs); removeAurasOf(*body, 26156, nowMs);
        if (body->alive()) body->hp = (int32_t)body->maxHp; }
    inst_.tents.clear(); inst_.flesh.clear(); inst_.stomach.clear();
    inst_.eye = 0; inst_.cthunAwake = false; inst_.cthunPhase = 0; inst_.cthunPulled = false; inst_.grab = 0;
    inst_.glareEnd = inst_.glareStart = inst_.glareTick = 0;
}

void World::cthunGrabTick(Entity& body, uint32_t nowMs) {
    if (inst_.grab && nowMs >= inst_.grabAt) {   // swallowed
        if (Entity* m = entity(inst_.grab); m && m->alive()) {
            if (m == player_) teleport_ = Teleport{inst_.map, kStomachPort[0], kStomachPort[1], kStomachPort[2], kStomachPort[3], true};
            setPosition(*m, kStomachPort[0], kStomachPort[1], kStomachPort[2], kStomachPort[3]);
            m->victim = 0;
            InstanceRun::Belly bl; bl.guid = m->guid; bl.inMs = nowMs; bl.acidMs = nowMs;
            inst_.stomach.push_back(bl);
        }
        inst_.grab = 0;
    }
    if (nowMs >= inst_.cT[5]) {
        if (Entity* t = cthunVictim()) { inst_.grab = t->guid; inst_.grabAt = nowMs + 3250; if (t == player_) cancelCast(*t, 0, nowMs); }
        inst_.cT[5] = nowMs + 10000;
    }
    // in the stomach: Digestive Acid every 5 s; out by the floor trigger (or, for a companion, after 15 s)
    for (size_t i = 0; i < inst_.stomach.size();) {
        auto& bl = inst_.stomach[i];
        Entity* m = entity(bl.guid);
        if (!m || !m->alive()) { inst_.stomach.erase(inst_.stomach.begin() + (long)i); continue; }
        if (nowMs >= bl.acidMs) { aiTryCast(body, m, SPELL_DIGESTIVE_ACID, 0x2u | 0x4u, 100, nowMs); bl.acidMs = nowMs + 5000; }
        if (m != player_ && !bl.puntMs && nowMs >= bl.inMs + 15000) bl.puntMs = nowMs;
        if (m != player_ && !m->victim)
            for (uint64_t f : inst_.flesh) if (Entity* fe = entity(f); fe && fe->alive()) { m->victim = m->target = f; break; }
        if (bl.puntMs && nowMs >= bl.puntMs) {   // thrown out: the middle of the room, then the knockback
            const float a = (float)rng_.below(628) / 100.0f;
            const float x = kCthunCenter[0] + std::cos(a) * 0.1f, y = kCthunCenter[1] + std::sin(a) * 0.1f;
            if (m == player_) teleport_ = Teleport{inst_.map, x, y, kCthunCenter[2], m->o, true};
            setPosition(*m, x, y, kCthunCenter[2], m->o);
            m->victim = 0;
            removeAurasOf(*m, SPELL_DIGESTIVE_ACID, nowMs);
            aiTryCast(body, &body, SPELL_EXIT_STOMACH, 0x2u, 100, nowMs);
            inst_.stomach.erase(inst_.stomach.begin() + (long)i);
            continue;
        }
        ++i;
    }
}

void World::cthunAreaTrigger(uint32_t id, uint32_t nowMs) {
    if (!player_) return;
    for (auto& bl : inst_.stomach)
        if (bl.guid == player_->guid) {
            if (id == AT_STOMACH_GROUND && !bl.puntMs) bl.puntMs = nowMs + 3000;   // (PUNT_CAST_TIME)
            if (id == AT_STOMACH_AIR) bl.puntMs = nowMs;
        }
}

// instance_temple_of_ahnqiraj UpdateCThunWhisper: the first whisper 90 s into the raid, then one every 30-60 s; C'Thun's
// own creature must exist and the fight must not have begun. Offline (Ace, 2026-12-31): the player alone, at most three
// whispers paced out on the way in, none once the chamber is reached; each is purple text in the middle of the screen.
void World::tickCthunWhispers(uint32_t nowMs) {
    constexpr uint32_t kFirstMs = 90000, kMinMs = 30000, kMaxMs = 60000;
    constexpr float kChamber = 90.0f;
    if (!player_ || !player_->alive() || inst_.cthunWhispers >= 3 || inst_.cthunPulled) return;
    // (the whole instance is "loaded" upstream: C'Thun's spawn counts although it is far from the player; DONE = he is dead)
    if (!data_ || instData_[kMapAQ40][NPC_CTHUN] == 3) return;
    const Spawn* sp = nullptr;
    for (const Spawn& c : data_->spawns) if (c.entry == NPC_CTHUN && c.map == kMapAQ40) { sp = &c; break; }
    if (!sp) return;
    if (inst_.cthunWhisperMs == 0) { inst_.cthunWhisperMs = nowMs + kFirstMs; return; }
    if (std::hypot(sp->x - player_->x, sp->y - player_->y) <= kChamber) { inst_.cthunWhispers = 3; return; }
    if ((int32_t)(nowMs - inst_.cthunWhisperMs) < 0) return;
    unsigned n = 0, pick[8];
    for (unsigned i = 0; i < 8; ++i) if (!(inst_.cthunWhisperSeen & (1u << i))) pick[n++] = i;
    const unsigned i = pick[rng_.below(n)];
    inst_.cthunWhisperSeen |= 1u << i;
    ++inst_.cthunWhispers;
    inst_.cthunWhisperMs = nowMs + kMinMs + rng_.below(kMaxMs - kMinMs + 1);
    emit(SimEvent::PlaySound, 0, 0, kCthunWhispers[i].sound, 0, 0, 0);
    emit(SimEvent::CenterText, 0, 0, i, 0, 0, 0);
}

void World::tickCthun(uint32_t nowMs) {
    Entity* body = entity(inst_.cthun);
    if (!body) body = nearestAlive(NPC_CTHUN, player_->x, player_->y, 300.0f);
    if (!body || !body->alive()) {
        if (inst_.cthun && (!body || !body->alive())) cthunReset(nowMs);   // (dead: his tentacles go with him)
        return;
    }
    inst_.cthun = body->guid;
    Brain& bb = brain(*body, nowMs);
    bb.combatMovement = false;
    if (!inst_.eye && inst_.cthunPhase == 0) {   // the Eye first; the body out of reach
        body->unitFlags |= 0x02000000u | 0x2u;
        emit(SimEvent::UnitField, body->guid, 0, 46, body->unitFlags, 0, 0);
        bb.meleeAttack = false;
        if (Entity* e = summonCreature(NPC_EYE_OF_CTHUN, body->x, body->y, body->z, 3.44f, 0, nowMs)) {
            inst_.eye = e->guid;
            Brain& eb = brain(*e, nowMs);
            eb.combatMovement = false; eb.meleeAttack = false;
        }
        return;
    }
    // a wipe (everyone dead or swallowed): the stomach kills, it all resets
    if (inst_.cthunPulled && !cthunVictim()) {
        for (auto& bl : inst_.stomach) if (Entity* m = entity(bl.guid); m && m->alive()) applyDamage(*body, *m, m->hp + 1, 0, 1, nowMs);
        cthunReset(nowMs);
        return;
    }
    // r14: the body is a large-AOI active object, so it (and this tick) now stays loaded
    // however far the player goes; before, leaving the chamber unloaded the body and the
    // missing-body branch above reset the encounter. Keep that reset explicitly: pulled
    // with nobody left within the vanish distance of the body is a leave, not a fight
    // that follows the player round the instance spawning tentacles at them.
    if (inst_.cthunPulled) {
        bool near = false;
        auto nearBody = [&](const Entity* m) {
            return m && m->alive() && !inStomach(m->guid) && std::hypot(m->x - body->x, m->y - body->y) <= 130.0f;
        };
        near = nearBody(player_);
        for (Entity* b : bots_) near = near || nearBody(b);
        if (!near) { cthunReset(nowMs); return; }
    }
    auto ring = [&]() { for (const auto& p : kEyeTentaclePos) cthunTentacle(NPC_EYE_TENTACLE, p[0], p[1], p[2], cthunVictim(), nowMs); };
    auto nearTarget = [&](uint32_t entry) {
        if (Entity* t = cthunVictim()) {
            const float a = (float)rng_.below(628) / 100.0f;
            cthunTentacle(entry, t->x + std::cos(a) * 0.5f, t->y + std::sin(a) * 0.5f, t->z, t, nowMs);
        }
    };
    Entity* eye = entity(inst_.eye);
    if (inst_.cthunPhase == 0) {
        if (!eye) { cthunReset(nowMs); return; }   // r14: the Eye unloaded (a summon, not pinned like the body) - a reset, not a death; a fresh Eye is summoned next tick
        if (!eye->alive()) {   // the Eye is dead: the transition
            inst_.cthunPhase = 1;
            inst_.cT[0] = nowMs + 4000;                        // flesh + Carapace at +4 s
            inst_.cT[1] = nowMs + 12000; inst_.cT[2] = nowMs + 42000; inst_.cT[3] = nowMs + 42000;
            inst_.cT[5] = nowMs + 18750;                       // first grab starts (port at +22 s)
            for (auto& t : inst_.tents) if (Entity* e = entity(t.guid); e && e->alive() && (t.entry == NPC_CLAW_TENTACLE || t.entry == NPC_EYE_TENTACLE)) e->despawnMs = nowMs + 1;
            return;
        }
        if (!inst_.cthunPulled) {
            bool pull = brain(*eye, nowMs).inCombat;
            if (Entity* t = cthunVictim(); t && std::hypot(t->x - eye->x, t->y - eye->y) < 70.0f) pull = true;
            if (!pull) return;
            inst_.cthunPulled = true;
            inst_.cT[0] = nowMs + 45000;   // the green-beam phase, then Dark Glare
            inst_.cT[1] = nowMs + 5000;    // claw tentacle
            inst_.cT[2] = nowMs + 45000;   // eye tentacles
            inst_.cT[3] = nowMs;           // eye beam
        }
        if (nowMs >= inst_.cT[1]) { nearTarget(NPC_CLAW_TENTACLE); inst_.cT[1] = nowMs + 5000; }
        if (nowMs >= inst_.cT[2]) { ring(); inst_.cT[2] = nowMs + 45000; }
        if (!inst_.glareEnd && nowMs >= inst_.cT[0]) {   // Dark Glare: 3 s to start, then 38 s of a sweep
            if (Entity* t = cthunVictim()) {
                inst_.glareDir = std::atan2(t->y - eye->y, t->x - eye->x);
                inst_.glareSign = rng_.below(2) ? 1 : -1;
                inst_.glareStart = nowMs + 3000;
                inst_.glareEnd = nowMs + 3000 + 38000;
                inst_.glareTick = inst_.glareStart;
                eye->o = inst_.glareDir; eye->target = 0;
                cancelSpellCast(*eye, 35, nowMs);
                aiTryCast(*eye, eye, 16245, 0x2u, 100, nowMs);   // Freeze Anim
            }
        }
        if (inst_.glareEnd) {
            if (nowMs >= inst_.glareEnd) { inst_.glareEnd = 0; inst_.cT[0] = nowMs + 1000 + 45000; inst_.cT[3] = nowMs + 1000; }
            else if (nowMs >= inst_.glareTick) {
                const float turned = 3.14159265f / 40.0f * (float)(nowMs - inst_.glareStart) / 1000.0f;   // rotate auras: pi/40 per second
                eye->o = inst_.glareDir + (float)inst_.glareSign * turned;
                aiTryCast(*eye, eye, SPELL_DARK_GLARE, 0x2u, 100, nowMs);
                inst_.glareTick = nowMs + 1000;
            }
        } else if (nowMs >= inst_.cT[3]) {
            if (Entity* t = cthunVictim()) { aiTryCast(*eye, t, SPELL_EYE_BEAM, 0, 100, nowMs); eye->target = t->guid; }
            inst_.cT[3] = nowMs + 3000;
        }
    } else {
        // phase 2: tentacles, the swallowing, the Flesh Tentacles (all frozen while weakened, phase 3)
        if (inst_.cthunPhase != 3) {
            if (nowMs >= inst_.cT[1]) { nearTarget(NPC_GIANT_CLAW); inst_.cT[1] = nowMs + 60000; }
            if (nowMs >= inst_.cT[2]) { nearTarget(NPC_GIANT_EYE); inst_.cT[2] = nowMs + 60000; }
            if (nowMs >= inst_.cT[3]) { ring(); inst_.cT[3] = nowMs + 30000; }
            cthunGrabTick(*body, nowMs);
        }
        if (inst_.cthunPhase == 1 && nowMs >= inst_.cT[0]) {   // he is up, under the Carapace
            inst_.cthunPhase = 2;
            inst_.cthunAwake = true;
            aiTryCast(*body, body, 26156, 0x2u, 100, nowMs);   // Carapace of C'Thun
            body->unitFlags &= ~(0x02000000u | 0x2u);
            emit(SimEvent::UnitField, body->guid, 0, 46, body->unitFlags, 0, 0);
            bb.invincibleHp = (uint32_t)std::max<int32_t>(1, body->hp);
            for (const auto& f : kFleshPos)
                if (Entity* fe = summonCreature(NPC_FLESH_TENTACLE, f[0], f[1], f[2], f[3], 0, nowMs)) {
                    inst_.flesh.push_back(fe->guid);
                    Brain& fb = brain(*fe, nowMs); fb.combatMovement = false;
                }
            if (Entity* t = cthunVictim()) sendAt(*body, *t);
        }
        if (inst_.cthunPhase == 2) {
            bb.invincibleHp = (uint32_t)std::max<int32_t>(1, std::max<int32_t>(body->hp, (int32_t)bb.invincibleHp));
            bool fleshUp = false;
            for (uint64_t f : inst_.flesh) if (const Entity* fe = entity(f); fe && fe->alive()) fleshUp = true;
            if (!fleshUp) {   // weakened
                aiSay(*body, EMOTE_WEAKENED, -1, nullptr);
                if (inst_.grab) inst_.grab = 0;
                removeAurasOf(*body, 26156, nowMs);
                aiTryCast(*body, body, SPELL_CTHUN_VULNERABLE, 0x2u, 100, nowMs);
                bb.invincibleHp = 0;
                inst_.cthunPhase = 3;
                inst_.cT[4] = nowMs + 45000;
                inst_.flesh.clear();
            }
        } else if (inst_.cthunPhase == 3 && nowMs >= inst_.cT[4]) {   // the Carapace again, two new Flesh Tentacles
            removeAurasOf(*body, SPELL_CTHUN_VULNERABLE, nowMs);
            aiTryCast(*body, body, 26156, 0x2u, 100, nowMs);
            inst_.cT[1] = nowMs + 8000; inst_.cT[2] = nowMs + 38000; inst_.cT[3] = nowMs + 38000; inst_.cT[5] = nowMs + 14750;
            inst_.cthunPhase = 2;
            bb.invincibleHp = (uint32_t)std::max<int32_t>(1, body->hp);
            for (const auto& f : kFleshPos)
                if (Entity* fe = summonCreature(NPC_FLESH_TENTACLE, f[0], f[1], f[2], f[3], 0, nowMs)) {
                    inst_.flesh.push_back(fe->guid);
                    brain(*fe, nowMs).combatMovement = false;
                }
        }
        if (inst_.cthunPhase == 3) bb.invincibleHp = 0;
    }
    // the tentacles' own casts (eye_tentacleAI, claw_tentacleAI, giant_*_tentacleAI)
    for (size_t i = 0; i < inst_.tents.size();) {
        auto& tn = inst_.tents[i];
        Entity* t = entity(tn.guid);
        if (!t || !t->alive()) { inst_.tents.erase(inst_.tents.begin() + (long)i); continue; }
        ++i;
        if (nowMs < tn.bornMs + 3000) continue;   // (TENTACLE_BIRTH_DURATION)
        Entity* v = t->victim ? entity(t->victim) : nullptr;
        if (v && (!v->alive() || inStomach(v->guid))) { v = nullptr; t->victim = 0; }
        if (tn.entry == NPC_EYE_TENTACLE) {
            const UnitSpellState* ts = spellStateIf(*t);
            if (nowMs >= tn.t1 && !(ts && (ts->castSpell || ts->channelSpell))) {
                if (Entity* x = cthunVictim()) aiTryCast(*t, x, SPELL_MIND_FLAY_T, 0, 100, nowMs);
                tn.t1 = nowMs + 1500;
            }
        } else if (tn.entry == NPC_GIANT_EYE) {
            if (nowMs >= tn.t1) { if (Entity* x = cthunVictim()) aiTryCast(*t, x, SPELL_EYE_BEAM, 0, 100, nowMs); tn.t1 = nowMs + 2500; }
        } else if (tn.entry == NPC_CLAW_TENTACLE || tn.entry == NPC_GIANT_CLAW) {
            if (!v) if (Entity* x = cthunVictim()) { sendAt(*t, *x); v = x; }
            if (v && inMeleeRange(*t, *v)) {
                tn.reachMs = nowMs + 5000;
                if (tn.entry == NPC_CLAW_TENTACLE && nowMs >= tn.t1) { aiTryCast(*t, v, SPELL_HAMSTRING_T, 0, 100, nowMs); tn.t1 = nowMs + 5000; }
                if (tn.entry == NPC_GIANT_CLAW) {
                    if (nowMs >= tn.t1) { aiTryCast(*t, t, SPELL_THRASH, 0, 100, nowMs); tn.t1 = nowMs + 6000 + rng_.below(6000); }
                    if (nowMs >= tn.t2) { aiTryCast(*t, t, SPELL_GROUND_TREMOR, 0, 100, nowMs); tn.t2 = nowMs + 6000 + rng_.below(6000); }
                }
            } else if (nowMs >= tn.reachMs) {   // nobody in reach for 5 s: under the ground, up again by someone
                if (Entity* x = cthunVictim()) {
                    const float a = (float)rng_.below(628) / 100.0f;
                    setPosition(*t, x->x + std::cos(a) * 0.5f, x->y + std::sin(a) * 0.5f, x->z, a);
                    t->netMoveState = 1;
                    sendAt(*t, *x);
                    aiTryCast(*t, t, tn.entry == NPC_GIANT_CLAW ? SPELL_RUPTURE_NATURE : SPELL_RUPTURE_PHYS, 0x2u, 100, nowMs);
                }
                tn.reachMs = nowMs + 5000;
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
