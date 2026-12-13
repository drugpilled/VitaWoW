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

constexpr float kMeleeReach = 5.0f;         // vMaNGOS ATTACK_DISTANCE
constexpr float kAggroLeash = 30.0f;        // a creature gives up beyond this from its home
constexpr float kEvadeDist = 45.0f;
constexpr uint32_t kGcdMs = 1500;
constexpr uint32_t kSwingWindupMs = 200;
constexpr int32_t kCritChancePct = 5;
constexpr uint32_t kPseudoEncounterCheckMs = 30000; // provisional rare wilderness encounter evaluation interval
constexpr uint32_t kPseudoEncounterRollDenominator = 24; // provisional: one chance per 12 minutes on average
constexpr float kPseudoEncounterMinDistance = 45.0f;
constexpr float kPseudoEncounterMaxDistance = 60.0f;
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
    questLog_.clear();
    questChainRuns_.clear();
    questsDone_.clear();
    spellState_.clear();
    brains_.clear(); chase_.clear();   // WoWVita step 6
    player_ = nullptr;
    for (Entity*& b : bots_) b = nullptr;
    for (Entity*& p : pseudoActors_) p = nullptr;
    for (int i = 0; i < kMaxPseudoPlayers; ++i) {
        profiles_[1 + kMaxGroup + i] = CharacterProfile();
        botBook_[(size_t)(kMaxGroup + i)].clear();
        botBest_[(size_t)(kMaxGroup + i)].clear();
    }
    for (Entity*& p : pseudoplayers_) p = nullptr;
    pseudoAnchorId_ = pseudoAnchorMap_ = pseudoAnchorZone_ = 0xFFFFFFFFu;
    pseudoSpotCount_ = 0; pseudoNextTalkMs_ = 0;
    pseudoGuidSerial_ = pseudoNameSerial_ = pseudoTownRevision_ = 0;
    townRosterRevision = 0; townCompanions.clear();
    pseudoCenterX_=pseudoCenterY_=pseudoBindX_=pseudoBindY_=0; pseudoBindMap_=0;
    botsEnabled_ = botsEnabled;
    focusGuid = ccGuid = 0;
    hires_ = 0;
    seed_ = seed ? seed : 1;
    rng_.seed(seed_);
    now_ = lastStepMs_ = nowMs;
    tick_ = 0;

    profiles_[0] = player;
    pseudoEncounterSerial_ = 0;
    nextPseudoEncounterMs_ = nowMs + kPseudoEncounterCheckMs;
    pseudoEncounterMap_ = profiles_[0].mapId;
    profiles_[0].isBot = false;
    profiles_[0].used = true;
    normalizeBags();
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
        if (profiles_[1 + i].skinLook[0] == kCompanionProfileDismissed) continue;
        if (!botsEnabled && profiles_[1 + i].skinLook[0] != kCompanionProfileHired &&
            profiles_[1 + i].skinLook[0] != kCompanionProfileMercenary) continue;
        spawnBot(i, nowMs);
        if (bots_[(size_t)i]) botsEnabled_ = true;
    }
    for (int i = kMaxParty; i < kMaxGroup; ++i) profiles_[1 + i] = CharacterProfile();   // batch H: raid allies come with a raid

    // ---- creatures from the immutable spawn list: only those around the player (WoWVita: spawn grid)
    cellsFor_ = nullptr;
    nextActivationMs_ = 0;
    updateActivation(nowMs, true);
    commands_ = PartyCommandState();
    emitText(SimEvent::Message, 0, "Offline world ready");
    applyGround(*player_);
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
    e.hidden = s.hidden != 0;   // batch I: an invisible trigger
    e.level = (uint8_t)std::max<uint16_t>(1, t->minLevel);
    e.hp = (int32_t)t->hp;
    e.maxHp = t->hp;
    e.powerType = t->powerType;
    e.power = (int32_t)t->power;
    e.maxPower = t->power;
    e.faction = t->faction;
    e.displayId = t->displayId;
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
    // a level between its template's (vMaNGOS SelectLevel), then the stats of that level (Creature::InitStatsForLevel)
    bool classStatsDone = false;
    if (auto mod = data_->creatureStatMods.find(t->entry); mod != data_->creatureStatMods.end()) {
        uint32_t lvl = t->minLevel;
        if (t->maxLevel > t->minLevel) lvl = t->minLevel + rng_.below((uint32_t)(t->maxLevel - t->minLevel) + 1);
        if (const WorldData::CreatureClassStats* cs = data_->creatureStatsAt(mod->second.unitClass, lvl)) {
            const WorldData::CreatureStatMods& m = mod->second;
            e.level = (uint8_t)std::min<uint32_t>(255, std::max<uint32_t>(1, lvl));
            e.maxHp = std::max<uint32_t>(1, (uint32_t)std::lround(cs->health * m.health));
            e.hp = (int32_t)e.maxHp;
            if (cs->mana > 0) { e.maxPower = (uint32_t)std::lround(cs->mana * m.mana); e.power = (int32_t)e.maxPower; }
            else { e.maxPower = 0; e.power = 0; }
            const float avg = cs->melee * m.damage, var = avg * m.variance;
            e.dmgMin = (uint32_t)std::max(0.0f, avg - var);
            e.dmgMax = (uint32_t)std::max((float)e.dmgMin, avg + var);
            e.armor = (uint32_t)(cs->armor * m.armor);
            e.dbAp = cs->ap; e.dbRap = cs->rap;
            e.createStr = cs->str; e.createAgi = cs->agi; e.createInt = cs->intel; e.createSpi = cs->spi; e.unitClass = m.unitClass;
            classStatsDone = true;
        }
    }
    if (!classStatsDone)
    if (auto lr = data_->creatureLevels.find(t->entry); lr != data_->creatureLevels.end() && lr->second.maxLevel > t->minLevel) {
        const uint32_t span = lr->second.maxLevel - t->minLevel;
        const uint32_t add = rng_.below(span + 1);
        e.level = (uint8_t)std::min<uint32_t>(255, t->minLevel + add);
        const float f = (float)add / (float)span;
        e.maxHp = (uint32_t)(t->hp + (float)((int64_t)lr->second.hpMax - (int64_t)t->hp) * f);
        e.hp = (int32_t)e.maxHp;
        if (t->power) { e.maxPower = (uint32_t)(t->power + (float)((int64_t)lr->second.manaMax - (int64_t)t->power) * f); e.power = (int32_t)e.maxPower; }
    }
    e.x = s.x; e.y = s.y; e.z = s.z; e.o = s.o;
    e.homeX = s.x; e.homeY = s.y; e.homeZ = s.z; e.homeO = s.o;
    e.respawnAtMs = 0;
    e.aiState = 0;
    e.spellCount = std::min<uint8_t>(t->abilityCount, (uint8_t)e.spells.size());
    for (uint8_t i = 0; i < e.spellCount; ++i) e.spells[i] = t->abilities[i];
    e.nextAbilityMs = nowMs + 1500 + rng_.below(2000);
    e.lootCount = 0;
    e.dead = false;
    applyGround(e);
    if (inst_.map && ekMap(inst_.map)) ekCreatureCreated(e);   // (InstanceData::OnCreatureCreate)
    if (auto it = data_->creatureSpawnSpells.find(t->entry); it != data_->creatureSpawnSpells.end())
        castSpell(e, it->second, e.guid, nullptr, nowMs, false, 0);   // vMaNGOS: normal self-cast from Map::Add
}

// ---------------------------------------------------------------- events
// Events the client needs for its state to be right (a damage number or a threat change that is lost does no harm; a death,
// the loot, a quest count or the XP does: the player would see a kill that never counted, or a corpse that cannot be looted).
static bool eventIsVital(uint8_t t) {
    return t == SimEvent::Death || t == SimEvent::Respawn || t == SimEvent::XpGain || t == SimEvent::LevelUp || t == SimEvent::LootReady ||
           t == SimEvent::Looted || t == SimEvent::ItemGained || t == SimEvent::QuestProgress || t == SimEvent::QuestComplete ||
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

void World::pseudoplayerEmote(Entity& actor, uint32_t emote) {
    if (actor.pseudoplayer) emit(SimEvent::Emote, actor.guid, 0, emote, 0);
}

void World::pseudoplayerTalk(Entity& actor, const char* text, uint32_t nowMs) {
    if (!actor.pseudoplayer || !text || nowMs < pseudoNextTalkMs_) return;
    pseudoNextTalkMs_ = nowMs + 18000u + rng_.below(22000u); // one city-wide bubble every 18–40 seconds
    const int before = eventCount_;
    emitText(SimEvent::PseudoTalk, actor.guid, text);
    if (eventCount_ > before) events_[eventCount_ - 1].b = actor.guid;
}

// ---------------------------------------------------------------- geometry / hostility
float World::distance(const Entity& a, const Entity& b) const {
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

bool World::inMeleeRange(const Entity& a, const Entity& b) const {
    if ((a.entry == 15369 || b.entry == 15369) && kd_.ayaUp) return false;   // (Ayamiss in the air: out of reach - Kalimdor dungeons)
    return dist2d(a.x, a.y, b.x, b.y) <= kMeleeReach + a.boundingRadius + b.boundingRadius;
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

    // WoWVita step 7: a creature whose faction has a reputation is hostile to the party at hostile or hated
    // (GetFactionReactionTo: at war, neutral at best)
    if ((b.self || b.bot) && a.objType == 3) { const int r = repReaction(a); if (r >= 0) return r <= 1; }
    if ((a.self || a.bot) && b.objType == 3) { const int r = repReaction(b); if (r >= 0) return r <= 1; }
    if (a.npcFlags & 3u) return false;          // gossip / quest NPCs are never hostile in this subset
    if (b.npcFlags & 3u) return false;
    if (a.faction == 0 || b.faction == 0) return false;
    return data_ && data_->hostile(a.faction, b.faction);
}

bool World::canAttack(const Entity& a0, const Entity& b0) const {
    if (a0.flying || b0.flying) return false;     // WoWVita step 5
    if (b0.hidden) return false;                  // batch I: an invisible trigger is nobody's target
    if (duelActive_ && duelPair(a0, b0) && a0.alive() && b0.alive()) return true;   // batch C2
    {   // batch J: a mind-controlled companion
        const Entity& sa = sideOf(a0); const Entity& sb = sideOf(b0);
        const bool ta = turned(sa), tb = turned(sb);
        if (ta || tb) return (sa.self || sa.bot) && (sb.self || sb.bot) && ta != tb && a0.alive() && b0.alive();
    }
    if (unitImmune(a0, b0) || unitImmune(b0, a0)) return false;   // WoWVita step 6: evading, IMMUNE_TO_PLAYER / NPC, not attackable
    if (hostileTowards(a0, b0)) return true;
    const Entity& a = sideOf(a0);
    const Entity& b = sideOf(b0);
    if (&a == &b || ((a0.petOwner || b0.petOwner) && (a.self || a.bot) && (b.self || b.bot))) return false;   // (the party's pets)
    if (a.guid == b.guid || a.dead || b.dead) return false;
    // WoWVita step 7: by reputation, friendly and better cannot be attacked, neutral and worse can
    // (batch M: vMaNGOS IsValidAttackTarget goes by the reaction alone - a neutral quest giver or vendor can be attacked)
    if ((b.self || b.bot) && a.objType == 3) { const int r = repReaction(a); if (r >= 0) return r <= 3; }
    if ((a.self || a.bot) && b.objType == 3) { const int r = repReaction(b); if (r >= 0) return r <= 3; }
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
    if (!groundFn_ || e.flying) return;
    // (the game's ground: units keep their feet on it as they walk - without it a follower kept the height it started at and
    // floated or sank as the land rose and fell)
    if (std::fabs(e.x - e.groundQx) < 0.4f && std::fabs(e.y - e.groundQy) < 0.4f) return;
    float z = e.z;
    if (groundFn_(e.x, e.y, e.z, &z)) { e.z = z; e.groundQx = e.x; e.groundQy = e.y; }
}

void World::setPosition(Entity& e, float x, float y, float z, float o) {
    e.x = x; e.y = y; e.z = z; e.o = o;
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

void World::moveToward(Entity& e, float tx, float ty, uint32_t nowMs, float stopAt) {
    const float dx = tx - e.x, dy = ty - e.y;
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d <= stopAt || d < 0.01f) { e.moving = false; return; }
    const float step = e.speed * ((float)kSimStepMs / 1000.0f) * stepMul_;
    const float k = std::min(1.0f, step / d);
    float nx = e.x + dx * k, ny = e.y + dy * k;
    if (wallFn && (e.objType == 3 || e.bot || e.pseudoPlayer) && !e.flying) wallFn(e.x, e.y, e.z, &nx, &ny);   // (batch A: they slide along walls)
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
    if (actor.self && !flightActive_ && useSpellEngine()) dismount(actor, nowMs);   // starting an attack while mounted: down you come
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

bool World::hasAura(const Entity& e, uint32_t spell) const {
    for (uint8_t i = 0; i < e.auraCount; ++i)
        if (e.auras[i].spell == spell) return true;
    return false;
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
    if (!dst.alive() || amount <= 0) return;
    if (spell != 27965 && hasAuraFrom(dst, 27827)) return;   // Spirit of Redemption: blows do nothing either (SpellCaster: no damage under 27827)
    int32_t dmg = amount;
    if (dst.armor > 0 && school == 0) {   // SpellCaster::CalcArmorReducedDamage: armor / (armor + 85 * level + 400), at most 75%
        const float ar = (float)dst.armor;
        dmg = dmg - (int32_t)((float)dmg * std::min(0.75f, ar / (ar + 85.0f * (float)src.level + 400.0f)));
    }
    if (dmg < 1) dmg = 1;
    if (inst_.map == 531 && dst.objType == 3 && &src != &dst && aqDamage(src, dst, dmg, spell, school, nowMs)) return;   // (AQ: immunities, Viscidus)
    if (UnitSpellState* ss = spellStateIf(dst) ? &spellState(dst) : nullptr) {   // SPLIT_DAMAGE_FLAT (Blessing of Sacrifice): the paladin takes it instead
        for (int i = 0; i < ss->auraCount && dmg > 0; ++i)
            for (int k = 0; k < 3 && dmg > 0; ++k) {
                EAura& a = ss->auras[i];
                if (!(a.effMask & (1 << k)) || a.type[k] != 153 || !(a.misc[k] & (1 << std::min<uint8_t>(school, 6))) || a.amount[k] <= 0) continue;
                Entity* cs = entity(a.caster);
                if (!cs || cs == &dst || !cs->alive()) continue;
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
    const bool preventedByThekal = inst_.map == 309 && ekDamage5(dst, dmg, nowMs);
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
    if (dst.self && &src != &dst && !flightActive_ && useSpellEngine()) dismount(dst, nowMs);   // a mounted player who is hit is thrown off
    if (preventedByThekal) return;   // (Zul'Gurub: feign death instead of dying)
    durabilityCombatRoll(src, dst);   // WoWVita: a point of wear now and then
    if (dst.hp <= 0) { dst.hp = 0; onDeath(dst, src, nowMs); return; }
    if (dst.objType == 3) critterHit(dst, src, nowMs);
    if (dst.objType == 3 && src.guid) {
        float threat = (float)dmg;
        if (spell && data_) { auto th = data_->spellThreat.find(spell); if (th != data_->spellThreat.end()) threat *= th->second.second; }   // spell_threat multiplier
        // the attacker's threat modifiers: stance / form / aura by school, then the spell's SPELLMOD_THREAT
        if (const UnitSpellState* ts = spellStateIf(src)) threat *= ts->threatSchool[std::min<uint8_t>(school, 6)];
        if (spell && engineChar(src))
            if (const SpellInfo* si = data_ ? data_->spellInfo(spell) : nullptr) threat = applySpellMod(src, *si, 2, threat);
        addThreat(dst, src.guid, std::max(1, (int32_t)threat));
        if (!dst.victim && canAttack(dst, src)) {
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

void World::resolveSwing(Entity& a, Entity& b, uint32_t nowMs) {
    if (!a.alive() || !b.alive()) { a.victim = 0; return; }
    if (!inMeleeRange(a, b)) return;
    if (a.stunnedUntilMs > nowMs) return;
    a.o = angleTo(a.x, a.y, b.x, b.y);
    a.nextSwingMs = nowMs + a.attackMs;
    if (useSpellEngine() && b.self) {   // WoWVita steps 2-3: the 1.12 attack table against the player's skills and stats
        meleeHit(a, b, rng_.range((int32_t)a.dmgMin, (int32_t)a.dmgMax), nullptr, 0, nowMs);
        return;
    }
    if ((int32_t)rng_.below(100) < kMissChancePct) {
        emit(SimEvent::Damage, a.guid, b.guid, 0, 0, 0, 1);   // miss
        return;
    }
    int32_t dmg = rng_.range((int32_t)a.dmgMin, (int32_t)a.dmgMax);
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
    const Entity& rewardOwner = sideOf(killer);
    const bool ambientKill = rewardOwner.pseudoPlayer || rewardOwner.pseudoplayer;
    // Hostility must be captured before the victim is marked dead below.
    const bool hostilePseudoKill = (e.pseudoPlayer || e.pseudoplayer) && player_ &&
        !ambientKill && (rewardOwner.self || rewardOwner.bot) && hostileTowards(e, *player_);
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
    if (e.charmedBy) charmRemoved(e, nowMs);   // (a mind-controlled creature: its own again, then dead)
    if ((e.self || e.bot) && trySelfResurrect(e, nowMs)) return;
    if (auto it = spellState_.find(e.guid); it != spellState_.end() && player_ && !ambientKill)   // (Kalimdor audit) SPELL_AURA_CHANNEL_DEATH_ITEM:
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
    if (e.petOwner) {   // parity pass: a pet / totem / guardian: no loot, no respawn (tickPet takes it away)
        e.dead = true; e.hp = 0; e.victim = 0; e.target = 0; e.moving = false; e.deadSinceMs = nowMs;
        if (e.netMoveState == 1) e.netMoveState = 2;
        emit(SimEvent::Death, e.guid, killer.guid, 0, 0);
        petDirty_ = true;
        return;
    }
    if ((e.self || e.bot) && !e.dead && petOf(e)) {   // (bug pass: vMaNGOS UnsummonPetTemporaryIfAny - the pet waits for its owner)
        recordPet(e);
        unsummonPet(e, true, nowMs);
    }
    if (e.self && !e.dead && !killer.self && !killer.bot && !killer.playerLike) {   // vMaNGOS: 10 % on death (not to players)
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
    if (e.objType == 3) {
        e.lootCount = 0;
        e.lootMoney = 0;
        e.looted = ambientKill;
        if (!ambientKill) rollLoot(e);
        e.skinState = 0;
        if (!ambientKill && useSpellEngine() && !e.lootCount && !e.lootMoney) markSkinnable(e);   // WoWVita step 4: nothing to loot
        if (const CreatureTemplate* t = data_ ? data_->creature(e.entry) : nullptr) {
            const Entity& side = sideOf(killer);   // (parity pass: a pet's or totem's kill is its owner's)
            if (player_ && !ambientKill && (side.self || side.bot)) {
                const uint32_t xp = groupKillXp(e, *t);
                if (xp) emit(SimEvent::CohesionXp, player_->guid, e.guid, 0, (int32_t)xp, 0);
                addXp(*player_, xp, nowMs, e.guid, xp ? restedBonusFor(xp) : 0);   // (parity sweep 4: rested XP doubles a kill's)   // (parity pass: by the level difference, vMaNGOS XP::Gain; realm rules)
                if (xp) if (Entity* pet = petOf(*player_)) if (pet->petHunter) petGainXp(*pet, xp);   // (vMaNGOS: the owner's XP, GivePetXP)
                questKill(e);   // WoWVita: offline_quests.cpp
                rewardKillReputation(e);   // WoWVita step 7
            }
        }
        const Spawn* spawn = nullptr;
        if (data_) {
            const uint32_t low = (uint32_t)(e.guid & 0xFFFFFF);
            if (low >= 1 && low <= data_->spawns.size()) spawn = &data_->spawns[low - 1];
        }
        e.respawnAtMs = nowMs + (uint32_t)((float)(spawn ? spawn->respawnMs : 30000u) * g_realm.respawn);   // (realm rule)
        if (e.respawnAtMs < nowMs + 5000) e.respawnAtMs = nowMs + 5000;
        if (!ambientKill) emit(SimEvent::LootReady, e.guid, killer.guid, 0, (int32_t)e.lootCount);
    } else if (e.pseudoPlayer || e.pseudoplayer) {
        // Wilderness pseudoplayers are temporary player kills: award normal level-scaled XP, with no loot or respawn.
        if (hostilePseudoKill) {
            questCredit(kPvpBountyCredit,e.guid);
            CreatureTemplate xpTemplate;
            xpTemplate.minLevel = e.level;
            xpTemplate.xp = (uint32_t)e.level * 5u + 45u;
            const uint32_t xp = groupKillXp(e, xpTemplate);
            if (xp) addXp(*player_, xp, nowMs, e.guid, restedBonusFor(xp));
        }
    } else if (e.bot) {
        e.recoveringUntilMs = nowMs + 10000;
        const bool mercenary = e.botIndex >= 0 && profiles_[1 + e.botIndex].skinLook[0] == kCompanionProfileMercenary;
        // A contracted mercenary stays dead until the player resurrects them.
        e.respawnAtMs = (mercenary || (e.botIndex >= 0 && profiles_[1 + e.botIndex].skinLook[2])) ? 0 : nowMs + (engineBot(e) ? 60000u : 10000u);
        if (e.botIndex >= 0 && profiles_[1+e.botIndex].skinLook[2]) {
            const auto& p=profiles_[1+e.botIndex];
            for(int i=0;i<p.bagCount;++i) if(p.bag[i].entry==kCompanionRevivalItem && p.bag[i].count) e.respawnAtMs=nowMs+60000u;
        }

    } else if (e.self) {
        e.respawnAtMs = 0;   // the player releases the spirit / reclaims the corpse
    }
}

// vMaNGOS MaNGOS::XP::Gain: (level * 5 + 45) x the level factor (gray: nothing, green: less, +5 % a level above up to 4),
// elites x 2 (x 2.5 in a dungeon), the template's experience multiplier (the pack's xp is the minimum level's gain with it)
uint32_t World::killXp(const Entity& e, const CreatureTemplate& t, uint32_t forLevel) const {
    if (!player_ || !t.xp) return 0;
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
    if (elite) xp *= data_ && data_->isInstance(currentMap()) ? 2.5f : 2.0f;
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
    e.tmplFlags = false;      // (the template's flags again: Creature::Respawn)
    e.reactState = 2;
    e.hp = (int32_t)e.maxHp;
    e.power = (int32_t)e.maxPower;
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
            castSpell(e, it->second, e.guid, nullptr, nowMs, false, 0);   // Map::Add casts the template spawn spell on every respawn
}

// vMaNGOS LootTemplate::Process: an entry with no group rolls on its own; a group gives at most one of its entries
// (a roll against the summed chances: explicitly chanced and equal-share entries alike, as the exporter set them)
std::vector<uint8_t> World::rollLootList(const std::vector<LootItem>& items) {
    std::vector<uint8_t> drop(items.size(), 0);
    uint64_t done[4] = {0, 0, 0, 0};
    const float rate = std::max(0.01f, g_realm.dropItems);   // (realm rules: Rate.Drop.Item, loot groups)
    auto chance = [&](const LootItem& li) { return (int32_t)std::min(10000.0f, (float)li.chance * rate); };
    for (size_t i = 0; i < items.size(); ++i) {
        const uint8_t g = g_realm.lootGroups ? items[i].group : 0;
        if (!g) { drop[i] = (int32_t)rng_.below(10000) < chance(items[i]); continue; }
        if (done[g >> 6] & (1ull << (g & 63))) continue;
        done[g >> 6] |= 1ull << (g & 63);
        int32_t r = (int32_t)rng_.below(10000);
        for (size_t j = i; j < items.size(); ++j) {
            if (items[j].group != g) continue;
            r -= chance(items[j]);
            if (r < 0) { drop[j] = 1; break; }
        }
    }
    return drop;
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
    const std::vector<uint8_t> drop = rollLootList(lt->items);   // (parity pass: loot groups)
    for (size_t k = 0; k < lt->items.size(); ++k) {
        const LootItem& li = lt->items[k];
        if (e.lootCount >= kMaxLoot) break;
        if (!drop[k]) continue;
        LootSlotState& s = e.loot[e.lootCount++];
        s.item = li.item;
        s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
        s.taken = false;
    }
    // WoWVita: quest drops, while a quest in the log still wants the item
    auto qit = data_->questLoot.find(t->lootId);
    if (qit != data_->questLoot.end())
        for (const LootItem& li : qit->second) {
            if (e.lootCount >= kMaxLoot) break;
            if (!questWantsItem(li.item) || (uint32_t)rng_.below(10000) >= li.chance) continue;
            LootSlotState& s = e.loot[e.lootCount++];
            s.item = li.item;
            s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
            s.taken = false;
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
        if (p.bag[i].entry == entry && p.bag[i].count < stackMax) room += stackMax - p.bag[i].count;
    room += (uint32_t)freeSlotCountFor(entry) * stackMax;
    return room;
}

bool World::takeLoot(Entity& corpse, int slot, uint32_t nowMs) {
    lootFull_ = false;
    if (slot < 0 || slot >= corpse.lootCount) return false;
    LootSlotState& s = corpse.loot[(size_t)slot];
    if (s.taken) return false;
    if (roomFor(s.item) < s.count) { lootFull_ = true; return false; }   // batch K: EQUIP_ERR_INVENTORY_FULL, it stays
    s.taken = true;
    addItemToPlayer(s.item, s.count, nowMs);
    bool left = false;
    for (int i = 0; i < corpse.lootCount; ++i) left = left || !corpse.loot[(size_t)i].taken;
    if (!left && !corpse.lootMoney) corpse.looted = true;
    if (corpse.looted && corpse.objType == 3 && corpse.dead && useSpellEngine()) markSkinnable(corpse);   // WoWVita step 4
    return true;
}

uint32_t World::takeLootMoney(Entity& corpse, uint32_t nowMs) {
    const uint32_t m = corpse.lootMoney;
    corpse.lootMoney = 0;
    if (m) addMoneyToPlayer(m, nowMs);
    bool left = false;
    for (int i = 0; i < corpse.lootCount; ++i) left = left || !corpse.loot[(size_t)i].taken;
    if (!left) corpse.looted = true;
    if (corpse.looted && corpse.objType == 3 && corpse.dead && useSpellEngine()) markSkinnable(corpse);
    return m;
}

bool World::addItemToPlayer(const BagItem& item, uint32_t nowMs) {
    if (!item.entry || !item.count || !player_) return false;
    CharacterProfile& p = profiles_[0];
    if (p.bagCount >= kMaxBag) return false;
    const int v = freeVSlotFor(item.entry);
    if (v < 0) return false;
    p.bag[p.bagCount] = item;
    p.bag[p.bagCount].slot = (uint8_t)v;
    ++p.bagCount;
    emit(SimEvent::ItemGained, player_->guid, item.entry, 0, item.count);
    refreshQuestItems();
    (void)nowMs;
    return true;
}

void World::addItemToPlayer(uint32_t entry, uint16_t count, uint32_t nowMs) {
    if (!entry || !count || !player_) return;
    CharacterProfile& p = profiles_[0];
    const ItemTemplate* it = data_ ? data_->item(entry) : nullptr;
    const uint32_t stackMax = it ? std::max<uint32_t>(1u, it->maxStack) : 1u;
    uint16_t left = count;
    // stack into existing bag items first
    for (uint8_t i = 0; i < p.bagCount && left; ++i) {
        if (p.bag[i].entry != entry || p.bag[i].count >= stackMax) continue;
        const uint16_t add = (uint16_t)std::min<uint32_t>(left, stackMax - p.bag[i].count);
        p.bag[i].count = (uint16_t)(p.bag[i].count + add);
        left = (uint16_t)(left - add);
        emit(SimEvent::ItemGained, player_->guid, entry, 0, add);
    }
    while (left && p.bagCount < kMaxBag) {
        const int v = freeVSlotFor(entry);
        if (v < 0) break;
        BagItem& b = p.bag[p.bagCount];
        b = BagItem();
        b.entry = entry;
        b.slot = (uint8_t)v;
        b.count = (uint16_t)std::min<uint32_t>(left, stackMax);
        if (data_) b.ench.prop = data_->rollRandomProperty(entry, rng_);   // Player::StoreNewItem: GenerateItemRandomPropertyId
        left = (uint16_t)(left - b.count);
        ++p.bagCount;
        emit(SimEvent::ItemGained, player_->guid, entry, 0, b.count);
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
    uint32_t room = 0;   // the 16 visible backpack slots
    for (uint8_t i = 0; i < p.bagCount; ++i)
        if (p.bag[i].entry == entry && p.bag[i].count < stackMax) room += stackMax - p.bag[i].count;
    room += (uint32_t)freeSlotCountFor(entry) * stackMax;
    if (room < count) { if (why) *why = 2; return false; }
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
        case 15: case 25: case 26: return 17;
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
    if (v >= kKeyringV) return key;
    if (key) return false;   // (Player::CanStoreItem: a key only ever goes to the keyring)
    const uint32_t bagEntry = v < kBackpackSlots ? 0u : profiles_[0].wornBag[(v - kBackpackSlots) / kBagStride];
    return bagTakes(data_, bagEntry, entry);
}

int World::freeVSlot() const { return freeVSlotFor(0); }

int World::freeSlotCountFor(uint32_t entry) const {
    const CharacterProfile& p = profiles_[0];
    int n = 0;
    if (itemBagFamily(data_, entry) == kBagFamilyKeys) {   // keys: the keyring only
        for (int v = kKeyringV; v < kKeyringV + keyringSize(); ++v) if (indexAtVSlot(v) < 0) ++n;
        return n;
    }
    for (int v = 0; v < kBackpackSlots; ++v) if (indexAtVSlot(v) < 0) ++n;
    for (int j = 0; j < 4; ++j) {
        if (!p.wornBag[j] || !bagTakes(data_, p.wornBag[j], entry)) continue;
        for (int s = 0; s < bagSlotsOf(j); ++s) if (indexAtVSlot(kBackpackSlots + j * kBagStride + s) < 0) ++n;
    }
    return n;
}

int World::freeVSlotFor(uint32_t entry) const {
    const CharacterProfile& p = profiles_[0];
    if (entry && itemBagFamily(data_, entry) == kBagFamilyKeys) {   // a key: the keyring, or nowhere
        for (int v = kKeyringV; v < kKeyringV + keyringSize(); ++v) if (indexAtVSlot(v) < 0) return v;
        return -1;
    }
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
    const uint32_t old = p.wornBag[wornSlot];
    if (old) {   // swapping: the worn bag must be empty (vMaNGOS: NONEMPTY_BAG_OVER_OTHER_BAG)
        const int lo = kBackpackSlots + wornSlot * kBagStride;
        for (int i = 0; i < p.bagCount; ++i) if (p.bag[i].slot >= lo && p.bag[i].slot < lo + kBagStride) return 5;
    }
    p.wornBag[wornSlot] = entry;
    if (old) { p.bag[index].entry = old; p.bag[index].count = 1; p.bag[index].durLost = 0; p.bag[index].flags = 0; p.bag[index].ench = ItemEnchants(); }
    else dropStored(p, index);
    return 0;
}

int World::bagUnequip(int j) {
    CharacterProfile& p = profiles_[0];
    if (j < 0 || j > 3 || !p.wornBag[j]) return 1;
    const int lo = kBackpackSlots + j * kBagStride;
    for (int i = 0; i < p.bagCount; ++i) if (p.bag[i].slot >= lo && p.bag[i].slot < lo + kBagStride) return 5;
    const uint32_t e = p.wornBag[j];
    p.wornBag[j] = 0;
    const int v = freeVSlot();
    if (v < 0 || p.bagCount >= kMaxBag) { p.wornBag[j] = e; return 50; }
    BagItem& b = p.bag[p.bagCount];
    b = BagItem();
    b.entry = e; b.count = 1; b.slot = (uint8_t)v;
    ++p.bagCount;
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
    recomputeGear();
    return 0;
}

int World::unequipToBag(int slot) {
    if (!player_) return 1;
    CharacterProfile& p = profiles_[0];
    if (slot < 0 || slot > 18 || !p.equipment[(size_t)slot]) return 1;
    const int fv = freeVSlotFor(p.equipment[(size_t)slot]);
    if (fv < 0 || p.bagCount >= kMaxBag) return 3;
    BagItem& b = p.bag[p.bagCount];
    b = BagItem();
    b.entry = p.equipment[(size_t)slot];
    b.count = 1;
    b.slot = (uint8_t)fv;
    b.durLost = p.durLost[(size_t)slot];
    b.ench = p.equipEnch[(size_t)slot];
    ++p.bagCount;
    p.equipment[(size_t)slot] = 0;
    p.durLost[(size_t)slot] = 0;
    p.equipEnch[(size_t)slot] = ItemEnchants();
    recomputeGear();
    return 0;
}

bool World::destroyItem(bool worn, int slot, int count) {
    if (!player_) return false;
    CharacterProfile& p = profiles_[0];
    if (worn) {
        if (slot < 0 || slot > 18 || !p.equipment[(size_t)slot]) return false;
        p.equipment[(size_t)slot] = 0;
        p.durLost[(size_t)slot] = 0;
        p.equipEnch[(size_t)slot] = ItemEnchants();
        recomputeGear();
        return true;
    }
    if (slot < 0 || slot >= p.bagCount || !p.bag[slot].entry) return false;
    if (count > 0 && count < (int)p.bag[slot].count) {   // part of a stack
        p.bag[slot].count = (uint16_t)(p.bag[slot].count - count);
        return true;
    }
    for (int i = slot; i + 1 < p.bagCount; ++i) { p.bag[i] = p.bag[i + 1]; }
    --p.bagCount;
    p.bag[p.bagCount] = BagItem();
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
    if (const uint8_t why = canEquip(p.bag[index].entry)) return why == 1 ? 2 : why == 2 ? 4 : why == 3 ? 5 : 6;   // WoWVita step 3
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
    const uint32_t old = p.equipment[(size_t)slot];
    const uint16_t newLost = p.bag[index].durLost, oldLost = p.durLost[(size_t)slot];
    const ItemEnchants newEnch = p.bag[index].ench, oldEnch = p.equipEnch[(size_t)slot];   // (batch C2: they go with the item)
    p.equipment[(size_t)slot] = newEntry;
    p.durLost[(size_t)slot] = newLost;
    p.equipEnch[(size_t)slot] = newEnch;
    if (old) {
        p.bag[index].entry = old;
        p.bag[index].count = 1;
        p.bag[index].durLost = oldLost;
        p.bag[index].ench = oldEnch;
        p.bag[index].flags = 0;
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
        b.count = 1;
        b.slot = (uint8_t)std::max(0, freeVSlotFor(b.entry));
        b.durLost = p.durLost[(size_t)freeSlot];
        p.durLost[(size_t)freeSlot] = 0;
        b.ench = p.equipEnch[(size_t)freeSlot];
        p.equipEnch[(size_t)freeSlot] = ItemEnchants();
        ++p.bagCount;
        p.equipment[(size_t)freeSlot] = 0;
        slotsOut[1] = freeSlot;
    }
    recomputeGear();
    return 0;
}

void World::addMoneyToPlayer(uint32_t copper, uint32_t nowMs) {
    if (!player_ || !copper) return;
    player_->money += copper;
    profiles_[0].money = player_->money;
    emit(SimEvent::Looted, player_->guid, 0, 0, (int32_t)copper);
    (void)nowMs;
}

void World::addXp(Entity& e, uint32_t xp, uint32_t nowMs, uint64_t victim, uint32_t rested) {
    if (!e.self && !e.bot) return;
    if (!xp && !rested) return;
    if (e.self && e.level >= 60) return;   // (parity sweep 4: no XP past the last level)
    xp += rested;
    e.levelXp += xp;
    emit(SimEvent::XpGain, e.guid, victim, rested, (int32_t)xp, victim ? 0 : 1);   // (school: 0 a kill, 1 anything else)
    while (e.nextLevelXp && e.levelXp >= e.nextLevelXp && e.level < 60) {
        e.levelXp -= e.nextLevelXp;
        ++e.level;
        if (useSpellEngine() && e.self) {   // WoWVita: the pack's XP table and level stats
            e.nextLevelXp = xpToNext(e.level);
            refreshSkills();   // WoWVita step 3: weapon / defense maxima
            recalcStats(e);
            e.hp = (int32_t)e.maxHp;
            if (e.powerType == 0) e.power = (int32_t)e.maxPower;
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
    if (!e.alive()) return;
    const bool combat = e.victim != 0 || (nowMs - e.lastDamageMs < 5000);
    if (e.powerType == 3) {   // energy
        const int32_t gain = std::max<int32_t>(1, (int32_t)(e.maxPower / 10));
        if (e.power < (int32_t)e.maxPower) e.power = std::min<int32_t>(e.power + gain, (int32_t)e.maxPower);
    } else if (e.powerType == 1) {   // rage decays out of combat
        if (!combat && e.power > 0 && (nowMs / 2000) != ((nowMs - kSimStepMs) / 2000)) --e.power;
    }
    if (e.incomingDamage > 0 && (nowMs % 1000) < kSimStepMs) e.incomingDamage = e.incomingDamage * 3 / 4;
    // Creature::RegenerateAll / RegenerateHealth / RegenerateMana: every 5 s, a third of the health out of combat; mana a third
    // out of combat, in combat the intellect / spirit regen of one tick (not for 5 s after mana was spent)
    if (e.objType != 3 || e.petOwner || e.charmedBy || e.unitClass == 0) {   // (the old rule for what is not a plain creature with pack stats: players, pets, creatures from an old pack)
        if (e.powerType == 0 && e.power < (int32_t)e.maxPower) e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + std::max<int32_t>(1, (int32_t)(e.maxPower / (combat ? 100 : 35))));
        if (!combat && e.hp < (int32_t)e.maxHp) e.hp = std::min<int32_t>((int32_t)e.maxHp, e.hp + std::max<int32_t>(1, (int32_t)(e.maxHp / 200)));
        return;
    }
    if (!e.nextRegenMs) e.nextRegenMs = nowMs + 200;   // (Creature::Creature: m_regenTimer = 200)
    if (nowMs < e.nextRegenMs) return;
    e.nextRegenMs = nowMs + 5000;
    const CreatureAIInfo* ai = data_ ? data_->creatureAIInfo(e.entry) : nullptr;
    if (ai && ai->regeneration == 0) return;   // CREATURE_STATIC_FLAG_NO_AUTOMATIC_REGEN
    const bool owned = e.petOwner != 0 || e.charmedBy != 0;
    if ((!combat || e.dead) && e.hp < (int32_t)e.maxHp && !owned)
        e.hp = std::min<int32_t>((int32_t)e.maxHp, e.hp + (int32_t)(e.maxHp / 3));
    if (e.powerType == 0 && e.maxPower && e.power < (int32_t)e.maxPower) {
        int32_t add = 0;
        if (combat || owned) {
            const UnitSpellState* ss = spellStateIf(e);
            const bool recent = ss && nowMs - ss->lastManaSpendMs < 5000 && ss->lastManaSpendMs;
            if (!recent) {
                float spirit = e.createSpi, per = 0;
                switch (e.unitClass) {
                    case 11: case 3: case 2: case 9: per = spirit / 5.0f + 15.0f; break;
                    case 8: case 5: per = spirit / 4.0f + 12.5f; break;
                    case 7: per = spirit / 5.0f + 17.0f; break;
                    default: break;
                }
                const float regen = (per + 0.6f * std::sqrt(std::max(1.0f, e.createInt)) / 5.0f) * 5.0f;   // Creature::UpdateManaRegen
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
        const float range = std::max(0.0f, aggro + auraTypeSum(*p, 91));   // MOD_DETECT_RANGE (Soothe Animal, Mind Soothe)
        if (d < range && d < bestD) {
            // a stealthed target is seen only close and from the front (Unit::canDetectStealthOf as I know it: 10.5 yd
            // less the stealth value / 100, a yard more per level the creature has over the target, never beyond
            // 30, only within the front 180 degrees; touching it (< 0.388) always gives it away)
            if (p->self || p->bot || p->pseudoPlayer) {
                const UnitSpellState* ps = spellStateIf(*p);
                if (ps && ps->stealthed && d >= 0.388f) {
                    float vis = 10.5f - auraTypeSum(*p, 16) / 100.0f + (float)((int)e.level - (int)p->level) - auraTypeSum(*p, 154) / 6.0f;   // MOD_STEALTH_LEVEL (Feral Instinct, Master of Deception): a stealth point is 5/6 yd / 5 against a creature
                    vis = std::min(30.0f, std::max(0.0f, vis));
                    float da = std::atan2(p->y - e.y, p->x - e.x) - e.o;
                    while (da > 3.14159265f) da -= 6.2831853f;
                    while (da < -3.14159265f) da += 6.2831853f;
                    if (d >= vis || std::fabs(da) > 1.5707963f) return;
                }
            }
            bestD = d; best = p;
        }
    };
    consider(player_);
    for (Entity* b : bots_) consider(b);
    for (Entity* pp : pseudoActors_) consider(pp);
    if (best) {
        e.victim = best->guid;
        e.target = best->guid;
        addThreat(e, best->guid, 10);
    }
    (void)nowMs;
}

void World::tickCreature(Entity& e, uint32_t nowMs) {
    if (e.guid == steered_ && e.alive()) return;   // the client moves it (Unit::Possess: its AI is off while the player holds it)
    if (e.petOwner) { tickPet(e, nowMs); return; }   // (parity pass: a pet, totem or guardian of the party's)
    if (useSpellEngine() && data_->hasCreatureAI) { tickCreatureAI(e, nowMs); return; }   // WoWVita step 6
    if (e.dead) {
        if (e.respawnAtMs && nowMs >= e.respawnAtMs) respawn(e, nowMs);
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
        if (st.feared || st.confused) {   // runs about, does not fight
            const float a = (float)rng_.below(628) / 100.0f;
            moveToward(e, e.x + std::cos(a) * 4.0f, e.y + std::sin(a) * 4.0f, nowMs, 1.0f);
            return;
        }
        if (st.rooted) {   // fights where it stands
            Entity* t = e.victim ? entity(e.victim) : nullptr;
            e.moving = false;
            if (t && t->alive() && inMeleeRange(e, *t) && nowMs >= e.nextSwingMs) resolveSwing(e, *t, nowMs);
            return;
        }
    }
    if (!e.victim) selectCreatureTarget(e, nowMs);
    if (!e.victim) {
        // wander home slowly if displaced
        if (dist2d(e.x, e.y, e.homeX, e.homeY) > 1.0f) moveToward(e, e.homeX, e.homeY, nowMs, 0.5f);
        return;
    }
    Entity* t = entity(e.victim);
    if (!t || !t->alive()) { e.victim = e.target = 0; return; }
    e.o = angleTo(e.x, e.y, t->x, t->y);
    if (!inMeleeRange(e, *t)) {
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
    } else if (e.bot || e.pseudoPlayer) {
        if (e.pseudoPlayer) tickPseudoPlayer(e, nowMs);
        else tickBot(e, nowMs);
        if (e.moving) {
            float mx = e.moveX, my = e.moveY, stop = e.moveStopAt;
            // (batch A: a companion that can't see where it goes takes the player's way - the newest footstep it can see)
            if (e.bot && losFn && player_ && !losFn(e.x, e.y, e.z + 1.6f, mx, my, e.z + 1.6f)) {
                const Trail& tr = trails_[0];
                for (int k = 1; k <= tr.n; ++k) {
                    const int i = (tr.head - k + 64) % 32;
                    if (losFn(e.x, e.y, e.z + 1.6f, tr.x[i], tr.y[i], tr.z[i] + 1.6f)) {
                        if (std::hypot(tr.x[i] - e.x, tr.y[i] - e.y) > 1.0f) { mx = tr.x[i]; my = tr.y[i]; stop = 0.5f; }
                        break;
                    }
                }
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
                    e.o = std::atan2(t->y - e.y, t->x - e.x);
                    engineMeleeSwing(e, *t, nowMs);
                }
            } else {
                resolveSwing(e, *t, nowMs);
            }
        }
        // the off hand (dual wield, parity pass): its own timer, half damage, the white-swing table (+19 % miss)
        if (character && e.victim && t && t->alive()) {
            UnitSpellState& st = spellState(e);
            if (st.offAttackMs && knows(e, 674) && inMeleeRange(e, *t) && !st.castSpell && !st.channelSpell) {
                if (!st.nextOffSwingMs || st.nextOffSwingMs + 5000 < nowMs) st.nextOffSwingMs = nowMs + st.offAttackMs / 2;
                if (nowMs >= st.nextOffSwingMs && !st.stunned && !st.feared && !st.confused && !st.pacified) {
                    st.nextOffSwingMs = nowMs + st.offAttackMs;
                    const int32_t lo = (int32_t)st.offDmgMin, hi = (int32_t)std::max(st.offDmgMin, st.offDmgMax);
                    procHand_ = 16;
                    meleeHit(e, *t, std::max(1, (int32_t)(rng_.range(lo, hi) * (1.0f + auraTypeSum(e, 122) / 100.0f))), nullptr, 0, nowMs);
                    procHand_ = 15;   // MOD_OFFHAND_DAMAGE_PCT (Dual Wield Specialization)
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
        pathSearches_ = 0;
        // Deterministic pool order: index order.
        for (Entity& e : pool_) tickEntity(e, now_, e.self);
        updateThreatDecay(now_);
        tickDbScripts(now_);   // batch B: the database scripts' delayed steps, escorts
        if (!escorts_.empty()) tickEscorts(now_);
        if (inst_.map) instanceTick(now_);   // batch H: the hand-ported raid encounters
        if (affray_.active) tickQuestEvents(now_);   // batch I
        tickEnchants(now_);   // batch C2
        if (duelWith_) tickDuel(now_);
        tickTurned(now_);
        if (!windSummons_.empty()) tickWindSummons(now_);   // Kalimdor audit
        if (!followers_.empty()) tickFollowers(now_);
        tickEkQuests(now_);   // EK audit
        if (!questChainRuns_.empty()) tickQuestChainEvents(now_);
        if (grenka_.active || !magnets_.empty()) tickKalimdorSummons(now_);
        ++steps;
    }
    // Too far behind (a long loading screen): drop the backlog rather than run a burst of catch-up.
    if (nowMs - lastStepMs_ > 3 * kSimStepMs) lastStepMs_ = nowMs;
    now_ = nowMs;
    updateActivation(nowMs, false);
    tickPseudoEncounters(nowMs);
}

// ---------------------------------------------------------------- WoWVita: the spawn grid
namespace {
constexpr float kCellYards = 64.0f;
constexpr float kAppearDist = 100.0f;   // a spawn this close to the player gets a creature
constexpr float kVanishDist = 130.0f;   // a creature (and its home) this far away goes back to the list
constexpr float kMapGridYards = 533.33333f; // vMaNGOS SIZE_OF_GRIDS (16 x 33.333 yd cells)
constexpr float kMapGridActivationDist = 90.0f; // vMaNGOS default continent visibility / grid activation distance
inline int64_t cellKey(int cx, int cy) { return ((int64_t)cx << 32) ^ (int64_t)(uint32_t)cy; }
inline int cellOf(float v) { return (int)std::floor(v / kCellYards); }
inline bool mapGridLoadedAt(float x, float y, float playerX, float playerY) {
    auto grid = [](float v) { return (int)std::floor(v / kMapGridYards + 32.5f); };
    const float half = kMapGridYards * 0.5f;
    const float centerX = (grid(x) - 32) * kMapGridYards;
    const float centerY = (grid(y) - 32) * kMapGridYards;
    const float dx = std::max(0.0f, std::fabs(playerX - centerX) - half);
    const float dy = std::max(0.0f, std::fabs(playerY - centerY) - half);
    return dx * dx + dy * dy <= kMapGridActivationDist * kMapGridActivationDist;
}
}  // namespace

void World::buildSpawnCells() {
    spawnCells_.clear();
    cellsFor_ = data_;
    cellsSpawnCount_ = data_ ? data_->spawns.size() : 0;
    if (spawnRespawnAt_.size() != cellsSpawnCount_) spawnRespawnAt_.assign(cellsSpawnCount_, 0);   // (step 7: kept across continents)
    spawnActive_.assign(cellsSpawnCount_, 0);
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
    const float px = player_->x, py = player_->y;

    // 1. creatures far from the player (and not chasing anyone) leave the pool; a dead one keeps its respawn time
    int used = 0;
    for (Entity& e : pool_) {
        if (!e.used) continue;
        ++used;
        if (e.objType != 3) continue;
        const float d = std::min(dist2d(e.x, e.y, px, py), dist2d(e.homeX, e.homeY, px, py));
        if (d <= kVanishDist) continue;
        if (!e.dead && e.victim) continue;
        if (e.keepFar && !e.dead) continue;
        if (e.loadedByDbScript && mapGridLoadedAt(e.homeX, e.homeY, px, py)) continue;
        if (inst_.map && (e.guid == inst_.domo || e.guid == inst_.rag)) continue;   // batch H: a scripted encounter's own
        const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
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
                if (!lockedSpawns.empty() && lockedSpawns.count(idx)) continue;   // batch H: a raid boss under a lockout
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
    updatePseudoplayers(nowMs, initial);  // transient settlement facades and hostile city groups
}

// batch I: a spawn brought in out of the usual range (a boss's partner in a fight: the Twin Emperors)
Entity* World::forceSpawn(uint32_t entry, uint32_t nowMs) {
    if (!data_) return nullptr;
    for (uint32_t idx = 0; idx < data_->spawns.size() && idx < spawnActive_.size(); ++idx) {
        const Spawn& sp = data_->spawns[idx];
        if (sp.entry != entry || sp.map != currentMap() || spawnActive_[idx]) continue;
        if (spawnRespawnAt_[idx] && nowMs < spawnRespawnAt_[idx]) continue;
        if (!lockedSpawns.empty() && lockedSpawns.count(idx)) continue;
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
            // LoadCreatureSpawn requires the spawn's map grid to be resident. Track grid coverage
            // separately from creature activation so distant spawns in the same loaded grid work.
            if (!player_ || !mapGridLoadedAt(sp.x, sp.y, player_->x, player_->y)) continue;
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
void World::spawnBot(int i, uint32_t nowMs) {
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
    e.levelXp=p.xp; e.nextLevelXp=p.nextXp;
    e.faction = player_->faction;   // WoWVita step 2: the player's side (companions are of the player's faction)
    e.displayId = p.appearanceDisplayId ? p.appearanceDisplayId : 49;
    const bool deadMercenary = (p.skinLook[0] == kCompanionProfileMercenary || p.skinLook[2]) && p.hp <= 0;
    e.hp = p.hp > 0 ? p.hp : (deadMercenary ? 0 : (int32_t)p.maxHp);
    e.dead = deadMercenary;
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
    e.dmgMin = (uint32_t)(e.dmgMin * companionPower(e)); e.dmgMax = (uint32_t)(e.dmgMax * companionPower(e));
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
        buildCompanion(i, p.skinLook[0] != kCompanionProfileMercenary);
        if (deadMercenary) {
            e.hp = 0; e.dead = true; e.respawnAtMs = 0;
            if (p.skinLook[2]) for (int k=0;k<p.bagCount;++k)
                if (p.bag[k].entry==kCompanionRevivalItem && p.bag[k].count) e.respawnAtMs=nowMs+60000u;
        } else e.hp = std::max<int32_t>(1, (int32_t)(hpF * (float)e.maxHp));
        if (!deadMercenary && e.powerType == 0) e.power = (int32_t)e.maxPower;
    }
}

namespace {
std::string travelerName(uint8_t race,uint64_t serial) {
    static const char* roots[8][4]={{"Alden","Maris","Teren","Elara"},{"Gor","Thrak","Mog","Dru"},{"Brom","Dagna","Thori","Bruni"},{"Luna","Thala","Shaela","Alari"},{"Mord","Ves","Corv","Morwen"},{"Hamu","Tahu","Maka","Aponi"},{"Tink","Fizzi","Nim","Bixi"},{"Zul","Jin","Vola","Roka"}};
    const unsigned r=race>=1 && race<=8?race-1:0;
    std::string name=roots[r][serial%4]; serial/=4;
    do { name+=(char)('a'+serial%26); serial/=26; } while(serial);
    return name;
}
}

Entity* World::spawnPseudoPlayer(uint8_t slot, uint16_t encounter, uint8_t team, uint8_t mode, Role role,
                                uint16_t level, float x, float y, float z, uint32_t nowMs) {
    if (!data_ || !player_ || slot >= kMaxPseudoPlayers || pseudoActors_[slot]) return nullptr;
    static const char* const names[] = {"Ari", "Bren", "Cora", "Dain", "Eira", "Fenn", "Galen", "Hale",
                                        "Iris", "Jorin", "Kara", "Lio", "Mira", "Noll", "Orin", "Pella"};
    const bool playerHorde = profiles_[0].race == 2 || profiles_[0].race == 5 ||
                             profiles_[0].race == 6 || profiles_[0].race == 8;
    const bool horde = mode == 2 ? (playerHorde ^ (team != 0)) : !playerHorde;
    const uint8_t cls = (uint8_t)(1 + rng_.below(9));
    const uint8_t gender = (uint8_t)rng_.below(2);
    const std::string name = names[rng_.below((uint32_t)(sizeof(names) / sizeof(names[0])))] +
                             std::string(1, (char)('A' + rng_.below(26)));
    CharacterProfile& p = profiles_[1 + kMaxGroup + slot];
    if (!companionProfile(*data_, cls, role, 0, gender, level, name, p, -1, horde)) return nullptr;
    p.name=travelerName(p.race,++pseudoNameSerial_);
    p.isBot = true;
    p.skinLook[0] = 3; // enable the shared player spell, talent, gear, and passive builder
    p.guid = 0x0000000F00000000ull | ((uint64_t)encounter << 8) | (uint64_t)(slot + 1);
    p.hp = (int32_t)p.maxHp;
    p.power = p.powerType == 1 ? 0 : (int32_t)p.maxPower;

    Entity& e = allocate(p.guid);
    if (!e.used) { p = CharacterProfile(); return nullptr; }
    e.objType = 4;
    e.playerLike = true;
    e.pseudoPlayer = true;
    e.pseudoSlot = slot;
    e.pseudoTeam = team;
    e.pseudoMode = mode;
    e.pseudoEncounter = encounter;
    e.profileIndex = (int8_t)(1 + kMaxGroup + slot);
    e.botRole = p.role;
    e.level = (uint8_t)std::min<uint16_t>(60, p.level);
    static const uint32_t raceFaction[9] = {0, 1, 2, 3, 4, 5, 6, 115, 116};
    e.faction = p.race < 9 ? raceFaction[p.race] : 0;
    e.displayId = nativeDisplayOf(p.race, p.gender);
    e.hp = (int32_t)p.maxHp; e.maxHp = p.maxHp;
    e.power = p.power; e.maxPower = p.maxPower; e.powerType = p.powerType;
    e.speed = 7.0f; e.combatReach = 1.5f; e.boundingRadius = 0.5f;
    e.spellCount = std::min<uint8_t>(p.spellCount, (uint8_t)e.spells.size());
    for (uint8_t i = 0; i < e.spellCount; ++i) e.spells[i] = p.spells[i];
    e.dmgMin = 4; e.dmgMax = 7; e.attackMs = 2000;
    if (const ItemTemplate* weapon = data_->item(p.equipment[15])) {
        if (weapon->delayMs >= 500) e.attackMs = weapon->delayMs;
        if (weapon->dmgMax > 0) { e.dmgMin = (uint32_t)weapon->dmgMin; e.dmgMax = (uint32_t)weapon->dmgMax; }
    }
    e.dmgMin = (uint32_t)(e.dmgMin * companionPower(e));
    e.dmgMax = (uint32_t)(e.dmgMax * companionPower(e));
    e.x = e.homeX = x; e.y = e.homeY = y; e.z = e.homeZ = z;
    e.o = e.homeO = angleTo(x, y, player_->x, player_->y);
    applyGround(e);
    e.nextDecisionMs = nowMs + 300 + (uint32_t)slot * 70;
    pseudoActors_[slot] = &e;
    p.x = e.x; p.y = e.y; p.z = e.z; p.o = e.o;
    emit(SimEvent::Appear, e.guid, 0, 0, 0); // create the player-like world object before its passive aura updates
    buildCompanion(kMaxGroup + slot, true);   // shared player spells, talents, passives, and gear; no party slot
    e.hp = (int32_t)e.maxHp;
    e.power = e.powerType == 1 ? 0 : (int32_t)e.maxPower;
    return &e;
}

void World::despawnPseudoEncounter(uint16_t encounter, uint32_t nowMs) {
    (void)nowMs;
    for (Entity& e : pool_) {
        if (!e.used || !e.pseudoPlayer || e.pseudoEncounter != encounter) continue;
        const uint64_t guid = e.guid;
        emit(SimEvent::Vanish, guid, 0, 0, 0);
        spellState_.erase(guid); chase_.erase(guid); walk_.erase(guid);
        const uint8_t slot = e.pseudoSlot;
        if (slot < kMaxPseudoPlayers) {
            pseudoActors_[slot] = nullptr;
            profiles_[1 + kMaxGroup + slot] = CharacterProfile();
            botBook_[(size_t)(kMaxGroup + slot)].clear();
            botBest_[(size_t)(kMaxGroup + slot)].clear();
        }
        for (Entity& other : pool_) if (other.used && &other != &e) {
            if (other.victim == guid) other.victim = 0;
            if (other.target == guid) other.target = 0;
            for (uint8_t i = 0; i < other.threatCount; ++i)
                if (other.threat[i].who == guid) other.threat[i] = other.threat[--other.threatCount];
        }
        e = Entity();
    }
}

void World::tickPseudoEncounters(uint32_t nowMs) {
    if (!player_) return;
    uint16_t ids[kMaxPseudoPlayers] = {};
    uint8_t nIds = 0;
    bool leaveAll = currentMap() != pseudoEncounterMap_;
    for (const Entity& e : pool_) if (e.used && e.pseudoPlayer) {
        bool found = false;
        for (uint8_t i = 0; i < nIds; ++i) if (ids[i] == e.pseudoEncounter) found = true;
        if (!found) ids[nIds++] = e.pseudoEncounter;
        if (dist2d(player_->x, player_->y, e.x, e.y) > 150.0f) leaveAll = true;
    }
    for (uint8_t i = 0; i < nIds; ++i) {
        bool alive = false;
        for (const Entity& e : pool_) if (e.used && e.pseudoPlayer && e.pseudoEncounter == ids[i] && e.alive()) alive = true;
        if (leaveAll || !alive) despawnPseudoEncounter(ids[i], nowMs);
    }
    if (nowMs < nextPseudoEncounterMs_) return;
    nextPseudoEncounterMs_ = nowMs + kPseudoEncounterCheckMs;
    if (currentMap() != 0 && currentMap() != 1) return;
    if (data_ && data_->isInstance(currentMap())) return;
    if (!data_ || !player_->alive() || player_->victim || player_->flying) return;
    for (const Entity& e : pool_) if (e.used && e.pseudoPlayer) return;
    const WorldData::AreaInfo* area = data_->areaInfo(profiles_[0].zoneId);
    if (!area || area->map != currentMap()) return;
    constexpr uint32_t cityFlags = 0x00000100u | 0x00000008u | 0x00000020u | 0x00000200u;
    if (area->flags & cityFlags) return;
    if (rng_.below(kPseudoEncounterRollDenominator) != 0) return; // provisional rare rate (~12 minute mean)

    const auto teamIt = data_->areaTeams.find(profiles_[0].zoneId);
    const bool contested = teamIt != data_->areaTeams.end() && teamIt->second == 0;
    const uint32_t pick = rng_.below(100);
    const uint8_t mode = contested ? (pick < 70 ? 0 : pick < 90 ? 2 : 1)
                                   : (pick < 85 ? 0 : 1); // lone > skirmish > party
    uint8_t partySize = 1;
    if (mode != 0) {
        const uint32_t sizeRoll = rng_.below(4);
        partySize = sizeRoll == 0 ? 3 : sizeRoll == 3 ? 5 : 4;
    }
    const uint8_t total = mode == 2 ? (uint8_t)(partySize * 2) : partySize;
    uint8_t slots[kMaxPseudoPlayers] = {};
    uint8_t used = 0;
    for (uint8_t i = 0; i < kMaxPseudoPlayers && used < total; ++i)
        if (!pseudoActors_[i]) slots[used++] = i;
    if (used < total) return;

    std::vector<uint16_t> nearbyLevels;
    for (const Spawn& sp : data_->spawns) {
        const uint32_t spawnMap = sp.map == 0xFFFF ? data_->mapId : sp.map;
        if (spawnMap != currentMap() || dist2d(player_->x, player_->y, sp.x, sp.y) > 90.0f) continue;
        const CreatureTemplate* t = data_->creature(sp.entry);
        if (!t || !t->minLevel) continue;
        nearbyLevels.push_back((uint16_t)((t->minLevel + t->maxLevel) / 2));
    }
    uint16_t center = (uint16_t)player_->level;
    if (!nearbyLevels.empty()) {
        std::sort(nearbyLevels.begin(), nearbyLevels.end());
        center = nearbyLevels[nearbyLevels.size() / 2];
    } else if (area->level > 0) {
        center = (uint16_t)area->level;
    }
    center = std::min<uint16_t>(60, std::max<uint16_t>(1, center));
    const uint16_t lowLevel = center > 2 ? (uint16_t)(center - 2) : 1;
    const uint16_t highLevel = std::min<uint16_t>(60, (uint16_t)(center + 2));
    const uint16_t encounter = ++pseudoEncounterSerial_ ? pseudoEncounterSerial_ : ++pseudoEncounterSerial_;
    pseudoEncounterMap_ = currentMap();
    const float angle = (float)rng_.below(6283) / 1000.0f;
    const float radius = kPseudoEncounterMinDistance + (float)rng_.below((uint32_t)((kPseudoEncounterMaxDistance - kPseudoEncounterMinDistance) * 10.0f + 1.0f)) / 10.0f;
    const float cx = player_->x + std::cos(angle) * radius;
    const float cy = player_->y + std::sin(angle) * radius;
    auto spawnMember = [&](uint8_t side, uint8_t member) {
        Role role = Role::Dps;
        if (mode == 0) role = (Role)rng_.below(4);
        else if (member == 0) role = Role::Tank;
        else if (member == 1) role = Role::Healer;
        else role = rng_.below(2) ? Role::Dps : Role::Caster;
        const float a = (float)member * 1.5708f + (float)side * 3.14159f + (float)rng_.below(628) / 100.0f;
        const float r = mode == 0 ? 0.0f : 2.0f + (float)rng_.below(40) / 10.0f;
        const uint16_t level = lowLevel + (uint16_t)rng_.below((uint32_t)(highLevel - lowLevel + 1));
        Entity* e = spawnPseudoPlayer(slots[(uint8_t)(side * partySize + member)], encounter, side, mode,
                                      role, level, cx + std::cos(a) * r, cy + std::sin(a) * r, player_->z, nowMs);
        if (e && mode == 2) {
            const uint8_t opposing = (uint8_t)(1 - side);
            Entity* target = nullptr;
            float best = 1e9f;
            for (uint8_t j = 0; j < used; ++j) {
                Entity* candidate = pseudoActors_[slots[j]];
                if (!candidate || candidate == e || candidate->pseudoEncounter != encounter || candidate->pseudoTeam != opposing) continue;
                const float d = dist2d(e->x, e->y, candidate->x, candidate->y);
                if (d < best) { best = d; target = candidate; }
            }
            if (target) startAttack(*e, target->guid, nowMs);
        }
    };
    for (uint8_t i = 0; i < partySize; ++i) spawnMember(0, i);
    if (mode == 2) for (uint8_t i = 0; i < partySize; ++i) spawnMember(1, i);
}

bool World::hireBot(int slot, const CharacterProfile& profile, uint32_t nowMs, bool mercenary) {
    if (slot < 0 || slot >= kMaxGroup || bots_[(size_t)slot]) return false;
    CharacterProfile& p = profiles_[1 + slot];
    const uint64_t guid = 0x0000000000000B01ull + (uint64_t)slot + 0x100ull * (uint64_t)(++hires_ & 0xFF);
    p = profile;
    p.used = true;
    p.isBot = true;
    p.skinLook[0] = mercenary ? kCompanionProfileMercenary : kCompanionProfileHired;
    p.guid = guid;   // a new guid: the client must not mix it up with the companion that had this slot
    botsEnabled_ = true;
    spawnBot(slot, nowMs);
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
    profiles_[1 + slot].skinLook[0] = kCompanionProfileDismissed;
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
    if (!e.bot) return;
    if (e.pseudoplayer) {
        if (e.nextDecisionMs <= nowMs) { e.nextDecisionMs = nowMs + 200; pseudoplayerThink(*this, e, nowMs); }
        return;
    }
    if (!botsEnabled_) return;
    // WoWVita: a hired companion levels with the one who hired it (Microbot)
    if (player_ && e.botIndex >= 0 && engineBot(e) && profiles_[1 + e.botIndex].skinLook[0] == 1 && !profiles_[1 + e.botIndex].skinLook[2] && e.level != player_->level) {   // step 8: everything for the new level
        profiles_[1 + e.botIndex].level = player_->level;
        buildCompanion(e.botIndex, true);
        emit(SimEvent::LevelUp, e.guid, 0, 0, e.level);
        petOwnerLeveled(e, nowMs);
    }
    if (player_ && e.botIndex >= 0 && profiles_[1 + e.botIndex].skinLook[0] == 1 && !profiles_[1 + e.botIndex].skinLook[2] && e.level != player_->level) {
        CharacterProfile& p = profiles_[1 + e.botIndex];
        const float hpF = e.maxHp ? (float)e.hp / (float)e.maxHp : 1.0f;
        e.level = player_->level;
        p.level = e.level;
        uint32_t hp = 0, pw = 0;
        companionStats(p.cls, (Role)e.botRole, e.level, &hp, &pw);
        e.maxHp = p.maxHp = hp;
        if (e.alive()) e.hp = std::max<int32_t>(1, (int32_t)(hpF * hp));
        if (p.powerType == 0) e.maxPower = p.maxPower = pw;
        e.dmgMin = (uint32_t)(meleeBase_[(size_t)e.botIndex][0] * companionPower(e));
        e.dmgMax = (uint32_t)(meleeBase_[(size_t)e.botIndex][1] * companionPower(e));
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
    if (e.nextDecisionMs > nowMs) return;
    e.nextDecisionMs = nowMs + 200;
    botThink(*this, e, nowMs);
    // Rejoin if the party has been left far behind: run faster first, teleport only when it is really lost.
    if (player_) {
        const float d = dist2d(e.x, e.y, player_->x, player_->y);
        e.speed = (d > 28.0f && !e.victim) ? 9.5f : 7.0f;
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


void World::spawnPseudoplayer(int slot, const CharacterProfile& profile, uint16_t group, uint32_t nowMs, bool initial) {
    if (slot < kRaidAlly0 || slot >= kMaxGroup || bots_[(size_t)slot] || pseudoplayers_[(size_t)slot] || !player_) return;
    CharacterProfile& p = profiles_[1 + slot];
    p = profile;
    p.used = true;
    p.isBot = true;
    const uint64_t guid = 0xF200000000000000ull | (++pseudoGuidSerial_ & 0x00FFFFFFFFFFFFFFull);
    p.guid = guid;
    Entity& e = allocate(guid);
    if (!e.used) { p = CharacterProfile(); return; }
    e.objType = 4; e.playerLike = true; e.bot = true; e.pseudoplayer = true; e.pseudoGroup = group;
    e.botIndex = (int8_t)slot; e.profileIndex = (int8_t)(1 + slot); e.botRole = p.role;
    e.level = (uint8_t)std::min<uint16_t>(60, std::max<uint16_t>(1, p.level));
    static const uint32_t kRaceFaction[9] = {1, 1, 2, 3, 4, 5, 6, 115, 116};
    e.faction = p.race < 9 ? kRaceFaction[p.race] : 1;
    e.displayId = p.appearanceDisplayId ? p.appearanceDisplayId : 49;
    if(p.skinLook[2]) { e.npcFlags=1; e.faction=player_->faction; }
    e.hp = p.hp > 0 ? p.hp : (int32_t)p.maxHp; e.maxHp = p.maxHp ? p.maxHp : 100;
    e.power = p.power; e.maxPower = p.maxPower; e.powerType = p.powerType;
    e.speed = 7.0f; e.combatReach = 1.5f; e.boundingRadius = 0.5f;
    e.spellCount = std::min<uint8_t>(p.spellCount, (uint8_t)e.spells.size());
    for (uint8_t k = 0; k < e.spellCount; ++k) e.spells[k] = p.spells[k];
    e.dmgMin = 4; e.dmgMax = 7; e.attackMs = 2000;
    if (const ItemTemplate* it = data_ ? data_->item(p.equipment[15]) : nullptr) {
        if (it->delayMs >= 500) e.attackMs = it->delayMs;
        if (it->dmgMax > 0) { e.dmgMin = (uint32_t)it->dmgMin; e.dmgMax = (uint32_t)it->dmgMax; }
    }
    e.x = p.x; e.y = p.y; e.z = p.z; e.o = p.o;
    e.homeX = e.x; e.homeY = e.y; e.homeZ = e.z; e.homeO = e.o;
    e.tacticalMode = 1; e.nextDecisionMs = nowMs + 200;
    e.pseudoNextActivityMs = nowMs + 5000u + rng_.below(16000u);
    pseudoplayers_[(size_t)slot] = &e;
    botsEnabled_ = true;
    applyGround(e);
    if (engineBot(e)) {
        buildCompanion(slot, true);
        for (uint32_t id : botBook_[(size_t)slot]) {
            if (e.spellCount >= e.spells.size()) break;
            if (data_ && data_->spell(id)) e.spells[e.spellCount++] = id;
        }
    }
    p.x = e.x; p.y = e.y; p.z = e.z; p.o = e.o;
    if (!initial) emit(SimEvent::Appear, e.guid, 0, 0, 0);
}

void World::clearPseudoplayers(uint32_t nowMs, bool initial) {
    (void)nowMs;
    for (int slot = kRaidAlly0; slot < kMaxGroup; ++slot) {
        Entity* e = pseudoplayers_[(size_t)slot];
        if (!e) continue;
        const uint64_t guid = e->guid;
        if (!initial) emit(SimEvent::Vanish, guid, 0, 0, 0);
        for (Entity& other : pool_) if (other.used) {
            if (other.victim == guid) other.victim = 0;
            if (other.target == guid) other.target = 0;
        }
        spellState_.erase(guid); brains_.erase(guid); chase_.erase(guid);
        *e = Entity(); pseudoplayers_[(size_t)slot] = nullptr;
        profiles_[1 + slot] = CharacterProfile();
        botBook_[(size_t)slot].clear(); botBest_[(size_t)slot].clear();
        givenMask_[(size_t)slot] = 0; companionGearDirty[(size_t)slot] = false;
    }
}

int World::pseudoplayerCount() const {
    int n = 0;
    for (int slot = kRaidAlly0; slot < kMaxGroup; ++slot) n += pseudoplayers_[(size_t)slot] != nullptr;
    return n;
}

void World::updatePseudoplayers(uint32_t nowMs, bool initial) {
    if (!data_ || !player_ || data_->isInstance(currentMap())) {
        if (pseudoAnchorId_ != 0xFFFFFFFFu) clearPseudoplayers(nowMs, initial);
        pseudoAnchorId_ = pseudoAnchorMap_ = pseudoAnchorZone_ = 0xFFFFFFFFu;
        pseudoSpotCount_ = 0;
        return;
    }
    bool capital = false, capitalHorde = false;
    switch (zoneId) {
        case 1519: case 1537: case 1657: case 3557: capital = true; break;
        case 1497: case 1637: case 1638: case 3487: capital = true; capitalHorde = true; break;
        default: break;
    }
    const WorldData::Tavern* anchor = nullptr;
    uint32_t anchorId = 0xFFFFFFFFu;
    float nearest = capital ? 1400.0f : 220.0f;
    for (const auto& kv : data_->taverns) {
        const WorldData::Tavern& t = kv.second;
        if (t.map != currentMap()) continue;
        const float d = std::sqrt((player_->x - t.x) * (player_->x - t.x) +
                                  (player_->y - t.y) * (player_->y - t.y) +
                                  (player_->z - t.z) * (player_->z - t.z));
        if (d < nearest) { nearest = d; anchor = &t; anchorId = kv.first; }
    }
    if (!anchor) {
        if (pseudoAnchorId_ != 0xFFFFFFFFu) clearPseudoplayers(nowMs, initial);
        pseudoAnchorId_ = pseudoAnchorMap_ = pseudoAnchorZone_ = 0xFFFFFFFFu;
        pseudoSpotCount_ = 0;
        return;
    }
    const bool sameTown=anchorId==pseudoAnchorId_ && currentMap()==pseudoAnchorMap_ && zoneId==pseudoAnchorZone_;
    const bool sameRoster=pseudoTownRevision_==townRosterRevision && pseudoBindMap_==bind.map && pseudoBindX_==bind.x && pseudoBindY_==bind.y;
    if(sameTown && sameRoster && (!capital || std::hypot(player_->x-pseudoCenterX_,player_->y-pseudoCenterY_)<160.0f)) return;
    // Never erase a live fight merely because the player crosses a district boundary.
    if(sameTown && sameRoster) for(const auto* e:pseudoplayers_) if(e && (e->victim || e->castSpell)) return;
    pseudoCenterX_=player_->x; pseudoCenterY_=player_->y;
    pseudoTownRevision_=townRosterRevision; pseudoBindMap_=bind.map; pseudoBindX_=bind.x; pseudoBindY_=bind.y;

    clearPseudoplayers(nowMs, initial);
    pseudoAnchorId_ = anchorId; pseudoAnchorMap_ = currentMap(); pseudoAnchorZone_ = zoneId;
    pseudoSpotCount_ = 1;
    pseudoSpots_[0] = PseudoSpot{anchor->x, anchor->y, anchor->z, 0};

    const bool playerHorde = player_->faction == 2 || player_->faction == 5 || player_->faction == 6 || player_->faction == 116;
    uint32_t cityFaction = 0;
    int cityFactionCount = 0, localSpawnCount = 0;
    std::unordered_map<uint32_t, int> factionCounts;
    for (uint32_t spawnIdx = 0; spawnIdx < data_->spawns.size(); ++spawnIdx) {
        const Spawn& sp = data_->spawns[spawnIdx];
        if (sp.map != 0xFFFF && sp.map != currentMap()) continue;
        if (std::hypot(sp.x - (capital?player_->x:anchor->x), sp.y - (capital?player_->y:anchor->y)) > (capital?260.0f:120.0f)) continue;
        ++localSpawnCount;
        const CreatureTemplate* ct = data_->creature(sp.entry);
        if (!ct) continue;
        if ((ct->npcFlags & 0x4u) && data_->vendors.count(ct->entry) && pseudoSpotCount_ < (int)pseudoSpots_.size()) {
            const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(ct->entry & 0xFFFFFF) << 24) | (uint64_t)(spawnIdx + 1);
            pseudoSpots_[(size_t)pseudoSpotCount_++] = PseudoSpot{sp.x, sp.y, sp.z, guid};
        }
        if (!(ct->npcFlags & 3u) || !ct->faction) continue;
        const int count = ++factionCounts[ct->faction];
        if (count > cityFactionCount) { cityFactionCount = count; cityFaction = ct->faction; }
    }
    const bool enemyCity = capital ? capitalHorde != playerHorde
                                  : cityFaction && data_->hostile(player_->faction, cityFaction);
    const bool actorHorde = enemyCity ? !playerHorde : playerHorde;
    int population = localSpawnCount >= 50 ? 12 : localSpawnCount >= 18 ? 8 : 4;
    if (capital) population = 16;
    if (enemyCity) population = std::max(8, std::min(10, population));
    static const uint8_t kAllianceRaces[] = {1, 3, 4, 7};
    static const uint8_t kHordeRaces[] = {2, 5, 6, 8};
    static const uint8_t kClasses[] = {1, 2, 3, 4, 5, 7, 8, 9, 11};
    static const char* kNames[] = {"Alden", "Mira", "Tomas", "Lysa", "Borin", "Nella", "Darin", "Sela",
                                   "Kellan", "Riona", "Joren", "Talia", "Bran", "Eryn", "Marek", "Vera"};
    uint16_t group = (uint16_t)(((anchorId * 31u) ^ (zoneId * 17u)) & 0xFFFFu);
    if (!group) group = 1;
    const WorldData::AreaInfo* area = data_->areaInfo(zoneId);
    const uint16_t localLevel = area && area->level > 0 ? (uint16_t)std::min<int>(60, area->level)
                                                        : (uint16_t)std::max<uint8_t>(1, player_->level);
    if(capital && pseudoSpotCount_>1 && nearest>220.0f) pseudoSpots_[0]=pseudoSpots_[1];
    const bool homeTown=bind.set && bind.map==currentMap() &&
        std::hypot(bind.x-anchor->x,bind.y-anchor->y)<(capital?1400.0f:220.0f) && !enemyCity;
    if(homeTown) for(const auto& owned:townCompanions) {
        int slot=-1; for(int j=kRaidAlly0;j<kMaxGroup;++j) if(!bots_[j] && !pseudoplayers_[j]) { slot=j; break; }
        if(slot<0) break;
        CharacterProfile q=owned;
        const auto& hub=pseudoSpots_[(size_t)(owned.skinLook[2]%pseudoSpotCount_)];
        q.x=hub.x+2.0f; q.y=hub.y+2.0f; q.z=hub.z;
        spawnPseudoplayer(slot,q,group,nowMs,initial);
        if(auto* e=pseudoplayers_[slot]) e->pseudoSocialGroup=(uint8_t)(owned.skinLook[2]%4);
    }
    for (int n = 0; n < population; ++n) {
        int slot = -1;
        for (int s = kRaidAlly0; s < kMaxGroup; ++s)
            if (!bots_[(size_t)s] && !pseudoplayers_[(size_t)s]) { slot = s; break; }
        if (slot < 0) break;
        const Role role = enemyCity ? (n == 0 ? Role::Tank : n == 1 ? Role::Healer : (n % 2 ? Role::Dps : Role::Caster))
                                    : Role::Dps;
        uint8_t cls = 1;
        for (int tries = 0; tries < 24; ++tries) {
            const uint8_t pick = kClasses[rng_.below((uint32_t)(sizeof(kClasses) / sizeof(kClasses[0])))];
            if (companionClassForFaction(pick, actorHorde)) { cls = pick; break; }
        }
        const uint8_t race = actorHorde ? kHordeRaces[rng_.below(4)] : kAllianceRaces[rng_.below(4)];
        const uint16_t level = enemyCity && capital ? (uint16_t)(55 + rng_.below(6)) : localLevel;
        const std::string name = kNames[rng_.below((uint32_t)(sizeof(kNames) / sizeof(kNames[0])))];
        CharacterProfile profile;
        if (!companionProfile(*data_, cls, role, race, (uint8_t)rng_.below(2), level, name, profile, -1, actorHorde)) continue;
        profile.name=travelerName(profile.race,++pseudoNameSerial_);
        const float angle = (float)rng_.below(628) / 100.0f;
        const float radius = 2.0f + (float)rng_.below(300) / 100.0f;
        const int cohort = n / 4;
        const PseudoSpot* hub = !enemyCity && pseudoSpotCount_ > 1 && (cohort % 2 == 0)
            ? &pseudoSpots_[1 + (cohort % (pseudoSpotCount_ - 1))] : &pseudoSpots_[0];
        profile.x = hub->x + std::cos(angle) * radius;
        profile.y = hub->y + std::sin(angle) * radius;
        profile.z = hub->z;
        profile.o = angle + 3.14159f;
        spawnPseudoplayer(slot, profile, group, nowMs, initial);
        if (Entity* actor = pseudoplayers_[(size_t)slot]) actor->pseudoSocialGroup = (uint8_t)cohort;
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

