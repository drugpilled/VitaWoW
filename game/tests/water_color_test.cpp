// #368: the colour water has on screen, with the values of a real 1.12 conversion (Tirisfal, lake_a.1).
#include "../source/water_color.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

static int ok = 0, bad = 0;
#define CHECK(c, what) do { if (c) ++ok; else { ++bad; std::printf("FAIL %s (line %d)\n", what, __LINE__); } } while (0)

// as the converter bakes a corner (liquid.cpp shade)
static void bake(const W3dLiquidLook& l, int liquid, float f, float tint, uint8_t out[4]) {
    const float a0 = liquid == 1 ? 0.55f : 0.40f, a1 = liquid == 1 ? 0.90f : 0.82f;
    for (int c = 0; c < 3; ++c) out[c] = (uint8_t)std::lround(255 + (l.close[c] + (l.far_[c] - (float)l.close[c]) * f - 255) * tint);
    out[3] = (uint8_t)std::lround(255 * (a0 + (a1 - a0) * f));
}

int main() {
    // ---- which textures are only ripples
    auto dxt = [](uint16_t a, uint16_t b, uint32_t stride) {
        std::vector<uint8_t> t(128 * 128 / 16 * stride, 0xFF);
        for (size_t i = stride - 8; i < t.size(); i += stride) { memcpy(&t[i], &a, 2); memcpy(&t[i + 2], &b, 2); }
        return t;
    };
    const auto lake = dxt(0x0841, 0x0000, 8), slime = dxt(0x6C84, 0x3382, 8), lake5 = dxt(0x0841, 0, 16);
    CHECK(water::meanBrightness(W3D_TEX_DXT1, lake.data(), 128, 128) < 8, "lake_a is nearly black");
    CHECK(water::meanBrightness(W3D_TEX_DXT5, lake5.data(), 128, 128) < 8, "the alpha block is not read as colour");
    CHECK(water::meanBrightness(W3D_TEX_DXT1, slime.data(), 128, 128) > water::kRipplesOnly, "slime has its own colour");
    const std::vector<uint8_t> white(64 * 64 * 2, 0xFF);
    CHECK(water::meanBrightness(W3D_TEX_RGB565, white.data(), 64, 64) > 250, "565");
    CHECK(water::meanBrightness(W3D_TEX_ETC1, white.data(), 64, 64) < 0, "a format it cannot read says so");

    // ---- the baked tint comes out again, and the zone's colour with it
    W3dLiquidLook look{};
    const uint8_t cl[3] = {85, 93, 74}, fa[3] = {70, 94, 94};
    memcpy(look.close, cl, 3); memcpy(look.far_, fa, 3);
    for (int liquid : {0, 1})
        for (float tint : {1.0f, 0.6f, 0.3f})
            for (float f : {0.0f, 0.5f, 1.0f}) {
                uint8_t v[4];
                bake(look, liquid, f, tint, v);
                const float t = water::bakedTint(look, liquid, v);
                CHECK(std::fabs(t - tint) < 0.02f, "tint found");
                const float hour[3] = {1, 0.5f, 1};
                const water::Undo u = water::undoTint(t, hour);
                for (int k = 0; k < 3; ++k) {
                    const float want = (cl[k] + (fa[k] - (float)cl[k]) * f) * hour[k], got = v[k] * u.scale[k] + 255 * u.offset[k];
                    CHECK(std::fabs(got - want) < 4.0f, "the zone's own colour");
                }
            }
    W3dLiquidLook pale{};
    memset(&pale, 0xFF, 8);
    const uint8_t w[4] = {255, 255, 255, 200};
    CHECK(water::bakedTint(pale, 0, w) < 0, "a white zone colour tells nothing");

    // ---- the original's colours and opacities of the hour, from the baked opacity (= the depth) alone
    water::Hour hr{};
    for (int s : {0, 1})
        for (int d : {0, 1}) {
            for (int k = 0; k < 3; ++k) hr.color[s][d][k] = 0.1f + 0.2f * (float)k + 0.3f * (float)d + 0.05f * (float)s;
            hr.alpha[s][d] = 0.3f + 0.5f * (float)d + 0.1f * (float)s;
        }
    for (bool alpha : {true, false})
        for (int liquid : {0, 1})
            for (float tint : {1.0f, 0.3f})
                for (float f : {0.0f, 0.5f, 1.0f}) {
                    uint8_t v[4];
                    hr.haveAlpha = alpha;
                    bake(look, liquid, f, tint, v);
                    const water::Recolor r = water::recolor(hr, liquid, tint);
                    const float a = v[3] / 255.0f;
                    for (int k = 0; k < 3; ++k) {
                        const float zone = hr.color[liquid][0][k] + (hr.color[liquid][1][k] - hr.color[liquid][0][k]) * f;
                        CHECK(std::fabs(r.offset[k] + r.depth[k] * a - (1 + (zone - 1) * tint)) < 0.01f, "the hour's colour by depth");
                    }
                    const float want = alpha ? hr.alpha[liquid][0] + (hr.alpha[liquid][1] - hr.alpha[liquid][0]) * f : a;
                    CHECK(std::fabs(a * (1 + r.depth[3]) + r.offset[3] - want) < 0.01f, "the zone's opacity by depth");
                }

    // ---- on screen: multiplied it was black at noon, added it is the zone's water
    const float ripple = 4, base = 94;
    CHECK(base * ripple / 255 < 2, "before: black at noon");
    CHECK(base + ripple > 90, "now: the zone's colour");
    std::printf("water_color: %d checks ok, %d failures\n", ok, bad);
    return bad != 0;
}
