@echo off
rem Update to data revision 26: update-grass-r26-vita.cmd (keep in the updates folder of the converter download; only the five newest update scripts are kept)
setlocal
rem WoWVita: SMALL reconvert for data revision 26 (Silverpine Forest keeps the bright yellow-green Elwynn and
rem Westfall plants out) - only the grass of the Eastern Kingdoms map is re-made, as small files (map0u-grass.w3dp
rem and commonu-grass.w3dp, their own slots: they do not overwrite the creature update) that lie over the packs you already have and replace just the grass in them. No maps, no
rem textures of the ground, no interface: minutes instead of the whole conversion, and nothing you have is
rem replaced.
rem   updates/update-grass-r26-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Needs data converted at exactly revision 25. The two files are a pair: copy BOTH - neither half works alone. Any other base still needs a full reconvert.
rem Then copy map0u-grass.w3dp and commonu-grass.w3dp next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the
rem wowvita root if that is where your packs are). Delete both there to go back.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0..\Data\terrain.MPQ" set "DATA=%~dp0..\Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0..\wowvita-update-grass"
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
echo Making the grass update (revision 25 data to revision 26) - log: "%OUT%\log_update_grass.txt"
w3dconv.exe --data "%DATA%" --vita --update-grass --from-revision 25 -o "%OUT%" > "%OUT%\log_update_grass.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_update_grass.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\map0u-grass.w3dp" (
  echo Failed - no map0u-grass.w3dp was made. See "%OUT%\log_update_grass.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\commonu-grass.w3dp" (
  echo Failed - no commonu-grass.w3dp was made. See "%OUT%\log_update_grass.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
findstr /b "update-grass:" "%OUT%\log_update_grass.txt"
echo.
echo Done. Partial update: copy BOTH "%OUT%\map0u-grass.w3dp" and "%OUT%\commonu-grass.w3dp" into your existing classic folder, next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Merge them in - do not replace the classic folder.
echo Nothing else changes. Delete map0u-grass.w3dp and commonu-grass.w3dp on the Vita to go back to the old grass.
pause
