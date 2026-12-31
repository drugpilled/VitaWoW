// See navwalk.h. Follows vMaNGOS src/game/Maps/PathFinder.cpp (GPL-2.0): FindWalkPoly, findPath, findSmoothPath.
#include "navwalk.h"

#include "inflate.hpp"
#include "w3d_nav.h"

#include "DetourCommon.h"
#include "DetourNavMesh.h"
#include "DetourNavMeshQuery.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace navwalk {
namespace {

constexpr int kMaxSquares = 192;   // unpacked at once: about 2 MB
constexpr int kMaxPolys = 256, kMaxPoints = 256;
constexpr float kStep = 2.0f, kSlop = 0.4f;   // SMOOTH_PATH_STEP_SIZE / SLOP

struct Source {   // where a square's packed mesh lies
    uint32_t tile;
    const uint8_t* packed;
    uint32_t packedSize, rawSize;
};
struct Loaded {
    dtTileRef ref = 0;
    uint64_t used = 0;
    uint32_t tile = 0;
};
std::vector<TileBlob> g_tiles;
std::unordered_map<uint64_t, Source> g_squares;
std::unordered_map<uint64_t, Loaded> g_loaded;
dtNavMesh* g_mesh = nullptr;
dtNavMeshQuery* g_query = nullptr;
uint64_t g_clock = 0;

uint64_t key(int tx, int ty) { return ((uint64_t)(uint32_t)tx << 32) | (uint32_t)ty; }

bool ready() {
    if (g_mesh && g_query) return true;
    g_mesh = dtAllocNavMesh();
    g_query = dtAllocNavMeshQuery();
    dtNavMeshParams p{};
    p.tileWidth = p.tileHeight = W3D_NAV_SQUARE;
    p.maxTiles = kMaxSquares;
    p.maxPolys = 1 << 12;
    if (!g_mesh || !g_query || dtStatusFailed(g_mesh->init(&p)) || dtStatusFailed(g_query->init(g_mesh, 1024))) {
        clear();
        return false;
    }
    return true;
}

void unload(uint64_t k) {
    const auto it = g_loaded.find(k);
    if (it == g_loaded.end()) return;
    if (it->second.ref) g_mesh->removeTile(it->second.ref, nullptr, nullptr);   // (it frees the data: DT_TILE_FREE_DATA)
    g_loaded.erase(it);
}

// Unpacks a square into the mesh; true when it is there (now or before).
bool load(int tx, int ty) {
    const uint64_t k = key(tx, ty);
    const auto have = g_loaded.find(k);
    if (have != g_loaded.end()) { have->second.used = g_clock; return true; }
    const auto src = g_squares.find(k);
    if (src == g_squares.end()) return false;
    while ((int)g_loaded.size() >= kMaxSquares) {
        auto old = g_loaded.begin();
        for (auto it = g_loaded.begin(); it != g_loaded.end(); ++it)
            if (it->second.used < old->second.used) old = it;
        if (old->second.used == g_clock) return false;   // one query needs more than fit
        unload(old->first);
    }
    w3n::Bytes raw;
    if (!w3n::inflateRaw(src->second.packed, src->second.packedSize, raw, src->second.rawSize) || raw.size() != src->second.rawSize ||
        raw.size() < sizeof(dtMeshHeader))
        return false;
    const dtMeshHeader* h = reinterpret_cast<const dtMeshHeader*>(raw.data());
    if (h->magic != DT_NAVMESH_MAGIC || h->version != DT_NAVMESH_VERSION || h->x != tx || h->y != ty) return false;
    unsigned char* data = (unsigned char*)dtAlloc((int)raw.size(), DT_ALLOC_PERM);
    if (!data) return false;
    std::memcpy(data, raw.data(), raw.size());
    Loaded l;
    l.used = g_clock;
    l.tile = src->second.tile;
    if (dtStatusFailed(g_mesh->addTile(data, (int)raw.size(), DT_TILE_FREE_DATA, 0, &l.ref))) {
        dtFree(data);
        return false;
    }
    g_loaded.emplace(k, l);
    return true;
}

// FindWalkPoly: the nearest polygon within 5 yd around and 10 yd up or down, not more than 3 yd above.
dtPolyRef walkPoly(const float* p, const dtQueryFilter& filter, float* closest) {
    const float extents[3] = {5.0f, 10.0f, 5.0f};
    dtPolyRef ref = 0;
    if (dtStatusFailed(g_query->findNearestPoly(p, extents, &filter, &ref, closest)) || !ref) return 0;
    if (closest[1] > p[1] + 3.0f) return 0;
    return ref;
}

bool inRange(const float* a, const float* b, float r, float h) {
    const float dx = b[0] - a[0], dy = b[1] - a[1], dz = b[2] - a[2];
    return dx * dx + dz * dz < r * r && std::fabs(dy) < h;
}

int fixupCorridor(dtPolyRef* path, int npath, int maxPath, const dtPolyRef* visited, int nvisited) {
    int furthestPath = -1, furthestVisited = -1;
    for (int i = npath - 1; i >= 0 && furthestPath < 0; --i)
        for (int j = nvisited - 1; j >= 0; --j)
            if (path[i] == visited[j]) {
                furthestPath = i;
                furthestVisited = j;
                break;
            }
    if (furthestPath < 0) return npath;
    int req = nvisited - furthestVisited;
    const int orig = std::min(furthestPath + 1, npath);
    int size = std::max(0, npath - orig);
    if (req + size > maxPath) size = maxPath - req;
    if (size) std::memmove(path + req, path + orig, (size_t)size * sizeof(dtPolyRef));
    for (int i = 0; i < req; ++i) path[i] = visited[(nvisited - 1) - i];
    return req + size;
}

int fixupShortcuts(dtPolyRef* path, int npath) {
    if (npath < 3) return npath;
    const dtMeshTile* tile = nullptr;
    const dtPoly* poly = nullptr;
    if (dtStatusFailed(g_mesh->getTileAndPolyByRef(path[0], &tile, &poly))) return npath;
    dtPolyRef neis[16];
    int n = 0;
    for (unsigned int k = poly->firstLink; k != DT_NULL_LINK; k = tile->links[k].next)
        if (tile->links[k].ref && n < 16) neis[n++] = tile->links[k].ref;
    int cut = 0;
    for (int i = std::min(6, npath) - 1; i > 1 && !cut; --i)
        for (int j = 0; j < n; ++j)
            if (path[i] == neis[j]) {
                cut = i;
                break;
            }
    if (cut > 1) {
        const int offset = cut - 1;
        npath -= offset;
        for (int i = 1; i < npath; ++i) path[i] = path[i + offset];
    }
    return npath;
}

bool steerTarget(const float* from, const float* to, const dtPolyRef* path, int npath, float* steer, bool* end) {
    float pts[3 * 3];
    unsigned char flags[3];
    dtPolyRef polys[3];
    int n = 0;
    if (dtStatusFailed(g_query->findStraightPath(from, to, path, npath, pts, flags, polys, &n, 3)) || !n) return false;
    int i = 0;
    while (i < n && inRange(&pts[i * 3], from, kSlop, 1000.0f)) ++i;
    if (i >= n) return false;
    dtVcopy(steer, &pts[i * 3]);
    steer[1] = from[1];
    *end = (flags[i] & DT_STRAIGHTPATH_END) != 0;
    return true;
}

int smoothPath(const float* start, const float* target, dtPolyRef* polys, int npolys, const dtQueryFilter& filter, float* out) {
    float at[3], goal[3];
    if (dtStatusFailed(g_query->closestPointOnPolyBoundary(polys[0], start, at)) ||
        dtStatusFailed(g_query->closestPointOnPolyBoundary(polys[npolys - 1], target, goal)))
        return 0;
    int count = 0;
    dtVcopy(&out[count++ * 3], at);
    while (npolys && count < kMaxPoints) {
        float steer[3];
        bool end = false;
        if (!steerTarget(at, goal, polys, npolys, steer, &end)) break;
        float delta[3];
        dtVsub(delta, steer, at);
        float len = dtMathSqrtf(dtVdot(delta, delta));
        if (end && len < kStep) len = 1.0f;
        else if (len < kStep * 4) len = kStep / len;
        else len = kStep * 4 / len;
        float to[3], result[3];
        dtVmad(to, at, delta, len);
        dtPolyRef visited[16];
        int nvisited = 0;
        if (dtStatusFailed(g_query->moveAlongSurface(polys[0], at, to, &filter, result, visited, &nvisited, 16))) return 0;
        npolys = fixupCorridor(polys, npolys, kMaxPolys, visited, nvisited);
        npolys = fixupShortcuts(polys, npolys);
        g_query->getPolyHeight(polys[0], result, &result[1]);
        result[1] += 0.5f;
        dtVcopy(at, result);
        if (end && inRange(at, steer, kSlop, 1.0f)) {
            if (dtStatusSucceed(g_query->getPolyHeight(polys[0], goal, &goal[1]))) {
                goal[1] += 0.5f;
                dtVcopy(at, goal);
            }
            if (count < kMaxPoints) dtVcopy(&out[count++ * 3], at);
            break;
        }
        dtVcopy(&out[count++ * 3], at);
    }
    return count;
}

}   // namespace

void clear() {
    g_loaded.clear();
    g_squares.clear();
    g_tiles.clear();
    dtFreeNavMeshQuery(g_query);
    dtFreeNavMesh(g_mesh);   // (frees the data of the tiles added with DT_TILE_FREE_DATA)
    g_query = nullptr;
    g_mesh = nullptr;
}

void setTiles(const TileBlob* tiles, size_t n) {
    const auto same = [](const TileBlob& a, const TileBlob& b) { return a.id == b.id && a.data == b.data && a.size == b.size; };
    if (n == g_tiles.size() && std::equal(g_tiles.begin(), g_tiles.end(), tiles, same)) return;
    // drop what belongs to tiles that went (or were read anew)
    for (const TileBlob& old : g_tiles) {
        bool kept = false;
        for (size_t i = 0; i < n; ++i) kept |= same(old, tiles[i]);
        if (kept) continue;
        for (auto it = g_loaded.begin(); it != g_loaded.end();) {
            const uint64_t k = it->first;
            const bool gone = it->second.tile == old.id;
            ++it;
            if (gone) unload(k);
        }
        for (auto it = g_squares.begin(); it != g_squares.end();)
            it = it->second.tile == old.id ? g_squares.erase(it) : std::next(it);
    }
    for (size_t i = 0; i < n; ++i) {
        bool known = false;
        for (const TileBlob& old : g_tiles) known |= same(old, tiles[i]);
        if (known || !w3d_nav_valid(tiles[i].data, tiles[i].size)) continue;
        const auto* h = reinterpret_cast<const W3dNavHeader*>(tiles[i].data);
        const auto* s = reinterpret_cast<const W3dNavSquare*>(tiles[i].data + sizeof(W3dNavHeader));
        for (uint32_t k = 0; k < h->count; ++k)
            g_squares[key(s[k].tx, s[k].ty)] = {tiles[i].id, tiles[i].data + s[k].offset, s[k].packedSize, s[k].rawSize};
    }
    g_tiles.assign(tiles, tiles + n);
}

bool findPath(const Point& from, const Point& to, std::vector<Point>& out, bool* complete) {
    out.clear();
    if (g_squares.empty() || !ready()) return false;
    ++g_clock;
    // Recast's frame: (world y, world z, world x)
    const float start[3] = {from.y, from.z, from.x};
    float end[3] = {to.y, to.z, to.x};
    // the squares between the two ends, and one more around them (the way round something)
    const auto square = [](float v) { return (int)std::floor(v / W3D_NAV_SQUARE); };
    int x0 = square(std::min(start[0], end[0])) - 1, x1 = square(std::max(start[0], end[0])) + 1;
    int y0 = square(std::min(start[2], end[2])) - 1, y1 = square(std::max(start[2], end[2])) + 1;
    if ((x1 - x0 + 1) * (y1 - y0 + 1) > kMaxSquares) return false;   // (too far)
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x) load(x, y);

    dtQueryFilter filter;
    filter.setIncludeFlags(W3D_NAV_GROUND);
    filter.setExcludeFlags(0);
    float startClosest[3], endClosest[3];
    const dtPolyRef a = walkPoly(start, filter, startClosest), b = walkPoly(end, filter, endClosest);
    if (!a || !b) return false;
    dtPolyRef polys[kMaxPolys];
    int npolys = 0;
    if (dtStatusFailed(g_query->findPath(a, b, start, end, &filter, polys, &npolys, kMaxPolys)) || !npolys) return false;
    *complete = polys[npolys - 1] == b;
    if (!*complete) {
        float closest[3];
        if (dtStatusSucceed(g_query->closestPointOnPoly(polys[npolys - 1], end, closest, nullptr))) dtVcopy(end, closest);
    }
    static float pts[kMaxPoints * 3];
    const int n = smoothPath(start, end, polys, npolys, filter, pts);
    if (n < 2) return false;
    out.reserve((size_t)n);
    for (int i = 0; i < n; ++i) out.push_back({pts[i * 3 + 2], pts[i * 3], pts[i * 3 + 1]});
    return true;
}

size_t squaresLoaded() { return g_loaded.size(); }

}   // namespace navwalk
