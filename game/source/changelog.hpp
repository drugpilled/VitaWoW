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
    {"Boss fights closer to the original", "Ayamiss now rises into the air, Kurinnaxx's Sand Traps spring a few seconds after they appear and reach much further, and Arlokk keeps her panther's bigger size and harder hits when she turns back. No reconvert needed."},
    {"Dungeons remember", "A dungeon you leave or log out of stays as you left it for half an hour: dead monsters, opened doors and won fights. Raids keep their fights until the weekly reset. No reconvert needed."},
    {"Object menus and map hints", "Signs, levers and other objects with a talk menu now open it, and a guide can point out a place by name. No reconvert needed."},
    {"NPCs wait while you talk", "Townspeople who were walking about now stop and wait while you talk to them. No reconvert needed."},
    {"Sit on chairs and benches", "You can sit down on chairs and benches, in the seat nearest you, and stand up again by moving. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
