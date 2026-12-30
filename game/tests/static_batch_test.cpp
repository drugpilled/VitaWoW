// 6.44: the merging of small static doodads (static_batch.cpp): batches per texture, positions / normals / uvs carried into the group's
// frame, levels of detail, the 65535-vertex split, eligibility, size classes.
#include <math.h>

#include <cstdio>
#include <cstring>
#include <vector>

#include "static_batch.hpp"
#include "grass_batch.hpp"
#include "w3d_doodad_light.h"
#include "draw_ranges.hpp"
#include "spatial_visits.hpp"
#include <random>

static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++bad; } }

// A model: a grid of n x n quads in the xy plane (z = 0.5 * x), part 0 the left half (texture slot 0), part 1 the right half (slot 1);
// optionally a lighter level of part 0 (its first two triangles) and a blended part.
static std::vector<uint8_t> model(int n, bool lod, uint8_t blend1 = W3D_BLEND_OPAQUE) {
    std::vector<W3dModelVertex> v;
    const float sc = 1.0f / 1024.0f;   // posScale
    for (int y = 0; y <= n; ++y)
        for (int x = 0; x <= n; ++x) {
            W3dModelVertex q{};
            q.x = (int16_t)(x * 1024); q.y = (int16_t)(y * 1024); q.z = (int16_t)(x * 512);
            q.nx = 0; q.ny = 0; q.nz = 127;
            q.u = (int16_t)(x * 4096 / n); q.v = (int16_t)(y * 4096 / n);
            v.push_back(q);
        }
    std::vector<uint16_t> i0, i1;
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const uint16_t a = (uint16_t)(y * (n + 1) + x), b = a + 1, c = a + n + 1, d = c + 1;
            auto& dst = x < n / 2 ? i0 : i1;
            dst.insert(dst.end(), {a, b, d, a, d, c});
        }
    std::vector<uint16_t> idx = i0;
    idx.insert(idx.end(), i1.begin(), i1.end());
    const uint32_t lodFirst = (uint32_t)idx.size();
    if (lod) idx.insert(idx.end(), i0.begin(), i0.begin() + 6);
    W3dModelHeader h{};
    h.posScale[0] = h.posScale[1] = h.posScale[2] = sc;
    h.uvScale = 1.0f / 4096.0f;
    h.vertexCount = (uint32_t)v.size();
    h.indexCount = (uint32_t)idx.size();
    h.submeshCount = 2;
    h.texCount = 2;
    W3dSubmesh s[2] = {};
    s[0].tex = 0; s[0].blend = W3D_BLEND_OPAQUE; s[0].firstIndex = 0; s[0].indexCount = (uint32_t)i0.size();
    s[1].tex = 1; s[1].blend = blend1; s[1].firstIndex = (uint32_t)i0.size(); s[1].indexCount = (uint32_t)i1.size();
    W3dSubLod l[2] = {};
    if (lod) { l[0].firstIndex[0] = lodFirst; l[0].indexCount[0] = 6; }
    std::vector<uint8_t> b(sizeof h);
    auto put = [&](const void* p, size_t sz) { while (b.size() % 4) b.push_back(0); size_t at = b.size(); b.resize(at + sz); memcpy(&b[at], p, sz); return (uint32_t)at; };
    uint32_t tex[2] = {11, 22};
    h.offTexIds = put(tex, sizeof tex);
    h.offSubmeshes = put(s, sizeof s);
    h.offVertices = put(v.data(), v.size() * sizeof(W3dModelVertex));
    h.offIndices = put(idx.data(), idx.size() * 2);
    if (lod) { h.lodCount = W3D_MODEL_LODS; h.offLods = put(l, sizeof l); }
    memcpy(b.data(), &h, sizeof h);
    return b;
}


static void testVisits() {
    struct Point { float x, y; int id; };
    struct Chunk { size_t begin, end; float center[2], half; };
    struct Tile { std::vector<Point> instances; std::vector<Chunk> chunks; } tile;
    std::mt19937 rng(1692);
    constexpr float size = 533.33333f;
    for (int i = 0; i < 16; ++i) {
        const float x = (i % 4) * 128.f + 64, y = (i / 4) * 128.f + 64;
        const size_t begin = tile.instances.size();
        for (int j = 0; j < 100; ++j)
            tile.instances.push_back({x + (int)(rng() % 129) - 64, y + (int)(rng() % 129) - 64, i * 100 + j});
        tile.chunks.push_back({begin, tile.instances.size(), {x, y}, std::sqrt(8192.f)});
    }
    size_t tested = 0;
    for (int trial = 0; trial < 4096; ++trial) {
        const float x = (int)(rng() % 800) - 128, y = (int)(rng() % 800) - 128;
        const float radius = trial % 2 ? 90 : 120;
        std::vector<int> full, grid;
        auto near = [&](const Point& p) { return std::fabs(x-p.x) <= radius && std::fabs(y-p.y) <= radius; };
        for (auto p : tile.instances) if (near(p)) full.push_back(p.id);
        spatial::shadowCandidates(tile, x, y, radius, [&](const Point& p) {
            ++tested;
            if (near(p)) grid.push_back(p.id);
            return true;
        });
        check(full == grid, "shadow selection and original order");
        full.clear(); grid.clear();
        const float ranges[] = {24, 40, 56, 72};
        const float range = ranges[trial % 4], reach = range + size / 16;
        const float minX = ((int)(rng() % 64) - 32) * size;
        const float minY = ((int)(rng() % 64) - 32) * size;
        const float cx = minX + x, cy = minY + y;
        for (int ci = 0; ci < 256; ++ci) {
            const float dx = minX + (1.f - (ci / 16 + 0.5f) / 16.f) * size - cx;
            const float dy = minY + (1.f - (ci % 16 + 0.5f) / 16.f) * size - cy;
            if (dx * dx + dy * dy <= reach * reach) full.push_back(ci);
        }
        spatial::grassCells(minX, minY, size, cx, cy, range, [&](int ci) { grid.push_back(ci); });
        check(full == grid, "grass selection and build order");
    }
    std::printf("shadow candidates visited %zu of %zu\n", tested, 4096 * tile.instances.size());
    check(tested < 4096 * tile.instances.size() / 2, "reject distant chunks");
    int n = 0;
    spatial::shadowCandidates(tile, 200, 200, 1000, [&](const Point&) { return ++n < 5; });
    check(n == 5, "stop at caster limit");
    tile.chunks.clear();
    n = 0;
    spatial::shadowCandidates(tile, 200, 200, 1, [&](const Point&) { ++n; return true; });
    check(n == 1600, "unpartitioned tile fallback");
}

static void testDrawRanges() {
    for (int i=0; i<256; ++i) {
        struct Row { float x, y; };
        struct Matrix { Row r[4]; } m{{{1,0},{0,1},{1,1},{0,0}}};
        const auto& yaw = draws::grassYaw(i);
        yaw.rotate(m);
        const float angle = i*(6.2831853f/256.0f);
        const float c = cosf(-angle), s = sinf(-angle);
        check(yaw.angle == angle && m.r[0].x == c && m.r[0].y == s && m.r[1].x == -s &&
              m.r[1].y == c && m.r[2].x == c-s && m.r[2].y == c+s &&
              fabsf(yaw.light[0] - (c*W3D_SUN_X - s*W3D_SUN_Y)) < 1e-6f &&
              fabsf(yaw.light[1] - (s*W3D_SUN_X + c*W3D_SUN_Y)) < 1e-6f && yaw.light[2] == W3D_SUN_Z,
              "grass matrix and lighting");
    }
    draws::Range full{5,65532};
    check(full.append({65537,3}) && !full.append({65540,3}), "submission cap");
    check(!draws::Range{0,2}.append({2,3}) && !draws::Range{1,3}.append({5,3}), "partial triangle and gap");
    W3dTerrainBatch batch{};
    batch.bmin[0] = -3; batch.bmax[0] = 3; batch.bmax[1] = 8;
    const float origin[3]{5,6,7};
    draws::Bounds bounds(origin,batch);
    check(bounds.radius == 5 && bounds.center[0] == 5 && bounds.center[1] == 10 && bounds.center[2] == 7, "terrain sphere");
    std::mt19937 rng(90210);
    unsigned joins = 0, skipped = 0;
    for (unsigned trial=0; trial<4096; ++trial) {
        W3dSubmesh sm[20]{};
        W3dSubLod lods[20]{};
        draws::Passes passes;
        const unsigned n = rng()%21, visible = 1+rng()%4, fading = rng()%(visible+1);
        for (unsigned i=0; i<n; ++i) {
            if (i && rng()%2) sm[i] = sm[i-1];
            else {
                sm[i].tex = rng()%3;
                sm[i].flags = rng()%4;
                const uint8_t blends[]{W3D_BLEND_OPAQUE,W3D_BLEND_ALPHAKEY,W3D_BLEND_ALPHA,W3D_BLEND_ADD};
                sm[i].blend = blends[rng()%4];
            }
            sm[i].firstIndex = 9*i;
            sm[i].indexCount = rng()%4 ? 9 : 6;
            for (unsigned l=0; l<W3D_MODEL_LODS; ++l) {
                lods[i].firstIndex[l] = 200*(l+1)+3*i;
                lods[i].indexCount[l] = rng()%3 ? 3 : 0;
            }
            passes.add(i,sm[i]);
        }
        draws::CityPlan plan;
        for (bool reduced : {false,true}) {
            const auto* table = reduced ? lods : nullptr;
            plan.build(sm,table,n);
            for (unsigned level=0; level<=(reduced ? W3D_MODEL_LODS : 0); ++level)
                for (bool alpha : {false,true}) {
                    auto slice = plan.slice(level,alpha);
                    unsigned cursor = slice.first;
                    for (uint32_t i=0; i<n; ++i) {
                        if (draws::blended(sm[i].blend)!=alpha) continue;
                        const auto& cmd=plan.commands.at(cursor++);
                        unsigned start=i;
                        auto ref=alpha ? draws::select(sm[i],table,i,level) : draws::combine(sm,table,i,n,level);
                        check(cmd.part==start && cmd.joined==i-start && cmd.range.first==ref.first &&
                              cmd.range.count==ref.count,"cached city commands preserve material, LOD and order");
                    }
                    check(cursor==slice.first+slice.count,"exact city command count");
                }
        }
        for (int alpha=0; alpha<2; ++alpha) {
            const auto span = passes.span(alpha,fading,visible,n);
            skipped += !span.count;
            std::vector<unsigned> old, now;
            for (int fast=0; fast<2; ++fast) {
                const unsigned end = fast ? span.first+span.count : n;
                for (unsigned i=fast ? span.first : 0; i<end; ++i) {
                    const auto& s = sm[i];
                    for (unsigned v=0; v<visible; ++v) {
                        const bool transparent = s.blend==W3D_BLEND_ALPHA || s.blend==W3D_BLEND_ADD;
                        if ((transparent || v<fading) != bool(alpha)) continue;
                        const unsigned level = (trial+v)%(W3D_MODEL_LODS+1);
                        draws::Range r{s.firstIndex,s.indexCount};
                        if (fast) {
                            unsigned start = i;
                            r = visible==1 && !alpha ? draws::combine(sm,lods,i,end,level) : draws::select(s,lods,i,level);
                            joins += i-start;
                        } else for (unsigned l=level; l>0; --l) {
                            if (!lods[i].indexCount[l-1]) continue;
                            r = {lods[i].firstIndex[l-1],lods[i].indexCount[l-1]};
                            break;
                        }
                        for (unsigned k=0; k<r.count; k+=3)
                            (fast ? now : old).push_back((v<<28)|(s.tex<<24)|(s.flags<<16)|(s.blend<<12)|(r.first+k));
                    }
                }
            }
            check(old == now, "same ordered triangles, instance and material in each pass");
        }
    }
    check(joins && skipped, "exercise both rendering shortcuts");
    std::printf("4096 synthetic groups: %u joins, %u empty passes\n", joins, skipped);
}

// The frame's grass clumps in shared buffers (grass_batch.hpp).
static void grassTest() {
    const std::vector<uint8_t> blob = model(2, false);
    check(gbatch::eligible(blob.data(), (uint32_t)blob.size()), "grass: model taken");
    const std::vector<uint8_t> glass = model(2, false, W3D_BLEND_ALPHA);
    check(!gbatch::eligible(glass.data(), (uint32_t)glass.size()), "grass: blended part not taken");
    check(gbatch::levelOf(1.0f) == gbatch::kLevels && gbatch::levelOf(0.0f) == 0 && gbatch::levelOf(0.5f) == gbatch::kLevels / 2,
          "grass: opacity steps");
    gbatch::Builder b;
    const float origin[3] = {96, 32, 0}, a[3] = {100, 40, 2}, c[3] = {90, 30, 1};
    const uintptr_t keys[2] = {11, 22};
    b.begin(origin, 1000, 1000);
    check(b.add(blob.data(), keys, a, 0.0f, 1.0f, 2.0f, gbatch::kLevels / 2), "grass: fading clump");   // a quarter turn
    check(b.add(blob.data(), keys, c, 1.0f, 0.0f, 1.0f, gbatch::kLevels), "grass: solid clump");
    check(b.indices() == 48 && b.verts() > 0, "grass: room counted");
    std::vector<W3dModelVertex> v(b.verts());
    std::vector<uint16_t> idx(b.indices());
    std::vector<gbatch::Draw> d;
    b.finish(v.data(), idx.data(), d);
    check(d.size() == 4 && d[0].level == gbatch::kLevels && d[1].level == gbatch::kLevels && d[2].level == gbatch::kLevels / 2,
          "grass: one draw per texture and step, solid first");
    uint32_t n = 0;
    bool inRange = true;
    for (const auto& x : d) { check(x.first == n, "grass: draws follow one another"); n += x.count; }
    for (uint16_t i : idx) inRange = inRange && i < v.size();
    check(n == 48 && inRange, "grass: indices");
    // the model's corner (1, 1, 0.5) of the quad grid: solid clump unturned at c, fading one a quarter turn, twice the size, at a
    auto has = [&](float x, float y, float z) {
        for (const W3dModelVertex& q : v)
            if (fabsf(q.x * gbatch::kUnit + origin[0] - x) < 0.01f && fabsf(q.y * gbatch::kUnit + origin[1] - y) < 0.01f &&
                fabsf(q.z * gbatch::kUnit + origin[2] - z) < 0.01f) return true;
        return false;
    };
    check(has(c[0] + 1, c[1] + 1, c[2] + 0.5f), "grass: placed");
    check(has(a[0] - 2, a[1] + 2, a[2] + 1), "grass: turned and scaled");
    b.begin(origin, 1000, 30);
    check(b.add(blob.data(), keys, a, 1.0f, 0.0f, 1.0f, 3) && !b.add(blob.data(), keys, c, 1.0f, 0.0f, 1.0f, 3) && b.indices() == 24,
          "grass: full buffers refuse the clump whole");
}

int main() {
    grassTest();
    testDrawRanges();
    testVisits();
    check(sbatch::bucketOf(0.5f) == 0 && sbatch::bucketOf(2.0f) == 1 && sbatch::bucketOf(8.0f) == 2 && sbatch::bucketOf(20.0f) == -1, "size classes");
    std::vector<uint8_t> m = model(4, true);
    check(sbatch::eligibleModel(m.data(), (uint32_t)m.size()), "an opaque model takes part");
    std::vector<uint8_t> blended = model(4, false, W3D_BLEND_ALPHA);
    check(!sbatch::eligibleModel(blended.data(), (uint32_t)blended.size()), "a model with a blended part does not");
    std::vector<uint8_t> cut = model(4, false, W3D_BLEND_ALPHAKEY);
    check(sbatch::eligibleModel(cut.data(), (uint32_t)cut.size()), "a cut-out part is fine");

    // three placements: turned 90 degrees about Z and scaled 2, plain, turned about X; textures A / B (the same for all)
    const uintptr_t keys[2] = {0xA, 0xB};
    std::vector<sbatch::MemberIn> mem = {
        {m.data(), {100, 200, 10}, {0, 0, 1.5707963f}, 2.0f, keys},
        {m.data(), {110, 205, 11}, {0, 0, 0}, 1.0f, keys},
        {m.data(), {120, 190, 12}, {0.3f, 0, 0}, 1.0f, keys},
    };
    const float origin[3] = {112, 198, 10};
    std::vector<sbatch::BatchOut> out = sbatch::build(mem, origin);
    check(out.size() == 2, "two batches: one per texture");
    if (out.size() != 2) { std::printf("STATIC BATCH: FAIL\n"); return 1; }
    const sbatch::BatchOut& a = out[0].tex == 0xA ? out[0] : out[1];
    check(a.count[0] == 3 * 8 * 6, "texture A: the left half of each of the three (8 quads each)");
    check(a.count[1] == 3 * 6 && a.count[2] == 3 * 6, "levels 1 and 2: the lighter part (2 triangles each)");
    bool inRange = true;
    for (uint16_t i : a.idx) inRange &= i < a.v.size();
    check(inRange, "every index inside the batch's vertices");
    // the first vertex of member 0 (grid 0,0 -> model (0,0,0)) is at its placement: (100,200,10) - origin
    auto pos = [&](const W3dModelVertex& q, float o[3]) {
        o[0] = q.x * a.scale[0] + a.offset[0]; o[1] = q.y * a.scale[1] + a.offset[1]; o[2] = q.z * a.scale[2] + a.offset[2];
    };
    float p[3];
    pos(a.v[0], p);
    check(fabsf(p[0] + 12) < 0.01f && fabsf(p[1] - 2) < 0.01f && fabsf(p[2] - 0) < 0.01f, "member 0's corner at its placement");
    // vertex (1,0) of member 0: model (1, 0, 0.5) * 2 turned 90 degrees -> (0, 2, 1) + (100,200,10) - origin = (-12, 4, 1)
    pos(a.v[1], p);
    check(fabsf(p[0] + 12) < 0.01f && fabsf(p[1] - 4) < 0.01f && fabsf(p[2] - 1) < 0.01f, "turn and scale baked in");
    // member 2 is turned about X: its normals lean (0, -sin, cos)
    const W3dModelVertex& last = a.v.back();
    const float nl = sqrtf((float)(last.nx * last.nx + last.ny * last.ny + last.nz * last.nz));
    check(fabsf(last.ny / nl + sinf(0.3f)) < 0.02f && fabsf(last.nz / nl - cosf(0.3f)) < 0.02f, "normals turned with the placement");
    // uvs: member 1's vertex (2,0) has u = 0.5
    {
        const size_t per = a.v.size() / 3;   // (each member contributes the same vertex range)
        const W3dModelVertex& q = a.v[per + 2];
        check(fabsf(q.u * a.uvScale - 0.5f) < 0.002f && fabsf(q.v * a.uvScale) < 0.002f, "texture coordinates kept");
    }
    // many members: more than 65535 vertices split into several batches of the same texture
    {
        std::vector<uint8_t> big = model(60, false);   // 61 x 61 = 3721 vertices
        check(sbatch::eligibleModel(big.data(), (uint32_t)big.size()), "a 3721-vertex model takes part");
        std::vector<sbatch::MemberIn> many;
        for (int i = 0; i < 40; ++i) many.push_back({big.data(), {(float)i, 0, 0}, {0, 0, 0}, 1.0f, keys});
        std::vector<sbatch::BatchOut> o2 = sbatch::build(many, origin);
        size_t aBatches = 0, verts = 0, tris = 0;
        bool ok = true;
        for (const auto& b : o2) {
            ok &= b.v.size() <= 65535;
            if (b.tex == 0xA) { ++aBatches; verts += b.v.size(); tris += b.count[0] / 3; }
        }
        check(ok && aBatches >= 2, "over 65535 vertices: split, each batch within 16-bit indices");
        check(tris == 40u * 30u * 60u * 2u, "no triangle lost in the split");
        (void)verts;
    }
    {
        auto lit = model(4,true,W3D_BLEND_ALPHAKEY);
        auto* h = reinterpret_cast<W3dModelHeader*>(lit.data());
        auto* s = reinterpret_cast<W3dSubmesh*>(lit.data()+h->offSubmeshes);
        s[1].flags |= W3D_SUBF_UNLIT;
        const uint8_t red[4]={255,30,10,0}, green[4]={10,255,30,77};
        auto members=mem;
        for(auto& member:members) member.blob=lit.data();
        const uint8_t dim[4]={20,20,20,0}, bright[4]={200,0,0,0};
        members[0].authoredLight=red;   members[0].ambientLight=dim;
        members[1].authoredLight=green; members[1].ambientLight=bright;
        auto batches=sbatch::build(members,origin);
        check(batches.size()==4,"indoor and outdoor separated, colors share batches");
        int indoor=0,outdoor=0;
        for(const auto& b:batches) {
            if(b.rgba.empty()){++outdoor;continue;}
            ++indoor;
            check(b.rgba.size()==4*b.v.size(),"color stream length");
            if(b.rgba.size()!=4*b.v.size()) continue;
            const bool unlit=(b.flags&W3D_SUBF_UNLIT)!=0;
            if(unlit) check(b.blend==W3D_BLEND_ALPHAKEY,"cutout blend retained");
            for(int k=0;k<sbatch::kLevels;++k) {
                bool ok=true, seen[2]={false,false};
                for(uint32_t j=b.first[k];j<b.first[k]+b.count[k];++j){
                    auto i=b.idx[j];
                    if(i>=b.v.size()){ok=false;continue;}
                    int member=i>=b.v.size()/2;
                    seen[member]=true;
                    const auto* color=&b.rgba[4*i];
                    // ambient + own colour * max(0, N.L), no brighter than white; an unlit part is white
                    const float n[3]={b.v[i].nx/127.f,b.v[i].ny/127.f,b.v[i].nz/127.f};
                    uint8_t expected[3]={255,255,255};
                    if(!unlit) w3d_doodad_light(member?bright:dim,member?green:red,n,expected);
                    for(int ch=0;ch<3;++ch) ok &= std::abs(color[ch]-expected[ch])<=2;
                    ok &= color[3]==0;
                }
                check(ok&&seen[0]&&seen[1],"LOD colors, unlit parts white, none of the outdoor light");
            }
        }
        check(indoor==2&&outdoor==2,"both material paths present");
    }
    std::printf("STATIC BATCH: %s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
