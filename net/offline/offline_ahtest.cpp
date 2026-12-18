// offline_ahtest.cpp - `.dbg ahtest`: the auction house market's acceptance checks (docs/AUCTION_HOUSE_DESIGN.md section 10 H)
// on isolated fixtures: a scratch save and the real market code (AhMarket). The player's inventory, money, auctions and
// save are never touched; the save round trip writes and deletes "<save>.ahtest". The host tests (ONLY_AH=1) run the same
// checks.
#include "offline_auction.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

namespace w3n {
namespace offline {

namespace {

std::string fmt(const char* f, double a = 0, double b = 0, double c = 0) {
    char buf[200];
    std::snprintf(buf, sizeof buf, f, a, b, c);
    return buf;
}

// a scratch save with one character and the market set up
std::unique_ptr<OfflineSaveData> fixture(uint64_t seed) {
    std::unique_ptr<OfflineSaveData> s(new OfflineSaveData());
    s->active = 0;
    s->rosterCount = 1;
    s->roster[0].used = true;
    AhMarket m;
    m.init(*s, seed, 2u * 3600000u);
    return s;
}

OfflineSaveData::Auction playerAuction(OfflineSaveData& s, uint32_t house, uint32_t item, uint32_t count, uint32_t bid, uint32_t buyout, uint32_t leftMs, uint16_t crafted = 0) {
    OfflineSaveData::Auction a;
    a.id = s.nextAuctionId++;
    a.house = (uint8_t)house; a.item = item; a.count = count; a.startBid = bid; a.buyout = buyout;
    a.deposit = 100; a.leftMs = leftMs; a.owner = 1; a.crafted = crafted;
    s.auctions.push_back(a);
    return a;
}

}  // namespace

void runAhSelfTest(const WorldData& d, const std::string& tmpPath, const std::function<void(bool, const std::string&)>& check) {
    // ---- the catalog (section 3, 4)
    check(!d.ahCatalog.empty() && d.ahWeightSum.size() == d.ahCatalog.size(), fmt("the catalog is loaded (%.0f items)", (double)d.ahCatalog.size()));
    if (d.ahCatalog.empty()) return;
    size_t bad = 0, historical = 0, volBad = 0;
    for (const auto& e : d.ahCatalog) {
        const ItemTemplate* t = d.item(e.item);
        const ItemStats* is = d.itemStat(e.item);
        if (!t || (is && (is->bonding == 1 || is->bonding == 4 || (is->flags & 0x2u))) || t->cls == 10 || t->cls == 13) ++bad;
        if (e.volatility < 5 || e.volatility > 50) ++volBad;
        historical += e.flags & 1;
    }
    check(!bad, fmt("no bind on pickup, quest-bound, conjured, money or key items listed (%.0f)", (double)bad));
    check(historical * 2 > d.ahCatalog.size(), fmt("most of the catalog has a historical price (%.0f of %.0f)", (double)historical, (double)d.ahCatalog.size()));
    check(!volBad, "every item swings by 5-50 %");
    {   // cheaper goods swing more (section 4)
        std::vector<const WorldData::AhCatalogEntry*> v;
        for (const auto& e : d.ahCatalog) v.push_back(&e);
        std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->price < b->price; });
        const double cheap = v[v.size() / 10]->volatility, dear = v[v.size() * 9 / 10]->volatility;
        check(cheap > dear, fmt("cheap goods swing more than dear ones (+-%.0f %% vs +-%.0f %%)", cheap, dear));
    }
    const auto* linen = d.ahEntry(2589);
    check(linen && linen->price >= 20 && linen->price <= 400 && linen->stack1 == 20, fmt("Linen Cloth: a historical price (%.0f copper), sold in 20s", linen ? linen->price : 0));

    // ---- generation (section 7): stock, weights, stacks, prices
    const auto s0 = ahGenerateStock(d, 12345), s1 = ahGenerateStock(d, 12345), s2 = ahGenerateStock(d, 54321);
    bool same = s0.size() == s1.size(), differs = false;
    for (size_t i = 0; same && i < s0.size(); ++i) same = s0[i].item == s1[i].item && s0[i].count == s1[i].count && s0[i].buyout == s1[i].buyout;
    for (size_t i = 0; i < std::min(s0.size(), s2.size()); ++i) differs |= s0[i].item != s2[i].item;
    check(s0.size() == kAhListings, fmt("a market holds %.0f listings", (double)s0.size()));
    check(same, "the same generation rolls the same stock (reopening, zoning and loading roll nothing new)");
    check(differs, "another generation or market rolls different stock");
    {
        std::map<uint32_t, uint32_t> seen;
        uint32_t n = 0, stackBad = 0, priceBad = 0, bidBad = 0;
        for (uint64_t g = 1; g <= 50; ++g)
            for (const AhGenListing& l : ahGenerateStock(d, ahMix(777, g))) {
                ++n; ++seen[l.item];
                const ItemTemplate* t = d.item(l.item);
                const auto* e = d.ahEntry(l.item);
                if (!t || !e || l.count < 1 || l.count > std::max<uint32_t>(1, t->maxStack)) { ++stackBad; continue; }
                const double unit = (double)l.buyout / l.count, lo = e->price * (1.0 - e->volatility / 100.0) - 1.0, hi = e->price * (1.0 + e->volatility / 100.0) + 1.0;
                if ((unit < lo && unit > t->sellPrice * 1.1 + 1.0) || unit > std::max(hi, t->sellPrice * 1.1 + 1.0)) ++priceBad;
                if (!l.startBid || l.startBid > l.buyout) ++bidBad;
            }
        check(!stackBad, fmt("every stack is 1 to the item's stack size (%.0f of %.0f wrong)", (double)stackBad, (double)n));
        check(!priceBad, fmt("every price is within the item's swing of its baseline (%.0f wrong)", (double)priceBad));
        check(!bidBad, "every starting bid is at most its buyout");
        // weighted: the most common item turns up about as often as its weight says
        const auto* top = &d.ahCatalog[0];
        for (const auto& e : d.ahCatalog) if (e.weight > top->weight) top = &e;
        const double expect = (double)top->weight / (double)d.ahWeightSum.back() * n, got = seen[top->item];
        check(got > expect * 0.75 && got < expect * 1.25, fmt("weighted picks: item %.0f listed %.0f times (%.0f expected)", top->item, got, expect));
        uint32_t epics = 0, mats = 0;
        for (const auto& kv : seen) {
            const ItemTemplate* t = d.item(kv.first);
            if (t && t->quality >= 4) epics += kv.second;
            if (t && t->cls == 7) mats += kv.second;
        }
        check(mats > epics * 10, fmt("trade goods are abundant, epics rare (%.0f vs %.0f)", mats, epics));
    }

    // ---- the sale curve (section 6.3)
    check(auctionSaleChance(100, 100) == 1.0 && auctionSaleChance(50, 100) == 1.0, "at or below the market value a sale is certain");
    check(std::fabs(auctionSaleChance(120, 100) - std::exp(-8.1 * std::pow(0.2, 1.63))) < 1e-12, fmt("20 %% over: %.4f", auctionSaleChance(120, 100)));
    check(auctionSaleChance(100, 0) == 0.0 && auctionSaleChance(0, 0) == 0.0, "no market value: never sold");
    {
        AhRng r(99);
        const double p = auctionSaleChance(130, 100);
        uint32_t sold = 0;
        const uint32_t n = 20000;
        for (uint32_t i = 0; i < n; ++i) sold += ahEvaluateSale(130, 1, 0, 100, r).sold;
        check(std::fabs((double)sold / n - p) < 0.012, fmt("30 %% over sells %.3f of the time (curve %.3f)", (double)sold / n, p));
    }
    {   // per-unit: a stack asking 20 x the unit value is at value
        AhRng r(5);
        const AhSaleEval e = ahEvaluateSale(2000, 20, 0, 100, r);
        check(e.sold && e.chance == 1.0 && e.marketValue == 2000, "a stack of 20 at 20 x the unit value sells for certain");
    }
    // ---- the crafting bonus (section 5)
    {
        AhRng r(11);
        double lo = 1, hi = 0, sum = 0;
        bool ordinaryZero = true, threshold = true, never20 = true;
        const uint32_t n = 20000;
        for (uint32_t i = 0; i < n; ++i) {
            const AhSaleEval e = ahEvaluateSale(1100, 1, 1, 1000, r);
            lo = std::min(lo, e.bonus); hi = std::max(hi, e.bonus); sum += e.bonus;
            threshold &= e.sold;                                       // 10 % over: within every bonus
            const AhSaleEval o = ahEvaluateSale(1100, 1, 0, 1000, r);
            ordinaryZero &= o.bonus == 0;
            const AhSaleEval c = ahEvaluateSale(1201, 1, 1, 1000, r);
            never20 &= c.chance < 1.0;                                 // over 20 %: never certain
        }
        check(lo >= 0.10 && hi <= 0.20 && std::fabs(sum / n - 0.15) < 0.003, fmt("crafted bonus %.3f - %.3f, mean %.4f", lo, hi, sum / n));
        check(threshold, "a crafted item 10 % over its ordinary value always sells");
        check(never20, "20 % over is never a certain sale (the bonus varies)");
        check(ordinaryZero, "ordinary items get no bonus");
        AhRng r2(3);
        const AhSaleEval m = ahEvaluateSale(1, 10, 4, 100, r2);
        check(std::fabs(m.marketValue - (600 + 400 * (1 + m.bonus))) < 1e-6, "a mixed stack: the bonus only on its crafted units");
        AhRng a(21), b(21);
        check(ahEvaluateSale(1150, 1, 1, 1000, a).bonus == ahEvaluateSale(1150, 1, 1, 1000, b).bonus, "the bonus is rolled from the evaluation's own seed (never stored, never compounded)");
    }

    // ---- crafted provenance (section 5): splits, merges and old saves
    {
        BagItem b; b.entry = 2996; b.count = 10; b.crafted = 4;
        BagItem part = b; part.count = 7; part.crafted = takeCrafted(b, 7); b.count = 3;
        check(part.crafted == 1 && craftedOf(b) == 3 && part.crafted + craftedOf(b) == 4, "a split takes the ordinary units first and copies no provenance");
        BagItem c; c.entry = 2996; c.count = 2; c.crafted = 5;
        check(craftedOf(c) == 2, "a stack never counts more crafted units than it holds");
        BagItem fresh;
        check(fresh.crafted == 0, "an item from before version 37 is not crafted");
    }
    // ---- section 9: vendor arbitrage
    {
        uint32_t under = 0, overVendor = 0;
        for (uint64_t g = 1; g <= 20; ++g)
            for (const AhGenListing& l : ahGenerateStock(d, ahMix(31337, g))) {
                const ItemTemplate* t = d.item(l.item);
                if (t && (uint64_t)l.buyout < (uint64_t)t->sellPrice * l.count) ++under;
            }
        for (const auto& kv : d.vendors)
            for (const VendorGoods& v : kv.second) {
                const auto* e = d.ahEntry(v.item);
                const ItemTemplate* t = d.item(v.item);
                if (!e || !t || v.maxCount || !t->buyPrice) continue;
                if (e->price * (1.0 + e->volatility / 100.0) > (double)t->buyPrice / std::max<uint16_t>(1, v.buyCount) + 1.0 && t->sellPrice * 1.1 < e->price) ++overVendor;
            }
        check(!under, fmt("no generated listing sells under what a vendor pays (%.0f)", (double)under));
        check(!overVendor, fmt("no unlimited vendor good is valued over the vendor's price (%.0f)", (double)overVendor));
    }

    // ---- the state machine on a scratch save (sections 2, 6, 8)
    {
        auto sp = fixture(4242);
        OfflineSaveData& s = *sp;
        AhMarket m;
        const uint32_t interval = 2u * 3600000u;
        check(s.ahSeed && s.ahMarkets[0].generation == 1 && s.ahRefreshLeftMs == interval, "a new market starts at generation 1, two hours to its refresh");
        const auto stock0 = m.stock(d, s, 0);
        const auto stock0b = m.stock(d, s, 0);
        check(!stock0.empty() && stock0.size() == stock0b.size() && stock0[0].buyout == stock0b[0].buyout, "opening the market twice shows the same stock");
        const bool marketsDiffer = m.stock(d, s, 1).front().item != stock0.front().item || m.stock(d, s, 1).front().buyout != stock0.front().buyout;
        check(marketsDiffer, "Alliance and Horde markets have their own stock and prices");
        // listing: no evaluation until the refresh
        const uint32_t cheapItem = stock0[0].item;
        const auto& ref = stock0[0];
        playerAuction(s, 1, cheapItem, ref.count, 1, (uint32_t)std::max<uint64_t>(1, (uint64_t)ref.buyout / 4), 24u * 3600000u);   // (a bargain)
        playerAuction(s, 7, 2589, 20, 999999, 9999999, 24u * 3600000u);                                                 // (the goblins': far too dear)
        playerAuction(s, 6, 2589, 20, 1000, 0, 30u * 60000u);                                                           // (runs out first)
        m.tick(&d, s, 60u * 60000u, true, interval);
        check(m.lastEvals.empty() && s.auctions.size() == 2, "an hour of play: no sale evaluated; the 30 minute auction came back unevaluated");
        check(!s.rosterMail[0].empty() && s.rosterMail[0].back().subject == "2589:0:3" && s.rosterMail[0].back().itemCount == 20, "the expired auction's item is mailed back");
        const uint32_t left = s.ahRefreshLeftMs;
        check(left == interval - 3600000u, "the refresh timer counts active play only");
        // interval changes do not force a refresh
        m.tick(&d, s, 0, true, 30u * 60000u);
        check(s.ahRefreshLeftMs == left && s.ahRefreshes == 0, "a shorter refresh setting does not bring the refresh forward");
        const size_t mails = s.rosterMail[0].size();
        m.tick(&d, s, left, true, interval);
        check(s.ahRefreshes == 1 && s.ahMarkets[0].generation == 2 && s.ahRefreshLeftMs == interval, "the refresh comes after two hours of play, and the timer starts over");
        check(m.lastEvals.size() == 2, fmt("exactly one evaluation per active auction (%.0f for 2)", (double)m.lastEvals.size()));
        check(s.auctions.size() == 1 && s.auctions[0].house == 7, "the bargain sold; the overpriced auction in the closed neutral market was evaluated and stays");
        bool paid = false;
        for (size_t i = mails; i < s.rosterMail[0].size(); ++i) {
            const auto& l = s.rosterMail[0][i];
            const uint32_t asking = (uint32_t)std::max<uint64_t>(1, (uint64_t)ref.buyout / 4);
            paid |= l.subject == "0:0:2" && l.money == asking + 100 - ahAuctionCut(1, asking);
        }
        check(paid, "the sale pays its asking price less the 5 % cut, with the deposit back, by mail");
        check(m.stock(d, s, 0).front().buyout != stock0.front().buyout || m.stock(d, s, 0).front().item != stock0.front().item, "the refresh replaced the stock");
        m.tick(&d, s, 10000, true, interval);
        check(m.lastEvals.size() == 2 && s.ahRefreshes == 1, "no further evaluation before the next refresh");
        // the reference value: a stocked item's current price
        {
            const auto& st = m.stock(d, s, 0);
            AhRng r(1);
            const double v = ahReferenceUnitValue(d, st, st[0].item, r);
            std::vector<double> u;
            for (const auto& l : st) if (l.item == st[0].item) u.push_back((double)l.buyout / l.count);
            std::sort(u.begin(), u.end());
            const double med = u.size() % 2 ? u[u.size() / 2] : (u[u.size() / 2 - 1] + u[u.size() / 2]) / 2;
            check(v == med, fmt("a stocked item is valued at its listings' median unit price (%.1f)", v));
        }
        // save and load: the market, timer and auctions come back; no extra refresh or roll
        const std::string tmp = tmpPath + ".ahtest";
        std::unique_ptr<OfflineSaveData> back(new OfflineSaveData());
        std::string err;
        s.ahMarkets[0].taken = {3, 7};
        s.roster[0].bagCount = 1; s.roster[0].bag[0].entry = 2996; s.roster[0].bag[0].count = 6; s.roster[0].bag[0].crafted = 2;
        s.roster[0].bankCount = 1; s.roster[0].bank[0].entry = 2996; s.roster[0].bank[0].count = 3; s.roster[0].bank[0].crafted = 3;
        s.roster[0].equipCrafted = 1u << 5;
        s.player = s.roster[0];
        { OfflineSaveData::Letter l; l.id = s.nextMailId++; l.item = 2996; l.itemCount = 4; l.itemCrafted = 1; s.rosterMail[0].push_back(l); }
        const bool ok = saveOffline(tmp.c_str(), s, err) && loadOffline(tmp.c_str(), *back, err);
        std::remove(tmp.c_str());
        bool kept = ok && back->ahSeed == s.ahSeed && back->ahRefreshLeftMs == s.ahRefreshLeftMs && back->ahRefreshes == 1 &&
                    back->auctions.size() == 1 && back->auctions[0].leftMs == s.auctions[0].leftMs && back->ahMarkets[0].taken.size() == 2;
        for (uint32_t k = 0; ok && k < kAhMarkets; ++k) kept &= back->ahMarkets[k].seed == s.ahMarkets[k].seed && back->ahMarkets[k].generation == s.ahMarkets[k].generation;
        check(kept, "a save round trip keeps the market, its timer, bought listings and the auctions");
        check(ok && back->roster[0].bag[0].crafted == 2 && back->roster[0].bank[0].crafted == 3 && back->roster[0].equipCrafted == (1u << 5) &&
              back->player.bag[0].crafted == 2 && !back->rosterMail[0].empty() && back->rosterMail[0].back().itemCrafted == 1,
              "a save round trip keeps the crafted units in the bags, bank, worn slots and mail");
        AhMarket m2;
        if (ok) check(m2.stock(d, *back, 0).front().buyout == m.stock(d, s, 0).front().buyout, "the reloaded market shows the same stock");
    }
}

}  // namespace offline
}  // namespace w3n
