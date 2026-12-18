#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Holiday fixes", "Winter Revelers, Hallow's End costumes and Polymorph now change the character model (Revelers were white). Hallowed Wands, Uther's and Grom's Tribute and Elune's Blessing work, and Lunar Festival Revelers keep their own models. Using the Holly Preserver without its quest shows a short line instead of nothing. The closest third-person camera stop is pulled back so your whole character fits on screen. No reconvert needed."},
    {"L2/R2 companion keys", "Turn on Settings > Interface > Navigation / more > Back touch to use the rear touchpad as L2 (left half) and R2 (right half), with both halves as a third set. Hold one and the D-pad and face buttons give companion orders instead of spells, with purple indicators (L1/R1 stay gold). To assign: open Companions > Orders, hold L2 or R2, tap an order, then press a button. Saved per character. No reconvert needed."},
    {"Bank window tidied", "The six bank bag slots are now one size and say what they are: a bag, an empty bought slot (tap it to pick a bag to put there) or a slot not bought yet. The bag slots and the item grid are centred and line up. No reconvert needed."},
    {"Simplified realm rules", "Removed drowning, fall damage, social aggro, raid allies and raid size switches. Beneficial experience, rested experience and loot multipliers are capped at 2x. No reconvert needed."},
    {"Bank works like the original", "Deposits and withdrawals fill your existing stacks first, and herb, soul and ammo bags in the bank take their goods first. An empty bank bag can be taken back out: pick it and tap Bag to bags. Bankers who also take a quest offer the bank in their menu. A bind-on-equip bag becomes soulbound once it sits in a bag slot. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
