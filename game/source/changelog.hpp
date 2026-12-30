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
    {"Tank companion stays beside you", "Your tank companion now runs at your right side instead of running into you and shuffling over. No reconvert needed."},
    {"Relics equip again", "Paladins, druids and shamans can equip their libram, idol or totem again. No reconvert needed."},
    {"Faster everywhere", "The game should run smoother in every place, not only in cities. What you see is unchanged. No reconvert needed."},
    {"Rear touchpad: four quarters", "Every press on the rear touchpad now counts: top-left L2, top-right R2, bottom-left L3, bottom-right R3. Grip-case triggers should no longer miss. No reconvert needed."},
    {"Less pop-in", "Bushes, rocks, trees and buildings now fade in and out at a distance instead of appearing or vanishing all at once. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
