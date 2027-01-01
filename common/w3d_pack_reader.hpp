#pragma once
#include "w3d_format.h"
#include <algorithm>
#include <cstdio>
#include <limits>
#include <vector>
#ifndef _WIN32
#include <sys/types.h>   // off_t for fseeko/ftello
#endif

// Pack files pass 2 GiB by design (a pool part defaults to 3900 MB), so every
// seek and length in the pack readers goes through these, never fseek/ftell
// with a signed long: on a 32-bit-long libc (the Vita, Windows) a plain cast
// of a uint32 offset past 2 GiB goes negative and the read fails or, worse,
// lands somewhere else. Where the platform's off_t is itself 32-bit, an
// offset it cannot name is refused plainly instead of truncated.
inline bool w3dSeek64(FILE* f, uint64_t offset) {
#ifdef _WIN32
    return offset <= uint64_t(std::numeric_limits<long long>::max()) &&
           _fseeki64(f, (long long)offset, SEEK_SET) == 0;
#else
    return offset <= uint64_t(std::numeric_limits<off_t>::max()) &&
           fseeko(f, (off_t)offset, SEEK_SET) == 0;
#endif
}
inline bool w3dTell64(FILE* f, uint64_t& offset) {
#ifdef _WIN32
    const long long at = _ftelli64(f);
#else
    const off_t at = ftello(f);
#endif
    if (at < 0) return false;
    offset = uint64_t(at);
    return true;
}
inline bool w3dFileSize64(FILE* f, uint64_t& size) {
#ifdef _WIN32
    if (_fseeki64(f, 0, SEEK_END) != 0) return false;
#else
    if (fseeko(f, 0, SEEK_END) != 0) return false;
#endif
    return w3dTell64(f, size);
}

// A data revision is a small per-version counter (classic is at 24, Wrath at 1). Anything
// wildly beyond that is not a newer conversion, it is a corrupt or hand-edited PINF — and
// trusting it would suppress the reconvert notice forever (a revision of 0xFFFFFFFF reads
// as "newer than required" on every future build). Bound it generously and refuse beyond.
constexpr uint32_t W3D_MAX_SANE_DATA_REVISION = 10000u;
inline bool w3dRevisionSane(uint32_t revision) { return revision <= W3D_MAX_SANE_DATA_REVISION; }

// Header + index bounds shared by the full read and the streaming probe: the entry count
// is capped by the file's own size before anything is allocated from it, so a header
// claiming two million entries in a small file is refused, not allocated.
inline bool readPackHeader(FILE* f, const char* p, W3dPackHeader& h, char* err, size_t errLen) {
    bool ok = fread(&h, 1, sizeof h, f) == sizeof h && h.magic == W3DP_MAGIC;
    if (!ok) snprintf(err, errLen, "%s: not a W3DP pack", p);
    else if (h.version != W3DP_VERSION) {
        snprintf(err, errLen, "pack version %lu, need %u: re-run the converter", (unsigned long)h.version, W3DP_VERSION);
        ok = false;
    }
    if (ok) {
        // Validate the on-disk index before using its untrusted count to
        // allocate memory. All writer payloads precede the index.
        uint64_t length = 0;
        const bool endOk = w3dFileSize64(f, length);
        const uint64_t indexEnd = uint64_t(h.indexOffset) + uint64_t(h.entryCount) * sizeof(W3dEntry);
        constexpr uint32_t maxEntries = 2000000; // 32 MB of index alone; beyond Vita's practical budget
        ok = endOk && h.indexOffset >= sizeof(W3dPackHeader) &&
             h.entryCount <= maxEntries && indexEnd <= length &&
             uint64_t(h.entryCount) <= (length - h.indexOffset) / sizeof(W3dEntry);
        if (!ok) snprintf(err, errLen, "%s: bad pack index or entry range", p);
    }
    return ok;
}

inline bool packEntryRangeOk(const W3dPackHeader& h, const W3dEntry& e) {
    return e.offset >= sizeof(W3dPackHeader) && uint64_t(e.offset) + e.size <= h.indexOffset &&
           !((e.type == W3D_ENTRY_TERRAIN || e.type == W3D_ENTRY_GROUND || e.type == W3D_ENTRY_COLLISION ||
              e.type == W3D_ENTRY_LIQUID || e.type == W3D_ENTRY_WATER || e.type == W3D_ENTRY_PLACEMENT ||
              e.type == W3D_ENTRY_GRASS) && e.id >= 4096);
}

// The PINF itself, once read: kind in range, revision sane. An update overlay must also
// name the exact base revision it applies on (reserved[0] >= 1) and bring exactly the next
// revision (dataRevision == reserved[0] + 1): reserved[0] == 0 would lay it over any base,
// however old, and a wider span would credit revisions whose changes the overlay does not
// contain, suppressing the reconvert notice for them. Its category (part) must be one this
// build knows, with the set size that category ships as (partCount 1, or 2 for the grass
// pair); part 0 / partCount 0 is a pre-category overlay, categorised by its entry types.
inline bool packInfoSane(const W3dPackInfo& info) {
    if (info.kind > W3D_PACK_UPDATE || !w3dRevisionSane(info.dataRevision)) return false;
    if (info.kind == W3D_PACK_UPDATE) {
        if (info.reserved[0] == 0 || !w3dRevisionSane(info.reserved[0]) ||
            info.dataRevision != info.reserved[0] + 1)
            return false;
        if ((info.part == W3D_UPDATE_CREATURES || info.part == W3D_UPDATE_WATER || info.part == W3D_UPDATE_SPELLS || info.part == W3D_UPDATE_NAV || info.part == W3D_UPDATE_TRANSPORTS) && info.partCount != 1) return false;
        if ((info.part == W3D_UPDATE_GRASS || info.part == W3D_UPDATE_PLANTS) && info.partCount != 2) return false;
        if (info.part > W3D_UPDATE_TRANSPORTS) return false;
        if (info.part == W3D_UPDATE_NONE && info.partCount != 0) return false;
    }
    return true;
}

// Files in one update category's set: the grass and plants updates are a map+common pair, creatures,
// water and spells a single common file, the walking map a single map file. A pair applies and credits its revision only whole.
inline uint32_t w3dUpdateSetSize(uint32_t category) {
    return category == W3D_UPDATE_GRASS || category == W3D_UPDATE_PLANTS ? 2
         : category == W3D_UPDATE_CREATURES || category == W3D_UPDATE_WATER || category == W3D_UPDATE_SPELLS ||
           category == W3D_UPDATE_NAV || category == W3D_UPDATE_TRANSPORTS ? 1 : 0;
}
// The entry types a category may replace, per slot: a small update presented as one category
// must not replace terrain, collision or anything else wholesale. PINF is the pack's own
// metadata and never an overlay entry.
inline bool w3dUpdateEntryAllowed(uint32_t category, bool mapSlot, uint32_t type) {
    if (category == W3D_UPDATE_CREATURES) return !mapSlot && type == W3D_ENTRY_CREATURE;
    if (category == W3D_UPDATE_WATER) return !mapSlot && type == W3D_ENTRY_WATER_LIGHT;
    if (category == W3D_UPDATE_NAV) return mapSlot && type == W3D_ENTRY_NAV;
    if (category == W3D_UPDATE_TRANSPORTS) return !mapSlot && type == W3D_ENTRY_OBJWMO;
    if (category == W3D_UPDATE_SPELLS)
        return !mapSlot && (type == W3D_ENTRY_SPELLFX || type == W3D_ENTRY_MODEL || type == W3D_ENTRY_TEXTURE);
    if (category == W3D_UPDATE_GRASS || category == W3D_UPDATE_PLANTS)
        return mapSlot ? type == W3D_ENTRY_GRASS
                       : type == W3D_ENTRY_MODEL || type == W3D_ENTRY_TEXTURE;
    return false;
}
// A revision this build understands for the game version: data converted by a NEWER
// converter (revision past the current one) may use entry formats this build misreads, so
// it is refused by name instead of running silently (the downgrade path).
inline bool w3dRevisionKnown(uint32_t gameVersion, uint32_t revision) {
    return revision <= w3d_data_revision_for(gameVersion);
}

inline bool readPackIndex(const char* p, std::vector<W3dEntry>& out, W3dPackInfo* info, char* err, size_t errLen) {
    FILE* f = fopen(p, "rb");
    if (!f) { snprintf(err, errLen, "cannot open %s", p); return false; }
    W3dPackHeader h;
    bool ok = readPackHeader(f, p, h, err, errLen);
    if (ok) {
        out.resize(h.entryCount);
        ok = w3dSeek64(f, h.indexOffset) && fread(out.data(), sizeof(W3dEntry), h.entryCount, f) == h.entryCount;
        if (ok) for (const auto& e : out)
            if (!packEntryRangeOk(h, e)) { ok = false; break; }
        if (ok) {
            // The writer refuses a second entry under one (type, id), so a duplicate in the
            // file is corruption or a hand edit. First-wins would silently pick one of two
            // different blobs; refuse plainly instead (PINF included: one pack, one PINF).
            std::vector<uint64_t> keys;
            keys.reserve(out.size());
            for (const auto& e : out) keys.push_back((uint64_t(e.type) << 32) | e.id);
            std::sort(keys.begin(), keys.end());
            for (size_t i = 1; i < keys.size(); ++i)
                if (keys[i] == keys[i - 1]) { ok = false; break; }
        }
        if (!ok) { out.clear(); snprintf(err, errLen, "%s: bad pack index or entry range", p); }
    }
    *info = W3dPackInfo{};
    bool seenInfo = false;
    if (ok)
        for (const W3dEntry& e : out)
            if (e.type == W3D_ENTRY_PACKINFO) {
                if (seenInfo || e.id != 0 || e.size < sizeof(W3dPackInfo) ||
                    !w3dSeek64(f, e.offset) || fread(info, sizeof *info, 1, f) != 1 ||
                    !packInfoSane(*info)) {
                    snprintf(err, errLen, "%s: malformed PINF metadata", p);
                    ok = false;
                    break;
                }
                seenInfo = true;
            }
    fclose(f);
    return ok;
}

// Startup probing only needs the PINF (which game, which revision): stream the index one
// entry at a time instead of allocating it whole, so probing a pack whose header claims
// two million entries costs no 32 MB allocation. Entry ranges and a duplicate PINF are
// still refused; duplicate ordinary entries are caught by the full open that follows.
inline bool readPackInfo(const char* p, W3dPackInfo* info, char* err, size_t errLen) {
    FILE* f = fopen(p, "rb");
    if (!f) { snprintf(err, errLen, "cannot open %s", p); return false; }
    W3dPackHeader h;
    bool ok = readPackHeader(f, p, h, err, errLen);
    *info = W3dPackInfo{};
    bool seenInfo = false;
    if (ok && !w3dSeek64(f, h.indexOffset)) ok = false;
    for (uint32_t i = 0; ok && i < h.entryCount; ++i) {
        W3dEntry e;
        if (fread(&e, sizeof e, 1, f) != 1 || !packEntryRangeOk(h, e)) { ok = false; break; }
        if (e.type != W3D_ENTRY_PACKINFO) continue;
        uint64_t next = 0;
        if (seenInfo || e.id != 0 || e.size < sizeof(W3dPackInfo) ||
            !w3dTell64(f, next) || !w3dSeek64(f, e.offset) || fread(info, sizeof *info, 1, f) != 1 ||
            !packInfoSane(*info) || !w3dSeek64(f, next)) {
            snprintf(err, errLen, "%s: malformed PINF metadata", p);
            fclose(f);
            return false;
        }
        seenInfo = true;
    }
    if (!ok) snprintf(err, errLen, "%s: bad pack index or entry range", p);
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

// A small-reconvert update overlay applies on top of a base conversion only when the base is
// EXACTLY the revision the overlay was made from (reserved[0]) and the overlay brings exactly
// the next one. That is what lets a player update one data category without reconverting
// everything, while a player several revisions behind still gets the "please reconvert"
// notice instead of silently skipping the revisions between: no overlay, however it was
// minted, can jump a base over an intermediate revision. A base already at (or past) the
// overlay's revision is a full reconvert that left the overlay behind, and re-applying it
// would lay the older category data back over the fresh conversion. reserved[0] must be a
// real revision (never 0, which would apply over any base), and both revisions must be sane.
inline bool w3dUpdateApplies(uint32_t baseRevision, const W3dPackInfo& update) {
    return update.kind == W3D_PACK_UPDATE && w3dRevisionSane(baseRevision) &&
           w3dRevisionSane(update.dataRevision) && update.reserved[0] >= 1 &&
           update.dataRevision == update.reserved[0] + 1 &&
           baseRevision == update.reserved[0];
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
// An overlay's buildId: the update scripts write 0 (unbound — made from game data, not from
// the player's own conversion, so it cannot name their build), and that must keep working
// (revision 23 base + revision 24 overlay). A non-zero buildId is a claim to belong to one
// conversion, and then it must be this one; anything else is another conversion's overlay
// left in the folder and must not replace entries here.
inline bool w3dUpdateBuildOk(uint32_t baseBuildId, const W3dPackInfo& update) {
    return update.buildId == 0 || update.buildId == baseBuildId;
}
