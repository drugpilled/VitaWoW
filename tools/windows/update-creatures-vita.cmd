@echo off
setlocal
rem WoWVita: SMALL reconvert for data revision 24 (creature animation variations) - only the creature models whose
rem baked animation actually changed, as one small file (commonu-creatures.w3dp, its own slot: it does not overwrite the grass update) that lies over the packs you already have.
rem No maps, no textures, no interface: minutes instead of the whole conversion, and nothing you have is replaced.
rem   update-creatures-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Needs data converted at exactly revision 23. It credits revision 24 only; any other base still needs a full reconvert (or the later small updates in order).
rem Then copy commonu-creatures.w3dp next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Delete it there to go back.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0wowvita-update-creatures"
cd /d "%~dp0"
if not exist "w3dconv.exe" (
  echo w3dconv.exe not found next to this script - keep the script in the converter folder.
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
echo Making the creature update (revision 23 data to revision 24) - log: "%OUT%\log_update_creatures.txt"
w3dconv.exe --data "%DATA%" --vita --update-creatures --from-revision 23 -o "%OUT%" > "%OUT%\log_update_creatures.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_update_creatures.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\commonu-creatures.w3dp" (
  echo Failed - no commonu-creatures.w3dp was made. See "%OUT%\log_update_creatures.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
findstr /b "update-creatures:" "%OUT%\log_update_creatures.txt"
echo.
echo Done. Partial update: copy "%OUT%\commonu-creatures.w3dp" into your existing classic folder, next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Merge it in - do not replace the classic folder.
echo Nothing else changes. Delete commonu-creatures.w3dp on the Vita to go back to the old creature models.
pause
