// occ_gpu.cpp — see occ_gpu.hpp. Six 90-degree faces per eye: the occluders into a depth buffer, then everything asked about against
// it, each fragment that passes marking its item in a buffer (nothing is read back per face, once per batch).
#include "occ_gpu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// laptops with two graphics chips: ask for the fast one
extern "C" {
__declspec(dllexport) DWORD NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#else
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <dlfcn.h>
#endif
#include <GL/glcorearb.h>

#define GL_FUNCS(X)                                                                                                            \
    X(PFNGLGETSTRINGPROC, GetString) X(PFNGLGETINTEGERVPROC, GetIntegerv)                      \
    X(PFNGLGETERRORPROC, GetError) X(PFNGLENABLEPROC, Enable) X(PFNGLDISABLEPROC, Disable) X(PFNGLVIEWPORTPROC, Viewport)         \
    X(PFNGLCLEARPROC, Clear) X(PFNGLCLEARDEPTHPROC, ClearDepth) X(PFNGLDEPTHFUNCPROC, DepthFunc) X(PFNGLDEPTHMASKPROC, DepthMask) \
    X(PFNGLCOLORMASKPROC, ColorMask) X(PFNGLFRONTFACEPROC, FrontFace) X(PFNGLCULLFACEPROC, CullFace) X(PFNGLCLIPCONTROLPROC, ClipControl) \
    X(PFNGLCREATEBUFFERSPROC, CreateBuffers) X(PFNGLDELETEBUFFERSPROC, DeleteBuffers) X(PFNGLNAMEDBUFFERSTORAGEPROC, NamedBufferStorage)                                 \
    X(PFNGLNAMEDBUFFERSUBDATAPROC, NamedBufferSubData) X(PFNGLGETNAMEDBUFFERSUBDATAPROC, GetNamedBufferSubData)                  \
    X(PFNGLCLEARNAMEDBUFFERDATAPROC, ClearNamedBufferData) X(PFNGLBINDBUFFERPROC, BindBuffer)                                   \
    X(PFNGLBINDBUFFERBASEPROC, BindBufferBase) X(PFNGLCREATEVERTEXARRAYSPROC, CreateVertexArrays)                               \
    X(PFNGLBINDVERTEXARRAYPROC, BindVertexArray) X(PFNGLVERTEXARRAYVERTEXBUFFERPROC, VertexArrayVertexBuffer)                    \
    X(PFNGLVERTEXARRAYELEMENTBUFFERPROC, VertexArrayElementBuffer) X(PFNGLENABLEVERTEXARRAYATTRIBPROC, EnableVertexArrayAttrib)  \
    X(PFNGLVERTEXARRAYATTRIBFORMATPROC, VertexArrayAttribFormat) X(PFNGLVERTEXARRAYATTRIBIFORMATPROC, VertexArrayAttribIFormat)  \
    X(PFNGLVERTEXARRAYATTRIBBINDINGPROC, VertexArrayAttribBinding) X(PFNGLVERTEXARRAYBINDINGDIVISORPROC, VertexArrayBindingDivisor) \
    X(PFNGLCREATETEXTURESPROC, CreateTextures) X(PFNGLTEXTURESTORAGE2DPROC, TextureStorage2D) X(PFNGLBINDTEXTUREUNITPROC, BindTextureUnit) \
    X(PFNGLTEXTUREPARAMETERIPROC, TextureParameteri) X(PFNGLCREATEFRAMEBUFFERSPROC, CreateFramebuffers)                         \
    X(PFNGLNAMEDFRAMEBUFFERTEXTUREPROC, NamedFramebufferTexture) X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer)                    \
    X(PFNGLCHECKNAMEDFRAMEBUFFERSTATUSPROC, CheckNamedFramebufferStatus) X(PFNGLCREATESHADERPROC, CreateShader)                  \
    X(PFNGLSHADERSOURCEPROC, ShaderSource) X(PFNGLCOMPILESHADERPROC, CompileShader) X(PFNGLGETSHADERIVPROC, GetShaderiv)         \
    X(PFNGLGETSHADERINFOLOGPROC, GetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, CreateProgram) X(PFNGLATTACHSHADERPROC, AttachShader) \
    X(PFNGLLINKPROGRAMPROC, LinkProgram) X(PFNGLGETPROGRAMIVPROC, GetProgramiv) X(PFNGLGETPROGRAMINFOLOGPROC, GetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC, UseProgram) X(PFNGLUNIFORM1UIPROC, Uniform1ui) X(PFNGLUNIFORM1FPROC, Uniform1f)                      \
    X(PFNGLUNIFORM3FPROC, Uniform3f) X(PFNGLUNIFORMMATRIX3FVPROC, UniformMatrix3fv)                                             \
    X(PFNGLMULTIDRAWELEMENTSINDIRECTPROC, MultiDrawElementsIndirect) X(PFNGLDISPATCHCOMPUTEPROC, DispatchCompute)               \
    X(PFNGLMEMORYBARRIERPROC, MemoryBarrier) X(PFNGLFLUSHPROC, Flush)

namespace occgpu {
namespace {

#define X(type, name) type gl##name = nullptr;
GL_FUNCS(X)
#undef X

// the one context there is at a time
#ifdef _WIN32
HWND gWindow = nullptr;
HDC gDc = nullptr;
HGLRC gContext = nullptr;
#else
EGLDisplay gDisplay = EGL_NO_DISPLAY;
EGLContext gContext = EGL_NO_CONTEXT;
#endif

void dropContext() {
#ifdef _WIN32
    if (gContext) { wglMakeCurrent(nullptr, nullptr); wglDeleteContext(gContext); }
    if (gDc) ReleaseDC(gWindow, gDc);
    if (gWindow) DestroyWindow(gWindow);
    gContext = nullptr; gDc = nullptr; gWindow = nullptr;
#else
    if (gContext == EGL_NO_CONTEXT) return;
    void* egl = dlopen("libEGL.so.1", RTLD_NOW);
    auto makeCurrent = reinterpret_cast<decltype(&eglMakeCurrent)>(dlsym(egl, "eglMakeCurrent"));
    auto destroy = reinterpret_cast<decltype(&eglDestroyContext)>(dlsym(egl, "eglDestroyContext"));
    makeCurrent(gDisplay, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    destroy(gDisplay, gContext);
    gContext = EGL_NO_CONTEXT;
#endif
}

bool makeContext(std::string& why) {
#ifdef _WIN32
    WNDCLASSA wc{};
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "w3docc_gl";
    wc.style = CS_OWNDC;
    RegisterClassA(&wc);
    HWND w = gWindow = CreateWindowA("w3docc_gl", "", WS_OVERLAPPEDWINDOW, 0, 0, 16, 16, nullptr, nullptr, wc.hInstance, nullptr);   // (never shown)
    if (!w) { why = "no window for OpenGL"; return false; }
    HDC dc = gDc = GetDC(w);
    PIXELFORMATDESCRIPTOR pf{};
    pf.nSize = sizeof pf;
    pf.nVersion = 1;
    pf.dwFlags = PFD_DRAW_TO_WINDOW | PFD_SUPPORT_OPENGL;
    pf.iPixelType = PFD_TYPE_RGBA;
    pf.cColorBits = 32;
    const int fmt = ChoosePixelFormat(dc, &pf);
    if (!fmt || !SetPixelFormat(dc, fmt, &pf)) { why = "no OpenGL pixel format"; return false; }
    HGLRC rc = gContext = wglCreateContext(dc);
    if (!rc || !wglMakeCurrent(dc, rc)) { why = "OpenGL would not start"; return false; }
    HMODULE lib = LoadLibraryA("opengl32.dll");
    auto get = [&](const char* n) -> void* {
        void* p = reinterpret_cast<void*>(wglGetProcAddress(n));
        const intptr_t v = reinterpret_cast<intptr_t>(p);
        if (v >= -1 && v <= 3) p = reinterpret_cast<void*>(GetProcAddress(lib, n));
        return p;
    };
#else
    void* egl = dlopen("libEGL.so.1", RTLD_NOW);
    if (!egl) { why = "no libEGL"; return false; }
    auto sym = [&](const char* n) { return dlsym(egl, n); };
    auto getProc = reinterpret_cast<decltype(&eglGetProcAddress)>(sym("eglGetProcAddress"));
    auto initialize = reinterpret_cast<decltype(&eglInitialize)>(sym("eglInitialize"));
    auto bindApi = reinterpret_cast<decltype(&eglBindAPI)>(sym("eglBindAPI"));
    auto createContext = reinterpret_cast<decltype(&eglCreateContext)>(sym("eglCreateContext"));
    auto makeCurrent = reinterpret_cast<decltype(&eglMakeCurrent)>(sym("eglMakeCurrent"));
    auto getDisplay = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(getProc("eglGetPlatformDisplayEXT"));
    if (!getDisplay || !initialize) { why = "no EGL"; return false; }
    EGLDisplay dpy = getDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    EGLint major = 0, minor = 0;
    if (dpy == EGL_NO_DISPLAY || !initialize(dpy, &major, &minor)) { why = "EGL would not start"; return false; }
    bindApi(EGL_OPENGL_API);
    const EGLint ca[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5, EGL_NONE};
    EGLContext ctx = createContext(dpy, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, ca);
    gDisplay = dpy;
    gContext = ctx;
    if (ctx == EGL_NO_CONTEXT || !makeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx)) { why = "no OpenGL 4.5 context"; return false; }
    auto get = [&](const char* n) -> void* { return reinterpret_cast<void*>(getProc(n)); };
#endif
    bool all = true;
#define X(type, name) gl##name = reinterpret_cast<type>(get("gl" #name)); all = all && gl##name;
    GL_FUNCS(X)
#undef X
    if (!all) { why = "this graphics driver is older than OpenGL 4.5"; return false; }
    GLint v = 0, m = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &v);
    glGetIntegerv(GL_MINOR_VERSION, &m);
    if (v < 4 || (v == 4 && m < 5)) { why = "this graphics driver is older than OpenGL 4.5"; return false; }
    return true;
}

GLuint program(std::initializer_list<std::pair<GLenum, const char*>> stages, std::string& why) {
    const GLuint p = glCreateProgram();
    for (auto& [kind, src] : stages) {
        const GLuint s = glCreateShader(kind);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[800] = {}; glGetShaderInfoLog(s, sizeof log - 1, nullptr, log); why = log; return 0; }
        glAttachShader(p, s);
    }
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[800] = {}; glGetProgramInfoLog(p, sizeof log - 1, nullptr, log); why = log; return 0; }
    return p;
}

// view space: x right, y up, z forward; reversed depth with no far plane (depth = 1 / z, the near plane at 1 yard)
const char* kVert = R"(#version 450
layout(location = 0) in vec3 pos;
layout(location = 1) in uvec2 pd;   // placement, item
layout(std430, binding = 0) readonly buffer Places { vec4 place[]; };
layout(location = 0) uniform vec3 eye;
layout(location = 1) uniform mat3 rot;   // columns: right, up, forward
invariant gl_Position;
flat out uint vItem;
void main() {
    vec4 p = vec4(pos, 1.0);
    vec3 w = vec3(dot(place[pd.x * 3u], p), dot(place[pd.x * 3u + 1u], p), dot(place[pd.x * 3u + 2u], p)) - eye;
    vec3 v = w * rot;
    gl_Position = vec4(v.x, v.y, 1.0, v.z);
    vItem = pd.y;
})";
const char* kNothing = "#version 450\nvoid main() {}";
// The test, as occ.cpp conservativeSeen: a pixel counts when the triangle touches any part of it and the triangle's NEAREST point is
// in front of what is drawn there. The triangle is widened by half a pixel on every edge and laid flat at its nearest depth.
const char* kWiden = R"(#version 450
layout(triangles) in;
layout(triangle_strip, max_vertices = 3) out;
layout(location = 5) uniform float halfPx;   // half a pixel in clip space
flat in uint vItem[];
flat out uint item;
flat out vec4 box;   // the triangle's own pixels, one more around: a sharp corner widens no further
out float gl_ClipDistance[1];
void emit(vec3 p, float nearest, vec4 b) {
    gl_Position = vec4(p.x, p.y, nearest * p.z, p.z);
    gl_ClipDistance[0] = p.z - 1.0;   // the near plane
    item = vItem[0];
    box = b;
    EmitVertex();
}
void main() {
    vec3 v[3];
    for (int i = 0; i < 3; ++i) v[i] = gl_in[i].gl_Position.xyw;
    float lo = min(v[0].z, min(v[1].z, v[2].z)), hi = max(v[0].z, max(v[1].z, v[2].z));
    if (hi < 1.0) return;
    if (lo < 1.0) {   // through the near plane: as it is
        for (int i = 0; i < 3; ++i) emit(v[i], 1.0, vec4(-1e9, -1e9, 1e9, 1e9));
        return;
    }
    float side = dot(cross(v[1], v[2]), v[0]);
    if (side == 0.0) return;
    vec3 e[3];
    for (int i = 0; i < 3; ++i) {
        e[i] = cross(v[(i + 1) % 3], v[(i + 2) % 3]) * sign(side);
        e[i].z += halfPx * (abs(e[i].x) + abs(e[i].y));
    }
    float res = 1.0 / halfPx;
    vec2 a = (v[0].xy / v[0].z * 0.5 + 0.5) * res, b = (v[1].xy / v[1].z * 0.5 + 0.5) * res, c = (v[2].xy / v[2].z * 0.5 + 0.5) * res;
    vec4 bb = vec4(floor(min(a, min(b, c))) - 1.0, ceil(max(a, max(b, c))) + 2.0);
    for (int i = 0; i < 3; ++i) {
        vec3 p = cross(e[(i + 1) % 3], e[(i + 2) % 3]);
        if (p.z < 0.0) p = -p;
        p *= v[i].z / max(p.z, 1e-20);
        emit(p, 1.0 / lo, bb);
    }
})";
const char* kMark = R"(#version 450
layout(early_fragment_tests) in;
layout(std430, binding = 1) writeonly buffer Seen { uint seen[]; };
layout(location = 4) uniform uint base;
flat in uint item;
flat in vec4 box;
void main() {
    if (gl_FragCoord.x < box.x || gl_FragCoord.y < box.y || gl_FragCoord.x > box.z || gl_FragCoord.y > box.w) return;
    seen[base + item] = 1u;
}
)";
// could something past farR show: nothing nearer there, and the direction low enough (occ.cpp farPixel)
const char* kFar = R"(#version 450
layout(local_size_x = 8, local_size_y = 8) in;
layout(binding = 0) uniform sampler2D depth;
layout(std430, binding = 2) buffer Far { uint far_[]; };
layout(location = 1) uniform mat3 rot;
layout(location = 4) uniform uint eyeIndex;
layout(location = 5) uniform float farR;
layout(location = 6) uniform float sinLim;
void main() {
    ivec2 p = ivec2(gl_GlobalInvocationID.xy), size = textureSize(depth, 0);
    if (p.x >= size.x || p.y >= size.y) return;
    vec2 n = (vec2(p) + 0.5) / vec2(size) * 2.0 - 1.0;
    vec3 d = rot * vec3(n, 1.0);
    float len = length(d);
    if (d.z / len > sinLim) return;
    float inv = texelFetch(depth, p, 0).r;
    if (inv <= 0.0 || len > farR * inv) far_[eyeIndex] = 1u;
})";

struct Command { uint32_t count, instances, firstIndex; int32_t baseVertex; uint32_t baseInstance; };

struct Stream {   // a buffer that grows
    GLuint id = 0;
    size_t cap = 0;
    void put(const void* data, size_t n) {
        if (n > cap) {
            cap = n + n / 2 + 65536;
            if (id) glDeleteBuffers(1, &id);
            glCreateBuffers(1, &id);
            glNamedBufferStorage(id, (GLsizeiptr)cap, nullptr, GL_DYNAMIC_STORAGE_BIT);
        }
        glNamedBufferSubData(id, 0, (GLsizeiptr)n, data);
    }
};

}  // namespace

struct Gpu::Impl {
    std::string name;
    Setup s;
    size_t batch = 0;
    GLuint vbo = 0, ibo = 0, places = 0, vao = 0, depth = 0, fbo = 0, depthProg = 0, markProg = 0, farProg = 0, seen = 0, farBuf = 0;
    Stream cmds, perDraw;
};

Gpu::Gpu() : d(new Impl) {}
Gpu::~Gpu() {
    dropContext();   // (buffers and programs go with it)
    delete d;
}
const std::string& Gpu::name() const { return d->name; }
size_t Gpu::maxBatch() const { return d->batch; }

bool Gpu::init(const Setup& s, bool allowSoftware, std::string& why) {
    if (!makeContext(why)) return false;
    d->name = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    for (const char* soft : {"llvmpipe", "softpipe", "GDI Generic", "SwiftShader", "Basic Render"})
        if (!allowSoftware && d->name.find(soft) != std::string::npos) { why = "only a software OpenGL here (" + d->name + ")"; return false; }
    d->s.items = s.items; d->s.modelSign = s.modelSign; d->s.windSign = s.windSign; d->s.farR = s.farR; d->s.res = s.res;
    // the marks of a batch: at most 64 MB, so it fits any card
    d->batch = std::clamp<size_t>((64u << 20) / (std::max(1u, s.items) * 4ull), 1, 64);
    auto buffer = [](const void* data, size_t bytes, GLbitfield flags) {
        GLuint b = 0;
        glCreateBuffers(1, &b);
        glNamedBufferStorage(b, (GLsizeiptr)std::max<size_t>(bytes, 16), bytes ? data : nullptr, flags);
        return b;
    };
    d->vbo = buffer(s.verts.data(), s.verts.size() * 4, 0);
    d->ibo = buffer(s.indices.data(), s.indices.size() * 4, 0);
    d->places = buffer(s.places.data(), s.places.size() * 4, 0);
    d->seen = buffer(nullptr, 0 + d->batch * std::max(1u, s.items) * 4, 0);
    d->farBuf = buffer(nullptr, d->batch * 4, 0);
    glCreateVertexArrays(1, &d->vao);
    glVertexArrayVertexBuffer(d->vao, 0, d->vbo, 0, 12);
    glVertexArrayElementBuffer(d->vao, d->ibo);
    glEnableVertexArrayAttrib(d->vao, 0);
    glVertexArrayAttribFormat(d->vao, 0, 3, GL_FLOAT, GL_FALSE, 0);
    glVertexArrayAttribBinding(d->vao, 0, 0);
    glEnableVertexArrayAttrib(d->vao, 1);
    glVertexArrayAttribIFormat(d->vao, 1, 2, GL_UNSIGNED_INT, 0);
    glVertexArrayAttribBinding(d->vao, 1, 1);
    glVertexArrayBindingDivisor(d->vao, 1, 1);
    glCreateTextures(GL_TEXTURE_2D, 1, &d->depth);
    glTextureStorage2D(d->depth, 1, GL_DEPTH_COMPONENT32F, s.res, s.res);
    glTextureParameteri(d->depth, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTextureParameteri(d->depth, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glCreateFramebuffers(1, &d->fbo);
    glNamedFramebufferTexture(d->fbo, GL_DEPTH_ATTACHMENT, d->depth, 0);
    if (glCheckNamedFramebufferStatus(d->fbo, GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { why = "no depth target"; return false; }
    d->depthProg = program({{GL_VERTEX_SHADER, kVert}, {GL_FRAGMENT_SHADER, kNothing}}, why);
    d->markProg = d->depthProg ? program({{GL_VERTEX_SHADER, kVert}, {GL_GEOMETRY_SHADER, kWiden}, {GL_FRAGMENT_SHADER, kMark}}, why) : 0;
    d->farProg = d->markProg ? program({{GL_COMPUTE_SHADER, kFar}}, why) : 0;
    if (!d->farProg) return false;
    if (const GLenum e = glGetError()) { why = "OpenGL error " + std::to_string(e) + " (graphics memory?)"; return false; }
    return true;
}

bool Gpu::run(const std::vector<Eye>& eyes, std::vector<std::vector<uint32_t>>& seenOut, std::vector<uint8_t>& farOut) {
    const size_t ne = std::min(eyes.size(), d->batch), items = std::max(1u, d->s.items);
    // all the batch's commands in one buffer each
    std::vector<Command> cmds;
    std::vector<uint32_t> per;   // placement, item
    struct Range { size_t first; GLsizei n; };
    std::vector<Range> ranges;   // per eye, per face: occ[3], test[3]
    for (size_t e = 0; e < ne; ++e) {
        uint32_t base[2][kWindings];
        for (int l = 0; l < 2; ++l)
            for (int w = 0; w < kWindings; ++w) {
                base[l][w] = (uint32_t)(per.size() / 2);
                for (const Draw& q : (l ? eyes[e].test : eyes[e].occ)[w]) { per.push_back(q.place); per.push_back(q.item); }
            }
        for (uint32_t f = 0; f < 6; ++f)
            for (int l = 0; l < 2; ++l)
                for (int w = 0; w < kWindings; ++w) {
                    const std::vector<Draw>& list = (l ? eyes[e].test : eyes[e].occ)[w];
                    const size_t first = cmds.size();
                    for (size_t k = 0; k < list.size(); ++k)
                        if (list[k].faces >> f & 1u)
                            cmds.push_back({list[k].indexCount, 1, list[k].firstIndex, list[k].baseVertex, base[l][w] + (uint32_t)k});
                    ranges.push_back({first, (GLsizei)(cmds.size() - first)});
                }
    }
    d->cmds.put(cmds.data(), cmds.size() * sizeof(Command));
    d->perDraw.put(per.data(), per.size() * 4);
    glVertexArrayVertexBuffer(d->vao, 1, d->perDraw.id, 0, 8);
    const uint32_t zero = 0;
    glClearNamedBufferData(d->seen, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
    glClearNamedBufferData(d->farBuf, GL_R32UI, GL_RED_INTEGER, GL_UNSIGNED_INT, &zero);
    glBindBuffer(GL_DRAW_INDIRECT_BUFFER, d->cmds.id);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, d->places);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, d->seen);
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 2, d->farBuf);
    glBindVertexArray(d->vao);
    glBindFramebuffer(GL_FRAMEBUFFER, d->fbo);
    glViewport(0, 0, d->s.res, d->s.res);
    glClipControl(GL_LOWER_LEFT, GL_ZERO_TO_ONE);
    glEnable(GL_DEPTH_TEST);
    glClearDepth(0.0);
    glCullFace(GL_BACK);
    // the six faces (occ.cpp View::build): forward, right, up
    static const float faces[6][9] = {{1, 0, 0, 0, -1, 0, 0, 0, 1},  {0, 1, 0, 1, 0, 0, 0, 0, 1},  {-1, 0, 0, 0, 1, 0, 0, 0, 1},
                                      {0, -1, 0, -1, 0, 0, 0, 0, 1}, {0, 0, 1, 0, -1, 0, -1, 0, 0}, {0, 0, -1, 0, -1, 0, 1, 0, 0}};
    auto draw = [&](const Range& r, int winding) {
        if (!r.n) return;
        if (winding == kTwoSided) glDisable(GL_CULL_FACE);
        else {
            glEnable(GL_CULL_FACE);
            glFrontFace((winding == kModelCulled ? d->s.modelSign : d->s.windSign) > 0 ? GL_CCW : GL_CW);
        }
        glMultiDrawElementsIndirect(GL_TRIANGLES, GL_UNSIGNED_INT, reinterpret_cast<const void*>(r.first * sizeof(Command)), r.n, 0);
    };
    for (size_t e = 0; e < ne; ++e) {
        const Eye& eye = eyes[e];
        for (size_t f = 0; f < 6; ++f) {
            const float* fc = faces[f];
            const float rot[9] = {fc[3], fc[4], fc[5], fc[6], fc[7], fc[8], fc[0], fc[1], fc[2]};   // right, up, forward
            glUseProgram(d->depthProg);
            glUniform3f(0, eye.pos[0], eye.pos[1], eye.pos[2]);
            glUniformMatrix3fv(1, 1, GL_FALSE, rot);
            glDepthMask(GL_TRUE);
            glDepthFunc(GL_GREATER);
            glClear(GL_DEPTH_BUFFER_BIT);
            for (int w = 0; w < kWindings; ++w) draw(ranges[e * 36 + f * 6 + w], w);
            glUseProgram(d->markProg);
            glUniform3f(0, eye.pos[0], eye.pos[1], eye.pos[2]);
            glUniformMatrix3fv(1, 1, GL_FALSE, rot);
            glUniform1ui(4, (GLuint)(e * items));
            glDepthMask(GL_FALSE);
            glDepthFunc(GL_GEQUAL);
            glUniform1f(5, 1.0f / (float)d->s.res);
            glEnable(GL_CLIP_DISTANCE0);
            for (int w = 0; w < kWindings; ++w) draw(ranges[e * 36 + f * 6 + 3 + w], w);
            glDisable(GL_CLIP_DISTANCE0);
            if (eye.farSinLim > -1.5f) {
                glBindFramebuffer(GL_FRAMEBUFFER, 0);
                glMemoryBarrier(GL_TEXTURE_FETCH_BARRIER_BIT | GL_FRAMEBUFFER_BARRIER_BIT);
                glUseProgram(d->farProg);
                glBindTextureUnit(0, d->depth);
                glUniformMatrix3fv(1, 1, GL_FALSE, rot);
                glUniform1ui(4, (GLuint)e);
                glUniform1f(5, d->s.farR);
                glUniform1f(6, eye.farSinLim);
                glDispatchCompute((GLuint)(d->s.res + 7) / 8, (GLuint)(d->s.res + 7) / 8, 1);
                glBindFramebuffer(GL_FRAMEBUFFER, d->fbo);
            }
        }
        glFlush();   // (short command lists: Windows resets a card that is busy too long with one)
    }
    glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT);
    std::vector<uint32_t> marks(ne * items), far_(ne);
    glGetNamedBufferSubData(d->seen, 0, (GLsizeiptr)(marks.size() * 4), marks.data());
    glGetNamedBufferSubData(d->farBuf, 0, (GLsizeiptr)(ne * 4), far_.data());
    if (glGetError() != GL_NO_ERROR) return false;
    seenOut.assign(ne, {});
    farOut.assign(ne, 0);
    for (size_t e = 0; e < ne; ++e) {
        for (uint32_t i = 0; i < d->s.items; ++i)
            if (marks[e * items + i]) seenOut[e].push_back(i);
        farOut[e] = eyes[e].farSinLim > -1.5f && far_[e];
    }
    return true;
}

}  // namespace occgpu
