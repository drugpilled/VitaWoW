#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Bow load animation", "Shooting a bow or gun now follows the original cycle - reach for the arrow, notch and pull, hold at full draw, loose, then load again - instead of a weapon-swap reach covering the load. The bow draw sound is removed. Reconvert required."},
    {"NPC name toggle", "Settings > Interface > NPC names (bottom row, beside Class icons) turns NPC and mob names off; your target still shows its name, and holding L2 or R2 brings all names back while held (Settings > Interface > Navigation / more > L2/R2 names). Player names are unaffected. No reconvert needed."},
    {"Undead female upper legs", "Undead female characters no longer render with missing thighs: their trousers mesh is now selected directly instead of through a coverage check that could leave the upper legs out. No reconvert needed."},
    {"NPC name toggle", "Settings > Interface > NPC names turns NPC and mob names off; your target still shows its name, and holding L2 or R2 brings all names back while held (Settings > Interface > Navigation / more > L2/R2 names). Player names are unaffected. No reconvert needed."},
    {"Minimap zoom slider", "Hold the minimap for a second and a slider appears in the middle of the screen to zoom the minimap in and out; hold the minimap again to close it. A short tap still opens the map. The zoom is remembered. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
