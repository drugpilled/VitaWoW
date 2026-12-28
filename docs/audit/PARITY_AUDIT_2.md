# VitaWoW parity audit 2 — sheet

Sheet only. No fixes, no PRs, no GitHub comments were made for this audit.
Audited tree: `origin/main` at `bc890942` (#343). Reference: real WoW 1.12.1 /
vMaNGOS behaviour. **WoWee is an explicit comparison reference, not ground
truth** (see WoWee section): clone `local WoWee clone` updated to
`a3cca09f370b` (2026-12-22, master; shallow, sparse src/include/extern —
runtime opcode JSON/FrameXML absent, so WoWee wire/stock-UI coverage is
source-shape inference). Eight area auditors worked in parallel, with an extra
niche pass, then a **second full sweep** (all 8 areas + WoWee) hunting what
the first missed, re-checking grades and counts (areas/09–12), then a
**third sweep** hunting unmentioned systems, adversarial/data-loss paths,
cross-system interactions, and audio/input/localization blind spots, with a
fresh 40-row grade sample (areas/13–16), then a **fourth sweep**
hunting remaining blind spots, sweep-3 interactions, long-session/state
accumulation, and save/load round-trip asymmetries, with another fresh
40-row grade sample (areas/17–20), then a **fifth sweep (player journey)**
walking character creation → starting zones → leveling 1–60 → professions →
dungeons/raids/PvP/endgame per class/race, plus the sweep-4 zero-mention
areas: PVS/occlusion, offline_data pack-building, and converter
terrain/liquid writers (areas/21–24), then a **sixth sweep (hostile
inputs)** over everything untrusted — server packets, realm/character/guild
names, save files, converted packs/overlays, language/config files, clock
changes, disk full/read-only/removal, suspend/resume, memory pressure
(areas/25–28), then a **seventh sweep (verification)** re-proving every P1
and P2 from scratch, killing false positives, merging duplicates and
producing `FIX_ORDER.md` (areas/29–32).

Full rows: `parity_audit_2.csv` (**859 rows** after seventh sweep; first
sweep 444, second +101 new −1 summary double-count M-74, third +94 new,
fourth +58 new, fifth +89 new, sixth +100 new (101 fragment rows −1
duplicate S6-D14 = A6-06), seventh −26 duplicates merged (incl. 1 false
positive, 7.01); WW-U18 re-graded parity ok as an accepted decision, see
below). Fix order / PR groups / device list: `FIX_ORDER.md`.
Detail per area: `areas/01–32`. ID repair: colliding bare numbers renamed
offline→`OW-01…62`, UI→`UI-01…55`, performance→`PF-01…36` (number kept, so
old references resolve by prefix swap); all other families unchanged. Empty
fields filled, device/reconvert values normalised to yes/no/unknown
(qualifiers moved into evidence).
Grades: **proven defect** = code demonstrably cannot produce 1.12 behaviour;
**inferred** = strong code evidence, exact 1.12 rule not re-derived;
**device-only unknown** = needs Vita/game data/live server to settle;
**parity ok** = checked and matches (code path present; device confirmation
still outstanding for visual items).

## Counts

| Grade | Rows |
|---|---|
| proven defect | 374 |
| inferred | 231 |
| device-only unknown | 37 |
| parity ok | 217 |
| **Total** | **859** |

Severity: P0 0 · P1 19 · P2 277 · P3 563 (parity-ok rows counted P3).
First sweep was 444 rows, P1 22; second sweep added 101 rows (no new P1) and
grade re-check downgraded 5 P1s (OW-08, PF-04, PF-14, PF-16, W-4 — process/
conditional/inferred, not proven player impact). Third sweep added 94 rows
including 2 new P1s (S3-B01, S3-C05) and re-graded 11 sampled rows.
Fourth sweep added 58 rows including 3 new P1s (S4-A01, S4-C01, S4-C02)
and re-graded 9 sampled rows (no severity movement). Fifth sweep (player
journey) added 89 rows including 3 new P1s (S5-C14, S5-C15, S5-D02).
Sixth sweep (hostile inputs) added 100 rows including 10 new P1s
(S6-A01/A04/A05/A08/A09/A18, S6-B01/B04, S6-C01/C02) and re-graded 7
sampled rows (no severity movement).
The table below is generated from the CSV.

| Area | Rows | Proven | Inferred | Device-only | Parity ok | P1 |
|---|---|---|---|---|---|---|
| combat/spells/talents | 76 | 15 | 26 | 3 | 32 | 4 |
| offline world | 149 | 56 | 43 | 2 | 48 | 0 |
| movement/collision/camera | 87 | 12 | 28 | 8 | 39 | 4 |
| animation | 63 | 27 | 10 | 5 | 21 | 0 |
| UI/windows/binds/languages | 135 | 89 | 24 | 1 | 21 | 0 |
| converter/install/saves | 94 | 62 | 25 | 3 | 4 | 5 |
| online protocol/Wrath seam | 108 | 51 | 20 | 1 | 36 | 3 |
| performance/memory | 76 | 21 | 29 | 13 | 13 | 0 |
| audio | 15 | 7 | 6 | 1 | 1 | 0 |
| cross-system (third/fourth sweep) | 56 | 34 | 20 | 0 | 2 | 3 |

## Plain-language summary

The headline game is in good shape: combat tables, spell hit/resist, aura
stacking, threat, talents, questing, dungeons/raids scripting, protocol framing
(204/204 named server opcodes handled), language tables (key-complete in
de/es/fr/ptBR), and install-layout hardening all checked out. What remains is
mostly niches — exactly what this pass hunted. The serious cluster is not
gameplay feel, it is **data/install safety** (update scripts lying about
revisions, in-place conversion, save quarantine) and a handful of **offline
mechanics that simply don't exist yet** (Slow Fall descent, fear/polymorph
control, knockback, silence school lockout, negative threat). Performance has
no device benchmark baseline, so every frame-time claim is unmeasured.

Correction to earlier notes: current data revisions are **classic 26 / Wrath 3**,
not 24/1 — and that drift is the cause of the top converter finding.

## Top 10

1. **Creature update script lies about revision** (converter, P1, proven) —
   `update-creatures-vita.cmd` hard-codes `--from-revision 23` but stamps the
   overlay rev 26; rev-23/24/25 players get rev-26 credit while missing rev-25
   lighting + rev-26 grass, and the reconvert notice is suppressed. Breaks the
   small-reconvert contract silently.
2. **Single overlay slot, two live scripts** (converter, P1, proven) — creature
   and grass update scripts both write `commonu.w3dp` and overwrite each other.
3. **In-place conversion, no staging** (converter, P1, proven) — reconverting
   into the existing `classic/` truncates packs one by one; interruption,
   disk-full, or cancel destroys the previous good set.
4. **Offline save quarantine on any open failure** (converter, P1, proven) —
   including "no offline world data" and newer-build saves; a healthy save is
   renamed `.corrupt` and a fresh profile started.
5. **Slow Fall / Levitate don't slow falling** (movement, P1, proven) — flags
   carried/ACKed but physics never reads SafeFall/Hover; offline server never
   sends FEATHER_FALL/SET_HOVER/WATER_WALK. Damage exemption works, descent
   doesn't.
6. **Feared/polymorphed player keeps full control offline; knockback does
   nothing** (movement, P1, proven) — root packet only for root/stun, no
   control takeover; knockback effect 98 has no handler. No cliff punts.
7. **Silence locks all schools; negative threat inert; threat list cap 12**
   (combat, P1, proven) — Kick/Pummel/Counterspell lock every magic school,
   Feint-style threat reduction does nothing, raid-size groups evict threat
   entries.
8. **Battlegrounds unreachable online** (protocol, P1, proven) — no
   battlemaster/queue/status/port/leave packets at all. Arena/guild-bank/
   calendar absence is correct for 1.12.
9. **`wrath-merge` is 598 commits behind main, 0 ahead** (protocol, P1,
   proven) — no Wrath protocol code on it; the documented regular sync hasn't
   happened, first catch-up merge will be huge. Seam itself is honest (Wrath
   refused plainly) but auth/char-enum/update-fields/movement/spell model are
   unseamed and break in that order when handlers land.
10. **Offline autosave hitch** (performance PF-01, P1, proven) — background
    writer disabled on Vita, save runs synchronously on the main thread every
    20 s (code-priced 50–200 ms) while comments still claim background work.
    (No benchmark baseline, PF-04, was P1 in the first sweep; re-graded P2 —
    process gap, no proven player defect.)

Next tier (P2 highlights): scripted quests absent from shipped pack until
bundle rebuild (Freedom for All Creatures, Balance of Light and Shadow, The
Ancient Leaf); creature pools absent (all pooled rares up at once); respawn
timers session-only (relog resurrects rares/world bosses); raid lockouts
default off; unique items and timed quests not modelled; instant projectiles
(no missile travel); mana/energy regen truncation; swimming doesn't dismount;
camera clips ceilings (XY-only collision); charge through geometry; variant
roll only for jump; creature Load/Hold anims not baked; spell-specific
animation absent (shouts/fishing/crafting generic); truncating UI windows with
no scroll (loot/gossip/mail); dark mode palette-only when skin sprites exist;
enlarged windows don't enlarge NPC windows; chat history 64 lines total;
unbounded streamer job drain; memory budgets advisory.

## WoWee comparison (explicit reference, not ground truth)

WoWee audited at `a3cca09f370b` (2026-12-22 master). 55 new rows
(WW-M01…M17, WW-U01…U38): parity ok 21, proven defect 13, inferred 20,
device-only 1; no P1, P2 ×8 (after WW-U18 accepted-decision re-grade). Grades judge VitaWoW vs real 1.12; where WoWee
is wrong and VitaWoW right, the row is parity ok and says do-not-port.
Detail: areas/09–10.

**Where WoWee diverges from 1.12 — do not port (VitaWoW correct):**
synthetic/AABB/name-classified floors with 25 yd bridge snap-up and ~70°
M2 slope acceptance (WW-M03, the most dangerous pattern); soft wall push
capped 0.02 yd/frame (WW-M04); coyote time/jump buffer/retuned mount jump/
no terminal velocity (WW-M01); wide recovery rings + void teleport
(WW-M05); camera zoom-debt + AABB raycast (WW-M06); desktop streaming/draw/
bone-freeze numbers and per-frame async floor queries (WW-M16/17);
animation shortcuts — first-match variant pick, no gait fitting, looping
Jump/no JumpLandRun, no strafe shuffle, seat translation without rotation,
no upper-body layering (WW-M09…M14); later-expansion Lua API ungated
(achievements/glyphs/LFG/calendar/guild bank/arena), addon version unchecked,
global enable state (WW-U01/02); 2.0+ macro conditionals/`/castsequence`/
focus (WW-U03/04); 400 ms spell queue, auto-dismount-to-cast, threat
packets, time-sync, default-on spam filter (WW-U05/07/26/27/28);
non-homing missile visuals, ranged projectiles always from local player
(WW-U10…U12). Checked and **absent** in current WoWee: BSP/portal-gated
floors and one-sided collision — both already VitaWoW-correct, no rows.
**blendTime correction:** WoWee does not cross-fade either (blendTime only
penalizes mount-anim candidate scoring), so K3 has no reference
implementation there. Anchored floor arbitration is the one genuinely
useful WoWee reference — it is the deferred stage-2c shape (evidence on
M-38). WoWee has no offline server/pack/saves, so offline/converter rows
have no WoWee counterpart (asset-pipeline/streaming shape compared in
S2-O25/O26: both pre-process; WoWee extracts loose files + RAM-scaled LRU,
VitaWoW transcodes to compact packs).

**Where WoWee has something VitaWoW lacks, worth noting:** PIN/authenticator
login implemented there, refused outright here (WW-U18 — accepted decision
2026-12-27, those servers are not for VitaWoW players, refusal intended,
graded parity ok P3); Warden module emulation (7.09 evidence);
SET_ACTION_BUTTON sent (7.28 evidence); optimistic GCD at cast send
(C-25 evidence); expansion-profile/opcode-mapping model as a Wrath-seam
shape reference (WW-U30, P2 inferred — its ungated surface is the warning).

**New VitaWoW findings the WoWee angle exposed:** remote-player
extrapolation XY-only, Z frozen, 1500 ms, no correction blend (WW-M07,
P2 proven); hitch tunnelling at 0.1 s dt clamp (WW-M02); floating text
damage-only, every avoidance reads "Parry" (WW-U13); combat log self-only
in the 64-line chat (WW-U14, P2); item links lose enchant/suffix, no
spell/quest links (WW-U16); auto-face before every cast, always-on auto
self-cast, 400 ms post-instant lockout (WW-U05/08/09); no stance bar,
dressing room, raid marks display, screenshot/log file (WW-U17/24/25/34).

## Second sweep — what the first missed

101 net new rows (WW 55 + S2-O 25 + S2-Q 21 after dedupe/folding), no new
P1, 20 new P2. Detail: areas/09–12. Headlines: deleting a character
cross-wires survivors' wardrobe/mail/auction slots (S2-O01, P2); mailbox
over 200 letters misaligns the save reader and bricks it (S2-O13, P2),
writer has no 1 MiB cap the reader enforces (S2-O14); relog resets dungeon
soft-reset, 5/hour cap and limited vendor stock (OW-21/OW-31 re-graded
parity ok → proven); honor/PvP rank, world buffs, raid target icons and
online loot-method controls absent (S2-Q06…Q09, P2); audio was entirely
un-audited — new audio area plus voice/cache/mixer row (S2-Q01…Q04,
S2-O21); offline entity/GO pools silently drop spawns when full (S2-O08);
whole-pack load memory spike (S2-O16); suspend/resume unmeasured
(S2-Q21). Grade re-check: all 22 first-sweep P1s + 47 sampled rows
re-verified; corrections applied in the CSV include P1 22→17, mixed-grade
protocol rows graded by worst component (7.27/29/35/39/40/43/52 parity ok
→ inferred, seven minor defects no longer hidden), UI-39 parity ok (1.12
lacked colourblind mode too), M-31 proven P2 (same defect as K2+K3),
F19/F40/UI-35 device-only, 7.01 proven P2. One dispute kept visible:
C-32 graded inferred (queue-shaped lockout) vs parity-ok reading.
Integrity repairs: duplicate IDs renamed, empty fields filled, M-74
summary double-count dropped, counts regenerated from CSV. Still open as
sheet hygiene: combat R1–R6 re-verifications have no CSV rows while
animation/movement equivalents do; several bundle rows (A6-29/30, W-4/5)
understate counts; "proven defect" includes seam/process/enhancement rows
(W-1/W-2, UI-40/41) that are not 1.12-parity defects — do not quote the proven count as
a pure parity-defect count.


## Third sweep — what sweeps 1–2 missed

94 new rows (S3-A unmentioned systems 19, S3-B adversarial/data-loss 33,
S3-C cross-system 24, S3-D audio/input/localization 18): proven 46,
inferred 41, device-only 3, parity ok 4; **2 new P1**, 29 P2, 63 P3.
Detail: areas/13–16, fragments `frag-sweep3-*.csv`.

New P1s: **S3-B01** — a server-supplied realm name containing a newline plus
`server=`/`account=` is written raw into `login.cfg` and overrides earlier
keys on next load, redirecting the next login (proven). **S3-C05** —
companions ignore CC for movement/melee: rooted/feared companions follow and
chase, feared/confused ones swing (proven; pets same shape, P2 S3-C06).

Other headlines: destroyed hearthstone never recreated by innkeeper binding
(S3-A05); Pick Lock cannot open locked doors (S3-A08); online quest timer
parsed, never displayed (S3-A01); packet loss freezes client / dead
connection never times out (S3-A11/A12); one-generation save backup
(S3-A15); export filename/text injection from server character name,
unbounded socket receive pump, NaN movement block, save semantic validation
gaps, re-import wiping mailbox/companions, clock-change timer distortion,
incomplete overlay-pair revision credit, MPQ open-failure proceeding with
older data (S3-B02…B20); death doesn't close bank/mail/AH windows and mail
works from the graveyard (S3-C01/C02); area auras persist from a dead caster,
weapon totem pulse never reaches companions (S3-C03/C04); companion gear
transfer at any distance/dead/mid-combat incl. soulbound (S3-C10); stealth
kept through bank/AH/mail actions (S3-C14); instant offline logout sheds
creature CC/DoTs (S3-C20); dirt-only footsteps, human steps while mounted,
2D positional mix, no stick swap/invert-X, append-only text editing, fixed
60° FOV, English money/duration abbreviations in all languages, ASCII-only
case folding breaking Cyrillic/accented search (S3-D01…D18, the last P2).

Fresh grade sample: 40 rows, zero overlap with sweep-2 QA, stratified;
29 verified as graded, 11 changed (frag-sweep3-d-changes.csv): C-23
device-only→inferred, OW-56/S2-O27/UI-29/7.02 →parity ok, A6-21/S2-Q04
inferred→proven, W-8 device-only→inferred, PF-07 inferred P2→proven P3
(800 yd draw option unreachable), PF-09/S2-Q01 parity ok→inferred.
WW-U18 stays parity ok (accepted decision).

## Fourth sweep — diminishing returns, still material at the edges

58 new rows (S4-A unmentioned/long-session 12, S4-B save/load round-trip 19,
S4-C sweep-3 interactions 27): proven 33, inferred 21, device-only 1,
parity ok 3; **3 new P1**, 21 P2, 34 P3. Detail: areas/17–20,
fragments `frag-sweep4-*.csv`.

New P1s: **S4-A01** — shared-category cooldowns survive relog/character
switch while the session clock restarts, so a potion/trinket used late in a
session locally locks its category for hours after relog (proven).
**S4-C01** — hostile-server chain: realm-name `login.cfg` injection
(S3-B01) plus server-named export injection (S3-B02/B12) plus auto-import
with no per-file prompt (S3-B13) wipes that slot's mail/locks/companions
(proven). **S4-C02** — NaN chain: NaN position accepted, exported,
re-imported, stored unchecked, and two autosaves poison main save + sole
`.bak` (proven).

Other headlines: offline RNG reseeded from a fixed constant every login —
identical opening rolls for every player (S4-A02); ships rewind on relog
(S4-A03); item-instance metadata (soulbound/charges/provenance) lost through
companion equip, mail/AH, and export/import while player bags round-trip
fully (S4-B01/B02/B04); pet stance not persisted (S4-B03); same-name
characters on different realms share rewarded/taxi/export files (S4-B05);
map overlay `mapId` stamped but never checked (S4-B15); corpse buys/flies/
re-equips companions (S4-C03/C04); chair-sit party teleport as CC escape
(S4-C05); dead area-aura caster carried through teleports (S4-C06).

Fresh grade sample: 40 rows, zero overlap with sweep-2/3 samples; 31
verified, 9 grade changes, 0 severity changes, all 13 sampled P2s verified
(frag-sweep4-d-changes.csv). Pattern: `device-only unknown` label drift
(6/9 changes). Coverage audit: ~255 first-party files / ~35k lines with
zero CSV mention remain, concentrated in PVS/occlusion culling
(`converter/src/occ.cpp`), converter terrain/liquid writers, and
`tools/offline_data` pack-building — bounded internals, mostly covered
from outside. WW-U18 stays parity ok (accepted decision).

**Would a fifth broad sweep find anything material?** (asked after sweep 4; sweep 5 then ran as a player-journey pass — see below) Probably not much:
new-row yield fell 101 → 94 → 58, grade churn is now label drift with zero
severity movement, and the P1/P2 core survived three re-checks. The 3 new
P1s came from interaction chains, not new systems. Narrow targeted passes
(PVS/occlusion, offline_data pack-building, converter writers) could still
hide a P2; a general fifth sweep would mostly add P3s.


## Fifth sweep — player journey + zero-mention internals

89 new rows (S5-A creation/leveling 17, S5-B professions/endgame 20,
S5-C PVS/converter writers 26, S5-D offline pack/journey gaps 26):
proven 40, inferred 34, device-only 1, parity ok 14; **3 new P1**, 29 P2,
57 P3. Detail: areas/21–24, fragments `frag-sweep5-*.csv`. WW-U18 stays
parity ok (accepted decision).

New P1s: **S5-C14** — Wrath/modern terrain liquid not converted: collector
reads only vanilla MCLQ, MH2O copied through synthesis and read by nothing;
dry lake beds, no swim/breath/fatigue, walkable lava on those maps (WMO
liquids still convert). **S5-C15** — one liquid surface per 4.17 yd cell:
stacked liquids lose the lower surface's height/kind. **S5-D02** — following
the documented offline-pack rebuild recipe silently loses the auction
catalog (AHC1, built only by a separate tool + patch script) and all
Portuguese offline texts; validation still passes.

Journey headlines: Turtle creation options leak into offline creation,
giving Goblin/High Elf etc. pack-default spawn, empty spell book, no gear
(S5-A02, P2); Ritual of Summoning is a free persistent second hearthstone
offline (S5-A16, P2); flasks don't persist through death offline (S5-B10,
P2); UBRS always 5-player and raid allies never get resistance gear
(S5-B07/B08, P2); PVS builder writes 255 height levels/cell, runtime reads
16 (S5-C01, P2); stale PVS accepted and culls by stale indices (S5-C06,
P2); no pack provenance/manifest, shipped SAFF empty, 52 book pages
truncated mid-sentence (S5-D01/D03/D04); no tutorial/controls help, first
boot English regardless of Vita system language, clocks pinned to maximum
with no battery-saver (S5-D18/D19/D23).
Parity-ok journey checks: race/class combos, six starting zones, initial
taxi nodes, priest racial spells, totem-item requirement, hunter taming
gates, riding trainer gates, profession rank gates, gathering nodes,
repeatable rep turn-ins, PVS fail-safe design, terrain-hole writer.

## Sixth sweep — hostile inputs

100 new rows (S6-A packets 30, S6-B names/config/language 23, S6-C
saves/packs/converter 24, S6-D environment/chains 23 after dropping
S6-D14 as a duplicate of A6-06): proven 77, inferred 15, device-only 1,
parity ok 7; **10 new P1**, 49 P2, 41 P3. Detail: areas/25–28,
fragments `frag-sweep6-*.csv`. WW-U18 stays parity ok (accepted decision).
The parser layer held (Reader bounds-checking, inflate integrity, update
mask/count/spline caps, most list count caps — S6-A27…A30 parity ok); the
hostile surface is values, state, growth, and trust one layer above it.

New P1s: **S6-A01** — SRP parameter sizes unchecked, gLen/nLen up to 255
drive three modPow over a ~2040-bit modulus and freeze login.
**S6-A04** — session-stage packets honoured in any state; truncated
LOGIN_VERIFY_WORLD enters world at map 0, 0,0,0, replayed char-enum/auth
derails a live session. **S6-A05** — no per-frame dispatch budget plus
per-packet buffer-erase memmove makes a tiny-packet flood quadratic in one
frame. **S6-A08** — update packets apply non-atomically: truncated VALUES
half-writes fields, failed CREATE blanks/partials an existing object.
**S6-A09** — object table unbounded by distinct-GUID creates.
**S6-A18** — quest/NPC text expansion quadratic ($g rescan) and $N
amplification via a ~64K name. **S6-B01** — data-folder language override
has no specifier validation and 16 call sites use `tr()` output as the
printf format, so a copied/edited table can crash on first draw.
**S6-B04** — name caches unbounded, unsolicited answers overwrite identity
(memory growth + mid-session impersonation). **S6-C01/C02** — pack model
and texture blob headers trusted without bounds checks at streamer/GPU
upload, while sibling blob types have validators; S6-C04 is the delivery
vehicle (update overlays have no entry-type whitelist, so a small
creature/grass overlay can replace terrain/collision/model/texture entries
and credit its revision).

Chains: redirect → SRP downgrade → proof harvest (S6-A02/A03/A06 with
S3-B01/S4-C01); unsolicited query-cache poisoning persisting into
export/save/taxi/rewarded state (S6-A11/A12/A21); unsolicited window-open
input theft and packets that make the client send/act unaided
(S6-A14/A15); offline-only custom opcodes accepted online (S6-A16);
name-query amplification (S6-A17). Environment: card removal mid-stream
latches failures for the session (S6-D11); `-fno-exceptions` turns any
allocation failure into an abort, including inside autosave (S6-D20);
logout/autosave disk-full failures swallowed (S6-D08); export-index read
failure treated as "no index" and overwrites the listing (S6-D23);
offline suspend/resume expires absolute deadlines while the sim runs 3
steps (S6-D17); clock epoch/wrap/timezone/boundary splits and the
clock-back → autosave → correct chain banking rest (S6-D01…D06).
Converter hostile inputs: long numeric patch tag crashes via uncaught
`std::stoi` (S6-C10), WAV block-align underflow (S6-C12), sound
decode-then-truncate bomb (S6-C13), symlink/junction following (S6-C11),
offline-pack aggregate decompression bomb and truncation-as-partial-world
(S6-C05/C06), character import ignoring its WCHAR header/version with
silent 1 MiB truncation (S6-C07).

Fresh grade sample: 32 rows, zero overlap with sweep-2/3/4 samples;
25 verified, 7 grade changes, 0 severity changes
(frag-sweep6-d-changes.csv): OW-22/M-71 device-only→inferred,
S5-B09/S4-A07/S3-B30/F13/S3-D07 inferred→proven. Same label drift as
sweeps 3–4. Sampled P1 and all sampled P2s verified at severity.


## Prior fixes re-verified (do they actually fire?)

All checked in code at `bc890942`; **no regressions found**. Visual/device
confirmation remains outstanding for every one — "parity ok" here means the
code path and trigger match, not that it was seen working on a Vita.

- Bow cycle + draw sound once per activation, immediately (one edge: toggling
  Auto Shot inside the 3.5 s stance window is a new activation with no sound).
- Imbue/temp-enchant tiles + u32-slot duration packet; full u8-width sweep of
  protocol fields clean.
- Offline totem buffs spread to party (pets excluded — P2).
- Auto Shot movement gate; gun/ranged weapon skill; facing BADFACING hold.
- Ammo stacks + vendor buy-count (exporter, pack repair, loader fallback).
- Companion emotes; mount seat rotation + bone pivot; jump/landing table;
  camera follow #343; hill-clipping slope sampling; Orgrimmar ground draw.
- Ancient Protector variation pick + proof logs (device result still unknown).
- Undead-female leg repair (player path only — NPC path flagged).
- Names toggle placement; spellbook subtext; untrack/compass separation;
  enlarged-windows persistence; whole-game language switch.
- #186/#200 install-layout hardening (save_paths 227/0, update_overlay 48/0,
  game_version 187/0 run here under ASan/UBSan).
- Fourth core still optional/default-off/never-mandatory with fallback.

## Known deferred gaps (not new)

- Nocked arrow in hand.
- Seat-attachment fallback {0,5,6,7,8} vs real client 0-only.
- No `blendTime` cross-fade (biggest remaining animation pop).
- Floor-collision stages 2c/3a/3b pending device results.
- Taxi LiftOff 192 / Land 200 untraced; ground strafe Shuffle vs Walk/Run+yaw.

## Honest limits

No device, game data, live server, or packet captures were available to this
pass; baked-sequence existence, visual look, frame times, and server
consequences are graded device-only/inferred accordingly. Long test suites were
not run (time-box); test existence is cited, passage at this commit is
CI-gated except the three converter/install suites run above. Offline language
string counts are from prior measurement, not re-measured. Wrath-side protocol
shapes are from docs/protocol knowledge, not the fork (not in this repo).
WoWee clone is shallow/sparse: no runtime opcode JSON or FrameXML, so its
classic wire coverage and stock-UI behaviour are source-shape inferences
(WW-U21). Second sweep was source inspection only; no tests run.

## Seventh sweep — verification (no new hunting)

Every P1 (35) and every P2 (285) re-proved from scratch against
`bc890942`, adversarially (absence claims re-grepped tree-wide; shipped
offline pack re-parsed). Detail: areas/29–32, fragments
`frag-sweep7-*.csv`; fix order in `FIX_ORDER.md`.

- **False positives killed: 1** — 7.01 (auth exact; only deviation is the
  accepted WW-U18 PIN/authenticator refusal), merged into WW-U18.
- **Duplicates merged: 26** (885 → 859 rows), merged-from ids kept in the
  kept row's evidence. Chain/interaction rows deliberately not merged.
- **P1 35 → 19:** 16 downgraded to P2 on calibration (hostile-server-only
  DoS, process-only, conditional, unmeasured perf): M-38, A6-02, PF-01,
  PF-02, W-1, W-2, S5-C15, S5-D02, S6-A01/A04/A05/A08/A09/A18, S6-B01,
  S6-B04. The 19 kept P1s all re-proved with no refuting handler/guard.
- **P2 → P3: 14** (deliberate design/cosmetic/already in shipped pack,
  incl. OW-08 scripted quests now present in QST3, WW-M03 parity-ok
  severity fix). **Inferred → proven: 11** (C-04, C-09, C-12, C-15, C-19,
  OW-46, S6-D17, 7.26, 7.31, S3-A11, S3-A12); PF-02 proven → inferred.
- Sub-claim corrections appended in-row: S3-C05 (companion melee IS
  CC-gated; movement is the defect), M-13 (Water Walking physics works),
  S6-C12 (uint16 truncation, not huge size_t), F16, S4-C22.
- Decisions kept: WW-U18 accepted/wontfix; S5-A02 Turtle races accepted
  only if debug-gated — no gate exists yet, so the row stands P2 and the
  fix is gating (FIX_ORDER G33).
- **Fix order:** 45 PR-sized groups G01–G45 in `FIX_ORDER.md` (Tier 0
  data-loss/security/freeze G01–G11 first), reconvert-yes groups flagged
  for batching (G14, G24-F2, G25, G26, G30, G36), 60 P1/P2 device-test
  rows listed, accepted/wontfix/do-not-port/deferred lists included.
