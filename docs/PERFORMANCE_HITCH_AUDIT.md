# VitaWoW hitch-reduction baseline and optimization plan

Superseded for the 60 FPS goal by [PERFORMANCE_AUDIT_60FPS.md](PERFORMANCE_AUDIT_60FPS.md), which has the Vita measurements. Kept for its hitch goals.

Status: baseline instrumentation added; **no Vita benchmark results yet**. Goal: >=3x fewer gameplay frames over 50 ms per minute in busy cities, without material visual loss.

## Reproducible baseline

On the same PS Vita, same clock/settings, converted packs and build revision, run `.dbg profiler test` on the **baseline** and on the optimization branch. It flies Goldshire, Stormwind, Ironforge, Undercity and Orgrimmar. The order and coordinates are derived from `net/offline/offline_debug.cpp`. Auto-detail is disabled for comparability; keep resolution, effects and camera distance identical.

The profiler writes `PROFILE` entries to `perf_events.txt`. Record the `fly <place>` phases separately from `load <place>`: loading screens do not measure gameplay hitches. Record each phase's frame p50/p90/p99/max, hitches/min (>33/>50/>100 ms), mean CPU work and wait, GL buffer uploads/bytes, draw calls, shader compilation/texture-upload events, and maximum streamer update/upload duration. Use `perf.csv` and `perf_events.txt` for attribution. Run cold-cache and warm-cache passes, then longer stationary tests in a crowded city.

Acceptance: for the same scene and duration, `after_hitches_over_50_per_min <= before_hitches_over_50_per_min / 3`, severe >100 ms stalls do not increase, and there are no rendering, gameplay or collision regressions. A 3x rate reduction is **not** a claim of 3x FPS. A short run with zero baseline hitches cannot demonstrate the goal; use multiple runs.

## Findings to investigate, in order

1. `platform/src/c3d_gl.cpp`: lazy shader compilation, eager texture queue, buffer view allocations/uploads, compressed texture synchronization. **Never remove** `sceGxmTransferFinish` without ensuring the mip-chain GPU destination stays valid while asynchronous transfers complete.
2. `game/source/streamer.cpp`: background file reads are already batched. Profile completed-job processing, main-thread composites, texture upload scheduling and transient allocations before rewriting queues.
3. `game/source/static_batch.cpp`: placement authored-light tint is already included in the batch's RGBA stream; **model vertex-color streams are intentionally ineligible**. Do not simply delete the `w3d_model_colors` guard: the builder currently doesn't read the model's per-vertex color stream. Any expansion needs end-to-end per-vertex RGBA preservation and visual regression coverage.
4. `game/source/render.cpp`, `game/source/creature_view.cpp`: check batched-draw coverage and pose/skin upload frequency for visible crowds.
5. `net/offline/`: instrument expensive AI/path queries and NPC/companion updates, with immediate reactions retained for nearby combat.

## Deployment sequence

- A. Baseline: keep metrics and test tour deterministic; capture hardware logs.
- B. Prevent unexpected in-world shader compile and texture/buffer upload bursts; add explicit stage budgets and correct cache lifecycle.
- C. Extend safe static batching while preserving authored vertex colors, indoor lighting, and LOD.
- D. Optimize creature/companion pose reuse and time-slice noncritical offline work.
- E. Repeat the exact same scenarios and only accept changes with measured hitch reduction and no major visual sacrifice.

No graphics-setting reductions, FPS targets, or unmeasured speedup claims are part of this baseline change.
