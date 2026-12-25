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

static bool bankBagTakes(const WorldData* d, uint32_t bagEntry, uint32_t item) { return itemFitsBag(d, bagEntry, item); }

// a bag made for one kind of goods (vMaNGOS: BagFamily != 0): quiver, ammo pouch, soul / herb / enchanting bag
static bool specialBag(const WorldData* d, uint32_t bagEntry) {
    const ItemTemplate* b = d && bagEntry ? d->item(bagEntry) : nullptr;
    return b && (b->cls == 11 || (b->cls == 1 && b->subclass >= 1));
}

// vMaNGOS CanBankItem's free slot: a bag made for the item first, then the bank's own 24 slots, then the other bags
int World::freeBankVSlot(uint32_t entry) const {
    const CharacterProfile& p = profiles_[0];
    for (int pass = 0; pass < 2; ++pass) {
        if (pass == 1) for (int v = 0; v < kBankMain; ++v) if (indexAtBankVSlot(v) < 0) return v;
        for (int j = 0; j < kBankBags; ++j) {
            if (!p.bankBag[j] || specialBag(data_, p.bankBag[j]) != (pass == 0) || !bankBagTakes(data_, p.bankBag[j], entry)) continue;
            if (pass == 0 && !entry) continue;
            for (int s = 0; s < bankBagSlotsOf(j); ++s) { const int v = kBankMain + j * kBagStride + s; if (indexAtBankVSlot(v) < 0) return v; }
        }
    }
    return -1;
}

uint8_t World::slottedBagFlags(uint32_t entry) const {
    const ItemStats* is = data_ ? data_->itemStat(entry) : nullptr;
    return is && is->bonding == 2 ? kBagSoulbound : (uint8_t)0;   // (vMaNGOS _StoreItem: BIND_WHEN_EQUIPPED && IsBagPos)
}

namespace {
void dropAt(CharacterProfile& p, bool bank, int i) {   // out of the packed list; the others keep their slots
    if (bank) { for (int k = i; k + 1 < p.bankCount; ++k) p.bank[(size_t)k] = p.bank[(size_t)k + 1]; p.bank[(size_t)(--p.bankCount)] = BagItem(); }
    else { for (int k = i; k + 1 < p.bagCount; ++k) p.bag[k] = p.bag[k + 1]; p.bag[--p.bagCount] = BagItem(); }
}
}  // namespace

// the units of a stack join the other side's stacks that have room, in vMaNGOS' order (the main slots, the bags made for
// the item, the other bags); what is left takes one free slot there. Nothing moves when it does not all fit.
static int autoMove(World& w, CharacterProfile& p, const WorldData* d, bool fromBank, int fv) {
    const bool toBank = !fromBank;
    const int fi = fromBank ? w.indexAtBankVSlot(fv) : w.indexAtVSlot(fv);
    if (fi < 0) return 23;   // ITEM_NOT_FOUND
    BagItem& A = fromBank ? p.bank[(size_t)fi] : p.bag[fi];
    const ItemTemplate* t = d ? d->item(A.entry) : nullptr;
    const uint32_t maxStack = t ? std::max<uint32_t>(1, t->maxStack) : 1;
    std::vector<std::pair<int, int>> stacks;   // (order, index) of the other side's stacks with room
    if (maxStack > 1) {
        const int n = toBank ? p.bankCount : p.bagCount;
        for (int i = 0; i < n; ++i) {
            const BagItem& B = toBank ? p.bank[(size_t)i] : p.bag[i];
            if (B.entry != A.entry || B.count >= maxStack) continue;
            const int v = B.slot;
            int rank;
            if (toBank) rank = v < kBankMain ? 0 : specialBag(d, p.bankBag[(v - kBankMain) / kBagStride]) ? 1 : 2;
            else rank = v >= kKeyringV ? 0 : v < kBackpackSlots ? 1 : specialBag(d, p.wornBag[(v - kBackpackSlots) / kBagStride]) ? 2 : 3;
            stacks.push_back({rank * 1000 + v, i});
        }
        std::sort(stacks.begin(), stacks.end());
    }
    uint32_t room = 0;
    for (const auto& s : stacks) room += maxStack - (toBank ? p.bank[(size_t)s.second] : p.bag[s.second]).count;
    const bool rest = room < A.count;
    const int fs = rest ? (toBank ? w.freeBankVSlot(A.entry) : w.freeVSlotFor(A.entry)) : -1;
    if (rest && (fs < 0 || (toBank ? p.bankCount >= kMaxBank : p.bagCount >= kMaxBag))) return toBank ? 51 : 50;   // BANK_FULL / INVENTORY_FULL
    for (const auto& s : stacks) {
        if (!A.count) break;
        BagItem& B = toBank ? p.bank[(size_t)s.second] : p.bag[s.second];
        const uint32_t mv = std::min<uint32_t>(maxStack - B.count, A.count);
        B.crafted = (uint16_t)(craftedOf(B) + takeCrafted(A, (uint16_t)mv));   // (the provenance moves with the units)
        B.count = (uint16_t)(B.count + mv);
        A.count = (uint16_t)(A.count - mv);
    }
    if (rest) return w.moveAny(fromBank, fv, toBank, fs);
    dropAt(p, fromBank, fi);
    w.refreshQuestItems();
    return 0;
}

int World::autoBankItem(int bagV) {
    const int i = indexAtVSlot(bagV);
    if (i < 0) return 23;
    if (itemLoot_.used && itemLootIndex_ == i) return 49;   // ALREADY_LOOTED (vMaNGOS: HasTemporaryLoot)
    return autoMove(*this, profiles_[0], data_, false, bagV);
}

int World::autoStoreBankItem(int bankV) { return autoMove(*this, profiles_[0], data_, true, bankV); }

int World::splitAny(bool fromBank, int fv, bool toBank, int tv, int count) {
    CharacterProfile& p = profiles_[0];
    const int fi = fromBank ? indexAtBankVSlot(fv) : indexAtVSlot(fv);
    if (fi < 0) return 23;                                                          // ITEM_NOT_FOUND
    if (!(toBank ? bankSlotValid(tv) : bagSlotValid(tv))) return 3;                 // ITEM_DOESNT_GO_TO_SLOT
    if (!fromBank && itemLoot_.used && itemLootIndex_ == fi) return 27;              // COULDNT_SPLIT_ITEMS (its loot is open)
    BagItem& A = fromBank ? p.bank[(size_t)fi] : p.bag[fi];
    if (count <= 0 || count == (int)A.count) return 27;                              // COULDNT_SPLIT_ITEMS
    if (count > (int)A.count) return 26;                                             // TRIED_TO_SPLIT_MORE_THAN_COUNT
    const uint32_t holder = toBank ? (tv < kBankMain ? 0u : p.bankBag[(tv - kBankMain) / kBagStride]) : 0u;
    if (toBank ? !bankBagTakes(data_, holder, A.entry) : !fitsVSlot(tv, A.entry)) return 7;   // ONLY_AMMO_CAN_GO_HERE
    const int ti = toBank ? indexAtBankVSlot(tv) : indexAtVSlot(tv);
    if (ti >= 0) {   // onto a stack of the same item (_CanStoreItem_InSpecificSlot, then autostore the rest)
        BagItem& B = toBank ? p.bank[(size_t)ti] : p.bag[ti];
        const ItemTemplate* t = data_ ? data_->item(A.entry) : nullptr;
        const uint32_t maxStack = t ? std::max<uint32_t>(1, t->maxStack) : 1;
        if (&A == &B) return 27;
        if (B.entry != A.entry || B.count >= maxStack) return 19;   // ITEM_CANT_STACK
        const uint32_t fill = std::min<uint32_t>(maxStack - B.count, (uint32_t)count);
        uint32_t rest = (uint32_t)count - fill;
        // the remainder joins other stacks with room or a free slot on that side; all-or-nothing
        std::vector<int> others;
        uint32_t room = 0;
        if (rest) {
            const int n = toBank ? p.bankCount : p.bagCount;
            for (int i = 0; i < n; ++i) {
                const BagItem& o = toBank ? p.bank[(size_t)i] : p.bag[i];
                if (i == ti || o.entry != A.entry || o.count >= maxStack) continue;
                if (toBank ? !bankBagTakes(data_, o.slot < kBankMain ? 0u : p.bankBag[(o.slot - kBankMain) / kBagStride], A.entry)
                           : !fitsVSlot(o.slot, A.entry)) continue;
                others.push_back(i);
                room += maxStack - o.count;
            }
            const int fs = rest > room ? (toBank ? freeBankVSlot(A.entry) : freeVSlotFor(A.entry)) : -1;
            if (rest > room && (fs < 0 || (toBank ? p.bankCount >= kMaxBank : p.bagCount >= kMaxBag))) return 19;
            // apply: fill the target, then the others, then a new stack in the free slot
            B.crafted = (uint16_t)(craftedOf(B) + takeCrafted(A, (uint16_t)fill));
            B.count = (uint16_t)(B.count + fill);
            A.count = (uint16_t)(A.count - fill);
            for (int i : others) {
                if (!rest) break;
                BagItem& o = toBank ? p.bank[(size_t)i] : p.bag[i];
                const uint32_t mv = std::min<uint32_t>(maxStack - o.count, rest);
                o.crafted = (uint16_t)(craftedOf(o) + takeCrafted(A, (uint16_t)mv));
                o.count = (uint16_t)(o.count + mv);
                A.count = (uint16_t)(A.count - mv);
                rest -= mv;
            }
            if (rest) {
                BagItem nb = A;
                nb.count = (uint16_t)rest;
                nb.crafted = takeCrafted(A, (uint16_t)rest);
                nb.slot = (uint8_t)fs;
                A.count = (uint16_t)(A.count - rest);
                if (toBank) p.bank[(size_t)p.bankCount++] = nb;
                else p.bag[p.bagCount++] = nb;
            }
            refreshQuestItems();
            return 0;
        }
        B.crafted = (uint16_t)(craftedOf(B) + takeCrafted(A, (uint16_t)count));
        B.count = (uint16_t)(B.count + count);
        A.count = (uint16_t)(A.count - count);
        refreshQuestItems();
        return 0;
    }
    if (toBank ? p.bankCount >= kMaxBank : p.bagCount >= kMaxBag) return toBank ? 51 : 50;
    BagItem n = A;
    n.count = (uint16_t)count;
    n.crafted = takeCrafted(A, (uint16_t)count);   // (ordinary units leave first: provenance is never copied)
    n.slot = (uint8_t)tv;
    A.count = (uint16_t)(A.count - count);
    if (toBank) p.bank[(size_t)p.bankCount++] = n;
    else p.bag[p.bagCount++] = n;
    refreshQuestItems();
    return 0;
}

bool World::destroyBankItem(int bankV, int count) {
    CharacterProfile& p = profiles_[0];
    const int i = indexAtBankVSlot(bankV);
    if (i < 0) return false;
    BagItem& b = p.bank[(size_t)i];
    if (count > 0 && count < (int)b.count) { b.count = (uint16_t)(b.count - count); return true; }
    dropAt(p, true, i);
    return true;
}

int World::destroyBankBag(int j) {
    CharacterProfile& p = profiles_[0];
    if (j < 0 || j >= kBankBags || !p.bankBag[j]) return 23;
    const int lo = kBankMain + j * kBagStride;
    for (int i = 0; i < p.bankCount; ++i) if (p.bank[(size_t)i].slot >= lo && p.bank[(size_t)i].slot < lo + kBagStride) return 31;
    p.bankBag[j] = 0;
    return 0;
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
    auto holderOf = [&](bool bank, int v) -> uint32_t {   // the bag a slot is inside (0: the main slots / keyring)
        if (bank) return v < kBankMain ? 0u : p.bankBag[(v - kBankMain) / kBagStride];
        return v < kBackpackSlots || v >= kKeyringV ? 0u : p.wornBag[(v - kBackpackSlots) / kBagStride];
    };
    if (!bankBagTakes(data_, holderOf(toBank, tv), A->entry)) return 7;   // ONLY_AMMO_CAN_GO_HERE
    if (B && !bankBagTakes(data_, holderOf(fromBank, fv), B->entry)) return 7;
    if (!toBank && !fitsVSlot(tv, A->entry)) return 7;                    // (a key only into the keyring, nothing else into it)
    if (B && !fromBank && !fitsVSlot(fv, B->entry)) return 7;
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
        B->crafted = (uint16_t)(craftedOf(*B) + takeCrafted(*A, (uint16_t)mv));   // (the provenance moves with the units)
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
    if (j >= p.bankBagsBought) return 34;   // MUST_PURCHASE_THAT_BAG_SLOT
    const uint32_t entry = p.bag[storedIndex].entry;
    const ItemTemplate* t = data_->item(entry);
    const ItemStats* st = data_->itemStat(entry);
    if (!t || t->inventoryType != 18 || !st || !st->containerSlots) return 3;
    if (canEquip(entry)) return 3;   // CanBankItem/CanUseItem for the bag itself
    const uint32_t old = p.bankBag[j];
    std::vector<int> contents;   // swapping with contents, as bagEquip
    if (old) {
        const int lo = kBankMain + j * kBagStride;
        for (int i = 0; i < p.bankCount; ++i)
            if (p.bank[(size_t)i].slot >= lo && p.bank[(size_t)i].slot < lo + kBagStride) contents.push_back(i);
        std::sort(contents.begin(), contents.end(), [&](int a, int b) { return p.bank[(size_t)a].slot < p.bank[(size_t)b].slot; });
        if ((int)contents.size() > (int)std::min<uint32_t>(st->containerSlots, (uint32_t)kBagStride)) return 5;
        for (int i : contents) if (!itemFitsBag(data_, entry, p.bank[(size_t)i].entry)) return 5;
    }
    p.bankBag[j] = entry;
    if (old) {
        const int lo = kBankMain + j * kBagStride;
        for (size_t k = 0; k < contents.size(); ++k) p.bank[(size_t)contents[k]].slot = (uint8_t)(lo + (int)k);
        p.bag[storedIndex].entry = old; p.bag[storedIndex].count = 1; p.bag[storedIndex].durLost = 0;
        p.bag[storedIndex].flags = slottedBagFlags(old); p.bag[storedIndex].ench = ItemEnchants(); p.bag[storedIndex].crafted = 0;
        p.bag[storedIndex].spellCharges = INT16_MIN;
    }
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
    b.entry = e; b.count = 1; b.slot = (uint8_t)v; b.flags = slottedBagFlags(e);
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
