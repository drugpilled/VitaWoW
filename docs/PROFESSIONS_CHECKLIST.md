# Profession and job systems audit

Status words: **Outstanding** (not inspected), **Confirmed defect**, **Source verified** (read, not run),
**Patched** (fix committed), **Regression verified** (host test passes), **Device verified**, **Complete**.
Nothing here is Device verified yet.

Host suites: `ONLY_PROF=1`, `ONLY_RIDING=1`, `ONLY_AURAS=1`, `ONLY_TRAM=1` of `net/tests/offline_spells_test.cpp`
against `data/offline_ek.w3do` (see `.github/workflows/host-regression.yml`). On device: `.dbg jobtest mining`,
`.dbg jobtest riding` (docs/DEBUG.md).

## State on 2026-12-17

| Suite | Result |
|---|---|
| ONLY_RIDING | 455 ok, 0 failed |
| ONLY_AURAS | 134 ok, 0 failed (includes the 37-passive aura saturation regression, 0e50890) |
| ONLY_TRAM | 42 ok, 0 failed |
| ONLY_PROF | 9 failed, none in professions (mana drink, timed/template spawn spells, a door, Eternal Flame event, Tiger Thekal) |
| Mining diagnostic (inside ONLY_PROF, same code as `.dbg jobtest mining`) | 344 passed, 0 failed, live character unchanged |

ONLY_PROF had failed in every CI run before 0fa497e. Six of its failures were professions (First Aid, fishing) and
came from the test leaving a full backpack; fixed in 0fa497e.

## Commits in this pass

| Commit | Change |
|---|---|
| 0fa497e | Profession suite starts First Aid / fishing from empty bags; spell focus is checked before reagents (vMaNGOS `Spell::CheckItems` order) |
| 496c695 | Crafting on a full pack: refused before reagents are taken, only what fits is made, skill-up only when an item is made, "Inventory is full" shown. Journeyman Riding refusal names the missing Apprentice rank |

## Mining rank data (exported pack, runtime)

| Rank | Teaching spell | Learned spell | Cost | Level | Required skill | Prerequisite | Cap |
|---|---|---|---:|---:|---|---|---:|
| Apprentice | 2581 | 2575 | 10c | 0 (spell level) | none | none | 75 |
| Journeyman | 2582 | 2576 | 5s | 10 | Mining 50 | Apprentice (runtime rank-step rule) | 150 |
| Expert | 3568 | 3564 | 45s | 20 | Mining 125 | Journeyman | 225 |
| Artisan | 10249 | 10248 | 5g | 35 | Mining 200 | Expert | 300 |

Each learned spell is `OPEN_LOCK` (lock type 3) plus `SKILL` 186 with step 1..4. The rank spells are not in
`spell_chain`; the previous-rank rule is `professionRankPrereqMet` (9c962de). Find Minerals (2580), Smelting (2656)
and Smelt Copper (2657) are automatic skill rewards granted with every rank; Smelt Tin (3304) needs separate
training (jobtest checks both).

## Mining (M01-M14)

- M01 trainers / acquisition: **Regression verified** for rank purchases, refused purchases with no charge, level,
  skill, prerequisite rank, two-profession limit, duplicate purchase, reputation discounts, dependency order
  (commits 1446a65..48fac89, 9c962de). Trainer locations and faction eligibility: Outstanding.
- M02 trainer interface: rejection messages **Patched**. Showing requirements in the list and inspecting red entries:
  Outstanding (needs client work and a Vita check).
- M03 ranks: **Regression verified** (table above, jobtest rank checks).
- M04 Mining Pick: equipped and carried **Regression verified**; missing-pick refusal **Regression verified**.
- M05 Find Minerals: tracking mask and one-tracker rule **Regression verified**; minimap, death, zoning: Outstanding.
- M06 deposits: templates, lock metadata and opens ranges **Regression verified** (jobtest, every Copper Vein).
- M07 interaction: skill refusal **Regression verified**; interruption, line of sight: Outstanding.
- M08 multiple extractions: **Patched** (43815f6) and **Regression verified**; one skill-up per vein.
- M09 loot: full-pack loot stays in the window (`takeLoot`, batch K) **Source verified**; partial loot: Outstanding.
- M10 skill gains: thresholds not yet compared with vMaNGOS: Outstanding.
- M11 smelting: forge, reagents, refused smelt keeps ore **Regression verified**. Full-pack crafting
  **Confirmed defect -> Patched -> Regression verified** (496c695). Dark Iron: Outstanding.
- M12 interface: Outstanding (device).
- M13 persistence: skill, rank, spells, bars, smelted item across save **Regression verified**. Unlearning: Outstanding.
- M14 acceptance on Vita: Outstanding.

## Riding (R01-R04, issue #13, closed by the owner)

- R01 aura capacity: **Regression verified** (ONLY_AURAS). Vita memory impact: Outstanding.
- R02 indoor mount classification: compiled and unit-tested; open streets, courtyards, Undercity, caves on device:
  Outstanding.
- R03 Riding skill: Vanilla 1.12.1 unified Riding (skill 762). Apprentice 33389 -> 33388, level 40, 90g;
  Journeyman 33392 -> 33391, level 60, 900g, `spell_chain` prev 33388. Class mounts (Paladin 13819 / 23214,
  Warlock 5784 / 23161) need no Riding and do not grant it, as in vMaNGOS. So a Paladin with Summon Warhorse must buy
  Apprentice before Journeyman. **Regression verified** for all eight races, including the refusal with no charge and
  the named reason (496c695). Trained skill initialises at the rank cap and older saves recover it (0649075, 85269f3).
- R04 `.dbg jobtest riding`: exists (6e8e447 onward). Device run: Outstanding.

## Shared crafting notes

- `checkTradeCast` E_CREATE_ITEM uses `roomFor()` with the effect's minimum count; `createItemEffect` clamps to the
  stack and to what fits. Applies to every CREATE_ITEM spell (bandages, smelting, cooking, conjured items).
- Spell focus (forge, anvil, fire) is checked before reagents.
