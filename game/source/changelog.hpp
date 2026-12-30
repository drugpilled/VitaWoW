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
    {"Trees and buildings stay put", "Trees no longer pop in and out in the distance, and buildings, rocks and fences no longer vanish for a moment. No reconvert needed."},
    {"Smoother fading up close", "Helmets and weapons now fade in and out together with whoever wears them, and small objects and glowing things no longer flicker when their detail changes. No reconvert needed."},
    {"No more empty ring in the distance", "Scenery no longer disappears in a ring around you when the game shortens the view in busy places, or all at once in doorways. No reconvert needed."},
    {"Smoother when a lot is on screen", "Busy places should run faster: towns, thick forests, big fights. What you see is unchanged. No reconvert needed."},
    {"Tank companion stays beside you", "Your tank companion now runs at your right side instead of running into you and shuffling over. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
