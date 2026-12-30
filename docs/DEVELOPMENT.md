# WoWVita - development

How the port works and how to build it. Day-to-day state and plans: [`../STATUS.md`](../STATUS.md).

## Layout

| Folder | What |
|---|---|
| `game/` | the client (from WoW3DS `proto3ds/`): `source/` and its PC tests `tests/` |
| `net/` | the 1.12.1 network client (login, realm, world session, all game packets) |
| `common/` | the pack format shared by the client and the converter |
| `platform/` | the Vita platform: libctru + citro3d replacement on OpenGL ES 2 / vitaGL (`src/c3d_gl.cpp`), PICA shaders to Cg / GLSL (`tools/pica2glsl.py`), software audio mixer, text console, paths, screen layout; `platform_vita.cpp` (Vita) and `platform_pc.cpp` (headless Linux test) |
| `converter/` | `w3dconv`: your WoW 1.12 data -> `.w3dp` packs |
| `netcheck/` | a network-only test app for the Vita (logs in, writes a log) |
| `sce_sys/` | icon and LiveArea of the VPK (`tools/gen_sce_sys.py`) |
| `data/synth.w3dp` | a small synthetic test region inside the VPK (`w3dconv --synthetic`) |
| `docs/upstream/` | the WoW3DS README (converter usage, features), devlog and perf log |

## Release rules

Mandatory for every change, by anyone; CI checks them. See [CLAUDE.md](../CLAUDE.md): an in-game changelog entry
(`game/source/changelog.hpp`) with every player-facing change, and a bump of the affected version's revision pair (`W3D_CLASSIC_*` / `W3D_WRATH_*` in `common/w3d_format.h`)
(the client's "Your converted game data is outdated. Please reconvert" notice, announced in the changelog) with every
change to the converter's output. Commit-message lines `Changelog: none (<why>)` and `Reconvert: not needed (<why>)`
(or the pull-request labels `no-player-impact` and `no-reconvert`) mark the exceptions, and every pull request says
`Reconvert needed: yes` or `no`. Details: [CONTRIBUTING.md](../CONTRIBUTING.md).

## Building

### Vita

Needs [VitaSDK](https://vitasdk.org) (`VITASDK` set, `$VITASDK/bin` on `PATH`) and the packages
`vitaGL vitaShaRK mathneon SceShaccCgExt taihen` (`vdpm vitaGL` ...).

```
cmake -S . -B build-vita -DCMAKE_TOOLCHAIN_FILE=$VITASDK/share/vita.toolchain.cmake
cmake --build build-vita -j         # -> build-vita/VitaWoW.vpk
```

### PC test (Linux, no window)

Needs Mesa (`libEGL`, `libGLESv2`) and the EGL / GLES2 headers (`libegl-dev libgles-dev`).

```
cmake -S . -B build-pc -DW3D_PC=1 -DKHR_INCLUDE=/usr/include && cmake --build build-pc -j
mkdir -p run/sdmc
# tap "Offline", fly forward; frames are written to run/frame_<n>.ppm
EGL_PLATFORM=surfaceless W3D_SDMC=run/sdmc W3D_FRAMES=500 W3D_SHOTS=250,500 W3D_SHOT_DIR=run \
  W3D_TOUCH="30:57,183;34:-" W3D_INPUT="260:CUP;400:-" ./build-pc/wowvita_pc
```

Script variables: `W3D_FRAMES`, `W3D_SHOTS`, `W3D_INPUT` (`frame:A+B;frame:-`), `W3D_TOUCH` (`frame:x,y`),
`W3D_LAYOUT` (0 side by side, 1 big world, 2 one screen, 3 WoW style), `W3D_DTOUCH` (`frame:x,y` on the 960x544 display, through the layout like a finger), `W3D_ECHO=1` (console text to stdout). See `platform/src/platform_pc.cpp`.

**The drawing thread.** The game's citro3d calls only write records into a queue (`platform/src/command_ring.hpp`); one thread
turns them into GL calls (`c3d_gl.cpp`; core 1 on the Vita). GL calls belong on that thread only (`onDrawThread`,
`compat::runOnDrawThread`). Vertices, indices and textures a draw names must stay as they are until the frame after next
(the rule the 3DS's own GPU set); `linearFree` waits for the queue by itself. `W3D_GL_LATE=1` (PC) carries every draw out as
late as that rule allows and logs at the end how many draws had their vertices or indices changed under them (must be 0);
`W3D_NO_DRAWTHREAD=1` draws on the main thread. In the game: `.dbg drawthread on|off`.
**Off on the Vita for now**: `std::mutex` does nothing there (libstdc++ sees no `pthread_cancel` in the program), and
`std::condition_variable` crashes. Use `pthread_mutex_init` / `pthread_cond_init` as `ctru_common.cpp` does for events.

**Draws past the GL library.** vitaGL works every draw out from nothing; the chip's own calls are a fifth of that time. So for
each kind of draw (shaders, blending, vertex layout, primitive) `c3d_direct.hpp` watches what vitaGL tells the chip
(`gxm_direct.hpp`; the calls pass through the linker's `--wrap`, `gxm_replay.cpp`), and makes the later draws of that kind itself.
One in 512 still goes through vitaGL and is compared; a kind that differs stays there and is logged. vitaGL does not know about
these draws, so buffers and textures are never overwritten in place and are deleted six frames late.
`.dbg drawdirect on|off|check` (check: vitaGL makes every draw, each one is compared).
On a PC: `-DW3D_GXM_MOCK=1` builds against a pretend vitaGL and chip (`game/tests/gxm_mock.cpp`), which draws only from what the
chip was told and reports freed or overwritten memory. `W3D_MOCK_MODE=0|1|2` off, on, check; `W3D_MOCK_FROM=n` shows nothing
before frame n (faster). The `gxm mock:` lines must say 0 refused, 0 errors.

### Converter

```
cmake -S converter -B build-conv -DCMAKE_BUILD_TYPE=Release && cmake --build build-conv -j
```

Usage is described in [`upstream/README.md`](upstream/README.md).


## How the touch screen is shown


The client was made for the 3DS's two screens: the world on the top screen, the touch menus on the bottom one.

- **WoW style** (default): the world fills the display (drawn 906x544, stretched to the whole 960x544 on the Vita: no side strips, pixels 6 % wider) and nothing else; a micro menu on the HUD
  (`hud_game.cpp`, hit test `hudMicroMenuHit`) opens a tab of the touch screen as a 480x360 window - on the left, in the
  middle or on the right like the original's windows (`menuAnchor` in `main.cpp`). NPC windows, the START menu and death
  open it by themselves and close it when done. A tap beside the window, its button again or the pad's cancel closes it.
  The login and character screens show no touch screen in this layout: they are worked with the D-pad and buttons.
- **One screen**: the world fills the display (906x544); the touch screen waits as a preview in the bottom
  right corner. Tap the preview to open it as a large panel (x1.5), tap inside the panel to use it, tap outside to
  close it. A tap on a creature, NPC or player in the world selects it; a tap on the selected one interacts
  (talk, loot, attack) like □.
- **Side by side:** the world 640x384 on the left, the touch screen 1:1 on the right, both always visible.
- **Big world + small touch screen:** the world 906x544 with the touch screen (x0.8) in the corner, tapped directly.


Every push to `main` builds the VPKs on GitHub Actions (`.github/workflows/vita.yml`, branch `builds`) and the Windows
converter (`.github/workflows/converter.yml`, branch `builds-converter`).


## Controls notes (WoWVita fork)

- Scene taps count on release and only if the finger stayed within ~28 px; a second finger cancels the touch until all
  fingers are up (`layout.cpp`, `platform_vita.cpp`). The old two-finger layout switch is gone: the layout is a setting
  (`pad.txt` key `layout`).
- L2 / R2 (`pad.txt` key `l2r2`): 0 the on-screen buttons over the bars, 1 the rear touchpad (left / right half; the whole pad counts, no dead bands - #391), 2 L / R (`compat::applyL2R2`).
- `perf_events.txt` starts with the build number and the controls settings and logs every scene tap (`input:` lines).

## Vita packs: DXT textures (WoWVita fork)

`w3dconv --vita` (or `--format dxt`) writes packs only the Vita can use:

- A BLP that already holds DXT1 / DXT3 / DXT5 blocks (most of WoW) goes into the pack as it is - Blizzard's own encoding
  and mips, no second lossy pass. The size cap picks the first stored level that fits. DXT3/5 whose alpha is not used is
  re-encoded as DXT1 (half the size). Other images (palettized BLPs, generated textures) are encoded with stb_dxt:
  DXT1, or DXT5 with alpha. Far terrain, far objects and the UI keep their PICA formats.
- `--vita` keeps the usual texture sizes (512 filled vitaGL's memory in the build 6 test) and raises the triangle budgets
  (models 800, creatures 1500, players 5000, items 400, building groups 4500). Later options override them.
- The client never uploads a texture the GPU library has no room for (`uploadFits` in `c3d_gl.cpp`; vitaGL would write
  through a failed allocation): it is drawn untextured and tried again later, and `perf_events.txt` says
  `GPU MEMORY FULL`. A `GPU memory:` line every 30 s shows what vitaGL has free.
- Formats `W3D_TEX_DXT1/3/5` (8..10, `common/w3d_format.h`; blocks in rows, no PICA tiling) map to `GPU_DXT1/3/5`
  (0x10..0x12; `C3D_Tex::fmt` and `C3D_TexInitParams::format` are 5 bits here) and are uploaded with
  `glCompressedTexImage2D` (S3TC). If the GL library refuses them they are decoded to RGBA8 instead;
  `perf_events.txt` says which (`textures: DXT ...`). `W3D_DXT_DECODE=1` forces the decoding (PC tests).
- Test: `build-conv/dxt_test`.

## HD text (WoWVita fork)

The UI pack's fonts are rendered `--ui-font-scale` times larger (default 3; 1 = the 3DS fonts), the small size from
the same fonts. `W3dUiFont::pad[0]` holds the scale: glyph x/y/w/h are atlas texels (w, h multiples of the scale), the
metrics stay layout pixels, so the game lays text out exactly as before and draws each glyph at its layout size from
the larger bitmap (`hud.cpp`), sampled with linear filtering (`ui_render.cpp`). The touch screen renders at 640x480
(`c3d_gl.cpp`). Old ui.w3dp files (scale 0) still work; a new ui.w3dp needs build 3 or newer.

## Known issues (WoWVita fork)

- **Far scenery flickering with "Auto" draw distance (reported on build 14).** Trees and buildings in the distance pop in
  and out from frame to frame (videos IMG_9282 / IMG_9283, Tirisfal Glades). Most visible with Auto on, maybe there with
  it off too. It went away after restarting the game, so it may build up over a long session. Suspects: Auto's
  draw-distance steps with too little hysteresis (things at the edge cross it back and forth), the doodad fade-in
  restarting at the edge, or a counter / timer drifting with session time. Next step: log Auto's distance changes per
  second and compare a fresh session with a long one.
  Also seen with Auto **off**: subtle hitches while moving through the world, likely the same cause (things at the edge
  of the view loading and unloading over and over).

## WoWVita Lite

Every build makes two VPKs: **WoWVita** (title `WOWV00001`, online play and the single-player world) and **WoWVita
Lite** (`WOWV00002`, online play with only the small built-in offline sample; no world pack in the VPK, it never reads
`offline.w3do`, its offline characters are its own: `saves/classic/profile_lite.w3d`). Both share `ux0:data/wowvita/`. CI
builds Lite on a manual run of the Vita workflow (`inputs.lite=true`), which also builds the full VPK. Locally:
`-DW3D_LITE=ON`.
