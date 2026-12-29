# Debugging VitaWoW on a real Vita with VitaDbg

[VitaDbg](https://github.com/nas-t/VitaDbg) is a source-level debugger and profiler for PS
Vita homebrew: the game runs on a real Vita and you debug it over Wi-Fi from VS Code or GDB.
Breakpoints from before `main`, stepping by line or instruction, call stacks, variables,
registers, memory, disassembly, crash explanation, and a profiler (time per function and
thread, frame times). This is the tool for the device-only unknowns the host tests cannot
settle.

> [!WARNING]
> VitaDbg loads a kernel plugin. A fault in it can hang the Vita, and switching a hanging
> Vita off with the power button can damage its app database. Back up what matters first,
> above all `ur0:shell/db/app.db`. Use it at your own risk.

## Requirements

| | |
| --- | --- |
| PS Vita | Firmware **3.60** with HENkaku/taiHEN (tested). There is a 3.65 build, but it is **untested** |
| On the Vita | [VitaShell](https://github.com/TheOfficialFloW/VitaShell) and [vitacompanion](https://github.com/devnoname120/vitacompanion) (developed with 1.13) |
| PC | Windows, Python 3.10 or newer, `arm-vita-eabi-gdb` from [VitaSDK](https://vitasdk.org), VS Code 1.90 or newer (not needed with GDB alone) |

The PC tools are plain Python and TypeScript, but only Windows is tested.

## Install

Take the files from the [VitaDbg release page](https://github.com/nas-t/VitaDbg/releases).
All parts (plugin, agent, VS Code extension) must be from the same release.

**On the Vita**

1. Install vitacompanion as its README describes: both of its files, each with a line in
   the `config.txt` that your taiHEN uses. Reboot.
2. In the HENkaku settings, allow unsafe homebrew.
3. Install `vitadbg-agent.vpk` with VitaShell.
4. Create the folder `ux0:data/vitadbg` and copy the plugin for your real firmware into it
   as **`vitadbg.skprx`**: `vitadbg-3.60.skprx` or `vitadbg-3.65.skprx`. A plugin for the
   wrong firmware does not load.

Do not add VitaDbg to `config.txt`. It is loaded when you start debugging and is gone after
a reboot. There is no need to open the VitaDbg app yourself either: opened by hand, it
loads without the kernel plugin, and you have to reboot before you can debug.

**On the PC**

```powershell
code --install-extension vitadbg.vsix
```

## Build VitaWoW for debugging

The debugger reads symbols from the ELF file from before `vita-elf-create`, so the build
needs `-g` and that ELF kept. CI already builds this way (`-DCMAKE_C_FLAGS=-g
-DCMAKE_CXX_FLAGS=-g` in `.github/workflows/vita.yml`, `-g` changes no code) and publishes
the symbol ELF xz-compressed on the `builds` branch (`wowvita-b<N>.elf.xz`) next to the
VPKs — that pair can be debugged as-is, or used to read a crash dump back to functions and
lines.

Locally, the same build as in [DEVELOPMENT.md](DEVELOPMENT.md), with `-g` added:

```
cmake -S . -B build-vita -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake \
  -DCMAKE_C_FLAGS=-g -DCMAKE_CXX_FLAGS=-g
cmake --build build-vita -j
# -> build-vita/wowvita      (ELF with symbols, what the debugger reads)
# -> build-vita/VitaWoW.vpk  (title WOWV00001; Lite is WOWV00002 / VitaWoWLite.vpk)
```

## Debug

`.vscode/launch.json` in this repo is already set up with two configurations:

- **VitaWoW on PS Vita (VitaDbg)** — installs `build-vita/VitaWoW.vpk`, starts the game,
  and stops at your breakpoint.
- **Attach to VitaWoW on PS Vita (VitaDbg)** — debugs the game already running.

Before the first run, edit two values in that file:

- `"host"` — **change this to your Vita's IP address** (`192.168.1.20` is only a
  placeholder).
- `"gdb"` — the path to your `arm-vita-eabi-gdb` (`C:/vitasdk/bin/arm-vita-eabi-gdb.exe`
  is the usual Windows install).

Then: unlock the Vita, set a breakpoint, press **F5**. The first session after a reboot
loads VitaDbg on the Vita, which takes a few seconds longer. The first connection asks for
the pairing code shown on the Vita.

For Lite, change `"titleId"` to `WOWV00002` and `"vpk"` to
`${workspaceFolder}/build-vita/VitaWoWLite.vpk`.

Guides upstream: [tour with pictures](https://github.com/nas-t/VitaDbg/blob/main/docs/guide.md),
[all VS Code settings](https://github.com/nas-t/VitaDbg/blob/main/docs/vscode.md),
[GDB without VS Code](https://github.com/nas-t/VitaDbg/blob/main/docs/gdb.md).

## Profiler and crashes

- **Profiler:** press **Start Profile** in the debug toolbar while the game runs, or use
  `tools/vdb_profile.py` from the VitaDbg release. See the
  [profiler guide](https://github.com/nas-t/VitaDbg/blob/main/docs/profiler.md).
- **Crashes:** a crash stops in the debugger where it happened. For a crash file from
  earlier, run **VitaDbg: Open Crash** in VS Code, or `tools/vdb_crash.py`. See the
  [crash guide](https://github.com/nas-t/VitaDbg/blob/main/docs/crash.md). Use the symbol
  ELF from the same build as the VPK that crashed (the `builds` branch keeps the pair).

Scripts and AI agents can do all of this from the command line: see the upstream
[guide for agents](https://github.com/nas-t/VitaDbg/blob/main/docs/agents.md).

## Security

The agent accepts only a PC that knows the pairing code, and every message is
authenticated. Messages are **not encrypted**. vitacompanion has **no password** at all:
everyone in your network can read and write files on the Vita through it, including the
pairing code. Use both only on a network you trust, and never forward their ports to the
internet.

## Limits

- One app and one PC at a time. System apps cannot be debugged.
- No watchpoints, and no breakpoints or steps inside system libraries.
- The kernel stops an app for at most 10 seconds unless the PC keeps asking for more. If
  the PC disappears, the app continues by itself.
- Do not close the app or press the PS button while it is halted.
- Only Windows is tested on the PC side; firmware 3.65 is untested on the Vita side.

## Update and remove

Update: replace `ux0:data/vitadbg/vitadbg.skprx`, install the new `vitadbg-agent.vpk` and
the new VS Code extension, and reboot. All parts must be from the same release.

Remove: delete the VitaDbg bubble and the folder `ux0:data/vitadbg`. If you no longer need
vitacompanion, remove its two lines from `config.txt`, and reboot.
