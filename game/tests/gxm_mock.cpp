// gxm_mock.cpp - a PC stand-in for vitaGL and the Vita's graphics chip, to test the draws that skip vitaGL (platform/src/c3d_direct.hpp).
// The library half keeps vitaGL's habits: the framebuffer bound and the scene opened only at the next draw or clear, blending baked into
// the fragment program, shader numbers sent only after a change it knows of, buffers written in place or freed at once when it has not
// drawn from them lately. The chip half draws only from what the sceGxm calls told it, with OpenGL. So a call left out, a stale
// address or a buffer freed too early gives another picture, or a line "gxm mock: ...". The build: cmake -DW3D_PC=1 -DW3D_GXM_MOCK=1.
#include "../../platform/src/gxm_direct.hpp"
#include <GLES3/gl3.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <tuple>
#include <vector>

typedef uintptr_t W;
namespace compat { GLuint displayFramebuffer(); }
extern "C" bool compatDirect(int on, uint32_t* direct, uint32_t* kinds, uint32_t* refused);
uint64_t gxmTestUs() { static uint64_t t = 0; return t += 7; }

extern "C" {
W __wrap_sceGxmDraw(W, W, W, W, W); W __wrap_sceGxmBeginScene(W, W, W, W, W, W, W, W); W __wrap_sceGxmEndScene(W, W, W);
W __wrap_sceGxmSetVertexProgram(W, W); W __wrap_sceGxmSetFragmentProgram(W, W); W __wrap_sceGxmSetVertexStream(W, W, W); W __wrap_sceGxmSetFragmentTexture(W, W, W);
W __wrap_sceGxmSetVertexDefaultUniformBuffer(W, W); W __wrap_sceGxmSetFragmentDefaultUniformBuffer(W, W);
}

namespace {
constexpr W kCtx = 0x1234;
int g_frame = 1, g_errors = 0;
void bad(const char* what) { if (++g_errors <= 20 || g_errors % 1000 == 0) fprintf(stderr, "gxm mock: %s (frame %d, %d so far)\n", what, g_frame, g_errors); }

// ---- programs
struct Param { std::string name; int stage; int at, vec4s; GLint loc; };   // stage 0 vertex, 1 fragment; at in floats
struct Shader { struct Prog* p; int stage; };
struct Prog {
    GLuint id = 0;
    std::vector<Param> params;
    std::vector<float> img[2];
    std::vector<std::pair<int, int>> attrs;   // (register, stream), in order
    int sampler[4] = {0, 1, 2, 3}; GLint samplerLoc[4] = {-1, -1, -1, -1}; int samplers = 0;
    Shader sh[2];
};
std::map<GLuint, Prog*> g_progs;
Prog* progOf(GLuint id) {
    Prog*& p = g_progs[id];
    if (p) return p;
    p = new Prog(); p->id = id;
    p->sh[0] = {p, 0}; p->sh[1] = {p, 1};
    GLint n = 0, len; char name[128]; GLint size; GLenum type;
    glGetProgramiv(id, GL_ACTIVE_UNIFORMS, &n);
    int words[2] = {8, 4};   // (not at the start: the offsets have to be asked for)
    for (int i = 0; i < n; ++i) {
        glGetActiveUniform(id, i, sizeof name, &len, &size, &type, name);
        if (char* b = strchr(name, '[')) *b = 0;
        const GLint loc = glGetUniformLocation(id, name);
        if (type == GL_SAMPLER_2D) { const int u = !strncmp(name, "tex", 3) && name[3] >= '0' && name[3] <= '3' ? name[3] - '0' : 0; p->samplerLoc[u] = loc; p->samplers |= 1 << u; continue; }
        const int st = !strcmp(name, "c") ? 0 : 1;
        p->params.push_back({name, st, words[st], size, loc});
        words[st] += size * 4 + 4;
    }
    for (int s = 0; s < 2; ++s) p->img[s].assign(words[s] > 8 || (s && words[s] > 4) ? words[s] : 0, 0.0f);
    glGetProgramiv(id, GL_ACTIVE_ATTRIBUTES, &n);
    for (int i = 0; i < n; ++i) {
        glGetActiveAttrib(id, i, sizeof name, &len, &size, &type, name);
        const int reg = glGetAttribLocation(id, name);
        if (reg >= 0) p->attrs.push_back({reg, i});
    }
    return p;
}

// ---- memory the chip reads
struct Buf { uint8_t* ptr = nullptr; size_t size = 0; int libFrame = -100; };
struct Mem { size_t size; int chipFrame; };
std::map<W, Mem> g_mem;
struct Later { uint8_t* p; int frame; };
std::vector<Later> g_later;
Mem* memOf(W a) { auto it = g_mem.upper_bound(a); if (it == g_mem.begin()) return nullptr; --it; return a < it->first + it->second.size ? &it->second : nullptr; }
uint8_t* chipAlloc(size_t n) { uint8_t* p = (uint8_t*)malloc(n + 64); g_mem[(W)p] = {n + 64, -100}; return p; }
void freeNow(uint8_t* p) {
    auto it = g_mem.find((W)p);
    if (it == g_mem.end()) { bad("freed twice"); return; }
    if (g_frame - it->second.chipFrame <= 2) bad("a buffer is freed while the chip may read it");
    memset(p, 0xDD, it->second.size);
    g_mem.erase(it);
    free(p);
}
void release(Buf& b) { if (!b.ptr) return; if (g_frame - b.libFrame <= 4) g_later.push_back({b.ptr, g_frame}); else freeNow(b.ptr); b.ptr = nullptr; }
std::map<GLuint, Buf> g_bufs; GLuint g_nextBuf = 1, g_array = 0, g_elem = 0;
Buf& bound(GLenum t) { return g_bufs[t == GL_ARRAY_BUFFER ? g_array : g_elem]; }
uint8_t* g_ring = nullptr; size_t g_ringAt = 0; constexpr size_t kRing = 16u << 20;
void* ringTake(size_t n) {
    n = (n + 15) & ~(size_t)15;
    if (!g_ring) { g_ring = (uint8_t*)calloc(1, kRing); g_mem[(W)g_ring] = {kRing, -100}; }
    if (g_ringAt + n > kRing) g_ringAt = 0;
    void* r = g_ring + g_ringAt; g_ringAt += n; return r;
}

// ---- textures: the chip's description (16 bytes: copied when set)
struct Tex { uint32_t id; uint16_t mag, min, s, t; uint32_t pad; };
static_assert(sizeof(Tex) == 16);
Tex g_tex[65536]; int g_texLib[65536], g_texChip[65536];
GLuint g_texBound[4]; int g_unit = 0;
Tex& texOf(GLuint id) { Tex& t = g_tex[id & 65535]; if (t.id != id) t = {id, GL_LINEAR, GL_NEAREST_MIPMAP_LINEAR & 0xffff, GL_REPEAT, GL_REPEAT, 0}; return t; }
void texRewritten(GLuint id) {
    if (g_frame - g_texLib[id & 65535] > 4 && g_frame - g_texChip[id & 65535] <= 2) bad("a texture's memory is freed while the chip may read it");
    g_texLib[id & 65535] = -100;
}

// ---- patched programs
struct VAttr { int reg, stream; size_t off; GLint size; GLenum type; GLsizei stride; bool on; bool operator<(const VAttr& o) const { return std::tie(reg, stream, off, size, type, stride, on) < std::tie(o.reg, o.stream, o.off, o.size, o.type, o.stride, o.on); } };
struct VProg { Prog* p; std::vector<VAttr> a; bool operator<(const VProg& o) const { return p != o.p ? p < o.p : a < o.a; } };
struct Blend { bool on = false; GLenum e0 = GL_FUNC_ADD, e1 = GL_FUNC_ADD, f[4] = {GL_ONE, GL_ZERO, GL_ONE, GL_ZERO}; bool cm[4] = {true, true, true, true}; };
bool operator<(const Blend& a, const Blend& b) {
    auto k = [](const Blend& x) { return std::make_tuple(x.on, x.on ? x.e0 : 0, x.on ? x.e1 : 0, x.on ? x.f[0] : 0, x.on ? x.f[1] : 0, x.on ? x.f[2] : 0, x.on ? x.f[3] : 0, x.cm[0], x.cm[1], x.cm[2], x.cm[3]); };
    return k(a) < k(b);
}
struct FProg { Prog* p; Blend b; bool operator<(const FProg& o) const { return p != o.p ? p < o.p : b < o.b; } };
std::map<VProg, VProg*> g_vprogs; std::map<FProg, FProg*> g_fprogs;
template <class T> T* intern(std::map<T, T*>& m, const T& v) { T*& p = m[v]; if (!p) p = new T(v); return p; }

// ---- the chip's state
struct Chip { VProg* vp = nullptr; FProg* fp = nullptr; W uv = 0, uf = 0, stream[16] = {}; Tex tex[16] = {}; bool scene = false; } C;

// ---- the library's state
GLuint g_fbWant = 0, g_fbReal = 0xFFFFFFFF; bool g_fbDirty = true, g_sceneOpen = false;
Blend g_blend; GLuint g_cur = 0; bool g_dirtyV = true, g_dirtyF = true;
struct Attr { GLuint vbo = 0; const void* p = nullptr; GLint size = 4; GLenum type = GL_FLOAT; GLsizei stride = 0; bool on = false; } g_attr[16];
float* g_value[16];
uint32_t g_draws = 0, g_libDraws = 0;

void realBind() { if (g_fbReal != g_fbWant) { glBindFramebuffer(GL_FRAMEBUFFER, g_fbWant); g_fbReal = g_fbWant; } }
void endScene() { if (g_sceneOpen) { __wrap_sceGxmEndScene(kCtx, 0, 0); g_sceneOpen = false; } }
void sceneReset() {
    if (!g_sceneOpen || g_fbDirty) {
        endScene();
        realBind();
        g_fbDirty = false;
        __wrap_sceGxmBeginScene(kCtx, 0, 0, 0, 0, 0, 0, 0);
        g_sceneOpen = true;
    }
}
int typeSize(GLenum t) { return t == GL_FLOAT ? 4 : t == GL_SHORT || t == GL_UNSIGNED_SHORT ? 2 : 1; }

void libDraw(GLenum mode, GLsizei count, W idx, bool linear) {
    sceneReset();
    Prog* p = progOf(g_cur);
    __wrap_sceGxmSetFragmentProgram(kCtx, (W)intern(g_fprogs, FProg{p, g_blend}));
    for (int u = 0; u < 4; ++u) if (p->samplers & (1 << u)) {
        const GLuint id = g_texBound[p->sampler[u]];
        g_texLib[id & 65535] = g_frame;
        __wrap_sceGxmSetFragmentTexture(kCtx, 3 - u, (W)&texOf(id));   // (another unit than GL's)
    }
    uint32_t top = 0;
    if (linear) top = (uint32_t)count; else for (int i = 0; i < count; ++i) top = std::max<uint32_t>(top, ((const uint16_t*)idx)[i] + 1u);
    VProg vp{p, {}};
    W streams[16] = {}; int n = 0;
    for (auto [reg, s] : p->attrs) {
        (void)s;
        const Attr& a = g_attr[reg];
        if (!a.on) { if (!g_value[reg]) g_value[reg] = (float*)calloc(4, 4); vp.a.push_back({reg, n, 0, 4, GL_FLOAT, 0, false}); streams[n++] = (W)g_value[reg]; continue; }
        const int stride = a.stride ? a.stride : a.size * typeSize(a.type);
        if (a.vbo) { Buf& b = g_bufs[a.vbo]; b.libFrame = g_frame; vp.a.push_back({reg, n, (size_t)a.p, a.size, a.type, stride, true}); streams[n++] = (W)b.ptr; }
        else { const size_t bytes = (size_t)(top - 1) * stride + a.size * typeSize(a.type); void* q = ringTake(bytes); memcpy(q, a.p, bytes); vp.a.push_back({reg, n, 0, a.size, a.type, stride, true}); streams[n++] = (W)q; }
    }
    __wrap_sceGxmSetVertexProgram(kCtx, (W)intern(g_vprogs, vp));
    if (g_dirtyV && !p->img[0].empty()) { void* q = ringTake(p->img[0].size() * 4); __wrap_sceGxmSetVertexDefaultUniformBuffer(kCtx, (W)q); memcpy(q, p->img[0].data(), p->img[0].size() * 4); g_dirtyV = false; }
    if (g_dirtyF && !p->img[1].empty()) { void* q = ringTake(p->img[1].size() * 4); __wrap_sceGxmSetFragmentDefaultUniformBuffer(kCtx, (W)q); memcpy(q, p->img[1].data(), p->img[1].size() * 4); g_dirtyF = false; }
    for (int i = 0; i < n; ++i) __wrap_sceGxmSetVertexStream(kCtx, (W)i, streams[i]);
    ++g_libDraws;
    __wrap_sceGxmDraw(kCtx, mode, linear ? 1 : 0, idx, (W)count);
}
void setNumber(GLint loc, GLsizei count, const float* v) {
    if (loc < 0) return;
    for (const Param& q : progOf(g_cur)->params) if (q.loc == loc) {
        memcpy(&progOf(g_cur)->img[q.stage][q.at], v, (size_t)std::min(count, (GLsizei)q.vec4s) * 16);
        (q.stage ? g_dirtyF : g_dirtyV) = true;
    }
}
}  // namespace

extern "C" {
// ================================================================== the chip
W sceGxmSetVertexProgram(W, W p) { C.vp = (VProg*)p; return 0; }
W sceGxmSetFragmentProgram(W, W p) { C.fp = (FProg*)p; return 0; }
W sceGxmSetVertexStream(W, W i, W a) { C.stream[i] = a; return 0; }
W sceGxmSetFragmentTexture(W, W i, W t) { memcpy(&C.tex[i], (const void*)t, 16); return 0; }
W sceGxmSetVertexDefaultUniformBuffer(W, W a) { C.uv = a; return 0; }
W sceGxmSetFragmentDefaultUniformBuffer(W, W a) { C.uf = a; return 0; }
W sceGxmBeginScene(W, W, W, W, W, W, W, W) { if (C.scene) bad("a scene inside a scene"); const W uv = C.uv, uf = C.uf; C = Chip(); C.uv = uv; C.uf = uf; C.scene = true; return 0; }   // (vitaGL counts on its shader numbers to stay)
W sceGxmEndScene(W, W, W) { C.scene = false; return 0; }
W sceGxmDraw(W, W prim, W fmt, W idx, W count) {
    if (!C.scene) { bad("a draw outside a scene"); return 0; }
    if (!C.vp || !C.fp || C.vp->p != C.fp->p) { bad("programs not set, or not a pair"); return 0; }
    ++g_draws;
    {   // what the direct draws believe the chip was told is what it was told
        const gxmdirect::Live& l = gxmdirect::live;
        if (l.vprog != (W)C.vp || l.fprog != (W)C.fp) bad("the programs noted are not the chip's");
        if (l.uniV && l.uniV != C.uv) bad("the vertex numbers noted are not the chip's");
        if (l.uniF && l.uniF != C.uf) bad("the fragment numbers noted are not the chip's");
        for (const VAttr& a : C.vp->a) if (l.stream[a.stream] != C.stream[a.stream]) bad("a stream noted is not the chip's");
        for (int u = 0; u < 4; ++u) if ((C.vp->p->samplers & (1 << u)) && (!l.tex[3 - u] || memcmp((const void*)l.tex[3 - u], &C.tex[3 - u], 16))) bad("a texture noted is not the chip's, or changed since");
    }
    static const int from = getenv("W3D_MOCK_FROM") ? atoi(getenv("W3D_MOCK_FROM")) : 0;
    static const int every = getenv("W3D_MOCK_EVERY") ? atoi(getenv("W3D_MOCK_EVERY")) : 0;
    if (g_frame < from || (every && g_frame % every > 5 && g_frame % every < every - 8)) return 0;   // (to get to a place quickly)
    Prog* p = C.vp->p;
    glUseProgram(p->id);
    const Blend& b = C.fp->b;
    if (b.on) { glEnable(GL_BLEND); glBlendEquationSeparate(b.e0, b.e1); glBlendFuncSeparate(b.f[0], b.f[1], b.f[2], b.f[3]); } else glDisable(GL_BLEND);
    glColorMask(b.cm[0], b.cm[1], b.cm[2], b.cm[3]);
    for (const Param& q : p->params) {
        const W at = q.stage ? C.uf : C.uv;
        if (!at) { bad("shader numbers not set"); return 0; }
        glUniform4fv(q.loc, q.vec4s, (const float*)at + q.at);
    }
    for (int u = 0; u < 4; ++u) if (p->samplers & (1 << u)) {
        const Tex& t = C.tex[3 - u];
        if (t.id && g_tex[t.id & 65535].id != t.id) bad("a texture that was deleted");
        g_texChip[t.id & 65535] = g_frame;
        glActiveTexture(GL_TEXTURE0 + u);
        glBindTexture(GL_TEXTURE_2D, t.id);
        if (t.id) { glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, t.mag); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, t.min);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, t.s); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, t.t); }
        glUniform1i(p->samplerLoc[u], u);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    uint32_t used = 0;
    for (const VAttr& a : C.vp->a) {
        const W at = C.stream[a.stream];
        if (!at) { bad("a stream not set"); return 0; }
        if (!a.on) { glDisableVertexAttribArray(a.reg); glVertexAttrib4fv(a.reg, (const float*)at); continue; }
        Mem* m = memOf(at);
        if (!m) { bad("vertices from freed memory"); return 0; }
        m->chipFrame = g_frame;
        used |= 1u << a.reg;
        glEnableVertexAttribArray(a.reg);
        glVertexAttribPointer(a.reg, a.size, a.type, GL_FALSE, a.stride, (const uint8_t*)at + a.off);
    }
    for (int r = 0; r < 16; ++r) if (!(used & (1u << r))) glDisableVertexAttribArray(r);
    if (fmt) glDrawArrays((GLenum)prim, 0, (GLsizei)count);
    else {
        Mem* m = memOf(idx);
        if (!m) { bad("indices from freed memory"); return 0; }
        m->chipFrame = g_frame;
        glDrawElements((GLenum)prim, (GLsizei)count, GL_UNSIGNED_SHORT, (const void*)idx);
    }
    return 0;
}
W sceGxmVertexProgramGetProgram(W vp) { return (W)&((VProg*)vp)->p->sh[0]; }
W sceGxmFragmentProgramGetProgram(W fp) { return (W)&((FProg*)fp)->p->sh[1]; }
W sceGxmProgramGetDefaultUniformBufferSize(W s) { const Shader* h = (const Shader*)s; return h->p->img[h->stage].size() * 4; }
W sceGxmProgramFindParameterByName(W s, const char* name) {
    const Shader* h = (const Shader*)s;
    static Param sam[4];
    if (h->stage && !strncmp(name, "tex", 3)) { const int u = name[3] - '0'; if (!(h->p->samplers & (1 << u))) return 0; sam[u] = {name, 2, 3 - u, 1, 0}; return (W)&sam[u]; }
    for (Param& q : h->p->params) if (q.stage == h->stage && q.name == name) return (W)&q;
    return 0;
}
W sceGxmProgramParameterGetCategory(W q) { return ((Param*)q)->stage == 2 ? 2 : 1; }
W sceGxmProgramParameterGetType(W) { return 0; }
W sceGxmProgramParameterGetComponentCount(W) { return 4; }
W sceGxmProgramParameterGetArraySize(W q) { return ((Param*)q)->vec4s; }
W sceGxmProgramParameterGetContainerIndex(W) { return 14; }
W sceGxmProgramParameterGetResourceIndex(W q) { return ((Param*)q)->at; }
void* vglReserveUniformCircularPoolBuffer(uint32_t n) { return ringTake(n); }
// (the rest of the wrapped calls: the replay's, not made here)
#define NONE(f, ...) W sceGxm##f(__VA_ARGS__) { return 0; }
NONE(Finish, W) NONE(ColorSurfaceGetData, W) NONE(SetCullMode, W, W) NONE(SetFrontDepthFunc, W, W) NONE(SetBackDepthFunc, W, W) NONE(SetFrontDepthWriteEnable, W, W)
NONE(SetBackDepthWriteEnable, W, W) NONE(SetFrontDepthBias, W, W, W) NONE(SetBackDepthBias, W, W, W) NONE(SetFrontPolygonMode, W, W) NONE(SetBackPolygonMode, W, W)
NONE(SetFrontStencilRef, W, W) NONE(SetBackStencilRef, W, W) NONE(SetFrontFragmentProgramEnable, W, W) NONE(SetBackFragmentProgramEnable, W, W)
NONE(SetVertexUniformBuffer, W, W, W) NONE(SetFragmentUniformBuffer, W, W, W) NONE(DrawPrecomputed, W, W) NONE(SetVertexTexture, W, W, W)
NONE(SetRegionClip, W, W, W, W, W, W) NONE(SetFrontStencilFunc, W, W, W, W, W, W, W) NONE(SetBackStencilFunc, W, W, W, W, W, W, W)
NONE(SetViewport, W, float, float, float, float, float, float) NONE(ReserveVertexDefaultUniformBuffer, W, W*) NONE(ReserveFragmentDefaultUniformBuffer, W, W*)

// ================================================================== the library
void mGenBuffers(GLsizei n, GLuint* ids) { for (int i = 0; i < n; ++i) { ids[i] = g_nextBuf++; g_bufs[ids[i]] = Buf(); } }
void mDeleteBuffers(GLsizei n, const GLuint* ids) { for (int i = 0; i < n; ++i) { auto it = g_bufs.find(ids[i]); if (it == g_bufs.end()) { bad("buffer deleted twice"); continue; } release(it->second); g_bufs.erase(it); if (g_array == ids[i]) g_array = 0; if (g_elem == ids[i]) g_elem = 0; } }
void mBindBuffer(GLenum t, GLuint id) { (t == GL_ARRAY_BUFFER ? g_array : g_elem) = id; }
void mBufferData(GLenum t, GLsizeiptr n, const void* d, GLenum) { Buf& b = bound(t); release(b); b.ptr = chipAlloc((size_t)n); b.size = (size_t)n; b.libFrame = -100; if (d) memcpy(b.ptr, d, (size_t)n); }
void mBufferSubData(GLenum t, GLintptr o, GLsizeiptr n, const void* d) {
    Buf& b = bound(t);
    if (g_frame - b.libFrame <= 4) { uint8_t* q = chipAlloc(b.size); memcpy(q, b.ptr, b.size); release(b); b.ptr = q; b.libFrame = -100; }
    else if (Mem* m = memOf((W)b.ptr); m && g_frame - m->chipFrame <= 2) bad("a buffer is written while the chip may read it");
    memcpy(b.ptr + o, d, (size_t)n);
}
void* mMapBufferRange(GLenum t, GLintptr o, GLsizeiptr, GLbitfield) { return bound(t).ptr + o; }
void mActiveTexture(GLenum u) { g_unit = (int)(u - GL_TEXTURE0); glActiveTexture(u); }
void mBindTexture(GLenum t, GLuint id) { g_texBound[g_unit] = id; texOf(id); glActiveTexture(GL_TEXTURE0 + g_unit); glBindTexture(t, id); }
static void here() { glActiveTexture(GL_TEXTURE0 + g_unit); glBindTexture(GL_TEXTURE_2D, g_texBound[g_unit]); }
void mDeleteTextures(GLsizei n, const GLuint* ids) { for (int i = 0; i < n; ++i) { texRewritten(ids[i]); g_tex[ids[i] & 65535].id = 0; for (GLuint& b : g_texBound) if (b == ids[i]) b = 0; } glDeleteTextures(n, ids); }
void mTexParameteri(GLenum t, GLenum k, GLint v) { here(); glTexParameteri(t, k, v); Tex& x = texOf(g_texBound[g_unit]); (k == GL_TEXTURE_MAG_FILTER ? x.mag : k == GL_TEXTURE_MIN_FILTER ? x.min : k == GL_TEXTURE_WRAP_S ? x.s : x.t) = (uint16_t)v; }
void mTexImage2D(GLenum t, GLint l, GLint i, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum y, const void* d) { here(); texRewritten(g_texBound[g_unit]); glTexImage2D(t, l, i, w, h, b, f, y, d); }
void mCompressedTexImage2D(GLenum t, GLint l, GLenum i, GLsizei w, GLsizei h, GLint b, GLsizei n, const void* d) { here(); texRewritten(g_texBound[g_unit]); glCompressedTexImage2D(t, l, i, w, h, b, n, d); }
void mGenerateMipmap(GLenum t) { here(); glGenerateMipmap(t); }
void* vglGetGxmTexture(GLenum) { return &texOf(g_texBound[g_unit]); }
void mUseProgram(GLuint p) { if (g_cur == p) return; g_cur = p; g_dirtyV = g_dirtyF = true; }
void mUniform4fv(GLint l, GLsizei n, const GLfloat* v) { setNumber(l, n, v); }
void mUniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { const float v[4] = {a, b, c, d}; setNumber(l, 1, v); }
void mUniform1i(GLint l, GLint v) { Prog* p = progOf(g_cur); for (int u = 0; u < 4; ++u) if (p->samplerLoc[u] == l && l >= 0) p->sampler[u] = v; }
void mVertexAttribPointer(GLuint r, GLint n, GLenum t, GLboolean, GLsizei s, const void* p) { Attr& a = g_attr[r]; a.vbo = g_array; a.p = p; a.size = n; a.type = t; a.stride = s; }
void mEnableVertexAttribArray(GLuint r) { g_attr[r].on = true; }
void mDisableVertexAttribArray(GLuint r) { g_attr[r].on = false; }
void mVertexAttrib4f(GLuint r, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { static float pool[256][4]; static int at = 0; float* p = pool[at++ & 255]; p[0] = a; p[1] = b; p[2] = c; p[3] = d; g_value[r] = p; }
void mBindFramebuffer(GLenum, GLuint fb) {
    if (fb == compat::displayFramebuffer() && g_fbWant != fb) {   // the frame's end
        endScene();
        g_fbReal = 0xFFFFFFFF;   // (platform_pc.cpp binds its own)
        ++g_frame;
        size_t n = 0;
        for (const Later& l : g_later) if (g_frame - l.frame > 4) freeNow(l.p); else g_later[n++] = l;
        g_later.resize(n);
        if (g_frame == 2 && getenv("W3D_MOCK_MODE")) { uint32_t x; compatDirect(atoi(getenv("W3D_MOCK_MODE")), &x, &x, &x); }   // everything through the library: the picture to compare with
        if (g_frame % 100 == 0) {
            uint32_t direct = 0, kinds = 0, refused = 0;
            compatDirect(-1, &direct, &kinds, &refused);
            fprintf(stderr, "gxm mock: frame %d, last 100: %u draws, %u of them the library's, %u kinds, %u refused, %d errors\n", g_frame, g_draws, g_libDraws, kinds, refused, g_errors);
            g_draws = g_libDraws = 0;
        }
    }
    if (g_fbWant != fb) { g_fbWant = fb; g_fbDirty = true; }
}
void mColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { g_blend.cm[0] = r; g_blend.cm[1] = g; g_blend.cm[2] = b; g_blend.cm[3] = a; }
void mEnable(GLenum c) { if (c == GL_BLEND) g_blend.on = true; else glEnable(c); }
void mDisable(GLenum c) { if (c == GL_BLEND) g_blend.on = false; else glDisable(c); }
void mBlendFuncSeparate(GLenum a, GLenum b, GLenum c, GLenum d) { g_blend.f[0] = a; g_blend.f[1] = b; g_blend.f[2] = c; g_blend.f[3] = d; }
void mBlendFunc(GLenum a, GLenum b) { mBlendFuncSeparate(a, b, a, b); }
void mBlendEquationSeparate(GLenum a, GLenum b) { g_blend.e0 = a; g_blend.e1 = b; }
void mClear(GLbitfield b) { sceneReset(); glColorMask(g_blend.cm[0], g_blend.cm[1], g_blend.cm[2], g_blend.cm[3]); glClear(b); __wrap_sceGxmSetVertexProgram(kCtx, 0); __wrap_sceGxmSetFragmentProgram(kCtx, 0); }
void mFinish() { endScene(); glFinish(); }
void mFlush() { endScene(); glFlush(); }
void mReadPixels(GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum t, void* p) { endScene(); realBind(); glReadPixels(x, y, w, h, f, t, p); }
void mFramebufferTexture2D(GLenum a, GLenum b, GLenum c, GLuint d, GLint e) { realBind(); g_fbDirty = true; glFramebufferTexture2D(a, b, c, d, e); }
void mFramebufferRenderbuffer(GLenum a, GLenum b, GLenum c, GLuint d) { realBind(); g_fbDirty = true; glFramebufferRenderbuffer(a, b, c, d); }
GLenum mCheckFramebufferStatus(GLenum t) { realBind(); return glCheckFramebufferStatus(t); }
void mDrawArrays(GLenum m, GLint first, GLsizei n) {
    std::vector<uint16_t> list((size_t)n);
    for (int i = 0; i < n; ++i) list[i] = (uint16_t)(first + i);
    void* q = ringTake((size_t)n * 2); memcpy(q, list.data(), (size_t)n * 2);
    if (first + n > 65535) bad("the mock's draws without an index list end at 65535");
    libDraw(m, n, (W)q, false);
}
void mDrawElements(GLenum m, GLsizei n, GLenum t, const void* p) {
    const uint8_t* src = (const uint8_t*)p;
    if (g_elem) { Buf& b = g_bufs[g_elem]; b.libFrame = g_frame; src = b.ptr + (W)p; }
    if (t == GL_UNSIGNED_BYTE || !g_elem) { uint16_t* q = (uint16_t*)ringTake((size_t)n * 2); for (int i = 0; i < n; ++i) q[i] = t == GL_UNSIGNED_BYTE ? src[i] : ((const uint16_t*)src)[i]; src = (const uint8_t*)q; }
    libDraw(m, n, (W)src, false);
}
}
