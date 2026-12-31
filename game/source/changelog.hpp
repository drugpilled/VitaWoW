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
    {"Sit on chairs and benches", "You can sit down on chairs and benches, in the seat nearest you, and stand up again by moving. No reconvert needed."},
    {"Used objects stay used", "Chests, herbs and ore you took stay gone after you log out, until they come back on their own. No reconvert needed."},
    {"Creatures keep to their element", "Land creatures no longer wade into deep water after you: stand in a lake and they wait at the shore, then give up. Sea creatures stay in the water and ignore you on land, and bats and other flyers stay in the air and swoop down to reach you. No reconvert needed."},
    {"Infernals break free", "A warlock's Infernal now obeys only while its enslavement lasts, then turns on the warlock instead of serving until it leaves. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
