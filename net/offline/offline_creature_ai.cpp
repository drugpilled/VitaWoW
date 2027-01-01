// offline_creature_ai.cpp — WoWVita step 6: creature AI, ported from vMaNGOS.
//
//   - CreatureAI::UpdateSpellsList / DoSpellsListCasts (creature_spells: every 1.2 s, chance, target type, cast flags,
//     initial / repeat timers; CF_MAIN_RANGED_SPELL stops chasing and melee while the spell works) and
//     Creature::TryToCast's checks, cast through the whole-spell engine (cast times, interrupts, pushback, auras)
//   - BasicAI::MoveInLineOfSight + Creature::GetAttackDistance (detection_range, 1 yd per level, at least 5 yd)
//   - Creature::CallAssistance (10 yd, after 1.5 s, the same faction template), CallForHelp (call_for_help_range
//     every second when 10 yd from home), CanAssistTo / CanRespondToCallForHelpAgainst / CanFleeFromCallForHelpAgainst
//     (faction template flags 0x1 / 0x400)
//   - leashing: Creature::IsOutOfThreatArea (max(attack distance * 1.5, 50 yd) from where the fight began, 12 s
//     without being hit or put in combat), leash_range; EnterEvadeMode (auras off, home, full health, EVADE events)
//   - CreatureEventAI: the events (timers, health / mana, aggro, death, evade, kill, spell hit, range, line of sight,
//     spawned, target health / casting / aura, friends hurt / missing a buff, reached home ...) with phases, chances,
//     repeat timers and flags, and their actions run as script commands (talk, emote, cast, flee, phase, summon,
//     despawn, flags, melee / chase, call for help, auras, invincibility, stand state, faction, generic scripts ...)
//   - movement: random wander (wander_distance), waypoints (creature_movement / _template with their waits),
//     formations (creature_groups), creature_addon (stand state, emote, mount, auras), template auras
#include <chrono>
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kCastingDelay = 1200;      // CREATURE_CASTING_DELAY
constexpr uint32_t kEventUpdate = 500;        // EVENT_UPDATE_TIME
constexpr float kAssistRadius = 10.0f;        // CreatureFamilyAssistanceRadius
constexpr uint32_t kAssistDelay = 1500;       // CreatureFamilyAssistanceDelay
constexpr float kFleeAssistRadius = 30.0f;    // CreatureFamilyFleeAssistanceRadius
constexpr uint32_t kFleeDelay = 7000;         // CreatureFamilyFleeDelay
constexpr float kThreatRadius = 50.0f;        // ThreatRadius
constexpr float kZAttackRange = 3.0f;         // CREATURE_Z_ATTACK_RANGE
constexpr int kMaxLevelDiffAggro = 25;        // MAX_LEVEL_DIFF_FOR_AGGRO_RANGE
constexpr uint32_t kFleeText = 1150;          // CREATURE_FLEE_TEXT
// castFlags (ScriptCommands.h CastFlags)
enum : uint32_t {
    CF_INTERRUPT_PREVIOUS = 0x001, CF_TRIGGERED = 0x002, CF_FORCE_CAST = 0x004, CF_MAIN_RANGED_SPELL = 0x008,
    CF_TARGET_UNREACHABLE = 0x010, CF_AURA_NOT_PRESENT = 0x020, CF_ONLY_IN_MELEE = 0x040, CF_NOT_IN_MELEE = 0x080,
    CF_TARGET_CASTING = 0x100,
};
// flags_extra
enum : uint32_t { EX_NO_LEASH_EVADE = 0x1, EX_NO_AGGRO = 0x2, EX_NO_UNREACHABLE_EVADE = 0x8, EX_ALWAYS_RUN = 0x40, EX_NO_ASSIST = 0x10000, EX_NO_TARGET = 0x20000 };
// event types
enum : uint8_t {
    EV_TIMER_IN_COMBAT = 0, EV_TIMER_OOC = 1, EV_HP = 2, EV_MANA = 3, EV_AGGRO = 4, EV_KILL = 5, EV_DEATH = 6, EV_EVADE = 7,
    EV_HIT_BY_SPELL = 8, EV_RANGE = 9, EV_OOC_LOS = 10, EV_SPAWNED = 11, EV_TARGET_HP = 12, EV_TARGET_CASTING = 13,
    EV_FRIENDLY_HP = 14, EV_FRIENDLY_IS_CC = 15, EV_FRIENDLY_MISSING_BUFF = 16, EV_SUMMONED_UNIT = 17, EV_TARGET_MANA = 18,
    EV_QUEST_ACCEPT = 19, EV_QUEST_COMPLETE = 20, EV_REACHED_HOME = 21, EV_RECEIVE_EMOTE = 22, EV_AURA = 23, EV_TARGET_AURA = 24, EV_SUMMONED_JUST_DIED = 25,
    EV_MISSING_AURA = 27, EV_TARGET_MISSING_AURA = 28, EV_MOVEMENT_INFORM = 29, EV_LEAVE_COMBAT = 30, EV_SCRIPT = 31,
    EV_GROUP_MEMBER_DIED = 32, EV_VICTIM_ROOTED = 33, EV_HIT_BY_AURA = 34, EV_SPELL_HIT_TARGET = 36,
    EV_SUMMONED_JUST_DESPAWN = 26, EV_STEALTH_ALERT = 35,
};
enum : uint8_t { EFLAG_REPEATABLE = 0x01, EFLAG_RANDOM_ACTION = 0x02, EFLAG_NOT_CASTING = 0x04, EFLAG_CHECK_RESULT = 0x08 };
enum : uint32_t {
    SF_SWAP_INITIAL = 0x01, SF_SWAP_FINAL = 0x02, SF_TARGET_SELF = 0x04, SF_ABORT_ON_FAILURE = 0x08, SF_SKIP_MISSING = 0x10,
};
// 1.12 unit fields the scripts write (offline_server.cpp sends them)
constexpr uint32_t kFieldVirtualDisplay = 37, kFieldVirtualInfo = 40;   // UNIT_VIRTUAL_ITEM_SLOT_DISPLAY (3), UNIT_VIRTUAL_ITEM_INFO (6)
constexpr uint32_t kFieldUnitFlags = 46, kFieldBytes1 = 138, kFieldNpcFlags = 147, kFieldEmoteState = 148,
                   kFieldFaction = 35, kFieldDisplay = 131, kFieldMount = 133, kFieldBytes2 = 164;   // UNIT_FIELD_BYTES_2 (sheath byte 0)

float dist2(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
float dist3e(const Entity& a, const Entity& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}
uint32_t randRange(Rng& r, uint32_t lo, uint32_t hi) { return hi > lo ? lo + r.below(hi - lo + 1) : lo; }
}  // namespace

// ---------------------------------------------------------------- factions
bool World::factionFriendly(uint32_t a, uint32_t b) const {
    if (a == b) return true;
    const FactionTpl* fa = data_ ? data_->factionTpl(a) : nullptr;
    const FactionTpl* fb = data_ ? data_->factionTpl(b) : nullptr;
    if (!fa || !fb) return false;
    if (fb->faction) {   // (the client's FactionTemplate::friendlyTo)
        for (uint32_t e : fa->enemies) if (e && e == fb->faction) return false;
        for (uint32_t f : fa->friends) if (f && f == fb->faction) return true;
    }
    return (fa->friendlyMask & fb->ourMask) || (fa->ourMask & fb->friendlyMask);
}

bool World::isEnemyOf(const Entity& caster, const Entity& o) const {
    if (!o.used || !o.alive() || &o == &caster) return false;
    if (!(o.objType == 3 || o.self || o.bot)) return false;
    return canAttack(caster, o);
}

bool World::isFriendOf(const Entity& caster0, const Entity& o) const {
    if (!o.used || !o.alive()) return false;
    const Entity& caster = sideOf(caster0);   // (a totem's party: its owner's)
    if (caster.self || caster.bot) return o.self || o.bot || (o.petOwner && (sideOf(o).self || sideOf(o).bot));
    if (o.objType != 3) return false;
    if (&o == &caster) return true;
    return !canAttack(caster, o) && factionFriendly(caster.faction, o.faction);
}

// Unit::IsFriendlyTo: GetReactionTo >= REP_FRIENDLY (vMaNGOS WorldObject::GetReactionTo). Self and
// the charmer/owner's side are friendly, a duel opponent is hostile, the group is friendly; a
// reputation faction is friendly to a player caster unless at war, while a creature caster reads
// the player's standing (friendly only at Friendly or better, at-war capped at neutral); otherwise
// the faction templates decide, either direction (GetFactionReactionTo). Neutral is not friendly:
// a neutral creature's stun diminishes, and so does one on a neutral target.
bool World::isFriendlyTo(const Entity& caster, const Entity& o) const {
    if (caster.guid == o.guid) return true;
    const Entity& a = sideOf(caster);
    const Entity& b = sideOf(o);
    if (&a == &b || a.guid == b.guid) return true;
    if (duelActive_ && duelPair(caster, o)) return false;
    const bool partyA = a.self || a.bot, partyB = b.self || b.bot;
    if (partyA && partyB) return turned(a) == turned(b);   // the group (a mind-controlled companion is not)
    if (partyA && b.objType == 3) {
        if (repReaction(b) >= 0) return !repAtWar(b);      // a reputation faction, not at war: friendly
    } else if (partyB && a.objType == 3) {
        const int r = repReaction(a);
        if (r >= 0) return r >= 4;                         // REP_FRIENDLY
    }
    return factionFriendly(a.faction, b.faction) || factionFriendly(b.faction, a.faction);
}

// remainders 12 (N8): the friendly searches' two upstream predicates. FindFriendlyUnitMissingBuff
// and FindFriendlyUnitCC only require !IsHostileTo, so a neutral ally (and a neutral-to-the-caster
// player) counts; SelectRandomFriendlyTarget / FindLowestHpFriendlyUnit require IsFriendlyTo.
// Before this both went through isFriendOf, which demands faction-friendliness and never picks
// the player or a companion for a creature caster.
bool World::isNotHostileTo(const Entity& src, const Entity& o) const {
    if (!o.used || !o.alive()) return false;
    if (!(o.objType == 3 || o.self || o.bot)) return false;
    if (&o == &src) return true;
    return !hostileTowards(src, o);
}

bool World::friendlySearchCandidate(const Entity& src, const Entity& o) const {
    if (isFriendOf(src, o)) return true;
    if (!(o.self || o.bot) || !o.used || !o.alive()) return false;   // creatures: isFriendOf already decided
    if (hostileTowards(src, o)) return false;
    const int r = src.objType == 3 ? repReaction(src) : -1;           // a reputation faction: friendly rank or better
    if (r >= 0) return r >= 4;                                        // REP_FRIENDLY
    return factionFriendly(src.faction, o.faction);
}

bool World::hasAuraFrom(const Entity& e, uint32_t spell) const {
    const UnitSpellState* st = spellStateIf(e);
    if (!st) return false;
    for (int i = 0; i < st->auraCount; ++i)
        if (st->auras[i].spell == spell) return true;
    return false;
}

// Creature::GetAttackDistance: detection_range, minus the level difference (capped at 25 under), at least 5 yd
float World::attackDistance(const Entity& c, const Entity& t) const {
    if (c.hidden) return 0.0f;   // batch I: an invisible trigger never aggroes
    const CreatureAIInfo* ai = data_ ? data_->creatureAIInfo(c.entry) : nullptr;
    const float detection = ai ? ai->detection : 20.0f;
    // A scripted aggro radius of its own (the Blackrock Spire stadium's spectators, 1 yd) replaces the
    // template's detection range outright - no level-difference widening. This path is the one the AI
    // tick actually takes; the override used to be read only by the no-AI-data fallback in
    // selectCreatureTarget, so the spectators aggroed from full detection range.
    const bool overridden = c.aggroOverride > 0.0f;
    if (!overridden && detection < 1) return 0.0f;
    const Entity* lvlOf = &t;   // (a pet or charmed unit: its owner's level)
    if (t.petOwner) if (const Entity* o = entity(t.petOwner)) lvlOf = o;
    int diff = (int)lvlOf->level - (int)c.level;
    if (diff < -kMaxLevelDiffAggro) diff = -kMaxLevelDiffAggro;
    float d = overridden ? c.aggroOverride : detection - (float)diff;
    // SPELL_AURA_MOD_DETECT_RANGE (91) on the creature while its level is within the spell's MaxTargetLevel (Soothe Animal),
    // SPELL_AURA_MOD_DETECTED_RANGE (152) on the target (92 is PREVENTS_FLEEING: Curse of Recklessness must not widen aggro)
    if (const UnitSpellState* st = spellStateIf(c))
        for (int i = 0; i < st->auraCount; ++i)
            for (int k = 0; k < 3; ++k)
                if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == 91)
                    if (const SpellInfo* si = data_ ? data_->spellInfo(st->auras[i].spell) : nullptr; si && si->maxTargetLevel >= c.level)
                        d += (float)st->auras[i].amount[k];
    d += auraTypeSum(t, 152);
    if (overridden) return std::max(d, 0.0f);   // (soothe can still shrink it; no 5 yd floor under a scripted radius)
    const float minD = std::min(detection, 5.0f);
    return std::max(d, minD);
}

// ---------------------------------------------------------------- the brain
bool World::brainHasSpellForTest(Entity& e, uint32_t s, uint32_t nowMs) {
    for (const Brain::Spell& sp : brain(e, nowMs).spells) if (sp.e && sp.e->spell == s) return true;
    return false;
}

World::Brain& World::brain(Entity& e, uint32_t nowMs) {
    Brain& b = brains_[e.guid];
    if (b.init) return b;
    b.init = true;
    b.lastTick = nowMs;
    const CreatureAIInfo* ai = data_ ? data_->creatureAIInfo(e.entry) : nullptr;
    if (ai && ai->spellList) {   // CreatureAISpellsEntry: the first cast after urand(delayInitialMin, delayInitialMax)
        auto it = data_->spellLists.find(ai->spellList);
        if (it != data_->spellLists.end())
            for (const AISpellEntry& s : it->second) b.spells.push_back({&s, randRange(rng_, s.initMin, s.initMax)});
    }
    if (ai && (ai->aiName == 1 || ai->aiName == 5)) {   // EventAI
        auto it = data_->eventAI.find(e.entry);
        if (it != data_->eventAI.end())
            for (const EventAIEvent& ev : it->second) {
                Brain::Holder h;
                h.ev = &ev;
                if (ev.type == EV_TIMER_OOC) h.time = randRange(rng_, (uint32_t)std::max(0, ev.p[0]), (uint32_t)std::max(0, ev.p[1]));
                b.events.push_back(h);
            }
    }
    // the spawn's waypoints / the template's, creature_addon, the template's auras
    const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
    const SpawnExtra* sx = (!e.summoned && idx >= 1 && idx <= data_->spawnExtra.size()) ? &data_->spawnExtra[idx - 1] : nullptr;
    const uint8_t moveType = sx ? sx->moveType : (ai ? ai->movementType : 0);
    if (moveType == 2 || moveType == 3) {   // (3: CYCLIC_MOTION_TYPE, a waypoint path that loops)
        auto wg = sx ? data_->waypointsByGuid.find(sx->guid) : data_->waypointsByGuid.end();
        if (wg != data_->waypointsByGuid.end() && !wg->second.empty()) b.path = &wg->second;
        else if (auto we = data_->waypointsByEntry.find(e.entry); we != data_->waypointsByEntry.end() && !we->second.empty()) b.path = &we->second;
    }
    std::vector<uint32_t> auras = ai ? ai->auras : std::vector<uint32_t>();
    if (sx) {
        auto ad = data_->addons.find(sx->guid);
        if (ad != data_->addons.end()) {
            e.standState = ad->second.stand;
            e.emoteState = ad->second.emote;
            e.mountDisplay = ad->second.mount;
            e.sheathState = ad->second.sheath < 3 ? ad->second.sheath : 1;   // LoadCreatureAddon: SetSheath(sheath_state)
            auras.insert(auras.end(), ad->second.auras.begin(), ad->second.auras.end());
        }
    }
    if (ai && !e.tmplFlags) e.unitFlags = ai->unitFlags & ~0x00080000u;   // (not "in combat" from the template)
    e.tmplFlags = true;
    // the static flags (Creature::SetDefaultValuesFromStaticFlags and the spawn's): UNKILLABLE - 1 HP at the least; SESSILE -
    // it does not move; NO_MELEE; IGNORE_COMBAT - passive; CAN_SWIM - UNIT_FLAG_USE_SWIM_ANIMATION
    // (ToggleUnitFlagsFromStaticFlags; without it the client walks the unit on the sea floor). The pack's
    // CSTF carries static_flags1 already, so this needs no new data. Set-only, and only the swim bit:
    // upstream toggles IMMUNE_TO_PC/NPC and NOT_SELECTABLE at creation too, but brain init here is lazy -
    // re-deriving those after a script has cleared them (Jammal'an's shield, the Shade of Eranikus waking)
    // would put the immunity back. No script toggles the swim bit.
    if (data_ && data_->staticFlags.count(e.entry)) {
        const uint32_t sf1 = data_->staticFlags1(e.entry);
        if (sf1 & 0x8u) b.invincibleHp = 1;
        if (sf1 & 0x100u) b.combatMovement = false;
        if (sf1 & 0x100000u) b.meleeAttack = false;
        if (sf1 & 0x2000000u) e.reactState = 0;
        if (sf1 & 0x10000000u) e.unitFlags |= 0x8000u;
    }
    // (the client got the create block before this: the fields follow)
    if (e.unitFlags) emit(SimEvent::UnitField, e.guid, 0, kFieldUnitFlags, (int32_t)e.unitFlags, 0, 0);
    if (e.standState) emit(SimEvent::UnitField, e.guid, 0, kFieldBytes1, e.standState, 0, 0);
    if (e.emoteState) emit(SimEvent::UnitField, e.guid, 0, kFieldEmoteState, (int32_t)e.emoteState, 0, 0);
    if (e.mountDisplay) emit(SimEvent::UnitField, e.guid, 0, kFieldMount, (int32_t)e.mountDisplay, 0, 0);
    emit(SimEvent::UnitField, e.guid, 0, kFieldBytes2, e.sheathState, 0, 0);   // (also sheath 0: the create block said melee)
    for (uint32_t a : auras)
        if (data_->spellInfo(a)) castSpell(e, a, e.guid, nullptr, nowMs, true, 0);
    // N6: the respawn point (GetRespawnCoord) is the spawn position - waypoint arrivals move
    // homeX to the last node for the evade return, but CallForHelp and random centres read this
    if (sx && idx >= 1 && idx <= data_->spawns.size()) {
        const Spawn& sp = data_->spawns[idx - 1];
        b.respawnX = sp.x; b.respawnY = sp.y; b.respawnZ = sp.z;
    } else { b.respawnX = e.homeX; b.respawnY = e.homeY; b.respawnZ = e.homeZ; }
    b.respawnSet = true;
    b.nextIdleMove = nowMs + 1000;   // parity audit N7: RandomMovementGenerator initial timer is 1 s
    b.wanderSteps = (int)((e.guid >> 8) % 9);   // (from the guid, not the shared RNG stream)
    aiEventsOf(e, b, EV_SPAWNED, nullptr, nowMs);
    return b;
}

// N7: the current (command 20) generator expires and the default underneath resumes, with its
// waypoint state as it was left. A clear-flag current generator is the stack bottom: it stays.
void World::expireCurrentMove(Brain& b) {
    if (b.curMove < 0 || b.curIsDefault || b.escortQuest) return;
    if (b.curMove == 2) {
        b.path = b.savedPath; b.wp = b.savedWp; b.wpWaitUntil = b.savedWpWaitUntil; b.pathOnce = b.savedPathOnce;
        b.savedPath = nullptr;
    }
    b.curMove = -1;
}

// N6: assistance helpers share the caller's leash-extension timer (AssistDelayEvent sets the
// assistant's shared_ptr to the owner's; MemberAssist likewise) - attacking one keeps the rest
// from evading. The chain resolves to the root brain; CombatStop (evade) clears the share.
uint32_t World::leashExtOf(Brain& b) {
    Brain* root = &b;
    for (int hops = 0; root->leashShareGuid && hops < 8; ++hops) {
        auto it = brains_.find(root->leashShareGuid);
        if (it == brains_.end() || &it->second == root) break;
        root = &it->second;
    }
    return root->leashExtMs;
}
void World::touchLeash(Brain& b, uint32_t nowMs) {
    Brain* root = &b;
    for (int hops = 0; root->leashShareGuid && hops < 8; ++hops) {
        auto it = brains_.find(root->leashShareGuid);
        if (it == brains_.end() || &it->second == root) break;
        root = &it->second;
    }
    if (nowMs > root->leashExtMs) root->leashExtMs = nowMs;
}

// N6: Creature::SetInCombatWithZone - dungeon only; the initial pulse attacks the nearest
// hostile group member and puts the whole group (and their pets) on the threat list, the
// 3 s re-pulse (Creature::Update) adds whoever is not in combat yet. Command 49 and the
// FORCE_RAID_COMBAT static flag set it; before, command 49 pulsed once and never again.
void World::zoneCombatPulse(Entity& e, bool initial) {
    if (!inst_.map || !e.alive()) return;
    Brain& b = brain(e, now_);
    if (initial && !b.combatWithZone && !e.victim) {
        Entity* nearest = nullptr;
        float best = 100.0f;   // MAX_VISIBILITY_DISTANCE
        auto consider = [&](Entity* m) {
            if (!m || !m->alive() || !canAttack(e, *m)) return;
            const float d = dist3e(e, *m);
            if (d < best) { best = d; nearest = m; }
        };
        consider(player_);
        for (Entity* bot : bots_) consider(bot);
        if (nearest) { e.victim = e.target = nearest->guid; addThreat(e, nearest->guid, 1); }
    }
    b.combatWithZone = true;
    auto addMember = [&](Entity* m) {
        if (!m || !m->alive() || !canAttack(e, *m)) return;
        if (!initial && inCombatWith(*m)) return;   // the re-pulse skips those already in combat
        bool in = false;
        for (int i = 0; i < e.threatCount; ++i) in = in || e.threat[i].who == m->guid;
        if (!in) addThreat(e, m->guid, 1);
    };
    addMember(player_);
    for (Entity* bot : bots_) addMember(bot);
    for (Entity& o : pool_)
        if (o.used && o.petOwner && o.alive())
            if (Entity* owner = entity(o.petOwner); owner && (owner->self || owner->bot)) addMember(&o);
}

void World::receiveEmote(Entity& who, uint32_t textEmote, uint64_t target, uint32_t nowMs) {
    Entity* c = target ? entity(target) : nullptr;
    if (!c || c->objType != 3 || !c->alive() || !textEmote) return;
    // (Kalimdor audit: npc_shenthul - the Shattered Salute is a /salute to Shenthul)
    if (c->entry == 3401 && textEmote == 78 && questInLog(2460) && !questComplete(2460)) questEventHappens(2460);
    if (c->entry == 620) chickenEmote(*c, who, textEmote, nowMs);
    ghostEmote(*c, who, textEmote, nowMs);
    heardEmote_ = textEmote;
    aiEventsOf(*c, brain(*c, nowMs), EV_RECEIVE_EMOTE, &who, nowMs);
    heardEmote_ = 0;
}

// vMaNGOS npc_chicken_cluck (quest 3861 CLUCK!): the chicken is a quest giver only after a /chicken (one time in 30, while the
// quest was never taken) or, with the quest complete in the log, a /cheer; it turns friendly (faction 35) for that time and goes back
// to faction 31 with no quest-giver flag 20 s later (Reset), on respawn too (spawnCreature clears the flag).
void World::chickenEmote(Entity& c, Entity& who, uint32_t textEmote, uint32_t nowMs) {
    if (!who.self) return;
    constexpr uint32_t kQuestCluck = 3861, kTextChicken = 22, kTextCheer = 21;
    bool open = false;
    int32_t text = 0;
    if (textEmote == kTextChicken && rng_.below(30) == 0 && !questInLog(kQuestCluck) && !questDone(kQuestCluck)) { open = true; text = 4714; }
    if (textEmote == kTextCheer && questInLog(kQuestCluck) && questComplete(kQuestCluck)) { open = true; text = 5170; }
    if (!open) return;
    c.npcFlags |= 0x2u;
    c.faction = 35;
    emit(SimEvent::UnitField, c.guid, 0, kFieldNpcFlags, (int32_t)c.npcFlags, 0, 0);
    emit(SimEvent::UnitField, c.guid, 0, kFieldFaction, (int32_t)c.faction, 0, 0);
    chickenResetAt_[c.guid] = nowMs + 20000;
    aiSay(c, text, -1, &who);
}

void World::tickChicken(Entity& c, uint32_t nowMs) {
    auto it = chickenResetAt_.find(c.guid);
    if (it == chickenResetAt_.end() || nowMs < it->second) return;
    chickenResetAt_.erase(it);
    c.npcFlags &= ~0x2u;
    c.faction = 31;
    emit(SimEvent::UnitField, c.guid, 0, kFieldNpcFlags, (int32_t)c.npcFlags, 0, 0);
    emit(SimEvent::UnitField, c.guid, 0, kFieldFaction, (int32_t)c.faction, 0, 0);
}

// ---------------------------------------------------------------- creature weapons
// vMaNGOS Creature::LoadEquipment / SetVirtualItem: one choice of the equipment template by its probability, each slot's
// display and item info into UNIT_VIRTUAL_ITEM_SLOT_DISPLAY / UNIT_VIRTUAL_ITEM_INFO (the client draws the weapons from them).
void World::loadEquipment(Entity& e, uint32_t equipmentId) {
    for (int k = 0; k < 3; ++k) { e.virtDisplay[k] = 0; e.virtInfo[k][0] = e.virtInfo[k][1] = 0; }
    if (!data_ || !equipmentId) return;
    auto it = data_->equipTemplates.find(equipmentId);
    if (it == data_->equipTemplates.end() || it->second.empty()) return;
    uint32_t total = 0;
    for (const WorldData::EquipChoice& c : it->second) total += c.probability;
    if (!total) return;
    const uint32_t roll = it->second.size() > 1 ? rng_.below(total) : 0;   // (one choice: no roll, the world's random stream stays as it was)
    uint32_t sum = 0;
    for (const WorldData::EquipChoice& c : it->second) {
        if (!c.probability) continue;
        sum += c.probability;
        if (roll < sum) {
            for (int k = 0; k < 3; ++k) { e.virtDisplay[k] = c.slot[k].display; e.virtInfo[k][0] = c.slot[k].info0; e.virtInfo[k][1] = c.slot[k].info1; }
            return;
        }
    }
}

// Creature::LoadDefaultEquipment: the spawn's creature_addon equipment (index: its place in the spawn list; summons have none),
// else the template's
void World::loadDefaultEquipment(Entity& e, int index) {
    if (!data_) return;
    const auto ce = data_->creatureEquipment.find(e.entry);
    uint32_t eq = ce != data_->creatureEquipment.end() ? ce->second : 0;
    if (index >= 0 && (uint32_t)index < 0x800000u && (size_t)index < data_->spawnExtra.size())
        if (auto se = data_->spawnEquipment.find(data_->spawnExtra[(size_t)index].guid); se != data_->spawnEquipment.end()) eq = (uint32_t)std::max(0, se->second);
    loadEquipment(e, eq);
}

// ---------------------------------------------------------------- creature groups
Entity* World::spawnEntity(uint32_t spawnGuid) {
    auto it = data_ ? data_->spawnByGuid.find(spawnGuid) : decltype(data_->spawnByGuid.end()){};
    if (!data_ || it == data_->spawnByGuid.end()) return nullptr;
    for (Entity& l : pool_)
        if (l.used && l.objType == 3 && !l.summoned && (uint32_t)(l.guid & 0xFFFFFF) == it->second + 1) return &l;
    return nullptr;
}

static uint32_t spawnGuidOf(const WorldData& d, const Entity& e) {
    const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
    return (!e.summoned && e.objType == 3 && idx >= 1 && idx <= d.spawnExtra.size()) ? d.spawnExtra[idx - 1].guid : 0;
}

uint64_t World::groupLeaderOf(const Entity& e, GroupLink* link) {
    if (!data_) return 0;
    // N7: leader succession (CreatureGroup::OnMemberDied / OnRespawn): while the original
    // leader is dead a temporary leader leads; on its respawn the group reverts to it and
    // the temporary leader goes back to following (its borrowed patrol default is dropped).
    auto resolveLeader = [&](uint64_t original) -> uint64_t {
        auto t = groupTempLeader_.find(original);
        if (t == groupTempLeader_.end()) return original;
        Entity* orig = entity(original);
        if (orig && orig->alive()) {
            if (auto tb = brains_.find(t->second); tb != brains_.end() && tb->second.defaultMove == 2) {
                tb->second.path = nullptr; tb->second.pathOnce = false; tb->second.defaultMove = -1; tb->second.curMove = -1;
            }
            groupTempLeader_.erase(t);
            return original;
        }
        Entity* temp = entity(t->second);
        return temp && temp->alive() ? t->second : original;
    };
    if (auto j = groupJoined_.find(e.guid); j != groupJoined_.end()) {
        if (link) *link = j->second;
        const uint64_t leader = resolveLeader(j->second.leader);
        if (link) link->leader = leader;
        return leader;
    }
    for (const auto& kv : groupJoined_) if (kv.second.leader == e.guid) return resolveLeader(e.guid);   // a script made it a leader
    if (groupLeft_.count(e.guid)) return 0;
    const uint32_t sg = spawnGuidOf(*data_, e);
    if (!sg) return 0;
    auto gm = data_->groups.find(sg);
    // a formation's leader often has no creature_groups row of its own (only its members point
    // at it): it still leads, so LEAVE_CREATURE_GROUP from it disbands and its death hands the
    // patrol over (before, groupLeaderOf(leader) was 0 and both silently did nothing)
    if (gm == data_->groups.end()) return data_->groupLeaders.count(sg) ? resolveLeader(e.guid) : 0;
    if (gm->second.leader == sg) return resolveLeader(e.guid);
    Entity* l = spawnEntity(gm->second.leader);
    if (!l || groupLeft_.count(l->guid)) return 0;   // (no leader here, or it left: the group is gone)
    const uint64_t leader = resolveLeader(l->guid);
    if (link) { link->leader = leader; link->dist = gm->second.dist; link->angle = gm->second.angle; link->flags = gm->second.flags; }
    return leader;
}

std::vector<Entity*> World::groupMembersOf(const Entity& e) {
    std::vector<Entity*> out;
    const uint64_t leader = groupLeaderOf(e);
    if (!leader) return out;
    for (Entity& o : pool_)
        if (o.used && o.objType == 3 && (o.guid == leader || groupLeaderOf(o) == leader)) out.push_back(&o);
    return out;
}

// vMaNGOS Creature::JoinCreatureGroup: a creature already in a group stays where it is; the leader's group, made if it has none
void World::joinCreatureGroup(Entity& e, Entity& leader, float dist, float angle, uint32_t options) {
    if (&e == &leader || e.objType != 3 || leader.objType != 3) return;
    if (groupLeaderOf(e)) return;
    uint64_t lg = groupLeaderOf(leader);
    for (const auto& kv : groupTempLeader_) if (kv.second == lg) lg = kv.first;   // N7: join the group, not its temporary leader
    GroupLink l; l.leader = lg ? lg : leader.guid; l.dist = dist; l.angle = angle * 180.0f / 3.14159265f; l.flags = options;
    groupJoined_[e.guid] = l;
}

// Creature::LeaveCreatureGroup: the group's original leader disbands it; anyone else just leaves
void World::leaveCreatureGroup(Entity& e) {
    const uint64_t leader = groupLeaderOf(e);
    if (!leader) return;
    for (auto it = groupTempLeader_.begin(); it != groupTempLeader_.end(); ++it)
        if (it->second == e.guid) {   // RemoveTemporaryLeader: leadership reverts, the group stays
            groupTempLeader_.erase(it);
            groupJoined_.erase(e.guid);
            groupLeft_.insert(e.guid);
            return;
        }
    if (leader == e.guid) {
        for (Entity* m : groupMembersOf(e)) { groupJoined_.erase(m->guid); if (m != &e) groupLeft_.insert(m->guid); }
        groupLeft_.insert(e.guid);
    } else {
        groupJoined_.erase(e.guid);
        groupLeft_.insert(e.guid);
    }
}

// ---------------------------------------------------------------- stealth (vMaNGOS Unit::CanDetectStealthOf, CallAIMoveLOS,
// CreatureAI::CanTriggerAlert / TriggerAlertDirect, CreatureEventAI::OnMoveInStealth)
bool World::canDetectStealth(const Entity& det, const Entity& tgt, bool* alert, uint32_t nowMs) const {
    if (alert) *alert = false;
    // stunned detects nothing; the alert distraction borrows stunnedUntilMs but is not a stun, and only while it lasts
    // (distractMs is cleared by damage, not by expiry, so it must be compared against nowMs)
    if (det.stunnedUntilMs > nowMs && det.distractMs <= nowMs) return false;
    const float dx = tgt.x - det.x, dy = tgt.y - det.y, dz = tgt.z - det.z;
    // remainders 24 (F11): centre to centre, 3D - IsVisibleForOrDetect passes
    // GetDistance3dToCenter (SizeFactor::None), so neither side's bounding radius or
    // combat reach shortens it; a huge creature detects a stealthed player no sooner
    // than a small one at the same centre distance (sniffed: collision under 1.5 yd
    // "combat reach or bounding radius do not matter")
    const float distance = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (distance < 1.5f) return true;   // collision
    if (distance > 30.0f) return false;   // MaxCreaturesStealthDetectRange / MaxPlayersStealthDetectRange
    const bool detPlayer = det.self || det.bot, tgtPlayer = tgt.self || tgt.bot;
    // SpellCaster::GetLevelForTarget: a world boss (rank 3) counts as the other side's level + 3, either way round
    const int detLevel = (!detPlayer && det.rank == 3) ? (int)tgt.level + 3 : (int)det.level;
    const int tgtLevel = (!tgtPlayer && tgt.rank == 3) ? (int)det.level + 3 : (int)tgt.level;
    float visible = detPlayer ? (tgtPlayer ? 9.0f : 21.0f) : 5.0f / 6.0f, yardsPerLevel = detPlayer ? 1.5f : 5.0f / 6.0f;
    // a player's stealth is its MOD_STEALTH; a creature's is its level x 5 (both + MOD_STEALTH_LEVEL)
    const int32_t stealthSkill = (tgtPlayer ? (int32_t)auraTypeSum(tgt, 16) : (int32_t)tgtLevel * 5) + (int32_t)auraTypeSum(tgt, 154);
    int32_t detectSkill = (int32_t)detLevel * 5;
    if (const UnitSpellState* ds = spellStateIf(det))   // MOD_STEALTH_DETECT, misc 0
        for (int i = 0; i < ds->auraCount; ++i)
            for (int k = 0; k < 3; ++k)
                if ((ds->auras[i].effMask & (1 << k)) && ds->auras[i].type[k] == 17 && ds->auras[i].misc[k] == 0) detectSkill += ds->auras[i].amount[k];
    if (detLevel - tgtLevel > 3) yardsPerLevel *= 2;
    visible += (float)(detectSkill - stealthSkill) * yardsPerLevel / 5.0f;
    visible = std::min(30.0f, std::max(0.0f, visible));
    float da = std::atan2(dy, dx) - det.o;   // HasInArc (the front half)
    while (da > 3.14159265f) da -= 6.2831853f;
    while (da < -3.14159265f) da += 6.2831853f;
    if (std::fabs(da) > 1.5707963f) visible -= 9.0f;
    if (alert) *alert = distance <= visible + 5.0f && distance > visible;
    return distance <= visible;
}

// Unit::IsVisibleForOrDetect for a creature looking at a party member: Hunter's Mark (MOD_STALKED by this detector)
// shows the target outright; invisibility (MOD_INVISIBILITY by type/level) hides it unless the detector can detect
// that type (MOD_INVISIBILITY_DETECTION, the same invisibility type, or a world boss); stealth hides it unless
// CanDetectStealthOf passes; and either way line of sight is required at the end.
bool World::stealthHidden(Entity& det, Entity& tgt, uint32_t nowMs) {
    if (!(tgt.self || tgt.bot)) return false;
    const UnitSpellState* ts = spellStateIf(tgt);
    if (!ts) return false;
    int32_t inv[32] = {}, detInv[32] = {};
    uint32_t invMask = 0, detMask = 0;
    for (int i = 0; i < ts->auraCount; ++i)
        for (int k = 0; k < 3; ++k) {
            if (!(ts->auras[i].effMask & (1 << k))) continue;
            if (ts->auras[i].type[k] == 68 && ts->auras[i].caster == det.guid) return false;   // stalked by this detector
            if (ts->auras[i].type[k] == 18 && (uint32_t)ts->auras[i].misc[k] < 32) {
                invMask |= 1u << ts->auras[i].misc[k];
                inv[ts->auras[i].misc[k]] = std::max(inv[ts->auras[i].misc[k]], ts->auras[i].amount[k]);
            }
        }
    if (invMask) {
        if (det.objType == 3 && det.rank == 3) invMask = 0;   // a world boss detects every invisibility
        else {
            if (const UnitSpellState* ds = spellStateIf(det))
                for (int i = 0; i < ds->auraCount; ++i)
                    for (int k = 0; k < 3; ++k) {
                        if (!(ds->auras[i].effMask & (1 << k)) || (uint32_t)ds->auras[i].misc[k] >= 32) continue;
                        if (ds->auras[i].type[k] == 18) detMask |= 1u << ds->auras[i].misc[k];   // same invisibility type: seen
                        if (ds->auras[i].type[k] == 19)
                            detInv[ds->auras[i].misc[k]] = std::max(detInv[ds->auras[i].misc[k]], ds->auras[i].amount[k]);
                    }
            for (int t = 0; t < 32; ++t)
                if ((invMask & (1u << t)) && ((detMask & (1u << t)) || inv[t] <= detInv[t])) invMask &= ~(1u << t);
        }
        if (invMask) return true;   // undetected invisibility: no alert, no aggro, whatever the stealth state
    }
    if (!ts->stealthed) return false;
    bool alert = false;
    if (canDetectStealth(det, tgt, &alert, nowMs)) return !lineOfSight(det, tgt);
    // CreatureAI::CanTriggerAlert: not in combat, no UNIT_STATE_NO_FREE_MOVE (root / stun / confused / fleeing),
    // not civilian or passive, a valid attack target, 10 s between alerts, line of sight
    const UnitSpellState* ds = spellStateIf(det);
    auto dbi = brains_.find(det.guid);
    const bool detBusy = det.victim || (dbi != brains_.end() && (dbi->second.inCombat || dbi->second.fleeUntilMs > nowMs)) ||
                         (ds && (ds->rooted || ds->confused || ds->feared));
    if (alert && det.objType == 3 && det.alive() && !detBusy && det.reactState != 0 && (!det.lastAlertMs || nowMs - det.lastAlertMs >= 10000) &&
        hostileTowards(det, tgt) && lineOfSight(det, tgt)) {
        const CreatureAIInfo* ai = data_ ? data_->creatureAIInfo(det.entry) : nullptr;
        if (!(ai && ai->civilian) && !(det.stunnedUntilMs > nowMs && det.distractMs <= nowMs)) {
            det.lastAlertMs = nowMs;
            emit(SimEvent::AiReaction, det.guid, 0, 0, 0);   // AI_REACTION_ALERT
            det.moving = false;   // faces the stealthed unit and is distracted for 5 s
            det.o = std::atan2(tgt.y - det.y, tgt.x - det.x);
            det.stunnedUntilMs = det.distractMs = nowMs + 5000;
            if (data_ && data_->hasCreatureAI)
                if (auto bi = brains_.find(det.guid); bi != brains_.end())
                    for (Brain::Holder& h : bi->second.events)
                        if (h.ev->type == EV_STEALTH_ALERT) aiProcessEvent(det, bi->second, h, &tgt, nowMs);
        }
    }
    return true;
}

void World::setVirtualItem(Entity& e, int slot, uint32_t item) {
    if (slot < 0 || slot > 2) return;
    e.virtDisplay[slot] = 0; e.virtInfo[slot][0] = e.virtInfo[slot][1] = 0;
    if (!item || !data_) return;
    if (auto it = data_->equipItems.find(item); it != data_->equipItems.end()) {
        e.virtDisplay[slot] = it->second.display; e.virtInfo[slot][0] = it->second.info0; e.virtInfo[slot][1] = it->second.info1;
    } else if (const ItemTemplate* t = data_->item(item)) {   // (an item of the pack: no material / sheath there)
        e.virtDisplay[slot] = t->displayId;
        e.virtInfo[slot][0] = (t->cls & 0xFF) | (t->subclass & 0xFF) << 8 | (t->inventoryType & 0xFF) << 24;
    }
}

void World::sendVirtualItems(Entity& e) {
    for (int k = 0; k < 3; ++k) {
        emit(SimEvent::UnitField, e.guid, 0, kFieldVirtualDisplay + (uint32_t)k, (int32_t)e.virtDisplay[k], 0, 0);
        emit(SimEvent::UnitField, e.guid, 0, kFieldVirtualInfo + 2u * (uint32_t)k, (int32_t)e.virtInfo[k][0], 0, 0);
        emit(SimEvent::UnitField, e.guid, 0, kFieldVirtualInfo + 2u * (uint32_t)k + 1u, (int32_t)e.virtInfo[k][1], 0, 0);
    }
}

// ---------------------------------------------------------------- EventAI
bool World::aiProcessEvent(Entity& e, Brain& b, Brain::Holder& h, Entity* invoker, uint32_t nowMs) {
    if (!h.enabled || h.time) return false;
    const EventAIEvent& ev = *h.ev;
    if (ev.invPhaseMask & (1u << b.phase)) return false;
    const UnitSpellState* st = spellStateIf(e);
    if ((ev.flags & EFLAG_NOT_CASTING) && st && (st->castSpell || st->channelSpell)) return false;
    // CreatureEventAI::ProcessEvent: the event's own condition (creature_ai_events.condition_id) - the Scourge Invasion's barkers in the
    // capitals wait for their game event, which never runs offline (conditionMet: types 12 / 26 are false)
    if (ev.condition && !conditionMet(ev.condition, invoker ? invoker : (e.victim ? entity(e.victim) : nullptr), &e)) return false;
    auto repeat = [&](int32_t mn, int32_t mx) {
        if (mn == mx) h.time = (uint32_t)std::max(0, mn);
        else if (mx > mn) h.time = randRange(rng_, (uint32_t)std::max(0, mn), (uint32_t)mx);
        else h.enabled = false;
    };
    Entity* victim = e.victim ? entity(e.victim) : nullptr;
    const bool combat = victim != nullptr;
    auto pct = [](int32_t v, uint32_t mx) { return mx ? (uint32_t)((int64_t)std::max(0, v) * 100 / mx) : 0u; };
    switch (ev.type) {
        case EV_TIMER_IN_COMBAT: if (!combat) return false; repeat(ev.p[2], ev.p[3]); break;
        case EV_TIMER_OOC: if (combat || b.evading) return false; repeat(ev.p[2], ev.p[3]); break;
        case EV_HP: {
            if (!combat || !e.maxHp) return false;
            const uint32_t p = pct(e.hp, e.maxHp);
            if (p > (uint32_t)ev.p[0] || p < (uint32_t)ev.p[1]) return false;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_MANA: {
            if (!combat || e.powerType != 0 || !e.maxPower) return false;
            const uint32_t p = pct(e.power, e.maxPower);
            if (p > (uint32_t)ev.p[0] || p < (uint32_t)ev.p[1]) return false;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_MOVEMENT_INFORM:   // batch M: a MOVE_TO point reached (POINT_MOTION_TYPE, the point id: 9 since vMaNGOS added
            // CYCLIC_MOTION_TYPE 3 - 8 in the 2021 database)
            if (((uint32_t)ev.p[0] != 9 && (uint32_t)ev.p[0] != 8) || (uint32_t)ev.p[1] != movedPoint_) return false;
            repeat(ev.p[2], ev.p[3]);   // parity audit N8: the repeat cooldown (was never set: refired every arrival)
            break;
        case EV_QUEST_ACCEPT: case EV_QUEST_COMPLETE:   // p[0]: the quest (0: any); raised by questAccepted / questRewarded with the giver / ender as the creature
            if (ev.p[0] > 0 && (uint32_t)ev.p[0] != heardQuest_) return false;
            break;
        case EV_RECEIVE_EMOTE:   // batch L
            if ((uint32_t)ev.p[0] != heardEmote_) return false;
            if (ev.p[1] > 0 && !conditionMet((uint32_t)ev.p[1], invoker, &e)) return false;
            break;
        case EV_SCRIPT:   // p[0] the event id, p[1] its data: only while sendScriptEvent raises it
            if ((uint32_t)ev.p[0] != heardScriptEvent_ || (uint32_t)ev.p[1] != heardScriptData_) return false;
            break;
        case EV_AGGRO: case EV_DEATH: case EV_EVADE: case EV_LEAVE_COMBAT: case EV_SPAWNED: case EV_REACHED_HOME:
        case EV_GROUP_MEMBER_DIED:
            break;
        case EV_KILL:
            if (ev.p[2] && invoker && !invoker->self && !invoker->bot) return false;   // parity audit N8: companions are players
            repeat(ev.p[0], ev.p[1]);
            break;
        case EV_HIT_BY_SPELL: case EV_SPELL_HIT_TARGET: repeat(ev.p[2], ev.p[3]); break;
        case EV_RANGE: repeat(ev.p[2], ev.p[3]); break;
        case EV_OOC_LOS: repeat(ev.p[2], ev.p[3]); break;
        case EV_TARGET_HP: {
            if (!combat || !victim->maxHp) return false;
            const uint32_t p = pct(victim->hp, victim->maxHp);
            if (p > (uint32_t)ev.p[0] || p < (uint32_t)ev.p[1]) return false;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_TARGET_CASTING: {
            const UnitSpellState* vs = victim ? spellStateIf(*victim) : nullptr;
            if (!combat || !vs || !(vs->castSpell || vs->channelSpell)) return false;
            repeat(ev.p[0], ev.p[1]);
            break;
        }
        case EV_FRIENDLY_HP: {   // FindLowestHpFriendlyUnit(radius, hp deficit): strictly more missing
            if (!combat) return false;
            Entity* best = nullptr;
            int32_t bestMissing = ev.p[0];
            for (Entity& o : pool_) {
                if (!friendlySearchCandidate(e, o) || dist3e(e, o) > (float)ev.p[1] || (o.unitFlags & 0x02000000u)) continue;
                if (e.victim) {   // only allies fighting the same victim (the victim's hostile references)
                    bool fightingVictim = o.victim == e.victim;
                    for (int i = 0; i < o.threatCount && !fightingVictim; ++i) fightingVictim = o.threat[i].who == e.victim;
                    if (!fightingVictim) continue;
                } else if (!inCombatWith(o)) continue;
                const int32_t missing = (int32_t)o.maxHp - o.hp;
                if (missing > bestMissing) { bestMissing = missing; best = &o; }
            }
            if (!best) return false;
            invoker = best;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_FRIENDLY_IS_CC: {   // FindFriendlyUnitCC: in combat, selectable, charmed or cannot react
            if (!combat) return false;   // (rooted alone does not count upstream)
            Entity* found = nullptr;
            for (Entity& o : pool_) {
                if (!isNotHostileTo(e, o) || dist3e(e, o) > (float)ev.p[1] || (o.unitFlags & 0x02000000u) || !inCombatWith(o)) continue;
                if (o.charmedBy) { found = &o; break; }
                const UnitSpellState* os = spellStateIf(o);
                if (os && (os->stunned || os->feared || os->confused)) { found = &o; break; }
            }
            if (!found) return false;
            invoker = found;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_FRIENDLY_MISSING_BUFF: {   // FindFriendlyUnitMissingBuff: the candidate must be in combat
            Entity* found = nullptr;
            for (Entity& o : pool_) {
                if (!isNotHostileTo(e, o) || dist3e(e, o) > (float)ev.p[1] || (o.unitFlags & 0x02000000u) || !inCombatWith(o)) continue;
                if (!hasAuraFrom(o, (uint32_t)ev.p[0])) { found = &o; break; }
            }
            if (!found) return false;
            invoker = found;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_STEALTH_ALERT: repeat(ev.p[0], ev.p[1]); break;   // (CreatureAI::OnMoveInStealth)
        case EV_SUMMONED_UNIT: case EV_SUMMONED_JUST_DIED: case EV_SUMMONED_JUST_DESPAWN:
            if (!invoker || invoker->objType != 3 || invoker->entry != (uint32_t)ev.p[0]) return false;
            repeat(ev.p[1], ev.p[2]);
            break;
        case EV_TARGET_MANA: {
            if (!combat || victim->powerType != 0 || !victim->maxPower) return false;
            const uint32_t p = pct(victim->power, victim->maxPower);
            if (p > (uint32_t)ev.p[0] || p < (uint32_t)ev.p[1]) return false;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_AURA: case EV_MISSING_AURA: case EV_TARGET_AURA: case EV_TARGET_MISSING_AURA: {
            Entity* who = (ev.type == EV_AURA || ev.type == EV_MISSING_AURA) ? &e : victim;
            if ((ev.type == EV_TARGET_AURA || ev.type == EV_TARGET_MISSING_AURA) && !combat) return false;
            int stacks = 0;
            if (const UnitSpellState* ws = who ? spellStateIf(*who) : nullptr)
                for (int i = 0; i < ws->auraCount; ++i)
                    if (ws->auras[i].spell == (uint32_t)ev.p[0]) stacks = std::max<int>(stacks, ws->auras[i].stacks);
            const bool has = stacks >= std::max(1, ev.p[1]);
            if ((ev.type == EV_AURA || ev.type == EV_TARGET_AURA) ? !has : has) return false;
            repeat(ev.p[2], ev.p[3]);
            break;
        }
        case EV_VICTIM_ROOTED: {
            const UnitSpellState* vs = victim ? spellStateIf(*victim) : nullptr;
            if (!vs || !vs->rooted) return false;
            repeat(ev.p[0], ev.p[1]);
            break;
        }
        case EV_HIT_BY_AURA: repeat(ev.p[2], ev.p[3]); break;
        default:
            return false;   // (not ported: see PARITY_GAPS.md)
    }
    if (!(ev.flags & EFLAG_REPEATABLE)) h.enabled = false;
    if ((uint32_t)ev.chance <= rng_.below(100)) return false;
    bool failed = false;
    if (!(ev.flags & EFLAG_RANDOM_ACTION)) {
        for (uint32_t a : ev.action)
            if (a && aiRunAction(e, a, invoker, nowMs)) failed = true;
    } else {
        uint32_t acts[3], n = 0;
        for (uint32_t a : ev.action) if (a) acts[n++] = a;
        if (n) failed = aiRunAction(e, acts[rng_.below(n)], invoker, nowMs);
    }
    if (failed && (ev.flags & EFLAG_CHECK_RESULT)) { h.enabled = true; h.time = 0; return false; }
    return true;
}

void World::aiEventsOf(Entity& e, Brain& b, uint8_t type, Entity* invoker, uint32_t nowMs) {
    for (size_t i = 0; i < b.events.size(); ++i) {
        if (b.events[i].ev->type != type) continue;
        aiProcessEvent(e, b, b.events[i], invoker, nowMs);
        if (!e.used) return;
    }
}

void World::aiUpdateEvents(Entity& e, Brain& b, uint32_t diff, bool combat, uint32_t nowMs) {
    if (b.events.empty()) return;
    if (b.eventUpdate > diff) { b.eventDiff += diff; b.eventUpdate -= diff; return; }
    b.eventDiff += diff;
    for (size_t i = 0; i < b.events.size(); ++i) {
        Brain::Holder& h = b.events[i];
        if (h.time) {
            if (h.time > b.eventDiff) {
                if (!(h.ev->invPhaseMask & (1u << b.phase))) h.time -= b.eventDiff;
                continue;
            }
            h.time = 0;
        }
        switch (h.ev->type) {
            case EV_TIMER_OOC: case EV_FRIENDLY_MISSING_BUFF: aiProcessEvent(e, b, h, nullptr, nowMs); break;
            case EV_TIMER_IN_COMBAT: case EV_MANA: case EV_HP: case EV_TARGET_HP: case EV_TARGET_CASTING: case EV_FRIENDLY_HP:
            case EV_FRIENDLY_IS_CC: case EV_AURA: case EV_TARGET_AURA: case EV_MISSING_AURA: case EV_TARGET_MISSING_AURA:
            case EV_VICTIM_ROOTED:
                if (combat) aiProcessEvent(e, b, h, nullptr, nowMs);
                break;
            case EV_RANGE:
                if (combat) {
                    Entity* v = entity(e.victim);
                    if (v) {
                        const float d = dist3e(e, *v);
                        // parity audit N8: IsInRange adds both bounding radii (min skipped when 0), strict max:
                        // a 0-5 cleave event fires out to ~6.1 yd centre distance, not 5.0
                        const float sf = e.boundingRadius + v->boundingRadius;
                        if ((!h.ev->p[0] || d >= (float)h.ev->p[0] + sf) && d < (float)h.ev->p[1] + sf) aiProcessEvent(e, b, h, nullptr, nowMs);
                    }
                }
                break;
            default: break;
        }
        if (!e.used || !e.alive()) return;
    }
    b.eventDiff = 0;
    b.eventUpdate = kEventUpdate;
}

// an EventAI action: its script's commands, all at once (CreatureEventAI::ProcessAction); true = a command failed
bool World::aiRunAction(Entity& e, uint32_t scriptId, Entity* target, uint32_t nowMs) {
    auto it = data_->aiScripts.find(scriptId);
    if (it == data_->aiScripts.end()) return false;
    Entity* t = target ? target : (e.victim ? entity(e.victim) : nullptr);
    const uint64_t self = e.guid;
    for (const ScriptStep& s : it->second) {
        if (aiCommand(s, &e, t, nowMs)) return true;
        Entity* still = entity(self);
        if (!still || !still->used) return false;
    }
    return false;
}

// generic_scripts (SCRIPT_COMMAND_START_SCRIPT, a summon's script): scheduled like every other
// DB script (Map::ScriptsStart). N9 remainders 17: they used to live in the creature's brain and
// were cleared when it died - upstream the schedule outlives the creature, each step resolving
// its source by guid (gone: nullptr, and the command decides), and TERMINATE_SCRIPT ends the run
// (the brain queue only honoured it with the abort flag set).
void World::aiStartGeneric(Entity& e, uint32_t scriptId, Entity* target, uint32_t nowMs) {
    auto it = data_->genericScripts.find(scriptId);
    if (it == data_->genericScripts.end()) return;
    const uint32_t run = ++scriptRunCounter_;
    for (const ScriptStep& s : it->second)
        scriptQueue_.push_back({&s, nowMs + s.delay * 1000u, e.guid, target ? target->guid : 0, run});
}

// GetTargetByType
Entity* World::aiTarget(Entity& src, Entity* provided, uint8_t type, uint32_t p1, uint32_t p2, const SpellInfo* sp) {
    const float range = sp && data_ ? std::max(5.0f, data_->rangeMax(*sp)) : 30.0f;
    auto threatList = [&]() {
        std::vector<Entity*> v;
        for (int i = 0; i < src.threatCount; ++i)
            if (Entity* t = entity(src.threat[i].who)) if (t->alive()) v.push_back(t);
        std::sort(v.begin(), v.end(), [&](Entity* a, Entity* b2) {
            int32_t ta = 0, tb = 0;
            for (int i = 0; i < src.threatCount; ++i) { if (src.threat[i].who == a->guid) ta = src.threat[i].value; if (src.threat[i].who == b2->guid) tb = src.threat[i].value; }
            return ta > tb;
        });
        return v;
    };
    // parity audit N8 remainder: Creature::SelectAttackingTarget + MeetsSelectAttackingRequirement.
    // param1 of a hostile target type is the SelectFlags mask (0 = the default, NO_TOTEM); a target
    // also has to be alive, selectable/attackable, not friendly, and inside the spell's range
    // (SpellEntry::IsTargetInRange on the combat distance). Before this the flags, the totem
    // exclusion and the spell range were all ignored, so e.g. a random-target cleave could pick a
    // totem, a mana-burn could pick a warrior, and a short-range spell could pick someone across
    // the room (the cast then failed instead of choosing a reachable target).
    auto hostileEligible = [&](Entity* t, uint32_t flags) {
        if (!t || !t->alive() || t->flying) return false;
        if (t->unitFlags & (0x2u | 0x80u | 0x10000u | 0x100000u | 0x02000000u)) return false;   // SPAWNING / NOT_ATTACKABLE / NON_ATTACKABLE / TAXI / NOT_SELECTABLE
        if (isFriendOf(src, *t) && t != &src) return false;   // IsFriendlyTo
        const bool player = t->self || t->bot;
        if ((flags & 0x001u) && !lineOfSight(src, *t)) return false;                 // IN_LOS
        if ((flags & 0x002u) && !player) return false;                                // PLAYER
        if ((flags & 0x004u) && t->powerType != 0) return false;                      // POWER_MANA
        if ((flags & 0x008u) && t->powerType != 1) return false;                      // POWER_RAGE
        if ((flags & 0x010u) && t->powerType != 3) return false;                      // POWER_ENERGY
        if ((flags & 0x040u) && !inMeleeRange(src, *t)) return false;                 // IN_MELEE_RANGE
        if ((flags & 0x080u) && inMeleeRange(src, *t)) return false;                  // NOT_IN_MELEE_RANGE
        if ((flags & 0x100u) && (t->petKind == 3 || t->creatureType == 11)) return false;   // NO_TOTEM
        if ((flags & 0x200u) && !player) return false;                                // PLAYER_NOT_GM (no GMs offline)
        if ((flags & 0x400u) && t->petKind != 1) return false;                        // PET
        if ((flags & 0x800u) && player) return false;                                 // NOT_PLAYER
        if ((flags & 0x1000u) && t->powerType == 0) return false;                     // POWER_NOT_MANA
        if (sp && data_) {
            if (sp->rangeIndex == 1) return t == &src;                                // self only (no radius/trigger spell here)
            if (sp->rangeIndex == 2) return inMeleeRange(src, *t);                    // combat range
            const float maxR = data_->rangeMax(*sp), minR = data_->rangeMin(*sp);
            if (maxR > 0) {
                const float combatDist = std::max(0.0f, dist3e(src, *t) - src.combatReach - t->combatReach);
                if (!(combatDist < maxR && combatDist >= minR)) return false;
            }
        }
        return true;
    };
    // the friendly searches' shared eligibility (SelectRandomFriendlyTarget / FindLowestHpFriendlyUnit /
    // FindFriendlyUnitMissingBuff / FindFriendlyUnitCC): in combat and selectable; the random one
    // also needs line of sight. Before this an idle or not-selectable ally across a wall was picked.
    auto friendlyEligible = [&](Entity& o, bool needLos) {
        if (o.unitFlags & 0x02000000u) return false;   // NOT_SELECTABLE
        if (!inCombatWith(o)) return false;
        if (needLos && &o != &src && !lineOfSight(src, o)) return false;
        return true;
    };
    switch (type) {
        case 0: return provided;
        case 1: return src.victim ? entity(src.victim) : nullptr;
        case 2: case 3: case 4: case 5: case 6: case 7: {
            const uint32_t flags = p1 ? p1 : 0x100u;   // param1, else SELECT_FLAG_NO_TOTEM
            auto v = threatList();   // highest threat first
            // TOPAGGRO position 1 / RANDOM position 1 skip that many entries of the whole list
            // (eligible or not) before scanning, as SelectAttackingTarget advances its iterator
            const size_t skip = (type == 2 || type == 5) ? 1 : 0;
            std::vector<Entity*> ok;
            for (size_t i = skip; i < v.size(); ++i)
                if (hostileEligible(v[i], flags)) ok.push_back(v[i]);
            if (ok.empty()) return nullptr;
            if (type == 2) return ok.front();          // second aggro: first eligible below the top
            if (type == 3) return ok.back();           // last aggro: lowest-threat eligible
            if (type == 4 || type == 5) return ok[rng_.below((uint32_t)ok.size())];
            Entity* best = nullptr;
            float bd = type == 6 ? 1e30f : -1.0f;
            for (Entity* t : ok) {
                // nearest by centre distance, farthest by combat distance (upstream's two measures)
                const float d = type == 6 ? dist3e(src, *t)
                                          : std::max(0.0f, dist3e(src, *t) - src.combatReach - t->combatReach);
                if (type == 6 ? d < bd : d > bd) { bd = d; best = t; }
            }
            return best;
        }
        case 8: {   // OWNER_OR_SELF (GetCharmerOrOwnerOrSelf): a summon's script acts on its summoner
            const uint64_t ow = src.petOwner ? src.petOwner : src.summoner ? src.summoner : src.charmedBy ? src.charmedBy : src.owner;
            Entity* o = ow ? entity(ow) : nullptr;
            return o ? o : &src;
        }
        case 12: return instDataCreature(p1, src);   // CREATURE_FROM_INSTANCE_DATA (InstanceData::GetData64)
        case 10: case 28: {   // nearest / random creature with the entry
            std::vector<Entity*> found;
            Entity* best = nullptr;
            float bd = 1e30f;
            for (Entity& o : pool_) {
                if (!o.used || o.objType != 3 || o.entry != p1 || !o.alive() || (type == 28 && &o == &src)) continue;
                const float d = dist3e(src, o);
                if (p2 && d > (float)p2) continue;
                found.push_back(&o);
                if (d < bd) { bd = d; best = &o; }
            }
            if (type == 28) return found.empty() ? nullptr : found[rng_.below((uint32_t)found.size())];
            return best;
        }
        case 11: {   // the creature with this database guid
            auto it = data_->spawnByGuid.find(p1);
            if (it == data_->spawnByGuid.end()) return nullptr;
            for (Entity& o : pool_) if (o.used && o.objType == 3 && !o.summoned && (uint32_t)(o.guid & 0xFFFFFF) == it->second + 1) return &o;
            return nullptr;
        }
        case 16: {   // a random friend (SelectRandomFriendlyTarget: friendly, in combat, selectable,
                      // in line of sight; the caster itself is a candidate, param2 excludes the provided target)
            std::vector<Entity*> v;
            for (Entity& o : pool_)
                if (friendlySearchCandidate(src, o) && dist3e(src, o) <= (p1 ? (float)p1 : range) && (!p2 || &o != provided) &&
                    friendlyEligible(o, true)) v.push_back(&o);
            return v.empty() ? nullptr : v[rng_.below((uint32_t)v.size())];
        }
        case 17: case 18: {   // the friend missing the most health (more than p2 % missing)
            Entity* best = nullptr;
            int32_t bestMissing = 0;
            const uint32_t pctMin = p2 ? p2 : 50;
            for (Entity& o : pool_) {
                if (!friendlySearchCandidate(src, o) || dist3e(src, o) > (p1 ? (float)p1 : range) || (type == 18 && &o == provided)) continue;
                if (o.unitFlags & 0x02000000u) continue;   // NOT_SELECTABLE
                // FindLowestHpFriendlyUnit: with a victim, only the friendly units fighting that
                // victim (its hostile references, the caster included); without one, any friendly
                // unit in combat. No line-of-sight check either way.
                if (src.victim) {
                    bool fightingVictim = o.victim == src.victim;
                    for (int i = 0; i < o.threatCount && !fightingVictim; ++i) fightingVictim = o.threat[i].who == src.victim;
                    if (!fightingVictim) continue;
                } else if (!inCombatWith(o)) continue;
                if (!o.maxHp) continue;
                const uint32_t missingPct = 100 - (uint32_t)std::min<int64_t>(100, (int64_t)std::max(0, o.hp) * 100 / o.maxHp);
                if (missingPct <= pctMin) continue;   // strictly more than p2 % missing, upstream
                const int32_t missing = (int32_t)o.maxHp - o.hp;
                if (missing > bestMissing) { bestMissing = missing; best = &o; }
            }
            return best;
        }
        case 19: case 20: {   // a friend without the aura (in combat, selectable; no LOS check upstream)
            for (Entity& o : pool_)
                if (isNotHostileTo(src, o) && dist3e(src, o) <= (p1 ? (float)p1 : range) && !hasAuraFrom(o, p2) &&
                    (type == 19 || &o != provided) && friendlyEligible(o, false)) return &o;
            return nullptr;
        }
        case 21: {   // a friend under crowd control (charmed, or cannot react: stunned/feared/confused)
            for (Entity& o : pool_) {
                if (!isNotHostileTo(src, o) || dist3e(src, o) > (p1 ? (float)p1 : range) || !friendlyEligible(o, false)) continue;
                if (o.charmedBy) return &o;
                const UnitSpellState* os = spellStateIf(o);
                if (os && (os->stunned || os->feared || os->confused)) return &o;
            }
            return nullptr;
        }
        case 25: case 26: case 27: {   // the nearest (hostile / friendly) player - batch M: companions are players too
            Entity* best = nullptr;
            float bd = p1 ? (float)p1 : range;
            auto consider = [&](Entity* c) {
                if (!c || !c->alive() || c->flying) return;
                if (type == 26 && !hostileTowards(src, *c)) return;
                if (type == 27 && hostileTowards(src, *c)) return;
                const float d = dist3e(src, *c);
                if (d <= bd) { bd = d; best = c; }
            };
            consider(player_);
            for (Entity* b : bots_) consider(b);
            return best;
        }
        case 13: case 29: {   // batch B: the nearest / a random object with the entry (p2: within)
            std::vector<Entity*> found;
            Entity* best = nullptr;
            float bd = 1e30f;
            for (Entity& o : goPool_) {
                if (!o.used || o.entry != p1) continue;
                const float d = dist3e(src, o);
                if (p2 && d > (float)p2) continue;
                found.push_back(&o);
                if (d < bd) { bd = d; best = &o; }
            }
            if (type == 29) return found.empty() ? nullptr : found[rng_.below((uint32_t)found.size())];
            return best;
        }
        case 14: return objectBySpawnGuid(p1);   // batch B: the object with this database guid
        case 9: { const uint64_t ow = src.petOwner ? src.petOwner : src.summoner ? src.summoner : src.charmedBy ? src.charmedBy : src.owner; return ow ? entity(ow) : nullptr; }   // OWNER (Unit::GetOwner)
        case 15: {   // GAMEOBJECT_FROM_INSTANCE_DATA: a guid SET_INST_DATA64 stored, else (no database
                     // script uses it) an object entry asked by an instance gets the nearest
            if (const uint64_t guid = instData64(p1))
                if (Entity* go = gameObject(guid)) return go;
            if (p1 <= 1000) return nullptr;
            Entity* best = nullptr;
            float bd = 500.0f;
            for (Entity& o : goPool_)
                if (o.used && o.entry == p1) { const float d = dist3e(src, o); if (d < bd) { bd = d; best = &o; } }
            return best;
        }
        case 22: case 23: case 24: {   // MAP_EVENT_SOURCE / TARGET / EXTRA_TARGET (ScriptedEvent of this map, p1 its id)
            auto it = mapEvents_.find(p1);
            if (it == mapEvents_.end()) return nullptr;   // (an ended event is still found until it is removed, for its end scripts)
            const MapEvent& ev = it->second;
            if (type == 22) return entity(ev.source);
            if (type == 23) return entity(ev.target);
            for (const MapEventTarget& t : ev.targets)
                if (Entity* o = entity(t.guid)) if (o->entry == p2) return o;
            return nullptr;
        }
        default: return nullptr;
    }
}

// Creature::TryToCast: 0 = cast; the SpellCastResult otherwise (11 = the chance roll failed: SPELL_FAILED_TRY_AGAIN)
uint8_t World::aiTryCast(Entity& c, Entity* target, uint32_t spell, uint32_t flags, uint8_t chance, uint32_t nowMs) {
    const SpellInfo* s = data_ ? data_->spellInfo(spell) : nullptr;
    if (!s) return 28;
    UnitSpellState& st = spellState(c);
    if ((st.castSpell || st.channelSpell) && !(flags & (CF_TRIGGERED | CF_INTERRUPT_PREVIOUS))) return 97;
    if (!target) return 10;
    if ((flags & CF_AURA_NOT_PRESENT) && hasAuraFrom(*target, spell)) return 2;
    auto it = brains_.find(c.guid);
    if (it != brains_.end() && it->second.fleeUntilMs > nowMs) return 30;   // FLEEING
    const UnitSpellState* ts = spellStateIf(*target);
    if ((flags & CF_TARGET_CASTING) && !(ts && (ts->castSpell || ts->channelSpell))) return 0xFE;
    const bool melee = target != &c && inMeleeRange(c, *target);
    if ((flags & CF_ONLY_IN_MELEE) && !melee) return 89;
    if ((flags & CF_NOT_IN_MELEE) && melee) return 118;
    if ((flags & CF_TARGET_UNREACHABLE) && melee) return 59;
    if (!(flags & CF_FORCE_CAST)) {
        if (target != &c && !spellIsPositive(*s) && canAttack(c, *target) == false) return 107;
    }
    if (chance < 100 && rng_.below(100) >= chance) return 11;
    if ((flags & CF_INTERRUPT_PREVIOUS) && (st.castSpell || st.channelSpell)) cancelSpellCast(c, 35, nowMs);
    const bool dest = (s->targets & 0x40) != 0;   // TARGET_FLAG_DEST_LOCATION
    const float d[3] = {target->x, target->y, target->z};
    if (target != &c) c.o = std::atan2(target->y - c.y, target->x - c.x);   // self casts keep facing (Dark Glare sweep)
    return castSpell(c, spell, dest ? 0 : target->guid, dest ? d : nullptr, nowMs, (flags & CF_TRIGGERED) != 0, 0);
}

// CreatureAI::UpdateSpellsList / DoSpellsListCasts
void World::aiSpellsList(Entity& e, Brain& b, uint32_t diff, uint32_t nowMs) {
    if (b.spells.empty()) return;
    if (b.castingDelay > diff) { b.castingDelay -= diff; return; }
    const uint32_t desync = diff - b.castingDelay;
    const uint32_t step = kCastingDelay + desync;
    b.castingDelay = desync < kCastingDelay ? kCastingDelay - desync : 0;
    bool dontCast = false;
    for (Brain::Spell& sp : b.spells) {
        if (sp.cooldown > step) { sp.cooldown -= step; continue; }
        sp.cooldown = 0;
        const AISpellEntry& a = *sp.e;
        const UnitSpellState* st = spellStateIf(e);
        if (!(a.flags & (CF_TRIGGERED | CF_INTERRUPT_PREVIOUS)) && (dontCast || (st && (st->castSpell || st->channelSpell)))) continue;
        const SpellInfo* si = data_->spellInfo(a.spell);
        Entity* t = aiTarget(e, &e, a.target, a.param1, a.param2, si);
        const uint8_t r = aiTryCast(e, t, a.spell, a.flags, a.chance, nowMs);
        // Ayamiss uses a main-ranged spell while airborne, but phase two explicitly restores melee movement.
        // The generic ranged-spell latch must not immediately undo that scripted transition after she lands.
        const bool holdForMainRanged = (a.flags & CF_MAIN_RANGED_SPELL) && !(e.entry == 15369 && kd_.ayaGround);
        if (r == 0) {
            dontCast = !(a.flags & CF_TRIGGERED);
            sp.cooldown = randRange(rng_, a.repeatMin, a.repeatMax);
            if (holdForMainRanged) { e.moving = false; b.combatMovement = false; b.meleeAttack = false; }
        } else if (r == 30 || r == 97) {
            // tries again on the next update
        } else if (r == 11) {
            sp.cooldown = randRange(rng_, a.repeatMin, a.repeatMax);
            if (holdForMainRanged) { b.combatMovement = true; b.meleeAttack = true; }
        } else if (holdForMainRanged) {
            b.combatMovement = true;
            b.meleeAttack = true;
        }
        if (!e.used || !e.alive()) return;
    }
}

// ---------------------------------------------------------------- script commands (Map::ScriptCommand_*)
bool World::aiCommand(const ScriptStep& s, Entity* source, Entity* target, uint32_t nowMs) {
    const bool abortOnFail = (s.dataFlags & SF_ABORT_ON_FAILURE) != 0;
    if (s.dataFlags & SF_SWAP_INITIAL) std::swap(source, target);
    if (s.targetType) {
        const SpellInfo* si = s.command == 15 ? data_->spellInfo(s.datalong[0]) : nullptr;
        Entity* t = source ? aiTarget(*source, target, s.targetType, s.targetParam1, s.targetParam2, si) : nullptr;
        if (!t) return abortOnFail;
        target = t;
    }
    if (s.dataFlags & SF_SWAP_FINAL) std::swap(source, target);
    if (s.dataFlags & SF_TARGET_SELF) target = source;
    if (s.condition && !conditionMet(s.condition, target, source)) return abortOnFail;   // parity audit N9: condition failure honours the abort flag (Map.cpp)
    Entity* src = source;
    auto fail = [&]() { return abortOnFail; };
    auto setField = [&](Entity& u, uint32_t field, uint32_t value) { emit(SimEvent::UnitField, u.guid, 0, field, (int32_t)value, 0, 0); };
    switch (s.command) {
        case 0: {   // TALK: one of up to four texts (random), chat type from the command or the text
            if (!src) return fail();
            int n = 0;
            int32_t ids[4];
            for (int k = 0; k < 4; ++k) if (s.dataint[k]) ids[n++] = s.dataint[k];
            if (!n) return false;
            aiSay(*src, ids[n > 1 ? rng_.below((uint32_t)n) : 0], s.datalong[0] > 0 ? (int)s.datalong[0] : -1, target);
            return false;
        }
        case 1: {   // EMOTE: one of datalong1-4
            if (!src) return fail();
            uint32_t ids[4];
            int n = 0;
            for (int k = 0; k < 4; ++k) if (s.datalong[k]) ids[n++] = s.datalong[k];
            if (n) emit(SimEvent::Emote, src->guid, target ? target->guid : 0, ids[n > 1 ? rng_.below((uint32_t)n) : 0], 0, 0, 0);
            return false;
        }
        case 2: case 4: {   // FIELD_SET / MODIFY_FLAGS on the unit fields the offline client knows
            if (!src || src->objType != 3) return fail();
            uint32_t* field = s.datalong[0] == kFieldNpcFlags ? &src->npcFlags : s.datalong[0] == kFieldUnitFlags ? &src->unitFlags
                            : s.datalong[0] == kFieldEmoteState ? &src->emoteState : nullptr;
            if (!field) return false;
            if (s.command == 2) *field = s.datalong[1];
            else if (s.datalong[2] == 1) *field |= s.datalong[1];
            else if (s.datalong[2] == 2) *field &= ~s.datalong[1];
            else *field ^= s.datalong[1];
            setField(*src, s.datalong[0], *field);
            return false;
        }
        case 3: {   // MOVE_TO (Map::ScriptCommand_MoveTo): datalong the coordinates' kind - 0 as given, 1 added to the
            // target's, 2 x yd from the target (o < 0: the target's angle to the mover, else random), 3 a random point
            // within o yd of the given coordinates; datalong2 the travel time in ms, datalong3 the movement options
            // (2 walk, 4 run), datalong4 the flags (1 forced, 2 point movement generator), dataint the point id.
            // N9 remainders 17: z, travel time, options, orientation and the cannot-move gate were all ignored,
            // and MOVEMENT_INFORM fired for any point id, not only a point generator's.
            if (!src || src->objType != 3 || !src->alive()) return fail();
            float x = s.x, y = s.y, z = s.z;
            if (s.datalong[0] == 1 || s.datalong[0] == 2) {
                if (!target) return fail();
                if (s.datalong[0] == 1) { x += target->x; y += target->y; z += target->z; }
                else {
                    const float a = s.o < 0.0f ? std::atan2(src->y - target->y, src->x - target->x) : (float)rng_.below(6283) / 1000.0f;
                    x = target->x + std::cos(a) * s.x; y = target->y + std::sin(a) * s.x; z = target->z;
                }
            } else if (s.datalong[0] == 3) {
                const float a = (float)rng_.below(6283) / 1000.0f, d = (float)rng_.below((uint32_t)std::max(1.0f, s.o * 100.0f)) / 100.0f;
                x += std::cos(a) * d; y += std::sin(a) * d;
            }
            if (!(s.datalong[3] & 0x1u)) {   // UNIT_STATE_NOT_MOVE (rooted / stunned / distracted) refuses, unless forced
                const UnitSpellState* st = spellStateIf(*src);
                if ((st && st->rooted) || src->stunnedUntilMs > nowMs || src->distractMs > nowMs) return fail();
            }
            Brain& b = brain(*src, nowMs);
            src->moveX = x; src->moveY = y;
            b.idleMoving = true; b.idleX = x; b.idleY = y; b.idleZ = z; b.idleHasZ = true;
            b.movePoint = (s.datalong[3] & 0x2u) ? (uint32_t)std::max(0, s.dataint[0]) : 0;
            b.moveOrientSet = s.o > 0.0f && s.datalong[0] != 3;   // o is the radius for a random point
            b.moveOrient = s.o;
            if (s.datalong[1])   // travel time: the speed that covers the 3D distance in datalong2 ms
                b.moveSpeed = std::sqrt(dist2(src->x, src->y, x, y) + (src->z - z) * (src->z - z)) / ((float)s.datalong[1] * 0.001f);
            else if (s.datalong[2] & 0x2u) {   // MOVE_WALK_MODE
                const CreatureAIInfo* ai = data_ ? data_->creatureAIInfo(src->entry) : nullptr;
                b.moveSpeed = (ai && ai->walkSpeed > 0.0f) ? ai->walkSpeed * 2.5f : 2.5f;
            } else b.moveSpeed = (s.datalong[2] & 0x4u) ? src->speed : 0.0f;   // MOVE_RUN_MODE, else the usual
            return false;
        }
        case 5: if (src) cancelSpellCast(*src, 35, nowMs); return false;   // INTERRUPT_CASTS
        case 7: case 8: case 83: {   // parity pass: QUEST_EXPLORED / KILL_CREDIT / QUEST_CREDIT (the player: the source or the target)
            // (batch M: a companion picked as "the player" - its group's credit is the player's, GroupEventHappens)
            auto pc = [](const Entity* x) { return x && (x->self || x->bot); };
            Entity* pl = pc(target) || pc(src) ? player_ : nullptr;
            Entity* obj = src && !pc(src) ? src : target && !pc(target) ? target : nullptr;
            if (!pl) return fail();
            if (s.command == 7) {
                if (s.datalong[1] && obj && dist3e(*obj, *pl) > (float)s.datalong[1]) { failQuest(s.datalong[0]); return false; }   // parity audit N9: out of range fails the quest (3D)
                questEventHappens(s.datalong[0]);
            } else if (s.command == 8) questCredit(s.datalong[0], obj ? obj->guid : 0);
            else if (obj) questCredit(obj->entry, obj->guid);
            return false;
        }
        case 10: {   // TEMP_SUMMON_CREATURE (Map::ScriptCommand_SummonCreature): dataint the flags
            // (1 set run, 4 unique, 8 unique-temp-only, 16 null AI), dataint2 its generic script,
            // dataint3 attack target type, dataint4 the despawn type; datalong2 the despawn delay
            if (!src || !s.datalong[0]) return fail();
            const float x = s.x, y = s.y, z = s.z, o = s.o;
            const uint32_t flags = (uint32_t)std::max(0, s.dataint[0]);
            if (flags & 0x0Cu) {   // UNIQUE / UNIQUE_TEMP: at most unique_limit (default 1) of the entry nearby
                const float dist = s.datalong[3] ? (float)s.datalong[3]
                                                 : (std::sqrt(dist2(src->x, src->y, x, y) + (src->z - z) * (src->z - z)) + 50.0f) * 2.0f;
                // a respawnable despawn type counts its dead too (IsRespawnableTempSummonType)
                const bool countDead = s.dataint[3] == 3 || s.dataint[3] == 4 || s.dataint[3] == 8;
                uint32_t have = 0;
                for (Entity& u : pool_) {
                    if (!u.used || u.objType != 3 || u.entry != s.datalong[0]) continue;
                    if ((flags & 0x08u) && !(flags & 0x04u) && !u.summoned) continue;   // UNIQUE_TEMP: summons only
                    if (!countDead && !u.alive()) continue;
                    if (std::sqrt(dist2(u.x, u.y, src->x, src->y) + (u.z - src->z) * (u.z - src->z)) <= dist) ++have;
                }
                if (have >= (s.datalong[2] ? s.datalong[2] : 1u)) return fail();   // the limit aborts the script
            }
            Entity* m = summonCreature(s.datalong[0], x, y, z, o, 0, nowMs);
            if (!m) return fail();
            m->summoner = src->guid;
            m->summonType = s.dataint[3] >= 1 && s.dataint[3] <= 11 ? (uint8_t)s.dataint[3] : 2;   // default TIMED_OR_CORPSE
            m->summonLifeMs = s.datalong[1];
            if (flags & 0x01u) { Brain& mb = brain(*m, nowMs); mb.runMode = 1; mb.pathRun = true; }   // SET_RUN flag
            if (flags & 0x10u) {   // NULL_AI: no EventAI, spell list or movement of its own
                Brain& mb = brain(*m, nowMs);
                mb.nullAi = true; mb.events.clear(); mb.spells.clear(); mb.path = nullptr; mb.defaultMove = 0;
            }
            if (s.dataint[2] >= 0 && !(flags & 0x10u)) {   // attack_target (-1: none; NullAI ignores it), before its script
                Entity* at = aiTarget(*src, target, (uint8_t)s.dataint[2], 0, 0, nullptr);
                if (at && canAttack(*m, *at)) { m->victim = m->target = at->guid; addThreat(*m, at->guid, 1); }
            }
            if (s.dataint[1]) aiStartGeneric(*m, (uint32_t)s.dataint[1], target, nowMs);
            if (src->objType == 3) aiEventsOf(*src, brain(*src, nowMs), EV_SUMMONED_UNIT, m, nowMs);
            return false;
        }
        case 14: {   // REMOVE_AURA: from the SOURCE (a creature dropping its own buff stripped the victim); 0 removes all
            if (!src) return fail();
            if (s.datalong[0]) removeSpellAura(*src, s.datalong[0], 0);
            else if (auto sit = spellState_.find(src->guid); sit != spellState_.end()) {
                uint32_t ids[64]; int n = 0;
                for (int i = 0; i < sit->second.auraCount && n < 64; ++i) ids[n++] = sit->second.auras[i].spell;
                for (int i = 0; i < n; ++i) removeSpellAura(*src, ids[i], 0);
            }
            return false;
        }
        case 15: {   // CAST_SPELL (datalong2: the cast flags)
            if (!src || !target) return fail();
            const uint8_t r = src->objType == 3 ? aiTryCast(*src, target, s.datalong[0], s.datalong[1], 100, nowMs)
                                                : castSpell(*src, s.datalong[0], target->guid, nullptr, nowMs, (s.datalong[1] & CF_TRIGGERED) != 0, 0);
            return r ? fail() : false;
        }
        case 18: {   // DESPAWN_CREATURE (after datalong ms)
            if (!src || src->objType != 3) return fail();
            src->despawnMs = nowMs + std::max<uint32_t>(1, s.datalong[0]);
            return false;
        }
        case 20: case 67: {   // MOVEMENT / SET_DEFAULT_MOVEMENT (Map::ScriptCommand_SetMovementType / SetDefaultMovement)
            // 20: datalong type, datalong2 bool (random: centre here; chase/flee: the victim), datalong3 int
            //     (waypoint path id / distract ms), datalong4 clear, x distance, o angle.
            // 67: datalong type (0 idle, 1 random, 2 waypoint, 3 cyclic), datalong2 always_replace, datalong3 wander.
            Entity* c = src && src->objType == 3 ? src : s.command == 20 && target && target->objType == 3 ? target : nullptr;
            if (!c || !c->alive()) return fail();
            // parity audit N7: when the creature is the target, the other party is the source
            // (ScriptCommand_SetMovementType swaps them); chase/flee/follow/distancing used the
            // target either way, so a script aimed at the creature acted on itself or nobody.
            Entity* other = c == src ? target : src;
            Brain& b = brain(*c, nowMs);
            const uint32_t type = s.datalong[0];
            // N7: MotionMaster is a stack. Command 20 pushes a current generator over the
            // default (MoveIdle/MoveRandom/MoveWaypoint Mutate); the default resumes when the
            // current expires (evade/home Clear(false), a one-way path ends). Command 67
            // changes only the default underneath (InitializeNewDefault): a different current
            // generator keeps running, a same-type one is replaced by the fresh default.
            // Before, both overwrote one override, so a scripted idle/random permanently
            // killed a patrol and 67 interrupted whatever was running.
            // remainders 15: confused/charge are current generators over the default;
            // another command-20 movement type replaces them
            auto clearCurrent = [&]() { if (s.command == 20) { b.scriptConfused = false; b.chargeTarget = 0; } };
            auto spawnPath = [&]() -> const std::vector<WaypointNode>* {
                const uint32_t idx = (uint32_t)(c->guid & 0xFFFFFF);
                const SpawnExtra* sx = (!c->summoned && idx >= 1 && idx <= data_->spawnExtra.size()) ? &data_->spawnExtra[idx - 1] : nullptr;
                const std::vector<WaypointNode>* path = nullptr;
                if (sx) { auto wg = data_->waypointsByGuid.find(sx->guid); if (wg != data_->waypointsByGuid.end() && !wg->second.empty()) path = &wg->second; }
                if (!path) { auto we = data_->waypointsByEntry.find(c->entry); if (we != data_->waypointsByEntry.end() && !we->second.empty()) path = &we->second; }
                return path;
            };
            auto spawnWander = [&]() {
                const uint32_t idx = (uint32_t)(c->guid & 0xFFFFFF);
                return (!c->summoned && idx >= 1 && idx <= data_->spawnExtra.size()) ? data_->spawnExtra[idx - 1].wander : 0.0f;
            };
            if (s.command == 67) {   // SET_DEFAULT_MOVEMENT: the default only, never an abort
                // an unregistered type falls back to idle in InitializeNewDefault
                int8_t newDefault = type <= 2 ? (int8_t)type : type == 3 ? (int8_t)2 : (int8_t)0;
                if (newDefault == 1) {
                    // centred on the respawn point, not wherever it stands; a zero distance
                    // falls back to the spawn wander_distance (the generator constructor)
                    float wander = (float)s.datalong[2];
                    if (wander <= 0) wander = spawnWander();
                    b.defaultWander = wander;
                    b.defaultCentreX = b.respawnSet ? b.respawnX : c->homeX; b.defaultCentreY = b.respawnSet ? b.respawnY : c->homeY;
                }
                const std::vector<WaypointNode>* path = newDefault == 2 ? spawnPath() : nullptr;
                if (newDefault == 2 && !path) newDefault = 0;   // the factory falls back to idle
                const int8_t curType = b.curMove >= 0 ? b.curMove
                    : b.defaultMove >= 0 ? b.defaultMove : b.path ? (int8_t)2 : (int8_t)-1;
                const bool alwaysReplace = s.datalong[1] != 0;
                b.defaultMove = newDefault;
                if (b.curMove >= 0 && curType != newDefault) {
                    // the current generator stays on top; only the default underneath changes
                    if (newDefault == 2) { b.savedPath = path; b.savedWp = 0; b.savedWpWaitUntil = nowMs; b.savedPathOnce = false; }
                    else if (b.curMove == 2) b.savedPath = nullptr;
                    else if (!b.escortQuest) { b.path = nullptr; b.pathOnce = false; }
                } else if (b.curMove < 0 && curType == newDefault && !alwaysReplace) {
                    // already running that default: InitializeNewDefault leaves it alone
                } else if (!b.escortQuest) {
                    // the fresh default becomes the current generator
                    b.curMove = -1; b.curIsDefault = false; b.savedPath = nullptr;
                    b.idleMoving = false;
                    if (newDefault == 2) { b.path = path; b.wp = 0; b.wpWaitUntil = nowMs; b.pathOnce = false; }
                    else {
                        b.path = nullptr; b.pathOnce = false; c->moving = false;
                        if (newDefault == 1) { b.nextIdleMove = nowMs + 1000; b.wanderSteps = 0; }
                    }
                }
            } else if (type == 0 || type == 1) {   // 20 IDLE / RANDOM: a current generator
                const bool clear = s.datalong[3] != 0;   // Clear(false, true): the stack is wiped
                clearCurrent();
                if (!b.escortQuest) {
                    if (clear) {
                        b.path = nullptr; b.pathOnce = false; b.savedPath = nullptr;
                        b.defaultMove = -1; b.curIsDefault = true;
                    } else if (b.curMove == 2 && !b.curIsDefault) {
                        expireCurrentMove(b);   // one current level kept: the waypoint default resumes under it
                    }
                    b.curMove = (int8_t)type;
                    if (type == 1) {
                        float wander = s.x;
                        if (wander <= 0) wander = spawnWander();
                        b.curWander = wander;
                        const bool here = s.datalong[1] != 0;
                        b.curCentreX = here ? c->x : b.respawnSet ? b.respawnX : c->homeX; b.curCentreY = here ? c->y : b.respawnSet ? b.respawnY : c->homeY;
                        b.nextIdleMove = nowMs + 1000; b.wanderSteps = 0;   // Initialize: first leg after 1 s
                    }
                }
                b.idleMoving = false; c->moving = false;
            } else if (type == 2 || type == 3) {   // 20 WAYPOINT / CYCLIC (datalong3: start point)
                const std::vector<WaypointNode>* path = spawnPath();
                if (!path) return fail();
                clearCurrent();
                const bool clear = s.datalong[3] != 0;
                if (clear) {
                    b.savedPath = nullptr; b.defaultMove = -1; b.curIsDefault = true;
                } else if (b.curMove != 2) {
                    // the default's path state waits underneath
                    b.savedPath = b.path; b.savedWp = b.wp; b.savedWpWaitUntil = b.wpWaitUntil; b.savedPathOnce = b.pathOnce;
                }
                // int_param is the start point and bool_param is repeat (MoveWaypoint)
                b.curMove = 2; b.path = path; b.idleMoving = false; b.wpWaitUntil = nowMs;
                b.wp = (int)(s.datalong[2] % path->size());
                b.pathOnce = !s.datalong[1];
            } else if (type == 6) {   // CHASE: the victim (bool) or the other party
                Entity* v = s.datalong[1] ? (c->victim ? entity(c->victim) : nullptr) : other;
                if (!v || v == c) return false;   // N7: no victim/target is a no-op upstream, not an abort
                if (!canAttack(*c, *v)) return fail();
                clearCurrent();
                b.chaseDist = s.x; b.chaseAngle = s.o;   // N9 remainders 17: MoveChase's distance/angle were dropped
                c->victim = c->target = v->guid; addThreat(*c, v->guid, 1);
            } else if (type == 7) {   // HOME: MoveTargetedHome clears to the default, then home
                clearCurrent();
                expireCurrentMove(b);
                b.idleMoving = true; b.idleX = c->homeX; b.idleY = c->homeY; b.movePoint = 0;
            } else if (type == 10) {   // FLEEING: from the victim (bool) or the other party, datalong3 ms
                Entity* v = s.datalong[1] ? (c->victim ? entity(c->victim) : nullptr) : other;
                if (!v || v == c) return false;   // N7: MoveFleeing with nobody to flee is a no-op
                clearCurrent();
                // N7: MoveFleeing is a plain timed flee from that unit - it used to run
                // fleeForAssistance, which flees the victim (failing with no victim at all),
                // seeks nobody but still says the flee text, and ignores the scripted duration.
                b.seekAssist = false; b.fleePause = false; b.fleeFrom = v->guid;
                const float a = std::atan2(c->y - v->y, c->x - v->x) + ((float)rng_.below(100) / 100.0f - 0.5f);
                b.fleeX = c->x + std::cos(a) * 30.0f;
                b.fleeY = c->y + std::sin(a) * 30.0f;
                b.fleeUntilMs = nowMs + (s.datalong[2] ? s.datalong[2] : kFleeDelay);
                c->target = 0;
                cancelSpellCast(*c, 35, nowMs);
            } else if (type == 11) {   // DISTRACT for datalong3 ms
                clearCurrent();
                c->distractMs = c->stunnedUntilMs = nowMs + s.datalong[2]; c->moving = false;
            } else if (type == 15) {   // FOLLOW the other party at x yards, angle o (MoveFollow)
                if (!other || other == c) return false;   // N7: no target is a no-op upstream
                // N7: command 20 follows any unit (93's escort follow is the hostile-checked one)
                // at the scripted distance/angle, not a fixed 1.5 yd behind a friendly target.
                clearCurrent();
                c->scriptFollowTarget = other->guid;
                c->scriptFollowAny = true;
                c->scriptFollowDist = s.x;
                c->scriptFollowAngle = s.o < 0 ? (float)rng_.below(628) / 100.0f : s.o;
            } else if (type == 19) {   // DISTANCING: keep x yd from the other party
                if (!other || other == c) return false;   // N7: no target is a no-op upstream
                // N7: the mana gate was inverted - upstream moves only while mana percent is at
                // or above int_param (int_param <= GetPowerPercent(MANA)), not at or below it.
                if (s.datalong[2] && c->maxPower && (uint64_t)std::max<int32_t>(0, c->power) * 100 < (uint64_t)s.datalong[2] * c->maxPower) return false;
                clearCurrent();
                const float dx = c->x - other->x, dy = c->y - other->y, d = std::hypot(dx, dy);
                const float want = s.x > 0 ? s.x : 10.0f;
                if (d < want) {
                    const float a = d > 0.1f ? std::atan2(dy, dx) : c->o;
                    b.idleMoving = true; b.movePoint = 0;
                    b.idleX = other->x + std::cos(a) * want; b.idleY = other->y + std::sin(a) * want;
                }
            } else if (type == 5) {   // CONFUSED (MoveConfused): wander within 4 yd of where it stands, walking
                b.chargeTarget = 0;
                b.scriptConfused = true; b.confuseX = c->x; b.confuseY = c->y;
                b.idleMoving = false; c->scriptFollowTarget = 0; c->moving = false;
            } else if (type == 18) {   // CHARGE (MoveCharge): datalong3 the extrapolation delay (a moving
                // player victim only upstream), datalong2 trigger the auto-attack on arrival
                Entity* v = target && target != c ? target : src && src != c ? src : nullptr;
                if (!v) return false;   // upstream: no target, no move, no abort
                b.scriptConfused = false;
                b.chargeTarget = v->guid; b.chargeAttack = s.datalong[1] != 0;
                b.idleMoving = false; c->scriptFollowTarget = 0;
            } else return fail();   // flight / point / assistance / patrol: no case in the upstream switch either (default: abort)
            return false;
        }
        case 56: {   // REMOVE_GUARDIANS (datalong: only that entry; 0: all its guardians, not pet/totems)
            if (!src) return fail();
            std::vector<uint64_t> gone;
            for (Entity& o : pool_)
                if (o.used && o.petOwner == src->guid && o.petKind == 2 && (!s.datalong[0] || o.entry == s.datalong[0])) gone.push_back(o.guid);
            for (uint64_t g : gone) if (Entity* o = entity(g)) despawnSummon(*o, nowMs);
            return false;
        }
        case 22: {   // SET_FACTION (0: the template's)
            if (!src || src->objType != 3) return fail();
            const CreatureTemplate* t = data_->creature(src->entry);
            src->faction = s.datalong[0] ? s.datalong[0] : (t ? t->faction : src->faction);
            setField(*src, kFieldFaction, src->faction);
            return false;
        }
        case 23: {   // MORPH_TO_ENTRY_OR_MODEL (datalong2 = 1: a model id)
            if (!src) return fail();
            uint32_t disp = 0;
            if (s.datalong[0] == 0) { const CreatureTemplate* t = data_->creature(src->entry); disp = t ? t->displayId : src->displayId; }
            else if (s.datalong[1]) disp = s.datalong[0];
            else if (const CreatureTemplate* t = data_->creature(s.datalong[0])) disp = t->displayId;
            if (disp) { src->displayId = disp; setField(*src, kFieldDisplay, disp); }
            return false;
        }
        case 24: {   // MOUNT_TO_ENTRY_OR_MODEL
            if (!src) return fail();
            uint32_t disp = 0;
            if (s.datalong[1]) disp = s.datalong[0];
            else if (const CreatureTemplate* t = data_->creature(s.datalong[0])) disp = t->displayId;
            src->mountDisplay = disp;
            setField(*src, kFieldMount, disp);
            return false;
        }
        case 26: {   // ATTACK_START
            if (!src || !target || !canAttack(*src, *target)) return fail();
            src->victim = src->target = target->guid;
            addThreat(*src, target->guid, 1);
            return false;
        }
        case 28: {   // STAND_STATE
            if (!src) return fail();
            src->standState = (uint8_t)s.datalong[0];
            setField(*src, kFieldBytes1, src->standState);
            return false;
        }
        case 29: {   // MODIFY_THREAT: datalong is the target type (8 = all attackers), x the percent (was: dataint, always 0 in the pack - every row a no-op)
            if (!src || src->objType != 3) return fail();
            Entity* who = s.datalong[0] == 8 ? nullptr : aiTarget(*src, target, (uint8_t)s.datalong[0], 0, 0, nullptr);
            for (int i = 0; i < src->threatCount; ++i)
                if (s.datalong[0] == 8 || (who && src->threat[i].who == who->guid))
                    src->threat[i].value = std::max<int32_t>(0, (int32_t)std::lround((float)src->threat[i].value * (100.0f + s.x) / 100.0f));
            return false;
        }
        case 31: return true;   // TERMINATE_SCRIPT (the rest of this action does not run)
        case 33: if (src && src->objType == 3) aiEnterEvade(*src, brain(*src, nowMs), nowMs); return false;   // ENTER_EVADE_MODE
        case 34: if (src) { src->homeX = s.x ? s.x : src->x; src->homeY = s.y ? s.y : src->y; src->homeZ = s.z ? s.z : src->z; } return false;
        case 35: {   // TURN_TO: datalong 1 faces the provided orientation (273 of 369 pack rows), 0 faces the target
            if (!src || !src->alive()) return fail();
            if (s.datalong[0] == 1) { src->o = s.o; src->moving = false; return false; }
            if (!target) return fail();
            src->o = std::atan2(target->y - src->y, target->x - src->x);
            return false;
        }
        case 39: {   // START_SCRIPT: one of datalong1-4 (dataint1-4 their chances)
            if (!src) return fail();
            uint32_t total = 0;
            for (int k = 0; k < 4; ++k) if (s.datalong[k]) total += (uint32_t)std::max(0, s.dataint[k]);
            uint32_t roll = total ? rng_.below(std::max<uint32_t>(100, total)) : 0, acc = 0;
            for (int k = 0; k < 4; ++k) {
                if (!s.datalong[k]) continue;
                acc += (uint32_t)std::max(0, s.dataint[k]);
                if (!total || roll < acc) { aiStartGeneric(*src, s.datalong[k], target, nowMs); break; }
            }
            return false;
        }
        case 41: {   // REMOVE_OBJECT (Map::ScriptCommand_RemoveObject): a creature or a game object source
            if (!src || (src->objType != 3 && src->objType != 5)) return fail();
            src->despawnMs = nowMs + 1;   // (a GO's spawn bookkeeping rides tickSummonedObjects)
            return false;
        }
        case 42: if (src && src->objType == 3) brain(*src, nowMs).meleeAttack = s.datalong[0] != 0; return false;
        case 43: if (src && src->objType == 3) brain(*src, nowMs).combatMovement = s.datalong[0] != 0; return false;
        case 44: {   // SET_PHASE (0 raw, 1 +, 2 -)
            if (!src || src->objType != 3) return fail();
            Brain& b = brain(*src, nowMs);
            if (s.datalong[1] == 1) b.phase = (uint8_t)std::min<uint32_t>(31, b.phase + s.datalong[0]);
            else if (s.datalong[1] == 2) b.phase = (uint8_t)(b.phase > s.datalong[0] ? b.phase - s.datalong[0] : 0);
            else b.phase = (uint8_t)std::min<uint32_t>(31, s.datalong[0]);
            return false;
        }
        case 45: {   // SET_PHASE_RANDOM
            if (!src || src->objType != 3) return fail();
            uint32_t ph[4], n = 0;
            for (int k = 0; k < 4; ++k) if (s.datalong[k]) ph[n++] = s.datalong[k];
            if (n) brain(*src, nowMs).phase = (uint8_t)std::min<uint32_t>(31, ph[rng_.below(n)]);
            return false;
        }
        case 46: {   // SET_PHASE_RANGE
            if (!src || src->objType != 3) return fail();
            brain(*src, nowMs).phase = (uint8_t)std::min<uint32_t>(31, randRange(rng_, s.datalong[0], std::max(s.datalong[0], s.datalong[1])));
            return false;
        }
        case 47: {   // FLEE (datalong = seek assistance: DoFleeToGetAssistance, else plain DoFlee away)
            if (!src || src->objType != 3) return fail();
            return fleeForAssistance(*src, brain(*src, nowMs), nowMs, s.datalong[0] != 0) ? false : fail();
        }
        case 48: {   // DEAL_DAMAGE
            if (!src || !target) return fail();
            const int32_t d = s.datalong[1] ? (int32_t)((int64_t)target->maxHp * s.datalong[0] / 100) : (int32_t)s.datalong[0];
            applyDamage(*src, *target, std::max(1, d), 0, 0, nowMs);
            return false;
        }
        case 50: if (src && src->objType == 3) callForHelp(*src, s.x, nowMs); return false;   // CALL_FOR_HELP
        case 52: {   // INVINCIBILITY (health floor)
            if (!src || src->objType != 3) return fail();
            brain(*src, nowMs).invincibleHp = s.datalong[1] ? (uint32_t)((uint64_t)src->maxHp * s.datalong[0] / 100) : s.datalong[0];
            return false;
        }
        case 55: {   // CREATURE_SPELLS: another spell list
            if (!src || src->objType != 3) return fail();
            Brain& b = brain(*src, nowMs);
            b.spells.clear();
            auto it = data_->spellLists.find(s.datalong[0]);
            if (it != data_->spellLists.end())
                for (const AISpellEntry& a : it->second) b.spells.push_back({&a, randRange(rng_, a.initMin, a.initMax)});
            b.castingDelay = 0;
            return false;
        }
        case 71: return false;   // RESPAWN_CREATURE (offline: spawns respawn on their own)
        case 72: {   // ASSIST_UNIT
            if (!src || !target || !target->victim) return fail();
            Entity* v = entity(target->victim);
            if (v && canAttack(*src, *v)) { src->victim = src->target = v->guid; addThreat(*src, v->guid, 1); }
            return false;
        }
        case 73: if (src) { src->victim = src->target = 0; src->threatCount = 0; } return false;   // COMBAT_STOP
        case 74: {   // ADD_AURA
            if (!target) return fail();
            const SpellInfo* si = data_->spellInfo(s.datalong[0]);
            if (si) castSpell(*target, si->id, target->guid, nullptr, nowMs, true, 0);
            return false;
        }
        case 75: {   // ADD_THREAT
            if (!src || !target || src->objType != 3) return fail();
            addThreat(*src, target->guid, std::max(1, (int32_t)s.x));
            return false;
        }
        // ---- batch B: what the event / gossip / quest / spell / object / waypoint scripts use
        case 6: {   // TELEPORT_TO: the SOURCE unit moves (a creature teleport used to move the player to its destination)
            if (!src) return fail();
            if (src->self) { teleport_ = Teleport{s.datalong[0], s.x, s.y, s.z, s.o, true}; return false; }
            if (src->objType != 3) return fail();
            src->x = s.x; src->y = s.y; src->z = s.z; src->o = s.o; src->moving = false;
            if (auto bit = brains_.find(src->guid); bit != brains_.end()) { bit->second.scriptMove = 0; bit->second.idleMoving = false; }
            emit(SimEvent::UnitField, src->guid, 0, 0, 0, 0, 0);   // (position resync rides the next update)
            return false;
        }
        case 9: {   // RESPAWN_GAMEOBJECT (datalong: its database guid, 0 = the target/source object;
            // datalong2: how long it stays, at least 5 s - Map::ScriptCommand_RespawnGameObject)
            if (!data_) return fail();
            uint32_t idx = 0;
            if (s.datalong[0]) {
                auto it = data_->goSpawnByGuid.find(s.datalong[0]);
                if (it == data_->goSpawnByGuid.end()) return fail();
                idx = it->second;
            } else if (target && target->objType == 5 && target->goSpawn >= 0) idx = (uint32_t)target->goSpawn;
            else if (src && src->objType == 5 && src->goSpawn >= 0) idx = (uint32_t)src->goSpawn;
            else return fail();
            if (idx >= data_->goSpawns.size()) return fail();
            const GoTemplate* gt = data_->gameObject(data_->goSpawns[idx].entry);
            if (gt && (gt->type == 0 || gt->type == 17)) return fail();   // a door or fishing node cannot be respawned this way
            // already spawned (enabled and not waiting out a respawn): upstream aborts, it does not refresh it
            if (idx < goEnabled_.size() && goEnabled_[idx] && !(idx < goRespawnAt_.size() && goRespawnAt_[idx] > nowMs))
                return fail();
            if (idx < goEnabled_.size()) { goEnabled_[idx] = 1; goRespawnAt_[idx] = 0; }
            updateGoActivation(nowMs, false);
            for (Entity& go : goPool_)
                if (go.used && go.goSpawn == (int32_t)idx) {
                    go.goLootState = 0;   // GO_READY
                    go.despawnMs = nowMs + std::max(5u, s.datalong[1]) * 1000u;
                    break;
                }
            return false;
        }
        case 13: {   // ACTIVATE_OBJECT (Map::ScriptCommand_ActivateGameObject): the unit user (source,
            // else target) uses the game object (target, else source) - GameObject::Use, not a state toggle
            Entity* user = src && src->objType != 5 ? src : target && target->objType != 5 ? target : nullptr;
            Entity* go = target && target->objType == 5 ? target : src && src->objType == 5 ? src : nullptr;
            if (!user || !go) return fail();
            scriptUseObject(*go, *user, nowMs);
            return false;
        }
        case 11: case 12: case 80: case 87: {   // OPEN_DOOR / CLOSE_DOOR / SET_GO_STATE / RESET_DOOR
            Entity* go = (s.command == 11 || s.command == 12) && s.datalong[0] ? objectBySpawnGuid(s.datalong[0])
                       : src && src->objType == 5 ? src : target && target->objType == 5 ? target : nullptr;
            if (!go) return fail();
            const uint8_t st = s.command == 11 ? 0 : s.command == 12 ? 1 : s.command == 80 ? (uint8_t)s.datalong[0] : 1;
            setObjectState(*go, st);
            if ((s.command == 11 || s.command == 12) && s.datalong[1])   // closes / opens again after datalong2 seconds
                doorTimers_.push_back({go->guid, (uint8_t)(st ? 0 : 1), nowMs + s.datalong[1] * 1000u});
            return false;
        }
        case 16: {   // PLAY_SOUND (datalong sound id, datalong2 flags: 1 only to target, 2 distance, 4 zone)
            if (!src) return fail();
            if ((s.datalong[1] & 1) && !(target && target->self)) return fail();   // (only-to-target needs a player target)
            if (s.datalong[0]) emit(SimEvent::PlaySound, src->guid, 0, s.datalong[0], (s.datalong[1] & 2) ? 1 : 0, 0, 0);
            return false;
        }
        case 17: {   // CREATE_ITEM (datalong count datalong2)
            Entity* pl = src && src->self ? src : target && target->self ? target : nullptr;
            if (!pl) return fail();
            addItemToPlayer(s.datalong[0], (uint16_t)std::max<uint32_t>(1, s.datalong[1]), nowMs);
            return false;
        }
        case 40: {   // REMOVE_ITEM
            Entity* pl = src && src->self ? src : target && target->self ? target : nullptr;
            if (!pl) return fail();
            removePlayerItems(s.datalong[0], std::min<uint32_t>(countPlayerItem(s.datalong[0]), std::max<uint32_t>(1, s.datalong[1])));
            return false;
        }
        case 25: {   // SET_RUN (Map::ScriptCommand_SetRun): the creature source or target, SetWalk(!run) -
            // N9 remainders 17: a target creature was ignored, and only the waypoint pace changed;
            // the walk/run mode now governs wander, path and scripted point movement alike
            Entity* c = src && src->objType == 3 ? src : target && target->objType == 3 ? target : nullptr;
            if (!c) return fail();
            Brain& b = brain(*c, nowMs);
            b.runMode = s.datalong[0] ? 1 : 0;
            b.pathRun = s.datalong[0] != 0;
            return false;
        }
        case 32: {   // TERMINATE_CONDITION (datalong: the condition; datalong2: its failed quest; datalong3 1: when not met)
            const bool met = conditionMet(s.datalong[0], target, source);
            if (met == (s.datalong[2] == 0)) {
                if (s.datalong[1]) failQuest(s.datalong[1]);
                return true;
            }
            return false;
        }
        case 60: {   // START_WAYPOINTS (datalong: 1 the spawn's path, 2 the entry's, 3 creature_movement_special; datalong2 start)
            if (!src || src->objType != 3 || !src->alive() || !data_) return fail();
            Brain& b = brain(*src, nowMs);
            const std::vector<WaypointNode>* path = nullptr;
            const uint32_t idx = (uint32_t)(src->guid & 0xFFFFFF);
            const SpawnExtra* sx = (!src->summoned && idx >= 1 && idx <= data_->spawnExtra.size()) ? &data_->spawnExtra[idx - 1] : nullptr;
            const uint32_t guidKey = s.dataint[0] > 0 ? (uint32_t)s.dataint[0] : sx ? sx->guid : 0;
            const uint32_t entryKey = s.dataint[1] > 0 ? (uint32_t)s.dataint[1] : src->entry;
            auto pick = [&](const std::unordered_map<uint32_t, std::vector<WaypointNode>>& m, uint32_t key) {
                auto it = m.find(key);
                return it == m.end() || it->second.empty() ? nullptr : &it->second;
            };
            if (s.datalong[0] == 1) path = pick(data_->waypointsByGuid, guidKey);
            else if (s.datalong[0] == 2) path = pick(data_->waypointsByEntry, entryKey);
            else if (s.datalong[0] == 3) path = pick(data_->waypointsSpecial, entryKey);
            else path = pick(data_->waypointsByGuid, guidKey) ? pick(data_->waypointsByGuid, guidKey) : pick(data_->waypointsByEntry, entryKey);
            if (!path) return fail();
            b.path = path;
            b.wp = (int)std::min<uint32_t>(s.datalong[1], (uint32_t)path->size() - 1);
            b.pathOnce = s.datalong[3] == 0;
            b.wpWaitUntil = nowMs + s.datalong[2];
            return false;
        }
        case 70: {   // FAIL_QUEST
            failQuest(s.datalong[0]);
            return false;
        }
        case 76: {   // SUMMON_OBJECT (datalong: the entry, datalong2: seconds it stays)
            if (!src || !data_ || !data_->gameObject(s.datalong[0])) return fail();
            const float x = (s.x != 0 || s.y != 0) ? s.x : src->x, y = (s.x != 0 || s.y != 0) ? s.y : src->y, z = (s.x != 0 || s.y != 0) ? s.z : src->z;
            summonObject(s.datalong[0], x, y, z, s.o, s.datalong[1] ? s.datalong[1] * 1000u : 0u, nowMs);
            return false;
        }
        case 81: {   // DESPAWN_GAMEOBJECT (datalong: database guid, or the source / target object)
            Entity* go = s.datalong[0] ? objectBySpawnGuid(s.datalong[0]) : src && src->objType == 5 ? src : target && target->objType == 5 ? target : nullptr;
            if (!go) return fail();
            go->despawnMs = nowMs + std::max<uint32_t>(1, s.datalong[1] * 1000u);
            return false;
        }
        case 84: if (src && src->objType == 3) setGossipMenu(src->guid, s.datalong[0]); return false;   // SET_GOSSIP_MENU
        case 88: {   // SET_COMMAND_STATE (vMaNGOS: Creature::HandlePetCommand)
            if (!src || src->objType != 3 || !src->petOwner) return false;
            Entity* owner = entity(src->petOwner);
            if (!owner) return false;   // HandlePetCommand is inert without a charmer / owner.
            switch (s.datalong[0]) {
                case 0:   // COMMAND_STAY (P4: the stay spot is where it stands now; it returns there)
                    src->petCommand = 0;
                    src->petStaySet = true; src->petStayX = src->x; src->petStayY = src->y; src->petStayZ = src->z;
                    return false;
                case 1:   // COMMAND_FOLLOW
                    stopAttack(*src, nowMs);
                    src->petCommand = 1;
                    src->petStaySet = false;
                    return false;
                case 2:   // COMMAND_ATTACK
                    if (!target || !target->alive() || !canAttack(*owner, *target) || !canAttack(*src, *target)) return false;
                    src->petCommand = 2;
                    startAttack(*src, target->guid, nowMs);
                    return false;
                case 3:   // COMMAND_DISMISS (hunter pets are dismissed by their cast-time spell)
                    if (!src->petHunter) despawnSummon(*src, nowMs);
                    return false;
                default:
                    return false;
            }
        }
        case 89: {   // PLAY_CUSTOM_ANIM (vMaNGOS: prefer a GameObject target, else the source)
            Entity* go = target && target->objType == 5 ? target : src && src->objType == 5 ? src : nullptr;
            if (!go) return fail();
            emit(SimEvent::GameObjectCustomAnim, go->guid, 0, s.datalong[0], 0, 0, 0);
            return false;
        }
        case 90: {   // START_SCRIPT_ON_GROUP (one script id, run for source and its loaded group)
            if (!src || !data_ || !(src->self || src->bot || src->objType == 3)) return fail();
            const uint32_t roll = rng_.below(100) + 1;
            uint64_t sum = 0;
            uint32_t scriptId = 0;
            for (int k = 0; k < 4; ++k) {
                if (!s.datalong[k]) continue;
                const uint32_t chance = (uint32_t)std::max(0, s.dataint[k]);
                if (roll > sum && roll <= sum + chance) { scriptId = s.datalong[k]; break; }
                sum += chance;
            }
            if (!scriptId) return fail();

            std::vector<uint64_t> sources{src->guid};
            if (src->objType == 3) {
                for (Entity* member : groupMembersOf(*src)) if (member->guid != src->guid) sources.push_back(member->guid);
            } else if (src->self || src->bot) {
                if (player_ && player_->guid != src->guid) sources.push_back(player_->guid);
                for (Entity* member : bots_) if (member && member->guid != src->guid) sources.push_back(member->guid);
            }
            const uint64_t targetGuid = target ? target->guid : 0;
            for (uint64_t guid : sources) {
                Entity* member = entity(guid);
                Entity* scriptTarget = targetGuid ? entity(targetGuid) : nullptr;
                if (member) runDbScript(1, scriptId, member, scriptTarget, nowMs);
            }
            return false;
        }
        case 93: {   // FOLLOW_ESCORT (vMaNGOS: a regular creature follows a non-hostile unit)
            if (!src || src->objType != 3 || src->petOwner || src->charmedBy) return fail();
            if (!s.datalong[0]) { src->scriptFollowTarget = 0; src->scriptFollowAny = false; return false; }
            if (!src->alive() || !target || !(target->self || target->bot || target->objType == 3) ||
                target == src || !target->alive() || hostileTowards(*src, *target)) return fail();
            src->scriptFollowTarget = target->guid;
            src->scriptFollowAny = false; src->scriptFollowDist = 2.0f; src->scriptFollowAngle = 3.14159265f;   // PET_FOLLOW_DIST, behind
            return false;
        }
        case 91:   // LOAD_CREATURE_SPAWN (datalong: database spawn guid, datalong2: include its creature group)
            return loadCreatureSpawn(s.datalong[0], s.datalong[1] != 0, nowMs) ? false : fail();
        case 27: {   // UPDATE_ENTRY (batch L, Creature::UpdateEntry): another template - name, model, faction, gossip flags
            if (!src || src->objType != 3 || !data_) return fail();
            if (!data_->creature(s.datalong[0])) return fail();
            updateCreatureEntry(*src, s.datalong[0]);
            return false;
        }
        case 30: {   // SEND_TAXI_PATH (batch L): the player flies that TaxiPath
            Entity* pl = target && target->self ? target : src && src->self ? src : nullptr;
            if (!pl) return fail();
            activateTaxiPath(s.datalong[0], nowMs);
            return false;
        }
        case 49: if (src && src->objType == 3 && src->alive()) {   // ZONE_COMBAT_PULSE (SetInCombatWithZone, initial)
            if (inst_.map) zoneCombatPulse(*src, true);
            else naxxZone(*src);
            if (!src->victim) if (Entity* v = entity(highestThreatTarget(*src))) src->victim = src->target = v->guid;
        } return false;
        case 57: case 58: {   // ADD_SPELL_COOLDOWN / REMOVE_SPELL_COOLDOWN (batch L; datalong spell, datalong2 seconds)
            Entity* u = target ? target : src;
            if (!u) return fail();
            UnitSpellState& st = spellState(*u);
            if (s.command == 57) st.cooldownEnd[s.datalong[0]] = nowMs + s.datalong[1] * 1000u;
            else st.cooldownEnd.erase(s.datalong[0]);
            return false;
        }
        case 59: if (src && src->objType == 3) { src->reactState = (uint8_t)std::min<uint32_t>(s.datalong[0], 2); if (!src->reactState) { src->victim = src->target = 0; src->threatCount = 0; } } return false;   // SET_REACT_STATE (batch L)
        case 37:   // SET_INST_DATA (datalong the type, datalong2 the value, datalong3: 0 set, 1 add, 2 subtract) - the Kalimdor dungeons
            if (scriptedMap(currentMap()) || currentMap() == 469) {   // (and Blackwing Lair's: Grethok starts Razorgore's event)
                const uint32_t cur = instData(s.datalong[0]);
                const uint32_t v = s.datalong[2] == 1 ? cur + s.datalong[1] : s.datalong[2] == 2 ? (cur > s.datalong[1] ? cur - s.datalong[1] : 0) : s.datalong[1];
                setInstData(s.datalong[0], v, nowMs);
            }
            return false;
        case 92: {   // START_SCRIPT_ON_ZONE: run generic script datalong for every player in zone datalong2 (was: cast spell datalong on the player)
            if (s.datalong[1] && zoneId != s.datalong[1]) return false;
            if (player_ && player_->alive()) runDbScript(1, s.datalong[0], player_, target, nowMs);
            for (Entity* bt : bots_) if (bt && bt->alive()) runDbScript(1, s.datalong[0], bt, target, nowMs);
            return false;
        }
        case 85: if (src && src->objType == 3 && src->alive()) sendScriptEvent(*src, s.datalong[0], s.datalong[1], target, nowMs);
                 if (kdMap(currentMap())) kdScriptEvent(src, target, nowMs);   // SEND_SCRIPT_EVENT (OnScriptEventHappened)
                 else if (!inst_.map && src && src->objType == 3 && (src->entry == 14531 || src->entry == 14536)) staveBegin(*src, nowMs);   // (Artorius, Nelson)
                 if (src && src->objType == 3 && src->entry == 16230 && s.datalong[0] == 7166 && !s.datalong[1])
                     scourgeRitual(*src, target && target->self ? target : player_, nowMs);   // (Cultist Engineer: 8 runes -> Shadow of Doom)
                 return false;   // SEND_SCRIPT_EVENT (OnScriptEventHappened)
        case 61: case 62: case 63: case 64: case 65: case 66: case 68: case 69:
            return mapEventCommand(s, src, target, nowMs) ? fail() : false;   // scripted map events (offline_map_events.cpp)
        case 19: {   // SET_EQUIPMENT: datalong reset to the template's; dataint 1-3 the main hand, off hand, ranged item (-1: keep)
            if (!src || src->objType != 3) return fail();
            if (s.datalong[0]) {
                const auto ce = data_->creatureEquipment.find(src->entry);
                loadEquipment(*src, ce != data_->creatureEquipment.end() ? ce->second : 0);
            } else
                for (int k = 0; k < 3; ++k) if (s.dataint[k] >= 0) setVirtualItem(*src, k, (uint32_t)s.dataint[k]);
            sendVirtualItems(*src);
            return false;
        }
        case 78: {   // JOIN_CREATURE_GROUP: the source joins the target's group (x: distance, o: angle, datalong: options)
            if (!src || src->objType != 3 || !target || target->objType != 3) return fail();
            joinCreatureGroup(*src, *target, s.x, s.o, s.datalong[0]);
            return false;
        }
        case 79:   // LEAVE_CREATURE_GROUP
            if (!src || src->objType != 3) return fail();
            leaveCreatureGroup(*src);
            return false;
        case 86: {   // SET_PVP (Player::UpdatePvP): the player's PvP flag, UNIT_FLAG_PVP
            Entity* pl = target && target->self ? target : src && src->self ? src : nullptr;
            if (!pl) return fail();
            if (s.datalong[0]) pl->unitFlags |= 0x1000u; else pl->unitFlags &= ~0x1000u;
            setField(*pl, kFieldUnitFlags, pl->unitFlags);
            return false;
        }
        case 82: {   // LOAD_GAMEOBJECT_SPAWN (datalong: its database guid): a disabled spawn too (Map::LoadGameObjectSpawn)
            if (!data_) return fail();
            auto it = data_->goSpawnByGuid.find(s.datalong[0]);
            if (it == data_->goSpawnByGuid.end()) return fail();
            if (it->second < goEnabled_.size()) { goEnabled_[it->second] = 1; goRespawnAt_[it->second] = 0; }
            if (!objectBySpawnGuid(s.datalong[0])) updateGoActivation(nowMs, false);
            return false;
        }
        case 51: {   // SET_SHEATH (datalong: SheathState 0 unarmed, 1 melee, 2 ranged; Unit::SetSheath)
            if (!src || (src->objType != 3 && src->objType != 4)) return fail();
            if (s.datalong[0] < 3) {
                src->sheathState = (uint8_t)s.datalong[0];
                setField(*src, kFieldBytes2, src->sheathState);
            }
            return false;
        }
        case 77:   // SET_FLY (datalong bool; Unit::SetFly: MOVEFLAG_FLYING - the movement spline, the
                   // create block and the facing packet carry it, and the ground snap lets go)
            if (!src || (src->objType != 3 && src->objType != 4)) return fail();
            src->scriptFly = s.datalong[0] != 0;
            return false;
        case 54:   // SET_SERVER_VARIABLE (datalong index, datalong2 value; ObjectMgr::SetSavedVariable)
            savedVariables_[s.datalong[0]] = s.datalong[1];
            return false;
        case 38: {   // SET_INST_DATA64 (datalong field, datalong2 data, datalong3: 0 raw, 1 the source's guid)
            // vMaNGOS aborts on a map with no instance script; the store itself is keyed by map and the
            // readers (target types 12/15) only ask inside instances, so it is kept wherever it runs.
            if (s.datalong[2] == 1) {
                if (!src) return fail();
                setInstData64(s.datalong[0], src->guid);
            } else if (s.datalong[2] == 0) setInstData64(s.datalong[0], s.datalong[1]);
            return false;
        }
        case 21: {   // SET_ACTIVE_OBJECT (datalong bool): an active object stays loaded and updating
                     // outside the player's grids (the grid unload lock); keepFar is that here. No pack
                     // rows use it. Clearing it also clears a script walker's keepFar - the same switch.
            Entity* c = src && src->objType == 3 ? src : target && target->objType == 3 ? target : nullptr;
            if (!c) return fail();
            c->keepFar = s.datalong[0] != 0;
            return false;
        }
        case 53:   // GAME_EVENT (datalong event id, datalong2 start, datalong3 overwrite - not modelled:
                   // starting a running event and stopping a stopped one are already no-ops here)
            if (s.datalong[1]) startScriptedEvent((uint16_t)s.datalong[0], nowMs);
            else stopScriptedEvent((uint16_t)s.datalong[0], nowMs);
            return false;
        case 36:
            return false;   // meeting stone (the looking-for-group queue: there is no one else to group with offline)
        default:
            return false;   // (not ported: see PARITY_GAPS.md)
    }
}

void World::sendScriptEvent(Entity& creature, uint32_t eventId, uint32_t data, Entity* invoker, uint32_t nowMs) {
    if (creature.objType != 3 || !data_ || !data_->hasCreatureAI) return;
    auto it = brains_.find(creature.guid);   // (not brain(): it could add one while a tick is walking them)
    if (it == brains_.end()) return;
    heardScriptEvent_ = eventId; heardScriptData_ = data;
    aiEventsOf(creature, it->second, EV_SCRIPT, invoker, nowMs);
    heardScriptEvent_ = ~0u; heardScriptData_ = 0;
}

void World::aiSay(Entity& e, int32_t textId, int chatType, Entity* target) {
    if (!data_ || textId <= 0) return;
    auto it = data_->texts.find((uint32_t)textId);
    if (it == data_->texts.end()) return;
    const int type = chatType >= 0 ? chatType : it->second.chatType;
    if (it->second.sound) emit(SimEvent::PlaySound, e.guid, 0, it->second.sound, 0, 0, 0);   // DoScriptText: PlayDirectSound (zone types: to the map)
    emit(SimEvent::MonsterChat, e.guid, target ? target->guid : 0, (uint32_t)textId, type, 0, 0);
    if (it->second.emote) emit(SimEvent::Emote, e.guid, 0, it->second.emote, 0, 0, 0);
}

// ---------------------------------------------------------------- assistance, fleeing
// Creature::CanRespondToCallForHelpAgainst
bool World::respondsToCallForHelp(const Entity& helper, const Entity& enemy) const {
    const FactionTpl* f = data_ ? data_->factionTpl(helper.faction) : nullptr;
    if (!f || !(f->flags & 0x1) || (f->flags & 0x400)) return false;   // RESPOND_TO_CALL_FOR_HELP, not FLEE_FROM_CALL_FOR_HELP
    const CreatureAIInfo* ai = data_->creatureAIInfo(helper.entry);
    if (ai && (ai->flagsExtra & EX_NO_ASSIST)) return false;
    if (helper.reactState == 0) return false;              // REACT_PASSIVE never answers
    const UnitSpellState* st = spellStateIf(helper);
    if (st && st->pacified) return false;                  // IsTempPacified
    auto it = brains_.find(helper.guid);
    if (it != brains_.end() && it->second.evading) return false;   // IsInEvadeMode
    // remainders 23 (N2): prevent the player being stuck in combat with a creature out of
    // visibility radius - a helper further than the continent visibility distance (100 yd,
    // 2D centre distance less bounding radii, IsWithinVisibilityDistanceOf) from a
    // player-owned enemy does not answer, except in a dungeon (IsDungeon). The call itself
    // can reach that far when the caller was kited away from its victim or a script calls
    // with a big radius; the helper used to join from beyond sight of the player.
    const bool playerEnemy = enemy.self || enemy.bot ||
        ((enemy.petOwner || enemy.charmedBy) &&
         [&] { const Entity* o = entity(enemy.petOwner ? enemy.petOwner : enemy.charmedBy); return o && (o->self || o->bot); }());
    if (playerEnemy && !(data_ && data_->isInstance(currentMap()))) {
        const float d = std::hypot(helper.x - enemy.x, helper.y - enemy.y) - helper.boundingRadius - enemy.boundingRadius;
        if (d > 100.0f) return false;   // DEFAULT_VISIBILITY_DISTANCE
    }
    return true;
}

// Creature::CanBeTargetedByCallForHelp (CanAssistTo = this + CanRespondToCallForHelpAgainst, checked by callers
// that want an attacker rather than a fleer). Line of sight to the caller is the range checks'
// (AnyAssistCreatureInRangeCheck / CallOfHelpCreatureInRangeDo), not CanAssistTo's, so the delayed-assistance
// recheck passes checkLos = false.
bool World::canAssistTo(const Entity& helper, const Entity& friendE, const Entity& enemy, bool checkFaction, bool checkLos) const {
    if (&helper == &friendE || !helper.used || !helper.alive() || helper.objType != 3 || helper.summoned || helper.petOwner) return false;
    const FactionTpl* f = data_ ? data_->factionTpl(helper.faction) : nullptr;
    if (!f || !(f->flags & (0x1 | 0x400))) return false;
    if (helper.victim) return false;                       // already in combat
    auto bit = brains_.find(helper.guid);
    if (bit != brains_.end() && bit->second.inCombat) return false;
    if (helper.unitFlags & (0x2u | 0x02000000u)) return false;   // SPAWNING / NOT_SELECTABLE
    if (hasAuraTypeRaw(helper, 18)) return false;          // invisible helpers do not answer (m_invisibilityMask)
    const UnitSpellState* st = spellStateIf(helper);
    if (st && st->stunned) return false;
    if (helper.faction != friendE.faction && (checkFaction || !factionFriendly(helper.faction, friendE.faction))) return false;
    if (factionFriendly(helper.faction, enemy.faction)) return false;   // neutral creatures can respond too
    if (checkLos && !lineOfSight(helper, friendE)) return false;   // it must see the one calling
    if (!enemy.alive() || enemy.hidden || unitImmune(helper, enemy)) return false;   // IsTargetableBy
    return true;
}

// Creature::CallAssistance: the same faction within 10 yd joins after 1.5 s (only creatures with a call_for_help_range)
void World::callAssistance(Entity& e, Brain& b, uint32_t nowMs) {
    if (!g_socialAggro || b.calledAssist || !e.victim || e.petOwner) return;   // (the player's switch; pets/charmed never call)
    const CreatureAIInfo* ai = data_->creatureAIInfo(e.entry);
    if (!ai || ai->callForHelp <= 0) return;
    b.calledAssist = true;
    Entity* v = entity(e.victim);
    if (!v) return;
    b.assistList.clear();
    for (Entity& o : pool_)
        if (o.used && canAssistTo(o, e, *v, true) && respondsToCallForHelp(o, *v) && dist3e(e, o) <= kAssistRadius) b.assistList.push_back(o.guid);
    if (!b.assistList.empty()) { b.assistAtMs = nowMs + kAssistDelay; b.assistVictim = v->guid; }
}

// Creature::CallForHelp(radius): friends answer (or flee from it, faction flag 0x400)
void World::callForHelp(Entity& e, float radius, uint32_t nowMs) {
    if (radius <= 0 || !e.victim || e.petOwner) return;   // pets/charmed never call
    Entity* v = entity(e.victim);
    if (!v) return;
    for (Entity& o : pool_) {
        if (!o.used || dist3e(e, o) > radius || !canAssistTo(o, e, *v, false)) continue;
        if (respondsToCallForHelp(o, *v) && canAttack(o, *v)) {
            o.victim = o.target = v->guid;
            addThreat(o, v->guid, 1);
        } else if (const FactionTpl* f = data_->factionTpl(o.faction); f && (f->flags & 0x400) && dist3e(o, *v) < 10.0f) {
            // CanFleeFromCallForHelpAgainst: only a creature on its random wander (not a script's point, not
            // already fleeing), not rooted, and the enemy within 10 yd; MoveAwayFromTarget puts it 10 yd from
            // the enemy, not 10 yd further from where it stands
            const UnitSpellState* ost = spellStateIf(o);
            Brain& ob = brain(o, nowMs);
            if ((ost && ost->rooted) || ob.idleMoving || ob.scriptMove || ob.path || ob.fleeUntilMs > nowMs) continue;
            const float a = std::atan2(o.y - v->y, o.x - v->x);
            ob.idleMoving = true;
            ob.idleX = v->x + std::cos(a) * 10.0f;
            ob.idleY = v->y + std::sin(a) * 10.0f;
        }
    }
}

// Creature::DoFlee / DoFleeToGetAssistance: seek = to the nearest friend that can help within 30 yd (and
// CallAssistance on arrival), else 7 s timed fleeing away from the enemy. Neither happens under
// SPELL_AURA_PREVENTS_FLEEING (92, Curse of Recklessness) or feign death / possessed / distracted / confused.
bool World::fleeForAssistance(Entity& e, Brain& b, uint32_t nowMs, bool seek) {
    Entity* v = e.victim ? entity(e.victim) : nullptr;
    if (!v) return false;
    const UnitSpellState* st = spellStateIf(e);
    if (st && st->confused) return false;
    if (hasAuraTypeRaw(e, 92)) return false;
    if (e.standState == 7 || e.guid == steered_ || e.distractMs > nowMs) return false;
    Entity* helper = nullptr;
    if (seek) {
        float bd = kFleeAssistRadius;
        for (Entity& o : pool_) {
            // NearestAssistCreatureInCreatureRangeCheck: CanAssistTo, which includes answering the call -
            // a creature that flees from calls for help is not a helper to run to
            if (!o.used || !canAssistTo(o, e, *v, true) || !respondsToCallForHelp(o, *v)) continue;
            const float d = dist3e(e, o);
            if (d < bd) { bd = d; helper = &o; }
        }
    }
    if (helper) {
        b.seekAssist = true;
        b.fleeX = helper->x; b.fleeY = helper->y;
    } else {
        b.seekAssist = false;
        const float a = std::atan2(e.y - v->y, e.x - v->x) + ((float)rng_.below(100) / 100.0f - 0.5f);
        b.fleeX = e.x + std::cos(a) * 30.0f;
        b.fleeY = e.y + std::sin(a) * 30.0f;
    }
    b.fleePause = false;
    b.fleeFrom = v->guid;
    // the 7 s delay is the timed flee's; running to a friend ends on arrival (30 s here only as a stuck guard)
    b.fleeUntilMs = nowMs + (helper ? 30000u : kFleeDelay);
    e.target = 0;   // ModConfuseSpell: a fleeing creature drops its target selection (the victim stays)
    cancelSpellCast(e, 35, nowMs);
    aiSay(e, (int32_t)kFleeText, -1, v);
    return true;
}

// ---- batch A: line of sight and chasing around what stands between (vMaNGOS: vmaps LOS, mmaps paths)
bool World::lineOfSight(const Entity& a, const Entity& b) const {
    if (!losFn || &a == &b) return true;
    if (std::fabs(a.x - b.x) + std::fabs(a.y - b.y) < 2.0f) return true;
    return losFn(a.x, a.y, a.z + 1.6f, b.x, b.y, b.z + 1.6f);
}

void World::recordTrail(const Entity& e) {
    const int slot = e.self ? 0 : (e.bot && e.botIndex >= 0 && e.botIndex < kMaxGroup) ? 1 + e.botIndex : -1;
    if (slot < 0) return;
    Trail& t = trails_[(size_t)slot];
    if (t.n) {
        const int last = (t.head + 31) % 32;
        if (std::hypot(e.x - t.x[last], e.y - t.y[last]) < 3.0f) return;
    }
    t.x[t.head] = e.x; t.y[t.head] = e.y; t.z[t.head] = e.z;
    t.head = (t.head + 1) % 32;
    t.n = std::min(32, t.n + 1);
}

// A straight step from e to (x, y) the walls allow (findPath's pass test): a path point within
// reach is only skipped when the way on from where e actually stands is open - skipping the
// doorway point from just short of it, below the opening, left pets and charmed creatures
// grinding on the wall beside the door forever (the re-search handed back the same path).
static bool pathStepOpen(const World& w, const Entity& e, float x, float y) {
    if (!w.wallFn) return true;
    float tx = x, ty = y;
    return !w.wallFn(e.x, e.y, e.z, &tx, &ty) || std::hypot(tx - x, ty - y) < 0.3f;
}

void World::chaseTo(Entity& e, Entity& t, uint32_t nowMs, float reach) {
    const bool creature = e.objType == 3 && !e.bot && !e.self && !e.petOwner;
    ChaseState& cs = chase_[e.guid];
    const float bx = e.x, by = e.y;
    bool walked = false;
    if (pathFn && !e.flying && !e.scriptFly) {   // with a walking map, as vMaNGOS chases (a flyer flies straight: PathFinder CanFly): the path to where the target is; sight only matters in reach
        if (cs.target != t.guid) { cs.target = t.guid; cs.nav = NavFollow(); cs.seenNextMs = 0; cs.nextMs = 0; }
        const bool inReach = std::hypot(t.x - e.x, t.y - e.y) <= reach;
        if (inReach && nowMs >= cs.seenNextMs) { cs.seenNextMs = nowMs + 250; cs.seen = lineOfSight(e, t); }
        if (inReach && cs.seen) { moveToward(e, t.x, t.y, nowMs, reach); walked = true; }
        else walked = navStep(e, t.x, t.y, t.z, cs.nav, nowMs, 0.05f);
    }
    // where to without one: decided four times a second (line of sight costs: the buildings in between)
    if (!walked && (nowMs >= cs.nextMs || cs.target != t.guid)) {
        cs.nextMs = nowMs + 250;
        cs.target = t.guid;
        cs.direct = cs.seen = lineOfSight(e, t);
        cs.x = t.x; cs.y = t.y;
        if (!cs.direct) {   // the newest footstep of the target it can see (the way the target came round the wall)
            const int slot = t.self ? 0 : (t.bot && t.botIndex >= 0 && t.botIndex < kMaxGroup) ? 1 + t.botIndex : -1;
            bool found = false;
            if (slot >= 0) {
                const Trail& tr = trails_[(size_t)slot];
                for (int k = 1; k <= tr.n && !found; ++k) {
                    const int i = (tr.head - k + 64) % 32;
                    if (!losFn || losFn(e.x, e.y, e.z + 1.6f, tr.x[i], tr.y[i], tr.z[i] + 1.6f)) {
                        if (std::hypot(tr.x[i] - e.x, tr.y[i] - e.y) < 1.0f) break;   // (there already: straight on)
                        cs.x = tr.x[i]; cs.y = tr.y[i]; found = true;
                    }
                }
            }
            if (!found && wallFn) {   // batch G: no footstep it can see - a way round the walls (once a second)
                if ((nowMs >= cs.pathMs || cs.pathAt >= cs.path.size()) && pathBudgetOk(nowMs)) {   // (one search a world step at most, and only while the last ones were cheap)
                    cs.path = timedFindPath(e.x, e.y, e.z, t.x, t.y, nowMs);
                    cs.pathMs = nowMs + (cs.path.empty() ? 5000 : 1000);   // (no way found: not again for 5 s, it goes straight on)
                    cs.pathAt = 0;
                }
                while (cs.pathAt < cs.path.size() && std::hypot(cs.path[cs.pathAt].first - e.x, cs.path[cs.pathAt].second - e.y) < 1.2f &&
                       pathStepOpen(*this, e, cs.pathAt + 1 < cs.path.size() ? cs.path[cs.pathAt + 1].first : t.x,
                                    cs.pathAt + 1 < cs.path.size() ? cs.path[cs.pathAt + 1].second : t.y)) ++cs.pathAt;
                if (cs.pathAt < cs.path.size()) { cs.x = cs.path[cs.pathAt].first; cs.y = cs.path[cs.pathAt].second; found = true; }
            }
            if (!found) cs.direct = true;   // (nothing better: straight on, the walls slide it)
        }
    }
    if (!walked) {
        if (cs.direct) { cs.x = t.x; cs.y = t.y; cs.path.clear(); }
        moveToward(e, cs.x, cs.y, nowMs, cs.direct ? reach : 0.5f);
    }
    if (e.scriptFly || !canWalkE(e)) moveZToward(e, t.z);   // vertical pursuit (CanFly / water only)
    if (!creature) return;
    // parity audit N6: unreachable target (Creature::Update). Upstream asks the chase generator
    // whether its path reaches the victim; offline the proxy is a chase making no progress while
    // still away from it. The timer accumulates only while that holds: past 3 s the creature is
    // in evade mode (IsEvadeBecauseTargetNotReachable - AI paused, health regen runs, untargetable),
    // past 24 s it EnterEvadeMode. It used to evade outright at 8 s with none of that. Exempt:
    // NO_UNREACHABLE_EVADE, a player-charmed creature, and (by never chasing) a distance caster.
    Brain& b = brain(e, nowMs);
    const CreatureAIInfo* cai = data_ ? data_->creatureAIInfo(e.entry) : nullptr;
    const float moved = std::hypot(e.x - bx, e.y - by);
    if (e.charmedBy || (cai && (cai->flagsExtra & EX_NO_UNREACHABLE_EVADE)) ||
        moved > 0.05f || std::hypot(t.x - e.x, t.y - e.y) <= reach + 1.0f) {
        b.unreachableMs = 0;
    } else if (b.lastChaseMs && nowMs > b.lastChaseMs && nowMs - b.lastChaseMs <= 1000) {
        b.unreachableMs += nowMs - b.lastChaseMs;
    } else if (!b.unreachableMs) {
        b.unreachableMs = 1;   // the first stuck step: the clock is running
    }
    b.lastChaseMs = nowMs;
    if (b.unreachableMs > 24000) { b.unreachableMs = 0; chase_.erase(e.guid); aiEnterEvade(e, b, nowMs); }
}

void World::moveAround(Entity& e, float tx, float ty, float tz, uint32_t nowMs, float stopAt) {
    WalkState& w = walk_[e.guid];
    if (std::hypot(w.tx - tx, w.ty - ty) > 0.5f) { w = WalkState(); w.tx = tx; w.ty = ty; }   // a new goal: a new way
    if (pathFn && !e.flying && !e.scriptFly && std::hypot(tx - e.x, ty - e.y) > stopAt && navStep(e, tx, ty, tz, w.nav, nowMs, stopAt)) return;
    const bool sees = !losFn || losFn(e.x, e.y, e.z + 1.6f, tx, ty, tz + 1.6f);
    if (sees || !wallFn) { w.path.clear(); w.at = 0; moveToward(e, tx, ty, nowMs, stopAt); return; }
    if ((nowMs >= w.pathMs || w.at >= w.path.size()) && pathBudgetOk(nowMs)) {
        w.path = timedFindPath(e.x, e.y, e.z, tx, ty, nowMs);
        w.pathMs = nowMs + (w.path.empty() ? 5000 : 1000);
        w.at = 0;
    }
    while (w.at < w.path.size() && std::hypot(w.path[w.at].first - e.x, w.path[w.at].second - e.y) < 1.2f &&
           pathStepOpen(*this, e, w.at + 1 < w.path.size() ? w.path[w.at + 1].first : tx,
                        w.at + 1 < w.path.size() ? w.path[w.at + 1].second : ty)) ++w.at;
    if (w.at < w.path.size()) moveToward(e, w.path[w.at].first, w.path[w.at].second, nowMs, 0.5f);
    else moveToward(e, tx, ty, nowMs, stopAt);   // (no way found: straight on, the walls slide it)
}

bool World::navStep(Entity& e, float tx, float ty, float tz, NavFollow& nf, uint32_t nowMs, float stopAt) {
    if (nowMs < nf.noMapMs) return false;
    const bool moved = std::hypot(tx - nf.tx, ty - nf.ty) > 1.0f;
    // the path is walked and ends short of the target (the way is shut, or the smoothing stopped early): search from here
    const auto shortOf = [&] { return std::hypot(nf.path.back()[0] - tx, nf.path.back()[1] - ty) > 1.5f; };
    if ((nf.path.empty() || moved || (nf.at >= nf.path.size() && shortOf())) && nowMs >= nf.nextMs && navSearches_ < 8) {
        const SimCost::Timer timed(cost, SimCost::Paths);
        ++navSearches_;
        const float from[3] = {e.x, e.y, e.z}, to[3] = {tx, ty, tz};
        if (!pathFn(from, to, nf.path, &nf.complete)) {
            nf.path.clear();
            nf.noMapMs = nowMs + 1000;
            return false;
        }
        // (ChaseMovementGenerator's check timer; a search that leads nowhere is not repeated for a second)
        const bool nowhere = nf.path.size() < 2 || std::hypot(nf.path.back()[0] - e.x, nf.path.back()[1] - e.y) < 1.0f;
        nf.nextMs = nowMs + (nowhere ? 1000 : 100);
        nf.tx = tx; nf.ty = ty;
        nf.at = 1;   // (the first point is where it stands)
    }
    if (nf.path.empty()) return false;   // (no search this step: move as without a map)
    const float step = e.speed * ((float)kSimStepMs / 1000.0f) * stepMul_;
    while (nf.at < nf.path.size() && std::hypot(nf.path[nf.at][0] - e.x, nf.path[nf.at][1] - e.y) < std::max(0.6f, step)) ++nf.at;
    if (nf.at < nf.path.size()) moveToward(e, nf.path[nf.at][0], nf.path[nf.at][1], nowMs, 0.05f);
    else if (nf.complete && !shortOf()) moveToward(e, tx, ty, nowMs, stopAt);
    else { e.moving = false; e.netMoveSpeed = 0; }   // (the way ends here: as far as it can get)
    return true;
}

// batch G: A* on a 2 yd grid around the two points (up to 32 yd out), the steps between cells checked with the client's
// collision (wallFn) - a way round a wall or through a door the target's footsteps don't show. Bounded: 900 cells.
// The searches cost real time on the console (every step asks the client's collision: Booty Bay's 700 ms a search made the world
// run at 1 frame a second with a dozen creatures chasing round its houses): one a world step, and after each the next waits
// eight times as long as it took, so the searches never take more than a ninth of the time.
bool World::pathBudgetOk(uint32_t nowMs) const { return pathSearches_ < 1 && nowMs >= pathCooldownMs_; }

std::vector<std::pair<float, float>> World::timedFindPath(float sx, float sy, float z, float tx, float ty, uint32_t nowMs) {
    ++pathSearches_;
    const auto t0 = std::chrono::steady_clock::now();
    std::vector<std::pair<float, float>> r = findPath(sx, sy, z, tx, ty);
    const uint32_t ms = (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    pathCooldownMs_ = nowMs + std::min<uint32_t>(ms * 8u, 4000u);
    return r;
}

std::vector<std::pair<float, float>> World::findPath(float sx, float sy, float z, float tx, float ty) const {
    const SimCost::Timer timed(cost, SimCost::Paths);
    std::vector<std::pair<float, float>> out;
    if (!wallFn) return out;
    constexpr float kCell = 2.0f;
    constexpr int kHalf = 12, kN = 2 * kHalf + 1;
    const float cx = (sx + tx) * 0.5f, cy = (sy + ty) * 0.5f;
    if (std::fabs(sx - tx) > kCell * kHalf * 2 || std::fabs(sy - ty) > kCell * kHalf * 2) return out;   // (too far for the grid)
    auto cell = [&](float x, float y, int* ix, int* iy) {
        *ix = (int)std::lround((x - cx) / kCell) + kHalf; *iy = (int)std::lround((y - cy) / kCell) + kHalf;
        return *ix >= 0 && *ix < kN && *iy >= 0 && *iy < kN;
    };
    int s0x, s0y, t0x, t0y;
    if (!cell(sx, sy, &s0x, &s0y) || !cell(tx, ty, &t0x, &t0y)) return out;
    auto pos = [&](int ix, int iy) { return std::make_pair(cx + (float)(ix - kHalf) * kCell, cy + (float)(iy - kHalf) * kCell); };
    auto pass = [&](float ax, float ay, float bx, float by) {   // a step free of walls
        float x = bx, y = by;
        return !wallFn(ax, ay, z, &x, &y) || std::hypot(x - bx, y - by) < 0.3f;
    };
    std::vector<float> g((size_t)kN * kN, 1e30f);
    std::vector<int> from((size_t)kN * kN, -1);
    std::vector<uint8_t> closed((size_t)kN * kN, 0);
    auto idx = [&](int x, int y) { return y * kN + x; };
    auto h = [&](int x, int y) { return std::hypot((float)(x - t0x), (float)(y - t0y)); };
    std::vector<std::pair<float, int>> open;   // (f, cell) as a heap
    auto cmp = [](const std::pair<float, int>& a, const std::pair<float, int>& b) { return a.first > b.first; };
    g[(size_t)idx(s0x, s0y)] = 0;
    open.push_back({h(s0x, s0y), idx(s0x, s0y)});
    int expanded = 0, goal = -1;
    while (!open.empty() && expanded < 220) {
        std::pop_heap(open.begin(), open.end(), cmp);
        const int c = open.back().second;
        open.pop_back();
        if (closed[(size_t)c]) continue;
        closed[(size_t)c] = 1;
        ++expanded;
        const int x = c % kN, y = c / kN;
        if (x == t0x && y == t0y) { goal = c; break; }
        const auto here = (x == s0x && y == s0y) ? std::make_pair(sx, sy) : pos(x, y);
        for (int dy = -1; dy <= 1; ++dy)
            for (int dx = -1; dx <= 1; ++dx) {
                if (!dx && !dy) continue;
                const int nx = x + dx, ny = y + dy;
                if (nx < 0 || ny < 0 || nx >= kN || ny >= kN || closed[(size_t)idx(nx, ny)]) continue;
                const auto there = pos(nx, ny);
                // (the walls are asked only when this step would be a shorter way there: that test is the dear part)
                const float ng = g[(size_t)c] + ((dx && dy) ? 1.414f : 1.0f);
                if (ng < g[(size_t)idx(nx, ny)] && pass(here.first, here.second, there.first, there.second)) {
                    g[(size_t)idx(nx, ny)] = ng;
                    from[(size_t)idx(nx, ny)] = c;
                    open.push_back({ng + h(nx, ny), idx(nx, ny)});
                    std::push_heap(open.begin(), open.end(), cmp);
                }
            }
    }
    if (goal < 0) return out;
    for (int c = goal; c >= 0 && !(c % kN == s0x && c / kN == s0y); c = from[(size_t)c]) out.push_back(pos(c % kN, c / kN));
    std::reverse(out.begin(), out.end());
    // (straighten: skip points the one before can see past)
    std::vector<std::pair<float, float>> slim;
    float px = sx, py = sy;
    for (size_t i = 0; i < out.size(); ++i) {
        if (i + 1 < out.size() && pass(px, py, out[i + 1].first, out[i + 1].second)) continue;
        slim.push_back(out[i]);
        px = out[i].first; py = out[i].second;
    }
    return slim;
}

// CritterAI (creature type critter / AIName CritterAI): hurt, it runs from the attacker for 30 s (TIMED_FLEEING), then evades
void World::critterHit(Entity& e, Entity& from, uint32_t nowMs) {
    if (!g_realm.crittersFlee || !data_ || !data_->hasCreatureAI || e.petOwner || !e.alive()) return;
    const CreatureAIInfo* ai = data_->creatureAIInfo(e.entry);
    const CreatureTemplate* t = data_->creature(e.entry);
    if (!(ai && ai->aiName == 3) && !(t && t->creatureType == 8)) return;
    Brain& b = brain(e, nowMs);
    if (b.fleeUntilMs > nowMs) return;
    const float a = std::atan2(e.y - from.y, e.x - from.x) + ((float)rng_.below(100) / 100.0f - 0.5f);
    b.seekAssist = false;
    b.fleePause = false;
    b.fleeX = e.x + std::cos(a) * 25.0f;
    b.fleeY = e.y + std::sin(a) * 25.0f;
    b.fleeUntilMs = nowMs + 30000;
}

// ---------------------------------------------------------------- combat state
void World::aiEnterCombat(Entity& e, Brain& b, Entity& victim, uint32_t nowMs) {
    b.inCombat = true;
    b.startX = e.x; b.startY = e.y; b.startZ = e.z; b.startO = e.o;   // (an escortee returns here after the fight: ReturnToCombatStartPosition)
    // Q5: the waypoint wait timer only runs out of combat (UpdateAI) - keep what is left of it for the
    // return. A bespoke hold (wpWaitUntil at the far future) is a pause, not a wait: leave it alone.
    if (b.escortQuest && b.wpWaitUntil > nowMs && b.wpWaitUntil - nowMs < 3600000u)
        b.escortWaitLeftMs = b.wpWaitUntil - nowMs;
    if (!b.leashShareGuid) b.leashExtMs = nowMs;   // N6: a helper inherits the caller's timer as it stands
    b.nextLeashCheck = nowMs + 3000;
    b.nextCallHelp = nowMs + 1000;
    b.calledAssist = b.noCallAssist;   // an assistance joiner stays silent; anyone else may call once
    b.idleMoving = false;
    b.scriptConfused = false;   // remainders 15: AttackStart's MoveChase replaces the confused generator
    b.eventUpdate = kEventUpdate;
    b.eventDiff = 0;
    if (e.standState) { e.standState = 0; emit(SimEvent::UnitField, e.guid, 0, kFieldBytes1, 0, 0, 0); }   // (a sitting creature gets up)
    for (Brain::Holder& h : b.events) {
        switch (h.ev->type) {
            case EV_AGGRO: h.enabled = true; break;
            case EV_TIMER_IN_COMBAT: h.enabled = true; h.time = randRange(rng_, (uint32_t)std::max(0, h.ev->p[0]), (uint32_t)std::max(0, h.ev->p[1])); break;
            default: h.enabled = true; h.time = 0; break;
        }
    }
    aiEventsOf(e, b, EV_AGGRO, &victim, nowMs);
    if (e.used) callAssistance(e, b, nowMs);
    // N6: CREATURE_STATIC_FLAG_2_FORCE_RAID_COMBAT - entering combat in a dungeon pulses the zone
    if (e.used && inst_.map && data_ && (data_->staticFlags2(e.entry) & 0x2u) && (victim.self || victim.bot))
        zoneCombatPulse(e, true);
}

// CreatureAI::EnterEvadeMode: the fight is over, home at a run, auras and threat gone (OnCombatStop: the spell list
// starts over)
void World::aiEnterEvade(Entity& e, Brain& b, uint32_t nowMs) {
    if (!e.alive()) return;
    const bool wasInCombat = b.inCombat;   // remainders 15: group evade hangs off leaving combat (Creature::OnLeaveCombat)
    if (currentMap() == 109 && instData(7) == 1 &&
        (e.entry == 8440 || e.entry == 8443 || e.entry == 8437 || e.entry == 8438 || e.entry == 8497))
        setInstData(7, 2, nowMs);   // any Avatar of Hakkar event creature evading resets the encounter
    e.playerDmgTaken = e.otherDmgTaken = 0; e.partyTapped = false;   // (Unit::CombatStop: ResetDamageTakenOrigin, SetLootRecipient(nullptr))
    e.victim = e.target = 0;
    e.threatCount = 0;
    e.aiNoMelee = false;
    if (auto it = spellState_.find(e.guid); it != spellState_.end()) {
        // parity audit F10: Creature::RemoveAurasAtReset - everything goes except a player's
        // non-permanent positive auras. The whole spell state used to be erased, which also wiped
        // diminishing-returns levels (F9), cooldowns and the base-stat snapshot.
        UnitSpellState& st = it->second;
        for (int i = st.auraCount - 1; i >= 0; --i) {
            const EAura& a = st.auras[i];
            const Entity* caster = entity(a.caster);
            if (a.positive && a.endMs && caster && (caster->self || caster->bot)) continue;
            removeEngineAura(e, i, false, nowMs);
        }
        st.castSpell = st.channelSpell = 0;
        st.auraFieldsDirty = true;
        recalcStats(e);
    }
    b.inCombat = false;
    b.evading = true;
    expireCurrentMove(b);   // N7: EnterEvadeMode Clear(false) - the default generator resumes at home
    b.leashShareGuid = 0; b.combatWithZone = false;   // N6: CombatStop clears both
    b.unreachableMs = 0;   // N6: the unreachable clock starts over next pull
    if (b.escortQuest) {   // Q5: back to where the fight began, not the last waypoint reached
        e.homeX = b.startX; e.homeY = b.startY; e.homeZ = b.startZ; e.homeO = b.startO;
    }
    b.noCallAssist = false;   // CombatStop: SetNoCallAssistance(false) - the next pull may call again
    b.fleeUntilMs = 0;
    b.scriptConfused = false; b.chargeTarget = 0; b.chaseDist = 0;   // remainders 15/17: evade clears every generator but the default
    b.combatMovement = true;
    b.meleeAttack = true;
    b.assistList.clear();
    b.invincibleHp = 0;
    const CreatureAIInfo* ai = data_->creatureAIInfo(e.entry);
    if (ai && ai->spellList) {
        b.spells.clear();
        auto it = data_->spellLists.find(ai->spellList);
        if (it != data_->spellLists.end())
            for (const AISpellEntry& s : it->second) b.spells.push_back({&s, randRange(rng_, s.initMin, s.initMax)});
    }
    b.castingDelay = 0;
    e.aiState = 3;
    if (followerOf(e.guid)) { b.evading = false; e.aiState = 0; }   // (a follower goes back to its leader, not home)
    emit(SimEvent::ThreatChanged, e.guid, 0, 0, 0);
    aiEventsOf(e, b, EV_LEAVE_COMBAT, nullptr, nowMs);
    aiEventsOf(e, b, EV_EVADE, nullptr, nowMs);
    // Parity audit N6 (remainders 15): CreatureGroup::OnLeaveCombat - with OPTION_EVADE_TOGETHER
    // (0x004, the OR of the members' flags) one member leaving combat sends every other living
    // member into evade too, leader included, in combat or not. A scripted evade out of combat
    // (command 33 calls EnterEvadeMode directly upstream) does not take the group with it.
    if (wasInCombat && !groupEvading_ && e.used && e.alive()) {
        std::vector<uint64_t> members;
        uint32_t options = 0;
        for (Entity* m : groupMembersOf(e)) {
            members.push_back(m->guid);
            GroupLink gl;
            if (groupLeaderOf(*m, &gl)) options |= gl.flags;
            if (data_) if (const uint32_t sg = spawnGuidOf(*data_, *m))
                if (auto gm = data_->groups.find(sg); gm != data_->groups.end()) options |= gm->second.flags;
        }
        if ((options & 0x004u) && members.size() > 1) {
            groupEvading_ = true;
            for (const uint64_t g : members) {
                if (g == e.guid) continue;
                if (Entity* m = entity(g); m && m->alive() && m->objType == 3)
                    aiEnterEvade(*m, brain(*m, nowMs), nowMs);
            }
            groupEvading_ = false;
        }
    }
}

void World::openBossDoors(uint32_t creatureEntry) {
    auto d = data_ ? data_->bossDoors.find(creatureEntry) : decltype(data_->bossDoors.end()){};
    if (!data_ || d == data_->bossDoors.end()) return;
    for (uint32_t go : d->second) {
        goEntryState_[currentMap()][go] = 0;   // GO_STATE_ACTIVE: open
        for (Entity& o : goPool_) if (o.used && o.entry == go && o.goState != 0) setObjectState(o, 0);
    }
}

void World::aiJustDied(Entity& e, Entity* killer, uint32_t nowMs) {
    if (e.entry == 15612 || e.entry == 15620) silDied(e, nowMs);   // parity scripts: Krug Skullsplit's event
    if (e.entry == 12921 || e.entry == 15571) mobsDied(e, nowMs);   // parity scripts: the Enraged Foulweald, Maws
    if (e.entry == 16230 || e.entry == 16143 || e.entry == 16394 || e.entry == 16382 || e.entry == 16383 ||
        e.entry == 14682 || e.entry == 14686 || e.entry == 14690 || e.entry == 14695 || e.entry == 14684)
        scourgeDied(e, nowMs);   // parity scripts: Cultist, Shadow, Pallid, Flameshocker, event 81 bosses
    if (e.entry == 10556 || e.entry == 11447 || e.entry == 15047) worldScriptsDied(e, nowMs);   // parity scripts: peon / Mushgog / pile
    if (e.entry == 16232 || e.entry == 16226) mobsEplDied(e, nowMs);   // parity scripts: the Eastern Plaguelands caravan
    if (e.entry >= 14887 && e.entry <= 15302) dragonDied(e, nowMs);   // parity scripts: the Dragons of Nightmare and what they summoned
    if (data_ && !data_->bossDoors.empty() && data_->bossDoors.count(e.entry)) openBossDoors(e.entry);   // batch H
    if (inst_.map) instanceDied(e, nowMs);
    auto it = brains_.find(e.guid);
    if (it != brains_.end()) {   // (a brainless summon - a totem - still has a summoner to tell, below)
        Brain& b = it->second;
        for (Brain::Holder& h : b.events) if (h.ev->type == EV_TIMER_OOC) { h.enabled = true; h.time = randRange(rng_, (uint32_t)std::max(0, h.ev->p[0]), (uint32_t)std::max(0, h.ev->p[1])); }
        aiEventsOf(e, b, EV_DEATH, killer, nowMs);
        b.phase = 0;
        b.inCombat = false;
    }
    // a group member died: the others' EventAI hears it (GROUP_MEMBER_DIED)
    if (const uint64_t leader = groupLeaderOf(e)) {
        for (Entity* o : groupMembersOf(e)) {
            if (o == &e || !o->alive()) continue;
            auto ob = brains_.find(o->guid);
            if (ob == brains_.end()) continue;
            for (Brain::Holder& h : ob->second.events)
                if (h.ev->type == EV_GROUP_MEMBER_DIED && (!h.ev->p[0] || (uint32_t)h.ev->p[0] == e.entry) && ((h.ev->p[1] != 0) == (e.guid == leader)))
                    aiProcessEvent(*o, ob->second, h, &e, nowMs);
        }
    }
    // N7: leader succession (CreatureGroup::OnMemberDied): a formation group's leader dying
    // hands the patrol to the first living member (MoveWaypointAsDefault from the last reached
    // waypoint, 1 s delay) and the rest follow it; the original resumes on respawn. Only when
    // the original leader's default movement is waypoint. Before, the members just stopped
    // following and stood at their posts until the leader respawned.
    {
        uint64_t original = 0;
        uint32_t flags = 0;
        for (const auto& kv : groupTempLeader_) if (kv.second == e.guid) original = kv.first;   // a temporary leader died
        if (!original && groupLeaderOf(e) == e.guid) original = e.guid;
        if (original) {
            for (Entity* m : groupMembersOf(e)) {
                GroupLink gl;
                if (m != &e && groupLeaderOf(*m, &gl)) flags |= gl.flags;
            }
            Entity* orig = entity(original);
            auto ob = orig ? brains_.find(original) : brains_.end();
            const std::vector<WaypointNode>* path = ob != brains_.end() ? ob->second.path : nullptr;
            if (!path && orig) {
                auto we = data_->waypointsByEntry.find(orig->entry);
                if (we != data_->waypointsByEntry.end() && !we->second.empty()) path = &we->second;
            }
            const bool waypointDefault = path && (ob == brains_.end() || ob->second.defaultMove == 2 || ob->second.defaultMove < 0);
            if ((flags & 0x001u) && waypointDefault) {
                Entity* next = nullptr;
                for (Entity* m : groupMembersOf(e))
                    if (m->guid != e.guid && m->guid != original && m->alive() && (!next || m->guid < next->guid)) next = m;
                if (next) {
                    groupTempLeader_[original] = next->guid;
                    Brain& nb = brain(*next, nowMs);
                    nb.path = path;
                    nb.wp = ob != brains_.end() ? ob->second.wp : 0;
                    nb.wpWaitUntil = nowMs + 1000;   // MoveWaypointAsDefault initial delay
                    nb.pathOnce = false;
                    nb.defaultMove = 2; nb.curMove = -1; nb.curIsDefault = false; nb.idleMoving = false;
                } else {
                    groupTempLeader_.erase(original);   // everyone is dead: leader resets to the original
                }
            }
        }
    }
    // a summoner hears its summon die
    for (Entity& o : pool_) {
        auto ob = o.used && o.objType == 3 && o.alive() ? brains_.find(o.guid) : brains_.end();
        if (ob == brains_.end() || !e.summoned || !e.summoner || o.guid != e.summoner) continue;   // parity audit N8: only the actual summoner hears it (unknown summoner broadcast to everyone)
        for (Brain::Holder& h : ob->second.events)
            if (h.ev->type == EV_SUMMONED_JUST_DIED && (uint32_t)h.ev->p[0] == e.entry) aiProcessEvent(o, ob->second, h, &e, nowMs);
    }
}

void World::aiKilledUnit(Entity& killer, Entity& victim, uint32_t nowMs) {
    if (killer.objType != 3 || (!victim.self && !victim.bot)) return;   // parity audit N8: KilledUnit fires for any player, companions included
    auto it = brains_.find(killer.guid);
    if (it != brains_.end()) aiEventsOf(killer, it->second, EV_KILL, &victim, nowMs);
}

void World::aiSpellHit(Entity& target, Entity& caster, const SpellInfo& s, uint32_t nowMs) {
    // CritterAI::SpellHit: a hostile spell that is not direct damage (a curse, a root) sends a critter running
    // too, not only a damaging hit; direct damage flees through the damage path instead
    if (&caster != &target && target.objType == 3 && target.alive() && !spellIsPositiveVm(s)) {   // (not its own spell)
        bool direct = false;
        for (int k = 0; k < 3; ++k) if (s.effect[k] == 2 || s.effect[k] == 31) direct = true;   // SCHOOL_DAMAGE / WEAPON_DAMAGE
        if (!direct) critterHit(target, caster, nowMs);
    }
    questEventSpellHit(target, caster, s.id, nowMs);   // batch I
    ekSpellHit(target, caster, s.id, nowMs);            // (the Eastern Kingdoms audit: Triage's bandages)
    mobsSpellHit(target, caster, s.id, nowMs);          // (parity scripts: Yenniku, Henze Faulk)
    worldScriptsSpellHit(target, caster, s.id, nowMs);  // (parity scripts: Lazy Peons)
    auto it = target.objType == 3 ? brains_.find(target.guid) : brains_.end();
    if (it != brains_.end()) {
        Brain& b = it->second;
        for (Brain::Holder& h : b.events) {
            if (h.ev->type == EV_HIT_BY_SPELL) {
                if ((!h.ev->p[0] || (uint32_t)h.ev->p[0] == s.id) && ((1u << std::min<uint32_t>(s.school, 6)) & (uint32_t)h.ev->p[1]))
                    aiProcessEvent(target, b, h, &caster, nowMs);
            } else if (h.ev->type == EV_HIT_BY_AURA) {
                bool has = !h.ev->p[0];
                for (int k = 0; k < 3; ++k) if (s.aura[k] == (uint32_t)h.ev->p[0]) has = true;
                if (has) aiProcessEvent(target, b, h, &caster, nowMs);
            }
        }
        if (&caster != &target) touchLeash(b, nowMs);   // (UpdateLeashExtensionTime: being hit keeps the chase on; a self-buff is not a hit)
    }
    auto ic = caster.objType == 3 ? brains_.find(caster.guid) : brains_.end();
    if (ic != brains_.end())
        for (Brain::Holder& h : ic->second.events)
            if (h.ev->type == EV_SPELL_HIT_TARGET && (!h.ev->p[0] || (uint32_t)h.ev->p[0] == s.id) &&
                ((1u << std::min<uint32_t>(s.school, 6)) & (uint32_t)h.ev->p[1]))
                aiProcessEvent(caster, ic->second, h, &target, nowMs);
}

Entity* World::summonCreature(uint32_t entry, float x, float y, float z, float o, uint32_t despawnAfterMs, uint32_t nowMs) {
    const CreatureTemplate* t = data_ ? data_->creature(entry) : nullptr;
    if (!t) return nullptr;
    Spawn sp;
    sp.entry = entry; sp.x = x; sp.y = y; sp.z = z; sp.o = o; sp.respawnMs = 0;
    const int index = (int)(0x800000u + (summonCounter_++ % 0x7FFFFFu));
    spawnCreature(sp, nowMs, index);
    const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(t->entry & 0xFFFFFF) << 24) | (uint64_t)(uint32_t)(index + 1);
    Entity* e = entity(guid);
    if (!e) return nullptr;
    e->summoned = true;
    e->despawnMs = despawnAfterMs ? nowMs + despawnAfterMs : 0;
    emit(SimEvent::Appear, e->guid, 0, 0, 0);
    return e;
}

// TemporarySummon::Update: what a TEMP_SUMMON's despawn type (dataint4) does with its delay.
// The timer types differ in whether combat pauses-and-resets it or merely holds the despawn,
// and the corpse/dead types in whether the body goes at once, after the delay, or after the
// usual corpse decay (the offline 60 s a dead summon already got).
void World::tickTempSummon(Entity& e, uint32_t nowMs) {
    if (e.despawnMs) return;   // already going (a script's DESPAWN, or set below on an earlier tick)
    const bool inCombat = e.victim != 0 || e.threatCount > 0;
    const uint32_t life = e.summonLifeMs;
    auto corpseDecay = [&]() { e.despawnMs = nowMs + 60000; };
    switch (e.summonType) {
        case 5:   // CORPSE_DESPAWN: gone the moment it dies
        case 2:   // TIMED_OR_CORPSE: as 5, plus the out-of-combat timer below
        case 10:  // TIMED_COMBAT_OR_CORPSE: as 5, plus the always-running timer below
            if (e.dead) { e.despawnMs = nowMs + 1; return; }
            break;
        case 6:   // CORPSE_TIMED: the delay starts at death
            if (e.dead) { e.despawnMs = nowMs + std::max<uint32_t>(1, life); return; }
            return;
        case 7:   // DEAD_DESPAWN / 8 MANUAL: no timer; the corpse decays as usual
        case 8:
            if (e.dead) corpseDecay();
            return;
        case 1:   // TIMED_OR_DEAD: out-of-combat timer; the corpse decays, then it goes
            if (e.dead) { corpseDecay(); return; }
            break;
        case 9:   // TIMED_COMBAT_OR_DEAD: always-running timer, reset by death, corpse decays
            if (e.dead) { corpseDecay(); return; }
            break;
        case 11:  // TIMED_DEATH_AND_DEAD: dies when the timer ends, then the corpse decays
            if (e.dead) { corpseDecay(); return; }
            if (!e.summonTimerEndMs) e.summonTimerEndMs = nowMs + life;
            if (nowMs >= e.summonTimerEndMs) {
                e.hp = 0; e.dead = true; e.moving = false;
                emit(SimEvent::Death, e.guid, 0, 0, 0);
                aiJustDied(e, nullptr, nowMs);
                if (e.used) corpseDecay();
            }
            return;
        default: break;   // 3 TIMED, 4 TIMED_OUT_OF_COMBAT: the timer below
    }
    if (!life) { if (e.dead) corpseDecay(); return; }
    const bool oocTimer = e.summonType == 1 || e.summonType == 2 || e.summonType == 4;
    if (oocTimer && inCombat) { e.summonTimerEndMs = 0; return; }   // combat resets it to the full delay
    if (!e.summonTimerEndMs) e.summonTimerEndMs = nowMs + life;
    if (nowMs >= e.summonTimerEndMs && !inCombat) e.despawnMs = nowMs + 1;   // 9/10 hold while fighting
}

// ---------------------------------------------------------------- out of combat movement
void World::aiIdleMovement(Entity& e, Brain& b, uint32_t nowMs) {
    const CreatureAIInfo* ai = data_->creatureAIInfo(e.entry);
    const float walk = b.walkRate > 0.0f ? b.walkRate * 2.5f   // remainders 49: SetSpeedRate(MOVE_WALK)
                       : (ai && ai->walkSpeed > 0.0f) ? ai->walkSpeed * 2.5f : 2.5f;   // parity audit N7: MOVE_WALK 2.5 x rate, no 1 yd/s floor
    const float run = e.speed;
    const bool alwaysRun = ai && (ai->flagsExtra & EX_ALWAYS_RUN);
    const bool runIdle = b.runMode >= 0 ? b.runMode == 1 : alwaysRun;   // N9 remainders 17: SET_RUN overrides the idle pace
    const bool runPath = b.runMode >= 0 ? b.runMode == 1 : (alwaysRun || b.pathRun);
    const float saved = e.speed;
    auto stepTo = [&](float tx, float ty, float speed, float stopAt) {
        e.speed = speed;
        moveToward(e, tx, ty, nowMs, stopAt);
        e.speed = saved;
        return !e.moving;
    };
    // parity audit N7: RandomMovementGenerator walks urand(0,8) consecutive legs (0-2 within 1 yd)
    // 50 ms apart, then pauses urand(4,10) whole seconds - not a 2-10 s pause after every leg.
    auto wanderArrived = [&](float radius) {
        if (b.wanderSteps > 0) { --b.wanderSteps; b.nextIdleMove = nowMs + 50; }
        else {
            b.nextIdleMove = nowMs + (4 + rng_.below(7)) * 1000;
            b.wanderSteps = (int)rng_.below(radius <= 1.0f ? 3 : 9);
        }
    };
    if (const UnitSpellState* rst = spellStateIf(e); rst && rst->rooted) { e.moving = false; return; }   // parity audit N7: CAN_NOT_MOVE stops idle generators
    if (b.scriptConfused) {   // remainders 15: ConfusedMovementGenerator - a random point within 4 yd
        // of where it stood when confused, walking, the next as soon as it gets there; the default
        // generator (path / defaultMove) stays underneath until another movement replaces this
        if (e.moving) { stepTo(e.moveX, e.moveY, walk, 0.3f); return; }
        const float a = (float)rng_.below(628) / 100.0f, r = 4.0f * std::sqrt((float)rng_.below(1000) / 1000.0f);
        e.moveX = b.confuseX + std::cos(a) * r;
        e.moveY = b.confuseY + std::sin(a) * r;
        stepTo(e.moveX, e.moveY, walk, 0.3f);
        return;
    }
    if (e.scriptFollowTarget) {
        Entity* target = entity(e.scriptFollowTarget);
        if (target && target->alive() && (e.scriptFollowAny || !hostileTowards(e, *target))) {
            const float tx = target->x + std::cos(target->o + e.scriptFollowAngle) * e.scriptFollowDist;
            const float ty = target->y + std::sin(target->o + e.scriptFollowAngle) * e.scriptFollowDist;
            if (dist2(e.x, e.y, tx, ty) > 0.7f * 0.7f)
                stepTo(tx, ty, target->moving ? std::max(walk, target->speed) : walk, 0.5f);
            else { e.moving = false; e.o = target->o; }
            return;
        }
        e.scriptFollowTarget = 0; e.scriptFollowAny = false;   // a missing/dead target (or hostile, for 93) ends the follow
    }
    if (!followers_.empty() && followerMove(e, nowMs)) return;   // (Kalimdor audit: a follower follows its leader)
    if (b.idleMoving) {   // a script's / call for help's point
        const float speed = b.moveSpeed > 0.0f ? b.moveSpeed : b.runMode == 0 ? walk : run;
        const float d0 = std::sqrt(dist2(e.x, e.y, b.idleX, b.idleY));
        const bool arrived = stepTo(b.idleX, b.idleY, speed, 0.5f);
        if (b.idleHasZ) {   // N9 remainders 17: climb / sink toward the destination height as it goes
            const float d1 = std::sqrt(dist2(e.x, e.y, b.idleX, b.idleY));
            e.z = arrived || d0 <= 0.01f ? b.idleZ : e.z + (b.idleZ - e.z) * std::min(1.0f, 1.0f - d1 / d0);
        }
        if (arrived) {
            b.idleMoving = false; b.idleHasZ = false; b.moveSpeed = 0;
            if (b.moveOrientSet) { e.o = b.moveOrient; b.moveOrientSet = false; }
            if (b.movePoint) {   // batch M: EVENT_T_MOVEMENT_INFORM (MovementInform(POINT_MOTION_TYPE, the point))
                movedPoint_ = b.movePoint;
                b.movePoint = 0;
                aiEventsOf(e, b, EV_MOVEMENT_INFORM, nullptr, nowMs);
                movedPoint_ = 0;
            }
        }
        return;
    }
    if (b.talkPauseUntil && !b.escortQuest) {   // 13a: a player is talking to it: random / waypoint movement waits (PauseOutOfCombatMovement)
        if ((int32_t)(nowMs - b.talkPauseUntil) < 0) { e.moving = false; return; }
        b.talkPauseUntil = 0;
    }
    // N7: the current generator (command 20) runs over the default (67 / spawn)
    const int8_t runMove = b.curMove >= 0 ? b.curMove : b.defaultMove;
    if (runMove == 0 && !b.escortQuest) { e.moving = false; return; }
    if (runMove == 1 && !b.escortQuest) {   // random: wander round the centre its command chose
        const float radius = b.curMove == 1 ? b.curWander : b.defaultWander;
        const float centreX = b.curMove == 1 ? b.curCentreX : b.defaultCentreX;
        const float centreY = b.curMove == 1 ? b.curCentreY : b.defaultCentreY;
        if (radius <= 0.1f) { e.moving = false; return; }
        if (e.moving) {
            if (stepTo(e.moveX, e.moveY, runIdle ? run : walk, 0.3f)) wanderArrived(radius);
            return;
        }
        if (nowMs >= b.nextIdleMove) {
            const float a = (float)rng_.below(628) / 100.0f, r = radius * std::sqrt((float)rng_.below(1000) / 1000.0f);
            e.moveX = centreX + std::cos(a) * r;
            e.moveY = centreY + std::sin(a) * r;
            stepTo(e.moveX, e.moveY, runIdle ? run : walk, 0.3f);
        }
        return;
    }
    // a formation member follows its leader (creature_groups: dist / angle; or a group joined by script)
    const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
    const SpawnExtra* sx = (!e.summoned && idx >= 1 && idx <= data_->spawnExtra.size()) ? &data_->spawnExtra[idx - 1] : nullptr;
    {
        GroupLink gl;
        if (const uint64_t lg = groupLeaderOf(e, &gl); lg && lg != e.guid)
            if (Entity* lp = entity(lg); lp && lp->alive()) {
                Entity& l = *lp;
                if (Entity* lv = l.victim ? entity(l.victim) : nullptr; lv && !e.victim && e.reactState != 0 && canAttack(e, *lv)) {   // the group fights together (a passive member never joins)
                    e.victim = e.target = lv->guid;
                    addThreat(e, lv->guid, 1);
                    b.leashShareGuid = l.guid;   // N6: MemberAssist shares the leash timer
                    return;
                }
                if (!(gl.flags & 0x001u)) { /* parity audit N7: only OPTION_FORMATION_MOVE groups patrol-follow;
                    aggro/evade/respawn-only members keep their own idle movement and posts */ }
                else {
                // N7 (PatrolMovementGenerator::StartMove): a member 100 yd or more from its
                // moving leader teleports to the leader instead of running through terrain
                if (l.moving && dist3e(e, l) >= 100.0f) {
                    e.x = l.x; e.y = l.y; e.z = l.z; e.o = l.o; e.moving = false;
                    return;
                }
                // PatrolMovementGenerator::StartMove: on the move, the member makes for its place round the leader's next point
                // (the leader's travel direction), at the speed that gets it there with the leader (at most 1.3 x its run)
                auto lb = brains_.find(l.guid);
                const Brain* lbr = lb != brains_.end() ? &lb->second : nullptr;
                if (l.moving && lbr && lbr->path && !lbr->path->empty() && nowMs >= lbr->wpWaitUntil) {
                    const WaypointNode& n = (*lbr->path)[(size_t)lbr->wp % lbr->path->size()];
                    const float ld = std::hypot(n.x - l.x, n.y - l.y);
                    const CreatureAIInfo* lai = data_->creatureAIInfo(l.entry);
                    const bool lRun = (lai && (lai->flagsExtra & EX_ALWAYS_RUN)) || lbr->pathRun;
                    const float lSpeed = lRun ? l.speed : ((lai && lai->walkSpeed > 0.0f) ? lai->walkSpeed * 2.5f : 2.5f);
                    if (ld > 0.2f && lSpeed > 0.01f) {
                        const float dir = std::atan2(n.y - l.y, n.x - l.x), ang = dir + gl.angle * 3.14159265f / 180.0f;
                        const float tx = n.x + std::cos(ang) * gl.dist, ty = n.y + std::sin(ang) * gl.dist;
                        const float md = std::hypot(tx - e.x, ty - e.y);
                        if (md >= 0.2f) {
                            const float sp = std::min(run * 1.3f, md / (ld / lSpeed));
                            stepTo(tx, ty, std::max(0.5f, sp), 0.2f);
                            e.o = dir;
                        }
                        return;
                    }
                }
                const float ang = l.o + gl.angle * 3.14159265f / 180.0f;
                const float tx = l.x + std::cos(ang) * gl.dist, ty = l.y + std::sin(ang) * gl.dist;
                if (dist2(e.x, e.y, tx, ty) > 1.0f) stepTo(tx, ty, l.moving ? std::max(walk, l.speed) : walk, 0.5f);
                else { e.moving = false; e.o = l.o; }
                return;
                }
            }
    }
    // waypoints (creature_movement): each point, its wait, round and round
    if (b.path) {
        if (nowMs < b.wpWaitUntil) {
            if (b.wpWander > 0.1f) {   // WaypointMovementGenerator: a delay with wander_distance is MoveRandom round the point
                if (e.moving) { if (stepTo(e.moveX, e.moveY, walk, 0.3f)) wanderArrived(b.wpWander); return; }
                if (nowMs >= b.nextIdleMove) {
                    const float a = (float)rng_.below(628) / 100.0f, r = b.wpWander * std::sqrt((float)rng_.below(1000) / 1000.0f);
                    e.moveX = b.wpWanderX + std::cos(a) * r;
                    e.moveY = b.wpWanderY + std::sin(a) * r;
                    stepTo(e.moveX, e.moveY, walk, 0.3f);
                }
                return;
            }
            e.moving = false;
            return;
        }
        if (b.wpWander > 0.1f) {   // parity audit N7: MoveRandom expiry splines back to the node, then Stop(1000)
            if (dist2(e.x, e.y, b.wpWanderX, b.wpWanderY) > 1.0f) { stepTo(b.wpWanderX, b.wpWanderY, walk, 0.3f); return; }
            b.wpWander = 0;
            b.wpWaitUntil = nowMs + 1000;
            e.moving = false;
            return;
        }
        if (b.path->empty() || (b.pathOnce && (size_t)b.wp >= b.path->size())) {   // batch B: the end of a one-way path
            const bool escort = b.escortQuest != 0;
            if (!escort && !b.path->empty()) {   // N7: a finished one-way path sets home to its last node
                const WaypointNode& last = b.path->back();
                e.homeX = last.x; e.homeY = last.y; e.homeZ = last.z;
                b.respawnX = last.x; b.respawnY = last.y; b.respawnZ = last.z; b.respawnSet = true;
            }
            if (!escort && b.curMove == 2) {
                // N7: the current waypoint generator expires; the default underneath resumes
                // (a default waypoint path restarts, as MotionMaster::Initialize re-selects it)
                const bool defaultWaypoint = b.defaultMove == 2 || b.defaultMove < 0;
                b.path = defaultWaypoint ? b.savedPath : nullptr;
                b.wp = 0; b.wpWaitUntil = nowMs; b.pathOnce = false;
                b.savedPath = nullptr; b.curMove = -1; b.curIsDefault = false;
            } else {
                b.path = nullptr;
                b.pathOnce = false;
            }
            e.moving = false;
            if (escort) escortReachedEnd(e, nowMs);
            if (b.despawnAtEnd) { b.despawnAtEnd = false; e.despawnMs = nowMs + 1; }   // npc_escortAI at the end of its path: DisappearAndDie
            return;
        }
        const WaypointNode& n = (*b.path)[(size_t)b.wp % b.path->size()];
        if (runPath) e.pathRunUntilMs = nowMs + 300;   // (see World::tick: a runner on its path is not thinned out when far)
        if (stepTo(n.x, n.y, runPath ? run : walk, 0.3f)) {
            // parity audit N7: orientation 100 means face travel direction; a real orientation (0
            // included) applies only at a node with a delay (WaypointMovementGenerator::StartMove).
            if (n.waitMs && n.o != 100.0f) e.o = n.o;
            b.wpWaitUntil = nowMs + n.waitMs;
            b.wpWander = n.waitMs ? n.wander : 0.0f; b.wpWanderX = n.x; b.wpWanderY = n.y; b.nextIdleMove = nowMs + 1000;
            const int reached = b.wp % (int)b.path->size();
            b.lastWaypoint = reached + 1;   // (escortPointReached refines this to the script's point id)
            b.wp = b.pathOnce ? b.wp + 1 : (b.wp + 1) % (int)b.path->size();
            e.homeX = n.x; e.homeY = n.y; e.homeZ = n.z; e.homeO = e.o;   // (an evade comes back to the path, facing as at the node)
            if (b.escortQuest) {   // batch G: the escort script's actions at this point
                const uint64_t self = e.guid;
                escortPointReached(e, reached, nowMs);
                if (!entity(self)) return;
            }
            if (n.script) {   // batch B: creature_movement_scripts (source and target the creature)
                const uint64_t self = e.guid;
                runDbScript(kScriptWaypoint, n.script, &e, &e, nowMs);
                if (!entity(self)) return;
            }
        }
        return;
    }
    // random movement within wander_distance of the spawn point (RandomMovementGenerator)
    const float wander = sx ? sx->wander : 0.0f;
    const uint8_t mt = sx ? sx->moveType : (ai ? ai->movementType : 0);
    float hx = e.homeX, hy = e.homeY;
    if (sx) { const Spawn& sp = data_->spawns[idx - 1]; hx = sp.x; hy = sp.y; }
    if (mt == 1 && wander > 0.1f) {
        if (e.moving) {
            if (stepTo(e.moveX, e.moveY, runIdle ? run : walk, 0.3f)) wanderArrived(wander);
            return;
        }
        if (nowMs >= b.nextIdleMove) {
            const float a = (float)rng_.below(628) / 100.0f, r = wander * std::sqrt((float)rng_.below(1000) / 1000.0f);
            e.moveX = hx + std::cos(a) * r;
            e.moveY = hy + std::sin(a) * r;
            stepTo(e.moveX, e.moveY, runIdle ? run : walk, 0.3f);
        }
        return;
    }
    // parity audit N7: IdleMovementGenerator is a no-op - a stationary creature displaced by fear,
    // knockback or a script stays where it was put, facing as it was. Returning home is evade's job.
    e.moving = false;
}

// ---------------------------------------------------------------- the tick
void World::tickCreatureAI(Entity& e, uint32_t nowMs) {
    const SimCost::Timer timed(cost, SimCost::Creatures);
    Brain& b = brain(e, nowMs);
    if (!e.used) return;
    if (e.entry == 620 && !chickenResetAt_.empty()) tickChicken(e, nowMs);
    if (e.entry == 11625 && !e.summoned) tickCork(e, nowMs);   // Cork Gizelton leads the Gizelton Caravan (offline_escorts.cpp)
    if (e.entry == 11016 && !e.summoned && !(e.unitFlags & 0x200u) && e.alive() && !escortActive(e.guid)) {   // JustRespawned: caged, immune to NPCs until she is freed
        e.unitFlags |= 0x200u;
        emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)e.unitFlags, 0, 0);
    }
    const uint32_t diff = nowMs - b.lastTick;
    b.lastTick = nowMs;
    if (e.summonType) tickTempSummon(e, nowMs);   // N9 remainders 17: its despawn type's timer
    if (e.despawnMs && nowMs >= e.despawnMs) {   // a summon's (or a script's) despawn
        // remainders 48 (instance_blackfathom_deeps OnCreatureRemove): Aquanis despawning alive resets
        // TYPE_AQUANIS, so the Fathom Stone can summon him again; a kill leaves it DONE
        if (e.entry == 12876 && e.alive() && inst_.map == 48 && instData(12) != 3) setInstData(12, 0, nowMs);
        if (e.summoned && e.summoner)   // (TemporarySummon::UnSummon: the summoner's SummonedCreatureDespawn - EventAI SUMMONED_JUST_DESPAWN)
            if (Entity* sm = entity(e.summoner); sm && sm->objType == 3 && sm->alive())
                if (auto sb = brains_.find(sm->guid); sb != brains_.end()) {
                    const uint64_t self = e.guid;
                    for (Brain::Holder& h : sb->second.events)
                        if (h.ev->type == EV_SUMMONED_JUST_DESPAWN) aiProcessEvent(*sm, sb->second, h, &e, nowMs);
                    if (!entity(self)) return;
                }
        emit(SimEvent::Vanish, e.guid, 0, 0, 0);
        spellState_.erase(e.guid);
        brains_.erase(e.guid); chase_.erase(e.guid);
        for (Entity& o : pool_) if (o.used) { if (o.victim == e.guid) o.victim = 0; if (o.target == e.guid) o.target = 0; }
        e = Entity();
        return;
    }
    if (e.dead) {
        if (e.summoned) { if (!e.despawnMs && !e.summonType) e.despawnMs = nowMs + 60000; return; }   // typed summons: tickTempSummon
        // WoWVita: a body with nothing left to take (no loot and not skinnable, or skinned and emptied) goes 30 s later; the spawn keeps
        // its respawn time and comes back the usual way (the activation pass: Vanish now, a new creature at the respawn time)
        bool hasLoot = e.lootMoney != 0;
        for (int i = 0; i < e.lootCount; ++i) hasLoot = hasLoot || !e.loot[(size_t)i].taken;
        if (e.objType == 3 && !e.bot && e.respawnAtMs > nowMs && (e.guid >> 48) == 0xF130 && e.skinState != 1 && !hasLoot) {
            if (!e.corpseDoneMs) e.corpseDoneMs = nowMs + 30000;
            if (nowMs >= e.corpseDoneMs) {
                const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
                if (idx >= 1 && idx <= spawnRespawnAt_.size()) {
                    spawnRespawnAt_[idx - 1] = e.respawnAtMs;
                    spawnActive_[idx - 1] = 0;
                    emit(SimEvent::Vanish, e.guid, 0, 0, 0);
                    spellState_.erase(e.guid);
                    brains_.erase(e.guid); chase_.erase(e.guid);
                    for (Entity& o : pool_) if (o.used) { if (o.victim == e.guid) o.victim = 0; if (o.target == e.guid) o.target = 0; }
                    e = Entity();
                    return;
                }
            }
        } else {
            e.corpseDoneMs = 0;
        }
        if (e.respawnAtMs && nowMs >= e.respawnAtMs) {
            const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
            // remainders 48: a linked slave / beaten instance boss stays dead while its condition holds
            if (!e.summoned && idx >= 1 && (bossLockoutDone(e.entry) || !linkedSpawnAllowed(idx - 1, nowMs))) {
                e.respawnAtMs = nowMs + 5000;
                return;
            }
            respawn(e, nowMs);
            brains_.erase(e.guid); chase_.erase(e.guid);   // a new life: SPAWNED again, timers from the start
        }
        return;
    }
    if (b.invincibleHp && e.hp < (int32_t)b.invincibleHp) e.hp = (int32_t)b.invincibleHp;
    if (e.charmedBy) {   // batch C2: mind-controlled - it fights for its master (PetAI even
        charmedTick(e, nowMs);   // for a NullCreatureAI creature: SwitchAiAtControl re-picks its AI)
        return;
    }
    if (b.nullAi) { e.moving = false; return; }   // N9 remainders 17: NullCreatureAI does nothing of its own
    UnitSpellState* st = spellState_.count(e.guid) ? &spellState_[e.guid] : nullptr;
    const bool casting = st && (st->castSpell || st->channelSpell);
    // Creature::Update's combat timers, shared by the fighting and fleeing paths below: the leash
    // check every 3 s and CallForHelp every 1 s run whatever the movement generator is doing - a
    // fleeing creature still evades past its leash_range and still calls for help (parity audit N3;
    // only the threat-area extension is held, by UNIT_STATE_FLEEING in UNIT_STATE_NO_FREE_MOVE).
    // Returns true when the creature evaded and the tick is over.
    auto leashAndCallChecks = [&]() -> bool {
        if (!b.inCombat || !e.victim) return false;
        Entity* t = entity(e.victim);
        if (!t || !t->alive()) return false;
        const CreatureAIInfo* cai = data_ ? data_->creatureAIInfo(e.entry) : nullptr;
        if (nowMs >= b.nextLeashCheck) {
            b.nextLeashCheck = nowMs + 3000;
            const bool noLeash = (cai && (cai->flagsExtra & EX_NO_LEASH_EVADE)) || inst_.map;   // (IsOutOfThreatArea: none in a dungeon)
            const float area = std::max(attackDistance(e, *t) * 1.5f, kThreatRadius);
            const bool selfIn = std::sqrt((e.x - b.startX) * (e.x - b.startX) + (e.y - b.startY) * (e.y - b.startY) + (e.z - b.startZ) * (e.z - b.startZ)) <= area;
            const bool targetIn = std::sqrt((t->x - b.startX) * (t->x - b.startX) + (t->y - b.startY) * (t->y - b.startY) + (t->z - b.startZ) * (t->z - b.startZ)) <= area;
            const bool leash = cai && cai->leash > 0 &&
                std::sqrt((e.x - b.startX) * (e.x - b.startX) + (e.y - b.startY) * (e.y - b.startY) + (e.z - b.startZ) * (e.z - b.startZ)) > cai->leash;
            if (e.lastDamageMs > leashExtOf(b)) touchLeash(b, e.lastDamageMs);
            // parity audit N6: crowd control extends the leash (UNIT_STATE_NO_FREE_MOVE at the 3 s check),
            // so a rooted/stunned/feared mob outside its threat area does not evade the moment CC expires.
            if (const UnitSpellState* lst = spellStateIf(e); lst && lst->rooted) touchLeash(b, nowMs);
            if (leash || (!noLeash && !selfIn && !targetIn && nowMs - leashExtOf(b) > 12000)) { aiEnterEvade(e, b, nowMs); return true; }
            else if (b.combatWithZone) zoneCombatPulse(e, false);   // N6: the raid combat pulse, every 3 s
        }
        if (nowMs >= b.nextCallHelp) {
            b.nextCallHelp = nowMs + 1000;
            // Creature::Update: every second, CallForHelp(call_for_help_range) once 10 yd (3D)
            // from the respawn point - not the patrol home (the last waypoint node), which is
            // where a patroller usually stands, so it never called. N6.
            const float rx = b.respawnSet ? b.respawnX : e.homeX, ry = b.respawnSet ? b.respawnY : e.homeY, rz = b.respawnSet ? b.respawnZ : e.homeZ;
            const float homeD = std::sqrt((e.x - rx) * (e.x - rx) + (e.y - ry) * (e.y - ry) + (e.z - rz) * (e.z - rz));
            if (g_socialAggro && cai && cai->callForHelp > 0 && homeD > 10.0f) callForHelp(e, cai->callForHelp, nowMs);
        }
        return false;
    };
    // held by spells (stun, fear, confusion, root)
    if (st) {
        if (st->stunned || e.stunnedUntilMs > nowMs) {
            if (casting) cancelSpellCast(e, 35, nowMs);
            if (b.inCombat) touchLeash(b, nowMs);   // parity audit N6: crowd control holds the leash timer
            e.moving = false;
            e.aiNoMelee = true;
            // parity audit N8: CreatureEventAI::UpdateAI runs whatever holds the creature - event
            // timers keep counting (and repeat timers rearm) through stun/fear/evade/script-move/flee;
            // a cast action still fails in castSpell while CC'd, as upstream CheckCast does. They froze.
            aiUpdateEvents(e, b, diff, e.victim != 0, nowMs);
            // parity audit N3 (remainders 13): Creature::Update's leash_range and CallForHelp timers
            // run before the AI whatever holds the creature - only the threat-area extension is held
            // (UNIT_STATE_NO_FREE_MOVE, leashExtMs above). A stunned/feared creature past its
            // leash_range evades and still calls for help; both used to pause until the CC ended.
            if (e.used && e.alive()) leashAndCallChecks();
            return;
        }
        if (st->feared || st->confused) {
            if (casting) cancelSpellCast(e, 35, nowMs);
            if (b.inCombat) touchLeash(b, nowMs);
            if (st->rooted) {   // parity audit N7: root beats fear movement; N8: timers run; N3: leash/call run
                e.moving = false; e.aiNoMelee = true;
                aiUpdateEvents(e, b, diff, e.victim != 0, nowMs);
                if (e.used && e.alive()) leashAndCallChecks();
                return;
            }
            heldMovement(e, *st, nowMs);
            e.aiNoMelee = true;
            aiUpdateEvents(e, b, diff, e.victim != 0, nowMs);   // parity audit N8
            if (e.used && e.alive()) leashAndCallChecks();      // parity audit N3 (remainders 13)
            return;
        }
        e.heldMove = 0;
    }
    // evading: home at a run, nothing touches it; at home full health, REACHED_HOME
    if (b.evading) {
        e.aiNoMelee = true;
        aiUpdateEvents(e, b, diff, e.victim != 0, nowMs);   // parity audit N8: timers run through evade (TIMER_OOC itself still waits for home)
        if (!e.used || !e.alive()) return;
        if (st && st->rooted) { e.moving = false; return; }   // parity audit N7: rooted evade waits out the root
        moveAround(e, e.homeX, e.homeY, e.homeZ, nowMs, 0.5f);
        moveZToward(e, e.homeZ);   // (a flyer / swimmer returns to its height too)
        if (!e.moving) {
            b.evading = false;
            e.aiState = 0;
            // parity audit N6: HomeMovementGenerator::Finalize does not heal - the 1/3-per-5 s regen
            // while returning and after arrival is the whole reset heal, and a NO_AUTOMATIC_REGEN
            // creature stays damaged. (Was: instant full health/mana at the door.)
            e.x = e.homeX; e.y = e.homeY; e.z = e.homeZ; e.o = e.homeO;
            if (b.escortQuest && b.escortWaitLeftMs) {   // Q5: the rest of the waypoint wait, from the return
                b.wpWaitUntil = nowMs + b.escortWaitLeftMs;
                b.escortWaitLeftMs = 0;
            }
            aiEventsOf(e, b, EV_REACHED_HOME, nullptr, nowMs);
            for (Brain::Holder& h : b.events)
                if (h.ev->type == EV_TIMER_OOC) { h.enabled = true; h.time = randRange(rng_, (uint32_t)std::max(0, h.ev->p[0]), (uint32_t)std::max(0, h.ev->p[1])); }
        }
        return;
    }
    // WoWVita EK dungeons: a script's point (Mr. Smite to his chest ...): there, it waits for the script
    if (b.scriptMove) {
        e.aiNoMelee = true;
        aiUpdateEvents(e, b, diff, e.victim != 0, nowMs);   // parity audit N8: timers run through a script move
        if (!e.used || !e.alive()) return;
        if (leashAndCallChecks()) return;   // parity audit N3 (remainders 13): leash_range/CallForHelp run through a script move too
        if (b.scriptMove == 1 && b.scriptHasZ && std::sqrt(dist2(e.x, e.y, b.scriptX, b.scriptY)) <= 0.5f && std::fabs(b.scriptZ - e.z) > 0.01f) {
            // MovePoint straight up / down (Ayamiss's 20 yd climb): a timed move at the creature's speed, the client told the
            // end height (it was one jump)
            const float step = std::max(0.1f, e.speed) * (float)diff / 1000.0f;
            if (std::fabs(b.scriptZ - e.z) <= step) { e.z = b.scriptZ; e.moving = false; e.vertMove = false; b.scriptMove = 2; }
            else { e.z += b.scriptZ > e.z ? step : -step; e.moving = true; e.vertMove = true; e.vertDestZ = b.scriptZ; }
        }
        else if (b.scriptMove == 1) {
            const float d0 = std::sqrt(dist2(e.x, e.y, b.scriptX, b.scriptY));
            // SetWalk / a script's pace (the Lazy Peon walks to his lumber pile): a point move honours
            // runMode and moveSpeed, as the idle point move below already did
            const float savedSpeed = e.speed;
            if (b.moveSpeed > 0.0f) e.speed = b.moveSpeed;
            else if (b.runMode == 0) {
                const CreatureAIInfo* cai = data_ ? data_->creatureAIInfo(e.entry) : nullptr;
                e.speed = b.walkRate > 0.0f ? b.walkRate * 2.5f : (cai && cai->walkSpeed > 0.0f) ? cai->walkSpeed * 2.5f : 2.5f;
            }
            moveToward(e, b.scriptX, b.scriptY, nowMs, 0.5f);
            e.speed = savedSpeed;
            if (b.scriptHasZ) {   // MovePoint to a height: climb / sink as it goes (a flyer, scriptFly set: no ground snap)
                const float d1 = std::sqrt(dist2(e.x, e.y, b.scriptX, b.scriptY));
                e.z = !e.moving || d0 <= 0.01f ? b.scriptZ : e.z + (b.scriptZ - e.z) * std::min(1.0f, 1.0f - d1 / d0);
            }
            if (!e.moving) b.scriptMove = 2;
        }
        else e.moving = false;
        return;
    }
    // fleeing (a script's flee): away, or to a friend who then joins in
    if (b.fleeUntilMs) {
        if (nowMs < b.fleeUntilMs) {
            aiUpdateEvents(e, b, diff, e.victim != 0, nowMs);   // parity audit N8: timers run through fleeing
            if (!e.used || !e.alive()) return;
            if (b.inCombat) touchLeash(b, nowMs);   // UNIT_STATE_FLEEING is in UNIT_STATE_NO_FREE_MOVE: the threat-area timer holds
            if (leashAndCallChecks()) return;      // parity audit N3: but leash_range and CallForHelp keep running while it flees
            if (st && st->rooted) { e.moving = false; e.aiNoMelee = true; return; }
            e.aiNoMelee = true;
            e.target = 0;
            if (b.fleePause) { e.moving = false; return; }   // MoveSeekAssistanceDistract: stands while help answers
            const float saved = e.speed;
            moveAround(e, b.fleeX, b.fleeY, e.z, nowMs, 1.5f);
            e.speed = saved;
            if (!e.moving && !b.seekAssist) {   // (TIMED_FLEEING: on away from the attacker while the time lasts)
                const Entity* v = b.fleeFrom ? entity(b.fleeFrom) : e.victim ? entity(e.victim) : nullptr;   // N7
                const float a = (v ? std::atan2(e.y - v->y, e.x - v->x) : 0.0f) + ((float)rng_.below(200) / 100.0f - 1.0f);
                b.fleeX = e.x + std::cos(a) * 15.0f;
                b.fleeY = e.y + std::sin(a) * 15.0f;
            }
            if (!e.moving && b.seekAssist) {
                // AssistanceMovementGenerator::Finalize: SetNoCallAssistance(false), CallAssistance (same
                // faction within 10 yd, joining after the 1.5 s delay), then distracted for that delay -
                // not an instant join from twice the radius
                b.seekAssist = false;
                b.fleePause = true;
                b.fleeUntilMs = nowMs + kAssistDelay;
                b.calledAssist = false;
                b.noCallAssist = false;
                callAssistance(e, b, nowMs);
            }
            return;
        }
        b.fleeUntilMs = 0;
        b.fleePause = false;
        const CreatureAIInfo* cai = data_->creatureAIInfo(e.entry);
        const CreatureTemplate* ct = data_->creature(e.entry);
        if ((cai && cai->aiName == 3) || (ct && ct->creatureType == 8)) { aiEnterEvade(e, b, nowMs); return; }   // (CritterAI: the escape is over)
    }
    // remainders 15: a script charge (MoveCharge) - at four times run speed, capped at 24, to
    // melee reach less half a yard; on arrival RestoreMovement, and Attack if the script asked
    if (b.chargeTarget) {
        aiUpdateEvents(e, b, diff, e.victim != 0, nowMs);
        if (!e.used || !e.alive()) return;
        if (leashAndCallChecks()) return;
        Entity* v = entity(b.chargeTarget);
        if (!v || !v->alive()) { b.chargeTarget = 0; e.moving = false; return; }
        if (st && st->rooted) { e.moving = false; e.aiNoMelee = true; return; }
        e.aiNoMelee = true;
        e.o = std::atan2(v->y - e.y, v->x - e.x);
        const float saved = e.speed;
        e.speed = std::min(24.0f, saved * 4.0f);   // ChargeMovementGenerator::ComputePath
        moveAround(e, v->x, v->y, v->z, nowMs, std::max(0.5f, meleeReachOf(e, *v) - 0.5f));
        e.speed = saved;
        if (!e.moving) {
            const bool attack = b.chargeAttack;
            b.chargeTarget = 0; b.chargeAttack = false;
            if (attack && canAttack(e, *v)) { e.victim = e.target = v->guid; addThreat(e, v->guid, 1); }
        }
        return;
    }
    // delayed assistance (AssistDelayEvent): each assistant is rechecked with CanAssistTo when the delay
    // lands (it may have been pulled, stunned, pacified or turned passive meanwhile), and a joiner does not
    // then call assistance of its own (SetNoCallAssistance before AttackStart)
    if (b.assistAtMs && nowMs >= b.assistAtMs) {
        b.assistAtMs = 0;
        Entity* v = entity(b.assistVictim);
        if (v && v->alive())
            for (uint64_t g : b.assistList)
                if (Entity* o = entity(g); o && canAssistTo(*o, e, *v, true, false) && respondsToCallForHelp(*o, *v) && canAttack(*o, *v)) {
                    brain(*o, nowMs).noCallAssist = true;
                    brain(*o, nowMs).leashShareGuid = e.guid;   // N6: AssistDelayEvent shares the leash timer
                    o->victim = o->target = v->guid;
                    addThreat(*o, v->guid, 1);
                }
        b.assistList.clear();
    }
    // the target: the top of the threat list, or someone in reach (BasicAI::MoveInLineOfSight)
    if (e.victim) {
        Entity* t = entity(e.victim);
        if (!t || !t->alive() || t->flying) {   // (a dead or flying target falls off the threat list)
            for (int i = 0; i < e.threatCount; ++i)
                if (e.threat[i].who == e.victim) { e.threat[i] = e.threat[--e.threatCount]; break; }
            e.victim = e.target = 0;
        }
    }
    if (!e.victim) {
        const uint64_t top = highestThreatTarget(e);
        if (top) if (Entity* t = entity(top); t && t->alive() && !t->flying) { e.victim = e.target = top; }
    } else if (e.reactState != 0) {   // parity audit F6 / issue #51: Unit::SelectHostileTarget - the taunter, else the threat
        // list (110 % in melee reach / 130 % beyond): before, the first one it hit kept it whatever the threat (a pet's Growl /
        // Torment, a tank's threat did nothing)
        if (const uint64_t nv = selectNextVictim(e)) e.victim = e.target = nv;
    }
    if (e.reactState == 0) { e.victim = e.target = 0; e.threatCount = 0; }   // (SET_REACT_STATE passive: it fights no one)
    const CreatureAIInfo* ai = data_->creatureAIInfo(e.entry);
    if (!e.victim && !b.inCombat) {
        const bool passive = e.reactState != 2 || (ai && ((ai->flagsExtra & (EX_NO_AGGRO | EX_NO_TARGET)) || ai->civilian || ai->aiName == 2 || ai->aiName == 3));
        // vMaNGOS looks (MoveInLineOfSight) about once a second (Visibility.AIRelocationNotifyDelay), not every world step: one
        // that did not see whoever it looked for waits that long before it asks for a line of sight again
        const bool waiting = nowMs < b.nextLookMs;
        bool unseen = false;
        auto sees = [&](Entity& p) {
            if (waiting) return false;
            if (lineOfSight(e, p)) return true;
            unseen = true;
            return false;
        };
        auto consider = [&](Entity* p) {
            if (!p || !p->alive() || e.victim) return;
            if (stealthHidden(e, *p, nowMs)) return;   // (CallAIMoveLOS: unseen, at most an alert)
            const float d = dist2(e.x, e.y, p->x, p->y);
            // OOC line of sight events (any / hostile / not hostile within their range)
            for (Brain::Holder& h : b.events) {
                // parity audit N8: OOC LOS is 3D (plus bounding radii) and needs line of sight - it fired through walls/floors
                if (h.ev->type != EV_OOC_LOS || dist3e(e, *p) > (float)h.ev->p[1] + e.boundingRadius + p->boundingRadius || !sees(*p)) continue;
                const bool hostile = hostileTowards(e, *p);
                if (h.ev->p[0] == 0 || (h.ev->p[0] == 1 && hostile) || (h.ev->p[0] == 2 && !hostile)) aiProcessEvent(e, b, h, p, nowMs);
            }
            if (passive || !hostileTowards(e, *p) || (!canFlyE(e) && std::fabs(e.z - p->z) > kZAttackRange)) return;   // (CanFly: no height limit)
            float range = attackDistance(e, *p);
            // boss_fankriss MoveInLineOfSight: an extremely large aggro radius - a player (not a companion)
            // within 100 yd in line of sight is attacked, unless feigning death (SPELL_AURA_FEIGN_DEATH 66)
            if (e.entry == 15510 && p == player_ && !hasAuraOfType(*p, 66)) range = std::max(range, 100.0f);
            // remainders 53: boss_huhuran MoveInLineOfSight - 80 yd (anyone she can attack,
            // unless feigning); boss_bug_trio - 60 yd, players only. Both used the pack's
            // ordinary detection range before, so the raid could stand far closer than vanilla.
            if (e.entry == 15509 && !hasAuraOfType(*p, 66)) range = std::max(range, 80.0f);
            if ((e.entry == 15511 || e.entry == 15543 || e.entry == 15544) && p == player_ && !hasAuraOfType(*p, 66))
                range = std::max(range, 60.0f);
            if (d <= range && !inaccessibleFor(e, *p) && sees(*p)) { e.victim = e.target = p->guid; addThreat(e, p->guid, 1); }   // (batch A: it must see you; INHB: IsInAccessablePlaceFor)
        };
        consider(player_);
        for (Entity* bt : bots_) consider(bt);
        if (!e.used) return;
        if (unseen && !e.victim) b.nextLookMs = nowMs + 1000;
        // parity pass, GuardAI::MoveInLineOfSight: a guard takes on what attacks its friends (the party, townsfolk) within 30 yd
        if (!e.victim && g_realm.guardsHelp && ai && (ai->aiName == 4 || ai->aiName == 5) && ((nowMs / 250 + e.guid) & 3) == 0)
            for (Entity& o : pool_) {
                if (!o.used || o.objType != 3 || !o.alive() || !o.victim || &o == &e || o.petOwner) continue;
                const Entity* ov = entity(o.victim);
                // (IsHostileToPlayers, or attacking a friend of the guard's; the faction table here is the players' view)
                if (!ov || !ov->alive() || hostileTowards(e, *ov) || (!hostileTowards(e, o) && !(player_ && hostileTowards(o, *player_))) ||
                    unitImmune(e, o) || unitImmune(o, e) || (o.npcFlags & 3u))
                    continue;
                if (dist2(e.x, e.y, o.x, o.y) > 30.0f || std::fabs(e.z - o.z) > kZAttackRange) continue;
                e.victim = e.target = o.guid;
                addThreat(e, o.guid, 1);
                break;
            }
    }
    if (!e.victim) {
        if (b.inCombat) { aiEnterEvade(e, b, nowMs); return; }   // nobody left to fight: home
        e.aiNoMelee = true;
        e.aiState = 0;
        aiUpdateEvents(e, b, diff, false, nowMs);
        if (!e.used || !e.alive()) return;
        if (!casting && e.standState == 0) aiIdleMovement(e, b, nowMs);
        else e.moving = false;
        return;
    }
    Entity* t = entity(e.victim);
    if (!b.inCombat) {
        aiEnterCombat(e, b, *t, nowMs);
        if (!e.used || !e.alive() || !e.victim) return;
        t = entity(e.victim);
        if (!t) return;
    }
    e.aiState = 2;
    // leashing (Creature::IsOutOfThreatArea, leash_range) every 3 s; calling for help every 1 s away from home
    if (leashAndCallChecks()) return;
    // EventAI, then the spell list - but not past 3 s unreachable: Creature::Update skips
    // UpdateAI while IsEvadeBecauseTargetNotReachable (the chase movement itself goes on, and
    // its clock with it, until the 24 s evade in chaseTo)
    if (b.unreachableMs <= 3000) {
        aiUpdateEvents(e, b, diff, true, nowMs);
        if (!e.used || !e.alive() || !e.victim) return;
        aiSpellsList(e, b, diff, nowMs);
    }
    if (!e.used || !e.alive() || !e.victim) return;
    t = entity(e.victim);
    if (!t) return;
    // chase into melee (unless a ranged spell or a script holds it), face the target
    const UnitSpellState* st2 = spellStateIf(e);
    const bool castingNow = st2 && (st2->castSpell || st2->channelSpell);
    e.aiNoMelee = !b.meleeAttack || castingNow;
    e.o = std::atan2(t->y - e.y, t->x - e.x);
    if (castingNow) { e.moving = false; return; }
    if (b.idleMoving && !b.combatMovement) {   // a script's MovePoint in a fight (its chase off): the point, then MovementInform
        const float savedSpeed = e.speed;
        if (b.moveSpeed > 0.0f) e.speed = b.moveSpeed;
        moveToward(e, b.idleX, b.idleY, nowMs, 0.5f);
        e.speed = savedSpeed;
        if (!e.moving) {
            b.idleMoving = false; b.idleHasZ = false; b.moveSpeed = 0;
            if (b.moveOrientSet) { e.o = b.moveOrient; b.moveOrientSet = false; }
            if (b.movePoint) { movedPoint_ = b.movePoint; b.movePoint = 0; aiEventsOf(e, b, EV_MOVEMENT_INFORM, nullptr, nowMs); movedPoint_ = 0; }
        }
        return;
    }
    ChaseState& csee = chase_[e.guid];   // (batch A: a wall between: no swings, keep going round - looked at 4 times a second)
    if (nowMs >= csee.seenNextMs) { csee.seenNextMs = nowMs + 250; csee.seen = lineOfSight(e, *t); }
    const bool unseen = !csee.seen;
    if (unseen) e.aiNoMelee = true;
    if ((!st2 || !st2->rooted) && b.combatMovement && b.chaseDist > 0.0f) {
        // N9 remainders 17: a scripted MoveChase holds its distance (and angle round the target)
        const float tx = t->x + std::cos(t->o + b.chaseAngle) * b.chaseDist;
        const float ty = t->y + std::sin(t->o + b.chaseAngle) * b.chaseDist;
        if (dist2(e.x, e.y, tx, ty) > 0.5f * 0.5f) moveToward(e, tx, ty, nowMs, 0.5f);
        else e.moving = false;
    } else if ((!st2 || !st2->rooted) && b.combatMovement && (dist2(e.x, e.y, t->x, t->y) > meleeReachOf(e, *t) || unseen))
        chaseTo(e, *t, nowMs, std::max(1.0f, e.combatReach + t->boundingRadius) * 0.9f);   // (batch A: round walls)
    else {
        e.moving = false;   // (in reach, rooted, or a ranged caster holding its place)
        if ((!st2 || !st2->rooted) && b.combatMovement) moveZToward(e, t->z);   // (a flyer / swimmer closes the height too: melee reach is 3D)
    }
}

}  // namespace offline
}  // namespace w3n

namespace w3n {
namespace offline {
// Creature::PauseOutOfCombatMovement (NPC_MOVEMENT_PAUSE_TIME 180 s), called from the gossip / quest / vendor / battlemaster
// hello and a gossip select unless the creature has CREATURE_FLAG_EXTRA_NO_MOVEMENT_PAUSE (0x20); not in combat
void World::pauseOutOfCombatMovement(Entity& e, uint32_t nowMs) {
    if (e.objType != 3 || !e.alive() || e.victim || !data_) return;
    auto it = brains_.find(e.guid);
    if (it == brains_.end() || it->second.inCombat || it->second.escortQuest) return;
    const CreatureAIInfo* ai = data_->creatureAIInfo(e.entry);
    if (ai && (ai->flagsExtra & 0x20u)) return;
    it->second.talkPauseUntil = nowMs + 180000u;
    e.moving = false;
}
}  // namespace offline
}  // namespace w3n
