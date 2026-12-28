// water_color.hpp - how a liquid's texture and its baked colour make the colour on screen (#368), without any GPU API
// (tests/water_color_test.cpp runs it on the PC).
//
// The game's lake and sea textures (XTextures\river\lake_a, ocean\ocean_h) hold only the light on the ripples: lake_a is
// 4 of 255 on average and 33 at its brightest. They are meant to be ADDED to the zone's water colour. Multiplied with it,
// as we did, every water is black at any hour. A texture that has the liquid's own colour (lava, slime, the converter's
// stand-in, a modded lake) still multiplies.
//
// The converter baked colour = 255 + (zone colour - 255) * tint, with a tint under 1 when it took the texture for a
// coloured one. The tile's LIQD entry has the zone colours as they are, so the tint is found and taken out here.
#pragma once
#include <stdint.h>
#include <string.h>

#include <algorithm>

#include "w3d_format.h"

namespace water {

constexpr float kRipplesOnly = 48.0f;   // mean brightness (0..255) under which a texture is light on ripples, not a colour

// Mean brightness of a texture's pixel data (level 0), from up to 256 samples; -1: a format it does not read.
inline float meanBrightness(uint32_t format, const uint8_t* data, uint32_t width, uint32_t height) {
    auto of565 = [](uint16_t c) { return ((c >> 11) * 255.0f / 31 + ((c >> 5) & 63) * 255.0f / 63 + (c & 31) * 255.0f / 31) / 3; };
    uint32_t stride, at = 0, n;
    int colours;
    if (format == W3D_TEX_DXT1) { stride = 8; n = width * height / 16; colours = 2; }
    else if (format == W3D_TEX_DXT3 || format == W3D_TEX_DXT5) { stride = 16; at = 8; n = width * height / 16; colours = 2; }
    else if (format == W3D_TEX_RGB565) { stride = 2; n = width * height; colours = 1; }
    else return -1;
    if (!data || !n) return -1;
    const uint32_t step = std::max(1u, n / 256);
    float sum = 0;
    uint32_t count = 0;
    for (uint32_t i = 0; i < n; i += step)
        for (int k = 0; k < colours; ++k) {
            uint16_t c;
            memcpy(&c, data + (size_t)i * stride + at + k * 2, 2);
            sum += of565(c);
            ++count;
        }
    return sum / (float)count;
}

// The converter's opacity by depth (liquid.cpp shade): 0 at the shore .. 1 deep, which is also where the colour is
// between the look's close and far one.
inline float depthShare(int liquid, uint8_t alpha) {
    const float a0 = liquid == W3D_LIQUID_OCEAN ? 0.55f : 0.40f, a1 = liquid == W3D_LIQUID_OCEAN ? 0.90f : 0.82f;
    return std::clamp((alpha / 255.0f - a0) / (a1 - a0), 0.0f, 1.0f);
}

// The tint a water vertex was baked with, from its darkest zone colour channel; -1 when that colour is too near white.
inline float bakedTint(const W3dLiquidLook& look, int liquid, const uint8_t rgba[4]) {
    const float f = depthShare(liquid, rgba[3]);
    float most = 0, tint = -1;
    for (int k = 0; k < 3; ++k) {
        const float full = 255.0f - (look.close[k] + (look.far_[k] - (float)look.close[k]) * f);
        if (full > most && full > 16.0f) { most = full; tint = (255.0f - rgba[k]) / full; }
    }
    return tint;
}

// What the terrain shader does to a baked vertex colour: colour * scale + offset gives the zone's colour at the hour's light.
struct Undo { float scale[3], offset[3]; };
inline Undo undoTint(float tint, const float hour[3]) {
    Undo u;
    for (int k = 0; k < 3; ++k) { u.scale[k] = hour[k] / tint; u.offset[k] = -hour[k] * (1.0f - tint) / tint; }
    return u;
}

}  // namespace water
