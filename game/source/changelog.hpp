#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"NPC name toggle", "Settings > Interface > NPC names turns NPC and mob names off; your target still shows its name, and holding L2 or R2 brings all names back while held (Settings > Interface > Navigation / more > L2/R2 names). Player names are unaffected. No reconvert needed."},
    {"Bow draw and melee specials", "Aiming a bow now plays the full draw - reach to the quiver, notch the arrow, pull back and hold - until the shot is loosed, instead of standing in the ready stance. Melee specials such as Raptor Strike swing the weapon instead of casting with the hands. No reconvert needed."},
    {"Fourth CPU core (optional)", "With the CapUnlocker plugin installed, Settings > Interface > Navigation / more > Fourth core lets background streaming work use the Vita's fourth CPU core. Off by default, never required: without CapUnlocker the game runs on three cores exactly as before. No reconvert needed."},
    {"Companion emotes", "Emotes from Chat > More > Emotes can be bound to the L2/R2 companion keys like orders. Offline companions sit, kneel, dance, wave, bow, salute and sleep when you do, cheer when you level up, cry for a fallen companion after battle, and roar after a fight now and then. No reconvert needed."},
    {"Per-character hotbars, one saves folder", "Hotbar layouts and companion keys are now kept separately for online and offline characters (and per server, realm and class), so a same-named character no longer inherits another's spells. Layouts, offline saves and settings now all live in ux0:data/wowvita/saves/ for easy backup; existing files move there automatically. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
