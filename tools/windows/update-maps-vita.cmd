@echo off
rem WoWVita: re-makes only the map pictures (world map, zone maps, minimap, loading screens) from your WoW data - a minute,
rem nothing else is converted. Use it when a new build has better maps (full resolution, Undercity ...).
rem   update-maps-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Then copy ui_maps.w3dp next to ui.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). The game lays it over the old maps.
setlocal
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0wowvita-maps"
cd /d "%~dp0"
if not exist "%DATA%\terrain.MPQ" if exist "%DATA%\Data\terrain.MPQ" set "DATA=%DATA%\Data"
if not exist "%DATA%\terrain.MPQ" (
  echo Not found: "%DATA%\terrain.MPQ" - choose the Data folder of a full WoW 1.12.1 client.
  pause
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
w3dconv.exe --data "%DATA%" --ui --ui-maps-only -o "%OUT%\ui_maps.w3dp" > "%OUT%\log_maps.txt" 2>&1
if errorlevel 1 (
  echo Failed - see "%OUT%\log_maps.txt".
  pause
  exit /b 1
)
echo.
echo Done. Partial update: copy "%OUT%\ui_maps.w3dp" into your existing classic folder, next to ui.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Merge it in - do not replace the classic folder.
pause
