#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Tram passenger support", "Carriage floors and passenger ownership now share the physical deck boundary; verified station support permits disembarkation. The converter checks the carriage's visible floor against its collision deck. Reconvert needed."},
    {"Online companion hotkeys", "Rear-touch companion assignments now use Microbot's online focus and crowd-control commands while preserving offline companion commands. No reconvert needed."},
    {"Ayamiss landing movement", "Ayamiss now resumes melee approach movement after landing instead of remaining held in her airborne ranged stance. No reconvert needed."},
    {"Correct NPC titles after reconnecting", "Creature details are queried again when joining a new session, so stale titles from another realm do not hide the offline Transmogrifier. No reconvert needed."},
    {"More reliable action animations", "Action release animations now take precedence over ordinary swings and survive brief animation conflicts. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
