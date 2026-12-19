#pragma once
#include <stdint.h>

// Authored RGB replaces the outdoor light for eligible placements. Alpha
// belongs to the material/animation/fade, never to MODD.
static inline uint32_t w3d_doodad_tint(uint32_t rgba, const uint8_t* light, bool unlit) {
    if (!light || unlit) return rgba;
    uint32_t result=rgba & 0xff000000u;
    for (int k=0;k<3;++k)
        result |= ((((rgba>>(8*k))&255u)*light[k]+127u)/255u)<<(8*k);
    return result;
}
static inline bool w3d_doodad_indoor(bool bakedInterior, bool colored, bool authored) {
    return bakedInterior || (!colored && authored);
}
// A part with the model's own unlit flag stays fullbright only if it is a glow (alpha-blended or additive: flames, runes,
// ghostly wisps). An opaque or cut-out unlit part (a sign's skulls) takes the room's authored tint like the rest of the model.
static inline bool w3d_doodad_fullbright(bool unlitFlag, bool glowBlend) { return unlitFlag && glowBlend; }

// A placement's authored colour is the light baked at its spot: identical crates carry 101,82,111 and 38,35,72. Measured on the
// Undercity pack (255 coloured building groups, vertex-weighted), the walls' baked colour averages 101,81,79 in the same units, so
// the room's furniture is meant to sit around that level. Each placement is pulled half-way toward it (dark spots stop being
// near-black next to their neighbours; a blue-grey sign stops standing out from the brown walls). Applied once, where a
// placement's colour is read.
static inline void w3d_doodad_lift(const uint8_t* in, uint8_t* out) {
    static const unsigned kRoom[3] = {101, 81, 79};
    for (int k = 0; k < 3; ++k) out[k] = (uint8_t)((in[k] + kRoom[k] + 1u) / 2u);
    out[3] = in[3];
}
