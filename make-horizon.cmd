@echo off
rem WoWVita: only the horizon - far buildings and big trees as one light mesh each (map0.hlod / map1.hlod, a few minutes).
rem No city visibility lists (that is make-horizon-and-pvs.cmd, up to an hour more).
rem Drag your "wowvita" folder (the converter's output, with map0.w3dp in it) onto this file.
rem Then copy the new .hlod files to ux0:data/wowvita/ next to the packs. Make them again after every conversion.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%~dp0wowvita"
if not exist "%OUT%\map0.w3dp" (
  echo No map0.w3dp in "%OUT%". Drag the converter's wowvita folder onto this file.
  pause
  exit /b 1
)
cd /d "%~dp0"
echo == horizon
w3docc.exe --hlod "%OUT%\map0.w3dp"
if exist "%OUT%\map1.w3dp" w3docc.exe --hlod "%OUT%\map1.w3dp"
echo.
echo Done. Copy these from "%OUT%" to ux0:data/wowvita/ on the Vita:
dir /b "%OUT%\*.hlod" 2>nul
pause
