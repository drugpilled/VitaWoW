@echo off
rem Update to data revision 29: update-texts-r29-vita.cmd (keep in the updates folder of the converter download; only the five newest update scripts are kept)
rem WoWVita: re-makes only the small text files (spells.txt, spelldesc.bin, skills, talents, factions ...) from your WoW
rem data - seconds, no maps. Use it when a new build needs newer text files (build 23: mana costs in spells.txt).
rem   updates/update-texts-r29-vita.cmd ["<WoW Data folder>"] [language]   (or drag your WoW "Data" folder onto this file)
rem Language: en, de, fr, es, ru or pt (or enUS, deDE, frFR, esES, ruRU, ptBR). It MUST be the language the game was
rem converted in - a different one replaces your texts with that language. Without it you are asked.
rem Then copy the files it lists next to your packs on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are), replacing the old ones. Packs are not touched.
setlocal
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0..\Data\terrain.MPQ" set "DATA=%~dp0..\Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "LANG=%~2"
if defined LANG set "LANG=%LANG:"=%"
if defined LANG set "LANG=%LANG: =%"
if defined LANG set "LANG=%LANG:-=%"
if not defined LANG echo.
if not defined LANG echo WARNING: the texts are re-made in the language you pick here, so it must match
if not defined LANG echo the language your game was converted in - otherwise your texts change language.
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
set "OUT=%~dp0..\wowvita-texts"
cd /d "%~dp0.."
if not exist "%DATA%\terrain.MPQ" if exist "%DATA%\Data\terrain.MPQ" set "DATA=%DATA%\Data"
if not exist "%DATA%\terrain.MPQ" (
  echo Not found: "%DATA%\terrain.MPQ" - choose the Data folder of a full WoW 1.12.1 client.
  pause
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
w3dconv.exe --data "%DATA%" --locale %LOCALE% --texts-only -o "%OUT%\texts.w3dp" > "%OUT%\log_texts.txt" 2>&1
if not "%ERRORLEVEL%"=="0" goto fail
w3dconv.exe --locale %LOCALE% --offline-texts "%~dp0..\offline_texts_%LOCALE%.ltxtz" -o "%OUT%\offline_texts.ltxtz" >> "%OUT%\log_texts.txt" 2>&1
if not "%ERRORLEVEL%"=="0" goto fail
goto done
:fail
echo Failed - see "%OUT%\log_texts.txt".
pause
exit /b 1
:done
echo.
echo Done. Partial update: merge/copy these files from "%OUT%" into your existing classic folder, next to your packs on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are), replacing the old ones. Do not replace the classic folder:
dir /b "%OUT%\*.txt" "%OUT%\*.bin" "%OUT%\*.ltxtz" 2>nul | findstr /v /b "log_"
pause
