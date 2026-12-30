// g++ -std=c++17 -Wall -fsanitize=address,undefined -Igame/source game/tests/ui_batch_test.cpp -o /tmp/ui_batch_test && /tmp/ui_batch_test
#include <cstdio>
#include <cstdlib>
#include "ui_batch.hpp"

static int fails = 0;
#define CHECK(c, ...) do { if (c) printf("ok: " __VA_ARGS__), printf("\n"); else { ++fails; printf("FAIL: " __VA_ARGS__), printf("\n"); } } while (0)

// what each pixel is painted with, in order: (quad index) lists, for the input order and for the batched order
static void paint(const uibatch::Quad* q, const std::vector<int>& order, std::vector<std::vector<int>>& px, int W, int H) {
    px.assign((size_t)W * H, {});
    for (int i : order) {
        const int x0 = std::min(q[i].x0, q[i].x1), x1 = std::max(q[i].x0, q[i].x1), y0 = std::min(q[i].y0, q[i].y1), y1 = std::max(q[i].y0, q[i].y1);
        for (int y = std::max(0, y0); y < std::min(H, y1); ++y)
            for (int x = std::max(0, x0); x < std::min(W, x1); ++x) px[(size_t)y * W + x].push_back(i);
    }
}

int main() {
    int tex[4];
    srand(7);
    size_t totalIn = 0, totalBatches = 0;
    bool allSame = true;
    for (int round = 0; round < 300; ++round) {
        const int n = 5 + rand() % 120, W = 64, H = 48;
        std::vector<uibatch::Quad> q((size_t)n);
        for (auto& e : q) {
            e.x0 = rand() % W; e.y0 = rand() % H; e.x1 = e.x0 + 1 + rand() % 14; e.y1 = e.y0 + 1 + rand() % 10;
            const int k = rand() % 6;
            e.flat = k == 5; e.mode = (uint8_t)(k % 2); e.tex = e.flat ? nullptr : &tex[k % 4];
        }
        uibatch::Plan b;
        uibatch::assign(q.data(), n, b);
        std::vector<int> a((size_t)n), o;
        for (int i = 0; i < n; ++i) a[(size_t)i] = i;
        o = b.order;
        std::vector<std::vector<int>> p1, p2;
        paint(q.data(), a, p1, W, H);
        paint(q.data(), o, p2, W, H);
        if (p1 != p2) allSame = false;
        if ((int)o.size() != n) allSame = false;
        totalIn += (size_t)n; totalBatches += b.batches.size();
    }
    CHECK(allSame, "every pixel is painted by the same quads in the same order (300 random HUDs)");
    // the run a HUD is: alternating pictures that do not overlap -> two draws
    {
        std::vector<uibatch::Quad> q;
        for (int i = 0; i < 20; ++i) q.push_back({i * 10, 0, i * 10 + 8, 8, 0, &tex[i % 2], false});
        uibatch::Plan b;
        uibatch::assign(q.data(), (int)q.size(), b);
        CHECK(b.batches.size() == 2, "20 alternating non-overlapping quads: 2 batches (%zu)", b.batches.size());
    }
    // overlapping ones keep their order
    {
        std::vector<uibatch::Quad> q = {{0, 0, 10, 10, 0, &tex[0], false}, {5, 5, 15, 15, 0, &tex[1], false}, {8, 8, 12, 12, 0, &tex[0], false}};
        uibatch::Plan b;
        uibatch::assign(q.data(), 3, b);
        CHECK(b.batches.size() == 3, "A, B over A, A over B: three batches (%zu)", b.batches.size());
    }
    // one plan used over and over: the same as a fresh one, and kept when only the pictures' insides change
    {
        uibatch::Plan kept;
        bool same = true, held = true, noticed = true;
        for (int round = 0; round < 200; ++round) {
            std::vector<uibatch::Quad> q((size_t)(1 + rand() % 80));
            for (auto& e : q) { e.x0 = rand() % 60; e.y0 = rand() % 40; e.x1 = e.x0 + 1 + rand() % 14; e.y1 = e.y0 + 1 + rand() % 10; e.mode = 1; e.flat = false; e.tex = &tex[rand() % 4]; }
            uibatch::assign(q.data(), (int)q.size(), kept);
            if (!uibatch::assign(q.data(), (int)q.size(), kept)) held = false;
            q[(size_t)rand() % q.size()].x1 += 30;
            if (uibatch::assign(q.data(), (int)q.size(), kept)) noticed = false;
            uibatch::Plan fresh;
            uibatch::assign(q.data(), (int)q.size(), fresh);
            if (fresh.order != kept.order || fresh.batches.size() != kept.batches.size()) same = false;
        }
        CHECK(same && held && noticed, "a plan kept between frames equals a fresh one");
    }
    printf("batches %zu for %zu quads in the random HUDs\n", totalBatches, totalIn);
    printf(fails ? "UI BATCH TEST: %d FAILED\n" : "UI BATCH TEST: ok\n", fails);
    return fails != 0;
}
