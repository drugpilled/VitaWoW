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
    uint8_t mode = 0;
    const void* tex = nullptr;
    bool flat = false;
    int minX = 0, minY = 0, maxX = 0, maxY = 0;   // everything in it
    std::vector<int> quads;                        // indexes into the input, in the input's order
};

// Fills `out` (cleared first) - batches in the order they were opened, each quad in its batch in the input order.
inline void assign(const Quad* q, int n, std::vector<Batch>& out) {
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
            out.emplace_back();
            Batch& b = out.back();
            b.mode = q[i].mode; b.tex = q[i].tex; b.flat = q[i].flat;
            b.minX = ax; b.maxX = bx; b.minY = ay; b.maxY = by;
            target = (int)out.size() - 1;
        }
        Batch& b = out[(size_t)target];
        if (!b.quads.empty()) {
            b.minX = std::min(b.minX, ax); b.maxX = std::max(b.maxX, bx);
            b.minY = std::min(b.minY, ay); b.maxY = std::max(b.maxY, by);
        }
        b.quads.push_back(i);
    }
}

}  // namespace uibatch
