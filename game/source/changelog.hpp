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
    {"Mind-controlled creatures behave", "A creature you hold with Mind Control or Enslave Demon now comes to you before picking fights, leaves sheeped enemies alone, holds its ground on Stay instead of running off, stops fighting while feared, and lets go cleanly when the charm ends or you dismiss it. No reconvert needed."},
    {"Silithus Field Duty", "Geologist Larksbane tells his whole story after The Calling while glowing crystals rise beside him, and Krug Skullsplit's Field Duty Papers event runs: Shai and Merok take their posts and a Hive'Regal Hunter-Killer marches on the camp. No reconvert needed."},
    {"Lazy Peons, Mushgog and a hoodoo pile", "Lazy Peons in Durotar now sleep until the blackjack wakes them, then walk to their lumber pile, work a while and go back to sleep, and waking one counts for the quest. Mushgog in Feralas fights with his spores, roots and thorns, pulls you down to him, enrages when hurt, and sometimes leaves a Black Lotus behind. No reconvert needed."},
    {"Vectus and stray casters", "Dawn's Gambit in the Scholomance viewing room now turns the students into skeletons and sets Vectus and Marduk on you, Watchman Doomgrip, the Death Talons, Solenor, Simone and the Twilight Corrupter cast their spells, and slime outside Naxxramas burns like lava. No reconvert needed."},
    {"Suppression Devices, Herod's lever, Annora", "Blackwing Lair's Suppression Devices now vent their fumes until you switch one off, and stay off once Broodlord Lashlayer is dead. The lever by Herod's door in Scarlet Monastery works it, and Annora in Uldaman stays hidden until the scorpions round her are dead, then walks out. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
