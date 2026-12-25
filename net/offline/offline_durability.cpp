// offline_durability.cpp — WoWVita: item durability, ported from vMaNGOS Player.
//
//   - DurabilityLossAll (death: 10 % of each worn item's maximum, at least 1; a spirit healer: 25 %, the backpack too)
//   - DurabilityPointLossForEquipSlot (Unit::DealDamage: 0.5 % a hit taken and a hit done, a random equipment slot)
//   - broken items (0 durability) lose their stats until repaired (_ApplyItemMods)
//   - DurabilityRepair: lost points x DurabilityCosts[item level][class / subclass] x DurabilityQuality[(quality+1)*2],
//     the reputation discount, each item paid for separately (one that can't be afforded stays broken)
// The switch g_durability (offline_options.hpp) turns it all off.
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

uint32_t World::maxDurability(uint32_t entry) const {
    const ItemStats* is = data_ && entry ? data_->itemStat(entry) : nullptr;
    return is ? is->maxDurability : 0;
}

bool World::slotBrokenFor(const CharacterProfile& p, int slot) const {
    if (!g_durability || slot < 0 || slot >= 19) return false;
    const uint32_t m = maxDurability(p.equipment[(size_t)slot]);
    return m && p.durLost[(size_t)slot] >= m;
}

bool World::slotBroken(int slot) const { return slotBrokenFor(profiles_[0], slot); }

uint32_t World::slotDurability(int slot) const {
    const CharacterProfile& p = profiles_[0];
    const uint32_t m = maxDurability(p.equipment[(size_t)slot]);
    if (!g_durability) return m;
    return m > p.durLost[(size_t)slot] ? m - p.durLost[(size_t)slot] : 0;
}

uint32_t World::bagDurability(int index) const {
    const CharacterProfile& p = profiles_[0];
    const uint32_t m = maxDurability(p.bag[index].entry);
    if (!g_durability) return m;
    return m > p.bag[index].durLost ? m - p.bag[index].durLost : 0;
}

namespace {
// DurabilityPointsLoss on one item: true when it just broke (worn items' stats then come off)
bool losePoints(uint16_t& lost, uint32_t max, int points) {
    if (!max || points <= 0) return false;
    const uint32_t before = lost;
    lost = (uint16_t)std::min<uint32_t>(max, before + (uint32_t)points);
    return before < max && lost >= max;
}
}  // namespace

void World::durabilityPointLoss(int slot, int points) {
    if (!g_durability || slot < 0 || slot >= 19 || !player_) return;
    CharacterProfile& p = profiles_[0];
    const uint32_t m = maxDurability(p.equipment[(size_t)slot]);
    if (!m || p.durLost[(size_t)slot] >= m) return;
    const bool broke = losePoints(p.durLost[(size_t)slot], m, points);
    durabilityDirty_ = true;
    if (broke) recomputeGear();
}

void World::durabilityLossAll(double percent, bool inventory) {
    if (!g_durability || !player_) return;
    CharacterProfile& p = profiles_[0];
    bool broke = false;
    for (int s = 0; s < 19; ++s) {
        const uint32_t m = maxDurability(p.equipment[(size_t)s]);
        if (!m) continue;
        broke |= losePoints(p.durLost[(size_t)s], m, std::max(1, (int)(m * percent)));
    }
    if (inventory)
        for (int i = 0; i < p.bagCount; ++i) {   // (every bag, not just the first 20 items)
            const uint32_t m = maxDurability(p.bag[i].entry);
            if (m) losePoints(p.bag[i].durLost, m, std::max(1, (int)(m * percent)));
        }
    durabilityDirty_ = true;
    if (broke) recomputeGear();
}

void World::durabilityPointsLossAll(int points, bool inventory) {
    if (!g_durability || !player_ || points <= 0) return;
    CharacterProfile& p = profiles_[0];
    bool broke = false;
    for (int s = 0; s < 19; ++s) {
        const uint32_t m = maxDurability(p.equipment[(size_t)s]);
        if (m) broke |= losePoints(p.durLost[(size_t)s], m, points);
    }
    if (inventory)
        for (int i = 0; i < p.bagCount; ++i) {   // (every bag, not just the first 20 items)
            const uint32_t m = maxDurability(p.bag[i].entry);
            if (m) losePoints(p.bag[i].durLost, m, points);
        }
    durabilityDirty_ = true;
    if (broke) recomputeGear();
}

void World::durabilityLossSlot(int slot, double percent) {
    if (!g_durability || !player_ || slot < 0 || slot >= 19) return;
    const uint32_t m = maxDurability(profiles_[0].equipment[(size_t)slot]);
    if (m) durabilityPointLoss(slot, std::max(1, (int)(m * percent)));
}

void World::durabilityCombatRoll(Entity& src, Entity& dst) {
    if (!g_durability || &src == &dst) return;
    // roll_chance_f(0.5): DurabilityLossChance.Damage
    if (dst.self && rng_.below(1000) < 5) durabilityPointLoss((int)rng_.below(19), 1);
    if (src.self && rng_.below(1000) < 5) durabilityPointLoss((int)rng_.below(19), 1);
}

uint32_t World::repairCost(uint32_t entry, uint32_t lost) const {
    const ItemTemplate* t = data_ ? data_->item(entry) : nullptr;
    if (!t || !lost) return 0;
    auto dc = data_->durCosts.find(t->itemLevel);
    auto dq = data_->durQuality.find((t->quality + 1) * 2);
    if (dc == data_->durCosts.end() || dq == data_->durQuality.end()) return 0;   // (no tables: the converter's safelocs.txt)
    uint32_t id = 0;
    if (t->cls == 2) id = t->subclass;            // ItemSubClassToDurabilityMultiplierId
    else if (t->cls == 4) id = t->subclass + 21;
    if (id >= 29) return 0;
    return (uint32_t)(lost * dc->second[id] * (double)dq->second);
}

uint32_t World::repairItem(bool equipped, int index, float discount, bool pay) {
    if (!player_) return 0;
    CharacterProfile& p = profiles_[0];
    uint16_t* lost = nullptr;
    uint32_t entry = 0;
    if (equipped && index >= 0 && index < 19) { lost = &p.durLost[(size_t)index]; entry = p.equipment[(size_t)index]; }
    else if (!equipped && index >= 0 && index < p.bagCount) { lost = &p.bag[index].durLost; entry = p.bag[index].entry; }
    const uint32_t m = maxDurability(entry);
    if (!lost || !m || !*lost) return 0;
    uint32_t cost = 0;
    if (pay) {
        cost = (uint32_t)(repairCost(entry, *lost) * discount + 0.5f);
        if (!cost) cost = 1;
        if (player_->money < cost) return 0;   // (vMaNGOS: "You do not have enough money", the item stays as it is)
        player_->money -= cost;
        p.money = player_->money;
    }
    const bool wasBroken = *lost >= m;
    *lost = 0;
    durabilityDirty_ = true;
    if (equipped && wasBroken) recomputeGear();
    return cost;
}

uint32_t World::companionRepairCost(int slot, float discount) const {
    if (!g_durability || !player_ || slot < -1 || slot >= kMaxGroup) return 0;
    const float rate = g_realm.partyHardcore ? 0.50f : 0.25f;
    uint32_t total = 0;
    for (int i = 0; i < kMaxGroup; ++i) {
        if ((slot >= 0 && i != slot) || !bots_[i]) continue;
        const auto& p = profiles_[1 + i];
        for (int s = 0; s < 19; ++s) {
            const uint32_t maximum = maxDurability(p.equipment[s]);
            const uint32_t lost = std::min<uint32_t>(maximum, p.durLost[s]);
            if (!lost) continue;
            total += std::max<uint32_t>(1, (uint32_t)(repairCost(p.equipment[s], lost) * discount * rate + 0.5f));
        }
    }
    return total;
}

bool World::repairCompanions(int slot, float discount, uint32_t& cost) {
    cost = 0;
    if (!g_durability || !player_ || slot < -1 || slot >= kMaxGroup || (slot >= 0 && !bots_[slot])) return false;
    cost = companionRepairCost(slot, discount);
    if (player_->money < cost) return false;
    if (!cost) return true;
    player_->money -= cost;
    profiles_[0].money = player_->money;
    for (int i = 0; i < kMaxGroup; ++i) {
        if ((slot >= 0 && i != slot) || !bots_[i]) continue;
        auto& p = profiles_[1 + i];
        bool changed = false;
        for (int s = 0; s < 19; ++s) {
            if (!p.durLost[s] || !maxDurability(p.equipment[s])) continue;
            p.durLost[s] = 0;
            changed = true;
        }
        if (changed) {
            applyPassives(*bots_[i]);
            companionGearDirty[i] = true;
        }
    }
    durabilityDirty_ = true;
    return true;
}

uint32_t World::repairAll(float discount) {
    if (!player_) return 0;
    uint32_t total = 0;
    for (int s = 0; s < 19; ++s) total += repairItem(true, s, discount, true);
    for (int i = 0; i < profiles_[0].bagCount; ++i) total += repairItem(false, i, discount, true);
    return total;
}

}  // namespace offline
}  // namespace w3n
