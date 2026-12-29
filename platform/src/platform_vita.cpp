// platform_vita.cpp — the PS Vita platform: vitaGL display, SceCtrl / SceTouch input, SceAudioOut, the IME dialog.
//
// Controls (the 3DS buttons the game reads):
//   left stick -> Circle Pad          right stick -> C-Stick         D-pad, L, R, START, SELECT -> the same
//   Cross / Circle -> A / B (swapped when the system's enter button is Circle, as on Japanese consoles)
//   Triangle -> X   Square -> Y       ZL / ZR (shown as L2 / R2): touch buttons over the hotbars (main.cpp)
//   front touch on the touch screen's rectangle (layout.cpp) -> the 3DS touch screen
//   two fingers on the front panel -> the next screen layout (layout.cpp: one screen + touch panel, side by side,
//   big top screen + small touch screen)
#include <3ds.h>

#include <psp2/apputil.h>
#include <psp2/audioout.h>
#include <psp2/common_dialog.h>
#include <psp2/ctrl.h>
#include <psp2/ime_dialog.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <psp2/system_param.h>
#include <psp2/touch.h>

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstdlib>
#include <cstring>
#include <string>

#include "audio_out.h"
#include "platform.h"
#include "../../game/source/companion_keys.hpp"   // rearQuadrantBit: the one quadrant mapping

// newlib's heap (malloc / new): the game's "linear" and "VRAM" allocations live here too (ctru_common.cpp budgets
// 160 + 64 MB) next to its own heap. vitaGL keeps its textures and buffers in CDRAM and its own RAM blocks outside
// this. ATTRIBUTE2=12 in the SFO (CMakeLists.txt) unlocks the extended memory budget this needs.
#ifndef W3D_VITA_HEAP_MB
#define W3D_VITA_HEAP_MB 280
#endif
extern "C" {
unsigned int _newlib_heap_size_user = W3D_VITA_HEAP_MB * 1024 * 1024;
}

namespace {

const int kW = 960, kH = 544;
bool g_enterCircle = false;   // the system's enter button (SCE_SYSTEM_PARAM_ID_ENTER_BUTTON)

// ------------------------------------------------------------------ input state
u32 g_held = 0, g_prevHeld = 0;
bool g_touch = false;
int g_tx = 0, g_ty = 0;
int g_lx = 0, g_ly = 0, g_rx = 0, g_ry = 0;   // sticks in 3DS units (about -156..156, y up)
int g_frontFingers = 0;
bool g_multiLock = false;    // two fingers came down: no touch until all are up
SceTouchPanelInfo g_front{}, g_rear{};
u64 g_lastPowerTickUs = 0;

// Touch hardening (Lite hotfix: "the touch screen goes dead until a restart"). Three things could leave the front panel
// dead for good: a report that never lifts (a ghost: a grip or palm on the panel's edge, a stuck reading) made every real
// finger a "second finger" and the two-finger lock never let go; touch sampling stopped by the system (a suspend, the
// keyboard dialog) and never restarted; and the lock itself waiting for a "no fingers" frame that never came. Now a
// report that has not moved for kGhostUs is a ghost and is not counted, the lock lets go once only ghosts are left,
// and sampling is set again every 2 s. What happens is written to the log (compatLog, perf_events.txt).
constexpr u64 kGhostUs = 4000000;
struct FingerTrack { u8 id = 0; int x = 0, y = 0; u64 sinceUs = 0; bool ghost = false; bool used = false; };
FingerTrack g_fingers[8];
u64 g_lastSampleFixUs = 0, g_lastReportUs = 0, g_lockSinceUs = 0, g_lastDiagUs = 0;
int g_sampleFixes = 0, g_ghosts = 0, g_lockReleases = 0, g_reports = 0;

}  // namespace
extern "C" __attribute__((weak)) void compatLog(const char* msg);
namespace {
void tlog(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
void tlog(const char* fmt, ...) {
    if (!compatLog) return;
    char b[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    compatLog(b);
}

// A Vita stick axis (0..255, 128 = centre) -> the 3DS Circle Pad's range (+-156), with a dead zone.
int axis(int v) {
    const int d = v - 128, dead = 20;
    if (d > -dead && d < dead) return 0;
    const int m = d > 0 ? d - dead : d + dead;
    int out = m * 156 / (127 - dead);
    return out > 156 ? 156 : out < -156 ? -156 : out;
}

// Touch report -> display pixels (front) or 0..1 across the panel (rear)
int frontX(int x) { return (x - g_front.minAaX) * kW / (g_front.maxAaX - g_front.minAaX + 1); }
int frontY(int y) { return (y - g_front.minAaY) * kH / (g_front.maxAaY - g_front.minAaY + 1); }

void readInput() {
    SceCtrlData pad;
    memset(&pad, 0, sizeof pad);
    sceCtrlPeekBufferPositive(0, &pad, 1);
    const unsigned b = pad.buttons;
    u32 k = 0;
    if (b & SCE_CTRL_UP) k |= KEY_DUP;
    if (b & SCE_CTRL_DOWN) k |= KEY_DDOWN;
    if (b & SCE_CTRL_LEFT) k |= KEY_DLEFT;
    if (b & SCE_CTRL_RIGHT) k |= KEY_DRIGHT;
    if (b & SCE_CTRL_CROSS) k |= g_enterCircle ? KEY_B : KEY_A;
    if (b & SCE_CTRL_CIRCLE) k |= g_enterCircle ? KEY_A : KEY_B;
    if (b & SCE_CTRL_TRIANGLE) k |= KEY_X;
    if (b & SCE_CTRL_SQUARE) k |= KEY_Y;
    if (b & SCE_CTRL_LTRIGGER) k |= KEY_L;
    if (b & SCE_CTRL_RTRIGGER) k |= KEY_R;
    if (b & SCE_CTRL_START) k |= KEY_START;
    if (b & SCE_CTRL_SELECT) k |= KEY_SELECT;

    g_lx = axis(pad.lx);
    g_ly = -axis(pad.ly);
    g_rx = axis(pad.rx);
    g_ry = -axis(pad.ry);
    // the direction bits libctru sets from the analogue values
    const int th = 41;
    if (g_lx >= th) k |= KEY_CPAD_RIGHT;
    if (g_lx <= -th) k |= KEY_CPAD_LEFT;
    if (g_ly >= th) k |= KEY_CPAD_UP;
    if (g_ly <= -th) k |= KEY_CPAD_DOWN;
    if (g_rx >= th) k |= KEY_CSTICK_RIGHT;
    if (g_rx <= -th) k |= KEY_CSTICK_LEFT;
    if (g_ry >= th) k |= KEY_CSTICK_UP;
    if (g_ry <= -th) k |= KEY_CSTICK_DOWN;

    // L2 / R2 (the 3DS's ZL / ZR), by the setting (layout.cpp applyL2R2): the touch buttons over the bars
    // (game/source/main.cpp), the rear touchpad's halves, or L / R themselves
    bool rearL = false, rearR = false;
    int rearQuadrants = 0;   // #267: 1 top-left L2, 2 top-right R2, 4 bottom-left L3, 8 bottom-right R3
    if (compat::l2r2Source() == 1 || compat::rearCompanion()) {
        SceTouchData rear;
        memset(&rear, 0, sizeof rear);
        sceTouchPeek(SCE_TOUCH_PORT_BACK, &rear, 1);
        const int rw = g_rear.maxAaX - g_rear.minAaX + 1, rh = g_rear.maxAaY - g_rear.minAaY + 1;
        for (int i = 0; i < (int)rear.reportNum && rw > 0 && rh > 0; ++i) {
            const float x = (float)(rear.report[i].x - g_rear.minAaX) / rw, y = (float)(rear.report[i].y - g_rear.minAaY) / rh;
            if (y < 0.12f || y > 0.88f) continue;     // the top / bottom edges are where the fingers grip
            if (x < 0.45f) rearL = true;              // a band in the middle counts for neither (a palm across it)
            else if (x > 0.55f) rearR = true;
            rearQuadrants |= rearQuadrantBit(x, y);   // top L2/R2, bottom L3/R3 (companion_keys.hpp)
        }
    }
    // WoWVita (#267): the quadrants are reported for the key sections;
    // pad.cpp keeps the sections off while the rear pad is the hotbar's L2 / R2 source itself
    compat::setRearHeld(rearQuadrants);
    if (compat::l2r2Source() != 1) rearL = rearR = false;
    k = compat::applyL2R2(k, rearL, rearR);

    // front panel: the touch screen. One finger touches; a second finger cancels the touch (no tap, no layout switch -
    // the layout is a setting now) and nothing counts until every finger is up again.
    const u64 nowUs = sceKernelGetProcessTimeWide();
    if (nowUs - g_lastSampleFixUs > 2000000) {   // sampling on, always (a suspend or a system dialog can stop it)
        g_lastSampleFixUs = nowUs;
        SceTouchSamplingState st = SCE_TOUCH_SAMPLING_STATE_STOP;
        sceTouchGetSamplingState(SCE_TOUCH_PORT_FRONT, &st);
        if (st != SCE_TOUCH_SAMPLING_STATE_START) {
            sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
            ++g_sampleFixes;
            tlog("touch: front sampling was off (%d) - restarted (%d times)", (int)st, g_sampleFixes);
        }
        if (compat::l2r2Source() == 1 || compat::rearCompanion()) {
            sceTouchGetSamplingState(SCE_TOUCH_PORT_BACK, &st);
            if (st != SCE_TOUCH_SAMPLING_STATE_START) sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
        }
    }
    SceTouchData front;
    memset(&front, 0, sizeof front);
    sceTouchPeek(SCE_TOUCH_PORT_FRONT, &front, 1);
    // track each report by its id: one that stays put for kGhostUs is a ghost and does not count
    bool seen[8] = {};
    int live = 0, liveIdx = -1;
    for (int i = 0; i < (int)front.reportNum && i < 8; ++i) {
        const SceTouchReport& r = front.report[i];
        int slot = -1;
        for (int k = 0; k < 8; ++k) if (g_fingers[k].used && g_fingers[k].id == r.id) { slot = k; break; }
        if (slot < 0) for (int k = 0; k < 8; ++k) if (!g_fingers[k].used) { slot = k; g_fingers[k] = FingerTrack(); g_fingers[k].used = true;
                                                                             g_fingers[k].id = r.id; g_fingers[k].x = r.x; g_fingers[k].y = r.y;
                                                                             g_fingers[k].sinceUs = nowUs; break; }
        if (slot < 0) continue;
        FingerTrack& f = g_fingers[slot];
        seen[slot] = true;
        if (abs(r.x - f.x) > 12 || abs(r.y - f.y) > 12) { f.x = r.x; f.y = r.y; f.sinceUs = nowUs; f.ghost = false; }
        else if (!f.ghost && nowUs - f.sinceUs > kGhostUs) {
            f.ghost = true;
            ++g_ghosts;
            compat::layoutTouchCancel();   // (its "release" is no tap)
            tlog("touch: report id %d still at %d,%d for %u ms - ignored as a ghost (%d ghosts)", (int)f.id, frontX(r.x), frontY(r.y),
                 (unsigned)((nowUs - f.sinceUs) / 1000), g_ghosts);
        }
        if (!f.ghost) { ++live; liveIdx = i; }
    }
    for (int k = 0; k < 8; ++k) if (g_fingers[k].used && !seen[k]) g_fingers[k].used = false;
    if (front.reportNum) { g_lastReportUs = nowUs; ++g_reports; }
    const int fingers = live;
    if (fingers >= 2 && !g_multiLock) {
        g_multiLock = true;
        g_lockSinceUs = nowUs;
        compat::layoutTouchCancel();
    } else if (fingers == 0 && g_multiLock) {
        g_multiLock = false;
        if ((int)front.reportNum > 0) { ++g_lockReleases; tlog("touch: two-finger lock let go with only ghosts down (%d)", g_lockReleases); }
    }
    if (g_multiLock && nowUs - g_lockSinceUs > 10000000 && nowUs - g_lastDiagUs > 10000000) {
        g_lastDiagUs = nowUs;
        tlog("touch: two-finger lock held %u s - %d reports, %d live", (unsigned)((nowUs - g_lockSinceUs) / 1000000), (int)front.reportNum, live);
    }
    g_frontFingers = fingers;
    const bool one = fingers == 1 && !g_multiLock;
    int tx = 0, ty = 0;
    g_touch = compat::layoutTouch(one, one ? frontX(front.report[liveIdx].x) : 0, one ? frontY(front.report[liveIdx].y) : 0, &tx, &ty);
    if (g_touch) {
        g_tx = tx;
        g_ty = ty;
        k |= KEY_TOUCH;
    }

    g_prevHeld = g_held;
    g_held = k;

    // keep the console from suspending itself while the game runs (it would drop the connection)
    const u64 now = sceKernelGetProcessTimeWide();
    if (now - g_lastPowerTickUs > 1000000) {
        sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DISABLE_AUTO_SUSPEND);
        g_lastPowerTickUs = now;
    }
}

// ------------------------------------------------------------------ UTF-8 <-> UTF-16 (the IME's text)
void utf8To16(const char* s, SceWChar16* out, size_t cap) {
    size_t n = 0;
    const unsigned char* p = (const unsigned char*)(s ? s : "");
    while (*p && n + 1 < cap) {
        u32 c = *p++;
        if (c >= 0xF0 && p[0] && p[1] && p[2]) { c = ((c & 7) << 18) | ((p[0] & 63) << 12) | ((p[1] & 63) << 6) | (p[2] & 63); p += 3; }
        else if (c >= 0xE0 && p[0] && p[1]) { c = ((c & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63); p += 2; }
        else if (c >= 0xC0 && p[0]) { c = ((c & 31) << 6) | (p[0] & 63); p += 1; }
        if (c >= 0x10000) {
            if (n + 2 >= cap) break;
            c -= 0x10000;
            out[n++] = (SceWChar16)(0xD800 | (c >> 10));
            out[n++] = (SceWChar16)(0xDC00 | (c & 0x3FF));
        } else {
            out[n++] = (SceWChar16)c;
        }
    }
    out[n] = 0;
}

size_t utf16To8(const SceWChar16* s, char* out, size_t cap) {
    size_t n = 0;
    for (; *s; ++s) {
        u32 c = *s;
        if (c >= 0xD800 && c < 0xDC00 && s[1] >= 0xDC00 && s[1] < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (s[1] - 0xDC00); ++s; }
        char b[4];
        int len;
        if (c < 0x80) { b[0] = (char)c; len = 1; }
        else if (c < 0x800) { b[0] = (char)(0xC0 | (c >> 6)); b[1] = (char)(0x80 | (c & 63)); len = 2; }
        else if (c < 0x10000) { b[0] = (char)(0xE0 | (c >> 12)); b[1] = (char)(0x80 | ((c >> 6) & 63)); b[2] = (char)(0x80 | (c & 63)); len = 3; }
        else { b[0] = (char)(0xF0 | (c >> 18)); b[1] = (char)(0x80 | ((c >> 12) & 63)); b[2] = (char)(0x80 | ((c >> 6) & 63)); b[3] = (char)(0x80 | (c & 63)); len = 4; }
        if (n + len >= cap) break;
        memcpy(out + n, b, len);
        n += len;
    }
    if (cap) out[n] = 0;
    return n;
}

// ------------------------------------------------------------------ audio: one BGM port, a thread feeding it
constexpr int kAudioRate = 48000, kAudioGrain = 1024;   // 21 ms per output call
compat::AudioRender g_render = nullptr;
volatile bool g_audioRun = false;
SceUID g_audioThread = -1;
int g_audioPort = -1;

// A quiet two-note chime mixed in when the sound starts: proves the Vita's audio output works even where the game
// has nothing to play (no converted sound/ folder: no music, no ambience, UI sounds only online). -DW3D_NO_CHIME drops it.
#ifndef W3D_NO_CHIME
void mixChime(s16* out, int frames, long& pos) {
    const long noteLen = kAudioRate * 18 / 100, total = noteLen * 2;
    for (int f = 0; f < frames && pos < total; ++f, ++pos) {
        const bool second = pos >= noteLen;
        const long t = second ? pos - noteLen : pos;
        const float hz = second ? 1318.5f : 987.8f;   // B5, E6
        const float env = (t < 240 ? t / 240.0f : 1.0f) * (1.0f - (float)t / noteLen);
        const int v = (int)(sinf(6.2831853f * hz * t / kAudioRate) * env * 6000.0f);
        for (int c = 0; c < 2; ++c) {
            const int m = out[f * 2 + c] + v;
            out[f * 2 + c] = (s16)(m > 32767 ? 32767 : m < -32768 ? -32768 : m);
        }
    }
}
#endif

int audioThread(SceSize args, void* argp) {
    (void)args; (void)argp;
    static s16 buf[2][kAudioGrain * 2];
    int i = 0;
#ifndef W3D_NO_CHIME
    long chime = -kAudioRate / 2;   // after half a second of silence
#endif
    while (g_audioRun) {
        g_render(buf[i], kAudioGrain, kAudioRate);
#ifndef W3D_NO_CHIME
        if (chime < 0) chime += kAudioGrain;
        else mixChime(buf[i], kAudioGrain, chime);
#endif
        sceAudioOutOutput(g_audioPort, buf[i]);   // blocks until the previous buffer was played
        i ^= 1;
    }
    return 0;
}

}  // namespace

namespace compat {

bool platformInitGL() {
    // clocks: the game is CPU-bound on the 3DS too
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    pinMainThread();

    // common dialogs (the IME) want the app utility and its system language / enter button
    SceAppUtilInitParam init;
    SceAppUtilBootParam boot;
    memset(&init, 0, sizeof init);
    memset(&boot, 0, sizeof boot);
    sceAppUtilInit(&init, &boot);
    SceCommonDialogConfigParam cfg;
    sceCommonDialogConfigParamInit(&cfg);
    int lang = 0, enter = 0;
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_LANG, &lang);
    sceAppUtilSystemParamGetInt(SCE_SYSTEM_PARAM_ID_ENTER_BUTTON, &enter);
    cfg.language = (SceSystemParamLang)lang;
    cfg.enterButtonAssign = (SceSystemParamEnterButtonAssign)enter;
    sceCommonDialogSetConfigParam(&cfg);
    g_enterCircle = enter == SCE_SYSTEM_PARAM_ENTER_BUTTON_CIRCLE;

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchSetSamplingState(SCE_TOUCH_PORT_BACK, SCE_TOUCH_SAMPLING_STATE_START);
    sceTouchGetPanelInfo(SCE_TOUCH_PORT_FRONT, &g_front);
    sceTouchGetPanelInfo(SCE_TOUCH_PORT_BACK, &g_rear);
    if (g_front.maxAaX <= g_front.minAaX) { g_front.minAaX = 0; g_front.maxAaX = 1919; g_front.minAaY = 0; g_front.maxAaY = 1087; }
    if (g_rear.maxAaX <= g_rear.minAaX) { g_rear.minAaX = 0; g_rear.maxAaX = 1919; }
    if (g_rear.maxAaY <= g_rear.minAaY) { g_rear.minAaY = 108; g_rear.maxAaY = 889; }   // (the rear panel's usual range)

    // 16 MB of RAM for vitaGL's own use once CDRAM runs out
    if (!vglInitExtended(0, kW, kH, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE)) return false;
    return true;
}

// vitaGL has no shutdown call in every version; the system frees the GPU memory when the app exits
void platformShutdownGL() {}

int displayWidth() { return kW; }
int displayHeight() { return kH; }
GLuint displayFramebuffer() { return 0; }

void platformPresent() { vglSwapBuffers(GL_FALSE); }
void platformFrameEnded() {}

// WoWVita: the drawing thread on core 1, as important as the main thread (core 0): the background workers, less important,
// share cores 1-2 (and 3 when it can be had) and give way to it; the poses, which a frame waits for, are on core 2.
void placeDrawThread() {
    const SceUID self = sceKernelGetThreadId();
    sceKernelChangeThreadCpuAffinityMask(self, SCE_KERNEL_CPU_MASK_USER_1);
    sceKernelChangeThreadPriority(self, mainThreadPriority());
}

bool audioStart(AudioRender render) {
    g_render = render;
    g_audioPort = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_BGM, kAudioGrain, kAudioRate, SCE_AUDIO_OUT_MODE_STEREO);
    if (g_audioPort < 0) return false;
    int vol[2] = {SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB};
    sceAudioOutSetVolume(g_audioPort, (SceAudioOutChannelFlag)(SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH), vol);
    g_audioRun = true;
    // above the game's threads (lower number = higher priority) so the mixer is never starved.
    // Explicit mask: 0 would inherit the caller's (the main thread's core 0, pinned by pinMainThread),
    // putting the highest-priority thread on the frame's core. Cores 1-2 like the other workers;
    // never core 3 (system bursts there could starve the grain feeder, and audio is not the
    // fourth-core feature's workload).
    g_audioThread = sceKernelCreateThread("w3d_audio", audioThread, 0x10000100 - 20, 0x10000, 0,
                                          SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2, nullptr);
    if (g_audioThread < 0 || sceKernelStartThread(g_audioThread, 0, nullptr) < 0) {
        g_audioRun = false;
        sceAudioOutReleasePort(g_audioPort);
        g_audioPort = -1;
        return false;
    }
    return true;
}

void audioStop() {
    if (!g_audioRun) return;
    g_audioRun = false;
    sceKernelWaitThreadEnd(g_audioThread, nullptr, nullptr);
    sceKernelDeleteThread(g_audioThread);
    sceAudioOutReleasePort(g_audioPort);
    g_audioThread = g_audioPort = -1;
}

}  // namespace compat

// ------------------------------------------------------------------ hid / apt / swkbd
extern "C" {

// game/source/buttons.cpp: Circle is the game's A (confirm) when the system's enter button is Circle
int compatEnterIsCircle(void) { return g_enterCircle ? 1 : 0; }

Handle hidMemHandle = 0;
Result hidInit(void) { return 0; }
void hidExit(void) {}
void hidSetRepeatParameters(u32 delay, u32 interval) { (void)delay; (void)interval; }

void hidScanInput(void) { readInput(); }
u32 hidKeysHeld(void) { return g_held; }
u32 hidKeysDown(void) { return g_held & ~g_prevHeld; }
u32 hidKeysDownRepeat(void) { return hidKeysDown(); }
u32 hidKeysUp(void) { return g_prevHeld & ~g_held; }
void hidTouchRead(touchPosition* pos) {
    if (!pos) return;
    pos->px = g_touch ? (u16)g_tx : 0;
    pos->py = g_touch ? (u16)g_ty : 0;
}
void hidCircleRead(circlePosition* pos) {
    if (!pos) return;
    pos->dx = (s16)g_lx;
    pos->dy = (s16)g_ly;
}
void hidCstickRead(circlePosition* pos) {
    if (!pos) return;
    pos->dx = (s16)g_rx;
    pos->dy = (s16)g_ry;
}
void hidAccelRead(accelVector* vector) { if (vector) memset(vector, 0, sizeof *vector); }
void hidGyroRead(angularRate* rate) { if (rate) memset(rate, 0, sizeof *rate); }

// The PS button and suspending are the system's business; the game ends itself (START -> quit).
bool aptMainLoop(void) { return true; }

// The interface language (ui_style indices), told by ui::setLanguage: the IME dialog offers that
// language's keyboard (Cyrillic, accented Latin) plus English, which credentials still need.
static int g_imeLang = 0;
void compatSetImeLanguage(int lang) { g_imeLang = lang; }

void swkbdInit(SwkbdState* swkbd, SwkbdType type, int numButtons, int maxTextLength) {
    memset(swkbd, 0, sizeof *swkbd);
    swkbd->type = type;
    swkbd->num_buttons_m1 = numButtons - 1;
    swkbd->max_text_len = maxTextLength > 0 ? (u16)maxTextLength : 255;
}
void swkbdSetFeatures(SwkbdState* swkbd, u32 features) { (void)swkbd; (void)features; }
void swkbdSetHintText(SwkbdState* swkbd, const char* text) {
    utf8To16(text, (SceWChar16*)swkbd->hint_text, SWKBD_MAX_HINT_TEXT_LEN + 1);
}
void swkbdSetInitialText(SwkbdState* swkbd, const char* text) { swkbd->extra.initial_text = text; }

// The 3DS keyboard is a blocking applet: so is this. The IME dialog runs over the last frame of the game.
SwkbdButton swkbdInputText(SwkbdState* swkbd, char* buf, size_t bufsize) {
    if (!buf || !bufsize) return SWKBD_BUTTON_NONE;
    buf[0] = 0;
    static SceWChar16 title[SWKBD_MAX_HINT_TEXT_LEN + 1], initial[256], input[256];
    memcpy(title, swkbd->hint_text, sizeof title);
    utf8To16(swkbd->extra.initial_text, initial, sizeof initial / sizeof initial[0]);
    memset(input, 0, sizeof input);
    u32 maxLen = swkbd->max_text_len;
    if (maxLen > 255) maxLen = 255;
    if (maxLen >= bufsize) maxLen = (u32)bufsize - 1;

    SceImeDialogParam p;
    sceImeDialogParamInit(&p);
    // Not BASIC_LATIN any more: that kept the login/character-name entry to plain ASCII whatever
    // the interface language. DEFAULT with the chosen language (and English) forced is what lets
    // a Russian player type a Cyrillic name and a German one an umlaut; no auto-capitalisation or
    // assistance, these fields are credentials and names. maxTextLength counts UTF-16 characters
    // and utf16To8 truncates at a codepoint boundary, so the byte buffer is never split mid-letter.
    static const SceUInt64 kImeLang[6] = {SCE_IME_LANGUAGE_ENGLISH, SCE_IME_LANGUAGE_RUSSIAN,
                                          SCE_IME_LANGUAGE_SPANISH, SCE_IME_LANGUAGE_GERMAN,
                                          SCE_IME_LANGUAGE_FRENCH, SCE_IME_LANGUAGE_PORTUGUESE_BR};
    p.supportedLanguages = SCE_IME_LANGUAGE_ENGLISH |
                           kImeLang[g_imeLang >= 0 && g_imeLang < 6 ? g_imeLang : 0];
    p.languagesForced = SCE_TRUE;
    p.type = SCE_IME_TYPE_DEFAULT;
    p.option = SCE_IME_OPTION_NO_AUTO_CAPITALIZATION | SCE_IME_OPTION_NO_ASSISTANCE;
    p.textBoxMode = swkbd->password_mode != SWKBD_PASSWORD_NONE ? SCE_IME_DIALOG_TEXTBOX_MODE_PASSWORD
                                                                : SCE_IME_DIALOG_TEXTBOX_MODE_DEFAULT;
    p.title = title;
    p.maxTextLength = maxLen;
    p.initialText = initial;
    p.inputTextBuffer = input;
    if (sceImeDialogInit(&p) < 0) return SWKBD_BUTTON_NONE;

    bool ok = false;
    for (;;) {
        const SceCommonDialogStatus st = sceImeDialogGetStatus();
        if (st == SCE_COMMON_DIALOG_STATUS_FINISHED) {
            SceImeDialogResult r;
            memset(&r, 0, sizeof r);
            sceImeDialogGetResult(&r);
            ok = r.button == SCE_IME_DIALOG_BUTTON_ENTER;
            break;
        }
        if (st != SCE_COMMON_DIALOG_STATUS_RUNNING) break;
        compat::recompose();
        compat::runOnDrawThread([](void*) { vglSwapBuffers(GL_TRUE); }, nullptr);   // GL_TRUE: draw the common dialog over the frame
    }
    sceImeDialogTerm();
    sceTouchSetSamplingState(SCE_TOUCH_PORT_FRONT, SCE_TOUCH_SAMPLING_STATE_START);   // (the dialog may have stopped it)
    // the buttons held when the dialog closed must not reach the game as fresh presses
    readInput();
    g_prevHeld = g_held;

    if (!ok) {
        memset(input, 0, sizeof input);
        return SWKBD_BUTTON_LEFT;
    }
    utf16To8(input, buf, bufsize);
    memset(input, 0, sizeof input);
    if (swkbd->valid_input == SWKBD_NOTEMPTY_NOTBLANK || swkbd->valid_input == SWKBD_NOTEMPTY ||
        swkbd->valid_input == SWKBD_NOTBLANK) {
        bool blank = true;
        for (const char* c = buf; *c; ++c)
            if (*c != ' ' && *c != '\t') { blank = false; break; }
        if (blank && (buf[0] || swkbd->valid_input != SWKBD_NOTBLANK)) {
            buf[0] = 0;
            return SWKBD_BUTTON_LEFT;
        }
    }
    return SWKBD_BUTTON_RIGHT;
}

}  // extern "C"

// the game's log, once a minute (main.cpp): what the front panel has done
extern "C" int compatTouchDiag(char* buf, int n) {
    const u64 nowUs = sceKernelGetProcessTimeWide();
    return snprintf(buf, (size_t)n, "touch: %d report frames, fingers %d, lock %d, ghosts %d, lock let go %d, sampling restarts %d, last report %u ms ago",
                    g_reports, g_frontFingers, (int)g_multiLock, g_ghosts, g_lockReleases, g_sampleFixes,
                    g_lastReportUs ? (unsigned)((nowUs - g_lastReportUs) / 1000) : 0u);
}
