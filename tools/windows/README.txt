WoWVita - game data converter for the PS Vita (Windows)

convert-test-vita.cmd   Elwynn Forest + Northshire, interface and sound (a few minutes) - start with this
convert-all-vita.cmd    the whole game (minutes to an hour, depending on your PC; about 5 GB)
                   Both make Vita packs: WoW's own DXT textures at full size and finer models.
update-texts-vita.cmd   re-makes only the text files (spells, descriptions...) in seconds
update-grass-sky-vita.cmd  grass and animated skies only, for a pack made before them (a few minutes, a few MB)
update-maps-vita.cmd    re-makes only the map pictures (ui_maps.w3dp, about a minute)
make-horizon-and-pvs.cmd
                   after a conversion: far buildings drawn as one light mesh, hidden city
                   buildings skipped (faster; drag the wowvita folder onto it)
w3dgui.exe         the same with a window (tick what to convert, press Start)
w3dconv.exe        the command-line converter
w3dpreview.exe     PNG previews of converted packs

How to use:
1. Drag your WoW 1.12.1 "Data" folder onto convert-test-vita.cmd (or double-click it and type the path).
2. The result is in the "wowvita" folder next to this file.
3. On the Vita, copy everything from "wowvita" except log_*.txt to ux0:data/wowvita/ (VitaShell, USB or FTP).
4. Start WoWVita.

The converted files contain data from the game - do not share them.
