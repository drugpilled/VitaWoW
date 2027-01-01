// offline_core.hpp — authoritative, server-independent world simulation for WoW3DS offline mode.
//
// This is the "server side" of the offline game:
//   * immutable world data (creature/item/spell/loot/quest/bot templates, spawns) loaded from a .w3do pack,
//   * mutable runtime state (entities, health, threat, auras, cooldowns, combat, loot, XP),
//   * a fixed 50 ms simulation step that never depends on the render rate,
//   * no network, no heap allocation during combat (fixed-size pools),
//   * deterministic integer combat maths and a seeded xorshift RNG.
//
// The net/offline_server layer turns the events produced here into the exact 1.12.1 SMSG packets that the
// existing GameSession already understands. Nothing in this file knows about packets, sockets or rendering.
//
// Supported Vanilla subset (documented in docs/OFFLINE_ARCHITECTURE.md): melee, direct damage/heal spells,
// one damage-over-time aura, taunt, interrupts, a global cooldown, per-spell cooldowns, threat, loot, XP,
// death/respawn. No line of sight, no vmaps, no pathfinding around geometry, no full spell fidelity.
#pragma once

#include <chrono>
#include <algorithm>
#include <array>
#include <deque>
#include <functional>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <unordered_map>
#include <unordered_set>

#include "../wire.hpp"
#include "../tables.hpp"
#include "../transport.hpp"   // WoWVita step 5: ships, zeppelins and flight paths (the client's own TaxiPathNode port)   // WoWVita step 3: talents.txt / skills.txt (the client's own tables)

namespace w3n {
namespace offline {

constexpr uint32_t kSimStepMs = 50;          // fixed simulation tick (20 Hz), independent of rendering
constexpr int kSummonReserve = 24;   // pool slots the spawn grid leaves free for summons
constexpr int kMaxEntities = 256;   // (batch H: was 160; a raid's allies and their pets)            // player + 4 bots + the creatures around the player (WoWVita: spawn grid)
constexpr int kMaxEvents = 2048;             // a big party fight puts hundreds of events in one update
constexpr int kEventReserve = 512;           // the last of them are kept for the ones the client cannot do without (deaths, loot, quests, XP)
constexpr int kMaxThreat = 12;
constexpr int kMaxAuras = 8;
constexpr int kMaxCooldowns = 8;
constexpr int kMaxLoot = 16;   // parity audit N10: MAX_NR_LOOT_ITEMS (was 8: boss rolls lost the rares, quest drops crowded out)
constexpr int kMaxGameObjects = 384;   // WoWVita: world objects around the player (their own pool)
constexpr int kMaxParty = 4;    // companions (hired, saved)
constexpr int kMaxGroup = 39;   // batch H: the whole group - companion slots 0..3, then the raid's temporary allies 4..38
constexpr int kRaidAlly0 = kMaxParty;
constexpr int kMaxSpellsPerUnit = 12;

// ---------------------------------------------------------------- deterministic RNG
struct Rng {
    uint32_t s = 0x9E3779B9u;
    void seed(uint32_t v) { s = v ? v : 0x9E3779B9u; }
    uint32_t next() {                     // xorshift32
        uint32_t x = s;
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        return s = x;
    }
    // Uniform in [0, n) without modulo bias for the small ranges used here.
    uint32_t below(uint32_t n) { return n ? next() % n : 0; }
    int32_t range(int32_t lo, int32_t hi) { return hi <= lo ? lo : lo + (int32_t)below((uint32_t)(hi - lo + 1)); }
};

// ---------------------------------------------------------------- immutable world data
enum class Role : uint8_t { Tank = 0, Healer = 1, Dps = 2, Caster = 3 };

enum class SpellKind : uint8_t {
    Melee = 0,       // a weapon strike (Heroic Strike): melee range, physical school
    Damage = 1,      // direct spell damage
    Heal = 2,        // direct heal
    Dot = 3,         // damage over time (one aura per unit in this subset)
    Buff = 4,        // a stat/armour buff: tracked as an aura, no numeric effect beyond its spell entry
    Taunt = 5,       // pulls the target's attention to the caster
    Interrupt = 6,   // stops the target's cast
};

// Schools: 1 holy, 2 fire, 3 nature, 4 frost, 5 shadow, 6 arcane, 0 physical.
struct SpellDef {
    uint32_t id = 0;
    std::string name;
    SpellKind kind = SpellKind::Damage;
    uint8_t school = 0;
    uint32_t castMs = 0;              // 0 = instant
    uint32_t cooldownMs = 0;
    uint32_t category = 0, categoryCooldownMs = 0;
    float minRange = 0.0f, maxRange = 5.0f;   // yards; maxRange 0 = melee reach (5 yd)
    uint8_t powerType = 0;            // 0 mana, 1 rage, 3 energy
    uint32_t powerCost = 0;
    int32_t amountMin = 1, amountMax = 2;     // damage / heal per application
    uint32_t durationMs = 0;          // Dot / Buff
    uint32_t tickMs = 0;              // Dot
    int32_t threatBonus = 0;
    float radius = 0.0f;              // reserved: area spells are not implemented yet
    bool friendly = false;            // target must be friendly
    bool startsAutoAttack = false;    // melee abilities
};

struct CreatureTemplate {
    uint32_t entry = 0;
    std::string name, subname;
    uint32_t displayId = 0;
    uint16_t minLevel = 1, maxLevel = 1;
    uint32_t faction = 0;
    uint32_t hp = 100;
    uint32_t armor = 0;
    uint32_t xp = 50;
    uint16_t dmgMin = 4, dmgMax = 8;
    uint32_t attackMs = 2000;
    uint8_t powerType = 0;
    uint32_t power = 0;
    uint8_t rank = 0, creatureType = 7;
    uint32_t npcFlags = 0;
    float scale = 1.0f;
    float speed = 7.0f;
    float aggroRange = 12.0f;
    float combatReach = 1.5f;
    float boundingRadius = 0.5f;
    uint32_t lootId = 0;
    std::array<uint32_t, 4> abilities{};   // spell ids the creature may use
    uint8_t abilityCount = 0;
};

struct LootItem {
    uint32_t item = 0;
    uint16_t chance = 0;               // 0..10000 (10000 = always)
    uint16_t minCount = 1, maxCount = 1;
    uint8_t group = 0;                 // parity pass: a loot group (one of the group drops, vMaNGOS LootGroup); 0 = on its own
    uint32_t condition = 0;            // pack6 LCND: condition_id (LootItem::AllowedForPlayer / LootStoreItem::AllowedForTeam); 0 = unconditional
};

struct LootTable {
    uint32_t id = 0;
    uint32_t moneyMin = 0, moneyMax = 0;
    std::vector<LootItem> items;
};

struct ItemTemplate {
    uint32_t entry = 0;
    std::string name, description;
    uint32_t displayId = 0, quality = 1, inventoryType = 0, itemLevel = 1, requiredLevel = 0;
    uint32_t maxStack = 1, buyPrice = 0, sellPrice = 0, armor = 0, delayMs = 2000;
    float dmgMin = 0, dmgMax = 0;
    uint32_t cls = 2, subclass = 0;    // 2 = weapon
};

struct BotTemplate {
    std::string name;
    uint8_t race = 1, cls = 1, gender = 0;
    uint8_t skin = 1, face = 1, hairStyle = 0, hairColor = 0, facialHair = 0;
    Role role = Role::Dps;
    uint16_t level = 10;
    uint32_t hp = 200, power = 100;
    uint8_t powerType = 0;
    uint32_t displayId = 49;           // native player display id (human male 49, female 50, ...)
    std::array<uint32_t, kMaxSpellsPerUnit> spells{};
    uint8_t spellCount = 0;
    std::array<uint32_t, 19> equipment{};   // item entries per equipment slot
    float followDistance = 4.0f;
};

// A simple kill-or-collect objective. Turn-in is handled by the server layer.
struct QuestObjective {
    uint8_t kind = 0;                  // 0 = kill creature entry, 1 = collect item entry
    uint32_t target = 0;
    uint16_t count = 1;
    std::string text;
};

struct QuestDef {
    uint32_t id = 0;
    std::string title, details, completion;
    uint16_t level = 1;
    uint32_t giverCreature = 0;
    QuestObjective objective;
    uint32_t rewardXp = 0, rewardMoney = 0;
    std::array<uint32_t, 3> rewardItems{};
    std::array<uint16_t, 3> rewardCounts{};
    // ---- WoWVita: whole quests (the QST2 section; an old QUES quest is copied into these by normalizeQuest)
    uint16_t minLevel = 0;
    uint32_t races = 0, classes = 0;              // masks (0 = all): bit race-1 / class-1
    uint8_t flags = 0;                            // kQuestRepeatable
    std::string objectivesText, requestText, rewardText, endText;
    std::vector<int32_t> prev;                    // any one of them done (mangos: PrevQuestId + the NextQuestId of others)
    uint32_t nextInChain = 0;
    std::vector<uint32_t> givers, enders;         // creature entries
    std::vector<uint32_t> goGivers, goEnders;     // object entries (QST3)
    std::array<uint32_t, 4> killEntry{};          // a creature, or 0x80000000 | an object to use
    std::array<uint16_t, 4> killCount{};
    std::array<std::string, 4> objText;
    std::array<uint32_t, 4> reqItem{};
    std::array<uint16_t, 4> reqItemCount{};
    uint32_t srcItem = 0;
    uint16_t srcCount = 0;
    std::array<uint32_t, 6> choiceItem{};
    std::array<uint16_t, 6> choiceCount{};
    std::array<uint32_t, 4> rewItem{};
    std::array<uint16_t, 4> rewCount{};
    int32_t money = 0;                            // < 0: money the quest takes
    uint32_t moneyMaxLevel = 0;                   // the XP comes from it (mangos Quest::XPValue)
    uint8_t basics = 0;                           // WoWVita: 1..4 = Microbot's "The Basics" (any innkeeper gives / takes it)
};
constexpr uint8_t kQuestRepeatable = 1;
constexpr uint8_t kScriptEvent = 2, kScriptGossip = 3, kScriptQuestStart = 4, kScriptQuestEnd = 5, kScriptSpell = 6,
                  kScriptObject = 7, kScriptWaypoint = 8;   // batch B: SCR2's kinds (vMaNGOS sEventScripts ...)
constexpr uint8_t kQuestEvent = 2;   // parity pass: QUEST_SPECIAL_FLAG_EXPLORATION_OR_EVENT (an area trigger or a script completes it)
void normalizeQuest(QuestDef& q);                 // an old one-objective quest -> the whole-quest fields
constexpr uint32_t kBasicsQuest = 79900;          // WoWVita: The Basics I-IV are kBasicsQuest + 1..4
constexpr uint32_t kBasicsMark = 0x7FFFFF00u;     // their objectives' marker "creatures" (+1, +2)
struct WorldData;
void addBasicsQuests(WorldData& w);

// ---------------------------------------------------------------- WoWVita step 2: whole spells (Spell.dbc as vMaNGOS'
// spell_template has it, the pack's SPL2 section), their ranks, trainers, character stats and start data, item stats
struct SpellInfo {
    uint32_t id = 0;
    uint32_t school = 0, category = 0, dispel = 0, mechanic = 0;
    uint32_t attributes = 0, attrEx = 0, attrEx2 = 0, attrEx3 = 0, attrEx4 = 0;
    uint32_t stances = 0, stancesNot = 0, targets = 0, targetCreatureType = 0, requiresSpellFocus = 0;
    uint32_t casterAuraState = 0, targetAuraState = 0, castingTimeIndex = 0, recoveryTime = 0, categoryRecoveryTime = 0;
    uint32_t interruptFlags = 0, auraInterruptFlags = 0, channelInterruptFlags = 0;
    uint32_t procFlags = 0, procChance = 0, procCharges = 0;
    uint32_t maxLevel = 0, baseLevel = 0, spellLevel = 0, durationIndex = 0;
    uint32_t powerType = 0, manaCost = 0, manaCostPerLevel = 0, manaPerSecond = 0, rangeIndex = 0, stackAmount = 0;
    int32_t equippedItemClass = -1;
    uint32_t equippedItemSubClassMask = 0, equippedItemInvTypeMask = 0;
    uint32_t visual = 0, icon = 0, manaCostPct = 0, startRecoveryCategory = 0, startRecoveryTime = 0, maxTargetLevel = 0;
    uint32_t family = 0, maxAffectedTargets = 0, dmgClass = 0, preventionType = 0, customFlags = 0;
    uint64_t familyFlags = 0;
    float speed = 0;
    uint32_t reagent[8] = {}, reagentCount[8] = {};
    uint32_t effect[3] = {}, dieSides[3] = {}, baseDice[3] = {};
    int32_t basePoints[3] = {};
    uint32_t effMechanic[3] = {}, targetA[3] = {}, targetB[3] = {}, radiusIndex[3] = {}, aura[3] = {}, amplitude[3] = {};
    uint32_t chainTarget[3] = {}, itemType[3] = {};
    int32_t miscValue[3] = {};
    uint32_t triggerSpell[3] = {};
    float dicePerLevel[3] = {}, realPointsPerLevel[3] = {}, bonusCoef[3] = {}, multipleValue[3] = {}, pointsPerCombo[3] = {};
    float dmgMultiplier[3] = {};
    std::string name, rank;
};
// WoWVita step 3: what makes an aura proc (vMaNGOS spell_proc_event) and which skill a spell belongs to (skill_line_ability)
struct ProcEvent {
    uint8_t schoolMask = 0;
    uint16_t family = 0;
    uint64_t mask[3] = {};
    uint32_t procFlags = 0, procEx = 0, cooldownMs = 0;
    float ppm = 0, chance = 0;
};
struct SkillAbility {
    uint32_t spell = 0, raceMask = 0, classMask = 0, supersededBy = 0;
    uint16_t skill = 0, reqSkillValue = 0;
    uint8_t learnOnGet = 0;
    uint16_t minValue = 0, maxValue = 0;   // step 4 (SKL2): a recipe's yellow / grey skill (vMaNGOS UpdateCraftSkill)
};
// WoWVita step 6: creature AI (vMaNGOS CreatureAI / CreatureEventAI / movement, offline_creature_ai.cpp)
struct CreatureAIInfo {
    uint32_t spellList = 0;
    uint8_t aiName = 0;                 // 0 BasicAI, 1 EventAI, 2 NullAI, 3 CritterAI, 4 GuardAI, 5 GuardEventAI, 6 TotemAI
    float detection = 20, callForHelp = 0, leash = 0;
    uint8_t movementType = 0, civilian = 0;
    uint32_t flagsExtra = 0, unitFlags = 0, mechanicImmune = 0, schoolImmune = 0;
    uint8_t regeneration = 3;
    float walkSpeed = 1;
    std::vector<uint32_t> auras;
};
struct SpawnExtra { uint32_t guid = 0; float wander = 0; uint8_t moveType = 0; };
struct AISpellEntry {
    uint32_t spell = 0;
    uint8_t chance = 100, target = 0;
    uint32_t param1 = 0, param2 = 0, flags = 0, initMin = 0, initMax = 0, repeatMin = 0, repeatMax = 0;   // (ms)
};
struct EventAIEvent {
    uint32_t id = 0, creature = 0, condition = 0;
    uint8_t type = 0;
    uint32_t invPhaseMask = 0;
    uint8_t chance = 100, flags = 0;
    int32_t p[4] = {0, 0, 0, 0};
    uint32_t action[3] = {0, 0, 0};
};
struct ScriptStep {
    uint32_t delay = 0;
    uint16_t command = 0;
    uint32_t datalong[4] = {0, 0, 0, 0};
    uint32_t targetParam1 = 0, targetParam2 = 0;
    uint8_t targetType = 0;
    uint32_t dataFlags = 0;
    int32_t dataint[4] = {0, 0, 0, 0};
    float x = 0, y = 0, z = 0, o = 0;
    uint32_t condition = 0;
};
struct BroadcastText { std::string male, female; uint8_t chatType = 0; uint32_t language = 0, emote = 0, sound = 0; };   // sound: broadcast_text.sound_id (pack BTSN)
// pack2 (audit F8): one spell_group membership with a stack rule (pack SPGR). rule: 1 exclusive,
// 3 powerful chain (SpellGroupStackRule); order: the spell's place in the group, later is more
// powerful (SpellMgr::IsMorePowerfulSpell). Keyed by spell id; the stacking check resolves both
// spells to their first chain rank first, as CheckSpellGroupStackRules does.
struct SpellGroupMember { uint32_t group = 0; uint8_t rule = 0; uint16_t order = 0; };

struct WaypointNode { float x = 0, y = 0, z = 0, o = 0; uint32_t waitMs = 0; uint32_t script = 0; float wander = 0; };   // (wander: wander_distance, random moves during the wait)   // (script: creature_movement_scripts)
// batch B: conditions (vMaNGOS ConditionEntry), gossip menus, escorts, quests' script hooks
struct ConditionDef { int32_t type = 0; int32_t v[4] = {0, 0, 0, 0}; uint8_t flags = 0; };
struct GossipMenuRow { uint32_t text = 0, script = 0, condition = 0; };
struct GossipOptionDef {
    uint32_t menu = 0, id = 0;
    uint8_t icon = 0;
    std::string text, boxText;
    uint32_t optionId = 0, npcFlag = 0, script = 0, condition = 0, boxMoney = 0;
    int32_t actionMenu = 0;
    uint8_t boxCoded = 0;
};
struct PoiDef { float x = 0, y = 0; uint32_t icon = 0, flags = 0, data = 0; std::string name; };   // points_of_interest (13c)
struct NpcTextDef { uint32_t broadcast[8] = {}; float prob[8] = {}; };
struct EscortAction { uint32_t point = 0; uint8_t kind = 0; uint32_t a = 0; float x = 0, y = 0, z = 0, o = 0; };   // 1 say 2 summon 3 complete 4 run 5 cast
struct EscortDef {
    uint32_t quest = 0, faction = 0;
    std::vector<WaypointNode> path;
    // batch G (ESC2): the C++ script's actions - the path's point ids, run (2: not said), lines, waypoint actions
    std::vector<uint32_t> pointIds;
    uint8_t run = 2;
    std::vector<uint32_t> startTexts, aggroTexts;
    std::vector<EscortAction> actions;
    bool scripted() const { return !actions.empty() || !startTexts.empty(); }
    bool completesMidway() const { for (const EscortAction& a : actions) if (a.kind == 3) return true; return false; }
};
// batch C: what an item does beyond its stats (ITM3)
struct ItemEnchants { uint32_t perm = 0, temp = 0, tempMs = 0; uint16_t charges = 0; uint32_t prop = 0; };   // prop: ITEM_FIELD_RANDOM_PROPERTIES_ID ("of the Bear": ItemRandomProperties.dbc), rolled when the item is made
struct EnchantDef { uint8_t type[3] = {0, 0, 0}; int32_t amount[3] = {0, 0, 0}; uint32_t spell[3] = {0, 0, 0}; };   // SpellItemEnchantment.dbc
struct ItemExtra { uint32_t disenchant = 0, flags = 0, lock = 0; float ppm[5] = {0, 0, 0, 0, 0}; };
struct QuestHooks { uint32_t start = 0, complete = 0; uint32_t spellCast[4] = {0, 0, 0, 0}; };
struct GroupMember { uint32_t leader = 0; float dist = 0, angle = 0; uint32_t flags = 0; };
struct CreatureLink { uint32_t master = 0, flag = 0; };
struct CreatureAddon { uint32_t mount = 0; uint8_t stand = 0, sheath = 0; uint32_t emote = 0; std::vector<uint32_t> auras; };
struct FactionTpl {
    uint32_t id = 0, faction = 0, flags = 0, ourMask = 0, friendlyMask = 0, hostileMask = 0;
    uint32_t enemies[4] = {0, 0, 0, 0}, friends[4] = {0, 0, 0, 0};
};

// WoWVita step 7: reputation (vMaNGOS ReputationMgr, offline_reputation.cpp)
struct FactionEntryInfo {
    uint32_t id = 0;
    int32_t repListId = -1;
    uint32_t raceMask[4] = {0, 0, 0, 0}, classMask[4] = {0, 0, 0, 0};
    int32_t base[4] = {0, 0, 0, 0};
    uint32_t flags[4] = {0, 0, 0, 0};
    uint32_t team = 0;
    std::string name;
    int indexFor(uint32_t raceBit, uint32_t classBit) const {   // FactionEntry::GetIndexFitTo
        for (int i = 0; i < 4; ++i)
            if ((raceMask[i] == 0 || (raceMask[i] & raceBit)) && (classMask[i] == 0 || (classMask[i] & classBit))) return i;
        return -1;
    }
};
struct OnKillRep { uint32_t faction[2] = {0, 0}; uint8_t maxRank[2] = {0, 0}, teamAward[2] = {0, 0}; int32_t value[2] = {0, 0}; uint8_t teamDependent = 0; };
struct RepSpillover { uint32_t faction[4] = {0, 0, 0, 0}; float rate[4] = {0, 0, 0, 0}; uint8_t rank[4] = {0, 0, 0, 0}; };
struct QuestRep {
    uint32_t rewFaction[5] = {0, 0, 0, 0, 0};
    int32_t rewValue[5] = {0, 0, 0, 0, 0};
    uint32_t minFaction = 0, maxFaction = 0, objFaction = 0;
    int32_t minValue = 0, maxValue = 0, objValue = 0;
};
struct ItemRep { uint32_t faction = 0; uint8_t rank = 0; };
constexpr int kRepListMax = 64;
// WoWVita step 7: dungeons, graveyards
struct AreaTeleport { uint16_t reqLevel = 0; uint32_t condition = 0, map = 0; float x = 0, y = 0, z = 0, o = 0; std::string name, message; };
struct MapInfo {
    uint32_t parent = 0, linkedZone = 0, resetDelay = 0;
    uint8_t type = 0;                   // 0 continent, 1 dungeon, 2 raid, 3 battleground
    uint16_t playerLimit = 0;
    int32_t ghostMap = -1;
    float ghostX = 0, ghostY = 0;
    std::string name;
};
struct GraveyardLink { uint32_t safeLoc = 0, zone = 0, faction = 0; };
struct ZoneWeather { uint8_t chance[4][3] = {}; };   // WoWVita: game_weather - [season spring..winter][rain, snow, storm] %
struct CreatureLevelRange { uint16_t maxLevel = 0; uint32_t hpMax = 0, manaMax = 0; };
struct CreatureExtra { uint8_t family = 0; uint32_t spells[4] = {0, 0, 0, 0}; int16_t resist[6] = {0, 0, 0, 0, 0, 0}; };   // PETX
struct PetLevelStats { uint32_t hp = 0, mana = 0, armor = 0, str = 0, agi = 0, sta = 0, inte = 0, spi = 0; float dmgMin = 0, dmgMax = 0; };   // PETL (dmg: demon melee, 0 in older packs)
struct PetFamilyScale { float minScale = 0, maxScale = 0; uint32_t minScaleLevel = 0, maxScaleLevel = 0; };   // CreatureFamily.dbc (safelocs.txt "F" trailing columns)
struct SafeLoc { uint32_t map = 0; float x = 0, y = 0, z = 0; };

// WoWVita step 5: travel
// mountHorde / mountAlliance: the display ids of taxi_nodes' mount_creature_id1 / 2 (0: not a node of that side)
struct TaxiNodeInfo { uint32_t id = 0, map = 0, mountHorde = 0, mountAlliance = 0; float x = 0, y = 0, z = 0; std::string name; };
struct SpellTarget { uint32_t map = 0; float x = 0, y = 0, z = 0, o = 0; };
struct TransportInfo { uint32_t entry = 0, periodMs = 0; std::string name; };
struct TaxiTransition { uint32_t inPath = 0, outPath = 0, inNode = 0, outNode = 0; };
// WoWVita step 4: skinning (by creature) and fishing (by area / zone)
struct SkinInfo { uint32_t lootId = 0, typeFlags = 0; };
struct SpellCastTime { int32_t base = 0, perLevel = 0, minimum = 0; };
struct SpellDurationRow { int32_t base = 0, perLevel = 0, maximum = 0; };
struct SpellRangeRow { float minR = 0, maxR = 0; };
struct SpellRadiusRow { float radius = 0, perLevel = 0, maximum = 0; };
struct SpellChainRow { uint32_t prev = 0, first = 0, req = 0; uint8_t rank = 1; };
struct TrainerLine { uint32_t spell = 0, cost = 0; uint16_t reqSkill = 0, reqSkillValue = 0; uint8_t reqLevel = 0; };
struct TrainerInfo { uint8_t type = 0, cls = 0, race = 0; uint32_t spell = 0; std::vector<TrainerLine> lines; };
struct LevelStats { uint16_t stat[5] = {}; };
struct ClassLevelStats { uint16_t hp = 0, mana = 0; };
struct CreateInfo { uint32_t map = 0, zone = 0; float x = 0, y = 0, z = 0, o = 0; bool known = false; };
struct CreateItem { uint32_t item = 0; uint8_t amount = 1; };
struct CreateAction { uint8_t button = 0, type = 0; uint32_t action = 0; };
struct ItemSpell { uint32_t spell = 0; uint8_t trigger = 0; int32_t charges = 0, cooldown = 0; uint32_t category = 0; int32_t categoryCooldown = 0; };
struct ItemStats {
    uint8_t statType[10] = {};
    int32_t statValue[10] = {};
    float dmgMin[5] = {}, dmgMax[5] = {};
    uint8_t dmgType[5] = {};
    int32_t resist[6] = {};            // holy, fire, nature, frost, shadow, arcane
    uint32_t block = 0;
    float rangeMod = 0;
    uint8_t ammoType = 0;
    ItemSpell spells[5];
    uint32_t allowableClass = 0, allowableRace = 0;
    uint16_t requiredSkill = 0, requiredSkillRank = 0;
    uint8_t bonding = 0, sheath = 0, foodType = 0;
    uint32_t setId = 0, maxDurability = 0, startQuest = 0, pageText = 0, lockId = 0, flags = 0, containerSlots = 0, bagFamily = 0;
};

// WoWVita: world objects (the GOBJ section)
struct GoTemplate {
    uint32_t entry = 0, type = 0, displayId = 0, faction = 0, flags = 0;
    float size = 1.0f;
    std::string name;
    std::array<uint32_t, 24> data{};    // gameobject_template data0..23 (chest: 0 lock, 1 loot, 3 consumable, 8 quest;
                                        // goober: 0 lock, 1 quest; text: 0 page)
    uint8_t gather = 0;                 // 1 herb, 2 ore (they need the professions)
    uint32_t moneyMin = 0, moneyMax = 0;
    // Never shown to the client. Vanilla marks most quest spots (a spell focus, data3) and some traps (data8) server-only;
    // their display is a placeholder: the red jewel with a white star of "Mana Rift Disturbance" in the Undercity.
    bool neverSeen() const {
        return !displayId || (type == 6 && (data[8] || data[9])) || (type == 8 && data[3]);   // (data9: a stealthed trap)
    }
};
struct GoSpawn {
    uint32_t entry = 0;
    float x = 0, y = 0, z = 0, o = 0;
    float rot[4] = {0, 0, 0, 0};
    uint32_t respawnMs = 300000;
    uint32_t pool = 0;                  // 0 = always there
    uint8_t state = 1;
    uint16_t map = 0xFFFF;              // WoWVita: its continent (MAPS section; 0xFFFF = the pack's own map)
};

struct Spawn {
    uint32_t entry = 0;
    float x = 0, y = 0, z = 0, o = 0;
    uint32_t respawnMs = 25000;
    uint8_t elite = 0;
    uint16_t map = 0xFFFF;              // WoWVita: its continent (MAPS section; 0xFFFF = the pack's own map)
    uint8_t hidden = 0;                 // batch I: an invisible trigger (SPWH): server-side only
    uint8_t disabled = 0;               // SPAWN_FLAG_DISABLED (SPDS): only LOAD_CREATURE_SPAWN brings it in
};

struct HostilePair { uint32_t a = 0, b = 0; };

// WoWVita: the holidays (vMaNGOS game_event; the GEVT section, offline_events.cpp). Scheduled from the console's own clock.
enum class EventKind : uint8_t { Periodic = 0, Yearly = 1, Lunar = 2, Easter = 3, Darkmoon = 4, Fireworks = 5, Goblets = 6, Scripted = 7 };
struct GameEventDef {
    uint16_t id = 0;
    EventKind kind = EventKind::Periodic;
    uint16_t year = 0;                  // its start in the database (the server's wall clock = the console's)
    uint8_t month = 0, day = 0, hour = 0, minute = 0;   // (Darkmoon: day = 0 Elwynn, 1 Mulgore, 2 / 3 their building days)
    uint32_t occurrenceMin = 0, lengthMin = 0;
    uint16_t holiday = 0;               // HolidayIds (CONDITION_ACTIVE_HOLIDAY)
    std::string name;
};
struct GameEventCreatureChange { uint16_t event = 0; uint32_t entry = 0, display = 0, equipment = 0, spellStart = 0, spellEnd = 0; };

// WoWVita: what a vendor sells ("VEND" section): the item and how many come in one purchase (arrows: 200)
struct VendorGoods {
    uint32_t item = 0; uint16_t buyCount = 1;
    // VND2 (parity audit): npc_vendor maxcount / incrtime (limited stock, restocked over time), itemflags, condition_id
    uint16_t maxCount = 0; uint32_t incrTime = 0; uint8_t flags = 0; uint32_t condition = 0;
};


// ---------------------------------------------------------------- localized texts (LTXT)
// The pack's base texts (quest title, creature name, ...) are English. A pack may also carry an
// LTXT section with the same texts in other languages; the loader (offline_data.cpp) fills
// WorldData's localized-text map through addLocText() below, and the server layer serves
// locText()/locOr() for the player's chosen language, falling back per entry to the English base
// text whenever a translation is absent or empty (an untranslated locale row is empty, never a
// blank to show). No LTXT section = the map stays empty and everything serves English, as before.
//
// The surface/field numbers are the LTXT wire values: the exporter and loader must use these
// exact numbers (or the name parsers below, if a section stores names instead). Ids are the base
// table's own id: quest id, creature/item/gameobject entry, broadcast_text id, page_text entry;
// a gossip option has no single id, so its id is locGossipOptionId(menu, option id).
// Language indices match the client's ui::g_lang: 0 en, 1 ru, 2 es, 3 de, 4 fr, 5 pt.
enum class LocSurface : uint8_t {
    Quest = 1, Creature = 2, Item = 3, GossipOption = 4, BroadcastText = 5, PageText = 6, GameObject = 7,
    QuestGreeting = 8,   // id = entry | (type << 32): quest_greeting / locales_quest_greeting
};
enum class LocField : uint8_t {
    Name = 1,          // creature / item / gameobject
    Subname = 2,       // creature
    Description = 3,   // item
    Title = 4,         // quest
    Details = 5,       // quest
    Objectives = 6,    // quest objectivesText
    Request = 7,       // quest requestText (the turn-in window before completion)
    Reward = 8,        // quest rewardText (the offer-reward window)
    End = 9,           // quest endText (quest query)
    Completion = 10,   // quest completion (legacy one-objective quests)
    Objective0 = 11, Objective1 = 12, Objective2 = 13, Objective3 = 14,   // quest objText[0..3]
    Text = 15,         // gossip option text / page text
    BoxText = 16,      // gossip option box text (not on the 1.12 wire; kept for completeness)
    Male = 17,         // broadcast text, male speaker
    Female = 18,       // broadcast text, female speaker
    Greeting = 19,     // quest greeting
};
constexpr int kLocLangCount = 6;
constexpr uint64_t locGossipOptionId(uint32_t menu, uint32_t option) {
    return (uint64_t(menu) << 32) | option;
}
// Locale code -> language index, -1 = unknown (the caller then serves English). esMX shares the
// Spanish texts and enGB the English ones, as elsewhere in the client.
inline int locLangFromCode(const char* code) {
    if (!code) return -1;
    struct Row { const char* code; int lang; };
    static const Row kRows[] = {{"enUS", 0}, {"enGB", 0}, {"ruRU", 1}, {"esES", 2}, {"esMX", 2},
                                {"deDE", 3}, {"frFR", 4}, {"ptBR", 5}};
    for (const Row& r : kRows) if (!std::strcmp(code, r.code)) return r.lang;
    return -1;
}
inline const char* locLangCode(int lang) {
    static const char* const kCodes[kLocLangCount] = {"enUS", "ruRU", "esES", "deDE", "frFR", "ptBR"};
    return lang >= 0 && lang < kLocLangCount ? kCodes[lang] : kCodes[0];
}
// Name -> wire value for a loader whose section stores names; false = unknown name (skip the row).
inline bool locSurfaceFromName(const char* name, LocSurface& out) {
    if (!name) return false;
    struct Row { const char* name; LocSurface surface; };
    static const Row kRows[] = {{"quest", LocSurface::Quest}, {"creature", LocSurface::Creature},
                                {"item", LocSurface::Item}, {"gossip_option", LocSurface::GossipOption},
                                {"gossip", LocSurface::GossipOption}, {"broadcast_text", LocSurface::BroadcastText},
                                {"npc_text", LocSurface::BroadcastText}, {"page_text", LocSurface::PageText},
                                {"gameobject", LocSurface::GameObject},
                                {"quest_greeting", LocSurface::QuestGreeting}};
    for (const Row& r : kRows) if (!std::strcmp(name, r.name)) { out = r.surface; return true; }
    return false;
}
inline bool locFieldFromName(const char* name, LocField& out) {
    if (!name) return false;
    struct Row { const char* name; LocField field; };
    static const Row kRows[] = {{"name", LocField::Name}, {"subname", LocField::Subname},
                                {"description", LocField::Description}, {"title", LocField::Title},
                                {"details", LocField::Details}, {"objectives", LocField::Objectives},
                                {"request", LocField::Request}, {"reward", LocField::Reward},
                                {"end", LocField::End}, {"completion", LocField::Completion},
                                {"objective0", LocField::Objective0}, {"objective1", LocField::Objective1},
                                {"objective2", LocField::Objective2}, {"objective3", LocField::Objective3},
                                {"text", LocField::Text}, {"box_text", LocField::BoxText},
                                {"male", LocField::Male}, {"female", LocField::Female},
                                {"greeting", LocField::Greeting}};
    for (const Row& r : kRows) if (!std::strcmp(name, r.name)) { out = r.field; return true; }
    return false;
}

struct WorldData {
    uint16_t formatVersion = 1;
    std::string name;
    uint32_t mapId = 0, zoneId = 0;
    float spawnX = 0, spawnY = 0, spawnZ = 0, spawnO = 0;
    std::vector<uint32_t> maps;   // T7: the shipped maps besides mapId, sorted (built at load from the spawns carried)
    std::unordered_map<uint32_t, std::vector<uint32_t>> bossDoors;   // batch H: creature entry -> doors its death opens (DOOR)
    std::unordered_map<uint32_t, uint32_t> creatureSpawnSpells;     // vMaNGOS creature_template.spawn_spell_id (CSPR)
    struct PetTp { uint16_t tp = 0; std::vector<uint16_t> skills; };
    std::unordered_map<uint32_t, PetTp> petTp;                 // batch H (PTRN): a pet spell's training points, its skill line
    std::unordered_map<uint32_t, uint32_t> petTeach, petTeachOf;   // teaching spell -> pet spell, and back
    bool hasMap(uint32_t m) const { return m == mapId || std::find(maps.begin(), maps.end(), m) != maps.end(); }
    std::vector<CreatureTemplate> creatures;
    std::unordered_map<uint32_t, std::pair<std::string, uint32_t>> pageTexts;   // PGTX: page_text entry -> (text, next page)
    // LTXT: localized texts over the English base (see LocSurface above). The loader fills this
    // through addLocText(); empty when the pack has no LTXT section. English rows are not stored:
    // the base text is the English text, so lang 0 always falls back to it.
    struct LocKey {
        uint64_t id = 0;
        uint8_t surface = 0, field = 0, lang = 0;
        bool operator==(const LocKey& o) const {
            return id == o.id && surface == o.surface && field == o.field && lang == o.lang;
        }
    };
    struct LocKeyHash {
        size_t operator()(const LocKey& k) const {
            uint64_t h = k.id * 0x9E3779B97F4A7C15ull;
            h ^= (uint64_t(k.surface) << 16 | uint64_t(k.field) << 8 | k.lang) * 0xBF58476D1CE4E5B9ull;
            h ^= h >> 29;
            return (size_t)h;
        }
    };
    std::unordered_map<LocKey, std::string, LocKeyHash> locTexts;
    void locReserve(size_t n) { locTexts.reserve(n); }   // the loader, when the section says its row count
    // One translated text. Empty text, English, unknown languages/surfaces/fields, and text
    // with an embedded NUL (it would misalign the packet that serves it) are dropped; a
    // repeated key keeps the last row, as the locale tables do - the LTXT reader itself
    // keeps the first row of a section, so duplicates inside one file cannot shadow.
    void addLocText(LocSurface surface, uint64_t id, LocField field, int lang, std::string text) {
        if (text.empty() || lang <= 0 || lang >= kLocLangCount ||
            (uint8_t)surface < (uint8_t)LocSurface::Quest ||
            (uint8_t)surface > (uint8_t)LocSurface::QuestGreeting ||
            (uint8_t)field < (uint8_t)LocField::Name || (uint8_t)field > (uint8_t)LocField::Greeting ||
            text.find('\0') != std::string::npos)
            return;
        locTexts[LocKey{id, (uint8_t)surface, (uint8_t)field, (uint8_t)lang}] = std::move(text);
    }
    void addLocText(LocSurface surface, uint64_t id, LocField field, const char* langCode, std::string text) {
        addLocText(surface, id, field, locLangFromCode(langCode), std::move(text));
    }
    // The translation, or nullptr: no LTXT section, no row for this entry/field/language, or
    // English (the base text). The pointer lives as long as the WorldData does.
    const std::string* locText(LocSurface surface, uint64_t id, LocField field, int lang) const {
        if (lang <= 0 || lang >= kLocLangCount || locTexts.empty()) return nullptr;
        const auto it = locTexts.find(LocKey{id, (uint8_t)surface, (uint8_t)field, (uint8_t)lang});
        return it == locTexts.end() || it->second.empty() ? nullptr : &it->second;
    }
    const std::string* locText(LocSurface surface, uint64_t id, LocField field, const char* langCode) const {
        return locText(surface, id, field, locLangFromCode(langCode));
    }
    // The translation when there is one, else the English base text (per-entry fallback).
    const std::string& locOr(LocSurface surface, uint64_t id, LocField field, int lang,
                             const std::string& fallback) const {
        const std::string* t = locText(surface, id, field, lang);
        return t ? *t : fallback;
    }
    size_t locTextCount() const { return locTexts.size(); }
    std::vector<Spawn> spawns;
    std::vector<LootTable> loot;
    std::vector<ItemTemplate> items;
    std::vector<SpellDef> spells;
    std::vector<QuestDef> quests;
    std::vector<HostilePair> hostility;
    std::array<BotTemplate, kMaxParty> bots{};
    std::unordered_map<uint32_t, std::vector<VendorGoods>> vendors;   // WoWVita: creature entry -> its goods
    std::unordered_map<uint32_t, std::vector<LootItem>> questLoot;    // WoWVita: loot id -> drops only a quest wants
    // WoWVita: world objects
    std::vector<GoTemplate> goTemplates;
    std::unordered_map<uint32_t, uint32_t> goIndex;                       // entry -> index in goTemplates
    std::vector<GoSpawn> goSpawns;
    std::unordered_map<uint32_t, uint16_t> goPools;                       // pool -> how many show at once
    std::unordered_map<uint32_t, uint16_t> itemSetOf;   // parity pass: item -> its set (ISET)
    // item properties (RPRP + the converter's "R" lines): item_template.random_property, item_enchantment_template, ItemRandomProperties
    std::unordered_map<uint32_t, uint32_t> itemRandomProp;                                   // item -> item_enchantment_template entry
    struct RandEntry { uint32_t prop; float chance; };
    std::unordered_map<uint32_t, std::vector<RandEntry>> randTemplate;                       // entry -> (ItemRandomProperties id, chance %)
    struct CreatureClassStats { float health = 1, baseHealth = 1, mana = 0, baseMana = 0, armor = 0, str = 1, agi = 1, sta = 1, intel = 1, spi = 1, ap = 1, rap = 1, melee = 1, ranged = 1; };
    struct CreatureStatMods { uint8_t unitClass = 1; float health = 1, mana = 1, armor = 1, damage = 1, variance = 0.14f; };
    std::unordered_map<uint32_t, CreatureClassStats> creatureClassStats;                   // creature_classlevelstats: (class << 16 | level)
    std::unordered_map<uint32_t, CreatureStatMods> creatureStatMods;                       // creature_template: class and multipliers
    std::unordered_map<uint8_t, uint16_t> creatureClassTop;                                // the highest level a class has
    const CreatureClassStats* creatureStatsAt(uint8_t cls, uint32_t level) const {              // ObjectMgr::GetCreatureClassLevelStats
        auto top = creatureClassTop.find(creatureClassTop.count(cls) ? cls : (uint8_t)1);
        if (top == creatureClassTop.end()) return nullptr;
        auto it = creatureClassStats.find(((uint32_t)top->first << 16) | std::max<uint32_t>(1, std::min<uint32_t>(level, top->second)));
        return it == creatureClassStats.end() ? nullptr : &it->second;
    }
    std::unordered_map<uint32_t, std::pair<float, float>> spellThreat;                       // spell_threat: spell -> flat threat, multiplier
    std::vector<std::array<uint32_t, 3>> petAuras;                                          // spell_pet_auras: talent spell, pet entry (0: any), aura
    std::unordered_map<uint32_t, std::array<uint32_t, 3>> randProps;                         // id -> its three SpellItemEnchantment ids
    std::unordered_map<uint32_t, std::string> randPropNames;                                 // remainders 22 (I4): id -> "of the Bear" (spells.txt @randprop, ItemRandomProperties.dbc)
    uint32_t rollRandomProperty(uint32_t item, Rng& rng) const;                              // vMaNGOS Item::GenerateItemRandomPropertyId (0: none)
    // parity sweep 4
    struct QuestSpells { uint32_t learn = 0, cast = 0; };              // quest_template RewSpell / RewSpellCast
    std::unordered_map<uint32_t, QuestSpells> questSpells;
    std::unordered_map<uint32_t, uint32_t> itemReqSpell;   // IRSP: item_template.required_spell (Player::CanUseItem)
    // IRTG: item_required_target - item -> {(1 living / 2 dead, creature entry)} (Item::IsTargetValidForItemUse)
    std::unordered_map<uint32_t, std::vector<std::pair<uint8_t, uint32_t>>> itemReqTarget;
    // PNGN: pet_name_generation - demon entry -> {half-0 words, half-1 words} (ObjectMgr::GeneratePetName)
    std::unordered_map<uint32_t, std::array<std::vector<std::string>, 2>> petNameParts;
    std::unordered_map<uint32_t, std::string> trainerGreetings;   // TGRT: npc_trainer_greeting by creature entry (pack8, Q6)
    // AHC1 (docs/AUCTION_HOUSE_DESIGN.md): the items a generated auction house market lists, their historical unit price
    // (copper), selection weight, volatility (+-%), item class, common stack sizes; ahWeightSum: running weight totals
    struct AhCatalogEntry { uint32_t item = 0, price = 0, weight = 0; uint8_t volatility = 0, cls = 0, stack1 = 1, stack2 = 0, flags = 0; };
    std::vector<AhCatalogEntry> ahCatalog;
    std::vector<uint64_t> ahWeightSum;
    std::unordered_map<uint32_t, uint32_t> ahCatalogIndex;   // item -> index into ahCatalog
    const AhCatalogEntry* ahEntry(uint32_t item) const { auto it = ahCatalogIndex.find(item); return it == ahCatalogIndex.end() ? nullptr : &ahCatalog[it->second]; }
    std::unordered_map<uint32_t, uint32_t> questRewXp;   // QRXP: quest_template.RewXP (empty: an older pack, derived from RewMoneyMaxLevel)
    std::array<uint32_t, 64> exploreBaseXp{};                          // exploration_basexp by level
    struct AreaInfo { uint16_t map = 0; uint32_t zone = 0; uint16_t exploreBit = 0; uint32_t flags = 0; int16_t level = 0; };
    std::unordered_map<uint32_t, AreaInfo> areas;                      // AreaTable.dbc (converter: safelocs.txt "A" lines)
    struct Tavern { uint32_t id = 0; uint16_t map = 0; float x = 0, y = 0, z = 0, radius = 0, bx = 0, by = 0, bz = 0, bo = 0; };
    std::unordered_map<uint32_t, Tavern> taverns;                      // areatrigger_tavern
    const AreaInfo* areaInfo(uint32_t id) const { auto it = areas.find(id); return it == areas.end() ? nullptr : &it->second; }
    struct ItemSetInfo { std::array<uint32_t, 8> spells{}; std::array<uint8_t, 8> thresholds{}; uint16_t skill = 0, skillRank = 0; };
    std::unordered_map<uint32_t, ItemSetInfo> itemSets;   // ItemSet.dbc (converter: safelocs.txt "S" lines)
    std::unordered_map<uint32_t, LootTable> goLoot;                       // a chest's loot (data1)
    std::unordered_map<uint32_t, std::vector<LootItem>> goQuestLoot;
    std::unordered_map<uint32_t, std::vector<uint32_t>> questsByGoGiver, questsByGoEnder;
    const GoTemplate* gameObject(uint32_t entry) const;
    // WoWVita step 2
    std::vector<SpellInfo> spellInfos;
    std::unordered_map<uint32_t, uint32_t> spellInfoIndex;
    std::unordered_map<uint32_t, SpellCastTime> castTimes;        // spellidx.txt (the game's own DBCs, sdmc)
    std::unordered_map<uint32_t, SpellDurationRow> durations;
    std::unordered_map<uint32_t, SpellRangeRow> ranges;
    std::unordered_map<uint32_t, SpellRadiusRow> radii;
    bool spellIndexLoaded = false;
    std::unordered_map<uint32_t, SpellChainRow> spellChain;
    std::unordered_map<uint32_t, TrainerInfo> trainers;          // creature entry
    std::unordered_map<uint32_t, LevelStats> levelStats;          // (race << 16) | (class << 8) | level
    std::unordered_map<uint32_t, ClassLevelStats> classStats;     // (class << 8) | level
    std::vector<uint32_t> xpForLevel;                             // [level] -> xp to the next one
    std::unordered_map<uint32_t, CreateInfo> createInfo;          // (race << 8) | class
    std::unordered_map<uint32_t, std::vector<uint32_t>> createSpells;
    std::unordered_map<uint32_t, std::vector<CreateItem>> createItems;
    std::unordered_map<uint32_t, std::vector<CreateAction>> createActions;
    std::unordered_map<uint32_t, ItemStats> itemStats;
    // WoWVita step 3: spell modifiers' targets, procs, spell -> skill, the client's talents and skill lines
    std::unordered_map<uint32_t, uint64_t> spellAffect;   // spell << 2 | effect -> SpellFamilyMask
    std::unordered_map<uint32_t, ProcEvent> procEvents;
    std::unordered_multimap<uint32_t, SkillAbility> skillBySpell;
    w3n::TalentTable talents;
    w3n::SkillTable skillLines;
    // step 4: tools of spells, skinning, fishing, the game's locks.txt (Lock.dbc)
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> spellTotems;
    std::unordered_map<uint32_t, SkinInfo> skinning;
    std::unordered_map<uint32_t, std::vector<LootItem>> skinLoot, fishLoot, pickLoot;
    std::unordered_map<uint32_t, uint32_t> pickpocket;
    // creature weapons (CEQP / CEQI): vMaNGOS creature_equip_template, creature_template / creature_addon equipment_id
    struct VirtualItem { uint32_t display = 0, info0 = 0, info1 = 0; };   // UNIT_VIRTUAL_ITEM_SLOT_DISPLAY / _INFO
    struct EquipChoice { uint16_t probability = 1; VirtualItem slot[3]; };
    std::unordered_map<uint32_t, std::vector<EquipChoice>> equipTemplates;   // equipment id -> its choices
    std::unordered_map<uint32_t, uint32_t> creatureEquipment;              // creature entry -> equipment id
    std::unordered_map<uint32_t, int32_t> spawnEquipment;                  // spawn guid -> equipment id (0: none)
    std::unordered_map<uint32_t, VirtualItem> equipItems;                  // item -> its virtual item (script command 19)
    std::unordered_set<uint32_t> femaleCreatures;   // batch M (FGEN)   // batch K: creature -> pickpocket loot id (PICK)
    std::unordered_map<uint32_t, int16_t> fishingSkill;    // area / zone -> the skill its fish need (-70 at the start zones)
    w3n::LockTable locks;
    // step 5: flight masters' nodes, teleport targets, ships, mount displays (pack); the game's taxi.txt / transports.txt
    std::unordered_map<uint32_t, TaxiNodeInfo> taxiNodes;
    std::unordered_map<uint32_t, SpellTarget> spellTargets;
    std::vector<TransportInfo> transports;
    std::unordered_map<uint32_t, uint32_t> mountDisplays;   // creature entry -> display id
    std::unordered_map<uint64_t, TaxiTransition> taxiTransitions;   // in_path << 32 | out_path
    // step 7: dungeons and graveyards (the pack), WorldSafeLocs.dbc (the game's safelocs.txt)
    std::unordered_map<uint32_t, AreaTeleport> areaTeleports;          // areatrigger_teleport
    struct ScriptTarget { uint8_t type = 1; uint32_t entry = 0, condition = 0; };
    std::unordered_map<uint32_t, std::vector<ScriptTarget>> scriptTargets;
    std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> staticFlags;   // CSTF: creature_template static_flags1 / 2
    uint32_t staticFlags2(uint32_t entry) const { auto it = staticFlags.find(entry); return it == staticFlags.end() ? 0 : it->second.second; }
    // creature_template.inhabit_type (INHB; a creature not listed is the default 3, ground and water): Creature::CanWalk / CanSwim / CanFly
    std::unordered_map<uint32_t, uint8_t> inhabit;
    uint8_t inhabitType(uint32_t entry) const { auto it = inhabit.find(entry); return it == inhabit.end() ? 3 : it->second; }
    // COLH: per display id, CreatureModelData.collisionHeight / modelScale and the display's native scale
    // (modelScale x CreatureDisplayInfo.scale) - Unit::UpdateModelData / GetCollisionHeight, the breath threshold
    struct CollisionHeight { float ratio = 0.0f, nativeScale = 1.0f; };
    std::unordered_map<uint32_t, CollisionHeight> collisionHeights;
    const CollisionHeight* collisionHeight(uint32_t displayId) const {
        auto it = collisionHeights.find(displayId);
        return it == collisionHeights.end() ? nullptr : &it->second;
    }
    uint32_t staticFlags1(uint32_t entry) const { auto it = staticFlags.find(entry); return it == staticFlags.end() ? 0 : it->second.first; }   // spell_script_target (TARGET_*_SCRIPT_NEAR_CASTER)
    std::unordered_map<uint32_t, std::array<uint32_t, 4>> charmSpells;  // batch I: creature_template spell_id1-4 (a held creature's bar)
    std::unordered_map<uint32_t, MapInfo> mapInfo;                      // map_template
    std::vector<GraveyardLink> graveyards;                              // game_graveyard_zone
    std::unordered_map<uint32_t, ZoneWeather> weather;                  // WoWVita: game_weather by zone (WTHR)
    std::unordered_map<uint32_t, std::vector<uint32_t>> exploreQuests;  // area trigger -> quests it explores
    std::unordered_map<uint32_t, SafeLoc> safeLocs;
    std::unordered_map<uint32_t, CreatureLevelRange> creatureLevels;   // parity pass (CRLV)
    std::unordered_map<uint32_t, CreatureExtra> creatureExtra;         // parity pass: pet family, template spells, resistances
    std::unordered_map<uint32_t, PetLevelStats> petLevelStats;         // (entry << 8) | level
    std::unordered_map<uint32_t, std::array<uint32_t, 4>> petCreateSpells;
    const CreatureExtra* extraOf(uint32_t entry) const { auto it = creatureExtra.find(entry); return it == creatureExtra.end() ? nullptr : &it->second; }
    bool loadSafeLocs(const char* path);
    // WoWVita: repair costs (DurabilityCosts.dbc: item level -> 29 multipliers; DurabilityQuality.dbc: id -> mod)
    std::unordered_map<uint32_t, std::array<uint32_t, 29>> durCosts;
    std::unordered_map<uint32_t, float> durQuality;
    bool isInstance(uint32_t map) const { auto it = mapInfo.find(map); return it != mapInfo.end() && (it->second.type == 1 || it->second.type == 2); }
    // step 7: reputation
    std::unordered_map<uint32_t, FactionEntryInfo> factionEntries;      // Faction.dbc by id
    std::array<uint32_t, kRepListMax> factionByRepList{};               // reputation list id -> faction id
    std::unordered_map<uint32_t, OnKillRep> onKillRep;                  // by creature entry
    std::unordered_map<uint32_t, RepSpillover> repSpillover;            // by faction
    std::unordered_map<uint32_t, QuestRep> questRep;
    std::unordered_map<uint32_t, std::pair<uint16_t, uint16_t>> questSkill;   // Kalimdor audit (QSKL): quest -> skill, value                    // by quest
    std::unordered_map<uint32_t, ItemRep> itemRep;                      // by item
    struct ItemRank { uint8_t honor = 0, city = 0; };                   // IRNK: required_honor_rank / required_city_rank
    std::unordered_map<uint32_t, ItemRank> itemRank;                    // by item (Player::CanUseItem: CANT_EQUIP_RANK)
    struct GoRequirement { uint8_t type = 0; uint32_t reqGuid = 0; };   // GORQ: gameobject_requirement (0 dead creature, 1 active object)
    std::unordered_map<uint32_t, GoRequirement> goRequirements;          // by object spawn database guid
    struct GoPoolExtra { float chance = 0; uint32_t respawnMaxMs = 0; };// GPL2: pool chance %, spawntimesecsmax
    std::unordered_map<uint32_t, GoPoolExtra> goPoolExtra;              // by object spawn database guid
    std::unordered_map<uint32_t, std::string> goScriptName;             // GOSN: gameobject_template.script_name by entry
    const FactionEntryInfo* factionEntry(uint32_t id) const { auto it = factionEntries.find(id); return it == factionEntries.end() ? nullptr : &it->second; }
    // step 6: creature AI
    std::unordered_map<uint32_t, CreatureAIInfo> creatureAI;           // by creature entry
    std::vector<SpawnExtra> spawnExtra;                                  // by spawn index (SPWN order)
    std::unordered_map<uint32_t, std::vector<AISpellEntry>> spellLists;  // creature_spells
    std::unordered_map<uint32_t, std::vector<EventAIEvent>> eventAI;     // by creature entry
    std::unordered_map<uint32_t, std::vector<ScriptStep>> aiScripts, genericScripts;
    // batch B: the other database script tables by kind (kScriptEvent .. kScriptWaypoint), conditions, gossip, escorts
    std::array<std::unordered_map<uint32_t, std::vector<ScriptStep>>, 9> dbScripts;
    const std::vector<ScriptStep>* dbScript(uint8_t kind, uint32_t id) const {
        if (kind >= dbScripts.size()) return nullptr;
        auto it = dbScripts[kind].find(id);
        return it == dbScripts[kind].end() || it->second.empty() ? nullptr : &it->second;
    }
    std::unordered_map<uint32_t, ConditionDef> conditions;
    std::unordered_map<uint32_t, std::vector<WaypointNode>> waypointsSpecial;   // creature_movement_special
    std::unordered_map<uint32_t, uint32_t> gossipMenuOf;                     // creature entry -> gossip_menu_id
    std::unordered_map<uint32_t, std::vector<GossipMenuRow>> gossipMenus;
    std::unordered_map<uint32_t, uint32_t> addonDisplay;                      // CADI: creature_addon.display_id by database guid
    std::unordered_map<uint32_t, std::vector<GossipOptionDef>> gossipOptions;   // by menu, in option order (menu 0: the default options)
    std::unordered_map<uint32_t, NpcTextDef> npcTexts;
    std::unordered_map<uint32_t, uint32_t> npcGossipText;                    // npc_gossip: creature spawn guid -> npc_text id (menu 0's greeting)
    std::unordered_map<uint32_t, std::unordered_map<uint32_t, uint8_t>> vendorKind;   // VNDK: entry -> item -> 1 npc_vendor / 2 npc_vendor_template / 3 both
    std::unordered_map<uint32_t, PoiDef> pois;                               // GPOI: points_of_interest by entry
    std::unordered_map<uint64_t, uint32_t> gossipPoi;                        // GPOI: (menu << 32 | option id) -> action_poi_id
    std::unordered_map<uint32_t, std::vector<EscortDef>> escorts;            // by creature entry
    std::unordered_map<uint32_t, QuestHooks> questHooks;
    std::vector<uint32_t> goSpawnGuid;                                       // GOBJ order -> database guid
    std::unordered_map<uint32_t, uint32_t> goSpawnByGuid;
    std::unordered_map<uint32_t, ItemExtra> itemExtra;                       // batch C
    std::unordered_map<uint32_t, EnchantDef> enchants;                       // (the game's safelocs.txt "E" lines)
    std::unordered_map<uint32_t, uint16_t> enchantCharges;                  // spell_enchant_charges (ENCH)
    std::unordered_map<uint32_t, float> enchantPpm;                         // spell_proc_item_enchant
    std::unordered_map<uint32_t, uint32_t> petFoodMask;                     // batch E: CreatureFamily.dbc (safelocs.txt "F")
    std::unordered_map<uint32_t, PetFamilyScale> petFamilyScale;            // CreatureFamily.dbc scale by level (safelocs.txt "F", optional columns)
    std::unordered_map<uint32_t, std::string> petFamilyName;                // pack8: CreatureFamily.dbc Name (safelocs.txt "F", trailing tab field)
    std::string petDefaultName(uint32_t entry) const;                       // pack8: Pet::InitializeDefaultName (family name, else template name)
    std::vector<std::string> profaneNamePatterns;                           // pack8: NamesProfanity.dbc regexes (safelocs.txt "X")
    std::vector<std::string> reservedNamePatterns;                          // pack8: NamesReserved.dbc regexes (safelocs.txt "Y")
    std::unordered_map<uint32_t, uint32_t> bankPrices;                     // BankBagSlotPrices.dbc ("K"): the price of bank bag slot n
    std::unordered_map<uint32_t, uint32_t> stablePrices;                    // StableSlotPrices.dbc ("T")
    struct QuestMail { uint32_t mailTemplate = 0, delaySecs = 0, money = 0; };
    std::unordered_map<uint32_t, QuestMail> questMail;                      // batch F (QMAL)
    std::unordered_map<uint32_t, std::vector<LootItem>> mailLoot;           // mail_loot_template by template
    struct QuestHook { uint8_t kind = 0; uint32_t id = 0, quest = 0; std::string text; };   // batch G (HOOK): 1 trigger 2 gossip 3 object
    std::vector<QuestHook> cppQuestHooks;
    // an item's applied enchants for its stats: permanent, temporary, and the three its random property gives
    std::array<uint32_t, 5> itemEnchantIds(const ItemEnchants& en) const {
        std::array<uint32_t, 5> r = {en.perm, en.temp, 0, 0, 0};
        if (en.prop) if (auto it = randProps.find(en.prop); it != randProps.end()) { r[2] = it->second[0]; r[3] = it->second[1]; r[4] = it->second[2]; }
        return r;
    }
    const EnchantDef* enchant(uint32_t id) const { auto it = enchants.find(id); return it == enchants.end() ? nullptr : &it->second; }
    std::unordered_map<uint32_t, std::vector<LootItem>> itemLoot, disenchantLoot;
    const ItemExtra* itemExtraOf(uint32_t entry) const { auto it = itemExtra.find(entry); return it == itemExtra.end() ? nullptr : &it->second; }
    const QuestHooks* hooksOf(uint32_t quest) const { auto it = questHooks.find(quest); return it == questHooks.end() ? nullptr : &it->second; }
    std::unordered_map<uint32_t, BroadcastText> texts;
    std::unordered_map<uint32_t, uint32_t> textSounds;   // pack2: BTSN rows, kept so a BTSN section read before its BTXT/BTX2 still lands
    struct QuestGreeting { uint32_t emote = 0, emoteDelay = 0; std::string text; };
    std::unordered_map<uint64_t, QuestGreeting> questGreetings;   // pack7 QGRT: entry | type<<32 (0 creature, 1 object)
    const QuestGreeting* questGreeting(uint32_t entry, uint8_t type) const {
        auto it = questGreetings.find((uint64_t)entry | ((uint64_t)type << 32));
        return it == questGreetings.end() ? nullptr : &it->second;
    }
    std::unordered_set<std::string> reservedNames;   // pack7 RSVN: reserved_name, lowercased (IsReservedName)
    struct AreaTriggerScript { uint32_t script = 0, condition = 0, cooldown = 0; };
    std::unordered_map<uint32_t, AreaTriggerScript> areaTriggerScripts;   // pack7 ATRG: trigger id -> its DB script gate
    std::unordered_map<uint32_t, std::vector<SpellGroupMember>> spellGroups;   // pack2 (SPGR): spell -> its ruled groups
    std::unordered_map<uint32_t, uint8_t> spellElixir;   // pack2 (SPGR): spell -> spell_elixir mask (flask = both low bits, well-fed 0x10)
    std::unordered_map<uint32_t, std::vector<WaypointNode>> waypointsByGuid, waypointsByEntry;
    std::unordered_map<uint32_t, GroupMember> groups;                    // by member's spawn guid
    std::unordered_set<uint32_t> groupLeaders;                           // spawn guids some group row points at (a leader need not have a row of its own)
    std::unordered_set<uint32_t> formationLeaders;                       // r14: leaders of groups with OPTION_FORMATION_MOVE (any member row: m_options is group-wide)
    std::unordered_map<uint32_t, CreatureLink> links;                    // by spawn guid
    std::unordered_map<uint32_t, CreatureAddon> addons;                  // by spawn guid
    std::unordered_map<uint32_t, FactionTpl> factionTemplates;
    std::unordered_map<uint32_t, uint32_t> spawnByGuid;                  // spawn guid -> spawn index
    // WoWVita: the holidays (GEVT): the events, which spawns each brings (> 0) or takes away (< 0) while it runs, the quests it
    // offers, the creatures it changes (by spawn index)
    // The Scourge Invasion spawns (SCIN: event 81 instance bosses, events 90-95 attacked zones, 17's Argent
    // emissaries, 96-99 the Argent Dawn tiers; offline_scourge.cpp)
    struct ScourgeSpawn { uint16_t event = 0; bool isGo = false; uint16_t map = 0;   // u16: instance maps pass 255 (stage 5)
                          uint32_t guid = 0, entry = 0;
                          float x = 0, y = 0, z = 0, o = 0, rot[4] = {0, 0, 0, 0}; };
    std::vector<ScourgeSpawn> scourgeSpawns;
    std::vector<GameEventDef> gameEvents;
    std::vector<int16_t> spawnEvent, goSpawnEvent;                       // per spawn index (0: none); filled when GEVT is there
    std::unordered_map<uint32_t, uint16_t> questEvent;                   // quest -> event (game_event_quest)
    std::unordered_map<uint32_t, std::vector<GameEventCreatureChange>> eventCreatureChanges;   // spawn index -> changes
    const GameEventDef* gameEvent(uint16_t id) const {
        for (const GameEventDef& e : gameEvents) if (e.id == id) return &e;
        return nullptr;
    }
    bool hasCreatureAI = false;
    const CreatureAIInfo* creatureAIInfo(uint32_t entry) const { auto it = creatureAI.find(entry); return it == creatureAI.end() ? nullptr : &it->second; }
    const FactionTpl* factionTpl(uint32_t id) const { auto it = factionTemplates.find(id); return it == factionTemplates.end() ? nullptr : &it->second; }
    w3n::TaxiTable taxiPaths;                                // P from to cost [pathId]
    // the TaxiPathNode path of from -> to (taxi.txt's path id; an older file: the path whose ends are at the two nodes), 0 = none
    uint32_t taxiPathId(uint32_t from, uint32_t to) const;
    mutable std::unordered_map<uint64_t, uint32_t> taxiPathCache_;
    mutable w3n::TransportTable pathNodes;                   // T path node map x y z flags delay
    uint64_t affectMask(const SpellInfo& s, int k) const {
        auto it = spellAffect.find(s.id << 2 | (uint32_t)k);
        return it != spellAffect.end() ? it->second : (uint64_t)s.itemType[k];
    }
    // crit / dodge per point of agility, [class][level] (vMaNGOS player_crit_per_agility / _dodge_; gaps interpolated)
    float critPerAgility[12][61] = {}, dodgePerAgility[12][61] = {};
    const SpellInfo* spellInfo(uint32_t id) const;
    const ItemStats* itemStat(uint32_t entry) const;
    // spell values with the index tables (fallbacks when spellidx.txt is missing)
    int32_t castTimeMs(const SpellInfo& s, uint32_t level) const;
    float bonusCoefficient(const SpellInfo& s, int k) const;   // SpellCaster::SpellBonusWithCoeffs: the table's coefficient, else the default one with the level penalty
    mutable std::unordered_map<uint32_t, float> bonusCoefCache_;
    int32_t durationMs(const SpellInfo& s, uint32_t level) const;
    float rangeMax(const SpellInfo& s) const;
    float rangeMin(const SpellInfo& s) const;
    float radius(const SpellInfo& s, int effect) const;
    // WoWVita: quest lookups (indexQuests after loading)
    std::unordered_map<uint32_t, uint32_t> questIndex;                     // id -> index in quests
    std::unordered_map<uint32_t, std::vector<uint32_t>> questsByGiver, questsByEnder;   // creature entry -> quest ids
    std::unordered_map<uint32_t, std::vector<uint32_t>> questPrevChain;   // parity audit Q1: quest -> quests whose NextQuestInChain it is
    std::unordered_map<uint32_t, uint32_t> questStartItem;                // parity audit Q4: quest -> the item that begins it
    const QuestDef* quest(uint32_t id) const;
    void indexQuests();

    const CreatureTemplate* creature(uint32_t entry) const;
    const LootTable* lootTable(uint32_t id) const;
    const ItemTemplate* item(uint32_t entry) const;
    const SpellDef* spell(uint32_t id) const;
    bool hostile(uint32_t a, uint32_t b) const;
    void setHostility(std::vector<HostilePair> pairs) { hostility = std::move(pairs); hostileIdxFor_ = (size_t)-1; }   // WoWVita
    // WoWVita: a HOST pair whose first faction has bit 31 set means "may be attacked, but does not attack first"
    // (the yellow, neutral creatures of a whole-world pack). hostile() ignores those pairs.
    static constexpr uint32_t kNeutralFlag = 0x80000000u;
    bool attackable(uint32_t a, uint32_t b) const;
    mutable std::unordered_set<uint64_t> neutralIdx_;
    // WoWVita: hash indexes for a whole-continent pack (built on first use, rebuilt if a vector grew)
    mutable std::unordered_map<uint32_t, uint32_t> creatureIdx_, itemIdx_, lootIdx_;
    mutable std::unordered_set<uint64_t> hostileIdx_;
    mutable size_t hostileIdxFor_ = (size_t)-1;
    // Referential integrity report for the converter-side validator and the runtime loader.
    std::vector<std::string> validate() const;
};

// ---------------------------------------------------------------- runtime entities
struct Entity;

struct Aura {
    uint32_t spell = 0;
    uint64_t caster = 0;
    uint32_t endMs = 0, nextTickMs = 0;
    int32_t amount = 0;
    uint8_t kind = 0;                  // SpellKind
    uint8_t school = 0;
    uint8_t stacks = 1;
};

struct Cooldown { uint32_t spell = 0, endMs = 0, lengthMs = 0; };

struct LootSlotState { uint32_t item = 0; uint16_t count = 0; bool taken = false; uint32_t prop = 0; };   // prop: parity audit I4, rolled at generation (LootItem constructor), shown in the window, kept on take

struct Entity {
    bool used = false;
    uint64_t guid = 0;
    uint32_t entry = 0;
    uint8_t objType = 3;               // ObjType: 3 unit, 4 player
    bool self = false, bot = false, playerLike = false;
    int8_t botIndex = -1;

    float x = 0, y = 0, z = 0, o = 0;
    float homeX = 0, homeY = 0, homeZ = 0, homeO = 0;
    float groundQx = 1e9f, groundQy = 1e9f;   // where the ground was last asked (not every step)
    float wetQx = 1e9f, wetQy = 1e9f, wetQdepth = 0;   // where the water depth was last asked (a ground- or water-bound creature's steps)
    float speed = 7.0f, combatReach = 1.5f, boundingRadius = 0.5f, scale = 1.0f;

    int32_t hp = 1, power = 0;
    uint32_t maxHp = 1, maxPower = 0;
    uint8_t powerType = 0, level = 1, rank = 0, creatureType = 7;
    uint32_t faction = 0;
    uint64_t displayId = 0;
    uint32_t npcFlags = 0;
    bool dead = false;

    float dmgMin = 1, dmgMax = 2;   // parity audit N4: vMaNGOS keeps float base damage (CalculateDamage frand + rand_dither)
    uint32_t attackMs = 2000, armor = 0;

    uint64_t victim = 0, target = 0;
    uint32_t nextSwingMs = 0, respawnAtMs = 0;
    uint32_t diedAtMs = 0, respawnDelayMs = 0;   // parity audit N5: the corpse's death time and spawntimesecs (AllLootRemovedFromCorpse)
    uint8_t extraAtk = 0;      // Unit::m_extraAttacks: extra swings pending (non-zero for the whole extra swing)
    bool extraMute = false;    // Unit::m_extraMute: inside the extra-attack loop
    uint32_t lastDamageMs = 0, lastThreatMs = 0;
    int32_t incomingDamage = 0;        // decayed "recent incoming damage" for features

    struct ThreatEntry { uint64_t who = 0; int32_t value = 0; int32_t temp = 0; } threat[kMaxThreat];   // temp: a taunt's share of value (ThreatManager::tauntApply)
    uint8_t threatCount = 0;

    Aura auras[kMaxAuras];
    uint8_t auraCount = 0;

    Cooldown cooldowns[kMaxCooldowns];
    uint8_t cooldownCount = 0;

    uint32_t castSpell = 0, castEndMs = 0, castStartMs = 0;
    uint64_t castTarget = 0;
    uint32_t castInterruptible = 0;    // 0 = not interruptible (creature filler casts are)
    uint32_t gcdEndMs = 0;

    std::array<uint32_t, kMaxSpellsPerUnit> spells{};
    uint8_t spellCount = 0;

    LootSlotState loot[kMaxLoot];
    uint8_t lootCount = 0;
    uint32_t lootMoney = 0;
    bool looted = false;

    // Creature behaviour state.
    uint8_t aiState = 0;               // 0 idle, 1 chase, 2 combat, 3 evade, 4 dead
    uint32_t nextAbilityMs = 0;
    uint32_t stunnedUntilMs = 0;
    // Fleeing / ConfusedMovementGenerator: where a feared or confused unit is going, and when it picks again
    uint8_t heldMove = 0;                // 0 none, 1 fleeing (fear), 2 confused
    float heldX = 0, heldY = 0, heldOX = 0, heldOY = 0;   // the point; (confused) the spot it was on when it began
    uint32_t heldNextMs = 0;
    uint32_t lastAlertMs = 0;  // CreatureAI::m_uLastAlertTime (stealth alerts: one in 10 s)
    uint32_t distractMs = 0;   // (Distract: stunnedUntilMs's share of it, cleared by damage)

    // Bot state (filled by offline_bots.cpp).
    uint8_t botRole = 0;
    uint8_t tacticalMode = 0;          // 0 follow, 1 assist, 2 stay, 3 retreat
    uint32_t nextDecisionMs = 0;
    uint8_t lastAction = 7;            // previous action category (feature 24)
    uint32_t moveTargetValidUntil = 0;
    float followX = 0, followY = 0;   // WoWVita: a following companion's position at the start of its stuck check
    uint32_t followSinceMs = 0;       // ... and when that was (0: not checking)
    float followAnchorX = 0, followAnchorY = 0, followAnchorZ = 0, followGoalX = 0, followGoalY = 0;
    float followBestDistance = 0, followAnchorYaw = 0;
    bool playerTranslating = false; // transient player input
    bool playerAirborne = false;   // #203: the player's last movement packet had the jump / falling flag
    bool followAnchorValid = false, followSettled = false;
    uint32_t followRetryMs = 0;
    uint32_t companionMountRetryMs = 0;   // #145: next time a companion may retry summoning its mount
    // remainders 24 (T3): a companion's own mirror timers (Player::UpdateMirrorTimers):
    // breath/fatigue left (ms), ms toward the next lava pulse, and where it stood last
    // environment tick (a ground-snap drop past the fall gate is its fall - bots have no
    // falling physics of their own)
    uint32_t envBreathMs = 60000, envFatigueMs = 60000, envBreathPulseMs = 0, envFatiguePulseMs = 0;
    uint32_t envBreathMaxMs = 0;   // the breath bar's duration last tick (an interval change keeps the elapsed time)
    int32_t envLavaMs = 0;
    float envPrevX = 0, envPrevY = 0, envPrevZ = 0;
    bool envPrevSet = false;
    float moveX = 0, moveY = 0;
    float moveStopAt = 0.4f;           // arrival radius of the current move order (chase vs formation)
    bool moving = false;
    uint64_t tramRide = 0; // transient companion carriage attachment
    uint32_t pathRunUntilMs = 0;   // running along a waypoint path (patrolling guards): not thinned out when far (it would jump 5 times a second)
    uint32_t lastMoveSendMs = 0;
    uint8_t netMoveState = 0;          // 0 idle/unknown, 1 "moving" sent, 2 "stopped" sent
    float netMoveSpeed = 0;             // speed actually used by the latest authoritative movement step
    bool netMoveRun = true;              // whether that movement step used run mode (false = walk mode)
    float netO = 0;                    // the orientation the client was last told
    float netSpl[6] = {};              // the last spline sent: start and end (the client's own position along it is what the next one starts from)
    uint32_t netSplMs = 0, netSplDur = 0;
    uint32_t recoveringUntilMs = 0;
    // WoWVita: world objects (objType 5, their own pool): type, state (0 open / active, 1 closed / ready), spawn index
    uint8_t goType = 0, goState = 1;
    uint8_t goHomeState = 1, goLootState = 0;   // T5: spawn state; 0 ready, 1 activated, 2 just deactivated/restocking
    uint32_t goFlags = 0, goCooldownMs = 0;     // T5: GAMEOBJECT_FLAGS (incl. IN_USE) and reset/restock/partial-loot time
    int32_t goSpawn = -1;
    bool goRolled = false;
    int16_t goCharges = -1;   // a spellcaster object with limited charges (Lightwell): -1 not counted yet
    uint8_t goUses = 0, goMaxUses = 0;   // a chest emptied goUses times; it goes after goMaxUses (rolled from data4..data5, 0 = not rolled)
    bool gatherSkillup = false;   // WoWVita step 4: one skill-up per node until it respawns (vMaNGOS skill-up list)
    bool pickpocketed = false;
    uint8_t reactState = 2;       // batch L: SET_REACT_STATE (0 passive, 1 defensive, 2 aggressive)    // batch K: its pockets already picked (this life)
    uint32_t corpseDoneMs = 0;    // a corpse with nothing left to take (empty, or skinned and emptied): it despawns at this time (30 s after)
    uint8_t skinState = 0;        // a corpse: 0 nothing, 1 skinnable (looted, has skinning loot), 2 skinned
    uint64_t owner = 0;           // a summoned object's caster (the fishing bobber's GAMEOBJECT_CREATED_BY)
    bool flying = false;          // WoWVita step 5: on a flight master's mount (nothing attacks it, it attacks nothing)
    uint8_t sheathState = 1;      // SheathState (UNIT_FIELD_BYTES_2 byte 0): 0 unarmed/sheathed, 1 melee, 2 ranged
                                  // (Creature constructor + creature_addon; script command 51)
    bool vertMove = false; float vertDestZ = 0;   // a straight climb / sink under way (Ayamiss's MovePoint): the spline goes up, not ahead
    bool scriptFly = false;       // MOVEFLAG_FLYING from script command 77 (SetFly): no ground snap, flying spline/anim
    bool netFlySent = false;      // the fly state the client was last told (a toggle is sent as a facing packet)
    // WoWVita step 6: what the creature AI changes on the wire, and its own switches
    uint32_t unitFlags = 0, emoteState = 0, mountDisplay = 0;
    uint32_t virtDisplay[3] = {0, 0, 0}, virtInfo[3][2] = {{0, 0}, {0, 0}, {0, 0}};   // the weapons it shows (main, off, ranged)
    bool tmplFlags = false;       // its template's unit flags are on (at spawn / respawn / UPDATE_ENTRY, as the core: not when its AI first wakes)
    uint8_t standState = 0;
    uint32_t playerDmgTaken = 0, otherDmgTaken = 0;   // parity audit: Creature::CountDamageTaken (players and their pets / everyone else)
    bool partyTapped = false;   // parity audit N11: the party (not itself) damaged it - Creature::SetLootRecipient's tap
    float dbAp = 0, dbRap = 0;   // a creature's database attack power (creature_classlevelstats): its weapon damage scales with the AP it has now over this
    float createStr = 0, createAgi = 0, createInt = 0, createSpi = 0, createSta = 0;   // (Creature::GetCreateStat)
    uint32_t baseMana = 0;   // creature_classlevelstats base_mana (not x mana_mod): percent-of-base-mana costs
    uint8_t unitClass = 0;                 // a creature's class (creature_template unit_class)
    uint32_t nextRegenMs = 0;              // Creature::RegenerateAll: every REGEN_TIME_CREATURE_FULL (5 s)   // a creature's created Strength / Agility (the AP from a change is the difference)
    bool aiNoMelee = false;       // casting, or a ranged caster / script turned melee off
    bool noRegen = false;         // CSTATE_REGEN_HEALTH cleared by a script (the WC Disciple while protected): no automatic regen
    bool summoned = false;        // by a script (no respawn: despawnMs)
    uint64_t summoner = 0;        // who summoned it (SummonedCreatureJustDied / Despawn go to it)
    uint8_t summonType = 0;       // N9 remainders 17: TempSummonType of a TEMP_SUMMON (0: plain despawnMs)
    uint32_t summonLifeMs = 0;    // its despawn delay, for the types whose timer resets / starts at death
    uint32_t summonTimerEndMs = 0;   // when the current despawn timer runs out (0: not running)
    bool keepFar = false;         // (a script's walker: kept in the world however far from the player - Stitches)
    bool activePinned = false;    // r14: an active object by template/group (formation member or leader, or
                                  // CREATURE_STATIC_FLAG_LARGE_AOI): Creature::AddToWorld / LoadFromDB set
                                  // SetActiveObjectState, so its grid never unloads under it; here it is
                                  // kept in the pool however far the player goes (bounded: updateActivation)
    bool loadedByDbScript = false; // a DB script loaded this spawn in a resident map grid
    bool noLoot = false;          // Kalimdor audit: a script's summon that drops nothing
    bool noXp = false;            // SetNoXP: a script's summon that gives no experience (Shakes O'Breen's naga)
    float aggroOverride = 0.0f;   // > 0: this creature's own aggro radius, not its template's (the Blackrock Spire stadium's spectators)
    bool hidden = false;          // batch I: an invisible trigger - never sent to the client, never aggroes, never a target
    bool invisHidden = false;     // hidden by its invisibility (SPELL_AURA_MOD_INVISIBILITY) the player does not detect
    // parity pass: a pet / guardian / totem of the party's (offline_pets.cpp)
    uint64_t petOwner = 0;
    uint64_t scriptFollowTarget = 0; // DB_SCRIPT_FOLLOW_ESCORT (command 93) / MOVEMENT follow (command 20)
    float scriptFollowDist = 2.0f, scriptFollowAngle = 3.14159265f;   // N7: MoveFollow dist/angle (93: PET_FOLLOW_DIST, behind)
    bool scriptFollowAny = false;   // N7: command 20 follows any unit; 93's escort follow ends on a hostile target
    uint8_t petKind = 0;          // 1 pet (demon / hunter pet), 2 guardian, 3 totem
    bool petHunter = false, petRenamed = false;
    std::string petDisplayName;   // pack6: a summoned demon's generated name (GeneratePetName); empty: the template's
    uint32_t petHappiness = 999000;   // batch E: POWER_HAPPINESS (333000 a state: unhappy / content / happy)
    uint8_t petLoyalty = 6;
    int32_t petLoyaltyPts = 0;
    uint32_t petHappyAt = 0, petLoyalAt = 0, petFeedLeft = 0, petFeedAmount = 0, petFeedAt = 0;
    uint32_t petXp = 0;   // a hunter's pet's experience toward its next level (GetXPForPetLevel: a quarter of a player's)
    uint8_t petReact = 1, petCommand = 1;   // passive / defensive / aggressive; stay / follow / attack
    bool petDisabled = false;             // parity audit P4 second pass: CharmInfo disabled while the owner is mounted
    bool petStaySet = false;               // parity audit P4: COMMAND_STAY's spot (CharmInfo stay position): it returns there
    // CharmInfo's order flags (PetAI::CanAttack / HandlePetCommand): a commanded attack
    // chases even from stay and may take a crowd-controlled target; returning under a
    // Follow order (or a fresh charm) picks no fight of its own until it arrives
    bool petCommandAttack = false, petReturning = false, petCommandFollow = false;
    uint64_t petFollowGuid = 0;            // pack2: MoveFollow a creature, not the owner (Umi's Yeti trails the NPC it is released beside)
    float petStayX = 0, petStayY = 0, petStayZ = 0;
    int8_t totemSlot = -1;
    uint32_t petSpells[4] = {0, 0, 0, 0};
    uint8_t petAutocast = 0;
    uint32_t petSummonSpell = 0;   // remainders 24 (P4): UNIT_CREATED_BY_SPELL - its reagents are refunded on a far despawn
    uint32_t petNumber = 0, petNameTimestamp = 0, petNextThinkMs = 0, deadSinceMs = 0, totemPulseMs = 0;   // UNIT_FIELD_PETNUMBER / _PET_NAME_TIMESTAMP
    uint32_t despawnMs = 0;       // a summoned object goes at this time
    uint32_t pausedUntilMs = 0;        // WoWVita: ".z pause" (0xFFFFFFFF = until ".z unpause")
    uint32_t turnedUntilMs = 0;     // batch J: a companion mind-controlled by a boss (True Fulfillment, Chains of Kel'Thuzad): fights the group
    uint32_t trapArmMs = 0;            // batch D: a trap object springs from then on
    uint64_t charmedBy = 0;            // batch C2: Mind Control's caster (it fights for them)
    uint32_t charmFaction = 0;         // (its own faction meanwhile)
    uint32_t breakFreeMs = 0;          // a warlock's Infernal: when its Enslave Demon (20882) ends and it turns on the caster
    bool comeStay = false;             // WoWVita: ".z comestay": walk to (stayX, stayY), then hold there
    float stayX = 0, stayY = 0;

    // Player-only profile pointer index (-1 = none).
    int8_t profileIndex = -1;

    uint32_t levelXp = 0, nextLevelXp = 0;
    uint32_t money = 0;

    bool alive() const { return !dead && hp > 0; }
    bool inCombat() const { return victim != 0; }   // (the swing target only; World::inCombatWith is the real test)
};


// ---------------------------------------------------------------- WoWVita step 2: the spell engine's state of a unit
// (offline_spells.cpp). Units that use whole spells (the player now) keep it in World::spellState_, by guid.
struct EAura {
    uint32_t spell = 0;
    uint64_t caster = 0;
    uint8_t effMask = 0, stacks = 1, slot = 0xFF, casterLevel = 1;
    bool positive = true, passive = false;
    bool triggered = false;   // F8: applied by a proc/trigger (debuff-limit score cap)
    int16_t charges = 0;
    uint32_t startMs = 0, endMs = 0, durationMs = 0;     // endMs 0 = until cancelled
    uint16_t type[3] = {0, 0, 0};
    int32_t amount[3] = {0, 0, 0}, misc[3] = {0, 0, 0};
    uint32_t period[3] = {0, 0, 0}, nextTick[3] = {0, 0, 0};
    uint32_t sourceItem = 0;
    uint32_t procReadyMs = 0;   // WoWVita step 3: a proc with a cooldown (spell_proc_event) fires again from here
    uint8_t drGroup = 0, drLevel = 0;   // parity audit F9: diminishing-returns group / level this aura was applied at
    uint32_t heartbeatMs = 0;   // vMaNGOS PvE heartbeat resist: next 5 s re-roll (0 = none)
    float heartbeatHit = 0;     // the hit chance rolled against at each heartbeat (set at apply)
};
struct UnitSpellState {
    // Internal effects include hidden passives and equipment bonuses, not just the 48 wire slots.
    static constexpr int kMaxAuras = 128;
    EAura auras[kMaxAuras];
    int auraCount = 0;
    // parity audit F9: diminishing returns per group (vMaNGOS DiminishingGroup order, 18 groups):
    // the level the next application gets, how many auras of the group are up, and when the level resets
    // (15 s after the last aura of the group leaves)
    uint8_t drLevel[18] = {}, drActive[18] = {};
    uint32_t drResetMs[18] = {};
    uint32_t drStampSpell = 0, drStampMs = 0;   // the multi-effect application already counted (same spell/caster/ms)
    uint64_t drStampCaster = 0;
    uint8_t drStampGroup = 0, drStampLevel = 0;
    bool auraFieldsDirty = true, statsDirty = true;
    float threatSchool[7] = {1, 1, 1, 1, 1, 1, 1};   // the threat multiplier by school (Defensive Stance, Righteous Fury ...)
    // the totals the client shows (UNIT_FIELD_STAT0.. / RESISTANCES / ATTACK_POWER / PLAYER_*_PERCENTAGE)
    int32_t baseStat[5] = {}, stat[5] = {}, posStat[5] = {}, negStat[5] = {};
    int32_t resist[7] = {};                 // armor, holy, fire, nature, frost, shadow, arcane
    int32_t attackPower = 0, apMods = 0, rangedAttackPower = 0, rapMods = 0;
    int32_t dmgDone[7] = {}, dmgTakenFlat[7] = {}, healDone = 0;   // dmgTakenFlat: SPELL_AURA_MOD_DAMAGE_TAKEN (Judgement of the Crusader ...)
    float dmgDoneMult[7] = {1, 1, 1, 1, 1, 1, 1}, dmgTakenMult[7] = {1, 1, 1, 1, 1, 1, 1}, healDoneMult = 1, healTakenMult = 1;
    float crit = 0, offCrit = 0, rangedCrit = 0, spellCrit = 0, dodge = 0, parry = 0, block = 0, hit = 0, spellHit = 0;   // offCrit: crit with the off-hand weapon's skill (parity audit F2)
    float hitOff = 0, hitRanged = 0;   // I2: MOD_HIT_CHANCE is weapon-based per hand (GetWeaponBasedAuraModifier)
    float dmgHandMult[3] = {1, 1, 1};   // I2: weapon-dependent MOD_DAMAGE_PERCENT_DONE per hand (main / off / ranged)
    float spellCritSchool[7] = {0, 0, 0, 0, 0, 0, 0};   // parity audit C4: MOD_SPELL_CRIT_CHANCE_SCHOOL by school
    float speedMult = 1, swimMult = 1, backMult = 1, meleeHasteMult = 1, rangedHasteMult = 1, castSpeedMult = 1, threatMult = 1;
    uint32_t baseHp = 0, baseMana = 0;
    int32_t regenMp5 = 0, regenHp5 = 0;
    int32_t mp5Aura = 0;                    // the part from auras (drinks, Blessing of Wisdom, gear): not stopped by casting
    // parity pass: the ranged weapon and the off hand (Player::UpdateDamagePhysical for RANGED / OFF_ATTACK)
    float rangedDmgMin = 0, rangedDmgMax = 0, offDmgMin = 0, offDmgMax = 0;
    // parity audit I2: a weapon's secondary damage entries (dmg2..5, "+X-Y Fire damage") and each hand's
    // primary school, by hand index 0 main / 1 off / 2 ranged (Player::_ApplyItemBonuses registers all five)
    float extraDmgMin[3][4] = {}, extraDmgMax[3][4] = {};
    uint8_t extraDmgSchool[3][4] = {}, weaponSchool[3] = {};
    uint32_t rangedAttackMs = 0, offAttackMs = 0, nextOffSwingMs = 0;
    uint32_t autoRepeatSpell = 0, nextRangedMs = 0, lastMovedMs = 0;   // Auto Shot / Shoot / Throw
    uint32_t badFacingMs = 0;   // #204: last BADFACING told to the player (throttled; the swing / shot is held meanwhile)
    uint64_t autoRepeatTarget = 0;
    float regenWhileCasting = 0;            // the part of spirit regen that goes on while casting
    // Player::RegenerateAll's inputs (vMaNGOS), per 2 s tick
    float hpSpiritTick = 0, mpSpiritTick = 0, hpRegenPct = 1, enRegenPct = 1, rageRegenPct = 1, regenCombatPct = 0, foodPerTick = 0, hpCarry = 0;
    // Unit::StartReactiveTimer (4 s): [1] dodge / block / parry taken (aura state DEFENSE: Revenge, Riposte, Mongoose Bite), [2] a hunter's parry
    // (aura state 7: Counterattack), [5] a warrior's Overpower (its combo point). The target is who the blow came from / was aimed at
    uint32_t reactiveEnd[6] = {}; uint64_t reactiveTarget[6] = {};
    float rageFrac = 0;                     // the tenths of rage not yet a whole point
    bool interruptRegen = false;            // SPELL_AURA_INTERRUPT_REGEN (rage stays)
    int32_t powerStore[6] = {};             // each power type keeps its own value (a druid's mana while a cat or bear: vMaNGOS has a field a power)
    uint8_t powerStored = 0;                // (bit a power type: powerStore holds a value)
    uint32_t transformDisplay = 0;          // SPELL_AURA_TRANSFORM (56): the model of the creature it turns the unit into (0: none)
    uint32_t preTransformDisplay = 0;       // (a creature's model before it, put back when the aura goes)
    uint8_t form = 0;                       // ShapeshiftForm (1 cat, 5 bear, 17-19 warrior stances ...)
    uint8_t comboPoints = 0;
    uint64_t comboTarget = 0;
    uint32_t stunned = 0, rooted = 0, feared = 0, silenced = 0, pacified = 0, confused = 0, stealthed = 0;
    uint32_t auraStateBits = 0, defenseStateUntil = 0;   // CasterAuraState / TargetAuraState (1 dodged / parried / blocked)
    uint32_t lastManaSpendMs = 0, nextRegenMs = 0;
    uint32_t drunkSoberMs = 0;   // remainders 22 (F11): HandleSobering's 10 s clock (0: not running)
    // Player::m_environmentBreathingMultiplier: set by the aura handlers, not derived from the
    // aura set (HandleModWaterBreathing ignores a Water Breathing aura already up, so gaining
    // or losing a MOD_WATER_BREATHING aura restarts the breath bar even under Water Breathing).
    // breathMultSet false until a handler has run: the interval is then derived from the auras
    // as before (auras restored at login, or put there without the handlers).
    float breathMult = 1.0f;
    bool breathMultSet = false;
    uint32_t nextSwingSpell = 0;            // Heroic Strike / Maul / Cleave / Raptor Strike: the next swing is this
    // the cast in progress (whole spells)
    uint32_t castSpell = 0, castStartMs = 0, castEndMs = 0;
    uint8_t delayCount = 0;   // pushbacks of the current cast / channel (vMaNGOS GetNextDelayAtDamageMsTime)
    uint64_t castTarget = 0;
    int16_t castItemTarget = -1;      // batch C: a bag item the cast is on (Disenchant, Pick Lock on a lockbox)
    uint32_t castItemTargetEntry = 0;
    uint64_t castItemTargetGuid = 0;
    float dest[3] = {0, 0, 0};
    bool hasDest = false;
    uint32_t castItem = 0;
    // a channel
    uint32_t channelSpell = 0, channelEndMs = 0;
    uint64_t channelTarget = 0;
    std::unordered_map<uint32_t, uint32_t> cooldownEnd, categoryEnd;
    uint32_t petAuraMs = 0;   // (refreshPetAuras: next check)
    uint32_t gcdEnd = 0;
    // persistent areas this unit placed (Blizzard, Consecration, Rain of Fire): spell, centre, radius, ticks
    struct Area { uint32_t spell = 0; float x = 0, y = 0, z = 0, radius = 0; uint32_t endMs = 0, period = 0, nextTick = 0; int effect = 0; };
    std::vector<Area> areas;
    // a creature's / companion's own numbers before the engine's auras (they are not built from the level tables)
    bool baseKnown = false;
    uint32_t bMaxHp = 0, bArmor = 0, bAttackMs = 0, bMaxPower = 0;
    float bMin = 0, bMax = 0;
    float bSpeed = 0;
};

// ---------------------------------------------------------------- simulation events
struct SimEvent {
    enum Type : uint8_t {
        Damage = 0, Heal = 1, Death = 2, Respawn = 3, XpGain = 4, LevelUp = 5, LootReady = 6,
        CastStarted = 7, CastFinished = 8, CastFailed = 9, AttackStarted = 10, AttackStopped = 11,
        AuraApplied = 12, AuraRemoved = 13, AttackError = 14, Message = 15, Looted = 16,
        ThreatChanged = 17, PowerChanged = 18, ItemGained = 19, QuestProgress = 20, QuestComplete = 21,
        Appear = 22, Vanish = 23,      // WoWVita: a spawn came into / went out of the active area around the player
        // WoWVita step 6: a creature talks (spell = broadcast text, value = chat type, b = target), plays an emote
        // (spell = emote id), changes a field the client shows (spell = field, value = the new value)
        MonsterChat = 24, Emote = 25, UnitField = 26, GameObjectCustomAnim = 27, ItemConsumed = 28, // b: item entry; spell: old bag count; flags: 0 bag, 1 ranged slot
        AiReaction = 29,   // SMSG_AI_REACTION (spell = the reaction: 0 alert)
        TextEmote = 30,    // SMSG_TEXT_EMOTE (spell = TextEmotes.dbc id, a = who, b = target guid): voice + text
        PlaySound = 31,    // SMSG_PLAY_SOUND (value 0, spell = SoundEntries id) / SMSG_PLAY_OBJECT_SOUND (value 1, a = source)
        CenterText = 32,   // offline only: purple text in the middle of the screen (spell = kCthunWhispers index)
    };
    uint8_t type = 0;
    uint64_t a = 0, b = 0;             // actor / target (or victim / attacker)
    uint32_t spell = 0;
    int32_t value = 0;
    uint8_t school = 0, flags = 0;
    uint8_t text[48] = {};             // short message for Message events
};

// C'Thun's whispers (instance_temple_of_ahnqiraj: script_texts -1531033 .. -1531040, type whisper): text and sound.
struct CthunWhisper { const char* text; uint32_t sound; };
inline constexpr CthunWhisper kCthunWhispers[8] = {
    {"Death is close...", 8580}, {"You are already dead.", 8581}, {"Your courage will fail.", 8582},
    {"Your friends will abandon you.", 8583}, {"You will betray your friends.", 8584}, {"You will die.", 8585},
    {"You are weak.", 8586}, {"Your heart will explode.", 8587},
};

// ---------------------------------------------------------------- character profile (persisted)
// batch C: an item's enchantments (ITEM_FIELD_ENCHANTMENT: the permanent one, the temporary one - its time and charges)
struct BagItem { uint32_t entry = 0; uint16_t count = 1; uint8_t slot = 0; uint16_t durLost = 0; uint8_t flags = 0; ItemEnchants ench; uint16_t crafted = 0;
    int16_t spellCharges = INT16_MIN; };   // I5: on-use charges left (INT16_MIN = untouched, the template's full count)   // durLost: WoWVita durability; flags: batch C (kBagUnlocked); crafted: see craftedOf
// docs/AUCTION_HOUSE_DESIGN.md section 5: how many units of a stack the player made with a profession (save version 37).
// Read it through craftedOf: a stack that lost units lost its ordinary ones first, so crafted is capped by the count.
inline uint16_t craftedOf(const BagItem& b) { return b.crafted < b.count ? b.crafted : b.count; }
// 'n' units leave 'from' (a split, part of a stack moved onto another): the ordinary units go first, the crafted ones stay.
// Returns how many crafted units left with them (call before lowering from.count).
inline uint16_t takeCrafted(BagItem& from, uint16_t n) {
    const uint16_t c = craftedOf(from), ordinary = (uint16_t)(from.count - c);
    const uint16_t moved = n > ordinary ? (uint16_t)std::min<uint32_t>((uint32_t)(n - ordinary), c) : (uint16_t)0;
    from.crafted = (uint16_t)(c - moved);
    return moved;
}
constexpr uint8_t kBagUnlocked = 1;   // a lockbox picked open (ITEM_FIELD_FLAGS 0x4)
constexpr uint8_t kBagSoulbound = 2;  // bound by being worn or used (bind on equip / use): ITEM_FLAG_BINDED

// WoWVita (bags): the backpack's 16 slots + four worn bags of up to 36. A stored item's 'slot' is its virtual slot:
// 0..15 the backpack, 16 + 36 * bag + s the slot s of worn bag 'bag'.
constexpr int kBackpackSlots = 16, kBagStride = 36, kKeyringV = 16 + 4 * kBagStride, kKeyringMax = 32, kMaxBag = kKeyringV + kKeyringMax;   // (the keyring: virtual slots 160.., client slot 81 + i)
constexpr uint32_t kBagFamilyKeys = 9;   // vMaNGOS BAG_FAMILY_KEYS: an enum, compared with ==, not a mask
constexpr int kBankMain = 24, kBankBags = 6, kMaxBank = kBankMain + kBankBags * kBagStride;

// Parity item 9 (save 48): one bound instance as the save keeps it (vMaNGOS `instance` row + creature_respawn /
// gameobject_respawn): what the dungeon's script and the player's doings left until the save's reset time. All times
// are wall-clock unix seconds (the engine's own clock restarts with every session).
struct SavedInstance {
    uint32_t map = 0;
    int64_t resetAt = 0;   // the whole save is gone from here on (a dungeon: 30 min after it was left; a raid: its reset day)
    int64_t softAt = 0;    // until here its creatures' respawn times and doors stand (a raid's trash comes back 30 min after leaving)
    std::vector<uint32_t> done;                                   // instanceDone_: scripted bosses beaten, rune / event flags
    std::vector<std::pair<uint32_t, uint32_t>> data;              // instData_: the script's type -> value (vMaNGOS InstanceData::Save)
    std::vector<std::pair<uint32_t, uint8_t>> goEntry, goSpawn;   // doors and objects left in a state (by entry / by spawn index)
    std::vector<std::pair<uint32_t, uint32_t>> respawn;           // creature spawn index -> when it comes back (unix)
};

struct CharacterProfile {
    bool used = false;
    bool isBot = false;
    uint8_t role = 2;                  // Role for bots
    uint64_t guid = 0;
    std::string name;
    uint8_t race = 1, cls = 1, gender = 0;
    uint8_t skin = 1, face = 1, hairStyle = 0, hairColor = 0, facialHair = 0;
    uint16_t level = 1;
    uint32_t xp = 0, nextXp = 400;
    int32_t hp = 100, power = 100;
    uint32_t maxHp = 100, maxPower = 100;
    uint8_t powerType = 0;
    uint32_t money = 0;
    float x = 0, y = 0, z = 0, o = 0;
    uint32_t mapId = 0, zoneId = 0;
    std::array<uint32_t, 19> equipment{};
    // Legacy and newly initialized equipment defaults to one item per occupied slot.
    // Empty slots ignore this value; equipment[] remains the occupancy authority.
    std::array<uint16_t, 19> equipCount{{1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1}};
    std::array<uint16_t, 19> durLost{};     // WoWVita: durability points the worn items have lost (0 = whole)
    std::array<ItemEnchants, 19> equipEnch{};   // batch C: the worn items' enchantments
    std::array<int16_t, 19> equipCharges{{INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN,INT16_MIN}};   // I5: worn on-use charges left
    uint32_t equipmentLockMask = 0;             // locked slots are never changed by companion auto-gear
    // Companion equipment overhaul (save 29)
    bool autoGear = true;                       // this companion equips the upgrades it is given or finds by itself
    bool equipInit = false;                     // its starting equipment has been decided (never regenerated afterwards)
    uint8_t recruitType = 0;                    // 0 legacy / not hired under a mode, 1 Casual (heirlooms), 2 Hardcore (recruitment gear)
    uint8_t partyMode = 0;                      // a player character's Party Management: 0 Casual, 1 Hardcore (applies to new hires)
    uint32_t recruitEquipMask = 0;              // worn slots holding recruitment gear (sold at a reduced value)
    uint32_t equipBound = 0;                    // worn slots whose item is soulbound (Item::SetBinding at equip / use)
    uint32_t equipCrafted = 0;                  // worn slots whose item the player crafted (save version 37, docs/AUCTION_HOUSE_DESIGN.md)
    uint32_t heirloomEquipMask = 0;             // worn slots holding companion heirlooms (cannot be taken or sold)
    uint32_t bagEntry = 0;                      // companion bag item (legacy 0 migrates to Small Brown Pouch)
    std::vector<BagItem> heirloomReserveDetails; // parallel instance metadata; older saves default to pristine
    std::vector<uint32_t> heirloomReserve;      // heirlooms not worn: kept apart from the bag, never counted against its space
    // Transmog (appearance only): while active, the visible items come from appearanceEquipment[] (0 = a bare slot); equipment[] and stats are untouched
    bool appearanceActive = false;
    std::array<uint32_t, 19> appearanceEquipment{};
    std::array<uint32_t, kMaxSpellsPerUnit> spells{};
    uint8_t spellCount = 0;
    BagItem bag[kMaxBag];
    uint8_t bagCount = 0;
    uint32_t selectedAmmo = 0;          // selected projectile item entry, not an equipped stack
    uint32_t wornBag[4] = {0, 0, 0, 0};   // the four worn bags (equipment slots 19..22)
    uint8_t skinLook[3] = {0, 0, 0};    // spare look bytes (kept for forward compatibility)
    // parity pass: a hunter's pet (save version 10)
    uint32_t petEntry = 0, petLevel = 0;
    std::string petName;
    uint8_t petHpPct = 100;
    bool petDead = false;
    uint32_t petDemon = 0;
    uint32_t petXp = 0;
    // batch E: the hunter's pet's happiness and loyalty (0: an old save - treated as a happy best friend), the stable
    uint32_t petHappiness = 0;
    uint8_t petLoyalty = 0;
    int32_t petLoyaltyPts = 0;
    uint8_t stableSlots = 0;
    // batch H: Beast Training - the pet's spells (taught or its own), the training points they took
    bool petTrained = false;
    std::vector<uint32_t> petTaught;
    int32_t petTpUsed = 0;
    bool petRenamed = false;              // P1 (save 41): renamed once, even to the template/family name
    uint32_t petResetCost = 0;            // P1 (save 41): last pet-training reset cost/time (vMaNGOS escalating cost)
    uint32_t petResetTime = 0;
    // remainders 14 (save 46): the current pet's stance and autocast toggles, kept across
    // dismiss and relog. petStateEntry is the pet they belong to (a different demon summoned
    // next starts from the defaults, not the last one's orders); petAutocast 0xFF means
    // "never recorded" (an old save, a fresh pet), so petLearnSpells' defaults stand.
    uint8_t petReact = 1;                 // passive / defensive / aggressive
    uint8_t petAutocast = 0xFF;           // bit per pet-bar spell slot, or 0xFF for the defaults
    uint32_t petStateEntry = 0;
    struct StabledPet { uint32_t entry = 0, level = 0, xp = 0, happiness = 0; uint8_t loyalty = 0, hpPct = 100; int32_t loyaltyPts = 0; std::string name;
                        bool trained = false; std::vector<uint32_t> taught; int32_t tpUsed = 0;
                        bool renamed = false; uint32_t resetCost = 0, resetTime = 0;
                        uint8_t react = 1, autocast = 0xFF; };   // remainders 14 (save 46), as above
    std::array<StabledPet, 2> stabled{};
    std::array<BagItem, kMaxBank> bank{};   // the bank: its 24 slots and the bank bags' (a stored item's 'slot': 0..23, 24 + 36 * bag + s)
    uint8_t bankCount = 0;
    uint32_t bankBag[6] = {0, 0, 0, 0, 0, 0};   // the bank bags (equipment slots 63..68)
    uint8_t bankBagsBought = 0;
    // parity sweep 4 (save 12): the explored zones (PLAYER_EXPLORED_ZONES), rested XP, where it was rested, when it left
    std::array<uint32_t, 64> explored{};
    float restBonus = 0.0f;
    uint8_t restType = 0;      // 0 none, 1 an inn, 2 a capital
    uint16_t drunk = 0;        // remainders 22 (F11): Player::m_drunk (save 44, roster only; companions reset)
    int64_t logoutTime = 0;    // unix seconds at the last save
    uint32_t transportEntry = 0;   // T2 (save 40): logged out aboard a ship/zeppelin - its entry and deck offset
    float transportOffset[4] = {0, 0, 0, 0};
    bool ghost = false;   // logged out as a ghost (save 11): back as one, the body where it was
    uint32_t corpseMap = 0;
    float corpseX = 0, corpseY = 0, corpseZ = 0;   // the demon that was out (summoned again at login / after a map change)
};

uint32_t itemBagFamily(const WorldData* d, uint32_t item);                 // item_template.BagFamily (inferred from its class when the pack has none)
bool itemFitsBag(const WorldData* d, uint32_t bagEntry, uint32_t item);   // vMaNGOS ItemCanGoIntoBag (bagEntry 0: the backpack / a plain slot)
uint32_t petLoyaltyStartPoints(uint8_t loyalty);   // the points a hunter pet has on reaching that loyalty level (imports)

// save 47 (vMaNGOS gameobject_respawn + pool_gameobject spawned state): one used object's respawn and its pool draw
struct SavedGoState {
    uint32_t spawn = 0;        // index into the pack's object spawns
    uint32_t expireUnix = 0;   // unix second its respawn is due (0: none pending)
    uint8_t enabled = 1;       // 0: not drawn from its pool, 1: drawn (non-pool spawns: always 1)
};

// save 23 (vMaNGOS character_aura / character_spell_cooldown): the buffs and cooldowns a character comes back with
struct SavedAura {
    uint32_t spell = 0;
    uint64_t caster = 0;                  // 0: the character itself
    uint8_t stacks = 1, effMask = 0;      // effMask 0: every aura effect of the spell
    uint16_t charges = 0;
    uint32_t leftMs = 0, maxMs = 0;       // both 0: until cancelled
    int32_t amount[3] = {0, 0, 0};
    bool hasAmount = false;               // false: worked out again as if the character had cast it (an export from the online game)
};
struct SavedCooldown { uint32_t id = 0; uint8_t category = 0; uint32_t endUnix = 0; };   // a cooldown runs in real time, away too

struct QuestLogEntry {
    uint32_t id = 0;
    uint8_t slot = 0;   // remainders 23 (Q4): its PLAYER_QUEST_LOG slot - sparse upstream, holes stay holes
    uint16_t kills[4] = {0, 0, 0, 0};
    uint16_t items[4] = {0, 0, 0, 0};
    bool complete = false;
    bool explored = false;             // WoWVita step 7: its area trigger reached (areatrigger_involvedrelation)
    bool failed = false;               // batch B: an escort died or was left behind (QUEST_STATE_FAIL)
};

struct PartyCommandState {
    uint8_t tank = 1;                  // 0 follow, 1 assist, 2 stay, 3 retreat
    uint8_t healer = 1;
    uint8_t dps1 = 1;
    uint8_t dps2 = 1;
    uint8_t formation = 0;
};

// WoWVita: companions of every class, hired like on Microbot WoW (".z add <class> <role>")
void addCompanionKits(WorldData& w);
const char* companionClassName(uint8_t cls);           // "warrior", ... ("?" for a class without a kit)
bool companionCanFill(uint8_t cls, Role role);
Role companionDefaultRole(uint8_t cls);
int companionSpecByName(uint8_t cls, const std::string& name);   // -1 = not one of the class's specs
const char* companionSpecName(uint8_t cls, int spec);
int companionSpecCount(uint8_t cls);
int32_t gatherLockFallback(uint32_t lockId);   // 1.12.1 Lock.dbc skill of a herb / ore lock (-1: unknown), when the pack has no locks.txt
int companionPickSpec(uint8_t cls, Role role, int spec);          // the spec (asked for if it fits the role), -1 = none fits
Role companionSpecRole(uint8_t cls, int spec);
bool companionClassForFaction(uint8_t cls, bool horde);           // paladins Alliance only, shamans Horde only
bool companionRaceFits(uint8_t race, uint8_t cls, bool horde);
void companionStats(uint8_t cls, Role role, uint16_t level, uint32_t* maxHp, uint32_t* maxPower);
// profile.skinLook[0] = 1 (hired), skinLook[1] = its spec
bool companionProfile(const WorldData& w, uint8_t cls, Role role, uint8_t race, uint8_t gender, uint16_t level,
                      const std::string& name, CharacterProfile& out, int spec = -1, bool horde = false);
uint32_t companionHireCost(int nth, uint16_t level);              // copper; nth = 0 for the first companion

// ---------------------------------------------------------------- the world
// WoWVita: where the simulation's time goes, in microseconds since the last take (the perf log's "offline parts" line).
struct SimCost {
    enum Part { Step, Creatures, Sight, Paths, Companions, Walls, Floor, Parts };
    uint32_t us[Parts] = {}, n[Parts] = {}, worst[Parts] = {};
    struct Timer {
        SimCost& c;
        Part p;
        std::chrono::steady_clock::time_point t0 = std::chrono::steady_clock::now();
        Timer(SimCost& cost, Part part) : c(cost), p(part) {}
        ~Timer() {
            const uint32_t d = (uint32_t)std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
            c.us[p] += d;
            ++c.n[p];
            if (d > c.worst[p]) c.worst[p] = d;
        }
    };
};

class World {
public:
    void setData(const WorldData* d) { data_ = d; }
    const WorldData* data() const { return data_; }

    // Rebuild the whole runtime state from the immutable data. 'nowMs' is the session clock.
    void reset(uint32_t nowMs, uint32_t seed, const CharacterProfile& player,
               const std::array<CharacterProfile, kMaxParty>& bots, bool botsEnabled);
    void step(uint32_t nowMs);
    void setGroundQuery(bool (*fn)(float, float, float, float*)) { groundFn_ = fn; }
    // batch A: the client's collision - line of sight (terrain, buildings) and walls for moving creatures
    std::function<bool(float, float, float, float, float, float)> losFn;
    std::function<bool(float fromX, float fromY, float zFeet, float* toX, float* toY)> wallFn;
    // the walking map (vMaNGOS mmaps): the way from one point to another as points to walk through. False: no map there.
    std::function<bool(const float from[3], const float to[3], std::vector<std::array<float, 3>>& out, bool* complete)> pathFn;
    bool lineOfSight(const Entity& a, const Entity& b) const;   // vMaNGOS IsWithinLOSInMap (eyes 1.6 yd up)
    struct NavFollow {
        std::vector<std::array<float, 3>> path;
        size_t at = 0;
        float tx = 0, ty = 0;
        uint32_t nextMs = 0, noMapMs = 0;
        bool complete = true;
    };
    // a step along the walking map towards (tx, ty, tz); false: there is no walking map here
    bool navStep(Entity& e, float tx, float ty, float tz, NavFollow& nf, uint32_t nowMs, float stopAt);
    void chaseTo(Entity& e, Entity& t, uint32_t nowMs, float reach);   // straight when it sees it, else the target's trail
    void recordTrail(const Entity& e);                                  // the party's footsteps (for chasers)
    void trailsClearForTest() { for (Trail& t : trails_) t = Trail(); }
    struct Trail { float x[32], y[32], z[32]; int n = 0, head = 0; };
    std::array<Trail, 1 + kMaxGroup> trails_{};
    struct BotWay { uint64_t guid = 0; uint32_t atMs = 0; bool detour = false; float x = 0, y = 0; };   // the footstep a companion walks to instead
    std::array<BotWay, kMaxGroup> botWay_{};
    struct ChaseState {
        uint64_t target = 0; uint32_t nextMs = 0, seenNextMs = 0; bool direct = true, seen = true; float x = 0, y = 0;
        std::vector<std::pair<float, float>> path;   // batch G: a way round the walls (findPath), followed point by point
        size_t pathAt = 0;
        uint32_t pathMs = 0;
        NavFollow nav;
    };
    // batch G: a short way from (sx, sy) to (tx, ty) on a 2 yd grid, the walls from wallFn (A*); empty: none found
    std::vector<std::pair<float, float>> findPath(float sx, float sy, float z, float tx, float ty) const;
    std::unordered_map<uint64_t, ChaseState> chase_;
    // a walk to a point (home after an evade, away when fleeing) that goes round walls the way a chase does: straight when it sees the
    // point, else the grid A* (findPath), once a second
    struct WalkState { float tx = 0, ty = 0; uint32_t pathMs = 0; std::vector<std::pair<float, float>> path; size_t at = 0; NavFollow nav; };
    std::unordered_map<uint64_t, WalkState> walk_;
    void moveAround(Entity& e, float tx, float ty, float tz, uint32_t nowMs, float stopAt);
    uint32_t pathCooldownMs_ = 0;
    bool pathBudgetOk(uint32_t nowMs) const;
    std::vector<std::pair<float, float>> timedFindPath(float sx, float sy, float z, float tx, float ty, uint32_t nowMs);
    int pathSearches_ = 0;   // batch G: findPath calls this world step
    int navSearches_ = 0;    // walking-map searches this world step

    Entity* entity(uint64_t guid);
    const Entity* entity(uint64_t guid) const;
    Entity* player() { return player_; }
    const Entity* player() const { return player_; }
    Entity* bot(int i) { return (i >= 0 && i < kMaxGroup) ? bots_[i] : nullptr; }
    const Entity* bot(int i) const { return (i >= 0 && i < kMaxGroup) ? bots_[i] : nullptr; }
    Entity* byIndex(int i) { return (i >= 0 && i < kMaxEntities) ? &pool_[i] : nullptr; }
    const Entity* byIndex(int i) const { return (i >= 0 && i < kMaxEntities) ? &pool_[i] : nullptr; }
    int entityCount() const { return kMaxEntities; }

    // ---- actions (also used by bots; the server layer uses the same entry points)
    bool startAttack(Entity& actor, uint64_t target, uint32_t nowMs);
    void stopAttack(Entity& actor, uint32_t nowMs);
    bool tryCast(Entity& actor, uint32_t spellId, uint64_t targetGuid, uint32_t nowMs);
    void moveEntity(Entity& e, float tx, float ty, uint32_t nowMs, float stopAt = 0.4f);
    void placeEntity(Entity& e, float x, float y, float z);   // WoWVita: put it there (a stuck companion brought to the player)
    void setPosition(Entity& e, float x, float y, float z, float o);
    void applyDamage(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint8_t school, uint32_t nowMs);
    void setPlayerInvulnerable(bool on) { playerInvulnerable_ = on; }
    bool playerInvulnerable() const { return playerInvulnerable_; }
    void applyHeal(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint32_t nowMs);
    bool addThreat(Entity& target, uint64_t who, int32_t amount);
    void tauntApply(Entity& target, Entity& taunter);        // SPELL_AURA_MOD_TAUNT applied (Unit::TauntApply + ThreatManager::tauntApply)
    void tauntFadeOut(Entity& target, uint64_t taunter);     // ... and gone (ThreatManager::tauntFadeOut: the temp threat is taken back)
    int32_t threatOf(const Entity& target, uint64_t who) const;
    void taunt(Entity& target, uint64_t who);

    // ---- queries used by the server layer / bots
    bool inMeleeRange(const Entity& a, const Entity& b) const;
    float meleeReachOf(const Entity& a, const Entity& b) const;   // vMaNGOS GetCombatReachToTarget: max(5, combatReach + combatReach + 1.333)
    float distance(const Entity& a, const Entity& b) const;
    bool hostileTowards(const Entity& a, const Entity& b) const;
    // WoWVita: hostile, or neutral to each other (may be attacked; a neutral creature only fights back).
    // Both must be targetable: a not-selectable / passive creature (a boss in a scripted out-of-reach
    // phase, a blizzard summon) neither attacks nor is attacked, which is what keeps its generic AI
    // quiet while its script runs.
    bool canAttack(const Entity& a, const Entity& b) const;
    // A script's own cast is the exception upstream (IsValidAttackTarget checks only the target), so
    // castSpell gates on this instead: the not-selectable Jinxed Hoodoo Pile still charms the player
    // who comes near, without letting every flagged creature's generic AI loose on the group.
    bool canCastOn(const Entity& a, const Entity& b) const;
    bool canAttackImpl(const Entity& a, const Entity& b, bool attackerTargetable) const;
    uint64_t highestThreatTarget(const Entity& e) const;
    uint64_t selectNextVictim(const Entity& e) const;      // parity audit F6 (ThreatContainer::selectNextVictim + taunt)
    bool secondaryThreatTarget(const Entity& t) const;     // Unit::IsSecondaryThreatTarget
    uint32_t cooldownLeft(const Entity& e, uint32_t spell, uint32_t nowMs) const;
    bool knowsSpell(const Entity& e, uint32_t spell) const;
    bool hasAura(const Entity& e, uint32_t spell) const;
    int alivePartyMembers() const;
    int injuredPartyMembers(int belowPercent) const;
    float partyHealthFraction() const;
    float lowestPartyHealthFraction(uint64_t* who = nullptr) const;
    int nearbyHostileCount(const Entity& around, float range) const;
    uint64_t lowestHealthEnemy(const Entity& around, float range) const;
    uint32_t nowMs() const { return now_; }

    // ---- event drain (the server layer calls this after step()/actions)
    const SimEvent* events() const { return events_; }
    int eventCount() const { return eventCount_; }
    void clearEvents() { eventCount_ = 0; }
    uint32_t eventsDropped = 0;   // events that found the buffer full (counted so a test build can log it)

    // ---- loot (called by the server on CMSG_LOOT / loot take)
    bool openLoot(Entity& corpse, uint32_t nowMs, std::string* why = nullptr);
    bool lootTakeAllowed(const Entity& corpse) const;   // parity audit N11: LootHandler's per-take revalidation
    bool takeLoot(Entity& corpse, int slot, uint32_t nowMs);
    bool claimLoot(Entity& corpse, int slot, BagItem& out);   // the item for a companion (not the player's bags)
    uint32_t takeLootMoney(Entity& corpse, uint32_t nowMs);
    void addItemToPlayer(uint32_t entry, uint16_t count, uint32_t nowMs, uint32_t presetProp = 0);   // I4: loot's already-rolled property
    bool addItemToPlayer(const BagItem& item, uint32_t nowMs);   // preserve durability and enchants when taking companion gear
    // WoWVita: vendors. buyItem: false = not enough money (*why = 1) or no room in the backpack (*why = 2).
    bool buyItem(uint32_t entry, uint32_t count, uint32_t price, uint32_t nowMs, int* why);
    // Sells (count 0 = all) of backpack slot 'index'; the copper paid, 0 = nothing sold.
    uint32_t sellBagItem(int index, uint32_t count, uint32_t nowMs);
    bool itemBound(uint32_t entry, uint8_t flags) const;   // Item::IsSoulBound: bind on pickup / quest items, or bound since
    BagItem takeBagItem(int index);                        // WoWVita step 7: out of the bags (mailed)
    void syncMoney() { if (player_) profiles_[0].money = player_->money; }
    // Puts backpack slot 'index' on (what was worn there goes to the backpack). 0 = done, else a reason for the
    // player: 1 cannot be worn, 2 too low level, 3 no room for the off-hand item. *slotsOut: the equipment slots
    // that changed (up to 2).
    int equipFromBag(int index, int slotsOut[2], int want = -1);   // want: the slot it was dropped on (a second ring, the off hand)
    // ---- bags (a stored item's virtual slot: see kBackpackSlots)
    void normalizeBags();
    void normalizeBank();   // Tier0 G03: the bank's duplicate/stranded slots, like normalizeBags for the bags
    int bagSlotsOf(int j) const;                 // the size of worn bag j (0 = none)
    int bagCapacity() const;                     // backpack + worn bags
    int keyringSize() const;                     // vMaNGOS Player::GetMaxKeyringSize: 4, 8 at level 40, 12 at 50, 16 above 60
    bool fitsVSlot(int v, uint32_t entry) const; // keys live in the keyring only; a quiver takes arrows ... (ItemCanGoIntoBag)
    bool bagSlotValid(int v) const;
    int freeVSlotFor(uint32_t entry) const;      // ... for an item (ammo / shards prefer their own bags, others skip them)
    int freeSlotCountFor(uint32_t entry) const;  // the free slots a stack of that item may use
    int freeVSlot() const;                       // the first free virtual slot (backpack first), -1 = full
    int indexAtVSlot(int v) const;               // the stored item at a virtual slot, -1 = empty
    bool addrToVSlot(uint8_t bag, uint8_t slot, int* v) const;   // client address (255, 23..38 / 19..22, s) -> virtual slot
    static void vslotToAddr(int v, uint8_t* bag, uint8_t* slot);
    int bagEquip(int index, int wornSlot);       // a bag item (stored index) into worn slot 0..3 (-1: the first free one); 0 done, else an InventoryResult
    int bagUnequip(int j);                       // worn bag j into the first free slot: 0 done, else an InventoryResult
    int splitStored(int fromV, int toV, int count);   // CMSG_SPLIT_ITEM: 'count' of a stack into an empty slot
    int moveStored(int fromV, int toV);          // swap / merge / move between virtual slots; 0 done, else an InventoryResult
    int swapWorn(int a, int b);                  // two worn slots traded: the rings, the trinkets, the main / off hand: 0 done, 1 not allowed
    uint8_t equipStateBlock(uint32_t entry) const;   // parity audit I1: 0, 37 stunned, 60 in combat
    int unequipToBag(int slot);                  // WoWVita: a worn item into the first free backpack slot: 0 done, 1 nothing there, 3 backpack full
    bool destroyItem(bool worn, int slot, int count);   // WoWVita: CMSG_DESTROYITEM: worn slot 0..18, or the backpack index; count 0 / past the stack = all
    void recomputeGear();   // weapon damage / speed and armour from what is worn
    void addMoneyToPlayer(uint32_t copper, uint32_t nowMs);
    void corpseEmptied(Entity& corpse, uint32_t nowMs);
    void releaseHeldCooldowns(Entity& e, uint32_t nowMs);
    void startSpellCooldown(Entity& caster, const SpellInfo& s, uint32_t castItem, uint32_t nowMs, bool permanent);   // Player::AddCooldown   // parity audit N5: Creature::AllLootRemovedFromCorpse
    void addXp(Entity& e, uint32_t xp, uint32_t nowMs, uint64_t victim = 0, uint32_t rested = 0);
    // Player resurrection (corpse reclaim / spirit healer): clears combat and restores a share of HP.
    void revive(Entity& e, int32_t hpPercent, uint32_t nowMs);
    // Cancel an in-progress cast (player pressed cancel / an interrupt landed).
    void stopCast(Entity& e, uint8_t reason, uint32_t nowMs) { cancelCast(e, reason, nowMs); }

    // ---- party commands / quests
    void setPartyCommand(int botIndex, uint8_t mode, uint32_t nowMs);
    void setAllPartyCommands(uint8_t mode, uint32_t nowMs);
    void handlePartyChat(const std::string& text, uint32_t nowMs);
    // WoWVita: Microbot-style companions: hire into a free slot / dismiss / look up
    bool hireBot(int slot, const CharacterProfile& profile, uint32_t nowMs);
    bool dismissBot(int slot);
    int botSlotOf(uint64_t guid) const;
    int botCount() const;
    int groupCount() const;
    int subgroupOf(const Entity& e) const;
    std::unordered_set<uint32_t> lockedSpawns;
    void openBossDoors(uint32_t creatureEntry);
    // batch I: quest events only ScriptDev's C++ runs (offline_quest_events.cpp)
    struct Affray { bool active = false; int stage = 0; uint64_t twiggy = 0, bigWill = 0; uint64_t challengers[6] = {0, 0, 0, 0, 0, 0}; uint32_t nextMs = 0, stageMs = 0; };
    Affray affray_;
    Entity* nearestAlive(uint32_t entry, float x, float y, float range);
    void setFactionOf(Entity& e, uint32_t faction);
    void sendAt(Entity& e, Entity& who);
    bool questEventObject(Entity& go, uint32_t nowMs);
    void questEventAreaTrigger(uint32_t id, uint32_t nowMs);
    void questEventSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs);
    void tickQuestEvents(uint32_t nowMs);
    // batch H: Beast Training (offline_pets.cpp)
    int32_t petTrainingPoints(const Entity& pet) const;   // free points: level x (loyalty - 1) - used
    uint32_t petTrainingPointsField(const Entity& pet) const;   // P1: UNIT_TRAINING_POINTS as the client reads it (Pet::GetDispTP)
    int32_t petTpCost(const Entity& pet, uint32_t petSpell) const;   // its points, less those of the rank it knows
    bool petKnows(const Entity& pet, uint32_t petSpell) const;       // that one or a higher rank
    uint8_t petTeach(Entity& pet, uint32_t teachSpell, uint32_t nowMs);   // 0 taught, else SPELL_FAILED_*
    bool petCanLearn(const Entity& pet, uint32_t petSpell) const;    // its family's (or every pet's)
    void petCheckLearning(Entity& pet, uint32_t spell);   // the hunter learns a tamed beast's ability as it uses it
    void initPetTraining(CharacterProfile& pr, uint32_t beastEntry, uint32_t level, bool fromTame);
    std::unordered_map<uint32_t, uint32_t> petTeachPending_;   // pet spell -> teaching spell the hunter may still learn from it
    // batch H: hand-ported raid encounters (offline_instances.cpp): Majordomo / Ragnaros, Onyxia
    struct InstanceRun {
        uint32_t map = 0;
        int stage = 0, runeBossesDead = 0, onyPhase = 1;
        uint64_t domo = 0, rag = 0;
        std::vector<uint64_t> domoAdds, sons;
        uint32_t atMs = 0, nextA = 0, nextB = 0;
        uint32_t t[8] = {0, 0, 0, 0, 0, 0, 0, 0};
        bool domoAggro = false, submerged = false;
        float groundX = 0, groundY = 0, groundZ = 0;   // (Onyxia: where she took off)
        // Blackwing Lair: Vaelastrasz's speech, Nefarius's drakonids
        int vaelStage = 0, nefStage = 0, drakesKilled = 0;
        // Nefarian (boss_nefarian): his timers, the class calls, the drakonids' bones at 20 %
        int nefLand = 0, nefCallsMade = 0;
        bool nefPhase3 = false;
        uint32_t nefT[7] = {};
        std::vector<uint8_t> nefCalls;
        std::vector<uint64_t> nefTotems;
        uint32_t nefTotemMs = 0, nefShamanMs = 0, nefLandMs = 0;
        std::vector<std::array<float, 3>> drakeBones;
        // Razorgore (boss_razorgore, trigger_orb_of_command, go_orb_of_domination, go_egg_raz)
        int razStage = 0;                  // 0 waiting, 1 the eggs (adds every 15 s), 2 free and fighting, 3 done
        uint64_t raz = 0, razPossessor = 0, eggTask = 0;
        uint32_t razPopMs = 0, eggCastEnd = 0, razFailMs = 0, razT[4] = {}, razPullMs = 0;
        int eggs = 0;
        bool orbUse = false;
        std::vector<uint64_t> razAdds;
        bool vaelHurt = false;
        int vaelIntro = 0; uint32_t vaelIntroMs = 0; uint64_t vaelNef = 0;   // remainders 54: Nefarius corrupts him first
        // remainders 38 (D3): Golemagg + his Core Ragers, Broodlord Lashlayer
        bool golOn = false, golEnraged = false;
        uint32_t golQuakeAt = 0, golTrustAt = 0;
        bool broodOn = false, broodSuppressed = false;
        uint32_t broodMsAt = 0, broodKnockAt = 0;
        // remainders 39 (D3): Garr + his Firesworn, Baron Geddon, Shazzrah
        bool garrOn = false;
        uint32_t garrEruptAt = 0, garrSepAt = 0;
        int garrEnrage = 0;   // Firesworn deaths this pull (19516 stacks; direct while the spell is absent)
        std::vector<uint64_t> garrAdds, garrForced, garrThrash;
        bool gedOn = false, gedArmageddon = false;
        uint32_t gedInfernoAt = 0, gedTickAt = 0, gedArmaAt = 0;
        int gedInfernoCount = -1;   // -1: not infernoing; else the next pulse (0..7)
        bool shazOn = false;
        uint32_t shazCurseAt = 0, shazBlinkAt = 0;
        // remainders 40 (D3): Lucifron's EventMap, Sulfuron's Inspire timer
        bool lucOn = false, lucShockDone = false;
        uint32_t lucT[3] = {};   // Impending Doom, Lucifron's Curse, Shadow Shock
        bool sulfOn = false;
        uint32_t sulfInspireAt = 0;
        // remainders 41 (D3): Firemaw, Ebonroc, Flamegor (the BWL drakes)
        bool drakeOn[3] = {};
        uint32_t drakeWingAt[3] = {}, drakeThrashAt[3] = {};
        int drakeThrashCasts[3] = {};   // Thrash (3391) is an instant extra attack, no aura to observe
        uint32_t ebonShadowAt = 0, flameFrenzyAt = 0;
        // remainders 42 (D3): Majordomo's add buffs/teleports, Ragnaros's rotation,
        // Ancient Core Hounds' random debuff (per hound: spell + next cast)
        uint32_t domoReflectAt = 0, domoTeleportAt = 0;
        uint32_t ragT[5] = {};   // Wrath, Might, Magma Blast, Lava Burst, lava wave
        int ragLavaWave = 0;
        bool ragSubmergedOnce = false, ragMagmaYelled = false;
        std::unordered_map<uint64_t, std::pair<uint32_t, uint32_t>> houndDebuff;
        uint64_t vael = 0, nefarius = 0, nefarian = 0;
        uint32_t vaelMs = 0, nefMs = 0, chromaMs = 0, drakeA = 0, drakeB = 0;
        // remainders 43 (D3): Vaelastrasz Burning Adrenaline timers + talker + half-life latch;
        // Onyxia pull latch, knock timer, whelp wave state
        uint32_t vaelT[2] = {};   // Burning Adrenaline: random mana user, current victim
        uint64_t vaelTalker = 0;
        bool vaelHalf = false, vaelOn = false;
        bool onyOn = false;
        uint32_t onyKnockAt = 0, onyWhelpAt = 0;
        uint32_t onyAggroAt = 0, onyLeashAt = 0, onySummonAt = 0;   // remainders 50: aggro radius / leash / summon checks
        int onyPoint = 7;   // remainders 53: her air-phase lane point (boss_onyxia aMoveData, north first)
        uint32_t onyMoveAt = 0, onyBreathAt = 0;   // movement timer; Deep Breath cast ends (0: not casting)
        float onyBaseSpeed = 0;   // her ground run speed, scaled in the air (1.28571 / 3.0 breath)
        int onyWhelpLeft = 0;   // whelps still to summon this wave (pairs, 1 s apart)
        std::vector<uint64_t> onyWhelps;
        uint32_t onyEggAt[2] = {};   // remainders 55: egg-cave hatch stand-in while the spawner spawns are bundle material
        int onyEggSpawners = -1;     // remainders 55: -1 unchecked, else whether the pack carries spawner spawns
        // batch I: the Ring of Law, Stratholme's postboxes, Ouro, C'Thun
        int ringStage = 0;
        uint32_t ringMs = 0, ringMob = 0, checkMs = 0;
        uint64_t ringBoss = 0, cthun = 0, eye = 0, grimstone = 0;
        bool cthunAwake = false;
        // C'Thun: 0 the Eye, 1 emerging, 2 under the Carapace, 3 weakened
        int cthunPhase = 0;
        bool cthunPulled = false;
        // the whispers on the way in (UpdateCThunWhisper, offline: at most three, none once the chamber is reached)
        int cthunWhispers = 0;
        uint32_t cthunWhisperMs = 0, cthunWhisperSeen = 0;   // seen: bit mask of the lines already heard
        uint32_t cT[6] = {};
        float glareDir = 0;
        int glareSign = 1;
        uint32_t glareStart = 0, glareEnd = 0, glareTick = 0;
        struct Tent { uint64_t guid = 0; uint32_t entry = 0, bornMs = 0, t1 = 0, t2 = 0, reachMs = 0; };
        std::vector<Tent> tents;
        std::vector<uint64_t> flesh;
        struct Belly { uint64_t guid = 0; uint32_t inMs = 0, acidMs = 0, puntMs = 0; };
        std::vector<Belly> stomach;
        uint64_t grab = 0;
        uint32_t grabAt = 0;
        bool ouroWiped = false;
        // the rest of Ahn'Qiraj (offline_aq.cpp)
        struct Timed { uint64_t guid = 0; uint32_t at = 0; };
        struct AQ {
            std::vector<uint64_t> images, noLoot, hatchlings, mounds;
            int skeramNext = 75;
            uint32_t skBlink = 0, skTF = 0;
            uint64_t skControlled = 0;   // True Fulfillment's current victim (boss_skeram ControlledPlayerGUID)
            int bugsDead = 0;
            std::vector<Timed> devour, worms, hatchDue;
            uint32_t kT[3] = {}, yT[3] = {}, vT[3] = {}, fT[1] = {}, tT[9] = {}, oT[4] = {};
            uint32_t wormAt = 0, webAt[3] = {}, oocLast = 0;   // oocLast: last tick, for TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT
            int wormsLeft = 0, wormIndex = 0;
            struct Visc { uint64_t boss = 0; int phase = 0, hits = 0; bool shatter = false; uint32_t frozenEnd = 0, globSpeedAt = 0, t[3] = {}; std::vector<uint64_t> globs; std::vector<Timed> toxinDue; } visc;
            uint64_t veknilash = 0, veklor = 0, ouro = 0, ouroFollow = 0;
            uint32_t twinFrozen = 0;
            uint32_t twinEnrageAt[2] = {};   // remainders 26 (D3): boss_twinemperors ENRAGE_TIMER, per emperor
            bool ouroUnder = false, ouroBerserk = false;
            uint32_t ouroUpAt = 0, ouroSubmergeAt = 0, ouroNoMelee = 0, ouroGrace = 0;
            // remainders 34: Huhuran (boss_huhuran: Frenzy, Wyvern Sting, Acid Spit,
            // Noxious Poison, Berserk) and Sartura + her Royal Guards (boss_sartura,
            // mob_sartura_royal_guard: Cleave/Knockback, Whirlwind phase, aggro resets)
            uint32_t huhT[5] = {}; bool huhBerserk = false;
            uint32_t sarT[4] = {}; bool sarHardEnraged = false;   // cleave, whirlwind, whirlwind end, aggro reset (+ hard enrage in sarHardAt)
            uint32_t sarHardAt = 0;
            std::unordered_map<uint64_t, std::array<uint32_t, 4>> guardT;   // per guard: knockback, whirlwind, whirlwind end, aggro reset
        } aq;
        // Naxxramas (offline_naxx.cpp)
        struct NaxxTimed { uint64_t guid = 0, at64 = 0; uint32_t at = 0; };
        struct Naxx {
            bool anubOn = false, faerOn = false, maexOn = false, maexEnraged = false, nothOn = false, nothBalc = false, heigOn = false,
                 heigDance = false, loaOn = false, patchOn = false, patchEnraged = false, grobOn = false, gluthOn = false;
            std::vector<uint64_t> cryptGuards, zombies;
            std::unordered_map<uint64_t, std::array<uint32_t, 4>> cgT;
            uint32_t aT[2] = {}, fT[2] = {}, faerEnrage = 0, mT[5] = {}, nT[7] = {}, hT[6] = {}, lT[5] = {}, loaStart = 0, pT[3] = {}, gT[5] = {},
                     uT[7] = {}, thadT[7] = {}, stT[2] = {}, feT[2] = {}, addDiedAt = 0;   // thadT[6]: ball-lightning grace/rearm
            int nothPhase = 0, heigPhase = 0, thadPhase = 0;
            uint32_t sporeN = 0;
            std::vector<NaxxTimed> wraps, injected;
            uint64_t stalagg = 0, feugen = 0, reviveWho = 0;
            std::unordered_map<uint64_t, int> charges;
            // wave 2
            bool razuvAdds = false, razOn = false, gothOn = false, gothGate = false, gothRight = true, horseOn = false, sapOn = false;
            std::vector<uint64_t> understudies, gothAdds, iceBlocked, ktAdds, heigPorted;   // heigPorted: boss_heigan portedPlayersThisPhase
            uint32_t mcTryMs = 0, tauntMs = 0, boneMs = 0;   // batch K: the companion priest's understudy
            uint32_t rT[3] = {}, goT[4] = {}, hoT[4][2] = {}, sT[7] = {}, kT[8] = {}, ktStart = 0, ktEnrageAt = 0;   // boss_kelthuzad enrageTimer
            int gothPhase = 0, gothWave = 0, gothTps = 0, sapAir = 0, sapBolts = 0, ktPhase = 0, ktSkel = 0, ktAb = 0, ktWv = 0, ktGuard = 0;
            int hoSW[4] = {}, gothSpeech = 0;
            uint32_t hoSWAt[4] = {};   // when the first Shield Wall landed (boss_four_horsemen m_uiShieldWallTimer)
            uint32_t sapBirthAt = 0; bool sapBorn = false;   // (2023 on: he is no spawn - his bones, stepped on, raise him 22 s later)
            uint64_t horse[4] = {}, wingBuffet = 0;
            std::unordered_map<uint32_t, std::unordered_map<uint64_t, int>> marks;
            // remainders 54: Loatheb's eye stalks (boss_loatheb WhackAStalk: six slots, twenty spots)
            struct Stalk { uint64_t guid = 0; uint32_t at = 0; int idx = -1; int state = 0; uint32_t born = 0; } stalks[6];
            bool stalksInit = false;
            // parity r2: per-creature script state (the maggots, fissure, spirit, slimes, warriors): [0] next timer, [1] last colour spell / flags, [2] state
            std::unordered_map<uint64_t, std::array<uint32_t, 3>> trash;
            std::unordered_map<uint64_t, uint64_t> spiritPortal;   // spirit guid -> its portal
        } naxx;
        int theldren = 0;   // BRD's The Challenge: 1 the banner is down (DATA_THELDREN IN_PROGRESS), 2 done
        std::vector<uint64_t> ringAdds;
        std::vector<uint32_t> postboxes;
        int flip = 0;
    };
    InstanceRun inst_;
    std::vector<uint32_t> scriptedDone_;   // the scripted bosses beaten under a lockout (the session fills it from the save)
    std::vector<uint32_t> scriptedBossDied_;   // scripted bosses just beaten (the session takes them for the lockout)
    std::unordered_map<uint32_t, std::vector<uint32_t>> instanceDone_;   // map -> scripted bosses beaten in this instance
    void instanceEnter(uint32_t map, uint32_t nowMs);
    void instanceTick(uint32_t nowMs);
    void instanceDied(Entity& e, uint32_t nowMs);
    bool summonRagnaros(uint32_t nowMs);
    bool majordomoGossip(const Entity& e) const;
    const char* instanceGossipText(const Entity& e) const;   // a scripted encounter's gossip option (nullptr: none)
    const char* instanceGossipText2(const Entity& e) const;   // remainders 52: a second option beside it (Knot's teach)
    bool instanceGossipSelect(Entity& e, uint32_t nowMs);
    void gossipHello(const Entity& e);   // a scripted gossip's hello (Krug: back to his first page)
    bool gossipSelectReopens(const Entity& e) const;   // selecting the option shows the next page instead of closing (Krug)
    bool instanceGossipSelect2(Entity& e, uint32_t nowMs);
    Entity* raidVictim();
    void tickBlackwingLair(uint32_t nowMs);
    bool instanceFlag(uint32_t f) const;
    void setInstanceFlag(uint32_t f);
    bool allSpawnsDead(uint32_t entry) const;
    void dungeonEventObject(Entity& go, uint32_t nowMs);
    void dungeonEventAreaTrigger(uint32_t id, uint32_t nowMs);
    void tickDungeonEvents(uint32_t nowMs);
    // Kalimdor dungeons (offline_kalimdor_dungeons.cpp): the instance scripts' data (SET_INST_DATA, CONDITION_INSTANCE_DATA)
    // and their events - Blackfathom Deeps' Fires of Aku'mai, Wailing Caverns' Naralex, Razorfen Kraul's ward and the
    // Snufflenose Gopher, Razorfen Downs' Belnistrasz and the gong
    std::unordered_map<uint32_t, std::unordered_map<uint32_t, uint32_t>> instData_;   // map -> type -> value (until the instance resets)
    std::unordered_map<uint32_t, std::unordered_map<uint32_t, uint64_t>> instData64_;   // SET_INST_DATA64 (38): map -> type -> guid/value
    std::unordered_map<uint32_t, uint32_t> savedVariables_;   // SET_SERVER_VARIABLE (54) / CONDITION_SAVED_VARIABLE (11):
                                                              // vMaNGOS persists these in its database; here in the save (v42), server-wide
    static bool kdMap(uint32_t map);
    // remainders 48: a linked spawn's passive condition (creature_linking FLAG_CANT_SPAWN_IF_BOSS_DEAD /
    // _ALIVE, CreatureLinkingHolder::CanSpawn) and an instance boss whose encounter type is DONE staying
    // dead for the life of the instance (OnCreatureRespawn in the Gnomeregan / Wailing Caverns scripts)
    bool linkedSpawnAllowed(uint32_t spawnIdx, uint32_t nowMs) const;
    bool bossLockoutDone(uint32_t entry) const;
    uint32_t instData(uint32_t type) const;
    void setInstData(uint32_t type, uint32_t value, uint32_t nowMs);
    uint64_t instData64(uint32_t type) const;
    void setInstData64(uint32_t type, uint64_t value);
    void kdInstanceData(uint32_t type, uint32_t value, uint32_t nowMs);
    void kdEnter(uint32_t nowMs);
    void kdObjectUse(Entity& go, uint32_t nowMs);
    void kdDied(Entity& e, uint32_t nowMs);
    void kdScriptEvent(Entity* src, Entity* target, uint32_t nowMs);
    bool kdEscortPoint(Entity& npc, uint32_t point, uint32_t nowMs);   // true: the script holds the escort here
    void kdEscortEnded(Entity& npc, bool success, uint32_t nowMs);
    void kdDiscipleReset(uint32_t nowMs);   // remainders 50: a failed Naralex event can begin again
    void kdEscortStarted(Entity& npc, uint32_t nowMs);
    void kdSpellLanded(Entity& caster, const SpellInfo& s, Entity* target, uint32_t nowMs);
    void kdOpenDoor(uint32_t goEntry);
    void tickKalimdorDungeons(uint32_t nowMs);
    void tickNaralex(uint32_t nowMs);
    void tickBelnistrasz(uint32_t nowMs);
    void tickZulFarrak(uint32_t nowMs);
    void kdStripExtracted(Entity& e, uint32_t spell, uint32_t nowMs);   // remainders 28: a hand-ported cast leaves the extracted list
    void tickMaraudon(uint32_t nowMs);
    void tickDireMaul(uint32_t nowMs);
    bool dreadsteedEvent(uint32_t eventId, uint32_t nowMs);
    void tickDreadsteed(uint32_t nowMs);
    void dsDespawnObjects(uint32_t entry, float x, float y, float r);
    void dsEnd(bool success, uint32_t nowMs);
    void kdSortCrystals();
    void tickRuinsAQ(uint32_t nowMs);
    void aq20SpawnCrystals(int used, uint32_t nowMs);
    const char* kdGossipText(const Entity& e) const;
    const char* kdGossipText2(const Entity& e) const;
    bool kdGossipSelect(Entity& e, uint32_t nowMs);
    bool kdGossipSelect2(Entity& e, uint32_t nowMs);
    void kdAreaTrigger(uint32_t id, uint32_t nowMs);
    struct KDungeon {
        // Blackfathom Deeps
        int firesLit = 0;
        uint32_t waveAt[4] = {}, checkMs = 0;
        std::vector<uint32_t> litFires;
        std::vector<uint64_t> waveMobs;
        // Wailing Caverns: the Disciple of Naralex
        uint64_t disciple = 0, naralex = 0;
        int point = -1, phase = 0;
        uint32_t eventAt = 0, potionAt = 0, sleepAt = 0, castEnd = 0;
        bool yelled = false, belAggro = false;
        std::vector<std::pair<uint64_t, uint32_t>> ecto;   // Evolving Ectoplasms immune until
        std::vector<uint64_t> attackers;
        // Razorfen Downs: Belnistrasz's ritual
        uint64_t belnistrasz = 0;
        int ritual = -1;
        uint32_t ritualAt = 0;
        std::vector<uint64_t> ritualMobs;
        // Zul'Farrak: the pyramid (Sergeant Bly's crew, the troll waves), Weegli's charge, Zum'rah's wards, the graves
        std::vector<uint64_t> zfBase, zfMoved;
        uint32_t zfMajor = 0, zfMinor = 0, zfGroup = 0, zfCrewMs = 0, zfBlyAt = 0, zfWeegliMs = 0, zfWardMs = 0;
        int zfBly = 0, zfWeegli = 0;
        bool zfRegen = false;
        std::vector<uint64_t> zfGraves;
        // Maraudon: Celebras the Redeemed's walk
        bool noxOn = false, noxInvis = false;   // Maraudon: Noxxion (boss_noxxion)
        uint32_t noxVolleyAt = 0, noxUpperAt = 0, noxAddsAt = 0, noxInvisUntil = 0, noxFaction = 0;
        uint64_t celebras = 0;
        int celPhase = 0;
        uint32_t celAt = 0;
        bool celRead = false, celShown = false;
        uint32_t larvaAt = 0;   // remainders 46: the spewed larva comes back 4 s after the spewer's animation
        uint64_t vineHealed = 0;   // remainders 46: the healed Celebrian vine already cleared its corrupted twin
        bool felvineOff = false;   // remainders 46: the Felvine Shards held despawned until Alzzin dies
        uint64_t celAura = 0;
        // Dire Maul: the crystals' rooms, the tribute run, Alzzin, Mizzle
        std::vector<uint64_t> dmRoom[5];
        bool dmSorted = false, dmAlzzinAdds = false;
        // remainders 28 (D2): Landslide's shardlings, Zevrim's Sacrifice, Immol'thar's rotation
        uint32_t landShardAt = 0, zevSacAt = 0;
        uint32_t immTrampleAt = 0, immBiteAt = 0, immEyeAt = 0, immPortalAt = 0, immEnrageAt = 0;
        std::vector<uint64_t> immEyes;
        int dmGuards = 6;
        // remainders 49 (D2): the Dire Maul scripted trash - Mana Remnant / Arcane
        // Aberration / Residual Monstrosity (west) and the Gordok Brute (north), per creature
        struct DmTrash { uint64_t guid = 0; uint32_t t[4] = {}; bool on = false, done = false; int32_t prevHp = -1; };
        std::vector<DmTrash> dmTrash;
        uint64_t dmMizzle = 0;
        uint32_t dmMizzleStep = 0, dmChorushAt = 0;
        // remainders 52: Knot Thimblejack's walk out once freed (npc_knot_thimblejack
        // MovementInform chain), and the fixed trap standing for Slip'kik (go_fixed_trap)
        uint64_t dmKnot = 0;
        int dmKnotStep = 0;   // 0 chained, 1..13 walking the points, 14 gone
        uint32_t dmKnotAt = 0;   // the 5 s despawn once he reaches the last point
        uint64_t dmFixedTrap = 0;
        bool dmTrapArmed = false;   // the fixed trap stands (its template is bundle material, so position is tracked)
        float dmTrapX = 0, dmTrapY = 0, dmTrapZ = 0;
        // Dire Maul bosses (remainders 29): Alzzin's forms, Tendris, King Gordok + Cho'Rush
        bool alzOn = false;
        int alzPhase = 0;   // 0 satyr, 1 wolf, 2 tree (boss_alzzin_the_wildshaper m_uiChPhase)
        // remainders 48: his out-of-combat walk between the two channeling points (m_uiOOCPhase / m_uiOOCTimer)
        int alzOocPhase = 0; uint32_t alzOocAt = 0; bool alzOocWalking = false;
        uint32_t alzPhaseAt = 0, alzEvadeAt = 0, alzT[8] = {};   // thorns, disarm, enervate, knock, mangle, bite, regen, wither
        bool tenOn = false, tenProtectors = false;
        uint32_t tenTrampleAt = 0, tenUpperAt = 0, tenVinesAt = 0, tenInvokeAt = 0;
        bool gorOn = false;
        uint32_t gorT[4] = {}, gorLinkAt = 0;   // sunder, mortal strike, war stomp, berserker charge
        bool choOn = false, choMelee = true, choEquipped = false;
        uint32_t choT[4] = {}, choLinkAt = 0;
        // Magister Kalendris (remainders 31): his rotation and melee/range stance
        bool kalOn = false, kalMelee = true;
        uint32_t kalT[4] = {};   // shadow word: pain, mind flay, mind blast, dominate mind
        // Captain Kromcrush + the Gordok guards (remainders 47): their rotations
        bool kromOn = false, kromRetal = false, kromReavers = false;
        int kromGossip = 0, kromRunPoint = -1;   // remainders 53: ogre-suit gossip step; his run to Fengus (-1: not running)
        uint32_t kromT[2] = {};   // mortal cleave, intimidating shout
        bool guardOn[3] = {}, guardEnrage[3] = {};   // Fengus, Slip'kik, Mol'dar
        uint32_t guardT[3][4] = {};   // shield charge, shield bash, strike, knock away
        // Ruins of Ahn'Qiraj
        struct Trap { uint64_t go = 0; uint32_t armAt = 0, until = 0; float x = 0, y = 0, z = 0; };   // (x/y/z: remainders 37 - the trap GO template is not in the shipped pack, the trap is tracked by position until the bundle rebuild)
        std::vector<Trap> sandTraps;
        uint32_t kurTrapAt = 0;
        bool kurEnraged = false;   // remainders 37 (boss_kurinnaxx): the 30 % Enrage + emote, once a pull
        bool moamAggro = false;   // remainders 37 (boss_moam): aggro emote + hand-run timers seeded
        uint32_t moamTrampleAt = 0, moamDoubleAt = 0, moamDrainAt = 0;
        int moamStone = 0;   // 0 fighting, 1 stone
        uint32_t moamStoneAt = 0, moamBackAt = 0, moamLastMs = 0;
        int32_t moamPower = 0;
        int moamStones = 0;   // (times he turned to stone this run)
        uint64_t moamVictim = 0;
        std::vector<uint64_t> fiends;
        uint64_t buruEggs[6] = {};
        uint32_t buruEggAt[6] = {}, buruSpeedAt = 0, buruPlagueAt = 0, buruTransformAt = 0;
        int buruPhase = 0;   // 0 eggs, 1 transforming, 2 transformed
        uint64_t buruFix = 0;
        bool buruOn = false;   // remainders 31: Thorns on the pull, Dismember before the change
        uint32_t buruArmor = 0;   // remainders 55: his template armor, restored on Reset (20000 in phase 1, 0 after)
        uint32_t buruDismemberAt = 0;
        bool ayaGround = false, ayaFrenzy = false, ayaUp = false;
        float ayaZ = 0;   // her ground height, kept while she hovers 20 yd above it (boss_ayamiss Relocate, scriptFly)
        bool ayaRelocated = false;
        uint32_t ayaRelocAt = 0;
        uint32_t ayaParalyzeAt = 0, ayaSwarmAt = 0;
        // remainders 31: Ayamiss's phase-gated stingers/lash/thrash, the Paralyze threat
        // hold-and-restore, and the swarmers' out-of-combat despawn clock
        uint32_t ayaStingAt = 0, ayaSprayAt = 0, ayaLashAt = 0, ayaThrashAt = 0;
        uint64_t ayaSacGuid = 0;
        int32_t ayaSacThreat = 0;
        uint32_t ayaSacAt = 0;
        bool ayaSacGround = false;
        std::vector<uint64_t> ayaSwarmers;
        uint32_t ayaOocLast = 0;
        uint64_t ayaVictim = 0;
        struct Larva { uint64_t guid = 0, victim = 0; int wp = 0; uint32_t readyAt = 0; };   // readyAt: mob_zara_larvaAI Active (2 s)
        std::vector<Larva> larvae;
        bool ossOn = false, ossStrong = true;
        uint32_t ossStrengthAt = 0;
        // remainders 30 (D3/D2): Ossirian's rotation, Tortheldrin's, Celebras the Cursed's
        uint32_t ossCurseAt = 0, ossStompAt = 0, ossWindsAt = 0, ossPullAt = 0;
        float ossBaseSpeed = 0;
        struct OssThreat { uint64_t who = 0; int32_t value = 0; };
        std::vector<OssThreat> ossThreat;   // Enveloping Winds: threat held while the aura lasts
        uint32_t tortBlastAt = 0, tortCounterAt = 0, tortSummonAt = 0, tortWhirlAt = 0;
        uint32_t celWrathAt = 0, celRootsAt = 0, celCorruptAt = 0;
        std::vector<uint64_t> tornadoes, crystals;
        std::vector<int> crystalIdx, crystalHist;
        // AQ20 trash (remainders 45): Anubisath Guardian's rolled spells, Flesh Hunter's
        // Consume, the Gladiators' Vengeance, Tuubid's mark and who follows it
        struct AnuState {
            bool on = false, enraged = false, exploding = false;
            uint32_t spell1 = 0, spell2 = 0, spell3 = 0, spell4 = 0, summonEntry = 0;
            uint32_t t1 = 0, t2 = 0, tSummon = 0, tExplode = 0;
            std::vector<uint64_t> summons;
        };
        std::unordered_map<uint64_t, AnuState> anu;
        struct FleshState {
            bool on = false, charged = false;
            uint32_t consumeAt = 0, dmgAt = 0, thrashAt = 0;
            uint64_t victim = 0;
        };
        std::unordered_map<uint64_t, FleshState> flesh;
        bool gladDown = false;   // a Qiraji Gladiator died: the living ones Vengeance
        uint64_t tuubidMark = 0;
        uint32_t tuubidMarkAt = 0;
        std::unordered_map<uint64_t, uint32_t> markFollowAt;   // warrior/needler -> next mark check
        std::unordered_map<uint64_t, bool> warriorEnraged;
        // Razorfen Kraul: tubers the gopher found
        std::vector<uint32_t> tubers;
        // Dire Maul: the Dreadsteed ritual (go_pedestal_of_immol_thar) - 0 nothing, 1 J'eevee sets the nodes, 2 the demon waves,
        // 3 waiting for the Xorothian Glyphs, 4 the Dreadsteed and his master
        int dsPhase = 0;
        uint32_t dsGobjAt = 0, dsGobjStep = 0, dsWaveAt = 0, dsWaveStep = 0, dsNodeAt = 0, dsNodeNb = 0, dsAuraAt = 0;
        int64_t dsNodeTrack = 0;
        bool dsUp[3] = {false, false, false};
        float dsPts[18][2] = {};
        uint64_t dsJeevee = 0; uint32_t dsJeeveeAt = 0, dsJeeveeStep = 0;
    } kd_;
    // Eastern Kingdoms dungeons (offline_ek_dungeons.cpp, offline_ek_dungeons2.cpp): the instance scripts' events
    static bool ekMap(uint32_t map);
    static bool ekMap2(uint32_t map);
    static bool scriptedMap(uint32_t map);   // the Kalimdor or the Eastern Kingdoms dungeons' instance data
    std::unordered_map<uint32_t, std::unordered_map<uint32_t, uint8_t>> goSpawnState_;   // map -> object spawn index -> state (until the reset)
    Entity* ekCreatureByDbGuid(uint32_t dbGuid);
    void ekObjectState(uint32_t goEntry, uint8_t state, float x = 0, float y = 0, float r = -1.0f);
    Entity* ekObject(uint32_t goEntry, float x, float y, float r);
    void ekHostileTo(Entity& e, Entity& who);
    bool ekAllDead(uint32_t entry) const;
    void ekEnter(uint32_t nowMs);
    void ekInstanceData(uint32_t type, uint32_t value, uint32_t nowMs);
    void ekInstanceData2(uint32_t type, uint32_t value, uint32_t nowMs);
    void ekObjectUse(Entity& go, uint32_t nowMs);
    void ekObjectUse2(Entity& go, uint32_t nowMs);
    void ekDied(Entity& e, uint32_t nowMs);
    void ekDied2(Entity& e, uint32_t nowMs);
    void ekTick(uint32_t nowMs);
    void ekTick2(uint32_t nowMs);
    const char* ekGossipText(const Entity& e) const;
    const char* ekGossipText2(const Entity& e) const;
    bool ekGossipSelect(Entity& e, uint32_t nowMs);
    bool ekGossipSelect2(Entity& e, uint32_t nowMs);
    void ekAreaTrigger(uint32_t id, uint32_t nowMs);
    void ekAreaTrigger2(uint32_t id, uint32_t nowMs);
    void tickDeadmines(uint32_t nowMs);
    void tickShadowfangKeep(uint32_t nowMs);   // remainders 48: the Wolf Guard patrols
    void smEventData(uint32_t value, uint32_t nowMs);
    void tickScarletMonastery(uint32_t nowMs);
    void gnFace(int i, bool on, uint32_t nowMs);
    void tickGnomeregan(uint32_t nowMs);
    void tickGrubbis(uint32_t nowMs);
    bool gmWaypoint(Entity& npc, uint32_t point, uint32_t nowMs);
    void gmWaypointStart(Entity& npc, uint32_t point, uint32_t nowMs);
    void gmPhaseStep(Entity& npc, uint32_t nowMs);
    void gmSummonPack(Entity& npc, int pack, uint32_t nowMs);
    void gmCharge(int which, bool on, uint32_t nowMs);
    void gmFail(uint32_t nowMs);
    void gmStart(Entity& npc, uint32_t nowMs);
    static bool ekMap3(uint32_t map);
    void ekInstanceData3(uint32_t type, uint32_t value, uint32_t nowMs);
    void ekObjectUse3(Entity& go, uint32_t nowMs);
    void ekDied3(Entity& e, uint32_t nowMs);
    void ekTick3(uint32_t nowMs);
    void ekRespawnObject(uint32_t goEntry, float x, float y, float r, uint32_t nowMs);
    void ekFreeze(Entity& e, bool frozen, uint32_t nowMs);
    bool ekFrozen(const Entity& e) const;
    void tickUldaman(uint32_t nowMs);
    void tickSunkenTemple(uint32_t nowMs);
    void sunkenTempleEvent(uint32_t eventId, uint32_t nowMs);
    void tickSunkenTempleAvatar(uint32_t nowMs);
    static bool ekMap4(uint32_t map);
    void ekInstanceData4(uint32_t type, uint32_t value, uint32_t nowMs);
    void ekObjectUse4(Entity& go, uint32_t nowMs);
    void ekDied4(Entity& e, uint32_t nowMs);
    void ekTick4(uint32_t nowMs);
    void ekUpdateEntry(Entity& e, uint32_t entry);
    bool ekIsSpawn(const Entity& e, uint32_t dbGuid) const;
    void tickStratholme(uint32_t nowMs);
    void tickScholomance(uint32_t nowMs);   // remainders 33: Theolen / Malicia / Polkelt rotations
    // parity r2 (offline_ghosts.cpp): the small Scholomance / Stratholme scripts (npc_reanimated_corpse, npc_unstable_corpse,
    // npc_scholomance_student, npc_spectral_projection, mob_restless_soul, mobs_spectral_ghostly_citizen, mob_freed_soul,
    // go_supply_crate, go_scarlet_cannon)
    struct GhostState {
        bool combat = false, aggro = false, tagged = false, ressed = false, evaded = false, transformed = false, feigned = false, studentRespawned = false;
        uint32_t last = 0, dieLeft = 5000, hauntLeft = 20000, healAt = 0;
        uint64_t tagger = 0;
    };
    std::unordered_map<uint64_t, GhostState> ghost_;
    void tickGhosts(uint32_t nowMs);
    void ghostSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs);
    void ghostEmote(Entity& c, Entity& who, uint32_t textEmote, uint32_t nowMs);
    void ghostDied(Entity& e, uint32_t nowMs);
    void ghostObjectUse(Entity& go, uint32_t nowMs);
    static bool ekMap5(uint32_t map);
    void ekInstanceData5(uint32_t type, uint32_t value, uint32_t nowMs);
    void ekObjectUse5(Entity& go, uint32_t nowMs);
    void ekDied5(Entity& e, uint32_t nowMs);
    bool ekDamage5(Entity& src, Entity& e, int32_t& damage, uint32_t nowMs);
    void ekCreatureCreated5(Entity& e);
    void ekTick5(uint32_t nowMs);
    void tickThekal(uint32_t nowMs);
    const char* ekGossipText4(const Entity& e) const;
    const char* ekGossipText5(const Entity& e) const;
    bool ekGossipSelect4(Entity& e, uint32_t nowMs);
    bool ekGossipSelect5(Entity& e, uint32_t nowMs);
    void ekAreaTrigger4(uint32_t id, uint32_t nowMs);
    void ekAreaTrigger5(uint32_t id, uint32_t nowMs);
    void tickBlackrockDepths(uint32_t nowMs);
    void tickBlackrockSpire(uint32_t nowMs);
    // Eastern Kingdoms quest events (offline_ek_quests.cpp)
    void ekQuestRewarded(uint32_t quest, Entity* ender, uint32_t nowMs);
    void kdQuestRewarded(uint32_t quest, Entity* ender, uint32_t nowMs);   // remainders 52: Knot freed / the broken trap fixed (instance_dire_maul)
    void tickEkQuests(uint32_t nowMs);
    void ekQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs);
    void tickDashel(uint32_t nowMs);
    void tickTriage(uint32_t nowMs);
    void tickObsidion(uint32_t nowMs);
    void tickOozes(uint32_t nowMs);
    bool ekQuestObject(Entity& go, uint32_t nowMs);
    void tickUrok(uint32_t nowMs);
    void tickStitches(uint32_t nowMs);
    void tickPiznik(uint32_t nowMs);
    void tickDarrowshire(uint32_t nowMs);
    void darrowDespawnAll(uint32_t nowMs);
    void josephHello(Entity& j, uint32_t nowMs);
    void repairBotHello(Entity& bot, uint32_t nowMs);   // Field Repair Bot 74A teaches a 300-engineer (offline_quest_events.cpp)
    void tickJoseph(uint32_t nowMs);
    const char* worldGossipText(const Entity& e) const;
    bool worldGossipSelect(Entity& e, uint32_t nowMs);
    void staveBegin(Entity& e, uint32_t nowMs);
    void tickStave(uint32_t nowMs);
    void staveSpellHit(Entity& t, uint32_t spell, uint32_t nowMs);
    bool ekEscortPoint(Entity& npc, uint32_t point, uint32_t nowMs);   // (EK audit: an escort script's summons)
    void ekAreaTriggerWorld(uint32_t id, uint32_t nowMs);
    bool testUnkillable_ = false;   // (the tests only)
    bool playerInvulnerable_ = false;   // .dbg god: reject damage before any health/death/durability side effects
    void stitchesDied(Entity& s, uint32_t nowMs);
    void tickMarli(Entity& m, uint32_t nowMs);
    void tickJeklik(uint32_t nowMs);      // remainders 35 (boss_jeklik)
    void tickMandokir(uint32_t nowMs);    // remainders 35 (boss_mandokir)
    void tickRenataki(uint32_t nowMs);    // remainders 35 (boss_renataki)
    bool zgSummonMadness(uint32_t nowMs);   // remainders 57: Gurubashi Mojo Madness at the Brazier of Madness
    void tickMadness(uint32_t nowMs);       // remainders 57: Gri'lek / Hazza'rah / Wushoolay rotations
    void tickZgTrash(uint32_t nowMs);     // remainders 51 (zulgurub_trash)
    void tickArlokk(uint32_t nowMs);     // remainders 36 (boss_arlokk + mob_prowler)
    void tickHakkar(uint32_t nowMs);     // remainders 36 (boss_hakkar)
    void ayaLand(Entity& a);              // Ayamiss back on the ground: the climb's script move ends
    void tickJindo(uint32_t nowMs);      // remainders 36 (boss_jindo + shade/totems)
    void tickInHouseBosses(uint32_t nowMs);   // offline_inhouse_bosses.cpp: Chromaggus
    struct IhBoss { uint32_t t[8] = {}; uint8_t phase = 0; uint8_t pick[2] = {}; uint64_t target = 0; bool refocus = false;
                    std::vector<uint64_t> red, mut; };   // Chromaggus: red-afflicted / mutated players (death heals him)
    std::unordered_map<uint64_t, IhBoss> ihBoss_;
    void tickTapoke(uint32_t nowMs);
    void tapokeHome(Entity& t, uint32_t nowMs);
    void ekSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs);
    struct EkQuests {
        uint32_t scanAt = 0;
        std::unordered_map<uint32_t, uint32_t> cauldronAt;   // the cauldron's spawn guid -> when it may call its lord again
        std::unordered_map<uint32_t, uint64_t> cauldronLord;   // the lord it called (timed-or-dead: topped up in combat)
        uint64_t unbagwa = 0;
        int unbagwaWave = 0;
        uint32_t unbagwaAt = 0, unbagwaFlags = 0;   // his npc flags before StartEvent took the quest-giver mark away
        std::vector<uint64_t> apes;
        struct ApeSeen { uint64_t guid = 0; uint32_t despawnMs = 0; };
        std::vector<ApeSeen> apesAlive;   // seen alive last scan; one gone at/after its despawn time timed out alive (event resets)
        // npc_sickly_critter: Apply Salve landed - cured 1.5 s later, gone at 10 s (ForcedDespawn)
        struct Sickly { uint64_t guid = 0; uint32_t cureAt = 0, goneAt = 0, cured = 0, display = 0; bool done = false; };
        std::vector<Sickly> sickly;
        uint64_t bartleby = 0, dashel = 0, thugs[2] = {0, 0};
        int dashelPhase = 0;   // 1 the fight, 2 he yields and goes home, 3..7 the talk (npc_dashel_stonefist's phases)
        uint32_t dashelAt = 0;
        bool thugsAlive = false;
        // Triage (npc_doctor / npc_injured_patient)
        uint64_t doctor = 0;
        uint32_t docQuest = 0, docSummonAt = 0, docLastMs = 0;
        int docSummoned = 0, docDied = 0, docSaved = 0;
        struct Patient { uint64_t guid = 0; bool saved = false; float hpLeft = 0; };
        std::vector<Patient> patients;
        // Rise, Obsidion! (npc_obsidion)
        uint64_t obsidion = 0, dorius = 0;
        int32_t obsNext = 0;
        uint32_t obsTalkAt = 0, obsSmashAt = 0, obsKnockAt = 0;
        bool obsRunning = false;
        uint32_t basketFreeAt = 0;   // Lard's Picnic Basket: in use for 5 minutes
        // Urok Doomhowl (go_urok_challenge): the challenge's runes, the ogres, the dead ones
        uint64_t urokChallenge = 0;
        int urokStep = 0, urokDead = 0;
        uint32_t urokAt = 0;
        uint64_t urokRunes[6] = {}, urokOgres[3] = {};
        // The Missing Diplomat 11 (npc_tapoke_slim_jahn): his run from the inn, his friend, his talk
        uint64_t tapoke = 0, tapokeFriend = 0;
        int tapokeWp = -1, tapokePhase = 0;   // waypoint; 1 running, 2 beaten (the talk), 3.. the talk's steps
        uint32_t tapokeAt = 0;
        // Stitches (npc_sirra_vonindi / npc_stitches, Duskwood): his walk to Darkshire, the Night Watch against him
        uint64_t stitches = 0, selkin = 0, dodds = 0; uint32_t stitchesFreeAt = 0, blombergSayAt = 0, stitchesRotAt = 0; int stitchesWp = 0;
        bool stitchesFought = false;
        std::vector<uint64_t> watchmen;
        // Miran (Protecting the Shipment): the Dark Iron raiders at his point 19
        uint64_t miran = 0; std::vector<uint64_t> miranRaiders;
        // an escort's ambush (Feero Ironhand): what it summoned, the line when the last is down
        uint32_t landmarkFreeAt = 0;
        // The Battle of Darrowshire (go_darrowshire_trigger), Joseph Redpath
        bool dsOn = false; uint64_t dsTrigger = 0; uint32_t dsFaction = 0, dsStep = 0, dsPhaseAt = 0; uint32_t dsMob[7] = {};
        std::vector<uint64_t> dsMobs; uint64_t dsMarduk = 0, dsRedpath = 0, dsCorrupted = 0, dsDavil = 0, dsHorgus = 0;
        uint64_t josephGuid = 0; uint32_t josephStep = 0, josephAt = 0;
        // Stave of the Ancients: a friendly face about to turn, or the demon
        struct Stave { uint64_t guid = 0, hunter = 0, precious = 0, hiddenFriend = 0, hiddenPet = 0; uint32_t transformAt = 0, despawnAt = 0, t1 = 0, t2 = 0; };
        std::vector<Stave> stave;
        uint64_t piznik = 0; uint32_t piznikAt = 0, piznikTimer = 0; int piznikPhase = 0;   // piznikTimer: out-of-combat time only (UpdateAI)   // (Gerenzo's Orders: the Venture Co. waves at the mine)   // (Cuergo's Gold: the Inconspicuous Landmark in use)
        uint64_t ambushNpc = 0; std::vector<uint64_t> ambush; int32_t ambushEndText = 0; bool feeroYelled = false;
        // pack4: The Balance of Light and Shadow (7622, eastern_plaguelands.cpp npc_eris_havenfire):
        // eight archers on the hills shoot the peasants, waves of peasants walk to the light and
        // warriors come for them (and mostly for the player); 50 peasants through completes it,
        // 15 dead fails it and Eris is gone.
        struct ErisEvent {
            bool active = false;
            uint64_t eris = 0, light = 0;
            int wave = 0, died = 0, survived = 0;
            uint32_t peasantAt = 0, warriorAt = 0, buffAt = 0;
            uint64_t archers[8] = {}; uint32_t archerAt[8] = {};
            struct Peasant {
                uint64_t guid = 0;
                uint8_t stage = 0;   // 0 to the rally point, 1 to the light, 2 counted
                float cx = 0, cy = 0, dx = 0, dy = 0;
                uint32_t sayAt = 0;
                bool counted = false;
            };
            std::vector<Peasant> peasants;
            std::vector<uint64_t> warriors;
            uint64_t posts[14] = {};   // the death posts / slain peasants, one per dead peasant (first 14)
        } eris;
    } ekq_;
    void erisBegin(Entity& eris, uint32_t nowMs);
    void erisEnd(bool complete, bool despawnEris, uint32_t nowMs, bool silent = false);
    void tickEris(uint32_t nowMs);
    // The Great Masquerade (quest_stormwind_rendezvous.cpp): Squire Rowe's signal, Reginald Windsor's walk through Stormwind, the unmasking of Lady Katrana Prestor
    struct SwEvent {
        uint64_t rowe = 0, windsor = 0, mercutio = 0, katrana = 0;
        int roweStep = 0; uint32_t roweAt = 0, roweFlags = 0;
        bool windsorUp = false, roweKnows = false;
        uint32_t at = 0, beginAt = 0, despawnAt = 0, finalAt = 0, katranaBackAt = 0;
        int tick = 0;
        bool begin = false, summonHorse = false, shooHorse = false, greet = false, beginQuest = false, accepted = false, needCheck = false;
        bool phaseFinale = false, combatEnded = false, over = false;
        uint64_t guards[30] = {}, drags[10] = {};
        bool guardNeed[6] = {};
        uint32_t guardAt[6] = {};
        std::deque<std::vector<WaypointNode>> paths;
        struct Home { uint64_t guid; float x, y, z, o; };
        std::vector<Home> homes;
    } sw_;
    struct SwHomePt { float x, y, z, o; };
    SwHomePt swHomeOf(const Entity& e) const;
    const char* swGossipText(const Entity& e) const;
    bool swGossipSelect(Entity& e, uint32_t nowMs);
    void swQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs);
    void tickStormwind(uint32_t nowMs);
    void swWalk(Entity& e, float x, float y, float z, bool run, uint32_t nowMs);
    void swTickRowe(uint32_t nowMs);
    void swUpdate(Entity& w, uint32_t nowMs);
    void swPokeRowe(uint32_t nowMs);
    void swEndScene(Entity& w, uint32_t nowMs);
    void staveDespawn(EkQuests::Stave& s, Entity& d, bool cleaner, uint32_t nowMs);

    struct EKDungeon {
        // the Deadmines
        int dmAlarm = 0;
        uint32_t dmAlarmAt = 0;
        // remainders 48: Shadowfang Keep's Wolf Guards, revealed 6 s after Silverlaine / Springvale die
        // (instance_shadowfang_keep m_uiSpawnPatrolOnBaronDeath / OnCmdDeath, respawn delays 7201 / 7202)
        uint32_t sfkPatrolAt[2] = {}; bool sfkPatrolShown[2] = {};
        uint64_t smite = 0, smiteVictim = 0;
        int smitePhase = 1, smiteStep = 0;
        uint32_t smiteAt = 0, smiteSpellAt = 0;
        // Scarlet Monastery
        uint64_t mograine = 0, whitemane = 0;
        uint32_t smState = 0;
        uint64_t smAshWielder = 0, smAshHighlord = 0;
        uint32_t smAshAt = 0;
        uint8_t smAshStep = 0;
        // Stratholme: the Unforgiven (once), the two rat-trap gates (reset 30 min, open again 20 s, the critters 2 s)
        bool strUnforgiven = false;
        // remainders 33: Scholomance room bosses (boss_doctor_theolen_krastinov,
        // boss_instructor_malicia, boss_lorekeeper_polkelt)
        uint32_t theoRendAt = 0, theoBackAt = 0, theoFrenzyIn = 1000, theoLast = 0;
        uint32_t malGravesAt = 0, malCorrAt = 0, malRenewAt = 0, malFlashAt = 0, malTouchAt = 0;
        uint32_t malFlashCount = 0, malTouchCount = 0;
        bool polkAggro = false;
        // Mar'li (boss_marli): the eggs, the Spawn of Mar'li, the spider's phase (Enveloping Webs, Charge, back again)
        uint32_t darkKeeper = 0; uint64_t darkKeeperGuid = 0;   // (BRD: 1-6 the portrait's keeper, 7 dead)
        bool marliHatched = false; uint32_t marliSpawnAt = 0, marliSpiderAt = 0, marliTrollAt = 0, marliWebAt = 0, marliChargeAt = 0;
        uint32_t marliCd[5] = {}; bool marliCdInit = false;   // her two forms' cast timers, kept across the change (boss_marli)
        // remainders 34: Venoxis (boss_venoxis) - phase-gated timers (Holy Nova, Dispel,
        // Holy Fire, Renew, Holy Wrath / Poison Cloud, Thrash, Venom Spit, Parasitic Serpent)
        uint32_t venT[9] = {}; bool venPhase2 = false; std::vector<uint64_t> venAdds;
        // remainders 36: Arlokk / Hakkar / Jin'do rotations (boss_arlokk,
        // boss_hakkar, boss_jindo)
        bool arlAggro = false, arlPhase2 = false, arlVanished = false;
        uint64_t arlGuid = 0, arlMarked = 0;
        uint32_t arlPainAt = 0, arlBackAt = 0, arlMarkAt = 0, arlThrashAt = 0, arlGougeAt = 0;
        uint32_t arlWwAt = 0, arlRavageAt = 0, arlVanishAt = 0, arlVisibleAt = 0, arlTrollAt = 0, arlSummonAt = 0;
        float arlDmgMin = 0, arlDmgMax = 0;
        uint32_t arlOocLast = 0;   // last tick, for the prowlers' out-of-combat despawn
        bool arlPanthered = false;   // she has been the panther once this fight: her +35 % damage and 1.7 scale stay (boss_arlokk)
        std::vector<std::pair<uint64_t, uint32_t>> arlProwlers;   // guid, retarget-at (mob_prowler)
        bool hakAggro = false;
        uint32_t hakSiphonAt = 0, hakCorruptAt = 0, hakInsaneAt = 0, hakBerserkAt = 0;
        uint32_t hakAspectAt[5] = {};   // Jeklik, Venoxis, Mar'li, Thekal, Arlokk
        uint64_t hakInsaneGuid = 0; int32_t hakInsaneThreat = 0; uint32_t hakInsaneCheckAt = 0;
        bool jinAggro = false;
        uint32_t jinBrainAt = 0, jinWardAt = 0, jinHexAt = 0, jinDelusionAt = 0, jinShadeAt = 0, jinBanishAt = 0;
        uint64_t jinHexGuid = 0, jinDelusionGuid = 0; int32_t jinHexThreat = 0;
        uint64_t jinWashedGuid = 0; int32_t jinWashedThreat = 0; uint32_t jinWashCheckAt = 0;
        std::vector<uint64_t> jinSummons;
        uint32_t strTrap[2][3] = {};
        // Herod (boss_herod): his Myrmidons while he fights, his Trainees when he dies (mob_scarlet_trainee: down the hall)
        uint64_t herod = 0;
        uint32_t herodWwUntil = 0;   // boss_herod: rooted while he whirlwinds (m_uiRootTimer 11 s)
        bool herodWw = false, herodEnraged = false, herodAggro = false;
        // remainders 32: Doan / Loksey / Fairbanks rotations (boss_arcanist_doan,
        // boss_houndmaster_loksey, boss_high_inquisitor_fairbanks)
        uint32_t doanPolyAt = 0, doanSilenceAt = 0, doanExplAt = 0;
        bool doanShielded = false, doanDetonate = false;
        uint32_t lokBloodAt = 0;
        bool lokAggro = false;
        uint32_t fairCurseAt = 0, fairDispelAt = 0, fairFearAt = 0, fairHealAt = 0, fairSleepAt = 0;
        bool fairShielded = false;
        std::vector<uint64_t> myrmidons;
        struct Trainee { uint64_t guid = 0; int group = 0, step = 0; uint32_t startAt = 0; bool fled = false; };
        std::vector<Trainee> trainees;   // (the event's last value: back to NOT_STARTED from DIED_ONCE resets her)
        // Gnomeregan: Blastmaster Emi Shortfuse's walk (Grubbis)
        uint64_t gmEmi = 0, gmGrubbis = 0;
        std::vector<uint64_t> gmSummons;
        uint8_t gmPhase = 0;
        int32_t gmTimer = 0;
        uint32_t gmLast = 0, gmResumeAt = 0, gmStartNext = 0;
        bool gmSouthOpen = false, gmNorthOpen = false, gmAggroSaid = false;
        // Gnomeregan
        uint64_t therm = 0;
        uint32_t gnFace[6] = {};
        std::vector<uint64_t> gnBombs;
        bool tpPhase2 = false;
        uint32_t tpKnockAt = 0, tpBombAt = 0;
        float tpX = 0, tpY = 0, tpZ = 0;
        // Uldaman
        uint32_t ulIronayaAt = 0, ulArchAt = 0, ulMinionAt = 0, ulTremorAt = 0, ulScanAt = 0, ulMinionSpellAt = 0;
        uint64_t ulKeeper = 0, ulArch = 0, ulIronaya = 0;
        uint32_t ulIronayaArcingAt = 0;
        bool ulArchOn = false, ulGuardians = false, ulWarders = false;
        bool ulIronayaKnock = false, ulIronayaStomp = false;
        std::unordered_set<uint64_t> ulAwake;
        std::vector<std::pair<uint64_t, uint32_t>> ulWaking;
        // the Sunken Temple
        uint32_t stScanAt = 0;
        bool stDreamAggro = false, stAtalAggro = false;
        uint32_t stAvatarAt = 0, stAvatarSuppressAt = 0, stAvatarFailAt = 0;
        uint64_t stAvatarGuid = 0;
        uint32_t stAvatarFlames = 0;
        bool stAvatarBloodkeeper = false, stAvatarFirstWave = false;
        std::vector<uint64_t> stAvatarUsedFlames;
        uint64_t stMalfurionGuid = 0;
        uint32_t stMalfurionAt = 0;
        int stMalfurionSpeech = -1;
        bool stMalfurionSceneDone = false;
        // Stratholme
        uint32_t strRunEnd = 0, strSentriesAt = 0, strRewardAt = 0, strRamsteinAt = 0, strAuriusTriggerAt = 0;
        int strRunPhase = 0, strGuardsDead = 0, dathPhase = 0;
        uint32_t dathSayAt = 0;   // boss_dathrohan_balnazzar: the transform line 4 s after the change (m_uiTransform_Timer)
        uint64_t ysida = 0, dathrohan = 0;
        bool strRamsteinSeen = false;
        // Blackrock Depths
        std::vector<uint32_t> brdBraziers, brdCoffers;
        std::vector<uint64_t> brdKegs;
        uint64_t brdJailWindsor = 0, brdJailReginald = 0;
        bool brdWindsorFight = false, brdReginaldFight = false;
        uint8_t brdJailReginaldPause = 0;
        bool brdJailDoorReacted = false, brdJailFightStarted = false;
        int brdStolen = 0, brdSeven = 0;
        uint32_t brdSevenAt = 0, brdSevenCheck = 0;
        // Plugger Spazzring (boss_plugger_spazzring): idle lines, Demon Armor up, the pickpocket
        // reaction, and his fight timers (the extracted list's repeats were wrong)
        uint64_t plugger = 0;
        uint32_t plugSayAt = 0, plugArmorAt = 0, plugPickAt = 0;
        uint32_t plugBanishAt = 0, plugImmolateAt = 0, plugBoltAt = 0, plugCurseAt = 0;
        bool plugAggro = false, plugPickSeen = false;
        // Blackrock Spire
        int brsStage = 0, brsWave = 0, brsPrevAlive = -1, brsDoorStep = 0, brsFlameWave = 0;
        uint32_t brsAt = 0, brsWaveSent = 0, brsDoorAt = 0, brsFlameAt = 0, brsRendWait = 0;
        uint64_t brsGyth = 0, brsRend = 0;
        std::vector<uint64_t> brsMobs;
        std::vector<uint64_t> brsSpectators;
        bool brsSpectatorsSpawned = false;
        std::vector<uint64_t> brsRooms[7];
        // Zul'Gurub
        uint32_t zgPowerAt = 0;
        int zgStacks = -1;
        bool zgMarliPulled = false;
        uint64_t zgGahzGuid = 0;
        uint32_t zgGahzAt = 0, zgGahzSpellAt[3] = {};
        bool zgGahzTriggered = false;
        bool zgGahzAggro = false;   // remainders 37 (boss_gahzranka): timers seed on the pull, not the lure
        uint64_t zgThekalGuid[3] = {};
        uint32_t zgThekalReviveAt[3] = {};
        bool zgThekalFeigned[3] = {};
        uint32_t zgThekalTigerAt = 0;
        bool zgThekalTigerPending = false, zgThekalTiger = false, zgThekalDone = false, zgThekalEnraged = false;
        // remainders 35: Jeklik / Mandokir / Renataki rotations (boss_jeklik,
        // boss_mandokir, boss_renataki)
        bool jekAggro = false, jekPhase2 = false;
        uint32_t jekChargeAt = 0, jekScreechAt = 0, jekSonicAt = 0, jekSwoopAt = 0, jekPierceAt = 0;
        uint32_t jekPainAt = 0, jekHealAt = 0, jekFlayAt = 0, jekCurseAt = 0;
        uint32_t jekGroundBatAt = 0, jekFlyBatAt = 0, jekGcdUntil = 0;
        bool manAggro = false, manVileDead = false, manEnraged = false, manOhganDead = false, manKillSeen = false;
        uint64_t manOhganGuid = 0, manWatchGuid = 0, manKillGuid = 0, manFearGuid = 0, manSpiritGuid = 0;
        uint32_t manWatchAt = 0, manChargeAt = 0, manWwAt = 0, manMsAt = 0, manGcdUntil = 0, manWwUntil = 0;
        uint32_t manWatchCheckAt = 0, manSpiritAt = 0;
        float manWatchX = 0, manWatchY = 0; int32_t manWatchThreat = 0;
        bool manWatchMoved = false, manWatchActed = false;
        uint32_t ohgSunderAt = 0, ohgThrashAt = 0, ohgExecAt = 0;
        bool renAggro = false, renInvisible = false, renLight = false;
        uint32_t renBladesAt = 0, renGougeAt = 0, renShuffleAt = 0, renVanishAt = 0, renVisibleAt = 0, renThrashAt = 0;
        // remainders 51: ZG scripted trash (zulgurub_trash), per creature
        struct ZgTrash { uint32_t t[4] = {}; bool on = false, enraged = false; };
        std::unordered_map<uint64_t, ZgTrash> zgTrash;
        // remainders 57: Edge of Madness (instance_zulgurub TYPE_RANDOM_BOSS)
        uint64_t zgMadGuid = 0;
        bool zgMadAggro = false, zgMadAvatar = false;   // Gri'lek's fixate latch, once per Avatar
    } ek_;
    void tickNefarian(Entity& nf, uint32_t nowMs);
    void tickGolemagg(uint32_t nowMs);   // remainders 38 (boss_golemagg + mob_core_rager)
    void tickBroodlord(uint32_t nowMs);  // remainders 38 (boss_broodlord)
    void tickGarr(uint32_t nowMs);      // remainders 39 (boss_garr + mob_firesworn)
    void fireswornEruption(Entity& add, bool massive, uint32_t nowMs);
    void tickGeddon(uint32_t nowMs);    // remainders 39 (boss_baron_geddon)
    void tickShazzrah(uint32_t nowMs);  // remainders 39 (boss_shazzrah)
    void tickLucifron(uint32_t nowMs);   // remainders 40 (boss_lucifron)
    void tickSulfuron(uint32_t nowMs);   // remainders 40 (boss_sulfuron Inspire)
    void tickBwlDrakes(uint32_t nowMs); // remainders 41 (boss_firemaw / boss_ebonroc / boss_flamegor)
    void tickRazorgore(uint32_t nowMs);
    void tickCthun(uint32_t nowMs);
    // offline_aq.cpp
    void tickAQ(uint32_t nowMs);
    void aqDied(Entity& e, uint32_t nowMs);
    bool aqDamage(Entity& src, Entity& dst, int32_t& dmg, uint32_t spell, uint8_t school, uint32_t nowMs);
    void aqDamageTaken(Entity& dst, int32_t dmg, uint32_t nowMs);
    static bool aqIsBoss(uint32_t entry);
    void aqSetMaxHp(Entity& e, uint32_t maxHp, float pct);
    void aqMove(Entity& e, float x, float y, float z, float o);
    void aqResetThreat(Entity& e);
    bool aqDue(uint32_t& at, uint32_t lo, uint32_t hi, uint32_t nowMs);
    Entity* aqBossNear(uint32_t entry, float range);
    Entity* forceSpawn(uint32_t entry, uint32_t nowMs);
    // offline_naxx.cpp
    void tickNaxx(uint32_t nowMs);
    void naxxDied(Entity& e, uint32_t nowMs);
    std::vector<Entity*> naxxGroup();
    Entity* naxxNotTank(Entity& boss);
    void naxxZone(Entity& boss);
    void tickNaxx2(uint32_t nowMs);
    void tickNaxxTrash(uint32_t nowMs);   // parity r2: the maggots, the Shadow Fissure, the Spirit, the plague slimes, the Dark Touched Warriors
    void anubDoorFirstUse(Entity& go, uint32_t nowMs);   // go_anub_door
    bool sapphironBirthUse(Entity& go, uint32_t nowMs);   // go_sapphiron_birth: OnUse starts the birth (TYPE_SAPPHIRON SPECIAL)
    // mob_craftsman_omarion (instance_naxxramas.cpp): what the gossip tree asks of the player, and what a pick does
    bool omarionCraftOption(uint16_t skill, uint32_t learnSpell, uint32_t knowSpell, uint8_t minRank, uint32_t nowMs);   // LearnCraftIfCan
    bool omarionBook(uint32_t nowMs);   // the Handbook (22719), once
    void creatureEmote(Entity& e, uint32_t emote) { emit(SimEvent::Emote, e.guid, 0, emote, 0, 0, 0); }   // HandleEmote (one-shot)
    bool runesDoused() const;
    bool turned(const Entity& e) const { return e.bot && e.turnedUntilMs && now_ < e.turnedUntilMs; }
    void turnCompanion(Entity& b, uint32_t spell, uint32_t ms, uint32_t nowMs);
    void tickTurned(uint32_t nowMs);
    const std::vector<SavedInstance>* resumeInstances = nullptr; int64_t resumeUnix = 0;   // set around reset(): the saved instances to lay down first
    std::vector<SavedInstance> exportInstances(uint32_t nowMs, int64_t unixNow) const;   // parity item 9: what a save keeps of the instances
    void importInstances(const std::vector<SavedInstance>& saved, uint32_t nowMs, int64_t unixNow, uint32_t curMap);
    std::vector<uint32_t> resetInstances(bool raidsToo, uint32_t nowMs);   // CMSG_RESET_INSTANCES: the maps reset
    bool instanceEntryTooMany(uint32_t map, uint32_t nowMs);   // T6: 5 distinct instances an hour (MapManager::CanPlayerEnter)
    bool encounterInProgress(uint32_t map) const;   // T6: InstanceData::IsEncounterInProgress (the raid scripts that override it)
    bool encounterBlocksEntry(uint32_t map) const;   // T6: DungeonMap::CanEnter's encounter block (raid + encounter + group in combat inside)
    void mcRuneUsed(Entity& go, uint32_t nowMs);
    void cthunReset(uint32_t nowMs);
    void tickCthunWhispers(uint32_t nowMs);
    void cthunGrabTick(Entity& body, uint32_t nowMs);
    void cthunAreaTrigger(uint32_t id, uint32_t nowMs);
    void cthunTentacle(uint32_t entry, float x, float y, float z, Entity* at, uint32_t nowMs);
    Entity* cthunVictim();
    bool inStomach(uint64_t g) const;
    void removeAurasOf(Entity& e, uint32_t spell, uint32_t nowMs);
    void razorgoreReset(uint32_t nowMs);
    bool razorgoreEggTick(Entity& raz, uint32_t nowMs);
    uint8_t razorgoreDestroyEgg(Entity& raz, uint32_t nowMs);
    void razorgoreOrb(uint32_t nowMs);
    uint8_t memberClass(const Entity& e) const;
    bool scriptedBossLocked(uint32_t entry) const;
    bool runeBossDead(uint32_t entry) const;
    void summonMajordomo(bool inLair, uint32_t nowMs);
    void domoYielded(Entity& d, uint32_t nowMs, bool alreadyInLair);   // batch H: a boss died (or lies dead under a lockout): its doors open
    std::unordered_map<uint32_t, std::unordered_map<uint32_t, uint8_t>> goEntryState_;   // map -> object entry -> state (doors left open)   // batch H: spawns that stay away (raid lockouts; the session sets them)
    void setBotsEnabled(bool on) { botsEnabled_ = on; }
    // ".z focusmark" / ".z ccmark": the unit the companions go for first / leave alone (single player: the player's target)
    uint64_t focusGuid = 0, ccGuid = 0;
    bool companionAoe = true;
    uint32_t aoeNowUntilMs = 0;   // ".z aoe": area spells first for a few seconds
    // a companion's spells and swings grow with its level (level 10 = the kits' numbers); others: 1
    static float companionPower(const Entity& e) { return e.bot ? 0.5f + 0.05f * (float)e.level : 1.0f; }
    // profiles_[0] = the player, profiles_[1..4] = the four companions.
    CharacterProfile& playerProfile() { return profiles_[0]; }
    const CharacterProfile& playerProfile() const { return profiles_[0]; }
    CharacterProfile& playerProfileMutable() { return profiles_[0]; }
    // ---- WoWVita step 8: companions as whole characters (the spell engine; offline_companions.cpp)
    bool engineBot(const Entity& e) const {
        return e.bot && useSpellEngine() && e.profileIndex >= 1 && e.profileIndex <= kMaxGroup &&
               (profiles_[(size_t)e.profileIndex].skinLook[0] == 1 || profiles_[(size_t)e.profileIndex].skinLook[0] == 3);   // 3: "Start with 4"
    }
    bool engineChar(const Entity& e) const { return e.self || engineBot(e); }
    const CharacterProfile& profileOf(const Entity& e) const { return e.self || e.profileIndex < 1 ? profiles_[0] : profiles_[(size_t)e.profileIndex]; }
    CharacterProfile& profileOfMutable(const Entity& e) { return e.self || e.profileIndex < 1 ? profiles_[0] : profiles_[(size_t)e.profileIndex]; }
    const std::vector<uint32_t>& bookOf(const Entity& e) const {
        return e.bot && e.botIndex >= 0 && e.botIndex < kMaxGroup ? botBook_[(size_t)e.botIndex] : spellBook_;
    }
    bool knows(const Entity& e, uint32_t spell) const {
        const std::vector<uint32_t>& b = bookOf(e);
        return std::find(b.begin(), b.end(), spell) != b.end();
    }
    void buildCompanion(int slot, bool regear, bool starter = false);            // its spell book, talents, gear, stats for its level and spec
    void companionAutoGear(int slot, bool starter = false);                      // restores an emptied heirloom slot (it no longer conjures gear)
    std::array<uint32_t, 19> companionPickGear(int slot, bool starter) const;    // the level's kit from the pack's own items (pure)
    void companionGenerateStart(int slot);                                       // a new hire's starting equipment, once (Casual heirlooms / Hardcore recruitment gear)
    void companionRescaleHeirlooms(int slot);                                    // worn heirlooms follow the level
    int companionGive(int slot, const BagItem& given, BagItem* returnedOut, bool force = false, int emptySlot = -1);   // a traded item: 0 worn, else why not (see offline_companions.cpp)
    uint32_t companionGivenMask(int slot) const { return slot >= 0 && slot < kMaxGroup ? givenMask_[(size_t)slot] : 0; }
    void setCompanionGivenMask(int slot, uint32_t m) { if (slot >= 0 && slot < kMaxGroup) givenMask_[(size_t)slot] = m; }
    float companionItemScore(int slot, uint32_t entry) const;
    uint32_t bestCompanionSpell(const Entity& e, const char* name) const;   // its highest rank of that spell (0: none)
    // the companion AI's actions (offline_companions.cpp; the rotations are in offline_bots.cpp)
    bool hasAuraNamed(const Entity& e, const std::string& name, uint64_t caster = 0, uint8_t* stacks = nullptr) const;
    bool ccHeld(const Entity& e) const {   // batch D: held by crowd control (the party leaves it alone)
        static const char* const k[] = {"Polymorph", "Polymorph: Pig", "Polymorph: Turtle", "Shackle Undead", "Banish", "Hibernate",
                                        "Freezing Trap Effect", "Sap"};
        if (!spellStateIf(e)) return false;
        for (const char* n : k) if (hasAuraNamed(e, n)) return true;
        return false;
    }
    uint8_t formOf(const Entity& e) const { const UnitSpellState* st = spellStateIf(e); return st ? st->form : 0; }
    uint8_t comboOn(const Entity& e, uint64_t target) const {
        const UnitSpellState* st = spellStateIf(e);
        return st && st->comboTarget == target ? st->comboPoints : 0;
    }
    bool busyCasting(const Entity& e) const { const UnitSpellState* st = spellStateIf(e); return st && (st->castSpell || st->channelSpell); }
    bool companionShoot(Entity& bot, Entity& target, uint32_t nowMs);   // the ranged weapon / wand (Auto Shot, Shoot)
    void rangedShot(Entity& a, Entity& t, uint32_t spell, uint32_t nowMs);
    // batch K: ammo (Player::_ApplyAmmoBonuses / Spell::TakeAmmo / CheckItems NO_AMMO) - the player's bow, crossbow or gun
    // fires the arrows / bullets in the bags (no paper-doll ammo slot in this client: the best usable stack is loaded)
    uint8_t selectAmmo(uint32_t entry); // inventory error code; zero on success
    bool needsAmmo(const Entity& a) const;
    const ItemTemplate* loadedAmmo(const Entity& a) const;
    float companionAmmoDps(const Entity& a) const;   // parity audit I2: a companion's ammo damage a second (selected, else best carried; never consumed)
    float ammoDpsFor(const Entity& a) const;   // parity audit I2 (remainders 15): the ammo DPS in the ranged damage fields (Player::_ApplyAmmoBonuses)
    float takeAmmo(Entity& a);   // one round used: its damage a second (0 = none)
    float shotAmmoDps_ = 0;   // one Auto Shot / Shoot / Throw (offline_spells.cpp)
    bool isAutoRepeat(const SpellInfo& s) const;
    static bool isBinarySpell(const SpellInfo& s);
    float spellResistChance(const Entity& caster, const Entity& victim, uint8_t school, bool innate) const;
    static float rollPartialResist(float chancePct, Rng& rng);
    // the class spells the original scripts (offline_spell_scripts.cpp)
    uint8_t scriptCheckCast(Entity& caster, const SpellInfo& s, Entity* target);
    int32_t scriptEffectValue(Entity& caster, const SpellInfo& s, int k, Entity* t, int32_t value);
    bool scriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, int32_t value, uint32_t nowMs);
    void castSpawnSpell(Entity& e, uint32_t spell, uint32_t nowMs);   // Creature::CastSpawnSpell (UNIT_FLAG_SPAWNING)
    bool scriptItemEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs);   // spell_item.cpp: true = the effect is skipped
    void scriptAfterHit(Entity& caster, const SpellInfo& s, Entity* t, uint32_t nowMs);
    bool scriptDummyProc(Entity& owner, Entity& victim, const EAura& a, int k, const SpellInfo& s, uint32_t nowMs);
    static int igniteRank(uint32_t spell);   // 1..5 for the Ignite talent's ranks, else 0
    void igniteProc(Entity& owner, Entity& victim, uint32_t talentSpell, int32_t damage, uint32_t nowMs);
    void castCustom(Entity& caster, uint32_t spell, uint64_t target, int32_t bp0, uint32_t nowMs);
    uint32_t killXp(const Entity& e, const CreatureTemplate& t, uint32_t forLevel = 0) const;   // parity pass: vMaNGOS XP::Gain
    uint32_t groupKillXp(const Entity& e, const CreatureTemplate& t, uint32_t forLevel = 0) const;   // (realm rules: Rate.XP.Kill, Group.XP)
    // pets, totems, guardians (offline_pets.cpp)
    int ownerSlotOf(const Entity& owner) const;
    Entity* petOf(const Entity& owner);
    uint64_t steered() const { return steered_; }
    void setSteered(uint64_t g);
    void steeredTick();
    Entity* charmOf(const Entity& owner);   // a creature this one holds (Mind Control, Razorgore's possession)
    const Entity& sideOf(const Entity& e) const;   // a pet / totem acts for its owner (hostility, party spells)
    void petStatsForLevel(Entity& p, uint32_t level);
    void petLearnSpells(Entity& p);
    Entity* summonFor(Entity& owner, uint32_t entry, uint8_t kind, uint32_t durationMs, int totemSlot, uint32_t nowMs);
    bool toggleCosmeticCompanion(Entity& owner, uint32_t entry, uint32_t durationMs, uint32_t nowMs);
    void despawnSummon(Entity& p, uint32_t nowMs);
    void unsummonPet(Entity& owner, bool store, uint32_t nowMs);
    bool tamePet(Entity& owner, Entity& beast, uint32_t nowMs);
    bool isTameableBeast(const Entity& beast) const;   // P1: Beast + family + CREATURE_STATIC_FLAG_TAMEABLE
    uint8_t tameCheck(Entity& owner, Entity& beast) const;   // 0 ok, else PetTameFailureReason
    uint32_t petResetTalentsCost() const;   // P1: Pet::GetResetTalentsCost (10s, 50s, 1g, +1g to 10g; a day resets)
    bool petUnlearn(uint32_t nowMs);        // P1: CMSG_PET_UNLEARN - charge, clear taught/TP, relearn passives
    Entity* callHunterPet(Entity& owner, uint32_t nowMs);
    bool summonEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs, int32_t value = 0);   // value: a totem's health (EffectSummonTotem)
    void tickPet(Entity& p, uint32_t nowMs);
    void infernalBreakFree(Entity& p, Entity& owner, uint32_t nowMs);   // the enslavement ended: hostile, after the warlock
    void petOwnerLeveled(Entity& owner, uint32_t nowMs);
    void petGainXp(Entity& pet, uint32_t xp);   // Pet::GivePetXP
    uint32_t petNextXp(uint32_t level) const;
    void recordPet(Entity& owner);      // the pet that's out into its owner's profile (it stays out)
    void stashPets(uint32_t nowMs);     // before a map change / logout: what's out goes into the profiles
    void restorePets(uint32_t nowMs);   // after a map change / at login
    void companionPets(Entity& bot, uint32_t nowMs);
    bool companionTotems(Entity& bot, Entity* target, uint32_t nowMs);   // SummonShamanTotems: one a slot, in combat   // partybots: a hunter's beast, a warlock's demon, a shaman's totems
    Entity* totemOf(const Entity& owner, int slot) {
        const int s = ownerSlotOf(owner);
        return s >= 0 && slot >= 0 && slot < 4 ? entity(totemsOf_[(size_t)s][(size_t)slot]) : nullptr;
    }
    std::array<uint64_t, 1 + kMaxGroup> petOf_{};
    std::array<std::array<uint64_t, 4>, 1 + kMaxGroup> totemsOf_{};
    uint32_t petNumberCounter_ = 0;
    bool petDirty_ = false;
    bool forceHit_ = false;   // (a script's cast that cannot miss: the Orb of Domination's possession)   // (the server re-sends the pet bar / UNIT_FIELD_SUMMON)
    uint32_t customBpSpell_ = 0;
    int32_t customBp_ = 0;
    void stopAutoRepeat(Entity& e);
    bool companionHasRanged(const Entity& bot) const;
    bool companionStartResurrect(Entity& bot, uint64_t target, uint32_t spell, uint32_t nowMs);
    bool companionResurrecting(const Entity& bot) const { return bot.botIndex >= 0 && bot.botIndex < kMaxGroup && botRes_[(size_t)bot.botIndex].spell; }
    void companionTick(Entity& bot, uint32_t nowMs);       // a resurrection it is casting, eating and drinking
    bool companionEat(Entity& bot, bool drink, uint32_t nowMs);
    bool companionSitting(const Entity& bot) const { return bot.standState == 1; }
    void companionStand(Entity& bot);
    bool playerGhost = false;                              // (the session: released, a ghost)
    struct ResOffer { uint64_t from = 0; uint32_t spell = 0; int pct = 0; float x = 0, y = 0, z = 0; };
    ResOffer playerResOffer;                               // a companion resurrected the player: the session asks it
    std::array<uint32_t, kMaxGroup> companionTempLocks{};
    std::array<bool, kMaxGroup> companionGearDirty{};      // (the server re-sends its visible items)
    std::vector<std::pair<int, BagItem>> companionReturns;   // given items an upgrade replaced: mailed back (slot, entry)
    float playerCorpse[4] = {0, 0, 0, 0};                  // [3] = 1: the player's body lies there (the session sets it)
    bool playerCorpseSet = false;
    uint32_t playerCorpseMap = 0;
    CharacterProfile& botProfile(int i) { return profiles_[1 + ((i < 0 || i >= kMaxGroup) ? 0 : i)]; }
    const CharacterProfile& botProfile(int i) const { return profiles_[1 + ((i < 0 || i >= kMaxGroup) ? 0 : i)]; }
    void syncProfileFromEntity(int index);   // 0 = player, 1..4 = bots
    // Quest state (accept / progress is tracked here; the packet flow lives in the server layer). offline_quests.cpp
    enum QuestBlock : uint8_t { QuestOk = 0, QuestLowLevel, QuestRaceClass, QuestPrev, QuestDone, QuestInLog, QuestLogFull, QuestRace };
    QuestBlock questBlock(const QuestDef& q) const;              // can the player take it now? (no log-full: that refuses at accept, vMaNGOS CanAddQuest)
    // parity audit Q1: the overhead mark for one offered quest (GetDialogStatus: 1 grey !, 2 low-level hidden,
    // 4 repeatable blue ?, 5 !; 0 = not offered). questMarkFor and the GO status query share it.
    uint32_t questDialogMark(const QuestDef& q) const;
    // the client's quest giver mark for a creature (QuestMark: 0 none, 1 grey !, 2 chat, 3 grey ?, 4 blue ?, 5 !, 7 ?)
    uint32_t questMarkFor(uint32_t creatureEntry, bool innkeeper) const;
    uint32_t questMarkForObject(uint32_t goEntry) const;         // parity audit Q1: wanted posters get grey ! / blue ? too
    bool canCompleteQuest(const QuestLogEntry& e, const QuestDef& q) const;   // parity audit Q2: CanCompleteQuest, silent (no emit)
    uint32_t countQuestItem(uint32_t entry) const;               // parity audit Q2: bags + equipped (GetItemCount, no bank)
    uint32_t removeItemsEverywhere(uint32_t entry, uint32_t count);   // parity audit Q4: bags + bank + equipped; returns removed
    std::vector<uint32_t> questsOfferedBy(uint32_t creatureEntry, bool innkeeper) const;   // can be taken now
    std::vector<uint32_t> questsEndedBy(uint32_t creatureEntry, bool innkeeper) const;     // in the log
    bool acceptQuest(uint32_t questId, uint32_t nowMs, uint8_t* reason = nullptr, bool force = false);   // force: the test mode skips the level / race / log checks
    int questKillProgress(uint32_t questId) const;
    bool questComplete(uint32_t questId) const;
    bool questInLog(uint32_t questId) const;
    bool questDone(uint32_t questId) const;
    // turn in (choice: index into its choice items); 0 = done, else an INVALID_REASON (4 bags full, 20 items missing)
    int turnInQuest(uint32_t questId, uint32_t choice, uint32_t nowMs, uint32_t* xpOut = nullptr, uint32_t* moneyOut = nullptr);
    bool abandonQuest(int slot);
    uint32_t questXp(const QuestDef& q) const;
    uint32_t questXpBase(const QuestDef& q) const;
    uint32_t countPlayerItem(uint32_t entry, bool withBank = false) const;   // (vMaNGOS HasItemCount(.., inBankAlso))
    uint32_t roomFor(uint32_t entry) const;   // batch K
    // I6: would these grants all fit after those removals? (quest rewards: CanStoreItems; simulated, bags restored)
    bool canStoreAfter(const std::vector<std::pair<uint32_t, uint32_t>>& removes,
                       const std::vector<std::pair<uint32_t, uint32_t>>& adds);
    bool quietItemGrants_ = false;   // simulation: no ItemGained events
    bool lootFull_ = false;                    // batch K: the last takeLoot found the bags full
    bool questRefreshSuppress_ = false;        // parity audit Q2: turn-in removes req items without un-completing mid-reward
    bool removePlayerItems(uint32_t entry, uint32_t count);
    uint32_t freeBagSlots() const;
    bool questWantsItem(uint32_t itemEntry) const;               // an active quest still needs more of it (quest drops)
    // recount the items quest objectives want; the quests whose state changed are emitted (QuestComplete / QuestProgress)
    void refreshQuestItems();
    // set an objective counter directly (The Basics: the server counts its markers itself)
    void setQuestCounter(uint32_t questId, int objective, uint16_t value);
    const std::vector<QuestLogEntry>& questLog() const { return questLog_; }
    bool trySelfResurrect(Entity& e, uint32_t nowMs);   // Soulstone Resurrection, Reincarnation: death that does not happen
    void refreshPetAuras(Entity& owner, uint32_t nowMs); // Master Demonologist, Spirit Bond (effect 119); Leader of the Pack
    float stepMul_ = 1.0f;   // a far, idle creature thinks every fourth step and walks four steps' worth
    uint64_t curMainTarget_ = 0;   // the spell's explicit target (script OnCheckTarget: Intimidating Shout)
    bool reflecting_ = false;   // (a reflected spell is not reflected again)
    uint32_t* dbgUnhandled_ = nullptr;   // tests: [effect id] = the last spell whose effect fell through applyEffect
    void resetCooldownsForTest(Entity& e) { UnitSpellState& st = spellState(e); st.gcdEnd = 0; st.cooldownEnd.clear(); st.categoryEnd.clear(); }
    void addItemToPlayerForTest(uint32_t e, uint16_t n, uint32_t now) { addItemToPlayer(e, n, now); }
    // a profession recipe's CREATE_ITEM effect (the provenance tests): its output is crafted
    void createItemForTest(uint32_t spell, uint32_t nowMs) {
        const SpellInfo* s = data_ ? data_->spellInfo(spell) : nullptr;
        if (s && player_) for (int k = 0; k < 3; ++k) if (s->effect[k] == 24) createItemEffect(*player_, *s, k, s->basePoints[k] + 1, nowMs);
    }
    void clearAurasForTest(Entity& e) { UnitSpellState& st = spellState(e); for (int i = st.auraCount - 1; i >= 0; --i) if (!st.auras[i].passive) removeEngineAura(e, i, false, now_); setStandState(e, 0); }
    int auraCountForTest(const Entity& e) const { const UnitSpellState* st = spellStateIf(e); return st ? st->auraCount : 0; }
    bool inEngineDamage_ = false;   // engineDamage is inside applyDamage (rage is its own)
    void threatAssist(Entity& helper, Entity& helped, float threat, const SpellInfo* sp);   // HostileRefManager::threatAssist: split over what hates the helped unit
    void addThreatForTest(Entity& m, uint64_t who, int32_t v) { addThreat(m, who, v); }
    void evadeForTest(Entity& e, uint32_t nowMs) { aiEnterEvade(e, brain(e, nowMs), nowMs); }   // parity audit F10
    void applyEffectForTest(Entity& c, const SpellInfo& s, int k, Entity* t, uint32_t now, int32_t value = 100) { applyEffect(c, s, k, t, nullptr, now, false, value); }
    Entity* guardianOfForTest(const Entity& owner) { for (Entity& e : pool_) if (e.used && e.petOwner == owner.guid && e.petKind == 2) return &e; return nullptr; }   // P3 second pass
    void engineDamageForTest(Entity& a, Entity& b, int32_t v, uint32_t sp, uint8_t sch, uint32_t now, uint8_t fl, bool per) { engineDamage(a, b, v, sp, sch, now, fl, per); }
    void procEventForTest(Entity& actor, Entity* other, uint32_t flags, uint32_t ex, const SpellInfo* sp, int32_t amount, uint32_t now) { procEvent(actor, other, flags, ex, sp, amount, now); }
    Entity* aiTargetForTest(Entity& src, Entity* provided, uint8_t type, uint32_t p1, uint32_t p2, uint32_t spell = 0) {
        return aiTarget(src, provided, type, p1, p2, spell && data_ ? data_->spellInfo(spell) : nullptr);
    }
    bool mapEventActiveForTest(uint32_t id) const { return mapEvents_.count(id) != 0; }
    uint32_t mapEventDataForTest(uint32_t id, uint32_t k) const { auto e = mapEvents_.find(id); if (e == mapEvents_.end()) return ~0u; auto d = e->second.data.find(k); return d == e->second.data.end() ? 0 : d->second; }
    void tickDbScriptsForTest(uint32_t nowMs) { tickDbScripts(nowMs); }
    bool aiCommandForTest(const ScriptStep& s, Entity* src, Entity* tgt, uint32_t now) { return aiCommand(s, src, tgt, now); }
    auto& poolForTest() { return pool_; }   // remainders 17
    bool gridResidentAtForTest(float x, float y) const { return gridResidentAt(x, y); }
    void aiSayForTest(Entity& e, int32_t textId, Entity* target) { aiSay(e, textId, -1, target); }
    bool canDetectStealthForTest(const Entity& det, const Entity& tgt, bool* alert, uint32_t now) const { return canDetectStealth(det, tgt, alert, now); }
    bool stealthHiddenForTest(Entity& det, Entity& tgt, uint32_t now) { return stealthHidden(det, tgt, now); }
    // batch B (offline_db_scripts.cpp): conditions, the database scripts, quest hooks, escorts, spell-cast objectives
    bool conditionMet(uint32_t id, const Entity* target, const Entity* source, int depth = 0) const;
    void runDbScript(uint8_t kind, uint32_t id, Entity* source, Entity* target, uint32_t nowMs);
    void questAccepted(uint32_t id, uint64_t giver, uint32_t nowMs);    // quest_start_scripts, an escort starts
    void questRewarded(uint32_t id, uint64_t ender, uint32_t nowMs);    // quest_end_scripts
    void failQuest(uint32_t id);
    bool questFailed(uint32_t id) const;
    void questSpellCast(const Entity& caster, uint32_t spell, const Entity& target);
    bool spellCastObjective(uint32_t quest, int k) const;
    bool questCastSpell(uint32_t spell) const {   // some quest wants this spell cast on a creature / object
        if (!data_) return false;
        for (const auto& kv : data_->questHooks) for (uint32_t s : kv.second.spellCast) if (s == spell) return true;
        return false;
    }
    void objectScripts(Entity& go, uint32_t nowMs);
    void cppQuestHook(uint8_t kind, uint32_t id);                     // gameobject_scripts, a goober's / chest's event
    Entity* objectBySpawnGuid(uint32_t dbGuid);
    void setObjectState(Entity& go, uint8_t state);
    bool escortCreditNear(const Entity& npc) const;   // Q5: GroupEventHappens credit gate
    bool escortActive(uint64_t npc) const { for (const EscortRun& r : escorts_) if (r.npc == npc) return true; return false; }
    size_t escortCount() const { return escorts_.size(); }
    void tickEscortsForTest(uint32_t nowMs) { tickEscorts(nowMs); }   // remainders 21: the 1 s range-check cadence
    uint32_t gossipMenuOf(const Entity& npc) const {
        auto o = gossipOverride_.find(npc.guid);
        if (o != gossipOverride_.end()) return o->second;
        if (!data_) return 0;
        auto it = data_->gossipMenuOf.find(npc.entry);
        return it == data_->gossipMenuOf.end() ? 0 : it->second;
    }
    void setGossipMenu(uint64_t npc, uint32_t menu) { gossipOverride_[npc] = menu; }
    // batch C (offline_items.cpp): chance-on-hit item spells, openable items, lockboxes, disenchanting
    void itemCombatProcs(Entity& a, Entity& victim, uint32_t nowMs);
    uint8_t openItem(int index, uint64_t itemGuid, std::string* why);
    bool itemLootReleased();
    Entity* itemLootHolder(uint64_t guid);
    void setSpellItemTarget(int index, uint64_t itemGuid) {   // the next cast of the player's is on this bag item
        spellItemTarget_ = (int16_t)index;
        spellItemTargetGuid_ = itemGuid;
    }
    uint8_t checkItemTargetCast(const SpellInfo& s, int index);
    // a spell's item target: 0..19 a backpack item, 100 + slot a worn one
    uint32_t itemTargetEntry(int t) const {
        const CharacterProfile& p = profiles_[0];
        if (t >= 0 && t < p.bagCount) return p.bag[t].entry;
        if (t >= 100 && t < 119) return p.equipment[(size_t)(t - 100)];
        return 0;
    }
    ItemEnchants* itemTargetEnchants(int t) {
        CharacterProfile& p = profiles_[0];
        if (t >= 0 && t < p.bagCount) return &p.bag[t].ench;
        if (t >= 100 && t < 119 && p.equipment[(size_t)(t - 100)]) return &p.equipEnch[(size_t)(t - 100)];
        return nullptr;
    }
    void tickEnchants(uint32_t nowMs);
    // batch C2 (offline_pvp.cpp): Mind Control, duels with a companion
    void charmApplied(Entity& caster, Entity& target, uint32_t nowMs);
    void charmRemoved(Entity& target, uint32_t nowMs);
    void charmedTick(Entity& e, uint32_t nowMs);
    void charmBreak(Entity& e, uint32_t nowMs);
    uint8_t requestDuel(uint64_t bot, uint32_t nowMs);   // 0 the countdown runs
    bool duelPair(const Entity& a, const Entity& b) const;
    void endDuel(Entity* winner, Entity* loser, uint8_t how, uint32_t nowMs);
    void tickDuel(uint32_t nowMs);
    uint64_t duelOpponent() const { return duelWith_; }
    bool duelRunning() const { return duelActive_; }
    // batch E (offline_pets.cpp): happiness, loyalty, feeding, the stable
    void petCareTick(Entity& pet, uint32_t nowMs);
    void petModifyLoyalty(Entity& pet, int32_t add);
    uint8_t petHappinessState(const Entity& pet) const { return pet.petHappiness < 333000 ? 0 : pet.petHappiness >= 666000 ? 2 : 1; }
    float petHappinessDamage(const Entity& pet) const {
        if (!pet.petHunter || !pet.petOwner) return 1.0f;
        const uint8_t s = petHappinessState(pet);
        return s == 2 ? 1.25f : s == 0 ? 0.75f : 1.0f;
    }
    uint8_t feedPetCheck(int bagIndex) const;
    void feedPetEffect(Entity& caster, uint32_t nowMs);
    uint8_t stablePet(uint32_t nowMs);          // 0 ok, else SMSG_STABLE_RESULT's error
    uint8_t unstablePet(uint32_t petNumber, uint32_t nowMs, bool swap = false);   // P1: CMSG_UNSTABLE_PET vs CMSG_STABLE_SWAP_PET
    // P1: ObjectMgr::CheckPetName (0 ok, else PetNameInvalidReason); pack8: the DBC profane /
    // reserved regex lists (ValidateName) when the conversion carried them; pack7: the
    // reserved_name SQL set (RSVN) - a separate upstream check, both must survive
    static uint8_t petNameInvalid(const std::string& name, const std::vector<std::string>* profane = nullptr,
                                  const std::vector<std::string>* reservedPatterns = nullptr,
                                  const std::unordered_set<std::string>* reserved = nullptr);
    static uint8_t petNameInvalid(const std::string& name, const std::unordered_set<std::string>* reserved);
    uint8_t buyStableSlot();
    uint32_t stableSlotPrice(uint8_t slot) const;
    // batch F (offline_bank.cpp): the bank; quests' reward letters (the session mails them)
    int bankFromBag(int bagIndex);     // the bank slot it went to, -1 none (full / nothing)
    int bagFromBank(int bankIndex);
    int bankBagSlotsOf(int j) const;   // the bank bags: the size of bank bag j (0 = none)
    bool bankSlotValid(int v) const;
    int indexAtBankVSlot(int v) const;
    int freeBankVSlot(uint32_t entry) const;
    bool bankAddrToV(uint8_t bag, uint8_t slot, int* v) const;   // (255, 39..62) or (63..68, s) -> a bank virtual slot
    static void bankVToAddr(int v, uint8_t* bag, uint8_t* slot);
    int moveAny(bool fromBank, int fv, bool toBank, int tv);     // between any two slots of the bags and the bank
    int bankBagEquip(int storedIndex, int j);                    // a bag into bank bag slot j (bought ones only)
    int bankBagUnequip(int j);
    int buyBankSlot(uint32_t* cost);                             // BUY_BANK_SLOT_RESULT: 3 bought, 0 too many, 1 no money, 4 no price data
    // vMaNGOS CanBankItem / CanStoreItem(NULL_BAG, NULL_SLOT): the units join stacks with room first, the rest takes one
    // free slot (a bag made for it first). An InventoryResult: 0 moved, 51 BANK_FULL / 50 INVENTORY_FULL (nothing moved)
    int autoBankItem(int bagV);                                  // CMSG_AUTOBANK_ITEM: from the bags into the bank
    int autoStoreBankItem(int bankV);                            // CMSG_AUTOSTORE_BANK_ITEM: from the bank into the bags
    // remainders 23 (I6): the drag/autostore routes that used to snap back. A "place" is
    // 0 equipment slot, 1 worn bag, 2 stored virtual slot, 3 bank virtual slot, 4 bank bag.
    // All return an InventoryResult (0 done), all-or-nothing.
    int swapPlaces(int fk, int fn, int tk, int tn);              // Player::SwapItem between any two places
    int autoStoreBagItem(int fk, int fn, int dstBag);            // CMSG_AUTOSTORE_BAG_ITEM: dstBag 0 anywhere, 255 backpack, 19..22 a worn bag, 63..68 a bank bag
    int autoMovePlace(int fk, int fn, bool toBank);              // AUTOBANK / AUTOSTORE_BANK from a worn/bank-bag place
    int placeRoute(int op, int fk, int fn, int tk, int tn);     // the shared implementation (offline_bank.cpp)
    int autoEquipPlace(int fk, int fn);                          // CMSG_AUTOEQUIP_ITEM from the bank / a bag slot
    int splitAny(bool fromBank, int fv, bool toBank, int tv, int count);   // Player::SplitItem between the bags and the bank
    bool destroyBankItem(int bankV, int count);                  // CMSG_DESTROYITEM in the bank (count 0 / past the stack = all)
    int destroyBankBag(int j);                                   // an empty bank bag (0, or 31 CAN_ONLY_DO_WITH_EMPTY_BAGS)
    uint8_t slottedBagFlags(uint32_t entry) const;               // a bag back from a bag slot: bound if it binds on equip
    struct PendingMail { uint32_t mailTemplate = 0, sender = 0, money = 0, delaySecs = 0; std::vector<std::pair<uint32_t, uint32_t>> items; };
    std::vector<PendingMail> pendingMail;
    bool engineHasAuraForTest(const Entity& e, uint32_t s) const { return hasAuraFrom(e, s); }
    bool brainHasSpellForTest(Entity& e, uint32_t s, uint32_t nowMs);   // (the extracted list a script gates)
    void moveTowardForTest(Entity& e, float tx, float ty) { moveToward(e, tx, ty, now_, 0.0f); }
    bool inaccessibleForTest(const Entity& c, const Entity& t) const { return inaccessibleFor(c, t); }
    void moveZTowardForTest(Entity& e, float tz) { moveZToward(e, tz); }
    void applyGroundForTest(Entity& e) { applyGround(e); }
    void forceQuestCompleteForTest(uint32_t id) {   // (tests: every objective met - questComplete() recomputes live since parity audit Q2, so the cached flag alone no longer forces it; money/reputation objectives still read live)
        for (QuestLogEntry& e : questLog_) if (e.id == id) {
            e.complete = true; e.explored = true; e.failed = false;
            if (const QuestDef* q = data_ ? data_->quest(id) : nullptr)
                for (int k = 0; k < 4; ++k) { e.kills[k] = q->killCount[k]; e.items[k] = q->reqItemCount[k]; }
        }
    }
    void forceQuestForTest(uint32_t id) {   // (tests: into the log, as acceptQuest would, without the giver's checks)
        QuestLogEntry e; e.id = id;
        bool used[20] = {};
        for (const QuestLogEntry& le : questLog_) if (le.slot < 20) used[le.slot] = true;
        e.slot = 0; while (e.slot < 20 && used[e.slot]) ++e.slot;
        questLog_.push_back(e);
        if (const QuestDef* q = data_ ? data_->quest(id) : nullptr) updateQuestComplete(questLog_.back(), *q);
    }
    // ---- WoWVita step 2: the spell engine (offline_spells.cpp) - whole spells for the player
    bool useSpellEngine() const { return data_ && !data_->spellInfos.empty(); }
    UnitSpellState& spellState(const Entity& e) { return spellState_[e.guid]; }
    std::unordered_map<uint64_t, UnitSpellState>& spellStates() { return spellState_; }
    // WoWVita: the continent the player is on (the profile's; an old save's 0 / an unknown one: the pack's own)
    uint32_t currentMap() const {
        const uint32_t m = profiles_[0].mapId;
        return data_ && data_->hasMap(m) ? m : (data_ ? data_->mapId : 0);
    }
    std::vector<SavedAura> pendingAuras_;
    std::vector<SavedCooldown> pendingCooldowns_;
    int64_t pendingAwaySec_ = 0, pendingUnix_ = 0;
    bool freshPlayer_ = false;   // reset() of a new character (full health / mana once the tables are applied)
    const UnitSpellState* spellStateIf(const Entity& e) const {
        auto it = spellState_.find(e.guid);
        return it == spellState_.end() ? nullptr : &it->second;
    }
    // 0 = cast (or started), else SpellCastResult (1.12); dest: a ground target (Blizzard ...)
    uint8_t castSpell(Entity& caster, uint32_t spellId, uint64_t target, const float* dest, uint32_t nowMs,
                      bool triggered = false, uint32_t castItem = 0);
    void cancelSpellCast(Entity& caster, uint8_t reason, uint32_t nowMs);
    void recalcStats(Entity& e);                  // stats, health / power maxima, attack power, crit ... (player)
    void applyPassives(Entity& e);                // the passive spells the player knows, the worn items' equip spells
    void formBoosts(Entity& e, uint8_t form, bool apply, uint32_t nowMs);   // vMaNGOS Aura::HandleShapeshiftBoosts
    bool removeSpellAura(Entity& e, uint32_t spell, uint64_t caster = 0);   // CMSG_CANCEL_AURA, dispels ...
    std::vector<uint32_t>& spellBook() { return spellBook_; }
    const std::vector<uint32_t>& spellBook() const { return spellBook_; }
    bool learnSpell(uint32_t spell, bool announce = true);
    bool knowsWholeSpell(uint32_t spell) const;
    void setSpellBook(const std::vector<uint32_t>& b) { spellBook_ = b; }
    uint32_t xpToNext(uint32_t level) const;
    void initPlayerFromTables(Entity& p);
    // save 23: what the character comes back with (taken by the next initPlayerFromTables), and what to keep at a logout
    void setPendingRestore(const std::vector<SavedAura>& auras, const std::vector<SavedCooldown>& cds, int64_t secondsAway, int64_t unixNow) {
        pendingAuras_ = auras; pendingCooldowns_ = cds; pendingAwaySec_ = secondsAway; pendingUnix_ = unixNow;
    }
    std::vector<SavedAura> savedAuras(const Entity& e) const;
    std::vector<SavedCooldown> savedCooldowns(const Entity& e, int64_t unixNow) const;
    std::vector<std::string> diag;   // one-line diagnostics the session drains into the run log (perf_events.txt)
    mutable SimCost cost;
    void restoreAuras(Entity& e, const std::vector<SavedAura>& v, uint32_t nowMs, int64_t secondsAway);         // level stats, base health / mana from the pack's tables
    // ---- WoWVita step 3 (offline_talents.cpp): skills, talents, the attack table, spell modifiers, procs, gear rules
    struct SkillValue { uint16_t value = 0, max = 0; };
    const std::unordered_map<uint16_t, SkillValue>& skills() const { return skills_; }
    void dbgMaxSkills() { for (auto& kv : skills_) kv.second.value = kv.second.max; skillsDirty = true; }   // .dbg skill
    void dbgSetSkill(uint16_t id, uint16_t v, uint16_t m) { skills_[id] = SkillValue{v, m}; skillsDirty = true; }
    void setSkills(const std::vector<uint32_t>& blob);   // skill | value << 16, max per pair
    std::vector<uint32_t> skillsBlob() const;
    uint16_t skillValue(uint16_t skill) const;           // with the +skill auras
    bool skillsDirty = true;
    uint8_t skillCategory(uint16_t skill) const;         // SkillLine.dbc category (6 weapon, 7 class, 8 armor, 10 language ...)
    void refreshSkills();                                // the skills of the spell book (learning, a level up)
    uint32_t talentPointsFree() const;
    uint32_t talentPointsSpent() const;
    // 0 = learned, else why not: 1 unknown, 2 no points, 3 tier, 4 prerequisite, 5 max rank, 6 not this class
    uint8_t learnTalent(uint32_t talentId, uint32_t rank);
    uint32_t resetTalentsCost() const;
    bool resetTalents(bool free);                        // false: no talents to reset (the cost is the caller's)
    uint8_t talentResets = 0;                            // the respec multiplier (decays by one a month)
    uint32_t talentResetDay = 0;                         // days since 2020 of the last reset
    uint32_t today = 0;                                  // (set by the session: days since 2020)
    // 0 = can wear / wield it, else 1 level, 2 class / race, 3 proficiency, 4 skill, 5 reputation, 6 honor rank
    uint8_t canEquip(uint32_t itemEntry) const;
    std::string equipWhy(uint32_t itemEntry) const;   // why canEquip refuses, in words ("Only Warriors and Paladins can use that.")
    uint16_t weaponSkillOf(const Entity& e, bool ranged = false) const;
    uint16_t defenseSkillOf(const Entity& e) const;
    // ---- WoWVita step 4 (offline_professions.cpp): professions, gathering, skinning, crafting, fishing, using items
    std::function<bool(float x, float y, float z, float* level)> liquidLevel;   // the game's water surface (fishing)
    uint32_t zoneId = 0, areaId = 0;            // where the client says the player is (fishing loot / skill)
    std::function<bool(float x, float y, uint32_t* area, uint32_t* zone)> areaAtFn;   // the area / zone at a point (the bobber's)
    // parity sweep 4: the liquid at a point with its kind (W3D_LIQ_* flags: 0-3 water / ocean / magma / slime, 4 deep)
    std::function<bool(float x, float y, float z, float* level, uint8_t* flags)> liquidInfo;
    // the environment (offline_environment.cpp): exploration, rest, falls, breath / fatigue / lava
    void exploreArea(uint32_t area, uint32_t nowMs);            // CheckAreaExploreAndOutdoor
    uint32_t restedBonusFor(uint32_t xp);                       // GetXPRestBonus: the rested part, used up
    void restTick(uint32_t dtMs);                               // RestTickUpdate (while resting)
    void restOffline(int64_t seconds);                          // ComputeRest(offline) at login
    bool inTavern(uint32_t trigger) const;                      // IsPointInAreaTriggerZone
    std::unordered_map<uint32_t, uint32_t> areaTriggerCooldownUntil;   // pack7 ATRG: Map::m_areaTriggerCooldowns (nowMs)
    uint32_t restTrigger = 0;                                   // the inn's area trigger we entered
    bool restDirty_ = false;                                    // the rest fields to send
    bool drunkDirty_ = false;                                   // remainders 22 (F11): PLAYER_BYTES_3 to send
    bool waterBreathing() const;
    uint32_t breathIntervalMs() const;
    void stripOutdoorAuras(uint32_t nowMs);   // T4: indoors removes SPELL_ATTR_ONLY_OUTDOORS auras
    // T3: the Feign Death mirror bar (MirrorTimer::FEIGNDEATH): the longest feign aura's spell,
    // remaining and full duration; false when not feigning (or the aura has no end)
    bool feignMirror(uint32_t nowMs, uint32_t* spell, uint32_t* remainingMs, uint32_t* durationMs) const;
    void environmentalDamage(uint8_t type, uint32_t damage, uint32_t nowMs);   // Player::EnvironmentalDamage
    // remainders 24 (T3): the same for a companion (a player upstream): lava, drowning,
    // fatigue and falls reach it too, through its own mirror timers below
    void environmentalDamage(Entity& victim, uint8_t type, uint32_t damage, uint32_t nowMs);
    bool fallDamage(float zDiff, uint32_t nowMs);               // Player::HandleFall
    bool fallDamage(Entity& victim, float zDiff, uint32_t nowMs);
    uint32_t breathIntervalMs(const Entity& e) const;           // 0: the breath multiplier is 0 (Water Breathing)
    // Aura::HandleWaterBreathing / HandleModWaterBreathing: a breath aura (82 / 155) applied
    // to or removed from a player-like unit sets its stored breath multiplier, in handler order
    void breathAuraChanged(Entity& e, uint16_t type, bool apply);
    // Unit::GetCollisionHeight for a player-like entity (race / form / transform display, COLH pack data;
    // 2.0 yd when the pack has no row for the display, upstream's default) and the underwater test breath
    // runs on (Player::UpdateTerainEnvironmentFlags + GridMap::getLiquidStatus LIQUID_MAP_UNDER_WATER)
    float collisionHeightOf(const Entity& e) const;
    bool underwaterForBreath(const Entity& e, float liquidLevel) const;
    void companionEnvironmentTick(Entity& bot, uint32_t nowMs, uint32_t dtMs);   // breath / fatigue / lava / fall, per bot
    // remainders 11 (T3): Naxxramas slime is LiquidType 21, the one liquid entry with a SpellId
    // (28801); inSlime casts it triggered on the player-like victim, leaving removes it
    void naxxSlimeTick(Entity& e, bool inSlime, uint32_t nowMs);
    bool voidFall(float z, uint32_t nowMs);                     // T3: fell through the world (z < -500): half current health, then the graveyard
    uint32_t professionPointsFree() const;      // 2 - the primary professions known (PLAYER_CHARACTER_POINTS2)
    bool isPrimaryProfession(uint16_t skill) const;
    // CMSG_USE_ITEM: the backpack item 'index' (0..15); 0 = used, else a SpellCastResult (1.12)
    std::string itemUseRequirement(uint32_t entry) const;
    uint8_t useItem(int index, uint64_t target, uint32_t nowMs, const float* dest = nullptr, int wornSlot = -1);   // wornSlot: a worn item (trinkets); dest: a ground target (quest items)
    int32_t itemTemplateCharges(uint32_t entry) const;   // I5: the on-use spell's charges (signed: negative = expendable)
    int itemChargeSlot(uint32_t entry) const;            // r14: which spell slot carries the charges (ITEM_FIELD_SPELL_CHARGES + slot)
    int32_t itemChargesLeft(uint32_t entry, int16_t stored) const;   // charges left on one item (0 = none / not a charged item)
    void spendItemCharge(int at, uint32_t entry);   // one charge off the bag item at 'at' (100+slot: worn); expendables go at 0
    // a click on our bobber: 0 not hooked yet, 1 the fish escaped, 2 caught (the bobber's loot is rolled), 3 not ours
    uint8_t useBobber(Entity& bobber, uint32_t nowMs);
    uint64_t bobber() const { return bobber_; }
    void playerMoved(Entity& p, uint32_t nowMs);                    // casts / channels / auras that moving ends
    void removeAurasByInterrupt(Entity& e, uint32_t auraInterruptFlags, uint32_t except = 0);
    // UNIT_FIELD_BYTES_1 byte 3: stealth is the creep flag (0x02, the client crouches for it,
    // #326); pure invisibility is untrackable (0x04, translucent but standing).
    uint32_t veilByte(const Entity& e) const {
        return (hasAuraTypeRaw(e, 16) ? 0x02u : 0u) | (hasAuraTypeRaw(e, 18) ? 0x04u : 0u);
    }
    void dismount(Entity& e, uint32_t nowMs);              // ends every SPELL_AURA_MOUNTED aura (hit, or an attack started)
    // which drop: each on its own, one a group (mail loot takes no rate); source is the looted
    // creature/object for a loot entry's condition_id (pack6 LCND), nullptr where there is none
    std::vector<uint8_t> rollLootList(const std::vector<LootItem>& items, bool applyRate = true, const Entity* source = nullptr);
    bool lootStartQuestSuppressed(uint32_t item) const;   // parity audit N10: a quest-start item stops dropping once its quest is taken/done
    void setStandState(Entity& e, uint8_t state);
    void critterHit(Entity& critter, Entity& from, uint32_t nowMs);   // CritterAI::DamageTaken: it runs (30 s)   // UNIT_FIELD_BYTES_1 (and SMSG_STANDSTATE_UPDATE for the player)
    // ---- WoWVita step 5 (offline_travel.cpp): flight paths, the hearthstone's bind point, teleports, other continents
    struct BindPoint { uint32_t map = 0, zone = 0; float x = 0, y = 0, z = 0; bool set = false; };
    BindPoint bind;
    // camera spells (Mind Vision, Eyes of the Beast, Far Sight, Eye of Kilrogg): PLAYER_FARSIGHT, the unit the client's camera sits on
    bool sorFinishing_ = false;   // Spirit of Redemption: its end kills for real
    uint64_t farsight_ = 0;
    uint64_t steered_ = 0;   // the unit the client moves (SMSG_CLIENT_CONTROL_UPDATE): Mind Control, Eyes of the Beast, the Eye of Kilrogg
    uint32_t farsightSpell_ = 0;   // the spell that holds the view (its aura on the viewed unit, or the eye it summoned)
    void setFarsight(uint64_t guid);
    void farsightTick(uint32_t nowMs);
    void cameraEyeEffect(Entity& caster, const SpellInfo& s, int k, const float* dest, uint32_t nowMs);
    BindPoint mark;   // Ritual of Summoning, single player: the first cast marks the place, the next recalls you (and the companions) to it
    void ritualOfSummoning(Entity& caster, uint32_t nowMs);
    // (marking costs no Soul Shard, the recall does: with no mark, or standing at it, the cast marks)
    bool markHere(const Entity& e) const { return !mark.set || (mark.map == currentMap() && std::hypot(e.x - mark.x, e.y - mark.y) < 20.0f); }
    bool freeReagents(const Entity& e, const SpellInfo& s) const { return s.id == 698 && markHere(e); }
    std::array<uint32_t, 8> taxiMask{};
    // vMaNGOS PlayerTaxi: bit (node - 1) of the mask, as SMSG_SHOWTAXINODES carries it
    bool knowsTaxiNode(uint32_t node) const { return node >= 1 && node <= 256 && (taxiMask[(node - 1) / 32] & (1u << ((node - 1) % 32))); }
    void learnTaxiNode(uint32_t node) { if (node >= 1 && node <= 256) taxiMask[(node - 1) / 32] |= 1u << ((node - 1) % 32); }
    void initTaxiNodes();                                  // the race's first node (vMaNGOS PlayerTaxi::InitTaxiNodes)
    uint32_t nearestTaxiNode(const Entity& npc) const;    // the flight master's node (0: none)
    // vMaNGOS Player::ActivateTaxiPathTo: 0 = flying, else SMSG_ACTIVATETAXIREPLY's error (npc: at a flight master)
    uint8_t activateTaxi(const std::vector<uint32_t>& nodes, const Entity* npc, uint32_t nowMs);
    // batch L: SPELL_AURA_TRACK_CREATURES / TRACK_RESOURCES (HandleAuraTrackCreatures / Resources): the player's masks
    void trackMasks(uint32_t* creatures, uint32_t* resources) const;
    // Kalimdor audit: the Silithus wind stones (offline_kalimdor.cpp)
    struct StoneChoice { uint32_t spell = 0; const char* text = ""; };
    int windStoneTier(uint32_t entry) const;                    // 0 lesser, 1 normal, 2 greater, -1 not one
    bool wearsTwilightTrappings() const;
    std::vector<StoneChoice> windStoneOptions(const Entity& stone) const;
    bool windStonePunish(Entity& stone, uint32_t nowMs);
    bool scriptCast_ = false;                                   // a script's cast by the player (no spell book check)                       // not dressed for it: Abyssal Punishment
    uint8_t windStoneSelect(Entity& stone, uint32_t spell, uint32_t nowMs);
    bool windStoneActivated(Entity& stone, uint32_t spell, const Entity& caster, uint32_t nowMs);
    void tickWindSummons(uint32_t nowMs);
    struct WindSummon { uint64_t guid = 0, caster = 0; uint32_t t0 = 0; uint8_t text = 0, stage = 0; };
    std::vector<WindSummon> windSummons_;
    void objectGone(Entity& go, uint32_t nowMs);                // a spawned object goes until its respawn time
    // Kalimdor audit: followers (ScriptedFollowerAI quests: Tooga, Shay Leafrunner, Ringo, Kerlonian)
    struct FollowerRun {
        uint64_t npc = 0, targetGuid = 0;
        uint32_t quest = 0, faction = 0, npcFlags = 0, target = 0, timer = 0, step = 0, endAt = 0;
        uint8_t kind = 0;
        float reach = 5, followDist = 2.5f, wx = 0, wy = 0, moveX = 0, moveY = 0, tx = 0, ty = 0;
        bool paused = false, complete = false, post = false, recalled = false, wandering = false;
    };
    std::vector<FollowerRun> followers_;
    FollowerRun* followerOf(uint64_t guid);
    void followerQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs);
    void followerEnd(FollowerRun& f, bool failed, uint32_t nowMs);
    bool followerMove(Entity& e, uint32_t nowMs);                // its out-of-combat movement (true: handled)
    void followerSpell(Entity& caster, uint32_t spell, uint32_t nowMs);
    void tickFollowers(uint32_t nowMs);
    void kalimdorObjectUse(const Entity& go);                   // the Un'Goro pylons ...
    Entity* nearestOfEntry(uint32_t entry, float x, float y, float r);
    Entity* scriptTargetOf(Entity& caster, const SpellInfo& s, int k, Entity* given);   // spell_script_target
    void ekCreatureCreated(Entity& e);   // the Eastern Kingdoms dungeons' OnCreatureCreate
    Entity* instDataCreature(uint32_t id, const Entity& near);   // InstanceData::GetData64 (TARGET_T_CREATURE_FROM_INSTANCE_DATA)
    void kalimdorSummonUse(const Entity& go, uint32_t nowMs);    // Harpy Foodstuffs, the Hand of Iruxos Crystal
    void kalimdorObjectSummoned(Entity& go, uint32_t nowMs);     // a Ghost Magnet set down
    void kalimdorAreaTrigger(uint32_t id, uint32_t nowMs);       // the Twilight Grove
    void tickKalimdorSummons(uint32_t nowMs);
    // pack4: Freedom for All Creatures (2969, feralas.cpp npc_kindal_moonweaver + the captured
    // sprite darters): Kindal follows (a FollowerRun), the cage door is shut again, and each
    // darter within 40 yd of it waits for the door to open, then runs one of the eleven scripted
    // paths out. Six saved completes the quest; six dead fails it.
    struct KindalEvent {
        bool active = false, clampRespawn = false;   // SetRespawnTime(10) on success / her death
        uint64_t kindal = 0, gate = 0, lastVictim = 0;
        int saved = 0, died = 0;
        struct Sprite {
            uint64_t guid = 0;
            uint8_t path = 0, point = 0;   // the movement-info row; 0 to the start point, 1 to the end, 2 saved
            uint32_t runAt = 0, manaAt = 0;   // runAt: the 0-3 s delay until the door is seen open, then the time
            bool running = false, counted = false, armed = false;
        };
        std::vector<Sprite> sprites;
    } kindal_;
    // Silithus, the Ahn'Qiraj gate (silithus.cpp): A Pawn on the Eternal Board (8519) - the Crystalline Tear calls Anachronos the
    // Ancient, who closes the gate again with the dragonflights' help while the Kaldorei and the Qiraji fight - and Bang a Gong!
    // (8743), whose first turn-in opens the gate for good (offline: the first, always - there is no realm to be first on)
    struct AqGateScene {
        bool active = false, wasOpen = true;
        uint32_t stage = 0, at = 0;        // the next stage runs at `at` (0: it waits for a walk to end)
        uint8_t wait = 0;                  // the walk the scene waits on (see offline_kalimdor.cpp)
        uint64_t player = 0, anachronos = 0, fandral = 0, merithra = 0, caelestrasz = 0, arygos = 0, trigger = 0;
        uint64_t barrier = 0, runes = 0, roots = 0;
        int8_t force[3] = {-1, -1, -1};    // barrier / runes / roots state a gate object spawning now takes while the scene runs
        std::vector<uint64_t> army;
        uint32_t blockedUntil = 0;         // AbortScene: no new scene for 15 min
    } aqg_;
    struct AqGong { bool active = false; uint8_t step = 0; uint32_t at = 0; uint64_t gong = 0; } aqGong_;
    bool aqGateOpen() const { return questDone(8743); }   // the gong was rung: the gate stays open
    void aqGateObjectSpawned(Entity& go);
    void aqQuestAccepted(uint32_t quest, uint64_t giver, uint32_t nowMs);
    void aqQuestRewarded(uint32_t quest, Entity* ender, uint32_t nowMs);
    void aqSceneBegin(Entity& tear, uint32_t nowMs);
    void aqSceneAbort(uint32_t nowMs);
    void aqSceneEnd(uint32_t nowMs);
    void aqSceneStage(uint32_t nowMs);
    void aqSetupGate(int phase, uint32_t nowMs);
    void aqAnimateGate(Entity* go, int phase, uint32_t nowMs);
    void tickAqGate(uint32_t nowMs);
    void tickAqGong(uint32_t nowMs);
    // parity scripts (offline_dragons.cpp): the Dragons of Nightmare (vMaNGOS scripts/world/dragons_of_nightmare)
    struct DragonState {
        bool on = false;
        uint32_t last = 0, aura = 0, fog = 0, breath = 0, tail = 0, noReach = 0;
        uint32_t t[4] = {0, 0, 0, 0};        // the dragon's own timers (Ysondre: Lightning Wave; Emeriss: aura, infection; Taerar: blast, roar; Lethon: whirl)
        uint8_t counter = 1;                  // boss_dragon_of_nightmareAI::m_uiEventCounter
        uint32_t whirlTicks = 0, shadesUntil = 0;
        uint8_t shadesDead = 0;
        std::vector<uint64_t> fogs, druids, shades, spirits;
    };
    std::unordered_map<uint64_t, DragonState> dragons_;
    std::unordered_map<uint64_t, std::array<uint32_t, 4>> dragonAux_;   // a druid's / shade's / fog's / spirit's timers
    struct DragonEventState { bool away = false, initialized = false; bool dead[4] = {false, false, false, false}; uint32_t nextCheckMs = 0; } dragonEvent_;
    bool dragonEventActiveAt(int64_t unixNow) const;
    uint32_t dragonPermutedEntry(uint32_t spawnEntry) const;
    void dragonEventCheck(uint32_t nowMs, int64_t unixNow);
    void applyDragonPermutation(Entity& e);
    void tickDragons(uint32_t nowMs);
    void dragonReset(Entity& d, DragonState& s, uint32_t nowMs);
    void dragonDied(Entity& e, uint32_t nowMs);
    void dragonPlayerDied(Entity& e, bool emerissAura, bool markOfNature, uint32_t nowMs);
    bool dragonScriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs);
    // parity scripts: the Scourge Invasion, stages 1-5 (offline_scourge.cpp; HardcodedEvents::ScourgeInvasionEvent
    // + scripts/world/scourge_invasion.cpp): the six attacked zones in rotation for a level 60 character, their
    // Necropolises and Necrotic Shard camps, the Cultist Engineers / Shadow of Doom at a damaged shard, the
    // Stormwind / Undercity Pallid Horror attacks, the Argent Dawn emissaries / victory-tier champions
    // (HandleDefendedZones: events 96/97/98+99 at 50/100/150 victories) and the event 81 instance bosses
    // (dismissed at 150 victories with the rest). The event quests are a later stage
    // (docs/PARITY_REMAINING.md item 10).
    struct ScourgeCamp {
        int zone = -1, necro = -1;                       // indices into scourgeZones_ / its necropolises
        int circle = -1, relay = -1, proxy = -1;         // indices into data_->scourgeSpawns
        std::vector<int> finders, doodads;               // spawn indices
        bool materialized = false;
        uint64_t shardGuid = 0, relayGuid = 0, proxyGuid = 0, circleGuid = 0;
        std::vector<uint64_t> doodadGuids;
        std::vector<uint32_t> finderReadyMs;             // per finder: when it may spawn a minion again
        struct Pending { uint32_t atMs = 0; int finder = -1; uint32_t entry = 0; };
        std::vector<Pending> pending;                    // minions on their way (the spawner NPC's 2 s)
        std::unordered_map<uint64_t, int> minions;       // minion guid -> finder index
        uint32_t nextSpawnMs = 0, communiqueMs = 0;
        int32_t shardHp = -1;                            // session only (-1: full / not seen yet)
        // stage 2: the Cultist Engineers at a damaged shard and their Shadow of Doom
        std::vector<uint64_t> cultistGuids, shieldGuids;
        uint64_t shadowGuid = 0;
        bool cultistsUp = false;
        uint32_t buttressMs = 0, channelMs = 0;          // the hourly refill/re-summon, the channel start
        uint32_t shadowAttackMs = 0, shadowMindflayMs = 0, shadowFearMs = 0;
    };
    struct ScourgeNecro {
        int zone = -1, go = -1, npc = -1, health = -1;   // spawn indices
        bool materialized = false;
        uint64_t goGuid = 0, npcGuid = 0, healthGuid = 0;
        uint32_t communiqueMs = 0;
    };
    struct ScourgeZone {
        bool active = false, announced = false;
        uint64_t mouthGuid = 0;
        uint32_t yellAtMs = 0;
        std::vector<ScourgeNecro> necros;
        std::vector<ScourgeCamp> camps;
    };
    ScourgeZone scourgeZones_[6];
    // stage 3: a city attack (0 Undercity, 1 Stormwind - upstream's attackPoints order)
    struct ScourgeCity {
        uint64_t pallidGuid = 0;
        std::vector<uint64_t> flameshockers;
        std::unordered_map<uint64_t, uint32_t> flameTouchMs, flameDespawnMs;
        uint32_t yellMs = 0, guardMs = 0, summonMs = 0, guardScanMs = 0;
    };
    ScourgeCity scourgeCities_[2];
    // stage 5: the instance bosses of event 81 (Sever, Lady Falther'ess, Revanchion, Lord Blackwood,
    // Balzaphon; Scorn's spawn row has no creature in the dump, upstream's hole too)
    struct ScourgeBoss {
        int spawn = -1;                                 // index into data_->scourgeSpawns (event 81)
        uint64_t guid = 0;
    };
    ScourgeBoss scourgeBosses_[5];
    bool scourgeBossUp(uint32_t entry) const {
        for (const ScourgeBoss& b : scourgeBosses_)
            if (b.guid && data_ && b.spawn >= 0 && data_->scourgeSpawns[(size_t)b.spawn].entry == entry) return true;
        return false;
    }
    // stage 4: the Argent Dawn spawns materialized near the player (spawn index into scourgeSpawns -> guid;
    // events 17 emissaries, 96/97/98 champions by victories, 99 quartermasters + banners once done)
    std::unordered_map<int, uint64_t> scourgeArgent_;
    bool scourgeBuilt_ = false;
    uint32_t scourgeNextCheckMs_ = 0, scourgeNextMatMs_ = 0;
    void scourgeBuild();                                 // group SCIN spawns into zones / necropolises / camps
    void scourgeCheck(uint32_t nowMs, int64_t unixNow);  // HardcodedEvents::Update (20 s), level 60 only
    void tickScourge(uint32_t nowMs);
    bool scourgeZoneActive(int zone) const { return zone >= 0 && zone < 6 && scourgeZones_[zone].active; }
    uint32_t scourgeRemaining(int zone) const;
    uint32_t scourgeVictories() const;
    // stage 4: HandleDefendedZones' tier (0 under 50 victories, else the game event 96 / 97 / 98 that stands;
    // 99 joins 98 at 150) and UpdateWorldState's counts (2219 battles won, 2279-2284 necropolises remaining)
    int scourgeArgentTier() const;
    uint32_t scourgeWorldState(uint32_t id) const;
    uint32_t scourgeBattlesWonText();   // npc_argent_emissary's random answer (8551 / 8554 / 8555)
    bool scourgeDamageGate(const Entity& src, const Entity& dst) const;   // true: the blow does nothing
    void scourgeRitual(Entity& cultist, Entity* player, uint32_t nowMs);  // gossip script 7166: 8 runes -> Shadow of Doom
    void scourgeDied(Entity& e, uint32_t nowMs);   // a Cultist Engineer / Shadow of Doom / Pallid Horror / Flameshocker died
    bool scourgeCityActive(int city) const { return city >= 0 && city < 2 && scourgeCities_[city].pallidGuid != 0; }
private:
    void scourgeSummonCultists(int zone, int camp, uint32_t nowMs);
    void scourgeClearCultists(ScourgeCamp& c, uint32_t nowMs);            // cultists + their shields go
    void scourgeStartZone(int zone, uint32_t nowMs, int64_t unixNow, bool resumed);
    void scourgeZoneWon(int zone, uint32_t nowMs, int64_t unixNow);
    void scourgeCampDied(int zone, int camp, uint32_t nowMs, int64_t unixNow);
    void scourgeMaterialize(uint32_t nowMs);
    void scourgeCityTick(uint32_t nowMs, int64_t unixNow);   // stage 3: the Pallid Horror city attacks
    void scourgeBossTick(uint32_t nowMs);                // stage 5: the event 81 instance bosses
    void scourgeArgentMaterialize(uint32_t nowMs);           // stage 4: emissaries / champions near the player
    void scourgeDematerializeZone(int zone, uint32_t nowMs);
    void scourgeDespawn(uint64_t guid, uint32_t nowMs);
public:
    // parity scripts: quest NPCs and objects of the open world (offline_mobs.cpp)
    struct MobAux { uint32_t t = 0, t2 = 0, t3 = 0; uint8_t stage = 0; uint64_t g = 0; std::vector<uint64_t> list; };
    std::unordered_map<uint64_t, MobAux> mobs_;
    uint32_t mobsNext_ = 0;
    void mobsQuestAccepted(uint32_t id, Entity* giver, uint32_t nowMs);
    void mobsQuestRewarded(uint32_t id, Entity* ender, uint32_t nowMs);
    bool mobsObject(Entity& go, uint32_t nowMs);
    void mobsSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs);
    void mobsTalked(Entity& e, uint32_t nowMs);
    const char* mobsGossipText(const Entity& e) const;
    bool mobsGossipSelect(Entity& e, uint32_t nowMs);
    bool mobsEvent(uint32_t eventId, Entity& source, Entity* target, uint32_t nowMs);
    void mobsDied(Entity& e, uint32_t nowMs);
    void foulwealdGo(Entity& f, uint64_t mound, uint32_t nowMs);
    void tickMobs(uint32_t nowMs);
    void tickRug(Entity& rug, MobAux& a, uint32_t nowMs);
    void tickMound(Entity& mound, MobAux& a, uint32_t nowMs);
    void tickFoulweald(Entity& e, uint32_t nowMs);
    Entity* nearestGo(uint32_t entry, float x, float y, float r);
    bool mobsEplScriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs);   // offline_mobs_epl.cpp
    bool mobsEplObject(Entity& go, uint32_t nowMs);
    void mobsEplDied(Entity& e, uint32_t nowMs);
    void tickMobsEpl(uint32_t nowMs);
    bool mobsMiscObject(Entity& go, uint32_t nowMs);                                                 // offline_mobs_misc.cpp
    bool mobsUseBlocked(const Entity& go) const;
    bool mobsScriptUse(Entity& go, uint32_t nowMs);   // GameObjectAI::OnUse answering true (Suppression Device, Herod's lever)
    bool mobsTrapBlocked(const Entity& trap, const Entity& who) const;
    void mobsMiscSpellHit(Entity& target, uint32_t spell, uint32_t nowMs);
    void tickMobsMisc(uint32_t nowMs);
    // Silithus Field Duty (offline_mobs_silithus.cpp): Geologist Larksbane's crystal talk, Krug Skullsplit's papers event
    struct SilAux { uint8_t stage = 0, n = 0; uint32_t t = 0, t2 = 0, t3 = 0, t4 = 0, last = 0; bool speech = false, grunt = false, reached = false, gossipPage2 = false;
                    uint64_t shai = 0, merok = 0, hk = 0; std::vector<uint64_t> list; };
    std::unordered_map<uint64_t, SilAux> sil_;
    std::vector<std::pair<uint64_t, uint64_t>> scriptFoes_;   // two creatures a script sets on each other (the pack's hostility only knows creature vs player): Hunter-Killer vs Krug
    void silQuestRewarded(uint32_t id, Entity* ender, uint32_t nowMs);
    const char* silGossipText(const Entity& e) const;
    bool silGossipSelect(Entity& e, uint32_t nowMs);
    void silDied(Entity& e, uint32_t nowMs);
    void tickMobsSilithus(uint32_t nowMs);
    void silLarksbane(Entity& e, SilAux& a, uint32_t nowMs);
    void silKrug(Entity& e, SilAux& a, uint32_t nowMs);
    void silKrugStart(Entity& e, SilAux& a, uint32_t nowMs);
    void silKrugReset(Entity& e, SilAux& a, uint32_t nowMs);
    void silHunterKiller(Entity& e, SilAux& a, uint32_t nowMs);
    void silHealer(Entity& e, SilAux& a, uint32_t spell, uint32_t nowMs);
    void tickMobPets(uint32_t nowMs);   // offline_mobs_pets.cpp: the engineering toys and novelty pets
    // offline_mobs_wild.cpp: Nagmara and Rocknot's walk, the Mission: Possible mobs
    struct NagmaraEvent {
        uint8_t phase = 0;            // npc_mistress_nagmaraAI::m_uiPhase
        bool walking = false, done = false, arrived = false;   // Rocknot's second walk; TYPE_NAGMARA == DONE
        bool doorRestored = false;   // a restored DONE has re-opened the bar door this entry
        uint64_t nagmara = 0, rocknot = 0;
        uint32_t timerAt = 0, walkAt = 0;
        int walkIdx = -1;
    } nagmara_;
    void nagmaraStart(Entity& nag, uint32_t nowMs);
    void tickNagmara(uint32_t nowMs);
    // offline_mobs_wild.cpp: Maws (mob_maws, Azshara) - his patrol ronde, Rampage / Frenzy /
    // Dark Water timers, the under-20 % phase and the 30 s no-damage leave-combat reset
    struct MawsAux {
        bool init = false, inCombat = false, phaseTwo = false;
        int lastWp = 2;               // LastWayPoint (the constructor's 2)
        int32_t lastHp = 0;           // DamageTaken, seen as a health drop between ticks
        uint32_t rampageAt = 0, rampageMax = 120000, frenzyAt = 0, frenzyMax = 25000;
        uint32_t darkWaterAt = 0, leaveAt = 0, outSince = 0;   // timers only tick in combat upstream
    };
    std::unordered_map<uint64_t, MawsAux> maws_;
    void tickMaws(uint32_t nowMs);
    void mawsDied(Entity& e, uint32_t nowMs);
    // Rocknot's barrel walk, Phalanx and the bar patrol (same file; instance types 2 / 31 / 34)
    struct BarEvent {
        uint8_t ale = 0; uint64_t rocknot = 0; uint32_t emoteAt = 0;
        bool walking = false, arrived = false; int walkIdx = -1; uint32_t walkAt = 0;
        uint32_t breakKegAt = 0, doorAt = 0, reactAt = 0;
        uint64_t phalanx = 0; bool phalanxActive = false; uint8_t phalanxMove = 0;
        uint32_t thunderAt = 0, volleyAt = 0, blowAt = 0;
        uint32_t patrolAt = 0, patrolYellAt = 0; uint8_t patrolStage = 0; uint64_t patrolOfficer = 0;
    } bar_;
    void tickRocknotBar(uint32_t nowMs);
    void phalanxActivate(Entity& ph, uint32_t nowMs);
    void pluggerDiedBar(uint32_t nowMs);
    const char* mobsWildGossipText(const Entity& e) const;
    bool mobsWildGossipSelect(Entity& e, uint32_t nowMs);
    void mobsWildQuestRewarded(uint32_t id, Entity* ender, uint32_t nowMs);
    void mobsWildSpellHit(Entity& target, uint32_t spell, uint32_t nowMs);
    void tickMobsWild(uint32_t nowMs);
    bool mobsScriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs);
    void jubjubTo(Entity& j, Entity& mug, uint32_t nowMs);
    // parity scripts: Lazy Peons, Mushgog, the Jinxed Hoodoo Pile (offline_world_scripts.cpp)
    struct WorldScriptAux {
        uint8_t stage = 0;
        uint32_t t = 0, t2 = 0, t3 = 0, t4 = 0;   // deadlines (the peon's one, Mushgog's four timers)
        uint64_t g = 0;                          // the player who woke the peon / the pile charmed
        bool flag = false, flag2 = false;        // Mushgog: enraged, announced
        float x = 0, y = 0;                      // the peon's walk destination
    };
    std::unordered_map<uint64_t, WorldScriptAux> worldScripts_;
    uint32_t worldScriptsNext_ = 0;
    void tickWorldScripts(uint32_t nowMs);
    void worldScriptsSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs);
    void worldScriptsDied(Entity& e, uint32_t nowMs);
    void kindalBegin(Entity& kindal, uint32_t nowMs);
    void kindalCleanup(uint32_t nowMs);   // the follow ended without the sprites finishing: they settle
    void tickKindal(uint32_t nowMs);
    struct GrenkaEvent { bool active = false, fled = false; uint64_t grenka = 0, player = 0; uint32_t nextMs = 0; int wave = 0; std::vector<uint64_t> harpies; } grenka_;
    struct GhostMagnet {
        uint64_t go = 0; uint32_t untilMs = 0, nextMs = 0; int left = 0;
        struct Spectre { uint64_t guid = 0; uint32_t curseAt = 0; };
        std::vector<Spectre> spectres;
        std::vector<uint32_t> replaceAt;   // a dead spectre's replacement, 20 s after its death (corpseTimer)
    };
    std::vector<GhostMagnet> magnets_;
    // batch L: a /emote at a creature (CreatureEventAI::ReceiveEmote: EVENT_T_RECEIVE_EMOTE, param1 the text emote,
    // param2 a condition on the player)
    void receiveEmote(Entity& who, uint32_t textEmote, uint64_t target, uint32_t nowMs);
    uint32_t heardEmote_ = 0, movedPoint_ = 0;
    std::unordered_map<uint64_t, uint32_t> chickenResetAt_;   // npc_chicken_cluck: when an opened chicken resets
    struct GdrState { uint64_t target = 0; int32_t dmg = 0; };
    std::unordered_set<uint32_t> forcedSpawns_;   // disabled spawns a script loaded (LOAD_CREATURE_SPAWN), by spawn index
    std::unordered_map<uint64_t, GdrState> gdr_;   // Gnomish Death Ray (GDRPeriodicDamageScript): the target, the damage the ray took from its user
    void chickenEmote(Entity& c, Entity& who, uint32_t textEmote, uint32_t nowMs);
    void tickChicken(Entity& c, uint32_t nowMs);
    void loadEquipment(Entity& e, uint32_t equipmentId);   // Creature::LoadEquipment (force): 0 takes the weapons away
    // Unit::CanDetectStealthOf (creature detector, player / companion target): alert set when within 5 yd past the detection range
    bool canDetectStealth(const Entity& det, const Entity& tgt, bool* alert, uint32_t nowMs) const;
    bool stealthHidden(Entity& det, Entity& tgt, uint32_t nowMs);   // a stealthed tgt det can't see; may raise STEALTH_ALERT
    void loadDefaultEquipment(Entity& e, int spawnIndex);
    // creature groups at run time (vMaNGOS CreatureGroup): creature_groups by spawn guid, plus JOIN / LEAVE_CREATURE_GROUP (78 / 79)
    struct GroupLink { uint64_t leader = 0; float dist = 0, angle = 0; uint32_t flags = 0; };
    std::unordered_map<uint64_t, GroupLink> groupJoined_;   // a creature that joined a group by script -> its leader
    std::unordered_set<uint64_t> groupLeft_;                 // creatures out of their creature_groups group (left, or its leader left)
    std::unordered_map<uint64_t, uint64_t> groupTempLeader_;   // N7: original leader guid -> temporary leader (CreatureGroup leader succession)
    Entity* spawnEntity(uint32_t spawnGuid);                 // the live creature of a database spawn guid
    uint64_t groupLeaderOf(const Entity& e, GroupLink* link = nullptr);   // the leader's guid (e's own if it leads), 0: no group
    std::vector<Entity*> groupMembersOf(const Entity& e);    // every live creature of e's group, e included (empty: no group)
    void joinCreatureGroup(Entity& e, Entity& leader, float dist, float angle, uint32_t options);
    void leaveCreatureGroup(Entity& e);
    void setVirtualItem(Entity& e, int slot, uint32_t item);  // Creature::SetVirtualItem (0: none)
    void sendVirtualItems(Entity& e);
    uint32_t itemToConsume_ = 0;   // batch M: an item whose cast is still running (used up when it finishes)
    int itemChargeAt_ = -2;        // I5: where that item sits (-1: none pending, 0.. bag index, 100+slot worn)
    // batch K: Spell::EffectSendTaxi -> Player::ActivateTaxiPathTo(path id, spell, nocheck): that TaxiPath,
    // charged its TaxiPath cost and refused in combat / too far from its start node / short of money
    // (an older taxi.txt without path ids knows neither end nor cost: free, from wherever cast)
    uint8_t activateTaxiPath(uint32_t pathId, uint32_t nowMs);
    // batch K: logging out in the air (vMaNGOS SaveTaxiDestinationsToString / ContinueTaxiFlight): the route left, and
    // the flight taken up again from the nearest point of it (its current leg already paid)
    std::vector<uint32_t> flightRoute() const;
    bool resumeFlight(const std::vector<uint32_t>& route, uint32_t nowMs);
    bool resumingFlight_ = false;
    uint32_t flightPathId_ = 0;
    void trimFlightToPlayer();
    void setIndoorState(bool indoor) { indoorState_ = indoor ? 1 : 0; }
    int indoorState() const { return indoorState_; }   // -1 unknown, 0 outdoors, 1 indoors
    bool inFlight() const { return flightActive_; }
    const std::vector<Vec3f>& flightPath() const { return flightPts_; }
    uint32_t flightMountDisplay() const { return flightMount_; }
    uint32_t flightEndNode() const { return flightEndNode_; }
    void flightPoint(uint32_t nowMs, float* x, float* y, float* z, float* o) const;
    void teleportPlayer(float x, float y, float z, float o);   // same continent: the companions come along, fights end
    bool isCompanion(uint64_t guid) const;
    uint32_t flightDurationMs() const { return flightDurMs_; }
    // a teleport a spell asked for (the server sends it: same map, or another continent)
    struct Teleport { uint32_t map = 0; float x = 0, y = 0, z = 0, o = 0; bool pending = false; };
    // Emergency home (/unstuck home): the bind point, at once - no cooldown (the spell's own timer is not checked here).
    bool homeTeleport() {
        if (!bind.set) return false;
        teleport_ = {bind.map, bind.x, bind.y, bind.z, 0.0f, true};
        return true;
    }
    bool takeTeleport(Teleport* out) { if (!teleport_.pending) return false; *out = teleport_; teleport_.pending = false; return true; }
    void changeMap(uint32_t map, float x, float y, float z, float o, uint32_t nowMs);   // everything of the old continent goes
    uint32_t mountDisplay() const;                         // the player's mount (SPELL_AURA_MOUNTED), 0 = none
    uint32_t mountDisplayOf(const Entity& e) const;        // any unit's mount display from its SPELL_AURA_MOUNTED aura, 0 = none
    bool entityMounted(const Entity& e) const { return mountDisplayOf(e) != 0; }
    static uint32_t racialMountSpell(uint8_t race);        // the race's basic mount spell, 0 = none known
    void syncCompanionMount(Entity& bot, uint32_t nowMs);  // #145: companions ride their racial mount while the player rides
    // Companion contextual emotes (offline_companion_emotes.cpp): mirror the player's
    // sit/sleep/dance/wave/bow/salute/kneel, cheer a level-up, cry after a battle a fellow
    // companion died in, roar occasionally after battle. One-shot animations ride
    // SimEvent::Emote, voices/text SimEvent::TextEmote, states standState/emoteState.
    void companionPlayerTextEmote(uint32_t textEmote, uint32_t nowMs);
    void companionPlayerStandState(uint8_t state, uint32_t nowMs);
    void companionPlayerLeveled(uint32_t nowMs);
    void tickCompanionEmotes(uint32_t nowMs);
    bool companionCanEmote(const Entity& bot) const;
    bool companionMirroringStand() const { return compEmote_.mirrorStand != 0; }
    bool companionMirroringDance() const { return compEmote_.mirrorDance; }
    void scheduleCompanionEmote(Entity& bot, uint32_t nowMs, uint32_t anim, uint32_t text, uint8_t stand = 0xFF, uint32_t loop = 0xFFFFFFFFu);
    void companionEmoteAll(uint32_t nowMs, uint32_t anim, uint32_t text, uint8_t stand = 0xFF, uint32_t loop = 0xFFFFFFFFu);
    // Test hooks: force the post-battle roar roll, count scheduled companion emotes.
    void setCompanionRoarChanceForTest(int pct) { compEmote_.roarChancePct = pct; }
    int companionEmotesPendingForTest() const { return (int)compEmote_.pending.size(); }
    // ---- WoWVita step 7 (offline_reputation.cpp): vMaNGOS ReputationMgr
    struct RepState { int32_t standing = 0; uint8_t flags = 0; bool known = false; };   // standing: on top of the base
    std::array<RepState, kRepListMax> rep{};
    std::vector<uint8_t> repChanged;                       // reputation list ids the client has to hear about
    std::vector<uint8_t> repNowVisible;
    void initReputation();                                 // ReputationMgr::Initialize (a new character)
    int32_t reputationOf(uint32_t factionId) const;        // base + standing
    int32_t baseReputation(const FactionEntryInfo& f) const;
    static uint8_t repRankOf(int32_t standing);            // ReputationToRank: 0 hated .. 7 exalted
    uint8_t repRank(uint32_t factionId) const { return repRankOf(reputationOf(factionId)); }
    int repReaction(const Entity& unit) const;             // its faction's rank for the player (-1: no reputation)
    // SPELL_AURA_FORCE_REACTION (139) + the Corrupted Ashbringer script: faction id -> forced rank,
    // derived from the player's auras (misc value = faction, amount = rank; the Ashbringer's script
    // entry, Scarlet Crusade 56 at rank 7, is laid over its own aura's Argent Dawn entry last)
    std::map<uint32_t, uint32_t> forcedReactions() const;
    void forcedReactionTick(uint32_t nowMs);                // forced list changed: StopAttackFaction + tell the client
    std::map<uint32_t, uint32_t> forcedReactionsSent_;      // the list the client was last told (poll: equip auras have no apply hook)
    bool repAtWar(const Entity& unit) const;               // the player has At War ticked for its faction (FACTION_FLAG_AT_WAR)
    bool modifyReputation(uint32_t factionId, int32_t delta, bool noSpillover = false);
    void rewardKillReputation(const Entity& victim);
    void rewardQuestReputation(uint32_t questId, uint16_t questLevel);
    float repPriceMod(const Entity& npc) const;
    int32_t reputationGain(bool kill, int32_t value, uint32_t faction, float levelRate);   // Player::CalculateReputationGain            // Player::GetReputationPriceDiscount (honored: -10 %)
    bool repAllowsItem(uint32_t item) const;               // required_reputation_faction / rank
    bool honorAllowsItem(uint32_t item) const;             // required_honor_rank (no honor ranks offline: rank 0)
    uint16_t proficiencySkillOf(uint32_t cls, uint32_t sub) const;   // ItemPrototype::GetProficiencySkill (+ fist override)
    bool repAllowsQuest(uint32_t questId) const;           // RequiredMin / MaxRep
    // ---- WoWVita step 6 (offline_creature_ai.cpp): vMaNGOS CreatureAI / CreatureEventAI, movement, assistance
    void tickCreatureAI(Entity& e, uint32_t nowMs);
    UnitSpellState* spellStateIfMutable(const Entity& e) { auto it = spellState_.find(e.guid); return it == spellState_.end() ? nullptr : &it->second; }
    void engineCastTick(Entity& e, uint32_t nowMs);   // a unit's cast / channel / ground areas (the player's and creatures')
    // b cannot be fought by a: evading, or Unit::IsTargetableBy's harmful flags - SPAWNING (0x2),
    // NOT_ATTACKABLE_1 (0x80), NON_ATTACKABLE_2 (0x10000, SPELL_AURA_MOD_UNATTACKABLE), TAXI_FLIGHT
    // (0x100000), NOT_SELECTABLE, IMMUNE_TO_PLAYER / IMMUNE_TO_NPC
    bool unitImmune(const Entity& a, const Entity& b) const {
        if (b.objType != 3) return false;
        if (b.aiState == 3 && brains_.count(b.guid) && brains_.at(b.guid).evading) return true;
        if (brains_.count(b.guid) && brains_.at(b.guid).unreachableMs > 3000) return true;   // N6: IsEvadeBecauseTargetNotReachable - IsInEvadeMode, untargetable
        if (b.unitFlags & (0x2u | 0x80u | 0x10000u | 0x100000u | 0x02000000u)) return true;
        if ((a.self || a.bot) && (b.unitFlags & 0x100u)) return true;
        if (a.objType == 3 && (b.unitFlags & 0x200u)) return true;
        return false;
    }
    const Entity* spellModOwner(const Entity& e) const;
    float takenFlatBonus(const Entity& t, uint8_t school, float coef, float dmg) const;
    static bool spellIsPositive(const SpellInfo& s);   // (the engine's isPositiveSpell)
    bool spellIsPositiveVm(const SpellInfo& s) const;   // (vMaNGOS IsPositiveSpell: what the proc code decides by)
    void aiJustDied(Entity& e, Entity* killer, uint32_t nowMs);
    void aiKilledUnit(Entity& killer, Entity& victim, uint32_t nowMs);
    void aiSpellHit(Entity& target, Entity& caster, const SpellInfo& s, uint32_t nowMs);
    void aiForget(uint64_t guid) { brains_.erase(guid); }
    float attackDistance(const Entity& c, const Entity& t) const;     // Creature::GetAttackDistance
    bool factionFriendly(uint32_t a, uint32_t b) const;
    bool isEnemyOf(const Entity& caster, const Entity& o) const;      // (the spell engine's area targets for any caster)
    bool isFriendOf(const Entity& caster, const Entity& o) const;
    bool isFriendlyTo(const Entity& caster, const Entity& o) const;   // Unit::IsFriendlyTo (GetReactionTo >= REP_FRIENDLY)
    bool isNotHostileTo(const Entity& src, const Entity& o) const;     // remainders 12 (N8): !Unit::IsHostileTo
    bool friendlySearchCandidate(const Entity& src, const Entity& o) const;   // IsFriendlyTo, player/companions included
    Entity* summonCreature(uint32_t entry, float x, float y, float z, float o, uint32_t despawnAfterMs, uint32_t nowMs);
    void tickTempSummon(Entity& e, uint32_t nowMs);   // TemporarySummon::Update (despawn types)
    uint8_t aiPhase(uint64_t guid) const { auto it = brains_.find(guid); return it == brains_.end() ? 0 : it->second.phase; }
    bool aiInCombat(uint64_t guid) const { auto it = brains_.find(guid); return it != brains_.end() && it->second.inCombat; }
    bool aiEvading(uint64_t guid) const { auto it = brains_.find(guid); return it != brains_.end() && it->second.evading; }
    bool aiUnreachableEvade(uint64_t guid) const { auto it = brains_.find(guid); return it != brains_.end() && it->second.unreachableMs > 3000; }   // N6
    bool aiFleeing(uint64_t guid, uint32_t nowMs) const { auto it = brains_.find(guid); return it != brains_.end() && it->second.fleeUntilMs > nowMs; }
    // ---- WoWVita step 7: dungeons, graveyards, exploration
    uint32_t instanceResets_ = 0;                          // (tests: how many dungeons started over)
    const SafeLoc* closestGraveyard(uint32_t map, float x, float y, uint32_t zone) const;   // ObjectMgr::GetClosestGraveYard
    void exploreTrigger(uint32_t trigger);
    // ---- WoWVita: durability (offline_durability.cpp)
    uint32_t maxDurability(uint32_t entry) const;
    bool slotBroken(int slot) const;                       // a worn item at 0 durability: its stats are off
    bool slotBrokenFor(const CharacterProfile& p, int slot) const;   // parity audit I2: companions' broken gear too
    uint32_t slotDurability(int slot) const;               // (what the client is shown; full when the switch is off)
    uint32_t bagDurability(int index) const;
    void durabilityLossAll(double percent, bool inventory);
    void durabilityPointLoss(int slot, int points);
    void durabilityPointsLossAll(int points, bool inventory);   // Player::DurabilityPointsLossAll
    void durabilityLossSlot(int slot, double percent);          // Player::DurabilityLoss on one item
    void durabilityCombatRoll(Entity& src, Entity& dst);   // Unit::DealDamage: 0.5 % a hit taken / done
    uint32_t repairCost(uint32_t entry, uint32_t lost) const;
    uint32_t repairItem(bool equipped, int index, float discount, bool pay);   // -> the cost (0 also when nothing)
    uint32_t repairAll(float discount);
    bool repairCompanions(int slot, float discount, uint32_t& cost);
    uint32_t companionRepairCost(int slot, float discount) const; // -1: all active companions
    bool durabilityDirty_ = false;                         // the server re-sends the items' durability
    bool durabilityDeathMsg_ = false;                      // SMSG_DURABILITY_DAMAGE_DEATH                 // AreaTrigger: the quests it explores
    bool questNeedsExplore(uint32_t quest) const;
    float applySpellModForTest(const Entity& c, const SpellInfo& s, uint32_t op, float base) { return applySpellMod(c, s, op, base); }
    // ---- WoWVita: world objects (offline_objects.cpp)
    enum GoUse : uint8_t { GoNothing = 0, GoLoot, GoQuestGiver, GoQuestCredit, GoToggled, GoNeedsHerbalism, GoNeedsMining,
                           GoNeedsQuest, GoTooFar, GoGone };
    GoUse useGameObject(Entity& go, uint32_t nowMs);
    bool goUseRequirementMet(const Entity& go);   // GameObject::IsUseRequirementMet (GORQ)
    int pickGoPoolMember(const std::vector<uint32_t>& candidates, uint32_t pool, Rng& r) const;   // PoolGroup::RollOne
    uint32_t goRespawnDelayMs(uint32_t spawnIdx);   // GameObjectData::GetRandomRespawnTime (min..max, GPL2)
    void scriptUseObject(Entity& go, Entity& user, uint32_t nowMs);   // N9 remainders 17: ACTIVATE_OBJECT (GameObject::Use)
    void gameObjectLooted(Entity& go, uint32_t nowMs);          // the loot window closed: an empty chest goes
    uint32_t goDynFlags(const Entity& go) const;                 // 1 = the player may use it for a quest now
    Entity* gameObject(uint64_t guid);
    const Entity* gameObjectAt(int i) const { return i >= 0 && i < kMaxGameObjects && goPool_[i].used ? &goPool_[i] : nullptr; }
    Entity* gameObjectAt(int i) { return i >= 0 && i < kMaxGameObjects && goPool_[i].used ? &goPool_[i] : nullptr; }
    void questUseObject(const Entity& go);   // Q2: one credit per object spawn per objective, until it resets
    std::vector<uint32_t> questsOfferedByObject(uint32_t goEntry) const;
    // Issue #28 item 4: the Darkmoon Faire fortune chests (Deadmines 180024, Wailing Caverns 180055) stay hidden until
    // "Your Fortune Awaits You..." is complete (vMaNGOS at_dmf_chest_dm / at_dmf_chest_wc: SetVisible on the quest's COMPLETE)
    static uint32_t fortuneChestQuest(uint32_t goEntry) { return goEntry == 180024 ? 7938u : goEntry == 180055 ? 7944u : 0u; }
    bool fortuneChestHidden(uint32_t goEntry) const { const uint32_t q = fortuneChestQuest(goEntry); return q && !questComplete(q); }
    std::vector<uint32_t> questsEndedByObject(uint32_t goEntry) const;
    const std::vector<uint32_t>& questsDone() const { return questsDone_; }
    void setQuestState(const std::vector<QuestLogEntry>& log, const std::vector<uint32_t>& done);

    Rng& rng() { return rng_; }
    uint32_t seed() const { return seed_; }

    // WoWVita: creatures exist only around the player (a whole continent does not fit the pool). Called by step();
    // 'initial' (from reset) spawns without Appear events - the login packets create those units.
    void updateActivation(uint32_t nowMs, bool initial);
    int activeCreatures() const;
    // WoWVita: the holidays (offline_events.cpp). The session sets the events running now (from the console's clock); a spawn of an
    // event is there only while it runs (a negative one only while it does not), its quests are offered only then, and its
    // creature changes (game_event_creature_data) are on the creatures while it runs.
    void setActiveGameEvents(const std::vector<uint16_t>& calendar, uint32_t nowMs);   // the calendar's (+ those a script started)
    void presetGameEvents(std::vector<uint16_t> calendar);   // (before reset, at login: the first pass spawns them)
    void startScriptedEvent(uint16_t id, uint32_t nowMs);   // GameEventMgr::StartEvent from a script (Minions of Omen)
    void stopScriptedEvent(uint16_t id, uint32_t nowMs);
    const std::vector<uint16_t>& activeGameEventIds() const { return activeEvents_; }
    bool gameEventActive(uint16_t id) const { return std::binary_search(activeEvents_.begin(), activeEvents_.end(), id); }
    bool holidayActive(uint16_t holidayId) const;          // CONDITION_ACTIVE_HOLIDAY (HolidayIds)
    bool eventGateOpen(int16_t ev) const { return ev == 0 || (ev > 0 ? gameEventActive((uint16_t)ev) : !gameEventActive((uint16_t)-ev)); }
    bool spawnEventOpen(uint32_t spawnIdx) const;
    bool goSpawnEventOpen(uint32_t goIdx) const;
    bool questEventOpen(uint32_t quest) const;
    void updateCreatureEntry(Entity& e, uint32_t entry);   // Creature::UpdateEntry (script UPDATE_ENTRY, holiday changes)
    // the Lunar Festival's fireworks (npc_pats_firework_guy): a rocket / cluster summoned by SUMMON_WILD bursts at once and gives
    // its launcher the firework / cluster credit (Lunar Fireworks). false: `entry` is no firework.
    bool launchFirework(Entity& caster, uint32_t entry, const Entity* at, uint32_t nowMs);

private:
    std::vector<uint16_t> activeEvents_;                   // ascending: the calendar's and the scripts'
    std::vector<uint16_t> calendarEvents_, scriptedEvents_;
    void applyActiveEvents(std::vector<uint16_t> on, uint32_t nowMs);
    // boss_omen: fireworks at his launcher in Moonglade (3: the Minions of Omen, 20: Omen himself, 15 minutes after his last death)
    struct OmenState { uint8_t fireworks = 0; int64_t nextRespawnUnix = 0; bool alive = false, deathDone = false; uint64_t guid = 0; } omen_;
    void omenFireworkLaunch(Entity& summoner, uint32_t nowMs);
    void tickOmen(uint32_t nowMs);
    const GameEventCreatureChange* eventChangeFor(uint32_t spawnIdx) const;   // the change of a running event, if any
    void applyEventChange(Entity& e, uint32_t spawnIdx, const GameEventCreatureChange* now, const GameEventCreatureChange* before, uint32_t nowMs);
    void spawnCreature(const Spawn& s, uint32_t nowMs, int index);
    bool initCreatureLevelStats(Entity& e, const CreatureTemplate& t);   // parity audit N4: SelectLevel + InitStatsForLevel
    int32_t rollMeleeDamage(const Entity& a);   // frand(dmgMin, dmgMax) stochastically rounded (rand_dither)
    void buildSpawnCells();
    bool loadCreatureSpawn(uint32_t dbGuid, bool withGroup, uint32_t nowMs);
    // Map grid residency (vMaNGOS GridStates: ACTIVE -> IDLE -> REMOVAL with GridCleanUpDelay): which
    // 533.333 yd map grids are loaded, so LOAD_CREATURE_SPAWN (91) can reach a spawn in one and a creature
    // it loaded stays until its grid's unload timer runs out, not until the player steps away.
    struct GridResidency { uint8_t state = 0; uint32_t nextCheckMs = 0; };   // state: 1 active (the player's grid), 2 removal (timer running)
    std::unordered_map<int64_t, GridResidency> gridResidency_;
    void updateGridResidency(uint32_t nowMs);
    bool gridResidentAt(float x, float y) const;
    std::unordered_map<int64_t, std::vector<uint32_t>> spawnCells_;   // 64-yard cells -> spawn indexes
    std::vector<uint32_t> spawnRespawnAt_;   // per spawn: the time a creature that vanished dead may come back
    std::vector<uint8_t> spawnActive_;       // per spawn: has an entity in the pool now
    const WorldData* cellsFor_ = nullptr;
    size_t cellsSpawnCount_ = 0;
    uint32_t cellsMap_ = 0xFFFFFFFF, goCellsMap_ = 0xFFFFFFFF;   // WoWVita: the continent the cells were built for
    uint32_t nextActivationMs_ = 0;
    float lastActX_ = 0, lastActY_ = 0;   // where the last activation pass saw the player (a jump is a teleport: no spreading)
    // WoWVita step 2: the spell engine
    std::unordered_map<uint64_t, UnitSpellState> spellState_;
    std::vector<uint32_t> spellBook_;             // the player's
    std::array<std::vector<uint32_t>, kMaxGroup> botBook_{};   // WoWVita step 8: each companion's
    std::array<uint32_t, kMaxGroup> givenMask_{};               // equipment slots holding an item the player gave
    struct BotRes { uint32_t spell = 0, endMs = 0; uint64_t target = 0; };
    std::array<BotRes, kMaxGroup> botRes_{};
    std::array<uint32_t, kMaxGroup> botNextShot_{};
    std::array<std::unordered_map<std::string, uint32_t>, kMaxGroup> botBest_{};   // spell name -> its highest rank
    void engineTick(Entity& e, uint32_t nowMs);   // casts, channels, auras, areas, regen (offline_spells.cpp)
    // step 3
    std::unordered_map<uint16_t, SkillValue> skills_;
    void grantSkillsOf(uint32_t spell);
    void combatSkillGain(Entity& player, const Entity& foe, bool defence);
    enum MeleeOutcome : uint8_t { MeleeMiss, MeleeDodge, MeleeParry, MeleeGlancing, MeleeBlock, MeleeCrit, MeleeCrushing,
                                  MeleeNormal, MeleeResist };   // resist last: tests index counts by outcome
    MeleeOutcome rollMelee(const Entity& a, const Entity& b, const SpellInfo* s, float* glanceMult);
    // a melee hit from start to end: the roll, damage (crit / glancing / block / crushing), skill gains, procs
    MeleeOutcome meleeHit(Entity& a, Entity& b, int32_t damage, const SpellInfo* s, uint8_t school, uint32_t nowMs);
    uint32_t blockValueOf(const Entity& e) const;
    // vMaNGOS Player::ApplySpellMod: base + flat, then * (1 + pct / 100); consume: drop a charge of the auras used
    float applySpellMod(const Entity& caster, const SpellInfo& s, uint32_t op, float base, bool consume = false);
    // vMaNGOS ProcDamageAndSpell: the auras of 'actor' that proc on this event (procFlags / procEx)
    void procEvent(Entity& actor, Entity* other, uint32_t procFlags, uint32_t procEx, const SpellInfo* procSpell,
                   int32_t amount, uint32_t nowMs);
    int procDepth_ = 0;
    // parity audit F9: a cast made by a proc/periodic-trigger aura (vMaNGOS triggeredByAuraSpell):
    // its stun/root diminishes in the trigger group, not the controlled one. executeSpell snapshots
    // and clears the depth, so a nested SPELL_EFFECT_TRIGGER_SPELL cast (upstream passes no aura)
    // and script casts stay controlled.
    int drAuraTriggerDepth_ = 0;
    bool curDrTriggeredByAura_ = false;
    bool curReflected_ = false;   // parity audit F9: this share reflected onto the caster (isReflected: no friendly exemption)
    // vMaNGOS Spell::DoAllEffectOnTarget -> ProcDamageAndSpell: which (spell, target) pairs already fired their proc event this cast,
    // and the heals done (so a heal / helpful / non-damaging ability fires exactly one event per target)
    int castDepth_ = 0;
    std::vector<std::pair<uint32_t, uint64_t>> procFiredLog_;
    std::vector<std::pair<uint64_t, int32_t>> healLog_;
    int procHand_ = 15;   // the equipment slot of the weapon whose swing is being resolved (15 main hand, 16 off hand): its procs and enchants

    // step 5
    int8_t indoorState_ = -1; // unknown until client geometry is available
    bool flightActive_ = false;
    // step 6: each creature's AI state (vMaNGOS CreatureAI + CreatureEventAI holders)
    struct Brain {
        bool init = false;
        uint32_t unreachableMs = 0, lastChaseMs = 0;   // parity audit N6: Creature::m_targetNotReachableTimer - accumulated chase time with no progress toward the victim
        struct Spell { const AISpellEntry* e = nullptr; uint32_t cooldown = 0; };
        std::vector<Spell> spells;
        uint32_t castingDelay = 0;
        bool combatMovement = true, meleeAttack = true;
        struct Holder { const EventAIEvent* ev = nullptr; uint32_t time = 0; bool enabled = true; };
        std::vector<Holder> events;
        uint8_t phase = 0;
        uint32_t eventUpdate = 500, eventDiff = 0;
        bool inCombat = false, evading = false, calledAssist = false, noCallAssist = false;   // AssistDelayEvent: a joiner does not call its own
        float startX = 0, startY = 0, startZ = 0, startO = 0;
        uint32_t leashExtMs = 0, nextLeashCheck = 0, nextCallHelp = 0;
        uint64_t leashShareGuid = 0;   // N6: assistance helpers share the caller's leash timer (shared_ptr upstream)
        bool combatWithZone = false;   // N6: CSTATE_COMBAT_WITH_ZONE - a 3 s combat pulse to the whole instance group
        float respawnX = 0, respawnY = 0, respawnZ = 0;   // N6: GetRespawnCoord - spawn/home position, not the last patrol node
        bool respawnSet = false;
        uint32_t assistAtMs = 0;
        std::vector<uint64_t> assistList;
        uint64_t assistVictim = 0;
        uint32_t fleeUntilMs = 0;
        bool seekAssist = false, fleePause = false;   // fleePause: MoveSeekAssistanceDistract, standing at the friend
        float fleeX = 0, fleeY = 0;
        uint64_t fleeFrom = 0;   // N7: MOVEMENT fleeing runs from its target, not always the victim
        uint32_t nextIdleMove = 0;
        uint32_t talkPauseUntil = 0;   // 13a: Creature::PauseOutOfCombatMovement (a player talked to it)
        uint32_t nextLookMs = 0;   // no second look at someone behind a wall before this (vMaNGOS AIRelocationNotifyDelay)
        int wanderSteps = 0;   // parity audit N7: RandomMovementGenerator consecutive legs before its 4-10 s pause
        bool idleMoving = false;
        uint8_t scriptMove = 0;   // WoWVita EK dungeons: a script moves it (1: to scriptX/Y, then holds; 2: holding) - no fight meanwhile
        float scriptX = 0, scriptY = 0, scriptZ = 0;
        bool scriptHasZ = false;   // the scripted move also climbs / sinks to scriptZ (a flyer: with scriptFly)
        float idleX = 0, idleY = 0;
        float idleZ = 0; bool idleHasZ = false;   // N9 remainders 17: MOVE_TO's destination height
        float moveSpeed = 0;      // MOVE_TO travel time / movement options (0: the usual run or walk)
        float walkRate = 0;       // remainders 49: SetSpeedRate(MOVE_WALK, rate) - a script's walk pace (0: the template's)
        bool moveOrientSet = false; float moveOrient = 0;   // MOVE_TO's facing on arrival (o > 0)
        int8_t runMode = -1;      // SET_RUN / a summon's set-run flag: -1 unset, 0 walk, 1 run (Unit::SetWalk)
        float chaseDist = 0, chaseAngle = 0;   // MOVEMENT chase: MoveChase's distance / angle (0: melee)
        bool nullAi = false;      // TEMP_SUMMON's null-AI flag: no events, spells or movement of its own
        uint32_t movePoint = 0;   // batch M: MOVE_TO's point id (MOVEMENT_INFORM when reached)
        const std::vector<WaypointNode>* path = nullptr;
        int wp = 0;
        int lastWaypoint = 0;   // CONDITION_LAST_WAYPOINT: the last point reached (WaypointMovementGenerator::m_lastReachedWaypoint; escort point ids where the pack carries them, else the 1-based path index - WPS2 keeps no point ids)
        uint32_t wpWaitUntil = 0;
        uint32_t escortWaitLeftMs = 0;   // Q5: an escortee's waypoint wait left when combat began (preserved over the fight)
        float wpWanderX = 0, wpWanderY = 0, wpWander = 0;   // a point's wander_distance: random moves round it while waiting
        uint32_t invincibleHp = 0;
        uint32_t lastTick = 0;
        bool pathOnce = false;       // batch B: START_WAYPOINTS without repeat, an escort's path
        bool pathRun = false;
        bool despawnAtEnd = false;   // npc_escortAI (no player, no quest): gone when its path ends (the Plains Vision)
        uint32_t escortQuest = 0;
        int8_t defaultMove = -1;   // SET_DEFAULT_MOVEMENT (67): -1 the spawn default, 0 idle, 1 random, 2 waypoint
        float defaultWander = 0, defaultCentreX = 0, defaultCentreY = 0;   // default random: radius and centre
        // N7: MotionMaster is a stack - command 20 pushes a current generator over the default,
        // which resumes when the current expires (evade/home clears to the default, a one-way
        // waypoint path ends). curMove: -1 none (the default runs), 0 idle, 1 random, 2 waypoint.
        // curIsDefault: command 20's clear flag wiped the stack, so the current generator is the
        // bottom and survives an evade. A current waypoint path borrows path/wp; the default's
        // path state waits in saved*.
        int8_t curMove = -1;
        bool curIsDefault = false;
        float curWander = 0, curCentreX = 0, curCentreY = 0;   // current random: radius and centre
        const std::vector<WaypointNode>* savedPath = nullptr;
        int savedWp = 0;
        uint32_t savedWpWaitUntil = 0;
        bool savedPathOnce = false;
        struct Pending { const ScriptStep* step = nullptr; uint32_t atMs = 0; uint64_t target = 0; };
        std::vector<Pending> pending;
        bool scriptConfused = false;   // parity audit N7 (remainders 15): SCRIPT_COMMAND_MOVEMENT type 5 (MoveConfused, current generator over the default)
        float confuseX = 0, confuseY = 0;   // where it stood when confused: ConfusedMovementGenerator wanders within 4 yd of it
        uint64_t chargeTarget = 0;   // remainders 15: type 18 (MoveCharge) - run at this unit, then RestoreMovement
        bool chargeAttack = false;   // MoveCharge's bool_param: Attack the victim on arrival (ChargeMovementGenerator::Finalize)
    };
    std::unordered_map<uint64_t, Brain> brains_;
    bool groupEvading_ = false;   // parity audit N6 (remainders 15): OPTION_EVADE_TOGETHER re-entry guard
    // batch B: the database scripts' queue, escorts, gossip menus scripts switched to
    struct ScriptRun { const ScriptStep* step = nullptr; uint32_t atMs = 0; uint64_t source = 0, target = 0; uint32_t run = 0; };
    std::vector<ScriptRun> scriptQueue_;
    bool scriptBusy_ = false;
    uint32_t scriptRunCounter_ = 0;
    void tickDbScripts(uint32_t nowMs);
    // vMaNGOS scripted map events (SCRIPT_COMMAND 61-66, 69; Map::UpdateScriptedEvents every second): a quest's escort / defence
    // timer with success and failure conditions and scripts, extra targets and a few counters (offline_map_events.cpp)
    struct MapEventTarget { uint64_t guid = 0; uint32_t failCond = 0, failScript = 0, succCond = 0, succScript = 0; };
    struct MapEvent {
        uint32_t id = 0, map = 0, expireMs = 0;
        uint64_t source = 0, target = 0;
        bool ended = false;
        uint32_t failCond = 0, failScript = 0, succCond = 0, succScript = 0;
        std::unordered_map<uint32_t, uint32_t> data;
        std::vector<MapEventTarget> targets;
    };
    std::map<uint32_t, MapEvent> mapEvents_;
    uint32_t mapEventTickMs_ = 0;
    bool mapEventBusy_ = false;
    bool mapEventCommand(const ScriptStep& s, Entity* source, Entity* target, uint32_t nowMs);
    void endMapEvent(MapEvent& ev, bool success, uint32_t nowMs);
    void tickMapEvents(uint32_t nowMs);
    struct EscortRun {
        uint64_t npc = 0;
        uint32_t quest = 0, faction = 0, npcFlags = 0;
        bool completed = false, fighting = false;
        float maxPlayerDist = 100.0f;   // npc_escortAI::m_MaxPlayerDistance (0: the range check is off - Keeper Remulos, quest 8736)
        bool instantRespawn = false;    // Start's bInstantRespawn: back at its spawn at once when the escort ends, not on the respawn timer
        bool completionPointPassed = false;   // Q5: its script's completion waypoint fired (no second chance at path end)
        uint32_t nextRangeCheckMs = 0;   // remainders 21: m_uiPlayerCheckTimer - the 1 s player-range check
        const EscortDef* def = nullptr;
        float homeX = 0, homeY = 0, homeZ = 0, homeO = 0;
    };
    std::vector<EscortRun> escorts_;
    struct DoorTimer { uint64_t go = 0; uint8_t state = 0; uint32_t atMs = 0; };
    std::vector<DoorTimer> doorTimers_;
    // batch C: the loot of an item (opened, disenchanted), the bag item a spell is cast on
    Entity itemLoot_;
    uint64_t duelWith_ = 0;
    bool duelActive_ = false;
    uint32_t duelStartAt_ = 0;
    float duelX_ = 0, duelY_ = 0;
    uint32_t duelOutSince_ = 0;   // remainders 19: when the player first left the duel bounds (0: in bounds)
    bool duelOutWarned_ = false;
    uint32_t lastEnchantTick_ = 0;
    int itemLootIndex_ = -1;
    uint32_t itemLootEntry_ = 0;
    bool itemLootDisenchant_ = false;
    int16_t spellItemTarget_ = -1, curItemTarget_ = -1;
    uint64_t spellItemTargetGuid_ = 0, curItemTargetGuid_ = 0;
    uint32_t curItemTargetEntry_ = 0;
    void fillLoot(Entity& holder, const std::vector<LootItem>& items);
    uint8_t castSpellInner(Entity& caster, uint32_t spellId, uint64_t targetGuid, const float* dest, uint32_t nowMs, bool triggered, uint32_t castItem);
    void removeBagItemAt(int idx, uint16_t count);
    bool itemTargetEffect(Entity& caster, const SpellInfo& s, int k, uint32_t nowMs);
    void companionWeaponEnchant(Entity& bot, const SpellInfo& s, int k);
    friend class OfflineSession;   // (.dbg questobj)
    friend class JobTestWorld;     // (.dbg jobtest, offline_jobtest.cpp)
    Entity* summonObject(uint32_t entry, float x, float y, float z, float o, uint32_t lifeMs, uint32_t nowMs);
    std::unordered_map<uint64_t, uint32_t> gossipOverride_;
    void startEscort(Entity& npc, const EscortDef& d, uint32_t nowMs);
    void endEscort(size_t i, bool success, uint32_t nowMs, bool stay = false);   // stay: the NPC is not despawned (Shakes O'Breen stays to take his quest in)
    void escortReachedEnd(Entity& npc, uint32_t nowMs);
    void escortPointReached(Entity& npc, int index, uint32_t nowMs);   // batch G: the C++ script's actions there
    void tickEscorts(uint32_t nowMs);
    // the four escorts vMaNGOS scripts in C++ (offline_escorts.cpp): Shakes O'Breen, Captured Arko'narin, Cork Gizelton, the Plains Vision
    bool escortsQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs);          // true: started here, not by the generic escort
    void escortsPointReached(Entity& npc, uint32_t pointId, uint32_t nowMs);          // the script's own actions at a waypoint
    bool escortsOwnsSummon(const Entity& npc, uint32_t summonEntry) const;             // a summon the script above makes itself
    bool escortsSummonWild(Entity& caster, uint32_t entry, uint32_t nowMs);            // Inducing Vision calls the Plains Vision
    void tickEscortScripts(uint32_t nowMs);
    void tickCork(Entity& cork, uint32_t nowMs);
    void corkResume(Entity* player, uint32_t nowMs);
    void corkFail(uint32_t nowMs);
    void corkDespawn(uint32_t nowMs);
    void corkPoint(Entity& cork, uint32_t pointId, uint32_t nowMs);
    struct ShakesEvent { bool active = false; uint64_t shakes = 0; uint32_t nextAt = 0; int wave = 0; std::vector<uint64_t> nagas; } shakes_;
    struct ArkoRun { bool active = false, canAttack = false; uint64_t arko = 0, trey = 0; uint32_t strikeAt = 0, cleaveAt = 0; bool fighting = false; } arko_;
    struct CorkRun {
        bool active = false, init = false, camp = false, waitPlayer = false, waitDepart = false, rigger = true;
        uint64_t cork = 0, riggerG = 0, player = 0;
        std::vector<uint64_t> caravan, enemies;   // the caravan: Cork, the kodos, Rigger (m_lCaravanGuid)
        uint32_t initAt = 0, campAt = 0, announceAt = 0, departAt = 0;
        int announceCount = 0;
    } cork_;
    bool dbSpellEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs);
    uint32_t summonCounter_ = 0;
    Brain& brain(Entity& e, uint32_t nowMs);
    void expireCurrentMove(Brain& b);   // N7: MotionMaster::MovementExpired / Clear(false) - back to the default generator
    uint32_t leashExtOf(Brain& b);   // N6: the shared leash-extension time (own, or the assistance caller's)
    void touchLeash(Brain& b, uint32_t nowMs);   // UpdateLeashExtensionTime on the shared timer
    void zoneCombatPulse(Entity& e, bool initial);   // N6: Creature::SetInCombatWithZone
    void aiEnterCombat(Entity& e, Brain& b, Entity& victim, uint32_t nowMs);
    void aiEnterEvade(Entity& e, Brain& b, uint32_t nowMs);
    void aiEventsOf(Entity& e, Brain& b, uint8_t type, Entity* invoker, uint32_t nowMs);
    uint32_t heardScriptEvent_ = ~0u, heardScriptData_ = 0;   // the event / data an EVENT_T_SCRIPT is being raised for
    void sendScriptEvent(Entity& creature, uint32_t eventId, uint32_t data, Entity* invoker, uint32_t nowMs);   // CreatureAI::OnScriptEventHappened
    uint32_t heardQuest_ = 0;   // the quest a QUEST_ACCEPT / QUEST_COMPLETE EventAI event is being raised for
    bool aiProcessEvent(Entity& e, Brain& b, Brain::Holder& h, Entity* invoker, uint32_t nowMs);
    void aiUpdateEvents(Entity& e, Brain& b, uint32_t diff, bool combat, uint32_t nowMs);
    bool aiRunAction(Entity& e, uint32_t scriptId, Entity* target, uint32_t nowMs);
    void aiStartGeneric(Entity& e, uint32_t scriptId, Entity* target, uint32_t nowMs);
    bool aiCommand(const ScriptStep& s, Entity* source, Entity* target, uint32_t nowMs);
    Entity* aiTarget(Entity& src, Entity* provided, uint8_t type, uint32_t p1, uint32_t p2, const SpellInfo* sp);
    uint8_t aiTryCast(Entity& c, Entity* target, uint32_t spell, uint32_t flags, uint8_t chance, uint32_t nowMs);
    void aiSpellsList(Entity& e, Brain& b, uint32_t diff, uint32_t nowMs);
    bool canAssistTo(const Entity& helper, const Entity& friendE, const Entity& enemy, bool checkFaction, bool checkLos = true) const;
    bool respondsToCallForHelp(const Entity& helper, const Entity& enemy) const;
    void callAssistance(Entity& e, Brain& b, uint32_t nowMs);
    void callForHelp(Entity& e, float radius, uint32_t nowMs);
    bool fleeForAssistance(Entity& e, Brain& b, uint32_t nowMs, bool seek = true);   // seek: DoFleeToGetAssistance, else DoFlee
    void aiIdleMovement(Entity& e, Brain& b, uint32_t nowMs);
    void aiSay(Entity& e, int32_t textId, int chatType, Entity* target);
    bool hasAuraFrom(const Entity& e, uint32_t spell) const;
    std::unordered_map<uint32_t, uint32_t> instanceResetAt_;   // step 7: dungeon map -> when it resets (left empty)
    std::unordered_map<uint32_t, uint32_t> instanceGen_;       // T6: map -> current instance generation (a reset is a new instance)
    std::vector<std::pair<uint64_t, uint32_t>> instanceEnterTimes_;   // T6: (map<<32|generation, first entered) for the hourly limit
    struct FlightLeg { uint32_t node = 0, cost = 0, point = 0; bool paid = false; };
    std::vector<w3n::Vec3f> flightPts_;
    std::vector<float> flightDist_;
    std::vector<FlightLeg> flightLegs_;
    uint32_t flightStartMs_ = 0, flightDurMs_ = 0, flightEndNode_ = 0, flightMount_ = 0;
    // time flown: a clock a few ms behind the one the flight started on (a packet handled after the step) is 0, not 49 days
    uint32_t flightElapsed(uint32_t nowMs) const { return (int32_t)(nowMs - flightStartMs_) > 0 ? nowMs - flightStartMs_ : 0u; }
    Teleport teleport_;
    void tickFlight(Entity& p, uint32_t nowMs);
    void teleportEffect(Entity& caster, Entity& unit, const SpellInfo& s, int k, uint32_t nowMs);
    // step 4
    uint64_t bobber_ = 0;
    uint32_t biteAtMs_ = 0;
    uint8_t checkTradeCast(Entity& caster, const SpellInfo& s, Entity* target, const float* dest);
    bool spellFocusNear(const Entity& caster, const SpellInfo& s) const;
    uint8_t tradeCastFinalCheck(Entity& caster, const SpellInfo& s, Entity* target, const float* dest);
    void openLockEffect(Entity& caster, const SpellInfo& s, int k, Entity* target, uint32_t nowMs);
    void pickpocketEffect(Entity& caster, Entity* t, uint32_t nowMs);
    void skinningEffect(Entity& caster, Entity* target, uint32_t nowMs);
    uint8_t skinningCheck(Entity* target);   // parity audit N11: Spell::CheckCast SKINNING, shared by herb/mine corpses (OPEN_LOCK)
    void createItemEffect(Entity& caster, const SpellInfo& s, int k, int32_t count, uint32_t nowMs);
    bool craftingGrant_ = false;   // createItemEffect of a profession recipe: the units addItemToPlayer adds are crafted
    void summonObjectEffect(Entity& caster, const SpellInfo& s, int k, const float* dest, uint32_t nowMs);
    void gatherSkillGain(uint16_t skill, uint16_t req, uint32_t multiplicator = 1);
    bool forgetSpell(uint32_t spell);          // Player::RemoveSpell (SMSG_REMOVED_SPELL)
    bool unlearnSkill(uint16_t skill);         // CMSG_UNLEARN_SKILL: a profession and every spell of its line
    void craftSkillGain(uint32_t spell);
    void rewardProfessionSpells(uint16_t skill, bool announce);
    void skillStepEffect(const SpellInfo& s, int k, int32_t value);
    void tickSummonedObjects(uint32_t nowMs);
    void tickWorldTraps(uint32_t nowMs);
    void tickInvisibility(uint32_t nowMs);
    bool playerDetects(const Entity& c, uint32_t nowMs) const;
    struct BobberSpot { float x = 0, y = 0, z = 0; bool valid = false; } bobberSpot_;
    bool rollBobberSpot(const Entity& caster, const SpellInfo& s);   // Spell::EffectTransmitted (fishing)
    bool noDurabilityDeath_ = false;   // the killing spell has SPELL_ATTR_EX3_NO_DURABILITY_LOSS
    uint32_t invisTickMs_ = 0;
    void triggerLinkedTrap(const Entity& go, Entity& user, uint32_t nowMs);
    // GAMEOBJECT_TYPE_SUMMONING_RITUAL (Ritual of Doom): the companions are the party that completes it
    std::unordered_map<uint64_t, std::vector<uint64_t>> ritualUsers_;
    void ritualTick(Entity& go, uint32_t nowMs);
    uint16_t lockSkillReq(const Entity& go, uint32_t lockType, bool* hasLock) const;
    bool hasItemInBags(uint32_t entry) const;
    void markSkinnable(Entity& corpse);
    bool toolsHeld(const SpellInfo& s) const;   // vMaNGOS CheckItems Totem[]
    int32_t lockSkillBonus(const SpellInfo& s, int k) const;
    int32_t itemLockSkillReq(uint32_t entry) const;
    bool unitMechanicImmune(const Entity& dst, const SpellInfo& s) const;
    void channelAuraBroken(uint64_t casterGuid, uint32_t spell, uint32_t nowMs);
    void finishSpellCast(Entity& e, uint32_t nowMs);
    void executeSpell(Entity& caster, const SpellInfo& s, uint64_t target, const float* dest, uint32_t nowMs,
                      uint32_t castItem, bool triggered);
    void applyEffect(Entity& caster, const SpellInfo& s, int k, Entity* target, const float* dest, uint32_t nowMs,
                     bool crit, int32_t value);
    // F5: SpellCaster::MagicSpellHitChance, shared by the cast roll and persistent-area ticks
    float magicSpellHitChance(Entity& caster, const SpellInfo& s, const Entity& t, bool heartbeat = false);
    int32_t effectValue(const Entity& caster, const SpellInfo& s, int k, uint8_t combo) const;
    // diminish: this application came through a cast (vMaNGOS Spell::DoTarget, the only place a
    // holder gets a diminishing group); the Unit::AddAura paths - passives, form/pet auras, area
    // copies - pass false and carry no group, whatever the spell's attributes or positivity
    void addEngineAura(Entity& caster, Entity& target, const SpellInfo& s, int k, int32_t value, uint32_t nowMs,
                       bool triggeredByAura = false, bool diminish = true);
    void removeEngineAura(Entity& e, int index, bool expired, uint32_t nowMs);
    void engineAuraTick(Entity& e, uint32_t nowMs);
    bool engineMeleeSwing(Entity& a, Entity& b, uint32_t nowMs);   // the player's swing (attack table, next-swing spells)
    // Unit::IsImmuneToSpell / IsImmuneToDamage by auras: SPELL_AURA_SCHOOL_IMMUNITY (39, misc = school mask), MECHANIC_IMMUNITY (77),
    // EFFECT_IMMUNITY (37), STATE_IMMUNITY (38), DISPEL_IMMUNITY (41) - Divine Shield, Ice Block, Blessing of Protection, Cat Form ...
    bool unitSchoolImmune(const Entity& dst, uint32_t schoolMask) const;
    float auraTypeSum(const Entity& e, uint16_t type, int32_t miscMask = -1) const;   // the amounts of an aura type (misc & mask, or all)
    float mechanicResistOf(const Entity& e, uint32_t mechanic) const;   // MOD_MECHANIC_RESISTANCE (117) for one mechanic, %
    bool hasAuraOfType(const Entity& e, uint16_t type) const { return auraTypeSum(e, type) != 0 || hasAuraTypeRaw(e, type); }
    bool hasAuraTypeRaw(const Entity& e, uint16_t type) const;
    void dropAggroOn(Entity& target);   // SPELL_EFFECT_SANCTUARY / Feign Death: whatever fights it lets go (HostileRefManager::deleteReferences)
    bool unitImmuneToSpellEffect(const Entity& dst, const SpellInfo& s, int k) const;
    void engineDamage(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint8_t school, uint32_t nowMs,
                      uint8_t flags, bool periodic);
    void engineHeal(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint32_t nowMs, bool crit, bool periodic);
    void engineRegen(Entity& e, uint32_t nowMs);
    float meleeCritChance(const Entity& a) const;
    float spellCritChance(const Entity& a, uint32_t school) const;
    void rageFromDamage(Entity& e, int32_t damage, bool dealt);
    // WoWVita: world objects (offline_objects.cpp)
    Entity goPool_[kMaxGameObjects];
    std::unordered_map<int64_t, std::vector<uint32_t>> goCells_;
    std::vector<uint32_t> goRespawnAt_;
    std::vector<uint8_t> goActive_, goEnabled_;
    std::unordered_map<uint32_t, std::vector<uint32_t>> goPoolMembers_;
    const WorldData* goCellsFor_ = nullptr;
    struct GoTouched {   // T5: mutable spawn state kept across vanish/map rebuilds in this session
        uint8_t goState = 1, goHomeState = 1, goLootState = 0, goUses = 0, goMaxUses = 0, lootCount = 0;
        uint32_t goFlags = 0, goCooldownMs = 0, lootMoney = 0;
        int16_t goCharges = -1;
        bool goRolled = false, looted = false, gatherSkillup = false;
        LootSlotState loot[kMaxLoot];
    };
    std::unordered_map<uint32_t, GoTouched> goTouched_;
    std::unordered_map<uint64_t, std::vector<uint32_t>> goQuestCredited_;   // Q2: object identity -> quest<<2|objective already credited
    void buildGoCells();
    void pauseOutOfCombatMovement(Entity& e, uint32_t nowMs);   // 13a: NPC_MOVEMENT_PAUSE_TIME 180 s
    void chairSlot(const Entity& go, const GoTemplate& t, float ux, float uy, float& ox, float& oy) const;   // 12b
    // save 47: used objects' respawn timers and pool draws on the open world (an instance resets, as upstream)
    std::vector<SavedGoState> savedGoState(int64_t unixNow) const;
    std::vector<SavedGoState> pendingGoState_;   // loaded, applied when its map's objects are first built
    void updateGoActivation(uint32_t nowMs, bool initial);
    void rollGoLoot(Entity& go);
    void topUpGoQuestLoot(Entity& go);
    void tickGameObjects(uint32_t nowMs);
    Entity& allocate(uint64_t guid);
    void emit(uint8_t type, uint64_t a, uint64_t b, uint32_t spell, int32_t value, uint8_t school = 0, uint8_t flags = 0);
    float chargeFrom_[3] = {};   // where the last Charge started (the client's spline begins there)
  public:
    // Unit::IsInCombat: it has a swing target or some creature is fighting it
    bool inCombatWith(const Entity& e) const;
    const float* chargeFrom() const { return chargeFrom_; }
  private:
    void emitText(uint8_t type, uint64_t a, const char* text);
    void tickEntity(Entity& e, uint32_t nowMs, bool isPlayer);
    void tickCreature(Entity& e, uint32_t nowMs);
    void tickBot(Entity& e, uint32_t nowMs);
    void spawnBot(int i, uint32_t nowMs, bool freshHire = false);
    void tickAuras(Entity& e, uint32_t nowMs);
    void tickRegen(Entity& e, uint32_t nowMs);
    void finishCast(Entity& e, uint32_t nowMs);
    void cancelCast(Entity& e, uint8_t reason, uint32_t nowMs);
    void resolveSwing(Entity& a, Entity& b, uint32_t nowMs);
    bool facingOk(const Entity& e, const Entity& t) const;   // #204: within 90 degrees of the target, as online
    void noteBadFacing(Entity& e, Entity& t, uint32_t nowMs);   // throttled AttackError event for the player
    void onDeath(Entity& e, Entity& killer, uint32_t nowMs);
    void respawn(Entity& e, uint32_t nowMs);
    bool despawnUntilRespawn(Entity& e, uint32_t nowMs);   // Q5: DisappearAndDie - gone until its spawn's respawn time (false: a summon, no spawn)
    void rollLoot(Entity& e);
    void updateThreatDecay(uint32_t nowMs);
    uint64_t tickCount() const { return tick_; }
    void moveToward(Entity& e, float tx, float ty, uint32_t nowMs, float stopAt);
    void heldMovement(Entity& e, const UnitSpellState& st, uint32_t nowMs);   // feared / confused: vMaNGOS Fleeing / ConfusedMovementGenerator
    void applyGround(Entity& e);
    // Creature::CanWalk / CanSwim / CanFly (creature_template.inhabit_type, INHB; a pet always swims and never flies)
    bool canWalkE(const Entity& e) const { return !data_ || e.objType != 3 || e.bot || e.self || e.petOwner || (data_->inhabitType(e.entry) & 1); }
    bool canSwimE(const Entity& e) const { return !data_ || e.objType != 3 || e.bot || e.self || e.petOwner || (data_->inhabitType(e.entry) & 2); }
    bool canFlyE(const Entity& e) const { return data_ && e.objType == 3 && !e.bot && !e.self && !e.petOwner && (data_->inhabitType(e.entry) & 4); }
    float waterDepthAt(float x, float y, float z) const;   // the water's depth over the ground there (0: dry, no map data, lava / slime)
    float creatureWaterDepth(Entity& e, float x, float y);   // the same for a creature's own step, remembered while it stays within 0.4 yd
    bool waterBlocksStep(Entity& e, float nx, float ny);   // a ground-bound creature would wade into deep water / a water-bound one leave the water
    bool inaccessibleFor(const Entity& c, const Entity& target) const;   // Unit::IsInAccessablePlaceFor, negated
    void moveZToward(Entity& e, float tz);   // vertical pursuit: a flyer / swimmer climbs or sinks at its speed
    void selectCreatureTarget(Entity& e, uint32_t nowMs);
    void addAura(Entity& e, const Aura& a);
    void removeAura(Entity& e, int index);

    const WorldData* data_ = nullptr;
    Entity pool_[kMaxEntities];
    Entity* player_ = nullptr;
    Entity* bots_[kMaxGroup] = {};
    struct CompanionEmoteState {
        struct Pending { uint64_t guid = 0; uint32_t atMs = 0; uint32_t anim = 0; uint32_t text = 0; uint8_t stand = 0xFF; uint32_t loop = 0xFFFFFFFFu; };
        std::vector<Pending> pending;          // staggered reactions waiting their moment
        uint8_t mirrorStand = 0;               // the player's sit/sleep the companions mirror (0 none, 1 sit, 3 sleep)
        bool mirrorDance = false;              // the player is dancing; companions dance until they stop/move
        bool partyWasInCombat = false;         // combat edge detection for cry/roar
        bool companionDiedInCombat = false;    // a companion died while the party was fighting
        uint32_t deadAtCombatStart = 0;        // companion slots already dead when the fight began (not mourned again)
        uint32_t roarCooldownUntilMs = 0;
        int roarChancePct = 25;                // "on occasion": one post-battle roar roll in four
    } compEmote_;
    CharacterProfile profiles_[kMaxGroup + 1];
    std::vector<QuestLogEntry> questLog_;
    std::vector<uint32_t> questsDone_;   // sorted
    void questKill(const Entity& victim);
    void questCredit(uint32_t entry, uint64_t guid);   // KilledMonsterCredit / TalkedToCreature (scripts)
    void questEventHappens(uint32_t quest);            // AreaExploredOrEventHappens
    void updateQuestComplete(QuestLogEntry& e, const QuestDef& q);
    PartyCommandState commands_;
    uint32_t curProcEx_ = 0; const SpellInfo* curProcSpell_ = nullptr; int32_t curProcAmount_ = 0;   // the proc being handled (dummy aura scripts read them)
    uint8_t curCombo_ = 0;   // the combo points the spell being executed spent (aura durations scale with them)
    SimEvent events_[kMaxEvents];
    int eventCount_ = 0;
    bool botsEnabled_ = true;
    uint32_t hires_ = 0;
    float meleeBase_[kMaxGroup][2] = {};
    Rng rng_;
    uint32_t seed_ = 1;
    uint32_t now_ = 0, lastStepMs_ = 0;
    uint64_t tick_ = 0;
    bool (*groundFn_)(float, float, float, float*) = nullptr;
};

// The native player display id of a race / gender (the server's create blocks use it too).
inline uint32_t nativeDisplayOf(uint8_t race, uint8_t gender) {
    static const uint32_t kBase[9] = {49, 49, 51, 53, 55, 57, 59, 1563, 1478};
    return (race < 9 ? kBase[race] : 49u) + gender;
}

// A tiny helper shared by the data loader, the server and the tests.
inline uint32_t percentOf(uint32_t max, int pct) { return max * (uint32_t)pct / 100u; }

}  // namespace offline
}  // namespace w3n
