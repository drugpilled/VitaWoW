#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Building floor and bow fixes", "Walking and falling now account for the edge of the character footprint on building floors. Bow shots preserve animated upper-body draws. No reconvert needed."},
    {"Night Elf jump variations", "Player models retain the original jump variation frequencies, restoring occasional somersaults. Reconvert required."},
    {"World fade and LOD transitions", "Streamed terrain, world objects, effects and LOD changes now cross-fade instead of appearing or switching abruptly. No reconvert needed."},
    {"Undead female leg rendering", "Character models retain their available baseline leg mesh when the common leg geoset is absent, preventing missing upper legs. No reconvert needed."},
    {"Underground movement", "Removed speculative movement barriers globally: missing floor support no longer blocks wall-free walking or swimming; uncertain descent retains height. Actual walls and doors still collide. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
