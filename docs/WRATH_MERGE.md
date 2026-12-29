# Merging the Wrath version in: a guide for the Wrath developer

Welcome. This repo is becoming one game (one VPK) that runs either classic era (1.12.1,
online + offline) or Wrath of the Lich King (3.3.5a, online) depending on which converted
data the player supplies. Your Wrath work merges into it piece by piece. This page is
everything you need to open those pull requests. The design behind it is in
[GAME_VERSIONS.md](GAME_VERSIONS.md); the release rules every PR follows are in
[AGENTS.md](../AGENTS.md) / [CONTRIBUTING.md](../CONTRIBUTING.md). If anything here
contradicts those, those win — and tell us, so this page gets fixed.

## Getting set up

1. **Fork this repo** on GitHub and clone your fork. You do not need write access to
   submit work; if you are invited as a collaborator later, the flow stays the same
   except you can also assign and label issues. A fork only copies `main` by default,
   so add this repo as `upstream` and fetch the test branch from it:
   `git remote add upstream https://github.com/drugpilled/VitaWoW.git` then
   `git fetch upstream wrath-merge`.
2. **Hard gate first:** `wrath-merge` must contain the version-detection groundwork
   (check `common/game_version.h` exists on it). The branch was created before that
   groundwork merged to `main`; until `main` has been merged into `wrath-merge`,
   do not base work on it — ask for it to be updated instead. Once it contains the
   groundwork, **branch from `upstream/wrath-merge`** for every piece of Wrath work
   (one system or one shared change per branch), push to your fork, and open the PR
   targeting `wrath-merge` — not `main`. The PR template walks you through the
   version and reconvert questions; CONTRIBUTING.md has the general contributor flow.
3. **Labels:** `version: wrath` is yours, `version: classic` is the classic side,
   `area: protocol` for packet work, `needs: device test` when a fix needs a real
   Vita, `needs: reconvert check` when converter output changed and someone must
   reconvert to confirm. Apply them to your PRs and to issues you triage.
4. **Bug reports:** the report form asks for game version, online/offline, data
   revision and folder layout, so Wrath reports should be recognisable at a glance.
   Claim one by commenting (assign yourself if you are a collaborator) before digging,
   ask for / apply (collaborators) the `version: wrath` label, and close it by linking the fixing PR — saying whether
   players need a reconvert or just a new VPK. A classic report that lands on you gets
   handed over with a comment, not closed.
5. **CI** runs on every PR, including fork PRs (a first-time contributor's first PR
   waits for the maintainer to approve the workflow run — that approval is expected,
   not a failure) (CONTRIBUTING.md lists exactly which checks
   a fork PR gets; the Vita/converter workflows are build-only there, publishing is gated to
   `main`). Fix failures on your branch; if a check fails on code you did not touch, show it
   failing on `wrath-merge` too and say so in the PR. Branch rules require green CI and a
   review before merging, and nobody can approve their own pull request; the maintainer merges.

## The test branch: `wrath-merge`

Integration happens on a long-lived test branch first, not on `main`:

1. **Your PRs target `wrath-merge`**, not `main`. One system or one shared change per PR
   (below), so each can be reviewed, tested, and reverted on its own.
2. `wrath-merge` runs the same CI checks as `main`. Keep it green; fix failures on your
   PR branch, never by weakening a check.
3. Before a PR merges into `wrath-merge`, classic must still boot and play (online and
   offline) — a change that fixes Wrath by breaking classic is not done. Wrath itself
   cannot boot from the picker until `supportedInBuild` flips last (below), so for the
   per-system PRs before that flip: device-test your system by flipping
   `supportedInBuild` locally, do not commit the flip, and say in the PR what you
   tested that way (or check the template's could-not-test box and say why). Once the
   flip has landed, both versions booting is the bar for every PR.
4. When classic and Wrath both pass on `wrath-merge`, the branch merges to `main` as one
   reviewed step. Until then, `main` stays the shippable classic game.
5. Keep `wrath-merge` current: merge `main` into it regularly (or ask), so the final merge
   is small. If your PR branch conflicts with `wrath-merge`, merge `wrath-merge` into
   your branch and resolve there — same PR, never a recreated one.
6. Sequencing/bootstrap: the version-detection groundwork lands on `main` first.
   `wrath-merge` already exists but predates that groundwork, so the hard gate in
   Getting set up applies: `main` is merged into `wrath-merge` immediately after the
   groundwork lands and regularly after, and every Wrath PR targets `wrath-merge`
   from then on. That first groundwork PR is the only bootstrap exception.

## How the game tells the versions apart (already built)

- Every converted pack is stamped with its game version in the pack header (classic = 1,
  Wrath = 2; unstamped legacy packs read as classic). **Your converter output must stamp
  Wrath** — pass `--game-version wrath` or stamp it in your conversion paths. A pack
  stamped with the wrong version is worse than an unstamped one.
- Player layout: `ux0:data/wowvita/classic/` and `ux0:data/wowvita/wrath/`, side by side,
  each holding that version's data files. Your converter should spit out a drop-in
  `wrath/` folder, like classic's converter makes `classic/`. Loose data in the root is
  auto-detected from its stamp either way, so nobody is forced into folders.
- The login screen has a Classic | Wrath picker above the Changelog button. Wrath is
  greyed out until your code lands; flip `supportedInBuild` in the Wrath profile
  (`common/game_version.h`) **last**, once login/world routing and every protocol system are
  in and both versions boot — then the picker enables itself when Wrath data is present.
  Switching applies on the next start. (A saved preference this build cannot run — absent,
  unsupported or broken data — falls back to the one usable version with a notice, and only
  one version's data present runs automatically, so flipping early/late cannot trap a
  player. Broken chosen data likewise steps over to the other usable version; startup stops
  only when nothing usable remains, naming what was found and broken.)
- Everything version-shaped reads the profile in `common/game_version.h`: protocol build
  (5875 / 12340), data folder, minimum data revision, offline support, and the per-system
  protocol variants. Add Wrath answers there instead of hard-coding Wrath anywhere else.
- Mixed data (classic map beside a Wrath pool) is refused with a plain message. Keep it
  that way: never make the client guess. The one deliberate exception is a wrong-version
  extras overlay (`commonx.w3dp`/`map<ID>x.w3dp`), which is ignored and logged like a stale
  update overlay — extras only add entries, so ignoring loses grass/skies instead of
  bricking startup.

## Your side files

Everything converted lives with its version, under `wrath/`: map packs, `common.w3dp`,
and the side files that are not packs (`ui.w3dp`, `questdb.bin`, spell/text tables,
`sound/`, `sky.txt`, language tables, …). Read them through `datapaths::dataFile(name)`
(`common/save_paths.h`) — it reads from the running version's folder. **Side files are
never borrowed across versions:** a known side file missing from `wrath/` but present in
the root or `classic/` is a startup error naming the file and both folders (the other
usable version runs instead when there is one), because borrowing it would mask exactly
the missing Wrath file that needs fixing. The one allowed borrow is the legacy half-moved
classic install (classic from `classic/`, side files loose in the root, root packs classic
or absent) — Wrath has no equivalent: your converter output must be a complete drop-in
`wrath/` folder, side files included. A file absent everywhere is not that error (several
tables are optional), but if classic's copy exists and Wrath's does not, that is the error
working as intended: produce the Wrath file. Do not read converted files from a hard-coded
root path: the same filename exists in both versions with different content. Side files are
folder-scoped, not tag-checked, except `ui.w3dp`/`ui_maps.w3dp`, which carry a PINF tag the
client checks at open (legacy, no PINF, reads as classic — so your converter must stamp
`wrath` into its ui packs too). Bundled fallbacks obey the same rule: the VPK's
`questdb.bin` and offline world are classic data and are never used under Wrath.

## Settings and saves: save where it applies

Player files live under `ux0:data/wowvita/saves/`:

```
saves/
  pad.txt            shared: display / input / interface settings
  game_version.txt   shared: the picker preference
  classic/           classic's own: login.cfg, hotbars, quest watch, offline saves
  wrath/             Wrath's own: login.cfg, hotbars, quest watch, ...
```

The rule: **a setting that means the same in both versions is shared; anything belonging
to one version goes in that version's folder.** Server/account/realm/last character
(`login.cfg`), per-character hotbar layouts (`bars_<key>.txt`), companion keys
(`companion_keys_<key>.txt`), quest watch and the transport cache are per-version. The
offline world is classic-only, so its saves live in `saves/classic/`. Use
`savepaths::versionFile(name)` for per-version files and `savepaths::saveFile(name)` only
for shared ones; `savepaths::classify(name)` encodes the split (unknown names are
per-version — the safe side). Existing players' flat `saves/` files are all classic and
migrate into `saves/classic/` automatically, nothing overwritten; per-character legacy
files are adopted only by a classic run (flat `saves/` first, then the root), so a Wrath
run never steals classic's state. Never read or write the other version's folder.
Rollback note for players: an older build looks for flat `saves/` files and loose root
data, so downgrading after migration means copying `saves/classic/*` back by hand.

## Protocol systems: one at a time, behind the seams

Looting, trading, talking to NPCs (gossip) and questing all changed between 1.12.1 and
3.3.5a, and item data (item query response, item push, vendor lists) is a fifth,
cross-cutting seam — `CMSG_OPEN_ITEM` rides with loot, since it opens a loot window. Each
already has a seam: the profile declares which variant a system speaks, and a system
declared Wrath is held back from the classic parsers until its Wrath handler lands. Land
them **one PR each, in this order: gossip first** (it gates the others), then item, loot
and trade, **questing last** (it changed the most). GAME_VERSIONS.md has the
per-system table of what is known/likely/unverified to differ, and the checklist for
telling a real protocol change from a tooling error — every changed line in your handler
should map to that table or be explained in the PR. Prove packet layouts with a captured
packet or a fixture test (bytes in, state out, like `net/tests/lootroll_test.cpp`)
before wiring UI.

Shared code (update-field tables, item query parsing, GUID reading) is where one wrong
change breaks every system at once. **Shared-code changes land as their own PR, before the
system that needs them, with their own tests** — never folded into a system PR. Their base
is `wrath-merge`, like every Wrath PR (the only exception was the bootstrap groundwork that
created the branch, which landed on `main`). Classic and offline must behave exactly as
before after a shared change; if a shared change needs a version branch, branch on the
profile, not on a global flag.

## Login, character creation, and your converter

Three more places where 3.3.5a is not just classic with a different build number.
None of these is built yet; each lands as its own PR on `wrath-merge`, like the
protocol systems.

- **Auth and login.** Route on the profile's `clientBuild` (5875 / 12340), but expect
  more than the number to differ: realm-list and session handling are not identical
  between the versions. Say in the PR where your login flow first diverges from
  classic's, and keep the classic path behaviour-identical when classic data is
  running. Offline is hidden/disabled under Wrath, never entered and failed inside.
- **Character creation.** The classic creation screen will happily offer options Wrath
  does not have, and cannot offer ones it does (Death Knights, the newer races/classes,
  different creation data). Gate creation options on the profile; do not special-case
  them in shared UI code. Character list and creation packets are per-version, like
  `login.cfg` already is.
- **Converter input.** Wrath game data comes with a patch chain classic does not have
  (base archives plus patch and locale archives, later ones winning). Your converter
  paths must read the chain in the right order, stamp every output `wrath`, and spit
  out the drop-in `wrath/` folder. If a file exists in both a base and a patch archive,
  the patch copy is the one players see — converting the base copy ships stale data
  that looks like a client bug.

One cross-cutting warning, from GAME_VERSIONS.md: map, display, spell and item ids
overlap between versions with different meanings. Any cache or table keyed by id alone
must key on the version too, or be flushed on version change. Today the version is
chosen once at startup, which keeps this simple; do not add a cache that assumes it
stays that way without saying so.

## What not to touch

- Classic/offline behaviour. If your change alters what a classic player sees, it needs
  its own justification and its own PR — "Wrath needed it" is handled by the profile.
- The offline world (`net/offline/`, offline saves): classic-only. Offline stays disabled
  for Wrath until someone builds a Wrath offline world; don't stub it into existence.
- Data revision numbers of the other version (below).
- The fourth CPU core. It is already built and shared: optional, off by default, never
  mandatory (`platform/include/cpu_affinity.h`, the settings toggle, CapUnlocker
  detection). Do not add a second fourth-core path, force it on, or change thread
  affinity outside that module — if Wrath needs different threading, extend the shared
  module in its own PR so both versions keep one setup.
- The version detection, picker, and pack validation — extend through the profile
  instead. If they genuinely block you, say so in the PR rather than routing around them.

## Revisions, reconverts, changelog (the release rules)

Full text in AGENTS.md; the parts that bite during the merge:

- **Revisions are per-version.** Classic continues from 24
  (`W3D_CLASSIC_DATA_REVISION`/`W3D_CLASSIC_MIN_DATA_REVISION`); Wrath starts at 1
  (`W3D_WRATH_DATA_REVISION`/`W3D_WRATH_MIN_DATA_REVISION`). A revision number means nothing
  without its version stamp. Changing what your converter writes raises **Wrath's** pair,
  never classic's — and the reverse. The converter stamps by `--game-version`, and the
  release-rules checker checks both pairs (it cannot tell which version a change affects,
  so naming the right pair is on you).
- **Small reconverts ship an update script.** If a reconvert changes only one data
  category, the same PR ships `tools/windows/updates/update-<thing>-r<revision>-vita.cmd` that updates just
  that data (usually an update overlay pack with only the changed entries, in its own
  category slot, stating the exact base revision it applies on and crediting exactly the
  next one; a map+common pair applies only whole). Overlays are version-scoped and write into that
  version's folder. A reconvert that changes everything says why instead.
- **Changelog:** player-facing changes add/update an entry in
  `game/source/changelog.hpp`, newest first, **exactly five entries** — this file
  conflicts between parallel PRs by design; resolve by keeping your entry newest and
  keeping merged entries. Invisible changes put `Changelog: none (<why>)` in the commit.
- **Every PR description** carries one line, exactly: `Reconvert needed: yes` or
  `Reconvert needed: no` — plus, when yes, one line `Reconvert scope: small (script:
  tools/windows/updates/update-<thing>-r<revision>-vita.cmd)` or `Reconvert scope: full (<why>)`. CI checks
  both, and checks the named script is actually in the PR.
- Check before pushing: `python3 tools/check_release_rules.py upstream/wrath-merge HEAD`
  (from a fork, `origin` is your fork and has no `wrath-merge` until you fetch it).

## Checklist for every PR

- [ ] Targets `wrath-merge`; one system or one shared change, nothing else riding along.
- [ ] Classic still boots and plays (online + offline); Wrath tested as far as the
      current build allows (local `supportedInBuild` flip, uncommitted, before the
      flip lands; both booting after it).
- [ ] Converted output stamped `wrath`; side files read via `datapaths::dataFile`.
- [ ] Player files via `savepaths::versionFile` / shared only where it applies.
- [ ] Packet layouts proven by capture or fixture test; changed lines map to the
      GAME_VERSIONS.md table or are explained.
- [ ] Tests added for the new behaviour; existing classic tests still green.
- [ ] Changelog entry (exactly five) or `Changelog: none (<why>)`.
- [ ] `Reconvert needed: yes/no` line, and the scope line when yes.
- [ ] PR description says plainly: what changed, what is deliberately left out, what is
      unverified, and what to check on device.
