// w3d_transport_coll.h - the collision a ship, zeppelin or tram model gives its passengers (data revision 31).
// Until then a transport carried only one flat rectangle (its "deck", transports.txt): no second level, no rail, no cabin
// wall. Now the model's own collision mesh travels with it as an OWMO entry (no parts, collision only), which the client
// places at the transport's pose every frame (floors, walls and ceilings in the moving frame).
// Pure maths, shared by the converter and its test.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "w3d_collision.h"
#include "w3d_format.h"

enum W3dTransportCollResult {
    W3D_TCOLL_OK = 0,
    W3D_TCOLL_NONE,      // no collision mesh
    W3D_TCOLL_COARSE,    // a bounding box (12 triangles or fewer): the deck rectangle is the better floor, and a box would wall the ship in
    W3D_TCOLL_TOOBIG,    // past what the client accepts (extent, triangle count, coordinates)
    W3D_TCOLL_EMPTY,     // nothing left after the filter
};

// verts: xyz triples; idx: triangle vertex indices. Appends 9 floats per kept triangle to 'out' (cleared first).
// wallsOnly: keep only the faces the walker treats as walls (a tram whose floor the deck correction already places).
template <class V>
inline W3dTransportCollResult w3d_transport_collision(const std::vector<V>& verts, const std::vector<uint16_t>& idx, bool wallsOnly,
                                                      std::vector<float>& out) {
    out.clear();
    if (verts.empty() || idx.size() < 3) return W3D_TCOLL_NONE;
    if (idx.size() / 3 <= 12) return W3D_TCOLL_COARSE;
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (size_t k = 0; k + 2 < idx.size(); k += 3) {
        if (idx[k] >= verts.size() || idx[k + 1] >= verts.size() || idx[k + 2] >= verts.size()) continue;
        const V& a = verts[idx[k]]; const V& b = verts[idx[k + 1]]; const V& c = verts[idx[k + 2]];
        const float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
        const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        const float len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (!(len > 1e-6f)) continue;
        if (wallsOnly && std::fabs(nz) / len >= W3D_WALK_MIN_NZ) continue;
        const V* t[3] = {&a, &b, &c};
        for (const V* p : t) {
            const float q[3] = {p->x, p->y, p->z};
            for (int i = 0; i < 3; ++i) {
                if (!std::isfinite(q[i]) || std::fabs(q[i]) > 4096.0f) return W3D_TCOLL_TOOBIG;
                mn[i] = std::fmin(mn[i], q[i]); mx[i] = std::fmax(mx[i], q[i]);
                out.push_back(q[i]);
            }
        }
    }
    if (out.empty()) return W3D_TCOLL_EMPTY;
    if (out.size() / 9 > W3D_OBJWMO_MAX_COLL || mx[0] - mn[0] > W3D_OBJWMO_MAX_EXTENT || mx[1] - mn[1] > W3D_OBJWMO_MAX_EXTENT) {
        out.clear();
        return W3D_TCOLL_TOOBIG;
    }
    return W3D_TCOLL_OK;
}
