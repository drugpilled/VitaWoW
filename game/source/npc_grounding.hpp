#pragma once
#include <cmath>
namespace npc_grounding {
// The spawn Z is an estimate, not a floor. Real local support can correct
// moderately floating stationary NPCs, without snapping them to distant
// storeys or treating an unloaded/provisional height as geometry.
inline bool target(float serverZ,float floor,bool verified,bool still,float& out) {
    if(!verified||!std::isfinite(serverZ)||!std::isfinite(floor))return false;
    const float delta=floor-serverZ;
    if(delta>(still?0.75f:2.5f)||delta<-(still?6.0f:15.0f))return false;
    out=floor;return true;
}
}
