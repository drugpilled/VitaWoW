#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Bowstring, quiver and draw sound", "Bows now show the string drawn while aiming and shooting, your quiver or ammo pouch is worn with a matching ranged weapon, and drawing a bow makes its pullback sound. Other shooters' shots are heard positionally. Reconvert required."},
    {"Character grounding", "Undead female legs use a verified alternate trousers mesh when upper-leg geometry is absent. Nearby stationary NPCs recover from floating above real floors. No reconvert needed."},
    {"Original compass quest marker", "Restored the original gold quest glyph at the current compass marker position. No reconvert needed."},
    {"Building floor and bow fixes", "Walking and falling now account for the edge of the character footprint on building floors. Bow shots preserve animated upper-body draws. No reconvert needed."},
    {"Night Elf jump variations", "Player models retain the original jump variation frequencies, restoring occasional somersaults. Reconvert required."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
