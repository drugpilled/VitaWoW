// profiler.hpp - `.dbg profiler test`: a look around and a scripted flight in Goldshire and four cities while every frame is measured
// (profiler_core.hpp has the statistics and the tour; this file joins them to the main loop and the perf log). The report goes
// into perf_events.txt as "PROFILE ..." lines - the run's one log. Auto-detail is off while it runs, so the full detail is measured.
#pragma once
#include <cstdint>

struct FrameCounters;

namespace prof {

bool active();                 // a run is on
bool flying();                 // ... and the character is in its flight (through walls: not a camera a player has)
bool off(uint32_t part);        // the floor test has this part of the frame switched off (prof::Off, profiler_core.hpp)
void request(const char* settings, bool fast = false, int test = 0, int part = 0);   // Tour::start   // start (the settings line is logged first); offline only
void stop();                   // end the run early (the report of the stage so far is written)

// the main loop, once a frame (before the movement): the character's place and what the loading screen says; what to do about it
struct Steer {
    bool look = false;         // stand still and look along heading with the player's own camera
    bool fly = false;          // fly along heading at speed to height z (the main loop moves the character)
    float heading = 0, speed = 0, z = 0;
    const char* chat = nullptr;   // a place to teleport to: send ".dbg tele <chat>"
    bool finished = false;     // the run is over this frame
};
Steer update(double dt, bool loading, const float pos[3], bool groundOk, float groundZ, uint32_t legMask);

// perf::endFrame, once a frame
void onFrame(float totalMs, float waitMs, const float phaseMs[], int phases, const FrameCounters& fc);

}  // namespace prof
