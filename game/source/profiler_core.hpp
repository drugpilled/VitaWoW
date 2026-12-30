// profiler_core.hpp - the platform-free half of the profiler (`.dbg profiler test`): per-stage frame statistics with a plain-text
// report, and the scripted tour (five cities and towns, then a jungle, a plain, a forest, a cave and a dungeon): in each place the character first stands where
// it arrived and looks once around ("look": the player's own camera, among the crowd), then flies a loop ("fly": through walls and
// floors, so the draw path under load rather than a view a player has).
// The frames are measured. No 3DS / Vita code here: game/tests/profiler_test.cpp checks it on the PC.
//
// Stats: every frame of a stage is a Sample (the frame time, the wait, the phases, the renderer's counters, the GL layer's counters).
// finish() returns the stage's report lines (they go into perf_events.txt, the run's one log).
// Tour: update() is called once a frame; it says what the main loop should do (send a chat command, fly along a heading at a
// height, a stage began or ended). The main loop owns the movement; the tour only steers.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace prof {

constexpr int kPh = 24;   // phases (perf::kPhases is 21)

struct Sample {
    float totalMs = 0, waitMs = 0;          // the frame; the part of it spent waiting for the vertical blank / the GPU
    float phaseMs[kPh] = {};                // perf::Phase laps
    // the renderer's own counters (FrameCounters)
    uint32_t draws = 0, tris = 0, texBinds = 0, instances = 0, creatures = 0, buildings = 0;
    uint32_t farPoseHits = 0, planBuilds = 0;
    uint32_t groundThreaded = 0;
    double groundWorkerMs = 0, groundWaitMs = 0, poseMs = 0, poseWaitMs = 0;
    bool drawThread = false;                // the drawing has a thread of its own (the GL times below are then that thread's)
    double drawBusyMs = 0, drawWaitMs = 0;  // that thread's work, and how long the main thread waited for it
    uint32_t joinedDraws = 0, emptyPasses = 0;
    uint32_t cityCommands = 0;
    uint32_t boneSlotsSaved = 0, attachmentTransforms = 0;
    // the GL layer (c3d_gl.cpp), this frame
    uint32_t glDraws = 0, glTris = 0, progSwitches = 0, uniformCalls = 0, bufViews = 0, bufUploads = 0, texBindCalls = 0;
    uint64_t bufUploadBytes = 0;
    float glDrawMs = 0;                     // time inside the Draw calls (state work + the driver)
    float glTimerMs = 0;                    // what the GL timers themselves cost this frame (clock reads x their price)
    float glViewMs = 0, glTexMs = 0, glDriverMs = 0;   // of it: the buffer lookups / uploads, the texture binds, the driver's own glDraw* call
    float passMs[9] = {}; uint32_t passDraws[9] = {};   // the renderer's passes (sky terrain collect opaque markers units water alpha fx)
    // streaming this frame
    float streamUpdMs = 0, streamUploadMs = 0;
    uint32_t streamUploads = 0;
    // where
    float x = 0, y = 0, z = 0;
};

class Stats {
public:
    void begin(const std::string& label, int map) {
        *this = Stats();
        label_ = label;
        map_ = map;
        on_ = true;
    }
    bool on() const { return on_; }
    const std::string& label() const { return label_; }
    uint32_t frames() const { return frames_; }
    static constexpr float kFrame60 = 16.72f;   // ms: one blank at 59.8 Hz
    void setWall(double s) { wall_ = s; }   // the stage by the clock (a loading screen blocks the frames: they do not add up to it)

    void add(const Sample& s) {
        if (!on_) return;
        ++frames_;
        seconds_ += s.totalMs / 1000.0;
        ms_.push_back(s.totalMs);
        work_.push_back(s.totalMs - s.waitMs);
        sumTotal_ += s.totalMs;
        sumWait_ += s.waitMs;
        for (int p = 0; p < kPh; ++p) sumPhase_[p] += s.phaseMs[p];
        sum_[0] += s.draws; sum_[1] += s.tris; sum_[2] += s.texBinds; sum_[3] += s.instances; sum_[4] += s.creatures; sum_[5] += s.buildings;
        sum_[6] += s.glDraws; sum_[7] += s.glTris; sum_[8] += s.progSwitches; sum_[9] += s.uniformCalls; sum_[10] += s.bufViews;
        sum_[11] += s.bufUploads; sum_[12] += s.texBindCalls;
        sum_[13] += s.farPoseHits; sum_[14] += s.planBuilds;
        groundFrames_ += s.groundThreaded;
        drawFrames_ += s.drawThread; drawBusy_ += s.drawBusyMs; drawWait_ += s.drawWaitMs;
        groundMs_ += s.groundWorkerMs; groundWait_ += s.groundWaitMs;
        poseMs_ += s.poseMs; poseWait_ += s.poseWaitMs;
        sum_[15] += s.joinedDraws; sum_[16] += s.emptyPasses;
        sum_[17] += s.cityCommands;
        sum_[18] += s.boneSlotsSaved; sum_[19] += s.attachmentTransforms;
        sumBufBytes_ += (double)s.bufUploadBytes;
        sumGlDrawMs_ += s.glDrawMs; sumTimer_ += s.glTimerMs; sumGlView_ += s.glViewMs; sumGlTex_ += s.glTexMs; sumGlDriver_ += s.glDriverMs;
        for (int k = 0; k < 9; ++k) { sumPassMs_[k] += s.passMs[k]; sumPassDraws_[k] += s.passDraws[k]; }
        sumStreamUpd_ += s.streamUpdMs; sumStreamUpload_ += s.streamUploadMs; sumStreamUploads_ += s.streamUploads;
        if (s.totalMs > 33.4f) ++over33_;
        if (s.totalMs > 50.0f) ++over50_;
        if (s.totalMs > 100.0f) ++over100_;
        // the five worst frames
        Worst w{s.totalMs, seconds_, s.x, s.y, s.z, 0, s.bufUploads, s.bufUploadBytes, s.streamUploads,
                s.streamUpdMs, s.streamUploadMs, s.glViewMs, s.glDrawMs, s.glDriverMs};
        float best = -1;
        for (int p = 0; p < kPh; ++p) if (s.phaseMs[p] > best) { best = s.phaseMs[p]; w.phase = p; }
        worst_.push_back(w);
        std::sort(worst_.begin(), worst_.end(), [](const Worst& a, const Worst& b) { return a.ms > b.ms; });
        if (worst_.size() > 5) worst_.pop_back();
    }

    // the report; names(p) gives the phase's name. targetMs: the frame time aimed at (60 FPS)
    std::vector<std::string> finish(const char* (*names)(int), double targetMs = kFrame60) const {
        std::vector<std::string> out;
        char b[400];
        if (!frames_) {
            snprintf(b, sizeof b, "PROFILE stage \"%s\": no frames", label_.c_str());
            out.push_back(b);
            return out;
        }
        const double n = frames_;
        const double avg = sumTotal_ / n, wait = sumWait_ / n, work = avg - wait;
        std::vector<float> v = ms_;
        std::sort(v.begin(), v.end());
        auto pct = [&](double p) { return v[std::min(v.size() - 1, (size_t)(p * (double)v.size()))]; };
        snprintf(b, sizeof b, "PROFILE stage \"%s\" (map %d): %.1f s by the clock, frames covering %.1f s, %u frames, %.1f fps | frame ms avg %.1f p50 %.1f p90 %.1f p99 %.1f max %.1f | over 33 ms %.0f%%, over 50 ms %.0f%%, over 100 ms %.1f%%",
                 label_.c_str(), map_, wall_, seconds_, frames_, avg > 0 ? 1000.0 / avg : 0.0, avg, pct(0.5), pct(0.9), pct(0.99), v.back(),
                 100.0 * over33_ / n, 100.0 * over50_ / n, 100.0 * over100_ / n);
        out.push_back(b);
        // The project's acceptance metric is the number of visible hitches per minute, not average FPS.
        // Use measured frame durations rather than wall time (the latter includes loading / pauses).
        const double minutes = seconds_ / 60.0;
        snprintf(b, sizeof b, "PROFILE   hitches/minute (gameplay frame time): >33 ms %.1f, >50 ms %.1f, >100 ms %.1f | measured %.1f s",
                 minutes > 0 ? over33_ / minutes : 0.0, minutes > 0 ? over50_ / minutes : 0.0,
                 minutes > 0 ? over100_ / minutes : 0.0, seconds_);
        out.push_back(b);
        snprintf(b, sizeof b, "PROFILE   work (without the wait) %.1f ms, wait %.1f ms (%.0f%% of the frame) -> %s", work, wait, avg > 0 ? 100.0 * wait / avg : 0.0,
                 verdict(avg, wait, work, targetMs).c_str());
        out.push_back(b);
        // how far from 60 it is, frame by frame (the frame time only knows whole blanks: 16.7 or 33.4)
        std::vector<float> wk = work_;
        std::sort(wk.begin(), wk.end());
        auto wpct = [&](double p) { return wk[std::min(wk.size() - 1, (size_t)(p * (double)wk.size()))]; };
        const size_t fit = (size_t)(std::upper_bound(wk.begin(), wk.end(), kFrame60) - wk.begin());
        snprintf(b, sizeof b, "PROFILE   60 FPS: the CPU's work fits %.1f ms in %.0f%% of the frames | work ms p50 %.1f p90 %.1f p99 %.1f",
                 kFrame60, 100.0 * (double)fit / n, wpct(0.5), wpct(0.9), wpct(0.99));
        out.push_back(b);
        // the phases, biggest first
        struct P { int p; double ms; };
        std::vector<P> ph;
        for (int p = 0; p < kPh; ++p) if (sumPhase_[p] / n >= 0.05) ph.push_back({p, sumPhase_[p] / n});
        std::sort(ph.begin(), ph.end(), [](const P& a, const P& c) { return a.ms > c.ms; });
        std::string line = "PROFILE   phases (avg ms):";
        for (size_t i = 0; i < ph.size() && i < 8; ++i) {
            snprintf(b, sizeof b, " %s %.1f", names ? names(ph[i].p) : "?", ph[i].ms);
            line += b;
        }
        out.push_back(line);
        snprintf(b, sizeof b, "PROFILE   renderer (avg per frame): draws %.0f, tris %.0f, texture binds %.0f, doodad instances %.0f, creatures %.0f, buildings %.0f",
                 sum_[0] / n, sum_[1] / n, sum_[2] / n, sum_[3] / n, sum_[4] / n, sum_[5] / n);
        out.push_back(b);
        snprintf(b, sizeof b, "PROFILE   crowd per frame: %.2f distant poses reused, %.2f outfit plans built", sum_[13] / n, sum_[14] / n);
        out.push_back(b);
        snprintf(b, sizeof b, "PROFILE   submission per frame: %.2f draws combined, %.2f empty model passes skipped, %.2f cached building draws", sum_[15] / n, sum_[16] / n, sum_[17] / n);
        out.push_back(b);
        snprintf(b, sizeof b, "PROFILE   avg ms/frame: poses %.3f (wait %.3f), terrain worker %.3f (wait %.3f), %.1f%% frames threaded terrain",
                 poseMs_/n, poseWait_/n, groundMs_/n, groundWait_/n, 100.0*groundFrames_/n);
        out.push_back(b);
        if (drawFrames_ > 0) {
            snprintf(b, sizeof b, "PROFILE   drawing thread (avg ms/frame): %.1f busy, the main thread waited %.1f for it, %.0f%% of the frames; the GL times below are that thread's",
                     drawBusy_ / n, drawWait_ / n, 100.0 * drawFrames_ / n);
            out.push_back(b);
        }
        snprintf(b, sizeof b, "PROFILE   skinning per frame: %.2f bone slots reused, %.2f equipment transforms", sum_[18] / n, sum_[19] / n);
        out.push_back(b);
        const double submit = sumGlDrawMs_ / n;
        snprintf(b, sizeof b, "PROFILE   GL layer (avg per frame): draws %.0f, tris %.0f, program switches %.0f, uniform uploads %.0f, texture bind calls %.0f, buffer lookups %.0f, buffer uploads %.1f (%.0f KB) | time inside the draw calls %.1f ms (%.0f%% of the work)",
                 sum_[6] / n, sum_[7] / n, sum_[8] / n, sum_[9] / n, sum_[12] / n, sum_[10] / n, sum_[11] / n, sumBufBytes_ / n / 1024.0, submit,
                 work > 0 ? 100.0 * submit / work : 0.0);
        out.push_back(b);
        {   // the floor: what the driver's own draw call costs, per draw, against the rest of the draw path
            const double d = sum_[6] / n;
            snprintf(b, sizeof b, "PROFILE   draw path split (avg per frame): driver glDraw* %.1f ms (%.1f us a draw), buffer views %.1f ms, texture binds %.1f ms, the rest (uniforms, attributes, state) %.1f ms | %.1f us a draw in all",
                     sumGlDriver_ / n, d > 0 ? 1000.0 * sumGlDriver_ / n / d : 0.0, sumGlView_ / n, sumGlTex_ / n,
                     (sumGlDrawMs_ - sumGlDriver_ - sumGlView_ - sumGlTex_) / n, d > 0 ? 1000.0 * submit / d : 0.0);
            out.push_back(b);
            if (sumTimer_ > 0 && drawFrames_ > 0) {
                snprintf(b, sizeof b, "PROFILE   the GL timers' own cost: about %.1f ms a frame is in the drawing thread's numbers above; without it: draw calls %.1f ms",
                         sumTimer_ / n, (sumGlDrawMs_ - sumTimer_) / n);
                out.push_back(b);
            } else if (sumTimer_ > 0) {
                snprintf(b, sizeof b, "PROFILE   the GL timers' own cost: about %.1f ms a frame is in the numbers above (and in the work); without it: work %.1f ms, draw calls %.1f ms",
                         sumTimer_ / n, (sumTotal_ - sumWait_) / n - sumTimer_ / n, (sumGlDrawMs_ - sumTimer_) / n);
                out.push_back(b);
            }
            static const char* kPn[9] = {"sky", "terrain", "collect", "opaque", "markers", "units", "water", "alpha", "fx"};
            std::string pl = "PROFILE   passes (ms / draws):";
            for (int k = 0; k < 9; ++k) {
                if (sumPassMs_[k] / n < 0.05 && sumPassDraws_[k] / n < 0.5) continue;
                snprintf(b, sizeof b, " %s %.1f/%.0f", kPn[k], sumPassMs_[k] / n, sumPassDraws_[k] / n);
                pl += b;
            }
            out.push_back(pl);
        }
        snprintf(b, sizeof b, "PROFILE   streaming (avg per frame): update %.2f ms, texture uploads %.2f ms (%.2f uploads)", sumStreamUpd_ / n, sumStreamUpload_ / n,
                 sumStreamUploads_ / n);
        out.push_back(b);
        for (const Worst& w : worst_) {
            snprintf(b, sizeof b, "PROFILE   worst: %.0f ms at %.1f s in the stage (%.0f %.0f %.0f), mostly %s", w.ms, w.t, w.x, w.y, w.z,
                     names ? names(w.phase) : "?");
            out.push_back(b);
            // Attribution for this actual slow frame, not the unrelated stage average.
            // These counters are already in Sample; no extra GPU timing queries.
            snprintf(b, sizeof b, "PROFILE     hitch attribution: buffers %u (%.1f KB), textures %u, streamer update %.1f ms/upload %.1f ms, GL views %.1f ms/draw %.1f ms/driver %.1f ms",
                     w.bufferUploads, w.bufferUploadBytes / 1024.0, w.streamUploads, w.streamUpdMs, w.streamUploadMs,
                     w.glViewMs, w.glDrawMs, w.glDriverMs);
            out.push_back(b);
        }
        return out;
    }

private:
    struct Worst {
        float ms; double t; float x, y, z; int phase;
        uint32_t bufferUploads; uint64_t bufferUploadBytes; uint32_t streamUploads;
        float streamUpdMs, streamUploadMs, glViewMs, glDrawMs, glDriverMs;
    };
    static std::string verdict(double avg, double wait, double work, double targetMs) {
        char b[200];
        if (avg <= 0) return "";
        if (wait > 0.3 * avg) {
            snprintf(b, sizeof b, "mostly waiting (the GPU, or the vertical blank / the pacer): the CPU's work of %.1f ms %s the %.1f ms aimed at", work,
                     work <= targetMs ? "fits in" : "does NOT fit in", targetMs);
        } else {
            snprintf(b, sizeof b, "CPU-bound: %.1f ms of work against the %.1f ms aimed at%s", work, targetMs, work > targetMs ? " (it does not fit)" : "");
        }
        return b;
    }

    std::string label_;
    int map_ = 0;
    bool on_ = false;
    uint32_t frames_ = 0;
    double wall_ = 0;
    double seconds_ = 0, sumTotal_ = 0, sumWait_ = 0, sumPhase_[kPh] = {};
    double drawFrames_ = 0, drawBusy_ = 0, drawWait_ = 0;
    double groundFrames_ = 0, groundMs_ = 0, groundWait_ = 0, poseMs_ = 0, poseWait_ = 0;
    double sum_[20] = {};
    double sumTimer_ = 0;
    double sumGlView_ = 0, sumGlTex_ = 0, sumGlDriver_ = 0, sumPassMs_[9] = {}, sumPassDraws_[9] = {};
    double sumBufBytes_ = 0, sumGlDrawMs_ = 0, sumStreamUpd_ = 0, sumStreamUpload_ = 0, sumStreamUploads_ = 0;
    uint32_t over33_ = 0, over50_ = 0, over100_ = 0;
    std::vector<float> ms_, work_;
    std::vector<Worst> worst_;
};

// ------------------------------------------------------------------ the tour
struct Leg {
    const char* label;      // the stage name
    const char* place;      // `.dbg tele <place>` (a name, or x y z map)
    uint32_t map;
    float cx, cy, radius;   // the loop's middle and radius (yd)
    float zOff;             // the flight height above the ground (followGround) or above where the teleport put us
    bool followGround;      // terrain height under the flight (hills); false: the height of the arrival (cities with floors)
    float seconds;
};

constexpr Leg kLegs[] = {
    {"Goldshire", "goldshire", 0, -9464.1f, 62.7f, 90.0f, 6.0f, true, 40.0f},
    {"Stormwind", "stormwind", 0, -8913.2f, 554.6f, 55.0f, 3.0f, false, 40.0f},
    {"Ironforge", "ironforge", 0, -4981.3f, -881.5f, 45.0f, 3.0f, false, 40.0f},
    {"Undercity", "undercity", 0, 1584.1f, 242.0f, 40.0f, 2.0f, false, 40.0f},
    {"Orgrimmar", "orgrimmar", 1, 1629.4f, -4373.4f, 60.0f, 3.0f, false, 40.0f},
    // outside the cities: jungle, open plain, forest, a cave, a dungeon (each spot stands where the world has a creature standing)
    {"Stranglethorn", "-11617.4 -48.0 12.0 0", 0, -11617.4f, -48.0f, 90.0f, 6.0f, true, 40.0f},
    {"Barrens", "-416.9 -2614.4 96.6 1", 1, -416.9f, -2614.4f, 120.0f, 6.0f, true, 40.0f},
    {"Ashenvale", "2717.9 -369.6 108.8 1", 1, 2717.9f, -369.6f, 90.0f, 6.0f, true, 40.0f},
    {"Fargodeep Mine", "-9821.1 181.4 23.4 0", 0, -9821.1f, 181.4f, 14.0f, 1.5f, false, 25.0f},
    {"Deadmines", "-72.5 -370.2 56.4 36", 36, -72.5f, -370.2f, 25.0f, 1.5f, false, 25.0f},
};
constexpr int kCityLegs = 5;   // the first ones; `.dbg profiler ... cities` / `wild` take one part of the list
constexpr int kLegCount = (int)(sizeof kLegs / sizeof *kLegs);
// `.dbg profiler floor`: what a part of the frame can give back at most. Standing still, looking one way, with parts switched off in turn.
enum Off : uint32_t { kOffDraws = 1, kOffWorld = 2, kOffHud = 4, kOffCreatures = 8, kOffServer = 16, kGpuTimed = 32, kOffPixels = 64, kReplay = 128,
                      kOffGround = 256, kOffSolid = 512, kOffSeeThrough = 1024, kOffRays = 2048, kOffShadows = 4096 };
struct FloorStep { const char* label; uint32_t off; };
constexpr FloorStep kFloorSteps[] = {
    {"everything", 0},
    {"everything, GPU timed", kGpuTimed},
    {"no draw calls", kOffDraws},
    {"no HUD", kOffHud},
    {"no server", kOffServer},
    {"no world", kOffWorld},
    {"no creatures", kOffCreatures},
    {"nothing", kOffDraws | kOffWorld | kOffHud | kOffCreatures | kOffServer},
};
// `.dbg profiler replay`: one frame of each place drawn again without the game or the GL library (gxm_replay.hpp)
constexpr FloorStep kReplaySteps[] = {{"everything", 0}, {"replay", kReplay}};
constexpr int kReplayStepCount = (int)(sizeof kReplaySteps / sizeof *kReplaySteps);
// `.dbg profiler gpu`: the graphics chip's time with one kind of drawing left out
constexpr FloorStep kGpuSteps[] = {
    {"everything", kGpuTimed},
    {"no pixels", kGpuTimed | kOffPixels},
    {"no ground", kGpuTimed | kOffGround},
    {"no solid buildings and objects", kGpuTimed | kOffSolid},
    {"no see-through things", kGpuTimed | kOffSeeThrough},
    {"no creatures", kGpuTimed | kOffCreatures},
    {"no ground shadows", kGpuTimed | kOffShadows},
    {"no sun rays", kGpuTimed | kOffRays},
    {"no HUD", kGpuTimed | kOffHud},
    {"no world", kGpuTimed | kOffWorld},
};
constexpr int kGpuStepCount = (int)(sizeof kGpuSteps / sizeof *kGpuSteps);
constexpr int kFloorStepCount = (int)(sizeof kFloorSteps / sizeof *kFloorSteps);
constexpr double kFloorArrive = 10.0, kFloorSettle = 2.0, kFloorSeconds = 5.0;   // after the teleport, after a switch (not measured), measured
constexpr double kLookSeconds = 20.0;   // once around, standing
constexpr float kTourSpeed = 20.0f;   // yd/s along the loop

class Tour {
public:
    struct In {
        bool loading = false;        // the main loop's loading screen is up
        float x = 0, y = 0, z = 0;   // where the character is
        bool groundOk = false;       // groundZ is the terrain's height here
        float groundZ = 0;
        uint32_t legMask = ~0u;      // bit n: the pack for kLegs[n] is there
    };
    struct Out {
        const char* chat = nullptr;   // send this chat line (`.dbg tele goldshire`)
        bool fly = false;             // steer: fly along heading at speed, to height z
        bool look = false;            // stand (no flight, no input) and look along heading
        float heading = 0, speed = 0, z = 0;
        bool stageBegan = false;      // a new stage: stageLabel / stageMap (the stats of the previous one are done)
        std::string stageLabel;
        int stageMap = 0;
        bool finished = false;        // the tour is over (once)
        uint32_t off = 0;             // Off bits: what is switched off this frame (the floor test)
        bool settling = false;        // stageBegan: a stage that is not measured
        std::string note;             // something to log (a skipped leg)
    };

    bool active() const { return st_ != St::Idle; }
    // test: 0 the flight, 1 floor, 2 replay, 3 gpu; part: 0 everywhere, 1 the cities, 2 outside them
    void start(int test = 0, int part = 0) { st_ = St::Next; leg_ = part == 2 ? kCityLegs - 1 : -1; end_ = part == 1 ? kCityLegs : kLegCount; started_ = false; floor_ = test != 0; steps_ = test == 3 ? kGpuSteps : test == 2 ? kReplaySteps : kFloorSteps; stepCount_ = test == 3 ? kGpuStepCount : test == 2 ? kReplayStepCount : kFloorStepCount; }
    void stop() { st_ = St::Idle; }
    int leg() const { return leg_; }

    Out update(double dt, const In& in) {
        Out o;
        switch (st_) {
            case St::Idle: break;
            case St::Next: {
                ++leg_;
                // legs without a pack for their map are left out
                while (leg_ < end_ && !(in.legMask & (1u << leg_))) {
                    o.note += std::string(o.note.empty() ? "" : "; ") + "skipped " + kLegs[leg_].label + " (no pack for map " + std::to_string(kLegs[leg_].map) + ")";
                    ++leg_;
                }
                if (leg_ >= end_) { st_ = St::Idle; o.finished = true; break; }
                const Leg& L = kLegs[leg_];
                o.chat = L.place;
                o.stageBegan = true;
                o.stageLabel = std::string("load ") + L.label;
                o.stageMap = (int)L.map;
                st_ = St::WaitLoad;
                t_ = 0;
                sawLoading_ = false;
                break;
            }
            case St::WaitLoad: {
                t_ += dt;
                if (in.loading) sawLoading_ = true;
                // loading started and ended -> there; no loading screen within 8 s (the same spot, say): go on
                if ((sawLoading_ && !in.loading && t_ > 0.5) || (!sawLoading_ && t_ > 8.0) || t_ > 60.0) {
                    const Leg& L = kLegs[leg_];
                    if (floor_) { st_ = St::Floor; t_ = 0; step_ = -1; wait_ = kFloorArrive; settle_ = true; o.stageBegan = o.settling = true; o.stageLabel = std::string("settle ") + L.label; o.stageMap = (int)L.map; break; }
                    st_ = St::Look;
                    t_ = 0;
                    o.stageBegan = true;
                    o.stageLabel = std::string("look ") + L.label;
                    o.stageMap = (int)L.map;
                }
                break;
            }
            case St::Floor: {
                t_ += dt;
                o.look = true;
                if (t_ >= wait_) {
                    t_ = 0;
                    if (settle_ && step_ >= 0) { settle_ = false; wait_ = kFloorSeconds; }
                    else {
                        if (++step_ >= stepCount_) { o.look = false; st_ = St::Next; break; }
                        settle_ = true; wait_ = kFloorSettle;
                    }
                    const Leg& L = kLegs[leg_];
                    o.stageBegan = true;
                    o.settling = settle_;
                    o.stageLabel = std::string(settle_ ? "settle " : "floor ") + L.label + ": " + steps_[step_].label;
                    o.stageMap = (int)L.map;
                }
                o.off = step_ >= 0 ? steps_[step_].off : 0;
                break;
            }
            case St::Look: {
                t_ += dt;
                o.look = true;
                o.heading = (float)(6.283185307 * std::min(1.0, t_ / kLookSeconds));
                if (t_ >= kLookSeconds) {
                    const Leg& L = kLegs[leg_];
                    o.look = false;
                    st_ = St::Fly;
                    t_ = 0;
                    arrivalZ_ = in.z;
                    theta0_ = 0.0f;
                    o.stageBegan = true;
                    o.stageLabel = std::string("fly ") + L.label;
                    o.stageMap = (int)L.map;
                }
                break;
            }
            case St::Fly: {
                const Leg& L = kLegs[leg_];
                t_ += dt;
                if (t_ >= L.seconds) { st_ = St::Next; break; }
                // the first 60% on the loop, the rest on a loop of half the radius
                const float R = t_ < 0.6 * L.seconds ? L.radius : L.radius * 0.5f;
                const float dx = in.x - L.cx, dy = in.y - L.cy;
                const float r = std::sqrt(dx * dx + dy * dy);
                float tx, ty;
                if (r < 0.85f * R) {   // out to the loop first
                    tx = L.cx + R * std::cos(theta0_);
                    ty = L.cy + R * std::sin(theta0_);
                } else {                // then round it, a little ahead of where we are
                    const float th = std::atan2(dy, dx) + 0.35f;
                    tx = L.cx + R * std::cos(th);
                    ty = L.cy + R * std::sin(th);
                }
                o.fly = true;
                o.heading = std::atan2(ty - in.y, tx - in.x);
                o.speed = kTourSpeed;
                o.z = L.followGround ? (in.groundOk ? in.groundZ : in.z) + L.zOff : arrivalZ_ + L.zOff;
                break;
            }
        }
        return o;
    }

private:
    enum class St { Idle, Next, WaitLoad, Look, Fly, Floor } st_ = St::Idle;
    int leg_ = -1, end_ = kLegCount;
    bool started_ = false, sawLoading_ = false, floor_ = false, settle_ = false;
    const FloorStep* steps_ = kFloorSteps;
    int step_ = -1, stepCount_ = kFloorStepCount;
    double wait_ = 0;
    double t_ = 0;
    float arrivalZ_ = 0, theta0_ = 0;
};

}  // namespace prof
