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
    const ItemTemplate* mh = data_->item(pr.equipment[15]);
    const float speedMs = mh && mh->cls == 2 ? (float)mh->delayMs : 2000.0f;
    for (int slot = 0; slot < 19; ++slot) {
        const uint32_t entry = pr.equipment[(size_t)slot];
        if (!entry || slot == 16 || slot == 17) continue;   // (the off hand's and ranged weapon's own swings: not tracked)
        const ItemStats* is = data_->itemStat(entry);
        if (!is) continue;
        const ItemExtra* x = data_->itemExtraOf(entry);
        for (int k = 0; k < 5; ++k) {
            const ItemSpell& sp = is->spells[k];
            if (!sp.spell || sp.trigger != 2) continue;
            const SpellInfo* si = data_->spellInfo(sp.spell);
            if (!si) continue;
            // GetPPMProcChance (weapon speed x PPM / 600) when the item has a rate, else the spell's own chance
            const float chance = x && x->ppm[k] > 0 ? speedMs * x->ppm[k] / 600.0f : (float)(si->procChance ? si->procChance : 0);
            if (chance <= 0 || (float)rng_.below(1000000) / 10000.0f >= chance) continue;
            ++procDepth_;
            castSpell(a, sp.spell, victim.guid, nullptr, nowMs, true, entry);
            --procDepth_;
            if (!victim.alive() || !a.alive()) return;
        }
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
        if (!drop[k]) continue;
        LootSlotState& s = holder.loot[holder.lootCount++];
        s.item = items[k].item;
        s.count = (uint16_t)rng_.range(items[k].minCount, std::max(items[k].minCount, items[k].maxCount));
        s.taken = false;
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
    if (b.count > count) { b.count = (uint16_t)(b.count - count); return; }
    for (int i = idx; i + 1 < p.bagCount; ++i) p.bag[i] = p.bag[i + 1];
    p.bag[--p.bagCount] = BagItem();
    (void)entry;
}

// ---------------------------------------------------------------- spells on an item: Pick Lock, Disenchant
uint8_t World::checkItemTargetCast(const SpellInfo& s, int index) {
    if (!data_) return 0;
    const CharacterProfile& p = profiles_[0];
    for (int k = 0; k < 3; ++k) {
        if (s.effect[k] == 99) {   // DISENCHANT
            if (index < 0 || index >= p.bagCount) return 14;   // CANT_BE_DISENCHANTED
            const ItemTemplate* it = data_->item(p.bag[index].entry);
            const ItemExtra* x = data_->itemExtraOf(p.bag[index].entry);
            if (!it || !x || !x->disenchant || (x->flags & kItemFlagNoDisenchant) || !data_->disenchantLoot.count(x->disenchant)) return 14;
            if (skillValue(kEnchanting) < disenchantSkillFor(*it)) return 44;   // LOW_CASTLEVEL
        }
        if (s.effect[k] == 33 && index >= 0) {   // OPEN_LOCK on an item (a lockbox)
            if (index >= p.bagCount) return 10;
            const ItemExtra* x = data_->itemExtraOf(p.bag[index].entry);
            if (!x || !x->lock) return 10;
            if (p.bag[index].flags & kBagUnlocked) return 10;   // (already open)
            const std::vector<LockCase>* lock = data_->locks.lock(x->lock);
            uint16_t req = 1;
            bool has = !lock;
            if (lock)
                for (const LockCase& c : *lock)
                    if (c.type == 2 && c.index == (uint32_t)s.miscValue[k]) { has = true; req = (uint16_t)c.skill; }
            if (!has) return 10;
            if ((uint32_t)s.miscValue[k] == 1 && skillValue(kLockpicking) < req) return 44;
        }
    }
    return 0;
}

bool World::itemTargetEffect(Entity& caster, const SpellInfo& s, int k, uint32_t nowMs) {
    (void)nowMs;
    if (!caster.self || !data_ || curItemTarget_ < 0) return false;
    CharacterProfile& p = profiles_[0];
    const int idx = curItemTarget_;
    if (idx >= p.bagCount || p.bag[idx].entry != curItemTargetEntry_) return true;
    if (s.effect[k] == 33) {   // a lockbox picked: unlocked (ITEM_FIELD_FLAGS 0x4), a skill-up
        const ItemExtra* x = data_->itemExtraOf(p.bag[idx].entry);
        if (!x || !x->lock) return true;
        p.bag[idx].flags |= kBagUnlocked;
        uint16_t req = 1;
        if (const std::vector<LockCase>* lock = data_->locks.lock(x->lock))
            for (const LockCase& c : *lock) if (c.type == 2 && c.index == (uint32_t)s.miscValue[k]) req = (uint16_t)c.skill;
        if ((uint32_t)s.miscValue[k] == 1) gatherSkillGain(kLockpicking, req);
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
        if (const ItemTemplate* it = data_->item(itemLootEntry_)) gatherSkillGain(kEnchanting, disenchantSkillFor(*it));
        emit(SimEvent::Message, caster.guid, itemLoot_.guid, s.id, 0, 0, 0xFA);   // 0xFA: open its loot window
        return true;
    }
    return false;
}

}  // namespace offline
}  // namespace w3n
