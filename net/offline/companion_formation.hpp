#pragma once
#include <cmath>
namespace w3n::offline {
inline void tankFollowOffsets(bool translating,float& back,float& side) {
    back=translating?-4.5f:0.0f;
    side=translating?0.0f:-4.5f;
}
inline bool tankFollowChanged(bool wasLeading,bool translating,float oldYaw,float yaw) {
    return wasLeading!=translating || (!translating&&std::cos(yaw-oldYaw)<0.866f);
}
}
