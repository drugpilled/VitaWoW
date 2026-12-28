#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Water shows its colour", "Lakes, rivers and the sea were black at any hour. The game's water picture holds only the light on the ripples, and it was multiplied with the water's colour instead of added to it. Water now has the colour of its zone, darker at night, with the ripples on top. No reconvert needed."},
    {"Pet bar back on online servers", "On online servers the pet's bar and skills window were gone: the pet could not be sent to attack, told to stay or fed, as if there were none. The game misread the end of the server's pet message and threw all of it away. The bar is back, and the pet's skills now show their real cooldowns. No reconvert needed."},
    {"Offline world: far less memory used, fewer crashes", "The offline world kept its texts in all five translated languages in memory at once, about 56 MB of the 280 MB the game has, and the game could close by itself when the rest ran out. It now keeps only the language you play in, and none for English. Icons that find no memory are loaded a little later instead of closing the game. No reconvert needed."},
    {"No more red and white star in the Undercity", "The bright red and white star floating in the Undercity's halls marked a mage quest spot that the original game keeps invisible. It and the other hidden quest spots like it around the world are no longer drawn. Their quests still work there. No reconvert needed."},
    {"Jumping up a sloped bridge no longer drops you into it", "Jumping while running up a steep bridge or ramp, above all on a mount, could carry you into the slope and through it, because the ground was only looked for on the way down. You now land on the slope if it rises faster than your jump. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
