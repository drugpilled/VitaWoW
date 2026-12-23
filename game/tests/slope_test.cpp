// 6.18c: the walking rules on synthetic data (no pack): the slope limit of the terrain (w3d_slope_move over a GRND of tilted
// ground), the step height on building floors (w3d_walk_height over a COLL with floors 1 and 2 yards up) and the wall/floor
// boundary that the converter and the client share (W3D_WALK_MIN_NZ).
#include "w3d_collision.h"
#include "w3d_ground.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

static int g_fail = 0;
#define CHECK(c, ...) do { if (!(c)) { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// A tile whose ground rises along render x: z = z0 + tan(deg) * (x - 260) for x within 10 yd of 260, flat beyond.
static std::vector<uint8_t> tiltedGround(float deg, float z0) {
    std::vector<uint8_t> b(sizeof(W3dGroundHeader) + 256 * sizeof(W3dGroundChunk));
    W3dGroundHeader* h = (W3dGroundHeader*)b.data();
    std::memset(h, 0, sizeof *h);
    h->origin[0] = 0; h->origin[1] = 0; h->origin[2] = 0;
    h->zScale = 0.002f;   // 65535 * 0.002 = 131 yd of range
    h->chunkCount = 256;
    W3dGroundChunk* c = (W3dGroundChunk*)(b.data() + sizeof *h);
    const float q = 533.33333f / 128.0f, t = tanf(deg * 3.14159265f / 180.0f);
    for (int cy = 0; cy < 16; ++cy)
        for (int cx = 0; cx < 16; ++cx) {
            W3dGroundChunk& ch = c[cy * 16 + cx];
            std::memset(&ch, 0, sizeof ch);
            ch.flags = W3D_GROUND_CHUNK_PRESENT;
            for (int i = 0; i < 145; ++i) {
                int r = i / 17, k = i % 17;
                float row = cy * 8 + r + (k >= 9 ? 0.5f : 0.0f);
                float x = (1.0f - row / 128.0f) * 533.33333f;
                float dx = x - 260.0f;
                if (dx < -10.0f) dx = -10.0f;
                if (dx > 10.0f) dx = 10.0f;   // (the slope is 20 yd wide: 80 degrees must fit the 16-bit range)
                float z = z0 + t * dx;
                ch.h[i] = (uint16_t)lroundf(z / h->zScale);
            }
        }
    return b;
}

// A tile whose ground height is a profile of render x (for narrow bands and ledges).
static std::vector<uint8_t> profileGround(float (*profile)(float)) {
    std::vector<uint8_t> b(sizeof(W3dGroundHeader) + 256 * sizeof(W3dGroundChunk));
    W3dGroundHeader* h = (W3dGroundHeader*)b.data();
    std::memset(h, 0, sizeof *h);
    h->zScale = 0.002f;
    h->chunkCount = 256;
    W3dGroundChunk* c = (W3dGroundChunk*)(b.data() + sizeof *h);
    for (int cy = 0; cy < 16; ++cy)
        for (int cx = 0; cx < 16; ++cx) {
            W3dGroundChunk& ch = c[cy * 16 + cx];
            std::memset(&ch, 0, sizeof ch);
            ch.flags = W3D_GROUND_CHUNK_PRESENT;
            for (int i = 0; i < 145; ++i) {
                int r = i / 17, k = i % 17;
                float row = cy * 8 + r + (k >= 9 ? 0.5f : 0.0f);
                float x = (1.0f - row / 128.0f) * 533.33333f;
                ch.h[i] = (uint16_t)lroundf(profile(x) / h->zScale);
            }
        }
    return b;
}

int main() {
    std::puts("-- slope limit of the terrain");
    for (float deg : {20.0f, 40.0f, 49.0f, 51.0f, 60.0f, 80.0f}) {
        std::vector<uint8_t> g = tiltedGround(deg, 70.0f);
        const uint8_t* gp = g.data();
        W3dGroundHit hit;
        CHECK(w3d_ground_at(gp, 260.0f, 260.0f, &hit), "no ground");
        const float want = cosf(deg * 3.14159265f / 180.0f);
        CHECK(fabsf(hit.nz - want) < 0.003f, "%.0f deg: normal z %.4f want %.4f", deg, hit.nz, want);
        const bool walkable = deg < W3D_WALK_MAX_SLOPE_DEG;
        float zf;
        w3d_ground_height(gp, 260.0f, 260.0f, &zf, nullptr);
        // uphill = towards +x (z grows with x)
        float tx = 261.0f, ty = 260.0f;
        int cut = w3d_slope_move(gp, gp, 260.0f, 260.0f, zf, 1.5f, &tx, &ty);
        CHECK(cut == (walkable ? 0 : 1), "%.0f deg uphill: %s", deg, cut ? "blocked" : "free");
        if (!walkable) CHECK(fabsf(tx - 260.0f) < 1e-3f && fabsf(ty - 260.0f) < 1e-3f, "%.0f deg: uphill part not removed (%.3f %.3f)", deg, tx, ty);
        // diagonal uphill: the contour part (y) stays
        tx = 261.0f; ty = 261.0f;
        w3d_slope_move(gp, gp, 260.0f, 260.0f, zf, 1.5f, &tx, &ty);
        if (!walkable) CHECK(fabsf(tx - 260.0f) < 1e-3f && fabsf(ty - 261.0f) < 1e-3f, "%.0f deg diagonal: got %.3f %.3f", deg, tx, ty);
        // downhill and along the contour are free
        tx = 259.0f; ty = 260.0f;
        CHECK(!w3d_slope_move(gp, gp, 260.0f, 260.0f, zf, 1.5f, &tx, &ty), "%.0f deg downhill blocked", deg);
        tx = 260.0f; ty = 261.0f;
        CHECK(!w3d_slope_move(gp, gp, 260.0f, 260.0f, zf, 1.5f, &tx, &ty), "%.0f deg along the contour blocked", deg);
        // on a building floor (feet 12 yd above this ground) the terrain below does not count
        tx = 261.0f; ty = 260.0f;
        CHECK(!w3d_slope_move(gp, gp, 260.0f, 260.0f, zf + 12.0f, 1.5f, &tx, &ty), "%.0f deg: blocked a walker standing 12 yd above it", deg);
        // 7.12: in a cave under the hill (feet 5 yd under this ground) the slope is the roof: walking in is free, walking or jumping
        tx = 261.0f; ty = 260.0f;
        CHECK(!w3d_slope_move(gp, gp, 260.0f, 260.0f, zf - 5.0f, 1.5f, &tx, &ty), "%.0f deg: blocked a walker 5 yd under it (cave)", deg);
        tx = 261.0f; ty = 260.0f;
        CHECK(!w3d_slope_move(gp, gp, 260.0f, 260.0f, zf - 5.0f, 2.4f, &tx, &ty), "%.0f deg: blocked a jump 5 yd under it (cave)", deg);
        // ... while a walker sunk a little into the slope (0.5 yd) is still held by it
        tx = 261.0f; ty = 260.0f;
        cut = w3d_slope_move(gp, gp, 260.0f, 260.0f, zf - 0.5f, 1.5f, &tx, &ty);
        CHECK(cut == (walkable ? 0 : 1), "%.0f deg: 0.5 yd sunk uphill %s", deg, cut ? "blocked" : "free");
        // 6.95: a jump (feet 1.6 yd above the ground, apex of a jump) does not climb it either: the limit uses the jump's height
        tx = 261.0f; ty = 260.0f;
        cut = w3d_slope_move(gp, gp, 260.0f, 260.0f, zf + 1.6f, 2.4f, &tx, &ty);
        CHECK(cut == (walkable ? 0 : 1), "%.0f deg: a jump uphill %s", deg, cut ? "blocked" : "free");
        // ... while a fall from a ledge 12 yd above is left alone
        tx = 261.0f; ty = 260.0f;
        CHECK(!w3d_slope_move(gp, gp, 260.0f, 260.0f, zf + 12.0f, 2.4f, &tx, &ty), "%.0f deg: blocked a walker 12 yd above (jump step)", deg);
        std::printf("   %2.0f deg: normal z %.3f -> %s\n", deg, hit.nz, walkable ? "walkable" : "too steep");
    }

    std::puts("-- hill clipping: run/jump simulation (2026-12-22)");
    // Grounded run uphill: walkable inclines climb at run and mount speed, even on a 10 fps hitch frame;
    // steep inclines hold the walker at the contour instead of letting it enter the hill.
    for (float deg : {20.0f, 40.0f, 49.0f, 60.0f, 80.0f}) {
        for (float speed : {7.0f, 14.0f}) {
            for (float dt : {1.0f / 30.0f, 0.1f}) {
                std::vector<uint8_t> g = tiltedGround(deg, 70.0f);
                const uint8_t* gp = g.data();
                float x = 252.0f, y = 260.0f, z;
                w3d_ground_height(gp, x, y, &z, nullptr);
                float worstPen = 0;
                for (int f = 0; f < 300 && x < 268.0f; ++f) {
                    float tx = x + speed * dt, ty = y;
                    w3d_slope_move(gp, gp, x, y, z, 1.5f, &tx, &ty);
                    x = tx;
                    float gz;
                    w3d_ground_height(gp, x, y, &gz, nullptr);
                    worstPen = std::max(worstPen, gz - z);
                    if (gz <= z + 2.5f) z = gz;   // walk-height snap, as in main
                }
                const bool walkable = deg < W3D_WALK_MAX_SLOPE_DEG;
                if (walkable) CHECK(x >= 268.0f, "%.0f deg run %.0f yd/s dt %.3f: stuck at x %.2f", deg, speed, dt, x);
                else CHECK(x < 254.0f, "%.0f deg run %.0f yd/s dt %.3f: entered hill to x %.2f", deg, speed, dt, x);
                CHECK(worstPen <= 2.51f, "%.0f deg run: penetration %.2f yd", deg, worstPen);
            }
        }
    }
    // Jump uphill: the airborne check must hold even though the feet leave the source terrain
    // (production used to switch the limit off then), and a walkable slope must be landed on, not entered.
    for (float deg : {40.0f, 49.0f, 60.0f, 80.0f}) {
        std::vector<uint8_t> g = tiltedGround(deg, 70.0f);
        const uint8_t* gp = g.data();
        float x = 255.0f, y = 260.0f, z;
        w3d_ground_height(gp, x, y, &z, nullptr);
        float vz = 7.9555473f, worstPen = 0;
        bool landed = false;
        for (int f = 0; f < 120 && !landed; ++f) {
            const float dt = 1.0f / 30.0f;
            float tx = x + 7.0f * dt, ty = y;
            w3d_slope_move(gp, gp, x, y, z, 2.4f, &tx, &ty);
            x = tx;
            vz = std::max(vz - 19.291105f * dt, -60.148003f);
            const float oldZ = z;
            z += vz * dt;
            float gz;
            w3d_ground_height(gp, x, y, &gz, nullptr);
            worstPen = std::max(worstPen, gz - z);
            if (vz < 0 && oldZ >= gz - 0.03f && z <= gz) { z = gz; landed = true; }
        }
        CHECK(landed, "%.0f deg jump: never landed (x %.2f z %.2f)", deg, x, z);
        CHECK(worstPen <= 0.1f, "%.0f deg jump: penetration %.2f yd", deg, worstPen);
        if (deg >= W3D_WALK_MAX_SLOPE_DEG)
            CHECK(x < 257.0f, "%.0f deg jump: entered hill to x %.2f", deg, x);
        std::printf("   jump %.0f deg: landed x %.2f, worst penetration %.3f yd\n", deg, x, worstPen);
    }
    // A steep band crossed in one long step: the endpoint is flat, so an endpoint-only
    // check passes straight through; sampling the chord must catch the band.
    {
        auto band = [](float x) { return x < 258.0f ? 70.0f : x > 262.0f ? 76.0f : 70.0f + 1.5f * (x - 258.0f); };
        std::vector<uint8_t> g = profileGround(band);
        float tx = 264.0f, ty = 260.0f;
        int cut = w3d_slope_move(g.data(), g.data(), 257.0f, 260.0f, 70.0f, 1.5f, &tx, &ty);
        CHECK(cut && tx < 258.5f, "steep band crossed: cut %d tx %.2f", cut, tx);
        // Diagonal: contour part survives.
        tx = 264.0f; ty = 264.0f;
        w3d_slope_move(g.data(), g.data(), 257.0f, 257.0f, 70.0f, 1.5f, &tx, &ty);
        CHECK(ty > 260.5f && tx < 258.5f, "steep band diagonal: got %.2f %.2f", tx, ty);
    }
    // A terrain ledge: grounded and airborne-below-the-top moves into it are held; above the top is free.
    {
        auto ledge = [](float x) { return x < 260.0f ? 70.0f : 73.0f; };
        std::vector<uint8_t> g = profileGround(ledge);
        float tx = 261.0f, ty = 260.0f;
        int cut = w3d_slope_move(g.data(), g.data(), 259.0f, 260.0f, 70.0f, 1.5f, &tx, &ty);
        CHECK(cut && tx < 260.5f, "grounded ledge entered: cut %d tx %.2f", cut, tx);
        tx = 261.0f; ty = 260.0f;
        cut = w3d_slope_move(g.data(), g.data(), 259.0f, 260.0f, 72.0f, 2.4f, &tx, &ty);
        CHECK(cut && tx < 260.5f, "airborne ledge entered below top: cut %d tx %.2f", cut, tx);
        tx = 261.0f; ty = 260.0f;
        cut = w3d_slope_move(g.data(), g.data(), 259.0f, 260.0f, 73.5f, 2.4f, &tx, &ty);
        CHECK(!cut && tx == 261.0f, "airborne above ledge blocked: cut %d tx %.2f", cut, tx);
        // Downhill off the ledge is free.
        tx = 259.0f; ty = 260.0f;
        CHECK(!w3d_slope_move(g.data(), g.data(), 261.0f, 260.0f, 73.0f, 1.5f, &tx, &ty), "downhill off ledge blocked");
    }
    std::printf("   run/jump matrix, narrow band and ledge held; walkable slopes climb\n");

    std::puts("-- step height on building floors");
    // one COLL tile (origin 0,0,0), two floor squares: A at z = 1.0 (x 10..20), B at z = 2.0 (x 30..40)
    struct Quad { float x0, x1, z; };
    const Quad quads[2] = {{10, 20, 1.0f}, {30, 40, 2.0f}};
    std::vector<W3dCollTri> tris;
    const float S = W3D_COLL_XY_SCALE, ZS = 0.01f;
    auto q = [&](float v) { return (uint16_t)lroundf(v / S); };
    for (const Quad& s : quads) {
        W3dCollTri a{}, b{};
        const float xs[4] = {s.x0, s.x1, s.x1, s.x0}, ys[4] = {0, 0, 10, 10};
        const int ia[3] = {0, 1, 2}, ib[3] = {0, 2, 3};
        for (int i = 0; i < 3; ++i) {
            a.x[i] = q(xs[ia[i]]); a.y[i] = q(ys[ia[i]]); a.z[i] = (int16_t)lroundf(s.z / ZS);
            b.x[i] = q(xs[ib[i]]); b.y[i] = q(ys[ib[i]]); b.z[i] = (int16_t)lroundf(s.z / ZS);
        }
        tris.push_back(a); tris.push_back(b);
    }
    std::vector<uint32_t> cells = {0, (uint32_t)tris.size()}, index;
    for (uint32_t i = 0; i < tris.size(); ++i) index.push_back(i);
    std::vector<uint8_t> coll(sizeof(W3dCollHeader));
    W3dCollHeader ch{};
    ch.gridN = 1; ch.triCount = (uint32_t)tris.size(); ch.indexCount = (uint32_t)index.size();
    ch.zScale = ZS;
    ch.offCells = (uint32_t)coll.size();
    coll.insert(coll.end(), (uint8_t*)cells.data(), (uint8_t*)(cells.data() + cells.size()));
    ch.offIndex = (uint32_t)coll.size();
    coll.insert(coll.end(), (uint8_t*)index.data(), (uint8_t*)(index.data() + index.size()));
    ch.offTris = (uint32_t)coll.size();
    coll.insert(coll.end(), (uint8_t*)tris.data(), (uint8_t*)(tris.data() + tris.size()));
    std::memcpy(coll.data(), &ch, sizeof ch);
    int onFloor = 0;
    float z = w3d_walk_height(coll.data(), 15.0f, 5.0f, 0.0f, 1.5f, 1, 0.0f, &onFloor);
    CHECK(onFloor && fabsf(z - 1.0f) < 0.02f, "1 yd step: z %.3f onFloor %d", z, onFloor);
    z = w3d_walk_height(coll.data(), 35.0f, 5.0f, 0.0f, 1.5f, 1, 0.0f, &onFloor);
    CHECK(!onFloor && fabsf(z - 0.0f) < 0.02f, "2 yd step: z %.3f onFloor %d (must stay on the ground)", z, onFloor);
    z = w3d_walk_height(coll.data(), 35.0f, 5.0f, 0.6f, 1.5f, 1, 0.0f, &onFloor);   // standing 0.6 up (on the first step): 2.0 is 1.4 above
    CHECK(onFloor && fabsf(z - 2.0f) < 0.02f, "second step from 0.6 up: z %.3f onFloor %d", z, onFloor);
    std::printf("   1 yd step: climbed, 2 yd step: not, 1.4 yd from the feet: climbed\n");

    std::puts("-- terrain over an ADT hole (6.21)");
    // the membrane at 1.6 over floor A (z 1.0): standing on the membrane (feet 1.6) the building floor wins, the membrane is ignored
    CHECK(!w3d_hole_terrain_usable(coll.data(), 15.0f, 5.0f, 1.6f, 1.5f, 1.6f), "membrane used over a building floor");
    // a membrane 3 yd above floor B seen from 3 up: still ignored (the character drops onto the floor, like the original)
    CHECK(!w3d_hole_terrain_usable(coll.data(), 35.0f, 5.0f, 5.0f, 1.5f, 5.0f), "membrane used 3 yd above a building floor");
    // no building floor here (x 25: between the squares): the membrane is all there is - kept (collision missing)
    CHECK(w3d_hole_terrain_usable(coll.data(), 25.0f, 5.0f, 1.0f, 1.5f, 1.0f), "membrane dropped with nothing under it");
    CHECK(w3d_hole_terrain_usable(nullptr, 25.0f, 5.0f, 1.0f, 1.5f, 1.0f), "membrane dropped without collision loaded");
    // never above the feet (6.17)
    CHECK(!w3d_hole_terrain_usable(nullptr, 25.0f, 5.0f, 1.0f, 1.5f, 1.2f), "membrane above the feet used");
    std::printf("   membrane over a building floor: ignored; with nothing under it: kept\n");

    std::puts("-- wall / floor boundary");
    CHECK(fabsf(W3D_WALK_MIN_NZ - cosf(W3D_WALK_MAX_SLOPE_DEG * 3.14159265f / 180.0f)) < 1e-4f, "constants disagree");
    std::printf("   walkable up to %.0f degrees (normal z >= %.4f), the same number in the converter (wall flag) and the client\n",
                W3D_WALK_MAX_SLOPE_DEG, W3D_WALK_MIN_NZ);
    std::puts("-- collision wall identity and capacity");
    // 4 KB alignment deliberately produces identical old eight-bit address tags.
    struct alignas(4096) WallBlob { uint8_t bytes[16384]{}; };
    WallBlob first{}, second{}, dense{};
    auto walls = [&](WallBlob& storage, float x, unsigned n) {
        W3dCollHeader h{};
        h.gridN = 1; h.zScale = ZS; h.triCount = h.indexCount = n;
        h.offCells = sizeof h; h.offIndex = h.offCells + 8; h.offTris = h.offIndex + 4 * n;
        memcpy(storage.bytes, &h, sizeof h);
        uint32_t ranges[2] = {0,n};
        memcpy(storage.bytes + h.offCells, ranges, sizeof ranges);
        for (unsigned k=0;k<n;++k) {
            memcpy(storage.bytes + h.offIndex + k*4, &k, 4);
            W3dCollTri t{};
            t.flags = W3D_COLL_WALL;
            for (auto& tx : t.x) tx = q(x);
            t.y[0]=q(3.0f); t.y[1]=q(7.0f); t.y[2]=q(5.0f);
            t.z[0]=t.z[1]=0; t.z[2]=400;
            memcpy(storage.bytes + h.offTris + k*sizeof t, &t, sizeof t);
        }
    };
    walls(first, 9.5f, 1); // behind the start, inside broad-phase margin but not touching
    walls(second, 11.0f, 1);
    const uint8_t* seam[2]={first.bytes,second.bytes};
    float wx=12.0f, wy=5.0f;
    CHECK(w3d_collide_move(seam,2,10.0f,5.0f,0.0f,&wx,&wy,0.35f) && wx<11.0f,
          "distinct wall in second aligned buffer was skipped: x %.3f",wx);
    walls(dense,9.5f,W3D_WALL_MAX_CANDS+1);
    // The only blocking wall comes last. A truncated candidate list is not a safe sweep.
    auto* dh=reinterpret_cast<W3dCollHeader*>(dense.bytes);
    auto* dt=reinterpret_cast<W3dCollTri*>(dense.bytes+dh->offTris);
    for(auto& x : dt[W3D_WALL_MAX_CANDS].x)x=q(11.0f);
    const uint8_t* dc[]={dense.bytes};
    wx=12.0f;wy=5.0f;
    W3dWallMoveTrace trace;
    CHECK(w3d_collide_move(dc,1,10.0f,5.0f,0.0f,&wx,&wy,0.35f,0,&trace) && wx>10.0f && wx<11.0f &&
          trace.expanded && !trace.exhausted && trace.candidates==W3D_WALL_MAX_CANDS+1,
          "dense wall sweep did not resolve the last wall: x %.3f",wx);
    walls(dense,9.5f,W3D_WALL_MAX_CANDS+1);
    wx=12.0f;wy=5.0f;
    CHECK(!w3d_collide_move(dc,1,10.0f,5.0f,0.0f,&wx,&wy,0.35f,0,&trace) && wx==12.0f &&
          trace.expanded && !trace.exhausted,
          "dense nonblocking walls created an invisible barrier");
    walls(dense,9.5f,W3D_WALL_MAX_CANDS);
    wx=12.0f;wy=5.0f;
    CHECK(!w3d_collide_move(dc,1,10.0f,5.0f,0.0f,&wx,&wy,0.35f) && wx==12.0f,
          "exact capacity without overflow should not block a clear path");
    std::puts(g_fail ? "SLOPE TESTS: FAIL" : "SLOPE TESTS: PASS");
    return g_fail ? 1 : 0;
}
