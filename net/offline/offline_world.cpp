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
    pseudoGuidSerial_ = 0;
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
    if (profiles_[0].guid == 0) profiles_[0].guid = 0x0000000000000001ull;
    freshPlayer_ = profiles_[0].maxHp == 0;   // WoWVita step 2: a new character (the level tables give its health)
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
    for (int i = kMaxParty; i < kMaxGroup; ++i) profiles_[1 + i] = CharacterProfile();   // batch H: restore the saved raid reserve only on raid entry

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
    // a level between its template's (vMaNGOS SelectLevel): health and mana in proportion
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
}

// ---------------------------------------------------------------- events
void World::emit(uint8_t type, uint64_t a, uint64_t b, uint32_t spell, int32_t value, uint8_t school, uint8_t flags) {
    if (eventCount_ >= kMaxEvents) return;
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
    if (eventCount_ >= kMaxEvents) return;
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
    if (!groundFn_) return;
    float z = e.z;
    if (groundFn_(e.x, e.y, e.z, &z)) e.z = z;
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
    const float step = e.speed * ((float)kSimStepMs / 1000.0f);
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
    int32_t dmg = amount;
    if (dst.armor > 0 && school == 0) dmg = dmg - dmg * (int32_t)dst.armor / (int32_t)(dst.armor + 400);
    if (dmg < 1) dmg = 1;
    if (inst_.map == 531 && dst.objType == 3 && &src != &dst && aqDamage(src, dst, dmg, spell, school, nowMs)) return;   // (AQ: immunities, Viscidus)
    dst.hp -= dmg;
    if (dst.self && testUnkillable_ && dst.hp < 1) dst.hp = 1;   // (the tests: a player who cannot die)
    if (inst_.map == 531 && dst.objType == 3) aqDamageTaken(dst, dmg, nowMs);   // (the twins: one health)
    dst.lastDamageMs = nowMs;
    dst.incomingDamage = std::min<int32_t>(dst.incomingDamage + dmg, 100000);
    if (dst.powerType == 1 && dst.alive())   // rage from being hit
        dst.power = std::min<int32_t>(dst.power + 5, (int32_t)dst.maxPower);
    emit(SimEvent::Damage, src.guid, dst.guid, spell, dmg, school);
    if (dst.self && &src != &dst && !flightActive_ && useSpellEngine()) dismount(dst, nowMs);   // a mounted player who is hit is thrown off
    if (preventedByThekal) return;   // (Zul'Gurub: feign death instead of dying)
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
                    meleeHit(e, *t, std::max(1, (int32_t)rng_.range(lo, hi)), nullptr, 0, nowMs);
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
    while (nowMs - lastStepMs_ >= kSimStepMs && steps < 8) {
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
        if (grenka_.active || !magnets_.empty()) tickKalimdorSummons(now_);
        ++steps;
    }
    // Too far behind (a long loading screen): drop the backlog rather than run a burst of catch-up.
    if (nowMs - lastStepMs_ > 8 * kSimStepMs) lastStepMs_ = nowMs;
    now_ = nowMs;
    updateActivation(nowMs, false);
    tickPseudoEncounters(nowMs);
}

// ---------------------------------------------------------------- WoWVita: the spawn grid
namespace {
constexpr float kCellYards = 64.0f;
constexpr float kAppearDist = 100.0f;   // a spawn this close to the player gets a creature
constexpr float kVanishDist = 130.0f;   // a creature (and its home) this far away goes back to the list
inline int64_t cellKey(int cx, int cy) { return ((int64_t)cx << 32) ^ (int64_t)(uint32_t)cy; }
inline int cellOf(float v) { return (int)std::floor(v / kCellYards); }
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
    for (const Cand& c : cands) {
        if (used >= kMaxEntities - 1) break;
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
    e.faction = player_->faction;   // WoWVita step 2: the player's side (companions are of the player's faction)
    e.displayId = p.appearanceDisplayId ? p.appearanceDisplayId : 49;
    const bool deadMercenary = p.skinLook[0] == kCompanionProfileMercenary && p.hp <= 0;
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
            e.hp = 0;
            e.dead = true;
        } else {
            e.hp = std::max<int32_t>(1, (int32_t)(hpF * (float)e.maxHp));
        }
        if (e.powerType == 0 && e.alive()) e.power = (int32_t)e.maxPower;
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
    if (player_ && e.botIndex >= 0 && engineBot(e) && profiles_[1 + e.botIndex].skinLook[0] == kCompanionProfileHired && e.level != player_->level) {   // step 8: everything for the new level
        profiles_[1 + e.botIndex].level = player_->level;
        buildCompanion(e.botIndex, true);
        emit(SimEvent::LevelUp, e.guid, 0, 0, e.level);
        petOwnerLeveled(e, nowMs);
    }
    if (player_ && e.botIndex >= 0 && profiles_[1 + e.botIndex].skinLook[0] == kCompanionProfileHired && e.level != player_->level) {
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
    e.displayId = 49; e.hp = p.hp > 0 ? p.hp : (int32_t)p.maxHp; e.maxHp = p.maxHp ? p.maxHp : 100;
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
    const WorldData::Tavern* anchor = nullptr;
    uint32_t anchorId = 0xFFFFFFFFu;
    float nearest = 220.0f;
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
    if (anchorId == pseudoAnchorId_ && currentMap() == pseudoAnchorMap_ && zoneId == pseudoAnchorZone_) return;
    clearPseudoplayers(nowMs, initial);
    pseudoAnchorId_ = anchorId; pseudoAnchorMap_ = currentMap(); pseudoAnchorZone_ = zoneId;
    pseudoSpotCount_ = 1;
    pseudoSpots_[0] = PseudoSpot{anchor->x, anchor->y, anchor->z, 0};

    bool capital = false, capitalHorde = false;
    switch (zoneId) {
        case 1519: case 1537: case 1657: case 3557: capital = true; break;
        case 1497: case 1637: case 1638: case 3487: capital = true; capitalHorde = true; break;
        default: break;
    }
    const bool playerHorde = player_->faction == 2 || player_->faction == 5 || player_->faction == 6 || player_->faction == 116;
    uint32_t cityFaction = 0;
    int cityFactionCount = 0, localSpawnCount = 0;
    std::unordered_map<uint32_t, int> factionCounts;
    for (uint32_t spawnIdx = 0; spawnIdx < data_->spawns.size(); ++spawnIdx) {
        const Spawn& sp = data_->spawns[spawnIdx];
        if (sp.map != 0xFFFF && sp.map != currentMap()) continue;
        if (std::hypot(sp.x - anchor->x, sp.y - anchor->y) > 120.0f) continue;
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

