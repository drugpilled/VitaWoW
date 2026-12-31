// hlod.cpp — 6.57: the horizon (see hlod.hpp, common/w3d_hlod.h).
#include "hlod.hpp"

#include "world.h"
#include "io_buffer.hpp"
#include "w3d_farlod.h"
#include "w3d_hlod.h"
#include "w3d_pack_reader.hpp"   // w3dSeek64 / w3dFileSize64 (offsets past 2 GiB)

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <unordered_map>

namespace hlod {
namespace {
FILE* g_file = nullptr;
uint32_t g_fileSize = 0;
W3dHlodHeader g_h{};
bool g_open = false;
std::vector<W3dHlodTile> g_tiles;    // sorted by (tx, ty)
char g_status[256] = "no horizon";
GpuTex* g_pal = nullptr;
GpuTex* g_atlas = nullptr;            // v3 (WoWVita): the trees' pictures
std::vector<Draw> g_cardDraws;
uint32_t g_stamp = 0, g_frame = 0, g_gen = 0;
std::vector<Draw> g_draws;

// a tile's meshes in linear memory (the GPU reads them there)
// A block's trees one by one: a tree is a picture (8 vertices, 12 indices of the block's cards) or real by its own distance.
struct Trees {
    std::vector<int32_t> inst;       // per picture: its tree in Tile::instances
    std::vector<uint8_t> on, next;   // per picture: drawn
    uint16_t* idx = nullptr;         // the indices of the drawn ones (null: none drawn, or all: the block's own list)
    uint32_t count = 0;
    float at[3] = {0, 0, 0}, range = -1.0f, line = 0;
    uint32_t again = 0;              // (a tree still loading: looked at again in this frame)
    bool chosen = false;
};
struct In { uint8_t* blob = nullptr; uint32_t size = 0; uint32_t gen = 0; const W3dHlodCards* cards = nullptr; std::vector<Trees> trees; };
std::vector<uint8_t> g_state;        // per tile of the table: 0 not asked, 1 asked, 2 in, 3 failed
std::unordered_map<uint32_t, In> g_in;   // by table index
uint32_t g_bytesIn = 0;
struct Freed { uint8_t* p; uint32_t frame; };
std::vector<Freed> g_freed;          // (the GPU may still read a dropped tile's meshes for a frame or two)
constexpr uint32_t kMaxBytes = 12u << 20;
constexpr uint32_t kHeapSpare = 8u << 20;   // left free for the rest of the game: the far meshes are the first to go without
constexpr uint32_t kRetryFrames = 120;      // after a tile found no memory
uint32_t g_retryFrame = 0;

// the reader thread: one read per tile
struct Done { uint32_t index = 0; IoBuffer data; bool ok = false, noMemory = false; };
std::deque<uint32_t> g_queue;
std::vector<Done> g_done;
LightLock g_lock;
LightEvent g_wake;
Thread g_thread = nullptr;
std::atomic<bool> g_quit{false};

bool readAt(uint32_t off, void* dst, uint32_t n) {
    return w3dSeek64(g_file, off) && std::fread(dst, 1, n, g_file) == n;
}

void readerMain(void*) {
    while (!g_quit) {
        LightEvent_Wait(&g_wake);
        for (;;) {
            LightLock_Lock(&g_lock);
            const bool any = !g_queue.empty();
            const uint32_t idx = any ? g_queue.front() : 0;
            if (any) g_queue.pop_front();
            LightLock_Unlock(&g_lock);
            if (!any || g_quit) break;
            Done d;
            d.index = idx;
            const W3dHlodTile& t = g_tiles[idx];
            const bool sane = t.dataSize && t.dataSize <= (8u << 20);
            d.noMemory = sane && !d.data.allocate(t.dataSize);
            d.ok = sane && !d.noMemory && readAt(t.dataOff, d.data.data(), t.dataSize) &&
                   w3d_hlod_tile_valid(d.data.data(), t.dataSize);
            LightLock_Lock(&g_lock);
            g_done.push_back(std::move(d));
            LightLock_Unlock(&g_lock);
        }
    }
}

void dropTile(uint32_t index) {
    auto it = g_in.find(index);
    if (it == g_in.end()) return;
    g_freed.push_back({it->second.blob, g_frame});
    for (Trees& x : it->second.trees) if (x.idx) g_freed.push_back({(uint8_t*)x.idx, g_frame});
    g_bytesIn -= it->second.size;
    g_in.erase(it);
    g_state[index] = 0;
}

float rectDist(int tx, int ty, const float cam[3]) {   // 2D distance from the camera to the tile's square
    float minX, minY;
    w3d_far_tile_origin(tx, ty, &minX, &minY);
    const float gx = std::max({0.0f, minX - cam[0], cam[0] - (minX + W3D_FAR_TILE_SIZE)});
    const float gy = std::max({0.0f, minY - cam[1], cam[1] - (minY + W3D_FAR_TILE_SIZE)});
    return sqrtf(gx * gx + gy * gy);
}
}  // namespace

void unload() {
    if (g_thread) {
        g_quit = true;
        LightEvent_Signal(&g_wake);
        threadJoin(g_thread, U64_MAX);
        threadFree(g_thread);
        g_thread = nullptr;
    }
    g_quit = false;
    for (auto& [i, in] : g_in) {
        for (Trees& x : in.trees) if (x.idx) linearFree(x.idx);
        linearFree(in.blob);
    }
    g_in.clear();
    for (const Freed& f : g_freed) linearFree(f.p);
    g_freed.clear();
    g_bytesIn = 0;
    g_retryFrame = g_frame;
    g_queue.clear();
    g_done.clear();
    g_draws.clear();
    g_cardDraws.clear();
    if (g_atlas) {
        C3D_TexDelete(&g_atlas->tex);
        delete g_atlas;
        g_atlas = nullptr;
    }
    if (g_pal) {
        C3D_TexDelete(&g_pal->tex);
        delete g_pal;
        g_pal = nullptr;
    }
    if (g_file) std::fclose(g_file);
    g_file = nullptr;
    g_open = false;
    g_tiles.clear();
    g_state.clear();
    std::snprintf(g_status, sizeof g_status, "no horizon");
}

bool loaded() { return g_open; }
const char* status() { return g_status; }
const std::vector<Draw>& draws() { return g_draws; }
GpuTex* palette() { return g_pal; }
GpuTex* atlas() { return g_atlas; }
const std::vector<Draw>& cardDraws() { return g_cardDraws; }

bool coversTile(int tx, int ty) {
    if (!g_open) return false;
    for (const auto& [i, in] : g_in)
        if (g_tiles[i].tx == tx && g_tiles[i].ty == ty) return true;
    return false;
}

bool load(const char* packPath, uint32_t buildId) {
    unload();
    char path[160];
    std::snprintf(path, sizeof path, "%s", packPath);
    char* dot = std::strrchr(path, '.');
    char* slash = std::strrchr(path, '/');
    if (dot && (!slash || dot > slash)) *dot = 0;
    if (std::strlen(path) + 6 >= sizeof path) return false;
    std::strcat(path, ".hlod");
    FILE* f = std::fopen(path, "rb");
    if (!f) { std::snprintf(g_status, sizeof g_status, "no %.150s", path); return false; }
    g_file = f;
    uint64_t n = 0;
    if (!w3dFileSize64(f, n)) n = 0;
    auto fail = [&](const char* why) {
        unload();
        std::snprintf(g_status, sizeof g_status, "%.150s: %s - not used", path, why);
        return false;
    };
    if (n < sizeof(W3dHlodHeader) || n > 0xFFFFFFFFull) return fail("too short");
    g_fileSize = (uint32_t)n;
    W3dHlodHeader h;
    if (!readAt(0, &h, sizeof h)) return fail("cannot read");
    if (h.magic != W3D_HLOD_MAGIC || (h.version != W3D_HLOD_VERSION && h.version != W3D_HLOD_VERSION_V2))
        return fail("not a horizon of this version (make it again with this w3docc)");
    if (h.version == W3D_HLOD_VERSION_V2) h.atlasOff = h.atlasBytes = 0;   // (v2: padding there; no tree pictures)
    if (h.tileCount > 4096 || (uint64_t)h.tileTableOff + (uint64_t)h.tileCount * sizeof(W3dHlodTile) > (uint64_t)n ||
        h.palW != 256 || h.palH != 256 || h.palBytes != 256u * 256u * 2u || (uint64_t)h.palOff + h.palBytes > (uint64_t)n)
        return fail("damaged");
    if (h.buildId && buildId && h.buildId != buildId) return fail("made for another conversion of the packs");
    std::vector<W3dHlodTile> tiles(h.tileCount);
    if (h.tileCount && !readAt(h.tileTableOff, tiles.data(), h.tileCount * (uint32_t)sizeof(W3dHlodTile))) return fail("cannot read its tiles");
    for (const W3dHlodTile& t : tiles)
        if ((uint64_t)t.dataOff + t.dataSize > (uint64_t)n) return fail("damaged tile table");
    // the palette: 128 KB of RGB565 in linear memory (not VRAM: it is tight, and the few texels sampled do not need it)
    {
        std::vector<uint8_t> px(h.palBytes);
        if (!readAt(h.palOff, px.data(), h.palBytes)) return fail("cannot read its colours");
        GpuTex* t = new GpuTex;
        t->refs = 1;
        C3D_TexInitParams p{};
        p.width = h.palW;
        p.height = h.palH;
        p.maxLevel = 0;
        p.format = GPU_RGB565;
        p.type = GPU_TEX_2D;
        p.onVram = false;
        if (!C3D_TexInitWithParams(&t->tex, NULL, p)) { delete t; return fail("no memory for its colours"); }
        C3D_TexLoadImage(&t->tex, px.data(), GPU_TEXFACE_2D, 0);
        C3D_TexFlush(&t->tex);
        C3D_TexSetFilter(&t->tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&t->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        t->bytes = h.palBytes;
        t->state = AssetState::Ready;
        g_pal = t;
    }
    // v3: the trees' pictures (RGBA5551, 2 MB at 1024 a side) - linear memory, linear filter; a damaged one only loses the trees
    if (h.atlasBytes) {
        uint32_t side = 8;
        while (side * side * 2 < h.atlasBytes && side < 4096) side *= 2;
        if (side * side * 2 == h.atlasBytes && (uint64_t)h.atlasOff + h.atlasBytes <= (uint64_t)n) {
            std::vector<uint8_t> px(h.atlasBytes);
            GpuTex* t = new GpuTex;
            t->refs = 1;
            C3D_TexInitParams p{};
            p.width = (u16)side;
            p.height = (u16)side;
            p.maxLevel = 0;
            p.format = GPU_RGBA5551;
            p.type = GPU_TEX_2D;
            p.onVram = false;
            if (readAt(h.atlasOff, px.data(), h.atlasBytes) && C3D_TexInitWithParams(&t->tex, NULL, p)) {
                C3D_TexLoadImage(&t->tex, px.data(), GPU_TEXFACE_2D, 0);
                C3D_TexFlush(&t->tex);
                C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
                C3D_TexSetWrap(&t->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
                t->bytes = h.atlasBytes;
                t->state = AssetState::Ready;
                g_atlas = t;
            } else {
                delete t;
            }
        }
    }
    g_h = h;
    g_tiles.swap(tiles);
    g_state.assign(g_tiles.size(), 0);
    LightLock_Init(&g_lock);
    LightEvent_Init(&g_wake, RESET_ONESHOT);
    g_quit = false;
    {   // the reader: core 2 on the New 3DS (a lower priority than the main thread), else core 1 / 0 (as the PVS's)
        s32 prio = 0x30;
        svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
        bool n3ds = false;
        APT_CheckNew3DS(&n3ds);
        if (n3ds) g_thread = threadCreate(readerMain, nullptr, 16 * 1024, prio + 1, 2, false);
        if (!g_thread) g_thread = threadCreate(readerMain, nullptr, 16 * 1024, prio + 1, 1, false);
        if (!g_thread) g_thread = threadCreate(readerMain, nullptr, 16 * 1024, prio + 1, 0, false);
    }
    if (!g_thread) return fail("no thread to read it");
    g_open = true;
    std::snprintf(g_status, sizeof g_status, "%.110s: v%u, %lu tiles, %lu KB, switch %.0f yd (levels from %.0f / %.0f), trees %s", path,
                  (unsigned)h.version, (unsigned long)h.tileCount, (unsigned long)(n / 1024), h.switchDist, h.levelDist[0], h.levelDist[1],
                  g_atlas ? "as pictures" : h.atlasBytes ? "pictures damaged - not drawn" : "in the mesh");
    return true;
}

// The member instance k of a block stands for (null: none).
static Instance* memberAt(Tile& t, const In& in, const W3dHlodBlock& B, uint32_t k) {
    const uint32_t pl = ((const uint32_t*)(in.blob + B.memberOff))[k];
    const int32_t i = pl < t.plToInst.size() ? t.plToInst[pl] : -1;
    return i >= 0 && (size_t)i < t.instances.size() ? &t.instances[(size_t)i] : nullptr;
}

// Which tree each of the block's pictures is: they were written in the members' order, two crossed quads each whose lower edges pass
// under the tree. Any that does not fit: the block's trees go by the block (inst empty).
static void nameTrees(Tile& t, const In& in, const W3dHlodBlock& B, const W3dHlodCards& C, Trees& x) {
    const uint32_t n = C.idxCount / 12;
    const W3dTerrainVertex* v = (const W3dTerrainVertex*)(in.blob + C.vertOff);
    const uint16_t* ix = (const uint16_t*)(in.blob + C.idxOff);
    if (x.idx) g_freed.push_back({(uint8_t*)x.idx, g_frame});
    x = Trees();
    uint32_t k = 0;
    for (uint32_t c = 0; c < n; ++c) {
        if (ix[c * 12] != c * 8) { x.inst.clear(); return; }
        const W3dTerrainVertex *a = v + c * 8, *b = a + 1;
        const float ax = B.origin[0] + a->x * W3D_HLOD_POS_UNIT, ay = B.origin[1] + a->y * W3D_HLOD_POS_UNIT;
        const float ex = (b->x - a->x) * W3D_HLOD_POS_UNIT, ey = (b->y - a->y) * W3D_HLOD_POS_UNIT, len = sqrtf(ex * ex + ey * ey);
        bool found = false;
        for (; k < B.memberCount && !found; ++k) {
            const Instance* m = memberAt(t, in, B, k);
            if (!m) continue;
            const float px = m->pos[0] - ax, py = m->pos[1] - ay;
            const float off = len > 0.1f ? std::fabs(px * ey - py * ex) / len : 1e9f, along = len > 0.1f ? (px * ex + py * ey) / len : -1.0f;
            found = off < 0.75f && along > 0.0f && along < len;
            if (found) x.inst.push_back((int32_t)(m - t.instances.data()));
        }
        if (!found) { x.inst.clear(); return; }
    }
    for (int32_t i : x.inst) t.instances[(size_t)i].pictured = true;
    x.on.assign(x.inst.size(), 0);
}

// The pictures to draw this frame: of the trees that are about to dissolve, are gone, or are not there yet.
static void chooseTrees(Tile& t, const In& in, const W3dHlodCards& C, Trees& x, const float cam[3], const RenderSettings& rs, float line) {
    const float dx = cam[0] - x.at[0], dy = cam[1] - x.at[1], dz = cam[2] - x.at[2];
    constexpr float kStep = 3.0f;   // (looked at again after this many yards; the pictures come this much early)
    if (x.chosen && dx * dx + dy * dy + dz * dz < kStep * kStep && std::fabs(rs.doodadRange - x.range) < 0.25f && line == x.line &&
        !(x.again && (int32_t)(g_frame - x.again) >= 0)) return;
    x.chosen = true;
    x.again = 0;
    x.range = rs.doodadRange;
    x.line = line;
    for (int k = 0; k < 3; ++k) x.at[k] = cam[k];
    x.next.resize(x.inst.size());
    uint32_t on = 0;
    for (size_t c = 0; c < x.inst.size(); ++c) {
        const Instance& i = t.instances[(size_t)x.inst[c]];
        const Model* m = i.model;
        const bool gone = m->state == AssetState::Ready && !m->h;
        const bool there = m->drawable && m->h && rs.nowMs - std::max(m->drawableMs, t.readyMs) >= kFadeMs;
        const float r = i.radius > 0 ? i.radius : m->h ? m->h->radius * i.scale : 0.0f;
        const float ax = i.pos[0] - cam[0], ay = i.pos[1] - cam[1], az = i.pos[2] - cam[2];
        const float from = 0.75f * std::min(40.0f + rs.doodadRange * r, line) - 2.0f * kStep;
        const bool far = ax * ax + ay * ay + az * az > from * from;
        if (!there && !gone) x.again = g_frame + 10;
        x.next[c] = far || (!there && !gone);
        on += x.next[c];
    }
    if (x.next == x.on && (x.idx || x.count == on * 12)) return;
    if (x.idx) { g_freed.push_back({(uint8_t*)x.idx, g_frame}); x.idx = nullptr; }
    x.on = x.next;
    x.count = on * 12;
    if (!on || on == x.inst.size()) return;
    x.idx = (uint16_t*)linearAlloc(x.count * 2);
    if (!x.idx) { x.count = C.idxCount; x.again = g_frame + 60; return; }   // (no memory: all of them)
    uint16_t* w = x.idx;
    const uint16_t* ix = (const uint16_t*)(in.blob + C.idxOff);
    for (size_t c = 0; c < x.on.size(); ++c) if (x.on[c]) { std::memcpy(w, ix + c * 12, 24); w += 12; }
    GSPGPU_FlushDataCache(x.idx, x.count * 2);
}

// How near the block's members reach to the camera. Only the side of the line from..to matters: the answer of before is kept until
// the camera has moved far enough to change that.
static float nearestMember(Tile& t, const In& in, const W3dHlodBlock& B, int bi, const float cam[3], float from, float to) {
    Tile::HorizonBlock& h = t.hblocks[bi];
    if (h.known) {
        const float dx = cam[0] - h.at[0], dy = cam[1] - h.at[1], dz = cam[2] - h.at[2], moved = sqrtf(dx * dx + dy * dy + dz * dz);
        if (moved == 0.0f) return h.nearest;
        if (h.nearest - moved > to) return h.nearest - moved;
        if (h.nearest + moved < from) return h.nearest + moved;
    }
    h.nearest = 1.0e9f;
    h.known = true;
    for (int k = 0; k < 3; ++k) h.at[k] = cam[k];
    for (uint32_t k = 0; k < B.memberCount; ++k) {
        const Instance* x = memberAt(t, in, B, k);
        if (!x || !x->model || x->model->foliage) continue;
        float r = x->radius;
        if (r <= 0 && x->model->h) r = x->model->h->radius * x->scale;
        if (r <= 0) { if (x->model->state != AssetState::Ready) h.known = false; continue; }
        const float dx = x->pos[0] - cam[0], dy = x->pos[1] - cam[1], dz = x->pos[2] - cam[2];
        h.nearest = std::min(h.nearest, sqrtf(dx * dx + dy * dy + dz * dz) - r);
    }
    return h.nearest;
}

// 1 while some of the block's members are not there yet, then down to 0 over 300 ms.
static float heldBack(Tile& t, const In& in, const W3dHlodBlock& B, int bi, uint32_t nowMs) {
    Tile::HorizonBlock& h = t.hblocks[bi];
    if (h.real != 2) {
        bool all = true;
        for (uint32_t k = 0; k < B.memberCount && all; ++k) {
            const Instance* x = memberAt(t, in, B, k);
            const Model* m = x ? x->model : nullptr;
            if (!m || m->interior || (m->state == AssetState::Ready && !m->h)) continue;
            uint32_t born = std::max(m->drawableMs, t.readyMs);
            if (x->bldg && x->bldg <= t.bldgs.size() && m->building) {
                const Tile::Bldg& b = t.bldgs[x->bldg - 1];
                if (!b.open) all = false;
                born = std::max(born, b.openMs);
            }
            if (!m->drawable || nowMs - born < kFadeMs) all = false;
        }
        if (!all) { h.real = 1; return 1.0f; }
        h.realMs = h.real == 1 ? nowMs : nowMs - 1000;   // (never seen incomplete: nothing to hold)
        h.real = 2;
    }
    const uint32_t since = nowMs - h.realMs;
    return since < 300 ? 1.0f - (float)since * (1.0f / 300.0f) : 0.0f;
}

FrameInfo frame(const float cam[3], float reach, float switchDist, const std::vector<Tile*>& tiles, RenderSettings& rs) {
    FrameInfo fi;
    g_draws.clear();
    g_cardDraws.clear();
    ++g_frame;
    rs.hlodStamp = 0;
    if (!g_open) return fi;
    // what was freed a few frames ago (the GPU is done with it)
    for (size_t i = 0; i < g_freed.size();) {
        if (g_frame - g_freed[i].frame >= 3) { linearFree(g_freed[i].p); g_freed[i] = g_freed.back(); g_freed.pop_back(); }
        else ++i;
    }
    // the tiles read: into linear memory
    {
        std::vector<Done> done;
        LightLock_Lock(&g_lock);
        done.swap(g_done);
        LightLock_Unlock(&g_lock);
        for (Done& d : done) {
            if (d.index >= g_state.size() || g_state[d.index] != 1) continue;
            if (d.noMemory) { g_state[d.index] = 0; g_retryFrame = g_frame + kRetryFrames; continue; }
            if (!d.ok) { g_state[d.index] = 3; continue; }
            uint8_t* p = (uint8_t*)linearAlloc(d.data.size());
            if (!p) { g_state[d.index] = 0; g_retryFrame = g_frame + kRetryFrames; continue; }   // (asked again later)
            std::memcpy(p, d.data.data(), d.data.size());
            GSPGPU_FlushDataCache(p, d.data.size());
            In in;
            in.blob = p;
            in.size = (uint32_t)d.data.size();
            in.gen = ++g_gen;
            in.cards = g_h.version >= W3D_HLOD_VERSION ? w3d_hlod_cards(p, in.size) : nullptr;   // (checked once)
            g_in[d.index] = in;
            g_bytesIn += in.size;
            g_state[d.index] = 2;
        }
    }
    if (switchDist <= 0) return fi;   // (off: nothing far)
    // ask for the tiles in reach, drop those well out of it
    {
        bool asked = false;
        // (nearest first: a town's tiles are megabytes, the cap must not go to the far ones)
        std::vector<std::pair<float, uint32_t>> want;
        for (uint32_t i = 0; i < g_tiles.size(); ++i) {
            if (g_state[i] != 0) continue;
            const float d = rectDist(g_tiles[i].tx, g_tiles[i].ty, cam);
            if (d <= reach + 300.0f) want.push_back({d, i});
        }
        std::sort(want.begin(), want.end());
        uint32_t pending = 0;
        for (uint32_t i = 0; i < g_tiles.size(); ++i) if (g_state[i] == 1) pending += g_tiles[i].dataSize;
        if ((int32_t)(g_frame - g_retryFrame) < 0) want.clear();
        const uint32_t heapFree = streamerStats().heapFree;
        LightLock_Lock(&g_lock);
        for (const auto& [d, i] : want) {
            // (twice: a tile is in memory as read and as drawn for a moment)
            if (2ull * ((uint64_t)pending + g_tiles[i].dataSize) + kHeapSpare > heapFree) break;
            if (g_bytesIn + pending + g_tiles[i].dataSize > kMaxBytes) break;
            g_state[i] = 1;
            g_queue.push_back(i);
            pending += g_tiles[i].dataSize;
            asked = true;
        }
        LightLock_Unlock(&g_lock);
        if (asked) { LightEvent_Signal(&g_wake); fi.read = true; }
        std::vector<uint32_t> out;
        for (const auto& [i, in] : g_in)
            if (rectDist(g_tiles[i].tx, g_tiles[i].ty, cam) > reach + 700.0f) out.push_back(i);
        for (uint32_t i : out) dropTile(i);
    }
    if (++g_stamp == 0) g_stamp = 1;
    const uint32_t stamp = g_stamp;
    rs.hlodStamp = stamp;
    for (auto& [index, in] : g_in) {
        const W3dHlodTile& ht = g_tiles[index];
        Tile* t = nullptr;
        for (Tile* x : tiles) if (x->tx == ht.tx && x->ty == ht.ty) { t = x; break; }
        // the loaded tile's instances know their block (rebuilt when the tile's instances or these meshes changed)
        if (t && !t->plToInst.empty() &&
            (t->hlodGen != in.gen || t->hlodInst != t->instances.size() || t->hlodPl != t->plToInst.size())) {
            for (Instance& x : t->instances) { x.hblock = -1; x.pictured = false; }
            for (auto& h : t->hblocks) h = Tile::HorizonBlock();
            const W3dHlodBlock* bl = w3d_hlod_blocks(in.blob);
            for (uint32_t b = 0; b < w3d_hlod_block_count(in.blob); ++b) {
                const uint32_t* mem = (const uint32_t*)(in.blob + bl[b].memberOff);
                const int bi = bl[b].by * W3D_HLOD_BLOCKS + bl[b].bx;
                for (uint32_t k = 0; k < bl[b].memberCount; ++k)
                    if (mem[k] < t->plToInst.size() && t->plToInst[mem[k]] >= 0 && (size_t)t->plToInst[mem[k]] < t->instances.size())
                        t->instances[(size_t)t->plToInst[mem[k]]].hblock = (int8_t)bi;
            }
            if (g_atlas && in.cards) {
                in.trees.resize(w3d_hlod_block_count(in.blob));
                for (uint32_t b = 0; b < in.trees.size(); ++b) nameTrees(*t, in, bl[b], in.cards[b], in.trees[b]);
            }
            for (auto& ch : t->chunks) ch.ready = false;   // (the members are drawn farther: the coarse distance tests again)
            t->hlodGen = in.gen;
            t->hlodInst = (uint32_t)t->instances.size();
            t->hlodPl = (uint32_t)t->plToInst.size();
        }
        const bool mapped = t && t->hlodGen == in.gen;
        if (mapped) t->hlodPictures = stamp;
        const W3dHlodBlock* bl = w3d_hlod_blocks(in.blob);
        for (uint32_t b = 0; b < w3d_hlod_block_count(in.blob); ++b) {
            const W3dHlodBlock& B = bl[b];
            const float gx = std::max({0.0f, B.bmin[0] - cam[0], cam[0] - B.bmax[0]});
            const float gy = std::max({0.0f, B.bmin[1] - cam[1], cam[1] - B.bmax[1]});
            const float gz = std::max({0.0f, B.bmin[2] - cam[2], cam[2] - B.bmax[2]});
            const float d = sqrtf(gx * gx + gy * gy + gz * gz);
            if (d > reach) continue;
            // The dissolve band (lod_fade.hpp): stand-in and real thing change places over 48 yd centred on the switch. The trees'
            // pictures go by the block's own distance; the mesh also by its members': one reaching far out of its block (Lordaeron's
            // walls and gate belong to the Undercity WMO, whose groups sit in blocks hundreds of yards away) keeps the buildings
            // real while any of it is within the switch - its flat-coloured stand-in stood right in front of the gate. (The trees
            // went with it: a block's trees vanished 230 yards away, past the range of the real ones.)
            const float trees = !t ? 1.0f : rs.fadeIn ? lodfade::horizonTarget(d, switchDist, 48.0f) : (d < switchDist ? 0.0f : 1.0f);
            float alpha = trees, hold = 0.0f;
            const int bi = B.by * W3D_HLOD_BLOCKS + B.bx;
            if (mapped) {
                if (trees > 0.0f) {
                    const float near = nearestMember(*t, in, B, bi, cam, switchDist - 24.0f, switchDist - 8.0f);
                    if (near < switchDist - 24.0f) ++fi.nearByMember;
                    alpha = std::min(alpha, rs.fadeIn ? lodfade::memberTarget(near, switchDist, 48.0f) : near < switchDist - 24.0f ? 0.0f : 1.0f);
                }
                // (a tile that has just come in: its models follow later, the stand-in stays until they are there)
                if (alpha < 1.0f && d > 40.0f) hold = heldBack(*t, in, B, bi, rs.nowMs);
            } else if (t && t->plToInst.empty() && rs.nowMs - t->readyMs < 5000 && d > 40.0f) {
                hold = 1.0f;   // (the ground is in, its objects are not listed yet: the stand-in does not leave before them)
            }
            // (the trees one by one where they are known: a block is 133 yards deep, the range of a tree often ends inside it)
            Trees* own = mapped && b < in.trees.size() && !in.trees[b].inst.empty() ? &in.trees[b] : nullptr;
            if (own) chooseTrees(*t, in, in.cards[b], *own, cam, rs, switchDist + 24.0f);
            const float meshShown = std::max(hold, lodfade::comingIn(alpha));
            const float treesShown = own ? (own->count ? 1.0f : 0.0f) : std::max(hold, lodfade::comingIn(trees));
            if (t && meshShown <= 0.0f && treesShown <= 0.0f) continue;   // near: the real buildings (a tile not loaded: its mesh even near - not a hole)
            if (!t && d < switchDist) {   // WoWVita: drawn near only because its tile is not loaded (diagnostics)
                ++fi.nearStandIns;
                if (fi.nearTx < 0 || d < fi.nearDist) { fi.nearTx = (int8_t)ht.tx; fi.nearTy = (int8_t)ht.ty; fi.nearDist = d; }
            }
            if (mapped) { t->hlodFar[bi] = stamp; t->hlodAlpha[bi] = alpha; }
            // the PVS: a covered tile's block whose members cannot be seen from here is not drawn at all
            if (rs.pvsOn && mapped && t->pvsStamp == rs.pvsStamp && d <= rs.pvsMaxDist) {
                bool any = false;
                const uint32_t* mem = (const uint32_t*)(in.blob + B.memberOff);
                for (uint32_t k = 0; k < B.memberCount && !any; ++k) {
                    const int32_t ii = mem[k] < t->plToInst.size() ? t->plToInst[mem[k]] : -1;
                    any = ii >= 0 && (size_t)ii < t->instances.size() && t->instances[(size_t)ii].pvsStamp == rs.pvsStamp;
                }
                if (!any) { ++fi.hidden; continue; }
            }
            if (rs.pvsOn && rs.pvsFarHidden && d > rs.pvsFarR) { ++fi.hidden; continue; }
            const int l = d < g_h.levelDist[0] ? 0 : d < g_h.levelDist[1] ? 1 : 2;
            if (g_atlas)   // v3: the block's trees, as pictures (every level)
                if (const W3dHlodCards* cs = in.cards)
                    if (cs[b].idxCount && treesShown > 0.0f) {
                        Draw cd;
                        cd.verts = (const W3dTerrainVertex*)(in.blob + cs[b].vertOff);
                        cd.idx = (const uint16_t*)(in.blob + cs[b].idxOff);
                        cd.count = cs[b].idxCount;
                        if (own) {
                            cd.count = own->count;
                            if (own->idx) cd.idx = own->idx;
                        }
                        float r2 = 0;
                        for (int k = 0; k < 3; ++k) {
                            cd.origin[k] = B.origin[k];
                            cd.center[k] = 0.5f * (B.bmin[k] + B.bmax[k]);
                            r2 += 0.25f * (B.bmax[k] - B.bmin[k]) * (B.bmax[k] - B.bmin[k]);
                        }
                        cd.radius = sqrtf(r2);
                        cd.alpha = treesShown;
                        g_cardDraws.push_back(cd);
                        fi.cardTris += cd.count / 3;
                    }
            if (!B.idxCount[l] || meshShown <= 0.0f) continue;
            Draw dr;
            dr.verts = (const W3dTerrainVertex*)(in.blob + B.vertOff[l]);
            dr.idx = (const uint16_t*)(in.blob + B.idxOff[l]);
            dr.count = B.idxCount[l];
            float r2 = 0;
            for (int k = 0; k < 3; ++k) {
                dr.origin[k] = B.origin[k];
                dr.center[k] = 0.5f * (B.bmin[k] + B.bmax[k]);
                r2 += 0.25f * (B.bmax[k] - B.bmin[k]) * (B.bmax[k] - B.bmin[k]);
            }
            dr.radius = sqrtf(r2);
            dr.alpha = meshShown;
            g_draws.push_back(dr);
            ++fi.blocks;
            fi.tris += dr.count / 3;
        }
    }
    fi.tiles = (uint16_t)g_in.size();
    fi.bytes = g_bytesIn;
    return fi;
}

}  // namespace hlod
