#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"No more night flicker in Stormwind", "At night in Stormwind, trees, signs and the fountain no longer flicker between bright and dark as the camera moves. The game thought the camera was inside a building near the canals and kept switching them to indoor light. No reconvert needed."},
    {"Dungeon doors open by hand", "Doors like the ones in the Deadmines past Rhahk'zor, Sneed and Gilnid can now be opened and closed by hand, online and offline, as on the PC. Only doors that need a key you do not carry, or that the game marks as not usable, stay shut. No reconvert needed."},
    {"Bows are drawn when shooting", "Shooting a bow now plays the full shot: the string is pulled back, then loosed, for you, companions and creatures, instead of only the release. No reconvert needed."},
    {"Mercenary dialogue", "Hired mercenaries now comment on combat, orders, travel and encounters, with racial dialogue and varied responses. No reconvert needed."},
    {"Indoor rule matches the game", "Furniture in building rooms that the game lights indoors but does not label as interior, such as Teldrassil's tree rooms, now gets the room light instead of outdoor sun."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
