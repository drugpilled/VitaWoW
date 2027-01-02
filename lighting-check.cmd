@echo off
setlocal
rem WoWVita: Undercity lighting check. Converts 12 map tiles around Undercity into a throwaway file (a minute or two),
rem leaves your real game data alone, and writes the lines worth sending to lighting-check.txt.
rem   lighting-check.cmd ["<WoW Data folder>"]
rem You can also drag your WoW "Data" folder onto this file. Without it you are asked for the path.
set "DATA=%~1"
if "%DATA%"=="" if exist "%~dp0Data\terrain.MPQ" set "DATA=%~dp0Data"
if "%DATA%"=="" set /p "DATA=Path to your WoW 1.12.1 Data folder (e.g. C:\Games\WoW\Data): "
if defined DATA set "DATA=%DATA:"=%"
if not defined DATA set "DATA=none"
cd /d "%~dp0"
if not exist "%DATA%\terrain.MPQ" if exist "%DATA%\Data\terrain.MPQ" set "DATA=%DATA%\Data"
if not exist "%DATA%\terrain.MPQ" (
  echo Not found: "%DATA%\terrain.MPQ" - choose the Data folder of a full WoW 1.12.1 client.
  pause
  exit /b 1
)
if not exist "%~dp0w3dconv.exe" (
  echo w3dconv.exe is not next to this file. Use the files of the latest "w3dconv-win64" build.
  pause
  exit /b 1
)
set "WORK=%~dp0lighting-check"
if exist "%WORK%" rmdir /s /q "%WORK%"
mkdir "%WORK%"
echo Game data: %DATA%
echo Converting the tiles around Undercity into "%WORK%" (about a minute)...
w3dconv.exe --data "%DATA%" --map Azeroth --tiles 30 27 32 30 --vita -o "%WORK%\check.w3dp" > "%WORK%\log.txt" 2>&1
set "RC=%ERRORLEVEL%"
> "%~dp0lighting-check.txt" echo converter exit code %RC%
findstr /i /c:"doodad lighting" /c:"group readers" /c:"local lights" /c:"error" /c:"failed" "%WORK%\log.txt" >> "%~dp0lighting-check.txt"
findstr /i /c:"doodad lighting" "%WORK%\log.txt" >nul
if errorlevel 1 (
  echo.
  echo No "doodad lighting" lines: this w3dconv.exe is too old. Download the newest w3dconv-win64 build and try again.
) else (
  echo.
  echo Done.
)
echo Send me the file: %~dp0lighting-check.txt
echo If it is empty or odd, send %WORK%\log.txt too.
pause
exit /b 0
