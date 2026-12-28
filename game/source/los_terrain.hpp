#pragma once
// Terrain part of offline line of sight (streamerLineOfSight): the ground sampled along the
// segment blocks sight only when it is a hill between the two units. Inside a cave or building
// the terrain overhead is the roof over a building floor, not a hill: counting it blocked every
// shot and every aggro check beyond point-blank range in caves (issues #270/#271), because the
// 2-yard sampling only starts once the segment is long enough to have interior samples.
namespace los_terrain {

// Interior sample count for a segment of this horizontal length (samples every 2 yards,
// ends excluded: where the two units stand). Short segments have none, which is why
// point-blank shots and aggro still worked in caves while everything farther failed.
inline int sampleSteps(float len) {
    int steps = (int)(len / 2.0f);
    if (steps > 200) steps = 200;
    return steps;
}

// Does this terrain sample block the sight line at eye height eyeZ? interiorFloor is
// "a building floor lies near the feet under this sample" (buildingFloorNear): the sample
// is then under a roof, and the building's own collision, tested separately, decides.
// interiorFloor is a query, not a value: it is expensive, and only a sample whose ground is above the eye needs it.
template <class InteriorFloor>
inline bool sampleBlocks(float groundZ, float eyeZ, bool hole, InteriorFloor interiorFloor) {
    return !hole && groundZ > eyeZ + 0.25f && !interiorFloor();
}

}  // namespace los_terrain
