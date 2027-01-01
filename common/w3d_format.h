// w3d_format.h — compact asset pack shared by the PC converter and the 3DS client.
//
// Everything is little-endian, 4-byte aligned POD that the 3DS can use straight
// from the file buffer (no parsing, no pointer fix-ups beyond adding offsets).
// Layout of a pack:
//
//   W3dPackHeader
//   ...entry blobs, each aligned to W3D_BLOB_ALIGN...
//   W3dEntry[entryCount]           at header.indexOffset
//
// Coordinates are WoWee "render space": X/Y horizontal, Z up, yards.
// Positions inside blobs are int16, decoded in the vertex shader as
//   local = s16 * posScale + posOffset
// and the CPU adds a camera-relative translation, because PICA200 floats are
// 24-bit (16-bit mantissa) and absolute world coords (~17000 yd) would jitter.
#pragma once
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define W3D_FOURCC(a, b, c, d) \
    ((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))

#define W3DP_MAGIC    W3D_FOURCC('W', '3', 'D', 'P')
#define W3DP_VERSION  5u   // v5: item displays (armour on players) + attachment points of creature models; v4: creature
                           // animations of every kind + mount seats; v3: terrain LODs + skirts; v2: WATR
#define W3D_BLOB_ALIGN 16u

enum W3dEntryType {
    W3D_ENTRY_TERRAIN   = W3D_FOURCC('T', 'E', 'R', 'R'),
    W3D_ENTRY_TEXTURE   = W3D_FOURCC('T', 'E', 'X', ' '),
    W3D_ENTRY_MODEL     = W3D_FOURCC('M', 'O', 'D', 'L'),
    W3D_ENTRY_PLACEMENT = W3D_FOURCC('P', 'L', 'C', 'M'),
    W3D_ENTRY_WATER     = W3D_FOURCC('W', 'A', 'T', 'R'),
    W3D_ENTRY_COLLISION = W3D_FOURCC('C', 'O', 'L', 'L'),   // optional (stage 5.0b): walkable building floors
    W3D_ENTRY_GROUND    = W3D_FOURCC('G', 'R', 'N', 'D'),   // optional (stage 6.18a): the ADT's 145 heights + holes per chunk (w3d_ground.h)
    W3D_ENTRY_CREATURE  = W3D_FOURCC('C', 'M', 'D', 'L'),   // stage 5.3: skinned, animated model (id = path hash)
    W3D_ENTRY_DISPLAY   = W3D_FOURCC('C', 'D', 'S', 'P'),   // stage 5.3: creature display (id = display id)
    W3D_ENTRY_CHARACTER = W3D_FOURCC('C', 'H', 'R', 'S'),   // stage 5.5: player race/sex (id = w3d_char_id)
    W3D_ENTRY_CHARIMG   = W3D_FOURCC('C', 'I', 'M', 'G'),   // stage 5.5: body texture layer (id = path hash)
    W3D_ENTRY_ITEM      = W3D_FOURCC('I', 'T', 'E', 'M'),   // stage 5.19: worn item look (id = ItemDisplayInfo id)
    W3D_ENTRY_LIQUID    = W3D_FOURCC('L', 'I', 'Q', 'D'),   // stage 5.26: where the liquids of a tile are (swimming, id = tile)
    W3D_ENTRY_PACKINFO  = W3D_FOURCC('P', 'I', 'N', 'F'),   // stage 5.27: what this file is in a set of packs (id 0)
    W3D_ENTRY_GLUE      = W3D_FOURCC('G', 'L', 'U', 'E'),   // stage 5.29: a login / character screen scene (W3dGlueScene)
    W3D_ENTRY_SPELLFX   = W3D_FOURCC('S', 'V', 'F', 'X'),   // stage 5.33: spell visuals -> effect models (w3d_fx.h, id 0)
    W3D_ENTRY_FARLOD    = W3D_FOURCC('F', 'A', 'R', 'L'),   // stage 6.24: the map's far ground (w3d_farlod.h, id 0)
    W3D_ENTRY_FAROBJ    = W3D_FOURCC('F', 'A', 'R', 'O'),   // stage 6.29: the map's far buildings (w3d_farobj.h, id 0)
    W3D_ENTRY_OBJWMO    = W3D_FOURCC('O', 'W', 'M', 'O'),   // 6.59: a game object whose model is a WMO (W3dObjWmoHeader, id 0x80000000 | display)
    W3D_ENTRY_NAV       = W3D_FOURCC('N', 'A', 'V', 'M'),   // optional: the tile's walking map for offline creatures (w3d_nav.h)
    W3D_ENTRY_GRASS     = W3D_FOURCC('G', 'R', 'A', 'S'),   // WoWVita: a tile's ground effects (w3d_grass.h, id = the tile's id)
    W3D_ENTRY_LOCAL_LIGHT = W3D_FOURCC('L', 'L', 'I', 'T'), // optional map catalog, id 0
    W3D_ENTRY_WATER_LIGHT = W3D_FOURCC('W', 'L', 'I', 'T'), // the water's colours over the day and its opacities (w3d_water_light.h, id 0)
    W3D_ENTRY_SKYBOX    = W3D_FOURCC('S', 'K', 'Y', 'B'),   // 6.61: a sky model of LightSkybox.dbc (W3dSkybox, id = LightSkybox id)
};
typedef struct {
    uint32_t modelId;      // MODL entry (a static model in the M2's own space, a dome around the origin)
    uint32_t reserved;
} W3dSkybox;

// ---------------------------------------------------------------- pack sets (stage 5.27)
// One conversion of everything (w3dconv --all) writes a shared asset pool and a small pack per map:
//   common.w3dp, common1.w3dp, ...  every entry that is not a tile (textures, models, buildings, creatures, players,
//                                   items); several parts because FAT32 holds no file of 4 GB or more
//   map<ID>.w3dp                    the map's tiles only: TERR, PLCM, WATR, LIQD, COLL
// Each file carries a PINF entry; the client opening a map pack opens the pool parts next to it and checks that every
// file comes from the same conversion (buildId). A pack without PINF (older converters) stands alone.
// A small reconvert (one data category, not the whole game) ships as an update overlay instead of a new pool.
// Each category has its OWN slot, so sequential small updates compose instead of overwriting each other:
//   commonu-creatures.w3dp          creature models (revision 23 -> 24)
//   commonu-grass.w3dp + map<ID>u-grass.w3dp
//                                   grass models/textures + that map's grass cells (revision 25 -> 26), a pair:
//                                   neither half applies or credits the revision without the other
//   commonu-plants.w3dp + map<ID>u-plants.w3dp (one for every map with grass)
//                                   the same entries for every map (revision 26 -> 27). Each map needs its own half
//                                   and the common one; a map pack without grass cells needs the common one alone
//   commonu-spells.w3dp             what spells look like: the SVFX table, its models and textures (revision 28 -> 29), one file for every map
//   commonu-water.w3dp              the water's colours over the day and its opacities (revision 27 -> 28), one file for every map
//   map<ID>u-nav.w3dp               the walking map of that map's tiles (revision 29 -> 30), one file a map, no common half
// (commonu.w3dp / map<ID>u.w3dp are the pre-category slots; the client still reads them, inferring the
// category from the entry types, under the same rules.)
// The overlay's PINF kind is W3D_PACK_UPDATE, its dataRevision is the revision it brings the data to, and
// reserved[0] is the EXACT base revision it applies on top of: dataRevision is always reserved[0] + 1, so an
// overlay credits only the one revision whose change it contains and can never jump a player over the
// revisions between. PINF part is the category (W3dUpdateCategory) and partCount the number of files in its
// set (1, or 2 for a pair); both were unused for update overlays, so stamping them changes no pack size and
// needs no reconvert. A map overlay's PINF mapId names its map and is checked against the slot it sits in,
// and only the category's own entry types may replace entries (creatures: CMDL; grass common: MODL/TEX;
// grass map: GRAS). The client lays an applicable overlay over the conversion (its entries win ties) and
// counts its revision as installed; an overlay that does not apply (base not exactly reserved[0], or the
// conversion already newer) is ignored, so a stale file can never regress data.
// Unlike the extras overlays (map<ID>x.w3dp / commonx.w3dp, which only add what a pack lacks and lose ties), an
// update overlay replaces. Deleting the overlay returns to the base conversion (and its revision).
enum W3dPackKind { W3D_PACK_STANDALONE = 0, W3D_PACK_POOL = 1, W3D_PACK_MAP = 2, W3D_PACK_UPDATE = 3 };
// Which small-reconvert category an update overlay belongs to (PINF part; 0 = a pre-category overlay,
// whose category the client infers from its entry types). One slot per category (above).
enum W3dUpdateCategory { W3D_UPDATE_NONE = 0, W3D_UPDATE_CREATURES = 1, W3D_UPDATE_GRASS = 2, W3D_UPDATE_PLANTS = 3, W3D_UPDATE_WATER = 4,
                         W3D_UPDATE_SPELLS = 5, W3D_UPDATE_NAV = 6, W3D_UPDATE_TRANSPORTS = 7 };
// The one revision step each shipped category contains. The converter stamps exactly these, whatever the
// current data revision has moved on to since: a creature overlay made today still only contains the
// revision-24 change, so it still only applies on revision-23 data and credits revision 24.
#define W3D_UPDATE_CREATURES_FROM_REVISION 23u
#define W3D_UPDATE_CREATURES_TO_REVISION   24u
#define W3D_UPDATE_GRASS_FROM_REVISION     25u
#define W3D_UPDATE_GRASS_TO_REVISION       26u
#define W3D_UPDATE_PLANTS_FROM_REVISION    26u
#define W3D_UPDATE_PLANTS_TO_REVISION      27u
#define W3D_UPDATE_WATER_FROM_REVISION     27u
#define W3D_UPDATE_WATER_TO_REVISION       28u
#define W3D_UPDATE_SPELLS_FROM_REVISION    28u
#define W3D_UPDATE_SPELLS_TO_REVISION      29u
#define W3D_UPDATE_NAV_FROM_REVISION       29u
#define W3D_UPDATE_NAV_TO_REVISION         30u
#define W3D_UPDATE_TRANSPORTS_FROM_REVISION 30u
#define W3D_UPDATE_TRANSPORTS_TO_REVISION   31u
// Which game a conversion was made from (PINF reserved[1]). Every pack converted before this tag
// existed has reserved[1] == 0 and is classic data, so 0 reads as classic: existing installs keep
// working untouched, and older clients ignore the field, so tagged classic packs also work on them.
// That is why stamping the tag needs no data-revision bump and no reconvert. A value this build does
// not know is refused with a plain message, never guessed at. See docs/GAME_VERSIONS.md.
enum W3dGameVersion {
    W3D_GAME_LEGACY  = 0,   // untagged: converted before the tag existed; always classic (1.12.1)
    W3D_GAME_CLASSIC = 1,   // classic era, client 1.12.1 (build 5875)
    W3D_GAME_WRATH   = 2,   // Wrath of the Lich King, client 3.3.5a (build 12340)
};
typedef struct {
    uint32_t buildId;             // the same in every file of one conversion
    uint16_t kind;                // W3dPackKind
    uint16_t part;                // pool: this part's number (0 = common.w3dp, k = common<k>.w3dp);
                                  // update overlay: its W3dUpdateCategory (0 = pre-category overlay)
    uint16_t partCount;           // pool: parts in the set (a map pack: 0, the pool says);
                                  // update overlay: files in its set (1, or 2 for a map+common pair)
    uint16_t pad;
    uint32_t mapId;               // map: Map.dbc id (ids overlap between game versions: map 0 exists in both)
    uint32_t dataRevision;        // zero: legacy unsigned content; update overlay: the revision it brings data to.
                                  // Revisions are numbered per game version (classic is at 24; wrath starts at 1),
                                  // so a revision number alone never identifies a pack.
    uint32_t reserved[2];         // reserved[0]: update overlay's exact base revision (dataRevision = reserved[0] + 1).
                                  // reserved[1]: W3dGameVersion this pack was converted from (0 = legacy classic)
} W3dPackInfo;                    // 28 bytes
// The game version a pack belongs to: legacy untagged packs are classic. Returns the raw tag for
// values above W3D_GAME_WRATH so callers can refuse them by number instead of misreading them.
static inline uint32_t w3d_pack_game_version(const W3dPackInfo* info) {
    return info->reserved[1] == W3D_GAME_LEGACY ? (uint32_t)W3D_GAME_CLASSIC : info->reserved[1];
}
static inline int w3d_game_version_known(uint32_t v) { return v == W3D_GAME_CLASSIC || v == W3D_GAME_WRATH; }
static inline const char* w3d_game_version_name(uint32_t v) {
    return v == W3D_GAME_CLASSIC ? "classic (1.12.1)" : v == W3D_GAME_WRATH ? "Wrath of the Lich King (3.3.5a)" : "unknown";
}
// Increment only when a content change requires reconversion.
// Revision 30: the walking map offline creatures path on (NAVM, w3d_nav.h). Classic only.
// Revision 29 (Wrath 4): spell effects of particles or glows alone (half of them) are in the pack again (#369).
// Revision 28: the water's colours over the day and its opacities (WLIT, w3d_water_light.h). Classic only.
// Revision 27: the ground's plants are looked up by GroundEffectDoodad's second column, as the 1.12 tables mean
//              it (ground_effects.hpp): every zone drew its neighbour row's plants. Wrath's table has no such column.
// Revision 25 (Wrath 2): the lighting parity work (docs/LIGHTING_PARITY.md) - the ground and the far
//              shells bake their share of the sun alone (w3d_sun.h), no ambient mixed in. A building's surfaces are indoor, outdoor or a doorway's
//              blend by render batch (wmo_light.hpp), not by group; windows that glow at night.
// Revision 24: creature models bake the highest-frequency playable variation of each
//              animation (ties / all-zero frequencies: the lowest variation index), not always
//              the lowest variation.
// Revision 21: COLL entries carry per-triangle source metadata (MOPY flags/material, WMO group, BSP
//              membership) for the floor-collision work; collision behaviour unchanged (stage 2a).
// Revision 22: detail-flagged walkable WMO faces baked as floor-only COLL triangles (stage 2b).
// Revision 20: player-model animation variations tagged, primary sequence first.
// Revision 19: no terrain skirt or grass cells across ADT holes (building interiors).
// Revision 18: bow drawn-pose models and quiver/ammo-pouch models in ITEM entries (issue #148).
// Data revisions are per game version: each version has its own pair, bumped only when that
// version's converter output changes (tools/check_release_rules.py checks both pairs; a bump of
// either pair means that version's players reconvert). The converter stamps the pair belonging
// to --game-version; the client compares against the running profile's minimum only.
#define W3D_CLASSIC_DATA_REVISION 31u
#define W3D_CLASSIC_MIN_DATA_REVISION 31u
#define W3D_WRATH_DATA_REVISION 4u
#define W3D_WRATH_MIN_DATA_REVISION 4u
// Classic aliases, kept for the many classic-only call sites. New version-aware code uses the
// per-version names or w3d_data_revision_for() below.
#define W3D_DATA_REVISION W3D_CLASSIC_DATA_REVISION   // 31: ships and trams get their model (zeppelins are left as they were)'s decks and walls as collision (OWMO entries); 26: Silverpine grass filter matches real Elw*/Wes* detail names; 24: creature animation variation picked by M2 frequency; 23: Silverpine grass filter actually applies (per-chunk area id, split effect cache); 22: floor-only detail floors in COLL; 21: COLL per-triangle source metadata; 20: player-model animation variations tagged, primary sequence first; 14: Silverpine grass excludes Elwynn/Westfall models; 13   // 13: tram visible deck correction; 12: item set tooltip metadata; 11: a WMO group with neither the exterior (0x8 / 0x40) nor the interior (0x2000) flag counts as indoor for its furniture, as in the client (Teldrassil tree rooms); 10: an indoor doodad's placement colour is the building's MOHD ambient plus its MODD diffuse (Undercity crates and barrels no longer near-black); 9: furniture shared by an indoor and an outdoor group gets the indoor light (Undercity crates); 8: the jump's other variations (a night elf's somersault, issue #50); 7: a group file a few bytes short of its declared size is padded so WoWee loads it (Undercity group 144); 6: a MOCV missing up to 3 bytes of a cut-off group file keeps its colours; 5: a group file cut off after its MODR / MOLR keeps them; 4: oversized MOGP also accepted for vertex colours and lamp references; 3: Undercity furniture gets its indoor light (a MOGP longer than its file no longer disqualifies the building); 2: LLIT with real attenuation radii
#define W3D_MIN_DATA_REVISION W3D_CLASSIC_MIN_DATA_REVISION
// The revision the converter stamps for a game version, and the oldest revision of that
// version this client accepts without the reconvert notice. Unknown versions get classic's
// numbers only as a fallback; unknown-tagged packs are refused before either is consulted.
static inline uint32_t w3d_data_revision_for(uint32_t gameVersion) {
    return gameVersion == W3D_GAME_WRATH ? W3D_WRATH_DATA_REVISION : W3D_CLASSIC_DATA_REVISION;
}
static inline uint32_t w3d_min_data_revision_for(uint32_t gameVersion) {
    return gameVersion == W3D_GAME_WRATH ? W3D_WRATH_MIN_DATA_REVISION : W3D_CLASSIC_MIN_DATA_REVISION;
}
// Does a pack's raw PINF tag (0 = no PINF / legacy) belong to the expected game version?
// Legacy untagged packs are classic, so they match classic only.
static inline int w3d_tag_matches_version(uint32_t rawTag, uint32_t expected) {
    return (rawTag == W3D_GAME_LEGACY ? (uint32_t)W3D_GAME_CLASSIC : rawTag) == expected;
}
#ifdef __cplusplus
static_assert(sizeof(W3dPackInfo)==28, "PINF size");
static_assert(offsetof(W3dPackInfo,buildId)==0 && offsetof(W3dPackInfo,kind)==4 && offsetof(W3dPackInfo,part)==6 && offsetof(W3dPackInfo,partCount)==8 && offsetof(W3dPackInfo,mapId)==12 && offsetof(W3dPackInfo,dataRevision)==16 && offsetof(W3dPackInfo,reserved)==20, "PINF offsets");
static_assert(W3D_CLASSIC_MIN_DATA_REVISION<=W3D_CLASSIC_DATA_REVISION, "classic revision policy");
static_assert(W3D_WRATH_MIN_DATA_REVISION<=W3D_WRATH_DATA_REVISION, "wrath revision policy");
#endif
// Entry types that belong to a map (by tile id); everything else goes to the pool.
static inline int w3d_is_tile_entry(uint32_t type) {
    return type == W3D_ENTRY_TERRAIN || type == W3D_ENTRY_PLACEMENT || type == W3D_ENTRY_WATER || type == W3D_ENTRY_LIQUID ||
           type == W3D_ENTRY_COLLISION || type == W3D_ENTRY_GROUND || type == W3D_ENTRY_NAV || type == W3D_ENTRY_FARLOD || type == W3D_ENTRY_FAROBJ || type == W3D_ENTRY_GRASS || type == W3D_ENTRY_LOCAL_LIGHT;
}

typedef struct {
    uint32_t magic;        // W3DP_MAGIC
    uint32_t version;      // W3DP_VERSION
    uint32_t entryCount;
    uint32_t indexOffset;  // byte offset of W3dEntry[entryCount]
} W3dPackHeader;

typedef struct {
    uint32_t type;    // W3dEntryType
    uint32_t id;      // FNV-1a of the lower-case, '/'-separated game path (or tile id)
    uint32_t offset;  // from start of file
    uint32_t size;    // bytes
} W3dEntry;

// ---------------------------------------------------------------- textures
enum W3dTexFormat {
    W3D_TEX_RGB565   = 0,  // 16 bpp, Morton-swizzled 8x8 tiles
    W3D_TEX_ETC1     = 1,  // 4 bpp, PICA tile order, blocks byte-swapped
    W3D_TEX_ETC1A4   = 2,  // 8 bpp (4-bit alpha block + ETC1 block)
    W3D_TEX_RGBA4    = 3,  // 16 bpp
    W3D_TEX_RGBA5551 = 4,  // 16 bpp, 1-bit alpha
    // WoWVita (Vita packs, w3dconv --format dxt): S3TC blocks as WoW's own BLPs keep them - rows of 4x4 blocks, top row
    // first, no PICA tiling. The 3DS cannot sample these; the Vita's GPU does natively (no decoding at load).
    W3D_TEX_DXT1     = 8,  // 4 bpp (W3D_TEXF_HAS_ALPHA: DXT1's 1-bit punch-through alpha is used)
    W3D_TEX_DXT3     = 9,  // 8 bpp, 4-bit explicit alpha
    W3D_TEX_DXT5     = 10, // 8 bpp, interpolated alpha
};
#define W3D_TEX_IS_DXT(f) ((f) >= W3D_TEX_DXT1 && (f) <= W3D_TEX_DXT5)

#define W3D_TEXF_HAS_ALPHA 0x01u

typedef struct {
    uint16_t width, height;  // power of two, 8..1024
    uint8_t  format;         // W3dTexFormat
    uint8_t  mipCount;       // levels stored, >= 1 (citro3d maxLevel = mipCount-1)
    uint8_t  flags;          // W3D_TEXF_*
    uint8_t  pad;
    uint32_t dataSize;       // all levels, level 0 first, in GPU layout
    // uint8_t data[dataSize] follows (offset 12, padded to 16 by the writer)
} W3dTexHeader;
#define W3D_TEX_DATA_OFFSET 16u

// ---------------------------------------------------------------- terrain
// One ADT tile. One vertex buffer for the whole tile, batches grouped by
// 4x4-chunk region and by the (tex0, tex1) pair so they can be frustum culled
// and drawn with few texture switches.
typedef struct {
    int16_t x, y, z, w;   // w unused (keeps 8-byte alignment)
    uint8_t r, g, b, a;   // r = share of the sun, max(0, N.L) (w3d_sun.h), g = tex2 weight (5.47), a = tex1 blend weight
    int16_t u, v;         // tiling UV * W3D_TERRAIN_UV_SCALE
} W3dTerrainVertex;       // 16 bytes
#define W3D_TERRAIN_UV_SCALE (1.0f / 256.0f)

// Each batch carries three index ranges over the same vertices: LOD 0 (every
// vertex), LOD 1 (every 2nd), LOD 2 (every 4th). Every range also contains
// vertical "skirts" along 4x4-chunk region borders so neighbouring batches at
// different LODs never show cracks.
#define W3D_TERRAIN_LODS 3
typedef struct {
    uint16_t tex0, tex1;          // indices into the tile's texture id table
    uint32_t firstIndex[W3D_TERRAIN_LODS];
    uint32_t indexCount[W3D_TERRAIN_LODS];
    float    bmin[3], bmax[3];    // tile-local bounds (after posScale/posOffset)
} W3dTerrainBatch;                // 52 bytes

typedef struct {
    uint32_t tileX, tileY;
    float    origin[3];           // render-space position of tile-local (0,0,0)
    float    posScale[3];
    float    posOffset[3];        // tile-local offset (normally 0)
    uint32_t gridSize;            // vertices per chunk edge: 9, 5 or 3
    uint32_t vertexCount, indexCount, batchCount, texCount;
    uint32_t offTexIds;           // uint32_t[texCount] texture entry ids
    uint32_t offBatches;          // W3dTerrainBatch[batchCount]
    uint32_t offVertices;         // W3dTerrainVertex[vertexCount]
    uint32_t offIndices;          // uint16_t[indexCount] (triangle list)
    // 5.47: a third ground texture per batch (base + two overlays, as WoW splats up to four layers). The vertex's
    // green channel is the second overlay's weight (a = the first one's). Older packs end the header at offIndices:
    // there offTexIds < sizeof(W3dTerrainHeader), and w3d_terrain_tex2() answers "none".
    uint32_t offTex2;             // uint16_t[batchCount]: index into the texture table; 0 = no third layer
    // WoWVita: the sun's shadow on the ground, baked for three suns (morning, noon, afternoon): per vertex, blue = the morning's
    // (0..255), the unused 'w' = noon * 128 + afternoon (each 0..127); 0 = lit. 0 here = a pack without them (older packs end the
    // header at offTex2: there offTexIds < sizeof(W3dTerrainHeader), w3d_terrain_shadows() answers 0).
    uint32_t shadowKeys;
} W3dTerrainHeader;

static inline const uint16_t* w3d_terrain_tex2(const W3dTerrainHeader* h, const uint8_t* base) {
    return (h->offTexIds >= offsetof(W3dTerrainHeader, offTex2) + 4 && h->offTex2) ? (const uint16_t*)(base + h->offTex2) : 0;
}
static inline int w3d_terrain_shadows(const W3dTerrainHeader* h) {   // WoWVita: 3 when the vertices carry the three baked suns' shadows
    return h->offTexIds >= sizeof(W3dTerrainHeader) ? (int)h->shadowKeys : 0;
}

// ---------------------------------------------------------------- models
typedef struct {
    int16_t x, y, z, w;
    int8_t  nx, ny, nz, pad;
    int16_t u, v;                 // * W3D_MODEL_UV_SCALE, already v-flipped for PICA
} W3dModelVertex;                 // 16 bytes
#define W3D_MODEL_UV_SCALE (1.0f / 4096.0f)

enum W3dBlend { W3D_BLEND_OPAQUE = 0, W3D_BLEND_ALPHAKEY = 1, W3D_BLEND_ALPHA = 2, W3D_BLEND_ADD = 3 };
#define W3D_SUBF_TWO_SIDED 0x01u
#define W3D_SUBF_UNLIT     0x02u
#define W3D_SUBF_BUILDING  0x04u   // WMO group: drawn with doodads off, no doodad fade
#define W3D_SUBF_INTERIOR  0x08u   // WMO interior-only group: drawn only when the portal walk reaches it (6.42; packs without portal tables: near the camera)
// (lighting parity, revision 25)
#define W3D_SUBF_ROOM_LIT  0x10u   // WMO group whose baked colours also light what stands in it (MOCV, neither EXTERIOR nor EXTERIOR_LIT)
#define W3D_SUBF_NOFOG     0x20u   // the material takes no fog (M2 render flag 0x2, WMO material flag 0x2)
#define W3D_SUBF_NIGHTGLOW 0x40u   // WMO material that glows at night (F_SIDN: lit windows): the vertex rgb is the glow's colour
#define W3D_NO_TEXTURE     0xFFFFu

typedef struct {
    uint16_t tex;                 // index into model texture id table or W3D_NO_TEXTURE
    uint8_t  blend;               // W3dBlend
    uint8_t  flags;               // W3D_SUBF_*
    uint32_t firstIndex;
    uint32_t indexCount;
} W3dSubmesh;                     // 12 bytes

#define W3D_MODEL_LODS_MAX 2   /* = W3D_MODEL_LODS (defined below with the LOD table) */
typedef struct {
    float    posScale[3];
    float    posOffset[3];
    float    bmin[3], bmax[3];    // model space
    float    radius;              // bounding sphere radius around origin
    uint32_t vertexCount, indexCount, submeshCount, texCount;
    uint32_t offTexIds, offSubmeshes, offVertices, offIndices;
    float    uvScale;             // vertex u/v * uvScale (long WMO streets tile far past +-8); absent in older packs
    // stage 6.12: lighter versions of every submesh (W3dSubLod[submeshCount] at offLods, indices into the same vertices,
    // after the full ones in the index buffer); absent in older packs
    uint32_t lodCount;            // W3D_MODEL_LODS, or 0
    uint32_t offLods;
    // 6.41: moving textures (M2 texture transforms: lava, waterfalls, portals, runes): a W3dUvAnimTable, or 0; absent in older packs
    uint32_t offUvAnim;
    // 6.42: the portals of a WMO group (W3dPortalTable), or 0; absent in older packs
    uint32_t offPortals;
    // 6.47: how far (yards, model space) the LOD levels' surface may lie from the full mesh - a WMO group's levels are made by an
    // absolute error and the client switches by that error's size on the screen; 0 = levels by share (the radius rule, w3d_lod_for).
    // Absent in older packs.
    float    lodErr[W3D_MODEL_LODS_MAX];
    uint32_t offVertexColors; // optional RGBA8[vertexCount], zero for uncolored models: rgb = the baked light, a = the share of the outdoor light instead of it (0 a room, 255 outdoors, between: a doorway; there the rgb is only read by W3D_SUBF_NIGHTGLOW parts)
    uint32_t offRoomFog;      // revision 25: the fog of an indoor WMO group (W3dRoomFogTable), or 0; absent in older packs
} W3dModelHeader;

// Stage 6.12: level k (1..W3D_MODEL_LODS) of a submesh: firstIndex[k-1] / indexCount[k-1]; a count of 0 = no lighter version
// at that level (use the level below). Same layout for models (W3dSubmesh) and creatures (W3dSkinSubmesh).
#define W3D_MODEL_LODS W3D_MODEL_LODS_MAX
typedef struct {
    uint32_t firstIndex[W3D_MODEL_LODS];
    uint32_t indexCount[W3D_MODEL_LODS];
} W3dSubLod;                      // 16 bytes

// Older blobs end their header earlier (the texture ids start right after the header the converter knew): 4 bytes without
// uvScale, 8 more without the LOD table.
#define W3D_MODEL_HDR_UV_END  ((uint32_t)(offsetof(W3dModelHeader, uvScale) + sizeof(float)))
#define W3D_MODEL_HDR_LOD_END ((uint32_t)offsetof(W3dModelHeader, offUvAnim))
#define W3D_MODEL_HDR_UVA_END ((uint32_t)offsetof(W3dModelHeader, offPortals))
#define W3D_MODEL_HDR_PORTAL_END ((uint32_t)offsetof(W3dModelHeader, lodErr))
#define W3D_MODEL_HDR_LODERR_END ((uint32_t)offsetof(W3dModelHeader, offVertexColors))
#define W3D_MODEL_HDR_COLOR_END ((uint32_t)offsetof(W3dModelHeader, offRoomFog))
#define W3D_MODEL_HDR_FOG_END ((uint32_t)sizeof(W3dModelHeader))
static inline const uint8_t* w3d_model_colors(const uint8_t* blob, uint32_t size) {
    if (!blob || size < W3D_MODEL_HDR_COLOR_END) return 0;
    const W3dModelHeader* h = (const W3dModelHeader*)blob;
    if (h->offTexIds < W3D_MODEL_HDR_COLOR_END || h->offSubmeshes < W3D_MODEL_HDR_COLOR_END) return 0;
    const uint32_t off = h->offVertexColors;
    if (!off || (off & 3) || !h->vertexCount || off < W3D_MODEL_HDR_COLOR_END ||
        (uint64_t)off + (uint64_t)h->vertexCount * 4 > size ||
        off < (uint64_t)h->offVertices + (uint64_t)h->vertexCount * sizeof(W3dModelVertex) ||
        (uint64_t)off + (uint64_t)h->vertexCount * 4 > h->offIndices) return 0;
    return blob + off;
}
static inline float w3d_model_uv_scale(const W3dModelHeader* h) {
    return (h->offTexIds >= W3D_MODEL_HDR_UV_END && h->uvScale > 0) ? h->uvScale : W3D_MODEL_UV_SCALE;
}
// The LOD table, checked against the blob (null: none / broken).
static inline const W3dSubLod* w3d_lods_check(const uint8_t* blob, uint32_t size, uint32_t lodCount, uint32_t offLods,
                                               uint32_t subCount, uint32_t indexCount) {
    if (lodCount != W3D_MODEL_LODS || !offLods || (offLods & 3) || !subCount) return 0;
    if ((uint64_t)offLods + (uint64_t)subCount * sizeof(W3dSubLod) > size) return 0;
    const W3dSubLod* l = (const W3dSubLod*)(blob + offLods);
    for (uint32_t i = 0; i < subCount; ++i)
        for (int k = 0; k < W3D_MODEL_LODS; ++k)
            if ((uint64_t)l[i].firstIndex[k] + l[i].indexCount[k] > indexCount || l[i].indexCount[k] % 3) return 0;
    return l;
}
// 6.47: the absolute error of LOD level k (1..W3D_MODEL_LODS) in yards, or 0 (older pack / a level made by share)
static inline float w3d_model_lod_err(const W3dModelHeader* h, int k) {
    if (k < 1 || k > W3D_MODEL_LODS || h->offTexIds < W3D_MODEL_HDR_LODERR_END || h->offSubmeshes < W3D_MODEL_HDR_LODERR_END) return 0;
    const float e = h->lodErr[k - 1];
    return e > 0 && e < 1000.0f ? e : 0;
}
static inline const W3dSubLod* w3d_model_lods(const uint8_t* blob, uint32_t size) {
    const W3dModelHeader* h = (const W3dModelHeader*)blob;
    if (size < W3D_MODEL_HDR_LODERR_END || h->offTexIds < W3D_MODEL_HDR_LOD_END || h->offSubmeshes < W3D_MODEL_HDR_LOD_END)
        return 0;
    return w3d_lods_check(blob, size, h->lodCount, h->offLods, h->submeshCount, h->indexCount);
}

// ---------------------------------------------------------------- WMO portals (6.42)
// The doors / windows between the groups (rooms) of a WMO, which decide which interior groups are drawn: from the group the camera is
// in, through every portal that faces it and is in view, to the group behind it (and on from there). Every portal is stored in both
// groups it joins, in the model space of the group that holds it (the WMO frame minus the group's centre; a placement turns and
// moves every group of a WMO alike, so the same turn and the centre difference 'delta' carry it to the other group).
#define W3D_PORTAL_NOFACE 1u       // the plane's side could not be told: no facing test
typedef struct {
    uint32_t toModel;              // model id of the group on the other side
    float    delta[3];             // that group's centre minus this one's (model space)
    float    plane[4];             // normal n (out of this group, into the other) and d: n . p = d
    float    center[3], radius;    // bounding sphere of the portal's polygon
    uint32_t flags;                // W3D_PORTAL_*
} W3dPortal;                       // 56 bytes
typedef struct {
    uint32_t count;
    uint32_t pad;                  // W3dPortal[count] follow
} W3dPortalTable;
#define W3D_PORTAL_MAX 64

// The portal table of a model blob checked against its size, or null (old pack / none / broken).
static inline const W3dPortalTable* w3d_model_portals(const uint8_t* blob, uint32_t size) {
    const W3dModelHeader* h = (const W3dModelHeader*)blob;
    if (!blob || size < W3D_MODEL_HDR_LODERR_END || h->offTexIds < W3D_MODEL_HDR_PORTAL_END || !h->offPortals || (h->offPortals & 3) ||
        (uint64_t)h->offPortals + sizeof(W3dPortalTable) > size)
        return 0;
    const W3dPortalTable* t = (const W3dPortalTable*)(blob + h->offPortals);
    if (t->count > W3D_PORTAL_MAX || (uint64_t)h->offPortals + sizeof(W3dPortalTable) + (uint64_t)t->count * sizeof(W3dPortal) > size)
        return 0;
    return t;
}
static inline const W3dPortal* w3d_portals_of(const W3dPortalTable* t) { return (const W3dPortal*)(t + 1); }

// ---------------------------------------------------------------- the fog of rooms (revision 25)
// A WMO's own fogs (MFOG), for the camera inside one of its indoor groups: up to four a group (MOGP), in their order. Each is a sphere:
// all of it within 'inner', none from 'outer' on, W3D_ROOMFOG_ALL everywhere; where none reaches, the zone's fog holds. Entries the
// file leaves empty (no radius, not everywhere) are not written.
#define W3D_ROOMFOG_ALL 1u
#define W3D_ROOMFOG_MAX 4
typedef struct {
    float    pos[3], inner, outer; // model space of the group
    float    end, start;           // yards from the eye
    uint8_t  rgb[3], flags;
} W3dRoomFog;                      // 32 bytes
typedef struct {
    uint32_t count;
    uint32_t pad;                  // W3dRoomFog[count] follow
} W3dRoomFogTable;
static inline const W3dRoomFogTable* w3d_model_room_fog(const uint8_t* blob, uint32_t size) {
    const W3dModelHeader* h = (const W3dModelHeader*)blob;
    if (!blob || size < W3D_MODEL_HDR_FOG_END || h->offTexIds < W3D_MODEL_HDR_FOG_END || h->offSubmeshes < W3D_MODEL_HDR_FOG_END ||
        !h->offRoomFog || (h->offRoomFog & 3) || (uint64_t)h->offRoomFog + sizeof(W3dRoomFogTable) > size)
        return 0;
    const W3dRoomFogTable* t = (const W3dRoomFogTable*)(blob + h->offRoomFog);
    return t->count && t->count <= W3D_ROOMFOG_MAX &&
           (uint64_t)h->offRoomFog + sizeof(W3dRoomFogTable) + (uint64_t)t->count * sizeof(W3dRoomFog) <= size ? t : 0;
}
static inline const W3dRoomFog* w3d_room_fogs_of(const W3dRoomFogTable* t) { return (const W3dRoomFog*)(t + 1); }
// How much of this fog there is at a point of the group's model space, 0..1.
static inline float w3d_room_fog_share(const W3dRoomFog* f, const float p[3]) {
    if (f->flags & W3D_ROOMFOG_ALL) return 1.0f;
    const float x = p[0] - f->pos[0], y = p[1] - f->pos[1], z = p[2] - f->pos[2];
    const float d2 = x * x + y * y + z * z;
    if (d2 <= f->inner * f->inner) return 1.0f;
    if (d2 >= f->outer * f->outer) return 0.0f;
    return (f->outer - sqrtf(d2)) / (f->outer - f->inner);
}

// ---------------------------------------------------------------- moving textures (6.41)
// An M2 texture transform (UV translation / rotation / scale tracks) baked to one looping table per transform:
// W3D_UVA_MAX_KEYS samples at most over periodMs, each {du, dv, rot, su, sv} in the M2's own UV space (v not flipped): the
// texture coordinate becomes R(rot) * S(su, sv) * (uv - 0.5) + 0.5 + (du, dv). The submesh's index (W3dUvAnimTable::offSub,
// uint16_t[submeshCount]) picks the table (0xFFFF = a still texture). The last key is the value at the end of the period, so
// a scroll that wraps by one texture is smooth between the last key and the first.
#define W3D_UVA_MAX_KEYS 33
#define W3D_UVA_NONE 0xFFFFu
typedef struct { float du, dv, rot, su, sv; } W3dUvKey;          // 20 bytes
typedef struct {
    uint32_t periodMs;
    uint16_t keyCount, pad;
    uint32_t offKeys;             // blob offset of W3dUvKey[keyCount] (4-aligned)
} W3dUvAnim;                      // 12 bytes
typedef struct {
    uint32_t animCount, offAnims; // W3dUvAnim[animCount]
    uint32_t offSub;              // uint16_t[submeshCount]
    uint32_t pad;
} W3dUvAnimTable;                 // 16 bytes

// The table of a model blob checked against its size, or null (old pack / none / broken).
static inline const W3dUvAnimTable* w3d_model_uvanim(const uint8_t* blob, uint32_t size) {
    const W3dModelHeader* h = (const W3dModelHeader*)blob;
    if (!blob || size < W3D_MODEL_HDR_LODERR_END || h->offTexIds < W3D_MODEL_HDR_UVA_END || !h->offUvAnim || (h->offUvAnim & 3) ||
        (uint64_t)h->offUvAnim + sizeof(W3dUvAnimTable) > size)
        return 0;
    const W3dUvAnimTable* t = (const W3dUvAnimTable*)(blob + h->offUvAnim);
    if (!t->animCount || t->animCount > 64 || (t->offAnims & 3) || (t->offSub & 1)) return 0;
    if ((uint64_t)t->offAnims + (uint64_t)t->animCount * sizeof(W3dUvAnim) > size) return 0;
    if ((uint64_t)t->offSub + (uint64_t)h->submeshCount * 2u > size) return 0;
    const W3dUvAnim* a = (const W3dUvAnim*)(blob + t->offAnims);
    for (uint32_t i = 0; i < t->animCount; ++i)
        if (!a[i].periodMs || a[i].keyCount < 2 || a[i].keyCount > W3D_UVA_MAX_KEYS || (a[i].offKeys & 3) ||
            (uint64_t)a[i].offKeys + (uint64_t)a[i].keyCount * sizeof(W3dUvKey) > size)
            return 0;
    return t;
}
// The animation of submesh s (null: it stands still).
static inline const W3dUvAnim* w3d_uv_of(const uint8_t* blob, const W3dUvAnimTable* t, uint32_t s) {
    const uint16_t i = ((const uint16_t*)(blob + t->offSub))[s];
    return i < t->animCount ? (const W3dUvAnim*)(blob + t->offAnims) + i : 0;
}
// The shader's two rows {m00, m01, b, 0} / {m10, m11, b, 0} for the vertex's (u, v) as stored (v flipped: t = 1 - v) at timeMs:
// uv' = M * uv + b. Derivation: with F(x) = (x.u, 1 - x.v), P' = F(R S (F(P) - c) + c + d), L = diag(1, -1).
static inline void w3d_uv_rows(const uint8_t* blob, const W3dUvAnim* a, uint32_t timeMs, float row0[4], float row1[4]) {
    const W3dUvKey* k = (const W3dUvKey*)(blob + a->offKeys);
    const float pos = (float)(timeMs % a->periodMs) / (float)a->periodMs * (float)(a->keyCount - 1);
    uint32_t i = (uint32_t)pos;
    if (i >= (uint32_t)a->keyCount - 1) i = a->keyCount - 2;
    const float f = pos - (float)i;
    float v[5];
    for (int c = 0; c < 5; ++c) v[c] = ((const float*)&k[i])[c] * (1.0f - f) + ((const float*)&k[i + 1])[c] * f;
    // A = R(rot) * diag(su, sv) in the M2's UV space
    const float cs = cosf(v[2]), sn = sinf(v[2]);
    const float a00 = cs * v[3], a01 = -sn * v[4], a10 = sn * v[3], a11 = cs * v[4];
    // M = L A L
    row0[0] = a00;  row0[1] = -a01; row1[0] = -a10; row1[1] = a11;
    // b = L A (F(0) - c) + L (c + d) + (0, 1), with F(0) - c = (-0.5, 0.5)
    const float tx = a00 * -0.5f + a01 * 0.5f, ty = a10 * -0.5f + a11 * 0.5f;
    row0[2] = tx + 0.5f + v[0];
    row1[2] = -(ty + 0.5f + v[1]) + 1.0f;
    row0[3] = row1[3] = 0.0f;
}

// ---------------------------------------------------------------- placements
typedef struct {
    uint32_t modelId;             // MODL entry id
    float    pos[3];              // render space
    float    rot[3];              // radians; matrix = T * Rz(rot[2]) * Ry(rot[1]) * Rx(rot[0]) * S
    float    scale;
} W3dPlacement;                   // 32 bytes

typedef struct {
    uint32_t count;
    uint32_t pad[3];
    // W3dPlacement[count]
} W3dPlacementHeader;

// Optional sparse lighting trailer. Legacy readers still see the same
// 16-byte header and 32-byte placement records. pad[0] is the tag,
// pad[1] the number of entries, pad[2] the byte offset of the trailer.
// A building's furniture in a room does not take the zone's light: its own colour (MODD) stands in for the sun and the building's
// (MOHD) for the ambient. Revision 25 keeps both ("PLT2"; "PLT1" was one flat colour and is no longer read).
#define W3D_PL_LIGHT_TAG 0x32544c50u
typedef struct {
    uint32_t placementIndex;
    uint8_t rgba[4];              // the light from the sun's side (alpha: as authored, unused)
    uint8_t ambient[4];           // the light all around (alpha 0)
} W3dPlacementLight;              // 12 bytes

static inline const W3dPlacementLight* w3d_placement_lights(const uint8_t* blob, uint32_t size, uint32_t* count) {
    if (count) *count = 0;
    if (!blob || size < sizeof(W3dPlacementHeader)) return 0;
    const W3dPlacementHeader* h = (const W3dPlacementHeader*)blob;
    const uint64_t base = sizeof(*h) + (uint64_t)h->count * sizeof(W3dPlacement);
    if (base > size || h->pad[0] != W3D_PL_LIGHT_TAG || !h->pad[1] ||
        h->pad[1] > h->count || h->pad[2] != base ||
        base + (uint64_t)h->pad[1] * sizeof(W3dPlacementLight) > size) return 0;
    const W3dPlacementLight* lights = (const W3dPlacementLight*)(blob + h->pad[2]);
    for (uint32_t i = 0; i < h->pad[1]; ++i)
        if (lights[i].placementIndex >= h->count ||
            (i && lights[i-1].placementIndex >= lights[i].placementIndex)) return 0;
    if (count) *count = h->pad[1];
    return lights;
}


// 6.59: a game object whose model is a building (GameObjectDisplayInfo -> .wmo: Turtle WoW places its new houses, towers and ruins
// this way). The WMO's groups (MODL entries, as the buildings of the tiles) and the furniture of its doodad set 0 as placements in
// the object's own space (the object's matrix T(pos) * Rz(yaw) * S(scale) in front of each), then its collision triangles in the
// same space (floors and walls alike, 9 floats each; the client sorts them by their normal).
typedef struct {
    uint32_t partCount;
    uint32_t collTriCount;
    float    radius;              // around the object's origin, every part and triangle inside
    float    bmin[3], bmax[3];    // of the collision triangles (object space)
    uint32_t lightCount;          // parts lit as furniture in a room (revision 25; 0 before)
    // W3dPlacement[partCount]; float[collTriCount * 9]; W3dPlacementLight[lightCount] (ascending part index)
} W3dObjWmoHeader;                // 40 bytes
// 6.59c: what the client can use - the converter writes nothing bigger (a whole city or dungeon as an object: its collision grid
// is a tile's, 533 yd, and thousands of parts would stall the frame)
#define W3D_OBJWMO_MAX_PARTS  4096u
#define W3D_OBJWMO_MAX_COLL   200000u
#define W3D_OBJWMO_MAX_EXTENT 531.0f   /* yd, x and y of the collision box */
static inline int w3d_objwmo_valid(const uint8_t* b, uint32_t size) {
    if (!b || size < sizeof(W3dObjWmoHeader)) return 0;
    const W3dObjWmoHeader* h = (const W3dObjWmoHeader*)b;
    if (h->partCount > W3D_OBJWMO_MAX_PARTS || h->collTriCount > W3D_OBJWMO_MAX_COLL || h->lightCount > h->partCount) return 0;
    const uint64_t offLights = sizeof(W3dObjWmoHeader) + (uint64_t)h->partCount * sizeof(W3dPlacement) + (uint64_t)h->collTriCount * 36u;
    if (offLights + (uint64_t)h->lightCount * sizeof(W3dPlacementLight) > size) return 0;
    const W3dPlacementLight* l = (const W3dPlacementLight*)(b + offLights);
    for (uint32_t i = 0; i < h->lightCount; ++i)
        if (l[i].placementIndex >= h->partCount || (i && l[i-1].placementIndex >= l[i].placementIndex)) return 0;
    return 1;
}
static inline const W3dPlacementLight* w3d_objwmo_lights(const uint8_t* b) {   // (a valid entry)
    const W3dObjWmoHeader* h = (const W3dObjWmoHeader*)b;
    return (const W3dPlacementLight*)(b + sizeof(*h) + (size_t)h->partCount * sizeof(W3dPlacement) + (size_t)h->collTriCount * 36u);
}

// ---------------------------------------------------------------- water
// Liquid surfaces of one tile: the terrain's (MCLQ) and the buildings' (WMO MLIQ) that the tile owns.
// Vertices use the terrain vertex layout: rgb = the liquid's colour (Light.dbc river / ocean colour,
// shallow -> deep), a = opacity (by depth), uv = world-aligned tiling. Same id as the tile's TERR entry.
// Since stage 5.26 the textures are the game's own animated ones (XTextures\river\lake_a.N.blp, ocean_h, lava,
// slime): the batch's frames are 'frames' consecutive entries of the texture id table starting at 'tex',
// shown W3D_WATER_FRAME_MS each (frames == 0 in older packs: one procedural texture).
enum W3dLiquid { W3D_LIQUID_WATER = 0, W3D_LIQUID_OCEAN = 1, W3D_LIQUID_MAGMA = 2, W3D_LIQUID_SLIME = 3 };
#define W3D_WATER_FRAME_MS 60u        // 30 frames: the 1.8 s cycle of the original

typedef struct {
    uint8_t  liquid;              // W3dLiquid
    uint8_t  frames;              // animation frames (0 or 1 = a still texture)
    uint16_t tex;                 // index into the water texture id table (first frame)
    uint32_t firstIndex;
    uint32_t indexCount;
    float    bmin[3], bmax[3];    // tile-local
} W3dWaterBatch;                  // 36 bytes

typedef struct {
    uint32_t tileX, tileY;
    float    origin[3];           // same convention as W3dTerrainHeader
    float    posScale[3];
    float    posOffset[3];
    uint32_t vertexCount, indexCount, batchCount, texCount;
    uint32_t offTexIds, offBatches, offVertices, offIndices;
} W3dWaterHeader;

// ---------------------------------------------------------------- liquid query (stage 5.26)
// Where the liquids of one tile are and how high, for movement (swimming, water walking, falling into water) and the
// underwater view; CPU data (heap). The tile is the 128 x 128 grid of liquid cells (4.17 yd, the MCLQ / MLIQ cell):
//   gx = (maxX - x) / W3D_LIQ_CELL (rows, render -x), gy = (maxY - y) / W3D_LIQ_CELL (columns, render -y),
//   chunk = (gx / 8) * 16 + gy / 8 (the ADT's MCNK order), cell = (gx % 8) * 8 + gy % 8,
// corner heights [row 0..8][col 0..8] of a chunk, bilinear inside a cell; a chunk where two surfaces meet (a river
// beside lava, a pool of a building over a lake) keeps four corners per cell instead (W3D_LIQ_PERCELL). Building
// liquids are rasterised into the same grid (a cell is wet when its centre is over a wet MLIQ cell, flat at the
// height there); a cell covered twice takes the higher surface.
#define W3D_LIQ_CELL  (533.33333f / 128.0f)
#define W3D_LIQ_DRY   0xFFu
#define W3D_LIQ_KIND  0x03u       // W3dLiquid
#define W3D_LIQ_DEEP  0x04u       // deep water: fatigue (MCLQ "dark water" 0x80)
#define W3D_LIQ_WMO   0x08u       // from a building: no cave test against the terrain
#define W3D_LIQ_FLAT  0xFFFFFFFFu // W3dLiquidChunk.offHeights: every corner at 'base'
#define W3D_LIQ_PERCELL 0x80000000u   // offHeights bit: int16_t[64][4] (corners (r,k) (r,k+1) (r+1,k) (r+1,k+1)) instead of [81]
typedef struct {
    uint8_t  cell[64];            // W3D_LIQ_* per cell, W3D_LIQ_DRY = no liquid
    float    base;                // corner height = base + h / 32
    uint32_t offHeights;          // int16_t[81] (| W3D_LIQ_PERCELL: [64][4]) from the start of the blob, or W3D_LIQ_FLAT
} W3dLiquidChunk;                 // 72 bytes

typedef struct {
    uint8_t  close[4], far_[4];   // surface colour, shallow / deep (rgb, a unused)
    uint8_t  fog[4];              // under the surface
    float    fogEnd;              // yards of sight under the surface
} W3dLiquidLook;                  // 16 bytes

typedef struct {
    uint32_t tileX, tileY;
    float    maxX, maxY;          // render-space corner of the tile where gx = gy = 0
    uint32_t chunkCount;
    uint32_t offChunkIndex;       // uint16_t[256]: chunk record or 0xFFFF (dry)
    uint32_t offChunks;           // W3dLiquidChunk[chunkCount]
    uint32_t pad;
    W3dLiquidLook look[4];        // by W3dLiquid (Light.dbc of the tile at noon; magma / slime: fixed)
} W3dLiquidHeader;

// ---------------------------------------------------------------- collision (floors + walls)
// Collision triangles of buildings (WMO collision faces) and doodads (M2 bounding
// triangles) that touch one tile, clipped to it. |normal.z| >= 0.5 = floor (ground
// height), steeper = wall (flags & W3D_COLL_WALL, horizontal push-out). Packs from
// before walls hold floors only (flags 0). CPU data: the 3DS reads it into ordinary
// heap memory. Same id as the tile's TERR entry.
//   x = origin[0] + qx * W3D_COLL_XY_SCALE, y likewise, z = origin[2] + qz * zScale
// A uniform grid of gridN x gridN cells over the tile lists the triangles overlapping
// each cell: cellStart[c] .. cellStart[c + 1] index into triIndex[].
#define W3D_COLL_XY_SCALE (533.33333f / 65535.0f)

typedef struct {
    uint16_t x[3], y[3];          // tile-local, * W3D_COLL_XY_SCALE
    int16_t  z[3];                // * zScale, relative to origin[2]
    uint16_t flags;               // W3D_COLL_*
} W3dCollTri;                     // 20 bytes
#define W3D_COLL_WALL 1u          // steep face: not a floor, blocks horizontal movement
#define W3D_COLL_M2   2u          // from a doodad (M2) rather than a building (statistics only)
#define W3D_COLL_FLOOR_ONLY 4u    // revision 22 (stage 2b): detail-flagged walkable WMO face. It may catch a
                                  // fall / hold a walker up only when no regular floor is within a step height
                                  // underneath it; it never blocks horizontal movement, never acts as a ceiling,
                                  // and never lifts a walker up onto itself from below (w3d_collision.h).

typedef struct {
    uint32_t tileX, tileY;
    float    origin[3];           // tile min corner (x, y) and the z the int16 heights are relative to
    float    zScale;
    uint32_t gridN;               // cells per tile edge (32 or 64)
    uint32_t triCount, indexCount;
    uint32_t offCells;            // uint32_t[gridN * gridN + 1]
    uint32_t offIndex;            // uint32_t[indexCount]
    uint32_t offTris;             // W3dCollTri[triCount]
    uint32_t offMeta;             // uint32_t[triCount] packed source metadata (below); 0 = none
    uint32_t metaVersion;         // 0 = no metadata (legacy packs, runtime-built object collision), 1 = packed words
} W3dCollHeader;                  // 56 bytes (48 before revision 21: offCells then pointed at byte 48)

// Per-triangle source metadata (revision 21, floor-collision stage 2a): where a COLL triangle came from,
// preserved so later stages can filter walls selectively without dropping floors at bake time. Nothing in
// the movement queries reads it yet; it is diagnostics/filter input only. One packed word per triangle:
//   bits  0.. 7  MOPY flags byte of the source WMO face (0x04 detail, 0x08 collision, 0x20 render, ...)
//   bits  8..15  MOPY material byte (0xFF = collision-only face, in no render batch)
//   bits 16..27  WMO group index within its root (clamped to 0xFFF; ambiguous across buildings on a tile)
//   bits 28..31  W3D_COLL_META_* flags
// A zero word (doodad triangles, unknown source) has no VALID bit and means "no metadata".
#define W3D_COLL_META_VALID    0x10000000u   // word describes a WMO source face
#define W3D_COLL_META_INTERIOR 0x20000000u   // source group is flagged interior (MOGP 0x2000)
#define W3D_COLL_META_BSP      0x40000000u   // source face is referenced by the group's BSP (MOBR)
#define W3D_COLL_META_EXTERIOR 0x80000000u   // source group is flagged exterior (MOGP 0x8)
#define W3D_COLL_META_VERSION  1u
static inline uint32_t w3d_coll_meta_pack(uint32_t mopyFlags, uint32_t material, uint32_t group, uint32_t metaFlags) {
    return (mopyFlags & 0xFFu) | ((material & 0xFFu) << 8) | ((group > 0xFFFu ? 0xFFFu : group) << 16) |
           (metaFlags & 0xF0000000u) | W3D_COLL_META_VALID;
}
static inline uint32_t w3d_coll_meta_mopy(uint32_t m) { return m & 0xFFu; }
static inline uint32_t w3d_coll_meta_material(uint32_t m) { return (m >> 8) & 0xFFu; }
static inline uint32_t w3d_coll_meta_group(uint32_t m) { return (m >> 16) & 0xFFFu; }
// Metadata word of triangle i of a COLL blob, or 0 when the blob carries none. Legacy (pre-21) blobs have a
// 48-byte header, so their first cell word sits where offMeta now is: offCells below the new header size is
// the tell, and such blobs report no metadata instead of reading cell data as metadata. Callers must only
// pass blobs that passed validation (or were built by this code); no size is available here to re-check.
static inline uint32_t w3d_coll_meta_at(const uint8_t* blob, uint32_t i) {
    if (!blob) return 0;
    const W3dCollHeader* h = (const W3dCollHeader*)blob;
    if (h->metaVersion != W3D_COLL_META_VERSION || h->offCells < sizeof(W3dCollHeader) || !h->offMeta || i >= h->triCount)
        return 0;
    uint32_t m;
    memcpy(&m, blob + h->offMeta + (size_t)i * 4, 4);
    return m;
}

// ---------------------------------------------------------------- creatures (stage 5.3/5.4)
// Skinned model: bind-pose vertices with up to 2 bone influences, drawn in
// submeshes whose bones fit one palette (<= W3D_PALETTE_BONES) so the vertex
// shader holds the palette as 3 vec4 rows per bone. Bone indices in vertices
// are palette-local and pre-multiplied by 3 (the uniform row offset).
//
// Animation is baked at W3D_ANIM_FPS: for every sequence and bone three
// channels (rotation, translation, scale) each point into the int16 key pool:
//   W3D_CHAN_NONE        -> identity rotation / zero translation / unit scale
//   off                  -> one constant key
//   off | W3D_CHAN_ANIM  -> 'frames' keys (one per sample)
// rotation keys: 4 x int16 quaternion (x, y, z, w) * 1/32767
// translation keys: 3 x int16 * transScale; scale keys: 3 x int16 * 1/4096
// Bone matrix (WoWee computeBoneMatrices): parent * T(pivot) * T(t) * R(q) * S(s) * T(-pivot).
#define W3D_PALETTE_BONES 24
#define W3D_ANIM_FPS 30.0f
#define W3D_CHAN_NONE 0xFFFFFFFFu
#define W3D_CHAN_ANIM 0x80000000u
#define W3D_SCALE_KEY (1.0f / 4096.0f)

// Animation ids (AnimationData.dbc); the converter keeps the list in creature_model.cpp (creatureAnimIds).
enum W3dAnimId {
    W3D_ANIM_STAND = 0, W3D_ANIM_DEATH = 1, W3D_ANIM_SPELL = 2, W3D_ANIM_WALK = 4, W3D_ANIM_RUN = 5, W3D_ANIM_DEAD = 6,
    W3D_ANIM_RISE = 7, W3D_ANIM_STAND_WOUND = 8, W3D_ANIM_COMBAT_WOUND = 9, W3D_ANIM_COMBAT_CRITICAL = 10,
    W3D_ANIM_SHUFFLE_LEFT = 11, W3D_ANIM_SHUFFLE_RIGHT = 12, W3D_ANIM_WALK_BACKWARDS = 13, W3D_ANIM_STUN = 14,
    W3D_ANIM_ATTACK_UNARMED = 16, W3D_ANIM_ATTACK_1H = 17, W3D_ANIM_ATTACK_2H = 18, W3D_ANIM_ATTACK_2HL = 19,
    W3D_ANIM_PARRY_UNARMED = 20, W3D_ANIM_PARRY_1H = 21, W3D_ANIM_PARRY_2H = 22, W3D_ANIM_PARRY_2HL = 23,
    W3D_ANIM_SHIELD_BLOCK = 24, W3D_ANIM_READY_UNARMED = 25, W3D_ANIM_READY_1H = 26, W3D_ANIM_READY_2H = 27,
    W3D_ANIM_READY_2HL = 28, W3D_ANIM_READY_BOW = 29, W3D_ANIM_DODGE = 30, W3D_ANIM_SPELL_PRECAST = 31,
    W3D_ANIM_SPELL_CAST = 32, W3D_ANIM_NPC_WELCOME = 34, W3D_ANIM_NPC_GOODBYE = 35, W3D_ANIM_BLOCK = 36,
    W3D_ANIM_JUMP_START = 37, W3D_ANIM_JUMP = 38, W3D_ANIM_JUMP_END = 39, W3D_ANIM_FALL = 40,
    W3D_ANIM_SWIM_IDLE = 41, W3D_ANIM_SWIM = 42, W3D_ANIM_SWIM_LEFT = 43, W3D_ANIM_SWIM_RIGHT = 44,
    W3D_ANIM_SWIM_BACKWARDS = 45, W3D_ANIM_ATTACK_BOW = 46, W3D_ANIM_FIRE_BOW = 47, W3D_ANIM_READY_RIFLE = 48,
    W3D_ANIM_ATTACK_RIFLE = 49, W3D_ANIM_LOOT = 50, W3D_ANIM_READY_SPELL_DIRECTED = 51, W3D_ANIM_READY_SPELL_OMNI = 52,
    W3D_ANIM_SPELL_CAST_DIRECTED = 53, W3D_ANIM_SPELL_CAST_OMNI = 54, W3D_ANIM_BATTLE_ROAR = 55,
    W3D_ANIM_EMOTE_TALK = 60, W3D_ANIM_ATTACK_OFF = 87, W3D_ANIM_SHEATHE = 89, W3D_ANIM_HIP_SHEATHE = 90, W3D_ANIM_MOUNT = 91, W3D_ANIM_FLY = 135,
    W3D_ANIM_SIT_GROUND_DOWN = 96, W3D_ANIM_SIT_GROUND = 97, W3D_ANIM_SIT_GROUND_UP = 98,
    W3D_ANIM_SLEEP_DOWN = 99, W3D_ANIM_SLEEP = 100, W3D_ANIM_SLEEP_UP = 101,
    W3D_ANIM_SIT_CHAIR_LOW = 102, W3D_ANIM_SIT_CHAIR_MED = 103, W3D_ANIM_SIT_CHAIR_HIGH = 104,
    W3D_ANIM_LOAD_BOW = 105, W3D_ANIM_LOAD_RIFLE = 106,   // reach / notch / draw (the start of an aimed shot)
    W3D_ANIM_ATTACK_THROWN = 107, W3D_ANIM_READY_THROWN = 108,
    W3D_ANIM_HOLD_BOW = 109, W3D_ANIM_HOLD_RIFLE = 110,   // held at full draw while aiming
    W3D_ANIM_HOLD_THROWN = 111, W3D_ANIM_LOAD_THROWN = 112,
    W3D_ANIM_KNEEL_START = 114, W3D_ANIM_KNEEL_LOOP = 115, W3D_ANIM_KNEEL_END = 116,
    W3D_ANIM_STEALTH_WALK = 119, W3D_ANIM_STEALTH_STAND = 120,
    W3D_ANIM_CHANNEL_CAST_DIRECTED = 124, W3D_ANIM_CHANNEL_CAST_OMNI = 125,
    W3D_ANIM_SPAWN = 145, W3D_ANIM_CLOSE = 146, W3D_ANIM_CLOSED = 147, W3D_ANIM_OPEN = 148, W3D_ANIM_OPENED = 149,   // doors, chests (5.41)
    W3D_ANIM_JUMP_LAND_RUN = 187,   // landing at a run (forward / strafe); player models carry it, creature blobs do not (#189)
};

typedef struct {
    int16_t x, y, z, w;           // * posScale + posOffset (bind pose, model space)
    int8_t  nx, ny, nz, pad;
    int16_t u, v;                 // * W3D_MODEL_UV_SCALE, v-flipped
    uint8_t bone[2];              // palette-local bone index * 3
    uint8_t weight[2];            // 0..255, sum 255
} W3dSkinVertex;                  // 20 bytes

typedef struct {
    uint16_t texSlot;             // index into W3dCreatureTex[] (W3D_NO_TEXTURE = untextured)
    uint8_t  blend, flags;        // W3dBlend, W3D_SUBF_*
    uint16_t geoset;              // M2 submesh id (character models select geosets per display)
    uint16_t palette;             // index into W3dBonePalette[]
    uint32_t firstIndex, indexCount;
} W3dSkinSubmesh;                 // 16 bytes

typedef struct {
    uint16_t count;
    uint16_t bones[W3D_PALETTE_BONES];   // global bone indices
    uint16_t pad;
} W3dBonePalette;                 // 52 bytes

typedef struct {
    int16_t  parent;              // -1 = root; always < own index
    uint16_t flags;               // M2 bone flags
    float    pivot[3];
} W3dBone;                        // 16 bytes

typedef struct {
    uint16_t animId;              // W3dAnimId; | W3D_ANIM_VARIANT: another variation of that animation (see below)
    uint16_t frames;              // samples (>= 1), evenly spaced over [0, durationMs] (~W3D_ANIM_FPS)
    uint32_t durationMs;
    float    moveSpeed;           // yd/s the animation was authored for (walk/run playback rate); a variant: its chance (0..1)
    uint32_t offChannels;         // uint32_t[boneCount * 3]: rotation, translation, scale per bone
} W3dAnimSeq;                     // 16 bytes
// Data revision 8 (issue #50): the other variations of a few animations (W3D_ANIM_VARIANT_IDS: the jump - a night elf's
// somersault is a variation of her jump) are kept as extra sequences, animId = id | W3D_ANIM_VARIANT, moveSpeed = the share
// of the M2 frequency it had among the variations of that id. w3d_find_seq(id) still finds the first variation; the client
// rolls w3d_pick_variant when it starts one (the original client picks a variation by its frequency).
#define W3D_ANIM_VARIANT 0x8000u

enum W3dCreatureTexKind { W3D_CTEX_FIXED = 0, W3D_CTEX_SKIN1 = 1, W3D_CTEX_SKIN2 = 2, W3D_CTEX_SKIN3 = 3,
                          W3D_CTEX_BODY = 4, W3D_CTEX_HAIR = 5, W3D_CTEX_CAPE = 6, W3D_CTEX_NONE = 255 };
#define W3D_CTEX_KINDS 7             // SKIN1..3, BODY, HAIR, CAPE use CreatureDisplay::tex[kind - 1]
typedef struct {
    uint8_t  kind;                // W3dCreatureTexKind (per-display kinds are filled from W3dDisplay)
    uint8_t  blendAlpha;          // texture needs alpha (alpha key / blend)
    uint16_t pad;
    uint32_t texId;               // TEX entry id for W3D_CTEX_FIXED
} W3dCreatureTex;                 // 8 bytes

typedef struct {
    float    posScale[3], posOffset[3];
    float    bmin[3], bmax[3];    // bind pose
    float    radius;              // around the origin, generous (animation)
    float    transScale;
    uint32_t vertexCount, indexCount, submeshCount, texCount;
    uint32_t boneCount, seqCount, paletteCount, keyCount;
    uint32_t offTex, offSubmeshes, offVertices, offIndices;
    uint32_t offPalettes, offBones, offSeqs, offKeys;
    int16_t  seatBone;            // mounts: the rider's seat (attachment 0/5/6/7/8), -1 = none
    uint16_t farPalette;          // 7.0: the palette (index + 1) every piece uses at LOD 2 (its own vertex copies there); 0 = none
    float    seat[3];             // the attachment's absolute bind-pose position, model space (not an offset from the bone's pivot; the seat bone's matrix is applied to it as-is)
    uint32_t attachCount;         // v5: attachment points worn items hang on (W3dAttach)
    uint32_t offAttach;
    uint32_t lodCount, offLods;   // stage 6.12: W3dSubLod[submeshCount] (absent in older blobs: offTex < sizeof)
} W3dCreatureHeader;
// 6.35: the parts the renderer indexes without further checks lie inside the blob, every bone palette has at most
// W3D_PALETTE_BONES bones (the skinning shader has room for that many: a larger count wrote bone matrices past citro3d's
// uniform array, over libctru's allocators and the GPU command buffer pointer) and every submesh names a palette.
static inline int w3d_creature_valid(const uint8_t* blob, uint32_t size) {
    if (!blob || size < sizeof(W3dCreatureHeader)) return 0;
    const W3dCreatureHeader* h = (const W3dCreatureHeader*)blob;
    if ((uint64_t)h->offSubmeshes + (uint64_t)h->submeshCount * sizeof(W3dSkinSubmesh) > size) return 0;
    if ((uint64_t)h->offPalettes + (uint64_t)h->paletteCount * sizeof(W3dBonePalette) > size) return 0;
    if ((uint64_t)h->offTex + (uint64_t)h->texCount * sizeof(W3dCreatureTex) > size) return 0;
    if ((uint64_t)h->offIndices + (uint64_t)h->indexCount * 2u > size) return 0;
    const W3dBonePalette* p = (const W3dBonePalette*)(blob + h->offPalettes);
    for (uint32_t i = 0; i < h->paletteCount; ++i)
        if (p[i].count > W3D_PALETTE_BONES) return 0;
    const W3dSkinSubmesh* s = (const W3dSkinSubmesh*)(blob + h->offSubmeshes);
    for (uint32_t i = 0; i < h->submeshCount; ++i)
        if ((uint64_t)s[i].firstIndex + s[i].indexCount > h->indexCount) return 0;
    return 1;
}
static inline const W3dSubLod* w3d_creature_lods(const uint8_t* blob, uint32_t size) {
    const W3dCreatureHeader* h = (const W3dCreatureHeader*)blob;
    if (size < sizeof(W3dCreatureHeader) || h->offTex < sizeof(W3dCreatureHeader) || h->offSubmeshes < sizeof(W3dCreatureHeader))
        return 0;
    return w3d_lods_check(blob, size, h->lodCount, h->offLods, h->submeshCount, h->indexCount);
}

// Attachment points of a character / creature model (M2 attachments the client uses): where an item model is
// hung. Position is in bind-pose model space; the item rides the bone: bone matrix * T(pos).
// Ids (M2): 0 shield, 1 right hand, 2 left hand, 5 right shoulder, 6 left shoulder, 11 helm, 12 back,
// 26 main-hand sheath, 27 off-hand sheath, 28 shield sheath, 30/31 large weapon left/right, 32/33 hip weapon left/right.
typedef struct {
    uint16_t id;
    int16_t  bone;
    float    pos[3];
} W3dAttach;                      // 16 bytes
enum W3dAttachId { W3D_ATT_SHIELD = 0, W3D_ATT_RHAND = 1, W3D_ATT_LHAND = 2, W3D_ATT_RSHOULDER = 5, W3D_ATT_LSHOULDER = 6,
                   W3D_ATT_HELM = 11, W3D_ATT_BACK = 12, W3D_ATT_SHEATH_MAIN = 26, W3D_ATT_SHEATH_OFF = 27,
                   W3D_ATT_SHEATH_SHIELD = 28, W3D_ATT_LARGE_LEFT = 30, W3D_ATT_LARGE_RIGHT = 31, W3D_ATT_HIP_LEFT = 32,
                   W3D_ATT_HIP_RIGHT = 33 };

// 6.92 (as WoWee's AppearanceComposer::weaponLocalTransform, tuned there against the live attachment 12): a two-hander / bow / gun
// sheathed on the back (attachment 12) gets this extra matrix after bone * T(point): T(-0.03, -0.10, 0) * Rx(33) * Ry(90) * Rx(90).
// Item models are authored along local X (the character's front-back axis): the blade is stood up, canted across the back and
// rolled flat against it. 3x4, row-major, like the bone poses. Every other sheathed item takes its orientation from the bone.
static inline void w3d_back_weapon_xform(float m[12]) {
    const float a = 33.0f * 3.14159265358979f / 180.0f;
    const float ca = cosf(a), sa = sinf(a);
    // Rx(33) * Ry(90) * Rx(90): Ry(90) = [[0,0,1],[0,1,0],[-1,0,0]], Rx(90) = [[1,0,0],[0,0,-1],[0,1,0]]
    // Ry*Rx = [[0,1,0],[0,0,-1],[-1,0,0]]
    const float yx[9] = {0, 1, 0, 0, 0, -1, -1, 0, 0};
    const float rx[9] = {1, 0, 0, 0, ca, -sa, 0, sa, ca};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) m[r * 4 + c] = rx[r * 3] * yx[c] + rx[r * 3 + 1] * yx[3 + c] + rx[r * 3 + 2] * yx[6 + c];
    m[3] = -0.03f; m[7] = -0.10f; m[11] = 0.0f;
}

#define W3D_DISPLAY_GEOSETS 32
typedef struct {
    uint32_t modelId;             // CMDL id
    float    scale;               // CreatureDisplayInfo scale
    uint32_t tex[5];              // TEX ids for W3D_CTEX_SKIN1..3, BODY, HAIR (0 = none)
    uint16_t geosetCount;         // 0 = every submesh
    uint16_t geosets[W3D_DISPLAY_GEOSETS];
    uint16_t modelScaleMilli;     // 6.78: CreatureModelData.ModelScale x 1000 (its part of 'scale'); 0 = older pack (not known)
} W3dDisplay;                     // 96 bytes

// 6.78: the size a unit is drawn at. The game's rule is model scale x display scale x the unit's OBJECT_FIELD_SCALE_X - but the
// MaNGOS family (vMaNGOS, CMaNGOS) already puts the display's scale (or creature_template.scale) into the unit's field, so multiplying
// by the display again shrank every scaled creature twice (perf log 6.74: unit 0.85 x display 0.85 = 0.72; a bat 0.40 x 0.10 = 0.04).
// When the server sends 1 it left the display's scale to the client (WoWee's server): model x display. Otherwise the server's value is
// the creature's size, and only the model's own scale is added.
static inline float w3d_unit_draw_scale(float unit, const W3dDisplay* d) {
    const float ds = d && d->scale > 0.01f ? d->scale : 1.0f;   // display x model (the converter multiplies them since 6.60)
    if (!(unit > 0.01f)) unit = 1.0f;
    if (unit > 0.99f && unit < 1.01f) return ds;
    if (d && d->modelScaleMilli) return unit * ((float)d->modelScaleMilli / 1000.0f);
    if (unit > ds - 0.011f && unit < ds + 0.011f) return unit;  // (older pack: the same number twice is the display's scale)
    return unit * ds;
}

// ---------------------------------------------------------------- glue screens (stage 5.29)
// The 3D scenes behind the login screen and the character screens: Interface\Glues\Models\UI_*.m2 converted as one static
// MODL, with the camera and the character's mark the artist put into the model (M2 camera 0, attachment 0). The entry id
// says which screen: W3D_GLUE_MAINMENU, else the race id (1..8) of the character screens (Gnome and Troll share the Dwarf and
// Orc scenes, as in the game). Coordinates are the model's own (drawn at the origin, unrotated).
enum { W3D_GLUE_MAINMENU = 0 };
enum { W3D_GLUE_HAS_STAND = 1, W3D_GLUE_HAS_CAMERA = 2 };
typedef struct {
    uint32_t modelId;             // MODL id, 0 = none
    float    camPos[3], camTarget[3];
    float    fov;                 // the M2 camera's diagonal field of view (radians), 0 = unknown
    float    nearClip, farClip;
    float    stand[3];            // where the character stands
    uint32_t flags;               // W3D_GLUE_HAS_*
    float    radius;              // of the scene's vertices around the origin
    uint32_t reserved[3];
} W3dGlueScene;                   // 76 bytes

// ---------------------------------------------------------------- player characters (stage 5.5)
// A player is drawn with its race model (CMDL) and a body texture composited on the 3DS
// from CharSections layers chosen by PLAYER_BYTES (skin, face, hair style/colour) and
// PLAYER_BYTES_2 (facial hair): base skin, underwear, face lower/upper, facial hair
// lower/upper. The atlas is the game's 256x256 layout at half size (W3D_CHAR_ATLAS);
// each layer is a CIMG entry placed at its region. Hair texture = ordinary TEX entry.
#define W3D_CHAR_ATLAS 128

enum W3dCharSectionKind { W3D_CSEC_SKIN = 0, W3D_CSEC_FACE = 1, W3D_CSEC_FACIAL_HAIR = 2, W3D_CSEC_HAIR = 3,
                          W3D_CSEC_UNDERWEAR = 4 };

typedef struct {
    uint16_t w, h;                // pixels
    uint16_t x, y;                // top-left in the W3D_CHAR_ATLAS atlas
    // followed by w*h uint16 RGBA4 (0xRGBA), rows top to bottom, no tiling
} W3dCharImage;

typedef struct {
    uint8_t  kind;                // W3dCharSectionKind
    uint8_t  variation;           // face / facial hair / hair style (0 for skin, underwear)
    uint8_t  color;               // skin colour (skin, face, underwear) or hair colour
    uint8_t  pad;
    uint32_t img[2];              // CIMG ids, 0 = none. skin: base; face: lower, upper; facial hair: lower,
                                  // upper; underwear: pelvis, torso; hair: img[0] = TEX id
} W3dCharSection;                 // 12 bytes

typedef struct {
    uint8_t  kind;                // 0 = hair style (CharHairGeosets), 1 = facial hair (CharacterFacialHairStyles)
    uint8_t  variation;
    uint16_t g[3];                // hair: g[0] = scalp geoset (1 = bald); facial: 1xx, 2xx, 3xx variants (0..99)
} W3dCharStyle;                   // 8 bytes

typedef struct {
    uint32_t race, sex;           // ChrRaces id, 0 male / 1 female
    uint32_t modelId;             // CMDL id of the race model
    float    scale;               // CreatureDisplayInfo scale of the race's native display (1 if unknown)
    uint32_t sectionCount, styleCount;
    uint32_t offSections, offStyles;
} W3dCharHeader;

static inline uint32_t w3d_char_id(uint32_t race, uint32_t sex) { return race * 2u + (sex & 1u); }


// ---------------------------------------------------------------- worn items (stage 5.19)
// ItemDisplayInfo rows converted for the 3DS. A player's body texture gets the armour painted into the same
// 128x128 atlas as the skin (CIMG layers, placed by region, composited in slot order); the model parts are
// ordinary static MODL entries (baked with the display's texture) hung on the character model's attachments.
//   region   atlas rect at 256x256 (the game's)      halved here
//   0 arm upper   (  0,   0, 128, 64)
//   1 arm lower   (  0,  64, 128, 64)
//   2 hand        (  0, 128, 128, 32)
//   3 torso upper (128,   0, 128, 64)
//   4 torso lower (128,  64, 128, 32)
//   5 leg upper   (128,  96, 128, 64)
//   6 leg lower   (128, 160, 128, 64)
//   7 foot        (128, 224, 128, 32)
#define W3D_ITEM_REGIONS 8
#define W3D_ITEM_HELMS 16            // helmet models per race / sex: index (race - 1) * 2 + sex, races 1..8

// Equipment slots of the player (PLAYER_VISIBLE_ITEM / inventory slot numbers).
enum W3dEquipSlot { W3D_EQ_HEAD = 0, W3D_EQ_NECK = 1, W3D_EQ_SHOULDERS = 2, W3D_EQ_SHIRT = 3, W3D_EQ_CHEST = 4,
                    W3D_EQ_WAIST = 5, W3D_EQ_LEGS = 6, W3D_EQ_FEET = 7, W3D_EQ_WRISTS = 8, W3D_EQ_HANDS = 9,
                    W3D_EQ_FINGER1 = 10, W3D_EQ_FINGER2 = 11, W3D_EQ_TRINKET1 = 12, W3D_EQ_TRINKET2 = 13,
                    W3D_EQ_BACK = 14, W3D_EQ_MAINHAND = 15, W3D_EQ_OFFHAND = 16, W3D_EQ_RANGED = 17,
                    W3D_EQ_TABARD = 18, W3D_EQ_SLOTS = 19 };

typedef struct {
    uint8_t  gg[3];               // ItemDisplayInfo GeosetGroup1..3 (0 = leaves the group alone), clamped to 0..20
    uint8_t  hideHair;            // helmet: bit 0 hides a man's hair, bit 1 a woman's
    uint32_t img[2][W3D_ITEM_REGIONS];   // [sex][region] CIMG ids (0 = none): <name>_M / _F, else _U, else the bare name
    uint32_t cape[2];             // TEX ids of the cloak texture [sex] (0 = none)
    uint32_t model[2];            // MODL ids: [0] the weapon / shield / left shoulder (the left model, else the right),
                                  // [1] the right shoulder; for a bow display (issue #148) the drawn pose of [0]
                                  // (string at full draw, 0 = the M2 had no moving draw sequence)
    uint32_t helm[W3D_ITEM_HELMS];   // MODL ids of the helmet per race / sex (0 = no model for that body)
} W3dItemDisplay;                 // 148 bytes

static inline int w3d_item_valid(const uint8_t* blob, uint32_t size) { (void)blob; return size >= sizeof(W3dItemDisplay); }

// Entry id of a tile's TERR / PLCM / WATR / COLL / LIQD entries.
static inline uint32_t w3d_tile_id(uint32_t tileX, uint32_t tileY) { return tileX * 64u + tileY; }

// ---------------------------------------------------------------- helpers
static inline uint32_t w3d_fnv1a(const char* s) {
    uint32_t h = 2166136261u;
    for (; *s; ++s) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if (c == '\\') c = '/';
        h ^= (uint8_t)c;
        h *= 16777619u;
    }
    return h;
}

// Bytes taken by one mip level in GPU layout.
static inline uint32_t w3d_tex_level_size(uint32_t w, uint32_t h, uint8_t fmt) {
    switch (fmt) {
        case W3D_TEX_ETC1:   return w * h / 2;
        case W3D_TEX_DXT1:   return w * h / 2;
        case W3D_TEX_DXT3:   return w * h;
        case W3D_TEX_DXT5:   return w * h;
        case W3D_TEX_ETC1A4: return w * h;
        case 5:              return w * h;   // W3D_TEX_A8 (w3d_ui.h)
        default:             return w * h * 2;
    }
}
