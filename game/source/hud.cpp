#include <functional>
#include "hud.hpp"
#include "whisper_font.h"

#include <algorithm>
#include <cmath>

namespace {
// A glyph and the texture it is in: the size's font, else the built-in font of the size (signs a converted pack may lack,
// the PS Vita's button signs among them), else a near sign the font has, else the font's '?'.
struct Gl {
    const W3dUiGlyph* g;
    uint16_t tex;
    int scale = 1;   // WoWVita: atlas texels per layout pixel (HD fonts)
};
Gl glyphOf(const ui::FontView& f, ui::Font which, uint32_t cp) {
    if (const W3dUiGlyph* g = f.find(cp)) return {g, f.tex, f.scale};
    if (cp == 0xA0) return {f.find(' '), f.tex, f.scale};
    if (cp == 0x401) return {f.find(0x415), f.tex, f.scale};   // Yo without its dots rather than '?'
    if (cp == 0x451) return {f.find(0x435), f.tex, f.scale};
    const ui::FontView& b = ui::assets().builtinFont(which);
    if (b.glyphs != f.glyphs)
        if (const W3dUiGlyph* g = b.find(cp)) return {g, b.tex, 1};
    // 7.03: arrows the game's fonts lack (FRIZQT and its fallbacks have ▲ ▼ but no ◀ ▶: the pager showed '?'): the nearest one
    // the font has, an ASCII bracket at worst
    struct Alt { uint32_t cp, a, b; };
    static const Alt kAlt[] = {
        // 7.15: accented letters when the font (the stub one / an old ui.w3dp) has no Latin-1 glyphs: the base letter.
        {0xE1, 'a', 'a'}, {0xE0, 'a', 'a'}, {0xE2, 'a', 'a'}, {0xE4, 'a', 'a'}, {0xE3, 'a', 'a'}, {0xE5, 'a', 'a'},
        {0xC1, 'A', 'A'}, {0xC0, 'A', 'A'}, {0xC2, 'A', 'A'}, {0xC4, 'A', 'A'}, {0xC3, 'A', 'A'}, {0xC5, 'A', 'A'},
        {0xE9, 'e', 'e'}, {0xE8, 'e', 'e'}, {0xEA, 'e', 'e'}, {0xEB, 'e', 'e'},
        {0xC9, 'E', 'E'}, {0xC8, 'E', 'E'}, {0xCA, 'E', 'E'}, {0xCB, 'E', 'E'},
        {0xED, 'i', 'i'}, {0xEC, 'i', 'i'}, {0xEE, 'i', 'i'}, {0xEF, 'i', 'i'},
        {0xCD, 'I', 'I'}, {0xCC, 'I', 'I'}, {0xCE, 'I', 'I'}, {0xCF, 'I', 'I'},
        {0xF3, 'o', 'o'}, {0xF2, 'o', 'o'}, {0xF4, 'o', 'o'}, {0xF6, 'o', 'o'}, {0xF5, 'o', 'o'}, {0xF8, 'o', 'o'},
        {0xD3, 'O', 'O'}, {0xD2, 'O', 'O'}, {0xD4, 'O', 'O'}, {0xD6, 'O', 'O'}, {0xD5, 'O', 'O'}, {0xD8, 'O', 'O'},
        {0xFA, 'u', 'u'}, {0xF9, 'u', 'u'}, {0xFB, 'u', 'u'}, {0xFC, 'u', 'u'},
        {0xDA, 'U', 'U'}, {0xD9, 'U', 'U'}, {0xDB, 'U', 'U'}, {0xDC, 'U', 'U'},
        {0xF1, 'n', 'n'}, {0xD1, 'N', 'N'}, {0xE7, 'c', 'c'}, {0xC7, 'C', 'C'}, {0xDF, 's', 's'},
        {0xE6, 'a', 'a'}, {0xC6, 'A', 'A'}, {0x153, 'o', 'o'}, {0x152, 'O', 'O'}, {0xBF, '?', '?'}, {0xA1, '!', '!'},
        {0xBA, 'o', 'o'}, {0xAA, 'a', 'a'},   // the Spanish/Portuguese ordinal signs (4.º / 4º): a small o/a, not '?'
        // curly quotes / apostrophe and German low-high quotes when the pack's font lacks them: the ASCII sign, not '?'
        {0x2018, '\'', '\''}, {0x2019, '\'', '\''}, {0x201A, ',', ','}, {0x201C, '"', '"'}, {0x201D, '"', '"'},
        {0x201E, '"', '"'}, {0x2039, '<', '<'}, {0x203A, '>', '>'}, {0x178, 'Y', 'Y'},
        {0x25C0, 0x2190, '<'}, {0x25B6, 0x2192, '>'}, {0x25B2, 0x2191, '^'}, {0x25BC, 0x2193, 'v'},
        {0x2190, 0x25C0, '<'}, {0x2192, 0x25B6, '>'}, {0x2191, 0x25B2, '^'}, {0x2193, 0x25BC, 'v'}};
    for (const Alt& a : kAlt)
        if (a.cp == cp) {
            if (const W3dUiGlyph* g = f.find(a.a)) return {g, f.tex, f.scale};
            if (const W3dUiGlyph* g = f.find(a.b)) return {g, f.tex, f.scale};
        }
    return {f.find('?'), f.tex, f.scale};
}
}  // namespace

namespace {
float g_hudScale = 1.0f;
int g_hudW = kHudW, g_hudH = kHudH;
}
void hudSetScale(float s) {
    s = std::clamp(s, 0.5f, 1.5f);
    g_hudScale = s;
    g_hudW = (int)(kHudW / s + 0.5f);
    g_hudH = (int)(kHudH / s + 0.5f);
}
float hudScale() { return g_hudScale; }
namespace {
float g_touchScale = 1.0f;
int g_touchW = kHudW, g_touchH = kHudH;
bool g_onTouch = false;
}
int hudW() { return g_onTouch ? g_touchW : g_hudW; }
int hudH() { return g_onTouch ? g_touchH : g_hudH; }
void hudSetTouchScale(float s) {
    s = std::clamp(s, 0.5f, 1.5f);
    g_touchScale = s;
    g_touchW = (int)(kHudW / s + 0.5f);
    g_touchH = (int)(kHudH / s + 0.5f);
}
float hudTouchScale() { return g_touchScale; }
int hudTouchW() { return g_touchW; }
int hudTouchH() { return g_touchH; }
void hudUseTouchCanvas(bool on) { g_onTouch = on; }

// lround without the library call, eight times a quad (the same result for everything a HUD can hold: |v| < 2^23)
static inline int roundHalfAway(float v) {
    const int i = (int)v;
    const float f = v - (float)i;
    return i + (f >= 0.5f) - (f <= -0.5f);
}

void HudList::quad(int x0, int y0, int x1, int y1, int u0, int v0, int u1, int v1, uint32_t color, uint16_t tex, uint8_t mode) {
    quadF((float)x0, (float)y0, (float)x1, (float)y1, (float)u0, (float)v0, (float)u1, (float)v1, color, tex, mode);
}

void HudList::quadF(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1, uint32_t color, uint16_t tex, uint8_t mode) {
    if (x1 <= x0 || y1 <= y0) return;
    if (x0 < cx0 || y0 < cy0 || x1 > cx1 || y1 > cy1) {   // clip, moving the texture coordinates along
        if (x1 <= cx0 || y1 <= cy0 || x0 >= cx1 || y0 >= cy1) return;
        const float du = (u1 - u0) / (x1 - x0), dv = (v1 - v0) / (y1 - y0);
        if (x0 < cx0) { u0 += (cx0 - x0) * du; x0 = (float)cx0; }
        if (x1 > cx1) { u1 -= (x1 - cx1) * du; x1 = (float)cx1; }
        if (y0 < cy0) { v0 += (cy0 - y0) * dv; y0 = (float)cy0; }
        if (y1 > cy1) { v1 -= (y1 - cy1) * dv; y1 = (float)cy1; }
    }
    if (fade < 255) color = hudAlpha(color, (int)(color >> 24) * fade / 255);
    if ((color >> 24) == 0) return;
    auto sub = [](float v) { return (int16_t)roundHalfAway(v * kHudSub); };
    auto subU = [](float v) { return (uint16_t)std::max(0, roundHalfAway(v * kHudSub)); };
    q.push_back({sub(x0), sub(y0), sub(x1), sub(y1), subU(u0), subU(v0), subU(u1), subU(v1), color, tex, mode, 0});
}

void HudList::imagePartF(float x, float y, float w, float h, const ui::Image& im, float fx0, float fy0, float fx1, float fy1, uint32_t color) {
    if (!im.ok()) return;
    quadF(x, y, x + w, y + h, im.x + im.w * fx0, im.y + im.h * fy0, im.x + im.w * fx1, im.y + im.h * fy1, color, im.tex, kHudImage);
}

// Cache by the current text, font and available width, never by quest ID.
// Refit at codepoint boundaries so UTF-8 labels are never cut mid-glyph.
int HudList::fitTracker(std::string& text, int limit) {
    const auto& font = ui::assets().font(ui::Font::Small);
    struct Entry {
        std::string source;
        const W3dUiGlyph* glyphs = nullptr;
        size_t bytes = 0;
        int limit = 0, width = 0;
    };
    static Entry cache[64];
    auto& e = cache[(std::hash<std::string>{}(text)^size_t(limit))%64];
    if (e.limit!=limit || e.glyphs!=font.glyphs || e.source!=text) {
        e.source=text; e.limit=limit; e.glyphs=font.glyphs;
        e.bytes=0;
        float w=0;
        for (size_t i=0; i<text.size();) {
            const auto* g=glyphOf(font,ui::Font::Small,ui::nextCodepoint(text,i)).g;
            const float next=w+(g ? g->advance*0.82f : 0.0f);
            if (e.bytes && next>limit) break;
            w=next;
            e.bytes=i;
        }
        e.width=(int)std::ceil(w);
    }
    text.resize(e.bytes);
    return e.width;
}

int HudList::widthScaled(const std::string& s, float k, ui::Font f) {
    const ui::FontView& fv = ui::assets().font(f);
    float w = 0;
    for (size_t i = 0; i < s.size();) {
        const W3dUiGlyph* g = glyphOf(fv, f, ui::nextCodepoint(s, i)).g;
        if (g) w += g->advance * k;
    }
    return (int)std::ceil(w);
}

int HudList::textScaled(int x, int y, const std::string& s, uint32_t color, float k, bool shadow, ui::Font f) {
    if (k > 0.99f && k < 1.01f) return text(x, y, s, color, shadow, f);
    const ui::FontView& fv = ui::assets().font(f);
    const uint32_t black = hudRgba(0, 0, 0, (int)(color >> 24) * 200 / 255);
    float width = 0;
    for (int pass = shadow ? 0 : 1; pass < 2; ++pass) {
        const float off = pass == 0 ? std::max(0.5f, k) : 0.0f;
        float pen = x + off;
        const float py = y + off;
        for (size_t i = 0; i < s.size();) {
            const Gl gl = glyphOf(fv, f, ui::nextCodepoint(s, i));
            const W3dUiGlyph* g = gl.g;
            if (!g) continue;
            if (g->w && g->h) {
                const float gx = pen + g->xoff * k, gy = py + g->yoff * k;
                quadF(gx, gy, gx + g->w * k / gl.scale, gy + g->h * k / gl.scale, g->x, g->y, g->x + g->w, g->y + g->h,
                      pass == 0 ? black : color, gl.tex, kHudAlpha);
            }
            pen += g->advance * k;
        }
        width = pen - x - off;
    }
    return (int)std::ceil(width);
}

void HudList::rect(int x, int y, int w, int h, uint32_t color) {
    if (w <= 0 || h <= 0) return;
    quad(x, y, x + w, y + h, 0, 0, 0, 0, color, ui::kTexNone, kHudFlat);
}

void HudList::outline(int x, int y, int w, int h, uint32_t color) {
    rect(x, y, w, 1, color);
    rect(x, y + h - 1, w, 1, color);
    rect(x, y + 1, 1, h - 2, color);
    rect(x + w - 1, y + 1, 1, h - 2, color);
}

void HudList::bar(int x, int y, int w, int h, float fill, uint32_t fillColor, uint32_t back) {
    rect(x - 1, y - 1, w + 2, h + 2, hudRgba(0, 0, 0, 200));
    rect(x, y, w, h, back);
    fill = std::clamp(fill, 0.0f, 1.0f);
    int fw = (int)(fill * (float)w + 0.5f);
    if (fill > 0 && fw < 1) fw = 1;
    ui::Image tex = ui::assets().sprite("bar");
    if (tex.ok()) imagePart(x, y, fw, h, tex, 0, 0, w ? (float)fw / (float)w : 0, 1, fillColor);
    else {
        rect(x, y, fw, h, fillColor);
        if (h >= 5) rect(x, y, fw, 1, hudAlpha(0xFFFFFFFFu, 70));   // a highlight: reads as a bar, not a box
    }
}

int HudList::lineHeight(ui::Font f) { return ui::assets().font(f).lineHeight; }

int HudList::width(const std::string& s, ui::Font f) {
    const ui::FontView& fv = ui::assets().font(f);
    int w = 0;
    for (size_t i = 0; i < s.size();) {
        const W3dUiGlyph* g = glyphOf(fv, f, ui::nextCodepoint(s, i)).g;
        if (g) w += g->advance;
    }
    return w;
}

int HudList::text(int x, int y, const std::string& s, uint32_t color, bool shadow, ui::Font f) {
    const ui::FontView& fv = ui::assets().font(f);
    const uint32_t black = hudRgba(0, 0, 0, (int)(color >> 24) * 200 / 255);
    int width = 0;
    for (int pass = shadow ? 0 : 1; pass < 2; ++pass) {
        int pen = x + (pass == 0 ? 1 : 0), py = y + (pass == 0 ? 1 : 0);
        for (size_t i = 0; i < s.size();) {
            const Gl gl = glyphOf(fv, f, ui::nextCodepoint(s, i));
            const W3dUiGlyph* g = gl.g;
            if (!g) continue;
            if (g->w && g->h) {
                int gx = pen + g->xoff, gy = py + g->yoff;
                quad(gx, gy, gx + g->w / gl.scale, gy + g->h / gl.scale, g->x, g->y, g->x + g->w, g->y + g->h, pass == 0 ? black : color,
                     gl.tex, kHudAlpha);
            }
            pen += g->advance;
        }
        width = pen - x - (pass == 0 ? 1 : 0);
    }
    return width;
}

int HudList::whisperWidth(const std::string& s) {
    int w = 0;
    for (unsigned char c : s) w += kWhisperGlyphs[(c >= 32 && c < 127 ? c : '?') - 32].advance;
    return w;
}

std::vector<std::string> HudList::whisperWrap(const std::string& s, int maxW) {
    std::vector<std::string> out;
    std::string line;
    for (size_t i = 0; i < s.size();) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        const std::string word = s.substr(i, j - i);
        const std::string cand = line.empty() ? word : line + " " + word;
        if (!line.empty() && whisperWidth(cand) > maxW) { out.push_back(line); line = word; }
        else line = cand;
        i = j + 1;
    }
    if (!line.empty()) out.push_back(line);
    if (out.size() == 2) {   // two rows: move the break to where the rows are most even
        const std::string all = out[0] + " " + out[1];
        int best = whisperWidth(all) + 1;
        std::string a = out[0], b = out[1];
        for (size_t i = all.find(' '); i != std::string::npos; i = all.find(' ', i + 1)) {
            const std::string x = all.substr(0, i), y = all.substr(i + 1);
            const int m = std::max(whisperWidth(x), whisperWidth(y));
            if (m <= maxW && m < best) { best = m; a = x; b = y; }
        }
        out[0] = a; out[1] = b;
    }
    return out;
}

void HudList::whisperText(int cx, int cy, const std::string& s, uint32_t color, int maxW) {
    const std::vector<std::string> lines = whisperWrap(s, maxW);
    const int lh = WHISPER_FONT_LINE;
    int y = cy - (int)lines.size() * lh / 2;
    const uint32_t black = hudRgba(0, 0, 0, color >> 24);   // a solid outline, as opaque as the letters
    static const int kOut[9][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}, {0, 0}};   // the last: the letters
    for (const std::string& ln : lines) {
        for (int pass = 0; pass < 9; ++pass) {
            const int dx = pass == 8 ? 0 : kOut[pass][0], dy = pass == 8 ? 0 : kOut[pass][1];
            int pen = cx - whisperWidth(ln) / 2 + dx;
            const int base = y + WHISPER_FONT_ASCENT + dy;
            for (unsigned char c : ln) {
                const WhisperGlyph& g = kWhisperGlyphs[(c >= 32 && c < 127 ? c : '?') - 32];
                if (g.w && g.h)
                    quad(pen + g.xoff, base + g.yoff, pen + g.xoff + g.w, base + g.yoff + g.h, g.x, g.y, g.x + g.w, g.y + g.h,
                         pass == 8 ? color : black, ui::kTexWhisperFont, kHudAlpha);
                pen += g.advance;
            }
        }
        y += lh;
    }
}

int HudList::textCentered(int cx, int y, const std::string& s, uint32_t color, bool shadow, ui::Font f) {
    return text(cx - width(s, f) / 2, y, s, color, shadow, f);
}

int HudList::textRight(int xRight, int y, const std::string& s, uint32_t color, bool shadow, ui::Font f) {
    return text(xRight - width(s, f), y, s, color, shadow, f);
}

std::string HudList::fit(const std::string& s, int maxW, ui::Font f) {
    // One pass that stops once the budget is spent: measuring the whole
    // string first made a server-supplied overlong name cost its full
    // length on every frame (nameplates fit to 150px).
    const int dots = width("..", f);
    const ui::FontView& fv = ui::assets().font(f);
    int w = 0;
    size_t i = 0, fitEnd = 0;
    while (i < s.size() && i < 4096) {
        const W3dUiGlyph* g = glyphOf(fv, f, ui::nextCodepoint(s, i)).g;
        const int a = g ? g->advance : 0;
        if (w + a > maxW) {
            std::string out = s.substr(0, fitEnd);
            while (!out.empty() && out.back() == ' ') out.pop_back();
            return out + "..";
        }
        w += a;
        if (w + dots <= maxW) fitEnd = i;
    }
    if (i < s.size()) {   // absurdly long: it does not fit, whatever the glyphs say
        std::string out = s.substr(0, fitEnd);
        while (!out.empty() && out.back() == ' ') out.pop_back();
        return out + "..";
    }
    return s;
}

std::string HudList::textFit(int x, int y, const std::string& s, int maxW, uint32_t color, bool shadow, ui::Font f) {
    std::string t = fit(s, maxW, f);
    text(x, y, t, color, shadow, f);
    return t;
}

std::vector<std::string> HudList::wrap(const std::string& s, int maxW, ui::Font f) {
    // Linear: glyph advances are accumulated once per codepoint. The old
    // cutPoint re-measured width(substr) per codepoint, so one spaceless
    // 4096-byte word was quadratic — and chat re-wrapped it every frame.
    std::vector<std::string> out;
    if (maxW < 8) maxW = 8;
    const ui::FontView& fv = ui::assets().font(f);
    auto advanceOf = [&](const std::string& str, size_t& i) {
        const W3dUiGlyph* g = glyphOf(fv, f, ui::nextCodepoint(str, i)).g;
        return g ? g->advance : 0;
    };
    std::string line;
    int lineW = 0;
    const int spaceW = width(" ", f);
    auto flushLine = [&] {
        out.push_back(line);
        line.clear();
        lineW = 0;
    };
    size_t i = 0;
    while (i < s.size() && out.size() < 256) {
        if (s[i] == ' ') { ++i; continue; }
        if (s[i] == '\n') { ++i; flushLine(); continue; }
        const size_t wordStart = i;
        int wordW = 0;
        while (i < s.size() && s[i] != ' ' && s[i] != '\n') wordW += advanceOf(s, i);
        size_t at = wordStart;
        int leftW = wordW;
        // Cut an overlong word into maxW chunks (each codepoint measured once).
        while (leftW > maxW && out.size() < 256) {
            if (!line.empty()) flushLine();
            size_t j = at, chunkEnd = at;
            int chunkW = 0;
            while (j < i) {
                size_t k = j;
                const int a = advanceOf(s, k);
                if (chunkW + a > maxW && chunkEnd > at) break;
                chunkW += a;
                chunkEnd = k;
                j = k;
            }
            if (chunkEnd == at) chunkEnd = i;   // one glyph wider than the line: take the word whole
            out.push_back(s.substr(at, chunkEnd - at));
            leftW -= chunkW;
            at = chunkEnd;
            if (at >= i) break;
        }
        if (at >= i) continue;
        const int pieceW = leftW;
        if (!line.empty() && lineW + spaceW + pieceW > maxW) flushLine();
        if (!line.empty()) { line += ' '; lineW += spaceW; }
        line.append(s, at, i - at);
        lineW += pieceW;
    }
    if (!line.empty() || out.empty()) flushLine();
    return out;
}

void HudList::image(int x, int y, int w, int h, const ui::Image& im, uint32_t color) {
    if (!im.ok()) return;
    quad(x, y, x + w, y + h, im.x, im.y, im.x + im.w, im.y + im.h, color, im.tex, kHudImage);
}

void HudList::imageAdd(int x, int y, int w, int h, const ui::Image& im, uint32_t color) {
    if (!im.ok()) return;
    quad(x, y, x + w, y + h, im.x, im.y, im.x + im.w, im.y + im.h, color, im.tex, kHudAdd);
}

void HudList::imagePart(int x, int y, int w, int h, const ui::Image& im, float fx0, float fy0, float fx1, float fy1, uint32_t color) {
    if (!im.ok()) return;
    quad(x, y, x + w, y + h, im.x + (int)(im.w * fx0 + 0.5f), im.y + (int)(im.h * fy0 + 0.5f), im.x + (int)(im.w * fx1 + 0.5f),
         im.y + (int)(im.h * fy1 + 0.5f), color, im.tex, kHudImage);
}

void HudList::nine(int x, int y, int w, int h, const ui::Image& im, uint32_t color, bool centre) {
    if (!im.ok()) return;
    if (!im.l && !im.t && !im.r && !im.b) { image(x, y, w, h, im, color); return; }
    // screen margins = texture margins, shrunk when the frame is smaller than its corners
    int l = im.l, r = im.r, t = im.t, b = im.b;
    if (l + r > w) { l = w * l / std::max(1, l + r); r = w - l; }
    if (t + b > h) { t = h * t / std::max(1, t + b); b = h - t; }
    const int xs[4] = {x, x + l, x + w - r, x + w}, ys[4] = {y, y + t, y + h - b, y + h};
    const int us[4] = {im.x, im.x + im.l, im.x + im.w - im.r, im.x + im.w};
    const int vs[4] = {im.y, im.y + im.t, im.y + im.h - im.b, im.y + im.h};
    for (int j = 0; j < 3; ++j)
        for (int i = 0; i < 3; ++i) {
            if (i == 1 && j == 1 && !centre) continue;
            quad(xs[i], ys[j], xs[i + 1], ys[j + 1], us[i], vs[j], us[i + 1], vs[j + 1], color, im.tex, kHudImage);
        }
}
