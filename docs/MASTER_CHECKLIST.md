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
- [ ] Review pseudoplayer, wilderness and quest companion branch changes against current source; selectively port missing functionality, no wholesale merge.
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

## Remaining branch reconciliation — 2026-12-17
Compared current main against the four historical branches (ahead/behind at inspection: merc-party-management 7/699; wilderness-encounters 5/681; single-player-parity 49/833; vault-integration 120/620). Counts are ancestry, not feature counts. No merges recommended.

| Branch | Current overlap / superseded work | Unintegrated or unresolved |
|---|---|---|
| codex/merc-party-management | Main has innkeeper paid hires, Basics I–IV slot progression, per-character Party Management, regional races, gear and leveling; temporary raid allies already exist. Old blank/cosmetic gear and fixed-level contract behavior conflict with main's current Casual/Hardcore equipment and leveling. | Distinct fixed-level discounted local contracts, permanent death/contract lifecycle and paid persistent raid reserve are branch designs, not established on main. Race-specific event dialogue header absent on main. Reconcile intended rules before porting. |
| codex/wilderness-encounters | Main companion profiles, combat and faction infrastructure are reusable, not an encounter director. | Transient lone/party/skirmish actors, contested-area ownership gating, encounter lifecycle and reward attribution remain unintegrated based on inspected bot/world/core sources. Branch rates and distance thresholds provisional; deterministic tests outstanding. |
| codex/single-player-parity | 27 of 29 branch done rows are verbatim in current PARITY_GAPS.md; other two (LOS and bank) have changed descriptions. Current quest/raid audit confirms substantial runtime overlap. | No blanket missing feature inferred from 49 commits. Remaining semantic differences require per-handler comparison, especially creature AI, DB scripts, pet and PvP behavior. Documentation overlap alone is not source equivalence. |
| codex/vault-integration | Main independently has gear bags, heirloom reserves, locks, party management, regional recruitment, temporary raid allies and auction bot. Old save/UI/packet implementations are not drop-in replacements. | Named 36-recruit roster, persistent reserve and inn socialization, named-recruit revival/charm, generated dialogue, pseudoplayer reward isolation and road bounties remain branch-only candidates. Main lacks offline_quest_chains.cpp and offline_mercenary_dialogue.hpp. The 108 authored quests are disabled even on the branch; objective-free recruitment is temporary, not finished quest chains. |

### Decisions / obsolete work
- Main raidSize defaults to 40 and respects map playerLimit (offline_options.hpp, offline_raid.cpp); vault's 20 cap and refund migration conflict with current 40-cap direction. Do not port them as fixes.
- Main save v34 and vault v33 use different version meanings. Do not transplant save structs or migrations by version number.
- Main auction bot already stocks and buys auctions; a pseudoplayer-driven economy is a separate feature, not a missing basic AH simulation.
- Preserve branch design archives and dialogue banks as reference. Validate actual map placements and quest conflicts before enabling authored recruitment chains.
- This is a targeted branch file inventory, branch design review and current-source comparison, not a complete semantic diff of every unique commit. Exact remaining parity deltas and detailed contract/packet equivalence remain open. No tests executed.

### Follow-up source verification (main 20875d4)
- Ancestry refreshed: merc-party-management 7/699, wilderness-encounters 5/681, single-player-parity 49/833, vault-integration 120/620. Do not use these counts as outstanding feature counts.
- [x] Mercenary overlap confirmed: offline_server.cpp hireCompanion/dismissCompanion and Basics I–IV; offline_companions.cpp companionGenerateStart, companionRescaleHeirlooms and gift handling; offline_raid.cpp raidSizeFor and temporary raid ally generation. Main hires at player level. Historical fixed-level discounted contracts and paid persistent raid reserves are not equivalent to these implementations. Keep contract lifecycle and dialogue as separate design/implementation tasks; do not replace current gear progression wholesale.
- [ ] Wilderness/pseudoplayer director, actor lifecycle, contested ownership, group combat and reward isolation: retain one shared task across wilderness and vault branches. Named machinery absent in inspected main bot/world/core/server files. Historical encounter rates are provisional, not acceptance criteria; deterministic tests remain outstanding.
- [ ] Vault named roster, reserve assignment, inn socialization, revival/charm and dialogue: retain as separate from generic companion gear and party management. The 108 authored quests are disabled on the branch itself; map/quest conflict review precedes enabling them.
- [x] Single-player parity targeted normalization: trimmed nonblank lines, ignored CRLF; compared branch lines against main. offline_pvp.cpp has 2 distinct branch lines absent on main (movement calls); offline_pets.cpp has 4 (3 movement calls and summon loop); offline_db_scripts.cpp has 1 (obsolete hardcoded false holiday/event conditions); offline_creature_ai.cpp has 179. This is a line-membership check, not semantic equivalence or exhaustive diff.
- [x] Creature AI overlap verified: START_SCRIPT_ON_GROUP (90), LOAD_CREATURE_SPAWN (91), UPDATE_ENTRY (27), group-member death and summoned-unit death handlers exist on main. Main uses groupLeaderOf/groupMembersOf and supports JOIN/LEAVE_CREATURE_GROUP (78/79); do not transplant the older static group scan. Main also handles summoned-unit despawn.
- [ ] Remaining parity comparison: verify moveEntityPath versus current moveToward/chase routing for pets and PvP; compare summon loop behavior (including count and special cases), remaining creature AI deltas and other changed files. No blanket claim of parity or missing functionality. No tests executed; this follow-up is documentation only.

### Single-player parity follow-up — movement and data
- [x] Guardian summon count: main retains min(count, 5) and adds special summon handling; no branch port needed (offline_pets.cpp 330–345).
- [ ] Inhabit-aware navigation: historical INHB export/sample validation/reader and ground-water-air capability lookup absent on main. Restore capability-aware routing, swim depth/shoreline, vertical flight and slope/liquid checks as one coordinated task; retain main's timed path budget, retry backoff, step multiplier and tram handling. Not a full navmesh.
- [ ] Pet/charmed-unit movement: historical moveEntityPath calls replaced by direct moveToward on main; obstacle detour coverage missing at those call sites. Verify with fixtures before calling it a regression.
- [x] Server overlap examples: nativeDisplayOf, vendor stock, taxi express dispatch and event-buffer reserve exist on main; historical simpler versions are not port candidates.
- [ ] Remaining exhaustive semantic comparison: other server handlers, exporter schema/quest differences and remaining creature AI lines not individually resolved. See PARITY_GAPS.md follow-up. No runtime tests executed.

### Historical parity follow-up — publication and regression fixtures (2026-12-17)
- Confirmed missing: ordinary NPC movement publication in offline_server.cpp sendMovementToClient uses run spline 0x100 and constant endpoint Z; branch uses moveZValid, bounded 3D endpoint and flying spline bit 0x200. Preserve main's interpolated spline continuity and controlSent_ exclusion; player taxi flight is already separate and implemented.
- Confirmed missing: net/objects.hpp UseSwimAnimation (0x8000), unit_state.cpp consumption of that unit flag, and creature_view.cpp airborne flight selection. Main handles movement-flag swimming and existing flight animations, not the historical NPC flag path. Branch login.cpp wires streamerSlopeMove; main needs equivalent terrain query integration.
- INHB validator absent on main: branch checks mask bits, unknown creature IDs, duplicate entries and malformed/trailing bytes. Restore validation alongside export/reader, including old-pack fallback fixture (mask 3); no new data section in isolation.
- Restore/adapt historical net/tests/offline_spells_test.cpp navigation fixtures: deep water and magma avoidance, CAN_SWIM gating, shoreline stopping, flight/underwater obstacle detours and vertical target pursuit, mixed ground/air mode switching, slope/ridge routing, floor height, LOS-visible movement obstruction, script/home and companion detours. Main has ground snapping and moveAround for home/flee; those are partial overlap, not missing wholesale. Add packet-level endpoint/flag assertions and adapt game/tests/anim_test.cpp swim flag and airborne flight assertions. Retain current path budget and smoothing.
- Superseded fixture examples verified in main: skinning interaction/loot, reputation (racial bonus), boss swap timing, Eternal Flame and Thekal assertions. Invisible trigger threshold changed from >1000 to >200; pack coverage needs verification, not a confirmed regression. Per-spawn aggro override and changed companion/trade assertions require separate semantic review.
- Audit disposition: navigation/data/publication/animation/test gaps consolidated into the existing inhabit-aware navigation and actor routing work items. No runtime regression established. Remaining non-navigation server-handler and exporter-schema deltas and unrelated fixture changes have not been exhaustively classified; do not mark the entire historical branch audit complete yet.
