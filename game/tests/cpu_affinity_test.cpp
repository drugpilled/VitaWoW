// cpu_affinity_test.cpp — optional fourth CPU core (CapUnlocker): mask computation, probe and
// fallback logic against stubbed backends, and the fourthcore setting's persistence.
// The matrix that matters: every configuration except available+enabled must produce
// bit-identical masks to the three-core placement that predates the feature.
#include "../../platform/include/cpu_affinity.h"

#include <cstdio>
#include <string>

#include "pad.hpp"

using namespace compat::cpu;

static int fails = 0, checks = 0;
#define CHECK(c, ...) do { ++checks; if (!(c)) { ++fails; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

int main() {
    // --- mask matrix: class x available x enabled
    const ThreadClass classes[3] = {ThreadClass::Main, ThreadClass::Pose, ThreadClass::Worker};
    const uint32_t today[3] = {kMaskUser0, kMaskUser2, kMaskUser1 | kMaskUser2};   // pre-feature placement
    for (int i = 0; i < 3; ++i) {
        CHECK(baseMask(classes[i]) == today[i], "base mask class %d", i);
        for (int avail = 0; avail < 2; ++avail)
            for (int en = 0; en < 2; ++en) {
                const uint32_t want = (classes[i] == ThreadClass::Worker && avail && en)
                                          ? (today[i] | kMaskSystem) : today[i];
                CHECK(desiredMask(classes[i], avail != 0, en != 0) == want,
                      "desired class %d avail %d enabled %d: 0x%x != 0x%x", i, avail, en,
                      desiredMask(classes[i], avail != 0, en != 0), want);
            }
    }
    // nothing is ever exclusively on core 3
    CHECK((desiredMask(ThreadClass::Worker, true, true) & (kMaskUser1 | kMaskUser2)) != 0,
          "expanded worker keeps cores 1-2");

    // --- probe against stubbed backends
    {
        uint32_t mask = kMaskUser1;   // CapUnlocker working: assignment sticks
        const ProbeResult r = runProbe([&] { return mask; },
                                       [&](uint32_t m) { mask = m; return 0; });
        CHECK(r.available, "probe: working plugin is available");
        CHECK(mask == kMaskUser1, "probe: original mask restored");
        CHECK(r.readback == (kMaskUser1 | kMaskSystem), "probe: readback recorded");
    }
    {
        uint32_t mask = kMaskUser1;   // no plugin: assignment rejected, mask unchanged
        const ProbeResult r = runProbe([&] { return mask; },
                                       [&](uint32_t m) { return (m & kMaskSystem) ? -1 : (mask = m, 0); });
        CHECK(!r.available, "probe: rejected assignment is unavailable");
        CHECK(mask == kMaskUser1, "probe: mask untouched without plugin");
    }
    {
        uint32_t mask = kMaskUser1;   // malfunctioning plugin: success reported, bit does not stick
        const ProbeResult r = runProbe([&] { return mask; },
                                       [&](uint32_t m) { mask = m & ~kMaskSystem; return 0; });
        CHECK(!r.available, "probe: read-back decides, not the return code");
        CHECK(mask == kMaskUser1, "probe: original restored after malfunction");
    }

    // --- applyMask fallback
    {
        uint32_t mask = kMaskUser1 | kMaskUser2;
        const ApplyResult r = applyMask([&] { return mask; }, [&](uint32_t m) { mask = m; return 0; },
                                        kMaskUser1 | kMaskUser2 | kMaskSystem, kMaskUser1 | kMaskUser2);
        CHECK(!r.fellBack && r.actual == (kMaskUser1 | kMaskUser2 | kMaskSystem), "apply: expanded mask sticks");
    }
    {
        uint32_t mask = kMaskUser1 | kMaskUser2;   // assignment fails: three-core mask retained
        const ApplyResult r = applyMask([&] { return mask; },
                                        [&](uint32_t m) { return (m & kMaskSystem) ? -1 : (mask = m, 0); },
                                        kMaskUser1 | kMaskUser2 | kMaskSystem, kMaskUser1 | kMaskUser2);
        CHECK(r.fellBack && r.actual == (kMaskUser1 | kMaskUser2) && mask == (kMaskUser1 | kMaskUser2),
              "apply: failure falls back to three cores");
    }
    {
        uint32_t mask = kMaskUser1 | kMaskUser2 | kMaskSystem;   // disabling restores the original mask
        const ApplyResult r = applyMask([&] { return mask; }, [&](uint32_t m) { mask = m; return 0; },
                                        kMaskUser1 | kMaskUser2, kMaskUser1 | kMaskUser2);
        CHECK(!r.fellBack && mask == (kMaskUser1 | kMaskUser2), "apply: disable restores three-core mask");
    }

    // --- setting persistence: default off, missing key (old pad.txt) stays off, round-trip
    {
        PadConfig c;
        CHECK(!c.fourthCore, "setting defaults off");
        const char* path = "cpu_affinity_test_pad.txt";
        if (FILE* f = fopen(path, "w")) { fputs("perflog 1\ndist 2\n", f); fclose(f); }
        PadConfig fresh;
        CHECK(fresh.load(path) && !fresh.fourthCore, "missing fourthcore key defaults off");
        PadConfig on;
        on.fourthCore = true;
        CHECK(on.save(path), "save with fourthcore on");
        PadConfig back;
        CHECK(back.load(path) && back.fourthCore, "fourthcore round-trips on");
        CHECK(on.text().find("fourthcore 1") != std::string::npos, "text writes fourthcore 1");
        PadConfig off;
        CHECK(off.text().find("fourthcore 0") != std::string::npos, "text writes fourthcore 0");
        remove(path);
    }

    std::printf("cpu_affinity: %d checks, %d failures\n", checks, fails);
    return fails != 0;
}
