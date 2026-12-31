// Draws the companion gear screens (Social > Gear: worn gear, Give list, companion bag, refusals) with the PC rasteriser
// from a synthetic session, so they can be looked at without a console. Not a test: it writes PNGs.
//   companion_ui_render outdir
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#define private public
#define protected public
#include "game_ui.hpp"
#include "ui_style.hpp"
#include "ui_raster.hpp"
#include "../../platform/src/panel_chrome.hpp"   // the frame/bar the platform draws around the window
#undef private
#undef protected
#include "offline/offline_options.hpp"   // the Realm page's options, flipped and saved below

void uiWriteFileAsync(const char* path, const std::string& data) {
    if (FILE* f = fopen(path, "wb")) { fwrite(data.data(), 1, data.size(), f); fclose(f); }
}

using namespace w3n;

static void addItem(GameSession& s, uint32_t entry, const char* name, uint32_t quality, uint32_t invType, uint32_t reqLevel) {
    ItemInfo& i = s.items_[entry];
    i.entry = entry; i.name = name; i.quality = quality; i.inventoryType = invType; i.requiredLevel = reqLevel; i.itemLevel = reqLevel;
    i.maxStack = 20;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    GameSession s;
    s.selfName = "Testone";

    // the player: a backpack with a few things to give
    const uint64_t selfGuid = 1;
    {
        WorldObject me;
        me.guid = selfGuid; me.type = ObjType::Player; me.self = true;
        me.fields.assign(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * kSlotBackpackEnd + 4, 0);
        s.objects.objs_[selfGuid] = me;
        s.objects.setSelf(selfGuid);
        s.self_ = selfGuid;
    }
    struct Bp { uint32_t entry; uint32_t count; const char* name; uint32_t q, inv, lvl; };
    const Bp pack[] = {
        {9101, 1, "Ironforge Breastplate", 2, 5, 38}, {9102, 1, "Thornfang Dagger", 2, 13, 37}, {9103, 5, "Linen Bandage", 1, 0, 0},
        {9104, 3, "Elixir of Fortitude", 1, 0, 0}, {9105, 1, "Staff of the Shade", 3, 17, 40}, {9106, 12, "Silk Cloth", 1, 0, 0},
        {9107, 1, "Hearthstone", 1, 0, 0},
    };
    {
        WorldObject* me = s.objects.find(selfGuid);
        uint64_t g = 500;
        uint8_t slot = kSlotBackpackFirst;
        for (const Bp& b : pack) {
            addItem(s, b.entry, b.name, b.q, b.inv, b.lvl);
            WorldObject it;
            it.guid = ++g; it.type = ObjType::Item;
            it.fields.assign(UF::ITEM_FIELD_ENCHANTMENT + 8, 0);
            it.fields[UF::OBJECT_ENTRY] = b.entry;
            it.fields[UF::ITEM_FIELD_STACK_COUNT] = b.count;
            s.objects.objs_[it.guid] = it;
            me->fields[UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * slot] = (uint32_t)it.guid;
            ++slot;
        }
    }

    // the companion's items (slot -> name)
    static const char* const kNames[19] = {"Helm", "Amulet", "Pauldrons", "Shirt", "Breastplate", "Girdle", "Legguards", "Boots", "Bracers", "Gauntlets",
                                            "Ring", "Ring", "Trinket", "Trinket", "Cloak", "Sword", "Shield", "Bow", "Tabard"};
    auto fill = [&](CompanionGearView& v, const char* prefix, uint32_t mask, uint32_t quality) {
        for (int sl = 0; sl < 19; ++sl) {
            if (!(mask & (1u << sl))) continue;
            static std::vector<std::string> keep;
            keep.push_back(std::string(prefix) + " " + kNames[sl]);
            const uint32_t entry = 9200 + (uint32_t)sl;
            addItem(s, entry, keep.back().c_str(), quality, 1, 38);
            v.equipment[(size_t)sl] = entry;
        }
    };
    s.party.inGroup = true;
    PartyMember m1; m1.guid = 0xB01; m1.name = "Thrall"; m1.status = 1; m1.level = 40;
    PartyMember m2; m2.guid = 0xB02; m2.name = "Jaina"; m2.status = 1; m2.level = 40;
    s.party.members = {m1, m2};

    PadConfig cfg;
    ActionLayout bars;
    float pos[3] = {0, 0, 0};
    GameUi ui;
    GameUi::Input in{0, false, 0, 0, pos, 0.0f, 1000, "Testone", nullptr, &cfg, &bars};
    in.offline = true;
    ui.setTab(GameUi::Tab::Social);
    ui.subSocial_ = 5;

    auto shot = [&](const char* name) {
        in.nowMs += 300;
        const bool dr = ui.draw(s, in, 30.0f, 85);
        fprintf(stderr, "draw=%d buttons=%zu tab=%d sub=%d\n", (int)dr, ui.buttons().size(), (int)ui.tab(), ui.subSocial_);
        Canvas c(kTouchW * 4, kTouchH * 4);   // (the UI draws at four times the touch screen)
        c.draw(ui.screen());
        c.png(dir + "/comp_" + name + ".png");
        printf("wrote comp_%s.png\n", name);
    };

    // Casual: heirlooms (teal), AutoGear on, a heirloom weapon inspected
    {
        CompanionGearView v;
        v.guid = 0xB01; v.name = "Thrall"; v.level = 40; v.cls = 1; v.autoGear = true; v.bagCap = 6;
        v.heirloomMask = 0x3FFF7;
        fill(v, "Heirloom", v.heirloomMask, 2);
        s.companionGear = v;
        ui.compGearGuid_ = 0xB01;
        ui.compGearSlot_ = 15;
        shot("1_casual_gear");
    }
    // Hardcore: recruitment gear, AutoGear off, two locked slots, a worn piece
    {
        CompanionGearView v;
        v.guid = 0xB01; v.name = "Thrall"; v.level = 40; v.cls = 1; v.autoGear = false; v.bagCap = 6;
        v.recruitMask = 0x3CFF5;
        fill(v, "Recruit's", v.recruitMask, 1);
        v.lockedSlots = (1u << 0) | (1u << 4);
        v.durabilityLost[4] = 18;
        s.companionGear = v;
        ui.compGearSlot_ = 4;
        shot("2_hardcore_gear");
    }
    // Give: the player's backpack
    {
        ui.compGearView_ = 1; ui.compGearScroll_ = 0;
        shot("3_give_list");
    }
    // Bag: what the companion carries, then the same list in Return mode
    {
        s.companionGear.bag = {{9104, 3}, {9103, 5}, {9106, 12}, {9107, 1}};
        ui.compGearView_ = 2; ui.compGearReturn_ = false;
        shot("4_bag_wear");
        ui.compGearReturn_ = true;
        shot("5_bag_return");
        s.companionGear.bag.clear();
        shot("6_bag_empty");
    }
    // Refusals shown in place of the doll
    {
        ui.compGearView_ = 0; ui.compGearReturn_ = false;
        s.companionGear.status = 4;
        shot("7_bag_full");
        s.companionGear.status = 3;
        shot("8_not_yours");
        s.companionGear.status = 0;
    }
    // Second companion not loaded yet
    {
        ui.compGearGuid_ = 0xB02;
        s.companionGear.guid = 0xB01;
        shot("9_loading");
    }
#if defined(W3D_COMPAT)
    ui.setTab(GameUi::Tab::Settings);
    auto has = [&](int arg) {
        for (const auto& b : ui.buttons()) if (b.act == GameUi::Act::Setting && b.arg == arg) return true;
        return false;
    };
    auto require = [](bool ok, const char* what) {
        if (!ok) { fprintf(stderr, "Settings regression: %s\n", what); std::exit(1); }
    };
    ui.subSettings_ = 0;
    shot("10_controls");
    for (int arg : {0, 1, 230, 231, 232}) require(!has(arg), "unsupported control action visible");
    for (int arg : {10, 11, 12, 20, 21, 30, 31, 40, 50, 51, 190, 191, 255, 256}) require(has(arg), "supported control missing");
    GameUi::Output out;
    ui.doAction(s, in, GameUi::Act::Setting, 31, out);
    require(cfg.toggleModifiers, "Toggle works");
    ui.doAction(s, in, GameUi::Act::Setting, 30, out);
    require(!cfg.toggleModifiers, "Hold works");
    {   // A button label that shrinks to fit is drawn whole, never cut with "..": the
        // fit budget used to truncate to one pixel under the label's own width for some
        // widths, dropping the last character. Sweep label lengths and button widths in
        // the shrink-but-not-clamped range and count the glyph quads drawn (two passes:
        // shadow and face) - a cut label draws a different number of glyphs.
        int swept = 0;
        for (int len = 8; len <= 40; ++len) {
            const std::string label((size_t)len, 'W');
            const int tw = HudList::width(label, ::ui::Font::Small);
            for (int w = 30; w <= 316; ++w) {
                const float k = (float)(w - 6) / (float)tw;
                if (k < 0.66f || k >= 1.0f) continue;   // shrinks, but above the 0.65 clamp
                ui.list_.clear();
                ui.buttons_.clear();
                ui.btn(0, 0, w, 19, label, GameUi::Act::Setting, 0, GameUi::Style::Toggle, ::ui::Font::Small);
                int glyphs = 0;
                for (const auto& q : ui.screen().q) if (q.mode == kHudAlpha) ++glyphs;
                require(glyphs == 2 * len, "shrunk button label drawn whole, not cut");
                ++swept;
            }
        }
        require(swept > 100, "whole-label sweep covered many widths");
    }
    ui.subSettings_ = 1;   // Audio: the volumes live here now, not in Graphics
    shot("11_audio");
    for (int arg : {140, 141, 150, 151, 160, 161}) require(has(arg), "volume control missing from Audio");
    for (int arg : {70, 71, 72, 73}) require(!has(arg), "graphics control lingering on Audio");
    ui.subSettings_ = 2;   // Graphics page 1
    shot("11b_graphics");
    for (int arg : {240, 241, 242, 243}) require(!has(arg), "unsupported layout action visible");
    for (int arg : {70, 71, 72, 73, 75, 210, 80, 90, 205, 170, 286, 273, 269}) require(has(arg), "supported graphics control missing");
    for (int arg : {140, 141}) require(!has(arg), "volume control lingering on Graphics");
    require(cfg.scheme == PadScheme::New3DS && cfg.l2r2 == 2 && cfg.layout == 3, "supported configuration retained");
    ui.subSettings_ = 3;   // Interface: the NPC-names toggle must be fully visible and tappable
    shot("12_interface");
    {
        bool found = false;
        for (const auto& b : ui.buttons())
            if (b.act == GameUi::Act::Setting && b.arg == 279) {
                found = true;
                fprintf(stderr, "NPC names button: x=%d y=%d w=%d h=%d (nav button at y=%d)\n",
                        b.x, b.y, b.w, b.h, GameUi::kTabY - 20);
                require(b.x >= 0 && b.x + b.w <= kTouchW && b.y >= 0, "NPC names button on screen");
                require(b.y + b.h <= GameUi::kTabY, "NPC names button on the page");
            }
        require(found, "NPC names toggle is on the Interface page");
        require(has(274), "companion icons option still on the Interface page");
    }
    ui.doAction(s, in, GameUi::Act::Setting, 279, out);
    require(!cfg.npcNames && out.configChanged, "NPC names toggle works");
    ui.doAction(s, in, GameUi::Act::Setting, 279, out);
    require(cfg.npcNames, "NPC names toggle back on");
    {   // Dark mode: just the gold window-frame artwork is tinted steel; quest gold stays gold.
        require(::ui::kFrameArtTint == hudRgba(255, 255, 255), "light mode frame art untinted");
        ::ui::setDarkMode(true);
        shot("12b_interface_dark");
        const uint32_t t = ::ui::kFrameArtTint;
        require(t != hudRgba(255, 255, 255) && (t >> 16 & 0xFF) > (t & 0xFF) && (t >> 16 & 0xFF) > (t >> 8 & 0xFF),
                "dark mode frame art tinted steel");
        bool goldFrame = false;
        for (const auto& q : ui.screen().q) if (q.color == hudRgba(176, 140, 64)) goldFrame = true;
        require(!goldFrame, "no gold frame colour in dark mode");
        require(::ui::kQuestGold == hudRgba(255, 209, 0), "quest markers stay gold in dark mode");
        // The gold border + drag bar in the device photo are drawn by the platform around the
        // window (c3d_gl compose), not by this UI: rasterise that chrome as compose fills it and
        // check the pixels - steel in dark mode, the original gold in light.
        for (int dark = 0; dark < 2; ++dark) {
            const compat::PanelChrome ch = compat::panelChrome(dark != 0);
            Canvas c(120, 60);
            auto fill = [&](int x, int y, int w, int h, const float* col) {
                const uint32_t px = hudRgba((int)(col[0] * 255 + 0.5f), (int)(col[1] * 255 + 0.5f), (int)(col[2] * 255 + 0.5f));
                HudList l; l.rect(x, y, w, h, px); c.draw(l);
            };
            fill(0, 0, 120, 60, ch.frame);        // border + bar outer edge
            fill(3, 2, 114, 22, ch.bar);          // drag bar face
            for (int i = 0; i < 3; ++i) fill(40, 7 + i * 5, 40, 2, ch.grip);
            fill(76, 2, 41, 22, ch.hide);         // fold square
            fill(3, 27, 114, 30, ch.bar);         // window body stand-in
            c.png(dir + (dark ? "/comp_12c_panel_chrome_dark.png" : "/comp_12c_panel_chrome_light.png"));
            bool gold = false;
            for (size_t i = 0; i + 2 < c.rgba.size(); i += 4) {
                const int r = c.rgba[i], g = c.rgba[i + 1], b = c.rgba[i + 2];
                if (r > b + 40 && r > 90) gold = true;   // gold: red far above blue
            }
            require(gold == (dark == 0), dark ? "no gold in the dark panel frame/bar" : "light panel frame/bar still gold");
        }
        ui.setTab(GameUi::Tab::Quests);   // the quest log from the device photo, both themes
        shot("12d_questlog_dark");
        ::ui::setDarkMode(false);
        shot("12e_questlog_light");
        ui.setTab(GameUi::Tab::Settings);
        require(::ui::kFrameArtTint == hudRgba(255, 255, 255), "frame art tint restored");
    }
    ui.subSettings_ = 4;
    ui.realmPage_ = 0;
    std::set<int> seen;
    for (int page = 0; page < 4; ++page) {
        const std::string name = "realm_" + std::to_string(page);
        shot(name.c_str());
        require(ui.realmPage_ == page % 3, "Realm page wraps");
        int count = 0, next = 0, reset = 0;
        const auto& buttons = ui.buttons();
        for (size_t i = 0; i < buttons.size(); ++i) {
            const auto& a = buttons[i];
            if (a.act != GameUi::Act::Realm) continue;
            require(a.x >= 0 && a.y >= 0 && a.w > 0 && a.h > 0 &&
                    a.x + a.w <= kTouchW && a.y + a.h <= kTouchH, "Realm button outside screen");
            for (size_t j = 0; j < buttons.size(); ++j) {
                if (i == j) continue;
                const auto& b = buttons[j];
                require(!(a.x < b.x+b.w && b.x < a.x+a.w &&
                          a.y < b.y+b.h && b.y < a.y+a.h), "Realm button overlaps another hitbox");
            }
            // the footer/help zone stays clear: options end above it, Stock/More below it
            if (a.arg >= 0) require(a.y + a.h <= GameUi::kTabY - 36, "Realm option intrudes on the footer");
            else require(a.y == GameUi::kTabY - 24, "Realm Stock/More under the footer");
            if (a.arg == -2) ++next;
            else if (a.arg == -1) ++reset;
            else {
                require(a.arg >= (page%3)*10 && a.arg < (page%3)*10+10, "Wrong Realm option on page");
                if (page < 3) require(seen.insert(a.arg).second, "Duplicate Realm option");
                ++count;
            }
        }
        require(count == (page%3 == 2 ? 3 : 10) && next == 1 && reset == 1, "Realm page contents");
        ui.doAction(s, in, GameUi::Act::Realm, -2, out);
    }
    require(seen.size() == 23, "All Realm options reachable");
    {   // Settings tidy: every option reachable exactly once across the pages, no button
        // overlaps another or leaves the screen, paging/back work, values change and save.
        const std::map<int, std::vector<int>> expect = {
            {0, {10, 11, 12, 20, 21, 30, 31, 284, 40, 50, 51, 190, 191, 255, 256, 277, 282}},
            {1, {140, 141, 150, 151, 160, 161}},
            {2, {70, 71, 72, 73, 75, 210, 211, 212, 80, 81, 82, 83, 90, 205, 170, 171, 172,
                 286, 287, 288, 289, 273, 269}},
            {5, {268, 262, 263, 265, 266, 267, 260, 261, 204, 202, 278}},
            {3, {100, 292, 293, 290, 291, 250, 251, 252, 253, 120, 121, 130, 270, 271,
                 62, 254, 285, 182, 275, 276, 279, 274}},
            {6, {}},
        };
        std::map<int, int> seenArgs;
        for (const auto& [page, args] : expect) {
            ui.subSettings_ = page;
            char nm[32];
            snprintf(nm, sizeof nm, "30_settings_p%d", page);
            shot(nm);
            std::set<int> here;
            for (const auto& b : ui.buttons()) {
                require(b.x >= 0 && b.y >= 0 && b.w > 0 && b.h > 0 &&
                        b.x + b.w <= kTouchW && b.y + b.h <= kTouchH, "settings button outside screen");
                if (b.act == GameUi::Act::Setting) {
                    here.insert(b.arg);
                    require(++seenArgs[b.arg] == 1, "setting reachable more than once");
                }
            }
            require(here == std::set<int>(args.begin(), args.end()), "settings page inventory mismatch");
            const auto& bs = ui.buttons();
            for (size_t i = 0; i < bs.size(); ++i)
                for (size_t j = i + 1; j < bs.size(); ++j) {
                    const auto& a = bs[i];
                    const auto& b = bs[j];
                    require(!(a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h),
                            "settings buttons overlap");
                }
        }
        // paging and back: Controls -> overview -> back, Graphics -> More -> back
        GameUi::Output nav;
        ui.subSettings_ = 0; shot("31_settings_controls");
        ui.doAction(s, in, GameUi::Act::SubView, 6, nav);
        require(ui.subSettings_ == 6, "overview opens");
        shot("32_settings_overview");
        ui.doAction(s, in, GameUi::Act::SubView, 0, nav);
        require(ui.subSettings_ == 0, "overview back to Controls");
        ui.doAction(s, in, GameUi::Act::SubView, 2, nav);
        ui.doAction(s, in, GameUi::Act::SubView, 5, nav);
        require(ui.subSettings_ == 5, "Graphics More opens page 2");
        shot("33_settings_graphics2");
        ui.doAction(s, in, GameUi::Act::SubView, 2, nav);
        require(ui.subSettings_ == 2, "Graphics back to page 1");
        // Circle goes back one level from the overview / Graphics page 2, not out of Settings
        s.objects.find(selfGuid)->fields[UF::UNIT_HEALTH] = 100;   // alive, or update() jumps tabs
        for (int page : {6, 5}) {
            ui.subSettings_ = page;
            char nm[32];
            snprintf(nm, sizeof nm, "33b_settings_circle_back_p%d", page);
            shot(nm);
            bool back = false;
            for (const auto& b : ui.buttons()) if (b.back) back = true;
            require(back, "settings sub-page has a Circle-back button");
            PadOut cancel;
            cancel.cancel = true;
            in.pad = &cancel;
            ui.update(s, in, true);
            in.pad = nullptr;
            require(ui.subSettings_ == (page == 6 ? 0 : 2), "Circle backs out of the settings sub-page");
            require(ui.tab() == GameUi::Tab::Settings, "Circle back stays in Settings");
        }
        // a stepper never moves a hand-edited value the wrong way (pad.txt allows past the ends)
        {
            GameUi::Output st;
            cfg.camSpeed = 6.0f;
            ui.doAction(s, in, GameUi::Act::Setting, 51, st);
            require(cfg.camSpeed == 6.0f, "camera + at a hand-edited 6.0 stays");
            ui.doAction(s, in, GameUi::Act::Setting, 50, st);
            require(cfg.camSpeed < 6.0f && cfg.camSpeed > 4.5f, "camera - steps down from 6.0");
            cfg.camSpeed = 0.3f;
            ui.doAction(s, in, GameUi::Act::Setting, 50, st);
            require(cfg.camSpeed == 0.3f, "camera - at a hand-edited 0.3 stays");
            cfg.uiScale = 1.21f;
            ui.doAction(s, in, GameUi::Act::Setting, 251, st);
            require(cfg.uiScale == 1.21f, "HUD + past the end stays");
            cfg.touchScale = 0.79f;
            ui.doAction(s, in, GameUi::Act::Setting, 252, st);
            require(cfg.touchScale == 0.79f, "buttons - past the end stays");
            // stepping back in from just past an end lands on the end, not past it
            cfg.uiScale = 0.59f;
            ui.doAction(s, in, GameUi::Act::Setting, 251, st);
            require(fabsf(cfg.uiScale - 0.6f) < 0.001f, "HUD + from 0.59 lands on 0.6");
            cfg.uiScale = 1.21f;
            ui.doAction(s, in, GameUi::Act::Setting, 250, st);
            require(fabsf(cfg.uiScale - 1.2f) < 0.001f, "HUD - from 1.21 lands on 1.2");
            cfg.touchScale = 0.79f;
            ui.doAction(s, in, GameUi::Act::Setting, 253, st);
            require(fabsf(cfg.touchScale - 0.8f) < 0.001f, "buttons + from 0.79 lands on 0.8");
            cfg.touchScale = 1.31f;
            ui.doAction(s, in, GameUi::Act::Setting, 252, st);
            require(fabsf(cfg.touchScale - 1.3f) < 0.001f, "buttons - from 1.31 lands on 1.3");
            cfg.dayOwn = 5.0f;   // between choices: the next shorter day, not a jump to 24
            ui.doAction(s, in, GameUi::Act::Setting, 268, st);
            require(cfg.dayOwn == 4.0f, "day length steps to the next shorter choice");
            cfg = PadConfig();
        }
        ui.subSettings_ = 99;   // a stale page id falls back to Controls, never a blank page
        shot("34_settings_stale_page");
        require(ui.subSettings_ == 0, "stale settings page resets to Controls");
        ui.subSettings_ = -3;   // below range too (it drew the old FSR page, with its own options)
        shot("34_settings_stale_page_low");
        require(ui.subSettings_ == 0, "negative settings page resets to Controls");
        ui.subSettings_ = 4; ui.realmPage_ = -1;   // and a stale Realm page, whose taps meant other things
        shot("34_settings_realm_stale_page");
        require(ui.realmPage_ == 0, "negative Realm page resets to the first");
        ui.subSettings_ = 1;   // Audio: the volume + sits at the row's right edge, so the off
        shot("34_settings_audio_plus");   // word ("desligado" / "apagado") clears it instead of hiding under it
        for (const auto& b : ui.buttons())
            if (b.act == GameUi::Act::Setting && (b.arg == 141 || b.arg == 151 || b.arg == 161))
                require(b.x + b.w == 316, "volume + at the row's right edge");
        ui.subSettings_ = 0;
        // pad navigation order: Triangle lands on the sub-tab already open (not
        // Controls on every page), and Down from there enters the first row on every
        // page (it used to skip every row for the pinned bottom button, or the tab
        // bar on Audio / Interface); Left at a row's left edge stays instead of
        // teleporting diagonally to a tab
        for (int page : {0, 1, 2, 5, 3, 4}) {
            ui.subSettings_ = page;
            if (page == 4) ui.realmPage_ = 0;
            char nm[40];
            snprintf(nm, sizeof nm, "34f_settings_focus_order_p%d", page);
            shot(nm);
            ui.setFocus(true);
            const auto* start = ui.hit(ui.focusX(), ui.focusY());
            require(start && start->act == GameUi::Act::SubView &&
                    start->arg == (page == 5 ? 2 : page),
                    "Triangle lands on the current settings sub-tab");
            require(ui.focusX() == start->cx(), "focus centred on the sub-tab as drawn");
            ui.focusMove(0, 1);
            const auto* down = ui.hit(ui.focusX(), ui.focusY());
            require(down && down->y > start->y && down->y < GameUi::kTabY - 40,
                    "Down from the current sub-tab enters the first row, not the bottom button or tab bar");
            ui.setFocus(false);
        }
        ui.subSettings_ = 0;
        shot("34g_settings_focus_left_edge");
        ui.setFocus(true);
        for (const auto& b : ui.buttons())
            if (b.act == GameUi::Act::Setting && b.arg == 190) { ui.focusX_ = b.cx(); ui.focusY_ = b.cy(); }
        const int edgeX = ui.focusX(), edgeY = ui.focusY();
        ui.focusMove(-1, 0);
        require(ui.focusX() == edgeX && ui.focusY() == edgeY, "Left at a settings row's edge stays put");
        // Left from the leftmost button of either top row stays put on every page: the
        // rows sit far right of their labels, and Left used to teleport diagonally
        // up to a sub-tab from there
        for (int page : {0, 1, 2, 5, 3, 4}) {
            ui.subSettings_ = page;
            if (page == 4) ui.realmPage_ = 0;
            char nm[40];
            snprintf(nm, sizeof nm, "34g_settings_focus_left_top_p%d", page);
            shot(nm);
            std::set<int> rowYs;
            for (const auto& b : ui.buttons())
                if ((b.act == GameUi::Act::Setting || (b.act == GameUi::Act::Realm && b.arg >= 0)) && b.y > GameUi::kTop + 20)
                    rowYs.insert(b.y);
            int checked = 0;
            for (int ry : rowYs) {
                if (checked == 2) break;
                ++checked;
                const GameUi::Button* left = nullptr;
                for (const auto& b : ui.buttons())
                    if ((b.act == GameUi::Act::Setting || (b.act == GameUi::Act::Realm && b.arg >= 0)) && b.y == ry &&
                        (!left || b.x < left->x))
                        left = &b;
                require(left != nullptr, "top settings row has a leftmost button");
                ui.setFocus(true);
                ui.focusX_ = left->cx(); ui.focusY_ = left->cy();
                ui.focusMove(-1, 0);
                if (ui.focusX() != left->cx() || ui.focusY() != left->cy()) {
                    const auto* landed = ui.hit(ui.focusX(), ui.focusY());
                    fprintf(stderr, "Left top p%d row y=%d arg=%d at %d,%d -> %d,%d landed act=%d arg=%d x=%d y=%d w=%d h=%d\n",
                            page, ry, left->arg, left->cx(), left->cy(), ui.focusX(), ui.focusY(),
                            landed ? (int)landed->act : -1, landed ? landed->arg : -1,
                            landed ? landed->x : -1, landed ? landed->y : -1,
                            landed ? landed->w : -1, landed ? landed->h : -1);
                }
                require(ui.focusX() == left->cx() && ui.focusY() == left->cy(),
                        "Left from a top row's left edge stays put, no diagonal teleport");
                ui.setFocus(false);
            }
            require(checked == 2, "two top rows checked for Left");
        }
        ui.subSettings_ = 0;
        shot("34g_settings_focus_left_edge_back");
        ui.setFocus(true);
        for (const auto& b : ui.buttons())
            if (b.act == GameUi::Act::Setting && b.arg == 190) { ui.focusX_ = b.cx(); ui.focusY_ = b.cy(); }
        // opening a sub-page while pad-navigating lands on its sub-tab, so a second
        // Cross cannot press the "< ..." back button now under the old focus spot
        GameUi::Output fo;
        ui.doAction(s, in, GameUi::Act::SubView, 6, fo);
        shot("34h_settings_overview_focus");
        const auto* landed = ui.hit(ui.focusX(), ui.focusY());
        require(ui.subSettings_ == 6 && landed && landed->act == GameUi::Act::SubView && landed->arg == 0,
                "overview opens with focus on the Controls sub-tab, not the back button");
        require(ui.focusX() == landed->cx(), "overview focus centred on the sub-tab as drawn");
        ui.doAction(s, in, GameUi::Act::SubView, 2, fo);
        ui.doAction(s, in, GameUi::Act::SubView, 5, fo);
        shot("34i_settings_graphics2_focus");
        landed = ui.hit(ui.focusX(), ui.focusY());
        require(ui.subSettings_ == 5 && landed && landed->act == GameUi::Act::SubView && landed->arg == 2,
                "Graphics page 2 opens with focus on the Graphics sub-tab, not the back button");
        ui.setFocus(false);
        ui.subSettings_ = 0;
        // Down from the wide pinned button lands by centre, not on the leftmost tab;
        // Up from a sub-tab stays (the header pin/enlarge are not D-pad targets);
        // Up from a first-row button lands on the sub-tab above it, not the first one
        {
            shot("34j_settings_focus_centre");
            ui.setFocus(true);
            const GameUi::Button* pinned = nullptr;
            for (const auto& b : ui.buttons()) if (b.act == GameUi::Act::SubView && b.arg == 6) pinned = &b;
            require(pinned != nullptr, "overview button pinned below Controls");
            ui.focusX_ = pinned->cx(); ui.focusY_ = pinned->cy();
            ui.focusMove(0, 1);
            const auto* tab = ui.hit(ui.focusX(), ui.focusY());
            require(tab && tab->act == GameUi::Act::Tab && tab->cx() > 100,
                    "Down from the pinned button lands on a centre tab, not Fight");
            ui.focusMove(0, -1);
            ui.focusMove(0, -1);
            const int upY = ui.focusY();
            ui.focusMove(0, -1);
            require(ui.focusY() >= upY - 20, "Up never lands on the header pin/enlarge");
            ui.setFocus(false);
        }
        // Auto tabs off: death does not switch tabs either; quest-dir and grass-distance
        // never toggle invisibly
        {
            GameUi::Output ao;
            cfg.autoTabs = false; cfg.compass = false; cfg.compassQuest = true;
            cfg.grass = 0; cfg.grassDist = 1;
            ui.setTab(GameUi::Tab::Settings);
            s.objects.find(selfGuid)->fields[UF::UNIT_HEALTH] = 0;
            ui.update(s, in, true);
            require(ui.tab() == GameUi::Tab::Settings, "Auto tabs off: death stays on the tab");
            s.objects.find(selfGuid)->fields[UF::UNIT_HEALTH] = 100;
            ui.update(s, in, true);
            ui.doAction(s, in, GameUi::Act::Setting, 276, ao);
            require(cfg.compass && cfg.compassQuest, "quest dir with no compass: compass comes on, marker shown");
            ui.doAction(s, in, GameUi::Act::Setting, 269, ao);
            require(cfg.grass == 1 && cfg.grassDist == 2, "grass distance with density none: grass comes on low");
            cfg.autoTabs = true; cfg.grass = 2;
        }
        // the Realm stock reset asks first: it sits beside the paging button, and one
        // stray tap used to wipe every custom rule at once
        {
            GameUi::Output ro;
            w3n::offline::realmOptionCycle(1, +1);
            require(!w3n::offline::realmOptionIsDefault(1), "a realm rule changed");
            ui.subSettings_ = 4;
            ui.doAction(s, in, GameUi::Act::Realm, -1, ro);
            require(!w3n::offline::realmOptionIsDefault(1), "stock reset waits for confirmation");
            shot("34j_settings_realm_stock_confirm");
            ui.doAction(s, in, GameUi::Act::ConfirmNo, 0, ro);
            require(!w3n::offline::realmOptionIsDefault(1), "declining keeps the custom rules");
            ui.doAction(s, in, GameUi::Act::Realm, -1, ro);
            ui.doAction(s, in, GameUi::Act::ConfirmYes, 0, ro);
            require(w3n::offline::realmOptionIsDefault(1), "confirming restores stock rules");
            ui.subSettings_ = 0;
            ui.realmPage_ = 0;
        }
        // direct picks set the value (pressing the lit choice again must not flip it)
        GameUi::Output so;
        ui.doAction(s, in, GameUi::Act::Setting, 292, so);
        require(cfg.darkMode, "dark mode on");
        ui.doAction(s, in, GameUi::Act::Setting, 292, so);
        require(cfg.darkMode, "dark mode on again stays on");
        ui.doAction(s, in, GameUi::Act::Setting, 293, so);
        require(!cfg.darkMode, "dark mode off");
        ui.doAction(s, in, GameUi::Act::Setting, 288, so);
        require(cfg.shadows == 2, "shadows picked directly");
        ui.doAction(s, in, GameUi::Act::Setting, 288, so);
        require(cfg.shadows == 2, "shadows re-pick stays");
        ui.doAction(s, in, GameUi::Act::Setting, 291, so);
        require(cfg.bigText, "large text");
        ui.doAction(s, in, GameUi::Act::Setting, 290, so);
        require(!cfg.bigText, "normal text");
        const int mv = cfg.musicVol;
        ui.doAction(s, in, GameUi::Act::Setting, 141, so);
        require(cfg.musicVol == std::min(10, mv + 1), "music volume up");
        ui.doAction(s, in, GameUi::Act::Setting, 140, so);
        require(cfg.musicVol == mv, "music volume back down");
        // changed values save and reload under the same keys as before the tidy
        cfg.darkMode = true; cfg.shadows = 3; cfg.musicVol = 7; cfg.compass = true;
        const std::string saved = cfg.text();
        PadConfig reloaded;
        { FILE* f = fopen("/tmp/settings_tidy_pad.txt", "wb"); require(f != nullptr, "temp save"); fwrite(saved.data(), 1, saved.size(), f); fclose(f); }
        require(reloaded.load("/tmp/settings_tidy_pad.txt"), "settings reload");
        require(reloaded.darkMode && reloaded.shadows == 3 && reloaded.musicVol == 7 && reloaded.compass,
                "settings values survive save/reload");
        cfg.darkMode = false;
        {   // every settings button does something (the language button aside: it writes
            // the chosen-language file), and a fully flipped config round-trips byte for byte
            const PadConfig keep = cfg;
            for (const auto& [page, args] : expect)
                for (int arg : args) {
                    if (arg == 100) continue;
                    GameUi::Output po;
                    ui.doAction(s, in, GameUi::Act::Setting, arg, po);
                    require(po.configChanged, "every settings button reports a change");
                }
            cfg = keep;
            ::ui::setDarkMode(false);
            cfg.faceMovement = false; cfg.cameraFollow = true; cfg.toggleModifiers = true;
            cfg.invertY = true; cfg.camSpeed = 3.0f; cfg.groundCast = 1;
            cfg.tapPortrait = false; cfg.tapClear = true; cfg.companionKeys = true; cfg.l3r3Keys = true;
            cfg.musicVol = 0; cfg.sfxVol = 10; cfg.ambVol = 3;
            cfg.drawDist = 3; cfg.horizon = 2; cfg.crowd = 3; cfg.doodads = false; cfg.fadeIn = false;
            cfg.effects = 0; cfg.shadows = 0; cfg.grass = 1; cfg.grassDist = 0; cfg.autoDetail = false;
            cfg.dayOwn = 0.5f; cfg.dayLight = false; cfg.zoneFog = false; cfg.weather = false;
            cfg.glare = false; cfg.godRays = false; cfg.pvs = false; cfg.hlod = 0; cfg.pace = 1;
            cfg.perfLog = false; cfg.fourthCore = true;
            cfg.darkMode = true; cfg.bigText = true; cfg.uiScale = 0.6f; cfg.touchScale = 1.3f;
            cfg.dimHud = false; cfg.chatBubbles = false; cfg.autoTabs = false; cfg.barOpacity = 100;
            cfg.questTracker = false; cfg.minimap = false; cfg.screenChat = true; cfg.showStats = true;
            cfg.compass = true; cfg.compassQuest = false; cfg.npcNames = false; cfg.companionClassIcons = true;
            const std::string flipped = cfg.text();
            PadConfig round;
            { FILE* f = fopen("/tmp/settings_tidy_pad.txt", "wb"); require(f != nullptr, "temp save"); fwrite(flipped.data(), 1, flipped.size(), f); fclose(f); }
            require(round.load("/tmp/settings_tidy_pad.txt"), "flipped settings reload");
            require(round.text() == flipped, "every flipped setting survives save/reload");
            cfg = keep;
        }
        // One mesh off/on keeps a hand-edited distance, across save/reload too
        cfg.hlod = 300;
        ui.doAction(s, in, GameUi::Act::Setting, 261, so);
        require(cfg.hlod == 0 && cfg.hlodOn == 300, "One mesh off remembers its distance");
        { const std::string t = cfg.text(); FILE* f = fopen("/tmp/settings_tidy_pad.txt", "wb");
          require(f != nullptr, "temp save"); fwrite(t.data(), 1, t.size(), f); fclose(f); }
        PadConfig hlodReloaded;
        require(hlodReloaded.load("/tmp/settings_tidy_pad.txt") && hlodReloaded.hlod == 0 && hlodReloaded.hlodOn == 300,
                "the remembered One mesh distance survives save/reload");
        ui.doAction(s, in, GameUi::Act::Setting, 261, so);
        require(cfg.hlod == 300, "One mesh back on at the hand-edited distance");
        cfg.hlod = 160; cfg.hlodOn = 160;
        // every language: every page render, Realm's three included, with the toggles
        // flipped from their defaults too (the "No weather" / "No names" wordings only
        // appear then); buttons never overlap. en/ru are built in, the rest load their table
        cfg.weather = cfg.glare = cfg.godRays = cfg.compassQuest = cfg.npcNames = false;
        cfg.companionKeys = cfg.l3r3Keys = cfg.tapClear = true;
        cfg.tapPortrait = cfg.doodads = cfg.fadeIn = false;
        cfg.grass = 0;   // "Density: none" in every language, never "Density No"
        auto noOverlap = [&] {
            const auto& bs = ui.buttons();
            for (size_t i = 0; i < bs.size(); ++i)
                for (size_t j = i + 1; j < bs.size(); ++j) {
                    const auto& a = bs[i];
                    const auto& b = bs[j];
                    require(!(a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h),
                            "translated settings buttons overlap");
                }
        };
        auto setLang = [&](int lang, const char* file) {
            cfg.lang = lang;   // draw() re-applies cfg.lang every frame
            ::ui::setLanguage(lang);
            if (*file) ::ui::loadLanguageTable(file);   // after setLanguage: it clears the table first
        };
        const auto kLangs = {std::tuple{0, "", "en"}, std::tuple{1, "", "ru"},
                             std::tuple{2, "data/lang_esES.txt", "es"}, std::tuple{3, "data/lang_deDE.txt", "de"},
                             std::tuple{4, "data/lang_frFR.txt", "fr"}, std::tuple{5, "data/lang_ptBR.txt", "pt"}};
        for (const auto& [lang, file, tag] : kLangs) {
            cfg.lang = lang;   // draw() re-applies cfg.lang every frame
            ::ui::setLanguage(lang);
            ::ui::loadLanguageTable(file);   // after setLanguage: it clears the table first
            for (int page : {0, 1, 2, 5, 3, 6, 4, 14, 24}) {   // 4/14/24: Realm pages 1-3
                ui.subSettings_ = page % 10;
                if (page >= 4 && page % 10 == 4) ui.realmPage_ = page / 10;
                ui.realmSel_ = page == 24 ? 22 : -1;   // Party Management: the longest help, in every language
                char nm[32];
                snprintf(nm, sizeof nm, "35_settings_%s_p%d", tag, page);
                shot(nm);
                noOverlap();
                if (page == 2) {   // Crowds: the real "All creatures" label of this language, drawn whole
                    const char* label = ::ui::tr("All creatures", "Все существа");
                    const int tw = HudList::width(label, ::ui::Font::Small);
                    bool found = false;
                    for (const auto& b : ui.buttons())
                        if (b.act == GameUi::Act::Setting && b.arg == 83) {
                            found = true;
                            // btn() draws a label whole at full size, or shrunk while the shrink
                            // stays at/above its 0.65 floor (the sweep above counts those glyphs);
                            // below the floor it would cut. The shared row must keep it whole.
                            require(100 * (b.w - 6) >= 65 * tw, "All creatures drawn whole in this language");
                            require(b.x + b.w == 316, "crowds row still spans its column");
                        }
                    require(found, "All creatures button on the Graphics page");
                }
            }
        }
        // the other half of every two-state label (off/no- variants, volume at zero,
        // grass/shadows at their ends, every Realm rule stepped once) in every language
        {
            const PadConfig keep = cfg;
            cfg.runThreshold = 0.7f; cfg.faceMovement = false; cfg.toggleModifiers = true;
            cfg.cameraFollow = true; cfg.invertY = true; cfg.camSpeed = 4.5f; cfg.groundCast = 1;
            cfg.tapPortrait = false; cfg.tapClear = true;
            cfg.companionKeys = cfg.l3r3Keys = false;   // rear keys off: the long off labels render too
            cfg.musicVol = cfg.sfxVol = cfg.ambVol = 0;
            cfg.drawDist = 3; cfg.horizon = 2; cfg.crowd = 3; cfg.doodads = false; cfg.effects = 0;
            cfg.fadeIn = false; cfg.shadows = 0; cfg.grass = 0; cfg.grassDist = 3; cfg.autoDetail = false;
            cfg.dayLight = cfg.zoneFog = cfg.weather = cfg.glare = cfg.godRays = false;
            cfg.pvs = false; cfg.hlod = 0; cfg.pace = 0; cfg.perfLog = false; cfg.fourthCore = true;
            cfg.dayOwn = 24.0f;
            cfg.dimHud = cfg.chatBubbles = false; cfg.autoTabs = false; cfg.barOpacity = 100;
            cfg.questTracker = false; cfg.minimap = false; cfg.screenChat = true; cfg.showStats = true;
            cfg.compass = true; cfg.compassQuest = false; cfg.npcNames = false; cfg.companionClassIcons = true;
            for (int i = 0; i < w3n::offline::realmOptionCount(); ++i) w3n::offline::realmOptionCycle(i, +1);
            for (const auto& [lang, file, tag] : kLangs) {
                setLang(lang, file);
                for (int page : {0, 1, 2, 5, 3, 6}) {
                    ui.subSettings_ = page;
                    char nm[40];
                    snprintf(nm, sizeof nm, "36_settings_%s_alt_p%d", tag, page);
                    shot(nm);
                    noOverlap();
                }
                ui.subSettings_ = 4;
                for (int rp = 0; rp < 3; ++rp) {
                    ui.realmPage_ = rp;
                    char nm[40];
                    snprintf(nm, sizeof nm, "36_settings_%s_alt_realm%d", tag, rp);
                    shot(nm);
                    noOverlap();
                }
                ui.realmPage_ = 2;
                ui.realmSel_ = w3n::offline::realmOptionCount() - 1;
                char nm[48];
                snprintf(nm, sizeof nm, "36_settings_%s_alt_realm_help", tag);
                shot(nm);
                noOverlap();
                ui.realmSel_ = -1;
            }
            // grass distance lit at every distance with grass on, unlit (moot) with it off
            setLang(0, "");
            ui.subSettings_ = 2;
            for (int on = 0; on <= 1; ++on)
                for (int d = 0; d < 4; ++d) {
                    cfg.grass = on ? 2 : 0;
                    cfg.grassDist = d;
                    char nm[40];
                    snprintf(nm, sizeof nm, "36b_grass_%s_dist%d", on ? "on" : "off", d);
                    shot(nm);
                    noOverlap();
                }
            cfg.grass = 0;
            // the flipped Realm rules save and reload under the same keys
            require(w3n::offline::realmSave("/tmp/settings_tidy_realm.conf"), "realm save");
            w3n::offline::realmResetDefaults();
            for (int i = 0; i < w3n::offline::realmOptionCount(); ++i)
                require(w3n::offline::realmOptionIsDefault(i), "realm reset");
            require(w3n::offline::realmLoad("/tmp/settings_tidy_realm.conf"), "realm reload");
            for (int i = 0; i < w3n::offline::realmOptionCount(); ++i)
                require(!w3n::offline::realmOptionIsDefault(i), "flipped realm rule survives save/reload");
            w3n::offline::realmResetDefaults();
            cfg = keep;
        }
        // edge: dark mode with large text and both scales at their maxima
        {
            cfg.darkMode = true; cfg.bigText = true; cfg.uiScale = 1.2f; cfg.touchScale = 1.3f;
            ::ui::setDarkMode(true);
            for (const auto& [lang, file, tag] : kLangs) {
                setLang(lang, file);
                for (int page : {0, 2, 5, 3, 6}) {
                    ui.subSettings_ = page;
                    char nm[40];
                    snprintf(nm, sizeof nm, "37_settings_%s_dark_big_p%d", tag, page);
                    shot(nm);
                    noOverlap();
                }
                ui.subSettings_ = 4;
                ui.realmPage_ = 0;
                char nm[48];
                snprintf(nm, sizeof nm, "37_settings_%s_dark_big_realm0", tag);
                shot(nm);
                noOverlap();
            }
            ::ui::setDarkMode(false);
            cfg.darkMode = false; cfg.bigText = false; cfg.uiScale = 1.0f; cfg.touchScale = 1.0f;
        }
        // everything at once: dark, large text, both scales at max, every toggle flipped,
        // volumes at 10, the folded bar at its faintest, camera speed at its slowest
        {
            const PadConfig keep = cfg;
            cfg.darkMode = true; cfg.bigText = true; cfg.uiScale = 1.2f; cfg.touchScale = 1.3f;
            cfg.enlargedWindows = true; cfg.barOpacity = 25; cfg.camSpeed = 0.6f;
            cfg.musicVol = cfg.sfxVol = cfg.ambVol = 10;
            cfg.faceMovement = false; cfg.toggleModifiers = true; cfg.cameraFollow = true;
            cfg.invertY = true; cfg.groundCast = 1; cfg.tapPortrait = false; cfg.tapClear = true;
            cfg.companionKeys = cfg.l3r3Keys = true;
            cfg.drawDist = 0; cfg.horizon = 1; cfg.crowd = 0; cfg.doodads = false; cfg.fadeIn = false;
            cfg.effects = 1; cfg.shadows = 1; cfg.grass = 3; cfg.grassDist = 1; cfg.autoDetail = false;
            cfg.dayOwn = 0.5f; cfg.dayLight = false; cfg.zoneFog = false; cfg.weather = false;
            cfg.glare = false; cfg.godRays = false; cfg.pvs = false; cfg.hlod = 0; cfg.pace = 1;
            cfg.perfLog = true; cfg.fourthCore = true;
            cfg.dimHud = false; cfg.chatBubbles = false; cfg.autoTabs = false;
            cfg.questTracker = false; cfg.minimap = false; cfg.screenChat = true; cfg.showStats = true;
            cfg.compass = true; cfg.compassQuest = false; cfg.npcNames = false; cfg.companionClassIcons = true;
            ::ui::setDarkMode(true);
            for (const auto& [lang, file, tag] : kLangs) {
                setLang(lang, file);
                for (int page : {0, 1, 2, 5, 3, 6}) {
                    ui.subSettings_ = page;
                    char nm[40];
                    snprintf(nm, sizeof nm, "38_settings_%s_max_p%d", tag, page);
                    shot(nm);
                    noOverlap();
                }
                ui.subSettings_ = 4;
                for (int rp = 0; rp < 3; ++rp) {
                    ui.realmPage_ = rp;
                    char nm[40];
                    snprintf(nm, sizeof nm, "38_settings_%s_max_realm%d", tag, rp);
                    shot(nm);
                    noOverlap();
                }
            }
            ::ui::setDarkMode(false);
            cfg = keep;
        }
        cfg.lang = 0;
        ui.realmSel_ = -1;
        ::ui::setLanguage(0);
        cfg.weather = cfg.glare = cfg.godRays = cfg.compassQuest = cfg.npcNames = true;
        cfg.companionKeys = cfg.l3r3Keys = cfg.tapClear = false;
        cfg.tapPortrait = cfg.doodads = cfg.fadeIn = true;
        cfg.grass = 2;
        ui.subSettings_ = 0;
        ui.realmPage_ = 0;
    }
#else
    // Non-Vita (3DS) settings geometry: every page fits above the tab bar. At 21px rows
    // Interface's ninth row (Horizon) and Graphics' ambience volume ran under it, and
    // the Old scheme hid the still-live run / face / hold-toggle rows. CI builds this
    // file for Vita; build it without W3D_COMPAT to run these checks.
    ui.setTab(GameUi::Tab::Settings);
    auto has = [&](int arg) {
        for (const auto& b : ui.buttons()) if (b.act == GameUi::Act::Setting && b.arg == arg) return true;
        return false;
    };
    auto require = [](bool ok, const char* what) {
        if (!ok) { fprintf(stderr, "Settings regression: %s\n", what); std::exit(1); }
    };
    auto fitsPage = [&](const char* what) {
        const auto& bs = ui.buttons();
        for (size_t i = 0; i < bs.size(); ++i) {
            const auto& a = bs[i];
            if (!(a.x >= 0 && a.y >= 0 && a.w > 0 && a.h > 0 && a.x + a.w <= kTouchW &&
                  (a.act == GameUi::Act::Tab || a.y + a.h <= GameUi::kTabY)))   // nothing under the tab bar
                fprintf(stderr, "off page: act=%d arg=%d x=%d y=%d w=%d h=%d\n", (int)a.act, a.arg, a.x, a.y, a.w, a.h);
            require(a.x >= 0 && a.y >= 0 && a.w > 0 && a.h > 0 && a.x + a.w <= kTouchW, what);
            if (a.act != GameUi::Act::Tab) require(a.y + a.h <= GameUi::kTabY, what);
            for (size_t j = i + 1; j < bs.size(); ++j) {
                const auto& b = bs[j];
                if (a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h)
                    fprintf(stderr, "overlap: act=%d arg=%d %d,%d %dx%d with act=%d arg=%d %d,%d %dx%d\n",
                            (int)a.act, a.arg, a.x, a.y, a.w, a.h, (int)b.act, b.arg, b.x, b.y, b.w, b.h);
                require(!(a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h), what);
            }
        }
    };
    for (int scheme = 0; scheme < 2; ++scheme) {
        cfg.scheme = scheme ? PadScheme::Old3DS : PadScheme::New3DS;
        ui.subSettings_ = 0;
        shot(scheme ? "10_controls_old_scheme" : "10_controls_new_scheme");
        fitsPage("non-Vita Controls page fits above the tab bar without overlaps");
        for (int arg : {0, 1, 10, 11, 12, 20, 21, 30, 31, 40, 50, 51, 190, 191})
            require(has(arg), "non-Vita Controls option reachable under both schemes");
    }
    cfg.scheme = PadScheme::New3DS;
    ui.subSettings_ = 1;   // Graphics (volumes included on this build)
    shot("11_graphics");
    fitsPage("non-Vita Graphics page fits above the tab bar without overlaps");
    for (int arg : {70, 80, 90, 170, 95, 140, 150, 160, 161})
        require(has(arg), "non-Vita Graphics option reachable, ambience included");
    ui.subSettings_ = 2;   // Interface, Horizon last
    shot("12_interface");
    fitsPage("non-Vita Interface page fits above the tab bar without overlaps");
    for (int arg : {100, 292, 290, 120, 130, 62, 182, 202, 210, 211, 212})
        require(has(arg), "non-Vita Interface option reachable, Horizon included");
    ui.subSettings_ = 3;   // FSR notes
    shot("13_fsr");
    fitsPage("non-Vita FSR page fits above the tab bar without overlaps");
    ui.subSettings_ = 4;   // Realm
    ui.realmPage_ = 0;
    shot("14_realm");
    fitsPage("non-Vita Realm page fits above the tab bar without overlaps");
    ui.subSettings_ = 0;
#endif
    {   // WoWVita: L2 / R2 (rear touchpad) companion keys - assigned on the Orders page while held, then used
        CompanionKeys keys;
        PadOut held;
        held.compSet = 1;
        in.pad = &held;
        in.compKeys = &keys;
        cfg.companionKeys = true;   // both rear sections on (Settings > Controls > Back touch)
        cfg.l3r3Keys = true;
        ui.setTab(GameUi::Tab::Social);
        ui.subSocial_ = 6;
        shot("20_orders_l2_held");
        GameUi::Output o;
        ui.compFilter_ = 2;   // "Who": healers
        ui.doAction(s, in, GameUi::Act::Companion, 4, o);   // Come, while L2 is held: the assignment window, not sent
        require(ui.binding() && ui.companionSent_.empty(), "an order tapped under L2 waits for its button");
        require(ui.bindTier() == 2, "the window opens on the held section's tier (L2/R2 purple)");
        shot("21_orders_l2_picked");
        ui.useCompanionKey(s, in, 0 * 8 + 1, o);           // L2 + D-pad right
        require(!ui.binding() && o.compKeysChanged, "the button took it");
        require(keys.at(1).cmd == 4 && keys.at(1).filter == 2, "L2+Right = Come (healers)");
        GameUi::Output o2;
        ui.useCompanionKey(s, in, 1, o2);                  // pressed again: says the order
        require(ui.companionSent_ == ".z come healer" && !o2.compKeysChanged, "a bound key sends its order");
        CompanionKey focus;
        focus.cmd = 18;
        keys.bind(2, focus);
        in.offline = false;
        ui.useCompanionKey(s, in, 2, o2);
        require(ui.companionSent_ == ".z focus", "an online rear-touch key uses Microbot focus syntax");
        in.offline = true;
        ui.useCompanionKey(s, in, 2, o2);
        require(ui.companionSent_ == ".z focusmark", "the same rear-touch key retains offline focus syntax");
        ui.doAction(s, in, GameUi::Act::CompKeyClear, 0, o2);
        require(ui.binding() && ui.bindTier() == 2, "clear armed on the held tier");
        ui.useCompanionKey(s, in, 1, o2);
        require(keys.at(1).empty() && o2.compKeysChanged, "the key was cleared");
        // WoWVita: the assignment window's tier tabs - switch tiers in the window, bind/clear there
        {
            GameUi::Output ot;
            ui.doAction(s, in, GameUi::Act::Companion, 4, ot);   // Come again, under L2
            require(ui.binding() && ui.bindTier() == 2, "order armed on L2/R2");
            shot("21b_bind_window_l2");
            int tabs = 0, cells = 0;
            for (const auto& b : ui.buttons()) {
                if (b.act == GameUi::Act::BindTier) { ++tabs; require(ui.focusable(b), "tier tab reachable by pad focus"); }
                if (b.act == GameUi::Act::CompCell) ++cells;
            }
            require(tabs == 3 && cells == 24, "three tier tabs over the L2/R2 sets (3 rows x 8)");
            ui.doAction(s, in, GameUi::Act::BindTier, 3, ot);    // the cyan tab, L2 still held
            require(ui.bindTier() == 3 && ui.binding(), "tab switches to L3/R3 without letting go");
            shot("21c_bind_window_l3");
            ui.doAction(s, in, GameUi::Act::CompCell, 5, ot);    // L3 + face right
            require(!ui.binding() && ot.compKeysChanged, "the L3 cell took the order");
            require(keys.at(5).cmd == 4 && keys.at(5).filter == 2, "L3+Right = Come (healers)");
            ui.doAction(s, in, GameUi::Act::CompKeyClear, 0, ot);
            ui.doAction(s, in, GameUi::Act::BindTier, 3, ot);
            ui.doAction(s, in, GameUi::Act::CompCell, 5, ot);
            require(keys.at(5).empty() && !ui.binding(), "clear works on the switched tier");
            // a switched-off tier: greyed, no tab region, and arming falls back from it to gold
            cfg.l3r3Keys = false;
            PadOut noPad;
            in.pad = &noPad;                                     // nothing held; sticky tier is L3/R3
            ui.doAction(s, in, GameUi::Act::BindSpell, 78, ot);
            require(ui.binding() && ui.bindTier() == 1, "arming falls back to gold when the sticky tier is off");
            shot("21d_bind_window_l3_off");
            for (const auto& b : ui.buttons())
                require(!(b.act == GameUi::Act::BindTier && b.arg == 3), "switched-off L3/R3 tab is not tappable");
            ui.doAction(s, in, GameUi::Act::BindTier, 3, ot);
            require(ui.bindTier() == 1, "switched-off tier cannot be picked");
            ui.doAction(s, in, GameUi::Act::BindTier, 2, ot);
            ui.doAction(s, in, GameUi::Act::CompCell, 0, ot);    // L2 + D-pad up
            require(keys.at(0).kind == ActionSlot::Spell && keys.at(0).id == 78, "spell bound to L2+Up from the window");
            cfg.l3r3Keys = true;
            in.pad = &held;
            // gold tier from the same window, and a drag dropped on a rear cell
            ui.doAction(s, in, GameUi::Act::BindSpell, 79, ot);
            ui.doAction(s, in, GameUi::Act::BindTier, 1, ot);
            shot("21e_bind_window_l1");
            ui.doAction(s, in, GameUi::Act::BarCell, 8, ot);     // L1 + D-pad up
            require(!ui.binding() && ot.layoutChanged && bars.at(8).type == ActionSlot::Spell && bars.at(8).id == 79,
                    "spell bound to L1+Up from the window");
            ui.drag_ = GameUi::Drag();
            ui.drag_.active = true; ui.drag_.kind = 1; ui.drag_.id = 80;
            GameUi::Output od;
            ui.dropOnSlot(in, 100 + 9, od);                      // dropped on R2 + D-pad right
            require(od.compKeysChanged && keys.at(9).kind == ActionSlot::Spell && keys.at(9).id == 80,
                    "dragged spell dropped on a rear cell");
            ui.drag_ = GameUi::Drag();
            // holding another section moves the open window to its tier
            ui.doAction(s, in, GameUi::Act::BindSpell, 81, ot);
            require(ui.bindTier() == 2, "armed under L2 again");
            PadOut heldL3;
            heldL3.compSet = 4;
            in.pad = &heldL3;
            s.objects.find(selfGuid)->fields[UF::UNIT_HEALTH] = 100;   // alive, or update() jumps to the Combat tab
            ui.update(s, in, true);
            require(ui.bindTier() == 3, "holding L3 moves the window to the cyan tier");
            ui.doAction(s, in, GameUi::Act::ClosePanel, 0, ot);
            require(!ui.binding(), "cancel closes the window");
            // a pad press from another tier moves the window instead of binding unseen; again binds
            in.pad = &noPad;                                     // sticky tier is L3/R3
            ui.doAction(s, in, GameUi::Act::BindSpell, 82, ot);
            require(ui.bindTier() == 3, "sticky tier kept across binds");
            ui.useSlot(s, in, 0, ot);                            // bare D-pad up: gold, not the shown tier
            require(ui.binding() && ui.bindTier() == 1 && bars.at(0).id != 82, "bare press switches to gold, binds nothing");
            ui.useSlot(s, in, 0, ot);
            require(!ui.binding() && bars.at(0).type == ActionSlot::Spell && bars.at(0).id == 82, "second press binds gold");
            ui.doAction(s, in, GameUi::Act::BindSpell, 83, ot);  // sticky gold now
            ui.useCompanionKey(s, in, 24, ot);                   // L3 + D-pad up while gold is shown
            require(ui.binding() && ui.bindTier() == 3 && keys.at(24).empty(), "rear press switches to cyan, binds nothing");
            ui.useCompanionKey(s, in, 24, ot);
            require(!ui.binding() && keys.at(24).kind == ActionSlot::Spell && keys.at(24).id == 83, "second press binds L3");
            in.pad = &held;
        }
        // Spellbook > key assignment: the window is drawn over the spell rows, and
        // menu-mode (Triangle) navigation must stay inside it - the rows under the
        // hotkeys used to stay highlightable wherever no cell covered their centre.
        {
            GameUi::Output ob;
            s.spellNames.add(133, "Fireball", "Rank 1");
            s.spellNames.add(116, "Frostbolt", "Rank 1");
            s.spellNames.add(168, "Frost Armor", "Rank 1");
            s.spells = {133, 116, 168};
            ui.setTab(GameUi::Tab::Spells);
            ui.subSpells_ = 0;
            ui.page_ = 0;
            shot("21f_spellbook");
            int rowsBefore = 0;
            for (const auto& b : ui.buttons())
                if (b.act == GameUi::Act::BindSpell) ++rowsBefore;
            require(rowsBefore >= 3, "spellbook rows drawn under the window");
            ui.doAction(s, in, GameUi::Act::BindSpell, 133, ob);
            require(ui.binding(), "key assignment armed from the spellbook");
            shot("21g_spellbook_bind_window");
            int rows = 0, cells = 0;
            for (const auto& b : ui.buttons()) {
                if (b.act == GameUi::Act::BindSpell) { ++rows; require(!ui.focusable(b), "spell row under the assignment window is not focusable"); }
                if (b.act == GameUi::Act::BarCell || b.act == GameUi::Act::CompCell) {
                    ++cells;
                    require(ui.focusable(b), "hotkey cell in the assignment window stays focusable");
                }
                require(!ui.focusable(b) || b.picker, "only the assignment window's own buttons are focusable");
            }
            require(rows >= 3 && cells > 0, "spell rows and hotkey cells both registered");
            {   // touch follows focus: the window's title/gaps tap nothing underneath (the
                // spell rows), its own cells still tap, and the header/tab bar stay tappable
                const auto* gap = ui.hit(10, GameUi::kTop + 10);   // the title, left of Cancel
                require(gap && gap->act == GameUi::Act::ModalBlock && gap->picker && !ui.focusable(*gap),
                        "assignment title taps nothing under the window");
                const auto* corner = ui.hit(4, GameUi::kTabY - 4);   // a bottom gap of the window
                require(corner && corner->act == GameUi::Act::ModalBlock,
                        "assignment gap taps nothing under the window");
                const auto* pin = ui.hit(kTouchW - 12, 10);
                require(pin && pin->act == GameUi::Act::Pin, "header stays tappable while binding");
                const auto* tab = ui.hit(20, GameUi::kTabY + 20);
                require(tab && tab->act == GameUi::Act::Tab, "tab bar stays tappable while binding");
                for (const auto& b : ui.buttons())
                    if (b.act == GameUi::Act::BarCell || b.act == GameUi::Act::CompCell)
                        require(ui.hit(b.cx(), b.cy()) == &b, "a hotkey cell still takes its own tap");
            }
            ui.setFocus(true);
            const int dirs[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
            for (int step = 0; step < 40; ++step) {
                const auto* landed = ui.hit(ui.focusX(), ui.focusY());
                require(landed && landed->picker && ui.focusable(*landed),
                        "menu-mode focus stays in the assignment window");
                ui.focusMove(dirs[step % 4][0], dirs[step % 4][1]);
            }
            ui.setFocus(false);
            ui.doAction(s, in, GameUi::Act::ClosePanel, 0, ob);
            require(!ui.binding(), "cancel closes the spellbook assignment window");
            ui.setTab(GameUi::Tab::Social);
            ui.subSocial_ = 6;
        }
        // Queued-press identity on the Social / Quests tabs and the chat phrases
        // window: rows and the buttons that act on a row carry who they act on, the
        // page identity follows those lists (they draw under Panel::Tabs, not the
        // menu panel), an invite is its sender's whole name, a resurrection offer
        // is its offerer, and menu navigation stays inside the phrases window.
        {
            auto btnsOf = [&](GameUi::Act act) {
                std::vector<const GameUi::Button*> out;
                for (const auto& b : ui.buttons()) if (b.act == act) out.push_back(&b);
                return out;
            };
            FriendEntry fr; fr.guid = 0xF01; fr.status = 1; fr.level = 40; fr.cls = 1;
            s.friends = {fr};
            s.ignored = {0xF02};
            GuildMember gm; gm.guid = 0x601; gm.online = 1; gm.name = "Guildie"; gm.level = 40; gm.cls = 1;
            s.guild.name = "Testers"; s.guild.ranks = {"Member"}; s.guild.members = {gm}; s.guild.rosterSeen = true;
            s.objects.find(selfGuid)->fields[191] = 7;   // PLAYER_GUILDID
            in.offline = false;
            s.party.leader = selfGuid;                   // Kick / Leader show for the leader
            ui.setTab(GameUi::Tab::Social);
            ui.subSocial_ = 0; ui.socialSel_ = 0; ui.page_ = 0;
            shot("21h_social_party");
            auto picks = btnsOf(GameUi::Act::SocialPick);
            require(picks.size() == 2 && picks[0]->guid == 0xB01 && picks[1]->guid == 0xB02,
                    "party rows carry their member's guid");
            for (GameUi::Act act : {GameUi::Act::Whisper, GameUi::Act::GroupKick, GameUi::Act::GroupPromote}) {
                auto bs = btnsOf(act);
                require(bs.size() == 1 && bs[0]->guid == 0xB01, "party action buttons carry the selected member's guid");
            }
            const uint64_t socialSig = ui.pageSignature(s, false);
            s.party.members[0].guid = 0xB03;
            require(ui.pageSignature(s, false) != socialSig, "a party row changing hands is a new page");
            s.party.members[0].guid = 0xB01;
            s.friends[0].guid = 0xF09;
            require(ui.pageSignature(s, false) != socialSig, "a friend row changing hands is a new page");
            s.friends[0].guid = 0xF01;
            s.ignored[0] = 0xF09;
            require(ui.pageSignature(s, false) != socialSig, "an ignore row changing hands is a new page");
            s.ignored[0] = 0xF02;
            s.guild.members[0].guid = 0x609;
            require(ui.pageSignature(s, false) != socialSig, "a guild row changing hands is a new page");
            s.guild.members[0].guid = 0x601;
            require(ui.pageSignature(s, false) == socialSig, "the same social lists are the same page");
            // offline: the role buttons act on the selected companion
            in.offline = true;
            ui.socialSel_ = 1;
            shot("21i_social_roles");
            auto roles = btnsOf(GameUi::Act::CompSetRole);
            require(roles.size() == 4, "four role buttons for the selected companion");
            for (const auto* b : roles) require(b->guid == 0xB02, "role buttons carry the companion's guid");
            in.offline = false;
            ui.subSocial_ = 1; ui.socialSel_ = 0; ui.page_ = 0;
            shot("21j_social_guild");
            picks = btnsOf(GameUi::Act::SocialPick);
            require(picks.size() == 1 && picks[0]->guid == 0x601, "guild rows carry their member's guid");
            auto whisper = btnsOf(GameUi::Act::Whisper);
            require(whisper.size() == 1 && whisper[0]->guid == 0x601, "guild Whisper carries the member's guid");
            ui.subSocial_ = 2; ui.socialSel_ = 0; ui.page_ = 0;
            shot("21k_social_friends");
            picks = btnsOf(GameUi::Act::SocialPick);
            require(picks.size() == 1 && picks[0]->guid == 0xF01, "friend rows carry their guid");
            whisper = btnsOf(GameUi::Act::Whisper);
            auto remove = btnsOf(GameUi::Act::FriendRemove);
            require(whisper.size() == 1 && whisper[0]->guid == 0xF01 &&
                    remove.size() == 1 && remove[0]->guid == 0xF01,
                    "friend Whisper / Remove carry the friend's guid");
            ui.subSocial_ = 3; ui.socialSel_ = 0; ui.page_ = 0;
            shot("21l_social_ignore");
            picks = btnsOf(GameUi::Act::SocialPick);
            remove = btnsOf(GameUi::Act::IgnoreRemove);
            require(picks.size() == 1 && picks[0]->guid == 0xF02 &&
                    remove.size() == 1 && remove[0]->guid == 0xF02,
                    "ignore rows and Remove carry the ignored guid");
            // the quest log: rows carry the quest id, and the page follows the log
            s.objects.find(selfGuid)->fields[198] = 1234;   // PLAYER_QUEST_LOG_1_1, slot 0
            s.objects.find(selfGuid)->fields[201] = 5678;   // slot 1
            ui.logIds_ = {1234, 5678};
            ui.setTab(GameUi::Tab::Quests);
            ui.logView_ = 0; ui.page_ = 0;
            shot("21m_quest_log");
            auto logRows = btnsOf(GameUi::Act::LogSelect);
            require(logRows.size() == 2 && logRows[0]->guid == 1234 && logRows[1]->guid == 5678 &&
                    logRows[0]->infoKind == 0, "quest log rows carry the quest id");
            const uint64_t questSig = ui.pageSignature(s, false);
            ui.logIds_[0] = 9999;
            require(ui.pageSignature(s, false) != questSig, "a quest log row changing quest is a new page");
            ui.logIds_[0] = 1234;
            // invites: the sender's whole name, not its length
            s.groupInviteFrom = "Alice";
            const uint64_t inviteSig = ui.pageSignature(s, false);
            s.groupInviteFrom = "Carol";   // same length, another sender
            require(ui.pageSignature(s, false) != inviteSig, "another group inviter of the same name length is a new page");
            s.groupInviteFrom.clear();
            s.guildInviteFrom = "Alice"; s.guildInviteName = "Testers";
            const uint64_t guildInviteSig = ui.pageSignature(s, false);
            s.guildInviteFrom = "Carol";
            require(ui.pageSignature(s, false) != guildInviteSig, "another guild inviter of the same name length is a new page");
            s.guildInviteFrom = "Alice"; s.guildInviteName = "Otherrs";
            require(ui.pageSignature(s, false) != guildInviteSig, "another guild of the same name length is a new page");
            s.guildInviteFrom.clear(); s.guildInviteName.clear();
            // resurrection: the offerer and the sickness, not just that an offer is up
            s.resurrectOffer = ResurrectOffer{true, 0xB01, "Thrall", false};
            const uint64_t resSig = ui.pageSignature(s, false);
            s.resurrectOffer.from = 0xB02;
            require(ui.pageSignature(s, false) != resSig, "another resurrection offerer is a new page");
            s.resurrectOffer.from = 0xB01; s.resurrectOffer.sickness = true;
            require(ui.pageSignature(s, false) != resSig, "a sickening resurrection offer is a new page");
            s.resurrectOffer = ResurrectOffer();
            s.spiritHealerConfirm = 0x998;
            const uint64_t healerSig = ui.pageSignature(s, false);
            s.spiritHealerConfirm = 0x999;
            require(ui.pageSignature(s, false) != healerSig, "another spirit healer waiting is a new page");
            s.spiritHealerConfirm = 0;
            // the phrases window over the chat: navigation stays inside it
            ChatLine line;
            line.type = Chat::Say; line.name = "Guildie";
            line.text = "look |cffffffff|Hitem:9101:0:0:0|h[Ironforge Breastplate]|h|r";
            s.chat.push_back(line);
            ++s.chatCount;
            ui.setTab(GameUi::Tab::Chat);
            ui.phrases_ = true; ui.phrasePage_ = 0;
            shot("21n_chat_phrases");
            auto channels = btnsOf(GameUi::Act::ChatChannel);
            auto links = btnsOf(GameUi::Act::ItemCard);
            auto phrases = btnsOf(GameUi::Act::PhrasePick);
            require(channels.size() == 7 && !links.empty() && phrases.size() == 8,
                    "channel tabs, a chat item link and the phrases are all registered");
            for (const auto* b : channels) require(!ui.focusable(*b), "channel tab over the phrases window is not focusable");
            for (const auto* b : links) require(!ui.focusable(*b), "chat link under the phrases window is not focusable");
            for (const auto* b : phrases) require(ui.focusable(*b), "a phrase in the window stays focusable");
            for (const auto& b : ui.buttons())
                require(!ui.focusable(b) || b.phrases, "only the phrases window's own buttons are focusable");
            {   // touch follows focus here too: a gap between phrase buttons taps no chat
                // link underneath, a phrase still taps, and More below the window still taps
                const auto* gap = ui.hit(158, GameUi::kTop + 60);   // between the two phrase columns
                require(gap && gap->act == GameUi::Act::ModalBlock && gap->phrases && !ui.focusable(*gap),
                        "phrases gap taps nothing under the window");
                require(phrases.size() == 8 && ui.hit(phrases[0]->cx(), phrases[0]->cy()) == phrases[0],
                        "a phrase still takes its own tap");
                const auto* more = ui.hit(198, GameUi::kTabY - 13);
                require(more && more->act == GameUi::Act::ChatPhrases, "More below the phrases window still taps");
            }
            ui.setFocus(true);
            const int dirs[4][2] = {{0, 1}, {1, 0}, {0, -1}, {-1, 0}};
            for (int step = 0; step < 40; ++step) {
                const auto* landed = ui.hit(ui.focusX(), ui.focusY());
                require(landed && landed->phrases && ui.focusable(*landed),
                        "menu-mode focus stays in the phrases window");
                ui.focusMove(dirs[step % 4][0], dirs[step % 4][1]);
            }
            ui.setFocus(false);
            {   // a modal replaces the chat while phrases are up: its nav works and
                // Circle closes the modal, not just the stale phrases window
                s.vendor.open = true; s.vendor.npc = 0xBE11;
                shot("21n2_phrases_under_vendor");
                bool anyFocusable = false;
                for (const auto& b : ui.buttons()) anyFocusable = anyFocusable || ui.focusable(b);
                require(anyFocusable, "vendor nav works under stale phrases");
                ui.cancelAction(s, in);
                require(!s.vendor.open && !ui.phrases_, "Circle closes the vendor, phrases cleared");
                s.vendor.npc = 0;
            }
            ui.phrases_ = false;
            shot("21o_chat_no_phrases");
            {   // the item card's covered area is its own (gaps close it, nothing under it
                // taps); outside the card a tap still reaches its target, as before
                ui.infoEntry_ = 9101;
                ui.infoItem_ = InvItem();
                ui.card_ = true;
                shot("21o2_chat_card");
                const GameUi::Button* cardBtn = nullptr;
                for (const auto& b : ui.buttons()) if (b.act == GameUi::Act::CardClose) cardBtn = &b;
                require(cardBtn != nullptr, "item card registered");
                const auto* inside = ui.hit(cardBtn->x + 2, cardBtn->y + 2);
                require(inside && inside->act == GameUi::Act::CardClose, "card gap taps nothing under the card");
                const auto* tab = ui.hit(20, GameUi::kTabY + 20);
                require(tab && tab->act == GameUi::Act::Tab, "outside the card a tap still reaches the tab bar");
                ui.card_ = false;
                shot("21o3_chat_no_card");
            }
            channels = btnsOf(GameUi::Act::ChatChannel);
            require(!channels.empty() && ui.focusable(*channels[0]), "channel tabs are focusable again once phrases close");
            // background churn on another tab is not a new page
            const uint64_t chatSig = ui.pageSignature(s, false);
            s.friends[0].guid = 0xF09;
            require(ui.pageSignature(s, false) == chatSig, "a friend changing off the Social tab does not yank the page");
            // restore the state the rest of the render expects
            s.friends.clear(); s.ignored.clear();
            s.guild.name.clear(); s.guild.ranks.clear(); s.guild.members.clear(); s.guild.rosterSeen = false;
            s.objects.find(selfGuid)->fields[191] = 0;
            s.objects.find(selfGuid)->fields[198] = 0;
            s.objects.find(selfGuid)->fields[201] = 0;
            s.party.leader = 0;
            s.chat.clear();
            ui.logIds_.clear();
            in.offline = true;
            ui.setTab(GameUi::Tab::Social);
            ui.subSocial_ = 6; ui.socialSel_ = -1; ui.page_ = 0;
        }
        // Money identity: a queued press on a price / amount / item must drop when
        // that changes under it, not land on the new one. The page identity follows
        // trade gold and acceptance, auction prices and counts, and a letter's
        // money / COD / attachment count (each gated to its own panel); the buttons
        // that move, use, equip, destroy, split, take, delete, bid, buy, sell and
        // send carry the item / letter / amount they act on.
        {
            auto btnOf = [&](GameUi::Act act) -> const GameUi::Button* {
                for (const auto& b : ui.buttons()) if (b.act == act) return &b;
                return nullptr;
            };
            auto stampOf = [&](GameUi::Act act) {
                const GameUi::Button* b = btnOf(act);
                require(b != nullptr, "money button drawn");
                return b->guid;
            };
            auto glyphsIn = [&](GameUi::Act act, const char* label) {
                const GameUi::Button* b = btnOf(act);
                require(b != nullptr, "priced button drawn");
                int glyphs = 0, want = 0;
                for (const char* c = label; *c; ++c) if (*c != ' ') ++want;
                for (const auto& q : ui.screen().q) {
                    if (q.mode != kHudAlpha) continue;
                    const int cx = (q.x0 + q.x1) / (2 * kHudSub), cy = (q.y0 + q.y1) / (2 * kHudSub);
                    if (cx >= b->x && cx < b->x + b->w && cy >= b->y && cy < b->y + b->h) ++glyphs;
                }
                require(glyphs == 2 * want, "button label drawn whole, price included");
            };
            WorldObject* me = s.objects.find(selfGuid);
            me->fields.resize(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * kSlotBankBagEnd + 8, 0);
            auto putGuid = [&](uint32_t slot, uint64_t g) {
                me->fields[UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * slot] = (uint32_t)g;
                me->fields[UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * slot + 1] = (uint32_t)(g >> 32);
            };
            auto addObj = [&](uint64_t g, uint32_t entry, uint32_t count, bool container) {
                WorldObject o;
                o.guid = g; o.type = container ? ObjType::Container : ObjType::Item;
                o.fields.assign(UF::CONTAINER_FIELD_SLOT_1 + 2u * 36 + 2, 0);
                o.fields[UF::OBJECT_ENTRY] = entry;
                o.fields[UF::ITEM_FIELD_STACK_COUNT] = count;
                if (container) o.fields[UF::CONTAINER_FIELD_NUM_SLOTS] = 6;
                s.objects.objs_[g] = o;
            };
            {   // safelocs prices parse beside the item sets (a set's T line is not a stable price)
                const std::string path = dir + "/safelocs_test.txt";
                FILE* f = fopen(path.c_str(), "wb");
                require(f != nullptr, "safelocs scratch file");
                fputs("K\t3\t10000\nT\t2\t5000\n", f);
                fputs("S\t2", f);
                for (int i = 0; i < 18; ++i) fputs("\t0", f);
                fputs("\nT\t2\t9101", f);
                for (int i = 0; i < 16; ++i) fputs("\t0", f);
                fputs("\tTest Set\nD\t38", f);
                for (int i = 0; i < 29; ++i) fprintf(f, "\t%d", i == 25 ? 10 : 0);
                fputs("\nQ\t6\t1.0000\n", f);
                fclose(f);
                require(s.loadTooltipItemSets(path.c_str()), "safelocs loaded");
                require(s.bankSlotPrices[3] == 10000 && s.stableSlotPrices[2] == 5000 &&
                        s.durCosts[38][25] == 10 && s.durQuality[6] == 1.0f &&
                        s.tooltipItemSets[2].members[0] == 9101, "safelocs price tables parsed");
            }
            addItem(s, 9110, "Test Bag", 1, 18, 0);
            // bags: Use / Equip / Destroy / Split / Move carry the selected item
            s.items_[9104].spellId[0] = 12345;   // the elixir is usable
            addObj(600, 9110, 1, true);
            putGuid(kSlotBagFirst, 600);         // a second bag, so Move has somewhere to go
            ui.setTab(GameUi::Tab::Bags);
            ui.subBags_ = 0; ui.bagFilter_ = -1; ui.page_ = 0; ui.selected_ = 3;   // the elixir, guid 504
            shot("21p_bags_money");
            require(stampOf(GameUi::Act::Use) == 504 && stampOf(GameUi::Act::Destroy) == 504,
                    "Use / Destroy carry the selected item's guid");
            ui.moveOpen_ = true;
            shot("21q_bags_move");
            require(stampOf(GameUi::Act::MoveTo) == 504, "MoveTo carries the item it moves");
            ui.moveOpen_ = false; ui.splitOpen_ = true; ui.splitCount_ = 1;
            shot("21r_bags_split");
            require(stampOf(GameUi::Act::SplitDo) == 504, "SplitDo carries the stack it splits");
            ui.splitOpen_ = false; ui.selected_ = 0;   // the breastplate, guid 501
            shot("21s_bags_equip");
            require(stampOf(GameUi::Act::Equip) == 501 && stampOf(GameUi::Act::Destroy) == 501,
                    "Equip / Destroy carry the selected item's guid");
            s.items_[9104].spellId[0] = 0;
            putGuid(kSlotBagFirst, 0);
            s.objects.objs_.erase(600);
            // bank: Deposit / Withdraw / EquipBag carry the item, BuySlot the count bought
            addObj(601, 9106, 4, false);
            putGuid(kSlotBankFirst, 601);
            addObj(602, 9110, 1, true);
            putGuid(kSlotBackpackFirst + 7, 602);   // a bag in the backpack to put in a bank slot
            me->fields[UF::PLAYER_BYTES_2] = 2u << 16;   // two bank bag slots bought
            s.bankSlotPrices[3] = 10000;   // the next slot: 1g
            s.bank.open = true; s.bank.npc = 0xBA11;
            ui.bankMode_ = 0; ui.bankSel_ = 0; ui.bankBagSel_ = -1; ui.page_ = 0;
            shot("21t_bank_withdraw");
            require(stampOf(GameUi::Act::BankWithdraw) == 601, "BankWithdraw carries the item it takes out");
            require(stampOf(GameUi::Act::BankBuySlot) != 0, "BankBuySlot carries its slot and price");
            glyphsIn(GameUi::Act::BankBuySlot, "Buy bag slot 1g 0s 0c");
            ui.bankMode_ = 1; ui.bankSel_ = 0; ui.page_ = 0;
            shot("21u_bank_deposit");
            require(stampOf(GameUi::Act::BankDeposit) == 501, "BankDeposit carries the item it puts in");
            int bagIdx = -1;
            const std::vector<InvItem> sell = ui.sellable(s);
            for (int i = 0; i < (int)sell.size(); ++i) if (sell[(size_t)i].guid == 602) bagIdx = i;
            require(bagIdx >= 0, "the test bag is in the bags list");
            ui.bankSel_ = bagIdx;
            shot("21v_bank_equip_bag");
            require(stampOf(GameUi::Act::BankEquipBag) == 602, "BankEquipBag carries the bag it puts there");
            addObj(603, 9110, 1, true);
            putGuid(kSlotBankBagFirst, 603);
            ui.bankMode_ = 0; ui.bankSel_ = -1; ui.bankBagSel_ = 0; ui.page_ = 0;
            shot("21w_bank_bag_out");
            require(stampOf(GameUi::Act::BankWithdraw) == 603, "bag-to-bags carries the bank bag's guid");
            s.bank.open = false; s.bank.npc = 0;
            putGuid(kSlotBankFirst, 0); putGuid(kSlotBackpackFirst + 7, 0); putGuid(kSlotBankBagFirst, 0);
            me->fields[UF::PLAYER_BYTES_2] = 0;
            s.objects.objs_.erase(601); s.objects.objs_.erase(602); s.objects.objs_.erase(603);
            ui.bankSel_ = ui.bankBagSel_ = -1;
            // mail: the page follows a letter's money / COD / count, Take / Delete
            // carry the letter, Send carries the attachment and the money
            MailEntry letter;
            letter.id = 77; letter.sender = 0xB01; letter.subject = "Coins";
            letter.item = 9106; letter.itemCount = 2; letter.money = 500; letter.cod = 300;
            s.mail.open = true; s.mail.box = 0xB0B; s.mail.listed = true; s.mail.mails = {letter};
            ui.mailView_ = 1; ui.mailSel_ = 0; ui.page_ = 0;
            if (s.objects.find(selfGuid)->fields.size() < 1200) s.objects.find(selfGuid)->fields.resize(1200, 0);
            s.objects.find(selfGuid)->fields[UF::PLAYER_FIELD_COINAGE] = 100000;   // the COD is affordable here (greyed when not: 41_mail_cod_broke)
            shot("21x_mail_letter");
            require(stampOf(GameUi::Act::MailTakeMoney) == 77 && stampOf(GameUi::Act::MailTakeItem) != 0 &&
                    stampOf(GameUi::Act::MailDelete) == 77, "Take / Delete carry the letter (Take item: at its COD price)");
            const uint64_t mailSig = ui.pageSignature(s, false);
            s.mail.mails[0].money = 501;
            require(ui.pageSignature(s, false) != mailSig, "a letter's money changing is a new page");
            s.mail.mails[0].money = 500; s.mail.mails[0].cod = 301;
            require(ui.pageSignature(s, false) != mailSig, "a letter's COD changing is a new page");
            s.mail.mails[0].cod = 300; s.mail.mails[0].itemCount = 3;
            require(ui.pageSignature(s, false) != mailSig, "a letter's attachment count changing is a new page");
            s.mail.mails[0].itemCount = 2;
            require(ui.pageSignature(s, false) == mailSig, "the same letter is the same page");
            s.mail.open = false;
            const uint64_t noMailSig = ui.pageSignature(s, false);
            s.mail.mails[0].money = 999;
            require(ui.pageSignature(s, false) == noMailSig, "a letter's money off the mailbox does not yank the page");
            s.mail.mails[0].money = 500; s.mail.open = true;
            ui.mailView_ = 2; ui.mailItem_ = 0; ui.mailMoney_ = 123;
            shot("21y_mail_send");
            const uint64_t sendStamp = stampOf(GameUi::Act::MailSend);
            require(sendStamp != 0, "Send carries a stamp");
            ui.mailMoney_ = 124;
            shot("21z_mail_send_money");
            require(stampOf(GameUi::Act::MailSend) != sendStamp, "Send's stamp follows the money");
            ui.mailMoney_ = 123; ui.mailItem_ = 1;
            shot("21za_mail_send_item");
            require(stampOf(GameUi::Act::MailSend) != sendStamp, "Send's stamp follows the attachment");
            s.mail.open = false; s.mail.box = 0; s.mail.mails.clear();
            ui.mailView_ = 0; ui.mailSel_ = -1; ui.mailItem_ = -1; ui.mailMoney_ = 0;
            // auction: the page follows bid / buyout / next bid / count on results
            // and own auctions; Bid / Buy / Create carry auction-or-item + price
            AuctionItem lot;
            lot.id = 9001; lot.item = 9102; lot.count = 2;
            lot.startBid = 1000; lot.bid = 1500; lot.minOutbid = 100; lot.buyout = 5000;
            AuctionItem own = lot; own.id = 9002;
            s.auction.open = true; s.auction.npc = 0xA11; s.auction.results = {lot}; s.auction.owned = {own};
            ui.auctionMode_ = 0; ui.auctionSel_ = 0; ui.page_ = 0;
            shot("21zb_auction_bid");
            const uint64_t bidStamp = stampOf(GameUi::Act::AuctionBid);
            const uint64_t buyStamp = stampOf(GameUi::Act::AuctionBuyout);
            require(bidStamp != 0 && buyStamp != 0 && bidStamp != buyStamp, "Bid / Buy carry their price stamps");
            const uint64_t ahSig = ui.pageSignature(s, false);
            s.auction.results[0].bid = 1600;   // the next bid rises with it
            require(ui.pageSignature(s, false) != ahSig, "a result's bid changing is a new page");
            shot("21zc_auction_bid_raised");
            require(stampOf(GameUi::Act::AuctionBid) != bidStamp, "Bid's stamp follows the next bid");
            s.auction.results[0].bid = 1500; s.auction.results[0].buyout = 5001;
            require(ui.pageSignature(s, false) != ahSig, "a result's buyout changing is a new page");
            shot("21zd_auction_buyout");
            require(stampOf(GameUi::Act::AuctionBuyout) != buyStamp, "Buy's stamp follows the buyout");
            s.auction.results[0].buyout = 5000; s.auction.results[0].count = 3;
            require(ui.pageSignature(s, false) != ahSig, "a result's count changing is a new page");
            s.auction.results[0].count = 2; s.auction.owned[0].bid = 1600;
            require(ui.pageSignature(s, false) != ahSig, "an own auction's bid changing is a new page");
            s.auction.owned[0].bid = 1500;
            require(ui.pageSignature(s, false) == ahSig, "the same auctions are the same page");
            ui.auctionMode_ = 2; ui.auctionSellItem_ = 0; ui.auctionBid_ = 1000; ui.auctionBuyout_ = 2000; ui.page_ = 0;
            shot("21ze_auction_sell");
            const uint64_t sellStamp = stampOf(GameUi::Act::AuctionSell);
            require(sellStamp != 0, "Create carries a stamp");
            ui.auctionBid_ = 1001;
            shot("21zf_auction_sell_price");
            require(stampOf(GameUi::Act::AuctionSell) != sellStamp, "Create's stamp follows the starting bid");
            ui.auctionBid_ = 1000; ui.auctionBuyout_ = 2001;
            shot("21zg_auction_sell_buyout");
            require(stampOf(GameUi::Act::AuctionSell) != sellStamp, "Create's stamp follows the buyout");
            ui.auctionBuyout_ = 2000; ui.auctionSellItem_ = 1;
            shot("21zh_auction_sell_item");
            require(stampOf(GameUi::Act::AuctionSell) != sellStamp, "Create's stamp follows the item");
            ui.auctionSellItem_ = 0; ui.auctionHours_ = 2;
            shot("21zh2_auction_sell_hours");
            require(stampOf(GameUi::Act::AuctionSell) != sellStamp, "Create's stamp follows the duration");
            ui.auctionHours_ = 1;
            s.auction.open = false; s.auction.npc = 0; s.auction.results.clear(); s.auction.owned.clear();
            ui.auctionMode_ = 0; ui.auctionSel_ = -1; ui.auctionSellItem_ = -1; ui.auctionBid_ = ui.auctionBuyout_ = 0;
            // trade: the page follows both sides' gold and who has accepted
            s.trade.phase = TradeState::Phase::Open; s.trade.with = 0xB01;
            s.trade.mine.gold = 100; s.trade.theirs.gold = 200;
            ui.page_ = 0; ui.tradeSel_ = 0;
            shot("21zi_trade_gold");
            const uint64_t offerStamp = stampOf(GameUi::Act::TradeOffer);
            require(offerStamp == ui.sellable(s)[0].guid, "Offer carries the selected item's guid");
            ui.tradeSel_ = 1;
            shot("21zi2_trade_offer_item");
            require(stampOf(GameUi::Act::TradeOffer) != offerStamp, "Offer's stamp follows the selected item");
            ui.tradeSel_ = -1;
            const uint64_t tradeSig = ui.pageSignature(s, false);
            s.trade.mine.gold = 101;
            require(ui.pageSignature(s, false) != tradeSig, "our trade gold changing is a new page");
            s.trade.mine.gold = 100; s.trade.theirs.gold = 201;
            require(ui.pageSignature(s, false) != tradeSig, "their trade gold changing is a new page");
            s.trade.theirs.gold = 200; s.trade.weAccepted = true;
            require(ui.pageSignature(s, false) != tradeSig, "our acceptance changing is a new page");
            s.trade.weAccepted = false; s.trade.theyAccepted = true;
            require(ui.pageSignature(s, false) != tradeSig, "their acceptance changing is a new page");
            s.trade.theyAccepted = false;
            require(ui.pageSignature(s, false) == tradeSig, "the same trade offer is the same page");
            // the offered instance itself: enchant / random property / durability
            // tell twins of one entry apart, in the page and on Accept's stamp
            s.trade.theirs.slots[0].entry = 9102; s.trade.theirs.slots[0].count = 1;
            shot("21zi3_trade_instance");
            const uint64_t tradeInstSig = ui.pageSignature(s, false);
            const uint64_t acceptStamp = stampOf(GameUi::Act::TradeAccept);
            s.trade.theirs.slots[0].enchant = 7;
            require(ui.pageSignature(s, false) != tradeInstSig, "a trade enchant changing is a new page");
            shot("21zi4_trade_enchant");
            require(stampOf(GameUi::Act::TradeAccept) != acceptStamp, "Accept's stamp follows the enchant");
            s.trade.theirs.slots[0].enchant = 0; s.trade.theirs.slots[0].randomProperty = 9;
            require(ui.pageSignature(s, false) != tradeInstSig, "a trade random property changing is a new page");
            s.trade.theirs.slots[0].randomProperty = 0;
            s.trade.theirs.slots[0].durability = 40; s.trade.theirs.slots[0].maxDurability = 50;
            require(ui.pageSignature(s, false) != tradeInstSig, "trade durability changing is a new page");
            s.trade.theirs.slots[0] = TradeSlotView{};
            s.trade.phase = TradeState::Phase::None; s.trade.with = 0;
            const uint64_t noTradeSig = ui.pageSignature(s, false);
            s.trade.mine.gold = 999;
            require(ui.pageSignature(s, false) == noTradeSig, "trade gold off the trade panel does not yank the page");
            s.trade.mine.gold = s.trade.theirs.gold = 0;
            // vendor / trainer / taxi / stable / companion repair / loot stamps,
            // and the vendor page following price and stock
            {
                if (s.objects.find(selfGuid)->fields.size() < 1200)
                    s.objects.find(selfGuid)->fields.resize(1200, 0);
                s.objects.find(selfGuid)->fields[UF::PLAYER_FIELD_COINAGE] = 100000;
                VendorItem stock;
                stock.slot = 1; stock.entry = 9101; stock.price = 100; stock.stock = 3; stock.buyCount = 1;
                s.vendor.open = true; s.vendor.npc = 0xBE11; s.vendor.items = {stock}; s.vendor.canRepair = true;
                ui.vendorMode_ = 0; ui.vendorSel_ = 0; ui.vendorPage_ = 0;
                shot("21zj_vendor_buy");
                const uint64_t buyStamp = stampOf(GameUi::Act::VendorBuy);
                const uint64_t vendorSig = ui.pageSignature(s, false);
                s.vendor.items[0].price = 101;
                require(ui.pageSignature(s, false) != vendorSig, "a vendor price changing is a new page");
                shot("21zj2_vendor_price");
                require(stampOf(GameUi::Act::VendorBuy) != buyStamp, "Buy's stamp follows the price");
                s.vendor.items[0].price = 100; s.vendor.items[0].stock = 2;
                require(ui.pageSignature(s, false) != vendorSig, "vendor stock changing is a new page");
                shot("21zj3_vendor_stock");
                require(stampOf(GameUi::Act::VendorBuy) != buyStamp, "Buy's stamp follows the stock");
                s.vendor.items[0].stock = 3;
                // Buy 5 names the total for five, and is untappable past the purse
                s.vendor.items[0].stock = 10; s.vendor.items[0].price = 100;
                shot("21zj3b_buy5");
                {
                    const GameUi::Button* b5 = nullptr;
                    for (const auto& b : ui.buttons()) if (b.act == GameUi::Act::VendorBuy && b.arg == 5) b5 = &b;
                    require(b5 != nullptr, "Buy 5 tappable when five are affordable");
                    int glyphs = 0;
                    for (const auto& q : ui.screen().q) {
                        if (q.mode != kHudAlpha) continue;
                        const int cx = (q.x0 + q.x1) / (2 * kHudSub), cy = (q.y0 + q.y1) / (2 * kHudSub);
                        if (cx >= b5->x && cx < b5->x + b5->w && cy >= b5->y && cy < b5->y + b5->h) ++glyphs;
                    }
                    require(glyphs == 2 * 8, "Buy 5 label drawn whole with the total (5s 0c)");
                }
                s.vendor.items[0].buyCount = 20;   // five bundles of 20: the label says 100
                shot("21zj3b2_buy5_bundle");
                {   // glyphsIn finds Buy first; count inside the Buy-5 button itself
                    const GameUi::Button* b5 = nullptr;
                    for (const auto& b : ui.buttons()) if (b.act == GameUi::Act::VendorBuy && b.arg == 5) b5 = &b;
                    require(b5 != nullptr, "bundle Buy 5 drawn");
                    int glyphs = 0;
                    for (const auto& q : ui.screen().q) {
                        if (q.mode != kHudAlpha) continue;
                        const int cx = (q.x0 + q.x1) / (2 * kHudSub), cy = (q.y0 + q.y1) / (2 * kHudSub);
                        if (cx >= b5->x && cx < b5->x + b5->w && cy >= b5->y && cy < b5->y + b5->h) ++glyphs;
                    }
                    require(glyphs == 2 * 16, "Buy 100 (5x20) 5s 0c drawn whole");
                }
                s.vendor.items[0].buyCount = 1;
                s.vendor.items[0].price = 30000;   // five for 15g, purse is 10g
                shot("21zj3c_buy5_unaffordable");
                for (const auto& b : ui.buttons())
                    require(!(b.act == GameUi::Act::VendorBuy && b.arg == 5), "Buy 5 untappable when five are unaffordable");
                s.vendor.items[0].price = 100; s.vendor.items[0].stock = 3;
                ui.vendorMode_ = 1; ui.vendorSel_ = 0;
                shot("21zj4_vendor_sell");
                const uint64_t sellItemStamp = stampOf(GameUi::Act::VendorSell);
                require(sellItemStamp != 0, "Sell carries a stamp");
                ui.vendorSel_ = 1;
                shot("21zj5_vendor_sell_item");
                require(stampOf(GameUi::Act::VendorSell) != sellItemStamp, "Sell's stamp follows the item");
                // Sell junk names its total: 12 silk at 25c is 3s
                s.items_[9106].quality = 0; s.items_[9106].sellPrice = 25;
                shot("21zj5b_sell_junk_total");
                glyphsIn(GameUi::Act::VendorSellJunk, "Sell junk (1) 3s 0c");
                s.items_[9106].quality = 1; s.items_[9106].sellPrice = 0;
                // companion repairs: member + quote, all + total
                const std::vector<PartyMember> savedParty = s.party.members;
                PartyMember mate; mate.guid = 0xC01; mate.name = "Mate";
                s.party.members = {mate};
                s.companionRepairQuotes = {{0xC01, 250}, {0, 250}};
                ui.vendorMode_ = 3; ui.vendorPage_ = 0;
                shot("21zj6_companion_repair");
                const uint64_t repairStamp = stampOf(GameUi::Act::VendorCompPay);
                require(repairStamp != 0, "companion Repair carries a stamp");
                s.companionRepairQuotes = {{0xC01, 251}, {0, 251}};
                shot("21zj7_companion_repair_price");
                require(stampOf(GameUi::Act::VendorCompPay) != repairStamp, "companion Repair's stamp follows the quote");
                s.companionRepairQuotes.clear(); s.party.members = savedParty;
                // own repair: scope and price on the button, stamp follows the price
                s.items_[9101].cls = 4; s.items_[9101].subclass = 4;
                s.durCosts[38][25] = 10; s.durQuality[6] = 1.0f;
                WorldObject* worn = s.objects.find(501);
                worn->fields.resize(64, 0);
                worn->fields[UF::ITEM_FIELD_DURABILITY] = 90;
                worn->fields[UF::ITEM_FIELD_MAXDURABILITY] = 100;
                ui.vendorMode_ = 0; ui.vendorSel_ = -1;
                shot("21zj8_repair_mine");
                const uint64_t ownRepairStamp = stampOf(GameUi::Act::VendorRepair);
                glyphsIn(GameUi::Act::VendorRepair, "Repair mine (worn+bags) up to 1s 0c");
                worn->fields[UF::ITEM_FIELD_DURABILITY] = 80;
                shot("21zj9_repair_mine_price");
                require(stampOf(GameUi::Act::VendorRepair) != ownRepairStamp, "own Repair's stamp follows its price");
                // a quote past the purse (or no quote) asks first: repair-all
                // pays item by item, so it must not spend silently on a partial
                {
                    GameUi::Output ro;
                    const uint32_t repairsBefore = s.repairs;
                    me->fields[UF::PLAYER_FIELD_COINAGE] = 50;   // quote is 2s
                    ui.doAction(s, in, GameUi::Act::VendorRepair, 0, ro);
                    require(ui.confirmText_.find("more than you have") != std::string::npos &&
                            s.repairs == repairsBefore, "repair past the purse asks, spends nothing");
                    ui.doAction(s, in, GameUi::Act::ConfirmNo, 0, ro);
                    me->fields[UF::PLAYER_FIELD_COINAGE] = 100000;
                    const auto durRow = s.durCosts[38];
                    s.durCosts.erase(38);   // no tables: the price is unknown
                    ui.doAction(s, in, GameUi::Act::VendorRepair, 0, ro);
                    require(ui.confirmText_.find("price unknown") != std::string::npos &&
                            s.repairs == repairsBefore, "repair at an unknown price asks, spends nothing");
                    ui.doAction(s, in, GameUi::Act::ConfirmNo, 0, ro);
                    s.durCosts[38] = durRow;
                }
                worn->fields[UF::ITEM_FIELD_DURABILITY] = 0;
                worn->fields[UF::ITEM_FIELD_MAXDURABILITY] = 0;
                s.items_[9101].cls = 0; s.items_[9101].subclass = 0;
                // buyback twins: same entry/count/price, different guid and slot
                addObj(701, 9106, 2, false); addObj(702, 9106, 2, false);
                auto putBuyback = [&](int i, uint64_t g) {
                    me->fields[0x270 + 2 * i] = (uint32_t)g;
                    me->fields[0x270 + 2 * i + 1] = (uint32_t)(g >> 32);
                    me->fields[0x4CA + i] = g ? 300 : 0;
                };
                putBuyback(0, 701); putBuyback(1, 702);
                ui.vendorMode_ = 2; ui.vendorSel_ = 0; ui.vendorPage_ = 0;
                shot("21zj10_buyback_twins");
                uint64_t rowStamps[2] = {0, 0};
                for (const auto& b : ui.buttons())
                    if (b.act == GameUi::Act::VendorPick && b.arg >= 0 && b.arg < 2) rowStamps[b.arg] = b.guid;
                require(rowStamps[0] && rowStamps[1] && rowStamps[0] != rowStamps[1],
                        "buyback twin rows carry different stamps");
                require(stampOf(GameUi::Act::VendorBuyback) == rowStamps[0], "Buy back carries its row's stamp");
                const uint64_t buybackSig = ui.pageSignature(s, false);
                putBuyback(1, 703);
                require(ui.pageSignature(s, false) != buybackSig, "a buyback row changing is a new page");
                putBuyback(1, 0); putBuyback(2, 702);
                require(ui.pageSignature(s, false) != buybackSig, "a buyback row moving slot is a new page");
                // the pager offsets the rows: page two shows rows 5-7, not 1-4 again
                for (uint64_t g = 703; g <= 707; ++g) addObj(g, 9106, 1, false);
                for (int i = 0; i < 7; ++i) putBuyback(i, 701 + (uint64_t)i);
                ui.vendorSel_ = -1; ui.vendorPage_ = 1;
                shot("21zj10b_buyback_page2");
                {
                    int picks[3] = {-1, -1, -1}, np = 0;
                    bool pager = false;
                    for (const auto& b : ui.buttons()) {
                        if (b.act == GameUi::Act::VendorPick && np < 3) picks[np++] = b.arg;
                        if (b.act == GameUi::Act::PagePrev) pager = true;
                    }
                    require(np == 3 && picks[0] == 4 && picks[1] == 5 && picks[2] == 6,
                            "buyback page two rows are offset by the page");
                    require(pager, "buyback draws its pager");
                }
                ui.vendorPage_ = 0;
                for (int i = 0; i < 7; ++i) putBuyback(i, 0);
                for (uint64_t g = 701; g <= 707; ++g) s.objects.objs_.erase(g);
                s.vendor.open = false; s.vendor.npc = 0; s.vendor.items.clear(); s.vendor.canRepair = false;
                ui.vendorMode_ = 0; ui.vendorSel_ = -1;
            }
            {
                TrainerSpell spell; spell.spell = 12345; spell.state = 0; spell.cost = 500;
                s.trainer.open = true; s.trainer.npc = 0x7A11; s.trainer.spells = {spell};
                ui.trainerSel_ = 0; ui.page_ = 0;
                shot("21zk_trainer");
                const uint64_t trainStamp = stampOf(GameUi::Act::TrainerTrain);
                require(trainStamp != 0, "Train carries a stamp");
                s.trainer.spells[0].cost = 501;
                shot("21zk2_trainer_cost");
                require(stampOf(GameUi::Act::TrainerTrain) != trainStamp, "Train's stamp follows the cost");
                s.trainer.open = false; s.trainer.npc = 0; s.trainer.spells.clear(); ui.trainerSel_ = -1;
            }
            {
                s.taxi.open = true; s.taxi.npc = 0x7A12; s.taxi.current = 1;
                s.taxi.mask[0] = (1u << 0) | (1u << 1);   // nodes 1 (here) and 2
                ui.taxiSel_ = 2; ui.page_ = 0;
                shot("21zl_taxi");
                require(stampOf(GameUi::Act::TaxiFly) != 0, "Fly carries its destination stamp");
                const uint64_t taxiSig = ui.pageSignature(s, false);
                s.taxi.mask[0] |= (1u << 2);
                require(ui.pageSignature(s, false) != taxiSig, "a newly known flight path is a new page");
                s.taxi.open = false; s.taxi.npc = 0; s.taxi.mask[0] = 0; ui.taxiSel_ = -1;
            }
            {
                StabledPet cur; cur.number = 11; cur.entry = 9102; cur.level = 40; cur.slot = 1; cur.name = "Cur";
                StabledPet kept; kept.number = 12; kept.entry = 9102; kept.level = 39; kept.slot = 2; kept.name = "Kept";
                s.stableSlotPrices[2] = 5000;   // the next slot: 50s
                s.stable.open = true; s.stable.npc = 0x57A; s.stable.slots = 1; s.stable.pets = {cur, kept};
                ui.stableSel_ = 2;
                shot("21zm_stable");
                const uint64_t unstableStamp = stampOf(GameUi::Act::StableUnstable);
                require(unstableStamp != 0 && stampOf(GameUi::Act::StableStable) != 0 &&
                        stampOf(GameUi::Act::StableBuy) != 0, "stable buttons carry their pet / slot stamps");
                glyphsIn(GameUi::Act::StableBuy, "Buy a slot 50s 0c");
                s.stableSlotPrices.erase(2);   // not in the tables: no made-up price, like the bank's
                require(s.stableSlotPrice() == 0, "unknown stable price is unknown");
                shot("21zm1b_stable_unknown_price");
                glyphsIn(GameUi::Act::StableBuy, "Buy a slot");
                s.stableSlotPrices[2] = 5000;
                s.stable.pets[1].number = 13;
                shot("21zm2_stable_pet");
                require(stampOf(GameUi::Act::StableUnstable) != unstableStamp, "Take out's stamp follows the pet");
                s.stable.slots = 2;   // the maximum: no slot left to buy
                shot("21zm3_stable_full");
                require(btnOf(GameUi::Act::StableBuy) == nullptr, "Buy a slot hidden at the maximum");
                s.stable.open = false; s.stable.npc = 0; s.stable.pets.clear(); ui.stableSel_ = -1;
            }
            {
                // craft Create / All and talent Learn carry what they act on
                WorldObject* me2 = s.objects.find(selfGuid);
                me2->fields[UF::PLAYER_SKILL_INFO_1_1] = 171;
                me2->fields[UF::PLAYER_SKILL_INFO_1_1 + 1] = 100 | (300u << 16);
                Recipe r1; r1.skill = 171; r1.spell = 7001; r1.item = 9106; r1.reagents = {{9106, 1}};
                Recipe r2; r2.skill = 171; r2.spell = 7002; r2.item = 9106; r2.reagents = {{9106, 2}};
                s.recipes.add(r1); s.recipes.add(r2);
                s.spells = {7001, 7002};
                ui.setTab(GameUi::Tab::Spells); ui.subSpells_ = 3;
                ui.craftSkill_ = 171; ui.craftSel_ = 7001; ui.craftPick_ = false; ui.craftLeft_ = 0; ui.page_ = 0;
                shot("21zm4_craft");
                const uint64_t createStamp = stampOf(GameUi::Act::CraftMake);
                const uint64_t allStamp = stampOf(GameUi::Act::CraftAll);
                require(createStamp && allStamp && createStamp != allStamp, "Create / All carry stamps");
                ui.craftSel_ = 7002;
                shot("21zm5_craft_recipe");
                require(stampOf(GameUi::Act::CraftMake) != createStamp &&
                        stampOf(GameUi::Act::CraftAll) != allStamp, "Create / All stamps follow the recipe");
                ui.craftSel_ = 7001;
                s.objects.find(506)->fields[UF::ITEM_FIELD_STACK_COUNT] = 10;   // fewer reagents: All 10, not 12
                shot("21zm6_craft_all_count");
                require(stampOf(GameUi::Act::CraftMake) == createStamp &&
                        stampOf(GameUi::Act::CraftAll) != allStamp, "All's stamp follows the count shown");
                s.objects.find(506)->fields[UF::ITEM_FIELD_STACK_COUNT] = 12;
                me2->fields[UF::PLAYER_SKILL_INFO_1_1] = 0;
                me2->fields[UF::PLAYER_SKILL_INFO_1_1 + 1] = 0;
                TalentTree tree; tree.id = 1; tree.classMask = 1; tree.name = "Arms";
                Talent t1; t1.id = 11; t1.tree = 1; t1.col = 0; t1.rankSpell[0] = 7101; t1.rankSpell[1] = 7102;
                Talent t2; t2.id = 12; t2.tree = 1; t2.col = 1; t2.rankSpell[0] = 7111;
                s.talents.add(tree); s.talents.add(t1); s.talents.add(t2);
                me2->fields[UF::UNIT_BYTES_0] = 1u << 8;   // warrior
                me2->fields[1102] = 1;   // one talent point
                s.spells.clear();
                ui.subSpells_ = 1; ui.talentTree_ = 0; ui.talentSel_ = 11; ui.page_ = 0;
                shot("21zm7_talent");
                const uint64_t learnStamp = stampOf(GameUi::Act::TalentLearn);
                require(learnStamp != 0, "Learn carries a stamp");
                ui.talentSel_ = 12;
                shot("21zm8_talent_other");
                require(stampOf(GameUi::Act::TalentLearn) != learnStamp, "Learn's stamp follows the talent");
                ui.talentSel_ = 11; s.spells = {7101};   // rank 1 known: Learn now means rank 2
                shot("21zm9_talent_rank");
                require(stampOf(GameUi::Act::TalentLearn) != learnStamp, "Learn's stamp follows the rank");
                s.spells.clear();
                me2->fields[UF::UNIT_BYTES_0] = 0; me2->fields[1102] = 0;
                ui.setTab(GameUi::Tab::Social); ui.subSocial_ = 6;
            }
            {
                // loot Equip for the single companion it would improve
                s.items_[9105].statValue[0] = 10;
                const std::vector<CompanionGearView> savedGear = s.companionGearCache;
                CompanionGearView view; view.guid = 0xC01; view.name = "Mate"; view.level = 60; view.cls = 8;
                s.companionGearCache = {view};
                s.lootWindow.open = true; s.lootWindow.guid = 0x999; s.lootWindow.items = {{0, 9105, 1}};
                shot("21zn_loot_equip");
                const uint64_t equipStamp = stampOf(GameUi::Act::LootEquip);
                require(equipStamp != 0, "loot Equip carries a stamp");
                s.companionGearCache[0].guid = 0xC02;
                shot("21zn2_loot_equip_who");
                require(stampOf(GameUi::Act::LootEquip) != equipStamp, "loot Equip's stamp follows the companion");
                s.lootWindow = LootWindow(); s.companionGearCache = savedGear;
                s.items_[9105].statValue[0] = 0;
            }
            // A yes/no question is bound to its target: Yes after the selection,
            // list or price moved under it cancels and sends nothing; Yes on the
            // same target still acts. (Sent packets counted through the tap.)
            {
                int sent = 0, wipeSent = 0;
                s.tap = [&](uint32_t, int dir, uint16_t op, const Bytes&) {
                    if (dir != 1) return;
                    ++sent;
                    if (op == 0x2AA) ++wipeSent;   // MSG_TALENT_WIPE_CONFIRM, the wipe's own answer
                };
                GameUi::Output to;
                auto yes = [&] { ui.doAction(s, in, GameUi::Act::ConfirmYes, 0, to); };
                // friend remove: the row's occupant changed
                ui.setTab(GameUi::Tab::Social); ui.subSocial_ = 2;
                FriendEntry f1; f1.guid = 0xF01; FriendEntry f2; f2.guid = 0xF02;
                s.friends = {f1, f2};
                ui.doAction(s, in, GameUi::Act::FriendRemove, 0, to);
                require(ui.panel(s) == GameUi::Panel::Confirm, "friend remove asks first");
                shot("21zo_confirm_friend");
                const uint64_t yesStamp = stampOf(GameUi::Act::ConfirmYes);
                require(yesStamp != 0 && yesStamp == stampOf(GameUi::Act::ConfirmNo),
                        "Yes / No carry the question's identity");
                const uint64_t confirmSig = ui.pageSignature(s, false);
                s.friends = {f2, f1};
                require(ui.pageSignature(s, false) != confirmSig,
                        "the friend rows changing under a confirm is a new page");
                yes();
                require(sent == 0 && ui.panel(s) != GameUi::Panel::Confirm,
                        "Yes on a changed friend row cancels, removes nobody");
                ui.doAction(s, in, GameUi::Act::FriendRemove, 0, to);
                yes();
                require(sent == 1, "Yes on the same friend removes them");
                s.friends.clear();
                // auction bid: the price rose under the question
                AuctionItem lot;
                lot.id = 9001; lot.item = 9102; lot.count = 1;
                lot.startBid = 1000; lot.bid = 1500; lot.minOutbid = 100; lot.buyout = 5000;
                s.auction.open = true; s.auction.npc = 0xA11; s.auction.results = {lot};
                ui.auctionMode_ = 0; ui.auctionSel_ = 0;
                ui.doAction(s, in, GameUi::Act::AuctionBid, 0, to);
                require(ui.panel(s) == GameUi::Panel::Confirm, "a bid asks first");
                s.auction.results[0].bid = 1600;
                yes();
                require(sent == 1, "Yes after the bid rose pays nothing");
                ui.doAction(s, in, GameUi::Act::AuctionBid, 0, to);
                yes();
                require(sent == 2, "Yes at the shown bid bids");
                // buyout: another lot took the selection
                ui.doAction(s, in, GameUi::Act::AuctionBuyout, 0, to);
                s.auction.results[0].id = 9003;
                yes();
                require(sent == 2, "Yes on a changed lot buys nothing");
                s.auction.open = false; s.auction.npc = 0; s.auction.results.clear(); ui.auctionSel_ = -1;
                // mail delete: another letter took the selection
                MailEntry letter;
                letter.id = 77; letter.sender = 0xB01; letter.subject = "Coins"; letter.money = 500;
                s.mail.open = true; s.mail.box = 0xB0B; s.mail.listed = true; s.mail.mails = {letter};
                ui.mailView_ = 1; ui.mailSel_ = 0;
                ui.doAction(s, in, GameUi::Act::MailDelete, 0, to);
                require(ui.panel(s) == GameUi::Panel::Confirm, "deleting a letter with money asks first");
                s.mail.mails[0].id = 78;
                yes();
                require(sent == 2, "Yes on a changed letter deletes nothing");
                ui.doAction(s, in, GameUi::Act::MailDelete, 0, to);
                yes();
                require(sent == 3, "Yes on the same letter deletes it");
                s.mail.open = false; s.mail.box = 0; s.mail.mails.clear(); ui.mailView_ = 0; ui.mailSel_ = -1;
                // bank slot: a slot was bought under the question (price tier moved)
                s.bank.open = true; s.bank.npc = 0xBA11;
                s.objects.find(selfGuid)->fields[UF::PLAYER_BYTES_2] = 2u << 16;
                ui.doAction(s, in, GameUi::Act::BankBuySlot, 0, to);
                require(ui.panel(s) == GameUi::Panel::Confirm, "buying a bank slot asks first");
                require(ui.confirmText_ == "Buy a bank bag slot for 1g 0s 0c?", "the question shows the price");
                s.objects.find(selfGuid)->fields[UF::PLAYER_BYTES_2] = 3u << 16;
                yes();
                require(sent == 3, "Yes after the slot count moved buys nothing");
                ui.doAction(s, in, GameUi::Act::BankBuySlot, 0, to);
                yes();
                require(sent == 4, "Yes at the shown slot count buys");
                s.bank.open = false; s.bank.npc = 0;
                s.objects.find(selfGuid)->fields[UF::PLAYER_BYTES_2] = 0;
                // destroy / sell: the selection moved
                ui.setTab(GameUi::Tab::Bags); ui.subBags_ = 0; ui.bagFilter_ = -1; ui.selected_ = 0;
                ui.doAction(s, in, GameUi::Act::Destroy, 0, to);
                require(ui.panel(s) == GameUi::Panel::Confirm, "destroy asks first");
                ui.selected_ = 1;
                yes();
                require(sent == 4, "Yes after the selection moved destroys nothing");
                ui.selected_ = 0;
                ui.doAction(s, in, GameUi::Act::Destroy, 0, to);
                yes();
                require(sent == 5, "Yes on the same item destroys it");
                int rareIdx = -1;
                const std::vector<InvItem> sell = ui.sellable(s);
                for (int i = 0; i < (int)sell.size(); ++i)
                    if (s.items_[sell[(size_t)i].entry].quality >= 3) rareIdx = i;
                require(rareIdx >= 0, "a rare item to sell");
                s.items_[sell[(size_t)rareIdx].entry].sellPrice = 100;   // the merchant wants it
                s.vendor.open = true; s.vendor.npc = 0xBE11; ui.vendorMode_ = 1; ui.vendorSel_ = rareIdx;
                ui.doAction(s, in, GameUi::Act::VendorSell, 0, to);
                require(ui.panel(s) == GameUi::Panel::Confirm, "selling a rare asks first");
                ui.vendorSel_ = rareIdx == 0 ? 1 : 0;
                yes();
                require(sent == 5, "Yes after the sell selection moved sells nothing");
                ui.vendorSel_ = rareIdx;
                ui.doAction(s, in, GameUi::Act::VendorSell, 0, to);
                yes();
                require(sent == 6, "Yes on the same rare sells it");
                s.vendor.open = false; s.vendor.npc = 0; ui.vendorSel_ = -1;
                s.items_[sell[(size_t)rareIdx].entry].sellPrice = 0;
                {   // paging hides the selection: its action buttons go with it
                    s.vendor.open = true; s.vendor.npc = 0xBE11; ui.vendorSel_ = 0; ui.vendorPage_ = 0;
                    ui.doAction(s, in, GameUi::Act::PageNext, 0, to);
                    require(ui.vendorSel_ == -1 && ui.vendorPage_ == 1, "vendor page turn clears the hidden pick");
                    s.vendor.open = false; s.vendor.npc = 0; ui.vendorPage_ = 0;
                    s.trainer.open = true; s.trainer.npc = 0x7A11; ui.trainerSel_ = 0; ui.page_ = 0;
                    ui.doAction(s, in, GameUi::Act::PageNext, 0, to);
                    require(ui.trainerSel_ == -1, "trainer page turn clears the hidden pick");
                    s.trainer.open = false; s.trainer.npc = 0;
                    s.bank.open = true; s.bank.npc = 0xBA11; ui.bankSel_ = 0; ui.bankBagSel_ = 1; ui.page_ = 0;
                    ui.doAction(s, in, GameUi::Act::PageNext, 0, to);
                    require(ui.bankSel_ == -1 && ui.bankBagSel_ == -1, "bank page turn clears the hidden pick");
                    s.bank.open = false; s.bank.npc = 0;
                    ui.setTab(GameUi::Tab::Social); ui.socialSel_ = 0; ui.page_ = 0;
                    ui.doAction(s, in, GameUi::Act::PageNext, 0, to);
                    require(ui.socialSel_ == -1, "social page turn clears the hidden pick");
                    ui.page_ = 0;
                }
                {   // unknown stable / bank prices warn in the question, like repair
                    const int sent0 = sent;
                    s.bank.open = true; s.bank.npc = 0xBA11;
                    s.objects.find(selfGuid)->fields[UF::PLAYER_BYTES_2] = 2u << 16;
                    s.bankSlotPrices.erase(3);
                    ui.doAction(s, in, GameUi::Act::BankBuySlot, 0, to);
                    require(ui.confirmText_.find("price unknown") != std::string::npos, "bank unknown price warns");
                    yes();
                    require(sent == sent0 + 1, "Yes buys the bank slot at the unknown price");
                    s.bankSlotPrices[3] = 10000; s.bank.open = false; s.bank.npc = 0;
                    s.objects.find(selfGuid)->fields[UF::PLAYER_BYTES_2] = 0;
                    s.stable.open = true; s.stable.npc = 0x57A; s.stable.slots = 1;
                    s.stableSlotPrices.erase(2);
                    ui.doAction(s, in, GameUi::Act::StableBuy, 0, to);
                    require(ui.panel(s) == GameUi::Panel::Confirm &&
                            ui.confirmText_.find("price unknown") != std::string::npos, "stable unknown price asks and warns");
                    yes();
                    require(sent == sent0 + 2, "Yes buys the stable slot at the unknown price");
                    s.stableSlotPrices[2] = 5000; s.stable.open = false; s.stable.npc = 0; s.stable.slots = 0;
                }
                {   // pet training costs training points, not money: broke still teaches
                    TrainerSpell spell; spell.spell = 12345; spell.state = 0; spell.cost = 500;
                    s.trainer.open = true; s.trainer.npc = 0x7A11; s.trainer.type = 3; s.trainer.spells = {spell};
                    s.objects.find(selfGuid)->fields[UF::PLAYER_FIELD_COINAGE] = 0;
                    require(s.trainSpell(0, 1000), "pet TP cost is not checked against money");
                    s.trainer.open = false; s.trainer.npc = 0; s.trainer.type = 0; s.trainer.spells.clear();
                }
                // talent wipe: arrives by itself inside an update; Square that same
                // update must not answer it unseen, the next one may. Counted by the
                // wipe's own opcode: an update also sends unrelated packets (the
                // offline companion-menu state), which are not this question's answer.
                s.wipeNpc = 0x7A11; s.wipeCost = 100; ui.wipeAsked_ = 0;
                ui.kb_.on = true;   // under the keyboard: not asked, not latched
                ui.update(s, in, true);
                require(ui.wipeAsked_ == 0 && ui.open_ != GameUi::Panel::Confirm,
                        "wipe question waits out the keyboard, unlatched");
                ui.kb_.on = false;
                PadOut pad; pad.interact = true;
                in.pad = &pad;
                ui.update(s, in, true);
                require(ui.panel(s) == GameUi::Panel::Confirm && wipeSent == 0 && s.wipeNpc != 0,
                        "Square on the wipe question's arrival frame answers nothing");
                ui.update(s, in, true);
                require(wipeSent == 1 && s.wipeNpc == 0, "Square once the wipe question was seen accepts it");
                in.pad = nullptr;
                s.tap = nullptr;
                s.objects.find(selfGuid)->fields[UF::PLAYER_FIELD_COINAGE] = 0;
            }
            ui.setTab(GameUi::Tab::Social);
            ui.subSocial_ = 6; ui.socialSel_ = -1; ui.page_ = 0;
        }
        PadOut none;
        in.pad = &none;
        ui.companionSent_.clear();
        GameUi::Output o3;
        ui.doAction(s, in, GameUi::Act::Companion, 0, o3);   // no rear held: the order is sent at once
        require(!ui.binding() && ui.companionSent_ == ".z start", "without L2 / R2 the page sends as before");
        in.pad = nullptr;
#if defined(W3D_COMPAT)
        ui.setTab(GameUi::Tab::Settings);
        ui.subSettings_ = 0;   // Controls: the back-touch toggles live here, not Interface/Navigation
        cfg.companionKeys = true;
        shot("22_settings_back_touch");
        bool found = false;
        for (const auto& b : ui.buttons())
            if (b.act == GameUi::Act::Setting && b.arg == 277) {
                found = true;
                require(b.y + b.h <= GameUi::kTabY - 20, "the back touch option clears the page's bottom button");
            }
        require(found, "the back touch option is on the Controls page");
        bool names = false, l3r3 = false;
        for (const auto& b : ui.buttons()) {
            if (b.act == GameUi::Act::Setting && b.arg == 280) names = true;
            if (b.act == GameUi::Act::Setting && b.arg == 282) {
                l3r3 = true;
                require(b.y + b.h <= GameUi::kTabY - 20, "L3/R3 keys button clears the page's bottom button");
            }
        }
        require(!names, "no L2/R2 names option anywhere in settings");
        require(l3r3, "the L3/R3 keys toggle is beside L2/R2 keys in Controls");
        bool follow = false;
        for (const auto& b : ui.buttons())
            if (b.act == GameUi::Act::Setting && b.arg == 284) {   // camera follow (283 is dark mode)
                follow = true;
                require(b.y + b.h <= GameUi::kTabY - 20, "the camera follow toggle clears the page's bottom button");
            }
        require(follow, "the camera follow toggle is on the Controls page (#339)");
        ui.doAction(s, in, GameUi::Act::Setting, 284, o3);
        require(cfg.cameraFollow && o3.configChanged, "the camera follow toggle switches the setting");
        ui.subSettings_ = 5;   // Graphics page 2: neither back-touch toggle may linger here
        shot("22b_settings_graphics2");
        for (const auto& b : ui.buttons())
            require(!(b.act == GameUi::Act::Setting && (b.arg == 277 || b.arg == 280 || b.arg == 282)),
                    "no back touch option on Graphics page 2");
        ui.subSettings_ = 0;
        shot("22_settings_back_touch");
        ui.doAction(s, in, GameUi::Act::Setting, 277, o3);
        require(!cfg.companionKeys && o3.configChanged, "the option toggles the setting");
#endif
    }
    {   // Modal panels own the tab bar, and pad focus lands safe: a tab tap under a
        // confirm / invite / roll / trade / loot / book / keyboard / binder / death /
        // tooltip / wardrobe is ignored (never a switch underneath, never an implicit
        // cancel), a fresh focus lands on No / Decline / Pass instead of the Yes /
        // Accept / Need geometry draws first, and a focused button vanishing within
        // the page re-lands safe with that frame's press eaten instead of snapping
        // to the nearest (destructive) neighbour.
        in.pad = nullptr;
        in.compKeys = nullptr;
        in.offline = true;
        auto focused = [&] { return ui.hit(ui.focusX(), ui.focusY()); };
        auto landSafe = [&](GameUi::Act act, int arg, const char* what) {
            ui.setFocus(false);
            ui.setFocus(true);
            const auto* b = focused();
            require(b && b->act == act && b->arg == arg, what);
            ui.setFocus(false);
        };
        auto tabIgnored = [&](GameUi::Panel p, const char* what) {
            require(ui.panel(s) == p, what);
            const GameUi::Tab before = ui.tab();
            GameUi::Output to;
            ui.doAction(s, in, GameUi::Act::Tab,
                        (int)(before == GameUi::Tab::Map ? GameUi::Tab::Bags : GameUi::Tab::Map), to);
            require(ui.tab() == before && ui.panel(s) == p, what);
        };
        auto vanish = [&](GameUi::Act act, int arg) {   // focus it, then it disappears within the page
            for (size_t i = 0; i < ui.buttons_.size(); ++i)
                if (ui.buttons_[i].act == act && ui.buttons_[i].arg == arg) {
                    ui.focusX_ = ui.buttons_[i].cx();
                    ui.focusY_ = ui.buttons_[i].cy();
                    ui.buttons_.erase(ui.buttons_.begin() + (long)i);
                    return;
                }
            require(false, "button to vanish is drawn");
        };
        ui.setFocus(false);
        ui.open_ = GameUi::Panel::Tabs;
        ui.card_ = ui.phrases_ = ui.bindArmed_ = false;
        s.groupInviteFrom.clear();
        s.guildInviteFrom.clear();
        s.lootRolls.clear();
        s.trade = TradeState();
        s.lootWindow = LootWindow();
        s.book = GameSession::BookWindow();
        s.binderConfirm = 0;
        s.wardrobe.npc = 0;
        s.wardrobe.loaded = false;
        ui.kb_.on = false;
        s.resurrectOffer = ResurrectOffer();
        s.spiritHealerConfirm = 0;
        s.objects.find(selfGuid)->fields[UF::UNIT_HEALTH] = 100;
        ui.setTab(GameUi::Tab::Bags);
        {   // positive controls: a plain tab tap switches, and an NPC window closes for it
            GameUi::Output to;
            ui.doAction(s, in, GameUi::Act::Tab, (int)GameUi::Tab::Map, to);
            require(ui.tab() == GameUi::Tab::Map, "tab tap switches with nothing modal up");
            ui.setTab(GameUi::Tab::Bags);
            s.gossip.open = true;
            s.gossip.npc = 0x555;
            shot("40_modal_gossip");
            require(ui.panel(s) == GameUi::Panel::Gossip, "gossip window up");
            ui.doAction(s, in, GameUi::Act::Tab, (int)GameUi::Tab::Map, to);
            require(!s.gossip.open && ui.tab() == GameUi::Tab::Map, "tab tap closes an NPC window and opens the tab");
            ui.setTab(GameUi::Tab::Bags);
        }
        ui.confirm("Destroy it?", GameUi::Act::Destroy, 0);
        shot("40_modal_confirm");
        tabIgnored(GameUi::Panel::Confirm, "tab tap ignored under a confirm");
        landSafe(GameUi::Act::ConfirmNo, 0, "confirm focus lands on No, not Yes");
        ui.setFocus(true);
        vanish(GameUi::Act::ConfirmYes, 0);
        require(!ui.focusSnap(), "vanished Yes: that frame's press aims nowhere");
        require(focused() && focused()->act == GameUi::Act::ConfirmNo, "vanished Yes: focus re-lands on No");
        require(ui.focusSnap(), "re-landed focus is valid again");
        ui.setFocus(false);
        { GameUi::Output to; ui.doAction(s, in, GameUi::Act::ConfirmNo, 0, to); }
        s.groupInviteFrom = "Alice";
        shot("40_modal_invite");
        tabIgnored(GameUi::Panel::Invite, "tab tap ignored under an invite");
        landSafe(GameUi::Act::InviteNo, 0, "invite focus lands on Decline, not Accept");
        s.groupInviteFrom.clear();
        {
            LootRoll r;
            r.looted = 0x123;
            r.itemId = 9101;
            r.startMs = in.nowMs;
            s.lootRolls = {r};
        }
        shot("40_modal_roll");
        tabIgnored(GameUi::Panel::Roll, "tab tap ignored under a loot roll");
        landSafe(GameUi::Act::RollVote, kRollPass, "roll focus lands on Pass, not Need");
        ui.setFocus(true);
        vanish(GameUi::Act::RollVote, kRollNeed);   // Greed is the nearest neighbour
        require(!ui.focusSnap(), "vanished Need: that frame's press aims nowhere");
        require(focused() && focused()->act == GameUi::Act::RollVote && focused()->arg == kRollPass,
                "vanished Need: focus re-lands on Pass, not the nearest Greed");
        ui.setFocus(false);
        s.lootRolls.clear();
        s.trade.phase = TradeState::Phase::Asked;
        s.trade.with = 0xB01;
        shot("40_modal_trade_asked");
        tabIgnored(GameUi::Panel::Trade, "tab tap ignored under a trade request");
        landSafe(GameUi::Act::TradeAnswer, 0, "trade request focus lands on Decline, not Accept");
        s.trade.phase = TradeState::Phase::Open;
        shot("40_modal_trade_open");
        tabIgnored(GameUi::Panel::Trade, "tab tap ignored under an open trade");
        s.trade = TradeState();
        s.lootWindow.open = true;
        s.lootWindow.guid = 0x999;
        s.lootWindow.money = 123;
        s.lootWindow.items = {{0, 9103, 1}};
        shot("40_modal_loot");
        tabIgnored(GameUi::Panel::Loot, "tab tap ignored under loot");
        s.lootWindow = LootWindow();
        s.book.open = true;
        s.book.title = "A letter";
        s.book.page = 0;
        shot("40_modal_book");
        tabIgnored(GameUi::Panel::Book, "tab tap ignored under a book");
        s.book = GameSession::BookWindow();
        ui.kb_.on = true;
        ui.kb_.hint = "Name";
        ui.kb_.text.clear();
        shot("40_modal_keyboard");
        tabIgnored(GameUi::Panel::Keyboard, "tab tap ignored under the keyboard");
        ui.kb_.on = false;
        s.binderConfirm = 0x123;
        shot("40_modal_binder");
        tabIgnored(GameUi::Panel::Binder, "tab tap ignored under the binder question");
        landSafe(GameUi::Act::BinderNo, 0, "binder focus lands on No, not Yes");
        s.binderConfirm = 0;
        ui.setTab(GameUi::Tab::Combat);
        s.objects.find(selfGuid)->fields[UF::UNIT_HEALTH] = 0;
        shot("40_modal_death");
        tabIgnored(GameUi::Panel::Death, "tab tap ignored on the death page");
        s.resurrectOffer = ResurrectOffer{true, 0xB01, "Thrall", false};
        shot("40_modal_death_offer");
        landSafe(GameUi::Act::ResDecline, 0, "resurrection focus lands on Decline, not Accept");
        s.resurrectOffer = ResurrectOffer();
        s.objects.find(selfGuid)->fields[UF::UNIT_HEALTH] = 100;
        ui.setTab(GameUi::Tab::Bags);
        ui.open_ = GameUi::Panel::ItemInfo;
        ui.infoEntry_ = 9101;
        ui.infoItem_ = InvItem();
        ui.infoReturn_ = GameUi::Panel::Tabs;
        shot("40_modal_item_info");
        tabIgnored(GameUi::Panel::ItemInfo, "tab tap ignored under an item tooltip");
        ui.open_ = GameUi::Panel::SpellInfo;
        ui.infoSpell_ = 133;
        shot("40_modal_spell_info");
        tabIgnored(GameUi::Panel::SpellInfo, "tab tap ignored under a spell tooltip");
        ui.open_ = GameUi::Panel::Tabs;
        s.wardrobe.npc = 0x777;
        shot("40_modal_wardrobe");
        tabIgnored(GameUi::Panel::Wardrobe, "tab tap ignored under the wardrobe");
        s.wardrobe.npc = 0;
        {   // Square cover-first, as Circle has it: a card / drag over an invite
            // answers nothing under it; the next Square reaches the invite.
            PadOut square; square.interact = true;
            in.pad = &square;
            s.groupInviteFrom = "Alice";
            ui.card_ = true;
            ui.update(s, in, true);
            require(!ui.card_ && s.groupInviteFrom == "Alice",
                    "Square under a card closes the card, accepts no invite");
            ui.drag_.active = true; ui.drag_.kind = 2; ui.drag_.id = 9101;
            ui.update(s, in, true);
            require(!ui.drag_.active && s.groupInviteFrom == "Alice",
                    "Square under a drag cancels the drag, accepts no invite");
            ui.update(s, in, true);
            require(s.groupInviteFrom.empty(), "Square once uncovered accepts the invite");
            in.pad = nullptr;
        }
        {   // Old 3DS B declines whichever invite question is up: guild and duel
            // too, not only the group invite.
            cfg.scheme = PadScheme::Old3DS;
            PadOut bee; bee.jump = true;
            in.pad = &bee;
            s.guildInviteFrom = "Alice";
            s.guildInviteName = "Guild";
            ui.update(s, in, true);
            require(s.guildInviteFrom.empty() && s.guildInviteName.empty(),
                    "Old 3DS B declines a guild invite");
            s.duel.arbiter = 0xD01; s.duel.opponent = 0xB01; s.duel.challenged = true;
            ui.update(s, in, true);
            require(!s.duel.challenged && !s.duel.asked, "Old 3DS B declines a duel");
            s.duel.arbiter = 0xD01; s.duel.asked = true;
            ui.update(s, in, true);
            require(!s.duel.asked, "Old 3DS B cancels an asked duel");
            s.duel = GameSession::DuelState();
            in.pad = nullptr;
            cfg.scheme = PadScheme::New3DS;
        }
        // Settings: the current sub-tab is the landing, a vanished row re-lands there
        // (not on the neighbouring setting a Cross would flip), and a zero volume
        // reads muted in every language.
        ui.setTab(GameUi::Tab::Settings);
        ui.subSettings_ = 1;   // Audio
        cfg.musicVol = cfg.sfxVol = cfg.ambVol = 0;
        shot("40_settings_audio_muted");
        landSafe(GameUi::Act::SubView, 1, "Settings focus lands on the Audio sub-tab, not Controls");
        ui.setFocus(true);
        vanish(GameUi::Act::Setting, 141);   // music volume +
        require(!ui.focusSnap(), "vanished setting: that frame's press aims nowhere");
        require(focused() && focused()->act == GameUi::Act::SubView && focused()->arg == 1,
                "vanished setting: focus re-lands on the current sub-tab, not the nearest row");
        require(ui.focusSnap(), "re-landed settings focus is valid again");
        ui.setFocus(false);
        const struct { int lang; const char* file; const char* word; } kMuted[] = {
            {0, "", "muted"}, {1, "", "без звука"}, {2, "data/lang_esES.txt", "silencio"},
            {3, "data/lang_deDE.txt", "stumm"}, {4, "data/lang_frFR.txt", "muet"},
            {5, "data/lang_ptBR.txt", "mudo"},
        };
        for (const auto& m : kMuted) {
            cfg.lang = m.lang;   // draw() re-applies cfg.lang every frame
            ::ui::setLanguage(m.lang);
            ::ui::loadLanguageTable(m.file);   // after setLanguage: it clears the table first
            require(std::string(::ui::tr("muted", "без звука")) == m.word, "zero volume reads muted in this language");
            char nm[40];
            snprintf(nm, sizeof nm, "40_settings_audio_muted_%d", m.lang);
            shot(nm);
        }
        cfg.lang = 0;
        ::ui::setLanguage(0);
        ::ui::loadLanguageTable("");
        cfg.musicVol = cfg.sfxVol = cfg.ambVol = 5;
        ui.subSettings_ = 0;
        ui.setTab(GameUi::Tab::Bags);
    }
    {   // Hidden picks, shown prices, action stamps and stepper limits: a page
        // turn or filter must not leave an action button aimed at a pick it hid;
        // the auction deposit and a COD price show before paying (greyed when the
        // purse cannot); wardrobe / companion actions carry their identity; a
        // pager or stepper at its limit is not tappable.
        GameUi::Output to;
        auto btnOf = [&](GameUi::Act act, int arg = 0) -> const GameUi::Button* {
            for (const auto& b : ui.buttons()) if (b.act == act && b.arg == arg) return &b;
            return nullptr;
        };
        WorldObject* me = s.objects.find(selfGuid);
        const uint32_t purse = me->fields[UF::PLAYER_FIELD_COINAGE];
        // paging / filtering clears the hidden pick
        s.taxi.open = true; s.taxi.npc = 0x7A21; ui.taxiSel_ = 5; ui.page_ = 0;
        ui.doAction(s, in, GameUi::Act::PageNext, 0, to);
        require(ui.taxiSel_ == -1, "taxi page turn clears the hidden destination");
        s.taxi.open = false; s.taxi.npc = 0;
        s.trade.phase = TradeState::Phase::Open; s.trade.with = 0xB01; ui.tradeSel_ = 0; ui.page_ = 0;
        ui.doAction(s, in, GameUi::Act::PageNext, 0, to);
        require(ui.tradeSel_ == -1, "trade page turn clears the hidden offer pick");
        s.trade.phase = TradeState::Phase::None; s.trade.with = 0;
        s.auction.open = true; s.auction.npc = 0xA11; s.auction.house = 1;
        ui.auctionMode_ = 1; ui.auctionSel_ = 0; ui.auctionSellItem_ = 0; ui.page_ = 0;
        ui.doAction(s, in, GameUi::Act::PageNext, 0, to);
        require(ui.auctionSel_ == -1 && ui.auctionSellItem_ == -1, "auction page turn clears the hidden picks");
        s.trainer.open = true; s.trainer.npc = 0x7A11; ui.trainerSel_ = 0;
        ui.doAction(s, in, GameUi::Act::TrainerFilter, 0, to);
        require(ui.trainerSel_ == -1, "trainer filter clears the pick it may hide");
        s.trainer.open = false; s.trainer.npc = 0;
        // my auctions: Cancel is stamped, and its question names the lot
        AuctionItem own; own.id = 9100; own.item = 9106; own.count = 12; own.startBid = 1000;
        s.auction.owned = {own}; ui.auctionMode_ = 1; ui.auctionSel_ = 0; ui.page_ = 0;
        shot("41_my_auctions");
        require(btnOf(GameUi::Act::AuctionCancel, 0) && btnOf(GameUi::Act::AuctionCancel, 0)->guid != 0,
                "Cancel auction carries the lot it cancels");
        ui.doAction(s, in, GameUi::Act::AuctionCancel, 0, to);
        require(ui.confirmText_.find("Silk Cloth") != std::string::npos &&
                ui.confirmText_.find("x12") != std::string::npos &&
                ui.confirmText_.find("deposit") != std::string::npos,
                "cancel question names the lot, its count and the lost deposit");
        ui.doAction(s, in, GameUi::Act::ConfirmNo, 0, to);
        s.auction.owned.clear();
        // create: the deposit shows, and Create greys when the purse cannot pay it
        // (silk x12 at a 1s vendor price, 8 h at a faction house: 100*12*4*5% = 240)
        s.items_[9106].sellPrice = 100;
        int sellIdx = -1;
        const std::vector<InvItem> sell = ui.sellable(s);
        for (int i = 0; i < (int)sell.size(); ++i) if (sell[(size_t)i].entry == 9106) sellIdx = i;
        require(sellIdx >= 0, "silk is sellable in the fixture");
        ui.auctionMode_ = 2; ui.auctionSellItem_ = sellIdx; ui.auctionBid_ = 1000; ui.auctionBuyout_ = 0;
        ui.auctionHours_ = 1; ui.page_ = sellIdx / 14;
        me->fields[UF::PLAYER_FIELD_COINAGE] = 100;   // under the 240 deposit
        shot("41_auction_deposit_broke");
        require(!btnOf(GameUi::Act::AuctionSell), "Create greyed when the deposit is unaffordable");
        me->fields[UF::PLAYER_FIELD_COINAGE] = 100000;
        shot("41_auction_deposit");
        const GameUi::Button* create = btnOf(GameUi::Act::AuctionSell);
        require(create && create->guid != 0, "Create live and stamped when the deposit is affordable");
        const uint64_t createStamp = create->guid;
        ui.auctionHours_ = 2;   // 24 h: a bigger deposit is a different Create
        shot("41_auction_deposit_24h");
        require(btnOf(GameUi::Act::AuctionSell) && btnOf(GameUi::Act::AuctionSell)->guid != createStamp,
                "Create's stamp follows the deposit");
        ui.auctionHours_ = 1; ui.auctionSellItem_ = -1; ui.auctionBid_ = 0;
        s.auction.open = false; s.auction.npc = 0; s.items_[9106].sellPrice = 0;
        // COD: Take item shows its price and greys when unaffordable
        MailEntry cod; cod.id = 77; cod.item = 9102; cod.itemCount = 1; cod.cod = 5000;
        s.mail.open = true; s.mail.box = 0xB0B; s.mail.mails = {cod};
        ui.mailSel_ = 0; ui.mailView_ = 1;
        me->fields[UF::PLAYER_FIELD_COINAGE] = 100;
        shot("41_mail_cod_broke");
        require(!btnOf(GameUi::Act::MailTakeItem), "COD Take item greyed when unaffordable");
        me->fields[UF::PLAYER_FIELD_COINAGE] = 100000;
        shot("41_mail_cod");
        const GameUi::Button* take = btnOf(GameUi::Act::MailTakeItem);
        require(take && take->guid != 0, "COD Take item live and stamped at its price");
        const uint64_t takeStamp = take->guid;
        s.mail.mails[0].cod = 6000;
        shot("41_mail_cod_dearer");
        require(btnOf(GameUi::Act::MailTakeItem) && btnOf(GameUi::Act::MailTakeItem)->guid != takeStamp,
                "COD Take item's stamp follows the price");
        s.mail.open = false; s.mail.box = 0; s.mail.mails.clear(); ui.mailSel_ = -1; ui.mailView_ = 0;
        // wardrobe: Save / Apply grey when unaffordable, and carry the outfit
        s.items_[9101].buyPrice = 10000;
        s.wardrobe.loaded = true; s.wardrobe.npc = 0x777; s.wardrobe.nearNpc = true;
        WardrobeView::Target wt; wt.guid = selfGuid; wt.name = "Testone"; wt.active = true;
        s.wardrobe.targets = {wt}; s.wardrobe.items = {9101};
        ui.lookTarget_ = selfGuid; ui.lookPreset_ = 0; ui.lookDraft_.fill(0); ui.lookDraft_[4] = 9101;
        s.wardrobe.used = 1; s.wardrobe.outfits[0] = ui.lookDraft_;
        me->fields[UF::PLAYER_FIELD_COINAGE] = 100;
        shot("41_wardrobe_broke");
        require(!btnOf(GameUi::Act::LookSave) && !btnOf(GameUi::Act::LookApply),
                "wardrobe Save / Apply greyed when unaffordable");
        require(btnOf(GameUi::Act::LookClear) && btnOf(GameUi::Act::LookClear)->guid != 0,
                "wardrobe Real gear stays live and stamped");
        me->fields[UF::PLAYER_FIELD_COINAGE] = 100000;
        shot("41_wardrobe");
        require(btnOf(GameUi::Act::LookSave) && btnOf(GameUi::Act::LookSave)->guid != 0 &&
                btnOf(GameUi::Act::LookApply) && btnOf(GameUi::Act::LookApply)->guid != 0 &&
                btnOf(GameUi::Act::LookSave)->guid != btnOf(GameUi::Act::LookApply)->guid,
                "wardrobe Save / Apply live, stamped, and told apart");
        const uint64_t saveStamp = btnOf(GameUi::Act::LookSave)->guid;
        ui.lookDraft_[4] = 9102;
        shot("41_wardrobe_draft");
        require(btnOf(GameUi::Act::LookSave) && btnOf(GameUi::Act::LookSave)->guid != saveStamp,
                "wardrobe Save's stamp follows the draft");
        s.wardrobe = WardrobeView(); ui.lookDraft_.fill(0); ui.lookTarget_ = 0;
        s.items_[9101].buyPrice = 0;
        // companion gear actions carry the companion and slot; give stepper limits
        ui.setTab(GameUi::Tab::Social); ui.subSocial_ = 5; ui.compPage_ = 3;
        s.companionGear.guid = 0xB01; ui.compGearGuid_ = 0xB01;
        ui.compGearView_ = 0; ui.compGearSlot_ = 15; ui.compGearSel_ = -1; ui.compGiveOpen_ = false;
        shot("41_companion_actions");
        require(btnOf(GameUi::Act::CompGearAuto) && btnOf(GameUi::Act::CompGearAuto)->guid != 0 &&
                btnOf(GameUi::Act::CompGearLock) && btnOf(GameUi::Act::CompGearLock)->guid != 0,
                "companion AutoGear / Lock carry their identity");
        const uint64_t lockStamp = btnOf(GameUi::Act::CompGearLock)->guid;
        ui.compGearSlot_ = 16;
        shot("41_companion_lock_slot");
        require(btnOf(GameUi::Act::CompGearLock) && btnOf(GameUi::Act::CompGearLock)->guid != lockStamp,
                "companion Lock's stamp follows the slot");
        int giveSel = -1;
        for (const InvItem& it : s.inventory()) if (it.entry == 9106) giveSel = (it.bag << 8) | it.slot;
        require(giveSel >= 0, "silk in the bags for the give window");
        ui.compGiveOpen_ = true; ui.compGiveSel_ = giveSel; ui.compGivePage_ = 0; ui.compGiveQty_ = 1;
        shot("41_comp_give_min");
        require(!btnOf(GameUi::Act::CompGiveQty, -1) && btnOf(GameUi::Act::CompGiveQty, 1),
                "give quantity: minus greyed at one, plus live");
        require(!btnOf(GameUi::Act::CompGivePage, -1) && !btnOf(GameUi::Act::CompGivePage, 1),
                "give pager greyed on its only page");
        const GameUi::Button* give = btnOf(GameUi::Act::CompGiveGo);
        require(give && give->guid != 0, "Transfer carries the companion, stack and count");
        const uint64_t giveStamp = give->guid;
        ui.compGiveQty_ = 12;   // the whole stack
        shot("41_comp_give_max");
        require(btnOf(GameUi::Act::CompGiveQty, -1) && !btnOf(GameUi::Act::CompGiveQty, 1),
                "give quantity: plus greyed at the stack, minus live");
        require(btnOf(GameUi::Act::CompGiveGo) && btnOf(GameUi::Act::CompGiveGo)->guid != giveStamp,
                "Transfer's stamp follows the quantity");
        ui.compGiveOpen_ = false; ui.compGiveSel_ = -1; ui.compGiveQty_ = 1;
        // volume steppers grey at their limits (Audio page)
        ui.setTab(GameUi::Tab::Settings); ui.subSettings_ = 1;
        cfg.musicVol = 0; cfg.sfxVol = 10; cfg.ambVol = 5;
        shot("41_volume_limits");
        auto setting = [&](int arg) { return btnOf(GameUi::Act::Setting, arg) != nullptr; };
        require(!setting(140) && setting(141) && setting(150) && !setting(151) && setting(160) && setting(161),
                "volume steppers greyed at 0 and 10, live between");
        cfg.musicVol = cfg.sfxVol = cfg.ambVol = 5;
        // binder / duel identity in the page signature; phrase destination stamp
        s.binderConfirm = 0x111;
        const uint64_t binderSig = ui.pageSignature(s, false);
        shot("41_binder");
        require(btnOf(GameUi::Act::BinderYes) && btnOf(GameUi::Act::BinderYes)->guid == 0x111 &&
                btnOf(GameUi::Act::BinderNo) && btnOf(GameUi::Act::BinderNo)->guid == 0x111,
                "binder Yes / No carry the innkeeper");
        s.binderConfirm = 0x222;
        require(ui.pageSignature(s, false) != binderSig, "another innkeeper is another binder page");
        s.binderConfirm = 0;
        s.duel.arbiter = 0xD01; s.duel.opponent = 0xB01; s.duel.opponentName = "Thrall";
        s.duel.challenged = true; s.duel.asked = false;
        const uint64_t duelSig = ui.pageSignature(s, false);
        s.duel.challenged = false; s.duel.asked = true;
        require(ui.pageSignature(s, false) != duelSig, "challenged and asked duels are different pages");
        s.duel = GameSession::DuelState();
        ui.setTab(GameUi::Tab::Chat); ui.phrases_ = true; ui.phrasePage_ = 0; ui.chatDest_ = "s";
        shot("41_phrases_say");
        const GameUi::Button* phrase = btnOf(GameUi::Act::PhrasePick, 0);
        require(phrase && phrase->guid != 0, "a phrase carries its destination");
        const uint64_t phraseStamp = phrase->guid;
        ui.chatDest_ = "y";
        shot("41_phrases_yell");
        require(btnOf(GameUi::Act::PhrasePick, 0) && btnOf(GameUi::Act::PhrasePick, 0)->guid != phraseStamp,
                "a phrase's stamp follows its destination");
        ui.phrasePage_ = 2; s.channels_ = {"General - City"};
        shot("41_channels");
        const GameUi::Button* chan = btnOf(GameUi::Act::ChannelSay, 1);
        require(chan && chan->guid != 0, "a channel button carries its channel");
        const uint64_t chanStamp = chan->guid;
        s.channels_ = {"Trade - City"};
        shot("41_channels_changed");
        require(btnOf(GameUi::Act::ChannelSay, 1) && btnOf(GameUi::Act::ChannelSay, 1)->guid != chanStamp,
                "a channel button's stamp follows the channel in its slot");
        s.channels_.clear(); ui.phrasePage_ = 0;
        ui.phrases_ = false; ui.chatDest_ = "s";
        me->fields[UF::PLAYER_FIELD_COINAGE] = purse;
        ui.page_ = 0;
    }
    require(!gameUiHandleLocalCommand(".not-a-command"), "unrelated dot commands remain server commands");
    require(gameUiHandleLocalCommand(".clearhud"), ".clearhud is consumed locally");
    require(gameUiTakeClearHud(), ".clearhud raises one hide request");
    require(!gameUiTakeClearHud(), "the hide request is one-shot");
    return 0;
}

#include <cstdarg>
namespace perf { void event(const char*, ...) {} }
