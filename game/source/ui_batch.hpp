// ui_batch.hpp - WoWVita (perf): the HUD's quads into as few draw calls as the picture allows.
// uiDraw used to start a new draw call whenever a quad's (mode, picture) differed from the one before - a window of icons, text
// and borders alternated between a few pictures and cost 80+ draws a frame (about 30 us each on the Vita). A quad may move
// back into an earlier batch of its own kind if it overlaps no quad of the batches after that one: then every pixel is
// painted by the same quads in the same order as before, the picture is the same, with fewer draws.
// Pure (no GL): game/tests/ui_batch_test.cpp checks the pixel order.
#pragma once
#include <algorithm>
#include <stdint.h>
#include <vector>

namespace uibatch {

struct Quad {
    int x0, y0, x1, y1;   // any corner order
    uint8_t mode;
    const void* tex;      // the picture (ignored when flat)
    bool flat;            // a flat colour: no picture, any flat quad of the same mode matches
};

struct Batch {
    const void* tex = nullptr;
    int minX = 0, minY = 0, maxX = 0, maxY = 0;   // everything in it
    int first = 0, count = 0;                      // its part of Plan::order
    uint8_t mode = 0;
    bool flat = false;
};

// The batches in the order they were opened, and the quads (indexes into the input) batch after batch, each batch's in the
// input's order. Kept between frames: nothing is allocated once it has grown, and a HUD whose quads stand where they stood
// (only colours or texture places changed) keeps its plan.
struct Plan {
    std::vector<Batch> batches;
    std::vector<int> order;
    std::vector<int> of;       // the batch of each quad
    std::vector<Quad> last;    // the input the plan was made for
};

inline bool sameLayout(const Quad& a, const Quad& b) {
    return a.x0 == b.x0 && a.y0 == b.y0 && a.x1 == b.x1 && a.y1 == b.y1 && a.mode == b.mode && a.flat == b.flat && (a.flat || a.tex == b.tex);
}

// Returns true when the plan of the call before still held.
inline bool assign(const Quad* q, int n, Plan& p) {
    if ((int)p.last.size() == n) {
        int i = 0;
        while (i < n && sameLayout(q[i], p.last[(size_t)i])) ++i;
        if (i == n) return true;
    }
    p.last.assign(q, q + n);
    p.of.resize((size_t)n);
    p.order.resize((size_t)n);
    std::vector<Batch>& out = p.batches;
    out.clear();
    for (int i = 0; i < n; ++i) {
        const int ax = std::min(q[i].x0, q[i].x1), bx = std::max(q[i].x0, q[i].x1);
        const int ay = std::min(q[i].y0, q[i].y1), by = std::max(q[i].y0, q[i].y1);
        int target = -1;
        for (int j = (int)out.size() - 1; j >= 0; --j) {
            const Batch& b = out[(size_t)j];
            if (b.mode == q[i].mode && b.flat == q[i].flat && (q[i].flat || b.tex == q[i].tex)) target = j;
            // the quad may not jump over a batch it overlaps (touching counts: nothing is left to chance at the edges)
            if (ax <= b.maxX && bx >= b.minX && ay <= b.maxY && by >= b.minY) break;
        }
        if (target < 0) {
            Batch b;
            b.mode = q[i].mode; b.tex = q[i].tex; b.flat = q[i].flat;
            b.minX = ax; b.maxX = bx; b.minY = ay; b.maxY = by;
            target = (int)out.size();
            out.push_back(b);
        }
        Batch& b = out[(size_t)target];
        b.minX = std::min(b.minX, ax); b.maxX = std::max(b.maxX, bx);
        b.minY = std::min(b.minY, ay); b.maxY = std::max(b.maxY, by);
        ++b.count;
        p.of[(size_t)i] = target;
    }
    int at = 0;
    for (Batch& b : out) { b.first = at; at += b.count; b.count = 0; }
    for (int i = 0; i < n; ++i) { Batch& b = out[(size_t)p.of[(size_t)i]]; p.order[(size_t)(b.first + b.count++)] = i; }
    return false;
}

}  // namespace uibatch
