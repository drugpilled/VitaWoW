#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"A test for what slows the game down", "New command for the offline world: .dbg profiler floor. Your character stands in Goldshire, Stormwind, Ironforge, Undercity and Orgrimmar in turn while parts of the picture and the game are switched off for a few seconds each, and the time each part takes is written to perf_events.txt. It runs for about seven minutes; the screen going black or losing parts is meant to happen, and everything is on again at the end. No reconvert needed."},
    {"Less work for far-off objects", "Every frame the game looked at thousands of small things in a city, such as crates, lamps and plants, only to find that they were too far away to be drawn. They are now passed over in one quick step, which leaves more time for the rest of the frame. What you see is the same as before. No reconvert needed."},
    {"No more crash after re-entering the offline world", "Leaving the offline world for the main menu and opening it again without closing the game could crash it a while later, in the middle of normal play. The ships and zeppelins were still following routes from the visit before, which were gone from memory. They are now set up fresh each time you enter. No reconvert needed."},
    {"Dark mode menu frame matches", "In dark mode the menu window kept its bright gold border while everything inside it was dark steel. Just that border and its drag bar are steel now, with the same frame shape; buttons and quest marks are unchanged. No reconvert needed."},
    {"On-screen chat", "New option: the latest chat messages, up to five, on the left of the screen, across from the durability figure, so you can follow the chat without opening its window. Turn it on in Settings > Interface > Show on screen > Chat; it is off to begin with. Long messages wrap onto more lines, each message fades out after half a minute, and the size follows the HUD size setting. Pet and party frames come first: older messages make way for them, and the chat hides when there is no room left. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
