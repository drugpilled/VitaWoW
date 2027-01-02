@echo off
rem WoWVita: a trial of the visibility tool on the graphics card. Makes the lists of Undercity twice - processor only, then with the card -
rem in a folder of its own (your packs are only read) and writes both times and checks to gpu-trial\result.txt.
rem Drag your "classic" folder (the converter's output, with map0.w3dp in it) onto this file.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%~dp0classic"
if not exist "%OUT%\map0.w3dp" (
  echo No map0.w3dp in "%OUT%". Drag the converter's classic folder onto this file.
  pause
  exit /b 1
)
cd /d "%~dp0"
if not exist gpu-trial mkdir gpu-trial
set "R=gpu-trial\result.txt"
echo == processor only (this is the slow one)
echo == processor only> "%R%"
powershell -NoProfile -Command "$t=Measure-Command { .\w3docc.exe --pvs '%OUT%\map0.w3dp' --around 1630 240 120 --no-gpu -o gpu-trial\cpu.pvs | Out-File -Encoding ascii gpu-trial\cpu.log }; 'seconds: ' + [int]$t.TotalSeconds | Out-File -Append -Encoding ascii gpu-trial\result.txt"
findstr /c:"built in" /c:"would draw" /c:"MISSING" /c:"with something" gpu-trial\cpu.log >> "%R%"
echo == with the graphics card
echo == with the graphics card>> "%R%"
powershell -NoProfile -Command "$t=Measure-Command { .\w3docc.exe --pvs '%OUT%\map0.w3dp' --around 1630 240 120 --gpu -o gpu-trial\gpu.pvs | Out-File -Encoding ascii gpu-trial\gpu.log }; 'seconds: ' + [int]$t.TotalSeconds | Out-File -Append -Encoding ascii gpu-trial\result.txt"
findstr /c:"graphics" /c:"built in" /c:"would draw" /c:"MISSING" /c:"with something" gpu-trial\gpu.log >> "%R%"
type "%R%"
echo.
echo Done. Send gpu-trial\result.txt.
pause
