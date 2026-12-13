# WoWVita

**World of Warcraft 1.12.1 (Vanilla) on the PS Vita.** A native Vita client that plays online on 1.12.1 private
servers and also has a full single-player world.

> ## ⚠️ No game files are included. You must provide your own.
>
> WoWVita contains **no Blizzard game data**: no models, textures, maps, sounds, music or interface art.
> To play, you need **your own copy of the World of Warcraft 1.12.1 client**. On your PC, you run the included
> converter on that client's `Data` folder, which makes the files the Vita reads.
>
> **Do not share your converted files, and do not ask for them.** Issues asking for game files will be closed.

## What you need

- A PS Vita (or PS TV) with custom firmware (HENkaku / h-encore / Enso) and **VitaShell**
- **Your own WoW 1.12.1 client**: its `Data` folder with `terrain.MPQ`, `model.MPQ`, `texture.MPQ`, ...
- A **Windows PC** to run the converter (once; a full conversion takes a few hours)
- For online play: a 1.12.1 private server **without Warden** anticheat (for example Microbot WoW,
  `logon.microbot-wow.net`). Single player needs no server.

## Download

The latest builds are on the [`builds`](../../tree/builds) branch (each one is numbered, e.g. `VitaWoW-b147.vpk`):

- **`VitaWoW-bN.vpk`**: the full game: online play **and** the single-player world
- **`VitaWoWLite-bN.vpk`**: online play only (a smaller VPK; installs next to the full one and shares its data)

The Windows converter is on the [`builds-converter`](../../tree/builds-converter) branch.

## Install

1. Install **`VitaWoW-bN.vpk`** with VitaShell.
2. On your PC, unpack the converter and drag **your own** WoW `Data` folder onto one of these:
   - **`convert-test-vita.cmd`**: Elwynn Forest and Northshire only (a few minutes), to check that everything works
   - **`convert-all-vita.cmd`**: the whole world (minutes to an hour, depending on your PC; about 5 GB)
3. Optional, for better frame rates: drag the `wowvita` folder it made onto **`make-horizon-and-pvs.cmd`**. This adds
   distant buildings and trees, and hides city buildings you can't see. Run it again after every conversion.
4. Copy everything in the `wowvita` folder (except `log_*.txt`) to **`ux0:data/wowvita/`** on the Vita.
5. Start **WoWVita**. For online play, use the D-pad to choose the server, account and password fields
   (✕ opens the keyboard), then **Login**. For single player, choose **Offline**.

The first time you visit a place, the game compiles its shaders and stores them in `ux0:data/wowvita/shaders/`, so
later visits load faster. To start over, delete that folder.

## Single player

**Offline** in the main menu plays without a server: both continents, made from the open-source
[vMaNGOS](https://github.com/vmangos/core) world database. Its aim is to play like a vMaNGOS server:

- creatures, loot, vendors, quests (including escorts and scripted events), class trainers and talents
- spells and combat: the attack table, auras, procs, stances and forms, pets
- professions, gathering, fishing, the auction house, the bank and mail
- travel: flight masters, inns and hearthstones, boats, zeppelins and mage portals
- dungeons and raids with their bosses' scripts, from Ragefire Chasm to Naxxramas
- **companions**: hire up to four allies at an innkeeper, as on Microbot WoW (**Social → Allies**)
- **bring your online character**: type `/export` in the chat while connected to a server; the next time you start Offline, that character is on the character screen with its gear, bags, spells, skills, reputation, quest log and bar (it keeps its look and level; completed quests, bound hearthstone and flight paths are not known to the client, so those start fresh)

The single-player world data is server-side information (creature, quest and item records from vMaNGOS's database).
Like online play, it still needs **your own converted client files** to draw and play the world.

What is still missing compared with vMaNGOS: [`docs/PARITY_GAPS.md`](docs/PARITY_GAPS.md).

## Controls

| | |
|---|---|
| Left stick | move |
| Right stick | camera |
| D-pad | action bar |
| ✕ ○ □ △ | as shown on screen (✕ jump, ○ cancel, □ talk / loot / attack, △ target menu; **hold △ 2 s** to clear the target); with L2 / R2 on: more action bar slots |
| L / R (held) | target friends / enemies |
| **Tap a creature or NPC** | select it; tap again to interact |
| **L2 / R2** | switch the action bar set: on-screen buttons, the rear touchpad or L / R (**Settings → Controls → L2 / R2**) |
| Menu buttons along the bottom | bags, spells, quests, map, chat, social, settings; each opens as a window like on PC |
| △ with a window open | move between the window's buttons with the D-pad: ✕ presses, □ shows item / spell info, ○ or △ leaves |
| START | menu |

**Screen layouts** (**Settings → Graphics → Layout**): **WoW** (default: the world fills the screen), **Panel**,
**Split** and **Corner** (variations with a touch panel).

## Reporting bugs

[Open an issue](../../issues/new/choose) and attach **`perf_events.txt`** from `ux0:data/wowvita/`. Please don't attach
or link game files. Please also let me know whether you are playing online or in singleplayer.

## Building from source

See [`docs/DEVELOPMENT.md`](docs/DEVELOPMENT.md) (VitaSDK, CMake; the converter builds with MinGW).

## Credits

- Forked from **[WoWVita](https://github.com/Raizhald/WoWVita)** by Raizhald, the original PS Vita port.
- Which is based on **[WoW3DS](https://github.com/ponuno/WoW3DS)** by ponuno, with his permission.
- Single-player world data and scripts follow **[vMaNGOS](https://github.com/vmangos/core)** (GPL-2.0).
- The converter uses **[WoWee](https://github.com/Kelsidavis/WoWee)** (MIT); quest data from
  **[Questie](https://github.com/Questie/Questie)** (GPL-3.0).

## License

WoWVita is free and open source under the **[GNU General Public License v3.0](LICENSE)**: anyone may use, study,
change and share it, as long as what they share stays open under the same license. (Its single-player code follows
vMaNGOS, GPL-2.0-or-later, and its quest data comes from Questie, GPL-3.0.) The code it is built on belongs to Raizhald
(WoWVita) and ponuno (WoW3DS).

## Legal

WoWVita is an unofficial fan project. It is not affiliated with, endorsed by or sponsored by Blizzard Entertainment or
Sony Interactive Entertainment. World of Warcraft and Blizzard Entertainment are trademarks or registered trademarks of
Blizzard Entertainment, Inc. PlayStation and PS Vita are trademarks of Sony Interactive Entertainment Inc.

No Blizzard game files are included or distributed. You need a legitimately obtained World of Warcraft 1.12.1 client.
