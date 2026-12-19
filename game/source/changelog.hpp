#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Performance profiling expanded", "The .dbg profiler test now visits Stormwind and Ironforge in addition to the existing locations and reports hitches per minute. City decoration batch preparation uses fewer CPU calculations. No reconvert needed."},
    {"Missing map data is reported", "If the data for a continent or dungeon is missing or from another conversion (for example no map1.w3dp for Kalimdor), the game now says so on screen and in the log, instead of leaving you with a detached camera and no character. No reconvert needed."},
    {"No more night flicker in Stormwind", "At night in Stormwind, trees, signs and the fountain no longer flicker between bright and dark as the camera moves. The game thought the camera was inside a building near the canals and kept switching them to indoor light. No reconvert needed."},
    {"Dungeon doors open by hand", "Doors like the ones in the Deadmines past Rhahk'zor, Sneed and Gilnid can now be opened and closed by hand, online and offline, as on the PC. Only doors that need a key you do not carry, or that the game marks as not usable, stay shut. No reconvert needed."},
    {"Bows are drawn when shooting", "Shooting a bow now plays the full shot: the string is pulled back, then loosed, for you, companions and creatures, instead of only the release. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
