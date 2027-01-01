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
    {"Maws patrols, the bar remembers", "Maws the giant shark now swims his patrol round the Swirling Maelstrom off Azshara and fights as he should - Rampage charges, Frenzy, and Dark Water once he is badly hurt - and if you stop hitting him for half a minute he gives up and goes back to his patrol. In Blackrock Depths, Mistress Nagmara and Private Rocknot's trip out of the Grim Guzzler is now remembered by the dungeon, so the bar's back door stands open when you come back. And logging in with both Water Breathing and a longer-breath elixir on now leaves your breath bar exactly as the order you gained them left it. No reconvert needed."},
    {"Escorts behave, cages shut themselves", "Galen Goodward now leaves his cage properly when you free him, Keeper Remulos keeps walking on The Nightmare Manifests even if you fall far behind, and Therylune is back where she belongs straight after her escape instead of vanishing for a while. Arko'narin's cage and equipment chest also shut again on their own a few seconds after opening. No reconvert needed."},
    {"Dragons rotate, and the bar brawl", "The four Dragons of Nightmare now change places: kill all four and they vanish for days, then return standing at each other's spots. In Blackrock Depths, giving Private Rocknot his third ale sends him checking the barrels until he breaks one open and wakes Phalanx, and killing Plugger now brings the bar patrol in. The Bay of Storms lightning storm also appears when its buoy is placed. No reconvert needed."},
    {"Krug asks twice, charms let go cleanly", "Krug Skullsplit in Silithus now asks \"Continue.\" before \"Very well, let's go!\" when you start the Field Duty Papers event, instead of jumping straight to it; a creature you charmed or mind-controlled no longer keeps a PvP flag it picked up while it was yours, and a demon a warlock enslaves shows properly in the pet frame. No reconvert needed."},
    {"Stealth, Shades and breath", "Blackwing Lair's Suppression Devices no longer slow a stealthed player, Jin'do's Shades cast Shadow Shock on their proper timer, and gaining longer underwater breath while Water Breathing is up restarts your breath bar instead of leaving it off, with breath changes keeping the time you have already spent under. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
