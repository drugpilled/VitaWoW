// wmo_portals.hpp — 6.42: which interior groups of a WMO are seen. Pure maths (no 3DS headers), shared with the PC test.
//
// The rules are WoWee's (wmo_renderer.cpp getVisibleGroupsViaPortals, tuned on Stormwind, Ironforge and Orgrimmar), because a wrong
// answer here does not draw a little too much, it makes a city vanish:
//  * culling only when the camera is surely indoors: the smallest group box holding it is an interior-only group with portals, and
//    no outdoor group's box holds it too (doorways, awnings, streets beside a building whose room box spills out);
//  * then, in that building only (its portal-connected groups), interior groups are drawn when the walk reaches them - seeded from the
//    camera's group, the character's group and every outdoor group of the building - through portals inside the view;
//  * otherwise nothing is culled (the caller keeps its old rule).
#pragma once
#include <math.h>
#include <stdint.h>

#include <vector>

#include "w3d_format.h"

namespace wmoportal {

constexpr uint32_t kNone = 0xFFFFFFFFu;

// One placed building group (a WMO group instance) of a tile.
struct Node {
    uint32_t modelId = 0;
    const W3dPortal* portals = nullptr;   // the group's portals (null / 0: none)
    uint32_t nPortals = 0;
    bool hasTable = false;                // the model carries a portal table (a pack from 6.42 on)
    bool interior = false;                // interior-only group
    float pos[3] = {0, 0, 0};             // the group's centre in the world
    float rot[3] = {0, 0, 0};             // the placement's turn (T * Rz * Ry * Rx)
    float bmin[3] = {0, 0, 0}, bmax[3] = {0, 0, 0};   // model-space bounds around the centre
    float radius = 0;
    uint32_t inst = 0;                    // index of the instance in its tile
    uint32_t comp = kNone;                // the building: groups joined by portals share it (buildGraph)
    bool outdoorLinked = false;           // 6.57c: its building (comp) holds an outdoor group: reachable from outside through openings;
                                          // false for inside-only scenery (Stormwind's stand-in cathedral: portals among its own groups only)
    uint32_t stamp = 0;                   // == the frame it was reached in
    float rect[4] = {0, 0, 0, 0};         // the part of the view it was reached through (x0, y0, x1, y1), valid with 'stamp'
    uint32_t ostamp = 0;                  // 6.56: == the frame the walk from outside reached it in (reachOutside)
    std::vector<uint32_t> next;           // the node behind each portal (kNone: not found), buildGraph
};

// A doodad standing in a building: the groups whose boxes its own box touches (indices into the nodes, the building's groups only).
// It is hidden when the camera is inside that building and the walk reached none of them - as the game, which draws a room's
// doodads with the room. Conservative: a doodad touching no group, or an outdoor one, is never hidden.
struct Placed { float pos[3], rot[3], scale; const float* bmin; const float* bmax; };   // (its model's bounds, unscaled)
bool touches(const Node& n, const Placed& d, float margin);
bool hidden(const std::vector<Node>& nodes, const uint32_t* touched, uint32_t count, uint32_t comp, uint32_t frame);

// v turned by the placement's rotation (Rz * Ry * Rx) / by the inverse.
void rotate(const float rot[3], const float v[3], float out[3]);
inline void unrotate(const float r[3], const float v[3], float o[3]) {
    const float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    const float x1 = cz * v[0] + sz * v[1], y1 = -sz * v[0] + cz * v[1];   // Rz^-1
    const float x2 = cy * x1 - sy * v[2], z2 = sy * x1 + cy * v[2];        // Ry^-1
    o[0] = x2;
    o[1] = cx * y1 + sx * z2;                                               // Rx^-1
    o[2] = -sx * y1 + cx * z2;
}

// Is the point inside the group's box (a margin around it)?
bool inside(const Node& n, const float p[3], float margin);

// Links every portal to the node behind it (the one with that model nearest to where the portal puts it: a tile can hold several
// copies of a WMO) and numbers the buildings (connected groups). Once, when the tile's groups are in.
void buildGraph(std::vector<Node>& nodes);

// The camera's axes and the half view's tangents: the walk narrows the view at every door (through the door of a room one sees only
// what lies behind that door), as the game does. right / up need not be the renderer's exact ones, only square to fwd and each other.
struct Sight { float fwd[3], right[3], up[3], tanX, tanY; };
// The part of the view a sphere may cover (never too small): false when it is outside. A sphere around or beside the eye covers all.
bool sphereRect(const Sight& v, const float cam[3], const float centre[3], float radius, float rect[4]);

typedef bool (*SphereFn)(void* ctx, const float centre[3], float radius);   // is the sphere in view?

// The walk of one frame. Returns the building being culled (Node::comp), or kNone: nothing is culled this frame. When a building is
// culled, its nodes reached have stamp == frame; an interior node of that building with another stamp is hidden.
// viewer: the character's position (null: none).
// view: narrow the view at every door (null: every door in view leads on, whatever door it is seen through).
uint32_t reach(std::vector<Node>& nodes, const float cam[3], const float* viewer, SphereFn inView, void* ctx, uint32_t frame,
               const Sight* view = nullptr);

// 6.56: from outside (as the game): an interior group seen through an opening of its building is drawn at any distance. From every
// outdoor group of a building in view and within maxDist + its radius, through each portal that is in view, within maxDist, and
// faces the camera (the camera on this group's side of its plane; no test for a W3D_PORTAL_NOFACE one), on through the groups
// reached (up to 4 portals deep). The buildings of 'skipComp' (the one reach() culls: the camera is inside it) are left to reach().
// Reached nodes get ostamp == frame. Returns how many interior nodes were reached.
uint32_t reachOutside(std::vector<Node>& nodes, const float cam[3], uint32_t skipComp, float maxDist, SphereFn inView, void* ctx,
                      uint32_t frame);

}  // namespace wmoportal
