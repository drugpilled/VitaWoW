WoWVita - game data converter for the PS Vita (Windows)

convert-test-vita.cmd   Elwynn Forest + Northshire, interface and sound (a few minutes) - start with this
convert-all-vita.cmd    the whole game (minutes to an hour, depending on your PC; about 5 GB)
                   Both make Vita packs: WoW's own DXT textures at full size and finer models.
wmo-audit.cmd           scans every building of the game for unreadable lighting data (a minute or two, no output pack); send wmo-audit.txt
lighting-check.cmd      Undercity lighting check: a minute, throwaway output, writes lighting-check.txt to send back
update-texts-vita.cmd   re-makes only the text files (spells, descriptions...) in seconds
update-grass-sky-vita.cmd  grass and animated skies only, for a pack made before them (a few minutes, a few MB)
update-maps-vita.cmd    re-makes only the map pictures (ui_maps.w3dp, about a minute)
update-creatures-vita.cmd  SMALL reconvert for data revision 24: only the creature models whose baked animation changed (commonu.w3dp, copy it next to common.w3dp; needs revision 23 data)
make-horizon.cmd   only the horizon: far buildings as one light mesh (a few minutes; drag the classic folder onto it)
make-horizon-and-pvs.cmd
                   after a conversion: far buildings drawn as one light mesh, hidden city
                   buildings skipped (faster; drag the classic folder onto it)
w3dvita.exe        the same with a window: drop your WoW Data folder on it, press a button (start here)
w3dgui.exe         the older window with every option (made for the 3DS version)
w3dconv.exe        the command-line converter
w3dpreview.exe     PNG previews of converted packs

How to use:
0. Easiest: double-click w3dvita.exe, drop your WoW "Data" folder on its window (or drop the folder on w3dvita.exe), press "Quick test".
   The .cmd scripts take a dropped folder too; the WoW client folder (the one that contains Data) works as well.
1. Drag your WoW 1.12.1 "Data" folder onto convert-test-vita.cmd (or double-click it and type the path).
2. The result is in the "classic" folder next to this file.
3. On the Vita, copy that "classic" folder itself (except log_*.txt inside it) into ux0:data/wowvita/ (VitaShell, USB or FTP). One folder per game version: a Wrath conversion goes in "wrath" beside it, and the login screen picker chooses. Data copied loose into ux0:data/wowvita/ (the old layout) still works - the game reads the version from the data itself.
4. Start WoWVita.

The converted files contain data from the game - do not share them.

If your antivirus blocked or deleted one of these programs: they are open source and built by GitHub Actions from
https://github.com/drugpilled/VitaWoW (no admin rights, no network access). SHA256SUMS.txt lists the checksums of this
build; docs/WINDOWS_DOWNLOAD.md in the repository explains the false alarm and how to build the converter yourself.
