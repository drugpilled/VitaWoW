# Game versions: one VPK, either game's data

VitaWoW is becoming one shared client for two game versions:

- **Classic era** — client 1.12.1 (build 5875), online and offline. This is what ships today.
- **Wrath of the Lich King** — client 3.3.5a (build 12340), online only for now. Its code is
  merging in from a fork; until it lands, this build recognises Wrath data, names it, and says
  plainly that it cannot run it yet.

The rule the whole design follows: **the data says which game it belongs to, and the client runs
that game.** A player copies either version's converted data onto the card and the VPK does the
right thing — no separate builds, no guessing from filenames.

## Why filenames cannot decide

Both versions convert to the same filenames (`map0.w3dp`, `common.w3dp`, …), map ids overlap
(map 0 is the Eastern Kingdoms in both, with different content), and data-revision numbers are
per-version (below). Before this change nothing in a pack said which game it came from, so a
classic map pack beside a Wrath pool would have opened and rendered garbage. The tag below is
what makes mixing detectable instead of silent.

## The tag

Every pack carries a PINF entry. Its `reserved[1]` field — unused until now — holds the game
version the pack was converted from (`W3dGameVersion` in `common/w3d_format.h`):

| Value | Meaning |
|---|---|
| 0 | Untagged legacy pack. Always classic: everything converted before the tag existed is 1.12.1 data. |
| 1 | Classic (1.12.1) |
| 2 | Wrath of the Lich King (3.3.5a) |
| anything else | Unknown. Refused with a plain message naming the tag, never guessed at. |

Consequences that matter:

- **Existing installs keep working untouched.** Untagged data reads as classic, exactly as
  before. No reconvert, no moving files.
- **No data-revision bump for the tag.** It lives in a reserved field, means the same as the
  legacy reading, and older clients ignore it — so tagged classic packs also work on older
  builds. (Release rule 2's opt-out applies; see the PR that introduced this.)
- The converter stamps it everywhere PINF is written (`--all` pool + maps, `--extras`,
  update overlays, standalone/dungeon packs). `w3dconv --info <pack>` prints it.
  `w3dconv --game-version classic|wrath` selects the stamp; the default is classic because
  that is what this converter converts. The Wrath conversion must stamp `wrath` — a pack
  stamped with the wrong version is worse than an untagged one.

## Folder layout and coexistence

Canonical layout — both versions installed side by side, one folder each, the login picker
chooses:

```
ux0:data/wowvita/
  classic/  map0.w3dp  common.w3dp  ui.w3dp  sound/  ...   classic data files
  wrath/    map0.w3dp  common.w3dp  ui.w3dp  sound/  ...   Wrath data files
  saves/                          player files: shared settings + classic/ + wrath/ (below)
  shaders/  perf_events.txt  ...  caches and logs, shared, at the root
```

- The converter spits out exactly that folder: `--all` without `-o` writes into `classic/`
  (or `wrath/` with `--game-version wrath`), the GUI and the convert scripts default to a
  `classic` output folder, and the completion message says to copy the folder itself into
  `ux0:data/wowvita/`. Drop in the one thing. An explicit `-o`/output path is still used as
  given — then its contents belong in `ux0:data/wowvita/classic/` (or `wrath/`).
- **No folders? The data itself decides.** Data copied loose into the root (every existing
  install, and anyone who just drops files in) is auto-detected from its tag: classic root
  data runs classic, Wrath-tagged root data is detected as Wrath (picker/message say so).
  Nobody is forced to move anything to keep playing.
- At startup the client probes `map0.w3dp` in the root, then `classic/`, then `wrath/`, reads
  each pack's tag, and picks a version: a saved preference (`saves/game_version.txt` containing
  `classic` or `wrath`) wins when that version's data is present; otherwise classic when
  present, else Wrath. **Precedence when both root and `classic/` classic exist: the root copy
  wins**, so an existing install behaves exactly as before even if a foldered copy also exists
  — delete the root packs to switch to the foldered copy. With no root data, `classic/` +
  `wrath/` is the both-versions install.
- **The picker:** the login screen carries a Classic | Wrath picker directly above the
  Changelog button (both screens; on the touch screen Offline moved to the empty middle slot
  of the bottom row). The running version is outlined gold. A version is selectable only when
  its data is present **and** this build can run it — so Wrath shows disabled until the Wrath
  code merges, even with Wrath data on the card, rather than being clickable into a dead end
  or hidden (a control nobody can find is its own bug). Picking the other version writes
  `saves/game_version.txt` and says plainly that it applies on the next start: the version is
  chosen once, before the packs open, and switching live would mean unloading the world.
  Offline is disabled while Wrath is the running version (classic-only for now).
- The folder only says where to look; **the tag is the authority.** Wrath data copied into the
  root (the only data on the card) is detected as Wrath. Classic data in `wrath/` is detected
  as classic. Nobody has to rename anything to be understood.
- Everything converted lives with its version: map packs and the side files that are not packs
  (`ui.w3dp`, `ui_maps.w3dp`, `questdb.bin`, `spelldesc.bin`, `sound/`, `sky.txt`, text tables,
  language tables, …) are read from the chosen version's folder, falling back to the root when
  a file is only there — so a foldered install with side files still in the root (or the
  reverse) keeps working. Update scripts say "next to your packs" for the same reason:
  `classic/` for new installs, the root for legacy ones.
- **Settings save where they apply.** Player files live under `saves/`, split by whether
  they mean the same in both versions:

  ```
  saves/
    pad.txt            shared: display / input / interface settings
    game_version.txt   shared: the picker preference itself
    classic/           classic's own files (below)
    wrath/             Wrath's own files
  ```

  Shared: `pad.txt` (controller scheme, UI scale, minimap, nameplates — the same Vita,
  the same hands, either game) and `game_version.txt`. Per-version, in
  `saves/classic/` or `saves/wrath/`: `login.cfg` (server/account/realm/last character —
  a Wrath realm list must never overwrite classic's), per-character hotbar layouts
  (`bars_<key>.txt`) and quest watch (`quests_followed_<guid>.txt`), and the offline
  world (classic-only: `profile.w3d`, `party.w3nn`, `offline_realm.conf`, the offline
  switch files, character `export/`). The split is encoded in `savepaths::classify`
  (`common/save_paths.h`); unknown names are per-version, the safe side — a version file
  shared by accident corrupts the other version's state, a shared file split by accident
  only means setting it twice. Existing installs migrate safely: flat `saves/` files are
  all classic by construction and move into `saves/classic/` (destination wins, nothing
  overwritten, per-character files at their use site), shared files stay put, and a first
  Wrath start files classic's saves away correctly before writing its own under
  `saves/wrath/`. One folder still backs everything up.

## What happens with each kind of data

| Supplied data | Result |
|---|---|
| Classic in `classic/` | Runs classic. |
| Classic, untagged, loose in the root (existing install) | Auto-detected as classic from the data; runs unchanged, nothing to move. |
| Classic, tagged | Runs classic. |
| Wrath in `wrath/`, or Wrath-tagged loose in the root | Detected and validated as Wrath. Until the Wrath code merges: a plain message naming the version and folder, then exit — never fed to the classic protocol/world code. |
| Both, `classic/` + `wrath/` | Both selectable in the picker (subject to build support); preference file persists the choice, default classic. |
| Root classic + `classic/` classic | The root copy wins (existing behaviour); delete the root packs to use the foldered copy. |
| Mixed in one folder (classic map + Wrath pool, wrong-version update/extras overlay) | Refused at open with "mixed game versions: … is classic (1.12.1) data but … is Wrath of the Lich King (3.3.5a); keep each version's files in its own folder". A stale wrong-version update overlay whose revisions do not apply anyway stays ignored, as stale overlays always have. |
| Unknown future tag | Refused, naming the tag number. |
| Nothing | Plain "no game data found" message naming the folders. |

Validation lives in `PackIndex::open` (map vs pool parts vs update/extras overlays, all
version-checked; extras were previously unchecked against anything) and the pure helpers in
`common/w3d_pack_reader.hpp`. Startup probing and dispatch live in `findGameData`/`findPack`
in `game/source/main.cpp`.

## The profile: where version-shaped answers hang

`common/game_version.h` holds one `gamever::Profile` row per version: player-facing name,
client version, protocol build (5875 / 12340), data subfolder, minimum data revision, offline
support, whether this build can run it, and the per-system protocol variants (loot, trade,
gossip, quest). Anything that differs per version reads the profile instead of hard-coding
classic. That is the seam the Wrath side plugs into:

1. Stamp `wrath` in its converter paths (or pass `--game-version wrath`).
2. Flip `supportedInBuild` (the login picker enables Wrath by itself once that flips and Wrath
   data is present) and route login/world on `clientBuild` (the classic protocol code
   in `net/` is 1.12.1-shaped; Wrath needs its own or a versioned layer — that is the fork's
   existing work, not new design). Loot/trade/gossip/quest land behind their profile variants
   one at a time — see "Protocol differences" below.
3. Keep its side files under `wrath/` and its map packs loading from the profile's folder
   (already wired: `g_packDir` + `datapaths::dataFile`, root as fallback). Its converter
   output should be a drop-in `wrath/` folder, like classic's.
4. Offline stays classic-only (`offlineSupported`) until someone builds a Wrath offline world;
   the login flow should hide/disable offline for Wrath rather than fail inside it.

## Protocol differences: looting, trading, gossip, questing

The Wrath side reports that switching to 3.3.5a broke looting, trading, talking with NPCs and
questing until each was changed — with the honest caveat that some of that may have been
tooling error rather than real protocol change. Both halves are accounted for here: the four
systems are seams, and the differences are written down with how sure we are of each, so the
fork's changes can be checked against this table instead of trusted or dismissed wholesale.
Nothing Wrath-shaped is implemented blind in this build; what exists is the routing that keeps
the two apart until the real code merges.

**The seam.** Each profile carries a per-system variant (`gamever::Systems` in
`common/game_version.h`): loot, trade, gossip, quest — all Classic in the classic profile, all
Wrath in the Wrath profile. `net/protocol_systems.hpp` classifies opcodes by system (classic
numbers, from the handlers), and `GameSession::handle`/`send` route by it: a system declared
Wrath is consumed/held back (counted in `stats.wrathSystemPackets`) and never parsed or sent
with the classic layouts. Classic sessions, offline included, never take that branch. When a
system's Wrath implementation merges, it replaces that routing for its opcodes only — the four
systems land one at a time, and a half-merged Wrath build fails visibly per system instead of
parsing garbage. The login flow feeds the chosen profile's variants into the session
(`LoginFlow::setGameVersions`).

**What differs, per system.** "Classic here" is proven from this repo's handlers. The Wrath
column is protocol knowledge, marked: **known** (well-established 3.3.5a shape), **likely**
(remembered shape, exact field order/count to confirm), **unverified** (must be diffed against
the fork or a 3.3.5a reference before anyone codes to it). Opcode numbers mostly survived
vanilla → Wrath unchanged — the layouts and state machines are what moved — but that too is
**unverified** until the fork's opcode table is diffed; `net/protocol_systems.hpp` is the one
place that learns any renumbering.

### Looting (`net/game_items.cpp`)

Classic here: `CMSG_LOOT` u64 corpse → `SMSG_LOOT_RESPONSE` u64, u8 type (0 = error byte),
u32 gold, u8 count, per item {u8 slot, u32 item, u32 count, u32 display, u32, u32 random
property, u8 slot type}; `CMSG_AUTOSTORE_LOOT_ITEM` u8 slot; money/release/removed as named.
Group rolls: `SMSG_LOOT_START_ROLL` {u64, u32 slot, u32 item, u32 suffix, u32 property,
u32 countdown} (+ optional vote-mask byte, already read when present), `CMSG_LOOT_ROLL`
{u64, u32 slot, u8 vote: pass/need/greed}.

Wrath: loot response is **likely** the same shape (the fields above are all still there in
3.3.5a). **Known** additions around it: the vote-mask byte is always sent, and a fourth roll
vote exists — disenchant (added in 3.3) — so vote values and the roll window's choices grow.
`SMSG_LOOT_ROLL_WON` field tail is **unverified**. Item names/icons in the loot window ride on
`SMSG_ITEM_QUERY_SINGLE_RESPONSE`, which **known**-grew many fields by 3.3.5a (damage/resist
blocks, scaling stats) — a classic item parser fed Wrath answers desyncs, which alone can make
"looting broken" look true while the loot packets are fine.

### Trading (`net/game_trade.cpp`)

Classic here: initiate u64 → begin/busy/accept (u32)/unaccept/cancel, set item
{u8 trade slot, u8 bag, u8 slot}, clear u8, set gold u32; `SMSG_TRADE_STATUS` u32 status
(+u64 on begin); `SMSG_TRADE_STATUS_EXTENDED` {u8 whose, u32, u32, u32 gold, u32 spell,
7 × slot {u8 slot, u32 entry, u32 display, u32 count, u32 wrapped, u64 gift creator,
u32 enchantment, u64 creator, 6 × u32}}.

Wrath: the flow and status values are **likely** the same. The extended packet is **known** to
differ — item enchantments expanded well past the single classic field (multiple enchantment
slots per item by 3.3.5a), so the per-slot stride changes and a classic-stride parser reads
slots 2–7 as garbage. Exact Wrath stride/field order is **unverified** here; it is the first
thing to take from the fork's trade handler, with a captured packet to prove the stride.

### Gossip / talking to NPCs (`net/game_life.cpp`)

Classic here: `CMSG_GOSSIP_HELLO` u64 → `SMSG_GOSSIP_MESSAGE` {u64 npc, u32 text id,
u32 n options {u32 index, u8 icon, u8 coded, text}, u32 q quests {u32 id, u32 icon,
u32 level, title}}; `CMSG_GOSSIP_SELECT_OPTION` {u64, u32 index} (+ code string for coded
options, currently not sent); NPC text query/update as named.

Wrath: **known** to differ in the middle of the packet — a gossip menu id joins the message
(after the npc guid), each option gains box-money and box-text fields (the confirmation-box
options), each quest entry gains a flags field, and select-option must echo the menu id back:
`CMSG_GOSSIP_SELECT_OPTION` {u64, u32 menu id, u32 index, code}. A classic parser desyncs at
the first option and a classic select is ignored or misrouted by the server — "talking to NPCs
doesn't work" is exactly what this change looks like. Exact field order is **likely** as
written; confirm against the fork. NPC-flag values that decide who offers gossip/vendor/quest
are **likely** mostly stable with additions; update-field indices are not (see below).

### Questing (`net/game_quests.cpp`)

Classic here: status query u64 → status {u64, u32 dialog status}; hello → list; details /
request-items / offer-reward / complete layouts as documented at the top of that file; quest
log in update fields at `PLAYER_QUEST_LOG_1_1` (198), 3 fields per slot (id, counters+state,
timer), 20 slots.

Wrath: **known** to differ in several places at once. Quest details gain suggested-players and
more reward fields (honor/arena/talents/title appear across details and offer-reward); the
quest-query response grew substantially (flags, suggested players, honor/talent/arena rewards,
reputation rewards, point-of-interest, reward title); the quest log is 25 slots × 4 fields
(id, state, counters, timer as separate fields) at different update-field indices; dialog
status values expanded. Exact layouts are **unverified** here beyond that shape — questing is
the system to merge last and most carefully, with captured packets per window (list, details,
request-items, offer-reward, complete, query response).

### Cross-cutting (why all four can break together)

- **Update fields moved.** Unit/player field indices differ between 1.12.1 and 3.3.5a, so
  anything read by index — NPC flags (who is a gossip/vendor/quest NPC), quest log, money,
  lootable dynamic flags — reads the wrong field under the wrong table. One wrong table breaks
  all four systems at once and looks like four separate protocol changes.
- **Item query responses grew** (above): loot, trade and quest reward windows all display items
  through it.
- **GUID packing** differs per packet between versions in places; a full-u64 read of a packed
  guid (or the reverse) desyncs everything after it. Which of these four systems' packets pack
  their guids in 3.3.5a is **unverified** here.

### Merging the fork's four systems: checklist

For each system, in this order (gossip first — it gates the other three; questing last):

1. Diff the fork's handler against the classic one here. Every changed line should map to a
   row above or be explained; a change that maps to nothing is either a real difference this
   table missed (add it, with evidence) or tooling error (drop it).
2. Check opcode numbers against `net/protocol_systems.hpp`; renumber there, once, if needed.
3. Prove layouts with a captured packet (packet log) or a fixture test in the style of
   `net/tests/lootroll_test.cpp` — bytes in, state out — before wiring UI. A layout taken on
   faith from either side is how "may have been a tooling error" happens.
4. Land the Wrath handler behind the seam: replace the hold-back routing for that system's
   opcodes only, classic path untouched, classic tests still green.
5. Telling real change from error, concretely: a real protocol change is corroborated by at
   least two of {this table's known/likely rows, a 3.3.5a reference implementation's handler,
   a captured packet that only parses one way}. A change corroborated by none — especially one
   that also alters classic behaviour, reorders fields without a desync to explain, or "fixes"
   a system by changing shared code (update fields, item query, guid reading) — is treated as
   error until proven otherwise. Shared-code changes land separately, first, with their own
   tests, because they are the ones that break all four systems at once.

## Data revisions are per-version

Classic revisions continue from 24 upward under the existing rules (bump both constants,
small reconverts ship an update script). Wrath revisions start at 1 in their own sequence.
A revision number therefore means nothing without its version tag, and the client compares
against the chosen profile's minimum only. Update overlays are version-scoped for the same
reason: a Wrath overlay's "revision 2" must never lay over classic data because the numbers
line up. When a format change affects both versions, each side bumps its own sequence; the
small-reconvert script rule applies per version, and its script writes into that version's
folder.

## Merging the Wrath side

[WRATH_MERGE.md](WRATH_MERGE.md) is the practical guide for the Wrath developer: PRs
target the long-lived `wrath-merge` test branch (same CI; both versions boot-tested
there; merges to `main` only when classic and Wrath both pass), one system or one
shared change per PR, stamping, side files, settings classification, and the release
rules. This document stays the design record; that one is the how-to.

## Shared vs per-version (merge map)

- **Shared:** pack format + reader, streamer, renderer, terrain/collision, animation, UI
  framework, converter core (MPQ/DBC/ADT/M2/WMO reading), release rules.
- **Per-version:** protocol/login (`net/`), the loot/trade/gossip/quest protocol variants,
  update-field tables, spell/talent/item data semantics, DBC layouts the
  converter reads, offline world (classic), side-file tables, data revisions, converted data
  itself.
- **Watch out:** map ids, display ids, spell ids and filenames all overlap between versions.
  Any cache or table keyed by id alone must also key on the profile once both versions can
  run in one build — or be flushed when the version changes (the version is chosen once at
  startup today, which keeps this simple: one process, one version).
