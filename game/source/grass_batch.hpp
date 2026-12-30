// grass_batch.hpp - the frame's grass clumps gathered into one vertex and one index buffer (pure maths, PC-tested).
//
// Every clump was its own draw call (its matrix, its opacity): 160 to 300 a frame in grassy places. The clumps that are drawn this
// frame are turned, scaled and placed on the CPU into shared buffers instead, and those with the same texture, part flags and opacity
// step go out in one call. A clump's own fade (with distance, or its patch appearing) is rounded to one of kLevels steps.
#pragma once
#include <math.h>
#include <stdint.h>

#include <algorithm>
#include <tuple>
#include <vector>

#include "static_batch.hpp"
#include "w3d_format.h"

namespace gbatch {

constexpr int kLevels = 16;                    // opacity steps; kLevels = solid
constexpr float kUnit = 1.0f / 128.0f;         // yards per position unit around the batch origin (+-256 yd)

// The opacity step of a fade (0..1); 0 = not worth drawing (below the alpha test of the fading draws).
inline int levelOf(float fade) {
    const int l = (int)(fade * kLevels + 0.5f);
    return l < 0 ? 0 : l > kLevels ? kLevels : l;
}

// Can the model's clumps be gathered? (what static batches take, nothing that glows at night, texture coordinates that fit)
inline bool eligible(const uint8_t* blob, uint32_t size) {
    if (!sbatch::eligibleModel(blob, size)) return false;
    const W3dModelHeader* h = (const W3dModelHeader*)blob;
    const W3dSubmesh* s = (const W3dSubmesh*)(blob + h->offSubmeshes);
    for (uint32_t i = 0; i < h->submeshCount; ++i)
        if (s[i].flags & W3D_SUBF_NIGHTGLOW) return false;
    const float k = w3d_model_uv_scale(h) / W3D_MODEL_UV_SCALE;
    if (k == 1.0f) return true;
    const W3dModelVertex* v = (const W3dModelVertex*)(blob + h->offVertices);
    for (uint32_t i = 0; i < h->vertexCount; ++i)
        if (fabsf(v[i].u * k) > 32767.0f || fabsf(v[i].v * k) > 32767.0f) return false;
    return true;
}

struct Draw {
    uintptr_t tex;                 // the caller's texture identity (0: none)
    uint8_t blend, flags, level;   // W3dSubmesh blend / flags; opacity step 1..kLevels
    uint32_t first, count;         // indices
};

class Builder {
public:
    void begin(const float origin[3], uint32_t maxVerts, uint32_t maxIdx) {
        for (int k = 0; k < 3; ++k) origin_[k] = origin[k];
        maxV_ = std::min(maxVerts, 65536u);
        maxI_ = maxIdx;
        nv_ = ni_ = 0;
        parts_.clear();
        clumps_.clear();
    }

    // One clump (an eligible() model). texKeys: per submesh. c, s: cosine and sine of its turn about the vertical.
    // false: no room left (nothing of the clump was taken).
    bool add(const uint8_t* blob, const uintptr_t* texKeys, const float pos[3], float c, float s, float scale, int level) {
        const W3dModelHeader* h = (const W3dModelHeader*)blob;
        const W3dSubmesh* subs = (const W3dSubmesh*)(blob + h->offSubmeshes);
        const uint16_t* mi = (const uint16_t*)(blob + h->offIndices);
        const size_t mark = parts_.size();
        uint32_t nv = 0, ni = 0;
        for (uint32_t i = 0; i < h->submeshCount; ++i) {
            const W3dSubmesh& sm = subs[i];
            if (!sm.indexCount) continue;
            uint32_t lo = 0xFFFFFFFFu, hi = 0;
            for (uint32_t k = sm.firstIndex; k < sm.firstIndex + sm.indexCount; ++k) {
                lo = std::min<uint32_t>(lo, mi[k]);
                hi = std::max<uint32_t>(hi, mi[k]);
            }
            if (hi >= h->vertexCount) continue;
            parts_.push_back({sm.tex == W3D_NO_TEXTURE ? 0 : texKeys[i], sm.blend,
                              (uint8_t)(sm.flags & (W3D_SUBF_TWO_SIDED | W3D_SUBF_UNLIT | W3D_SUBF_NOFOG)), (uint8_t)level,
                              (uint32_t)clumps_.size(), sm.firstIndex, sm.indexCount, lo, hi - lo + 1});
            nv += hi - lo + 1;
            ni += sm.indexCount;
        }
        if (nv_ + nv > maxV_ || ni_ + ni > maxI_) {
            parts_.resize(mark);
            return false;
        }
        nv_ += nv;
        ni_ += ni;
        clumps_.push_back({blob, {pos[0] - origin_[0], pos[1] - origin_[1], pos[2] - origin_[2]}, c, s, scale});
        return true;
    }

    uint32_t verts() const { return nv_; }
    uint32_t indices() const { return ni_; }

    // Writes the buffers (room for verts() / indices()) and the draw list: solid ones first, then by texture.
    void finish(W3dModelVertex* v, uint16_t* idx, std::vector<Draw>& out) {
        out.clear();
        std::stable_sort(parts_.begin(), parts_.end(), [](const Part& a, const Part& b) {
            const bool sa = a.level == kLevels, sb = b.level == kLevels;
            if (sa != sb) return sa;
            return std::tie(a.tex, a.blend, a.flags, a.level) < std::tie(b.tex, b.blend, b.flags, b.level);
        });
        uint32_t at = 0, ai = 0;
        for (const Part& p : parts_) {
            const Clump& cl = clumps_[p.clump];
            const W3dModelHeader* h = (const W3dModelHeader*)cl.blob;
            const W3dModelVertex* mv = (const W3dModelVertex*)(cl.blob + h->offVertices) + p.lo;
            const uint16_t* mi = (const uint16_t*)(cl.blob + h->offIndices);
            const float uvk = w3d_model_uv_scale(h) / W3D_MODEL_UV_SCALE;
            const float inv = cl.scale / kUnit;
            const float sx = h->posScale[0] * inv, sy = h->posScale[1] * inv, sz = h->posScale[2] * inv;
            const float ox = h->posOffset[0] * inv, oy = h->posOffset[1] * inv, oz = h->posOffset[2] * inv;
            const float px = cl.rel[0] / kUnit, py = cl.rel[1] / kUnit, pz = cl.rel[2] / kUnit;
            for (uint32_t i = 0; i < p.nv; ++i) {
                const W3dModelVertex& q = mv[i];
                const float x = q.x * sx + ox, y = q.y * sy + oy, z = q.z * sz + oz;
                W3dModelVertex& o = v[at + i];
                o.x = near16(cl.c * x - cl.s * y + px);
                o.y = near16(cl.s * x + cl.c * y + py);
                o.z = near16(z + pz);
                o.w = 0;
                o.nx = near8(cl.c * q.nx - cl.s * q.ny);
                o.ny = near8(cl.s * q.nx + cl.c * q.ny);
                o.nz = q.nz;
                o.pad = 0;
                o.u = uvk == 1.0f ? q.u : near16(q.u * uvk);
                o.v = uvk == 1.0f ? q.v : near16(q.v * uvk);
            }
            if (out.empty() || out.back().tex != p.tex || out.back().blend != p.blend || out.back().flags != p.flags ||
                out.back().level != p.level)
                out.push_back({p.tex, p.blend, p.flags, p.level, ai, 0});
            for (uint32_t k = 0; k < p.count; ++k) idx[ai + k] = (uint16_t)(at + mi[p.first + k] - p.lo);
            ai += p.count;
            out.back().count += p.count;
            at += p.nv;
        }
    }

private:
    struct Part { uintptr_t tex; uint8_t blend, flags, level; uint32_t clump, first, count, lo, nv; };
    struct Clump { const uint8_t* blob; float rel[3]; float c, s, scale; };
    static int16_t near16(float f) {
        f = f < -32767.0f ? -32767.0f : f > 32767.0f ? 32767.0f : f;
        return (int16_t)(f < 0 ? f - 0.5f : f + 0.5f);
    }
    static int8_t near8(float f) {
        f = f < -127.0f ? -127.0f : f > 127.0f ? 127.0f : f;
        return (int8_t)(f < 0 ? f - 0.5f : f + 0.5f);
    }
    float origin_[3] = {0, 0, 0};
    uint32_t maxV_ = 0, maxI_ = 0, nv_ = 0, ni_ = 0;
    std::vector<Part> parts_;
    std::vector<Clump> clumps_;
};

}  // namespace gbatch
