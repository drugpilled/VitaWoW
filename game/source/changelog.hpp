#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Performance profiling expanded", "The .dbg profiler test now visits Stormwind and Ironforge in addition to the existing locations and reports hitches per minute. City decoration batch preparation uses fewer CPU calculations. No reconvert needed."},
    {"Mercenary dialogue", "Hired mercenaries now comment on combat, orders, travel and encounters, with racial dialogue and varied responses. No reconvert needed."},
    {"Indoor rule matches the game", "Furniture in building rooms that the game lights indoors but does not label as interior, such as Teldrassil's tree rooms, now gets the room light instead of outdoor sun."},
    {"Floor light in tree and cave rooms", "Characters and creatures under a roof now take their floor's baked colour even in rooms the game does not mark as interior, such as the tree interiors of Aldrassil in Teldrassil, not only in Undercity-style halls."},
    {"Characters take the floor's colour", "Inside Undercity and other buildings, you, companions and creatures are now lit by the colour of the floor they stand on, taken from the building's own baked lighting, so they match the walls and furniture around them as you walk from room to room. Lamps near them still add their glow. .dbg charlight shows how many characters use it."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
