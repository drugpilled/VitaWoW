// sky.cpp — 6.60: see sky.hpp.
#include "sky.hpp"

#include "w3d_water_light.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sky {

float clockHour(float baseMinutes, double elapsedSec, float minutesPerSec) {
    if (!(minutesPerSec > 0.0f) || minutesPerSec > 100.0f) minutesPerSec = 1.0f / 60.0f;
    double m = (double)baseMinutes + (elapsedSec > 0 ? elapsedSec : 0) * (double)minutesPerSec;
    m = std::fmod(m, 1440.0);
    if (m < 0) m += 1440.0;
    return (float)(m / 60.0);
}

bool Curve::sample(float hm, Rgb* out) const {
    if (!n) return false;
    if (n == 1) { *out = {(float)rgb[0][0], (float)rgb[0][1], (float)rgb[0][2]}; return true; }
    // the key before hm (the last one of the previous day when hm is before the first), the key after it
    int a = -1;
    for (int k = 0; k < n; ++k) if ((float)t[k] <= hm) a = k;
    float t0, t1;
    int ia, ib;
    if (a < 0) { ia = n - 1; ib = 0; t0 = (float)t[ia] - 2880.0f; t1 = (float)t[ib]; }
    else if (a == n - 1) { ia = a; ib = 0; t0 = (float)t[ia]; t1 = (float)t[ib] + 2880.0f; }
    else { ia = a; ib = a + 1; t0 = (float)t[ia]; t1 = (float)t[ib]; }
    float f = t1 > t0 ? (hm - t0) / (t1 - t0) : 0.0f;
    f = std::clamp(f, 0.0f, 1.0f);
    out->r = rgb[ia][0] + (rgb[ib][0] - rgb[ia][0]) * f;
    out->g = rgb[ia][1] + (rgb[ib][1] - rgb[ia][1]) * f;
    out->b = rgb[ia][2] + (rgb[ib][2] - rgb[ia][2]) * f;
    return true;
}

bool FCurve::sample(float hm, float* out) const {
    if (!n) return false;
    if (n == 1) { *out = v[0]; return true; }
    int a = -1;
    for (int k = 0; k < n; ++k) if ((float)t[k] <= hm) a = k;
    float t0, t1;
    int ia, ib;
    if (a < 0) { ia = n - 1; ib = 0; t0 = (float)t[ia] - 2880.0f; t1 = (float)t[ib]; }
    else if (a == n - 1) { ia = a; ib = 0; t0 = (float)t[ia]; t1 = (float)t[ib] + 2880.0f; }
    else { ia = a; ib = a + 1; t0 = (float)t[ia]; t1 = (float)t[ib]; }
    const float f = std::clamp(t1 > t0 ? (hm - t0) / (t1 - t0) : 0.0f, 0.0f, 1.0f);
    *out = v[ia] + (v[ib] - v[ia]) * f;
    return true;
}

bool SkyTable::open(const char* path) {
    path_.clear();
    vols_.clear();
    sets_.clear();
    map_ = 0xFFFFFFFFu;
    FILE* f = path ? std::fopen(path, "rb") : nullptr;
    if (!f) return false;
    std::fclose(f);
    path_ = path;
    return true;
}

const SkyTable::Set* SkyTable::find(uint32_t params) const {
    for (const Set& s : sets_) if (s.params == params) return &s;
    return nullptr;
}

bool SkyTable::setMap(uint32_t map) {
    if (path_.empty()) return false;
    if (map == map_) return !vols_.empty();
    map_ = map;
    vols_.clear();
    sets_.clear();
    FILE* f = std::fopen(path_.c_str(), "rb");
    if (!f) return false;
    char line[512];
    // pass 1: the volumes of this map. One without a global light of its own takes the original's default, Eastern Kingdoms' (Light.dbc
    // row 1): around its local lights, or everywhere when it has none
    Vol fallback{};
    bool global = false;
    auto want = [&](const Vol& v) {
        vols_.push_back(v);
        for (uint32_t w : {v.params, v.storm}) {
            if (!w) continue;
            bool have = false;
            for (const Set& s : sets_) have = have || s.params == w;
            if (!have) { Set s; s.params = w; sets_.push_back(s); }
        }
    };
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] != 'L' || line[1] != '\t') continue;
        unsigned m = 0, p = 0, st = 0;
        float x = 0, y = 0, in = 0, out = 0, z = 0;
        const int got = std::sscanf(line + 2, "%u %f %f %f %f %u %u %f", &m, &x, &y, &in, &out, &p, &st, &z);
        if (got < 6 || !p) continue;
        if (got < 7) st = 0;
        const Vol v{x, y, in, out, p, st, z, got >= 8};
        if (m == 0 && out <= 0 && !fallback.params) fallback = v;
        if (m != map) continue;
        global = global || out <= 0;
        want(v);
    }
    if (!global && fallback.params) want(fallback);
    // pass 2: their curves (and sky models)
    std::rewind(f);
    while (std::fgets(line, sizeof line, f)) {
        if (line[0] == 'B' && line[1] == '\t') {
            unsigned p2 = 0, box = 0;
            if (std::sscanf(line + 2, "%u %u", &p2, &box) == 2)
                for (Set& s : sets_) if (s.params == p2) s.skybox = box;
            continue;
        }
        if (line[0] == 'F' && line[1] == '\t') {   // WoWVita: F params channel n t:value ... (LightFloatBand 0 fog end yd, 1 multiplier)
            char* q = line + 2;
            char* e = nullptr;
            const unsigned params = (unsigned)std::strtoul(q, &e, 10);
            if (e == q) continue;
            Set* set = nullptr;
            for (Set& s : sets_) if (s.params == params) set = &s;
            if (!set) continue;
            q = e;
            const unsigned ch = (unsigned)std::strtoul(q, &e, 10);
            if (e == q || ch > 1) continue;
            q = e;
            const unsigned n = (unsigned)std::strtoul(q, &e, 10);
            if (e == q || !n || n > 16) continue;
            q = e;
            FCurve c;
            for (unsigned k = 0; k < n; ++k) {
                while (*q == '\t' || *q == ' ') ++q;
                const unsigned t = (unsigned)std::strtoul(q, &e, 10);
                if (e == q || *e != ':') { c.n = 0; break; }
                q = e + 1;
                const float v = std::strtof(q, &e);
                if (e == q || !std::isfinite(v)) { c.n = 0; break; }
                q = e;
                c.t[k] = (uint16_t)std::min(t, 2879u);
                c.v[k] = v;
                c.n = (uint8_t)(k + 1);
            }
            if (c.n == n) set->f[ch] = c;
            continue;
        }
        if (line[0] != 'C' || line[1] != '\t') continue;
        char* p = line + 2;
        char* end = nullptr;
        const unsigned params = (unsigned)std::strtoul(p, &end, 10);
        if (end == p) continue;
        Set* set = nullptr;
        for (Set& s : sets_) if (s.params == params) set = &s;
        if (!set) continue;
        p = end;
        const unsigned ch = (unsigned)std::strtoul(p, &end, 10);
        if (end == p) continue;
        p = end;
        const unsigned n = (unsigned)std::strtoul(p, &end, 10);
        if (end == p || !n || n > 16) continue;
        p = end;
        const int slot = ch == 2 ? 0 : ch == 3 ? 1 : ch == 4 ? 2 : ch == 5 ? 3 : ch == 7 ? 4 : ch == 1 ? 5 : ch == 0 ? 6 : -1;   // (0 is the sun, 1 the ambient light)
        if (slot < 0) continue;
        Curve c;
        for (unsigned k = 0; k < n; ++k) {
            while (*p == '\t' || *p == ' ') ++p;
            unsigned t = (unsigned)std::strtoul(p, &end, 10);
            if (end == p || *end != ':') { c.n = 0; break; }
            p = end + 1;
            unsigned rgb = (unsigned)std::strtoul(p, &end, 16);
            if (end == p) { c.n = 0; break; }
            p = end;
            c.t[k] = (uint16_t)std::min(t, 2879u);
            c.rgb[k][0] = (uint8_t)(rgb >> 16);
            c.rgb[k][1] = (uint8_t)(rgb >> 8);
            c.rgb[k][2] = (uint8_t)rgb;
            c.n = (uint8_t)(k + 1);
        }
        if (c.n == n) set->c[slot] = c;
    }
    std::fclose(f);
    return !vols_.empty();
}

bool SkyTable::setWater(const uint8_t* blob, uint32_t size) {
    if (!w3d_water_light_valid(blob, size)) return false;
    W3dWaterLightHeader h;
    std::memcpy(&h, blob, sizeof h);
    const uint8_t* const firstSet = blob + sizeof h;
    const uint8_t* const firstKey = firstSet + (size_t)h.setCount * sizeof(W3dWaterSet);
    for (uint32_t i = 0; i < h.setCount; ++i) {
        W3dWaterSet w;
        std::memcpy(&w, firstSet + (size_t)i * sizeof w, sizeof w);
        for (Set& s : sets_) {
            if (s.params != w.params) continue;
            for (int c = 0; c < W3D_WC_COUNT; ++c) {
                s.waterAlpha[c] = w.alpha[c];
                s.water[c].n = w.keys[c];
                for (int k = 0; k < w.keys[c]; ++k) {
                    W3dWaterKey key;
                    std::memcpy(&key, firstKey + (size_t)(w.firstKey[c] + k) * sizeof key, sizeof key);
                    s.water[c].t[k] = key.time;
                    std::memcpy(s.water[c].rgb[k], key.rgb, 3);
                }
            }
        }
    }
    return true;
}

float SkyTable::Vol::share(float px, float py, float pz) const {
    const float d = ball ? std::hypot(px - x, py - y, pz - z) : std::hypot(px - x, py - y);
    return d <= inner ? 1.0f : d >= outer ? 0.0f : (outer - d) / (outer - inner);
}

uint32_t SkyTable::skyboxAt(float x, float y, float z) const {
    const Vol* pick = nullptr;
    const Vol* global = nullptr;
    for (const Vol& v : vols_) {
        if (v.outer <= 0) { if (!global) global = &v; continue; }
        const float w = v.share(x, y, z);
        if (w >= 0.5f && (!pick || v.outer < pick->outer || (v.outer == pick->outer && v.params < pick->params))) pick = &v;
    }
    const Vol* v = pick ? pick : global;
    const Set* s = v ? find(v->params) : nullptr;
    return s ? s->skybox : 0;
}

bool SkyTable::colors(float x, float y, float z, float hour, Colors* out, float storm) const {
    if (vols_.empty()) return false;
    float hm = std::fmod(hour, 24.0f) * 120.0f;
    if (hm < 0) hm += 2880.0f;
    // the volumes around the spot, smallest first (the most specific; the id breaks ties so the order cannot flicker); each takes its
    // linear weight of what is left, the global volume (no radius) the rest
    struct W { const Vol* v; float w; };
    std::vector<W> near;
    const Vol* global = nullptr;
    for (const Vol& v : vols_) {
        if (v.outer <= 0) { if (!global) global = &v; continue; }
        const float w = v.share(x, y, z);
        if (w > 0) near.push_back({&v, w});
    }
    std::sort(near.begin(), near.end(), [](const W& a, const W& b) {
        if (a.v->outer != b.v->outer) return a.v->outer < b.v->outer;
        return a.v->params < b.v->params;
    });
    Colors acc{};
    float rest = 1.0f;
    bool any = false;
    float wWater = 0, wWaterAlpha = 0;
    float wLight = 0, wFog = 0;   // WoWVita: the light and the fog by their own weights (a set may lack them)
    // one parameter set's values at this hour; false: not a whole sky
    struct One { Rgb c[5], am, di, water[4]; float fe = 0, fs = 0, alpha[4] = {}; bool light = false, fog = false, hasWater = false, hasAlpha = false; };
    auto sampleSet = [&](const Set* s, One& o) {
        if (!s) return false;
        for (int k = 0; k < 5; ++k) if (!s->c[k].sample(hm, &o.c[k])) return false;   // (a set without all five curves is no sky)
        o.light = s->c[5].sample(hm, &o.am) && s->c[6].sample(hm, &o.di);
        float fe, fm;
        if (s->f[0].sample(hm, &fe) && fe > 1.0f) {
            if (!s->f[1].sample(hm, &fm)) fm = 0.25f;
            o.fe = fe;
            o.fs = fe * std::clamp(fm, -1.0f, 0.95f);
            o.fog = true;
        }
        o.hasWater = o.hasAlpha = true;
        for (int k = 0; k < 4; ++k) {
            o.hasWater = s->water[k].sample(hm, &o.water[k]) && o.hasWater;
            o.alpha[k] = s->waterAlpha[k];
            o.hasAlpha = o.hasAlpha && o.alpha[k] >= 0.0f;
        }
        return true;
    };
    auto mixRgb = [](Rgb a, const Rgb& b, float t) { a.r += (b.r - a.r) * t; a.g += (b.g - a.g) * t; a.b += (b.b - a.b) * t; return a; };
    auto add = [&](const Vol* v, float share) {
        One o;
        if (!sampleSet(find(v->params), o)) return;
        One w;   // WoWVita: the storm's set, mixed in by the weather
        if (storm > 0.001f && v->storm && sampleSet(find(v->storm), w)) {
            for (int k = 0; k < 5; ++k) o.c[k] = mixRgb(o.c[k], w.c[k], storm);
            if (o.light && w.light) { o.am = mixRgb(o.am, w.am, storm); o.di = mixRgb(o.di, w.di, storm); }
            if (o.hasWater && w.hasWater) for (int k = 0; k < 4; ++k) o.water[k] = mixRgb(o.water[k], w.water[k], storm);
            if (o.hasAlpha && w.hasAlpha) for (int k = 0; k < 4; ++k) o.alpha[k] += (w.alpha[k] - o.alpha[k]) * storm;
            if (o.fog && w.fog) { o.fe += (w.fe - o.fe) * storm; o.fs += (w.fs - o.fs) * storm; }
        }
        Rgb* dst[5] = {&acc.top, &acc.mid, &acc.band1, &acc.band2, &acc.fog};
        for (int k = 0; k < 5; ++k) { dst[k]->r += o.c[k].r * share; dst[k]->g += o.c[k].g * share; dst[k]->b += o.c[k].b * share; }
        if (o.light) {
            acc.ambient.r += o.am.r * share; acc.ambient.g += o.am.g * share; acc.ambient.b += o.am.b * share;
            acc.diffuse.r += o.di.r * share; acc.diffuse.g += o.di.g * share; acc.diffuse.b += o.di.b * share;
            wLight += share;
        }
        if (o.fog) { acc.fogEnd += o.fe * share; acc.fogStart += o.fs * share; wFog += share; }
        if (o.hasWater) {
            for (int k = 0; k < 4; ++k) { acc.water[k].r += o.water[k].r * share; acc.water[k].g += o.water[k].g * share; acc.water[k].b += o.water[k].b * share; }
            wWater += share;
        }
        if (o.hasAlpha) { for (int k = 0; k < 4; ++k) acc.waterAlpha[k] += o.alpha[k] * share; wWaterAlpha += share; }
        rest -= share;
        any = true;
    };
    for (const W& w : near) {
        if (rest <= 0.001f) break;
        add(w.v, rest * w.w);
    }
    if (global && rest > 0.001f) add(global, rest);
    if (!any) return false;
    if (rest > 0.001f) {   // no global light and the zones did not cover everything: scale up what there is
        const float k = 1.0f / (1.0f - rest);
        Rgb* dst[5] = {&acc.top, &acc.mid, &acc.band1, &acc.band2, &acc.fog};
        for (Rgb* d : dst) { d->r *= k; d->g *= k; d->b *= k; }
    }
    if (wLight > 0.001f) {
        const float k = 1.0f / wLight;
        acc.ambient.r *= k; acc.ambient.g *= k; acc.ambient.b *= k;
        acc.diffuse.r *= k; acc.diffuse.g *= k; acc.diffuse.b *= k;
        acc.haveLight = true;
    }
    if (wWater > 0.001f) {
        for (Rgb& c : acc.water) { c.r /= wWater; c.g /= wWater; c.b /= wWater; }
        acc.haveWater = true;
    }
    if (wWaterAlpha > 0.001f) {
        for (float& a : acc.waterAlpha) a /= wWaterAlpha;
        acc.haveWaterAlpha = true;
    }
    if (wFog > 0.001f) { acc.fogEnd /= wFog; acc.fogStart /= wFog; acc.haveFog = true; }
    *out = acc;
    return true;
}

bool SkyTable::noonReference(Rgb* ambient, Rgb* diffuse) const {
    const Vol* g = nullptr;
    for (const Vol& v : vols_) if (v.outer <= 0) { g = &v; break; }
    if (!g) for (const Vol& v : vols_) if (!g || v.outer > g->outer) g = &v;   // (no global: the widest)
    const Set* s = g ? find(g->params) : nullptr;
    if (!s) return false;
    return s->c[5].sample(1440.0f, ambient) && s->c[6].sample(1440.0f, diffuse);
}

static Body arcAt(float hour, float* elDeg) {
    const float a = (hour - 6.0f) / 12.0f * 3.14159265f;
    const float sa = std::sin(a);
    float x = -0.3f * sa, y = -std::cos(a), z = 0.9f * sa;
    const float l = std::sqrt(x * x + y * y + z * z);
    Body b;
    b.dir[0] = x / l; b.dir[1] = y / l; b.dir[2] = z / l;
    *elDeg = std::asin(std::clamp(b.dir[2], -1.0f, 1.0f)) * 57.2957795f;
    b.strength = std::clamp((*elDeg + 2.0f) / 8.0f, 0.0f, 1.0f);
    return b;
}

Body sun(float hour) {
    float el;
    return arcAt(hour, &el);
}

Body moon(float hour) {
    float el, sunEl;
    arcAt(hour, &sunEl);
    Body b = arcAt(hour + 12.0f, &el);
    const float day = std::clamp((sunEl + 6.0f) / 12.0f, 0.0f, 1.0f);   // (the moon is still there at dawn, just faint)
    b.strength *= 1.0f - 0.75f * day;
    return b;
}

float nightGlow(float hour) {
    const float h = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    if (h >= 12.0f) return std::clamp(h - 19.5f, 0.0f, 1.0f);
    return std::clamp(6.5f - h, 0.0f, 1.0f);
}

Rgb ghostGrade(const Rgb& c, float amount) {
    const float a = std::clamp(amount, 0.0f, 1.0f);
    const float grey = 0.30f * c.r + 0.59f * c.g + 0.11f * c.b;
    const float t = 0.85f * a, dark = 1.0f - 0.25f * a;
    Rgb o;
    o.r = std::clamp((c.r + (grey - c.r) * t) * dark, 0.0f, 255.0f);
    o.g = std::clamp((c.g + (grey - c.g) * t) * dark + 4.0f * a, 0.0f, 255.0f);
    o.b = std::clamp((c.b + (grey - c.b) * t) * dark + 12.0f * a, 0.0f, 255.0f);
    return o;
}

}  // namespace sky
