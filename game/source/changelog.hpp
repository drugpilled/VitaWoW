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
    {"Four escorts finished", "Death From Below sends the naga at Shakes O'Breen in waves. In Rescue From Jaedenar Arko'narin changes, is ambushed and meets the spirit of Trey. The Gizelton Caravan crosses Desolace, calls for a bodyguard and pays him. The Plains Vision walks its path in the Rite of Vision. No reconvert needed."},
    {"Boss fights closer to the original", "Ayamiss now rises into the air, Kurinnaxx's Sand Traps spring a few seconds after they appear and reach much further, and Arlokk keeps her panther's bigger size and harder hits when she turns back. No reconvert needed."},
    {"Dungeons remember", "A dungeon you leave or log out of stays as you left it for half an hour: dead monsters, opened doors and won fights. Raids keep their fights until the weekly reset. No reconvert needed."},
    {"Object menus and map hints", "Signs, levers and other objects with a talk menu now open it, and a guide can point out a place by name. No reconvert needed."},
    {"NPCs wait while you talk", "Townspeople who were walking about now stop and wait while you talk to them. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
