# LOD fade in/out and cross-fade

## Hardening audit, 2026-12-30

Ace reported trees popping in often and buildings vanishing and coming back inside view distance, then asked for a hardening and
parity audit of fading. This section is the current state; everything below "First audit" is the older analysis, kept for its
reasoning (its "today" table predates the fixes).

Method: the code read system by system; the full converted data flown through the test tour on a PC build with a detector that
reports any object whose opacity (real thing plus stand-in) jumps by more than a quarter between two frames while it stays on
screen; pictures compared. Nothing here has been checked on a Vita yet.

### Fixed

| What you saw or could see | Cause | Fix |
| --- | --- | --- |
| Trees popping in and out, mostly 130-250 yd | a far block's tree pictures came all at once by the block's distance (a block is 133 yd deep), the real tree's range ends inside it | each tree is a picture or real by its own distance, the picture comes before the dissolve starts and stays while the model loads (`hlod.cpp` `chooseTrees`) |
| Buildings gone for a moment, then back | the flat stand-in left before the real building had loaded or opened; one member coming near removed it in one frame | the stand-in stays until the members are drawable and faded in, then goes over 300 ms; a member coming near takes it away over 16 yd |
| Rocks, fences, props missing inside a block that was still "real" | their own range ended before the block turned into its mesh | members of a horizon block are drawn until the block's mesh can stand for them |
| A ring with nothing when the view shortens (auto-detail, 120 yd setting) | draw distance under the 160 yd switch | the switch stays 14 yd inside the draw distance (`lodfade::horizonSwitch`) |
| All stand-ins off and on in a doorway or under an arch | "inside a building" answered differently frame to frame | the answer has to hold for half a second (`lodfade::Steady`) |
| Holes in a half-faded object against the sky | two half-opaque versions | one side is always solid (`comingIn` / `goingOut`) |
| Helmets, weapons, shoulders popping onto a unit at 60% opacity, and solid on a fading unit | items were skipped below 0.6 and drawn without blending | they fade with the body (ghosts unchanged) |
| Small grouped objects flickering between detail levels | the merged groups had no hysteresis, nor had joining and leaving a group | both have it |
| Glass and glows flashing brighter during a detail change | both levels added at nearly full strength | the two levels share the brightness |

### Still open, ranked

1. **Ground detail levels** (40 and 140 yd) swap at once. Left as is: a third-party 1.12.1 rebuild reports the original client also
   swaps to a coarser mesh by distance (about 100 yd, [benilla issue 608](https://github.com/benilla-dev/benilla/issues/608), title
   only read), and nothing found shows it blends. Ace's call: no need where vanilla does not.
2. **Loading fade-in** starts when the model is ready, not when first seen; a late model near the camera is a 500 ms fade.
3. **Occlusion** (rooms, portals, visibility cells) stays all-or-nothing by design; a wrong answer there shows as a pop.

Fixed in the second pass: units that leave the list (despawn, out of the server's sight, crowd limit) fade out over 400 ms, and a
tile's stand-ins stay until its objects are listed.

### Parity with 1.12

Not established. Neither this repository nor the reference client shows what the 1.12.1 client did for fading objects, units or
detail levels, and a web search added nothing usable. The unit fade-out would be worth comparing by watching the original client; until then "parity" here means every kind of thing behaves consistently: it fades where it can, and never leaves a gap.

## First audit: why pop-in was still visible

Audited at `68592a53`. Fixes 1, 2, 3, 5 and 6 from the ranked list were then implemented
(doodad dissolve with eased state, LOD hysteresis + cross-fade, building/horizon dissolve,
grass cap hysteresis, corpse/transport far fade; unit cap hysteresis already existed).
Terrain LOD morph (7) and load fade-in on first sight (8) remain open. Grades: **proven** = read in code/data,
**inferred** = follows from the code but not measured, **device-only** = needs a Vita
(or real Classic) to settle. Plain version first: **most pop-in is not a missing
fade-in. It is hard distance cutoffs with no fade-out at all, in front of the fog.**
The fades that exist are one-time, time-based fade-ins when something finishes
loading. Anything that crosses a distance line while you move simply appears or
vanishes at full opacity.

## Headline causes, ranked

1. **Doodads hard-pop at their range line, unfogged (proven).** A doodad is drawn
   out to `40 + doodadRange × radius` yards (default range 45, `pad.hpp:121`;
   `render.cpp:1526`) and then not drawn. There is no distance dissolve: it was
   removed in `942cc18a` ("Stop world object fade oscillation near moving camera")
   because recomputing opacity every frame flickered at the boundary, and the code
   now says so in a comment (`render.cpp:1539-1542`). Fog only starts at 55% of the
   draw distance (`render.cpp:3276`), so at the default 250 yd draw distance fog
   starts at ~138 yd — but a bush of radius 1 pops at 85 yd, a rock of radius 2 at
   130 yd, both fully opaque and unfogged. Only big trees (radius ≥ ~4, cutoff
   ≥ 220 yd) pop inside the fog where it is masked. This is the main pop.
2. **LOD swaps are instant, no cross-fade (proven).** Mesh level switches at
   12×/30× bounding radius (foliage 8×/20×, `world.h:232-244`); building groups
   switch by screen-space error (`world.h:817`). The cross-fade that existed was
   removed in the same commit `942cc18a` (it restarted on threshold crossings and
   looked like vanishing); `lodBlend` is now pinned to 1 (`render.cpp:1557-1561`)
   even though the draw path still supports blending two levels
   (`render.cpp:1865-1867`). No hysteresis either: hovering on a threshold swaps
   back and forth frame to frame (inferred flicker, device-only severity).
3. **Auto-detail moves the cutoff lines while you play (proven).** In heavy scenes
   the doodad range shrinks to ×0.55 and draw distance to ×0.6 over ~1.7 s, and
   recovers over ~4 s (`autodetail.hpp`). Because of (1), every object between the
   old and new line pops out, then pops back in as it recovers. The level itself
   eases, so the line sweeps — a wave of pops rather than one.
4. **Buildings pop at the draw distance / horizon switch (proven).** Building
   groups are kept to `drawDist + radius` (`render.cpp:1526`), then replaced by
   the flat horizon mesh past the switch distance (default 160 yd, `pad.hpp:117`;
   `hlod.cpp:355`). The 24 yd building dissolve into the horizon (`kBldgFarBand`)
   was also removed in `942cc18a`; the constant remains but nothing uses it.
   The swap real-building ↔ flat stand-in at 160 yd is a hard cut, inside the fog
   only if draw distance is short.
5. **Loading fade-in is time-based and short (proven).** Newly drawable things fade
   in over `kFadeMs = 500` ms (`world.h:486`), linear, starting when the model /
   tile / building became drawable (`render.cpp:1533-1544`), not when they enter
   view. If streaming finishes while the thing is already on screen and near, half
   a second from invisible to solid at close range still reads as a pop
   (device-only how much). If it finishes off-screen, no fade is seen at all —
   fine. Terrain tiles fade the same 500 ms (`render.cpp:976`). Buildings wait
   for all groups or 2.5 s (`kBldgWaitMs`, `world.h:488`), then the whole building
   fades in together — a late group means the whole building appears at once.
6. **Units are the one system done right (proven).** Units fade in over 500 ms and
   fade out over the last 15% of their range (range = min(draw distance, 200 yd);
   `main.cpp:207-212,4852`). But the caps pop: only 40 near + 30 far units are
   drawn (`main.cpp:204`); the 41st unit in a town appears/disappears as ranking
   changes, softened only by a drawn-last-frame ranking bonus. Game objects share
   the unit path and its far fade; corpses cut hard at 110 yd, transports at
   220 yd, with no far fade set (proven, `main.cpp` collectCreatures).
7. **Grass fades, but the cap pops (proven).** Clumps fade by distance over the
   outer 65% of their range (24/40/56/72 yd by setting) plus a 4 s chunk fade-in
   (`render.cpp:3445-3495`) — the best-behaved system here. But only the nearest
   160/300/520 clumps are drawn; at the cap, clumps swap in and out as you move,
   at full opacity if inside the fade band (inferred).
8. **Terrain LOD swaps are instant (proven).** Ground regions switch mesh level at
   40 yd and 140 yd from the region sphere (`common/w3d_terrain_lod.h:17-18,96`),
   no morph, no hysteresis. Terrain reaches a tile past the draw distance
   (`terrain_visibility.hpp:22`), so the ground edge itself is fog-masked; the
   40 yd swap is near and unfogged.
9. **Visibility toggles are all hard (proven).** Portal/room culling, PVS stamps,
   interior radius+25 rule, static-batch merged↔single switch at 75% of doodad
   range (`render.cpp:1424`): each flips a thing fully on or off in one frame.
   Mostly correct (occluded things should vanish), but any borderline case —
   a doorway, a PVS cell edge — pops with no fade to hide it.

## How VitaWoW does it today, system by system

| System | Range | Fade in | Fade out | LOD swap |
| --- | --- | --- | --- | --- |
| Doodads (M2) | 40 + 45×radius yd (detail setting ×0.55/×1/×1.78; auto-detail to ×0.55) | 500 ms once, on load | **none — hard cut** | instant at 12×/30× radius (foliage 8×/20×) |
| Buildings (WMO groups) | draw distance + radius; horizon stand-in past 160 yd | 500 ms once, whole building together | **none — hard cut / stand-in swap** | instant, by screen error |
| Terrain | draw distance + 1 tile (fog-masked) | 500 ms once per tile | fog only | instant at 40/140 yd |
| Ground clutter | 24–72 yd by setting | 4 s per chunk | distance fade, outer 65% | n/a (cap swaps pop) |
| Units / game objects | min(draw, 200) yd | 500 ms | last 15% of range | lighter mesh past 110 yd, instant |
| Corpses / transports | 110 / 220 yd | 500 ms (unit path) | **none** | instant |
| Fog | starts 55% of draw distance (45% with horizon), ends at draw/horizon | — | — | — |

Draw distance settings: 120/250/400/533 yd (`main.cpp:109`), default index 1
(250 yd). Horizon (far ground/buildings) off/800/1200 yd, default off.
"Fade in" setting (`pad.txt 'fadein'`, default on) gates all the time-based
fade-ins and the unit/grass distance fades; off means everything pops.

Streaming: tiles/models become drawable progressively as textures land
(`streamer.cpp:3195-3220`); each model's fade clock starts then. There is no
"start fading when it enters the frustum" and no distance-based alpha for world
objects at all. Alpha-keyed foliage fades via the transparent pass with alpha
test lowered to 0x08 (`render.cpp:1755-1760`), so it can dissolve — the machinery
works, it is just not driven by distance anymore.

## Vs real 1.12.1

Honest limit first: neither this repo nor the WoWee clone proves how the real
1.12.1 client faded or culled doodads, units, or LOD levels. WoWee is not a
parity reference here — it extends view distance far past the original and
invents its own fade. What can be stated, graded:

- **WoWee-asserted original (inferred, no FrameXML in clone to prove it):**
  farclip slider topped out at 1277 yd; ground clutter distance
  (`groundEffectDist`) 70–140 yd, default 140; clutter density 16–64;
  environment detail 0.5–1.5, default 1. No original farclip default found.
- **Proven original data (both repos agree):** zone fog from Light.dbc —
  fog end in 36ths of a yard (e.g. Tirisfal 12000 → 333 yd), fog start as a
  share of end; the converter exports these raw (`converter/src/texts.cpp`).
  Fog is the one original softening mechanism either repo documents, and it
  is presumably what hid the original's cutoffs: at a 333 yd fog end, things
  vanish into fog rather than in clear air. VitaWoW instead derives fog from
  draw distance (55%→100%), so at 250 yd draw its fog ends at 250 and small
  doodads pop at 85–130 yd in clear air — the opposite arrangement.
- **Proven WoWee behavior (not original):** farclip 400–2400 (default 1900);
  doodads fade alpha to zero from 75% of cull distance (55% for
  foliage/trees), cull distance adaptive by instance count (300/500/1000 yd
  base at 1200 view distance); clutter capped 140 with fade from 77/105 yd;
  units hard-culled at 130 yd with only a 0.5 s spawn fade-in, no fade-out;
  terrain chunks hard-culled whole, no chunk LOD; WMO group culling off by
  default; M2 LOD hard switch at 40/80/150 yd, no cross-fade.
- **Not proven anywhere:** original doodad cull distance or any original
  doodad fade, original unit visibility radius/fade, original terrain/WMO
  culling distances, original M2 LOD thresholds. Settling these needs real
  Classic observation (device-only for this audit).

Takeaway: Classic-era pop-in was masked mainly by fog and by clutter reaching
140 yd with (per WoWee's model) a long fade. VitaWoW's grass range (max 72 yd)
is half the original clutter distance, and its doodad cutoffs sit in front of
its fog — so even a "faithful" hard cutoff would show more here. The fix list
below therefore aims at hiding cutoffs (dissolve + fog placement), not at
copying unproven original numbers.

## Ranked fix list, with cost

Costs are rough: S = a day or less, M = a few days, L = a week-plus. All are
client-only, reconvert: no, unless noted.

1. **Restore doodad distance dissolve, done right (M).** The old version flickered
   because opacity was recomputed from raw distance each frame. Fix the cause, not
   the feature: dissolve over the last ~25% of range with hysteresis (fade state
   per instance, eased toward target, or a wider band + smoothed camera distance),
   reusing the existing transparent fade pass. This kills headline pop (1) and
   softens (3). Watch fill-rate: more blended doodads at the edge.
2. **LOD swap hysteresis, then optional cross-fade (S, then M).** Hysteresis alone
   (switch down at 12×, back up at ~10.5×) stops threshold flicker cheaply. A
   proper cross-fade can reuse the still-present `lodBlend` draw path, but must
   not restart on re-crossing — blend by distance through the band instead of by
   time, so it is stable however the camera moves.
3. **Building ↔ horizon dissolve (M).** Restore the 24 yd dissolve into the
   stand-in (same hysteresis treatment), or move the switch farther into the fog.
   Cheaper variant (S): raise default switch distance / tie it to draw distance
   so the swap sits deeper in fog.
4. **Auto-detail: fade what it culls (S once 1 lands).** With a distance dissolve,
   a shrinking range fades things out instead of popping them; also slow the
   recovery so the line does not sweep back and forth.
5. **Grass cap hysteresis (S).** Keep drawn clumps until clearly beaten (like the
   unit ranking bonus), or fade by rank near the cap.
6. **Unit cap fade (S).** Fade units near the 40/30 cap boundary instead of
   swapping at full opacity; give corpses/transports the same far fade as units.
7. **Terrain LOD morph or hysteresis (M/L).** Hysteresis at 40/140 yd is S;
   geomorphing is L and probably not worth it on this hardware.
8. **Load fade-in: start on first sight, lengthen near (S).** Start the 500 ms
   clock when the instance first passes frustum+range, not when it finished
   loading; scale duration by closeness. Helps late-streaming pops in cities.

## Device-only unknowns

- How visible the 500 ms load fade is at close range, and whether streaming
  usually finishes off-screen (then cause 5 barely matters).
- Threshold flicker severity for LOD swaps (2) and PVS/portal edges (9).
- Fill-rate cost of restoring the dissolve (1) in the heaviest scenes — the
  reason it was removed was flicker, not cost, but cost is unmeasured.
- Which pop the reporter is actually seeing most; the ranking above is by
  mechanism, not by observed frequency.
