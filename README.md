# WoWVita

**World of Warcraft on the PS Vita.** A native Vita client for **classic era 1.12.1**: online on 1.12.1 private
servers, plus a full single-player world that needs no server. The whole game — interface,
converted texts, offline quests and keyboard — is available in **English, German, French,
Spanish, Russian and Brazilian Portuguese** (see [Converting in your language](#converting-in-your-language)).

**Wrath of the Lich King (3.3.5a) support is in progress**, merging in from a contributor's fork. This build
already recognises Wrath converted data and can hold both versions side by side (below), but it cannot play
Wrath yet: the login-screen picker shows Wrath greyed out until that code merges. Classic is the playable game
today; nothing about your classic install changes.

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
- Wrath (3.3.5a) data alone is **not playable yet** (see above) — you need classic data to play today.

## Download

- **Full game (recommended):** [Download the nightly VPK](../../releases/download/nightly/VitaWoW.vpk), or find the latest numbered `VitaWoW-bN.vpk` on the [builds branch](../../tree/builds).
- **Lite:** `VitaWoWLite-bN.vpk` on the builds branch, when available. Intended for online play; it includes only a small offline sample, not the full single-player world. Lite is rebuilt separately and may be older than the full build.
- **Windows converter:** open the [builds-converter branch](../../tree/builds-converter), select **Code → Download ZIP**, and extract the entire archive on your PC. If your browser or antivirus blocks it, see [Windows says the converter is a virus](docs/WINDOWS_DOWNLOAD.md).

Nightly builds are development builds and may contain bugs.

## First-time installation

1. Transfer the full game's VPK to your Vita and install it using VitaShell.
2. On your PC, open **`w3dvita.exe`** from the extracted converter folder. Keep the other executables and accompanying files in that folder.
3. Drag your own WoW **1.12.1 Data folder** into the converter window, or use **Browse...**. The converter should report **Game data found.**
4. Choose an output folder (the default is `classic` beside the converter — a drop-in folder, see step 7), and pick your language with the **Language** button at the bottom right **before** converting — see [Converting in your language](#converting-in-your-language) below. Menus and offline quest/creature/item texts come in that language even from an English client; spell/zone names and voices come from your client files — see below.
5. Select **Whole game** to convert both continents, dungeons, interface, sound and other game assets. Allow roughly 5 GB for the output; conversion time depends on your PC. **Quick test** is optional and converts only Elwynn Forest and Northshire, not the full playable world.
6. Optionally enable the horizon meshes and city visibility lists before starting **Whole game**. These improve distant scenery and city rendering; visibility generation can take up to an additional hour. Leave the uncapped player model and animation options disabled for a normal installation.
7. Wait until conversion finishes successfully. Use **Open folder** to locate the output. Copy the output folder itself — the **`classic`** folder, except any `log_*.txt` inside it — into **`ux0:data/wowvita/`** on the Vita, so the data sits at `ux0:data/wowvita/classic/`. One folder per game version: a Wrath conversion later goes in `wrath/` beside it, and the login-screen picker chooses between them. (Older installs with the files loose in `ux0:data/wowvita/` keep working — the game reads the version from the data itself — but new installs should use the folder.)
8. Launch WoWVita. Choose **Offline** for single-player, or enter your compatible server and account details and choose **Login** for multiplayer.

The first time you visit a place, the game compiles shaders and caches them in `ux0:data/wowvita/shaders/`. Later visits should load faster.

## Converting in your language

Supported languages: English, German (deDE), French (frFR), Spanish (esES), Russian (ruRU) and
Brazilian Portuguese (ptBR). The whole game follows the language: converted spell/zone/item texts,
map pictures, the interface, the keyboard, and the language the game tells the server (so online
quest and NPC texts can answer in it). Offline quest, creature, item, gossip and page texts
come from open-source translations bundled with the converter (the vMaNGOS world database
locales and its ptBR translation set), copied in automatically for the language you pick -
so offline play speaks your language even from an English client.

**What comes from where.** Picking a language always gives you that language's menus,
keyboard, and offline quest/creature/item/gossip/page texts (bundled open-source
translations, above) — even converting from an English client — and tells the server
that language, so online quest and NPC texts can answer in it. What still comes from
your own client files is the game-data text: spell, zone and item names, map art and
voices. Those are in your client's language, so for *everything* in German you want a
German (deDE) client, French frFR, and so on; from an English client those names stay
English while the rest speaks your language.

To convert in your language:

1. In `w3dvita.exe`, press the **Language** button (bottom right) and pick your language. That one
   choice sets both the converter window's language and the language the game is exported in.
2. Drop your client **Data** folder on the window and convert as normal (**Whole game**) — that language's client if you have it, for spell/zone names and voices too.
3. Copy the `classic` folder to the Vita as in step 7 above, start the game, and pick the same
   language on the login screen or in **Settings → Interface**. Menus switch at once; converted
   texts apply on restart.

Using the `.cmd` scripts instead: they ask for the language (Enter = English), or take it as an
argument — `convert-all-vita.cmd "C:\Games\WoW\Data" classic de` (en, de, fr, es, ru, pt, or the
full codes enUS, deDE, frFR, esES, ruRU, ptBR). Partial updates such as **Update texts** /
`updates/update-texts-r29-vita.cmd` must use the same language as your conversion, or they replace your texts
with the other language — the scripts warn about this.

**Adding or changing a language later** — no full reconvert: in `w3dvita.exe`, pick the new
language, drop your client Data folder, point the output at your existing conversion
folder, and press **Update language only**. It writes just that language's texts and interface
into `lang/<locale>/` beside your existing data. Repeat per language to keep several side by side,
then copy the folder to the Vita again. In game, the login-screen picker and
**Settings → Interface** language switch the whole game between the languages you converted
(menus at once, converted texts on restart). A language you have not converted can still be
picked for the menus only — it is marked UI-only.

**Brazilian Portuguese is the special case:** 1.12 never had an official ptBR client, so there are
no official Portuguese spell/zone texts to convert. Picking Português still gives you Portuguese
menus and keyboard, offline quest/item/creature texts from the bundled open-source translation,
and the game announces ptBR to the server so servers with Portuguese texts can answer in
Portuguese; converted spell/zone texts are Portuguese only if your client files are (a
fan-translated client), otherwise they stay English.

## Game versions: classic and Wrath side by side

One VPK runs whichever version's converted data you give it. Converted packs say which game they came from, and
the game checks before it starts — filenames alone cannot tell them apart, so never mix files from both versions
in one folder.

```
ux0:data/wowvita/
  classic/   classic (1.12.1) data files
  wrath/     Wrath (3.3.5a) data files
  saves/     your settings and saves (below)
```

- **New installs:** copy the converter's `classic` folder into `ux0:data/wowvita/` as in step 7 above. A Wrath
  conversion later goes in `wrath/` beside it, the same way.
- **Older installs keep working.** Data copied loose into `ux0:data/wowvita/` (the old layout) is recognised
  from the data itself — classic loose data runs classic, nothing to move and no reconvert needed.
- **The picker:** the login screen has **Classic | Wrath** buttons directly above the Changelog button. The
  version you are running is outlined. A version can only be picked when its data is on the card **and** this
  build can run it, so Wrath stays greyed out until its code merges. Picking the other version applies the
  next time you start the game (the game tells you to restart); picking the version already running keeps it.
- **Only one version on the card? It just runs**, whatever an old saved choice says.
- **Broken data does not trap you.** If the chosen version's data is corrupt, half-copied or mixed with the
  other version's files, the game skips it, says plainly on the login screen what was skipped and why, and
  runs the usable version instead. It only stops when nothing usable is on the card, and then it names every
  problem it found.
- **Offline is classic-only** for now. The Offline button is disabled while a version without an offline
  world is running.

## Your settings and saves

Everything of yours lives in **`ux0:data/wowvita/saves/`** — that one folder is what to back up.

- **Shared between versions:** display/input/interface settings (`pad.txt`) and the picker choice
  (`game_version.txt`). Set them once, they apply to either game.
- **Per version:** `saves/classic/` and `saves/wrath/` each hold that version's login (server, account,
  realm, last character), per-character hotbar layouts, quest watch, and — classic only — the offline world
  saves and character exports. A Wrath realm list can never overwrite your classic one.
- **Upgrading is automatic.** Existing flat `saves/` files are classic by definition and move into
  `saves/classic/` on first start; nothing is overwritten and shared settings stay where they are. You do
  not need to move anything by hand.
- Downgrading to a much older build after this migration means copying `saves/classic/` back into `saves/`
  by hand — keep a backup of `saves/` if you switch builds.
- **Hand edits survive.** Your own notes, unknown keys and lines the game cannot read in `pad.txt`, the
  per-version `login.cfg` and the offline realm rules are kept whole through a save — including anything
  past the part the game reads at startup — instead of being wiped by the next settings change. On a first
  run with no saved language, the interface starts in your converted data's language.

## Updating an existing installation

Install the newer full VPK over the existing application using VitaShell. Do not uninstall the game or delete `ux0:data/wowvita/` just to update. Back up your data folder, especially its `saves/` subfolder (hotbar layouts, offline saves and settings, all in one place), before updating.

You do not need to reconvert your game data for every VPK update. When an update does change converted data,
the changelog and release notes say which kind it is:

- **Small update:** only one kind of data changed (for example creature models). The converter package includes
  an update script for it — `updates/update-<thing>-r<revision>-vita.cmd` (for example `updates/update-spells-r29-vita.cmd`). Drag your WoW
  Data folder onto it; it makes one small file (for example `commonu-creatures.w3dp`); each small update has its own file name, so several can sit beside your packs at once. Copy that file **next to your
  packs** — into `ux0:data/wowvita/classic/`, or the `wowvita` root if your packs are loose there. That is the
  whole update: no full reconvert, and deleting that file undoes it. The script says if your data is too old
  for the small update. The walking-map update (`updates/update-nav-r30-vita.cmd`) is the exception: drag your
  **converted** `classic` folder onto it instead, and copy every `map*u-nav.w3dp` it makes.
- **Full reconvert:** everything changed. The game shows "Your converted game data is outdated. Please
  reconvert with the latest converter." Download the latest Windows converter and run **Whole game** again. Copy the *contents* of the updated output folder into your existing data folder (`ux0:data/wowvita/classic/` for current installs, or the `wowvita` root for older loose-file installs — partial updates must go beside the packs they update, or they are ignored), replacing converted files while preserving your saves and settings. Delete any `commonu*.w3dp`/`map*u*.w3dp` update-overlay files left from small updates: after a full reconvert they are stale. A small update applies only on exactly the data revision it was made for and credits only the next one, so data several revisions behind still gets the reconvert notice; the grass update is two files and both must be copied. Do not copy the output folder *into* `classic/` (that makes `classic/classic/`, which is never read). Regenerate optional horizon meshes and city visibility lists if you use them.

The converter also offers targeted updates for texts, grass and sky, map pictures, horizon meshes, and the small creature/grass updates above. Use these when specifically appropriate; they are not substitutes for a full reconversion when required.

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
| ○ (Circle) | Cancel; in any window (menu or NPC, open or folded away) or the keyboard, go back or close it, even with an action-bar set or a rear key section active — unless a bind is armed, where Circle is the button being bound |
| □ (Square) | Interact, talk, loot or attack |
| Hold □ alone for about 1 second | Toggle auto-run (not inside a window — folded away counts — or the keyboard; opening one stops it); moving with the left stick cancels it |
| △ (Triangle) | Tap to cycle enemies; hold for half a second to clear the target (with a set or rear key section active — held or toggled — it is that set's slot; with a window open and none active, it enters button navigation; while a bind is armed it is fixed, like Cross and Square) |
| SELECT | With a menu window open, the target's context menu; with none, reopen the last menu window (under an NPC window, a confirmation, the death page or the keyboard it does nothing; what the press meant is what its release does, even if a window opens or closes while it is held) |
| SELECT + D-pad left/right | Previous/next menu tab (opens the window if it was closed; menu tabs only, not under an NPC window or while binding/dragging) |
| START | Main menu (not under an NPC window); START with anything else — SELECT included — is the menu only, and so is anything pressed while START is held: no slot, jump, tab turn or section toggle rides along, and a button held through it stays dead until it is let go and pressed again |
| Tap a creature or NPC | Select it; tap again to interact |
| Tap your own portrait | Target yourself (Settings → Controls → Touch taps, on by default; no window open). Tapping empty ground clears the target only if that separate toggle is on |

### Action bars

Hold **L**, **R**, or **L + R** to select one of three additional action-bar sets (or tap them, with Settings → Controls set to Toggle; switching between Hold and Toggle clears any active set). Each set uses all four D-pad directions and all four face buttons, including Triangle. Together with the four unmodified D-pad slots, this gives **28 bindable action slots per page**. The HUD highlights the active modifiers.

### Key sections: L1/R1, L2/R2, L3/R3

There are three key sections: the shoulders (**L1/R1**), the rear touchpad's top quadrants (**L2/R2**) and its bottom
quadrants (**L3/R3**). Enable each rear section separately under **Settings → Controls → Back touch** (**L2/R2 keys**, **L3/R3 keys**); both are off by default.

- Pressing a section key switches to that section — most recent press wins, sections never combine. Within a
  section, left, right or both keys select one of three sets of eight D-pad/face-button binds.
- Hold-versus-toggle follows your existing modifier setting.
- Anything hotkeyable binds to any section: spells, items and pet actions on the rear sections, companion orders
  and emotes on the shoulder bars. To bind, activate the section, pick the spell/item/order/emote on its page, and
  press the button to assign it.
- On the bars the shoulder section is gold, L2/R2 is purple and L3/R3 is cyan. Bindings are saved per character,
  and existing companion key binds keep working.
- A rear quadrant already touched when its section is switched on forms no section until it is let go and
  touched again, and a rear touch or shoulder held through binding or the wardrobe does nothing on the
  other side until it is pressed again.

### Menus and interface

Tap the menu buttons along the bottom of the screen to open windows such as bags, spells, quests, map, chat, companions/social and settings. With a window open and no action-bar set active, Triangle enters button navigation: use the D-pad to move between buttons, the enter button (Cross, or Circle on Japanese systems) to activate, Square for item/spell information (nothing on a button with no information), Triangle to leave navigation, and the back button (Circle, or Cross on Japanese systems) to go back or close the window. SELECT + D-pad left/right still turns menu tabs while navigating; shoulders and the rear pad form no set until navigation is left (a rear touch held through leaving it forms none either), and arming a bind leaves it. Circle pressed with Triangle is Circle's (back/close), and Cross, Square or the D-pad pressed with Triangle is the toggle's alone; START leaves navigation with the menu. Rapid presses queue in order — up to eight, a ninth drops the oldest — and a queued press fires only if its page and button are still there when its turn comes; Triangle pressed while a press is still going through queues behind it and toggles in its turn. A D-pad press with Cross or Square only moves the focus, but a repeat step never eats them: they press the button the focus was on. Buttons held through navigation, a bind, the wardrobe, a notice or the login screens do nothing on the other side until they are let go and pressed again, navigation stays inside a modal window instead of escaping to the tab bar, and in the wardrobe the focus stays where you put it while you pick a target, slot or appearance. A queued press also drops if the rows under it changed while it waited, instead of pressing whatever row took their place. A data or map notice owns touch, buttons and the rear pad until it is answered: nothing pressed or held under it acts afterwards.

The world fills the screen; windows open over it and fold away to a bar.

## Optional: fourth CPU core (CapUnlocker)

The Vita reserves its fourth CPU core for system processes. The [CapUnlocker](https://github.com/GrapheneCt/CapUnlocker)
kernel plugin (installed under `*KERNEL` in your taiHEN config, like other kernel plugins) unlocks it for games.
WoWVita can use it, but **never requires it**:

- Enable **Settings → Graphics → More → Fourth core**. It is **off by default** and takes effect
  immediately; turning it off restores the original scheduling.
- When active, background work (world streaming, loading) may also run on core 3. The main game thread and
  animation stay where they were, and nothing depends exclusively on core 3.
- Without CapUnlocker — or if it is installed but not working — the game detects that at startup and simply
  runs on three cores exactly as before. The settings page says so, and nothing else changes.
- `.dbg drawthread off` in chat makes the game wait for every draw again (to compare, or to rule the drawing thread out
  when something looks wrong); `.dbg drawthread on` or a restart undoes it. (Off on the Vita for now: it crashed at the start.)
- `.dbg drawdirect off` in chat hands every draw to the GL library again instead of straight to the graphics chip (to
  compare, or when something looks wrong; it stays off until `.dbg drawdirect on`). After a crash in the first seconds of
  drawing that way the game switches it off by itself.
- `.dbg cpu` in chat and the `cpu:` lines in `perf_events.txt` show whether the fourth core is available,
  enabled, and actually in use.

Whether it helps depends on where your bottleneck is: expect steadier streaming in busy areas rather than a
large average-FPS jump, and slightly higher battery use while active.

## Troubleshooting

- **"Mixed game versions" message:** files from both versions are in one folder. Keep each version's files in
  its own folder (`classic/` or `wrath/`); the message names the files that disagree.
- **Wrath button greyed out:** this build cannot play Wrath yet (support is merging in). Your Wrath data is
  recognised and safe where it is; classic is the playable version today.
- **A file is named as missing or in the wrong folder:** side files (interface, quest data, sound, texts)
  belong with their version, in `classic/` or `wrath/`. The game never borrows them from the other version,
  because that would hide the missing file instead of telling you. Move the named file into the named folder.
  (One exception: an older classic install with side files still loose in `ux0:data/wowvita/` keeps working.)
- **"Data outdated, please reconvert":** your converted data is older than this build needs. Check the
  changelog: a small update script may be enough (above); otherwise run **Whole game** with the latest
  converter. After a full reconvert, delete leftover `commonu*.w3dp` / `map*u*.w3dp` small-update files — they
  are stale and the game ignores them, but they only cause confusion.
- **The wrong copy of classic runs:** if classic data exists both loose in `ux0:data/wowvita/` and in
  `classic/`, the loose copy wins (so old installs behave as before) and the login screen says so. Delete
  the loose packs to use the foldered copy.
- **Game is in the wrong language / menus only:** switching needs a restart for converted
  texts. Spell/zone names follow your client files' language — converting from an English
  client keeps those names English; menus and offline texts still switch. A language marked UI-only was never converted —
  use
  **Update language only** in the converter (above), copy the folder over again, then switch
  in **Settings → Interface** and restart.
- **Offline quests are English but menus are not:** your conversion predates the bundled
  offline translations. Run **Update language only** (or `updates/update-texts-r29-vita.cmd`) in your
  language and copy the result over; no full reconvert.
- **Nothing found / game will not start:** the message names the folders it looked in and what was wrong
  with anything it found. Check the data is at `ux0:data/wowvita/classic/` (not `classic/classic/` — copying
  the folder *into* `classic/` is the classic mistake), and that the copy finished.

## Reporting bugs and requesting features

**All bug reports must be written in English**, including the issue title, description and steps to reproduce. If English is not your first language, please use a translation tool before submitting your report.

Please [open an issue](../../issues/new/choose) and keep **bug reports and feature requests separate**. Do not combine requests for new features with reports of broken existing functionality. Open separate issues for unrelated bugs or requests.

The bug form asks for your **game version** (classic or Wrath), online or single-player, build number, data
revision and folder layout — answer those and the report reaches the right person. Include steps to reproduce
the problem and what you expected to happen. State whether your game data is stored on SD2Vita (yes or no).
Attach **`perf_events.txt`** from `ux0:data/wowvita/` where possible.

For feature requests, describe the proposed addition and how it would improve the game. Search existing issues before opening a duplicate. Please make feature requests as either "QOL" or "Parity"

Do not attach or link Blizzard game files.

## Contributing

New here? Start with the [contribution guide](docs/CONTRIBUTING_GUIDE.md) — ways to help, setup, and how a
change gets merged. Classic/offline work and Wrath work land differently — read [CONTRIBUTING.md](CONTRIBUTING.md) first.
The short version: classic pull requests target `main`; Wrath pull requests target the `wrath-merge` test
branch, one system at a time, and merge to `main` only when both versions pass. The design is in
[docs/GAME_VERSIONS.md](docs/GAME_VERSIONS.md) and the Wrath how-to in [docs/WRATH_MERGE.md](docs/WRATH_MERGE.md).
Issues are labelled by version (`version: classic` / `version: wrath`) so reports reach the right person.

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
