// The walking map (NAVM, w3d_nav.h): a Detour navigation mesh per tile, built with Recast from the tile's ground
// and collision the way the vanilla server builds its movement maps (vMaNGOS contrib/mmap TileWorker: the same
// cell sizes, agent sizes, slope limits, ledge filter and region settings; GPL-2.0). Left out: water areas and
// the removal of model faces buried under the terrain.
#include "navmesh.h"

#include "w3d_collision.h"
#include "w3d_ground.h"
#include "w3d_nav.h"

#include "DetourAlloc.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshBuilder.h"
#include "Recast.h"

#define STB_IMAGE_WRITE_STATIC   // stbi_zlib_compress; our own copy, items.cpp keeps its
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>

namespace w3d {
namespace {

constexpr int kSquareVoxels = 80;                         // VERTEX_PER_TILE
constexpr float kCell = W3D_NAV_SQUARE / kSquareVoxels;   // BASE_UNIT_DIM
enum Area : unsigned char { AreaNone = 0, Ground, GroundModel, Steep, SteepModel };

bool isModel(int area) { return area == GroundModel || area == SteepModel; }

// Triangles in Recast's frame (world y, world z, world x), with their area.
struct Soup {
    std::vector<float> v;
    std::vector<unsigned char> area;   // one per triangle (three vertices each)
    // a, b, c in world coordinates, counterclockwise seen from the walkable side
    void add(const float* a, const float* b, const float* c, bool terrain) {
        const float ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
        const float wx = c[0] - a[0], wy = c[1] - a[1], wz = c[2] - a[2];
        const float nx = uy * wz - uz * wy, ny = uz * wx - ux * wz, nz = ux * wy - uy * wx;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (!(len > 1e-9f)) return;
        const float up = nz / len;
        static const float player = std::cos(52.0f * 3.14159265f / 180.0f);
        static const float hardTerrain = std::cos(75.0f * 3.14159265f / 180.0f);
        static const float hardModel = std::cos(61.0f * 3.14159265f / 180.0f);
        unsigned char k = AreaNone;
        if (up > player) k = terrain ? Ground : GroundModel;
        else if (up > (terrain ? hardTerrain : hardModel)) k = terrain ? Steep : SteepModel;
        for (const float* p : {a, b, c}) { v.push_back(p[1]); v.push_back(p[2]); v.push_back(p[0]); }
        area.push_back(k);
    }
};

void addCollision(Soup& s, const uint8_t* blob) {
    const auto* h = reinterpret_cast<const W3dCollHeader*>(blob);
    const auto* t = reinterpret_cast<const W3dCollTri*>(blob + h->offTris);
    for (uint32_t i = 0; i < h->triCount; ++i) {
        float p[3][3];
        for (int k = 0; k < 3; ++k) {
            p[k][0] = h->origin[0] + t[i].x[k] * W3D_COLL_XY_SCALE;
            p[k][1] = h->origin[1] + t[i].y[k] * W3D_COLL_XY_SCALE;
            p[k][2] = h->origin[2] + t[i].z[k] * h->zScale;
        }
        s.add(p[0], p[1], p[2], false);
    }
}

// The ground as the game draws it: four triangles round the centre of every square (w3d_ground.h), holes left out.
void addGround(Soup& s, const uint8_t* blob) {
    const auto* hd = reinterpret_cast<const W3dGroundHeader*>(blob);
    const auto* chunks = reinterpret_cast<const W3dGroundChunk*>(blob + sizeof(W3dGroundHeader));
    const float q = W3D_GROUND_TILE_SIZE / 128.0f;
    for (int cy = 0; cy < 16; ++cy)
        for (int cx = 0; cx < 16; ++cx) {
            const W3dGroundChunk& ch = chunks[cy * 16 + cx];
            if (!(ch.flags & W3D_GROUND_CHUNK_PRESENT)) continue;
            for (int r = 0; r < 8; ++r)
                for (int c = 0; c < 8; ++c) {
                    if ((ch.holes >> ((r / 2) * 4 + (c / 2))) & 1) continue;
                    auto at = [&](float row, float col, int index, float* out) {
                        out[0] = hd->origin[0] + W3D_GROUND_TILE_SIZE - (cy * 8 + row) * q;
                        out[1] = hd->origin[1] + W3D_GROUND_TILE_SIZE - (cx * 8 + col) * q;
                        out[2] = hd->origin[2] + ch.h[index] * hd->zScale;
                    };
                    float A[3], B[3], C[3], D[3], M[3];
                    at((float)r, (float)c, r * 17 + c, A);
                    at((float)r, (float)c + 1, r * 17 + c + 1, B);
                    at((float)r + 1, (float)c, (r + 1) * 17 + c, C);
                    at((float)r + 1, (float)c + 1, (r + 1) * 17 + c + 1, D);
                    at(r + 0.5f, c + 0.5f, r * 17 + 9 + c, M);
                    s.add(M, A, B, true);
                    s.add(M, B, D, true);
                    s.add(M, D, C, true);
                    s.add(M, C, A, true);
                }
        }
}

// vMaNGOS filterLedgeSpans: how far down a neighbour may be depends on whether terrain meets a model there.
void filterLedges(int walkableHeight, int climbTransition, int climbTerrain, rcHeightfield& hf) {
    const int w = hf.width, h = hf.height, kMax = 0xffff;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (rcSpan* span = hf.spans[x + y * w]; span; span = span->next) {
                if (span->area == RC_NULL_AREA) continue;
                const int bot = (int)span->smax;
                const int top = span->next ? (int)span->next->smin : kMax;
                int minN = kMax, lo = span->smax, hi = span->smax;
                bool allTerrain = true, allModel = true;
                for (int dir = 0; dir < 4; ++dir) {
                    const int dx = x + rcGetDirOffsetX(dir), dy = y + rcGetDirOffsetY(dir);
                    if (dx < 0 || dy < 0 || dx >= w || dy >= h) {
                        minN = rcMin(minN, -climbTerrain - bot);
                        continue;
                    }
                    rcSpan* n = hf.spans[dx + dy * w];
                    int nbot = -climbTerrain, ntop = n ? (int)n->smin : kMax;
                    if (rcMin(top, ntop) - rcMax(bot, nbot) > walkableHeight) minN = rcMin(minN, nbot - bot);
                    for (n = hf.spans[dx + dy * w]; n; n = n->next) {
                        if (n->area == RC_NULL_AREA) continue;
                        nbot = (int)n->smax;
                        ntop = n->next ? (int)n->next->smin : kMax;
                        if (rcMin(top, ntop) - rcMax(bot, nbot) > walkableHeight) {
                            minN = rcMin(minN, nbot - bot);
                            if (rcAbs(nbot - bot) <= climbTerrain) {
                                lo = rcMin(lo, nbot);
                                hi = rcMax(hi, nbot);
                                if (!isModel(n->area)) allModel = false;
                                else allTerrain = false;
                            }
                        }
                    }
                }
                const bool transition = (isModel(span->area) && !allModel) || (!isModel(span->area) && !allTerrain);
                const int climb = transition ? climbTransition : climbTerrain;
                if (minN < -climb) span->area = RC_NULL_AREA;
                else if (hi - lo > climb) span->area = transition ? RC_NULL_AREA : Steep;
            }
}

struct Agent {
    float ch, height, radius;
};

// One square: the walkable surface of the triangles listed, as a Detour mesh tile. Empty: nothing to walk on.
std::vector<uint8_t> buildSquare(const Soup& s, const std::vector<int>& list, int tx, int ty, const Agent& ag) {
    const int radius = (int)std::ceil(ag.radius / kCell);
    const int border = radius + 3;
    const int height = (int)std::ceil(ag.height / ag.ch);
    const int climbModel = (int)std::floor(1.2f / ag.ch);
    const int climbTerrain = (int)std::floor(1.8f / ag.ch);
    const int size = kSquareVoxels + 2 * border;

    std::vector<std::pair<float, int>> order;
    order.reserve(list.size());
    float zmin = 1e30f, zmax = -1e30f;
    for (int t : list) {
        const float* p = &s.v[(size_t)t * 9];
        order.push_back({std::min({p[1], p[4], p[7]}), t});
        zmin = std::min(zmin, order.back().first);
        zmax = std::max({zmax, p[1], p[4], p[7]});
    }
    std::stable_sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<float> verts;
    std::vector<int> tris;
    std::vector<unsigned char> areas;
    verts.reserve(order.size() * 9);
    for (const auto& o : order) {
        const float* p = &s.v[(size_t)o.second * 9];
        for (int k = 0; k < 3; ++k) tris.push_back((int)tris.size());
        verts.insert(verts.end(), p, p + 9);
        areas.push_back(s.area[(size_t)o.second]);
    }

    float bmin[3] = {tx * W3D_NAV_SQUARE - border * kCell, zmin - 1.0f, ty * W3D_NAV_SQUARE - border * kCell};
    float bmax[3] = {(tx + 1) * W3D_NAV_SQUARE + border * kCell, zmax + 1.0f, (ty + 1) * W3D_NAV_SQUARE + border * kCell};

    rcContext ctx(false);
    struct Work {
        rcHeightfield* hf = rcAllocHeightfield();
        rcCompactHeightfield* chf = rcAllocCompactHeightfield();
        rcContourSet* cset = rcAllocContourSet();
        rcPolyMesh* pm = rcAllocPolyMesh();
        rcPolyMeshDetail* dm = rcAllocPolyMeshDetail();
        ~Work() {
            rcFreeHeightField(hf);
            rcFreeCompactHeightfield(chf);
            rcFreeContourSet(cset);
            rcFreePolyMesh(pm);
            rcFreePolyMeshDetail(dm);
        }
    } w;
    std::vector<uint8_t> none;
    if (!rcCreateHeightfield(&ctx, *w.hf, size, size, bmin, bmax, kCell, ag.ch)) return none;
    if (!rcRasterizeTriangles(&ctx, verts.data(), (int)verts.size() / 3, tris.data(), areas.data(), (int)areas.size(), *w.hf, 0))
        return none;
    rcFilterLowHangingWalkableObstacles(&ctx, climbTerrain, *w.hf);
    filterLedges(height, climbModel, climbTerrain, *w.hf);
    for (int i = 0; i < size * size; ++i)
        for (rcSpan* span = w.hf->spans[i]; span; span = span->next) {
            if (span->area == GroundModel) span->area = Ground;
            else if (span->area == SteepModel) span->area = Steep;
        }
    rcFilterWalkableLowHeightSpans(&ctx, height, *w.hf);
    if (!rcBuildCompactHeightfield(&ctx, height, climbTerrain, *w.hf, *w.chf) || !rcErodeWalkableArea(&ctx, radius, *w.chf) ||
        !rcMedianFilterWalkableArea(&ctx, *w.chf) || !rcBuildDistanceField(&ctx, *w.chf) ||
        !rcBuildRegions(&ctx, *w.chf, border, 30 * 30, 10 * 10) || !rcBuildContours(&ctx, *w.chf, 1.8f, 45, *w.cset) ||
        !rcBuildPolyMesh(&ctx, *w.cset, DT_VERTS_PER_POLYGON, *w.pm) || !w.pm->npolys ||
        !rcBuildPolyMeshDetail(&ctx, *w.pm, *w.chf, 2.0f, 0.5f, *w.dm))
        return none;
    for (int i = 0; i < w.pm->npolys; ++i)
        w.pm->flags[i] = w.pm->areas[i] == Ground ? W3D_NAV_GROUND
                         : w.pm->areas[i] == Steep ? (W3D_NAV_GROUND | W3D_NAV_STEEP)
                                                   : 0;
    dtNavMeshCreateParams p{};
    p.verts = w.pm->verts;
    p.vertCount = w.pm->nverts;
    p.polys = w.pm->polys;
    p.polyAreas = w.pm->areas;
    p.polyFlags = w.pm->flags;
    p.polyCount = w.pm->npolys;
    p.nvp = w.pm->nvp;
    p.detailMeshes = w.dm->meshes;
    p.detailVerts = w.dm->verts;
    p.detailVertsCount = w.dm->nverts;
    p.detailTris = w.dm->tris;
    p.detailTriCount = w.dm->ntris;
    p.walkableHeight = ag.height;
    p.walkableRadius = ag.radius;
    p.walkableClimb = 1.8f;
    p.tileX = tx;
    p.tileY = ty;
    rcVcopy(p.bmin, w.pm->bmin);
    rcVcopy(p.bmax, w.pm->bmax);
    p.cs = kCell;
    p.ch = ag.ch;
    p.buildBvTree = true;
    unsigned char* data = nullptr;
    int bytes = 0;
    if (!dtCreateNavMeshData(&p, &data, &bytes)) return none;
    std::vector<uint8_t> out(data, data + bytes);
    dtFree(data);
    return out;
}

}   // namespace

std::vector<uint8_t> buildNavTile(const std::vector<NavSource>& around, float originX, float originY, bool continent,
                                  unsigned threads) {
    Soup soup;
    for (const NavSource& src : around) {
        if (src.ground) addGround(soup, src.ground);
        if (src.coll) addCollision(soup, src.coll);
    }
    const Agent ag{continent ? 0.25f : 0.1f, 1.5f, continent ? 0.2f : 0.3f};
    // the squares of this tile, counted from the world origin along world y (tx) and world x (ty)
    const int tx0 = (int)std::lround(originY / W3D_NAV_SQUARE), ty0 = (int)std::lround(originX / W3D_NAV_SQUARE);
    const int n = W3D_NAV_PER_TILE;
    const float margin = ((int)std::ceil(ag.radius / kCell) + 3) * kCell;
    std::vector<std::vector<int>> bins((size_t)n * n);
    for (size_t t = 0; t < soup.area.size(); ++t) {
        const float* p = &soup.v[t * 9];
        const float x0 = std::min({p[0], p[3], p[6]}), x1 = std::max({p[0], p[3], p[6]});
        const float z0 = std::min({p[2], p[5], p[8]}), z1 = std::max({p[2], p[5], p[8]});
        const int sx0 = std::max(0, (int)std::floor((x0 - margin) / W3D_NAV_SQUARE) - tx0);
        const int sx1 = std::min(n - 1, (int)std::floor((x1 + margin) / W3D_NAV_SQUARE) - tx0);
        const int sy0 = std::max(0, (int)std::floor((z0 - margin) / W3D_NAV_SQUARE) - ty0);
        const int sy1 = std::min(n - 1, (int)std::floor((z1 + margin) / W3D_NAV_SQUARE) - ty0);
        for (int sy = sy0; sy <= sy1; ++sy)
            for (int sx = sx0; sx <= sx1; ++sx) bins[(size_t)sy * n + sx].push_back((int)t);
    }

    std::vector<std::vector<uint8_t>> packed((size_t)n * n);
    std::vector<uint32_t> raw((size_t)n * n, 0);
    std::atomic<int> next{0};
    auto work = [&] {
        for (int i; (i = next.fetch_add(1)) < n * n;) {
            if (bins[(size_t)i].empty()) continue;
            std::vector<uint8_t> mesh = buildSquare(soup, bins[(size_t)i], tx0 + i % n, ty0 + i / n, ag);
            if (mesh.empty()) continue;
            int len = 0;
            unsigned char* z = stbi_zlib_compress(mesh.data(), (int)mesh.size(), &len, 8);
            if (!z || len < 6) continue;
            packed[(size_t)i].assign(z + 2, z + len - 4);   // the deflate stream alone
            raw[(size_t)i] = (uint32_t)mesh.size();
            free(z);
        }
    };
    std::vector<std::thread> pool;
    for (unsigned k = 1; k < threads; ++k) pool.emplace_back(work);
    work();
    for (std::thread& t : pool) t.join();

    W3dNavHeader h{W3D_NAV_MAGIC, W3D_NAV_VERSION, 0, 0};
    for (const auto& p : packed) h.count += !p.empty();
    std::vector<uint8_t> out;
    if (!h.count) return out;
    out.resize(sizeof h + h.count * sizeof(W3dNavSquare));
    std::memcpy(out.data(), &h, sizeof h);
    size_t slot = 0;
    for (int i = 0; i < n * n; ++i) {
        if (packed[(size_t)i].empty()) continue;
        const W3dNavSquare sq{tx0 + i % n, ty0 + i / n, (uint32_t)out.size(), (uint32_t)packed[(size_t)i].size(), raw[(size_t)i]};
        std::memcpy(out.data() + sizeof h + slot++ * sizeof sq, &sq, sizeof sq);
        out.insert(out.end(), packed[(size_t)i].begin(), packed[(size_t)i].end());
    }
    return out;
}

}   // namespace w3d
