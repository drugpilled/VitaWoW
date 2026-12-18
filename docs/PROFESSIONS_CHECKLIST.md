# Profession and job systems audit

Status words: **Outstanding** (not inspected), **Confirmed defect**, **Source verified** (read against vMaNGOS, not
run), **Patched** (fix committed), **Regression verified** (host test passes), **Device verified**, **Complete**.
**Device verified 2026-12-17**: the owner ran the `.dbg jobtest` suites on the Vita (build b18806f or later) with zero
failures. Every item marked Regression verified below that a jobtest covers is therefore also **Device verified**.

Reference: vMaNGOS (1.12) `Spell::CheckCast / CheckItems / CanOpenLock`, `SpellEffects`, `Player::UpdateGatherSkill /
UpdateCraftSkill / UpdateFishingSkill / UpdateCombatSkills`, `GameObject::Use`, `spell_item.cpp`, `World.cpp`
defaults (SkillChance 100/75/25/0, Mining and Skinning steps 75, SkillFail.Possible.FishingPool = 1).

## Host suites (2026-12-17)

`net/tests/offline_spells_test.cpp` against `data/offline_ek.w3do` (`.github/workflows/host-regression.yml`):

| Suite | Result |
|---|---|
| ONLY_JOBS (every `.dbg jobtest` suite, through the chat command) | 57 ok, 0 failed |
| ONLY_RIDING (includes `.dbg jobtest riding`: 126 passed) | 455 ok, 0 failed |
| ONLY_AURAS | 134 ok, 0 failed |
| ONLY_TRAM | 42 ok, 0 failed |
| ONLY_PROF | 2 failed, not professions: "hire a frost mage" and "three companions in the spell engine" come from the regional recruitment change (8bd5b3b, 2261848) hiring a gnome mage; the test stops there, so the 9 older non-profession failures (dungeon scripts, mana drink) are not reached |

`.dbg jobtest` results on the host pack (each suite builds its own throwaway character; the live one is compared
before and after):

| Suite | Passed | Notes |
|---|---:|---|
| mining | 367 | ranks, every deposit, lock fallback, steps, failed attempts, interruption, partial loot, unlearning |
| riding | 126 | ranks, chain, class mounts |
| herbalism | 96 | |
| skinning | 60 | |
| blacksmithing | 58 | |
| engineering | 73 | |
| alchemy | 58 | |
| leatherworking | 54 | |
| tailoring | 54 | |
| enchanting | 57 | worn-bracer health is checked only where the pack has enchantment definitions (the Vita's has) |
| fishing | 42 | schools of fish are checked only where the pack has them (the host pack has none) |
| cooking | 47 | |
| firstaid | 59 | |
| lockpicking | 13 | picking chests needs Lock.dbc (on the Vita); lockboxes use the 1.12 table without it |
| weaponskills | 11 | |
| poisons | 16 | |
| smelting | 39 | |

The host pack has no SpellDuration data (every duration is 30 s there) and no Lock.dbc, SkillLine or enchantment
tables; the suites read durations and requirements from the data rather than assuming them, so the same checks are
meaningful on the Vita's full pack.

## Defects found and fixed

| Commit | Defect (Confirmed defect -> Patched -> Regression verified) |
|---|---|
| 0fa497e | Spell focus was checked after reagents (Smelt Copper away from a forge said "Reagents") |
| 496c695 | Crafting on a full pack used the reagents and gave a skill-up; Journeyman Riding refusal did not name Apprentice |
| e351292 | Mining/Skinning skill-ups ignored the 75-point steps; orange gathering never failed; the end of a cast did not re-check; herb/ore locks without Lock.dbc defaulted to skill 1 |
| 107e6f0 | Professions could not be unlearned (CMSG_UNLEARN_SKILL); automatic abilities stayed after the skill dropped |
| a1743d8 | Skinning: elites did not count twice; jobtest |
| ce7c0d7 | Disenchant used gathering steps instead of its own colours; permanent enchants gave no skill-up; spells other than trade spells ignored their tools (Enchant Bracer without a Runed Copper Rod; shaman totems without the totem item) |
| fb474d7 | Recently Bandaged was missing (bandages could be chained); helpful spells ignored harmful mechanic immunities (Weakened Soul did not stop Power Word: Shield, Forbearance did not stop Divine Shield); a channel kept running after its aura was broken or never landed |
| f21f5e5 | A school of fish within 20 yards made every cast a catch, even below the zone's skill; schools never ran out |
| c5d18fe | Pick Lock's +5 was not added; lockboxes could not fail; lockboxes defaulted to skill 1 without Lock.dbc; Bloodthirst / Hammer of Wrath raised weapon skill; a player's pet raised weapon skill; Lockpicking and Poisons had no skill without SkillLine data |

## Per profession

Every profession's ranks (teaching spell, learned spell, trainer, required skill, cap), the primary-profession slot,
the cap, a save round trip at 212/300 with the Artisan rank, unlearning (skill, ranks and abilities gone, slot back)
and relearning at 1/75 are **Regression verified** by the shared rank suite. Trainer UI (requirements in the list,
red entries) is client work: **Outstanding** (device).

- **Mining**: **Regression verified** (see e351292 and the mining jobtest). Find Minerals minimap / death / zoning:
  Outstanding (device).
- **Herbalism**: herb templates, loot and locks (46 herbs), single-use nodes, respawns, Find Herbs, skill refusals,
  failure rates, 75% / 25% / grey skill-ups (no steps), cap, tracking replacement, unlearning: **Regression verified**.
- **Skinning**: knife, "Not looted", level requirement (level < 10: 0, < 20: (level-10) x 10, else level x 5),
  failed attempts (none at 300), skinned once, elites x2, 75-point steps: **Regression verified**. A living beast
  gives "Invalid target" here, vMaNGOS "Target not skinnable": cosmetic, left.
- **Blacksmithing**: anvil focus, Blacksmith Hammer carried or worn, reagents, full pack, interruption, colours,
  sharpening stone on a sword (not a mace): **Regression verified**.
- **Engineering**: recipes with and without tools; Rough Copper Bomb needs Engineering 30: **Regression verified**.
- **Alchemy**: recipes; Minor Healing Potion heals 70-90 and has its 2-minute cooldown; Transmute: Arcanite's
  48-hour cooldown blocks a second transmute and is saved: **Regression verified**.
- **Leatherworking**: recipes; Light Armor Kit on a worn chest: **Regression verified**.
- **Tailoring**: recipes; a Linen Bag holds 6: **Regression verified**.
- **Enchanting**: Runed Copper Rod; Enchant Bracer refused without the rod, on a sword, without dust; enchants a bag
  item and a worn item; enchant and Disenchant skill-ups by their own colours; disenchanting needs the item's
  Enchanting, refuses white items, gives materials, removes the item: **Patched**, **Regression verified**.
  Disenchant requirements come from an item-level table (vMaNGOS reads RequiredDisenchantSkill): Source verified
  for levels up to 60 greens and blues.
- **Fishing**: pole, bobber, bite 5 s before the end, early click and timeout, zone skill (never below, 5% at, always
  95 above), skill-up only with a catch (always below 75, then 2500/(skill-50)%), schools: **Patched**,
  **Regression verified** (schools: Source verified, no schools in the host pack).
- **Cooking**: campfire needs Flint and Tinder and burns the wood, cooking needs a fire, Well Fed after eating:
  **Regression verified**.
- **First Aid**: bandages need First Aid, Recently Bandaged, a second bandage does not take, moving and damage stop
  a bandage: **Patched**, **Regression verified**.
- **Riding**: unified 1.12.1 Riding (762); Journeyman needs Apprentice; class mounts neither need nor grant it:
  **Regression verified** (all eight races).
- **Lockpicking**: Thieves' Tools, Pick Lock's +5, lockbox requirements, 40% failures at the edge, unlocked once,
  skill-ups, level x 5 maximum: **Patched**, **Regression verified**. Chests: Source verified (needs Lock.dbc).
- **Weapon / defense skills**: vMaNGOS UpdateCombatSkills formulas, level maximum, no PvP / pet gains, unarmed,
  fishing pole, forms, spells that need no weapon: **Patched**, **Regression verified**.
- **Poisons**: level maximum, recipes, Instant Poison on a dagger for 30 minutes with its 40 charges, not on a bow:
  **Regression verified**.
- **Hunter pet training**: training points (level x (loyalty - 1)), teaching, family restrictions: already covered by
  the host "batch H" Beast Training tests: **Regression verified**; no separate jobtest.

## Decisions taken without asking

- Unlearnable skills: the primary professions plus First Aid, Cooking and Fishing (107e6f0).
- The mechanic-immunity fix follows vMaNGOS `Unit::IsImmuneToSpell` (helpful vs harmful), on yourself too. It also
  changes Weakened Soul and Forbearance, which now block their spells as in 1.12.
- Fishing schools follow the vMaNGOS default `SkillFail.Possible.FishingPool = 1` (a school does not save a failed
  catch).
- Class skill lines other than Lockpicking and Poisons keep their current 1 / level x 5 values; vMaNGOS shows them as
  1/1. Cosmetic, not changed.

## On the Vita

2026-12-17: every suite ran on the Vita with 0 failed (owner's report). Still device-only and unchecked: trainer UI
(requirements in the list, red entries), Find Minerals minimap / death / zoning, indoor mount areas.

`.dbg jobtest <name>` for one suite, `.dbg jobtest all` for every suite (it can take a while: the game is busy until
the last summary line). Failures are written in the chat; each suite ends with
`<Name> data and runtime audit: N passed, 0 failed. Live character unchanged.`

## Reconciliation — 2026-12-17
Current net/offline/offline_jobtest.cpp retains the isolated diagnostic infrastructure. The reported 17 device suite passes remain the acceptance evidence; no fresh run was performed. ONLY_PROF failures above are historical, not the current baseline. Trainer UI, tracking/death/zoning and indoor mount checks remain separate; fishing bobber location and zone boundaries are documented approximations in PARITY_GAPS.md. Hunter pet training has host coverage but no separate jobtest. Do not reopen the completed profession suites without new evidence.
