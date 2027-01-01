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
    {"The Argent Dawn needs you", "The Scourge Invasion now has its quests: Argent Dawn recruiters in the capitals send you to Light's Hope Chapel, where Commander Helleran trades in the Necrotic Runes you gather and the Keeper of the Rolls collects the letters fallen soldiers left behind. Spend your runes with the Argent quartermasters on gloves, a tabard, oils and potions, and bring the crystals the city attacks leave behind to their lieutenants. No reconvert needed."},
    {"The Argent Dawn answers", "Argent Dawn emissaries now stand in the capitals while the Scourge Invasion lasts: ask one where the Scourge is battling and how many battles have been won so far. As your victories mount, Argent Dawn champions arrive to hand out Marks of the Dawn - stronger marks at fifty, a hundred and a hundred and fifty victories - and when the invasion is finally beaten, their quartermasters stay behind under their banners. No reconvert needed."},
    {"Rank gear and object rules", "Gear that needs an honor rank now says so and cannot be worn, used or bought without the rank, fist weapons fight on your Unarmed skill as they should, and some doors and objects now wait for the creature or mechanism that guards them. Herbs, ore and chests in a shared spot also come back at varied times and favour the spots they should, and in Zul'Gurub Thekal's brothers now stay down while they feign instead of vanishing. No reconvert needed."},
    {"The Scourge comes to the cities", "The Scourge Invasion now reaches the capitals: from time to time a Pallid Horror stalks Stormwind or the Undercity, ringed by Flameshockers and yelling threats, while the city guards turn out to fight it. Bring it down and it leaves a necrotic crystal behind - but it will come again within the hour. No reconvert needed."},
    {"The cultists' ritual", "The Scourge Invasion deepens: when a necrotic shard is damaged, four Cultist Engineers now appear in its circle and channel into it, and left alone the shard is made whole again within the hour. Slaying a cultist wounds the shard, and if you carry eight Necrotic Runes you can talk to one and disrupt the ritual - at the cost of summoning a Shadow of Doom, which drops thirty runes if you can kill it. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
