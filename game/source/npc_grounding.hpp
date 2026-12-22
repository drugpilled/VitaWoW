#pragma once
#include <cmath>
namespace npc_grounding {
// Whether a unit may be put on the client's floor at all. Mounted NPCs are
// eligible: the unit Z is the ground under the mount (the rider's seat is an
// offset above it), so grounding the unit grounds mount and rider together.
// Taxi flights and other airborne/transport states stay excluded, as do
// seated/sleeping stand states (2..6), whose Z belongs to the furniture.
inline bool eligible(bool carried,bool taxiFlight,bool noSnapFlags,bool smoothPath,
                     bool swimming,bool flying,int standState) {
    return !carried&&!taxiFlight&&!noSnapFlags&&!smoothPath&&!swimming&&!flying&&
           !(standState>=2&&standState<=6);
}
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
