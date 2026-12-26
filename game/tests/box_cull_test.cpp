// box_cull.hpp against brute force: a box with a point in view is never culled; one whose corners all lie outside a plane always is.
#include <cassert>
#include <cstdio>
#include <random>

#include "box_cull.hpp"
#include "wmo_portals.hpp"

int main() {
    std::mt19937 rng(7);
    auto f = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); };
    int kept = 0, cut = 0;
    for (int run = 0; run < 200000; ++run) {
        float eye[3], n[6][3], d[6], pos[3], rot[3], lo[3], hi[3];
        for (int k = 0; k < 3; ++k) {
            eye[k] = f(-50, 50); pos[k] = f(-150, 150); rot[k] = run % 3 ? f(-3.2f, 3.2f) : 0;
            lo[k] = f(-30, 5); hi[k] = lo[k] + f(0.1f, 60);
        }
        for (int p = 0; p < 6; ++p) {
            float l = 0;
            for (int k = 0; k < 3; ++k) { n[p][k] = f(-1, 1); l += n[p][k] * n[p][k]; }
            l = sqrtf(l);
            for (int k = 0; k < 3; ++k) n[p][k] /= l;
            d[p] = f(0, 120);
        }
        const float scale = f(0.3f, 2.5f);
        const bool in = boxcull::inPlanes(eye, n, d, 6, pos, rot, scale, lo, hi, 0);
        // a point of the box (corners, and points inside) relative to the eye
        auto side = [&](const float u[3], int p) {
            float v[3], w[3];
            for (int k = 0; k < 3; ++k) v[k] = (lo[k] + (hi[k] - lo[k]) * u[k]) * scale;
            wmoportal::rotate(rot, v, w);
            float s = d[p];
            for (int k = 0; k < 3; ++k) s += n[p][k] * (w[k] + pos[k] - eye[k]);
            return s;
        };
        bool planeOut = false;
        for (int p = 0; p < 6; ++p) {
            bool all = true;
            for (int c = 0; c < 8; ++c) { const float u[3] = {float(c & 1), float(c >> 1 & 1), float(c >> 2 & 1)}; all = all && side(u, p) < -0.01f; }
            planeOut = planeOut || all;
        }
        if (planeOut) { assert(!in); ++cut; }
        for (int k = 0; k < 12; ++k) {
            const float u[3] = {f(0, 1), f(0, 1), f(0, 1)};
            bool vis = true;
            for (int p = 0; p < 6; ++p) vis = vis && side(u, p) >= 0.01f;
            if (vis) { assert(in); ++kept; break; }
        }
    }
    assert(kept > 1000 && cut > 1000);
    std::printf("BOX CULL: PASS (%d with a point in view kept, %d outside a plane cut)\n", kept, cut);
}
