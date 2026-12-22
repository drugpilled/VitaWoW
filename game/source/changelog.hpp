#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Shaman totem buffs offline", "Offline, a shaman's totems now actually give their buffs to the party - Strength of Earth, Stoneskin, Healing Stream and the rest show beside the minimap like they do online, and leave when you walk out of range or the totem goes. No reconvert needed."},
    {"More building floors", "Falling through building floors should be much rarer: the converter now keeps every walkable building floor it used to throw away (about two thirds of them, including most of Orgrimmar's), marked so decoration like carpets can catch a fall but never blocks your movement or outranks a real floor. Reconvert required."},
    {"Spellbook ranks and recipes", "The spellbook's Book tab no longer lists crafting recipes - they are in the Crafting tab, where they belong. A new \"All ranks\" button at the bottom of the Book tab switches between every rank of a spell (the original game's way, and the default) and only the highest rank you know. No reconvert needed."},
    {"Converted data update", "Converted building collision now records where each floor and wall came from, so future floor fixes can tell real floors from decoration. No gameplay change yet. Reconvert required."},
    {"Building floors catch falls", "Falling onto building floors is more reliable: sloped floor edges catch at the footprint, incomplete floor checks hold your height instead of dropping you, falls cap at the original terminal velocity, and leaving a transport deck, plunging into water, and teleport arrivals all check the floor below first. Long falls now record their trajectory in the perf log. No reconvert needed."},

};
static constexpr ChangelogEntry kChangelog[] = {
    {"Shaman totem buffs offline", "Offline, a shaman's totems now actually give their buffs to the party - Strength of Earth, Stoneskin, Healing Stream and the rest show beside the minimap like they do online, and leave when you walk out of range or the totem goes. No reconvert needed."},
    {"More building floors", "Falling through building floors should be much rarer: the converter now keeps every walkable building floor it used to throw away (about two thirds of them, including most of Orgrimmar's), marked so decoration like carpets can catch a fall but never blocks your movement or outranks a real floor. Reconvert required."},
    {"Spellbook ranks and recipes", "The spellbook's Book tab no longer lists crafting recipes - they are in the Crafting tab, where they belong. A new \"All ranks\" button at the bottom of the Book tab switches between every rank of a spell (the original game's way, and the default) and only the highest rank you know. No reconvert needed."},
    {"Converted data update", "Converted building collision now records where each floor and wall came from, so future floor fixes can tell real floors from decoration. No gameplay change yet. Reconvert required."},
    {"Building floors catch falls", "Falling onto building floors is more reliable: sloped floor edges catch at the footprint, incomplete floor checks hold your height instead of dropping you, falls cap at the original terminal velocity, and leaving a transport deck, plunging into water, and teleport arrivals all check the floor below first. Long falls now record their trajectory in the perf log. No reconvert needed."},
    {"Bow load animation", "Shooting a bow or gun now follows the original cycle - reach for the arrow, notch and pull, hold at full draw, loose, then load again - instead of a weapon-swap reach covering the load. The bow draw sound plays once, immediately, when Auto Shot or Aimed Shot is activated - not on every shot. Reconvert required."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
