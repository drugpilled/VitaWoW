#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Bow draw animation", "Bow shots now retain and play the full draw-and-release animation for Night Elf and other player models. Reconvert required."},
    {"Complete player animations", "Player race models now retain every source animation sequence instead of budget-dropping emotes, combat states or other animations. Reconvert required."},
    {"World and audio performance", "Speed up lighting, shadows, tile loading, quest tracking, spell effects and sound mixing. No reconvert needed."},
    {"Online transmog", "Use /transmog to preview and apply acquired appearances locally without a fee; single-player outfit prices now scale with outfit value."},
    {"Quest compass tracking", "Quest markers now sit on the compass, use a compass quest button, and switch to turn-in guidance when objectives are complete. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
