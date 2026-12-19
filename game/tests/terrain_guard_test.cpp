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
    std::printf("Terrain readiness: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
