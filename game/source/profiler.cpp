// profiler.cpp - see profiler.hpp.
#include "profiler.hpp"

#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

#include "perflog.hpp"
#include "profiler_core.hpp"
#include "world.h"

extern "C" void compatGlStats(uint32_t* draws, uint32_t* tris, uint32_t* programSwitches, uint32_t* uniformCalls, uint32_t* bufferViews,
                              uint32_t* bufferUploads, uint64_t* bufferUploadBytes, uint32_t* texBindCalls, double* drawMs, double* viewMs, double* texMs, double* driverMs);
extern "C" void compatGlTiming(int on);
extern "C" uint32_t compatGlTimerCalls();
extern "C" uint32_t compatCleanViewHits();
extern "C" double compatGlTimerCostUs();

extern "C" void compatFloorTest(int noDraws, int noPixels, int timeGpu);
extern "C" float compatGpuMs();
extern "C" void compatReplayStart();
extern "C" int compatReplayText(char* out, int size);

extern "C" void compatDrawThread(int* on, double* busyMs, double* waitedMs);
extern "C" bool compatDirect(int on, uint32_t* direct, uint32_t* kinds, uint32_t* refused);

namespace prof {
namespace {
double g_drawBusy = 0, g_drawWaited = 0;
Tour g_tour;
Stats g_stats;
bool g_fast = false;           // the GL layer's split timers off
double g_timerCostUs = 0;      // what one clock read costs
uint32_t g_timerCalls = 0;
uint32_t stageHits = 0, stageViews = 0;
bool g_on = false, g_flying = false, g_floor = false;
uint32_t g_off = 0, g_floorOff = 0;   // now; of the measured step
std::string g_floorLabel;      // the measured step (empty: none)
std::string g_floorSums;       // the lines of the whole run, once more at its end
double g_floorWork = 0, g_floorGpu = 0;
int g_floorN = 0;
float g_pos[3] = {0, 0, 0};
std::chrono::steady_clock::time_point g_stageT0;
struct Gl { uint32_t draws = 0, tris = 0, prog = 0, uni = 0, views = 0, ups = 0, binds = 0; uint64_t bytes = 0; double ms = 0, viewMs = 0, texMs = 0, driverMs = 0; } g_gl;

void readGl(Gl* g) { compatGlStats(&g->draws, &g->tris, &g->prog, &g->uni, &g->views, &g->ups, &g->bytes, &g->binds, &g->ms, &g->viewMs, &g->texMs, &g->driverMs); }

void setOff(uint32_t off) {
    if (off == g_off) return;
    g_off = off;
    compatFloorTest((off & kOffDraws) != 0, (off & kOffPixels) != 0, (off & kGpuTimed) != 0);
}

void flushFloor() {
    if (!g_floorLabel.empty() && g_floorN) {
        char b[480];
        int n = 0;
        if (g_floorOff & kReplay) {   // (its frames stood still while it measured: their own times say nothing)
            n = snprintf(b, sizeof b, "FLOOR %s: ", g_floorLabel.c_str());
            if (!compatReplayText(b + n, (int)sizeof b - n)) snprintf(b + n, sizeof b - (size_t)n, "not finished");
        } else n = snprintf(b, sizeof b, "FLOOR %s: work %.1f ms a frame", g_floorLabel.c_str(), g_floorWork / g_floorN);
        if (g_floorOff & kGpuTimed) snprintf(b + n, sizeof b - (size_t)n, ", graphics chip %.1f ms (the work includes waiting for it)", g_floorGpu / g_floorN);
        perf::event("%s", b);
        g_floorSums += std::string(b) + "\n";
    }
    g_floorLabel.clear();
    g_floorWork = g_floorGpu = 0;
    g_floorN = 0;
}

void endFloor() {
    flushFloor();
    setOff(0);
    if (g_floor) {
        perf::event("FLOOR SUMMARY (all places):");
        for (size_t a = 0, e; (e = g_floorSums.find('\n', a)) != std::string::npos; a = e + 1) perf::event("%s", g_floorSums.substr(a, e - a).c_str());
    }
    g_floorSums.clear();
    g_floor = false;
}

void flushStage() {
    if (!g_stats.on()) return;
    g_stats.setWall(std::chrono::duration<double>(std::chrono::steady_clock::now() - g_stageT0).count());
    for (const std::string& l : g_stats.finish(perf::phaseName)) perf::event("%s", l.c_str());
    const uint32_t hits = compatCleanViewHits() - stageHits;
    const uint32_t views = g_gl.views - stageViews;
    perf::event("PROFILE   clean buffer views: %u / %u (%.1f%%) bypassed lookup and lock",
                (unsigned)hits, (unsigned)views, views ? 100.0 * hits / views : 0.0);
    uint32_t direct = 0, kinds = 0, refused = 0;
    static uint32_t directSeen = 0;
    const bool on = compatDirect(-1, &direct, &kinds, &refused);
    perf::event("PROFILE   drawn straight on the graphics chip (%s): %u draws since the last such line; %u kinds of draw known, %u of them left to the GL library",
                on ? "on" : "off", (unsigned)(direct - directSeen), (unsigned)kinds, (unsigned)refused);
    directSeen = direct;
}
}  // namespace

bool active() { return g_on; }
bool flying() { return g_on && g_flying; }
bool off(uint32_t part) { return (g_off & part) != 0; }

void request(const char* settings, bool fast, int test, int part) {
    if (g_on) return;
    g_on = true;
    perf::setEnabled(true);
    g_floor = test != 0;
    if (test == 3) perf::event("PROFILER RUN START (`.dbg profiler gpu`): the graphics chip's time with one kind of drawing left out in turn; the FLOOR lines are the result");
    else if (test == 2) perf::event("PROFILER RUN START (`.dbg profiler replay`): one frame of each place drawn again without the game; the FLOOR lines are the result");
    else if (test == 1) perf::event("PROFILER RUN START (`.dbg profiler floor`): standing in each place with parts of the frame switched off in turn; the FLOOR lines are the result");
    else perf::event("PROFILER RUN START (`.dbg profiler test`): cities, open country, a cave and a dungeon, each a look around on foot, then a flight at %.0f yd/s; auto-detail off", (double)kTourSpeed);
    perf::event("PROFILER settings: %s", settings ? settings : "");
    g_fast = fast;
    if (fast) perf::event("PROFILER fast mode: the GL layer's split timers are off (their clock reads cost frame time); the frame numbers are the true ones");
    else g_timerCostUs = compatGlTimerCostUs();
    if (!fast) perf::event("PROFILER the GL timers: one clock read costs %.2f us", g_timerCostUs);
    compatGlTiming(fast ? 0 : 1);
    readGl(&g_gl);
    { int on = 0; compatDrawThread(&on, &g_drawBusy, &g_drawWaited); }
    g_timerCalls = compatGlTimerCalls();
    g_stats = Stats();
    g_tour.start(test, part);
}

void stop() {
    if (!g_on) return;
    flushStage();
    endFloor();
    g_stats = Stats();
    g_tour.stop();
    g_on = false;
    compatGlTiming(0);
    perf::event("PROFILER RUN STOPPED");
}

Steer update(double dt, bool loading, const float pos[3], bool groundOk, float groundZ, uint32_t legMask) {
    Steer s;
    if (!g_on) return s;
    memcpy(g_pos, pos, sizeof g_pos);
    Tour::In in;
    in.loading = loading;
    in.x = pos[0]; in.y = pos[1]; in.z = pos[2];
    in.groundOk = groundOk; in.groundZ = groundZ;
    in.legMask = legMask;
    const Tour::Out o = g_tour.update(dt, in);
    if (!o.note.empty()) perf::event("PROFILER %s", o.note.c_str());
    if (o.stageBegan) {
        flushStage();
        flushFloor();
        readGl(&g_gl);   // (a stage that is not measured lies in between: its draws are not this one's)
        stageHits = compatCleanViewHits(); stageViews = g_gl.views;
        if (o.settling) g_stats = Stats();   // (not measured: textures and models are still coming or going)
        else g_stats.begin(o.stageLabel, o.stageMap);
        if (g_floor && !o.settling && o.look) { g_floorLabel = o.stageLabel.substr(6); g_floorOff = o.off; if (o.off & kReplay) compatReplayStart(); }   // (without "floor ")
        g_stageT0 = std::chrono::steady_clock::now();
        perf::event("PROFILER stage: %s", o.stageLabel.c_str());
    }
    setOff(o.off);
    s.chat = o.chat;
    g_flying = o.fly;
    if (o.look) { s.look = true; s.heading = o.heading; }
    if (o.fly) { s.fly = true; s.heading = o.heading; s.speed = o.speed; s.z = o.z; }
    if (o.finished) {
        flushStage();
        endFloor();
        g_stats = Stats();
        g_on = false;
        compatGlTiming(0);
        s.finished = true;
        perf::event("PROFILER RUN DONE: this log has the report (the PROFILE lines)");
    }
    return s;
}

void onFrame(float totalMs, float waitMs, const float phaseMs[], int phases, const FrameCounters& fc) {
    if (!g_on || !g_stats.on()) return;
    if (!g_floorLabel.empty()) { g_floorWork += totalMs - waitMs; g_floorGpu += compatGpuMs(); ++g_floorN; }
    Sample s;
    s.totalMs = totalMs;
    s.waitMs = waitMs;
    for (int p = 0; p < phases && p < kPh; ++p) s.phaseMs[p] = phaseMs[p];
    s.farPoseHits = fc.farPoseHits; s.planBuilds = fc.planBuilds;
    s.joinedDraws = fc.joinedDraws; s.emptyPasses = fc.emptyPasses;
    s.cityCommands = fc.cityCommands;
    s.boneSlotsSaved = fc.boneSlotsSaved; s.attachmentTransforms = fc.attachmentTransforms;
    s.groundThreaded = fc.groundThreaded;
    s.groundWorkerMs = fc.groundWorkerMs; s.groundWaitMs = fc.groundWaitMs;
    s.poseMs = fc.poseMs; s.poseWaitMs = fc.poseWaitMs;
    s.draws = fc.drawCalls; s.tris = fc.tris; s.texBinds = fc.texBinds; s.instances = fc.visibleInstances; s.creatures = fc.creatures;
    s.buildings = fc.buildings;
    Gl now;
    readGl(&now);
    s.glDraws = now.draws - g_gl.draws; s.glTris = now.tris - g_gl.tris; s.progSwitches = now.prog - g_gl.prog;
    s.uniformCalls = now.uni - g_gl.uni; s.bufViews = now.views - g_gl.views; s.bufUploads = now.ups - g_gl.ups;
    s.texBindCalls = now.binds - g_gl.binds; s.bufUploadBytes = now.bytes - g_gl.bytes; s.glDrawMs = (float)(now.ms - g_gl.ms);
    s.glViewMs = (float)(now.viewMs - g_gl.viewMs); s.glTexMs = (float)(now.texMs - g_gl.texMs); s.glDriverMs = (float)(now.driverMs - g_gl.driverMs);
    for (int k = 0; k < 9 && k < FrameCounters::kPasses; ++k) { s.passMs[k] = (float)fc.passMs[k]; s.passDraws[k] = fc.passDraws[k]; }
    {
        const uint32_t tc = compatGlTimerCalls();
        s.glTimerMs = (float)((tc - g_timerCalls) * g_timerCostUs / 1000.0);
        g_timerCalls = tc;
    }
    g_gl = now;
    {
        int on = 0;
        double busy = 0, waited = 0;
        compatDrawThread(&on, &busy, &waited);
        s.drawThread = on == 1;
        s.drawBusyMs = busy - g_drawBusy; s.drawWaitMs = waited - g_drawWaited;
        g_drawBusy = busy; g_drawWaited = waited;
    }
    const StreamStats& st = streamerStats();
    s.streamUpdMs = (float)st.updateMsLastFrame; s.streamUploadMs = (float)st.uploadMsLastFrame; s.streamUploads = (uint32_t)st.uploadsLastFrame;
    s.x = g_pos[0]; s.y = g_pos[1]; s.z = g_pos[2];
    g_stats.add(s);
}

}  // namespace prof
