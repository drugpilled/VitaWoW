#pragma once
#include "../../common/w3d_character.h"
#include <algorithm>
#include <cmath>

// Undead female meshes carry the trousers (upper legs) in geoset group 11,
// while the generic selector picks group 13, which on this model has no
// thigh geometry: the character renders with a gap between pelvis and knees.
// The earlier repair only swapped when UV-atlas coverage heuristics said the
// selected mesh was missing upper-leg triangles; on device that gate did not
// fire (body/pelvis triangles in the same atlas region, or the group-11
// submesh not matching the assumed atlas region/texture kind), so the legs
// stayed missing. This call site is undead-female only, so be deterministic:
// when the model supplies a nondegenerate group-11 mesh, it is the trousers.
// Never enable two competing trousers meshes; a robe keeps its kilt and only
// gains the group-11 mesh underneath when the kilt itself has no geometry.
namespace character_legs {
inline uint16_t repair(const W3dCreatureHeader& h, const uint8_t* blob, const W3dEquipGeo& eq,
                       uint16_t* selected, uint16_t& count, unsigned cap) {
    if (!blob) return 0;
    const auto* subs = reinterpret_cast<const W3dSkinSubmesh*>(blob + h.offSubmeshes);
    const auto* verts = reinterpret_cast<const W3dSkinVertex*>(blob + h.offVertices);
    const auto* indices = reinterpret_cast<const uint16_t*>(blob + h.offIndices);
    // Real triangle area per lateral half, no UV or texture-kind assumptions:
    // a candidate must be an actual two-legged mesh, not a degenerate stub.
    struct Coverage { float side[2]{}; };
    Coverage group11[100]{}, selected13{};
    auto accumulate = [&](Coverage& out, const W3dSkinSubmesh& sm) {
        if (uint64_t(sm.firstIndex) + sm.indexCount > h.indexCount) return;
        for (uint32_t i = 0; i + 2 < sm.indexCount; i += 3) {
            const uint16_t a = indices[sm.firstIndex + i], b = indices[sm.firstIndex + i + 1],
                           c = indices[sm.firstIndex + i + 2];
            if (a >= h.vertexCount || b >= h.vertexCount || c >= h.vertexCount) continue;
            const auto& u = verts[a]; const auto& v = verts[b]; const auto& w = verts[c];
            const float ax = (float(v.x) - u.x) * h.posScale[0], ay = (float(v.y) - u.y) * h.posScale[1],
                        az = (float(v.z) - u.z) * h.posScale[2];
            const float bx = (float(w.x) - u.x) * h.posScale[0], by = (float(w.y) - u.y) * h.posScale[1],
                        bz = (float(w.z) - u.z) * h.posScale[2];
            const float area = std::hypot(std::hypot(ay * bz - az * by, az * bx - ax * bz), ax * by - ay * bx);
            const float lateral = (float(u.y) + v.y + w.y) / 3 * h.posScale[1] + h.posOffset[1];
            if (std::isfinite(area)) out.side[lateral >= 0] += area;
        }
    };
    for (uint32_t i = 0; i < h.submeshCount; ++i) {
        const auto& sm = subs[i];
        if (sm.geoset / 100 == 11 && sm.geoset % 100) accumulate(group11[sm.geoset % 100], sm);
        if (sm.geoset / 100 == 13 && w3d_geoset_has(selected, count, sm.geoset)) accumulate(selected13, sm);
    }
    unsigned best = 0;
    float bestScore = 0;
    for (unsigned i = 1; i < 100; ++i) {
        const auto& c = group11[i];
        if (c.side[0] < 0.001f || c.side[1] < 0.001f) continue;   // both legs must be represented
        const float score = c.side[0] + c.side[1];
        if (i == unsigned(1 + eq.legs)) { best = i; break; }       // the equipped trousers variant
        if (score > bestScore) { best = i; bestScore = score; }
    }
    if (!best) return 0;
    const uint16_t id = uint16_t(1100 + best);
    if (w3d_geoset_has(selected, count, id)) return 0;
    if (eq.robe) {
        // Keep an authored robe kilt that actually has geometry; only fill in
        // underneath when the selected kilt mesh is empty/degenerate.
        if (selected13.side[0] >= 0.001f && selected13.side[1] >= 0.001f) return 0;
        if (count >= cap) return 0;
        selected[count++] = id;
        std::sort(selected, selected + count);
        return id;
    }
    unsigned n = 0;
    for (unsigned i = 0; i < count; ++i)
        if (selected[i] / 100 != 13 && selected[i] / 100 != 11) selected[n++] = selected[i];
    if (n >= cap) return 0;
    selected[n++] = id;
    std::sort(selected, selected + n);
    count = uint16_t(n);
    return id;
}
}
