// c3d_gl.cpp — citro3d re-implemented on OpenGL ES 2 (vitaGL on the PS Vita, Mesa on the PC test build).
//
// The game keeps talking citro3d; this file turns the PICA200 state it sets into GL state:
//   * float uniforms: the 96-register file C3D_FVUnif (citro3d's own globals, written by the inline helpers in
//     uniforms.h) is uploaded as "uniform vec4 c[N]" to the vertex shaders made by tools/pica2glsl.py;
//   * the six TEV combiner stages become a generated fragment shader (cached per configuration);
//   * textures stay in PICA format in their CPU-side buffer (tex->data, which the game fills directly, with
//     C3D_TexLoadImage or with copies) and are converted + uploaded to GL lazily when bound after a change;
//   * render targets are framebuffer objects; at C3D_FrameEnd the two screens are composed onto the display.
//   * WoWVita: the citro3d calls only record; a drawing thread of its own carries the records out (see "the drawing thread").
// Coordinate conventions: projection matrices are made without the 3DS screen tilt (see maths/tilt.c); PICA samples
// t=1 at the top of the image, GL at t=0, so the fragment shader flips t except for render-target textures.
#include <citro3d.h>
#if defined(__vita__)
#include <psp2/gxm.h>   // sceGxmTransferFinish (WoWVita: uploadDxtNative)
#endif

#include "gxm_replay.hpp"
#include "gxm_direct.hpp"
#if defined(__vita__)
static_assert(sizeof(SceGxmTexture) == gxmreplay::kTexBytes && sizeof(SceGxmColorSurface) == gxmreplay::kColorBytes &&
              sizeof(SceGxmDepthStencilSurface) == gxmreplay::kDepthBytes, "gxm_replay.hpp copies these");
#endif

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <atomic>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>
#include <sys/stat.h>   // mkdir (the shader cache)
#include <pthread.h>

#include "gl_inc.h"
#include "platform.h"
#include "panel_chrome.hpp"
#include "w3d_dxt.h"
#include "dirty_view_range.hpp"
#include "geometry_view.hpp"
#include "command_ring.hpp"

// ------------------------------------------------------------------ citro3d's uniform globals
C3D_FVec C3D_FVUnif[2][C3D_FVUNIF_COUNT];
C3D_IVec C3D_IVUnif[2][C3D_IVUNIF_COUNT];
u16 C3D_BoolUnifs[2];
int C3D_FVFirst[2] = {C3D_FVUNIF_COUNT, C3D_FVUNIF_COUNT}, C3D_FVEnd[2] = {};
bool C3D_IVUnifDirty[2][C3D_IVUNIF_COUNT];
bool C3D_BoolUnifsDirty[2];

#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif
#ifndef GL_COMPRESSED_RGB_S3TC_DXT1_EXT
#define GL_COMPRESSED_RGB_S3TC_DXT1_EXT 0x83F0
#define GL_COMPRESSED_RGBA_S3TC_DXT1_EXT 0x83F1
#define GL_COMPRESSED_RGBA_S3TC_DXT3_EXT 0x83F2
#define GL_COMPRESSED_RGBA_S3TC_DXT5_EXT 0x83F3
#endif
#ifndef GL_ETC1_RGB8_OES
#define GL_ETC1_RGB8_OES 0x8D64
#endif
#ifndef GL_MIN_EXT
#define GL_MIN_EXT 0x8007
#define GL_MAX_EXT 0x8008
#endif

namespace {

void logf(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void logf(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

// ================================================================== textures
struct TexRec {
    GLuint gl = 0;
    bool dirty = true;
    bool target = false;      // colour buffer of a render target: GL owns the pixels, never uploaded from data
    u16 width = 0, height = 0;
    GPU_TEXCOLOR fmt = GPU_RGBA8;
    int maxLevel = 0;
    u32 total = 0;            // bytes of data incl. mip levels
    u32 appliedParam = 0xFFFFFFFF;
    bool skipped = false;     // WoWVita: an upload was put off for lack of GPU memory (uploadFits)
    uintptr_t chip = 0;       // the chip's description of it (W3D_DIRECT; 0: not asked for yet)
    bool flushed = false;     // WoWVita: the game has written (flushed) its data since it was made: ready to upload early
};

std::mutex g_texLock;                         // the streamer's threads flush their buffers too
std::map<uintptr_t, TexRec> g_texByData;      // keyed by the start of tex->data
std::atomic<u32> g_texGen{1};                 // up with every record erased (g_texLock held): the render thread's cache below is then stale
struct TexCache { uintptr_t key = 0; u32 gen = 0; TexRec* rec = nullptr; };
TexCache g_texCache[512];
std::vector<uintptr_t> g_eagerQ;              // WoWVita: textures flushed since, to upload ahead of their first draw
std::vector<GLuint> g_glTexToDelete;          // GL work happens on the render thread only

TexRec* findTexContaining(const void* p) {
    uintptr_t a = (uintptr_t)p;
    auto it = g_texByData.upper_bound(a);
    if (it == g_texByData.begin()) return nullptr;
    --it;
    if (a >= it->first && a < it->first + std::max<u32>(it->second.total, 1)) return &it->second;
    return nullptr;
}

// ================================================================== vertex / index buffers
// The 3DS GPU reads vertices and indices straight from linear / VRAM memory. Handing those pointers to GL as client
// arrays makes vitaGL copy every buffer on every draw. So every linear / VRAM allocation is known here (ctru_common.cpp
// tells), and the ranges draws read from it become GL buffers ("views"): one per vertex buffer start (bc.ptr, as long as
// the highest vertex any draw used) and one per index list. A view is uploaded once; afterwards only what the game
// flushes (GSPGPU_FlushDataCache: the 3DS needs that flush before the GPU reads new data) is sent again.
// Views are small on purpose: vitaGL copies a whole buffer when one in use is changed, and the streamer's pools are
// tens of MB in one allocation (a buffer per allocation stalled 140-450 ms at every new tile).
struct View {
    u32 len = 0;
    GLuint gl = 0;
    uintptr_t chip = 0;       // where the buffer lies for the chip (W3D_DIRECT)
    u32 dirtyLo = 0xFFFFFFFF, dirtyHi = 0;   // flushed since the last upload (offsets in the view)
    int maxCount = -1;                        // index views: the count maxIndex belongs to (-1: not known)
    u32 maxIndex = 0;
    bool maxU16 = false;
    std::unordered_map<uint64_t, u32> indexRanges; // maxima for slices of a shared index buffer
};
struct BufRec {
    u32 size = 0;
    std::map<uintptr_t, View> views;          // by canonical start address
    compat::GeometrySpans geometry;
};
// (never destroyed: linear memory is still freed by other static destructors at exit)
std::mutex& g_bufLock = *new std::mutex;    // allocations come and go on the streamer's threads too
std::map<uintptr_t, BufRec>& g_bufs = *new std::map<uintptr_t, BufRec>;   // every linear / VRAM allocation
std::vector<GLuint>& g_glBufToDelete = *new std::vector<GLuint>;
bool g_useVbo = true;                        // W3D_NO_VBO=1 (PC test): the old client arrays, for comparison

// the allocation containing address a (g_bufLock held)
std::map<uintptr_t, BufRec>::iterator allocOf(uintptr_t a) {
    auto it = g_bufs.upper_bound(a);
    if (it == g_bufs.begin()) return g_bufs.end();
    --it;
    return a < it->first + it->second.size ? it : g_bufs.end();
}

// Render-thread snapshots contain only GL names and numeric draw metadata.
// No pointer into a map survives on the unlocked path. Workers invalidate
// the canonical view before changing it. GL deletion still runs on the
// render thread at FrameBegin. Bucket collisions only cause extra misses.
std::atomic<u32> g_viewEpoch[4096]{};
inline std::atomic<u32>& viewEpoch(uintptr_t base) {
    return g_viewEpoch[((base >> 7) ^ (base >> 19)) & 4095];
}
inline void invalidateView(uintptr_t base) {
    viewEpoch(base).fetch_add(1, std::memory_order_release);
}
struct CleanView {
    uintptr_t address;
    u32 epoch, bytes, offset, maximum;
    GLuint gl;
    uint8_t width;
    uintptr_t chip;
};
struct CleanSet { CleanView entry[4]; unsigned replace; };
CleanSet g_cleanViews[1024]{};
inline CleanSet& cleanSet(uintptr_t address) {
    const u32 h = (u32)(address >> 1) * 2654435769u;
    return g_cleanViews[(h ^ (h >> 16)) & 1023];
}

void markDirtyRange(const void* p, u32 size) {
    if (!p || !size) return;
    uintptr_t a = (uintptr_t)p, e = a + size;
    {
        std::lock_guard<std::mutex> g(g_texLock);
        auto it = g_texByData.upper_bound(a);
        if (it != g_texByData.begin()) --it;
        for (; it != g_texByData.end() && it->first < e; ++it)
            if (it->first + it->second.total > a) {
                it->second.dirty = true;
                if (!it->second.target) {
                    if (!it->second.flushed || it->second.gl) g_eagerQ.push_back(it->first);
                    it->second.flushed = true;
                }
            }
    }
    std::lock_guard<std::mutex> g(g_bufLock);
    auto it = g_bufs.upper_bound(a);
    if (it != g_bufs.begin()) --it;
    for (; it != g_bufs.end() && it->first < e; ++it) {
        if (it->first + it->second.size <= a) continue;
        // A narrow flush cannot affect a view starting at or beyond its
        // exclusive end. Skip that ordered-map suffix instead of scanning
        // every view in a large streaming pool for every cache flush.
        compat::visitViewsBefore(it->second.views, e, [&](uintptr_t viewStart, View& v) {
            const uintptr_t lo = std::max(a, viewStart), hi = std::min(e, viewStart + v.len);
            if (lo >= hi) return;
            invalidateView(viewStart);
            v.dirtyLo = std::min(v.dirtyLo, (u32)(lo - viewStart));
            v.dirtyHi = std::max(v.dirtyHi, (u32)(hi - viewStart));
            v.maxCount = -1;
            v.indexRanges.clear();
        });
    }
}

// The GL buffer holding at least `need` bytes from p (made / brought up to date now, bound to target); 0 when p is not
// GPU memory. *maxIndex (index views of `count` u8 / u16 indices): the largest index, kept until the data changes.
// WoWVita profiler: what the draw path does, counted (compatGlStats; the game takes the differences per frame). drawMs: the time inside
// C3D_DrawArrays / C3D_DrawElements (this file's state work plus the GL driver's), measured only while the profiler asks for it.
struct GlCounters {
    uint32_t draws = 0, tris = 0, programSwitches = 0, uniformCalls = 0, bufferViews = 0, bufferUploads = 0, texBindCalls = 0;
    uint64_t bufferUploadBytes = 0;
    uint32_t timerCalls = 0;   // the clock reads the timers below made
    double drawMs = 0, viewMs = 0, texMs = 0, driverMs = 0;   // (the parts of drawMs; profiler only)
};
GlCounters g_gl;
std::atomic<bool> g_noDraws{false}, g_noPixels{false}, g_timeGpu{false};   // the floor test (compatFloorTest)
std::atomic<float> g_gpuMs{0};
std::atomic<int> g_replayStep{0};   // 1..3: the frame replay is on its way
gxmreplay::Result g_replay;
std::atomic<bool> g_glTiming{false};   // (the game sets it, the drawing thread reads it)
// A switch read at every draw: relaxed. The plain read of an atomic is a full memory barrier on the Vita, which waits for
// every write on its way to memory; a draw made some thirty of them.
inline bool isOn(const std::atomic<bool>& b) { return b.load(std::memory_order_relaxed); }

// glBindBuffer without the repeats (a draw binds a handful of buffers; 0xFFFFFFFF: not known)
GLuint g_arrayBuf = 0xFFFFFFFF, g_elemBuf = 0xFFFFFFFF;
inline void bindBuf(GLenum target, GLuint id) {
    GLuint& cur = target == GL_ARRAY_BUFFER ? g_arrayBuf : g_elemBuf;
    if (cur == id) return;
    cur = id;
    glBindBuffer(target, id);
}

double nowMs();
// time spent in a part of the draw path, added to *acc (only while the profiler asks)
struct PartTimer {
    double* acc; double t0;
    explicit PartTimer(double* a) : acc(isOn(g_glTiming) ? a : nullptr), t0(acc ? nowMs() : 0.0) { if (acc) g_gl.timerCalls += 2; }
    ~PartTimer() { if (acc) *acc += nowMs() - t0; }
};

// the last views looked up (render thread): the allocation and the view of an address, valid until an allocation changes
u32 g_cleanHits = 0;
u32 g_bufGen = 1;   // (g_bufLock held to change it)
struct ViewCache {
    uintptr_t key = 0, base = 0, allocEnd = 0;
    u32 gen = 0;
    View* v = nullptr;
    compat::GeometrySpan span{};
    bool shared = false;
    uint8_t width = 0;
    u32 requested = 0;
};
ViewCache g_viewCache[512];
uintptr_t g_viewChip = 0;   // the chip's address of the buffer viewFor found last

// Draws that skip the GL library (directDraw) are not known to it: it would write into, or free, a buffer the chip still
// reads. So with W3D_DIRECT nothing the chip may have seen is written again: new contents get a new buffer or texture, and the old
// one is deleted when no frame on its way can use it.
bool g_direct = W3D_DIRECT;
u32 g_frameNo = 0;
constexpr u32 kGraveFrames = 6;
struct Grave { GLuint id; u32 frame; };
std::vector<Grave> g_oldTex, g_oldBuf;
inline void buryAll(std::vector<GLuint>& from, std::vector<Grave>& to) {
    for (GLuint id : from) to.push_back({id, g_frameNo});
    from.clear();
}
// the ids whose time has come (all at once while direct drawing is not built in)
std::vector<GLuint> ripe(std::vector<Grave>& v) {
    std::vector<GLuint> r;
    size_t n = 0;
    for (const Grave& g : v) if (!W3D_DIRECT || g_frameNo - g.frame >= kGraveFrames) r.push_back(g.id); else v[n++] = g;
    v.resize(n);
    return r;
}
inline uintptr_t chipBuffer(GLenum target, u32 len) {   // (the buffer is bound)
#if W3D_DIRECT
    return (uintptr_t)glMapBufferRange(target, 0, len, GL_MAP_READ_BIT);   // (read: vitaGL hands out the memory itself, unchanged)
#else
    (void)target; (void)len;
    return 0;
#endif
}

GLuint viewFor(const void* p, u32 need, GLenum target, int count = -1, bool u16idx = false,
               u32* maxIndex = nullptr, uintptr_t* byteOffset = nullptr) {
    if (byteOffset) *byteOffset = 0;
    if (!g_useVbo || !p || !need) return 0;
    const uintptr_t a = (uintptr_t)p;
    const uint8_t width = maxIndex ? (u16idx ? 2 : 1) : 0;
    ++g_gl.bufferViews;
    const u32 requested = need;
    auto& bucket = cleanSet(a);
    const bool cacheable = width ? (byteOffset && count > 0 && (u32)count == (need >> (width - 1)) && !(need & (width - 1)) &&
                                     target == GL_ELEMENT_ARRAY_BUFFER) : target == GL_ARRAY_BUFFER;
    if (cacheable) {
        for (const CleanView& hit : bucket.entry) {
            if (hit.address != a || hit.width != width || (width ? hit.bytes != need : hit.bytes < need)) continue;
            if (hit.epoch != viewEpoch(a - hit.offset).load(std::memory_order_acquire)) continue;
            if (width) { *byteOffset = hit.offset; *maxIndex = hit.maximum; }
            ++g_cleanHits;
            g_viewChip = hit.chip;
            bindBuf(target, hit.gl);
            return hit.gl;
        }
    }
    std::lock_guard<std::mutex> g(g_bufLock);
    ViewCache& vc = g_viewCache[((a >> 2) ^ (a >> 11) ^ (a >> 19)) & 511];
    if (vc.key != a || vc.gen != g_bufGen || (!vc.shared && (vc.width != width || vc.requested != need)) ||
        (vc.shared && !compat::matchesSpan(vc.base, vc.span, a, need, width))) {
        auto al = allocOf(a);
        if (al == g_bufs.end()) return 0;
        auto sp = compat::findSpan(al->second.geometry, a, need, width);
        const bool shared = sp != al->second.geometry.end();
        const uintptr_t base = shared ? sp->first : a;
        vc = {a, base, al->first + al->second.size, g_bufGen,
              &al->second.views[base], shared ? sp->second : compat::GeometrySpan{}, shared, width, need};
    }
    const uintptr_t base = vc.base;
    const u32 room = (u32)(vc.allocEnd - base);
    if (need > vc.allocEnd - a) return 0; // never scan past the owning allocation
    if (vc.shared) need = vc.span.bytes; // one upload, no growth as LOD/visibility changes
    if (!need || need > room) return 0;
    View& v = *vc.v;
    if (W3D_DIRECT && v.gl && (v.len < need || v.dirtyLo < v.dirtyHi)) {   // (see g_direct)
        g_oldBuf.push_back({v.gl, g_frameNo});
        v.gl = 0;
    }
    if (!v.gl || v.len < need) {
        if (!v.gl) glGenBuffers(1, &v.gl);
        bindBuf(target, v.gl);
        v.len = std::max(need, v.len);
        glBufferData(target, v.len, (const void*)base, GL_STATIC_DRAW);
        v.chip = chipBuffer(target, v.len);
        ++g_gl.bufferUploads; g_gl.bufferUploadBytes += v.len;
        v.dirtyLo = 0xFFFFFFFF;
        v.dirtyHi = 0;
        v.maxCount = -1;
        v.indexRanges.clear();
    } else {
        bindBuf(target, v.gl);
        if (v.dirtyLo < v.dirtyHi) {
            glBufferSubData(target, v.dirtyLo, v.dirtyHi - v.dirtyLo, (const u8*)base + v.dirtyLo);
            ++g_gl.bufferUploads; g_gl.bufferUploadBytes += v.dirtyHi - v.dirtyLo;
            v.dirtyLo = 0xFFFFFFFF;
            v.dirtyHi = 0;
        }
    }
    g_viewChip = v.chip;
    if (byteOffset) *byteOffset = a - base;
    if (maxIndex) {
        const auto scan = [&]() {
            u32 m = 0;
            if (u16idx) { const u16* q = (const u16*)p; for (int i = 0; i < count; ++i) m = std::max<u32>(m, q[i]); }
            else { const u8* q = (const u8*)p; for (int i = 0; i < count; ++i) m = std::max<u32>(m, q[i]); }
            return m;
        };
        if (vc.shared) {
            const uint64_t key = compat::indexRangeKey((u32)(a - base), (u32)count);
            auto it = v.indexRanges.find(key);
            if (it == v.indexRanges.end()) it = v.indexRanges.emplace(key, scan()).first;
            *maxIndex = it->second;
        } else {
            if (v.maxCount != count || v.maxU16 != u16idx) {
                v.maxIndex = scan();
                v.maxCount = count;
                v.maxU16 = u16idx;
            }
            *maxIndex = v.maxIndex;
        }
    }
    if (cacheable && vc.shared && v.gl) {
        auto* slot = &bucket.entry[bucket.replace++ & 3];
        for (auto& old : bucket.entry)
            if (old.address == a && old.width == width) { slot = &old; break; }
        *slot = {a, viewEpoch(base).load(std::memory_order_relaxed), width ? requested : vc.span.bytes,
                 (u32)(a - base), width ? *maxIndex : 0, v.gl, width, v.chip};
    }
    return v.gl;
}

int fmtBits(GPU_TEXCOLOR f) {
    switch (f) {
        case GPU_RGBA8: return 32;
        case GPU_RGB8: return 24;
        case GPU_RGBA5551: case GPU_RGB565: case GPU_RGBA4: case GPU_LA8: case GPU_HILO8: return 16;
        case GPU_L8: case GPU_A8: case GPU_LA4: case GPU_ETC1A4: return 8;
        case GPU_L4: case GPU_A4: case GPU_ETC1: case GPU_DXT1: return 4;
        case GPU_DXT3: case GPU_DXT5: return 8;
        default: return 32;
    }
}

inline u32 morton8(u32 x, u32 y) {
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// PICA 8x8 tiles (Morton inside) -> rows top to bottom, bpp bytes per texel.
void detile(const u8* src, u8* dst, int w, int h, int bpp) {
    const int tilesX = w / 8;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const u32 si = ((u32)((y >> 3) * tilesX + (x >> 3)) * 64 + morton8(x & 7, y & 7)) * bpp;
            memcpy(dst + ((size_t)y * w + x) * bpp, src + si, bpp);
        }
}

// 4-bit formats: two texels a byte, low nibble first, in tile/Morton order.
void detile4(const u8* src, u8* dst, int w, int h) {
    const int tilesX = w / 8;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const u32 i = (u32)((y >> 3) * tilesX + (x >> 3)) * 64 + morton8(x & 7, y & 7);
            const u8 b = src[i >> 1];
            const u8 n = (i & 1) ? (b >> 4) : (b & 0xF);
            dst[(size_t)y * w + x] = (u8)(n * 17);
        }
}

const int kEtcMod[8][4] = {{2, 8, -2, -8}, {5, 17, -5, -17}, {9, 29, -9, -29}, {13, 42, -13, -42},
                           {18, 60, -18, -60}, {24, 80, -24, -80}, {33, 106, -33, -106}, {47, 183, -47, -183}};
inline int clamp255(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

// One standard ETC1 block (big-endian value v) -> 4x4 RGB, out[y*4+x].
void etc1DecodeBlock(u64 v, u8 out[16][3]) {
    const bool diff = (v >> 33) & 1, flip = (v >> 32) & 1;
    int c[2][3];
    if (diff) {
        const int r = (int)((v >> 59) & 31), g = (int)((v >> 51) & 31), b = (int)((v >> 43) & 31);
        auto sx = [](int d) { return d >= 4 ? d - 8 : d; };
        const int dr = sx((int)((v >> 56) & 7)), dg = sx((int)((v >> 48) & 7)), db = sx((int)((v >> 40) & 7));
        const int base[3] = {r, g, b}, delta[3] = {dr, dg, db};
        for (int k = 0; k < 3; ++k) {
            const int a = base[k], s = (a + delta[k]) & 31;
            c[0][k] = (a << 3) | (a >> 2);
            c[1][k] = (s << 3) | (s >> 2);
        }
    } else {
        const int sh[3] = {60, 52, 44};
        for (int k = 0; k < 3; ++k) {
            const int a = (int)((v >> sh[k]) & 15), b = (int)((v >> (sh[k] - 4)) & 15);
            c[0][k] = a * 17;
            c[1][k] = b * 17;
        }
    }
    const int cw[2] = {(int)((v >> 37) & 7), (int)((v >> 34) & 7)};
    for (int x = 0; x < 4; ++x)
        for (int y = 0; y < 4; ++y) {
            const int i = x * 4 + y;
            const int idx = (int)(((v >> (i + 16)) & 1) << 1 | ((v >> i) & 1));
            const int sub = flip ? (y >= 2) : (x >= 2);
            const int m = kEtcMod[cw[sub]][idx];
            for (int k = 0; k < 3; ++k) out[y * 4 + x][k] = (u8)clamp255(c[sub][k] + m);
        }
}

// PICA ETC1 / ETC1A4 level -> standard ETC1 blocks in raster order (etcOut) or RGBA8 rows (rgbaOut).
void etcLevel(const u8* src, int w, int h, bool alpha, u8* etcOut, u8* rgbaOut) {
    const int bw = std::max(1, w / 4), bh = std::max(1, h / 4), tilesX = std::max(1, w / 8);
    const int blk = alpha ? 16 : 8;
    for (int by = 0; by < bh; ++by)
        for (int bx = 0; bx < bw; ++bx) {
            const int tile = (by >> 1) * tilesX + (bx >> 1), sub = (by & 1) * 2 + (bx & 1);
            const u8* p = src + ((size_t)tile * 4 + sub) * blk;
            const u8* a = alpha ? p : nullptr;
            const u8* e = alpha ? p + 8 : p;
            u64 v = 0;
            for (int i = 7; i >= 0; --i) v = (v << 8) | e[i];   // little-endian in memory = the big-endian ETC1 value
            if (etcOut) {
                u8* o = etcOut + ((size_t)by * bw + bx) * 8;
                for (int i = 0; i < 8; ++i) o[i] = (u8)(v >> (56 - 8 * i));
            }
            if (rgbaOut) {
                u8 px[16][3];
                etc1DecodeBlock(v, px);
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x) {
                        const int X = bx * 4 + x, Y = by * 4 + y;
                        if (X >= w || Y >= h) continue;
                        u8* o = rgbaOut + ((size_t)Y * w + X) * 4;
                        o[0] = px[y * 4 + x][0];
                        o[1] = px[y * 4 + x][1];
                        o[2] = px[y * 4 + x][2];
                        if (a) {
                            const u8 byte = a[2 * x + y / 2];
                            o[3] = (u8)(((y & 1) ? (byte >> 4) : (byte & 15)) * 17);
                        } else {
                            o[3] = 255;
                        }
                    }
            }
        }
}

GLenum glWrap(u32 w) {
    switch (w & 3) {
        case GPU_CLAMP_TO_EDGE: return GL_CLAMP_TO_EDGE;
        case GPU_MIRRORED_REPEAT: return GL_MIRRORED_REPEAT;
        case GPU_REPEAT: return GL_REPEAT;
        default: return GL_CLAMP_TO_EDGE;   // CLAMP_TO_BORDER: not in GLES2
    }
}

void texChanged() {   // the chip has a copy of the description of every texture set: they are to be set again
#if W3D_DIRECT
    for (gxmdirect::Word& t : gxmdirect::live.tex) t = 0;
#endif
}
void applyParams(TexRec& r, u32 param) {
    if (r.appliedParam == param) return;
    r.appliedParam = param;
    texChanged();
    const bool mag = (param >> 1) & 1, min = (param >> 2) & 1, mip = (param >> 24) & 1;
    GLenum minf = min ? GL_LINEAR : GL_NEAREST;
    if (r.maxLevel > 0 && !r.target)
        minf = min ? (mip ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST) : (mip ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, mag ? GL_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, minf);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, glWrap(param >> 12));
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, glWrap(param >> 8));
}

std::vector<u8> g_conv, g_conv2;
std::atomic<int> g_dxtMode = 0;   // WoWVita: DXT textures 0 none yet, 1 sampled natively, 2 decoded to RGBA8 (GL refused them)

// Converts every level of the PICA data into GL. Called with the texture bound.
// WoWVita: the GPU library's own memory (vitaGL: textures, buffers). An upload it cannot hold must not be tried: vitaGL
// reallocates a compressed texture level by level and copies into a failed allocation (a NULL write - the crash of
// build 6 loading Vita packs). Such a texture stays as it is (drawn untextured) and is tried again when it is next drawn.
uint32_t g_texSkipped = 0, g_texSkippedBytes = 0;
// WoWVita build 13: vglMemFree asks the C library's heap for its statistics, which walks every block in the heap - the more
// the game has loaded, the slower (the likely cause of Undercity's frames slowing from 60 to 160 ms over ten minutes: it ran every frame and
// for every texture). Now asked at most twice a second; meanwhile what this file uploads is taken off the answer.
size_t g_memFreeCached = 0;
double g_memFreeAt = -1.0;
float g_memAskMs = 0;
double nowMs();
// Build 19: the build 18 log showed the question itself growing from 4 to 38 ms over ten minutes (the heap walk), and asked
// twice a second that was the slow build-up of hitches. Now it is asked once, then kept as an estimate - uploads taken off,
// deleted textures given back - and asked again only when the estimate gets low (at most every 10 s), or every 5 minutes.
size_t gpuMemFree() {
#if defined(__vita__)
    const double t = nowMs();
    const bool low = g_memFreeCached < (48u << 20);
    if (g_memFreeAt < 0 || (low && t - g_memFreeAt >= 10000.0) || t - g_memFreeAt >= 300000.0) {
        g_memFreeCached = vglMemFree(VGL_MEM_ALL);
        g_memFreeAt = nowMs();
        g_memAskMs = (float)(g_memFreeAt - t);   // (the perf log reports it: compatTexMemory)
    }
    return g_memFreeCached;
#else
    return (size_t)-1;   // (no limit: the PC)
#endif
}
void gpuMemUsed(size_t bytes) { g_memFreeCached = g_memFreeCached > bytes ? g_memFreeCached - bytes : 0; }
void gpuMemGiven(size_t bytes) { g_memFreeCached += bytes; }
bool uploadFits(const TexRec& r) {
    const bool native = r.fmt == GPU_ETC1 || r.fmt == GPU_DXT1 || r.fmt == GPU_DXT3 || r.fmt == GPU_DXT5;
    // what the GPU copy takes: the native blocks, else RGBA8 / 16-bit with its mipmaps; twice that while vitaGL reallocates
    const size_t need = native ? r.total : (size_t)r.width * r.height * 4 * 4 / 3;
    return gpuMemFree() > need * 2 + (6u << 20);   // (6 MB kept for render targets, vertex buffers and the frame)
}

// WoWVita: a DXT texture's levels straight to the GPU. vitaGL copies a compressed level into the texture with an
// asynchronous GPU transfer and grows the texture's buffer (realloc) for each further level: a level that arrives while the
// previous level's transfer is still running is moved under it - the GPU writes into freed memory (the build 8 crashes in
// vgl_realloc / the garbage collector, the garbled sprites on the login screen). So: level 0, wait for its transfer, then
// the smallest level (the one realloc to the whole chain's size), then the others into that buffer, which no longer moves.
// False (nothing kept) when the GL library refuses the format.
bool uploadDxtNative(TexRec& r, const u8* data, int levels) {
    const GLenum f = r.fmt == GPU_DXT3 ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
                   : r.fmt == GPU_DXT5 ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
                   : GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;   // (punch-through texels: black, alpha 0 - as WoW draws them)
    u32 offs[16], sizes[16];
    int ws[16], hs[16];
    levels = std::min(levels, 16);
    for (int l = 0, off = 0; l < levels; ++l) {
        ws[l] = std::max(8, r.width >> l);
        hs[l] = std::max(8, r.height >> l);
        sizes[l] = (u32)ws[l] * hs[l] * fmtBits(r.fmt) / 8;
        offs[l] = (u32)off;
        off += (int)sizes[l];
    }
    int order[16], n = 0;
    order[n++] = 0;
    if (levels > 1) order[n++] = levels - 1;
    for (int l = 1; l < levels - 1; ++l) order[n++] = l;
    while (glGetError() != GL_NO_ERROR) {}
    for (int k = 0; k < n; ++k) {
        const int l = order[k];
        glCompressedTexImage2D(GL_TEXTURE_2D, l, f, ws[l], hs[l], 0, (GLsizei)sizes[l], data + offs[l]);
        if (glGetError() != GL_NO_ERROR) { g_dxtMode = 2; return false; }
#if defined(__vita__)
        if (k == 0 && n > 1) sceGxmTransferFinish();   // level 0's transfer done before the buffer is grown (moved)
#endif
    }
    g_dxtMode = 1;
    return true;
}

void uploadTex(TexRec& r, const u8* data) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    const bool etc = r.fmt == GPU_ETC1 || r.fmt == GPU_ETC1A4;
    const bool dxt = r.fmt == GPU_DXT1 || r.fmt == GPU_DXT3 || r.fmt == GPU_DXT5;
    const bool compressed = r.fmt == GPU_ETC1 || dxt;
    int levels = r.maxLevel + 1;
    if (!compressed) levels = 1;   // the GPU makes the smaller levels (vitaGL ignores level data of plain formats)
    if (dxt) {
        if (g_dxtMode == 0 && getenv("W3D_DXT_DECODE")) g_dxtMode = 2;
        if (g_dxtMode != 2 && uploadDxtNative(r, data, levels)) {
#if !defined(__vita__)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, r.maxLevel);
#endif
            r.appliedParam = 0xFFFFFFFF;
            return;
        }
        // (refused by the GL library: every DXT texture is decoded below from now on)
    }
    u32 off = 0;
    for (int l = 0; l < levels; ++l) {
        const int w = std::max(8, r.width >> l), h = std::max(8, r.height >> l);
        const u32 levelSize = (u32)w * h * fmtBits(r.fmt) / 8;
        const u8* src = data + off;
        off += levelSize;
        if (dxt) {   // WoWVita: the pack's blocks go to the GPU as they are (vitaGL: native UBC formats)
            const GLenum f = r.fmt == GPU_DXT3 ? GL_COMPRESSED_RGBA_S3TC_DXT3_EXT
                           : r.fmt == GPU_DXT5 ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT
                           : GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;   // (punch-through texels: black, alpha 0 - as WoW draws them)
            // natively; should the GL library refuse the format (or W3D_DXT_DECODE is set), decoded to RGBA8 here instead -
            // from then on for every DXT texture (compatDxtMode tells the game's log which way they went)
            (void)f;
            g_conv.resize((size_t)w * h * 4);
            w3d_dxt_decode(src, w, h, (uint8_t)(r.fmt == GPU_DXT1 ? 8 : r.fmt == GPU_DXT3 ? 9 : 10), g_conv.data());
            glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_conv.data());
            continue;
        }
        if (compressed) {
            g_conv.resize((size_t)w * h / 2);
            etcLevel(src, w, h, false, g_conv.data(), nullptr);
            glCompressedTexImage2D(GL_TEXTURE_2D, l, GL_ETC1_RGB8_OES, w, h, 0, (GLsizei)g_conv.size(), g_conv.data());
            continue;
        }
        if (etc) {   // ETC1A4: no GL equivalent, decoded
            g_conv.resize((size_t)w * h * 4);
            etcLevel(src, w, h, true, nullptr, g_conv.data());
            glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_conv.data());
            continue;
        }
        switch (r.fmt) {
            case GPU_RGBA8: {
                g_conv.resize((size_t)w * h * 4);
                detile(src, g_conv.data(), w, h, 4);
                for (size_t i = 0; i < g_conv.size(); i += 4) {   // PICA bytes A B G R -> R G B A
                    std::swap(g_conv[i], g_conv[i + 3]);
                    std::swap(g_conv[i + 1], g_conv[i + 2]);
                }
                glTexImage2D(GL_TEXTURE_2D, l, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_conv.data());
                break;
            }
            case GPU_RGB8: {
                g_conv.resize((size_t)w * h * 3);
                detile(src, g_conv.data(), w, h, 3);
                for (size_t i = 0; i < g_conv.size(); i += 3) std::swap(g_conv[i], g_conv[i + 2]);
                glTexImage2D(GL_TEXTURE_2D, l, GL_RGB, w, h, 0, GL_RGB, GL_UNSIGNED_BYTE, g_conv.data());
                break;
            }
            case GPU_RGBA5551: case GPU_RGB565: case GPU_RGBA4: {
                g_conv.resize((size_t)w * h * 2);
                detile(src, g_conv.data(), w, h, 2);
                const GLenum type = r.fmt == GPU_RGBA5551 ? GL_UNSIGNED_SHORT_5_5_5_1 : r.fmt == GPU_RGB565 ? GL_UNSIGNED_SHORT_5_6_5 : GL_UNSIGNED_SHORT_4_4_4_4;
                const GLenum f = r.fmt == GPU_RGB565 ? GL_RGB : GL_RGBA;
                glTexImage2D(GL_TEXTURE_2D, l, f, w, h, 0, f, type, g_conv.data());
                break;
            }
            case GPU_LA8: case GPU_HILO8: {
                g_conv.resize((size_t)w * h * 2);
                detile(src, g_conv.data(), w, h, 2);
                for (size_t i = 0; i < g_conv.size(); i += 2) std::swap(g_conv[i], g_conv[i + 1]);   // A L -> L A
                glTexImage2D(GL_TEXTURE_2D, l, GL_LUMINANCE_ALPHA, w, h, 0, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, g_conv.data());
                break;
            }
            case GPU_L8: case GPU_A8: {
                g_conv.resize((size_t)w * h);
                detile(src, g_conv.data(), w, h, 1);
                const GLenum f = r.fmt == GPU_A8 ? GL_ALPHA : GL_LUMINANCE;
                glTexImage2D(GL_TEXTURE_2D, l, f, w, h, 0, f, GL_UNSIGNED_BYTE, g_conv.data());
                break;
            }
            case GPU_LA4: {
                g_conv.resize((size_t)w * h);
                detile(src, g_conv.data(), w, h, 1);
                g_conv2.resize((size_t)w * h * 2);
                for (size_t i = 0; i < g_conv.size(); ++i) {
                    g_conv2[2 * i] = (u8)((g_conv[i] >> 4) * 17);
                    g_conv2[2 * i + 1] = (u8)((g_conv[i] & 15) * 17);
                }
                glTexImage2D(GL_TEXTURE_2D, l, GL_LUMINANCE_ALPHA, w, h, 0, GL_LUMINANCE_ALPHA, GL_UNSIGNED_BYTE, g_conv2.data());
                break;
            }
            case GPU_L4: case GPU_A4: {
                g_conv.resize((size_t)w * h);
                detile4(src, g_conv.data(), w, h);
                const GLenum f = r.fmt == GPU_A4 ? GL_ALPHA : GL_LUMINANCE;
                glTexImage2D(GL_TEXTURE_2D, l, f, w, h, 0, f, GL_UNSIGNED_BYTE, g_conv.data());
                break;
            }
            default: break;
        }
    }
    if (compressed) {
#if !defined(__vita__)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, r.maxLevel);
#endif
    } else if (r.maxLevel > 0) {
        glGenerateMipmap(GL_TEXTURE_2D);
    }
    r.appliedParam = 0xFFFFFFFF;
}

// ================================================================== render targets
struct Target {
    C3D_RenderTarget t;       // what the game sees (must be first: C3D_FrameBuf* -> Target*)
    GLuint fbo = 0, color = 0, depth = 0;
    int w = 1, h = 1;         // GL size
    int logicalW = 1, logicalH = 1;
    bool screen = false;      // made by C3D_RenderTargetCreate: a 3DS screen (tilted), else a texture
    void* texData = nullptr;  // the C3D_Tex data it renders into
    bool drawn = false;
};

std::vector<Target*> g_targets;
Target* g_outputs[2][2] = {};   // [screen][side]

Target* targetOf(C3D_FrameBuf* fb) {
    for (Target* t : g_targets)
        if (&t->t.frameBuf == fb) return t;
    return nullptr;
}

// ================================================================== shaders
struct VsInfo { DVLE_s* dvle; GLuint shader = 0; bool failed = false; };
std::unordered_map<u32, VsInfo> g_vs;

struct Program {
    GLuint prog = 0;
    bool failed = false;
    GLint uC = -1, uConst = -1, uBuf = -1, uMisc = -1, uFlip = -1, uTex[3] = {-1, -1, -1};
    int numRegs = 0;
    C3D_FVec lastC[C3D_FVUNIF_COUNT];
    bool cValid = false;
    u32 lastConst[6] = {};
    bool constValid = false;
    float lastFlip[6] = {9, 9, 9, 9, 9, 9};
    int lastRef = 0;
    u32 lastBuf = 0, constVer = 0;   // constVer: the g_envVer the stage colours were sent for
    bool refValid = false, bufValid = false;
    u32 texMask = 0;          // texture units sampled
};
std::unordered_map<std::string, Program> g_programs;

// WoWVita: the shader cache. vitaGL compiles Cg source on the Vita itself (SceShaccCg), 100-500 ms a shader, and the
// fragment shaders are made on the fly for every new TEV set-up (a new kind of material, effect or building coming into
// view): that was the hitch when turning and on the first frames of every screen. A compiled shader is kept in
// ux0:data/wowvita/shaders/ (key: a hash of its source, the shader type and the vitaGL library the build linked) and read
// back the next time in about a millisecond. Delete the folder to start over.
#ifndef W3D_VGL_TAG
#define W3D_VGL_TAG "0"
#endif
uint32_t g_shCompiled = 0, g_shCached = 0, g_shSaved = 0, g_shFailedLoads = 0;
double g_shCompileMs = 0, g_shCacheMs = 0, g_shWorstMs = 0;
std::mutex g_workLock;   // the counters above and below: counted by the drawing thread, read by the game's log
uint32_t g_upN = 0, g_eagerN = 0;
double g_upMs = 0, g_upWorstMs = 0;
double nowMs() { return (double)svcGetSystemTick() / CPU_TICKS_PER_MSEC; }

#if defined(__vita__) && W3D_GL_CG
const char* kShaderDir = "sdmc:/3ds/w3dproto/shaders";
uint64_t shaderHash(GLenum type, const std::string& src) {
    uint64_t h = 1469598103934665603ull;
    auto mix = [&](const void* d, size_t n) {
        const u8* b = (const u8*)d;
        for (size_t i = 0; i < n; ++i) { h ^= b[i]; h *= 1099511628211ull; }
    };
    const char* tag = "w3dsc1/" W3D_VGL_TAG;
    mix(tag, strlen(tag));
    mix(&type, sizeof type);
    mix(src.data(), src.size());
    return h;
}
struct ShHead { char magic[4]; u32 version, srcLen, binLen; };
bool shaderFromCache(GLuint s, GLenum type, const std::string& src) {
    char path[160];
    snprintf(path, sizeof path, "%s/%016llx.gxp", kShaderDir, (unsigned long long)shaderHash(type, src));
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    ShHead h{};
    std::vector<u8> bin;
    bool ok = fread(&h, sizeof h, 1, f) == 1 && !memcmp(h.magic, "W3SC", 4) && h.version == 1 && h.srcLen == src.size() &&
              h.binLen > 16 && h.binLen < (1u << 20);
    if (ok) {
        bin.resize(h.binLen);
        ok = fread(bin.data(), 1, h.binLen, f) == h.binLen;
    }
    fclose(f);
    if (!ok) { remove(path); ++g_shFailedLoads; return false; }
    glShaderBinary(1, &s, 0, bin.data(), (GLsizei)bin.size());
    return true;
}
void shaderToCache(GLuint s, GLenum type, const std::string& src) {
    static std::vector<u8> buf;   // vglGetShaderBinary writes without a bound: a generous buffer (these shaders are a few KB)
    if (buf.empty()) buf.resize(512 * 1024);
    GLsizei len = 0;
    vglGetShaderBinary(s, (GLsizei)buf.size(), &len, buf.data());
    if (len <= 16 || len > (GLsizei)(buf.size())) return;
    static bool dirMade = false;
    if (!dirMade) { mkdir(kShaderDir, 0777); dirMade = true; }
    char path[160], tmp[168];
    snprintf(path, sizeof path, "%s/%016llx.gxp", kShaderDir, (unsigned long long)shaderHash(type, src));
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE* f = fopen(tmp, "wb");
    if (!f) return;
    ShHead h{{'W', '3', 'S', 'C'}, 1, (u32)src.size(), (u32)len};
    const bool ok = fwrite(&h, sizeof h, 1, f) == 1 && fwrite(buf.data(), 1, (size_t)len, f) == (size_t)len;
    fclose(f);
    if (ok) { remove(path); rename(tmp, path); ++g_shSaved; } else remove(tmp);
}
#endif

GLuint compileShader(GLenum type, const std::string& src, const char* what) {
    const double t0 = nowMs();
#if W3D_GL_CG
    GLuint s = glCreateShader(type == GL_VERTEX_SHADER ? GL_CG_VERTEX_SHADER_EXT : GL_CG_FRAGMENT_SHADER_EXT);
#else
    GLuint s = glCreateShader(type);
#endif
#if defined(__vita__) && W3D_GL_CG
    if (!getenv("W3D_NO_SHADER_CACHE") && shaderFromCache(s, type, src)) {
        const double dt = nowMs() - t0;
        std::lock_guard<std::mutex> g(g_workLock);
        ++g_shCached;
        g_shCacheMs += dt;
        return s;
    }
#endif
    const char* p = src.c_str();
    GLint len = (GLint)src.size();
    glShaderSource(s, 1, &p, &len);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    {
        const double dt = nowMs() - t0;
        std::lock_guard<std::mutex> g(g_workLock);
        ++g_shCompiled;
        g_shCompileMs += dt;
        if (dt > g_shWorstMs) g_shWorstMs = dt;
    }
#if defined(__vita__) && W3D_GL_CG
    if (ok) shaderToCache(s, type, src);
#endif
    if (!ok) {
        char log[2048] = "";
        GLsizei n = 0;
        glGetShaderInfoLog(s, sizeof log, &n, log);
        logf("compat: %s shader failed to compile:\n%s\n--- source ---\n%s\n", what, log, src.c_str());
        glDeleteShader(s);
        return 0;
    }
    return s;
}

// ================================================================== context state
// What a draw reads, in the parts it is recorded in (each sent to the drawing thread only when it changed).
struct DrawOps {
    shaderProgram_s* program = nullptr;
    u32 envBufColor = 0;
    int alphaMode = 0;   // WoWVita: compatAlphaMode - 0 as set, 1 keep the target's alpha, 2 write alpha 0 (the god rays' sky mask)
    // fragment ops
    bool alphaTest = false;
    GPU_TESTFUNC alphaFunc = GPU_ALWAYS;
    int alphaRef = 0;
    bool depthTest = false;
    GPU_TESTFUNC depthFunc = GPU_GREATER;
    u32 writeMask = GPU_WRITE_ALL;
    GPU_CULLMODE cull = GPU_CULL_BACK_CCW;
    GPU_BLENDEQUATION eqC = GPU_BLEND_ADD, eqA = GPU_BLEND_ADD;
    GPU_BLENDFACTOR sC = GPU_SRC_ALPHA, dC = GPU_ONE_MINUS_SRC_ALPHA, sA = GPU_SRC_ALPHA, dA = GPU_ONE_MINUS_SRC_ALPHA;
    u32 blendColor = 0;
    // textures bound to units 0..2 (tex->data and the parameters at bind time)
    void* texData[3] = {};
    u32 texParam[3] = {};
};
struct DrawState : DrawOps {
    C3D_AttrInfo attr;
    C3D_BufInfo buf;
    C3D_TexEnv env[6];
};
// F: the state the game sets (its thread). S: the state of the draw being carried out (the drawing thread).
DrawState F;
struct State : DrawState {
    bool inited = false;
    // current target
    Target* drawOn = nullptr;
    bool inFrame = false;
    // timing
    std::atomic<float> drawMs{0};
} S;

// Counted up when the part of S changes: what was worked out from it still holds while the number is the same.
u32 g_envVer = 1, g_opsVer = 1;   // the TEV stages; the depth, cull and blend set-up (not the program and the textures)
// (all of the state is made of whole words)
inline bool sameWords(const void* a, const void* b, size_t bytes) {
    const u32 *x = (const u32*)a, *y = (const u32*)b;
    u32 d = 0;
    for (size_t i = 0, n = bytes / 4; i < n; ++i) d |= x[i] ^ y[i];
    return !d;
}
static_assert(sizeof(DrawOps) % 4 == 0 && sizeof(C3D_AttrInfo) % 4 == 0 && sizeof(C3D_TexEnv) % 4 == 0, "compared as words");

u64 nowUs() {
    return svcGetSystemTick() * 1000000ull / SYSCLOCK_ARM11;
}

// ------------------------------------------------------------------ TEV -> fragment shader
struct TevKey {
    u16 srcRgb[6], srcAlpha[6], funcRgb[6], funcAlpha[6], scaleRgb[6], scaleAlpha[6];
    u32 op[6];
    u8 alphaFunc;
};

bool stageIsPassThrough(const C3D_TexEnv& e) {
    return (e.srcRgb & 0xF) == GPU_PREVIOUS && (e.srcAlpha & 0xF) == GPU_PREVIOUS && e.funcRgb == GPU_REPLACE &&
           e.funcAlpha == GPU_REPLACE && (e.opRgb & 0xF) == 0 && (e.opAlpha & 0xF) == 0 && e.scaleRgb == 0 && e.scaleAlpha == 0;
}

struct Dialect {
    bool cg;
    const char* v2() const { return cg ? "float2" : "vec2"; }
    const char* v3() const { return cg ? "float3" : "vec3"; }
    const char* v4() const { return cg ? "float4" : "vec4"; }
    const char* tex() const { return cg ? "tex2D" : "texture2D"; }
    const char* lerp() const { return cg ? "lerp" : "mix"; }
};

std::string srcExpr(int s, int stage, u32& texUsed) {
    switch (s) {
        case GPU_PRIMARY_COLOR: return "pri";
        case GPU_FRAGMENT_PRIMARY_COLOR: return "lit";   // WoWVita: the vertex shader's second colour (.out color2)
        case GPU_FRAGMENT_SECONDARY_COLOR: return "zero4";
        case GPU_TEXTURE0: texUsed |= 1; return "t0";
        case GPU_TEXTURE1: texUsed |= 2; return "t1";
        case GPU_TEXTURE2: texUsed |= 4; return "t2";
        case GPU_TEXTURE3: return "zero4";
        case GPU_PREVIOUS_BUFFER: return "buf";
        case GPU_CONSTANT: { char b[16]; snprintf(b, sizeof b, "k%d", stage); return b; }
        case GPU_PREVIOUS: default: return "prev";
    }
}

std::string opRgbExpr(int op, const std::string& v, const Dialect& d) {
    const std::string o = std::string(d.v3()) + "(1.0)";
    switch (op) {
        case GPU_TEVOP_RGB_SRC_COLOR: return v + ".rgb";
        case GPU_TEVOP_RGB_ONE_MINUS_SRC_COLOR: return "(" + o + " - " + v + ".rgb)";
        case GPU_TEVOP_RGB_SRC_ALPHA: return v + ".aaa";
        case GPU_TEVOP_RGB_ONE_MINUS_SRC_ALPHA: return "(" + o + " - " + v + ".aaa)";
        case GPU_TEVOP_RGB_SRC_R: return v + ".rrr";
        case GPU_TEVOP_RGB_ONE_MINUS_SRC_R: return "(" + o + " - " + v + ".rrr)";
        case GPU_TEVOP_RGB_SRC_G: return v + ".ggg";
        case GPU_TEVOP_RGB_ONE_MINUS_SRC_G: return "(" + o + " - " + v + ".ggg)";
        case GPU_TEVOP_RGB_SRC_B: return v + ".bbb";
        case GPU_TEVOP_RGB_ONE_MINUS_SRC_B: return "(" + o + " - " + v + ".bbb)";
        default: return v + ".rgb";
    }
}

std::string opAlphaExpr(int op, const std::string& v) {
    switch (op) {
        case GPU_TEVOP_A_SRC_ALPHA: return v + ".a";
        case GPU_TEVOP_A_ONE_MINUS_SRC_ALPHA: return "(1.0 - " + v + ".a)";
        case GPU_TEVOP_A_SRC_R: return v + ".r";
        case GPU_TEVOP_A_ONE_MINUS_SRC_R: return "(1.0 - " + v + ".r)";
        case GPU_TEVOP_A_SRC_G: return v + ".g";
        case GPU_TEVOP_A_ONE_MINUS_SRC_G: return "(1.0 - " + v + ".g)";
        case GPU_TEVOP_A_SRC_B: return v + ".b";
        case GPU_TEVOP_A_ONE_MINUS_SRC_B: return "(1.0 - " + v + ".b)";
        default: return v + ".a";
    }
}

std::string combine(int func, const std::string& a, const std::string& b, const std::string& c, bool rgb, const Dialect& d) {
    const std::string half = rgb ? std::string(d.v3()) + "(0.5)" : "0.5";
    const std::string one = rgb ? std::string(d.v3()) + "(1.0)" : "1.0";
    switch (func) {
        case GPU_REPLACE: return a;
        case GPU_MODULATE: return a + " * " + b;
        case GPU_ADD: return a + " + " + b;
        case GPU_ADD_SIGNED: return a + " + " + b + " - " + half;
        case GPU_INTERPOLATE: return std::string(d.lerp()) + "(" + b + ", " + a + ", " + c + ")";
        case GPU_SUBTRACT: return a + " - " + b;
        case GPU_DOT3_RGB: case GPU_DOT3_RGBA: {
            if (!rgb) return a;   // handled by the caller for DOT3_RGBA
            return std::string(d.v3()) + "(4.0 * dot(" + a + " - " + half + ", " + b + " - " + half + "))";
        }
        case GPU_MULTIPLY_ADD: return a + " * " + b + " + " + c;
        case GPU_ADD_MULTIPLY: return "min(" + a + " + " + b + ", " + one + ") * " + c;
        default: return a;
    }
}

const char* scaleStr(int s) { return s == GPU_TEVSCALE_2 ? "2.0" : s == GPU_TEVSCALE_4 ? "4.0" : nullptr; }

// outMask: varyings the vertex shader writes (bit n texcoord n, bit 8 colour, bit 9 second colour).
std::string genFragment(const Dialect& d, u32 outMask, u32& texUsed) {
    texUsed = 0;
    std::string body;
    char line[512];
    for (int i = 0; i < 6; ++i) {
        const C3D_TexEnv& e = S.env[i];
        if (stageIsPassThrough(e)) continue;
        std::string sr[3], sa[3];
        for (int k = 0; k < 3; ++k) {
            sr[k] = opRgbExpr((e.opRgb >> (4 * k)) & 0xF, srcExpr((e.srcRgb >> (4 * k)) & 0xF, i, texUsed), d);
            sa[k] = opAlphaExpr((e.opAlpha >> (4 * k)) & 0xF, srcExpr((e.srcAlpha >> (4 * k)) & 0xF, i, texUsed));
        }
        // only the operands a function reads count as used textures: redo the bookkeeping exactly
        auto nIn = [](int f) { return f == GPU_REPLACE ? 1 : (f == GPU_INTERPOLATE || f == GPU_MULTIPLY_ADD || f == GPU_ADD_MULTIPLY) ? 3 : 2; };
        (void)nIn;
        std::string rgb = combine(e.funcRgb, sr[0], sr[1], sr[2], true, d);
        std::string alpha;
        if (e.funcRgb == GPU_DOT3_RGBA) alpha = "(" + rgb + ").r";
        else alpha = combine(e.funcAlpha, sa[0], sa[1], sa[2], false, d);
        const char* scR = scaleStr(e.scaleRgb);
        const char* scA = scaleStr(e.scaleAlpha);
        snprintf(line, sizeof line, "  { %s cr = clamp(%s, 0.0, 1.0); float ca = clamp(%s, 0.0, 1.0);\n", d.v3(), rgb.c_str(), alpha.c_str());
        body += line;
        snprintf(line, sizeof line, "    prev = %s(%s, %s); }\n", d.v4(), scR ? ("min(cr * " + std::string(scR) + ", 1.0)").c_str() : "cr",
                 scA ? ("min(ca * " + std::string(scA) + ", 1.0)").c_str() : "ca");
        body += line;
    }
    // texture unit 2 reads texcoord2 when the vertex shader writes one, else texcoord1 (PICA default)
    const char* tc[3] = {"vtc0", "vtc1", (outMask & 4) ? "vtc2" : "vtc1"};
    std::string alphaCond;
    const char* ref = "u_misc.x";
    switch (S.alphaTest ? S.alphaFunc : GPU_ALWAYS) {
        case GPU_NEVER: alphaCond = "true"; break;
        case GPU_EQUAL: alphaCond = std::string("abs(prev.a - ") + ref + ") > 0.002"; break;
        case GPU_NOTEQUAL: alphaCond = std::string("abs(prev.a - ") + ref + ") <= 0.002"; break;
        case GPU_LESS: alphaCond = std::string("prev.a >= ") + ref; break;
        case GPU_LEQUAL: alphaCond = std::string("prev.a > ") + ref + " + 0.002"; break;
        case GPU_GREATER: alphaCond = std::string("prev.a <= ") + ref; break;
        case GPU_GEQUAL: alphaCond = std::string("prev.a < ") + ref + " - 0.002"; break;
        default: break;
    }
    std::string s;
    std::string head;   // texture fetches and inputs
    for (int u = 0; u < 3; ++u)
        if (texUsed & (1u << u)) {
            const char* v = tc[u];
            if (!(outMask & (1u << (v[3] - '0')))) {   // vertex shader has no such texcoord: sample at 0
                snprintf(line, sizeof line, "  %s t%d = %s(tex%d, %s(0.0, 0.0));\n", d.v4(), u, d.tex(), u, d.v2());
            } else {
                snprintf(line, sizeof line, "  %s t%d = %s(tex%d, %s(%s.x, u_flip[%d].x + u_flip[%d].y * %s.y));\n", d.v4(), u, d.tex(), u,
                         d.v2(), v, u, u, v);
            }
            head += line;
        }
    std::string consts;
    for (int i = 0; i < 6; ++i) {
        snprintf(line, sizeof line, "  %s k%d = u_const[%d];\n", d.v4(), i, i);
        consts += line;
    }
    const std::string priExpr = (outMask & 0x100) ? std::string("clamp(vcol, 0.0, 1.0)") : std::string(d.v4()) + "(1.0)";
    // WoWVita: the second colour; a shader without one (never asked for by the game) reads its first
    const std::string litExpr = (outMask & 0x200) ? std::string("clamp(vlit, 0.0, 1.0)") : std::string("pri");
    if (!d.cg) {
        s = "#version 100\nprecision mediump float;\n";
        for (int n = 0; n < 3; ++n)
            if (outMask & (1u << n)) { snprintf(line, sizeof line, "varying vec2 vtc%d;\n", n); s += line; }
        if (outMask & 0x100) s += "varying vec4 vcol;\n";
        if (outMask & 0x200) s += "varying vec4 vlit;\n";
        s += "uniform sampler2D tex0;\nuniform sampler2D tex1;\nuniform sampler2D tex2;\n";
        s += "uniform vec4 u_const[6];\nuniform vec4 u_buf;\nuniform vec4 u_misc;\nuniform vec4 u_flip[3];\n";
        s += "void main() {\n";
        s += "  vec4 zero4 = vec4(0.0);\n  vec4 pri = " + priExpr + ";\n  vec4 lit = " + litExpr + ";\n  vec4 buf = u_buf;\n  vec4 prev = vec4(0.0);\n";
        s += consts + head + body;
        if (!alphaCond.empty()) s += "  if (" + alphaCond + ") discard;\n";
        s += "  gl_FragColor = prev;\n}\n";
    } else {
        std::string params;
        for (int n = 0; n < 3; ++n)
            if (outMask & (1u << n)) { snprintf(line, sizeof line, "float2 vtc%d : TEXCOORD%d, ", n, n); params += line; }
        if (outMask & 0x100) params += "float4 vcol : COLOR, ";
        if (outMask & 0x200) params += "float4 vlit : TEXCOORD3, ";
        params += "uniform sampler2D tex0, uniform sampler2D tex1, uniform sampler2D tex2, ";
        params += "uniform float4 u_const[6], uniform float4 u_buf, uniform float4 u_misc, uniform float4 u_flip[3]";
        s = "float4 main(" + params + ") : COLOR {\n";
        s += "  float4 zero4 = float4(0.0);\n  float4 pri = " + priExpr + ";\n  float4 lit = " + litExpr + ";\n  float4 buf = u_buf;\n  float4 prev = float4(0.0);\n";
        s += consts + head + body;
        if (!alphaCond.empty()) s += "  if (" + alphaCond + ") discard;\n";
        s += "  return prev;\n}\n";
    }
    return s;
}

void fillTevKey(TevKey& k) {
    memset(&k, 0, sizeof k);
    for (int i = 0; i < 6; ++i) {
        const C3D_TexEnv& e = S.env[i];
        k.srcRgb[i] = e.srcRgb;
        k.srcAlpha[i] = e.srcAlpha;
        k.funcRgb[i] = e.funcRgb;
        k.funcAlpha[i] = e.funcAlpha;
        k.scaleRgb[i] = e.scaleRgb;
        k.scaleAlpha[i] = e.scaleAlpha;
        k.op[i] = e.opAll & 0xFFFFFF;
    }
    k.alphaFunc = S.alphaTest ? (u8)S.alphaFunc : (u8)GPU_ALWAYS;
}

std::string tevKeyString(u32 vsId) {
    TevKey k;
    fillTevKey(k);
    std::string s((const char*)&k, sizeof k);
    s.append((const char*)&vsId, sizeof vsId);
    return s;
}

// WoWVita: shader prewarm. Every program the game has needed is listed in shaders/programs.bin (its TEV key); on the
// next run they are built ahead, a few milliseconds a frame on the login and loading screens (compatPrewarmShaders),
// so a new kind of material coming into view finds its shader ready instead of compiling it mid-frame.
const char* kProgListPath = "sdmc:/3ds/w3dproto/shaders/programs.bin";
std::unordered_map<u32, DVLE_s*> g_dvleById;
std::vector<std::string> g_prewarm;   // keys still to build (their vertex shader may not be registered yet)
bool g_prewarmLoaded = false, g_prewarming = false;
uint32_t g_prewarmBuilt = 0;
Program* buildProgram(const std::string& key, DVLE_s* dv);
void rememberProgram(const std::string& key) {
    if (g_prewarming) return;
    static bool dirMade = false;
    if (!dirMade) { mkdir("sdmc:/3ds/w3dproto/shaders", 0777); dirMade = true; }
    if (FILE* f = fopen(kProgListPath, "ab")) {
        const u32 n = (u32)key.size();
        fwrite(&n, 4, 1, f);
        fwrite(key.data(), 1, key.size(), f);
        fclose(f);
    }
}

TevKey g_lastKey;
u32 g_lastVs = 0;
Program* g_lastProg = nullptr;   // (reset when the programs are all deleted)

// Alternating opaque / cutout / colored draws often return to a recent
// program. Pointers to unordered_map elements remain valid across rehashes.
struct RecentProgram { TevKey key; u32 vs; Program* program; };
RecentProgram g_recentPrograms[8]{};
unsigned g_nextProgram = 0;

// Callers can edit stages through retained pointers. Compare the live bytes
// before reusing a key, including edits that bypass C3D_SetTexEnv.
struct StageCache {
    C3D_TexEnv env[6]{};
    TevKey key{};
    bool valid = false;
    u32 ver = 0;
    bool refresh() {
        const u8 alpha = S.alphaTest ? (u8)S.alphaFunc : (u8)GPU_ALWAYS;
        if (valid && ver == g_envVer && alpha == key.alphaFunc) return false;
        ver = g_envVer;
        if (valid && alpha == key.alphaFunc && !memcmp(env, S.env, sizeof env)) return false;
        memcpy(env, S.env, sizeof env);
        fillTevKey(key);
        valid = true;
        return true;
    }
};

Program* currentProgram() {
    if (!S.program || !S.program->vertexShader || !S.program->vertexShader->dvle) return nullptr;
    DVLE_s* dv = S.program->vertexShader->dvle;
    // the draw before's program again (nearly always): no key string, no hashing - this ran for every draw
    static StageCache stages;
    const bool changed = stages.refresh();
    const TevKey& k = stages.key;
    if (g_lastProg && g_lastVs == dv->id && (!changed || !memcmp(&k, &g_lastKey, sizeof k))) return g_lastProg;
    for (const auto& recent : g_recentPrograms) {
        if (recent.program && recent.vs == dv->id && !memcmp(&recent.key, &k, sizeof k)) {
            g_lastKey = k; g_lastVs = dv->id; g_lastProg = recent.program;
            return g_lastProg;
        }
    }
    std::string key((const char*)&k, sizeof k);
    key.append((const char*)&dv->id, 4);
    auto it = g_programs.find(key);
    Program* p;
    if (it != g_programs.end()) p = it->second.failed ? nullptr : &it->second;
    else {
        p = buildProgram(key, dv);
        if (p) rememberProgram(key);
    }
    if (p) {
        g_recentPrograms[g_nextProgram++ & 7] = {k, dv->id, p};
        g_lastKey = k; g_lastVs = dv->id; g_lastProg = p;
    } else stages.valid = false;   // a failed lookup must retry, never reuse the previous program
    return p;
}

Program* buildProgram(const std::string& key, DVLE_s* dv) {
    Program& p = g_programs[key];
    VsInfo& vs = g_vs[dv->id];
    if (!vs.shader && !vs.failed) {
        vs.dvle = dv;
        vs.shader = compileShader(GL_VERTEX_SHADER, dv->source, "vertex");
        vs.failed = !vs.shader;
    }
    if (vs.failed) { p.failed = true; return nullptr; }
    Dialect d{W3D_GL_CG != 0};
    u32 texUsed = 0;
    const std::string fsrc = genFragment(d, dv->outMask, texUsed);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fsrc, "fragment (TEV)");
    if (!fs) { p.failed = true; return nullptr; }
    p.prog = glCreateProgram();
    glAttachShader(p.prog, vs.shader);
    glAttachShader(p.prog, fs);
    for (int i = 0; i < dv->numInputs && i < 16; ++i) {
        char n[8];
        snprintf(n, sizeof n, "a%d", i);
        glBindAttribLocation(p.prog, i, n);
    }
    glLinkProgram(p.prog);
    GLint ok = 0;
    glGetProgramiv(p.prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048] = "";
        glGetProgramInfoLog(p.prog, sizeof log, nullptr, log);
        logf("compat: program link failed: %s\n%s\n", log, fsrc.c_str());
        p.failed = true;
        return nullptr;
    }
    glDeleteShader(fs);
    p.uC = glGetUniformLocation(p.prog, "c");
    if (p.uC < 0) p.uC = glGetUniformLocation(p.prog, "c[0]");
    p.uConst = glGetUniformLocation(p.prog, "u_const");
    if (p.uConst < 0) p.uConst = glGetUniformLocation(p.prog, "u_const[0]");
    p.uBuf = glGetUniformLocation(p.prog, "u_buf");
    p.uMisc = glGetUniformLocation(p.prog, "u_misc");
    p.uFlip = glGetUniformLocation(p.prog, "u_flip");
    if (p.uFlip < 0) p.uFlip = glGetUniformLocation(p.prog, "u_flip[0]");
    glUseProgram(p.prog);
    for (int u = 0; u < 3; ++u) {
        char n[8];
        snprintf(n, sizeof n, "tex%d", u);
        p.uTex[u] = glGetUniformLocation(p.prog, n);
        if (p.uTex[u] >= 0) glUniform1i(p.uTex[u], u);
    }
    p.numRegs = dv->numRegs;
    p.texMask = texUsed;
    return &p;
}

void colorToVec(u32 c, float* v) {   // TEV / blend colours: 0xAABBGGRR
    v[0] = (c & 0xFF) / 255.0f;
    v[1] = ((c >> 8) & 0xFF) / 255.0f;
    v[2] = ((c >> 16) & 0xFF) / 255.0f;
    v[3] = (c >> 24) / 255.0f;
}

GLenum glTest(GPU_TESTFUNC f) {
    switch (f) {
        case GPU_NEVER: return GL_NEVER;
        case GPU_ALWAYS: return GL_ALWAYS;
        case GPU_EQUAL: return GL_EQUAL;
        case GPU_NOTEQUAL: return GL_NOTEQUAL;
        case GPU_LESS: return GL_LESS;
        case GPU_LEQUAL: return GL_LEQUAL;
        case GPU_GREATER: return GL_GREATER;
        case GPU_GEQUAL: return GL_GEQUAL;
    }
    return GL_ALWAYS;
}

GLenum glFactor(GPU_BLENDFACTOR f) {
    switch (f) {
        case GPU_ZERO: return GL_ZERO;
        case GPU_ONE: return GL_ONE;
        case GPU_SRC_COLOR: return GL_SRC_COLOR;
        case GPU_ONE_MINUS_SRC_COLOR: return GL_ONE_MINUS_SRC_COLOR;
        case GPU_DST_COLOR: return GL_DST_COLOR;
        case GPU_ONE_MINUS_DST_COLOR: return GL_ONE_MINUS_DST_COLOR;
        case GPU_SRC_ALPHA: return GL_SRC_ALPHA;
        case GPU_ONE_MINUS_SRC_ALPHA: return GL_ONE_MINUS_SRC_ALPHA;
        case GPU_DST_ALPHA: return GL_DST_ALPHA;
        case GPU_ONE_MINUS_DST_ALPHA: return GL_ONE_MINUS_DST_ALPHA;
#if defined(GL_CONSTANT_COLOR)
        case GPU_CONSTANT_COLOR: return GL_CONSTANT_COLOR;
        case GPU_ONE_MINUS_CONSTANT_COLOR: return GL_ONE_MINUS_CONSTANT_COLOR;
        case GPU_CONSTANT_ALPHA: return GL_CONSTANT_ALPHA;
        case GPU_ONE_MINUS_CONSTANT_ALPHA: return GL_ONE_MINUS_CONSTANT_ALPHA;
#else   // vitaGL: the Vita's GPU has no blend constant (the game never uses one)
        case GPU_CONSTANT_COLOR: case GPU_CONSTANT_ALPHA: return GL_ONE;
        case GPU_ONE_MINUS_CONSTANT_COLOR: case GPU_ONE_MINUS_CONSTANT_ALPHA: return GL_ZERO;
#endif
        case GPU_SRC_ALPHA_SATURATE: return GL_SRC_ALPHA_SATURATE;
    }
    return GL_ONE;
}

GLenum glEq(GPU_BLENDEQUATION e) {
    switch (e) {
        case GPU_BLEND_ADD: return GL_FUNC_ADD;
        case GPU_BLEND_SUBTRACT: return GL_FUNC_SUBTRACT;
        case GPU_BLEND_REVERSE_SUBTRACT: return GL_FUNC_REVERSE_SUBTRACT;
        case GPU_BLEND_MIN: return GL_MIN_EXT;
        case GPU_BLEND_MAX: return GL_MAX_EXT;
    }
    return GL_FUNC_ADD;
}

// GL state shadow: avoid re-sending what did not change.
struct GlShadow {
    int depthEnabled = -1, depthMask = -1, blendEnabled = -1, cullEnabled = -1;
    GLenum depthFunc = 0, frontFace = 0;
    int colorMask = -1;
    GLenum blend[6] = {};
    u32 blendColor = 1;
    GLuint program = 0;
    u32 attribEnabled = 0;
    GLuint boundTex[3] = {};
    int activeUnit = -1;
    u32 opsKey = 0;   // blending and colour mask, exact (for directDraw)
    u32 opsVer = 0;   // the g_opsVer applyFragmentOps last ran for (0: something was set by hand since)
} G;

// What the draws without the GL library leave behind. glNeeded(): something was set by hand (a target, a clear, a viewport): the
// next draw has to be the library's, which opens the scene and sets what it put off.
bool g_needGl = true, g_wasDirect = false;
void backToGl() {
    if (!g_wasDirect) return;
    g_wasDirect = false;
    glUseProgram(0);   // (a change of program: the library sends its own shader numbers again)
    G.program = 0;
}
void glNeeded() { g_needGl = true; backToGl(); }

void setCap(GLenum cap, bool on, int& shadow) {
    if (shadow == (int)on) return;
    shadow = on;
    if (on) glEnable(cap); else glDisable(cap);
}

void applyFragmentOps() {
    if (G.opsVer == g_opsVer) return;
    G.opsVer = g_opsVer;
    // depth
    const bool depthWrite = (S.writeMask & GPU_WRITE_DEPTH) != 0;
    const bool test = S.depthTest || depthWrite;   // PICA writes depth with the test off; GL needs it on (ALWAYS)
    setCap(GL_DEPTH_TEST, test, G.depthEnabled);
    const GLenum df = S.depthTest ? glTest(S.depthFunc) : GL_ALWAYS;
    if (test && G.depthFunc != df) { glDepthFunc(df); G.depthFunc = df; }
    if (G.depthMask != (int)depthWrite) { glDepthMask(depthWrite); G.depthMask = depthWrite; }
    const int cm = (int)(S.writeMask & 0xF);
    if (G.colorMask != cm) {
        glColorMask(cm & 1, (cm >> 1) & 1, (cm >> 2) & 1, (cm >> 3) & 1);
        G.colorMask = cm;
    }
    // cull
    setCap(GL_CULL_FACE, S.cull != GPU_CULL_NONE, G.cullEnabled);
    if (S.cull != GPU_CULL_NONE) {
        const GLenum ff = S.cull == GPU_CULL_BACK_CCW ? GL_CCW : GL_CW;   // the kept face's winding
        if (G.frontFace != ff) { glFrontFace(ff); glCullFace(GL_BACK); G.frontFace = ff; }
    }
    // blend
    // WoWVita: the alpha mode overrides the alpha factors (the sky keeps the cleared 1, the world writes 0: a sky mask in alpha)
    // (mode 3: clouds - the mask is darkened by the cloud's own alpha, so the rays shine through thin cloud and are blocked by thick)
    const GPU_BLENDFACTOR sA = S.alphaMode == 1 || S.alphaMode == 2 || S.alphaMode == 3 ? GPU_ZERO : S.sA;
    const GPU_BLENDFACTOR dA = S.alphaMode == 1 ? GPU_ONE : S.alphaMode == 2 ? GPU_ZERO : S.alphaMode == 3 ? GPU_ONE_MINUS_SRC_ALPHA : S.dA;
    const GPU_BLENDEQUATION eqA = S.alphaMode ? GPU_BLEND_ADD : S.eqA;
    const bool noBlend = S.eqC == GPU_BLEND_ADD && eqA == GPU_BLEND_ADD && S.sC == GPU_ONE && S.dC == GPU_ZERO && sA == GPU_ONE && dA == GPU_ZERO;
    setCap(GL_BLEND, !noBlend, G.blendEnabled);
    G.opsKey = (u32)cm << 24 | 1u << 28 | (noBlend ? 1u << 29 : (u32)S.eqC | (u32)eqA << 3 | (u32)S.sC << 6 | (u32)S.dC << 10 | (u32)sA << 14 | (u32)dA << 18);
    if (!noBlend) {
        const GLenum b[6] = {glEq(S.eqC), glEq(eqA), glFactor(S.sC), glFactor(S.dC), glFactor(sA), glFactor(dA)};
        if (memcmp(b, G.blend, sizeof b)) {
            glBlendEquationSeparate(b[0], b[1]);
            glBlendFuncSeparate(b[2], b[3], b[4], b[5]);
            memcpy(G.blend, b, sizeof b);
        }
#if defined(GL_CONSTANT_COLOR)
        if (G.blendColor != S.blendColor) {
            float c[4];
            colorToVec(S.blendColor, c);
            glBlendColor(c[0], c[1], c[2], c[3]);
            G.blendColor = S.blendColor;
        }
#endif
    }
}

// the record of the texture whose pixels start at data (null: none)
TexRec* texRecAt(const void* data) {
    // the textures drawn lately: a record stays where it is until the texture is deleted (g_texGen)
    const uintptr_t a = (uintptr_t)data;
    TexCache& tc = g_texCache[((a >> 7) ^ (a >> 16)) & 511];
    if (tc.key == a && tc.gen == g_texGen.load(std::memory_order_acquire)) return tc.rec;
    std::lock_guard<std::mutex> g(g_texLock);
    auto it = g_texByData.find(a);
    if (it == g_texByData.end()) return nullptr;
    tc.key = a; tc.gen = g_texGen.load(std::memory_order_relaxed); tc.rec = &it->second;
    return tc.rec;
}

void bindTextures(Program& p, float flip[6]) {
    for (int u = 0; u < 3; ++u) {
        flip[u * 2] = 1.0f;     // t' = 1 - t
        flip[u * 2 + 1] = -1.0f;
        if (!(p.texMask & (1u << u))) continue;
        void* data = S.texData[u];
        GLuint gl = 0;
        TexRec* rec = data ? texRecAt(data) : nullptr;
        if (rec && rec->gl && rec->dirty && !rec->target && W3D_DIRECT) {   // (see g_direct)
            g_oldTex.push_back({rec->gl, g_frameNo});
            rec->gl = 0;
            rec->chip = 0;
            rec->appliedParam = 0xFFFFFFFF;
        }
        // Repeated materials need no GL state change, even if another unit is active.
        if (rec && rec->gl && G.boundTex[u] == rec->gl && !rec->dirty &&
            rec->appliedParam == S.texParam[u]) {
            ++g_gl.texBindCalls;
            if (rec->target) { flip[u * 2] = 0.0f; flip[u * 2 + 1] = 1.0f; }
            continue;
        }
        if (!rec && !G.boundTex[u]) continue;
        if (G.activeUnit != u) { glActiveTexture(GL_TEXTURE0 + u); G.activeUnit = u; }
        if (rec) {
            if (!rec->gl) glGenTextures(1, &rec->gl);
            gl = rec->gl;
            if (G.boundTex[u] != gl) {   // (the shadow is dropped wherever a texture is bound by hand)
                glBindTexture(GL_TEXTURE_2D, gl);
                G.boundTex[u] = gl;
            }
            ++g_gl.texBindCalls;
            if (rec->dirty && !rec->target) {
                if (uploadFits(*rec)) {
                    rec->dirty = false;
                    const double t0 = nowMs();
                    uploadTex(*rec, (const u8*)data);
                    texChanged();
                    gpuMemUsed(rec->total);
                    const double dt = nowMs() - t0;
                    std::lock_guard<std::mutex> g(g_workLock);
                    ++g_upN;
                    g_upMs += dt;
                    if (dt > g_upWorstMs) g_upWorstMs = dt;
                } else if (!rec->skipped) {   // (counted once per texture; tried again on every later draw)
                    rec->skipped = true;
                    ++g_texSkipped;
                    g_texSkippedBytes += rec->total;
                }
            }
            applyParams(*rec, S.texParam[u]);
#if W3D_DIRECT
            if (!rec->chip) rec->chip = (uintptr_t)vglGetGxmTexture(GL_TEXTURE_2D);   // (this unit is the active one)
#endif
            if (rec->target) { flip[u * 2] = 0.0f; flip[u * 2 + 1] = 1.0f; }
        } else if (G.boundTex[u]) {
            glBindTexture(GL_TEXTURE_2D, 0);
            G.boundTex[u] = 0;
        }
    }
}

int attrSize(int fmt, int count) {
    const int c = fmt == GPU_FLOAT ? 4 : fmt == GPU_SHORT ? 2 : 1;
    return c * count;
}

GLenum attrType(int fmt) {
    switch (fmt) {
        case GPU_BYTE: return GL_BYTE;
        case GPU_UNSIGNED_BYTE: return GL_UNSIGNED_BYTE;
        case GPU_SHORT: return GL_SHORT;
        default: return GL_FLOAT;
    }
}

// the vertex attribute pointers last set through the draw path (vbo 0xFFFFFFFF: not known)
struct AttribPtr { GLuint vbo; int cnt; GLenum type; int stride, off; };
AttribPtr g_attribPtr[16] = {{0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0},
                             {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0},
                             {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0},
                             {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}, {0xFFFFFFFF, 0, 0, 0, 0}};
// Buffer addresses change much more often than the packed PICA layout.
// Decode only on a layout change. Any other buffer or client array still
// checks each pointer, and external GL draws invalidate the whole binding.
struct Layout {
    struct Field { int reg, cnt, off; GLenum type; };
    Field fields[15]; // four-bit loader count, including padding
    int used = 0;
    int id = -1;      // the same number for the same layout (for directDraw)
    u32 attr[2] = {}, buf[2] = {}, mask = 0;
    u64 permutation = 0;
    GLuint bound = 0;
    bool valid = false;

    bool matches(const C3D_AttrInfo& ai, const C3D_BufCfg& bc) const {
        return valid && attr[0] == ai.flags[0] && attr[1] == ai.flags[1] &&
               permutation == ai.permutation && buf[0] == bc.flags[0] && buf[1] == bc.flags[1];
    }
    void decode(const C3D_AttrInfo& ai, const C3D_BufCfg& bc) {
        valid = true;
        attr[0] = ai.flags[0]; attr[1] = ai.flags[1]; permutation = ai.permutation;
        buf[0] = bc.flags[0]; buf[1] = bc.flags[1];
        used = 0; mask = 0; bound = 0;
        {
            struct Known { u32 a0, a1, b0, b1; u64 perm; };
            static std::vector<Known> known;
            for (id = 0; id < (int)known.size(); ++id) {
                const Known& k = known[id];
                if (k.a0 == attr[0] && k.a1 == attr[1] && k.b0 == buf[0] && k.b1 == buf[1] && k.perm == permutation) break;
            }
            if (id == (int)known.size()) known.push_back({attr[0], attr[1], buf[0], buf[1], permutation});
        }
        const int count = (int)(bc.flags[1] >> 28);
        const u64 perm = (u64)bc.flags[0] | ((u64)(bc.flags[1] & 0xFFFF) << 32);
        int off = 0;
        for (int k = 0; k < count; ++k) {
            const int loader = (int)((perm >> (4 * k)) & 0xF);
            if (loader >= 12) {   // padding entries (0xC..0xF): 4/8/12/16 bytes
                off += 4 * (loader - 11);
                continue;
            }
            const u32 f = loader < 8 ? (ai.flags[0] >> (loader * 4)) & 0xF : (ai.flags[1] >> ((loader - 8) * 4)) & 0xF;
            const int fmt = (int)(f & 3), cnt = (int)(f >> 2) + 1;
            const int csz = fmt == GPU_FLOAT ? 4 : fmt == GPU_SHORT ? 2 : 1;
            off = (off + csz - 1) / csz * csz;
            const int reg = (int)((ai.permutation >> (loader * 4)) & 0xF);
            fields[used++] = {reg, cnt, off, attrType(fmt)};
            mask |= 1u << reg;
            off += attrSize(fmt, cnt);
        }
    }
} g_layout;

inline void forgetAttribPtrs() {
    g_layout.bound = 0;
    for (AttribPtr& a : g_attribPtr) a.vbo = 0xFFFFFFFF;
}

inline u32 bindLayout(const C3D_AttrInfo& ai, const C3D_BufCfg& bc, GLuint vbo, int stride) {
    if (!g_layout.matches(ai, bc)) g_layout.decode(ai, bc);
    if (vbo && g_layout.bound == vbo) return g_layout.mask;
    for (int i = 0; i < g_layout.used; ++i) {
        const auto& f = g_layout.fields[i];
        AttribPtr& ap = g_attribPtr[f.reg];
        if (!vbo) {
            glVertexAttribPointer(f.reg, f.cnt, f.type, GL_FALSE, stride, (const u8*)bc.ptr + f.off);
            ap.vbo = 0xFFFFFFFF;
        } else if (ap.vbo != vbo || ap.cnt != f.cnt || ap.type != f.type || ap.stride != stride || ap.off != f.off) {
            glVertexAttribPointer(f.reg, f.cnt, f.type, GL_FALSE, stride, (const void*)(uintptr_t)f.off);
            ap = {vbo, f.cnt, f.type, stride, f.off};
        }
    }
    g_layout.bound = vbo;
    return g_layout.mask;
}

// Keep one packed register file across draws. On a program change its range
// can differ, so rebuild the complete packed prefix before any later reuse.
// Always upload the complete array: VitaGL uniform locations need not be adjacent.
static Program* packedOwner = nullptr;
// (the drawing thread's copy of the register file, and what of it changed since the last submit)
static C3D_FVec g_regs[C3D_FVUNIF_COUNT];
static int g_regsFirst = C3D_FVUNIF_COUNT, g_regsEnd = 0;
static int g_regsFirstD = C3D_FVUNIF_COUNT, g_regsEndD = 0;   // (the same for the draws without the GL library)
static void submitVertexConstants(Program& p) {
    static float packed[C3D_FVUNIF_COUNT * 4];
    const int n = std::min(p.numRegs, C3D_FVUNIF_COUNT);
    const bool same = packedOwner == &p && p.cValid;
    const int first = same ? g_regsFirst : 0;
    const int end = same ? std::min(n, g_regsEnd) : n;
    g_regsFirst = C3D_FVUNIF_COUNT;
    g_regsEnd = 0;
    packedOwner = &p;
    if (first >= end) return;
    const auto* src = g_regs;
    const size_t bytes = sizeof(C3D_FVec) * (end - first);
    const bool changed = !p.cValid || memcmp(p.lastC + first, src + first, bytes);
    if (same && !changed) return;
    for (int i = first; i < end; ++i) {
        const auto& v = src[i];
        packed[i*4] = v.x; packed[i*4+1] = v.y;
        packed[i*4+2] = v.z; packed[i*4+3] = v.w;
    }
    if (!changed) return;
    if (p.uC >= 0) { glUniform4fv(p.uC, n, packed); ++g_gl.uniformCalls; }
    memcpy(p.lastC + first, src + first, bytes);
    p.cValid = true;
}

bool prepareDraw(u32 vertices) {
    if (!S.drawOn) return false;
    Program* p = currentProgram();
    if (!p) return false;
    backToGl();
    if (G.program != p->prog) { glUseProgram(p->prog); G.program = p->prog; ++g_gl.programSwitches; }
    submitVertexConstants(*p);
    // fragment uniforms
    if (p->constVer != g_envVer) {
        p->constVer = g_envVer;
        u32 consts[6];
        for (int i = 0; i < 6; ++i) consts[i] = S.env[i].color;
        if (!p->constValid || memcmp(consts, p->lastConst, sizeof consts)) {
            float k[24];
            for (int i = 0; i < 6; ++i) colorToVec(consts[i], k + i * 4);
            if (p->uConst >= 0) { glUniform4fv(p->uConst, 6, k); ++g_gl.uniformCalls; }
            memcpy(p->lastConst, consts, sizeof consts);
            p->constValid = true;
        }
    }
    if (!p->bufValid || S.envBufColor != p->lastBuf) {
        float bufc[4];
        colorToVec(S.envBufColor, bufc);
        if (p->uBuf >= 0) { glUniform4fv(p->uBuf, 1, bufc); ++g_gl.uniformCalls; }
        p->lastBuf = S.envBufColor;
        p->bufValid = true;
    }
    if (!p->refValid || p->lastRef != S.alphaRef) {
        if (p->uMisc >= 0) glUniform4f(p->uMisc, S.alphaRef / 255.0f, 0, 0, 0);
        p->lastRef = S.alphaRef;
        p->refValid = true;
    }
    float flip[6];
    {
        PartTimer pt(&g_gl.texMs);
        bindTextures(*p, flip);
    }
    if (memcmp(flip, p->lastFlip, sizeof flip)) {
        float f[12] = {flip[0], flip[1], 0, 0, flip[2], flip[3], 0, 0, flip[4], flip[5], 0, 0};
        if (p->uFlip >= 0) { glUniform4fv(p->uFlip, 3, f); ++g_gl.uniformCalls; }
        memcpy(p->lastFlip, flip, sizeof flip);
    }
    applyFragmentOps();
    // vertex attributes: loader i -> shader input permutation[i]; buffers list their loaders in order
    u32 enabled = 0;
    const C3D_AttrInfo& ai = S.attr;
    for (int b = 0; b < S.buf.bufCount; ++b) {
        const C3D_BufCfg& bc = S.buf.buffers[b];
        const int stride = (int)((bc.flags[1] >> 16) & 0xFFF);
        // one GL buffer for this vertex buffer: every vertex the draw can reach (its attributes are inside a stride)
        GLuint vbo;
        {
            PartTimer pt(&g_gl.viewMs);
            vbo = viewFor(bc.ptr, vertices * (u32)std::max(stride, 1), GL_ARRAY_BUFFER);
        }
        if (!vbo) bindBuf(GL_ARRAY_BUFFER, 0);
        enabled |= bindLayout(ai, bc, vbo, stride);
    }
    for (u32 changed = (enabled ^ G.attribEnabled) & 0xffff; changed; changed &= changed - 1) {
        const unsigned r = __builtin_ctz(changed);
        const u32 bit = 1u << r;
        if ((enabled & bit) && !(G.attribEnabled & bit)) glEnableVertexAttribArray(r);
        else if (!(enabled & bit) && (G.attribEnabled & bit)) {
            glDisableVertexAttribArray(r);
            glVertexAttrib4f(r, 0, 0, 0, 1);
        }
    }
    G.attribEnabled = enabled;
    // (the pointers above keep their buffers; the array buffer stays bound: client arrays elsewhere unbind it, see unbindArray)
    return true;
}

GLenum glPrim(GPU_Primitive_t p) {
    switch (p) {
        case GPU_TRIANGLE_STRIP: return GL_TRIANGLE_STRIP;
        case GPU_TRIANGLE_FAN: return GL_TRIANGLE_FAN;
        default: return GL_TRIANGLES;
    }
}

void bindTarget(Target* t) {
    glNeeded();
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    glViewport(0, 0, t->w, t->h);
}

// ------------------------------------------------------------------ composing the screens onto the display
GLuint g_blitProg = 0;
GLint g_blitTex = -1;

void initBlit() {
#if W3D_GL_CG
    const char* vs =
        "void main(float2 a0, float2 a1, float4 out vgl_Position : POSITION, float2 out vtc0 : TEXCOORD0) {\n"
        "  vgl_Position = float4(a0, 0.0, 1.0);\n  vtc0 = a1;\n}\n";
    const char* fs = "float4 main(float2 vtc0 : TEXCOORD0, uniform sampler2D tex0) : COLOR {\n  return float4(tex2D(tex0, vtc0).rgb, 1.0);\n}\n";
#else
    const char* vs =
        "#version 100\nattribute vec2 a0;\nattribute vec2 a1;\nvarying vec2 vtc0;\n"
        "void main() {\n  gl_Position = vec4(a0, 0.0, 1.0);\n  vtc0 = a1;\n}\n";
    const char* fs = "#version 100\nprecision mediump float;\nvarying vec2 vtc0;\nuniform sampler2D tex0;\n"
                     "void main() {\n  gl_FragColor = vec4(texture2D(tex0, vtc0).rgb, 1.0);\n}\n";
#endif
    GLuint v = compileShader(GL_VERTEX_SHADER, vs, "blit vertex");
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs, "blit fragment");
    g_blitProg = glCreateProgram();
    glAttachShader(g_blitProg, v);
    glAttachShader(g_blitProg, f);
    glBindAttribLocation(g_blitProg, 0, "a0");
    glBindAttribLocation(g_blitProg, 1, "a1");
    glLinkProgram(g_blitProg);
    g_blitTex = glGetUniformLocation(g_blitProg, "tex0");
}

// A flat colour (with alpha) onto a display rect: the folded window's see-through bar
GLuint g_solidProg = 0;
GLint g_solidCol = -1;

void initSolid() {
#if W3D_GL_CG
    const char* vs =
        "void main(float2 a0, float2 a1, float4 out vgl_Position : POSITION, float2 out vtc0 : TEXCOORD0) {\n"
        "  vgl_Position = float4(a0, 0.0, 1.0);\n  vtc0 = a1;\n}\n";
    const char* fs = "float4 main(float2 vtc0 : TEXCOORD0, uniform float4 col) : COLOR {\n  return col;\n}\n";
#else
    const char* vs =
        "#version 100\nattribute vec2 a0;\nattribute vec2 a1;\nvarying vec2 vtc0;\n"
        "void main() {\n  gl_Position = vec4(a0, 0.0, 1.0);\n  vtc0 = a1;\n}\n";
    const char* fs = "#version 100\nprecision mediump float;\nvarying vec2 vtc0;\nuniform vec4 col;\n"
                     "void main() {\n  gl_FragColor = col;\n}\n";
#endif
    GLuint v = compileShader(GL_VERTEX_SHADER, vs, "solid vertex");
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs, "solid fragment");
    g_solidProg = glCreateProgram();
    glAttachShader(g_solidProg, v);
    glAttachShader(g_solidProg, f);
    glBindAttribLocation(g_solidProg, 0, "a0");
    glBindAttribLocation(g_solidProg, 1, "a1");
    glLinkProgram(g_solidProg);
    g_solidCol = glGetUniformLocation(g_solidProg, "col");
}

// A texture onto a display rect. Render targets have their row 0 at the bottom (GL), the console's at the top.
void blitTex(GLuint tex, compat::Rect r, bool rowZeroTop) {
    const float W = (float)compat::displayWidth(), H = (float)compat::displayHeight();
    // display rect (y down) -> clip space
    const float x0 = r.x / W * 2 - 1, x1 = (r.x + r.w) / W * 2 - 1;
    const float y0 = 1 - (r.y + r.h) / H * 2, y1 = 1 - r.y / H * 2;
    const float vb = rowZeroTop ? 1.0f : 0.0f, vt = 1.0f - vb;
    const float v[] = {x0, y0, 0, vb, x1, y0, 1, vb, x0, y1, 0, vt, x1, y1, 1, vt};
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    bindBuf(GL_ARRAY_BUFFER, 0);
    G.boundTex[0] = G.boundTex[1] = G.boundTex[2] = 0xFFFFFFFF;   // (bound here by hand)
    forgetAttribPtrs();
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, v);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, v + 2);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void blit(Target* t, compat::Rect r) { blitTex(t->color, r, false); }

// libctru's text console on the touch screen (console.cpp): a 320x240 texture updated when its text changed
GLuint g_consoleTex = 0;

void blitConsole(compat::Rect r) {
    const u32* px = compat::consolePixels();
    if (!g_consoleTex) {
        glGenTextures(1, &g_consoleTex);
        glBindTexture(GL_TEXTURE_2D, g_consoleTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 320, 240, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
        px = nullptr;
    }
    glBindTexture(GL_TEXTURE_2D, g_consoleTex);
    G.boundTex[0] = G.boundTex[1] = G.boundTex[2] = 0xFFFFFFFF;
    if (px) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 320, 240, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    }
    blitTex(g_consoleTex, r, true);
}

// Where the screens go, as the game had it when it ended the frame (it goes on while the frame is composed).
struct ComposeInfo {
    compat::Rect top, bottom, bar, hide;
    int mode, barOpacity;
    bool barShown, folded, bottomVisible, panelOpen, dark;
};
ComposeInfo composeInfo() {
    ComposeInfo c{};
    c.top = compat::layoutTop();
    c.bottom = compat::layoutBottom();
    c.barShown = compat::layoutPanelBar(&c.bar, &c.hide, &c.folded);
    c.mode = compat::layoutMode();
    c.barOpacity = compat::layoutBarOpacity();
    c.bottomVisible = compat::layoutBottomVisible();
    c.panelOpen = compat::layoutPanelOpen();
    c.dark = compat::layoutDarkMode();
    return c;
}

void compose(const ComposeInfo& ci) {
    glNeeded();
    glBindFramebuffer(GL_FRAMEBUFFER, compat::displayFramebuffer());
    glViewport(0, 0, compat::displayWidth(), compat::displayHeight());
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glColorMask(1, 1, 1, 1);
    G = GlShadow();
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (!g_blitProg) initBlit();
    glUseProgram(g_blitProg);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(g_blitTex, 0);
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    for (int a = 2; a < 16; ++a) glDisableVertexAttribArray(a);
    if (Target* top = g_outputs[GFX_TOP][GFX_LEFT]) blit(top, ci.top);
    // the touch screen: the GPU's target once drawn, the console from consoleInit / consoleClear until then
    Target* bot = g_outputs[GFX_BOTTOM][GFX_LEFT];
    if (bot && bot->drawn) compat::consoleHide();
    {   // mode 3: the window's bar (drag to move, the square folds the window away)
        const compat::Rect bar = ci.bar, hb = ci.hide;
        const bool hid = ci.folded;
        if (ci.barShown) {
            const int H = compat::displayHeight();
            // a folded window's bar is see-through (the setting's percent)
            const float alpha = hid ? ci.barOpacity / 100.0f : 1.0f;
            auto fill = [&](int x, int y, int w, int h, float r, float g, float b) {
                if (alpha >= 0.999f) {
                    glEnable(GL_SCISSOR_TEST);
                    glScissor(x, H - (y + h), w, h);
                    glClearColor(r, g, b, 1);
                    glClear(GL_COLOR_BUFFER_BIT);
                    glDisable(GL_SCISSOR_TEST);
                    return;
                }
                if (!g_solidProg) initSolid();
                const float W = (float)compat::displayWidth(), Hf = (float)H;
                const float x0 = x / W * 2 - 1, x1 = (x + w) / W * 2 - 1, y0 = 1 - (y + h) / Hf * 2, y1 = 1 - y / Hf * 2;
                const float v[] = {x0, y0, 0, 0, x1, y0, 1, 0, x0, y1, 0, 1, x1, y1, 1, 1};
                glUseProgram(g_solidProg);
                glUniform4f(g_solidCol, r, g, b, alpha);
                glEnable(GL_BLEND);
                glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
                bindBuf(GL_ARRAY_BUFFER, 0);
                forgetAttribPtrs();
                glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 16, v);
                glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 16, v + 2);
                glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
                glDisable(GL_BLEND);
                glUseProgram(g_blitProg);
            };
            const compat::PanelChrome ch = compat::panelChrome(ci.dark);   // gold, or steel in dark mode
            fill(bar.x - 3, bar.y - 2, bar.w + 6, bar.h + 2, ch.frame[0], ch.frame[1], ch.frame[2]);
            fill(bar.x, bar.y, bar.w, bar.h, ch.bar[0], ch.bar[1], ch.bar[2]);
            for (int i = 0; i < 3; ++i) fill(bar.x + bar.w / 2 - 40, bar.y + 7 + i * 5, 80, 2, ch.grip[0], ch.grip[1], ch.grip[2]);   // the grip
            fill(hb.x, hb.y, hb.w, hb.h, ch.hide[0], ch.hide[1], ch.hide[2]);
            fill(hb.x + 12, hb.y + hb.h / 2 - 1, hb.w - 24, 3, 1, 1, 1);                       // the minus ...
            if (hid) fill(hb.x + hb.w / 2 - 1, hb.y + 6, 3, hb.h - 12, 1, 1, 1);              // ... a plus when folded
        }
    }
    if (!ci.bottomVisible || (ci.mode == 3 && ci.bottom.w == 0)) {   // mode 3 with no menu open, or folded
        glDisableVertexAttribArray(0);
        glDisableVertexAttribArray(1);
        G = GlShadow();
        return;
    }
    if (ci.mode != 0) {   // a frame around the touch screen where it lies over the scene
        const compat::Rect b = ci.bottom;
        const int H = compat::displayHeight(), f = ci.panelOpen ? 3 : 2;
        glEnable(GL_SCISSOR_TEST);
        glScissor(b.x - f, H - (b.y + b.h) - f, b.w + 2 * f, b.h + 2 * f);
        const compat::PanelChrome ch = compat::panelChrome(ci.dark);   // gold, or steel in dark mode
        glClearColor(ch.frame[0], ch.frame[1], ch.frame[2], 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
    }
    if (compat::consoleShown() || !bot) blitConsole(ci.bottom);
    else blit(bot, ci.bottom);
    glDisableVertexAttribArray(0);
    glDisableVertexAttribArray(1);
    G = GlShadow();
}

}  // namespace

// ================================================================== the drawing thread
// WoWVita: the game's calls below only record what they were asked (the state as it is at each draw, not the vertex data);
// one thread on a core of its own turns the records into GL calls, in order, while the game goes on. It is what the 3DS's
// GPU was to the game: C3D_FrameBegin waits until the previous frame was carried out, and memory a queued draw may still
// read is changed only by the 3DS's rules (two buffers in turn, frees two frames late) - freeing itself is deferred here
// (deadLater), so an early free cannot pull memory from under a queued draw. All GL calls are made on this thread.
// W3D_GL_LATE=1 (PC tests): every record is carried out as late as the rules allow, and the vertices and indices are
// checked to be what they were when the draw was recorded.
namespace {

using compat::CommandHead;
enum Op : uint32_t { kOpDraw = 1, kOpDrawOn, kOpSetTarget, kOpClear, kOpWardrobeViewport, kOpNoScissor, kOpFrameBegin, kOpFrameEnd,
                     kOpFlush, kOpEager, kOpPrewarm, kOpCall, kOpQuit };
enum Part : uint8_t { kPartOps = 1, kPartAttr = 2, kPartEnv = 4 };   // (the vertex buffers go with every draw)

struct DrawCmd : CommandHead {
    u8 primitive, kind;          // kind: 0 vertices in order, 1 / 2 u8 / u16 indices
    u8 parts, buffers;
    u8 regFirst, regCount;       // the uniform registers written since the draw before
    u16 pad;
    int count, first;
    const void* indices;
    u32 checked, checkSum; // (W3D_GL_LATE)
    // then: C3D_BufCfg[buffers], C3D_FVec[regCount], DrawOps, C3D_AttrInfo, C3D_TexEnv[6] (the parts there are)
};
struct TargetCmd : CommandHead { Target* target; };
struct ClearCmd : CommandHead { Target* target; C3D_ClearBits bits; u32 color, depth; };
struct ViewportCmd : CommandHead { int v[6]; };
struct EagerCmd : CommandHead { float budgetMs; };
struct FrameEndCmd : CommandHead { ComposeInfo info; };
struct CallCmd : CommandHead { void (*fn)(void*); void* arg; };

const bool g_late = getenv("W3D_GL_LATE") != nullptr;
constexpr u32 kRingBytes = 4u << 20;   // (a frame of 1400 draws takes about 400 KB)
compat::CommandRing& g_ring = *new compat::CommandRing(kRingBytes, g_late);
pthread_t g_drawThread;
std::atomic<bool> g_threadOn{false};
std::atomic<bool> g_serial{false};     // `.dbg drawthread off`: every record is waited for (to compare)
pthread_t g_drawSelf;                  // (set by the drawing thread itself before it carries out anything)
std::atomic<bool> g_drawSelfSet{false};

DrawState g_sent;                      // what the drawing thread's state will be once it has read everything recorded
bool g_sentAny = false;
Target* g_frontTarget = nullptr;       // S.drawOn on the game's side
bool g_frontFrame = false;
u64 g_frontStartUs = 0;
float g_procMs = 0;
u32 g_frameEndPos = 0;
std::atomic<int> g_prewarmLeft{1};
std::atomic<uint32_t> g_prewarmBuiltSeen{0};
std::mutex g_seenLock;                 // the counters as of the last finished frame, for the game's thread
GlCounters g_glSeen;
uint32_t g_cleanSeen = 0;
double g_busyMs = 0, g_busySeen = 0;   // the drawing thread's own time (not asleep, without the wait for the screen)
u64 g_runStartUs = 0;
double g_waitedMs = 0;                 // the game's thread waiting for it
u32 g_checked = 0, g_checkBad = 0;     // (W3D_GL_LATE)

inline bool threaded() { return g_threadOn.load(std::memory_order_relaxed); }
inline bool onIt() { return g_drawSelfSet.load(std::memory_order_acquire) && pthread_equal(pthread_self(), g_drawSelf); }
void carryOut(const CommandHead* c);

// Room for a record; fill it, then submit() (one at a time, the game's main thread only).
CommandHead* g_open = nullptr;
template <class T> T* record(Op op, u32 extra = 0) { return (T*)(g_open = g_ring.reserve((u32)sizeof(T) + extra, op)); }
void submit() {
    g_ring.commit(g_open);
    if (!threaded()) {   // no thread (it could not be made, or before C3D_Init): at once
        while (CommandHead* n = g_ring.next()) { carryOut(n); g_ring.finish(n); }
    } else if (g_serial.load(std::memory_order_relaxed)) g_ring.waitFor(g_ring.written());
}

// f on the drawing thread, after everything recorded so far; returns when it is done.
template <class Fn> void onDrawThread(Fn&& f) {
    if (!threaded() || onIt()) { f(); return; }
    using F0 = std::remove_reference_t<Fn>;
    CallCmd* c = record<CallCmd>(kOpCall);
    c->fn = [](void* a) { (*(F0*)a)(); };
    c->arg = (void*)&f;
    submit();
    g_ring.waitFor(g_ring.written());
}

// ---- memory freed while records may still name it
struct Dead { u32 pos; void* data; bool texture; };
std::mutex& g_deadLock = *new std::mutex;
std::vector<Dead>& g_dead = *new std::vector<Dead>;
std::atomic<u32> g_deadCount{0};
void dropTexture(void* data) {
    {
        std::lock_guard<std::mutex> g(g_texLock);
        auto it = g_texByData.find((uintptr_t)data);
        if (it != g_texByData.end()) {
            if (it->second.gl) {
                g_glTexToDelete.push_back(it->second.gl);
                gpuMemGiven(it->second.total);   // (the free-memory estimate: gpuMemFree)
            }
            g_texByData.erase(it);
            g_texGen.fetch_add(1, std::memory_order_release);
        }
    }
    linearFree(data);   // vramAlloc and linearAlloc share the allocator here
}
// True: the drawing thread frees it once it has passed what is recorded now. False: nothing is queued, free it at once.
bool deadLater(void* data, bool texture) {
    if (!threaded() || onIt()) return false;
    const u32 pos = g_ring.written();
    if (g_ring.passed(pos)) return false;
    std::lock_guard<std::mutex> g(g_deadLock);
    g_dead.push_back({pos, data, texture});
    g_deadCount.fetch_add(1, std::memory_order_release);
    return true;
}
void freeDead() {   // the drawing thread, or a thread that needs the memory now (compat::drawThreadCatchUp)
    if (!g_deadCount.load(std::memory_order_acquire)) return;
    std::vector<Dead> now;
    {
        std::lock_guard<std::mutex> g(g_deadLock);
        size_t w = 0;
        for (const Dead& d : g_dead)
            if (g_ring.passed(d.pos)) now.push_back(d); else g_dead[w++] = d;
        g_dead.resize(w);
        g_deadCount.store((u32)w, std::memory_order_release);
    }
    for (const Dead& d : now) { if (d.texture) dropTexture(d.data); else compat::releaseNow(d.data); }
}

void busyUntilNow() {
    const u64 t = nowUs();
    g_busyMs += (t - g_runStartUs) / 1000.0;
    g_runStartUs = t;
}

void* drawThreadMain(void*) {
    g_drawSelf = pthread_self();
    g_drawSelfSet.store(true, std::memory_order_release);
    compat::placeDrawThread();
    for (bool run = true; run;) {
        g_runStartUs = nowUs();
        while (CommandHead* c = g_ring.next()) {
            const u32 op = c->op;
            carryOut(c);
            g_ring.finish(c);
            if (op == kOpFrameEnd || op == kOpCall) freeDead();
            if (op == kOpQuit) { run = false; break; }
        }
        freeDead();
        busyUntilNow();
        if (run) g_ring.sleep();
    }
    return nullptr;
}
void startDrawThread() {
    if (threaded() || getenv("W3D_NO_DRAWTHREAD")) return;
#if defined(__vita__)
    // b2449 crashed here at every start: the Vita's libstdc++ finds no pthread_cancel in the program, takes it for one
    // without threads, and std::mutex neither is set up nor locks; the first wait on a std::condition_variable then
    // unlocks a null mutex. Off until the queue and this layer have locks that work there: the drawing is done at once.
    return;
#endif
    compat::pinMainThread();   // (before the thread is placed next to it)
    pthread_attr_t a;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 2u << 20);   // (the shader compiler runs on it)
    g_threadOn = true;
    if (pthread_create(&g_drawThread, &a, drawThreadMain, nullptr)) {
        g_threadOn = false;
        logf("compat: no drawing thread, drawing on the main thread\n");
    }
    pthread_attr_destroy(&a);
}
void stopDrawThread() {
    if (!threaded()) return;
    record<CommandHead>(kOpQuit);
    submit();
    g_ring.waitFor(g_ring.written());
    pthread_join(g_drawThread, nullptr);
    g_threadOn = false;
    freeDead();
    if (g_late) logf("compat: late drawing: %u draws checked, %u with changed vertices or indices\n", g_checked, g_checkBad);
}

// ---- recording a draw
u32 sumOf(const void* p, size_t n) {
    const u8* b = (const u8*)p;
    u32 h = 2166136261u;
    for (; n >= 4; n -= 4, b += 4) { u32 w; memcpy(&w, b, 4); h = (h ^ w) * 16777619u; h ^= h >> 15; }
    for (; n; --n, ++b) h = (h ^ *b) * 16777619u;
    return h;
}
// The indices and the vertices they name (a range: shared buffers are long and other draws' parts may change).
u32 drawSum(const C3D_BufCfg* bufs, int n, int kind, int first, const void* indices, int count) {
    u32 lo = (u32)first, hi = (u32)(first + count), h = 0;
    if (kind) {
        lo = ~0u; hi = 0;
        for (int i = 0; i < count; ++i) {
            const u32 v = kind == 2 ? ((const u16*)indices)[i] : ((const u8*)indices)[i];
            lo = std::min(lo, v); hi = std::max(hi, v + 1);
        }
        h = sumOf(indices, (size_t)count * (size_t)kind);
    }
    if (hi <= lo) return h;
    for (int b = 0; b < n; ++b) {
        const size_t stride = (bufs[b].flags[1] >> 16) & 0xFFF;
        h = h * 31 + sumOf((const u8*)bufs[b].ptr + lo * stride, (hi - lo) * stride);
    }
    return h;
}
void writeDraw(GPU_Primitive_t primitive, int kind, int count, int first, const void* indices) {   // (submit() is the caller's)
    constexpr int vs = GPU_VERTEX_SHADER;
    u8 parts = 0;
    // (compared as bytes: the game also edits the stages through the pointers it keeps)
    if (!g_sentAny || memcmp((const DrawOps*)&F, (const DrawOps*)&g_sent, sizeof(DrawOps))) parts |= kPartOps;
    if (!g_sentAny || memcmp(&F.attr, &g_sent.attr, sizeof F.attr)) parts |= kPartAttr;
    if (!g_sentAny || memcmp(F.env, g_sent.env, sizeof F.env)) parts |= kPartEnv;
    g_sentAny = true;
    const int r0 = C3D_FVFirst[vs], r1 = std::min(C3D_FVEnd[vs], C3D_FVUNIF_COUNT), regs = std::max(0, r1 - r0);
    C3D_FVFirst[vs] = C3D_FVUNIF_COUNT;
    C3D_FVEnd[vs] = 0;
    const int bufs = F.buf.bufCount;
    const u32 extra = (u32)(bufs * sizeof(C3D_BufCfg) + regs * sizeof(C3D_FVec) + (parts & kPartOps ? sizeof(DrawOps) : 0) +
                            (parts & kPartAttr ? sizeof(C3D_AttrInfo) : 0) + (parts & kPartEnv ? sizeof F.env : 0));
    DrawCmd* c = record<DrawCmd>(kOpDraw, extra);
    c->primitive = (u8)primitive;   // (see carryOut: the enum's high bits)
    c->kind = (u8)kind;
    c->parts = parts;
    c->buffers = (u8)bufs;
    c->regFirst = (u8)(regs ? r0 : 0);
    c->regCount = (u8)regs;
    c->pad = (u16)((u32)primitive >> 8);
    c->count = count;
    c->first = first;
    c->indices = indices;
    c->checked = 0;
    u8* o = (u8*)(c + 1);
    auto put = [&](const void* p, size_t n) { memcpy(o, p, n); o += n; };
    put(F.buf.buffers, bufs * sizeof(C3D_BufCfg));
    put(&C3D_FVUnif[vs][regs ? r0 : 0], regs * sizeof(C3D_FVec));
    if (parts & kPartOps) { put((const DrawOps*)&F, sizeof(DrawOps)); memcpy((void*)(DrawOps*)&g_sent, (const DrawOps*)&F, sizeof(DrawOps)); }
    if (parts & kPartAttr) { put(&F.attr, sizeof F.attr); memcpy(&g_sent.attr, &F.attr, sizeof F.attr); }
    if (parts & kPartEnv) { put(F.env, sizeof F.env); memcpy(g_sent.env, F.env, sizeof F.env); }
    if (g_late) {
        c->checked = 1;
        c->checkSum = drawSum(F.buf.buffers, bufs, kind, first, indices, count);
    }
}
void drawAtOnce(GPU_Primitive_t primitive, int kind, int count, int first, const void* indices);
void recordDraw(GPU_Primitive_t primitive, int kind, int count, int first, const void* indices) {
    if (!g_frontTarget) return;
    if (!threaded() && !g_late) {   // nobody to hand it to (the Vita): the queue would only be a detour through cold memory
        g_sentAny = false;          // (a thread started later is sent everything once)
        drawAtOnce(primitive, kind, count, first, indices);
        return;
    }
    writeDraw(primitive, kind, count, first, indices);
    submit();
}

}  // namespace

// ================================================================== public citro3d API
extern "C" {

int compatDxtMode(void) { return g_dxtMode; }

// WoWVita: the god rays. compatAlphaMode: see State::alphaMode. compatTargetTexture: a C3D_Tex that samples a render target's colour
// (the top screen's included - a GL texture here; on a 3DS this would be a display transfer), valid while the target lives
void compatAlphaMode(int mode) { F.alphaMode = mode < 0 || mode > 3 ? 0 : mode; }
int compatTargetTexture(C3D_RenderTarget* rt, C3D_Tex* out) {
    if (!rt || !out) return 0;
    Target* t = targetOf(&rt->frameBuf);
    if (!t || !t->color) return 0;
    const uintptr_t key = (uintptr_t)t | 1u;   // (an odd address: no linear allocation starts there)
    {
        std::lock_guard<std::mutex> g(g_texLock);
        TexRec& r = g_texByData[key];
        r.gl = t->color;
        r.target = true;
        r.dirty = false;
        r.width = (u16)t->w;
        r.height = (u16)t->h;
        r.total = 1;
    }
    memset(out, 0, sizeof *out);
    out->data = (void*)key;
    out->width = (u16)t->w;
    out->height = (u16)t->h;
    out->fmt = GPU_RGBA8;
    out->param = GPU_TEXTURE_MAG_FILTER(GPU_LINEAR) | GPU_TEXTURE_MIN_FILTER(GPU_LINEAR) | GPU_TEXTURE_WRAP_S(GPU_CLAMP_TO_EDGE) |
                 GPU_TEXTURE_WRAP_T(GPU_CLAMP_TO_EDGE);
    return 1;
}   // WoWVita (game/source/main.cpp logs it)
// WoWVita: textures put off for lack of GPU memory so far (count, bytes), and what the GPU library has free (KB)
float compatMemAskMs() { return g_memAskMs; }   // WoWVita: how long the last GPU-memory question took

void compatTexMemory(uint32_t* skipped, uint32_t* skippedKb, uint32_t* gpuFreeKb) {
    *skipped = g_texSkipped;
    *skippedKb = g_texSkippedBytes / 1024;
    static bool asked = false;   // (the drawing thread keeps the estimate; only the first question waits for it)
    if (!asked) { asked = true; onDrawThread([] { (void)gpuMemFree(); }); }
#if defined(__vita__)
    const size_t f = g_memFreeCached;
#else
    const size_t f = (size_t)-1;
#endif
    *gpuFreeKb = f == (size_t)-1 ? 0 : (uint32_t)(f / 1024);   // (build 13: was 1 << 40 - 0 on the Vita's 32-bit size_t, never logged)
}

// WoWVita: upload textures the game has finished writing before their first draw, for at most budgetMs a frame (a
// burst of new textures when turning or walking into a new area used to land in one frame). Returns how many wait.
static void eagerUploads(float budgetMs) {
    const double t0 = nowMs();
    bool any = false;
    for (;;) {
        if (nowMs() - t0 >= budgetMs) break;
        uintptr_t key;
        TexRec* rec = nullptr;
        {   // (records are erased by this thread only: the upload itself needs no lock, the game's threads would wait for it)
            std::lock_guard<std::mutex> lk(g_texLock);
            if (g_eagerQ.empty()) break;
            key = g_eagerQ.back();
            g_eagerQ.pop_back();
            auto it = g_texByData.find(key);
            if (it == g_texByData.end()) continue;
            if (!it->second.dirty || it->second.target || !it->second.flushed || !uploadFits(it->second)) continue;
            rec = &it->second;
            rec->dirty = false;
        }
        TexRec& r = *rec;
        if (r.gl && W3D_DIRECT) {
            g_oldTex.push_back({r.gl, g_frameNo});
            r.gl = 0; r.chip = 0; r.appliedParam = 0xFFFFFFFF;
        }
        if (!r.gl) glGenTextures(1, &r.gl);
        if (!any) {
            if (G.activeUnit != 0) { glActiveTexture(GL_TEXTURE0); G.activeUnit = 0; }
            any = true;
        }
        glBindTexture(GL_TEXTURE_2D, r.gl);
        const double u0 = nowMs();
        uploadTex(r, (const u8*)key);
        gpuMemUsed(r.total);
        const double dt = nowMs() - u0;
        std::lock_guard<std::mutex> g(g_workLock);
        ++g_upN;
        g_upMs += dt;
        if (dt > g_upWorstMs) g_upWorstMs = dt;
        ++g_eagerN;
    }
    if (any) glBindTexture(GL_TEXTURE_2D, G.boundTex[0] == 0xFFFFFFFF ? 0 : G.boundTex[0]);
}
// (recorded: the uploads run on the drawing thread, after the frame before)
int compatEagerUploads(float budgetMs) { record<EagerCmd>(kOpEager)->budgetMs = budgetMs; submit(); return 0; }

// WoWVita: build listed programs ahead (see rememberProgram), for at most budgetMs. Returns how many are still waiting.
static int prewarmShaders(float budgetMs) {
    if (!g_prewarmLoaded) {
        g_prewarmLoaded = true;
        if (FILE* f = fopen(kProgListPath, "rb")) {
            std::unordered_map<std::string, bool> seen;
            u32 n = 0;
            while (fread(&n, 4, 1, f) == 1 && n == sizeof(TevKey) + 4) {
                std::string k(n, '\0');
                if (fread(&k[0], 1, n, f) != n) break;
                if (!seen[k]) { seen[k] = true; g_prewarm.push_back(k); }
            }
            fclose(f);
            // rewrite the list without duplicates (a run adds only what was new, but crashes can repeat lines)
            if (FILE* o = fopen(kProgListPath, "wb")) {
                for (const std::string& k : g_prewarm) { const u32 m = (u32)k.size(); fwrite(&m, 4, 1, o); fwrite(k.data(), 1, m, o); }
                fclose(o);
            }
        }
    }
    if (g_prewarm.empty()) return 0;
    const double t0 = nowMs();
    C3D_TexEnv envSave[6];
    memcpy(envSave, S.env, sizeof envSave);
    const bool atSave = S.alphaTest;
    const GPU_TESTFUNC afSave = S.alphaFunc;
    g_prewarming = true;
    bool any = false;
    for (size_t i = 0; i < g_prewarm.size();) {
        if (nowMs() - t0 >= budgetMs) break;
        const std::string& k = g_prewarm[i];
        u32 vsId;
        memcpy(&vsId, k.data() + sizeof(TevKey), 4);
        auto dv = g_dvleById.find(vsId);
        if (dv == g_dvleById.end()) { ++i; continue; }   // its vertex shader is not in use yet: later
        if (!g_programs.count(k)) {
            TevKey tk;
            memcpy(&tk, k.data(), sizeof tk);
            for (int e = 0; e < 6; ++e) {
                S.env[e].srcRgb = tk.srcRgb[e];
                S.env[e].srcAlpha = tk.srcAlpha[e];
                S.env[e].funcRgb = tk.funcRgb[e];
                S.env[e].funcAlpha = tk.funcAlpha[e];
                S.env[e].scaleRgb = tk.scaleRgb[e];
                S.env[e].scaleAlpha = tk.scaleAlpha[e];
                S.env[e].opAll = tk.op[e];
            }
            S.alphaTest = tk.alphaFunc != (u8)GPU_ALWAYS;
            S.alphaFunc = (GPU_TESTFUNC)tk.alphaFunc;
            if (tevKeyString(vsId) == k) {   // (decoded back to the same key: build it under that key)
                buildProgram(k, dv->second);
                ++g_prewarmBuilt;
                any = true;
            }
        }
        g_prewarm[i] = g_prewarm.back();
        g_prewarm.pop_back();
    }
    g_prewarming = false;
    memcpy(S.env, envSave, sizeof envSave);
    S.alphaTest = atSave;
    S.alphaFunc = afSave;
    if (any) G.program = 0;   // (buildProgram leaves its program bound)
    return (int)g_prewarm.size();
}
// (returns what the last finished turn left; 1 until the first has run)
int compatPrewarmShaders(float budgetMs, uint32_t* builtTotal) {
    record<EagerCmd>(kOpPrewarm)->budgetMs = budgetMs;
    submit();
    const int left = g_prewarmLeft.load(std::memory_order_acquire);
    if (builtTotal) *builtTotal = g_prewarmBuiltSeen.load(std::memory_order_relaxed);
    return left;
}

// WoWVita: shader compiles and texture uploads since the last call (the game logs them: perf_events.txt)
void compatGpuWork(uint32_t* compiled, uint32_t* cached, uint32_t* failedLoads, float* compileMs, float* cacheMs,
                   float* worstCompileMs, uint32_t* uploads, float* uploadMs, float* worstUploadMs) {
    std::lock_guard<std::mutex> g(g_workLock);
    *compiled = g_shCompiled; *cached = g_shCached; *failedLoads = g_shFailedLoads;
    *compileMs = (float)g_shCompileMs; *cacheMs = (float)g_shCacheMs; *worstCompileMs = (float)g_shWorstMs;
    *uploads = g_upN; *uploadMs = (float)g_upMs; *worstUploadMs = (float)g_upWorstMs;
    g_shCompiled = g_shCached = g_shFailedLoads = 0;
    g_shCompileMs = g_shCacheMs = g_shWorstMs = 0;
    g_upN = 0;
    g_upMs = g_upWorstMs = 0;
}

bool C3D_Init(size_t cmdBufSize) {
    (void)cmdBufSize;
    if (S.inited) return true;
    startDrawThread();
    bool ok = false;
    onDrawThread([&] { ok = compat::platformInitGL(); });
    if (!ok) { stopDrawThread(); return false; }
    S.inited = true;
    if (const char* e = getenv("W3D_NO_VBO")) g_useVbo = *e != '1';
    for (int i = 0; i < 6; ++i) C3D_TexEnvInit(&F.env[i]);
    AttrInfo_Init(&F.attr);
    BufInfo_Init(&F.buf);
    F.alphaTest = false;
    F.depthTest = true;
    F.depthFunc = GPU_GREATER;
    F.writeMask = GPU_WRITE_ALL;
    F.cull = GPU_CULL_BACK_CCW;
    F.eqC = F.eqA = GPU_BLEND_ADD;
    F.sC = F.sA = GPU_SRC_ALPHA;
    F.dC = F.dA = GPU_ONE_MINUS_SRC_ALPHA;
    G = GlShadow();
    return true;
}

void C3D_Fini(void) {
    if (!S.inited) return;
    onDrawThread([] {
    for (auto& kv : g_programs)
        if (kv.second.prog) glDeleteProgram(kv.second.prog);
    for (auto& recent : g_recentPrograms) recent.program = nullptr;
    packedOwner = nullptr;
    g_programs.clear();
    g_lastProg = nullptr;
    for (auto& kv : g_vs)
        if (kv.second.shader) glDeleteShader(kv.second.shader);
    g_vs.clear();
    compat::platformShutdownGL();
    });
    stopDrawThread();
    S.inited = false;
}

float C3D_GetCmdBufUsage(void) { return 0.05f; }
float C3D_GetDrawingTime(void) { return S.drawMs; }
float C3D_GetProcessingTime(void) { return g_procMs; }
float C3D_FrameRate(float fps) { (void)fps; return 60.0f; }
void C3D_FrameSync(void) {}
u32 C3D_FrameCounter(int id) { (void)id; return 0; }

void C3D_BindProgram(shaderProgram_s* program) { F.program = program; }
// Native-resolution subviewport for the wardrobe, in top-screen UI coordinates.
static void wardrobeViewport(int x, int y, int w, int h, int canvasW, int canvasH) {
    if (!S.drawOn) return;
    glNeeded();
    Target* t = S.drawOn;
    if (w <= 0 || h <= 0 || canvasW <= 0 || canvasH <= 0) {
        glDisable(GL_SCISSOR_TEST);
        glViewport(0, 0, t->w, t->h);
        return;
    }
    const int left = x * t->w / canvasW, right = (x + w) * t->w / canvasW;
    const int bottom = (canvasH - y - h) * t->h / canvasH, top = (canvasH - y) * t->h / canvasH;
    glViewport(left, bottom, right - left, top - bottom);
    glEnable(GL_SCISSOR_TEST);
    glScissor(left, bottom, right - left, top - bottom);
    glDepthMask(GL_TRUE);
    G.depthMask = 1;
    G.opsVer = 0;
    glClear(GL_DEPTH_BUFFER_BIT);
}

extern "C" void compatWardrobeViewport(int x, int y, int w, int h, int canvasW, int canvasH) {
    const int v[6] = {x, y, w, h, canvasW, canvasH};
    memcpy(record<ViewportCmd>(kOpWardrobeViewport)->v, v, sizeof v);
    submit();
}

void C3D_SetViewport(u32 x, u32 y, u32 w, u32 h) {
    // the game's viewport is in tilted 3DS units on screens; only full-target viewports are used, keep it full
    (void)x; (void)y; (void)w; (void)h;
}
void C3D_SetScissor(GPU_SCISSORMODE mode, u32 left, u32 top, u32 right, u32 bottom) {
    (void)left; (void)top; (void)right; (void)bottom;
    if (mode == GPU_SCISSOR_DISABLE) { record<CommandHead>(kOpNoScissor); submit(); }
}

namespace {
inline uint32_t primTris(GPU_Primitive_t primitive, int n) {
    return primitive == GPU_TRIANGLES ? (uint32_t)(n / 3) : n >= 3 ? (uint32_t)(n - 2) : 0u;   // (strips and fans)
}
}  // namespace

#include "c3d_direct.hpp"

static void drawIndexed(GPU_Primitive_t primitive, int count, GLenum type, const void* indices, GLuint ibo, uintptr_t indexOffset, uintptr_t idxAt, u32 maxIndex);

static void drawArraysNow(GPU_Primitive_t primitive, int first, int size) {
    const bool timing = isOn(g_glTiming);
    const double t0 = timing ? nowMs() : 0.0;
    if (timing) g_gl.timerCalls += 2;
#if W3D_DIRECT
    // (the chip only knows draws with an index list: 0, 1, 2 and so on, once for all of them)
    static GLuint counting = 0;
    static uintptr_t countingChip = 0;
    if (g_direct && !counting) {
        std::vector<u16> list(0xFFFF);
        for (size_t i = 0; i < list.size(); ++i) list[i] = (u16)i;
        glGenBuffers(1, &counting);
        bindBuf(GL_ELEMENT_ARRAY_BUFFER, counting);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, list.size() * 2, list.data(), GL_STATIC_DRAW);
        countingChip = chipBuffer(GL_ELEMENT_ARRAY_BUFFER, list.size() * 2);
    }
    if (g_direct && countingChip && size > 0 && first >= 0 && first + size <= 0xFFFF && S.drawOn) {
        drawIndexed(primitive, size, GL_UNSIGNED_SHORT, nullptr, counting, (uintptr_t)first * 2, countingChip + (uintptr_t)first * 2, (u32)(first + size - 1));
    } else
#endif
    if (size > 0 && prepareDraw((u32)(first + size))) {
        {
            PartTimer pt(&g_gl.driverMs);
            glDrawArrays(glPrim(primitive), first, size);
        }
        g_needGl = false;
        ++g_gl.draws;
        g_gl.tris += primTris(primitive, size);
    }
    if (timing) g_gl.drawMs += nowMs() - t0;
}

static void drawElementsImpl(GPU_Primitive_t primitive, int count, int type, const void* indices);
static void drawElementsNow(GPU_Primitive_t primitive, int count, int type, const void* indices) {
    const bool timing = isOn(g_glTiming);
    const double t0 = timing ? nowMs() : 0.0;
    if (timing) g_gl.timerCalls += 2;
    drawElementsImpl(primitive, count, type, indices);
    if (timing) g_gl.drawMs += nowMs() - t0;
}

static void drawElementsImpl(GPU_Primitive_t primitive, int count, int type, const void* indices) {
    if (count <= 0 || !S.drawOn) return;
    const bool u16idx = type == C3D_UNSIGNED_SHORT;
    const GLenum t = u16idx ? GL_UNSIGNED_SHORT : GL_UNSIGNED_BYTE;
    // the index list first: its largest index says how much of the vertex buffers the draw reads
    u32 maxIndex = 0;
    GLuint ibo;
    uintptr_t indexOffset = 0;
    {
        PartTimer pt(&g_gl.viewMs);
        ibo = viewFor(indices, (u32)count * (u16idx ? 2 : 1), GL_ELEMENT_ARRAY_BUFFER, count, u16idx, &maxIndex, &indexOffset);
    }
    if (!ibo) {
        bindBuf(GL_ELEMENT_ARRAY_BUFFER, 0);
        if (u16idx) { const u16* q = (const u16*)indices; for (int i = 0; i < count; ++i) maxIndex = std::max<u32>(maxIndex, q[i]); }
        else { const u8* q = (const u8*)indices; for (int i = 0; i < count; ++i) maxIndex = std::max<u32>(maxIndex, q[i]); }
    }
    drawIndexed(primitive, count, t, indices, ibo, indexOffset, ibo && u16idx && g_viewChip ? g_viewChip + indexOffset : 0, maxIndex);
}

// ibo 0: the list is at indices; idxAt: its address for the chip (0: not one for it)
static void drawIndexed(GPU_Primitive_t primitive, int count, GLenum t, const void* indices, GLuint ibo, uintptr_t indexOffset, uintptr_t idxAt, u32 maxIndex) {
#if !W3D_DIRECT
    (void)idxAt;
#else
    DirectTry dt;
    if (idxAt && directDraw(primitive, count, idxAt, maxIndex + 1, dt)) {
        ++g_gl.draws;
        ++g_directDraws;
        g_gl.tris += primTris(primitive, count);
        return;
    }
#endif
    if (!prepareDraw(maxIndex + 1)) return;
    {
        PartTimer pt(&g_gl.driverMs);
        if (ibo) {
            bindBuf(GL_ELEMENT_ARRAY_BUFFER, ibo);
            glDrawElements(glPrim(primitive), count, t, (const void*)indexOffset);
        } else {
            glDrawElements(glPrim(primitive), count, t, indices);
        }
    }
    g_needGl = false;
#if W3D_DIRECT
    if (dt.program) directLearn(dt, count, idxAt);
#endif
    ++g_gl.draws;
    g_gl.tris += primTris(primitive, count);
}

void C3D_DrawArrays(GPU_Primitive_t primitive, int first, int size) {
    if (size > 0 && !isOn(g_noDraws)) recordDraw(primitive, 0, size, first, nullptr);
}
void C3D_DrawElements(GPU_Primitive_t primitive, int count, int type, const void* indices) {
    if (count > 0 && !isOn(g_noDraws)) recordDraw(primitive, type == C3D_UNSIGNED_SHORT ? 2 : 1, count, 0, indices);
}

// WoWVita profiler: the counters above since the start (the caller takes differences) and the switch for the drawMs timing.
extern "C" void compatGlStats(uint32_t* draws, uint32_t* tris, uint32_t* programSwitches, uint32_t* uniformCalls, uint32_t* bufferViews,
                              uint32_t* bufferUploads, uint64_t* bufferUploadBytes, uint32_t* texBindCalls, double* drawMs, double* viewMs, double* texMs, double* driverMs) {
    std::lock_guard<std::mutex> lk(g_seenLock);   // (as of the last frame the drawing thread finished)
    const GlCounters& c = g_glSeen;
    *draws = c.draws; *tris = c.tris; *programSwitches = c.programSwitches; *uniformCalls = c.uniformCalls;
    *bufferViews = c.bufferViews; *bufferUploads = c.bufferUploads; *bufferUploadBytes = c.bufferUploadBytes;
    *texBindCalls = c.texBindCalls; *drawMs = c.drawMs; *viewMs = c.viewMs; *texMs = c.texMs; *driverMs = c.driverMs;
}
// `.dbg drawdirect on|off` (on < 0: only asked) and how the draws went since the start; false: not in this build
extern "C" bool compatDirect(int on, uint32_t* direct, uint32_t* kinds, uint32_t* refused) {
#if W3D_DIRECT
    // (on: 1; 0: off, also at the next start; 2: a test, vitaGL draws everything and each draw is compared; -1: only the numbers)
    if (on >= 0) onDrawThread([&] {
        g_direct = on != 0;
        g_checkEvery = on == 2 ? 1 : kCheckEvery;
        directNote(on ? nullptr : "off\n");
        g_directSince = 0;
    });
    *direct = g_directDraws; *kinds = g_directKinds; *refused = g_directRefused;
    return g_direct;
#else
    (void)on; (void)g_direct;
    *direct = *kinds = *refused = 0;
    return false;
#endif
}
extern "C" void compatFloorTest(int noDraws, int noPixels, int timeGpu) {   // (`.dbg profiler floor`)
    g_noDraws = noDraws != 0;
    g_noPixels = noPixels != 0;
    g_timeGpu = timeGpu != 0;
}
extern "C" void compatReplayStart() { g_replay = gxmreplay::Result(); g_replayStep = 1; }
extern "C" int compatReplayText(char* out, int size) {   // 0: not done
    const gxmreplay::Result& r = g_replay;
    if (g_replayStep || !r.done) return 0;
    if (r.problem) snprintf(out, (size_t)size, "no replay: %s", r.problem);
    else snprintf(out, (size_t)size, "this picture without the game: %d draws, %d calls: %.1f ms a frame (%.1f ms of it the processor's calls) | only the %d calls that change something: %.1f ms a frame (%.1f) | one frame alone %.1f ms | the picture came out %s",
                  r.draws, r.calls, r.frameMs, r.issueMs, r.callsNeeded, r.neededFrameMs, r.neededIssueMs, r.aloneMs,
                  r.same == 1 ? "the same" : r.same == 0 ? "DIFFERENT: do not trust these numbers" : "unchecked");
    return 1;
}
extern "C" float compatGpuMs() { return g_gpuMs; }
extern "C" void compatGlTiming(int on) { g_glTiming = on != 0; }
extern "C" uint32_t compatCleanViewHits() { std::lock_guard<std::mutex> lk(g_seenLock); return g_cleanSeen; }
extern "C" uint32_t compatGlTimerCalls() { std::lock_guard<std::mutex> lk(g_seenLock); return g_glSeen.timerCalls; }
// what one clock read costs (us): the timers' own price, which the profile takes off
extern "C" double compatGlTimerCostUs() {
    const double t0 = nowMs();
    double sink = 0;
    for (int i = 0; i < 20000; ++i) sink += nowMs();
    const double t1 = nowMs();
    (void)sink;
    return (t1 - t0) * 1000.0 / 20001.0;
}

void C3D_ImmDrawBegin(GPU_Primitive_t primitive) { (void)primitive; }
void C3D_ImmSendAttrib(float x, float y, float z, float w) { (void)x; (void)y; (void)z; (void)w; }
void C3D_ImmDrawEnd(void) {}
C3D_FVec* C3D_FixedAttribGetWritePtr(int id) {
    static C3D_FVec fixed[12];
    return &fixed[(unsigned)id % 12];
}

// ------------------------------------------------------------------ attributes / buffers (citro3d's encoding)
void AttrInfo_Init(C3D_AttrInfo* info) {
    memset(info, 0, sizeof(*info));
    info->flags[1] = 0xFFF << 16;
}

int AttrInfo_AddLoader(C3D_AttrInfo* info, int regId, GPU_FORMATS format, int count) {
    if (info->attrCount == 12) return -1;
    int id = info->attrCount++;
    if (regId < 0) regId = id;
    if (id < 8) info->flags[0] |= GPU_ATTRIBFMT(id, count, format);
    else info->flags[1] |= GPU_ATTRIBFMT(id - 8, count, format);
    info->flags[1] = (info->flags[1] & ~(0xF0000000 | BIT(id + 16))) | (id << 28);
    info->permutation |= (u64)regId << (id * 4);
    return id;
}

int AttrInfo_AddFixed(C3D_AttrInfo* info, int regId) {
    if (info->attrCount == 12) return -1;
    int id = info->attrCount++;
    if (regId < 0) regId = id;
    info->flags[1] = (info->flags[1] & ~0xF0000000) | (id << 28);
    info->permutation |= (u64)regId << (id * 4);
    return id;
}

C3D_AttrInfo* C3D_GetAttrInfo(void) { return &F.attr; }
void C3D_SetAttrInfo(C3D_AttrInfo* info) {
    if (info != &F.attr) memcpy(&F.attr, info, sizeof(*info));
}

void BufInfo_Init(C3D_BufInfo* info) {
    // The live draw loop only reads [0, bufCount). Add overwrites every field.
    if (info == &F.buf) {
        info->base_paddr = 0;
        info->bufCount = 0;
    } else memset(info, 0, sizeof(*info));
}

int BufInfo_Add(C3D_BufInfo* info, const void* data, ptrdiff_t stride, int attribCount, u64 permutation) {
    if (info->bufCount == 12) return -1;
    int id = info->bufCount++;
    C3D_BufCfg* buf = &info->buffers[id];
    buf->offset = (u32)(uintptr_t)data;
    buf->ptr = data;
    buf->flags[0] = (u32)(permutation & 0xFFFFFFFF);
    buf->flags[1] = (u32)((permutation >> 32) & 0xFFFF) | ((u32)stride << 16) | ((u32)attribCount << 28);
    return id;
}

C3D_BufInfo* C3D_GetBufInfo(void) { return &F.buf; }
void C3D_SetBufInfo(C3D_BufInfo* info) {
    if (info != &F.buf) memcpy(&F.buf, info, sizeof(*info));
}

// ------------------------------------------------------------------ TEV
C3D_TexEnv* C3D_GetTexEnv(int id) { return &F.env[id % 6]; }
void C3D_SetTexEnv(int id, C3D_TexEnv* env) {
    if (env) memcpy(&F.env[id % 6], env, sizeof(*env));
    else C3D_TexEnvInit(&F.env[id % 6]);
}
void C3D_DirtyTexEnv(C3D_TexEnv* env) { (void)env; }
void C3D_TexEnvBufUpdate(int mode, int mask) { (void)mode; (void)mask; }
void C3D_TexEnvBufColor(u32 color) { F.envBufColor = color; }

// ------------------------------------------------------------------ fragment operations
void C3D_DepthMap(bool bIsZBuffer, float zScale, float zOffset) { (void)bIsZBuffer; (void)zScale; (void)zOffset; }
void C3D_CullFace(GPU_CULLMODE mode) { F.cull = mode; }
void C3D_StencilTest(bool enable, GPU_TESTFUNC function, int ref, int inputMask, int writeMask) {
    (void)enable; (void)function; (void)ref; (void)inputMask; (void)writeMask;
}
void C3D_StencilOp(GPU_STENCILOP sfail, GPU_STENCILOP dfail, GPU_STENCILOP pass) { (void)sfail; (void)dfail; (void)pass; }
void C3D_BlendingColor(u32 color) { F.blendColor = color; }
void C3D_EarlyDepthTest(bool enable, GPU_EARLYDEPTHFUNC function, u32 ref) { (void)enable; (void)function; (void)ref; }
void C3D_DepthTest(bool enable, GPU_TESTFUNC function, GPU_WRITEMASK writemask) {
    F.depthTest = enable;
    F.depthFunc = function;
    F.writeMask = writemask;
}
void C3D_AlphaTest(bool enable, GPU_TESTFUNC function, int ref) {
    F.alphaTest = enable;
    F.alphaFunc = function;
    F.alphaRef = ref;
}
void C3D_AlphaBlend(GPU_BLENDEQUATION colorEq, GPU_BLENDEQUATION alphaEq, GPU_BLENDFACTOR srcClr, GPU_BLENDFACTOR dstClr,
                    GPU_BLENDFACTOR srcAlpha, GPU_BLENDFACTOR dstAlpha) {
    F.eqC = colorEq;
    F.eqA = alphaEq;
    F.sC = srcClr;
    F.dC = dstClr;
    F.sA = srcAlpha;
    F.dA = dstAlpha;
}
void C3D_ColorLogicOp(GPU_LOGICOP op) {
    (void)op;   // only "copy" makes sense here: plain replace
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
}
void C3D_FragOpMode(GPU_FRAGOPMODE mode) { (void)mode; }
void C3D_FragOpShadow(float scale, float bias) { (void)scale; (void)bias; }

// fog / gas: the game computes its fog in the shaders; the fixed-function fog is not emulated
void FogLut_FromArray(C3D_FogLut* lut, const float data[256]) { (void)lut; (void)data; }
void FogLut_Exp(C3D_FogLut* lut, float density, float gradient, float near, float far) { (void)lut; (void)density; (void)gradient; (void)near; (void)far; }
void C3D_FogGasMode(GPU_FOGMODE fogMode, GPU_GASMODE gasMode, bool zFlip) { (void)fogMode; (void)gasMode; (void)zFlip; }
void C3D_FogColor(u32 color) { (void)color; }
void C3D_FogLutBind(C3D_FogLut* lut) { (void)lut; }

void C3D_UpdateUniforms(GPU_SHADER_TYPE type) { (void)type; }

// ------------------------------------------------------------------ textures
bool C3D_TexInitWithParams(C3D_Tex* tex, C3D_TexCube* cube, C3D_TexInitParams p) {
    (void)cube;
    if (p.type != GPU_TEX_2D && p.type != GPU_TEX_SHADOW_2D) return false;
    const u32 size = (u32)p.width * p.height * fmtBits(p.format) / 8;
    const u32 total = C3D_TexCalcTotalSize(size, p.maxLevel);
    void* data = p.onVram ? vramAlloc(total) : linearAlloc(total);
    if (!data) return false;
    memset(tex, 0, sizeof(*tex));
    tex->data = data;
    tex->fmt = p.format;
    tex->size = size;
    tex->width = p.width;
    tex->height = p.height;
    tex->param = GPU_TEXTURE_MODE(p.type);
    if (p.format == GPU_ETC1) tex->param |= GPU_TEXTURE_ETC1_PARAM;
    tex->border = 0;
    tex->maxLevel = p.maxLevel;
    tex->minLevel = 0;
    TexRec r;
    r.width = p.width;
    r.height = p.height;
    r.fmt = p.format;
    r.maxLevel = p.maxLevel;
    r.total = total;
    std::lock_guard<std::mutex> g(g_texLock);
    g_texByData[(uintptr_t)data] = r;
    return true;
}

void C3D_TexLoadImage(C3D_Tex* tex, const void* data, GPU_TEXFACE face, int level) {
    (void)face;
    u32 size = 0;
    void* out = C3D_Tex2DGetImagePtr(tex, level, &size);
    if (!out || !data) return;
    memcpy(out, data, size);
    markDirtyRange(out, size);
}

void C3D_TexGenerateMipmap(C3D_Tex* tex, GPU_TEXFACE face) { (void)face; markDirtyRange(tex->data, 1); }

void C3D_TexBind(int unitId, C3D_Tex* tex) {
    if (unitId < 0 || unitId > 2) return;
    F.texData[unitId] = tex ? tex->data : nullptr;
    F.texParam[unitId] = tex ? tex->param : 0;
}

void C3D_TexFlush(C3D_Tex* tex) {
    if (tex && tex->data) markDirtyRange(tex->data, 1);
}

void C3D_TexDelete(C3D_Tex* tex) {
    if (!tex || !tex->data) return;
    void* data = tex->data;
    if (!deadLater(data, true)) dropTexture(data);
    for (int u = 0; u < 3; ++u)
        if (F.texData[u] == data) F.texData[u] = nullptr;
    tex->data = nullptr;
}

void C3D_TexShadowParams(bool perspective, float bias) { (void)perspective; (void)bias; }

void C3D_SyncTextureCopy(u32* inadr, u32 indim, u32* outadr, u32 outdim, u32 size, u32 flags) {
    (void)indim; (void)outdim; (void)flags;
    if (!inadr || !outadr || !size) return;
    memmove(outadr, inadr, size);
    markDirtyRange(outadr, size);
}
void C3D_SyncDisplayTransfer(u32* inadr, u32 indim, u32* outadr, u32 outdim, u32 flags) {
    (void)inadr; (void)indim; (void)outadr; (void)outdim; (void)flags;
}
void C3D_SyncMemoryFill(u32* buf0a, u32 buf0v, u32* buf0e, u16 control0, u32* buf1a, u32 buf1v, u32* buf1e, u16 control1) {
    (void)control0; (void)control1;
    if (buf0a && buf0e) for (u32* p = buf0a; p < buf0e; ++p) *p = buf0v;
    if (buf1a && buf1e) for (u32* p = buf1a; p < buf1e; ++p) *p = buf1v;
}

// ------------------------------------------------------------------ render targets
static Target* newTarget(int w, int h, bool screen, GLuint colorTex, bool depth) {
    glNeeded();
    Target* t = new Target();
    memset(&t->t, 0, sizeof t->t);
    t->screen = screen;
    t->w = w;
    t->h = h;
    glGenFramebuffers(1, &t->fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    if (colorTex) {
        t->color = colorTex;
    } else {
        glGenTextures(1, &t->color);
        glBindTexture(GL_TEXTURE_2D, t->color);
        G.boundTex[0] = G.boundTex[1] = G.boundTex[2] = 0xFFFFFFFF;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->color, 0);
    if (depth) {
        glGenRenderbuffers(1, &t->depth);
        glBindRenderbuffer(GL_RENDERBUFFER, t->depth);
#if defined(__vita__)
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t->depth);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_RENDERBUFFER, t->depth);
#else
        glRenderbufferStorage(GL_RENDERBUFFER, 0x81A6 /* GL_DEPTH_COMPONENT24 (ES3 context) */, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, t->depth);
#endif
    }
    const GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE) logf("compat: framebuffer %dx%d incomplete (0x%x)\n", w, h, st);
    glBindFramebuffer(GL_FRAMEBUFFER, compat::displayFramebuffer());
    G.boundTex[0] = G.boundTex[1] = G.boundTex[2] = 0xFFFFFFFF;
    g_targets.push_back(t);
    return t;
}

static C3D_RenderTarget* createTarget(int width, int height, GPU_COLORBUF colorFmt, C3D_DEPTHTYPE depthFmt) {
    // A 3DS screen target is made portrait (240 x 400): the GL one is landscape, and the top screen is made at the
    // size it is shown at on the display, so the scene is rendered at the Vita's resolution.
    const int lw = height, lh = width;
    // WoWVita: the touch screen is drawn at twice its 320x240 (its window is shown 1.5x on the display): with the HD
    // fonts (ui.w3dp, --ui-font-scale) its text and icons come out sharp instead of stretched
    const compat::Rect r = lw >= 400 ? compat::layoutTopMax() : compat::Rect{0, 0, lw * 2, lh * 2};
    const int w = std::max(lw, r.w), h = std::max(lh, r.h);
    Target* t = newTarget(w, h, true, 0, C3D_DEPTHTYPE_OK(depthFmt));
    t->logicalW = lw;
    t->logicalH = lh;
    C3D_FrameBuf* fb = &t->t.frameBuf;
    fb->width = (u16)width;
    fb->height = (u16)height;
    fb->colorFmt = colorFmt;
    fb->colorBuf = t;   // non-null, never dereferenced by the game
    fb->colorMask = 0xF;
    if (C3D_DEPTHTYPE_OK(depthFmt)) {
        fb->depthBuf = t;
        fb->depthFmt = C3D_DEPTHTYPE_VAL(depthFmt);
        fb->depthMask = 0x3;
    }
    t->t.ownsColor = t->t.ownsDepth = true;
    return &t->t;
}

C3D_RenderTarget* C3D_RenderTargetCreate(int width, int height, GPU_COLORBUF colorFmt, C3D_DEPTHTYPE depthFmt) {
    C3D_RenderTarget* t = nullptr;
    onDrawThread([&] { t = createTarget(width, height, colorFmt, depthFmt); });
    return t;
}

static C3D_RenderTarget* createTargetFromTex(C3D_Tex* tex, GPU_TEXFACE face, int level, C3D_DEPTHTYPE depthFmt) {
    (void)face; (void)level;
    if (!tex || !tex->data) return nullptr;
    GLuint gl = 0;
    {
        std::lock_guard<std::mutex> g(g_texLock);
        auto it = g_texByData.find((uintptr_t)tex->data);
        if (it == g_texByData.end()) return nullptr;
        it->second.target = true;
        it->second.dirty = false;
        if (!it->second.gl) glGenTextures(1, &it->second.gl);
        gl = it->second.gl;
    }
    glBindTexture(GL_TEXTURE_2D, gl);
    G.boundTex[0] = G.boundTex[1] = G.boundTex[2] = 0xFFFFFFFF;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, tex->width, tex->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    Target* t = newTarget(tex->width, tex->height, false, gl, C3D_DEPTHTYPE_OK(depthFmt));
    t->texData = tex->data;
    t->logicalW = tex->width;
    t->logicalH = tex->height;
    C3D_FrameBuf* fb = &t->t.frameBuf;
    fb->width = tex->width;
    fb->height = tex->height;
    fb->colorBuf = tex->data;
    fb->colorFmt = GPU_RB_RGBA8;
    fb->colorMask = 0xF;
    if (C3D_DEPTHTYPE_OK(depthFmt)) {
        fb->depthBuf = t;
        fb->depthFmt = C3D_DEPTHTYPE_VAL(depthFmt);
        fb->depthMask = 0x3;
    }
    return &t->t;
}

C3D_RenderTarget* C3D_RenderTargetCreateFromTex(C3D_Tex* tex, GPU_TEXFACE face, int level, C3D_DEPTHTYPE depthFmt) {
    C3D_RenderTarget* t = nullptr;
    onDrawThread([&] { t = createTargetFromTex(tex, face, level, depthFmt); });
    return t;
}

static void deleteTarget(C3D_RenderTarget* target) {
    Target* t = (Target*)target;
    for (auto& s : g_outputs)
        for (auto& o : s)
            if (o == t) o = nullptr;
    if (S.drawOn == t) S.drawOn = nullptr;
    if (t->fbo) glDeleteFramebuffers(1, &t->fbo);
    if (t->depth) glDeleteRenderbuffers(1, &t->depth);
    if (t->screen && t->color) glDeleteTextures(1, &t->color);   // a texture target's colour belongs to the C3D_Tex
    g_targets.erase(std::remove(g_targets.begin(), g_targets.end(), t), g_targets.end());
    delete t;
}

void C3D_RenderTargetDelete(C3D_RenderTarget* target) {
    if (!target) return;
    if (g_frontTarget == (Target*)target) g_frontTarget = nullptr;
    onDrawThread([&] { deleteTarget(target); });
}

static void setOutput(C3D_RenderTarget* target, gfxScreen_t screen, gfx3dSide_t side, u32 transferFlags) {
    (void)transferFlags;
    const int s = screen == GFX_BOTTOM ? 1 : 0, d = side == GFX_RIGHT ? 1 : 0;
    if (g_outputs[s][d] && g_outputs[s][d] != (Target*)target) g_outputs[s][d]->t.linked = false;
    g_outputs[s][d] = (Target*)target;
    if (target) {
        target->linked = true;
        target->screen = screen;
        target->side = side;
        target->transferFlags = transferFlags;
    }
}

void C3D_RenderTargetSetOutput(C3D_RenderTarget* target, gfxScreen_t screen, gfx3dSide_t side, u32 transferFlags) {
    onDrawThread([&] { setOutput(target, screen, side, transferFlags); });
}

static void clearTarget(Target* t, C3D_ClearBits clearBits, u32 clearColor, u32 clearDepth) {
    bindTarget(t);
    GLbitfield bits = 0;
    if (clearBits & C3D_CLEAR_COLOR) {   // RGBA8: 0xRRGGBBAA
        glClearColor((clearColor >> 24) / 255.0f, ((clearColor >> 16) & 0xFF) / 255.0f, ((clearColor >> 8) & 0xFF) / 255.0f,
                     (clearColor & 0xFF) / 255.0f);
        glColorMask(1, 1, 1, 1);
        G.colorMask = 0xF;
        G.opsVer = 0;
        bits |= GL_COLOR_BUFFER_BIT;
    }
    if ((clearBits & C3D_CLEAR_DEPTH) && t->depth) {
        glClearDepthf((clearDepth & 0xFFFFFF) / 16777215.0f);
        glDepthMask(GL_TRUE);
        G.depthMask = 1;
        G.opsVer = 0;
        bits |= GL_DEPTH_BUFFER_BIT;
#if defined(__vita__)
        glClearStencil(0);
        bits |= GL_STENCIL_BUFFER_BIT;
#endif
    }
    if (bits) glClear(bits);
    if (S.drawOn && S.drawOn != t) bindTarget(S.drawOn);
}

void C3D_FrameBufClear(C3D_FrameBuf* fb, C3D_ClearBits clearBits, u32 clearColor, u32 clearDepth) {
    Target* t = targetOf(fb);
    if (!t) return;
    ClearCmd* c = record<ClearCmd>(kOpClear);
    c->target = t; c->bits = clearBits; c->color = clearColor; c->depth = clearDepth;
    submit();
}

C3D_FrameBuf* C3D_GetFrameBuf(void) { return g_frontTarget ? &g_frontTarget->t.frameBuf : nullptr; }
void C3D_SetFrameBuf(C3D_FrameBuf* fb) {
    Target* t = targetOf(fb);
    if (!t) return;
    g_frontTarget = t;
    record<TargetCmd>(kOpSetTarget)->target = t;
    submit();
}

static void frameBegin() {
#if W3D_DIRECT
    if (static bool asked = false; !asked) { asked = true; directStart(); }
    directFrame();
#endif
    {
        std::lock_guard<std::mutex> g(g_texLock);
        ++g_frameNo;
        buryAll(g_glTexToDelete, g_oldTex);
        if (const std::vector<GLuint> gone = ripe(g_oldTex); !gone.empty()) {
            glDeleteTextures((GLsizei)gone.size(), gone.data());
            for (GLuint id : gone)
                for (auto& b : G.boundTex)
                    if (b == id) b = 0xFFFFFFFF;
        }
    }
    std::lock_guard<std::mutex> g(g_bufLock);
    buryAll(g_glBufToDelete, g_oldBuf);
    if (const std::vector<GLuint> gone = ripe(g_oldBuf); !gone.empty()) {
        glDeleteBuffers((GLsizei)gone.size(), gone.data());
        forgetAttribPtrs();   // (the ids may come back for other buffers)
        g_arrayBuf = g_elemBuf = 0xFFFFFFFF;
    }
}

// Until the drawing thread has carried out the frame before (C3D_FrameBegin does it too; the game calls this ahead of its
// frame pacing, so that the wait counts as work of that frame).
void compatFinishFrame(void) {
    if (g_ring.passed(g_frameEndPos)) return;
    const u64 t0 = nowUs();
    g_ring.waitFor(g_frameEndPos);
    g_waitedMs += (nowUs() - t0) / 1000.0;
}

bool C3D_FrameBegin(u8 flags) {
    (void)flags;
    if (g_frontFrame) return true;
    compatFinishFrame();
    g_frontFrame = true;
    g_frontStartUs = nowUs();
    record<CommandHead>(kOpFrameBegin);
    submit();
    return true;
}

bool C3D_FrameDrawOn(C3D_RenderTarget* target) {
    if (!target) return false;
    g_frontTarget = (Target*)target;
    TargetCmd* c = record<TargetCmd>(kOpDrawOn);
    c->target = g_frontTarget;
    submit();
    return true;
}

void C3D_FrameSplit(u8 flags) { (void)flags; record<CommandHead>(kOpFlush); submit(); g_ring.wake(); }

void C3D_FrameEnd(u8 flags) {
    (void)flags;
    if (!g_frontFrame) return;
    g_procMs = (nowUs() - g_frontStartUs) / 1000.0f;
    FrameEndCmd* c = record<FrameEndCmd>(kOpFrameEnd);
    c->info = composeInfo();
    submit();
    g_frameEndPos = g_ring.written();
    g_ring.wake();
    if (compat::consoleShown()) g_ring.waitFor(g_frameEndPos);   // (its pixels are the game's: written by printf)
    compat::platformFrameEnded();
    g_frontFrame = false;
    g_frontTarget = nullptr;
}

// WoWVita: the drawing thread's own time and the game's wait for it, since the start (ms), as of the last finished frame
void compatDrawThread(int* on, double* busyMs, double* waitedMs) {
    std::lock_guard<std::mutex> g(g_seenLock);
    *on = threaded() ? g_serial.load() ? 2 : 1 : 0;
    *busyMs = g_busySeen;
    *waitedMs = g_waitedMs;
}
void compatDrawThreadSerial(int on) { g_serial = on != 0; }

void C3D_FrameEndHook(void (*hook)(void*), void* param) { (void)hook; (void)param; }

u32 C3D_CalcColorBufSize(u32 width, u32 height, GPU_COLORBUF fmt) { return width * height * (fmt == GPU_RB_RGBA8 ? 4 : fmt == GPU_RB_RGB8 ? 3 : 2); }
u32 C3D_CalcDepthBufSize(u32 width, u32 height, GPU_DEPTHBUF fmt) { return width * height * (fmt == GPU_RB_DEPTH16 ? 2 : fmt == GPU_RB_DEPTH24 ? 3 : 4); }

// ------------------------------------------------------------------ compat-only helpers
// Reads a render-target texture back into its C3D_Tex data in PICA layout (RGBA8, tiled, row 0 = top), for game
// code that inspects rendered pixels on the CPU (portrait calibration). Waits for the GPU: use rarely.
static void readback(C3D_Tex* tex) {
    Target* t = nullptr;
    for (Target* x : g_targets)
        if (x->texData == tex->data) t = x;
    if (!t) return;
    const int w = t->w, h = t->h;
    std::vector<u8> px((size_t)w * h * 4);
    glNeeded();
    glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    if (S.drawOn) bindTarget(S.drawOn);
    else glBindFramebuffer(GL_FRAMEBUFFER, compat::displayFramebuffer());
    u8* dst = (u8*)tex->data;
    const int tilesX = w / 8;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const u8* s = &px[((size_t)(h - 1 - y) * w + x) * 4];   // GL row 0 is the bottom
            u8* d = dst + ((size_t)((y >> 3) * tilesX + (x >> 3)) * 64 + morton8(x & 7, y & 7)) * 4;
            d[0] = s[3]; d[1] = s[2]; d[2] = s[1]; d[3] = s[0];
        }
}

void C3D_CompatReadback(C3D_Tex* tex) {
    if (tex && tex->data) onDrawThread([&] { readback(tex); });
}

// The shbin replacement (see pica2glsl.py)
DVLB_s* DVLB_ParseFile(u32* shbinData, u32 shbinSize) {
    if (shbinSize != 0xC0DE5A7Eu || !shbinData) return nullptr;
    return (DVLB_s*)shbinData;
}
void DVLB_Free(DVLB_s* dvlb) { (void)dvlb; }
Result shaderProgramInit(shaderProgram_s* sp) {
    if (!sp) return -1;
    memset(sp, 0, sizeof(*sp));
    return 0;
}
Result shaderProgramFree(shaderProgram_s* sp) {
    if (!sp) return -1;
    delete sp->vertexShader;
    sp->vertexShader = nullptr;
    return 0;
}
Result shaderProgramSetVsh(shaderProgram_s* sp, DVLE_s* dvle) {
    if (!sp || !dvle) return -1;
    if (!sp->vertexShader) sp->vertexShader = new shaderInstance_s();
    sp->vertexShader->dvle = dvle;
    onDrawThread([&] { g_dvleById[dvle->id] = dvle; });   // (the shader prewarm builds programs for it)
    return 0;
}
s8 shaderInstanceGetUniformLocation(shaderInstance_s* si, const char* name) {
    if (!si || !si->dvle || !name) return -1;
    for (int i = 0; i < si->dvle->numUniforms; ++i)
        if (!strcmp(si->dvle->uniforms[i].name, name)) return si->dvle->uniforms[i].index;
    return -1;
}

// Called after a static asset's CPU data is complete, before publishing it to draws.
void compatDeclareGeometry(const void* p, u32 bytes, u8 indexWidth) {
    if (!p || !bytes) return;
    const uintptr_t a = (uintptr_t)p;
    std::lock_guard<std::mutex> g(g_bufLock);
    auto al = allocOf(a);
    if (al == g_bufs.end() || !compat::fitsRange(al->first, al->second.size, a, bytes)) return;
    if (al->second.geometry.count(a)) return;
    if (compat::declareSpan(al->second.geometry, a, {bytes, indexWidth})) ++g_bufGen;
}

// A pooled terrain slot can be recycled without freeing the allocation.
// Retire its old views at the same deferred-free boundary as the slot.
void compatRetireGeometry(const void* p, u32 bytes) {
    if (!p || !bytes) return;
    const uintptr_t a = (uintptr_t)p;
    std::lock_guard<std::mutex> g(g_bufLock);
    auto al = allocOf(a);
    if (al == g_bufs.end() || !compat::fitsRange(al->first, al->second.size, a, bytes)) return;
    auto& views = al->second.views;
    auto it = views.lower_bound(a);
    while (it != views.end() && it->first - a < bytes) {
        invalidateView(it->first);
        if (it->second.gl) g_glBufToDelete.push_back(it->second.gl);
        it = views.erase(it);
    }
    auto& spans = al->second.geometry;
    auto sp = spans.lower_bound(a);
    while (sp != spans.end() && sp->first - a < bytes) sp = spans.erase(sp);
    ++g_bufGen;
}

Result GSPGPU_FlushDataCache(const void* adr, u32 size) {
    markDirtyRange(adr, size);
    return 0;
}
Result GSPGPU_InvalidateDataCache(const void* adr, u32 size) { (void)adr; (void)size; return 0; }

}  // extern "C"

// Shows the last composed frame again (the render targets keep their pixels), for platform code that holds the
// game inside a blocking call such as the on-screen keyboard (platform_vita.cpp). The caller presents it.
namespace compat {
void recompose() {
    const ComposeInfo info = composeInfo();
    onDrawThread([&] {
        compose(info);
        if (S.drawOn) bindTarget(S.drawOn);
    });
}
void runOnDrawThread(void (*fn)(void*), void* arg) {
    onDrawThread([&] { fn(arg); });
}
bool releaseLater(void* p) { return deadLater(p, false); }
void drawThreadCatchUp() {   // (any thread) what was freed and still waits for the drawing thread is given back now
    if (!threaded() || onIt()) return;
    g_ring.waitFor(g_ring.written());
    freeDead();
}
}  // namespace compat

// ctru_common.cpp: every linear / VRAM allocation and its end (any thread)
namespace compat {
void gpuMemAdded(void* p, size_t size) {
    std::lock_guard<std::mutex> g(g_bufLock);
    BufRec& r = g_bufs[(uintptr_t)p];
    r.size = (u32)size;
    for (auto& kv : r.views) {
        invalidateView(kv.first);
        if (kv.second.gl) g_glBufToDelete.push_back(kv.second.gl);
    }
    r.views.clear();
    r.geometry.clear();
    ++g_bufGen;
}
void gpuMemRemoved(void* p) {
    std::lock_guard<std::mutex> g(g_bufLock);
    auto it = g_bufs.find((uintptr_t)p);
    if (it == g_bufs.end()) return;
    for (auto& kv : it->second.views) {
        invalidateView(kv.first);
        if (kv.second.gl) g_glBufToDelete.push_back(kv.second.gl);
    }
    g_bufs.erase(it);
    ++g_bufGen;
}
}  // namespace compat

// ================================================================== the drawing thread: carrying a record out
namespace {
void takeState(const DrawCmd& c) {   // what changed since the draw before
    const u8* p = (const u8*)(&c + 1);
    auto take = [&](void* to, size_t n) { memcpy(to, p, n); p += n; };
    S.buf.bufCount = c.buffers;
    take(S.buf.buffers, c.buffers * sizeof(C3D_BufCfg));
    if (c.regCount) {
        take(&g_regs[c.regFirst], c.regCount * sizeof(C3D_FVec));
        g_regsFirst = std::min(g_regsFirst, (int)c.regFirst);
        g_regsEnd = std::max(g_regsEnd, c.regFirst + c.regCount);
        g_regsFirstD = std::min(g_regsFirstD, (int)c.regFirst);
        g_regsEndD = std::max(g_regsEndD, c.regFirst + c.regCount);
    }
    if (c.parts & kPartOps) { take((void*)(DrawOps*)&S, sizeof(DrawOps)); ++g_opsVer; }
    if (c.parts & kPartAttr) take(&S.attr, sizeof S.attr);
    if (c.parts & kPartEnv) { take(S.env, sizeof S.env); ++g_envVer; }
}
void drawNow(const DrawCmd& c) {
    takeState(c);
    if (c.checked) {
        ++g_checked;
        if (drawSum(S.buf.buffers, c.buffers, c.kind, c.first, c.indices, c.count) != c.checkSum) {
            if (g_checkBad++ < 40) logf("compat: late drawing: changed under a queued draw: %d x %p, vertices %p\n", c.count, c.indices, S.buf.buffers[0].ptr);
        }
    }
    const GPU_Primitive_t prim = (GPU_Primitive_t)((u32)c.primitive | (u32)c.pad << 8);
    if (c.kind) drawElementsNow(prim, c.count, c.kind == 2 ? C3D_UNSIGNED_SHORT : C3D_UNSIGNED_BYTE, c.indices);
    else drawArraysNow(prim, c.first, c.count);
}

// The same as a record written and carried out, without the record: what the game set goes straight to S.
void drawAtOnce(GPU_Primitive_t primitive, int kind, int count, int first, const void* indices) {
    const DrawOps &f = F;
    DrawOps &s = S;
    if (!sameWords(&f, &s, sizeof(DrawOps))) {
        constexpr size_t from = offsetof(DrawOps, alphaMode), to = offsetof(DrawOps, texData);
        if (memcmp((const u8*)&f + from, (const u8*)&s + from, to - from)) ++g_opsVer;
        memcpy((void*)&s, (const void*)&f, sizeof(DrawOps));
    }
    if (!sameWords(&F.attr, &S.attr, sizeof F.attr)) memcpy(&S.attr, &F.attr, sizeof F.attr);
    if (!sameWords(F.env, S.env, sizeof F.env)) { memcpy(S.env, F.env, sizeof F.env); ++g_envVer; }
    S.buf.bufCount = F.buf.bufCount;
    for (int i = 0; i < F.buf.bufCount; ++i) S.buf.buffers[i] = F.buf.buffers[i];
    constexpr int vs = GPU_VERTEX_SHADER;
    const int r0 = C3D_FVFirst[vs], r1 = std::min(C3D_FVEnd[vs], C3D_FVUNIF_COUNT);
    C3D_FVFirst[vs] = C3D_FVUNIF_COUNT;
    C3D_FVEnd[vs] = 0;
    if (r1 > r0) {
        memcpy(&g_regs[r0], &C3D_FVUnif[vs][r0], (size_t)(r1 - r0) * sizeof(C3D_FVec));
        g_regsFirst = std::min(g_regsFirst, r0);
        g_regsEnd = std::max(g_regsEnd, r1);
        g_regsFirstD = std::min(g_regsFirstD, r0);
        g_regsEndD = std::max(g_regsEndD, r1);
    }
    if (isOn(g_noPixels)) { glNeeded(); glViewport(0, 0, 1, 1); }
    if (kind) drawElementsNow(primitive, count, kind == 2 ? C3D_UNSIGNED_SHORT : C3D_UNSIGNED_BYTE, indices);
    else drawArraysNow(primitive, first, count);
}

void carryOut(const CommandHead* c) {
    switch (c->op) {
        case kOpDraw: {
            const bool cut = isOn(g_noPixels);
            if (cut) { glNeeded(); glViewport(0, 0, 1, 1); }   // (everything lands on one pixel; the scissor instead made a Vita's frame twice as long)
            drawNow(*(const DrawCmd*)c);       // (the next target bound sets its own viewport again)
            break;
        }
        case kOpDrawOn: {
            Target* t = ((const TargetCmd*)c)->target;
            S.drawOn = t;
            t->drawn = true;
            bindTarget(t);
            break;
        }
        case kOpSetTarget: S.drawOn = ((const TargetCmd*)c)->target; bindTarget(S.drawOn); break;
        case kOpClear: {
            const ClearCmd& k = *(const ClearCmd*)c;
            clearTarget(k.target, k.bits, k.color, k.depth);
            break;
        }
        case kOpWardrobeViewport: {
            const int* v = ((const ViewportCmd*)c)->v;
            wardrobeViewport(v[0], v[1], v[2], v[3], v[4], v[5]);
            break;
        }
        case kOpNoScissor: glNeeded(); glDisable(GL_SCISSOR_TEST); break;
        case kOpFrameBegin: frameBegin(); break;
        case kOpFrameEnd: {
            const u64 t0 = nowUs();
            compose(((const FrameEndCmd*)c)->info);
            if (const int step = g_replayStep) {   // two frames written down, then replayed (gxm_replay.hpp); the chip idle and every scene closed at each cut
                glFinish();
                bool more = true;
                if (step == 1) more = gxmreplay::start();
                else if (step == 2) gxmreplay::nextFrame();
                else {
                    const Target* big = nullptr;   // the game's picture: the largest target, four bytes a pixel
                    for (const Target* t : g_targets) if (t->screen && (!big || t->w * t->h > big->w * big->h)) big = t;
                    gxmreplay::finish(big ? (size_t)big->w * big->h * 4 : 0, &g_replay);
                    more = false;
                }
                if (step == 1 && !more) { g_replay = gxmreplay::Result(); g_replay.done = true; g_replay.problem = "no memory to write a frame down"; }
                g_replayStep = more ? step + 1 : 0;
            }
            if (g_timeGpu) {   // the scene went to the graphics chip when compose() left its target: until the chip is done with it all
                glFinish();
                g_gpuMs = (nowUs() - t0) / 1000.0f;
            }
            for (Target* t : g_targets) t->drawn = false;
            S.drawOn = nullptr;
            busyUntilNow();
            {
                std::lock_guard<std::mutex> g(g_seenLock);
                g_glSeen = g_gl;
                g_cleanSeen = g_cleanHits;
                g_busySeen = g_busyMs;
            }
            compat::platformPresent();
            g_runStartUs = nowUs();   // (the wait for the screen is not work)
            S.drawMs = (g_runStartUs - t0) / 1000.0f;
            break;
        }
        case kOpFlush: glNeeded(); glFlush(); break;
        case kOpEager: eagerUploads(((const EagerCmd*)c)->budgetMs); break;
        case kOpPrewarm: {
            const int left = prewarmShaders(((const EagerCmd*)c)->budgetMs);
            g_prewarmBuiltSeen.store(g_prewarmBuilt, std::memory_order_relaxed);
            g_prewarmLeft.store(left, std::memory_order_release);
            break;
        }
        case kOpCall: { const CallCmd& k = *(const CallCmd*)c; glNeeded(); k.fn(k.arg); break; }
        default: break;
    }
}
}  // namespace
