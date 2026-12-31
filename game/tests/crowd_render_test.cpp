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

static void testRanking() {
    std::mt19937 rng(26);
    crowd::Ranking ranking;
    struct Unit { float d; size_t id; char payload[256]; };
    for (int trial=0; trial<4096; ++trial) {
        std::vector<Unit> input(rng()%300);
        for (size_t i=0; i<input.size(); ++i)
            input[i] = {float(trial%2 ? rng()%25000 : (rng()%21)*1210),i,{}};
        const size_t caps[] = {0,10,20,40,1000};
        const size_t cap=caps[rng()%5], farCap=std::min<size_t>(cap,30);
        for (bool collection : {false,true}) {
            auto original=input;
            auto less=[](const Unit& a,const Unit& b) { return a.d<b.d; };
            auto near=[](const Unit& u) { return u.d<=110*110; };
            if (collection) std::sort(original.begin(),original.end(),less);
            auto mid=std::stable_partition(original.begin(),original.end(),near);
            if (!collection && (size_t(mid-original.begin())>cap || size_t(original.end()-mid)>farCap)) {
                std::sort(original.begin(),mid,less);
                std::sort(mid,original.end(),less);
            }
            std::vector<size_t> expected,actual;
            size_t a=0,b=0;
            for (const auto& u:original)
                if (near(u) ? a++<cap : b++<farCap) expected.push_back(u.id);
            if (ranking.build(input.size(),[&](size_t i){return input[i].d;},110,cap,farCap,collection))
                ranking.emit([&](size_t i){actual.push_back(i);});
            else for (const auto& u:input) actual.push_back(u.id);
            assert(actual==expected);
        }
    }
    puts("8192 crowd rankings matched original limits and order");
}

// #325: ranking may use an adjusted distance while the near/far partition
// keeps the true one - hysteresis for units drawn last frame, scenery last.
static void testRanked() {
    crowd::Ranking ranking;
    // three near units, cap two: raw distances 100, 121, 144 (squared)
    const float d2[3] = {100, 121, 144};
    auto dist = [&](size_t i) { return d2[i]; };
    std::vector<size_t> got;
    // unit 2 was drawn last frame: counts a quarter nearer (144*0.5625=81)
    // and keeps its place over unit 1 instead of swapping out while moving
    auto sticky = [&](size_t i) { return crowd::rankDistance(d2[i], i == 2); };
    assert(ranking.buildRanked(3, dist, sticky, 110, 2, 30, true));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert((got == std::vector<size_t>{2, 0}));
    // #358: with nothing drawn before, the nearest win whatever they are - a lamp at 100 keeps its slot
    // instead of handing it to one more animated character
    got.clear();
    assert(ranking.buildRanked(3, dist, [&](size_t i) { return crowd::rankDistance(d2[i], false); }, 110, 2, 30, true));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert((got == std::vector<size_t>{0, 1}));
    // the partition is by true distance: a unit truly far (200 yd) stays in
    // the far group however strong its rank discount, and vice versa
    const float d3[2] = {100 * 100, 200 * 200};
    got.clear();
    assert(ranking.buildRanked(2, [&](size_t i) { return d3[i]; },
                                [&](size_t i) { return i == 1 ? 1.0f : d3[i]; }, 110, 1, 1, true));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert((got == std::vector<size_t>{0, 1}));
    // our own character five yards from the camera, ten units nearer that already hold every place: it is drawn, and so
    // is what it rides, however small the limit
    const uint64_t self = 99;
    std::vector<float> d4(10, 4.0f);
    d4.push_back(25.0f);   // 10: ourselves
    d4.push_back(25.0f);   // 11: our mount
    got.clear();
    assert(ranking.buildRanked(d4.size(), [&](size_t i) { return d4[i]; },
                               [&](size_t i) { return crowd::rankUnit(d4[i], i == 10 ? self : i == 11 ? 0 : i + 1, i == 11 ? self : 0, self, i < 10); },
                               110, 10, 10, false));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert(got.size() == 10 && got[0] == 11 && got[1] == 10);
    assert(crowd::rankUnit(25, 0, 0, 0, false) == 25);   // no self known: nobody is special
    puts("ranked crowd selection: hysteresis, nearest first, true partition passed");
}

// The Settings limit is a total across the near/far partitions: 40 means 40 drawn
// in all (not 40 near + 30 far, which made 40 and All the same), and All is the
// collection maximum (40 near + 30 far = 70), so it cuts nothing here.
static void testTotal() {
    crowd::Ranking ranking;
    // a full collection: 40 near (d2 = 1..40) and 30 far (past the 110 yd range): cap 40
    std::vector<float> d;
    for (int i = 1; i <= 40; ++i) d.push_back((float)i);
    for (int i = 1; i <= 30; ++i) d.push_back(110.0f * 110.0f + (float)i);
    auto dist = [&](size_t i) { return d[i]; };
    auto rank = [&](size_t i) { return d[i]; };
    std::vector<size_t> got;
    assert(ranking.buildTotal(d.size(), dist, rank, 110, 40));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert(got.size() == 40);   // in total, not per partition
    for (size_t i = 0; i < 40; ++i) assert(got[i] == i);   // the nearest 40, all near here
    // All (70): nothing to cut, the caller keeps every collected creature
    assert(!ranking.buildTotal(d.size(), dist, rank, 110, 70));
    // a mixed crowd: the nearest 10 across both partitions, near group emitted first
    const float mix[12] = {1, 4, 9, 16, 25, 36, 110.0f*110.0f+1, 110.0f*110.0f+2, 2, 3, 5, 6};
    // indices 6,7 are far; by rank the far pair is last, so 10 keeps the ten near ones
    got.clear();
    assert(ranking.buildTotal(12, [&](size_t i) { return mix[i]; }, [&](size_t i) { return mix[i]; }, 110, 10));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert(got.size() == 10);
    for (size_t i : got) assert(i != 6 && i != 7);
    // hysteresis still applies across the total: a far unit drawn last frame (rank
    // discounted) can hold its place over a nearer-ranked near unit at the cutoff
    const float two[3] = {100.0f * 100.0f, 101.0f * 101.0f, 120.0f * 120.0f};   // near, near, far
    got.clear();
    assert(ranking.buildTotal(3, [&](size_t i) { return two[i]; },
                              [&](size_t i) { return crowd::rankDistance(two[i], i == 2); }, 110, 2));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert((got == std::vector<size_t>{0, 2}));   // near group first, then the far keeper
    // ourselves and our mount are inside the total, first as ever
    const uint64_t self = 99;
    std::vector<float> d4(12, 4.0f);
    d4[10] = 25.0f; d4[11] = 25.0f;
    got.clear();
    assert(ranking.buildTotal(d4.size(), [&](size_t i) { return d4[i]; },
                              [&](size_t i) { return crowd::rankUnit(d4[i], i == 10 ? self : i == 11 ? 0 : i + 1, i == 11 ? self : 0, self, false); },
                              110, 10));
    ranking.emit([&](size_t i) { got.push_back(i); });
    assert(got.size() == 10 && got[0] == 11 && got[1] == 10);
    puts("crowd total cap: 10/20/40 in all, All keeps the collection maximum");
}

int main() {
    testRanking();
    testRanked();
    testTotal();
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
