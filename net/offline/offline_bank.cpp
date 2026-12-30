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

// Tier0 G03 (S3-B09): the bank gets the repair normalizeBags gives the bags - an item in
// a slot that does not exist (no such bank bag, past its size) or sharing one moves to
// the first free real slot (the bank's own 24 first, then its bags, honouring bag
// families); with nowhere real to go it stays at 255, kept in the save but invisible,
// rather than overwriting another item's slot on the wire.
void World::normalizeBank() {
    CharacterProfile& p = profiles_[0];
    for (int i = p.bankCount - 1; i >= 0; --i)
        if (!p.bank[(size_t)i].entry || !p.bank[(size_t)i].count) {
            for (int k = i; k + 1 < p.bankCount; ++k) p.bank[(size_t)k] = p.bank[(size_t)k + 1];
            p.bank[(size_t)(--p.bankCount)] = BagItem();
        }
    std::vector<int> loose;
    for (int i = 0; i < p.bankCount; ++i) {
        bool bad = !bankSlotValid(p.bank[(size_t)i].slot);
        for (int k = 0; k < i && !bad; ++k) bad = p.bank[(size_t)k].slot == p.bank[(size_t)i].slot;
        if (bad) loose.push_back(i);
    }
    for (int i : loose) p.bank[(size_t)i].slot = 255;
    for (int i : loose) {
        int home = -1;
        for (int v = 0; v < kBankMain && home < 0; ++v) if (indexAtBankVSlot(v) < 0) home = v;
        for (int j = 0; j < kBankBags && home < 0; ++j) {
            if (!itemFitsBag(data_, p.bankBag[j], p.bank[(size_t)i].entry)) continue;
            for (int s = 0; s < bankBagSlotsOf(j) && home < 0; ++s) {
                const int v = kBankMain + j * kBagStride + s;
                if (indexAtBankVSlot(v) < 0) home = v;
            }
        }
        p.bank[(size_t)i].slot = (uint8_t)(home < 0 ? 255 : home);
    }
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


// ---------------------------------------------------------------- remainders 23 (I6)
// The drag and autostore routes that used to snap back: Player::SwapItem between any two
// places (worn <-> bank, bank -> equipment, bag slot <-> bag slot, ...),
// HandleAutoStoreBagItemOpcode honouring its destination-bag byte, and AUTOBANK /
// AUTOSTORE_BANK from worn and bag-slot places. A place is 0 equipment slot, 1 worn bag,
// 2 stored virtual slot, 3 bank virtual slot, 4 bank bag. Every route is all-or-nothing:
// the profile is snapshotted and restored when a check refuses midway.
namespace {
// InventoryType -> the first equipment slot (-1: not worn), as equipFromBag's table
int equipSlotForPlace(uint32_t invType) {
    switch (invType) {
        case 1: return 0;  case 2: return 1;  case 3: return 2;  case 4: return 3;  case 5: case 20: return 4;
        case 6: return 5;  case 7: return 6;  case 8: return 7;  case 9: return 8;  case 10: return 9;
        case 11: return 10; case 12: return 12; case 16: return 14; case 19: return 18;
        case 13: case 17: case 21: return 15;
        case 14: case 22: case 23: return 16;
        case 15: case 25: case 26: case 28: return 17;   // ranged / thrown / wand / relic (libram, idol, totem)
        default: return -1;
    }
}
bool bagSlotKind(int k) { return k == 1 || k == 4; }
}  // namespace

// op 0: swap fk/fn with tk/tn; op 1: autostore fk/fn into dstBag tn; op 2: automove fk/fn (tn: to bank)
int World::placeRoute(int op, int fk, int fn, int tk, int tn) {
    CharacterProfile& p = profiles_[0];
    if (!player_ || !data_) return 23;
    auto entryAt = [&](int k, int n) -> uint32_t {
        switch (k) {
            case 0: return n >= 0 && n < 19 ? p.equipment[(size_t)n] : 0;
            case 1: return n >= 0 && n < 4 ? p.wornBag[n] : 0;
            case 2: { const int i = indexAtVSlot(n); return i >= 0 ? p.bag[i].entry : 0; }
            case 3: { const int i = indexAtBankVSlot(n); return i >= 0 ? p.bank[(size_t)i].entry : 0; }
            case 4: return n >= 0 && n < kBankBags ? p.bankBag[n] : 0;
            default: return 0;
        }
    };
    auto contentsIdx = [&](int k, int n) {   // indices into bag[] (worn) or bank[] (bank bag)
        std::vector<int> out;
        if (k == 1) {
            const int lo = kBackpackSlots + n * kBagStride;
            for (int i = 0; i < p.bagCount; ++i)
                if (p.bag[i].slot >= lo && p.bag[i].slot < lo + kBagStride) out.push_back(i);
        } else if (k == 4) {
            const int lo = kBankMain + n * kBagStride;
            for (int i = 0; i < p.bankCount; ++i)
                if (p.bank[(size_t)i].slot >= lo && p.bank[(size_t)i].slot < lo + kBagStride) out.push_back(i);
        }
        return out;
    };
    auto take = [&](int k, int n) {   // the item out of its place (contents of a bag stay in their slot range)
        BagItem b;
        switch (k) {
            case 0:
                b.entry = p.equipment[(size_t)n]; b.count = p.equipCount[(size_t)n];
                b.durLost = p.durLost[(size_t)n]; b.ench = p.equipEnch[(size_t)n];
                b.spellCharges = p.equipCharges[(size_t)n];
                if (p.equipBound & (1u << n)) b.flags |= kBagSoulbound;
                if (p.equipCrafted & (1u << n)) b.crafted = b.count;
                p.equipment[(size_t)n] = 0; p.equipCount[(size_t)n] = 1; p.durLost[(size_t)n] = 0;
                p.equipEnch[(size_t)n] = ItemEnchants(); p.equipCharges[(size_t)n] = INT16_MIN;
                p.equipBound &= ~(1u << n); p.equipCrafted &= ~(1u << n);
                break;
            case 1: b.entry = p.wornBag[n]; b.count = 1; b.flags = slottedBagFlags(b.entry); p.wornBag[n] = 0; break;
            case 2: { const int i = indexAtVSlot(n); if (i >= 0) { if (itemLoot_.used && itemLootIndex_ >= i) itemLoot_ = Entity(); b = takeBagItem(i); } break; }
            case 3: {
                const int i = indexAtBankVSlot(n);
                if (i >= 0) { b = p.bank[(size_t)i]; dropAt(p, true, i); }
                break;
            }
            case 4: b.entry = p.bankBag[n]; b.count = 1; b.flags = slottedBagFlags(b.entry); p.bankBag[n] = 0; break;
            default: break;
        }
        return b;
    };
    // put into an empty place; an InventoryResult when it does not go there
    auto put = [&](int k, int n, const BagItem& b) -> int {
        const ItemTemplate* t = data_->item(b.entry);
        if (!t) return 23;
        switch (k) {
            case 0: {
                const bool fits = equipSlotForPlace(t->inventoryType) == n ||
                    (n == 11 && t->inventoryType == 11) || (n == 13 && t->inventoryType == 12) ||
                    (n == 16 && t->inventoryType == 13 && knows(*player_, 674));
                if (!fits) return 20;   // ITEM_CANT_BE_EQUIPPED
                if (const uint8_t why = canEquip(b.entry))
                    return why == 1 ? 1 : why == 2 ? 10 : why == 3 ? 8 : why == 5 ? 64 : 2;
                if (const uint8_t why = equipStateBlock(b.entry)) return why;   // 37 stunned / 60 in combat
                const ItemStats* is = data_->itemStat(b.entry);
                p.equipment[(size_t)n] = b.entry; p.equipCount[(size_t)n] = b.count;
                p.durLost[(size_t)n] = b.durLost; p.equipEnch[(size_t)n] = b.ench;
                p.equipCharges[(size_t)n] = b.spellCharges;
                p.equipBound &= ~(1u << n); p.equipCrafted &= ~(1u << n);
                if ((b.flags & kBagSoulbound) || (is && (is->bonding == 1 || is->bonding == 2 || is->bonding == 4)))
                    p.equipBound |= (1u << n);
                if (craftedOf(b) > 0) p.equipCrafted |= (1u << n);
                return 0;
            }
            case 1: case 4: {
                const ItemStats* st = data_->itemStat(b.entry);
                if (t->inventoryType != 18 || !st || !st->containerSlots) return 30;   // NOT_A_BAG
                if (k == 4 && n >= p.bankBagsBought) return 34;   // MUST_PURCHASE_THAT_BAG_SLOT
                if (canEquip(b.entry)) return 3;   // the bag itself must be usable (as bagEquip)
                if (k == 1 && t->cls == 11)
                    for (int j = 0; j < 4; ++j) {
                        if (j == n || !p.wornBag[j]) continue;
                        const ItemTemplate* o = data_->item(p.wornBag[j]);
                        if (o && o->cls == 11) return o->subclass == 3 ? 42 : 33;   // one quiver/ammo pouch
                    }
                // contents already in this slot range (a swap) must fit the incoming bag
                const std::vector<int> contents = contentsIdx(k, n);
                if ((int)contents.size() > (int)std::min<uint32_t>(st->containerSlots, (uint32_t)kBagStride)) return 5;
                for (int i : contents) {
                    const uint32_t e = k == 1 ? p.bag[i].entry : p.bank[(size_t)i].entry;
                    if (!itemFitsBag(data_, b.entry, e)) return 5;   // NONEMPTY_BAG_OVER_OTHER_BAG
                }
                if (k == 1) p.wornBag[n] = b.entry; else p.bankBag[n] = b.entry;
                const int lo = k == 1 ? kBackpackSlots + n * kBagStride : kBankMain + n * kBagStride;
                for (size_t i = 0; i < contents.size(); ++i)   // compact, as bagEquip does
                    (k == 1 ? p.bag[contents[i]] : p.bank[(size_t)contents[i]]).slot = (uint8_t)(lo + (int)i);
                return 0;
            }
            case 2: {
                if (!bagSlotValid(n)) return 3;
                if (!fitsVSlot(n, b.entry)) return 7;   // ONLY_AMMO_CAN_GO_HERE
                if (p.bagCount >= kMaxBag) return 50;
                BagItem nb = b; nb.slot = (uint8_t)n;
                p.bag[p.bagCount++] = nb;
                return 0;
            }
            case 3: {
                if (!bankSlotValid(n)) return 3;
                const uint32_t holder = n < kBankMain ? 0u : p.bankBag[(n - kBankMain) / kBagStride];
                if (!itemFitsBag(data_, holder, b.entry)) return 7;
                if (p.bankCount >= kMaxBank) return 51;
                BagItem nb = b; nb.slot = (uint8_t)n;
                p.bank[(size_t)p.bankCount++] = nb;
                return 0;
            }
            default: return 3;
        }
    };
    // autostore into a scope: dstBag 0 anywhere in the bags, 255 backpack+keyring,
    // 19..22 that worn bag, 63..68 that bank bag; stacks in scope merge first
    auto storeScoped = [&](BagItem b, int dstBag) -> int {
        const bool toBankBag = dstBag >= 63 && dstBag <= 68;
        auto inScope = [&](int v) {
            if (toBankBag) { const int lo = kBankMain + (dstBag - 63) * kBagStride; return v >= lo && v < lo + kBagStride; }
            if (dstBag == 0) return true;
            if (dstBag == 255) return v < kBackpackSlots || v >= kKeyringV;
            const int lo = kBackpackSlots + (dstBag - 19) * kBagStride;
            return v >= lo && v < lo + kBagStride;
        };
        const ItemTemplate* t = data_->item(b.entry);
        const uint32_t maxStack = t ? std::max<uint32_t>(1, t->maxStack) : 1;
        auto sameStack = [&](const BagItem& o) {
            return o.entry == b.entry && o.count < maxStack && o.durLost == b.durLost &&
                   o.spellCharges == b.spellCharges && o.ench.perm == b.ench.perm &&
                   o.ench.temp == b.ench.temp && o.ench.prop == b.ench.prop;
        };
        uint32_t room = 0;
        const int n = toBankBag ? p.bankCount : p.bagCount;
        if (maxStack > 1)
            for (int i = 0; i < n; ++i) {
                const BagItem& o = toBankBag ? p.bank[(size_t)i] : p.bag[i];
                if (inScope(o.slot) && sameStack(o) &&
                    (toBankBag || fitsVSlot(o.slot, b.entry))) room += maxStack - o.count;
            }
        int freeSlot = -1;
        if (room < b.count) {
            if (dstBag == 0) freeSlot = freeVSlotFor(b.entry);
            else if (toBankBag) {
                const int lo = kBankMain + (dstBag - 63) * kBagStride;
                if (itemFitsBag(data_, p.bankBag[dstBag - 63], b.entry))
                    for (int s = 0; s < bankBagSlotsOf(dstBag - 63) && freeSlot < 0; ++s)
                        if (indexAtBankVSlot(lo + s) < 0) freeSlot = lo + s;
            } else if (dstBag == 255) {
                const ItemTemplate* bt = data_->item(b.entry);
                if (bt && itemBagFamily(data_, b.entry) == kBagFamilyKeys)
                    for (int v = kKeyringV; v < kKeyringV + keyringSize() && freeSlot < 0; ++v)
                        if (indexAtVSlot(v) < 0) freeSlot = v;
                for (int v = 0; v < kBackpackSlots && freeSlot < 0; ++v)
                    if (indexAtVSlot(v) < 0 && fitsVSlot(v, b.entry)) freeSlot = v;
            } else {
                const int lo = kBackpackSlots + (dstBag - 19) * kBagStride;
                for (int s = 0; s < bagSlotsOf(dstBag - 19) && freeSlot < 0; ++s)
                    if (indexAtVSlot(lo + s) < 0 && fitsVSlot(lo + s, b.entry)) freeSlot = lo + s;
            }
            if (freeSlot < 0 || (toBankBag ? p.bankCount >= kMaxBank : p.bagCount >= kMaxBag))
                return toBankBag ? 51 : 50;   // BANK_FULL / INVENTORY_FULL
        }
        if (maxStack > 1)
            for (int i = 0; i < n && b.count; ++i) {
                BagItem& o = toBankBag ? p.bank[(size_t)i] : p.bag[i];
                if (!inScope(o.slot) || !sameStack(o) || (!toBankBag && !fitsVSlot(o.slot, b.entry))) continue;
                const uint32_t mv = std::min<uint32_t>(maxStack - o.count, b.count);
                o.crafted = (uint16_t)(craftedOf(o) + takeCrafted(b, (uint16_t)mv));
                o.count = (uint16_t)(o.count + mv);
                b.count = (uint16_t)(b.count - mv);
            }
        if (b.count) {
            b.slot = (uint8_t)freeSlot;
            if (toBankBag) p.bank[(size_t)p.bankCount++] = b;
            else p.bag[p.bagCount++] = b;
        }
        return 0;
    };
    auto bankScoped = [&](BagItem b) -> int {   // CanBankItem anywhere: stacks first, then a free slot
        const ItemTemplate* t = data_->item(b.entry);
        const uint32_t maxStack = t ? std::max<uint32_t>(1, t->maxStack) : 1;
        uint32_t room = 0;
        if (maxStack > 1)
            for (int i = 0; i < p.bankCount; ++i) {
                const BagItem& o = p.bank[(size_t)i];
                if (o.entry == b.entry && o.count < maxStack && o.durLost == b.durLost &&
                    o.spellCharges == b.spellCharges && o.ench.perm == b.ench.perm &&
                    o.ench.temp == b.ench.temp && o.ench.prop == b.ench.prop) room += maxStack - o.count;
            }
        const int fs = room < b.count ? freeBankVSlot(b.entry) : -1;
        if (room < b.count && (fs < 0 || p.bankCount >= kMaxBank)) return 51;
        if (maxStack > 1)
            for (int i = 0; i < p.bankCount && b.count; ++i) {
                BagItem& o = p.bank[(size_t)i];
                if (o.entry != b.entry || o.count >= maxStack || o.durLost != b.durLost ||
                    o.spellCharges != b.spellCharges || o.ench.perm != b.ench.perm ||
                    o.ench.temp != b.ench.temp || o.ench.prop != b.ench.prop) continue;
                const uint32_t mv = std::min<uint32_t>(maxStack - o.count, b.count);
                o.crafted = (uint16_t)(craftedOf(o) + takeCrafted(b, (uint16_t)mv));
                o.count = (uint16_t)(o.count + mv);
                b.count = (uint16_t)(b.count - mv);
            }
        if (b.count) { b.slot = (uint8_t)fs; p.bank[(size_t)p.bankCount++] = b; }
        return 0;
    };

    const uint32_t srcEntry = entryAt(fk, fn);
    if (!srcEntry) return 23;   // ITEM_NOT_FOUND
    if (fk == 2 && itemLoot_.used && itemLootIndex_ == indexAtVSlot(fn)) return 49;   // ALREADY_LOOTED
    if (op == 1 && !(tn == 0 || tn == 255 || (tn >= 19 && tn <= 22) || (tn >= 63 && tn <= 68))) return 3;
    if (op == 1 && tn >= 19 && tn <= 22 && !p.wornBag[tn - 19]) return 3;
    if (op == 1 && tn >= 63 && tn <= 68 && !p.bankBag[tn - 63]) return 3;
    // a bag with contents only moves to another bag slot (CanUnequipItem swap=false otherwise)
    const bool srcContents = bagSlotKind(fk) && !contentsIdx(fk, fn).empty();
    if (srcContents && !(op == 0 && bagSlotKind(tk))) return 31;   // CAN_ONLY_DO_WITH_EMPTY_BAGS
    if (fk == 0) if (const uint8_t why = equipStateBlock(srcEntry)) return why;

    const CharacterProfile saved = p;
    const Entity savedLoot = itemLoot_;
    auto fail = [&](int rc) { p = saved; itemLoot_ = savedLoot; return rc; };

    int rc = 0;
    if (op == 0) {   // swap
        if (fk == tk && fn == tn) return 0;
        const bool dstContents = bagSlotKind(tk) && !contentsIdx(tk, tn).empty();
        if (dstContents && !bagSlotKind(fk)) return 31;
        // bag slot <-> bag slot: the contents travel with their bag, so each side's
        // contents must fit the other bag (size and family) before anything moves
        std::vector<BagItem> srcHeld, dstHeld;
        if (bagSlotKind(fk) && bagSlotKind(tk)) {
            auto heldOf = [&](int k, int n) {
                std::vector<BagItem> out;
                for (int i : contentsIdx(k, n)) out.push_back(k == 1 ? p.bag[i] : p.bank[(size_t)i]);
                std::sort(out.begin(), out.end(), [](const BagItem& a, const BagItem& b) { return a.slot < b.slot; });
                return out;
            };
            srcHeld = heldOf(fk, fn);
            dstHeld = heldOf(tk, tn);
            auto fitsHeld = [&](const std::vector<BagItem>& held, uint32_t bagEntry) {
                const ItemStats* st = data_->itemStat(bagEntry);
                if (!st || held.size() > std::min<uint32_t>(st->containerSlots, (uint32_t)kBagStride)) return false;
                for (const BagItem& h : held) if (!itemFitsBag(data_, bagEntry, h.entry)) return false;
                return true;
            };
            if (!fitsHeld(srcHeld, entryAt(tk, tn)) || !fitsHeld(dstHeld, srcEntry)) return 5;
        }
        const uint32_t dstEntry = entryAt(tk, tn);
        BagItem dstItem;
        if (dstEntry) dstItem = take(tk, tn);
        BagItem srcItem = take(fk, fn);
        if (bagSlotKind(fk) && bagSlotKind(tk)) {
            // clear both contents ranges; they are re-placed under their own bag below
            auto clearRange = [&](int k, int n) {
                if (k == 1 && itemLoot_.used) itemLoot_ = Entity();   // bag indices shift under it
                std::vector<int> idx = contentsIdx(k, n);
                std::sort(idx.begin(), idx.end(), std::greater<int>());
                for (int i : idx) dropAt(p, k == 4, i);
            };
            clearRange(fk, fn);
            clearRange(tk, tn);
        }
        rc = put(tk, tn, srcItem);
        if (!rc && dstEntry) rc = put(fk, fn, dstItem);
        if (!rc && bagSlotKind(fk) && bagSlotKind(tk)) {
            auto placeHeld = [&](int k, int n, std::vector<BagItem>& held) {
                const int lo = k == 1 ? kBackpackSlots + n * kBagStride : kBankMain + n * kBagStride;
                for (size_t i = 0; i < held.size(); ++i) {
                    held[i].slot = (uint8_t)(lo + (int)i);
                    if (k == 1) p.bag[p.bagCount++] = held[i];
                    else p.bank[(size_t)p.bankCount++] = held[i];
                }
            };
            placeHeld(tk, tn, srcHeld);   // the source bag's contents under it at the destination
            placeHeld(fk, fn, dstHeld);
        }
    } else if (op == 1) {   // autostore into dstBag tn
        BagItem srcItem = take(fk, fn);
        rc = storeScoped(srcItem, tn);
    } else {   // automove: tn != 0 into the bank, else into the bags
        BagItem srcItem = take(fk, fn);
        rc = tn ? bankScoped(srcItem) : storeScoped(srcItem, 0);
    }
    if (rc) return fail(rc);
    // AutoUnequipOffhandIfNeed: a two-hander in the main hand sends the off hand to the bags
    if (const ItemTemplate* main = data_->item(p.equipment[15]);
        main && main->inventoryType == 17 && p.equipment[16]) {
        if (unequipToBag(16) != 0) return fail(50);
    }
    recomputeGear();
    refreshQuestItems();
    return 0;
}

int World::swapPlaces(int fk, int fn, int tk, int tn) { return placeRoute(0, fk, fn, tk, tn); }
int World::autoStoreBagItem(int fk, int fn, int dstBag) { return placeRoute(1, fk, fn, 0, dstBag); }
int World::autoMovePlace(int fk, int fn, bool toBank) { return placeRoute(2, fk, fn, 0, toBank ? 1 : 0); }

// CMSG_AUTOEQUIP_ITEM from a place equipFromBag does not read (the bank, a bank bag):
// the destination slot is chosen as equipFromBag chooses it, then it is a swap, so the
// worn item it replaces lands where the new one came from
int World::autoEquipPlace(int fk, int fn) {
    CharacterProfile& p = profiles_[0];
    uint32_t entry = 0;
    if (fk == 3) { const int i = indexAtBankVSlot(fn); if (i >= 0) entry = p.bank[(size_t)i].entry; }
    else if (fk == 4 && fn >= 0 && fn < kBankBags) entry = p.bankBag[fn];
    else if (fk == 1 && fn >= 0 && fn < 4) entry = p.wornBag[fn];
    const ItemTemplate* t = entry && data_ ? data_->item(entry) : nullptr;
    if (!t) return 23;
    if (t->inventoryType == 18) {   // a bag: the first free worn slot, else the first (as bagEquip)
        int slot = 0;
        for (int j = 0; j < 4; ++j) if (!p.wornBag[j]) { slot = j; break; }
        return swapPlaces(fk, fn, 1, slot);
    }
    int slot = equipSlotForPlace(t->inventoryType);
    if (slot < 0) return 20;
    if (t->inventoryType == 13 && slot == 15 && p.equipment[15] && !p.equipment[16] && player_ && knows(*player_, 674)) {
        const ItemTemplate* cur = data_->item(p.equipment[15]);
        if (cur && cur->inventoryType != 17) slot = 16;
    }
    if (t->inventoryType == 22) slot = 16;
    if (slot == 10 && p.equipment[10] && !p.equipment[11]) slot = 11;
    if (slot == 12 && p.equipment[12] && !p.equipment[13]) slot = 13;
    return swapPlaces(fk, fn, 0, slot);
}

}  // namespace offline
}  // namespace w3n
