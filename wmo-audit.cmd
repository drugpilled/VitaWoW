@echo off
setlocal
rem WoWVita: scans EVERY building (WMO) in your game files with the lighting readers: no conversion, no output pack.
rem Takes a minute or two. Writes wmo-audit.txt (problems + totals: send this one) and wmo-audit-doodads.txt (per building).
rem   wmo-audit.cmd ["<WoW Data folder>"]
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
echo Game data: %DATA%
echo Scanning every building (a minute or two)...
w3dconv.exe --audit-wmo --data "%DATA%" > "%~dp0wmo-audit-full.txt" 2>&1
set "RC=%ERRORLEVEL%"
> "%~dp0wmo-audit.txt" echo converter exit code %RC%
findstr /b /c:"WMO audit:" /c:"  AUDIT" /c:"  LIGHTDATA" "%~dp0wmo-audit-full.txt" >> "%~dp0wmo-audit.txt"
findstr /b /c:"  DOODADS" "%~dp0wmo-audit-full.txt" > "%~dp0wmo-audit-doodads.txt"
findstr /b /c:"WMO audit:" "%~dp0wmo-audit-full.txt" >nul
if errorlevel 1 (
  echo.
  echo No "WMO audit" lines: this w3dconv.exe is too old. Download the newest w3dconv-win64 build and try again.
)
echo.
type "%~dp0wmo-audit.txt" | findstr /b /c:"WMO audit:"
echo.
echo Send me the file: %~dp0wmo-audit.txt
pause
exit /b 0
