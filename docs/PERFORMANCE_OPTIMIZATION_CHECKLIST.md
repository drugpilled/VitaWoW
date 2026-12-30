# VitaWoW — 3× hitch-reduction implementation checklist

Superseded for the 60 FPS goal by [PERFORMANCE_AUDIT_60FPS.md](PERFORMANCE_AUDIT_60FPS.md), which has the Vita measurements. Kept for its hitch goals.

**Target:** At least 3× fewer gameplay frames longer than 50 ms per minute in high-density locations, **without major visual sacrifice**. Secondary criteria: reduce frames >100 ms, improve p99 frame time, keep correct authored indoor and outdoor lighting, and avoid raising typical frame time or memory exhaustion. This is a living engineering checklist, not a list of verified bottlenecks or an FPS guarantee.

**Status legend:** `[x]` source change implemented; `[ ]` pending; `[?]` measurement/investigation required. Every optimization affecting visible output requires image or hardware comparison. Existing protections must not be silently disabled.

## A. Instrumentation and reliable measurements (P0)

- [x] A01. Extend `.dbg profiler test` with Stormwind and Ironforge, using the same teleport locations as the offline debug roster.
- [x] A02. Report >33 ms, >50 ms and >100 ms gameplay-frame hitches *per minute* rather than averages alone.
- [x] A03. Add host tests for tour stages, missing map packs and hitch-rate arithmetic.
- [x] A04. Add dedicated CI for profiler, pacing, auto-detail and static-batch regressions.
- [ ] A05. Capture **baseline hardware** runs on identical settings in Stormwind, Ironforge, Undercity and Orgrimmar; keep raw logs.
- [ ] A06. Repeat each scenario cold-cache and warm-cache; separate loading stages from gameplay frames.
- [ ] A07. Run stationary high-density combat/crowd tests in addition to flying the city circuits.
- [ ] A08. Capture the player/companion count, crowd size, world pack revision, Vita model, CPU/GPU clocks and renderer settings for each run.
- [x] A09a. Include p50/p90/p99/max, >50/>100 ms hitches/min, buffer upload bytes and streamer timing in profiler reports.
- [ ] A09b. Include shader compile count/time, model-upload costs and transient memory peaks.
- [x] A10a. Capture buffer/upload and streamer attribution for each of the five worst frames without extra GPU timer calls.
- [ ] A10b. Add separate late shader-compile and completed-job/AI event attribution after reviewing platform cost.
- [ ] A11. Validate that profiler instrumentation does not materially change measured stalls; benchmark with split GL timers on/off.
- [ ] A12. Persist comparative benchmarks and release-blocking regression thresholds in CI or documented hardware captures.

## B. CPU stalls during world and asset streaming (P0)

- [x] B01. Compute the six placement rotation trigonometry values once per placed static-batch member; reuse for all vertices and normals.
- [x] B02. Cache doodad-model static-batching eligibility during the tile planning pass, so repeated instances of one model are not re-parsed.
- [ ] B03. Instrument each main-thread completed-job handler separately; identify largest decompression/parse/build outliers.
- [ ] B04. Enforce a gameplay-frame budget on nonurgent completed-job processing, with an explicit always-available critical path for collision and nearby ground.
- [ ] B05. Preallocate expected temporary vectors and index arrays from pack metadata where memory cost is bounded.
- [ ] B06. Reduce allocator churn when assembling doodad batches; retain safety when a tile is evicted before build completes.
- [ ] B07. Cache model header/submesh validation for repeated references rather than rescanning constant blobs.
- [x] B08a. Skip repeated texture-upload queue sorting when the pending order is unchanged, re-sort immediately on new arrivals and every four frames as the camera moves.
- [ ] B08b. Quantify queue-sort cost and compare near-first texture visibility during hardware camera turns.
- [ ] B09. Keep the read worker away from unrelated GPU/GL locks; verify producer/consumer synchronization.
- [ ] B10. Add cancellation tests for discarded tiles, stale jobs and evicted assets, including long teleports.
- [ ] B11. Prioritize near-player collision, walkable ground and visible characters before decorative distant texture uploads.
- [ ] B12. Limit large post-teleport work bursts without producing holes in nearby collision or persistent white textures.

## C. GPU texture transfers and memory pressure (P0)

- [ ] C01. Attribute >50 ms frames to texture creation, decompression, CPU copying, GX transfers, GPU waits and heap allocation individually.
- [ ] C02. Separate upload queues into visible-critical and prefetch-only classes while preserving nearest-first loading.
- [x] C03a. Place OOM texture retries under the same upload deadline and GX-copy cap as first-time texture uploads; retain periodic recovery priority to prevent permanent white fallbacks, and count successful retries in upload telemetry.
- [ ] C03b. Tune per-frame upload budgets against measured frame slack and GPU costs rather than queue length alone.
- [ ] C04. Spread large texture mips/uploads across frames only when it preserves valid GPU storage and complete visible texture semantics.
- [ ] C05. Minimize re-uploads of unchanged textures and confirm cache-key invalidation on changing character equipment.
- [ ] C06. Review allocation high-water marks, fragmentation and deferred frees; retain GPU lifetime fences.
- [ ] C07. Preserve the native compressed DXT upload route and the `sceGxmTransferFinish` safety needed before asynchronous mip-chain reallocation.
- [ ] C08. Test OOM retry behavior and white-texture fallbacks under rapid city teleport loops.
- [ ] C09. Check VRAM/linear-memory promotion and its impact on visible stutters rather than maximizing VRAM use blindly.
- [ ] C10. Profile texture-bind churn in different render passes; group only draws with equivalent transparency/ordering requirements.

## D. Shaders, uniforms and VitaGL buffer uploads (P0)

- [ ] D01. Enumerate shader variants used by city geometry, creatures, water, alpha effects, indoor lighting and gear; identify un-prewarmed combinations.
- [ ] D02. Prewarm safe shader variants before gameplay and after transitions that introduce material classes.
- [ ] D03. Add a per-frame shader compile counter/event to detect late compilation without heavy timing in every draw call.
- [ ] D04. Distinguish `glBufferData` allocation stalls from `glBufferSubData` dirty updates in profiler output.
- [ ] D05. Pre-size long-lived model/mesh index and vertex views when their final sizes are known, avoiding GPU storage reallocation mid-frame.
- [x] D06a. Prune cache-flush invalidation scans to views starting before the dirty range end; verify unchanged dirty-range semantics through deterministic host cases.
- [ ] D06b. Benchmark buffer view invalidation on dense-city hardware and review any additional dirty-range churn.
- [ ] D07. Batch changes to dynamic buffers when the upload cost is less than repeated GL view creation; verify animation output.
- [ ] D08. Avoid redundant program switches and uniform uploads only when material state and lighting uniforms are identical.
- [ ] D09. Test behavior after live equipment changes, entering/exiting buildings, teleporting and changing texture quality.
- [ ] D10. Preserve shader correctness and the current buffer ownership/generation safeguards.

## E. City geometry and authored lighting (P1)

- [ ] E01. Measure static-batch eligibility and coverage separately for outdoor Stormwind, enclosed Ironforge and Undercity.
- [ ] E02. Test larger or differently grouped doodad cells with a memory cap; reject variants that increase overdraw or LOD popping.
- [ ] E03. Extend batching to eligible *per-vertex color* models only after carrying the model's actual RGBA stream end to end; **never delete the authored-color eligibility guard alone**.
- [ ] E04. Preserve cut-out material flags, two-sided surfaces, unlit glow, terrain light, indoor colors, placement tints, and alpha ordering.
- [ ] E05. Reuse static batches across unchanged tiles; invalidate only when asset, placement or drawability state changes.
- [ ] E06. Avoid rebuilding unneeded distant static groups; retain near-player priority and memory cap.
- [ ] E07. Audit PVS/frustum/portal culling to reduce occluded building and doodad draws without visible pop-in.
- [ ] E08. Cache conservative WMO visibility where camera movement is small; compare scenes near doors, arches and tunnels.
- [ ] E09. Preserve existing LOD, shadow and texture settings until profiling proves a narrowly targeted visual trade-off is necessary.
- [ ] E10. Capture matched screenshots indoors/outdoors at each change before accepting render optimizations.

## F. Players, companions, crowds and animations (P1)

- [ ] F01. Profile pose update cost by visible player, companion, pet, pseudoplayer and NPC counts.
- [ ] F02. Cache identical animation matrices only where all relevant pose state, animation time and skeleton identity match.
- [ ] F03. Reuse unchanged character/equipment mesh buffers; prevent duplicate uploads when swapping companion gear.
- [ ] F04. Time-slice far-offscreen cosmetic animations without degrading nearby combat, movement or emotes.
- [ ] F05. Apply distance-aware animation update cadence with interpolation and test rapid turn/approach transitions.
- [ ] F06. Avoid resolving repeated equipment textures/materials separately for identical crowd outfits.
- [ ] F07. Reduce unnecessary skinning work for occluded characters without culling audible combat or server state.
- [ ] F08. Stress test five-character parties, raids, pets, spell casts and crowded auction/inn areas.
- [ ] F09. Verify particle effects preserve spell telegraphs and combat readability.
- [ ] F10. Verify minimap, quest pins, HUD, inventory and companion menus do not trigger excessive full-buffer rebuilds.

## G. Offline simulation, pathing and collision (P1)

- [ ] G01. Instrument cost and frequency of NPC AI updates, threat searches, target scans and line-of-sight queries.
- [ ] G02. Partition distant passive AI work into bounded increments without delaying visible or in-combat actors.
- [ ] G03. Cache nearby target candidate sets per actor/tick with proper invalidation for movement and combat.
- [ ] G04. Debounce duplicate path requests while preserving timely response to orders.
- [ ] G05. Profile terrain/collision queries by cost; avoid repeating unchanged static-ground probes.
- [ ] G06. Keep all fall-prevention and collision checks at full priority, particularly when loading new terrain.
- [ ] G07. Test large NPC crowds, mercenaries, quest companions, pseudoplayers, pets and spell-heavy encounters.
- [ ] G08. Avoid server/client synchronization bursts; batch noncritical updates without losing packet ordering.
- [ ] G09. Make far-offscreen simulation throttling deterministic and bound combat-critical latency.
- [ ] G10. Add isolated test fixtures before changing AI schedules, spell events or threat rules.

## H. Other performance pathways (P2)

- [ ] H01. Profile spell FX spawning/recycling and particle memory during large raids.
- [ ] H02. Profile world-map, compass, Questie coordinate lookup, and minimap updates for repeat work.
- [ ] H03. Profile dynamic and authored MOLT lights per visible WMO and doodad.
- [ ] H04. Check UI text layout, touch targets and hotbar updates for per-frame allocations.
- [ ] H05. Check sound streaming and voice playback for synchronous file I/O or excessive allocations.
- [ ] H06. Profile save serialization, inventory updates, auction market processing and autosave scheduling.
- [ ] H07. Verify weather particle culling indoors and expensive indoor/outdoor boundary updates.
- [ ] H08. Profile water, transparency sorting and overdraw without removing large visual effects.
- [ ] H09. Inspect converter-created data layout for pack locality and cheap decompression, only changing data revisions with reconversion instructions.
- [ ] H10. Check long-session fragmentation, cache eviction and stability after repeated cities/dungeons.

## Gates — before asking for Vita testing

- [x] Automated performance host regressions execute in GitHub CI.
- [x] Existing UI and release-rule regressions passed after the profiling/initial-batch changes.
- [ ] Vita compilation passed **at the latest PR head**.
- [ ] Source-level performance changes have a verified effect beyond micro-optimizations or have targeted supporting measurements.
- [ ] No changes accidentally remove lighting, texture detail, animations, shadows or collision fidelity.
- [ ] A test VPK or the verified build artifact is available with an exact commit SHA.
- [ ] Player testing is limited to `.dbg profiler test` and a short side-by-side visual pass, not a manual test matrix.

**Acceptance:** compare paired measurements of the same fixed scenarios, clock settings, and quality settings. `hitches50_after_per_min <= hitches50_before_per_min / 3` in busy-city gameplay, with fewer severe >100ms hitches, similar frame pacing, no new missing assets, and no significant appearance degradation. When a baseline stage has zero hitches, use another sufficiently busy stage rather than reporting a meaningless infinite improvement.
