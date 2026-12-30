#pragma once
#include <cmath>
namespace w3n::offline {
// The tank's follow slot is always at the player's right, moving or not (#395):
// leading front-centre while translating made it run into the player, then shuffle
// right on stopping, and at a slow walk it never left the centre line at all.
inline void tankFollowOffsets(float& back,float& side) {
    back=0.0f;
    side=-4.5f;
}
// A new slot is due when the player has turned enough that "right" has moved.
inline bool tankFollowChanged(float oldYaw,float yaw) {
    return std::cos(yaw-oldYaw)<0.866f;
}
}
