#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Drawing has a processor core of its own", "The game and all of its drawing used to share one processor core of the Vita, one after the other, while other cores had little to do. The drawing now runs on a second core beside the game, so frames should come faster wherever the processor was the limit, most of all in cities and towns. The picture is the same. If something looks wrong, .dbg drawthread off in chat goes back to the old way. No reconvert needed."},
    {"Dark mode frames are steel all the way out", "Dark mode left the outermost border of every window gold, because that wrapping is drawn from the original game's gold frame artwork. Window, panel, button and unit frames are dark steel in dark mode now, right to the edge. Quest marks stay gold. No reconvert needed."},
    {"Missing spell effects are back", "Every spell effect made only of sparks or glows was left out of the game's data: the green glow round your hands while using the Hearthstone, the fire in a mage's hands, the light of healing spells and many others. They are all shown again."},
    {"Water changes with the hour and the zone", "Lakes, rivers and the sea now take the colours the original game gives them for the hour of the day, from morning to night, in the shallows and in the deep, and each zone's water is as clear or as murky as it should be. Until now they had one colour for noon that only got darker."},
    {"Sunlight and shade the right way round", "Outdoors the colour of the sun and the colour of the shade were swapped: sunny sides got the dim violet of the shade and shaded sides the warm light of the sun, so everything looked flat. The sun now lights what faces it and the shade keeps its own colour, as in the original. The rays and glare of the sun follow. No reconvert needed for this."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
