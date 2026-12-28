// w3d_water_light.h - the original's water colours over the day (WLIT entry, id 0; converter/src/water_light.cpp writes it,
// game/source/sky.cpp reads it). One set per LightParams row that a light volume uses: four LightIntBand curves (14 / 15 the
// sea shallow / deep, 16 / 17 lakes and rivers shallow / deep) and the row's four opacities. The volumes are in sky.txt.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "w3d_format.h"

#define W3D_WLIT_MAGIC W3D_FOURCC('W', 'L', 'T', '1')
#define W3D_WLIT_MAX_KEYS 16u
enum W3dWaterCurve { W3D_WC_LAKE_SHALLOW = 0, W3D_WC_LAKE_DEEP = 1, W3D_WC_SEA_SHALLOW = 2, W3D_WC_SEA_DEEP = 3, W3D_WC_COUNT = 4 };

typedef struct {
    uint32_t magic;
    uint32_t setCount;     // W3dWaterSet[setCount] after the header, by params id
    uint32_t keyCount;     // W3dWaterKey[keyCount] after the sets
    uint32_t reserved;
} W3dWaterLightHeader;     // 16 bytes
typedef struct {
    uint32_t params;                 // LightParams id
    float    alpha[W3D_WC_COUNT];    // opacity 0..1, in the curves' order; -1 = not known
    uint16_t firstKey[W3D_WC_COUNT];
    uint8_t  keys[W3D_WC_COUNT];     // 0 = no such curve
} W3dWaterSet;                       // 32 bytes
typedef struct {
    uint16_t time;         // half minutes of the day, 0..2879, rising within a curve
    uint8_t  rgb[3];
    uint8_t  pad;
} W3dWaterKey;             // 6 bytes

// The blob is sound enough to read (called once, before the accessors below).
static inline int w3d_water_light_valid(const uint8_t* blob, uint32_t size) {
    W3dWaterLightHeader h;
    if (!blob || size < sizeof h) return 0;
    memcpy(&h, blob, sizeof h);
    if (h.magic != W3D_WLIT_MAGIC || h.setCount > 65536u || h.keyCount > 65536u) return 0;
    if (size - sizeof h < (uint64_t)h.setCount * sizeof(W3dWaterSet) + (uint64_t)h.keyCount * sizeof(W3dWaterKey)) return 0;
    for (uint32_t i = 0; i < h.setCount; ++i) {
        W3dWaterSet s;
        memcpy(&s, blob + sizeof h + i * sizeof s, sizeof s);
        for (int c = 0; c < W3D_WC_COUNT; ++c) {
            if (s.keys[c] > W3D_WLIT_MAX_KEYS || (uint32_t)s.firstKey[c] + s.keys[c] > h.keyCount) return 0;
            if (!isfinite(s.alpha[c]) || s.alpha[c] > 1.0f) return 0;
        }
    }
    return 1;
}
