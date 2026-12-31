#pragma once
#include "w3d_format.h"
#include "lod_fade.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace crowd {
// The squared distance a unit competes for the crowd limit with (#325): one drawn last frame counts a
// quarter nearer, so borderline units do not swap in and out. Nothing here may favour characters over
// game objects: that multiplies the animated models a town draws (#358).
inline float rankDistance(float d2, bool drawnLast) { return lodfade::capRankD2(d2, drawnLast); }
// Our own character (and what it rides) is never over the limit: it is several yards from the camera, and after a
// teleport into a crowd those nearer took every place and kept it. The mount before the rider, so that they do not tie.
inline float rankUnit(float d2, uint64_t guid, uint64_t riderGuid, uint64_t selfGuid, bool drawnLast) {
    if (selfGuid && riderGuid == selfGuid) return -2.0f;
    if (selfGuid && guid == selfGuid) return -1.0f;
    return rankDistance(d2, drawnLast);
}

// Rank compact indices instead of repeatedly moving full characters and
// their attachments. Reuse both the ranking and output buffers each frame.
struct Ranking {
    struct Rank { float distance; size_t index; };
    std::vector<Rank> nearUnits, farUnits, scratch;

    static bool less(const Rank& a, const Rank& b) { return a.distance < b.distance; }
    static bool select(std::vector<Rank>& group, size_t cap) {
        const size_t n = std::min(cap,group.size());
        if (!n) return true;
        if (n == group.size()) std::sort(group.begin(),group.end(),less);
        else std::partial_sort(group.begin(),group.begin()+n,group.end(),less);
        // Equal distances can put a rider and its mount at the cutoff.
        for (size_t i=1; i<n; ++i) if (group[i-1].distance == group[i].distance) return false;
        for (size_t i=n; i<group.size(); ++i) if (group[i].distance == group[n-1].distance) return false;
        return true;
    }

    // Collection historically sorted the whole list. The settings cap
    // sorted each partition separately, and only when a cap was exceeded.
    template<class Distance>
    bool build(size_t count, Distance distance, float range, size_t cap, size_t farCap, bool collection) {
        return buildRanked(count, distance, distance, range, cap, farCap, collection);
    }
    // #325: the near/far partition still uses the true squared distance, but
    // ranking inside a partition may use an adjusted one (a unit drawn last
    // frame counts as nearer: rankDistance). In a dense town more units sit inside the range than the cap allows, and ranking by
    // raw distance alone swapped the borderline units in and out as the
    // player moved - models appearing and disappearing.
    template<class Distance, class Rank>
    bool buildRanked(size_t count, Distance distance, Rank rank, float range, size_t cap, size_t farCap, bool collection) {
        nearUnits.clear();
        farUnits.clear();
        bool interleaved = false;
        const float limit = range*range;
        for (size_t i=0; i<count; ++i) {
            const float d = distance(i);
            if (d <= limit) {
                interleaved |= !farUnits.empty();
                nearUnits.push_back({rank(i),i});
            } else farUnits.push_back({rank(i),i});
        }
        if (!collection && nearUnits.size()<=cap && farUnits.size()<=farCap) return interleaved;
        // Replay the original sort on lightweight indices if ties affect output.
        if (!select(nearUnits,cap) || !select(farUnits,farCap)) {
            scratch.clear();
            nearUnits.clear();
            farUnits.clear();
            for (size_t i=0; i<count; ++i) scratch.push_back({rank(i),i});
            if (collection) std::sort(scratch.begin(),scratch.end(),less);
            for (auto r : scratch) (distance(r.index) <= limit ? nearUnits : farUnits).push_back(r);
            if (!collection) {
                std::sort(nearUnits.begin(),nearUnits.end(),less);
                std::sort(farUnits.begin(),farUnits.end(),less);
            }
        }
        if (nearUnits.size()>cap) nearUnits.resize(cap);
        if (farUnits.size()>farCap) farUnits.resize(farCap);
        return true;
    }
    // The Settings crowd limit is a total: the nearest 'total' across both partitions
    // (10 / 20 / 40 drawn in all, not that many near plus that many far again).
    // 'All' needs no call here: collection already caps near + far (40 + 30), so it
    // stays distinct from 40. False: nothing to cut, the caller keeps its order.
    template<class Distance, class Rank>
    bool buildTotal(size_t count, Distance distance, Rank rank, float range, size_t total) {
        nearUnits.clear();
        farUnits.clear();
        if (count <= total) return false;
        scratch.clear();
        for (size_t i = 0; i < count; ++i) scratch.push_back({rank(i), i});
        std::stable_sort(scratch.begin(), scratch.end(), less);   // ties keep input order: no flicker
        scratch.resize(total);
        const float limit = range * range;
        for (auto r : scratch) (distance(r.index) <= limit ? nearUnits : farUnits).push_back(r);
        return true;
    }
    template<class Emit> void emit(Emit add) const {
        for (auto r : nearUnits) add(r.index);
        for (auto r : farUnits) add(r.index);
    }
};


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
