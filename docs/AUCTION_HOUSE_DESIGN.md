# VitaWoW — Auction House Design Specification

## 1. Overview and objectives
Emulate browsing and trading on a populated Vanilla server through a periodically randomized marketplace, using the existing offline auction house as the foundation. Preserve Vanilla auction functionality, reward gathering, farming and crafting, provide varied availability and prices, and minimize Vita processing, memory and storage costs. This is not an economic simulation and has no pseudoplayer dependency.

## 2. Market structure
- Separate Alliance, Horde and neutral markets; auction houses within each market share listings.
- Configurable refresh interval, two hours by default, measured only during active gameplay.
- Each refresh replaces generated stock and prices. Purchased listings remain removed until refresh.
- Opening the AH, zoning, saving or restarting never triggers a refresh.
- Unexpired player listings survive refresh unless sold.
- Persist market state and remaining refresh time. No offline market progression.

## 3. Item catalog
Cover the full range of legitimately auctionable Vanilla items regardless of player level, class, profession or region. Include cloth, leather, ore, herbs, refined materials, enchanting supplies, consumables, food, bags, ammunition, thrown weapons, tradeable equipment of all qualities, recipes, pets, quest/reputation materials and collectibles. Exclude BoP, conjured, nontradeable, developer and unobtainable items. Derive eligibility from database metadata and legitimate acquisition sources.

Weight selection by expected multiplayer availability and acquisition difficulty, not quality alone. Common gathering materials should be abundant; processed materials, consumables, enchanting materials and bags common; uncommon equipment regular; rare equipment and pets occasional; epic equipment rare; exceptional collectibles very rare. Recipes and crafted gear vary by acquisition difficulty. Use believable partial/full stacks within item stack limits; nonstackable items appear individually.

## 4. Valuation
Use historical Vanilla AH prices as baseline. Original Vanilla data preferred; normalized Classic Era data may supplement gaps. Estimate fallback prices where reliable records are unavailable; vendor prices alone are insufficient. Prepare catalog outside Vita runtime.

Volatility depends primarily on baseline monetary value: inexpensive goods fluctuate more than expensive goods. Provisional ranges from cheapest to most expensive: ±50%, ±35%, ±25%, ±15%, ±10%, ±5%. Exact thresholds and continuous curve remain open. Roll generated prices at refresh and hold them fixed for the listing lifetime. Separate markets may have different prices.

## 5. Player-crafted valuation bonus (approved)
Genuinely player-produced profession goods receive a uniformly randomized 10–20% increase to determined market value at each scheduled sale evaluation. This rewards crafting without changing the sale probability curve or actual payment.

Eligible: legitimately auctionable blacksmithing, leatherworking, tailoring, engineering, alchemy (including transmutes), cooking, smelting and other profession outputs. Ineligible: gathering raw materials, loot, quest rewards, vendor purchases and generated AH purchases, even if the item template is craftable.

Adjusted value = ordinary determined value × (1 + bonus), where bonus is 0.10–0.20 for qualifying quantities and zero otherwise. A 10g ordinary valuation becomes 11–12g. Roll anew each scheduled evaluation; never compound or permanently assign the bonus. No change to vendor prices, historical baselines or generated listing prices.

Track actual crafting provenance at item-instance or quantity level. Preserve it through inventory, bank, auction listing, cancellation, expiration, item returns and saves. Mixed stacks must not transfer eligibility to ordinary quantities. Exact representation and mixed-stack valuation remain implementation decisions.

## 6. Player auction sales
### 6.1 Timing
Evaluate exclusively at scheduled market refreshes, once per eligible unexpired auction. Listing, cancellation, relisting, interface access, zoning, save/load and offline time do not trigger either roll.

Refresh generated stock first, determine reference values, apply qualifying crafting bonus, then evaluate sale probability. Successful auctions complete through existing auction mail; failures remain until next refresh or normal expiration. Markets with active player auctions must be processed even when the player is elsewhere.

### 6.2 Valuation stage
If the item is stocked in the newly refreshed generated market, use its current price; otherwise roll a price using the same baseline and volatility rules as generated stock. Never use another player listing as the reference. Compare per-unit prices for stacks and account for qualifying crafted quantities. Multiple generated listing reference-price selection remains open.

### 6.3 Sale probability stage
Approved decay coefficient 8.1; exponent 1.63. At or below final determined market value, sale is guaranteed. Above it, use:
```cpp
double auctionSaleChance(double askingPrice, double marketValue)
{
    if (marketValue <= 0.0)
        return 0.0;
    if (askingPrice <= marketValue)
        return 1.0;
    return std::exp(-8.1 * std::pow(askingPrice / marketValue - 1.0, 1.63));
}
```
Draw a uniform random number in [0,1) and succeed if below probability. Each refresh is a separate opportunity. A crafted item with ordinary value 10g and 15% bonus has a guaranteed sale threshold of 11.5g. The bonus does not guarantee a sale at 20% above ordinary value because it varies.

### 6.4 Settlement
Remove successful auctions, pay actual asking price subject to standard fees via existing auction mail, persist transaction. Failed auctions retain asking price; reroll valuation and applicable bonus next refresh. Expired auctions return items normally without another evaluation.

## 7. Performance architecture
Preprocess compact catalog with item ID, baseline unit price, selection weight, volatility, stack profile and category. Reuse existing item metadata. Prepare weighted sampling tables in advance; sample only selected listings rather than scanning all eligible items. Generate item, quantity, price and listing. No continuous buyer/seller simulation.

Provisional target 300–500 generated listings per market, subject to Vita profiling; do not assume thousands are required. Lazy generation is acceptable if scheduled state and sale evaluations remain consistent and repeated access cannot reroll stock. Crafting provenance belongs to item instances/quantities, not catalog entries. Evaluate only active player auctions.

## 8. Persistence
Preserve market generation state, generated prices/quantities, removed listings, player auctions, remaining refresh time, generation identifier, pending mail, completed transactions, refresh setting and crafted provenance/quantities. Deterministic seeds may reconstruct stock exactly with removal tracking. Save/load must not grant extra rolls or duplicate payments. Old saves must not incorrectly mark ordinary items as crafted.

## 9. Exploit prevention
Audit save/reload, interface reopening, cancellation/relisting, stack splitting/merging, generated-stock resale, vendor arbitrage, duplicate mail, invalid/zero values, copper overflow, interval changes forcing rolls, provenance laundering and bonus compounding. Legitimate speculation and profitable crafting remain possible. Restrictions must preserve approved probability and guaranteed-sale rules.

## 10. Implementation checklist
### A — Existing implementation audit
- [x] Inspect offline AH, auction bot generation/purchasing, faction separation, deposits, fees, expiration, mail and save serialization.
- [x] Identify reusable functionality and obsolete logic.
- [x] Audit profession creation paths, creator metadata, stack handling and provenance persistence.

### B — Historical catalog
- [x] Identify historical datasets, normalize prices and map Vanilla item IDs.
- [x] Establish fallback valuation, eligibility, selection weights, stack profiles and monetary volatility curve.
- [x] Export compact runtime catalog.

### C — Generation
- [x] Implement independent markets, weighted sampling, stack quantities and randomized prices.
- [ ] Profile market size and lazy generation.
- [x] Preserve search/browse, purchases and removal; generated stock must not gain crafted provenance.

### D — Refresh
- [x] Implement active-gameplay timer, configurable interval and two-hour default.
- [x] Replace generated stock; preserve unexpired player auctions.
- [x] Process markets with active player auctions even when closed.
- [x] Prevent offline progression, access/restart/configuration-triggered extra evaluations.

### E — Sales
- [x] Implement reference valuation, current stock price reuse, fallback rolls and per-unit comparison.
- [x] Implement approved probability formula.
- [x] No immediate listing evaluation; exactly one evaluation per active auction per scheduled refresh.
- [x] Preserve failed auctions; settle successful ones through mail with fees; verify expiration/returns.

### F — Crafting bonus
- [x] Identify qualifying creation events and record provenance; exclude gathering, loot and purchases.
- [x] Implement uniform 10–20% bonus after ordinary valuation and before sale probability.
- [x] Reroll only at scheduled evaluations; prevent compounding.
- [x] Preserve provenance across inventory/bank/auction operations, cancellation and returns.
- [x] Implement safe mixed-provenance stacks.
- [x] Verify vendor prices and actual asking-price payment remain unchanged.

### G — Persistence and exploits
- [x] Persist market state, timer, removed stock, player auctions, generation/transaction state and crafted provenance.
- [x] Prevent duplicate rolls/payments and cancellation/relisting or interval-change exploits.
- [x] Audit arbitrage, provenance exploits and save compatibility.

### H — Automated testing and Vita acceptance
Implement isolated `.dbg ahtest` fixtures without modifying actual player inventory, gold, auctions or save.
- [x] Eligibility, weighted distribution, historical baseline, volatility, stack quantities, independent markets and purchases.
- [x] Guaranteed sales at/below value and statistical probability curve verification.
- [x] No listing/cancellation/relisting rolls; exactly one evaluation per refresh; newly refreshed reference prices; closed markets; expiration; payments/fees; invalid prices.
- [x] Qualifying crafting provenance and ineligible acquisitions; uniform bonus within 10–20%; applies to existing and rolled prices; correct adjusted odds and guaranteed threshold; rerolls without compounding.
- [x] Mixed-stack split/merge, inventory/bank/auction transfers, cancellation/expiration returns, save/load provenance; unchanged vendor prices and payment.
- [ ] Timer, offline inactivity, save consistency, duplicate prevention, market generation performance and provenance overhead.
- [ ] Host regressions, Vita compilation and physical hardware profiling.

## 11. Outstanding balancing decisions
Historical dataset availability/coverage and normalization; fallback valuation; exact volatility thresholds/curve; market size; category/item weights; multiple-listing reference price; stack distribution; refresh interval limits; offline auction expiration semantics; mixed-provenance representation/valuation and older save compatibility. The 10–20% crafting bonus and 8.1/1.63 sale curve are approved, not provisional.

## 12. Excluded systems
No pseudoplayer integration, economic agents, buyer/seller budgets, supply-and-demand modeling, simulated production, inflation tracking, offline market activity, immediate listing evaluations, sale evaluations outside scheduled refreshes or autonomous trading between generated participants. No crafting bonus for ordinary purchased/gathered goods or vendor prices.

## 13. Implementation (2026-12-18)
Status vocabulary as elsewhere: a ticked box above is Patched + Regression verified on the host (`ONLY_AH=1`, the CI step "Run auction house regressions"); Device verified needs `.dbg ahtest` on the Vita.

**Code.** `net/offline/offline_auction.{hpp,cpp}` (pure market functions and `AhMarket`, the refresh / sale state machine over the save), `net/offline/offline_ahtest.cpp` (the `.dbg ahtest` fixtures, also run by `net/tests/offline_ah_test.hpp`), the auction packets in `offline_server.cpp`, save version 36 (`offline_save.cpp`). The old auction house bot (random vendor-priced stock, buying fair auctions every few seconds) is gone; the realm option `AuctionHouseBot` now switches the market on or off, and `AuctionHouse.Refresh` sets the interval.

**Catalog (B).** `tools/offline_data/ah_scan_prices.py` turns Auctioneer scan snapshots into `tools/offline_data/ah_prices_classic.csv` (5,503 items); `build_ah_catalog.cpp` + `add_ah_catalog.py` write the AHC1 pack section (6,531 items). Re-run both after the pack's items, loot, vendors, quests or spells change.

**Decisions taken for the open items (section 11), all adjustable:**
- Historical data: no original 2004-06 Vanilla AH dataset is reachable; the baseline is Classic (1.13, Vanilla items) Auctioneer scans of one US realm, 71 snapshots Dec 2019 - Feb 2020 (github.com/jon-rutledge/WoW_AuctionHouse). Per scan: the quantity-weighted 25th percentile unit buyout; per item: the median over scans.
- Fallback valuation (items the realm never listed, 1,264): vendor sell price x the median historical/sell ratio of the same item class and quality, capped at 1.5 / 3 / 6 / 15 / 25 for poor..epic. Items with no sell price and no history are left out.
- Eligibility: no bind on pickup, quest-bound, conjured, money or key items; quest-class items only if they were traded historically; everything else needs a historical listing or a real source (a drop, chest, skinning, fishing, pickpocketing, container, disenchanting, vendor, quest reward or a spell that makes it).
- Weights: (listings per scan x 1000)^0.85 for historical items (a little compression so a market is not only cloth and herbs); 60 / 30 / 10 / 2 for unlisted common / uncommon / rare / epic items, 10 for plain white gear.
- Volatility: continuous, linear in log10(price) through the section 4 tiers at their midpoints: 50 c +-50 %, 5 s +-35 %, 50 s +-25 %, 5 g +-15 %, 50 g +-10 %, 500 g and up +-5 %.
- Market size: 400 generated listings per market, rolled lazily from the generation's seed (only the bought-out indexes are saved).
- Stacks: 55 % the item's most common historical stack, 25 % its second, 20 % any size; fallback items 20 / 5 / 1.
- Multiple listings of one item: the reference is the median unit buyout of the fresh generation's listings. Items outside the catalog are valued at their vendor sell price +-50 %.
- Generated listings: buyout = rolled unit price x count, starting bid 80-95 % of it; a bid on one makes it the player's until the refresh, when it is won by mail. Their time left is the time to the next refresh.
- Refresh interval: 0.5 - 12 h of active play (default 2 h). Changing it never brings the pending refresh forward; it applies from the next cycle.
- Offline expiration: player auctions run 2 / 8 / 24 h of active play, like the market; nothing moves while the game is off (a long stall such as a suspended console counts as at most 10 s). Older saves: their auctions keep the time they had left (at most 24 h); the old bot's stock is dropped.
- Vendor arbitrage: a generated price never goes under 110 % of the vendor sell price; an unlimited vendor good's highest roll is 80 % of the vendor's price.
- Asking price of a player auction: its buyout, else its starting bid; payment is that price less the house cut (5 %, 15 % at the goblins'), with the deposit back.

**Crafted provenance (F), save version 37.** Each stored item (`BagItem::crafted`) counts how many units of its stack the player made; worn items carry a per-slot mark (`equipCrafted`), letters `itemCrafted`, auctions `crafted`. Only a profession recipe's CREATE_ITEM output is crafted (Alchemy, Blacksmithing, Enchanting, Engineering, Leatherworking, Tailoring, Mining's smelting, Cooking, First Aid, Poisons). Mixed stacks: a stack that loses units loses its ordinary ones first (`craftedOf` caps crafted by the count); a split or a partial move takes ordinary units first and moves provenance only with the units, so it is never copied; merges add. Kept through the bags, bank, worn slots, companion trades, mail between characters, auction listing, cancellation and expiry. Not crafted: anything bought (vendors, the market, another character's auction, vendor buyback), looted, gathered or from older saves.

**Exploit audit (G).** Save/reload and reopening roll nothing (stock from the saved seed, evaluations only at the refresh, saved right after it); listing, cancelling or relisting never evaluates; interval changes never bring the refresh forward; splits cannot launder provenance; the bonus is rolled per evaluation from its seed and never stored; vendor arbitrage is blocked both ways (above); a successful sale is removed in the same step it is paid, so it cannot pay twice; prices, deposits and payouts are capped at 2^31 - 1 copper; conjured items can no longer be listed (they could before).

**Browsing (user request 2026-12-18).** The Browse page has Category (Weapons, Armor, Bags, Consumables, Trade goods, Ammo, Quivers, Recipes, Reagents, Misc), Type (the weapon, armor and recipe subclasses), Rarity (Green+, Blue+, Purple: this quality or better, as the 1.12 auction house) and Sort (cheapest or dearest per unit, rarest, lowest level, ending soonest) buttons; each tap moves to the next choice and searches again. The order is an optional byte after CMSG_AUCTION_LIST_ITEMS that the offline server reads (a 1.12 server ignores it) and applies to the whole result before paging.

Status: A-H implemented and host verified (`ONLY_AH=1`, 104 checks). Device verification pending: run `.dbg ahtest` on the Vita, then play through a refresh.
