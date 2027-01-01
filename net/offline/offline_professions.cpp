// offline_professions.cpp — WoWVita step 4: professions in the offline world. Learning them (SKILL_STEP spells, two
// primary professions), gathering (herbs, ore, lockpicking: OPEN_LOCK with the game's Lock.dbc), skinning, crafting
// (CREATE_ITEM with spell foci, tools and reagents), fishing (the bobber, the bite, the zones' fishing skill and loot),
// using items (potions, food, bandages, recipes) and the skill-ups of all of them.
// Rules and chances: vMaNGOS (Player::UpdateGatherSkill / UpdateCraftSkill / UpdateFishingSkill / SkillGainChance,
// Spell::EffectOpenLock / EffectSkinning / EffectCreateItem / EffectTransmitted / EffectSkillStep / CheckCast,
// GameObject::Use for FISHINGNODE, Player::CastItemUseSpell / LearnSpell from recipes).
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t E_OPEN_LOCK = 33, E_CREATE_ITEM = 24, E_SKILL_STEP = 44, E_TRANS_DOOR = 50, E_SUMMON_OBJECT_WILD = 76,
                   E_SKINNING = 95, E_LEARN_SPELL = 36;
constexpr uint16_t kHerbalism = 182, kMining = 186, kSkinning = 393, kFishing = 356, kLockpicking = 633;
constexpr uint8_t kGoChest = 3, kGoGoober = 10, kGoSpellFocus = 8, kGoFishingNode = 17;
inline float d2(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

// vMaNGOS SkillGainChance: per mille
int32_t skillGainChance(uint32_t value, uint32_t grey, uint32_t green, uint32_t yellow) {
    if (value >= grey) return 0;
    if (value >= green) return 250;
    if (value >= yellow) return 750;
    return 1000;
}

}  // namespace

// The skill Lock.dbc (1.12.1) asks of the gathering locks, for packs converted without locks.txt (the host CI pack).
// The rule's thresholds (orange below +25, yellow, green +50, grey +100) then still match vMaNGOS. -1: not a known lock.
// 1.12.1 Lock.dbc skill of the lockboxes and junkboxes, by item, when the pack has no locks.txt (-1: unknown)
int32_t lockboxFallback(uint32_t item) {
    switch (item) {
        case 4632: case 16882: case 6354: return 1;          // Ornate Bronze Lockbox, Battered Junkbox, Small Locked Chest
        case 4633: return 25;                                // Heavy Bronze Lockbox
        case 4634: case 16883: case 6355: return 70;         // Iron Lockbox, Worn Junkbox, Sturdy Locked Chest
        case 4636: return 125;                               // Strong Iron Lockbox
        case 4637: case 16884: case 13875: return 175;       // Steel Lockbox, Sturdy Junkbox, Ironbound Locked Chest
        case 4638: case 5758: case 5759: case 5760: return 225;   // Reinforced Steel, Mithril, Thorium, Eternium Lockbox
        case 16885: case 13918: return 250;                  // Heavy Junkbox, Reinforced Locked Chest
        default: return -1;
    }
}

int32_t gatherLockFallback(uint32_t lockId) {
    switch (lockId) {
        // mining (LockType 3)
        case 38: return 0;     // Copper Vein
        case 39: return 65;    // Tin Vein, Incendicite Mineral Vein
        case 40: return 75;    // Silver Vein, Lesser Bloodstone Deposit, Ooze Covered Silver Vein
        case 41: return 125;   // Iron Deposit
        case 25: return 150;   // Indurium Mineral Vein
        case 42: return 155;   // Gold Vein, Ooze Covered Gold Vein
        case 379: return 175;  // Mithril Deposit
        case 380: return 230;  // Truesilver Deposit
        case 719: return 230;  // Dark Iron Deposit
        case 400: return 245;  // Small Thorium Vein
        case 939: return 275;  // Rich Thorium Vein, Hakkari Thorium Vein
        // herbalism (LockType 2)
        case 29: return 0;     // Peacebloom, Silverleaf
        case 30: return 15;    // Earthroot
        case 9: return 50;     // Mageroyal
        case 31: return 70;    // Briarthorn
        case 519: return 85;   // Stranglekelp
        case 11: return 100;   // Bruiseweed
        case 32: return 115;   // Wild Steelbloom
        case 33: return 120;   // Grave Moss
        case 45: return 125;   // Kingsblood
        case 27: return 150;   // Liferoot
        case 47: return 160;   // Fadeleaf
        case 521: return 170;  // Goldthorn
        case 49: return 185;   // Khadgar's Whisker
        case 51: return 195;   // Wintersbite
        case 50: return 205;   // Firebloom
        case 439: return 210;  // Purple Lotus
        case 440: return 220;  // Arthas' Tears
        case 441: return 230;  // Sungrass
        case 442: return 235;  // Blindweed
        case 443: return 245;  // Ghost Mushroom
        case 444: return 250;  // Gromsblood
        case 1119: return 260; // Golden Sansam
        case 1120: return 270; // Dreamfoil
        case 1121: return 280; // Mountain Silversage
        case 1122: return 285; // Plaguebloom
        case 1123: return 290; // Icecap
        case 1124: return 300; // Black Lotus
        default: return -1;
    }
}

namespace {
uint16_t skillOfLockType(uint32_t lockType) {
    switch (lockType) {
        case 1: return kLockpicking;
        case 2: return kHerbalism;
        case 3: return kMining;
        default: return 0;
    }
}
}  // namespace

// ---------------------------------------------------------------- professions
bool World::isPrimaryProfession(uint16_t skill) const {
    switch (skill) {
        case 164: case 165: case 171: case 182: case 186: case 197: case 202: case 333: case 393: return true;
        default: return false;
    }
}

uint32_t World::professionPointsFree() const {
    uint32_t n = 0;
    for (const auto& kv : skills_) if (isPrimaryProfession(kv.first)) ++n;
    return n >= 2 ? 0 : 2 - n;
}

// SKILL_STEP (Apprentice / Journeyman / Expert / Artisan): the skill, its maximum 75 per step
void World::skillStepEffect(const SpellInfo& s, int k, int32_t value) {
    const uint16_t skill = (uint16_t)s.miscValue[k];
    if (!skill) return;
    const uint16_t step = (uint16_t)std::max(1, value);
    SkillValue& v = skills_[skill];
    v.max = std::max<uint16_t>(v.max, (uint16_t)(step * 75));
    // Riding is trained to its rank cap, not improved by riding a mount.
    // Vanilla racial riding lines plus the unified line for compatible data packs.
    switch (skill) {
        case 148: case 149: case 150: case 152: case 533: case 553: case 554: case 713: case 762:
            v.value = v.max;
            break;
        default:
            if (!v.value) v.value = 1;
            break;
    }
    skillsDirty = true;
    rewardProfessionSpells(skill, true);
}

void World::rewardProfessionSpells(uint16_t skill, bool announce) {
    if (!data_ || !player_) return;
    const auto it = skills_.find(skill);
    if (it == skills_.end() || !it->second.value) return;
    const uint16_t value = it->second.value;
    const CharacterProfile& pr = profiles_[0];
    const uint32_t race = pr.race ? 1u << (pr.race - 1) : 0;
    const uint32_t cls = pr.cls ? 1u << (pr.cls - 1) : 0;
    std::vector<uint32_t> grants, drops;
    // vMaNGOS UpdateSkillTrainedSpells accepts every nonzero acquisition method, and takes an automatic ability away
    // again when the skill is below what it asks
    for (const auto& kv : data_->skillBySpell) {
        const SkillAbility& a = kv.second;
        if (a.skill != skill || !a.learnOnGet ||
            (a.raceMask && !(a.raceMask & race)) || (a.classMask && !(a.classMask & cls)) ||
            !data_->spellInfo(a.spell)) continue;
        (a.reqSkillValue > value ? drops : grants).push_back(a.spell);
    }
    for (uint32_t id : drops) forgetSpell(id);
    for (uint32_t id : grants) learnSpell(id, announce);
}

// Player::RemoveSpell: out of the book, its auras (a tracking ability) with it; the client hears SMSG_REMOVED_SPELL
bool World::forgetSpell(uint32_t spell) {
    if (!spell || !knowsWholeSpell(spell)) return false;
    spellBook_.erase(std::remove(spellBook_.begin(), spellBook_.end(), spell), spellBook_.end());
    if (player_) {
        removeSpellAura(*player_, spell, 0);
        emit(SimEvent::Message, player_->guid, 0, spell, 0, 0, 0xFB);   // 0xFB: removed
    }
    return true;
}

// WorldSession::HandleUnlearnSkillOpcode -> Player::SetSkill(id, 0, 0): the skill goes, and with it every spell of its
// skill line (UpdateSkillTrainedSpells' removal mode: ranks, recipes, automatic abilities, however they were learned).
// Unlearnable here: the primary professions and the three secondary skills (SkillRaceClassInfo's UNLEARNABLE flag).
bool World::unlearnSkill(uint16_t skill) {
    const bool unlearnable = isPrimaryProfession(skill) || skill == 129 || skill == 185 || skill == 356;
    if (!unlearnable || !skills_.count(skill) || !data_) return false;
    skills_.erase(skill);
    skillsDirty = true;
    std::vector<uint32_t> drop;
    for (const auto& kv : data_->skillBySpell)
        if (kv.second.skill == skill) drop.push_back(kv.second.spell);
    for (uint32_t id : drop) forgetSpell(id);
    return true;
}

// vMaNGOS Player::UpdateGatherSkill: the pure skill (no bonuses); Mining and Skinning halve their chance every 75 points
// (SkillChance.MiningSteps / SkinningSteps = 75: 1-74 full, 75-149 half, ... 225-299 an eighth); an elite's skin doubles it
void World::gatherSkillGain(uint16_t skill, uint16_t req, uint32_t multiplicator) {
    auto it = skills_.find(skill);
    if (it == skills_.end() || !it->second.value || it->second.value >= it->second.max) return;
    int32_t chance = skillGainChance(it->second.value, req + 100u, req + 50u, req + 25u) * (int32_t)std::max<uint32_t>(1u, multiplicator);
    if (skill == kMining || skill == kSkinning) chance >>= (it->second.value / 75u);
    if (chance > 0 && (int32_t)(rng_.below(1000) + 1) <= chance) {
        ++it->second.value;
        skillsDirty = true;
        rewardProfessionSpells(skill, true);
    }
}

void World::craftSkillGain(uint32_t spell) {
    if (!data_) return;
    auto range = data_->skillBySpell.equal_range(spell);
    for (auto r = range.first; r != range.second; ++r) {
        const SkillAbility& a = r->second;
        auto it = skills_.find(a.skill);
        if (it == skills_.end() || it->second.value >= it->second.max) continue;
        const int32_t chance = skillGainChance(it->second.value, a.maxValue, (a.maxValue + a.minValue) / 2u, a.minValue);
        if (chance > 0 && (int32_t)(rng_.below(1000) + 1) <= chance) {
            ++it->second.value;
            skillsDirty = true;
            rewardProfessionSpells(a.skill, true);
        }
        break;
    }
}

bool World::hasItemInBags(uint32_t entry) const {
    const CharacterProfile& p = profiles_[0];
    for (uint8_t i = 0; i < p.bagCount; ++i) if (p.bag[i].entry == entry) return true;
    return false;
}

// the skill a lock of this type wants on the object (Lock.dbc: type 2 = skill, index = LockType)
uint16_t World::lockSkillReq(const Entity& go, uint32_t lockType, bool* hasLock) const {
    if (hasLock) *hasLock = false;
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (!t) return 0;
    const uint32_t lockId = (t->type == kGoChest || t->type == kGoGoober) ? t->data[0] : 0;
    const std::vector<LockCase>* lock = lockId ? data_->locks.lock(lockId) : nullptr;
    if (!lock) {   // no locks.txt: the herbs / ore the pack marked, at the 1.12 Lock.dbc skill (gatherLockFallback)
        const bool gatherable = (lockType == 2 && t->gather == 1) || (lockType == 3 && t->gather == 2);
        if (hasLock) *hasLock = gatherable;
        if (!gatherable) return 1;
        const int32_t fb = gatherLockFallback(lockId);
        return fb >= 0 ? (uint16_t)fb : 300;   // (an unknown gathering lock: never easier than the real one)
    }
    for (const LockCase& c : *lock)
        if (c.type == 2 && c.index == lockType) {
            if (hasLock) *hasLock = true;
            return (uint16_t)c.skill;
        }
    return 0;
}

// a spell focus nearby (an anvil, a forge, a campfire ...). vMaNGOS Spell::CheckItems looks for it before the
// reagents, so a smelter with no ore away from a forge hears "Requires a spell focus", not "Reagents"
bool World::spellFocusNear(const Entity& caster, const SpellInfo& s) const {
    if (!s.requiresSpellFocus || !caster.self || !data_) return true;
    for (const Entity& g : goPool_) {
        if (!g.used || g.goType != kGoSpellFocus) continue;
        const GoTemplate* t = data_->gameObject(g.entry);
        if (!t || t->data[0] != s.requiresSpellFocus) continue;
        const float r = t->data[1] ? (float)t->data[1] : 10.0f;
        if (std::hypot(g.x - caster.x, g.y - caster.y) <= r) return true;
    }
    return false;
}

// vMaNGOS Spell::CanOpenLock: the spell's own points count with the skill (Pick Lock: 4 + 1 = 5; gathering: -1 + 1 = 0)
int32_t World::lockSkillBonus(const SpellInfo& s, int k) const {
    return std::max<int32_t>(0, s.basePoints[k] + (int32_t)s.baseDice[k]);
}

// the Lockpicking a locked item needs (Lock.dbc, else the 1.12 table); -1: no lock to pick
int32_t World::itemLockSkillReq(uint32_t entry) const {
    if (!data_) return -1;
    const ItemExtra* x = data_->itemExtraOf(entry);
    if (!x || !x->lock) return -1;
    if (const std::vector<LockCase>* lock = data_->locks.lock(x->lock)) {
        for (const LockCase& c : *lock) if (c.type == 2 && c.index == 1) return (int32_t)c.skill;
        return -1;
    }
    const int32_t fb = lockboxFallback(entry);
    return fb >= 0 ? fb : 1;
}

// vMaNGOS Spell::CheckItems, Totem[]: the tools a spell needs (a pick, a hammer, an enchanter's rod), carried or worn
bool World::toolsHeld(const SpellInfo& s) const {
    if (!data_) return true;
    auto tt = data_->spellTotems.find(s.id);
    if (tt == data_->spellTotems.end()) return true;
    const CharacterProfile& p = profiles_[0];
    auto has = [&](uint32_t entry) {
        if (!entry || hasItemInBags(entry)) return true;
        for (int slot = 0; slot < 19; ++slot) if (p.equipment[slot] == entry) return true;
        return false;
    };
    return has(tt->second.first) && has(tt->second.second);
}

// parity audit N11: Spell::CheckCast SKINNING - also the herb/mine corpse check, since the client casts
// Herb Gathering / Mining (OPEN_LOCK) on a 0x100/0x200 corpse and the skill remaps by type flag
uint8_t World::skinningCheck(Entity* target) {
    if (!target || target->objType != 3 || target->alive()) return 10;
    if (target->skinState == 0) {
        // TARGET_NOT_LOOTED while anything of the body loot is left, money included (Spell.cpp:5957);
        // critters may be skinned unlooted, their body loot discarded (SendLoot clears it)
        bool left = target->lootMoney != 0;
        for (int i = 0; i < target->lootCount; ++i) left = left || !target->loot[(size_t)i].taken;
        if (left && target->creatureType != 8) return 112;   // NOT_LOOTED, money included
        if (!(left && target->creatureType == 8 && target->partyTapped)) return 116;   // UNSKINNABLE (an untapped critter is nobody's)
        // (a tapped critter with loot left falls through: it may be skinned unlooted)
    }
    if (target->skinState == 2) return 116;
    const SkinInfo* si = nullptr;
    if (auto it = data_->skinning.find(target->entry); it != data_->skinning.end()) si = &it->second;
    if (!si || !si->lootId) return 116;
    const uint16_t skill = si && (si->typeFlags & 0x100) ? kHerbalism : si && (si->typeFlags & 0x200) ? kMining : kSkinning;
    const int32_t lvl = target->level;
    const int32_t req = lvl < 10 ? 0 : lvl < 20 ? (lvl - 10) * 10 : lvl * 5;
    if ((int32_t)skillValue(skill) < req) return 44;
    return 0;
}

// ---------------------------------------------------------------- the checks of trade spells (Spell::CheckCast)
uint8_t World::checkTradeCast(Entity& caster, const SpellInfo& s, Entity* target, const float* dest) {
    if (!caster.self || !data_) return 0;
    const CharacterProfile& p = profiles_[0];
    // a weapon / shield the spell needs (fishing pole, daggers for Backstab, a shield for Shield Bash, a wand ...)
    if (s.equippedItemClass >= 0 && s.equippedItemSubClassMask && curItemTarget_ < 0) {   // (batch C2: on an item: its class)
        bool ok = false;
        for (int slot : {15, 16, 17}) {
            const ItemTemplate* it = data_->item(p.equipment[(size_t)slot]);
            if (it && (int32_t)it->cls == s.equippedItemClass && (s.equippedItemSubClassMask & (1u << it->subclass))) ok = true;
        }
        if (!ok) return 25;   // EQUIPPED_ITEM_CLASS
    }
    if (!toolsHeld(s)) return 120;   // TOTEMS
    // (the spell focus is checked in castSpell ahead of the reagents: spellFocusNear)
    for (int k = 0; k < 3; ++k) {
        switch (s.effect[k]) {
            case E_OPEN_LOCK: {
                if (curItemTarget_ >= 0) break;   // (batch C: a lockbox - checkItemTargetCast)
                if (target && target->objType == 3) return skinningCheck(target);   // N11: Herb Gathering / Mining on a corpse
                if (!target || target->objType != 5) return 10;
                const uint32_t lockType = (uint32_t)s.miscValue[k];
                bool has = false;
                const uint16_t req = lockSkillReq(*target, lockType, &has);
                if (!has) return 10;
                const uint16_t skill = skillOfLockType(lockType);
                if (skill && (int32_t)skillValue(skill) + lockSkillBonus(s, k) < (int32_t)req) return 44;   // LOW_CASTLEVEL ("Requires Herbalism 50")
                if (target->goRolled && target->looted) return 10;
                break;
            }
            case E_SKINNING:
                if (const uint8_t why = skinningCheck(target)) return why;
                break;
            case 71: {   // PICKPOCKET (Spell::CheckCast: no pockets, no cast - beasts are not a money source)
                if (!target || target->objType != 3 || !target->alive() || target->petOwner || target->bot || target->self) return 10;   // BAD_TARGETS
                if (!data_->pickpocket.count(target->entry)) return 114;   // TARGET_NO_POCKETS
                break;
            }
            case E_CREATE_ITEM:
                // vMaNGOS Spell::CheckItems: CanStoreNewItem for the count the effect makes, or INVENTORY_FULL and
                // DONT_REPORT (23) before any reagent is taken. A full stack of the same item is no room; open stacks
                // and free slots in worn bags are.
                if (s.itemType[k]) {
                    const ItemTemplate* made = data_->item(s.itemType[k]);
                    const uint32_t stackMax = made ? std::max<uint32_t>(1u, made->maxStack) : 1u;
                    const uint32_t need = std::min<uint32_t>(stackMax, (uint32_t)std::max<int32_t>(1, s.basePoints[k] + 1));
                    if (roomFor(s.itemType[k]) < need) return 23;   // (inventory full)
                }
                break;
            case E_TRANS_DOOR: case E_SUMMON_OBJECT_WILD: {
                const GoTemplate* t = data_->gameObject((uint32_t)s.miscValue[k]);
                if (t && t->type == kGoFishingNode) {
                    if (!skills_.count(kFishing)) return 44;
                    if (!rollBobberSpot(caster, s)) return 52;   // NOT_FISHABLE (Spell::EffectTransmitted)
                }
                break;
            }
            default: break;
        }
    }
    (void)dest;
    return 0;
}

// Spell::cast -> CheckCast(false) at the end of a trade spell's cast time: the forge, the reagents, the tool, the object and
// the room are checked again (they may have changed while casting), then the orange-attempt failure of vMaNGOS CheckCast:
// gathering (herb / ore) and lockpicking fail when the lock's skill > irand(skill - 25, skill + 37) - herb and ore never at the
// maximum skill (300) - and skinning likewise with its own requirement. A failure takes nothing and teaches nothing.
uint8_t World::tradeCastFinalCheck(Entity& caster, const SpellInfo& s, Entity* target, const float* dest) {
    if (!caster.self || !data_) return 0;
    if (!spellFocusNear(caster, s)) return 94;
    if (!freeReagents(caster, s))
        for (int r = 0; r < 8; ++r)
            if (s.reagent[r] && s.reagentCount[r] && countPlayerItem(s.reagent[r]) < s.reagentCount[r]) return 92;
    if (const uint8_t why = checkTradeCast(caster, s, target, dest)) return why;
    for (int k = 0; k < 3; ++k) {
        int32_t req = -1, skillNow = 0;
        bool canFailAtMax = true;
        if (s.effect[k] == E_OPEN_LOCK && curItemTarget_ >= 0) {   // a lockbox: Pick Lock can fail too (CheckCast OPEN_LOCK_ITEM)
            if ((uint32_t)s.miscValue[k] != 1) continue;
            req = itemLockSkillReq(itemTargetEntry(curItemTarget_));
            if (req < 0) continue;
            skillNow = (int32_t)skillValue(kLockpicking) + lockSkillBonus(s, k);
        } else if (s.effect[k] == E_OPEN_LOCK && target && target->objType == 5 && curItemTarget_ < 0) {
            const uint32_t lockType = (uint32_t)s.miscValue[k];
            const uint16_t skill = skillOfLockType(lockType);
            if (!skill) continue;
            bool has = false;
            req = lockSkillReq(*target, lockType, &has);
            if (!has) continue;
            skillNow = (int32_t)skillValue(skill) + lockSkillBonus(s, k);   // (vMaNGOS CanOpenLock: + the spell's points: Pick Lock 5)
            canFailAtMax = skill == kLockpicking;
        } else if ((s.effect[k] == E_SKINNING || s.effect[k] == E_OPEN_LOCK) && target && target->objType == 3) {   // (herb/mine corpse too)
            const SkinInfo* si = nullptr;
            if (auto it = data_->skinning.find(target->entry); it != data_->skinning.end()) si = &it->second;
            const uint16_t skill = si && (si->typeFlags & 0x100) ? kHerbalism : si && (si->typeFlags & 0x200) ? kMining : kSkinning;
            skillNow = skillValue(skill);
            const int32_t lvl = target->level;
            req = skillNow < 100 ? (lvl - 10) * 10 : lvl * 5;   // (CheckCast's form; the requirement check itself is in checkTradeCast)
            canFailAtMax = false;
        } else {
            continue;
        }
        if (!canFailAtMax && skillNow >= 300) continue;
        if (std::max(0, req) <= skillNow - 25) continue;   // (cannot fail: no roll)
        if (std::max(0, req) > skillNow - 25 + (int32_t)rng_.below(63)) return 122;   // TRY_AGAIN ("Failed attempt")
    }
    return 0;
}

// ---------------------------------------------------------------- the effects
void World::openLockEffect(Entity& caster, const SpellInfo& s, int k, Entity* go, uint32_t nowMs) {
    if (go && go->objType == 3) { skinningEffect(caster, go, nowMs); return; }   // N11: Herb Gathering / Mining on a corpse
    if (!go || go->objType != 5 || !caster.self) return;
    const uint32_t lockType = (uint32_t)s.miscValue[k];
    bool has = false;
    const uint16_t req = lockSkillReq(*go, lockType, &has);
    if (!has) return;
    const GoTemplate* t = data_->gameObject(go->entry);
    if (!t) return;
    auto questGate = [&](uint32_t questId) {
        return !questId || questId == 0xFFFFFFFFu ||
               (questInLog(questId) && !questComplete(questId) && !questFailed(questId));
    };
    // T5: OPEN_LOCK routes by type - only a chest opens loot. A picked goober casts its spell and
    // flips state (it used to roll "loot" from its quest id); a picked door/button opens/toggles.
    if (go->goType == 10) {   // goober
        if (!questGate(t->data[1]) || go->goLootState == 1) return;
        questUseObject(*go);
        if (player_) triggerLinkedTrap(*go, *player_, nowMs);
        go->goState = go->goHomeState ? 0 : 1;
        go->goLootState = 1;
        go->goFlags |= 0x01u;
        const uint32_t resetMs = std::max(t->data[3] / 0x10000u, (int32_t)t->data[6] > 0 ? t->data[6] : 0u) * 1000u;
        go->goCooldownMs = resetMs ? nowMs + resetMs : 0;
        if (t->data[10] && data_->spellInfo(t->data[10]) && player_)
            castSpell(*player_, t->data[10], player_->guid, nullptr, nowMs, true, 0);
    } else if (go->goType == 0 || go->goType == 1) {   // door / button
        const uint32_t autoCloseMs = (t->data[2] / 0x10000u) * 1000u;
        if (autoCloseMs && go->goLootState == 1) return;
        questUseObject(*go);
        if (go->goType == 1 && player_) triggerLinkedTrap(*go, *player_, nowMs);
        if (autoCloseMs) {
            go->goState = go->goHomeState ? 0 : 1;
            go->goLootState = 1;
            go->goFlags |= 0x01u;
            go->goCooldownMs = nowMs + autoCloseMs;
        } else go->goState = go->goState ? 0 : 1;
    } else if (go->goType == 3) {   // chest
        if (!questGate(t->data[8]) || go->goLootState == 2) return;
        const bool firstOpen = go->goLootState == 0;
        questUseObject(*go);
        if (firstOpen && player_) triggerLinkedTrap(*go, *player_, nowMs);
        if (!go->goRolled) rollGoLoot(*go);
        else topUpGoQuestLoot(*go);
        go->goState = 0;
        go->goLootState = 1;
        go->goFlags |= 0x01u;
        go->goCooldownMs = 0;
        emit(SimEvent::Message, caster.guid, go->guid, s.id, 0, 0, 0xFA);   // 0xFA: open its loot window
    } else if (go->goType != 5) {
        questUseObject(*go);
    }
    // one skill-up per node until it respawns (vMaNGOS AddToSkillupList)
    const uint16_t skill = skillOfLockType(lockType);
    if (skill && !go->gatherSkillup) {
        go->gatherSkillup = true;
        gatherSkillGain(skill, req);
    }
}

void World::markSkinnable(Entity& corpse) {
    if (!data_ || corpse.skinState) return;
    auto it = data_->skinning.find(corpse.entry);
    if (it == data_->skinning.end() || !it->second.lootId || !data_->skinLoot.count(it->second.lootId)) return;
    corpse.skinState = 1;
    emit(SimEvent::Message, corpse.guid, corpse.guid, 0, 0, 0, 0xF6);   // 0xF6: UNIT_FLAG_SKINNABLE
}

// batch K: Spell::EffectPickPocket / Player::SendLoot(LOOT_PICKPOCKETING): a living, unfriendly creature's pockets - its
// pickpocketing loot and 10 x (0..its level / 2 + 0..yours / 2) copper, once a life
void World::pickpocketEffect(Entity& caster, Entity* t, uint32_t nowMs) {
    (void)nowMs;
    if (!caster.self || !t || t->objType != 3 || !t->alive() || !canAttack(caster, *t) || !data_) return;
    if (!t->pickpocketed) {
        t->pickpocketed = true;
        t->lootCount = 0;
        t->looted = false;
        auto pi = data_->pickpocket.find(t->entry);
        if (pi != data_->pickpocket.end()) {
            auto lt = data_->pickLoot.find(pi->second);
            if (lt != data_->pickLoot.end()) {
                const std::vector<uint8_t> drop = rollLootList(lt->second, true, t);
                for (size_t k = 0; k < lt->second.size() && t->lootCount < kMaxLoot; ++k) {
                    if (!drop[k]) continue;
                    LootSlotState& s = t->loot[t->lootCount++];
                    s.item = lt->second[k].item;
                    s.count = (uint16_t)rng_.range(lt->second[k].minCount, lt->second[k].maxCount);
                    s.taken = false;
                    s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
                }
            }
        }
        const uint32_t a = rng_.below(t->level / 2 + 1), b = rng_.below(caster.level / 2 + 1);
        t->lootMoney = (uint32_t)((float)(10 * (a + b)) * g_realm.dropMoney);
    } else {
        // parity audit N11: emptied pockets refill with quest items only, no money (Player::SendLoot
        // LOOT_PICKPOCKETING: already pickpocketed and empty -> fill again, leaveOnlyQuestItems)
        bool left = t->lootMoney != 0;
        for (int i = 0; i < t->lootCount; ++i) left = left || !t->loot[(size_t)i].taken;
        if (!left) {
            t->lootCount = 0; t->looted = false;
            auto pi = data_->pickpocket.find(t->entry);
            auto lt = data_->pickLoot.end();
            if (pi != data_->pickpocket.end()) lt = data_->pickLoot.find(pi->second);
            if (lt != data_->pickLoot.end()) {
                const std::vector<uint8_t> drop = rollLootList(lt->second, true, t);
                for (size_t k = 0; k < lt->second.size() && t->lootCount < kMaxLoot; ++k) {
                    if (!drop[k] || !questWantsItem(lt->second[k].item)) continue;
                    LootSlotState& s = t->loot[t->lootCount++];
                    s.item = lt->second[k].item;
                    s.count = (uint16_t)rng_.range(lt->second[k].minCount, lt->second[k].maxCount);
                    s.taken = false;
                    s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
                }
            }
        }
    }
    emit(SimEvent::Message, caster.guid, t->guid, 0, 0, 0, 0xFA);   // (the loot window)
}

void World::skinningEffect(Entity& caster, Entity* c, uint32_t nowMs) {
    (void)nowMs;
    if (!c || !caster.self) return;
    if (c->skinState == 0 && c->creatureType == 8 && !c->alive() && c->partyTapped) markSkinnable(*c);   // N11: a critter, unlooted
    if (c->skinState != 1) return;
    auto it = data_->skinning.find(c->entry);
    if (it == data_->skinning.end()) return;
    const uint16_t skill = (it->second.typeFlags & 0x100) ? kHerbalism : (it->second.typeFlags & 0x200) ? kMining : kSkinning;
    const int32_t lvl = c->level;
    const int32_t req = lvl < 10 ? 0 : lvl < 20 ? (lvl - 10) * 10 : lvl * 5;
    c->skinState = 2;
    c->lootCount = 0;
    c->lootMoney = 0;
    c->looted = false;
    auto lt = data_->skinLoot.find(it->second.lootId);
    if (lt != data_->skinLoot.end()) {
        const std::vector<uint8_t> drop = rollLootList(lt->second, true, c);   // (parity pass: loot groups)
        for (size_t k = 0; k < lt->second.size(); ++k) {
            const LootItem& li = lt->second[k];
            if (c->lootCount >= kMaxLoot) break;
            if (!drop[k]) continue;
            LootSlotState& s = c->loot[c->lootCount++];
            s.item = li.item;
            s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
            s.taken = false;
            s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
        }
    }
    if (!c->lootCount) { c->looted = true; corpseEmptied(*c, now_); }
    gatherSkillGain(skill, (uint16_t)std::max(0, req), (c->rank == 1 || c->rank == 2 || c->rank == 3) ? 2u : 1u);   // (elite: double)
    emit(SimEvent::Message, c->guid, c->guid, 0, 0, 0, 0xF7);   // N11: UNIT_FLAG_SKINNABLE off, lootable for the skins
    emit(SimEvent::Message, caster.guid, c->guid, 0, 0, 0, 0xFA);
}

// vMaNGOS Spell::DoCreateItem: as many as fit are made, and the craft skill can rise only once at least one was
void World::createItemEffect(Entity& caster, const SpellInfo& s, int k, int32_t count, uint32_t nowMs) {
    if (!caster.self || !s.itemType[k]) return;
    const ItemTemplate* made = data_ ? data_->item(s.itemType[k]) : nullptr;
    const uint32_t stackMax = made ? std::max<uint32_t>(1u, made->maxStack) : 1u;
    const uint32_t want = std::min<uint32_t>(stackMax, (uint32_t)std::max(1, count));
    const uint32_t fit = std::min<uint32_t>(want, roomFor(s.itemType[k]));
    if (!fit) return;
    // docs/AUCTION_HOUSE_DESIGN.md section 5: a profession recipe's output is the player's own work (a spell of a trade skill
    // line); conjuring, summoned items and other spells that make things are not
    // (alchemy, blacksmithing, enchanting, engineering, leatherworking, tailoring, mining's smelting, cooking, first aid, poisons)
    static const uint16_t kTrades[] = {171, 164, 333, 202, 165, 197, 186, 185, 129, 40};
    bool trade = false;
    if (data_)
        for (auto range = data_->skillBySpell.equal_range(s.id); range.first != range.second; ++range.first)
            trade |= std::find(std::begin(kTrades), std::end(kTrades), range.first->second.skill) != std::end(kTrades);
    craftingGrant_ = trade;
    addItemToPlayer(s.itemType[k], (uint16_t)fit, nowMs);
    craftingGrant_ = false;
    craftSkillGain(s.id);
}

// the fishing bobber (and other objects spells put in the world)
// Spell::EffectTransmitted for the fishing bobber: a point between the spell's minimum and maximum range at a random angle
// within (max - min) / (max + the caster's bounding radius) of straight ahead, cut short where the line from the caster's
// head (2 yd up) meets something; it must be on water at least 1 yd deep and in sight (else SPELL_FAILED_NOT_FISHABLE).
bool World::rollBobberSpot(const Entity& caster, const SpellInfo& s) {
    bobberSpot_.valid = false;
    float minD = data_ ? data_->rangeMin(s) : 0.0f, maxD = data_ ? data_->rangeMax(s) : 0.0f;
    if (!data_ || !data_->ranges.count(s.rangeIndex) || maxD <= minD) { minD = 10.0f; maxD = 20.0f; }   // (no SpellRange: Fishing's 10-20 yd)
    const float dis = (float)rng_.below(10001) / 10000.0f * (maxD - minD) + minD;
    const float maxAngle = (maxD - minD) / (maxD + 0.388f);
    const float ang = caster.o + maxAngle * ((float)rng_.below(10001) / 10000.0f - 0.5f);
    float fx = caster.x + dis * std::cos(ang), fy = caster.y + dis * std::sin(ang);
    const float eyeZ = caster.z + 2.0f;
    if (losFn && !losFn(caster.x, caster.y, eyeZ, fx, fy, caster.z)) {   // GetLosHitPosition: the last point in sight
        float lo = 0.0f, hi = 1.0f;
        for (int i = 0; i < 8; ++i) {
            const float mid = (lo + hi) * 0.5f;
            if (losFn(caster.x, caster.y, eyeZ, caster.x + (fx - caster.x) * mid, caster.y + (fy - caster.y) * mid, caster.z)) lo = mid; else hi = mid;
        }
        const float back = std::max(0.0f, lo * dis - 1.5f) / dis;   // (1.5 yd short of the hit)
        fx = caster.x + (fx - caster.x) * back; fy = caster.y + (fy - caster.y) * back;
    }
    float level = caster.z - 1.0f;
    if (liquidLevel) {
        if (!liquidLevel(fx, fy, caster.z + 1.0f, &level)) return false;
        float ground = 0.0f;
        if (groundFn_ && groundFn_(fx, fy, level, &ground) && level - ground < 1.0f) return false;   // (too shallow)
        if (losFn && !losFn(caster.x, caster.y, eyeZ, fx, fy, level)) return false;
    }
    bobberSpot_ = {fx, fy, level, true};
    return true;
}

void World::summonObjectEffect(Entity& caster, const SpellInfo& s, int k, const float* dest, uint32_t nowMs) {
    if (!data_) return;
    const GoTemplate* t = data_->gameObject((uint32_t)s.miscValue[k]);
    if (!t) return;
    Entity* slot = nullptr;
    int index = 0;
    for (int i = 0; i < kMaxGameObjects; ++i)
        if (!goPool_[i].used) { slot = &goPool_[i]; index = i; break; }
    if (!slot) return;
    float x = caster.x, y = caster.y, z = caster.z;
    int32_t life = data_->durationMs(s, caster.level);
    if (life <= 0) life = 20000;
    if (t->type == kGoFishingNode) {
        if (!bobberSpot_.valid) rollBobberSpot(caster, s);   // (a cast that skipped the check: a script's)
        x = bobberSpot_.x; y = bobberSpot_.y; z = bobberSpot_.z;
        bobberSpot_.valid = false;
        // vMaNGOS EffectTransmitted: the fish bites 3 / 7 / 13 / 17 seconds before the cast's end; 5 s to catch it
        static const int32_t kLast[4] = {3, 7, 13, 17};
        const int32_t lastSec = kLast[rng_.below(4)];
        life = life - lastSec * 1000 + 5000;
        if (life < 6000) life = 6000;
        if (bobber_) if (Entity* old = gameObject(bobber_)) { emit(SimEvent::Vanish, old->guid, 0, 0, 0); *old = Entity(); }
    } else if (dest) {
        x = dest[0]; y = dest[1]; z = dest[2];
    }
    if (t->type == 6 && s.effect[k] == 104)   // (batch D: one trap of the owner's at a time - SUMMON_OBJECT_SLOT1, not the wild summon)
        for (Entity& o : goPool_)
            if (o.used && &o != slot && o.goType == 6 && o.owner == caster.guid) { emit(SimEvent::Vanish, o.guid, 0, 0, 0); o = Entity(); }
    Entity& e = *slot;
    e = Entity();
    e.used = true;
    e.objType = 5;
    e.guid = 0xF110000000000000ull | ((uint64_t)(t->entry & 0xFFFFFF) << 24) | (uint64_t)(0x800000 + index);
    e.entry = t->entry;
    e.x = e.homeX = x; e.y = e.homeY = y; e.z = z; e.o = caster.o;
    e.displayId = t->displayId;
    e.faction = t->faction;
    e.scale = t->size;
    e.goType = (uint8_t)t->type;
    e.goState = 1;
    if (t->type == 11) e.goFlags |= 0x08u | 0x20u;   // GO_FLAG_TRANSPORT | GO_FLAG_NODESPAWN (GameObject::Create)
    e.goSpawn = -1;
    e.dead = true;
    // EffectSummonObjectWild: a wild object has no owner (Magmadar's Lava Bomb is an
    // environmental trap, tickWorldTraps - not the victim's hunter trap)
    e.owner = (t->type == 6 && s.effect[k] == 76) ? 0 : caster.guid;
    e.despawnMs = nowMs + (uint32_t)life;
    if (t->type == 6) {   // batch D: a trap arms after its delay (a wild trap: only its startDelay, upstream)
        e.trapArmMs = nowMs + (t->data[7] ? t->data[7] * 1000u : e.owner ? 1000u : 0u);
        e.level = (uint8_t)std::min<uint32_t>(t->data[1] ? t->data[1] : 1, 63);   // the trap template's level, for its spell's hit roll
    }
    if (t->type == kGoFishingNode) {
        bobber_ = e.guid;
        biteAtMs_ = e.despawnMs - 5000;
        UnitSpellState& st = spellState(caster);   // the channel lasts as long as the bobber
        if (st.channelSpell == s.id) st.channelEndMs = e.despawnMs;
    }
    emit(SimEvent::Appear, e.guid, 0, 0, 0);
    kalimdorObjectSummoned(e, nowMs);   // (Kalimdor audit: the Ghost Magnet)
}

void World::tickSummonedObjects(uint32_t nowMs) {
    for (Entity& e : goPool_) {
        if (!e.used || !e.despawnMs) continue;
        if (e.guid == bobber_ && biteAtMs_ && nowMs >= biteAtMs_) {
            biteAtMs_ = 0;
            emit(SimEvent::Message, e.owner, e.guid, 0, 0, 0, 0xF9);   // 0xF9: the fish bites (SMSG_GAMEOBJECT_CUSTOM_ANIM)
        }
        // batch D: a trap (GAMEOBJECT_TYPE_TRAP) its owner set: armed after its start delay, it springs on the first
        // enemy within its radius - the trap's spell from the owner (Freezing / Immolation / Frost / Explosive Trap)
        if (e.goType == 6 && e.owner && !e.goRolled) {
            const GoTemplate* t = data_ ? data_->gameObject(e.entry) : nullptr;
            Entity* owner = entity(e.owner);
            if (t && owner && owner->alive() && t->data[3] && nowMs >= e.trapArmMs) {
                const float radius = t->data[2] ? (float)t->data[2] : 2.5f;
                for (Entity& o : pool_) {
                    if (!o.used || o.objType != 3 || !o.alive() || o.petOwner || o.charmedBy || !canAttack(*owner, o)) continue;
                    if (std::hypot(o.x - e.x, o.y - e.y) > radius + o.boundingRadius || std::fabs(o.z - e.z) > 5.0f) continue;
                    const float at[3] = {e.x, e.y, e.z};   // (the trap is the caster in vMaNGOS: Explosive / Frost Trap's areas are round the trap, not the hunter)
                    castSpell(*owner, t->data[3], o.guid, at, nowMs, true, 0);
                    e.goRolled = true;   // (sprung: one charge)
                    e.despawnMs = nowMs + 500;
                    break;
                }
            }
        }
        if (e.goType == 18 && e.owner) ritualTick(e, nowMs);
        bool gone = nowMs >= e.despawnMs;
        if (e.guid == bobber_ && player_ && !e.goRolled) {   // the bobber goes with the channel (unless a fish is on it)
            const UnitSpellState* st = spellStateIf(*player_);
            if (!st || !st->channelSpell) gone = true;
        }
        if (gone) {
            if (e.guid == bobber_) { bobber_ = 0; biteAtMs_ = 0; }
            // parity audit N9: a spawned object whose time runs out (RESPAWN_GAMEOBJECT's stay,
            // REMOVE_OBJECT) keeps its spawn bookkeeping - clearing the entity alone left goActive_
            // set, so the spawn could never come back. A despawned-by-default spawn (state 0x80,
            // negative spawntimesecs) goes back to waiting for its script; any other returns on
            // its respawn time, as GameObject::Delete / the respawn timer do upstream.
            if (e.goSpawn >= 0 && data_ && (size_t)e.goSpawn < data_->goSpawns.size() &&
                (data_->goSpawns[(size_t)e.goSpawn].state & 0x80)) {
                if ((size_t)e.goSpawn < goEnabled_.size()) goEnabled_[(size_t)e.goSpawn] = 0;
                if ((size_t)e.goSpawn < goActive_.size()) goActive_[(size_t)e.goSpawn] = 0;
                emit(SimEvent::Vanish, e.guid, 0, 0, 0);
                e = Entity();
            } else if (e.goSpawn >= 0) {
                objectGone(e, nowMs);
            } else {
                emit(SimEvent::Vanish, e.guid, 0, 0, 0);
                e = Entity();
            }
        }
    }
}

// vMaNGOS GameObject::Update, GAMEOBJECT_TYPE_TRAP with no owner (an environmental trap): armed after its start delay, it
// springs on a player (here: the player and the companions) within its radius - the object casts its spell at them - then
// waits its cooldown (4 s if none); a trap with charges goes once they are used, and comes back with its spawn's respawn time.
// A trap with no radius waits for a script or a linked object (cooldown 3 with no radius: the battlegrounds' buffs).
void World::tickWorldTraps(uint32_t nowMs) {
    if (!data_ || !player_) return;
    for (Entity& e : goPool_) {
        if (!e.used || e.goType != 6 || e.owner || nowMs < e.trapArmMs) continue;   // (a spawn's, or one a script / spell summoned)
        const GoTemplate* t = data_->gameObject(e.entry);
        if (!t || !t->data[2] || !t->data[3]) continue;
        const SpellInfo* s = data_->spellInfo(t->data[3]);
        if (!s) continue;
        float radius = (float)t->data[2];
        bool sized = true;   // (SizeFactor::BoundingRadius, unless the spell is an area round the trap)
        if (s->rangeIndex == 1) {   // SPELL_RANGE_IDX_SELF_ONLY: the area's own radius, if smaller
            float maxR = 0.0f;
            for (int k = 0; k < 3; ++k)
                if (s->targetA[k] == 15 || s->targetB[k] == 15 || s->targetA[k] == 30 || s->targetB[k] == 30) {
                    maxR = std::max(maxR, data_->radius(*s, k));
                    sized = false;
                }
            if (maxR > 0.0f && maxR < radius) radius = maxR;
        }
        Entity* hit = nullptr;
        auto check = [&](Entity* p) {
            if (hit || !p || !p->used || !p->alive()) return;
            if (std::fabs(p->z - e.z) > radius + 5.0f) return;
            if (std::hypot(p->x - e.x, p->y - e.y) <= radius + (sized ? p->boundingRadius : 0.0f)) hit = p;
        };
        check(player_);
        for (Entity* b : bots_) check(b);
        if (!hit || mobsTrapBlocked(e, *hit)) continue;   // (parity scripts: the Transpolyporters want their fuse)
        // (a spell only on its caster - Elune's Blessing's quest credit: an ownerless trap's target casts it on itself, as
        // GameObject::Update has the victim cast when there is no owner)
        bool selfOnly = false;
        for (int k = 0; k < 3; ++k) if (s->effect[k]) { selfOnly = s->targetA[k] == 1; if (!selfOnly) break; }
        castSpell(selfOnly ? *hit : e, s->id, hit->guid, nullptr, nowMs, true, 0);
        e.trapArmMs = nowMs + (t->data[5] ? t->data[5] : 4u) * 1000u;
        if (t->data[4] && ++e.goUses >= t->data[4]) objectGone(e, nowMs);   // (its charges used: GO_JUST_DEACTIVATED)
    }
}

// Unit::CanDetectInvisibilityOf: a creature's invisibility (SPELL_AURA_MOD_INVISIBILITY, by type: the aura's misc, its
// amount the level) is seen by a detection (SPELL_AURA_MOD_INVISIBILITY_DETECTION) of one of its types at that level or
// more (Bodley, with the Extra-Dimensional Ghost Revealer). Unseen, the client is not told of it and it is no target.
bool World::playerDetects(const Entity& c, uint32_t nowMs) const {
    const UnitSpellState* cs = spellStateIf(c);
    if (!cs || !player_ || !data_) return true;
    if (c.alive() && player_->alive()) {   // (Unit::IsVisibleForOrDetect: Hunter's Mark shows the target to its caster)
        bool stalked = false;
        for (int i = 0; i < cs->auraCount && !stalked; ++i)
            for (int k = 0; k < 3; ++k)
                if ((cs->auras[i].effMask & (1 << k)) && cs->auras[i].type[k] == 68 && cs->auras[i].caster == player_->guid) { stalked = true; break; }
        if (stalked) return true;
    }
    int32_t inv[32] = {}, det[32] = {};
    uint32_t mask = 0;
    for (int i = 0; i < cs->auraCount; ++i)
        if (const SpellInfo* s = data_->spellInfo(cs->auras[i].spell))
            for (int k = 0; k < 3; ++k)
                if (s->effect[k] == 6 && s->aura[k] == 18 && (uint32_t)s->miscValue[k] < 32) {
                    mask |= 1u << s->miscValue[k];
                    inv[s->miscValue[k]] = std::max(inv[s->miscValue[k]], s->basePoints[k] + 1);
                }
    // a dead player detects nothing (IsVisibleForOrDetect: detect = false); a dead creature is just a corpse
    if (!player_->alive()) return !mask && !cs->stealthed;
    if (!mask) {   // stealth (VISIBILITY_GROUP_STEALTH): Unit::CanDetectStealthOf with the player as the detector, then sight
        if (!cs->stealthed || !c.alive()) return true;
        return canDetectStealth(*player_, c, nullptr, nowMs) && lineOfSight(*player_, c);
    }
    uint32_t ownMask = 0;
    if (const UnitSpellState* ps = spellStateIf(*player_))
        for (int i = 0; i < ps->auraCount; ++i)
            if (const SpellInfo* s = data_->spellInfo(ps->auras[i].spell))
                for (int k = 0; k < 3; ++k) {
                    if ((uint32_t)s->miscValue[k] >= 32) continue;
                    if (s->effect[k] == 6 && s->aura[k] == 19)
                        det[s->miscValue[k]] = std::max(det[s->miscValue[k]], s->basePoints[k] + 1);
                    if (s->effect[k] == 6 && s->aura[k] == 18) ownMask |= 1u << s->miscValue[k];   // same invisibility type: seen
                }
    // remainders 22 (F11): type 6 is the drunk case (CanDetectInvisibilityOf: a player's detect
    // level for it is the drunk value itself, so a drunk player sees the pink elekks)
    det[6] = std::max(det[6], (int32_t)profiles_[0].drunk);
    bool invSeen = false;
    for (int t = 0; t < 32; ++t)   // (any one type seen is enough)
        if ((mask & (1u << t)) && ((ownMask & (1u << t)) || inv[t] <= det[t])) invSeen = true;
    if (!invSeen) return false;
    // invisibility seen through is not stealth seen through: a stealthed creature still needs the stealth check
    if (cs->stealthed && c.alive()) return canDetectStealth(*player_, c, nullptr, nowMs) && lineOfSight(*player_, c);
    return true;
}

void World::tickInvisibility(uint32_t nowMs) {
    if (!player_ || nowMs < invisTickMs_) return;
    invisTickMs_ = nowMs + 500;
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || (e.hidden && !e.invisHidden)) continue;   // (a trigger stays hidden)
        const bool sees = playerDetects(e, nowMs);
        if (!sees && !e.hidden) {
            e.hidden = e.invisHidden = true;
            if (player_->target == e.guid) player_->target = 0;
            emit(SimEvent::Vanish, e.guid, 0, 0, 0);
        } else if (sees && e.invisHidden) {
            e.hidden = e.invisHidden = false;
            emit(SimEvent::Appear, e.guid, 0, 0, 0);
        }
    }
}

// GameObject::TriggerLinkedGameObject: a button, chest, spell focus or goober used springs its linked trap - the nearest
// spawned one of that entry within the trap spell's range (0.5 yd with none) - which casts at the user (GameObject::Use, TRAP)
void World::triggerLinkedTrap(const Entity& go, Entity& user, uint32_t nowMs) {
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    if (!t) return;
    const uint32_t trapEntry = t->type == 1 ? t->data[3] : t->type == 3 ? t->data[7] : t->type == 8 ? t->data[2] : t->type == 10 ? t->data[12] : 0;
    const GoTemplate* tt = trapEntry ? data_->gameObject(trapEntry) : nullptr;
    if (!tt || tt->type != 6) return;
    const SpellInfo* s = tt->data[3] ? data_->spellInfo(tt->data[3]) : nullptr;
    const float range = s ? std::max(0.5f, data_->rangeMax(*s)) : 0.5f;
    Entity* trap = nullptr;
    float best = range;
    for (Entity& g : goPool_) {
        if (!g.used || g.entry != trapEntry) continue;
        const float d = std::hypot(g.x - go.x, g.y - go.y);
        if (d <= best) { best = d; trap = &g; }
    }
    if (!trap || nowMs < trap->trapArmMs) return;   // T5: a linked trap honours its cooldown (data5)
    if (s) castSpell(*trap, s->id, user.guid, nullptr, nowMs, true, 0);
    if (tt->data[5]) trap->trapArmMs = nowMs + tt->data[5] * 1000u;
    if (tt->data[4] && ++trap->goUses >= tt->data[4]) {
        if (trap->goSpawn >= 0) objectGone(*trap, nowMs);
        else trap->goUses = 0;
    }
}

// GameObject::Use, FISHINGNODE: hooked or not, the zone's skill, the catch
uint8_t World::useBobber(Entity& b, uint32_t nowMs) {
    if (!player_ || b.guid != bobber_) return 3;
    const bool biting = biteAtMs_ == 0 && b.despawnMs && nowMs + 5000 >= b.despawnMs && nowMs < b.despawnMs;
    auto endCast = [&] {
        UnitSpellState& st = spellState(*player_);
        if (st.channelSpell) { st.channelEndMs = nowMs; }
    };
    if (!biting) { endCast(); b.despawnMs = nowMs; return 0; }
    const int32_t skill = (int32_t)skillValue(kFishing);
    uint32_t areaId = this->areaId, zoneId = this->zoneId;   // GameObject::Use: GetZoneAndAreaId of the bobber itself
    if (areaAtFn) { uint32_t a = 0, z = 0; if (areaAtFn(b.x, b.y, &a, &z) && (a || z)) { areaId = a; zoneId = z ? z : a; } }
    int32_t zoneSkill = 0;
    if (data_) {
        auto a = data_->fishingSkill.find(areaId);
        if (a != data_->fishingSkill.end()) zoneSkill = a->second;
        else if ((a = data_->fishingSkill.find(zoneId)) != data_->fishingSkill.end()) zoneSkill = a->second;
    }
    const int32_t chance = skill - zoneSkill + 5;
    const int32_t roll = 1 + (int32_t)rng_.below(100);
    bool success = skill >= zoneSkill && chance >= roll;
    // a fishing hole (a school of fish, type 25) within 20 yards: its loot, once the catch is made (vMaNGOS
    // LookupFishingHoleAround; SkillFail.Possible.FishingPool = 1, so a school does not save a failed catch)
    Entity* hole = nullptr;
    if (success) {   // T5: the nearest school, not the first in the pool
        float best = 20.5f;
        for (Entity& g : goPool_) {
            if (!g.used || g.goType != 25) continue;
            const float d = std::hypot(g.x - b.x, g.y - b.y);
            if (d <= best) { best = d; hole = &g; }
        }
    }
    if (success) {   // UpdateFishingSkill (only a catch teaches)
        auto it = skills_.find(kFishing);
        if (it != skills_.end() && it->second.value < it->second.max) {
            const uint32_t v = it->second.value;
            const int32_t c = v < 75 ? 100 : (int32_t)(2500 / std::max<uint32_t>(1, v - 50));
            if ((int32_t)(rng_.below(1000) + 1) <= c * 10) { ++it->second.value; skillsDirty = true; }
        }
    }
    if (!success) { endCast(); b.despawnMs = nowMs; return 1; }
    // the catch: the area's fishing loot, else the zone's
    b.lootCount = 0;
    b.lootMoney = 0;
    b.looted = false;
    b.goRolled = true;
    const std::vector<LootItem>* lt = nullptr;
    if (data_) {
        auto f = data_->fishLoot.find(areaId);
        if (f == data_->fishLoot.end()) f = data_->fishLoot.find(zoneId);
        if (f != data_->fishLoot.end()) lt = &f->second;
    }
    bool holeSpent = false;
    if (hole) {   // the school's own loot
        if (const GoTemplate* ht = data_->gameObject(hole->entry)) {
            auto gl = data_->goLoot.find(ht->data[1]);
            if (gl != data_->goLoot.end()) lt = &gl->second.items;
            // vMaNGOS Player::DoLootRelease, FISHINGHOLE: one more use; gone once it reaches minSuccessOpens..maxSuccessOpens
            const uint32_t lo = std::max<uint32_t>(1, ht->data[2]), hi = std::max(lo, ht->data[3]);
            hole->goUses = (uint8_t)std::min(255, hole->goUses + 1);
            holeSpent = hole->goUses >= lo + rng_.below(hi - lo + 1);
        }
    }
    std::vector<LootItem> withQuest;
    if (lt && hole) {   // T5: a school's quest loot can be caught while the quest wants it
        if (const GoTemplate* ht = data_->gameObject(hole->entry)) {
            auto qt = data_->goQuestLoot.find(ht->data[1]);
            if (qt != data_->goQuestLoot.end())
                for (const LootItem& li : qt->second)
                    if (questWantsItem(li.item)) { withQuest = *lt; withQuest.push_back(li); lt = &withQuest; }
        }
    }
    if (lt) {
        // fishing loot is one item (a group): pick by the chances; a condition_id entry the
        // player does not meet is not in the pick at all (pack6 LCND, LootGroup::Roll)
        auto fishAllowed = [&](const LootItem& li) {
            return !li.condition || conditionMet(li.condition, player_, hole ? hole : player_);
        };
        uint32_t total = 0;
        for (const LootItem& li : *lt) if (fishAllowed(li)) total += li.chance;
        uint32_t r = total ? rng_.below(total) : 0;
        for (const LootItem& li : *lt) {
            if (!fishAllowed(li)) continue;
            if (r < li.chance) {
                LootSlotState& s = b.loot[b.lootCount++];
                s.item = li.item;
                s.count = (uint16_t)rng_.range(li.minCount, li.maxCount);
                s.taken = false;
                s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
                break;
            }
            r -= li.chance;
        }
    }
    if (!b.lootCount) b.looted = true;
    if (holeSpent) objectGone(*hole, nowMs);   // (it comes back, or another of its pool, after its respawn time)
    endCast();
    b.despawnMs = nowMs + 60000;   // stays until the loot window closes
    return 2;
}

// ---------------------------------------------------------------- using items (CMSG_USE_ITEM)
std::string World::itemUseRequirement(uint32_t entry) const {
    if (!player_ || !data_) return "Item data is unavailable.";
    const auto& p = profiles_[0];
    const ItemTemplate* it = data_->item(entry);
    const ItemStats* is = data_->itemStat(entry);
    if (!it || !is) return "Item data is unavailable.";
    if (is->allowableRace && !(is->allowableRace & (1u << (p.race - 1))))
        return "Your race cannot use this item.";
    if (is->allowableClass && !(is->allowableClass & (1u << (p.cls - 1))))
        return "Your class cannot use this item.";
    if (it->requiredLevel > player_->level)
        return "Requires character level " + std::to_string(it->requiredLevel) + ".";
    if (is->requiredSkill && (!skillValue(is->requiredSkill) ||
        skillValue(is->requiredSkill) < is->requiredSkillRank)) {
        const auto* skill = data_->skillLines.find(is->requiredSkill);
        const std::string name = skill && !skill->name.empty() ? skill->name : "skill " + std::to_string(is->requiredSkill);
        return "Requires " + name + (is->requiredSkillRank ? " (" + std::to_string(is->requiredSkillRank) + ")" : "") + ".";
    }
    if (auto rs = data_->itemReqSpell.find(entry); rs != data_->itemReqSpell.end() && !knows(*player_, rs->second))
        return "You do not know the required spell to use this item.";   // CanUseItem: required_spell (specialist plans)
    if (!honorAllowsItem(entry))
        return "You don't have the required rank for that item.";   // CanUseItem: RequiredHonorRank
    if (const uint16_t skill = proficiencySkillOf(it->cls, it->subclass); skill && !skillValue(skill))
        return "You do not have the required proficiency for that item.";   // CanUseItem: GetProficiencySkill
    if (!repAllowsItem(entry)) {
        const auto& req = data_->itemRep.at(entry);
        const auto* faction = data_->factionEntry(req.faction);
        static const char* ranks[] = {"Hated", "Hostile", "Unfriendly", "Neutral", "Friendly", "Honored", "Revered", "Exalted"};
        return std::string("Requires ") + ranks[std::min<unsigned>(req.rank, 7)] + " reputation with " +
            (faction && !faction->name.empty() ? faction->name : "faction " + std::to_string(req.faction)) + ".";
    }
    return {};
}

int World::itemChargeSlot(uint32_t entry) const {
    const ItemStats* is = data_ ? data_->itemStat(entry) : nullptr;
    if (!is) return 0;
    for (int i = 0; i < 5; ++i)
        if (is->spells[i].spell && is->spells[i].charges) return i;
    return 0;
}
int32_t World::itemTemplateCharges(uint32_t entry) const {
    const ItemStats* is = data_ ? data_->itemStat(entry) : nullptr;
    if (!is) return 0;
    // Spell::TakeCastItem walks every spell slot, not just the on-use one: an expendable (negative) slot anywhere
    // makes the item used up, so it governs our one stored counter; else the on-use slot, else any charged slot.
    // r14: upstream stores one counter per slot (ITEM_FIELD_SPELL_CHARGES + i, Item::GetSpellCharges) and
    // TakeCastItem / CheckItems walk them all, but no item in the shipped pack has more than one charged
    // slot (2911 charged items checked, test ONLY_R14SPELL), and none is both stackable and multi-charge
    // (the one case where upstream's stackable skip would differ), so the one stored counter is the same
    // counter upstream would move. The wire field still goes out at the charged slot's own index.
    int32_t any = 0;
    for (const ItemSpell& sp : is->spells) {
        if (!sp.spell || !sp.charges) continue;
        if (sp.charges < 0) return sp.charges;
        if (!any || sp.trigger == 0) any = sp.charges;
    }
    return any;
}
int32_t World::itemChargesLeft(uint32_t entry, int16_t stored) const {
    const int32_t full = itemTemplateCharges(entry);
    if (!full) return 0;
    return stored == INT16_MIN ? (full < 0 ? -full : full) : std::max<int32_t>(0, stored);
}
void World::spendItemCharge(int at, uint32_t entry) {
    CharacterProfile& p = profiles_[0];
    const int32_t full = itemTemplateCharges(entry);
    if (!full) { if (at < 100) removePlayerItems(entry, 1); return; }
    if (at >= 100) {   // worn
        const int slot = at - 100;
        if (slot < 0 || slot > 18 || p.equipment[(size_t)slot] != entry) return;
        const int32_t left = itemChargesLeft(entry, p.equipCharges[(size_t)slot]) - 1;
        if (left <= 0 && full < 0) { destroyItem(true, slot, 1); return; }   // expendable worn item used up
        p.equipCharges[(size_t)slot] = (int16_t)std::max<int32_t>(0, left);
        return;
    }
    if (at < 0 || at >= p.bagCount || p.bag[at].entry != entry) {   // the bags moved: the first of that item
        at = -1;
        for (int i = 0; i < p.bagCount; ++i) if (p.bag[i].entry == entry) { at = i; break; }
        if (at < 0) return;
    }
    BagItem& b = p.bag[at];
    const int32_t left = itemChargesLeft(entry, b.spellCharges) - 1;
    if (left > 0) { b.spellCharges = (int16_t)left; return; }
    if (full > 0) { b.spellCharges = 0; return; }   // spent but kept (Manual Crowd Pummeler)
    // expendable: one unit goes; the next unit of the stack starts with full charges
    if (b.count > 1) { b.count = (uint16_t)(b.count - 1); b.spellCharges = INT16_MIN; b.crafted = std::min(b.crafted, b.count); }
    else removeBagItemAt(at, 1);
    refreshQuestItems();
}

uint8_t World::useItem(int index, uint64_t target, uint32_t nowMs, const float* dest, int wornSlot) {
    if (!player_ || !data_) return 28;
    CharacterProfile& p = profiles_[0];
    if (wornSlot >= 0) {   // a worn item: a trinket's on-use spell
        if (wornSlot > 18 || !p.equipment[(size_t)wornSlot]) return 38;
    } else if (index < 0 || index >= p.bagCount || !p.bag[index].entry) return 38;   // ITEM_GONE
    const uint32_t entry = wornSlot >= 0 ? p.equipment[(size_t)wornSlot] : p.bag[index].entry;
    const ItemTemplate* it = data_->item(entry);
    const ItemStats* is = data_->itemStat(entry);
    if (!it || !is) return 28;
    if (!itemUseRequirement(entry).empty()) return 44;
    // HandleUseItemOpcode: an equippable item is used worn, not from the bags (trinkets);
    // and no bag items while shapeshifted (worn ones still work, the 1.12 rule)
    if (wornSlot < 0 && it->inventoryType != 0) return 24;   // EQUIPPED_ITEM
    if (wornSlot < 0) {
        const uint8_t form = formOf(*player_);
        if (form && form < 17) return 74;   // NO_ITEMS_WHILE_SHAPESHIFTED (stances 17-19 are not forms)
    }
    // WorldSession::HandleUseItemOpcode: a bind-on-use (and pickup / quest) item is bound once used
    if (is->bonding == 1 || is->bonding == 3 || is->bonding == 4) {
        if (wornSlot >= 0) p.equipBound |= 1u << wornSlot;
        else p.bag[index].flags |= kBagSoulbound;
    }
    // pack6: item_required_target (Item::IsTargetValidForItemUse, after the binding above as in
    // HandleUseItemOpcode): with rows for this item, the unit target must be a creature of a
    // listed entry, living for type 1 and dead for type 2 - no target, a player or the wrong
    // creature is SPELL_FAILED_BAD_TARGETS and nothing is cast or spent
    if (auto rt = data_->itemReqTarget.find(entry); rt != data_->itemReqTarget.end()) {
        const Entity* tgt = target ? entity(target) : nullptr;
        bool fit = false;
        if (tgt && tgt->objType == 3)
            for (const auto& [ty, te] : rt->second)
                fit = fit || (tgt->entry == te && (ty == 1 ? tgt->alive() : !tgt->alive()));
        if (!fit) return 10;   // BAD_TARGETS
    }
    // remainders 57: Gurubashi Mojo Madness (19931) - its Extinguish spell (24264)
    // puts out the Brazier of Madness in Zul'Gurub and calls the Edge of Madness
    // boss. Away from the brazier, or with a boss already up or beaten this
    // lockout, the use is refused and the mojo is not spent.
    if (entry == 19931 && wornSlot < 0) {
        if (!zgSummonMadness(nowMs)) return 10;   // BAD_TARGETS: no brazier to extinguish here
        removePlayerItems(entry, 1);
        return 0;
    }
    UnitSpellState& st = spellState(*player_);
    // a recipe / a book: its "learn" spell (trigger 6)
    for (const ItemSpell& sp : is->spells)
        if (sp.spell && sp.trigger == 6) {
            if (knowsWholeSpell(sp.spell)) return 99;   // (already known)
            learnSpell(sp.spell, true);
            if (const SpellInfo* ls = data_->spellInfo(sp.spell))
                for (int k = 0; k < 3; ++k)
                    if (ls->effect[k] == E_LEARN_SPELL && ls->triggerSpell[k]) learnSpell(ls->triggerSpell[k], true);
            removePlayerItems(entry, 1);
            return 0;
        }
    // the on-use spells (trigger 0): Player::CastItemUseSpell casts every one of them, the later ones triggered
    // (so charges/cooldowns are spent once, by the first: Spell::TakeCastItem returns early for a triggered spell)
    int useCount = 0;
    uint8_t firstError = 0;
    bool anyCast = false;
    for (const ItemSpell& sp : is->spells) {
        if (!sp.spell || sp.trigger != 0) continue;
        const SpellInfo* s = data_->spellInfo(sp.spell);
        if (!s) { if (!useCount) return 28; continue; }
        const bool first = useCount++ == 0;
        // reusing a mount item while mounted is the dismount toggle (castSpell cancels the aura):
        // the mount category cooldown gates mounting, never dismounting, and the toggle spends no charge
        const bool mountToggle = first && hasAuraTypeRaw(*player_, 78) &&
            (s->aura[0] == 78 || s->aura[1] == 78 || s->aura[2] == 78);
        if (first && !mountToggle) {
            // Spell::CheckCast via IsSpellReady(spell, item): the spell's own cooldown (whatever the item's
            // spellcooldown says - -1 leaves the spell's recovery time, 0 still sees another item's cooldown on
            // the same spell) and the item's category (whatever its category cooldown says - -1 leaves the
            // spell's category recovery time, which startSpellCooldown records under the item's category)
            auto c = st.cooldownEnd.find(sp.spell);
            if (c != st.cooldownEnd.end() && nowMs < c->second) return 40;   // ITEM_NOT_READY
            if (sp.category) {
                auto cc = st.categoryEnd.find(sp.category);
                if (cc != st.categoryEnd.end() && nowMs < cc->second) return 40;
            }
            if (itemTemplateCharges(entry)) {   // CheckItems: NO_CHARGES_REMAIN (any charged slot, as TakeCastItem walks them all)
                const int16_t stored = wornSlot >= 0 ? p.equipCharges[(size_t)wornSlot] : p.bag[index].spellCharges;
                if (itemChargesLeft(entry, stored) <= 0) return 68;
            }
            if (it->cls == 0) {   // consumable at full pools is refused, not wasted (1.11 rule; either pool saves a rejuvenation potion)
                const Entity* tgt = target ? entity(target) : player_;
                if (tgt && tgt->self) {
                    uint8_t fail = 0;
                    for (int k = 0; k < 3; ++k) {
                        if (s->effect[k] == 10) {   // HEAL
                            if (tgt->hp >= (int32_t)tgt->maxHp) fail = 1; else { fail = 0; break; }
                        } else if (s->effect[k] == 30) {   // ENERGIZE (misc: the power)
                            if (s->miscValue[k] != (int32_t)tgt->powerType || tgt->power >= (int32_t)tgt->maxPower) fail = 2;
                            else { fail = 0; break; }
                        }
                    }
                    if (fail) return fail;
                }
            }
        }
        {   // Player::CastItemUseSpell: AURA_INTERRUPT_ITEM_USE_CANCELS (stealth is kept by a spell allowed while stealthed)
            UnitSpellState& ist = spellState(*player_);
            for (int i = ist.auraCount - 1; i >= 0; --i) {
                if (ist.auras[i].passive) continue;
                const SpellInfo* as = data_->spellInfo(ist.auras[i].spell);
                if (!as || !(as->auraInterruptFlags & 0x2000u)) continue;
                if (as->dispel == 5 && (s->attrEx & 0x20u)) continue;
                removeEngineAura(*player_, i, false, nowMs);
            }
        }
        uint64_t tg = target;
        if (!tg) tg = player_->guid;
        if (first) {
            // charges / consumables: batch M - Spell::TakeCastItem in Spell::cast, so an item with a cast time is
            // spent when the cast finishes (executeSpell spends it; an interrupted cast clears this in
            // cancelSpellCast) and instant and channelled ones at once (executeSpell, before the effects).
            // Cooldowns likewise start in startSpellCooldown at cast finish, not here at cast start.
            itemToConsume_ = 0; itemChargeAt_ = -1;
            if (!mountToggle && itemTemplateCharges(entry)) {
                itemToConsume_ = entry;
                itemChargeAt_ = wornSlot >= 0 ? 100 + wornSlot : index;
            }
        }
        const uint8_t r = castSpell(*player_, sp.spell, tg, dest, nowMs, !first, entry);
        if (!r) anyCast = true;
        if (first && r) { itemToConsume_ = 0; itemChargeAt_ = -1; firstError = r; }
        if (first && !r && itemToConsume_ == entry && spellState(*player_).castSpell != sp.spell) {
            // the cast neither finished through executeSpell (which spends the charge) nor is still running
            // (which spends it at the finish): spend it here, as before
            spendItemCharge(itemChargeAt_, entry);
            itemToConsume_ = 0; itemChargeAt_ = -1;
        }
    }
    if (useCount) return anyCast ? 0 : firstError;   // a later on-use spell can still go off when the first is refused
    return 99;
}

// ---------------------------------------------------------------- moving ends casts (SPELL_INTERRUPT_FLAG_MOVEMENT),
// channels (CHANNEL_FLAG_MOVEMENT) and auras (AURA_INTERRUPT_FLAG_MOVE / NOT_SEATED: food, drink, stealth-like)
void World::setStandState(Entity& e, uint8_t state) {
    if (e.standState == state) return;
    e.standState = state;
    emit(SimEvent::UnitField, e.guid, 0, 138, state, 0, e.self ? 0x29 : 0);   // (flags 0x29: the player's: SMSG_STANDSTATE_UPDATE too)
    if (state == 0) removeAurasByInterrupt(e, 0x40000u);   // (Unit::SetStandState: up, what needed sitting ends)
}

void World::removeAurasByInterrupt(Entity& e, uint32_t flags, uint32_t except) {
    auto it = spellState_.find(e.guid);
    if (it == spellState_.end() || !data_) return;
    UnitSpellState& st = it->second;
    for (int i = st.auraCount - 1; i >= 0; --i) {
        if (st.auras[i].passive) continue;
        const SpellInfo* s = data_->spellInfo(st.auras[i].spell);
        if (s && (s->auraInterruptFlags & flags) && s->id != except) {
            const uint64_t by = st.auras[i].caster;
            removeEngineAura(e, i, false, now_);
            channelAuraBroken(by, s->id, now_);
        }
    }
}

void World::playerMoved(Entity& p, uint32_t nowMs) {
    UnitSpellState& st = spellState(p);
    st.lastMovedMs = nowMs;   // (parity pass: Auto Shot waits while moving)
    if (st.castSpell) {
        const SpellInfo* s = data_ ? data_->spellInfo(st.castSpell) : nullptr;
        if (s && (s->interruptFlags & 0x1)) cancelSpellCast(p, 35, nowMs);
    }
    if (st.channelSpell) {
        const SpellInfo* s = data_ ? data_->spellInfo(st.channelSpell) : nullptr;
        if (s && (s->channelInterruptFlags & 0x8)) cancelSpellCast(p, 35, nowMs);
    }
    removeAurasByInterrupt(p, 0x8u | 0x40000u);   // MOVE, NOT_SEATED
}

}  // namespace offline
}  // namespace w3n

namespace w3n {
namespace offline {
// vMaNGOS GameObject::Use / FinishRitual for a summoning ritual: the owner channels, the others of the group walk up and use
// the object; with enough participants (the owner counts) the object casts its spell, and a ritual with a caster-target spell
// (Ritual of Doom: 20625, an instant kill) casts it on a random participant. Here the companions are the group.
void World::ritualTick(Entity& go, uint32_t nowMs) {
    const GoTemplate* t = data_ ? data_->gameObject(go.entry) : nullptr;
    Entity* owner = entity(go.owner);
    if (!t || !owner || !owner->alive()) { go.despawnMs = nowMs; ritualUsers_.erase(go.guid); return; }
    UnitSpellState& st = spellState(*owner);
    if (st.channelSpell != t->data[2]) { go.despawnMs = nowMs; ritualUsers_.erase(go.guid); return; }   // (interrupted: the ritual is gone)
    std::vector<uint64_t>& users = ritualUsers_[go.guid];
    for (Entity* b : bots_) {
        if (!b || !b->alive() || b->victim || std::find(users.begin(), users.end(), b->guid) != users.end()) continue;
        if (std::hypot(b->x - go.x, b->y - go.y) < 4.0f) { users.push_back(b->guid); b->comeStay = false; b->moving = false; }
        else if (!b->comeStay) { b->comeStay = true; b->stayX = go.x; b->stayY = go.y; }
    }
    if ((uint32_t)users.size() + 1 < t->data[0] || !t->data[1]) return;
    // complete: the spell (Doom: the Doomguard), then the sacrifice, then the ritual is over
    castSpell(*owner, t->data[1], owner->guid, nullptr, nowMs, true, 0);
    if (t->data[4]) {
        const size_t pick = rng_.below((uint32_t)users.size() + 1);   // (the owner is one of them)
        Entity* victim = pick == users.size() ? owner : entity(users[pick]);
        if (victim && victim->alive()) engineDamage(*victim, *victim, victim->hp + 1000000, t->data[4], 0, nowMs, 0, false);   // (the spell is an instant kill, cast by the victim on itself)
    }
    st.channelSpell = 0;
    emit(SimEvent::CastFailed, owner->guid, 0, 0, 0, 0, 0xFF);
    go.despawnMs = nowMs;
    ritualUsers_.erase(go.guid);
}
}  // namespace offline
}  // namespace w3n
