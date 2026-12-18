# VitaWoW master status — 2026-12-17

Audited production tree: bf3662e1994ed15deafc97749a201e32ad5e25d4 (b1266). Subsequent audit commits are documentation only. This is a reconciliation, not a fresh full gameplay test. Status: implemented = merged code; host verified = relevant automated test; device verified = reported physical test; pending = no acceptance evidence.

## Build acceptance
- [x] GlueUi desktop CI 50206228389.
- [x] Vita CI 50206228331; artifact 17186677845 (VitaWoW-b1266, 12861212 bytes).
- [ ] Current full host gameplay regression baseline; historical recruitment nine failures and intermittent encounter failures must be retested, not assumed current.

## P0 — player-facing stability
- [ ] Device retest bank bag slots (1249c6f9), companion cross-floor melee (7948f8f6; other attack paths still need audit), health/mana publication (6fcc47a7), indoor weather (9a0d9f1e).
- [ ] Reproduce quest kill credit, cooldown and flight-resume reports on current build; check logs before changing code.
- [ ] Verify old autosave crash and inventory unequip reports on current build.
- [ ] Verify pet imported spellbook (9321afd6), talents and persistence.
- [ ] Re-test Ironforge city map (34a2f18a), tram vendors (b6eae920), entrance animation (b72a98bf), map/transport integration (0fd78e73); remaining underwater material and exact transport timing.
- [ ] Verify companion class icons (640b2b29), gear/transmog, compass (90817af9, d5ddf8e0, b5fd6cd2), changelog touch and modal isolation.
- [ ] Verify revision warning on legacy/current data, map changes and input isolation; CI already passed.
- [ ] Run .dbg ammotest on device, verify transfers and quiver haste; reconcile historical ammo checklist.
- [x] Profession jobtest suites passed on Vita; trainer UI, tracking and zoning remain separate acceptance checks.

## P1 — Vanilla parity
Use PARITY_GAPS.md as the detailed source. Holiday, multiplayer-only and custom in-house exceptions remain as specified there. Do not count historical approximate rows as distinct bugs.
- [ ] Navigation meshes, chase/charge/fear, formation and grid timing.
- [ ] Remaining spell/AI target scripts, creature combat stats, durability, skills, hunter pet mechanics, mail and instance behavior; verify each against current code before porting.
- [ ] Remaining quest chains and encounter scripts; distinguish already merged tram quests and spawn/script commands from actual gaps.
- [ ] Taxi curves/path IDs, fishing position/zone, weather sounds, sky models and enemy stealth visibility.
- [ ] Full gameplay regression and device acceptance.

## P2 — rendering
- [ ] Character geometry: device Night Elf boot removal, human outfit diagnostic previews, HD animation compatibility.
- [ ] Lighting phase 4: reconvert map 0 and verify LLIT positions, tile lifecycle and map transition; renderer does not consume local lights yet (525b4cb3).
- [ ] Lighting phases 5–10: character/M2/regional lights, optimization, acceptance.
- [ ] Profile Booty Bay and cities, grass and movement stutter on device.

## P3 — custom systems
- [x] Regional recruitment Phase A host and compilation acceptance; physical acceptance remains.
- [ ] Approved mercenary dialogue integration only.
- [x] Historical branch feature inventory reconciled; outstanding implementation and verification listed in consolidated section below (no wholesale merge).
- [ ] Simulated economy and remaining companion command design.

## Branch ancestry snapshot
Compared against bf3662e1. Ahead counts are unique commits, not necessarily missing features (cherry-picks may duplicate code).
| Branch | Ahead | Behind |
|---|---:|---:|
| claude/project-thread-8v4i2g | 0 | 36 |
| claude/project-thread-68gahp | 0 | 66 |
| claude/project-thread-h8jnn6 | 0 | 33 |
| drugpilled-companion-equipment-overhaul | 0 | 382 |
| drugpilled-mining-profession-audit | 0 | 393 |
| fix/companion-cross-floor-aggro | 0 | 587 |
| codex/merc-party-management | 7 | 680 |
| codex/pseudoplayer-foundation | 3 | 689 |
| codex/pseudoplayer-test | 4 | 687 |
| codex/quest-companions | 47 | 658 |
| codex/single-player-parity | 49 | 814 |
| codex/vault-integration | 120 | 601 |
| codex/wilderness-encounters | 5 | 662 |
| dbg-b6 | 1 | 966 |

dbg-elf and plugin-build have no common ancestor reported by GitHub; builds and builds-converter are distribution branches, not integration candidates. No branch deletion or merge performed.

## Release gate
- [ ] Stable full regression suite and numbered device build, hardware acceptance, save and converter compatibility.
- [ ] Reconcile specialist documents as evidence arrives. Do not claim a source-level fix is physically verified.

## Companion and branch source reconciliation (2026-12-17)
- Main has Casual/Hardcore recruitment gear, heirloom masks/reserve and instance metadata, persistent slot locks, temporary unequip locks, gift displacement and level rescaling (offline_core.hpp, offline_companions.cpp, offline_server.cpp). Lock commit 3294ac97 is merged. Physical UI and exact stat reduction acceptance remain unverified.
- codex/pseudoplayer-foundation: unique server changes include mercenary hire/order dialogue helpers; those named helpers are absent on main. Dialogue remains pending, not evidence of a working pseudoplayer system.
- codex/pseudoplayer-test: branch docs/PSEUDOPLAYERS.md describes transient settlement actors, faction hostility, merchant/inn wandering and hostile group combat. pseudoplayerThink declaration and corresponding named machinery are absent from inspected main bot/world/core/server files. No evidence of this implementation on main; wilderness and economy are follow-up even on that branch.
- codex/quest-companions: branch has QuestCompanionDef, addQuestCompanions, companionReward, recruit/invite/sync functions and persistent 36-entry roster. These named structures and save roster are absent from inspected main equivalents (main save v34 versus branch v28). Existing generic companions, equipment and locks overlap conceptually, but are not named quest recruitment. Do not merge old save/UI code wholesale. Four quest-companion search hits 5eb4c7c1, 81710236, 1698e75a, 7a7c331e are ancestors of main; their presence alone does not establish current feature availability.
- Geometry: f279703 and 17f7ca9a merged; group 9 selector verified in current source. Device Night Elf acceptance and human outfit previews pending.
- Professions: 17 reported device suites passed; current jobtest source retained. Remaining trainer/tracking/mount UI and fishing approximations are separate acceptance items.
This is a targeted source comparison, not an exhaustive semantic diff of all branch files. No tests run, no code changes or branch merges.

## Quest/raid reconciliation
See QUEST_ENCOUNTER_AUDIT.md. Gerenzo, Triage, Stormwind scene, Ysida, Dreadsteed, Grubbis, Avatar, Thekal and major raid handlers are present. Remaining pack inclusion and encounter-specific acceptance are not blanket missing scripts. Historical nine regression failures were addressed by merged 168a2e6; associated Vita and isolated host workflows passed, but full-suite success not established. Current full baseline remains open.

## Subsequent binary pack and engine verification
See ENGINE_PARITY_AUDIT.md. Current committed QST3 contains 4123 quest definitions; 6402/6403, Anthion's Parting Words (16), Saving the Best for Last (16), Corrupted Sabers and both Body and Heart variants are present. Chain/script acceptance remains separate. Freedom for All Creatures and A Pawn on the Eternal Board have no title match. Complete exclusion report unavailable. AI target types 12/13/14/29 and expanded aura interrupts implemented; remaining engine parity candidates narrowed in the new audit. No gameplay changes or tests.

## Historical branch reconciliation — consolidated (2026-12-17)
Targeted feature inventory complete; close the recurring branch-review task, not runtime acceptance or exhaustive commit equivalence. Historical source and detailed parity findings remain in PARITY_GAPS.md and git history. No wholesale merges.

### Outstanding implementation and verification
- [ ] Inhabit-aware navigation: INHB export/reader/validation and old-pack defaults; ground/water/air eligibility, CAN_SWIM, slope/liquid restrictions, shoreline and vertical routes. Preserve current path budget/backoff, step multiplier and tram handling. Include NPC 3D spline endpoints/flying flags, swim unit flag/client animation and historical navigation/animation fixtures. Full navmesh is separate.
- [ ] Actor obstacle routing: pets, controlled PvP actors, script/home and companion movement; reuse current moveAround/chase infrastructure, test visible-but-blocked targets and preserve performance.
- [ ] Aggro override: existing aggroOverride is used in offline_world.cpp fallback but attackDistance in offline_creature_ai.cpp uses template detection only. Verify override semantics across both paths (including zero/default); restore adapted historical fixture. Source discrepancy, not runtime-confirmed regression.
- [ ] Invisible trigger coverage: SPWH export/load/hide retained; test threshold >1000 became >200. Compare actual pack counts and required script targets before changing threshold.
- [ ] Mercenary contracts: decide fixed-level discounted local hires, death/dismissal lifecycle, persistent paid raid reserve and race-specific dialogue separately from existing regional recruitment, gear and leveling.
- [ ] Wilderness/pseudoplayer director: transient actors, faction/contested ownership, group combat, lifecycle, reward isolation and road bounties; one shared task across wilderness and vault branches.
- [ ] Named quest companions: roster, persistent reserve, inn socialization, revival/charm and dialogue; 108 authored quests disabled even on historical branch, validate placements and existing quest conflicts before enabling.

### Superseded or already implemented
- Mercenary basic recruitment, Basics I–IV, party management, regional eligibility, gear, temporary raid allies; do not restore blank gear or vault 20-player cap. Main save v34 differs from vault v33; no migration transplant.
- Guardian summon count and special cases, group script execution, spawn loading, entry replacement, death/despawn events and dynamic group membership; old holiday exclusions obsolete.
- Legacy companion trade deliberately declined (0x116); replacement gear protocol 0x7FF0/0x7FF1 and metadata-bearing gift fixture present. Historical explicit race hires conflict with regional rules.
- Shared display IDs, vendor stock, taxi express, transport-relative movement, mail read expiry and newer bank dispatch supersede older implementations. Exporter retains historical tag list and adds new sections including VND2/GEVT; INHB is the identified missing section.
- Skinning, reputation, boss swap, Eternal Flame and Thekal fixtures updated on main. Auction bot already stocks/buys auctions; pseudoplayer economy separate.

Scope limitation: targeted source comparisons only, no tests or pack regeneration. Unexamined individual packet/schema differences are not certified equivalent; resolve if encountered in feature acceptance rather than repeating broad branch inventory.
