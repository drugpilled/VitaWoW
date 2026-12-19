#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Floor light in tree and cave rooms", "Characters and creatures under a roof now take their floor's baked colour even in rooms the game does not mark as interior, such as the tree interiors of Aldrassil in Teldrassil, not only in Undercity-style halls."},
    {"Characters take the floor's colour", "Inside Undercity and other buildings, you, companions and creatures are now lit by the colour of the floor they stand on, taken from the building's own baked lighting, so they match the walls and furniture around them as you walk from room to room. Lamps near them still add their glow. .dbg charlight shows how many characters use it."},
    {"Furniture and character room light", "Indoor furniture is now lit the way the original game does it: the building's own base light plus the furniture's colour, so identical crates and barrels no longer differ sharply and the Undercity signs sit with the walls. Inside Undercity (its halls under the ground included) and other furnished buildings, you, companions and creatures take the room's colour at normal brightness instead of the outdoor sun, plus the glow of nearby lamps. Loose barrels and crates with no colour of their own take the room light too. .dbg charlight off / on switches the character part."},
    {"Undercity crates and shared furniture", "Furniture that two rooms (or a room and the street) share, such as the crates in Undercity, now takes the room colour instead of bright outdoor sunlight."},
    {"Pet taunts, Deadmines, night elf jumps", "Growl, Bite, Claw and the other focus abilities of hunter pets now work (they always failed for lack of focus), and pets get their focus back over time. Monsters now turn on whoever has the most threat, so a pet's Growl or Torment and a tank's threat pull them off you. In the Deadmines, Sneed jumps out of his Shredder again, so the doors past him open. Night elves (and other models that have one) sometimes somersault when they jump, as in the original game."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
