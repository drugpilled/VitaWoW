# Performance audit: the road to 60 FPS

Written 2026-12-30 against main `68592a53`. Classic, offline world, PS Vita at its normal top clock (444 MHz).

Rule for everything here: **same picture, same game, less work.** Anything a player could see or feel is in section 6
and waits for Ace's decision. Nothing in this list has been started; it is a plan, not a changelog.

## 1. Where we stand

Measured on Ace's Vita, build b2443, `.dbg profiler fast`, on-foot "look" stage. Milliseconds per frame.
60 FPS needs all the work of a frame to fit in **16.7 ms** (the frame pacer asks for 15).

| | Goldshire | Stormwind | Ironforge | Undercity | Orgrimmar |
|---|---|---|---|---|---|
| FPS shown | 14.2 | 19.8 | 21.2 | 15.4 | 20.1 |
| **Work** | **61.7** | **41.4** | **37.3** | **56.8** | **39.2** |
| Waiting for the screen | 8.6 | 9.1 | 9.9 | 8.2 | 10.4 |
| Drawing the world | 29.1 | 18.4 | 19.2 | 26.5 | 18.8 |
| Choosing what to draw (`prepare`) | 13.6 | 10.5 | 6.4 | 7.9 | 6.2 |
| HUD (build + draw) | 6.5 | 5.7 | 5.6 | 6.3 | 5.1 |
| Creatures and players (`game`) | 4.3 | 2.5 | 1.5 | 5.6 | 3.5 |
| Offline server (`net`) | 2.5 | 1.6 | 1.3 | 4.2 | 1.5 |
| `input` (mostly texture uploads, see C5) | 2.0 | 0.1 | 0.9 | 1.7 | 0.1 |
| Draw calls | 1300 | 774 | 1052 | 1311 | 956 |
| **Speed-up needed for 60** | **3.7x** | **2.5x** | **2.2x** | **3.4x** | **2.3x** |

Two facts shape the whole list:

- **The processor is the limit in the cities.** It is over 16.7 ms in every place measured, and no single step is the
  cause: the largest is under half the frame. One fix cannot do it.
- **The graphics chip has never been measured.** The log's `gpu` column (0.4 ms) is not a real reading on the Vita. In
  Tirisfal the frame waits 5 ms on average for the last picture to finish, a sign that the chip can be the limit
  outdoors. A plan for 60 needs that number first (A1).

### The floor, measured

Ace's Vita, b2492, `.dbg profiler floor`, 2026-12-30. One spot and one direction a city, so the "everything" row is not
the same view as the table above. Milliseconds of work a frame:

| | Goldshire | Stormwind | Ironforge | Undercity | Orgrimmar |
|---|---|---|---|---|---|
| Everything on | 47.0 | 43.3 | 31.2 | 49.8 | 43.6 |
| **Graphics chip, on its own** | **33.7** | **20.6** | **11.1** | **14.7** | **18.1** |
| No draw calls sent | 25.1 | 21.9 | 14.9 | 24.5 | 20.0 |
| No world | 16.3 | 14.6 | 11.7 | 17.3 | 16.4 |
| No creatures | 40.3 | 34.3 | 22.9 | 36.9 | 34.8 |
| No HUD | 40.2 | 34.1 | 23.7 | 42.0 | 36.2 |
| No offline server | 44.9 | 39.6 | 29.0 | 45.2 | 40.5 |
| All of it off | 5.5 | 5.3 | 2.9 | 4.5 | 4.7 |

What this shows:

- **The chip limits the frame as well.** Processor and chip work side by side, so a frame lasts as long as the slower
  one. As the picture is drawn today the chip allows about 30 FPS in Goldshire, 49 in Stormwind and 55 in Orgrimmar,
  however fast the code gets. Ironforge and Undercity fit 60.
- **These are today's costs, not limits.** The processor's and the chip's share can both be cut, and none of the numbers
  here says how far. 10x stays the target.
- **Sending draw calls is the largest part:** 16 to 25 ms. Creatures are 7 to 13, the HUD 7 to 9, the server 2 to 5. The
  parts overlap and do not add up.
- Even with free draw calls only Ironforge fits 16.7 ms. The other parts have to shrink too.
- The "no pixels" step of that run is not usable: its method made the frame longer.

## 2. What the list adds up to

The sum of the low and high estimates of groups B and C, and the frame rate that work would allow. These are
**estimates, not promises**: only the "now" column is measured.

| | Work now | Saved by B + C | Work after | Allows |
|---|---|---|---|---|
| Goldshire | 61.7 | 20 to 35 | 27 to 42 | 24 to 37 FPS |
| Stormwind | 41.4 | 12 to 22 | 19 to 29 | 34 to 52 FPS |
| Ironforge | 37.3 | 12 to 21 | 16 to 25 | 40 to 60 FPS |
| Undercity | 56.8 | 18 to 30 | 27 to 39 | 26 to 37 FPS |
| Orgrimmar | 39.2 | 12 to 21 | 18 to 27 | 37 to 55 FPS |

So, honestly:

- The low- and medium-risk work should give a **steady 30 FPS** in Stormwind, Ironforge and Orgrimmar. Goldshire and
  Undercity get there only if the savings land in the better half of the estimates. The pacer shows 60, 30 or 20, not the values between, unless B6 changes that.
- **60 in a busy city needs at least one item of group D** (moving or replacing the drawing layer). They carry real
  crash risk.
- Quiet outdoor places start at 22 to 35 ms and could reach 60 without group D, if the graphics chip allows it.

## 3. The ranking

Gain is in ms per frame in the places it applies. **Risk** is the chance of breaking something. **Cost**: S = one small
change, M = several files, L = a project of its own. "Same picture" is a requirement for every row of A to D, checked by
comparing pictures before and after.

| Rank | Item | Gain | Risk | Cost | Reconvert |
|---|---|---|---|---|---|
| 1 | A1 Measure the graphics chip; A2 split the unknown timers; A4 the floor test | none itself | low | S | no |
| 2 | B1 Skip far objects in groups | 1.5 to 5 | low | M | no |
| 3 | B2 Cheaper horizon bookkeeping | 0.5 to 3 | low | S to M | no |
| 4 | B3 Keep the HUD between frames | 2.5 to 4.5 | low to medium | M | no |
| 5 | B4 Rank creatures before filling them in | 0.3 to 3 | low to medium | M | no |
| 6 | B5 Grass in one draw per kind | 2.5 to 4 outdoors | low to medium | M | no |
| 7 | C1 Autosave in slices | removes a 68 to 86 ms stutter | medium | M | no |
| 8 | B7 Join horizon and ground draws | 1 to 4.5 | medium | M | no |
| 9 | B8 Cheaper uploads per draw | 1 to 5 | medium | M | no |
| 10 | B9 Join building parts and objects | 1 to 7.5 | medium | L | perhaps |
| 11 | C2 Offline server spread over frames | 0.3 to 2.5, fewer stutters | medium | M | no |
| 12 | C3 Do not reload the offline world's texts | about 16 s per entry | medium | M | no |
| 13 | B10 City visibility lists | unknown, up to several ms | medium | M | extra files |
| 14 | D1 to D4 The big ones | 8 to 20 | **high** | L | no |

Order of work: A first, then B1 to B5 (best gain for the least risk), then the stutters C1 and C2, then the drawing
work B7 to B9. Measure on a Vita after each group; if the numbers are not there, the list changes.

## 4. The items

### A. Measure first

**A1. A real timer for the graphics chip.** *Expected:* no FPS; tells us whether B or the picture's own cost is the limit
outdoors. *Risk:* low, profiler only. *Trade-off:* the profiler run gets a little slower. *Evidence:* `flush` averages
0.5 ms in the cities but 5.2 ms in Tirisfal at 25 FPS.

**A2. Timers for the unexplained parts.** `prepare` outdoors holds 3 to 4 ms that no timer names (horizon, visibility
lists, indoor check). `input` mixes button reading with texture uploads. *Risk:* low. *Trade-off:* none.

**A3. A repeatable benchmark in the repository.** Counts draws and main-thread instructions for a fixed set of views on a
PC, so a slowdown is caught before a nightly. *Risk:* none for players. *Trade-off:* it cannot measure the Vita driver or
threads; a Vita run is still the judge.

**A4. The floor test** (built, not yet run on a Vita: `.dbg profiler floor`). It stands still in each city and switches off world drawing, HUD, creatures and
the offline server in turn, then all together. *Expected:* no FPS; replaces the estimates here with measured upper limits
and answers the 10x question. *Risk:* low, runs only when asked for. *Trade-off:* the profiler run takes a few minutes
longer.

**A5. Why the chip needs so long.** Split its time by kind of draw (ground, solid, see-through, HUD, shadow, final copy) and
by corners against pixels. Goldshire's 33.7 ms stands out; its grass is the first suspect, untested. Candidates that keep
the picture: no discard in shaders that do not need it, solid things near to far, fewer layers of see-through grass,
simpler shaders with the same result, no extra full-screen copy. *Expected:* needed for 60 in Goldshire, Stormwind and
Orgrimmar; amount unknown. *Risk:* low to measure, medium to change. *Trade-off:* none intended; every change is
compared picture by picture.

### B. Every frame, same picture

**B1. Skip far objects in groups.** `collectModels` / `collectInstance` (`game/source/render.cpp`). About 4000 small
objects are examined one by one every frame in Stormwind; 80 to 95 % are then rejected as too far. In one 10 s stretch
734,199 were examined and 10,530 drawn. A ground square's range is set by its largest object, so its small ones are all
walked. *Fix:* order each square's objects by size with a range per size group, keep the distance data packed together,
and skip a square already hidden by the horizon as a whole. *Expected:* Goldshire 7.1 to about 3 ms, Stormwind 6.0 to
about 2. *Risk:* low; a mistake shows as an object missing at the edge of its range. *Trade-off:* a little memory per
tile, a little more work when a tile loads.

**B2. Cheaper horizon bookkeeping.** `hlod::frame` (`game/source/hlod.cpp`). For every block of about 20 tiles it walks
all members each frame, jumping around memory, then sorts and allocates. *Fix:* bounds per block made once; recompute
only when the camera has moved a few yards. *Expected:* 1.5 to 3 ms outdoors, 0.5 to 1 in indoor cities. This is the
least certain estimate in group B until A2 is done. *Risk:* low; a mistake shows as scenery swapping early or late.
*Trade-off:* none known.

**B3. Keep the HUD between frames.** `hudBuildGame` (`game/source/hud_game.cpp`), `uiDraw` (`ui_render.cpp`),
`ui_batch.hpp`. 1150 to 1380 rectangles are rebuilt from nothing every frame: text measured and wrapped, buffs,
durability, quest marks, cooldowns on all pages. *Fix:* rebuild a part only when its data changes, remember text
layouts, draw rectangles with 4 corners instead of 6. *Expected:* 5 to 6.5 ms becomes 2 to 3. *Risk:* low to medium; the
usual mistake is a part that does not update. *Trade-off:* more code to keep right; every new HUD element must say when
it changes.

**B4. Rank creatures before filling them in.** `collectCreatures` (`game/source/main.cpp`). It passes over all objects
five times and fills in full details, some with a ground query, for everyone within 200 yards, then throws most away at
the crowd limit. Door boxes, decks, markers and nameplates each walk all objects again. *Fix:* sort by distance first,
fill in only those kept, share one pass. *Expected:* Undercity 4.3 to about 1.5 ms, Goldshire 3.4 to about 1.2.
*Risk:* low to medium; this code decides who is visible, and a ranking change caused a slowdown before (PR 336, undone
in PR 360). The ranking itself must not change. *Trade-off:* none.

**B5. Grass in one draw per kind.** `collectGrass`. Every clump is its own draw, up to 300; about 250 in Goldshire, 4.1 ms.
*Fix:* gather clumps of one kind into one buffer with each clump's fade in its corners. *Expected:* 4.1 to about 1 ms in
Goldshire, Tirisfal and similar places; nothing in cities. *Risk:* low to medium; blending order could differ slightly.
*Trade-off:* a few hundred KB of buffers.

**B6. Do not wait twice when a frame is already late.** `pacer.hpp`, `main.cpp`. A 37 ms frame is held until 50 ms. In the
cities 8 to 10 ms per frame are waiting. *Expected:* about 14 to 27 % more FPS in the five places at once, for one small
change. *Risk:* low. *Trade-off:* **motion is less even**, so it is listed in section 6 for a decision. The setting
exists today: Controls, pace off.

**B7. Join horizon and ground draws.** Up to 100 to 190 horizon draws share one picture and shader but go out one by one;
ground is 260 to 330 batches, joined only when neighbours match. *Fix:* one horizon mesh per tile; sort ground by picture
set and join. *Expected:* 2.5 to 4.5 ms in Goldshire, 1 to 3 elsewhere. *Risk:* medium; seams or wrong ground pictures if
wrong. *Trade-off:* more work when a tile loads, which must not become a stutter.

**B8. Cheaper uploads per draw.** `platform/src/c3d_gl.cpp`. When one shader value changes, all of them are sent again;
about 1000 to 1100 sends, 1300 to 2000 picture checks and 1650 to 2900 buffer lookups a frame. *Fix:* separate values that
change per draw from those that do not, order draws by shader, remember more state. *Expected:* 1 to 5 ms, more where there
are more draws; shrinks as B5, B7 and B9 remove draws. *Risk:* medium; every draw goes through this code. *Trade-off:*
none visible.

**B9. Join building parts and objects.** Undercity makes 890 solid draws, Ironforge 750, Orgrimmar 620, mostly large
building parts, one draw each. *Fix:* join parts with the same material inside a visible group; allow objects with
painted colours into the existing batches. *Expected:* 3 to 7.5 ms in those three, 1 to 3.5 in the other two. The largest
gain in B. *Risk:* medium; lighting per room must stay correct, and joining across rooms draws hidden rooms. *Trade-off:*
memory, already tight (30 to 55 MB free in cities), or a reconvert if the converter does the joining. An earlier attempt
to join large objects saved only 5 % of draws, so this starts with a count, not with code.

**B10. City visibility lists.** The log says `no .../map0.pvs`: the lists that say what can be seen from where were never
made for this data, because the normal conversion does not include them. They are also off inside buildings. *Expected:*
unknown until tried in Stormwind and Orgrimmar. *Risk:* medium; these lists have hidden walls before. *Trade-off:* an
extra converter run of up to an hour (`tools/windows/make-horizon-and-pvs.cmd`) for each player.

**B11. Smaller ones,** each under 1 ms: creature draws 0.9 to 2.6 ms, sharing more state between equal models (0.3 to 1,
low risk); animate far or tiny creatures' matrices once for both drawing and picking; the heap check at 28 points in the
frame, only needed while logging (under 0.2, low risk); link-time and profile-guided compilation (0 to 5 %, unknown,
medium risk because it can expose hidden bugs).

### C. Stutters and loading

**C1. Autosave.** `offline_save.cpp`. 68 to 86 ms in one frame every 20 s, and about 2 s after loot and similar. *Fix:*
build and write it in small slices over many frames, to a temporary file renamed at the end. *Expected:* the stutter
disappears; average FPS unchanged. *Risk:* medium, because it touches save files: the old save must survive a crash at any
moment. *Trade-off:* a save takes about a second to finish. A background thread did this before and damaged memory; the
sliced version uses none.

**Done since (autosave, C1):** not sliced. The background writer is back on the Vita with pthread locks set up outright;
`std::mutex` never locked there, the likely cause of the old memory damage. Not yet run on a Vita.

**C2. Offline server spread over frames.** `World::step`, `tickEntity`, `updateActivation`. 19 of the 40 worst frames in the
profiler run were here, 40 to 700 ms. When FPS drops, up to three steps run in one frame, which makes a slow frame slower.
*Fix:* a time limit per frame for spawns; spread idle creatures' thinking evenly. *Expected:* 0.3 to 2.5 ms on average and
far fewer spikes. *Risk:* medium, it is the game's rules: fights and timers must not change. *Trade-off:* far creatures
may appear a fraction of a second later while running.

**C2 checked again:** Ace's b2518 log shows no spawn spike without creature sight or path work behind it; spawns are
already capped at 6 a pass. The long steps there were sight and paths, replaced since. Nothing changed.

**C3. Entering the offline world.** About 16 s of text files read again at each entry, three times in one session. *Fix:*
keep them loaded, or a ready-made binary copy. *Expected:* second entry in seconds. *Risk:* medium; reuse of this data
caused the crash fixed in PR 388. *Trade-off:* keeping it costs memory; the binary copy costs storage.

**Done since (C3):** a second entry in one run keeps the tables. The first entry is unchanged.

**C4. First-time work.** Spell effects set up on entering the world 1.2 s, first start 3.6 s, windows 21 to 61 ms on opening, interface 225 to
485 ms on entering the world. *Fix:* do it behind the loading screen or in slices. *Expected:* these stutters go or
shrink. *Risk:* low. *Trade-off:* slightly longer loading screen.

**Partly done (C4):** the spell effects' table is read behind the loading screen. Windows and interface unchanged.

**C5. Texture uploads.** Up to 3 ms a frame while an area comes in; probably most of `input` in Goldshire and Undercity
(not proven, see A2). *Fix:* use only the time a frame has left. *Expected:* 1 to 1.5 ms while arriving, nothing once
settled. *Risk:* low. *Trade-off:* pictures may sharpen slightly later.

### D. The big ones (needed for 60 in busy cities, high risk)

**D1. Draw on another core.** All drawing calls leave the main thread. *Expected:* 8 to 15 ms in heavy scenes, never
measured on a Vita. *Risk:* **high. It crashed at every start in b2449** and is off (PR 376); the second try (PR 377) was
closed without running. *Trade-off:* one frame more delay between button and screen. **Not to be picked up unless Ace
asks.**

**D2. Talk to the graphics chip directly.** Replace the 3DS-style layer on top of OpenGL for the world's draws with the
Vita's own interface and prepared state. *Expected:* 14 to 22 microseconds a draw becomes perhaps 4 to 8, so 8 to 15 ms in
the cities; no threads. *Risk:* high; it is the whole picture. *Trade-off:* a Vita-only path that PC tests cannot check.
Can go in one kind of draw at a time, ground first, with a switch back. **The recommended big item if B and C fall short.**

**D3. Offline server on another core.** *Expected:* 1.3 to 5.5 ms and its spikes. *Risk:* high; it shares map data with the
main thread and locks have not worked there (E1). *Trade-off:* harder to debug.

**D4. More of `prepare` on the second worker.** Poses and ground checks already run there. *Expected:* 1 to 3 ms after B1
and B2. *Risk:* medium to high, same reason. *Trade-off:* only worth it if B1 and B2 leave enough to move.

### From OpenSK-Vita 1.4 (Ace, 2026-12-30)

A native Vita engine for Skyrim ([release](https://github.com/j-w-i/OpenSK-Vita/releases/tag/v1.4.0)). Read: its release
notes, front page and [governor pull request](https://github.com/j-w-i/OpenSK-Vita/pull/100), and its author's comment.
Its converter is compared case by case below. Its author names three things: drawing with SceGxm directly, moving as
much work as possible into the conversion on the PC, and a governor that drops mesh and texture detail under load.

| Idea | Here | Next step | A player would see it |
|---|---|---|---|
| SceGxm directly | draws go straight to the chip once vitaGL has shown how | state changes and uniforms still go through vitaGL | no |
| P1. Precompute in the converter: merge scenery per cell and material (today built on the console or drawn one by one), order it for the chip | about 850 draws a frame, 7 to 12 ms | count, per place, the draws a merged cell would save; then the pack format | no (needs a reconvert) |
| P2. Governor that lowers detail before it shortens distance: coarser mesh levels and smaller texture levels under load, given back smoothly | auto-detail shortens object and draw distance | build as a switch, off, and compare on the Vita | yes: needs Ace's approval before it is on |
| Their governor hides objects under a size on screen, restores by a share of the gap, and waits while drawing calls are expensive | our restore is a fixed pace | take the pacing rules into P2 | no |

### P1 in full: what the converter could work out instead of the Vita

Ace asked (2026-12-30) for every case, using OpenSK-Vita's converter as a comparison. Its source (`tools/oskc`) was skimmed:
file headers and the parts on batching, occluders, mesh levels, vertex order and file order.

"Counted" means a PC count of the visible draws over a tour of the game's places, merged per 64-yard cell, texture and
blend; it is an upper bound. Everything else is read from our code and not yet
measured. "Each frame" lowers the frame time, "stutter" lowers spikes or loading time. Any converter change needs a
reconvert.

| # | Precompute | Today | Helps | What it could save | OpenSK has it | Picture |
|---|---|---|---|---|---|---|
| 1 | Small scenery merged per patch of ground and material | built on the console as you walk (`staticPlan`, `staticBuild`), one group a frame, 8 MB cap | each frame | counted: about 130 to 380 draws a frame down to 50 to 220 at most (less in practice: fading, culling) | yes (`batch_build`) | same |
| 2 | Parts of one building sharing a material, joined inside a room group | one draw each (B9) | each frame | counted: smaller, for example 517 to 350 and 351 to 244 | partly | same |
| 3 | Cut-out parts whose texture or triangles have no holes drawn as solid | the model's blend mode decides, so the chip tests every pixel even where nothing is see-through | each frame (graphics chip) | not counted | not seen | same |
| 4 | Cut-out cards (leaves, grass) trimmed to their painted part | whole rectangles; the empty margin still costs the chip | each frame (graphics chip) | not counted; their top graphics item, 5.8 ms on one of their roads | listed, planned | same |
| 5 | Ground ordered and pre-joined by texture set | 260 to 330 batches, joined when neighbours happen to match (B7) | each frame | estimated 1 to 3 ms | their terrain has its own format | same |
| 6 | Grass gathered into one buffer per patch and kind (needs no converter change) | each clump is its own draw, placed on the ground as you walk (B5) | each frame, stutter | counted: 160 to 300 draws a frame down to 2 to 5 | not seen | same if the fade stays per clump |
| 7 | What can be seen from where (visibility lists, occluders) | the tool exists (`w3docc --pvs`) but is a separate optional run, so normal data has none (B10) | each frame | unknown until tried | yes (`pvs`, `occluders`) | same if correct; wrong lists hide walls |
| 8 | Walkable map for the offline creatures (where one can step, per floor) | path search tests walls live, up to about 1700 tests per search; a search took up to 4.7 ms on the PC | stutter (caves, dungeons) | large share of path search; 365 searches took 216 ms on the PC | yes (`navmesh`) | creatures may pick slightly different routes |
| 9 | Line-of-sight helper (coarse blocker grid) | ground samples and a ray against building triangles, about 19 us a check on the PC | each frame and stutter in fights | at most the 315 ms per 16,600 checks seen on the PC | partly | same if used only to skip clear cases |
| 10 | Textures already in the chip's memory order | vitaGL reorders each compressed texture as it uploads it (C5) | stutter | part of up to 3 ms a frame while an area loads | yes | same |
| 11 | Per-tile tables: height grid, patch bounds, building membership, room lists, portal graph, which tree each far picture stands for | worked out as each tile loads | stutter | not measured | yes (most are baked) | same |
| 12 | Offline world data as ready-made binary | text files read again at each entry, about 16 s (C3) | loading time | most of the 16 s | yes (`records`) | same |
| 13 | Files laid out in the order they are read | pack order by kind | stutter, loading | unknown; their memory card pays about 3 ms per separate read | yes (`pakorder`) | same |

Row 1, first half tried on the console side and dropped: groups that sit partly in their fading range drawn merged too
(members in view picked out by a per-frame index list, one draw per fade step). On the PC test tour it saved only 1 to 5
draws a frame: the groups are small (4.5 objects on average) and the fade steps split them into nearly as many draws as
before. The 380 to 50-220 estimate above is therefore not reachable from the loading side as built; the converter version
has not been measured. Larger objects (12 yd and up) are 70 to 190 of the single draws in open country and are not merged
at all.

Already done by our converter: distant scenery (horizon), mesh detail levels for models and creatures, vertex-cache order for
models, compressed textures, baked room light on furniture, building collision.

Not copied: their sun-shading bake changes the picture, and our creatures already have lighter mesh levels.

The first count (430 to 730) included grass, which is 160 to 300 of it, so row 1 alone is smaller than first reported.

Order to do them: 6 first (biggest counted number, no reconvert), then 1, then 3 and 4 (graphics chip, which alone takes 33.7 ms in Goldshire),
then 8, 5, 2, 7, 10, 11, 12, 13. Items 1 to 6 change the pack format, so they should share as few reconverts as possible.

## 5. Existing problems found on the way

| | Problem | Effect | Risk of leaving it |
|---|---|---|---|
| E1 | `std::mutex` does nothing on the Vita (found in b2449's crash dump) | Threads that rely on it are unprotected | Rare, hard-to-explain crashes. Blocks D1, D3, D4. Fixing the locks is separate from the drawing thread |
| E2 | Memory: 30 to 55 MB free in cities offline | Earlier crashes were out of memory | Limits B5, B7, B9 |
| E3 | The log's `gpu` number is meaningless on the Vita | Wrong conclusions | See A1 |
| E4 | Quality adjusts up at 30 FPS | A scene that would hold 60 trimmed stays at 30 | See section 6 |
| E5 | `docs/PERFLOG.md` is named by the log but does not exist | Readers cannot decode the log | None for players |

## 6. Decisions for Ace (a player would notice)

None of these is needed to start. The recommendation is given for each.

| | Choice | Gain | What it costs | Recommendation |
|---|---|---|---|---|
| V1 | B6: show late frames at once | 14 to 27 % more FPS in cities, now | Less even motion | Try the setting on a Vita first, then decide |
| V2 | Prefer 60 with shorter draw distance over 30 with full | 60 in quiet places sooner | Less distant scenery while it holds 60 | Wait until B is done |
| V3 | Draw the 3D scene at a lower resolution and enlarge it (exists, off) | Only if A1 shows the chip is the limit | Softer picture | No, unless A1 says so |
| V4 | Fewer creatures, less grass, no shadows or sun rays | Some ms each | Strips the game | **No.** Listed only to rule it out |

## 7. How each item is accepted

1. Pictures before and after, same camera, several runs each.
2. The host tests of the code it touches.
3. `.dbg profiler fast` on a Vita before and after: the row it claims to improve must drop. If not, the change is undone or
   the estimate here is corrected.
4. Tested offline and online, since the figures here are offline only.

**Not covered:** online play, Wrath data, dungeons, raids and battlegrounds, large fights. No Vita numbers exist for them.
