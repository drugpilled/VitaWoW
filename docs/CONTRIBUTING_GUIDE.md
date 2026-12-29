# Contributing to WoWVita: a guide for new contributors

Welcome. This page is the plain-language tour: what the project is, how to help, and how a
change gets from your machine into the game. The binding rules live in
[AGENTS.md](../AGENTS.md) / [CLAUDE.md](../CLAUDE.md) (CI enforces them) and are restated
for people in [CONTRIBUTING.md](../CONTRIBUTING.md). If this guide and those disagree,
those win — and please tell us, so this page gets fixed.

## What this project is

WoWVita is a native PS Vita client for World of Warcraft, built by players. One VPK runs
whichever version's converted data it is given:

- **Classic era (1.12.1)** — playable today, online on 1.12.1 private servers and as a
  full single-player world that needs no server.
- **Wrath of the Lich King (3.3.5a)** — merging in from a contributor's fork. The client
  already recognises Wrath data and can hold both versions side by side; Wrath itself
  becomes playable when its code lands (the login-screen picker shows it greyed out until
  then).

No game files are included or distributed: every player converts their own client data
with the included converter. Never attach, link, or ask for Blizzard game files in issues
or pull requests.

How the two versions coexist — data tagging, folders, picker, settings split, protocol
seams — is designed in [GAME_VERSIONS.md](GAME_VERSIONS.md). How Wrath work lands is
[WRATH_MERGE.md](WRATH_MERGE.md). Read the one that matches what you want to touch.

## Ways to help

You do not need to write code, and you do not need write access to the repository.

- **Bug reports.** Use the issue form and answer its questions: game version (classic or
  Wrath), online or offline, build number, data revision, folder layout, steps to
  reproduce, what you expected. Those answers route the report to the right person.
  Attach `perf_events.txt` from `ux0:data/wowvita/` when you can. Reports must be in
  English (a translation tool is fine). One bug per issue; feature requests separate.
- **Device testing.** Fixes often need a real Vita to confirm: issues and PRs labelled
  `needs: device test` are waiting for exactly that. Say what you tested, on which Vita
  model and build, and what you saw — "still broken" plus the details beats silence.
- **Reconvert checks.** When converter output changes, someone with the game data has to
  reconvert and confirm (`needs: reconvert check`). Report what the conversion log said
  and whether the result plays.
- **Code.** Bug fixes, parity work, protocol systems, UI, converter, offline world.
  Small, single-purpose pull requests get reviewed; giant ones stall.
- **Docs.** If a page confused you, fixing it is a real contribution. Player-facing
  wording should stay plain.

## Getting set up

1. **Fork** this repository on GitHub and clone your fork. A fork copies `main` by
   default, so add this repo as `upstream` and fetch the branches you need:
   `git remote add upstream https://github.com/drugpilled/VitaWoW.git`, then
   `git fetch upstream main wrath-merge`.
2. **Build and test basics** are in [DEVELOPMENT.md](DEVELOPMENT.md): Vita build
   (VitaSDK + CMake), a headless PC test build, and the converter build. You do not need
   all three for every change — CI builds the rest on your pull request.
3. **Branch from the right base** (next section), one system or one shared change per
   branch.
4. **Push to your fork and open a pull request** back here, targeting that same base.
   The PR template asks which version the change is for and what you tested; answer
   plainly, including what you could not test.

A first-time contributor's first PR waits for the maintainer to approve the workflow
run before CI starts. That approval is expected, not a failure.

## Which branch does my work target?

| Work | Branch from / PR targets |
|---|---|
| Classic or offline work, including a classic bugfix in shared code | `main` |
| Wrath work, and shared changes made to enable Wrath | `wrath-merge` (the test branch) |

`wrath-merge` is where the Wrath merge integrates: same CI as `main`, both versions
boot-tested there, and it merges to `main` only when classic and Wrath both pass. Until
then `main` stays the shippable classic game. If your branch conflicts after something
else merges, merge the base branch into your branch and resolve there — same PR, never a
recreated one. (The in-game changelog holds exactly five entries, so parallel PRs
conflict there by design; keep your entry newest and keep merged entries.)

## The rules every pull request follows

CI checks these (the **Release rules** workflow); the full text is
[AGENTS.md](../AGENTS.md).

- **Changelog.** Anything players get (`game/source`, `net` outside `net/tests`,
  `common`, `converter/src`, `data`) adds or updates an entry in
  `game/source/changelog.hpp` in the same PR: newest first, **exactly five entries**
  (drop the oldest). A change players never see puts `Changelog: none (<why>)` in its
  commit message instead (or the `no-player-impact` label, if you can apply labels).
- **Reconvert line.** Every PR description carries one line, exactly:
  `Reconvert needed: yes` or `Reconvert needed: no`.
- **Converter output changed?** Raise both constants of the affected version's revision
  pair in `common/w3d_format.h` — classic: `W3D_CLASSIC_DATA_REVISION` /
  `W3D_CLASSIC_MIN_DATA_REVISION`; Wrath: `W3D_WRATH_DATA_REVISION` /
  `W3D_WRATH_MIN_DATA_REVISION` — never the other version's pair. That is what makes the
  client tell that version's players their data is outdated. Converter touched but
  output unchanged: `Reconvert: not needed (<why>)` in the commit (or the
  `no-reconvert` label).
- **Small reconverts ship an update script.** If a reconvert changes only one data
  category or a subset of the packs (creature models, texts, maps, grass — not the
  whole world), the same PR provides `tools/windows/updates/update-<thing>-r<revision>-vita.cmd` that
  updates just that data, and the description says
  `Reconvert scope: small (script: tools/windows/updates/update-<thing>-r<revision>-vita.cmd)`. A reconvert
  that genuinely changes everything says `Reconvert scope: full (<why>)` instead. One
  of those lines is required whenever the PR says `Reconvert needed: yes`.
- **Shared code must be checked with both versions.** If both games run your change,
  boot classic data (online and offline) and Wrath data after it, and tick what you
  actually booted in the template. Could not test one? Say which, and why — that is
  useful information, not a confession.
- **CI green, review, maintainer merges.** Checks must pass and a review is required
  before merging; you cannot approve your own PR, and the maintainer does the merging.
  Fix failures on your PR branch and push again. If a check fails on code you did not
  touch, show it failing on the base branch too and say so in the PR.

Check the release rules locally before pushing:
`python3 tools/check_release_rules.py origin/main HEAD` (use `upstream/wrath-merge`
instead of `origin/main` for Wrath work from a fork).

Fork contributors cannot apply labels, so name the labels that apply in the PR
description and use the commit-message opt-out lines instead of the labels.

## Labels

| Label | Means |
|---|---|
| `version: classic` | Classic 1.12.1 (online or offline) |
| `version: wrath` | Wrath of the Lich King 3.3.5a |
| `area: protocol` | Network packets / server protocol |
| `needs: device test` | Code is in; someone must verify it on a real Vita |
| `needs: reconvert check` | Converter output changed; someone must reconvert and confirm |
| `no-player-impact` | Changelog rule does not apply to this PR |
| `no-reconvert` | Converter touched, output unchanged |

## Responding to bug reports

- **Claim before you dig:** comment that you are looking at it (assign yourself if you
  are a collaborator), so two people do not chase the same report.
- **Label the version** from the report form, plus `area: protocol` when it smells like
  packets, and the `needs:` labels when verification needs hardware or a reconvert.
- **Ask for the missing piece, not everything:** version, online vs offline, data
  revision, folder layout, and the log files named in the form usually pin a bug down.
  A report for the other game version gets handed over with a comment, not closed.
- **Close with the fix:** link the fixing PR (`Fixes #NNN`) and say whether players
  need a reconvert or just a new VPK. If it cannot be reproduced, say what was tried
  and what detail would pin it down instead of guessing a fix.

## Where things live

| Area | Where | Notes |
|---|---|---|
| Client (rendering, UI, animation, world) | `game/source/`, tests in `game/tests/` | Shared by both versions unless it reads the version profile |
| Version profile + detection | `common/game_version.h` | The one place version-shaped answers hang: build, folder, revisions, offline support, protocol variants |
| Pack format + reader | `common/` (`w3d_format.h`, `w3d_pack_reader.hpp`) | Shared by client and converter |
| Save/settings paths | `common/save_paths.h` | Shared settings vs per-version files; side-file rules |
| Protocol / login / world session | `net/` | Classic-shaped today; Wrath systems land behind the profile seams, one at a time |
| Offline world | `net/offline/` | Classic-only |
| Converter | `converter/` | Stamps each pack with its game version; output is a drop-in `classic/` or `wrath/` folder |
| Vita platform | `platform/` | vitaGL rendering, audio, input, paths |
| Player docs | `README.md`, `docs/` | Setup, troubleshooting, single-player guide |
| Design + merge docs | `docs/GAME_VERSIONS.md`, `docs/WRATH_MERGE.md` | Read before touching version-shaped code |
| Rules + templates | `AGENTS.md`, `CONTRIBUTING.md`, `.github/` | CI enforces the rules; templates ask the questions |

Anything that differs per version reads the profile in `common/game_version.h` instead
of hard-coding classic. Map, display, spell and item ids overlap between versions with
different meanings: a cache keyed by id alone must key on the version too.

## Parity: matching the real game

Animation and behaviour work is judged against the real client's behaviour, not against
"it moves" or "the code exists". For a parity fix, expect to show:

- the exact sequence/event ids involved, when each one plays, and how variants are
  chosen — a small table against the real client and other open-source clients/viewers
  (the Wrath merge doc and GAME_VERSIONS.md show the style);
- proof from sequence/timing data or a fixture test where possible;
- what only a device test can settle, named plainly in the PR.

A player's on-device report is ground truth to explain, not something to argue with
from code or data tables. And when an earlier fix did not work, check whether it ever
actually fired on real data (a wrong tile rectangle, a cache key, a gate that never
matches) before writing another one — a log line proving the fix fired is worth more
than a second guess.

## What not to do

- **Never weaken a check to get green.** Fix the failure, or prove it pre-exists on the
  base branch.
- **Do not guess-ship a fix for an unreproduced bug** as if it were proven. Say what is
  proven, what is inferred, and what detail would pin it down; a diagnostic log line
  plus a ranked list of suspects beats a confident wrong fix.
- **Do not touch the other version's behaviour** to make yours work. Version
  differences go through the profile; classic/offline behaviour changes need their own
  justification and their own PR. Likewise, never raise the other version's data
  revision, and never borrow the other version's side files or saves.
- **Do not fold shared-code changes into a system PR.** Shared changes (update-field
  tables, item parsing, GUID reading) land separately, first, with their own tests —
  they are the ones that break every system at once.
- **Do not recreate a PR to clear a conflict.** Merge the base into your branch and
  push to the same PR.
- **Do not share game files**, converted or otherwise, and do not ask for them.

## Where the docs live

- [README.md](../README.md) — what the game is, install, updating, troubleshooting.
- [CONTRIBUTING.md](../CONTRIBUTING.md) — the release rules restated, fork flow, labels,
  bug triage.
- [AGENTS.md](../AGENTS.md) — the binding rules, exactly as CI enforces them.
- [docs/DEVELOPMENT.md](DEVELOPMENT.md) — building the client, PC test, and converter.
- [docs/VITADBG.md](VITADBG.md) — debugging and profiling on a real Vita with VitaDbg.
- [docs/GAME_VERSIONS.md](GAME_VERSIONS.md) — how one VPK runs either version; protocol
  differences and the merge checklist.
- [docs/WRATH_MERGE.md](WRATH_MERGE.md) — the practical guide for Wrath work landing
  on `wrath-merge`.
- [docs/SINGLEPLAYER.md](SINGLEPLAYER.md) — offline features for players;
  [docs/PARITY_GAPS.md](PARITY_GAPS.md) — what offline still misses vs the reference
  server.

Stuck? Open an issue or a draft PR saying where you got stuck. A clear question with
what you tried is a contribution too.
