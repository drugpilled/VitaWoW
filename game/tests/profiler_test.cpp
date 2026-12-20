// profiler_test - the profiler's statistics and its tour (profiler_core.hpp) on the PC: the stages come in order, a leg without a pack is
// skipped, a character steered by the tour really flies the loop, the report has the numbers.
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "profiler_core.hpp"

static int fails = 0;
#define CHECK(c, ...) do { if (c) printf("ok: " __VA_ARGS__), printf("\n"); else { printf("FAIL: " __VA_ARGS__); printf("\n"); ++fails; } } while (0)

static const char* nm(int p) { static const char* n[] = {"input", "net", "ui", "move", "spells", "sound", "game"}; return p >= 0 && p < 7 ? n[p] : "other"; }

int main() {
    {   // statistics
        prof::Stats st;
        st.begin("test", 0);
        for (int i = 0; i < 100; ++i) {
            prof::Sample s;
            s.totalMs = i < 90 ? 30.0f : 120.0f;
            s.waitMs = 5.0f;
            s.phaseMs[1] = 20.0f; s.phaseMs[3] = 3.0f;
            s.farPoseHits = 3; s.planBuilds = i == 0 ? 5 : 0;
            s.poseMs = 2; s.poseWaitMs = 0.5;
            if (i%2) { s.groundThreaded = 1; s.groundWorkerMs = 1; s.groundWaitMs = 0.25; }
            s.joinedDraws = i % 2; s.emptyPasses = 7;
            s.cityCommands = 5;
            s.boneSlotsSaved = i%2; s.attachmentTransforms = 4;
            s.draws = 1000; s.glDrawMs = 8.0f;
            if (i == 90) {
                s.bufUploads = 3; s.bufUploadBytes = 4096;
                s.streamUploads = 2; s.streamUpdMs = 4.0f; s.streamUploadMs = 7.0f;
                s.glViewMs = 2.0f; s.glDriverMs = 3.0f;
            }
            s.x = (float)i;
            st.add(s);
        }
        const auto lines = st.finish(nm);
        std::string all;
        for (const auto& l : lines) { all += l + "\n"; }
        printf("%s", all.c_str());
        CHECK(all.find("100 frames") != std::string::npos, "frame count in the report");
        CHECK(all.find("3.00 distant poses reused, 0.05 outfit plans built") != std::string::npos, "per-frame crowd measurements");
        CHECK(all.find("poses 2.000 (wait 0.500), terrain worker 0.500 (wait 0.125), 50.0%") != std::string::npos, "worker timings and coverage");
        CHECK(all.find("0.50 draws combined, 7.00 empty model passes skipped") != std::string::npos, "submission averages");
        CHECK(all.find("5.00 cached building draws") != std::string::npos, "building command reuse");
        CHECK(all.find("0.50 bone slots reused, 4.00 equipment transforms") != std::string::npos, "skinning averages");
        CHECK(all.find("over 100 ms 10.0%") != std::string::npos, "the slow tenth is counted");
        CHECK(all.find(">50 ms 153.8") != std::string::npos && all.find(">100 ms 153.8") != std::string::npos, "hitches per minute use measured frame time");
        CHECK(all.find("net 20.0") != std::string::npos, "phases by size (net first)");
        CHECK(all.find("worst: 120 ms") != std::string::npos, "worst frames listed");
        CHECK(all.find("hitch attribution: buffers 3 (4.0 KB), textures 2, streamer update 4.0 ms/upload 7.0 ms") != std::string::npos,
              "worst frame reports its own buffer and streaming costs");
        CHECK(all.find("time inside the draw calls 8.0 ms") != std::string::npos, "GL submit time");
        CHECK(all.find("CPU-bound") != std::string::npos, "verdict for a frame that does not wait");
    }
    {   // the tour, all maps present: stages in order, the character kept on the loop
        prof::Tour t;
        t.start();
        std::vector<std::string> stages;
        float x = 0, y = 0, z = 40;
        bool loading = false;
        double loadLeft = 0, tt = 0;
        int ticks = 0;
        double maxOff = 0;
        bool fin = false;
        std::string teleTo;
        while (!fin && ticks++ < 200000) {
            prof::Tour::In in;
            in.loading = loading; in.x = x; in.y = y; in.z = z; in.groundOk = true; in.groundZ = 30.0f; in.mapMask = 3;
            const double dt = 1.0 / 30.0;
            const auto o = t.update(dt, in);
            tt += dt;
            if (o.stageBegan) stages.push_back(o.stageLabel);
            if (o.chat) {   // the server teleports us to the place's middle; a loading screen of 3 s
                teleTo = o.chat;
                for (int i = 0; i < prof::kLegCount; ++i) if (teleTo == prof::kLegs[i].place) { x = prof::kLegs[i].cx; y = prof::kLegs[i].cy; }
                loading = true; loadLeft = 3.0;
            }
            if (loading) { loadLeft -= dt; if (loadLeft <= 0) loading = false; }
            if (o.fly) {
                x += std::cos(o.heading) * o.speed * (float)dt;
                y += std::sin(o.heading) * o.speed * (float)dt;
                const int li = t.leg();
                const prof::Leg& L = prof::kLegs[li];
                const double r = std::hypot(x - L.cx, y - L.cy);
                if (r > L.radius * 1.3) maxOff = std::max(maxOff, r - L.radius);
            }
            fin = o.finished;
        }
        CHECK(fin, "the tour finishes (%.0f s)", tt);
        CHECK(stages.size() == 10, "ten stages (%zu)", stages.size());
        CHECK(stages.size() == 10 && stages[0] == "load Goldshire" && stages[1] == "fly Goldshire" && stages[2] == "load Stormwind" && stages[3] == "fly Stormwind" && stages[4] == "load Ironforge" && stages[5] == "fly Ironforge" && stages[8] == "load Orgrimmar" && stages[9] == "fly Orgrimmar", "stage order");
        CHECK(maxOff < 1.0, "the flight stays within 30%% of the radius (%.1f yd over)", maxOff);
        CHECK(tt > 200 && tt < 350, "about 4-5 minutes (%.0f s)", tt);
    }
    {   // no pack for map 1: Orgrimmar is left out, with a note
        prof::Tour t;
        t.start();
        std::string notes;
        std::vector<std::string> stages;
        bool fin = false, loading = false;
        double ll = 0;
        for (int i = 0; i < 100000 && !fin; ++i) {
            prof::Tour::In in;
            in.loading = loading; in.mapMask = 1;
            const auto o = t.update(1.0 / 30.0, in);
            notes += o.note;
            if (o.stageBegan) stages.push_back(o.stageLabel);
            if (o.chat) { loading = true; ll = 2.0; }
            if (loading) { ll -= 1.0 / 30.0; if (ll <= 0) loading = false; }
            fin = o.finished;
        }
        CHECK(fin && stages.size() == 8, "eight stages without map 1 (%zu)", stages.size());
        CHECK(notes.find("skipped Orgrimmar") != std::string::npos, "a note about the skipped leg");
    }
    printf(fails ? "PROFILER TEST: %d FAILED\n" : "PROFILER TEST: ok\n", fails);
    return fails ? 1 : 0;
}
