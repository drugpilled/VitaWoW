#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Crash fixed when memory runs short", "The game closed by itself when it wanted to load distant scenery and found no memory left for it. It now leaves that scenery out until there is room again, and stops loading it early when memory is nearly full, so the rest of the game keeps what it needs. The loaders of the world around you no longer crash this way either. No reconvert needed."},
    {"Your character no longer goes missing after a teleport", "After a teleport your own character could stay invisible. With the crowd limit set to 10 or 20, others standing nearer to the camera could take every place and keep it; your character and its mount now always have one. And a character or creature model that fails to load on arrival, for want of memory or after a failed read, is now loaded again after a moment instead of staying invisible for as long as it is in view. No reconvert needed."},
    {"Offline world: a slowdown on every frame is gone", "With the offline world loaded, the game measured its free memory in a way that got very slow, about 66 of every 100 ms on the Vita, in every place and even on the login screen. It now knows the answer without that search, and loading the world no longer leaves memory in thousands of small pieces. No reconvert needed."},
    {"Fewer characters at once in busy places", "Since the Booty Bay update, lamps, crates and signs gave up their places in the crowd limit to people, so cities and villages drew up to four times as many animated characters as before. The limit counts the nearest things again, as it did before, and characters still do not flicker in and out as you move. Models of characters you have just left behind are also dropped from memory sooner. No reconvert needed."},
    {"Faster cities, caves and other crowded places", "The game did far too much work deciding who can see whom wherever many characters or companions are about, and asked nearby quest givers for their marks again every frame. That extra work is gone; what characters can and cannot see is unchanged. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
