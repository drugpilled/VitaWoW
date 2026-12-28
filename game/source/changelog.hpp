#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Water changes with the hour and the zone", "Lakes, rivers and the sea now take the colours the original game gives them for the hour of the day, from morning to night, in the shallows and in the deep, and each zone's water is as clear or as murky as it should be. Until now they had one colour for noon that only got darker."},
    {"Sunlight and shade the right way round", "Outdoors the colour of the sun and the colour of the shade were swapped: sunny sides got the dim violet of the shade and shaded sides the warm light of the sun, so everything looked flat. The sun now lights what faces it and the shade keeps its own colour, as in the original. The rays and glare of the sun follow. No reconvert needed for this."},
    {"Every zone grows its own plants again", "The grass, flowers and bushes on the ground were each the plant listed just before the right one, so Silverpine Forest grew plants from Durotar, Tirisfal Glades grass from the Barrens, and so on in every zone. Each zone now gets the plants the original game gives it."},
    {"Quest marks are gold again in dark mode", "Dark mode turned the ! and ? above quest givers grey, which is how the game marks a quest you cannot take or hand in yet. They are gold in both themes again, over heads, on the maps and in quest lists, and only quests that are not ready are grey. No reconvert needed."},
    {"Water shows its colour", "Lakes, rivers and the sea were black at any hour. The game's water picture holds only the light on the ripples, and it was multiplied with the water's colour instead of added to it. Water now has the colour of its zone, darker at night, with the ripples on top. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
