#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Riders stay in the saddle", "Mounted riding no longer sways the character along the mount or pops them backwards on a jump: the rider now tilts with the saddle as it rolls and pitches instead of staying upright while it moves under them, a jump plays its full air and landing animations instead of cutting to a falling pose at the top and skipping the landing, the mount no longer inherits the rider's stunned, looting, swimming or aiming state, and a mount and rider are always posed in step at any distance. No reconvert needed."},
    {"Enlarged windows stay enlarged", "The enlarged in-game windows layout is now remembered: turn it on once and it stays on after logging out to character selection, entering the world again, and restarting the game, instead of returning to the default size every time. No reconvert needed."},
    {"Untrack works", "The quest log's Untrack button now actually removes the quest from the tracker. Track/Untrack and the compass button were wired to the same action, so untracking only changed the compass marker and the quest stayed tracked; they are separate controls now. No reconvert needed."},
    {"Ancient Protectors stand centred", "Huge stationary guards like Darnassus's Ancient Protectors could still sink into the ground and stand off-centre while standing still, then look right as soon as they moved. The converter kept the idle variation numbered first even when the game almost never plays that one - and that rare pose can be offset. It now keeps the idle the game actually plays most often, for every creature animation. Small reconvert: run update-creatures-vita.cmd and copy the one file it makes (commonu.w3dp) next to your packs - no full reconvert."},
    {"Silverpine grass", "Silverpine Forest no longer grows bright Elwynn-style grass: the earlier fix checked the wrong map tiles and its result was cached across zones, so it never applied. The converter now checks the actual zone of each piece of ground. Reconvert required."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
