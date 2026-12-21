#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Crowds and streaming", "Reuse bone data and speed up worn gear, spell attachment points and nearby asset loading. No reconvert needed."},
    {"Cities and crowds", "Reuse draw commands for static buildings and pick nearby characters without sorting the entire crowd. No reconvert needed."},
    {"Terrain and animation", "Check terrain visibility alongside scene preparation and use Vita vector instructions to animate characters. No reconvert needed."},
    {"World rendering and sound", "Skip empty model passes, combine compatible draws and avoid repeated sound lookups in crowds. No reconvert needed."},
    {"Online transmog", "Use /transmog to preview and apply acquired appearances locally without a fee; single-player outfit prices now scale with outfit value."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
