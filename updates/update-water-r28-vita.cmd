@echo off
rem Update to data revision 28: update-water-r28-vita.cmd (keep in the updates folder of the converter download; only the five newest update scripts are kept)
setlocal
rem WoWVita: SMALL reconvert for data revision 28 (lakes, rivers and the sea take the original's own colours for the
rem hour of the day, and are as clear or murky as their zone). Only one small file is made (commonu-water.w3dp), which
rem lies over the packs you already have: seconds instead of the whole conversion, and nothing you have is replaced.
rem   updates/update-water-r28-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Needs data at exactly revision 27: converted at 27, or at 26 with the updates/update-plants-r27-vita.cmd files installed
rem (keep those files). Anything older needs a full reconvert.
rem Then copy it next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is
rem where your packs are). Delete it there to go back.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0..\Data\terrain.MPQ" set "DATA=%~dp0..\Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0..\wowvita-update-water"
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
echo Making the water update (revision 27 data to revision 28) - log: "%OUT%\log_update_water.txt"
w3dconv.exe --data "%DATA%" --vita --update-water --from-revision 27 -o "%OUT%" > "%OUT%\log_update_water.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_update_water.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\commonu-water.w3dp" (
  echo Failed - no commonu-water.w3dp was made. See "%OUT%\log_update_water.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
findstr /b "update-water:" "%OUT%\log_update_water.txt"
echo.
echo Done. Partial update: copy commonu-water.w3dp from "%OUT%" into your existing classic folder, next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Add it - do not replace the classic folder.
echo Nothing else changes. Delete commonu-water.w3dp on the Vita to go back to the old water.
pause
