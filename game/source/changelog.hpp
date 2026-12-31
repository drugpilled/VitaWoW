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
    {"Settings say what they do", "Circle goes back in every window, SELECT does what its press meant, buttons held through a window, a notice or the login screens do nothing until pressed again, rapid presses never land on a changed row, the wardrobe focus stays put, your notes in the settings files survive whole, a first run starts in your data's language, and labels say what they change, whole, in every language. No reconvert needed."},
    {"C'Thun whispers", "Ahn'Qiraj Temple: on the way to C'Thun you now hear him whisper up to three times, each as purple dripping text in the middle of your screen. No reconvert needed."},
    {"Settings tidied up", "Settings now make sense: sound has its own tab, graphics is one tab, and Controls has a button showing what every button does. No reconvert needed."},
    {"The Ahn'Qiraj gate event", "Silithus: the Crystalline Tear now calls Anachronos, and \"A Pawn on the Eternal Board\" plays out with the dragonflights flying in over the gate. Ringing the Scarab Gong announces you as champion and opens the Ahn'Qiraj gate for good. No reconvert needed."},
    {"No more flicker under auctioneers", "The platforms the auctioneers stand on in Ironforge no longer flicker. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
