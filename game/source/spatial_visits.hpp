#pragma once
#include <cmath>
#include <cstddef>

namespace spatial {
// Visit only ranges intersecting the shadow square, preserving the original
// order and cap. The grid bounds cover placement origins, the same points
// used by the exact caster test. Allow for world-coordinate roundoff.
template<class Tile, class Visit>
void shadowCandidates(const Tile& tile, float x, float y, float radius, Visit visit) {
    if (tile.chunks.empty()) {
        for (const auto& in : tile.instances) if (!visit(in)) break;
        return;
    }
    for (const auto& c : tile.chunks) {
        const float limit = radius + c.half + 0.05f;
        if (std::fabs(x - c.center[0]) > limit || std::fabs(y - c.center[1]) > limit) continue;
        for (size_t i = c.begin; i < c.end; ++i)
            if (!visit(tile.instances[i])) return;
    }
}

// Grass storage has reversed axes. Compute the same center values as the
// full scan, rejecting whole rows and columns before testing the circle.
template<class Visit>
void grassCells(float minX, float minY, float size, float x, float y, float range, Visit visit) {
    const float reach = range + size / 16.0f;
    float dy2[16];
    int columns[16], n = 0;
    for (int col = 0; col < 16; ++col) {
        const float dy = minY + (1.0f - (col + 0.5f) / 16.0f) * size - y;
        if (dy * dy > reach * reach) continue;
        columns[n] = col;
        dy2[n++] = dy * dy;
    }
    for (int row = 0; row < 16; ++row) {
        const float dx = minX + (1.0f - (row + 0.5f) / 16.0f) * size - x;
        if (dx * dx > reach * reach) continue;
        for (int j = 0; j < n; ++j)
            if (dx * dx + dy2[j] <= reach * reach) visit(row * 16 + columns[j]);
    }
}
}
