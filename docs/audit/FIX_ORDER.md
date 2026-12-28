# VitaWoW parity audit 2 — fix order (sweep 7 verification)

Sheet only. No fixes, PRs or comments. Audited tree `bc890942` (#343).
Source rows: `parity_audit_2.csv` (**859 rows** after sweep 7: proven defect
374, inferred 231, device-only unknown 37, parity ok 217; **P1 19, P2 277,
P3 563**). Detail: `areas/29–32`, fragments `frag-sweep7-*.csv`.

## What sweep 7 changed

Every P1 (35) and every P2 (285) was re-proved from scratch against the
code, adversarially. **1 false positive killed** (7.01 auth — exact, the
only deviation is the accepted WW-U18 PIN/authenticator refusal).
**26 duplicates merged** (25 from duplicate analysis + M-43→M-41), merged-from
ids recorded in the kept row's evidence; 885 → 859 rows.
**16 P1s downgraded to P2** on calibration (P1 = normal-play major breakage,
data/install loss, persistent security effect, or memory corruption from a
corrupt local pack; hostile-server-only DoS, process-only, conditional and
unmeasured-perf rows are P2): M-38, A6-02, PF-01, PF-02, W-1, W-2, S5-C15,
S5-D02, S6-A01, S6-A04, S6-A05, S6-A08, S6-A09, S6-A18, S6-B01, S6-B04.
**14 P2s downgraded to P3** (deliberate design, cosmetic, or already fixed
in shipped pack: OW-08, OW-20, OW-36, C-22, M-04, K5, F6, WW-M03, S5-A16,
S5-D24, PF-36, W-8, WW-U30, and PF-33 which also merged away).
**11 rows re-graded inferred → proven** (C-04, C-09, C-12, C-15, C-19,
OW-46, S6-D17, 7.26, 7.31, S3-A11, S3-A12); PF-02 proven → inferred.
Sub-claim corrections are appended to S3-C05, M-13, S6-C12, F16, S4-C22.

Remaining **19 P1s**: C-01, C-02, C-03, M-13, M-14, M-54, M-56, A6-01, A6-05, A6-18, 7.56, S3-B01, S3-C05, S4-A01, S4-C01, S4-C02, S5-C14, S6-C01, S6-C02.

## How to use the groups

45 groups (G01–G45) cover the pre-verification P1+P2 set exactly once;
merged-away ids stay listed in their group for auditability, and downgraded
rows keep their group (severity in group headers is pre-calibration).
One group = one PR unless it says expect several. Order rationale:
data-loss/security/freeze first, then mechanics hit every session, then
missing systems/UI/converter correctness, then performance/polish/process.
**Reconvert-yes groups — batch to avoid re-baking twice:** G14 liquids,
G24 (F2 only), G25 baked anim ids, G26 deferred seat/blend, G30 (UI-46
keyboard), G36 PVS/terrain/horizon. P1/P2 rows flagged reconvert-if-fixed:
K2, K3, V3, F2, F16, F34, F38, UI-46, S5-C02, S5-C03, S5-C05, S5-C09, S5-C11, S5-C13, S5-C14, S5-C15, S5-C16, S5-C20, S5-C22.

## Device-test list (P1/P2 rows needing Vita/game-data proof)

- C-28 (P2, combat) Hunter pet family abilities
- OW-09 (P2, offline world) Quests: epic/class chains
- OW-18 (P2, offline world) Chromaggus / Jin'do
- OW-23 (P2, offline world) Companions: roles/AI
- M-19 (P2, movement) Swim into unknown bottom
- M-38 (P2, movement) Floor collision support vs blocking; stages 2c/3a/3b
- M-41 (P2, movement) Step-up height
- M-44 (P2, movement) Caves / interiors / under-terrain
- M-47 (P2, movement) Elevators / lifts
- M-48 (P2, movement) Boats / zeppelins
- M-49 (P2, movement) Deeprun Tram
- M-72 (P2, movement) Terrain hole / tunnel mouths
- M-73 (P2, movement) Instance dummy terrain fall
- K2 (P2, animation) Mount seat
- V3 (P2, animation) Ancient Protector variation pick #183
- F28 (P2, animation) Fishing
- F34 (P2, animation) Shapeshift forms (bear/cat/travel/aquatic/ghost wolf/moonkin)
- F38 (P2, animation) Boss/scripted animations
- UI-40 (P2, UI/languages) Enlarged windows scope
- UI-41 (P2, UI/languages) Dark mode
- A6-14 (P2, converter/install) install detection
- A6-19 (P2, converter/install) saves atomicity
- A6-21 (P2, converter/install) saves error surfacing
- A6-29 (P2, converter/install) Vita/Windows behaviour
- PF-03 (P2, performance) Texture upload budget
- PF-04 (P2, performance) Hitch-reduction goal / benchmark baseline
- PF-06 (P2, performance) Fourth core: actual benefit + battery cost
- PF-08 (P2, performance) Terrain streaming ring + tile-border hitches
- PF-11 (P2, performance) Long-session fragmentation
- PF-12 (P2, performance) Collision data after floor-keep-everything
- PF-13 (P2, performance) Collision query cost
- PF-14 (P2, performance) Crowd cap vs raid/AV unit counts
- PF-15 (P2, performance) Pose/animation cost
- PF-16 (P2, performance) Offline sim tick (companions + raid)
- PF-17 (P2, performance) Companion/bot decision scans
- PF-19 (P2, performance) Transparent pass sorting
- PF-23 (P2, performance) Shader compilation hitches
- PF-25 (P2, performance) Model memory / LOD / batching / culling
- PF-28 (P2, performance) Resolution / fill rate
- PF-29 (P2, performance) Load times (map change / teleport / login)
- 7.41 (P2, protocol/Wrath) .dbg leak online
- WW-M02 (P2, movement) Physics step on frame hitches
- S2-O08 (P2, performance) Offline entity/gameobject pool exhaustion
- S2-O16 (P2, performance) Offline pack load memory
- S2-O21 (P2, performance) Audio: voices, decode cache, request queue, software mixer
- S2-Q21 (P2, performance) Suspend/resume and disconnect recovery
- S3-B18 (P2, converter/install) Pack parts over 2 GiB and 32-bit fseek/ftell
- S4-A07 (P2, performance) OOM texture retry order (white textures)
- S4-C20 (P2, performance) Fourth-core probe + autosave hitch + streamer drain + physics dt clamp: stacked tunnelling
- S5-C02 (P2, performance) PVS occluders/candidates: animated doodads at bind pose
- S5-C03 (P2, performance) PVS builder LOD vs runtime LOD settings
- S5-C11 (P2, converter/install) Terrain skirts at holes, tile edges and missing neighbours
- S5-C15 (P2, movement) Stacked liquids: one surface per cell
- S5-C16 (P2, movement) WMO liquid rasterisation into the query grid
- S5-C20 (P2, performance) Far ground writer: chunk-corner heights, WDL mean colour
- S5-C22 (P2, performance) Horizon switch: member threshold and block assignment
- S5-D23 (P2, performance) Maximum clocks set unconditionally, no battery-saver profile
- S6-D11 (P2, performance) Storage removal mid-stream: read failures latch for the session, glued reads amplify one fault
- S6-D17 (P2, offline world) Suspend/resume offline: absolute deadlines expire while the sim runs only 3 steps
- S6-D22 (P2, cross-system) Chain: maximum clocks + auto-suspend disabled + no low-battery save + per-second log flush

## Tier 0 — data-loss / security / freeze (do first)

### G01. Hostile-server identity / login.cfg injection

- Rows (7; P1: S3-B01, S4-C01): S3-B01, S4-C01, S6-A02, S3-B02, S6-A06, S6-B09, S6-B10
- Why together: One trust boundary: server-supplied realm/char names and addresses written raw to login.cfg/export paths; sanitize+validate at ingest, cap lengths. Chain S4-C01 closes only when all parts land.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G02. Non-finite / absurd coordinates, export-import-save chain

- Rows (6; P1: S4-C02): S3-B04, S6-A24, S4-C02, S3-B05, S3-B12, S6-C07
- Why together: One finite/range validation helper applied at movement ingest, export, import and save load; S6-A24 merged into S3-B04. Stops NaN poisoning main+.bak (S4-C02).
- Reconvert needed: **no**
- Device-test needed: none flagged
### G03. Offline save integrity: quarantine, backup depth, writer/reader symmetry

- Rows (14; P1: A6-18): A6-18, S3-A15, S2-O01, S2-O13, S2-O14, S3-B06, S3-B08, S3-B09, S4-C18, S3-B13, S4-B05, S6-D08, S6-D23, S6-C08
- Why together: Same save file/reader/writer: distinguish open-failure causes, keep >1 backup, cap-or-skip symmetrically, remap all per-slot arrays, scope side files by realm, surface disk-full. Largest data-loss cluster; split into 2 PRs if needed (reader symmetry, then backup/quarantine) keeping this order.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G04. Converter in-place output + error surfacing

- Rows (6; P1: A6-05): A6-05, A6-06, A6-07, A6-08, A6-09, S6-C09
- Why together: Same write path: stage to temp + rename, propagate verify/fwrite/fclose failures to scripts/GUI exit codes. Prevents destroying a good classic/ set.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G05. Update-overlay revision trust (small-reconvert contract)

- Rows (8; P1: A6-01, A6-02): A6-01, A6-02, A6-03, A6-15, S3-B19, S4-B15, S6-C04, A6-04
- Why together: Same overlay stamp/apply/credit logic: exact from-revision, distinct overlay slots, pair atomicity, mapId + entry-type whitelist, downgrade refusal, GUI update buttons. Directly protects players who already reconverted.
- Reconvert needed: **unknown (A6-02)**
- Device-test needed: none flagged
### G06. Pack/blob header bounds (hostile or corrupt packs)

- Rows (5; P1: S6-C01, S6-C02): S6-C01, S6-C02, S6-C03, S6-C14, S3-B18
- Why together: Sibling blob validators exist for terrain/collision; extend to MODL/texture/WATR, harden --info to client-reader standard, verify >2GiB offsets.
- Reconvert needed: **no**
- Device-test needed: S3-B18 (yes)
### G07. Offline pack / text-table load validation

- Rows (4; P1: none): S6-C05, S6-C06, S6-B17, S6-C15
- Why together: Same load-or-refuse principle in offline_data/text tables: aggregate inflate cap, ok-check every section (S2-O15 merged), reserve-after-validate, sortedness/offset checks.
- Reconvert needed: **no**
- Device-test needed: S6-B17 (unknown)
### G08. Packet flood, state gating, partial application

- Rows (12; P1: S6-A01, S6-A04, S6-A05, S6-A08): S6-A01, S6-A04, S6-A05, S3-B03, S3-A11, S3-A12, S4-C08, S6-A07, S6-A08, S6-A10, S6-A13, S6-A03
- Why together: Same receive loop: SRP size caps, session-stage gating, recv+dispatch budgets, outbound queue, in-world timeout, atomic update/list commit, SELF-flag validation. Freeze/DoS cluster.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G09. Unbounded caches, objects and text expansion

- Rows (9; P1: S6-A09, S6-B04, S6-A18): S6-A09, S6-B04, S6-A11, S6-A12, S6-A17, S6-A18, S6-A19, S6-B05, S6-B06
- Why together: Same growth pattern: distinct-id inserts with no cap/expiry/pending check (S6-A11 merged into P1 S6-B04), plus quadratic text expansion/wrap. Cap + evict + length-limit together so one cache is not left as the leak.
- Reconvert needed: **no**
- Device-test needed: S6-B05 (unknown), S6-B06 (unknown)
### G10. Unsolicited packets and offline-only opcode guards

- Rows (7; P1: none): S6-A14, S6-A15, S6-A16, S6-A21, 7.60, 7.41, S6-B21
- Why together: Same solicitation check: window-open/action/persist packets need pending request + distance/phase; packetSink-guard every offline-only sender/receiver (7.39 merged into 7.60); block .dbg online.
- Reconvert needed: **no**
- Device-test needed: 7.41 (yes)
### G11. Chat/name spoofing and language-format crash

- Rows (8; P1: S6-B01): S6-B01, S6-B02, S6-B03, S6-B07, S6-B08, S6-B14, S6-B15, S6-B11
- Why together: Same untrusted-string handling: never use table text as printf format, strip controls/markup safely, fix Writer::cstr NUL (S4-B12 merged), cap config/language files. S6-B01 is P1 crash-on-draw.
- Reconvert needed: **no**
- Device-test needed: S6-B01 (unknown), S6-B11 (unknown)

## Tier 1 — player-facing mechanics

### G12. Threat, silence lockout and loss-of-control (player/companions/pets)

- Rows (9; P1: C-01, C-02, C-03, M-54, M-56, S3-C05): C-01, C-02, C-03, M-54, M-56, S3-C05, S3-C06, C-18, C-16
- Why together: Offline combat core: negative threat (C-31 merged), threat cap, school lockout, fear/polymorph/knockback control takeover for player, companions and pets in one CC gate.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G13. Slow Fall / Levitate / Water Walking and swim/dismount

- Rows (5; P1: M-13, M-14): M-13, M-14, M-16, M-19, M-27
- Why together: One mover physics read of SafeFall/Hover/WaterWalk flags (online flags exist, offline must send them) plus swim descend/unknown-bottom and swim-dismount.
- Reconvert needed: **no**
- Device-test needed: M-19 (yes)
### G14. Terrain liquids: MH2O, stacked surfaces, WMO rasterisation

- Rows (3; P1: S5-C14, S5-C15): S5-C14, S5-C15, S5-C16
- Why together: Same liquid collector + query grid: read MH2O, keep >1 surface per cell, sample WMO quads beyond cell centres. Reconvert group; do together or stacked fix re-bakes twice.
- Reconvert needed: **yes (S5-C14, S5-C15, S5-C16)**
- Device-test needed: S5-C15 (yes), S5-C16 (yes)
### G15. Offline combat mechanics batch

- Rows (12; P1: S4-A01): C-04, C-05, C-06, C-07, C-09, C-10, C-12, C-14, C-19, C-21, S5-B10, S4-A01
- Why together: Small proven mechanics in offline_spells: facing, projectile travel, regen fractions, Auto Shot clip, wand/PPM procs, periodic pushback, swap GCD, dispel order, engineering failures, flask persistence, category-cooldown relog clock (S4-A01 P1). Split by file area if PR grows; S4-A01 first.
- Reconvert needed: **unknown (C-05)**
- Device-test needed: none flagged
### G16. Aura recipients: pets, companions, dead caster, totem pulse

- Rows (4; P1: none): C-15, S3-C03, S3-C04, C-28
- Why together: Same area-aura refresh member list: add pets/companions, remove copies on caster death, pulse weapon totems to party (OW-29 merged into C-28).
- Reconvert needed: **unknown (C-28)**
- Device-test needed: C-28 (yes)
### G17. Death, teleport, chair and companion-transfer escapes

- Rows (11; P1: none): S3-C01, S3-C07, S3-C08, S3-C09, S3-C10, S3-C20, S4-C03, S4-C04, S4-C05, S4-C06, S4-C22
- Why together: Same gates missing at handlers: alive/distance/combat/CC checks on economy windows, taxi, gear transfer; chair must not run full party teleport; logout timer; portal cancels cast/area. Chain rows S4-C03..C06 close with components.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G18. Session-only timers become persistent

- Rows (6; P1: none): OW-20, OW-21, OW-46, OW-44, OW-45, S4-C07
- Why together: Same save-carried deadline work: raid lockouts default, instance/5-per-hour, respawn persistence + range, creature pools. Kills relog farm loop S4-C07.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G19. Offline world content and scripted encounters

- Rows (13; P1: none): OW-06, OW-08, OW-09, OW-15, OW-17, OW-18, OW-22, OW-47, S3-A05, S3-A08, S5-A16, S5-B07, S5-B08
- Why together: Content completeness, not one code path: timed quests, excluded scripted quests, Dire Maul/raid/world-boss scripts, attunements, hearthstone replacement, Pick Lock doors, Ritual mark decision, UBRS size + raid-ally resist gear. Expect several PRs; order by player reach (hearthstone/Pick Lock/timed quests first).
- Reconvert needed: **unknown (OW-09, OW-22)**
- Device-test needed: OW-09 (yes), OW-18 (yes)
### G20. Companions, honor, world buffs, AH/mail/unique rules

- Rows (7; P1: none): OW-23, OW-24, S2-Q06, S2-Q07, OW-36, OW-38, OW-41
- Why together: Offline systems absence: companion AI/gear verification, honor/rank, world-buff events, AH market behaviour, mail return/COD, unique-item enforcement.
- Reconvert needed: **unknown (S2-Q07, OW-41)**
- Device-test needed: OW-23 (yes)
### G21. Item-instance metadata round-trip

- Rows (4; P1: none): S4-B01, S4-B02, S4-B03, S4-B04
- Why together: Same item struct fields dropped at companion/mail/AH/export boundaries (bound/crafted/charges/flags/count) plus pet stance persistence. One serialisation audit.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G22. Movement physics, camera and collision residuals

- Rows (14; P1: none): M-04, M-06, M-09, M-35, M-41, M-43, M-44, M-55, M-58, M-60, M-72, M-73, WW-M02, WW-M07
- Why together: Mover/camera/creature-pathing: default scheme, air steering, ledge hold, camera ceiling, step-up/wall-climb, cave heuristics, fear/chase/charge pathing, terrain holes, hitch tunnelling, remote extrapolation Z. M-38 floor stages excluded (deferred, device-gated).
- Reconvert needed: **no**
- Device-test needed: M-41 (yes), M-43 (yes), M-44 (yes), M-72 (yes), M-73 (yes), WW-M02 (yes)
### G23. Transports: elevators, boats, tram

- Rows (3; P1: none): M-47, M-48, M-49
- Why together: Same deck-support/transport-pose path; device proof per lift/route is the deliverable as much as code.
- Reconvert needed: **no**
- Device-test needed: M-47 (yes), M-48 (yes), M-49 (yes)

## Tier 2 — systems, UI, protocol, converter correctness

### G24. Animation variant and sequence selection (no reconvert for player)

- Rows (8; P1: none): F1, F33, F2, F6, F10, F12, F14, K5
- Why together: Animator selection: roll variants (F33 merged into F1), swim pitch, cast/melee-special choice, hit reactions while moving, ground strafe. F2 creature variants need reconvert, split that commit.
- Reconvert needed: **yes (F2)**
- Device-test needed: none flagged
### G25. Animation baked-id coverage (reconvert)

- Rows (5; P1: none): F16, F28, F34, F38, V3
- Why together: Converter creature id list/budget: Load/Hold 105-112, fishing, shapeshift/boss ids, Ancient Protector variation device proof. One reconvert, declare scope.
- Reconvert needed: **yes (F16, F34, F38, V3)**
- Device-test needed: F28 (yes), F34 (yes), F38 (yes), V3 (yes)
### G26. Known-deferred animation: seat fallback + blendTime

- Rows (3; P1: none): K2, K3, M-31
- Why together: Deferred by decision, not scheduled: attachment-0-only and blendTime cross-fade (M-31 bundle merged into K2). Listed for coverage; do not start without device results.
- Reconvert needed: **yes (K2, K3, M-31)**
- Device-test needed: K2 (yes)
### G27. UI windows that truncate with no scroll

- Rows (8; P1: none): UI-01, UI-02, UI-03, UI-06, UI-20, UI-21, UI-22, UI-24
- Why together: Same window-list pattern: loot/gossip/mail scroll, buff tiles, vendor amount picker, AH filters, trade enchant slot, tooltip required lines.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G28. Chat history, slash commands, macros/addons decision, combat log

- Rows (6; P1: none): UI-31, UI-32, UI-33, WW-U01, WW-U03, WW-U14
- Why together: UI-33 macros/addons is the largest UI gap and a product decision, not a bugfix; WW-U01/U03 are do-not-port warnings for any implementation (gate later-expansion API/conditionals). Chat/combat-log capacity can ship independently first.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G29. Enlarged windows, dark mode, first-login help

- Rows (3; P1: none): UI-40, UI-41, S5-D18
- Why together: Accessibility surface: enlarge NPC windows, dark-mode skin sprites/HUD colours, tutorial/controls help.
- Reconvert needed: **unknown (UI-41)**
- Device-test needed: UI-40 (yes), UI-41 (yes)
### G30. Language installs, keyboard layouts, search folding

- Rows (5; P1: none): A6-11, UI-44, A6-17, UI-46, S3-D13
- Why together: Same locale selection: refuse/announce mixed installs (UI-44 merged into A6-11), no quiet locale substitution, native keyboard order (reconvert), Unicode case folding.
- Reconvert needed: **yes (UI-46)**
- Device-test needed: none flagged
### G31. Online protocol missing systems

- Rows (18; P1: 7.56): 7.56, 7.47, S2-Q09, 7.48, S2-Q08, WW-U34, 7.45, 7.36, 7.55, 7.31, 7.33, 7.34, 7.50, 7.26, 7.28, S3-A01, S4-A09, 7.09
- Why together: Missing senders/handlers in net/: battlegrounds (P1, largest), party loot controls (S2-Q09 merged into 7.47), raid convert/marks (WW-U34 merged into S2-Q08), guild second set, quest share, PvP toggle, master loot, trade busy/unaccept, gossip code/gender, mail COD/return, channel cancel, action-button send, quest timer display. Warden 7.09 is a decision row, not a fix. Several PRs in listed order.
- Reconvert needed: **no**
- Device-test needed: WW-U34 (yes)
### G32. Unhandled-opcode visibility

- Rows (1; P1: none): 7.59
- Why together: Count/log unhandled opcodes once (WW-U21 merged); makes every missing system above diagnosable instead of silent.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G33. Wrath seam, profile and branch sync

- Rows (9; P1: W-1, W-2): W-1, W-2, W-4, W-3, W-5, W-6, W-8, WW-U30, S5-A02
- Why together: Process/seam, not classic parity: sync wrath-merge (598 behind), complete profile answers (W-4 merged into W-2), classify seam holes, gate creation (7.14 merged into W-6), docs honesty. S5-A02 Turtle races: gate behind internal developer command per decision, not normal offline creation.
- Reconvert needed: **unknown (W-2, W-4, W-5, W-8, WW-U30)**
- Device-test needed: none flagged
### G34. Converter input trust and install layout

- Rows (8; P1: none): A6-10, A6-13, A6-14, A6-16, S3-B20, S6-C10, S6-C11, S4-C09
- Why together: Same no-masking rule: clean/manifest output, fault absent side files, detect nested/capitalised installs, validate game version/DBC shape, fail on unopenable MPQ, numeric/symlink hardening. S4-C09 chain closes with A6-01/S3-B19/S3-B20 parts.
- Reconvert needed: **unknown (A6-16, S4-C09)**
- Device-test needed: A6-14 (yes)
### G35. Offline pack build: provenance, validation, silent section loss

- Rows (12; P1: S5-D02): S5-D01, S5-D02, S5-D03, S5-D04, S5-D05, S5-D06, S5-D07, S5-D09, S5-D10, S5-D14, S5-D16, C-22
- Why together: Same pack-building pipeline: manifest, rebuild recipe must not lose AHC1/ptBR (S5-D02 P1), SAFF/book-text completeness, write_pack/validate coverage, SQL/migration failure surfacing, pinned inputs, atomic patching, consumable data dependence.
- Reconvert needed: **unknown (C-22)**
- Device-test needed: none flagged
### G36. PVS, terrain and horizon writers

- Rows (10; P1: none): S5-C01, S5-C02, S5-C03, S5-C05, S5-C06, S5-C09, S5-C11, S5-C13, S5-C20, S5-C22
- Why together: Converter writers + runtime readers must change together (PVS levels/pose/LOD/coverage/validation, splat layers, skirts, empty-heightmap tiles, far-ground/horizon). Reconvert group; validate stale-set refusal (S5-C06) before widening coverage.
- Reconvert needed: **yes (S5-C02, S5-C03, S5-C05, S5-C09, S5-C11, S5-C13, S5-C20, S5-C22)**
- Device-test needed: S5-C02 (yes), S5-C03 (yes), S5-C11 (yes), S5-C20 (yes), S5-C22 (yes)

## Tier 3 — performance, polish, process, deferred

### G37. Streamer drain, autosave hitch, storage-removal latch

- Rows (7; P1: PF-01, PF-02): PF-01, PF-02, PF-03, PF-08, PF-29, S4-C20, S6-D11
- Why together: Frame-hitch cluster: budget completed-job drain like uploads, move autosave off main thread safely, tile-border/load behaviour, retry latched read failures. PF-01/PF-02 are P1.
- Reconvert needed: **no**
- Device-test needed: PF-03 (yes), PF-08 (yes), PF-29 (yes), S4-C20 (yes), S6-D11 (yes)
### G38. Memory budgets, crowd/sim cost, pool exhaustion

- Rows (11; P1: none): PF-10, PF-11, PF-12, PF-13, PF-14, PF-15, PF-16, PF-17, S2-O08, S2-O16, S4-A07
- Why together: Advisory budgets vs real heap, fragmentation, collision cost after floor-keep, crowd/pose/sim/bot-scan cost, entity/GO pool and pack-load spikes, OOM texture retry order. Needs benchmark baseline first (next group) to prove wins.
- Reconvert needed: **unknown (PF-12)**
- Device-test needed: PF-11 (yes), PF-12 (yes), PF-13 (yes), PF-14 (yes), PF-15 (yes), PF-16 (yes), PF-17 (yes), S2-O08 (yes), S2-O16 (yes), S4-A07 (yes)
### G39. Render cost, battery/clocks, suspend, OOM abort, benchmark process

- Rows (14; P1: none): PF-04, PF-06, PF-19, PF-23, PF-25, PF-28, S5-D23, PF-33, PF-36, S2-Q21, S6-D17, S6-D20, S6-D22, S2-O21
- Why together: Measurement before tuning: benchmark baseline + CI frame-time gate, fourth-core benefit, transparent sorting, shader compile, LOD/culling, fill rate, clock/battery profile (PF-33 merged into S5-D23), suspend/resume deadlines, -fno-exceptions OOM behaviour, audio voice/cache cost.
- Reconvert needed: **no**
- Device-test needed: PF-04 (yes), PF-06 (yes), PF-19 (yes), PF-23 (yes), PF-25 (yes), PF-28 (yes), S5-D23 (yes), PF-33 (yes), S2-Q21 (yes), S6-D17 (yes), S6-D22 (yes), S2-O21 (yes)
### G40. Save atomicity, settings error surfacing, device-unknown bundle

- Rows (3; P1: none): A6-19, A6-21, A6-29
- Why together: fsync-equivalent, surface login/pad/layout write failures, and burn down A6-29 Vita/Windows device unknowns as explicit checks.
- Reconvert needed: **unknown (A6-29)**
- Device-test needed: A6-19 (yes), A6-21 (yes), A6-29 (yes)
### G41. Clock, RNG, ship phase and reset survivors

- Rows (5; P1: none): S3-B16, S4-A02, S4-A03, S4-A04, S6-D01
- Why together: Session/wall-clock confusion: clock jumps vs mail/cooldowns, fixed RNG seed, ship epoch, World::reset survivors, epoch/pre-2020 handling.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G42. Audio converter hostile inputs

- Rows (3; P1: none): S6-C12, S6-C13, S6-C16
- Why together: WAV block-align underflow, decode-then-truncate bomb, music-table path traversal. Converter-side, no reconvert for existing packs.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G43. Returning-player update journey

- Rows (1; P1: none): S5-D24
- Why together: VPK versioning, changelog depth, update check. Release-process decision.
- Reconvert needed: **no**
- Device-test needed: none flagged
### G44. Floor collision stages 2c/3a/3b (deferred, device-gated)

- Rows (1; P1: M-38): M-38
- Why together: Known deferred device-gated unknown (downgraded P1→P2 in sweep 7): anchoring/probes, grace/rescue, steep faces pending device results. Coverage only; not a scheduled fix.
- Reconvert needed: **unknown (M-38)**
- Device-test needed: M-38 (yes)
### G45. Accepted / do-not-port rows (no fix)

- Rows (0 live; coverage only): WW-M03 downgraded to P3 parity ok, 7.01 merged into WW-U18
- Why together: WW-M03 parity-ok synthetic floors must not be ported; 7.01 merged into accepted WW-U18 PIN/authenticator refusal. Coverage only.
- Reconvert needed: **no**
- Device-test needed: none flagged

## Notable P3 clusters (not in P1+P2 groups above)

These are the P3 clusters worth batching when their P1/P2 neighbour group is touched; they do not need separate PRs.

- **Audio surface** (S2-Q01, S2-Q02, S2-Q04, S3-D01, S3-D02, S3-D03, S3-D04, S3-D09, S6-D12): dirt-only footsteps, mounted own-steps, 2D positional mix, oldest-voice stealing, no captions, banks never reopen after card fault. Batch with G42 audio-converter hardening; S4-C21 chain closes with S3-D01/D02/D04.
- **i18n text correctness** (UI-42, UI-43, UI-45, UI-47, UI-48, UI-49+S3-D14 merged, UI-50, S3-D10, S3-D11, S3-D17, S5-A04, S5-D11, S5-D19, S6-B16, S6-B18, S6-B19, S6-B20): sorting/case-folding share a collation helper with G30; money/decimal/plural formats and glyph holes are one localisation pass. Reconvert likely for glyph/keyboard parts — check flags per row before promising.
- **Input/accessibility** (UI-34, UI-35, UI-37, UI-38, S2-Q26, S3-A09, S3-A10, S3-D05, S3-D06, S3-D07, S3-D08, S5-D22, S5-D26, S4-C12, S4-C24): deadzone stacking, no stick-swap/invert-X, append-only keyboard, fixed FOV, no brightness/reduce-flash/reset-defaults, hold-heavy scheme. Batch with G29; S4-C24 chain closes with components.
- **Dark mode / login chrome** (S3-C22, S4-C13): explicitly distinct from UI-41 in-game skins; fix glue buttons with G29, chain S4-C13 then closes.
- **Save/config file fragility** (S3-B07, S3-B10, S3-B11, S3-B14, S3-B15, S3-B27, S3-B28, S3-B29, S3-B31, S4-B06, S4-B07, S4-B08, S4-B09, S4-B10, S4-B11, S4-B13, S4-B14, S4-B17, S4-B18, S6-B12, S6-B13, S6-B22, S6-D07, S6-D09, S6-D10, S6-D13, S6-D15+S3-B23 merged, S6-D16, S6-D24): identity-scoping (name/GUID-only side files), unknown-key loss, unbounded reads/queues, atomic-write gaps. Batch with G03/G40; several are the P3 tail of the same writers.
- **Clock/time splits** (S3-A07, S3-D12, S4-C25, S6-D01 is P2 in G41, S6-D02, S6-D03, S6-D04, S6-D05, S6-D06): UTC vs local vs 04:00 raid reset, DST, stale day counter, logout-stamp rewriting. One time-source audit with G41.
- **Converter/pack hygiene tail** (A6-12, A6-20, A6-22, A6-23, A6-24, A6-25, A6-26, A6-27, A6-28, S2-O17, S2-O18, S2-O19, S2-O20, S3-B17, S3-B21, S3-B22, S3-B24, S3-B25, S3-B30, S5-C04, S5-C07, S5-C08, S5-C10, S5-C12, S5-C17, S5-C18, S5-C19, S5-C21, S5-C23, S5-C24, S5-D08, S5-D12, S5-D13, S5-D15, S5-D17, S5-D25, S6-C17, S6-C18, S6-C19, S6-C20, S6-C21, S6-C22): batch with G04/G34/G35/G36 by writer; docs/revision-history accuracy (A6-27) should ride the next converter PR, not wait.
- **Combat/animation feel tail** (C-08, C-11, C-13, C-17, C-20, C-23, C-24, C-25, C-26, C-27, C-29, C-30, C-32+WW-U05 merged, F3, F4, F5, F7, F8, F9, F11, F13, F15, F17, F18, F19, F20, F22, F23, F24, F26, F27, F30, F31, F36, F37, F39, F41, F45, K1, K4, WW-U08, WW-U09, WW-U11, WW-U12, WW-U13, WW-U22, WW-U23, WW-U24, WW-U31, WW-U35, WW-U38 merged): batch with G15/G24/G25. C-32 is a do-not-fix-into-modern-queue marker.
- **Offline world tail** (OW-07, OW-10, OW-12, OW-25, OW-29 merged, OW-31, OW-33, OW-39, OW-43, OW-52, OW-54, OW-55, OW-58, OW-59, OW-60, OW-61, S2-O02, S2-O03, S2-O06, S2-O07, S3-A02, S3-A03, S3-A04, S3-A06, S3-A17, S3-A19, S4-A10, S4-A11, S5-A01, S5-A03, S5-A07, S5-A08, S5-A12, S5-A14, S5-A15, S5-A17, S5-B02, S5-B03, S5-B04, S5-B06, S5-B09, S5-B11, S5-B12, S5-B14, S5-B16, S5-B18, S5-B19): batch with G18/G19/G20. OW-31 vendor stock is part of G18 persistence in spirit.
- **Protocol niche tail** (7.03, 7.05, 7.08, 7.14 merged, 7.16, 7.24, 7.27, 7.29, 7.35, 7.40, 7.43, 7.49, 7.52, 7.53 merged, 7.58, S2-Q11, S2-Q15, S2-Q19, S2-Q22, S3-A13, S3-A14, S3-A16, S3-A18, S4-A05, S6-A20, S6-A22, S6-A23, S6-A25, S6-A26, S6-D18, S6-D19, WW-U15, WW-U16, WW-U17, WW-U19, WW-U20, WW-U25, WW-U32, WW-U33, WW-U36 merged, WW-U37): batch with G08/G10/G31 by handler; stale/replayed state (S6-A26) belongs with G08 state gating.
- **Movement/camera tail** (M-05, M-17, M-20, M-22, M-33, M-34, M-36, M-42, M-50, M-51, M-52, M-59, M-61, M-70, M-71, WW-M08, WW-M15, S4-C14): batch with G22/G23; M-71 object floors depend on deferred M-38.
- **Performance tail** (PF-07, PF-09, PF-21, PF-24, PF-27, PF-30, PF-32, PF-35, S2-O22, S2-O23, S2-Q27, S3-D18, S4-A06, S4-A08): batch with G37/G38/G39 after benchmark baseline exists.

## Accepted / wontfix / do-not-port / known-deferred

### Accepted decisions (do not schedule as fixes)
- **WW-U18 PIN/authenticator login** — parity ok, accepted/wontfix: refusal is intended; those servers are not for VitaWoW players. 7.01 merges into it (see duplicates).
- **S5-A02 Turtle/custom races** — accepted **only if gated behind the internal developer command**, not normal offline creation. The fix is the gating (in G33), not removing the races; ungated offline creation with empty spell book/no gear remains the defect.
- **OW-52 world events / OW-59 AV-AB-WSG absence / S2-O27 summoning stones** — accepted multiplayer/content gaps per sheet; still parity gaps if scope changes.
- **7.46 guild bank/calendar, arena absence in 7.56** — correctly absent for 1.12; not gaps.
- **OW-03 non-required source item removal, OW-51 holiday date deviations, F24 KneelLoop loot, UI-50 English changelog** — deliberate deviations recorded in sheet.
- **PF-05 fourth core optional/default-off/never-mandatory** — standing constraint, parity ok; any G39 work must preserve it.
- **C-32/WW-U05 spell queue** — no modern queue in 1.12; do not fix into a 400 ms queue. The lockout feel is the only open part.
- **7.09 Warden not answered** — deliberate in code, graded P2; needs an explicit accept-or-implement decision before scheduling (listed in G31 for coverage only).
- **UI-33 macros/addons, S5-A16 Ritual mark, OW-36 bot AH market, OW-43 free-for-all loot** — single-player/platform adaptations or product decisions; schedule only on explicit scope decision, with do-not-port gating below if addons/macros are ever built.

### Do-not-port WoWee patterns (VitaWoW correct, parity ok unless noted)
- Floors/collision: WW-M03 synthetic/AABB/name-classified floors + bridge snap-up (P2 parity ok, G45), WW-M04 soft wall push, WW-M05 recovery rings/void teleport, WW-M17 per-frame async floor queries. Anchored floor arbitration is the one useful reference shape for deferred stage 2c.
- Movement/camera: WW-M01 coyote time/jump buffer/retuned mount jump/no terminal velocity, WW-M06 camera zoom-debt/AABB raycast, WW-M16 desktop streaming/draw/bone-freeze numbers.
- Animation: WW-M09 first-match variant pick, WW-M10 no gait fitting, WW-M11 looping Jump/no JumpLandRun, WW-M12 no strafe shuffle, WW-M13 seat translation without rotation, WW-M14 no upper-body layering.
- UI/protocol later-expansion surface: WW-U01 ungated Lua API, WW-U02 unchecked addon version/global enable, WW-U03 2.0+ macro conditionals/castsequence, WW-U04 focus, WW-U26 default-on spam filter, WW-U27 threat packets/meter, WW-U28 time-sync, WW-U05 400 ms spell queue, WW-U07 auto-dismount-to-cast, WW-U10 non-homing missiles, WW-U12 ranged projectiles always from local player.
- WW-U18 is the reverse case: WoWee implements PIN/authenticator, VitaWoW refusal is accepted (above).

### Known deferred (not new, device-gated)
- **Nocked arrow in hand** (K1 bow has no ammo model path).
- **Seat-attachment fallback {0,5,6,7,8} vs real client 0-only** (K2; M-31 bundle merged into it) — deferred group G26.
- **blendTime cross-fade** (K3; WoWee does not cross-fade either, so no reference implementation there).
- **Floor collision stages 2c/3a/3b** (M-38, P1 device-only unknown) — anchoring/probes, grace/rescue, steep building faces pending device results; standing constraints: support permissive, blocking selective, XY never gated on floor proof, keep every dropped floor except exact duplicates, never synthetic/AABB/BSP-gated floors.
- **Taxi LiftOff 192 / Land 200 untraced** (K4, F41); ground strafe Shuffle vs Walk/Run+yaw (K5, WW-M12).

## Suggested order in one line

G01–G11 (stop data loss, hostile-server and freeze paths) → G12–G14 (P1 mechanics + liquids reconvert) → G15–G23 (offline mechanics/content) → G24–G36 (animation/UI/language/protocol/converter, batching reconverts G14/G25/G30/G36) → G37–G43 (performance after benchmark baseline, polish, process). G26 deferred, G44 floor stages and G45 accepted are coverage only until device results or a scope decision.

