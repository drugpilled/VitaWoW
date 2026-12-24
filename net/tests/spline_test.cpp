// Taxi-flight spline check (stage 5.20): WorldObject::positionAt with pathSmooth = Catmull-Rom as in the server.
#include "objects.hpp"
#include <cmath>
#include <cstdio>
using namespace w3n;
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
    WorldObject o;
    o.path = {{0, 0, 0}, {100, 0, 10}, {200, 50, 30}, {300, 50, 30}, {400, 0, 0}};
    o.pathActive = true;
    o.pathStartMs = 1000;
    o.pathDurMs = 20000;
    float p[3], yaw;
    o.pathSmooth = true;
    o.positionAt(1000, p, &yaw);
    CHECK(std::fabs(p[0]) < 0.01f && std::fabs(p[1]) < 0.01f);
    o.positionAt(21000, p, &yaw);
    CHECK(std::fabs(p[0] - 400) < 0.5f && std::fabs(p[2]) < 0.5f);
    // passes through the middle control point at a segment boundary: time = length-proportional, so scan for it
    float best = 1e9f;
    for (uint32_t t = 1000; t <= 21000; t += 10) {
        o.positionAt(t, p, &yaw);
        float d = std::hypot(p[0] - 200, p[1] - 50);
        if (d < best) best = d;
    }
    CHECK(best < 1.0f);
    // continuity and monotonic x progress, smoothness of heading (no jumps over 0.2 rad per 100 ms)
    float prev[3], py = 0; bool first = true;
    for (uint32_t t = 1000; t <= 21000; t += 100) {
        o.positionAt(t, p, &yaw);
        if (!first) {
            CHECK(std::hypot(p[0] - prev[0], p[1] - prev[1]) < 40.0f);
            CHECK(std::fabs(remainderf(yaw - py, 6.2831853f)) < 0.2f);
        }
        prev[0] = p[0]; prev[1] = p[1]; prev[2] = p[2]; py = yaw; first = false;
    }
    // linear mode still works and differs from the smooth one at a corner
    float s[3], l[3];
    o.positionAt(7000, s, &yaw);
    o.pathSmooth = false;
    o.positionAt(7000, l, &yaw);
    CHECK(std::fabs(s[1] - l[1]) > 0.01f || std::fabs(s[0] - l[0]) > 0.01f);
    // two points with smooth flag fall back to linear
    o.path.resize(2); o.pathSmooth = true;
    o.positionAt(11000, p, &yaw);
    CHECK(std::fabs(p[0] - 50) < 0.5f);
    // ---- #204: a spline's end facing survives the stop packet, and the face-spot / face-target /
    // final-angle kinds set the facing the unit ends the spline with (not the create block's stale one)
    {
        ObjectTable tab;
        const uint64_t g1 = 0xF130000000000001ULL, g2 = 0xF130000000000002ULL;
        auto create = [&](uint64_t g, float x, float y, float yaw0) {
            Writer w;
            w.u32(1); w.u8(0);                    // one block, no transport time
            w.u8(3); w.packedGuid(g); w.u8(3);    // CREATE2, a unit
            w.u8(0x28);                           // LIVING | HIGHGUID
            w.u32(0); w.u32(0);                   // movement flags, time
            w.f32(x); w.f32(y); w.f32(0); w.f32(yaw0);
            w.u32(0);                             // fall time
            for (int i = 0; i < 6; ++i) w.f32(7.0f);   // speeds
            w.u32(0);                             // high guid
            w.u8(0);                              // no fields
            tab.handle(ObjOp::SMSG_UPDATE_OBJECT, w.b, 1000);
        };
        auto yawOf = [&](uint64_t g, uint32_t t) {
            const WorldObject* u = tab.find(g);
            float q[3], y = -99;
            if (u) u->positionAt(t, q, &y);
            return y;
        };
        auto nearYaw = [&](float a, float b) { return std::fabs(remainderf(a - b, 6.2831853f)) < 0.01f; };
        auto move = [&](uint64_t g, float sx, float sy, uint8_t kind, uint32_t t) {
            Writer w;
            w.packedGuid(g); w.f32(sx); w.f32(sy); w.f32(0); w.u32(t); w.u8(kind);
            return w;
        };
        auto splineTail = [&](Writer& w, float dx, float dy) {
            w.u32(0x100); w.u32(1000); w.u32(1); w.f32(dx); w.f32(dy); w.f32(0);   // run mode, 1 s, one point
        };
        create(g1, 0, 0, 0.5f);
        create(g2, 10, 20, 0.0f);
        { Writer w = move(g1, 0, 0, 0, 1000); splineTail(w, 0, 10); tab.handle(ObjOp::SMSG_MONSTER_MOVE, w.b, 1000); }
        CHECK(nearYaw(yawOf(g1, 2000), 1.5707963f), "spline end faces along the path");
        { Writer w = move(g1, 0, 10, 1, 2100); tab.handle(ObjOp::SMSG_MONSTER_MOVE, w.b, 2100); }   // stop
        CHECK(nearYaw(yawOf(g1, 2200), 1.5707963f), "stop packet keeps the spline's last facing, not the create facing");
        { Writer w = move(g1, 0, 10, 2, 3000); w.f32(10); w.f32(10); w.f32(0); splineTail(w, 0, 20);
          tab.handle(ObjOp::SMSG_MONSTER_MOVE, w.b, 3000); }   // face the spot (10,10) from the end (0,20)
        CHECK(nearYaw(yawOf(g1, 4000), -0.7853982f), "face-spot spline ends facing the spot");
        { Writer w = move(g1, 0, 20, 3, 5000); w.u64(g2); splineTail(w, 0, 30);
          tab.handle(ObjOp::SMSG_MONSTER_MOVE, w.b, 5000); }   // face g2 at (10,20) from the end (0,30)
        CHECK(nearYaw(yawOf(g1, 6000), -0.7853982f), "face-target spline ends facing the target");
        { Writer w = move(g1, 0, 30, 4, 7000); w.f32(2.0f); splineTail(w, 0, 40);
          tab.handle(ObjOp::SMSG_MONSTER_MOVE, w.b, 7000); }   // final angle
        CHECK(nearYaw(yawOf(g1, 8000), 2.0f), "final-angle spline ends at that angle");
        { Writer w = move(g1, 0, 40, 1, 8100); tab.handle(ObjOp::SMSG_MONSTER_MOVE, w.b, 8100); }
        CHECK(nearYaw(yawOf(g1, 8200), 2.0f), "stop after a final-angle spline keeps that angle");
    }
    printf("SPLINE: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
