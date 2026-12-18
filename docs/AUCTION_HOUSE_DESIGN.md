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
- [ ] Inspect offline AH, auction bot generation/purchasing, faction separation, deposits, fees, expiration, mail and save serialization.
- [ ] Identify reusable functionality and obsolete logic.
- [ ] Audit profession creation paths, creator metadata, stack handling and provenance persistence.

### B — Historical catalog
- [ ] Identify historical datasets, normalize prices and map Vanilla item IDs.
- [ ] Establish fallback valuation, eligibility, selection weights, stack profiles and monetary volatility curve.
- [ ] Export compact runtime catalog.

### C — Generation
- [ ] Implement independent markets, weighted sampling, stack quantities and randomized prices.
- [ ] Profile market size and lazy generation.
- [ ] Preserve search/browse, purchases and removal; generated stock must not gain crafted provenance.

### D — Refresh
- [ ] Implement active-gameplay timer, configurable interval and two-hour default.
- [ ] Replace generated stock; preserve unexpired player auctions.
- [ ] Process markets with active player auctions even when closed.
- [ ] Prevent offline progression, access/restart/configuration-triggered extra evaluations.

### E — Sales
- [ ] Implement reference valuation, current stock price reuse, fallback rolls and per-unit comparison.
- [ ] Implement approved probability formula.
- [ ] No immediate listing evaluation; exactly one evaluation per active auction per scheduled refresh.
- [ ] Preserve failed auctions; settle successful ones through mail with fees; verify expiration/returns.

### F — Crafting bonus
- [ ] Identify qualifying creation events and record provenance; exclude gathering, loot and purchases.
- [ ] Implement uniform 10–20% bonus after ordinary valuation and before sale probability.
- [ ] Reroll only at scheduled evaluations; prevent compounding.
- [ ] Preserve provenance across inventory/bank/auction operations, cancellation and returns.
- [ ] Implement safe mixed-provenance stacks.
- [ ] Verify vendor prices and actual asking-price payment remain unchanged.

### G — Persistence and exploits
- [ ] Persist market state, timer, removed stock, player auctions, generation/transaction state and crafted provenance.
- [ ] Prevent duplicate rolls/payments and cancellation/relisting or interval-change exploits.
- [ ] Audit arbitrage, provenance exploits and save compatibility.

### H — Automated testing and Vita acceptance
Implement isolated `.dbg ahtest` fixtures without modifying actual player inventory, gold, auctions or save.
- [ ] Eligibility, weighted distribution, historical baseline, volatility, stack quantities, independent markets and purchases.
- [ ] Guaranteed sales at/below value and statistical probability curve verification.
- [ ] No listing/cancellation/relisting rolls; exactly one evaluation per refresh; newly refreshed reference prices; closed markets; expiration; payments/fees; invalid prices.
- [ ] Qualifying crafting provenance and ineligible acquisitions; uniform bonus within 10–20%; applies to existing and rolled prices; correct adjusted odds and guaranteed threshold; rerolls without compounding.
- [ ] Mixed-stack split/merge, inventory/bank/auction transfers, cancellation/expiration returns, save/load provenance; unchanged vendor prices and payment.
- [ ] Timer, offline inactivity, save consistency, duplicate prevention, market generation performance and provenance overhead.
- [ ] Host regressions, Vita compilation and physical hardware profiling.

## 11. Outstanding balancing decisions
Historical dataset availability/coverage and normalization; fallback valuation; exact volatility thresholds/curve; market size; category/item weights; multiple-listing reference price; stack distribution; refresh interval limits; offline auction expiration semantics; mixed-provenance representation/valuation and older save compatibility. The 10–20% crafting bonus and 8.1/1.63 sale curve are approved, not provisional.

## 12. Excluded systems
No pseudoplayer integration, economic agents, buyer/seller budgets, supply-and-demand modeling, simulated production, inflation tracking, offline market activity, immediate listing evaluations, sale evaluations outside scheduled refreshes or autonomous trading between generated participants. No crafting bonus for ordinary purchased/gathered goods or vendor prices.

Status: design approved in principle; implementation and historical data audit pending.
