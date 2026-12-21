#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Character grounding", "Undead female legs use a verified alternate trousers mesh when upper-leg geometry is absent. Nearby stationary NPCs recover from floating above real floors. No reconvert needed."},
    {"Original compass quest marker", "Restored the original gold quest glyph at the current compass marker position. No reconvert needed."},
    {"Building floor and bow fixes", "Walking and falling now account for the edge of the character footprint on building floors. Bow shots preserve animated upper-body draws. No reconvert needed."},
    {"Night Elf jump variations", "Player models retain the original jump variation frequencies, restoring occasional somersaults. Reconvert required."},
    {"World fade and LOD transitions", "Streamed terrain, world objects, effects and LOD changes now cross-fade instead of appearing or switching abruptly. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
