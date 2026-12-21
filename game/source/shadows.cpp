// shadows.cpp — WoWVita: see shadows.hpp.
#include "shadows.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "world.h"
#include "spatial_visits.hpp"
#include "fsr_blit_shbin.h"

namespace shadows {
namespace {

struct Vert { float x, y, u0, v0, u1, v1, u2, v2, r, g, b, a; };

constexpr int kMaxQuads = 1200, kRing = 3;
constexpr int kTexMax = 512;

shaderProgram_s s_prog;
DVLB_s* s_dvlb = nullptr;
int s_uProj = -1;
Vert* s_v[kRing] = {};
int s_ring = 0;
C3D_Tex s_tex[2];                    // 256 and 512 (one used at a time)
C3D_RenderTarget* s_tgt[2] = {};
C3D_Tex s_disc, s_canopy;
bool s_ok = false, s_active = false;
int s_cur = 0;
float s_origin[2] = {0, 0}, s_size = 160, s_k = 0;
Stats s_stats;

uint32_t morton8(uint32_t x, uint32_t y) {
    return (x & 1) | ((y & 1) << 1) | ((x & 2) << 1) | ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

// a white texture whose alpha is f(x, y) in -1..1, PICA tiled
bool makeAlpha(C3D_Tex* t, int n, float (*f)(float, float)) {
    if (!C3D_TexInit(t, (u16)n, (u16)n, GPU_RGBA8)) return false;
    uint32_t* px = (uint32_t*)t->data;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float a = std::clamp(f((x + 0.5f) / n * 2.0f - 1.0f, (y + 0.5f) / n * 2.0f - 1.0f), 0.0f, 1.0f);
            const uint32_t A = (uint32_t)(a * 255.0f + 0.5f);
            const uint32_t tile = (uint32_t)((y / 8) * (n / 8) + x / 8);
            px[tile * 64 + morton8((uint32_t)x & 7, (uint32_t)y & 7)] = 0xFFFFFF00u | A;
        }
    C3D_TexFlush(t);
    C3D_TexSetFilter(t, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    return true;
}

float discAlpha(float x, float y) {   // soft-edged disc: full to 0.55, gone at 1
    const float r = std::sqrt(x * x + y * y);
    const float t = std::clamp((r - 0.55f) / 0.45f, 0.0f, 1.0f);
    return 1.0f - t * t * (3.0f - 2.0f * t);
}

float canopyAlpha(float x, float y) {   // a leafy blot: a disc broken up by fixed lumps, a few holes inside
    float a = 0;
    static const float lumps[9][3] = {{0, 0, 0.62f}, {0.38f, 0.12f, 0.42f}, {-0.36f, 0.2f, 0.4f}, {0.1f, -0.42f, 0.38f}, {-0.2f, -0.35f, 0.36f},
                                      {0.3f, 0.42f, 0.3f}, {-0.45f, -0.08f, 0.3f}, {0.5f, -0.25f, 0.28f}, {-0.1f, 0.5f, 0.3f}};
    for (const auto& l : lumps) {
        const float dx = x - l[0], dy = y - l[1], r = std::sqrt(dx * dx + dy * dy) / l[2];
        a = std::max(a, 1.0f - std::clamp((r - 0.6f) / 0.4f, 0.0f, 1.0f));
    }
    const float holes = 0.5f + 0.5f * std::sin(x * 13.0f + 1.3f) * std::sin(y * 11.0f + 0.7f);
    return a * (0.72f + 0.28f * holes);
}

Vert* quad(Vert* o, const float c[4][2], float r, float g, float b, float a) {
    static const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; ++i) {
        const int k = idx[i];
        Vert& w = o[i];
        w.x = c[k][0]; w.y = c[k][1];
        w.u0 = w.u1 = w.u2 = uv[k][0];
        w.v0 = w.v1 = w.v2 = uv[k][1];
        w.r = r; w.g = g; w.b = b; w.a = a;
    }
    return o + 6;
}

// a quad centred at (cx, cy) in mask units: 'along' (unit, mask space) with half-length la, across it half-width lw
void oriented(float out[4][2], float cx, float cy, float ax, float ay, float la, float lw) {
    const float px = -ay, py = ax;
    const float c[4][2] = {{-la, -lw}, {la, -lw}, {la, lw}, {-la, lw}};
    for (int i = 0; i < 4; ++i) {
        out[i][0] = cx + ax * c[i][0] + px * c[i][1];
        out[i][1] = cy + ay * c[i][0] + py * c[i][1];
    }
}

bool isTree(const Model* m, float scale, float* height, float* radius, float* cz) {
    if (!m || m->building || !m->h || !m->subs || !m->drawable) return false;
    if (!m->cutout) return false;
    const float h = (m->h->bmax[2] - m->h->bmin[2]) * scale;
    if (h < 2.5f) return false;   // (grass, bushes: no shadow of their own)
    const float rx = (m->h->bmax[0] - m->h->bmin[0]) * 0.5f * scale, ry = (m->h->bmax[1] - m->h->bmin[1]) * 0.5f * scale;
    *height = h;
    *radius = std::min(std::max(rx, ry) * 0.8f, h * 0.6f);
    *cz = m->h->bmin[2] * scale + h * 0.66f;   // (the crown's middle, above the feet)
    return true;
}

}  // namespace

bool init() {
    if (s_dvlb) return s_ok;
    s_dvlb = DVLB_ParseFile((u32*)fsr_blit_shbin, fsr_blit_shbin_size);
    if (!s_dvlb) return false;
    shaderProgramInit(&s_prog);
    shaderProgramSetVsh(&s_prog, &s_dvlb->DVLE[0]);
    s_uProj = shaderInstanceGetUniformLocation(s_prog.vertexShader, "projection");
    bool ok = s_uProj >= 0;
    for (Vert*& v : s_v) { v = (Vert*)linearAlloc(sizeof(Vert) * 6 * kMaxQuads); ok = ok && v; }
    const int sizes[2] = {256, kTexMax};
    for (int i = 0; i < 2 && ok; ++i) {
        ok = C3D_TexInit(&s_tex[i], (u16)sizes[i], (u16)sizes[i], GPU_RGBA8);
        if (!ok) break;
        C3D_TexSetFilter(&s_tex[i], GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&s_tex[i], GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        s_tgt[i] = C3D_RenderTargetCreateFromTex(&s_tex[i], GPU_TEXFACE_2D, 0, C3D_DEPTHTYPE(GPU_RB_DEPTH16));
        ok = s_tgt[i] != nullptr;
    }
    ok = ok && makeAlpha(&s_disc, 32, discAlpha) && makeAlpha(&s_canopy, 64, canopyAlpha);
    s_ok = ok;
    return ok;
}

void shutdown() {
    for (int i = 0; i < 2; ++i) {
        if (s_tgt[i]) { C3D_RenderTargetDelete(s_tgt[i]); s_tgt[i] = nullptr; }
        if (s_tex[i].data) C3D_TexDelete(&s_tex[i]);
    }
    if (s_disc.data) C3D_TexDelete(&s_disc);
    if (s_canopy.data) C3D_TexDelete(&s_canopy);
    for (Vert*& v : s_v) { if (v) linearFree(v); v = nullptr; }
    if (s_dvlb) { shaderProgramFree(&s_prog); DVLB_Free(s_dvlb); s_dvlb = nullptr; }
    s_ok = s_active = false;
}

bool active() { return s_active; }
C3D_Tex* texture() { return &s_tex[s_cur]; }
void square(float origin[2], float* size) { origin[0] = s_origin[0]; origin[1] = s_origin[1]; *size = s_size; }
float strength() { return s_k; }
Stats& stats() { return s_stats; }

void build(int level, const Camera& cam, const Sun& sun, const std::vector<CreatureInstance>& units) {
    s_active = false;
    s_stats = Stats();
    if (!s_ok || level <= 0) return;
    const bool sunUp = sun.k >= 0.02f && sun.dir[2] >= 0.03f;   // (the trees' shadows need the sun; the units' discs do not)
    // the mask: Low 256 over 64 yd (units only), Medium 256 over 160, High 512 over 220
    s_cur = level >= 3 ? 1 : 0;
    const int texels = level >= 3 ? kTexMax : 256;
    s_size = level >= 3 ? 220.0f : level == 2 ? 160.0f : 64.0f;
    const float texel = s_size / (float)texels;
    // snapped to whole texels around the camera (no swimming as it moves)
    s_origin[0] = std::floor((cam.pos[0] - s_size * 0.5f) / texel) * texel;
    s_origin[1] = std::floor((cam.pos[1] - s_size * 0.5f) / texel) * texel;
    // the darkness is in the mask itself (units: a fixed disc; trees: as strong as the sun), the overlay takes it whole
    s_k = 1.0f;
    s_stats.size = s_size;
    // the sun: its ground direction (away from it) and how far shadows reach (1 / tan elevation, capped at about 12 degrees)
    float lx = sun.dir[0], ly = sun.dir[1];
    const float lxy = std::sqrt(lx * lx + ly * ly);
    const float lz = std::max(sun.dir[2], 0.2f);
    if (lxy > 1e-4f) { lx /= lxy; ly /= lxy; } else { lx = 1; ly = 0; }
    const float reach = std::min(lxy / lz, 4.7f);       // horizontal yards per yard of height
    const float stretch = std::min(1.0f / lz, 4.8f);    // 1 / sin(elevation)
    const float half = s_size * 0.5f, cx = cam.pos[0], cy = cam.pos[1];
    auto edgeFade = [&](float x, float y) {   // casters fade out over the mask's outer 18%
        const float d = std::max(std::fabs(x - cx), std::fabs(y - cy)) / half;
        return std::clamp((1.0f - d) / 0.18f, 0.0f, 1.0f);
    };

    Vert* base = s_v[s_ring];
    s_ring = (s_ring + 1) % kRing;
    Vert* o = base;
    int nDisc = 0, nCanopy = 0;
    // pass A: discs (units and trunks) - one texture; pass B: the crowns
    static std::vector<Vert> crowns;
    crowns.clear();
    crowns.reserve(6 * 300);
    auto room = [&](int extra) { return (o - base) / 6 + (int)crowns.size() / 6 + extra <= kMaxQuads; };
    // units: a round dark disc straight under the feet (a blob shadow, as the original had) - not moved by the sun, there by
    // day and night alike
    for (const CreatureInstance& u : units) {
        if (!room(1)) break;
        const float s = std::clamp(u.scale, 0.3f, 6.0f);
        const float x = u.pos[0], y = u.pos[1];
        if (std::fabs(x - cx) > half || std::fabs(y - cy) > half) continue;
        const float f = edgeFade(x, y) * std::clamp(u.fade, 0.0f, 1.0f);
        if (f < 0.02f) continue;
        const float r = 0.6f * s;
        float q[4][2];
        oriented(q, x - s_origin[0], y - s_origin[1], 1.0f, 0.0f, r, r);
        o = quad(o, q, 0.5f * f, 0, 0, 1);
        ++nDisc;
        ++s_stats.units;
    }
    // trees: the crown's blot moved away from the sun by its height and stretched, the trunk from the foot to under the crown
    if (level >= 2 && sunUp) {
        for (Tile* t : streamerReadyTiles()) {
            if (!room(2)) break;
            auto caster = [&](const Instance& in) {
                if (!room(2)) return false;
                const float x = in.pos[0], y = in.pos[1];
                if (std::fabs(x - cx) > half + 10.0f || std::fabs(y - cy) > half + 10.0f) return true;
                float h, r, cz;
                if (!isTree(in.model, in.scale, &h, &r, &cz)) return true;
                const float f = edgeFade(x, y) * std::min(1.0f, sun.k);   // (as strong as the sun)
                if (f < 0.02f) return true;
                const float mx = x - s_origin[0], my = y - s_origin[1];
                const float off = reach * cz;
                float q[4][2];
                // the crown (a fixed turn per tree, from its position, so neighbours do not look alike)
                const float ang = std::fmod(std::fabs(x * 0.37f + y * 0.61f), 6.2832f);
                const float ca = std::cos(ang), sa = std::sin(ang);
                float along[2] = {-lx, -ly};
                oriented(q, mx - lx * off, my - ly * off, along[0], along[1], r * stretch, r);
                // turn the blot's texture coordinates, not the quad (the quad stays along the sun)
                Vert tmp[6];
                quad(tmp, q, 0.8f * f, 0, 0, 1);
                for (Vert& v : tmp) {
                    const float u = v.u0 - 0.5f, w = v.v0 - 0.5f;
                    v.u0 = v.u1 = v.u2 = 0.5f + u * ca - w * sa;
                    v.v0 = v.v1 = v.v2 = 0.5f + u * sa + w * ca;
                }
                crowns.insert(crowns.end(), tmp, tmp + 6);
                ++nCanopy;
                // the trunk: a thin strip from the foot to the crown's shadow
                const float tl = off * 0.5f, tw = std::max(0.12f, r * 0.09f);
                if (tl > 0.2f) {
                    oriented(q, mx - lx * tl, my - ly * tl, -lx, -ly, tl, tw);
                    o = quad(o, q, 0.7f * f, 0, 0, 1);
                    ++nDisc;
                }
                ++s_stats.trees;
                return true;
            };
            if (t->complete) {
                for (auto i : t->lists.trees) if (!caster(t->instances[i])) break;
            } else spatial::shadowCandidates(*t,cx,cy,half+10.0f,caster);
        }
    }
    const int crownStart = (int)(o - base);
    if (!crowns.empty()) { std::memcpy(o, crowns.data(), crowns.size() * sizeof(Vert)); o += crowns.size(); }
    s_stats.quads = nDisc + nCanopy;
    GSPGPU_FlushDataCache(base, sizeof(Vert) * (size_t)(o - base));

    // draw: cleared white, each caster MIN (1 - alpha * darkness)
    C3D_RenderTargetClear(s_tgt[s_cur], C3D_CLEAR_ALL, 0xFFFFFFFF, 0);
    C3D_FrameDrawOn(s_tgt[s_cur]);
    C3D_BindProgram(&s_prog);
    C3D_AttrInfo* ai = C3D_GetAttrInfo();
    AttrInfo_Init(ai);
    AttrInfo_AddLoader(ai, 0, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 2, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 3, GPU_FLOAT, 2);
    AttrInfo_AddLoader(ai, 4, GPU_FLOAT, 4);
    C3D_BufInfo* bi = C3D_GetBufInfo();
    BufInfo_Init(bi);
    BufInfo_Add(bi, base, sizeof(Vert), 5, 0x43210);
    C3D_Mtx proj;
    Mtx_Ortho(&proj, 0.0f, s_size, 0.0f, s_size, 1.0f, -1.0f, true);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, s_uProj, &proj);
    C3D_TexEnv* e = C3D_GetTexEnv(0);   // alpha * darkness (vertex red)
    C3D_TexEnvInit(e);
    C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
    C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_R, GPU_TEVOP_RGB_SRC_COLOR);
    C3D_TexEnvFunc(e, C3D_RGB, GPU_MODULATE);
    C3D_TexEnvSrc(e, C3D_Alpha, GPU_CONSTANT, GPU_CONSTANT, GPU_CONSTANT);
    C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
    C3D_TexEnvColor(e, 0xFFFFFFFFu);
    e = C3D_GetTexEnv(1);               // 1 - that
    C3D_TexEnvInit(e);
    C3D_TexEnvSrc(e, C3D_RGB, GPU_PREVIOUS, GPU_PREVIOUS, GPU_PREVIOUS);
    C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_ONE_MINUS_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR, GPU_TEVOP_RGB_SRC_COLOR);
    C3D_TexEnvFunc(e, C3D_RGB, GPU_REPLACE);
    C3D_TexEnvSrc(e, C3D_Alpha, GPU_PREVIOUS, GPU_PREVIOUS, GPU_PREVIOUS);
    C3D_TexEnvFunc(e, C3D_Alpha, GPU_REPLACE);
    for (int i = 2; i < 6; ++i) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_AlphaBlend(GPU_BLEND_MIN, GPU_BLEND_ADD, GPU_ONE, GPU_ONE, GPU_ZERO, GPU_ONE);
    if (crownStart > 0) {
        C3D_TexBind(0, &s_disc);
        C3D_DrawArrays(GPU_TRIANGLES, 0, crownStart);
    }
    const int total = (int)(o - base);
    if (total > crownStart) {
        C3D_TexBind(0, &s_canopy);
        C3D_DrawArrays(GPU_TRIANGLES, crownStart, total - crownStart);
    }
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL);
    s_active = true;
}

}  // namespace shadows
