// gxm_replay.cpp against a pretend graphics chip: what each draw of a replayed frame finds set is what the frame itself had, with all
// calls and with only those that change something, also for state set in the frame before and structures changed since.
#include <cassert>
#include <cstdio>
#include <cstring>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "gxm_replay.hpp"
typedef uintptr_t W;

static uint64_t g_t = 0;
uint64_t gxmTestUs() { return g_t += 7; }

static std::map<std::string, std::vector<W>> st;      // the chip's state
static std::vector<std::string> drawn;                 // each draw with everything it reads
static bool scene = false;
static W uni[2][64][8];                                // reserved buffers, reused like a ring
static int uniAt[2];
static std::vector<uint32_t> pixels(4096);

static void set(const std::string& k, std::vector<W> v) { st[k] = v; }
static void draw(std::vector<W> a) {
    assert(scene);
    std::string s;
    for (auto& [k, v] : st) { s += k; for (W x : v) { s += ' '; s += std::to_string(x); } s += ';'; }
    if (st.count("rv")) { const W* p = (const W*)st["rv"][0]; for (int i = 0; i < 8; ++i) s += std::to_string(p[i]) + ","; }
    s = s.substr(0, s.size());
    for (W x : a) s += " " + std::to_string(x);
    // (where a reserved buffer lies differs from replay to replay; its numbers may not)
    const size_t r = s.find("rv "); if (r != std::string::npos) s.erase(r, s.find(';', r) - r);
    drawn.push_back(s);
    pixels[drawn.size() % pixels.size()] ^= (uint32_t)std::hash<std::string>()(s);
}
#define R1(f) extern "C" W __real_sceGxm##f(W, W a) { set(#f, {a}); return 0; } extern "C" W __wrap_sceGxm##f(W, W);
#define R2(f) extern "C" W __real_sceGxm##f(W, W a, W b) { set(#f, {a, b}); return 0; } extern "C" W __wrap_sceGxm##f(W, W, W);
#define I2(f) extern "C" W __real_sceGxm##f(W, W a, W b) { set(#f + std::to_string(a), {b}); return 0; } extern "C" W __wrap_sceGxm##f(W, W, W);
#define T2(f) extern "C" W __real_sceGxm##f(W, W a, W b) { const uint32_t* q = (const uint32_t*)b; set(#f + std::to_string(a), {q[0], q[1], q[2], q[3]}); return 0; } extern "C" W __wrap_sceGxm##f(W, W, W);
R1(SetCullMode) R1(SetFrontDepthFunc) R1(SetBackDepthFunc) R1(SetFrontDepthWriteEnable) R1(SetBackDepthWriteEnable) R2(SetFrontDepthBias) R2(SetBackDepthBias)
R1(SetFrontPolygonMode) R1(SetBackPolygonMode) R1(SetFrontStencilRef) R1(SetBackStencilRef) R1(SetFrontFragmentProgramEnable) R1(SetBackFragmentProgramEnable)
R1(SetFragmentDefaultUniformBuffer) R1(SetVertexProgram) R1(SetFragmentProgram) I2(SetVertexUniformBuffer) I2(SetFragmentUniformBuffer) I2(SetVertexStream)
T2(SetVertexTexture) T2(SetFragmentTexture)
extern "C" {
W __real_sceGxmSetVertexDefaultUniformBuffer(W, W a) { st.erase("rv"); set("uv", {a}); return 0; }
W __wrap_sceGxmSetVertexDefaultUniformBuffer(W, W);
W __real_sceGxmSetRegionClip(W, W a, W b, W c, W d, W e) { set("clip", {a, b, c, d, e}); return 0; }
W __wrap_sceGxmSetRegionClip(W, W, W, W, W, W);
W __real_sceGxmSetFrontStencilFunc(W, W a, W b, W c, W d, W e, W f) { set("sf", {a, b, c, d, e, f}); return 0; }
W __wrap_sceGxmSetFrontStencilFunc(W, W, W, W, W, W, W);
W __real_sceGxmSetBackStencilFunc(W, W a, W b, W c, W d, W e, W f) { set("sb", {a, b, c, d, e, f}); return 0; }
W __real_sceGxmSetViewport(W, float a, float b, float c, float d, float e, float f) { set("vp", {(W)a, (W)b, (W)c, (W)d, (W)e, (W)f}); return 0; }
W __wrap_sceGxmSetViewport(W, float, float, float, float, float, float);
W __real_sceGxmDraw(W, W a, W b, W c, W d) { draw({a, b, c, d}); return 0; }
W __wrap_sceGxmDraw(W, W, W, W, W);
W __real_sceGxmDrawPrecomputed(W, W a) { draw({a}); return 0; }
W __wrap_sceGxmDrawPrecomputed(W, W);
W __real_sceGxmReserveVertexDefaultUniformBuffer(W, W* p) { *p = (W)uni[0][uniAt[0]++ % 64]; st.erase("uv"); set("rv", {*p}); return 0; }
W __wrap_sceGxmReserveVertexDefaultUniformBuffer(W, W*);
W __real_sceGxmReserveFragmentDefaultUniformBuffer(W, W* p) { *p = (W)uni[1][uniAt[1]++ % 64]; return 0; }
W __real_sceGxmBeginScene(W, W, W rt, W, W, W, W color, W depth) {
    assert(!scene); scene = true;
    set("rt", {rt, (W)((const uint32_t*)color)[11], depth ? (W)((const uint32_t*)depth)[4] : 0});
    return 0;
}
W __wrap_sceGxmBeginScene(W, W, W, W, W, W, W, W);
W __real_sceGxmEndScene(W, W, W) { assert(scene); scene = false; return 0; }
W __wrap_sceGxmEndScene(W, W, W);
W sceGxmFinish(W) { assert(!scene); return 0; }
W sceGxmVertexProgramGetProgram(W p) { return p; }
W sceGxmFragmentProgramGetProgram(W p) { return p; }
W sceGxmProgramGetDefaultUniformBufferSize(W) { return 8 * sizeof(W); }
W sceGxmColorSurfaceGetData(W s) { assert(((const uint32_t*)s)[11] == 77); return (W)pixels.data(); }
}

static std::mt19937 rng(3);
static void frame(int draws, bool first) {
    uint32_t color[12] = {}, depth[5] = {}, tex[4] = {};
    for (int s = 0; s < 2; ++s) {
        color[11] = s ? 77 : 5; depth[4] = rng() % 9;
        if (first || rng() % 2) __wrap_sceGxmSetCullMode(1, rng() % 3);
        __wrap_sceGxmBeginScene(1, 0, 10 + s, 0, 0, 0, (W)color, (W)depth);
        memset(color, 0xEE, sizeof color); memset(depth, 0xEE, sizeof depth);
        if (first) { __wrap_sceGxmSetViewport(1, 1, 2, 3, 4, 5, 6); __wrap_sceGxmSetFrontDepthBias(1, 3, 4); __wrap_sceGxmSetRegionClip(1, 1, 2, 3, 4, 5); }
        __wrap_sceGxmSetVertexProgram(1, 99);
        W p = 0;
        __wrap_sceGxmReserveVertexDefaultUniformBuffer(1, &p);
        for (int i = 0; i < 8; ++i) ((W*)p)[i] = rng() % 100;
        __wrap_sceGxmDrawPrecomputed(1, 5);
        for (int d = 0; d < (s ? draws : 5); ++d) {
            if (rng() % 2) __wrap_sceGxmSetVertexProgram(1, 100 + rng() % 3);
            __wrap_sceGxmSetVertexDefaultUniformBuffer(1, 1000 + rng() % 50);
            if (rng() % 3 == 0) __wrap_sceGxmSetFragmentProgram(1, rng() % 4);
            for (uint32_t& t : tex) t = rng() % 2;
            if (rng() % 2) __wrap_sceGxmSetFragmentTexture(1, rng() % 3, (W)tex);
            __wrap_sceGxmSetVertexStream(1, rng() % 4, rng() % 5);
            __wrap_sceGxmSetFrontPolygonMode(1, 0);
            __wrap_sceGxmSetFrontStencilFunc(1, 1, 2, 3, rng() % 2, 5, 6);
            __wrap_sceGxmDraw(1, 0, 1, rng() % 100, 3);
        }
        __wrap_sceGxmEndScene(1, 0, 0);
    }
}

int main() {
    for (int run = 0; run < 40; ++run) {
        st.clear();
        frame(20, true);   // (before the recording: what is never set again stays set)
        assert(gxmreplay::start());
        frame(30, true);
        gxmreplay::nextFrame();
        std::fill(pixels.begin(), pixels.end(), 0);
        drawn.clear();
        frame(200, false);
        const std::vector<std::string> want = drawn;
        const auto end = st;
        drawn.clear();
        gxmreplay::Result r;
        gxmreplay::finish(0, &r);
        assert(r.done && !r.problem && r.draws == (int)want.size() && r.callsNeeded < r.calls && r.frameMs > 0);
        const size_t n = want.size();
        assert(drawn.size() % n == 0 && drawn.size() / n > 100);
        for (size_t i = 0; i < drawn.size(); ++i) assert(drawn[i] == want[i % n]);
        auto a = end, b = st;
        assert(a.size() == b.size());
    }
    // no whole scene, too much: said, not measured
    gxmreplay::Result r;
    assert(gxmreplay::start());
    gxmreplay::nextFrame();
    gxmreplay::finish(0, &r);
    assert(r.problem);
    assert(gxmreplay::start());
    gxmreplay::nextFrame();
    frame(200000, false);
    gxmreplay::finish(0, &r);
    assert(r.problem);
    puts("gxm replay: ok");
}
