#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Bad coordinates can no longer break a character", "A buggy or hostile server sending impossible positions could poison your character, its export and then the offline save and its backup. Movement, teleports, exports, imports and saves now all check coordinates the same way and refuse the bad ones, keeping your last good position and save. No reconvert needed."},
    {"Safer logins on untrusted servers", "Realm and character names a server sends can no longer change your saved server or account, write character exports outside their folder, or sneak extra lines into an export. The game only auto-joins the exact realm you picked last time - a server listing just one realm now shows the list for you to choose - and it refuses login handshakes that try to weaken the password proof. Malformed server and realm addresses are refused plainly instead of being half-read, and IPv6 realm addresses work where the device supports them. No reconvert needed."},
    {"Camera follow", "Settings > Controls > Camera has a new Follow switch: with it on, the camera stays behind your character and looks where they face, so you can steer with the left stick alone, third-person style. The right stick still orbits the camera while you hold it, then the camera eases back behind you. Off by default. No reconvert needed."},
    {"Dark mode for the interface", "Settings > Interface has a Dark mode switch: the gold and brown of every window, bar, menu and the login screens becomes dark grey, black and dark steel, with pale steel text where gold used to be. It applies at once, is remembered, and off is the classic look unchanged. No reconvert needed."},
    {"Face movement fixes", "With Face movement off, turning the right stick while standing still now turns your character with the camera instead of orbiting and then snapping on the first step, and a slight pull back on the left stick backpedals slowly instead of doing nothing. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
