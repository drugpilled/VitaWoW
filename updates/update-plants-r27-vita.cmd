@echo off
rem Update to data revision 27: update-plants-r27-vita.cmd (keep in the updates folder of the converter download; only the five newest update scripts are kept)
setlocal
rem WoWVita: SMALL reconvert for data revision 27 (every zone gets its own plants again: the converter took each
rem ground plant from the row before the right one, so Silverpine Forest had plants from Durotar, Tirisfal Glades
rem grass from the Barrens and so on). Only the grass is re-made, for every map, as small files (one
rem map*u-plants.w3dp for each map with grass, and commonu-plants.w3dp) that lie over the packs you already have.
rem No ground, no buildings, no interface: minutes instead of the whole conversion, and nothing you have is replaced.
rem   updates/update-plants-r27-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Needs data at exactly revision 26: converted at 26, or at 25 with the updates/update-grass-r26-vita.cmd files installed
rem (keep those files). Anything older needs a full reconvert. The files are one set: copy ALL of them.
rem Then copy them next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is
rem where your packs are). Delete them there to go back.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0..\Data\terrain.MPQ" set "DATA=%~dp0..\Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0..\wowvita-update-plants"
cd /d "%~dp0.."
if not exist "w3dconv.exe" (
  echo w3dconv.exe not found in the converter folder - keep this script in the updates folder inside it.
  pause
  exit /b 1
)
if not exist "%DATA%\terrain.MPQ" if exist "%DATA%\Data\terrain.MPQ" set "DATA=%DATA%\Data"
if not exist "%DATA%\terrain.MPQ" (
  echo Not found: "%DATA%\terrain.MPQ" - choose the Data folder of a full WoW 1.12.1 client.
  pause
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
echo Making the plants update (revision 26 data to revision 27) - log: "%OUT%\log_update_plants.txt"
w3dconv.exe --data "%DATA%" --vita --update-plants --from-revision 26 -o "%OUT%" > "%OUT%\log_update_plants.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_update_plants.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\map0u-plants.w3dp" (
  echo Failed - no map0u-plants.w3dp was made. See "%OUT%\log_update_plants.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\commonu-plants.w3dp" (
  echo Failed - no commonu-plants.w3dp was made. See "%OUT%\log_update_plants.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
findstr /b "update-plants:" "%OUT%\log_update_plants.txt"
echo.
echo Done. Partial update: copy ALL the .w3dp files in "%OUT%" into your existing classic folder, next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Merge them in - do not replace the classic folder.
echo Nothing else changes. Delete the map*u-plants.w3dp files and commonu-plants.w3dp on the Vita to go back to the old grass.
pause
