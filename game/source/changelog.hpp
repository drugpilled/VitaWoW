#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Rear touchpad: four quarters, no dead areas", "The rear touchpad is now four equal quarters with nothing left out: top-left L2, top-right R2, bottom-left L3, bottom-right R3. Before, the top and bottom edges and a cross through the middle counted for nothing, so the rear triggers of a grip case could press the pad and miss. Every press anywhere on the pad now lands in one quarter. No reconvert needed."},
    {"Less pop-in at a distance", "Bushes, rocks and trees used to vanish all at once at their distance limit, buildings swapped to their far stand-in in one frame, and detail levels changed with a visible jump. Now things dissolve over the last stretch of their range, buildings cross-fade into the stand-in, and detail levels blend instead of cutting. Grass and crowds also hold on to what is already drawn instead of swapping at their limits. No reconvert needed."},
    {"A test for what slows the game down", "New command for the offline world: .dbg profiler floor. Your character stands in Goldshire, Stormwind, Ironforge, Undercity and Orgrimmar in turn while parts of the picture and the game are switched off for a few seconds each, and the time each part takes is written to perf_events.txt. It runs for about seven minutes; the screen going black or losing parts is meant to happen, and everything is on again at the end. No reconvert needed."},
    {"Less work for far-off objects", "Every frame the game looked at thousands of small things in a city, such as crates, lamps and plants, only to find that they were too far away to be drawn. They are now passed over in one quick step, which leaves more time for the rest of the frame. What you see is the same as before. No reconvert needed."},
    {"No more crash after re-entering the offline world", "Leaving the offline world for the main menu and opening it again without closing the game could crash it a while later, in the middle of normal play. The ships and zeppelins were still following routes from the visit before, which were gone from memory. They are now set up fresh each time you enter. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
