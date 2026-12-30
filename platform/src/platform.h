// platform.h — what the citro3d replacement (c3d_gl.cpp) needs from the platform: a GL context, the screen layout
// and presenting a frame. Implemented by platform_vita.cpp (vitaGL) and platform_pc.cpp (EGL, offscreen).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "gl_inc.h"

namespace compat {
int mainThreadPriority();
void pinMainThread();   // WoWVita: the main thread on core 0 (ctru_common.cpp: where the other threads go)

struct Rect { int x, y, w, h; };

bool platformInitGL();
void platformShutdownGL();
// The window / display framebuffer size and object (0 on the Vita, the offscreen FBO on the PC).
int displayWidth();
int displayHeight();
GLuint displayFramebuffer();
void platformPresent();   // after the screens were composed into the display framebuffer
void platformFrameEnded();   // the game's thread: it has ended a frame (which is presented later, by the drawing thread)
void placeDrawThread();      // called on the drawing thread as it starts: its core and priority
// c3d_gl.cpp: compose the last frame onto the display again (no present); any GL work of the platform's own
void recompose();
void runOnDrawThread(void (*fn)(void*), void* arg);   // returns when it is done

// Where the 3DS screens go on the display. The top screen render target is made at (top.w x top.h) pixels so the
// scene is drawn at the display resolution, not stretched up from 400x240.
Rect layoutTop();
Rect layoutBottom();
// Display position -> touch-screen pixel (0..319, 0..239); false outside the touch screen (or its panel is closed).
bool layoutToTouch(int dx, int dy, int* tx, int* ty);
// A finger on the display this frame (down, at dx, dy) -> a touch-screen touch for the game (true, at tx, ty).
// Opens / closes the touch-screen panel in mode 2; call once per frame, also with down = false.
bool layoutTouch(bool down, int dx, int dy, int* tx, int* ty);
int layoutMode();          // 0 = side by side, 1 = big top screen + small touch screen, 2 = one screen + touch panel,
                           // 3 = WoW style (no touch screen until a menu opens it as a window)
void layoutSetMode(int mode);
void layoutNextMode();
bool layoutPanelOpen();    // the touch screen is shown full size (always, except modes 2 / 3 with the panel closed)
bool layoutBottomVisible();// the touch screen is drawn at all (not in mode 3 with the panel closed)
void layoutTouchCancel();  // the finger on the scene is not a tap (a second finger came down)
Rect layoutTopMax();
// WoWVita: the mode 3 window's title bar - drag it to move the window, the square on its right hides the window
// (only the bar stays) or shows it again. False when there is no bar (no window open, or another mode).
bool layoutPanelBar(Rect* bar, Rect* hideBtn, bool* hidden);
int layoutBarOpacity();   // percent: how solid the bar of a folded window is
bool layoutDarkMode();    // the game's dark theme (compatSetDarkMode): the window frame/bar go steel, not gold
// WoWVita: L2 / R2 from the setting (layout.cpp): 0 touch buttons (the game's), 1 rear touchpad halves, 2 L / R
int l2r2Source();
uint32_t applyL2R2(uint32_t keys, bool rearL, bool rearR);
// WoWVita (#267): the rear touchpad's key sections (layout.cpp): on when either section setting is; the quadrants
// held this frame as bits (1 top-left L2, 2 top-right R2, 4 bottom-left L3, 8 bottom-right R3)
bool rearCompanion();
void setRearHeld(int quadrantMask);

// c3d_gl.cpp: linear / VRAM allocations (vertex and index data become GL buffers)
void gpuMemAdded(void* p, size_t size);
void gpuMemRemoved(void* p);
bool releaseLater(void* p);    // true: a queued draw may still read p, the drawing thread calls releaseNow(p) when it is done
void releaseNow(void* p);      // ctru_common.cpp
void drawThreadCatchUp();      // everything released so far is freed when this returns

// console.cpp: libctru's text console on the touch screen
bool consoleShown();
void consoleHide();
const uint32_t* consolePixels();   // 320x240 RGBA8, row 0 = top; nullptr when unchanged since the last call

}  // namespace compat
