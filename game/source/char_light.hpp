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

// The triangles of a mesh that something can stand on, put in order by where they lie and boxed in small runs, so that a look at the
// floor touches a few dozen of a hall's thousands.
struct TriRun {
    static constexpr uint32_t kTris = 16;
    uint32_t first = 0, count = 0;   // into FloorMesh::tris
    float lo[3], hi[3];
};
struct FloorMesh {
    std::vector<uint32_t> tris;      // where the triangle starts in the index buffer
    std::vector<TriRun> runs;
    bool built = false;
};

constexpr float kUpright = 1e-6f;   // twice the area seen from above of a triangle that counts as a wall

inline void vertexAt(const W3dModelHeader& h, const W3dModelVertex& v, float out[3]) {
    out[0] = v.x * h.posScale[0] + h.posOffset[0];
    out[1] = v.y * h.posScale[1] + h.posOffset[1];
    out[2] = v.z * h.posScale[2] + h.posOffset[2];
}

// The full-detail triangles of a building group's parts (`blob` is a checked MODL entry of `size` bytes), without its upright walls.
inline FloorMesh buildFloor(const uint8_t* blob, uint32_t size) {
    FloorMesh out;
    out.built = true;
    const W3dModelHeader& h = *(const W3dModelHeader*)blob;
    if ((uint64_t)h.offVertices + (uint64_t)h.vertexCount * sizeof(W3dModelVertex) > size ||
        (uint64_t)h.offIndices + (uint64_t)h.indexCount * 2 > size ||
        (uint64_t)h.offSubmeshes + (uint64_t)h.submeshCount * sizeof(W3dSubmesh) > size) return out;
    const W3dSubmesh* subs = (const W3dSubmesh*)(blob + h.offSubmeshes);
    const W3dModelVertex* v = (const W3dModelVertex*)(blob + h.offVertices);
    const uint16_t* idx = (const uint16_t*)(blob + h.offIndices);
    struct Tri { float lo[3], hi[3]; uint32_t at; };
    std::vector<Tri> all;
    for (uint32_t s = 0; s < h.submeshCount; ++s) {
        if ((uint64_t)subs[s].firstIndex + subs[s].indexCount > h.indexCount) continue;
        for (uint32_t at = subs[s].firstIndex; at + 2 < subs[s].firstIndex + subs[s].indexCount; at += 3) {
            if (idx[at] >= h.vertexCount || idx[at + 1] >= h.vertexCount || idx[at + 2] >= h.vertexCount) continue;
            float p[3][3];
            for (int k = 0; k < 3; ++k) vertexAt(h, v[idx[at + k]], p[k]);
            if (fabsf((p[1][0] - p[0][0]) * (p[2][1] - p[0][1]) - (p[2][0] - p[0][0]) * (p[1][1] - p[0][1])) < kUpright) continue;
            Tri t;
            t.at = at;
            for (int k = 0; k < 3; ++k) {
                t.lo[k] = std::min({p[0][k], p[1][k], p[2][k]});
                t.hi[k] = std::max({p[0][k], p[1][k], p[2][k]});
            }
            all.push_back(t);
        }
    }
    // halves along the longer side of what is left, down to runs
    const auto cut = [&](const auto& self, size_t a, size_t b) -> void {
        TriRun r;
        for (int k = 0; k < 3; ++k) { r.lo[k] = 1e30f; r.hi[k] = -1e30f; }
        for (size_t i = a; i < b; ++i)
            for (int k = 0; k < 3; ++k) { r.lo[k] = std::min(r.lo[k], all[i].lo[k]); r.hi[k] = std::max(r.hi[k], all[i].hi[k]); }
        if (b - a <= TriRun::kTris) {
            r.first = (uint32_t)a;
            r.count = (uint32_t)(b - a);
            if (r.count) out.runs.push_back(r);
            return;
        }
        int k = 0;
        for (int q = 1; q < 3; ++q) if (r.hi[q] - r.lo[q] > r.hi[k] - r.lo[k]) k = q;
        const size_t mid = a + ((b - a) / 2 + TriRun::kTris - 1) / TriRun::kTris * TriRun::kTris;   // (full runs)
        std::nth_element(all.begin() + (ptrdiff_t)a, all.begin() + (ptrdiff_t)mid, all.begin() + (ptrdiff_t)b,
                         [k](const Tri& x, const Tri& y) { return x.lo[k] + x.hi[k] < y.lo[k] + y.hi[k]; });
        self(self, a, mid);
        self(self, mid, b);
    };
    cut(cut, 0, all.size());
    out.tris.reserve(all.size());
    for (const Tri& t : all) out.tris.push_back(t.at);
    return out;
}

// The highest triangle under p (model space) no more than `below` under it, and its colour there: r, g, b = the baked light, a = how
// much of the outdoor light it takes instead (0..1). A mesh without colours (colours == null) is outdoors: a = 1.
inline bool floorUnder(const uint8_t* blob, const FloorMesh& floor, const uint8_t* colours, const float p[3], float below,
                       float rgba[4], float* z) {
    const W3dModelHeader& h = *(const W3dModelHeader*)blob;
    const W3dModelVertex* v = (const W3dModelVertex*)(blob + h.offVertices);
    const uint16_t* idx = (const uint16_t*)(blob + h.offIndices);
    float best = p[2] - below;
    bool hit = false;
    for (const TriRun& r : floor.runs) {
        if (p[0] < r.lo[0] || p[0] > r.hi[0] || p[1] < r.lo[1] || p[1] > r.hi[1] || r.lo[2] > p[2] || r.hi[2] < best) continue;
        for (uint32_t n = r.first; n < r.first + r.count; ++n) {
            const uint32_t i = floor.tris[n];
            float a[3], b[3], c[3];
            vertexAt(h, v[idx[i]], a); vertexAt(h, v[idx[i + 1]], b); vertexAt(h, v[idx[i + 2]], c);
            const float d = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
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
