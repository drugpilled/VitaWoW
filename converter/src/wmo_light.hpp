#pragma once
// Which light a surface of a WMO group takes, as the original decides it: per render batch, not per group.
//
// A group's MOBA batches come in three runs, counted in the MOGP header: "trans" (they reach through a doorway: lit by the room at one
// end and by the sky at the other), "int" (lit by the baked MOCV colours alone) and "ext" (lit by the sun). In the client the vertex
// alpha says how much of the outdoor light a vertex takes: 0 for the int run, 255 for the ext run, and for the trans run what
// CMapObj::AttenTransVerts works out from the distance to the portals that lead outside (wowdev.wiki/WMO/Rendering). The converter
// does that once and writes the alpha, the vertex shader blends: light = MOCV * (1 - a) + outdoor * a.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

namespace w3d {
namespace wmolight {

enum Class : uint8_t { Trans = 0, Int = 1, Ext = 2 };
constexpr uint32_t kGroupExterior = 0x8, kGroupExteriorLit = 0x40;
constexpr uint32_t kMatUnlit = 0x1, kMatUnfogged = 0x2, kMatExtLight = 0x8, kMatNightGlow = 0x10;

// The three run lengths of a group file's header (MOGP + 0x28); false: no complete header.
struct BatchRuns { uint16_t trans = 0, interior = 0, exterior = 0; };
inline bool batchRuns(const std::vector<uint8_t>& b, BatchRuns* out) {
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len;
        std::memcpy(&len, &b[p + 4], 4);
        if (!std::memcmp(&b[p], "PGOM", 4)) {
            if (p + 8 + 0x2E > b.size()) return false;
            std::memcpy(&out->trans, &b[p + 8 + 0x28], 2);
            std::memcpy(&out->interior, &b[p + 8 + 0x2A], 2);
            std::memcpy(&out->exterior, &b[p + 8 + 0x2C], 2);
            return true;
        }
        if (len > b.size() - p - 8) return false;
        p += 8 + len;
    }
    return false;
}

// The class of batch i. A group without MOCV has nothing baked: the client draws all of it by the sun. Counts that do not add up to the
// batches there are say nothing; the group's own flags decide then.
inline Class batchClass(const BatchRuns& r, size_t i, size_t batches, uint32_t groupFlags, uint32_t materialFlags, bool hasColors) {
    if (!hasColors) return Ext;
    Class c;
    if ((size_t)r.trans + r.interior + r.exterior == batches)
        c = i < r.trans ? Trans : i < (size_t)r.trans + r.interior ? Int : Ext;
    else c = (groupFlags & (kGroupExterior | kGroupExteriorLit)) ? Ext : Int;
    if (c == Int && (materialFlags & kMatExtLight)) c = Ext;   // the inner faces of windows: the light of the outside
    return c;
}

struct Vec { float x, y, z; };
inline Vec sub(const Vec& a, const Vec& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline float dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct Portal {
    std::vector<Vec> poly;
    Vec n{0, 0, 1};     // unit
    float d = 0;        // n . p + d = 0
    int side = 0;       // +1 / -1: which side of the plane this group lies on; 0: not known (the distance counts without a sign)
    bool outdoors = false;   // the group behind it is EXTERIOR or EXTERIOR_LIT
};

inline bool insidePolygon(const Vec& p, const std::vector<Vec>& poly, const Vec& n) {
    // even-odd test with the normal's major axis dropped
    const float ax = std::fabs(n.x), ay = std::fabs(n.y), az = std::fabs(n.z);
    const int drop = ax >= ay && ax >= az ? 0 : ay >= az ? 1 : 2;
    auto u = [&](const Vec& v) { return drop == 0 ? v.y : v.x; };
    auto w = [&](const Vec& v) { return drop == 2 ? v.y : v.z; };
    bool in = false;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const float ui = u(poly[i]), wi = w(poly[i]), uj = u(poly[j]), wj = w(poly[j]);
        if ((wi > w(p)) != (wj > w(p)) && u(p) < (uj - ui) * (w(p) - wi) / (wj - wi) + ui) in = !in;
    }
    return in;
}
inline float edgeDistance(const Vec& p, const std::vector<Vec>& poly) {
    float best = 1e30f;
    for (size_t i = 0, j = poly.size() - 1; i < poly.size(); j = i++) {
        const Vec e = sub(poly[i], poly[j]), v = sub(p, poly[j]);
        const float ee = dot(e, e), t = ee > 0 ? std::clamp(dot(v, e) / ee, 0.0f, 1.0f) : 0.0f;
        const Vec q{v.x - e.x * t, v.y - e.y * t, v.z - e.z * t};
        best = std::min(best, dot(q, q));
    }
    return std::sqrt(best);
}

// How much of the outdoor light a vertex of the trans run takes (0..1): full in the doorway, none six yards into the room; a portal to
// another room right at the vertex takes it back.
inline float outdoorShare(const Vec& p, const std::vector<Portal>& portals) {
    float acc = 0;
    for (const Portal& q : portals) {
        if (q.poly.size() < 3) continue;
        const float d = dot(q.n, p) + q.d;
        const Vec on{p.x - q.n.x * d, p.y - q.n.y * d, p.z - q.n.z * d};
        const float dist = insidePolygon(on, q.poly, q.n) ? (q.side ? (float)q.side * d : std::fabs(d)) : edgeDistance(p, q.poly);
        if (q.outdoors) {
            const float a = 1.0f - std::max(dist, 0.0f) / 6.0f;
            if (a > 0.001f) acc += a;
        } else if (dist > -1.0f) {
            acc = 0;
            if (dist < 1.0f) break;
        }
    }
    return acc > 0.001f ? std::min(acc, 1.0f) : 0.0f;
}

}  // namespace wmolight
}  // namespace w3d
