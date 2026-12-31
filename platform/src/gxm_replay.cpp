// gxm_replay.cpp - see gxm_replay.hpp. Every argument is one machine word here (pointers, enums, counts: the calls pass them alike);
// only the viewport has floats.
#include "gxm_replay.hpp"
#include "gxm_direct.hpp"

#if defined(__vita__) || defined(W3D_GXM_TEST) || defined(W3D_GXM_MOCK)
#include <cstdlib>
#include <cstring>
#include <initializer_list>

typedef uintptr_t Word;

#if defined(__vita__)
#include <psp2/kernel/processmgr.h>
static uint64_t us() { return sceKernelGetProcessTimeWide(); }
#else
uint64_t gxmTestUs();
static uint64_t us() { return gxmTestUs(); }
#endif

extern "C" {
Word sceGxmFinish(Word ctx);
Word sceGxmVertexProgramGetProgram(Word vp);
Word sceGxmFragmentProgramGetProgram(Word fp);
Word sceGxmProgramGetDefaultUniformBufferSize(Word program);
Word sceGxmColorSurfaceGetData(Word surface);
}

namespace {
enum Op : uint16_t {
    kBegin, kEnd, kDraw, kDrawPre,                                        // not state
    kReserveV, kReserveF, kUniV, kUniF, kUniBufV, kUniBufF,               // where the shaders' numbers are
    kVProg, kFProg, kStream, kTexV, kTexF, kViewport, kClip, kCull,
    kDepthF, kDepthB, kWriteF, kWriteB, kBiasF, kBiasB, kPolyF, kPolyB, kStenF, kStenB, kRefF, kRefB, kFragF, kFragB,
    kOps
};
constexpr int kSlots = kOps * 16;      // state is kept per call and index (stream, texture unit, buffer)
constexpr size_t kCap = 512 * 1024;    // words

struct Rec { uint16_t op, n; };        // followed by n words

bool g_on = false;
Word g_ctx = 0;
Word* g_buf = nullptr;
size_t g_used = 0, g_second = 0;
bool g_full = false;
Word g_vprog = 0, g_fprog = 0;

void put(Op op, const Word* a, int n, const void* copy = nullptr, int copyWords = 0) {
    const size_t need = 1 + (size_t)n + (size_t)copyWords;
    if (g_used + need > kCap) { g_full = true; return; }
    Word* w = g_buf + g_used;
    Rec r{(uint16_t)op, (uint16_t)(n + copyWords)};
    w[0] = 0;
    memcpy(w, &r, sizeof r);
    for (int i = 0; i < n; ++i) w[1 + i] = a[i];
    if (copyWords) memcpy(w + 1 + n, copy, (size_t)copyWords * sizeof(Word));
    g_used += need;
}
void put(Op op, std::initializer_list<Word> a) { put(op, a.begin(), (int)a.size()); }

// The structures behind pointers are copied: the GL library changes them from scene to scene.
using gxmreplay::kTexBytes;
using gxmreplay::kColorBytes;
using gxmreplay::kDepthBytes;
constexpr int words(int bytes) { return (bytes + (int)sizeof(Word) - 1) / (int)sizeof(Word); }
constexpr int kTexW = words(kTexBytes), kColorW = words(kColorBytes), kDepthW = words(kDepthBytes);

inline Rec recOf(const Word* w) { Rec r; memcpy(&r, w, sizeof r); return r; }
inline bool isState(int op) { return op >= kUniV; }
inline bool indexed(int op) { return op == kUniBufV || op == kUniBufF || op == kStream || op == kTexV || op == kTexF; }
inline int slotOf(int op, const Word* a) { return op * 16 + (indexed(op) ? (int)(a[0] & 15) : 0); }
}  // namespace

#define NAME(f) __wrap_sceGxm##f
#define REAL(f) __real_sceGxm##f
#define NOTE(op, ...) do { if (__builtin_expect(g_on, 0)) put(op, {__VA_ARGS__}); } while (0)
// what the chip has been told, for the draws that go to it without the GL library (gxm_direct.hpp)
#if W3D_DIRECT
#define LIVE(...) do { gxmdirect::Live& l = gxmdirect::live; __VA_ARGS__; } while (0)
#else
#define LIVE(...) do {} while (0)
#endif
#define CALL1(f, op) extern "C" Word REAL(f)(Word, Word); \
    extern "C" Word NAME(f)(Word c, Word a) { NOTE(op, a); return REAL(f)(c, a); }
#define CALL2(f, op) extern "C" Word REAL(f)(Word, Word, Word); \
    extern "C" Word NAME(f)(Word c, Word a, Word b) { NOTE(op, a, b); return REAL(f)(c, a, b); }

CALL1(SetCullMode, kCull)
CALL1(SetFrontDepthFunc, kDepthF)
CALL1(SetBackDepthFunc, kDepthB)
CALL1(SetFrontDepthWriteEnable, kWriteF)
CALL1(SetBackDepthWriteEnable, kWriteB)
CALL2(SetFrontDepthBias, kBiasF)
CALL2(SetBackDepthBias, kBiasB)
CALL1(SetFrontPolygonMode, kPolyF)
CALL1(SetBackPolygonMode, kPolyB)
CALL1(SetFrontStencilRef, kRefF)
CALL1(SetBackStencilRef, kRefB)
CALL1(SetFrontFragmentProgramEnable, kFragF)
CALL1(SetBackFragmentProgramEnable, kFragB)
CALL2(SetVertexUniformBuffer, kUniBufV)
CALL2(SetFragmentUniformBuffer, kUniBufF)
CALL1(DrawPrecomputed, kDrawPre)

extern "C" {
Word REAL(SetVertexDefaultUniformBuffer)(Word, Word);
Word NAME(SetVertexDefaultUniformBuffer)(Word c, Word a) { NOTE(kUniV, a); LIVE(l.uniV = a); return REAL(SetVertexDefaultUniformBuffer)(c, a); }
Word REAL(SetFragmentDefaultUniformBuffer)(Word, Word);
Word NAME(SetFragmentDefaultUniformBuffer)(Word c, Word a) { NOTE(kUniF, a); LIVE(l.uniF = a); return REAL(SetFragmentDefaultUniformBuffer)(c, a); }
Word REAL(SetVertexStream)(Word, Word, Word);
Word NAME(SetVertexStream)(Word c, Word i, Word a) { NOTE(kStream, i, a); LIVE(l.stream[i & 15] = a; l.streams |= 1u << (i & 15)); return REAL(SetVertexStream)(c, i, a); }
Word REAL(SetVertexProgram)(Word, Word);
Word NAME(SetVertexProgram)(Word c, Word p) { if (__builtin_expect(g_on, 0)) { g_vprog = p; put(kVProg, {p}); } LIVE(l.vprog = p); return REAL(SetVertexProgram)(c, p); }
Word REAL(SetFragmentProgram)(Word, Word);
Word NAME(SetFragmentProgram)(Word c, Word p) { if (__builtin_expect(g_on, 0)) { g_fprog = p; put(kFProg, {p}); } LIVE(l.fprog = p); return REAL(SetFragmentProgram)(c, p); }
Word REAL(SetVertexTexture)(Word, Word, Word);
Word NAME(SetVertexTexture)(Word c, Word i, Word t) { if (__builtin_expect(g_on, 0)) put(kTexV, &i, 1, (const void*)t, kTexW); return REAL(SetVertexTexture)(c, i, t); }
Word REAL(SetFragmentTexture)(Word, Word, Word);
Word NAME(SetFragmentTexture)(Word c, Word i, Word t) { if (__builtin_expect(g_on, 0)) put(kTexF, &i, 1, (const void*)t, kTexW); LIVE(l.tex[i & 15] = t; l.texs |= 1u << (i & 15)); return REAL(SetFragmentTexture)(c, i, t); }
Word REAL(SetRegionClip)(Word, Word, Word, Word, Word, Word);
Word NAME(SetRegionClip)(Word c, Word m, Word x0, Word y0, Word x1, Word y1) { NOTE(kClip, m, x0, y0, x1, y1); return REAL(SetRegionClip)(c, m, x0, y0, x1, y1); }
Word REAL(SetFrontStencilFunc)(Word, Word, Word, Word, Word, Word, Word);
Word NAME(SetFrontStencilFunc)(Word c, Word f, Word a, Word b, Word d, Word m, Word w) { NOTE(kStenF, f, a, b, d, m, w); return REAL(SetFrontStencilFunc)(c, f, a, b, d, m, w); }
Word REAL(SetBackStencilFunc)(Word, Word, Word, Word, Word, Word, Word);
Word NAME(SetBackStencilFunc)(Word c, Word f, Word a, Word b, Word d, Word m, Word w) { NOTE(kStenB, f, a, b, d, m, w); return REAL(SetBackStencilFunc)(c, f, a, b, d, m, w); }
Word REAL(SetViewport)(Word, float, float, float, float, float, float);
Word NAME(SetViewport)(Word c, float a, float b, float d, float e, float f, float g) {
    if (__builtin_expect(g_on, 0)) { const float v[6] = {a, b, d, e, f, g}; put(kViewport, nullptr, 0, v, words(sizeof v)); }
    return REAL(SetViewport)(c, a, b, d, e, f, g);
}
Word REAL(Draw)(Word, Word, Word, Word, Word);
Word NAME(Draw)(Word c, Word prim, Word type, Word idx, Word n) {
    NOTE(kDraw, prim, type, idx, n);
    LIVE(l.prim = prim; l.fmt = type; l.idx = idx; l.count = n; l.drawStreams = l.streams; l.drawTexs = l.texs; l.streams = l.texs = 0);
    return REAL(Draw)(c, prim, type, idx, n); }
Word REAL(ReserveVertexDefaultUniformBuffer)(Word, Word*);
Word NAME(ReserveVertexDefaultUniformBuffer)(Word c, Word* p) { const Word r = REAL(ReserveVertexDefaultUniformBuffer)(c, p); NOTE(kReserveV, *p, g_vprog, 0); LIVE(l.uniV = *p); return r; }
Word REAL(ReserveFragmentDefaultUniformBuffer)(Word, Word*);
Word NAME(ReserveFragmentDefaultUniformBuffer)(Word c, Word* p) { const Word r = REAL(ReserveFragmentDefaultUniformBuffer)(c, p); NOTE(kReserveF, *p, g_fprog, 0); LIVE(l.uniF = *p); return r; }
Word REAL(BeginScene)(Word, Word, Word, Word, Word, Word, Word, Word);
Word NAME(BeginScene)(Word c, Word flags, Word rt, Word region, Word vs, Word fs, Word color, Word depth) {
    if (__builtin_expect(g_on, 0)) {
        g_ctx = c;
        Word a[7 + kColorW + kDepthW] = {flags, rt, region, vs, fs, color, depth};
        if (color) memcpy(a + 7, (const void*)color, kColorBytes);
        if (depth) memcpy(a + 7 + kColorW, (const void*)depth, kDepthBytes);
        put(kBegin, a, 7 + kColorW + kDepthW);
    }
    LIVE(l.newScene(); l.ctx = c; l.scene = true);
    return REAL(BeginScene)(c, flags, rt, region, vs, fs, color, depth);
}
Word REAL(EndScene)(Word, Word, Word);
Word NAME(EndScene)(Word c, Word a, Word b) { NOTE(kEnd, 0); LIVE(l.scene = false); return REAL(EndScene)(c, a, b); }
}

namespace {
struct Blob { Word size; };   // (a reserved buffer's numbers: size in bytes, then the bytes)

void make(Word c, int op, Word* a) {
    switch (op) {
        case kBegin: REAL(BeginScene)(c, a[0], a[1], a[2], a[3], a[4], a[5] ? (Word)(a + 7) : 0, a[6] ? (Word)(a + 7 + kColorW) : 0); break;
        case kEnd: REAL(EndScene)(c, 0, 0); break;
        case kDraw: REAL(Draw)(c, a[0], a[1], a[2], a[3]); break;
        case kDrawPre: REAL(DrawPrecomputed)(c, a[0]); break;
        case kReserveV: case kReserveF: {
            Word p = 0;
            if (op == kReserveV) REAL(ReserveVertexDefaultUniformBuffer)(c, &p); else REAL(ReserveFragmentDefaultUniformBuffer)(c, &p);
            const Blob* b = (const Blob*)a[2];
            if (p && b) memcpy((void*)p, b + 1, b->size);
            break;
        }
        case kUniV: REAL(SetVertexDefaultUniformBuffer)(c, a[0]); break;
        case kUniF: REAL(SetFragmentDefaultUniformBuffer)(c, a[0]); break;
        case kUniBufV: REAL(SetVertexUniformBuffer)(c, a[0], a[1]); break;
        case kUniBufF: REAL(SetFragmentUniformBuffer)(c, a[0], a[1]); break;
        case kVProg: REAL(SetVertexProgram)(c, a[0]); break;
        case kFProg: REAL(SetFragmentProgram)(c, a[0]); break;
        case kStream: REAL(SetVertexStream)(c, a[0], a[1]); break;
        case kTexV: REAL(SetVertexTexture)(c, a[0], (Word)(a + 1)); break;
        case kTexF: REAL(SetFragmentTexture)(c, a[0], (Word)(a + 1)); break;
        case kViewport: { float v[6]; memcpy(v, a, sizeof v); REAL(SetViewport)(c, v[0], v[1], v[2], v[3], v[4], v[5]); break; }
        case kClip: REAL(SetRegionClip)(c, a[0], a[1], a[2], a[3], a[4]); break;
        case kCull: REAL(SetCullMode)(c, a[0]); break;
        case kDepthF: REAL(SetFrontDepthFunc)(c, a[0]); break;
        case kDepthB: REAL(SetBackDepthFunc)(c, a[0]); break;
        case kWriteF: REAL(SetFrontDepthWriteEnable)(c, a[0]); break;
        case kWriteB: REAL(SetBackDepthWriteEnable)(c, a[0]); break;
        case kBiasF: REAL(SetFrontDepthBias)(c, a[0], a[1]); break;
        case kBiasB: REAL(SetBackDepthBias)(c, a[0], a[1]); break;
        case kPolyF: REAL(SetFrontPolygonMode)(c, a[0]); break;
        case kPolyB: REAL(SetBackPolygonMode)(c, a[0]); break;
        case kStenF: REAL(SetFrontStencilFunc)(c, a[0], a[1], a[2], a[3], a[4], a[5]); break;
        case kStenB: REAL(SetBackStencilFunc)(c, a[0], a[1], a[2], a[3], a[4], a[5]); break;
        case kRefF: REAL(SetFrontStencilRef)(c, a[0]); break;
        case kRefB: REAL(SetBackStencilRef)(c, a[0]); break;
        case kFragF: REAL(SetFrontFragmentProgramEnable)(c, a[0]); break;
        case kFragB: REAL(SetBackFragmentProgramEnable)(c, a[0]); break;
        default: break;
    }
}

void play(Word* const* list, int n) {
    for (int i = 0; i < n; ++i) make(g_ctx, recOf(list[i]).op, list[i] + 1);
}

uint64_t pictureSum(const void* p, size_t bytes) {
    const uint32_t* q = (const uint32_t*)p;
    uint64_t h = 1469598103934665603ull;
    for (size_t i = 0; i < bytes / 4; ++i) h = (h ^ q[i]) * 1099511628211ull;
    return h;
}

void measure(Word* const* list, int n, float* issueMs, float* frameMs) {
    constexpr int kTimes = 60;
    // the processor's part: with the chip idle at the start, so that nothing waits for room
    uint64_t issue = 0;
    for (int i = 0; i < 10; ++i) {
        sceGxmFinish(g_ctx);
        const uint64_t t = us();
        play(list, n);
        issue += us() - t;
    }
    sceGxmFinish(g_ctx);
    const uint64_t t0 = us();
    for (int i = 0; i < kTimes; ++i) play(list, n);
    sceGxmFinish(g_ctx);
    *issueMs = issue / 10000.0f;
    *frameMs = (us() - t0) / (1000.0f * kTimes);
}
}  // namespace

namespace gxmreplay {
bool start() {
    if (g_on) return true;
    g_buf = (Word*)malloc(kCap * sizeof(Word));
    if (!g_buf) return false;
    g_used = g_second = 0;
    g_full = false;
    g_ctx = g_vprog = g_fprog = 0;
    g_on = true;
    return true;
}

void nextFrame() { g_second = g_used; }

void finish(size_t pictureBytes, Result* out) {
    g_on = false;
    *out = Result();
    out->done = true;
    if (!g_buf) { out->problem = "no memory to write a frame down"; return; }
    // what the second frame found set, from the first
    int count = 0, begins = 0, ends = 0;
    Word** before = (Word**)calloc(kSlots, sizeof(Word*));
    for (size_t at = 0; at < g_used; at += 1 + (size_t)recOf(g_buf + at).n) ++count;
    Word** all = (Word**)malloc(((size_t)count + kSlots + 1) * sizeof(Word*));
    Word** need = (Word**)malloc(((size_t)count + kSlots + 1) * sizeof(Word*));
    int nAll = 0, nNeed = 0, blobs = 0;
    if (!before || !all || !need) out->problem = "no memory for the replay";
    else if (g_full) out->problem = "the frame has more calls than fit";
    else {
        for (size_t at = 0; at < g_second; at += 1 + (size_t)recOf(g_buf + at).n) {
            const int op = recOf(g_buf + at).op;
            if (isState(op)) before[slotOf(op, g_buf + at + 1)] = g_buf + at;
        }
        bool open = false;
        int best = -1, inScene = 0;
        Word* picture = nullptr;      // the scene with the most draws: the game's picture
        Word* scene = nullptr;
        for (size_t at = g_second; at < g_used; at += 1 + (size_t)recOf(g_buf + at).n) {
            Word* w = g_buf + at;
            const int op = recOf(w).op;
            if (op == kReserveV || op == kReserveF) {   // its numbers, before a replay writes over them
                const Word prog = w[2] ? (op == kReserveV ? sceGxmVertexProgramGetProgram(w[2]) : sceGxmFragmentProgramGetProgram(w[2])) : 0;
                const Word size = prog ? sceGxmProgramGetDefaultUniformBufferSize(prog) : 0;
                if (size && w[1]) {
                    Blob* b = (Blob*)malloc(sizeof(Blob) + size);
                    if (!b) { out->problem = "no memory for the replay"; break; }
                    b->size = size;
                    memcpy(b + 1, (const void*)w[1], size);
                    w[3] = (Word)b;
                    ++blobs;
                }
            }
            if (!open && isState(op)) { before[slotOf(op, w + 1)] = w; continue; }   // (set between the frames: with the rest from before)
            if (op == kBegin) { ++begins; scene = w; inScene = 0; }
            if (op == kEnd) { ++ends; if (inScene > best) { best = inScene; picture = scene; } }
            if (op == kDraw || op == kDrawPre) { ++out->draws; ++inScene; }
            all[nAll++] = w;
            if (op == kBegin && !open) {   // the state from before goes in as soon as there is a scene to set it in
                open = true;
                for (int s = 0; s < kSlots; ++s) if (before[s]) all[nAll++] = before[s];
            }
        }
        if (!out->problem && (!begins || begins != ends || !picture)) out->problem = "the frame's scenes were not whole";
        if (!out->problem) {
            // the calls that change something: a value that is already set is not set again
            memset(before, 0, kSlots * sizeof(Word*));
            for (int i = 0; i < nAll; ++i) {
                Word* w = all[i];
                const Rec r = recOf(w);
                if (r.op == kVProg || r.op == kFProg) {   // (a new program wants its buffers said again)
                    const int d = r.op == kVProg ? kUniV : kUniF, b = r.op == kVProg ? kUniBufV : kUniBufF;
                    if (Word* p = before[slotOf(r.op, w + 1)]; !p || p[1] != w[1]) { before[d * 16] = nullptr; for (int k = 0; k < 16; ++k) before[b * 16 + k] = nullptr; }
                }
                if (r.op == kReserveV) before[kUniV * 16] = nullptr;
                if (r.op == kReserveF) before[kUniF * 16] = nullptr;
                if (isState(r.op)) {
                    Word*& p = before[slotOf(r.op, w + 1)];
                    if (p && !memcmp(p + 1, w + 1, r.n * sizeof(Word))) continue;
                    p = w;
                }
                need[nNeed++] = w;
            }
            out->calls = nAll;
            out->callsNeeded = nNeed;
            sceGxmFinish(g_ctx);
            void* pixels = pictureBytes && picture[6] ? (void*)sceGxmColorSurfaceGetData((Word)(picture + 1 + 7)) : nullptr;
            const uint64_t was = pixels ? pictureSum(pixels, pictureBytes) : 0;
            for (int pass = 0; pass < 2; ++pass) {   // wiped, drawn again: the same picture? (both lists)
                if (pixels) memset(pixels, 0, pictureBytes);
                const uint64_t t = us();
                if (pass) play(need, nNeed); else play(all, nAll);
                sceGxmFinish(g_ctx);
                if (pass) out->aloneMs = (us() - t) / 1000.0f;
                if (pixels) out->same = (pass == 0 || out->same == 1) && pictureSum(pixels, pictureBytes) == was ? 1 : 0;
            }
            measure(all, nAll, &out->issueMs, &out->frameMs);
            measure(need, nNeed, &out->neededIssueMs, &out->neededFrameMs);
            play(all, nAll);   // (what the GL library believes is set is set again)
            LIVE(l.newScene());
            sceGxmFinish(g_ctx);
        }
        for (size_t at = g_second; blobs && at < g_used; at += 1 + (size_t)recOf(g_buf + at).n) {
            const int op = recOf(g_buf + at).op;
            if (op == kReserveV || op == kReserveF) free((void*)g_buf[at + 3]);
        }
    }
    free(before);
    free(all);
    free(need);
    free(g_buf);
    g_buf = nullptr;
}
}  // namespace gxmreplay

#else   // the PC build draws with OpenGL
namespace gxmreplay {
bool start() { return true; }
void nextFrame() {}
void finish(size_t, Result* out) { *out = Result(); out->done = true; out->problem = "only on the Vita"; }
}
#endif
