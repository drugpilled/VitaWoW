# Lighting restoration checklist

> **History.** The current behaviour, its sources and the known differences are in `LIGHTING_PARITY.md`. The tints and flat estimates described below are gone since data revision 25.

Goal: Vanilla 1.12.1 lighting parity within Vita performance limits. Checkboxes mean completed; implementation, build verification and device verification are distinct. Update with each implementation commit. No dynamic shadows. Defaults and budgets provisional.

## Initial audit findings

- `converter/CMakeLists.txt` fetches WoWee master and compiles its WMO loader. The root and group parsers are in WoWee `src/pipeline/wmo_loader.cpp`.
- Current upstream loader has `WMOVertex.color`, defaults it to white and parses MOCV into normalized RGBA. It also reads MOHD ambient and MODD colors. Vanilla-specific semantics still need verification; dependency is unpinned.
- VitaWoW `converter/src/wmo.cpp` lines 369–377 copy position, normal and UV into ModelSource, but omit color. This is a confirmed loss point.
- Existing interior flags, portal infrastructure and synthetic WMO tests should be reused.
- No runtime or converter code modified or built yet.

## Geometry audit (1.04–1.06)

- `common/w3d_format.h`: W3dModelVertex is 16 bytes (quantized position, normal, UV); no RGBA. W3dModelHeader has offset-based optional extensions. Proposed optional packed RGBA stream, 4 bytes per colored vertex, retaining the existing vertex stride and old pack fallback. Verify renderer binding and header/FX compatibility before implementing.
- `converter/src/conv.h`: ModelSource::V contains position, normal, UV only. `model.cpp` buildModelBlob serializes W3dModelVertex; welding snaps positions and subsequent merging uses geometry/UV/normal. Preserve color discontinuities in merging. Budget simplification uses UV attributes only; include color error for colored WMO meshes, including LOD generation. Keep existing geometric error bounds and collision independent.
- `game/source/streamer.cpp`: model job completion reads blob header, submeshes, optional LOD/UV/portal tables and textures. Add validated optional color stream lookup here; old packs must retain current rendering. Audit all other model consumers before changing format.
- No executable changes or builds in this audit commit.

## Renderer audit (1.07–1.10)

- `game/source/model.v.pica` outputs scalar directional brightness in primary red and fog visibility in green. `render.cpp` drawModels multiplies texture RGB by red only, with fixed ambient 0.55/diffuse 0.6. A colored path must change both shader output and combiner, not just add a vertex attribute.
- `platform/src/c3d_gl.cpp` translates the PICA-style shader/combiner path to GL and binds multiple vertex buffers. Proposed separate colored WMO shader/attribute layout: optional RGBA stream, RGB lighting output, fog visibility in alpha; use RGB color modulation and alpha operand for fog while preserving texture alpha and tint. Validate shader translation and combiner behavior. Keep legacy shader for uncolored models and UI.
- Existing world-hour RGB tint is a separate combiner stage (`rendererSetWorldLight`); avoid applying outdoor tint or generic sun shading to fully baked interiors. Outdoor/mixed WMO semantics must be verified against Vanilla before final blending.
- WMO interior flag is derived from group flags 0x2000 and not 0x8; portal graph provides camera visibility, not a complete lighting volume solution. Do not infer local light membership from visibility alone.
- Static batching, object WMO rendering, sky/model preview, VRAM copies, converter preview and occlusion consumers need review. Initially exclude colored geometry from any batch path that cannot preserve colors; verify whether WMO groups are already excluded. Preserve existing 16-byte vertex stride and optional extension validation. No code changes yet; audit complete, exact Vanilla color math remains phase 2 work.

## Phase 1: Source audit

- [x] 1.01 Locate WMO root parser
- [x] 1.02 Locate WMO group parser
- [x] 1.03 Inspect vertex color support
- [x] 1.04 Inspect converted geometry format
- [x] 1.05 Inspect simplification and merging
- [x] 1.06 Inspect runtime geometry loading
- [x] 1.07 Inspect world shaders
- [x] 1.08 Inspect ambient and directional lighting
- [x] 1.09 Inspect indoor/outdoor detection
- [x] 1.10 Document missing components

## MOCV extraction (2.01–2.04)

- Era reference: https://github.com/cleverca22/wowmapviewer/blob/master/src/wmo.cpp documents BGRA baked interior colors; later client fixups documented at https://www.getmangos.eu/wiki/referenceinfo/clientfiles/wmo-file-r20030/ are not established for 1.12.1. Preserve raw alpha and defer exact blending to 2.15–2.20.
- `converter/src/wmo.cpp` now extracts first MOCV from bounded MOGP subchunks, validates exact vertex count, converts BGRA to RGBA, distinguishes missing/malformed data from authored white, and traces valid counts. Reuses WoWee for geometry. No serialization/rendering yet. Build and synthetic tests pending.

## Color-aware geometry (2.05–2.07)

- ModelSource vertices carry normalized RGBA, with a model-level authored-color flag. WMO conversion populates both; chunk splitting preserves the flag and copies complete vertices.
- WMO corner merging rejects different authored colors; budget and LOD simplification include RGBA alongside UVs only for colored models. Initial color weights 1.0, subject to visual and triangle-count testing. Existing uncolored simplification weights retained.
- Converter-only changes; no serialized color stream or runtime changes yet. Build and synthetic regression verification pending.

## Serialized colors (2.08–2.10)

- Optional RGBA8 stream between packed vertices and indices, header offset zero for uncolored models. Existing vertex stride unchanged. Legacy LOD header boundary retained; color accessor checks bounds, alignment and overlap.
- Added serialization regression cases to uv_range_test (RGB order, alpha, missing colors, truncated/overlapping stream and legacy header). Extraction and simplification-specific regression cases still outstanding; 2.10 remains open. No build verified.

## Phase 2: Architectural vertex lighting

- [x] 2.01 Verify Vanilla MOCV structure
- [x] 2.02 Implement or reuse MOCV parsing
- [x] 2.03 Verify channel ordering
- [x] 2.04 Handle missing colors
- [x] 2.05 Preserve colors during conversion
- [x] 2.06 Preserve colors during deduplication
- [x] 2.07 Preserve gradients during simplification
- [x] 2.08 Extend geometry format if needed
- [x] 2.09 Version format and retain compatibility
- [x] 2.10 Create synthetic tests (CI passed)
- [x] 2.11 Build converter (Linux synthetic CI passed)
- [x] 2.12 Update geometry loading (implementation; build pending)
- [x] 2.13 Update GPU layout (build pending)
- [x] 2.14 Pass colors to shader (build pending)
- [ ] 2.15 Implement original blending
- [ ] 2.16 Verify indoor ambient
- [ ] 2.17 Verify outdoor ambient
- [ ] 2.18 Verify fog
- [ ] 2.19 Verify transparent and emissive materials
- [ ] 2.20 Avoid double lighting
- [ ] 2.21 Verify old data compatibility
- [x] 2.22 Build VPK
- [ ] 2.23 Investigate lighting-only reconversion
- [x] 2.24 Prepare converter and VPK
- [x] 2.25 Test Undercity (device: correct appearance, no noticeable FPS loss)
- [ ] 2.26 Test Ironforge
- [ ] 2.27 Test dungeons
- [ ] 2.28 Test outdoors
- [ ] 2.29 Benchmark FPS and memory
- [ ] 2.30 Correct defects

## Phase 3: Static doodad lighting

- [ ] 3.01 Verify MODD semantics
- [x] 3.02 Inspect doodad conversion
- [x] 3.03 Import placement colors
- [x] 3.04 Preserve placement colors
- [x] 3.05 Update runtime loading (implementation recorded in phase notes; device acceptance separate)
- [x] 3.06 Pass placement lighting to renderer (implementation recorded in phase notes; device acceptance separate)
- [ ] 3.07 Implement ambient and directional blending
- [ ] 3.08 Handle outdoor doodads
- [x] 3.09 Handle emissive and unlit materials (implementation recorded in phase notes; device acceptance separate)
- [x] 3.10 Support per-placement lighting (implementation recorded in phase notes; device acceptance separate)
- [x] 3.11 Add regression tests (implementation recorded in phase notes; device acceptance separate)
- [x] 3.12 Build converter and VPK (implementation recorded in phase notes; device acceptance separate)
- [ ] 3.13 Verify indoors
- [ ] 3.14 Verify outdoors
- [ ] 3.15 Benchmark
- [ ] 3.16 Correct defects

## Phase 4: Local light extraction

- [ ] 4.01 Verify MOLT structure
- [ ] 4.02 Verify light types
- [x] 4.03 Parse positions (synthetic CI)
- [x] 4.04 Parse colors (synthetic CI)
- [x] 4.05 Parse intensity (synthetic CI)
- [x] 4.06 Parse attenuation (field layout only; formula unverified)
- [x] 4.07 Parse MOLR associations (synthetic CI)
- [x] 4.08 Transform world coordinates (implementation recorded in phase notes; device acceptance separate)
- [x] 4.09 Handle rotations (implementation recorded in phase notes; device acceptance separate)
- [x] 4.10 Handle repeated placements (implementation recorded in phase notes; device acceptance separate)
- [x] 4.11 Design compact records
- [x] 4.12 Export records (synthetic CI)
- [x] 4.13 Load records (host CI, Vita build)
- [x] 4.14 Associate streamed geometry (host lifecycle CI)
- [x] 4.15 Unload lights (host lifecycle CI; map shutdown source-verified)
- [x] 4.16 Debug visualization implemented; device check remains in 4V.17.
- [x] 4.17 Synthetic tests
- [ ] 4.18 Verify Undercity
- [ ] 4.19 Verify dungeons

## Phase 5: Character lighting

- [x] 5.01 Inspect character lighting: creatures, the player, companions and worn items all go through the skin shader with a fixed 0.55 ambient + 0.6 sun (render.cpp, `uLightParams`) and a TexEnv constant for colour (ghost tint, fade): no indoor rule, no local lights. Static doodads already have both. Plan: gather the active lights near an object (a cell grid over the catalog, 5.02), pick with `charLightEvaluate`, cache per object and refresh a few objects per frame (5.10-5.11), blend with `charLightSmooth`, multiply the tint into the TexEnv constant (5.13-5.15).
- [ ] 5.02 Spatial indexing
- [ ] 5.03 Nearby queries
- [~] 5.04 Attenuation (implemented, host-tested: `charLightFalloff`, game/source/char_light.hpp; not yet drawn)
- [~] 5.05 Influence ranking (implemented, host-tested: `charLightEvaluate`; not yet drawn)
- [~] 5.06 Configurable limits (implemented, host-tested: `CharLightConfig` maxLights / maxReach / strengthCap; no setting yet)
- [ ] 5.07 Group-aware selection
- [ ] 5.08 Prevent floor leakage
- [ ] 5.09 Prevent wall leakage
- [ ] 5.10 Cache selection
- [ ] 5.11 Stagger updates
- [~] 5.12 Smooth transitions (implemented, host-tested: `charLightSmooth`; not yet drawn)
- [ ] 5.13 Pass shader inputs
- [ ] 5.14 Per-vertex illumination
- [ ] 5.15 Combine ambient
- [ ] 5.16 Player
- [ ] 5.17 Companions
- [ ] 5.18 NPCs
- [ ] 5.19 Equipment
- [ ] 5.20 Mounts and pets
- [ ] 5.21 Moving objects
- [ ] 5.22 Exclude UI previews
- [ ] 5.23 Test transitions
- [ ] 5.24 Test cities
- [ ] 5.25 Test raids
- [ ] 5.26 Benchmark
- [ ] 5.27 Correct defects

## Phase 6: M2 animated lights

- [ ] 6.01 Verify M2 structures
- [ ] 6.02 Inspect animation conversion
- [ ] 6.03 Parse positions and types
- [ ] 6.04 Parse ambient properties
- [ ] 6.05 Parse diffuse properties
- [ ] 6.06 Parse attenuation
- [ ] 6.07 Parse visibility
- [ ] 6.08 Parse animated properties
- [ ] 6.09 Preserve bone associations
- [ ] 6.10 Export static lights
- [ ] 6.11 Export animated lights
- [ ] 6.12 Runtime loading
- [ ] 6.13 Model transforms
- [ ] 6.14 Bone transforms
- [ ] 6.15 Sample animations
- [ ] 6.16 Register lights
- [ ] 6.17 Remove lights
- [ ] 6.18 Distance culling
- [ ] 6.19 Light budgets
- [ ] 6.20 Spell lifetimes
- [ ] 6.21 Limited world illumination
- [ ] 6.22 Avoid duplicate baked illumination
- [ ] 6.23 Test fires
- [ ] 6.24 Test magic sources
- [ ] 6.25 Test spells
- [ ] 6.26 Stress test spells
- [ ] 6.27 Benchmark
- [ ] 6.28 Correct defects

## Phase 7: Regional lighting

- [ ] 7.01 Audit Light.dbc
- [ ] 7.02 Audit LightParams.dbc
- [ ] 7.03 Audit LightIntBand.dbc
- [ ] 7.04 Audit LightFloatBand.dbc
- [ ] 7.05 Verify regional selection
- [ ] 7.06 Verify region blending
- [ ] 7.07 Verify time interpolation
- [ ] 7.08 Verify ambient
- [ ] 7.09 Verify sunlight
- [ ] 7.10 Verify fog
- [ ] 7.11 Verify indoor overrides
- [ ] 7.12 Audit MCSH
- [ ] 7.13 Restore terrain shadows if needed
- [ ] 7.14 Correct discrepancies
- [ ] 7.15 Test day
- [ ] 7.16 Test night
- [ ] 7.17 Test transitions
- [ ] 7.18 Benchmark

## Phase 8: Optimization

- [ ] 8.01 Measure vertex memory
- [ ] 8.02 Measure light memory
- [ ] 8.03 Measure output size
- [ ] 8.04 Measure streaming
- [ ] 8.05 Measure CPU
- [ ] 8.06 Measure GPU
- [ ] 8.07 Optimize queries
- [ ] 8.08 Optimize updates
- [ ] 8.09 Optimize distant entities
- [ ] 8.10 Optimize animated lights
- [ ] 8.11 Implement presets
- [ ] 8.12 Settings UI
- [ ] 8.13 Persistence
- [ ] 8.14 Verify live changes
- [ ] 8.15 Determine defaults on device
- [ ] 8.16 Keep baked lighting enabled

## Phase 9: Debugging and testing

- [ ] 9.01 Implement .dbg lighting
- [ ] 9.02 Baked toggle
- [ ] 9.03 Doodad toggle
- [ ] 9.04 Local toggle
- [ ] 9.05 Animated toggle
- [ ] 9.06 Active count
- [ ] 9.07 Per-entity count
- [ ] 9.08 Memory diagnostics
- [ ] 9.09 Performance diagnostics
- [ ] 9.10 Automated benchmark capture
- [ ] 9.11 Device instructions
- [ ] 9.12 Collect results
- [ ] 9.13 Resolve defects

## Phase 10: Release

- [ ] 10.01 Converter compatibility
- [ ] 10.02 Client compatibility
- [ ] 10.03 Finalize lighting-only reconversion if feasible
- [ ] 10.04 Converter regression tests
- [ ] 10.05 Client regression tests
- [ ] 10.06 Build converter
- [ ] 10.07 Build VPK
- [ ] 10.08 Document settings
- [ ] 10.09 Document asset updates
- [ ] 10.10 Update parity docs
- [ ] 10.11 Publish releases
- [ ] 10.12 Verify artifacts

Total: 189 tasks; 17 tasks complete (10 audit, 7 implementation; build verification pending).

Next: verify Vita shader build, audit fog/transparency and legacy model readers; prepare Windows converter release.

### Verification update
- Added raw MOCV parser regression tests and coincident color-seam regression test in uv_range_test. Gradient simplification regression remains outstanding; 2.10 remains open until tested.
- Push workflow for fdfdf04 was cancelled (run 49960768710); no successful build established. Next: verify latest workflow and add gradient regression before runtime work.

- Added interior light peak regression on a flat 9x9 grid under a 32-triangle budget. Test execution pending; run 49962514551 was in progress when inspected.

- Run 49963892721 succeeded, but jobs show Vita VPK only, not converter compilation or regression execution. Runtime model assets now retain a validated non-owning RGBA pointer into their existing blob; old/uncolored/malformed streams yield null. No extra allocation. GPU binding pending.

- Added model_color.v.pica and optional GPU RGBA attribute in drawModels. RGB is raw authored color (unlit materials white); fog uses primary alpha. Shader generation, compatibility translator, batching and original blending still require verification. No device test yet.

- Shader generation uses CMake glob for all *.v.pica; Vita compatibility layer supports unsigned-byte attributes and primary alpha combiner. Static batches already exclude buildings; now explicitly exclude any colored model and restore uncolored shader/combiner before batch draws. Build 49968902773 in progress at inspection. Exact Vanilla blending remains open.

- Colored interior WMO groups now bypass outdoor world-hour tint while retaining fog and ghost grading. Colored exterior and uncolored models retain previous tint behavior. This is a provisional indoor rule, not a verified Vanilla ambient formula. Run 49968994240 in progress.

- Original-era wowmapviewer src/wmo.cpp MOCV notes identify prelit interior architecture and local lights for M2s. Later FixColorVertexAlpha documentation is not verified for 1.12. Interior colored shader now uses authored RGB alone; exterior retains clamped directional illumination multiplied by authored RGB. Exact exterior/transition alpha and ambient parity still open; 2.15–2.16 remain pending. Run 49970295217 in progress.

- Converter lighting regression run 49971483260 passed configure, w3dconv/uv_range_test/wmo_lod_test compilation and both test executables. Linux with StormLib disabled; Windows release still pending. Source audit: fog interpolates RGB using primary alpha for colored geometry and preserves previous texture/instance alpha; unlit materials force white RGB. Visual verification remains pending.

## Partial reconversion safety gate
Full conversion pools model and texture entries into common.w3dp and numbered parts. PackWriter::keyId can salt hash collisions. Existing packed vertices have no source-vertex provenance; welding and color-aware simplification can change topology. Do not attach colors by vertex index or blindly replace hashed entries. First implement a comparison gate for regenerated WMO blobs: verify model identity, texture IDs, vertex/index geometry, portal metadata and bounds before allowing a color-only replacement; reject mismatches and require full reconversion. Preserve original packs until a replacement has been validated. No partial conversion implementation yet.

## Phase 3 initial audit
Device report: Undercity architectural lighting looks correct and no noticeable performance drop. Windows converter run 49973456534 and Vita VPK publication run 49973456390 succeeded. WMO doodad set conversion currently copies only path and transform; both world placements and WMO game-object parts discard MODD color. W3dPlacement is a fixed 32-byte record shared by collision and object readers. Prefer an optional parallel placement-color table, not a stride change; retain per-instance color and audit static batches before enabling rendering. MODD alpha semantics and indoor/outdoor group membership still require verification. Partial reconversion remains deferred.

MODD audit: era WoWmapviewer wmo.cpp documents 40-byte records with BGRA lighting at offset 0x24 and MODR uint16 references into MODD. WoWee decodes named RGBA components but does not retain MODR membership in its group structure. Retain normalized color and original MODD index in WmoAsset::Doodad. Alpha interpretation remains unverified for 1.12; do not use as opacity. Next: parse bounded MODR references and classify interior-only versus exterior/shared/unknown using group flags; conservative fallback for ambiguous membership. No rendering or pack format changes in this commit.

MODR implementation: bounded RDOM uint16 references, MOGP flags, interior-only membership across all groups; missing/malformed group disables authored classification for root. Regression fixtures cover indoor, outdoor, shared, unreferenced, exterior-lit, ambiguous flags, invalid index and truncation. CI pending; placement format unchanged until verification. MODD alpha still unresolved.

3.04 implementation: sparse PLCM trailer, terrain and dungeon writers connected, dungeon indices remapped after tile assignment, pack validator rejects malformed tagged trailers. MODR regression run 49997729197 passed. Serializer round-trip tests added; latest build pending. WMO game-object parts use separate format and remain unchanged. Runtime lighting consumption not yet implemented.

3.05 runtime: optional PLCM trailer validated at load, sorted sparse cursor consumed before model acquisition so skipped models cannot shift colors. Instance owns RGBA and presence flag; full-instance reordering retains association. Static batching excludes authored instances only, not shared models. Converter regression 49999089921 and Windows 49999089818 passed. Vita build and runtime tests pending. Rendering application and efficient color-aware batching remain follow-ups.

3.06–3.09: renderer uses flat ambient 1/diffuse 0 for authored indoor placements, existing 0.55/0.6 outdoors, RGB tint only for lit materials, no MODD alpha opacity. Existing vertex-colored architecture takes precedence. Per-instance indoor state switches fog/world tint; batch entry restores outdoor state. Shared tint/policy regression fixtures added; these test policy, not GPU state. Exact Vanilla directional/ambient split not established; retain provisional flat authored illumination rather than invent coefficients. Vita and regression builds pending. Device test: reconvert with matching converter, install VPK, compare Undercity furniture, Brill inn, outdoor copies of same models, emissive flames, fade transitions and frame time; static batch exclusion may increase draw calls.

Static batching SB.01–03: optional RGBA geometry, indoor/outdoor material keys, GPU allocation and deferred cleanup, strict cap accounting and rollback of partial allocation. Host fixtures cover shared colored batches, all LODs, unlit cutouts and outdoor separation. User reports previous nonbatched lighting build passed device testing. New batching CI and device benchmark pending; exact Vanilla ambient/directional split remains open.

Phase 4.01–4.03 format audit: historical WMO v17 references describe 48-byte MOLT records: type/control bytes 0–3, BGRA 4–7, local XYZ 8–19, intensity 20–23, attenuation start/end 24–31, trailing parameters 32–47. Preserve control and trailing bytes without assuming their semantics. MOLR is a group-local array of uint16 root light indices; validate bounds and preserve shared membership. Sources: https://www.getmangos.eu/wiki/referenceinfo/clientfiles/wmo-file-r20030/ and https://github.com/cleverca22/wowmapviewer/blob/master/src/wmo.cpp . Actual Vanilla MPQ sample inspection and attenuation behavior remain unverified. MOLT may represent bake inputs rather than live lights; do not claim original runtime parity. User reports color-aware batching looks great on Vita; measured frame-time comparison outstanding.

Phase 4 raw extraction: independent MOLT/MOLR parser preserves raw records and validates group references; verbose converter reports local coordinates, BGRA, type, intensity, attenuation and group indices. Synthetic tests added. CI and real asset diagnostics pending. No pack or runtime changes.

Phase 4 placement audit: placeWmo uses T*Rz*Ry*Rx for group centers, collision, liquids and doodads. Cached raw lights and per-source-group MOLR refs now survive group splitting; verbose diagnostics transform lights per placement and identify emitted group indices. Fixtures cover identity, translation, rotation and repeated placement. No serialization yet; raw XYZ basis needs original asset verification. Earlier CI runs 50149719045 and 50149719046 were still in progress when checked.

Phase 4 compact storage: optional LLIT map catalog schema (40-byte light, 8-byte group and tile references), dense map-local IDs, sorted unique tile/light pairs, final tile-local PLCM group indices. Validator and synthetic binary layout fixtures added; actual converter writer, final placement remapping, tile coverage generation and runtime reader not yet connected. Upstream MOVT reads XYZ directly, matching raw MOLT basis assumption; actual Vanilla asset comparison still pending. CI 50149719045 passed converter and static batching tests; Windows 50149719046 cancelled, newer placement runs 50150235908/50150236000 pending when checked.

LLIT output connected: map-local catalog stays out of shared asset pool, collects per-placement lights, conservative XY attenuation coverage plus group-owner tiles, dungeon final placement remap, optional emission and pack cross-reference validation. Writer regression checks one light shared by two tiles and absent catalog for legacy. New CI pending; real asset and pack validation still outstanding. No runtime reader yet.

Runtime LLIT reader: optional map catalog loaded once (8 MiB serialized cap), stable IDs, ready-tile attach, immediate detach on release, idempotent final cleanup and map shutdown. Catalog definitions remain resident until map shutdown; inactive lights have zero references. Host lifecycle fixtures added. No rendering changes. Converter runs 50150956966/50150957236 still compiling when checked; Vita and latest lifecycle tests unverified.

## Phase 4 completion (handoff list, 4V.01–4V.19)

Numbered 4V to avoid clashing with Phase 9. Implemented / build-verified / device-verified kept distinct.

- [x] 4V.01 Linux converter CI: Converter lighting regression 50151318248 (8fe2c50) passed, including the LLIT lifecycle fixtures in uv_range_test; also passes locally
- [x] 4V.02 Windows converter CI: 50151318096 (8fe2c50) passed
- [x] 4V.03 Vita build: 50151325727 (eff5f88) passed
- [x] 4V.04 Lifecycle fixtures execute (CI log + local run)
- [x] 4V.05 No compile or regression failures to correct
- [x] 4V.06 Memory audit (source): catalog = 40 B/light + 8 B/group + 8 B/tile ref + 4 B/light refcount, resident until map shutdown; load peak = transient read buffer + arrays (about 2x serialized), freed before the first frame; per-tile id lists 4 B/ref. Real map sizes come from the converter report (`local lights (LLIT): ...`) and `.dbg lights`; the 8 MiB cap stays provisional until then
- [x] 4V.07 Total and active counts (`.dbg lights`; active maintained incrementally on 0<->1 refcount transitions, fixture-tested)
- [x] 4V.08 Catalog memory (`.dbg lights`: LLIT, resident, load peak, tile lists)
- [x] 4V.09 Rejected / malformed diagnostics: load status absent / loaded / over cap / read failed / malformed, logged to perf_events.txt at every map load and shown by `.dbg lights`
- [x] 4V.10 Light-position markers (`.dbg lights markers`: HUD-projected square in light colour, `#id type`, active lights within 80 yd, debug-only linear scan)
- [x] 4V.11 Attenuation rings (`.dbg lights radius`: horizontal rings, bright = end, dim = start)
- [x] 4V.12 Type, RGB, intensity readout (`.dbg lights near`: nearest 3 within 200 yd, with control bytes, attenuation, distance, position)
- [x] 4V.13 Architectural group associations (`.dbg lights near`: tile x_y:PLCM index, first 4)
- [ ] 4V.14 Tile-boundary activation: refcount lifecycle fixture-tested; tile Ready re-entry is idempotent (source); device check pending
- [ ] 4V.15 Map transition cleanup: source-verified (every tile detached by finishTileRelease, then catalog cleared; failed swap reloads old catalog); device check pending
- [ ] 4V.16 Undercity conversion: converter now prints the LLIT report; needs one reconversion of map 0 (existing packs predate LLIT)
- [ ] 4V.17 Verify light positions on Vita
- [ ] 4V.18 Correct coordinate or association discrepancies
- [ ] 4V.19 Close Phase 4

Implementation commits ef65526 (counters, fixtures), 9572051 (`.dbg lights`, perf log, HUD markers), 868a31b (converter LLIT report). All build-verified on the host (streamer ASan run, converter tests); Vita/Windows CI for these commits pending when written. Nothing here is device-verified.

## Current acceptance — b1266 (2026-12-17)
The LLIT diagnostic merge 525b4cb3 is contained in the successful Vita build 50206228331. Converter and lifecycle fixture acceptance is recorded in 4V.01–4V.05. Earlier notes saying no runtime reader or serialization exists are historical and superseded by the LLIT reader/writer sections. Phase 3 placement color and static batching have reported successful device feedback; outdoor coverage and formal benchmarks remain open. Phase 4 still requires real Vanilla asset coordinate/attenuation verification, map 0 reconversion and device diagnostics (4V.14–4V.19). No renderer consumes LLIT lights yet; phases 5–10 remain open. No new lighting tests or implementation changes in this documentation audit.

### Defect: no LLIT in --all packs (device report 2026-12-18)
Confirmed defect: `convertAll` (converter/src/all.cpp, what the Windows GUI and `--all` run) never called `emitLocalLights`; only the single-pack path in main.cpp did, so full conversions wrote no catalog and the client reported "absent". Patched: the per-map pack now emits the catalog after far objects, and per-map `localLights` are cleared between maps (they would otherwise have accumulated across maps). Source verified only; Regression verified: none possible without Vanilla data (the `--all` path has no synthetic mode). Device verification pending: reconvert map 0 with the new converter, expect a `local lights (LLIT): ...` line per map with lights and `.dbg lights` status "loaded".

### Device report 2026-12-18 (Undercity, reconverted map 0)
- Device verified: catalog loads (5304 lights, 591 active at the test spot) and the markers sit at the lamps. 4V.16 and 4V.17 done; the small offset from the lamp meshes is the authored light position, not a defect.
- Reported, cause unknown: furniture does not match the baked architectural lighting; unclear whether it regressed or was never matched. Not a local-light effect: nothing renders the catalog yet. Likely candidates: furniture not classified indoor (MODR membership shared / ambiguous / unreferenced, so it falls back to the outdoor sun rule), or flat authored colour having a different scale from the MOCV vertex colours. Added `.dbg lights furniture` to show which rule each nearby placement gets; awaiting device output before changing any lighting.

### Defect: MOLT attenuation read from the wrong offsets (found in the 2026-12-18 conversion log)
Confirmed defect: the full conversion log reports `largest attenuation end` of 1.0 (map 0), 0.3 (map 1) and 0.0-0.1 elsewhere for 5304 / 1680 lights; real lights are not that small. The 48-byte MOLT layout is u8 type, u8 useAtten, 2 pad, BGRA, XYZ (8), intensity (20), four floats (24..39: spot rotation or unknown, preserved raw), attenStart (40), attenEnd (44). Our parser used 24 / 28, i.e. the unknown block, which also meant tile coverage in the LLIT was far too small (catalog light references only covered the owner tiles). Patched: `RawWmoLight::attenStart()/attenEnd()/useAtten()`, converter, verbose dump and fixture updated (source verified from memory of the wowdev layout plus the log evidence; the Vanilla MPQ was not inspected here). Needs a reconversion for the catalog to carry real radii; positions, RGB, intensity, type and group associations were never affected (device-verified positions stand). The handoff's field table (attenuation at 0x18/0x1C, trailing 16 bytes) was wrong and is superseded.

- 2026-12-18 (data revision 3): lighting-check.cmd run on the Undercity tiles named the cause of flat Undercity furniture: `undercity.wmo` group 144 declares a MOGP longer than its file, so the whole root (2256 doodads) was classed unreadable. The classifier now clamps that length (subchunks still checked strictly). Build-verified (uv_range_test); NOT device-verified. Needs a reconvert, then a look at Undercity furniture. Check first without a full reconvert: rerun `lighting-check.cmd` with the new converter; it should list Undercity with indoor-only doodads and no "unreadable" line.
- 2026-12-18 follow-up (revision 4): the same oversized-MOGP check also made `groupVertexColors` and `groupLightRefs` reject Undercity group 144 (lost its baked vertex colours and MOLR lamp references). Both now clamp a MOGP longer than its file. Other strict readers (root portals, ADT liquid) read no group files and are unchanged. Build-verified only.
- 2026-12-18 (revision 5): lighting-check.cmd on converter rev 4 showed undercity.wmo group 144 is also cut off inside a subchunk ("subchunk runs past the group"). The doodad classifier and lamp-reference reader now keep what was read before the cut (only for a MOGP longer than its file); the log lists the chunk sizes of any group a reader still cannot use. Build-verified only. Re-run lighting-check.cmd before the full reconvert.
- 2026-12-18 (revision 6): lighting-check.cmd on revision 5: Undercity doodads 2073 indoor-only / 183 shared, no unreadable group, lamp references read. Last leftover: group 144's MOCV is 1 byte short (file cut), so its baked colours were dropped; a MOCV missing up to 3 bytes of a cut-off group file now keeps its colours (missing bytes 255). Build-verified; next the full reconvert and Undercity device check (4V.18).
- 2026-12-18: `w3dconv --audit-wmo` / `tools/windows/wmo-audit.cmd` scans every WMO root and group in the game files (all maps, dungeons included; needs the archives' (listfile)s) with the doodad, vertex-colour and lamp readers, no conversion. Prints each problem group with its chunk list, per-building doodad totals and game-wide totals. Build-verified on a loose-file stub only; first real run pending.
- 2026-12-18 (revision 7): wmo-audit.cmd over the whole game (816 roots, 5227 group files, all maps): the only problem groups are undercity group 144 (cut off one byte short) and karazhan.wmo groups 0-6 (0-byte files in the game data: an unreleased raid, 1.12 has no way in; kharazan.wmo, the other Karazhan root, is fine). Reproducing group 144 with a synthetic file showed WoWee's group loader rejects the whole group, so (a) its geometry was never converted and (b) the vertex-colour reader got 0 vertices, which is why rev 6 did not help. `repairCutGroup` pads a group file up to 3 bytes short of its declared size; the log now reports every padded group and every group the loader rejects. Build-verified; device check pending.

- 2026-12-18 skull sign (Undercity): the parts that look untouched are submeshes with the model's own M2 "unlit" flag (W3D_SUBF_UNLIT, set by the converter from material flag 0x01). The renderer and the static batcher never tint those (`w3d_doodad_tint`), the same fullbright rule the original uses for glowing parts. `.dbg lights furniture` now reports parts / unlit / alpha-additive counts per model, to confirm this on the Vita. Not changed: whether such parts should take the room tint is a look decision (a toggle would be easy for the unbatched path).
