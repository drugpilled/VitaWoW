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
    {"Dungeons remember", "A dungeon you leave or log out of stays as you left it for half an hour: dead monsters, opened doors and won fights. Raids keep their fights until the weekly reset. No reconvert needed."},
    {"Creatures keep to their element", "Land creatures no longer wade into deep water after you: stand in a lake and they wait at the shore, then give up. Sea creatures stay in the water and ignore you on land, and bats and other flyers stay in the air and swoop down to reach you. No reconvert needed."},
    {"Infernals break free", "A warlock's Infernal now obeys only while its enslavement lasts, then turns on the warlock instead of serving until it leaves. No reconvert needed."},
    {"Jumping off ships and trams", "Jumping or falling off a moving ship, zeppelin or tram now hurts as it should, and a ship carries you where it really is. No reconvert needed."},
    {"Settings tidied up", "Settings are tidier, and Controls shows what every button does. Buttons act on the person, item or price they showed; bank, stable, repair, Buy 5 and Sell junk prices show before you pay, unknown slot prices ask first, hidden picks no longer act, auction deposits and cash-on-delivery prices show before you pay, buttons you cannot afford or step past grey out, and muted music picks up where it left off. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
