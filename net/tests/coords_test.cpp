// coords_test — non-finite/absurd coordinates are refused at movement ingest
// (create/movement blocks, relayed moves, monster moves) without poisoning the
// last good pose, and a refused block does not lose the rest of the packet.
#include "objects.hpp"
#include <cmath>
#include <cstdio>
#include <limits>
using namespace w3n;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
static const float kNaN = std::numeric_limits<float>::quiet_NaN();
static const float kInf = std::numeric_limits<float>::infinity();

// One living movement block body (UPDATEFLAG_LIVING, no transport/spline).
static void living(Writer& w, float x, float y, float z, float o, float run = 7.0f) {
    w.u8(0x20);
    w.u32(0); w.u32(1000);
    w.f32(x); w.f32(y); w.f32(z); w.f32(o);
    w.u32(0);   // fallTime
    w.f32(2.5f); w.f32(run); w.f32(4.5f); w.f32(4.72f); w.f32(2.5f); w.f32(3.14f);
}
static Writer createLiving(uint64_t guid, float x, float y, float z, float o) {
    Writer w;
    w.u32(1); w.u8(0);
    w.u8(2); w.packedGuid(guid); w.u8(3);   // CREATE, unit
    living(w, x, y, z, o);
    w.u8(0);   // no fields
    return w;
}

int main() {
    CHECK(validPose(100, -200, 50, 1.5f));
    CHECK(!validPose(kNaN, 0, 0, 0));
    CHECK(!validPose(0, kInf, 0, 0));
    CHECK(!validPose(100000, 0, 0, 0));
    CHECK(!validPose(0, 0, 0, kNaN));
    CHECK(validDeckOffset(-5, 0.5f, -17.9f, 0.25f));
    CHECK(!validDeckOffset(kNaN, 0, 0, 0));

    ObjectTable objects;
    Writer good = createLiving(77, 100, 200, 10, 1.0f);
    CHECK(objects.parseUpdate(good.b.data(), good.b.size(), 1000));
    const WorldObject* o = objects.find(77);
    CHECK(o && o->hasPos && o->mv.x == 100 && o->mv.y == 200);

    // A NaN movement block for 77, then a valid create for 78 in the same packet:
    // 77 keeps its last good pose and 78 still arrives.
    Writer pkt;
    pkt.u32(2); pkt.u8(0);
    pkt.u8(1); pkt.u64(77);   // MOVEMENT (full GUID)
    living(pkt, kNaN, kNaN, kNaN, kNaN);
    pkt.u8(2); pkt.packedGuid(78); pkt.u8(3);
    living(pkt, 300, 400, 20, 2.0f);
    pkt.u8(0);
    CHECK(objects.parseUpdate(pkt.b.data(), pkt.b.size(), 2000));
    o = objects.find(77);
    CHECK(o && o->hasPos && o->mv.x == 100 && o->mv.y == 200 && o->mv.o == 1.0f);
    const WorldObject* o2 = objects.find(78);
    CHECK(o2 && o2->hasPos && o2->mv.x == 300);

    // Absurd speed and absurd coordinate blocks are refused the same way.
    Writer badSpeed;
    badSpeed.u32(1); badSpeed.u8(0);
    badSpeed.u8(1); badSpeed.u64(77);
    living(badSpeed, 110, 200, 10, 1.0f, kInf);
    CHECK(objects.parseUpdate(badSpeed.b.data(), badSpeed.b.size(), 3000));
    o = objects.find(77);
    CHECK(o && o->mv.x == 100 && o->speeds.run == 7.0f);
    Writer absurd;
    absurd.u32(1); absurd.u8(0);
    absurd.u8(1); absurd.u64(77);
    living(absurd, 100000, 200, 10, 1.0f);
    CHECK(objects.parseUpdate(absurd.b.data(), absurd.b.size(), 3000));
    o = objects.find(77);
    CHECK(o && o->mv.x == 100);

    // HAS_POSITION with NaN: the object exists but has no position.
    Writer hp;
    hp.u32(1); hp.u8(0);
    hp.u8(2); hp.packedGuid(79); hp.u8(5);   // CREATE, game object
    hp.u8(0x40); hp.f32(kNaN); hp.f32(0); hp.f32(0); hp.f32(0);
    hp.u8(0);
    CHECK(objects.parseUpdate(hp.b.data(), hp.b.size(), 3000));
    const WorldObject* go = objects.find(79);
    CHECK(go && !go->hasPos);

    // Relayed player movement: NaN refused, valid accepted.
    Writer relayBad;
    relayBad.packedGuid(77);
    relayBad.u32(0); relayBad.u32(4000);
    relayBad.f32(kNaN); relayBad.f32(0); relayBad.f32(0); relayBad.f32(0);
    relayBad.u32(0);
    CHECK(objects.handle(MoveOp::Heartbeat, relayBad.b, 4000));
    o = objects.find(77);
    CHECK(o && o->mv.x == 100);
    Writer relayGood;
    relayGood.packedGuid(77);
    relayGood.u32(0); relayGood.u32(5000);
    relayGood.f32(120); relayGood.f32(210); relayGood.f32(10); relayGood.f32(1.2f);
    relayGood.u32(0);
    CHECK(objects.handle(MoveOp::Heartbeat, relayGood.b, 5000));
    o = objects.find(77);
    CHECK(o && o->mv.x == 120 && o->mv.y == 210);

    // Monster move with a NaN destination: pose and path stand.
    Writer mmBad;
    mmBad.packedGuid(77);
    mmBad.f32(130); mmBad.f32(220); mmBad.f32(10);
    mmBad.u32(9); mmBad.u8(0); mmBad.u32(0); mmBad.u32(1000); mmBad.u32(1);
    mmBad.f32(kNaN); mmBad.f32(0); mmBad.f32(0);
    CHECK(objects.handle(0x0DD, mmBad.b, 6000));   // SMSG_MONSTER_MOVE
    o = objects.find(77);
    CHECK(o && o->mv.x == 120 && !o->pathActive);
    Writer mmGood;
    mmGood.packedGuid(77);
    mmGood.f32(130); mmGood.f32(220); mmGood.f32(10);
    mmGood.u32(9); mmGood.u8(0); mmGood.u32(0); mmGood.u32(1000); mmGood.u32(1);
    mmGood.f32(140); mmGood.f32(230); mmGood.f32(10);
    CHECK(objects.handle(0x0DD, mmGood.b, 6000));
    o = objects.find(77);
    CHECK(o && o->mv.x == 130 && o->pathActive && o->path.size() == 2);

    printf("COORDS: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
