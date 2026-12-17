# Ammunition and thrown weapons — issue #18

## A — Source and diagnostic correctness
- [x] A.01 Baseline 97f15e3 Vita and host compile passed (runs 49999287983, 49999288110).
- [x] A.02 Identify ranged regression fixture missing explicit selection; corrected in 143294b.
- [x] A.03 Four ranged failures resolved; host run 50002938655 has 17 remaining non-ranged failures. Investigate separately; causality unknown.
- [x] A.04 Verify setSkills format in offline_talents.cpp: {id, value | max << 16}; WorldData::item lazily indexes items.
- [x] A.05 Dwarf hunter and weapon skill initialization corrected in f0b9b30.
- [ ] A.06 Verify post-fix host/Vita compilation and diagnostic execution; check all declarations and fixture setup.

## B — Multiplayer protocol
- [x] B.01–B.03 Vanilla 1.12.1 field 0x4C7, opcode 0x268, u32 entry, zero clears; client reads server field.
- [x] B.04–B.07 Match ownership-first, dead/charmed precedence, same-entry early return and error codes 7/8/10/2/23/38/39 (5a64512); diagnostic fixtures updated (f95ba26).
- [ ] Verify build and execute diagnostics; audit required spell/honor rank metadata availability and zero mask semantics. Offline charm application currently excludes player targets; guard tested synthetically. Retained arrow/bullet type guard.
## C — Inventory synchronization
- [x] C.01–C.03 Four projectile consumption paths now emit ItemConsumed; dispatch silently refreshes inventory, destroys depleted ranged object and rebuilds compacted bag objects using pre-removal count. Diagnostic asserts event payload and absence of ItemGained.
- [ ] Verify packet-level stack updates and object removal, same-batch inventory changes, durability break, quest refresh and stats; execute diagnostics.
- [ ] B.08 Required spell/honor rank absent from ItemStats; historical projectile export audit found zero requirements, later migrations still unverified.
- [ ] Latest validation host compile passed (17 unchanged failures); Vita run cancelled before compile. Verify consumption changes in CI.
## D — Equipment transfers
- [ ] Audit swaps, drag/drop, selling, destruction, companion transfers/AutoGear, initialization, scripts and direct equipment writes.
## E — Attack resolution
- [ ] Verify final projectile damage, misses, triggered casts, exemptions, auto-repeat stop, durability break and nested execution.
## F — Save compatibility
- [ ] Verify versions 32–34, default counts, independent roster/companion state, depleted selection and temporary file cleanup.
## G — Regression tests
- [ ] Actual hostile target and ability casts, damage, auto-repeat, availability, arrows/bullets replenishment, synchronization, synthetic durability fixture, explicit skips and isolation.
## H — UI
- [ ] Four-pixel spacing, filtered selection, inspection, clear action, quantity and Vita layout.
## I — Converter/database
- [ ] Audit subsequent vMaNGOS migrations for projectile requirements; no converter change unless necessary.
## J — Completion
- [ ] Host/Vita builds, isolated .dbg ammotest, offline and multiplayer validation, save compatibility, device UI, PARITY_GAPS.md and tested release.

Baseline host log also contains unrelated-looking First Aid, fishing, resurrection and encounter failures; causality not established. Do not change production mechanics merely to make obsolete fixtures pass.

### C.04–C.09 follow-up
- [x] Client reads stack/durability fields and removes destroyed objects.
- [x] Same-batch reconstruction and quest refresh implemented (7334393, a6bd531).
- [x] Synthetic two-durability thrown fixture and quest completion reversal assertions added (a243966).
- [ ] Execute fixtures; durability must be enabled. Verify actual breaking attack damage and ability path.
- [ ] Packet-level tests and targeted partial-stack updates: current bag GUIDs depend on compact array indices; use value-only updates only when no structural inventory changes occurred in the batch. Retain conservative reconstruction until verified.
- [ ] Latest host/Vita build and diagnostic execution; prior host compiled with 17 unchanged failures, Vita cancelled.

### Targeted synchronization
- [x] Quantity-only consumption emits value updates; structural depletion and mixed ItemGained batches retain reconstruction (b1ff67e, 5fbb0d1).
- [x] Diagnostic distinguishes partial and structural consumption flags.
- [ ] Packet-level assertions, breaking-shot damage and mixed non-ItemGained mutation audit remain outstanding.
- [ ] Verify latest build; prior synthetic fixture commit compiled on host with 17 unchanged failures; Vita cancelled.

### Phase C packet verification
- [x] Host run 50018928475 compiled and passed all four new real-client ammunition packet assertions (cdbaac0); 17 baseline failures remain.
- [x] Controlled seeded normal versus breaking thrown shot fixture added (eb563cb).
- [ ] Execute breaking-shot fixture, verify Vita compilation and audit other mixed structural mutations before closing C.
