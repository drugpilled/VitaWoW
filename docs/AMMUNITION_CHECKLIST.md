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
- [x] Superseded by Phase C packet verification and subsequent mixed-mutation audit below.
- [ ] Verify latest build; prior synthetic fixture commit compiled on host with 17 unchanged failures; Vita cancelled.

### Phase C packet verification
- [x] Host run 50018928475 compiled and passed all four new real-client ammunition packet assertions (cdbaac0); 17 baseline failures remain.
- [x] Controlled seeded normal versus breaking thrown shot fixture added (eb563cb).
- [x] Breaking-shot fixture, mixed mutation audit and Vita compilation subsequently verified (see Phase C audit and b1266).

### Phase C audit (after 891cd07)
- [x] Host run 50020715427 (891cd07): fixture compiles; breaking-shot assertions pass ("breaking shot preserves damage (11 vs 11)", broken weapon stays equipped without ranged damage, "no arrows: Out of ammo"). The run's non-zero exit is the unrelated baseline spell failures (First Aid, fishing, resurrection, timed spawn spells, lockbox, Polarity Shift, Eternal Flame/Avatar, Tiger Thekal); no fixture defect found, so no fixture change.
- [x] Spell-driven ranged path audited (`World::executeSpell`, `E_WEAPON_DAMAGE`). It reads `st.rangedDmgMin/Max` after `takeAmmo`, but `takeAmmo` only spends durability on a thrown weapon (`maxStack <= 1`), and every thrown attack in the data (Throw 2764) is auto-repeat, so it goes through `rangedShot`, which snapshots the damage first. Multi-Shot/Arcane/Aimed need a bow, gun or crossbow, which lose no durability per shot. The breaking-weapon-zeroes-damage hazard is unreachable there; no code change, no fixture possible (a host probe with a thrown weapon fails the item-class check).
- [x] Mixed structural mutations audited in `OfflineSession::dispatchEvents`. The `0xEA` branch (lockbox/enchant) calls `resendBag(bagCount)` inline, which destroys and rebuilds every current slot object. A same-batch structural ammo depletion still gets the final `resendBag(max(before, now))` because `structuralConsumption` / a changed `bagCount` is tracked separately from `0xEA`, and that call destroys the trailing slots the earlier call missed. `ItemGained` sets `otherInventory`, which forces the same full resend. A quantity-only consumption after `0xEA` degrades to a redundant value update. No hazard found, so no new packet fixture.
- [x] Vita compilation: b1266 run 50206228331 passed; 891cd07 is an ancestor of the built tree. Phase C host packet and breaking-shot acceptance recorded above.
- [ ] Baseline spell failures (11-17 depending on the run) remain uninvestigated and are not caused by this work.

### Phases D–J audit (continued)
- [x] D Equipment transfers audited. Player paths all go through `equipFromBag` / `unequipToBag` / `destroyItem` / `swapWorn` (pairs 10/11, 12/13, 15/16 only, so slot 17 is never swapped), which carry `equipCount`; selling, bank, mail and auction operate on bag items only. **Bug found and fixed** in the companion paths: giving a thrown stack wore one item and `takeBagItem` deleted the whole stack, and unequip or displacement returned a count of 1. `companionGive` now wears the gift as its stack, `displace`, "take back" and "unequip to bag" return `equipCount`, and the count is reset when the slot empties (offline_companions.cpp, offline_server.cpp). Host fixture: "a thrown stack is worn whole by a companion" and "a replaced thrown stack is handed back whole". Heirloom and recruitment gear are always single items, so those paths are unchanged.
- [x] E Attack resolution: auto-repeat throws go through `rangedShot` (snapshot before `takeAmmo`, final-projectile removal after the hit, `stopAutoRepeat`); exempt spells skip `takeAmmo`; spell-driven shots need a bow/gun/crossbow and cannot break a thrown weapon (see Phase C audit).
- [x] F Save compatibility read-through: v33 `selectedAmmo`, v34 `equipCount` for roster and companions, `max(1, n)` on load, defaults of 1 for older saves, `roster[active]` refreshed from the live player before saving (offline_server.cpp:1069). The `.dbg ammotest` roster round trip covers a stack of 7 surviving a save. Not executed against real v32/v33 save files.
- [~] G Host fixtures cover: out of ammo, packet round trips for partial/depleted/replenished stacks, seeded normal vs breaking thrown shot, companion thrown stacks. Not covered: arrows/bullets for an actual hostile target through the full session for every class.
- [~] H The ammunition cell, count, "Clear ammo" and picker exist in `game_ui_tabs.cpp` (drawEquipment). Layout and touch targets are unverified on a device.
- [x] I Projectile `requiredspell` / `requiredhonorrank`: the repo's item data carries neither column. A GitHub code search of vmangos/core `sql/migrations` for those item_template columns found 18 migration files; none of them sets either column. The base dump (brotalnia/database, world_full_14_june_2021) was not downloaded (the workspace has ~280 MB free), so rows already in the base dump are covered only by the earlier export audit (zero requirements) and by vanilla being level-gated for all arrows and bullets. Converter unchanged.
- [~] J Vita build green (b1266); device UI and release testing remain.

### Quivers and ammo pouches (added after the Phase D–J audit)
- [x] Gap found: worn bags never applied their on-equip spell, and ranged haste auras (140 MOD_RANGED_HASTE, 141 MOD_RANGED_AMMO_HASTE) were never applied to the shot timer (`rangedShot` held a no-op placeholder). Quivers and ammo pouches in the data (e.g. 2101, 2663, 8218, 19320) carry aura 141 for +10–15 %.
- [x] Fix: `rangedHasteMult` in `UnitSpellState`, computed from auras 140/141 and applied to `nextRangedMs`; the passive loop applies `trigger == 1` spells of the four worn bags; `bagEquip` / `bagUnequip` recompute gear; a second quiver (33) or ammo pouch (42) is refused. Weapon speed, ammo damage and attack power still use the weapon's own delay. Rapid Fire and Quick Shots now speed the shots up too.
- [x] Host fixture: a worn quiver raises `rangedHasteMult` 1.00 → 1.10, a second quiver is refused, taking it off ends the haste.
- [ ] Device hasted shot rate remains unverified; character sheet question resolved in Coverage below.

### Coverage (Phase G) and character sheet
- [x] Host fixture per ammunition weapon against a hostile target: bow, crossbow and gun each spend exactly one of their own rounds, leave the other kind untouched, damage the target, and refuse to fire with only the wrong kind left ("Out of ammo"). Selecting the wrong kind is accepted, as in vMaNGOS; it is simply never loaded. Wands spend nothing (covered by `.dbg ammotest`); thrown weapons by the breaking-shot and stack fixtures.
- [x] Character sheet: nothing in the client shows ranged speed (the server sends only `UNIT_FIELD_BASEATTACKTIME`), so there is nothing to update; the shot rate itself is covered by the quiver fixture.

## Current acceptance — b1266
Phase C compilation gate satisfied. Historical host failures are not a current baseline. D–I audits and fixtures are recorded above; do not repeat them solely because earlier checklist entries remain open. Remaining: isolated device .dbg ammotest, UI and transfer checks, real older-save compatibility, offline/online acceptance and current full host baseline. No new gameplay tests run in this documentation audit.
