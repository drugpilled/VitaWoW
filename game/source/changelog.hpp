#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"More reliable action animations", "Action release animations now take precedence over ordinary swings and survive brief animation conflicts. No reconvert needed."},
    {"Armor set tooltips", "Set items now show their set name, equipped pieces (excluding unresolved slots) and bonus requirements. Long tooltips can be scrolled. Reconvert needed for complete set information."},
    {"Terrain tile seam traversal", "Fixed tiny numerical gaps between adjacent terrain tiles that could block walking even when both tiles were solid. Genuine holes and unavailable collision remain blocked. No reconvert needed."},
    {"Swimming combat posture", "Attacking with a bow underwater now preserves swimming posture instead of standing upright. Land combat animations resume on shore. No reconvert needed."},
    {"Smoother GPU buffer updates", "Updating graphics buffers now skips unrelated cached mesh views in large streaming pools instead of scanning every view on each narrow memory flush. Visual detail is unchanged. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
