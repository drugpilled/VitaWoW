// lod_fade_test — the distance dissolve / LOD cross-fade math (lod_fade.hpp) cannot flicker:
// opacity is continuous and rate-bounded however the camera jitters on a boundary, LOD choice
// has hysteresis, and the cross-fade reverses instead of restarting.
#include <cmath>
#include <cstdio>
#include "lod_fade.hpp"

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
using namespace lodfade;

int main() {
    // dissolve target: solid to 75% of range, gone at the line, monotone, gentle slope
    CHECK(dissolveTarget(60, 85) == 1.0f, "solid inside 75%%");
    CHECK(dissolveTarget(85, 85) == 0.0f && dissolveTarget(90, 85) == 0.0f, "gone at/past the line");
    float prev = 1.0f, worstStep = 0;
    for (float d = 60; d <= 86; d += 0.25f) {
        const float a = dissolveTarget(d, 85);
        CHECK(a <= prev + 1e-6f, "monotone at %.2f", d);
        worstStep = std::max(worstStep, prev - a);
        prev = a;
    }
    CHECK(worstStep < 0.02f, "a quarter-yard of jitter moves opacity by %.4f at most", worstStep);

    // eased state: hovering on the boundary (distance jitter +-1 yd at 60 fps) barely moves alpha
    {
        Ease e; e.alpha = dissolveTarget(80, 85); e.ms = 1000;
        float lo = 1, hi = 0;
        for (int i = 0; i < 600; ++i) {
            const float d = 80.0f + ((i % 2) ? 1.0f : -1.0f);
            const float a = e.step(dissolveTarget(d, 85), 1000 + (uint32_t)(i * 16));
            lo = std::min(lo, a); hi = std::max(hi, a);
        }
        CHECK(hi - lo < 0.05f, "boundary hover: alpha stays in %.3f..%.3f", lo, hi);
    }
    // rate bound: a sudden range shrink (auto-detail) fades over ~250 ms, never in one frame
    {
        Ease e; e.alpha = 1; e.ms = 1000;
        float a = e.step(0, 1016);
        CHECK(a > 0.8f, "one frame after the line passes: %.3f (no pop)", a);
        for (int i = 2; i <= 20; ++i) a = e.step(0, 1000 + (uint32_t)(i * 16));
        CHECK(a < 0.03f, "gone after ~320 ms: %.3f", a);
    }
    // unseen a while: snaps to target (no fade nobody watches, no stale alpha)
    {
        Ease e; e.alpha = 1; e.ms = 1000;
        CHECK(e.step(0.2f, 5000) == 0.2f, "long gap snaps");
        Ease f;   // never stepped
        CHECK(f.step(0.5f, 100) == 0.5f, "first sight snaps");
    }
    // walking out through the band at mount speed: alpha reaches ~0 by the line (no cull pop)
    {
        Ease e; e.alpha = 1; e.ms = 1000;
        float a = 1;
        for (int i = 0; i <= 200; ++i) {   // 14 yd/s from 60 yd, range 85
            const float d = 60.0f + 14.0f * (float)i / 60.0f;
            a = e.step(dissolveTarget(d, 85), 1000 + (uint32_t)(i * 16));
            if (d >= 85.0f) break;
        }
        CHECK(a < 0.05f, "at the line alpha is %.3f", a);
    }

    // horizon band: complementary, centred on the switch
    CHECK(horizonTarget(136, 160, 48) == 0.0f, "real solid 24 yd inside the switch");
    CHECK(horizonTarget(184, 160, 48) == 1.0f, "stand-in solid 24 yd past it");
    CHECK(std::fabs(horizonTarget(160, 160, 48) - 0.5f) < 1e-6f, "half and half at the switch");

    // LOD hysteresis: hovering on a threshold never changes the wanted level
    {
        uint8_t prev = 0;
        for (int i = 0; i < 100; ++i) prev = lodWant(i % 2 ? 119.0f : 121.0f, 120, 300, prev);
        CHECK(prev == 0, "hover at 120 from below stays 0");
        prev = 1;
        for (int i = 0; i < 100; ++i) prev = lodWant(i % 2 ? 119.0f : 121.0f, 120, 300, prev);
        CHECK(prev == 1, "hover at 120 from above stays 1");
        CHECK(lodWant(130, 120, 300, 0) == 1 && lodWant(110, 120, 300, 1) == 0, "clear crossings switch");
        CHECK(lodWant(400, 120, 300, 0) == 2 && lodWant(100, 120, 300, 2) == 0, "two-level jumps");
    }
    // cross-fade: continuous, reverses without restarting, settles discrete
    {
        LodPos p; p.pos = 0; p.ms = 1000;
        float last = 0;
        LodPos::Out o{0, 0, 1};
        for (int i = 1; i <= 10; ++i) { o = p.step(1, 1000 + (uint32_t)(i * 16)); CHECK(p.pos >= last, "eases up"); last = p.pos; }
        CHECK(o.from == 0 && o.to == 1 && o.blend > 0.4f && o.blend < 0.6f, "mid-blend %.2f", o.blend);
        const float mid = p.pos;
        o = p.step(0, 1000 + 11 * 16);   // camera re-crosses: reverse from here, no restart
        CHECK(p.pos < mid && p.pos > mid - 0.1f, "reversal is continuous (%.3f -> %.3f)", mid, p.pos);
        for (int i = 12; i <= 40; ++i) o = p.step(0, 1000 + (uint32_t)(i * 16));
        CHECK(o.from == 0 && o.to == 0 && o.blend == 1.0f, "settles discrete");
        LodPos q; q.pos = 0; q.ms = 1000;
        o = q.step(2, 1016);
        CHECK(o.from == 2 && o.blend == 1.0f, "two-level jump settles at once");
    }
    // a change of one thing into another: never both half there
    for (float x = 0; x <= 1.0f; x += 0.01f) CHECK(comingIn(x) >= 1.0f || goingOut(x) >= 1.0f, "one of the two solid at %.2f", x);
    CHECK(comingIn(0) == 0 && goingOut(1) == 0 && comingIn(1) == 1 && goingOut(0) == 1, "ends");
    // a member reaching near takes its block's stand-in away gradually
    CHECK(memberTarget(136, 160, 48) == 0.0f && memberTarget(152, 160, 48) == 1.0f, "member ends");
    CHECK(std::fabs(memberTarget(144, 160, 48) - 0.5f) < 1e-6f, "member half way");
    // the switch line stays inside the draw distance, in steps
    for (float draw : {120.0f, 150.0f, 165.0f, 250.0f, 400.0f}) {
        const float sw = horizonSwitch(160, draw);
        CHECK(sw <= 160 && sw <= std::max(80.0f, draw - 14.0f), "switch %.0f at draw %.0f", sw, draw);
    }
    CHECK(horizonSwitch(160, 250) == 160 && horizonSwitch(0, 250) == 0, "chosen line kept / off stays off");
    CHECK(horizonSwitch(160, 150) == horizonSwitch(160, 151), "steps");
    // a yes / no that must hold
    {
        Steady s;
        CHECK(s.step(false, 100, 500) == false, "first answer taken");
        for (uint32_t t = 116; t < 3000; t += 16) CHECK(!s.step((t / 160) % 2, t, 500), "flickering answer changes nothing");
        s.step(false, 3000, 500);
        CHECK(!s.step(true, 3016, 500) && s.step(true, 3600, 500), "a lasting one does, after the hold");
    }
    // cap hysteresis factor
    CHECK(capRankD2(100, true) == 56.25f && capRankD2(100, false) == 100.0f, "drawn-last counts a quarter nearer");

    std::printf("%d ok, %d fail\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
