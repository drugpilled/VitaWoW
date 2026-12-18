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
        out.resize(h.entryCount);
        ok = fseek(f, h.indexOffset, SEEK_SET) == 0 && fread(out.data(), sizeof(W3dEntry), h.entryCount, f) == h.entryCount;
        if (!ok) snprintf(err, errLen, "%s: bad pack index", p);
    }
    *info = W3dPackInfo{};
    bool seenInfo = false;
    if (ok)
        for (const W3dEntry& e : out)
            if (e.type == W3D_ENTRY_PACKINFO) {
                if (seenInfo || e.id != 0 || e.size < sizeof(W3dPackInfo) ||
                    fseek(f, e.offset, SEEK_SET) != 0 || fread(info, sizeof *info, 1, f) != 1 ||
                    info->kind > W3D_PACK_MAP) {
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
    return pool.kind == W3D_PACK_POOL && pool.buildId == map.buildId && pool.dataRevision == map.dataRevision;
}
