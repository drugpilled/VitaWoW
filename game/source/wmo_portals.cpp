#include "wmo_portals.hpp"

#include <math.h>

#include <algorithm>

namespace wmoportal {

void rotate(const float r[3], const float v[3], float o[3]) {
    const float cx = cosf(r[0]), sx = sinf(r[0]), cy = cosf(r[1]), sy = sinf(r[1]), cz = cosf(r[2]), sz = sinf(r[2]);
    const float y1 = cx * v[1] - sx * v[2], z1 = sx * v[1] + cx * v[2];   // Rx
    const float x2 = cy * v[0] + sy * z1, z2 = -sy * v[0] + cy * z1;       // Ry
    o[0] = cz * x2 - sz * y1;                                               // Rz
    o[1] = sz * x2 + cz * y1;
    o[2] = z2;
}

bool inside(const Node& n, const float p[3], float margin) {
    float d[3] = {p[0] - n.pos[0], p[1] - n.pos[1], p[2] - n.pos[2]}, l[3];
    unrotate(n.rot, d, l);
    for (int k = 0; k < 3; ++k)
        if (l[k] < n.bmin[k] - margin || l[k] > n.bmax[k] + margin) return false;
    return true;
}

bool touches(const Node& n, const Placed& d, float margin) {
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (int c = 0; c < 8; ++c) {   // the doodad's box in the group's space: the bounds of its corners
        float v[3], w[3], l[3];
        for (int k = 0; k < 3; ++k) v[k] = ((c >> k) & 1 ? d.bmax[k] : d.bmin[k]) * d.scale;
        rotate(d.rot, v, w);
        for (int k = 0; k < 3; ++k) w[k] += d.pos[k] - n.pos[k];
        unrotate(n.rot, w, l);
        for (int k = 0; k < 3; ++k) { lo[k] = std::min(lo[k], l[k]); hi[k] = std::max(hi[k], l[k]); }
    }
    for (int k = 0; k < 3; ++k)
        if (hi[k] < n.bmin[k] - margin || lo[k] > n.bmax[k] + margin) return false;
    return true;
}

bool hidden(const std::vector<Node>& nodes, const uint32_t* touched, uint32_t count, uint32_t comp, uint32_t frame) {
    if (!count || comp == kNone) return false;
    for (uint32_t k = 0; k < count; ++k) {
        const Node& n = nodes[touched[k]];
        if (n.comp != comp || !n.interior || n.stamp == frame) return false;
    }
    return true;
}

static float volume(const Node& n) {
    return (n.bmax[0] - n.bmin[0]) * (n.bmax[1] - n.bmin[1]) * (n.bmax[2] - n.bmin[2]);
}

void buildGraph(std::vector<Node>& nodes) {
    std::vector<uint32_t> byModel(nodes.size());
    for (uint32_t i = 0; i < byModel.size(); ++i) byModel[i] = i;
    std::sort(byModel.begin(), byModel.end(), [&](uint32_t a, uint32_t b) {
        return nodes[a].modelId != nodes[b].modelId ? nodes[a].modelId < nodes[b].modelId : a < b;
    });
    std::vector<uint32_t> parent(nodes.size());
    for (uint32_t i = 0; i < parent.size(); ++i) parent[i] = i;
    auto root = [&](uint32_t x) { while (parent[x] != x) x = parent[x] = parent[parent[x]]; return x; };
    for (uint32_t i = 0; i < nodes.size(); ++i) {
        Node& n = nodes[i];
        n.next.assign(n.nPortals, kNone);
        for (uint32_t k = 0; k < n.nPortals; ++k) {
            const W3dPortal& p = n.portals[k];
            float del[3], want[3];
            rotate(n.rot, p.delta, del);
            want[0] = n.pos[0] + del[0]; want[1] = n.pos[1] + del[1]; want[2] = n.pos[2] + del[2];
            auto lo = std::lower_bound(byModel.begin(), byModel.end(), p.toModel,
                                       [&](uint32_t a, uint32_t m) { return nodes[a].modelId < m; });
            float bestD = 4.0f;   // (yards, squared: within 2)
            for (auto it = lo; it != byModel.end() && nodes[*it].modelId == p.toModel; ++it) {
                const Node& o = nodes[*it];
                const float ex = o.pos[0] - want[0], ey = o.pos[1] - want[1], ez = o.pos[2] - want[2];
                const float e2 = ex * ex + ey * ey + ez * ez;
                if (e2 < bestD) { bestD = e2; n.next[k] = *it; }
            }
            if (n.next[k] != kNone) parent[root(i)] = root(n.next[k]);
        }
    }
    for (uint32_t i = 0; i < nodes.size(); ++i) nodes[i].comp = root(i);
    std::vector<uint8_t> outdoor(nodes.size(), 0);   // 6.57c
    for (const Node& n : nodes) if (!n.interior && n.hasTable) outdoor[n.comp] = 1;
    for (Node& n : nodes) n.outdoorLinked = outdoor[n.comp] != 0;
}

// The smallest box holding p (among the groups with a portal table), or kNone.
static uint32_t containing(const std::vector<Node>& nodes, const float p[3]) {
    uint32_t best = kNone;
    float bestV = 0;
    for (uint32_t i = 0; i < nodes.size(); ++i) {
        const Node& n = nodes[i];
        if (!n.hasTable || !inside(n, p, 0.0f)) continue;
        const float v = volume(n);
        if (best == kNone || v < bestV) { best = i; bestV = v; }
    }
    return best;
}

// One axis of sphereRect: the tangents of the cone around a circle at (side, ahead), radius r, ahead > r.
static void tangents(float side, float ahead, float r, float& lo, float& hi) {
    const float den = ahead * ahead - r * r, root = r * sqrtf(side * side + den);
    lo = (side * ahead - root) / den;
    hi = (side * ahead + root) / den;
}

bool sphereRect(const Sight& v, const float cam[3], const float c[3], float r, float rect[4]) {
    const float d[3] = {c[0] - cam[0], c[1] - cam[1], c[2] - cam[2]};
    const float z = d[0] * v.fwd[0] + d[1] * v.fwd[1] + d[2] * v.fwd[2];
    if (z < -r) return false;   // behind
    rect[0] = -v.tanX; rect[1] = -v.tanY; rect[2] = v.tanX; rect[3] = v.tanY;
    if (z <= r * 1.01f) return true;   // around or beside the eye: anything may be seen through it
    const float x = d[0] * v.right[0] + d[1] * v.right[1] + d[2] * v.right[2], y = d[0] * v.up[0] + d[1] * v.up[1] + d[2] * v.up[2];
    float lo, hi;
    tangents(x, z, r, lo, hi);
    rect[0] = std::max(rect[0], lo); rect[2] = std::min(rect[2], hi);
    tangents(y, z, r, lo, hi);
    rect[1] = std::max(rect[1], lo); rect[3] = std::min(rect[3], hi);
    return rect[0] < rect[2] && rect[1] < rect[3];
}

uint32_t reach(std::vector<Node>& nodes, const float cam[3], const float* viewer, SphereFn inView, void* ctx, uint32_t frame,
               const Sight* view) {
    // 1. surely indoors? (WoWee: else no portal culling at all)
    const uint32_t c = containing(nodes, cam);
    if (c == kNone) return kNone;                                  // outside every group
    const Node& cn = nodes[c];
    if (!cn.interior || !cn.nPortals) return kNone;                // an outdoor group / a dead end
    const uint32_t comp = cn.comp;
    for (const Node& n : nodes)                                    // a doorway: an outdoor group's box holds the camera too
        if (n.comp == comp && n.hasTable && !n.interior && inside(n, cam, 0.0f)) return kNone;
    // 2. the walk: seeds are the camera's group, the character's and every outdoor group of the building
    static std::vector<uint32_t> queue;
    queue.clear();
    const float all[4] = {-1e30f, -1e30f, 1e30f, 1e30f};
    // A group reached again through another door is walked again when that shows more of it (its rect grows to hold both).
    auto mark = [&](uint32_t i, const float rect[4]) {
        if (i == kNone || nodes[i].comp != comp) return;
        Node& n = nodes[i];
        if (n.stamp == frame) {
            if (rect[0] >= n.rect[0] && rect[1] >= n.rect[1] && rect[2] <= n.rect[2] && rect[3] <= n.rect[3]) return;
            for (int k = 0; k < 2; ++k) { n.rect[k] = std::min(n.rect[k], rect[k]); n.rect[k + 2] = std::max(n.rect[k + 2], rect[k + 2]); }
        } else {
            n.stamp = frame;
            for (int k = 0; k < 4; ++k) n.rect[k] = rect[k];
        }
        queue.push_back(i);
    };
    mark(c, all);
    if (viewer) mark(containing(nodes, viewer), all);
    // WoWVita: every group of the building whose box holds the camera or the character - Undercity's bridges sit in small
    // groups inside the halls' boxes: seeded from the bridge alone, the walk never reached the hall around it (its walls went
    // missing, the slime and the sky showed through)
    for (uint32_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].comp == comp && (inside(nodes[i], cam, 0.5f) || (viewer && inside(nodes[i], viewer, 0.5f)))) mark(i, all);
    for (uint32_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].comp == comp && !nodes[i].interior) mark(i, all);
    const size_t most = nodes.size() * 16;   // (never met: the rects settle in a few rounds. Past it the view is not narrowed any more)
    for (size_t q = 0; q < queue.size(); ++q) {
        const Node& n = nodes[queue[q]];
        for (uint32_t k = 0; k < n.nPortals && k < n.next.size(); ++k) {
            const uint32_t to = n.next[k];
            if (to == kNone || (nodes[to].stamp == frame && nodes[to].rect[0] == all[0])) continue;
            const W3dPortal& p = n.portals[k];
            float cc[3];
            rotate(n.rot, p.center, cc);
            cc[0] += n.pos[0]; cc[1] += n.pos[1]; cc[2] += n.pos[2];
            if (!inView(ctx, cc, p.radius + 0.5f)) continue;
            float rect[4];
            if (!view || q >= most) { mark(to, all); continue; }
            if (!sphereRect(*view, cam, cc, p.radius + 0.5f, rect)) continue;
            for (int e = 0; e < 2; ++e) { rect[e] = std::max(rect[e], n.rect[e]); rect[e + 2] = std::min(rect[e + 2], n.rect[e + 2]); }
            if (rect[0] < rect[2] && rect[1] < rect[3]) mark(to, rect);
        }
    }
    return comp;
}

uint32_t reachOutside(std::vector<Node>& nodes, const float cam[3], uint32_t skipComp, float maxDist, SphereFn inView, void* ctx,
                      uint32_t frame) {
    struct Q { uint32_t node; uint8_t depth; };
    std::vector<Q> queue;
    uint32_t interiors = 0;
    for (uint32_t i = 0; i < nodes.size(); ++i) {
        const Node& n = nodes[i];
        if (n.interior || !n.hasTable || !n.nPortals || (skipComp != kNone && n.comp == skipComp)) continue;
        const float dx = n.pos[0] - cam[0], dy = n.pos[1] - cam[1], dz = n.pos[2] - cam[2];
        const float lim = maxDist + n.radius;
        if (dx * dx + dy * dy + dz * dz > lim * lim || !inView(ctx, n.pos, n.radius)) continue;
        queue.push_back({i, 0});
    }
    for (size_t q = 0; q < queue.size(); ++q) {
        const Node& n = nodes[queue[q].node];
        if (queue[q].depth >= 4) continue;
        float rel[3] = {cam[0] - n.pos[0], cam[1] - n.pos[1], cam[2] - n.pos[2]}, local[3];
        unrotate(n.rot, rel, local);
        for (uint32_t k = 0; k < n.nPortals && k < n.next.size(); ++k) {
            const uint32_t to = n.next[k];
            if (to == kNone || nodes[to].ostamp == frame || !nodes[to].interior) continue;
            const W3dPortal& p = n.portals[k];
            if (!(p.flags & W3D_PORTAL_NOFACE) &&
                p.plane[0] * local[0] + p.plane[1] * local[1] + p.plane[2] * local[2] - p.plane[3] > 0.25f) continue;   // seen from behind
            float cc[3];
            rotate(n.rot, p.center, cc);
            cc[0] += n.pos[0]; cc[1] += n.pos[1]; cc[2] += n.pos[2];
            const float ex = cc[0] - cam[0], ey = cc[1] - cam[1], ez = cc[2] - cam[2];
            const float lim = maxDist + p.radius;
            if (ex * ex + ey * ey + ez * ez > lim * lim || !inView(ctx, cc, p.radius + 0.5f)) continue;
            nodes[to].ostamp = frame;
            ++interiors;
            queue.push_back({to, (uint8_t)(queue[q].depth + 1)});
        }
    }
    return interiors;
}

}  // namespace wmoportal
