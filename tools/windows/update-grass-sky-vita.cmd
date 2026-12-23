@echo off
rem WoWVita: makes ONLY what a pack converted earlier does not have - the grass and flower clumps of the ground and the animated
rem sky models (clouds that drift, birds that fly) - as small extra files that lie over the pack you already have. No maps, no
rem textures of the ground, no interface: a few minutes and a few MB, instead of the whole conversion.
rem   update-grass-sky-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Then copy everything it lists (map*x.w3dp, commonx.w3dp, sky.txt) next to your map*.w3dp files (the folder the game reads)
rem and replace sky.txt there. Nothing already there is replaced except sky.txt; delete the x files to go back.
setlocal
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0wowvita-extras"
cd /d "%~dp0"
if not exist "%DATA%\terrain.MPQ" if exist "%DATA%\Data\terrain.MPQ" set "DATA=%DATA%\Data"
if not exist "%DATA%\terrain.MPQ" (
  echo Not found: "%DATA%\terrain.MPQ" - choose the Data folder of a full WoW 1.12.1 client.
  pause
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
echo Making the grass and the sky models - log: "%OUT%\log_extras.txt"
w3dconv.exe --data "%DATA%" --vita --extras -o "%OUT%" > "%OUT%\log_extras.txt" 2>&1
if errorlevel 1 (
  echo Failed - see "%OUT%\log_extras.txt".
  pause
  exit /b 1
)
echo.
echo Done. Partial update: merge/copy these files from "%OUT%" into your existing classic folder, next to your map*.w3dp files: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Replace sky.txt there; do not replace the classic folder.
dir /b "%OUT%\*.w3dp" "%OUT%\sky.txt"
pause
