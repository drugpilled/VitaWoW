# Contributing to WoWVita

New contributors: start with the plain-language [contribution guide](docs/CONTRIBUTING_GUIDE.md)
(what the project is, ways to help, setup, branch targeting, parity expectations). This page is the
rules restated.

Every commit and pull request, by a person or an AI agent, follows the release rules in [CLAUDE.md](CLAUDE.md)
(the same text is in [AGENTS.md](AGENTS.md)). The **Release rules** workflow (`.github/workflows/release-rules.yml`,
`tools/check_release_rules.py`) checks pull requests and pushes to `main`/`wrath-merge` and fails when a rule is broken.

## In short

| You changed | You must |
|---|---|
| Anything players get: `game/source`, `net` (not `net/tests`), `common`, `converter/src`, `data` | Add or update an entry in `game/source/changelog.hpp` (newest first, exactly five entries). Entries are short and about the player experience only ("the bug which did X is gone") - no internals, commands or developer detail; a technical/developer-only change gets no entry. Every entry ends with the reconvert line: no reconvert, update script, or full reconvert |
| What the converter writes: `converter/src`, `common/w3d_format.h` | Raise both constants of the affected version's revision pair in `common/w3d_format.h` (classic: `W3D_CLASSIC_DATA_REVISION`/`W3D_CLASSIC_MIN_DATA_REVISION`; Wrath: `W3D_WRATH_DATA_REVISION`/`W3D_WRATH_MIN_DATA_REVISION`), and nothing else: the client then shows that version's players "Your converted game data is outdated. Please reconvert with the latest converter." |
| Anything, in a pull request | Keep one line `Reconvert needed: yes` or `Reconvert needed: no` in the description (the template has it) |
| A reconvert that changes only one data category or a subset of the packs (creature models, texts, maps, grass) | Ship an update script in the same PR (`tools/windows/updates/update-<thing>-r<revision>-vita.cmd`, like the existing ones) that updates just that data - usually an update overlay (`commonu-<category>.w3dp` / `map<ID>u-<category>.w3dp`, its own slot per category) with only the changed entries, stating the exact base revision it applies on top of and crediting exactly the next one (a map+common pair applies only whole) - as a script only, no button in the converter GUI - and say `Reconvert scope: small (script: tools/windows/updates/update-<thing>-r<revision>-vita.cmd)` in the description. A reconvert that changes everything says `Reconvert scope: full (<why>)` instead and needs no script |

## Opting out (only when players see no difference)

| Rule | Commit-message line (each such commit) | Pull-request label |
|---|---|---|
| Changelog | `Changelog: none (<why>)` | `no-player-impact` |
| Data revision | `Reconvert: not needed (<why>)` | `no-reconvert` |

The offline world pack (`data/offline_ek.w3do`) ships with the game and is not converted data: changing it needs a
changelog entry but no reconvert.

Check a range locally before pushing: `python3 tools/check_release_rules.py <base> HEAD`, where
`<base>` is `origin/main` for classic work or `upstream/wrath-merge` for Wrath work (below).

## Merging the Wrath version

One VPK runs either classic (1.12.1) or Wrath (3.3.5a) data — see
[docs/GAME_VERSIONS.md](docs/GAME_VERSIONS.md) for the design and
[docs/WRATH_MERGE.md](docs/WRATH_MERGE.md) for how Wrath work lands: pull requests target
the `wrath-merge` test branch first, one system or one shared change at a time, and the
branch merges to `main` only when both versions pass.

## Contributing as a fork / outside contributor

You do not need write access to help. The flow is the usual fork flow:

1. **Fork** this repository on GitHub, then clone your fork. A fork only copies `main`
   by default, so add this repo as `upstream`
   (`git remote add upstream https://github.com/drugpilled/VitaWoW.git`) and fetch the
   branch you need from it (`git fetch upstream main wrath-merge`).
2. **Branch from the right base:** classic/offline work (including a classic bugfix in
   shared code) branches from `upstream/main`; Wrath work and Wrath-enabling shared
   changes branch from `upstream/wrath-merge` (the test branch) — but only once that
   branch contains the version-detection groundwork (`common/game_version.h`); before
   that it predates the foundation and must be updated from `main` first (see
   docs/WRATH_MERGE.md). Keep one system or one shared change per branch — small PRs
   get reviewed, giant ones stall.
3. **Push to your fork and open a pull request** back here, targeting that same base
   (`main` for classic, `wrath-merge` for Wrath). The PR template asks which version
   the change is for and, for shared code, whether both versions were booted — answer
   plainly, including what you could not test.
4. **CI runs on your PR** (see "Which checks a fork PR gets" below; a first-time
   contributor's first PR waits for the maintainer to approve the workflow run).
   Fork contributors cannot apply labels, so name the labels that apply in the PR
   description and use the commit-message opt-out lines above instead of the
   `no-player-impact`/`no-reconvert` labels. The Release rules
   check enforces the changelog/reconvert rules above; the other workflows build and test.
   Fix failures on your PR branch and push again — never weaken a check to get green. If a
   check fails on code you did not touch, say so in the PR and show it failing on the base
   branch too.
5. **Review:** the maintainer merges. If your branch conflicts after something else
   merges, merge the base branch into your branch and resolve there — same PR, never a
   recreated one. (The changelog holds exactly five entries, so parallel PRs conflict
   there by design; keep your entry newest and keep merged entries.)

If you are invited as a collaborator, the same flow applies, except you may push
branches here directly and assign/label issues (below). Branch rules require green CI and a
review before merging, and nobody can approve their own pull request; the maintainer merges.

## Which checks a fork PR gets

Every workflow except one runs on `pull_request` as well as `push`, path-filtered the same
way, so a fork PR gets: Release rules, Vita build, Windows converter, host regression,
glue/terrain/animation/footwear/lighting/performance regressions, item tooltip and UI
renders (each only when its paths are touched). The Vita and converter workflows are
build-only on PRs: their publishing/signing/release steps are gated to `refs/heads/main`,
and fork PRs receive no secrets and a read-only token regardless of a workflow's
`permissions:` block. The one exception is `tram-data.yml`: it is a data-candidate
generator (downloads a world database, exports a candidate pack, publishes on `main`), not
a check, so it deliberately has no PR trigger.

## Labels

| Label | Means |
|---|---|
| `version: classic` | Classic 1.12.1 (online or offline) |
| `version: wrath` | Wrath of the Lich King 3.3.5a |
| `area: protocol` | Network packets / server protocol (per-version differences live here) |
| `needs: device test` | Code is in; someone must verify it on a real Vita |
| `needs: reconvert check` | Converter output changed; someone must reconvert and confirm |
| `no-player-impact` | PR opt-out: changelog rule does not apply (see above) |
| `no-reconvert` | PR opt-out: converter touched, output unchanged (see above) |

Bug and feature forms ask for the game version up front; whoever triages applies the
matching `version:` label so reports reach the right person.

## Responding to bug reports

- **Claim before you dig:** comment on the issue that you are looking at it (and assign
  yourself if you are a collaborator), so two people do not chase the same report.
- **Label the version** (`version: classic` / `version: wrath`) from the report form,
  plus `area: protocol` when it smells like packets, and `needs: device test` /
  `needs: reconvert check` when verification needs hardware or a reconvert.
- **Ask for the missing piece, not everything:** version, online vs offline, data
  revision, folder layout, and the log files named in the form are what usually pin a
  bug down. If the reporter is on the other game version, hand it over with a comment
  rather than closing it.
- **Close with the fix:** link the PR that fixes it (`Fixes #NNN` in the PR), and say
  whether players need a reconvert or just a new VPK. If it cannot be reproduced, say
  what was tried and what detail would pin it down instead of guessing.
