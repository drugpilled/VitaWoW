@echo off
setlocal
rem WoWVita: converts the WHOLE game (interface, sound, every map and dungeon) for the PS Vita (Vita packs):
rem sharper DXT textures and finer models. Needs WoWVita build 1 or newer.
rem takes a while and several GB.
rem   convert-all-vita.cmd ["<WoW Data folder>"] ["<output folder>"]
rem You can also drag your WoW "Data" folder onto this file. Without it you are asked for the path.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
if not defined DATA set "DATA=none"
set "OUT=%~2"
if "%OUT%"=="" set "OUT=%~dp0classic"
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
echo.
echo Converting the whole game (this takes a while) - log: "%OUT%\log_all.txt"
w3dconv.exe --data "%DATA%" --all --vita -o "%OUT%" > "%OUT%\log_all.txt" 2>&1 || goto fail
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
echo The conversion failed. See "%OUT%\log_all.txt".
pause
exit /b 1
