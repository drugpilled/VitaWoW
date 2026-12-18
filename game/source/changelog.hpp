#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Simplified realm rules", "Removed drowning, fall damage, social aggro, raid allies and raid size switches. Beneficial experience, rested experience and loot multipliers are capped at 2x. No reconvert needed."},
    {"Bank works like the original", "Deposits and withdrawals fill your existing stacks first, and herb, soul and ammo bags in the bank take their goods first. An empty bank bag can be taken back out: pick it and tap Bag to bags. Bankers who also take a quest offer the bank in their menu. A bind-on-equip bag becomes soulbound once it sits in a bag slot. No reconvert needed."},
    {"Simplified Vita settings", "Removed unsupported Classic controls, screen and rear modifiers, and alternate screen layouts. Forever controls, physical L/R modifiers and WoW layout are now enforced."},
    {"Camera and raid fixes", "The closest third-person camera stop no longer clips into the character's front. Zul'Gurub: Thekal's tiger form can be killed. Naxxramas: Heigan stays in place when you are ported away from his platform."},
    {"Light sources - data outdated, please reconvert", "The original Vanilla light sources are now read into the world data, with .dbg lights tools to inspect them. They do not change the picture yet. Data outdated: please reconvert your world data to get them."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
