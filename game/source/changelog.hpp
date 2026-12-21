#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Capital city music", "Undercity and Ironforge now use their city music and ambience when inside the city. No reconvert needed."},
    {"World and audio performance", "Speed up lighting, shadows, tile loading, quest tracking, spell effects and sound mixing. No reconvert needed."},
    {"Online transmog", "Use /transmog to preview and apply acquired appearances locally without a fee; single-player outfit prices now scale with outfit value."},
    {"Crowds and streaming", "Reuse bone data and speed up worn gear, spell attachment points and nearby asset loading. No reconvert needed."},
    {"Cities and crowds", "Reuse draw commands for static buildings and pick nearby characters without sorting the entire crowd. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
