#pragma once
#include "w3d_format.h"
#include "w3d_sun.h"
#include <cmath>
#include <vector>
#include <cstddef>
#include <cstdint>

namespace draws {
struct Range {
    uint32_t first, count;
    // Never join across a hole, a partial triangle, or a large driver submission.
    bool append(Range r) {
        if (!count || !r.count || count % 3 || r.count % 3 || count > 65535 ||
            r.count > 65535 - count || r.first < first || r.first - first != count) return false;
        count += r.count;
        return true;
    }
};

inline Range select(const W3dSubmesh& sm, const W3dSubLod* lods, unsigned i, unsigned level) {
    if (lods)
        for (unsigned k = level; k; --k)
            if (lods[i].indexCount[k-1]) return {lods[i].firstIndex[k-1], lods[i].indexCount[k-1]};
    return {sm.firstIndex, sm.indexCount};
}

inline bool blended(uint8_t blend) { return blend == W3D_BLEND_ALPHA || blend == W3D_BLEND_ADD; }

// Bounds for static models in each pass. A mixed group of fading and solid
// instances still visits the original interleaved order in the alpha pass.
struct Passes {
    uint32_t first[2] = {UINT32_MAX, UINT32_MAX}, end[2] = {};
    void add(uint32_t i, const W3dSubmesh& sm) {
        const int p = blended(sm.blend);
        if (first[p] == UINT32_MAX) first[p] = i;
        end[p] = i+1;
    }
    Range span(bool alpha, size_t fading, size_t visible, uint32_t total) const {
        if (!visible || (!alpha && fading == visible)) return {0,0};
        if (alpha && fading) return {0,total};
        if (!end[alpha]) return {0,0};
        return {first[alpha],end[alpha]-first[alpha]};
    }
};

// Only a single visible, static instance may combine adjacent pieces.
// Otherwise merging would reorder instances or bypass per-piece animation.
inline Range combine(const W3dSubmesh* sm, const W3dSubLod* lods, uint32_t& i,
                     uint32_t end, unsigned level) {
    const auto& a = sm[i];
    Range r = select(a,lods,i,level);
    while (i+1 < end) {
        const auto& b = sm[i+1];
        if (a.tex != b.tex || a.blend != b.blend || a.flags != b.flags ||
            !r.append(select(b,lods,i+1,level))) break;
        ++i;
    }
    return r;
}

// Static buildings have immutable geometry. Keep indices, never texture
// pointers: streaming can release textures while a model is still referenced.
struct CityPlan {
    struct Command { uint32_t part, joined; Range range; };
    struct Slice { uint32_t first, count; };
    std::vector<Command> commands;
    uint32_t ends[2*(W3D_MODEL_LODS+1)]{};
    void build(const W3dSubmesh* parts, const W3dSubLod* lods, uint32_t n) {
        commands.clear();
        const unsigned levels = lods ? W3D_MODEL_LODS+1 : 1;
        commands.reserve(size_t(n)*levels);
        for (unsigned level=0; level<levels; ++level) {
            for (unsigned alpha=0; alpha<2; ++alpha) {
                for (uint32_t i=0; i<n; ++i) {
                    if (blended(parts[i].blend) != bool(alpha)) continue;
                    const uint32_t start = i;
                    const Range range = alpha ? select(parts[i],lods,i,level)
                                              : combine(parts,lods,i,n,level);
                    commands.push_back({start,i-start,range});
                }
                ends[2*level+alpha] = uint32_t(commands.size());
            }
        }
    }
    Slice slice(unsigned level, bool alpha) const {
        const unsigned k = level*2 + alpha;
        const uint32_t first = k ? ends[k-1] : 0;
        return {first,ends[k]-first};
    }
};

// Grass already uses exactly 256 yaw angles. Keep their original values
// for effects as well as the matrix coefficients and inverse-rotated sun.
struct GrassYaw {
    float angle, c, s, light[3];
    template<class Matrix> void rotate(Matrix& m) const {
        for (int i=0; i<4; ++i) {
            auto& row = m.r[i];
            const float x = row.x*c + row.y*s;
            row.y = row.y*c - row.x*s;
            row.x = x;
        }
    }
};
inline const GrassYaw& grassYaw(uint8_t index) {
    struct Table {
        GrassYaw entries[256];
        Table() {
            for (int i=0; i<256; ++i) {
                auto& e = entries[i];
                e.angle = float(i)*(6.2831853f/256.0f);
                e.c = std::cos(e.angle);
                e.s = std::sin(e.angle);
                e.light[0] = e.c*W3D_SUN_X + e.s*W3D_SUN_Y;
                e.light[1] = e.c*W3D_SUN_Y - e.s*W3D_SUN_X;
                e.light[2] = W3D_SUN_Z;
            }
        }
    };
    static const Table table;
    return table.entries[index];
}

struct Bounds {
    float center[3], radius;
    Bounds(const float* origin, const W3dTerrainBatch& b) {
        float r2 = 0;
        for (int k=0; k<3; ++k) {
            center[k] = origin[k] + 0.5f * (b.bmin[k] + b.bmax[k]);
            float e = 0.5f * (b.bmax[k] - b.bmin[k]);
            r2 += e*e;
        }
        radius = std::sqrt(r2);
    }
};
}
