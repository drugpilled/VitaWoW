// Draws the auction house window (browse with its filters and order, own auctions) with the PC rasteriser from a synthetic
// session, so it can be looked at without a console. Not a test: it writes PNGs.
//   auction_ui_render outdir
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
    const uint64_t selfGuid = 1;
    {
        WorldObject me;
        me.guid = selfGuid; me.type = ObjType::Player; me.self = true;
        me.fields.assign(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * kSlotBackpackEnd + 4, 0);
        s.objects.objs_[selfGuid] = me;
        s.objects.setSelf(selfGuid);
        s.self_ = selfGuid;
    }
    struct Row { uint32_t entry; const char* name; uint32_t q, inv, lvl, count, bid, buyout, leftMin; };
    const Row rows[] = {
        {9301, "Thornfang Dagger", 2, 13, 37, 1, 41000, 52000, 90}, {9302, "Staff of the Shade", 3, 17, 40, 1, 180000, 240000, 300},
        {9303, "Ironforge Breastplate", 2, 5, 38, 1, 61000, 0, 30}, {9304, "Runecloth", 1, 0, 0, 20, 12000, 14000, 120},
        {9305, "Blade of Eternal Night", 4, 21, 60, 1, 4200000, 5500000, 600}, {9306, "Silk Cloth", 1, 0, 0, 12, 2600, 3100, 45},
    };
    for (const Row& r : rows) {
        addItem(s, r.entry, r.name, r.q, r.inv, r.lvl);
        AuctionItem a; a.id = r.entry; a.item = r.entry; a.count = r.count; a.startBid = r.bid; a.buyout = r.buyout; a.timeLeftMs = r.leftMin * 60000u;
        s.auction.results.push_back(a);
    }
    s.auction.open = true; s.auction.npc = 0xF130000000001234ull; s.auction.house = 1; s.auction.total = 400;
    PadConfig cfg;
    ActionLayout bars;
    float pos[3] = {0, 0, 0};
    GameUi ui;
    GameUi::Input in{0, false, 0, 0, pos, 0.0f, 1000, "Testone", nullptr, &cfg, &bars};
    in.offline = true;
    auto shot = [&](const char* name) {
        in.nowMs += 300;
        ui.draw(s, in, 30.0f, 85);
        Canvas c(kTouchW * 4, kTouchH * 4);   // (the UI draws at four times the touch screen)
        c.draw(ui.screen());
        c.png(dir + "/ah_" + name + ".png");
        printf("wrote ah_%s.png\n", name);
    };
    shot("1_browse_all");
    // Weapons, daggers, rare or better, cheapest first
    ui.auctionCat_ = 1; ui.auctionSub_ = 13;
    s.auction.filterQuality = 3; s.auction.sort = 1;
    ui.auctionSel_ = 1;
    shot("2_weapons_dagger_blue_cheapest");
    // Armor, plate, epic, rarest; the filter labels cycle
    ui.auctionCat_ = 2; ui.auctionSub_ = 4; s.auction.filterQuality = 4; s.auction.sort = 3; ui.auctionSel_ = -1;
    shot("3_armor_plate_purple");
    // Trade goods (no type button), sorted by time left
    ui.auctionCat_ = 5; ui.auctionSub_ = 0; s.auction.filterQuality = 0xFFFFFFFFu; s.auction.sort = 5;
    shot("4_trade_time");
    return 0;
}

#include <cstdarg>
namespace perf { void event(const char*, ...) {} }
