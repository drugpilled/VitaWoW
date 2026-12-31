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
    {"Settings tidied up", "Settings now make sense: sound has its own tab, graphics is one tab, and Controls has a button showing what every button does. Assigning a hotkey no longer lets menu navigation wander onto the spells underneath, chat's quick phrases keep it inside their window too, and menu buttons no longer act on the wrong person, quest, item or amount of money if a list or a price changes under them. Tapping a tab no longer switches underneath a question or invitation, menu focus starts on the safe answer, and a silent volume reads muted. On the 3DS every setting now fits on its page, and the old control scheme no longer hides options that still work. Crowd limits now count every creature shown, Noon holds the whole sky at midday, and a few labels now say what they really change. A yes/no question now stays about the person, letter, item or price it asked about: if that changes underneath, Yes cancels instead of acting on the new one, and a question that appears by itself cannot be answered before you have seen it. No reconvert needed."},
    {"Faster dungeons, if you want", "A new optional PC step lets dungeons and raids skip drawing what is hidden behind walls. Making the city version of these files also takes about half the time. No reconvert needed."},
    {"Smoother everywhere", "The game should run smoother in every place. Stutters every few seconds, the freeze when saving offline and the one after loading screens should be gone or much shorter, and going back into the offline world is quicker. No reconvert needed."},
    {"Your pet remembers its orders", "Your pet keeps its stance and autocast after you log out, and a stabled pet keeps its own too. No reconvert needed."},
    {"Naxxramas slime", "Naxxramas slime now hurts like it should: standing in it weakens you and burns you until you get out. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
