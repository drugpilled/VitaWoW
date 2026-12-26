// batch C: what items do beyond their stats - chance-on-hit spells (Player::CastItemCombatSpell), items that hold loot
// (clams, sacks: CMSG_OPEN_ITEM, item_loot_template), lockboxes (Pick Lock on an item), disenchanting
// (Spell::EffectDisEnchant, disenchant_loot_template).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kItemFlagLootable = 0x4, kItemFlagNoDisenchant = 0x8000;
constexpr uint16_t kLockpicking = 633, kEnchanting = 333;
// the Enchanting a disenchant wants (1.12 had no column for it: the item level, as the client's tooltips of the time)
uint16_t disenchantSkillFor(const ItemTemplate& it) {
    const uint32_t l = it.itemLevel;
    if (it.quality >= 4) return l <= 55 ? 225 : 300;
    if (l <= 20) return 1;
    if (l <= 25) return 25;
    if (l <= 30) return 50;
    if (l <= 35) return 75;
    if (l <= 40) return 100;
    if (l <= 45) return 125;
    if (l <= 50) return 150;
    if (l <= 55) return 175;
    return 200;
}
}  // namespace

// ---------------------------------------------------------------- chance on hit
void World::itemCombatProcs(Entity& a, Entity& victim, uint32_t nowMs) {
    if (!data_ || !(a.self || a.bot) || !victim.alive() || procDepth_ > 1) return;
    const CharacterProfile& pr = profileOf(a);
    const int hand = procHand_ == 16 ? 16 : procHand_ == 17 ? 17 : 15;   // (vMaNGOS CastItemCombatSpell: a weapon's procs and enchants go with its own swing)
    const ItemTemplate* mh = data_->item(pr.equipment[(size_t)hand]);
    // Remainders 18 (I5): CastItemCombatSpell procs only the swung weapon itself - a chance-on-hit
    // spell on anything else never triggers (ObjectMgr logs it as a data error), and with no weapon
    // in the swung hand there is nothing to proc (GetWeaponForAttack). Before, every worn item's
    // chance-on-hit spells rolled on every swing.
    if (!mh || mh->cls != 2 || slotBrokenFor(pr, hand)) return;   // I2: a broken weapon procs nothing
    const float speedMs = (float)mh->delayMs;
    const uint32_t entry = pr.equipment[(size_t)hand];
    if (const ItemStats* is = data_->itemStat(entry)) {
        const ItemExtra* x = data_->itemExtraOf(entry);
        for (int k = 0; k < 5; ++k) {
            const ItemSpell& sp = is->spells[k];
            if (!sp.spell || sp.trigger != 2) continue;
            const SpellInfo* si = data_->spellInfo(sp.spell);
            if (!si) continue;
            // an extra-attack proc does not proc off an extra attack (the whole call stops, as upstream)
            if (a.extraAtk) {
                bool extra = false;
                for (int j = 0; j < 3; ++j) extra = extra || si->effect[j] == 19;   // SPELL_EFFECT_ADD_EXTRA_ATTACKS
                if (extra) return;
            }
            // the triggered cast skips the global cooldown, so a proc spell on it is held (HasGCD)
            if (si->startRecoveryTime)
                if (const UnitSpellState* as = spellStateIf(a); as && nowMs < as->gcdEnd) continue;
            // GetPPMProcChance (weapon speed x PPM / 600) when the item has a rate, else the spell's own chance;
            // a chance over 100 is the PPM sentinel with no rate exported: vMaNGOS falls back to 1 PPM
            // (CastItemCombatSpell), it does not mean "every hit" (205 pack procs carried 101 with no rate)
            const float chance = x && x->ppm[k] > 0 ? speedMs * x->ppm[k] / 600.0f
                               : si->procChance > 100 ? speedMs / 600.0f : (float)si->procChance;
            if (chance <= 0 || (float)rng_.below(1000000) / 10000.0f >= chance) continue;
            ++procDepth_;
            castSpell(a, sp.spell, victim.guid, nullptr, nowMs, true, entry);   // (CastItemCombatSpell casts the item spell on the victim, positive or not; only an enchant's positive proc goes to the wielder)
            --procDepth_;
            if (!victim.alive() || !a.alive()) return;
        }
    }
    // the swung weapon's enchantments of the "combat spell" kind (Crusader, poisons, Fiery Weapon ...);
    // a ranged weapon's enchants proc on its shots too (CastItemCombatSpell with RANGED_ATTACK)
    CharacterProfile& mpr = const_cast<CharacterProfile&>(pr);
    ItemEnchants& en = mpr.equipEnch[(size_t)hand];
    // I2: every enchantment slot can carry a combat spell, the random property's included (CastItemCombatSpell
    // loops all slots); only the temporary one spends charges
    const std::array<uint32_t, 5> enchIds = data_->itemEnchantIds(en);
    for (int slot = 0; slot < 5; ++slot) {
        const uint32_t id = enchIds[(size_t)slot];
        const EnchantDef* d = id ? data_->enchant(id) : nullptr;
        if (!d) continue;
        for (int k = 0; k < 3; ++k) {
            if (d->type[k] != 1 || !d->spell[k]) continue;
            const SpellInfo* si = data_->spellInfo(d->spell[k]);
            if (!si) continue;
            auto pp = data_->enchantPpm.find(d->spell[k]);
            if (pp == data_->enchantPpm.end()) {   // (the first rank's rate)
                auto ch = data_->spellChain.find(d->spell[k]);
                if (ch != data_->spellChain.end()) pp = data_->enchantPpm.find(ch->second.first);
            }
            const float chance = pp != data_->enchantPpm.end() && pp->second > 0 ? speedMs * pp->second / 600.0f
                               : d->amount[k] ? (float)d->amount[k] : speedMs / 600.0f;
            if ((float)rng_.below(1000000) / 10000.0f >= applySpellMod(a, *si, 18, chance)) continue;   // SPELLMOD_CHANCE_OF_SUCCESS (Improved Poisons)
            ++procDepth_;
            // CastItemCombatSpell: a positive proc spell is cast on the wielder, not the victim
            castSpell(a, d->spell[k], spellIsPositive(*si) ? a.guid : victim.guid, nullptr, nowMs, true, mh->entry);
            --procDepth_;
            if (slot == 1 && en.charges) {   // a poison's charges (the temporary slot)
                if (--en.charges == 0) {
                    en.temp = 0; en.tempMs = 0;
                    recalcStats(a); applyPassives(a);   // (ApplyEnchantment(false): its stats go with it)
                    if (a.self) emit(SimEvent::Message, a.guid, 0, 115, 0, 0, 0xEA);
                } else if (a.self) emit(SimEvent::Message, a.guid, 0, 115, 0, 0, 0xEA);   // (the charge count shown is current)
            }
            if (!victim.alive() || !a.alive()) return;
        }
    }
}

// batch D: a companion's poison / imbue (it has no item targets: the main hand)
void World::companionWeaponEnchant(Entity& bot, const SpellInfo& s, int k) {
    if (!data_ || !bot.bot) return;
    CharacterProfile& p = profileOfMutable(bot);
    if (!p.equipment[15]) return;
    ItemEnchants& en = p.equipEnch[15];
    const uint32_t id = (uint32_t)s.miscValue[k];
    if (!id) return;
    if (s.effect[k] == 53) en.perm = id;
    else {
        uint32_t secs = (uint32_t)std::max(1, effectValue(bot, s, k, 0));
        if (secs < 60 && s.family == 8) secs = 1800;
        en.temp = id;
        en.tempMs = secs * 1000u;
        auto c = data_->enchantCharges.find(s.id);
        en.charges = c != data_->enchantCharges.end() ? c->second : 0;
    }
    recalcStats(bot);
    applyPassives(bot);
}

// the temporary enchantments' time (in the bags too, as vMaNGOS's enchant durations): once a second
void World::tickEnchants(uint32_t nowMs) {
    if ((nowMs / 1000) == (lastEnchantTick_ / 1000)) return;
    const uint32_t diff = lastEnchantTick_ ? std::min<uint32_t>(nowMs - lastEnchantTick_, 5000) : 0;
    lastEnchantTick_ = nowMs;
    if (!diff || !player_) return;
    bool worn = false, any = false;
    auto run = [&](ItemEnchants& en, bool w) {
        if (!en.temp || !en.tempMs) return;
        if (en.tempMs > diff) { en.tempMs -= diff; return; }
        en.temp = 0; en.tempMs = 0; en.charges = 0;
        any = true; worn = worn || w;
    };
    CharacterProfile& p = profiles_[0];
    for (int s = 0; s < 19; ++s) run(p.equipEnch[(size_t)s], true);
    for (int i = 0; i < p.bagCount; ++i) run(p.bag[i].ench, false);
    for (int i = 0; i < p.bankCount; ++i) run(p.bank[(size_t)i].ench, false);   // (banked items stay in the duration list)
    if (worn) { recalcStats(*player_); applyPassives(*player_); }
    if (any) emit(SimEvent::Message, player_->guid, 0, 0, 0, 0, 0xEA);
    for (Entity* b : bots_) {   // (batch D: the companions' poisons and imbues)
        if (!b) continue;
        worn = false;
        run(profileOfMutable(*b).equipEnch[15], true);
        if (worn) { recalcStats(*b); applyPassives(*b); }
    }
}

// ---------------------------------------------------------------- items that hold loot
Entity* World::itemLootHolder(uint64_t guid) { return itemLoot_.used && itemLoot_.guid == guid ? &itemLoot_ : nullptr; }

void World::fillLoot(Entity& holder, const std::vector<LootItem>& items) {
    holder.lootCount = 0;
    holder.lootMoney = 0;
    holder.looted = false;
    const std::vector<uint8_t> drop = rollLootList(items);
    for (size_t k = 0; k < items.size() && holder.lootCount < kMaxLoot; ++k) {
        if (!drop[k] || lootStartQuestSuppressed(items[k].item)) continue;
        LootSlotState& s = holder.loot[holder.lootCount++];
        s.item = items[k].item;
        s.count = (uint16_t)rng_.range(items[k].minCount, std::max(items[k].minCount, items[k].maxCount));
        s.taken = false;
        s.prop = data_ ? data_->rollRandomProperty(s.item, rng_) : 0;   // I4: rolled when the loot is made
    }
}

// the bag item at 'index' opened (right-click): 0 and the loot holder ready, or why not
uint8_t World::openItem(int index, uint64_t itemGuid, std::string* why) {
    if (!data_ || !player_) return 1;
    CharacterProfile& p = profiles_[0];
    if (index < 0 || index >= p.bagCount || !p.bag[index].entry) return 1;
    const uint32_t entry = p.bag[index].entry;
    const ItemExtra* x = data_->itemExtraOf(entry);
    auto lt = data_->itemLoot.find(entry);
    if (!x || !(x->flags & kItemFlagLootable) || lt == data_->itemLoot.end()) { if (why) *why = "You can't open that."; return 1; }
    if (x->lock && !(p.bag[index].flags & kBagUnlocked)) { if (why) *why = "Item is locked."; return 2; }
    if (itemLoot_.used && itemLootIndex_ == index && itemLootEntry_ == entry && itemLoot_.guid == itemGuid && !itemLootDisenchant_)
        return 0;   // (opened before and not emptied: the same contents)
    itemLoot_ = Entity();
    itemLoot_.used = true;
    itemLoot_.objType = 1;   // (an item: TYPEID_ITEM)
    itemLoot_.guid = itemGuid;
    itemLoot_.dead = true;
    itemLootIndex_ = index;
    itemLootEntry_ = entry;
    itemLootDisenchant_ = false;
    fillLoot(itemLoot_, lt->second);
    return 0;
}

// the loot window closed: an emptied (or disenchanted) item goes; true when the bags changed
bool World::itemLootReleased() {
    if (!itemLoot_.used) return false;
    bool left = itemLoot_.lootMoney != 0;
    for (int i = 0; i < itemLoot_.lootCount; ++i) left = left || !itemLoot_.loot[(size_t)i].taken;
    bool changed = false;
    if (!left || itemLootDisenchant_) {
        CharacterProfile& p = profiles_[0];
        int idx = itemLootIndex_;
        if (idx < 0 || idx >= p.bagCount || p.bag[idx].entry != itemLootEntry_) {   // (the bags moved: the first of that item)
            idx = -1;
            for (int i = 0; i < p.bagCount; ++i) if (p.bag[i].entry == itemLootEntry_) { idx = i; break; }
        }
        if (idx >= 0) { removeBagItemAt(idx, 1); changed = true; }
        itemLoot_ = Entity();
    }
    return changed;
}

void World::removeBagItemAt(int idx, uint16_t count) {
    CharacterProfile& p = profiles_[0];
    if (idx < 0 || idx >= p.bagCount) return;
    BagItem& b = p.bag[idx];
    const uint32_t entry = b.entry;
    if (b.count > count) { b.count = (uint16_t)(b.count - count); refreshQuestItems(); return; }
    for (int i = idx; i + 1 < p.bagCount; ++i) p.bag[i] = p.bag[i + 1];
    p.bag[--p.bagCount] = BagItem();
    (void)entry;
    refreshQuestItems();   // parity audit Q2
}

// ---------------------------------------------------------------- spells on an item: Pick Lock, Disenchant
uint8_t World::checkItemTargetCast(const SpellInfo& s, int index) {
    if (!data_) return 0;
    const CharacterProfile& p = profiles_[0];
    for (int k = 0; k < 3; ++k) {
        if (s.effect[k] == 53 || s.effect[k] == 54) {   // ENCHANT_ITEM / _TEMPORARY: the item class the spell names
            const ItemTemplate* it = data_->item(itemTargetEntry(index));
            if (!it) return 10;
            if ((s.attributes & 0x200u) && index != 115) return 26;   // HELD_ITEM_ONLY: the main hand only
            if (s.equippedItemClass >= 0 && (int32_t)it->cls != s.equippedItemClass) return 25;   // EQUIPPED_ITEM_CLASS
            if (s.equippedItemClass >= 0 && s.equippedItemSubClassMask && !(s.equippedItemSubClassMask & (1u << it->subclass))) return 25;
            if (s.equippedItemInvTypeMask && it->inventoryType < 32 && !(s.equippedItemInvTypeMask & (1u << it->inventoryType))) return 25;
        }
        if (s.effect[k] == 99) {   // DISENCHANT
            if (index < 0 || index >= p.bagCount) return 14;   // CANT_BE_DISENCHANTED
            const ItemTemplate* it = data_->item(p.bag[index].entry);
            const ItemExtra* x = data_->itemExtraOf(p.bag[index].entry);
            if (!it || !x || !x->disenchant || (x->flags & kItemFlagNoDisenchant) || !data_->disenchantLoot.count(x->disenchant)) return 14;
            if (skillValue(kEnchanting) < disenchantSkillFor(*it)) return 44;   // LOW_CASTLEVEL
        }
        if (s.effect[k] == 33 && index >= 0) {   // OPEN_LOCK on an item (a lockbox)
            if (index >= p.bagCount) return 10;   // (a backpack item only)
            const ItemExtra* x = data_->itemExtraOf(p.bag[index].entry);
            if (!x || !x->lock) return 10;
            if (p.bag[index].flags & kBagUnlocked) return 10;   // (already open)
            const std::vector<LockCase>* lock = data_->locks.lock(x->lock);
            int32_t req = 1;
            bool has = !lock;
            if (lock)
                for (const LockCase& c : *lock)
                    if (c.type == 2 && c.index == (uint32_t)s.miscValue[k]) { has = true; req = (int32_t)c.skill; }
            if (!has) return 10;
            if (!lock && (uint32_t)s.miscValue[k] == 1) req = itemLockSkillReq(p.bag[index].entry);   // (no locks.txt: the 1.12 table)
            if ((uint32_t)s.miscValue[k] == 1 && (int32_t)skillValue(kLockpicking) + lockSkillBonus(s, k) < req) return 44;   // (+ Pick Lock's 5)
        }
    }
    return 0;
}

bool World::itemTargetEffect(Entity& caster, const SpellInfo& s, int k, uint32_t nowMs) {
    (void)nowMs;
    if (!caster.self || !data_ || curItemTarget_ < 0) return false;
    CharacterProfile& p = profiles_[0];
    const int idx = curItemTarget_;
    if (itemTargetEntry(idx) != curItemTargetEntry_) return true;   // (moved or gone while we cast)
    if (s.effect[k] == 53 || s.effect[k] == 54) {   // an enchantment: on the item; its effects if worn (Player::ApplyEnchantment)
        ItemEnchants* en = itemTargetEnchants(idx);
        const uint32_t id = (uint32_t)s.miscValue[k];
        if (s.effect[k] == 53) craftSkillGain(s.id);   // vMaNGOS EffectEnchantItemPerm: UpdateCraftSkill (the recipe's colour)
        if (!en || !id) return true;
        if (s.effect[k] == 53) en->perm = id;
        else {
            en->temp = id;
            uint32_t secs = (uint32_t)std::max(1, effectValue(caster, s, k, 0));   // (the effect's points: seconds)
            if (secs < 60 && s.family == 8) secs = 1800;   // (poisons: their points are 0 - 30 minutes, as in 1.12)
            en->tempMs = secs * 1000u;
            auto c = data_->enchantCharges.find(s.id);
            en->charges = c != data_->enchantCharges.end() ? c->second : 0;
        }
        if (idx >= 100) { recalcStats(caster); applyPassives(caster); }
        emit(SimEvent::Message, caster.guid, 0, (uint32_t)idx, 0, 0, 0xEA);
        return true;
    }
    if (idx >= 100) return true;   // (the rest: backpack items)
    if (s.effect[k] == 33) {   // a lockbox picked: unlocked (ITEM_FIELD_FLAGS 0x4), a skill-up
        const ItemExtra* x = data_->itemExtraOf(p.bag[idx].entry);
        if (!x || !x->lock) return true;
        p.bag[idx].flags |= kBagUnlocked;
        if ((uint32_t)s.miscValue[k] == 1) gatherSkillGain(kLockpicking, (uint16_t)std::max<int32_t>(0, itemLockSkillReq(p.bag[idx].entry)));   // (the pure skill: UpdateGatherSkill)
        emit(SimEvent::Message, caster.guid, 0, (uint32_t)idx, 0, 0, 0xEA);   // 0xEA: a bag item's fields changed
        return true;
    }
    if (s.effect[k] == 99) {   // disenchant: its loot window; the item goes when it closes
        const ItemExtra* x = data_->itemExtraOf(p.bag[idx].entry);
        auto dl = x ? data_->disenchantLoot.find(x->disenchant) : data_->disenchantLoot.end();
        if (dl == data_->disenchantLoot.end()) return true;
        itemLoot_ = Entity();
        itemLoot_.used = true;
        itemLoot_.objType = 1;
        itemLoot_.guid = curItemTargetGuid_;
        itemLoot_.dead = true;
        itemLootIndex_ = idx;
        itemLootEntry_ = p.bag[idx].entry;
        itemLootDisenchant_ = true;
        fillLoot(itemLoot_, dl->second);
        craftSkillGain(s.id);   // vMaNGOS EffectDisEnchant: UpdateCraftSkill(Disenchant) - its own colours (yellow 20, grey 60)
        emit(SimEvent::Message, caster.guid, itemLoot_.guid, s.id, 0, 0, 0xFA);   // 0xFA: open its loot window
        return true;
    }
    return false;
}

}  // namespace offline
}  // namespace w3n
