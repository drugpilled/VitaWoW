#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Crowd rendering", "Reuse visible outfit pieces and distant animation poses in busy areas. No reconvert needed."},
    {"Nightly installation", "Repacked the LiveArea artwork as smaller indexed PNGs for Vita installation. No reconvert needed."},
    {"City rendering", "Repeated draws reuse clean GPU buffers and recent shader programs. The profiler reports buffer cache hits for each area. No reconvert needed."},
    {"HUD durability scaling", "The durability indicator now follows the HUD scale independently of the touch-button scale. No reconvert needed."},
    {"Static geometry streaming", "Terrain and static meshes now reuse complete GPU buffers across their draw ranges instead of repeatedly uploading individual sections. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
