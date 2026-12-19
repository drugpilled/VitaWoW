#include "dirty_view_range.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>

struct View {
    uintptr_t len;
    unsigned dirtyLo = ~0u, dirtyHi = 0;
    int maxCount = 9;
};

static void dirty(View& v, uintptr_t start, uintptr_t a, uintptr_t e) {
    const uintptr_t lo = std::max(a, start), hi = std::min(e, start + v.len);
    if (lo >= hi) return;
    v.dirtyLo = std::min(v.dirtyLo, (unsigned)(lo - start));
    v.dirtyHi = std::max(v.dirtyHi, (unsigned)(hi - start));
    v.maxCount = -1;
}

int main() {
    std::map<uintptr_t, View> baseline;
    for (unsigned i = 0; i < 128; ++i)
        baseline.emplace(0x1000 + i * 16, View{(i % 11 + 1) * 9u});
    unsigned cases = 0, skipped = 0;
    for (uintptr_t a = 0x0fe0; a < 0x1870; a += 13) {
        for (uintptr_t size : {uintptr_t(1), uintptr_t(16), uintptr_t(64), uintptr_t(200)}) {
            auto expected = baseline, actual = baseline;
            for (auto& kv : expected) dirty(kv.second, kv.first, a, a + size);
            unsigned visited = 0;
            compat::visitViewsBefore(actual, a + size, [&](uintptr_t start, View& v) {
                ++visited;
                dirty(v, start, a, a + size);
            });
            for (const auto& kv : expected) {
                const auto& x = kv.second;
                const auto& y = actual.at(kv.first);
                if (x.dirtyLo != y.dirtyLo || x.dirtyHi != y.dirtyHi || x.maxCount != y.maxCount) {
                    std::fprintf(stderr, "dirty-view mismatch at %lx range %lx..%lx\n",
                                 (unsigned long)kv.first, (unsigned long)a, (unsigned long)(a + size));
                    return 1;
                }
            }
            if (visited < actual.size()) ++skipped;
            ++cases;
        }
    }
    if (!skipped) return 2;
    std::printf("dirty view range: %u equivalent cases, %u pruned scans\n", cases, skipped);
    return 0;
}
