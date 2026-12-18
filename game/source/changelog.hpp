#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Auction house filters and sorting", "Browse by category, weapon, armor or recipe type and rarity (Green+, Blue+, Purple), and sort by price, rarity, level or time left."},
    {"Auction house market", "Each faction's auction house is restocked every 2 hours of play at historical prices. Your auctions can sell at each restock, and items you crafted are valued 10-20% higher."},
    {"Data compatibility - build 1258", "The client warns when converted world data is outdated. The warning can be dismissed for the session."},
    {"Ranged combat and ammunition", "Ammunition selection and thrown weapon consumption have been improved, including stack counts and durability."},
    {"Regional companion recruitment", "Innkeepers recruit companions from local races, following faction and class restrictions."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
