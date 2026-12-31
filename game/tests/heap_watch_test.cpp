// #358: the free-heap figure must not walk the heap every frame, and must still notice a heap running dry.
#include "heap_watch.hpp"
#include <cassert>
#include <cstdio>

int main() {
    constexpr uint32_t MB = 1u << 20, total = 280 * MB;
    HeapWatch watch;
    uintptr_t end = 0x81000000u + 180 * MB;
    uint32_t arena = 180 * MB, used = 150 * MB, walks = 0;
    auto brk = [&] { return end; };
    auto walk = [&](uint32_t& a, uint32_t& u) { a = arena; u = used; ++walks; };

    // ten minutes at 60 frames a second with plenty never handed out: one walk, at the start
    for (uint32_t i = 0; i < 36000; ++i) assert(watch.freeNow(total, i * 16, brk, walk) >= 100 * MB);
    assert(walks == 1);
    // the heap grows: seen at once, without a walk
    end += 60 * MB; arena += 60 * MB; used += 60 * MB;
    assert(watch.freeNow(total, 600000, brk, walk) == 40 * MB && walks == 1);
    // nearly all handed out: walked, at most once a second, and what was freed inside the heap counts
    end += 38 * MB; arena += 38 * MB; used += 38 * MB;
    assert(watch.freeNow(total, 700000, brk, walk) == total - used && walks == 2);
    used += 30 * MB;
    for (uint32_t ms = 700016; ms < 701000; ms += 16) watch.freeNow(total, ms, brk, walk);
    assert(walks == 2);
    assert(watch.freeNow(total, 701000, brk, walk) == 2 * MB && walks == 3);
    used = 100 * MB;
    assert(watch.freeNow(total, 702000, brk, walk) == 180 * MB && walks == 4);
    // used up entirely
    used = total + MB;
    end += 2 * MB; arena += 2 * MB;
    assert(watch.freeNow(total, 703000, brk, walk) == 0);
    // short of untouched heap but with plenty free inside it: walked every five seconds, not every second
    used = 180 * MB;
    assert(watch.freeNow(total, 710000, brk, walk) == 100 * MB);
    const uint32_t settled = walks;
    for (uint32_t ms = 710016; ms < 715000; ms += 16) watch.freeNow(total, ms, brk, walk);
    assert(walks == settled);
    watch.freeNow(total, 715000, brk, walk);
    assert(walks == settled + 1);
    // the heap's end moving brings the next walk back to a second
    end += 8 * MB; arena += 8 * MB;
    watch.freeNow(total, 716000, brk, walk);
    assert(walks == settled + 2);
    std::puts("heap watch: one walk in ten minutes, growth and a full heap noticed");
}
