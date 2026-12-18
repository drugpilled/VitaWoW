# Builds the WoWVita converter for Windows on your own PC, from the source code on GitHub.
#
# Use this when your browser or antivirus will not let you download the ready-made converter
# (docs/WINDOWS_DOWNLOAD.md). A program you compile yourself is not "downloaded from the internet", so Windows
# does not block it. You get the same programs as the download: w3dvita.exe, w3dconv.exe, the .cmd scripts...
#
# Start it from a PowerShell window (Start menu > type "PowerShell" > Windows PowerShell):
#   irm https://raw.githubusercontent.com/drugpilled/VitaWoW/main/tools/build-converter-windows.ps1 | iex
# or, with this file saved on your PC:
#   powershell -ExecutionPolicy Bypass -File build-converter-windows.ps1
#
# What it does (about 10 to 30 minutes, about 2 GB of disk; nothing needs admin rights except installing MSYS2):
#   1. installs MSYS2 (a free, open source compiler package: https://www.msys2.org) with winget, if it is missing,
#      then the GCC compiler, CMake, Ninja and Git inside it;
#   2. downloads the VitaWoW source code (main branch) into %USERPROFILE%\WoWVita-build\src;
#   3. compiles the converter and puts the finished folder at %USERPROFILE%\WoWVita-build\WoWVita-converter.
# Run it again later to update: it fetches the newest code and rebuilds.

# 'Continue': Windows PowerShell 5.1 can turn a native tool's progress messages on stderr into errors under 'Stop';
# every step checks its own result instead.
$ErrorActionPreference = 'Continue'
$ProgressPreference = 'SilentlyContinue'   # Invoke-WebRequest is many times faster without its progress bar

$Repo   = 'drugpilled/VitaWoW'
$Branch = 'main'
$Root   = if ($env:WOWVITA_BUILD_DIR) { $env:WOWVITA_BUILD_DIR } else { Join-Path $env:USERPROFILE 'WoWVita-build' }
$Msys   = if ($env:MSYS2_ROOT) { $env:MSYS2_ROOT } else { 'C:\msys64' }

function Step($text) { Write-Host ''; Write-Host "== $text" -ForegroundColor Cyan }
function Fail($text) { Write-Host ''; Write-Host "ERROR: $text" -ForegroundColor Red; throw $text }

Step "Build folder: $Root"
New-Item -ItemType Directory -Force -Path $Root -ErrorAction Stop | Out-Null

# 1. Compiler (MSYS2 UCRT64: GCC, CMake, Ninja) and Git
$bash = Join-Path $Msys 'usr\bin\bash.exe'
if (-not (Test-Path $bash)) {
    Step 'Installing MSYS2 (compiler package) with winget'
    if (-not (Get-Command winget -ErrorAction SilentlyContinue)) {
        Fail 'winget is not available. Install MSYS2 yourself from https://www.msys2.org (default folder C:\msys64), then run this again.'
    }
    winget install --id MSYS2.MSYS2 -e --accept-source-agreements --accept-package-agreements
    if (-not (Test-Path $bash)) {
        Fail "MSYS2 was not found at $Msys after installing. If you installed it elsewhere, set MSYS2_ROOT to that folder and run this again."
    }
}
Step 'Installing GCC, CMake, Ninja and Git inside MSYS2 (first time: a few minutes)'
& $bash -lc 'pacman -Sy --noconfirm --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja git'
if ($LASTEXITCODE -ne 0) { Fail 'pacman could not install the compiler. Check your internet connection and run this again.' }

# The compiler first, then MSYS2's own tools (git) - only for this window, nothing is changed on your PC.
$env:PATH = (Join-Path $Msys 'ucrt64\bin') + ';' + (Join-Path $Msys 'usr\bin') + ';' + $env:PATH
$env:MSYSTEM = 'UCRT64'

# 2. Source code
$src = Join-Path $Root 'src'
if (Test-Path (Join-Path $src '.git')) {
    Step 'Updating the source code'
    git -C $src fetch --depth 1 origin $Branch
    if ($LASTEXITCODE -ne 0) { Fail 'git fetch failed.' }
    git -C $src reset --hard FETCH_HEAD
} else {
    Step "Downloading the source code of $Repo ($Branch)"
    if (Test-Path $src) { Remove-Item -Recurse -Force $src -ErrorAction Stop }
    git clone --depth 1 -b $Branch "https://github.com/$Repo.git" $src
}
if ($LASTEXITCODE -ne 0) { Fail 'Could not download the source code.' }
$commit = (git -C $src rev-parse --short HEAD).Trim()

# 3. Build (the same settings as the official build: Release, static, no DLLs)
$build = Join-Path $Root 'build'
Step "Compiling commit $commit (10 to 30 minutes the first time)"
cmake -S (Join-Path $src 'converter') -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release -DW3D_TESTS=OFF
if ($LASTEXITCODE -ne 0) { Fail 'CMake could not configure the build (see the messages above).' }
cmake --build $build
if ($LASTEXITCODE -ne 0) { Fail 'The build failed (see the messages above).' }

$out = Join-Path $Root 'WoWVita-converter'
New-Item -ItemType Directory -Force -Path $out -ErrorAction Stop | Out-Null
foreach ($exe in 'w3dvita', 'w3dgui', 'w3dconv', 'w3dpreview', 'w3docc') {
    $f = Join-Path $build "$exe.exe"
    if (-not (Test-Path $f)) { Fail "$exe.exe was not built." }
    Copy-Item -Force $f $out -ErrorAction Stop
}
Copy-Item -Force (Join-Path $src 'tools\windows\*') $out -ErrorAction Stop
Copy-Item -Force (Join-Path $src 'converter\ui_skin.txt') $out -ErrorAction Stop

Step 'Done'
Write-Host "The converter is in: $out"
Write-Host 'Start w3dvita.exe there and drop your WoW 1.12.1 Data folder on its window (README.txt has the details).'
if ($Host.Name -eq 'ConsoleHost') { Start-Process explorer.exe $out }
