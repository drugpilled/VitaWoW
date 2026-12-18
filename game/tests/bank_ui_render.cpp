// Draws the bank window (the bank's items, the bags', the six bag slots) with the PC rasteriser from a synthetic session,
// in English and Russian, so it can be looked at without a console. Not a test: it writes PNGs.
//   bank_ui_render outdir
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
#include "ui_style.hpp"
#undef private
#undef protected

void uiWriteFileAsync(const char* path, const std::string& data) {
    if (FILE* f = fopen(path, "wb")) { fwrite(data.data(), 1, data.size(), f); fclose(f); }
}

using namespace w3n;

static void addItem(GameSession& s, uint32_t entry, const char* name, uint32_t quality, uint32_t invType) {
    ItemInfo& i = s.items_[entry];
    i.entry = entry; i.name = name; i.quality = quality; i.inventoryType = invType; i.maxStack = invType ? 1 : 20;
}

static uint64_t g_next = 0x4000;
static uint64_t makeItem(GameSession& s, uint32_t entry, uint32_t count, uint16_t containerSlots = 0) {
    WorldObject o;
    o.guid = g_next++;
    o.type = containerSlots ? ObjType::Container : ObjType::Item;
    o.fields.assign(UF::CONTAINER_FIELD_SLOT_1 + 2u * 36 + 2, 0);
    o.fields[UF::OBJECT_ENTRY] = entry;
    o.fields[UF::ITEM_FIELD_STACK_COUNT] = count;
    if (containerSlots) o.fields[UF::CONTAINER_FIELD_NUM_SLOTS] = containerSlots;
    s.objects.objs_[o.guid] = o;
    return o.guid;
}

static void put(GameSession& s, uint16_t field, uint64_t g) {
    WorldObject& me = s.objects.objs_[1];
    me.fields[field] = (uint32_t)g; me.fields[field + 1] = (uint32_t)(g >> 32);
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    GameSession s;
    s.selfName = "Testone";
    {
        WorldObject me;
        me.guid = 1; me.type = ObjType::Player; me.self = true;
        me.fields.assign(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * kSlotBankBagEnd + 8, 0);
        me.fields[UF::PLAYER_BYTES_2] = 3u << 16;   // three bank bag slots bought
        s.objects.objs_[1] = me;
        s.objects.setSelf(1);
        s.self_ = 1;
    }
    const char* names[] = {"Linen Cloth", "Wool Cloth", "Silk Cloth", "Peacebloom", "Silverleaf", "Copper Ore", "Tin Ore",
                           "Thornfang Dagger", "Staff of the Shade", "Ironforge Breastplate", "Light Leather", "Rough Stone",
                           "Minor Healing Potion", "Hearthstone", "Blade of Eternal Night", "Runecloth", "Heavy Leather", "Mageweave Cloth"};
    for (uint32_t k = 0; k < 18; ++k) addItem(s, 9300 + k, names[k], k == 14 ? 4 : k >= 7 && k <= 9 ? 2 : 1, k >= 7 && k <= 9 ? 13 : 0);
    addItem(s, 9400, "Traveler's Backpack", 1, 18);
    addItem(s, 9401, "Cenarion Herb Bag", 2, 18);
    for (uint32_t k = 0; k < 18; ++k) put(s, (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * (kSlotBankFirst + k)), makeItem(s, 9300 + k, k < 7 ? 5 + 3 * k : 1));
    put(s, (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * kSlotBankBagFirst), makeItem(s, 9400, 1, 16));
    put(s, (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * (kSlotBankBagFirst + 1)), makeItem(s, 9401, 1, 12));
    for (uint32_t k = 0; k < 9; ++k) put(s, (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * (kSlotBackpackFirst + k)), makeItem(s, 9300 + k, 3 + k));
    put(s, (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * (kSlotBackpackFirst + 9)), makeItem(s, 9400, 1));
    s.bank.open = true; s.bank.npc = 0xF130000000001234ull;
    PadConfig cfg;
    ActionLayout bars;
    float pos[3] = {0, 0, 0};
    GameUi ui;
    GameUi::Input in{0, false, 0, 0, pos, 0.0f, 1000, "Testone", nullptr, &cfg, &bars};
    in.offline = true;
    auto shot = [&](const std::string& name) {
        in.nowMs += 300;
        ui.draw(s, in, 30.0f, 85);
        Canvas c(kTouchW * 4, kTouchH * 4);   // (the UI draws at four times the touch screen)
        c.draw(ui.screen());
        c.png(dir + "/bank_" + name + ".png");
        printf("wrote bank_%s.png\n", name.c_str());
    };
    for (int lang = 0; lang < 2; ++lang) {
        cfg.lang = lang;
        const std::string l = lang ? "ru_" : "en_";
        ui.bankMode_ = 0; ui.bankSel_ = -1; ui.bankBagSel_ = -1; ui.page_ = 0;
        shot(l + "1_bank");
        ui.bankSel_ = 2;
        shot(l + "2_bank_item_picked");
        ui.bankSel_ = -1; ui.bankBagSel_ = 0;
        shot(l + "3_bank_bag_picked");
        ui.bankBagSel_ = -1; ui.page_ = 1;
        shot(l + "4_bank_page2");
        ui.bankMode_ = 1; ui.page_ = 0; ui.bankSel_ = 9;
        shot(l + "5_bags_bag_picked");
    }
    return 0;
}

#include <cstdarg>
namespace perf { void event(const char*, ...) {} }
