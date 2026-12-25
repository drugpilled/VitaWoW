#pragma once
#include <stdint.h>

#include "w3d_sun.h"

// The light on one vertex of a building's furniture in a room, as the original: ambient (the building's MOHD colour) + the
// doodad's own colour (MODD, in place of the sun's) * max(0, N.L), each channel no brighter than white. n is the unit normal in
// world space. The renderer does the same in the shader for furniture drawn on its own; static batches keep the result.
static inline void w3d_doodad_light(const uint8_t ambient[4], const uint8_t diffuse[4], const float n[3], uint8_t out[3]) {
    const float d = w3d_sun_amount(n[0], n[1], n[2]);
    for (int k = 0; k < 3; ++k) {
        const float v = (float)ambient[k] + (float)diffuse[k] * d + 0.5f;
        out[k] = (uint8_t)(v > 255.0f ? 255.0f : v);
    }
}
