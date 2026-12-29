#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Dark mode frames are back as they were", "The steel window frames added for dark mode have been taken out again: they changed the look of windows, panels and buttons for the worse and still left the outermost gold wrapping in place. Dark mode is back to how it was before that change, and quest marks stay gold. No reconvert needed."},
    {"Tidier converter, tidier updates", "The converter window has lost its five buttons for small data updates: those updates are scripts only now, in an updates folder of their own in the converter download, each named for the data revision it updates to (for example updates/update-spells-r29-vita.cmd). Only the five newest scripts are kept; older ones rotate out. Drop your WoW Data folder on a script to run it. No reconvert needed."},
    {"The crash at the start is fixed", "Build 2449 crashed as soon as it was opened. The cause was moving the drawing to a processor core of its own, which is switched off again until it works on a real Vita. No reconvert needed."},
    {"Missing spell effects are back", "Every spell effect made only of sparks or glows was left out of the game's data: the green glow round your hands while using the Hearthstone, the fire in a mage's hands, the light of healing spells and many others. They are all shown again."},
    {"Water changes with the hour and the zone", "Lakes, rivers and the sea now take the colours the original game gives them for the hour of the day, from morning to night, in the shallows and in the deep, and each zone's water is as clear or as murky as it should be. Until now they had one colour for noon that only got darker."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
