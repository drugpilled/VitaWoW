#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Build-only renderer declarations may be recorded without adding a player-facing entry.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Safer reconverting", "The converter now builds a whole-game conversion beside your existing classic folder and only replaces it once everything succeeded and checked out, so a cancelled, crashed or disk-full reconversion no longer destroys the conversion that already worked. Failed text, sound or pack writes are also reported as failures instead of Done, in the converter window and the batch scripts alike, and the offline translations are copied in by Update texts and Quick test too. No reconvert needed."},
    {"Safer logins on untrusted servers", "Realm and character names a server sends can no longer change your saved server or account, write character exports outside their folder, or sneak extra lines into an export. The game only auto-joins the exact realm you picked last time - a server listing just one realm now shows the list for you to choose - and it refuses login handshakes that try to weaken the password proof. Malformed server and realm addresses are refused plainly instead of being half-read, and IPv6 realm addresses work where the device supports them. No reconvert needed."},
    {"Camera follow", "Settings > Controls > Camera has a new Follow switch: with it on, the camera stays behind your character and looks where they face, so you can steer with the left stick alone, third-person style. The right stick still orbits the camera while you hold it, then the camera eases back behind you. Off by default. No reconvert needed."},
    {"Dark mode for the interface", "Settings > Interface has a Dark mode switch: the gold and brown of every window, bar, menu and the login screens becomes dark grey, black and dark steel, with pale steel text where gold used to be. It applies at once, is remembered, and off is the classic look unchanged. No reconvert needed."},
    {"Face movement fixes", "With Face movement off, turning the right stick while standing still now turns your character with the camera instead of orbiting and then snapping on the first step, and a slight pull back on the left stick backpedals slowly instead of doing nothing. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
