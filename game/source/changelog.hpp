#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"World rendering and sound", "Skip empty model passes, combine compatible draws and avoid repeated sound lookups in crowds. No reconvert needed."},
    {"Character selection", "Released spirits appear translucent and blue on the character selection screen. No reconvert needed."},
    {"Grass fade parity", "Grass now uses the renderer's normal fade pass instead of appearing at full opacity when it enters range. No reconvert needed."},
    {"Large hotbar windows", "The header enlarge button now switches one larger layout across every hotbar page, submenu and the on-screen keyboard. No reconvert needed."},
    {"Terrain and shader updates", "Faster terrain lookups and fewer repeated shader calculations while moving and drawing crowds. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
