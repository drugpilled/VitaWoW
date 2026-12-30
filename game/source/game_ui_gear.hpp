#pragma once
// Client-side gear comparison for the companion Gear screen and the loot window. An estimate only: the server decides what a
// companion can wear and what AutoGear accepts.
#include "game.hpp"

namespace gearcalc {

inline float score(const w3n::ItemInfo* i) {
    if (!i) return 0.0f;
    float s = (float)i->armor * 0.1f;
    for (int k = 0; k < 10; ++k) if (i->statValue[k] > 0) s += (float)i->statValue[k];
    if (i->delayMs) s += (i->dmgMin + i->dmgMax) * 0.5f / ((float)i->delayMs / 1000.0f) * 2.0f;
    return s;
}

// the equipment slots an inventory type can go to (bit mask over 0..18)
inline uint32_t slotMask(uint32_t t) {
    switch (t) {
        case 1: return 1u << 0;
        case 2: return 1u << 1;
        case 3: return 1u << 2;
        case 4: return 1u << 3;
        case 5: case 20: return 1u << 4;
        case 6: return 1u << 5;
        case 7: return 1u << 6;
        case 8: return 1u << 7;
        case 9: return 1u << 8;
        case 10: return 1u << 9;
        case 11: return (1u << 10) | (1u << 11);
        case 12: return (1u << 12) | (1u << 13);
        case 13: return (1u << 15) | (1u << 16);
        case 14: case 22: case 23: return 1u << 16;
        case 15: case 25: case 26: case 28: return 1u << 17;
        case 16: return 1u << 14;
        case 17: case 21: return 1u << 15;
        case 19: return 1u << 18;
        default: return 0;
    }
}

// 0: it can be tried, 1: the companion's class cannot wear it, 2: its level is too low
inline int suitable(const w3n::ItemInfo& i, uint8_t cls, uint16_t level) {
    if (!i.equippable()) return 1;
    if (i.requiredLevel > level) return 2;
    if (i.cls == 4 && i.subclass >= 1 && i.subclass <= 4 && i.inventoryType != 16) {
        int best = 1;
        switch (cls) {
            case 5: case 8: case 9: best = 1; break;
            case 4: case 11: best = 2; break;
            case 3: case 7: best = level < 40 ? 2 : 3; break;
            default: best = level < 40 ? 3 : 4; break;
        }
        if (cls == 4 || cls == 11 || cls == 5 || cls == 8 || cls == 9) { if ((int)i.subclass > best) return 1; }
        else if ((int)i.subclass > best) return 1;
    }
    if (i.cls == 4 && i.subclass == 6 && !(cls == 1 || cls == 2 || cls == 7)) return 1;
    if (i.inventoryType == 28) {   // libram / idol / totem: only its own class
        const uint8_t want = i.subclass == 7 ? 2 : i.subclass == 8 ? 11 : i.subclass == 9 ? 7 : 0;
        if (!want || cls != want) return 1;
    }
    return 0;
}

// The change in percent that the item makes in the slot it would take (the weakest of its slots); 'slotOut' is that slot.
inline int improvement(w3n::GameSession& g, const w3n::CompanionGearView& v, uint32_t entry, int* slotOut = nullptr) {
    const w3n::ItemInfo* it = g.itemInfo(entry);
    if (slotOut) *slotOut = -1;
    if (!it || suitable(*it, v.cls, v.level)) return -1000;
    const uint32_t mask = slotMask(it->inventoryType);
    int pick = -1;
    float oldS = 1e9f;
    for (int s = 0; s < 19; ++s) {
        if (!(mask & (1u << s)) || (v.lockedSlots & (1u << s))) continue;
        const float o = score(v.equipment[(size_t)s] ? g.itemInfo(v.equipment[(size_t)s]) : nullptr);
        if (o < oldS) { oldS = o; pick = s; }
    }
    if (pick < 0) return -1000;
    if (slotOut) *slotOut = pick;
    const float ns = score(it);
    if (oldS <= 0.0f) return ns > 0.0f ? 100 : 0;
    return (int)((ns - oldS) * 100.0f / oldS + (ns >= oldS ? 0.5f : -0.5f));
}

}  // namespace gearcalc
