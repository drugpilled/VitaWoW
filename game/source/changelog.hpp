#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Safer terrain movement", "Walking and swimming now wait for the world collision data before moving through an unfinished tile. Corrupt terrain and collision data are rejected before use, and temporary read or allocation failures are retried without flooding the loader. Collision near your feet is protected even when the camera looks elsewhere. Teleports and logins wait for verified destination collision even if the loading screen times out. Passengers on a newly arrived ship or zeppelin stay at their offset until its deck supports them. Movement alternatives are swept separately, and falls stop at verified surfaces instead of passing through or snapping to a different floor."},
    {"Indoor rule matches the game", "Furniture in building rooms that the game lights indoors but does not label as interior, such as Teldrassil's tree rooms, now gets the room light instead of outdoor sun."},
    {"Floor light in tree and cave rooms", "Characters and creatures under a roof now take their floor's baked colour even in rooms the game does not mark as interior, such as the tree interiors of Aldrassil in Teldrassil, not only in Undercity-style halls."},
    {"Characters take the floor's colour", "Inside Undercity and other buildings, you, companions and creatures are now lit by the colour of the floor they stand on, taken from the building's own baked lighting, so they match the walls and furniture around them as you walk from room to room. Lamps near them still add their glow. .dbg charlight shows how many characters use it."},
    {"Furniture and character room light", "Indoor furniture is now lit the way the original game does it: the building's own base light plus the furniture's colour, so identical crates and barrels no longer differ sharply and the Undercity signs sit with the walls. Inside Undercity (its halls under the ground included) and other furnished buildings, you, companions and creatures take the room's colour at normal brightness instead of the outdoor sun, plus the glow of nearby lamps. Loose barrels and crates with no colour of their own take the room light too. .dbg charlight off / on switches the character part."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");

