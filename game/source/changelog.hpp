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
    {"Smoother caves and dungeons", "Caves and dungeons should stall less when creatures are after you, and places full of walls should run a bit better. No reconvert needed."},
    {"Fewer hitches in caves", "Creatures looking for a way around walls should stall the game less. No reconvert needed."},
    {"Lighter grass", "Grassy places should run faster. The grass looks the same. No reconvert needed."},
    {"Creatures fade out", "Creatures, players and objects that leave view now fade away instead of vanishing. No reconvert needed."},
    {"Trees and buildings stay put", "Trees no longer pop in and out in the distance, and buildings, rocks and fences no longer vanish for a moment. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
