// The queue between the game and the drawing thread (platform/src/command_ring.hpp): every record arrives once, whole and
// in order, whatever the two sides' speeds; waitFor returns only when the position was passed; with hold nothing runs
// before somebody waits for it.
#include "../../platform/src/command_ring.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

using compat::CommandHead;
using compat::CommandRing;

static int g_bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("FAILED line %d: %s\n", __LINE__, #x); ++g_bad; } } while (0)

struct Rec : CommandHead { uint32_t seq, words; };

static void run(uint32_t capacity, bool hold, int records, int slowProducer, int slowConsumer) {
    CommandRing ring(capacity, hold);
    uint32_t expected = 0;
    std::atomic<uint32_t> seen{0};
    bool intact = true;
    std::thread consumer([&] {
        for (bool on = true; on;) {
            while (CommandHead* h = ring.next()) {
                if (h->op == 2) { ring.finish(h); on = false; break; }
                const Rec* r = (const Rec*)h;
                if (r->seq != expected) intact = false;
                const uint32_t* w = (const uint32_t*)(r + 1);
                for (uint32_t i = 0; i < r->words; ++i) if (w[i] != r->seq * 31 + i) intact = false;
                ++expected;
                seen.store(expected);
                if (slowConsumer && expected % (uint32_t)slowConsumer == 0) std::this_thread::sleep_for(std::chrono::microseconds(50));
                ring.finish(h);
            }
            if (on) ring.sleep();
        }
    });
    uint32_t rnd = 1;
    for (int i = 0; i < records; ++i) {
        rnd = rnd * 1103515245 + 12345;
        const uint32_t words = (rnd >> 16) % 300;
        Rec* r = (Rec*)ring.reserve(sizeof(Rec) + words * 4, 1);
        r->seq = (uint32_t)i;
        r->words = words;
        uint32_t* w = (uint32_t*)(r + 1);
        for (uint32_t k = 0; k < words; ++k) w[k] = (uint32_t)i * 31 + k;
        ring.commit(r);
        if (slowProducer && i % slowProducer == 0) std::this_thread::sleep_for(std::chrono::microseconds(50));
        if (i % 97 == 0) {   // a frame's end
            const uint32_t pos = ring.written();
            ring.waitFor(pos);
            CHECK(ring.passed(pos));
            CHECK(seen.load() == (uint32_t)i + 1);
        }
    }
    ring.commit(ring.reserve(sizeof(CommandHead), 2));
    ring.waitFor(ring.written());
    consumer.join();
    CHECK(intact);
    CHECK(expected == (uint32_t)records);
    CHECK(ring.idle());
}

static void holdRunsNothingEarly() {
    CommandRing ring(1 << 16, true);
    std::atomic<int> done{0};
    std::thread consumer([&] {
        for (bool on = true; on;) {
            while (CommandHead* h = ring.next()) {
                if (h->op == 2) on = false; else ++done;
                ring.finish(h);
                if (!on) break;
            }
            if (on) ring.sleep();
        }
    });
    for (int i = 0; i < 10; ++i) ring.commit(ring.reserve(16, 1));
    const uint32_t ten = ring.written();
    ring.wake();
    for (int i = 0; i < 10; ++i) ring.commit(ring.reserve(16, 1));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(done == 0);
    ring.waitFor(ten);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    CHECK(done == 10);
    ring.commit(ring.reserve(sizeof(CommandHead), 2));
    ring.waitFor(ring.written());
    consumer.join();
    CHECK(done == 20);
}

int main() {
    run(1 << 13, false, 60000, 0, 0);      // a block a few records long: always full
    run(1 << 13, false, 20000, 0, 40);
    run(1 << 20, false, 60000, 0, 0);
    run(1 << 20, false, 20000, 40, 0);     // the consumer sleeps between records
    run(1 << 16, true, 20000, 0, 0);
    holdRunsNothingEarly();
    std::printf(g_bad ? "command ring: %d FAILED\n" : "command ring: ok\n", g_bad);
    return g_bad != 0;
}
