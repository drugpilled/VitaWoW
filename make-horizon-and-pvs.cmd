@echo off
rem WoWVita: the horizon and the city visibility lists - two speed-ups the game reads next to the packs.
rem  map0.hlod / map1.hlod  far buildings and big trees as one light mesh each (a few minutes)
rem  map0.pvs  / map1.pvs   what can be seen from where in the capitals: hidden buildings are not drawn (longer: up to an hour)
rem Drag your "wowvita" folder (the converter's output, with map0.w3dp in it) onto this file.
rem Then copy the new .hlod and .pvs files to ux0:data/wowvita/ next to the packs. Make them again after every conversion.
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
echo == capitals (Stormwind, Ironforge, Undercity / Orgrimmar, Thunder Bluff, Darnassus)
w3docc.exe --pvs "%OUT%\map0.w3dp" --around -8700 700 550 --around -4840 -1000 300 --around 1630 240 250
if exist "%OUT%\map1.w3dp" w3docc.exe --pvs "%OUT%\map1.w3dp" --around 1600 -4400 400 --around -1250 100 300 --around 9900 2300 400
echo.
echo Done. Copy these from "%OUT%" to ux0:data/wowvita/ on the Vita:
dir /b "%OUT%\*.hlod" "%OUT%\*.pvs" 2>nul
pause
