// range_cull.hpp against the renderer's own test, one object at a time: nothing in range is lost, the order is kept.
#include <cassert>
#include <cstdio>
#include <random>
#include <vector>

#include "range_cull.hpp"

int main() {
    std::mt19937 rng(11);
    auto f = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    size_t in = 0, kept = 0, all = 0;
    for (int run = 0; run < 3000; ++run) {
        const uint32_t n = run < 200 ? (uint32_t)run : rng() % 700, first = rng() % 5000;
        const float cam[3] = {f(-17000, 17000), f(-17000, 17000), f(-500, 1500)}, base = 40, range = f(5, 60);
        std::vector<float> e;
        for (uint32_t i = 0; i < n; ++i) {
            for (int k = 0; k < 3; ++k) e.push_back(cam[k] + f(-300, 300));
            e.push_back(rng() % 20 ? f(0.05f, 12) : rangecull::kAlways);
        }
        std::vector<uint32_t> out(n + 1, 0xFFFFFFFFu);
        const uint32_t c = rangecull::near(e.data(), n, cam, base, range, first, out.data());
        assert(c <= n && out[n] == 0xFFFFFFFFu);
        uint32_t at = 0;
        for (uint32_t i = 0; i < n; ++i) {
            const float* q = &e[4 * i];
            const double dx = q[0] - cam[0], dy = q[1] - cam[1], dz = q[2] - cam[2], lim = base + (double)range * q[3];
            const double d2 = dx * dx + dy * dy + dz * dz;
            const bool got = at < c && out[at] == first + i;
            if (d2 <= lim * lim) { assert(got); ++in; }
            if (d2 > (lim + 0.5) * (lim + 0.5)) assert(!got);
            at += got;
        }
        assert(at == c);   // (in order, none twice)
        kept += c; all += n;
    }
    assert(in > 1000 && kept < all);
    printf("range cull: ok (%zu objects, %zu in range, %zu kept)\n", all, in, kept);
}
