// godrays.cpp — WoWVita: see godrays.hpp.
#include "godrays.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "fsr_blit_shbin.h"

#if defined(W3D_COMPAT)
extern "C" {
void compatAlphaMode(int mode);
int compatTargetTexture(C3D_RenderTarget* rt, C3D_Tex* out);
}
#endif

namespace godrays {
namespace {

struct Vert { float x, y, u0, v0, u1, v1, u2, v2, r, g, b, a; };

constexpr int kW = 256, kH = 128;          // the small buffers (the rays are soft: bilinear hides the size)
constexpr int kQuads = 16, kRing = 3;      // quads a frame (1 + 6 + 6 + 1 + 1), frames in flight

shaderProgram_s s_prog;
DVLB_s* s_dvlb = nullptr;
int s_uProj = -1;
Vert* s_v[kRing] = {};
int s_ring = 0;
C3D_Tex s_tex[2], s_disc;
C3D_RenderTarget* s_tgt[2] = {};
bool s_ok = false, s_discOk = false;
float s_shown = 0;   // the strength eased in and out (no pop when the sun comes out from behind a hill)

uint32_t morton8(uint32_t x, uint32_t y) {
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// where the sun is on the screen: u, v 0..1 (v up); false behind the camera
bool sunOnScreen(const Params& p, float* u, float* v) {
    const float f[3] = {cosf(p.pitch) * cosf(p.yaw), cosf(p.pitch) * sinf(p.yaw), sinf(p.pitch)};
    float r[3] = {f[1], -f[0], 0};   // f x up(z)
    const float rl = sqrtf(r[0] * r[0] + r[1] * r[1]);
    if (rl < 1e-4f) return false;
    r[0] /= rl; r[1] /= rl;
    const float up[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    const float* d = p.sunDir;
    const float vz = d[0] * f[0] + d[1] * f[1] + d[2] * f[2];
    if (vz < 0.05f) return false;
    const float vx = d[0] * r[0] + d[1] * r[1] + d[2] * r[2], vy = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
    const float t = tanf(30.0f * 3.14159265f / 180.0f);   // (the scene's 60 degree vertical field of view, 400:240)
    *u = 0.5f + 0.5f * (vx / vz) / (t * (400.0f / 240.0f));
    *v = 0.5f + 0.5f * (vy / vz) / t;
    return true;
}

Vert* quad(Vert* o, float x0, float y0, float x1, float y1, const float uv0[4], const float uv1[4], float r, float g, float b, float a) {
    const float xs[4] = {x0, x1, x1, x0}, ys[4] = {y0, y0, y1, y1};
    const float us[4] = {0, 1, 1, 0}, vs[4] = {0, 0, 1, 1};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; ++i) {
        const int k = idx[i];
        Vert& w = o[i];
        w.x = xs[k]; w.y = ys[k];
        w.u0 = uv0[0] + (uv0[2] - uv0[0]) * us[k];
        w.v0 = uv0[1] + (uv0[3] - uv0[1]) * vs[k];
        w.u1 = uv1[0] + (uv1[2] - uv1[0]) * us[k];
        w.v1 = uv1[1] + (uv1[3] - uv1[1]) * vs[k];
        w.u2 = w.u0; w.v2 = w.v0;
        w.r = r; w.g = g; w.b = b; w.a = a;
    }
    return o + 6;
}

void bindProgram(bool tilt) {
    C3D_BindProgram(&s_prog);
    C3D_AttrInfo* ai = C3D_GetAttrInfo();
    AttrInfo_Init(ai);
    AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 3, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 4, GPU_FLOAT, 4);
    C3D_Mtx proj;
    // positions 0..1, y up: a texture target as it is, the top screen through the tilt (as the UI and the old upscale draw it)
    if (tilt) Mtx_OrthoTilt(&proj, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, -1.0f, true);
    else Mtx_Ortho(&proj, 0.0f, 1.0f, 0.0f, 1.0f, 1.0f, -1.0f, true);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, s_uProj, &proj);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
}

void stagesReset(int from) {
    for (int i = from; i < 6; ++i) C3D_TexEnvInit(C3D_GetTexEnv(i));
}

// rgb = texture 0 * vertex colour (alpha 1)
void envCopy() {
    C3D_TexEnv* e = C3D_GetTexEnv(0);
    C3D_TexEnvInit(e);
    C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
    C3D_TexEnvSrc(e, C3D_Alpha, GPU_CONSTANT, GPU_CONSTANT, GPU_CONSTANT);
    C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
    C3D_TexEnvColor(e, 0xFFFFFFFFu);
    stagesReset(1);
}

}  // namespace

bool init() {
    if (s_dvlb) return s_ok;
    s_dvlb = DVLB_ParseFile((u32*)fsr_blit_shbin, fsr_blit_shbin_size);
    if (!s_dvlb) return false;
    shaderProgramInit(&s_prog);
    shaderProgramSetVsh(&s_prog, &s_dvlb->DVLE[0]);
    s_uProj = shaderInstanceGetUniformLocation(s_prog.vertexShader, "projection");
    for (Vert*& v : s_v) v = (Vert*)linearAlloc(sizeof(Vert) * 6 * kQuads);
    bool ok = s_uProj >= 0;
    for (Vert* v : s_v) ok = ok && v;
    for (int i = 0; i < 2 && ok; ++i) {
        ok = C3D_TexInit(&s_tex[i], kW, kH, GPU_RGBA8);
        if (!ok) break;
        C3D_TexSetFilter(&s_tex[i], GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&s_tex[i], GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        s_tgt[i] = C3D_RenderTargetCreateFromTex(&s_tex[i], GPU_TEXFACE_2D, 0, C3D_DEPTHTYPE(GPU_RB_DEPTH16));
        ok = s_tgt[i] != nullptr;
    }
    // the soft disc: white, alpha (1 - r)^2 - the falloff around the sun
    const int N = 64;
    if (ok && C3D_TexInit(&s_disc, N, N, GPU_RGBA8)) {
        uint32_t* px = (uint32_t*)s_disc.data;
        for (int y = 0; y < N; ++y)
            for (int x = 0; x < N; ++x) {
                const float dx = (x + 0.5f) / N * 2.0f - 1.0f, dy = (y + 0.5f) / N * 2.0f - 1.0f;
                const float r = std::min(1.0f, sqrtf(dx * dx + dy * dy));
                const float a = (1.0f - r) * (1.0f - r);
                const uint32_t A = (uint32_t)std::min(255.0f, a * 255.0f + 0.5f);
                const uint32_t tile = (uint32_t)((y / 8) * (N / 8) + x / 8);
                px[tile * 64 + morton8((uint32_t)x & 7, (uint32_t)y & 7)] = 0xFFFFFF00u | A;
            }
        C3D_TexFlush(&s_disc);
        C3D_TexSetFilter(&s_disc, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&s_disc, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        s_discOk = true;
    }
    s_ok = ok && s_discOk;
    return s_ok;
}

void shutdown() {
    for (int i = 0; i < 2; ++i) {
        if (s_tgt[i]) { C3D_RenderTargetDelete(s_tgt[i]); s_tgt[i] = nullptr; }
        if (s_tex[i].data) C3D_TexDelete(&s_tex[i]);
    }
    if (s_discOk) { C3D_TexDelete(&s_disc); s_discOk = false; }
    for (Vert*& v : s_v) { if (v) linearFree(v); v = nullptr; }
    if (s_dvlb) { shaderProgramFree(&s_prog); DVLB_Free(s_dvlb); s_dvlb = nullptr; }
    s_ok = false;
}

bool wanted(const Params& p) {
#if defined(W3D_COMPAT)
    if (!s_ok || (!p.glare && !p.rays) || p.strength <= 0.01f) { s_shown = 0; return false; }
    float u, v;
    if (!sunOnScreen(p, &u, &v)) return false;
    return u > -0.35f && u < 1.35f && v > -0.35f && v < 1.35f;   // (rays reach in from a sun just off the screen)
#else
    (void)p;
    return false;
#endif
}

void draw(C3D_RenderTarget* screen, const Params& p) {
#if defined(W3D_COMPAT)
    float su, sv;
    if (!screen || !wanted(p) || !sunOnScreen(p, &su, &sv)) { s_shown = std::max(0.0f, s_shown - 0.08f); return; }
    // ease in and out (about half a second at 30 fps)
    s_shown += std::clamp(p.strength - s_shown, -0.07f, 0.07f);
    if (s_shown < 0.01f) return;
    C3D_Tex scr;
    if (!compatTargetTexture(screen, &scr)) return;
    compatAlphaMode(0);
    Vert* base = s_v[s_ring];
    s_ring = (s_ring + 1) % kRing;
    Vert* o = base;
    const float full[4] = {0, 0, 1, 1};
    // pass 1: the sky mask times a disc around the sun (radius 0.55 of the screen's height, wider on the long side), the sun's colour
    const float rv = 0.55f, ru = rv * (240.0f / 400.0f);
    const float disc[4] = {(0 - su) / (2 * ru) + 0.5f, (0 - sv) / (2 * rv) + 0.5f, (1 - su) / (2 * ru) + 0.5f, (1 - sv) / (2 * rv) + 0.5f};
    o = quad(o, 0, 0, 1, 1, full, disc, p.color[0], p.color[1], p.color[2], 1);
    // passes 2 and 3: six copies scaled about the sun - the quad stays put, its texture coordinates shrink towards the sun
    const float w6[6] = {0.26f, 0.21f, 0.17f, 0.14f, 0.12f, 0.10f};
    auto zoom = [&](float step) {
        for (int i = 0; i < 6; ++i) {
            const float s = 1.0f + step * (float)i;
            const float uv[4] = {su + (0 - su) / s, sv + (0 - sv) / s, su + (1 - su) / s, sv + (1 - sv) / s};
            o = quad(o, 0, 0, 1, 1, uv, uv, w6[i], w6[i], w6[i], 1);
        }
    };
    zoom(0.035f);
    zoom(0.21f);
    // the composite and the glare (the glare's texture 1: the disc on the screen; texture 0: the mask at the sun, one texel for all)
    const float k = s_shown;
    o = quad(o, 0, 0, 1, 1, full, full, 0.6f * k, 0.6f * k, 0.6f * k, 1);
    const float gv = 0.32f, gu = gv * (240.0f / 400.0f);
    const float at[4] = {su, sv, su, sv};
    const float gdisc[4] = {(0 - su) / (2 * gu) + 0.5f, (0 - sv) / (2 * gv) + 0.5f, (1 - su) / (2 * gu) + 0.5f, (1 - sv) / (2 * gv) + 0.5f};
    o = quad(o, 0, 0, 1, 1, at, gdisc, 0.45f * k, 0.45f * k, 0.45f * k, 1);
    GSPGPU_FlushDataCache(base, sizeof(Vert) * (size_t)(o - base));

    C3D_BufInfo* bi = C3D_GetBufInfo();
    BufInfo_Init(bi);
    BufInfo_Add(bi, base, sizeof(Vert), 5, 0x43210);
    int q = 0;   // the quad being drawn

    // pass 1 -> A
    C3D_RenderTargetClear(s_tgt[0], C3D_CLEAR_ALL, 0x000000FF, 0);
    C3D_FrameDrawOn(s_tgt[0]);
    bindProgram(false);
    {
        C3D_TexEnv* e = C3D_GetTexEnv(0);   // rgb = mask (screen alpha) * disc alpha
        C3D_TexEnvInit(e);
        C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_TEXTURE1, GPU_PRIMARY_COLOR);
        C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_COLOR);
        C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
        C3D_TexEnvSrc(e, C3D_Alpha, GPU_CONSTANT, GPU_CONSTANT, GPU_CONSTANT);
        C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
        C3D_TexEnvColor(e, 0xFFFFFFFFu);
        e = C3D_GetTexEnv(1);                // * the sun's colour
        C3D_TexEnvInit(e);
        C3D_TexEnvSrc(e, C3D_RGB, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
        C3D_TexEnvSrc(e, C3D_Alpha, GPU_PREVIOUS, GPU_PREVIOUS, GPU_PREVIOUS);
        C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
        stagesReset(2);
    }
    C3D_TexBind(0, &scr);
    C3D_TexBind(1, &s_disc);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    C3D_DrawArrays(GPU_TRIANGLES, 6 * q++, 6);
    if (p.rays) {
        // pass 2: A -> B, pass 3: B -> A (added up)
        envCopy();
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ONE, GPU_ZERO);
        for (int pass = 0; pass < 2; ++pass) {
            C3D_RenderTarget* dst = s_tgt[pass == 0 ? 1 : 0];
            C3D_RenderTargetClear(dst, C3D_CLEAR_ALL, 0x000000FF, 0);
            C3D_FrameDrawOn(dst);
            bindProgram(false);
            C3D_TexBind(0, &s_tex[pass == 0 ? 0 : 1]);
            for (int i = 0; i < 6; ++i) C3D_DrawArrays(GPU_TRIANGLES, 6 * q++, 6);
        }
    } else {
        q += 12;
    }
    // onto the screen, added
    C3D_FrameDrawOn(screen);
    bindProgram(true);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE);
    envCopy();
    C3D_TexBind(0, &s_tex[0]);
    if (p.rays) C3D_DrawArrays(GPU_TRIANGLES, 6 * q, 6);
    ++q;
    if (p.glare) {
        C3D_TexEnv* e = C3D_GetTexEnv(0);   // rgb = the mask at the sun * the disc on the screen * strength
        C3D_TexEnvInit(e);
        C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_TEXTURE1, GPU_PRIMARY_COLOR);
        C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_COLOR);
        C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
        C3D_TexEnvSrc(e, C3D_Alpha, GPU_CONSTANT, GPU_CONSTANT, GPU_CONSTANT);
        C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
        C3D_TexEnvColor(e, 0xFFFFFFFFu);
        e = C3D_GetTexEnv(1);
        C3D_TexEnvInit(e);
        C3D_TexEnvSrc(e, C3D_RGB, GPU_PREVIOUS, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
        C3D_TexEnvSrc(e, C3D_Alpha, GPU_PREVIOUS, GPU_PREVIOUS, GPU_PREVIOUS);
        C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
        stagesReset(2);
        C3D_TexBind(0, &s_tex[0]);
        C3D_TexBind(1, &s_disc);
        C3D_DrawArrays(GPU_TRIANGLES, 6 * q, 6);
    }
    // what the HUD expects
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ZERO);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
#else
    (void)screen;
    (void)p;
#endif
}

}  // namespace godrays
