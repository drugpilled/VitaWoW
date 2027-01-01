#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Entries are for players, about the player experience only, and short: what changed for
// them, e.g. "the bug which did X is gone". No internals, mechanisms, commands, file names
// or developer detail. A highly technical or developer-only change gets no entry at all.
// Every entry ends with the reconvert line: "No reconvert needed.", "Reconvert needed:
// run the update script <name>.", or "Full reconvert needed."
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"The Scourge returns", "At level 60 the Scourge Invasion now begins: necropolises hang over Winterspring, Tanaris, Azshara, the Blasted Lands, the Eastern Plaguelands and the Burning Steppes, and necrotic shards below them keep raising minions. Kill the minions to wear a shard down - your own blows cannot touch it - and bring every necropolis in a zone down to drive the Scourge out, for a while. No reconvert needed."},
    {"Patrols keep walking", "Patrols that walk in formation, and the great world bosses, now keep to their rounds even when you ride far away and come back later, instead of starting over from where they stand. No reconvert needed."},
    {"NPCs greet you in their own words", "Talking to a quest giver who has a greeting of their own now shows that greeting with their quests, instead of a plain hello. A conversation choice that asks for a password can now be answered: picking it brings up the keyboard to type the word in. No reconvert needed."},
    {"Maws patrols, the bar remembers", "Maws the giant shark now swims his patrol round the Swirling Maelstrom off Azshara and fights as he should - Rampage charges, Frenzy, and Dark Water once he is badly hurt - and if you stop hitting him for half a minute he gives up and goes back to his patrol. In Blackrock Depths, Mistress Nagmara and Private Rocknot's trip out of the Grim Guzzler is now remembered by the dungeon, so the bar's back door stands open when you come back. And logging in with both Water Breathing and a longer-breath elixir on now leaves your breath bar exactly as the order you gained them left it. No reconvert needed."},
    {"Solid ships and trams", "Ships and the Deeprun Tram now have walls, rails and several decks you can walk on: the lower decks and cabin roofs hold you, and you can no longer walk through the sides. Reconvert needed: run the update script update-transports-r31-vita.cmd."},
    {"Escorts behave, cages shut themselves", "Galen Goodward now leaves his cage properly when you free him, Keeper Remulos keeps walking on The Nightmare Manifests even if you fall far behind, and Therylune is back where she belongs straight after her escape instead of vanishing for a while. Arko'narin's cage and equipment chest also shut again on their own a few seconds after opening. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
