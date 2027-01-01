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
    {"Ghosts find the raid entrance", "Dying in the Molten Core or Blackwing Lair and running back as a ghost now brings you back to life at that raid's own entrance, instead of leaving you alive outside it in Blackrock Depths or Upper Blackrock Spire. A ghost is also turned away from a dungeon its body is not in, with the proper message. No reconvert needed."},
    {"Pets on Stay, and Devour Magic", "A pet told to Stay now only fights what actually reaches it instead of running after anything a few steps away, and a Felhunter with Devour Magic on autocast strips an enemy's buffs instead of only cleansing your side. No reconvert needed."},
    {"Naxxramas statues and slimes", "The Stoneskin Gargoyles of the Plague Quarter now stand as stone statues until you come close, then wake and fight with Acid Volley and a Stoneskin shell when hurt; the Toxic Tunnels keep their poison up without chasing anyone, the plague slimes really become the colour they turn, and Sapphiron's bones can be used to raise him. No reconvert needed."},
    {"Patrols keep their leader", "Creature patrols and formations now recognise their leader even when only the followers are listed: kill the leader of a patrol and the rest keep walking their route under a new leader instead of standing where they were. No reconvert needed."},
    {"Mind-controlled creatures behave", "A creature you hold with Mind Control or Enslave Demon now comes to you before picking fights, leaves sheeped enemies alone, holds its ground on Stay instead of running off, stops fighting while feared, and lets go cleanly when the charm ends or you dismiss it. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
