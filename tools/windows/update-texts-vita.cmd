@echo off
rem WoWVita: re-makes only the small text files (spells.txt, spelldesc.bin, skills, talents, factions ...) from your WoW
rem data - seconds, no maps. Use it when a new build needs newer text files (build 23: mana costs in spells.txt).
rem   update-texts-vita.cmd ["<WoW Data folder>"]   (or drag your WoW "Data" folder onto this file)
rem Then copy the files it lists next to your packs on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are), replacing the old ones. Packs are not touched.
setlocal
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
set "OUT=%~dp0wowvita-texts"
cd /d "%~dp0"
if not exist "%DATA%\terrain.MPQ" if exist "%DATA%\Data\terrain.MPQ" set "DATA=%DATA%\Data"
if not exist "%DATA%\terrain.MPQ" (
  echo Not found: "%DATA%\terrain.MPQ" - choose the Data folder of a full WoW 1.12.1 client.
  pause
  exit /b 1
)
if not exist "%OUT%" mkdir "%OUT%"
w3dconv.exe --data "%DATA%" --texts-only -o "%OUT%\texts.w3dp" > "%OUT%\log_texts.txt" 2>&1
if errorlevel 1 (
  echo Failed - see "%OUT%\log_texts.txt".
  pause
  exit /b 1
)
echo.
echo Done. Partial update: merge/copy these files from "%OUT%" into your existing classic folder, next to your packs on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are), replacing the old ones. Do not replace the classic folder:
dir /b "%OUT%\*.txt" "%OUT%\*.bin" | findstr /v /b "log_"
pause
