@echo off
rem WoWVita: small update for the Silverpine grass fix (bright Elwynn/Westfall plants kept out of Silverpine) and
rem makes ONLY what a pack converted earlier does not have - the grass and flower clumps of the ground and the animated
rem sky models (clouds that drift, birds that fly) - as small extra files that lie over the pack you already have. No maps, no
rem textures of the ground, no interface: a few minutes and a few MB, instead of the whole conversion.
rem   update-grass-sky-vita.cmd ["<WoW Data folder>"] [language]   (or drag your WoW "Data" folder onto this file)
rem Then copy everything it lists (map*x.w3dp, commonx.w3dp, sky.txt) next to your map*.w3dp files (the folder the game reads)
rem and replace sky.txt there. Nothing already there is replaced except sky.txt; delete the x files to go back.
setlocal
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "LANG=%~2"
if defined LANG set "LANG=%LANG:"=%"
if defined LANG set "LANG=%LANG: =%"
if defined LANG set "LANG=%LANG:-=%"
if not defined LANG echo.
if not defined LANG echo WARNING: the grass and sky are re-made in the language you pick here, so it must match
if not defined LANG echo the language your game was converted in.
if not defined LANG set /p "LANG=Language of your conversion - en, de, fr, es, ru or pt (or enUS, deDE, frFR, esES, ruRU, ptBR) [enUS]: "
if defined LANG set "LANG=%LANG:"=%"
if defined LANG set "LANG=%LANG: =%"
if defined LANG set "LANG=%LANG:-=%"
if not defined LANG set "LANG=en"
set "LOCALE="
if /i "%LANG%"=="en" set "LOCALE=enUS"
if /i "%LANG%"=="enus" set "LOCALE=enUS"
if /i "%LANG%"=="english" set "LOCALE=enUS"
if /i "%LANG%"=="de" set "LOCALE=deDE"
if /i "%LANG%"=="dede" set "LOCALE=deDE"
if /i "%LANG%"=="deutsch" set "LOCALE=deDE"
if /i "%LANG%"=="german" set "LOCALE=deDE"
if /i "%LANG%"=="fr" set "LOCALE=frFR"
if /i "%LANG%"=="frfr" set "LOCALE=frFR"
if /i "%LANG%"=="francais" set "LOCALE=frFR"
if /i "%LANG%"=="french" set "LOCALE=frFR"
if /i "%LANG%"=="es" set "LOCALE=esES"
if /i "%LANG%"=="eses" set "LOCALE=esES"
if /i "%LANG%"=="espanol" set "LOCALE=esES"
if /i "%LANG%"=="spanish" set "LOCALE=esES"
if /i "%LANG%"=="ru" set "LOCALE=ruRU"
if /i "%LANG%"=="ruru" set "LOCALE=ruRU"
if /i "%LANG%"=="russian" set "LOCALE=ruRU"
if /i "%LANG%"=="pt" set "LOCALE=ptBR"
if /i "%LANG%"=="ptbr" set "LOCALE=ptBR"
if /i "%LANG%"=="portugues" set "LOCALE=ptBR"
if /i "%LANG%"=="portuguese" set "LOCALE=ptBR"
if not defined LOCALE (
  echo Unknown language "%LANG%": use en, de, fr, es, ru or pt ^(or enUS, deDE, frFR, esES, ruRU, ptBR^).
  pause
  exit /b 1
)
echo Language: %LOCALE% (must match your conversion)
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
w3dconv.exe --data "%DATA%" --locale %LOCALE% --vita --extras -o "%OUT%" > "%OUT%\log_extras.txt" 2>&1
if not "%ERRORLEVEL%"=="0" (
  echo Failed - see "%OUT%\log_extras.txt".
  pause
  exit /b 1
)
echo.
echo Done. Partial update: merge/copy these files from "%OUT%" into your existing classic folder, next to your map*.w3dp files: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Replace sky.txt there; do not replace the classic folder.
dir /b "%OUT%\*.w3dp" "%OUT%\sky.txt"
pause
