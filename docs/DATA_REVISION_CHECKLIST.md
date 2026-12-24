# Converted data revision tracking

## 1.01 — Metadata audit
- [x] Inspect W3dPackInfo (28 bytes; three reserved uint32_t fields).
- [x] Trace converter PINF generation and serialization.
- [x] Trace runtime map and shared pool metadata reads.
- [x] Identify existing compatibility checks and startup error path.
- [x] Establish independent buildId semantics; no code changes in audit.

Findings:
- common/w3d_format.h: use reserved[0] for dataRevision without changing size or W3DP_VERSION. Existing zero-initialized PINF maps to legacy revision 0.
- converter/src/all.cpp: --all creates a random/time-derived nonzero buildId shared by map and pool metadata. --extras uses zero-initialized metadata and is an optional overlay, not a full conversion.
- converter/src/conv.h and pack.cpp: setInfo stores metadata; writeItems emits PINF first if supplied. writeParts copies metadata and sets pool part numbers/count. Standalone output currently may omit PINF entirely.
- game/source/streamer.cpp: readPackIndex checks magic and W3DP_VERSION, reads index and full 28-byte PINF; missing or failed PINF read defaults to standalone metadata. PackIndex::open checks pool kind and matching buildId, merges indices, and loads optional extras without buildId checks. Preserve existing pool matching. Distinguish absent metadata from malformed present metadata in future reader.
- game/source/world.h: PackIndex stores buildId; PVS/HLOD use this identity. Do not replace it.
- game/source/main.cpp: startup open failure calls fail(), a console message with START to exit, not a dismissible graphical modal. Map switch failure restores prior pack and sets netNote; fatal rollback failure calls fail(). Warning UI requires separate nonfatal path.
- converter/src/pack.cpp printPackInfo, occ.cpp and preview.cpp also consume PINF. Audit/update diagnostic paths when implementing revision.
- Optional overlays must not certify or upgrade base pack revision. Stamp standalone world output explicitly, without changing unrelated auxiliary pack semantics.

## Remaining
- [x] 1.02 Shared revision constants and backward-compatible serialization.
- [x] 1.03 Client detection and mixed revision handling.
- [x] 1.04 Nonfatal warning and fatal incompatibility handling.
- [x] 1.05 Regression fixtures.
- [x] 1.06 CI and release documentation.

## 1.02 implementation
- [x] Revision constants (initial current/minimum 1), reserved field reused, size/offset assertions.
- [x] Stamp full map/pool and standalone world/dungeon outputs; extras and auxiliary-only outputs unchanged.
- [x] Display revision in pack diagnostics.
- [x] Legacy layout and metadata byte roundtrip fixtures.
- [x] Linux/Windows converter CI and synthetic pack serialization verified; real multipart conversion remains a device/data acceptance check.
- Client warning not implemented yet. Revision 0 remains readable; minimum revision is policy for future warning, not a format rejection.

## 1.03 implementation
- PackIndex exposes dataRevision and needsReconversion(); checked on every open including map transitions. Legacy absent PINF remains revision zero; malformed present PINF rejected. Mixed base map/pool revisions rejected independently of buildId. Extras do not certify base data. Reset terrain bounds on reopen.
- Added revision policy fixture and CI synthetic converter output inspection. Actual runtime reader integration fixtures and generated pack verification still pending.
- Previous Windows and Linux runs still in progress; Vita run cancelled with artifact upload failure. Warning UI not implemented.

## 1.04 implementation
- [x] Graphical startup and map transition warning using HudList and existing UI palette.
- [x] Installed/required revisions and controller acknowledgement, remembered per revision for session.
- [x] Preserve fatal incompatible/mixed pack checks.
- [x] Runtime metadata reader integration fixtures.
- [x] CI passed and warning moved to nonblocking frame loop; physical layout/input verification remains below.

## Permanent revision policy
- Revisions are per game version (classic: W3D_CLASSIC_DATA_REVISION/W3D_CLASSIC_MIN_DATA_REVISION; Wrath: W3D_WRATH_DATA_REVISION/W3D_WRATH_MIN_DATA_REVISION). Increment the affected version's data revision when its changed converter output requires regeneration for intended client behavior; raise its minimum when the client should warn about older output. Do not increment for client-only fixes or converter changes not requiring regeneration.
- Keep W3DP_VERSION for incompatible binary layouts and buildId for conversion identity. Never let overlays certify base data.
- Release matching converter and VPK when raising the minimum. Test old and new packs, mixed sets, and map transitions.
## Verification follow-up
- Nonblocking warning moved into normal frame loop; controller acknowledgement consumed. Touch suppression, layout and online transition behavior require verification.
- Prior smoke test failed due to --out; corrected to -o in a140526. CI and runtime reader fixtures remain open.

## Compatibility fixtures and input follow-up
- [x] Corrected converter CI passed (50198121345), including actual synthetic pack revision.
- [x] Extract runtime reader and add binary fixtures for absent/current/legacy/short/duplicate/unreadable PINF and mixed pool revisions/build IDs.
- [x] Gate direct world taps, preview input, touch release, synthetic touch and analog sticks during warning.
- [x] Runtime fixtures and Vita build passed; device input and online transition acceptance still pending.

## CI acceptance update
- [x] Windows converter run 50199148754 passed; w3dconv-win64 artifact exists (4381598 bytes).
- [x] Runtime regression run 50199148704 subsequently passed.
- Historical: Vita run 50199148841 cancelled; superseded by successful run 50201366159.

## Runtime regression acceptance
- [x] Runtime regression workflow 50199148704 passed all stages.
- Historical: Vita retry 50199148841 cancelled; superseded by successful run 50201366159.

## Final CI acceptance
- [x] Vita workflow 50201366159 passed at ff644b3; VPK generation and nightly upload confirmed in logs.
- [x] Artifact VitaWoW-b1258 (17184739407, 12860759 bytes) exists and is unexpired.
- [ ] Physical Vita acceptance: legacy warning, input isolation, map transition acknowledgement, restart and current data. Do not close until device results are reported.

## Revision history
- 2 (2026-12-18): LLIT light catalog with real attenuation radii (#30), now also written by `--all` (#27). Older packs show the outdated-data warning.
