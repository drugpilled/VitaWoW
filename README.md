# WoWVita

**World of Warcraft 1.12.1 (Vanilla) on the PS Vita** - a native Vita client that plays on private servers.

## What you need

- A PS Vita with HENkaku / h-encore / Enso and VitaShell
- Your own **WoW 1.12.1** game files (the `Data` folder with `terrain.MPQ`, `model.MPQ`, ...)
- A Windows PC for converting the game files
- A 1.12.1 private server **without Warden** anticheat (for example Microbot WoW, `logon.microbot-wow.net`)

No game files are included. Do not share your converted files.

## Install

1. Install **`WoWVita.vpk`** with VitaShell.
2. Unpack the converter on your PC and drag your WoW **`Data`** folder onto **`convert-test.cmd`** (Elwynn Forest and
   Northshire, tens of minutes) or **`convert-all.cmd`** (the whole world, hours).
3. Copy everything from the `wowvita` folder it makes (except `log_*.txt`) to **`ux0:data/wowvita/`** on the Vita.
4. Start **WoWVita**; with the D-pad pick the server, account and password fields (✕ opens the keyboard), then **Login**.

### Faster: the horizon and the city lists

After a conversion, drag the `wowvita` folder onto **`make-horizon-and-pvs.cmd`**. It writes `map0.hlod` / `map1.hlod`
(far buildings and big trees as one light mesh) and `map0.pvs` / `map1.pvs` (city buildings hidden behind others are not
drawn). Copy them to `ux0:data/wowvita/` too, and make them again after every conversion.

The game keeps the shaders it compiles in `ux0:data/wowvita/shaders/` (the first visit to a place compiles them, later
visits read them back; delete the folder to start over).

## WoWVita and WoWVita Lite

Every build makes two VPKs. **WoWVita** is the full game: online play and the single-player world (both continents,
quests, spells, talents, professions, travel). **WoWVita Lite** (`WoWVitaLite-bN.vpk`, title WOWV00002) is online play
with only the small built-in offline sample: no world pack in the VPK (about 3.9 MB smaller), it never reads
`offline.w3do`, and its offline characters are its own (`offline/profile_lite.w3d`). The two install side by side and
share the converted game data and settings in `ux0:data/wowvita/`. CI rebuilds Lite only when a commit message has
`[lite]` or on a manual run (the builds branch keeps the last Lite VPK). Building Lite yourself: `-DW3D_LITE=ON`.

## Offline (experimental)

**Offline** in the main menu plays without a server. Without anything else it is a small Northshire sample; with
**`offline.w3do`** in `ux0:data/wowvita/` it is the whole Eastern Kingdoms: creatures with their loot, red ones attack,
yellow ones only fight back, 473 vendors (buy, sell, wear what you buy). Not there yet: quests, trainers, talents,
most creature spells. The character saves every 20 s. How to make `offline.w3do`: [`docs/OFFLINE_WORLD.md`](docs/OFFLINE_WORLD.md).

**Quests** work offline: the Eastern Kingdoms world in the VPK has 1 211 of them (quest givers' marks, the
quest windows, the quest log, chains, rewards), with its world objects (chests, quest objects, wanted posters, doors,
mailboxes; herbs and ore wait for the professions).

**Spells and trainers** work offline for your character: whole spells from the vMaNGOS spell table (cast times, costs,
cooldowns, stances and forms, auras and buffs, damage and heals over time, area spells), stats from the level tables and
your gear, the real attack table, rage / energy / mana regeneration, class trainers. Re-run `update-texts-vita.cmd` once
so the game has `spellidx.txt` (exact cast times and ranges).

**Travel** works offline: flight masters (learn each one by talking to it, fly the game's own routes), inns ("Make
this inn your home") and the hearthstone, mage teleports, both continents, and ships and zeppelins that carry you
across. Flights need `taxi.txt` and `transports.txt` from the converter.

**Companions** work like Microbot WoW's in both modes: **Social > Allies** has Orders (attack, stop, pull, come, come+stay,
stay, move, pause, follow; a *Who* row sends an order to one role only), Hire (class, role, spec; dismiss or set the role of
your target) and Marks. Single player follows Microbot's rules: hire at an innkeeper (talk to one, or Hire next to one),
your own faction's classes only, a fee that grows with your level (1c at level 1; 1g-5g at 60), companions level with you
and keep their spec between sessions. **The Basics I-IV** (from any innkeeper; II at 5, III at 10, IV at 14) raise how
many you can lead, up to four (real quests in the quest log). Companions use their area spells on packs (*AoE on/off*, *AoE now*). Offline marks use
your target: *Focus it* = they kill it first, *Leave it* = crowd control. *Start with 4* (Marks page) brings back the old
fixed party of four with no Basics limit. `.z help` lists the chat commands.

## Controls

| | |
|---|---|
| Left stick | move |
| Right stick | camera |
| D-pad | action bar |
| ✕ ○ □ △ | as shown on screen (✕ jump, ○ cancel, □ talk / loot / attack, △ target menu - **hold △ 2 s: clear the target**); with L2 / R2 on: more action bar slots |
| L / R (held) | target friends / enemies (not with *L2 / R2 from L / R*, see below) |
| **Tap a creature or NPC** | select it, tap again to interact (counts when you lift the finger; a slide or a second finger cancels it) |
| **L2 / R2** | switch the action bar set - from the on-screen buttons above the bars, the rear touchpad (left / right half) or L / R: **Settings → Controls → L2 / R2** |
| Menu buttons along the bottom | bags, spells, quests, map, chat, social, settings - each opens as a window like on the PC; tap beside it, tap its button again or press cancel to close it. Vendors, loot and quest windows open by themselves |
| △ with a window open | **menu buttons**: a gold frame on a button - D-pad moves it, ✕ presses, □ holds (item / spell info), ○ or △ leaves |
| START | menu |

**Screen layout** (Settings → Graphics → Layout): **WoW** (default: the world fills the screen, menus open as windows),
**Panel** (the touch screen as a preview in the corner), **Split** (world and touch screen side by side), **Corner** (a
small touch screen over the world). In the WoW layout the login and character screens are worked with the D-pad and
buttons (✕ on a field opens the keyboard); the other layouts show their touch screen there too.

## Credits

Based on **[WoW3DS](https://github.com/ponuno/WoW3DS)** by ponuno, used with permission.
The converter uses [WoWee](https://github.com/Kelsidavis/WoWee) (MIT); quest data from Questie (GPL-3.0).

Unofficial fan project, not affiliated with Blizzard Entertainment or Sony. World of Warcraft is a trademark of
Blizzard Entertainment.

**Found a bug?** [Report it here](../../issues/new/choose) - please attach `perf_events.txt` from `ux0:data/wowvita/`.

Building from source: [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md).
