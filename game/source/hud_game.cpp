#include <map>
#include <string.h>
#include "hud_game.hpp"
#include "buttons.hpp"
#include "nameplates.hpp"   // WoWVita: toggleable NPC/mob names
#include "companion_keys.hpp"   // rearSetSection: purple L2/R2, cyan L3/R3

#include <ctype.h>
#include <math.h>

#include <algorithm>
#include <cstdio>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "charsheet.hpp"
#include "chat_color.hpp"
#include "minimap_zoom.hpp"
#include "text.hpp"
#include "ui_style.hpp"

// WoWVita UI scale: this file lays the HUD out on the scaled canvas (hud.hpp hudW / hudH) - every edge-anchored position
// follows it; things at the bottom are placed from the bottom edge.
#define kHudW (hudW())
#define kHudH (hudH())

namespace {

using w3n::ObjType;
using w3n::WorldObject;

extern "C" int compatEnterIsCircle(void);
constexpr uint32_t kWhite = hudRgba(255, 255, 255), kGrey = hudRgba(160, 160, 160);
constexpr uint32_t kPanel = hudRgba(8, 8, 16, 150);
// gold chrome follows the UI theme (ui_style palette: gold, or pale steel in dark mode)
uint32_t kGoldC() { return ui::kGold; }
uint32_t kBorderC() { return ui::kFrameDim; }
// WoWVita micro menu: 8 buttons between the crossbars, over the experience bar
constexpr int kMicroW = 20, kMicroH = 20, kMicroStep = 22;
#define kMicroX ((kHudW - (8 * kMicroStep - 2)) / 2)
#define kMicroY (kHudH - 26)

std::string ascii(const std::string& s) { return s; }   // UI stage 1: UTF-8 fonts


// Name colour like the original's reaction colours (stage 5.12: by faction; without factions.txt NPCs with functions
// are green and other creatures "neutral" yellow): hostile red, unfriendly orange, neutral yellow, friendly green;
// players of our side blue, enemy players red.
uint32_t unitColor(const w3n::GameSession& g, const WorldObject& o) {
    if (o.dead()) return hudRgba(150, 150, 150);
    if (g.duel.fighting && o.guid == g.duel.opponent) return hudRgba(255, 70, 60);   // UI stage 9: our duel opponent
    const w3n::Rank r = g.shownReaction(o);
    if (o.type == ObjType::Player) return (uint8_t)r <= (uint8_t)w3n::Rank::Hostile ? hudRgba(255, 70, 60) : hudRgba(110, 170, 255);
    if ((uint8_t)r <= (uint8_t)w3n::Rank::Hostile) return hudRgba(255, 60, 50);
    if (r == w3n::Rank::Unfriendly) return hudRgba(255, 130, 40);
    if (r == w3n::Rank::Neutral) return hudRgba(255, 210, 40);
    return hudRgba(80, 230, 80);
}

uint32_t powerColor(uint8_t type) {
    switch (type) {
        case 1: return hudRgba(215, 40, 40);     // rage
        case 2: return hudRgba(215, 130, 40);    // focus
        case 3: return hudRgba(235, 225, 40);    // energy
        default: return hudRgba(40, 80, 235);    // mana
    }
}

std::string num(uint32_t v) { return std::to_string(v); }


void panel(HudList& l, int x, int y, int w, int h) {
    l.rect(x, y, w, h, kPanel);
    l.outline(x, y, w, h, kBorderC());
}

struct Power { uint8_t type; uint32_t cur, max; };
Power powerOf(const WorldObject& o) {
    Power p{0, 0, 0};
    p.type = (uint8_t)((o.field(w3n::UF::UNIT_BYTES_0) >> 24) & 0xFF);
    if (p.type > 3) p.type = 0;
    p.cur = o.field(w3n::UF::UNIT_POWER1 + p.type);
    p.max = o.field(w3n::UF::UNIT_MAXPOWER1 + p.type);
    if (p.type == 1) { p.cur /= 10; p.max /= 10; }
    return p;
}

static std::map<uint64_t, uint32_t> auraTop_;   // WoWVita: per buff, the longest time seen (for the sand glass fill)

// Buffs / debuffs (stage 5.16) as small tiles: initials of the spell name, gold border for buffs, red for debuffs,
// stacks in the corner, seconds left (ours only) under the tile.
std::string auraInitials(const std::string& name) {
    std::string out;
    size_t i = 0;
    while (i < name.size() && out.size() < 2) {
        while (i < name.size() && !isalnum((unsigned char)name[i])) ++i;
        size_t j = i;
        while (j < name.size() && isalnum((unsigned char)name[j])) ++j;
        std::string w = name.substr(i, j - i);
        if (!w.empty() && w != "of" && w != "the" && w != "and") out += (char)toupper((unsigned char)w[0]);
        i = j;
    }
    if (out.size() == 1) {   // one word: two letters of it
        for (char c : name) if (isalpha((unsigned char)c) && out.size() < 2 && (char)toupper((unsigned char)c) != out[0]) { out += (char)tolower((unsigned char)c); break; }
    }
    return out.empty() ? "?" : out;
}


// ---------------------------------------------------------------- unit frames (UI stage 8)
// The original's frame art (Interface\TargetingFrame\UI-TargetingFrame, skin sprite "unitframe": the 232 x 100 pixels from
// u = 24 of the 256 x 128 texture) is laid out the target's way round - portrait on the right, name and bars on the left;
// the player's frame is its mirror. Positions below are pixels of that texture (PlayerFrame.xml / TargetFrame.xml), drawn
// at kFrameScale. Without the sprite (the stub skin) the same layout is drawn with flat shapes.
constexpr int kZoomX = 22, kZoomY = 42;   // WoWVita: the camera zoom buttons (the empty strip under the player frame)
constexpr float kFrameScale = 0.55f;   // (0.72 was too big on the 3DS screen)
constexpr int kPlayerFrameX = -9, kTargetFrameX = 124, kFrameY = -3;
constexpr float kPortraitCx = 182, kPortraitCy = 44, kPortraitR = 31;   // the round hole of the portrait
constexpr float kLevelCx = 203, kLevelCy = 66.5f;                        // the level's small circle
constexpr float kBarX0 = 31, kBarX1 = 150;                               // name background and bars
constexpr float kNameY0 = 22, kHealthY0 = 41, kHealthY1 = 52, kManaY1 = 64;

struct FrameGeo {
    int x0, y0;
    bool mirror;
    float x(float tx) const { return mirror ? x0 + (256.0f - tx) * kFrameScale : x0 + (tx - 24.0f) * kFrameScale; }
    float y(float ty) const { return y0 + ty * kFrameScale; }
    // a rectangle of texture pixels -> screen (x, y, w, h)
    void rect(float tx0, float ty0, float tx1, float ty1, int* rx, int* ry, int* rw, int* rh) const {
        const float a = x(tx0), b = x(tx1);
        *rx = (int)lroundf(std::min(a, b));
        *ry = (int)lroundf(y(ty0));
        *rw = (int)lroundf(std::max(a, b)) - *rx;
        *rh = (int)lroundf(y(ty1)) - *ry;
    }
};

// A filled circle of 1-pixel rows; with a picture, the picture cut round (the portrait), mirrored when flipU.
void discRows(HudList& l, float cx, float cy, float r, uint32_t color, const ui::Image* im, bool flipU) {
    for (int y = (int)floorf(cy - r); y < (int)ceilf(cy + r); ++y) {
        const float yc = (float)y + 0.5f - cy;
        if (fabsf(yc) >= r) continue;
        const float hw = sqrtf(r * r - yc * yc);
        const int x0 = (int)lroundf(cx - hw), x1 = (int)lroundf(cx + hw);
        if (x1 <= x0) continue;
        if (!im) { l.rect(x0, y, x1 - x0, 1, color); continue; }
        float u0 = ((float)x0 - (cx - r)) / (2 * r), u1 = ((float)x1 - (cx - r)) / (2 * r);
        const float v0 = ((float)y - (cy - r)) / (2 * r), v1 = ((float)y + 1 - (cy - r)) / (2 * r);
        if (flipU) { u0 = 1 - u0; u1 = 1 - u1; }
        l.imagePart(x0, y, x1 - x0, 1, *im, u0, v0, u1, v1, color);
    }
}

void disc(HudList& l, float cx, float cy, float r, uint32_t color, const ui::Image* im = nullptr, bool flipU = false) {
    HudList::ShapeKey k;
    k.x = cx; k.y = cy; k.r = r; k.color = color;
    k.kind = (uint16_t)(2 | (im ? 4 : 0) | (flipU ? 8 : 0) | (im && im->ok() ? 16 : 0));
    if (im) { k.tex = im->tex; k.ix = im->x; k.iy = im->y; k.iw = im->w; k.ih = im->h; }
    l.kept(k, [&] { discRows(l, cx, cy, r, color, im, flipU); });
}

// The level's colour against ours, like the original's GetDifficultyColor (1.12): red 5+ above, orange 3+, yellow within 2,
// green above the grey level, grey (no experience) below it.
uint32_t difficultyColor(uint32_t level, uint32_t mine) {
    const int d = (int)level - (int)mine;
    if (d >= 5) return hudRgba(255, 26, 26);
    if (d >= 3) return hudRgba(255, 128, 64);
    if (d >= -2) return ui::kGold;
    int grey = mine <= 5 ? 0 : mine <= 39 ? (int)mine - 5 - (int)mine / 10 : mine <= 59 ? (int)mine - 1 - (int)mine / 5 : (int)mine - 9;
    if ((int)level > grey) return hudRgba(64, 191, 64);
    return hudRgba(128, 128, 128);
}

// The name background's colour (the original's UnitSelectionColor): hostile red, unfriendly orange, neutral yellow,
// friendly green; players of our side blue; units tapped by someone else grey.
uint32_t selectionColor(const w3n::GameSession& g, const WorldObject& o) {
    const uint32_t dyn = o.field(w3n::UF::UNIT_DYNAMIC_FLAGS);
    if (o.type == ObjType::Unit && (dyn & 0x4) && !(dyn & 0x8)) return hudRgba(128, 128, 128);   // TAPPED, not by us
    if (g.duel.fighting && o.guid == g.duel.opponent) return hudRgba(255, 0, 0);
    const w3n::Rank r = g.shownReaction(o);
    if (o.type == ObjType::Player) return (uint8_t)r <= (uint8_t)w3n::Rank::Hostile ? hudRgba(255, 0, 0) : hudRgba(0, 0, 255);
    if ((uint8_t)r <= (uint8_t)w3n::Rank::Hostile) return hudRgba(255, 0, 0);
    if (r == w3n::Rank::Unfriendly) return hudRgba(255, 128, 0);
    if (r == w3n::Rank::Neutral) return hudRgba(255, 255, 0);
    return hudRgba(0, 255, 0);
}

void unitFrame(HudList& l, const HudInput& in, const WorldObject& u, bool player, int x0, int y0) {
    const w3n::GameSession& g = *in.game;
    const uint32_t now = in.nowMs;
    const FrameGeo fg{x0, y0, player};
    const WorldObject* me = g.objects.find(g.objects.self());
    const uint32_t dyn = u.field(w3n::UF::UNIT_DYNAMIC_FLAGS);
    const bool tappedByOther = !player && u.type == ObjType::Unit && (dyn & 0x4) && !(dyn & 0x8);
    const bool greyed = u.dead() || tappedByOther;
    const bool combat = player && g.inCombat();
    const bool resting = player && (u.field(w3n::UF::PLAYER_FLAGS) & 0x20) != 0;
    // which frame art: elite (and bosses) with the golden dragon, rare with the silver one
    const char* artName = "unitframe";
    if (!player && u.type == ObjType::Unit) {
        if (u.rank == 1 || u.rank == 3) artName = "unitframe_elite";
        else if (u.rank == 2) artName = "unitframe_rareelite";
        else if (u.rank == 4) artName = "unitframe_rare";
    }
    ui::Image art = ui::assets().sprite(artName);
    if (!art.ok() && u.rank == 2) art = ui::assets().sprite("unitframe_elite");
    if (!art.ok() && strcmp(artName, "unitframe") != 0) art = ui::assets().sprite("unitframe");
    const bool flat = !art.ok();
    const float pcx = fg.x(kPortraitCx), pcy = fg.y(kPortraitCy), pr = kPortraitR * kFrameScale;
    int bx, by, bw, bh;

    // the status glow behind the frame: red pulsing in combat, golden while resting (the original's UI-Player-Status)
    if (combat || resting) {
        const int a = combat ? 70 + (int)(50 * (0.5f + 0.5f * sinf((float)now * 0.006f))) : 45;
        const uint32_t c = combat ? hudRgba(255, 30, 20, a) : hudRgba(255, 210, 60, a);
        disc(l, pcx, pcy, pr + 4, c);
        fg.rect(kBarX0 - 3, kNameY0 - 2, kBarX1 + 2, kManaY1 + 3, &bx, &by, &bw, &bh);
        l.rect(bx, by, bw, bh, c);
    }
    // dark backing of the name and bars area (the original's PlayerFrameBackground, black at half)
    fg.rect(kBarX0, kNameY0, kBarX1, kManaY1, &bx, &by, &bw, &bh);
    l.rect(bx, by, bw, bh, hudRgba(0, 0, 0, 128));
    if (!player) {   // the target's name on its reaction colour
        fg.rect(kBarX0, kNameY0, kBarX1, kHealthY0, &bx, &by, &bw, &bh);
        l.rect(bx, by, bw, bh, hudAlpha(selectionColor(g, u), 150));
    }
    // ---- portrait: the rendered head (portrait.cpp), else the race's icon (players) or the name's initial
    if (flat) disc(l, pcx, pcy, pr + 3, ui::kFrameDim);
    disc(l, pcx, pcy, pr, hudRgba(10, 10, 14));
    const uint32_t tint = greyed ? hudRgba(110, 110, 110) : hudRgba(255, 255, 255);
    const ui::Image& pic = in.portrait[player ? 0 : 1];
    if (pic.ok()) {
        disc(l, pcx, pcy, pr, tint, &pic, player);   // ours looks towards our bars, like the target's towards its
    } else {
        ui::Image icon;
        if (u.type == ObjType::Player) {
            const uint32_t b0 = u.field(w3n::UF::UNIT_BYTES_0);
            const uint32_t race = b0 & 0xFF, gender = (b0 >> 16) & 0xFF;
            icon = ui::assets().namedIcon(("race_" + std::to_string(race * 2 + (gender & 1))).c_str());
        }
        if (icon.ok()) {
            disc(l, pcx, pcy, pr * 0.86f, tint, &icon);
        } else {
            std::string nm = u.self ? std::string(in.selfName) : u.name;
            std::string ini;
            size_t i = 0;
            if (!nm.empty()) { ui::nextCodepoint(nm, i); ini = nm.substr(0, i); }
            if (ini.empty()) ini = "?";
            const int lh = HudList::lineHeight(ui::Font::Large);
            l.textCentered((int)pcx, (int)(pcy - lh * 0.5f), ini, greyed ? kGrey : kGoldC(), true, ui::Font::Large);
        }
    }
    // ---- bars: health (green, grey when dead / tapped by someone else) and the power (mana, rage, energy)
    const uint32_t hp = u.health(), hpMax = u.maxHealth();
    fg.rect(kBarX0, kHealthY0, kBarX1, kHealthY1, &bx, &by, &bw, &bh);
    l.bar(bx, by, bw, bh, hpMax ? (float)hp / (float)hpMax : 0, greyed ? hudRgba(128, 128, 128) : hudRgba(0, 220, 0));
    char b[40];
    const w3n::Life life = player ? g.life() : w3n::Life::Alive;
    if (life == w3n::Life::Ghost) snprintf(b, sizeof b, "%s", ui::tr("Ghost", "Призрак"));
    else if (u.dead()) snprintf(b, sizeof b, "%s", ui::tr("Dead", "Мёртв"));
    else if (player || u.type == ObjType::Player || g.inParty(u.guid)) snprintf(b, sizeof b, "%u / %u", (unsigned)hp, (unsigned)hpMax);
    else snprintf(b, sizeof b, "%u%%", (unsigned)(hpMax ? ((uint64_t)hp * 100 + hpMax / 2) / hpMax : 0));
    const int th = HudList::lineHeight();
    l.textCentered(bx + bw / 2, by + bh / 2 - th / 2, b, kWhite);
    Power pw = powerOf(u);
    fg.rect(kBarX0, kHealthY1 + 1, kBarX1, kManaY1, &bx, &by, &bw, &bh);
    if (pw.max) {
        l.bar(bx, by, bw, bh, (float)pw.cur / (float)pw.max, powerColor(pw.type));
        if (player || u.type == ObjType::Player) {
            snprintf(b, sizeof b, "%u / %u", (unsigned)pw.cur, (unsigned)pw.max);
            l.textCentered(bx + bw / 2, by + bh / 2 - th / 2, b, kWhite);
        }
    } else {
        l.rect(bx, by, bw, bh, hudRgba(0, 0, 0, 120));
    }
    // ---- the art over it all (portrait ring, the level's circle, the borders of the bars), or flat borders
    if (!flat) {
        const float w = 232.0f * kFrameScale, h = 100.0f * kFrameScale;
        const int ax = player ? x0 : x0, ay = y0;
        if (player) l.imagePart(ax, ay, (int)lroundf(w), (int)lroundf(h), art, 1, 0, 0, 1);   // mirrored
        else l.image(ax, ay, (int)lroundf(w), (int)lroundf(h), art);
    } else {
        fg.rect(kBarX0 - 1, kNameY0 - 1, kBarX1 + 1, kManaY1 + 1, &bx, &by, &bw, &bh);
        l.outline(bx, by, bw, bh, kBorderC());
        if (u.rank && !player) {   // elite / rare without the art: a second ring, gold or silver
            const uint32_t rc = u.rank == 4 ? hudRgba(200, 200, 210) : hudRgba(255, 200, 40);
            for (int k = 0; k < 2; ++k) {
                const float rr = pr + 5 + k;
                for (int a = 0; a < 48; ++a) {
                    const float t = (float)a / 48.0f * 6.2831853f;
                    l.rect((int)(pcx + cosf(t) * rr), (int)(pcy + sinf(t) * rr), 1, 1, rc);
                }
            }
        }
        disc(l, fg.x(kLevelCx), fg.y(kLevelCy), 8.0f, ui::kFrameDim);
        disc(l, fg.x(kLevelCx), fg.y(kLevelCy), 6.5f, hudRgba(10, 10, 14));
    }
    // ---- name, level (or the combat / resting icon), party leader
    {
        const std::string nm = u.self ? std::string(in.selfName) : u.name.empty() ? std::string("...") : u.name;
        fg.rect(kBarX0, kNameY0, kBarX1, kHealthY0, &bx, &by, &bw, &bh);
        l.textCentered(bx + bw / 2, by + bh / 2 - th / 2, HudList::fit(nm, bw - 4), kGoldC());
    }
    const int lx = (int)lroundf(fg.x(kLevelCx)), ly = (int)lroundf(fg.y(kLevelCy));
    ui::Image state = combat ? ui::assets().sprite("state_combat") : resting ? ui::assets().sprite("state_rest") : ui::Image();
    if (state.ok()) {
        const int sz = (int)lroundf(31 * kFrameScale);
        l.image(lx - sz / 2, ly - sz / 2, sz, sz, state);
    } else {
        std::string lv = u.level() ? std::to_string(u.level()) : "??";
        uint32_t lc = kGoldC();
        bool skull = false;
        if (!player && me && u.level() && !u.self && g.canAttack(u)) {
            lc = difficultyColor(u.level(), me->level());
            skull = u.rank == 3 || u.level() >= me->level() + 10;
        }
        if (!player && !u.level()) skull = true;
        ui::Image sk = skull ? ui::assets().sprite("skull") : ui::Image();
        if (sk.ok()) l.image(lx - 6, ly - 6, 12, 12, sk);
        else {
            if (skull) { lv = "??"; lc = hudRgba(255, 26, 26); }
            if (combat) lc = hudRgba(255, 60, 50);
            else if (resting) lc = hudRgba(120, 200, 255);
            l.textCentered(lx, ly - th / 2, lv, lc);
        }
    }
    if (u.type == ObjType::Player && g.party.inGroup && g.party.leader == u.guid) {
        const int ix = (int)lroundf(fg.x(player ? 210.0f : 194.0f)), iy = (int)lroundf(fg.y(10));
        ui::Image crown = ui::assets().sprite("leader");
        if (crown.ok()) l.image(ix, iy, 12, 12, crown);
        else { disc(l, ix + 6.0f, iy + 6.0f, 5.5f, ui::kFrameDim); l.textCentered(ix + 6, iy, "L", kWhite, false); }
    }
}

// ---------------------------------------------------------------- party and pet frames (UI stage 13, WoWVita)
// The original's PartyMemberFrame / PetFrame, a bit smaller for the Vita: a round portrait, name, level, health and power,
// stacked under the player's frame, the pet FIRST, then the party (companions). A tap on a portrait targets it; the little
// button under the stack folds all of them away. (Portraits: the race's icon for players, the name's initial otherwise - the
// rendered head exists only for the player and the target.)
namespace {
struct PartyHit { int x, y, w, h; uint64_t guid; };
std::vector<PartyHit> g_partyHits;                 // filled while the HUD is drawn: the tappable portraits
int g_partyBtn[4] = {0, 0, 0, 0};                  // the fold button's rectangle (w = 0: none)
bool g_partyFolded = false;
constexpr int kPfW = 104, kPfH = 27, kPfStep = 28;

struct PfData {
    uint64_t guid = 0;
    std::string name;
    uint32_t level = 0, hp = 0, hpMax = 0, power = 0, powerMax = 0;
    uint8_t powerType = 0;
    bool known = false, online = true, dead = false, ghost = false, leader = false, pet = false;
    const WorldObject* obj = nullptr;
};

void partyFrame(HudList& l, const HudInput& in, const PfData& d, int x, int y) {
    const w3n::GameSession& g = *in.game;
    const bool tgt = g.target() == d.guid;
    const ui::Image art = ui::assets().sprite("unitframe");
    if (!art.ok()) {
        l.rect(x, y, kPfW, kPfH, hudRgba(0, 0, 0, 140));
        l.outline(x - 1, y - 1, kPfW + 2, kPfH + 2, tgt ? kGoldC() : kBorderC());
    }
    const bool grey = d.dead || d.ghost || !d.online;
    // Use the same texture coordinates as the player frame, with one transform
    // for both the artwork and its contents. Keep the compact stack height.
    const float sx = kPfW / 232.0f, sy = kPfH / 64.0f;
    const auto fx = [&](float u) { return x + (256.0f - u) * sx; };
    const auto fy = [&](float v) { return y + (v - 16.0f) * sy; };
    const float pcx = fx(kPortraitCx), pcy = fy(kPortraitCy), pr = kPortraitR * sy;
    if (!art.ok() || tgt) disc(l, pcx, pcy, pr + 1.5f, tgt ? kGoldC() : ui::kFrameDim);
    disc(l, pcx, pcy, pr, hudRgba(10, 10, 14));
    const uint32_t tint = grey ? hudRgba(110, 110, 110) : hudRgba(255, 255, 255);
    ui::Image icon;
    if (d.obj && d.obj->type == ObjType::Player) {
        const uint32_t b0 = d.obj->field(w3n::UF::UNIT_BYTES_0);
        if (in.companionClassIcons && !d.pet) icon = ui::assets().namedIcon(("class_" + std::to_string((b0 >> 8) & 0xFF)).c_str());
        if (!icon.ok()) icon = ui::assets().namedIcon(("race_" + std::to_string((b0 & 0xFF) * 2 + (((b0 >> 16) & 0xFF) & 1))).c_str());
    }
    if (icon.ok()) disc(l, pcx, pcy, pr * 0.86f, tint, &icon);
    else {
        size_t i = 0;
        std::string ini;
        if (!d.name.empty()) { ui::nextCodepoint(d.name, i); ini = d.name.substr(0, i); }
        if (ini.empty()) ini = "?";
        l.textCentered((int)pcx, (int)(pcy - HudList::lineHeight(ui::Font::Normal) * 0.5f), ini, grey ? kGrey : kGoldC(), true, ui::Font::Normal);
    }
    if (d.pet) {   // the hunter pet's mood: a dot on the portrait (1 unhappy, 2 content, 3 happy)
        const int mood = g.petHappiness();
        if (mood) {
            const uint32_t c = mood == 3 ? hudRgba(60, 230, 60) : mood == 2 ? hudRgba(255, 220, 40) : hudRgba(240, 50, 40);
            disc(l, pcx + 8, pcy + 8, 3.5f, hudRgba(0, 0, 0));
            disc(l, pcx + 8, pcy + 8, 2.5f, c);
        }
    }
    const int tx = (int)lroundf(fx(kBarX1)), tw = (int)lroundf(fx(kBarX0)) - tx;
    const std::string lv = d.level ? std::to_string(d.level) : "";
    std::string nm = (d.leader ? "◆" : "") + d.name;
    if (nm.empty()) nm = "...";
    l.text(tx, (int)fy(kNameY0), HudList::fit(nm, tw - HudList::width(lv) - 3), grey ? kGrey : d.leader ? kGoldC() : kWhite);
    const int by = (int)lroundf(fy(kHealthY0)), hh = (int)lroundf(fy(kHealthY1)) - by;
    l.rect(tx, by, tw, hh, hudRgba(0, 0, 0, 160));
    if (d.known && !grey && d.hpMax) l.bar(tx, by, tw, hh, std::min(1.0f, (float)d.hp / (float)d.hpMax), hudRgba(0, 220, 0));
    const char* state = !d.online ? ui::tr("Offline", "Не в сети") : d.ghost ? ui::tr("Ghost", "Призрак") : d.dead ? ui::tr("Dead", "Мёртв") : nullptr;
    if (d.pet && g.pet.active && !state) {   // what it was told, over its health bar
        if (!g.pet.enabled) state = ui::tr("away", "нет");
        else if (g.pet.react == w3n::kPetPassive) state = ui::tr("passive", "пассив.");
        else if (g.pet.command == w3n::kPetStay) state = ui::tr("stay", "стоять");
        else if (g.pet.command == w3n::kPetAttack) state = ui::tr("attack", "атака");
    }
    if (state) l.textCentered(tx + tw / 2, by - 1, state, kWhite, false);
    if (d.known && !grey && d.powerMax) l.bar(tx, (int)lroundf(fy(kHealthY1 + 1)), tw, (int)lroundf(fy(kManaY1)-fy(kHealthY1+1)), std::min(1.0f, (float)d.power / (float)d.powerMax), powerColor(d.powerType));
    if (art.ok()) {
        // Same mirrored player frame art, fitted to the existing compact party footprint.
        // Crop the unused outer texture margin; keep the portrait and bar borders.
        l.imagePart(x, y, kPfW, kPfH, art, 1, 0.16f, 0, 0.80f);
    }
    if (!lv.empty()) l.textCentered((int)fx(kLevelCx), (int)fy(kLevelCy) - HudList::lineHeight(ui::Font::Small)/2, lv, kGoldC(), true, ui::Font::Small);
    g_partyHits.push_back({(int)(pcx - pr) - 4, (int)(pcy - pr) - 4, (int)(2 * pr) + 8, (int)(2 * pr) + 8, d.guid});
}

void partyStack(HudList& l, const HudInput& in, int x, int y) {
    const w3n::GameSession& g = *in.game;
    g_partyHits.clear();
    g_partyBtn[2] = 0;
    std::vector<PfData> rows;
    if (const WorldObject* pu = g.petObject())   // the pet first
        if (pu->isUnitLike() && !pu->self) {
            PfData d;
            d.guid = pu->guid; d.name = g.petName(); d.level = pu->level(); d.hp = pu->health(); d.hpMax = pu->maxHealth();
            const Power pw = powerOf(*pu);
            d.power = pw.cur; d.powerMax = pw.max; d.powerType = (uint8_t)pw.type; d.known = true; d.dead = pu->dead(); d.pet = true; d.obj = pu;
            rows.push_back(d);
        }
    int shown = 0;
    for (const w3n::PartyMember& pm : g.party.members) {
        if (shown++ >= 4) break;   // (a raid: the groups page has the rest)
        const w3n::PartyMember v = g.memberView(pm);
        PfData d;
        d.guid = pm.guid; d.name = pm.name; d.level = v.level; d.hp = v.hp; d.hpMax = v.maxHp; d.power = v.power; d.powerMax = v.maxPower;
        d.powerType = v.powerType; d.known = v.statsKnown; d.online = pm.online(); d.ghost = (pm.status & 0x8) != 0;
        d.dead = (pm.status & 0x4) || (v.statsKnown && v.maxHp && !v.hp);
        d.leader = g.party.leader == pm.guid;
        d.obj = g.objects.find(pm.guid);
        rows.push_back(d);
    }
    if (rows.empty()) return;
    const int savedFade = l.fade;
    l.fade = savedFade * std::max(25, std::min(100, in.barOpacity)) / 100;   // as solid as a folded window's bar
    struct Restore { HudList& l; int f; ~Restore() { l.fade = f; } } restoreFade{l, savedFade};
    if (!g_partyFolded)
        for (const PfData& d : rows) { partyFrame(l, in, d, x, y); y += kPfStep; }
    // Right-align the fold button with the party frames, leaving the screen edge free.
    const int bw = 22, bh = 11;
    x += kPfW - bw;
    l.rect(x, y, bw, bh, hudRgba(0, 0, 0, 150));
    l.outline(x, y, bw, bh, kBorderC());
    l.textCentered(x + bw / 2, y, g_partyFolded ? "+" : "-", kGoldC(), false);
    g_partyBtn[0] = x - 3; g_partyBtn[1] = y - 3; g_partyBtn[2] = bw + 6; g_partyBtn[3] = bh + 6;
}
}  // namespace

// ---------------------------------------------------------------- cooldowns (UI stage 12)
// The original's clock: the time still to wait is a dark sector that shrinks clockwise from 12 o'clock; drawn as runs of
// 1-pixel rows (only quads here), over a circle (ConsolePort's round cells) or the square cell.
void cdSweep(HudList& l, int x, int y, int size, float frac, uint32_t color, bool round) {
    if (frac <= 0.0f) return;
    frac = std::min(frac, 1.0f);
    const float cx = x + size * 0.5f, cy = y + size * 0.5f, r = size * 0.5f, start = (1.0f - frac) * 6.2831853f;
    for (int py = y; py < y + size; ++py) {
        int runStart = -1;
        for (int px = x; px <= x + size; ++px) {
            bool dark = false;
            if (px < x + size) {
                const float dx = px + 0.5f - cx, dy = py + 0.5f - cy;
                if (!round || dx * dx + dy * dy <= r * r) {
                    float a = atan2f(dx, -dy);   // clockwise from straight up
                    if (a < 0) a += 6.2831853f;
                    dark = a >= start;
                }
            }
            if (dark && runStart < 0) runStart = px;
            if (!dark && runStart >= 0) { l.rect(runStart, py, px - runStart, 1, color); runStart = -1; }
        }
    }
}

// Time left as the cells show it: "1h", "3m", "12", "4" (seconds rounded up)
std::string cdText(uint32_t ms) {
    const unsigned s = (ms + 999) / 1000;
    if (s >= 3600) return std::to_string((s + 1799) / 3600) + "h";
    if (s >= 60) return std::to_string((s + 29) / 60) + "m";
    return std::to_string(s);
}

// One action cell's cooldown: the GCD as a light sweep, its own cooldown as a dark one with the time in big digits
// (red in the last 5 seconds, OmniCC-like), and a short bright flash when a cooldown of 2 s or more is over.
void cellCooldown(HudList& l, int x, int y, int cs, const HudBarCell& c, bool round, uint32_t now) {
    static std::unordered_map<uint32_t, uint32_t> lastCd, flashAt, fullSeen;
    if (!c.cdKey) return;
    uint32_t& full = fullSeen[c.cdKey];
    if (c.cdMs) full = std::max(full, c.cdMs);
    const uint32_t total = c.cdTotalMs ? std::max(c.cdTotalMs, c.cdMs) : full;
    if (c.cdMs) {
        cdSweep(l, x, y, cs, total ? (float)c.cdMs / (float)total : 1.0f, hudRgba(0, 0, 0, 175), round);
        if (c.cdMs >= 1000) {
            const std::string t = cdText(c.cdMs);
            const ui::Font f = t.size() <= 2 ? ui::Font::Normal : ui::Font::Small;
            const uint32_t col = c.cdMs <= 5000 ? hudRgba(255, 80, 60) : c.cdMs < 60000 ? ui::kYellow : kWhite;
            l.textCentered(x + cs / 2, y + cs / 2 - HudList::lineHeight(f) / 2, t, col, true, f);
        }
    } else if (c.gcdMs) {
        cdSweep(l, x, y, cs, (float)c.gcdMs / (float)w3n::kGlobalCooldownMs, hudRgba(0, 0, 0, 110), round);
    }
    uint32_t& last = lastCd[c.cdKey];
    if (last >= 2000 && c.cdMs == 0) flashAt[c.cdKey] = now ? now : 1;   // just became ready
    if (!c.cdMs) full = 0;
    last = c.cdMs;
    auto fl = flashAt.find(c.cdKey);
    if (fl != flashAt.end()) {
        const uint32_t age = now - fl->second;
        if (age > 450) flashAt.erase(fl);
        else {
            const int a = 230 - (int)age * 230 / 450, grow = (int)age * 5 / 450;
            if (round) disc(l, x + cs * 0.5f, y + cs * 0.5f, cs * 0.5f, hudRgba(255, 255, 220, a / 2));
            else l.rect(x, y, cs, cs, hudRgba(255, 255, 220, a / 2));
            l.outline(x - 1 - grow, y - 1 - grow, cs + 2 + 2 * grow, cs + 2 + 2 * grow, hudRgba(255, 240, 160, a));
        }
    }
}

}  // namespace

bool hudProject(const HudInput& in, const float w[3], float* sx, float* sy) {
    float cp = cosf(in.camPitch), sp = sinf(in.camPitch), cy = cosf(in.camYaw), sy_ = sinf(in.camYaw);
    float fwd[3] = {cp * cy, cp * sy_, sp};
    float right[3] = {sy_, -cy, 0.0f};
    float up[3] = {right[1] * fwd[2] - right[2] * fwd[1], right[2] * fwd[0] - right[0] * fwd[2],
                   right[0] * fwd[1] - right[1] * fwd[0]};
    float d[3] = {w[0] - in.camPos[0], w[1] - in.camPos[1], w[2] - in.camPos[2]};
    float zc = d[0] * fwd[0] + d[1] * fwd[1] + d[2] * fwd[2];
    if (zc < 0.6f) return false;
    float xc = d[0] * right[0] + d[1] * right[1] + d[2] * right[2];
    float yc = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
    const float t = 0.57735027f;   // tan(30 deg): 60 degree vertical field of view
    *sx = kHudW * 0.5f + (xc / zc) / (t * (kHudW / (float)kHudH)) * (kHudW * 0.5f);
    *sy = kHudH * 0.5f - (yc / zc) / t * (kHudH * 0.5f);
    return true;
}

// WoWVita: the micro menu (WoW-style layout) - the touch screen's tabs as a row of buttons, bottom centre between the
// crossbars, like the original's micro menu; a tap opens that menu as a window (main.cpp)
static void drawMicroMenu(HudList& l, const HudInput& in) {
    if (in.microMenu < 0) return;
    {
        static const char* kIcon[8] = {"tab_combat", "tab_map", "tab_bags", "tab_spells", "tab_quests", "tab_chat", "tab_social", "tab_settings"};
        static const char* kLetter[8] = {"F", "M", "B", "S", "Q", "C", "P", "O"};
        l.fade = 255;
        for (int i = 0; i < 8; ++i) {
            const int x = kMicroX + i * kMicroStep, y = kMicroY;
            const bool on = in.microMenu == i;
            // square icon buttons like the original's micro menu: the tab's icon filling the button, lit when its window is open
            l.rect(x, y, kMicroW, kMicroH, on ? hudRgba(90, 66, 20, 230) : hudRgba(10, 10, 20, 200));
            const ui::Image ic = ui::assets().namedIcon(kIcon[i]);
            if (ic.ok()) l.image(x + 1, y + 1, kMicroW - 2, kMicroH - 2, ic, on ? 0xFFFFFFFFu : hudRgba(215, 215, 215));
            else l.textCentered(x + kMicroW / 2, y + 4, kLetter[i], on ? kGoldC() : kWhite, false, ui::Font::Normal);
            l.outline(x, y, kMicroW, kMicroH, on ? kGoldC() : kBorderC());
            if (on) l.outline(x - 1, y - 1, kMicroW + 2, kMicroH + 2, hudAlpha(kGoldC(), 120));
        }
    }
}

// ---- WoWVita: the minimap, top right like the original's: the zone map around us (north up), quest givers, party members,
// our target, our corpse while dead, us as the arrow in the middle; the zone's name under it. A tap opens the Map (main.cpp).
constexpr float kMiniR = 34.0f;        // radius on the HUD canvas
// yards from the middle to the edge: 110 at zoom 1, scaled by the zoom slider (minimap_zoom.hpp)
static float miniCx() { return kHudW - 4 - kMiniR; }
static float miniCy() { return 4 + kMiniR; }
static int miniBottom(const HudInput& in) { return in.minimap ? (int)(4 + 2 * kMiniR) + (in.zoneName.empty() ? 4 : 14) : 0; }

// a filled disc in half-pixel rows (smooth edge on the HD screen)
static void discFRows(HudList& l, float cx, float cy, float r, uint32_t color) {
    for (float y = cy - r; y < cy + r; y += 0.5f) {
        const float yc = y + 0.25f - cy;
        if (fabsf(yc) >= r) continue;
        const float hw = sqrtf(r * r - yc * yc);
        l.quadF(cx - hw, y, cx + hw, y + 0.5f, 0, 0, 0, 0, color, ui::kTexNone, kHudFlat);
    }
}

static void discF(HudList& l, float cx, float cy, float r, uint32_t color) {
    HudList::ShapeKey k;
    k.x = cx; k.y = cy; k.r = r; k.color = color; k.kind = 1;
    l.kept(k, [&] { discFRows(l, cx, cy, r, color); });
}

static void drawMinimap(HudList& l, const HudInput& in, float px, float py) {
    const w3n::GameSession& g = *in.game;
    const float cx = miniCx(), cy = miniCy(), R = kMiniR;
    const float kMiniYards = minimapzoom::yards(in.minimapZoom);
    l.fade = 255;
    discF(l, cx, cy, R + 2.0f, ui::kFrameDim);   // the ring
    discF(l, cx, cy, R + 0.75f, hudRgba(10, 10, 10));
    discF(l, cx, cy, R, hudRgba(24, 30, 34));
    ui::MapView mv = ui::assets().zoneAt(in.mapId, px, py, in.zone);
    if (mv.ok() && mv.m->mapId == in.mapId && mv.m->left != mv.m->right && mv.m->top != mv.m->bottom) {
        const float spanU = mv.m->left - mv.m->right, spanV = mv.m->top - mv.m->bottom;
        const float u = (mv.m->left - py) / spanU, v = (mv.m->top - px) / spanV;
        const float du = kMiniYards / spanU, dv = kMiniYards / spanV;   // u / v from the middle to the edge
        const float xlo = cx + (0.0f - u) / du * R, xhi = cx + (1.0f - u) / du * R;   // where the picture ends
        for (float y = cy - R; y < cy + R; y += 0.5f) {
            const float yc = y + 0.25f - cy;
            if (fabsf(yc) >= R) continue;
            const float fv0 = v + (y - cy) / R * dv, fv1 = v + (y + 0.5f - cy) / R * dv;
            if (fv0 < 0.0f || fv1 > 1.0f) continue;
            const float hw = sqrtf(R * R - yc * yc);
            const float x0 = std::max(cx - hw, xlo), x1 = std::min(cx + hw, xhi);
            if (x1 <= x0) continue;
            l.imagePartF(x0, y, x1 - x0, 0.5f, mv.image, u + (x0 - cx) / R * du, fv0, u + (x1 - cx) / R * du, fv1);
        }
    } else {   // no map of this place: a faint cross, north up
        l.rect((int)(cx - R + 4), (int)cy, (int)(2 * R - 8), 1, hudRgba(60, 70, 76));
        l.rect((int)cx, (int)(cy - R + 4), 1, (int)(2 * R - 8), hudRgba(60, 70, 76));
    }
    l.textCentered((int)cx, (int)(cy - R + 1), "N", hudRgba(255, 230, 150), true);
    // world -> the minimap (north = +x up, west = +y left)
    auto toMini = [&](float wx, float wy, float* sx, float* sy) {
        *sx = cx + (py - wy) / kMiniYards * R;
        *sy = cy + (px - wx) / kMiniYards * R;
        const float dx = *sx - cx, dy = *sy - cy;
        return dx * dx + dy * dy <= (R - 3) * (R - 3);
    };
    // Project once. Queue painted dots separately to retain the original
    // layering of quest givers, tracked resources, objectives and kills.
    struct Dot { float x, y; uint32_t color; };
    static std::vector<Dot> tracked, kills;
    tracked.clear();
    kills.clear();
    const auto* self = g.selfObject();
    const uint32_t trackC = self ? self->field(w3n::UF::PLAYER_TRACK_CREATURES) : 0;
    const uint32_t trackR = self ? self->field(w3n::UF::PLAYER_TRACK_RESOURCES) : 0;
    const bool showKills = in.questKillEntries && !in.questKillEntries->empty();
    for (auto& [guid, o] : g.objects.all()) {
        if (!o.hasPos || o.self) continue;
        const bool unit = o.isUnitLike();
        if (!unit && !(trackR && o.type == w3n::ObjType::GameObject)) continue;
        float p[3], sx, sy;
        o.positionAt(in.nowMs, p);
        if (!toMini(p[0], p[1], &sx, &sy)) continue;
        if (trackC || trackR) {
            uint32_t color = 0;
            if (trackC && o.type == w3n::ObjType::Unit && !o.dead() && o.creatureType >= 1 && o.creatureType <= 32 && (trackC & (1u << (o.creatureType - 1))))
                color = hudRgba(255, 220, 40);
            else if (trackR && o.type == w3n::ObjType::GameObject) {
                const w3n::ObjectTable::GoInfo* gi = g.objects.goInfo(o.entry());
                const std::vector<w3n::LockCase>* lk = gi && (gi->type == 3 || gi->type == 10) && gi->data[0] ? g.locks.lock(gi->data[0]) : nullptr;
                if (lk)
                    for (const w3n::LockCase& c : *lk)
                        if (c.type == 2 && c.index >= 1 && c.index <= 32 && (trackR & (1u << (c.index - 1))))
                            color = c.index == 2 ? hudRgba(90, 230, 90) : hudRgba(255, 200, 60);
            }
            if (color) tracked.push_back({sx, sy, color});
        }
        if (!unit) continue;
        if (showKills && o.type == w3n::ObjType::Unit && !o.dead()) {
            const uint32_t ent = o.entry();
            if (ent && std::find(in.questKillEntries->begin(), in.questKillEntries->end(), ent) != in.questKillEntries->end())
                kills.push_back({sx, sy, hudRgba(255, 60, 60)});
        }
        const uint32_t st = g.questGiverStatus(guid);
        const char* mark = st && !o.dead() ? w3n::questMarkGlyph(st) : "";
        if (mark[0] && !w3n::questMarkGrey(st)) {
            ui::Image qi = ui::assets().sprite(mark[0] == '!' ? "quest_new" : "quest_done");
            if (qi.ok()) l.imagePartF(sx - 4, sy - 4, 8, 8, qi, 0, 0, 1, 1);
            else l.textCentered((int)sx, (int)sy - 5, mark, ui::kQuestGold, true);
        } else if (guid == g.target()) {
            l.quadF(sx - 1.5f, sy - 1.5f, sx + 1.5f, sy + 1.5f, 0, 0, 0, 0, selectionColor(g, o), ui::kTexNone, kHudFlat);
        }
        if (guid == g.target()) l.outline((int)sx - 3, (int)sy - 3, 7, 7, kGoldC());
    }
    for (const Dot& dot : tracked) {
        const float sx = dot.x, sy = dot.y;
        l.quadF(sx - 2.0f, sy - 2.0f, sx + 2.0f, sy + 2.0f, 0, 0, 0, 0, hudRgba(0, 0, 0), ui::kTexNone, kHudFlat);
        l.quadF(sx - 1.25f, sy - 1.25f, sx + 1.25f, sy + 1.25f, 0, 0, 0, 0, dot.color, ui::kTexNone, kHudFlat);
    }
    // Quest objective locations and kill-mob highlights
    if (in.questBlips)
        for (const auto& bp : *in.questBlips) {
            float sx, sy;
            if (!toMini(bp.x, bp.y, &sx, &sy)) continue;
            l.quadF(sx - 2.5f, sy - 2.5f, sx + 2.5f, sy + 2.5f, 0, 0, 0, 0, hudRgba(0, 0, 0), ui::kTexNone, kHudFlat);
            l.quadF(sx - 1.75f, sy - 1.75f, sx + 1.75f, sy + 1.75f, 0, 0, 0, 0, bp.color, ui::kTexNone, kHudFlat);
        }
    for (const Dot& dot : kills) {
        const float sx = dot.x, sy = dot.y;
        l.quadF(sx - 3.0f, sy - 3.0f, sx + 3.0f, sy + 3.0f, 0, 0, 0, 0, hudRgba(0, 0, 0), ui::kTexNone, kHudFlat);
        l.quadF(sx - 2.0f, sy - 2.0f, sx + 2.0f, sy + 2.0f, 0, 0, 0, 0, dot.color, ui::kTexNone, kHudFlat);
    }
    for (const w3n::PartyMember& pm : g.party.members) {
        float wx = 0, wy = 0;
        const WorldObject* o = g.objects.find(pm.guid);
        if (o && o->hasPos) { float p[3]; o->positionAt(in.nowMs, p); wx = p[0]; wy = p[1]; }
        else if (pm.statsKnown && (pm.x || pm.y)) { wx = pm.x; wy = pm.y; }
        else continue;
        float sx, sy;
        if (toMini(wx, wy, &sx, &sy)) {
            l.quadF(sx - 2.5f, sy - 2.5f, sx + 2.5f, sy + 2.5f, 0, 0, 0, 0, hudRgba(0, 0, 0), ui::kTexNone, kHudFlat);
            l.quadF(sx - 1.75f, sy - 1.75f, sx + 1.75f, sy + 1.75f, 0, 0, 0, 0, hudRgba(80, 140, 255), ui::kTexNone, kHudFlat);
        }
    }
    if ((g.life() == w3n::Life::Ghost || g.life() == w3n::Life::Dead) && g.corpse.known && g.corpse.map == in.mapId) {
        float sx, sy;
        if (toMini(g.corpse.x, g.corpse.y, &sx, &sy)) l.textCentered((int)sx, (int)sy - 5, "x", kWhite, true);
    }
    {   // us: the map's arrow turned to our facing, else a yellow dot with a nose
        int k = (int)lroundf(in.selfYaw / 0.39269908f);
        k = ((k % 16) + 16) % 16;
        ui::Image ar = ui::assets().sprite(("arrow" + std::to_string(k)).c_str());
        if (ar.ok()) l.imagePartF(cx - 6, cy - 6, 12, 12, ar, 0, 0, 1, 1);
        else {
            l.quadF(cx - 2, cy - 2, cx + 2, cy + 2, 0, 0, 0, 0, hudRgba(255, 230, 40), ui::kTexNone, kHudFlat);
            const float nx = cx - sinf(in.selfYaw) * 5, ny = cy - cosf(in.selfYaw) * 5;
            l.quadF(nx - 1, ny - 1, nx + 1, ny + 1, 0, 0, 0, 0, hudRgba(255, 230, 40), ui::kTexNone, kHudFlat);
        }
    }
    if (!in.zoneName.empty()) {
        const std::string z = HudList::fit(in.zoneName, (int)(2 * R + 30));
        l.textScaled((int)cx - HudList::widthScaled(z, 0.85f) / 2, (int)(cy + R + 3), z, ui::kGold, 0.85f);
    }
}


// WoWVita: the minimap zoom slider, middle of the screen while it is up (hold the minimap a second;
// minimap_zoom.hpp owns the geometry and the hold logic, main.cpp the touches).
static void drawMinimapZoomSlider(HudList& l, const HudInput& in) {
    const minimapzoom::Geo g = minimapzoom::geo(kHudW, kHudH);
    l.fade = 255;
    panel(l, g.x, g.y, g.w, g.h);
    char b[64];
    snprintf(b, sizeof b, "%s  x%.2f", ui::tr("Minimap zoom", "Масштаб миникарты"), (double)minimapzoom::clampZoom(in.minimapZoom));
    l.textCentered(kHudW / 2, g.y + 4, b, kGoldC());
    l.textCentered(g.x + 11, g.trackY - 5, "-", kWhite, true, ui::Font::Large);
    l.textCentered(g.x + g.w - 11, g.trackY - 5, "+", kWhite, true, ui::Font::Large);
    l.rect(g.trackX, g.trackY - 1, g.trackW, 3, hudRgba(60, 60, 70));
    const int kx = minimapzoom::xForZoom(g, in.minimapZoom);
    l.rect(g.trackX, g.trackY - 1, kx - g.trackX, 3, hudAlpha(kGoldC(), 180));
    l.rect(kx - 3, g.trackY - 7, 7, 15, ui::kFrame);
    l.outline(kx - 3, g.trackY - 7, 7, 15, kBorderC());
    l.textCentered(kHudW / 2, g.y + g.h - 13, ui::tr("Hold the minimap to close", "Удерживайте миникарту, чтобы закрыть"), kGrey);
}

// UI stage 14: the character window, the top screen while the Equipment tab is open (like the original's character frame):
// the figure drawn from the model, the average item level of the worn gear, the stats in two columns. The slots are on the
// touch screen. (Replaces the HUD while it is shown.)
static void drawCharSheet(HudList& l, const HudInput& in) {
    using ui::tr;
    const w3n::GameSession& g = *in.game;
    const w3n::CharSheet c = w3n::buildCharSheet(g);
    l.fade = 255;
    l.rect(0, 0, kHudW, kHudH, hudRgba(10, 8, 6, 238));
    l.outline(1, 1, kHudW - 2, kHudH - 2, kBorderC());
    const int lh = HudList::lineHeight() + 1;
    // title: name, level and class
    const uint32_t cls = g.classId();
    char b[96];
    l.textCentered(kHudW / 2, 5, ascii(in.selfName), kGoldC(), true, ui::Font::Normal);
    snprintf(b, sizeof b, "%s %d %s", tr("Level", "Уровень"), c.level, ui::className(cls));
    l.textCentered(kHudW / 2, 5 + HudList::lineHeight(ui::Font::Normal), b, ui::classColor(cls));
    l.rect(8, 33, kHudW - 16, 1, hudAlpha(kBorderC(), 160));
    // the figure
    const int dx = 10, dy = 38, ds = 136;
    l.rect(dx - 1, dy - 1, ds + 2, ds + 2, hudRgba(0, 0, 0, 200));
    if (in.doll.ok()) l.image(dx, dy, ds, ds, in.doll);
    else l.textCentered(dx + ds / 2, dy + ds / 2 - 5, tr("loading...", "загрузка..."), kGrey);
    l.outline(dx - 1, dy - 1, ds + 2, ds + 2, hudAlpha(kBorderC(), 200));
    // item level under it
    const int iy = dy + ds + 6;
    l.textCentered(dx + ds / 2, iy, tr("Average item level", "Средний уровень предметов"), kGrey);
    if (c.itemLevel) snprintf(b, sizeof b, "%d", c.itemLevel);
    else snprintf(b, sizeof b, "-");
    l.textCentered(dx + ds / 2, iy + lh, b, kGoldC(), true, ui::Font::Large);
    if (c.itemsWorn && c.itemsKnown < c.itemsWorn) {
        snprintf(b, sizeof b, "%d/%d %s", c.itemsKnown, c.itemsWorn, tr("items known", "предметов изучено"));
        l.textCentered(dx + ds / 2, iy + lh + HudList::lineHeight(ui::Font::Large), b, kGrey);
    }
    // the stats: two columns
    auto column = [&](int x, int w) {
        struct Col { int x, w, y; } col{x, w, 40};
        return col;
    };
    auto head = [&](auto& col, const char* t) {
        if (col.y > 40) col.y += 3;
        l.text(col.x, col.y, t, kGoldC());
        l.rect(col.x, col.y + lh - 1, col.w, 1, hudAlpha(kBorderC(), 120));
        col.y += lh + 1;
    };
    auto row = [&](auto& col, const char* label, const std::string& value, uint32_t vcol = kWhite) {
        l.text(col.x, col.y, label, kGrey);
        l.textRight(col.x + col.w, col.y, value, vcol);
        col.y += lh;
    };
    auto num = [](int v) { return std::to_string(v); };
    auto pct = [](float v) { char t[24]; snprintf(t, sizeof t, "%.2f%%", v); return std::string(t); };
    auto range = [](int a, int b2) { return std::to_string(a) + " - " + std::to_string(b2); };
    const uint32_t kGreen = hudRgba(30, 255, 30), kRed = hudRgba(255, 60, 60);
    const int x0 = dx + ds + 14, cw = (kHudW - 8 - x0 - 12) / 2;
    auto A = column(x0, cw), B = column(x0 + cw + 12, cw);
    head(A, tr("Attributes", "Характеристики"));
    static const char* const kStatEn[5] = {"Strength", "Agility", "Stamina", "Intellect", "Spirit"};
    static const char* const kStatRu[5] = {"Сила", "Ловкость", "Выносливость", "Интеллект", "Дух"};
    for (int i = 0; i < 5; ++i)
        row(A, tr(kStatEn[i], kStatRu[i]), num(c.stat[i]), c.statBonus[i] > 0 ? kGreen : c.statBonus[i] < 0 ? kRed : kWhite);
    row(A, tr("Armor", "Броня"), num(c.armor));
    head(A, tr("Resistance", "Сопротивление"));
    static const char* const kResEn[5] = {"Fire", "Nature", "Frost", "Shadow", "Arcane"};
    static const char* const kResRu[5] = {"Огонь", "Природа", "Лёд", "Тьма", "Тайная магия"};
    static const int kResIdx[5] = {1, 2, 3, 4, 5};
    for (int i = 0; i < 5; ++i) row(A, tr(kResEn[i], kResRu[i]), num(c.resist[kResIdx[i]]));
    head(B, tr("Melee", "Ближний бой"));
    row(B, tr("Damage", "Урон"), range(c.dmgMin, c.dmgMax));
    row(B, tr("Attack power", "Сила атаки"), num(c.attackPower));
    row(B, tr("Crit", "Крит"), pct(c.crit));
    head(B, tr("Defense", "Защита"));
    row(B, tr("Dodge", "Уклонение"), pct(c.dodge));
    row(B, tr("Parry", "Парирование"), pct(c.parry));
    row(B, tr("Block", "Блок"), pct(c.block));
    if (c.rangedAttackPower > 0 || c.rangedMax > 0) {
        head(B, tr("Ranged", "Дальний бой"));
        row(B, tr("Damage", "Урон"), range(c.rangedMin, c.rangedMax));
        row(B, tr("Attack power", "Сила атаки"), num(c.rangedAttackPower));
        row(B, tr("Crit", "Крит"), pct(c.rangedCrit));
    }
    if (c.spellPower > 0) {
        head(B, tr("Spell", "Заклинания"));
        row(B, tr("Bonus damage", "Бонус к урону"), num(c.spellPower));
    }
    snprintf(b, sizeof b, "%s %u%%", tr("Durability", "Прочность"), (unsigned)c.durabilityPct);
    l.textRight(kHudW - 12, kHudH - lh - 4, b, c.durabilityPct < 25 ? kRed : kGrey);
}

// WoWVita: the on-screen chat (Settings > Interface): the latest messages of the Chat tab's "All", at most five, whole
// (wrapped), the newest at the bottom, just above the D-pad cluster - the durability figure's height, on the other side.
// Everything is in HUD units, so the text and the block grow and shrink with the HUD's size. Each message fades out by
// itself. The pet and party frames come first: older messages go where the frames reach down, and the whole chat when
// there is no room worth having. The texts are made only when something they depend on changed, not per frame.
static void drawScreenChat(HudList& l, const HudInput& in) {
    constexpr int kMessages = 5, kMaxRows = 8, kMinRows = 3, kWidth = 160;
    constexpr uint32_t kShownMs = 30000, kFadeMs = 3000;
    const w3n::GameSession& g = *in.game;
    if (g.chat.empty() || (int32_t)(in.nowMs - g.chat.back().ms) >= (int32_t)(kShownMs + kFadeMs)) return;
    const int lh = HudList::lineHeight();
    int bottom = kHudH - 73;
    if (in.l2r2 == 0) bottom -= (int)(19.0f * hudTouchScale() / hudScale());   // over the L2 touch button, where there is one
    const int framesEnd = g_partyBtn[2] ? g_partyBtn[1] + g_partyBtn[3] : kZoomY + 17;
    const int room = std::min(kMaxRows, (bottom - framesEnd) / lh);
    if (room < kMinRows) return;

    struct Key {
        const w3n::GameSession* game; uint64_t self; uint32_t count, lastMs, names, creatures; size_t size; int lang, room;
        bool operator==(const Key&) const = default;
    };
    struct Row { std::string text; uint8_t type; uint32_t ms; };
    static Key made{};
    static std::vector<Row> rows;   // newest first
    const Key key{&g, g.objects.self(), g.chatCount, g.chat.back().ms, g.objects.stats.nameAnswers, g.objects.stats.creatureAnswers,
                  g.chat.size(), ui::g_lang, room};
    if (!(key == made)) {
        made = key;
        rows.clear();
        int messages = 0;
        for (auto it = g.chat.rbegin(); it != g.chat.rend() && messages < kMessages; ++it, ++messages) {
            std::vector<std::string> w = HudList::wrap(ui::trText(w3n::stripWowCodes(g.lineText(*it))), kWidth);
            if ((int)(rows.size() + w.size()) > room) {
                if (messages) break;   // an older message shows whole or not at all
                w.resize((size_t)room);   // the newest alone is longer than the block: its beginning
                w.back() = HudList::fit(w.back() + "...", kWidth);
            }
            for (size_t k = w.size(); k-- > 0;) rows.push_back({std::move(w[k]), it->type, it->ms});
        }
    }
    const int savedFade = l.fade;
    int y = bottom;
    for (const Row& r : rows) {
        y -= lh;
        const int32_t left = (int32_t)(kShownMs + kFadeMs) - (int32_t)(in.nowMs - r.ms);
        if (left <= 0) break;   // (the ones above are older)
        l.fade = left >= (int32_t)kFadeMs ? 255 : left * 255 / (int32_t)kFadeMs;   // (not dimmed at rest like the frames)
        l.text(6, y, r.text, ui::chatColor(r.type));
    }
    l.fade = savedFade;
}

void hudBuildGame(HudList& l, const HudInput& in) {
    l.clear();
    if (in.wardrobePreview) {
        l.fade = 255;
        l.rect(0, 0, kHudW, kHudH, hudRgba(10, 8, 6, 245));
        l.outline(1, 1, kHudW - 2, kHudH - 2, kBorderC());
        l.textCentered(kHudW / 2, 5, ui::tr("Appearance preview", "Предпросмотр внешности"), kGoldC());
        const int ds = std::min(kHudW - 16, kHudH - 38);
#if defined(W3D_COMPAT)
        const int dw = std::min(kHudW - 16, ds * kHudW * 544 / (kHudH * 422));
#else
        const int dw = ds;
#endif
        const int dx = (kHudW - dw) / 2, dy = 20;
        if (in.doll.ok()) l.image(dx, dy, dw, ds, in.doll);
        else if (!in.wardrobeDirectReady) l.textCentered(kHudW / 2, dy + ds / 2, ui::tr("Loading preview...", "Загрузка предпросмотра..."), kGrey);
        l.textCentered(kHudW / 2, kHudH - 14, ui::tr("L / R: rotate", "L / R: вращать"), kGrey);
        return;
    }
    if (in.charSheet) { drawCharSheet(l, in); return; }
// UI stage 14: the character window instead of the HUD
    const w3n::GameSession& g = *in.game;
    const uint32_t now = in.nowMs;
    const WorldObject* me = g.objects.find(g.objects.self());
    const WorldObject* tgt = g.target() ? g.objects.find(g.target()) : nullptr;
    const w3n::MovementInfo& mv = g.mover.info();

    // ---- the spirit world's grey is done by the GPU since 6.77 (render.cpp ghostStages); 6.81: the veil of 6.62 (a translucent
    // rectangle with stepped dark edges, a frame visible on the screen) is gone. The body before release: a dull red veil over the whole screen.
    {
        if (g.life() == w3n::Life::Dead) l.rect(0, 0, kHudW, kHudH, hudRgba(100, 40, 40, 70));
    }

    // ---- lighting phase 4 debug: active local lights (a square in the light's colour, "#id type"), optionally the
    // attenuation rings (end: bright dots, start: dim dots) on the light's horizontal plane
    if (in.lightMarkers) {
        static const char* kType[4] = {"omni", "spot", "direct", "ambient"};
        for (const HudLightMarker& m : *in.lightMarkers) {
            const uint32_t c = hudRgba(m.rgb[0], m.rgb[1], m.rgb[2], 255);
            if (in.lightRadius) {
                for (int ring = 0; ring < 2; ++ring) {
                    const float r = ring ? m.attStart : m.attEnd;
                    if (!(r > 0.05f && r < 200.0f)) continue;
                    const int n = ring ? 16 : 32;
                    const uint32_t rc = hudRgba(m.rgb[0], m.rgb[1], m.rgb[2], ring ? 110 : 220);
                    for (int i = 0; i < n; ++i) {
                        const float a = 6.2831853f * (float)i / (float)n;
                        const float w[3] = {m.pos[0] + r * cosf(a), m.pos[1] + r * sinf(a), m.pos[2]};
                        float sx, sy;
                        if (!hudProject(in, w, &sx, &sy)) continue;
                        if (sx < -2 || sx > kHudW + 2 || sy < -2 || sy > kHudH + 2) continue;
                        l.rect((int)sx - 1, (int)sy - 1, 2, 2, rc);
                    }
                }
            }
            float sx, sy;
            if (!hudProject(in, m.pos, &sx, &sy)) continue;
            if (sx < -20 || sx > kHudW + 20 || sy < -10 || sy > kHudH + 10) continue;
            l.rect((int)sx - 3, (int)sy - 3, 7, 7, hudRgba(0, 0, 0, 200));
            l.rect((int)sx - 2, (int)sy - 2, 5, 5, c);
            char lab[32];
            snprintf(lab, sizeof lab, "#%u %s", (unsigned)m.id, m.type < 4 ? kType[m.type] : "?");
            l.textCentered((int)sx, (int)sy + 5, lab, c);
        }
    }

    // ---- name plates and floating numbers (behind the frames)
    {
        struct Plate { float dist; float sx, sy; const WorldObject* o; };
        std::vector<Plate> plates;
        for (auto& [guid, o] : g.objects.all()) {
            if (!o.hasPos || !o.isUnitLike()) continue;
            if (o.self && !in.showSelfPlate) continue;
            float p[3];
            o.positionAt(now, p);
            float dx = p[0] - mv.x, dy = p[1] - mv.y;
            float dist = sqrtf(dx * dx + dy * dy);
            if (dist > 40.0f && guid != g.target()) continue;
            float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
            if (!(scale > 0.05f && scale < 20.0f)) scale = 1.0f;
            float head[3] = {p[0], p[1], p[2] + 2.0f * scale + 0.35f};
            float sx, sy;
            if (!hudProject(in, head, &sx, &sy)) continue;
            if (sx < -40 || sx > kHudW + 40 || sy < -10 || sy > kHudH + 10) continue;
            plates.push_back({dist, sx, sy, &o});
        }
        std::sort(plates.begin(), plates.end(), [](const Plate& a, const Plate& b) { return a.dist > b.dist; });
        if (plates.size() > 18) plates.erase(plates.begin(), plates.end() - 18);   // the nearest 18, far ones first
        for (const Plate& pl : plates) {
            const WorldObject& o = *pl.o;
            bool isT = &o == tgt;
            // No controls/markup (G11), fitted like the subtitle (G09): plate
            // cost must not scale with name length.
            std::string nm = HudList::fit(ascii(w3n::sanitizeChatName(o.self ? std::string(in.selfName) : o.name, 96)), 150);
            if (nm.empty()) continue;
            int y = (int)pl.sy - 12;
            // second line (stage 5.42): <Guild> under a player, <Subname> (profession/title) under an NPC; only for the
            // target and for units close enough to read it
            std::string sub;
            if (isT || pl.dist <= 25.0f) sub = w3n::sanitizeChatText(w3n::stripWowCodes(g.unitSubtitle(o)), 96);
            // WoWVita: NPC/mob names toggle. Only Unit plates are governed (player names always show);
            // the target, the C-Stick aim and the soft interact unit reveal their name, and holding
            // Health/cast bars and quest marks stay.
            const bool nameShown = o.type != ObjType::Unit ||
                npcNameVisible(in.npcNames, isT || (in.pad && (in.pad->aim == o.guid || in.pad->soft == o.guid)));
            if (!nameShown) sub.clear();
            const int subH = sub.empty() ? 0 : 10;
            bool hurt = o.maxHealth() && o.health() < o.maxHealth() && !o.dead();
            if (isT || hurt || o.meleeVictim) {   // health bar for the target and units in a fight
                float f = o.maxHealth() ? (float)o.health() / (float)o.maxHealth() : 0;
                l.bar((int)pl.sx - 16, y + 11 + subH, 32, 4, f, hudRgba(40, 210, 40));
            }
            // a cast in progress: a small bar over the name (the spell's name over it for the target), as the original
            // shows casts over the units' heads
            int markUp = 0;
            if (!o.self) {
                const w3n::CastState cs = g.castOf(o.guid, now);
                if (cs.active && cs.durMs) {
                    const float cf = std::min(1.0f, (float)(now - cs.startMs) / cs.durMs);
                    l.bar((int)pl.sx - 20, y - 5, 40, 3, cf, hudRgba(255, 178, 0));
                    markUp = 6;
                    if (isT) {
                        l.textCentered((int)pl.sx, y - 18, HudList::fit(g.spellNames.name(cs.spell), 110), hudRgba(255, 210, 90));
                        markUp = 17;
                    }
                }
            }
            const bool aimed = in.pad && in.pad->aim && o.guid == in.pad->aim;
            if (aimed) {   // UI stage 11: ConsolePort's targeting icon over the aimed unit, else arrows round its name
                const w3n::Rank rk = g.shownReaction(o);
                ui::Image ti = ui::assets().sprite(g.enemyLike(o) || (uint8_t)rk <= (uint8_t)w3n::Rank::Hostile ? "cp_target_enemy"
                                                   : rk == w3n::Rank::Neutral ? "cp_target_neutral" : "cp_target_friend");
                if (ti.ok()) { l.image((int)pl.sx - 9, y - 21 - markUp, 18, 18, ti); markUp += 18; }
                else nm = "> " + nm + " <";
            }
            if (nameShown) l.textCentered((int)pl.sx, y - 1, HudList::fit(nm, 150), isT || aimed ? kWhite : unitColor(g, o));
            if (!sub.empty())
                l.textCentered((int)pl.sx, y + 9, HudList::fit(sub, 150), o.type == ObjType::Player ? hudRgba(120, 230, 120) : hudRgba(235, 215, 140));
            // quest giver mark (stage 5.14): yellow ! = a quest for us, yellow ? = one to hand in, grey = not yet
            if (uint32_t st = g.questGiverStatus(o.guid)) {
                const char* mark = w3n::questMarkGlyph(st);
                if (mark[0] && !o.dead()) {   // drawn twice, one pixel apart: a bold mark
                    int my = y - (in.pad && in.pad->soft == o.guid ? 23 : 12) - markUp;
                    uint32_t mc = w3n::questMarkGrey(st) ? kGrey : ui::kQuestGold;
                    l.textCentered((int)pl.sx, my, mark, mc);
                    l.textCentered((int)pl.sx + 1, my, mark, mc, false);
                }
            }
            if (in.pad && in.pad->soft && o.guid == in.pad->soft && !o.self)   // interact prompt
                l.textCentered((int)pl.sx, y - 12 - markUp, std::string("[") + in.interactKey + "] " + ui::trText(in.pad->softVerb), kGoldC());
        }
        // 6.67/6.68: chat bubbles over the speakers (Say, Yell, Party, the creatures' say / yell, /e), drawn as the original does:
        // a dark translucent rounded box with a thin light edge and a small tail, white text (yell red, party blue, emote
        // orange). One bubble per speaker (the newest line); as WoWee's: 8 s + 60 ms a character (at most 15 s, a yell
        // 2 s more), fading over the last 2 s.
        // 6.89: whispers too (pink: the whisperer's bubble when they stand near, ours over our own head), and our own lines in
        // first person, where there is no head on screen to hang them on: low in the middle of the screen, without a tail.
        if (in.chatBubbles) {
            struct Bub { float dist, sx, sy; const w3n::ChatLine* line; uint32_t left, total; bool pinned; };
            std::vector<Bub> bubs;
            std::unordered_set<uint64_t> done;
            for (auto it = g.chat.rbegin(); it != g.chat.rend(); ++it) {
                const w3n::ChatLine& cl = *it;
                if (now - cl.ms > 15000) break;
                const bool yell = cl.type == w3n::Chat::Yell || cl.type == w3n::Chat::MonsterYell;
                const bool whisperOut = cl.type == w3n::Chat::WhisperInform;
                if (cl.type != w3n::Chat::Say && !yell && cl.type != w3n::Chat::Party && cl.type != w3n::Chat::MonsterSay && cl.type != w3n::Chat::Emote &&
                    cl.type != w3n::Chat::Whisper && !whisperOut)
                    continue;
                // the speaker: our whisper ("To [X]: ...") is said by us, whatever guid the line carries
                const uint64_t speaker = whisperOut ? g.selfGuid() : cl.sender;
                if (!speaker || cl.text.empty()) continue;
                const uint32_t life = std::min<uint32_t>(15000, 8000 + 60u * (uint32_t)cl.text.size() + (yell ? 2000u : 0u));
                if (now - cl.ms >= life) continue;
                if (!done.insert(speaker).second) continue;   // an older line of a speaker that has a newer one
                const WorldObject* so = g.objects.find(speaker);
                if (!so || !so->hasPos) continue;
                if (so->self && !in.selfVisible) {   // first person: pinned low in the middle
                    bubs.push_back({0.0f, (float)(kHudW / 2), 0.0f, &cl, life - (now - cl.ms), life, true});
                    continue;
                }
                float p[3];
                so->positionAt(now, p);
                const float dx = p[0] - mv.x, dy = p[1] - mv.y, dist = sqrtf(dx * dx + dy * dy);
                if (dist > (yell ? 60.0f : 35.0f)) continue;
                float scale = so->fieldF(w3n::UF::OBJECT_SCALE_X);
                if (!(scale > 0.05f && scale < 20.0f)) scale = 1.0f;
                float head[3] = {p[0], p[1], p[2] + 2.0f * scale + 0.35f}, sx, sy;
                if (!hudProject(in, head, &sx, &sy)) continue;
                if (sx < -60 || sx > kHudW + 60 || sy < 20 || sy > kHudH + 10) continue;
                bubs.push_back({dist, sx, sy, &cl, life - (now - cl.ms), life, false});
            }
            std::sort(bubs.begin(), bubs.end(), [](const Bub& a, const Bub& b) { return a.dist > b.dist; });
            const int savedFade = l.fade;
            for (const Bub& b : bubs) {
                const w3n::ChatLine& cl = *b.line;
                uint32_t tc = hudRgba(255, 255, 255);
                if (cl.type == w3n::Chat::Yell || cl.type == w3n::Chat::MonsterYell) tc = hudRgba(255, 70, 70);
                else if (cl.type == w3n::Chat::Party) tc = hudRgba(150, 190, 255);
                else if (cl.type == w3n::Chat::Emote) tc = hudRgba(255, 150, 60);
                else if (cl.type == w3n::Chat::Whisper || cl.type == w3n::Chat::WhisperInform) tc = hudRgba(255, 128, 255);   // 6.89
                // At most 5 short lines show: only the head of the line is stripped/translated/wrapped.
                std::vector<std::string> lines = HudList::wrap(ascii(ui::trText(w3n::stripWowCodes(cl.text.substr(0, 512)))), 150);   // companion dialogue translates here   // 6.91: links show as [Name]
                if (lines.size() > 5) { lines.resize(5); lines.back() = HudList::fit(lines.back() + "...", 150); }
                int tw = 0;
                for (const std::string& s : lines) tw = std::max(tw, HudList::width(s));
                const int lh = HudList::lineHeight();
                const int bw = tw + 14, bh = (int)lines.size() * lh + 9;
                int bx = (int)b.sx - bw / 2;
                bx = std::max(2, std::min(kHudW - bw - 2, bx));
                const int by = b.pinned ? kHudH - 64 - bh : std::max(2, (int)b.sy - 30 - bh);   // above the name plate, a gap for the tail (pinned: low in the middle, over the cast bar)
                l.fade = b.left < 2000 ? savedFade * (int)b.left / 2000 : savedFade;
                const uint32_t edge = hudRgba(215, 215, 215, 235), body = hudRgba(8, 8, 10, 215);
                // rounded: the edge as a frame with cut corners, the body inside
                l.rect(bx + 3, by, bw - 6, 1, edge);
                l.rect(bx + 3, by + bh - 1, bw - 6, 1, edge);
                l.rect(bx, by + 3, 1, bh - 6, edge);
                l.rect(bx + bw - 1, by + 3, 1, bh - 6, edge);
                l.rect(bx + 1, by + 1, 2, 2, edge);   // the four corner steps
                l.rect(bx + bw - 3, by + 1, 2, 2, edge);
                l.rect(bx + 1, by + bh - 3, 2, 2, edge);
                l.rect(bx + bw - 3, by + bh - 3, 2, 2, edge);
                l.rect(bx + 3, by + 1, bw - 6, bh - 2, body);
                l.rect(bx + 1, by + 3, bw - 2, bh - 6, body);
                l.rect(bx + 2, by + 2, bw - 4, bh - 4, body);
                if (!b.pinned) {
                    const int tx = std::max(bx + 8, std::min(bx + bw - 12, (int)b.sx - 3));   // the tail points at the speaker
                    const int ty = by + bh;
                    l.rect(tx, ty - 1, 7, 1, body);
                    l.rect(tx, ty, 1, 1, edge); l.rect(tx + 1, ty, 5, 1, body); l.rect(tx + 6, ty, 1, 1, edge);
                    l.rect(tx + 1, ty + 1, 1, 1, edge); l.rect(tx + 2, ty + 1, 3, 1, body); l.rect(tx + 5, ty + 1, 1, 1, edge);
                    l.rect(tx + 2, ty + 2, 1, 1, edge); l.rect(tx + 3, ty + 2, 1, 1, body); l.rect(tx + 4, ty + 2, 1, 1, edge);
                    l.rect(tx + 3, ty + 3, 1, 1, edge);
                }
                for (size_t k = 0; k < lines.size(); ++k) l.textCentered(bx + bw / 2, by + 4 + (int)k * lh, lines[k], tc, true);
            }
            l.fade = savedFade;
        }
        // a game object the interact button would use (stage 5.18): its name and the prompt
        if (in.pad && in.pad->soft) {
            const WorldObject* so = g.objects.find(in.pad->soft);
            if (so && so->type == ObjType::GameObject && so->hasPos) {
                float p[3] = {so->mv.x, so->mv.y, so->mv.z + 1.4f}, sx, sy;
                if (hudProject(in, p, &sx, &sy)) {
                    l.textCentered((int)sx, (int)sy - 12, HudList::fit(ascii(so->name.empty() ? std::string("Object") : so->name), 150), kGoldC());
                    l.textCentered((int)sx, (int)sy - 23, std::string("[") + in.interactKey + "] " + ui::trText(in.pad->softVerb), kGoldC());
                }
            }
        }
        // the aim ring under the unit the C-Stick points at (L/R held)
        if (in.pad && in.pad->aim) {
            if (const WorldObject* a = g.objects.find(in.pad->aim)) {
                float p[3], sx, sy;
                a->positionAt(now, p);
                if (hudProject(in, p, &sx, &sy)) {
                    uint32_t c = in.pad->mode == 2 ? hudRgba(80, 255, 80) : hudRgba(255, 60, 60);
                    l.outline((int)sx - 12, (int)sy - 3, 24, 7, c);
                }
            }
        }
        // floating combat numbers: damage by us (yellow) over the victim, damage to us (red) over our head
        for (const w3n::MeleeHit& h : g.hits) {
            uint32_t age = now - h.ms;
            if (age > 1600) continue;
            bool mine = h.attacker == g.objects.self(), onMe = h.victim == g.objects.self();
            if (!mine && !onMe) continue;
            const WorldObject* v = g.objects.find(h.victim);
            float p[3] = {mv.x, mv.y, mv.z};
            if (v && v->hasPos && !onMe) v->positionAt(now, p);
            float head[3] = {p[0], p[1], p[2] + 2.6f};
            float sx, sy;
            if (!hudProject(in, head, &sx, &sy)) continue;
            const bool word = h.miss() || (h.victimState >= 2 && h.victimState <= 8);
            std::string t = h.miss() ? ui::tr("Miss", "Промах") : word ? ui::tr("Parry", "Парирование") : num((uint32_t)std::max<int32_t>(0, h.damage));
            if (h.crit()) t += "!";
            uint32_t col = onMe ? hudRgba(255, 60, 60) : h.crit() ? hudRgba(255, 120, 0) : hudRgba(255, 230, 40);
            // larger numbers (the Large font); a crit also jumps out a little as it appears; misses are a word in the middle size
            const ui::Font nf = word ? ui::Font::Normal : ui::Font::Large;
            int rise = (int)(age * 36 / 1000);
            if (h.crit() && age < 160) rise -= (int)(160 - age) / 16;
            if (age > 1100) col = (col & 0x00FFFFFF) | ((uint32_t)(255 - (age - 1100) * 255 / 500) << 24);
            l.textCentered((int)sx + (onMe ? -28 : 22), (int)sy - 28 - rise, t, col, true, nf);
        }
    }

    // ---- player frame and target frame (UI stage 8: the original's unit frames - portrait, level, name, bars), our auras
    // as icons on the right, the target's under its frame
    const bool rest = in.dim && !g.inCombat() && !g.cast.active && !tgt;
    size_t trackerBuffs=0;
    l.fade = rest ? 150 : 255;
    if (me) {
        unitFrame(l, in, *me, true, kPlayerFrameX, kFrameY);
        for (int k = 0; k < 2; ++k) {   // WoWVita: camera zoom, under the player frame, left of the target bar (a tap: main.cpp via hudZoomHit)
            l.rect(kZoomX + k * 17, kZoomY, 14, 14, hudRgba(0, 0, 0, 150));
            l.outline(kZoomX + k * 17, kZoomY, 14, 14, hudAlpha(ui::kFrame, 220));
            l.textCentered(kZoomX + k * 17 + 7, kZoomY + 2, k ? "-" : "+", kGoldC(), false);
        }
        const std::vector<w3n::GameSession::TempEnchantView> te = g.tempEnchants(now);
        std::vector<w3n::AuraView> av = g.auras(*me, now);
        // WoWVita (#193): an imbue's hidden "(Passive)" aura is the purple tile below, not a second buff tile.
        av.erase(std::remove_if(av.begin(), av.end(),
                                [&](const w3n::AuraView& a) { return g.weaponEnchantAura(a.spell, te); }),
                 av.end());
        trackerBuffs=std::min<size_t>(av.size(),8);
        std::stable_sort(av.begin(), av.end(), [](const w3n::AuraView& a, const w3n::AuraView& b) { return a.debuff > b.debuff; });
        for (size_t i = 0; i < av.size() && i < 8; ++i) {
            const w3n::AuraView& a = av[i];
            // WoWVita: half-size tiles (12 px), left of the minimap. The icon is see-through, and it fills up again as the
            // time runs out: a sand glass - the solid part drains from the top down
            int x = kHudW - (in.minimap ? 132 : 56) + (int)(i % 2) * 15, y = 4 + (int)(i / 2) * 22;
            ui::Image ic = ui::assets().spellIcon(a.spell);
            const uint64_t key = ((uint64_t)a.slot << 32) | a.spell;
            uint32_t& top = auraTop_[key];   // the longest time seen for this aura (its full length, near enough)
            if (a.leftMs > top) top = a.leftMs;
            const float frac = a.leftMs && top ? std::min(1.0f, (float)a.leftMs / (float)top) : 1.0f;
            if (ic.ok()) {
                l.image(x, y, 12, 12, ic, 0x55FFFFFFu);   // see-through
                if (frac > 0.0f) l.imagePart(x, y + 12 - (int)(12 * frac + 0.5f), 12, (int)(12 * frac + 0.5f), ic, 0, 1.0f - frac, 1, 1);   // solid, draining
            } else {
                l.rect(x, y, 12, 12, hudRgba(20, 20, 30, 120));
                l.textCentered(x + 6, y + 2, auraInitials(g.spellNames.name(a.spell)), kWhite, false);
            }
            l.outline(x - 1, y - 1, 14, 14, a.debuff ? hudRgba(230, 40, 40) : ui::kFrame);
            if (a.stacks > 1) l.textRight(x + 12, y + 4, std::to_string(a.stacks), hudRgba(255, 230, 40));
        }
        // WoWVita (#152 follow-up): temporary weapon enchantments (imbues, poisons, stones, oils) as their own
        // column between the aura tiles and the minimap, drawn exactly like the aura tiles above - same 12 px
        // see-through icon with the solid part draining as the time runs out (the hourglass), no text. Purple
        // border so they read apart from buffs.
        trackerBuffs = std::max(trackerBuffs, std::min<size_t>(te.size(), 3) * 2);
        for (size_t i = 0; i < te.size() && i < 3; ++i) {
            const int x = kHudW - (in.minimap ? 87 : 26), y = 4 + (int)i * 22;
            ui::Image ic = te[i].iconSpell ? ui::assets().spellIcon(te[i].iconSpell) : ui::Image();
            const float frac = te[i].leftMs > 0 && te[i].totalMs > 0
                                   ? std::min(1.0f, (float)te[i].leftMs / (float)te[i].totalMs) : 1.0f;
            if (ic.ok()) {
                l.image(x, y, 12, 12, ic, 0x55FFFFFFu);   // see-through, as the aura tiles
                if (frac > 0.0f) l.imagePart(x, y + 12 - (int)(12 * frac + 0.5f), 12, (int)(12 * frac + 0.5f), ic, 0, 1.0f - frac, 1, 1);   // solid, draining
            } else {
                // no known spell icon (stones, oils, lures): the hourglass itself, draining, and no text
                l.rect(x, y, 12, 12, hudRgba(20, 20, 30, 120));
                const uint32_t sand = ui::kFrame;
                l.rect(x + 2, y + 1, 8, 1, sand); l.rect(x + 2, y + 10, 8, 1, sand);   // caps
                for (int r = 0; r < 4; ++r) {   // glass walls narrowing to the waist
                    l.rect(x + 2 + r, y + 2 + r, 1, 1, sand); l.rect(x + 9 - r, y + 2 + r, 1, 1, sand);
                    l.rect(x + 5 - r, y + 6 + r, 1, 1, sand); l.rect(x + 6 + r, y + 6 + r, 1, 1, sand);
                }
                const int sandRows = (int)(4.0f * frac + 0.5f);   // sand left in the top bulb
                for (int r = 0; r < sandRows; ++r) l.rect(x + 3 + r, y + 2 + r, 6 - 2 * r, 1, hudRgba(230, 200, 90, 200));
                for (int r = 0; r < 4 - sandRows; ++r) l.rect(x + 5 - r, y + 9 - r, 2 + 2 * r, 1, hudRgba(230, 200, 90, 200));
            }
            l.outline(x - 1, y - 1, 14, 14, hudRgba(160, 90, 255));
        }
    }
    // UI stage 12: cooldowns of actions that are not on the crossbars shown now, under the player frame: icon, clock, time
    for (size_t i = 0; i < in.cooldowns.size() && i < 6; ++i) {
        const HudCooldown& hc = in.cooldowns[i];
        const int sz = 16, x = 4 + (int)i * 20, y = kFrameY + (int)(100 * kFrameScale) + 1;
        if (hc.icon.ok()) l.image(x, y, sz, sz, hc.icon);
        else { l.rect(x, y, sz, sz, hudRgba(20, 20, 30, 220)); l.textCentered(x + sz / 2, y + 3, auraInitials(hc.name), kWhite, false); }
        cdSweep(l, x, y, sz, hc.totalMs ? (float)hc.ms / (float)std::max(hc.totalMs, hc.ms) : 1.0f, hudRgba(0, 0, 0, 160), false);
        l.outline(x - 1, y - 1, sz + 2, sz + 2, kBorderC());
        l.textCentered(x + sz / 2, y + sz, cdText(hc.ms), hc.ms <= 5000 ? hudRgba(255, 80, 60) : kWhite);
    }
    // UI stage 13: the pet (hunter, warlock) under the player frame
    partyStack(l, in, 1, kFrameY + (int)(100 * kFrameScale) + 22);
    if (in.screenChat) drawScreenChat(l, in);
    if (tgt) {
        unitFrame(l, in, *tgt, false, kTargetFrameX, kFrameY);
        const int tx = kTargetFrameX + 2, tw = (int)(150 * kFrameScale);
        int ay = kFrameY + (int)(84 * kFrameScale);
        // the target's cast under its frame, like the original's target spell bar: the spell's icon, a yellow bar
        // filling up, its name and the seconds left
        w3n::CastState tc = g.castOf(tgt->guid, now);
        if (tc.active && tc.durMs && !tgt->self) {
            const float cf = std::min(1.0f, (float)(now - tc.startMs) / tc.durMs);
            const int cw = (int)(208 * kFrameScale), cx = kTargetFrameX + (int)(18 * kFrameScale);
            ui::Image ic = ui::assets().spellIcon(tc.spell);
            if (ic.ok()) { l.image(cx, ay, 11, 11, ic); l.outline(cx - 1, ay - 1, 13, 13, kBorderC()); }
            const int bx0 = cx + 14, bw0 = cw - 14;
            l.bar(bx0, ay + 1, bw0, 9, cf, hudRgba(255, 178, 0), hudRgba(0, 0, 0, 170));
            l.outline(bx0 - 1, ay, bw0 + 2, 11, kBorderC());
            char sec[16];
            snprintf(sec, sizeof sec, "%.1f", std::max(0.0f, ((float)tc.durMs - (float)(now - tc.startMs)) / 1000.0f));
            const int sw = HudList::width(sec);
            l.text(bx0 + 2, ay - 1, HudList::fit(g.spellNames.name(tc.spell), bw0 - sw - 6), kWhite);
            l.textRight(bx0 + bw0 - 2, ay - 1, sec, kWhite);
            ay += 14;
        }
        if (tgt->dead() && (tgt->field(w3n::UF::UNIT_DYNAMIC_FLAGS) & 1)) l.textCentered(tx + tw / 2, ay, ui::tr("Lootable", "Можно обыскать"), kGoldC());
        else if (!tgt->dead() && !tgt->self) {
            std::vector<w3n::AuraView> av = g.auras(*tgt, now);
            for (size_t i = 0; i < av.size() && i < 8; ++i) {
                int x = tx + 2 + (int)i * 18;
                ui::Image ic = ui::assets().spellIcon(av[i].spell);
                if (ic.ok()) l.image(x, ay, 16, 16, ic);
                else { l.rect(x, ay, 16, 16, hudRgba(20, 20, 30, 220)); l.text(x + 1, ay + 3, auraInitials(g.spellNames.name(av[i].spell)), kWhite, false); }
                l.outline(x - 1, ay - 1, 18, 18, av[i].debuff ? hudRgba(230, 40, 40) : ui::kFrame);
            }
        }
        // (the target of the target is on the touch screen, Combat tab)
    }

    if (in.minimap) drawMinimap(l, in, mv.x, mv.y);   // WoWVita
    if (in.minimap && in.minimapZoomSlider) drawMinimapZoomSlider(l, in);   // WoWVita: over the world, under the death dialog

    // ---- quest tracker (stage 5.14, 6.63): the followed quests under the minimap like the original's quest watch (up to five,
    // each with the colour its area has on the map)
    if (in.questTracker && in.followed && !in.followed->empty()) {
        // WoWVita: high on the right, just under our buffs (at the top when there are none), in smaller text (kQt of the small
        // font, placed to the sub-pixel), down to the L2 / R2 buttons
        constexpr float kQt = 0.82f;
        const int lh = (int)std::ceil(HudList::lineHeight() * kQt) - 1;
        std::vector<w3n::QuestLogEntry> log = g.questLog();
        const size_t buffs=trackerBuffs;
        w3n::GameSession::QuestFrame frame;
        const int x = kHudW - 128, yMax = kHudH - 92;
        int y = std::max(buffs ? 4 + (int)((buffs + 1) / 2) * 22 : 4, miniBottom(in) + 2), slot = 0;   // (under the minimap too)
        for (uint32_t qid : *in.followed) {
            const w3n::QuestLogEntry* ep = nullptr;
            for (const w3n::QuestLogEntry& e : log) if (e.id == qid) { ep = &e; break; }
            const int mySlot = slot++;
            if (!ep) continue;
            const w3n::QuestLogEntry& e = *ep;
            std::vector<std::string> lines = g.questProgressKnown(e,&frame);
            if (y + lh * (1 + (int)std::min<size_t>(lines.size(), 3)) > yMax) break;
            std::string t = ascii(ui::trText(g.questTitleKnown(e.id)));
            const int tWidth = HudList::fitTracker(t,116);
            l.rect(x - 2, y, tWidth + 12, lh, hudRgba(0, 0, 0, 80));   // a faint strip: readable over the sky
            l.rect(x, y + 2, 5, 5, questSlotColor(mySlot));
            l.textScaled(x + 8, y, t, e.failed ? hudRgba(255, 70, 70) : e.complete ? hudRgba(80, 230, 80) : kGoldC(), kQt);
            y += lh;
            int k = 0;
            for (const std::string& line : lines) {
                if (k++ >= 3 || line == "(complete)" || line == "(failed)") continue;
                std::string tl = " - " + ascii(ui::trText(line));
                const int tlWidth = HudList::fitTracker(tl,124);
                size_t slash = line.rfind('/');
                bool done = slash != std::string::npos && line.substr(line.rfind(' ') + 1, slash - line.rfind(' ') - 1) == line.substr(slash + 1);
                l.rect(x - 2, y, tlWidth + 4, lh, hudRgba(0, 0, 0, 80));
                l.textScaled(x, y, tl, done ? hudRgba(150, 150, 150) : kWhite, kQt);
                y += lh;
            }
            y += 2;
        }
    }

    // ---- death (stage 5.10): what to do, in the middle of the screen like the original's dialog
    {
        const w3n::Life life = g.life();
        const float here[3] = {mv.x, mv.y, mv.z};
        if (life == w3n::Life::Dead) {
            panel(l, kHudW / 2 - 90, 88, 180, 34);
            l.textCentered(kHudW / 2, 92, ui::tr("You have died.", "Вы погибли."), hudRgba(255, 70, 70));
            l.textCentered(kHudW / 2, 106, g.resurrectOffer.active ? ui::tr("Resurrection offered (touch screen)", "Предложено воскрешение (сенсорный экран)") : padText(in.old3ds ? ui::tr("{A}: Release Spirit", "{A}: освободить дух") : ui::tr("{Y}: Release Spirit", "{Y}: освободить дух")), kWhite);
        } else if (life == w3n::Life::Ghost) {
            char b[64];
            float d = g.corpseDistance(here);
            if (g.canReclaim(here, now)) snprintf(b, sizeof b, "%s", padText(in.old3ds ? ui::tr("Ghost - {A}: Resurrect", "Призрак — {A}: воскреснуть") : ui::tr("Ghost - {Y}: Resurrect", "Призрак — {Y}: воскреснуть")).c_str());
            else if (d >= 0 && d <= 39.0f) snprintf(b, sizeof b, "%s", ui::trFormat("Ghost - resurrect in %u s", "Призрак — воскреснуть через %u с", {(unsigned)((g.reclaimDelayLeftMs(now) + 999) / 1000)}).c_str());
            else if (d >= 0) snprintf(b, sizeof b, "%s", ui::trFormat("Ghost - your corpse: %.0f yd", "Призрак — ваше тело: %.0f м", {d}).c_str());
            else snprintf(b, sizeof b, "%s", ui::tr("Ghost", "Призрак"));
            l.textCentered(kHudW / 2, 48, b, hudRgba(90, 230, 255));
        }
        if (g.spiritHealerConfirm) l.textCentered(kHudW / 2, 62, ui::tr("Spirit healer: answer on the touch screen", "Целитель душ: ответьте на сенсорном экране"), kGoldC());
    }

    // ---- breath / fatigue / feign death (stage 5.26): the original's bars at the top of the screen, under the frames
    {
        int y = 82;
        for (int k = 0; k < w3n::kMirrorTimers; ++k) {
            const w3n::MirrorTimer& m = g.mirror[k];
            if (!m.active || !m.maxMs) continue;
            const uint32_t left = m.valueAt(now);
            if (m.scale > 0 && left >= m.maxMs) continue;   // filled back up: the server stops it soon
            static const uint32_t kCol[3] = {hudRgba(255, 230, 0), hudRgba(0, 128, 255), hudRgba(255, 178, 0)};
            const int w = 150, x = (kHudW - w) / 2;
            l.bar(x, y, w, 11, (float)left / (float)m.maxMs, kCol[k], hudRgba(0, 0, 0, 170));
            l.outline(x - 1, y - 1, w + 2, 13, kBorderC());
            l.textCentered(x + w / 2, y - 1, ui::trText(w3n::mirrorTimerName((uint32_t)k)), kWhite);
            y += 16;
        }
        if (g.fishBiting(now) && (now / 250) % 4 != 0)   // a bite: catch it with the interact button (the prompt at the bobber)
            l.textCentered(kHudW / 2, y + 4, ui::tr("A fish bites!", "Клюёт!"), kGoldC());
    }

    // ---- cast bar (bottom right: the place of the action bar and the cast bar of the original is the touch screen here)
    if (g.cast.active && g.cast.durMs) {
        uint32_t el = now - g.cast.startMs;
        float f = std::min(1.0f, (float)el / (float)g.cast.durMs);
        if (g.cast.channel) f = 1.0f - f;   // (parity pass: a channel drains)
        const int w = 180, x = (kHudW - w) / 2, y = in.microMenu >= 0 ? (int)((float)(hudTouchH() - 26) * kHudH / hudTouchH()) - 17 - (in.compass ? (int)(22.0f * kHudH / hudTouchH()) : 0) : kHudH - 32;   // the crossbars sit in the corners: the centre is free
                                                                                    // (WoWVita: above the micro menu)
        l.bar(x, y, w, 12, f, hudRgba(255, 190, 20), hudRgba(0, 0, 0, 160));
        l.outline(x - 1, y - 1, w + 2, 14, kBorderC());
        l.textCentered(x + w / 2, y, ascii(g.spellNames.name(g.cast.spell)), kWhite);
        char b[16];
        snprintf(b, sizeof b, "%.1f", std::max(0.0f, (g.cast.durMs - (float)el) / 1000.0f));
        l.textRight(x + w - 3, y, b, kWhite);
    }

    // (stage 5.11: no chat frame here any more - chat, combat and loot lines live in the Chat tab of the touch screen)

    // ---- controller bars (both schemes): the set the modifiers select, D-pad diamond and face-button diamond
    if (in.pad && in.pad->show) {
        const HudPadView& pv = *in.pad;
        if (pv.mode) {   // targeting mode: what the face buttons do now instead of the bars
            // 7.26: the Old 3DS has no C-Stick; L + Y aims with the Circle Pad and releasing Y (or L) takes the unit.
            const std::string t1 = btnText(pv.mode == 1 ? (in.old3ds ? ui::tr("ENEMY: left stick aims", "ВРАГ: прицел левым стиком") : ui::tr("ENEMY: right stick aims, release {R}", "ВРАГ: прицел правым стиком, отпустите {R}"))
                                                       : ui::tr("FRIEND: right stick aims, release {L}", "СОЮЗНИК: прицел правым стиком, отпустите {L}"));
            const std::string t2 = padText(pv.mode == 1 ? (in.old3ds ? ui::tr("release {Y}: take target", "отпустите {Y}: выбрать цель") : ui::tr("{B} last  {A} assist  {Y} attack  {X} next", "{B} прошлая  {A} помощь  {Y} атака  {X} следующая"))
                                                       : ui::tr("{B} yourself  {A} assist  {X} next", "{B} вы сами  {A} помощь  {X} следующая"));
            panel(l, kHudW / 2 - 109, kHudH - 68, 218, 30);
            ui::Image ti = ui::assets().sprite(pv.mode == 1 ? "cp_target_enemy" : "cp_target_friend");   // UI stage 11
            const int tx0 = ti.ok() ? kHudW / 2 - 79 : kHudW / 2 - 105;
            if (ti.ok()) l.image(kHudW / 2 - 106, kHudH - 65, 24, 24, ti);
            l.text(tx0, kHudH - 65, t1, pv.mode == 1 ? hudRgba(255, 90, 90) : hudRgba(110, 255, 110));
            l.text(tx0, kHudH - 53, t2, kWhite);
        } else {
            const bool old = in.old3ds;   // 7.21: the Old 3DS has no ZL/ZR and no C-Stick; its D-pad may be the camera
            // UI stage 2: crossbars in the bottom corners (the centre stays on the world) - D-pad diamond bottom left,
            // face buttons bottom right, icons 22 px,
            // the button's glyph in the corner, cooldowns as a dark sweep from the top and seconds
            static const int kDx[4] = {0, 23, 0, -23}, kDy[4] = {-19, 0, 19, 0};   // up, right, down, left
            const int cs = 22;
            const bool comp = pv.compSet != 0;   // WoWVita (#267): a rear key section is active
            // L2/R2 keeps its established purple indicator; the new L3/R3 tier is cyan (gold: L1/R1)
            const uint32_t kSection = rearSetSection(pv.compSet) == 3 ? hudRgba(90, 230, 255) : hudRgba(190, 110, 255);
            // UI stage 11: with ConsolePort's art (ui.w3dp built with --consoleport) the cells are round, like its bars:
            // the icon cut round, its ring over it, the button's glyph picture in the corner
            const ui::Image ring = ui::assets().sprite("cp_ring"), ringHl = ui::assets().sprite("cp_ring_hl");
            static const char* kGlyphPic[8] = {"cp_dpad_up", "cp_dpad_right", "cp_dpad_down", "cp_dpad_left", "cp_btn_x", "cp_btn_a",
                                               "cp_btn_b", "cp_btn_y"};
            // On the Old 3DS the D-pad is always the hotbar (X changes the set).
            for (int b = 0; b < 8; ++b) {
                int cx = b < 4 ? 37 : kHudW - 37, cy = kHudH - 41;   // (UI stage 8: up 7 px - the experience bar is under them)
                int x = cx + kDx[b % 4] - cs / 2, y = cy + kDy[b % 4] - cs / 2;   // (the signs by place: btnSlotGlyph)
                const HudBarCell& c = pv.cells[b];
                if (ring.ok()) {
                    const float ccx = x + cs * 0.5f, ccy = y + cs * 0.5f, r = cs * 0.5f;
                    disc(l, ccx, ccy, r, c.fixed ? hudRgba(30, 30, 40, 170) : hudRgba(10, 10, 20, 200));
                    if (c.icon.ok()) disc(l, ccx, ccy, r - 0.5f, 0xFFFFFFFFu, &c.icon);
                    else if (comp && !c.name.empty()) {
                        l.textCentered(x + cs / 2, y + 7, HudList::fit(ascii(c.name), cs + 10, ui::Font::Small), kWhite, true, ui::Font::Small);
                    } else if (!c.name.empty()) {
                        std::string nm = c.fixed ? ascii(c.name) : auraInitials(c.name);
                        l.textCentered(x + cs / 2, y + 6, HudList::fit(nm, cs + 6), c.fixed ? kGrey : kWhite, false);
                    }
                    cellCooldown(l, x, y, cs, c, true, now);   // UI stage 12: the clock sweep, the time, the flash
                    if (c.count) l.textRight(x + cs, y + cs - 10, std::to_string(c.count), kWhite);
                    const int rs = cs + 8;
                    const bool lit = c.active || pv.binding;
                    l.image(x - 4, y - 4, rs, rs, (lit || comp) && ringHl.ok() ? ringHl : ring,
                            pv.binding ? hudRgba(90, 230, 255) : comp ? kSection : c.active ? hudRgba(255, 210, 60) : hudRgba(255, 255, 255));
                    // (ConsolePort's glyph pictures are Xbox buttons: the Vita's signs as text instead)
                    l.text(x + 1, y - 2, btnSlotGlyph(b), kGoldC());
                    continue;
                }
                l.rect(x, y, cs, cs, c.fixed ? hudRgba(30, 30, 40, 160) : hudRgba(10, 10, 20, 190));
                if (c.icon.ok()) l.image(x, y, cs, cs, c.icon);
                else if (comp && !c.name.empty()) {
                    l.textCentered(x + cs / 2, y + 7, HudList::fit(ascii(c.name), cs + 10, ui::Font::Small), kWhite, true, ui::Font::Small);
                } else if (!c.name.empty()) {
                    std::string nm = c.fixed ? ascii(c.name) : auraInitials(c.name);
                    l.textCentered(x + cs / 2, y + 6, HudList::fit(nm, cs + 6), c.fixed ? kGrey : kWhite, false);
                }
                cellCooldown(l, x, y, cs, c, false, now);   // UI stage 12: the clock sweep, the time, the flash
                if (c.count) l.textRight(x + cs, y + cs - 10, std::to_string(c.count), kWhite);
                l.outline(x - 1, y - 1, cs + 2, cs + 2, pv.binding ? hudRgba(90, 230, 255) : comp ? kSection : c.active ? hudRgba(255, 210, 40) : kBorderC());
                l.text(x + 1, y - 2, btnSlotGlyph(b), kGoldC());
            }
            // Crossbar modifier feedback is HUD geometry, not a platform-specific touch control.
            // Draw inactive markers too, so the two section indicators never disappear.
            // WoWVita (#267): gold L1/R1, purple L2/R2, cyan L3/R3 (the active section is what the buttons do now)
            if (!old) for (int k = 0; k < 2; ++k) {
                const bool on = comp ? ((((pv.compSet - 1) % 3) + 1) & (1 << k)) != 0 : (k ? pv.rightHeld : pv.leftHeld) || (pv.set & (1 << k));
                const uint32_t lit = comp ? kSection : kGoldC();
                const int cx = k ? kHudW - 37 : 37, cy = kHudH - 41;
                l.rect(cx - 8, cy - 5, 16, 10, !on ? hudRgba(0, 0, 0, 190) : comp ? (rearSetSection(pv.compSet) == 3 ? hudRgba(20, 80, 100, 245) : hudRgba(70, 30, 120, 245)) : hudAlpha(ui::kRowSel, 245));
                l.outline(cx - 8, cy - 5, 16, 10, on ? lit : hudRgba(150, 150, 150, 220));
                l.rect(cx - 3, cy - 1, 6, 2, on ? lit : hudRgba(150, 150, 150, 220));
            }
            if (old) {
                // 7.21: X cycles the four sets; there are no ZL/ZR modifiers. The D-pad is the hotbar (4 slots of the set).
                char t[48];
                snprintf(t, sizeof t, "%s %s %d", btnName(Btn::X), ui::tr("set", "набор"), pv.set + 1);
                l.rect(kHudW - 70, kHudH - 85, 66, 11, hudRgba(0, 0, 0, 120));
                l.textCentered(kHudW - 37, kHudH - 85, t, kGoldC(), false);
                l.text(4, kHudH - 85, btnText(ui::tr("{L}: target  {R}: attack", "{L}: цель  {R}: атака")).c_str(), kGrey, false);
            }
            // (WoWVita: L2 / R2 and the page are touch buttons: hudBuildTouch)
        }
    }

    // ---- UI stage 8: the experience bar along the bottom edge, like the original's above its action bar: purple, blue
    // while rested, the rested experience ahead of it lighter up to the tick, 20 segments (no numbers: the bar says enough)
    static uint32_t levelSeen = 0, levelUpMs = 0, levelUpTo = 0;
    static uint64_t xpOf = 0;
    if (g.objects.self() != xpOf) { xpOf = g.objects.self(); levelSeen = levelUpMs = levelUpTo = 0; }
    if (me) {
        const uint32_t xp = me->field(w3n::UF::PLAYER_XP), next = me->field(w3n::UF::PLAYER_NEXT_LEVEL_XP);
        const uint32_t rested = me->field(w3n::UF::PLAYER_REST_STATE_EXPERIENCE);
        const bool isRested = ((me->field(w3n::UF::PLAYER_BYTES_2) >> 24) & 0xFF) == 1 && rested > 0;
        const uint32_t lv = me->level();
        if (levelSeen && lv > levelSeen) { levelUpMs = now ? now : 1; levelUpTo = lv; }
        if (lv) levelSeen = lv;
        if (in.xpBar && next > 0) {
            l.fade = 255;
            const int h = 5, y = kHudH - h, w = kHudW;
            const uint32_t col = isRested ? hudRgba(0, 100, 224) : hudRgba(148, 0, 140);
            l.rect(0, y - 2, w, 1, hudRgba(0, 0, 0, 200));
            l.rect(0, y - 1, w, 1, hudAlpha(kBorderC(), 200));
            l.rect(0, y, w, h, hudRgba(0, 0, 0, 150));
            const float f = std::min(1.0f, (float)xp / (float)next);
            const float fr = std::min(1.0f, (float)(xp + (isRested ? rested : 0)) / (float)next);
            const int fx = (int)lroundf(f * w), rx = (int)lroundf(fr * w);
            if (rx > fx) l.rect(fx, y, rx - fx, h, hudAlpha(col, 80));
            // ConsolePort's XPBar.blp is the bar's FILL texture (the addon sets it with SetStatusBarTexture and tints it),
            // not a frame: drawn over the whole bar it hid the fill, so the bar always looked empty. It is clipped to f.
            const ui::Image cp = ui::assets().sprite("cp_xpbar");
            ui::Image tex = cp.ok() ? cp : ui::assets().sprite("bar");
            if (fx > 0) {
                if (tex.ok()) l.imagePart(0, y, fx, h, tex, 0, 0, f, 1, col);
                else { l.rect(0, y, fx, h, col); l.rect(0, y, fx, 1, hudAlpha(0xFFFFFFFFu, 60)); }
            }
            if (!cp.ok()) for (int i = 1; i < 20; ++i) l.rect(w * i / 20, y, 1, h, hudRgba(0, 0, 0, 150));   // the segments
            if (isRested && fr < 1.0f) {   // the rested tick
                ui::Image tick = ui::assets().sprite("exhaustion_tick");
                if (tick.ok()) l.image(rx - 6, y - 5, 12, 12, tick);
                else { l.rect(rx - 1, y - 3, 3, h + 3, hudRgba(120, 180, 255)); }
            }
        }
    }
    // ---- UI stage 8: the original's UIErrorsFrame at the top centre: red = what could not be done (not enough money, out of
    // range, ...), yellow = what happened (quest progress, a spell learned); newest at the bottom, each fades after 4 s
    {
        l.fade = 255;
        int y = 62;
        for (const w3n::UiError& e : g.uiErrors) {
            const uint32_t age = now - e.ms;
            if (age > 4000) continue;
            const int a = age > 3000 ? (int)(255 - (age - 3000) * 255 / 1000) : 255;
            l.textCentered(kHudW / 2, y, ui::trText(e.text), e.info ? hudAlpha(ui::kGold, a) : hudRgba(255, 26, 26, a), true, ui::Font::Normal);
            y += HudList::lineHeight(ui::Font::Normal);
        }
        // experience just gained: "+54 XP", large, rising from the middle of the top screen and fading (older ones above)
        int slot = 0;
        for (auto it = g.xpGains.rbegin(); it != g.xpGains.rend(); ++it, ++slot) {
            const uint32_t age = now - it->ms;
            if (age > 2600) continue;
            const int rise = (int)(age * 16 / 1000) + slot * 16;
            const int a = age > 1900 ? (int)(255 - (age - 1900) * 255 / 700) : 255;
            char t[48];
            snprintf(t, sizeof t, "+%u XP", (unsigned)it->xp);
            l.textCentered(kHudW / 2, 150 - rise, t, hudRgba(190, 140, 255, a), true, ui::Font::Large);
        }
    }
    // ---- UI stage 9: duels (the countdown, leaving the area, who won) and following
    {
        l.fade = 255;
        const w3n::GameSession::DuelState& d = g.duel;
        if (d.fighting && d.startMs && now < d.startMs) {
            const unsigned sec = (unsigned)((d.startMs - now + 999) / 1000);
            l.textCentered(kHudW / 2, 96, std::to_string(sec), ui::kGold, true, ui::Font::Large);
        }
        if (d.outOfBounds) {
            const uint32_t gone = now - d.outMs;
            const unsigned left = gone >= 10000 ? 0 : (unsigned)((10000 - gone + 999) / 1000);
            char t[96];
            snprintf(t, sizeof t, "%s", ui::trFormat("Leaving the duel area: you lose in %u s", "Вы покидаете место дуэли: поражение через %u с", {left}).c_str());
            l.textCentered(kHudW / 2, 128, t, hudRgba(255, 60, 40), true, ui::Font::Normal);
        }
        if (!d.result.empty() && d.resultMs && now - d.resultMs < 5000)
            l.textCentered(kHudW / 2, 128, ui::trText(d.result), ui::kGold, true, ui::Font::Normal);
        if (g.following) {
            const std::string t = std::string(ui::tr("Following ", "Следование: ")) + g.followingName;
            const int w = HudList::width(t);
            l.rect(kHudW / 2 - w / 2 - 3, kHudH - 46, w + 6, HudList::lineHeight() + 1, hudRgba(0, 0, 0, 110));
            l.textCentered(kHudW / 2, kHudH - 46, t, hudRgba(255, 230, 120));
        }
    }
    // ---- UI stage 10: aiming a ground spell - its name and the buttons (the ring itself is drawn in the world)
    if (in.placeHint) {   // two short lines between the crossbar clusters
        l.fade = 255;
        const std::string t1 = HudList::fit(in.placeHint, 230);
        const std::string t2 = in.old3ds
            ? padText(ui::tr("Left stick: aim | {A}: cast", "Левый стик: прицел | {A}: каст"))
            : std::string(ui::tr("Right stick aim | again: cast | cancel", "Правый стик: прицел | ещё раз: каст | отмена"));
        const int w = std::max(HudList::width(t1), HudList::width(t2)), lh = HudList::lineHeight(), y = kHudH - 72;
        l.rect(kHudW / 2 - w / 2 - 4, y - 1, w + 8, 2 * lh + 2, hudRgba(0, 0, 0, 150));
        l.textCentered(kHudW / 2, y, t1, hudRgba(255, 210, 90));
        l.textCentered(kHudW / 2, y + lh, t2, kWhite);
    }
    // ---- UI stage 8: a new level, in big golden letters for a few seconds
    if (levelUpMs && now - levelUpMs < 6000) {
        const uint32_t age = now - levelUpMs;
        const int a = age > 5000 ? (int)(255 - (age - 5000) * 255 / 1000) : 255;
        char t[96];
        snprintf(t, sizeof t, "%s", ui::trFormat("Congratulations, you have reached level %u!", "Поздравляем, вы достигли %u-го уровня!", {(unsigned)levelUpTo}).c_str());
        l.textCentered(kHudW / 2, 112, t, hudAlpha(ui::kGold, a), true, ui::Font::Large);
    }

    // ---- stage 5.45: the zone's name over the top screen on entering it (the original's ZoneTextFrame): gold, large, with the
    // subzone smaller under it; fades in and out
    if (in.zoneBig && in.zoneBig[0] && in.zoneAlpha > 0) {
        l.fade = 255;
        const int a = std::clamp(in.zoneAlpha, 0, 255);
        const int lh = HudList::lineHeight(ui::Font::Large);
        l.textCentered(kHudW / 2, 37, HudList::fit(in.zoneBig, kHudW - 24, ui::Font::Large), hudAlpha(ui::kGold, a), true, ui::Font::Large);
        if (in.zoneSmall && in.zoneSmall[0])
            l.textCentered(kHudW / 2, 37 + lh, HudList::fit(in.zoneSmall, kHudW - 24, ui::Font::Normal), hudRgba(255, 235, 160, a), true, ui::Font::Normal);
    }

    // ---- offline: C'Thun's whispers, purple text in a slimy font in the middle of the screen (never dimmed by the HUD fade)
    if (in.centerText && in.centerText[0] && in.centerAlpha > 0) {
        l.fade = 255;
        l.whisperText(kHudW / 2, kHudH / 2, in.centerText, hudRgba(135, 35, 200, std::clamp(in.centerAlpha, 0, 255)), kHudW - 60);
    }

    // ---- 5.35e: FPS and ping, small, at the bottom centre (never dimmed)
    if (in.showStats) {
        l.fade = 255;
        char t[40];
        if (in.pingMs) snprintf(t, sizeof t, "%.0f FPS  %lu ms", in.fps, (unsigned long)in.pingMs);
        else snprintf(t, sizeof t, "%.0f FPS  -- ms", in.fps);
        const int w = HudList::width(t), h = HudList::lineHeight();
        const int y = 2;   // WoWVita: top centre, between the frames (was at the bottom, under the bars)
        l.rect(kHudW / 2 - w / 2 - 3, y - 1, w + 6, h + 2, hudRgba(0, 0, 0, 110));
        const uint32_t pc = !in.pingMs ? kGrey : in.pingMs < 120 ? hudRgba(120, 230, 120) : in.pingMs < 250 ? hudRgba(240, 210, 80)
                                                                                                   : hudRgba(255, 90, 80);
        // FPS white, ping coloured by how good it is
        char f[16];
        snprintf(f, sizeof f, "%.0f FPS  ", in.fps);
        // stage 6.12: how many objects are fading in / out right now (0 standing still; > 0 while things appear)
        char fd[40] = "";
        if (in.fading >= 0) snprintf(fd, sizeof fd, "  ~%d", in.fading);
        if (in.drawDistYd > 0) {   // 6.72: "  320yd 64%" - the shortened draw distance and how much detail is left
            const size_t n = strlen(fd);
            snprintf(fd + n, sizeof fd - n, "  %dyd %d%%", in.drawDistYd, in.detailPct);
        }
        const int x0 = kHudW / 2 - w / 2 - HudList::width(fd) / 2;
        const int fw = l.text(x0, y, f, kWhite);
        const int pw = l.text(x0 + fw, y, t + strlen(f), pc);
        if (fd[0]) l.text(x0 + fw + pw, y, fd, kGrey);
    }

}

// WoWVita micro menu hit test: a finger-sized box per button (from above the cast bar's row to the screen's edge)
int hudMicroMenuHit(int x, int y) {
    hudUseTouchCanvas(true);
    int i = -1;
    if (!(y < kMicroY - 6 || y >= kHudH || x < kMicroX - 1)) {
        i = (x - (kMicroX - 1)) / kMicroStep;
        if (i >= 8) i = -1;
    }
    hudUseTouchCanvas(false);
    return i;
}
int hudMicroMenuTab(int i) {
    // GameUi::Tab: Chat 0, Bags 1, Gear 2, Spells 3, Quests 4, Combat 5, Map 6, Social 7, Settings 8
    static const int kTab[8] = {5, 6, 1, 3, 4, 0, 7, 8};
    return i >= 0 && i < 8 ? kTab[i] : -1;
}

// WoWVita: the L2 / R2 buttons' top in the touch canvas - just above the D-pad / face clusters of the HUD, whatever the two scales
int hudTouchModY() {
    const float clusterTop = 71.0f * hudScale() / hudTouchScale();   // the clusters' top above the bottom edge, in touch units
    return hudTouchH() - (int)(clusterTop + 0.5f) - 17;
}

// WoWVita: the touch buttons of the top screen on their own canvas (hudSetTouchScale): L2 / R2 and the page over the bar
// clusters (New 3DS scheme), the micro menu (WoW-style layout). Drawn after the HUD.
void hudBuildTouch(HudList& l, const HudInput& in) {
    using ui::tr;
    l.clear();
    hudUseTouchCanvas(true);
    if (in.pad && in.pad->show && !in.pad->mode && !in.old3ds && !in.charSheet && !in.wardrobePreview) {
        const HudPadView& pv = *in.pad;
        const int y = hudTouchModY();
        if (in.l2r2 == 0) {   // these are the real L2 / R2 touch buttons: keep them
            for (int k = 0; k < 2; ++k) {   // ZL / ZR lit when their set (or both) is on; a tap switches it (main.cpp)
                const bool on = (pv.set & (1 << k)) != 0;
                const int x = k ? kHudW - 34 : 2;   // above its cluster: ZL over the D-pad, ZR over the face buttons
                l.rect(x, y, 32, 15, on ? hudAlpha(ui::kRowSel, 230) : hudRgba(0, 0, 0, 150));
                l.outline(x, y, 32, 15, on ? kGoldC() : hudRgba(150, 150, 150, 200));
                l.textCentered(x + 16, y + 2, btnName(k ? Btn::ZR : Btn::ZL), on ? kGoldC() : kGrey, false);
            }
            char t[16];
            snprintf(t, sizeof t, "p%d", pv.page + 1);
            l.text(38, y + 3, t, kGrey);
        }
        // WoW's DurabilityFrame (FrameXML 1.12.1 DurabilityFrame.xml / .lua): the figure under the minimap, the parts cut from
        // Interface\Durability\UI-Durability-Icons (skin sprites dur_*), laid out with the original's anchors. An item under 25%
        // tints its part yellow, a broken one (0) red; the body parts then show, the others dim (alpha .5); the weapon, shield
        // (a weapon in the off hand: the weapon art) and the bow show only while they alert. Nothing while no item alerts.
        {
            int alert[11];
            for (int i = 0; i < 11; ++i) {
                const int v = in.durParts[i];
                alert[i] = v == 255 ? 0 : v == 0 ? 2 : v < 25 ? 1 : 0;
            }
            {
                struct Part { const char* spr; float x, y, w, h; };   // x, y: top left in the frame's own pixels (centre x = 0), y down
                static const Part kParts[11] = {
                    {"dur_head", -9, 0, 18, 22},       {"dur_shoulders", -24, 6, 48, 22}, {"dur_chest", -10, 13, 20, 22},
                    {"dur_wrists", -22, 21, 44, 22},   {"dur_hands", -21, 28, 42, 18},    {"dur_waist", -8, 29, 16, 5},
                    {"dur_legs", -14.5f, 32, 29, 20},  {"dur_feet", -20.5f, 44, 41, 32},  {"dur_weapon", -42, 15.5f, 20, 45},
                    {"dur_shield", 22, 6.5f, 25, 31},  {"dur_ranged", 20.5f, 32.5f, 28, 38}};
                static const int kOrder[11] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
                const float k = 0.5f * hudScale() / hudTouchScale();       // scale with the HUD, independent of the touch-button canvas
                const float right = (float)(kHudW - 2);
                const float cx = right - 48.5f * k;
                const float top = (float)(in.l2r2 == 0 ? y - 2 : y + 15) - 76.0f * k;
                for (int idx : kOrder) {
                    const bool separate = idx >= 8;
                    if (separate && in.durParts[idx] == 255) continue;
                    Part pt = kParts[idx];
                    if (idx == 9 && in.durOffWeapon) pt = {"dur_weapon", 22, 10.0f, 20, 45};   // OffWeapon: the weapon art right of the wrists
                    const uint32_t col = alert[idx] == 2 ? hudRgba(237, 18, 18) : alert[idx] == 1 ? hudRgba(255, 209, 46) : hudRgba(255, 255, 255, 128);
                    const float x0 = cx + pt.x * k, y0 = top + pt.y * k;
                    ui::Image im = ui::assets().sprite(pt.spr);
                    if (im.ok()) l.imagePartF(x0, y0, pt.w * k, pt.h * k, im, 0, 0, 1, 1, col);
                    else l.quadF(x0, y0, x0 + pt.w * k, y0 + pt.h * k, 0, 0, 0, 0, col, ui::kTexNone, kHudFlat);   // no skin sprites (converter run without the file): a block
                }
            }
        }
    }
    if (!in.wardrobePreview) {
        drawMicroMenu(l, in);
        if (in.compass && in.microMenu >= 0) {
            const int cx = kHudW / 2, w = 174, y = kMicroY - 19;
            l.fade = 255;
            // Transparent compass: one thin baseline and cardinal directions only.
            l.rect(cx - w/2, y + 12, w, 1, kBorderC());
            static const char* dirs[] = {"N","W","S","E"};
            for (int i = 0; i < 32; ++i) {
                const float a = remainderf(i * 0.19634954f - in.camYaw, 6.2831853f);
                if (fabsf(a) > 1.48f) continue;
                const int x = cx - (int)lroundf(a * 52);
                if (i % 8 == 0) l.textCentered(x, y + 1, dirs[i/8], kGoldC(), true, ui::Font::Small);
                const int tick = i % 8 == 0 ? 4 : (i % 2 == 0 ? 3 : 2);
                l.rect(x, y + 13 - tick, 1, tick, kBorderC());
            }
            l.rect(cx, y + 12, 1, 3, kWhite);
            if (in.compassHasQuest) {
                const float a = remainderf(in.compassBearing - in.camYaw, 6.2831853f);
                const int x = cx - (int)lroundf(std::clamp(a, -1.48f, 1.48f) * 52);
                // Restore the original compass glyph at the current marker height.
                // Bearings outside the visible arc use the original direction arrows.
                const char* glyph = fabsf(a) > 1.48f ? (a > 0 ? "<" : ">") :
                                    in.compassQuestTurnIn ? "?" : "!";
                const int top = y - HudList::lineHeight(ui::Font::Normal) / 2;
                l.textCentered(x, top, glyph, kGoldC(), true, ui::Font::Normal);
            }
        }
    }
    hudUseTouchCanvas(false);
}

int hudZoomHit(int x, int y) {
    if (x < kZoomX - 3 || x >= kZoomX + 34 || y < kZoomY - 3 || y >= kZoomY + 17) return 0;
    return x < kZoomX + 15 ? 1 : -1;
}

// (g_partyHits / g_partyBtn / g_partyFolded live in the file's anonymous namespace above)
int hudPartyTap(int x, int y, uint64_t* guid) {
    if (g_partyBtn[2] && x >= g_partyBtn[0] && y >= g_partyBtn[1] && x < g_partyBtn[0] + g_partyBtn[2] && y < g_partyBtn[1] + g_partyBtn[3]) {
        g_partyFolded = !g_partyFolded;
        return 2;
    }
    if (!g_partyFolded)
        for (const PartyHit& h : g_partyHits)
            if (x >= h.x && y >= h.y && x < h.x + h.w && y < h.y + h.h) { if (guid) *guid = h.guid; return 1; }
    return 0;
}

bool hudPlayerPortraitHit(int x, int y) {   // WoWVita: the round portrait of the player's frame (a finger's margin round it)
    const FrameGeo fg{kPlayerFrameX, kFrameY, true};
    const float dx = x - fg.x(kPortraitCx), dy = y - fg.y(kPortraitCy), r = kPortraitR * kFrameScale + 5.0f;
    return dx * dx + dy * dy <= r * r;
}

bool hudMinimapHit(int x, int y) {
    const float dx = x - miniCx(), dy = y - miniCy();
    return dx * dx + dy * dy <= (kMiniR + 4) * (kMiniR + 4);
}
