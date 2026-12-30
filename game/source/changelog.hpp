#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Rear touchpad: four quarters, no dead areas", "The rear touchpad is now four equal quarters with nothing left out: top-left L2, top-right R2, bottom-left L3, bottom-right R3. Before, the top and bottom edges and a cross through the middle counted for nothing, so the rear triggers of a grip case could press the pad and miss. Every press anywhere on the pad now lands in one quarter. No reconvert needed."},
    {"Less pop-in at a distance", "Bushes, rocks and trees used to vanish all at once at their distance limit, buildings swapped to their far stand-in in one frame, and detail levels changed with a visible jump. Now things dissolve over the last stretch of their range, buildings cross-fade into the stand-in, and detail levels blend instead of cutting. Grass and crowds also hold on to what is already drawn instead of swapping at their limits. No reconvert needed."},
    {"No more crash after re-entering the offline world", "Leaving the offline world for the main menu and opening it again without closing the game could crash it a while later, in the middle of normal play. The ships and zeppelins were still following routes from the visit before, which were gone from memory. They are now set up fresh each time you enter. No reconvert needed."},
    {"Dark mode menu frame matches", "In dark mode the menu window kept its bright gold border while everything inside it was dark steel. Just that border and its drag bar are steel now, with the same frame shape; buttons and quest marks are unchanged. No reconvert needed."},
    {"On-screen chat", "New option: the latest chat messages, up to five, on the left of the screen, across from the durability figure, so you can follow the chat without opening its window. Turn it on in Settings > Interface > Show on screen > Chat; it is off to begin with. Long messages wrap onto more lines, each message fades out after half a minute, and the size follows the HUD size setting. Pet and party frames come first: older messages make way for them, and the chat hides when there is no room left. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
