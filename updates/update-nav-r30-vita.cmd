@echo off
rem Update to data revision 30: update-nav-r30-vita.cmd (keep in the updates folder of the converter download; only the five newest update scripts are kept)
setlocal
rem WoWVita: SMALL reconvert for data revision 30 - the walking map offline creatures path on (the same kind of map
rem the vanilla server uses). It is made from your converted map packs, so no game client is needed: one small
rem map<ID>u-nav.w3dp per map, laid over the packs you already have. Nothing you have is replaced.
rem   updates/update-nav-r30-vita.cmd ["<your converted classic folder>"]   (or drag that folder onto this file)
rem Needs data at revision 29 (run the earlier updates first). Copy every map*u-nav.w3dp next to common.w3dp on the
rem Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Delete them there to go back.
set "PACKS=%~1"
if "%PACKS%"=="" if exist "%~dp0..\classic\common.w3dp" set "PACKS=%~dp0..\classic"
if "%PACKS%"=="" set /p "PACKS=Folder with your converted data (common.w3dp and map0.w3dp): "
if defined PACKS set "PACKS=%PACKS:"=%"
set "OUT=%~dp0..\wowvita-update-nav"
cd /d "%~dp0.."
if not exist "w3dconv.exe" (
  echo w3dconv.exe not found in the converter folder - keep this script in the updates folder inside it.
  pause
  exit /b 1
)
if not exist "%PACKS%\common.w3dp" if exist "%PACKS%\classic\common.w3dp" set "PACKS=%PACKS%\classic"
if not exist "%PACKS%\common.w3dp" (
  echo Not found: "%PACKS%\common.w3dp" - choose the folder of your converted classic data.
  pause
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
echo Making the walking maps (revision 29 data to revision 30) - this takes a while, log: "%OUT%\log_update_nav.txt"
w3dconv.exe --update-nav --packs "%PACKS%" --from-revision 29 -o "%OUT%" > "%OUT%\log_update_nav.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_update_nav.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
if not exist "%OUT%\map*u-nav.w3dp" (
  echo Failed - no map*u-nav.w3dp was made. See "%OUT%\log_update_nav.txt". Your existing packs were not touched.
  pause
  exit /b 1
)
findstr /b "update-nav:" "%OUT%\log_update_nav.txt"
echo.
echo Done. Partial update: copy EVERY map*u-nav.w3dp from "%OUT%" into your existing classic folder, next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Merge them in - do not replace the classic folder.
echo Nothing else changes. Delete the map*u-nav.w3dp files on the Vita to go back.
pause
