#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Large hotbar windows", "The large-window switch now enlarges text and touch layouts across hotbar pages, submenus and the on-screen keyboard. No reconvert needed."},
    {"Terrain and shader updates", "Faster terrain lookups and fewer repeated shader calculations while moving and drawing crowds. No reconvert needed."},
    {"Outdoor rendering", "Skip distant terrain cells when drawing grass and tree shadows. Share minimap positions across marker layers. No reconvert needed."},
    {"Crowd rendering", "Reuse visible outfit pieces and distant animation poses in busy areas. No reconvert needed."},
    {"Nightly installation", "Repacked the LiveArea artwork as smaller indexed PNGs for Vita installation. No reconvert needed."},
    {"City rendering", "Repeated draws reuse clean GPU buffers and recent shader programs. The profiler reports buffer cache hits for each area. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
