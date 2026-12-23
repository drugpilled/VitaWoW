#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Ancient Protectors stand tall", "Huge stationary guards like Darnassus's Ancient Protectors no longer sink into the ground or stand off-centre at a standstill: a stationary unit whose height sits under the terrain now grounds on the surface like a moving one, and models whose bones opt out of the root bone's idle sway are posed that way. No reconvert needed."},
    {"No more hole under distant cities", "Standing at the back of Orgrimmar no longer leaves the front half of the city floating over a hole into the sky: the ground is now always drawn well past the draw distance, under the buildings that stand on it, whatever the horizon setting. No reconvert needed."},
    {"Shaman totem buffs and weapon imbues", "Offline, a shaman's totems now actually give their buffs to the party - Strength of Earth, Stoneskin, Healing Stream and the rest show beside the minimap like they do online, and leave when you walk out of range or the totem goes. Weapon imbues, poisons, sharpening stones and oils now show beside the minimap too, online and offline, draining like the other buffs. No reconvert needed."},
    {"More building floors", "Falling through building floors should be much rarer: the converter now keeps every walkable building floor it used to throw away (about two thirds of them, including most of Orgrimmar's), marked so decoration like carpets can catch a fall but never blocks your movement or outranks a real floor. Reconvert required."},
    {"Spellbook ranks and recipes", "The spellbook's Book tab no longer lists crafting recipes - they are in the Crafting tab, where they belong. A new \"All ranks\" button at the bottom of the Book tab switches between every rank of a spell (the original game's way, and the default) and only the highest rank you know. No reconvert needed."},

};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
