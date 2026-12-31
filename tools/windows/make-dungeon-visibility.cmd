@echo off
rem WoWVita: optional visibility lists for dungeons and raids (map<ID>.pvs next to each dungeon's pack): what is hidden behind walls
rem is not drawn. Run it only if you want it; the game is the same without the files, and deleting one turns it off for that dungeon.
rem Drag your "classic" folder (the converter's output, with common.w3dp in it) onto this file.
rem Then copy the new .pvs files next to the packs: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Make them again after every conversion.
setlocal enabledelayedexpansion
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%~dp0classic"
if not exist "%OUT%\common.w3dp" (
  echo No common.w3dp in "%OUT%". Drag the converter's classic folder onto this file.
  pause
  exit /b 1
)
cd /d "%~dp0"
set "FAILED="
for %%M in (33 34 36 43 47 48 70 90 109 129 189 209 229 230 249 269 289 309 329 349 389 409 429 469 509 531 533) do (
  if exist "%OUT%\map%%M.w3dp" (
    echo == map %%M
    w3docc.exe --pvs "%OUT%\map%%M.w3dp" --dungeon
    if errorlevel 1 (
      set "FAILED=!FAILED! %%M"
      if exist "%OUT%\map%%M.pvs" del "%OUT%\map%%M.pvs"
    )
  )
)
echo.
if defined FAILED echo No file was made for these maps:!FAILED!  (the others are fine)
echo Done. Copy the new .pvs files from "%OUT%" next to your packs on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Do not replace the classic folder.
pause
