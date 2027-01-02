@echo off
rem Update to data revision 29: update-spells-r29-vita.cmd (keep in the updates folder of the converter download; only the five newest update scripts are kept)
setlocal
rem WoWVita: SMALL reconvert for data revision 29 (about half of the spell effects were missing: the glow round the
rem hands while casting, Hearthstone's among them, fire, healing light and many more). Only the spell effects are
rem made (commonu-spells.w3dp), as one file that lies over the packs you already have: a minute at most instead of the
rem whole conversion, and nothing you have is replaced.
rem   updates/update-spells-r29-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Needs data at exactly revision 28: converted at 28, or at 27 with the updates/update-water-r28-vita.cmd file installed
rem (keep that file). Anything older needs a full reconvert.
rem Then copy it next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is
rem where your packs are). Delete it there to go back.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0..\Data\terrain.MPQ" set "DATA=%~dp0..\Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0..\wowvita-update-spells"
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
echo Making the spell effects update (revision 28 data to revision 29) - log: "%OUT%\log_update_spells.txt"
w3dconv.exe --data "%DATA%" --vita --update-spells --from-revision 28 -o "%OUT%" > "%OUT%\log_update_spells.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_update_spells.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\commonu-spells.w3dp" (
  echo Failed - no commonu-spells.w3dp was made. See "%OUT%\log_update_spells.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
findstr /b "update-spells:" "%OUT%\log_update_spells.txt"
echo.
echo Done. Partial update: copy commonu-spells.w3dp from "%OUT%" into your existing classic folder, next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Add it - do not replace the classic folder.
echo Nothing else changes. Delete commonu-spells.w3dp on the Vita to go back to the old effects.
pause
