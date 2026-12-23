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

```
ux0:data/wowvita/
  map0.w3dp  common.w3dp  ...     classic data in the root (every existing install; still fine)
  classic/  map0.w3dp  common.w3dp  ...   classic data, foldered (optional)
  wrath/    map0.w3dp  common.w3dp  ...   Wrath data
  saves/                          player files, shared (see below)
```

- At startup the client probes `map0.w3dp` in the root, then `classic/`, then `wrath/`, reads
  each pack's tag, and picks a version: a saved preference (`saves/game_version.txt` containing
  `classic` or `wrath`) wins when that version's data is present; otherwise classic when
  present, else Wrath. Root classic beats `classic/` classic, so an existing install behaves
  exactly as before even if a foldered copy also exists.
- The folder only says where to look; **the tag is the authority.** Wrath data copied into the
  root (the only data on the card) is detected as Wrath. Classic data in `wrath/` is detected
  as classic. Nobody has to rename anything to be understood.
- Map packs for other maps load from the chosen version's folder. Side files that are not packs
  (`ui.w3dp`, `questdb.bin`, `spelldesc.bin`, `sound/`, text tables, …) still live in the root
  for classic. Wrath's side files belong in `wrath/` when that side lands — they are
  version-shaped data with colliding names, same as the packs.
- `saves/` stays shared for now. Per-version saves/settings (characters are per-version by
  nature; hotbar layouts key on character identity) are a decision for the merge, flagged in
  the PR; nothing here moves player files.

## What happens with each kind of data

| Supplied data | Result |
|---|---|
| Classic, untagged (existing install) | Runs classic, unchanged. |
| Classic, tagged | Runs classic. |
| Wrath only | Detected and validated as Wrath. Until the Wrath code merges: a plain message naming the version and folder, then exit — never fed to the classic protocol/world code. |
| Both, foldered | Preference file chooses; default classic. |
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
support, and whether this build can run it. Anything that differs per version reads the
profile instead of hard-coding classic. That is the seam the Wrath side plugs into:

1. Stamp `wrath` in its converter paths (or pass `--game-version wrath`).
2. Flip `supportedInBuild` and route login/world on `clientBuild` (the classic protocol code
   in `net/` is 1.12.1-shaped; Wrath needs its own or a versioned layer — that is the fork's
   existing work, not new design).
3. Keep its side files under `wrath/` and its map packs loading from the profile's folder
   (already wired: `g_packDir`).
4. Offline stays classic-only (`offlineSupported`) until someone builds a Wrath offline world;
   the login flow should hide/disable offline for Wrath rather than fail inside it.

## Data revisions are per-version

Classic revisions continue from 24 upward under the existing rules (bump both constants,
small reconverts ship an update script). Wrath revisions start at 1 in their own sequence.
A revision number therefore means nothing without its version tag, and the client compares
against the chosen profile's minimum only. Update overlays are version-scoped for the same
reason: a Wrath overlay's "revision 2" must never lay over classic data because the numbers
line up. When a format change affects both versions, each side bumps its own sequence; the
small-reconvert script rule applies per version, and its script writes into that version's
folder.

## Shared vs per-version (merge map)

- **Shared:** pack format + reader, streamer, renderer, terrain/collision, animation, UI
  framework, converter core (MPQ/DBC/ADT/M2/WMO reading), release rules.
- **Per-version:** protocol/login (`net/`), spell/talent/item data semantics, DBC layouts the
  converter reads, offline world (classic), side-file tables, data revisions, converted data
  itself.
- **Watch out:** map ids, display ids, spell ids and filenames all overlap between versions.
  Any cache or table keyed by id alone must also key on the profile once both versions can
  run in one build — or be flushed when the version changes (the version is chosen once at
  startup today, which keeps this simple: one process, one version).
