// hud.hpp — 2D draw list of both screens (stage 5.9, UI stage 1/7): coloured rectangles, UTF-8 text in three font
// sizes, pictures and 9-slice frames from the interface pack (ui_assets.hpp). No GPU code here: render.cpp turns the
// list into textured, vertex-coloured quads (rendererDrawUi), and the PC tests draw the same list with a software
// rasteriser (tests/ui_raster.cpp). Origin top-left, colours 0xAABBGGRR; the top screen is 400x240, the touch
// screen 320x240.
#pragma once
#include <stdint.h>
#include <string.h>

#include <string>
#include <vector>

#include "ui_assets.hpp"

constexpr int kHudW = 400, kHudH = 240;
// WoWVita: quad coordinates are stored in 1/kHudSub pixels (uiDraw scales its projection to match), so text can be drawn
// at sizes between whole pixels (HudList::textScaled) and stays sharp with the HD fonts.
constexpr int kHudSub = 4;
// WoWVita UI scale: the in-world HUD is laid out on a canvas of hudW() x hudH() (400x240 / scale) and drawn over the whole
// top screen - below 1 everything is smaller, anchored to its edge as before. Set once a frame from the settings.
void hudSetScale(float s);
float hudScale();
int hudW();
int hudH();
// WoWVita: the touch buttons on the top screen (the micro menu, L2 / R2) have their own scale and canvas: they must stay
// big enough to hit whatever the HUD's size. hudUseTouchCanvas(true) makes hudW / hudH the touch canvas until false.
void hudSetTouchScale(float s);
float hudTouchScale();
int hudTouchW();
int hudTouchH();
void hudUseTouchCanvas(bool on);
constexpr int kTouchW = 320, kTouchH = 240;

// mode: how the texture combines with the colour
enum HudMode : uint8_t { kHudFlat = 0, kHudAlpha = 1, kHudImage = 2, kHudAdd = 3 };

struct HudQuad {
    int16_t x0, y0, x1, y1;       // 1/kHudSub pixels
    uint16_t u0, v0, u1, v1;      // 1/kHudSub texels of 'tex' (WoWVita)
    uint32_t color;               // 0xAABBGGRR
    uint16_t tex;                 // ui::kTex* id (0 = none)
    uint8_t mode;                 // HudMode: flat colour, alpha of the texture x colour (fonts), texture x colour
    uint8_t pad;
};

constexpr uint32_t hudRgba(int r, int g, int b, int a = 255) {
    return ((uint32_t)a << 24) | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
}
// 6.63: the colour of the k-th followed quest (its area on the map, its square in the log and the legend)
constexpr uint32_t questSlotColor(int k, int a = 255) {
    return k == 0 ? hudRgba(255, 200, 40, a) : k == 1 ? hudRgba(60, 210, 255, a) : k == 2 ? hudRgba(90, 230, 90, a)
         : k == 3 ? hudRgba(235, 90, 235, a) : hudRgba(255, 130, 40, a);
}
constexpr uint32_t hudAlpha(uint32_t c, int a) { return (c & 0x00FFFFFFu) | ((uint32_t)a << 24); }

struct HudList {
    std::vector<HudQuad> q;
    // Everything added afterwards is clipped to this rectangle (pictures keep their texture mapping).
    void clip(int x, int y, int w, int h) { cx0 = x; cy0 = y; cx1 = x + w; cy1 = y + h; }
    void noClip() { cx0 = cy0 = -8000; cx1 = cy1 = 8000; }   // (WoWVita: int16 quarter pixels hold +-8191)
    // Alpha of everything added afterwards is scaled by fade/255 (the top HUD dims out of combat).
    int fade = 255;

    void clear() { q.clear(); noClip(); fade = 255; }
    void rect(int x, int y, int w, int h, uint32_t color);
    void outline(int x, int y, int w, int h, uint32_t color);                 // 1 px frame inside the rectangle
    // A bar: dark border, background, fill 0..1 from the left.
    void bar(int x, int y, int w, int h, float fill, uint32_t fillColor, uint32_t back = hudRgba(0, 0, 0, 170));
    // Text (UTF-8) with the line top at y. Missing glyphs show as '?'. Returns the width in pixels.
    int text(int x, int y, const std::string& s, uint32_t color, bool shadow = true, ui::Font f = ui::Font::Small);
    int textCentered(int cx, int y, const std::string& s, uint32_t color, bool shadow = true, ui::Font f = ui::Font::Small);
    int textRight(int xRight, int y, const std::string& s, uint32_t color, bool shadow = true, ui::Font f = ui::Font::Small);
    // A line that does not fit maxW loses characters at the end and gets "..": returns what was drawn.
    std::string textFit(int x, int y, const std::string& s, int maxW, uint32_t color, bool shadow = true, ui::Font f = ui::Font::Small);
    // C'Thun's whispers: the slimy font (whisper_font.h), lines centred on cx, the block's middle at cy; shadow behind.
    static int whisperWidth(const std::string& s);
    static std::vector<std::string> whisperWrap(const std::string& s, int maxW);
    void whisperText(int cx, int cy, const std::string& s, uint32_t color, int maxW);
    static int width(const std::string& s, ui::Font f = ui::Font::Small);
    static int lineHeight(ui::Font f = ui::Font::Small);
    static std::string fit(const std::string& s, int maxW, ui::Font f = ui::Font::Small);   // cut with ".."
    // Wraps at spaces so that no line is wider than maxW pixels (overlong words are cut).
    static std::vector<std::string> wrap(const std::string& s, int maxW, ui::Font f = ui::Font::Small);

    // Pictures: the whole image stretched to w x h; a part of it (fractions of the source rectangle); a 9-slice
    // frame (corners kept, edges and centre stretched; without margins = image()). Nothing when !im.ok().
    void image(int x, int y, int w, int h, const ui::Image& im, uint32_t color = 0xFFFFFFFFu);
    // 7.17: the picture added to what is under it (a glow: black in it adds nothing), alpha = its colour's alpha
    void imageAdd(int x, int y, int w, int h, const ui::Image& im, uint32_t color = 0xFFFFFFFFu);
    void imagePart(int x, int y, int w, int h, const ui::Image& im, float fx0, float fy0, float fx1, float fy1,
                   uint32_t color = 0xFFFFFFFFu);
    void nine(int x, int y, int w, int h, const ui::Image& im, uint32_t color = 0xFFFFFFFFu, bool centre = true);

    // WoWVita: text at k times the font's size (k < 1: smaller, placed to the sub-pixel); width and line height scale alike
    int textScaled(int x, int y, const std::string& s, uint32_t color, float k, bool shadow = true, ui::Font f = ui::Font::Small);
    static int fitTracker(std::string& text, int limit);
    static int widthScaled(const std::string& s, float k, ui::Font f = ui::Font::Small);

    // A round shape is up to a hundred and thirty rows, the same ones in every frame (the minimap's rings, the portraits): the
    // quads `build` adds are kept and copied while the key, the fade and the clipping are what they were. The key names
    // everything the shape is made from.
    struct ShapeKey {
        float x = 0, y = 0, r = 0;
        uint32_t color = 0;
        uint16_t tex = 0, ix = 0, iy = 0, iw = 0, ih = 0;
        uint16_t kind = 0;
    };
    template <class Build> void kept(const ShapeKey& key, Build build) {
        struct Full { ShapeKey k; int fade, cx0, cy0, cx1, cy1; };
        struct Entry { Full f; bool used; std::vector<HudQuad> quads; };
        static_assert(sizeof(ShapeKey) == 28 && sizeof(Full) == 48, "compared as bytes: no gaps");
        static Entry table[64];
        const Full f = {key, fade, cx0, cy0, cx1, cy1};
        uint32_t w[12], h = 0;
        memcpy(w, &f, sizeof w);
        for (uint32_t v : w) h = (h ^ v) * 16777619u;
        Entry& e = table[(h ^ (h >> 15)) & 63];
        if (e.used && !memcmp(&e.f, &f, sizeof f)) { q.insert(q.end(), e.quads.begin(), e.quads.end()); return; }
        const size_t at = q.size();
        build();
        e.quads.assign(q.begin() + (std::ptrdiff_t)at, q.end());
        e.f = f;
        e.used = true;
    }

    // low level: one quad, clipped and faded
    void quad(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1, uint32_t color, uint16_t tex, uint8_t mode);
    void quadF(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t color, uint16_t tex, uint8_t mode);
    // WoWVita: part of a picture at a sub-pixel place, sampled to the sub-texel (the minimap)
    void imagePartF(float x, float y, float w, float h, const ui::Image& im, float fx0, float fy0, float fx1, float fy1,
                    uint32_t color = 0xFFFFFFFFu);

private:
    int cx0 = -8000, cy0 = -8000, cx1 = 8000, cy1 = 8000;
};
