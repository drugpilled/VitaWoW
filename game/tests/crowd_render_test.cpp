#include "crowd_render.hpp"
#include <cassert>
#include <cstdio>
#include <random>

// Frozen pre-cache selection rules. Compare indices and order, not just counts.
static bool visible(unsigned i, const W3dSkinSubmesh* sm, uint32_t model, const W3dDisplay& d,
                    bool player, bool cape, const W3dCreatureTex* tex) {
    const auto& m = sm[i];
    if (model == 2362184539u && (i == 3 || i == 4)) return false;
    if (i >= 2)
        for (unsigned j = 0; j < i; ++j)
            if (sm[j].geoset == m.geoset && sm[j].texSlot == m.texSlot &&
                sm[j].indexCount == m.indexCount && m.indexCount > 0) return false;
    bool on = !d.geosetCount;
    for (unsigned j = 0; j < d.geosetCount; ++j) on |= d.geosets[j] == m.geoset;
    if (player && (m.texSlot == W3D_NO_TEXTURE || (m.texSlot < 4 && tex[m.texSlot].kind == W3D_CTEX_CAPE && !cape))) return false;
    return on;
}

int main() {
    std::mt19937 rand(1683);
    W3dCreatureTex tex[4]{};
    tex[2].kind = W3D_CTEX_CAPE;
    for (unsigned run = 0; run < 4096; ++run) {
        W3dDisplay d{};
        d.geosetCount = run % 33;
        for (auto& g : d.geosets) g = rand() % 16;
        W3dSkinSubmesh sm[96]{};
        for (auto& m : sm) {
            m.geoset = rand() % 16;
            m.texSlot = rand() % 6;
            if (m.texSlot == 5) m.texSlot = W3D_NO_TEXTURE;
            m.indexCount = 3 * (rand() % 5);
        }
        sm[1] = sm[0];
        sm[5] = sm[3];
        const unsigned n = rand() % 97;
        const bool player = run & 1, cape = run & 2;
        const uint32_t id = run & 4 ? 2362184539u : 42;
        crowd::DrawPlan plan;
        assert(!plan.built);
        plan.build(id, sm, n, tex, 4, d, player, cape);
        assert(plan.built);
        size_t next = 0;
        for (unsigned i = 0; i < n; ++i)
            if (visible(i, sm, id, d, player, cape, tex)) {
                assert(next < plan.pieces.size() && plan.pieces[next] == i);
                ++next;
            }
        assert(next == plan.pieces.size());
    }
    const crowd::PoseKey key{42, 5, 120, 8, 100, true};
    assert(key.matches(key));
    auto other = key;
    ++other.load; assert(!key.matches(other));
    other = key; ++other.tick; assert(!key.matches(other));
    other = key; ++other.bones; assert(!key.matches(other));
    other = key; ++other.seq; assert(!key.matches(other));
    other = key; ++other.offset; assert(!key.matches(other));
    other = key; other.loop = false; assert(!key.matches(other));
    other = {}; assert(!other.matches(other));
    puts("4096 draw plans matched legacy selection and order. Pose invalidation passed.");
}
