#pragma once
#include <algorithm>
#include <cmath>

namespace terrain_guard {

// Cover every tile intersecting the walker's swept bounding box for an ordinary
// frame. The box must be shorter than one tile on each axis; otherwise corner
// samples cannot prove readiness of intermediate tiles. Transfers are handled
// separately by the caller, not treated as a long walking step.
template<class Ready>
bool corridorReady(float x, float y, float nx, float ny, float radius, float tileSize, Ready ready) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(nx) || !std::isfinite(ny) ||
        !std::isfinite(radius) || !std::isfinite(tileSize) || radius < 0 || tileSize <= 0) return false;
    const float loX = std::min(x, nx) - radius, hiX = std::max(x, nx) + radius;
    const float loY = std::min(y, ny) - radius, hiY = std::max(y, ny) + radius;
    if (hiX - loX >= tileSize || hiY - loY >= tileSize) return false;
    return ready(loX, loY) && ready(loX, hiY) && ready(hiX, loY) && ready(hiX, hiY);
}

} // namespace terrain_guard
