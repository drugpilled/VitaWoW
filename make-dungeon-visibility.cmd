@echo off
rem WoWVita: optional visibility lists for dungeons and raids (map<ID>.pvs next to each dungeon's pack): what is hidden behind walls
rem is not drawn. Run it only if you want it; the game is the same without the files, and deleting one turns it off for that dungeon.
rem Drag your "classic" folder (the converter's output, with common.w3dp in it) onto this file.
rem Then copy the new .pvs files next to the packs: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Make them again after every conversion.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%~dp0classic"
if not exist "%OUT%\common.w3dp" (
  echo No common.w3dp in "%OUT%". Drag the converter's classic folder onto this file.
  pause
  exit /b 1
)
cd /d "%~dp0"
w3docc.exe --pvs-dungeons "%OUT%"
if errorlevel 1 echo Some dungeons got no file (listed above). The others are fine.
echo.
echo Done. Copy the new .pvs files from "%OUT%" next to your packs on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Do not replace the classic folder.
pause
