#pragma once
// Phase 5 (character lighting), stage 5.03-5.06 core: which local lights reach a moving object and what they do to its colour.
// Pure arithmetic over a caller-supplied candidate list (no catalog, no GPU), so it runs on the host. The caller gathers
// candidates (the catalog's active lights near the object) and decides when to re-run it (cache / stagger, 5.10-5.11).
#include <stddef.h>
#include <stdint.h>
#include <math.h>

struct CharLightCandidate {
    float pos[3];
    float rgb[3];          // 0..1
    float intensity;       // MOLT intensity (1 = a normal lamp)
    float attStart, attEnd;   // full strength up to attStart, none from attEnd (yd)
};

struct CharLightConfig {
    int maxLights = 4;          // 5.06: how many lights shape one object
    float maxReach = 40.0f;     // never look past this, whatever a light's own attenuation says (yd)
    float strengthCap = 1.0f;   // 1 = a lamp right next to the object tints it fully
};

struct CharLightResult {
    float tint[3] = {1, 1, 1};   // multiplies the object's lit colour (white = no local light near)
    float strength = 0;          // 0..1: how much local light there is (0 = none: use the world lighting alone)
    int used = 0;                // lights that contributed
};

// 5.04: 1 inside attStart, 0 from attEnd, linear between; a light with no usable range (end <= start) is a hard edge at attStart.
static inline float charLightFalloff(float dist, float attStart, float attEnd) {
    if (!(attEnd > 0.0f) || !(dist == dist)) return 0.0f;
    if (attEnd <= attStart) return dist <= attStart ? 1.0f : 0.0f;
    if (dist <= attStart) return 1.0f;
    if (dist >= attEnd) return 0.0f;
    return (attEnd - dist) / (attEnd - attStart);
}

// 5.05: rank by influence = falloff * intensity (capped), keep the strongest maxLights, blend their colours by influence.
// tint = (1 - s) + s * c: s = summed influence (capped), c = the influence-weighted colour scaled so its brightest channel is 1,
// so a warm lamp warms the object without darkening it.
static inline CharLightResult charLightEvaluate(const float pos[3], const CharLightCandidate* c, size_t n, const CharLightConfig& cfg) {
    CharLightResult r;
    const int kMax = 8;
    int want = cfg.maxLights < 1 ? 1 : cfg.maxLights > kMax ? kMax : cfg.maxLights;
    float w[kMax]; int idx[kMax]; int have = 0;
    for (size_t i = 0; i < n; ++i) {
        const float dx = c[i].pos[0] - pos[0], dy = c[i].pos[1] - pos[1], dz = c[i].pos[2] - pos[2];
        const float d = sqrtf(dx * dx + dy * dy + dz * dz);
        if (d > cfg.maxReach) continue;
        float inten = c[i].intensity; inten = inten < 0 ? 0 : inten > 1 ? 1 : inten;
        const float infl = charLightFalloff(d, c[i].attStart, c[i].attEnd) * inten;
        if (!(infl > 0.0f)) continue;
        int at = have;
        if (have < want) ++have;
        else if (infl <= w[want - 1]) continue;
        else at = want - 1;
        for (; at > 0 && w[at - 1] < infl; --at) { w[at] = w[at - 1]; idx[at] = idx[at - 1]; }
        w[at] = infl; idx[at] = (int)i;
    }
    if (!have) return r;
    float sum = 0, col[3] = {0, 0, 0};
    for (int k = 0; k < have; ++k) { sum += w[k]; for (int j = 0; j < 3; ++j) col[j] += w[k] * c[idx[k]].rgb[j]; }
    float mx = col[0] > col[1] ? col[0] : col[1]; if (col[2] > mx) mx = col[2];
    if (!(mx > 0.0f)) return r;
    const float cap = cfg.strengthCap < 0 ? 0 : cfg.strengthCap > 1 ? 1 : cfg.strengthCap;
    const float s = (sum > 1.0f ? 1.0f : sum) * cap;
    for (int j = 0; j < 3; ++j) r.tint[j] = (1.0f - s) + s * (col[j] / mx);
    r.strength = s; r.used = have;
    return r;
}

// 5.12: move the shown tint toward the target by at most `step` per call (0..1 of the full range), so a light switching in or out
// while the object walks past does not pop.
static inline void charLightSmooth(float shown[3], const float target[3], float step) {
    for (int j = 0; j < 3; ++j) {
        const float d = target[j] - shown[j];
        shown[j] += d > step ? step : d < -step ? -step : d;
    }
}
