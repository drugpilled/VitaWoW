// offline_auction.hpp - WoWVita: the single-player auction house market (docs/AUCTION_HOUSE_DESIGN.md).
// The generated stock of each market (Alliance, Horde, the goblins'), rolled from the AHC1 catalog at each scheduled refresh,
// and the sale of the player's auctions, evaluated once per auction at each refresh. Pure functions: the session
// (offline_server.cpp) keeps the state, the tests and `.dbg ahtest` call these directly.
#pragma once

#include <cstdint>
#include <vector>

#include <array>
#include <functional>
#include <string>

#include "offline_core.hpp"
#include "offline_save.hpp"

namespace w3n {
namespace offline {

constexpr uint32_t kAhMarkets = 3;              // Alliance (house 1-3), Horde (4-6), neutral (7)
constexpr uint32_t kAhListings = 400;           // generated listings per market (section 7: 300-500, Vita profiling)
constexpr uint32_t kAhMaxPrice = 0x7FFFFFFFu;   // the most a listing asks (a character holds at most 2^31 - 1 copper)
constexpr double kAhCraftBonusMin = 0.10, kAhCraftBonusMax = 0.20;   // section 5 (approved)

// the market of an AuctionHouse.dbc house: 0 Alliance, 1 Horde, 2 neutral
uint32_t ahMarketOf(uint32_t house);
// a generated listing's auction id: high bit, market, the generation's low 12 bits, the listing index
uint32_t ahGeneratedId(uint32_t market, uint32_t generation, uint32_t index);
bool ahIsGeneratedId(uint32_t id);

// a small deterministic generator (splitmix64): the same seed rolls the same stock and the same sale on every load
struct AhRng {
    uint64_t s;
    explicit AhRng(uint64_t seed) : s(seed) {}
    uint64_t next() { uint64_t z = (s += 0x9E3779B97F4A7C15ull); z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull; z = (z ^ (z >> 27)) * 0x94D049BB133111EBull; return z ^ (z >> 31); }
    double unit() { return (double)(next() >> 11) * (1.0 / 9007199254740992.0); }   // [0, 1)
    uint32_t below(uint32_t n) { return n ? (uint32_t)(next() % n) : 0u; }
};
uint64_t ahMix(uint64_t a, uint64_t b);   // a seed from two numbers

struct AhGenListing {
    uint32_t item = 0, count = 1;
    uint32_t startBid = 0, buyout = 0;
    uint32_t prop = 0;   // parity audit I4: its random property, rolled deterministically with the stock
};

// Section 6.3 (approved): the chance an auction asking 'asking' sells when the market values it at 'market'.
double auctionSaleChance(double askingPrice, double marketValue);
// A unit price rolled round the catalog price within its volatility (section 4); never below what a vendor pays for it.
uint32_t ahRollUnitPrice(const WorldData& d, const WorldData::AhCatalogEntry& e, AhRng& r);
// One market's generated stock for one generation (section 7: weighted sampling, stacks, prices). Deterministic in 'seed'.
std::vector<AhGenListing> ahGenerateStock(const WorldData& d, uint64_t seed, uint32_t n = kAhListings);
// Section 6.2: the market value of one unit of 'item' at a refresh - the median unit buyout of the freshly generated
// listings of it, else a roll from its catalog baseline (an item outside the catalog: its vendor price), 0 none.
double ahReferenceUnitValue(const WorldData& d, const std::vector<AhGenListing>& stock, uint32_t item, AhRng& r);

// Section 6: one scheduled evaluation of a player's auction.
struct AhSaleEval {
    double unitValue = 0;       // the ordinary market value of one unit
    double bonus = 0;           // the crafted units' bonus this evaluation (0.10 - 0.20, 0 without crafted units)
    double marketValue = 0;     // the whole auction's value: ordinary units + crafted units x (1 + bonus)
    double asking = 0;          // what the auction asks (its buyout, else its starting bid)
    double chance = 0;
    bool sold = false;
};
AhSaleEval ahEvaluateSale(uint32_t asking, uint32_t count, uint32_t craftedCount, double unitValue, AhRng& r);

uint32_t ahAuctionCut(uint32_t house, uint32_t money);   // AuctionHouse.dbc cutPercent: 5 % at the faction houses, 15 % at the goblins'

// The market's state machine over the save (OfflineSaveData: the auctions, the markets, the mailboxes). The session runs it
// on its save; `.dbg ahtest` and the tests run the same code on a copy, so nothing of the player's changes.
class AhMarket {
public:
    bool changed = false;                 // something to save
    std::vector<AhSaleEval> lastEvals;    // the evaluations of the last refresh, in order
    // the first time: the account's market seed and generation 1 of each market (never a refresh)
    void init(OfflineSaveData& s, uint64_t entropy, uint32_t intervalMs);
    // the current generation's stock of a market, rolled once from its seed (reopening, zoning, loading roll nothing new)
    const std::vector<AhGenListing>& stock(const WorldData& d, const OfflineSaveData& s, uint32_t market);
    static bool taken(const OfflineSaveData& s, uint32_t market, uint32_t index);
    // a generated listing as an auction (its time: until the next refresh)
    OfflineSaveData::Auction listing(const OfflineSaveData& s, uint32_t market, uint32_t index, const AhGenListing& l) const;
    // section 2 / 6: every market rolls its new stock, then each active player auction gets its one evaluation
    void refresh(const WorldData& d, OfflineSaveData& s, uint32_t intervalMs);
    // 'elapsedMs' of active play: the auctions' time runs out (won / returned), then the refresh timer (marketOn)
    void tick(const WorldData* d, OfflineSaveData& s, uint32_t elapsedMs, bool marketOn, uint32_t intervalMs);
    // the end of an auction with a bid: the item to the bidder, the money less the cut (and the deposit back) to the seller
    void finish(OfflineSaveData& s, const OfflineSaveData::Auction& a);
    void mail(OfflineSaveData& s, uint8_t toSlot, uint32_t house, uint32_t item, uint32_t count, uint32_t money, uint32_t result,
              uint16_t durLost = 0, uint16_t crafted = 0, const ItemEnchants& ench = ItemEnchants());
private:
    std::array<std::vector<AhGenListing>, kAhMarkets> stock_{};
    std::array<uint64_t, kAhMarkets> stockSeed_{};
};

// `.dbg ahtest` / ONLY_AH=1 (offline_ahtest.cpp): the acceptance checks on isolated fixtures (a save round trip writes and
// deletes "<tmpPath>.ahtest")
void runAhSelfTest(const WorldData& d, const std::string& tmpPath, const std::function<void(bool, const std::string&)>& check);

}  // namespace offline
}  // namespace w3n
