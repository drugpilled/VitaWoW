// Silverpine grass filter (#95 fixed): the original fix checked tiles x 33-42, y 19-28, which is
// not Silverpine (Fenris Isle, world 935.9/686.4, is tile x 29-30, y 29-30 by
// minX = (31 - tileY) * 533.33, minY = (31 - tileX) * 533.33), and built effects were cached by
// effect id across all tiles so no per-zone filter could apply. These checks pin the corrected
// zone test, the model-name test, and the split cache key.
#include <cstdio>
#include <map>
#include <string>

#include "../src/grass_filter.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
    using namespace w3d::grassfilter;

    // Model names: the real GroundEffectDoodad.dbc names use abbreviated zone prefixes
    // (Elw* / Wes*), never the full zone name - the invented "ElwynnGrass01" style names this
    // test used before are why two fixes shipped without the filter ever matching a real model.
    CHECK(isBrightGrassModel("ElwGra01.mdl"));
    CHECK(isBrightGrassModel("ElwFlo01.mdl"));
    CHECK(isBrightGrassModel("World\\NoDXT\\Detail\\WesGra01.mdl"));
    CHECK(isBrightGrassModel("WesBus01.mdl"));
    CHECK(isBrightGrassModel("WesWea04.mdl"));
    CHECK(isBrightGrassModel("ELWGRA08.MDL"));
    CHECK(!isBrightGrassModel("SilverPineGra01.mdl"));
    CHECK(!isBrightGrassModel("SilverPineBus01.mdl"));
    CHECK(!isBrightGrassModel("TirisfallGra01.mdl"));
    CHECK(!isBrightGrassModel("World\\Detail\\PineNeedles.mdx"));
    CHECK(!isBrightGrassModel(""));

    // Map gate.
    CHECK(isAzerothMap("Azeroth"));
    CHECK(isAzerothMap("azeroth"));
    CHECK(isAzerothMap(""));
    CHECK(!isAzerothMap("Kalimdor"));

    // Tile fallback covers Fenris Isle's tile and rejects the old #95 rectangle's heartland
    // (x 33-42, y 19-28: world x 1600..6933, y -5866..-533, nowhere near Silverpine).
    CHECK(silverpineTileFallback(29, 29));
    CHECK(silverpineTileFallback(30, 30));
    CHECK(silverpineTileFallback(32, 27));
    CHECK(!silverpineTileFallback(37, 23));   // centre of the old, wrong rectangle
    CHECK(!silverpineTileFallback(33, 28));
    CHECK(!silverpineTileFallback(28, 30));   // west of the zone (sea/Gilneas side)
    CHECK(!silverpineTileFallback(30, 26));   // north into Tirisfal

    // Area resolution: Silverpine (130) and its subzones, not neighbours.
    std::map<uint32_t, uint32_t> parent;
    parent[130] = 0;        // Silverpine Forest
    parent[228] = 130;      // The Sepulcher (the device photo's chunk area)
    parent[209] = 130;      // a Silverpine subzone (parent chain)
    parent[999] = 209;      // nested subzone
    parent[85] = 0;         // Tirisfal Glades
    parent[267] = 0;        // Hillsbrad Foothills
    parent[36] = 0;         // Alterac Mountains
    parent[12] = 0;         // Elwynn Forest
    CHECK(areaIsSilverpine(130, parent));
    CHECK(areaIsSilverpine(228, parent));   // The Sepulcher chunk: filtered, and its bright models are the Elw*/Wes* names above
    CHECK(areaIsSilverpine(209, parent));
    CHECK(areaIsSilverpine(999, parent));
    CHECK(!areaIsSilverpine(85, parent));
    CHECK(!areaIsSilverpine(267, parent));
    CHECK(!areaIsSilverpine(36, parent));
    CHECK(!areaIsSilverpine(12, parent));
    CHECK(!areaIsSilverpine(0, parent));
    CHECK(!areaIsSilverpine(424242, parent));   // unknown area
    std::map<uint32_t, uint32_t> cyclic{{1, 2}, {2, 1}};
    CHECK(!areaIsSilverpine(1, cyclic));        // cycle-safe

    // Cache key: filtered and unfiltered variants of one effect must not collide, and distinct
    // effects must not collide either (the cross-tile cache was the second #95 defect).
    CHECK(effectKey(7, true) != effectKey(7, false));
    CHECK(effectKey(7, true) != effectKey(8, true));
    CHECK(effectKey(0xFFFF, true) != effectKey(0xFFFF, false));

    std::printf("grass_filter_test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
