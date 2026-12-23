# Terrain collision integrity

Prevention is the first priority (approximately 75% of engineering effort),
then detection (15%) and recovery (10%). A successful rescue does not count
as a successful prevention test.

## Initial source audit (main a8c705cd)

| Path | Finding | Initial change / remaining work |
| --- | --- | --- |
| game/source/main.cpp | Walking accepted floorW even if COLL was pending; gravity paused only if no floor was reported | Guard ordinary movement before physics and after wall/slope correction; no fallback-height movement on pending data |
| game/source/main.cpp | Swim committed its proposed position without a collision readiness test | Gate the stroke and resulting position; restore swim state on rejection |
| game/source/streamer.cpp | A failed GRND allocation/read could fall back to an approximate heightfield despite an indexed exact ground entry | Treat indexed-but-unavailable GRND as not ready |
| game/source/streamer.cpp | COLL is streamed within 200 yd of the camera and dropped beyond 320 yd; readiness also depends on terrain texture state | Initial physics anchor, independent publication and queue priority implemented; dedicated resource reserve pending |
| game/source/streamer.cpp | COLL read publication checks I/O success but not structural validity; tileAt requires pendingJobs == 0 | Static validators, quarantine and retries implemented; full generation/semantic checks pending |
| game/source/main.cpp | Loading screen timeout can release before collision/floor is confirmed | Destination latch and map identity check implemented; full transport fault matrix pending |
| common/w3d_collision.h | Walk height is an endpoint query; no swept vertical or full-footprint floor check | Implement bounded swept movement, floor identity and cross-layer checks |
| game/source/main.cpp | Existing 80-yard fall rescue and manual unstuck may conceal invalid movement | Keep existing behavior for now; test prevention with rescue disabled before changing recovery |

## Initial implementation scope
- The shared corridor predicate inspects the four corners of the radius-expanded
  movement box. For a box strictly smaller than a tile in both axes, this
  conservatively covers each intersected tile, including diagonal crossings.
  It rejects non-finite coordinates and overlong ordinary steps.
- Existing collision/terrain floor selection and wall response remain in place.
  If the attempted diagonal is not ready, a ready axis is attempted instead.
  Corrected movement is checked again before position commit.
- Local physics is held during ordinary world loading or missing current collision.
  Server-driven splines, transport motion and explicit debug flight remain on
  their existing paths. No new automatic teleport or recovery was added.
- The existing offline tram trigger remains an exception to floor selection,
  but cannot bypass the final static collision readiness gate.
- The readiness rule is intentionally conservative: a failed indexed collision
  asset may block movement until it is available, and an adjacent unloaded tile
  may block movement within the walker's radius of a seam. A player standing
  across a seam with permanently missing adjacent data may need the existing
  home escape. More precise readiness and failure handling belong in the next phase.
- This is not a continuous collision detector, a proof of support, or validation
  of dynamic object collision. A loaded tile may still contain flawed geometry.

## Acceptance gates (pending unless noted)
1. Initial deterministic corridor tests (host and CI passed): ready seam, missing source/destination,
   diagonal corner, footprint, parallel movement, publication, nonfinite and
   overlong step. Host tests in terrain_guard_test.cpp.
2. Validate converter output and runtime collision publications; bounded retry
   on I/O and allocation failures; no malformed geometry published (static payload host/CI passed; dynamic and semantic validation pending).
3. Initial collision readiness independent of visual residency, physics interest, seam prefetch and safe pinned eviction implemented. Bounded dedicated payload reserve implemented; full metadata-exhaustion and device fault matrix pending.
4. Initial transactional horizontal candidates, strict vertical crossing,
   seam support and wall-candidate integrity implemented. Full coupled XYZ
   substeps and real-world stair/bridge/underground coverage pending.
5. Initial destination barrier for login, hearth, death/resurrection, teleport,
   dungeon transfer and spline arrival implemented. Verify packet-level arrival,
   moving transport, dynamic floor and device scenarios before closing.
6. Deterministic fault injection (delays, corrupt/missing data, stalls, eviction,
   low memory) with existing recovery disabled; no invalid position commits.
7. Initial isolated .dbg terraintest and .dbg terrainstats, prevention/detection/recovery
   counters and rate-limited logs implemented. Device execution and packet routing regression pending.
8. Refine recovery only after prevention passes independently; distinguish
   legitimate falling and lethal fall damage; verify no exploitable relocation.
9. Vita compile, offline/online hardware playthroughs and memory/frame budget
   comparisons against the same build baseline. Do not mark complete based
   solely on host unit tests.

No converted-data format changes in the initial slice. Reconvert needed: no.

## Phase 2 — collision payload validation and retry policy

- Worker validates static TERR, GRND and COLL after either ordinary or glued
  reads, before heightfield construction, cache publication or floor/wall queries.
  Checked tile ownership/origin, finite and bounded transforms, section alignment
  and ranges, offset overflow/overlap, terrain vertex and batch index bounds,
  collision grid offsets, monotonic cell ranges, sorted references and spatial
  coverage (with tolerance for the existing writer's quantisation seams).
  Exact-ground chunk count/flags and authored holes are validated.
- Pack index header/entry ranges are checked before allocation or use. An
  impossible TERR slot size is rejected before multiplying by the slot count.
  Legacy terrain fallback refuses unfilled heightfield samples.
- Read and allocation failures use bounded exponential retry (250 ms up to 8 s);
  structurally invalid assets are quarantined for the open map-pack lifetime.
  Tile eviction does not clear quarantine. A new map pack resets retry state
  after the previous streamer's jobs drain. GRND and TERR failures now recover
  from transient faults instead of silently staying unavailable.
- Worker validation allocates no scratch memory. The retry ledger lives on the
  streamer main thread. It records only failed entries and removes successful
  entries. Debug fault hooks are compiled only into the host PC harness.
- New counters distinguish rejected payloads, read faults and allocation faults.
  Existing rate-limited terrain-hold diagnostics include the latest fault code.
- Host regression covers exhaustive fixture truncation, invalid ranges, wrong
  tile IDs, nonfinite transforms, missing grid references, valid holes and
  legacy headers, and deterministic mutations. Real streamer test checks actual
  publication, quarantine through eviction, resource frees, bounded retry and
  map reopen; CI additionally generates WMO/terrain assets using the converter
  and validates both exact-ground and legacy output with the runtime validator.
- This does not validate arbitrary semantic edits to otherwise sound data,
  all possible collision degeneracies, CRCs, source parity, dynamic object
  meshes or cross-tile surface continuity. The current format has no per-entry
  checksum. The old writer may quantise a degenerate triangle near a seam, so
  rejecting every quantised degenerate triangle would risk rejecting valid packs.
  Audit those defects separately rather than hiding them with automatic recovery.

Reconvert needed: no (read-side changes; format and converter writes unchanged).

## Phase 3 — protected physics streaming (initial)

- TERR is published only after the worker has validated and built its
  heightfield. GRND, COLL and now LIQD have separate unpublished read buffers
  and validated publication pointers. Movement readiness no longer waits for
  unrelated visual textures or placement jobs. Indexed liquid data is required
  when present, because missing water changes swimming and fall behavior.
- The local player's feet are an independent streaming interest; 48-yard
  prefetch and 72-yard retention margins cover the approaching seam and
  provide hysteresis. A maximum of four tiles intersect these margins.
  The normal visual streaming ring can shrink or move away without evicting
  a pinned tile or its collision buffer. New map initialization and explicit
  world unload reset the interest; debug flight uses the camera as before.
- Player-interest TERR, GRND, COLL and LIQD jobs are prioritized in the read
  queue over camera/visual jobs. Pinned collision allocations run first.
  Missing protected terrain slots are requested before camera tiles, with
  bounded allowance for up to four protected tiles and eviction of unpinned
  tiles if the slot pool is full.
- Actual streamer fixtures include competing camera/feet interests, four-way
  seams, texture upload withheld while movement collision is ready, liquid
  publication and read/allocation faults. Repeat the suite with the existing
  2 MB heap-pressure setting to exercise the visual ring shrink and linear
  COLL fallback. This does not yet guarantee a dedicated collision memory
  reserve under total memory exhaustion; resource-pressure allocation and
  eviction fault cases remain an explicit acceptance gate.
- Static collision readiness is not dynamic object readiness, line-of-sight
  integrity or proof that a valid floor exists at any particular Z. Those
  remain separate movement and transition phases.

Reconvert needed: no.

Host checkpoint: Phase 3 integrity suite 403 checks plus 1,500 mutations;
actual streamer 94/94 checks at normal heap budget and 94/94 under the
2 MB fake-heap setting. Phase 2 CI converter-generated exact and legacy
packs and terrain regression jobs passed. Phase 3 full CI and Vita
performance measurements are still required.

## Phase 4 — initial arrival barrier

- The loading screen is presentation; a separate destination latch owns ordinary
  local physics permission. The latch is set on login, every authoritative
  teleport (including same-map teleports), and completion of a server spline.
  A screen timeout cannot grant movement permission. Pack map identity must
  match the session map even after timeout or a failed pack swap.
- Non-transport arrivals require the full stationary walker footprint to have
  collision ready, and a real reachable floor, a verified liquid surface, or
  a nearby known static object deck. Held/provisional heights, dummy dungeon
  terrain and overhead surfaces are not proof. Real floors far below the feet
  permit normal airborne arrivals; do not snap a player to those floors.
- Spline completion retains the authoritative end point unless a verified floor
  lies within the existing step-height tolerance. No last-safe point is retained
  from a previous spline. Transport handoffs retain existing server-driven paths;
  a wrong-map pack cannot be used for local transport walking either.
- An explicit home escape remains available after the screen opens; the server
  still decides online hearthstone behavior. No automatic teleport was added.
- The host guard tests cover map mismatch, incomplete footprint, missing and
  provisional support, real dungeon floors, legitimate airborne arrivals, water,
  and bounded spline snap (32 checks total). This is not yet a packet-level or
  device-level arrival test; dynamic collision and transport deck timeouts need
  their own fault coverage. A permanently unavailable destination holds local
  physics until a valid server relocation or a fresh session with the correct
  assets; the loader does not repeatedly reopen missing map packs.

Reconvert needed: no.

### Transport arrival hardening

- A confirmed passenger ride is reconstructed before ordinary local physics.
  The deck wait no longer expires after 30 seconds: hold the passenger at the
  server-provided local offset until an actual deck or object floor supports it.
  A rectangular deck must include the passenger's offset and be within the
  existing transport height tolerances. The mere existence of a deck record
  is insufficient. If the transport pose disappears, ordinary world physics
  remains held until the destination is independently verified.
- Login resets stale local ride state. A manual home escape is available during
  the post-timeout deck hold; no automatic relocation or new server messages.
- Six additional deterministic deck geometry tests (38 total guard checks).
  Live transport packet tests and moving-object collision fault injection remain
  required; the existing object-floor query is not a new swept deck detector.


## Phase 5 — transactional movement and strict support

- Reproduced two wall solver failures before modifying it: equal eight-bit
  pointer tags caused triangles in different aligned collision blobs to be
  treated as duplicates, and an overflowed 256-entry candidate list silently
  omitted the blocking wall. Both fixtures now pass. Deduplication is scoped
  to each blob (duplicate input pointers are skipped); a genuinely truncated
  list refuses the sweep instead of certifying partial geometry. Exactly full,
  non-overflowing candidate lists remain usable. Wall tile gathering matches
  the actual broad-phase margin (two walker radii).
- Walking and swimming use bounded, local candidate coordinates; independent
  axis alternatives are swept from the unchanged source. Door/slope
  projections that change the path require an independent wall/door check.
  The original terrain readiness check is repeated after a correction changes
  its footprint. A conflicting projection is rejected, not committed.
  The eight-yard per-frame ceiling is deliberately well above ordinary local
  run/mount movement, not a server teleport/spline limit. Existing offline
  tram trigger exception remains separately bounded and readiness-gated.
- Introduced a strict support-below query distinct from the existing walk-height
  query. It uses real exact-ground triangles, verified legacy terrain, static
  COLL and placed object collision; authored holes, absent exact chunks, dummy
  dungeon terrain, provisional held heights and overhead layers do not prove
  support. Known rectangular transport/static decks and water-walking surfaces
  participate at the same vertical upper limit. At a microscopic tile seam,
  matching opposing supports within 0.15 yd may bridge a quantisation gap;
  one-sided cliffs or different surface kinds cannot. Walking heights and
  swimming bottoms are independently checked against real support.
- Descent clamps to the highest crossed support before a movement packet can
  observe penetration; it cannot step upward onto another layer. A 0.03 yd
  tolerance is for quantised contact only. A column with neither real support
  nor valid liquid holds height and velocity instead of accumulating gravity;
  bounded horizontal steps to genuine support remain possible. Legitimate
  falling onto lower floors and plunging into liquid still use normal gravity.
  Swimming downward requires a real bottom; an unsupported exit is rejected.
  Upward jumps test the centre and four nearby ceiling points.
- Verified recovery positions at the existing 0.4-second cadence; no new
  teleport/recovery was added. Ordinary server transport walking retains its
  existing physics path. The wall kernel is shared with camera/object queries;
  saturated broad-phase queries now conservatively hold in those paths too.
- Host checkpoints: 65 movement/arrival/support assertions; 117 real streamer
  assertions each under normal and 2 MB simulated heap pressure. Added actual
  streamer tests for stacked floors, authored holes, absent exact chunks,
  dummy quad and one-sided ledge at tile seam. The existing slope suite now
  tests both reproduced wall failures and exactly-full non-overflow capacity.
- This is still not a complete coupled XYZ swept capsule solver. Directional
  horizontal and vertical work remain separate, the seam check is point-based,
  and the existing wall broad-phase may conservatively block densely tessellated
  geometry. Real-device performance, legitimate narrow bridges/steep stairs,
  stacked water, moving-platform faults and packet-level tests remain open.

Reconvert needed: no.

## Phase 6 — collision payload reserve

- A private, main-thread-managed linear-memory backing allocation is sized
  from the largest twelve critical payloads in the current map index
  (four protected tiles, three payload kinds). It is capped at 8 MiB and
  one eighth of linear memory remaining after the terrain slot pool.
  Visual assets cannot allocate from it. No pack format change.
- Ordinary GRND, LIQD and COLL allocation paths remain first choice. When
  these fail, only player-interest tiles can allocate from the reserve.
  The tile physically under the feet has priority; neighboring prefetch
  cannot spend the remaining bytes needed for its outstanding payloads.
- The allocator uses sixteen fixed allocation records and 128-byte
  alignment. Published and in-flight pointers never move. The reserve
  reclaims published payloads from tiles leaving the protected region
  even if their visuals stay loaded. Outstanding reads retain ownership
  until completion; map shutdown drains jobs before freeing the backing.
- The new isolated host fixtures force normal collision-payload allocation
  failure while the camera competes with the four player-interest tiles;
  verify handoff, capacity accounting, reserve ownership and cleanup.
- The reserve is intentionally bounded and not a guarantee that every
  unusually large tile or fragmented allocation fits. A failed reserve
  allocation still holds movement and retries with existing backoff.
  General metadata/container allocations and whole-process exhaustion
  are not covered by this reserve; Vita performance and actual free
  memory need measurement. Reserve capacity/use/hits/misses are recorded
  in the rate-limited collision-hold log.

Reconvert needed: no.


## Phase 7 — intermediate support and diagnostics

- Walking candidates sample verified support along the final swept chord at
  intervals no greater than 0.35 yd, up to 23 probes for the existing eight-yard
  limit. Short ordinary steps still perform just the endpoint check. All samples
  use the unchanged starting feet height, so steps cannot accumulate fictitious
  lift during a single frame. A rejected path never publishes its scratch floor.
- The sample check is conservative and discrete; a narrow hole between samples
  is not guaranteed to be detected, and genuine lower support still permits a
  fall. This is not a complete coupled XYZ or continuous footprint proof.
- `.dbg terraintest` runs the same pure guard/reserve fixtures as the desktop
  executable and prints failures and totals into local system chat and the perf
  log. The fixtures do not touch the live player, save, streamer or transport
  state, and do not use recovery. `.dbg terrainstats` prints the counters alone.
  Both exact commands are consumed locally, not forwarded to the realm.
- Local counters reset on world entry: hold events (may occur multiple times
  per frame), rejected walk frames, descent holds, arrival holds and automatic
  fall rescues. Streamer counters follow streamer lifetime, not character
  lifetime. A rescue is not a prevention success.
- Host self-test: 84 assertions, including a rejected intermediate void with
  valid endpoints and a separately tested safe axis alternative.
- Real streamer fixture: disconnected building floors over a terrain hole
  distinguish actual geometric support from a plausible endpoint. Both normal
  and simulated 2 MB heap real-streamer runs passed 133 assertions.
- Eight isolated guard-to-real-Mover wire assertions verify stop/heartbeat and
  actual FALL_LAND payloads without a rescue or a live save. This tests the wire
  contract, not full main-loop/realm integration.
- Still needed: packet-level validation of the live movement integration,
  continuous/coupled collision proof, dynamic transport faults and Vita testing.

Reconvert needed: no.


## Phase 8 — strict arrival proof

The older walk-height query intentionally returns an approximate membrane
height over some authored terrain holes. The initial arrival latch could
mistake this for a real floor even when normal walking/descent would reject it.
All three arrival paths (loading, spline/charge endpoint and destination
release) now use the same strict support-below query as descent, bounded by
the existing step allowance. The existing liquid and deck paths remain
separate. Added real-streamer regression coverage for the legacy membrane,
missing exact chunks, dummy terrain, legitimate building floor and airborne
arrivals. No new rescue path.

Reconvert needed: no.

## Phase 9 — continuous terrain and dynamic collision

- Exact XY triangle intervals are merged into continuous support coverage, rather
  than relying on isolated points. The walker's centre chord must have genuine
  support, with an explicit bounded short-step escape from an unsupported
  starting point. Grounded movement uses the exact GRND mesh and COLL/OWMO
  floors; legacy terrain, authored rectangular decks and water walking retain
  their sampled proof. Traversal stops early on complete exact terrain
  coverage. The bounded interval set and triangle work limit fail closed.
- Descending XYZ chords intersect the actual quantized floor triangles and
  choose the earliest crossing; rising head chords check the centre and four
  offsets for a crossed ceiling. The existing endpoint/legacy/rectangular
  support rules still participate. Horizontal wall/door checks use the union
  of the starting and ending body-height slabs for air and swim movement;
  closed-door boxes now reject tunneling even when both endpoints are outside.
- Authoritative object-building collision is refreshed before movement and
  arrival checks; rendering uses that same pose snapshot. Predicted ships
  remain visual-only. Rotated/scaled OWMO triangles participate in continuous
  queries. Invalid or unavailable indexed OWMO geometry cannot silently
  disappear: transient reads/allocation failures use bounded retry, malformed
  assets are quarantined, and affected corridors hold. Unknown malformed
  bounds conservatively hold within the maximum supported local radius.
- Passenger offsets are retained while a transport pose or deck is missing,
  including after initial boarding. Passenger-local walking is bounded,
  wall-checked and independently verifies deck or world support.
- This is a conservative hybrid, not a mathematically continuous full-body
  capsule solver on all assets: the exact floor/ceiling intersections use
  centre/footprint chords, wall collision uses the existing bounded circle
  sweep with a conservative height union, and legacy/rectangular/liquid
  surfaces retain existing fallbacks. Real device performance and moving
  platform gameplay still need testing. No new recovery teleport.

Reconvert needed: no.


### Moving platform relative sweeps
The previous authoritative placement is retained for the next frame, keyed by
owner and collision identity, and never supplies standalone support. A pure
translation is swept exactly in relative object space, including a platform
crossing a stationary foot. The contact is carried to the current deck pose
and the remaining displacement is checked before commit. A potential
intersection during changing rotation or scale fails closed, since its curved
relative trajectory cannot be certified by a straight chord. Once the pose
stabilizes, exact sweeps resume. This deliberately favors prevention over
smooth airborne contact with turning/scaling objects.

### Replaying constrained walking

The normal wall sweep uses a 256-candidate scratch buffer. A saturated
sweep is retried with a lazily allocated, reusable 4096-candidate buffer.
A second overflow or allocation failure still holds movement rather than
accepting a partially checked path. The diagnostic records both cases and
also records successfully accepted axis fallbacks or wall slides that did
not reach the intended endpoint.

At a persistent obstruction, use the client-only command
`.dbg collisiondump` to save `collision_probe.w3dp` next to the perf log.
This deliberately contains only the currently resident tile's static
collision and exact-ground payloads (if present), not textures, character
data, or moving objects. It is a debugging capture, not a playable pack.
The map and feet position are recorded in `perf_events.txt`. To reproduce
a static collision query on a host, use the feet and attempted coordinates
from a nearby `collision constrained` line:

```sh
c++ -std=c++20 -O2 tools/perflog/replay_collision.cpp -o replay_collision
./replay_collision collision_probe.w3dp X Y Z TARGET_X TARGET_Y
```

The replay prints static wall adjustments, overflow, point floor heights,
terrain heights and the exact centerline support result. Dynamic objects,
door boxes, and complete client movement transactions are not replayed by
this static tool; compare those flags in the log separately.

### Quantized stepped room seams

The captured underground blockage was an approximately one-code-unit
horizontal gap between two real floor patches at different, reachable
walking heights. Wall clipping, point-floor queries and tile readiness
all passed; the exact centreline support union rejected the tiny gap.
The grounded seam check now brackets every missing interval against actual
triangle coverage and tests both adjacent floor heights. For gaps no wider
than 0.025 yd, ordinary step-height differences are valid; wider joints retain
the previous 0.30 yd height agreement and 0.25 yd width limit. Grazing
a crack may produce a longer gap along the movement chord; in that case
closely spaced interior points must independently prove a transverse seam
with the same width and height bounds. Flying or
falling into an unverified floor is still rejected: only horizontal movement
across a verified seam is repaired, not vertical landing or arrival queries.

The real-streamer host regression executable additionally accepts a local
capture with positional arguments, without committing user data:
```sh
/tmp/w3d_collision_streamer/collision_streamer /tmp/w3d_collision_streamer \
    collision_probe.w3dp X Y Z TARGET_X TARGET_Y
```
It verifies the actual captured COLL/GRND in the production streamer,
including reverse traversal, an airborne crossing and slow sub-frame steps.


### Emergency rollback — horizontal movement permission

The strict continuous support, intermediate support, and speculative
readiness gates are disabled for ordinary player XY movement globally.
Only actual loaded walls, doors, and confirmed terrain slopes constrain
movement. Missing floor data holds height instead of refusing movement;
incomplete continuous vertical queries hold Z without undoing XY. Normal
arrivals no longer require floor proof after the correct map finishes
loading. Swimming can cross missing-bottom patches and leave water at
retained height; established transports still require actual endpoint
deck/station ownership, but no continuous floor corridor.

Trade-off: a player can cross a real unsupported opening at retained
height and may pass geometry that has not loaded yet. Validation, priority
streaming, actual collision, verified floor height selection, genuine
floor/ceiling sweeps, and recovery points remain enabled. Do not re-enable
horizontal support vetoes until a replacement has broad regression coverage
and device-level tests across interior and exterior routes.

Reconvert needed: no.

### Floor-collision stage 2a — source metadata + dropped-floor audit (WoWee study)

WoWee's floor query is unfiltered and its wall query selective; VitaWoW's converter instead baked the
wall inclusion union (MOPY `0x08 || (0x20 && !0x04)`) for every collision face, so detail-flagged floors
never reach COLL and no runtime check can catch a fall through a triangle that was never baked. Stage 2a
changes **no inclusion and no movement behaviour**. It preserves each kept COLL triangle's source
metadata (MOPY flags + material bytes, WMO group index, interior/exterior group flags, BSP/MOBR
membership; one packed word per triangle, `w3d_coll_meta_pack`) and counts what the filter drops.

Quick sizing run (no conversion, no output pack; optional path substring):

```sh
w3dconv --data <game data dir> --audit-collision            # every building
w3dconv --data <game data dir> --audit-collision orgrimmar  # one city/building family
```

It prints per-building lines for groups with dropped floors and no kept floor (and detail-only groups),
totals, the dropped share of walkable-slope faces, dropped faces by MOPY flag byte, BSP cross-counts,
and the 25 buildings with the most dropped walkable-slope faces. A normal conversion prints the same
totals for the buildings it converted and warns per building in the same classes. `--info` on a pack
reports metadata coverage per COLL tile.

Format: `W3dCollHeader` grew 48 -> 56 bytes (`offMeta`, `metaVersion`); the metadata sidecar is
`uint32_t[triCount]` after the triangles. Legacy 48-byte headers still validate and report no metadata
(their cells start where `offMeta` now sits). Doodad triangles and runtime-built object collision carry
no metadata (zero word / version 0). Movement queries do not read metadata yet.

What would confirm the hypothesis: a material dropped share of walkable-slope faces, concentrated in
detail-flagged (`0x24`) faces and in buildings named in fall-through reports, especially groups with
dropped floors and no kept floor. What would refute it: a near-zero dropped share, or dropped faces
almost all steep/decorative with kept floors underneath — then stage 2b inclusion is not the lever and
anchored arbitration / miss-only probes (2c) come first.

Reconvert needed: yes (data revision 21; behaviour identical, metadata only).

### Floor-collision stage 2b — floor-permissive inclusion (WoWee study)

The stage 2a audit on real data confirmed the hypothesis: 63.73% of walkable-slope WMO faces
(3,533,528 of 5,544,642, all detail-flagged) were dropped by the wall inclusion union - 182,917 in
Orgrimmar alone. Stage 2b bakes **every** such face as floor-only (`W3D_COLL_FLOOR_ONLY`), with no
coverage selection (a smart selection can only be so smart, and guessing wrong is how the holes got
there); the only removal is exact duplicates (same quantised triangle and flags) at emit. Steep
faces outside the union stay dropped: they are not floors, and baking decoration as walls would
create invisible walls. A detail face steepened past walkable by a placement rotation is dropped,
never walled. Object (OWMO) collision excludes floor-only faces - it has no flag channel - so
object buildings keep pre-2b collision (known gap).

Runtime arbitration is conditional, in both the endpoint query (`w3d_coll_query_filtered`) and the
descending sweep (`terrain_sweep::resolveFloorOnly`, centre + footprint offsets): a floor-only face
supports only when no regular floor is within a step height (1.5 yd) underneath it. Carpet/trim
lying on a real floor therefore never captures a walker or outranks the floor; a detail deck or
bridge well above the next regular surface catches falls and holds a walker. Floor-only faces are
never reported above the feet, so they cannot act as ceilings or snap a walker up onto an overhead
detail face; the wall gather and line-of-sight ignore them entirely, so XY movement is never gated
by them. Drift-under rejection (stage 1) applies to both tiers. Anchored arbitration against
last-ground height remains stage 2c and can refine the step-height tolerance.

Size: at the audit counts, 3.53M added faces x (20 B triangle + 4 B metadata) is about 85 MB before
grid index references (roughly 4 B per cell reference, most detail faces touching one cell), spread
across all packs and duplicated per tile placement; conversion prints floor-only pieces, exact
duplicates removed, and total COLL MB so the real delta is measured per conversion. Query cost:
floor-only faces share the grid, so candidate counts per cell rise; the 8192 work cap and its
Z-hold (never XY block) are unchanged.

Reconvert needed: yes (data revision 22).

### Hill clipping - sampled terrain contact (2026-12-22)

Report: running/jumping up an incline sometimes moved straight through the hill. Two mechanisms, both proven
in host simulation: the slope limit only examined the destination triangle, and production only called it
when the feet were within 0.25 yd of the source terrain - off for most of a jump, and off again once the
feet had sunk into the hill (support queries then exclude the surface overhead, so nothing recovered).
`w3d_slope_move` now samples the whole chord (<=0.35 yd) and blocks only on actual contact: a steep
(>50 deg) sample with an uphill move loses its uphill part (contour slide, as before), and any sample whose
surface rises above the feet beyond the contact allowance (grounded step+1, matching the walk-height snap;
airborne a quantisation tolerance, since landing only crosses support from above) does the same. Already
over a crest with a walkable endpoint is free; a continuing steep endpoint is not climbable by jumping.
Caves stay exempt (feet well under the source terrain, or a building floor under terrain overhead at the
source/destination, restored from the pre-rollback rule). This is selective blocking from steep/penetrating
contact, not a floor-proof XY veto: walkable slopes climb at run/mount speed and hitch dt in simulation,
downhill/contour/stairs are untouched. Steep WMO faces (stage 3b) remain deferred.

Reconvert needed: no (runtime only).
