// the bank: 24 slots and up to six bank bags (BankBagSlotPrices.dbc prices, "K" lines of safelocs.txt). Like the
// backpack, every stored item keeps its own slot: 0..23 the bank's, 24 + 36 * bag + s inside a bank bag. Items move
// between any two slots of the bags and the bank (CMSG_SWAP_ITEM / _INV_ITEM / AUTOBANK / AUTOSTORE_BANK).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "offline_core.hpp"

namespace w3n {
namespace offline {

int World::bankBagSlotsOf(int j) const {
    if (j < 0 || j >= kBankBags) return 0;
    const uint32_t e = profiles_[0].bankBag[j];
    if (!e) return 0;
    const ItemStats* s = data_ ? data_->itemStat(e) : nullptr;
    return s ? (int)std::min<uint32_t>(s->containerSlots, (uint32_t)kBagStride) : 0;
}

bool World::bankSlotValid(int v) const {
    if (v < 0) return false;
    if (v < kBankMain) return true;
    const int j = (v - kBankMain) / kBagStride, s = (v - kBankMain) % kBagStride;
    return j < kBankBags && s < bankBagSlotsOf(j);
}

int World::indexAtBankVSlot(int v) const {
    const CharacterProfile& p = profiles_[0];
    for (int i = 0; i < p.bankCount; ++i) if (p.bank[(size_t)i].entry && p.bank[(size_t)i].slot == v) return i;
    return -1;
}

static bool bankBagTakes(const WorldData* d, uint32_t bagEntry, uint32_t item) {   // quivers: ammo; soul bags: shards
    if (!bagEntry || !d) return true;
    const ItemTemplate* b = d->item(bagEntry);
    const ItemTemplate* t = d->item(item);
    if (!b || !t) return true;
    if (const ItemStats* bs = d->itemStat(bagEntry); bs && bs->bagFamily)
        return (bs->bagFamily & (d->itemStat(item) ? d->itemStat(item)->bagFamily : 0u)) != 0;
    if (b->cls == 11) return t->cls == 6 && t->subclass == (b->subclass == 2 ? 2u : 3u);
    if (b->cls == 1 && b->subclass == 1) return item == 6265;
    if (b->cls == 1 && b->subclass == 2) return t->cls == 7 && t->subclass == 9;
    if (b->cls == 1 && b->subclass == 3) return t->cls == 7 && t->subclass == 12;
    if (b->cls == 1 && b->subclass == 4) return t->cls == 7 && (t->subclass == 1 || t->subclass == 3 || t->subclass == 4);
    return true;
}

int World::freeBankVSlot(uint32_t entry) const {
    const CharacterProfile& p = profiles_[0];
    for (int v = 0; v < kBankMain; ++v) if (indexAtBankVSlot(v) < 0) return v;
    for (int j = 0; j < kBankBags; ++j) {
        if (!p.bankBag[j] || !bankBagTakes(data_, p.bankBag[j], entry)) continue;
        for (int s = 0; s < bankBagSlotsOf(j); ++s) { const int v = kBankMain + j * kBagStride + s; if (indexAtBankVSlot(v) < 0) return v; }
    }
    return -1;
}

bool World::bankAddrToV(uint8_t bag, uint8_t slot, int* v) const {
    int r = -1;
    if (bag == 255) { if (slot >= 39 && slot <= 62) r = slot - 39; }
    else if (bag >= 63 && bag <= 68 && slot < kBagStride) r = kBankMain + (bag - 63) * kBagStride + slot;
    if (r < 0 || !bankSlotValid(r)) return false;
    if (v) *v = r;
    return true;
}

void World::bankVToAddr(int v, uint8_t* bag, uint8_t* slot) {
    if (v < kBankMain) { *bag = 255; *slot = (uint8_t)(39 + v); return; }
    *bag = (uint8_t)(63 + (v - kBankMain) / kBagStride);
    *slot = (uint8_t)((v - kBankMain) % kBagStride);
}

int World::bankFromBag(int bagIndex) {
    CharacterProfile& p = profiles_[0];
    if (bagIndex < 0 || bagIndex >= p.bagCount || !p.bag[bagIndex].entry) return -1;
    const int v = freeBankVSlot(p.bag[bagIndex].entry);
    if (v < 0 || p.bankCount >= kMaxBank) return -1;
    if (itemLoot_.used && itemLootIndex_ == bagIndex) itemLoot_ = Entity();   // (its open loot goes)
    BagItem b = takeBagItem(bagIndex);
    b.slot = (uint8_t)v;
    p.bank[p.bankCount] = b;
    return p.bankCount++;
}

int World::bagFromBank(int bankIndex) {
    CharacterProfile& p = profiles_[0];
    if (bankIndex < 0 || bankIndex >= p.bankCount || !p.bank[(size_t)bankIndex].entry) return -1;
    BagItem b = p.bank[(size_t)bankIndex];
    const int fv = freeVSlotFor(b.entry);
    if (fv < 0 || p.bagCount >= kMaxBag) return -1;
    for (int i = bankIndex; i + 1 < p.bankCount; ++i) p.bank[(size_t)i] = p.bank[(size_t)i + 1];
    p.bank[--p.bankCount] = BagItem();
    b.slot = (uint8_t)fv;
    p.bag[p.bagCount] = b;
    refreshQuestItems();
    return p.bagCount++;
}

int World::moveAny(bool fromBank, int fv, bool toBank, int tv) {
    CharacterProfile& p = profiles_[0];
    const int fi = fromBank ? indexAtBankVSlot(fv) : indexAtVSlot(fv);
    if (fi < 0) return 1;
    if (!(toBank ? bankSlotValid(tv) : bagSlotValid(tv))) return 1;
    if (fromBank == toBank && fv == tv) return 0;
    const int ti = toBank ? indexAtBankVSlot(tv) : indexAtVSlot(tv);
    BagItem* A = fromBank ? &p.bank[(size_t)fi] : &p.bag[fi];
    BagItem* B = ti < 0 ? nullptr : (toBank ? &p.bank[(size_t)ti] : &p.bag[ti]);
    auto holderOf = [&](bool bank, int v) -> uint32_t {   // the bag a slot is inside (0: the main slots)
        if (bank) return v < kBankMain ? 0u : p.bankBag[(v - kBankMain) / kBagStride];
        return v < kBackpackSlots ? 0u : p.wornBag[(v - kBackpackSlots) / kBagStride];
    };
    if (!bankBagTakes(data_, holderOf(toBank, tv), A->entry)) return 7;   // ONLY_AMMO_CAN_GO_HERE
    if (B && !bankBagTakes(data_, holderOf(fromBank, fv), B->entry)) return 7;
    auto drop = [&](bool bank, int i) {
        if (bank) { for (int k = i; k + 1 < p.bankCount; ++k) p.bank[(size_t)k] = p.bank[(size_t)k + 1]; p.bank[(size_t)(--p.bankCount)] = BagItem(); }
        else { for (int k = i; k + 1 < p.bagCount; ++k) p.bag[k] = p.bag[k + 1]; p.bag[--p.bagCount] = BagItem(); }
    };
    if (!B) {   // an empty slot
        BagItem moved = *A;
        moved.slot = (uint8_t)tv;
        if (fromBank == toBank) { A->slot = (uint8_t)tv; return 0; }
        if (toBank ? p.bankCount >= kMaxBank : p.bagCount >= kMaxBag) return 50;
        if (fromBank) { drop(true, fi); p.bag[p.bagCount++] = moved; refreshQuestItems(); }
        else { if (itemLoot_.used && itemLootIndex_ == fi) itemLoot_ = Entity(); drop(false, fi); p.bank[(size_t)p.bankCount++] = moved; refreshQuestItems(); }
        return 0;
    }
    const ItemTemplate* t = data_ ? data_->item(A->entry) : nullptr;
    const uint32_t maxStack = t ? std::max<uint32_t>(1, t->maxStack) : 1;
    if (A->entry == B->entry && maxStack > 1 && B->count < maxStack) {   // stacks join
        const uint32_t mv = std::min<uint32_t>(maxStack - B->count, A->count);
        B->count = (uint16_t)(B->count + mv);
        if (mv >= A->count) { drop(fromBank, fi); refreshQuestItems(); }
        else A->count = (uint16_t)(A->count - mv);
        return 0;
    }
    if (fromBank == toBank) { std::swap(A->slot, B->slot); return 0; }
    BagItem a = *A, b = *B;   // swapped across: each takes the other's place
    a.slot = (uint8_t)tv;
    b.slot = (uint8_t)fv;
    *A = b;
    *B = a;
    refreshQuestItems();
    return 0;
}

int World::bankBagEquip(int storedIndex, int j) {
    CharacterProfile& p = profiles_[0];
    if (storedIndex < 0 || storedIndex >= p.bagCount || !p.bag[storedIndex].entry || !data_) return 1;
    if (j < 0 || j >= kBankBags) return 3;
    if (j >= p.bankBagsBought) return 3;   // a slot not bought yet
    const uint32_t entry = p.bag[storedIndex].entry;
    const ItemTemplate* t = data_->item(entry);
    const ItemStats* st = data_->itemStat(entry);
    if (!t || t->inventoryType != 18 || !st || !st->containerSlots) return 3;
    const uint32_t old = p.bankBag[j];
    if (old) {
        const int lo = kBankMain + j * kBagStride;
        for (int i = 0; i < p.bankCount; ++i) if (p.bank[(size_t)i].slot >= lo && p.bank[(size_t)i].slot < lo + kBagStride) return 5;
    }
    p.bankBag[j] = entry;
    if (old) { p.bag[storedIndex].entry = old; p.bag[storedIndex].count = 1; p.bag[storedIndex].durLost = 0; p.bag[storedIndex].flags = 0; p.bag[storedIndex].ench = ItemEnchants(); }
    else { for (int k = storedIndex; k + 1 < p.bagCount; ++k) p.bag[k] = p.bag[k + 1]; p.bag[--p.bagCount] = BagItem(); }
    refreshQuestItems();
    return 0;
}

int World::bankBagUnequip(int j) {
    CharacterProfile& p = profiles_[0];
    if (j < 0 || j >= kBankBags || !p.bankBag[j]) return 1;
    const int lo = kBankMain + j * kBagStride;
    for (int i = 0; i < p.bankCount; ++i) if (p.bank[(size_t)i].slot >= lo && p.bank[(size_t)i].slot < lo + kBagStride) return 5;
    const uint32_t e = p.bankBag[j];
    const int v = freeVSlotFor(e);
    if (v < 0 || p.bagCount >= kMaxBag) return 50;
    p.bankBag[j] = 0;
    BagItem& b = p.bag[p.bagCount];
    b = BagItem();
    b.entry = e; b.count = 1; b.slot = (uint8_t)v;
    ++p.bagCount;
    return 0;
}

int World::buyBankSlot(uint32_t* cost) {
    CharacterProfile& p = profiles_[0];
    if (!player_) return 2;
    if (p.bankBagsBought >= kBankBags) return 0;
    const auto it = data_ ? data_->bankPrices.find((uint32_t)p.bankBagsBought + 1) : decltype(data_->bankPrices.end()){};
    if (!data_ || it == data_->bankPrices.end()) return 4;   // BankBagSlotPrices.dbc is not in safelocs.txt: no price to charge
    if (cost) *cost = it->second;
    if (player_->money < it->second) return 1;
    player_->money -= it->second;
    p.money = player_->money;
    ++p.bankBagsBought;
    return 3;
}

}  // namespace offline
}  // namespace w3n
