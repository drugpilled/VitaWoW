#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Per-character hotbars, one saves folder", "Hotbar layouts and companion keys are now kept separately for online and offline characters (and per server, realm and class), so a same-named character no longer inherits another's spells. Layouts, offline saves and settings now all live in ux0:data/wowvita/saves/ for easy backup; existing files move there automatically. No reconvert needed."},
    {"Companion tank positioning", "Idle tank companions now stand to your right instead of in front of you, keeping the camera clear; they still lead while you move. No reconvert needed."},
    {"Companion mounts", "When you mount up, your companions summon their own race's mount and ride with you, keeping up even on an epic mount. They dismount when you do, and when combat starts. No reconvert needed."},
    {"Bowstring, quiver and draw sound", "Bows now show the string drawn while aiming and shooting, your quiver or ammo pouch is worn with a matching ranged weapon, and drawing a bow makes its pullback sound. Other shooters' shots are heard positionally. Reconvert required."},
    {"Mounted NPC grounding", "NPCs on mounts now stand on the real floor like other NPCs instead of floating above it. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
