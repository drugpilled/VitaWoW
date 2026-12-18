// The auction house catalog (docs/AUCTION_HOUSE_DESIGN.md sections 3, 4, 7): which items a generated market can list,
// what each is worth, how often it appears, how much it swings and in what stacks. Built outside the Vita from the world
// pack and the historical price table (ah_scan_prices.py), written as the AHC1 section by add_ah_catalog.py:
//   g++ -std=c++20 -O1 -Inet tools/offline_data/build_ah_catalog.cpp net/*.cpp net/offline/*.cpp -lz -o /tmp/build_ah_catalog
//   /tmp/build_ah_catalog data/offline_ek.w3do tools/offline_data/ah_prices_classic.csv /tmp/ahc1.bin
//
// AHC1: u32 version (1), u32 n, n x {u32 item, u32 unit price (copper), u32 weight (listings per 1000 scans),
//        u8 volatility (+-%), u8 item class, u8 stack1, u8 stack2, u8 flags (1 historical price)}
#include "offline/offline_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <unordered_set>

using namespace w3n::offline;

namespace {

struct Hist { uint32_t price = 0, scans = 0; double listings = 0; uint32_t stack1 = 0, stack2 = 0; };

// +-% by the baseline unit price (section 4's provisional tiers: under 1s 50, 10s 35, 1g 25, 10g 15, 100g 10, above 5),
// continuous: linear in log10(price) between the tiers' midpoints
uint8_t volatilityOf(uint32_t copper) {
    static const double kAt[][2] = {{50, 50}, {500, 35}, {5000, 25}, {50000, 15}, {500000, 10}, {5000000, 5}};
    const double lp = std::log10(std::max<uint32_t>(copper, 1));
    if (lp <= std::log10(kAt[0][0])) return 50;
    for (int i = 1; i < 6; ++i) {
        const double a = std::log10(kAt[i - 1][0]), b = std::log10(kAt[i][0]);
        if (lp <= b) return (uint8_t)std::lround(kAt[i - 1][1] + (kAt[i][1] - kAt[i - 1][1]) * (lp - a) / (b - a));
    }
    return 5;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) { fprintf(stderr, "usage: build_ah_catalog <pack> <prices.csv> <out.bin>\n"); return 2; }
    WorldData data; std::string err;
    if (!loadWorldData(argv[1], data, err)) { fprintf(stderr, "load: %s\n", err.c_str()); return 1; }
    std::map<uint32_t, Hist> hist;
    {
        std::ifstream f(argv[2]);
        std::string line;
        std::getline(f, line);
        while (std::getline(f, line)) {
            std::stringstream s(line);
            std::string c[7];
            for (auto& x : c) std::getline(s, x, ',');
            Hist h;
            h.price = (uint32_t)std::stoul(c[1]); h.scans = (uint32_t)std::stoul(c[2]); h.listings = std::stod(c[3]);
            h.stack1 = (uint32_t)std::stoul(c[5]); h.stack2 = (uint32_t)std::stoul(c[6]);
            hist[(uint32_t)std::stoul(c[0])] = h;
        }
    }
    // legitimate acquisition: a drop (creatures, chests, skinning, fishing, pickpocketing, containers, disenchanting), a
    // vendor, a quest reward or a spell that makes it (professions)
    std::unordered_set<uint32_t> sources;
    auto addLoot = [&](const std::vector<LootItem>& v) { for (const LootItem& l : v) sources.insert(l.item); };
    for (const LootTable& t : data.loot) addLoot(t.items);
    for (const auto& kv : data.goLoot) addLoot(kv.second.items);
    for (const auto* m : {&data.skinLoot, &data.fishLoot, &data.pickLoot, &data.itemLoot, &data.disenchantLoot})
        for (const auto& kv : *m) addLoot(kv.second);
    // an unlimited vendor's goods (section 9, vendor arbitrage): never worth more on the auction house than a vendor asks
    // (the best reputation discount, 20 %, taken off), or buying them to list them would be a guaranteed profit
    std::unordered_map<uint32_t, double> vendorUnit;
    for (const auto& kv : data.vendors)
        for (const VendorGoods& g : kv.second) {
            sources.insert(g.item);
            const ItemTemplate* t = data.item(g.item);
            if (g.maxCount || !t || !t->buyPrice) continue;
            const double unit = 0.8 * t->buyPrice / std::max<uint16_t>(1, g.buyCount);
            auto it = vendorUnit.find(g.item);
            if (it == vendorUnit.end() || unit < it->second) vendorUnit[g.item] = unit;
        }
    for (const QuestDef& q : data.quests) {
        for (uint32_t i : q.rewardItems) if (i) sources.insert(i);
        for (uint32_t i : q.choiceItem) if (i) sources.insert(i);
    }
    for (const SpellInfo& s : data.spellInfos)
        for (int k = 0; k < 3; ++k) if (s.effect[k] == 24 && s.itemType[k]) sources.insert(s.itemType[k]);

    // fallback prices: the median ratio of historical price to vendor sell price by item class and quality
    std::map<std::pair<uint32_t, uint32_t>, std::vector<double>> ratios;
    for (const auto& kv : hist) {
        const ItemTemplate* t = data.item(kv.first);
        if (t && t->sellPrice && kv.second.scans >= 5) ratios[{t->cls, t->quality}].push_back((double)kv.second.price / t->sellPrice);
    }
    std::map<std::pair<uint32_t, uint32_t>, double> ratioOf;
    for (auto& kv : ratios) { auto& v = kv.second; std::sort(v.begin(), v.end()); ratioOf[kv.first] = v[v.size() / 2]; }
    auto fallbackRatio = [&](uint32_t cls, uint32_t q) {
        // (items the realm never listed are mostly the less wanted ones: the observed ratio, capped by quality)
        static const double kCap[] = {1.5, 3.0, 6.0, 15.0, 25.0};
        const double cap = kCap[std::min<uint32_t>(q, 4)];
        auto it = ratioOf.find({cls, q});
        if (it != ratioOf.end() && ratios[{cls, q}].size() >= 8) return std::min(it->second, cap);
        return cap;
    };

    struct Row { uint32_t item, price, weight; uint8_t vol, cls, s1, s2, flags; };
    std::vector<Row> rows;
    uint32_t nHist = 0, nFallback = 0, skipped = 0, nVendorCapped = 0;
    for (const ItemTemplate& t : data.items) {
        const ItemStats* is = data.itemStat(t.entry);
        // section 3: no bind on pickup / quest items, conjured items (ITEM_FLAG_CONJURED 0x2), poor or legendary-plus
        // quality, money, keys; quest-class items only when they were traded (reputation turn-ins); nothing without a way to get it
        if (is && (is->bonding == 1 || is->bonding == 4)) continue;
        if (is && (is->flags & 0x2u)) continue;
        if (t.quality > 5 || t.cls == 10 || t.cls == 13) continue;
        if (t.name.empty() || t.name.find("TEST") != std::string::npos || t.name.find("Test ") == 0 || t.name.find("Deprecated") != std::string::npos
            || t.name.find("Monster -") == 0 || t.name.find("OLD") == 0 || t.name.find("[PH]") != std::string::npos) continue;
        auto h = hist.find(t.entry);
        const bool historical = h != hist.end() && h->second.scans >= 2;
        if (!historical && (!sources.count(t.entry) || t.cls == 12 || t.quality == 0 || t.quality >= 5)) { ++skipped; continue; }
        Row r{t.entry, 0, 0, 0, (uint8_t)t.cls, 1, 0, 0};
        const uint32_t maxStack = std::max<uint32_t>(1, t.maxStack);
        if (historical) {
            r.price = h->second.price;
            // availability: listings seen per scan, compressed a little so a market is not only cloth and herbs
            r.weight = (uint32_t)std::max(1.0, std::round(std::pow(h->second.listings * 1000.0, 0.85)));
            r.s1 = (uint8_t)std::clamp<uint32_t>(h->second.stack1 ? h->second.stack1 : 1, 1, std::min<uint32_t>(maxStack, 255));
            r.s2 = (uint8_t)std::min<uint32_t>(h->second.stack2, std::min<uint32_t>(maxStack, 255));
            r.flags = 1;
            ++nHist;
        } else {
            if (!t.sellPrice) { ++skipped; continue; }   // (nothing to estimate from)
            r.price = (uint32_t)std::min(4.0e9, std::round(t.sellPrice * fallbackRatio(t.cls, t.quality)));
            // never seen on the historical auction house: occasional, rarer by quality
            static const uint32_t kQ[] = {0, 60, 30, 10, 2};
            r.weight = kQ[std::min<uint32_t>(t.quality, 4)];
            if (t.quality == 1 && (t.cls == 2 || t.cls == 4)) r.weight = 10;   // (plain white gear: seldom worth listing)
            r.s1 = (uint8_t)std::min<uint32_t>(maxStack, maxStack >= 20 ? 20 : maxStack >= 5 ? 5 : 1);
            r.s2 = maxStack > 1 ? 1 : 0;
            ++nFallback;
        }
        if (!r.price || !r.weight) continue;
        r.vol = volatilityOf(r.price);
        if (auto v = vendorUnit.find(t.entry); v != vendorUnit.end() && r.price * (1.0 + r.vol / 100.0) > v->second) {
            r.vol = volatilityOf((uint32_t)v->second);
            r.price = (uint32_t)std::floor(v->second / (1.0 + r.vol / 100.0));   // (its highest roll: the vendor's price)
            ++nVendorCapped;
            if (!r.price) continue;
        }
        rows.push_back(r);
    }
    FILE* f = fopen(argv[3], "wb");
    if (!f) { perror(argv[3]); return 1; }
    auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
    auto u8 = [&](uint8_t v) { fwrite(&v, 1, 1, f); };
    u32(1);
    u32((uint32_t)rows.size());
    for (const Row& r : rows) { u32(r.item); u32(r.price); u32(r.weight); u8(r.vol); u8(r.cls); u8(r.s1); u8(r.s2); u8(r.flags); }
    fclose(f);
    printf("AHC1: %zu items (%u historical, %u estimated, %u capped at a vendor's price), %u without a source or value skipped\n",
           rows.size(), nHist, nFallback, nVendorCapped, skipped);
    return 0;
}
