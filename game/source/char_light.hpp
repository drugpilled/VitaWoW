#pragma once
// The light on a character, a creature or an object, as the original's: whatever stands on a building's floor takes the baked colour
// of that floor right under it, the same from all sides; everything else takes the zone's ambient and sun. Beside a door the floor
// itself is a blend of the two (the vertex alpha, converter wmo_light.hpp), and so is what stands on it. The building's lamps
// (MOLT) light nothing by themselves: their light is in the floor's colours already.
// Pure arithmetic over a model's own mesh (no streamer, no GPU), so it runs on the host.
#include <math.h>
#include <stdint.h>

#include <algorithm>
#include <vector>

#include "w3d_format.h"

namespace charlight {

// The box of each run of triangles of a mesh, so that a look at the floor touches a few dozen triangles of a hall's thousands.
struct TriRun {
    static constexpr uint32_t kTris = 32;
    uint32_t first = 0, count = 0;   // into the index buffer
    float lo[3], hi[3];
};

inline void vertexAt(const W3dModelHeader& h, const W3dModelVertex& v, float out[3]) {
    out[0] = v.x * h.posScale[0] + h.posOffset[0];
    out[1] = v.y * h.posScale[1] + h.posOffset[1];
    out[2] = v.z * h.posScale[2] + h.posOffset[2];
}

// The full-detail triangles of a building group's parts (`blob` is a checked MODL entry of `size` bytes).
inline std::vector<TriRun> buildRuns(const uint8_t* blob, uint32_t size) {
    std::vector<TriRun> out;
    const W3dModelHeader& h = *(const W3dModelHeader*)blob;
    if ((uint64_t)h.offVertices + (uint64_t)h.vertexCount * sizeof(W3dModelVertex) > size ||
        (uint64_t)h.offIndices + (uint64_t)h.indexCount * 2 > size ||
        (uint64_t)h.offSubmeshes + (uint64_t)h.submeshCount * sizeof(W3dSubmesh) > size) return out;
    const W3dSubmesh* subs = (const W3dSubmesh*)(blob + h.offSubmeshes);
    const W3dModelVertex* v = (const W3dModelVertex*)(blob + h.offVertices);
    const uint16_t* idx = (const uint16_t*)(blob + h.offIndices);
    for (uint32_t s = 0; s < h.submeshCount; ++s) {
        if ((uint64_t)subs[s].firstIndex + subs[s].indexCount > h.indexCount) continue;
        for (uint32_t at = 0; at + 2 < subs[s].indexCount; at += TriRun::kTris * 3) {
            TriRun r;
            r.first = subs[s].firstIndex + at;
            r.count = std::min(TriRun::kTris * 3, (subs[s].indexCount - at) / 3 * 3);
            for (int k = 0; k < 3; ++k) { r.lo[k] = 1e30f; r.hi[k] = -1e30f; }
            for (uint32_t i = r.first; i < r.first + r.count; ++i) {
                if (idx[i] >= h.vertexCount) { r.count = 0; break; }
                float p[3];
                vertexAt(h, v[idx[i]], p);
                for (int k = 0; k < 3; ++k) { r.lo[k] = std::min(r.lo[k], p[k]); r.hi[k] = std::max(r.hi[k], p[k]); }
            }
            if (r.count) out.push_back(r);
        }
    }
    return out;
}

// The highest triangle under p (model space) no more than `below` under it, and its colour there: r, g, b = the baked light, a = how
// much of the outdoor light it takes instead (0..1). A mesh without colours (colours == null) is outdoors: a = 1.
inline bool floorUnder(const uint8_t* blob, const std::vector<TriRun>& runs, const uint8_t* colours, const float p[3], float below,
                       float rgba[4], float* z) {
    const W3dModelHeader& h = *(const W3dModelHeader*)blob;
    const W3dModelVertex* v = (const W3dModelVertex*)(blob + h.offVertices);
    const uint16_t* idx = (const uint16_t*)(blob + h.offIndices);
    float best = p[2] - below;
    bool hit = false;
    for (const TriRun& r : runs) {
        if (p[0] < r.lo[0] || p[0] > r.hi[0] || p[1] < r.lo[1] || p[1] > r.hi[1] || r.lo[2] > p[2] || r.hi[2] < best) continue;
        for (uint32_t i = r.first; i < r.first + r.count; i += 3) {
            float a[3], b[3], c[3];
            vertexAt(h, v[idx[i]], a); vertexAt(h, v[idx[i + 1]], b); vertexAt(h, v[idx[i + 2]], c);
            const float d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
            if (fabsf(d) < 1e-6f) continue;   // (a wall)
            const float wb = ((p[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (p[1] - a[1])) / d;
            const float wc = ((b[0] - a[0]) * (p[1] - a[1]) - (p[0] - a[0]) * (b[1] - a[1])) / d;
            const float wa = 1.0f - wb - wc;
            if (wa < -1e-3f || wb < -1e-3f || wc < -1e-3f) continue;
            const float at = wa * a[2] + wb * b[2] + wc * c[2];
            if (at > p[2] || at < best) continue;
            best = at;
            hit = true;
            for (int k = 0; k < 4; ++k) {
                if (!colours) { rgba[k] = 1.0f; continue; }
                const float q = (wa * colours[idx[i] * 4u + k] + wb * colours[idx[i + 1] * 4u + k] + wc * colours[idx[i + 2] * 4u + k]) / 255.0f;
                rgba[k] = q < 0.0f ? 0.0f : q > 1.0f ? 1.0f : q;
            }
        }
    }
    if (hit) *z = best;
    return hit;
}

// Moves the shown light toward the one of the floor, so that a step over an edge does not pop. The outdoors (a = 1) has no colour of
// its own: on the way in the room's is taken at once (it does not show yet), on the way out the last one stays.
inline void approach(float shown[4], const float target[4], float step) {
    if (shown[3] >= 1.0f) for (int k = 0; k < 3; ++k) shown[k] = target[k];
    for (int k = target[3] >= 1.0f ? 3 : 0; k < 4; ++k) {
        const float d = target[k] - shown[k];
        shown[k] += d > step ? step : d < -step ? -step : d;
    }
}

}  // namespace charlight
