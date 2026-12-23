#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Hills are solid", "Running or jumping up a steep hill no longer lets you move straight through it: the slope check now covers the whole step and stays on while you are in the air, so you slide along the hillside or land on it instead of entering it. Walkable slopes, stairs and cave entrances are unchanged. No reconvert needed."},
    {"Ancient Protectors stand tall", "Huge stationary guards like Darnassus's Ancient Protectors no longer sink into the ground or stand off-centre at a standstill: a stationary unit whose height sits under the terrain now grounds on the surface like a moving one, and models whose bones opt out of the root bone's idle sway are posed that way. No reconvert needed."},
    {"No more hole under distant cities", "Standing at the back of Orgrimmar no longer leaves the front half of the city floating over a hole into the sky: the ground is now always drawn well past the draw distance, under the buildings that stand on it, whatever the horizon setting. No reconvert needed."},
    {"Shaman totem buffs and weapon imbues", "Offline, a shaman's totems now actually give their buffs to the party - Strength of Earth, Stoneskin, Healing Stream and the rest show beside the minimap like they do online, and leave when you walk out of range or the totem goes. Weapon imbues, poisons, sharpening stones and oils now show beside the minimap too, online and offline, draining like the other buffs. No reconvert needed."},
    {"More building floors", "Falling through building floors should be much rarer: the converter now keeps every walkable building floor it used to throw away (about two thirds of them, including most of Orgrimmar's), marked so decoration like carpets can catch a fall but never blocks your movement or outranks a real floor. Reconvert required."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
