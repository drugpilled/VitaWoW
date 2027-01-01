// offline_spells.cpp — WoWVita step 2: whole spells in the offline world (the player's). Spell.dbc rows from the pack
// (vMaNGOS spell_template), the game's cast-time / duration / range / radius tables (spellidx.txt), and what a 1.12
// server does with them: checks (power, reagents, range, cooldowns, stances, combo points, caster / target states), cast
// and channel times, the targets of each effect (self, the target, chains, cones, areas around the caster / the target /
// a point, the party), the effects (damage, weapon strikes, heals, auras, energize, leech, dispel, interrupt, charge,
// combo points, triggers, learning ...), auras (periodic damage / heal / energize / leech / trigger, stats, resistances,
// attack power, damage and healing done / taken, speed, stun / root / fear / silence / pacify, absorbs, damage shields,
// shapeshift forms and stances, stealth), persistent areas (Blizzard, Consecration), the player's stats from the pack's
// level tables and worn gear, the attack table of the player's swings, rage, energy, mana and health regeneration.
// Formulas: mangos-zero / vMaNGOS (Player::UpdateStats, Unit::RollMeleeOutcomeAgainst, SpellEffects, SpellAuras).
#include <set>
#include <algorithm>
#include <cmath>
#include <cstring>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
// vMaNGOS Spell::TakeAmmo: ranged effects that do not consume projectiles.
constexpr bool ammoExempt(uint32_t spell) {
    return spell == 2094 || spell == 13099 || spell == 13119 || spell == 23577;
}
inline float frand01(Rng& r) { return (float)r.below(1000000) / 1000000.0f; }
inline float d2(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
inline float d3(const Entity& a, const Entity& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
inline float frand(Rng& r) { return (float)r.below(1000000) / 1000000.0f; }

// SpellEffects (1.12)
enum : uint32_t {
    E_INSTAKILL = 1, E_SCHOOL_DAMAGE = 2, E_DUMMY = 3, E_TELEPORT = 5, E_TELEPORT_FACE_CASTER = 43, E_APPLY_AURA = 6, E_POWER_DRAIN = 8, E_LEECH = 9,
    E_HEAL = 10, E_WEAPON_NOSCHOOL = 17, E_RESURRECT = 18, E_EXTRA_ATTACKS = 19, E_CREATE_ITEM = 24, E_PERSISTENT_AREA = 27,
    E_LEAP = 29, E_ENERGIZE = 30, E_WEAPON_PERCENT = 31, E_AREA_AURA_PARTY = 35, E_LEARN_SPELL = 36, E_DISPEL = 38,
    E_WEAPON_DAMAGE = 58, E_POWER_BURN = 62, E_THREAT = 63, E_TRIGGER_SPELL = 64, E_HEAL_MAX_HEALTH = 67,
    E_INTERRUPT = 68, E_ATTACK = 78, E_ADD_COMBO = 80, E_CHARGE = 96, E_KNOCK_BACK = 98, E_DISPEL_MECHANIC = 108,
    E_ATTACK_ME = 114, E_NORMALIZED_WEAPON = 121, E_MODIFY_THREAT_PCT = 125, E_SCRIPT = 77, E_HEALTH_FUNNEL = 65,
};
// AuraType (1.12)
enum : uint32_t {
    A_PERIODIC_DAMAGE = 3, A_DUMMY = 4, A_CONFUSE = 5, A_FEAR = 7, A_PERIODIC_HEAL = 8, A_ATTACKSPEED = 9, A_THREAT = 10,
    A_TAUNT = 11, A_STUN = 12, A_DAMAGE_DONE = 13, A_DAMAGE_TAKEN = 14, A_DAMAGE_SHIELD = 15, A_STEALTH = 16,
    A_RESISTANCE = 22, A_PERIODIC_TRIGGER = 23, A_PERIODIC_ENERGIZE = 24, A_PACIFY = 25, A_ROOT = 26, A_SILENCE = 27,
    A_STAT = 29, A_INCREASE_SPEED = 31, A_MOUNTED_SPEED = 32, A_DECREASE_SPEED = 33, A_INCREASE_HEALTH = 34,
    A_INCREASE_ENERGY = 35, A_SHAPESHIFT = 36, A_PROC_TRIGGER_SPELL = 42, A_PROC_TRIGGER_DAMAGE = 43, A_PARRY_PCT = 47,
    A_DODGE_PCT = 49, A_BLOCK_PCT = 51, A_CRIT_PCT = 52, A_PERIODIC_LEECH = 53, A_HIT_CHANCE = 54, A_SPELL_HIT = 55,
    A_SPELL_CRIT = 57, A_PACIFY_SILENCE = 60, A_PERIODIC_MANA_LEECH = 64, A_CAST_SPEED = 65, A_SCHOOL_ABSORB = 69,
    A_SPELL_CRIT_SCHOOL = 71, A_MOUNTED = 78, A_DAMAGE_PCT_DONE = 79, A_PERCENT_STAT = 80, A_BASE_RESISTANCE = 83,
    A_REGEN = 84, A_POWER_REGEN = 85, A_DAMAGE_PCT_TAKEN = 87, A_HEALTH_REGEN_PCT = 88, A_PERIODIC_DAMAGE_PCT = 89,
    A_MANA_SHIELD = 97, A_ATTACK_POWER = 99, A_RESISTANCE_PCT = 101, A_TOTAL_THREAT = 103, A_POWER_REGEN_PCT = 110,
    A_HEALING = 115, A_REGEN_IN_COMBAT = 116, A_HEALING_PCT = 118, A_RANGED_ATTACK_POWER = 124, A_SPEED_ALWAYS = 129,
    A_HEALTH_PCT = 133, A_MANA_REGEN_INTERRUPT = 134, A_HEALING_DONE = 135, A_HEALING_DONE_PCT = 136,
    A_TOTAL_STAT_PCT = 137, A_MELEE_HASTE = 138, A_RANGED_HASTE = 140, A_BASE_RESISTANCE_PCT = 142,
    A_RESISTANCE_EXCLUSIVE = 143, A_SHIELD_BLOCKVALUE = 158,
};
// Targets (1.12 SpellTarget)
enum : uint32_t {
    T_SELF = 1, T_RANDOM_ENEMY_CHAIN = 2, T_PET = 5, T_CHAIN_DAMAGE = 6, T_AREA_INSTANT = 7, T_AREA_CUSTOM = 8,
    T_ALL_ENEMY_IN_AREA = 15, T_ALL_ENEMY_IN_AREA_INSTANT = 16, T_ALL_PARTY_AROUND_CASTER = 20, T_SINGLE_FRIEND = 21,
    T_CASTER_COORDS = 22, T_IN_FRONT = 24, T_DUELVSPLAYER = 25, T_ALL_ENEMY_IN_AREA_CHANNELED = 28,
    T_ALL_FRIENDLY_AROUND_CASTER = 30, T_ALL_FRIENDLY_IN_AREA = 31, T_ALL_PARTY = 33, T_ALL_PARTY_AROUND_CASTER_2 = 34,
    T_SINGLE_PARTY = 35, T_AREA_PARTY = 37, T_CHAIN_HEAL = 45, T_CURRENT_ENEMY_COORDS = 53, T_LARGE_FRONT_CONE = 54,
    T_ALL_RAID_AROUND_CASTER = 56, T_SINGLE_FRIEND_2 = 57, T_NARROW_FRONT_CONE = 60, T_AREA_PARTY_AND_CLASS = 61,
};
constexpr uint32_t ATTR_RANGED = 0x2, ATTR_ON_NEXT_SWING = 0x4, ATTR_ABILITY = 0x10, ATTR_PASSIVE = 0x40, ATTR_HIDDEN = 0x80,
                   ATTR_STOP_ATTACK = 0x100000, ATTR_CANT_CRIT = 0x20000000, ATTR_ON_NEXT_SWING_2 = 0x400;
constexpr uint32_t ATTREX_CHANNELED_1 = 0x4, ATTREX_CHANNELED_2 = 0x40, ATTREX_REQ_COMBO_POINTS = 0x100000 | 0x400000;
constexpr uint32_t kSchoolMask[7] = {1, 2, 4, 8, 16, 32, 64};

bool isPositiveEffect(const SpellInfo& s, int k) {
    switch (s.effect[k]) {
        case E_HEAL: case E_HEAL_MAX_HEALTH: case E_ENERGIZE: case E_LEARN_SPELL: case E_RESURRECT: return true;
        case E_SCHOOL_DAMAGE: case E_WEAPON_DAMAGE: case E_WEAPON_NOSCHOOL: case E_NORMALIZED_WEAPON: case E_WEAPON_PERCENT:
        case E_LEECH: case E_POWER_DRAIN: case E_POWER_BURN: case E_INTERRUPT: case E_INSTAKILL: return false;
        default: break;
    }
    if (s.effect[k] == E_APPLY_AURA || s.effect[k] == E_AREA_AURA_PARTY || s.effect[k] == E_PERSISTENT_AREA) {
        switch (s.aura[k]) {
            case A_PERIODIC_DAMAGE: case A_PERIODIC_LEECH: case A_PERIODIC_MANA_LEECH: case A_STUN: case A_ROOT:
            case A_FEAR: case A_CONFUSE: case A_SILENCE: case A_PACIFY: case A_PACIFY_SILENCE: case A_DECREASE_SPEED:
            case A_PERIODIC_DAMAGE_PCT: case A_TAUNT:
                return false;
            case A_STAT: case A_RESISTANCE: case A_ATTACK_POWER: case A_DAMAGE_DONE: case A_HIT_CHANCE: case A_CRIT_PCT:
                return s.basePoints[k] + 1 >= 0;
            case A_DAMAGE_PCT_TAKEN: case A_DAMAGE_TAKEN: return s.basePoints[k] + 1 <= 0;
            case A_ATTACKSPEED: case A_MELEE_HASTE: return s.basePoints[k] + 1 >= 0;
            default: break;
        }
    }
    // the implicit targets decide the rest: an enemy target means a harmful spell
    const uint32_t t = s.targetA[k];
    if (t == T_CHAIN_DAMAGE || t == T_ALL_ENEMY_IN_AREA || t == T_ALL_ENEMY_IN_AREA_INSTANT || t == T_ALL_ENEMY_IN_AREA_CHANNELED ||
        t == T_IN_FRONT || t == T_LARGE_FRONT_CONE || t == T_NARROW_FRONT_CONE || t == T_CURRENT_ENEMY_COORDS)
        return false;
    return true;
}

// vMaNGOS SpellEntry::IsPositiveSpell / IsPositiveEffect / IsPositiveTarget (the version the proc code uses; the engine's own
// isPositiveSpell above is a target-based simplification used by the casting checks)
static bool vmPositiveTarget(uint32_t a, uint32_t b) {
    switch (a) {
        case 6: case 15: case 16: case 24: case 28: case 53: return false;
        case 22: return b == 33 || b == 30 || b == 7;
        default: break;
    }
    if (b) return vmPositiveTarget(b, 0);
    return true;
}
static bool vmPositiveEffect(const WorldData* d, const SpellInfo& s, int k) {
    if (s.family == 5 && (s.familyFlags & 0x40ull) && s.icon == 937 && s.visual == 5423) return true;   // Hellfire
    switch (s.effect[k]) {
        case 3: if (s.id == 10258 || s.id == 18153) return true; break;   // DUMMY
        case 10: case 36: case 44: return true;                            // HEAL, LEARN_SPELL, SKILL_STEP
        case 1:   // INSTAKILL: Suicide is positive, so is the warlock's Sacrifice
            if (s.targetA[k] == 1 && s.targetB[k] == 0) return true;
            return s.family == 5 && s.name.rfind("Sacrifice", 0) == 0;
        case 6: {   // APPLY_AURA
            const int32_t simple = s.basePoints[k] + (int32_t)s.baseDice[k];
            switch (s.aura[k]) {
                case 4: if (s.id == 27184 || s.id == 27190 || s.id == 27191 || s.id == 27201 || s.id == 27202 || s.id == 27203) return true;
                        if (s.id == 13139 || s.id == 23445) return false;
                        break;
                case 13: case 22: case 29: case 30: case 49: case 118: case 135: if (simple < 0) return false; break;
                case 14: if (simple < 0) return true; break;
                case 57: case 133: case 79: if (simple > 0) return true; break;
                case 34: case 109: return true;
                case 23:
                    if (s.id != s.triggerSpell[k] && d)   // a negative trigger aimed at a positive target makes this negative
                        if (const SpellInfo* ts = d->spellInfo(s.triggerSpell[k]))
                            for (int i = 0; i < 3; ++i)
                                if (ts->effect[i] && vmPositiveTarget(ts->targetA[i], ts->targetB[i]) && !vmPositiveEffect(d, *ts, i)) return false;
                    break;
                case 12: if (k == 0 && !s.effect[1] && !s.effect[2]) return false; break;
                case 60: return s.id == 24740;
                case 27: return s.id == 24732;
                case 26: case 95: case 53: case 68: case 89: case 91: return false;
                case 3: if (s.targetA[k] == 1) return false; break;
                case 33:
                    if (s.targetA[k] == 1 && s.family == 0) return false;
                    if ((s.attributes & 0x04000000u) && k == 0) return false;
                    break;
                case 61: if (s.id == 802) return true; break;
                case 77: { const int32_t m = s.miscValue[k]; if (m == 16 || m == 19 || m == 21 || m == 25) return false; break; }
                case 107: case 108: if (s.miscValue[k] == 14 && simple > 0) return false; break;
                default: break;
            }
            break;
        }
        default: break;
    }
    if (!vmPositiveTarget(s.targetA[k], s.targetB[k])) return false;
    if (s.attributes & 0x04000000u) return false;   // SPELL_ATTR_AURA_IS_DEBUFF
    return true;
}
bool vmPositiveSpell(const WorldData* d, const SpellInfo& s) {
    if (s.attributes & 0x04000000u) return false;
    for (int k = 0; k < 3; ++k)
        if (s.effect[k] && !vmPositiveEffect(d, s, k)) return false;
    return true;
}

// vMaNGOS Spell::Spell (the proc flags): what a cast gives its caster (atk) and its targets (vic)
static bool spellIsHeal(const SpellInfo& s) {   // SpellInternal::IsHealSpell
    if (s.family == 10 && (s.name.rfind("Holy Light", 0) == 0 || s.name.rfind("Flash of Light", 0) == 0)) return true;
    for (int k = 0; k < 3; ++k) {
        if (s.effect[k] == 10 || s.effect[k] == 67) return true;
        if ((s.effect[k] == 6 || s.effect[k] == 35 || s.effect[k] == 65 || s.effect[k] == 119 || s.effect[k] == 128) && s.aura[k] == 8) return true;
    }
    return false;
}
static void spellProcFlags(const SpellInfo& s, bool positive, uint32_t& atk, uint32_t& vic) {
    atk = vic = 0;
    if (s.attrEx3 & 0x00010000) return;   // SUPPRESS_CASTER_PROCS (the target side is the same attribute pair; both are rare)
    if (s.dmgClass == 2) {   // melee ability
        atk = 0x10; vic = 0x20;
        if (s.attributes & (0x4 | 0x400)) { atk |= 0x4; vic |= 0x8; }   // next-swing spells also count as a swing
    } else if (s.dmgClass == 3) {   // ranged
        if (s.attrEx2 & 0x20) { atk = 0x40; vic = 0x80; }
        else if (s.id == 2094 || s.id == 23577) { atk = vic = 0; }
        else { atk = 0x100; vic = 0x200; }
    } else if (positive) {
        if (spellIsHeal(s)) { atk = 0x4000; vic = 0x8000; } else { atk = 0x400; vic = 0x800; }
    } else if (s.attrEx2 & 0x20) { atk = 0x40; vic = 0x80; }
    else if (s.attrEx3 & 0x02000000) { atk = 0x40000; vic = 0x80000; }
    else if (s.dmgClass == 1) { atk = 0x10000; vic = 0x20000; }
    else { atk = 0x1000; vic = 0x2000; }
    if (s.family == 9 && (s.familyFlags & 0x1Cull)) atk |= 0x200000;   // hunter trap effects (Entrapment): Immolation / Explosive, Freezing, Frost
}

bool isPositiveSpell(const SpellInfo& s) {
    for (int k = 0; k < 3; ++k)
        if (s.effect[k] && !isPositiveEffect(s, k)) return false;
    return true;
}

// WoWVita step 4: the trade spells (gathering, skinning, crafting, fishing, skill steps) - neither help nor harm
bool isTradeSpell(const SpellInfo& s) {
    for (int k = 0; k < 3; ++k)
        if (s.effect[k] == 33 || s.effect[k] == 95 || s.effect[k] == 71 || s.effect[k] == 24 || s.effect[k] == 50 || s.effect[k] == 76 ||
            s.effect[k] == 44 || s.effect[k] == 118 || s.effect[k] == 47)
            return true;
    return false;
}

bool needsTarget(const SpellInfo& s) {
    for (int k = 0; k < 3; ++k) {
        const uint32_t t = s.targetA[k];
        if (t == T_CHAIN_DAMAGE || t == T_DUELVSPLAYER || t == T_SINGLE_FRIEND || t == T_SINGLE_FRIEND_2 || t == T_SINGLE_PARTY ||
            t == T_CHAIN_HEAL || t == T_CURRENT_ENEMY_COORDS || t == 23 || t == 26)   // (23 / 26: an object)
            return true;
    }
    return false;
}

// warrior stances, Shadowform and Stealth are "stances": spells without a form mask still work in them
bool formActsShifted(uint8_t form) {
    switch (form) {
        case 0: case 17: case 18: case 19: case 28: case 30: case 32: return false;
        default: return true;
    }
}
uint8_t shapeshiftError(const SpellInfo& s, uint8_t form) {
    const uint32_t mask = form ? 1u << (form - 1) : 0u;
    if (mask & s.stancesNot) return 61;                          // NOT_SHAPESHIFT
    if (mask & s.stances) return 0;
    if (formActsShifted(form)) {
        if (s.attributes & 0x10000) return 61;                   // SPELL_ATTR_NOT_SHAPESHIFT
        if (s.stances) return 86;                                // ONLY_SHAPESHIFT
    } else if (!(s.attrEx2 & 0x80000) && s.stances) {            // SPELL_ATTR_EX2_NOT_NEED_SHAPESHIFT
        return 86;
    }
    return 0;
}

bool isChanneled(const SpellInfo& s) { return (s.attrEx & (ATTREX_CHANNELED_1 | ATTREX_CHANNELED_2)) != 0; }
bool isWeaponStrike(const SpellInfo& s) {
    for (int k = 0; k < 3; ++k)
        if (s.effect[k] == E_WEAPON_DAMAGE || s.effect[k] == E_WEAPON_NOSCHOOL || s.effect[k] == E_NORMALIZED_WEAPON ||
            s.effect[k] == E_WEAPON_PERCENT)
            return true;
    return false;
}
bool usesComboPoints(const SpellInfo& s) {
    if (s.attrEx & ATTREX_REQ_COMBO_POINTS) return true;
    for (int k = 0; k < 3; ++k)
        if (s.pointsPerCombo[k] != 0.0f) return true;
    return false;
}

// display ids of the druid / shaman forms (race-specific where the original is)
uint32_t formDisplay(uint8_t form, uint8_t race) {
    const bool tauren = race == 6;
    switch (form) {
        case 1: return tauren ? 8571 : 892;      // cat
        case 3: return 632;                      // travel
        case 4: return 2428;                     // aquatic
        case 5: case 8: return tauren ? 2289 : 2281;   // bear / dire bear
        case 16: return 4613;                    // ghost wolf
        case 31: return tauren ? 15375 : 15374;  // moonkin
        case 32: return 16031;                   // Spirit of Redemption (SpellAuras GetShapeshiftModel)
        default: return 0;
    }
}
}  // namespace

// ---------------------------------------------------------------- the spell book
bool World::knowsWholeSpell(uint32_t spell) const {
    return std::find(spellBook_.begin(), spellBook_.end(), spell) != spellBook_.end();
}

bool World::learnSpell(uint32_t spell, bool announce) {
    if (!spell || knowsWholeSpell(spell)) return false;
    spellBook_.push_back(spell);
    grantSkillsOf(spell);   // WoWVita step 3
    if (const SpellInfo* ls = data_ ? data_->spellInfo(spell) : nullptr)   // step 4: a profession's rank (SKILL 118 / SKILL_STEP 44)
        for (int k = 0; k < 3; ++k)
            if ((ls->effect[k] == 118 || ls->effect[k] == 44) && player_) skillStepEffect(*ls, k, effectValue(*player_, *ls, k, 0));
    if (announce && player_) emit(SimEvent::Message, player_->guid, 0, spell, 0, 0, 0xFE);   // flags 0xFE: learned
    const SpellInfo* s = data_ ? data_->spellInfo(spell) : nullptr;
    if (s && (s->attributes & ATTR_PASSIVE) && player_) applyPassives(*player_);
    return true;
}

uint32_t World::xpToNext(uint32_t level) const {
    if (data_ && level < data_->xpForLevel.size() && data_->xpForLevel[level]) return data_->xpForLevel[level];
    return 400u + (level ? level - 1 : 0) * 300u;
}

// ---------------------------------------------------------------- stats (Player::UpdateStats, 1.12 formulas)
void World::initPlayerFromTables(Entity& p) {
    if (!data_) return;
    spellState_.erase(p.guid);
    p.nextLevelXp = xpToNext(p.level);
    if (p.levelXp >= p.nextLevelXp) p.levelXp = p.nextLevelXp ? p.nextLevelXp - 1 : 0;
    const int32_t hp = p.hp, power = p.power;
    const bool fresh = freshPlayer_ || hp <= 0;   // a new character: full health and mana
    freshPlayer_ = false;
    const bool hadSkills = !skills_.empty();
    refreshSkills();   // WoWVita step 3: the skills of the book (old characters get theirs here)
    if (!hadSkills && !fresh)   // a character from before skills existed: its weapons and defense at the level's maximum
        for (auto& kv : skills_)
            if (skillCategory(kv.first) == 6 && kv.second.max > 1) kv.second.value = kv.second.max;
    applyPassives(p);   // (recalculates the stats)
    if (!pendingAuras_.empty() || !pendingCooldowns_.empty()) {   // save 23: the buffs and cooldowns it comes back with
        restoreAuras(p, pendingAuras_, now_, pendingAwaySec_);
        UnitSpellState& cs = spellState(p);
        for (const SavedCooldown& c : pendingCooldowns_) {
            if (c.endUnix <= pendingUnix_) continue;
            const uint32_t left = (uint32_t)std::min<int64_t>((int64_t)(c.endUnix - pendingUnix_) * 1000, 0x7FFFFFFF);
            (c.category ? cs.categoryEnd : cs.cooldownEnd)[c.id] = now_ + left;
            if (left > 60000) { char b[120]; snprintf(b, sizeof b, "cooldown restore: %s %u, %u s left (saved end %u, now %lld)", c.category ? "category" : "spell", c.id, left / 1000u, (unsigned)c.endUnix, (long long)pendingUnix_); diag.push_back(b); }
        }
        pendingAuras_.clear();
        pendingCooldowns_.clear();
    }
    p.hp = fresh ? (int32_t)p.maxHp : std::min<int32_t>(hp, (int32_t)p.maxHp);
    if (p.powerType == 0) p.power = fresh ? (int32_t)p.maxPower : std::min<int32_t>(power, (int32_t)p.maxPower);
    else if (p.powerType == 1) p.power = 0;
    else if (p.powerType == 3) p.power = (int32_t)p.maxPower;
    // a warrior is always in a stance (Battle Stance at first, as a new character on the original)
    if (profiles_[0].cls == 1 && knowsWholeSpell(2457) && !spellState(p).form) castSpell(p, 2457, p.guid, nullptr, now_, true, 0);
}

// vMaNGOS Player::SaveAura: not the passive ones, the channeled ones, the ones that leave / enter the world cancels, the
// charm / possess / sight ones; a hostile one is kept without its caster only when it does not need one to go on (a sickness,
// a curse: not a damage over time, a stun, a root, a fear)
std::vector<SavedAura> World::savedAuras(const Entity& e) const {
    std::vector<SavedAura> out;
    const UnitSpellState* st = spellStateIf(e);
    if (!st || !data_) return out;
    for (int i = 0; i < st->auraCount; ++i) {
        const EAura& a = st->auras[i];
        const SpellInfo* s = data_->spellInfo(a.spell);
        if (!s || a.passive) continue;
        if (s->auraInterruptFlags & (0x00080000u | 0x00400000u)) continue;
        if (s->attrEx & (0x4u | 0x40u)) continue;
        bool skip = false, needsCaster = false;
        for (int k = 0; k < 3; ++k) {
            if (!(a.effMask & (1 << k))) continue;
            const uint16_t t = a.type[k];
            if (t == 1 || t == 2 || t == 6 || t == 76 || t == 177) skip = true;
            if (t == A_PERIODIC_DAMAGE || t == A_PERIODIC_LEECH || t == A_STUN || t == A_ROOT || t == A_FEAR || t == A_CONFUSE || t == A_TAUNT) needsCaster = true;
        }
        if (skip || (needsCaster && !a.positive && a.caster != e.guid)) continue;
        SavedAura sa;
        sa.spell = a.spell;
        sa.caster = a.caster == e.guid ? 0 : a.caster;
        sa.stacks = a.stacks; sa.effMask = a.effMask; sa.charges = (uint16_t)std::max<int>(0, a.charges);
        sa.maxMs = a.durationMs;
        sa.leftMs = a.endMs ? (a.endMs > now_ ? a.endMs - now_ : 1u) : 0u;
        for (int k = 0; k < 3; ++k) sa.amount[k] = a.amount[k];
        sa.hasAmount = true;
        out.push_back(sa);
    }
    return out;
}

std::vector<SavedCooldown> World::savedCooldowns(const Entity& e, int64_t unixNow) const {
    std::vector<SavedCooldown> out;
    const UnitSpellState* st = spellStateIf(e);
    if (!st) return out;
    for (const auto& kv : st->cooldownEnd)
        if (kv.second > now_ + 1000) out.push_back({kv.first, 0, (uint32_t)(unixNow + (kv.second - now_ + 999) / 1000)});
    for (const auto& kv : st->categoryEnd)
        if (kv.second > now_ + 1000) out.push_back({kv.first, 1, (uint32_t)(unixNow + (kv.second - now_ + 999) / 1000)});
    std::sort(out.begin(), out.end(), [](const SavedCooldown& a, const SavedCooldown& b) { return a.category != b.category ? a.category < b.category : a.id < b.id; });
    return out;
}

// vMaNGOS Player::LoadAura: the stored numbers go back as they were (an export from the online game has none: they are worked
// out as if the character had cast it); a duration that runs while away (SPELL_ATTR_EX4_AURA_EXPIRES_OFFLINE) ran down meanwhile
void World::restoreAuras(Entity& e, const std::vector<SavedAura>& v, uint32_t nowMs, int64_t secondsAway) {
    if (!data_) return;
    UnitSpellState& st = spellState(e);
    for (const SavedAura& sa : v) {
        const SpellInfo* s = data_->spellInfo(sa.spell);
        if (!s || st.auraCount >= UnitSpellState::kMaxAuras) continue;
        bool dup = false;
        for (int i = 0; i < st.auraCount; ++i) dup = dup || (st.auras[i].spell == s->id && !st.auras[i].passive);
        if (dup) continue;
        uint8_t mask = sa.effMask;
        if (!mask) for (int k = 0; k < 3; ++k) if (s->effect[k] == E_APPLY_AURA && s->aura[k]) mask |= (uint8_t)(1 << k);
        EAura a;
        a.spell = s->id;
        a.caster = sa.caster && entity(sa.caster) ? sa.caster : e.guid;
        a.positive = isPositiveSpell(*s);
        a.startMs = nowMs;
        a.casterLevel = e.level;
        uint8_t shape = 0xFF;
        for (int k = 0; k < 3; ++k) {
            if (!(mask & (1 << k)) || s->effect[k] != E_APPLY_AURA || !s->aura[k]) continue;
            a.effMask |= (uint8_t)(1 << k);
            a.type[k] = (uint16_t)s->aura[k];
            a.misc[k] = s->miscValue[k];
            a.amount[k] = sa.hasAmount ? sa.amount[k] : effectValue(e, *s, k, 0);
            a.period[k] = s->amplitude[k];
            a.nextTick[k] = a.period[k] ? nowMs + a.period[k] : 0;
            if (s->aura[k] == A_SHAPESHIFT) shape = (uint8_t)s->miscValue[k];
        }
        if (!a.effMask) continue;
        a.stacks = (uint8_t)std::max<int>(1, std::min<int>(sa.stacks, std::max<int>(1, s->stackAmount)));
        a.charges = s->procCharges ? (int16_t)(sa.charges ? sa.charges : s->procCharges) : (int16_t)0;
        int64_t left = sa.leftMs, maxMs = sa.maxMs;
        if (!sa.hasAmount && !left) {   // an export: the client did not know a time left; the spell's own duration, or none
            const int32_t dur = data_->durationMs(*s, e.level);
            if (dur > 0) { left = dur; maxMs = dur; }
        }
        if (!sa.hasAmount && left && !maxMs) maxMs = left;
        if ((s->attrEx4 & 0x4u) && left > 0) {
            if (left <= secondsAway * 1000) continue;
            left -= secondsAway * 1000;
        }
        a.durationMs = (uint32_t)std::max<int64_t>(0, maxMs);
        a.endMs = (left > 0 || maxMs > 0) ? nowMs + (uint32_t)std::max<int64_t>(1, left) : 0;
        st.auras[st.auraCount++] = a;
        // Player::_LoadAuras loads the stored auras one by one and each AddSpellAuraHolder
        // runs its handlers as it lands, so the breath multiplier is whatever the LAST
        // breath aura loaded set: a MOD_WATER_BREATHING aura stored after Water Breathing
        // leaves the bar running at the MOD interval, and the other order zeroes it.
        // Replay the handlers in the stored order, effect by effect, as upstream does.
        for (int k = 0; k < 3; ++k)
            if ((a.effMask & (1 << k)) && (a.type[k] == 82 || a.type[k] == 155))
                breathAuraChanged(e, a.type[k], true);
        if (shape != 0xFF) formBoosts(e, shape, true, nowMs);
    }
    st.auraFieldsDirty = true;
    recalcStats(e);
}

void World::recalcStats(Entity& e) {
    if (!data_) return;
    UnitSpellState& st = spellState(e);
    const bool isPlayer = engineChar(e);   // (step 8: a companion is a whole character too)
    const CharacterProfile* pr = isPlayer ? &profileOf(e) : nullptr;
    const uint8_t race = pr ? pr->race : 1, cls = pr ? pr->cls : 1;
    const uint32_t lvl = std::max<uint32_t>(1, e.level);
    // ---- base stats (race / class / level), class health / mana
    auto ls = data_->levelStats.find(((uint32_t)race << 16) | ((uint32_t)cls << 8) | std::min<uint32_t>(lvl, 60));
    auto cl = data_->classStats.find(((uint32_t)cls << 8) | std::min<uint32_t>(lvl, 60));
    for (int i = 0; i < 5; ++i) st.baseStat[i] = ls != data_->levelStats.end() ? ls->second.stat[i] : 20;
    st.baseHp = cl != data_->classStats.end() ? cl->second.hp : 50 + 10 * lvl;
    st.baseMana = cl != data_->classStats.end() ? cl->second.mana : 0;
    if (!isPlayer && e.objType == 3) st.baseMana = e.baseMana;   // parity audit N4: a creature's base mana is its class table's
    // ---- gear
    int32_t gearStat[5] = {}, gearResist[7] = {}, enchStat[5] = {}, enchResist[7] = {};   // I2: enchant stat/resist are TOTAL_VALUE, item stats BASE_VALUE
    int32_t gearHp = 0, gearMana = 0, gearAp = 0, gearRap = 0;
    float wMin = 0, wMax = 0, rMin = 0, rMax = 0, oMin = 0, oMax = 0;
    uint32_t wDelay = 0, rDelay = 0, oDelay = 0;
    uint8_t rangedSub = 0;
    for (int hnd = 0; hnd < 3; ++hnd) { st.weaponSchool[hnd] = 0; for (int k = 0; k < 4; ++k) st.extraDmgMin[hnd][k] = st.extraDmgMax[hnd][k] = st.extraDmgSchool[hnd][k] = 0; }
    if (pr) if (const ItemTemplate* ri = data_->item(pr->equipment[17]); ri && ri->cls == 2) rangedSub = (uint8_t)ri->subclass;   // a relic is not a ranged weapon
    if (pr)
        for (int slot = 0; slot < 19; ++slot) {
            const uint32_t entry = pr->equipment[(size_t)slot];
            if (!entry || slotBrokenFor(*pr, slot)) continue;   // WoWVita: a broken item gives nothing (companions too, I2)
            const ItemTemplate* it = data_->item(entry);
            const ItemStats* is = data_->itemStat(entry);
            // Only generated companion heirlooms are weakened; ordinary equipment and base stats are unchanged.
            const bool heirloom = e.bot && (pr->heirloomEquipMask & (1u << slot));
            const float gearScale = heirloom ? 0.7f : 1.0f;
            auto scaled = [heirloom](int32_t value) {
                return heirloom ? (int32_t)((int64_t)value * 7 / 10) : value;
            };
            if (it) gearResist[0] += scaled((int32_t)it->armor);
            if (is) {
                for (int k = 0; k < 10; ++k) {
                    const int32_t v = scaled(is->statValue[k]);
                    switch (is->statType[k]) {
                        case 1: gearHp += v; break;          // health
                        case 0: gearMana += v; break;        // mana
                        case 3: gearStat[1] += v; break;     // agility
                        case 4: gearStat[0] += v; break;     // strength
                        case 5: gearStat[3] += v; break;     // intellect
                        case 6: gearStat[4] += v; break;     // spirit
                        case 7: gearStat[2] += v; break;     // stamina
                        default: break;
                    }
                }
                for (int k = 0; k < 6; ++k) gearResist[1 + k] += scaled(is->resist[k]);
            }
            if (slot == 15 && it && it->dmgMax > 0) { wMin = it->dmgMin * gearScale; wMax = it->dmgMax * gearScale; wDelay = it->delayMs; }
            if (slot == 17 && it && it->cls == 2 && it->dmgMax > 0) { rMin = it->dmgMin * gearScale; rMax = it->dmgMax * gearScale; rDelay = it->delayMs; }
            if (slot == 16 && it && it->dmgMax > 0 && it->cls == 2) { oMin = it->dmgMin * gearScale; oMax = it->dmgMax * gearScale; oDelay = it->delayMs; }
            if (is && slot >= 15 && slot <= 17 && it && it->cls == 2) {   // I2: primary school + secondary entries
                const int hnd = slot - 15;
                st.weaponSchool[hnd] = is->dmgType[0] < 7 ? is->dmgType[0] : 0;
                for (int k = 0; k < 4; ++k) {
                    st.extraDmgMin[hnd][k] = is->dmgMin[k + 1] * gearScale;
                    st.extraDmgMax[hnd][k] = is->dmgMax[k + 1] * gearScale;
                    st.extraDmgSchool[hnd][k] = is->dmgType[k + 1] < 7 ? is->dmgType[k + 1] : 0;
                }
            }
            // batch C2: its enchantments (Player::ApplyEnchantment: damage, resistance, stat, totem; the equip spells are
            // passives, the combat spells procs)
            const ItemEnchants& en = pr->equipEnch[(size_t)slot];
            for (const uint32_t id : data_->itemEnchantIds(en)) {   // (+ its random property: "of the Bear")
                const EnchantDef* d = id ? data_->enchant(id) : nullptr;
                if (!d) continue;
                for (int k = 0; k < 3; ++k) {
                    const int32_t v = scaled(d->amount[k]);   // I2: heirloom weakening reaches enchants too
                    float add = 0;
                    switch (d->type[k]) {
                        case 2: add = (float)v; break;                                                   // DAMAGE
                        case 6: add = cls == 7 && slot != 17 && it ? (float)v * (float)it->delayMs / 1000.0f : 0.0f; break;   // TOTEM (Rockbiter: shaman, main/off hand)
                        case 4: if (d->spell[k] < 7) enchResist[d->spell[k]] += v; break;               // RESISTANCE (TOTAL_VALUE)
                        case 5:                                                                          // STAT (HP/mana BASE, the rest TOTAL)
                            switch (d->spell[k]) {
                                case 1: gearHp += v; break;
                                case 0: gearMana += v; break;
                                case 3: enchStat[1] += v; break;
                                case 4: enchStat[0] += v; break;
                                case 5: enchStat[3] += v; break;
                                case 6: enchStat[4] += v; break;
                                case 7: enchStat[2] += v; break;
                                default: break;
                            }
                            break;
                        default: break;
                    }
                    if (add != 0) {
                        if (slot == 15) { wMin += add; wMax += add; }
                        else if (slot == 16) { oMin += add; oMax += add; }
                        else if (slot == 17) { rMin += add; rMax += add; }
                    }
                }
            }
        }
    (void)gearAp; (void)gearRap;
    // ---- auras
    int32_t auraStat[5] = {}, auraResist[7] = {}, auraResBase[7] = {}, exclUp[7] = {}, exclDown[7] = {}, auraAp = 0, auraRap = 0, auraHp = 0, auraMana = 0;
    float statBasePct[5] = {1, 1, 1, 1, 1}, statTotalPct[5] = {1, 1, 1, 1, 1}, resistPct[7] = {1, 1, 1, 1, 1, 1, 1}, resBasePct[7] = {1, 1, 1, 1, 1, 1, 1}, hpPct = 1;   // I2: MOD_PERCENT_STAT is BASE_PCT, MOD_TOTAL_STAT_PERCENTAGE TOTAL_PCT
    for (int i = 0; i < 7; ++i) { st.dmgDone[i] = 0; st.dmgTakenFlat[i] = 0; st.dmgDoneMult[i] = 1; st.dmgTakenMult[i] = 1; }
    st.healDone = 0; st.healDoneMult = 1; st.healTakenMult = 1;
    float critSchool[7] = {}; float spellCritMod = 0, dodgeMod = 0, parryMod = 0, blockMod = 0, spellHitMod = 0;
    float speedUp = 0, speedDown = 0, hasteMult = 1, rangedHaste = 1, castMult = 1, threat = 1;
    auto hasteOf = [](int32_t v) { return v >= 0 ? 1.0f + v / 100.0f : 100.0f / (100.0f - (float)v); };
    float mountedUp = 0, runStack = 1, mountStack = 1, runNonStack = 1, mountNonStack = 1, swimUp = 0, normalSpeed = 0;
    const bool mounted = hasAuraTypeRaw(e, A_MOUNTED);
    float threatS[7] = {1, 1, 1, 1, 1, 1, 1};
    int32_t mp5 = 0, hp5 = 0;
    int32_t resOfInt[7] = {};   // aura 182: a percent of intellect as resistance (Arcane Resilience: armor)
    float castingRegen = 0;
    float apPctSum = 0, rapPctSum = 0;
    float mpPctMax = 1, mpPct = 1, enPct = 1, ragePct = 1, hpRegenPct = 1, regenCombatPct = 0, foodTick = 0;
    bool interruptRegen = false;
    st.stunned = st.rooted = st.feared = st.silenced = st.pacified = st.confused = st.stealthed = 0;
    uint8_t form = 0;
    uint32_t transformEntry = 0;   // (SPELL_AURA_TRANSFORM: the last one on wins, as in vMaNGOS HandleAuraTransform)
    uint32_t formMask = 0;   // (the form the auras put us in: a passive that needs another form is asleep - vMaNGOS IsNeedCastSpellAtFormApply)
    for (int i = 0; i < st.auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st.auras[i].effMask & (1 << k)) && st.auras[i].type[k] == A_SHAPESHIFT && st.auras[i].misc[k] > 0) formMask = 1u << (st.auras[i].misc[k] - 1);
    // I2: weapon-dependent auras (EquippedItemClass/SubClassMask on the spell: Axe/Dagger/Polearm/
    // Wand Specialization, Two-Handed Weapon Specialization ...). Upstream gates them per hand:
    // _ApplyWeaponDependentAuraCritMod / DamageMod and GetWeaponBasedAuraModifier (hit, parry) -
    // a hand counts only while its weapon fits (Item::IsFitToSpellRequirements; the inventory-type
    // mask only for item-target spells). They used to count for every hand and, for magic schools,
    // as spell power. hand: 0 main, 1 off, 2 ranged.
    float critHand[3] = {}, hitHand[3] = {};
    int32_t handDmg[3] = {};
    float handMult[3] = {1, 1, 1};
    auto weaponFits = [&](int hand, const SpellInfo* ps) {
        if (!ps || ps->equippedItemClass < 0) return true;   // generic: not weapon-specific
        uint32_t cls = 0, sub = 0, inv = 0;
        if (pr) {
            const int slot = 15 + hand;
            if (slotBrokenFor(*pr, slot)) return false;   // CanUseEquippedWeapon: broken does not count
            const ItemTemplate* it = data_->item(pr->equipment[(size_t)slot]);
            if (!it) return false;
            cls = it->cls; sub = it->subclass; inv = it->inventoryType;
        } else {   // a creature's virtual weapon (Creature::GetWeaponBasedAuraModifier)
            const uint32_t info = e.virtInfo[hand][0];
            if (!e.virtDisplay[hand] && !info) return false;
            cls = info & 0xFF; sub = (info >> 8) & 0xFF; inv = (info >> 24) & 0xFF;
        }
        if ((int32_t)cls != ps->equippedItemClass) return false;
        if (ps->equippedItemSubClassMask && sub < 32 && !(ps->equippedItemSubClassMask & (1u << sub))) return false;
        if (ps->equippedItemInvTypeMask && (ps->targets & 0x10u) && inv < 32 && !(ps->equippedItemInvTypeMask & (1u << inv))) return false;
        return true;
    };
    for (int i = 0; i < st.auraCount; ++i) {
        const EAura& a = st.auras[i];
        const SpellInfo* ps = data_->spellInfo(a.spell);
        if (a.passive && ps && ps->stances && !(formMask & ps->stances)) continue;
        const bool weaponDep = ps && ps->equippedItemClass >= 0;
        for (int k = 0; k < 3; ++k) {
            if (!(a.effMask & (1 << k))) continue;
            const int32_t v = a.amount[k] * (int32_t)std::max<uint8_t>(1, a.stacks);
            const int32_t m = a.misc[k];
            switch (a.type[k]) {
                case A_STAT:
                    for (int s = 0; s < 5; ++s) if (m < 0 || m == s) auraStat[s] += v;
                    break;
                case A_PERCENT_STAT:
                    for (int s = 0; s < 5; ++s) if (m < 0 || m == s) statBasePct[s] *= 1.0f + v / 100.0f;
                    break;
                case A_TOTAL_STAT_PCT:
                    for (int s = 0; s < 5; ++s) if (m < 0 || m == s) statTotalPct[s] *= 1.0f + v / 100.0f;
                    break;
                // parity audit C2 (Unit::GetTotalResistanceValue): ((items + MOD_BASE_RESISTANCE) x MOD_BASE_RESISTANCE_PCT + MOD_RESISTANCE
                // + the strongest MOD_RESISTANCE_EXCLUSIVE bonus and malus + agility x 2) x MOD_RESISTANCE_PCT
                case A_RESISTANCE:
                    for (int s = 0; s < 7; ++s) if (m & (1 << s)) auraResist[s] += v;
                    break;
                case A_BASE_RESISTANCE:
                    for (int s = 0; s < 7; ++s) if (m & (1 << s)) auraResBase[s] += v;
                    break;
                case A_RESISTANCE_EXCLUSIVE:
                    for (int s = 0; s < 7; ++s) if (m & (1 << s)) { exclUp[s] = std::max(exclUp[s], v); exclDown[s] = std::min(exclDown[s], v); }
                    break;
                case A_RESISTANCE_PCT:
                    for (int s = 0; s < 7; ++s) if (m & (1 << s)) resistPct[s] *= 1.0f + v / 100.0f;
                    break;
                case A_BASE_RESISTANCE_PCT:
                    for (int s = 0; s < 7; ++s) if (m & (1 << s)) resBasePct[s] *= 1.0f + v / 100.0f;
                    break;
                case A_ATTACK_POWER: auraAp += v; break;
                case A_RANGED_ATTACK_POWER: auraRap += v; break;
                case A_DAMAGE_DONE:
                    // I2 (HandleModDamageDone): physical counts generically only when not weapon-
                    // specific (a creature always generically); magic counts as spell power only
                    // with no item requirement at all - a wand specialization is wand damage, not
                    // +spell damage, and a weapon-specific physical bonus is that hand's alone.
                    if (!weaponDep && !(ps && ps->equippedItemInvTypeMask)) {
                        for (int s = 0; s < 7; ++s) if (m & (1 << s)) st.dmgDone[s] += v;
                    } else if (!isPlayer) {
                        if (m & 1) st.dmgDone[0] += v;
                    } else {
                        if ((m & 1) && weaponDep) {
                            for (int hand = 0; hand < 3; ++hand) if (weaponFits(hand, ps)) handDmg[hand] += v;
                        } else if (m & 1) st.dmgDone[0] += v;
                        if ((m & ~1) && rangedSub == 19 && weaponFits(2, ps)) handDmg[2] += v;   // the wand case
                    }
                    break;
                case A_DAMAGE_TAKEN:
                    for (int s = 0; s < 7; ++s) if (m & (1 << s)) st.dmgTakenFlat[s] += v;
                    break;
                case A_DAMAGE_PCT_DONE:
                    // I2 (HandleModDamagePercentDone): as A_DAMAGE_DONE above, in percent
                    if (!weaponDep && !(ps && ps->equippedItemInvTypeMask)) {
                        for (int s = 0; s < 7; ++s) if (m & (1 << s)) st.dmgDoneMult[s] *= 1.0f + v / 100.0f;
                    } else if (!isPlayer) {
                        if (m & 1) st.dmgDoneMult[0] *= 1.0f + v / 100.0f;
                    } else {
                        if ((m & 1) && weaponDep) {
                            for (int hand = 0; hand < 3; ++hand) if (weaponFits(hand, ps)) handMult[hand] *= 1.0f + v / 100.0f;
                        } else if (m & 1) st.dmgDoneMult[0] *= 1.0f + v / 100.0f;
                        if ((m & ~1) && rangedSub == 19 && weaponFits(2, ps)) handMult[2] *= 1.0f + v / 100.0f;
                    }
                    break;
                case A_DAMAGE_PCT_TAKEN:
                    for (int s = 0; s < 7; ++s) if (m & (1 << s)) st.dmgTakenMult[s] *= 1.0f + v / 100.0f;
                    break;
                case A_HEALING: case A_HEALING_DONE: st.healDone += v; break;
                case A_HEALING_DONE_PCT: st.healDoneMult *= 1.0f + v / 100.0f; break;
                case A_HEALING_PCT: st.healTakenMult *= 1.0f + v / 100.0f; break;
                case A_INCREASE_HEALTH: auraHp += v; break;
                case A_HEALTH_PCT: hpPct *= 1.0f + v / 100.0f; break;
                case A_INCREASE_ENERGY: auraMana += v; break;
                case 166: apPctSum += (float)v; break;   // MOD_ATTACK_POWER_PCT
                case 167: rapPctSum += (float)v; break;  // MOD_RANGED_ATTACK_POWER_PCT
                case 132: if (m == 0) mpPctMax *= 1.0f + v / 100.0f; break;   // MOD_INCREASE_ENERGY_PERCENT (Arcane Mind, Mental Strength, Ancestral Knowledge): the mana pool
                case A_CRIT_PCT:
                    // I2 (_ApplyWeaponDependentAuraCritMod): a weapon-specific crit bonus counts
                    // only for a hand whose weapon fits; a talent's (no source item) never counts
                    // for the off hand, an item's only for the hand holding that item.
                    if (!weaponDep) { for (int hand = 0; hand < 3; ++hand) critHand[hand] += (float)v; }
                    else for (int hand = 0; hand < 3; ++hand) {
                        if (pr && a.sourceItem && a.sourceItem != pr->equipment[(size_t)(15 + hand)]) continue;
                        if (pr && !a.sourceItem && hand == 1) continue;
                        if (weaponFits(hand, ps)) critHand[hand] += (float)v;
                    }
                    break;
                case A_SPELL_CRIT: spellCritMod += (float)v; break;
                case A_SPELL_CRIT_SCHOOL: for (int sc = 0; sc < 7; ++sc) if (m & (1 << sc)) critSchool[sc] += (float)v; break;   // (Unit::UpdateSpellCritChance: only its schools)
                case A_DODGE_PCT: dodgeMod += (float)v; break;
                case A_PARRY_PCT:   // I2: weapon-based on the main hand (UpdateParryPercentage)
                    if (!weaponDep || weaponFits(0, ps)) parryMod += (float)v;
                    break;
                case A_BLOCK_PCT: blockMod += (float)v; break;
                case A_HIT_CHANCE:   // I2: weapon-based per hand (GetMeleeMissChance)
                    if (!weaponDep) { for (int hand = 0; hand < 3; ++hand) hitHand[hand] += (float)v; }
                    else for (int hand = 0; hand < 3; ++hand) if (weaponFits(hand, ps)) hitHand[hand] += (float)v;
                    break;
                case A_SPELL_HIT: spellHitMod += (float)v; break;
                case 182: for (int sc = 0; sc < 7; ++sc) if (m & (1 << sc)) resOfInt[sc] += v; break;
                case A_INCREASE_SPEED: speedUp = std::max(speedUp, v / 100.0f); break;
                case A_MOUNTED_SPEED: mountedUp = std::max(mountedUp, v / 100.0f); break;
                case A_SPEED_ALWAYS: runStack *= 1.0f + v / 100.0f; break;
                case 130: mountStack *= 1.0f + v / 100.0f; break;
                case 171: runNonStack = std::max(runNonStack, 1.0f + v / 100.0f); break;
                case 172: mountNonStack = std::max(mountNonStack, 1.0f + v / 100.0f); break;
                case A_DECREASE_SPEED: speedDown = std::min(speedDown, v / 100.0f); break;
                case 58: swimUp = std::max(swimUp, v / 100.0f); break;                  // MOD_INCREASE_SWIM_SPEED
                case 191: normalSpeed = std::max(normalSpeed, (float)v); break;         // USE_NORMAL_MOVEMENT_SPEED (a speed cap)
                // parity audit F4 (Unit::ApplyAttackTimePercentMod, UpdateCastSpeed): a bonus divides the time by 1 + v %, a slow
                // multiplies it by 1 + |v| %; MOD_ATTACKSPEED (9) is on the ranged weapon too
                case A_ATTACKSPEED: hasteMult *= hasteOf(v); rangedHaste *= hasteOf(v); break;
                case A_MELEE_HASTE: hasteMult *= hasteOf(v); break;
                case A_RANGED_HASTE: rangedHaste *= hasteOf(v); break;
                case 141: if (needsAmmo(e)) rangedHaste *= hasteOf(v); break;   // (HandleRangedAmmoHaste: not for a wand or thrown weapon)   // 140 MOD_RANGED_HASTE (Rapid Fire, Quick Shots), 141 MOD_RANGED_AMMO_HASTE (quivers, ammo pouches)
                case A_CAST_SPEED: castMult *= hasteOf(v); break;
                case A_TOTAL_THREAT: case A_THREAT:
                    threat *= 1.0f + v / 100.0f;
                    for (int s = 0; s < 7; ++s) if (m == 0 || (m & (1 << s))) threatS[s] *= 1.0f + v / 100.0f;
                    break;
                case A_POWER_REGEN: mp5 += v; break;
                case A_REGEN: foodTick += (float)v * (2000.0f / (float)(a.period[k] > 0 ? a.period[k] : 5000)); break;   // 84 MOD_REGEN (food): amount x (2 s / period) a tick, out of combat (HandleModRegen: no period = 5 s)
                case A_MANA_REGEN_INTERRUPT: castingRegen += v / 100.0f; break;   // 134: Meditation, Mage Armor - the share of spirit regen kept while casting (capped at 100 %)
                case A_REGEN_IN_COMBAT: regenCombatPct += (float)v; break;       // 116 MOD_REGEN_DURING_COMBAT: the share of health regen kept in combat
                case A_HEALTH_REGEN_PCT: hpRegenPct *= (100.0f + (float)v) / 100.0f; break;   // 88 (out of combat)
                case A_POWER_REGEN_PCT: if (m == 0) mpPct *= (100.0f + (float)v) / 100.0f; else if (m == 3) enPct *= (100.0f + (float)v) / 100.0f; else if (m == 1) ragePct *= (100.0f + (float)v) / 100.0f; break;   // 110
                case 94: interruptRegen = true; break;                           // SPELL_AURA_INTERRUPT_REGEN
                case A_STUN: ++st.stunned; break;
                case A_ROOT: ++st.rooted; break;
                case A_FEAR: ++st.feared; break;
                case A_CONFUSE: ++st.confused; break;
                case A_SILENCE: ++st.silenced; break;
                case A_PACIFY: ++st.pacified; break;
                case A_PACIFY_SILENCE: ++st.pacified; ++st.silenced; break;
                case A_STEALTH: ++st.stealthed; break;
                case A_SHAPESHIFT: form = (uint8_t)m; break;
                case 56: if (m > 0) transformEntry = (uint32_t)m; break;   // SPELL_AURA_TRANSFORM (Polymorph, costumes, the Winter Revelers' looks)
                default: break;
            }
        }
    }
    // SPELL_AURA_PREVENTS_FLEEING (92, Curse of Recklessness): Unit::SetFeared refuses, so a fear aura on a
    // unit that cannot flee does not make it run (or stop it fighting) while the curse lasts
    if (st.feared && hasAuraTypeRaw(e, 92)) st.feared = 0;
    // SPELL_AURA_TRANSFORM (Aura::HandleAuraTransform): the unit takes the model of the creature template the aura names
    uint32_t transformDisplay = 0;
    if (transformEntry)
        if (const CreatureTemplate* tt = data_->creature(transformEntry)) transformDisplay = tt->displayId;
    // ---- a creature / companion: its own numbers, changed only by the auras
    if (!isPlayer && transformDisplay != st.transformDisplay) {
        if (!st.transformDisplay) st.preTransformDisplay = e.displayId;
        const uint32_t was = e.displayId;
        e.displayId = transformDisplay ? transformDisplay : (st.preTransformDisplay ? st.preTransformDisplay : e.displayId);
        if (!transformDisplay) st.preTransformDisplay = 0;
        st.transformDisplay = transformDisplay;
        if (e.displayId != was) emit(SimEvent::UnitField, e.guid, 0, 131, (int32_t)e.displayId, 0, 0);   // UNIT_FIELD_DISPLAYID
    }
    if (!isPlayer) {
        if (!st.baseKnown) {
            st.baseKnown = true;
            st.bMaxHp = e.maxHp; st.bArmor = e.armor; st.bMin = e.dmgMin; st.bMax = e.dmgMax; st.bMaxPower = e.maxPower;
            st.bAttackMs = e.attackMs; st.bSpeed = e.speed;
        }
        st.form = form;
        // Remainders 18 (N4): a creature's stats take MOD_TOTAL_STAT_PERCENTAGE (137) like a player's
        // (GetTotalStatValue: (create + flat) x total pct; MOD_PERCENT_STAT 80 is player-only upstream,
        // HandleModPercentStat returns for a creature), and its attack power takes MOD_ATTACK_POWER_PCT
        // (166) in the total (GetTotalAttackPowerValue). Before, both were read into the player totals
        // and dropped here, so a +10 % stamina / +10 % AP aura on a creature or pet did nothing.
        const float createStat[5] = {(float)e.createStr, (float)e.createAgi, (float)e.createSta,
                                     (float)e.createInt, (float)e.createSpi};
        float statDelta[5];
        for (int i = 0; i < 5; ++i)
            statDelta[i] = (createStat[i] + (float)auraStat[i]) * statTotalPct[i] - createStat[i];
        const int32_t hp = (int32_t)((st.bMaxHp + statDelta[2] * 10.0f + auraHp) * hpPct);
        e.maxHp = (uint32_t)std::max<int32_t>(1, hp);
        if (e.hp > (int32_t)e.maxHp) e.hp = (int32_t)e.maxHp;
        // parity audit N4: Creature::UpdateArmor - create armor (agility already in bArmor) + aura agility change;
        // P2: Pet::UpdateArmor - a hunter pet's agility counts double, a demon's once
        e.armor = (uint32_t)std::max<int32_t>(0, (int32_t)((((float)st.bArmor + auraResBase[0]) * resBasePct[0] + auraResist[0] + exclUp[0] + exclDown[0] + statDelta[1] * (e.petHunter ? 2.0f : 1.0f)) * resistPct[0]));
        if (e.powerType == 0) {   // Creature::UpdateMaxPower: intellect change x 15, flat and percent pool auras
            e.maxPower = (uint32_t)std::max<int32_t>(0, (int32_t)(((float)st.bMaxPower + statDelta[3] * 15.0f + (float)auraMana) * mpPctMax));
            if (e.power > (int32_t)e.maxPower) e.power = (int32_t)e.maxPower;
        }
        if (e.dbAp > 0) {   // Creature::UpdateDamagePhysical: the weapon damage is 70 % fixed and 30 % by the attack power it has now over its database value
            uint8_t uc = 1;
            if (auto md = data_->creatureStatMods.find(e.entry); md != data_->creatureStatMods.end()) uc = md->second.unitClass;
            const float dStr = statDelta[0], dAgi = statDelta[1];   // (Creature::UpdateAttackPowerAndDamage: only a change of Strength / Agility counts)
            float fromStats = 0;
            if (e.petKind == 1) fromStats = e.entry == 416 ? dStr : 2.0f * dStr;   // P2: Pet::UpdateAttackPowerAndDamage (2x strength, the Imp 1x)
            else switch (uc) {   // Unit::GetAttackPowerFromStrengthAndAgility, the difference of the current and the created stats
                case 4: case 3: fromStats = dStr + dAgi; break;
                case 1: case 2: case 7: case 11: fromStats = 2.0f * dStr; break;
                default: fromStats = dStr; break;
            }
            const float apNow = std::max(0.0f, (e.dbAp + (float)auraAp + fromStats) * (1.0f + apPctSum / 100.0f));
            const float scale = 0.7f + 0.3f * apNow / e.dbAp;
            e.dmgMin = std::max(0.0f, (st.bMin * scale + (float)st.dmgDone[0]) * st.dmgDoneMult[0]);
            e.dmgMax = std::max(e.dmgMin, (st.bMax * scale + (float)st.dmgDone[0]) * st.dmgDoneMult[0]);
        } else {
            const float flatAp = (float)auraAp * (1.0f + apPctSum / 100.0f);
            e.dmgMin = std::max(1.0f, (st.bMin + flatAp / 14.0f + (float)st.dmgDone[0]) * st.dmgDoneMult[0]);
            e.dmgMax = std::max(e.dmgMin, (st.bMax + flatAp / 14.0f + (float)st.dmgDone[0]) * st.dmgDoneMult[0]);
        }
        e.attackMs = (uint32_t)std::max(500.0f, st.bAttackMs / std::max(0.1f, hasteMult));
        {   // Unit::UpdateSpeed: run (the mount's auras when mounted), swim, run back; aura 191 caps run and swim; the strongest slow on all three
            float run = mounted ? (1.0f + mountedUp) * std::max(mountStack, mountNonStack) : (1.0f + speedUp) * std::max(runStack, runNonStack);
            float swim = 1.0f + swimUp;
            if (normalSpeed > 0) { run = std::min(run, normalSpeed / 7.0f); swim = std::min(swim, normalSpeed / 4.722222f); }
            st.speedMult = std::max(0.1f, run * (1.0f + speedDown));
            st.swimMult = std::max(0.1f, swim * (1.0f + speedDown));
            st.backMult = std::max(0.1f, 1.0f + speedDown);
        }
        e.speed = st.bSpeed * st.speedMult;
        // the template's resistances (holy .. arcane); P2: a hunter pet does not keep its wild resistances
        // (Pet::InitStatsForLevel, post-1.3) - demons and guardians do
        const CreatureExtra* cx = !e.bot && e.objType == 3 && data_ && !e.petHunter ? data_->extraOf(e.entry) : nullptr;
        for (int i = 0; i < 7; ++i) st.resist[i] = (int32_t)((((float)(i > 1 && cx ? cx->resist[i - 1] : 0) + auraResBase[i]) * resBasePct[i] + auraResist[i] + exclUp[i] + exclDown[i]) * resistPct[i]);   // parity audit N4: percent auras count with or without a template row; holy template resist is forced 0 (UpdateResistances)
        st.resist[0] = (int32_t)e.armor;
        // P2 second pass (Unit::GetUnitCriticalChance / GetUnitDodgeChance / GetUnitParryChance /
        // GetUnitBlockChance / UpdateSpellCritChance): a creature's melee crit, dodge, parry and
        // block are a flat 5 % plus aura mods (agility adds nothing - the 5 % is added where the
        // attack table rolls), and its spell crit is 5 % plus mods. The parry/block/spell-crit
        // mods were never stored here, so +parry/+block auras on a pet did nothing and a pet's or
        // totem's spells (Firebolt, Searing Totem) could never crit at all.
        st.crit = critHand[0]; st.offCrit = critHand[1]; st.rangedCrit = critHand[2]; st.dodge = dodgeMod; st.parry = parryMod; st.block = blockMod;
        st.spellCrit = 5.0f + spellCritMod;
        for (int i = 0; i < 7; ++i) st.spellCritSchool[i] = critSchool[i];
        st.hit = hitHand[0]; st.hitOff = hitHand[1]; st.hitRanged = hitHand[2]; st.spellHit = spellHitMod;
        st.meleeHasteMult = hasteMult; st.rangedHasteMult = std::max(0.1f, rangedHaste); st.castSpeedMult = castMult; st.threatMult = threat;
        for (int i = 0; i < 7; ++i) st.threatSchool[i] = threatS[i];
        if (st.rooted || st.stunned) e.moving = false;
        return;
    }
    // ---- totals
    for (int i = 0; i < 5; ++i) {
        const int32_t total = (int32_t)(((st.baseStat[i] + gearStat[i]) * statBasePct[i] + auraStat[i] + enchStat[i]) * statTotalPct[i] + 0.5f);   // I2: ((base+gear) x basePct + total) x totalPct
        st.stat[i] = std::max<int32_t>(0, total);
        const int32_t bonus = st.stat[i] - st.baseStat[i];
        st.posStat[i] = std::max(0, bonus);
        st.negStat[i] = std::min(0, bonus);
    }
    const int32_t str = st.stat[0], agi = st.stat[1], sta = st.stat[2], intel = st.stat[3], spi = st.stat[4];
    for (int i = 0; i < st.auraCount; ++i)   // MOD_SPELL_DAMAGE / HEALING_OF_STAT_PERCENT (Spiritual Guidance): a percent of Spirit as spell power
        for (int k = 0; k < 3; ++k) {
            const EAura& sa = st.auras[i];
            if (!(sa.effMask & (1 << k))) continue;
            const int32_t sv = sa.amount[k] * (int32_t)std::max<uint8_t>(1, sa.stacks);
            if (sa.type[k] == 174) { for (int sc = 0; sc < 7; ++sc) if (sa.misc[k] & (1 << sc)) st.dmgDone[sc] += (int32_t)(st.stat[4] * sv / 100.0f); }
            else if (sa.type[k] == 175) st.healDone += (int32_t)(st.stat[4] * sv / 100.0f);
        }
    for (int i = 0; i < 7; ++i) {   // (Player::UpdateArmor / UpdateResistances: agility x 2 and MOD_RESISTANCE_OF_STAT_PERCENT are total values)
        float r = ((float)gearResist[i] + auraResBase[i]) * resBasePct[i] + enchResist[i] + auraResist[i] + exclUp[i] + exclDown[i];
        if (i == 0) r += agi * 2.0f;
        if (resOfInt[i]) r += intel * (resOfInt[i] * 0.01f);
        st.resist[i] = (int32_t)(r * resistPct[i]);
    }
    st.resist[1] = 0;   // I2: holy resistance is forced 0 (UpdateResistances); +holy gear is inert in 1.12
    for (int i = 0; i < 7; ++i) st.resist[i] = std::max(0, st.resist[i]);   // (GetTotalResistanceValue clamps a player's total at 0: gear/debuffs alone make no vulnerability)
    st.form = form;
    // health / mana: the first 20 points of stamina / intellect give 1 each, the rest 10 / 15
    const int32_t hpFromSta = std::min(sta, 20) + std::max(0, sta - 20) * 10;
    const int32_t manaFromInt = std::min(intel, 20) + std::max(0, intel - 20) * 15;
    const uint32_t oldMaxHp = e.maxHp;
    e.maxHp = (uint32_t)std::max<int32_t>(1, (int32_t)((st.baseHp + hpFromSta + gearHp + auraHp) * hpPct));
    if (oldMaxHp && e.maxHp != oldMaxHp && e.hp > (int32_t)e.maxHp) e.hp = (int32_t)e.maxHp;
    // power type: the form decides (cat energy, bear rage), else the class
    uint8_t pt = (cls == 1) ? 1 : (cls == 4) ? 3 : 0;
    if (form == 1) pt = 3;
    else if (form == 5 || form == 8) pt = 1;
    bool manaNotKept = false;
    if (pt != e.powerType) {
        // the shifted druid's mana is kept for when it comes back (vMaNGOS: one field for each power); entering a form starts
        // its power at 0 (rage, energy - Furor and Tactical Mastery are in formBoosts), a rogue's energy full
        if (e.powerType < 6) { st.powerStore[e.powerType] = e.power; st.powerStored |= (uint8_t)(1u << e.powerType); }
        e.powerType = pt;
        if (pt == 1) e.power = (st.powerStored & 2) ? st.powerStore[1] : 0;   // (a power type's value is kept: the bear's rage)
        else if (pt == 3) e.power = cls == 4 ? 100 : 0;
        else if (st.powerStored & (1u << pt)) e.power = st.powerStore[pt];
        else manaNotKept = true;   // (a character loaded in a form: its mana comes back full)
    }
    if (pt == 0) {
        e.maxPower = st.baseMana ? (uint32_t)std::max<int32_t>(0, (int32_t)((st.baseMana + manaFromInt + gearMana + auraMana) * mpPctMax)) : 0;
    } else {
        e.maxPower = 100;
    }
    if (manaNotKept) e.power = (int32_t)e.maxPower;
    if (e.power > (int32_t)e.maxPower) e.power = (int32_t)e.maxPower;
    // attack power (Player::UpdateAttackPowerAndDamage)
    int32_t ap = 0, rap = 0;
    const int32_t L = (int32_t)lvl;
    switch (cls) {
        case 1: case 2: ap = L * 3 + str * 2 - 20; break;                // warrior, paladin
        case 3: ap = L * 2 + str + agi - 20; rap = L * 2 + agi * 2 - 10; break;   // hunter
        case 4: ap = L * 2 + str + agi - 20; rap = L + agi - 10; break;   // rogue
        case 7: ap = L * 2 + str * 2 - 20; break;                         // shaman
        case 11: {                                                        // druid: the form decides (Unit::GetAttackPowerFromStrengthAndAgility)
            float pred = 0;   // Predatory Strikes (the dummy aura with icon 1563): its percent of the level, in the feral forms
            if (form == 1 || form == 5 || form == 8)
                for (int i = 0; i < st.auraCount; ++i)
                    for (int k = 0; k < 3; ++k)
                        if ((st.auras[i].effMask & (1 << k)) && st.auras[i].type[k] == A_DUMMY)
                            if (const SpellInfo* ps = data_->spellInfo(st.auras[i].spell); ps && ps->icon == 1563) pred = (float)st.auras[i].amount[k] / 100.0f;
            if (form == 1) ap = (int32_t)((float)L * pred) + str * 2 + agi - 20;
            else if (form == 5 || form == 8) ap = (int32_t)((float)L * pred) + str * 2 - 20;
            else ap = str * 2 - 20;
            break;
        }
        default: ap = str - 10; break;                                    // mage, priest, warlock
    }
    // ranged attack power (the same function): warrior and rogue level + agility - 10, a druid in a feral form none, everyone else agility - 10
    if (cls == 1) rap = L + agi - 10;
    else if (cls != 3 && cls != 4) rap = (cls == 11 && (form == 1 || form == 5 || form == 8)) ? 0 : agi - 10;
    st.attackPower = std::max(0, ap);
    st.rangedAttackPower = std::max(0, rap);
    // MOD_ATTACK_POWER_PCT / RANGED (Deadliness): the percent of everything (UNIT_MOD_ATTACK_POWER total), kept in the mods
    st.apMods = auraAp + (int32_t)((float)(st.attackPower + auraAp) * apPctSum / 100.0f);
    st.rapMods = auraRap + (int32_t)((float)(st.rangedAttackPower + auraRap) * rapPctSum / 100.0f);
    // melee damage: the weapon + attack power / 14 per second of its speed (fists: 1-2 every 2 s)
    const float apTotal = (float)std::max(0, st.attackPower + st.apMods);
    // Player::CalculateMinMaxDamage: no weapon (or one that cannot be used) is fists, 1-2 every 2 s; the cat and the bears use their claws -
    // level x 0.85 .. 1.25 a second of the form's speed (1.0 s cat, 2.5 s bear), without the weapon's enchantments
    if (form == 1) wDelay = 1000;
    else if (form == 5 || form == 8) wDelay = 2500;
    if (form == 1 || form == 5 || form == 8) {
        const float sec = (float)wDelay / 1000.0f, l60 = (float)std::min<uint32_t>(lvl, 60);
        wMin = l60 * 0.85f * sec; wMax = l60 * 1.25f * sec;
        for (int k = 0; k < 4; ++k) st.extraDmgMin[0][k] = st.extraDmgMax[0][k] = 0;   // I2: feral claws are entry 0 only
        st.weaponSchool[0] = 0;
    } else if (!wDelay || wMax <= 0) { wMin = 1.0f; wMax = 2.0f; wDelay = 2000; }
    const float apBonus = apTotal / 14.0f * (wDelay / 1000.0f);
    e.attackMs = (uint32_t)std::max(500.0f, wDelay / hasteMult);
    for (int hand = 0; hand < 3; ++hand) st.dmgHandMult[hand] = handMult[hand];   // I2: for the ammo share of a shot
    e.dmgMin = (uint32_t)std::max(1.0f, (wMin + apBonus + (float)st.dmgDone[0] + (float)handDmg[0]) * st.dmgDoneMult[0] * handMult[0]);
    e.dmgMax = (uint32_t)std::max((float)e.dmgMin, (wMax + apBonus + (float)st.dmgDone[0] + (float)handDmg[0]) * st.dmgDoneMult[0] * handMult[0]);
    e.armor = (uint32_t)std::max(0, st.resist[0]);
    // the ranged weapon: its damage + ranged attack power / 14 a second of its speed (wands: no attack power).
    // Parity audit I2 (remainders 15): the ammo's damage a second is part of these fields, not added
    // shot by shot - Player::CalculateMinMaxDamage adds GetAmmoDPS() x speed to the ranged weapon
    // damage before the percent mods, and UpdateDamagePhysical writes the result to
    // UNIT_FIELD_MIN/MAXRANGEDDAMAGE, so the character sheet and every shot read the same numbers.
    // (The sheet used to show the bare weapon while shots quietly carried the ammo on top.)
    if (rDelay && rMax > 0 && !formActsShifted(form)) {
        const float rap = rangedSub == 19 ? 0.0f : (float)std::max(0, st.rangedAttackPower + st.rapMods) / 14.0f * (rDelay / 1000.0f);
        const float mult = (rangedSub == 19 ? 1.0f : st.dmgDoneMult[0]) * handMult[2];   // I2: wand spec / ranged-weapon spec
        const float ammo = ammoDpsFor(e) * (rDelay / 1000.0f);
        st.rangedDmgMin = std::max(1.0f, (rMin + ammo + rap + (rangedSub == 19 ? 0.0f : (float)st.dmgDone[0]) + (float)handDmg[2]) * mult);
        st.rangedDmgMax = std::max(st.rangedDmgMin, (rMax + ammo + rap + (rangedSub == 19 ? 0.0f : (float)st.dmgDone[0]) + (float)handDmg[2]) * mult);
        st.rangedAttackMs = rDelay;
    } else { st.rangedDmgMin = st.rangedDmgMax = 0; st.rangedAttackMs = 0; }
    // the off hand: half its damage (+ attack power), its own speed (dual wield)
    if (oDelay && oMax > 0 && !formActsShifted(form)) {
        const float ohAp = apTotal / 14.0f * (oDelay / 1000.0f);
        st.offDmgMin = std::max(1.0f, ((oMin + ohAp + (float)st.dmgDone[0] + (float)handDmg[1]) * st.dmgDoneMult[0] * handMult[1]) * 0.5f);
        st.offDmgMax = std::max(st.offDmgMin, ((oMax + ohAp + (float)st.dmgDone[0] + (float)handDmg[1]) * st.dmgDoneMult[0] * handMult[1]) * 0.5f);
        st.offAttackMs = (uint32_t)std::max(500.0f, oDelay / hasteMult);
    } else { st.offDmgMin = st.offDmgMax = 0; st.offAttackMs = 0; }
    // crit / dodge / parry / block / spell crit: vMaNGOS Player::UpdateAllCritPercentages / UpdateDodgePercentage /
    // UpdateParryPercentage / UpdateBlockPercentage and Unit::GetSpellCritFromIntellect, with the per-level agility
    // rates of the pack (AGIR). Weapon and defense skills are at their maximum (their +-0.04% per point is 0).
    float classBase = 0.0f;   // the same class base for melee crit and dodge ("Nostalrius: base dodge per class")
    switch (cls) {
        case 11: classBase = 0.9f; break;
        case 8: classBase = 3.2f; break;
        case 2: classBase = 0.7f; break;
        case 5: classBase = 3.0f; break;
        case 7: classBase = 1.7f; break;
        case 9: classBase = 2.0f; break;
        default: break;
    }
    const uint32_t L60 = std::min<uint32_t>(lvl, 60);
    const float critRate = cls < 12 && data_->critPerAgility[cls][L60] > 0 ? data_->critPerAgility[cls][L60] : 20.0f;
    const float dodgeRate = cls < 12 && data_->dodgePerAgility[cls][L60] > 0 ? data_->dodgePerAgility[cls][L60] : 20.0f;
    // step 3: weapon skill above / below the level's maximum moves crit, defense moves dodge / parry / block (0.04% a point)
    const float wpnDiff = ((float)weaponSkillOf(e) - (float)(lvl * 5)) * 0.04f;
    const float defDiff = (e.bot || skills_.count(95)) ? ((float)defenseSkillOf(e) - (float)(lvl * 5)) * 0.04f : 0.0f;   // I2: a companion's +defense gear counts
    st.crit = std::max(0.0f, classBase + agi / critRate + critHand[0] + wpnDiff);
    {   // parity audit F2: the off hand crits by its own weapon skill (Unit::UpdateCritPercentage(OFF_ATTACK)),
        // not the main hand's - a freshly picked-up off-hand weapon type crits less until its skill catches up
        const int savedHand = procHand_; procHand_ = 16;
        const float offDiff = ((float)weaponSkillOf(e) - (float)(lvl * 5)) * 0.04f;
        procHand_ = savedHand;
        st.offCrit = std::max(0.0f, classBase + agi / critRate + critHand[1] + offDiff);
    }
    st.rangedCrit = std::max(0.0f, classBase + agi / critRate + critHand[2] + ((float)weaponSkillOf(e, true) - (float)(lvl * 5)) * 0.04f);
    st.dodge = std::max(0.0f, classBase + agi / dodgeRate + dodgeMod + defDiff);
    st.parry = knows(e, 3127) ? std::max(0.0f, 5.0f + parryMod + defDiff) : 0.0f;   // the Parry passive (CanParry)
    bool shield = false;
    if (const ItemTemplate* oh = pr ? data_->item(pr->equipment[16]) : nullptr) shield = oh->inventoryType == 14;
    st.block = knows(e, 107) && shield && !(pr && slotBrokenFor(*pr, 16)) ? std::max(0.0f, 5.0f + blockMod + defDiff) : 0.0f;   // Block + a shield (CanBlock, not broken)
    static const float kSpellCrit[12][3] = {   // base, rate0, rate1: crit = base + int / (rate0 + rate1 * level)
        {0, 0, 10}, {0, 0, 10}, {3.70f, 14.77f, 0.65f}, {0, 0, 10}, {0, 0, 10}, {2.97f, 10.03f, 0.82f}, {0, 0, 10},
        {3.54f, 11.51f, 0.80f}, {3.70f, 14.77f, 0.65f}, {3.18f, 11.30f, 0.82f}, {0, 0, 10}, {3.33f, 12.41f, 0.79f}};
    const float* sc = kSpellCrit[cls < 12 ? cls : 0];
    st.spellCrit = std::max(0.0f, sc[0] + intel / (sc[1] + sc[2] * lvl) + spellCritMod);
    for (int i = 0; i < 7; ++i) st.spellCritSchool[i] = critSchool[i];
    st.hit = hitHand[0]; st.hitOff = hitHand[1]; st.hitRanged = hitHand[2];
    st.spellHit = spellHitMod;
    {   // Unit::UpdateSpeed: run (the mount's auras when mounted), swim, run back; aura 191 caps run and swim; the strongest slow on all three
            float run = mounted ? (1.0f + mountedUp) * std::max(mountStack, mountNonStack) : (1.0f + speedUp) * std::max(runStack, runNonStack);
            float swim = 1.0f + swimUp;
            if (normalSpeed > 0) { run = std::min(run, normalSpeed / 7.0f); swim = std::min(swim, normalSpeed / 4.722222f); }
            st.speedMult = std::max(0.1f, run * (1.0f + speedDown));
            st.swimMult = std::max(0.1f, swim * (1.0f + speedDown));
            st.backMult = std::max(0.1f, 1.0f + speedDown);
        }
    st.meleeHasteMult = hasteMult;
    st.rangedHasteMult = std::max(0.1f, rangedHaste);
    st.castSpeedMult = castMult;
    st.threatMult = threat;
    for (int i = 0; i < 7; ++i) st.threatSchool[i] = threatS[i];
    // regeneration (vMaNGOS Unit::GetRegenMPPerSpirit / GetRegenHPPerSpirit: the values of one 2 s tick)
    float mpPerTick = 0;
    switch (cls) {
        case 11: case 3: case 2: case 9: mpPerTick = spi / 5.0f + 15.0f; break;   // druid, hunter, paladin, warlock
        case 8: case 5: mpPerTick = spi / 4.0f + 12.5f; break;                   // mage, priest
        case 7: mpPerTick = spi / 5.0f + 17.0f; break;                           // shaman
        default: break;
    }
    float hpPerTick = 0;
    switch (cls) {
        case 11: hpPerTick = spi * 0.11f + 1.0f; break;
        case 3: hpPerTick = spi * 0.43f - 5.5f; break;
        case 8: hpPerTick = spi * 0.11f + 1.0f; break;
        case 2: hpPerTick = spi * 0.25f; break;
        case 5: hpPerTick = spi * 0.15f + 1.4f; break;
        case 4: hpPerTick = spi * 0.84f - 13.0f; break;
        case 7: hpPerTick = spi * 0.28f - 3.6f; break;
        case 9: hpPerTick = spi * 0.12f + 1.5f; break;
        case 1: hpPerTick = spi * 1.26f - 22.6f; break;
        default: break;
    }
    hpPerTick = std::max(0.0f, hpPerTick);
    st.hpSpiritTick = hpPerTick;
    st.mpSpiritTick = mpPerTick * mpPct;
    st.hpRegenPct = hpRegenPct; st.enRegenPct = enPct; st.rageRegenPct = ragePct;
    st.regenCombatPct = regenCombatPct; st.foodPerTick = foodTick; st.interruptRegen = interruptRegen;
    st.regenMp5 = (int32_t)(st.mpSpiritTick * 2.5f) + mp5;   // per 5 s (kept for the UI / bots)
    st.mp5Aura = mp5;   // (vMaNGOS UpdateManaRegen: MOD_POWER_REGEN goes on outside the five-second rule)
    st.regenHp5 = (int32_t)(hpPerTick * 2.5f) + hp5;
    castingRegen = std::min(1.0f, castingRegen);
    st.regenWhileCasting = castingRegen;
    // display: forms change the model (cat, bear, travel ...)
    if (pr) {   // (a transform's model is over the form's: HandleAuraTransform / HandleAuraModShapeshift)
        const uint32_t fd = formDisplay(form, race);
        e.displayId = transformDisplay ? transformDisplay : fd ? fd : nativeDisplayOf(race, pr->gender);
        st.transformDisplay = transformDisplay;
    }
    e.speed = 7.0f * st.speedMult;
    st.statsDirty = true;
    if (pr) {
        CharacterProfile& p = profileOfMutable(e);
        p.maxHp = e.maxHp;
        p.maxPower = e.maxPower;
        p.powerType = e.powerType;
    }
}

// The passive spells of the book (racials, weapon skills' passives, talents later) and the equip spells of worn items
// (+spell damage, +crit ...) as passive auras.
void World::applyPassives(Entity& e) {
    if (!data_ || !engineChar(e)) return;
    UnitSpellState& st = spellState(e);
    // the passive rebuild below strips and re-adds every passive, which is not an equip or
    // unequip upstream: the breath handlers must not fire for the rebuild itself, only for a
    // real change in the passive breath auras (an item with one equipped or taken off)
    auto passiveBreath = [&]() {
        bool wb = false;
        float mod = 1.0f;
        for (int i = 0; i < st.auraCount; ++i) {
            if (!st.auras[i].passive) continue;
            for (int k = 0; k < 3; ++k) {
                if (!(st.auras[i].effMask & (1 << k))) continue;
                if (st.auras[i].type[k] == 82) wb = true;
                if (st.auras[i].type[k] == 155)
                    for (int s = 0; s < std::max<uint8_t>(1, st.auras[i].stacks); ++s)
                        mod *= (100.0f + (float)st.auras[i].amount[k]) / 100.0f;
            }
        }
        return std::pair<bool, float>{wb, mod};
    };
    const auto breathBefore = passiveBreath();
    const float breathMultBefore = st.breathMult;
    const bool breathMultSetBefore = st.breathMultSet;
    for (int i = st.auraCount - 1; i >= 0; --i)
        if (st.auras[i].passive) {
            st.auras[i] = st.auras[--st.auraCount];
            st.auras[st.auraCount] = EAura();
        }
    // I2: a companion heirloom's equip/enchant/set aura amounts take the same 0.7 weakening as
    // its stats, armor, weapon damage and enchants (recalcStats) - they counted full before.
    auto addPassive = [&](uint32_t id, uint32_t item, bool heirloom = false) {
        const SpellInfo* s = data_->spellInfo(id);
        if (!s) return;
        // T4: an ONLY_OUTDOORS passive (Feline Swiftness, Bestial Swiftness) is not applied indoors;
        // leaving the building reapplies it (CheckAreaExploreAndOutdoor / IsNeedCastSpellAtOutdoor).
        // The indoor report is the player's own geometry, so companions are not gated on it.
        if (e.self && indoorState_ == 1 && (s->attributes & 0x8000u)) return;
        int32_t amount[3] = {};
        for (int k = 0; k < 3; ++k) {
            if (s->effect[k] != E_APPLY_AURA && s->effect[k] != E_AREA_AURA_PARTY) continue;
            const int32_t v = effectValue(e, *s, k, 0);
            amount[k] = heirloom ? (int32_t)((int64_t)v * 7 / 10) : v;
        }
        // two items (or an item and a set bonus / enchant) sharing one equip spell each count:
        // vMaNGOS casts per item and the holders sum; here the duplicate becomes another stack -
        // unless its amounts differ (an heirloom copy beside a full-strength one) or it rides a
        // different item (a weapon-specific crit bonus belongs to its own hand, I2 above)
        for (int i = 0; i < st.auraCount; ++i)
            if (st.auras[i].passive && st.auras[i].spell == id && st.auras[i].caster == e.guid &&
                st.auras[i].sourceItem == item &&
                st.auras[i].amount[0] == amount[0] && st.auras[i].amount[1] == amount[1] && st.auras[i].amount[2] == amount[2]) {
                if (st.auras[i].stacks < 255) ++st.auras[i].stacks;
                return;
            }
        // a second copy of the same spell (another item, an heirloom beside a full-strength
        // piece): addEngineAura would only refresh the first holder, so append this holder
        // directly - upstream casts per item and the holders sum
        bool duplicate = false;
        for (int i = 0; i < st.auraCount; ++i)
            duplicate = duplicate || (st.auras[i].passive && st.auras[i].spell == id && st.auras[i].caster == e.guid);
        if (duplicate && st.auraCount < UnitSpellState::kMaxAuras) {
            EAura a;
            a.spell = id; a.caster = e.guid; a.positive = isPositiveSpell(*s);
            a.startMs = now_; a.casterLevel = e.level; a.passive = true; a.sourceItem = item;
            a.charges = s->procCharges ? (int16_t)s->procCharges : (int16_t)0;
            for (int k = 0; k < 3; ++k) {
                if (s->effect[k] != E_APPLY_AURA && s->effect[k] != E_AREA_AURA_PARTY) continue;
                a.effMask |= (uint8_t)(1 << k);
                a.type[k] = (uint16_t)s->aura[k]; a.misc[k] = s->miscValue[k];
                a.amount[k] = amount[k]; a.period[k] = s->amplitude[k];
                a.nextTick[k] = a.period[k] ? now_ + a.period[k] : 0;
            }
            if (a.effMask) st.auras[st.auraCount++] = a;
            return;
        }
        for (int k = 0; k < 3; ++k) {
            if (s->effect[k] != E_APPLY_AURA && s->effect[k] != E_AREA_AURA_PARTY) continue;
            addEngineAura(e, e, *s, k, amount[k], now_, false, false);   // AddAura: no diminishing group
        }
        for (int i = 0; i < st.auraCount; ++i)
            if (st.auras[i].spell == id && st.auras[i].caster == e.guid && !st.auras[i].passive) {
                st.auras[i].passive = true;
                st.auras[i].endMs = 0;
                st.auras[i].sourceItem = item;
            }
    };
    for (uint32_t id : bookOf(e)) {
        const SpellInfo* s = data_->spellInfo(id);
        if (s && (s->attributes & ATTR_PASSIVE)) addPassive(id, 0);
    }
    const CharacterProfile& pr = profileOf(e);
    for (int slot = 0; slot < 19; ++slot) {
        const ItemStats* is = data_->itemStat(pr.equipment[(size_t)slot]);
        if (!is || slotBrokenFor(pr, slot)) continue;   // I2: broken companion gear gives no equip spells either
        const bool heirloom = e.bot && (pr.heirloomEquipMask & (1u << slot));
        for (const ItemSpell& sp : is->spells)
            if (sp.spell && sp.trigger == 1) addPassive(sp.spell, pr.equipment[(size_t)slot], heirloom);   // 1 = on equip
        for (const uint32_t id : data_->itemEnchantIds(pr.equipEnch[(size_t)slot]))   // batch C2: EQUIP_SPELL enchants (and a property's)
            if (const EnchantDef* d = id ? data_->enchant(id) : nullptr)
                for (int k = 0; k < 3; ++k)
                    if (d->type[k] == 3 && d->spell[k] && data_->spellInfo(d->spell[k])) addPassive(d->spell[k], pr.equipment[(size_t)slot], heirloom);
    }
    for (int j = 0; j < 4; ++j) {   // a worn quiver / ammo pouch carries its on-equip spell (ranged ammo haste)
        const uint32_t bagEntry = pr.wornBag[j];
        const ItemStats* is = bagEntry ? data_->itemStat(bagEntry) : nullptr;
        if (!is) continue;
        for (const ItemSpell& sp : is->spells)
            if (sp.spell && sp.trigger == 1) addPassive(sp.spell, bagEntry);
    }
    // parity pass: item set bonuses (vMaNGOS Player::AddItemsSetItem: a set's spells once enough of it is worn)
    if (g_realm.itemSets && !data_->itemSets.empty() && !data_->itemSetOf.empty()) {   // (realm rule)
        std::unordered_map<uint32_t, uint8_t> worn, wornHeirloom;
        for (int slot = 0; slot < 19; ++slot) {
            auto it = data_->itemSetOf.find(pr.equipment[(size_t)slot]);
            // (_ApplyAllItemMods: "item set bonuses not dependent from item broken state"; every worn piece counts)
            if (it == data_->itemSetOf.end()) continue;
            ++worn[it->second];
            if (e.bot && (pr.heirloomEquipMask & (1u << slot))) ++wornHeirloom[it->second];
        }
        for (const auto& [set, n] : worn) {
            auto is = data_->itemSets.find(set);
            if (is == data_->itemSets.end()) continue;
            if (is->second.skill && e.self && skillValue(is->second.skill) < is->second.skillRank) continue;
            for (int k = 0; k < 8; ++k)
                if (is->second.spells[(size_t)k] && is->second.thresholds[(size_t)k] && n >= is->second.thresholds[(size_t)k])
                    addPassive(is->second.spells[(size_t)k], 0, wornHeirloom[set] == n);   // I2: a set worn wholly as heirlooms is weakened with them
        }
    }
    recalcStats(e);
    st.auraFieldsDirty = true;
    st.breathMult = breathMultBefore;
    st.breathMultSet = breathMultSetBefore;
    const auto breathAfter = passiveBreath();
    if (breathAfter.first && !breathBefore.first) breathAuraChanged(e, 82, true);
    else if (!breathAfter.first && breathBefore.first) breathAuraChanged(e, 82, false);
    else if (breathAfter.second != breathBefore.second) breathAuraChanged(e, 155, true);
}

// ---------------------------------------------------------------- spell values
int32_t World::effectValue(const Entity& caster, const SpellInfo& s, int k, uint8_t combo) const {
    if (customBpSpell_ == s.id && k == (s.effect[0] ? 0 : s.effect[1] ? 1 : 2)) return customBp_;   // (CastCustomSpell: the script's value)
    int32_t level = (int32_t)caster.level;
    if (s.maxLevel && level > (int32_t)s.maxLevel) level = (int32_t)s.maxLevel;
    level -= (int32_t)std::max(s.spellLevel, s.baseLevel);
    if (level < 0) level = 0;
    const float perLevel = s.realPointsPerLevel[k];
    int32_t v = s.basePoints[k] + (int32_t)(perLevel * level);
    const int32_t dice = (int32_t)s.dieSides[k];
    if (dice > 1) v += 1 + (int32_t)const_cast<Rng&>(rng_).below((uint32_t)dice);
    else v += (int32_t)std::max<uint32_t>(s.baseDice[k], dice ? 1u : s.baseDice[k]);
    if (combo && s.pointsPerCombo[k] != 0.0f) v += (int32_t)(s.pointsPerCombo[k] * combo);
    if (spellModOwner(caster)) {   // SPELLMOD_ALL_EFFECTS, SPELLMOD_EFFECT_PAST_FIRST (talents; step 8: companions too; a pet takes its owner's)
        World* self = const_cast<World*>(this);
        v = (int32_t)self->applySpellMod(caster, s, 8, (float)v);
        if (k > 0) v = (int32_t)self->applySpellMod(caster, s, 20, (float)v);
        // vMaNGOS applies these by the effect's aura, not by its index: ATTACK_POWER (3) in the AP auras, SPEED (12) in the speed
        // auras (Pathfinding on Aspect of the Cheetah / Pack), HASTE (23) in the haste auras
        const uint32_t au = s.aura[k];
        if (au == 99 || au == 124 || au == 166 || au == 167) v = (int32_t)self->applySpellMod(caster, s, 3, (float)v);
        if (au == 31 || au == 129 || au == 171 || au == 33) v = (int32_t)self->applySpellMod(caster, s, 12, (float)v);
        if (au == 65 || au == 9 || au == 138 || au == 140 || au == 141) v = (int32_t)self->applySpellMod(caster, s, 23, (float)v);
    }
    return v;
}

float World::meleeCritChance(const Entity& a) const {
    if (const UnitSpellState* st = spellStateIf(a)) return std::max(0.0f, st->crit);
    return 5.0f;
}

float World::spellCritChance(const Entity& a, uint32_t school) const {
    if (a.objType == 3 && !a.self && !a.bot) {   // Unit::GetSpellCritChance: mobs cannot land critical strikes with spells; totems and pets of a player can
        const Entity* o = a.petOwner ? entity(a.petOwner) : nullptr;
        if (!o || !(o->self || o->bot)) return 0.0f;
    }
    if (const UnitSpellState* st = spellStateIf(a)) return std::max(0.0f, st->spellCrit + (school < 7 ? st->spellCritSchool[school] : 0.0f));
    return 0.0f;
}

void World::rageFromDamage(Entity& e, int32_t damage, bool dealt) {
    if (e.powerType != 1 || damage <= 0) return;
    // the 1.12 rage conversion: c = 0.0091107836 L^2 + 3.225598133 L + 4.2652911; dealt 7.5 d / c, taken 2.5 d / c
    const float L = (float)std::max<uint8_t>(1, e.level);
    const float c = 0.0091107836f * L * L + 3.225598133f * L + 4.2652911f;
    float r = (dealt ? 7.5f : 2.5f) * damage / c;
    if (!dealt && hasAuraNamed(e, "Berserker Rage")) r *= 1.3f;   // (Player::RewardRage)
    // rage is stored in whole points here (the original keeps tenths: uint32(addRage * 10)): the fractions are carried so the sum is the same
    UnitSpellState& rs = spellState(e);
    rs.rageFrac += std::floor(r * 10.0f) / 10.0f;
    const int32_t whole = (int32_t)rs.rageFrac;
    rs.rageFrac -= (float)whole;
    e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + whole);
}

// ---------------------------------------------------------------- damage / heal with the engine's modifiers
bool World::spellIsPositive(const SpellInfo& s) { return isPositiveSpell(s); }
bool World::spellIsPositiveVm(const SpellInfo& s) const { return vmPositiveSpell(data_, s); }

float World::auraTypeSum(const Entity& e, uint16_t type, int32_t miscMask) const {
    const UnitSpellState* st = spellStateIf(e);
    float sum = 0;
    if (!st) return 0;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == type && (miscMask < 0 || (st->auras[i].misc[k] & miscMask)))
                sum += (float)st->auras[i].amount[k] * (float)std::max<uint8_t>(1, st->auras[i].stacks);
    return sum;
}
// GetTotalAuraModifierByMiscValue(SPELL_AURA_MOD_MECHANIC_RESISTANCE, mechanic): the misc is the
// mechanic itself, not a mask, so auraTypeSum's mask test cannot read it
float World::mechanicResistOf(const Entity& e, uint32_t mechanic) const {
    const UnitSpellState* st = spellStateIf(e);
    if (!st || !mechanic) return 0;
    float sum = 0;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == 117 &&
                st->auras[i].misc[k] == (int32_t)mechanic)
                sum += (float)st->auras[i].amount[k] * (float)std::max<uint8_t>(1, st->auras[i].stacks);
    return sum;
}
bool World::hasAuraTypeRaw(const Entity& e, uint16_t type) const {
    const UnitSpellState* st = spellStateIf(e);
    if (!st) return false;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == type) return true;
    return false;
}

void World::dropAggroOn(Entity& target) {
    for (Entity& o : pool_) {
        if (!o.used || &o == &target || o.dead) continue;
        for (int i = 0; i < o.threatCount; ++i)
            if (o.threat[i].who == target.guid) { o.threat[i] = o.threat[--o.threatCount]; break; }
        if (o.victim == target.guid) o.victim = o.target = 0;
    }
    emit(SimEvent::ThreatChanged, target.guid, 0, 0, 0);
}

bool World::unitSchoolImmune(const Entity& dst, uint32_t schoolMask) const {
    const UnitSpellState* ds = spellStateIf(dst);
    if (!ds) return false;
    for (int i = 0; i < ds->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((ds->auras[i].effMask & (1 << k)) && (ds->auras[i].type[k] == 39 || ds->auras[i].type[k] == 40) &&
                ((uint32_t)ds->auras[i].misc[k] & schoolMask))
                return true;
    return false;
}

// vMaNGOS Unit::IsImmuneToSpell, the mechanic part: an immunity aura stops a spell of its mechanic when one is helpful and
// the other harmful (or the aura has SPELL_ATTR_EX_IMMUNITY_TO_HOSTILE_AND_FRIENDLY_EFFECTS) - so the harmful Recently
// Bandaged stops the next bandage, Weakened Soul the next shield, Forbearance the next bubble, on yourself too
// vMaNGOS Spell::update: a channel whose aura is gone from its target (or never landed) ends
void World::channelAuraBroken(uint64_t casterGuid, uint32_t spell, uint32_t nowMs) {
    Entity* c = entity(casterGuid);
    if (!c) return;
    UnitSpellState* cs = spellStateIfMutable(*c);
    if (cs && cs->channelSpell == spell && cs->channelEndMs > nowMs) cs->channelEndMs = nowMs;
}

bool World::unitMechanicImmune(const Entity& dst, const SpellInfo& s) const {
    if (!s.mechanic || (s.attributes & 0x20000000u) || !data_) return false;
    const UnitSpellState* ds = spellStateIf(dst);
    if (!ds) return false;
    const bool positive = isPositiveSpell(s);
    for (int i = 0; i < ds->auraCount; ++i) {
        const EAura& a = ds->auras[i];
        if (a.spell == s.id) continue;
        for (int j = 0; j < 3; ++j) {
            if (!(a.effMask & (1 << j)) || a.type[j] != 77 || a.misc[j] != (int32_t)s.mechanic) continue;
            const SpellInfo* is = data_->spellInfo(a.spell);
            if (!is || isPositiveSpell(*is) != positive || (is->attrEx & 0x10000u)) return true;
        }
    }
    return false;
}

bool World::unitImmuneToSpellEffect(const Entity& dst, const SpellInfo& s, int k) const {
    if (s.attributes & 0x20000000u) return false;   // (no immunities)
    const UnitSpellState* ds = spellStateIf(dst);
    if (!ds) return false;
    const bool positive = isPositiveSpell(s);
    const uint32_t mech = s.effMechanic[k] ? s.effMechanic[k] : s.mechanic;
    for (int i = 0; i < ds->auraCount; ++i) {
        const EAura& a = ds->auras[i];
        if (a.spell == s.id) continue;
        if (a.spell == 20594 && !positive && (s.dispel == 3 || s.dispel == 4)) return true;   // StoneformAuraScript: disease and poison
        for (int j = 0; j < 3; ++j) {
            if (!(a.effMask & (1 << j))) continue;
            const int32_t m = a.misc[j];
            switch (a.type[j]) {
                case 39: if (!positive && s.school < 32 && (m & (1 << s.school))) return true; break;   // school
                case 77: if (mech && m == (int32_t)mech && !positive) return true; break;                // mechanic
                case 37: if (!positive && m == (int32_t)s.effect[k]) return true; break;               // effect
                case 38: if (!positive && s.effect[k] == E_APPLY_AURA && m == (int32_t)s.aura[k]) return true; break;   // aura state
                case 41: if (!positive && s.dispel && m == (int32_t)s.dispel) return true; break;      // dispel type
                default: break;
            }
        }
    }
    return false;
}

void World::engineDamage(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint8_t school, uint32_t nowMs,
                         uint8_t flags, bool periodic) {
    if (!dst.alive() || amount <= 0) return;
    // pack4: npc_eris_havenfire_peasantAI::DamageTaken - an archer's Shoot on a peasant is urand(80, 105)
    if (ekq_.eris.active && src.entry == 14489 && (dst.entry == 14484 || dst.entry == 14485)) amount = 80 + (int32_t)rng_.below(26);
    if (spell != 27965 && hasAuraFrom(dst, 27827)) return;   // Spirit of Redemption: nothing hurts it (SpellCaster: no damage under 27827)
    if (&src != &dst && unitSchoolImmune(dst, 1u << std::min<uint32_t>(school, 6))) {   // Divine Shield, Ice Block, Blessing of Protection ...
        emit(SimEvent::Damage, src.guid, dst.guid, spell, 0, school, (uint8_t)(flags | 0x10));   // ("Immune")
        return;
    }
    float dmg = (float)amount;
    if (src.petHunter && !periodic && !spell) dmg *= petHappinessDamage(src);   // batch E/P2: happiness scales the pet's base melee damage only (Pet::UpdateDamagePhysical), not Claw/Bite spell damage
    if (UnitSpellState* ss = spellState_.count(src.guid) ? &spellState_[src.guid] : nullptr)
        dmg *= ss->dmgDoneMult[std::min<uint8_t>(school, 6)];
    UnitSpellState* ds = spellState_.count(dst.guid) ? &spellState_[dst.guid] : nullptr;
    if (ds) dmg *= ds->dmgTakenMult[std::min<uint8_t>(school, 6)];
    if (school == 0 && spell && ds) {   // MOD_RANGED_DAMAGE_TAKEN (Elune's Grace): flat, off ranged attacks
        const SpellInfo* rs0 = data_ ? data_->spellInfo(spell) : nullptr;
        if (rs0 && rs0->dmgClass == 3) dmg = std::max(1.0f, dmg + auraTypeSum(dst, 113));
    }
    // armor (physical) / resistance (magic, an average partial resist)
    if (school == 0) {
        const float armor = (float)dst.armor;
        const float reduce = armor / (armor + 400.0f + 85.0f * src.level);
        dmg *= 1.0f - std::min(0.75f, reduce);
    } else {
        // partial resists (vMaNGOS Unit::CalculateDamageAbsorbAndResist +
        // RollMagicResistanceMultiplierOutcomeAgainst): 0 / 25 / 50 / 75 % by the resistance table,
        // DoTs a tenth as likely; binary / ignore-resistances spells are not partially resisted
        // (their hit roll took the resistance) - but vulnerability (a negative chance, Curse of
        // Elements and kin) still amplifies even those: `if (canResist || resistanceChance < 0)`
        const SpellInfo* rs = spell && data_ ? data_->spellInfo(spell) : nullptr;
        const float resistChance = spellResistChance(src, dst, school, true) * 100.0f;
        if (!(rs && (isBinarySpell(*rs) || (rs->attrEx4 & 0x1))) || resistChance < 0.0f) {
            float chance = resistChance;
            // DoTs are a tenth as likely to be partially resisted, except the four boss breaths vMaNGOS
            // lists as following the normal rules (RollMagicResistanceMultiplierOutcomeAgainst);
            // damage with no spell behind it is not a DoT there either (spellProto is required)
            if (periodic && spell && spell != 23461 && spell != 24818 && spell != 25812 && spell != 28531) chance *= 0.1f;
            dmg *= 1.0f - rollPartialResist(chance, rng_);
        }
    }
    int32_t d = std::max(1, (int32_t)(dmg + 0.5f));
    // absorbs (Power Word: Shield, Ice Barrier, Mana Shield ...)
    if (ds) {
        for (int i = 0; i < ds->auraCount && d > 0; ++i) {
            EAura& a = ds->auras[i];
            for (int k = 0; k < 3 && d > 0; ++k) {
                if (!(a.effMask & (1 << k))) continue;
                if (a.type[k] == A_SCHOOL_ABSORB && (a.misc[k] & (1 << school)) && a.amount[k] > 0) {
                    const int32_t take = std::min(d, a.amount[k]);
                    a.amount[k] -= take;
                    d -= take;
                    if (a.amount[k] <= 0) a.endMs = nowMs;   // used up: goes on the next tick
                } else if (a.type[k] == A_MANA_SHIELD && (a.misc[k] & (1 << school)) && a.amount[k] > 0 && dst.powerType == 0) {
                    const int32_t take = std::min({d, a.amount[k], dst.power / 2});
                    a.amount[k] -= take;
                    dst.power -= take * 2;
                    d -= take;
                    if (a.amount[k] <= 0) a.endMs = nowMs;
                }
            }
        }
        if (d <= 0) { emit(SimEvent::Damage, src.guid, dst.guid, spell, 0, school, (uint8_t)(flags | 0x20)); return; }   // absorbed
    }
    // damage breaks fear, polymorph-like confusion and stealth (the auras that break on damage)
    if (ds && !periodic) {
        for (int i = ds->auraCount - 1; i >= 0; --i) {
            const SpellInfo* as = data_ ? data_->spellInfo(ds->auras[i].spell) : nullptr;
            if (as && (as->auraInterruptFlags & 0x2) && ds->auras[i].caster != src.guid + 0) {
                const uint64_t by = ds->auras[i].caster;
                removeEngineAura(dst, i, false, nowMs);
                channelAuraBroken(by, as->id, nowMs);   // (a bandage: its channel stops with it)
            }
        }
        if (&src != &dst && d > 0) removeAurasByInterrupt(dst, 0x1u);   // HOSTILE_ACTION_RECEIVED_CANCELS (Spell::DoSpellHitOnUnit: a damaging hostile spell)
    }
    const uint8_t evFlags = (uint8_t)(flags | (periodic ? 4 : 0));
    // the old path does health, threat, death and the event; armor is already in d
    const uint32_t savedArmor = dst.armor;
    dst.armor = 0;
    const int before = eventCount_;
    inEngineDamage_ = true;
    applyDamage(src, dst, d, spell, school, nowMs);
    inEngineDamage_ = false;
    dst.armor = savedArmor;
    for (int i = before; i < eventCount_; ++i)
        if (events_[i].type == SimEvent::Damage && events_[i].a == src.guid && events_[i].b == dst.guid) events_[i].flags |= evFlags;
    if (!spell) rageFromDamage(src, d, true);   // (parity pass: only white swings make rage for the attacker)
    rageFromDamage(dst, d, false);
    if (d > 0 && dst.alive() && dst.objType == 3) critterHit(dst, src, nowMs);
    // (parity pass, Unit::DealDamage: a sitting victim gets up; what needed sitting ends)
    if (d > 0 && dst.standState && &src != &dst && (dst.self || dst.bot)) { setStandState(dst, 0); removeAurasByInterrupt(dst, 0x40000u); }
    // channels and casts are pushed back / broken by damage (the player's)
    // (vMaNGOS Unit::DealDamage -> Spell::Delayed / DelayedChannel: 1.0, 0.8, 0.6, 0.4, then 0.2 s, never past the cast's length)
    if (UnitSpellState* cs = (dst.self || spellState_.count(dst.guid)) && !periodic && &src != &dst ? &spellState(dst) : nullptr) {   // (step 6: creatures' casts too)
        if (cs->castSpell) {
            const SpellInfo* cs_s = data_ ? data_->spellInfo(cs->castSpell) : nullptr;
            if (cs_s && (cs_s->interruptFlags & 0x10)) cancelSpellCast(dst, 35, nowMs);      // DAMAGE_CANCELS
            else if (cs_s && (cs_s->interruptFlags & 0x02) && !(frand01(rng_) * 100.0f < applySpellMod(dst, *cs_s, 9, 0.0f))) {   // DAMAGE_PUSHBACK (not with SPELLMOD_NOT_LOSE_CASTING_TIME: Focused Casting, Burning Soul)
                uint32_t delay = cs->delayCount < 5 ? 1000u - cs->delayCount++ * 200u : 200u;
                delay = (uint32_t)(delay * (100.0f - std::min(100.0f, std::max(0.0f, auraTypeSum(dst, 149)))) / 100.0f);   // RESIST_PUSHBACK (Concentration Aura, Barkskin)
                const uint32_t total = cs->castEndMs > cs->castStartMs ? cs->castEndMs - cs->castStartMs : 0;
                const uint32_t left = cs->castEndMs > nowMs ? cs->castEndMs - nowMs : 0;
                cs->castEndMs = nowMs + std::min(total, left + delay);
                emit(SimEvent::Message, dst.guid, 0, cs->castSpell, (int32_t)delay, 0, 0xF4);   // 0xF4: SMSG_SPELL_DELAYED
            }
        } else if (cs->channelSpell) {
            const SpellInfo* ch = data_ ? data_->spellInfo(cs->channelSpell) : nullptr;
            if (ch && (ch->channelInterruptFlags & 0x4000)) {                                 // the channel loses time
                const uint32_t delay = cs->delayCount < 5 ? 1000u - cs->delayCount++ * 200u : 200u;
                cs->channelEndMs = cs->channelEndMs > nowMs + delay ? cs->channelEndMs - delay : nowMs;
                emit(SimEvent::Message, dst.guid, 0, cs->channelSpell, (int32_t)(cs->channelEndMs - nowMs), 0, 0xED);   // 0xED: MSG_CHANNEL_UPDATE
            } else if (ch && (ch->channelInterruptFlags & 0x2)) {
                cancelSpellCast(dst, 35, nowMs);
            }
        }
    }
}

void World::engineHeal(Entity& src, Entity& dst, int32_t amount, uint32_t spell, uint32_t nowMs, bool crit, bool periodic) {
    if (!dst.alive() || amount <= 0) return;
    float h = (float)amount;
    if (const UnitSpellState* ss = spellStateIf(src)) h *= ss->healDoneMult;
    if (const UnitSpellState* ds = spellStateIf(dst)) h *= ds->healTakenMult;
    if (const SpellInfo* hs = spell && data_ ? data_->spellInfo(spell) : nullptr; hs && hs->family == 11 && (hs->familyFlags & 0x40))   // Healing Way: a Healing Wave heals more
        if (const UnitSpellState* ds = spellStateIf(dst))
            for (int i = 0; i < ds->auraCount; ++i)
                if (ds->auras[i].spell == 29203) h *= 1.0f + ds->auras[i].amount[0] * (float)std::max<uint8_t>(1, ds->auras[i].stacks) / 100.0f;
    const int before = eventCount_;
    applyHeal(src, dst, std::max(1, (int32_t)(h + 0.5f)), spell, nowMs);
    for (int i = before; i < eventCount_; ++i)
        if (events_[i].type == SimEvent::Heal && events_[i].a == src.guid) events_[i].flags |= (uint8_t)((crit ? 2 : 0) | (periodic ? 4 : 0));
}

// ---------------------------------------------------------------- casting
// batch C: a cast the player aims at a bag item (Disenchant, Pick Lock on a lockbox): checked here, carried with the cast
uint8_t World::castSpell(Entity& caster, uint32_t spellId, uint64_t targetGuid, const float* dest, uint32_t nowMs,
                         bool triggered, uint32_t castItem)  {
    const int16_t savedT = curItemTarget_;
    const uint64_t savedG = curItemTargetGuid_;
    const uint32_t savedE = curItemTargetEntry_;
    int16_t it = -1;
    if (caster.self && spellItemTarget_ >= 0 && itemTargetEntry(spellItemTarget_)) it = spellItemTarget_;
    curItemTarget_ = it;
    curItemTargetGuid_ = it >= 0 ? spellItemTargetGuid_ : 0;
    curItemTargetEntry_ = it >= 0 ? itemTargetEntry(it) : 0;
    if (caster.self) spellItemTarget_ = -1;
    uint8_t r = 0;
    if (caster.self && data_ && !triggered)
        if (const SpellInfo* si = data_->spellInfo(spellId)) {
            bool enchantsItem = false;
            for (int k = 0; k < 3; ++k) enchantsItem = enchantsItem || si->effect[k] == 53 || si->effect[k] == 54;
            if (enchantsItem && it < 0) {   // Spell::CheckItems: no item target, no cast (the vial is kept)
                if ((si->attributes & 0x200u) && profiles_[0].equipment[15]) {   // HELD_ITEM_ONLY: the main hand
                    it = 115; curItemTarget_ = it; curItemTargetEntry_ = itemTargetEntry(it);
                } else r = 38;   // ITEM_GONE
            }
        }
    if (!r && it >= 0 && data_)
        if (const SpellInfo* si = data_->spellInfo(spellId)) {
            r = checkItemTargetCast(*si, it);
            if (!r && (si->effect[0] == 101 || si->effect[1] == 101 || si->effect[2] == 101)) r = feedPetCheck(it);   // batch E
        }
    if (!r) r = castSpellInner(caster, spellId, targetGuid, dest, nowMs, triggered, castItem);
    curItemTarget_ = savedT;
    curItemTargetGuid_ = savedG;
    curItemTargetEntry_ = savedE;
    return r;
}

uint8_t World::castSpellInner(Entity& caster, uint32_t spellId, uint64_t targetGuid, const float* dest, uint32_t nowMs,
                         bool triggered, uint32_t castItem) {
    const SpellInfo* sp = data_ ? data_->spellInfo(spellId) : nullptr;
    if (!sp) return 28;                                          // ERROR
    const SpellInfo& s = *sp;
    UnitSpellState& st = spellState(caster);
    // CASTER_DEAD (an object - a trap, a script's source - always may). Spell::CheckCast: not for a passive, a CASTABLE_WHILE_DEAD
    // (0x800000) spell, or a triggered one (here: a creature's - its death scripts) - issue #49: Sneed's Shredder's death script
    // casts Eject Sneed (5141, CASTABLE_WHILE_DEAD); refused, Sneed never came and the Mast Room Door stayed shut
    if (!caster.alive() && caster.objType != 5 && !(s.attributes & (0x40u | 0x800000u)) && !(triggered && caster.objType == 3 && !caster.self && !caster.bot))
        return 19;
    struct CastScope {   // the proc log lives for the outermost cast
        World& w; explicit CastScope(World& ww) : w(ww) { if (w.castDepth_++ == 0) { w.procFiredLog_.clear(); w.healLog_.clear(); } }
        ~CastScope() { --w.castDepth_; }
    } castScope(*this);
    // Auto Shot / Shoot / Throw (SPELL_ATTR_EX2_AUTOREPEAT_FLAG): the shots go on by themselves until cancelled
    if (!triggered && isAutoRepeat(s) && engineChar(caster)) {
        if (st.autoRepeatSpell == spellId && st.autoRepeatTarget == targetGuid) return 0;
        const ItemTemplate* w = data_->item(profileOf(caster).equipment[17]);
        if (!w || w->dmgMax <= 0) return 25;                     // EQUIPPED_ITEM (needs a ranged weapon)
        Entity* t = targetGuid ? entity(targetGuid) : nullptr;
        if (!t || !t->alive()) return 10;
        if (!canAttack(caster, *t)) return 107;
        const float d = d3(caster, *t);
        const float maxR = std::max(5.0f, data_->rangeMax(s)) + t->boundingRadius + caster.boundingRadius;
        if (d > maxR) return 89;
        if (w->subclass != 19 && d < 8.0f) return 118;           // TOO_CLOSE (bows, guns, thrown)
        if (!ammoExempt(s.id) && needsAmmo(caster) && !loadedAmmo(caster)) return 67;   // NO_AMMO (batch K)
        if (!lineOfSight(caster, *t)) return 42;                 // LINE_OF_SIGHT (batch A)
        if (caster.self && !(s.attributes & 0x01000000u)) {      // SPELL_ATTR_ALLOW_WHILE_MOUNTED (CheckCast, below)
            if (flightActive_) return 58;                        // NOT_ON_TAXI
            if (hasAuraTypeRaw(caster, A_MOUNTED)) dismount(caster, nowMs);
        }
        st.autoRepeatSpell = spellId;
        st.autoRepeatTarget = targetGuid;
        st.nextRangedMs = std::max(st.nextRangedMs, nowMs + 500);   // (the first shot: half a second)
        if (caster.victim) caster.victim = 0;   // (ranged and melee: one at a time)
        return 0;
    }
    // (bug pass, Spell::prepare: casting stands a sitting caster up - food and drink sit it down)
    if (!triggered && caster.standState && caster.standState != 7 && (caster.self || caster.bot) && !(s.auraInterruptFlags & 0x40000u))
        setStandState(caster, 0);
    if (!triggered) {
        if (caster.self && !castItem && !scriptCast_ && !knowsWholeSpell(spellId)) return 56;   // NOT_KNOWN
        if (caster.self && !flightActive_ && hasAuraTypeRaw(caster, A_MOUNTED) &&
            (s.aura[0] == A_MOUNTED || s.aura[1] == A_MOUNTED || s.aura[2] == A_MOUNTED)) {
            dismount(caster, nowMs);
            return 0;
        }
        // vMaNGOS Spell::CheckCast: only enforce known geometry classification.
        if (caster.self && indoorState_ >= 0) {
            if (indoorState_ == 1 && (s.attributes & 0x8000u)) return 85; // ONLY_OUTDOORS
            if (indoorState_ == 0 && (s.attributes & 0x4000u)) return 82; // ONLY_INDOORS
        }
        if ((s.attributes & ATTR_PASSIVE) && !scriptCast_) return 99;              // SPELL_UNAVAILABLE
        if (st.castSpell || st.channelSpell) return 97;          // SPELL_IN_PROGRESS
        if (st.stunned) return 100;                              // STUNNED
        if (st.feared) return 30;                                // FLEEING
        if (st.confused) return 22;                              // CONFUSED
        if (st.silenced && s.dmgClass == 1) return 96;           // SILENCED (magic)
        if (st.pacified && s.dmgClass != 1) return 90;           // PACIFIED (physical)
        if ((s.attributes & ATTR_RANGED) && !ammoExempt(s.id) && needsAmmo(caster) && !loadedAmmo(caster)) return 67;   // NO_AMMO (batch K)
        auto cd = st.cooldownEnd.find(spellId);
        if (cd != st.cooldownEnd.end() && caster.self && !castItem && s.recoveryTime && cd->second != 0xFFFFFFFFu && cd->second > nowMs && cd->second - nowMs > (uint32_t)s.recoveryTime + 1000u) {
            // a cooldown can never be longer than the spell's own (spellmods only shorten it): playtest "deep freeze" (minutes on a 10-15 s spell)
            char b[160]; snprintf(b, sizeof b, "cooldown clamp: spell %u had %u ms left, the spell's own is %d", spellId, cd->second - nowMs, (int)s.recoveryTime);
            diag.push_back(b);
            cd->second = nowMs + (uint32_t)s.recoveryTime;
        }
        if (cd != st.cooldownEnd.end() && nowMs < cd->second) return 60;   // NOT_READY
        // (batch A: the target must be in sight - SPELL_ATTR_EX2_IGNORE_LINE_OF_SIGHT spells excepted)
        if (targetGuid && targetGuid != caster.guid && !(s.attrEx2 & 0x4))
            if (const Entity* lt = entity(targetGuid)) if (lt->objType != 5 && !lineOfSight(caster, *lt)) return 42;   // LINE_OF_SIGHT
        // IsSpellReady(spell, item): an item cast's category is the item spell's category outright (0 = no category
        // check), not the spell's - startSpellCooldown records it under that category (or the spell's when the item
        // has none, AddCooldown's asymmetry, so a category-0 item is not gated by its spell's category cooldown)
        uint32_t effCategory = s.category;
        if (castItem && caster.self)
            if (const ItemStats* is = data_->itemStat(castItem))
                for (const ItemSpell& isp : is->spells)
                    if (isp.spell == s.id) { effCategory = isp.category; break; }
        if (effCategory) {
            auto cc = st.categoryEnd.find(effCategory);
            if (cc != st.categoryEnd.end() && caster.self && !castItem && s.categoryRecoveryTime && cc->second != 0xFFFFFFFFu && cc->second > nowMs && cc->second - nowMs > s.categoryRecoveryTime + 1000u) {
                char b[160]; snprintf(b, sizeof b, "cooldown clamp: category %u of spell %u had %u ms left, the spell's own is %u", effCategory, spellId, cc->second - nowMs, (unsigned)s.categoryRecoveryTime);
                diag.push_back(b);
                cc->second = nowMs + s.categoryRecoveryTime;
            }
            if (cc != st.categoryEnd.end() && nowMs < cc->second) return 60;
        }
        if (s.startRecoveryTime && nowMs < st.gcdEnd) return 60;
        // SPELL_ATTR_NOT_IN_COMBAT_ONLY_PEACEFUL (Charge, Stealth, Vanish's opposite ...): Spell::CheckCast -> AFFECTING_COMBAT (0; 255 is the code here)
        if ((s.attributes & 0x10000000u) && (caster.self || caster.bot) && inCombatWith(caster)) return 255;
        // SPELL_EFFECT_CHARGE on a rooted caster: SPELL_FAILED_ROOTED
        if ((s.effect[0] == E_CHARGE || s.effect[1] == E_CHARGE || s.effect[2] == E_CHARGE) && (st.rooted || st.stunned)) return 95;
        // stances / forms (vMaNGOS GetErrorAtShapeshiftedCast)
        if (const uint8_t why = shapeshiftError(s, st.form)) return why;
        if (usesComboPoints(s) && (s.attrEx & ATTREX_REQ_COMBO_POINTS) && (!st.comboPoints || st.comboTarget != targetGuid))
            return s.family == 4 ? 10 : 70;   // Spell::CheckPower: a warrior (Overpower's mark) gets BAD_TARGETS, the others NO_COMBO_POINTS
        // caster aura state: 1 DEFENSE (dodged / parried / blocked: Revenge, Riposte, Mongoose Bite), 7 HUNTER_PARRY (Counterattack)
        if (s.casterAuraState == 1 && nowMs >= st.reactiveEnd[1]) return 18;
        if (s.casterAuraState == 7 && nowMs >= st.reactiveEnd[2]) return 18;
        if (const uint8_t why = scriptCheckCast(caster, s, targetGuid ? entity(targetGuid) : nullptr)) return why;   // (parity pass)
        if (!spellFocusNear(caster, s)) return 94;   // REQUIRES_SPELL_FOCUS (before the reagents, as in Spell::CheckItems)
        // reagents (CheckItems: an expendable cast item on its last charge does not count toward a reagent
        // count above 1 - it is used up on top of the reagents, so one extra unit must be there)
        if (caster.self && !freeReagents(caster, s))
            for (int r = 0; r < 8; ++r) {
                if (!s.reagent[r] || !s.reagentCount[r]) continue;
                uint32_t need = s.reagentCount[r];
                if (castItem && s.reagent[r] == castItem && need > 1 && itemTemplateCharges(castItem) < 0) {
                    const CharacterProfile& pr = profiles_[0];
                    int32_t left = -itemTemplateCharges(castItem);
                    for (int i = 0; i < pr.bagCount; ++i)
                        if (pr.bag[i].entry == castItem) { left = itemChargesLeft(castItem, pr.bag[i].spellCharges); break; }
                    if (left <= 1) ++need;
                }
                if (countPlayerItem(s.reagent[r]) < need) return 92;
            }
        // power (Spell::CheckPower: a cast-item spell is free)
        uint32_t cost = castItem ? 0 : s.manaCost + s.manaCostPerLevel * caster.level;
        if (s.manaCostPct) cost += st.baseMana * s.manaCostPct / 100;
        cost = (uint32_t)std::max(0.0f, applySpellMod(caster, s, 14, (float)cost));   // SPELLMOD_COST
        const uint32_t pt = s.powerType == 1 ? 1 : s.powerType == 2 ? 2 : s.powerType == 3 ? 3 : s.powerType == (uint32_t)-2 ? 99 : 0;   // (2: a hunter pet's focus - issue #51: Growl, Bite, Claw were all NO_POWER)
        if (pt == 99) { if ((uint32_t)std::max(0, caster.hp) <= cost) return 77; }
        else if (cost) {
            const bool creatureFree = caster.objType == 3 && !caster.petOwner && !caster.bot &&
                                      (pt != caster.powerType || (pt == 0 && caster.maxPower == 0));
            if (pt != caster.powerType && !creatureFree) return 77;
            if (creatureFree) cost = 0;
            else {
            const int32_t have = caster.powerType == 1 ? caster.power * 10 : caster.power;   // rage in tenths in Spell.dbc
            if (have < (int32_t)cost) return 77;                 // NO_POWER
            }
        }
    }
    // the target
    Entity* target = targetGuid ? entity(targetGuid) : nullptr;
    const bool positive = isPositiveSpell(s);
    // casting (Spell::cast): AURA_INTERRUPT_ACTION_CANCELS (0x4) ends at the start of a spell the caster itself cast, but a stealth or
    // invisibility aura only when Spell::ShouldRemoveStealthAuras says so (not Camouflage / Shadowmeld / Vanish, not spells that
    // are allowed while stealthed, Improved Sap's chance); invisibility is spared by ATTR_EX2_ALLOW_WHILE_INVISIBLE
    if (!triggered && !(s.attributes & ATTR_PASSIVE)) {
        bool breakStealth = !(s.attrEx & 0x20u) && s.icon != 250 && s.icon != 103 && s.icon != 252;
        if (breakStealth && caster.self && s.icon == 249) {   // Sap: Improved Sap's chance to stay hidden
            const float keep = hasAura(caster, 14076) ? 0.30f : hasAura(caster, 14094) ? 0.60f : hasAura(caster, 14095) ? 0.90f : 0.0f;
            if (keep > 0.0f && frand(rng_) < keep) breakStealth = false;
        }
        UnitSpellState& cst = spellState(caster);
        for (int i = cst.auraCount - 1; i >= 0; --i) {
            if (cst.auras[i].passive || cst.auras[i].spell == spellId) continue;
            const SpellInfo* as = data_->spellInfo(cst.auras[i].spell);
            if (!as || !(as->auraInterruptFlags & 0x4u)) continue;
            if (as->dispel == 5 && !breakStealth) continue;                 // DISPEL_STEALTH
            if (as->dispel == 6 && (s.attrEx2 & 0x4000u)) continue;         // DISPEL_INVISIBILITY
            removeEngineAura(caster, i, false, nowMs);
        }
    }
    const bool trade = isTradeSpell(s);
    if (trade && !triggered) {   // step 4: objects, corpses, tools, foci, water (offline_professions.cpp)
        if (const uint8_t why = checkTradeCast(caster, s, target, dest)) return why;
        if (target && target != &caster) {
            const float maxR = std::max(5.0f, data_->rangeMax(s)) + target->boundingRadius + caster.boundingRadius +
                               (target->objType == 5 ? 5.0f : 0.0f);   // (issue #28: an object's model box - the client checks it)
            if (d3(caster, *target) > maxR) return 89;
        }
    } else if (!triggered && caster.self && !toolsHeld(s)) {
        return 120;   // vMaNGOS CheckItems: any spell's tools (Enchant Bracer's Runed Copper Rod)
    }
    if (trade) {
        if (!target) target = &caster;
    } else if (needsTarget(s)) {
        if (!target) {
            if (positive) target = &caster;
            else return 10;                                      // BAD_TARGETS
        }
        if (!target->alive()) return 101;                        // TARGETS_DEAD
        if (!positive && caster.objType != 5 && (target == &caster || !canCastOn(caster, *target))) return target == &caster ? 10 : 107;   // TARGET_FRIENDLY
        if (positive && caster.objType != 5 && target != &caster && canAttack(caster, *target) && !questCastSpell(s.id) && s.targetA[0] != T_DUELVSPLAYER && !(s.aura[0] == 1 || s.aura[1] == 1 || s.aura[2] == 1)) target = &caster;   // (Mind Vision looks through an enemy)   // a heal with an enemy selected (an object's spell keeps its given user target: remainders 19)
        // (batch B: not a spell a quest wants cast on that creature - Apply Salve on a Sickly Gazelle)
        // target aura state: 2 health under 20% (Execute)
        if (s.targetAuraState == 2 && target->hp * 5 > (int32_t)target->maxHp) return 103;
        float maxR = applySpellMod(caster, s, 5, data_->rangeMax(s)) + (target != &caster ? target->boundingRadius + caster.boundingRadius : 0.0f);
        if (target->objType == 5) maxR += 5.0f;   // (issue #28: an object is reached at its model's box - the client checks it; no box here)
        const float minR = data_->rangeMin(s);
        const float dist = target == &caster ? 0.0f : d3(caster, *target);
        if (!triggered && target != &caster) {
            if (dist > std::max(maxR, 5.0f)) return 89;          // OUT_OF_RANGE
            if (minR > 0 && dist < minR) return 118;             // TOO_CLOSE
        }
    } else if (!target) {
        target = &caster;
    }
    // Mind Control / Enslave Demon and kin (vMaNGOS Spell::CheckCast, MOD_POSSESS / MOD_CHARM):
    // not on an already-charmed target, not above the effect's level cap (it grows
    // with the caster's level, as CalculateDamage does), not while charmed yourself, and not on top of a pet or an
    // existing charm - a DISMISS_PET_FIRST spell (Enslave Demon) sends those away instead.
    // Triggered casts are script business (the Razorgore orb, a companion priest on an
    // understudy) and keep their old path, as do creature casters.
    if (!triggered && (caster.self || caster.bot) && target && target != &caster && target->objType == 3)
        for (int k = 0; k < 3; ++k) {
            if (s.effect[k] != E_APPLY_AURA || (s.aura[k] != 2 && s.aura[k] != 6)) continue;
            if (target->charmedBy) return 20;                    // SPELL_FAILED_CHARMED
            const int32_t cap = effectValue(caster, s, k, 0);
            if (cap > 0 && (int32_t)target->level > cap) return 32;   // SPELL_FAILED_HIGHLEVEL
            if (Entity* pet = petOf(caster); pet && pet->alive()) {
                if (s.attrEx & 0x1u) unsummonPet(caster, true, nowMs);   // SPELL_ATTR_EX_DISMISS_PET_FIRST
                else return 5;                                   // SPELL_FAILED_ALREADY_HAVE_SUMMON
            }
            if (Entity* held = charmOf(caster)) {
                if (s.attrEx & 0x1u) charmBreak(*held, nowMs);
                else return 4;                                   // SPELL_FAILED_ALREADY_HAVE_CHARM
            }
            if (caster.charmedBy) return 20;                     // SPELL_FAILED_CHARMED
            break;
        }
    // Eyes of the Beast (vMaNGOS Spell::CheckCast, SPELL_AURA_MOD_POSSESS_PET): no pet is
    // SPELL_FAILED_NO_PET (before, the cast went through, spent its mana and channelled at
    // nothing); not while charmed yourself, not on top of a different held creature, and
    // not on a pet someone else holds. Recasting on the pet already possessed is allowed
    // upstream (its charm guid is the pet's) and refreshes the aura.
    if (!triggered && (caster.self || caster.bot))
        for (int k = 0; k < 3; ++k) {
            if (s.effect[k] != E_APPLY_AURA || s.aura[k] != 128) continue;
            if (caster.charmedBy) return 20;                     // SPELL_FAILED_CHARMED
            Entity* pet = petOf(caster);
            if (!pet) return 76;                                 // SPELL_FAILED_NO_PET
            if (Entity* held = charmOf(caster); held && held != pet) return 4;   // ALREADY_HAVE_CHARM
            if (pet->charmedBy && pet->charmedBy != caster.guid) return 20;      // SPELL_FAILED_CHARMED
            break;
        }
    // Spell::CheckCast (parity audit I5): a mounted player casting anything that is not passive,
    // triggered or SPELL_ATTR_ALLOW_WHILE_MOUNTED dismounts first and the cast goes ahead - a
    // potion, a heal, a buff all put you on foot. On a taxi it is refused instead (NOT_ON_TAXI).
    // (Companions keep their saddles: they are in-house, not players. The mount toggle above and
    // item casts - useItem's first spell is untriggered - already ride this path.)
    if (!triggered && caster.self && !(s.attributes & (ATTR_PASSIVE | 0x01000000u))) {
        if (flightActive_) return 58;                            // NOT_ON_TAXI
        if (hasAuraTypeRaw(caster, A_MOUNTED)) dismount(caster, nowMs);
    }
    // the cast
    int32_t castMs = triggered || s.id == 4067 || s.id == 13237 ? 0 :   // (InstantCastScript: Big Bronze Bomb, Goblin Mortar)
                      (int32_t)applySpellMod(caster, s, 10, (float)data_->castTimeMs(s, caster.level));   // SPELLMOD_CASTING_TIME
    if (castMs > 0) castMs = (int32_t)(castMs / std::max(0.1f, st.castSpeedMult));
    if (isChanneled(s)) castMs = 0;
    if (!triggered && s.startRecoveryTime) st.gcdEnd = nowMs + (uint32_t)std::max(0.0f, applySpellMod(caster, s, 21, (float)s.startRecoveryTime));
    if (castMs > 0 && !(s.attributes & (ATTR_ON_NEXT_SWING | ATTR_ON_NEXT_SWING_2))) {
        st.castSpell = spellId;
        st.delayCount = 0;
        st.castStartMs = nowMs;
        st.castEndMs = nowMs + (uint32_t)castMs;
        st.castTarget = target ? target->guid : 0;
        st.hasDest = dest != nullptr;
        if (dest) { st.dest[0] = dest[0]; st.dest[1] = dest[1]; st.dest[2] = dest[2]; }
        st.castItem = castItem;
        st.castItemTarget = curItemTarget_;
        st.castItemTargetEntry = curItemTargetEntry_;
        st.castItemTargetGuid = curItemTargetGuid_;
        emit(SimEvent::CastStarted, caster.guid, st.castTarget, spellId, castMs, (uint8_t)s.school);
        return 0;
    }
    // next-swing abilities (Heroic Strike, Maul, Cleave, Raptor Strike): the next melee swing is this one
    if ((s.attributes & (ATTR_ON_NEXT_SWING | ATTR_ON_NEXT_SWING_2)) && !triggered) {
        st.nextSwingSpell = spellId;
        if (target && target != &caster && !caster.victim) startAttack(caster, target->guid, nowMs);
        return 0;
    }
    if (trade && !triggered && caster.self)   // (an instant trade spell: Spell::cast's CheckCast(false) at once)
        if (const uint8_t why = tradeCastFinalCheck(caster, s, target, dest)) return why;
    executeSpell(caster, s, target ? target->guid : 0, dest, nowMs, castItem, triggered);
    return 0;
}

void World::cancelSpellCast(Entity& caster, uint8_t reason, uint32_t nowMs) {
    UnitSpellState& st = spellState(caster);
    const uint32_t spell = st.castSpell ? st.castSpell : st.channelSpell;
    if (!spell) return;
    if (caster.self && st.castSpell) { itemToConsume_ = 0; itemChargeAt_ = -1; }   // (batch M: an item's cast interrupted - the item stays)
    st.castSpell = 0;
    if (st.channelSpell) {
        // the channel's auras on the target go with it
        if (Entity* t = entity(st.channelTarget)) removeSpellAura(*t, st.channelSpell, caster.guid);
        // Eyes of the Beast channels on the caster but its aura sits on the pet (implicit
        // target), so cancelling the channel left the pet possessed and steered while the
        // hunter was free to cast again; the pet's aura goes with the channel too
        if (const SpellInfo* ch = data_ ? data_->spellInfo(st.channelSpell) : nullptr)
            for (int k = 0; k < 3; ++k)
                if (ch->effect[k] == E_APPLY_AURA && ch->aura[k] == 128)
                    if (Entity* pet = petOf(caster)) removeSpellAura(*pet, st.channelSpell, caster.guid);
        removeSpellAura(caster, st.channelSpell, caster.guid);
        st.areas.erase(std::remove_if(st.areas.begin(), st.areas.end(), [&](const UnitSpellState::Area& a) { return a.spell == st.channelSpell; }),
                       st.areas.end());
        st.channelSpell = 0;
    }
    emit(SimEvent::CastFailed, caster.guid, 0, spell, 0, 0, reason);
    (void)nowMs;
}

// Unit::SpellDamageBonusTaken's flat part: SPELL_AURA_MOD_DAMAGE_TAKEN of the school, scaled by the spell's coefficient; a reduction is at most half the damage
float World::takenFlatBonus(const Entity& t, uint8_t school, float coef, float dmg) const {
    const UnitSpellState* ts = spellStateIf(t);
    if (!ts || coef <= 0.0f) return 0.0f;
    float flat = (float)ts->dmgTakenFlat[std::min<uint8_t>(school, 6)] * coef;
    if (flat < 0 && -flat > dmg / 2) flat = -dmg / 2;
    return flat;
}

// vMaNGOS IsAreaOfEffectSpell: any effect's implicit target is an area target
static bool isAreaSpell(const SpellInfo& s) {
    static const uint8_t kArea[] = {7, 8, 15, 16, 20, 24, 28, 30, 31, 33, 34, 37, 52, 56, 61};
    for (int i = 0; i < 3; ++i)
        for (uint32_t t : {s.targetA[i], s.targetB[i]})
            for (uint8_t a : kArea) if (t == a) return true;
    return false;
}

// vMaNGOS SpellCaster::GetLevelForTarget: a world boss (rank 3) counts as three levels above
// whoever it is fighting, in both directions (WorldBossLevelDiff, default 3); everyone else
// counts at their own level. Spell hit, innate resistance and the vulnerability skill all
// read levels through this, never the boss's template level.
static int levelForTarget(const Entity& e, const Entity& opponent) {
    if (e.objType == 3 && e.rank == 3)
        return std::max(1, std::min(255, (int)opponent.level + 3));
    return (int)e.level;
}

// F5: vMaNGOS SpellCaster::MagicSpellHitChance - 96 % - the level difference, past +2 7 (players) / 11
// (creatures) a level, at least 22 %; spell hit; binary spells (slows, roots, stuns, fears, interrupts ...)
// are also resisted by the target's resistance. Shared by the cast roll and persistent-area ticks
// (Aura::PeriodicTick rolls SpellHitResult per tick and target for SPELL_EFFECT_PERSISTENT_AREA_AURA).
// The level difference is level-for-target on both sides: a rank-3 boss is opponent + 3, so a
// level-60 caster lands 83 % on it (94 - 11) and its own spells land at the 99 % cap.
// MagicSpellHitResult's outright lands are folded in here (ALWAYS_HIT is in the chance function
// itself; IGNORE_RESISTANCES and CREATURE_STATIC_FLAG_NO_SPELL_DEFENSE are in the result roll):
// the heartbeat re-roll reads the bare chance, as vMaNGOS's CalculateHeartBeat does, so it
// passes heartbeat=true to skip the result-only gates.
float World::magicSpellHitChance(Entity& caster, const SpellInfo& s, const Entity& t, bool heartbeat) {
    if (s.attrEx3 & 0x40000u) return 100.0f;   // SPELL_ATTR_EX3_ALWAYS_HIT
    if (!heartbeat && (s.attrEx4 & 0x1u)) return 100.0f;   // SPELL_ATTR_EX4_IGNORE_RESISTANCES: cannot be resisted
    if (!heartbeat && t.objType == 3 && data_ && (data_->staticFlags1(t.entry) & 0x8000u))
        return 100.0f;   // CREATURE_STATIC_FLAG_NO_SPELL_DEFENSE: cannot resist spells
    UnitSpellState& st = spellState(caster);
    const int ld = levelForTarget(t, caster) - levelForTarget(caster, t);
    const int lchance = engineChar(t) ? 7 : 11;
    float hit = ld < 3 ? 96.0f - ld : 94.0f - (ld - 2) * lchance;
    if (hit < 22.0f) hit = 22.0f;
    hit = applySpellMod(caster, s, 16, hit);   // SPELLMOD_RESIST_MISS_CHANCE
    hit += st.spellHit;
    hit += auraTypeSum(t, 186, 1 << std::min<uint32_t>(s.school, 6));   // MOD_ATTACKER_SPELL_HIT_CHANCE
    if (const UnitSpellState* ts = spellStateIf(t))
        for (int i = 0; i < ts->auraCount; ++i)
            for (int j = 0; j < 3; ++j) {
                if (!(ts->auras[i].effMask & (1 << j))) continue;
                // MOD_MECHANIC_RESISTANCE (Unyielding Faith: fear / charm, Surefooted: snare / root)
                if (s.mechanic && ts->auras[i].type[j] == 117 && ts->auras[i].misc[j] == (int32_t)s.mechanic)
                    hit -= (float)ts->auras[i].amount[j];
                // MOD_DEBUFF_RESISTANCE (parity audit F5): by the spell's dispel type
                if (ts->auras[i].type[j] == 178 && ts->auras[i].misc[j] == (int32_t)s.dispel)
                    hit -= (float)ts->auras[i].amount[j];
            }
    if (isAreaSpell(s)) hit -= auraTypeSum(t, 160);   // MOD_AOE_AVOIDANCE (Avoidance)
    // (MagicSpellHitChance: the binary resistance multiplies after every additive term)
    if (isBinarySpell(s)) hit *= 1.0f - spellResistChance(caster, t, (uint8_t)std::min<uint32_t>(s.school, 6), false);
    return std::max(1.0f, std::min(99.0f, hit));
}

void World::finishSpellCast(Entity& e, uint32_t nowMs) {
    UnitSpellState& st = spellState(e);
    const uint32_t spell = st.castSpell;
    st.castSpell = 0;
    const SpellInfo* s = data_ ? data_->spellInfo(spell) : nullptr;
    if (!s) return;
    // the target may have died or gone out of range while we cast
    Entity* t = st.castTarget ? entity(st.castTarget) : nullptr;
    const bool trade = isTradeSpell(*s);
    if (needsTarget(*s) && (!t || (!t->alive() && !trade))) {
        emit(SimEvent::CastFailed, e.guid, st.castTarget, spell, 0, 0, 101);
        return;
    }
    if (trade && st.castTarget && !t) { emit(SimEvent::CastFailed, e.guid, st.castTarget, spell, 0, 0, 10); return; }
    if (t && t != &e && d3(e, *t) > std::max(5.0f, data_->rangeMax(*s)) + 8.0f) {
        emit(SimEvent::CastFailed, e.guid, st.castTarget, spell, 0, 0, 89);
        return;
    }
    const int16_t savedT = curItemTarget_;
    const uint64_t savedG = curItemTargetGuid_;
    const uint32_t savedE = curItemTargetEntry_;
    curItemTarget_ = st.castItemTarget; curItemTargetGuid_ = st.castItemTargetGuid; curItemTargetEntry_ = st.castItemTargetEntry;
    st.castItemTarget = -1;
    if (trade && e.self) {   // (vMaNGOS Spell::cast -> CheckCast(false): what changed while casting, and the orange-attempt failure)
        if (const uint8_t why = tradeCastFinalCheck(e, *s, t, st.hasDest ? st.dest : nullptr)) {
            curItemTarget_ = savedT; curItemTargetGuid_ = savedG; curItemTargetEntry_ = savedE;
            itemToConsume_ = 0;
            emit(SimEvent::CastFailed, e.guid, st.castTarget, spell, 0, 0, why);
            return;
        }
    }
    executeSpell(e, *s, st.castTarget, st.hasDest ? st.dest : nullptr, nowMs, st.castItem, false);
    curItemTarget_ = savedT; curItemTargetGuid_ = savedG; curItemTargetEntry_ = savedE;
}

// Spell::CheckScriptTargeting: the given target when spell_script_target lists its entry (and state), else the nearest that
// fits, in the spell's range - each row's search narrowing the range for the next
Entity* World::scriptTargetOf(Entity& caster, const SpellInfo& s, int k, Entity* given) {
    auto it = data_->scriptTargets.find(s.id);
    if (it == data_->scriptTargets.end()) return given && given != &caster ? given : nullptr;
    float radius = std::max(5.0f, s.radiusIndex[k] ? data_->radius(s, k) : data_->rangeMax(s));   // (Spell::SetTargetMap's radius)
    if (!data_->spellIndexLoaded) radius = std::max(radius, 100.0f);   // (without the client's tables: no guess that is too small)
    Entity* best = nullptr;
    for (const WorldData::ScriptTarget& r : it->second) {
        if (r.type == 0) {   // a gameobject
            for (Entity& o : goPool_) {
                if (!o.used || o.entry != r.entry) continue;
                const float d = std::hypot(o.x - caster.x, o.y - caster.y);
                if (d <= radius && (!r.condition || conditionMet(r.condition, &o, &caster))) { best = &o; radius = d; }
            }
            continue;
        }
        auto fits = [&](const Entity& o) {
            if (r.type == 3) return o.self || o.bot ? o.alive() : false;
            if (o.objType != 3 || o.entry != r.entry) return false;
            return r.type == 2 ? !o.alive() : o.alive();
        };
        if (given && fits(*given) && std::hypot(given->x - caster.x, given->y - caster.y) <= radius) return given;
        for (Entity& o : pool_) {
            if (!o.used || &o == &caster || !fits(o)) continue;
            const float d = std::hypot(o.x - caster.x, o.y - caster.y);
            if (d <= radius && (!r.condition || conditionMet(r.condition, &o, &caster))) { best = &o; radius = d; }
        }
    }
    return best;
}

void World::executeSpell(Entity& caster, const SpellInfo& s, uint64_t targetGuid, const float* dest, uint32_t nowMs,
                         uint32_t castItem, bool triggered) {
    UnitSpellState& st = spellState(caster);
    struct MainScope { uint64_t& r; uint64_t saved; MainScope(uint64_t& x, uint64_t v) : r(x), saved(x) { r = v; } ~MainScope() { r = saved; } } mainScope(curMainTarget_, targetGuid);
    // parity audit F9: this cast's triggeredByAuraSpell for DR grouping; cleared for nested casts
    struct DrScope { World& w; bool saved; int savedDepth; bool savedReflected;
        DrScope(World& w_) : w(w_), saved(w_.curDrTriggeredByAura_), savedDepth(w_.drAuraTriggerDepth_),
                             savedReflected(w_.curReflected_) {
            w.curDrTriggeredByAura_ = savedDepth > 0; w.drAuraTriggerDepth_ = 0; w.curReflected_ = false; }
        ~DrScope() { w.curDrTriggeredByAura_ = saved; w.drAuraTriggerDepth_ = savedDepth; w.curReflected_ = savedReflected; } } drScope(*this);
    // costs: power, reagents, combo points (taken now; the effects read the points first)
    uint8_t combo = 0;
    if (usesComboPoints(s) && st.comboTarget == targetGuid) combo = st.comboPoints;
    struct ComboScope { uint8_t& ref; uint8_t saved; ComboScope(uint8_t& r, uint8_t v) : ref(r), saved(r) { ref = v; } ~ComboScope() { ref = saved; } } comboScope(curCombo_, combo);
    if (!triggered && !(s.attributes & ATTR_PASSIVE)) {   // Spell::_handle_immediate_phase / cast end: ACTION_CANCELS_LATE (0x10000), and ATTACKING (0x1000) for a harmful spell
        const uint32_t late = 0x10000u | (isPositiveSpell(s) ? 0u : 0x1000u);
        UnitSpellState& cst = spellState(caster);
        for (int i = cst.auraCount - 1; i >= 0; --i) {
            if (cst.auras[i].passive || cst.auras[i].spell == s.id) continue;
            const SpellInfo* as = data_->spellInfo(cst.auras[i].spell);
            if (!as || !(as->auraInterruptFlags & late)) continue;
            if (as->dispel == 6 && (s.attrEx2 & 0x4000u)) continue;
            if (as->dispel == 5 && ((s.attrEx & 0x20u) || s.icon == 250 || s.icon == 103 || s.icon == 252)) continue;
            removeEngineAura(caster, i, false, nowMs);
        }
    }
    uint32_t finalThrown = 0;
    auto finishThrown = [&] {
        if (!finalThrown || playerProfile().equipment[17] != finalThrown ||
            playerProfile().equipCount[17] != 1) return;
        if (destroyItem(true, 17, 1)) {
            stopAutoRepeat(caster);
            emit(SimEvent::ItemConsumed, caster.guid, finalThrown, 0, 1, 0, 1);
        }
    };
    struct FinalThrownScope {
        decltype(finishThrown)& finish;
        ~FinalThrownScope() { finish(); }
    } finalThrownScope{finishThrown};
    if (!triggered) {
        uint32_t cost = castItem ? 0 : s.manaCost + s.manaCostPerLevel * caster.level;   // (TakePower: cast-item spells are free)
        if (s.manaCostPct) cost += st.baseMana * s.manaCostPct / 100;
        cost = (uint32_t)std::max(0.0f, applySpellMod(caster, s, 14, (float)cost, true));   // (uses up Clearcasting)
        if (s.powerType == (uint32_t)-2) {
            caster.hp = std::max<int32_t>(1, caster.hp - (int32_t)cost);
        } else if (cost && s.powerType == caster.powerType) {
            caster.power -= caster.powerType == 1 ? (int32_t)(cost / 10) : (int32_t)cost;
            if (caster.power < 0) caster.power = 0;
            if (caster.powerType == 0) st.lastManaSpendMs = nowMs;
            emit(SimEvent::PowerChanged, caster.guid, 0, 0, caster.power);
        }
        if (caster.self && !freeReagents(caster, s))
            for (int r = 0; r < 8; ++r)
                if (s.reagent[r] && s.reagentCount[r]) {
                    // TakeReagents with the cast item as its own reagent: the reagent removal normally takes
                    // the full count (the cast item is cleared, so TakeCastItem does not also spend it) - except
                    // an expendable item on its last charge with a count of 1, where the charge spend below is
                    // that one unit and the reagent removal must not take a second. (Count above 1 there takes
                    // count + 1 in all: CheckItems requires the extra, the spend is the +1.)
                    uint32_t need = s.reagentCount[r];
                    if (castItem && s.reagent[r] == castItem && itemToConsume_ == castItem && need == 1 &&
                        itemTemplateCharges(castItem) < 0) {
                        const CharacterProfile& pr = profiles_[0];
                        const int16_t stored = itemChargeAt_ >= 100 ? pr.equipCharges[(size_t)std::min(18, itemChargeAt_ - 100)]
                                               : itemChargeAt_ >= 0 && itemChargeAt_ < pr.bagCount ? pr.bag[itemChargeAt_].spellCharges
                                                                                                    : (int16_t)INT16_MIN;
                        if (itemChargesLeft(castItem, stored) <= 1) need = 0;
                    }
                    if (need) removePlayerItems(s.reagent[r], need);
                }
        if (caster.self && (s.attributes & ATTR_RANGED) && !ammoExempt(s.id) && !isAutoRepeat(s)) {
            const ItemTemplate* weapon = data_->item(playerProfile().equipment[17]);
            if (weapon && weapon->inventoryType == 25 && weapon->maxStack > 1 &&
                playerProfile().equipCount[17] == 1) finalThrown = weapon->entry;
        }
        shotAmmoDps_ = (s.attributes & ATTR_RANGED) && !ammoExempt(s.id) && !isAutoRepeat(s) ? takeAmmo(caster) : 0.0f;   // (batch K: the round fired)
        // cooldowns
        bool selfAura = false;   // ("on event" held only for an aura on the caster; a summon's or object's event starts it at once here)
        for (int k = 0; k < 3; ++k) selfAura = selfAura || (s.effect[k] == E_APPLY_AURA && s.targetA[k] == T_SELF);
        startSpellCooldown(caster, s, castItem, nowMs, (s.attributes & 0x02000000u) != 0 && selfAura);
        if (castItem && caster.self && itemToConsume_ == castItem) {   // (batch M / I5: spend the charge at cast finish)
            if (itemChargeAt_ >= 0) spendItemCharge(itemChargeAt_, castItem);
            else removePlayerItems(castItem, 1);
            itemToConsume_ = 0; itemChargeAt_ = -1;
        }
        if (castItem && caster.self) emit(SimEvent::ItemGained, caster.guid, castItem, 0, 0, 0, 0xFF);   // (an item was used up)
    }
    if (combo && (s.attrEx & ATTREX_REQ_COMBO_POINTS)) {
        st.comboPoints = 0; st.comboTarget = 0;
        for (int ai = st.auraCount - 1; ai >= 0; --ai)   // Player::ClearComboPoints: RemoveSpellsCausingAura(RETAIN_COMBO_POINTS)
            for (int ak = 0; ak < 3; ++ak)
                if ((st.auras[ai].effMask & (1 << ak)) && st.auras[ai].type[ak] == 148) { removeEngineAura(caster, ai, false, nowMs); ak = 3; }
    }
    Entity* target = targetGuid ? entity(targetGuid) : nullptr;
    // vMaNGOS Spell::IsNeedSendToClient (#382): a spell the server set off itself with nothing to show (Defensive State
    // 5302 after a dodge, parry or block, Lightning Shield's damage ...) is never told to the client. One with a
    // visual is, marked as triggered (flags 1): the player did not cast it by hand.
    if (!triggered || s.visual || s.speed > 0 || isChanneled(s))
        emit(SimEvent::CastFinished, caster.guid, targetGuid, s.id, 0, (uint8_t)s.school, triggered && caster.self ? 1 : 0);
    // Spell::cast: the proc event of a cast's end (PROC_EX_CAST_END - Elemental Focus), whatever the cast then does to its target
    const bool trapEffect = s.family == 9 && (s.familyFlags & 0x1Cull);
    uint32_t procAtk = 0, procVic = 0;
    spellProcFlags(s, vmPositiveSpell(data_, s) && !isTradeSpell(s), procAtk, procVic);
    if ((!triggered || trapEffect) && procAtk) procEvent(caster, target ? target : &caster, procAtk, 0x80000u | 0x1u, &s, 1, nowMs);
    // channel
    if (isChanneled(s) && !triggered && s.id != 698) {   // (Ritual of Summoning: no ritual to channel, it marks / recalls at once)
        const int32_t dur = data_->durationMs(s, caster.level);
        st.channelSpell = s.id;
        st.delayCount = 0;
        st.channelEndMs = nowMs + (uint32_t)std::max(1000, dur > 0 ? dur : 5000);
        st.channelTarget = targetGuid;
        emit(SimEvent::CastStarted, caster.guid, targetGuid, s.id, (int32_t)(st.channelEndMs - nowMs), (uint8_t)s.school, 1);   // flags 1: channel
    }
    // hit / crit against each target (harmful spells: the spell hit table). Parity audit F5: vMaNGOS rolls
    // MagicSpellHitResult and the crit roll per target (Spell::DoSpellHitOnUnit), so an AoE / cone / chain
    // spell can be resisted by one victim and crit another; before, only the main target rolled and every
    // other target always took the hit and never crit.
    const bool harmful = !isPositiveSpell(s) && !isTradeSpell(s);
    const bool harmfulMagic = harmful && !isWeaponStrike(s) && s.dmgClass != 2 && s.dmgClass != 3 &&
                              !(s.attrEx3 & 0x40000) && !forceHit_;
    auto spellHitChanceFor = [&](const Entity& t) { return magicSpellHitChance(caster, s, t); };
    // F5: spell reflect is rolled per target, before the hit roll (SpellCaster::SpellHitResult, called from
    // Spell::AddUnitTarget for every victim - an AoE / cone / chain victim with a ward reflects too, not only
    // the main target). IsReflectableSpell: magic class, not an ability, no NO_REFLECTION (attrEx 0x80),
    // no NO_IMMUNITIES, not passive, not positive. Chance: REFLECT_SPELLS (28, reflect trinkets) plus
    // REFLECT_SPELLS_SCHOOL (74, Fire / Frost Ward - the amount is the chance, only the Frost Warding
    // talent gives it any; SPELLMOD_RESIST_MISS_CHANCE on the ward spell raises it).
    const bool reflectable = harmful && s.dmgClass == 1 && !(s.attributes & ATTR_ABILITY) &&
                             !(s.attrEx & 0x80u) && !(s.attributes & 0x20000000u) &&
                             !(s.attributes & ATTR_PASSIVE) && !forceHit_ && !reflecting_;
    auto reflectChanceOf = [&](const Entity& t) {
        float chance = 0;
        if (const UnitSpellState* ts = spellStateIf(t))
            for (int i = 0; i < ts->auraCount; ++i)
                for (int j = 0; j < 3; ++j) {
                    if (!(ts->auras[i].effMask & (1 << j))) continue;
                    if (ts->auras[i].type[j] == 28) chance += (float)ts->auras[i].amount[j];
                    else if (ts->auras[i].type[j] == 74 && (ts->auras[i].misc[j] & (1 << std::min<uint32_t>(s.school, 6)))) {
                        float c = (float)ts->auras[i].amount[j];
                        if (const SpellInfo* as = data_->spellInfo(ts->auras[i].spell)) c = applySpellMod(t, *as, 16, c);
                        chance += c;
                    }
                }
        return chance;
    };
    // Resolve one victim once: 1 landed on the victim, -1 resisted/deflected, 2 reflected - that
    // victim's share only lands on the caster (Spell::DoAllEffectOnTarget DoSpellHitOnUnit(m_casterUnit);
    // recasting the whole spell from the reflector would re-centre an AoE / re-chain a chain spell
    // through the caster's party). A reflected share can itself be deflected by the caster's reflect
    // chance (reflectResult REFLECT -> PARRY) or resisted by the caster.
    std::unordered_map<uint64_t, int8_t> targetRoll;   // F5: per-target outcome, decided once across effects
    auto resolveTarget = [&](Entity& t) -> int8_t {
        auto it = targetRoll.find(t.guid);
        if (it != targetRoll.end()) return it->second;
        int8_t state = 1;
        const float reflectChance = reflectable && &t != &caster && t.alive() ? reflectChanceOf(t) : 0.0f;
        if (reflectChance > 0 && frand(rng_) * 100.0f < reflectChance) {
            emit(SimEvent::Damage, caster.guid, t.guid, s.id, 0, (uint8_t)s.school, 0x80);   // reflected
            const float deflect = reflectChanceOf(caster);
            if (deflect > 0 && frand(rng_) * 100.0f < deflect) state = -1;
            else if (harmfulMagic && caster.alive() && frand(rng_) * 100.0f >= spellHitChanceFor(caster)) {
                emit(SimEvent::Damage, caster.guid, caster.guid, s.id, 0, (uint8_t)s.school, 0x40);   // resisted by the caster
                state = -1;
            } else state = 2;
        } else if (harmfulMagic && &t != &caster && t.alive() && frand(rng_) * 100.0f >= spellHitChanceFor(t)) {
            emit(SimEvent::Damage, caster.guid, t.guid, s.id, 0, (uint8_t)s.school, 0x40);   // flags 0x40: resisted
            if (t.objType == 3) addThreat(t, caster.guid, 1);
            state = -1;
        }
        targetRoll[t.guid] = state;
        return state;
    };
    // F5: the main target reflecting / resisting does not abort the cast - the other victims of an
    // AoE / cone / chain spell still roll their own (Spell::AddUnitTarget per victim).
    const int8_t mainState = target ? resolveTarget(*target) : 1;
    const bool missed = mainState < 0;
    if (data_ && target && !missed && !(triggered && caster.objType == 3)) {   // Spell::HandleThreatSpells: the spell_threat flat part, on the hit target
        auto th = data_->spellThreat.find(s.id);
        if (th != data_->spellThreat.end() && th->second.first > 0 && caster.alive()) {
            float flat = th->second.first;
            if (UnitSpellState* cs = spellStateIfMutable(caster)) flat *= cs->threatSchool[std::min<uint32_t>(s.school, 6)];
            if (const SpellInfo* si = &s; caster.self || caster.bot) flat = applySpellMod(caster, *si, 2, flat);
            if (harmful) { if (target->objType == 3 && target->alive()) addThreat(*target, caster.guid, std::max(1, (int32_t)flat)); }
            else threatAssist(caster, *target, th->second.first, &s);   // shared over what is already fighting the target
        }
    }
    // SpellEntry::CanCrit (parity audit F5: the cant-crit flag is in AttributesEx2, not Attributes - the old
    // check read SPELL_ATTR_NO_IMMUNITIES - and only a spell with a damage / heal effect can crit)
    // F5: potions and healthstones crit at a flat 10 % (Unit::GetSpellCritChance: SPELLFAMILY_POTION,
    // or warlock family with CF_WARLOCK_HEALTHSTONE), whatever the caster's spell crit - and even though
    // their damage class is none, which otherwise cannot crit.
    const bool potionCrit = s.family == 13 || (s.family == 5 && (s.familyFlags & 0x10000ull));
    bool canCritSpell = !(s.attrEx2 & 0x20000000u) && (s.dmgClass == 1 || potionCrit);
    if (canCritSpell) {
        canCritSpell = false;
        for (int k = 0; k < 3; ++k)
            switch (s.effect[k]) { case 2: case 9: case 10: case 17: case 31: case 58: case 62: case 121: case 136: canCritSpell = true; break; default: break; }
    }
    auto spellCritChanceFor = [&](const Entity& t) {
        float chance = applySpellMod(caster, s, 7, potionCrit ? 10.0f : spellCritChance(caster, s.school));   // SPELLMOD_CRITICAL_CHANCE
        if (!potionCrit) chance += auraTypeSum(t, 179, 1 << std::min<uint32_t>(s.school, 6));   // MOD_ATTACKER_SPELL_CRIT_CHANCE (Winter's Chill)
        if (!potionCrit) if (const UnitSpellState* cs = spellStateIf(caster)) {   // Shatter (class script 849 / 910 .. 913): a frozen target
            bool frozen = false;
            if (const UnitSpellState* ts = spellStateIf(t))
                for (int i = 0; i < ts->auraCount && !frozen; ++i)
                    for (int j = 0; j < 3 && !frozen; ++j)
                        if ((ts->auras[i].effMask & (1 << j)) && (ts->auras[i].type[j] == A_ROOT || ts->auras[i].type[j] == A_STUN))
                            if (const SpellInfo* fs = data_->spellInfo(ts->auras[i].spell)) frozen = fs->school == 4;
            if (frozen)
                for (int i = 0; i < cs->auraCount; ++i)
                    for (int j = 0; j < 3; ++j)
                        if ((cs->auras[i].effMask & (1 << j)) && cs->auras[i].type[j] == 112) {
                            const SpellInfo* ts2 = data_->spellInfo(cs->auras[i].spell);
                            if (!ts2 || ts2->family != s.family) continue;   // (the talent's own family only)
                            const int32_t m = cs->auras[i].misc[j];
                            chance += m == 849 ? 10.0f : m == 910 ? 20.0f : m == 911 ? 30.0f : m == 912 ? 40.0f : m == 913 ? 50.0f : 0.0f;
                        }
        }
        return chance;
    };
    bool crit = false;
    if (canCritSpell && target) crit = frand(rng_) * 100.0f < spellCritChanceFor(*target);
    else if (canCritSpell) crit = frand(rng_) * 100.0f < applySpellMod(caster, s, 7, potionCrit ? 10.0f : spellCritChance(caster, s.school));
    std::unordered_map<uint64_t, bool> targetCrit;     // F5: per-target crit roll for everyone but the main target
    std::vector<uint64_t> hitTargets;   // (step 6: EventAI's spell hit events, once per unit)
    std::vector<Entity*> procTargets;   // every unit an effect was applied to (the proc events)
    float scriptDest[3] = {0, 0, 0};
    for (int k = 0; k < 3; ++k) {
        if (!s.effect[k]) continue;
        // the targets of this effect
        std::vector<Entity*> targets;
        const uint32_t ta = s.targetA[k], tb = s.targetB[k];
        const float rad = applySpellMod(caster, s, 6, data_->radius(s, k));   // SPELLMOD_RADIUS
        auto enemiesAround = [&](float cx, float cy, float r) {   // (any caster: a creature's enemies are the party)
            for (Entity& o : pool_)
                if (isEnemyOf(caster, o) && d2(cx, cy, o.x, o.y) <= r + o.boundingRadius) targets.push_back(&o);
        };
        auto partyAround = [&](float cx, float cy, float r, int group = -1) {   // batch H: group >= 0 - that raid subgroup only
            if (caster.objType == 3 && !caster.petOwner) {   // a creature's friends (a totem's: the party)
                for (Entity& o : pool_)
                    if (isFriendOf(caster, o) && d2(cx, cy, o.x, o.y) <= r) targets.push_back(&o);
                return;
            }
            auto inGroup = [&](const Entity& o) { return group < 0 || subgroupOf(o) == group; };
            if (player_ && player_->alive() && d2(cx, cy, player_->x, player_->y) <= r && inGroup(*player_)) targets.push_back(player_);
            for (Entity* b : bots_)
                if (b && b->alive() && d2(cx, cy, b->x, b->y) <= r && inGroup(*b)) targets.push_back(b);
            for (uint64_t pg : petOf_)   // (pets are in the party for party spells)
                if (Entity* pe = pg ? entity(pg) : nullptr) if (pe->alive() && d2(cx, cy, pe->x, pe->y) <= r && inGroup(*pe)) targets.push_back(pe);
        };
        if (s.effect[k] == 69) {   // Distract: the idle creatures around the point (or the target)
            const float cx = dest ? dest[0] : target ? target->x : caster.x, cy = dest ? dest[1] : target ? target->y : caster.y;
            enemiesAround(cx, cy, std::max(rad, 5.0f));
            if (target && std::find(targets.begin(), targets.end(), target) == targets.end() && !dest) targets.push_back(target);
        } else if (ta == 18 && (s.effect[k] == 76 || s.effect[k] == 41 || s.effect[k] == 27 || s.effect[k] == 28 || s.effect[k] == 50 || s.effect[k] == 112)) {
            targets.push_back(&caster);   // a summon at the destination (Magmadar's Lava Bomb object): one, not one per party member
        } else if (ta == 18) {   // TARGET_DEST_AREA_ENEMY (bundle pack: Geddon's Inferno pulse 19698, Flamestrike): the area at the destination, or around the caster when cast on himself
            const float cx = dest ? dest[0] : caster.x, cy = dest ? dest[1] : caster.y;
            if (harmful) enemiesAround(cx, cy, rad > 0 ? rad : 10.0f);
            else partyAround(cx, cy, rad > 0 ? rad : 10.0f);
        } else if (ta == T_SELF && (tb == T_ALL_ENEMY_IN_AREA || tb == T_ALL_ENEMY_IN_AREA_INSTANT)) enemiesAround(caster.x, caster.y, rad);
        else if (ta == T_CASTER_COORDS || ta == T_ALL_ENEMY_IN_AREA_INSTANT || ta == T_ALL_ENEMY_IN_AREA ||
                 ta == T_ALL_ENEMY_IN_AREA_CHANNELED || ta == T_AREA_INSTANT || ta == T_AREA_CUSTOM) {
            float cx = caster.x, cy = caster.y;
            if (dest && ta != T_CASTER_COORDS) { cx = dest[0]; cy = dest[1]; }
            else if (ta == T_CASTER_COORDS && dest && (tb == T_ALL_ENEMY_IN_AREA || tb == T_ALL_ENEMY_IN_AREA_INSTANT)) { cx = dest[0]; cy = dest[1]; }
            if (tb == T_ALL_PARTY_AROUND_CASTER || tb == T_ALL_FRIENDLY_AROUND_CASTER) partyAround(cx, cy, rad);
            else enemiesAround(cx, cy, rad);
        } else if (ta == T_CURRENT_ENEMY_COORDS) {
            if (target) enemiesAround(target->x, target->y, rad);
        } else if (ta == T_IN_FRONT || ta == T_LARGE_FRONT_CONE || ta == T_NARROW_FRONT_CONE) {
            const float half = ta == T_NARROW_FRONT_CONE ? 0.5f : 1.0f;   // radians either side
            for (Entity& o : pool_) {
                if (!isEnemyOf(caster, o)) continue;
                if (d2(caster.x, caster.y, o.x, o.y) > (rad > 0 ? rad : 5.0f) + o.boundingRadius) continue;
                float a = std::atan2(o.y - caster.y, o.x - caster.x) - caster.o;
                while (a > 3.14159f) a -= 6.28318f;
                while (a < -3.14159f) a += 6.28318f;
                if (std::fabs(a) <= half) targets.push_back(&o);
            }
        } else if (ta == T_ALL_PARTY_AROUND_CASTER || ta == T_ALL_PARTY || ta == T_ALL_PARTY_AROUND_CASTER_2 || ta == T_AREA_PARTY ||
                   ta == T_ALL_RAID_AROUND_CASTER || ta == T_AREA_PARTY_AND_CLASS || ta == T_ALL_FRIENDLY_AROUND_CASTER ||
                   ta == T_ALL_FRIENDLY_IN_AREA) {
            // batch H: party spells reach the caster's raid subgroup (T_AREA_PARTY: the target's - Prayer of Fortitude ...)
            const bool raidWide = ta == T_ALL_RAID_AROUND_CASTER || ta == T_ALL_FRIENDLY_AROUND_CASTER || ta == T_ALL_FRIENDLY_IN_AREA;
            const Entity& centre = ta == T_AREA_PARTY && target ? *target : caster;
            partyAround(centre.x, centre.y, rad > 0 ? rad : 30.0f, raidWide ? -1 : subgroupOf(centre));
        } else if (ta == T_SELF || ta == 0) {
            // remainders 19: an object's spell (goober/spellcaster/trap) is cast by the object
            // on its user - a self-target effect lands on that user, not on the object, or a
            // portal/Lightwell would heal and teleport itself
            if (caster.objType == 5 && target && target != &caster) targets.push_back(target);
            else targets.push_back(&caster);
        } else if (ta == T_CHAIN_HEAL || ta == T_CHAIN_DAMAGE || ta == T_DUELVSPLAYER || ta == T_SINGLE_FRIEND ||
                   ta == T_SINGLE_FRIEND_2 || ta == T_SINGLE_PARTY) {
            if (target) targets.push_back(target);
            // chains (Chain Lightning, Chain Heal, Multi-Shot): jumps to the nearest others within 10 yd
            const uint32_t jumps = (uint32_t)std::max(0.0f, applySpellMod(caster, s, 17, (float)s.chainTarget[k]));   // SPELLMOD_JUMP_TARGETS
            if (target && jumps > 1) {
                Entity* last = target;
                for (uint32_t j = 1; j < jumps; ++j) {
                    Entity* best = nullptr;
                    float bd = 12.0f;
                    auto consider = [&](Entity& o) {
                        if (std::find(targets.begin(), targets.end(), &o) != targets.end()) return;
                        const bool ok = harmful ? isEnemyOf(caster, o) : isFriendOf(caster, o);
                        if (!ok || !o.alive()) return;
                        const float dd = d2(last->x, last->y, o.x, o.y);
                        if (dd < bd) { bd = dd; best = &o; }
                    };
                    for (Entity& o : pool_) if (o.used) consider(o);
                    if (!best) break;
                    targets.push_back(best);
                    last = best;
                }
            }
        } else if (ta == 38 || ta == 40 || ta == 46) {   // *_SCRIPT_NEAR_CASTER (Spell::CheckScriptTargeting): the given target
            // when spell_script_target lists it, else the nearest that fits within the spell's range
            if (Entity* st_ = scriptTargetOf(caster, s, k, target)) {
                targets.push_back(st_);
                if (ta == 46 && !dest) { scriptDest[0] = st_->x; scriptDest[1] = st_->y; scriptDest[2] = st_->z; dest = scriptDest; }
            }
        } else if (ta == 17 && s.effect[k] == 2 && rad > 0 && data_->spellTargets.count(s.id)) {   // TARGET_LOCATION_DATABASE (Cannon Fire 17278): the area at its spell_target_position
            const SpellTarget& stp = data_->spellTargets.at(s.id);
            if (stp.map == inst_.map || !inst_.map) enemiesAround(stp.x, stp.y, rad);
        } else if (ta == T_PET) {   // parity pass: Mend Pet, Dismiss Pet, Health Funnel ...
            if (Entity* pet = petOf(caster)) targets.push_back(pet);
        } else {
            if (target) targets.push_back(target);
        }
        // spell_bwl_suppression_aura (22247, Blackwing Lair): OnCheckTarget excludes a stealthed
        // unit (HasStealthAura, SPELL_AURA_MOD_STEALTH) - the devices' vent never lands on one,
        // and a vent already on a unit that then stealths is simply not refreshed
        if (s.id == 22247)
            targets.erase(std::remove_if(targets.begin(), targets.end(),
                                         [&](const Entity* t) {
                                             const UnitSpellState* ts = t ? spellStateIf(*t) : nullptr;
                                             return ts && ts->stealthed;
                                         }),
                          targets.end());
        if (s.maxAffectedTargets && targets.size() > s.maxAffectedTargets) targets.resize(s.maxAffectedTargets);
        // persistent areas (Blizzard, Rain of Fire, Consecration, Hurricane): ticks around the point for the duration
        if (s.effect[k] == E_PERSISTENT_AREA) {
            UnitSpellState::Area a;
            a.spell = s.id;
            a.effect = k;
            a.x = dest ? dest[0] : (target && target != &caster ? target->x : caster.x);
            a.y = dest ? dest[1] : (target && target != &caster ? target->y : caster.y);
            a.z = dest ? dest[2] : caster.z;
            a.radius = rad > 0 ? rad : 8.0f;
            const int32_t dur = data_->durationMs(s, caster.level);
            a.endMs = nowMs + (uint32_t)std::max(1000, dur > 0 ? dur : 8000);
            a.period = s.amplitude[k] ? s.amplitude[k] : 1000;
            a.nextTick = nowMs + a.period;
            st.areas.push_back(a);
            continue;
        }
        const int32_t value = effectValue(caster, s, k, combo);
        // F5 chain jumps (Spell::InitializeDamageMultipliers / HandleEffects): only a chain effect
        // (targetA enemy / chain-heal with jump targets) decays, and only its BASE value - the
        // spell-power coefficient is full on every jump (the bonus is added after HandleEffects in
        // CalculateSpellDamage / EffectHeal; that is what makes Chain Heal scale). The base dice are
        // re-rolled per jump (CalculateDamage per target), and the multiplier advances only for a
        // jump that landed (or reflected and landed), with SPELLMOD_EFFECT_PAST_FIRST on the multiplier.
        const uint32_t jumpTargets = (uint32_t)std::max(0.0f, applySpellMod(caster, s, 17, (float)s.chainTarget[k]));
        const bool chainEffect = (ta == T_CHAIN_DAMAGE || ta == T_CHAIN_HEAL) && jumpTargets > 1;
        float chainFactor = 1.0f;
        for (size_t ti = 0; ti < targets.size(); ++ti) {
            Entity* t = targets[ti];
            const bool deadSummoner = t == &caster && (s.effect[k] == 28 || s.effect[k] == 41 || s.effect[k] == 42);   // (issue #49: Eject Sneed from the dead Shredder)
            if (!t || (!t->alive() && t->objType != 5 && s.effect[k] != E_RESURRECT && !isTradeSpell(s) && !deadSummoner)) continue;
            // F5: everyone rolls their own reflect/hit and crit, once per cast (crit as rolled against
            // the victim, even when the share reflects onto the caster)
            const int8_t state = t == &caster ? 1 : resolveTarget(*t);
            if (state < 0) continue;
            // Unit::IsEffectResist (Spell::DoSpellHitOnUnit): an effect whose own mechanic differs
            // from the spell's rolls MOD_MECHANIC_RESISTANCE for that mechanic on its own - the
            // spell-level roll (magic hit / melee outcome) only ever read the spell's mechanic.
            // A resisted effect simply does not land; the spell's other effects still do.
            if (s.effMechanic[k] && s.effMechanic[k] != s.mechanic) {
                Entity* resistT = state == 2 ? &caster : t;
                const float resist = mechanicResistOf(*resistT, s.effMechanic[k]);
                if (resist > 0 && frand(rng_) * 100.0f < resist) continue;
            }
            bool tCrit = crit && t == target;
            if (t != target && canCritSpell) {
                auto tc = targetCrit.find(t->guid);
                if (tc == targetCrit.end()) tc = targetCrit.emplace(t->guid, frand(rng_) * 100.0f < spellCritChanceFor(*t)).first;
                tCrit = tc->second;
            }
            Entity* effT = state == 2 ? &caster : t;   // reflected share lands on the caster only
            const int32_t jumpValue = chainEffect ? (int32_t)(effectValue(caster, s, k, combo) * chainFactor) : value;
            const bool savedReflected = curReflected_;
            curReflected_ = state == 2;   // parity audit F9: isReflected - no friendly exemption from diminishing returns
            applyEffect(caster, s, k, effT, dest, nowMs, tCrit, jumpValue);
            curReflected_ = savedReflected;
            if (chainEffect) chainFactor *= applySpellMod(caster, s, 20, s.dmgMultiplier[k]);   // SPELLMOD_EFFECT_PAST_FIRST
            if (std::find(procTargets.begin(), procTargets.end(), effT) == procTargets.end()) procTargets.push_back(effT);
            // parity audit N8: no self exclusion upstream (Spell::DoSpellHitOnUnit calls SpellHit /
            // SpellHitTarget for the caster-as-target too): a creature buffing/healing itself raises
            // HIT_BY_SPELL and SPELL_HIT_TARGET on itself
            if (std::find(hitTargets.begin(), hitTargets.end(), effT->guid) == hitTargets.end()) hitTargets.push_back(effT->guid);
        }
    }
    // Spell::DoAllEffectOnTarget: every target the spell hit gets its proc event (heals 0x4000 / 0x8000, helpful and harmful abilities
    // 0x400 / 0x1000 ..); a damage hit already fired its own (marked in procFired)
    if ((!triggered || trapEffect) && (procAtk || procVic)) {
        const bool critMain = crit;
        for (size_t ti = 0; ti < procTargets.size(); ++ti) {
            Entity* t = procTargets[ti];
            if (!t || !t->used) continue;
            bool fired = false;
            for (const auto& f : procFiredLog_) if (f.first == s.id && f.second == t->guid) { fired = true; break; }
            if (fired) continue;
            int32_t amt = 1;
            for (const auto& h : healLog_) if (h.first == t->guid && h.second > 0) amt = h.second;
            const uint32_t ex = (critMain && ti == 0) ? 0x2u : 0x1u;
            if (procAtk) procEvent(caster, t, procAtk, ex, &s, amt, nowMs);
            if (procVic && t != &caster && t->alive()) procEvent(*t, &caster, procVic, ex, &s, amt, nowMs);
        }
    }
    // Spell::HandleAddTargetTriggerAuras (at the finish of the cast, before the combo points go): the caster's ADD_TARGET_TRIGGER auras
    // (Frostbite, Improved Scorch, Shadow Weaving, Healing Way, Relentless Strikes ...) that are affected by this spell roll their
    // chance (its value now: a combo point scales it) once per unit the spell hit and cast their spell on it
    {
        struct TT { uint32_t aura; int k; };
        std::vector<TT> tts;
        if (const UnitSpellState* cs = spellStateIf(caster))
            for (int i = 0; i < cs->auraCount; ++i) {
                const EAura& a = cs->auras[i];
                const SpellInfo* as = data_->spellInfo(a.spell);
                if (!as) continue;
                for (int k = 0; k < 3; ++k)
                    if ((a.effMask & (1 << k)) && a.type[k] == 109 && as->triggerSpell[k] && as->family == s.family &&
                        (s.familyFlags & data_->affectMask(*as, k)))
                        tts.push_back({(uint32_t)i, k});
            }
        std::vector<std::pair<const SpellInfo*, std::pair<const SpellInfo*, uint64_t>>> casts;
        if (!tts.empty()) {
            const UnitSpellState* cs = spellStateIf(caster);
            for (const TT& tt : tts) {
                if (!cs || tt.aura >= (uint32_t)cs->auraCount) continue;
                const SpellInfo* as = data_->spellInfo(cs->auras[tt.aura].spell);
                const SpellInfo* trig = as ? data_->spellInfo(as->triggerSpell[tt.k]) : nullptr;
                if (!trig) continue;
                for (Entity* t : procTargets) {
                    if (!t || !t->used) continue;
                    if (!t->alive() && (t == &caster || trig->targetA[0] != 1)) continue;   // (a self cast still lands on a dead target: Relentless Strikes)
                    if ((s.attrEx4 & 0x2u) && t->guid != caster.target) continue;   // SPELL_ATTR_EX4_CLASS_TRIGGER_ONLY_ON_TARGET
                    const int32_t chance = effectValue(caster, *as, tt.k, combo);
                    if (chance > 0 && (int32_t)rng_.below(100) < chance) casts.push_back({trig, {as, t->guid}});
                }
            }
        }
        for (auto& c : casts) {
            if (!caster.alive()) break;
            ++procDepth_; ++drAuraTriggerDepth_;   // HandleAddTargetTriggerAuras passes the aura (F9)
            castSpell(caster, c.first->id, (uint64_t)c.second.second, nullptr, nowMs, true, 0);
            --drAuraTriggerDepth_; --procDepth_;
        }
    }
    // Remainders 18 (I5): a weapon ability with no weapon-damage effect (Sap, Kidney Shot, Disarm ...)
    // still procs the weapon, landed or not (CanTriggerWeaponProcs in DoSpellHitOnUnit); a weapon-damage
    // ability already procced in meleeHit, whatever its outcome.
    if (target && target != &caster && target->alive() && (caster.self || caster.bot) && !isWeaponStrike(s) &&
        ((s.equippedItemClass == 2 && s.rangeIndex == 2) || (s.customFlags & 0x2000u)))
        itemCombatProcs(caster, *target, nowMs);
    if (!missed) scriptAfterHit(caster, s, target, nowMs);   // (parity pass: Weakened Soul, Forbearance, Holy Nova's heal ...)
    if (!followers_.empty()) followerSpell(caster, s.id, nowMs);   // (Kalimdor audit: Shay's Bell, Spraggle's Canteen, the Horn)
    if (!missed && inst_.map && kdMap(inst_.map)) kdSpellLanded(caster, s, target, nowMs);   // (the Snufflenose Command, the Evolving Ectoplasm)
    if (inst_.map == 230 && caster.self && s.id == 27517 && !inst_.theldren) inst_.theldren = 1;   // (the Banner of Provocation: BeginTheldrenEvent)
    if (data_->hasCreatureAI)
        for (uint64_t g : hitTargets)
            if (Entity* t = entity(g); t && (t->objType == 3 || caster.objType == 3)) aiSpellHit(*t, caster, s, nowMs);
    // a spell at an enemy puts both in combat; an ability that is not "stop attack" starts the swing
    if (harmful && target && target != &caster && target->alive()) {
        if (target->objType == 3) {
            addThreat(*target, caster.guid, 1);
            if (!target->victim) { target->victim = caster.guid; target->target = caster.guid; target->aiState = 1; }
        }
        if ((s.attributes & ATTR_ABILITY) && isWeaponStrike(s) && !caster.victim) startAttack(caster, target->guid, nowMs);
    }
    if (caster.self) caster.lastDamageMs = std::max(caster.lastDamageMs, harmful ? nowMs : caster.lastDamageMs);
}

void World::applyEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, const float* dest, uint32_t nowMs, bool crit,
                        int32_t value) {
    // batch B: SEND_EVENT, QUEST_COMPLETE, spell_scripts; a spell-cast quest objective (the first effect that lands)
    if (data_ && dbSpellEffect(caster, s, k, t, nowMs)) return;
    if ((s.effect[k] == 33 || s.effect[k] == 99 || s.effect[k] == 53 || s.effect[k] == 54) && curItemTarget_ >= 0 &&
        itemTargetEffect(caster, s, k, nowMs)) return;   // batch C
    if ((s.effect[k] == 53 || s.effect[k] == 54) && caster.bot && curItemTarget_ < 0) { companionWeaponEnchant(caster, s, k); return; }   // batch D
    if (s.effect[k] == 101) { feedPetEffect(caster, nowMs); return; }   // batch E: FEED_PET
    if (!t) return;
    if (s.effect[k] == 100) {   // remainders 22 (F11): SPELL_EFFECT_INEBRIATE (EffectInebriate) - it did nothing
        if (t->self || t->bot) {   // a player (companions stand in); a creature never gets drunk
            CharacterProfile& pr = profileOfMutable(*t);
            const uint32_t add = (uint32_t)std::max<int32_t>(0, value) * 256u;
            pr.drunk = (uint16_t)std::min<uint32_t>(0xFFFFu, (uint32_t)pr.drunk + add);
            UnitSpellState& ts = spellState(*t);
            if (!ts.drunkSoberMs) ts.drunkSoberMs = nowMs + 10000;   // HandleSobering: -256 every 10 s
            if (t->self) drunkDirty_ = true;
        }
        return;
    }
    // pack2: npc_umi_yetiAI::SpellHit - Unsummon Yeti (17163) idles the yeti and despawns it 1 s
    // later. The yeti is the creature Release Umi's Yeti (17166) summons, whatever entry that is.
    if (s.id == 17163 && t->petOwner && data_) {
        if (const SpellInfo* rel = data_->spellInfo(17166))
            for (int j = 0; j < 3; ++j)
                if ((rel->effect[j] == 28 || rel->effect[j] == 41 || rel->effect[j] == 42) &&
                    rel->miscValue[j] > 0 && (uint32_t)rel->miscValue[j] == t->entry) {
                    t->petFollowGuid = 0; t->petCommand = 0; t->moving = false;
                    if (!t->despawnMs || t->despawnMs > nowMs + 1000) t->despawnMs = nowMs + 1000;
                }
    }
    if (s.id == 5246 && k != 0 && t->guid == curMainTarget_) return;   // WarriorIntimidatingShoutScript::OnCheckTarget: the AoE fear skips the main target (it has the stun)
    // Creature::IsImmuneToSpell / IsImmuneToSpellEffect: creature_template's mechanic_immune_mask (the effect's mechanic, else
    // the spell's) and school_immune_mask (a harmful spell of that school) - not for its own spells, nor SPELL_ATTR_NO_IMMUNITIES
    if (t->objType == 3 && t != &caster && !(s.attributes & 0x20000000u) && data_) {
        if (const CreatureAIInfo* ai = data_->creatureAIInfo(t->entry)) {
            const uint32_t mech = s.effMechanic[k] ? s.effMechanic[k] : s.mechanic;
            if ((mech && mech < 32 && (ai->mechanicImmune & (1u << (mech - 1)))) ||
                (s.school < 32 && (ai->schoolImmune & (1u << s.school)) && !isPositiveSpell(s))) {
                int first = 0;
                while (first < 2 && !s.effect[first]) ++first;
                if (k == first) emit(SimEvent::Damage, caster.guid, t->guid, s.id, 0, (uint8_t)s.school, 0x10);   // ("Immune")
                return;
            }
        }
    }
    if (data_ && unitMechanicImmune(*t, s)) {   // a harmful mechanic immunity against a helpful spell: Recently Bandaged, Weakened Soul, Forbearance
        int first = 0;
        while (first < 2 && !s.effect[first]) ++first;
        if (k == first) emit(SimEvent::Damage, caster.guid, t->guid, s.id, 0, (uint8_t)s.school, 0x10);
        if (s.effect[k] == E_APPLY_AURA) channelAuraBroken(caster.guid, s.id, nowMs);   // (HasValidUnitPresentInTargetList: no target left, it ends)
        return;
    }
    if (t != &caster && data_ && unitImmuneToSpellEffect(*t, s, k)) {   // an aura's immunity (Divine Shield, Ice Block, Freedom ...)
        int first = 0;
        while (first < 2 && !s.effect[first]) ++first;
        if (k == first) emit(SimEvent::Damage, caster.guid, t->guid, s.id, 0, (uint8_t)s.school, 0x10);
        return;
    }
    // remainders 12 (Q2): Spell::DoAllEffectOnTarget credits the caster's owner player (a pet's
    // cast counts for its owner) and, through the group, a companion's cast too - not only the
    // player's own casts. A pet target is excluded upstream; autorepeat/next-melee spells have
    // no quest objectives and questSpellCast's hook lookup already filters them out.
    if (!t->self && t->petKind != 1 && data_) {
        int first = 0;
        while (first < 2 && !s.effect[first]) ++first;
        if (k == first && !data_->questHooks.empty()) questSpellCast(caster, s.id, *t);
    }
    UnitSpellState& st = spellState(caster);
    const uint8_t school = (uint8_t)std::min<uint32_t>(s.school, 6);
    const float coef = s.id == 20424 ? 0.20f : data_->bonusCoefficient(s, k);   // (Seal of Command: CalculateCustomCoefficient)
    value = scriptEffectValue(caster, s, k, t, value);              // (parity pass: the original's spell scripts)
    if (scriptItemEffect(caster, s, k, t, nowMs)) return;            // (the item scripts: a chance, a random spell)
    if ((s.effect[k] == E_DUMMY || s.effect[k] == E_SCRIPT) && scriptEffect(caster, s, k, t, value, nowMs)) return;
    switch (s.effect[k]) {   // pets, demons, totems, guardians (offline_pets.cpp)
        case 28: case 41: case 42: case 55: case 56: case 74: case 87: case 88: case 89: case 90: case 97: case 102: case 109: case 112:
            if (summonEffect(caster, s, k, t, nowMs, value)) return;
            break;
        default: break;
    }
    switch (s.effect[k]) {
        case 7: {   // ENVIRONMENTAL_DAMAGE (Spell::EffectEnvironmentalDMG: a campfire's flames, a bonfire's heat) - fire, as the world's damage
            if (!t->alive() || value <= 0) break;
            if (t->self || t->bot) environmentalDamage(*t, 5, (uint32_t)value, nowMs);   // (Player::EnvironmentalDamage, DAMAGE_FIRE)
            else engineDamage(caster, *t, value, s.id, 2, nowMs, 0, false);
            break;
        }
        case 111: case 115: {   // DURABILITY_DAMAGE (points) / DURABILITY_DAMAGE_PCT (percent): a player's equipment (Spell::EffectDurabilityDamage)
            if (!t->self) break;
            const int32_t slot = s.miscValue[k];
            if (s.effect[k] == 111) {
                if (slot < 0) durabilityPointsLossAll(value, slot < -1);
                else if (slot < 23) durabilityPointLoss(slot, value);
            } else if (slot < 0) durabilityLossAll(value / 100.0, slot < -1);
            else if (slot < 23 && value > 0) durabilityLossSlot(slot, value / 100.0);
            break;
        }
        case E_SCHOOL_DAMAGE: {
            if (s.dmgClass == 2 || s.dmgClass == 3) {   // a melee / ranged ability's damage: the attack table (Bloodthirst, Execute ...)
                float d = (float)value;
                if (s.id == 24239 || s.id == 24274 || s.id == 24275)   // Hammer of Wrath (PaladinHammerOfWrathScript): the spell power bonus too, as a melee swing
                    d += st.dmgDone[school] * (coef > 0 ? coef : 0.0f);
                d = applySpellMod(caster, s, 0, d);
                if (s.id == 24239 || s.id == 24274 || s.id == 24275) d += takenFlatBonus(*t, school, coef, d);   // (SpellDamageBonusTaken)
                const int savedHand = procHand_;
                if (s.dmgClass == 3) procHand_ = 17;   // a ranged ability (Arcane Shot): the ranged weapon's skill, not the main hand's
                meleeHit(caster, *t, std::max(1, (int32_t)d), &s, school, nowMs);
                procHand_ = savedHand;
                break;
            }
            float d = (float)value + st.dmgDone[school] * (coef > 0 ? coef : 0.0f);   // F5: full coefficient on every chain jump
            d = applySpellMod(caster, s, 0, d);   // SPELLMOD_DAMAGE
            if (!(s.attrEx4 & 0x100)) d += takenFlatBonus(*t, school, coef, d);   // SpellDamageBonusTaken: the target's flat damage-taken auras, by the spell's coefficient (Improved Shadow Bolt ...)
            if (crit) d += applySpellMod(caster, s, 15, d * 0.5f);   // the crit bonus (Ice Shards ...)
            if (crit && t->creatureType) d *= 1.0f + auraTypeSum(caster, 169, 1 << (t->creatureType - 1)) / 100.0f;   // Slaying
            engineDamage(caster, *t, (int32_t)d, s.id, school, nowMs, crit ? 2 : 0, false);
            procEvent(caster, t, 0x10000, crit ? 0x2 : 0x1, &s, (int32_t)d, nowMs);   // SUCCESSFUL_NEGATIVE_SPELL_HIT
            if (t->alive()) procEvent(*t, &caster, 0x20000, crit ? 0x2 : 0x1, &s, (int32_t)d, nowMs);
            break;
        }
        case E_WEAPON_DAMAGE: case E_WEAPON_NOSCHOOL: case E_NORMALIZED_WEAPON: case E_WEAPON_PERCENT: {
            // a weapon strike (vMaNGOS Spell::EffectWeaponDmg): the spell's weapon effects make one strike, done by the
            // last of them - the flat bonuses add up, the percentages multiply - then the attack table with the skills
            int last = -1;
            for (int j = 0; j < 3; ++j)
                if (s.effect[j] == E_WEAPON_DAMAGE || s.effect[j] == E_WEAPON_NOSCHOOL || s.effect[j] == E_NORMALIZED_WEAPON ||
                    s.effect[j] == E_WEAPON_PERCENT)
                    last = j;
            if (k != last) break;
            float bonus = 0, pct = 1.0f;
            bool normalized = false;
            for (int j = 0; j < 3; ++j) {
                const int32_t v = j == k ? value : effectValue(caster, s, j, st.comboTarget == t->guid ? st.comboPoints : 0);
                if (s.effect[j] == E_WEAPON_PERCENT) pct *= v / 100.0f;
                else if (s.effect[j] == E_WEAPON_DAMAGE || s.effect[j] == E_WEAPON_NOSCHOOL || s.effect[j] == E_NORMALIZED_WEAPON) {
                    bonus += (float)v;
                    if (s.effect[j] == E_NORMALIZED_WEAPON) normalized = true;
                }
            }
            // a ranged ability (Arcane Shot, Aimed Shot, Multi-Shot ...): the ranged weapon's damage (parity pass)
            const bool ranged = (s.attributes & ATTR_RANGED) && engineChar(caster) && st.rangedDmgMax > 0;
            float base = ranged ? st.rangedDmgMin + frand01(rng_) * std::max(0.0f, st.rangedDmgMax - st.rangedDmgMin)
                                : (float)rollMeleeDamage(caster);
            // (remainders 15: the ammo is already in rangedDmgMin/Max, as in CalculateMinMaxDamage)
            if (ranged) base += auraTypeSum(*t, 127) / 14.0f * (st.rangedAttackMs ? st.rangedAttackMs : 2000) / 1000.0f;   // Hunter's Mark: the target's RANGED_ATTACK_POWER_ATTACKER_BONUS
            if (normalized && caster.attackMs && !ranged) {   // normalized: 2.4 s (daggers 1.7) of attack power instead of the weapon's speed
                const ItemTemplate* w = engineChar(caster) ? data_->item(profileOf(caster).equipment[ranged ? 17 : 15]) : nullptr;
                const float speed = w && w->subclass == 15 ? 1.7f : w && w->inventoryType == 17 ? 3.3f : 2.4f;
                const float apSec = (float)std::max(0, st.attackPower + st.apMods) / 14.0f;
                base = base - apSec * caster.attackMs / 1000.0f + apSec * speed;
            }
            // parity audit I2: EffectWeaponDmg sums CalculateDamage for every weapon damage entry,
            // not just the primary - a "+X-Y Fire damage" secondary entry counts on Sinister Strike /
            // Heroic Strike / Aimed Shot too, scaled by the weapon-percent effect, with no attack
            // power or flat bonus of its own (index > 0 zeroes those), and not in a feral form
            // (CalculateMinMaxDamage zeroes index > 0 there). It lands in the spell's damage, so
            // meleeHit must not add it again as a subdamage. An entry whose school the target is
            // immune to is skipped, as upstream skips it.
            float secondary = 0;
            if (engineChar(caster) && st.form != 1 && st.form != 5 && st.form != 8) {
                const int handIdx = ranged ? 2 : procHand_ == 16 ? 1 : 0;
                const CreatureAIInfo* tai = data_ ? data_->creatureAIInfo(t->entry) : nullptr;
                for (int j = 0; j < 4; ++j) {
                    const float lo = st.extraDmgMin[handIdx][j], hi = st.extraDmgMax[handIdx][j];
                    if (hi <= 0) continue;
                    const uint8_t sch = st.extraDmgSchool[handIdx][j];
                    if (unitSchoolImmune(*t, 1u << sch)) continue;
                    if (t->objType == 3 && tai && (tai->schoolImmune & (1u << sch))) continue;
                    secondary += lo + (hi - lo) * frand01(rng_);
                }
            }
            float d = (base + bonus + secondary) * pct;
            if (engineChar(caster)) d = applySpellMod(caster, s, 0, d);   // SPELLMOD_DAMAGE
            const int savedHand = procHand_;
            if (ranged) procHand_ = 17;
            meleeHit(caster, *t, std::max(1, (int32_t)d), &s, s.effect[last] == E_WEAPON_DAMAGE ? school : 0, nowMs);
            procHand_ = savedHand;
            break;
        }
        case E_HEAL: {
            float h = (float)value + st.healDone * (coef > 0 ? coef : 0.0f);   // F5: full coefficient on every Chain Heal jump
            h = applySpellMod(caster, s, 0, h);
            if (crit) h += applySpellMod(caster, s, 15, h * 0.5f);
            engineHeal(caster, *t, (int32_t)h, s.id, nowMs, crit, false);
            healLog_.push_back({t->guid, (int32_t)h});
            break;
        }
        case E_HEAL_MAX_HEALTH:
            engineHeal(caster, *t, (int32_t)t->maxHp, s.id, nowMs, false, false);
            healLog_.push_back({t->guid, (int32_t)t->maxHp});
            break;
        case E_LEECH: {
            const int32_t before = t->hp;
            engineDamage(caster, *t, value, s.id, school, nowMs, 0, false);
            const int32_t done = std::max(0, before - t->hp);
            if (done) engineHeal(caster, caster, (int32_t)(done * std::max(1.0f, s.multipleValue[k])), s.id, nowMs, false, false);
            break;
        }
        case E_ENERGIZE: {
            const int32_t pt = s.miscValue[k];
            if (pt >= 0 && pt <= 3 && (int32_t)t->powerType == pt) {
                const int32_t add = pt == 1 ? value / 10 : value;
                t->power = std::min<int32_t>((int32_t)t->maxPower, t->power + add);
                emit(SimEvent::PowerChanged, t->guid, 0, 0, t->power);
            }
            break;
        }
        case E_POWER_DRAIN: case E_POWER_BURN: {
            if (t->powerType != 0) break;
            const int32_t take = std::min(t->power, value);
            t->power -= take;
            emit(SimEvent::PowerChanged, t->guid, 0, 0, t->power);
            if (s.effect[k] == E_POWER_BURN) engineDamage(caster, *t, (int32_t)(take * std::max(1.0f, s.multipleValue[k])), s.id, school, nowMs, 0, false);
            else if (caster.powerType == 0) caster.power = std::min<int32_t>((int32_t)caster.maxPower, caster.power + take);
            break;
        }
        case E_APPLY_AURA: case E_AREA_AURA_PARTY: case 119:   // (119: SPELL_EFFECT_APPLY_AREA_AURA_PET - Master Demonologist, Spirit Bond)
            addEngineAura(caster, *t, s, k, value, nowMs, curDrTriggeredByAura_);
            break;
        case E_ADD_COMBO: {
            if (t == &caster) break;
            if (st.comboTarget != t->guid) { st.comboTarget = t->guid; st.comboPoints = 0; }
            st.comboPoints = (uint8_t)std::min(5, st.comboPoints + std::max(1, value));
            emit(SimEvent::PowerChanged, caster.guid, t->guid, 0, caster.power, 0, 0xC0);   // flags 0xC0: combo points changed
            break;
        }
        case E_TRIGGER_SPELL:
            if (s.triggerSpell[k] && s.triggerSpell[k] != s.id) castSpell(caster, s.triggerSpell[k], t->guid, dest, nowMs, true);
            break;
        case E_LEARN_SPELL:
            if (t->self && s.triggerSpell[k]) learnSpell(s.triggerSpell[k], true);
            break;
        case E_INTERRUPT:
            if (t->castSpell) cancelCast(*t, 35, nowMs);
            if (UnitSpellState* ts = spellState_.count(t->guid) ? &spellState_[t->guid] : nullptr)
                if (ts->castSpell || ts->channelSpell) cancelSpellCast(*t, 35, nowMs);
            break;
        case E_THREAT:
            if (t->objType == 3) addThreat(*t, caster.guid, value);
            break;
        case E_ATTACK_ME:
            if (t->objType == 3) { t->victim = caster.guid; t->target = caster.guid; addThreat(*t, caster.guid, 100); }
            break;
        case E_DISPEL_MECHANIC: {
            // vMaNGOS EffectDispelMechanic: remove every matching mechanic,
            // independently of faction, aura polarity and ordinary dispel resistance.
            auto it = spellState_.find(t->guid);
            if (it == spellState_.end()) break;
            for (int i = it->second.auraCount - 1; i >= 0; --i) {
                const SpellInfo* as = data_->spellInfo(it->second.auras[i].spell);
                if (as && (int32_t)as->mechanic == s.miscValue[k])
                    removeEngineAura(*t, i, false, nowMs);
            }
            break;
        }
        case E_DISPEL: {
            // remove up to value auras of the dispel type (misc): the caster's enemy loses buffs, a friend loses debuffs
            UnitSpellState* ts = spellState_.count(t->guid) ? &spellState_[t->guid] : nullptr;
            if (!ts) break;
            int left = std::max(1, value);
            const bool enemy = canAttack(caster, *t);
            for (int i = ts->auraCount - 1; i >= 0 && left > 0; --i) {
                const SpellInfo* as = data_->spellInfo(ts->auras[i].spell);
                if (!as || ts->auras[i].passive) continue;
                const bool match = (int32_t)as->dispel == s.miscValue[k];
                if (!match || ts->auras[i].positive != enemy) continue;
                if (const Entity* ac = entity(ts->auras[i].caster)) {   // SPELLMOD_RESIST_DISPEL_CHANCE (Vile Poisons): the aura caster's talents can make the dispel fail (it still uses up one)
                    const float miss = applySpellMod(*ac, *as, 28, 0.0f);
                    if (miss > 0 && frand01(rng_) * 100.0f < miss) { --left; continue; }
                }
                removeEngineAura(*t, i, false, nowMs);
                --left;
            }
            if (k == 0 && left < std::max(1, value)) {   // OnSuccessfulDispel: Devour Magic heals the demon (WarlockDevourMagicScript)
                const uint32_t heal = s.id == 19505 ? 19658 : s.id == 19731 ? 19732 : s.id == 19734 ? 19733 : s.id == 19736 ? 19735 : 0;
                if (heal) castSpell(caster, heal, caster.guid, nullptr, nowMs, true, 0);
            }
            break;
        }
        case E_TELEPORT_FACE_CASTER:   // Jin'do's Banish (24466): the target to spell_target_position (EffectTeleportUnitsFaceCaster)
        case E_TELEPORT:   // WoWVita step 5: the hearthstone, mage portals (spell_target_position) ...
            teleportEffect(caster, *t, s, k, nowMs);   // remainders 19: the unit target moves (a portal's user), not the caster
            break;
        case E_CHARGE: case E_LEAP: {
            chargeFrom_[0] = caster.x; chargeFrom_[1] = caster.y; chargeFrom_[2] = caster.z;
            if (s.effect[k] == E_LEAP) {
                // EffectLeapForward (Blink): teleport to the spell's destination - TARGET_LOCATION_CASTER_FRONT_LEAP
                // is the effect radius straight ahead of the caster, cut short where sight is blocked
                // (GetLosHitPosition), never to a target's side. The destination's height is the
                // ground there (vMaNGOS GetWalkHitPosition over the navmesh, z search 20 yd): the
                // game's floor query answers that here - blinking uphill lands on the slope instead
                // of inside it, downhill on the lower ground instead of falling from the old height.
                // Where it has no believable floor (a cliff edge, deep water - the query refuses
                // both) the caster's height stands and the client falls/swims from there; stopping
                // at the cliff edge and the falling/water cases are the navmesh's, still out.
                float dx, dy, dz = caster.z;
                if (dest) { dx = dest[0]; dy = dest[1]; dz = dest[2]; }
                else {
                    float dist = data_->radius(s, k);
                    if (dist <= 0) dist = 20.0f;
                    auto place = [&]() {
                        dx = caster.x + std::cos(caster.o) * dist;
                        dy = caster.y + std::sin(caster.o) * dist;
                        dz = caster.z;
                        float g = 0;
                        if (groundFn_ && groundFn_(dx, dy, caster.z, &g)) dz = g;
                    };
                    place();
                    while (dist > 1.0f && losFn && !losFn(caster.x, caster.y, caster.z + 1.6f, dx, dy, dz + 1.6f)) {
                        dist *= 0.5f;
                        place();
                    }
                }
                caster.x = dx; caster.y = dy; caster.z = dz;
                caster.groundQx = dx; caster.groundQy = dy;   // the ground here was just asked
                emit(SimEvent::Message, caster.guid, t->guid, s.id, 0, 0, 0xFD);   // put there
                break;
            }
            // Charge (Spell::OnSpellLaunch + ChargeMovementGenerator; no navmesh here: straight, line of sight
            // was checked at cast). A player's swing timers - both hands - wait their remaining time plus
            // 200 + 40 ms a yard, so a ready swing does not land the instant the charge does.
            if (caster.self || caster.bot) {
                const float dd = distance(caster, *t);
                const uint32_t delay = (uint32_t)(200.0f + 40.0f * dd);
                caster.nextSwingMs = std::max(nowMs, caster.nextSwingMs) + delay;
                UnitSpellState& cst = spellState(caster);
                if (cst.offAttackMs) cst.nextOffSwingMs = std::max(nowMs, cst.nextOffSwingMs) + delay;
            }
            // the path ends meleeReach - 0.5 from the target (MoveCharge / PathInfo::UpdateForMelee), and
            // does not move at all when already inside that
            const float r = std::max(0.5f, meleeReachOf(caster, *t) - 0.5f);
            if (std::hypot(caster.x - t->x, caster.y - t->y) > r) {
                const float a = std::atan2(caster.y - t->y, caster.x - t->x);
                caster.x = t->x + std::cos(a) * r;
                caster.y = t->y + std::sin(a) * r;
                caster.z = t->z;
            }
            caster.o = std::atan2(t->y - caster.y, t->x - caster.x);   // the spline faces the target
            {   // flags 0xFE: a charge the client runs as a spline (ChargeMovementGenerator: 4 x run speed, at most 24 yd/s); 0xFD: put there
                const float dist3 = std::sqrt((caster.x - chargeFrom_[0]) * (caster.x - chargeFrom_[0]) + (caster.y - chargeFrom_[1]) * (caster.y - chargeFrom_[1]) + (caster.z - chargeFrom_[2]) * (caster.z - chargeFrom_[2]));
                const float sp = std::min(24.0f, std::max(1.0f, caster.speed) * 4.0f);
                emit(SimEvent::Message, caster.guid, t->guid, s.id, (int32_t)(dist3 / sp * 1000.0f), 0, caster.self ? 0xFE : 0xFD);
            }
            // Finalize: auto-attack starts on the charge target (switching from any previous victim), unless
            // the spell is positive or cancels auto-attack combat
            if (t != &caster && !isPositiveSpell(s) && !(s.attributes & 0x100000u)) startAttack(caster, t->guid, nowMs);
            break;
        }
        case E_INSTAKILL:
            if (t->alive()) engineDamage(caster, *t, t->hp + 1000000, s.id, school, nowMs, 0, false);
            break;
        case E_DUMMY: {   // the core's scripts of the dummy effects that matter for the player (vMaNGOS SpellEffects)
            uint32_t pct = 0;
            if (s.id == 12162) pct = 20;        // Deep Wounds: 20 / 40 / 60% of the weapon's average damage over 12 s
            else if (s.id == 12850) pct = 40;
            else if (s.id == 12868) pct = 60;
            if (pct && t != &caster) {
                const SpellInfo* bleed = data_->spellInfo(12721);
                if (bleed) {
                    const int32_t avg = (int32_t)((caster.dmgMin + caster.dmgMax) / 2);
                    const int32_t total = avg * (int32_t)pct / 100;
                    for (int j = 0; j < 3; ++j)
                        if (bleed->effect[j] == E_APPLY_AURA && bleed->aura[j] == A_PERIODIC_DAMAGE) {
                            const int32_t ticks = std::max<int32_t>(1, (int32_t)(data_->durationMs(*bleed, caster.level) / std::max<uint32_t>(1, bleed->amplitude[j])));
                            addEngineAura(caster, *t, *bleed, j, std::max(1, total / ticks), nowMs);
                        }
                }
            }
            break;
        }
        case 33:   // OPEN_LOCK (herbs, ore, locks)
            openLockEffect(caster, s, k, t, nowMs);
            break;
        case 95:   // SKINNING
            skinningEffect(caster, t, nowMs);
            break;
        case 86:   // ACTIVATE_OBJECT (Kalimdor audit: the Silithus wind stones)
            if (t && t->objType == 5) windStoneActivated(*t, s.id, caster, nowMs);
            break;
        case 123:   // SEND_TAXI (batch K): the target player flies that TaxiPath
            if (t && t->self && s.miscValue[k] > 0) activateTaxiPath((uint32_t)s.miscValue[k], nowMs);
            break;
        case 71:   // PICKPOCKET (batch K)
            pickpocketEffect(caster, t, nowMs);
            break;
        case 24:   // CREATE_ITEM: the target player receives it when there is one (an Argent Dawn
                    // champion casting Create Mark of the Dawn on you), else the caster (conjuring)
            createItemEffect(t && t->self ? *t : caster, s, k, value, nowMs);
            break;
        case 44: case 118:   // SKILL_STEP / SKILL
            if (caster.self) skillStepEffect(s, k, value);
            break;
        case 72: case 73:   // ADD_FARSIGHT (Far Sight) / SUMMON_POSSESSED (Eye of Kilrogg): an eye the camera sits on
            cameraEyeEffect(caster, s, k, dest, nowMs);
            break;
        case 50: case 76: case 104:   // TRANS_DOOR / SUMMON_OBJECT_WILD (the fishing bobber ...) / _SLOT1 (batch D: hunters' traps)
            if (s.id == 698) { ritualOfSummoning(caster, nowMs); break; }   // (no group to click the ritual: mark and recall)
            summonObjectEffect(caster, s, k, dest, nowMs);
            break;
        case E_EXTRA_ATTACKS:   // Spell::EffectAddExtraAttacks: ignored while the target has one pending or is inside the extra loop
            if (!t->alive() || t->extraMute || t->extraAtk) break;
            t->extraAtk = (uint8_t)std::max<int32_t>(1, std::min<int32_t>(value, 255));
            t->nextSwingMs = nowMs;   // (the extra swing is made on the next update)
            break;
        case E_MODIFY_THREAT_PCT:
            if (t->objType == 3)
                for (uint8_t i = 0; i < t->threatCount; ++i)
                    if (t->threat[i].who == caster.guid) t->threat[i].value = t->threat[i].value * (100 + value) / 100;
            break;
        case 92:   // SPELL_EFFECT_ENCHANT_HELD_ITEM (Spell::EffectEnchantHeldItem): the Firestone
                   // passives' trigger spells and the Flametongue/Windfury totem effects land here
            if ((t->self || t->bot) && engineChar(*t)) {
                CharacterProfile& pr = profileOfMutable(*t);
                const uint32_t id = (uint32_t)s.miscValue[k];
                if (pr.equipment[15] && id) {
                    ItemEnchants& en = pr.equipEnch[15];
                    if (!en.temp || en.temp == id) {   // a different temporary enchant is never replaced:
                                                       // a Firestone waits out a poison/imbue/sharpening stone
                        const bool changed = en.temp != id;
                        // duration: the effect's points in seconds, else the spell duration, else 10 s
                        // (the Firestone spells carry neither, so 10 s refreshed by the 5 s tick; the
                        // old 2.5 s fallback made the enchant flicker on and off between ticks)
                        const int32_t secs = value ? value : effectValue(caster, s, k, 0);
                        const int32_t dur = data_->durationMs(s, caster.level);
                        en.temp = id;
                        en.tempMs = secs > 0 ? (uint32_t)secs * 1000u : dur > 0 ? (uint32_t)dur : 10000u;
                        auto ch = data_->enchantCharges.find(s.id);
                        en.charges = ch != data_->enchantCharges.end() ? ch->second : 0;   // no stale poison charges
                        if (changed) {
                            recalcStats(*t); applyPassives(*t);
                            if (t->self) emit(SimEvent::Message, t->guid, 0, 115, 0, 0, 0xEA);   // the main hand's fields changed
                        }
                    }
                }
            }
            break;
        case 69:   // SPELL_EFFECT_DISTRACT: an idle creature turns to the point and stays there for the duration
            if (t->objType == 3 && t->alive() && !t->victim && !t->petOwner) {
                const float px = dest ? dest[0] : caster.x, py = dest ? dest[1] : caster.y;
                t->o = std::atan2(py - t->y, px - t->x);
                t->moving = false;
                t->stunnedUntilMs = nowMs + (uint32_t)std::max(1, value) * 1000u;
                t->distractMs = t->stunnedUntilMs;
            }
            break;
        case 79:   // SPELL_EFFECT_SANCTUARY (Vanish, Divine Intervention): the enemies drop it
            dropAggroOn(*t);
            if (t->self || t->bot) stopAttack(*t, nowMs);
            break;
        case 113:   // SPELL_EFFECT_RESURRECT_NEW (Resurrection, Redemption, Ancestral Spirit, Rebirth): that many health and mana
            if (!t->alive() && t->bot) {
                t->dead = false;
                t->hp = std::max(1, std::min<int32_t>((int32_t)t->maxHp, value));
                if (t->maxPower && s.miscValue[k] > 0) t->power = std::min<int32_t>((int32_t)t->maxPower, s.miscValue[k]);
                emit(SimEvent::Respawn, t->guid, 0, 0, 0);
            }
            break;
        case E_RESURRECT:
            if (!t->alive() && t->bot) {
                t->dead = false;
                t->hp = std::max(1, (int32_t)t->maxHp * std::max(1, value) / 100);
                emit(SimEvent::Respawn, t->guid, 0, 0, 0);
            }
            break;
        case 46:   // SPAWN (Spell::EffectSpawn): the spawn-in is over, UNIT_FLAG_SPAWNING goes
            if (t->objType == 3 && (t->unitFlags & 0x2u)) {
                t->unitFlags &= ~0x2u;
                emit(SimEvent::UnitField, t->guid, 0, 46, (int32_t)t->unitFlags, 0, 0);
            }
            break;
        default:
            if (dbgUnhandled_ && s.effect[k] < 256) dbgUnhandled_[s.effect[k]] = s.id;   // (tests: an effect nothing handled)
            break;   // the rest come with their steps (summons, items, teleports, scripted effects)
    }
}

// ---------------------------------------------------------------- auras
void World::addEngineAura(Entity& caster, Entity& target, const SpellInfo& s, int k, int32_t value, uint32_t nowMs,
                          bool triggeredByAura, bool diminish) {
    UnitSpellState& ts = spellState(target);
    if (k == 0 && s.id == 4060) dismount(target, nowMs);   // DiscombobulateAuraScript: off the mount
    if (k == 0 && s.id == 13493) value = 100 + (int32_t)rng_.below(401);   // GDRPeriodicDamageScript: urand(100, 500) a tick
    if (k == 0 && s.id == 20580 && (target.self || target.bot) && data_->spellInfo(21009) && !hasAuraFrom(target, 21009))   // ShadowmeldAuraScript: Elusiveness with it
        castSpell(target, 21009, target.guid, nullptr, nowMs, true, 0);
    if (k == 0 && s.id == 20594 && (s.attrEx & 0x8000u))   // StoneformAuraScript: immune to disease and poison; IMMUNITY_PURGES_EFFECT takes those on it now
        for (int i = ts.auraCount - 1; i >= 0; --i) {
            const SpellInfo* os = data_->spellInfo(ts.auras[i].spell);
            if (os && (os->dispel == 3 || os->dispel == 4) && !ts.auras[i].passive && !isPositiveSpell(*os)) removeEngineAura(target, i, false, nowMs);
        }
    if (s.aura[k] == 29 && s.miscValue[k] == 0 && s.family == 9 && s.name.rfind("Scorpid Sting", 0) == 0 && value < 0) {   // Improved Scorpid Sting (HandleAuraModStat): a share of the Strength loss also costs Stamina
        int32_t share = 0;   // (the talent's aura 112: misc 2388 / 2389 / 2390 = 10 / 20 / 30 %)
        for (int i = 0; i < spellState(caster).auraCount; ++i)
            for (int j = 0; j < 3; ++j) {
                const EAura& ca = spellState(caster).auras[i];
                if ((ca.effMask & (1 << j)) && ca.type[j] == 112)
                    share = ca.misc[j] == 2388 ? 10 : ca.misc[j] == 2389 ? 20 : ca.misc[j] == 2390 ? 30 : share;
            }
        if (share && data_->spellInfo(19486)) castCustom(caster, 19486, target.guid, value * share / 100, nowMs);
    }
    // SPELL_SPECIFIC_AURA (vMaNGOS GetSpellSpecific / IsSingleFromSpellSpecificPerCaster): a paladin
    // has one aura up at a time - a new aura takes the caster's other one off it and off the party
    if (s.family == 10 && s.effect[k] == E_AREA_AURA_PARTY && data_) {
        auto isPaladinAura = [](const SpellInfo& o) {
            if (o.family != 10) return false;
            for (int j = 0; j < 3; ++j) if (o.effect[j] == E_AREA_AURA_PARTY) return true;
            return false;
        };
        std::vector<uint64_t> holders;
        for (auto& [guid, st] : spellState_)
            for (int i = 0; i < st.auraCount; ++i)
                if (st.auras[i].caster == caster.guid && st.auras[i].spell != s.id) { holders.push_back(guid); break; }
        for (uint64_t g : holders) {
            Entity* e = entity(g);
            if (!e) continue;
            UnitSpellState& hs = spellState(*e);
            for (int i = hs.auraCount - 1; i >= 0; --i) {
                if (hs.auras[i].caster != caster.guid || hs.auras[i].spell == s.id || hs.auras[i].passive) continue;
                const SpellInfo* os = data_->spellInfo(hs.auras[i].spell);
                // remainders 12: a re-selected lower rank of the same aura on a low-level member
                // is not a different aura - it must not strip the caster's own full rank
                const bool sameAuraRank = os && os->name == s.name && os->icon == s.icon && os->visual == s.visual;
                if (os && isPaladinAura(*os) && !sameAuraRank) removeEngineAura(*e, i, false, nowMs);
            }
        }
    }
    // parity audit F9: diminishing returns (vMaNGOS SpellEntry::GetDiminishingReturnsGroup,
    // Unit::GetDiminishing / IncrDiminishing / ApplyDiminishingToDuration). There was none: repeated
    // stuns on a creature landed at full duration forever. Stun groups diminish on every target; the
    // other groups only player-vs-player (so Fear/Polymorph/root on creatures keep full duration, as
    // in vanilla PvE). Level resets 15 s after the last aura of the group leaves; the fourth
    // application inside the window is immune. A stun/root cast by a proc aura (triggeredByAuraSpell:
    // Blackout, Mace Specialization, Frostbite, Entrapment ...) diminishes in the trigger group, apart
    // from controlled stuns/roots; Impact/Pyroclasm are named trigger, Charge/Intercept named controlled
    // (their trigger-spell cast carries no aura upstream either). The level counts once per application.
    // Remainders 13: counting and cutting are separate upstream, and neither is gated on the caster
    // being an enemy (that approximation exempted neutral and evading casters, friendly casters'
    // counting, and every reflected spell). Spell::DoTarget counts (IncrDiminishing) for the stun
    // groups on any target and for the player groups whenever the target is a player, whoever cast
    // it; ApplyDiminishingToDuration then cuts only the stun groups on any target and the player
    // groups player-vs-player (IsLikePlayer both sides), and never cuts a friendly caster's spell
    // (IsFriendlyTo) unless it reflected back onto the caster. So a boss stunning its own add, or a
    // creature fearing a player, lands full but still raises the level the next enemy cast reads,
    // and a reflected Polymorph/Hammer of Justice diminishes like any other.
    uint8_t drGroup = 0, drLevelUsed = 0;
    bool drCounted = false, drCounts = false, drCuts = false;
    // Remainders 17: no positive/passive exemption on a cast - upstream Spell::DoTarget assigns
    // the group by mechanic alone (GetDiminishingReturnsGroup) and counts/cuts it for positive
    // and passive-attribute spells too (a costume's polymorph mechanic counts on the wearer,
    // though the friendly cast itself is never shortened); only the Unit::AddAura paths carry
    // no group at all, which the caller says with diminish=false.
    if (data_ && diminish) {
        auto drGroupOf = [&](const SpellInfo& x) -> uint8_t {
            // groups in vMaNGOS DiminishingGroup order
            enum { DR_NONE, DR_CONTROL_STUN, DR_TRIGGER_STUN, DR_SLEEP, DR_CONTROL_ROOT, DR_TRIGGER_ROOT,
                   DR_FEAR, DR_CHARM, DR_POLYMORPH, DR_KIDNEY, DR_DEATHCOIL, DR_WARLOCK_FEAR, DR_DISARM,
                   DR_SILENCE, DR_FREEZE, DR_KNOCKOUT, DR_BANISH, DR_LIMITONLY };
            if (x.family == 8 && (x.familyFlags & (1ull << 21))) return DR_KIDNEY;
            if (x.family == 8 && (x.familyFlags & (1ull << 24))) return DR_NONE;          // Blind
            if (x.family == 9 && (x.familyFlags & (1ull << 3))) return DR_FREEZE;         // Freezing Trap effect
            if (x.id == 6358) return DR_WARLOCK_FEAR;                                      // Seduction
            if (x.family == 5 && (x.familyFlags & (1ull << 31)))
                return x.mechanic == 5 ? DR_WARLOCK_FEAR : DR_LIMITONLY;
            if (x.family == 4 && (x.familyFlags & (1ull << 1))) return DR_LIMITONLY;      // Hamstring
            if (x.family == 11 && (x.familyFlags & (1ull << 31))) return DR_CONTROL_ROOT; // Frost Shock
            if (x.family == 3 && x.visual == 4325) return DR_NONE;                        // Ice Block
            if (x.id == 12355 || x.id == 18093) return DR_TRIGGER_STUN;                    // Impact, Pyroclasm
            if (x.id == 7922 || x.id == 20253 || x.id == 20614 || x.id == 20615) return DR_CONTROL_STUN;
            uint32_t mech = x.mechanic;
            for (int j = 0; j < 3; ++j) if (x.effMechanic[j]) mech = mech ? mech : x.effMechanic[j];
            // (vMaNGOS takes the mask of all mechanics and checks in this order)
            auto has = [&](uint32_t m) {
                if (x.mechanic == m) return true;
                for (int j = 0; j < 3; ++j) if (x.effMechanic[j] == m) return true;
                return false;
            };
            (void)mech;
            if (has(12)) return triggeredByAura ? DR_TRIGGER_STUN : DR_CONTROL_STUN;
            if (has(10)) return DR_SLEEP;
            if (has(17)) return DR_POLYMORPH;
            if (has(7)) return triggeredByAura ? DR_TRIGGER_ROOT : DR_CONTROL_ROOT;
            if (has(5)) return DR_FEAR;
            if (has(1)) return DR_CHARM;
            if (has(9)) return DR_SILENCE;
            if (has(3)) return DR_DISARM;
            if (has(13)) return DR_FREEZE;
            if (has(14) || has(30)) return DR_KNOCKOUT;
            if (has(18)) return DR_BANISH;
            if (has(24)) return DR_DEATHCOIL;
            return DR_NONE;
        };
        const uint8_t g = drGroupOf(s);
        const bool allTargets = g == 1 || g == 2 || g == 9;   // control/trigger stun, Kidney Shot
        auto likePlayer = [&](const Entity& e) {
            if (e.self || e.bot) return true;
            if (e.petOwner) if (const Entity* o = entity(e.petOwner)) return o->self || o->bot;
            return false;
        };
        // remainders 25 (F9): LIMITONLY (17: Hamstring, warlock curses) is DRTYPE_NONE upstream
        // (GetDiminishingReturnsGroupType) - despite the "limit duration to 10 s" comment on the
        // enum, no cap is applied anywhere in the core, so these neither count nor diminish nor
        // cap, on any target; excluding the group here is the match, not a gap
        if (g && g != 17) {
            drGroup = g;
            drCounts = allTargets || target.self || target.bot;   // IncrDiminishing: DRTYPE_ALL, or DRTYPE_PLAYER on a player
            drCuts = (allTargets || (likePlayer(caster) && likePlayer(target))) &&
                     (curReflected_ || !isFriendlyTo(caster, target));
            if (drCounts && ts.drStampSpell == s.id && ts.drStampCaster == caster.guid && ts.drStampMs == nowMs && ts.drStampGroup == g) {
                drLevelUsed = ts.drStampLevel;
                drCounted = true;
            } else {
                if (!ts.drActive[g] && ts.drResetMs[g] && nowMs > ts.drResetMs[g]) ts.drLevel[g] = 0;
                drLevelUsed = ts.drLevel[g];
                if (drCuts && drLevelUsed >= 3) return;   // fully diminished: immune (a friendly/non-cutting cast still lands)
            }
        }
    }
    // parity audit F8: aura stacking (vMaNGOS Unit::AddSpellAuraHolder + RemoveNoStackAurasDueToAuraHolder,
    // SpellMgr::IsNoStackSpellDueToSpell, Spells::GetSpellSpecific). Before this, ranks of one spell from
    // different casters stacked, a lower rank overwrote a higher one, and exclusive groups (curses, stings,
    // blessings, seals, mage/warlock armor, aspects, food/drink, snares) all coexisted. pack2: spell-group
    // DB rules and elixir specifics ride the pack's SPGR section (spell_group / spell_group_stack_rules /
    // spell_elixir); a pack without it keeps exactly the old behaviour.
    // Remainders 10: passive and area-party auras are in the check too (they were exempt, so Trueshot /
    // Devotion / Blood Pact / totem ranks from two casters coexisted and summed, and Aspect of the Pack
    // sat on top of Aspect of the Hawk). Upstream's gates: a passive with no apply-aura/area-party effect
    // stacks with its ranks (IsPassiveSpellStackableWithRanks); an existing passive/hidden aura only ever
    // conflicts with another rank of its own chain, and then only from the same caster or when either
    // side is area-party - the weaker rank is refused, the stronger replaces; unrelated passive/area
    // auras (Trueshot + Moonkin + Leader of the Pack) coexist, as does passive against non-passive.
    auto hasAreaParty = [](const SpellInfo& x) {
        for (int j = 0; j < 3; ++j) if (x.effect[j] == E_AREA_AURA_PARTY) return true;
        return false;
    };
    const bool newPassive = (s.attributes & ATTR_PASSIVE) != 0;
    bool stackableWithRanks = (s.attributes & ATTR_PASSIVE) != 0;
    if (stackableWithRanks)
        for (int j = 0; j < 3; ++j)
            if (s.effect[j] == E_APPLY_AURA || s.effect[j] == E_AREA_AURA_PARTY) stackableWithRanks = false;
    if (data_ && !stackableWithRanks) {
        auto chainFirst = [&](uint32_t id) -> uint32_t {
            auto it = data_->spellChain.find(id);
            return it != data_->spellChain.end() ? it->second.first : 0;
        };
        auto simpleVal = [](const SpellInfo& x, int j) { return x.basePoints[j] + (int32_t)x.baseDice[j]; };
        // Spells::CompareAuraRanks: > 0 when a is the stronger of two ranks
        auto compareRanks = [&](const SpellInfo& a, const SpellInfo& b) -> int32_t {
            for (int j = 0; j < 3; ++j)
                if (a.effect[j] && b.effect[j] && a.effect[j] == b.effect[j]) {
                    const int32_t diff = a.basePoints[j] - b.basePoints[j];
                    return (simpleVal(a, j) < 0 && simpleVal(b, j) < 0) ? -diff : diff;
                }
            return 0;
        };
        // SpellMgr::IsRankSpellDueToSpell: the chain table, or the generic rank shape (same non-generic
        // family, family flags, icon, visual, first effect and aura) - paladin auras and most passive
        // talent ranks have no chain row, and upstream still treats them as ranks of one spell
        auto rankLike = [&](const SpellInfo& a, const SpellInfo& b) {
            if (chainFirst(a.id) && chainFirst(a.id) == chainFirst(b.id)) return true;
            if (!a.family || a.family != b.family || a.familyFlags != b.familyFlags || a.icon != b.icon ||
                a.icon <= 1 || a.visual != b.visual || a.effect[0] != b.effect[0] || a.aura[0] != b.aura[0])
                return false;
            if (a.aura[0] == 107 && a.miscValue[0] != b.miscValue[0]) return false;   // flat modifier of a different kind
            if (a.aura[0] == 107 && a.itemType[0] && b.itemType[0] && !(a.itemType[0] & b.itemType[0])) return false;
            return true;
        };
        enum Spec { SP_NONE, SP_CURSE, SP_STING, SP_BLESSING, SP_SEAL, SP_JUDGEMENT, SP_MAGE_ARMOR,
                    SP_WARLOCK_ARMOR, SP_ELEM_SHIELD, SP_ASPECT, SP_SHOUT, SP_POLY, SP_FOOD, SP_DRINK,
                    SP_FOOD_DRINK, SP_WELLFED, SP_SNARE, SP_NEG_HASTE, SP_FLASK };
        auto specific = [&](const SpellInfo& x) -> Spec {
            if (x.family == 5 && x.dispel == 2) return SP_CURSE;                       // warlock curses
            if (x.family == 9 && x.dispel == 4) return SP_STING;                       // hunter stings
            if (x.family == 10 && (x.familyFlags & ((1ull << 9) | (1ull << 25) | (1ull << 27)))) return SP_SEAL;
            if (x.family == 10 && (x.familyFlags & 0x10000100ull)) return SP_BLESSING;
            if (x.family == 10 && ((x.familyFlags & 0x20180400ull) && x.baseLevel) ) return SP_JUDGEMENT;
            if (x.family == 10 && x.icon == 561 && x.visual == 5652) return SP_JUDGEMENT;
            if (x.family == 3 && (x.familyFlags & 0x12000000ull)) return SP_MAGE_ARMOR;
            if (x.visual == 130 && x.icon == 89) return SP_WARLOCK_ARMOR;
            if ((x.family == 11 && (x.familyFlags & (1ull << 10))) || x.id == 23552) return SP_ELEM_SHIELD;
            if (x.id == 13161 || (x.family == 9 && x.name.rfind("Aspect of", 0) == 0)) return SP_ASPECT;
            if (x.family == 4 && (x.familyFlags & 0x8000010000ull)) return SP_SHOUT;
            if (x.family == 3 && x.preventionType == 1)
                for (int j = 0; j < 3; ++j) if (x.aura[j] == A_CONFUSE) return SP_POLY;
            if (x.name.rfind("Well Fed", 0) == 0) return SP_WELLFED;
            if (x.auraInterruptFlags & 0x40000u) {                                     // food / drink (standing cancels)
                bool food = false, drink = false;
                for (int j = 0; j < 3; ++j) {
                    if (x.aura[j] == 84 || x.aura[j] == 20) food = true;
                    if (x.aura[j] == 85 || x.aura[j] == 21) drink = true;
                }
                if (food && drink) return SP_FOOD_DRINK;
                if (food) return SP_FOOD;
                if (drink) return SP_DRINK;
            }
            // pack2: SpellMgr::GetSpellElixirSpecific - a flask (both low mask bits) is single per
            // target; a battle/guardian elixir alone (one bit) is SPELL_NORMAL in vanilla and stacks
            // with everything, flask included; the well-fed bit is SPELL_WELL_FED.
            if (data_) if (auto em = data_->spellElixir.find(x.id); em != data_->spellElixir.end()) {
                if ((em->second & 0x03) == 0x03) return SP_FLASK;
                if (em->second & 0x10) return SP_WELLFED;
            }
            int auraEffects = 0, single = -1;
            for (int j = 0; j < 3; ++j)
                if (x.effect[j] == E_APPLY_AURA || x.effect[j] == E_AREA_AURA_PARTY || x.effect[j] == 119) { ++auraEffects; single = j; }
            if (auraEffects == 1 && single >= 0) {
                if (x.aura[single] == A_DECREASE_SPEED && !(x.attrEx & 0x40000u)) return SP_SNARE;
                if (x.aura[single] == A_MELEE_HASTE && x.basePoints[single] < 0) return SP_NEG_HASTE;
            }
            return SP_NONE;
        };
        const Spec spec = specific(s);
        bool hot = false, dot = false;
        for (int j = 0; j < 3; ++j) {
            if (s.aura[j] == A_PERIODIC_HEAL || s.aura[j] == 20) hot = true;
            if (s.aura[j] == A_PERIODIC_DAMAGE || s.aura[j] == A_PERIODIC_DAMAGE_PCT || s.aura[j] == A_PERIODIC_LEECH) dot = true;
        }
        // remainders 12 (F8): IsNoStackSpellDueToSpell's hardcoded exceptions - pairs upstream
        // explicitly allows to stack, which the generic icon/family/identical-effect rules below
        // would otherwise remove (Fireball + Pyroblast DoTs, Corruption + Curse of Agony, Rend +
        // Deep Wounds, ...). Symmetric; family guards kept where upstream has them. The pre-1.7 /
        // pre-1.8 conditional exceptions do not apply to 1.12 and are not ported.
        auto stackException = [](const SpellInfo& a, const SpellInfo& b) {
            auto pair = [&](uint32_t x, uint32_t y) { return (a.id == x && b.id == y) || (a.id == y && b.id == x); };
            auto iconPair = [&](uint32_t x, uint32_t y) { return (a.icon == x && b.icon == y) || (a.icon == y && b.icon == x); };
            auto flagPair = [&](uint64_t x, uint64_t y) {
                return ((a.familyFlags & x) && (b.familyFlags & y)) || ((a.familyFlags & y) && (b.familyFlags & x));
            };
            if ((a.id == 15007) != (b.id == 15007)) return true;                  // resurrection sickness stacks with everything
            if (pair(21992, 27648) || pair(23170, 23171) || pair(8326, 20584)) return true;   // Thunderfury, Brood Affliction: Bronze, ghosts
            if (a.family == 0 && b.family == 0) {
                if (a.icon == 46 && b.icon == 46) return true;                    // Atiesh aura + Moonkin Aura
                if (a.icon == 2606 && b.icon == 2606) return true;                // personalized weather
                if (a.icon == 92 && b.icon == 92 && ((a.visual == 99 && !b.visual) || (b.visual == 99 && !a.visual))) return true;   // Soulstone + Twisting Nether
                if (a.icon == 240 && b.icon == 240 && ((a.visual == 0 && b.visual == 78) || (b.visual == 0 && a.visual == 78))) return true;   // Heart of the Wild
            }
            // multi-family pairs (one side generic)
            if (iconPair(125, 125) && (a.id == 18820 || b.id == 18820)) return true;   // Arcane Intellect + Insight
            if (((a.icon == 276 && a.visual == 196 && b.id == 71) || (b.icon == 276 && b.visual == 196 && a.id == 71))) return true;   // Scroll of Protection + Defensive Stance
            if (((a.familyFlags & 0x2ull) && b.id == 23694) || ((b.familyFlags & 0x2ull) && a.id == 23694)) return true;   // Hamstring + Improved Hamstring
            if (((a.icon == 312 && a.visual == 216 && b.id == 24932) || (b.icon == 312 && b.visual == 216 && a.id == 24932))) return true;   // Scroll of Stamina + Leader of the Pack
            if (a.icon == 498 && b.icon == 498 && (!a.visual || !b.visual)) return true;   // Garrote + Garrote - Silence
            if (pair(19410, 5116)) return true;                                   // Improved Concussive Shot + Concussive Shot
            if (((a.familyFlags & 0x40ull) && b.id == 19229) || ((b.familyFlags & 0x40ull) && a.id == 19229)) return true;   // Wing Clip + Improved Wing Clip
            if (a.icon == 502 && b.icon == 502 && (a.visual == 969 || b.visual == 969)) return true;   // Unstable Currents + Sanctity Aura
            if (((a.id == 132 && b.icon == 209 && b.visual == 968) || (b.id == 132 && a.icon == 209 && a.visual == 968))) return true;   // Detect Invisibility + Mana Shield
            if (((a.id == 11129 && b.icon == 33 && b.visual == 321) || (b.id == 11129 && a.icon == 33 && a.visual == 321))) return true;   // Combustion + Fire Protection Aura
            if (((a.id == 2825 && b.icon == 38 && !b.visual) || (b.id == 2825 && a.icon == 38 && !a.visual))) return true;   // Bloodlust + Bloodthirst
            if (a.family == b.family) switch (a.family) {
                case 3:   // mage
                    if (iconPair(184, 185)) return true;
                    if (flagPair(0x80ull, 0x100000ull)) return true;             // Blizzard + Chilled
                    if (((a.familyFlags & 0x10000ull) && b.visual == 72 && b.icon == 1499) ||
                        ((b.familyFlags & 0x10000ull) && a.visual == 72 && a.icon == 1499)) return true;   // Blink + Improved Blink
                    if (flagPair(0x1ull, 0x400000ull)) return true;              // Fireball + Pyroblast DoTs
                    if ((a.familyFlags & 0x800ull) && (b.familyFlags & 0x800ull)) return true;   // Arcane Missiles channel
                    break;
                case 5:   // warlock
                    if (iconPair(152, 546)) return true;                          // Siphon Life + Drain Life
                    if ((a.icon == 313 && (b.icon == 544 || b.icon == 91)) ||
                        (b.icon == 313 && (a.icon == 544 || a.icon == 91))) return true;   // Corruption + Curse of Agony/Doom
                    break;
                case 4:   // warrior
                    if (flagPair(0x20ull, 0x1000000000ull)) return true;          // Rend + Deep Wounds
                    if (iconPair(456, 2006)) return true;                         // Battle Shout + Rampage
                    if ((a.visual == 246 && b.visual == 210) || (b.visual == 246 && a.visual == 210)) return true;   // Demoralizing + Battle Shout visuals
                    break;
                case 6:   // priest
                    if (a.id == 22009 || b.id == 22009) return true;              // Greater Heal Renew + Renew
                    if (a.icon == b.icon && ((a.id == 15258 && b.familyFlags == 0x2000000ull) ||
                                             (b.id == 15258 && a.familyFlags == 0x2000000ull))) return true;   // Shadow Vulnerability + Devouring Plague
                    if (flagPair(0x2000000ull, 0x800000000ull)) return true;
                    if (flagPair(0x200000ull, 0x8000ull)) return true;            // Starshards + Shadow Word: Pain
                    break;
                case 7:   // druid
                    if (a.icon == 493 && b.icon == 493) return true;              // Cat Form + Feline Swiftness
                    if (((!a.familyFlags && a.icon == 108) && (b.familyFlags & 0x20000000000000ull)) ||
                        ((!b.familyFlags && b.icon == 108) && (a.familyFlags & 0x20000000000000ull))) return true;   // Omen of Clarity + Blood Frenzy
                    break;
                case 9:   // hunter
                    if (flagPair(0x20ull, 0x20000000000ull)) return true;         // Rapid Fire + Quick Shots
                    if (flagPair(0x4ull, 0x4000ull)) return true;                 // Serpent Sting + trap effect
                    if (flagPair(0x10000ull, 0x4ull)) return true;                // Wyvern Sting DoT + trap effect
                    if (a.icon == 1680 && b.icon == 1680) return true;            // Bestial Wrath
                    break;
                case 10:  // paladin
                    if (a.icon == 1487 && b.icon == 1487) return true;            // Concentration Aura + Improved / Aura Mastery
                    break;
                case 11:  // shaman
                    if (a.icon == 220 && b.icon == 220 && !(a.familyFlags & b.familyFlags)) return true;   // Windfury Weapon ranks/forms
                    break;
                default: break;
            }
            return false;
        };
        std::vector<int> removeIdx;
        bool reject = false;
        for (int i = 0; i < ts.auraCount && !reject; ++i) {
            const EAura& ea = ts.auras[i];
            const SpellInfo* os = data_->spellInfo(ea.spell);
            if (!os) continue;
            if (ea.spell == s.id) {
                if (ea.caster == caster.guid) continue;                                // refresh / stack below
                if (s.attrEx & (ATTREX_CHANNELED_1 | ATTREX_CHANNELED_2)) continue;    // two casters may channel
                // an area-party copy on someone else: the first caster's copy wins and a second
                // caster's identical aura is not applied at all (AreaAura::Update), instead of the
                // two casters re-attributing it to each other every refresh tick. The caster's own
                // copy still replaces a foreign one (a direct cast, AddSpellAuraHolder).
                if (hasAreaParty(s) && &target != &caster) { reject = true; break; }
                // DoTs/HoTs of the same spell from different casters coexist, except HoTs (one per chain
                // per target in 1.x) and Blessing of Light; anything else is single per target
                bool periodicOnly = true;
                for (int j = 0; j < 3; ++j)
                    if ((s.effect[j] == E_APPLY_AURA || s.effect[j] == E_AREA_AURA_PARTY || s.effect[j] == 119) &&
                        !(s.aura[j] == 4 || s.aura[j] == 3 || s.aura[j] == 89 || s.aura[j] == 53 || s.aura[j] == 8 ||
                          s.aura[j] == 20 || s.aura[j] == 64 || s.aura[j] == 21 || s.aura[j] == 162 || s.aura[j] == 86))
                        periodicOnly = false;
                const bool blessingOfLight = s.id == 19977 || s.id == 19978 || s.id == 19979 || s.id == 25890;
                if (hot || blessingOfLight || !periodicOnly) removeIdx.push_back(i);
                continue;
            }
            bool triggered = false;                                                    // a proc aura never removes its parent
            for (int j = 0; j < 3; ++j)
                if (s.triggerSpell[j] == ea.spell || os->triggerSpell[j] == s.id) triggered = true;
            if (triggered) continue;
            if (stackException(s, *os)) continue;   // remainders 12: upstream's hardcoded allow-stack pairs
            // an existing passive/hidden aura (RemoveNoStackAurasDueToAuraHolder's early check, keyed on
            // the spell's attributes - a party copy of a passive spell is not passive-flagged): only a
            // rank of its own chain conflicts, only from the same caster or when either side is
            // area-party; weaker refused, stronger/equal replaces. Anything else coexists with it.
            if (os->attributes & (ATTR_PASSIVE | ATTR_HIDDEN)) {
                if (ea.caster != caster.guid && !hasAreaParty(s) && !hasAreaParty(*os)) continue;
                if (!rankLike(s, *os)) continue;
                if (compareRanks(s, *os) < 0) { reject = true; break; }
                removeIdx.push_back(i);
                continue;
            }
            if (ea.passive) continue;   // a locally passive-flagged equip/set aura whose spell is not passive
            // pack2: SpellMgr::CheckSpellGroupStackRules (Unit::RemoveNoStackAurasDueToAuraHolder
            // asks it before the spell specifics). Both spells resolve to their first chain rank;
            // the same chain is DEFAULT there (rank rules below own it). Common groups in group-id
            // order, the first non-default rule wins. Exclusive removes the old aura whoever cast
            // it; a powerful chain refuses the new aura when the old spell sits later in the group
            // (IsMorePowerfulSpell), else removes the old one.
            if (!data_->spellGroups.empty()) {
                const uint32_t firstNew = chainFirst(s.id) ? chainFirst(s.id) : s.id;
                const uint32_t firstOld = chainFirst(ea.spell) ? chainFirst(ea.spell) : ea.spell;
                if (firstNew != firstOld) {
                    auto git = data_->spellGroups.find(firstNew);
                    auto goit = data_->spellGroups.find(firstOld);
                    if (git != data_->spellGroups.end() && goit != data_->spellGroups.end()) {
                        const SpellGroupMember* best = nullptr;
                        const SpellGroupMember* bestOld = nullptr;
                        for (const SpellGroupMember& gm : git->second)
                            for (const SpellGroupMember& om : goit->second)
                                if (gm.group == om.group && gm.rule && (!best || gm.group < best->group)) { best = &gm; bestOld = &om; }
                        if (best) {
                            if (best->rule == 3 && bestOld->order > best->order) { reject = true; break; }
                            removeIdx.push_back(i);
                            continue;
                        }
                    }
                }
            }
            const Spec ospec = specific(*os);
            const bool sameChain = rankLike(s, *os);   // ranks of one spell (chain or generic rank shape)
            // a new passive aura against a non-passive one: IsNoStackSpellDueToSpell always allows the
            // pair, so only its own chain's ranks (and the spell-group rules above) conflict
            if (newPassive && !sameChain) continue;
            bool conflict = false;
            if (spec != SP_NONE && ospec != SP_NONE) {
                const bool foodKind = spec == SP_FOOD || spec == SP_DRINK || spec == SP_FOOD_DRINK;
                const bool ofoodKind = ospec == SP_FOOD || ospec == SP_DRINK || ospec == SP_FOOD_DRINK;
                if (foodKind && ofoodKind)
                    conflict = spec == SP_FOOD_DRINK || ospec == SP_FOOD_DRINK || spec == ospec;
                else if (spec == ospec) {
                    switch (spec) {
                        case SP_SEAL: case SP_MAGE_ARMOR: case SP_WARLOCK_ARMOR: case SP_ELEM_SHIELD:
                        case SP_POLY: case SP_WELLFED: case SP_SNARE: case SP_NEG_HASTE: case SP_FLASK:
                            conflict = true; break;                                    // one per target, any caster
                        case SP_CURSE: case SP_BLESSING: case SP_JUDGEMENT: case SP_ASPECT:
                            conflict = ea.caster == caster.guid || sameChain; break;   // one per caster; same spell/rank strongest only
                        default:                                                       // sting, shout: one per caster
                            conflict = ea.caster == caster.guid; break;
                    }
                }
            }
            if (!conflict && hot && sameChain) conflict = true;                        // one HoT chain per target
            if (!conflict && !(dot && ea.caster != caster.guid && sameChain)) {        // DoT ranks from other casters coexist
                if (sameChain) conflict = true;
                else if (s.icon > 1 && s.icon == os->icon && s.family == os->family && s.visual == os->visual &&
                         s.icon != 516 && isPositiveSpell(s) == isPositiveSpell(*os)) {
                    bool modifier = false;
                    for (int j = 0; j < 3; ++j)
                        if (s.aura[j] == 107 || s.aura[j] == 108 || os->aura[j] == 107 || os->aura[j] == 108) modifier = true;
                    conflict = !modifier;
                } else if (s.family && s.family == os->family && s.family != 13 &&
                           isPositiveSpell(s) == isPositiveSpell(*os)) {
                    bool same = true, dummyOnly = true;
                    for (int j = 0; j < 3; ++j) {
                        if (s.effect[j] != os->effect[j] || s.itemType[j] != os->itemType[j] ||
                            s.miscValue[j] != os->miscValue[j] || s.aura[j] != os->aura[j]) same = false;
                        if (s.effect[j] && s.effect[j] != E_DUMMY && s.aura[j] != A_DUMMY) dummyOnly = false;
                    }
                    conflict = same && !dummyOnly;
                }
            }
            if (!conflict) continue;
            // a weaker rank (or weaker snare/armor of the same kind) does not overwrite a stronger aura:
            // "a more powerful spell is already active". Different spells of an exclusive group (a new
            // curse, blessing, seal, sting) simply replace the caster's old one.
            // (different armors/shields of one kind replace by the player's choice; only their own ranks protect)
            const bool protect = sameChain || hot || spec == SP_SNARE || spec == SP_NEG_HASTE;
            if (protect) {
                int32_t strength = compareRanks(s, *os);
                if (spec == SP_SNARE || spec == SP_NEG_HASTE) {                        // compare the slow itself
                    auto slowOf = [](const SpellInfo& x) {
                        for (int j = 0; j < 3; ++j)
                            if (x.aura[j] == A_DECREASE_SPEED || x.aura[j] == A_MELEE_HASTE) return -(x.basePoints[j] + (int32_t)x.baseDice[j]);
                        return 0;
                    };
                    strength = slowOf(s) - slowOf(*os);
                }
                if (strength < 0) { reject = true; break; }
            }
            removeIdx.push_back(i);
        }
        if (reject) return;
        for (auto it = removeIdx.rbegin(); it != removeIdx.rend(); ++it) removeEngineAura(target, *it, false, nowMs);
    }
    if (drGroup && drCounts && !drCounted) {   // F9: this application counts toward the next one's level
        ts.drLevel[drGroup] = (uint8_t)std::min(3, drLevelUsed + 1);
        ts.drStampSpell = s.id; ts.drStampCaster = caster.guid; ts.drStampMs = nowMs;
        ts.drStampGroup = drGroup; ts.drStampLevel = drLevelUsed;
    }
    // the same spell from the same caster: refresh (and stack up to stackAmount)
    int idx = -1;
    for (int i = 0; i < ts.auraCount; ++i)
        if (ts.auras[i].spell == s.id && (ts.auras[i].caster == caster.guid || isPositiveSpell(s))) idx = i;
    // a lower rank of the same spell from another source is replaced by the new one (no stacking of ranks)
    if (idx < 0) {
        auto ch = data_->spellChain.find(s.id);
        const uint32_t first = ch != data_->spellChain.end() ? ch->second.first : 0;
        if (first)
            for (int i = 0; i < ts.auraCount; ++i) {
                auto c2 = data_->spellChain.find(ts.auras[i].spell);
                if (c2 != data_->spellChain.end() && c2->second.first == first && ts.auras[i].caster == caster.guid) { idx = i; break; }
            }
    }
    // a shapeshift / stance replaces the current one
    if (s.aura[k] == A_SHAPESHIFT)
        for (int i = ts.auraCount - 1; i >= 0; --i)
            for (int j = 0; j < 3; ++j)
                if ((ts.auras[i].effMask & (1 << j)) && ts.auras[i].type[j] == A_SHAPESHIFT && ts.auras[i].spell != s.id) {
                    removeEngineAura(target, i, false, nowMs);
                    j = 3;
                }
    // batch L: SPELL_SPECIFIC_TRACKER - one tracking at a time (Find Herbs, Find Minerals, Track Beasts ...)
    if (s.aura[k] == 44 || s.aura[k] == 45 || s.aura[k] == 151)
        for (int i = ts.auraCount - 1; i >= 0; --i)
            for (int j = 0; j < 3; ++j)
                if ((ts.auras[i].effMask & (1 << j)) && (ts.auras[i].type[j] == 44 || ts.auras[i].type[j] == 45 || ts.auras[i].type[j] == 151) && ts.auras[i].spell != s.id) {
                    removeEngineAura(target, i, false, nowMs);
                    j = 3;
                }
    // (parity pass, vMaNGOS Spell::cast: an aura that needs sitting - food, drink - sits the caster down)
    if ((s.auraInterruptFlags & 0x40000u) && &target == &caster && target.standState != 1 && target.standState != 3) setStandState(target, 1);
    bool freshAura = false;   // F8: a new holder, not a refresh (the visible-slot limit is checked on add)
    if (idx < 0) {
        if (ts.auraCount >= UnitSpellState::kMaxAuras) return;
        freshAura = true;
        idx = ts.auraCount++;
        EAura a;
        a.spell = s.id;
        a.caster = caster.guid;
        a.positive = isPositiveSpell(s);
        a.startMs = nowMs;
        a.casterLevel = caster.level;
        ts.auras[idx] = a;
        if (drGroup) ++ts.drActive[drGroup];   // F9: an aura of the group is up (the reset clock waits for it)
    } else if (ts.auras[idx].spell != s.id) {
        freshAura = true;
        if (ts.auras[idx].drGroup) {   // F9: the replaced aura leaves its group
            const uint8_t og = ts.auras[idx].drGroup;
            if (ts.drActive[og] && --ts.drActive[og] == 0) ts.drResetMs[og] = nowMs + 15000;
        }
        ts.auras[idx] = EAura();
        if (drGroup) ++ts.drActive[drGroup];
        ts.auras[idx].spell = s.id;
        ts.auras[idx].caster = caster.guid;
        ts.auras[idx].positive = isPositiveSpell(s);
        ts.auras[idx].startMs = nowMs;
    } else if (s.stackAmount > 1 && ts.auras[idx].stacks < s.stackAmount && ts.auras[idx].startMs != nowMs) {
        ++ts.auras[idx].stacks;
    }
    EAura& a = ts.auras[idx];
    if (freshAura) a.triggered = triggeredByAura;
    if (drGroup) { a.drGroup = drGroup; a.drLevel = drCuts ? drLevelUsed : 0; }   // F9: the group holds the reset clock either way; only a cutting cast shortens
    a.effMask |= (uint8_t)(1 << k);
    a.type[k] = (uint16_t)s.aura[k];
    a.misc[k] = s.miscValue[k];
    // the amount: absorbs and periodic effects get the caster's bonus (coefficients from vMaNGOS)
    int32_t v = value;
    const bool ignite = s.family == 3 && (s.familyFlags & 0x08000000ull);   // CF_MAGE_IGNITE: its damage already includes the modifiers
    if (const UnitSpellState* cs = ignite ? nullptr : spellStateIf(caster)) {
        const uint8_t sch = (uint8_t)std::min<uint32_t>(s.school, 6);
        if (s.aura[k] == A_PERIODIC_DAMAGE || s.aura[k] == A_PERIODIC_LEECH) v += (int32_t)(cs->dmgDone[sch] * std::max(0.0f, data_->bonusCoefficient(s, k)));
        if (s.aura[k] == A_PERIODIC_HEAL || s.aura[k] == A_SCHOOL_ABSORB) v += (int32_t)(cs->healDone * std::max(0.0f, data_->bonusCoefficient(s, k)));
    }
    if (!ignite && (s.aura[k] == A_PERIODIC_DAMAGE || s.aura[k] == A_PERIODIC_LEECH || s.aura[k] == A_PERIODIC_HEAL)) {
        v = (int32_t)applySpellMod(caster, s, 0, (float)v);    // SPELLMOD_DAMAGE
        v = (int32_t)applySpellMod(caster, s, 22, (float)v);   // SPELLMOD_DOT
    }
    a.amount[k] = v;
    a.period[k] = s.amplitude[k];
    if (a.period[k]) a.period[k] = (uint32_t)std::max(1.0f, applySpellMod(caster, s, 19, (float)a.period[k]));   // SPELLMOD_ACTIVATION_TIME (Improved Fire Totems: the Fire Nova Totem's period)
    if (s.id == 16336 && k == 0 && s.aura[k] == A_DUMMY) a.period[k] = 5000;   // HauntingPhantomsScript::OnBeforeApply: SetPeriodicTimer(5 s)
    a.nextTick[k] = a.period[k] ? nowMs + a.period[k] : 0;
    int32_t dur = data_->durationMs(s, caster.level);
    if (dur > 0 && curCombo_ && usesComboPoints(s)) {   // Unit::CalculateSpellDuration: the combo points stretch it up to the maximum (Rupture, Kidney Shot, Slice and Dice ...)
        auto row = data_->durations.find(s.durationIndex);
        if (row != data_->durations.end() && row->second.maximum > dur) dur += (int32_t)((row->second.maximum - dur) * curCombo_ / 5);
    }
    if (dur > 0) dur = (int32_t)applySpellMod(caster, s, 1, (float)dur);   // SPELLMOD_DURATION
    if (dur > 0 && a.drGroup) {   // F9: full, half, quarter, immune (immune returned above)
        static const float kDrRate[4] = {1.0f, 0.5f, 0.25f, 0.0f};
        dur = (int32_t)(dur * kDrRate[std::min<uint8_t>(a.drLevel, 3)]);
    }
    a.durationMs = dur > 0 ? (uint32_t)dur : 0;
    a.endMs = dur > 0 ? nowMs + (uint32_t)dur : 0;
    if (s.procCharges) a.charges = (int16_t)std::max(0.0f, applySpellMod(caster, s, 4, (float)s.procCharges));   // SPELLMOD_CHARGES (Improved Shield Block)
    // HandleWaterBreathing / HandleModWaterBreathing: the stored breath multiplier, in
    // handler order (a MOD aura gained under Water Breathing restarts the bar)
    if (s.aura[k] == 82 || s.aura[k] == 155) breathAuraChanged(target, (uint16_t)s.aura[k], true);
    // states and forms take effect at once
    if (s.aura[k] == A_STUN || s.aura[k] == A_ROOT) target.moving = false;
    if ((s.aura[k] == A_STUN || s.aura[k] == A_FEAR || s.aura[k] == A_CONFUSE) && target.castSpell) cancelCast(target, 100, nowMs);
    if (s.aura[k] == A_STUN && target.objType == 3) target.stunnedUntilMs = a.endMs ? a.endMs : nowMs + 3000;
    if (s.aura[k] == 66) {   // SPELL_AURA_FEIGN_DEATH: the enemies let go and lose interest, the unit lies down
        dropAggroOn(target);
        if (target.self || target.bot) { stopAttack(target, nowMs); setStandState(target, 7); }
    }
    if (s.aura[k] == 77 && s.miscValue[k] > 0) {   // MECHANIC_IMMUNITY: what it makes immune and is already on the target goes (Cat Form frees from roots and snares)
        for (int i = ts.auraCount - 1; i >= 0; --i) {
            if (ts.auras[i].spell == s.id) continue;
            const SpellInfo* os = data_->spellInfo(ts.auras[i].spell);
            if (!os || isPositiveSpell(*os) || ts.auras[i].passive) continue;
            bool hit = os->mechanic == (uint32_t)s.miscValue[k];
            for (int j = 0; j < 3 && !hit; ++j) hit = (ts.auras[i].effMask & (1 << j)) && os->effMechanic[j] == (uint32_t)s.miscValue[k];
            if (hit) removeEngineAura(target, i, false, nowMs);
        }
    }
    if (s.aura[k] == A_TAUNT && target.objType == 3) tauntApply(target, caster);   // (exact: the taunter's threat is lifted to the victim's while it lasts)
    if ((s.aura[k] == 1 || s.aura[k] == 128) && caster.self) { farsightSpell_ = s.id; setFarsight(target.guid); }   // BIND_SIGHT (Mind Vision) / MOD_POSSESS_PET (Eyes of the Beast)
    // MOD_CHARM / MOD_POSSESS, and AOE_CHARM (177) for the one spell vMaNGOS routes to
    // HandleModCharm, Chains of Kel'Thuzad (28410) - the only 177 in the pack; HandleAuraAoeCharm
    // does nothing for any other spell, and neither do we
    if ((s.aura[k] == 6 || s.aura[k] == 2 || (s.aura[k] == 177 && s.id == 28410)) && target.objType == 3) charmApplied(caster, target, nowMs);
    if (caster.self && target.objType == 3 && ((s.aura[k] == 2 && target.charmedBy == caster.guid) || (s.aura[k] == 128 && target.petOwner == caster.guid))) { farsightSpell_ = s.id; setSteered(target.guid); }   // MOD_POSSESS / MOD_POSSESS_PET: the client moves it   // batch C2: MOD_CHARM / MOD_POSSESS (Mind Control)
    if (s.aura[k] == 128 && target.petOwner == caster.guid) {
        // Player::ModPossessPet (apply): the pet stops where it is, its return/follow
        // movement is cleared (the command state and a stay spot stand, so on release it
        // goes back to them), and UNIT_FLAG_POSSESSED marks it as remotely controlled.
        // Its victim stands: PetAI's possessed part keeps swinging at it in reach.
        target.moving = false;
        target.petReturning = target.petCommandFollow = false;
        if (!(target.unitFlags & 0x01000000u)) {
            target.unitFlags |= 0x01000000u;   // UNIT_FLAG_POSSESSED
            emit(SimEvent::UnitField, target.guid, 0, 46, (int32_t)(target.unitFlags | 0x8u), 0, 0);   // + PLAYER_CONTROLLED, as its create block sends
        }
    }
    if (s.aura[k] == A_MOUNTED) removeAurasByInterrupt(target, 0x20000u, s.id);          // Unit::Mount: MOUNT_CANCELS
    if (s.aura[k] == A_SHAPESHIFT) removeAurasByInterrupt(target, 0x8000u, s.id);        // SHAPESHIFTING_CANCELS
    if (s.aura[k] == 16 || s.aura[k] == 18) removeAurasByInterrupt(target, 0x100000u, s.id);   // MOD_STEALTH / MOD_INVISIBILITY: STEALTH_INVIS_CANCELS
    if ((s.aura[k] == 39 && (target.self || target.bot) && !target.charmedBy && spellIsPositive(s)) || s.aura[k] == 93)   // SCHOOL_IMMUNITY (positive,
        removeAurasByInterrupt(target, 0x200000u, s.id);                                // a player's) / MOD_UNATTACKABLE: INVULNERABILITY_BUFF_CANCELS
    if (s.aura[k] == A_SHAPESHIFT) formBoosts(target, (uint8_t)s.miscValue[k], true, nowMs);
    // vMaNGOS SpellAuraHolder::CalculateHeartBeat (PvE): a heartbeat-resist spell
    // (SPELL_ATTR_HEARTBEAT_RESIST) lasting over 10 s on a creature re-rolls its hit
    // chance every 5 s and breaks early on a miss - Mind Control and Polymorph do not
    // simply run their full duration on a higher-level mob. Fear / root / pacify-silence /
    // confuse auras are exempt (IsPvEHeartBeat); permanent and positive auras never roll.
    a.heartbeatMs = 0;
    if (target.objType == 3 && !a.positive && a.durationMs > 10000 &&
        (s.attributes & 0x40000000u) && caster.guid != target.guid) {
        bool exempt = false;
        for (int j = 0; j < 3; ++j)
            if (s.effect[j] == E_APPLY_AURA &&
                (s.aura[j] == A_FEAR || s.aura[j] == A_ROOT || s.aura[j] == A_PACIFY_SILENCE || s.aura[j] == A_CONFUSE))
                exempt = true;
        if (!exempt) {
            a.heartbeatMs = nowMs + 5000;
            a.heartbeatHit = magicSpellHitChance(caster, s, target, true);
        }
    }
    ts.auraFieldsDirty = true;
    if (target.self || spellState_.count(target.guid)) recalcStats(target);
    if (s.id == 5229 && k == 0) castSpell(caster, 25503, target.guid, nullptr, nowMs, true, 0);   // Enrage (bear): the armor it costs
    emit(SimEvent::AuraApplied, target.guid, caster.guid, s.id, (int32_t)a.durationMs, (uint8_t)s.school, 0xFF);   // 0xFF: the engine's

    // parity audit F8: visible buff/debuff slot limits (vMaNGOS Unit::AddSpellAuraHolder's
    // debuff-limit check, SpellAuraHolder::CalculateForBuffLimit / CalculateForDebuffLimit,
    // RemoveAuraDueToVisibleSlotLimit). The display already capped at 32 buff / 16 debuff
    // slots, but every aura beyond that stayed up and kept working; upstream the least
    // important visible aura of that kind is removed instead (lowest category, oldest of
    // those), and if that is the new aura itself it simply does not take. Hidden and
    // passive auras take no slot and do not count. Checked once, on the spell's last aura
    // effect, and only for a fresh aura - a refresh changes no count.
    if (freshAura && data_) {
        bool lastAuraEffect = true;
        for (int j = k + 1; j < 3; ++j)
            if (s.effect[j] == E_APPLY_AURA || s.effect[j] == E_AREA_AURA_PARTY || s.effect[j] == 119) lastAuraEffect = false;
        auto visible = [&](const EAura& x) {
            const SpellInfo* si = data_->spellInfo(x.spell);
            if (x.passive || !si || (si->attributes & ATTR_HIDDEN)) return false;
            // a passive applied to oneself (talent/equip, marked passive just after this
            // returns) takes no slot; an area-party passive on someone else does
            if ((si->attributes & ATTR_PASSIVE) && x.caster == target.guid) {
                bool areaParty = false;
                for (int j = 0; j < 3; ++j) areaParty = areaParty || si->effect[j] == E_AREA_AURA_PARTY;
                if (!areaParty) return false;
            }
            return true;
        };
        // the aura just applied (it may have shifted if a form boost removed another)
        int mine = -1;
        for (int i = 0; i < ts.auraCount; ++i)
            if (ts.auras[i].spell == s.id && ts.auras[i].caster == caster.guid) mine = i;
        if (lastAuraEffect && mine >= 0 && visible(ts.auras[mine])) {
            const bool positive = ts.auras[mine].positive;
            const int limit = positive ? 32 : 16;   // MAX_POSITIVE_AURAS; DebuffLimit 16 from patch 1.7
            int count = 0;
            for (int i = 0; i < ts.auraCount; ++i)
                if (visible(ts.auras[i]) && ts.auras[i].positive == positive) ++count;
            if (count > limit) {
                auto score = [&](const EAura& x) -> int {
                    const SpellInfo* si = data_->spellInfo(x.spell);
                    if (!si) return 0;
                    if (positive) {
                        // CalculateForBuffLimit (the cast-item tier, 1, is not tracked here)
                        if (!x.endMs) return 3;
                        if (x.caster != target.guid) return 2;
                        return 0;
                    }
                    // CalculateForDebuffLimit: family categories first
                    const uint64_t ff = si->familyFlags;
                    auto fam = [&](uint32_t family, int bit) { return si->family == family && (ff & (1ull << bit)); };
                    if (fam(8, 3)) return 1;                                            // Gouge
                    if (fam(8, 8) || fam(8, 20) || fam(4, 5) || fam(7, 12) || fam(7, 23)) return 2;   // Garrote/Rupture/Rend/Rake/Rip
                    if (fam(4, 1) || fam(8, 21) || fam(7, 13) || fam(8, 19) || fam(4, 14) ||
                        fam(4, 7) || fam(8, 25) || fam(4, 27) || fam(4, 25)) return 3;  // Hamstring/Kidney/Bash/Expose/Sunder/Thunder Clap/Hemorrhage/Mocking/Mortal
                    if (fam(4, 17) || fam(7, 3)) return 4;                              // Demoralizing Shout/Roar
                    // then the first-rank table
            static constexpr uint32_t kCat0[] = {118, 133, 339, 605, 710, 1604, 2094, 2908, 3355, 3409, 3600, 4066,
4067, 4069, 4507, 5246, 5484, 5530, 6358, 6770, 6788, 8034, 8056, 8122,
9672, 11201, 11366, 12328, 12421, 12562, 12721, 13237, 13318, 13327, 13526, 13747,
13752, 13808, 14251, 14308, 14309, 14914, 15235, 15487, 16406, 16454, 17153, 17196,
17407, 17483, 17484, 17504, 17511, 18075, 18093, 18118, 18202, 18223, 18798, 19229,
19410, 19755, 19784, 19872, 19970, 19971, 19972, 19973, 19974, 19975, 20066, 20586,
21151, 21159, 21162, 24375, 24388, 24394,};
            static constexpr uint32_t kCat1[] = {453, 1714, 1833, 2096, 2974, 3043, 5917, 7922, 9658, 10578, 11103, 11113,
16413, 16415, 17330, 17506, 17639, 18289, 18425, 18469, 18498, 19821, 20184, 20511,
22639, 23023, 28272,};
            static constexpr uint32_t kCat2[] = {67, 172, 348, 589, 702, 980, 1978, 2818, 2943, 2944, 8050, 8921,
9035, 11374, 12579, 12654, 12766, 13003, 13797, 15258, 16528, 16928, 17315, 17877,
18265, 19249, 19251, 19252, 19253, 19254, 21992, 23415, 23577, 23605, 24640, 26017,
26018,};
            static constexpr uint32_t kCat3[] = {10, 116, 120, 122, 355, 603, 676, 689, 704, 770, 853, 1120,
1130, 1161, 1490, 1510, 1543, 2120, 2637, 2855, 3034, 4068, 5116, 5138,
5209, 5570, 5740, 5760, 5782, 6789, 8692, 10797, 11071, 11398, 12323, 12543,
12798, 12809, 13218, 13810, 13812, 15268, 15286, 15407, 16857, 16914, 16922, 17364,
17794, 17862, 18656, 19185, 19503, 19675, 19769, 20006, 20116, 20185, 20186, 20188,
20253, 20300, 20301, 20302, 20303, 20344, 20345, 20346, 20354, 20355, 20549, 20614,
20615, 21152, 21183, 22959, 23454, 23694, 24423, 25999, 26573,};
            static constexpr uint32_t kCat4[] = {6136, 6795, 7321, 16597, 17331, 20005, 24322, 24323, 25177, 25178, 25180, 25181,
25183, 27648, 28732,};
                    const auto chain = data_->spellChain.find(si->id);
                    const uint32_t first = chain != data_->spellChain.end() && chain->second.first ? chain->second.first : si->id;
                    auto inCat = [&](const uint32_t* ids, size_t n) {
                        return std::binary_search(ids, ids + n, first);
                    };
                    if (inCat(kCat0, sizeof(kCat0) / sizeof(uint32_t))) return 0;
                    if (inCat(kCat1, sizeof(kCat1) / sizeof(uint32_t))) return 1;
                    if (inCat(kCat2, sizeof(kCat2) / sizeof(uint32_t))) return 2;
                    if (inCat(kCat3, sizeof(kCat3) / sizeof(uint32_t))) return 3;
                    if (inCat(kCat4, sizeof(kCat4) / sizeof(uint32_t))) return 4;
                    // then by aura type
                    int best = 0;
                    for (int j = 0; j < 3; ++j) {
                        const uint32_t at = si->aura[j];
                        if (!at) continue;
                        if (at == 127) return 3;                                        // RANGED_ATTACK_POWER_ATTACKER_BONUS
                        if (at == A_DUMMY && si->visual == 3582 && si->icon == 150) return 3;   // Vampiric Embrace
                        int cur = 0;
                        switch (at) {
                            case 11: case 10: case 6: case A_FEAR: case A_CONFUSE: case 2: case A_STUN:
                                cur = 4; break;                                         // taunt/threat/charm/fear/confuse/possess/stun
                            case 22: case 75: case 68: case 67: case 87: case 92: case 179:
                            case A_MELEE_HASTE: case A_ATTACK_POWER: case A_DAMAGE_DONE:
                            case A_DAMAGE_TAKEN: case A_HEALING_PCT:
                                cur = 3; break;
                            case A_PERIODIC_DAMAGE: case A_PERIODIC_DAMAGE_PCT: case A_PERIODIC_LEECH:
                                cur = 1; break;
                            default: break;
                        }
                        if (cur > best) best = cur;
                    }
                    if (x.triggered) best = best > 2 ? 2 : 0;
                    else if ((si->attrEx & (ATTREX_CHANNELED_1 | ATTREX_CHANNELED_2)) && best < 1) best = 1;
                    return best;
                };
                int useless = -1, uselessScore = 0;
                for (int i = 0; i < ts.auraCount; ++i) {
                    const EAura& x = ts.auras[i];
                    if (!visible(x) || x.positive != positive) continue;
                    const int sc = score(x);
                    // IsMoreImportantVisualAuraThan: higher category, then later applied;
                    // the victim is the least important (lowest category, oldest)
                    if (useless < 0 || uselessScore > sc ||
                        (uselessScore == sc && ts.auras[useless].startMs > x.startMs)) {
                        useless = i; uselessScore = sc;
                    }
                }
                if (useless >= 0) removeEngineAura(target, useless, false, nowMs);
            }
        }
    }
}


// vMaNGOS Aura::HandleShapeshiftBoosts: a form brings its own passive spells with it (Bear Form: +armor, +health, +attack power;
// Cat Form: attack power and a threat; the warrior stances: the damage and threat they trade, Berserker's crit ...), gone with it
void World::formBoosts(Entity& e, uint8_t form, bool apply, uint32_t nowMs) {
    uint32_t ids[2] = {0, 0};
    switch (form) {
        case 1: ids[0] = 3025; break;                    // FORM_CAT (Heart of the Wild's 24900 / 24899 are added in formBoosts)
        case 2: ids[0] = 5420; break;                    // FORM_TREE
        case 3: ids[0] = 5419; break;                    // FORM_TRAVEL
        case 4: ids[0] = 5421; break;                    // FORM_AQUA
        case 5: ids[0] = 1178; ids[1] = 21178; break;    // FORM_BEAR
        case 8: ids[0] = 9635; ids[1] = 21178; break;    // FORM_DIREBEAR
        case 17: ids[0] = 21156; break;                  // FORM_BATTLESTANCE
        case 18: ids[0] = 7376; break;                   // FORM_DEFENSIVESTANCE
        case 19: ids[0] = 7381; break;                   // FORM_BERSERKERSTANCE
        case 31: ids[0] = 24905; break;                  // FORM_MOONKIN
        case 32: ids[0] = 27792; ids[1] = 27795; break;  // FORM_SPIRITOFREDEMPTION: rooted, pacified, no costs
        default: return;
    }
    if (!apply && (form == 1 || form == 5 || form == 8)) removeSpellAura(e, form == 1 ? 24900u : 24899u, e.guid);
    for (uint32_t id : ids) {
        if (!id) continue;
        const SpellInfo* bs = data_ ? data_->spellInfo(id) : nullptr;
        if (!bs) continue;
        if (!apply) { removeSpellAura(e, id, e.guid); continue; }
        for (int k = 0; k < 3; ++k)
            if (bs->effect[k] == E_APPLY_AURA) addEngineAura(e, e, *bs, k, effectValue(e, *bs, k, 0), nowMs, false, false);
    }
    if (apply && (form == 1 || form == 5 || form == 8) && (e.self || e.bot)) {   // Heart of the Wild (icon 240, +intellect %): the form's own effect with the talent's percent
        const uint32_t hotw = form == 1 ? 24900u : 24899u;
        UnitSpellState& hs = spellState(e);
        int32_t mod = 0;
        for (int i = 0; i < hs.auraCount && !mod; ++i) {
            const SpellInfo* os = data_ ? data_->spellInfo(hs.auras[i].spell) : nullptr;
            if (!os || os->icon != 240) continue;
            for (int j = 0; j < 3; ++j) if ((hs.auras[i].effMask & (1 << j)) && hs.auras[i].type[j] == 137 && hs.auras[i].misc[j] == 3) mod = hs.auras[i].amount[j];
        }
        if (mod)
            if (const SpellInfo* hb = data_ ? data_->spellInfo(hotw) : nullptr)
                for (int k = 0; k < 3; ++k)
                    if (hb->effect[k] == E_APPLY_AURA) { addEngineAura(e, e, *hb, k, mod, nowMs, false, false); break; }   // (CastCustomSpell: the talent's amount on the first effect)
    }
    if (!apply) return;
    UnitSpellState& st = spellState(e);
    recalcStats(e);   // (the form's power type is in place before the energy / rage below)
    const bool druidForm = form == 1 || form == 2 || form == 3 || form == 4 || form == 5 || form == 8 || form == 31;
    if (druidForm) {   // Shapeshift Form Effect (9033): the roots and slows with a mechanic are gone
        for (int i = st.auraCount - 1; i >= 0; --i) {
            const EAura& a = st.auras[i];
            const SpellInfo* os = data_ ? data_->spellInfo(a.spell) : nullptr;
            if (!os) continue;
            bool hit = false;
            for (int j = 0; j < 3 && !hit; ++j)
                if ((a.effMask & (1 << j)) && (a.type[j] == A_ROOT || a.type[j] == A_DECREASE_SPEED) && (os->mechanic || os->effMechanic[j])) hit = true;
            if (hit) removeEngineAura(e, i, false, nowMs);
        }
    }
    if (form == 1 || form == 5 || form == 8) {   // Furor: the chance to start with 40 energy / 10 rage
        int chance = 0;
        for (int i = 0; i < st.auraCount && !chance; ++i) {
            const SpellInfo* os = data_ ? data_->spellInfo(st.auras[i].spell) : nullptr;
            if (!os || os->name != "Furor") continue;
            for (int j = 0; j < 3; ++j) if ((st.auras[i].effMask & (1 << j)) && st.auras[i].type[j] == 4) chance = st.auras[i].amount[j];
        }
        if (e.powerType == 3 && form == 1) e.power = 0;   // (SetPower(ENERGY, 0))
        if (chance > 0 && (int)rng_.below(100) + 1 <= chance)   // irand(1, 100) <= furorChance: Furor's own spells (17099 energy, 17057 rage)
            castSpell(e, form == 1 ? 17099 : 17057, e.guid, nullptr, nowMs, true);
    }
    if (form == 17 || form == 18 || form == 19) {   // Tactical Mastery (831..835): the rage a stance change keeps
        int32_t keep = 0;
        for (int i = 0; i < st.auraCount && !keep; ++i)
            for (int j = 0; j < 3; ++j)
                if ((st.auras[i].effMask & (1 << j)) && st.auras[i].type[j] == 112 && st.auras[i].misc[j] >= 831 && st.auras[i].misc[j] <= 835)
                    keep = (st.auras[i].misc[j] - 830) * 5;
        if (e.powerType == 1 && e.power > keep) { e.power = keep; emit(SimEvent::PowerChanged, e.guid, 0, 0, e.power); }
    }
}

void World::dismount(Entity& e, uint32_t nowMs) {
    if (!spellStateIf(e)) return;
    UnitSpellState& st = spellState(e);
    for (int i = st.auraCount - 1; i >= 0; --i) {
        const EAura& a = st.auras[i];
        bool m = false;
        for (int k = 0; k < 3; ++k) if ((a.effMask & (1 << k)) && a.type[k] == A_MOUNTED) m = true;
        if (m) removeEngineAura(e, i, false, nowMs);
    }
}

// Player::AddCooldown: the item's spell cooldown / category / category cooldown win over the spell's; SPELLMOD_COOLDOWN on the
// spell's own time, else on the category's; SPELL_ATTR_COOLDOWN_ON_EVENT (0x02000000: Stealth, Presence of Mind ...) holds the
// spell until its aura fades and only then starts (SMSG_COOLDOWN_EVENT)
void World::startSpellCooldown(Entity& caster, const SpellInfo& s, uint32_t castItem, uint32_t nowMs, bool permanent) {
    UnitSpellState& st = spellState(caster);
    uint32_t cat = s.category, rec = s.recoveryTime, catRec = s.categoryRecoveryTime;
    if (castItem && caster.self)
        if (const ItemStats* is = data_->itemStat(castItem))
            for (const ItemSpell& sp : is->spells)
                if (sp.spell == s.id) {
                    if (sp.category) cat = sp.category;
                    if (sp.cooldown >= 0) rec = (uint32_t)sp.cooldown;
                    if (sp.categoryCooldown >= 0) catRec = (uint32_t)sp.categoryCooldown;
                    break;
                }
    if (permanent) {
        st.cooldownEnd[s.id] = 0xFFFFFFFFu;
        if (cat && catRec) st.categoryEnd[cat] = 0xFFFFFFFFu;
        return;
    }
    if (rec) rec = (uint32_t)std::max(0.0f, applySpellMod(caster, s, 11, (float)rec));
    else if (cat && catRec) catRec = (uint32_t)std::max(0.0f, applySpellMod(caster, s, 11, (float)catRec));
    if (rec) st.cooldownEnd[s.id] = nowMs + rec;
    else st.cooldownEnd.erase(s.id);
    if (cat && catRec) st.categoryEnd[cat] = nowMs + catRec;
}

void World::releaseHeldCooldowns(Entity& e, uint32_t nowMs) {
    UnitSpellState& st = spellState(e);
    std::vector<uint32_t> held;
    for (const auto& c : st.cooldownEnd) if (c.second == 0xFFFFFFFFu) held.push_back(c.first);
    for (uint32_t id : held)
        if (const SpellInfo* gs = data_ ? data_->spellInfo(id) : nullptr) {
            startSpellCooldown(e, *gs, 0, nowMs, false);
            if (e.self) emit(SimEvent::Message, e.guid, 0, id, 0, 0, 0xE3);
        }
}

void World::removeEngineAura(Entity& e, int i, bool expired, uint32_t nowMs) {
    UnitSpellState& st = spellState(e);
    if (i < 0 || i >= st.auraCount) return;
    const EAura gone = st.auras[i];
    if (gone.drGroup && st.drActive[gone.drGroup] && --st.drActive[gone.drGroup] == 0)
        st.drResetMs[gone.drGroup] = nowMs + 15000;   // F9: the level resets 15 s after the group empties
    if (gone.drGroup && st.drStampSpell == gone.spell && st.drStampGroup == gone.drGroup)
        st.drStampSpell = 0;   // F9: that application is over; a same-millisecond reapplication counts afresh
    st.auras[i] = st.auras[st.auraCount - 1];
    st.auras[--st.auraCount] = EAura();
    for (int k = 0; k < 3; ++k)   // HandleWaterBreathing / HandleModWaterBreathing, on the way out
        if ((gone.effMask & (1 << k)) && (gone.type[k] == 82 || gone.type[k] == 155))
            breathAuraChanged(e, gone.type[k], false);
    for (int k = 0; k < 3; ++k)
        if ((gone.effMask & (1 << k)) && gone.type[k] == A_STUN && e.objType == 3) e.stunnedUntilMs = 0;
    for (int k = 0; k < 3; ++k)
        if ((gone.effMask & (1 << k)) && (gone.type[k] == 6 || gone.type[k] == 2 ||
            (gone.type[k] == 177 && gone.spell == 28410)) && e.charmedBy) charmRemoved(e, nowMs);   // batch C2: the charm ends
    for (int k = 0; k < 3; ++k)
        if ((gone.effMask & (1 << k)) && gone.type[k] == 66 && (e.self || e.bot) && e.standState == 7) setStandState(e, 0);   // feign death ends
    for (int k = 0; k < 3; ++k)
        if ((gone.effMask & (1 << k)) && gone.type[k] == 128) {
            // Player::ModPossessPet (remove): control and camera hand back at once, not a
            // tick later in steeredTick/farsightTick, the possessed flag clears and the pet
            // stops where the owner left it (PetAI then returns it per its command state)
            e.moving = false;
            if (e.unitFlags & 0x01000000u) {
                e.unitFlags &= ~0x01000000u;   // UNIT_FLAG_POSSESSED
                emit(SimEvent::UnitField, e.guid, 0, 46, (int32_t)(e.unitFlags | 0x8u), 0, 0);
            }
            if (steered_ == e.guid) steered_ = 0;
            if (farsight_ == e.guid && farsightSpell_ == gone.spell) {
                farsight_ = 0; farsightSpell_ = 0;
                if (player_) {
                    emit(SimEvent::UnitField, player_->guid, 0, 712, 0, 0, 0);   // PLAYER_FARSIGHT
                    emit(SimEvent::UnitField, player_->guid, 0, 713, 0, 0, 0);
                }
            }
        }
    // T3: the Feign Death mirror bar running out kills for real (Player::OnMirrorTimerExpirationPulse:
    // DealDamage(this, GetHealth(), ...)) - only a natural expiry, not standing up / a dispel, and
    // only if no other feign aura is still holding the bar up
    if (expired && (e.self || e.bot) && e.alive()) {
        bool feigned = false, still = false;
        for (int k = 0; k < 3; ++k) feigned = feigned || ((gone.effMask & (1 << k)) && gone.type[k] == 66);
        for (int i = 0; i < st.auraCount && !still; ++i)
            for (int k = 0; k < 3; ++k)
                still = still || ((st.auras[i].effMask & (1 << k)) && st.auras[i].type[k] == 66 && !st.auras[i].passive);
        if (feigned && !still) engineDamage(e, e, (int32_t)e.hp + 1000000, gone.spell, 0, nowMs, 0, false);
    }
    for (int k = 0; k < 3; ++k)
        if ((gone.effMask & (1 << k)) && gone.type[k] == A_MOUNTED) { removeAurasByInterrupt(e, 0x40u, gone.spell); break; }   // Unit::Unmount: DISMOUNT_CANCELS
    // an "on event" cooldown starts when its own aura leaves the caster (Spell::... AddCooldown after the aura fades)
    if (gone.caster == e.guid && data_)
        if (const SpellInfo* gs = data_->spellInfo(gone.spell); gs && (gs->attributes & 0x02000000u)) {
            auto cd = st.cooldownEnd.find(gone.spell);
            if (cd != st.cooldownEnd.end() && cd->second == 0xFFFFFFFFu) {
                bool still = false;   // (another aura of the same spell, a second effect holder, keeps it held)
                for (int o = 0; o < st.auraCount; ++o) still = still || (st.auras[o].spell == gone.spell && st.auras[o].caster == e.guid);
                if (!still) {
                    startSpellCooldown(e, *gs, 0, nowMs, false);
                    if (e.self) emit(SimEvent::Message, e.guid, 0, gone.spell, 0, 0, 0xE3);   // 0xE3: SMSG_COOLDOWN_EVENT
                }
            }
        }
    st.auraFieldsDirty = true;
    for (int k = 0; k < 3; ++k)
        if ((gone.effMask & (1 << k)) && gone.type[k] == A_SHAPESHIFT) formBoosts(e, (uint8_t)gone.misc[k], false, nowMs);
    for (int k = 0; k < 3; ++k)
        if ((gone.effMask & (1 << k)) && gone.type[k] == A_TAUNT && e.objType == 3) tauntFadeOut(e, gone.caster);
    if (gone.spell == 27827 && e.alive()) {   // Spirit of Redemption ends (SpellAuras: die at aura end): Spirit of Redemption's end, 27965, kills
        sorFinishing_ = true;
        engineDamage(e, e, (int32_t)e.hp + 1000000, 27965, 0, nowMs, 0, false);
        sorFinishing_ = false;
    }
    for (int k = 0; k < 3; ++k)   // RETAIN_COMBO_POINTS (Premeditation): when it runs out, the points it added go again (not when they were spent)
        if ((gone.effMask & (1 << k)) && gone.type[k] == 148 && expired && (e.self || e.bot)) {
            UnitSpellState& cs = spellState(e);
            if (cs.comboTarget) { cs.comboPoints = (uint8_t)std::max(0, (int)cs.comboPoints - std::max(0, gone.amount[k])); if (!cs.comboPoints) cs.comboTarget = 0; }
        }
    if (gone.spell == 5229) removeSpellAura(e, 25503, 0);   // (Enrage ends: the armor is back)
    if (gone.spell == 20578 && (gone.effMask & 1) && e.emoteState == 398) {   // CannibalizeAuraScript: the animation stops with the aura
        e.emoteState = 0;
        emit(SimEvent::UnitField, e.guid, 0, 148, 0, 0, 0);
    }
    if (gone.spell == 20580 && (gone.effMask & 1) && (e.self || e.bot)) removeSpellAura(e, 21009, 0);   // ShadowmeldAuraScript: Elusiveness goes
    if (gone.spell == 13493) {   // GDRPeriodicDamageScript: at its end (expired) the damage taken goes at the target
        auto g = gdr_.find(e.guid);
        if (g != gdr_.end()) {
            const GdrState gs = g->second;
            gdr_.erase(g);
            Entity* tg = entity(gs.target);
            if (expired && gs.dmg > 0 && tg && tg->alive()) castCustom(e, 13279, tg->guid, gs.dmg, nowMs);
        }
    }
    recalcStats(e);
    emit(SimEvent::AuraRemoved, e.guid, gone.caster, gone.spell, -1, 0, expired ? 1 : 0);   // value -1: the engine's
    {   // Wyvern Sting (HunterWyvernStingScript): when the sleep ends, however it ends, the poison starts
        const uint32_t poison = gone.spell == 19386 ? 24131 : gone.spell == 24132 ? 24134 : gone.spell == 24133 ? 24135 : 0;
        if (poison && (gone.effMask & 1)) {
            Entity* c = entity(gone.caster);
            if (c && c->alive() && e.alive() && (c->self || c->bot)) castSpell(*c, poison, e.guid, nullptr, nowMs, true, 0);
        }
    }
}

bool World::removeSpellAura(Entity& e, uint32_t spell, uint64_t caster) {
    auto it = spellState_.find(e.guid);
    if (it == spellState_.end()) return false;
    UnitSpellState& st = it->second;
    bool any = false;
    for (int i = st.auraCount - 1; i >= 0; --i)
        if (st.auras[i].spell == spell && (!caster || st.auras[i].caster == caster) && !st.auras[i].passive) {
            removeEngineAura(e, i, false, now_);
            any = true;
        }
    return any;
}

void World::engineAuraTick(Entity& e, uint32_t nowMs) {
    auto it = spellState_.find(e.guid);
    if (it == spellState_.end()) return;
    UnitSpellState& st = it->second;
    for (int i = 0; i < st.auraCount;) {
        EAura& a = st.auras[i];
        if (a.heartbeatMs && nowMs >= a.heartbeatMs) {   // PvE heartbeat resist (CalculateHeartBeat)
            if (frand(rng_) * 100.0f >= a.heartbeatHit) { removeEngineAura(e, i, false, nowMs); continue; }
            a.heartbeatMs = nowMs + 5000;
        }
        if (!a.passive && a.endMs && nowMs >= a.endMs) {
            // the last tick of a periodic aura lands at its end
            for (int k = 0; k < 3; ++k)
                if ((a.effMask & (1 << k)) && a.period[k] && a.nextTick[k] && a.nextTick[k] <= a.endMs + 50) a.nextTick[k] = nowMs;
        }
        bool removed = false;
        for (int k = 0; k < 3 && !removed; ++k) {
            if (!(a.effMask & (1 << k)) || !a.period[k] || !a.nextTick[k] || nowMs < a.nextTick[k]) continue;
            a.nextTick[k] += a.period[k];
            Entity* caster = entity(a.caster);
            Entity& src = caster ? *caster : e;
            const SpellInfo* s = data_->spellInfo(a.spell);
            const uint8_t school = s ? (uint8_t)std::min<uint32_t>(s->school, 6) : 0;
            const int32_t v = a.amount[k] * std::max<uint8_t>(1, a.stacks);
            switch (a.type[k]) {
                case A_PERIODIC_DAMAGE: {
                    int32_t dv = v;
                    if (a.spell == 13493) {   // GDRPeriodicDamageScript: only while the ray is channelled; what it took is fired at the end
                        if (st.channelSpell != 13278) dv = 0;
                        gdr_[e.guid].dmg += dv;
                    }
                    engineDamage(src, e, dv, a.spell, school, nowMs, 0, true);
                    if (s) {   // ON_DO_PERIODIC / ON_TAKE_PERIODIC procs
                        procEvent(src, &e, 0x40000, 0x1, s, v, nowMs);
                        if (e.alive() && &src != &e) procEvent(e, &src, 0x80000, 0x1, s, v, nowMs);
                    }
                    break;
                }
                case A_PERIODIC_DAMAGE_PCT:
                    engineDamage(src, e, (int32_t)e.maxHp * v / 100, a.spell, school, nowMs, 0, true);
                    break;
                case A_PERIODIC_LEECH: {
                    const int32_t before = e.hp;
                    engineDamage(src, e, v, a.spell, school, nowMs, 0, true);
                    if (caster && caster->alive()) engineHeal(*caster, *caster, std::max(0, before - e.hp), a.spell, nowMs, false, true);
                    break;
                }
                case A_PERIODIC_HEAL:
                    engineHeal(src, e, v, a.spell, nowMs, false, true);
                    break;
                case 20:   // OBS_MOD_HEALTH (Spirit Bond): a percent of the maximum
                    engineHeal(src, e, std::max(1, (int32_t)e.maxHp * v / 100), a.spell, nowMs, false, true);
                    // CannibalizeAuraScript::OnPeriodicTickEnd: the eating animation while it ticks (when the power type is the aura's misc)
                    if (a.spell == 20578 && e.alive() && (int32_t)e.powerType == a.misc[k] && e.emoteState != 398) {
                        e.emoteState = 398;   // EMOTE_STATE_CANNIBALIZE
                        emit(SimEvent::UnitField, e.guid, 0, 148, 398, 0, 0);
                    }
                    break;
                case A_PERIODIC_ENERGIZE: {
                    const int32_t pt = a.misc[k];
                    if (pt == (int32_t)e.powerType || (pt == 0 && e.powerType == 0)) {
                        e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + (e.powerType == 1 ? v / 10 : v));
                        emit(SimEvent::PowerChanged, e.guid, 0, 0, e.power);
                    }
                    break;
                }
                case A_PERIODIC_MANA_LEECH:
                    if (e.powerType == 0) {
                        const int32_t take = std::min(e.power, v);
                        e.power -= take;
                        if (caster && caster->powerType == 0) caster->power = std::min<int32_t>((int32_t)caster->maxPower, caster->power + take);
                        if (caster && take > 0 && &e != caster) {   // Improved Drain Mana (HandleAuraPeriodicDummy): shadow damage of 15 / 30 % of what was drained
                            const float pct = hasAuraFrom(*caster, 18393) ? 0.30f : hasAuraFrom(*caster, 17864) ? 0.15f : 0.0f;
                            if (pct > 0.0f) engineDamage(*caster, e, std::max(1, (int32_t)(take * pct)), 17864, 5, nowMs, 0, true);
                        }
                    }
                    break;
                case A_PERIODIC_TRIGGER: {
                    if (s && s->id == 1010 && s->triggerSpell[k] == 1010) {   // WarlockCurseOfIdiocyAuraScript::OnPeriodicTrigger
                        if (caster == &e) break;   // (not cast by the triggered auras themselves)
                        int32_t intLoss = 0, spiLoss = 0;   // stop once each of Intellect and Spirit is 90 down from the curse
                        for (int j = 0; j < st.auraCount; ++j)
                            if (st.auras[j].spell == 1010)
                                for (int m = 0; m < 3; ++m)
                                    if ((st.auras[j].effMask & (1 << m)) && st.auras[j].type[m] == 29) {
                                        const int32_t amt = st.auras[j].amount[m] * std::max<int32_t>(1, st.auras[j].stacks);
                                        if (st.auras[j].misc[m] == 3) intLoss += amt; else if (st.auras[j].misc[m] == 4) spiLoss += amt;
                                    }
                        if (intLoss <= -90 && spiLoss <= -90) break;
                    }
                    if (s && s->triggerSpell[k]) {
                        // at the aura's target for a harmful trigger, else around it (Arcane Missiles shoot at the target)
                        uint64_t tg = e.guid;
                        if (caster && caster == &e) {
                            UnitSpellState& cs = spellState(*caster);
                            tg = cs.channelTarget ? cs.channelTarget : caster->victim ? caster->victim : caster->target;
                        }
                        if (caster) { ++drAuraTriggerDepth_; castSpell(*caster, s->triggerSpell[k], tg, nullptr, nowMs, true); --drAuraTriggerDepth_; }   // Aura::TriggerSpell passes the aura (F9)
                    }
                    // HunterFrostTrapAuraScript::OnPeriodicTrigger: every tick of the Frost Trap's aura is a PROC_FLAG_ON_TRAP_ACTIVATION
                    // for the trapper (Entrapment's chance to root)
                    if (s && s->id == 13810 && caster && &e != caster) procEvent(*caster, &e, 0x200000u, 1u, s, 0, nowMs);
                    break;
                }
                case A_DUMMY:
                    // HauntingPhantomsScript::OnPeriodicDummy (Haunting Phantoms 16336): 5 % a tick, half and half
                    // a Spiteful Phantom (16334) or a Wrath Phantom (16335) at the victim
                    if (a.spell == 16336 && k == 0 && rng_.below(100) < 5) {
                        const uint32_t phantom = rng_.below(2) ? 16334 : 16335;
                        ++drAuraTriggerDepth_;
                        castSpell(e, phantom, e.guid, nullptr, nowMs, true);
                        --drAuraTriggerDepth_;
                    }
                    break;
                default:
                    break;
            }
            if (!e.alive()) return;
            if (i >= st.auraCount || &st.auras[i] != &a) removed = true;
        }
        if (removed) continue;
        if (!a.passive && a.endMs && nowMs >= a.endMs) { removeEngineAura(e, i, true, nowMs); continue; }
        ++i;
    }
}

// ---------------------------------------------------------------- the player's swing
bool World::engineMeleeSwing(Entity& a, Entity& b, uint32_t nowMs) {
    UnitSpellState& st = spellState(a);
    if (st.stunned || st.feared || st.confused || st.pacified) return true;   // no swing (but handled)
    // the extra attacks (Unit::Update): AttackerStateUpdate(extra) swings with no next-swing spell, m_extraAttacks stays set
    // for the swing (Flurry and further extra attacks fail on it), then the attack timer starts over
    if (a.extraAtk) {
        a.extraMute = true;
        meleeHit(a, b, rollMeleeDamage(a), nullptr, 0, nowMs);
        a.extraMute = false;
        if (a.extraAtk) --a.extraAtk;
        a.nextSwingMs = a.extraAtk ? nowMs : nowMs + a.attackMs;
        return true;
    }
    a.nextSwingMs = nowMs + a.attackMs;
    // UpdateMeleeAttackingState: the off hand due within 200 ms of this swing waits the 200 ms out
    if (st.offAttackMs && st.nextOffSwingMs && st.nextOffSwingMs < nowMs + 200) st.nextOffSwingMs = nowMs + 200;
    // a next-swing ability (Heroic Strike ...): costs its rage now, or a plain swing when there is not enough
    if (st.nextSwingSpell) {
        const uint32_t sid = st.nextSwingSpell;
        st.nextSwingSpell = 0;
        const SpellInfo* s = data_->spellInfo(sid);
        if (s) {
            const uint32_t cost = (uint32_t)std::max(0.0f, applySpellMod(a, *s, 14, (float)s->manaCost));
            const int32_t have = a.powerType == 1 ? a.power * 10 : a.power;
            if (have >= (int32_t)cost) {
                executeSpell(a, *s, b.guid, nullptr, nowMs, 0, false);
                return true;
            }
        }
    }
    // the attack table with weapon / defense skill (offline_talents.cpp)
    meleeHit(a, b, rollMeleeDamage(a), nullptr, 0, nowMs);
    return true;
}

// ---------------------------------------------------------------- regeneration (every 2 s, the original's tick)
void World::engineRegen(Entity& e, uint32_t nowMs) {
    UnitSpellState& st = spellState(e);
    if (nowMs < st.nextRegenMs) return;
    st.nextRegenMs = nowMs + 2000;
    if (!e.alive()) return;
    const bool combat = e.victim != 0 || nowMs - e.lastDamageMs < 5000;
    bool polyHealed = false;
    {   // IsPolymorphed: a sheep heals a tenth of its health every tick, fight or not (Player::RegenerateHealth, Creature::RegenerateHealth)
        bool poly = false;
        for (int i = 0; i < st.auraCount && !poly; ++i)
            if (const SpellInfo* ps = data_ ? data_->spellInfo(st.auras[i].spell) : nullptr)
                for (int j = 0; j < 3; ++j)
                    if ((st.auras[i].effMask & (1 << j)) && st.auras[i].type[j] == 56 && ps->name.rfind("Polymorph", 0) == 0) poly = true;
        if (poly) {
            if (e.hp < (int32_t)e.maxHp) e.hp = std::min<int32_t>((int32_t)e.maxHp, e.hp + std::max<int32_t>(1, (int32_t)e.maxHp / 10));
            polyHealed = true;
        }
    }
    if (e.self || e.bot) {   // Player::RegenerateAll / Regenerate / RegenerateHealth (vMaNGOS), one tick every 2 s
        const bool inCombat = combat || inCombatWith(e);
        const float regenCombat = auraTypeSum(e, 161);   // MOD_HEALTH_REGEN_IN_COMBAT (a flat amount a 5 s)
        if (e.powerType == 0 && e.maxPower) {
            const bool recentCast = nowMs - st.lastManaSpendMs < 5000;   // IsUnderLastManaUseEffect
            const float spirit = st.mpSpiritTick * (recentCast ? st.regenWhileCasting : 1.0f);
            const float add = spirit + (float)st.mp5Aura * 0.4f;
            if (e.power < (int32_t)e.maxPower) e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + (int32_t)std::max(0.0f, add));
        } else if (e.powerType == 3) {
            e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + (int32_t)(20.0f * st.enRegenPct));
        } else if (e.powerType == 1) {
            if (!inCombat && !st.interruptRegen && e.power > 0) e.power = std::max(0, e.power - 2);   // 20 tenths a tick
        }
        if (e.hp < (int32_t)e.maxHp && !polyHealed) {
            float add = 0.0f;
            if (!inCombat || st.regenCombatPct > 0) {
                add = st.hpSpiritTick;
                if (!inCombat) add *= st.hpRegenPct;
                else add *= st.regenCombatPct / 100.0f;
                if (e.standState != 0) add *= 1.5f;   // !IsStandingUp
                if (!inCombat) add += st.foodPerTick;
            }
            add += 2.0f * (regenCombat / 5.0f);
            add += st.hpCarry;
            st.hpCarry = add - (float)(int32_t)add;
            if (add < 0) add = 0;
            e.hp = std::min<int32_t>((int32_t)e.maxHp, e.hp + (int32_t)add);
        }
        return;
    }
    if (e.powerType == 0 && e.maxPower) {
        // the five-second rule: spirit regen stops for 5 s after mana was spent (the casting part of it goes on)
        const bool fsr = nowMs - st.lastManaSpendMs < 5000;
        float tick = (st.regenMp5 - st.mp5Aura) / 2.5f;
        if (fsr) tick *= st.regenWhileCasting;
        tick += st.mp5Aura / 2.5f;
        if (tick > 0 && e.power < (int32_t)e.maxPower) e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + std::max(1, (int32_t)tick));
    } else if (e.powerType == 3) {
        e.power = std::min<int32_t>((int32_t)e.maxPower, e.power + 20);
    } else if (e.powerType == 1) {
        if (!combat && e.power > 0) e.power = std::max(0, e.power - 2);
    }
    if (polyHealed) {
    } else if (!combat && e.hp < (int32_t)e.maxHp) {
        const int32_t tick = std::max(1, (int32_t)(st.regenHp5 / 2.5f));
        e.hp = std::min<int32_t>((int32_t)e.maxHp, e.hp + tick);
    } else if (combat && e.hp < (int32_t)e.maxHp && e.alive()) {   // MOD_HEALTH_REGEN_IN_COMBAT (Demon Armor / Skin)
        const float c = auraTypeSum(e, 161);
        if (c > 0) e.hp = std::min<int32_t>((int32_t)e.maxHp, e.hp + std::max(1, (int32_t)(c / 2.5f)));
    }
}

void World::engineCastTick(Entity& e, uint32_t nowMs) {
    UnitSpellState& st = spellState(e);
    if ((e.self || e.bot || e.petKind == 3) && e.alive()) refreshPetAuras(e, nowMs);   // (#152: totems spread their area aura)
    if (st.castSpell && nowMs >= st.castEndMs) finishSpellCast(e, nowMs);
    if (st.channelSpell && nowMs >= st.channelEndMs) {
        // batch B: a taming rod's channel ran its course (Aura::HandleAuraDummy, SPECIAL_TAMING_FLAG): the tame spell,
        // which completes "Taming the Beast"
        static const uint32_t kRod[][2] = {{19548, 19597}, {19674, 19677}, {19687, 19676}, {19688, 19678}, {19689, 19679},
                                           {19692, 19680}, {19693, 19684}, {19694, 19681}, {19696, 19682}, {19697, 19683},
                                           {19699, 19685}, {19700, 19686}};
        const uint32_t ended = st.channelSpell;
        const uint64_t on = st.channelTarget;
        st.channelSpell = 0;
        // a channel shortened by damage pushback ends before its aura's own duration:
        // Eyes of the Beast's pet aura ends with the channel, as on a cancel (above)
        if (const SpellInfo* ch = data_ ? data_->spellInfo(ended) : nullptr)
            for (int k = 0; k < 3; ++k)
                if (ch->effect[k] == E_APPLY_AURA && ch->aura[k] == 128)
                    if (Entity* pet = petOf(e)) removeSpellAura(*pet, ended, e.guid);
        for (const auto& r : kRod)
            if (r[0] == ended)
                if (Entity* t = entity(on); t && t->alive() && e.alive() && data_->spellInfo(r[1])) castSpell(e, r[1], t->guid, nullptr, nowMs, true, 0);
        emit(SimEvent::CastFailed, e.guid, 0, 0, 0, 0, 0xFF);   // reason 0xFF: the channel ended (not a failure)
    }
    // persistent areas
    for (size_t i = 0; i < st.areas.size();) {
        UnitSpellState::Area& a = st.areas[i];
        if (nowMs >= a.nextTick) {
            a.nextTick += a.period;
            const SpellInfo* s = data_->spellInfo(a.spell);
            if (s) {
                const int k = a.effect;
                for (Entity& o : pool_) {
                    if (!isEnemyOf(e, o)) continue;   // (any caster's enemies: step 6)
                    if (d2(a.x, a.y, o.x, o.y) > a.radius + o.boundingRadius) continue;
                    const int32_t v = effectValue(e, *s, k, 0) + (int32_t)(st.dmgDone[std::min<uint32_t>(s->school, 6)] * std::max(0.0f, data_->bonusCoefficient(*s, k)));
                    bool tickResisted = false;
                    if (s->aura[k] == A_PERIODIC_DAMAGE || s->aura[k] == 0) {
                        // F5: Aura::PeriodicTick rolls SpellHitResult per tick and target for a persistent
                        // area (Blizzard, Rain of Fire, Consecration ...), no reflect; a resisted tick
                        // deals nothing. Before, every tick always landed.
                        tickResisted = !forceHit_ && s->dmgClass == 1 && !(s->attrEx3 & 0x40000) &&
                                       frand(rng_) * 100.0f >= magicSpellHitChance(e, *s, o);
                        if (tickResisted)
                            emit(SimEvent::Damage, e.guid, o.guid, s->id, 0, (uint8_t)std::min<uint32_t>(s->school, 6), 0x40);   // resisted tick
                        else
                            engineDamage(e, o, v, s->id, (uint8_t)std::min<uint32_t>(s->school, 6), nowMs, 0, true);
                    }
                    else if (s->aura[k] == A_DECREASE_SPEED || s->aura[k] == A_STUN || s->aura[k] == A_ROOT)
                        addEngineAura(e, o, *s, k, v, nowMs);
                    if (!tickResisted && s->family == 3 && s->school == 4 && (s->familyFlags & 0x80) && o.alive())   // Improved Blizzard (chill rides the landed tick's proc) (class script 836 / 988 / 989): Chilled by rank
                        for (int ai = 0; ai < st.auraCount; ++ai)
                            for (int aj = 0; aj < 3; ++aj)
                                if ((st.auras[ai].effMask & (1 << aj)) && st.auras[ai].type[aj] == 112) {
                                    const int32_t m = st.auras[ai].misc[aj];
                                    const uint32_t chill = m == 836 ? 12484 : m == 988 ? 12485 : m == 989 ? 12486 : 0;
                                    if (chill) castSpell(e, chill, o.guid, nullptr, nowMs, true, 0);
                                }
                    if (o.objType == 3 && !o.victim) { o.victim = e.guid; o.target = e.guid; o.aiState = 1; addThreat(o, e.guid, v); }
                }
            }
        }
        if (nowMs >= a.endMs) { st.areas.erase(st.areas.begin() + (long)i); continue; }
        ++i;
    }
}

// ---------------------------------------------------------------- per tick
void World::engineTick(Entity& e, uint32_t nowMs) {
    tickSummonedObjects(nowMs);   // WoWVita step 4: the fishing bobber
    tickWorldTraps(nowMs);        // (the database's traps: Onyxia's eggs, the lava fissures, the campfires)
    tickGameObjects(nowMs);       // T5: auto-close/cooldown reset, consumable despawn, chest restock/partial-loot expiry
    tickInvisibility(nowMs);      // (invisible creatures: the Dungeon Set 2 ghosts, seen with the Ghost Revealer)
    farsightTick(nowMs);          // the camera spells
    if (player_ && flightActive_) tickFlight(*player_, nowMs);   // WoWVita step 5
    UnitSpellState& st = spellState(e);
    // remainders 22 (F11): sobering (Player::HandleSobering - 256 every 10 s while drunk; the
    // clock starts when the drunk value first rises, drinking more does not restart it)
    if (e.self || e.bot) {
        CharacterProfile& pr = profileOfMutable(e);
        if (pr.drunk && !st.drunkSoberMs) st.drunkSoberMs = nowMs + 10000;   // logged in drunk (save 44)
        if (pr.drunk && nowMs >= st.drunkSoberMs) {
            pr.drunk = pr.drunk <= 256 ? 0 : (uint16_t)(pr.drunk - 256);
            st.drunkSoberMs = pr.drunk ? nowMs + 10000 : 0;
            if (e.self) drunkDirty_ = true;
        }
    }
    engineAuraTick(e, nowMs);
    if (!e.alive()) {
        st.castSpell = 0;
        st.channelSpell = 0;
        st.areas.clear();
        return;
    }
    engineCastTick(e, nowMs);
    engineRegen(e, nowMs);
    for (int r = 0; r < 6; ++r)   // Unit::UpdateReactives
        if (st.reactiveEnd[r] && nowMs >= st.reactiveEnd[r]) {
            st.reactiveEnd[r] = 0; st.reactiveTarget[r] = 0;
            if (r == 5 && e.self) { st.comboPoints = 0; st.comboTarget = 0; }   // a warrior's Overpower mark ends with ClearComboPoints
        }
    // auto-repeat shots: not while casting or (the player) moving; the target gone or out of range stops them.
    // #203: the player's movement flags themselves gate the shot, not only the last-moved stamp - movement
    // packets heartbeat every 500 ms, so the 300 ms settle alone left a window to shoot while running.
    // The settle stays for the moment after stopping; jumping / falling counts as moving too.
    if (st.autoRepeatSpell) {
        Entity* t = entity(st.autoRepeatTarget);
        if (!t || !t->alive() || !canAttack(e, *t)) stopAutoRepeat(e);
        else if (!st.castSpell && !st.channelSpell && nowMs >= st.nextRangedMs &&
                 (!e.self || (!e.playerTranslating && !e.playerAirborne && nowMs - st.lastMovedMs > 300))) {
            const SpellInfo* as = data_->spellInfo(st.autoRepeatSpell);
            const float d = d3(e, *t);
            const ItemTemplate* w = data_->item(profileOf(e).equipment[17]);
            if (as && w && d <= std::max(5.0f, data_->rangeMax(*as)) + t->boundingRadius + e.boundingRadius && (w->subclass == 19 || d >= 8.0f) &&
                lineOfSight(e, *t)) {
                if (e.self && !facingOk(e, *t)) noteBadFacing(e, *t, nowMs);   // #204: held, as online - no shooting backwards
                else rangedShot(e, *t, st.autoRepeatSpell, nowMs);
            }
        }
    }
}

// ---- parity pass: spell resistance (vMaNGOS SpellCaster::GetSpellResistChance, Unit::RollMagicResistanceMultiplier...)
bool World::isBinarySpell(const SpellInfo& s) {
    if (s.id == 26143 || s.id == 26478) return true;   // C'Thun tentacle spells (SpellMgr::IsBinary)
    if (s.dmgClass != 1 || s.school == 0) return false;
    for (int k = 0; k < 3; ++k) {
        if (s.effect[k] == E_INTERRUPT || s.effect[k] == E_KNOCK_BACK) return true;
        if (s.effect[k] == E_APPLY_AURA)
            switch (s.aura[k]) {
                case A_DECREASE_SPEED: case A_FEAR: case A_STUN: case A_PACIFY: case A_ROOT: case A_SILENCE: case 39: /*disarm*/
                case A_RESISTANCE: case A_DAMAGE_TAKEN: return true;
                default: break;
            }
    }
    return false;
}

// ---------------------------------------------------------------- auras that follow a talent
// vMaNGOS pet_auras (Master Demonologist, Spirit Bond: SPELL_EFFECT_APPLY_AREA_AURA_PET) and Leader of the Pack's
// party aura: kept up while their condition holds (checked once a second)
void World::refreshPetAuras(Entity& o, uint32_t nowMs) {
    // (#152: a totem is not an engine character, but its area aura - Strength of Earth, Healing Stream ... - must still
    // reach the owner's party; without this the aura sat on the totem alone and no buff showed beside the minimap)
    if (!data_ || (!engineChar(o) && o.petKind != 3)) return;
    UnitSpellState& st = spellState(o);
    if (nowMs < st.petAuraMs) return;
    st.petAuraMs = nowMs + 1000;
    auto has = [&](Entity& t, uint32_t sp) {
        const UnitSpellState* ts = spellStateIf(t);
        if (!ts) return false;
        for (int i = 0; i < ts->auraCount; ++i) if (ts->auras[i].spell == sp) return true;
        return false;
    };
    auto give = [&](Entity& t, uint32_t sp) {
        if (has(t, sp)) return;
        const SpellInfo* si = data_->spellInfo(sp);
        if (!si) return;
        for (int k = 0; k < 3; ++k)
            if (si->effect[k] == 119 || si->effect[k] == E_APPLY_AURA || si->effect[k] == E_AREA_AURA_PARTY)
                addEngineAura(o, t, *si, k, effectValue(o, *si, k, 0), nowMs, false, false);   // pet/area copy: AddAura, no group
    };
    Entity* pet = engineChar(o) ? petOf(o) : nullptr;
    if (engineChar(o)) {
        // the auras this pet should carry now; the ones of an earlier talent rank (or of a talent since unlearned) are taken off below.
        // An APPLY_AREA_AURA_PET aura (Master Demonologist, Spirit Bond) is held by the pet and reaches the
        // owner too while the owner is within its radius (AreaAura AREA_AURA_PET) - the owner's copy was
        // missing for Master Demonologist, and Spirit Bond's was never taken off again
        std::set<uint32_t> want, wantOwner, universe;
        auto givePet = [&](uint32_t sp) {
            if (!pet || !pet->alive()) return;
            want.insert(sp); give(*pet, sp);
            const SpellInfo* si = data_->spellInfo(sp);
            if (!si) return;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 119) {
                    const float r = data_->radius(*si, k) > 0 ? data_->radius(*si, k) : 100.0f;
                    if (o.alive() && distance(o, *pet) <= r) { wantOwner.insert(sp); give(o, sp); }
                }
        };
        // Master Demonologist: the rank (talent spell) and the demon decide which aura the pet gets
        static const uint32_t kRank[5] = {23785, 23822, 23823, 23824, 23825};
        struct Dem { uint32_t entry; uint32_t aura[5]; };
        static const Dem kDem[4] = {
            {416, {23759, 23826, 23827, 23828, 23829}},     // Imp
            {1860, {23760, 23841, 23842, 23843, 23844}},    // Voidwalker
            {1863, {23761, 23833, 23834, 23835, 23836}},    // Succubus
            {417, {23762, 23837, 23838, 23839, 23840}}};    // Felhunter
        for (int r = 4; r >= 0; --r)
            if (knows(o, kRank[r])) {
                if (pet) for (const Dem& d : kDem) if (d.entry == pet->entry) givePet(d.aura[r]);
                break;
            }
        // spell_pet_auras (vMaNGOS PetAura): a talent the owner knows gives the pet an aura - the one for its entry, else the entry-0 row
        if (pet) {
            std::unordered_map<uint32_t, uint32_t> pick;   // talent -> the aura for this pet
            for (const auto& r : data_->petAuras) {
                if (!knows(o, r[0])) continue;
                if (r[1] == pet->entry) pick[r[0]] = r[2];
                else if (r[1] == 0 && !pick.count(r[0])) pick[r[0]] = r[2];
            }
            for (const auto& kv : pick) givePet(kv.second);
        }
        // Spirit Bond: the hunter and the pet regenerate (also a spell_pet_auras row; givePet's owner copy covers both)
        if (knows(o, 20895)) givePet(24529);
        else if (knows(o, 19578)) givePet(19579);
        for (const Dem& d : kDem) for (uint32_t x : d.aura) universe.insert(x);
        for (const auto& r : data_->petAuras) universe.insert(r[2]);
        universe.insert(24529); universe.insert(19579);
        if (pet)
            if (UnitSpellState* ps = spellStateIfMutable(*pet))
                for (int i = ps->auraCount - 1; i >= 0; --i) {
                    const uint32_t sp = ps->auras[i].spell;
                    if (universe.count(sp) && !want.count(sp) && ps->auras[i].caster == o.guid) removeEngineAura(*pet, i, false, nowMs);
                }
        // the owner's copies go when the pet dies or is dismissed, the talent is unlearned, or it walks out of range
        for (int i = st.auraCount - 1; i >= 0; --i) {
            const uint32_t sp = st.auras[i].spell;
            if (universe.count(sp) && !wantOwner.count(sp) && st.auras[i].caster == o.guid) removeEngineAura(o, i, false, nowMs);
        }
    }
    // SPELL_EFFECT_APPLY_AREA_AURA_PARTY (vMaNGOS AreaAura::Update): the caster's own area aura (paladin auras, Trueshot Aura,
    // Aspect of the Pack ...) reaches the party members of its subgroup within the effect's radius, and leaves them when they
    // go out of it, die, or the caster's aura goes (issue #28: a new paladin aura takes the old one off them as well)
    {
        std::vector<Entity*> members;
        if (player_ && player_ != &o) members.push_back(player_);
        for (Entity* b : bots_) if (b && b != &o) members.push_back(b);
        const int sub = subgroupOf(o);
        auto areaOf = [&](const SpellInfo& si, int* k) {
            for (int j = 0; j < 3; ++j) if (si.effect[j] == E_AREA_AURA_PARTY) { *k = j; return true; }
            return false;
        };
        // remainders 12 (F8): SpellMgr::SelectAuraRankForLevel - a party member more than ten
        // levels below the aura's spell level gets the highest rank that fits (level + 10), and
        // nothing if even rank 1 is too high; the caster's own copy is never re-selected and a
        // passive spell is exempt upstream. The chain table is walked first; paladin auras have
        // no chain row in the pack, so the generic rank shape (same name/family/icon/visual/
        // effect/aura, area-party) is the fallback, as in the stacking check.
        auto selectRank = [&](const SpellInfo& si, uint32_t level) -> const SpellInfo* {
            if (level + 10 >= si.spellLevel || (si.attributes & ATTR_PASSIVE)) return &si;
            uint32_t id = si.id;
            for (int guard = 0; guard < 32; ++guard) {
                auto it = data_->spellChain.find(id);
                if (it == data_->spellChain.end() || !it->second.prev) break;
                id = it->second.prev;
                const SpellInfo* prev = data_->spellInfo(id);
                if (!prev) break;
                if (level + 10 >= prev->spellLevel) return prev;
            }
            const SpellInfo* best = nullptr;
            for (const SpellInfo& c : data_->spellInfos) {
                if (c.id == si.id || c.name != si.name || c.family != si.family || c.icon != si.icon ||
                    c.visual != si.visual || c.effect[0] != si.effect[0] || c.aura[0] != si.aura[0]) continue;
                int ck = 0;
                if (!areaOf(c, &ck)) continue;
                if (c.spellLevel > level + 10 || c.spellLevel >= si.spellLevel) continue;
                if (!best || c.spellLevel > best->spellLevel) best = &c;
            }
            return best;   // nullptr: no rank fits this member yet
        };
        // what the caster carries now (its own copies)
        std::vector<std::pair<const SpellInfo*, int>> mine;
        for (int i = 0; i < st.auraCount; ++i) {
            if (st.auras[i].caster != o.guid) continue;
            const SpellInfo* si = data_->spellInfo(st.auras[i].spell);
            int k = 0;
            if (si && areaOf(*si, &k) && std::none_of(mine.begin(), mine.end(), [&](const auto& m) { return m.first == si; })) mine.push_back({si, k});
        }
        for (Entity* m : members) {
            const bool reach = m->alive() && o.alive() && subgroupOf(*m) == sub;
            for (const auto& [si, k0] : mine) {
                const float r = std::max(1.0f, data_->radius(*si, k0) > 0 ? data_->radius(*si, k0) : 30.0f);
                if (!reach || d2(o.x, o.y, m->x, m->y) > r || std::fabs(o.z - m->z) > r) continue;
                const SpellInfo* actual = selectRank(*si, m->level);   // remainders 12: the rank that fits this member
                if (!actual) continue;
                bool there = false;
                if (const UnitSpellState* ms = spellStateIf(*m))
                    // AreaAura::Update: a copy of the same (re-selected) spell from any caster means
                    // do not apply (first caster wins; a different rank goes through the stacking check)
                    for (int i = 0; i < ms->auraCount && !there; ++i) there = ms->auras[i].spell == actual->id;
                if (there) continue;
                for (int k = 0; k < 3; ++k)
                    if (actual->effect[k] == E_AREA_AURA_PARTY) addEngineAura(o, *m, *actual, k, effectValue(o, *actual, k, 0), nowMs, false, false);   // AreaAura copy: no group
            }
            if (UnitSpellState* ms = spellStateIfMutable(*m))
                for (int i = ms->auraCount - 1; i >= 0; --i) {
                    if (ms->auras[i].caster != o.guid) continue;
                    const SpellInfo* si = data_->spellInfo(ms->auras[i].spell);
                    int k = 0;
                    if (!si || !areaOf(*si, &k)) continue;
                    // a re-selected lower rank is kept while the caster still carries the aura it came from
                    const bool kept = std::any_of(mine.begin(), mine.end(), [&](const auto& x) {
                        const SpellInfo* actual = selectRank(*x.first, m->level);
                        return actual && actual->id == si->id;
                    });
                    const float r = std::max(1.0f, data_->radius(*si, k) > 0 ? data_->radius(*si, k) : 30.0f);
                    if (!kept || !reach || d2(o.x, o.y, m->x, m->y) > r + 2.0f) removeEngineAura(*m, i, false, nowMs);   // (a little slack: no flicker at the edge)
                }
        }
    }
    // Leader of the Pack: a druid in cat or bear form gives the party +3 % crit
    if (knows(o, 17007)) {
        const bool on = st.form == 1 || st.form == 5 || st.form == 8;
        auto each = [&](Entity* m) {
            if (!m || !m->alive()) return;
            if (on && d2(o.x, o.y, m->x, m->y) < 45.0f) give(*m, 24932);
            else if (has(*m, 24932)) removeSpellAura(*m, 24932, o.guid);
        };
        each(player_);
        for (Entity* b : bots_) each(b);
    }
}

// ---------------------------------------------------------------- self-resurrection
// Soulstone Resurrection (the aura on the unit) and Reincarnation (a shaman with an Ankh): the death does not happen;
// the unit stands up with its share of health and mana (Reincarnation 20 %, Improved Reincarnation more)
bool World::trySelfResurrect(Entity& e, uint32_t nowMs) {
    if (!data_ || !engineChar(e)) return false;
    UnitSpellState& st = spellState(e);
    static const uint32_t kSs[5] = {20707, 20762, 20763, 20764, 20765};
    static const int32_t kSsHp[5] = {400, 750, 1200, 1700, 2200}, kSsMana[5] = {700, 1200, 1800, 2400, 3000};
    auto standUp = [&](int32_t hp, int32_t pw) {
        for (int i = st.auraCount - 1; i >= 0; --i)
            if (!st.auras[i].passive) removeEngineAura(e, i, false, nowMs);
        e.hp = std::max(1, std::min<int32_t>((int32_t)e.maxHp, hp));
        if (e.powerType == 0) e.power = std::min<int32_t>((int32_t)e.maxPower, std::max(0, pw));
        emit(SimEvent::PowerChanged, e.guid, 0, 0, e.power);
        emit(SimEvent::Respawn, e.guid, 0, 0, 0);
        recalcStats(e);
    };
    if (!sorFinishing_ && hasAuraFrom(e, 20711) && !hasAuraFrom(e, 27827)) {   // Spirit of Redemption (Unit::DealDamage): the death turns into 10 s of spirit
        for (int i = st.auraCount - 1; i >= 0; --i)
            if (!st.auras[i].passive) removeEngineAura(e, i, false, nowMs);   // RemoveAllAurasOnDeath
        e.hp = (int32_t)e.maxHp;
        emit(SimEvent::Respawn, e.guid, 0, 0, 0);
        castSpell(e, 27827, e.guid, nullptr, nowMs, true, 0);   // the form (32), its heal and, with it, 27792 / 27795: rooted, pacified, no costs
        return true;
    }
    for (int i = 0; i < st.auraCount; ++i)
        for (int j = 0; j < 5; ++j)
            if (st.auras[i].spell == kSs[j]) { standUp(kSsHp[j], kSsMana[j]); return true; }
    if (e.self && knows(e, 20608) && countPlayerItem(17030) >= 1) {   // Reincarnation: an Ankh, and its cooldown
        const SpellInfo* rs = data_->spellInfo(20608);
        const SpellInfo* es = data_->spellInfo(21169);
        auto cd = st.cooldownEnd.find(20608);
        if (rs && es && (cd == st.cooldownEnd.end() || cd->second <= nowMs)) {
            const float pct = std::max(1.0f, (float)effectValue(e, *es, 0, 0));   // (Improved Reincarnation raises it: SPELLMOD_ALL_EFFECTS)
            removePlayerItems(17030, 1);
            st.cooldownEnd[20608] = nowMs + (uint32_t)std::max(0.0f, applySpellMod(e, *rs, 11, 3600000.0f));
            standUp((int32_t)(e.maxHp * pct / 100.0f), (int32_t)(e.maxPower * pct / 100.0f));
            return true;
        }
    }
    return false;
}

float World::spellResistChance(const Entity& caster, const Entity& victim, uint8_t school, bool innate) const {
    if (school == 0 || school > 6) return 0.0f;
    const UnitSpellState* vs = spellStateIf(victim);
    // parity audit N4: template resistances are create resistances (UpdateEntry) - live from spawn, not
    // only once an aura happens to create spell state and recalc. Holy template resist is forced 0.
    float res = vs ? (float)vs->resist[school]
                   : (victim.objType == 3 && school > 1 && data_ && !victim.petHunter && data_->extraOf(victim.entry)
                          ? (float)data_->extraOf(victim.entry)->resist[school - 1] : 0.0f);   // P2: no wild resistances on a hunter pet
    res += auraTypeSum(caster, 123, 1 << school);   // MOD_TARGET_RESISTANCE (Arcane Subtlety): the target's resistance is lower
    if (res < 0.0f) {   // vulnerability (GetSpellResistChance): only from a negative base resistance, against the victim's skill
        if (res - auraTypeSum(caster, 123, 1 << school) >= 0.0f) return 0.0f;   // vulnerability only from a negative base
        // GetSkillMaxForLevel(victim): the victim's level-for-target x 5 (a boss counts at caster + 3)
        return std::max(res / std::max(100.0f, (float)levelForTarget(victim, caster) * 5.0f), -0.75f);
    }
    const float lvl = (float)std::max<uint32_t>(1, caster.level);
    // innate resistance of a higher-level creature: the level difference is level-for-target on
    // both sides (a boss is caster + 3; a boss caster counts at victim + 3, so its spells meet
    // three levels' worth less), scaled by the caster's actual level (GetLevel, not for-target)
    if (innate && victim.objType == 3)
        res += (int32_t)(8.0f * (levelForTarget(victim, caster) - levelForTarget(caster, victim)) * lvl / 63.0f);
    res *= 0.15f / lvl;
    return std::max(0.0f, std::min(0.75f, res));
}

float World::rollPartialResist(float chancePct, Rng& rng) {
    static const uint8_t kT[31][6] = {   // resist100, 75, 50, 25, 0, chance (vMaNGOS resistValues)
        {0, 0, 0, 0, 100, 0}, {0, 0, 2, 6, 92, 3}, {0, 1, 4, 12, 84, 5}, {0, 1, 5, 18, 76, 8}, {0, 1, 7, 23, 69, 10},
        {0, 2, 9, 28, 61, 13}, {0, 2, 11, 33, 54, 15}, {0, 2, 13, 37, 37, 18}, {0, 3, 15, 41, 41, 20}, {1, 3, 17, 46, 36, 23},
        {1, 4, 19, 47, 29, 25}, {1, 5, 21, 48, 24, 28}, {1, 6, 24, 49, 20, 30}, {1, 8, 28, 47, 17, 33}, {1, 9, 33, 43, 14, 35},
        {1, 11, 37, 39, 12, 38}, {1, 13, 41, 35, 10, 40}, {1, 16, 45, 30, 8, 43}, {1, 18, 48, 26, 7, 45}, {2, 20, 48, 24, 6, 48},
        {4, 23, 48, 21, 4, 50}, {5, 25, 47, 19, 3, 53}, {7, 28, 45, 17, 2, 55}, {9, 31, 43, 16, 2, 58}, {11, 34, 40, 14, 1, 60},
        {13, 37, 37, 12, 1, 62}, {15, 41, 33, 10, 1, 65}, {18, 44, 29, 8, 1, 68}, {20, 48, 25, 7, 1, 70}, {23, 51, 20, 5, 1, 73},
        {25, 55, 16, 3, 1, 75}};
    // parity audit F5: a negative chance is vulnerability (negative resistance - Curse of Elements and
    // kin): the same buckets amplify the damage instead of reducing it. Before, this returned 0 and
    // vulnerability did nothing at all.
    const float sign = chancePct < 0.0f ? -1.0f : 1.0f;
    chancePct = std::fabs(chancePct);
    if (chancePct <= 0.0f) return 0.0f;
    int i = 1;
    while (i < 30 && kT[i][5] < chancePct) ++i;
    const float c = std::min(1.0f, (chancePct - kT[i - 1][5]) / std::max(1.0f, (float)(kT[i][5] - kT[i - 1][5])));
    auto lerp = [&](int col) { return kT[i - 1][col] + (kT[i][col] - kT[i - 1][col]) * c; };
    const float r100 = lerp(0), r75 = lerp(1), r50 = lerp(2), r25 = lerp(3);
    const float ran = (float)rng.below(100);
    if (ran < r100 + r75) return sign * 0.75f;   // (100 % counts as 75 %: players can't resist it all)
    if (ran < r100 + r75 + r50) return sign * 0.5f;
    if (ran < r100 + r75 + r50 + r25) return sign * 0.25f;
    return 0.0f;
}

// ---------------------------------------------------------------- ranged attacks (parity pass)
bool World::isAutoRepeat(const SpellInfo& s) const {
    if (s.attrEx2 & 0x20) return true;   // SPELL_ATTR_EX2_AUTOREPEAT_FLAG
    switch (s.id) { case 75: case 5019: case 2764: case 3018: case 2480: case 7918: case 7919: case 7920: return true; default: return false; }
}

void World::stopAutoRepeat(Entity& e) {
    if (UnitSpellState* st = spellStateIfMutable(e)) { st->autoRepeatSpell = 0; st->autoRepeatTarget = 0; }
}

// batch K: bows (2), crossbows (18) and guns (3) fire ammo - arrows (projectile subclass 2) or bullets (3); thrown
// weapons and wands don't. Only the player keeps count (the companions are in-house: their quivers never run dry).
// Parity audit I2 (remainders 13): never running dry used to also mean never getting the ammo's
// damage - a companion hunter's shots and ranged abilities missed the ammo DPS a player's carry
// (Player::_ApplyAmmoBonuses: (min + max) / 2 a second, by the weapon's speed). A companion now
// gets it from its selected ammo when that fits the weapon (upstream reads PLAYER_AMMO_ID and
// compatibility only), else the best compatible stack it carries; nothing is consumed and a
// companion with no ammo at all still shoots, as before.
uint8_t World::selectAmmo(uint32_t entry) {
    if (!player_ || !player_->alive()) return 38;
    if (player_->charmedBy) return 39;
    auto& pr = playerProfileMutable();
    if (entry) {
        bool owned = false;
        for (int i = 0; i < pr.bagCount; ++i)
            if (pr.bag[i].entry == entry && pr.bag[i].count) { owned = true; break; }
        if (!owned) for (uint32_t equipped : pr.equipment)
            if (equipped == entry) { owned = true; break; }
        if (!owned) return 23;
        if (pr.selectedAmmo == entry) return 0;
        const ItemTemplate* ammo = data_ ? data_->item(entry) : nullptr;
        if (!ammo) return 23;
        if (ammo->inventoryType != 24 || ammo->cls != 6 ||
            (ammo->subclass != 2 && ammo->subclass != 3)) return 7;
        if (const ItemStats* is = data_->itemStat(entry)) {
            const uint32_t cm = is->allowableClass & 0x7FF, rm = is->allowableRace & 0xFF;
            if (cm && pr.cls && !(cm & (1u << (pr.cls - 1)))) return 10;
            if (rm && pr.race && !(rm & (1u << (pr.race - 1)))) return 10;
            if (is->requiredSkill) {
                const uint16_t rank = skillValue(is->requiredSkill);
                if (!rank) return 8;
                if (rank < is->requiredSkillRank) return 2;
            }
        }
        if (!honorAllowsItem(entry)) return 63;   // CanUseAmmo -> CanUseItem: CANT_EQUIP_RANK
        if (ammo->requiredLevel > pr.level) return 1;
    }
    pr.selectedAmmo = entry;
    recalcStats(*player_);   // remainders 15: SetAmmo -> _ApplyAmmoBonuses -> UpdateDamagePhysical(RANGED_ATTACK)
    return 0;
}

bool World::needsAmmo(const Entity& a) const {
    if (!a.self || !data_) return false;
    const ItemTemplate* w = data_->item(profileOf(a).equipment[17]);
    return w && w->cls == 2 && (w->subclass == 2 || w->subclass == 3 || w->subclass == 18);
}

const ItemTemplate* World::loadedAmmo(const Entity& a) const {
    if (!needsAmmo(a)) return nullptr;
    const ItemTemplate* w = data_->item(profileOf(a).equipment[17]);
    uint8_t want = w->subclass == 3 ? 3 : 2;
    if (const ItemStats* is = data_->itemStat(w->entry)) if (is->ammoType) want = is->ammoType;
    const CharacterProfile& p = profileOf(a);
    if (!p.selectedAmmo) return nullptr;
    const ItemTemplate* ammo = data_->item(p.selectedAmmo);
    if (!ammo || ammo->inventoryType != 24 || ammo->cls != 6 ||
        ammo->subclass != want || ammo->requiredLevel > a.level) return nullptr;
    for (uint8_t i = 0; i < p.bagCount; ++i)
        if (p.bag[i].entry == p.selectedAmmo && p.bag[i].count) return ammo;
    return nullptr;
}

float World::companionAmmoDps(const Entity& a) const {
    if (!a.bot || !data_) return 0.0f;
    const CharacterProfile& p = profileOf(a);
    const ItemTemplate* w = data_->item(p.equipment[17]);
    if (!w || w->cls != 2 || (w->subclass != 2 && w->subclass != 3 && w->subclass != 18)) return 0.0f;
    uint8_t want = w->subclass == 3 ? 3 : 2;
    if (const ItemStats* is = data_->itemStat(w->entry)) if (is->ammoType) want = is->ammoType;
    auto dpsOf = [&](const ItemTemplate* am) -> float {
        if (!am || am->inventoryType != 24 || am->cls != 6 || am->subclass != want ||
            am->requiredLevel > a.level)
            return 0.0f;
        return (am->dmgMin + am->dmgMax) * 0.5f;
    };
    if (const float selected = dpsOf(data_->item(p.selectedAmmo))) return selected;
    float best = 0.0f;
    for (uint8_t i = 0; i < p.bagCount; ++i)
        if (p.bag[i].count) best = std::max(best, dpsOf(data_->item(p.bag[i].entry)));
    return best;
}

// Parity audit I2 (remainders 15): the ammo DPS folded into the ranged damage fields.
// Player::_ApplyAmmoBonuses reads only the selected ammo id (PLAYER_AMMO_ID), its class and
// CheckAmmoCompatibility against the ranged weapon - not whether a stack is still carried, and
// not its required level - so the sheet keeps showing the selected ammo's damage with an empty
// quiver, and changing the selection (SetAmmo) or the weapon refreshes it. A companion keeps
// the remainders-13 rule (selected, else best carried).
float World::ammoDpsFor(const Entity& a) const {
    if (!data_ || !engineChar(a)) return 0.0f;
    if (a.bot) return companionAmmoDps(a);
    const CharacterProfile& p = profileOf(a);
    if (!p.selectedAmmo) return 0.0f;
    const ItemTemplate* w = data_->item(p.equipment[17]);
    if (!w || w->cls != 2 || (w->subclass != 2 && w->subclass != 3 && w->subclass != 18)) return 0.0f;
    uint8_t want = w->subclass == 3 ? 3 : 2;
    if (const ItemStats* is = data_->itemStat(w->entry)) if (is->ammoType) want = is->ammoType;
    const ItemTemplate* am = data_->item(p.selectedAmmo);
    if (!am || am->cls != 6 || am->subclass != want) return 0.0f;   // CheckAmmoCompatibility
    return (am->dmgMin + am->dmgMax) * 0.5f;
}

float World::takeAmmo(Entity& a) {
    if (a.bot) return companionAmmoDps(a);   // parity audit I2: the damage counts, the quiver never empties
    if (a.self && data_) {
        const ItemTemplate* weapon = data_->item(profileOf(a).equipment[17]);
        if (weapon && weapon->inventoryType == 25) {
            if (weapon->maxStack <= 1) {
                const auto before = playerProfile().durLost[17];
                durabilityPointLoss(17, 1);
                if (playerProfile().durLost[17] != before)
                    emit(SimEvent::ItemConsumed, a.guid, weapon->entry, 0, 1, 0, 1);
            }
            else if (playerProfile().equipCount[17] > 1) {
                if (destroyItem(true, 17, 1))
                    emit(SimEvent::ItemConsumed, a.guid, weapon->entry, 0, 1, 0, 1);
            }
            // Final projectile removal must be deferred until the shot resolves.
            return 0.0f;
        }
    }
    const ItemTemplate* am = loadedAmmo(a);
    if (!am) return 0.0f;
    const float dps = (am->dmgMin + am->dmgMax) * 0.5f;
    const uint32_t before = playerProfile().bagCount;
    if (!removePlayerItems(am->entry, 1)) return 0.0f;
    refreshQuestItems();
    emit(SimEvent::ItemConsumed, a.guid, am->entry, before, 1, 0,
         playerProfile().bagCount < before ? 2 : 0);
    return dps;
}

// One shot (vMaNGOS: the auto-repeat spell cast each ranged weapon speed). Bows, guns, crossbows, thrown: the ranged
// attack table (no parry; dodge and block from the front), the ranged crit; wands: a spell of the wand's school.
void World::rangedShot(Entity& a, Entity& t, uint32_t spell, uint32_t nowMs) {
    UnitSpellState& st = spellState(a);
    const ItemTemplate* w = data_->item(profileOf(a).equipment[17]);
    if (!w || st.rangedDmgMax <= 0) { stopAutoRepeat(a); return; }
    const uint32_t speed = st.rangedAttackMs ? st.rangedAttackMs : 2000;
    st.nextRangedMs = nowMs + (uint32_t)std::max(500.0f, speed / std::max(0.1f, st.rangedHasteMult));   // (Rapid Fire, Quick Shots, a worn quiver)
    if (!a.self) a.o = std::atan2(t.y - a.y, t.x - a.x);   // #204: a companion faces its target; the player's facing is the client's
    const SpellInfo* s = data_->spellInfo(spell);
    if (!ammoExempt(spell) && needsAmmo(a)) {   // batch K: no arrows / bullets left - "Out of ammo", the shooting stops
        if (!loadedAmmo(a)) { stopAutoRepeat(a); emit(SimEvent::CastFailed, a.guid, t.guid, spell, 0, 0, 67); return; }
    }
    const bool finalThrown = a.self && !ammoExempt(spell) && w->inventoryType == 25 &&
        w->maxStack > 1 && playerProfile().equipCount[17] == 1;
    const float shotMin = st.rangedDmgMin, shotMax = st.rangedDmgMax;
    if (!ammoExempt(spell)) takeAmmo(a);   // the round is spent; its damage is already in shotMin/shotMax (remainders 15)
    emit(SimEvent::CastFinished, a.guid, t.guid, spell, 0, 0);   // (the shot's animation)
    float dmg = shotMin + frand01(rng_) * std::max(0.0f, shotMax - shotMin);
    if (w->subclass == 19) {   // a wand: its own school, the spell hit and crit
        uint8_t school = 0;
        if (const ItemStats* is = data_->itemStat(w->entry)) school = (uint8_t)std::min<uint32_t>(is->dmgType[0], 6);
        // (bug pass: the spell hit table, as any spell - MagicSpellHitChance; engineDamage does the partial resists)
        const int ld = (int)t.level - (int)a.level;
        float hit = ld < 3 ? 96.0f - ld : 94.0f - (ld - 2) * (engineChar(t) ? 7 : 11);
        hit = std::max(1.0f, std::min(99.0f, std::max(22.0f, hit) + st.spellHit));
        const bool missed = frand01(rng_) * 100.0f >= hit;
        if (missed) { emit(SimEvent::Damage, a.guid, t.guid, spell, 0, school, 0x40); if (t.objType == 3) addThreat(t, a.guid, 1); }
        else {
            uint8_t flags = 0;
            if (frand01(rng_) * 100.0f < st.spellCrit) { dmg *= 1.5f; flags = 2; }
            if (s && engineChar(a)) dmg = applySpellMod(a, *s, 0, dmg);
            engineDamage(a, t, std::max(1, (int32_t)dmg), spell, school, nowMs, flags, false);
            if (t.objType == 3 && t.alive() && !t.victim) { t.victim = a.guid; t.target = a.guid; t.aiState = 1; }
        }
        if (a.self) {   // Wands rises from shooting, hit or miss, as the other weapon skills do in meleeHit
            const int savedHand = procHand_;
            procHand_ = 17;
            combatSkillGain(a, t, false);
            procHand_ = savedHand;
        }
        return;
    }
    // the ranged crit: the attack table takes the melee crit, so swap it for the shot; the ranged hand too, so the
    // attack table and the skill gain use the bow / gun / crossbow / thrown weapon, not the main hand's
    const float savedCrit = st.crit;
    const int savedHand = procHand_;
    st.crit = st.rangedCrit;
    procHand_ = 17;
    meleeHit(a, t, std::max(1, (int32_t)dmg), s, 0, nowMs);
    procHand_ = savedHand;
    st.crit = savedCrit;
    if (finalThrown && playerProfile().equipment[17] == w->entry &&
        playerProfile().equipCount[17] == 1 && destroyItem(true, 17, 1)) {
        stopAutoRepeat(a);
        emit(SimEvent::ItemConsumed, a.guid, w->entry, 0, 1, 0, 1);
    }
}

}  // namespace offline
}  // namespace w3n

namespace w3n { namespace offline {
bool World::inCombatWith(const Entity& e) const {
    // parity audit F10: Unit::IsInCombat is the hostile reference manager, not the swing target - a
    // creature that has you on its threat list keeps you in combat even while it beats on your
    // companion or pet (before, stopping your own attack dropped combat at once: eat, mount, swap
    // armor or stealth mid-fight). PvE combat ends when every threat list drops you (kill, evade,
    // feign); the 5 s timer is the PvP one and there is no PvP opponent offline.
    if (e.victim) return true;
    for (const Entity& o : pool_) {
        if (!o.used || !o.alive() || o.self || o.bot || &o == &e) continue;
        if (o.victim == e.guid) return true;
        for (int i = 0; i < o.threatCount; ++i)
            if (o.threat[i].who == e.guid) return true;
    }
    return false;
}
}}
