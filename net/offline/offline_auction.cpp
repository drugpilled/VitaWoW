// offline_auction.cpp - WoWVita: the single-player auction house market (see offline_auction.hpp).
#include "offline_auction.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace w3n {
namespace offline {

uint32_t ahMarketOf(uint32_t house) { return house == 7 ? 2u : (house >= 4 && house <= 6) ? 1u : 0u; }

uint32_t ahGeneratedId(uint32_t market, uint32_t generation, uint32_t index) {
    return 0x80000000u | (market & 0x7u) << 24 | (generation & 0xFFFu) << 12 | (index & 0xFFFu);
}

bool ahIsGeneratedId(uint32_t id) { return (id & 0x80000000u) != 0; }

uint64_t ahMix(uint64_t a, uint64_t b) {
    AhRng r(a * 0x9E3779B97F4A7C15ull ^ (b + 0x632BE59BD9B4E019ull));
    r.next();
    return r.next();
}

double auctionSaleChance(double askingPrice, double marketValue) {
    if (marketValue <= 0.0)
        return 0.0;
    if (askingPrice <= marketValue)
        return 1.0;
    return std::exp(-8.1 * std::pow(askingPrice / marketValue - 1.0, 1.63));
}

uint32_t ahRollUnitPrice(const WorldData& d, const WorldData::AhCatalogEntry& e, AhRng& r) {
    const double swing = (r.unit() * 2.0 - 1.0) * e.volatility / 100.0;
    double unit = std::max(1.0, std::round(e.price * (1.0 + swing)));
    // (section 9: never under what a vendor pays for it - buying it here to sell it there would be free money)
    if (const ItemTemplate* t = d.item(e.item); t && t->sellPrice) unit = std::max(unit, std::ceil(t->sellPrice * 1.1));
    return (uint32_t)std::min<double>(unit, kAhMaxPrice);
}

std::vector<AhGenListing> ahGenerateStock(const WorldData& d, uint64_t seed, uint32_t n) {
    std::vector<AhGenListing> out;
    if (d.ahCatalog.empty() || d.ahWeightSum.empty()) return out;
    out.reserve(n);
    AhRng r(seed);
    const uint64_t total = d.ahWeightSum.back();
    for (uint32_t k = 0; k < n; ++k) {
        // weighted pick: a binary search of the running totals (section 7: only the chosen listings are touched)
        const uint64_t at = r.next() % total;
        const size_t i = (size_t)(std::upper_bound(d.ahWeightSum.begin(), d.ahWeightSum.end(), at) - d.ahWeightSum.begin());
        const WorldData::AhCatalogEntry& e = d.ahCatalog[std::min(i, d.ahCatalog.size() - 1)];
        const ItemTemplate* t = d.item(e.item);
        if (!t) continue;
        const uint32_t maxStack = std::max<uint32_t>(1, t->maxStack);
        AhGenListing l;
        l.item = e.item;
        // stacks as the historical market listed them: mostly its usual size, then its second, now and then any size
        const double s = r.unit();
        l.count = s < 0.55 ? e.stack1 : (s < 0.80 && e.stack2) ? e.stack2 : 1 + r.below(maxStack);
        l.count = std::clamp<uint32_t>(l.count, 1, maxStack);
        const uint64_t buyout = (uint64_t)ahRollUnitPrice(d, e, r) * l.count;
        l.buyout = (uint32_t)std::min<uint64_t>(buyout, kAhMaxPrice);
        l.startBid = std::max<uint32_t>(1, (uint32_t)((double)l.buyout * (0.80 + 0.15 * r.unit())));
        {   // parity audit I4: the listing's random property, from its own stream so stock/prices don't shift
            AhRng pr(ahMix(seed, (uint64_t)k + 0x50524F50ull));
            auto ip = d.itemRandomProp.find(l.item);
            auto tpl = ip != d.itemRandomProp.end() ? d.randTemplate.find(ip->second) : d.randTemplate.end();
            if (tpl != d.randTemplate.end()) {
                float sum = 0;
                for (const auto& re : tpl->second) if (re.chance > 0.000001f && re.chance <= 100.0f) sum += re.chance;
                if (sum > 0) {
                    float roll = (float)pr.unit() * sum, acc = 0;
                    for (const auto& re : tpl->second) {
                        if (!(re.chance > 0.000001f && re.chance <= 100.0f)) continue;
                        acc += re.chance;
                        if (acc >= roll) { l.prop = d.randProps.count(re.prop) ? re.prop : 0; break; }
                    }
                }
            }
        }
        out.push_back(l);
    }
    return out;
}

double ahReferenceUnitValue(const WorldData& d, const std::vector<AhGenListing>& stock, uint32_t item, AhRng& r) {
    std::vector<double> units;
    for (const AhGenListing& l : stock) if (l.item == item && l.count) units.push_back((double)l.buyout / l.count);
    if (!units.empty()) {   // stocked: the current price (several listings: their median)
        std::sort(units.begin(), units.end());
        const size_t m = units.size() / 2;
        return units.size() % 2 ? units[m] : (units[m - 1] + units[m]) / 2.0;
    }
    if (const WorldData::AhCatalogEntry* e = d.ahEntry(item)) return ahRollUnitPrice(d, *e, r);
    // outside the catalog (plain junk, items the market never lists): what a vendor pays, with the widest swing
    const ItemTemplate* t = d.item(item);
    if (!t || !t->sellPrice) return 0.0;
    return std::max(1.0, std::round(t->sellPrice * (1.0 + (r.unit() * 2.0 - 1.0) * 0.5)));
}

AhSaleEval ahEvaluateSale(uint32_t asking, uint32_t count, uint32_t craftedCount, double unitValue, AhRng& r) {
    AhSaleEval e;
    count = std::max<uint32_t>(1, count);
    craftedCount = std::min(craftedCount, count);
    e.unitValue = unitValue;
    e.asking = asking;
    // section 5: a fresh uniform bonus for the crafted units, after the ordinary valuation and before the odds
    const double u = r.unit();
    e.bonus = craftedCount ? kAhCraftBonusMin + (kAhCraftBonusMax - kAhCraftBonusMin) * u : 0.0;
    e.marketValue = unitValue * (double)(count - craftedCount) + unitValue * (1.0 + e.bonus) * (double)craftedCount;
    e.chance = asking ? auctionSaleChance((double)asking, e.marketValue) : 0.0;
    e.sold = r.unit() < e.chance;
    return e;
}

uint32_t ahAuctionCut(uint32_t house, uint32_t money) { return (uint32_t)((uint64_t)money * (house == 7 ? 15u : 5u) / 100u); }

namespace {
constexpr uint32_t kMarketHouse[kAhMarkets] = {1, 6, 7};   // the house a market's generated listings say they are in
}  // namespace

void AhMarket::init(OfflineSaveData& s, uint64_t entropy, uint32_t intervalMs) {
    if (s.ahSeed) return;
    s.ahSeed = ahMix(entropy, (uint64_t)s.nextAuctionId << 20 ^ (uint64_t)s.nextMailId) | 1u;
    for (uint32_t m = 0; m < kAhMarkets; ++m) {
        auto& mk = s.ahMarkets[m];
        mk.generation = 1;
        mk.seed = ahMix(s.ahSeed, (uint64_t)m << 32 | 1u);
        mk.taken.clear();
    }
    s.ahRefreshLeftMs = intervalMs;
    changed = true;
}

const std::vector<AhGenListing>& AhMarket::stock(const WorldData& d, const OfflineSaveData& s, uint32_t market) {
    static const std::vector<AhGenListing> kNone;
    if (market >= kAhMarkets || !s.ahSeed) return kNone;
    const uint64_t seed = s.ahMarkets[market].seed;
    if (stockSeed_[market] != seed) {
        stock_[market] = ahGenerateStock(d, seed);
        stockSeed_[market] = seed;
    }
    return stock_[market];
}

bool AhMarket::taken(const OfflineSaveData& s, uint32_t market, uint32_t index) {
    const auto& t = s.ahMarkets[market].taken;
    return std::find(t.begin(), t.end(), (uint16_t)index) != t.end();
}

OfflineSaveData::Auction AhMarket::listing(const OfflineSaveData& s, uint32_t market, uint32_t index, const AhGenListing& l) const {
    OfflineSaveData::Auction a;
    a.id = ahGeneratedId(market, s.ahMarkets[market].generation, index);
    a.house = (uint8_t)kMarketHouse[market];
    a.item = l.item; a.count = l.count; a.startBid = l.startBid; a.buyout = l.buyout; a.ench.prop = l.prop;   // I4
    a.leftMs = s.ahRefreshLeftMs;
    return a;
}

void AhMarket::mail(OfflineSaveData& s, uint8_t toSlot, uint32_t house, uint32_t item, uint32_t count, uint32_t money, uint32_t result,
                    uint16_t durLost, uint16_t crafted, const ItemEnchants& ench) {
    OfflineSaveData::Letter m;
    m.id = s.nextMailId++;
    m.type = 2;                         // MAIL_AUCTION
    m.senderEntry = house;
    m.subject = std::to_string(item) + ":0:" + std::to_string(result);   // (the client words it: "Auction won: ...")
    m.item = item; m.itemCount = item ? count : 0; m.money = money; m.itemDurLost = durLost;
    m.itemCrafted = item ? std::min<uint32_t>(crafted, count) : 0;
    if (item) m.itemEnch = ench;   // parity audit I4: the property/enchant comes back with it
    m.deliverAt = (uint32_t)std::time(nullptr);
    m.expireAt = m.deliverAt + 30u * 86400u;
    if (toSlot < 4) s.rosterMail[toSlot].push_back(m);
    changed = true;
}

void AhMarket::finish(OfflineSaveData& s, const OfflineSaveData::Auction& a) {
    // AUCTION_WON: a purchase, never crafted for the buyer (section 5)
    if (a.bidder && a.bidder != 0xFF) mail(s, (uint8_t)(a.bidder - 1), a.house, a.item, a.count, 0, 1, a.durLost, 0, a.ench);
    if (a.owner) {
        const uint64_t money = (uint64_t)a.bid + a.deposit - ahAuctionCut(a.house, a.bid);
        mail(s, (uint8_t)(a.owner - 1), a.house, 0, 0, (uint32_t)std::min<uint64_t>(money, kAhMaxPrice), 2);   // AUCTION_SUCCESSFUL
    }
}

void AhMarket::refresh(const WorldData& d, OfflineSaveData& s, uint32_t intervalMs) {
    lastEvals.clear();
    ++s.ahRefreshes;
    for (uint32_t m = 0; m < kAhMarkets; ++m) {
        auto& mk = s.ahMarkets[m];
        ++mk.generation;
        mk.seed = ahMix(s.ahSeed, (uint64_t)m << 32 | mk.generation);
        mk.taken.clear();
    }
    s.ahRefreshLeftMs = intervalMs;
    for (size_t i = 0; i < s.auctions.size();) {
        OfflineSaveData::Auction& a = s.auctions[i];
        if (!a.owner || a.bidder || !a.leftMs) { ++i; continue; }   // (bid on by another character: it runs its course)
        const uint32_t m = ahMarketOf(a.house);
        AhRng r(ahMix(s.ahMarkets[m].seed, a.id));
        const double unit = ahReferenceUnitValue(d, stock(d, s, m), a.item, r);
        const uint32_t asking = a.buyout ? a.buyout : a.startBid;
        const AhSaleEval e = ahEvaluateSale(asking, a.count, a.crafted, unit, r);
        lastEvals.push_back(e);
        if (e.sold) {   // section 6.4: the asking price, less the cut, by the auction mail
            a.bid = asking;
            a.bidder = 0xFF;
            finish(s, a);
            s.auctions.erase(s.auctions.begin() + (long)i);
            continue;
        }
        ++i;
    }
    changed = true;
}

void AhMarket::tick(const WorldData* d, OfflineSaveData& s, uint32_t elapsedMs, bool marketOn, uint32_t intervalMs) {
    for (size_t i = 0; i < s.auctions.size();) {
        OfflineSaveData::Auction& a = s.auctions[i];
        a.leftMs = a.leftMs > elapsedMs ? a.leftMs - elapsedMs : 0;
        if (!a.leftMs) {   // (run out: won by its bidder, else back to its owner without another evaluation)
            if (a.bidder) finish(s, a);
            else if (a.owner) mail(s, (uint8_t)(a.owner - 1), a.house, a.item, a.count, 0, 3, a.durLost, a.crafted, a.ench);   // AUCTION_EXPIRED
            s.auctions.erase(s.auctions.begin() + (long)i);
            changed = true;
            continue;
        }
        ++i;
    }
    if (!marketOn || !d || d->ahCatalog.empty()) return;
    if (!s.ahSeed) init(s, (uint64_t)std::time(nullptr), intervalMs);
    else if (s.ahRefreshLeftMs > elapsedMs) s.ahRefreshLeftMs -= elapsedMs;
    else refresh(*d, s, intervalMs);
}

}  // namespace offline
}  // namespace w3n
