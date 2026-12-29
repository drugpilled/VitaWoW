#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Jumping into slopes, the edges", "Jumping up a slope could still slip under it at the edges: at a ramp's side or corner, where only part of your footing met the slope, or where the next piece of ground was still loading. The whole footing is checked now, an unfinished check holds the jump instead of letting it enter blind, and crossing a ramp lands you on it rather than on a floor underneath it. No reconvert needed."},
    {"Dark mode frames are back as they were", "The steel window frames added for dark mode have been taken out again: they changed the look of windows, panels and buttons for the worse and still left the outermost gold wrapping in place. Dark mode is back to how it was before that change, and quest marks stay gold. No reconvert needed."},
    {"Tidier converter, tidier updates", "The converter window has lost its five buttons for small data updates: those updates are scripts only now, in an updates folder of their own in the converter download, each named for the data revision it updates to (for example updates/update-spells-r29-vita.cmd). Only the five newest scripts are kept; older ones rotate out. Drop your WoW Data folder on a script to run it. No reconvert needed."},
    {"The crash at the start is fixed", "Build 2449 crashed as soon as it was opened. The cause was moving the drawing to a processor core of its own, which is switched off again until it works on a real Vita. No reconvert needed."},
    {"Missing spell effects are back", "Every spell effect made only of sparks or glows was left out of the game's data: the green glow round your hands while using the Hearthstone, the fire in a mage's hands, the light of healing spells and many others. They are all shown again."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
