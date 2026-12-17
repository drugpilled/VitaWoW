# Ammunition and thrown weapons — issue #18

## A — Source and diagnostic correctness
- [x] A.01 Baseline 97f15e3 Vita and host compile passed (runs 49999287983, 49999288110).
- [x] A.02 Identify ranged regression fixture missing explicit selection; corrected in 143294b.
- [ ] A.03 Confirm ranged regression recovery and investigate remaining profession/other failures (21 baseline failures, four ranged assertions).
- [x] A.04 Verify setSkills format in offline_talents.cpp: {id, value | max << 16}; WorldData::item lazily indexes items.
- [x] A.05 Dwarf hunter and weapon skill initialization corrected in f0b9b30.
- [ ] A.06 Verify post-fix host/Vita compilation and diagnostic execution; check all declarations and fixture setup.

## B — Multiplayer protocol
- [ ] Verify PLAYER_AMMO_ID, CMSG_SET_AMMO, payload, clear semantics, error codes and server authority against vMaNGOS.
## C — Inventory synchronization
- [ ] Audit ItemGained misuse; dedicated consumption event, stack updates, final object destruction, equipment GUID/visible fields, stats, save and no loot notifications.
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
