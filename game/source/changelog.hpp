#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Safer terrain movement", "Walking and swimming now wait for the world collision data before moving through an unfinished tile. Corrupt terrain and collision data are rejected before use, and temporary read or allocation failures are retried without flooding the loader. Collision near your feet is protected even when the camera looks elsewhere. Teleports and logins wait for genuine destination support, not approximate terrain over holes, and verified collision even if the loading screen times out. Passengers on a newly arrived ship or zeppelin stay at their offset until its deck supports them. Movement alternatives are swept separately, and falls stop at verified surfaces instead of passing through or snapping to a different floor. Critical collision can use a private reserve when normal memory allocations fail. Walking checks continuous exact floor coverage, airborne movement checks crossed floors and ceilings, and moving platforms refresh collision before physics. Missing object collision holds movement until the deck returns. .dbg terraintest and .dbg terrainstats provide local collision checks and counters."},
    {"Dungeon doors open by hand", "Doors like the ones in the Deadmines past Rhahk'zor, Sneed and Gilnid can now be opened and closed by hand, online and offline, as on the PC. Only doors that need a key you do not carry, or that the game marks as not usable, stay shut. No reconvert needed."},
    {"Bows are drawn when shooting", "Shooting a bow now plays the full shot: the string is pulled back, then loosed, for you, companions and creatures, instead of only the release. No reconvert needed."},
    {"Mercenary dialogue", "Hired mercenaries now comment on combat, orders, travel and encounters, with racial dialogue and varied responses. No reconvert needed."},
    {"Indoor rule matches the game", "Furniture in building rooms that the game lights indoors but does not label as interior, such as Teldrassil's tree rooms, now gets the room light instead of outdoor sun."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");

