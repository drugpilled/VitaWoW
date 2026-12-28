#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Camera follow", "Settings > Controls > Camera has a new Follow switch: with it on, the camera stays behind your character and looks where they face, so you can steer with the left stick alone, third-person style. The right stick still orbits the camera while you hold it, then the camera eases back behind you. Off by default. No reconvert needed."},
    {"Dark mode for the interface", "Settings > Interface has a Dark mode switch: the gold and brown of every window, bar, menu and the login screens becomes dark grey, black and dark steel, with pale steel text where gold used to be. It applies at once, is remembered, and off is the classic look unchanged. No reconvert needed."},
    {"Face movement fixes", "With Face movement off, turning the right stick while standing still now turns your character with the camera instead of orbiting and then snapping on the first step, and a slight pull back on the left stick backpedals slowly instead of doing nothing. No reconvert needed."},
    {"Switch key tiers in the bind window", "The spell assignment window now has tier tabs at the top: L1/R1 in gold, L2/R2 in purple and L3/R3 in cyan, matching the bars. Tap a tab to see that tier's sets and bind there - spells, items, pet actions, companion orders and emotes all work the same way, and clearing a button works on every tier. You no longer have to keep a rear quadrant held while choosing; holding a section still opens the window on its tier. A tier switched off in Settings > Controls (Back touch) shows greyed. The shoulder sets are now labelled L1/R1 in the window, as on the bars. No reconvert needed."},
    {"Shooting from the water, blue water at dusk, the Hearthstone glow", "Using a bow, casting or swinging in the water now plays on the upper body while you keep swimming or treading water, as in the original - no more rowing with the bow in your hands and no draw or loose. Water no longer turns into a solid black plane at sunset and after dark: it keeps its blue, dimmed gently by the hour. The green glow around the hands while the Hearthstone casts is back for the whole cast. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
