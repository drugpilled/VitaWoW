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
    {"Rank gear and object rules", "Gear that needs an honor rank now says so and cannot be worn, used or bought without the rank, fist weapons fight on your Unarmed skill as they should, and some doors and objects now wait for the creature or mechanism that guards them. Herbs, ore and chests in a shared spot also come back at varied times and favour the spots they should, and in Zul'Gurub Thekal's brothers now stay down while they feign instead of vanishing. No reconvert needed."},
    {"Edge of Madness, once each", "In Zul'Gurub, the Edge of Madness bosses no longer throw every spell twice - Gri'lek, Hazza'rah and Wushoolay fight with their proper abilities once each, Gri'lek still picks a victim and roots them when he grows, and Hazza'rah's illusions and Renataki's vanish now end properly when you wipe instead of carrying on. No reconvert needed."},
    {"The Scourge returns", "At level 60 the Scourge Invasion now begins: necropolises hang over Winterspring, Tanaris, Azshara, the Blasted Lands, the Eastern Plaguelands and the Burning Steppes, and necrotic shards below them keep raising minions. Kill the minions to wear a shard down - your own blows cannot touch it - and bring every necropolis in a zone down to drive the Scourge out, for a while. No reconvert needed."},
    {"Patrols keep walking", "Patrols that walk in formation, and the great world bosses, now keep to their rounds even when you ride far away and come back later, instead of starting over from where they stand. No reconvert needed."},
    {"NPCs greet you in their own words", "Talking to a quest giver who has a greeting of their own now shows that greeting with their quests, instead of a plain hello. A conversation choice that asks for a password can now be answered: picking it brings up the keyboard to type the word in. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
