#pragma once
#include "w3d_format.h"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace crowd {
// A ready display owns an immutable model, outfit and set of geosets.
// Keep source indices in draw order so palette, transparency and LOD stay live.
struct DrawPlan {
    std::vector<uint32_t> pieces;
    bool built = false;

    void build(uint32_t model, const W3dSkinSubmesh* sm, uint32_t count,
               const W3dCreatureTex* tex, uint32_t textures, const W3dDisplay& d,
               bool player, bool cape) {
        pieces.clear();
        const unsigned n = std::min<unsigned>(d.geosetCount, W3D_DISPLAY_GEOSETS);
        for (uint32_t i = 0; i < count; ++i) {
            const auto& m = sm[i];
            // Always suppress the Voidwalker's second pair of bracers.
            if (model == 2362184539u && (i == 3 || i == 4)) continue;
            if (n && std::find(d.geosets, d.geosets + n, m.geoset) == d.geosets + n) continue;
            if (player && (m.texSlot == W3D_NO_TEXTURE ||
                (!cape && m.texSlot < textures && tex[m.texSlot].kind == W3D_CTEX_CAPE))) continue;
            // Compare against every earlier source piece, even a skipped one.
            bool duplicate = false;
            if (i >= 2 && m.indexCount)
                for (uint32_t j = 0; j < i; ++j)
                    if (sm[j].geoset == m.geoset && sm[j].texSlot == m.texSlot && sm[j].indexCount == m.indexCount) {
                        duplicate = true;
                        break;
                    }
            if (!duplicate) pieces.push_back(i);
        }
        built = true;
    }
};

// The pose pool only grows. Its previous contents are reusable at exactly
// the same offset for the same loaded skeleton and quantized animation.
struct PoseKey {
    uint64_t load;
    uint32_t tick, bones;
    int seq, offset;
    bool loop;
    bool matches(const PoseKey& other) const {
        return load && load == other.load && tick == other.tick && bones == other.bones &&
               seq == other.seq && offset == other.offset && loop == other.loop;
    }
};
}
