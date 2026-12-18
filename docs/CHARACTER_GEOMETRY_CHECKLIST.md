# Character geometry and equipment rendering (issue #17)

Two separate defects until a common cause is shown.

## A. Female Night Elf lower legs stay wide after boots are removed
- **ROOT CAUSE (fixed in f279703):** the selector always drew geoset 902 (boot-top cuff, wide, lower leg) for every character whose model has it, worn boots or not. Now group 9 is drawn only from the leggings' GeosetGroup2 (`kneepads`), with no fallback. Runtime only: no reconversion needed. Reporter's build b877 predates it. Covered by `char_test --strict-footwear` (passes locally and in CI).
- [x] Converted geometry audit (`w3dconv --inspect-human-outfits`, Tester model.MPQ): barefoot group 5 resolves to 501; 501 is the narrowest boot geoset at LOD0/1/2 at the default budget and uncapped; membership PASS, no fallback. Converter/serialization is NOT the cause.
- [x] Runtime defect found and fixed (unverified on device): `CreatureView` set `eqKey` before the replacement display succeeded; a failed or null replacement left the old (boot) display forever. Failed replacements are now retried with backoff (1 s, 2 s, 4 s, 8 s cap) and the old display is kept meanwhile.
- [ ] Device check: equip then remove boots on a female Night Elf; legs return to the 501 shape.
- Renderer empty-selection path (`render.cpp`, geosetCount==0) is unreachable for players: geoset 0 is always emitted.

## C. Human Male starting trousers look like shorts
- [x] Source geometry (Human Male): trousers GG=(0,0,0) select 1301 (z 0.55..1.10, LegU 69% / LegL 30%) and boots/barefoot 501 (z 0.13..0.61, LegL 100%). Robes (1,0,1) select 1302 (full length). Geometry covers the full leg; both geosets sample only the LegU/LegL atlas regions.
- Hypothesis: the exposed skin comes from the composited atlas (missing or transparent LegU/LegL layer), not from geoset selection. Do not enable 1102/1104.
- [x] Diagnostic added: `--inspect-human-outfits` now writes `outfit-atlas-<class>.png` (leg/foot layers over magenta; magenta = bare skin) and prints LegU/LegL/Foot coverage per starting outfit. Needs texture.MPQ, so it runs on the user's PC via `inspect-outfits.cmd`.
- [x] User run (their patched model.MPQ): LegU/LegL/Foot layer coverage 100% for all six outfits, so the textures cover the leg regions. Their Human Male has extra geosets (1104, 505, 1801) the Tester copy lacks: 1301 and 1104 both span z 0.592..1.145 (LegU 70% / LegL 29%); 501 spans z 0.103..0.629; 1302 spans the full leg. Selected for trousers: 0 401 501 702 1301 1801 2001.
- [x] Diagnostic now also writes `outfit-preview-<class>.png`: the selected geosets rasterised (front/back/side) with the composited atlas; magenta = texel no layer covers.
- [ ] Run again on the user's PC and read the previews; decide whether 1301 vs 1104 is the right trouser geoset for GG=(0,0,0).

## D. Compatibility
- [x] NPC kneepads in `converter/src/creatures.cpp` (`eq.kneepads` from GeosetGroup2; NPC displays need reconversion to pick it up, cosmetic only)
- [ ] Consumer audit, converter + Vita builds, update issue #17 (close only after confirmation)

Next step: user runs `inspect-outfits.cmd` from the new converter build and sends `outfit-report.txt` plus the PNGs.

## Reconciliation — 2026-12-17
Current main retains the conditional group 9 selector in common/w3d_character.h (kneepads from gg[1], no fallback). f279703 and outfit preview commit 17f7ca9a are ancestors of main. Night Elf is patched, not device accepted. Human trousers remain unresolved; obtain the generated previews before changing geosets. No new tests executed in this audit.
