// w3d_dxt.h — S3TC (DXT1 / DXT3 / DXT5) block decoding to RGBA8, for the PC tools (previews, the horizon's colours,
// tests). The Vita samples these blocks on its GPU; nothing here runs in the game. Blocks are stored in rows of 4x4,
// top row first (w3d_format.h W3D_TEX_DXT*).
#pragma once
#include <stdint.h>
#include <string.h>

static inline void w3d_dxt_rgb565(uint16_t c, uint8_t* o) {
    o[0] = (uint8_t)(((c >> 11) & 31) * 255 / 31);
    o[1] = (uint8_t)(((c >> 5) & 63) * 255 / 63);
    o[2] = (uint8_t)((c & 31) * 255 / 31);
}

// One 8-byte colour block -> 16 RGBA texels (out[(y*4+x)*4]); dxt1 = punch-through alpha allowed (DXT1 only).
static inline void w3d_dxt_color_block(const uint8_t* b, int dxt1, uint8_t* out) {
    const uint16_t c0 = (uint16_t)(b[0] | (b[1] << 8)), c1 = (uint16_t)(b[2] | (b[3] << 8));
    uint8_t pal[4][4];
    w3d_dxt_rgb565(c0, pal[0]);
    w3d_dxt_rgb565(c1, pal[1]);
    pal[0][3] = pal[1][3] = pal[2][3] = pal[3][3] = 255;
    if (c0 > c1 || !dxt1) {
        for (int k = 0; k < 3; ++k) {
            pal[2][k] = (uint8_t)((2 * pal[0][k] + pal[1][k]) / 3);
            pal[3][k] = (uint8_t)((pal[0][k] + 2 * pal[1][k]) / 3);
        }
    } else {
        for (int k = 0; k < 3; ++k) {
            pal[2][k] = (uint8_t)((pal[0][k] + pal[1][k]) / 2);
            pal[3][k] = 0;
        }
        pal[3][3] = 0;
    }
    const uint32_t bits = (uint32_t)b[4] | ((uint32_t)b[5] << 8) | ((uint32_t)b[6] << 16) | ((uint32_t)b[7] << 24);
    for (int i = 0; i < 16; ++i) memcpy(out + i * 4, pal[(bits >> (2 * i)) & 3], 4);
}

// fmt: 8 DXT1, 9 DXT3, 10 DXT5 (W3dTexFormat). rgba: w*h*4 bytes. w, h multiples of 4.
static inline void w3d_dxt_decode(const uint8_t* src, int w, int h, uint8_t fmt, uint8_t* rgba) {
    const int bytes = fmt == 8 ? 8 : 16;
    uint8_t px[64];
    for (int by = 0; by < h; by += 4)
        for (int bx = 0; bx < w; bx += 4, src += bytes) {
            if (fmt == 8) {
                w3d_dxt_color_block(src, 1, px);
            } else {
                w3d_dxt_color_block(src + 8, 0, px);
                if (fmt == 9) {
                    for (int i = 0; i < 16; ++i) px[i * 4 + 3] = (uint8_t)(((src[i / 2] >> ((i & 1) * 4)) & 15) * 17);
                } else {
                    const uint8_t a0 = src[0], a1 = src[1];
                    uint8_t a[8] = {a0, a1};
                    if (a0 > a1) for (int k = 1; k < 7; ++k) a[k + 1] = (uint8_t)(((7 - k) * a0 + k * a1) / 7);
                    else {
                        for (int k = 1; k < 5; ++k) a[k + 1] = (uint8_t)(((5 - k) * a0 + k * a1) / 5);
                        a[6] = 0;
                        a[7] = 255;
                    }
                    uint64_t bits = 0;
                    for (int k = 0; k < 6; ++k) bits |= (uint64_t)src[2 + k] << (8 * k);
                    for (int i = 0; i < 16; ++i) px[i * 4 + 3] = a[(bits >> (3 * i)) & 7];
                }
            }
            for (int y = 0; y < 4; ++y) memcpy(rgba + ((size_t)(by + y) * w + bx) * 4, px + y * 16, 16);
        }
}
