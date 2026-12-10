// batch F: the bank (24 slots; bank bags aren't kept - the backpack has none either). Items move whole between the
// backpack and the bank, as CMSG_AUTOBANK_ITEM / CMSG_AUTOSTORE_BANK_ITEM / a swap between the two do.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "offline_core.hpp"

namespace w3n {
namespace offline {

int World::bankFromBag(int bagIndex) {
    CharacterProfile& p = profiles_[0];
    if (bagIndex < 0 || bagIndex >= p.bagCount || !p.bag[bagIndex].entry) return -1;
    if (p.bankCount >= 24) return -1;
    if (itemLoot_.used && itemLootIndex_ == bagIndex) itemLoot_ = Entity();   // (its open loot goes)
    BagItem b = takeBagItem(bagIndex);
    b.slot = p.bankCount;
    p.bank[p.bankCount] = b;
    return p.bankCount++;
}

int World::bagFromBank(int bankIndex) {
    CharacterProfile& p = profiles_[0];
    if (bankIndex < 0 || bankIndex >= p.bankCount || !p.bank[(size_t)bankIndex].entry) return -1;
    BagItem b = p.bank[(size_t)bankIndex];
    const int fv = freeVSlotFor(b.entry);
    if (fv < 0 || p.bagCount >= kMaxBag) return -1;
    for (int i = bankIndex; i + 1 < p.bankCount; ++i) { p.bank[(size_t)i] = p.bank[(size_t)i + 1]; p.bank[(size_t)i].slot = (uint8_t)i; }
    p.bank[--p.bankCount] = BagItem();
    b.slot = (uint8_t)fv;
    p.bag[p.bagCount] = b;
    refreshQuestItems();
    return p.bagCount++;
}

}  // namespace offline
}  // namespace w3n
