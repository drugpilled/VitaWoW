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
    {"The Scourge comes to the cities", "The Scourge Invasion now reaches the capitals: from time to time a Pallid Horror stalks Stormwind or the Undercity, ringed by Flameshockers and yelling threats, while the city guards turn out to fight it. Bring it down and it leaves a necrotic crystal behind - but it will come again within the hour. No reconvert needed."},
    {"Rank gear and object rules", "Gear that needs an honor rank now says so and cannot be worn, used or bought without the rank, fist weapons fight on your Unarmed skill as they should, and some doors and objects now wait for the creature or mechanism that guards them. Herbs, ore and chests in a shared spot also come back at varied times and favour the spots they should, and in Zul'Gurub Thekal's brothers now stay down while they feign instead of vanishing. No reconvert needed."},
    {"The cultists' ritual", "The Scourge Invasion deepens: when a necrotic shard is damaged, four Cultist Engineers now appear in its circle and channel into it, and left alone the shard is made whole again within the hour. Slaying a cultist wounds the shard, and if you carry eight Necrotic Runes you can talk to one and disrupt the ritual - at the cost of summoning a Shadow of Doom, which drops thirty runes if you can kill it. No reconvert needed."},
    {"Edge of Madness, once each", "In Zul'Gurub, the Edge of Madness bosses no longer throw every spell twice - Gri'lek, Hazza'rah and Wushoolay fight with their proper abilities once each, Gri'lek still picks a victim and roots them when he grows, and Hazza'rah's illusions and Renataki's vanish now end properly when you wipe instead of carrying on. No reconvert needed."},
    {"The Scourge returns", "At level 60 the Scourge Invasion now begins: necropolises hang over Winterspring, Tanaris, Azshara, the Blasted Lands, the Eastern Plaguelands and the Burning Steppes, and necrotic shards below them keep raising minions. Kill the minions to wear a shard down - your own blows cannot touch it - and bring every necropolis in a zone down to drive the Scourge out, for a while. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
