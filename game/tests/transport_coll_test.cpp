// transport_coll_test - data revision 31: a ship's decks and walls in the moving frame, end to end on the PC (stubbed libctru).
// converter/tests/gen_transport_data.py's ship (display 3015: a deck at z 5.5 (x -8..8, y -3..3), a hold floor at z 2 under it,
// a cabin roof at z 9 (x -2..2, y -1..1), a rail 1.5 high round the deck and four cabin walls) is converted by w3dconv --transports
// into a CDSP (drawn as a creature model) and an OWMO entry without parts (its collision). The streamer places that collision at the
// transport's pose every frame, and the walker's queries must answer in the ship's own frame, whatever the pose:
//   decks   - the deck under the feet on the main level, the hold under it, the cabin roof as a second level;
//   walls   - a walk into the rail, or into a cabin wall from inside and from outside, stops in front of it;
//   moving  - the same at a second pose (the ship sailed on and turned): floors and walls travel with the ship;
//   owner   - the ship's own floor boards the walker (streamerObjFloorOwner / streamerObjFloorOf);
//   gone    - nothing once the frame forgets the ship.
//   transport_coll_test <pack.w3dp>
#include "../source/world.h"
#include "w3d_format.h"

#include <cmath>
#include <cstdio>

void pcTestIoDelay(int, uint32_t, uint32_t) {}

static int g_fail = 0, g_checks = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

struct Pose { float p[3]; float yaw; };
static void toWorld(const Pose& s, float lx, float ly, float out[2]) {
    const float c = cosf(s.yaw), sn = sinf(s.yaw);
    out[0] = s.p[0] + c * lx - sn * ly;
    out[1] = s.p[1] + sn * lx + c * ly;
}
static void toLocal(const Pose& s, float x, float y, float out[2]) {
    const float c = cosf(s.yaw), sn = sinf(s.yaw);
    out[0] = c * (x - s.p[0]) + sn * (y - s.p[1]);
    out[1] = -sn * (x - s.p[0]) + c * (y - s.p[1]);
}

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: transport_coll_test <pack.w3dp>"); return 2; }
    PackIndex index;
    char err[160];
    if (!index.open(argv[1], err, sizeof err) || !streamerInit(&index, err, sizeof err)) { std::printf("init: %s\n", err); return 2; }
    const uint32_t did = 0x80000000u | 3015u;
    CHECK(streamerHasDisplay(did) && streamerHasObjWmo(did), "the ship: a drawn model and its collision");
    CHECK(!streamerHasObjWmo(0x80000000u | 3016u), "the chest has no collision entry");
    const Pose at1 = {{-3000.0f, 2500.0f, 50.0f}, 0.6f};
    const Pose at2 = {{-2900.0f, 2560.0f, 55.0f}, -2.1f};   // later: sailed on, turned, rising on a swell
    const ObjWmo* w = streamerObjWmo(did, at1.p, 1000);
    CHECK(w && w->parts.empty() && !w->collBlob.empty(), "collision without parts (%zu parts, %zu bytes)", w ? w->parts.size() : 0,
          w ? w->collBlob.size() : 0);
    if (!w) { std::printf("TRANSPORT COLLISION: FAIL\n"); return 1; }
    const uint64_t ship = 0xF120000000000ABCull;
    uint32_t now = 2000;
    for (const Pose* s : {&at1, &at2}) {
        const int pose = s == &at1 ? 1 : 2;
        streamerObjWmoTick(now += 100);
        streamerObjWmoPlace(w, s->p, s->yaw, 1.0f, ship);
        const float Z = s->p[2];
        float a[2], z = 0;
        bool onFloor = false;
        // --- decks: the main deck, the hold, the cabin roof
        toWorld(*s, 5.0f, 0.0f, a);
        CHECK(streamerFloorHeight(a[0], a[1], Z + 5.8f, &z, &onFloor) && std::fabs(z - (Z + 5.5f)) < 0.03f && onFloor,
              "pose %d: on deck the floor is %.3f (want %.3f)", pose, z - Z, 5.5f);
        toWorld(*s, -5.0f, 1.0f, a);
        CHECK(streamerFloorHeight(a[0], a[1], Z + 2.3f, &z, &onFloor) && std::fabs(z - (Z + 2.0f)) < 0.03f,
              "pose %d: below deck the hold floor %.3f (want 2)", pose, z - Z);
        toWorld(*s, 0.0f, 0.0f, a);
        CHECK(streamerFloorHeight(a[0], a[1], Z + 9.3f, &z, &onFloor) && std::fabs(z - (Z + 9.0f)) < 0.03f,
              "pose %d: on the cabin roof the floor is %.3f (want 9)", pose, z - Z);
        CHECK(streamerFloorHeight(a[0], a[1], Z + 5.8f, &z, &onFloor) && std::fabs(z - (Z + 5.5f)) < 0.03f,
              "pose %d: inside the cabin the deck, not the roof, is under the feet (%.3f)", pose, z - Z);
        toWorld(*s, 14.0f, 0.0f, a);
        CHECK(!streamerFloorHeight(a[0], a[1], Z + 5.8f, &z) || std::fabs(z - (Z + 5.5f)) > 0.5f, "pose %d: no deck past the bow", pose);
        // --- walls: the rail and the cabin wall, from both sides
        float f[2], t[2];
        toWorld(*s, 5.0f, 0.0f, f);
        toWorld(*s, 11.0f, 0.0f, t);
        float tx = t[0], ty = t[1], l[2];
        bool hit = streamerCollideMove(f[0], f[1], Z + 5.5f, &tx, &ty);
        toLocal(*s, tx, ty, l);
        CHECK(hit && l[0] > 6.5f && l[0] < 8.0f && std::fabs(l[1]) < 0.4f, "pose %d: the rail stops a walk to the bow at local (%.2f, %.2f)", pose, l[0], l[1]);
        toWorld(*s, 0.0f, 0.0f, f);
        toWorld(*s, 0.0f, -3.0f, t);
        tx = t[0]; ty = t[1];
        hit = streamerCollideMove(f[0], f[1], Z + 5.5f, &tx, &ty);
        toLocal(*s, tx, ty, l);
        CHECK(hit && l[1] > -1.0f && l[1] < -0.3f, "pose %d: a cabin wall stops a walk out of the cabin at local y %.2f", pose, l[1]);
        toWorld(*s, 0.0f, -2.5f, f);
        toWorld(*s, 0.0f, 0.0f, t);
        tx = t[0]; ty = t[1];
        hit = streamerCollideMove(f[0], f[1], Z + 5.5f, &tx, &ty);
        toLocal(*s, tx, ty, l);
        CHECK(hit && l[1] < -1.0f && l[1] > -1.8f, "pose %d: the same wall stops a walk into the cabin at local y %.2f", pose, l[1]);
        toWorld(*s, -5.0f, 0.0f, f);
        toWorld(*s, -4.0f, 1.5f, t);
        tx = t[0]; ty = t[1];
        hit = streamerCollideMove(f[0], f[1], Z + 5.5f, &tx, &ty);
        CHECK(!hit && std::fabs(tx - t[0]) < 1e-3f && std::fabs(ty - t[1]) < 1e-3f, "pose %d: an open stretch of deck does not stop a walk", pose);
        // --- ceiling over the feet in the cabin
        toWorld(*s, 0.0f, 0.0f, a);
        float ceil = 0;
        CHECK(streamerCeilingAbove(a[0], a[1], Z + 5.6f, &ceil) && std::fabs(ceil - (Z + 9.0f)) < 0.03f, "pose %d: the cabin roof is the ceiling (%.3f)", pose, ceil - Z);
        // --- whose floor
        toWorld(*s, 5.0f, 0.0f, a);
        CHECK(streamerObjFloorOwner(a[0], a[1], Z + 5.5f) == ship, "pose %d: standing on the deck, the ship owns the floor", pose);
        CHECK(streamerObjFloorOf(ship, a[0], a[1], Z + 8.0f, 12.0f, &z) && std::fabs(z - (Z + 5.5f)) < 0.03f, "pose %d: in a jump the deck below", pose);
        CHECK(!streamerObjFloorOf(ship + 1, a[0], a[1], Z + 5.5f, 12.0f, &z), "pose %d: another object's floor is not the ship's", pose);
    }
    // the ship's old pose is gone with the frame: nothing at the old place
    {
        float a[2], z = 0;
        toWorld(at1, 5.0f, 0.0f, a);
        CHECK(!streamerFloorHeight(a[0], a[1], at1.p[2] + 5.8f, &z), "the old pose's deck is not left behind");
    }
    streamerObjWmoTick(now + 100);
    {
        float a[2], z = 0;
        toWorld(at2, 5.0f, 0.0f, a);
        CHECK(!streamerFloorHeight(a[0], a[1], at2.p[2] + 5.8f, &z), "forgotten with the frame");
    }
    streamerShutdown();
    std::printf("TRANSPORT COLLISION: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
