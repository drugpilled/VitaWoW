#include "../source/terrain_guard.hpp"
#include <cstdio>
#include <limits>

int main() {
    int checks = 0, failures = 0;
    auto check = [&](const char* name, bool ok) {
        ++checks;
        if (!ok) { ++failures; std::printf("FAIL: %s\n", name); }
    };
    constexpr float R = 0.35f, T = 533.33333f;
    bool available[2][2] = {{true, true}, {true, true}};
    auto ready = [&](float x, float y) { return available[x >= 0][y >= 0]; };
    auto step = [&](float x, float y, float nx, float ny) {
        return terrain_guard::corridorReady(x, y, nx, ny, R, T, ready);
    };
    check("ready interior", step(-5, -5, -4, -4));
    check("ready seam", step(-1, -5, 1, -5));
    available[1][0] = false;
    check("missing destination collision", !step(-1, -5, 1, -5));
    check("footprint enters unavailable tile", !step(-1, -5, -0.1f, -5));
    check("parallel movement stays in ready tile", step(-1, -5, -1, -4));
    check("missing source collision", !step(1, -5, -1, -5));
    check("missing intermediate corner on diagonal", !step(-1, -1, 1, 1));
    available[1][0] = true;
    check("movement resumes when collision published", step(-1, -1, 1, 1));
    available[0][1] = false;
    check("other intermediate corner unavailable", !step(-1, -1, 1, 1));
    check("reject long move outside corner proof", !step(-1, -1, T + 1, -1));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();
    check("reject NaN", !step(-1, -1, nan, 1));
    check("reject infinity", !step(-1, -1, inf, 1));
    using terrain_guard::arrivalFloor;
    using terrain_guard::arrivalLiquid;
    using terrain_guard::arrivalReady;
    using terrain_guard::snapArrival;
    check("wrong pack never releases arrival", !arrivalReady(false, true, true, true));
    check("missing seam never releases arrival", !arrivalReady(true, false, true, true));
    check("no support never releases arrival", !arrivalReady(true, true, false, false));
    check("verified floor releases arrival", arrivalReady(true, true, true, false));
    check("verified liquid releases arrival", arrivalReady(true, true, false, true));
    check("near floor", arrivalFloor(10, 9, true, false, false, false, 1.5));
    check("legitimate airborne arrival", arrivalFloor(100, 10, true, false, false, false, 1.5));
    check("held height rejected", !arrivalFloor(10, 10, true, true, false, true, 1.5));
    check("dummy floor rejected", !arrivalFloor(10, -300, true, false, true, false, 1.5));
    check("real dungeon floor accepted", arrivalFloor(10, 10, true, false, true, true, 1.5));
    check("overhead floor rejected", !arrivalFloor(10, 20, true, false, false, true, 1.5));
    check("invalid floor rejected", !arrivalFloor(10, nan, true, false, false, true, 1.5));
    check("missing floor rejected", !arrivalFloor(10, 10, false, false, false, true, 1.5));
    check("deep water accepted", arrivalLiquid(10, 12, true, 1.45f));
    check("shallow or above water rejected", !arrivalLiquid(10, 10.1f, true, 1.45f));
    check("unavailable water rejected", !arrivalLiquid(10, 12, false, 1.45f));
    check("invalid water rejected", !arrivalLiquid(10, inf, true, 1.45f));
    check("near spline landing snap", snapArrival(10, 9, true, 1.5));
    check("no snap for airborne landing", !snapArrival(100, 10, true, 1.5));
    check("no snap for provisional floor", !snapArrival(10, 10, false, 1.5));
    using terrain_guard::arrivalDeck;
    check("deck supports actual passenger offset", arrivalDeck(2, 3, 4, 0, 5, 0, 5, 4));
    check("deck rejects outside offset", !arrivalDeck(20, 3, 4, 0, 5, 0, 5, 4));
    check("deck rejects floor above passenger", !arrivalDeck(2, 3, -20, 0, 5, 0, 5, 4));
    check("deck rejects floor far below passenger", !arrivalDeck(2, 3, 40, 0, 5, 0, 5, 4));
    check("deck rejects invalid bounds", !arrivalDeck(2, 3, 4, 5, 0, 0, 5, 4));
    check("deck rejects invalid offset", !arrivalDeck(nan, 3, 4, 0, 5, 0, 5, 4));
    std::printf("Terrain readiness: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
