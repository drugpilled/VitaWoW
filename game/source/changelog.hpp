#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"City rendering", "Repeated draws reuse clean GPU buffers and recent shader programs. The profiler reports buffer cache hits for each area. No reconvert needed."},
    {"HUD durability scaling", "The durability indicator now follows the HUD scale independently of the touch-button scale. No reconvert needed."},
    {"Static geometry streaming", "Terrain and static meshes now reuse complete GPU buffers across their draw ranges instead of repeatedly uploading individual sections. No reconvert needed."},
    {"Quest tracking on minimap", "Tracked quests now show objective locations as colored blips on the minimap, and creatures that satisfy a kill objective are highlighted in red. A compass button on the quest page toggles tracking. No reconvert needed."},
    {"Worn lighting and mark hotkeys", "Helmets and weapons now pick up the same lamp light as the body. Online Focus / CC marks can be bound to the rear touchpad. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
