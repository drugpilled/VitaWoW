#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Texture upload spike reduction", "Retrying textures after running out of graphics memory now shares the same per-frame upload deadline and GPU copy limit as other textures, preventing retries from causing additional unbudgeted stalls. No reconvert needed."},
    {"Performance profiling expanded", "The .dbg profiler test now visits Stormwind and Ironforge in addition to the existing locations and reports hitches per minute. City decoration batch preparation uses fewer CPU calculations. No reconvert needed."},
    {"Character camera restored on login", "Entering Kalimdor or another map no longer leaves the character in developer free-camera controls when the destination terrain tile cannot be found. The camera now attaches to the character; map-pack errors are reported separately with diagnostic details. No reconvert needed for the camera fix."},
    {"No more night flicker in Stormwind", "At night in Stormwind, trees, signs and the fountain no longer flicker between bright and dark as the camera moves. The game thought the camera was inside a building near the canals and kept switching them to indoor light. No reconvert needed."},
    {"Dungeon doors open by hand", "Doors like the ones in the Deadmines past Rhahk'zor, Sneed and Gilnid can now be opened and closed by hand, online and offline, as on the PC. Only doors that need a key you do not carry, or that the game marks as not usable, stay shut. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
