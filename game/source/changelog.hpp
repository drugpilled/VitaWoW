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
    {"Your pet remembers its orders", "Your pet keeps its stance and autocast after you log out, and a stabled pet keeps its own too. No reconvert needed."},
    {"Skeram's turned companions", "Ahn'Qiraj Temple: a companion Prophet Skeram turns against you now really does cast instantly, run faster, heal far stronger and shrug off roots, slows and stuns while turned. No reconvert needed."},
    {"A shaman quest fixed", "Tauren shamans: the \"Call of Water\" quest from Narm Skychaser in Bloodhoof Village was missing, so there was nothing sending you to Islen Waterseer. He offers it now, and she can finish it. No reconvert needed."},
    {"C'Thun whispers", "Ahn'Qiraj Temple: on the way to C'Thun you now hear him whisper up to three times, each as purple dripping text in the middle of your screen. No reconvert needed."},
    {"The Ahn'Qiraj gate event", "Silithus: the Crystalline Tear now calls Anachronos, and \"A Pawn on the Eternal Board\" plays out with the dragonflights flying in over the gate. Ringing the Scarab Gong announces you as champion and opens the Ahn'Qiraj gate for good. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
