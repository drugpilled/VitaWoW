#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"A test: drawing on a core of its own", "For those who want to help testing: type .dbg drawthread on in chat, then close the game and open it again. The drawing then runs on a second processor core beside the game, which should raise the frame rate in cities and towns. It is off by default. If a start with it crashes, the next start goes without it by itself; .dbg drawthread off turns it off. No reconvert needed."},
    {"No more phantom casting in offline fights", "In the offline world your character kept making a casting gesture during a fight, and your abilities went on cooldown with it, although you were only swinging your weapon. Hidden effects of the game, such as the one that marks a dodge, parry or block, were shown as spells of your own. Now only what you cast yourself does that. No reconvert needed."},
    {"Jumping into slopes, the edges", "Jumping up a slope could still slip under it at the edges: at a ramp's side or corner, where only part of your footing met the slope, or where the next piece of ground was still loading. The whole footing is checked now, an unfinished check holds the jump instead of letting it enter blind, and crossing a ramp lands you on it rather than on a floor underneath it. No reconvert needed."},
    {"Dark mode frames are back as they were", "The steel window frames added for dark mode have been taken out again: they changed the look of windows, panels and buttons for the worse and still left the outermost gold wrapping in place. Dark mode is back to how it was before that change, and quest marks stay gold. No reconvert needed."},
    {"Tidier converter, tidier updates", "The converter window has lost its five buttons for small data updates: those updates are scripts only now, in an updates folder of their own in the converter download, each named for the data revision it updates to (for example updates/update-spells-r29-vita.cmd). Only the five newest scripts are kept; older ones rotate out. Drop your WoW Data folder on a script to run it. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
