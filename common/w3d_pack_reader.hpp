#pragma once
#include "w3d_format.h"
#include <cstdio>
#include <vector>

inline bool readPackIndex(const char* p, std::vector<W3dEntry>& out, W3dPackInfo* info, char* err, size_t errLen) {
    FILE* f = fopen(p, "rb");
    if (!f) { snprintf(err, errLen, "cannot open %s", p); return false; }
    W3dPackHeader h;
    bool ok = fread(&h, 1, sizeof h, f) == sizeof h && h.magic == W3DP_MAGIC;
    if (!ok) snprintf(err, errLen, "%s: not a W3DP pack", p);
    else if (h.version != W3DP_VERSION) {
        snprintf(err, errLen, "pack version %lu, need %u: re-run the converter", (unsigned long)h.version, W3DP_VERSION);
        ok = false;
    }
    if (ok) {
        // Validate the on-disk index before using its untrusted count to
        // allocate memory. All writer payloads precede the index.
        const bool endOk = fseek(f, 0, SEEK_END) == 0;
        const long length = endOk ? ftell(f) : -1;
        const uint64_t indexEnd = uint64_t(h.indexOffset) + uint64_t(h.entryCount) * sizeof(W3dEntry);
        constexpr uint32_t maxEntries = 2000000; // 32 MB of index alone; beyond Vita's practical budget
        ok = length >= 0 && h.indexOffset >= sizeof(W3dPackHeader) &&
             h.entryCount <= maxEntries && indexEnd <= uint64_t(length);
        if (ok) {
            out.resize(h.entryCount);
            ok = fseek(f, h.indexOffset, SEEK_SET) == 0 && fread(out.data(), sizeof(W3dEntry), h.entryCount, f) == h.entryCount;
        }
        if (ok) for (const auto& e : out) {
            if (e.offset < sizeof(W3dPackHeader) || uint64_t(e.offset) + e.size > h.indexOffset ||
                ((e.type == W3D_ENTRY_TERRAIN || e.type == W3D_ENTRY_GROUND || e.type == W3D_ENTRY_COLLISION || e.type == W3D_ENTRY_LIQUID) && e.id >= 4096)) {
                ok = false;
                break;
            }
        }
        if (!ok) { out.clear(); snprintf(err, errLen, "%s: bad pack index or entry range", p); }
    }
    *info = W3dPackInfo{};
    bool seenInfo = false;
    if (ok)
        for (const W3dEntry& e : out)
            if (e.type == W3D_ENTRY_PACKINFO) {
                if (seenInfo || e.id != 0 || e.size < sizeof(W3dPackInfo) ||
                    fseek(f, e.offset, SEEK_SET) != 0 || fread(info, sizeof *info, 1, f) != 1 ||
                    info->kind > W3D_PACK_UPDATE) {
                    snprintf(err, errLen, "%s: malformed PINF metadata", p);
                    ok = false;
                    break;
                }
                seenInfo = true;
            }
    fclose(f);
    return ok;
}

inline bool w3dMatchingPool(const W3dPackInfo& map, const W3dPackInfo& pool) {
    // Same conversion, same revision — and same game version. Filenames and map ids are identical
    // across versions (both have map0.w3dp + common.w3dp), so without the tag a classic map pack
    // beside a wrath pool would open and render garbage. Legacy untagged packs read as classic,
    // so a legacy pool still matches a tagged classic map and vice versa.
    return pool.kind == W3D_PACK_POOL && pool.buildId == map.buildId && pool.dataRevision == map.dataRevision &&
           w3d_pack_game_version(&pool) == w3d_pack_game_version(&map);
}

// A small-reconvert update overlay (commonu.w3dp / map<ID>u.w3dp) applies on top of a base conversion when the
// base is at least the revision the overlay was made from (reserved[0]) and no newer than the overlay itself.
// That is what lets a player update one data category without reconverting everything, while a player several
// revisions behind still gets the "please reconvert" notice instead of silently skipping the revisions between.
inline bool w3dUpdateApplies(uint32_t baseRevision, const W3dPackInfo& update) {
    return update.kind == W3D_PACK_UPDATE && baseRevision >= update.reserved[0] &&
           update.dataRevision >= baseRevision;
}
// As above, and the overlay must belong to the same game version as the base conversion:
// revision numbers are per-version, so a wrath overlay's "revision 2" must never lay over
// classic data (or the reverse) just because the numbers line up.
inline bool w3dUpdateApplies(uint32_t baseRevision, uint32_t baseGameVersion, const W3dPackInfo& update) {
    return w3dUpdateApplies(baseRevision, update) && w3d_pack_game_version(&update) == baseGameVersion;
}
// The revision the client counts as installed once an applicable overlay is laid over the base conversion.
inline uint32_t w3dEffectiveRevision(uint32_t baseRevision, const W3dPackInfo& update) {
    return w3dUpdateApplies(baseRevision, update) ? update.dataRevision : baseRevision;
}
