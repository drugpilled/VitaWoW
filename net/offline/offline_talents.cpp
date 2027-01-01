// offline_talents.cpp — WoWVita step 3: the player's skills (weapon, defense, armor, languages, class lines), talents
// (Talent.dbc / TalentTab.dbc from the client's talents.txt), the 1.12 attack table with weapon and defense skill,
// spell modifiers (the talents' "+x% damage of Fireball", "-1 rage Heroic Strike" ...), procs (Deep Wounds, Flurry,
// Clearcasting ...) and the rules of what a character may wear and wield.
// Formulas and rules: vMaNGOS (Player::LearnTalent / ResetTalents / GetResetTalentsCost / UpdateCombatSkills /
// UpdateSkillsForLevel / ApplySpellMod / CanUseItem, SpellCaster::RollMeleeOutcomeAgainst / GetMeleeMissChance,
// Unit::GetUnitCriticalChance / GetGlancingBlowDamageMultiplier, ProcDamageAndSpellFor).
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint16_t kSkillDefense = 95, kSkillUnarmed = 162;
constexpr uint32_t A_MOD_SKILL = 30, A_PROC_TRIGGER_SPELL = 42, A_PROC_TRIGGER_DAMAGE = 43, A_ADD_FLAT_MODIFIER = 107,
                   A_ADD_PCT_MODIFIER = 108;
inline float frand01(Rng& r) { return (float)r.below(1000000) / 1000000.0f; }

// skill of a weapon / armor subclass (ItemPrototype::GetProficiencySkill, line for line:
// fist weapons fight and train as Unarmed, spears read Assassination as upstream's table has it)
uint16_t proficiencySkill(uint32_t cls, uint32_t sub) {
    if (cls == 2) {
        static const uint16_t kWeapon[21] = {44, 172, 45, 46, 54, 160, 229, 43, 55, 0, 136, 0, 0, 162, 0, 173, 176, 253, 226, 228, 356};
        return sub < 21 ? kWeapon[sub] : 0;
    }
    if (cls == 4) {
        switch (sub) { case 1: return 415; case 2: return 414; case 3: return 413; case 4: return 293; case 6: return 433; default: return 0; }
    }
    return 0;
}

// the skill line categories of 1.12 for when the client's skills.txt is missing
uint8_t fallbackCategory(uint16_t skill) {
    switch (skill) {
        case 43: case 44: case 45: case 46: case 54: case 55: case 95: case 118: case 136: case 160: case 162: case 172:
        case 173: case 176: case 226: case 228: case 229: case 473:
            return 6;
        case 293: case 413: case 414: case 415: case 433:
            return 8;
        case 40: case 633:   // Poisons, Lockpicking: class skills at the level's maximum (GetSkillRangeType: LEVEL)
            return 7;
        case 98: case 109: case 111: case 113: case 115: case 137: case 138: case 139: case 140: case 141: case 313:
        case 315: case 673:
            return 10;
        default:
            return 0;
    }
}

bool wandUser(uint8_t cls) { return cls == 5 || cls == 8 || cls == 9; }
}  // namespace

// ---------------------------------------------------------------- skills
uint8_t World::skillCategory(uint16_t skill) const {
    if (data_ && data_->skillLines.loaded())
        if (const SkillLine* l = data_->skillLines.find(skill)) return (uint8_t)std::max<int32_t>(0, l->category);
    return fallbackCategory(skill);
}

void World::setSkills(const std::vector<uint32_t>& blob) {
    skills_.clear();
    for (size_t i = 0; i + 1 < blob.size(); i += 2) {
        SkillValue v;
        v.value = (uint16_t)(blob[i + 1] & 0xFFFF);
        v.max = (uint16_t)(blob[i + 1] >> 16);
        // Repair already-trained riding lines saved by the old SKILL_STEP logic.
        // Never create an untrained skill or increase its saved rank cap.
        if (v.value && v.max) {
            switch ((uint16_t)blob[i]) {
                case 148: case 149: case 150: case 152: case 533: case 553: case 554: case 713: case 762:
                    v.value = v.max;
                    break;
                default: break;
            }
        }
        if (v.value) skills_[(uint16_t)blob[i]] = v;
    }
    skillsDirty = true;
}

std::vector<uint32_t> World::skillsBlob() const {
    std::vector<uint32_t> out;
    std::vector<uint16_t> ids;
    ids.reserve(skills_.size());
    for (const auto& kv : skills_) ids.push_back(kv.first);
    std::sort(ids.begin(), ids.end());
    for (uint16_t id : ids) {
        const auto& v = skills_.at(id);
        out.push_back(id);
        out.push_back(v.value | (uint32_t)v.max << 16);
    }
    return out;
}

uint16_t World::skillValue(uint16_t skill) const {
    auto it = skills_.find(skill);
    if (it == skills_.end()) return 0;
    int32_t v = it->second.value;
    if (player_)
        if (const UnitSpellState* st = spellStateIf(*player_))
            for (int i = 0; i < st->auraCount; ++i)
                for (int k = 0; k < 3; ++k)
                    if ((st->auras[i].effMask & (1 << k)) && (st->auras[i].type[k] == A_MOD_SKILL || st->auras[i].type[k] == 98) && st->auras[i].misc[k] == skill)   // 30 and MOD_SKILL_TALENT (98, Anticipation, the weapon specialisations)
                        v += st->auras[i].amount[k];
    return (uint16_t)std::max(0, v);
}

// a spell entering the book brings its skill (vMaNGOS Player::LearnSpell: the skill_line_ability rows of the spell)
void World::grantSkillsOf(uint32_t spell) {
    if (!data_) return;
    const CharacterProfile& pr = profiles_[0];
    const uint32_t raceMask = pr.race ? 1u << (pr.race - 1) : 0, classMask = pr.cls ? 1u << (pr.cls - 1) : 0;
    const uint16_t lvlMax = (uint16_t)(std::max<uint32_t>(1, player_ ? player_->level : pr.level) * 5);
    auto range = data_->skillBySpell.equal_range(spell);
    for (auto it = range.first; it != range.second; ++it) {
        const SkillAbility& a = it->second;
        if ((a.raceMask && !(a.raceMask & raceMask)) || (a.classMask && !(a.classMask & classMask))) continue;
        if (!a.skill || skills_.count(a.skill)) continue;
        if (data_->skillLines.hasRaceClass()) {   // Player::learnSkillRewardedSpells / LearnSpell: the race / class must have the skill
            const SkillTable::RaceClass* rc = data_->skillLines.raceClass(a.skill, raceMask, classMask);
            if (!rc) continue;
            const bool learns = a.learnOnGet == 2 ||                    // ABILITY_LEARNED_ON_GET_RACE_OR_CLASS_SKILL
                                rc->flags == (0x10u | 0x400u) ||        // the class's spec lines (ALWAYS_MAX_VALUE | MONO_VALUE)
                                ((a.skill == 40 || a.skill == 633) && a.maxValue == 0);   // poisons / lockpicking
            if (!learns) continue;
        }
        const uint8_t cat = skillCategory(a.skill);
        SkillValue v;
        if (cat == 10) { v.value = v.max = 300; }                                   // languages
        else if (cat == 6 || cat == 7) { v.value = 1; v.max = lvlMax; }             // weapons, defense, class lines (GetSkillRangeType: LEVEL)
        else if (cat == 8) { v.value = v.max = 1; }                                 // armor (MONO)
        else continue;                                                              // professions: step 4
        if (a.skill == 118) v.value = v.max = 1;                                    // Dual Wield
        if ((cat == 6 || cat == 7) && a.skill != 118 && (data_->skillLines.raceClassFlags(a.skill, raceMask, classMask) & 0x10u)) v.value = v.max;   // batch M: ALWAYS_MAX_VALUE
        skills_[a.skill] = v;
        skillsDirty = true;
    }
}

void World::refreshSkills() {
    for (uint32_t s : spellBook_) grantSkillsOf(s);
    // weapon and defense maxima follow the level (UpdateSkillsForLevel)
    const uint16_t lvlMax = (uint16_t)(std::max<uint32_t>(1, player_ ? player_->level : 1) * 5);
    for (auto& kv : skills_)
        if ((skillCategory(kv.first) == 6 || skillCategory(kv.first) == 7) && (kv.second.max > 1 || (skillCategory(kv.first) == 7 && kv.first != 118)) && kv.second.max != lvlMax) {
            kv.second.max = lvlMax;
            kv.second.value = std::min(kv.second.value, lvlMax);
            if (data_ && player_) {   // batch M: ALWAYS_MAX_VALUE skills follow the maximum
                const CharacterProfile& pr = profiles_[0];
                if (data_->skillLines.raceClassFlags(kv.first, pr.race ? 1u << (pr.race - 1) : 0, pr.cls ? 1u << (pr.cls - 1) : 0) & 0x10u)
                    kv.second.value = lvlMax;
            }
            skillsDirty = true;
        }
    // Snapshot IDs because learning spells can add skills.
    std::vector<uint16_t> professions;
    for (const auto& kv : skills_)
        if (skillCategory(kv.first) == 11 || skillCategory(kv.first) == 9)
            professions.push_back(kv.first);
    for (uint16_t id : professions) rewardProfessionSpells(id, false);
}

namespace {
// parity audit I2: a companion's +skill from gear/talents (aura 30 MOD_SKILL / 98 MOD_SKILL_TALENT, misc = skill)
int32_t skillAuraBonus(const World& w, const Entity& e, uint16_t skill) {
    const UnitSpellState* st = w.spellStateIf(e);
    if (!st) return 0;
    int32_t v = 0;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st->auras[i].effMask & (1 << k)) && (st->auras[i].type[k] == 30 || st->auras[i].type[k] == 98) && st->auras[i].misc[k] == skill)
                v += st->auras[i].amount[k] * std::max<uint8_t>(1, st->auras[i].stacks);
    return v;
}
}  // namespace

uint16_t World::weaponSkillOf(const Entity& e, bool ranged) const {
    if (e.bot) {   // I2: level maximum plus its +weapon-skill gear (the player's skill table is not theirs)
        const ItemTemplate* w = data_ ? data_->item(profileOf(e).equipment[ranged ? 17 : procHand_ == 16 ? 16 : 15]) : nullptr;
        const uint16_t skill = w ? proficiencySkill(w->cls, w->subclass) : kSkillUnarmed;
        return (uint16_t)std::max(0, (int32_t)e.level * 5 + (skill ? skillAuraBonus(*this, e, skill) : 0));
    }
    if (!e.self) return (uint16_t)(e.level * 5);
    if (const UnitSpellState* st = spellStateIf(e))   // cat / bear / moonkin forms: always the level's maximum
        if (st->form == 1 || st->form == 5 || st->form == 8 || st->form == 31) return (uint16_t)(e.level * 5);
    const ItemTemplate* w = data_ ? data_->item(profiles_[0].equipment[ranged ? 17 : procHand_ == 16 ? 16 : 15]) : nullptr;   // (the weapon of the swing being resolved: vMaNGOS GetWeaponSkillValue(attType))
    const uint16_t skill = w ? proficiencySkill(w->cls, w->subclass) : kSkillUnarmed;
    if (!skill) return (uint16_t)(e.level * 5);
    return skillValue(skill);
}

uint16_t World::defenseSkillOf(const Entity& e) const {
    if (e.bot) return (uint16_t)std::max(0, (int32_t)e.level * 5 + skillAuraBonus(*this, e, kSkillDefense));   // I2: +defense gear
    if (!e.self) return (uint16_t)(e.level * 5);
    return skillValue(kSkillDefense);
}

// vMaNGOS Player::UpdateCombatSkills
void World::combatSkillGain(Entity& p, const Entity& foe, bool defence) {
    if (!p.self || foe.self || foe.bot) return;
    if (foe.petOwner || foe.charmedBy) if (const Entity* o = entity(foe.petOwner ? foe.petOwner : foe.charmedBy)) if (o->self || o->bot) return;   // (no skill from a player's pet: IsCharmerOrOwnerPlayerOrPlayerItself)
    const UnitSpellState* st = spellStateIf(p);
    if (!defence && st && (st->form == 1 || st->form == 5 || st->form == 8 || st->form == 31)) return;
    uint16_t skill = kSkillDefense;
    if (!defence) {
        const ItemTemplate* w = data_ ? data_->item(profiles_[0].equipment[procHand_ == 17 ? 17 : procHand_ == 16 ? 16 : 15]) : nullptr;
        skill = w ? proficiencySkill(w->cls, w->subclass) : kSkillUnarmed;
        if (!skill || skill == 356) return;   // (fishing poles)
    }
    auto it = skills_.find(skill);
    if (it == skills_.end()) return;
    const uint32_t level = p.level, value = it->second.value, maxForLevel = 5 * level;
    if (maxForLevel <= value || it->second.max <= value) return;
    const uint32_t diff = maxForLevel - value;
    float chance;
    if (defence) {
        const uint32_t grey = level <= 5 ? 0 : level <= 39 ? level - 5 - level / 10 : level - 1 - level / 5;
        uint32_t mob = std::min<uint32_t>(foe.level, level + 5);
        int32_t lvldif = (int32_t)mob - (int32_t)grey;
        if (lvldif < 3) lvldif = 3;
        chance = float(3 * lvldif * diff) / (float)level;
    } else {
        if (maxForLevel * 0.9f > value) chance = std::min(100.0f, float(maxForLevel * 0.9f * 50) / (float)value);
        else {
            chance = (0.5f - 0.0168966f * value * (300.0f / maxForLevel) + 0.0152069f * maxForLevel * (300.0f / maxForLevel)) * 100.0f;
            if (diff <= 3) chance *= 0.5f / (4 - diff);
        }
        if (st) chance += std::min(10.0f, 0.02f * st->stat[3]);
    }
    chance = std::min(100.0f, chance);
    if (frand01(rng_) * 100.0f < chance) {
        ++it->second.value;
        skillsDirty = true;
        recalcStats(p);   // (crit / dodge / parry follow the skill)
    }
}

// ---------------------------------------------------------------- talents
uint32_t World::talentPointsSpent() const {
    if (!data_ || !data_->talents.loaded()) return 0;
    uint32_t n = 0;
    for (const TalentTree* tree : data_->talents.treesFor(profiles_[0].cls))
        for (const Talent* t : data_->talents.talentsOf(tree->id))
            n += (uint32_t)data_->talents.rankOf(*t, [&](uint32_t s) { return knowsWholeSpell(s); });
    return n;
}

uint32_t World::talentPointsFree() const {
    const uint32_t lvl = player_ ? player_->level : profiles_[0].level;
    const uint32_t total = lvl >= 10 ? lvl - 9 : 0;
    const uint32_t spent = talentPointsSpent();
    return total > spent ? total - spent : 0;
}

uint8_t World::learnTalent(uint32_t talentId, uint32_t rank) {
    if (!data_ || !player_) return 1;
    const Talent* t = data_->talents.find(talentId);
    if (!t) return 1;
    bool mine = false;
    for (const TalentTree* tree : data_->talents.treesFor(profiles_[0].cls)) if (tree->id == t->tree) mine = true;
    if (!mine) return 6;
    auto known = [&](uint32_t s) { return knowsWholeSpell(s); };
    const int cur = data_->talents.rankOf(*t, known);
    if ((int)rank != cur) return 5;   // one rank at a time (the client asks for the next one)
    if (rank >= 5 || (int)rank >= t->maxRank() || !t->rankSpell[rank]) return 5;
    if (!talentPointsFree()) return 2;
    if (t->reqTalent) {
        const Talent* req = data_->talents.find(t->reqTalent);
        if (!req || data_->talents.rankOf(*req, known) < (int)t->reqRank + 1) return 4;
    }
    uint32_t inTree = 0;
    for (const Talent* o : data_->talents.talentsOf(t->tree)) inTree += (uint32_t)data_->talents.rankOf(*o, known);
    if (inTree < t->row * 5) return 3;
    // the new rank replaces the old one in the book
    if (rank > 0) {
        const uint32_t old = t->rankSpell[rank - 1];
        spellBook_.erase(std::remove(spellBook_.begin(), spellBook_.end(), old), spellBook_.end());
        if (player_) removeSpellAura(*player_, old, 0);
        emit(SimEvent::Message, player_->guid, 0, old, (int32_t)t->rankSpell[rank], 0, 0xFC);   // 0xFC: superseded
    }
    learnSpell(t->rankSpell[rank], true);
    // a talent that teaches a spell (Mortal Strike, Pyroblast ...): its learn effect
    if (const SpellInfo* s = data_->spellInfo(t->rankSpell[rank]))
        for (int k = 0; k < 3; ++k)
            if (s->effect[k] == 36 && s->triggerSpell[k]) learnSpell(s->triggerSpell[k], true);
    applyPassives(*player_);
    return 0;
}

// Player::UpdateResetTalentsMultiplier: the multiplier drops by one a month (patch 1.11+), but once it reached
// Rate.RespecMinMultiplier (2) it never drops below that - the cost decays to 10 gold, not back to 1
static uint32_t decayedTalentResets(uint32_t mult, int64_t today, int64_t lastDay) {
    if (today <= lastDay) return mult;
    const int64_t months = (today - lastDay) / 30;
    if (months <= 0) return mult;
    const bool clamp = mult >= 2;
    mult = months > (int64_t)mult ? 0 : mult - (uint32_t)months;
    if (clamp && mult < 2) mult = 2;
    return mult;
}

uint32_t World::resetTalentsCost() const {
    // Player::GetResetTalentsCost, vMaNGOS defaults: 1 gold the first time, then 5 gold x the multiplier, at most 50
    const uint32_t mult = decayedTalentResets(talentResets, today, talentResetDay);
    if (!mult) return 10000;
    return std::min<uint32_t>(mult, 10) * 50000;
}

bool World::resetTalents(bool free) {
    if (!data_ || !player_ || !talentPointsSpent()) return false;
    for (const TalentTree* tree : data_->talents.treesFor(profiles_[0].cls))
        for (const Talent* t : data_->talents.talentsOf(tree->id))
            for (uint32_t sp : t->rankSpell) {
                if (!sp) continue;
                if (const SpellInfo* s = data_->spellInfo(sp))
                    for (int k = 0; k < 3; ++k)
                        if (s->effect[k] == 36 && s->triggerSpell[k]) {
                            spellBook_.erase(std::remove(spellBook_.begin(), spellBook_.end(), s->triggerSpell[k]), spellBook_.end());
                            emit(SimEvent::Message, player_->guid, 0, s->triggerSpell[k], 0, 0, 0xFB);   // 0xFB: removed
                        }
                if (knowsWholeSpell(sp)) {
                    spellBook_.erase(std::remove(spellBook_.begin(), spellBook_.end(), sp), spellBook_.end());
                    removeSpellAura(*player_, sp, 0);
                    emit(SimEvent::Message, player_->guid, 0, sp, 0, 0, 0xFB);
                }
            }
    if (!free) {
        talentResets = (uint8_t)std::min<uint32_t>(decayedTalentResets(talentResets, today, talentResetDay) + 1, 10);   // (Rate.RespecMaxMultiplier)
        talentResetDay = today;
    }
    applyPassives(*player_);
    return true;
}

// ---------------------------------------------------------------- gear rules (Player::CanUseItem / CanEquipItem)
uint8_t World::canEquip(uint32_t itemEntry) const {
    if (!data_ || !player_) return 0;
    const ItemTemplate* it = data_->item(itemEntry);
    if (!it) return 0;
    if (it->requiredLevel > player_->level) return 1;
    if (!useSpellEngine()) return 0;
    const CharacterProfile& pr = profiles_[0];
    // a relic fits only its own class, even if the data's class mask is loose: libram paladin, idol druid, totem shaman
    if (it->inventoryType == 28) {
        const uint8_t want = it->subclass == 7 ? 2 : it->subclass == 8 ? 11 : it->subclass == 9 ? 7 : 0;
        if (!want || pr.cls != want) return 2;
    }
    if (const ItemStats* is = data_->itemStat(itemEntry)) {
        const uint32_t cm = is->allowableClass & 0x7FF, rm = is->allowableRace & 0xFF;
        if (cm && cm != 0x7FF && pr.cls && !(cm & (1u << (pr.cls - 1)))) return 2;
        if (rm && rm != 0xFF && pr.race && !(rm & (1u << (pr.race - 1)))) return 2;
        if (is->requiredSkill && skillValue(is->requiredSkill) < is->requiredSkillRank) return 4;
    }
    // CanUseItem: RequiredSpell (an engineer's goggles: Gnomish / Goblin Engineer) - NO_REQUIRED_PROFICIENCY
    if (auto rs = data_->itemReqSpell.find(itemEntry); rs != data_->itemReqSpell.end() && !knows(*player_, rs->second)) return 3;
    // CanUseItem: RequiredHonorRank - no honor ranks offline, so any rank requirement refuses
    if (!honorAllowsItem(itemEntry)) return 6;
    // proficiency (vMaNGOS CanUseItem): the skill of the weapon / armor type must be known (a fishing pole: Fishing);
    // fist weapons ask for Fist Weapons (473) here, though they fight as Unarmed
    if (const uint16_t skill = proficiencySkillOf(it->cls, it->subclass))
        if (!skillValue(skill)) return 3;
    // CanUseItem(Item*): RequiredReputationFaction / Rank - CANT_EQUIP_REPUTATION
    if (!repAllowsItem(itemEntry)) return 5;
    return 0;
}

bool World::honorAllowsItem(uint32_t item) const {
    if (!data_) return true;
    const auto it = data_->itemRank.find(item);
    return it == data_->itemRank.end() || it->second.honor == 0;   // highest rank offline is 0
}
uint16_t World::proficiencySkillOf(uint32_t cls, uint32_t sub) const {
    if (cls == 2 && sub == 13) return 473;   // CanUseItem's fist-weapons override
    return proficiencySkill(cls, sub);
}
std::string World::equipWhy(uint32_t itemEntry) const {
    if (!data_ || !player_) return "";
    const ItemTemplate* it = data_->item(itemEntry);
    if (!it) return "";
    if (it->requiredLevel > player_->level) return "You must reach level " + std::to_string(it->requiredLevel) + " to use that item.";
    const CharacterProfile& pr = profiles_[0];
    // remainders 22 (I6): unique-equipped - one worn already (CanEquipUniqueItem)
    if (const ItemStats* uis = data_->itemStat(itemEntry); uis && (uis->flags & 0x80000u))
        for (int s = 0; s < 19; ++s)
            if (pr.equipment[(size_t)s] == itemEntry) return "You already have one of those equipped (unique-equipped).";
    auto list = [](const std::vector<std::string>& v) {
        std::string o;
        for (size_t i = 0; i < v.size(); ++i) o += (i ? (i + 1 == v.size() ? " and " : ", ") : "") + v[i];
        return o;
    };
    if (const ItemStats* is = data_->itemStat(itemEntry)) {
        static const char* kClass[] = {"Warriors", "Paladins", "Hunters", "Rogues", "Priests", "", "Shamans", "Mages", "Warlocks", "", "Druids"};
        static const char* kRace[] = {"Humans", "Orcs", "Dwarves", "Night Elves", "the Undead", "Tauren", "Gnomes", "Trolls"};
        const uint32_t cm = is->allowableClass & 0x7FF, rm = is->allowableRace & 0xFF;
        if (cm && cm != 0x7FF && pr.cls && !(cm & (1u << (pr.cls - 1)))) {
            std::vector<std::string> v;
            for (int i = 0; i < 11; ++i) if ((cm & (1u << i)) && *kClass[i]) v.push_back(kClass[i]);
            return "Only " + list(v) + " can use that item (your class cannot).";
        }
        if (rm && rm != 0xFF && pr.race && !(rm & (1u << (pr.race - 1)))) {
            std::vector<std::string> v;
            for (int i = 0; i < 8; ++i) if (rm & (1u << i)) v.push_back(kRace[i]);
            return "Only " + list(v) + " can use that item (your race cannot).";
        }
        if (is->requiredSkill && skillValue(is->requiredSkill) < is->requiredSkillRank) {
            const SkillLine* l = data_->skillLines.loaded() ? data_->skillLines.find(is->requiredSkill) : nullptr;
            return "You need " + (l ? l->name : "skill " + std::to_string(is->requiredSkill)) + " " + std::to_string(is->requiredSkillRank) + " to use that item.";
        }
    }
    if (auto rs = data_->itemReqSpell.find(itemEntry); rs != data_->itemReqSpell.end() && !knows(*player_, rs->second)) {
        const SpellInfo* si = data_->spellInfo(rs->second);
        return "Requires " + (si ? si->name : "spell " + std::to_string(rs->second)) + ".";
    }
    if (!honorAllowsItem(itemEntry)) {
        const auto ir = data_->itemRank.find(itemEntry);
        return "You don't have the required rank for that item (requires honor rank " +
               std::to_string(ir != data_->itemRank.end() ? ir->second.honor : 0) + ").";
    }
    if (!repAllowsItem(itemEntry)) {
        auto ir = data_->itemRep.find(itemEntry);
        const auto* f = ir != data_->itemRep.end() ? data_->factionEntry(ir->second.faction) : nullptr;
        return "Your reputation" + (f && !f->name.empty() ? " with " + f->name : std::string()) + " is not high enough to use that item.";
    }
    if (const uint16_t skill = proficiencySkillOf(it->cls, it->subclass))
        if (!skillValue(skill)) {
            if (it->cls == 4) {
                static const char* kArm[] = {"", "cloth", "leather", "mail", "plate", "", "shields"};
                if (it->subclass < 7 && *kArm[it->subclass]) return std::string("You have not learned to wear ") + kArm[it->subclass] + " armor.";
            }
            const SkillLine* l = data_->skillLines.loaded() ? data_->skillLines.find(skill) : nullptr;
            return "You have not learned " + (l ? l->name : "that weapon skill") + ".";
        }
    return "";
}

// ---------------------------------------------------------------- the attack table (SpellCaster::RollMeleeOutcomeAgainst)
uint32_t World::blockValueOf(const Entity& e) const {
    if (!engineChar(e)) return e.level / 2;
    const CharacterProfile& pr = profileOf(e);
    const ItemStats* is = data_ && !slotBrokenFor(pr, 16) ? data_->itemStat(pr.equipment[16]) : nullptr;   // I2: a broken shield blocks nothing
    const UnitSpellState* st = spellStateIf(e);
    float proto = is ? (float)is->block : 0.0f;
    if (e.bot && (pr.heirloomEquipMask & (1u << 16))) proto *= 0.7f;   // (heirloom weakening, as the rest of its stats)
    // I2: aura 158 MOD_SHIELD_BLOCKVALUE is the same flat bucket as the shield's own block (HandleShieldBlockValue)
    const float v = proto + auraTypeSum(e, 158) + (st ? st->stat[0] / 20.0f : 0) - 1.0f;
    return (uint32_t)std::max(0.0f, v * (1.0f + auraTypeSum(e, 150) / 100.0f));   // MOD_SHIELD_BLOCKVALUE_PCT (Shield Specialization)
}

World::MeleeOutcome World::rollMelee(const Entity& a, const Entity& b, const SpellInfo* s, float* glanceMult) {
    if (glanceMult) *glanceMult = 1.0f;
    const bool aPlayer = engineChar(a), bPlayer = engineChar(b);   // (step 8: companions are characters too)
    const CharacterProfile& apr = profileOf(a);
    const CharacterProfile& bpr = profileOf(b);
    const UnitSpellState* as = spellStateIf(a);
    const UnitSpellState* bs = spellStateIf(b);
    const int32_t attackerMax = (int32_t)a.level * 5, victimMax = (int32_t)b.level * 5;
    const int32_t W = (int32_t)weaponSkillOf(a, procHand_ == 17), D = (int32_t)defenseSkillOf(b);
    const int32_t skillDiff = W - victimMax, fullSkillDiff = W - D;
    const int32_t cappedSkillDiff = std::min(attackerMax, W) - victimMax;
    const int32_t blockSkillBonus = bPlayer ? 4 * skillDiff : 10 * skillDiff;
    const int32_t dodgeSkillBonus = blockSkillBonus;
    const int32_t parrySkillBonus = bPlayer ? 4 * skillDiff : cappedSkillDiff < -10 ? 60 * cappedSkillDiff : 20 * cappedSkillDiff;
    const int32_t roll = (int32_t)rng_.below(10000);
    int32_t sum = 0;
    // ranged attacks (Auto Shot, wands, ranged abilities): vMaNGOS rolls only miss and crit for them
    const bool ranged = procHand_ == 17 || (s && (s->dmgClass == 3 || (s->attrEx3 & 0x8000u)));
    const CreatureAIInfo* bai = (!bPlayer && data_) ? data_->creatureAIInfo(b.entry) : nullptr;
    const CreatureAIInfo* aai = (!aPlayer && data_) ? data_->creatureAIInfo(a.entry) : nullptr;
    // miss (GetMeleeMissChance): none against a victim that is not standing, nor for ALWAYS_HIT spells
    if (b.standState == 0 && !(s && (s->attrEx3 & 0x40000u))) {
        float miss = 5.0f;
        // dual wield: white swings miss 19 % more, both hands (GetMeleeMissChance: HaveOffhandWeapon - a broken
        // off hand does not count, CanUseEquippedWeapon; a creature's virtual off-hand weapon does), but not
        // while a next-swing spell (Heroic Strike, Cleave) is queued or a physical spell is being cast/channelled
        if (!s && !ranged) {
            bool offhand = false;
            if (aPlayer) {
                if (apr.equipment[16] && !slotBrokenFor(apr, 16))
                    if (const ItemTemplate* oh = data_->item(apr.equipment[16])) offhand = oh->cls == 2;
            } else if (a.objType == 3) {
                offhand = (a.virtInfo[1][0] & 0xFF) == 2;   // ITEM_CLASS_WEAPON in the off-hand virtual slot
            }
            const SpellInfo* cur = as && as->castSpell ? data_->spellInfo(as->castSpell) : nullptr;
            const SpellInfo* chan = as && as->channelSpell ? data_->spellInfo(as->channelSpell) : nullptr;
            if (offhand && !(as && as->nextSwingSpell) && !(cur && cur->school == 0) && !(chan && chan->school == 0)) miss += 19.0f;
        }
        const float bonus = bPlayer ? fullSkillDiff * 0.04f : fullSkillDiff < -10 ? fullSkillDiff * 0.2f : fullSkillDiff * 0.1f;
        miss -= bonus;
        if (!bPlayer && b.level < 10) miss *= b.level / 10.0f;
        float hit = as ? (ranged ? as->hitRanged : procHand_ == 16 ? as->hitOff : as->hit) : 0.0f;   // I2: hit is weapon-based per hand
        if (s && aPlayer) hit = applySpellMod(a, *s, 16, hit);   // SPELLMOD_RESIST_MISS_CHANCE
        if (fullSkillDiff < -10 && hit > 0) hit -= 1.0f;
        miss -= hit;
        miss -= auraTypeSum(b, (procHand_ == 17 || (s && s->dmgClass == 3)) ? 185 : 184);   // MOD_ATTACKER_MELEE / RANGED_HIT_CHANCE (the victim's auras)
        miss = std::min(60.0f, std::max(0.0f, miss));
        const int32_t m = (int32_t)(miss * 100);
        if (m > 0 && roll < (sum += m)) return MeleeMiss;
    }
    // RollMeleeOutcomeAgainst: after miss, before everything else, a melee/ranged spell of a
    // mechanic rolls the victim's MOD_MECHANIC_RESISTANCE for that mechanic (Surefooted against
    // Hamstring's snare, Unyielding Faith against a fear) - resisted whole, no damage, no aura.
    // The band is cumulative on the miss band, exactly as upstream's tmp.
    if (s && s->mechanic) {
        const int32_t r = (int32_t)(mechanicResistOf(b, s->mechanic) * 100.0f);
        sum += r;
        if (roll < sum) return MeleeResist;
    }
    // SpellEntry::CanCrit: not with SPELL_ATTR_EX2_CANT_CRIT, and only for spells that deal damage or heal
    bool canCrit = !s || !(s->attrEx2 & 0x20000000u);
    if (s && canCrit) {
        canCrit = false;
        for (int k = 0; k < 3; ++k)
            switch (s->effect[k]) { case 2: case 9: case 10: case 17: case 31: case 58: case 62: case 121: case 136: canCrit = true; break; default: break; }
    }
    if (canCrit && bPlayer && b.standState != 0 && (!aPlayer || (as && as->crit > 0)))
        return MeleeCrit;   // RollMeleeOutcomeAgainst: a player who is not standing is always crit
    const bool behind = [&] {
        float d = std::atan2(a.y - b.y, a.x - b.x) - b.o;
        while (d > 3.14159f) d -= 6.28318f;
        while (d < -3.14159f) d += 6.28318f;
        return std::fabs(d) > 1.5708f;
    }();
    const bool busy = (bs && (bs->castSpell || bs->channelSpell || bs->stunned)) || b.castSpell || b.stunnedUntilMs > now_;
    bool canDodge = !(bPlayer && behind), canParry = !behind, canBlock = !behind;
    // glancing: the player's (and its pets') swings at creatures; crushing: creatures, not pets, not NO_CRUSHING_BLOWS
    const bool aPlayerSide = aPlayer || (a.petOwner && entity(a.petOwner) && engineChar(*entity(a.petOwner)));
    const bool bPlayerSide = bPlayer || (b.petOwner && entity(b.petOwner) && engineChar(*entity(b.petOwner)));
    bool canGlance = aPlayerSide && !bPlayerSide && (!s || (s->attributes & 0x404));
    bool canCrush = !aPlayer && !a.bot && !a.petOwner && !(data_ && (data_->staticFlags2(a.entry) & 0x10u)) && (!s || (s->attributes & 0x404));
    // only spells with SPELL_ATTR_EX3_COMPLETELY_BLOCKED (and white swings) can be blocked
    if (s) canBlock = canBlock && (s->attrEx3 & 0x8u);
    if (bai && (bai->flagsExtra & 0x4u)) canParry = false;    // CREATURE_FLAG_EXTRA_NO_PARRY
    if (bai && (bai->flagsExtra & 0x10u)) canBlock = false;   // CREATURE_FLAG_EXTRA_NO_BLOCK
    if (!bPlayer && b.creatureType == 11) canDodge = canParry = canBlock = false;   // totems
    if (s && (s->attributes & 0x200000u)) canDodge = canParry = canBlock = false;   // SPELL_ATTR_NO_ACTIVE_DEFENSE
    if (ranged) canDodge = canParry = canBlock = canGlance = canCrush = false;
    // dodge
    if (canDodge && !busy) {
        int32_t dodge = (int32_t)((bPlayer ? (bs ? bs->dodge : 0.0f) : 5.0f + (bs ? bs->dodge : 0.0f)) * 100) - dodgeSkillBonus;
        if (!bPlayer && b.level < 10) dodge = (int32_t)(dodge * (b.level / 10.0f));
        if (dodge > 0 && roll < (sum += dodge)) return MeleeDodge;
    }
    // parry
    if (canParry && !busy) {
        float base;
        if (bPlayer) base = bs && bpr.equipment[15] ? bs->parry : 0.0f;
        else base = 5.0f + (bs ? bs->parry : 0.0f);
        if (base > 0) {
            int32_t parry = (int32_t)(base * 100) - parrySkillBonus;
            if (!bPlayer && b.level < 10) parry = (int32_t)(parry * (b.level / 10.0f));
            if (parry > 0 && roll < (sum += parry)) return MeleeParry;
        }
    }
    // glancing (the player's swings at higher creatures)
    if (canGlance) {
        const int32_t w = std::min(W, attackerMax);
        int32_t g = (10 + (D - w) * 2) * 100;
        g = std::max(0, std::min(4000, g));
        if (roll < (sum += g)) {
            if (glanceMult) {
                const int32_t sd = D - W;
                float low = 1.3f - 0.05f * sd, high = 1.2f - 0.03f * sd, lowCap = 0.91f, highCap = 0.99f;
                if (wandUser(apr.cls)) { low -= 0.7f; high -= 0.3f; lowCap = 0.6f; }
                low = std::min(lowCap, std::max(0.01f, low));
                high = std::min(highCap, std::max(0.2f, high));
                if (high < low) std::swap(high, low);
                *glanceMult = low + (high - low) * frand01(rng_);
            }
            return MeleeGlancing;
        }
    }
    // block
    if (canBlock && !busy) {
        float base;
        if (bPlayer) {
            const ItemStats* sh = data_ ? data_->itemStat(bpr.equipment[16]) : nullptr;
            base = bs && sh && sh->block && !slotBrokenFor(bpr, 16) ? bs->block : 0.0f;   // (GetUnitBlockChance: not with a broken shield)
        } else {
            base = 5.0f + (bs ? bs->block : 0.0f);
        }
        if (base > 0) {
            int32_t block = (int32_t)(base * 100) - blockSkillBonus;
            if (!bPlayer && block > 500) block = 500;
            if (!bPlayer && b.level < 10) block = (int32_t)(block * (b.level / 10.0f));
            if (block > 0 && roll < (sum += block)) return MeleeBlock;
        }
    }
    // crit (GetUnitCriticalChance)
    if (canCrit) {
        float crit = aPlayer ? (as ? (procHand_ == 16 ? as->offCrit : as->crit) : 0.0f) : 5.0f + (as ? as->crit : 0.0f);   // F2: off-hand skill
        if (s && aPlayer) crit = applySpellMod(a, *s, 7, crit);   // SPELLMOD_CRITICAL_CHANCE
        crit += auraTypeSum(b, (procHand_ == 17 || (s && s->dmgClass == 3)) ? 188 : 187);   // MOD_ATTACKER_MELEE / RANGED_CRIT_CHANCE (Sleight of Hand ...)
        const int32_t sd = W - D, capped = std::min(attackerMax, W) - D;
        crit += (bPlayer || sd > 0) ? sd * 0.04f : capped * 0.2f;
        const int32_t c = (int32_t)(std::max(0.0f, crit) * 100);
        if (c > 0 && roll < (sum += c)) return MeleeCrit;
    }
    // crushing blows (creatures 3+ levels above the player)
    if (canCrush) {
        if (aai && (aai->flagsExtra & 0x2000u)) return MeleeCrushing;   // CREATURE_FLAG_EXTRA_ALWAYS_CRUSH
        int32_t t = std::min(D, victimMax);
        t = attackerMax - t;
        if (t >= 15) {
            t = t * 200 - 1500;
            if (roll < (sum += t)) return MeleeCrushing;
        }
    }
    return MeleeNormal;
}

World::MeleeOutcome World::meleeHit(Entity& a, Entity& b, int32_t damage, const SpellInfo* s, uint8_t school, uint32_t nowMs) {
    float glance = 1.0f;
    const MeleeOutcome o = rollMelee(a, b, s, &glance);
    const uint32_t spell = s ? s->id : 0;
    uint32_t procEx = 0;
    uint8_t flags = 0;
    int32_t d = damage;
    if (!s && hasAuraTypeRaw(a, 67)) d = std::max(1, d / 10);   // SPELL_AURA_MOD_DISARM: the weapon is gone (fists)
    if (d > 0 && a.objType != 0 && b.creatureType) {   // MOD_DAMAGE_DONE_VERSUS: Humanoid / Beast / ... Slaying, as a percent
        const float vs = auraTypeSum(a, 168, 1 << (b.creatureType - 1));
        if (vs != 0) d = std::max(1, (int32_t)(d * (1.0f + vs / 100.0f)));
    }
    switch (o) {
        case MeleeMiss: procEx = 0x4; break;
        case MeleeResist: procEx = 0x8; break;   // PROC_EX_RESIST
        case MeleeDodge: procEx = 0x10; break;
        case MeleeParry: procEx = 0x20; break;
        case MeleeGlancing: d = (int32_t)(d * glance); procEx = 0x1; break;
        case MeleeBlock: {
            procEx = 0x40;
            const int32_t bv = (int32_t)blockValueOf(b);
            if (bv >= d) d = 0; else d -= bv;
            if (d > 0) procEx |= 0x1;
            break;
        }
        case MeleeCrit: {
            float bonus = (float)d;   // melee crits double
            if (s && engineChar(a)) bonus = applySpellMod(a, *s, 15, bonus);   // SPELLMOD_CRIT_DAMAGE_BONUS
            if (b.creatureType) bonus *= 1.0f + auraTypeSum(a, 169, 1 << (b.creatureType - 1)) / 100.0f;   // MOD_CRIT_DAMAGE_BONUS_CREATURE (Slaying)
            d += (int32_t)bonus;
            flags |= 2;
            procEx = 0x2;
            break;
        }
        case MeleeCrushing: d += d / 2; procEx = 0x1; break;
        default: procEx = 0x1; break;
    }
    // Overpower / Revenge / Riposte: a dodge, parry or block opens the attacker's or the defender's reactive ability
    // (Unit::ProcDamageAndSpellFor's reactives: the victim's DEFENSE state on a dodge (not a rogue's), a parry (a hunter's own
    // HUNTER_PARRY state and a combo point instead) or a block; the attacking warrior's Overpower on a dodge, a combo point each)
    if (engineChar(b) && (o == MeleeDodge || o == MeleeParry || o == MeleeBlock)) {
        UnitSpellState& bs = spellState(b);
        const uint8_t bc = profileOf(b).cls;
        auto start = [&](int r) { bs.reactiveEnd[r] = nowMs + 4000; bs.reactiveTarget[r] = a.guid; };
        if (o == MeleeDodge) { if (bc != 4) start(1); }
        else if (o == MeleeParry) {
            if (bc == 3) {
                start(2);
                if (bs.comboTarget != a.guid) { bs.comboTarget = a.guid; bs.comboPoints = 0; }
                bs.comboPoints = (uint8_t)std::min(5, bs.comboPoints + 1);
            } else start(1);
        } else start(1);
    }
    if (o == MeleeDodge && a.self && profileOf(a).cls == 1) {
        UnitSpellState& as = spellState(a);
        if (as.comboTarget != b.guid) { as.comboTarget = b.guid; as.comboPoints = 0; }
        as.comboPoints = (uint8_t)std::min(5, as.comboPoints + 1);
        as.reactiveEnd[5] = nowMs + 4000; as.reactiveTarget[5] = b.guid;
    }
    if (o == MeleeParry) {   // Unit::DealMeleeDamage parry haste: the sooner of the two timers (off hand only if it
        // is sooner) - remaining in (20 %, 60 %] of its swing time drops to 20 %, over 60 % loses 40 % of the swing
        const UnitSpellState* bs2 = spellStateIf(b);
        const bool offSooner = bs2 && bs2->nextOffSwingMs && bs2->nextOffSwingMs < b.nextSwingMs &&
                               (engineChar(b) ? bs2->offAttackMs != 0 : (b.virtInfo[1][0] & 0xFF) == 2);
        uint32_t& timer = offSooner ? spellState(b).nextOffSwingMs : b.nextSwingMs;
        const uint32_t swingMs = offSooner && engineChar(b) ? bs2->offAttackMs : b.attackMs;
        if (swingMs && timer > nowMs) {
            const uint32_t rem = timer - nowMs, p20 = swingMs / 5, p60 = swingMs * 3 / 5;
            if (rem > p20 && rem <= p60) timer = nowMs + p20;
            else if (rem > p60) timer = nowMs + rem - 2 * p20;
        }
    }
    if ((o == MeleeDodge || o == MeleeParry) && d > 0 && !s) rageFromDamage(a, d * 3 / 4, true);   // (vMaNGOS: rage on a dodge / parry)
    if (o == MeleeMiss || o == MeleeResist || o == MeleeDodge || o == MeleeParry || d <= 0) {
        emit(SimEvent::Damage, a.guid, b.guid, spell, 0, school,
             (uint8_t)(o == MeleeResist ? 0x40 : o == MeleeMiss ? (s ? 0x10 : 1) : o == MeleeBlock ? 0x20 : 0x08));
        if (b.objType == 3) addThreat(b, a.guid, 1);
        if (b.objType == 3 && !b.victim) { b.victim = a.guid; b.target = a.guid; b.aiState = 1; }
    } else {
        // parity audit I2: a white swing / shot takes its weapon's primary school (an elemental weapon is
        // resisted, not armor-reduced), and its secondary entries land as their own subdamages - outcome
        // multiplier on all, block only on the main, no AP/flat on the extras (Unit::CalculateDamage)
        const int handIdx = procHand_ == 16 ? 1 : procHand_ == 17 ? 2 : 0;
        const UnitSpellState* ast = engineChar(a) ? spellStateIf(a) : nullptr;
        // A weapon-damage spell already summed the secondary entries into its damage (I2, in
        // applyEffect); a school-damage ability (Arcane Shot, Bloodthirst) never takes them.
        // Only a white swing and the auto-repeat shot land them as subdamages, and never in a
        // feral form, where the weapon's entries past the primary are zeroed upstream.
        const bool weaponSwing = ast && ast->form != 1 && ast->form != 5 && ast->form != 8 &&
                                 (!s || (procHand_ == 17 && isAutoRepeat(*s)));
        if (weaponSwing && !s && ast->weaponSchool[handIdx]) school = ast->weaponSchool[handIdx];
        engineDamage(a, b, d, spell, school, nowMs, flags, false);
        if (weaponSwing && b.alive()) {
            const float factor = o == MeleeCrit ? 2.0f : o == MeleeGlancing ? glance : o == MeleeCrushing ? 1.5f : 1.0f;
            for (int k = 0; k < 4 && b.alive(); ++k) {
                const float lo = ast->extraDmgMin[handIdx][k], hi = ast->extraDmgMax[handIdx][k];
                if (hi <= 0) continue;
                const uint8_t sch = ast->extraDmgSchool[handIdx][k];
                const float roll = lo + (hi - lo) * frand01(rng_);
                const int32_t extra = (int32_t)(roll * factor * ast->dmgDoneMult[sch]);
                if (extra > 0) engineDamage(a, b, extra, spell, sch, nowMs, flags, false);
            }
        }
        if (d > 0 && a.alive() && &a != &b)   // SPELL_AURA_DAMAGE_SHIELD (Thorns, Retribution Aura): the attacker takes it back
            if (const UnitSpellState* bs = spellStateIf(b)) {
                struct Back { uint32_t spell; int32_t amount; uint8_t school; };
                Back back[8]; int nb = 0;
                for (int i = 0; i < bs->auraCount && nb < 8; ++i)
                    for (int k = 0; k < 3 && nb < 8; ++k)
                        if ((bs->auras[i].effMask & (1 << k)) && bs->auras[i].type[k] == 15 && bs->auras[i].amount[k] > 0) {
                            const uint32_t mask = (uint32_t)bs->auras[i].misc[k];
                            uint8_t sch = 0; while (sch < 6 && !(mask & (1u << sch))) ++sch;
                            back[nb++] = {bs->auras[i].spell, bs->auras[i].amount[k] * std::max<uint8_t>(1, bs->auras[i].stacks), sch};
                        }
                for (int i = 0; i < nb && a.alive(); ++i) engineDamage(b, a, back[i].amount, back[i].spell, back[i].school, nowMs, 0, false);
            }
    }
    // weapon and defense skills, procs (attacker: done melee (spell) hit, victim: taken)
    // (vMaNGOS ProcSkillsAndReactives: Bloodthirst, Hammer of Wrath ... - a spell that does not need a weapon - teach nothing)
    if (!s || s->equippedItemClass == 2) {
        if (a.self) combatSkillGain(a, b, false);
        if (b.self) combatSkillGain(b, a, true);
    }
    const uint32_t doneFlag = s ? 0x10 : 0x4, takenFlag = s ? 0x20 : 0x8;
    procEvent(a, &b, doneFlag, procEx, s, d, nowMs);
    if (b.alive()) procEvent(b, &a, takenFlag, procEx, s, d, nowMs);
    // batch C / remainders 18 (I5): the attacker's chance-on-hit items. A white swing or shot procs
    // when it affects the victim and is not dodged or parried (DealMeleeDamage: HITINFO_AFFECTS_VICTIM),
    // so a fully blocked or absorbed swing still procs but a miss does not. A weapon ability procs
    // whatever the outcome - missed, dodged, parried, resisted or no damage at all (Spell::DoSpellHitOnUnit
    // calls CastItemCombatSpell before the miss return; CanTriggerWeaponProcs is a weapon spell at combat
    // range, or SPELL_CUSTOM_TRIGGER_WEAPON_PROCS). Before, every proc needed damage dealt, so a dodged
    // Sinister Strike or a blocked swing never procced the weapon.
    const bool weaponAbility = s && ((s->equippedItemClass == 2 && s->rangeIndex == 2) || (s->customFlags & 0x2000u));
    const bool swingProcs = (!s || (procHand_ == 17 && isAutoRepeat(*s))) && o != MeleeMiss && o != MeleeResist && o != MeleeDodge && o != MeleeParry;   // (the auto-repeat shot is the ranged white swing; a ranged ability procs nothing upstream)
    if ((weaponAbility || swingProcs) && b.alive() && &a != &b && (a.self || a.bot)) itemCombatProcs(a, b, nowMs);
    return o;
}

// ---------------------------------------------------------------- spell modifiers
// Unit::GetSpellModOwner: a character is its own; a pet or totem takes the spell modifiers of its owner's talents
const Entity* World::spellModOwner(const Entity& e) const {
    if (engineChar(e)) return &e;
    if (e.petOwner && (e.petKind == 1 || e.petKind == 3))
        if (const Entity* o = entity(e.petOwner); o && engineChar(*o)) return o;
    return nullptr;
}

float World::applySpellMod(const Entity& caster, const SpellInfo& s, uint32_t op, float base, bool consume) {
    const Entity* modOwner = spellModOwner(caster);
    if (!modOwner || !data_) return base;   // (step 8: companions' talents too)
    auto it = spellState_.find(modOwner->guid);
    if (it == spellState_.end()) return base;
    UnitSpellState& st = it->second;
    if (s.attrEx3 & 0x20000000) return base;   // SPELL_ATTR_EX3_IGNORE_CASTER_MODIFIERS
    float flat = 0, pct = 0;
    bool instant = false;
    for (int i = 0; i < st.auraCount; ++i) {
        EAura& a = st.auras[i];
        const SpellInfo* src = data_->spellInfo(a.spell);
        if (!src || src->family != s.family) continue;
        for (int k = 0; k < 3; ++k) {
            if (!(a.effMask & (1 << k))) continue;
            // Frost Warding (11189, 28332) / Improved Fire Ward (11094, 13043): the dummy aura becomes a flat RESIST_MISS_CHANCE
            // spellmod on the ward (Frost Ward 0x100, Fire Ward 0x8) - the ward's reflect chance (SpellAuras HandleAuraModifier)
            if (op == 16 && a.type[k] == 4 && (a.spell == 11189 || a.spell == 28332 || a.spell == 11094 || a.spell == 13043)) {
                const uint64_t wardMask = (a.spell == 11189 || a.spell == 28332) ? 0x100ull : 0x8ull;
                if (s.familyFlags & wardMask) flat += (float)a.amount[k];
                continue;
            }
            if (a.type[k] != A_ADD_FLAT_MODIFIER && a.type[k] != A_ADD_PCT_MODIFIER) continue;
            if ((uint32_t)a.misc[k] != op) continue;
            if (!(s.familyFlags & data_->affectMask(*src, k))) continue;
            const int32_t v = a.amount[k];
            if (a.type[k] == A_ADD_FLAT_MODIFIER) flat += (float)v;
            else {
                if (base == 0.0f) continue;
                if (op == 10 && base >= 10000.0f && v <= -100) continue;
                pct += (float)v;
                if (op == 10 && v == -100) instant = true;
            }
            if (consume && a.charges > 0 && --a.charges == 0) a.endMs = now_;   // (Clearcasting, Nature's Swiftness ...)
        }
    }
    if (instant) return 0.0f;
    const float diff = (base + flat) * pct / 100.0f + flat;
    return base + diff;
}

// ---------------------------------------------------------------- procs (Unit::ProcDamageAndSpellFor, the 1.12 flags)
// SPELL_AURA_OVERRIDE_CLASS_SCRIPTS procs (Unit::HandleOverrideClassScriptAuraProc): the spell a script id fires, 0 when this proc is not one
static uint32_t overrideScriptTrigger(int32_t script, const Entity& victim, const SpellInfo* procSpell) {
    const bool heal = procSpell && (procSpell->effect[0] == 10 || procSpell->effect[1] == 10 || procSpell->effect[2] == 10);
    auto druid = [&](const char* n) { return procSpell && procSpell->family == 7 && procSpell->name.rfind(n, 0) == 0; };
    switch (script) {
        case 4309: case 1973: case 1975: return 17941;                       // Nightfall (Shadow Trance)
        case 4086: case 4087: return 24406;                                  // Improved Mend Pet
        case 3656: return heal ? 23402 : 0;                                  // Corrupted Healing: direct heals only
        case 4533:                                                           // Druid T3 (Rejuvenation): the target gets mana / rage / energy
            if (!druid("Rejuvenation")) return 0;
            return victim.powerType == 0 ? 28722 : victim.powerType == 1 ? 28723 : victim.powerType == 3 ? 28724 : 0;
        case 4537: return druid("Regrowth") ? 28750 : 0;                     // Druid T3 (Regrowth)
        case 836: case 988: case 989:                                        // Improved Blizzard (ranks 1-3): a Blizzard hit chills its target
            if (!procSpell || procSpell->visual != 259) return 0;
            return script == 836 ? 12484 : script == 988 ? 12485 : 12486;
        default: return 0;
    }
}
static bool overrideScriptProc(int32_t script, int32_t amount, const Entity&, const Entity& victim, uint32_t, const SpellInfo* procSpell, size_t) {
    (void)amount;
    return overrideScriptTrigger(script, victim, procSpell) != 0;
}

// Judgement of Light / Wisdom (the debuff on the target): the spell the attacker gets (Unit::HandleProcTriggerSpellAuraProc's table)
static uint32_t judgementTrigger(uint32_t aura) {
    switch (aura) {
        case 20185: return 20267; case 20344: return 20341; case 20345: return 20342; case 20346: return 20343;   // Light
        case 20186: return 20268; case 20354: return 20352; case 20355: return 20353;                               // Wisdom
        default: return 0;
    }
}

void World::procEvent(Entity& actor, Entity* other, uint32_t procFlags, uint32_t procEx, const SpellInfo* procSpell,
                      int32_t amount, uint32_t nowMs) {
    if (procSpell && other && (procFlags & 0x15554u) && !(procEx & 0x80000u)) {   // a deal-side hit of a spell: its event for this target is out
        if (procFiredLog_.size() > 256) procFiredLog_.clear();
        procFiredLog_.push_back({procSpell->id, other->guid});
    }
    if (!data_ || procDepth_ > 2) return;
    auto it = spellState_.find(actor.guid);
    if (it == spellState_.end()) return;
    ++procDepth_;
    struct Fire { uint32_t spell; uint64_t target; int32_t damage; uint8_t school; uint64_t by = 0; int32_t bp = INT32_MIN; };   // by: who casts it (0: the aura's owner); bp: custom basepoints
    std::vector<Fire> fire;
    std::vector<std::pair<int, int>> dummyProcs;   // (aura index, effect)
    UnitSpellState& st = it->second;
    for (int i = 0; i < st.auraCount; ++i) {
        EAura& a = st.auras[i];
        const SpellInfo* s = data_->spellInfo(a.spell);
        if (!s) continue;
        auto pe = data_->procEvents.find(a.spell);
        const ProcEvent* ev = pe != data_->procEvents.end() ? &pe->second : nullptr;
        // (a lower rank's proc event is the chain's first rank's in vMaNGOS)
        if (!ev) {
            auto ch = data_->spellChain.find(a.spell);
            if (ch != data_->spellChain.end() && ch->second.first) {
                auto pf = data_->procEvents.find(ch->second.first);
                if (pf != data_->procEvents.end()) ev = &pf->second;
            }
        }
        const uint32_t flags = ev && ev->procFlags ? ev->procFlags : s->procFlags;
        if (!(flags & procFlags)) continue;
        const uint32_t evEx = ev ? ev->procEx : 0;
        if (s->procCharges && procSpell && !(procEx & 0x80000u) && a.startMs == nowMs) continue;   // a charged buff the cast's end just gave (Clearcasting) is for the next cast, not this one's hit
        const bool isVictimSide = (procFlags & 0x1AAAA8u) != 0;   // the TAKE_* flags
        // SpellMgr::IsSpellProcEventCanTriggeredBy: a proc is either for a cast's end or for its hit
        if ((procEx & 0x80000u) != (evEx & 0x80000u)) continue;
        // (Unit::IsTriggeredAtSpellProcEvent: the hard-coded checks before the proc event data)
        if (procSpell && !(procEx & 0x80000u)) {
            if (a.spell == 9799 || a.spell == 25988) { if (!((procFlags & 0x20000u) && (procEx & 0x2u))) continue; }   // Eye for an Eye
            if (s->icon == 79 && s->family == 10) {   // Improved Lay on Hands: only Lay on Hands, from the paladin's own side
                if (!(procSpell->family == 10 && procSpell->icon == 79 && procSpell->category == 56 && !isVictimSide)) continue;
            }
            if (s->icon == 79 && s->family == 6) {   // Inspiration: a crit of Prayer of Healing, Heal, Flash Heal or Greater Heal
                if (!((procSpell->family == 6 && (procSpell->familyFlags & 0x10001E00ull)) && (procEx & 0x2u) && (procFlags & 0x4000u))) continue;
            }
            if (a.spell == 16864) continue;   // Omen of Clarity: white hits only
        }
        const bool alwaysTrigger = (flags & (0x1u | 0x2u | 0x200000u)) != 0;   // heartbeat, kill, trap activation
        if (!alwaysTrigger) {
            if (ev) {
                if (!procSpell) { if (ev->schoolMask && !(ev->schoolMask & 1u)) continue; }   // a swing is Normal school
                else {
                    if (ev->schoolMask && !(ev->schoolMask & (1u << std::min<uint32_t>(procSpell->school, 6)))) continue;
                    if (ev->family && ev->family != procSpell->family) continue;
                }
            }
            if (evEx == 0) {
                if ((procFlags & 0xC0000u) && (procEx & 0x40000u)) continue;   // no periodic heals without an extra requirement
                if (!(procEx & 0x3u)) continue;
            } else if (!(evEx & 0x10000u)) {   // PROC_EX_EX_TRIGGER_ALWAYS
                if ((evEx & 0x20000u) && ((procFlags & 0xC0000u) || (procSpell && (procSpell->aura[0] == 3 || procSpell->aura[1] == 3 || procSpell->aura[2] == 3 || procSpell->aura[0] == 8 || procSpell->aura[1] == 8 || procSpell->aura[2] == 8)))) continue;   // PROC_EX_NO_PERIODIC
                if (!(evEx & procEx)) continue;
            }
        }
        if (procSpell && procSpell->id == a.spell) continue;
        if (a.spell == 14076 || a.spell == 14094 || a.spell == 14095) continue;   // Improved Sap is rolled in the Sap cast, never as a proc
        if (actor.extraAtk) {   // Flurry can't proc on additional windfury attacks; no extra attack spell at an extra attack (Reckoning's excepted)
            if (s->icon == 108 && s->visual == 2759) continue;
            bool blocked = false;
            for (int k = 0; k < 3; ++k)
                if (a.type[k] == A_PROC_TRIGGER_SPELL && s->triggerSpell[k] && s->triggerSpell[k] != 20178)
                    if (const SpellInfo* ts = data_->spellInfo(s->triggerSpell[k]))
                        if (ts->effect[0] == 19 || ts->effect[1] == 19 || ts->effect[2] == 19) blocked = true;
            if (blocked) continue;
        }
        if ((a.spell == 5118 || a.spell == 13159) && amount <= 1) continue;
        if (a.spell == 28200 && procSpell) {   // Talisman of Ascendance: not on area or script-effect spells
            // vMaNGOS IsAreaOfEffectSpell checks targetA and targetB of all three effects (IsAreaEffectTarget's
            // set), not just the first effect's targetA - Frost Nova / Arcane Explosion / Consecration carry
            // the area target in targetB and slipped through
            bool area = procSpell->effect[0] == 77;
            for (int k = 0; k < 3 && !area; ++k)
                for (uint32_t tg : {procSpell->targetA[k], procSpell->targetB[k]})
                    if (tg == 7 || tg == 8 || tg == 15 || tg == 16 || tg == 20 || tg == 24 || tg == 28 || tg == 30 ||
                        tg == 31 || tg == 33 || tg == 34 || tg == 37 || tg == 52 || tg == 56 || tg == 61) area = true;
            if (area) continue;
        }
        // Unit::HandleTriggers: a proc aura whose spell wants AURA_STATE_HEALTHLESS_20_PERCENT (2) on its
        // target only procs while that target is alive and strictly below 20 % health (Deadly Swiftness
        // 31255, the one such aura - its handler's own health check is commented out in vMaNGOS, the
        // caller's gate is the real one). Before the chance roll, so a gated hit spends no cooldown.
        if (s->targetAuraState == 2 && (!other || !other->alive() || (int64_t)other->hp * 5 >= (int64_t)other->maxHp)) continue;
        if (s->family == 5 && s->icon == 11 && other == &actor) continue;               // Consequences (Flames of ...): not on itself
        if (a.spell == 28845 && !(actor.hp + amount >= (int32_t)actor.maxHp / 5 && actor.hp < (int32_t)actor.maxHp / 5)) continue;   // Cheat Death: only the hit that takes it below 20 %
        if ((s->triggerSpell[0] == 15250 || s->triggerSpell[1] == 15250 || s->triggerSpell[2] == 15250) && (!other || other->guid != actor.victim)) continue;   // Setup: the main target only
   // Aspect of the Cheetah / Pack: the proc is ignored for amounts of 1 or less
        // chance: procs per minute from the weapon's speed, a custom chance, or the spell's own
        float chance = (float)s->procChance;
        if (ev && ev->chance > 0) chance = ev->chance;
        if (ev && ev->ppm > 0) chance = (float)std::max<uint32_t>(1000, actor.attackMs) * ev->ppm / 600.0f;   // GetPPMProcChance (%)
        if (chance <= 0) chance = 100.0f;
        chance = applySpellMod(actor, *s, 18, chance);   // SPELLMOD_CHANCE_OF_SUCCESS (Improved Aspect of the Hawk, Improved Drain Soul ...)
        if (a.procReadyMs && nowMs < a.procReadyMs) continue;
        if (frand01(rng_) * 100.0f >= chance) continue;
        if (ev && ev->cooldownMs) a.procReadyMs = nowMs + ev->cooldownMs;
        bool used = false;
        bool fireDummy = false;
        bool anyEff = false, failed = false, anyOk = false;   // (the aura-proc handler results: a FAILED one keeps the charge)
        for (int k = 0; k < 3; ++k) {
            if (!(a.effMask & (1 << k))) continue;
            // Unit::HandleTriggers / Aura::CanProcFrom, per effect: the proc event's family mask of the effect, else the aura's own
            // class mask (spell_affect); with neither (or a school mask) only an active hit or crit counts
            if (procSpell) {
                bool ok;
                if (ev && ev->mask[k]) ok = (procSpell->familyFlags & ev->mask[k]) != 0;
                else {
                    uint64_t mask = data_->affectMask(*s, k);
                    if (!mask && ev) mask = ev->mask[k];
                    if ((ev && ev->schoolMask) || !mask) {
                        if (evEx & 0x10000u) ok = true;
                        else if (evEx == 0) ok = (procEx & 0x3u) && amount != 0;
                        else ok = !((evEx & 0x3u & procEx) && amount == 0 && !(evEx & 0x1FCu & procEx));
                    } else ok = (mask & procSpell->familyFlags) != 0;
                }
                if (!ok) continue;
            }
            if (a.type[k] == 85 || a.type[k] == 149) continue;   // HandleCantTrigger (MOD_POWER_REGEN, RESIST_PUSHBACK)
            anyEff = true;
            {   // the aura types with a proc handler of their own (UnitAuraProcHandler.cpp)
                bool hf = false;
                const uint32_t schoolBit = procSpell ? (1u << std::min<uint32_t>(procSpell->school, 6)) : 1u;
                switch (a.type[k]) {
                    case 138:   // HandleHasteAuraProc: Flurry's last-charge crit re-applies the buff and keeps the charge
                        hf = s->icon == 108 && s->visual == 2759 && a.charges <= 1 && (procEx & 0x2u); break;
                    case 65:    // HandleModCastingSpeedNotStackAuraProc (Nature's Grace): only a spell with a cast time
                        hf = !(procSpell && data_->castTimeMs(*procSpell, actor.level) != 0); break;
                    case 72: case 73:   // HandleModPowerCostSchoolAuraProc (Elemental Focus ...): a spell of the school that costs something
                        hf = !procSpell || (procSpell->manaCost == 0 && procSpell->manaCostPct == 0) || !((uint32_t)a.misc[k] & schoolBit); break;
                    case 74:    // HandleReflectSpellsSchoolAuraProc
                        hf = !procSpell || !((uint32_t)a.misc[k] & schoolBit); break;
                    case 77: case 117:   // HandleMechanicImmuneResistanceAuraProc
                        hf = !procSpell || procSpell->mechanic != (uint32_t)a.misc[k]; break;
                    case 13:    // HandleModDamageAuraProc: the aura's school mask against the spell's (a swing is physical)
                        hf = !(((uint32_t)a.misc[k]) & (procSpell ? schoolBit : 1u)); break;
                    case 22:    // HandleModResistanceAuraProc: Inner Fire only at real damage
                        hf = s->family == 6 && (s->familyFlags & 0x2ull) && amount == 0; break;
                    default: break;
                }
                if (hf) failed = true; else anyOk = true;
            }
            if (a.type[k] == 109 && s->triggerSpell[k] && other) {   // SPELL_AURA_ADD_TARGET_TRIGGER (Frostbite, Improved Scorch, Shadow Weaving, Healing Way): the victim of the hit gets the spell
                // Unit::HandleAddTargetTriggerAuraProc: its own roll of the first effect's raw base points (a Blizzard tick: an eighth);
                // three spells give the trigger to the caster, a hit on itself fails
                float tchance = (float)s->basePoints[0];
                if (s->family == 3 && (s->familyFlags & 0x80ull)) tchance /= 8.0f;
                if (s->basePoints[0] == -1 || frand01(rng_) * 100.0f >= tchance) { failed = true; continue; }
                const bool onSelf = s->id == 17768 || s->id == 24392 || s->id == 14179;
                if (!onSelf && other == &actor) { failed = true; continue; }
                fire.push_back({s->triggerSpell[k], onSelf ? actor.guid : other->guid, 0, 0});
                used = true;
            } else if (s->triggerSpell[k] == 28598 && a.type[k] == A_PROC_TRIGGER_SPELL && other) {   // Touch of Weakness (PriestTouchOfWeaknessScript): the rank's debuff on the attacker
                const uint32_t deb = a.spell == 2652 ? 2943 : a.spell == 19261 ? 19249 : a.spell == 19262 ? 19251 : a.spell == 19264 ? 19252 : a.spell == 19265 ? 19253 : a.spell == 19266 ? 19254 : 0;
                if (deb) fire.push_back({deb, other->guid, 0, 0});
                used = true;
            } else if (igniteRank(a.spell) && other) {   // Ignite (spell_mage.cpp MageIgniteScript)
                igniteProc(actor, *other, a.spell, amount, nowMs);
                used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && other && judgementTrigger(a.spell)) {   // Judgement of Light / Wisdom (HandleProcTriggerSpell): whoever hits the judged target gets the heal / mana, cast by themselves
                fire.push_back({judgementTrigger(a.spell), other->guid, 0, 0, other->guid});
                used = true;
            } else if (a.type[k] == 112 && other && overrideScriptProc(a.misc[k], a.amount[k], actor, *other, procFlags, procSpell, 0) && ((a.misc[k] != 4086 && a.misc[k] != 4087) || frand01(rng_) * 100.0f < (float)a.amount[k])) {   // HandleOverrideClassScriptAuraProc
                const uint32_t trig = overrideScriptTrigger(a.misc[k], *other, procSpell);
                // (vMaNGOS TriggerProccedSpell(pVictim): the victim gets it; a self-target spell lands on the caster anyway)
                const SpellInfo* ts = data_->spellInfo(trig);
                const bool selfTarget = ts && ts->targetA[0] == 1;
                fire.push_back({trig, (selfTarget || !other) ? actor.guid : other->guid, 0, 0});
                used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && s->family == 11 && s->visual == 37 && a.spell != 23551 && a.spell != 23552 && other) {   // Lightning Shield: the rank's damage spell on the attacker (not in the data)
                static const uint32_t kLs[][2] = {{324, 26364}, {325, 26365}, {905, 26366}, {945, 26367}, {8134, 26369}, {10431, 26370}, {10432, 26363}};
                for (const auto& ls : kLs) if (ls[0] == a.spell) { fire.push_back({ls[1], other->guid, 0, 0}); used = true; }
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && other && (a.spell == 23551 || a.spell == 23552)) {   // Lightning Shield (The Ten Storms set)
                fire.push_back({a.spell == 23551 ? 23552u : 27635u, other->guid, 0, 0}); used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && a.spell == 23572 && procSpell) {   // Mana Surge (The Earthfury set): a third of the cost back
                fire.push_back({23571, actor.guid, 0, 0, 0, (int32_t)(procSpell->manaCost * 35 / 100)}); used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && s->icon == 241 && s->family == 10 && procSpell) {   // Illumination: the mana cost of the original spell comes back
                const SpellInfo* orig = procSpell;
                if (procSpell->id == 25914) orig = data_->spellInfo(20473); else if (procSpell->id == 25913) orig = data_->spellInfo(20929); else if (procSpell->id == 25903) orig = data_->spellInfo(20930);
                if (orig) { fire.push_back({20272, actor.guid, 0, 0, 0, (int32_t)orig->manaCost}); used = true; }
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && a.spell == 26467 && other) {   // Persistent Shield (Scarab Brooch): 15 % of the heal as an absorb on the healed
                fire.push_back({26470, other->guid, 0, 0, 0, (int32_t)((int64_t)amount * 15 / 100)}); used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && a.spell == 27522) {   // Mana Drain Trigger: mana for the wearer and drained from the victim
                fire.push_back({29471, actor.guid, 0, 0});
                if (other && other->alive()) fire.push_back({27526, other->guid, 0, 0, actor.guid});
                used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && a.spell == 31255) {   // Deadly Swiftness
                fire.push_back({22588, actor.guid, 0, 0}); used = true;
            } else if (s->icon == 1137 && a.type[k] == A_PROC_TRIGGER_SPELL && other && other != &actor && other->alive() && procSpell &&
                       (s->id == 18096 || s->id == 18073)) {   // Pyroclasm: only Soul Fire, Hellfire and Rain of Fire; the chance is split over the ticks
                int ticks = 0;
                if (procSpell->family == 5 && procSpell->icon == 184 && procSpell->visual == 2253) ticks = 1;
                else if (procSpell->family == 5 && procSpell->name.rfind("Hellfire", 0) == 0) ticks = 15;
                else if (procSpell->family == 5 && procSpell->name.rfind("Rain of Fire", 0) == 0) ticks = 4;
                const float pct = s->id == 18096 ? 13.0f : 26.0f;
                if (ticks && frand01(rng_) * 100.0f < pct / ticks) { fire.push_back({18093, other->guid, 0, 0}); used = true; }
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && other && a.spell >= 18137 && (a.spell == 18137 || (a.spell >= 19308 && a.spell <= 19312))) {   // Shadowguard: the rank's damage on the attacker
                const uint32_t sg = a.spell == 18137 ? 28377 : 28378 + (a.spell - 19308);
                fire.push_back({sg, other->guid, 0, 0});
                used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && (a.spell == 27811 || a.spell == 27815 || a.spell == 27816)) {   // Blessed Recovery: a third of the share of the damage taken, over three ticks
                const uint32_t br = a.spell == 27811 ? 27813 : a.spell == 27815 ? 27817 : 27818;
                fire.push_back({br, actor.guid, 0, 0, 0, (int32_t)((int64_t)amount * a.amount[k] / 100 / 3)});
                used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_SPELL && s->triggerSpell[k]) {
                // Unit::HandleProcTriggerSpellAuraProc: the unit that did it gets a positive spell, unless the proc was a helpful spell
                // cast (a heal: the spell goes to who was healed); Curse of Mending and Improved Lay on Hands go to the victim
                const SpellInfo* t = data_->spellInfo(s->triggerSpell[k]);
                const bool positive = !t || spellIsPositiveVm(*t);
                const uint32_t trig = s->triggerSpell[k];
                const bool toVictim = (procFlags & 0x4000u) || !positive || trig == 7099 || trig == 20233 || trig == 14157 || trig == 14189;   // (Ruthlessness / Seal Fate: the combo point goes on the target of the finishing move, vMaNGOS case 14157 / 14189)
                // TriggerProccedSpell fails on a dead non-self target, and a failed proc keeps its charge:
                // a killing blow must not waste Intimidation (a positive self trigger still fires)
                if (toVictim && other && !other->alive()) failed = true;
                else fire.push_back({trig, !toVictim || !other ? actor.guid : other->guid, 0, 0});
                used = true;
            } else if (a.type[k] == 4 && other && !fireDummy) {   // a dummy aura's proc (Seal of Righteousness): its script
                dummyProcs.push_back({i, k});
                fireDummy = true;
                used = true;
            } else if (a.type[k] == A_PROC_TRIGGER_DAMAGE && other) {   // Lightning Shield, Thorns-like
                fire.push_back({a.spell, other->guid, a.amount[k], (uint8_t)std::min<uint32_t>(s->school, 6)});
                used = true;
            }
        }
        // Combustion (vMaNGOS MageCombustionProcScript): only a critical hit uses a charge
        const bool burns = (s->attributes & 0x1u) != 0;   // SPELL_ATTR_PROC_FAILURE_BURNS_CHARGE inverts it
        if (s->procCharges && a.charges > 0 && anyEff && (burns ? !anyOk : !failed) && (s->name != "Combustion" || (procEx & 0x2))) {
            used = true;
            if (--a.charges == 0) a.endMs = nowMs;
        }
        (void)used;
    }
    curProcEx_ = procEx; curProcSpell_ = procSpell; curProcAmount_ = amount;
    for (const auto& [i, k] : dummyProcs) {
        if (!actor.alive() || !other || i >= st.auraCount) break;
        const EAura a = st.auras[i];
        // parity audit F9: HandleDummyAuraProc passes triggeredByAura to its CastSpell/CastCustomSpell,
        // so a dummy proc's stun/root diminishes in the trigger group like any other proc aura's
        ++drAuraTriggerDepth_;
        if (const SpellInfo* s = data_->spellInfo(a.spell)) scriptDummyProc(actor, *other, a, k, *s, nowMs);
        --drAuraTriggerDepth_;
    }
    for (const Fire& f : fire) {
        if (!actor.alive()) break;
        if (f.damage) {
            if (Entity* t = entity(f.target)) engineDamage(actor, *t, f.damage, f.spell, f.school, nowMs, 0, false);
        } else {
            Entity* by = f.by ? entity(f.by) : &actor;
            if (by && by->alive()) {
                ++drAuraTriggerDepth_;   // parity audit F9: a proc aura's cast (triggeredByAuraSpell)
                if (f.bp != INT32_MIN) castCustom(*by, f.spell, f.target, f.bp, nowMs);
                else castSpell(*by, f.spell, f.target, nullptr, nowMs, true, 0);
                --drAuraTriggerDepth_;
            }
        }
    }
    (void)amount;
    --procDepth_;
}

}  // namespace offline
}  // namespace w3n
