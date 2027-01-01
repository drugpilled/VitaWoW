// offline_world.cpp — the authoritative combat / spawn / loot / progression simulation.
//
// Rules are deliberately small and explicit; every constant that matters for balance is in one place
// below. The simulation advances in fixed 50 ms steps, uses integer health/damage and a seeded
// xorshift RNG, so the same inputs (seed, positions, actions, time) produce the same result.
#include "offline_core.hpp"
#include "offline_options.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "offline_bots.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMaxLevel = 60;   // (the last level, CONFIG_UINT32_MAX_PLAYER_LEVEL)

constexpr float kMeleeReach = 5.0f;         // vMaNGOS ATTACK_DISTANCE
constexpr float kAggroLeash = 30.0f;        // a creature gives up beyond this from its home
constexpr float kEvadeDist = 45.0f;
constexpr uint32_t kGcdMs = 1500;
constexpr uint32_t kSwingWindupMs = 200;
constexpr int32_t kCritChancePct = 5;
constexpr int32_t kMissChancePct = 5;

float dist2d(float ax, float ay, float bx, float by) {
    const float dx = ax - bx, dy = ay - by;
    return std::sqrt(dx * dx + dy * dy);
}

float angleTo(float ax, float ay, float bx, float by) {
    return std::atan2(by - ay, bx - ax);
}

uint32_t xpForNextLevel(uint32_t level) {
    // A compact, readable curve. Vanilla's exact table is not needed for a level-10 demo; the
    // converter can replace it later without touching the combat code.
    if (level < 1) level = 1;
    return 400u + (level - 1) * 300u;
}

}  // namespace

// ---------------------------------------------------------------- pools and setup
Entity& World::allocate(uint64_t guid) {
    for (Entity& e : pool_)
        if (!e.used) {
            e = Entity();
            e.used = true;
            e.guid = guid;
            return e;
        }
    static Entity dummy;
    dummy = Entity();
    return dummy;
}

Entity* World::entity(uint64_t guid) {
    if (!guid) return nullptr;
    if ((guid >> 48) == 0xF110) return gameObject(guid);   // WoWVita: a world object
    if (itemLoot_.used && itemLoot_.guid == guid) return &itemLoot_;   // batch C: an item's loot
    for (Entity& e : pool_)
        if (e.used && e.guid == guid) return &e;
    return nullptr;
}
const Entity* World::entity(uint64_t guid) const {
    if (!guid) return nullptr;
    if ((guid >> 48) == 0xF110) return const_cast<World*>(this)->gameObject(guid);
    if (itemLoot_.used && itemLoot_.guid == guid) return &itemLoot_;
    for (const Entity& e : pool_)
        if (e.used && e.guid == guid) return &e;
    return nullptr;
}

void World::reset(uint32_t nowMs, uint32_t seed, const CharacterProfile& player,
                  const std::array<CharacterProfile, kMaxParty>& bots, bool botsEnabled) {
    for (Entity& e : pool_) e = Entity();
    for (Entity& e : goPool_) e = Entity();
    goCellsFor_ = nullptr;
    eventCount_ = 0;
    indoorState_ = -1;
    questLog_.clear();
    questsDone_.clear();
    spellState_.clear();
    brains_.clear(); chase_.clear();   // WoWVita step 6
    scriptQueue_.clear(); escorts_.clear();   // they point into the last visit's tables, which may be gone by now
    groupJoined_.clear(); groupLeft_.clear(); chickenResetAt_.clear(); gdr_.clear(); forcedSpawns_.clear();
    // Instance state is per character (vMaNGOS binds): an alt must not inherit the last character's
    // dead mobs, encounter flags, script data or reset timers from the same process.
    instanceResetAt_.clear(); instanceDone_.clear(); instData_.clear(); instData64_.clear();
    goEntryState_.clear(); goSpawnState_.clear(); lockedSpawns.clear(); scriptedDone_.clear();
    scriptedBossDied_.clear(); inst_ = InstanceRun();
    aqg_ = AqGateScene(); aqGong_ = AqGong();   // (Silithus: a scene or the gong's opening does not follow the next character)
    std::fill(spawnRespawnAt_.begin(), spawnRespawnAt_.end(), 0);
    player_ = nullptr;
    for (Entity*& b : bots_) b = nullptr;
    botsEnabled_ = botsEnabled;
    focusGuid = ccGuid = 0;
    hires_ = 0;
    seed_ = seed ? seed : 1;
    rng_.seed(seed_);
    now_ = lastStepMs_ = nowMs;
    tick_ = 0;

    profiles_[0] = player;
    profiles_[0].isBot = false;
    profiles_[0].used = true;
    normalizeBags();
    normalizeBank();
    if (profiles_[0].guid == 0) profiles_[0].guid = 0x0000000000000001ull;
    freshPlayer_ = profiles_[0].maxHp == 0 && profiles_[0].hp <= 0;   // WoWVita step 2: a new character (the level tables give its health)
    if (profiles_[0].maxHp == 0) profiles_[0].maxHp = 100;
    if (profiles_[0].hp <= 0) profiles_[0].hp = (int32_t)profiles_[0].maxHp;
    if (profiles_[0].nextXp == 0) profiles_[0].nextXp = xpForNextLevel(profiles_[0].level);

    // ---- the player entity
    {
        Entity& e = allocate(profiles_[0].guid);
        player_ = &e;
        e.objType = 4;
        e.self = true;
        e.playerLike = true;
        e.profileIndex = 0;
        e.level = (uint8_t)std::min<uint32_t>(profiles_[0].level, 60);
        e.faction = 1;                              // human / Alliance player faction for the offline rules
        if (useSpellEngine()) {                     // WoWVita step 2: the race's own template (Horde characters too)
            static const uint32_t kRaceFaction[9] = {1, 1, 2, 3, 4, 5, 6, 115, 116};
            if (profiles_[0].race < 9) e.faction = kRaceFaction[profiles_[0].race];
        }
        e.displayId = 49;                           // human male; the server layer writes the real look fields
        e.hp = profiles_[0].hp;
        e.maxHp = profiles_[0].maxHp;
        e.power = profiles_[0].power;
        e.maxPower = profiles_[0].maxPower;
        e.powerType = profiles_[0].powerType;
        e.money = profiles_[0].money;
        e.levelXp = profiles_[0].xp;
        e.nextLevelXp = profiles_[0].nextXp;
        e.speed = 7.0f;
        e.combatReach = 1.5f;
        e.boundingRadius = 0.5f;
        e.x = profiles_[0].x;
        e.y = profiles_[0].y;
        e.z = profiles_[0].z;
        e.o = profiles_[0].o;
        if (e.x == 0 && e.y == 0 && data_) {
            e.x = data_->spawnX; e.y = data_->spawnY; e.z = data_->spawnZ; e.o = data_->spawnO;
        }
        e.homeX = e.x; e.homeY = e.y; e.homeZ = e.z; e.homeO = e.o;
        e.spellCount = std::min<uint8_t>(profiles_[0].spellCount, (uint8_t)e.spells.size());
        for (uint8_t i = 0; i < e.spellCount; ++i) e.spells[i] = profiles_[0].spells[i];
        recomputeGear();   // WoWVita: the weapon and the armour of everything worn
    }

    // ---- the four companions
    for (int i = 0; i < kMaxParty; ++i) {
        profiles_[1 + i] = bots[(size_t)i];
        profiles_[1 + i].isBot = true;
        profiles_[1 + i].used = true;
        if (profiles_[1 + i].guid == 0) profiles_[1 + i].guid = 0x0000000000000B01ull + (uint64_t)i;
        // WoWVita: "start with four" off = the pack's four stay home (their profiles stay in the save); a companion hired like
        // on Microbot (".z add", the innkeeper) comes either way until it is dismissed (a dismissed slot stays empty)
        if (profiles_[1 + i].skinLook[0] == 2) continue;
        if (!botsEnabled && profiles_[1 + i].skinLook[0] != 1) continue;
        spawnBot(i, nowMs);
        if (bots_[(size_t)i]) botsEnabled_ = true;
    }
    for (int i = kMaxParty; i < kMaxGroup; ++i) profiles_[1 + i] = CharacterProfile();   // batch H: raid allies come with a raid

    // ---- creatures from the immutable spawn list: only those around the player (WoWVita: spawn grid)
    cellsFor_ = nullptr;
    nextActivationMs_ = 0;
    if (resumeInstances) importInstances(*resumeInstances, nowMs, resumeUnix, currentMap());   // parity item 9: before the first creatures spawn
    updateActivation(nowMs, true);
    commands_ = PartyCommandState();
    emitText(SimEvent::Message, 0, "Offline world ready");
    applyGround(*player_);
}


// parity audit N4: Creature::SelectLevel + InitStatsForLevel. A level between the template's, then that
// level's creature_classlevelstats scaled by the template multipliers. Power type follows
// SetInitCreaturePowerType: class mana > 0 is mana, a rogue class is energy, everything else rage
// (the pack's templates are all exported as mana, so most creatures wrongly had an empty mana bar).
// Armor is class armor x armor_mod + agility (Creature::UpdateArmor). Damage stays float.
// Returns false on the old-pack fallback (no stat mods): level roll + hp/mana interpolation only.
bool World::initCreatureLevelStats(Entity& e, const CreatureTemplate& t) {
    if (auto mod = data_->creatureStatMods.find(t.entry); mod != data_->creatureStatMods.end()) {
        uint32_t lvl = t.minLevel;
        if (t.maxLevel > t.minLevel) lvl = t.minLevel + rng_.below((uint32_t)(t.maxLevel - t.minLevel) + 1);
        if (const WorldData::CreatureClassStats* cs = data_->creatureStatsAt(mod->second.unitClass, lvl)) {
            const WorldData::CreatureStatMods& m = mod->second;
            e.level = (uint8_t)std::min<uint32_t>(255, std::max<uint32_t>(1, lvl));
            e.maxHp = std::max<uint32_t>(1, (uint32_t)std::lround(cs->health * m.health));
            e.hp = (int32_t)e.maxHp;
            if (cs->mana > 0) {
                e.powerType = 0;
                e.maxPower = (uint32_t)std::lround(cs->mana * m.mana);
                e.power = (int32_t)e.maxPower;
            } else if (m.unitClass == 4) {   // rogue class: energy, starts empty
                e.powerType = 3; e.maxPower = 100; e.power = 0;
            } else {                          // rage, starts empty (100 = 1000 in tenths on the wire)
                e.powerType = 1; e.maxPower = 100; e.power = 0;
            }
            const float avg = cs->melee * m.damage, var = avg * m.variance;
            e.dmgMin = std::max(0.0f, avg - var);
            e.dmgMax = std::max(e.dmgMin, avg + var);
            if (e.dmgMax <= 0.0f) e.dmgMax = 5.0f;   // (InitStatsForLevel: max damage 0 becomes 5)
            e.armor = (uint32_t)(cs->armor * m.armor) + (uint32_t)cs->agi;
            e.dbAp = cs->ap; e.dbRap = cs->rap;
            e.createStr = cs->str; e.createAgi = cs->agi; e.createInt = cs->intel; e.createSpi = cs->spi;
            e.createSta = cs->sta; e.baseMana = (uint32_t)std::max(0.0f, cs->mana);
            e.unitClass = m.unitClass;
            return true;
        }
    }
    if (auto lr = data_->creatureLevels.find(t.entry); lr != data_->creatureLevels.end() && lr->second.maxLevel > t.minLevel) {
        const uint32_t span = lr->second.maxLevel - t.minLevel;
        const uint32_t add = rng_.below(span + 1);
        e.level = (uint8_t)std::min<uint32_t>(255, t.minLevel + add);
        const float f = (float)add / (float)span;
        e.maxHp = (uint32_t)(t.hp + (float)((int64_t)lr->second.hpMax - (int64_t)t.hp) * f);
        e.hp = (int32_t)e.maxHp;
        if (t.power) { e.maxPower = (uint32_t)(t.power + (float)((int64_t)lr->second.manaMax - (int64_t)t.power) * f); e.power = (int32_t)e.maxPower; }
    }
    return false;
}

// parity audit N4: Unit::CalculateDamage rolls frand(min, max) and rand_dither rounds stochastically,
// so a 1.47-1.69 kobold sometimes hits for 2 instead of always exactly 1.
int32_t World::rollMeleeDamage(const Entity& a) {
    const float lo = std::max(0.0f, a.dmgMin), hi = std::max(lo, a.dmgMax);
    const float u = (float)rng_.below(1000000) / 1000000.0f;
    const float v = lo + (hi - lo) * u;
    const int32_t base = (int32_t)v;
    const float dither = u * 7919.0f - (float)(int32_t)(u * 7919.0f);   // (one RNG draw, as the old integer roll)
    return base + (dither < v - (float)base ? 1 : 0);
}

void World::spawnCreature(const Spawn& s, uint32_t nowMs, int index) {
    const CreatureTemplate* t = data_ ? data_->creature(s.entry) : nullptr;
    if (!t) return;
    const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(t->entry & 0xFFFFFF) << 24) | (uint64_t)(uint32_t)(index + 1);
    if (entity(guid)) return;
    Entity& e = allocate(guid);
    if (!e.used) return;
    e.objType = 3;
    e.entry = t->entry;
    // r14 (item 21): an active object by group or template pins its grid upstream -
    // Creature::AddToWorld sets SetActiveObjectState(true) for a formation group
    // (IsFormation: OPTION_FORMATION_MOVE, group-wide through m_options, the leader
    // included), and LoadFromDB does the same for CREATURE_STATIC_FLAG_LARGE_AOI
    // (Visibility.ForceActiveObjects defaults on). The pack carries both (creature_groups
    // flags, CSTF static flags), so the creature is kept in the pool however far the
    // player goes; updateActivation bounds the total against the fixed pool. What the
    // pack does not carry stays bundle work: SPAWN_FLAG_ACTIVE itself, the gigantic /
    // infinite AOI extra flags, and game-object active flags.
    // (a real spawn only: a summon's index is synthetic, and upstream sets the
    // large-AOI active state on database load, not on summon)
    if (index >= 0 && (size_t)index < data_->spawnExtra.size() &&
        (data_->staticFlags1(t->entry) & 0x80000000u)) e.activePinned = true;   // CREATURE_STATIC_FLAG_LARGE_AOI
    else if (index >= 0 && (size_t)index < data_->spawnExtra.size()) {
        const uint32_t sg = data_->spawnExtra[(size_t)index].guid;
        if (sg && data_->formationLeaders.count(sg)) e.activePinned = true;   // it leads a formation
        else if (auto gm = data_->groups.find(sg); gm != data_->groups.end() && data_->formationLeaders.count(gm->second.leader))
            e.activePinned = true;   // a member of one (its own row need not carry the formation bit)
    }
    e.hidden = s.hidden != 0;   // batch I: an invisible trigger
    e.level = (uint8_t)std::max<uint16_t>(1, t->minLevel);
    e.hp = (int32_t)t->hp;
    e.maxHp = t->hp;
    e.powerType = t->powerType;
    e.power = (int32_t)t->power;
    e.maxPower = t->power;
    e.faction = t->faction;
    e.displayId = t->displayId;
    if (!data_->addonDisplay.empty() && (size_t)index < data_->spawnExtra.size())   // (creature_addon.display_id: the spawn's own model)
        if (auto ad = data_->addonDisplay.find(data_->spawnExtra[(size_t)index].guid); ad != data_->addonDisplay.end()) e.displayId = ad->second;
    e.rank = t->rank;
    e.creatureType = t->creatureType;
    e.npcFlags = t->npcFlags | ((t->npcFlags & 0x80u) ? 0x2u : 0u);   // WoWVita: innkeepers give The Basics
    if (t->entry == 620) e.npcFlags &= ~0x2u;   // the chicken (npc_chicken_cluck) is only a quest giver after the /chicken emote: no mark, no dialog (vMaNGOS clears the flag at reset)
    e.scale = t->scale;
    e.speed = t->speed;
    e.combatReach = t->combatReach;
    e.boundingRadius = t->boundingRadius;
    e.dmgMin = t->dmgMin;
    e.dmgMax = t->dmgMax;
    e.attackMs = t->attackMs;
    e.armor = t->armor;
    if (const CreatureAIInfo* ai_ = data_->creatureAIInfo(t->entry)) { e.unitFlags = ai_->unitFlags & ~0x00080000u; e.tmplFlags = true; }
    initCreatureLevelStats(e, *t);
    loadDefaultEquipment(e, index);   // the weapons
    e.x = s.x; e.y = s.y; e.z = s.z; e.o = s.o;
    e.homeX = s.x; e.homeY = s.y; e.homeZ = s.z; e.homeO = s.o;
    e.respawnAtMs = 0;
    e.aiState = 0;
    e.spellCount = std::min<uint8_t>(t->abilityCount, (uint8_t)e.spells.size());
    for (uint8_t i = 0; i < e.spellCount; ++i) e.spells[i] = t->abilities[i];
    e.nextAbilityMs = nowMs + 1500 + rng_.below(2000);
    e.lootCount = 0;
    e.dead = false;
    e.scriptFly = canFlyE(e);   // Creature::AIM_Initialize: SetFly(CanFly()) - a flyer keeps its spawn height
    applyGround(e);
    if (inst_.map && ekMap(inst_.map)) ekCreatureCreated(e);   // (InstanceData::OnCreatureCreate)
    if (auto it = data_->creatureSpawnSpells.find(t->entry); it != data_->creatureSpawnSpells.end())
        castSpawnSpell(e, it->second, nowMs);   // vMaNGOS: normal self-cast from Map::Add
    if (index >= 0 && (uint32_t)index < 0x800000u)   // WoWVita: a running holiday's change of this spawn (Creature::LoadFromDB: UpdateEntry with the event's data)
        if (const GameEventCreatureChange* ch = eventChangeFor((uint32_t)index)) applyEventChange(e, (uint32_t)index, ch, nullptr, nowMs);
    applyDragonPermutation(e);   // event 66: the dragon this spawn wears (GetAI_boss_dragon_of_nightmare's UpdateEntry)
}

// vMaNGOS Creature::CastSpawnSpell: UNIT_FLAG_SPAWNING (not attackable, no aggro) until the spell's SPAWN effect hits it
void World::castSpawnSpell(Entity& e, uint32_t spell, uint32_t nowMs) {
    e.unitFlags |= 0x2u;
    emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
    if (castSpell(e, spell, e.guid, nullptr, nowMs, false, 0) != 0 && (e.unitFlags & 0x2u)) {
        e.unitFlags &= ~0x2u;
        emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
    }
}

// ---------------------------------------------------------------- events
// Events the client needs for its state to be right (a damage number or a threat change that is lost does no harm; a death,
// the loot, a quest count or the XP does: the player would see a kill that never counted, or a corpse that cannot be looted).
static bool eventIsVital(uint8_t t) {
    return t == SimEvent::Death || t == SimEvent::Respawn || t == SimEvent::XpGain || t == SimEvent::LevelUp || t == SimEvent::LootReady ||
           t == SimEvent::Looted || t == SimEvent::ItemGained || t == SimEvent::ItemConsumed || t == SimEvent::QuestProgress || t == SimEvent::QuestComplete ||
           t == SimEvent::Appear || t == SimEvent::Vanish || t == SimEvent::Message || t == SimEvent::MonsterChat || t == SimEvent::UnitField;
}

void World::emit(uint8_t type, uint64_t a, uint64_t b, uint32_t spell, int32_t value, uint8_t school, uint8_t flags) {
    if (eventCount_ >= kMaxEvents || (eventCount_ >= kMaxEvents - kEventReserve && !eventIsVital(type))) { ++eventsDropped; return; }
    SimEvent& ev = events_[eventCount_++];
    ev = SimEvent();
    ev.type = type;
    ev.a = a;
    ev.b = b;
    ev.spell = spell;
    ev.value = value;
    ev.school = school;
    ev.flags = flags;
}

void World::emitText(uint8_t type, uint64_t a, const char* text) {
    if (eventCount_ >= kMaxEvents || (eventCount_ >= kMaxEvents - kEventReserve && !eventIsVital(type))) { ++eventsDropped; return; }
    SimEvent& ev = events_[eventCount_++];
    ev = SimEvent();
    ev.type = type;
    ev.a = a;
    if (text) {
        std::strncpy((char*)ev.text, text, sizeof(ev.text) - 1);
        ev.text[sizeof(ev.text) - 1] = 0;
    }
}

// ---------------------------------------------------------------- geometry / hostility
float World::distance(const Entity& a, const Entity& b) const {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool World::inMeleeRange(const Entity& a, const Entity& b) const {
    if ((a.entry == 15369 || b.entry == 15369) && kd_.ayaUp) return false;   // (Ayamiss in the air: out of reach - Kalimdor dungeons)
    // Companion swings must not hit through floors between tactical decisions.
    if (a.bot && (std::fabs(a.z - b.z) > 4.0f || !lineOfSight(a, b))) return false;
    return dist2d(a.x, a.y, b.x, b.y) <= kMeleeReach + a.boundingRadius + b.boundingRadius;
}

float World::meleeReachOf(const Entity& a, const Entity& b) const {
    // vMaNGOS Unit::GetCombatReachToTarget (no leeway): each combat reach floored at 1.5, plus
    // BASE_MELEERANGE_OFFSET, floored at ATTACK_DISTANCE. Creature chase closes to this; the swing
    // test above stays the looser bound, so a creature already inside it but outside authored reach
    // (Ayamiss landing 6.3 yd from her victim, reach 5.8) keeps coming instead of standing off.
    const float reach = std::max(1.5f, a.combatReach) + std::max(1.5f, b.combatReach) + 1.3333333f;
    return std::max(kMeleeReach, reach);
}

bool World::hostileTowards(const Entity& a0, const Entity& b0) const {
    if (a0.guid == b0.guid || a0.dead || b0.dead) return false;
    if (duelActive_ && duelPair(a0, b0)) return true;   // batch C2: a duel with a companion
    if (b0.standState == 7 && a0.objType == 3 && (b0.self || b0.bot)) return false;   // feigning death: no enemy sees it
    {   // batch J: a companion under a boss's mind control is the group's enemy (and nobody else's)
        const Entity& sa = sideOf(a0); const Entity& sb = sideOf(b0);
        const bool ta = turned(sa), tb = turned(sb);
        if (ta || tb) return (sa.self || sa.bot) && (sb.self || sb.bot) && ta != tb;
    }
    const Entity& a = sideOf(a0);   // (parity pass: a pet / totem is on its owner's side)
    const Entity& b = sideOf(b0);
    if (&a == &b) return false;
    if (a.flying || b.flying) return false;     // WoWVita step 5: on a flight path nothing fights
    if (unitImmune(a, b) || unitImmune(b, a)) return false;   // WoWVita step 6
    for (const auto& f : scriptFoes_)   // a script's two enemies (Silithus: the Hunter-Killer and Krug Skullsplit)
        if ((f.first == a.guid && f.second == b.guid) || (f.first == b.guid && f.second == a.guid)) return true;

    // WoWVita step 7: a creature whose faction has a reputation is hostile to the party at hostile or hated
    // (GetFactionReactionTo: at war, neutral at best)
    if ((b.self || b.bot) && a.objType == 3) { const int r = repReaction(a); if (r >= 0) return r <= 1; }
    if ((a.self || a.bot) && b.objType == 3) { const int r = repReaction(b); if (r >= 0) return r <= 1; }
    if (a.npcFlags & 3u) return false;          // gossip / quest NPCs are never hostile in this subset
    if (b.npcFlags & 3u) return false;
    if (a.faction == 0 || b.faction == 0) return false;
    return data_ && data_->hostile(a.faction, b.faction);
}

bool World::canAttack(const Entity& a, const Entity& b) const { return canAttackImpl(a, b, true); }
bool World::canCastOn(const Entity& a, const Entity& b) const { return canAttackImpl(a, b, false); }

bool World::canAttackImpl(const Entity& a0, const Entity& b0, bool attackerTargetable) const {
    if (a0.petKind == 4 || b0.petKind == 4) return false; // cosmetic companions never fight
    if (a0.flying || b0.flying) return false;     // WoWVita step 5
    if (b0.hidden) return false;                  // batch I: an invisible trigger is nobody's target
    if (a0.objType == 5 && !a0.owner) {   // GameObject::IsHostileTo (an object with no owner: a trap, a script's source)
        if (b0.objType == 5 || !b0.alive()) return false;
        if (!a0.faction) return true;   // (a wild object, no faction: hostile)
        return b0.faction && data_ && data_->attackable(a0.faction, b0.faction);
    }
    if (duelActive_ && duelPair(a0, b0) && a0.alive() && b0.alive()) return true;   // batch C2
    {   // batch J: a mind-controlled companion
        const Entity& sa = sideOf(a0); const Entity& sb = sideOf(b0);
        const bool ta = turned(sa), tb = turned(sb);
        if (ta || tb) return (sa.self || sa.bot) && (sb.self || sb.bot) && ta != tb && a0.alive() && b0.alive();
    }
    if (unitImmune(a0, b0) || (attackerTargetable && unitImmune(b0, a0))) return false;   // WoWVita step 6: evading, IMMUNE_TO_PLAYER / NPC, not attackable
    if (hostileTowards(a0, b0)) return true;
    const Entity& a = sideOf(a0);
    const Entity& b = sideOf(b0);
    if (&a == &b || ((a0.petOwner || b0.petOwner) && (a.self || a.bot) && (b.self || b.bot))) return false;   // (the party's pets)
    if (a.guid == b.guid || a.dead || b.dead) return false;
    // WoWVita step 7: a creature whose faction carries a reputation. vMaNGOS GetReactionTo (player ->
    // creature) is friendly unless At War is ticked for that faction, and IsValidAttackTarget refuses
    // when either reaction is better than neutral - so a neutral (or unfriendly) reputation NPC, the
    // Booty Bay / Gadgetzan / Timbermaw kind, cannot be attacked until the player ticks At War.
    // Hostile and hated standings carry At War with them (ReputationMgr sets it, the base flags of an
    // enemy capital do too), so r <= 1 stays attackable as before. A neutral creature with no
    // reputation faction at all (a wolf, a bat) falls through to the faction-template rule below.
    if ((b.self || b.bot) && a.objType == 3) { const int r = repReaction(a); if (r >= 0) return r <= 1 || repAtWar(a); }
    if ((a.self || a.bot) && b.objType == 3) { const int r = repReaction(b); if (r >= 0) return r <= 1 || repAtWar(b); }
    if (a.faction == 0 || b.faction == 0) return false;
    return data_ && data_->attackable(a.faction, b.faction);
}

int World::alivePartyMembers() const {
    int n = player_ && player_->alive() ? 1 : 0;
    for (Entity* b : bots_)
        if (b && b->alive()) ++n;
    return n;
}

int World::injuredPartyMembers(int belowPercent) const {
    int n = 0;
    auto hurt = [&](const Entity* e) {
        return e && e->alive() && e->maxHp && (int)(e->hp * 100 / (int32_t)e->maxHp) < belowPercent;
    };
    if (hurt(player_)) ++n;
    for (Entity* b : bots_) if (hurt(b)) ++n;
    return n;
}

float World::partyHealthFraction() const {
    int64_t hp = 0, max = 0;
    auto add = [&](const Entity* e) {
        if (!e || !e->alive()) return;
        hp += e->hp; max += e->maxHp;
    };
    add(player_);
    for (Entity* b : bots_) add(b);
    return max ? (float)hp / (float)max : 0.0f;
}

float World::lowestPartyHealthFraction(uint64_t* who) const {
    float best = 1.0f;
    uint64_t at = 0;
    auto add = [&](const Entity* e) {
        if (!e || !e->alive() || !e->maxHp) return;
        const float f = (float)e->hp / (float)e->maxHp;
        if (f < best) { best = f; at = e->guid; }
    };
    add(player_);
    for (Entity* b : bots_) add(b);
    if (who) *who = at;
    return best;
}

int World::nearbyHostileCount(const Entity& around, float range) const {
    int n = 0;
    for (const Entity& e : pool_)
        if (e.used && e.objType == 3 && e.alive() && hostileTowards(around, e) &&
            dist2d(around.x, around.y, e.x, e.y) <= range)
            ++n;
    return n;
}

uint64_t World::lowestHealthEnemy(const Entity& around, float range) const {
    uint64_t bestGuid = 0;
    int32_t bestHp = 0x7FFFFFFF;
    float bestD = 1e9f;
    for (const Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive() || !hostileTowards(around, e)) continue;
        const float d = dist2d(around.x, around.y, e.x, e.y);
        if (d > range) continue;
        if (e.hp < bestHp || (e.hp == bestHp && d < bestD)) { bestHp = e.hp; bestD = d; bestGuid = e.guid; }
    }
    return bestGuid;
}

// ---------------------------------------------------------------- threat
bool World::addThreat(Entity& target, uint64_t who, int32_t amount) {
    if (!who || amount <= 0 || target.dead) return false;
    for (uint8_t i = 0; i < target.threatCount; ++i)
        if (target.threat[i].who == who) {
            target.threat[i].value += amount;
            target.lastThreatMs = now_;
            return true;
        }
    if (target.threatCount < kMaxThreat) {
        target.threat[target.threatCount++] = Entity::ThreatEntry{who, amount};
        target.lastThreatMs = now_;
        return true;
    }
    // Replace the weakest entry if this one is stronger.
    uint8_t weakest = 0;
    for (uint8_t i = 1; i < target.threatCount; ++i)
        if (target.threat[i].value < target.threat[weakest].value) weakest = i;
    if (target.threat[weakest].value < amount) {
        target.threat[weakest] = Entity::ThreatEntry{who, amount};
        target.lastThreatMs = now_;
        return true;
    }
    return false;
}

int32_t World::threatOf(const Entity& target, uint64_t who) const {
    for (uint8_t i = 0; i < target.threatCount; ++i)
        if (target.threat[i].who == who) return target.threat[i].value;
    return 0;
}

// Unit::TauntApply: the creature turns on the taunter (not while feared or confused) and the taunter's threat is lifted to the current
// victim's for as long as the aura lasts (a temporary modifier on top of the real threat, taken back when it fades)
void World::tauntApply(Entity& target, Entity& taunter) {
    if (target.objType != 3 || !target.alive() || !taunter.alive()) return;
    if (target.victim == taunter.guid) return;
    const int32_t cur = target.victim ? threatOf(target, target.victim) : 0;   // (the victim it has now: before it turns)
    if (!hasAuraOfType(target, 7) && !hasAuraOfType(target, 5)) {   // (Nostalrius: the sheep / fear fix)
        target.victim = taunter.guid;
        target.target = taunter.guid;
    }
    addThreat(target, taunter.guid, 0);   // (AttackStart: a reference, if there was none)
    for (uint8_t i = 0; i < target.threatCount; ++i)
        if (target.threat[i].who == taunter.guid) {
            Entity::ThreatEntry& t = target.threat[i];
            if (cur > 0 && t.value < cur && t.temp == 0) { t.temp = cur - t.value; t.value = cur; }
            emit(SimEvent::ThreatChanged, taunter.guid, target.guid, 0, t.value);
            return;
        }
}

void World::tauntFadeOut(Entity& target, uint64_t taunter) {
    for (uint8_t i = 0; i < target.threatCount; ++i)
        if (target.threat[i].who == taunter && target.threat[i].temp) {
            target.threat[i].value = std::max(0, target.threat[i].value - target.threat[i].temp);
            target.threat[i].temp = 0;
            return;
        }
}

void World::taunt(Entity& target, uint64_t who) {
    int32_t top = 0;
    for (uint8_t i = 0; i < target.threatCount; ++i) top = std::max(top, target.threat[i].value);
    addThreat(target, who, top + 1 - threatOf(target, who));
    target.victim = who;
    target.target = who;
    emit(SimEvent::ThreatChanged, who, target.guid, 0, top + 1);
}

uint64_t World::highestThreatTarget(const Entity& e) const {
    uint64_t best = 0;
    int32_t bestV = -1;
    for (uint8_t i = 0; i < e.threatCount; ++i) {
        const Entity* who = entity(e.threat[i].who);
        if (!who || !who->alive()) continue;
        if (e.threat[i].value > bestV) { bestV = e.threat[i].value; best = e.threat[i].who; }
    }
    return best;
}

// parity audit F6: Unit::IsSecondaryThreatTarget - a hostile breakable-by-damage / confuse / fear aura (and Chromaggus' Time Lapse),
// or a totem other than Fire Nova / Magma / Searing / Stoneclaw
bool World::secondaryThreatTarget(const Entity& t) const {
    if (const UnitSpellState* st = spellStateIf(t))
        for (int i = 0; i < st->auraCount; ++i) {
            const EAura& a = st->auras[i];
            if (a.spell == 23310 || a.spell == 23312) return true;
            if (a.positive) continue;
            const SpellInfo* s = data_ ? data_->spellInfo(a.spell) : nullptr;
            if (s && (s->auraInterruptFlags & 0x2)) return true;
            for (int k = 0; k < 3; ++k)
                if ((a.effMask & (1 << k)) && (a.type[k] == 5 || a.type[k] == 7)) return true;
        }
    if (t.petKind == 3) {
        const CreatureTemplate* c = data_ ? data_->creature(t.entry) : nullptr;
        if (!c) return true;
        for (const char* n : {"Fire Nova", "Magma", "Searing", "Stoneclaw"})
            if (c->name.find(n) != std::string::npos) return false;
        return true;
    }
    return false;
}

// parity audit F6: Unit::SelectHostileTarget - the last living taunter first (GetTauntTarget), else
// ThreatContainer::selectNextVictim: down the threat list, highest first; a new target needs 110 % of the current
// victim's threat in melee reach, 130 % beyond it; second-choice targets only when nothing else is left
uint64_t World::selectNextVictim(const Entity& e) const {
    if (const UnitSpellState* st = spellStateIf(e))
        for (int i = st->auraCount - 1; i >= 0; --i)
            for (int k = 0; k < 3; ++k)
                if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == 11)
                    if (const Entity* tt = entity(st->auras[i].caster); tt && tt->alive() && !tt->flying && canAttack(e, *tt)) return tt->guid;
    if (!e.threatCount) return 0;
    uint8_t order[kMaxThreat];
    for (uint8_t i = 0; i < e.threatCount; ++i) order[i] = i;
    std::stable_sort(order, order + e.threatCount, [&](uint8_t a, uint8_t b) { return e.threat[a].value > e.threat[b].value; });
    const UnitSpellState* own = spellStateIf(e);
    const bool immobile = own && (own->rooted || own->stunned);
    int64_t curThreat = -1;
    for (uint8_t i = 0; i < e.threatCount; ++i)
        if (e.threat[i].who == e.victim) curThreat = e.threat[i].value;
    for (int attempt = 0; attempt < 2; ++attempt) {
        int64_t cur = curThreat;   // (-1: no current victim to compare with)
        for (uint8_t j = 0; j < e.threatCount; ++j) {
            const auto& r = e.threat[order[j]];
            const Entity* t = entity(r.who);
            const bool isCur = r.who == e.victim;
            if (!t || !t->alive() || t->flying || !canAttack(e, *t)) { if (isCur) cur = -1; continue; }
            if (!attempt && (secondaryThreatTarget(*t) || (immobile && !inMeleeRange(e, *t)))) { if (isCur) cur = -1; continue; }
            if (cur < 0) return r.who;
            if (isCur || (int64_t)r.value * 10 <= cur * 11) return e.victim;
            if ((int64_t)r.value * 10 > cur * 13 || inMeleeRange(e, *t)) return r.who;
        }
    }
    return 0;
}

void World::updateThreatDecay(uint32_t nowMs) {
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3) continue;
        uint8_t out = 0;
        for (uint8_t i = 0; i < e.threatCount; ++i) {
            const Entity* who = entity(e.threat[i].who);
            if (!who || !who->alive() || dist2d(e.x, e.y, who->x, who->y) > 60.0f) continue;
            e.threat[out++] = e.threat[i];
        }
        e.threatCount = out;
        // A creature that has been out of combat for a while forgets its table.
        if (!e.victim && nowMs - e.lastDamageMs > 8000) e.threatCount = 0;
    }
}

// ---------------------------------------------------------------- position
void World::applyGround(Entity& e) {
    if (e.flying || e.scriptFly || e.tramRide) return;
    // (the game's ground: units keep their feet on it as they walk - without it a follower kept the height it started at and
    // floated or sank as the land rose and fell)
    if (std::fabs(e.x - e.groundQx) < 0.4f && std::fabs(e.y - e.groundQy) < 0.4f) return;
    float groundZ = e.z;
    const bool haveGround = groundFn_ && groundFn_(e.x, e.y, e.z, &groundZ);
    // Swimming (PARITY_GAPS swim row, the part the pack already carries): a swim-capable unit - static
    // CAN_SWIM / AQUATIC / AMPHIBIOUS from CSTF, a pet (Creature::CanSwim: pets always), a companion -
    // floats with its feet 1.45 yd under the surface (W3D_SWIM_DEPTH, the player's own float line)
    // instead of snapping to the bottom or keeping its shore height across deep water. Only inside the
    // surface band: a fish spawned deep keeps its depth (vertical pursuit is still out), a unit on a
    // bridge above the water is not pulled down, and shallow water still walks the bottom. The player
    // is the client's own swim physics and is never lifted here. Magma/slime do not float anyone.
    if (!e.self && liquidInfo) {
        const uint32_t sf1 = data_ ? data_->staticFlags1(e.entry) : 0;
        const bool waterbound = e.objType == 3 && !e.bot && !e.petOwner && data_ && !(data_->inhabitType(e.entry) & 5);   // INHABIT_WATER only
        const bool canSwim = e.bot || e.petOwner || (sf1 & 0x100C0000u) != 0 || waterbound;
        float level = 0;
        uint8_t flags = 0xFF;
        if (canSwim && liquidInfo(e.x, e.y, e.z + 2.0f, &level, &flags) && flags != 0xFF && (flags & 0x03) <= 1) {
            const float swimZ = level - 1.45f;
            if (waterbound && haveGround && swimZ > groundZ) {   // a swimmer moves freely between the sea floor and its float line (vertical pursuit)
                e.z = std::min(swimZ, std::max(groundZ, e.z));
                e.groundQx = e.x; e.groundQy = e.y;
                return;
            }
            if (e.z >= swimZ - 2.0f && e.z <= level + 0.5f && (!haveGround || swimZ > groundZ)) {
                e.z = swimZ;
                e.groundQx = e.x; e.groundQy = e.y;
                return;
            }
            if (haveGround && swimZ > groundZ) return;   // deep water, below the band: keep depth, do not sink to the bottom
        }
    }
    if (haveGround) { e.z = groundZ; e.groundQx = e.x; e.groundQy = e.y; }
}

// The water over the ground at a point: the surface (liquidInfo, water and ocean only) minus the ground (groundFn_), from the
// feet's height. 0 where it is dry, where the map has nothing, or where the liquid is lava / slime.
float World::waterDepthAt(float x, float y, float z) const {
    if (!liquidInfo || !groundFn_) return 0.0f;
    float level = 0.0f, ground = z;
    uint8_t flags = 0xFF;
    if (!liquidInfo(x, y, z + 2.0f, &level, &flags) || flags == 0xFF || (flags & 0x03) > 1) return 0.0f;
    if (!groundFn_(x, y, z, &ground)) return 0.0f;
    return std::max(0.0f, level - ground);
}

float World::creatureWaterDepth(Entity& e, float x, float y) {
    if (std::fabs(x - e.wetQx) >= 0.4f || std::fabs(y - e.wetQy) >= 0.4f) {
        e.wetQdepth = waterDepthAt(x, y, e.z);
        e.wetQx = x; e.wetQy = y;
    }
    return e.wetQdepth;
}

// vMaNGOS walks a creature on the navmesh of what it inhabits: INHABIT_GROUND only (no CanSwim) never leaves the walkable
// ground for water deeper than Unit::GetMinSwimDepth (1.5 yd), INHABIT_WATER only (no CanWalk, no CanFly) never leaves the
// water. A creature that already stands in the wrong place (spawned, knocked, summoned there) may step out.
bool World::waterBlocksStep(Entity& e, float nx, float ny) {
    if (e.objType != 3 || e.bot || e.self || e.petOwner || e.tramRide || e.scriptFly || !data_ || !liquidInfo || !groundFn_) return false;
    const uint8_t inh = data_->inhabitType(e.entry);
    const bool landOnly = !(inh & 2), waterOnly = !(inh & 5);
    if (!landOnly && !waterOnly) return false;
    const float nextDepth = waterDepthAt(nx, ny, e.z);
    if (landOnly) return nextDepth >= 1.5f && waterDepthAt(e.x, e.y, e.z) < 1.5f;
    return nextDepth < 0.5f && waterDepthAt(e.x, e.y, e.z) >= 0.5f;
}

// Unit::IsInAccessablePlaceFor, negated: a target in the water is only for a creature that CanSwim, one on land only for a
// creature that CanWalk or CanFly (so a shark ignores the shore and a wolf ignores the swimmer, whatever the range).
// Only a creature of a restricted type asks the map at all.
bool World::inaccessibleFor(const Entity& c, const Entity& t) const {
    if (c.objType != 3 || c.bot || c.self || c.petOwner || !data_ || !liquidInfo || !groundFn_) return false;
    const uint8_t inh = data_->inhabitType(c.entry);
    const bool noSwim = !(inh & 2), noLand = !(inh & 5);
    if (!noSwim && !noLand) return false;
    const bool inWater = waterDepthAt(t.x, t.y, t.z) >= 0.3f;   // (Unit::IsInWater: the feet under the surface)
    return inWater ? noSwim : noLand;
}

// A flyer (CanFly) or a swimmer chasing climbs or sinks toward the target's height at its own speed (the vMaNGOS chase
// moves in 3D for them); the swimmer stays between the sea floor and its float line.
void World::moveZToward(Entity& e, float tz) {
    if (!e.scriptFly && !(e.objType == 3 && !e.bot && !e.petOwner && data_ && !(data_->inhabitType(e.entry) & 5))) return;
    const float step = std::max(0.0f, e.speed) * ((float)kSimStepMs / 1000.0f) * stepMul_;
    float nz = e.z + std::max(-step, std::min(step, tz - e.z));
    if (!e.scriptFly && liquidInfo && groundFn_) {
        float level = 0.0f, ground = nz;
        uint8_t flags = 0xFF;
        if (liquidInfo(e.x, e.y, e.z + 2.0f, &level, &flags) && flags != 0xFF && (flags & 0x03) <= 1 && groundFn_(e.x, e.y, e.z, &ground))
            nz = std::max(ground, std::min(level - 1.45f, nz));
    }
    e.z = nz;
}

void World::setPosition(Entity& e, float x, float y, float z, float o) {
    e.x = x; e.y = y; e.z = z; e.o = o;
    e.netMoveSpeed = 0;
    e.netMoveState = 0;
    if (!e.self && !e.bot) { e.homeX = x; e.homeY = y; e.homeZ = z; e.homeO = o; }
}

void World::moveEntity(Entity& e, float tx, float ty, uint32_t nowMs, float stopAt) {
    (void)nowMs;
    e.moveX = tx;
    e.moveY = ty;
    e.moveStopAt = stopAt;
    e.moving = true;
    e.moveTargetValidUntil = now_ + 2000;
}

void World::placeEntity(Entity& e, float x, float y, float z) {
    e.x = x; e.y = y; e.z = z;
    e.moving = false;
    e.netMoveSpeed = 0;
    e.netMoveState = 0;
    applyGround(e);
}

void World::moveToward(Entity& e, float tx, float ty, uint32_t nowMs, float stopAt) {
    const float dx = tx - e.x, dy = ty - e.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d <= stopAt || d < 0.01f) { e.moving = false; e.netMoveSpeed = 0; return; }
    float speed = e.speed;
    // Unit::UpdateSpeed(MOVE_RUN): a hurt creature slows down (not a pet, a world boss or NO_WOUNDED_SLOWDOWN 0x40)
    const bool evadingHome = brains_.count(e.guid) && brains_.at(e.guid).evading;   // parity audit N6: HEALTHLESS clears for the run home
    if (e.objType == 3 && !e.bot && !e.self && !e.petOwner && e.rank != 3 && e.maxHp && useSpellEngine() && !evadingHome &&
        !(data_ && (data_->staticFlags2(e.entry) & 0x40u))) {
        const float pct = (float)e.hp / (float)e.maxHp;
        speed *= pct < 0.06f ? 0.5f : pct < 0.11f ? 0.6f : pct < 0.16f ? 0.7f : 1.0f;   // (Creature::Update: under 16, 11, 6 %)
    }
    const float step = speed * ((float)kSimStepMs / 1000.0f) * stepMul_;
    const float k = std::min(1.0f, step / d);
    float nx = e.x + dx * k, ny = e.y + dy * k;
    if (wallFn && (e.objType == 3 || e.bot) && !e.flying) wallFn(e.x, e.y, e.z, &nx, &ny);   // (batch A: they slide along walls)
    if (e.objType == 3 && waterBlocksStep(e, nx, ny)) {   // INHB: the shoreline - a ground creature does not wade into deep water, a fish does not beach
        e.netMoveSpeed = 0;
        e.moving = false;
        return;
    }
    e.netMoveSpeed = speed;
    e.netMoveRun = speed >= 4.5f;
    e.x = nx;
    e.y = ny;
    e.o = angleTo(e.x, e.y, tx, ty);
    e.moving = true;
    (void)nowMs;
    applyGround(e);
}

// ---------------------------------------------------------------- combat actions
bool World::startAttack(Entity& actor, uint64_t targetGuid, uint32_t nowMs) {
    if (!actor.alive()) return false;
    Entity* t = entity(targetGuid);
    if (!t || !t->alive() || t->guid == actor.guid) return false;
    if (actor.standState && (actor.self || actor.bot)) setStandState(actor, 0);   // (bug pass: attacking stands you up)
    if ((actor.self || actor.bot) && !flightActive_ && useSpellEngine()) dismount(actor, nowMs);   // starting an attack while mounted: down you come
    if (actor.bot || actor.self) {
        if (!canAttack(actor, *t)) return false;
        if (useSpellEngine()) removeAurasByInterrupt(actor, 0x1000u);   // AURA_INTERRUPT_FLAG_MELEE_ATTACK (stealth, food ...)
    }
    actor.victim = t->guid;
    actor.target = t->guid;
    if (!actor.nextSwingMs) actor.nextSwingMs = now_ + kSwingWindupMs;
    addThreat(*t, actor.guid, 1);
    if (t->victim == 0) {
        t->victim = actor.guid;
        t->target = actor.guid;
        if (t->objType == 3) t->aiState = 1;
    }
    emit(SimEvent::AttackStarted, actor.guid, t->guid, 0, 0);
    return true;
}

void World::stopAttack(Entity& actor, uint32_t nowMs) {
    (void)nowMs;
    if (!actor.victim) return;
    emit(SimEvent::AttackStopped, actor.guid, actor.victim, 0, 0);
    actor.victim = 0;
    actor.target = 0;
}

uint32_t World::cooldownLeft(const Entity& e, uint32_t spell, uint32_t nowMs) const {
    for (uint8_t i = 0; i < e.cooldownCount; ++i)
        if (e.cooldowns[i].spell == spell)
            return e.cooldowns[i].endMs > nowMs ? e.cooldowns[i].endMs - nowMs : 0;
    return 0;
}

bool World::knowsSpell(const Entity& e, uint32_t spell) const {
    for (uint8_t i = 0; i < e.spellCount; ++i)
        if (e.spells[i] == spell) return true;
    return false;
}

bool World::hasAura(const Entity& e, uint32_t spell) const {   // (the old aura list, or the spell engine's)
    for (uint8_t i = 0; i < e.auraCount; ++i)
        if (e.auras[i].spell == spell) return true;
    return hasAuraFrom(e, spell);
}

void World::addAura(Entity& e, const Aura& a) {
    for (uint8_t i = 0; i < e.auraCount; ++i)
        if (e.auras[i].spell == a.spell) {
            e.auras[i] = a;
            emit(SimEvent::AuraApplied, e.guid, a.caster, a.spell, (int32_t)(a.endMs - now_), a.school, i);
            return;
        }
    if (e.auraCount >= kMaxAuras) e.auraCount = kMaxAuras - 1;   // replace the last one
    const uint8_t slot = e.auraCount;
    e.auras[e.auraCount++] = a;
    emit(SimEvent::AuraApplied, e.guid, a.caster, a.spell, (int32_t)(a.endMs - now_), a.school, slot);
}

void World::removeAura(Entity& e, int index) {
    if (index < 0 || index >= e.auraCount) return;
    emit(SimEvent::AuraRemoved, e.guid, 0, e.auras[index].spell, index);
    for (int i = index; i + 1 < e.auraCount; ++i) e.auras[i] = e.auras[i + 1];
    --e.auraCount;
}

bool World::tryCast(Entity& actor, uint32_t spellId, uint64_t targetGuid, uint32_t nowMs) {
    if (!data_ || !actor.alive()) return false;
    const SpellDef* s = data_->spell(spellId);
    if (!s) return false;
    if (actor.castSpell) { emit(SimEvent::CastFailed, actor.guid, 0, spellId, 0, 0, 1); return false; }
    if (actor.gcdEndMs > nowMs && s->kind != SpellKind::Melee) {
        emit(SimEvent::CastFailed, actor.guid, 0, spellId, 0, 0, 2);
        return false;
    }
    if (cooldownLeft(actor, spellId, nowMs) > 0) {
        emit(SimEvent::CastFailed, actor.guid, 0, spellId, 0, 0, 3);
        return false;
    }
    if (s->powerCost > 0) {
        if (actor.power < (int32_t)s->powerCost) {
            emit(SimEvent::CastFailed, actor.guid, 0, spellId, 0, 0, 4);
            return false;
        }
    }
    Entity* target = entity(targetGuid);
    if (s->friendly) {
        if (!target || !target->alive() || !(target->self || target->bot)) target = &actor;
        if (!target->alive()) {
            emit(SimEvent::CastFailed, actor.guid, targetGuid, spellId, 0, 0, 5);
            return false;
        }
    } else if (s->kind == SpellKind::Buff) {
        target = &actor;   // self buffs in this subset (Battle Shout): never on the selected enemy
    } else if (s->kind == SpellKind::Taunt) {
        if (!target) target = &actor;
    }
    if (!target) {
        emit(SimEvent::CastFailed, actor.guid, targetGuid, spellId, 0, 0, 6);
        return false;
    }
    const float maxRange = s->maxRange > 0 ? s->maxRange : kMeleeReach;
    const float d = dist2d(actor.x, actor.y, target->x, target->y);
    if (d > maxRange + target->boundingRadius || d < s->minRange) {
        emit(SimEvent::CastFailed, actor.guid, target->guid, spellId, 0, 0, 7);
        return false;
    }
    if (!s->friendly && s->kind != SpellKind::Buff && s->kind != SpellKind::Heal &&
        !canAttack(actor, *target) && !target->self && !target->bot) {
        emit(SimEvent::CastFailed, actor.guid, target->guid, spellId, 0, 0, 8);
        return false;
    }

    if (s->powerCost > 0) {
        actor.power -= (int32_t)s->powerCost;
        emit(SimEvent::PowerChanged, actor.guid, 0, 0, actor.power);
    }
    const uint32_t cd = s->cooldownMs ? s->cooldownMs : s->categoryCooldownMs;
    if (cd) {
        bool stored = false;
        for (uint8_t i = 0; i < actor.cooldownCount; ++i)
            if (actor.cooldowns[i].spell == spellId) {
                actor.cooldowns[i].endMs = nowMs + cd;
                actor.cooldowns[i].lengthMs = cd;
                stored = true;
            }
        if (!stored && actor.cooldownCount < kMaxCooldowns)
            actor.cooldowns[actor.cooldownCount++] = Cooldown{spellId, nowMs + cd, cd};
    }
    if (s->kind != SpellKind::Melee && spellId != 6603) actor.gcdEndMs = nowMs + kGcdMs;

    actor.castTarget = target->guid;
    actor.target = target->guid;
    if (s->castMs > 0) {
        actor.castSpell = spellId;
        actor.castStartMs = nowMs;
        actor.castEndMs = nowMs + s->castMs;
        actor.castInterruptible = actor.objType == 3 ? 1 : 0;
        emit(SimEvent::CastStarted, actor.guid, target->guid, spellId, (int32_t)s->castMs, s->school);
        return true;
    }
    actor.castSpell = spellId;
    actor.castStartMs = nowMs;
    actor.castEndMs = nowMs;
    finishCast(actor, nowMs);
    return true;
}

void World::cancelCast(Entity& e, uint8_t reason, uint32_t nowMs) {
    if (!e.castSpell) return;
    emit(SimEvent::CastFailed, e.guid, e.castTarget, e.castSpell, reason, 0, 0);
    e.castSpell = 0;
    e.castEndMs = e.castStartMs = 0;
    e.castTarget = 0;
    (void)nowMs;
}

void World::finishCast(Entity& e, uint32_t nowMs) {
    (void)nowMs;
    const uint32_t spellId = e.castSpell;
    const uint64_t targetGuid = e.castTarget;
    e.castSpell = 0;
    e.castEndMs = e.castStartMs = 0;
    e.castTarget = 0;
    const SpellDef* s = data_ ? data_->spell(spellId) : nullptr;
    if (!s) { emit(SimEvent::CastFailed, e.guid, 0, spellId, 0, 0, 9); return; }
    Entity* t = entity(targetGuid);
    if ((!t || !t->alive()) && s->friendly) t = &e;
    if (!t || (!t->alive() && s->kind != SpellKind::Buff)) {
        emit(SimEvent::CastFailed, e.guid, targetGuid, spellId, 0, 0, 10);
        return;
    }
    emit(SimEvent::CastFinished, e.guid, t->guid, spellId, 0, s->school);

    switch (s->kind) {
        case SpellKind::Melee:
        case SpellKind::Damage: {
            const float scale = companionPower(e);
            int32_t dmg = (int32_t)(rng_.range(s->amountMin, s->amountMax) * scale);
            // WoWVita: an area spell hits everything that may be attacked around its target (around the caster when it is a
            // melee-range one: Thunder Clap, Consecration, Arcane Explosion ...); the crowd-control mark is spared
            if (s->radius > 0.0f) {
                const Entity& c = s->maxRange <= 6.0f ? e : *t;
                const float cx = c.x, cy = c.y;
                for (Entity& o : pool_) {
                    if (!o.used || &o == t || !o.alive() || o.objType != 3 || o.guid == ccGuid) continue;
                    if (!canAttack(e, o) || dist2d(cx, cy, o.x, o.y) > s->radius + o.boundingRadius) continue;
                    applyDamage(e, o, (int32_t)(rng_.range(s->amountMin, s->amountMax) * scale), spellId, s->school, now_);
                    if (s->threatBonus) addThreat(o, e.guid, s->threatBonus);
                }
                if (t->guid == ccGuid || (&c == &e && dist2d(cx, cy, t->x, t->y) > s->radius + t->boundingRadius)) break;
            }
            applyDamage(e, *t, dmg, spellId, s->school, now_);
            if (s->threatBonus) addThreat(*t, e.guid, s->threatBonus);
            if (s->startsAutoAttack) startAttack(e, t->guid, now_);
            break;
        }
        case SpellKind::Heal:
            applyHeal(e, *t, (int32_t)(rng_.range(s->amountMin, s->amountMax) * companionPower(e)), spellId, now_);
            break;
        case SpellKind::Dot: {
            Aura a;
            a.spell = spellId;
            a.caster = e.guid;
            a.kind = (uint8_t)SpellKind::Dot;
            a.school = s->school;
            a.amount = (int32_t)(rng_.range(s->amountMin, s->amountMax) * companionPower(e));
            a.endMs = now_ + s->durationMs;
            a.nextTickMs = now_ + (s->tickMs ? s->tickMs : 2000);
            addAura(*t, a);
            break;
        }
        case SpellKind::Buff: {
            Aura a;
            a.spell = spellId;
            a.caster = e.guid;
            a.kind = (uint8_t)SpellKind::Buff;
            a.school = s->school;
            a.endMs = s->durationMs ? now_ + s->durationMs : 0;
            a.nextTickMs = 0;
            addAura(*t, a);
            break;
        }
        case SpellKind::Taunt:
            taunt(*t, e.guid);
            break;
        case SpellKind::Interrupt:
            if (t->castSpell) {
                cancelCast(*t, 35, now_);   // SPELL_FAILED_INTERRUPTED
                emit(SimEvent::Message, e.guid, t->guid, spellId, 0);
            }
            break;
    }
}

void World::applyDamage(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint8_t school, uint32_t nowMs) {
    if (!dst.alive() || amount <= 0 || (dst.self && playerInvulnerable_)) return;
    if (scourgeDamageGate(src, dst)) return;   // NecroticShard::DamageTaken: only its own faction hurts it
    // pack4: npc_eris_havenfire_peasantAI::DamageTaken - an archer's hit on a peasant is urand(80, 105), whatever it rolled
    if (ekq_.eris.active && src.entry == 14489 && (dst.entry == 14484 || dst.entry == 14485)) amount = 80 + (int32_t)rng_.below(26);
    if (spell != 27965 && hasAuraFrom(dst, 27827)) return;   // Spirit of Redemption: blows do nothing either (SpellCaster: no damage under 27827)
    int32_t dmg = amount;
    if (school == 0) {   // SpellCaster::CalcArmorReducedDamage: armor / (armor + 85 * level + 400), at most 75 %, rounded down;
        // the attacker's MOD_TARGET_RESISTANCE on physical lowers the armor
        const float ar = std::max(0.0f, (float)dst.armor + auraTypeSum(src, 123, 1));
        if (ar > 0) dmg = (int32_t)((float)dmg - (float)dmg * std::min(0.75f, ar / (ar + 85.0f * (float)src.level + 400.0f)));
    }
    if (dmg < 1) dmg = 1;
    if (inst_.map == 531 && dst.objType == 3 && &src != &dst && aqDamage(src, dst, dmg, spell, school, nowMs)) return;   // (AQ: immunities, Viscidus)
    if (UnitSpellState* ss = spellStateIf(dst) ? &spellState(dst) : nullptr) {   // SPLIT_DAMAGE_FLAT (Blessing of Sacrifice): the paladin takes it instead
        for (int i = 0; i < ss->auraCount && dmg > 0; ++i)
            for (int k = 0; k < 3 && dmg > 0; ++k) {
                EAura& a = ss->auras[i];
                if (!(a.effMask & (1 << k)) || a.type[k] != 153 || !(a.misc[k] & (1 << std::min<uint8_t>(school, 6))) || a.amount[k] <= 0) continue;
                Entity* cs = entity(a.caster);
                if (!cs || cs == &dst || !cs->alive() || (cs->self && playerInvulnerable_)) continue;
                const int32_t sp = std::min(dmg, a.amount[k]);
                a.amount[k] -= sp;
                dmg -= sp;
                if (a.amount[k] <= 0) a.endMs = nowMs;
                cs->hp -= sp;
                emit(SimEvent::Damage, src.guid, cs->guid, spell, sp, school);
                if (cs->hp <= 0) { cs->hp = 0; onDeath(*cs, src, nowMs); }
            }
        if (dmg <= 0) return;
    }
    if (dst.distractMs) { if (dst.stunnedUntilMs == dst.distractMs) dst.stunnedUntilMs = 0; dst.distractMs = 0; }   // (a distracted creature that is hit)
    const bool preventedByThekal = inst_.map == 309 && ekDamage5(src, dst, dmg, nowMs);
    if (dst.objType == 3 && !dst.self && !dst.bot) {   // Creature::CountDamageTaken (Unit::DealDamage): from a player, its pet, or itself
        const Entity& side = sideOf(src);
        if (side.self || side.bot || &src == &dst) dst.playerDmgTaken += (uint32_t)dmg; else dst.otherDmgTaken += (uint32_t)dmg;
        if ((side.self || side.bot) && &src != &dst) dst.partyTapped = true;   // N11: self-damage alone taps for nobody
    }
    dst.hp -= dmg;
    if (dst.self && testUnkillable_ && dst.hp < 1) dst.hp = 1;   // (the tests: a player who cannot die)
    if (inst_.map == 531 && dst.objType == 3) aqDamageTaken(dst, dmg, nowMs);   // (the twins: one health)
    dst.lastDamageMs = nowMs;
    dst.incomingDamage = std::min<int32_t>(dst.incomingDamage + dmg, 100000);
    if (dst.powerType == 1 && dst.alive() && !inEngineDamage_) {   // rage from being hit (engineDamage does it itself in rageFromDamage)
        if (useSpellEngine()) rageFromDamage(dst, dmg, false);   // Player::RewardRage: damage / conversion * 2.5
        else dst.power = std::min<int32_t>(dst.power + 5, (int32_t)dst.maxPower);
    }
    emit(SimEvent::Damage, src.guid, dst.guid, spell, dmg, school);
    // vMaNGOS Unit::RollDazeOutcome: damaging rear melee hits by unowned creatures.
    if (useSpellEngine() && &src != &dst && !(dst.self && flightActive_)) {
        if ((dst.self || dst.bot) && dst.hp <= 0) dismount(dst, nowMs);
        else if (dst.hp > 0 && !spell && src.objType == 3 && !src.self && !src.bot &&
                 !src.playerLike && !src.petOwner && !src.charmedBy && !(dst.self && testUnkillable_) &&
                 (src.x-dst.x)*std::cos(dst.o) + (src.y-dst.y)*std::sin(dst.o) < 0.0f) {
            const float base = dst.level < 30 ? 0.65f * dst.level + 0.5f : 20.0f;
            const float chance = std::max(0.0f, std::min(40.0f, base +
                (float(src.level * 5) - float(defenseSkillOf(dst))) * 0.2f));
            if (rng_.below(10000) < chance * 100.0f && data_ && data_->spellInfo(1604)) {
                // Let the Daze spell's dispel-mechanic effect determine mount removal.
                castSpell(src, 1604, dst.guid, nullptr, nowMs, true, 0);
            }
        }
    }
    if (preventedByThekal) return;   // (Zul'Gurub: feign death instead of dying)
    durabilityCombatRoll(src, dst);   // WoWVita: a point of wear now and then
    if (dst.hp <= 0) {
        dst.hp = 0;
        const SpellInfo* ks = spell && data_ ? data_->spellInfo(spell) : nullptr;
        noDurabilityDeath_ = ks && (ks->attrEx3 & 0x20u);   // SPELL_ATTR_EX3_NO_DURABILITY_LOSS (Unit::Kill)
        onDeath(dst, src, nowMs);
        noDurabilityDeath_ = false;
        return;
    }
    if (dst.objType == 3) critterHit(dst, src, nowMs);
    if (dst.objType == 3 && src.guid) {
        float threat = (float)dmg;
        if (spell && data_) { auto th = data_->spellThreat.find(spell); if (th != data_->spellThreat.end()) threat *= th->second.second; }   // spell_threat multiplier
        // the attacker's threat modifiers: stance / form / aura by school, then the spell's SPELLMOD_THREAT
        if (const UnitSpellState* ts = spellStateIf(src)) threat *= ts->threatSchool[std::min<uint8_t>(school, 6)];
        if (spell && engineChar(src))
            if (const SpellInfo* si = data_ ? data_->spellInfo(spell) : nullptr) threat = applySpellMod(src, *si, 2, threat);
        addThreat(dst, src.guid, std::max(1, (int32_t)threat));
        if (!dst.victim && dst.reactState != 0 && canAttack(dst, src)) {   // REACT_PASSIVE never fights back
            dst.victim = src.guid;
            dst.target = src.guid;
            dst.aiState = 1;
        }
    }
    // A unit that is hit by a spell interrupts its own creature filler cast.
    if (dst.objType == 3 && dst.castSpell && dst.castInterruptible) cancelCast(dst, 35, nowMs);
}

void World::threatAssist(Entity& helper, Entity& helped, float threat, const SpellInfo* sp) {
    if (sp && (sp->attrEx4 & 0x8)) return;   // SPELL_ATTR_EX4_NO_HELPFUL_THREAT
    int n = 0;
    for (Entity& e : pool_) if (e.used && e.objType == 3 && !e.dead && (threatOf(e, helped.guid) > 0 || e.victim == helped.guid)) ++n;
    if (!n) return;
    threat /= (float)n;
    if (const UnitSpellState* ts = spellStateIf(helper)) threat *= ts->threatSchool[sp ? std::min<uint32_t>(sp->school, 6) : 0];   // Unit::ApplyTotalThreatModifier
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && !e.dead && (threatOf(e, helped.guid) > 0 || e.victim == helped.guid)) addThreat(e, helper.guid, std::max(1, (int32_t)threat));
}

void World::applyHeal(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint32_t nowMs) {
    if (!dst.alive() || amount <= 0) return;
    const int32_t before = dst.hp;
    dst.hp = std::min<int32_t>(dst.hp + amount, (int32_t)dst.maxHp);
    const int32_t healed = dst.hp - before;
    emit(SimEvent::Heal, src.guid, dst.guid, spell, healed, 0);
    // Healing threat (Spell::EffectHeal): half of the effective heal times the spell's threat multiplier, split over what hates the target
    const SpellInfo* hs = spell && data_ ? data_->spellInfo(spell) : nullptr;
    float th = healed * 0.5f;
    if (spell && data_) { auto it = data_->spellThreat.find(spell); if (it != data_->spellThreat.end()) th *= it->second.second; }
    threatAssist(src, dst, th, hs);
    (void)nowMs;
}

// #204: online, a swing or shot at a target more than 90 degrees off the player's facing is held and
// answered with SMSG_ATTACKSWING_BADFACING (the client then turns to the target). The player's facing is
// the client's, so the sim must not turn the player itself - companions and creatures face their target.
bool World::facingOk(const Entity& e, const Entity& t) const {
    float diff = e.o - std::atan2(t.y - e.y, t.x - e.x);
    while (diff > 3.14159265f) diff -= 6.2831853f;
    while (diff < -3.14159265f) diff += 6.2831853f;
    return std::fabs(diff) <= 1.5707963f;
}

void World::noteBadFacing(Entity& e, Entity& t, uint32_t nowMs) {
    UnitSpellState& st = spellState(e);
    if (st.badFacingMs && nowMs - st.badFacingMs < 1000) return;   // held every tick; tell the client once a second
    st.badFacingMs = nowMs ? nowMs : 1;
    emit(SimEvent::AttackError, e.guid, t.guid, 0, 0x146);   // SMSG_ATTACKSWING_BADFACING
}

void World::resolveSwing(Entity& a, Entity& b, uint32_t nowMs) {
    if (!a.alive() || !b.alive()) { a.victim = 0; return; }
    if (!inMeleeRange(a, b)) return;
    if (a.stunnedUntilMs > nowMs) return;
    if (!a.self) a.o = angleTo(a.x, a.y, b.x, b.y);
    a.nextSwingMs = nowMs + a.attackMs;
    if (a.objType == 3 && (a.virtInfo[1][0] & 0xFF) == 2) {   // the off hand due within 200 ms waits it out
        UnitSpellState& ast = spellState(a);
        if (ast.nextOffSwingMs && ast.nextOffSwingMs < nowMs + 200) ast.nextOffSwingMs = nowMs + 200;
    }
    if (useSpellEngine() && b.self) {   // WoWVita steps 2-3: the 1.12 attack table against the player's skills and stats
        meleeHit(a, b, rollMeleeDamage(a), nullptr, 0, nowMs);
        return;
    }
    if ((int32_t)rng_.below(100) < kMissChancePct) {
        emit(SimEvent::Damage, a.guid, b.guid, 0, 0, 0, 1);   // miss
        return;
    }
    int32_t dmg = rollMeleeDamage(a);
    if (a.petHunter) dmg = (int32_t)((float)dmg * petHappinessDamage(a));   // batch E
    const bool crit = (int32_t)rng_.below(100) < kCritChancePct;
    if (crit) dmg *= 2;
    applyDamage(a, b, dmg, 0, 0, nowMs);
    if (a.powerType == 1 && a.alive())   // rage from landing a swing
        a.power = std::min<int32_t>(a.power + 12, (int32_t)a.maxPower);
    if (crit) {
        // Mark the last damage event as a critical for the HUD.
        for (int i = eventCount_ - 1; i >= 0; --i)
            if (events_[i].type == SimEvent::Damage && events_[i].a == a.guid && events_[i].b == b.guid) {
                events_[i].flags |= 2;
                break;
            }
    }
}

void World::onDeath(Entity& e, Entity& killer, uint32_t nowMs) {
    if (e.objType == 3) {   // batch H: a creature that cannot die (a script's invincibility: Majordomo yields at 1 %)
        auto bi = brains_.find(e.guid);
        if (bi != brains_.end() && bi->second.invincibleHp) { e.hp = (int32_t)bi->second.invincibleHp; e.dead = false; return; }
    }
    if (duelActive_ && duelPair(e, killer)) {   // batch C2: a duel ends at 1 health, not in death
        e.hp = 1;
        e.dead = false;
        endDuel(&killer, &e, 0, nowMs);
        return;
    }
    if (e.objType == 3 && canFlyE(e) && e.scriptFly && groundFn_) {   // Creature::SetDeathState: a flyer's corpse falls to the ground (FallGround)
        float gz = e.z;
        if (groundFn_(e.x, e.y, e.z, &gz) && gz < e.z) e.z = gz;
        e.scriptFly = false;
        e.groundQx = e.x; e.groundQy = e.y;
    }
    if (e.charmedBy) charmRemoved(e, nowMs);   // (a mind-controlled creature: its own again, then dead)
    if ((e.self || e.bot) && trySelfResurrect(e, nowMs)) return;
    const bool dragonEmeriss = (e.self || e.bot) && hasAuraFrom(e, 24906), dragonMark = (e.self || e.bot) && hasAuraFrom(e, 25042);   // (the Dragons of Nightmare: what they leave on the dead)
    if (auto it = spellState_.find(e.guid); it != spellState_.end() && player_)   // (Kalimdor audit) SPELL_AURA_CHANNEL_DEATH_ITEM:
        for (int i = 0; i < it->second.auraCount; ++i)                                 // dying under it, the caster gets the item
            for (int k = 0; k < 3; ++k)
                if (it->second.auras[i].type[k] == 86 && it->second.auras[i].caster == player_->guid)
                    if (const SpellInfo* si = data_ ? data_->spellInfo(it->second.auras[i].spell) : nullptr; si && si->itemType[k])
                        addItemToPlayer(si->itemType[k], (uint16_t)std::max(1, it->second.auras[i].amount[k]), nowMs);
    if (auto it = spellState_.find(e.guid); it != spellState_.end()) {   // WoWVita: the spell engine's state
        UnitSpellState& st = it->second;
        if (engineChar(e)) {   // (step 8: a companion keeps its passives like the player)
            for (int i = st.auraCount - 1; i >= 0; --i)
                if (!st.auras[i].passive) { st.auras[i] = st.auras[--st.auraCount]; st.auras[st.auraCount] = EAura(); }
            breathAuraChanged(e, 82, false);   // the breath multiplier from what is left (passives)
            releaseHeldCooldowns(e, nowMs);   // (parity audit F7: the auras went without their fade: the "on event" cooldowns start)
            st.castSpell = st.channelSpell = 0;
            st.areas.clear();
            st.comboPoints = 0;
            st.nextSwingSpell = 0;
            st.auraFieldsDirty = true;
        } else {
            if (st.baseKnown) { e.maxHp = st.bMaxHp; e.armor = st.bArmor; e.dmgMin = st.bMin; e.dmgMax = st.bMax; e.attackMs = st.bAttackMs; e.speed = st.bSpeed; }
            spellState_.erase(it);
        }
    }
    if (dragonEmeriss || dragonMark) dragonPlayerDied(e, dragonEmeriss, dragonMark, nowMs);
    if (e.petOwner) {   // parity pass: a pet / totem / guardian: no loot, no respawn (tickPet takes it away)
        e.dead = true; e.hp = 0; e.victim = 0; e.target = 0; e.moving = false; e.deadSinceMs = nowMs;
        if (e.netMoveState == 1) e.netMoveState = 2;
        emit(SimEvent::Death, e.guid, killer.guid, 0, 0);
        petDirty_ = true;
        // Unit::DealDamage: JustDied and the summoner's SummonedCreatureJustDied run for pets and
        // totems too - this branch returned before either (N8)
        if (e.objType == 3 && useSpellEngine() && data_ && data_->hasCreatureAI) aiJustDied(e, &killer, nowMs);
        return;
    }
    if ((e.self || e.bot) && !e.dead && petOf(e)) {   // (bug pass: vMaNGOS UnsummonPetTemporaryIfAny - the pet waits for its owner)
        recordPet(e);
        unsummonPet(e, true, nowMs);
    }
    if (e.self && !e.dead && !killer.self && !killer.bot && !killer.playerLike && !noDurabilityDeath_) {   // vMaNGOS: 10 % on death (not to players)
        durabilityLossAll(0.10, false);
        durabilityDeathMsg_ = g_durability;
    }
    e.dead = true;
    e.hp = 0;
    if (e.power) { e.power = 0; emit(SimEvent::PowerChanged, e.guid, 0, 0, 0); }   // (Unit::SetDeathState JUST_DIED: no rage / mana / energy left)
    e.victim = 0;
    e.target = 0;
    e.castSpell = 0;
    e.auraCount = 0;
    e.cooldownCount = 0;
    e.gcdEndMs = 0;
    e.aiState = 4;
    e.threatCount = 0;
    e.moving = false;
    if (e.netMoveState == 1) e.netMoveState = 2;   // the client gets one stop at the death spot
    emit(SimEvent::Death, e.guid, killer.guid, 0, 0);
    if (useSpellEngine() && data_ && data_->hasCreatureAI) {   // WoWVita step 6: EventAI's DEATH / KILL
        if (e.objType == 3) aiJustDied(e, &killer, nowMs);
        else aiKilledUnit(killer, e, nowMs);
        e.aiNoMelee = false;
    }
    // Creature::IsLootAllowedDueToDamageOrigin / GetXPModifierDueToDamageOrigin: players (and their pets) must have done
    // more than 35 % of the damage for loot, and the XP is their share (CREATURE_STATIC_FLAG_CORPSE_RAID: always)
    const bool corpseRaid = data_ && (data_->staticFlags1(e.entry) & 0x1000u);
    // parity audit N10: a loot recipient exists only from player/pet damage - a corpse-raid creature killed
    // untouched by NPCs gave free loot/XP/quest credit, and any empty corpse became skinnable (guard kills)
    const bool tapped = e.playerDmgTaken > 0;
    const bool lootAllowed = corpseRaid || 65ull * e.playerDmgTaken > 35ull * e.otherDmgTaken;
    const float xpShare = !tapped || !lootAllowed ? 0.0f : corpseRaid ? 1.0f : (float)e.playerDmgTaken / (float)std::max<uint32_t>(1, e.playerDmgTaken + e.otherDmgTaken);
    // parity audit N11: a loot recipient exists only when the party tapped it and the damage origin allows loot
    // (Creature::SetDeathState sets UNIT_FLAG_SKINNABLE only with a recipient; Kill clears it when not allowed).
    // A guard-killed or guard-assisted (>65 %) beast is nobody's to loot or skin. A tapped CORPSE_RAID corpse
    // is for all; untouched by players (N10) it is nobody's either.
    const bool owned = tapped && (corpseRaid || (e.partyTapped && lootAllowed));
    if (e.objType == 3) {
        if (tapped && lootAllowed) rollLoot(e);
        else { e.lootCount = 0; e.lootMoney = 0; }
        e.skinState = 0;
        if (owned && useSpellEngine() && !e.lootCount && !e.lootMoney) markSkinnable(e);   // UNIT_FLAG_SKINNABLE only with a loot recipient
        if (const CreatureTemplate* t = data_ ? data_->creature(e.entry) : nullptr) {
            const Entity& side = sideOf(killer);   // (parity pass: a pet's or totem's kill is its owner's)
            if (side.self || side.bot || owned) {   // (the loot recipient: a guard's killing blow on the player's kill still counts; at 30 % it counts for nothing)
                const uint32_t xp = (uint32_t)std::nearbyint((float)groupKillXp(e, *t) * xpShare);
                addXp(*player_, xp, nowMs, e.guid, xp && player_->alive() && player_->level < kMaxLevel ? restedBonusFor(xp) : 0);   // (GiveXP: none for the dead or at the cap)   // (parity sweep 4: rested XP doubles a kill's)   // (parity pass: by the level difference, vMaNGOS XP::Gain; realm rules)
                if (xp) if (Entity* pet = petOf(*player_)) if (pet->petHunter) {
                    // GivePetXP: solo, the pet earns as if it killed at its own level (a level-60 hunter's
                    // pet still levels; a low pet catches up); grouped, it takes the owner's group share.
                    const uint32_t petXp = botCount() == 0
                        ? (uint32_t)std::nearbyint((float)killXp(e, *t, pet->level) * xpShare) : xp;
                    if (petXp) petGainXp(*pet, petXp);
                }
                // parity audit Q2: with companions out, kill credit is group credit - RewardGroupAtKill
                // requires group-reward distance (74 yd, corpse position while dead-but-not-released)
                // and not a ghost; companions farming across the zone no longer advance objectives.
                // Solo (pet included) has no distance check in vMaNGOS and none here.
                bool questCreditOk = true;
                if (botCount() > 0 && player_) {
                    float px = player_->x, py = player_->y;
                    if (!player_->alive()) {
                        if (playerCorpseSet && std::hypot(player_->x - playerCorpse[0], player_->y - playerCorpse[1]) <= 40.0f) {
                            px = playerCorpse[0]; py = playerCorpse[1];
                        } else questCreditOk = false;   // a ghost at the graveyard
                    }
                    if (questCreditOk && std::hypot(px - e.x, py - e.y) > 74.0f) questCreditOk = false;
                }
                if (questCreditOk) questKill(e);   // WoWVita: offline_quests.cpp
                rewardKillReputation(e);   // WoWVita step 7
            }
        }
        const Spawn* spawn = nullptr;
        if (data_) {
            const uint32_t low = (uint32_t)(e.guid & 0xFFFFFF);
            if (low >= 1 && low <= data_->spawns.size()) spawn = &data_->spawns[low - 1];
        }
        // Creature::SetDeathState(JUST_DIED): respawn after spawntimesecs, but not before the corpse is gone - it lies for the
        // rank's Corpse.Decay time (normal 300 s, elite 600, rare elite 1200, world boss 3600, rare 900) until it is looted
        e.respawnDelayMs = (uint32_t)((float)(spawn ? spawn->respawnMs : 30000u) * g_realm.respawn);   // (realm rule)
        e.diedAtMs = nowMs;
        static const uint32_t kCorpseDecayS[5] = {300, 600, 1200, 3600, 900};
        const uint32_t corpseMs = kCorpseDecayS[e.rank < 5 ? e.rank : 0] * 1000u;
        e.respawnAtMs = nowMs + std::max(e.respawnDelayMs, corpseMs);
        if (e.respawnAtMs < nowMs + 5000) e.respawnAtMs = nowMs + 5000;
        emit(SimEvent::LootReady, e.guid, killer.guid, 0, (int32_t)e.lootCount);
    } else if (e.bot) {
        e.recoveringUntilMs = nowMs + 10000;
        // step 8: a whole companion waits for a resurrection (a healer of the party brings it back); without one it gets
        // up by itself a minute later (Microbot's rule for that is not known)
        e.respawnAtMs = nowMs + (engineBot(e) ? 60000u : 10000u);
    } else if (e.self) {
        e.respawnAtMs = 0;   // the player releases the spirit / reclaims the corpse
    }
}

// vMaNGOS MaNGOS::XP::Gain: (level * 5 + 45) x the level factor (gray: nothing, green: less, +5 % a level above up to 4),
// elites x 2 (x 2.5 in a dungeon), the template's experience multiplier (the pack's xp is the minimum level's gain with it)
uint32_t World::killXp(const Entity& e, const CreatureTemplate& t, uint32_t forLevel) const {
    if (!player_ || !t.xp || e.noXp) return 0;
    const uint32_t pl = forLevel ? forLevel : player_->level, mob = e.level;
    auto gray = [](uint32_t l) -> uint32_t { return l <= 5 ? 0 : l <= 39 ? l - 5 - l / 10 : l - 1 - l / 5; };
    auto zd = [](uint32_t l) -> uint32_t {
        return l < 8 ? 5 : l < 10 ? 6 : l < 12 ? 7 : l < 16 ? 8 : l < 20 ? 9 : l < 30 ? 11 : l < 40 ? 12 : l < 45 ? 13 : l < 50 ? 14 : l < 55 ? 15 : l < 60 ? 16 : 17;
    };
    float factor;
    if (mob >= pl) factor = 1.0f + 0.05f * std::min<uint32_t>(mob - pl, 4);
    else if (mob > gray(pl)) factor = (float)(zd(pl) + mob - pl) / (float)zd(pl);
    else return 0;
    const bool elite = t.rank == 1 || t.rank == 2 || t.rank == 3;
    const float templBase = (float)(t.minLevel * 5 + 45) * (elite ? 2.0f : 1.0f);
    const float mult = templBase > 0 ? (float)t.xp / templBase : 1.0f;   // (xp_multiplier, kept in the pack's number)
    float xp = (float)(pl * 5 + 45) * factor;
    if (elite) {   // XP::Gain: x 2.5 in a non-raid dungeon (IsNonRaidDungeon), else x 2
        const auto mi = data_ ? data_->mapInfo.find(currentMap()) : decltype(data_->mapInfo.end()){};
        xp *= data_ && mi != data_->mapInfo.end() && mi->second.type == 1 ? 2.5f : 2.0f;
    }
    if (data_ && (data_->staticFlags1(t.entry) & 0x2u)) return 0;   // CREATURE_STATIC_FLAG_NO_XP
    return (uint32_t)std::nearbyint(xp * mult);
}

// The player's kill XP under the realm's rules: Rate.XP.Kill, and with Group.XP the party as a vMaNGOS group
// (Group::RewardGroupAtKill: XP::Gain for the highest level member near the kill, x xp_in_group_rate(count), x our
// level / the sum of the levels; nobody past the gray level gets any)
uint32_t World::groupKillXp(const Entity& victim, const CreatureTemplate& t, uint32_t forLevel) const {
    if (!player_) return 0;
    const uint32_t own = forLevel ? forLevel : player_->level;
    if (!g_realm.groupXp) return (uint32_t)((float)killXp(victim, t, own) * g_realm.xpKill);
    // GetDataForXPAtKill: the members near the kill, the sum of their levels, the highest level, and the highest level
    // for whom the kill is not gray; XP::Gain for that one, x xp_in_group_rate(count) x our level / the sum (half, plus
    // one, when the highest member is gray to it); a member above that level gets nothing
    uint32_t count = 1, sum = player_->level, maxLevel = player_->level, notGray = killXp(victim, t, player_->level) ? player_->level : 0;
    for (const Entity* b : bots_)
        if (b && b->alive() && std::hypot(b->x - victim.x, b->y - victim.y) <= 74.0f) {   // (Group.XpDistance)
            ++count; sum += b->level; maxLevel = std::max<uint32_t>(maxLevel, b->level);
            if (b->level > notGray && killXp(victim, t, b->level)) notGray = b->level;
        }
    if (count == 1) return (uint32_t)((float)killXp(victim, t, own) * g_realm.xpKill);
    if (!notGray || own > notGray) return 0;
    const float gr = count <= 2 ? 1.0f : count == 3 ? 1.166f : count == 4 ? 1.3f : 1.4f;
    const float rate = gr * (float)player_->level / (float)sum;
    const float xp = (float)killXp(victim, t, notGray);
    const float mine = maxLevel == notGray ? xp * rate : xp * rate / 2.0f + 1.0f;
    return (uint32_t)(mine * g_realm.xpKill);
}

void World::respawn(Entity& e, uint32_t nowMs) {
    e.dead = false;
    e.pickpocketed = false;   // batch K: new pockets
    e.playerDmgTaken = e.otherDmgTaken = 0; e.partyTapped = false;
    e.tmplFlags = false;      // (the template's flags again: Creature::Respawn)
    e.reactState = 2;
    e.scriptFly = canFlyE(e);   // Creature::Respawn SetFly(CanFly): INHABIT_AIR, a script may change it
    e.sheathState = 1;        // (the addon sheath again when its brain re-inits, LoadCreatureAddon)
    // D4: Creature::Respawn restores the spawn's own entry (UpdateEntry when a script changed it -
    // a cured sickly critter comes back sickly, a captured bear rabid) with its faction, npc flags
    // and model; a running holiday's change for the spawn is re-applied over that.
    if (e.objType == 3 && !e.summoned && !e.bot && !e.petOwner && data_ && (e.guid >> 48) == 0xF130) {
        const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
        if (idx >= 1 && idx <= data_->spawns.size()) {
            const GameEventCreatureChange* ch = eventChangeFor(idx - 1);
            const uint32_t spawnEntry = data_->spawns[idx - 1].entry;
            const uint32_t baseWant = (spawnEntry >= 14887 && spawnEntry <= 14890) ? dragonPermutedEntry(spawnEntry) : spawnEntry;
            const uint32_t want = ch && ch->entry && data_->creature(ch->entry) ? ch->entry : baseWant;
            if (e.entry != want) updateCreatureEntry(e, want);
            if (const CreatureTemplate* t = data_->creature(e.entry)) {
                e.faction = t->faction;
                e.npcFlags = t->npcFlags | ((t->npcFlags & 0x80u) ? 0x2u : 0u);   // as at spawn creation
                if (t->entry == 620) e.npcFlags &= ~0x2u;
                uint32_t display = t->displayId;
                if (want == spawnEntry && idx - 1 < data_->spawnExtra.size())
                    if (auto ad = data_->addonDisplay.find(data_->spawnExtra[idx - 1].guid); ad != data_->addonDisplay.end())
                        display = ad->second;
                e.displayId = display;
                emit(SimEvent::UnitField, e.guid, 0, 35, (int32_t)e.faction, 0, 0);
                emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
                emit(SimEvent::UnitField, e.guid, 0, 131, (int32_t)e.displayId, 0, 0);
            }
            if (ch) applyEventChange(e, idx - 1, ch, ch, nowMs);   // its model/equipment again, no spell replay
        }
    }
    if (e.objType == 3 && !e.bot && !e.petOwner && data_)
        if (const CreatureTemplate* t = data_->creature(e.entry)) {
            initCreatureLevelStats(e, *t);   // parity audit N4: respawn re-rolls the level and its stats
            spellState_.erase(e.guid);       // the dead life's aura base snapshot must not restore old numbers
        }
    e.hp = (int32_t)e.maxHp;
    e.power = (e.powerType == 1 || e.powerType == 3) ? 0 : (int32_t)e.maxPower;
    e.auraCount = 0;
    e.threatCount = 0;
    e.victim = e.target = 0;
    e.castSpell = 0;
    e.nextSwingMs = 0;
    e.respawnAtMs = 0;
    e.lootCount = 0;
    e.lootMoney = 0;
    e.looted = false;
    e.aiState = 0;
    e.x = e.homeX; e.y = e.homeY; e.z = e.homeZ; e.o = e.homeO;
    if (e.bot) {
        // Companions come back beside the player, not at the creature's spawn.
        if (player_) { e.x = player_->x - 2.0f; e.y = player_->y - 2.0f; e.z = player_->z; }
        e.recoveringUntilMs = 0;
        if (engineBot(e)) { applyPassives(e); e.hp = (int32_t)e.maxHp; e.power = e.powerType == 1 ? 0 : (int32_t)e.maxPower; }
    }
    e.netMoveState = 1;   // make the next movement update send a "stop" at the new place
    e.moving = false;
    applyGround(e);
    emit(SimEvent::Respawn, e.guid, 0, 0, 0);
    if (e.objType == 3 && data_)
        if (auto it = data_->creatureSpawnSpells.find(e.entry); it != data_->creatureSpawnSpells.end())
            castSpawnSpell(e, it->second, nowMs);   // Map::Add casts the template spawn spell on every respawn
    if (e.objType == 3 && data_ && !e.summoned && !e.bot) {   // WoWVita: a running holiday's spell again (the auras went at death)
        const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
        if (idx >= 1 && idx <= data_->spawns.size())
            if (const GameEventCreatureChange* ch = eventChangeFor(idx - 1); ch && ch->spellStart && data_->spellInfo(ch->spellStart))
                castSpell(e, ch->spellStart, e.guid, nullptr, nowMs, true);
    }
}

// vMaNGOS LootTemplate::Process: an entry with no group rolls on its own; a group gives at most one of its entries
// (a roll against the summed chances: explicitly chanced and equal-share entries alike, as the exporter set them)
std::vector<uint8_t> World::rollLootList(const std::vector<LootItem>& items, bool applyRate, const Entity* source) {
    std::vector<uint8_t> drop(items.size(), 0);
    uint64_t done[4] = {0, 0, 0, 0};
    const float rate = applyRate ? std::max(0.01f, g_realm.dropItems) : 1.0f;   // (realm rules: Rate.Drop.Item)
    // parity audit N10: the rate scales ungrouped entries only - LootGroup::Roll takes no rate, so an
    // always-gives-one group must not give nothing at 0.5x, nor a 60/40 group become 100/0 at 2x
    auto chance = [&](const LootItem& li, bool grouped) {
        return grouped ? (int32_t)li.chance : (int32_t)std::min(10000L, std::lround((float)li.chance * rate));
    };
    // pack6: a condition_id entry the player does not meet never drops (LootItem::AllowedForPlayer;
    // in a group it is skipped without eating its share, as LootGroup::Roll skips a team-disallowed
    // entry). The condition is read against the player and the looted source.
    auto allowed = [&](const LootItem& li) {
        return !li.condition || conditionMet(li.condition, player_, source ? source : player_);
    };
    for (size_t i = 0; i < items.size(); ++i) {
        const uint8_t g = g_realm.lootGroups ? items[i].group : 0;
        if (!g) { drop[i] = allowed(items[i]) && (int32_t)rng_.below(10000) < chance(items[i], false); continue; }
        if (done[g >> 6] & (1ull << (g & 63))) continue;
        done[g >> 6] |= 1ull << (g & 63);
        int32_t r = (int32_t)rng_.below(10000);
        for (size_t j = i; j < items.size(); ++j) {
            if (items[j].group != g || !allowed(items[j])) continue;
            r -= chance(items[j], true);
            if (r < 0) { drop[j] = 1; break; }
        }
    }
    return drop;
}

bool World::lootStartQuestSuppressed(uint32_t item) const {
    // LootItem::AllowedForPlayer: a non-repeatable quest-start item stops dropping once the quest is
    // accepted or completed, unless a quest in the log wants the item itself
    if (!data_) return false;
    const ItemStats* is = data_->itemStat(item);
    if (!is || !is->startQuest) return false;
    const QuestDef* q = data_->quest(is->startQuest);
    if (q && (q->flags & kQuestRepeatable)) return false;
    return (questInLog(is->startQuest) || questDone(is->startQuest)) && !questWantsItem(item);
}

void World::rollLoot(Entity& e) {
    e.lootCount = 0;
    e.lootMoney = 0;
    e.looted = false;
    const CreatureTemplate* t = data_ ? data_->creature(e.entry) : nullptr;
    if (!t || !t->lootId || e.noLoot) return;
    static const LootTable kEmpty{};
    const LootTable* lt = data_->lootTable(t->lootId);
    if (!lt) lt = &kEmpty;   // (a table of quest drops only)
    if (lt->moneyMax > lt->moneyMin) e.lootMoney = (uint32_t)rng_.range((int32_t)lt->moneyMin, (int32_t)lt->moneyMax);
    else e.lootMoney = lt->moneyMin;
    e.lootMoney = (uint32_t)((float)e.lootMoney * g_realm.dropMoney);   // (realm rule: Rate.Drop.Money)
    const std::vector<uint8_t> drop = rollLootList(lt->items, true, &e);   // (parity pass: loot groups)
    for (size_t k = 0; k < lt->items.size(); ++k) {
        const LootItem& li = lt->items[k];
        if (e.lootCount >= kMaxLoot) break;
        if (!drop[k] || lootStartQuestSuppressed(li.item)) continue;
        LootSlotState& s = e.loot[e.lootCount++];
        s.item = li.item;
        s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
        s.taken = false;
        s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
    }
    // WoWVita: quest drops, while a quest in the log still wants the item
    auto qit = data_->questLoot.find(t->lootId);
    if (qit != data_->questLoot.end())
        for (const LootItem& li : qit->second) {
            if (e.lootCount >= kMaxLoot) break;
            // parity audit N10: quest entries roll chance*rate like ungrouped ones; a packed 0 is exporter
            // truncation of a tiny nonzero chance, so floor it at 0.01% instead of never
            const int32_t qc = (int32_t)std::min(10000L, std::lround((float)std::max<uint16_t>(1, li.chance) * std::max(0.01f, g_realm.dropItems)));
            if (!questWantsItem(li.item) || (li.condition && !conditionMet(li.condition, player_, &e)) ||
                (int32_t)rng_.below(10000) >= qc) continue;   // pack6: a quest drop's condition_id too
            // remainders 55: the Red Scepter Shard only drops for the champion of a
            // won run (the shipped pack's QLOT row carries no condition; LCND lands
            // with the bundle, and conditionMet type 18 then agrees with this gate)
            if (li.item == 21138) {
                const auto m = instData_.find(469);
                const uint32_t run = m != instData_.end() && m->second.count(9) ? m->second.at(9) : 0;
                const auto m64 = instData64_.find(469);
                const uint64_t champion = m64 != instData64_.end() && m64->second.count(24) ? m64->second.at(24) : 0;
                if (run != 3 || !player_ || champion != player_->guid) continue;
            }
            LootSlotState& s = e.loot[e.lootCount++];
            s.item = li.item;
            s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
            s.taken = false;
            s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
        }
    // remainders 55: a failed scepter run leaves From the Desk of Lord Victor
    // Nefarius on Nefarian instead of the shard (its loot row is bundle material;
    // the item row itself is already in the shipped pack)
    if (e.entry == 11583 && e.lootCount < kMaxLoot) {
        const auto m = instData_.find(469);
        const uint32_t run = m != instData_.end() && m->second.count(9) ? m->second.at(9) : 0;
        const auto m64 = instData64_.find(469);
        const uint64_t champion = m64 != instData64_.end() && m64->second.count(24) ? m64->second.at(24) : 0;
        if (run == 2 && champion) {
            LootSlotState& s = e.loot[e.lootCount++];
            s.item = 21142; s.count = 1; s.taken = false; s.prop = 0;
        }
    }
    if (e.lootMoney && e.lootCount < kMaxLoot) {
        // Money is shown as the first slot in the vanilla loot window; the server layer encodes it
        // separately (SMSG_LOOT_RESPONSE money field), so nothing is stored here.
    }
}

// ---------------------------------------------------------------- loot / items / xp
bool World::openLoot(Entity& corpse, uint32_t nowMs, std::string* why) {
    (void)nowMs;
    if (!corpse.dead) { if (why) *why = "That creature is still alive."; return false; }
    if (corpse.looted) { if (why) *why = "There is nothing left to loot."; return false; }
    {   // parity audit N11: an untapped/empty corpse opens no window (Player::SendLoot releases without a recipient)
        bool any = corpse.lootMoney != 0;
        for (int i = 0; i < corpse.lootCount; ++i) any = any || !corpse.loot[(size_t)i].taken;
        if (!any) { if (why) *why = "There is nothing left to loot."; return false; }
    }
    if (!player_) return false;
    if (dist2d(player_->x, player_->y, corpse.x, corpse.y) > 12.0f) {   // (the client's own reach check lets large corpses and a step of drift through; a 6 yd limit refused about every other kill)
        if (why) *why = "You are too far away to loot that corpse.";
        return false;
    }
    return true;
}

uint32_t World::roomFor(uint32_t entry) const {   // batch K: how many more of it the 16 backpack slots take
    const CharacterProfile& p = profiles_[0];
    const ItemTemplate* it = data_ ? data_->item(entry) : nullptr;
    const uint32_t stackMax = it ? std::max<uint32_t>(1u, it->maxStack) : 1u;
    uint32_t room = 0;
    for (uint8_t i = 0; i < p.bagCount; ++i)
        if (p.bag[i].entry == entry && p.bag[i].count < stackMax && p.bag[i].spellCharges == INT16_MIN)
            room += stackMax - p.bag[i].count;
    room += (uint32_t)freeSlotCountFor(entry) * stackMax;
    return room;
}

bool World::canStoreAfter(const std::vector<std::pair<uint32_t, uint32_t>>& removes,
                          const std::vector<std::pair<uint32_t, uint32_t>>& adds) {
    CharacterProfile& p = profiles_[0];
    BagItem saved[kMaxBag];
    for (int i = 0; i < kMaxBag; ++i) saved[i] = p.bag[i];
    const uint8_t savedCount = p.bagCount;
    quietItemGrants_ = true;
    for (const auto& [entry, count] : removes)
        if (entry && count) removePlayerItems(entry, std::min(count, countPlayerItem(entry)));
    bool ok = true;
    for (const auto& [entry, count] : adds) {
        if (!entry || !count) continue;
        const uint32_t before = countPlayerItem(entry);
        addItemToPlayer(entry, (uint16_t)std::min<uint32_t>(count, 65535u), now_);
        if (countPlayerItem(entry) < before + count) { ok = false; break; }
    }
    quietItemGrants_ = false;
    for (int i = 0; i < kMaxBag; ++i) p.bag[i] = saved[i];
    p.bagCount = savedCount;
    refreshQuestItems();
    return ok;
}

// Creature::AllLootRemovedFromCorpse: an emptied corpse that can't be skinned goes after a third of spawntimesecs (Rate.Corpse.
// Decay.Looted 0), a skinned one at once; the creature then respawns when spawntimesecs from its death have passed
void World::corpseEmptied(Entity& c, uint32_t nowMs) {
    if (!c.diedAtMs || !c.respawnDelayMs || c.skinState == 1) return;   // (skinnable: it waits for the skinner)
    const uint32_t gone = nowMs + (c.skinState == 2 ? 0u : c.respawnDelayMs / 3);
    const uint32_t due = c.diedAtMs + c.respawnDelayMs;
    if (c.respawnAtMs > std::max(gone, due)) c.respawnAtMs = std::max({gone, due, c.diedAtMs + 5000u});
}

// parity audit N11: every take revalidates like LootHandler - in reach, and a living target only while its
// pockets are the loot (a pickpocket window left open on a corpse that died reads the body loot otherwise)
bool World::lootTakeAllowed(const Entity& corpse) const {
    if (!player_) return true;
    if (corpse.objType == 5)   // T5: object loot is taken in reach (the bobber/item holder has an owner or no spawn)
        return corpse.owner || corpse.goSpawn < 0 || dist2d(player_->x, player_->y, corpse.x, corpse.y) <= 12.0f;
    if (corpse.objType != 3) return true;   // (item holders keep their path)
    if (corpse.alive() && !corpse.pickpocketed) return false;
    return dist2d(player_->x, player_->y, corpse.x, corpse.y) <= 12.0f;   // (openLoot's reach)
}

bool World::takeLoot(Entity& corpse, int slot, uint32_t nowMs) {
    lootFull_ = false;
    if (!lootTakeAllowed(corpse)) return false;
    if (slot < 0 || slot >= corpse.lootCount) return false;
    LootSlotState& s = corpse.loot[(size_t)slot];
    if (s.taken) return false;
    if (roomFor(s.item) < s.count) { lootFull_ = true; return false; }   // batch K: EQUIP_ERR_INVENTORY_FULL, it stays
    s.taken = true;
    addItemToPlayer(s.item, s.count, nowMs, s.prop);   // I4: the property the window showed
    bool left = false;
    for (int i = 0; i < corpse.lootCount; ++i) left = left || !corpse.loot[(size_t)i].taken;
    if (!left && !corpse.lootMoney) corpse.looted = true;
    if (corpse.looted && corpse.objType == 3 && corpse.dead && useSpellEngine()) markSkinnable(corpse);
    if (corpse.looted && corpse.objType == 3 && corpse.dead) corpseEmptied(corpse, now_);   // WoWVita step 4
    return true;
}

// Like takeLoot, but the item goes to the caller (a companion) instead of the player's bags.
bool World::claimLoot(Entity& corpse, int slot, BagItem& out) {
    if (!lootTakeAllowed(corpse)) return false;
    if (slot < 0 || slot >= corpse.lootCount) return false;
    LootSlotState& s = corpse.loot[(size_t)slot];
    if (s.taken || !s.item) return false;
    s.taken = true;
    out = BagItem();
    out.entry = s.item;
    out.count = s.count;
    out.ench.prop = s.prop;   // I4: rolled at generation, not re-rolled for the companion
    bool left = false;
    for (int i = 0; i < corpse.lootCount; ++i) left = left || !corpse.loot[(size_t)i].taken;
    if (!left && !corpse.lootMoney) corpse.looted = true;
    if (corpse.looted && corpse.objType == 3 && corpse.dead && useSpellEngine()) markSkinnable(corpse);
    if (corpse.looted && corpse.objType == 3 && corpse.dead) corpseEmptied(corpse, now_);
    return true;
}

uint32_t World::takeLootMoney(Entity& corpse, uint32_t nowMs) {
    if (!lootTakeAllowed(corpse)) return 0;
    const uint32_t m = corpse.lootMoney;
    corpse.lootMoney = 0;
    if (m) addMoneyToPlayer(m, nowMs);
    bool left = false;
    for (int i = 0; i < corpse.lootCount; ++i) left = left || !corpse.loot[(size_t)i].taken;
    if (!left) corpse.looted = true;
    if (corpse.looted && corpse.objType == 3 && corpse.dead && useSpellEngine()) markSkinnable(corpse);
    if (corpse.looted && corpse.objType == 3 && corpse.dead) corpseEmptied(corpse, now_);
    return m;
}

bool World::addItemToPlayer(const BagItem& item, uint32_t nowMs) {
    if (!item.entry || !item.count || !player_) return false;
    CharacterProfile& p = profiles_[0];
    const ItemTemplate* it = data_ ? data_->item(item.entry) : nullptr;
    const uint32_t stackMax = it ? std::max<uint32_t>(1u, it->maxStack) : 1u;
    // CanStoreItem: identical stacks with room first (identity kept: enchants, durability, flags,
    // charges and provenance are not laundered by merging), the rest in free slots split at maxStack.
    // All-or-nothing: mail, buyback and companion returns used to fail beside a partial stack with room.
    auto identical = [&](const BagItem& b) {
        return b.entry == item.entry && b.durLost == item.durLost && b.flags == item.flags &&
               b.spellCharges == item.spellCharges && b.ench.perm == item.ench.perm && b.ench.temp == item.ench.temp &&
               b.ench.tempMs == item.ench.tempMs && b.ench.charges == item.ench.charges && b.ench.prop == item.ench.prop;
    };
    uint32_t room = (uint32_t)freeSlotCountFor(item.entry) * stackMax;
    if (stackMax > 1)
        for (int i = 0; i < p.bagCount; ++i)
            if (identical(p.bag[i]) && p.bag[i].count < stackMax) room += stackMax - p.bag[i].count;
    if (room < item.count) return false;
    uint32_t left = item.count;
    if (stackMax > 1)
        for (int i = 0; i < p.bagCount && left; ++i) {
            BagItem& b = p.bag[i];
            if (!identical(b) || b.count >= stackMax) continue;
            const uint32_t add = std::min<uint32_t>(left, stackMax - b.count);
            const uint32_t craftedAdd = std::min<uint32_t>(add, craftedOf(item));
            b.crafted = (uint16_t)(craftedOf(b) + craftedAdd);
            b.count = (uint16_t)(b.count + add);
            left -= add;
        }
    while (left) {
        if (p.bagCount >= kMaxBag) return false;   // (room said it fits; belt and braces)
        const int v = freeVSlotFor(item.entry);
        if (v < 0) return false;
        BagItem& b = p.bag[p.bagCount];
        b = item;
        b.slot = (uint8_t)v;
        b.count = (uint16_t)std::min<uint32_t>(left, stackMax);
        b.crafted = (uint16_t)std::min<uint32_t>(craftedOf(item), b.count);
        left -= b.count;
        ++p.bagCount;
    }
    if (!quietItemGrants_) emit(SimEvent::ItemGained, player_->guid, item.entry, 0, item.count);
    refreshQuestItems();
    (void)nowMs;
    return true;
}

void World::addItemToPlayer(uint32_t entry, uint16_t count, uint32_t nowMs, uint32_t presetProp) {
    if (!entry || !count || !player_) return;
    CharacterProfile& p = profiles_[0];
    const ItemTemplate* it = data_ ? data_->item(entry) : nullptr;
    const uint32_t stackMax = it ? std::max<uint32_t>(1u, it->maxStack) : 1u;
    uint16_t left = count;
    // stack into existing bag items first, in vMaNGOS order: keyring, backpack, bags made for the
    // item, other bags, ascending slot (a stack with spent charges is not topped up: its charges
    // belong to the units already there; a preset property is its own stack: I4)
    if (!presetProp) {
        std::vector<int> order;
        for (int i = 0; i < p.bagCount; ++i)
            if (p.bag[i].entry == entry && p.bag[i].count < stackMax && p.bag[i].spellCharges == INT16_MIN) order.push_back(i);
        auto rank = [&](int i) {
            const int v = p.bag[i].slot;
            if (v >= kKeyringV) return v;
            if (v < kBackpackSlots) return 1000 + v;
            const uint32_t bagEntry = p.wornBag[(v - kBackpackSlots) / kBagStride];
            const ItemTemplate* b = data_ && bagEntry ? data_->item(bagEntry) : nullptr;
            const bool special = b && (b->cls == 11 || (b->cls == 1 && b->subclass >= 1));
            return (special ? 2000 : 3000) + v;
        };
        std::sort(order.begin(), order.end(), [&](int a, int b) { return rank(a) < rank(b); });
        for (int i : order) {
            if (!left) break;
            const uint16_t add = (uint16_t)std::min<uint32_t>(left, stackMax - p.bag[i].count);
            if (craftingGrant_) p.bag[i].crafted = (uint16_t)(craftedOf(p.bag[i]) + add);
            p.bag[i].count = (uint16_t)(p.bag[i].count + add);
            left = (uint16_t)(left - add);
            if (!quietItemGrants_) emit(SimEvent::ItemGained, player_->guid, entry, 0, add);
        }
    }
    while (left && p.bagCount < kMaxBag) {
        const int v = freeVSlotFor(entry);
        if (v < 0) break;
        BagItem& b = p.bag[p.bagCount];
        b = BagItem();
        b.entry = entry;
        b.slot = (uint8_t)v;
        b.count = (uint16_t)std::min<uint32_t>(left, stackMax);
        if (craftingGrant_) b.crafted = b.count;
        b.ench.prop = presetProp ? presetProp : data_ ? data_->rollRandomProperty(entry, rng_) : 0;   // Player::StoreNewItem: GenerateItemRandomPropertyId
        presetProp = 0;   // (only the first stack carries the loot's roll)
        left = (uint16_t)(left - b.count);
        ++p.bagCount;
        if (!quietItemGrants_) emit(SimEvent::ItemGained, player_->guid, entry, 0, b.count);
    }
    (void)nowMs;
    refreshQuestItems();   // WoWVita: item objectives
}

// ---------------------------------------------------------------- WoWVita: vendors
bool World::buyItem(uint32_t entry, uint32_t count, uint32_t price, uint32_t nowMs, int* why) {
    if (why) *why = 0;
    if (!player_ || !entry || !count) return false;
    if (player_->money < price) { if (why) *why = 1; return false; }
    CharacterProfile& p = profiles_[0];
    const ItemTemplate* it = data_ ? data_->item(entry) : nullptr;
    const uint32_t stackMax = it ? std::max<uint32_t>(1u, it->maxStack) : 1u;
    (void)stackMax;
    if (roomFor(entry) < count) { if (why) *why = 2; return false; }
    player_->money -= price;
    p.money = player_->money;
    addItemToPlayer(entry, (uint16_t)std::min<uint32_t>(count, 65535u), nowMs);
    return true;
}

BagItem World::takeBagItem(int index) {
    CharacterProfile& p = profiles_[0];
    if (index < 0 || index >= p.bagCount) return BagItem();
    const BagItem out = p.bag[index];
    for (int i = index; i + 1 < p.bagCount; ++i) { p.bag[i] = p.bag[i + 1]; }
    --p.bagCount;
    p.bag[p.bagCount] = BagItem();
    refreshQuestItems();
    return out;
}

uint32_t World::sellBagItem(int index, uint32_t count, uint32_t nowMs) {
    (void)nowMs;
    if (!player_) return 0;
    CharacterProfile& p = profiles_[0];
    if (index < 0 || index >= p.bagCount || !p.bag[index].entry) return 0;
    BagItem& b = p.bag[index];
    const ItemTemplate* it = data_ ? data_->item(b.entry) : nullptr;
    if (!it || !it->sellPrice) return 0;
    const uint16_t have = b.count ? b.count : 1;
    const uint16_t n = (count == 0 || count >= have) ? have : (uint16_t)count;
    const uint32_t copper = it->sellPrice * n;
    if (n >= have) {   // the slot empties: the rest moves up
        for (int i = index; i + 1 < p.bagCount; ++i) { p.bag[i] = p.bag[i + 1]; }
        --p.bagCount;
        p.bag[p.bagCount] = BagItem();
    } else {
        b.count = (uint16_t)(have - n);
    }
    player_->money += copper;
    p.money = player_->money;
    refreshQuestItems();   // WoWVita: a sold quest item
    return copper;
}

namespace {
// InventoryType (1.12) -> the first equipment slot (-1: not worn)
int equipSlotFor(uint32_t invType) {
    switch (invType) {
        case 1: return 0;  case 2: return 1;  case 3: return 2;  case 4: return 3;  case 5: case 20: return 4;
        case 6: return 5;  case 7: return 6;  case 8: return 7;  case 9: return 8;  case 10: return 9;
        case 11: return 10; case 12: return 12; case 16: return 14; case 19: return 18;
        case 13: case 17: case 21: return 15;
        case 14: case 22: case 23: return 16;
        case 15: case 25: case 26: case 28: return 17;   // ranged / thrown / wand / relic (libram, idol, totem)
        default: return -1;
    }
}
}  // namespace

void World::recomputeGear() {
    if (!player_) return;
    if (useSpellEngine()) { applyPassives(*player_); return; }   // WoWVita: stats from the gear (offline_spells.cpp)
    const CharacterProfile& p = profiles_[0];
    Entity& e = *player_;
    e.dmgMin = 3; e.dmgMax = 6; e.attackMs = 2000;
    if (const ItemTemplate* it = data_ && !slotBroken(15) ? data_->item(p.equipment[15]) : nullptr) {
        if (it->delayMs >= 500) e.attackMs = it->delayMs;
        if (it->dmgMax > 0) {
            e.dmgMin = (uint32_t)std::max(1.0f, it->dmgMin);
            e.dmgMax = (uint32_t)std::max(1.0f, it->dmgMax);
        }
    }
    uint32_t armor = 0;
    for (int s = 0; s < 19; ++s)
        if (const ItemTemplate* it = data_ && !slotBroken(s) ? data_->item(p.equipment[(size_t)s]) : nullptr) armor += it->armor;
    e.armor = armor;
}

// ---------------------------------------------------------------- bags (WoWVita)
// a stored item whose slot does not exist (an older save kept up to 20 in a 16-slot pack) or is taken gets a free one
void World::normalizeBags() {
    CharacterProfile& p = profiles_[0];
    std::vector<int> loose;
    for (int i = 0; i < p.bagCount; ++i) {
        bool bad = !bagSlotValid(p.bag[i].slot) || !fitsVSlot(p.bag[i].slot, p.bag[i].entry);   // (a key in a bag goes to the keyring)
        for (int k = 0; k < i && !bad; ++k) bad = p.bag[k].slot == p.bag[i].slot;
        if (bad) loose.push_back(i);
    }
    for (int i : loose) p.bag[i].slot = 255;
    for (int i : loose) {
        const int v = freeVSlotFor(p.bag[i].entry);
        p.bag[i].slot = (uint8_t)(v < 0 ? 255 : v);
    }
}

int World::bagSlotsOf(int j) const {
    if (j < 0 || j > 3) return 0;
    const uint32_t e = profiles_[0].wornBag[j];
    if (!e) return 0;
    const ItemStats* s = data_ ? data_->itemStat(e) : nullptr;
    return s ? (int)std::min<uint32_t>(s->containerSlots, (uint32_t)kBagStride) : 0;
}

int World::bagCapacity() const {
    int n = kBackpackSlots;
    for (int j = 0; j < 4; ++j) n += bagSlotsOf(j);
    return n;
}

bool World::bagSlotValid(int v) const {
    if (v < 0) return false;
    if (v >= kKeyringV) return v < kKeyringV + keyringSize();
    if (v < kBackpackSlots) return true;
    const int j = (v - kBackpackSlots) / kBagStride, s = (v - kBackpackSlots) % kBagStride;
    return j < 4 && s < bagSlotsOf(j);
}

int World::indexAtVSlot(int v) const {
    const CharacterProfile& p = profiles_[0];
    for (int i = 0; i < p.bagCount; ++i) if (p.bag[i].entry && p.bag[i].slot == v) return i;
    return -1;
}

// vMaNGOS ItemCanGoIntoBag: the family of a special bag must be the item's own (the families are an enum: quiver 1, ammo
// pouch 2, soul bag 3, herb bag 6, enchanting bag 7, keys 9), and a special bag takes no other bag
uint32_t itemBagFamily(const WorldData* d, uint32_t item) {
    if (!d) return 0;
    if (const ItemStats* s = d->itemStat(item); s && s->bagFamily) return s->bagFamily;
    const ItemTemplate* t = d->item(item);
    if (!t) return 0;
    if (t->cls == 6) return t->subclass == 2 ? 1u : t->subclass == 3 ? 2u : 0u;   // arrows, bullets
    if (t->cls == 13) return kBagFamilyKeys;                                      // keys (class 13)
    if (item == 6265) return 3;                                                   // Soul Shard
    if (t->cls == 7 && t->subclass == 9) return 6;                                // herbs
    if (t->cls == 7 && t->subclass == 12) return 7;                               // enchanting materials
    return 0;
}

bool itemFitsBag(const WorldData* d, uint32_t bagEntry, uint32_t item) {
    if (!bagEntry || !d) return true;
    const ItemTemplate* b = d->item(bagEntry);
    const ItemTemplate* t = d->item(item);
    if (!b || !t) return true;
    const ItemStats* bs = d->itemStat(bagEntry);
    const ItemStats* ts = d->itemStat(item);
    uint32_t bagFam = bs ? bs->bagFamily : 0;
    if (!bagFam) {   // a pack without bag_family: the family follows the bag's own kind
        if (b->cls == 11) bagFam = b->subclass == 2 ? 1u : 2u;
        else if (b->cls == 1 && b->subclass == 1) bagFam = 3;
        else if (b->cls == 1 && b->subclass == 2) bagFam = 6;
        else if (b->cls == 1 && b->subclass == 3) bagFam = 7;
    }
    if (bagFam && ts && ts->containerSlots) return false;   // special bags do not go inside each other
    if (b->cls == 11) return itemBagFamily(d, item) == (b->subclass == 2 ? 1u : 2u);   // quiver: arrows; ammo pouch: bullets
    if (b->cls == 1) {
        switch (b->subclass) {
            case 0: return true;
            case 1: return itemBagFamily(d, item) == 3;
            case 2: return itemBagFamily(d, item) == 6;
            case 3: return itemBagFamily(d, item) == 7;
            default: return false;
        }
    }
    return true;
}
static bool bagTakes(const WorldData* d, uint32_t bagEntry, uint32_t item) { return itemFitsBag(d, bagEntry, item); }

int World::keyringSize() const {
    const uint32_t lvl = player_ ? player_->level : profiles_[0].level;
    return lvl > 60 ? 16 : lvl >= 50 ? 12 : lvl >= 40 ? 8 : 4;
}

bool World::fitsVSlot(int v, uint32_t entry) const {
    const bool key = itemBagFamily(data_, entry) == kBagFamilyKeys;
    if (v >= kKeyringV) return key;   // (only keys in the keyring; a key itself may also live in the bags)
    const uint32_t bagEntry = v < kBackpackSlots ? 0u : profiles_[0].wornBag[(v - kBackpackSlots) / kBagStride];
    return bagTakes(data_, bagEntry, entry);
}

int World::freeVSlot() const { return freeVSlotFor(0); }

int World::freeSlotCountFor(uint32_t entry) const {
    const CharacterProfile& p = profiles_[0];
    int n = 0;
    if (itemBagFamily(data_, entry) == kBagFamilyKeys)   // keys: the keyring, then the bags (CanStoreItem)
        for (int v = kKeyringV; v < kKeyringV + keyringSize(); ++v) if (indexAtVSlot(v) < 0) ++n;
    for (int v = 0; v < kBackpackSlots; ++v) if (indexAtVSlot(v) < 0) ++n;
    for (int j = 0; j < 4; ++j) {
        if (!p.wornBag[j] || !bagTakes(data_, p.wornBag[j], entry)) continue;
        for (int s = 0; s < bagSlotsOf(j); ++s) if (indexAtVSlot(kBackpackSlots + j * kBagStride + s) < 0) ++n;
    }
    return n;
}

int World::freeVSlotFor(uint32_t entry) const {
    const CharacterProfile& p = profiles_[0];
    if (entry && itemBagFamily(data_, entry) == kBagFamilyKeys)   // a key: the keyring first, then the bags
        for (int v = kKeyringV; v < kKeyringV + keyringSize(); ++v) if (indexAtVSlot(v) < 0) return v;
    // ammo and shards prefer a bag made for them
    if (entry && data_) {
        for (int j = 0; j < 4; ++j) {
            if (!p.wornBag[j]) continue;
            const ItemTemplate* b = data_->item(p.wornBag[j]);
            if (!b || !(b->cls == 11 || (b->cls == 1 && b->subclass >= 1 && b->subclass <= 4)) || !bagTakes(data_, p.wornBag[j], entry)) continue;
            for (int s = 0; s < bagSlotsOf(j); ++s) { const int v = kBackpackSlots + j * kBagStride + s; if (indexAtVSlot(v) < 0) return v; }
        }
    }
    for (int v = 0; v < kBackpackSlots; ++v) if (indexAtVSlot(v) < 0) return v;
    for (int j = 0; j < 4; ++j) {
        if (!p.wornBag[j] || !bagTakes(data_, p.wornBag[j], entry)) continue;
        for (int s = 0; s < bagSlotsOf(j); ++s) { const int v = kBackpackSlots + j * kBagStride + s; if (indexAtVSlot(v) < 0) return v; }
    }
    return -1;
}

bool World::addrToVSlot(uint8_t bag, uint8_t slot, int* v) const {
    int r = -1;
    if (bag == 255) { if (slot >= 23 && slot <= 38) r = slot - 23; else if (slot >= 81 && slot < 81 + kKeyringMax) r = kKeyringV + (slot - 81); }
    else if (bag >= 19 && bag <= 22 && slot < kBagStride) r = kBackpackSlots + (bag - 19) * kBagStride + slot;
    if (r < 0 || !bagSlotValid(r)) return false;
    if (v) *v = r;
    return true;
}

void World::vslotToAddr(int v, uint8_t* bag, uint8_t* slot) {
    if (v >= kKeyringV) { *bag = 255; *slot = (uint8_t)(81 + (v - kKeyringV)); return; }
    if (v < kBackpackSlots) { *bag = 255; *slot = (uint8_t)(23 + v); return; }
    *bag = (uint8_t)(19 + (v - kBackpackSlots) / kBagStride);
    *slot = (uint8_t)((v - kBackpackSlots) % kBagStride);
}

static void dropStored(CharacterProfile& p, int i) {   // out of the packed list; the others keep their slots
    for (int k = i; k + 1 < p.bagCount; ++k) p.bag[k] = p.bag[k + 1];
    --p.bagCount;
    p.bag[p.bagCount] = BagItem();
}

int World::bagEquip(int index, int wornSlot) {
    CharacterProfile& p = profiles_[0];
    if (index < 0 || index >= p.bagCount || !p.bag[index].entry || !data_) return 1;
    const uint32_t entry = p.bag[index].entry;
    const ItemTemplate* t = data_->item(entry);
    const ItemStats* st = data_->itemStat(entry);
    if (!t || t->inventoryType != 18 || !st || !st->containerSlots) return 3;   // not a bag
    if (wornSlot < 0) {
        for (int j = 0; j < 4; ++j) if (!p.wornBag[j]) { wornSlot = j; break; }
        if (wornSlot < 0) wornSlot = 0;   // all four taken: the first one swaps (as the original's right click does)
    }
    if (wornSlot > 3) return 3;
    if (canEquip(entry)) return 3;   // CanEquipItem/CanUseItem: level, class, skill, reputation for the bag itself
    const uint32_t old = p.wornBag[wornSlot];
    // swapping with contents (SwapItem): what is inside moves to the new bag when it all fits
    // its size and family, else NONEMPTY_BAG_OVER_OTHER_BAG
    std::vector<int> contents;
    if (old) {
        const int lo = kBackpackSlots + wornSlot * kBagStride;
        for (int i = 0; i < p.bagCount; ++i)
            if (i != index && p.bag[i].slot >= lo && p.bag[i].slot < lo + kBagStride) contents.push_back(i);
        std::sort(contents.begin(), contents.end(), [&](int a, int b) { return p.bag[a].slot < p.bag[b].slot; });
        if ((int)contents.size() > (int)std::min<uint32_t>(st->containerSlots, (uint32_t)kBagStride)) return 5;
        for (int i : contents) if (!itemFitsBag(data_, entry, p.bag[i].entry)) return 5;
        // the old bag itself needs a home outside the new one when the new bag was stored inside it
        if (p.bag[index].slot >= lo && p.bag[index].slot < lo + kBagStride) {
            bool home = false;
            for (int v = 0; v < kKeyringV && !home; ++v)
                if (!(v >= lo && v < lo + kBagStride) && bagSlotValid(v) && indexAtVSlot(v) < 0 && fitsVSlot(v, old)) home = true;
            if (!home) return 5;
        }
    }
    if (t->cls == 11) {   // vMaNGOS CanEquipItem: one quiver/ammo pouch in total (33 / 42 by the worn one's kind);
                          // swapping it for another in the same slot is allowed (!swap || slot != eslot)
        for (int j = 0; j < 4; ++j) {
            if (j == wornSlot || !p.wornBag[j]) continue;
            const ItemTemplate* o = data_->item(p.wornBag[j]);
            if (o && o->cls == 11) return o->subclass == 3 ? 42 : 33;
        }
    }
    p.wornBag[wornSlot] = entry;
    if (old) {
        const int lo = kBackpackSlots + wornSlot * kBagStride;
        const bool wasInside = p.bag[index].slot >= lo && p.bag[index].slot < lo + kBagStride;
        for (size_t k = 0; k < contents.size(); ++k) p.bag[contents[k]].slot = (uint8_t)(lo + (int)k);
        p.bag[index].entry = old; p.bag[index].count = 1; p.bag[index].durLost = 0;
        p.bag[index].flags = slottedBagFlags(old); p.bag[index].ench = ItemEnchants(); p.bag[index].crafted = 0;
        p.bag[index].spellCharges = INT16_MIN;
        if (wasInside) {   // its old slot is inside the new bag now: the old bag goes to a free slot outside
            p.bag[index].slot = 255;
            int v = -1;
            for (int cand = 0; cand < kKeyringV && v < 0; ++cand)
                if (!(cand >= lo && cand < lo + kBagStride) && bagSlotValid(cand) && indexAtVSlot(cand) < 0 && fitsVSlot(cand, old)) v = cand;
            p.bag[index].slot = (uint8_t)std::max(0, v);
        }
    }
    else dropStored(p, index);
    recomputeGear();   // (a quiver's haste comes and goes with the bag)
    return 0;
}

int World::bagUnequip(int j) {
    CharacterProfile& p = profiles_[0];
    if (j < 0 || j > 3 || !p.wornBag[j]) return 1;
    const int lo = kBackpackSlots + j * kBagStride;
    for (int i = 0; i < p.bagCount; ++i) if (p.bag[i].slot >= lo && p.bag[i].slot < lo + kBagStride) return 5;
    const uint32_t e = p.wornBag[j];
    p.wornBag[j] = 0;
    const int v = freeVSlotFor(e);   // (not into a special bag: entry 0 "fits" everywhere)
    if (v < 0 || p.bagCount >= kMaxBag) { p.wornBag[j] = e; return 50; }
    BagItem& b = p.bag[p.bagCount];
    b = BagItem();
    b.entry = e; b.count = 1; b.slot = (uint8_t)v; b.flags = slottedBagFlags(e);   // (a bind-on-equip bag is bound by now)
    ++p.bagCount;
    recomputeGear();
    return 0;
}

int World::splitStored(int fromV, int toV, int count) {
    CharacterProfile& p = profiles_[0];
    const int fi = indexAtVSlot(fromV);
    if (fi < 0 || !bagSlotValid(toV) || count <= 0) return 1;
    if (indexAtVSlot(toV) >= 0) return 1;
    if (count >= (int)p.bag[fi].count || p.bagCount >= kMaxBag) return 1;
    if (!fitsVSlot(toV, p.bag[fi].entry)) return 7;
    BagItem n = p.bag[fi];
    n.count = (uint16_t)count;
    n.crafted = takeCrafted(p.bag[fi], (uint16_t)count);   // (ordinary units leave first: provenance is never copied)
    n.slot = (uint8_t)toV;
    p.bag[fi].count = (uint16_t)(p.bag[fi].count - count);
    p.bag[p.bagCount++] = n;
    return 0;
}

int World::moveStored(int fromV, int toV) {
    CharacterProfile& p = profiles_[0];
    const int fi = indexAtVSlot(fromV);
    if (fi < 0 || !bagSlotValid(toV)) return 1;
    if (fromV == toV) return 0;
    const int ti = indexAtVSlot(toV);
    if (!fitsVSlot(toV, p.bag[fi].entry)) return 7;   // ONLY_AMMO_CAN_GO_HERE (a key: only the keyring)
    if (ti < 0) { p.bag[fi].slot = (uint8_t)toV; return 0; }
    if (!fitsVSlot(fromV, p.bag[ti].entry)) return 7;
    const ItemTemplate* t = data_ ? data_->item(p.bag[fi].entry) : nullptr;
    const uint32_t maxStack = t ? std::max<uint32_t>(1, t->maxStack) : 1;
    if (p.bag[fi].entry == p.bag[ti].entry && maxStack > 1 && p.bag[ti].count < maxStack) {   // merge
        const uint32_t room = maxStack - p.bag[ti].count;
        const uint32_t mv = std::min<uint32_t>(room, p.bag[fi].count);
        p.bag[ti].crafted = (uint16_t)(craftedOf(p.bag[ti]) + takeCrafted(p.bag[fi], (uint16_t)mv));
        p.bag[ti].count = (uint16_t)(p.bag[ti].count + mv);
        if (mv >= p.bag[fi].count) dropStored(p, fi);
        else p.bag[fi].count = (uint16_t)(p.bag[fi].count - mv);
        return 0;
    }
    std::swap(p.bag[fi].slot, p.bag[ti].slot);
    return 0;
}

int World::swapWorn(int a, int b) {
    if (!player_ || !data_) return 1;
    if (a > b) std::swap(a, b);
    CharacterProfile& p = profiles_[0];
    const bool pair = (a == 10 && b == 11) || (a == 12 && b == 13) || (a == 15 && b == 16);
    if (!pair || (!p.equipment[(size_t)a] && !p.equipment[(size_t)b])) return 1;
    if (a == 15) {   // main hand <-> off hand: each item must fit where it goes
        const ItemTemplate* m = data_->item(p.equipment[15]);
        const ItemTemplate* o = data_->item(p.equipment[16]);
        auto fitsMain = [](const ItemTemplate* t) { return !t || t->inventoryType == 13 || t->inventoryType == 21; };
        auto fitsOff = [&](const ItemTemplate* t) { return !t || ((t->inventoryType == 13 || t->inventoryType == 22) && knows(*player_, 674)); };
        if (!fitsMain(o) || !fitsOff(m)) return 1;
    }
    std::swap(p.equipment[(size_t)a], p.equipment[(size_t)b]);
    std::swap(p.durLost[(size_t)a], p.durLost[(size_t)b]);
    std::swap(p.equipEnch[(size_t)a], p.equipEnch[(size_t)b]);
    std::swap(p.equipCharges[(size_t)a], p.equipCharges[(size_t)b]);
    {   // (the soulbound marks go with the items)
        const uint32_t ba = (p.equipBound >> a) & 1u, bb = (p.equipBound >> b) & 1u;
        p.equipBound = (p.equipBound & ~((1u << a) | (1u << b))) | (bb << a) | (ba << b);
        const uint32_t ca = (p.equipCrafted >> a) & 1u, cb = (p.equipCrafted >> b) & 1u;
        p.equipCrafted = (p.equipCrafted & ~((1u << a) | (1u << b))) | (cb << a) | (ca << b);
    }
    recomputeGear();
    return 0;
}

// Player::CanEquipItem / CanUnequipItem: not while stunned (37 YOU_ARE_STUNNED); in combat only weapons, shields, held
// off-hands, relics and ammo change (60 NOT_IN_COMBAT, ItemPrototype::CanChangeEquipStateInCombat)
uint8_t World::equipStateBlock(uint32_t entry) const {
    if (!player_ || !useSpellEngine()) return 0;
    const UnitSpellState* st = spellStateIf(*player_);
    if ((st && st->stunned) || player_->stunnedUntilMs > now_) return 37;
    const ItemTemplate* it = data_ ? data_->item(entry) : nullptr;
    if (!it) return 0;
    const bool anyTime = it->inventoryType == 28 || it->inventoryType == 14 || it->inventoryType == 23 || it->cls == 2 || it->cls == 6;
    if (!anyTime && inCombatWith(*player_)) return 60;
    return 0;
}

int World::unequipToBag(int slot) {
    if (!player_) return 1;
    CharacterProfile& p = profiles_[0];
    if (slot < 0 || slot > 18 || !p.equipment[(size_t)slot]) return 1;
    if (const uint8_t why = equipStateBlock(p.equipment[(size_t)slot])) return why;
    // CanStoreItem merge-first: a thrown-weapon stack joins an identical partial stack in the bags
    {
        const uint32_t entry = p.equipment[(size_t)slot];
        const ItemTemplate* t = data_ ? data_->item(entry) : nullptr;
        const uint32_t stackMax = t ? std::max<uint32_t>(1, t->maxStack) : 1;
        uint32_t left = p.equipCount[(size_t)slot];
        if (stackMax > 1 && left > 1) {
            uint32_t room = 0;
            for (int i = 0; i < p.bagCount; ++i) {
                const BagItem& b = p.bag[i];
                if (b.entry == entry && b.count < stackMax && b.durLost == p.durLost[(size_t)slot] &&
                    b.spellCharges == p.equipCharges[(size_t)slot] && b.ench.perm == p.equipEnch[(size_t)slot].perm &&
                    b.ench.temp == p.equipEnch[(size_t)slot].temp && b.ench.prop == p.equipEnch[(size_t)slot].prop)
                    room += stackMax - b.count;
            }
            const bool needSlot = room < left;
            if (!needSlot || (freeVSlotFor(entry) >= 0 && p.bagCount < kMaxBag)) {
                for (int i = 0; i < p.bagCount && left; ++i) {
                    BagItem& b = p.bag[i];
                    if (b.entry != entry || b.count >= stackMax || b.durLost != p.durLost[(size_t)slot] ||
                        b.spellCharges != p.equipCharges[(size_t)slot] || b.ench.perm != p.equipEnch[(size_t)slot].perm ||
                        b.ench.temp != p.equipEnch[(size_t)slot].temp || b.ench.prop != p.equipEnch[(size_t)slot].prop) continue;
                    const uint32_t add = std::min<uint32_t>(left, stackMax - b.count);
                    if (p.equipCrafted & (1u << slot)) b.crafted = (uint16_t)(craftedOf(b) + add);
                    b.count = (uint16_t)(b.count + add);
                    left -= add;
                }
                if (!left) {
                    p.equipment[(size_t)slot] = 0; p.equipCount[(size_t)slot] = 1; p.durLost[(size_t)slot] = 0;
                    p.equipEnch[(size_t)slot] = ItemEnchants(); p.equipCharges[(size_t)slot] = INT16_MIN;
                    p.equipBound &= ~(1u << slot); p.equipCrafted &= ~(1u << slot);
                    recomputeGear();
                    return 0;
                }
                p.equipCount[(size_t)slot] = (uint16_t)left;   // the rest takes the free slot below
            }
        }
    }
    const int fv = freeVSlotFor(p.equipment[(size_t)slot]);
    if (fv < 0 || p.bagCount >= kMaxBag) return 3;
    BagItem& b = p.bag[p.bagCount];
    b = BagItem();
    b.entry = p.equipment[(size_t)slot];
    b.count = p.equipCount[(size_t)slot];
    b.slot = (uint8_t)fv;
    b.durLost = p.durLost[(size_t)slot];
    b.ench = p.equipEnch[(size_t)slot];
    b.spellCharges = p.equipCharges[(size_t)slot];
    if (p.equipBound & (1u << slot)) b.flags |= kBagSoulbound;
    p.equipBound &= ~(1u << slot);
    if (p.equipCrafted & (1u << slot)) b.crafted = b.count;
    p.equipCrafted &= ~(1u << slot);
    ++p.bagCount;
    p.equipment[(size_t)slot] = 0;
    p.equipCount[(size_t)slot] = 1;
    p.durLost[(size_t)slot] = 0;
    p.equipEnch[(size_t)slot] = ItemEnchants();
    p.equipCharges[(size_t)slot] = INT16_MIN;
    recomputeGear();
    refreshQuestItems();   // parity audit Q2
    return 0;
}

// Item::IsSoulBound: bind-on-pickup and quest items are bound from the start (Item::SetBinding when stored), the others once
// worn (bind on equip) or used (bind on use)
bool World::itemBound(uint32_t entry, uint8_t flags) const {
    if (flags & kBagSoulbound) return true;
    const ItemStats* is = data_ ? data_->itemStat(entry) : nullptr;
    return is && (is->bonding == 1 || is->bonding == 4);
}

bool World::destroyItem(bool worn, int slot, int count) {
    if (!player_) return false;
    CharacterProfile& p = profiles_[0];
    if (worn) {
        if (slot < 0 || slot > 18 || !p.equipment[(size_t)slot]) return false;
        if (count > 0 && count < (int)p.equipCount[(size_t)slot]) {
            p.equipCount[(size_t)slot] = (uint16_t)(p.equipCount[(size_t)slot] - count);
            refreshQuestItems();
            return true;
        }
        p.equipment[(size_t)slot] = 0;
        p.equipCount[(size_t)slot] = 1;
        p.durLost[(size_t)slot] = 0;
        p.equipEnch[(size_t)slot] = ItemEnchants();
        p.equipCharges[(size_t)slot] = INT16_MIN;
        p.equipBound &= ~(1u << slot);
        p.equipCrafted &= ~(1u << slot);
        recomputeGear();
        refreshQuestItems();   // parity audit Q2: destroying a quest item un-completes at once
        return true;
    }
    if (slot < 0 || slot >= p.bagCount || !p.bag[slot].entry) return false;
    if (count > 0 && count < (int)p.bag[slot].count) {   // part of a stack
        p.bag[slot].count = (uint16_t)(p.bag[slot].count - count);
        refreshQuestItems();
        return true;
    }
    for (int i = slot; i + 1 < p.bagCount; ++i) { p.bag[i] = p.bag[i + 1]; }
    --p.bagCount;
    p.bag[p.bagCount] = BagItem();
    refreshQuestItems();
    return true;
}

int World::equipFromBag(int index, int slotsOut[2], int want) {
    slotsOut[0] = slotsOut[1] = -1;
    if (!player_) return 1;
    CharacterProfile& p = profiles_[0];
    if (index < 0 || index >= p.bagCount || !p.bag[index].entry) return 1;
    const ItemTemplate* it = data_ ? data_->item(p.bag[index].entry) : nullptr;
    if (!it) return 1;
    int slot = equipSlotFor(it->inventoryType);
    if (slot < 0) return 1;
    if (it->requiredLevel > player_->level) return 2;
    if (const uint8_t why = canEquip(p.bag[index].entry)) return why == 1 ? 2 : why == 2 ? 4 : why == 3 ? 5 : why == 5 ? 9 : why == 6 ? 11 : 6;   // WoWVita step 3 (9: reputation, 11: honor rank)
    if (const uint8_t why = equipStateBlock(p.bag[index].entry)) return why == 37 ? 7 : 8;   // (stunned / in combat)
    // a one-hander: the off hand when the main hand is taken and it can dual wield (vMaNGOS FindEquipSlot)
    if (it->inventoryType == 13 && slot == 15 && p.equipment[15] && !p.equipment[16] && player_ && knows(*player_, 674)) {
        const ItemTemplate* cur = data_->item(p.equipment[15]);
        if (cur && cur->inventoryType != 17) slot = 16;
    }
    if (it->inventoryType == 22) slot = 16;   // an off-hand weapon
    if (slot == 10 && p.equipment[10] && !p.equipment[11]) slot = 11;   // the second ring / trinket slot if free
    if (slot == 12 && p.equipment[12] && !p.equipment[13]) slot = 13;
    // dropped on a particular slot: the second ring / trinket, or the off hand for a one-hander that can dual wield
    if (want == 11 && it->inventoryType == 11) slot = 11;
    else if (want == 13 && it->inventoryType == 12) slot = 13;
    else if (want == 10 && it->inventoryType == 11) slot = 10;
    else if (want == 12 && it->inventoryType == 12) slot = 12;
    else if (want == 16 && it->inventoryType == 13 && player_ && knows(*player_, 674)) slot = 16;
    else if (want == 15 && it->inventoryType == 13) slot = 15;
    const bool twoHand = it->inventoryType == 17;
    const ItemTemplate* main = data_->item(p.equipment[15]);
    const bool mainIsTwoHand = main && main->inventoryType == 17;
    // a two-hander frees the off hand (into the backpack); an off-hand item sends a two-hander back
    int freeSlot = -1;
    const uint32_t old0 = p.equipment[(size_t)slot];
    if ((twoHand && p.equipment[16]) || (slot == 16 && mainIsTwoHand)) {
        freeSlot = twoHand ? 16 : 15;
        // the item pushed out of the other hand needs a slot of its own: the one the new item leaves is free only when nothing
        // of the swapped hand takes it (an old item goes there); with a full bag it was dropped on slot 0 over another item
        if (old0 != 0 && freeVSlotFor(p.equipment[(size_t)freeSlot]) < 0) return 3;
    }
    const uint32_t newEntry = p.bag[index].entry;
    // remainders 22 (I6): Player::CanEquipUniqueItem - a unique-equipped item (ITEM_FLAG_UNIQUE_EQUIPPED,
    // in the pack's item flags) cannot be worn twice; the slot it swaps into is excepted, so replacing
    // the worn copy with the bag copy still works. Code 10: EQUIP_ERR_ITEM_CANT_BE_EQUIPPED.
    if (const ItemStats* uis = data_->itemStat(newEntry); uis && (uis->flags & 0x80000u))
        for (int s = 0; s < 19; ++s)
            if (s != slot && p.equipment[(size_t)s] == newEntry) return 10;
    const uint32_t old = p.equipment[(size_t)slot];
    const uint16_t newCount = p.bag[index].count, oldCount = p.equipCount[(size_t)slot];
    const uint16_t newLost = p.bag[index].durLost, oldLost = p.durLost[(size_t)slot];
    const ItemEnchants newEnch = p.bag[index].ench, oldEnch = p.equipEnch[(size_t)slot];   // (batch C2: they go with the item)
    const int16_t newCharges = p.bag[index].spellCharges, oldCharges = p.equipCharges[(size_t)slot];   // I5: charges go with the item
    // Player::EquipItem: bind on equip / pickup / quest items are bound once worn (Item::SetBinding)
    const ItemStats* nis = data_->itemStat(newEntry);
    const bool newBound = (p.bag[index].flags & kBagSoulbound) || (nis && (nis->bonding == 1 || nis->bonding == 2 || nis->bonding == 4));
    const bool oldBound = (p.equipBound >> slot) & 1u;
    p.equipBound = newBound ? (p.equipBound | (1u << slot)) : (p.equipBound & ~(1u << slot));
    const bool newCrafted = craftedOf(p.bag[index]) > 0, oldCrafted = (p.equipCrafted >> slot) & 1u;   // (one worn item: crafted or not)
    p.equipCrafted = newCrafted ? (p.equipCrafted | (1u << slot)) : (p.equipCrafted & ~(1u << slot));
    p.equipment[(size_t)slot] = newEntry;
    p.equipCount[(size_t)slot] = newCount;
    p.durLost[(size_t)slot] = newLost;
    p.equipEnch[(size_t)slot] = newEnch;
    p.equipCharges[(size_t)slot] = newCharges;
    // Player::ApplyEquipCooldown: 30 s on the on-use spell (unless ITEM_FLAG_NO_EQUIP_COOLDOWN);
    // an already-running cooldown is kept as it is, never shortened or extended
    if (nis && !(nis->flags & 0x80u) && player_ && useSpellEngine()) {
        UnitSpellState& st = spellState(*player_);
        for (const ItemSpell& sp : nis->spells)
            if (sp.spell && sp.trigger == 0) {
                auto c = st.cooldownEnd.find(sp.spell);
                if (c == st.cooldownEnd.end() || c->second <= now_) st.cooldownEnd[sp.spell] = now_ + 30000;
            }
    }
    if (old) {
        p.bag[index].entry = old;
        p.bag[index].count = oldCount;
        p.bag[index].durLost = oldLost;
        p.bag[index].ench = oldEnch;
        p.bag[index].spellCharges = oldCharges;
        p.bag[index].flags = oldBound ? kBagSoulbound : 0;
        p.bag[index].crafted = oldCrafted ? oldCount : 0;
    } else {
        for (int i = index; i + 1 < p.bagCount; ++i) { p.bag[i] = p.bag[i + 1]; }
        --p.bagCount;
        p.bag[p.bagCount] = BagItem();
    }
    slotsOut[0] = slot;
    if (freeSlot >= 0 && p.equipment[(size_t)freeSlot]) {
        BagItem& b = p.bag[p.bagCount];
        b = BagItem();
        b.entry = p.equipment[(size_t)freeSlot];
        b.count = p.equipCount[(size_t)freeSlot];
        b.slot = (uint8_t)std::max(0, freeVSlotFor(b.entry));
        b.durLost = p.durLost[(size_t)freeSlot];
        p.durLost[(size_t)freeSlot] = 0;
        b.ench = p.equipEnch[(size_t)freeSlot];
        p.equipEnch[(size_t)freeSlot] = ItemEnchants();
        b.spellCharges = p.equipCharges[(size_t)freeSlot];
        p.equipCharges[(size_t)freeSlot] = INT16_MIN;
        if (p.equipBound & (1u << freeSlot)) b.flags |= kBagSoulbound;
        p.equipBound &= ~(1u << freeSlot);
        if (p.equipCrafted & (1u << freeSlot)) b.crafted = b.count;
        p.equipCrafted &= ~(1u << freeSlot);
        ++p.bagCount;
        p.equipment[(size_t)freeSlot] = 0;
        p.equipCount[(size_t)freeSlot] = 1;
        slotsOut[1] = freeSlot;
    }
    recomputeGear();
    refreshQuestItems();   // parity audit Q2
    return 0;
}

void World::addMoneyToPlayer(uint32_t copper, uint32_t nowMs) {
    if (!player_ || !copper) return;
    player_->money += copper;
    profiles_[0].money = player_->money;
    refreshQuestItems();   // parity audit Q2: Player::MoneyChanged toggles a money objective complete
    emit(SimEvent::Looted, player_->guid, 0, 0, (int32_t)copper);
    (void)nowMs;
}

void World::addXp(Entity& e, uint32_t xp, uint32_t nowMs, uint64_t victim, uint32_t rested) {
    if (!e.self && !e.bot) return;
    if (!xp && !rested) return;
    if (e.self && e.level >= kMaxLevel) return;   // (parity sweep 4: no XP past the last level)
    if (e.self && !e.alive()) return;            // (Player::GiveXP: the dead gain nothing)
    xp += rested;
    e.levelXp += xp;
    const uint8_t levelBefore = e.level;
    emit(SimEvent::XpGain, e.guid, victim, rested, (int32_t)xp, victim ? 0 : 1);   // (school: 0 a kill, 1 anything else)
    while (e.nextLevelXp && e.levelXp >= e.nextLevelXp && e.level < kMaxLevel) {
        e.levelXp -= e.nextLevelXp;
        ++e.level;
        if (useSpellEngine() && e.self) {   // WoWVita: the pack's XP table and level stats
            e.nextLevelXp = xpToNext(e.level);
            refreshSkills();   // WoWVita step 3: weapon / defense maxima
            recalcStats(e);
            e.hp = (int32_t)e.maxHp;
            // Player::GiveLevel: mana and energy full, rage capped at its maximum
            if (e.powerType == 0 || e.powerType == 3) e.power = (int32_t)e.maxPower;
            else if (e.power > (int32_t)e.maxPower) e.power = (int32_t)e.maxPower;
        } else {
            e.nextLevelXp = xpForNextLevel(e.level);
            e.maxHp += 20;
            e.hp = (int32_t)e.maxHp;
            e.maxPower += 15;
            e.power = (int32_t)e.maxPower;
        }
        emit(SimEvent::LevelUp, e.guid, 0, 0, e.level);
        petOwnerLeveled(e, 0);
    }
    if (e.self && e.level > levelBefore) companionPlayerLeveled(nowMs);   // companions cheer
    CharacterProfile& p = profiles_[0];
    p.level = e.level;
    p.xp = e.levelXp;
    p.nextXp = e.nextLevelXp;
    p.maxHp = e.maxHp;
    p.maxPower = e.maxPower;
    p.hp = e.hp;
    p.power = e.power;
    (void)nowMs;
}

// ---------------------------------------------------------------- auras and regen
void World::tickAuras(Entity& e, uint32_t nowMs) {
    for (int i = 0; i < e.auraCount;) {
        Aura& a = e.auras[i];
        if (a.endMs && nowMs >= a.endMs) { removeAura(e, i); continue; }
        if (a.kind == (uint8_t)SpellKind::Dot && a.nextTickMs && nowMs >= a.nextTickMs) {
            a.nextTickMs = nowMs + 2000;
            const SpellDef* s = data_ ? data_->spell(a.spell) : nullptr;
            if (s && s->tickMs) a.nextTickMs = nowMs + s->tickMs;
            Entity* caster = entity(a.caster);
            if (caster && caster->alive()) applyDamage(*caster, e, a.amount, a.spell, a.school, nowMs);
            else if (e.alive()) {
                e.hp -= a.amount;
                emit(SimEvent::Damage, a.caster, e.guid, a.spell, a.amount, a.school);
                if (e.hp <= 0) { e.hp = 0; if (caster) onDeath(e, *caster, nowMs); else { e.dead = true; emit(SimEvent::Death, e.guid, 0, 0, 0); } }
            }
            // applyDamage may have changed auraCount through onDeath; re-check the slot.
            if (!e.alive()) return;
        }
        ++i;
    }
}

void World::tickRegen(Entity& e, uint32_t nowMs) {
    if (!e.alive() || e.objType != 3) return;
    if (e.powerType == 2 && e.petOwner && e.power < (int32_t)e.maxPower && (nowMs / 4000) != ((nowMs - kSimStepMs) / 4000)) {
        // Pet::RegenerateFocus: 25 every 4 s, MOD_POWER_REGEN_PERCENT (110) of focus on top (Bestial Discipline).
        // Focus regen is a hunter-pet rule; a wild focus creature does not regenerate it.
        float add = 25.0f;
        if (const UnitSpellState* st = spellStateIf(e))
            for (int i = 0; i < st->auraCount; ++i)
                for (int k = 0; k < 3; ++k)
                    if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == 110 && st->auras[i].misc[k] == 2)
                        add *= (float)(st->auras[i].amount[k] + 100) / 100.0f;
        e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + (int32_t)add);
    }
    // parity audit N6: Creature::RegenerateAll has no energy or rage branch - a creature's rage does
    // not decay and its energy does not refill (those are player rules). The old code also let pets,
    // charmed and no-pack-stats creatures regen every 50 ms step (full mana in under 2 s).
    if (e.incomingDamage > 0 && (nowMs % 1000) < kSimStepMs) e.incomingDamage = e.incomingDamage * 3 / 4;
    // Combat is the threat list / brain state (IsInCombat), not "damaged in the last 5 s": a creature
    // evading home is out of combat and regens on the way; one momentarily victimless with threat
    // remaining does not suddenly heal a third in combat.
    bool combat = e.victim != 0 || e.threatCount > 0;
    bool healthCombat = combat;
    if (auto bit = brains_.find(e.guid); bit != brains_.end()) {
        combat = bit->second.inCombat && !bit->second.evading;
        // parity audit N6: RegenerateAll(update_diff, IsEvadeBecauseTargetNotReachable) - past 3 s
        // unreachable the health regen runs as out of combat (skipCombatCheck); mana still
        // follows IsInCombat, so only the health side drops the combat gate
        healthCombat = combat && bit->second.unreachableMs <= 3000;
    }
    const bool owned = e.petOwner != 0 || e.charmedBy != 0;
    bool polymorphed = false;
    if (const UnitSpellState* st = spellStateIf(e))
        for (int i = 0; i < st->auraCount && !polymorphed; ++i)
            if (const SpellInfo* ps = data_ ? data_->spellInfo(st->auras[i].spell) : nullptr)
                for (int j = 0; j < 3; ++j)
                    if ((st->auras[i].effMask & (1 << j)) && st->auras[i].type[j] == 56 && ps->name.rfind("Polymorph", 0) == 0)
                        polymorphed = true;
    // Creature::RegenerateAll: every 5 s (REGEN_TIME_CREATURE_FULL), first tick 200 ms after spawn.
    if (!e.nextRegenMs) e.nextRegenMs = nowMs + 200;
    if (nowMs < e.nextRegenMs) return;
    e.nextRegenMs = nowMs + 5000;
    const CreatureAIInfo* ai = data_ ? data_->creatureAIInfo(e.entry) : nullptr;
    if (e.noRegen) return;   // a script cleared CSTATE_REGEN_HEALTH (WC Disciple while protected)
    if (ai && ai->regeneration == 0) return;   // CREATURE_STATIC_FLAG_NO_AUTOMATIC_REGEN: no health or mana regen, evade included
    if ((!healthCombat || polymorphed) && e.hp < (int32_t)e.maxHp) {
        int32_t add;
        if (owned && polymorphed) add = (int32_t)(e.maxHp / 10);
        else if (owned) {   // GetRegenHPPerSpirit x 4 per tick
            const float spi = e.createSpi;
            float per = 0;
            switch (e.unitClass) {
                case 11: case 8: per = spi * 0.11f + 1.0f; break;
                case 3: per = spi * 0.43f - 5.5f; break;
                case 2: per = spi * 0.25f; break;
                case 5: per = spi * 0.15f + 1.4f; break;
                case 4: per = spi * 0.84f - 13.0f; break;
                case 7: per = spi * 0.28f - 3.6f; break;
                case 9: per = spi * 0.12f + 1.5f; break;
                case 1: per = spi * 1.26f - 22.6f; break;
                default: break;
            }
            add = (int32_t)(std::max(0.0f, per) * 4.0f);
        } else add = (int32_t)(e.maxHp / 3);   // wild creature, out of combat or polymorphed
        e.hp = std::min<int32_t>((int32_t)e.maxHp, e.hp + add);
    }
    if (e.powerType == 0 && e.maxPower && e.power < (int32_t)e.maxPower) {
        int32_t add = 0;
        if (combat || owned) {
            const UnitSpellState* ss = spellStateIf(e);
            const bool recent = ss && ss->lastManaSpendMs && nowMs - ss->lastManaSpendMs < 5000;
            if (!recent) {
                // Creature::UpdateManaRegen over GetRegenMPPerSpirit (which halves the per-2 s table):
                // per 5 s = 2.5 x per x MOD_POWER_REGEN_PERCENT + MOD_POWER_REGEN (mp5) + 0.6 x sqrt(int).
                // The old code skipped the halving and both auras, roughly doubling caster-mob regen.
                const float spirit = e.createSpi;
                float per = 0;
                switch (e.unitClass) {
                    case 11: case 3: case 2: case 9: per = spirit / 5.0f + 15.0f; break;
                    case 8: case 5: per = spirit / 4.0f + 12.5f; break;
                    case 7: per = spirit / 5.0f + 17.0f; break;
                    default: break;
                }
                float mp5 = 0, pct110 = 1.0f;   // aura 85 / 110 with misc = POWER_MANA
                if (ss)
                    for (int i = 0; i < ss->auraCount; ++i)
                        for (int k = 0; k < 3; ++k) {
                            if (!(ss->auras[i].effMask & (1 << k)) || ss->auras[i].misc[k] != 0) continue;
                            if (ss->auras[i].type[k] == 85) mp5 += (float)ss->auras[i].amount[k] * (float)std::max<uint8_t>(1, ss->auras[i].stacks);
                            if (ss->auras[i].type[k] == 110) pct110 += (float)ss->auras[i].amount[k] * (float)std::max<uint8_t>(1, ss->auras[i].stacks) / 100.0f;
                        }
                const float regen = 2.5f * per * pct110 + mp5 +
                                    0.6f * std::sqrt(std::max(0.0f, e.createInt));
                add = (int32_t)regen;
                if (rng_.below(10000) < (uint32_t)((regen - (float)add) * 10000.0f)) ++add;   // round_float_chance
            }
        } else add = (int32_t)(e.maxPower / 3);
        e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + add);
    }
}

// ---------------------------------------------------------------- creature AI
void World::selectCreatureTarget(Entity& e, uint32_t nowMs) {
    if (e.reactState == 0) { e.victim = e.target = 0; return; }   // batch L: REACT_PASSIVE - it fights no one
    const uint64_t top = highestThreatTarget(e);
    if (top) {
        Entity* t = entity(top);
        if (t && t->alive()) { e.victim = top; e.target = top; return; }
    }
    // No threat: look for the nearest hostile party member inside the aggro radius.
    if (e.reactState == 1) return;   // batch L: REACT_DEFENSIVE - only what attacks it
    const CreatureTemplate* c = data_ ? data_->creature(e.entry) : nullptr;
    const float aggro = e.aggroOverride > 0.0f ? e.aggroOverride : c ? std::max(4.0f, c->aggroRange) : 10.0f;
    Entity* best = nullptr;
    float bestD = aggro + 40.0f;
    auto consider = [&](Entity* p) {
        if (!p || !p->alive() || !hostileTowards(e, *p)) return;
        const float d = dist2d(e.x, e.y, p->x, p->y);
        // MOD_DETECT_RANGE (91) sits on the creature (Soothe Animal, Mind Soothe), MOD_DETECTED_RANGE (152) on the target
        const float range = std::max(0.0f, aggro + auraTypeSum(e, 91) + auraTypeSum(*p, 152));
        if (d < range && d < bestD) {
            if (stealthHidden(e, *p, nowMs) || inaccessibleFor(e, *p)) return;   // (Unit::CanDetectStealthOf; IsInAccessablePlaceFor)
            bestD = d; best = p;
        }
    };
    consider(player_);
    for (Entity* b : bots_) consider(b);
    if (best) {
        e.victim = best->guid;
        e.target = best->guid;
        addThreat(e, best->guid, 10);
    }
    (void)nowMs;
}

void World::tickCreature(Entity& e, uint32_t nowMs) {
    // the client moves it (Unit::Possess: its AI is off while the player holds it) - a
    // possessed pet still goes through tickPet, whose possessed branch is PetAI::UpdateAI's
    // player-controlled part (far-despawn exemption, _needToStop, care/happiness, corpse)
    if (e.guid == steered_ && e.alive() && !e.petOwner) return;
    if (e.petOwner) {
        if (e.tramRide && !e.victim) { e.moving = false; return; }   // T2: a ship/tram passenger is carried, not pathed
        e.tramRide = 0;
        tickPet(e, nowMs);
        return;
    }   // (parity pass: a pet, totem or guardian of the party's)
    if (useSpellEngine() && data_->hasCreatureAI) { tickCreatureAI(e, nowMs); return; }   // WoWVita step 6
    if (e.dead) {
        if (e.respawnAtMs && nowMs >= e.respawnAtMs) {
            const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
            // remainders 48: a linked slave / beaten instance boss stays dead while its condition holds
            if (!e.summoned && idx >= 1 && (bossLockoutDone(e.entry) || !linkedSpawnAllowed(idx - 1, nowMs)))
                e.respawnAtMs = nowMs + 5000;
            else respawn(e, nowMs);
        }
        return;
    }
    // Evade: too far from home, or the target is unreachable for too long.
    if (e.victim) {
        Entity* t = entity(e.victim);
        if (!t || !t->alive()) { e.victim = e.target = 0; e.threatCount = 0; }
        else if (dist2d(e.x, e.y, e.homeX, e.homeY) > kEvadeDist ||
                 (dist2d(e.x, e.y, t->x, t->y) > kAggroLeash && nowMs - e.lastDamageMs > 5000)) {
            e.victim = e.target = 0;
            e.threatCount = 0;
            e.auraCount = 0;
            if (auto it = spellState_.find(e.guid); it != spellState_.end()) {   // WoWVita: the engine's auras go too
                const UnitSpellState& st = it->second;
                if (st.baseKnown) { e.maxHp = st.bMaxHp; e.armor = st.bArmor; e.dmgMin = st.bMin; e.dmgMax = st.bMax; e.attackMs = st.bAttackMs; e.speed = st.bSpeed; }
                for (int i = 0; i < st.auraCount; ++i) emit(SimEvent::AuraRemoved, e.guid, st.auras[i].caster, st.auras[i].spell, -1, 0, 0);
                spellState_.erase(it);
                UnitSpellState& fresh = spellState(e);   // (empty: its aura fields are cleared on the client)
                fresh.auraFieldsDirty = true;
            }
            e.hp = (int32_t)e.maxHp;
            e.x = e.homeX; e.y = e.homeY; e.z = e.homeZ; e.o = e.homeO;
            e.aiState = 0;
            emit(SimEvent::ThreatChanged, e.guid, 0, 0, 0);
        }
    }
    if (auto it = spellState_.find(e.guid); it != spellState_.end()) {   // WoWVita step 2: held by the player's spells
        const UnitSpellState& st = it->second;
        if (st.stunned || e.stunnedUntilMs > nowMs) { e.moving = false; return; }
        if (st.feared || st.confused) { heldMovement(e, st, nowMs); return; }   // runs about, does not fight
        e.heldMove = 0;
        if (st.rooted) {   // fights where it stands
            Entity* t = e.victim ? entity(e.victim) : nullptr;
            e.moving = false;
            if (t && t->alive() && inMeleeRange(e, *t) && nowMs >= e.nextSwingMs) resolveSwing(e, *t, nowMs);
            return;
        }
    }
    if (e.victim && e.reactState != 0) { if (const uint64_t nv = selectNextVictim(e)) e.victim = e.target = nv; }   // (parity audit F6)
    if (!e.victim) selectCreatureTarget(e, nowMs);
    if (!e.victim) {
        // wander home slowly if displaced
        if (dist2d(e.x, e.y, e.homeX, e.homeY) > 1.0f) moveToward(e, e.homeX, e.homeY, nowMs, 0.5f);
        return;
    }
    Entity* t = entity(e.victim);
    if (!t || !t->alive()) { e.victim = e.target = 0; return; }
    e.o = angleTo(e.x, e.y, t->x, t->y);
    if (dist2d(e.x, e.y, t->x, t->y) > meleeReachOf(e, *t)) {
        moveToward(e, t->x, t->y, nowMs, kMeleeReach * 0.9f);
        if (e.castSpell) cancelCast(e, 35, nowMs);
        return;
    }
    // In reach: use a creature ability occasionally (damage spells only in the sample data).
    if (e.nextAbilityMs && nowMs >= e.nextAbilityMs && e.spellCount && !e.castSpell) {
        const uint32_t sp = e.spells[(uint32_t)rng_.below(e.spellCount)];
        if (data_ && data_->spell(sp)) {
            const SpellDef* sd = data_->spell(sp);
            if (sd->kind == SpellKind::Damage || sd->kind == SpellKind::Dot || sd->kind == SpellKind::Melee)
                tryCast(e, sp, t->guid, nowMs);
        }
        e.nextAbilityMs = nowMs + 6000 + rng_.below(4000);
    }
}

// ---------------------------------------------------------------- step
void World::tickEntity(Entity& e, uint32_t nowMs, bool isPlayer) {
    if (!e.used) return;
    if ((e.self || e.bot) && e.alive() && !e.flying) recordTrail(e);   // (batch A: footsteps for chasers)
    if (e.incomingDamage && (nowMs % 1000) < kSimStepMs) e.incomingDamage = e.incomingDamage * 3 / 4;
    tickAuras(e, nowMs);
    if (!e.used) return;
    // WoWVita step 2: the spell engine (the player's casts, auras and regen; the auras it put on others)
    const bool engine = useSpellEngine() && (e.self || spellState_.count(e.guid));
    const bool character = engine && engineChar(e);   // the player, and (step 8) its companions
    if (engine) {
        if (character) engineTick(e, nowMs);
        else {
            engineAuraTick(e, nowMs);
            if (e.used && e.alive() && !e.self) engineCastTick(e, nowMs);   // WoWVita step 6: creatures' own casts
        }
        if (!e.used) return;
    }
    if (!e.alive()) {
        if (e.objType == 3) tickCreature(e, nowMs);
        else if (e.bot && e.respawnAtMs && nowMs >= e.respawnAtMs) respawn(e, nowMs);
        return;
    }
    if (!character) tickRegen(e, nowMs);
    if (e.castSpell && nowMs >= e.castEndMs) finishCast(e, nowMs);
    if (e.objType == 3) {
        // a town full of idle citizens (Booty Bay: a couple of hundred) cost the sim - and the wall / ground queries of every one
        // of their steps - too much on the Vita: the ones far from the player that are doing nothing think a step in four and
        // walk four steps' worth (nothing near, fighting, casting, scripted or summoned is touched)
        const bool idleFar = player_ && !e.victim && !e.castSpell && !e.petOwner && !e.summoned && !e.charmedBy && e.threatCount == 0 &&
                             !e.keepFar && nowMs - e.lastDamageMs > 8000 && e.aiState == 0 &&
                             dist2d(e.x, e.y, player_->x, player_->y) > 45.0f &&
                             nowMs >= e.pathRunUntilMs;   // (a running one - Stormwind's patrolling guards - would jump 1.4 yd five times a second: it ticks every step)
        if (idleFar) {
            if (((nowMs / kSimStepMs) + (uint32_t)(e.guid & 3)) & 3u) return;
            stepMul_ = 4.0f;
            tickCreature(e, nowMs);
            stepMul_ = 1.0f;
            return;
        }
        tickCreature(e, nowMs);
    } else if (e.bot) {
        if (e.tramRide) { e.moving = false; return; }
        tickBot(e, nowMs);
        if (e.moving) {
            float mx = e.moveX, my = e.moveY, stop = e.moveStopAt;
            // (batch A: a companion that can't see where it goes takes the player's way - the newest footstep it can see)
            // Decided four times a second, as chaseTo: up to 33 sight lines each, for every companion at every step, stalled cities (#358)
            if (losFn && player_ && e.botIndex >= 0 && e.botIndex < kMaxGroup) {
                BotWay& way = botWay_[(size_t)e.botIndex];
                if (nowMs - way.atMs >= 250 || way.guid != e.guid || (way.detour && std::hypot(way.x - e.x, way.y - e.y) < 1.0f)) {
                    way = BotWay{e.guid, nowMs, false, 0, 0};
                    if (!losFn(e.x, e.y, e.z + 1.6f, mx, my, e.z + 1.6f)) {
                        const Trail& tr = trails_[0];
                        for (int k = 1; k <= tr.n; ++k) {
                            const int i = (tr.head - k + 64) % 32;
                            if (losFn(e.x, e.y, e.z + 1.6f, tr.x[i], tr.y[i], tr.z[i] + 1.6f)) {
                                if (std::hypot(tr.x[i] - e.x, tr.y[i] - e.y) > 1.0f) { way.detour = true; way.x = tr.x[i]; way.y = tr.y[i]; }
                                break;
                            }
                        }
                    }
                }
                if (way.detour) { mx = way.x; my = way.y; stop = 0.5f; }
            }
            moveToward(e, mx, my, nowMs, stop);
        }
    }
    // Auto-attack
    if (e.victim && e.alive()) {
        Entity* t = entity(e.victim);
        if (!t || !t->alive()) { e.victim = e.target = 0; }
        else if (nowMs >= e.nextSwingMs && !(e.objType == 3 && e.aiNoMelee)) {   // (step 6: a casting / ranged creature)
            if (character) {   // WoWVita: the player's (and step 8: a companion's) swing: attack table, next-swing abilities
                if (inMeleeRange(e, *t) && !spellState(e).castSpell && !spellState(e).channelSpell) {
                    if (e.self && !facingOk(e, *t)) noteBadFacing(e, *t, nowMs);   // #204: held, as online
                    else {
                        if (!e.self) e.o = std::atan2(t->y - e.y, t->x - e.x);   // a companion faces its target; the player is the client's
                        engineMeleeSwing(e, *t, nowMs);
                    }
                }
            } else if (e.self && inMeleeRange(e, *t) && !facingOk(e, *t)) {
                noteBadFacing(e, *t, nowMs);   // #204: held, as online (the no-spell-engine path too)
            } else {
                resolveSwing(e, *t, nowMs);
            }
        }
        // the off hand (dual wield, parity pass): its own timer, half damage, the white-swing table (+19 % miss).
        // UpdateMeleeAttackingState keeps the hands apart: a swing pushes the other hand out to 200 ms
        // (ATTACK_DISPLAY_DELAY) when it was due sooner, so the two never land together
        if (character && e.victim && t && t->alive()) {
            UnitSpellState& st = spellState(e);
            if (e.self && st.offAttackMs && inMeleeRange(e, *t) && !st.castSpell && !st.channelSpell && !facingOk(e, *t)) noteBadFacing(e, *t, nowMs);
            else if (st.offAttackMs && knows(e, 674) && inMeleeRange(e, *t) && !st.castSpell && !st.channelSpell) {
                if (!st.nextOffSwingMs || st.nextOffSwingMs + 5000 < nowMs) st.nextOffSwingMs = nowMs + st.offAttackMs / 2;
                if (nowMs >= st.nextOffSwingMs && !st.stunned && !st.feared && !st.confused && !st.pacified) {
                    st.nextOffSwingMs = nowMs + st.offAttackMs;
                    if (!e.extraAtk && e.nextSwingMs < nowMs + 200) e.nextSwingMs = nowMs + 200;
                    const int32_t lo = (int32_t)st.offDmgMin, hi = (int32_t)std::max(st.offDmgMin, st.offDmgMax);
                    procHand_ = 16;
                    meleeHit(e, *t, std::max(1, (int32_t)(rng_.range(lo, hi) * (1.0f + auraTypeSum(e, 122) / 100.0f))), nullptr, 0, nowMs);
                    procHand_ = 15;   // MOD_OFFHAND_DAMAGE_PCT (Dual Wield Specialization)
                }
            }
        } else if (e.objType == 3 && e.victim && t && t->alive() && !e.aiNoMelee && (e.virtInfo[1][0] & 0xFF) == 2 &&
                   inMeleeRange(e, *t) && e.stunnedUntilMs <= nowMs && !e.castSpell) {
            // a creature with a weapon in its virtual off hand swings it too (HaveOffhandWeapon): the same swing
            // time as the main hand, a quarter of its damage (base weapon damage halved at creation, then the
            // off hand's 0.5 total percent - Creature::InitStatsForLevel / UpdateDamagePhysical)
            UnitSpellState& st = spellState(e);
            if (st.stunned || st.feared || st.confused || st.pacified || st.castSpell || st.channelSpell) { /* held: no off swing */ }
            else {
                if (!st.nextOffSwingMs || st.nextOffSwingMs + 5000 < nowMs) st.nextOffSwingMs = nowMs + e.attackMs / 2;
                if (nowMs >= st.nextOffSwingMs) {
                    st.nextOffSwingMs = nowMs + e.attackMs;
                    if (!e.extraAtk && e.nextSwingMs < nowMs + 200) e.nextSwingMs = nowMs + 200;
                    procHand_ = 16;
                    meleeHit(e, *t, std::max(1, rollMeleeDamage(e) / 4), nullptr, 0, nowMs);
                    procHand_ = 15;
                }
            }
        }
    }
    (void)isPlayer;
}

void World::step(uint32_t nowMs) {
    if (!lastStepMs_) lastStepMs_ = nowMs;
    if (nowMs < lastStepMs_) lastStepMs_ = nowMs;   // a clock reset must not stall the world
    uint32_t steps = 0;
    while (nowMs - lastStepMs_ >= kSimStepMs && steps < 3) {   // (3 at most: a heavy town frame must not be followed by a burst of catch-up that makes the next one heavier still)
        lastStepMs_ += kSimStepMs;
        now_ = lastStepMs_;
        ++tick_;
        pathSearches_ = 0; navSearches_ = 0;
        // Deterministic pool order: index order.
        for (Entity& e : pool_) tickEntity(e, now_, e.self);
        for (Entity* b : bots_) if (b) companionEnvironmentTick(*b, now_, kSimStepMs);   // remainders 24 (T3): breath / fatigue / lava / falls
        tickCompanionEmotes(now_);   // companions mirror emotes / cheer / cry / roar
        updateThreatDecay(now_);
        tickDbScripts(now_);   // batch B: the database scripts' delayed steps, escorts
        if (!escorts_.empty()) tickEscorts(now_);
        if (shakes_.active || arko_.active || cork_.active) tickEscortScripts(now_);   // Shakes O'Breen's naga, Arko'narin's strikes, the Gizelton Caravan
        if (inst_.map) instanceTick(now_);   // batch H: the hand-ported raid encounters
        if (affray_.active) tickQuestEvents(now_);   // batch I
        tickEnchants(now_);   // batch C2
        if (duelWith_) tickDuel(now_);
        tickTurned(now_);
        if (!windSummons_.empty()) tickWindSummons(now_);   // Kalimdor audit
        if (!followers_.empty()) tickFollowers(now_);
        tickEkQuests(now_);   // EK audit
        if (grenka_.active || !magnets_.empty() || kindal_.active || aqg_.active || aqGong_.active) tickKalimdorSummons(now_);
        if (omen_.guid) tickOmen(now_);   // WoWVita: the Lunar Festival's Omen (offline_events.cpp)
        tickDragons(now_);   // parity scripts: the Dragons of Nightmare (offline_dragons.cpp)
        tickScourge(now_);   // parity scripts: the Scourge Invasion stage 1 (offline_scourge.cpp)
        tickMobs(now_);      // parity scripts: quest NPCs and objects (offline_mobs.cpp)
        tickWorldScripts(now_);   // parity scripts: Lazy Peons, Mushgog, Jinxed Hoodoo Pile (offline_world_scripts.cpp)
        ++steps;
    }
    // Too far behind (a long loading screen): drop the backlog rather than run a burst of catch-up.
    if (nowMs - lastStepMs_ > 3 * kSimStepMs) lastStepMs_ = nowMs;
    now_ = nowMs;
    updateActivation(nowMs, false);
}

// ---------------------------------------------------------------- WoWVita: the spawn grid
namespace {
constexpr float kCellYards = 64.0f;
constexpr float kAppearDist = 100.0f;   // a spawn this close to the player gets a creature
constexpr float kVanishDist = 130.0f;   // a creature (and its home) this far away goes back to the list
constexpr float kMapGridYards = 533.33333f; // vMaNGOS SIZE_OF_GRIDS (16 x 33.333 yd cells); grid boundaries
                                             // sit at multiples of it (ComputeGridPair), not half a grid off
inline int64_t cellKey(int cx, int cy) { return ((int64_t)cx << 32) ^ (int64_t)(uint32_t)cy; }
inline int cellOf(float v) { return (int)std::floor(v / kCellYards); }
inline int gridOf(float v) { return (int)std::floor(v / kMapGridYards); }
}  // namespace

bool World::gridResidentAt(float x, float y) const {
    return gridResidency_.count(cellKey(gridOf(x), gridOf(y))) != 0;
}

// vMaNGOS grid loading/unloading (Map::LoadMapCellsAround, GridStates): the grids the activation
// distance (Visibility.Distance.Continents 100 / .Instances 170) around the player reaches are loaded -
// Cell::Visit over the 33.333 yd cells of the square, with VisitCircle's octagon cut when the square
// spans more than 4 cells each way (both stock distances do), so a diagonal neighbour grid touched
// only by the square's corner cells does not load. The player's own grid is ACTIVE (rechecked every
// GridCleanUpDelay/10), a neighbour loaded only by that visit goes straight to REMOVAL with the full
// delay. An ACTIVE grid with nobody near it (the
// player within the grid expanded by ceil(dist / 33.333) + 1 cells, ActiveObjectsNearGrid) drops to
// REMOVAL; a REMOVAL grid whose timer runs out with nobody near unloads, and merely being near at expiry
// only re-arms the timer - walking back into the grid is what rescues it (ACTIVE again). GridUnload off,
// and battleground maps, never unload. Only residency is modelled here: which creatures are in the pool
// stays the 100/130 yd activation below, as before.
void World::updateGridResidency(uint32_t nowMs) {
    if (!player_) return;
    const uint32_t delay = g_realm.gridCleanUpDelayMs ? g_realm.gridCleanUpDelayMs : 300000;
    const uint32_t map = currentMap();
    const float dist = (map == 0 || map == 1) ? g_realm.visibilityContinents : g_realm.visibilityInstances;
    const float px = player_->x, py = player_->y;
    const int pgx = gridOf(px), pgy = gridOf(py);
    // Cell::CalculateCellArea + Visit/VisitCircle (CellImpl.h), in cells of SIZE_OF_GRIDS/16 whose
    // boundaries, like the grids', sit at multiples of their width: the visited cells' grids load.
    constexpr float kGridCellYards = kMapGridYards / 16.0f;
    auto cellOf33 = [](float v) { return (int)std::floor(v / kGridCellYards); };
    auto gridOfCell = [](int c) { return c >= 0 ? c / 16 : -((-c + 15) / 16); };
    const int bx = cellOf33(px - dist), ex = cellOf33(px + dist);
    const int by = cellOf33(py - dist), ey = cellOf33(py + dist);
    const bool circle = (ex - bx) > 4 && (ey - by) > 4;
    const int xShift = circle ? (int)std::ceil((ex - bx) * 0.3f - 0.5f) : 0;
    for (int cy = by; cy <= ey; ++cy)
        for (int cx = bx; cx <= ex; ++cx) {
            if (circle) {   // the octagon: side columns lose a cell at each end per step out
                const int out = cx < bx + xShift ? bx + xShift - cx : cx > ex - xShift ? cx - (ex - xShift) : 0;
                if (cy < by + out || cy > ey - out) continue;
            }
            const int gx = gridOfCell(cx), gy = gridOfCell(cy);
            const int64_t key = cellKey(gx, gy);
            auto it = gridResidency_.find(key);
            if (it == gridResidency_.end()) {
                const bool own = gx == pgx && gy == pgy;
                gridResidency_[key] = GridResidency{(uint8_t)(own ? 1 : 2), nowMs + (own ? delay / 10 : delay)};
            } else if (gx == pgx && gy == pgy && it->second.state != 1) {
                it->second = GridResidency{1, nowMs + delay / 10};   // re-entering rescues a removal grid
            }
        }
    const float near = ((float)std::ceil(dist / 33.33333f) + 1.0f) * 33.33333f;
    const bool neverUnload = !g_realm.gridUnload || map == 30 || map == 489 || map == 529;
    for (auto it = gridResidency_.begin(); it != gridResidency_.end();) {
        GridResidency& g = it->second;
        if (nowMs < g.nextCheckMs) { ++it; continue; }
        const int gx = (int)(it->first >> 32), gy = (int)(uint32_t)it->first;
        const bool nearGrid = px >= gx * kMapGridYards - near && px < (gx + 1) * kMapGridYards + near &&
                              py >= gy * kMapGridYards - near && py < (gy + 1) * kMapGridYards + near;
        if (g.state == 1) {
            if (nearGrid) g.nextCheckMs = nowMs + delay / 10;
            else g = GridResidency{2, nowMs + delay};
            ++it;
        } else if (neverUnload || nearGrid) {
            g.nextCheckMs = nowMs + delay;
            ++it;
        } else if ([&] {   // r14: an active object in the grid locks it (ObjectGridLoader's unload lock)
                       for (const Entity& e : pool_)
                           if (e.used && e.activePinned && !e.dead && gridOf(e.x) == gx && gridOf(e.y) == gy) return true;
                       return false;
                   }()) {
            g.nextCheckMs = nowMs + delay;
            ++it;
        } else {
            it = gridResidency_.erase(it);   // the grid unloads: its script-loaded creatures go with it
        }
    }
}

void World::buildSpawnCells() {
    spawnCells_.clear();
    cellsFor_ = data_;
    cellsSpawnCount_ = data_ ? data_->spawns.size() : 0;
    if (spawnRespawnAt_.size() != cellsSpawnCount_) spawnRespawnAt_.assign(cellsSpawnCount_, 0);   // (step 7: kept across continents)
    spawnActive_.assign(cellsSpawnCount_, 0);
    forcedSpawns_.clear();
    gridResidency_.clear();
    cellsMap_ = currentMap();
    for (uint32_t i = 0; i < (uint32_t)cellsSpawnCount_; ++i) {
        const Spawn& sp = data_->spawns[i];
        if ((sp.map == 0xFFFF ? data_->mapId : sp.map) != cellsMap_) continue;   // WoWVita: only the player's continent (0xFFFF: the pack's)
        spawnCells_[cellKey(cellOf(sp.x), cellOf(sp.y))].push_back(i);
    }
}

int World::activeCreatures() const {
    int n = 0;
    for (const Entity& e : pool_) if (e.used && e.objType == 3) ++n;
    return n;
}

void World::updateActivation(uint32_t nowMs, bool initial) {
    if (!data_ || !player_) return;
    if (cellsFor_ != data_ || cellsSpawnCount_ != data_->spawns.size() || cellsMap_ != currentMap()) buildSpawnCells();
    if (!initial && nowMs < nextActivationMs_) return;
    nextActivationMs_ = nowMs + 500;
    updateGridResidency(nowMs);
    forcedReactionTick(nowMs);
    const float px = player_->x, py = player_->y;

    // 1. creatures far from the player (and not chasing anyone) leave the pool; a dead one keeps its respawn time
    // r14: a pinned active object (formation / large AOI) stays however far, as its grid
    // would upstream - but the pool is fixed (kMaxEntities) where a server's grids are
    // not, and the pack holds ~1600 formation spawns and ~1700 large-AOI ones, so under
    // pool pressure the farthest pinned creatures go back to the list first (they form
    // up again when the player next comes near). Script keepFar is never evicted.
    constexpr int kPinnedPoolCap = kMaxEntities - kSummonReserve - 32;
    std::unordered_set<uint64_t> evictPinned;
    {
        int poolUsed = 0;
        std::vector<std::pair<float, uint64_t>> farPinned;
        for (const Entity& e : pool_) {
            if (!e.used) continue;
            ++poolUsed;
            if (e.objType == 3 && e.activePinned && !e.dead && !e.keepFar && !e.victim) {
                const float d = std::min(dist2d(e.x, e.y, px, py), dist2d(e.homeX, e.homeY, px, py));
                if (d > kVanishDist) farPinned.push_back({d, e.guid});
            }
        }
        if (poolUsed > kPinnedPoolCap) {
            std::sort(farPinned.begin(), farPinned.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            for (const auto& [d, guid] : farPinned) {
                if (poolUsed <= kPinnedPoolCap) break;
                evictPinned.insert(guid);
                --poolUsed;
            }
        }
    }
    int used = 0;
    for (Entity& e : pool_) {
        if (!e.used) continue;
        ++used;
        if (e.objType != 3) continue;
        // WoWVita: a holiday's creature goes when its holiday ends (vMaNGOS GameEventUnspawn), whatever it is doing
        const uint32_t sidx = (uint32_t)(e.guid & 0xFFFFFF);
        const bool eventGone = !e.summoned && !e.bot && !e.loadedByDbScript && sidx >= 1 && sidx <= data_->spawns.size() && !spawnEventOpen(sidx - 1);
        if (!eventGone) {
            const float d = std::min(dist2d(e.x, e.y, px, py), dist2d(e.homeX, e.homeY, px, py));
            if (d <= kVanishDist) continue;
            if (!e.dead && e.victim) continue;
            if (e.keepFar && !e.dead) continue;
            if (e.activePinned && !e.dead && !evictPinned.count(e.guid)) continue;   // r14: the active-object lock
            if (e.loadedByDbScript && gridResidentAt(e.homeX, e.homeY)) continue;   // until its grid's unload timer runs out
            if (inst_.map && (e.guid == inst_.domo || e.guid == inst_.rag)) continue;   // batch H: a scripted encounter's own
        }
        const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
        // Its grid unloaded (residency is what kept it): a disabled spawn a script force-loaded stays gone
        // until script 91 loads it again - a grid reload loads without force and skips disabled spawns.
        if (e.loadedByDbScript && idx >= 1) forcedSpawns_.erase(idx - 1);
        if (idx >= 1 && idx <= spawnRespawnAt_.size()) {
            spawnRespawnAt_[idx - 1] = e.dead ? std::max(e.respawnAtMs, nowMs + 5000) : 0;
            spawnActive_[idx - 1] = 0;
        }
        if (!initial) emit(SimEvent::Vanish, e.guid, 0, 0, 0);
        spellState_.erase(e.guid);
        brains_.erase(e.guid); chase_.erase(e.guid);   // WoWVita step 6
        for (Entity& o : pool_)   // nobody keeps a pointer-by-guid to it
            if (o.used) {
                if (o.victim == e.guid) o.victim = 0;
                if (o.target == e.guid) o.target = 0;
            }
        e = Entity();
        --used;
    }

    // 2. spawns near the player get a creature, the nearest first, while the pool has room
    struct Cand { float d; uint32_t idx; };
    std::vector<Cand> cands;
    const int r = (int)std::ceil(kAppearDist / kCellYards);
    const int cx0 = cellOf(px), cy0 = cellOf(py);
    for (int cy = cy0 - r; cy <= cy0 + r; ++cy)
        for (int cx = cx0 - r; cx <= cx0 + r; ++cx) {
            auto it = spawnCells_.find(cellKey(cx, cy));
            if (it == spawnCells_.end()) continue;
            for (uint32_t idx : it->second) {
                if (spawnActive_[idx]) continue;
                if (spawnRespawnAt_[idx] && nowMs < spawnRespawnAt_[idx]) continue;
                if (data_->spawns[idx].disabled && !forcedSpawns_.count(idx)) continue;   // SPAWN_FLAG_DISABLED: only a script loads it
                if (!spawnEventOpen(idx)) continue;   // WoWVita: a holiday's, while it does not run (or a negative one's while it runs)
                if (!lockedSpawns.empty() && lockedSpawns.count(idx)) continue;   // batch H: a raid boss under a lockout
                if (!linkedSpawnAllowed(idx, nowMs)) continue;   // remainders 48: a linked slave waits for its master
                if (bossLockoutDone(data_->spawns[idx].entry)) continue;   // remainders 48: a beaten boss stays dead this instance
                const Spawn& sp = data_->spawns[idx];
                const float d = dist2d(sp.x, sp.y, px, py);
                if (d > kAppearDist) continue;
                // the order while the pool has room: a boss first (a raid's 40 and a floor of whelps above must not
                // crowd Razorgore out), then by distance - a floor above or below counting double
                const float dz = std::fabs(sp.z - player_->z);
                const CreatureTemplate* ct = data_->creature(sp.entry);
                cands.push_back(Cand{(ct && ct->rank == 3 ? -1000.0f : 0.0f) + d + (dz > 15.0f ? dz * 2.0f : 0.0f), idx});
            }
        }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d < b.d; });
    // WoWVita (perf): walking into a crowded place (Orgrimmar: dozens of spawns inside 100 yd) made all of them at once - 80 to 480 ms
    // frames. After the first few a pass leaves the rest (the nearest were first) for the next one, a tenth of a second later.
    // (A load, a teleport: `initial`, behind the loading screen - everything at once, as before.)
    constexpr int kSpawnsPerPass = 6;
    // (only for walking, riding and flying: a jump of more than 150 yd since the last pass is a teleport, a port, a flight's end -
    // everything is there at once, as before)
    const bool walked = !inst_.map && std::fabs(px - lastActX_) < 150.0f && std::fabs(py - lastActY_) < 150.0f;   // (not in an instance: those load behind their own screen)
    lastActX_ = px; lastActY_ = py;
    int madeNow = 0;
    for (const Cand& c : cands) {
        if (!initial && walked && madeNow >= kSpawnsPerPass) { nextActivationMs_ = nowMs + 100; break; }
        ++madeNow;
        if (used >= kMaxEntities - kSummonReserve) break;   // (the last slots are for summons: a pet, a totem, an event's adds - a full pool dropped them silently)
        const Spawn& sp = data_->spawns[c.idx];
        spawnCreature(sp, nowMs, (int)c.idx);
        const CreatureTemplate* t = data_->creature(sp.entry);
        if (!t) { spawnActive_[c.idx] = 1; continue; }   // (an unknown template never comes back)
        const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(t->entry & 0xFFFFFF) << 24) | (uint64_t)(c.idx + 1);
        if (!entity(guid)) break;   // the pool is full
        spawnActive_[c.idx] = 1;
        spawnRespawnAt_[c.idx] = 0;
        ++used;
        if (!initial) emit(SimEvent::Appear, guid, 0, 0, 0);
    }
    updateGoActivation(nowMs, initial);   // WoWVita: world objects
}

// batch I: a spawn brought in out of the usual range (a boss's partner in a fight: the Twin Emperors)
Entity* World::forceSpawn(uint32_t entry, uint32_t nowMs) {
    if (!data_) return nullptr;
    for (uint32_t idx = 0; idx < data_->spawns.size() && idx < spawnActive_.size(); ++idx) {
        const Spawn& sp = data_->spawns[idx];
        if (sp.entry != entry || sp.map != currentMap() || spawnActive_[idx]) continue;
        if (spawnRespawnAt_[idx] && nowMs < spawnRespawnAt_[idx]) continue;
        if (!lockedSpawns.empty() && lockedSpawns.count(idx)) continue;
        if (!linkedSpawnAllowed(idx, nowMs) || bossLockoutDone(sp.entry)) continue;   // remainders 48
        spawnCreature(sp, nowMs, (int)idx);
        const CreatureTemplate* t = data_->creature(sp.entry);
        if (!t) return nullptr;
        const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(t->entry & 0xFFFFFF) << 24) | (uint64_t)(idx + 1);
        Entity* e = entity(guid);
        if (!e) return nullptr;
        spawnActive_[idx] = 1;
        spawnRespawnAt_[idx] = 0;
        emit(SimEvent::Appear, guid, 0, 0, 0);
        return e;
    }
    return nullptr;
}

bool World::loadCreatureSpawn(uint32_t dbGuid, bool withGroup, uint32_t nowMs) {
    if (!data_ || !dbGuid) return false;
    if (cellsFor_ != data_ || cellsSpawnCount_ != data_->spawns.size() || cellsMap_ != currentMap()) buildSpawnCells();
    auto found = data_->spawnByGuid.find(dbGuid);
    if (found == data_->spawnByGuid.end()) return false;
    const uint32_t first = found->second;
    if (first >= data_->spawns.size() || first >= spawnActive_.size()) return false;

    std::vector<uint32_t> members{first};
    uint32_t leaderGuid = dbGuid;
    uint32_t groupFlags = 0;
    if (withGroup && first < data_->spawnExtra.size()) {
        const uint32_t sourceGuid = data_->spawnExtra[first].guid;
        auto relation = data_->groups.find(sourceGuid);
        if (relation != data_->groups.end() && relation->second.leader) leaderGuid = relation->second.leader;
        for (const auto& entry : data_->groups) {
            if (entry.first != leaderGuid && entry.second.leader != leaderGuid) continue;
            if (entry.first != leaderGuid) groupFlags |= entry.second.flags;
            auto index = data_->spawnByGuid.find(entry.first);
            if (index != data_->spawnByGuid.end() && index->second < data_->spawns.size() &&
                std::find(members.begin(), members.end(), index->second) == members.end())
                members.push_back(index->second);
        }
    }
    const bool respawnTogether = withGroup && (groupFlags & 0x008u) != 0;
    Entity* loadedFirst = nullptr;
    for (uint32_t index : members) {
        if (index >= data_->spawns.size() || index >= spawnActive_.size() || index >= spawnRespawnAt_.size()) continue;
        const Spawn& sp = data_->spawns[index];
        const uint32_t spawnMap = sp.map == 0xFFFF ? data_->mapId : sp.map;
        if (spawnMap != currentMap()) continue;
        const CreatureTemplate* tmpl = data_->creature(sp.entry);
        if (!tmpl) continue;
        const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(tmpl->entry & 0xFFFFFF) << 24) | (uint64_t)(index + 1);
        Entity* creature = entity(guid);
        if (!creature) {
            if (spawnRespawnAt_[index] > nowMs && !respawnTogether) continue;
            // LoadCreatureSpawn requires the spawn's map grid to be resident (Map::IsLoaded). Residency
            // is tracked separately from creature activation, so a distant spawn in a loaded grid - or
            // one whose grid is still in its unload grace - loads, and one in an unloaded grid does not.
            updateGridResidency(nowMs);
            if (!player_ || !gridResidentAt(sp.x, sp.y)) continue;
            forcedSpawns_.insert(index);   // (Creature::LoadFromDB with force: a disabled spawn too)
            spawnCreature(sp, nowMs, (int)index);
            creature = entity(guid);
            if (!creature) continue;
            emit(SimEvent::Appear, guid, 0, 0, 0);
        }
        creature->loadedByDbScript = true;
        spawnActive_[index] = 1;
        spawnRespawnAt_[index] = 0;
        if (index == first) loadedFirst = creature;
    }
    if (!loadedFirst) return false;

    if (respawnTogether && loadedFirst->alive()) {
        for (uint32_t index : members) {
            if (index >= data_->spawns.size() || index >= spawnRespawnAt_.size()) continue;
            const CreatureTemplate* tmpl = data_->creature(data_->spawns[index].entry);
            if (!tmpl) continue;
            const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(tmpl->entry & 0xFFFFFF) << 24) | (uint64_t)(index + 1);
            if (Entity* creature = entity(guid); creature && !creature->alive()) {
                spawnRespawnAt_[index] = 0;
                respawn(*creature, nowMs);
            }
        }
    }
    return true;
}

// WoWVita: one companion into the world (at entry, or hired later like on Microbot)
void World::spawnBot(int i, uint32_t nowMs, bool freshHire) {
    if (i < 0 || i >= kMaxGroup || bots_[(size_t)i] || !player_) return;
    CharacterProfile& p = profiles_[1 + i];
    Entity& e = allocate(p.guid);
    if (!e.used) return;   // (the pool is full)
    e.objType = 4;
    e.playerLike = true;
    e.bot = true;
    e.botIndex = (int8_t)i;
    e.profileIndex = (int8_t)(1 + i);
    e.botRole = (uint8_t)p.role;
    e.level = (uint8_t)std::min<uint32_t>(p.level, 60);
    e.faction = player_->faction;   // WoWVita step 2: the player's side (companions are of the player's faction)
    e.displayId = 49;
    e.hp = p.hp > 0 ? p.hp : (int32_t)p.maxHp;
    e.maxHp = p.maxHp ? p.maxHp : 100;
    e.power = p.power;
    e.maxPower = p.maxPower;
    e.powerType = p.powerType;
    e.speed = 7.0f;
    e.combatReach = 1.5f;
    e.boundingRadius = 0.5f;
    e.spellCount = std::min<uint8_t>(p.spellCount, (uint8_t)e.spells.size());
    for (uint8_t k = 0; k < e.spellCount; ++k) e.spells[k] = p.spells[k];
    e.dmgMin = 4; e.dmgMax = 7; e.attackMs = 2000;
    if (const ItemTemplate* it = data_ ? data_->item(p.equipment[15]) : nullptr) {
        if (it->delayMs >= 500) e.attackMs = it->delayMs;
        if (it->dmgMax > 0) { e.dmgMin = (uint32_t)it->dmgMin; e.dmgMax = (uint32_t)it->dmgMax; }
    }
    meleeBase_[(size_t)i][0] = e.dmgMin; meleeBase_[(size_t)i][1] = e.dmgMax;
    e.dmgMin = e.dmgMin * companionPower(e); e.dmgMax = e.dmgMax * companionPower(e);
    // Form up behind/around the player at the start.
    const float a = (float)i * 1.5708f + 1.2f;
    e.x = player_->x + std::cos(a) * 3.5f;
    e.y = player_->y + std::sin(a) * 3.5f;
    e.z = player_->z;
    e.o = angleTo(e.x, e.y, player_->x, player_->y);
    e.homeX = player_->x; e.homeY = player_->y; e.homeZ = player_->z; e.homeO = 0;
    e.tacticalMode = 1;   // assist
    e.nextDecisionMs = nowMs + 200 + (uint32_t)i * 50;
    bots_[(size_t)i] = &e;
    p.x = e.x; p.y = e.y; p.z = e.z; p.o = e.o;
    if (engineBot(e)) {   // WoWVita step 8: a whole character (its book, talents, gear and stats)
        // (its saved health: the same share of the new maximum; a fresh hire: full)
        const float hpF = e.maxHp && e.hp > 0 ? std::min(1.0f, (float)e.hp / (float)e.maxHp) : 1.0f;
        // Only the explicit hire path may generate starter gear. Empty saved equipment is valid.
        buildCompanion(i, freshHire, freshHire);
        e.hp = std::max<int32_t>(1, (int32_t)(hpF * (float)e.maxHp));
        if (e.powerType == 0) e.power = (int32_t)e.maxPower;
    }
}

bool World::hireBot(int slot, const CharacterProfile& profile, uint32_t nowMs) {
    if (slot < 0 || slot >= kMaxGroup || bots_[(size_t)slot]) return false;
    CharacterProfile& p = profiles_[1 + slot];
    const uint64_t guid = 0x0000000000000B01ull + (uint64_t)slot + 0x100ull * (uint64_t)(++hires_ & 0xFF);
    p = profile;
    p.used = true;
    p.isBot = true;
    p.skinLook[0] = 1;
    p.equipInit = false; p.recruitType = 0; p.recruitEquipMask = 0; p.heirloomEquipMask = 0; p.heirloomReserve.clear();
    p.equipment.fill(0); p.durLost.fill(0); p.equipEnch.fill(ItemEnchants()); p.equipmentLockMask = 0;   // (the template's kit is not the hire's: companionGenerateStart decides)
    givenMask_[(size_t)slot] = 0;
    p.autoGear = true;
    p.guid = guid;   // a new guid: the client must not mix it up with the companion that had this slot
    botsEnabled_ = true;
    spawnBot(slot, nowMs, true);
    return bots_[(size_t)slot] != nullptr;
}

bool World::dismissBot(int slot) {
    if (slot < 0 || slot >= kMaxGroup || !bots_[(size_t)slot]) return false;
    Entity* e = bots_[(size_t)slot];
    const uint64_t guid = e->guid;
    for (Entity& o : pool_)
        if (o.used) {
            if (o.victim == guid) o.victim = 0;
            if (o.target == guid) o.target = 0;
            for (uint8_t k = 0; k < o.threatCount; ++k)
                if (o.threat[k].who == guid) o.threat[k].value = 0;
        }
    *e = Entity();
    bots_[(size_t)slot] = nullptr;
    profiles_[1 + slot].skinLook[0] = 2;
    return true;
}

int World::botSlotOf(uint64_t guid) const {
    for (int i = 0; i < kMaxGroup; ++i)
        if (bots_[(size_t)i] && bots_[(size_t)i]->guid == guid) return i;
    return -1;
}

int World::botCount() const {   // the companions (batch H: the raid's allies aside)
    int n = 0;
    for (int i = 0; i < kMaxParty; ++i) n += bots_[i] != nullptr;
    return n;
}

int World::subgroupOf(const Entity& e) const {   // batch H: the raid subgroup - the player and companions 0, allies five a group
    const Entity* o = &e;
    if (e.petOwner) if (const Entity* ow = entity(e.petOwner)) o = ow;
    if (o->bot && o->botIndex >= kRaidAlly0) return 1 + (o->botIndex - kRaidAlly0) / 5;
    return 0;
}

int World::groupCount() const {   // batch H: everyone with the player - companions and raid allies
    int n = 0;
    for (const Entity* b : bots_) n += b != nullptr;
    return n;
}

// ---------------------------------------------------------------- bots helpers used by the director
void World::tickBot(Entity& e, uint32_t nowMs) {
    if (!botsEnabled_ || !e.bot) return;
    // WoWVita: a hired companion levels with the one who hired it (Microbot)
    if (player_ && e.botIndex >= 0 && engineBot(e) && profiles_[1 + e.botIndex].skinLook[0] == 1 && e.level != player_->level) {   // step 8: everything for the new level
        profiles_[1 + e.botIndex].level = player_->level;
        buildCompanion(e.botIndex, true);
        emit(SimEvent::LevelUp, e.guid, 0, 0, e.level);
        petOwnerLeveled(e, nowMs);
    }
    if (player_ && e.botIndex >= 0 && profiles_[1 + e.botIndex].skinLook[0] == 1 && e.level != player_->level) {
        CharacterProfile& p = profiles_[1 + e.botIndex];
        const float hpF = e.maxHp ? (float)e.hp / (float)e.maxHp : 1.0f;
        e.level = player_->level;
        p.level = e.level;
        uint32_t hp = 0, pw = 0;
        companionStats(p.cls, (Role)e.botRole, e.level, &hp, &pw);
        e.maxHp = p.maxHp = hp;
        if (e.alive()) e.hp = std::max<int32_t>(1, (int32_t)(hpF * hp));
        if (p.powerType == 0) e.maxPower = p.maxPower = pw;
        e.dmgMin = meleeBase_[(size_t)e.botIndex][0] * companionPower(e);
        e.dmgMax = meleeBase_[(size_t)e.botIndex][1] * companionPower(e);
        emit(SimEvent::LevelUp, e.guid, 0, 0, e.level);
    }
    if (e.pausedUntilMs) {   // WoWVita: ".z pause": nothing at all until the time is up (or ".z unpause")
        if (e.pausedUntilMs != 0xFFFFFFFFu && nowMs >= e.pausedUntilMs) e.pausedUntilMs = 0;
        else { e.moving = false; return; }
    }
    if (e.comeStay && player_) {   // WoWVita: ".z comestay": to the spot first, then hold
        if (e.victim || dist2d(e.x, e.y, e.stayX, e.stayY) < 1.5f) {
            e.comeStay = false;
            e.moving = false;
        } else {
            moveToward(e, e.stayX, e.stayY, nowMs, 0.0f);
            e.moveX = e.stayX; e.moveY = e.stayY; e.moveStopAt = 0.0f;   // (the walk after the tick goes the same way, not back to the old follow spot)
            return;
        }
    }
    if (e.recoveringUntilMs && nowMs < e.recoveringUntilMs) {
        // Retreat: walk away from the fight while the recovery timer runs.
        if (player_) {
            const float dx = e.x - player_->x, dy = e.y - player_->y;
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d < 14.0f) moveToward(e, e.x + (d > 0.1f ? dx / d : 1.0f) * 2.0f, e.y + (d > 0.1f ? dy / d : 0.0f) * 2.0f, nowMs, 0.0f);
        }
        return;
    }
    syncCompanionMount(e, nowMs);   // #145: ride while the player rides, down for combat
    if (e.nextDecisionMs > nowMs) return;
    e.nextDecisionMs = nowMs + 200;
    botThink(*this, e, nowMs);
    // Rejoin if the party has been left far behind: run faster first, teleport only when it is really lost.
    if (player_) {
        const float d = dist2d(e.x, e.y, player_->x, player_->y);
        // #145: a mounted companion moves at its mount's speed (the aura's, via recalcStats), and
        // at least the player's mounted speed, so a basic racial mount keeps up with an epic one.
        const UnitSpellState* bst = spellStateIf(e);
        float speed = bst ? 7.0f * bst->speedMult : 7.0f;
        if (!flightActive_ && entityMounted(*player_)) {
            const UnitSpellState* pst = spellStateIf(*player_);
            const float playerSpeed = pst ? 7.0f * pst->speedMult : 7.0f;
            if (entityMounted(e) || d > 28.0f) speed = std::max(speed, playerSpeed);
        }
        e.speed = (d > 28.0f && !e.victim) ? std::max(9.5f, speed) : speed;
        if (d > 90.0f) {
            e.x = player_->x + 2.0f;
            e.y = player_->y + 2.0f;
            e.z = player_->z;
            e.moving = false;
            e.netMoveState = 1;   // the next movement update sends one stop at the new place
            applyGround(e);
            emit(SimEvent::Message, e.guid, 0, 0, 0);
        }
    }
}

void World::setPartyCommand(int botIndex, uint8_t mode, uint32_t nowMs) {
    Entity* b = bot(botIndex);
    if (!b) return;
    b->tacticalMode = mode > 3 ? 1 : mode;
    b->nextDecisionMs = nowMs;
    if (mode == 3) b->recoveringUntilMs = nowMs + 6000;   // retreat: break off for six seconds
    else b->recoveringUntilMs = 0;
    if (mode == 2 || mode == 3) { b->victim = 0; b->target = 0; }
    emit(SimEvent::Message, b->guid, 0, 0, mode);
}

void World::setAllPartyCommands(uint8_t mode, uint32_t nowMs) {
    for (int i = 0; i < kMaxGroup; ++i) setPartyCommand(i, mode, nowMs);
}

void World::handlePartyChat(const std::string& text, uint32_t nowMs) {
    std::string t;
    for (char c : text) t += (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    // Commands may be prefixed with '!' or '@' so they never collide with normal party chat.
    size_t at = 0;
    while (at < t.size() && (t[at] == '!' || t[at] == '@' || t[at] == ' ')) ++at;
    t = t.substr(at);
    if (t == "follow" || t == "follow me") setAllPartyCommands(0, nowMs);
    else if (t == "assist" || t == "attack") setAllPartyCommands(1, nowMs);
    else if (t == "stay" || t == "hold") setAllPartyCommands(2, nowMs);
    else if (t == "retreat" || t == "fall back") setAllPartyCommands(3, nowMs);
    else if (t == "tank pull") { if (bot(0)) setPartyCommand(0, 1, nowMs); }
    else if (t == "heal me") { if (bot(1)) setPartyCommand(1, 1, nowMs); }
    else if (t.rfind("moon", 0) == 0) emitText(SimEvent::Message, player_ ? player_->guid : 0, "The party acknowledges with a moon.");
    else emitText(SimEvent::Message, player_ ? player_->guid : 0, "Party commands: follow, assist, stay, retreat.");
}

// ---------------------------------------------------------------- resurrection
void World::revive(Entity& e, int32_t hpPercent, uint32_t nowMs) {
    if (e.alive()) return;
    e.dead = false;
    e.hp = (int32_t)std::max<int32_t>(1, (int32_t)e.maxHp * std::max<int32_t>(1, std::min<int32_t>(100, hpPercent)) / 100);
    e.power = e.powerType == 1 ? 0 : (int32_t)e.maxPower;   // (rage starts empty)
    e.victim = 0;
    e.target = 0;
    e.castSpell = 0;
    e.auraCount = 0;
    e.threatCount = 0;
    e.nextSwingMs = 0;
    e.respawnAtMs = 0;
    e.aiState = 0;
    if (!e.self && !e.bot) { e.x = e.homeX; e.y = e.homeY; e.z = e.homeZ; }
    emit(SimEvent::Respawn, e.guid, 0, 0, hpPercent);
    (void)nowMs;
}

// ---------------------------------------------------------------- profiles
void World::syncProfileFromEntity(int index) {
    Entity* e = index == 0 ? player_ : bot(index - 1);
    if (!e) return;
    CharacterProfile& p = (index == 0) ? profiles_[0] : profiles_[1 + (index - 1)];
    recordPet(*e);   // parity pass: the pet that's out (save version 10)
    p.level = e->level;
    p.xp = e->levelXp;
    p.nextXp = e->nextLevelXp;
    p.hp = e->hp;
    p.maxHp = e->maxHp;
    p.power = e->power;
    p.maxPower = e->maxPower;
    p.powerType = e->powerType;
    p.x = e->x; p.y = e->y; p.z = e->z; p.o = e->o;
    p.money = e->money;
    p.used = true;
}

}  // namespace offline
}  // namespace w3n

namespace w3n { namespace offline {
// vMaNGOS FleeingMovementGenerator (fear): a point in a random direction, as far as takes it out of the quiet range of the one
// it fears (0.4-1.3 x (28 - its distance) yd when nearer than 28, 0.6-1.2 x 10 yd inside 28-38, 0.4-1.0 x 10 yd beyond), then a
// random point within 5 yd of it (GetWalkRandomPosition); it runs there (path at most 30 yd, walls cut it short) and picks
// again 0.8-1.5 s after it arrives. ConfusedMovementGenerator: a random point within 4 yd of where it stood when confused,
// walking, the next as soon as it gets there.
void World::heldMovement(Entity& e, const UnitSpellState& st, uint32_t nowMs) {
    const uint8_t mode = st.feared ? 1 : 2;
    if (e.heldMove != mode) {
        e.heldMove = mode;
        e.heldOX = e.x; e.heldOY = e.y;
        e.heldNextMs = 0;
        e.moving = false;
    }
    auto frand = [&](float lo, float hi) { return lo + (hi - lo) * (float)rng_.below(10001) / 10000.0f; };
    const float saved = e.speed;
    if (mode == 2) {
        if (!e.moving || nowMs >= e.heldNextMs) {
            const float a = frand(0.0f, 6.2831853f), r = 4.0f * std::sqrt(frand(0.0f, 1.0f));
            e.heldX = e.heldOX + std::cos(a) * r; e.heldY = e.heldOY + std::sin(a) * r;
            e.heldNextMs = nowMs + 4000;   // (a point it cannot reach: another after a while)
        }
        e.speed = std::max(1.0f, saved * (2.5f / 7.0f));   // walking
        moveToward(e, e.heldX, e.heldY, nowMs, 0.3f);
        e.speed = saved;
        if (!e.moving) e.heldNextMs = 0;
        return;
    }
    if (nowMs < e.heldNextMs && !e.moving) return;   // (arrived: waiting before the next run)
    if (nowMs >= e.heldNextMs) {   // (also when a wall held it up past the time the run should have taken)
        uint64_t fright = 0;
        for (int i = 0; i < st.auraCount && !fright; ++i)
            for (int k = 0; k < 3; ++k)
                if ((st.auras[i].effMask & (1 << k)) && st.auras[i].type[k] == 7) { fright = st.auras[i].caster; break; }
        const Entity* f = fright ? entity(fright) : nullptr;
        const float df = f ? std::hypot(f->x - e.x, f->y - e.y) : 0.0f;
        const float a = frand(0.0f, 6.2831853f);
        const float dist = df < 28.0f ? frand(0.4f, 1.3f) * (28.0f - df) : df > 38.0f ? frand(0.4f, 1.0f) * 10.0f : frand(0.6f, 1.2f) * 10.0f;
        float tx = e.x + std::cos(a) * std::min(dist, 30.0f), ty = e.y + std::sin(a) * std::min(dist, 30.0f);
        const float ra = frand(0.0f, 6.2831853f), rr = 5.0f * std::sqrt(frand(0.0f, 1.0f));
        tx += std::cos(ra) * rr; ty += std::sin(ra) * rr;
        e.heldX = tx; e.heldY = ty;
        const float speed = std::max(0.1f, saved);
        e.heldNextMs = nowMs + (uint32_t)(std::hypot(tx - e.x, ty - e.y) / speed * 1000.0f) + 800 + rng_.below(701);
    }
    moveToward(e, e.heldX, e.heldY, nowMs, 0.3f);
}
} }
