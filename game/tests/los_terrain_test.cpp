// Regression (#270/#271): line of sight inside caves. The terrain sampled along the sight
// segment is the cave roof over a building floor, not a hill between the units; counting it
// blocked ranged attacks and aggro beyond point blank (short segments have no interior
// samples, which is why point blank still worked).
#include "../source/los_terrain.hpp"

#include <cstdio>
#include <initializer_list>

static int failures = 0;
static int floorQueries = 0;   // the expensive part (#358)
static void check(bool ok, const char* what) {
    if (!ok) { std::printf("FAIL %s\n", what); ++failures; }
}

// Would the terrain samples block a sight line of this length, given per-sample ground/eye?
static bool terrainBlocks(float len, float groundZ, float eyeZ, bool hole, bool interiorFloor) {
    const int steps = los_terrain::sampleSteps(len);
    for (int s = 1; s < steps; ++s)
        if (los_terrain::sampleBlocks(groundZ, eyeZ, hole, [&] { ++floorQueries; return interiorFloor; })) return true;
    return false;
}

int main() {
    const float eye = 101.6f;        // feet at 100, eyes 1.6 up (World::lineOfSight)
    const float caveRoof = 115.0f;   // terrain over the cave
    const float hill = 115.0f;       // same height, but a real hill between two units outside

    // Point blank has no interior samples either way (the reported working case).
    check(!terrainBlocks(1.0f, caveRoof, eye, false, true), "point blank in cave");
    check(!terrainBlocks(3.9f, hill, eye, false, false), "point blank at a hill");

    // In a cave (building floor under the sample) the roof never blocks, at any range:
    // ranged attacks hit and creatures aggro at normal radius.
    for (float len : {4.0f, 6.0f, 10.0f, 20.0f, 35.0f})
        check(!terrainBlocks(len, caveRoof, eye, false, true), "cave roof does not block");

    // A real hill between two units outside still blocks beyond point blank.
    for (float len : {6.0f, 10.0f, 20.0f, 35.0f})
        check(terrainBlocks(len, hill, eye, false, false), "hill still blocks");

    // Terrain holes (building openings) never block; ground at/below eye level never blocks.
    check(!terrainBlocks(20.0f, hill, eye, true, false), "hole does not block");
    check(!terrainBlocks(20.0f, eye + 0.25f, eye, false, false), "ground at eye level");
    check(!terrainBlocks(20.0f, 100.0f, eye, false, false), "flat ground");

    // #358: the floor search runs only where the ground is above the eye, never along an open sight line.
    floorQueries = 0;
    terrainBlocks(40.0f, 100.0f, eye, false, true);
    terrainBlocks(40.0f, hill, eye, true, true);
    check(floorQueries == 0, "no floor search along an open sight line");

    if (failures) { std::printf("%d failures\n", failures); return 1; }
    std::printf("los_terrain ok\n");
    return 0;
}
