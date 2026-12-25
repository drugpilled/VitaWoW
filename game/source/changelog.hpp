#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Zone light and sky as in the original", "The light, sky and fog of an area now fade in evenly by true distance, height included, so caves, towers and flight paths get the right one. Clouds no longer grey the sky or thicken the fog on their own; rain, snow and sandstorms still use the original's storm colours."},
    {"Rooms have their own fog", "Inside buildings and dungeons the haze now has the colour and distance the original gives that room, easing in and out as you pass through, instead of the zone's outdoor fog. The zone's fog also starts where the original starts it."},
    {"Characters take the light of the floor they stand on", "Players, creatures and objects inside a building now take the baked light of the exact spot of floor under them, and blend to daylight in doorways, as in the original. The old lamp tint and room tint, which the original does not have, are gone."},
    {"Furniture lit by its room", "Tables, crates, banners and lamps inside buildings now take the building's own ambient light plus the light colour the original gives each piece, with a lit and a shaded side, instead of one flat estimated colour."},
    {"Doorways blend from room light to daylight", "Buildings used to be split into indoor and outdoor rooms, and each took one kind of light, so a doorway changed from one to the other at a hard edge. Now every surface takes the light the original gives it: walls and floors fade from the room's own light to daylight over the last few yards to a door, surfaces of the outside that belong to an indoor room are lit by the sun, and so are the panes seen from inside. Outdoor parts of a building no longer have old baked colours laid over the sunlight, which left a few of Stormwind's walls nearly black. Windows that are meant to be lit at night glow from dusk to dawn."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
