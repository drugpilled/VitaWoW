#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Simplified Vita settings", "Removed unsupported Classic controls, screen and rear modifiers, and alternate screen layouts. Forever controls, physical L/R modifiers and WoW layout are now enforced."},
    {"Camera and raid fixes", "The closest third-person camera stop no longer clips into the character's front. Zul'Gurub: Thekal's tiger form can be killed. Naxxramas: Heigan stays in place when you are ported away from his platform."},
    {"Light sources - data outdated, please reconvert", "The original Vanilla light sources are now read into the world data, with .dbg lights tools to inspect them. They do not change the picture yet. Data outdated: please reconvert your world data to get them."},
    {"Auction house filters and sorting", "Browse by category, weapon, armor or recipe type and rarity (Green+, Blue+, Purple), and sort by price, rarity, level or time left."},
    {"Auction house market", "Each faction's auction house is restocked every 2 hours of play at historical prices. Your auctions can sell at each restock, and items you crafted are valued 10-20% higher."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
