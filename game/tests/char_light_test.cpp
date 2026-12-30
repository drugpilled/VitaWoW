// The light a unit takes from the floor under it (char_light.hpp)
#include <cstdio>
#include <cstring>
#include <vector>

#include "char_light.hpp"
#include "furniture_light.hpp"
#include "helper_models.hpp"

static int bad = 0;
static void check(bool ok, const char* what) {
    if (!ok) { ++bad; std::printf("FAIL %s\n", what); }
}
static bool near(float a, float b, float e = 0.01f) { return fabsf(a - b) <= e; }

struct V { float x, y, z; uint8_t c[4]; };
struct Mesh { std::vector<uint8_t> blob, colours; };
// a mesh of loose triangles in units of 1/100 yd
static Mesh mesh(const std::vector<V>& vs) {
    Mesh m;
    W3dModelHeader h{};
    for (int k = 0; k < 3; ++k) h.posScale[k] = 0.01f;
    h.vertexCount = h.indexCount = (uint32_t)vs.size();
    h.submeshCount = 1;
    h.offSubmeshes = sizeof h;
    h.offVertices = h.offSubmeshes + sizeof(W3dSubmesh);
    h.offIndices = h.offVertices + h.vertexCount * sizeof(W3dModelVertex);
    m.blob.resize(h.offIndices + h.indexCount * 2);
    W3dSubmesh s{};
    s.indexCount = h.indexCount;
    std::memcpy(m.blob.data(), &h, sizeof h);
    std::memcpy(m.blob.data() + h.offSubmeshes, &s, sizeof s);
    for (size_t i = 0; i < vs.size(); ++i) {
        W3dModelVertex v{};
        v.x = (int16_t)lroundf(vs[i].x * 100); v.y = (int16_t)lroundf(vs[i].y * 100); v.z = (int16_t)lroundf(vs[i].z * 100);
        std::memcpy(m.blob.data() + h.offVertices + i * sizeof v, &v, sizeof v);
        const uint16_t ix = (uint16_t)i;
        std::memcpy(m.blob.data() + h.offIndices + i * 2, &ix, 2);
        m.colours.insert(m.colours.end(), vs[i].c, vs[i].c + 4);
    }
    return m;
}
static void quad(std::vector<V>& v, float x0, float y0, float x1, float y1, float z, const uint8_t l[4], const uint8_t r[4]) {
    V a{x0, y0, z, {}}, b{x1, y0, z, {}}, c{x1, y1, z, {}}, d{x0, y1, z, {}};
    std::memcpy(a.c, l, 4); std::memcpy(d.c, l, 4); std::memcpy(b.c, r, 4); std::memcpy(c.c, r, 4);
    for (const V& q : {a, b, c, a, c, d}) v.push_back(q);
}

int main() {
    const uint8_t room[4] = {100, 50, 20, 0}, lamp[4] = {200, 150, 120, 0}, door[4] = {100, 50, 20, 255}, cellar[4] = {10, 20, 30, 0};
    std::vector<V> vs;
    quad(vs, 0, 0, 10, 10, 0, room, lamp);       // a floor, brighter towards x = 10
    quad(vs, 10, 0, 20, 10, 0, room, door);      // the strip to the door
    quad(vs, 0, 0, 20, 10, -5, cellar, cellar);  // a cellar under both
    quad(vs, 0, 0, 20, 10, 4, lamp, lamp);       // the ceiling
    for (int i = 0; i < 40; ++i) quad(vs, 100 + i, 0, 101 + i, 1, 0, room, room);   // the rest of the hall
    const Mesh m = mesh(vs);
    const auto floor = charlight::buildFloor(m.blob.data(), (uint32_t)m.blob.size());
    check(floor.tris.size() == 88 && floor.runs.size() == 6, "88 triangles in runs of 16");
    float c[4], z;
    const auto at = [&](float x, float y, float h, float below = 50) {
        const float p[3] = {x, y, h};
        return charlight::floorUnder(m.blob.data(), floor, m.colours.data(), p, below, c, &z);
    };
    check(at(5, 5, 0.5f) && near(z, 0) && near(c[0], 150 / 255.f) && near(c[1], 100 / 255.f) && near(c[3], 0), "colour between the vertices, not the ceiling's nor the cellar's");
    check(at(2.5f, 7, 0.5f) && near(c[0], 125 / 255.f), "a quarter of the way");
    check(at(15, 5, 0.5f) && near(c[3], 0.5f) && near(c[0], 100 / 255.f), "half out of the door");
    check(at(5, 5, 3.0f) && near(z, 0), "in a jump: still the floor");
    check(at(5, 5, -1.0f) && near(z, -5) && near(c[2], 30 / 255.f), "in the cellar");
    check(at(5, 5, 0.0f) && near(z, 0), "feet on the floor");
    check(!at(5, 5, -6), "under everything");
    check(!at(50, 5, 0.5f), "beside the building");
    check(!at(5, 5, 3.5f, 2), "too high above it");
    check(at(120.5f, 0.5f, 1) && near(c[0], 100 / 255.f), "a later run");
    const float p[3] = {5, 5, 0.5f};
    check(charlight::floorUnder(m.blob.data(), floor, nullptr, p, 50, c, &z) && c[3] == 1.0f, "no colours: outdoors");
    check(charlight::buildFloor(m.blob.data(), (uint32_t)m.blob.size() - 1).runs.empty(), "a cut mesh is refused");

    // a big uneven mesh in no order, with walls: the same answer as looking at every triangle
    {
        std::vector<V> big;
        uint32_t seed = 7;
        const auto rnd = [&](float a, float b) { seed = seed * 1103515245u + 12345u; return a + (b - a) * (float)((seed >> 16) & 0x7fff) / 32767.0f; };
        for (int i = 0; i < 3000; ++i) {
            const float x = rnd(-100, 100), y = rnd(-100, 100), zz = rnd(-20, 20);
            const bool wall = i % 4 == 0;
            for (int k = 0; k < 3; ++k)
                big.push_back({wall ? x : x + rnd(-8, 8), y + rnd(-8, 8), zz + rnd(-2, 2), {(uint8_t)rnd(0, 255), (uint8_t)rnd(0, 255), (uint8_t)rnd(0, 255), (uint8_t)rnd(0, 255)}});
        }
        const Mesh b = mesh(big);
        const auto fast = charlight::buildFloor(b.blob.data(), (uint32_t)b.blob.size());
        charlight::FloorMesh all = fast;   // one run around everything
        for (const auto& r : fast.runs)
            for (int k = 0; k < 3; ++k) { all.runs[0].lo[k] = std::min(all.runs[0].lo[k], r.lo[k]); all.runs[0].hi[k] = std::max(all.runs[0].hi[k], r.hi[k]); }
        all.runs.resize(1);
        all.runs[0].first = 0;
        all.runs[0].count = (uint32_t)all.tris.size();
        check(fast.tris.size() <= 2250 && fast.tris.size() > 2000, "the walls are left out");
        int same = 0, hits = 0;
        for (int i = 0; i < 2000; ++i) {
            const float q[3] = {rnd(-100, 100), rnd(-100, 100), rnd(-25, 25)};
            float c1[4] = {}, c2[4] = {}, z1 = 0, z2 = 0;
            const bool h1 = charlight::floorUnder(b.blob.data(), fast, b.colours.data(), q, 30, c1, &z1);
            const bool h2 = charlight::floorUnder(b.blob.data(), all, b.colours.data(), q, 30, c2, &z2);
            same += h1 == h2 && z1 == z2 && !std::memcmp(c1, c2, sizeof c1);
            hits += h1;
        }
        check(same == 2000 && hits > 500, "the runs find what every triangle would");
    }

    float shown[4] = {1, 1, 1, 1};
    const float in[4] = {0.4f, 0.2f, 0.1f, 0}, outdoors[4] = {1, 1, 1, 1};
    charlight::approach(shown, in, 0.25f);
    check(near(shown[0], 0.4f) && near(shown[3], 0.75f), "in: the room's colour, the daylight fades");
    for (int i = 0; i < 3; ++i) charlight::approach(shown, in, 0.25f);
    check(near(shown[3], 0), "all the way in");
    charlight::approach(shown, outdoors, 0.25f);
    check(near(shown[0], 0.4f) && near(shown[3], 0.25f), "out: the room's colour stays while it fades");
    {   // furniture shared by a room and the outside (#306)
        const uint32_t sails = w3d_fnv1a("World\\Azeroth\\BootyBay\\PassiveDoodad\\BootyEntrance\\BootyBayEntrance_02.m2");
        const W3dPlacementLight black{7, {0, 0, 0, 255}, {0, 0, 0, 0}}, lit{7, {40, 30, 20, 255}, {0, 0, 0, 0}}, soft{7, {0, 0, 0, 255}, {9, 9, 9, 0}};
        check(furnitureInDaylight(sails, black), "the sails at Booty Bay's entrance take the daylight");
        check(!furnitureInDaylight(sails, lit) && !furnitureInDaylight(sails, soft), "not where they have a light of their own");
        check(!furnitureInDaylight(w3d_fnv1a("world/generic/passivedoodads/furniture/containers/sack01.m2"), black), "black furniture of a dark room stays dark");
    }
    {   // the walking helper under the auctioneers is never drawn, the furniture beside it is
        check(helperModel(w3d_fnv1a("WORLD\\KHAZMODAN\\IRONFORGE\\PASSIVEDOODADS\\AUCTIONHOUSE\\AUCTIONEERCOLLISION.m2")), "the auctioneers' walking helper is hidden");
        check(!helperModel(w3d_fnv1a("world/generic/passivedoodads/barrel/barrel01.m2")), "a barrel is drawn");
    }
    std::printf("CHAR LIGHT: %s\n", bad ? "FAIL" : "PASS");
    return bad != 0;
}
