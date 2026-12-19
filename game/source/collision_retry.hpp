#pragma once
#include <cstdint>

namespace terrain_guard {
// Per pack and tile entry: retry transient IO/OOM at bounded frequency;
// malformed bytes stay quarantined until the pack is reopened.
struct Retry {
    uint32_t next = 0;
    uint8_t failures = 0;
    bool quarantined = false;
    bool allowed(uint32_t now) const {
        return !quarantined && (!failures || uint32_t(now-next) < 0x80000000u);
    }
    void fail(uint32_t now, bool malformed) {
        if (malformed) { quarantined = true; return; }
        if (failures < 6) ++failures;
        next = now + (250u << (failures-1)); // 250, 500, 1000, 2000, 4000, 8000 ms
    }
};
} // namespace terrain_guard
