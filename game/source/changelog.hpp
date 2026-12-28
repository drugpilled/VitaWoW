#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"No more red and white star in the Undercity", "The bright red and white star floating in the Undercity's halls marked a mage quest spot that the original game keeps invisible. It and the other hidden quest spots like it around the world are no longer drawn. Their quests still work there. No reconvert needed."},
    {"Jumping up a sloped bridge no longer drops you into it", "Jumping while running up a steep bridge or ramp, above all on a mount, could carry you into the slope and through it, because the ground was only looked for on the way down. You now land on the slope if it rises faster than your jump. No reconvert needed."},
    {"No more green and red crystals in place of characters", "While your character's body was still being read, a large green crystal stood in its place, and a target or an aura could show as a floating mark with nobody under it. Now nothing is shown until the body is there. No reconvert needed."},
    {"Your character no longer goes missing after a teleport", "After a teleport your own character could stay invisible. With the crowd limit set to 10 or 20, others standing nearer to the camera could take every place and keep it; your character and its mount now always have one. And a character or creature model that fails to load on arrival, for want of memory or after a failed read, is now loaded again after a moment instead of staying invisible for as long as it is in view. No reconvert needed."},
    {"Offline world: a slowdown on every frame is gone", "With the offline world loaded, the game measured its free memory in a way that got very slow, about 66 of every 100 ms on the Vita, in every place and even on the login screen. It now knows the answer without that search, and loading the world no longer leaves memory in thousands of small pieces. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
