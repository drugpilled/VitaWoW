#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"World fade and LOD transitions", "Streamed terrain, world objects, effects and LOD changes now cross-fade instead of appearing or switching abruptly. No reconvert needed."},
    {"Undead female leg rendering", "Character models retain their available baseline leg mesh when the common leg geoset is absent, preventing missing upper legs. No reconvert needed."},
    {"Underground movement", "Fix false collision barriers in cellars and crypts. No reconvert needed."},
    {"Bow draw animation", "Bow shots now retain and play the full draw-and-release animation for Night Elf and other player models. Reconvert required."},
    {"Complete player animations", "Player race models now retain every source animation sequence instead of budget-dropping emotes, combat states or other animations. Reconvert required."},
    {"World and audio performance", "Speed up lighting, shadows, tile loading, quest tracking, spell effects and sound mixing. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
