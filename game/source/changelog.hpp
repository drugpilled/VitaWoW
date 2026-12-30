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
    {"No more autosave stutter", "Offline, the game should no longer freeze for a moment each time it saves. No reconvert needed."},
    {"Creatures find their way", "Offline, creatures, pets and companions now find their way around walls, fences and ledges the way the original game does. Reconvert needed: run the update script update-nav-r30-vita.cmd."},
    {"Hills no longer block sight", "As in the original game, a hill alone no longer stops enemies from spotting you or a spell from reaching. Only walls and buildings do. No reconvert needed."},
    {"Quicker offline loading", "Entering the offline world should take less time. No reconvert needed."},
    {"Smoother caves and dungeons", "Caves and dungeons should stall less when creatures are after you, and places full of walls should run a bit better. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
