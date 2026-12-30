#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"No more crash after re-entering the offline world", "Leaving the offline world for the main menu and opening it again without closing the game could crash it a while later, in the middle of normal play. The ships and zeppelins were still following routes from the visit before, which were gone from memory. They are now set up fresh each time you enter. No reconvert needed."},
    {"Dark mode menu frame matches", "In dark mode the menu window kept its bright gold border while everything inside it was dark steel. Just that border and its drag bar are steel now, with the same frame shape; buttons and quest marks are unchanged. No reconvert needed."},
    {"On-screen chat", "New option: the latest chat messages, up to five, on the left of the screen, across from the durability figure, so you can follow the chat without opening its window. Turn it on in Settings > Interface > Show on screen > Chat; it is off to begin with. Long messages wrap onto more lines, each message fades out after half a minute, and the size follows the HUD size setting. Pet and party frames come first: older messages make way for them, and the chat hides when there is no room left. No reconvert needed."},
    {"No more phantom casting in offline fights", "In the offline world your character kept making a casting gesture during a fight, and your abilities went on cooldown with it, although you were only swinging your weapon. Hidden effects of the game, such as the one that marks a dodge, parry or block, were shown as spells of your own. Now only what you cast yourself does that. No reconvert needed."},
    {"Jumping into slopes, the edges", "Jumping up a slope could still slip under it at the edges: at a ramp's side or corner, where only part of your footing met the slope, or where the next piece of ground was still loading. The whole footing is checked now, an unfinished check holds the jump instead of letting it enter blind, and crossing a ramp lands you on it rather than on a floor underneath it. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
