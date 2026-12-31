// layout.cpp — where the two 3DS screens go on the 960x544 display, and what a touch on the display means.
//
// Mode 0: the top screen scaled x1.6 on the left (640x384), the touch screen 1:1 on the right (320x240);
//         960 = 640 + 320, so both are fully visible and the touch screen is tapped directly.
// Mode 1: the top screen as large as the display allows (906x544) with the touch screen shrunk (x0.8) into the
//         bottom right corner over it, tapped directly.
// Mode 2 (one screen + preview): the top screen 906x544; the touch screen is a preview in the bottom right
//         corner. A tap on the preview opens it as a panel (x1.5, 480x360, finger-sized); taps inside the panel go to
//         the game, a tap outside closes it.
// Mode 3 (WoW style, the Vita default): the top screen 906x544 and nothing else - like the PC client, the menus are
//         windows over the world. The game draws a row of menu buttons on the HUD (hud_game.cpp micro menu); a tap on
//         one opens that menu as the panel (compatPanelOpen), on the left / in the middle / on the right like the
//         original's windows. NPC windows (vendor, loot, gossip ...) open the panel by themselves (main.cpp). A tap
//         outside the panel (on release), the same menu button again, or the pad's cancel button closes it. The login and
//         character screens show no touch screen in this mode (D-pad and buttons only).
//
// In every mode a tap on the scene selects the unit under it (game/source/main.cpp: unitAtScreen; a tap on the selected
// unit interacts). Scene taps count on release, and only when the finger stayed put (a slide or a second finger
// cancels them). The tap that opens or closes the panel is not passed on.
#include "platform.h"

#include <3ds.h>
#include <stdlib.h>

namespace compat {

bool layoutPanelBar(Rect* bar, Rect* hideBtn, bool* hidden);
int layoutBarOpacity();
bool layoutDarkMode();

namespace {

#if defined(__vita__)
int g_mode = 3;
#else
int g_mode = 0;   // the PC test's scripts are written for mode 0 (W3D_LAYOUT changes it)
#endif
bool g_wardrobe = false;
bool g_enlarged = false;
bool g_panel = false;      // modes 2 / 3: the touch-screen panel is open
int g_anchor = 2;          // mode 3: where the panel sits - 0 left, 1 middle, 2 right
bool g_wasDown = false;
bool g_gameTouch = false;  // the current touch started inside the touch screen: it goes to the game
bool g_worldTap = false;   // a tap on the scene since the game last asked (compatWorldTap)
int g_worldX = 0, g_worldY = 0;
bool g_tapPending = false; // a touch on the scene is down: it becomes a tap on release unless it moved
bool g_tapMoved = false;
int g_tapX = 0, g_tapY = 0;
int g_tapCurX = 0, g_tapCurY = 0;   // where the scene finger is now (compatSceneTouch: the minimap hold)
bool g_custom = false;     // mode 3: the window was dragged: it stays where it was put (until the layout changes)
int g_px = 0, g_py = 0;    // ... its top left corner
bool g_hidden = false;     // mode 3: the window is folded away, only its bar is left
bool g_drag = false;       // a finger is moving the window by its bar
int g_dragDX = 0, g_dragDY = 0;
const int kBarH = 26, kBarBtn = 44;
bool g_inWorld = false;    // the game is in the world (compatSetInWorld): mode 3 outside it (login, characters) is mode 2

// The mode in effect (kept as a function: the place to remap a mode by situation). The WoW-style layout shows no touch
// screen on the login and character screens either: they are worked with the D-pad and buttons (fields open the system
// keyboard with the confirm button), the screen is theirs alone.
int eff() { return g_mode; }

const int kPanelW = 480, kPanelH = 360, kThumbW = 128, kThumbH = 96, kMargin = 8;
const int kTapSlop = 28;   // display pixels a finger may slide and still tap (about 3 mm on the Vita)

Rect panelRect() {
    const int W = displayWidth(), H = displayHeight();
    if (g_wardrobe) return {W * 44 / 100, 0, W - W * 44 / 100, H};
    if (g_enlarged && eff() >= 2) {
        const int h = H - 80, w = h * 4 / 3;
        return {(W - w) / 2, (H - h) / 2, w, h};
    }
    const int a = eff() == 3 ? g_anchor : 2;
    if (eff() == 3 && g_custom) {
        const int x = g_px < 0 ? 0 : g_px > W - kPanelW ? W - kPanelW : g_px;
        const int y = g_py < kBarH ? kBarH : g_py > H - kPanelH ? H - kPanelH : g_py;
        return {x, y, kPanelW, kPanelH};
    }
    const int x = a == 0 ? kMargin : a == 1 ? (W - kPanelW) / 2 : W - kPanelW - kMargin;
    return {x, (H - kPanelH) / 2, kPanelW, kPanelH};
}

bool inside(const Rect& r, int x, int y) { return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h; }

void toTouch(const Rect& r, int dx, int dy, int* tx, int* ty) {
    int x = (dx - r.x) * 320 / r.w, y = (dy - r.y) * 240 / r.h;
    *tx = x < 0 ? 0 : x > 319 ? 319 : x;
    *ty = y < 0 ? 0 : y > 239 ? 239 : y;
}

// A tap on the scene: kept for the game in top-screen pixels (400x240), when it hit the top screen's picture.
void worldTap(int dx, int dy) {
    const Rect t = layoutTop();
    if (!inside(t, dx, dy)) return;
    g_worldX = (dx - t.x) * 400 / t.w;
    g_worldY = (dy - t.y) * 240 / t.h;
    g_worldTap = true;
}

void pendTap(int dx, int dy) {
    g_tapPending = true;
    g_tapMoved = false;
    g_tapX = g_tapCurX = dx;
    g_tapY = g_tapCurY = dy;
}

}  // namespace

int layoutMode() { return g_mode; }   // (the setting; eff() is what is in effect)
void layoutSetMode(int mode) {
    g_mode = mode < 0 || mode > 3 ? 0 : mode;
    g_panel = false;
    g_custom = g_hidden = g_drag = false;
    g_gameTouch = false;
    g_tapPending = false;
}
void layoutNextMode() { layoutSetMode((g_mode + 1) % 4); }
bool layoutPanelOpen() { return eff() < 2 || g_panel; }
bool layoutBottomVisible() { return g_wardrobe || eff() != 3 || g_panel; }

Rect layoutTop() {
    const int W = displayWidth(), H = displayHeight();
    if (g_wardrobe) return {0, 0, W * 44 / 100, H};
    if (eff() != 0) {
#if defined(__vita__)
        return {0, 0, W, H};   // WoWVita: the whole 960x544 (the 906-wide picture left a strip at each side; 6 % wider pixels, taps map linearly)
#else
        const int h = H, w = h * 400 / 240;
        return {(W - w) / 2, 0, w, h};
#endif
    }
    const int w = W - 320, h = w * 240 / 400;
    return {0, (H - h) / 2, w, h};
}

// The largest top-screen rectangle of all modes: the top screen's render target is made this size, so a mode switch
// never upscales the scene.
Rect layoutTopMax() {
    const int H = displayHeight();
    return {0, 0, H * 400 / 240, H};
}

Rect layoutBottom() {
    const int W = displayWidth(), H = displayHeight();
    if (g_wardrobe) return panelRect();
    if (eff() == 3) return g_panel && !g_hidden ? panelRect() : Rect{0, 0, 0, 0};
    if (eff() == 2) return g_panel ? panelRect() : Rect{W - kThumbW - kMargin, H - kThumbH - kMargin, kThumbW, kThumbH};
    if (eff() == 1) return {W - 256 - 8, H - 192 - 8, 256, 192};
    return {W - 320, (H - 240) / 2, 320, 240};
}

bool layoutToTouch(int dx, int dy, int* tx, int* ty) {
    if (!g_wardrobe && eff() >= 2 && !g_panel) return false;
    const Rect r = layoutBottom();
    if (!inside(r, dx, dy)) return false;
    toTouch(r, dx, dy, tx, ty);
    return true;
}

void layoutTouchCancel() { g_tapPending = false; }

int g_barOpacityPct = 75;
bool g_darkMode = false;   // the game's dark theme: compose draws the window frame/bar steel instead of gold
int layoutBarOpacity() { return g_barOpacityPct; }
bool layoutDarkMode() { return g_darkMode; }

bool layoutPanelBar(Rect* bar, Rect* hideBtn, bool* hidden) {
    if (g_wardrobe || eff() != 3 || !g_panel) return false;
    const Rect r = panelRect();
    *bar = {r.x, r.y - kBarH, r.w, kBarH};
    *hideBtn = {r.x + r.w - kBarBtn, r.y - kBarH, kBarBtn, kBarH};
    *hidden = g_hidden;
    return true;
}

bool layoutTouch(bool down, int dx, int dy, int* tx, int* ty) {
    const bool start = down && !g_wasDown, end = !down && g_wasDown;
    g_wasDown = down;
    if (!down) {
        g_drag = false;
        if (end && g_tapPending && !g_tapMoved) worldTap(g_tapX, g_tapY);   // the scene's tap: on release
        g_tapPending = false;
        g_gameTouch = false;
        return false;
    }
    if (g_drag) {   // the window follows the finger by its bar
        g_px = dx - g_dragDX;
        g_py = dy - g_dragDY;
        g_custom = true;
        return false;
    }
    if (start) {
        g_tapPending = false;
        if (eff() == 3 && g_panel) {   // the bar: the square hides / shows the window, the rest moves it
            Rect bar, hb;
            bool hid;
            if (layoutPanelBar(&bar, &hb, &hid) && inside(bar, dx, dy)) {
                if (inside(hb, dx, dy)) g_hidden = !g_hidden;
                else {
                    const Rect r = panelRect();
                    g_drag = true;
                    g_dragDX = dx - r.x;
                    g_dragDY = dy - r.y;
                    if (!g_custom) { g_px = r.x; g_py = r.y; }
                }
                g_gameTouch = false;
                return false;
            }
        }
        if (eff() == 2 && !g_panel) {   // the preview opens the panel (this tap is only for that); the scene: a tap
            const int W = displayWidth(), H = displayHeight(), pad = 12;   // (a little around the preview counts)
            const Rect thumb{W - kThumbW - kMargin - pad, H - kThumbH - kMargin - pad, kThumbW + 2 * pad, kThumbH + 2 * pad};
            if (inside(thumb, dx, dy)) g_panel = true;
            else pendTap(dx, dy);
            g_gameTouch = false;
            return false;
        }
        g_gameTouch = layoutBottomVisible() && inside(layoutBottom(), dx, dy);
        if (!g_gameTouch && eff() == 2 && g_panel) {   // outside the open panel: close it (nothing else)
            g_panel = false;
            return false;
        }
        if (!g_gameTouch) pendTap(dx, dy);   // modes 0 / 1 / 3: a touch on the top screen's picture (mode 3: the game
                                             // closes an open panel on that tap's release, or switches it - main.cpp)
    }
    if (g_tapPending) { g_tapCurX = dx; g_tapCurY = dy; }
    if (g_tapPending && (abs(dx - g_tapX) > kTapSlop || abs(dy - g_tapY) > kTapSlop)) g_tapMoved = true;
    if (!g_gameTouch) return false;
    // a drag that leaves the touch screen stays on its edge, as on the 3DS
    toTouch(layoutBottom(), dx, dy, tx, ty);
    return true;
}

}  // namespace compat

// game/source/main.cpp: the finger on the scene right now (top-screen pixels), 0 when none. A pending
// scene touch only: touches inside the touch-screen panel are the game's, not the scene's.
extern "C" int compatSceneTouch(int* x, int* y) {
    if (!compat::g_tapPending) return 0;
    const compat::Rect t = compat::layoutTop();
    if (t.w <= 0 || t.h <= 0) return 0;
    *x = (compat::g_tapCurX - t.x) * 400 / t.w;
    *y = (compat::g_tapCurY - t.y) * 240 / t.h;
    return 1;
}

// game/source/main.cpp: the last tap on the scene, once (top-screen pixels)
extern "C" int compatWorldTap(int* x, int* y) {
    if (!compat::g_worldTap) return 0;
    compat::g_worldTap = false;
    *x = compat::g_worldX;
    *y = compat::g_worldY;
    return 1;
}

// game/source/main.cpp (WoWVita): the screen layout from the settings, and the mode 3 panel
extern "C" void compatWardrobeLayout(int enabled) {
    const bool next = enabled != 0;
    if (compat::g_wardrobe == next) return;
    compat::g_wardrobe = next;
    compat::g_panel = next;
    compat::g_hidden = compat::g_drag = compat::g_gameTouch = compat::g_tapPending = false;
}
extern "C" int compatLayoutMode(void) { return compat::layoutMode(); }
extern "C" void compatLayoutSet(int mode) {
    if (mode != compat::layoutMode()) compat::layoutSetMode(mode);
}
extern "C" void compatSetBarOpacity(int percent) { compat::g_barOpacityPct = percent < 25 ? 25 : percent > 100 ? 100 : percent; }
// The game's dark theme (ui_style.cpp setDarkMode): the frame/bar compose draws around the menu window follow it.
extern "C" void compatSetDarkMode(int on) { compat::g_darkMode = on != 0; }
extern "C" void compatPanelEnlarged(int enabled) { compat::g_enlarged = enabled != 0; }
extern "C" void compatPanelOpen(int anchor) {
    if (compat::eff() < 2) return;
    compat::g_hidden = false;
    compat::g_anchor = anchor < 0 || anchor > 2 ? 2 : anchor;
    compat::g_panel = true;
    compat::g_gameTouch = false;   // (a finger already down stays the scene's until it lifts)
}
extern "C" void compatPanelClose(void) {
    if (compat::eff() < 2) return;
    compat::g_panel = false;
    compat::g_hidden = compat::g_drag = false;
    compat::g_gameTouch = false;
}
// Folded (mode 3, only the bar left - compat::g_hidden) does not count as open: main.cpp gates zoom, the portrait tap
// and enemy targeting on "no panel open", so a folded window has to report closed or the screen stays unpressable.
extern "C" int compatPanelIsOpen(void) { return compat::eff() >= 2 && compat::g_panel && !compat::g_hidden ? 1 : 0; }
// Present counts folded too: Circle back/close and Square's no-auto-run treat the folded
// window (Tabs included) as a window, where IsOpen must not (the scene stays pressable).
extern "C" int compatPanelPresent(void) { return compat::eff() >= 2 && compat::g_panel ? 1 : 0; }

// ------------------------------------------------------------------ WoWVita: where L2 / R2 (the 3DS's ZL / ZR) come from
// 0 on-screen touch buttons over the bars (main.cpp latches them), 1 the rear touchpad (left half L2, right half R2),
// 2 the shoulder buttons (L / R become L2 / R2; targeting is then the touch screen's). Set by the game from its settings.
namespace compat {
namespace { int g_l2r2 = 0; bool g_characterPreviewInput = false; }
int l2r2Source() { return g_l2r2; }
u32 applyL2R2(u32 keys, bool rearL, bool rearR) {
    if (g_wardrobe || g_characterPreviewInput) return keys; // physical shoulders belong to the preview, regardless of combat binding
    if (g_l2r2 == 2) {
        const u32 l = (keys & KEY_L) ? KEY_ZL : 0, r = (keys & KEY_R) ? KEY_ZR : 0;
        keys = (keys & ~(u32)(KEY_L | KEY_R)) | l | r;
    } else if (g_l2r2 == 1) {
        if (rearL) keys |= KEY_ZL;
        if (rearR) keys |= KEY_ZR;
    }
    return keys;
}
}  // namespace compat
extern "C" void compatSetL2R2(int source) { compat::g_l2r2 = source < 0 || source > 2 ? 0 : source; }
// WoWVita (#267): the key sections on the rear touchpad (game/source/companion_keys.hpp). With either section setting
// on, the platform reads the rear panel's quadrants every frame (top L2/R2, bottom L3/R3) and the game asks for them;
// they are not keys, so the pad logic arbitrates sections itself (most recent press wins).
namespace compat {
namespace { bool g_rearCompanion = false; int g_rearHeld = 0; }
bool rearCompanion() { return g_rearCompanion; }
void setRearHeld(int quadrantMask) { g_rearHeld = g_rearCompanion ? (quadrantMask & 15) : 0; }
}  // namespace compat
extern "C" void compatSetRearCompanion(int on) { compat::g_rearCompanion = on != 0; if (!on) compat::g_rearHeld = 0; }
extern "C" int compatRearHeld(void) { return compat::g_rearHeld; }
// game/source/main.cpp: in the world or not (login, character list, loading); a change closes the menu window
extern "C" void compatSetInWorld(int inWorld) {
    const bool w = inWorld != 0;
    if (w == compat::g_inWorld) return;
    compat::g_inWorld = w;
    compat::g_panel = false;
    compat::g_gameTouch = false;
    compat::g_tapPending = false;
}

extern "C" void compatCharacterPreviewInput(int enabled) { compat::g_characterPreviewInput = enabled != 0; }
