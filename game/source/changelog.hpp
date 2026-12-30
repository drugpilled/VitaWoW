#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Entries are for players, about the player experience only, and short: what changed for
// them, e.g. "the bug which did X is gone". No internals, mechanisms, commands, file names
// or developer detail. A highly technical or developer-only change gets no entry at all.
// Every entry ends with the reconvert line: "No reconvert needed.", "Reconvert needed:
// run the update script <name>.", or "Full reconvert needed."
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Rear touchpad: four quarters", "Every press on the rear touchpad now counts: top-left L2, top-right R2, bottom-left L3, bottom-right R3. Grip-case triggers should no longer miss. No reconvert needed."},
    {"Less pop-in", "Bushes, rocks, trees and buildings now fade in and out at a distance instead of appearing or vanishing all at once. No reconvert needed."},
    {"Smoother cities", "Busy places should run a little smoother. What you see is unchanged. No reconvert needed."},
    {"Offline crash fixed", "The crash that could happen after leaving the offline world and entering it again is gone. No reconvert needed."},
    {"Dark mode frame matches", "In dark mode, the menu window border and drag bar are dark steel instead of bright gold. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
