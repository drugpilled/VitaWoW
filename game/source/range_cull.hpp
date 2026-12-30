#pragma once
// The distance test of a run of small objects without touching the objects themselves (render.cpp collectModels). In a city thousands
// of them are inside the tested chunks every frame and most are past their own range; reading each one's Instance and Model only to
// find that out was most of the step. Here they are four floats a piece, one after another: position and radius.
#include <cstdint>

namespace rangecull {

constexpr float kAlways = 1.0e9f;   // the radius of an entry that is never rejected here (a building, a model that failed to load)

// The indices (first + position in the run) of the entries that may be in range, in order, to 'out' (room for n). An object is drawn
// while its distance is at most base + range * radius; the caller tests again exactly, so a hair of slack is given.
inline uint32_t near(const float* e, uint32_t n, const float cam[3], float base, float range, uint32_t first, uint32_t* out) {
    constexpr uint32_t kRun = 64;
    float left[kRun];
    uint32_t kept = 0;
    const float cx = cam[0], cy = cam[1], cz = cam[2];
    base += 0.05f;
    for (uint32_t at = 0; at < n; at += kRun, e += 4 * kRun) {
        const uint32_t m = n - at < kRun ? n - at : kRun;
        for (uint32_t i = 0; i < m; ++i) {   // (no branch: the compiler makes it four at a time)
            const float dx = e[4 * i] - cx, dy = e[4 * i + 1] - cy, dz = e[4 * i + 2] - cz, lim = base + range * e[4 * i + 3];
            left[i] = lim * lim - (dx * dx + dy * dy + dz * dz);
        }
        for (uint32_t i = 0; i < m; ++i) {
            out[kept] = first + at + i;
            kept += left[i] >= 0;
        }
    }
    return kept;
}

}  // namespace rangecull
