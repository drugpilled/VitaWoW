#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Ancient Protectors stand centred", "Huge stationary guards like Darnassus's Ancient Protectors could still sink into the ground and stand off-centre while standing still, then look right as soon as they moved. The converter kept the idle variation numbered first even when the game almost never plays that one - and that rare pose can be offset. It now keeps the idle the game actually plays most often, for every creature animation. Small reconvert: run update-creatures-vita.cmd and copy the one file it makes (commonu.w3dp) next to your packs - no full reconvert."},
    {"Silverpine grass", "Silverpine Forest no longer grows bright Elwynn-style grass: the earlier fix checked the wrong map tiles and its result was cached across zones, so it never applied. The converter now checks the actual zone of each piece of ground. Reconvert required."},
    {"Hills are solid", "Running or jumping up a steep hill no longer lets you move straight through it: the slope check now covers the whole step and stays on while you are in the air, so you slide along the hillside or land on it instead of entering it. Walkable slopes, stairs and cave entrances are unchanged. No reconvert needed."},
    {"Ancient Protectors stand tall", "Huge stationary guards like Darnassus's Ancient Protectors no longer sink into the ground or stand off-centre at a standstill: a stationary unit whose height sits under the terrain now grounds on the surface like a moving one, and models whose bones opt out of the root bone's idle sway are posed that way. No reconvert needed."},
    {"No more hole under distant cities", "Standing at the back of Orgrimmar no longer leaves the front half of the city floating over a hole into the sky: the ground is now always drawn well past the draw distance, under the buildings that stand on it, whatever the horizon setting. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
