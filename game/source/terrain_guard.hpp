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

// A real floor below the arrival is also valid for an airborne arrival: do
// not teleport the player down to it. A provisional height, a dungeon's
// dummy terrain or an overhead surface is not proof of a safe destination.
inline bool arrivalFloor(float feet, float floor, bool found, bool held, bool standIn, bool building, float step) {
    return found && !held && (!standIn || building) && std::isfinite(feet) &&
           std::isfinite(floor) && std::isfinite(step) && step >= 0 && floor - feet <= step;
}
inline bool arrivalLiquid(float feet, float surface, bool found, float swimDepth) {
    return found && std::isfinite(feet) && std::isfinite(surface) &&
           std::isfinite(swimDepth) && swimDepth >= 0 && surface - feet > swimDepth;
}
inline bool arrivalReady(bool mapMatches, bool footprintReady, bool floor, bool liquid) {
    return mapMatches && footprintReady && (floor || liquid);
}
// A deck description existing is not evidence that the passenger is on it.
inline bool arrivalDeck(float x, float y, float z, float x0, float x1, float y0, float y1, float deckZ) {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
           std::isfinite(x0) && std::isfinite(x1) && std::isfinite(y0) && std::isfinite(y1) &&
           std::isfinite(deckZ) && x0 <= x1 && y0 <= y1 &&
           x >= x0 - 1.0f && x <= x1 + 1.0f && y >= y0 - 1.0f && y <= y1 + 1.0f &&
           z - deckZ >= -2.0f && z - deckZ <= 3.0f;
}
inline bool snapArrival(float feet, float floor, bool validFloor, float step) {
    return validFloor && std::isfinite(feet) && std::isfinite(floor) &&
           std::isfinite(step) && step >= 0 && std::fabs(floor - feet) <= step;
}

} // namespace terrain_guard
