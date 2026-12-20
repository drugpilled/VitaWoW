# Static geometry buffer optimization — device verification pending

Build 1666's detailed profiler reported individual world frames uploading
9–42 MiB of vertex/index data (including 2,287 uploads in an Orgrimmar frame).
The compatibility layer grew vertex buffers to the highest index seen at each
draw and allocated an index buffer at every distinct submesh/LOD pointer.

This change registers validated byte ranges for streamed terrain, water, models,
skinned meshes and static batches. Vertex buffers take the complete declared range
once; each index list uses a byte offset in the shared index buffer and caches
its own maximum index. The legacy path remains for unregistered/dynamic data.
Recycled terrain slots retire their old GPU views after the existing deferred-free
delay, before the slot becomes available again. Dirty writes invalidate cached
maxima. No converter format or art assets change.

The recording-GL regression exercises the actual compatibility implementation.
A synthetic 256-batch increasing-index burst takes 512 uploads / 1,580,544 bytes
through the old path vs 2 uploads / 13,824 bytes with declared ranges. These
are deterministic work counts, not measured Vita frame-time improvements.
No speculative pre-upload queue is introduced yet: loading every hidden asset
onto the GPU ahead of use needs a separate memory and per-frame budget.

## Device check

* Install the new nightly VPK; no reconvert.
* Use the same draw distance, doodad range, crowd limit, effects and pace as the
  comparison run. Build 1666's tour used 533 yd, doodad range 45, crowd 1000,
  effects 2, grass 2, fog on and pace 0. Auto-detail is overridden by the tour.
* Run `.dbg profiler fast` for the low-overhead frame-time measurement; also run
  `.dbg profiler test` if precise GL breakdown / buffer-upload attribution is
  needed for comparison to the previous detailed profile.
* Send perf.csv, perf_events.txt and perf_stall.txt. Compare per-stage >50 ms
  and >100 ms frequency, maximum frame time, uploaded bytes and buffer views.
* Verify terrain, water, buildings, creatures and indoor colored geometry
  render correctly while walking, rotating, switching zones and returning to
  previously unloaded terrain. Note any missing/corrupt geometry or GPU OOM.
* Periodic synchronous saves and multi-second map initialization are outside
  the scope of this change.
