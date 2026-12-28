// water_light.cpp - the original's water colours over the day and its opacities (WLIT entry, common/w3d_water_light.h):
// LightIntBand channels 14..17 and the water columns of LightParams, for every parameter set a light volume uses.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <unordered_map>

#include "conv.h"
#include "w3d_water_light.h"

namespace w3d {

namespace {
// LightParams (1.12): id, highlight sky, skybox, cloud type, glow, then the opacities: lakes shallow / deep, sea shallow / deep.
// A patched table may differ: the four columns must look like opacities (0..1, seldom nothing at all), else -1.
int opacityColumn(const DbcTable& lp) {
    constexpr uint32_t kFirst = 5;
    if (lp.fields < kFirst + 4 || !lp.records) return -1;
    size_t in = 0, some = 0;
    for (uint32_t r = 0; r < lp.records; ++r)
        for (uint32_t c = 0; c < 4; ++c) {
            const float v = lp.f32(r, kFirst + c);
            in += std::isfinite(v) && v >= 0.0f && v <= 1.0f;
            some += std::isfinite(v) && v > 0.01f && v <= 1.0f;
        }
    const size_t n = (size_t)lp.records * 4;
    return in * 20 >= n * 19 && some * 2 >= n ? (int)kFirst : -1;
}
}  // namespace

bool convertWaterLight(const Options& o, const DataDir& data, PackWriter& pack) {
    if (o.gameVersion != W3D_GAME_CLASSIC) return true;   // (Wrath's own step comes with its water)
    DbcTable light, ib, lp;
    if (!light.load(data, "Light.dbc") || light.fields < 8 || !ib.load(data, "LightIntBand.dbc") || ib.fields < 34) {
        std::fprintf(stderr, "water light: Light.dbc / LightIntBand.dbc not found (the water keeps its noon colours)\n");
        return false;
    }
    std::set<uint32_t> used;   // the clear and the storm sets, as sky.txt has them
    for (uint32_t r = 0; r < light.records; ++r)
        for (uint32_t c : {7u, 9u})
            if (c < light.fields && (c == 7 || light.fields >= 10) && light.u32(r, c)) used.insert(light.u32(r, c));
    std::unordered_map<uint32_t, uint32_t> row, prow;
    for (uint32_t r = 0; r < ib.records; ++r) row[ib.u32(r, 0)] = r;
    const int col = lp.load(data, "LightParams.dbc") ? opacityColumn(lp) : -1;
    if (col >= 0) for (uint32_t r = 0; r < lp.records; ++r) prow[lp.u32(r, 0)] = r;

    std::vector<W3dWaterSet> sets;
    std::vector<W3dWaterKey> keys;
    size_t curves = 0;
    float lo = 1, hi = 0;
    for (uint32_t params : used) {
        W3dWaterSet s{};
        s.params = params;
        bool any = false;
        static const uint32_t kChannel[W3D_WC_COUNT] = {16, 17, 14, 15};
        for (int c = 0; c < W3D_WC_COUNT; ++c) {
            s.alpha[c] = -1.0f;
            const auto it = row.find((params - 1) * 18 + kChannel[c] + 1);
            const uint32_t n = it == row.end() ? 0 : std::min<uint32_t>(ib.u32(it->second, 1), W3D_WLIT_MAX_KEYS);
            if (!n || keys.size() + n > 0xFFFF) continue;
            s.firstKey[c] = (uint16_t)keys.size();
            s.keys[c] = (uint8_t)n;
            for (uint32_t k = 0; k < n; ++k) {
                const uint32_t v = ib.u32(it->second, 18 + k);
                keys.push_back({(uint16_t)std::min(ib.u32(it->second, 2 + k), 2879u), {(uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v}, 0});
            }
            any = true;
            ++curves;
        }
        if (const auto it = prow.find(params); it != prow.end())
            for (int c = 0; c < W3D_WC_COUNT; ++c) {
                const float a = lp.f32(it->second, (uint32_t)col + c);
                if (!std::isfinite(a)) continue;
                s.alpha[c] = std::clamp(a, 0.0f, 1.0f);
                lo = std::min(lo, s.alpha[c]);
                hi = std::max(hi, s.alpha[c]);
            }
        if (any) sets.push_back(s);
    }
    if (sets.empty()) {
        std::fprintf(stderr, "water light: LightIntBand.dbc has no water colours\n");
        return false;
    }
    W3dWaterLightHeader h{};
    h.magic = W3D_WLIT_MAGIC;
    h.setCount = (uint32_t)sets.size();
    h.keyCount = (uint32_t)keys.size();
    Blob b;
    b.put(h);
    b.putArray(sets);
    b.putArray(keys);
    if (!pack.add(W3D_ENTRY_WATER_LIGHT, 0, std::move(b.data))) return false;
    if (col >= 0) std::printf("  water light: %zu parameter sets, %zu colour curves, opacity %.2f..%.2f\n", sets.size(), curves, lo, hi);
    else std::printf("  water light: %zu parameter sets, %zu colour curves, no opacities (LightParams.dbc: %u rows x %u fields)\n",
                     sets.size(), curves, lp.records, lp.fields);
    return true;
}

}  // namespace w3d
