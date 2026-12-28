#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Jumping up a sloped bridge no longer drops you into it", "Jumping while running up a steep bridge or ramp, above all on a mount, could carry you into the slope and through it, because the ground was only looked for on the way down. You now land on the slope if it rises faster than your jump. No reconvert needed."},
    {"No more green and red crystals in place of characters", "While your character's body was still being read, a large green crystal stood in its place, and a target or an aura could show as a floating mark with nobody under it. Now nothing is shown until the body is there. A body that failed to load, for example when memory was short in a big city, used to stay away for good; it is now tried again after a moment. No reconvert needed."},
    {"Offline world: a slowdown on every frame is gone", "With the offline world loaded, the game measured its free memory in a way that got very slow, about 66 of every 100 ms on the Vita, in every place and even on the login screen. It now knows the answer without that search, and loading the world no longer leaves memory in thousands of small pieces. No reconvert needed."},
    {"Fewer characters at once in busy places", "Since the Booty Bay update, lamps, crates and signs gave up their places in the crowd limit to people, so cities and villages drew up to four times as many animated characters as before. The limit counts the nearest things again, as it did before, and characters still do not flicker in and out as you move. Models of characters you have just left behind are also dropped from memory sooner. No reconvert needed."},
    {"Faster cities, caves and other crowded places", "The game did far too much work deciding who can see whom wherever many characters or companions are about, and asked nearby quest givers for their marks again every frame. That extra work is gone; what characters can and cannot see is unchanged. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
