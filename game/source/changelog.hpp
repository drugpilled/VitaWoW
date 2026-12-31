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
    {"Faster dungeons, if you want", "A new optional PC step lets dungeons and raids skip drawing what is hidden behind walls. Making the city version of these files also takes about half the time. No reconvert needed."},
    {"Smoother everywhere", "The game should run smoother in every place. Stutters every few seconds, the freeze when saving offline and the one after loading screens should be gone or much shorter, and going back into the offline world is quicker. No reconvert needed."},
    {"Settings tidied up", "Settings now make sense: sound has its own tab, graphics is one tab, and Controls has a button showing what every button does. No reconvert needed."},
    {"Skeram's turned companions", "Ahn'Qiraj Temple: a companion Prophet Skeram turns against you now really does cast instantly, run faster, heal far stronger and shrug off roots, slows and stuns while turned. No reconvert needed."},
    {"A shaman quest fixed", "Tauren shamans: the \"Call of Water\" quest from Narm Skychaser in Bloodhoof Village was missing, so there was nothing sending you to Islen Waterseer. He offers it now, and she can finish it. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
