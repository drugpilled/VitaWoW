#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Glows in the distance", "Glowing effects such as lamp halos, runes and magic now fade out with distance instead of turning into pale squares in the fog, and materials the original leaves unfogged stay clear."},
    {"Zone light and sky as in the original", "The light, sky and fog of an area now fade in evenly by true distance, height included, so caves, towers and flight paths get the right one. Clouds no longer grey the sky or thicken the fog on their own; rain, snow and sandstorms still use the original's storm colours."},
    {"Rooms have their own fog", "Inside buildings and dungeons the haze now has the colour and distance the original gives that room, easing in and out as you pass through, instead of the zone's outdoor fog. The zone's fog also starts where the original starts it."},
    {"Characters take the light of the floor they stand on", "Players, creatures and objects inside a building now take the baked light of the exact spot of floor under them, and blend to daylight in doorways, as in the original. The old lamp tint and room tint, which the original does not have, are gone."},
    {"Furniture lit by its room", "Tables, crates, banners and lamps inside buildings now take the building's own ambient light plus the light colour the original gives each piece, with a lit and a shaded side, instead of one flat estimated colour."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
