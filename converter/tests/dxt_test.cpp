// WoWVita: the Vita packs' DXT textures - a DXT BLP's blocks are kept as they are (size cap = dropped levels), other
// images are encoded to DXT1 / DXT5 and decode back close to the source, DXT3/5 without wanted alpha are not kept.
#include "conv.h"
#include "stb_dxt.h"
#include "w3d_dxt.h"

#include <cmath>
#include <cstdio>
#include <cstring>

using namespace w3d;

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static Image pattern(int w, int h, bool alpha) {
    Image im;
    im.w = w;
    im.h = h;
    im.rgba.resize((size_t)w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &im.rgba[((size_t)y * w + x) * 4];
            p[0] = (uint8_t)(x * 255 / (w - 1));
            p[1] = (uint8_t)(y * 255 / (h - 1));
            p[2] = (uint8_t)(((x / 8 + y / 8) & 1) ? 200 : 40);
            p[3] = alpha ? (uint8_t)((x / 4 + y / 4) & 1 ? 255 : 0) : 255;
        }
    return im;
}

// A BLP2 with DXT blocks (compression 2; alphaType 0 DXT1 / 1 DXT3 / 7 DXT5) and every mip down to 1x1.
static std::vector<uint8_t> makeBlp(int w, int h, int kind, std::vector<std::vector<uint8_t>>& levels) {
    std::vector<uint8_t> f(1172, 0);
    std::memcpy(f.data(), "BLP2", 4);
    uint32_t type = 1;
    std::memcpy(&f[4], &type, 4);
    f[8] = 2;                                          // DXTC
    f[9] = kind == 0 ? 0 : 8;                          // alpha depth
    f[10] = kind == 0 ? 0 : kind == 1 ? 1 : 7;         // alpha type: DXT1 / DXT3 / DXT5
    f[11] = 1;                                         // mips
    uint32_t W = (uint32_t)w, H = (uint32_t)h;
    std::memcpy(&f[12], &W, 4);
    std::memcpy(&f[16], &H, 4);
    Image im = pattern(w, h, kind != 0);
    for (int l = 0; l < 16; ++l) {
        const int lw = std::max(1, w >> l), lh = std::max(1, h >> l);
        Image lv = resizeImage(im, lw, lh);
        std::vector<uint8_t> blocks;
        for (int by = 0; by < lh; by += 4)
            for (int bx = 0; bx < lw; bx += 4) {
                uint8_t src[64], dst[16];
                for (int y = 0; y < 4; ++y)
                    for (int x = 0; x < 4; ++x)
                        std::memcpy(src + (y * 4 + x) * 4, &lv.rgba[((size_t)std::min(by + y, lh - 1) * lw + std::min(bx + x, lw - 1)) * 4], 4);
                stb_compress_dxt_block(dst, src, kind == 2 ? 1 : 0, 0);
                if (kind == 1) {   // DXT3: explicit 4-bit alpha, then the colour block
                    uint8_t a[8] = {};
                    for (int i = 0; i < 16; ++i) a[i / 2] |= (uint8_t)((src[i * 4 + 3] >> 4) << ((i & 1) * 4));
                    blocks.insert(blocks.end(), a, a + 8);
                    stb_compress_dxt_block(dst, src, 0, 0);
                    blocks.insert(blocks.end(), dst, dst + 8);
                } else {
                    blocks.insert(blocks.end(), dst, dst + (kind == 2 ? 16 : 8));
                }
            }
        const uint32_t off = (uint32_t)f.size(), size = (uint32_t)blocks.size();
        std::memcpy(&f[20 + l * 4], &off, 4);
        std::memcpy(&f[84 + l * 4], &size, 4);
        f.insert(f.end(), blocks.begin(), blocks.end());
        levels.push_back(blocks);
        if (lw == 1 && lh == 1) break;
    }
    return f;
}

static W3dTexHeader head(const std::vector<uint8_t>& blob) {
    W3dTexHeader t{};
    if (blob.size() >= W3D_TEX_DATA_OFFSET) std::memcpy(&t, blob.data(), sizeof t);
    return t;
}

static double psnr(const Image& a, const uint8_t* b) {
    double se = 0;
    const size_t n = (size_t)a.w * a.h;
    for (size_t i = 0; i < n; ++i)
        for (int c = 0; c < 3; ++c) { const double d = a.rgba[i * 4 + c] - b[i * 4 + c]; se += d * d; }
    se /= n * 3;
    return se <= 0 ? 99 : 10 * std::log10(255.0 * 255.0 / se);
}

int main() {
    {   // DXT1 BLP 256x128 under a 128 cap: level 1 on, blocks identical, down to 8 on the short side
        std::vector<std::vector<uint8_t>> lv;
        const std::vector<uint8_t> blp = makeBlp(256, 128, 0, lv);
        const std::vector<uint8_t> b = passthroughDxt(blp, 128, false);
        const W3dTexHeader t = head(b);
        CHECK(!b.empty() && t.format == W3D_TEX_DXT1, "DXT1 kept (format %u)", t.format);
        CHECK(t.width == 128 && t.height == 64, "size cap drops level 0 (%ux%u)", t.width, t.height);
        CHECK(t.mipCount == 4, "128x64 .. 16x8: 4 levels (%u)", t.mipCount);
        CHECK(t.flags == 0, "no alpha flag");
        size_t off = W3D_TEX_DATA_OFFSET;
        bool same = true;
        uint32_t total = 0;
        for (int l = 1; l <= 4; ++l) {
            same = same && b.size() >= off + lv[l].size() && std::memcmp(&b[off], lv[l].data(), lv[l].size()) == 0;
            off += lv[l].size();
            total += (uint32_t)lv[l].size();
        }
        CHECK(same, "the BLP's own blocks, untouched");
        CHECK(t.dataSize == total && b.size() == W3D_TEX_DATA_OFFSET + total, "dataSize %u", t.dataSize);
        uint32_t need = 0;
        for (uint32_t l = 0, w = t.width, h = t.height; l < t.mipCount; ++l, w >>= 1, h >>= 1) need += w3d_tex_level_size(w, h, t.format);
        CHECK(need == t.dataSize, "level sizes match the client's arithmetic");
    }
    {   // DXT5 with alpha wanted: kept; without: not (re-encoded as DXT1 by the caller)
        std::vector<std::vector<uint8_t>> lv;
        const std::vector<uint8_t> blp = makeBlp(64, 64, 2, lv);
        const W3dTexHeader t = head(passthroughDxt(blp, 256, true));
        CHECK(t.format == W3D_TEX_DXT5 && t.flags == W3D_TEXF_HAS_ALPHA && t.mipCount == 4, "DXT5 kept with alpha (%u %u %u)", t.format, t.flags, t.mipCount);
        CHECK(passthroughDxt(blp, 256, false).empty(), "DXT5 without wanted alpha is not kept");
    }
    {   // DXT3 kept and decodes to its alpha
        std::vector<std::vector<uint8_t>> lv;
        const std::vector<uint8_t> blp = makeBlp(32, 32, 1, lv);
        const std::vector<uint8_t> b = passthroughDxt(blp, 256, true);
        const W3dTexHeader t = head(b);
        CHECK(t.format == W3D_TEX_DXT3 && t.mipCount == 3, "DXT3 kept (%u, %u levels)", t.format, t.mipCount);
        std::vector<uint8_t> rgba(32 * 32 * 4);
        w3d_dxt_decode(&b[W3D_TEX_DATA_OFFSET], 32, 32, t.format, rgba.data());
        CHECK(rgba[3] == 0 && rgba[4 * 4 + 3] == 255, "explicit alpha (%u %u)", rgba[3], rgba[19]);
    }
    {   // too small after the cap, or not a power of two: not kept
        std::vector<std::vector<uint8_t>> lv;
        CHECK(passthroughDxt(makeBlp(64, 8, 0, lv), 32, false).empty(), "8 px short side halved: not kept");
        lv.clear();
        std::vector<uint8_t> blp = makeBlp(64, 64, 0, lv);
        uint32_t w = 48;
        std::memcpy(&blp[12], &w, 4);
        CHECK(passthroughDxt(blp, 256, false).empty(), "not a power of two: not kept");
        CHECK(passthroughDxt(std::vector<uint8_t>(10, 0), 256, false).empty(), "not a BLP");
    }
    {   // encoding: an opaque image -> DXT1, with alpha -> DXT5; decodes back close to the source
        const Image im = pattern(64, 64, false);
        const std::vector<uint8_t> b = encodeTexture(im, 256, W3D_TEX_DXT1, true);
        const W3dTexHeader t = head(b);
        CHECK(t.format == W3D_TEX_DXT1 && t.mipCount == 4 && t.flags == 0, "opaque -> DXT1 (%u, %u)", t.format, t.mipCount);
        std::vector<uint8_t> rgba(64 * 64 * 4);
        w3d_dxt_decode(&b[W3D_TEX_DATA_OFFSET], 64, 64, t.format, rgba.data());
        const double p = psnr(im, rgba.data());
        CHECK(p > 30, "DXT1 PSNR %.1f dB", p);
        const Image ia = pattern(64, 64, true);
        const std::vector<uint8_t> ba = encodeTexture(ia, 256, W3D_TEX_DXT1, true);
        const W3dTexHeader ta = head(ba);
        CHECK(ta.format == W3D_TEX_DXT5 && ta.flags == W3D_TEXF_HAS_ALPHA, "alpha -> DXT5 (%u)", ta.format);
        w3d_dxt_decode(&ba[W3D_TEX_DATA_OFFSET], 64, 64, ta.format, rgba.data());
        CHECK(rgba[3] < 16 && rgba[4 * 4 + 3] > 240, "DXT5 alpha decodes (%u %u)", rgba[3], rgba[19]);
        CHECK(head(encodeTexture(ia, 256, W3D_TEX_DXT1, false)).format == W3D_TEX_DXT1, "alpha not wanted -> DXT1");
        uint32_t need = 0;
        for (uint32_t l = 0, w = ta.width, h = ta.height; l < ta.mipCount; ++l, w >>= 1, h >>= 1) need += w3d_tex_level_size(w, h, ta.format);
        CHECK(need == ta.dataSize, "encoded level sizes match");
    }
    std::printf("DXT: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
