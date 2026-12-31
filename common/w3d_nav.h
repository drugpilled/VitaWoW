// w3d_nav.h — the walking map of a tile (NAVM entry): Detour navigation mesh tiles built by the converter with the
// vanilla server's (vMaNGOS mmap) settings, shared by the converter, the game and PC tests.
//
// A tile of the world is cut into W3D_NAV_PER_TILE x W3D_NAV_PER_TILE squares (21.3 yd); each square that has
// anything to walk on is one Detour mesh tile, stored compressed (raw deflate) so the game keeps only the few it
// is walking on in memory. Recast coordinates are vMaNGOS's: (world y, world z, world x); a mesh tile's (tx, ty)
// counts squares from the world origin along world y and world x.
//
// Layout: W3dNavHeader, W3dNavSquare[count], then the compressed meshes.
#pragma once
#include <stdint.h>

#define W3D_NAV_MAGIC 0x4D56414Eu   // "NAVM"
#define W3D_NAV_VERSION 1u
#define W3D_NAV_PER_TILE 25         // vMaNGOS TILES_PER_MAP: 80 voxels of 0.2666666 yd
#define W3D_NAV_SQUARE (533.33333f / W3D_NAV_PER_TILE)
// poly flags (vMaNGOS MoveMapSharedDefines)
#define W3D_NAV_GROUND 0x01u
#define W3D_NAV_STEEP 0x10u

typedef struct {
    uint32_t magic, version, count, pad;
} W3dNavHeader;                     // 16 bytes

typedef struct {
    int32_t tx, ty;                 // mesh tile coordinates (see above)
    uint32_t offset;                // from the start of the entry
    uint32_t packedSize, rawSize;
} W3dNavSquare;                     // 20 bytes

static inline int w3d_nav_valid(const uint8_t* blob, uint32_t size) {
    if (!blob || size < sizeof(W3dNavHeader)) return 0;
    const W3dNavHeader* h = (const W3dNavHeader*)blob;
    if (h->magic != W3D_NAV_MAGIC || h->version != W3D_NAV_VERSION) return 0;
    if (h->count > W3D_NAV_PER_TILE * W3D_NAV_PER_TILE) return 0;
    if (size < sizeof(W3dNavHeader) + (uint64_t)h->count * sizeof(W3dNavSquare)) return 0;
    const W3dNavSquare* s = (const W3dNavSquare*)(blob + sizeof(W3dNavHeader));
    for (uint32_t i = 0; i < h->count; ++i)
        if (s[i].offset > size || s[i].packedSize > size - s[i].offset || s[i].rawSize > (4u << 20)) return 0;
    return 1;
}
