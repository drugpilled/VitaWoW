// w3d_grass.h — WoWVita: the ground effects (grass clumps, flowers) of a tile: GRAS entry, id = the tile's id (converter/src/grass.cpp).
//   W3dGrassHeader, effectCount x W3dGrassEffect, then 256 chunks x 64 cells (u8: 0 none, else 1 + the effect's index here).
// The chunk (cx, cy) is the ADT's, its cells are 8 x 8 (row y * 8 + x).
#pragma once
#include <stdint.h>

#define W3D_GRASS_MAGIC 0x31535247u   /* 'GRS1' */

typedef struct {
    uint32_t magic;
    uint16_t effectCount;
    uint16_t reserved;
} W3dGrassHeader;

typedef struct {
    uint32_t model[4];    // MODL ids (0 = none)
    uint8_t weight[4];    // how often each is picked
    uint8_t amount;       // GroundEffectTexture "Amount": the clumps' number per cell at full density
    uint8_t pad[3];
} W3dGrassEffect;
