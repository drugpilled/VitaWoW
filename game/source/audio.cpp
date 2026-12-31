// audio.cpp — the NDSP half of the sound (audio_core.cpp is the platform-free half).
// Channels: 0 music (mono / stereo stream), 1 ambience (mono stream), 2..7 event sounds (PCM16 from sfx.w3ds,
// kept in linear memory). A thread (core 2 on New 3DS, next to the streamer) decodes the streams into four wave
// buffers per channel, fades between tracks and follows the zone the main thread reports.
#include "audio.hpp"

#include <3ds.h>
#if defined(W3D_COMPAT)
// WoWVita: the platform's software mixer stands behind ndsp (platform/src/ndsp.cpp); there is no 3DS DSP to load
static inline Result opendspInit(void) { return -1; }   // -> the plain ndspInit path below
static inline void opendspExit(void) {}
#else
#include <opendsp.h>
#endif

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <random>
#include <string>
#include <unordered_map>

#include "audio_core.hpp"
#include "w3d_sound.h"

namespace audio {

namespace {
constexpr int kMusicCh = 0, kAmbCh = 1, kSfxCh0 = 2, kSfxChN = 8, kWorldCh0 = 8, kWorldChN = 24;   // 24 DSP channels: 2 music/ambience, 6 sfx [2,8), 16 world [8,24)
constexpr size_t kWorldCacheBytes = 3u << 20;   // decoded world sounds kept in linear memory
constexpr int kBufs = 4, kBufFrames = 4096;

struct Voice {
    int ch = 0;
    snd::Stream s;
    std::string playing, wanted;
    int16_t* mem = nullptr;           // kBufs * kBufFrames * 2 (stereo) samples, linear memory
    ndspWaveBuf wb[kBufs];
    float vol = 0, gain = 1;          // fade 0..1 and the sound's own volume
    bool started = false, ended = false, loop = false;
};

bool g_ok = false;
bool g_opendsp = false;
#if defined(W3D_COMPAT)
const char* const kNdspName = "Vita";
#else
const char* const kNdspName = "dspfirm";
#endif   // 7.24: OpenDSP's embedded firmware; false = the old dspfirm.cdc fallback
uint64_t g_t0 = 0;
Thread g_thread = nullptr;
std::atomic<bool> g_quit{false};
LightLock g_lock;
snd::SfxBank g_sfx;
snd::MusicTable g_music;
snd::Director g_dir;
Voice g_voice[2];
int g_nextSfx = kSfxCh0;
// set by the main thread (under g_lock)
uint32_t g_map = 0;
uint32_t g_musicArea = 0;
float g_x = 0, g_y = 0;
bool g_inWorld = false;
float g_musicVol = 0.6f, g_sfxVol = 0.8f, g_ambVol = 0.5f;
// 7.04: an intro cinematic's narration on the music voice (under g_lock): the file (music/), its volume, a new one asked for,
// the last one played out
std::string g_cine;
float g_cineVol = 1.0f;
bool g_cineNew = false, g_cineDone = false;
uint32_t g_area = 0;
char g_status[128] = "sound: off";
std::string g_soundsTxt;
// world sounds
snd::WorldBank g_world;
struct Req { uint32_t sound; float x, y, z; bool self, stop; uint64_t tag; float gain; uint32_t loopMs; uint32_t fadeMs; bool ambience; };
Req g_reqs[64];
int g_reqHead = 0, g_reqTail = 0;
float g_lx = 0, g_ly = 0, g_lz = 0, g_lyaw = 0;
LightEvent g_wake;
struct Cached { int16_t* pcm = nullptr; uint32_t samples = 0, rate = 0, lastUse = 0; float volume = 1; };
std::unordered_map<uint32_t, Cached> g_cache;   // (id << 3 | variant) -> samples
size_t g_cacheBytes = 0;
struct WorldVoice {   // endMs: a looping precast's last moment; the fade fields ramp the mix (the weather crossfade)
    uint32_t key = 0; uint64_t tag = 0; uint32_t startMs = 0, endMs = 0; ndspWaveBuf wb;
    float baseL = 0, baseR = 0;                  // the mix before its slider: position, clip volume, gain
    bool ambience = false;                       // its slider: Ambience (weather), else Effects
    bool active = false;                         // started and not yet stopped / played out (the thread re-mixes it)
    float fadeVol = 1, fadeFrom = 1, fadeTo = 1; // where the ramp is, and its ends (fadeTo 0: stop at the end)
    uint32_t fadeStartMs = 0, fadeMs = 0;        // fadeMs 0: no ramp running
};
WorldVoice g_wv[kWorldChN - kWorldCh0];
// stage 6 (perf log)
int g_core = -1;
std::atomic<uint32_t> g_misses{0}, g_fails{0}, g_busyUs{0}, g_requests{0}, g_dropped{0};
std::minstd_rand g_rng(7);
uint32_t g_worldPlayed = 0;

bool keyPlaying(uint32_t key) {
    for (int i = 0; i < kWorldChN - kWorldCh0; ++i)
        if (g_wv[i].key == key && ndspChnIsPlaying(kWorldCh0 + i)) return true;
    return false;
}

const Cached* cached(uint32_t id, int k, uint32_t now) {
    const uint32_t key = id << 3 | (uint32_t)k;
    auto it = g_cache.find(key);
    if (it != g_cache.end()) { it->second.lastUse = now; return &it->second; }
    const snd::WorldClip* c = g_world.clip(id, k);
    if (!c) return nullptr;
    const size_t bytes = ((size_t)c->samples + kW3dImaBlock) * 2;
    while (g_cacheBytes + bytes > kWorldCacheBytes && !g_cache.empty()) {   // the least recently used, not playing
        auto victim = g_cache.end();
        for (auto i = g_cache.begin(); i != g_cache.end(); ++i)
            if (!keyPlaying(i->first) && (victim == g_cache.end() || i->second.lastUse < victim->second.lastUse)) victim = i;
        if (victim == g_cache.end()) { ++g_fails; return nullptr; }
        linearFree(victim->second.pcm);
        g_cacheBytes -= ((size_t)victim->second.samples + kW3dImaBlock) * 2;
        g_cache.erase(victim);
    }
    Cached e;
    ++g_misses;
    e.pcm = (int16_t*)linearAlloc(bytes);
    if (!e.pcm) { ++g_fails; return nullptr; }
    if (!g_world.decode(*c, e.pcm)) { linearFree(e.pcm); return nullptr; }
    DSP_FlushDataCache(e.pcm, c->samples * 2);
    e.samples = c->samples;
    e.rate = c->rate;
    e.volume = c->volume;
    e.lastUse = now;
    g_cacheBytes += bytes;
    return &(g_cache[key] = e);
}

void runRequest(const Req& r, uint32_t now, float sfxVol, float ambVol) {
    if (r.stop) {
        for (int i = 0; i < kWorldChN - kWorldCh0; ++i) {
            WorldVoice& v = g_wv[i];
            if (v.tag != r.tag || !r.tag) continue;
            if (r.fadeMs && ndspChnIsPlaying(kWorldCh0 + i)) {   // ramp out from wherever it is, then stop (the thread ends it)
                v.fadeFrom = v.fadeVol;
                v.fadeTo = 0;
                v.fadeStartMs = now;
                v.fadeMs = r.fadeMs;
            } else {
                ndspChnWaveBufClear(kWorldCh0 + i);
                v.tag = 0; v.endMs = 0; v.fadeMs = 0; v.fadeVol = 1; v.active = false;
            }
        }
        return;
    }
    const int n = g_world.variants(r.sound);
    const float vol = snd::worldVolume(r.ambience, sfxVol, ambVol);
    // A loop starts even at zero volume (silent, re-mixed live): weather begun while
    // Ambience was muted must come in on unmute, not stay unstarted until it changes.
    if (!n || !snd::worldVoiceStarts(r.loopMs != 0, vol)) return;
    const snd::WorldClip* wc = g_world.clip(r.sound, 0);
    float l = 0.7f, rr = 0.7f;
    if (!r.self && !snd::spatialize(r.x, r.y, g_lx, g_ly, g_lyaw, wc->minDist, wc->cutoff, &l, &rr)) return;
    const int k = (int)(g_rng() % (uint32_t)n);
    const Cached* c = cached(r.sound, k, now);
    if (!c) return;
    int slot = -1;   // a free channel, else the one playing longest - a tagged loop (precast, weather,
                     // one still fading out) is stolen only when every channel holds one, or it would never come back
    for (int i = 0; i < kWorldChN - kWorldCh0 && slot < 0; ++i)
        if (!ndspChnIsPlaying(kWorldCh0 + i)) slot = i;
    if (slot < 0) {
        slot = -1;
        for (int i = 0; i < kWorldChN - kWorldCh0; ++i)
            if (!g_wv[i].tag && (slot < 0 || g_wv[i].startMs < g_wv[slot].startMs)) slot = i;
        if (slot < 0) {
            slot = 0;
            for (int i = 1; i < kWorldChN - kWorldCh0; ++i)
                if (g_wv[i].startMs < g_wv[slot].startMs) slot = i;
        }
    }
    const int ch = kWorldCh0 + slot;
    WorldVoice& v = g_wv[slot];
    ndspChnWaveBufClear(ch);
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, (float)c->rate);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    const float g = c->volume * r.gain;   // no slider baked in: the thread re-mixes from it live
    v.baseL = l * g;
    v.baseR = rr * g;
    v.ambience = r.ambience;
    v.active = true;
    v.fadeVol = r.fadeMs ? 0.0f : 1.0f;   // a faded start begins silent and ramps in (the thread steers it)
    v.fadeFrom = v.fadeVol;
    v.fadeTo = 1.0f;
    v.fadeStartMs = now;
    v.fadeMs = r.fadeMs;
    float mix[12] = {};
    mix[0] = v.baseL * vol * v.fadeVol;
    mix[1] = v.baseR * vol * v.fadeVol;
    ndspChnSetMix(ch, mix);
    memset(&v.wb, 0, sizeof v.wb);
    v.wb.data_vaddr = c->pcm;
    v.wb.nsamples = c->samples;
    v.key = r.sound << 3 | (uint32_t)k;
    v.tag = r.tag;
    v.startMs = now;
    v.endMs = 0;
    // a cast sound shorter than the cast repeats until SPELL_GO / failure stops it (the safety end: cast time + 0.8 s);
    // loopMs 0xFFFFFFFF is the weather: loop whatever the clip length, until stopTag, with no safety end
    if (r.tag && r.loopMs == 0xFFFFFFFFu) {
        v.wb.looping = true;
        v.endMs = 0;
    } else if (r.tag && r.loopMs && (uint64_t)c->samples * 1000 < (uint64_t)c->rate * r.loopMs) {
        v.wb.looping = true;
        v.endMs = now + r.loopMs + 800;
    }
    ndspChnWaveBufAdd(ch, &v.wb);
    ++g_worldPlayed;
}

// sdmc:/3ds/w3dproto/log_music.txt (stage 5.43): when a music track starts, ends or is cut, how long it played and why -
// so that "the music ends too fast" can be told apart (end of file / decoder gave up / the zone changed / fade out).
void logMusic(const char* what, const Voice& v, const std::string& other = std::string()) {
    static int lines = 0;
    if (v.ch != kMusicCh || lines >= 300) return;
    FILE* f = fopen("sdmc:/3ds/w3dproto/log_music.txt", lines ? "ab" : "wb");
    if (!f) return;
    ++lines;
    const std::string& path = v.playing.empty() ? other : v.playing;
    const size_t slash = path.find_last_of('/');
    fprintf(f, "%8u ms  %-6s %s  played %.1f s  end=%d  vol %.2f\n", (unsigned)osGetTime() - (unsigned)g_t0, what,
            slash == std::string::npos ? path.c_str() : path.c_str() + slash + 1,
            v.s.rate() ? (double)v.s.framesRead() / v.s.rate() : 0.0, v.s.endReason(), v.vol);
    fclose(f);
}

void setMix(int ch, float v) {
    float mix[12] = {};
    mix[0] = mix[1] = v;
    ndspChnSetMix(ch, mix);
}

void stopVoice(Voice& v) {
    if (v.started) logMusic(v.ended ? "ended" : "cut", v);
    ndspChnWaveBufClear(v.ch);
    v.s.close();
    v.playing.clear();
    v.started = false;
    for (ndspWaveBuf& w : v.wb) w.status = NDSP_WBUF_FREE;
}

bool startVoice(Voice& v, const std::string& path) {
    stopVoice(v);
    if (path.empty() || !v.s.open(path)) return false;
    v.playing = path;
    ndspChnReset(v.ch);
    ndspChnSetInterp(v.ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(v.ch, (float)v.s.rate());
    ndspChnSetFormat(v.ch, v.s.channels() == 2 ? NDSP_FORMAT_STEREO_PCM16 : NDSP_FORMAT_MONO_PCM16);
    v.started = true;
    v.ended = false;
    logMusic("start", v);
    return true;
}

// Refills the free wave buffers; false when the stream ran out and nothing is queued any more.
bool feed(Voice& v) {
    if (!v.started) return false;
    bool queued = false;
    for (int i = 0; i < kBufs; ++i) {
        ndspWaveBuf& w = v.wb[i];
        if (w.status == NDSP_WBUF_QUEUED || w.status == NDSP_WBUF_PLAYING) { queued = true; continue; }
        if (v.ended) continue;
        int16_t* buf = v.mem + (size_t)i * kBufFrames * 2;
        int got = v.s.read(buf, kBufFrames);
        if (got < kBufFrames && v.loop && v.s.rewind()) got += v.s.read(buf + (size_t)got * v.s.channels(), kBufFrames - got);
        if (got <= 0) { v.ended = true; continue; }
        memset(&w, 0, sizeof w);
        w.data_pcm16 = buf;
        w.nsamples = (u32)got;
        DSP_FlushDataCache(buf, (u32)got * v.s.channels() * 2);
        ndspChnWaveBufAdd(v.ch, &w);
        queued = true;
    }
    return queued;
}

// Fades the voice toward its wanted file: out, switch, in.
void steer(Voice& v, float target, float dt) {
    const bool switching = v.wanted != v.playing;
    const float goal = switching ? 0.0f : target;
    const float speed = switching ? 1.0f / 1.5f : 1.0f / 2.5f;   // 1.5 s out, 2.5 s in
    if (v.vol < goal) v.vol = std::min(goal, v.vol + speed * dt);
    else v.vol = std::max(goal, v.vol - speed * dt);
    if (switching && (v.vol <= 0.001f || !v.started)) {
        v.vol = 0;
        if (!v.wanted.empty()) startVoice(v, v.wanted);
        else stopVoice(v);
        v.playing = v.wanted;   // a file that fails to open is not retried every frame
    }
    if (v.started) setMix(v.ch, v.vol * v.gain);
}

void threadMain(void*) {
    uint64_t last = osGetTime();
    while (!g_quit) {
        const uint64_t nowT = osGetTime();
        const float dt = std::min(0.2f, (nowT - last) / 1000.0f);
        last = nowT;
        const uint32_t now = (uint32_t)nowT;
        const u64 busy0 = svcGetSystemTick();
        LightLock_Lock(&g_lock);
        const uint32_t map = g_map;
        const uint32_t musicArea = g_musicArea;
        const float x = g_x, y = g_y, mv = g_musicVol, av = g_ambVol;
        const bool inWorld = g_inWorld;
        const float sfxVol = g_sfxVol;
        const std::string cine = g_cine;
        const float cineVol = g_cineVol;
        const bool cineNew = g_cineNew;
        g_cineNew = false;
        Req batch[64];
        int nb = 0;
        while (g_reqHead != g_reqTail) {
            batch[nb++] = g_reqs[g_reqTail];
            g_reqTail = (g_reqTail + 1) % 64;
        }
        LightLock_Unlock(&g_lock);
        for (int i = 0; i < nb; ++i) runRequest(batch[i], now, sfxVol, av);
        for (int i = 0; i < kWorldChN - kWorldCh0; ++i) {   // a looping precast whose stop never came; the voice fades
            WorldVoice& v = g_wv[i];
            if (v.endMs && (int32_t)(now - v.endMs) >= 0) { ndspChnWaveBufClear(kWorldCh0 + i); v.endMs = 0; v.tag = 0; v.fadeMs = 0; v.active = false; }
            if (!v.active) continue;
            if (!v.fadeMs && !ndspChnIsPlaying(kWorldCh0 + i)) { v.active = false; continue; }   // played out
            if (v.fadeMs) {
                const float f = std::min(1.0f, std::max(0.0f, (float)(int32_t)(now - v.fadeStartMs) / (float)v.fadeMs));
                v.fadeVol = v.fadeFrom + (v.fadeTo - v.fadeFrom) * f;
                if (f >= 1.0f) {
                    v.fadeMs = 0;
                    if (v.fadeTo <= 0.0f) { ndspChnWaveBufClear(kWorldCh0 + i); v.tag = 0; v.endMs = 0; v.fadeVol = 1; v.active = false; continue; }
                }
            }
            // The slider, live: a loop begun muted sounds on unmute, and moving
            // Ambience / Effects re-mixes what is already playing (the weather).
            const float vol = snd::worldVolume(v.ambience, sfxVol, av);
            float mix[12] = {};
            mix[0] = v.baseL * vol * v.fadeVol;
            mix[1] = v.baseR * vol * v.fadeVol;
            ndspChnSetMix(kWorldCh0 + i, mix);
        }
        if (g_music.loaded()) {
            const time_t t = time(nullptr);
            const struct tm* lt = localtime(&t);
            const bool night = lt && (lt->tm_hour < 6 || lt->tm_hour >= 21);
            const uint32_t area = inWorld ? g_music.areaAt(map, x, y) : 0;
            g_area = area;
            g_dir.update(g_music, area, night, now, inWorld ? musicArea : 0);
            Voice& m = g_voice[0];
            Voice& a = g_voice[1];
            m.wanted = inWorld ? g_dir.music() : std::string();   // muted (mv 0) keeps playing at gain 0: unmute resumes, not restarts
            if (!cine.empty()) {   // 7.04: a cinematic's narration: at once (no fade), once, at the louder slider (below)
                if (cineNew) { stopVoice(m); m.playing.clear(); }
                m.wanted = g_music.path(cine);
            }
            a.wanted = inWorld ? g_dir.ambience() : std::string();   // as music: mute is gain 0, the loop keeps its place
            m.gain = mv * g_dir.musicVolume();
            if (!inWorld && g_music.glue()) {   // the login / character screens: their theme, looping (gain 0 while muted, as above)
                const snd::SoundSet* gs = g_music.glue();
                m.wanted = m.playing.find("/music/glue_") != std::string::npos ? m.playing : g_music.path(gs->files[0]);
                m.gain = mv * gs->volume;
            }
            m.loop = !inWorld && cine.empty();
            if (!cine.empty()) m.gain = snd::narrationGain(mv, sfxVol, cineVol);   // no floor: both muted, narration silent
            a.gain = av * g_dir.ambienceVolume();
            steer(m, 1, dt);
            if (!cine.empty() && m.started && m.playing == m.wanted && m.vol < 1.0f) { m.vol = 1.0f; setMix(m.ch, m.gain); }
            steer(a, 1, dt);
            if (!cine.empty()) {
                if (!feed(m) && m.started && m.ended) {   // the narration is over
                    stopVoice(m);
                    m.playing.clear();
                    LightLock_Lock(&g_lock);
                    if (g_cine == cine) { g_cine.clear(); g_cineDone = true; }
                    LightLock_Unlock(&g_lock);
                }
            } else if (!feed(m) && m.started && m.ended) {   // the track is over: a pause, then another one
                stopVoice(m);
                g_dir.musicEnded(now);
                m.wanted = m.playing = g_dir.music();
            }
            feed(a);
        }
        g_busyUs += (uint32_t)((svcGetSystemTick() - busy0) * 1000000ull / SYSCLOCK_ARM11);
        LightEvent_WaitTimeout(&g_wake, 15 * 1000000LL);   // a sound request wakes it at once
    }
}
}  // namespace

bool init(const char* soundDir) {
    g_t0 = osGetTime();
    // 7.24: OpenDSP links an open-source DSP firmware into the app: no dspfirm.cdc dump is needed. If it cannot start
    // (an unusual CFW / hardware), fall back to libctru's ndsp and the user's own dspfirm.cdc as before.
    if (R_FAILED(opendspInit())) {
        if (R_FAILED(ndspInit())) {
            snprintf(g_status, sizeof g_status, "sound: off (OpenDSP could not start and no dspfirm.cdc)");
            return false;
        }
        g_opendsp = false;
    } else {
        g_opendsp = true;
    }
    g_ok = true;
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    LightLock_Init(&g_lock);
    LightEvent_Init(&g_wake, RESET_ONESHOT);
    std::string dir = soundDir;
    g_world.load((dir + "/world.w3ds").c_str());
    g_soundsTxt = dir + "/sounds.txt";
    const bool pack = g_sfx.load((dir + "/sfx.w3ds").c_str(), [](size_t n) { return linearAlloc(n); }, linearFree);
    if (!pack) g_sfx.synthesize([](size_t n) { return linearAlloc(n); }, linearFree);
    else g_sfx.synthesizeMissing([](size_t n) { return linearAlloc(n); }, linearFree);   // 6.39: no event stays silent
    DSP_FlushDataCache(nullptr, 0);
    const bool music = g_music.load(soundDir);
    for (int i = 0; i < 2; ++i) {
        g_voice[i].ch = i == 0 ? kMusicCh : kAmbCh;
        g_voice[i].loop = i == 1;
        g_voice[i].mem = (int16_t*)linearAlloc((size_t)kBufs * kBufFrames * 2 * sizeof(int16_t));
    }
    snprintf(g_status, sizeof g_status, "sound: %s %u, world %u, music %s [%s]", pack ? "sfx" : "built-in", (unsigned)g_sfx.count(),
             (unsigned)g_world.count(), music ? "on" : "none", g_opendsp ? "OpenDSP" : kNdspName);
    if (g_voice[0].mem && g_voice[1].mem) {
        s32 prio = 0x30;
        svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
        bool n3ds = false;
        APT_CheckNew3DS(&n3ds);
        if (n3ds) g_thread = threadCreate(threadMain, nullptr, 48 * 1024, prio - 2, 2, false);
        if (g_thread) g_core = 2;
        if (!g_thread && R_SUCCEEDED(APT_SetAppCpuTimeLimit(30))) { g_thread = threadCreate(threadMain, nullptr, 48 * 1024, prio - 2, 1, false); if (g_thread) g_core = 1; }
        if (!g_thread) { g_thread = threadCreate(threadMain, nullptr, 48 * 1024, prio - 1, 0, false); if (g_thread) g_core = 0; }
    }
    return true;
}

void shutdown() {
    if (!g_ok) return;
    if (g_thread) {
        g_quit = true;
        LightEvent_Signal(&g_wake);
        threadJoin(g_thread, U64_MAX);
        threadFree(g_thread);
        g_thread = nullptr;
    }
    for (Voice& v : g_voice) {
        stopVoice(v);
        if (v.mem) linearFree(v.mem);
        v.mem = nullptr;
    }
    for (int ch = 0; ch < kWorldChN; ++ch) ndspChnWaveBufClear(ch);
    for (auto& [k, c] : g_cache) linearFree(c.pcm);
    g_cache.clear();
    g_cacheBytes = 0;
    if (g_opendsp) opendspExit();
    else ndspExit();
    g_ok = false;
}

void play(const char* event) {
    if (!g_ok || g_sfxVol <= 0) return;
    const snd::Clip* c = g_sfx.pick(event);
    if (!c) return;
    static ndspWaveBuf wb[kSfxChN];
    // a free channel, else the oldest one
    int ch = -1;
    for (int k = 0; k < kSfxChN - kSfxCh0 && ch < 0; ++k) {
        int cand = kSfxCh0 + (g_nextSfx - kSfxCh0 + k) % (kSfxChN - kSfxCh0);
        if (!ndspChnIsPlaying(cand)) ch = cand;
    }
    if (ch < 0) ch = g_nextSfx;
    g_nextSfx = kSfxCh0 + (ch - kSfxCh0 + 1) % (kSfxChN - kSfxCh0);
    ndspChnWaveBufClear(ch);
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, (float)c->rate);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    setMix(ch, g_sfxVol * c->volume);
    ndspWaveBuf& w = wb[ch];
    memset(&w, 0, sizeof w);
    w.data_vaddr = c->pcm;
    w.nsamples = c->samples;
    ndspChnWaveBufAdd(ch, &w);
}

// Issue #148: play() at a world position. Same sfx channels; the mix comes from the listener spatializer
// (full within 8 yd, silent past 45 yd - estimates for a weapon sound, to validate on device).
void playEventAt(const char* event, float x, float y, float z, float gain) {
    (void)z;
    if (!g_ok || g_sfxVol <= 0) return;
    float l = 0, r = 0;
    if (!snd::spatialize(x, y, g_lx, g_ly, g_lyaw, 8.0f, 45.0f, &l, &r)) return;
    const snd::Clip* c = g_sfx.pick(event);
    if (!c) return;
    static ndspWaveBuf wb[kSfxChN];
    int ch = -1;
    for (int k = 0; k < kSfxChN - kSfxCh0 && ch < 0; ++k) {
        int cand = kSfxCh0 + (g_nextSfx - kSfxCh0 + k) % (kSfxChN - kSfxCh0);
        if (!ndspChnIsPlaying(cand)) ch = cand;
    }
    if (ch < 0) ch = g_nextSfx;
    g_nextSfx = kSfxCh0 + (ch - kSfxCh0 + 1) % (kSfxChN - kSfxCh0);
    ndspChnWaveBufClear(ch);
    ndspChnReset(ch);
    ndspChnSetInterp(ch, NDSP_INTERP_LINEAR);
    ndspChnSetRate(ch, (float)c->rate);
    ndspChnSetFormat(ch, NDSP_FORMAT_MONO_PCM16);
    float mix[12] = {};
    mix[0] = g_sfxVol * c->volume * gain * l;
    mix[1] = g_sfxVol * c->volume * gain * r;
    ndspChnSetMix(ch, mix);
    ndspWaveBuf& w = wb[ch];
    memset(&w, 0, sizeof w);
    w.data_vaddr = c->pcm;
    w.nsamples = c->samples;
    ndspChnWaveBufAdd(ch, &w);
}

void setVolumes(int music, int sfx, int ambience) {
    if (!g_ok) return;
    LightLock_Lock(&g_lock);
    g_musicVol = std::clamp(music, 0, 10) / 10.0f;
    g_sfxVol = std::clamp(sfx, 0, 10) / 10.0f;
    g_ambVol = std::clamp(ambience, 0, 10) / 10.0f;
    LightLock_Unlock(&g_lock);
}

void setPlace(uint32_t map, float x, float y, bool inWorld, uint32_t musicArea) {
    if (!g_ok) return;
    LightLock_Lock(&g_lock);
    g_map = map;
    g_musicArea = musicArea;
    g_x = x;
    g_y = y;
    g_inWorld = inWorld;
    LightLock_Unlock(&g_lock);
}

void setListener(float x, float y, float z, float yaw) {
    if (!g_ok) return;
    LightLock_Lock(&g_lock);
    g_lx = x; g_ly = y; g_lz = z; g_lyaw = yaw;
    LightLock_Unlock(&g_lock);
}

static void push(const Req& r) {
    if (!g_ok || !g_thread) return;
    LightLock_Lock(&g_lock);
    const int next = (g_reqHead + 1) % 64;
    ++g_requests;
    if (next != g_reqTail) {   // full: drop
        g_reqs[g_reqHead] = r;
        g_reqHead = next;
    } else {
        ++g_dropped;
    }
    LightLock_Unlock(&g_lock);
    LightEvent_Signal(&g_wake);
}

void playAt(uint32_t sound, float x, float y, float z, bool self, uint64_t tag, float gain, uint32_t loopMs, uint32_t fadeMs, bool ambience) {
    if (!sound || !g_world.loaded()) return;
    push({sound, x, y, z, self, false, tag, gain, loopMs, fadeMs, ambience});
}

void stopTag(uint64_t tag, uint32_t fadeMs) { push({0, 0, 0, 0, false, true, tag, 1.0f, 0, fadeMs, false}); }

const char* soundsTxt() { return g_soundsTxt.c_str(); }

const char* status() { return g_status; }

void stats(Stats* o) {
    *o = Stats();
    o->on = g_ok;
    if (!g_ok) return;
    o->core = g_core;
    o->sfxBytes = (uint32_t)g_sfx.bytes();
    for (const Voice& v : g_voice) if (v.mem) o->streamBytes += (uint32_t)((size_t)kBufs * kBufFrames * 2 * sizeof(int16_t));
    o->cacheBytes = (uint32_t)g_cacheBytes;          // (written by the sound thread: a snapshot)
    o->cacheClips = (uint32_t)g_cache.size();
    o->cacheMisses = g_misses;
    o->cacheFails = g_fails;
    for (int i = 0; i < kWorldChN - kWorldCh0; ++i) o->worldPlaying += ndspChnIsPlaying(kWorldCh0 + i) ? 1 : 0;
    o->busyUs = g_busyUs;
    o->requests = g_requests;
    o->requestsDropped = g_dropped;
}
uint32_t area() { return g_area; }

void playCinematic(const char* musicFile, int volume100) {
    if (!g_ok) return;
    LightLock_Lock(&g_lock);
    g_cine = musicFile ? musicFile : "";
    g_cineVol = std::clamp(volume100 / 100.0f, 0.05f, 1.0f);
    g_cineNew = !g_cine.empty();
    g_cineDone = false;
    LightLock_Unlock(&g_lock);
}

bool cinematicSoundDone() {
    if (!g_ok) return true;
    LightLock_Lock(&g_lock);
    const bool d = g_cineDone || g_cine.empty();
    LightLock_Unlock(&g_lock);
    return d;
}

}  // namespace audio
