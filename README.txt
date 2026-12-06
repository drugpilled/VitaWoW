WoWVita - game data converter for the PS Vita (Windows)

convert-test.cmd   Elwynn Forest + Northshire, interface and sound (tens of minutes) - start with this
convert-all.cmd    the whole game (hours, several GB)
convert-test-vita.cmd / convert-all-vita.cmd
                   the same, as Vita packs: WoW's own DXT textures at full size and finer models (sharper, bigger;
                   needs WoWVita build 1 or newer)
update-texts-vita.cmd
                   re-makes only the text files (spells, descriptions...) in seconds
make-horizon-and-pvs.cmd
                   after a conversion: far buildings drawn as one light mesh, hidden city
                   buildings skipped (faster; drag the wowvita folder onto it)
w3dgui.exe         the same with a window (tick what to convert, press Start)
w3dconv.exe        the command-line converter
w3dpreview.exe     PNG previews of converted packs

How to use:
1. Drag your WoW 1.12.1 "Data" folder onto convert-test.cmd (or double-click it and type the path).
2. The result is in the "wowvita" folder next to this file.
3. On the Vita, copy everything from "wowvita" except log_*.txt to ux0:data/wowvita/ (VitaShell, USB or FTP).
4. Start WoWVita.

The converted files contain data from the game - do not share them.
