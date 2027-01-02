@echo off
setlocal
rem WoWVita: converts your own WoW 1.12.1 game files for the PS Vita (Vita packs): sharper DXT textures and
rem finer models. Needs WoWVita build 1 or newer.
rem   convert-test-vita.cmd ["<WoW Data folder>"] ["<output folder>"] [language]
rem You can also drag your WoW "Data" folder onto this file. Without it you are asked for the path.
rem Language: en, de, fr, es, ru or pt (or enUS, deDE, frFR, esES, ruRU, ptBR) - the language of the converted
rem game texts. Without it you are asked; Enter means English (enUS).
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
if not defined DATA set "DATA=none"
set "OUT=%~2"
if "%OUT%"=="" set "OUT=%~dp0classic"
set "LANG=%~3"
if "%LANG%"=="" set /p "LANG=Game language of the converted texts - en (English), de (Deutsch), fr (Francais), es (Espanol), ru (Russian) or pt (Portugues BR) [en]: "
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
cd /d "%~dp0"
if not exist "%DATA%\terrain.MPQ" if exist "%DATA%\Data\terrain.MPQ" set "DATA=%DATA%\Data"
if not exist "%DATA%\terrain.MPQ" (
  echo Not found: "%DATA%\terrain.MPQ" - choose the Data folder of a full WoW 1.12.1 client.
  pause
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
echo Game data: %DATA%
echo Output:    %OUT%
echo Language:  %LOCALE%
echo.
echo [1/3] Interface, icons, zone maps and texts (a few minutes)...
w3dconv.exe --data "%DATA%" --locale %LOCALE% --ui -o "%OUT%\ui.w3dp" > "%OUT%\log_ui.txt" 2>&1 || goto fail
echo [2/3] Sound and music (a few minutes)...
w3dconv.exe --data "%DATA%" --locale %LOCALE% --sound -o "%OUT%\sound" > "%OUT%\log_sound.txt" 2>&1 || goto fail
echo [3/3] Elwynn Forest and Northshire with creatures and models (tens of minutes)...
w3dconv.exe --data "%DATA%" --locale %LOCALE% --map Azeroth --tiles 30 46 34 50 --creatures --players --transports --vita -o "%OUT%\test.w3dp" > "%OUT%\log_map.txt" 2>&1 || goto fail
w3dconv.exe --locale %LOCALE% --offline-texts "%~dp0offline_texts_%LOCALE%.ltxtz" -o "%OUT%\offline_texts.ltxtz" >> "%OUT%\log_map.txt" 2>&1 || goto fail
echo.
rem Basename-aware: this converter makes CLASSIC data, so only a folder named classic
rem is copied as-is. A folder named wrath must never be installed as the wrath folder.
if "%OUT:~-1%"=="\" set "OUT=%OUT:~0,-1%"
for %%I in ("%OUT%") do set "OUTNAME=%%~nxI"
if /i "%OUTNAME%"=="classic" goto copyfolder
if /i "%OUTNAME%"=="wrath" (
  echo Done. WARNING: this is classic 1.12.1 data in a folder named "wrath".
  echo Do NOT copy it into ux0:data/wowvita/ as the wrath folder. Rename the
  echo folder to "classic" first, then copy it into ux0:data/wowvita/.
  goto copied
)
echo Done. Copy the contents of "%OUT%" (except log_*.txt and preview inside it) into ux0:data/wowvita/classic/ on the Vita.
goto copied
:copyfolder
echo Done. Copy the "%OUT%" folder itself (except log_*.txt and preview inside it) into ux0:data/wowvita/ on the Vita - one folder per game version.
:copied
pause
exit /b 0
:fail
echo.
echo The conversion failed. See the log_*.txt files in "%OUT%".
pause
exit /b 1
