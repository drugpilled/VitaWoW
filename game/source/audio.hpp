// audio.hpp — sound on the 3DS (NDSP): event sounds, zone music, ambience. The files come from w3dconv --sound
// (sdmc:/3ds/w3dproto/sound/); without them the built-in synthesized blips play for the interface events.
// 7.24: the DSP firmware is OpenDSP, linked into the app (no dspfirm.cdc dump); the old ndsp / dspfirm.cdc path is a
// fallback for a setup where OpenDSP cannot start.
#pragma once
#include <cstdint>

namespace audio {

bool init(const char* soundDir);                    // false: no DSP firmware (silent)
void shutdown();
void play(const char* event);                       // "click", "open", "coin", "levelup", ... (audio_core.cpp)
// Issue #148: an event sound at a world position (another unit's shot / bow draw), spatialized like a world sound.
void playEventAt(const char* event, float x, float y, float z, float gain = 1.0f);
void setVolumes(int music, int sfx, int ambience);  // 0..10 each
// Where the player is (the zone picks music and ambience); inWorld false fades both out (login, loading).
// musicArea overrides the terrain area for cities whose elevation differs from the terrain.
void setPlace(uint32_t map, float x, float y, bool inWorld, uint32_t musicArea = 0);
// World sounds (world.w3ds, by SoundEntries id): positioned against the listener (our character, the camera's
// facing). self: our own sound, centred. tag: a precast loop that stopTag(tag) ends early.
// ambience: the weather loop - the Ambience volume instead of Effects. A playing
// voice's mix follows its slider live, and a loop starts even muted (silent until
// unmuted) rather than never starting.
void setListener(float x, float y, float z, float yaw);
void playAt(uint32_t sound, float x, float y, float z, bool self, uint64_t tag = 0, float gain = 1.0f,
            uint32_t loopMs = 0, uint32_t fadeMs = 0, bool ambience = false);   // fadeMs: ramp this voice in over that long
void stopTag(uint64_t tag, uint32_t fadeMs = 0);        // fadeMs: ramp it out over that long, then stop it
const char* soundsTxt();                            // sounds.txt next to world.w3ds (for SoundWorld::load)
const char* status();                               // one line for the debug page
uint32_t area();                                    // the area id the player is in (0 unknown)
// 7.04: an intro cinematic's narration (a file of sound/music/, from cinematics.txt) on the music voice, at once and once,
// at the louder of the music / effects volumes (both muted: silent);
// nullptr / "" stops it (the zone music comes back). cinematicSoundDone: it played out (or none is playing).
void playCinematic(const char* musicFile, int volume100 = 100);
bool cinematicSoundDone();

// Stage 6 (perf log): where the sound's memory and time go.
struct Stats {
    bool on = false;
    int core = -1;                                  // the sound thread's core (-1: none)
    uint32_t sfxBytes = 0, streamBytes = 0;         // event sounds, the music / ambience wave buffers (linear)
    uint32_t cacheBytes = 0, cacheClips = 0;        // decoded world sounds (linear, LRU up to 3 MB)
    uint32_t cacheMisses = 0, cacheFails = 0;       // decodes (cumulative), decodes that found no memory / no room
    uint32_t worldPlaying = 0;                      // world-sound channels playing now (of 16)
    uint32_t busyUs = 0;                            // the sound thread's time in its loop (cumulative, wraps)
    uint32_t requests = 0, requestsDropped = 0;     // sound requests (cumulative), dropped because the queue was full
};
void stats(Stats* out);

}  // namespace audio
