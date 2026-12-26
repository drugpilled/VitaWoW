// 6.42: the portal walk (wmo_portals.cpp, WoWee's rules) on a small building: an outdoor street group S (big box) and inside it
// the rooms A - B - C in a row, D off A's side, A's door opens onto S; plus a second copy of the building 60 yards on, turned like a
// placement. Checks when culling happens at all (indoors only), the walk, the seeds and the neighbour lookup.
#include <math.h>
#include <stdio.h>

#include <cstdio>
#include <vector>

#include "wmo_portals.hpp"

using namespace wmoportal;

static int bad = 0;
static void check(bool ok, const char* what) { if (!ok) { std::printf("FAIL %s\n", what); ++bad; } }

struct V3 { float x, y, z; };
static V3 sub(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

static W3dPortal mk(uint32_t toModel, V3 c, V3 oc, V3 mid, V3 n, float r) {
    W3dPortal p{};
    p.toModel = toModel;
    p.delta[0] = oc.x - c.x; p.delta[1] = oc.y - c.y; p.delta[2] = oc.z - c.z;
    p.plane[0] = n.x; p.plane[1] = n.y; p.plane[2] = n.z;
    p.plane[3] = dot(n, sub(mid, c));
    p.center[0] = mid.x - c.x; p.center[1] = mid.y - c.y; p.center[2] = mid.z - c.z;
    p.radius = r;
    return p;
}

struct View { float cam[3], fwd[3]; };
static bool inView(void* ctx, const float c[3], float r) {   // a half space in front of the camera
    const View* v = (const View*)ctx;
    const float d = (c[0] - v->cam[0]) * v->fwd[0] + (c[1] - v->cam[1]) * v->fwd[1] + (c[2] - v->cam[2]) * v->fwd[2];
    return d > -r;
}

int main() {
    {
        const float rot[3] = {0.3f, -0.4f, 1.1f}, v[3] = {1.5f, -2.0f, 0.7f};
        float a[3], b[3];
        rotate(rot, v, a);
        unrotate(rot, a, b);
        check(fabsf(b[0] - v[0]) < 1e-5f && fabsf(b[1] - v[1]) < 1e-5f && fabsf(b[2] - v[2]) < 1e-5f, "unrotate undoes rotate");
        const float q[3] = {0, 0, 1.5707963f}, x[3] = {1, 0, 0};
        rotate(q, x, a);
        check(fabsf(a[0]) < 1e-5f && fabsf(a[1] - 1) < 1e-5f, "a quarter turn about Z takes +x to +y");
    }
    // the building in its own frame: rooms 10 x 10 x 6 (boxes +-5, +-5, +-3 around the centres); the street S south of them (y < -5)
    const V3 cA = {0, 0, 0}, cB = {10, 0, 0}, cC = {20, 0, 0}, cD = {0, 10, 0}, cS = {10, -15, 0};
    const W3dPortal pAB = mk(2, cA, cB, {5, 0, 0}, {1, 0, 0}, 2), pAD = mk(4, cA, cD, {0, 5, 0}, {0, 1, 0}, 2), pAS = mk(5, cA, cS, {0, -5, 0}, {0, -1, 0}, 2);
    const W3dPortal pBA = mk(1, cB, cA, {5, 0, 0}, {-1, 0, 0}, 2), pBC = mk(3, cB, cC, {15, 0, 0}, {1, 0, 0}, 2);
    const W3dPortal pCB = mk(2, cC, cB, {15, 0, 0}, {-1, 0, 0}, 2), pDA = mk(1, cD, cA, {0, 5, 0}, {0, -1, 0}, 2);
    const W3dPortal pSA = mk(1, cS, cA, {0, -5, 0}, {0, 1, 0}, 2);
    const W3dPortal portalsA[] = {pAB, pAD, pAS}, portalsB[] = {pBA, pBC}, portalsC[] = {pCB}, portalsD[] = {pDA}, portalsS[] = {pSA};
    struct Room { uint32_t model; V3 c; const W3dPortal* p; uint32_t n; bool interior; float half[3]; };
    const Room rooms[] = {{1, cA, portalsA, 3, true, {5, 5, 3}}, {2, cB, portalsB, 2, true, {5, 5, 3}}, {3, cC, portalsC, 1, true, {5, 5, 3}},
                          {4, cD, portalsD, 1, true, {5, 5, 3}}, {5, cS, portalsS, 1, false, {25, 10, 8}}};
    const float yaw = 0.7f;
    std::vector<Node> nodes;
    for (int copy = 0; copy < 2; ++copy)
        for (const Room& r : rooms) {
            Node n;
            n.modelId = r.model;
            n.portals = r.p; n.nPortals = r.n; n.hasTable = true; n.interior = r.interior;
            n.rot[2] = yaw;
            const float loc[3] = {r.c.x, r.c.y, r.c.z};
            float w[3];
            rotate(n.rot, loc, w);
            n.pos[0] = 100 + copy * 60 + w[0]; n.pos[1] = 200 + w[1]; n.pos[2] = 5 + w[2];
            for (int k = 0; k < 3; ++k) { n.bmin[k] = -r.half[k]; n.bmax[k] = r.half[k]; }
            n.radius = 9;
            n.inst = (uint32_t)nodes.size();
            nodes.push_back(n);
        }
    buildGraph(nodes);
    check(nodes[0].next[0] == 1 && nodes[0].next[2] == 4, "A's portals lead to B and S of the same copy");
    check(nodes[5].next[0] == 6, "the second copy's A leads to its own B");
    check(nodes[0].comp == nodes[4].comp && nodes[0].comp != nodes[5].comp, "two buildings: one per copy");
    auto seen = [&](int copy, uint32_t model, uint32_t frame) { return nodes[copy * 5 + model - 1].stamp == frame; };
    auto worldOf = [&](V3 p, float out[3]) {
        const float loc[3] = {p.x, p.y, p.z};
        rotate(nodes[0].rot, loc, out);
        out[0] += 100; out[1] += 200; out[2] += 5;
    };
    auto dirOf = [&](V3 d, float out[3]) { const float loc[3] = {d.x, d.y, d.z}; rotate(nodes[0].rot, loc, out); };
    View v;

    // 1. in room A, looking along +x: culling in copy 0; B and C through the doors ahead, D's door is beside (half space: in view)
    worldOf({-1, 0, 1.5f}, v.cam);
    dirOf({1, 0, 0}, v.fwd);
    uint32_t cut = reach(nodes, v.cam, nullptr, inView, &v, 1);
    check(cut == nodes[0].comp, "indoors in A: the building is culled");
    check(seen(0, 1, 1) && seen(0, 2, 1) && seen(0, 3, 1), "A, B, C reached");
    check(seen(0, 5, 1), "the street (outdoor group) is always a seed");
    // 2. looking back (-x): B, C behind; A's door to the street and the street's door seed A again
    dirOf({-1, 0, 0}, v.fwd);
    reach(nodes, v.cam, nullptr, inView, &v, 2);
    check(seen(0, 1, 2) && !seen(0, 2, 2) && !seen(0, 3, 2), "turned around: B and C hidden");
    // 3. the character in B while the camera is in A looking away: B is seeded by the character
    const float viewer[3] = {0, 0, 0};
    float vw[3];
    worldOf({10, 0, 1}, vw);
    (void)viewer;
    reach(nodes, v.cam, vw, inView, &v, 3);
    check(seen(0, 2, 3), "the character's room is drawn even when the camera's view misses its door");
    // 4. on the street (outdoor group's box, no room's): nothing is culled
    worldOf({10, -15, 1.5f}, v.cam);
    check(reach(nodes, v.cam, nullptr, inView, &v, 4) == kNone, "on the street: no culling");
    // 5. outside every box: nothing is culled
    worldOf({10, -60, 1.5f}, v.cam);
    check(reach(nodes, v.cam, nullptr, inView, &v, 5) == kNone, "far outside: no culling");
    // 6. a doorway: inside A's box and the street's box at once (the street box grown to reach into A): no culling
    {
        std::vector<Node> n2 = nodes;
        n2[4].bmax[1] = 15;   // the street's box now reaches y = 0 of the building (into room A)
        worldOf({0, -3, 1.5f}, v.cam);
        check(reach(n2, v.cam, nullptr, inView, &v, 6) == kNone, "a doorway (an outdoor box holds the camera too): no culling");
    }
    // 7. a room without portals (a dead end) holding the camera: no culling
    {
        std::vector<Node> n2 = nodes;
        n2[3].nPortals = 0;
        worldOf({0, 10, 1.5f}, v.cam);
        check(reach(n2, v.cam, nullptr, inView, &v, 7) == kNone, "a dead-end room: no culling");
    }
    // 8. indoors in copy 1: copy 0 untouched (its comp is not the one returned)
    {
        float c1[3];
        worldOf({-1, 0, 1.5f}, c1);
        float d[3] = {60, 0, 0};
        v.cam[0] = c1[0] + d[0]; v.cam[1] = c1[1]; v.cam[2] = c1[2];
        dirOf({1, 0, 0}, v.fwd);
        cut = reach(nodes, v.cam, nullptr, inView, &v, 8);
        check(cut == nodes[5].comp && !seen(0, 1, 8), "indoors in the second copy: only that one is culled");
    }
    // 6.56: from outside - the street S's door into A (normal +y out of S), A's portals on to B (+x) and D (+y)
    {
        auto oseen = [&](int copy, uint32_t model, uint32_t frame) { return nodes[copy * 5 + model - 1].ostamp == frame; };
        // 9. 100 yd south of the building, looking north: S is in view, its door faces the camera -> A; A's door to D faces it too
        worldOf({10, -100, 1.5f}, v.cam);
        dirOf({0, 1, 0}, v.fwd);
        uint32_t n = reachOutside(nodes, v.cam, kNone, 533.0f, inView, &v, 20);
        check(oseen(0, 1, 20) && oseen(0, 4, 20), "from the street far out: A and D seen through the doors");
        check(!oseen(0, 2, 20), "B: the camera is on its side of A's plane to it (x 10 > 5): not through A");
        check(n >= 2 && !oseen(0, 5, 20), "only interior groups are marked");
        // 10. the same with a draw distance of 50: the street group (85 yd away) is past it -> nothing
        check(reachOutside(nodes, v.cam, kNone, 50.0f, inView, &v, 21) == 0 && !oseen(0, 1, 21), "past the draw distance: nothing");
        // 11. turned away: nothing in view
        dirOf({0, -1, 0}, v.fwd);
        reachOutside(nodes, v.cam, kNone, 533.0f, inView, &v, 22);
        check(!oseen(0, 1, 22), "looking away: A not reached");
        // 12. north of the building looking south: S's door to A is seen from behind
        worldOf({0, 100, 1.5f}, v.cam);
        reachOutside(nodes, v.cam, kNone, 533.0f, inView, &v, 23);
        check(!oseen(0, 1, 23), "the door seen from behind: A not reached through it");
        // 13. the building reach() culls (the camera inside it) is left to reach()
        worldOf({0, -100, 1.5f}, v.cam);
        dirOf({0, 1, 0}, v.fwd);
        reachOutside(nodes, v.cam, nodes[0].comp, 533.0f, inView, &v, 24);
        check(!oseen(0, 1, 24) && oseen(1, 1, 24), "skipComp: copy 0 left out, copy 1 reached");
    }
    // 6.57c: a stand-in (two interior groups with portals only between them, no outdoor group) is not linked to the outside;
    // the building with its street is
    {
        check(nodes[0].outdoorLinked && nodes[1].outdoorLinked && nodes[2].outdoorLinked && nodes[4].outdoorLinked, "the building's rooms linked");
        std::vector<Node> n2;
        const V3 cP = {0, 0, 0}, cQ = {10, 0, 0};
        static const W3dPortal pPQ = mk(21, cP, cQ, {5, 0, 0}, {1, 0, 0}, 2), pQP = mk(20, cQ, cP, {5, 0, 0}, {-1, 0, 0}, 2);
        const W3dPortal* tabs[2] = {&pPQ, &pQP};
        for (int k = 0; k < 2; ++k) {
            Node n;
            n.modelId = 20 + k;
            n.portals = tabs[k]; n.nPortals = 1; n.hasTable = true; n.interior = true;
            n.pos[0] = 500.0f + 10.0f * k; n.pos[1] = 500; n.pos[2] = 5;
            for (int q = 0; q < 3; ++q) { n.bmin[q] = -5; n.bmax[q] = 5; }
            n.radius = 9;
            n2.push_back(n);
        }
        n2.push_back(nodes[0]);   // (and a room of the real building beside them, with its street)
        n2.push_back(nodes[4]);
        buildGraph(n2);
        check(n2[0].comp == n2[1].comp && !n2[0].outdoorLinked && !n2[1].outdoorLinked, "the stand-in's groups: not linked");
        check(n2[2].outdoorLinked && n2[3].outdoorLinked, "the room with its street: linked");
    }
    // The view narrowed at every door: random floors of 5 x 5 rooms with random doors, random cameras. Every room a ray from the camera
    // gets into through the doors must be reached, whatever the ray; and it must leave out rooms that the plain walk draws.
    {
        uint32_t seed = 7;
        auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) / 16777216.0f; };
        const int N = 5;
        long lost = 0, narrow = 0, plain = 0, through = 0;
        for (int floor = 0; floor < 60; ++floor) {
            bool door[N * N][2] = {};   // to +x, to +y
            std::vector<std::vector<W3dPortal>> tab(N * N);
            auto at = [&](int i) { return V3{(float)(i % N) * 10, (float)(i / N) * 10, 0}; };
            for (int i = 0; i < N * N; ++i)
                for (int a = 0; a < 2; ++a) {
                    if ((a ? i / N : i % N) == N - 1 || rnd() < 0.35f) continue;
                    door[i][a] = true;
                    const int j = i + (a ? N : 1);
                    const V3 c = at(i), o = at(j), mid = {(c.x + o.x) / 2, (c.y + o.y) / 2, 0}, n = {a ? 0.f : 1.f, a ? 1.f : 0.f, 0};
                    tab[i].push_back(mk(100 + j, c, o, mid, n, 2.1f));   // (a square of half 1.45)
                    tab[j].push_back(mk(100 + i, o, c, mid, {-n.x, -n.y, 0}, 2.1f));
                }
            std::vector<Node> g(N * N);
            for (int i = 0; i < N * N; ++i) {
                g[i].modelId = 100 + i;
                g[i].portals = tab[i].data(); g[i].nPortals = (uint32_t)tab[i].size(); g[i].hasTable = g[i].interior = true;
                g[i].pos[0] = at(i).x; g[i].pos[1] = at(i).y;
                const float h[3] = {5, 5, 3};
                for (int k = 0; k < 3; ++k) { g[i].bmin[k] = -h[k]; g[i].bmax[k] = h[k]; }
                g[i].radius = 9;
            }
            buildGraph(g);
            for (int shot = 0; shot < 40; ++shot) {
                View v{{rnd() * 48 - 4, rnd() * 48 - 4, rnd() * 4 - 2}, {0, 0, 0}};
                const float yaw = rnd() * 6.2831853f, pitch = rnd() - 0.5f;
                Sight s;
                const float f[3] = {cosf(pitch) * cosf(yaw), cosf(pitch) * sinf(yaw), sinf(pitch)}, r[3] = {sinf(yaw), -cosf(yaw), 0};
                const float u[3] = {-sinf(pitch) * cosf(yaw), -sinf(pitch) * sinf(yaw), cosf(pitch)};
                for (int k = 0; k < 3; ++k) { v.fwd[k] = s.fwd[k] = f[k]; s.right[k] = r[k]; s.up[k] = u[k]; }
                s.tanX = 1.0f; s.tanY = 0.6f;
                const uint32_t fr = (uint32_t)(1000 + floor * 100 + shot * 2);
                if (reach(g, v.cam, nullptr, inView, &v, fr) == kNone) continue;   // (a room without a door)
                std::vector<char> old(N * N);
                for (int i = 0; i < N * N; ++i) { old[i] = g[i].stamp == fr; plain += old[i]; }
                reach(g, v.cam, nullptr, inView, &v, fr + 1, &s);
                for (int i = 0; i < N * N; ++i) { const bool on = g[i].stamp == fr + 1; narrow += on; check(!on || old[i], "narrowing never adds a room"); }
                for (int ray = 0; ray < 400; ++ray) {
                    const float tx = (rnd() * 2 - 1) * s.tanX, ty = (rnd() * 2 - 1) * s.tanY;
                    float p[3] = {v.cam[0], v.cam[1], v.cam[2]}, d[3];
                    for (int k = 0; k < 3; ++k) d[k] = f[k] + tx * r[k] + ty * u[k];
                    int x = (int)floorf((p[0] + 5) / 10), y = (int)floorf((p[1] + 5) / 10);
                    for (int step = 0; step < 12; ++step) {   // from wall to wall
                        const int a = (d[0] ? ((x * 10 + (d[0] > 0 ? 5 : -5)) - p[0]) / d[0] : 1e30f) < (d[1] ? ((y * 10 + (d[1] > 0 ? 5 : -5)) - p[1]) / d[1] : 1e30f) ? 0 : 1;
                        const float tt = (((a ? y : x) * 10 + (d[a] > 0 ? 5 : -5)) - p[a]) / d[a];
                        for (int k = 0; k < 3; ++k) p[k] += tt * d[k];
                        const float off = a ? p[0] - x * 10 : p[1] - y * 10;
                        const int nx = x + (a ? 0 : d[0] > 0 ? 1 : -1), ny = y + (a ? (d[1] > 0 ? 1 : -1) : 0);
                        if (nx < 0 || ny < 0 || nx >= N || ny >= N || fabsf(off) > 1.45f || fabsf(p[2]) > 1.45f) break;
                        if (!door[(d[a] > 0 ? y * N + x : ny * N + nx)][a]) break;
                        x = nx; y = ny;
                        ++through;
                        if (g[y * N + x].stamp != fr + 1) ++lost;
                    }
                }
            }
        }
        check(lost == 0, "no room seen through the doors is left out");
        check(through > 10000 && narrow * 10 < plain * 8, "and rooms are left out");
        std::printf("doors: %ld rays into a room, %ld lost; %ld rooms drawn, %ld without narrowing\n", through, lost, narrow, plain);
    }
    // a doodad stands in the rooms its box touches, and is hidden when the walk reached none of them
    {
        const float lo[3] = {-1, -1, -1}, hi[3] = {1, 1, 1}, tall[3] = {1, 1, 40};
        const float loc[3] = {4.5f, 0, 0};
        float w[3];
        rotate(nodes[0].rot, loc, w);
        Placed d{{100 + w[0], 200 + w[1], 5 + w[2]}, {0, 0, 0.3f}, 1.0f, lo, hi};
        check(touches(nodes[0], d, 0) && touches(nodes[1], d, 0) && !touches(nodes[2], d, 0) && !touches(nodes[3], d, 0), "on the doorstep of A and B: in both");
        d.pos[2] = 5 - 20;
        check(!touches(nodes[0], d, 0), "20 yards under the floor: not in it");
        d.bmax = tall;
        check(touches(nodes[0], d, 0), "unless it is that tall");
        d.scale = 0.1f;
        check(!touches(nodes[0], d, 0), "its scale counts");
        for (Node& n : nodes) n.stamp = 1;
        nodes[1].stamp = 5000;
        const uint32_t ab[2] = {0, 1}, ad[2] = {0, 3}, as[2] = {0, 4};
        const uint32_t comp = nodes[0].comp;
        check(!hidden(nodes, ab, 2, comp, 5000), "one of its rooms reached: drawn");
        check(hidden(nodes, ad, 2, comp, 5000), "none reached: hidden");
        check(!hidden(nodes, as, 2, comp, 5000), "partly in the street: drawn");
        check(!hidden(nodes, ad, 0, comp, 5000) && !hidden(nodes, ad, 2, kNone, 5000) && !hidden(nodes, ad, 2, nodes[5].comp, 5000), "no rooms, no culling, another building: drawn");
    }
    std::printf("WMO PORTALS: %s (%d failed)\n", bad ? "FAIL" : "PASS", bad);
    return bad ? 1 : 0;
}
