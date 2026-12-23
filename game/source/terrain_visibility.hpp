#pragma once
#include "world.h"
#include <atomic>

namespace visibility {
// One outstanding job of each kind. One-shot wakeups may coalesce while the
// worker is posing, so jobs are published independently of the wakeup event.
struct Jobs {
    enum : unsigned { Pose = 1, Terrain = 2, Quit = 4 };
    std::atomic<unsigned> bits{0};
    void post(unsigned mask) { bits.fetch_or(mask, std::memory_order_release); }
    unsigned take() { return bits.exchange(0, std::memory_order_acquire); }
};

// How far the ground itself is drawn, whatever the horizon setting: a whole
// building is drawn when any part of it is within the draw distance, so a
// city-sized building (Orgrimmar) stands hundreds of yards past the terrain
// edge and floats over a hole into the sky. The ground therefore always
// reaches a tile past the draw distance (capped at the horizon setting's
// farthest), fogged to a silhouette like the buildings past the fog's end.
// The horizon setting still governs the fog and the far buildings.
inline float groundDist(float drawDist, float horizon) {
    const float want = drawDist + kTileSize;
    return std::max(horizon, std::min(1200.0f, want));
}

inline bool pvsFarSkip(const RenderSettings& rs, const float cam[3], const float c[3], float rad) {
    if (!rs.pvsOn || !rs.pvsFarHidden) return false;
    const float dx = c[0] - cam[0], dy = c[1] - cam[1], dz = c[2] - cam[2];
    const float lim = rs.pvsFarR + rad;
    return dx * dx + dy * dy + dz * dz >= lim * lim;
}

// The ready set, bounds, region caps and PVS are read-only from rendererPrepare
// through drawing. Keep results outside the tiles, in original submission order.
template<class Frustum> struct Ground {
    struct Batch { uint32_t index; int lod; };
    struct Span { const Tile* tile; size_t first, end; };
    std::vector<Span> tiles;
    std::vector<Batch> batches;
    Frustum fr{};
    RenderSettings rs{};
    uint32_t farSkipped = 0, pvsSkipped = 0;
    size_t candidates = 0;

    void snapshot(const Frustum& view, const RenderSettings& settings, const std::vector<Tile*>& ready) {
        fr = view;
        rs = settings;
        tiles.clear();
        candidates = 0;
        for (const Tile* t : ready) {
            if (tileBeyond(t->tx, t->ty, fr.cam, fr.ground)) continue;
            tiles.push_back({t,0,0});
            candidates += t->th->batchCount;
        }
    }

    void run() {
        batches.clear();
        farSkipped = pvsSkipped = 0;
        for (auto& span : tiles) {
            const Tile* t = span.tile;
            const auto* h = t->th;
            const bool byRegion = t->batchRegion.size() == h->batchCount;
            int8_t regLod[W3D_TERRAIN_REGIONS]{};
            if (byRegion && rs.forceLod < 0)
                for (int r=0; r<W3D_TERRAIN_REGIONS; ++r)
                    if (t->regions[r].used)
                        regLod[r] = (int8_t)w3d_terrain_region_lod(&t->regions[r], h->origin, fr.cam);
            span.first = batches.size();
            for (uint32_t i=0; i<h->batchCount; ++i) {
                const auto& sphere = t->bounds[i];
                const float* c = sphere.center;
                const float rad = sphere.radius;
                if (!fr.sphereGround(c,rad)) continue;
                // No PVS far-skip for the ground: real buildings are not far-skipped, so skipping
                // the ground past pvsFarR leaves them floating over a hole (Orgrimmar). The far
                // shells and horizon meshes keep the skip; ground batches out there are LOD2.
                const bool hidden = rs.pvsOn && t->pvsStamp == rs.pvsStamp &&
                    i < t->pvsTerr.size() && t->pvsTerr[i] != rs.pvsStamp;
                int lod = rs.forceLod;
                if (hidden || (!byRegion && lod < 0)) {
                    const float x=c[0]-fr.cam[0], y=c[1]-fr.cam[1], z=c[2]-fr.cam[2];
                    const float d = sqrtf(x*x + y*y + z*z) - rad;
                    if (hidden && d > rs.pvsNear && d < rs.pvsMaxDist) { ++pvsSkipped; continue; }
                    if (!byRegion && lod < 0) lod = d < W3D_TERRAIN_LOD1_DIST ? 0 : d < W3D_TERRAIN_LOD2_DIST ? 1 : 2;
                }
                if (lod < 0) lod = regLod[t->batchRegion[i]];
                if (i < t->batchMaxLod.size()) lod = std::min(lod, int(t->batchMaxLod[i]));
                batches.push_back({i,lod});
            }
            span.end = batches.size();
        }
    }
};
}
