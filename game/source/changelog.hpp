#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Companion mounts", "When you mount up, your companions summon their own race's mount and ride with you, keeping up even on an epic mount. They dismount when you do, and when combat starts. No reconvert needed."},
    {"Mounted NPC grounding", "NPCs on mounts now stand on the real floor like other NPCs instead of floating above it. No reconvert needed."},
    {"Character grounding", "Undead female legs use a verified alternate trousers mesh when upper-leg geometry is absent. Nearby stationary NPCs recover from floating above real floors. No reconvert needed."},
    {"Original compass quest marker", "Restored the original gold quest glyph at the current compass marker position. No reconvert needed."},
    {"Building floor and bow fixes", "Walking and falling now account for the edge of the character footprint on building floors. Bow shots preserve animated upper-body draws. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
