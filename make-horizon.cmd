@echo off
rem WoWVita: only the horizon - far buildings and big trees as one light mesh each (map0.hlod / map1.hlod, a few minutes).
rem No city visibility lists (that is make-horizon-and-pvs.cmd, up to an hour more).
rem Drag your "classic" folder (the converter's output, with map0.w3dp in it) onto this file.
rem Then copy the new .hlod files next to the packs: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Make them again after every conversion.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%~dp0classic"
if not exist "%OUT%\map0.w3dp" (
  echo No map0.w3dp in "%OUT%". Drag the converter's classic folder onto this file.
  pause
  exit /b 1
)
cd /d "%~dp0"
echo == horizon
w3docc.exe --hlod "%OUT%\map0.w3dp"
if errorlevel 1 (
  echo FAILED. Do not copy any .hlod/.pvs files from this run; they may be stale or incomplete.
  pause
  exit /b 1
)
if exist "%OUT%\map1.w3dp" w3docc.exe --hlod "%OUT%\map1.w3dp"
if errorlevel 1 (
  echo FAILED. Do not copy any .hlod/.pvs files from this run; they may be stale or incomplete.
  pause
  exit /b 1
)
echo.
echo Done. Partial update: merge/copy the new .hlod files from "%OUT%" into your existing classic folder, next to your packs on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Do not replace the classic folder:
dir /b "%OUT%\*.hlod" 2>nul
pause
