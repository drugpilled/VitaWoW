@echo off
rem Update to data revision 31: update-transports-r31-vita.cmd (keep in the updates folder of the converter download; only the five newest update scripts are kept)
setlocal
rem WoWVita: SMALL reconvert for data revision 31 (ships and the Deeprun Tram; zeppelins are left as they were: their decks on every level and
rem their walls and rails were not solid, you could walk through them). Only the transport collision is made
rem (commonu-transports.w3dp), as one file that lies over the packs you already have: a minute or two instead of the
rem whole conversion, and nothing you have is replaced.
rem   updates/update-transports-r31-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Needs data at exactly revision 30: converted at 30, or at 29 with the updates/update-nav-r30-vita.cmd files installed
rem (keep those files). Anything older needs a full reconvert.
rem Then copy it next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is
rem where your packs are). Delete it there to go back.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0..\Data\terrain.MPQ" set "DATA=%~dp0..\Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0..\wowvita-update-transports"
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
echo Making the ship and tram collision update (revision 30 data to revision 31) - log: "%OUT%\log_update_transports.txt"
w3dconv.exe --data "%DATA%" --vita --update-transports --from-revision 30 -o "%OUT%" > "%OUT%\log_update_transports.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_update_transports.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\commonu-transports.w3dp" (
  echo Failed - no commonu-transports.w3dp was made. See "%OUT%\log_update_transports.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
findstr /b "update-transports:" "%OUT%\log_update_transports.txt"
echo.
echo Done. Partial update: copy commonu-transports.w3dp from "%OUT%" into your existing classic folder, next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Add it - do not replace the classic folder.
echo Nothing else changes. Delete commonu-transports.w3dp on the Vita to go back to the old ships.
pause
