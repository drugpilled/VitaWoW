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
- A **Windows PC** to run the converter, with roughly 5 GB of free space for the converted files, plus space for your original client
- For online play: a 1.12.1 private server **without Warden** anticheat (for example Microbot WoW,
  `logon.microbot-wow.net`). Single player needs no server.

## Download

- **Full game (recommended):** [Download the nightly VPK](../../releases/download/nightly/VitaWoW.vpk), or find the latest numbered `VitaWoW-bN.vpk` on the [builds branch](../../tree/builds).
- **Lite:** `VitaWoWLite-bN.vpk` on the builds branch, when available. Intended for online play; it includes only a small offline sample, not the full single-player world. Lite is rebuilt separately and may be older than the full build.
- **Windows converter:** open the [builds-converter branch](../../tree/builds-converter), select **Code → Download ZIP**, and extract the entire archive on your PC. If your browser or antivirus blocks it, see [Windows says the converter is a virus](docs/WINDOWS_DOWNLOAD.md).

Nightly builds are development builds and may contain bugs.

## First-time installation

1. Transfer the full game's VPK to your Vita and install it using VitaShell.
2. On your PC, open **`w3dvita.exe`** from the extracted converter folder. Keep the other executables and accompanying files in that folder.
3. Drag your own WoW **1.12.1 Data folder** into the converter window, or use **Browse...**. The converter should report **Game data found.**
4. Choose an output folder (the default is `classic` beside the converter — a drop-in folder, see step 7).
5. Select **Whole game** to convert both continents, dungeons, interface, sound and other game assets. Allow roughly 5 GB for the output; conversion time depends on your PC. **Quick test** is optional and converts only Elwynn Forest and Northshire, not the full playable world.
6. Optionally enable the horizon meshes and city visibility lists before starting **Whole game**. These improve distant scenery and city rendering; visibility generation can take up to an additional hour. Leave the uncapped player model and animation options disabled for a normal installation.
7. Wait until conversion finishes successfully. Use **Open folder** to locate the output. Copy the output folder itself — the **`classic`** folder, except any `log_*.txt` inside it — into **`ux0:data/wowvita/`** on the Vita, so the data sits at `ux0:data/wowvita/classic/`. One folder per game version: a Wrath conversion later goes in `wrath/` beside it, and the login-screen picker chooses between them. (Older installs with the files loose in `ux0:data/wowvita/` keep working — the game reads the version from the data itself — but new installs should use the folder.)
8. Launch WoWVita. Choose **Offline** for single-player, or enter your compatible server and account details and choose **Login** for multiplayer.

The first time you visit a place, the game compiles shaders and caches them in `ux0:data/wowvita/shaders/`. Later visits should load faster.

## Updating an existing installation

Install the newer full VPK over the existing application using VitaShell. Do not uninstall the game or delete `ux0:data/wowvita/` just to update. Back up your data folder, especially its `saves/` subfolder (hotbar layouts, offline saves and settings, all in one place), before updating.

You do not need to reconvert your game data for every VPK update. If the game reports that your converted data is outdated, download the latest Windows converter and run **Whole game** again. Copy the *contents* of the updated output folder into your existing data folder (`ux0:data/wowvita/classic/` for current installs, or the `wowvita` root for older loose-file installs — partial updates must go beside the packs they update, or they are ignored), replacing converted files while preserving your saves and settings. Delete any `commonu.w3dp`/`map*u.w3dp` update-overlay files left from small updates: after a full reconvert they are stale. Do not copy the output folder *into* `classic/` (that makes `classic/classic/`, which is never read). Regenerate optional horizon meshes and city visibility lists if you use them.

The converter also offers targeted updates for texts, grass and sky, map pictures, and horizon meshes. Use these when specifically appropriate; they are not substitutes for a full reconversion when required.

## Single player

**Offline** in the main menu plays without a server: both continents, made from the open-source
[vMaNGOS](https://github.com/vmangos/core) world database. Its aim is to play like a vMaNGOS server:

- creatures, loot, vendors, quests (including escorts and scripted events), class trainers and talents
- spells and combat: the attack table, auras, procs, stances and forms, pets
- professions, gathering, fishing, the auction house, the bank and mail
- travel: flight masters, inns and hearthstones, boats, zeppelins and mage portals
- dungeons and raids with their bosses' scripts, from Ragefire Chasm to Naxxramas
- **companions**: hire up to four allies at an innkeeper, manage their equipment and issue orders
- **bring your online character**: type `/export` in the chat while connected to a server; the next time you start Offline, that character is on the character screen with its gear, bags, spells, skills, reputation, quest log and bar (it keeps its look and level; completed quests, bound hearthstone and flight paths are not known to the client, so those start fresh)

The single-player world data is server-side information (creature, quest and item records from vMaNGOS's database).
Like online play, it still needs **your own converted client files** to draw and play the world.

For custom offline features, see the [Single-player features guide](docs/SINGLEPLAYER.md).

What is still missing compared with vMaNGOS: [`docs/PARITY_GAPS.md`](docs/PARITY_GAPS.md).

## Controls

These are the standard Vita controls (without a shoulder or rear-touch modifier held).

| Input | Action |
|---|---|
| Left stick | Move; push lightly to walk, further to run |
| Right stick | Rotate the camera |
| D-pad | Four basic action-bar slots |
| ✕ (Cross) | Jump; hold to swim upward |
| ○ (Circle) | Cancel |
| □ (Square) | Interact, talk, loot or attack |
| Hold □ for about 1 second | Toggle auto-run; moving with the left stick cancels it |
| △ (Triangle) | Tap to cycle enemies; hold for half a second to clear the target |
| SELECT | Open or close the target's context menu |
| SELECT + D-pad left/right | Previous/next menu tab |
| START | Main menu |
| Tap a creature or NPC | Select it; tap again to interact |
| Tap your own portrait | Target yourself (enabled by default) |

### Action bars

Hold **L**, **R**, or **L + R** to select one of three additional action-bar sets. Each set uses all four D-pad directions and all four face buttons, including Triangle. Together with the four unmodified D-pad slots, this gives **28 bindable action slots per page**. The HUD highlights the active modifiers.

### Companion orders (single-player)

Enable **Settings → Interface → Navigation / more → Back touch → L2/R2 companion keys** to use the rear touchpad for companion orders.

- Hold the left half (L2), right half (R2), or both halves to select one of three companion-order sets.
- While held, the D-pad and face buttons activate companion orders instead of normal actions or spells.
- To bind an order, open **Companions → Orders**, hold the desired rear-touch modifier(s), tap an order, and press the button to assign it.
- Companion modifiers are shown in purple; normal shoulder modifiers are gold. Companion bindings are saved per character.

### Menus and interface

Tap the menu buttons along the bottom of the screen to open windows such as bags, spells, quests, map, chat, companions/social and settings. With a window open, Triangle enters button navigation: use the D-pad to move between buttons, Cross to activate, Square for item/spell information, and Circle or Triangle to leave navigation.

**Screen layouts** (**Settings → Graphics → Layout**): **WoW** (default, world fills the screen), **Panel**, **Split** and **Corner**.

## Optional: fourth CPU core (CapUnlocker)

The Vita reserves its fourth CPU core for system processes. The [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker)
kernel plugin (installed under `*KERNEL` in your taiHEN config, like other kernel plugins) unlocks it for games.
WoWVita can use it, but **never requires it**:

- Enable **Settings → Interface → Navigation / more → Fourth core**. It is **off by default** and takes effect
  immediately; turning it off restores the original scheduling.
- When active, background work (world streaming, loading) may also run on core 3. The main game thread and
  animation stay where they were, and nothing depends exclusively on core 3.
- Without CapUnlocker — or if it is installed but not working — the game detects that at startup and simply
  runs on three cores exactly as before. The settings page says so, and nothing else changes.
- `.dbg cpu` in chat and the `cpu:` lines in `perf_events.txt` show whether the fourth core is available,
  enabled, and actually in use.

Whether it helps depends on where your bottleneck is: expect steadier streaming in busy areas rather than a
large average-FPS jump, and slightly higher battery use while active.

## Reporting bugs and requesting features

**All bug reports must be written in English**, including the issue title, description and steps to reproduce. If English is not your first language, please use a translation tool before submitting your report.

Please [open an issue](../../issues/new/choose) and keep **bug reports and feature requests separate**. Do not combine requests for new features with reports of broken existing functionality. Open separate issues for unrelated bugs or requests.

For bug reports, include your build number, whether you are playing online or in single-player, steps to reproduce the problem, and what you expected to happen. State whether your game data is stored on SD2Vita (yes or no). Attach **`perf_events.txt`** from `ux0:data/wowvita/` where possible.

For feature requests, describe the proposed addition and how it would improve the game. Search existing issues before opening a duplicate. Please make feature requests as either "QOL" or "Parity"

Do not attach or link Blizzard game files.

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
