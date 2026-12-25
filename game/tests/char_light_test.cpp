// The light a unit takes from the floor under it (char_light.hpp)
#include <cstdio>
#include <cstring>
#include <vector>

#include "char_light.hpp"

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
    const auto runs = charlight::buildRuns(m.blob.data(), (uint32_t)m.blob.size());
    check(runs.size() == 3, "runs of 32 triangles");
    float c[4], z;
    const auto at = [&](float x, float y, float h, float below = 50) {
        const float p[3] = {x, y, h};
        return charlight::floorUnder(m.blob.data(), runs, m.colours.data(), p, below, c, &z);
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
    check(charlight::floorUnder(m.blob.data(), runs, nullptr, p, 50, c, &z) && c[3] == 1.0f, "no colours: outdoors");
    check(charlight::buildRuns(m.blob.data(), (uint32_t)m.blob.size() - 1).empty(), "a cut mesh is refused");

    float shown[4] = {1, 1, 1, 1};
    const float in[4] = {0.4f, 0.2f, 0.1f, 0}, outdoors[4] = {1, 1, 1, 1};
    charlight::approach(shown, in, 0.25f);
    check(near(shown[0], 0.4f) && near(shown[3], 0.75f), "in: the room's colour, the daylight fades");
    for (int i = 0; i < 3; ++i) charlight::approach(shown, in, 0.25f);
    check(near(shown[3], 0), "all the way in");
    charlight::approach(shown, outdoors, 0.25f);
    check(near(shown[0], 0.4f) && near(shown[3], 0.25f), "out: the room's colour stays while it fades");
    std::printf("CHAR LIGHT: %s\n", bad ? "FAIL" : "PASS");
    return bad != 0;
}
