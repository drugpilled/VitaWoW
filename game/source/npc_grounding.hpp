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
// A stationary unit's support query starts only 0.75 yd above its server Z
// (so it never snaps up onto an overhead storey), where a moving unit's
// starts 2.5 yd up. If that server Z is itself below the terrain surface -
// a huge guard's spawn height against the client's heightfield, say - the
// still query misses the real ground entirely and finds a lower floor,
// sinking the unit into the ground until it moves and the wider query
// finds the surface. Rescue: when the still query's floor is far below
// (or missing), a surface within a step height above the server Z wins
// if it is closer to the server Z than the low floor - the deck the unit
// stands on, not the overhead storey (whose floor below is the near one,
// so the rescue never triggers there).
inline bool stillRescue(float serverZ,float lowFloor,bool lowVerified,
                        float highFloor,bool highVerified,bool highBuilding,float& out) {
    (void)highBuilding;
    if(!highVerified||!std::isfinite(serverZ)||!std::isfinite(highFloor))return false;
    if(lowVerified&&(!std::isfinite(lowFloor)||lowFloor>=serverZ-1.5f))return false;
    const float delta=highFloor-serverZ;
    if(delta<=0.75f||delta>1.5f)return false;
    if(lowVerified&&(highFloor<=lowFloor||delta>=serverZ-lowFloor))return false;
    out=highFloor;return true;
}
}
