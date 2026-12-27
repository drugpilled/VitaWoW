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
#include "ui_raster.hpp"
#undef private
#undef protected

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
        Canvas c(kTouchW, kTouchH);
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
    ui.subSettings_ = 1;
    shot("11_graphics");
    for (int arg : {240, 241, 242, 243}) require(!has(arg), "unsupported layout action visible");
    for (int arg : {70, 71, 72, 73, 140, 141}) require(has(arg), "supported graphics/audio control missing");
    require(cfg.scheme == PadScheme::New3DS && cfg.l2r2 == 2 && cfg.layout == 3, "supported configuration retained");
    ui.subSettings_ = 2;   // Interface: the NPC-names toggle must be fully visible and tappable
    shot("12_interface");
    {
        bool found = false;
        for (const auto& b : ui.buttons())
            if (b.act == GameUi::Act::Setting && b.arg == 279) {
                found = true;
                fprintf(stderr, "NPC names button: x=%d y=%d w=%d h=%d (nav button at y=%d)\n",
                        b.x, b.y, b.w, b.h, GameUi::kTabY - 20);
                require(b.x >= 0 && b.x + b.w <= kTouchW && b.y >= 0, "NPC names button on screen");
                require(b.y + b.h <= GameUi::kTabY - 20, "NPC names button clears the Navigation button");
            }
        require(found, "NPC names toggle is on the Interface page");
        require(has(274), "companion icons option still on the Interface page");
    }
    ui.doAction(s, in, GameUi::Act::Setting, 279, out);
    require(!cfg.npcNames && out.configChanged, "NPC names toggle works");
    ui.doAction(s, in, GameUi::Act::Setting, 279, out);
    require(cfg.npcNames, "NPC names toggle back on");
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
#endif
    {   // WoWVita: L2 / R2 (rear touchpad) companion keys - assigned on the Orders page while held, then used
        CompanionKeys keys;
        PadOut held;
        held.compSet = 1;
        in.pad = &held;
        in.compKeys = &keys;
        ui.setTab(GameUi::Tab::Social);
        ui.subSocial_ = 6;
        shot("20_orders_l2_held");
        GameUi::Output o;
        ui.compFilter_ = 2;   // "Who": healers
        ui.doAction(s, in, GameUi::Act::Companion, 4, o);   // Come, while L2 is held: picked, not sent
        require(ui.compBinding() && ui.companionSent_.empty(), "an order tapped under L2 waits for its button");
        shot("21_orders_l2_picked");
        ui.useCompanionKey(s, in, 0 * 8 + 1, o);           // L2 + D-pad right
        require(!ui.compBinding() && o.compKeysChanged, "the button took it");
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
        require(ui.compBinding(), "clear armed");
        ui.useCompanionKey(s, in, 1, o2);
        require(keys.at(1).empty() && o2.compKeysChanged, "the key was cleared");
        PadOut none;
        in.pad = &none;
        ui.companionSent_.clear();
        GameUi::Output o3;
        ui.doAction(s, in, GameUi::Act::Companion, 0, o3);   // no rear held: the order is sent at once
        require(!ui.compBinding() && ui.companionSent_ == ".z start", "without L2 / R2 the page sends as before");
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
        ui.subSettings_ = 5;   // Navigation: neither back-touch toggle may linger here
        shot("22b_settings_navigation");
        for (const auto& b : ui.buttons())
            require(!(b.act == GameUi::Act::Setting && (b.arg == 277 || b.arg == 280 || b.arg == 282)),
                    "no back touch option on the Navigation page");
        ui.subSettings_ = 0;
        shot("22_settings_back_touch");
        ui.doAction(s, in, GameUi::Act::Setting, 277, o3);
        require(!cfg.companionKeys && o3.configChanged, "the option toggles the setting");
#endif
    }
    require(!gameUiHandleLocalCommand(".not-a-command"), "unrelated dot commands remain server commands");
    require(gameUiHandleLocalCommand(".clearhud"), ".clearhud is consumed locally");
    require(gameUiTakeClearHud(), ".clearhud raises one hide request");
    require(!gameUiTakeClearHud(), "the hide request is one-shot");
    return 0;
}

#include <cstdarg>
namespace perf { void event(const char*, ...) {} }
