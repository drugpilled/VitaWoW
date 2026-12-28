// coords.hpp — the one finite/range check for every coordinate that enters the
// client: movement/create blocks, monster moves, teleports, new-world, corpse and
// bindpoint packets, character export, character import and the offline save
// (load and write). A buggy or hostile server, a hand-edited export or a poisoned
// save must never put a NaN/Inf or absurd position into the object table, the
// mover, an export file or the save (where autosave would rotate it into .bak).
//
// Bounds: a Vanilla map is 64 ADT tiles of 533.33 yd, so world x/y live inside
// about +/-17066 yd; 20000 leaves margin for custom maps while still refusing
// the absurd. Heights and deck offsets are far smaller in practice.
#pragma once
#include <cmath>

namespace w3n {

inline bool validCoord(float v, float limit) { return std::isfinite(v) && std::fabs(v) <= limit; }
inline bool validPosition(float x, float y, float z) {
    return validCoord(x, 20000.0f) && validCoord(y, 20000.0f) && validCoord(z, 10000.0f);
}
inline bool validOrientation(float o) { return validCoord(o, 1000.0f); }
inline bool validPose(float x, float y, float z, float o) {
    return validPosition(x, y, z) && validOrientation(o);
}
// An offset on a transport deck (or a saved deck offset): local, never world-sized.
inline bool validDeckOffset(float x, float y, float z, float o) {
    return validCoord(x, 2000.0f) && validCoord(y, 2000.0f) && validCoord(z, 2000.0f) &&
           validOrientation(o);
}
inline bool validSpeed(float v) { return std::isfinite(v) && v >= 0.0f && v <= 100.0f; }

}  // namespace w3n
