#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep at most five entries; CI-only rebuilds do not count.
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"Characters take the room light", "Inside Undercity (its halls under the ground included) and other furnished buildings, you, companions and creatures are now lit like the furniture around them (flat, in the room's colour at normal brightness) instead of by the outdoor sun, and still pick up the glow of nearby lamps. Loose barrels, crates and the like that have no colour of their own take the room light too, so neighbours no longer clash. .dbg charlight off / on switches it."},
    {"Undercity crates and shared furniture", "Furniture that two rooms (or a room and the street) share, such as the crates in Undercity, now takes the room colour instead of bright outdoor sunlight."},
    {"Pet taunts, Deadmines, night elf jumps", "Growl, Bite, Claw and the other focus abilities of hunter pets now work (they always failed for lack of focus), and pets get their focus back over time. Monsters now turn on whoever has the most threat, so a pet's Growl or Torment and a tank's threat pull them off you. In the Deadmines, Sneed jumps out of his Shredder again, so the doors past him open. Night elves (and other models that have one) sometimes somersault when they jump, as in the original game."},
    {"Undercity furniture lighting", "Furniture inside Undercity now gets the same indoor colour as the walls instead of flat outdoor light, and that building's own baked colours and lamps are read too, even though one of its group files is cut short, and that group (one room of Undercity) is now built instead of being dropped."},
    {"Holiday fixes", "Winter Revelers, Hallow's End costumes and Polymorph now change the character model (Revelers were white). Hallowed Wands, Uther's and Grom's Tribute and Elune's Blessing work, and Lunar Festival Revelers keep their own models. Using the Holly Preserver without its quest shows a short line instead of nothing. The closest third-person camera stop is pulled back so your whole character fits on screen. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
