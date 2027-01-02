WoWVita - game data converter for the PS Vita (Windows)

convert-test-vita.cmd   Elwynn Forest + Northshire, interface and sound (a few minutes) - start with this
convert-all-vita.cmd    the whole game (minutes to an hour, depending on your PC; about 5 GB)
                   Both make Vita packs: WoW's own DXT textures at full size and finer models.
wmo-audit.cmd           scans every building of the game for unreadable lighting data (a minute or two, no output pack); send wmo-audit.txt
lighting-check.cmd      Undercity lighting check: a minute, throwaway output, writes lighting-check.txt to send back
updates/  the five newest small-update scripts, each named for the data revision it updates to
updates/update-texts-r29-vita.cmd   re-makes only the text files (spells, descriptions...) in seconds
updates/update-grass-r26-vita.cmd  SMALL reconvert revision 25 -> 26: Eastern Kingdoms grass (map0u-grass.w3dp + commonu-grass.w3dp, copy BOTH next to common.w3dp; needs exactly revision 25 data)
updates/update-plants-r27-vita.cmd  SMALL reconvert revision 26 -> 27: the right plants in every zone (map*u-plants.w3dp for each map + commonu-plants.w3dp, copy ALL next to common.w3dp; needs exactly revision 26 data)
updates/update-water-r28-vita.cmd  SMALL reconvert revision 27 -> 28: the water's own colours over the day and its opacity (commonu-water.w3dp, copy it next to common.w3dp; needs exactly revision 27 data)
updates/update-spells-r29-vita.cmd  SMALL reconvert revision 28 -> 29: the spell effects that were missing (commonu-spells.w3dp, copy it next to common.w3dp; needs exactly revision 28 data)
make-dungeon-visibility.cmd
                   optional: dungeons and raids skip what is hidden behind walls (drag the classic folder onto it)
make-horizon.cmd   only the horizon: far buildings as one light mesh (a few minutes; drag the classic folder onto it)
make-horizon-and-pvs.cmd
                   after a conversion: far buildings drawn as one light mesh, hidden city
                   buildings skipped (faster; drag the classic folder onto it)
w3dvita.exe        the same with a window: drop your WoW Data folder on it, press a button (start here)
w3dgui.exe         the older window with every option (made for the 3DS version)
w3dconv.exe        the command-line converter
w3dpreview.exe     PNG previews of converted packs
offline_texts_<locale>.ltxtz  bundled open-source offline quest/creature/item texts per
                   language (deDE/frFR/esES/ruRU/ptBR, from the vMaNGOS world database);
                   the converter copies the one for your picked language automatically -
                   keep these files beside the converter

How to use:
0. Easiest: double-click w3dvita.exe, drop your WoW "Data" folder on its window (or drop the folder on w3dvita.exe), press "Quick test".
   The .cmd scripts take a dropped folder too; the WoW client folder (the one that contains Data) works as well.
   Language - read this before converting:
   - Picking a language always gives that language's menus, keyboard and offline
     quest/creature/item texts (bundled translations below), even from an English
     client, and tells the server that language. Spell/zone/item names, map art and
     voices come from your client files, so those follow your client's language:
     for everything in German use a deDE client, French frFR, Spanish esES,
     Russian ruRU. From an English client those names stay English.
   - In w3dvita.exe, the Language button (bottom right) sets BOTH the window's language and the
     language the game is exported in. Pick it before converting, then drop your
     Data folder and convert as normal (that language's client for names/voices too).
   - The .cmd scripts ask for the language instead (Enter = English), or take it as an extra
     argument, e.g. convert-all-vita.cmd "C:\Games\WoW\Data" classic de
     (en, de, fr, es, ru, pt, or enUS, deDE, frFR, esES, ruRU, ptBR).
   - Partial updates (Update texts / updates/update-texts-r29-vita.cmd) must use the SAME language as your
     conversion, or your texts change language. The scripts warn about this.
   - Add or change a language later without reconverting everything: pick the language, drop
     your Data folder, point the output at your existing conversion folder, press
     "Update language only". It writes just that language into lang/<locale>/ beside your data.
     Repeat per language to keep several side by side, then copy the folder to the Vita again.
     In game, the login screen picker and Settings > Interface switch the whole game between
     converted languages (menus at once, converted texts on restart). A language you have not
     converted is menus-only and marked UI-only.
   - Offline texts are the exception: quest/creature/item/gossip/page texts for offline play
     come from open-source translations bundled with this converter (offline_texts_<locale>.ltxtz,
     from the vMaNGOS world database). Picking a language copies its file in automatically -
     Whole game, Update language only and update-texts all do - so offline play speaks your
     language even from an English client. English fallback where a translation is missing.
   - Brazilian Portuguese: 1.12 never had an official ptBR client, so there are no official
     Portuguese spell/zone texts to convert. Portugues still gives Portuguese menus/keyboard,
     offline texts from the bundled translation, and announces ptBR to the server; converted
     spell/zone texts are Portuguese only from a fan-translated client, otherwise English.
1. Drag your WoW 1.12.1 "Data" folder onto convert-test-vita.cmd (or double-click it and type the path).
2. The result is in the "classic" folder next to this file.
3. On the Vita, copy that "classic" folder itself (except log_*.txt inside it) into ux0:data/wowvita/ (VitaShell, USB or FTP). One folder per game version: a Wrath conversion goes in "wrath" beside it, and the login screen picker chooses. Data copied loose into ux0:data/wowvita/ (the old layout) still works - the game reads the version from the data itself.
4. Start WoWVita.

The converted files contain data from the game - do not share them.

If your antivirus blocked or deleted one of these programs: they are open source and built by GitHub Actions from
https://github.com/drugpilled/VitaWoW (no admin rights, no network access). SHA256SUMS.txt lists the checksums of this
build; docs/WINDOWS_DOWNLOAD.md in the repository explains the false alarm and how to build the converter yourself.

Game versions, updates and saves (the short version):
- One folder per game version on the Vita: ux0:data/wowvita/classic/ for classic (1.12.1),
  ux0:data/wowvita/wrath/ for Wrath (3.3.5a). This converter makes the classic folder;
  copy the folder itself into ux0:data/wowvita/. Wrath support is still merging in - the
  login screen picker shows Wrath greyed out until that code lands; classic is playable today.
- Old installs with data loose in ux0:data/wowvita/ keep working: the game reads the version
  from the data itself. Never mix both versions' files in one folder - the game will refuse
  and name the files that disagree.
- Small updates: when only one kind of data changes, an updates/update-<thing>-r<revision>-vita.cmd script in the updates folder
  makes small file(s) in their own slot (e.g. commonu-creatures.w3dp), so small updates
  compose instead of overwriting each other. They are scripts only, not in the converter window.
  Copy them next to your packs (inside classic/, or the wowvita root if your packs are
  loose there). No full reconvert; deleting them undoes it. A small update applies only on
  exactly the data revision it was made for.
  If the game instead says your data is outdated and no small script applies, run the whole
  conversion again, then delete any leftover commonu*.w3dp / map*u*.w3dp files.
- Your settings and saves are in ux0:data/wowvita/saves/ - back that folder up. Display/input
  settings are shared; each version keeps its own login/hotbars/saves under saves/classic/
  and saves/wrath/. Existing saves move into saves/classic/ automatically.
