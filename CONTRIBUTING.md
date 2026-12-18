# Contributing to WoWVita

Every commit and pull request, by a person or an AI agent, follows the release rules in [CLAUDE.md](CLAUDE.md)
(the same text is in [AGENTS.md](AGENTS.md)). The **Release rules** workflow (`.github/workflows/release-rules.yml`,
`tools/check_release_rules.py`) checks every push and pull request and fails when a rule is broken.

## In short

| You changed | You must |
|---|---|
| Anything players get: `game/source`, `net` (not `net/tests`), `common`, `converter/src`, `data` | Add or update an entry in `game/source/changelog.hpp` (newest first, exactly five entries) |
| What the converter writes: `converter/src`, `common/w3d_format.h` | Raise `W3D_DATA_REVISION` and `W3D_MIN_DATA_REVISION` in `common/w3d_format.h`, and say "reconvert" in the newest changelog entry. The client then shows "Your converted game data is outdated. Please reconvert with the latest converter." |
| Anything, in a pull request | Keep one line `Reconvert needed: yes` or `Reconvert needed: no` in the description (the template has it) |

## Opting out (only when players see no difference)

| Rule | Commit-message line (each such commit) | Pull-request label |
|---|---|---|
| Changelog | `Changelog: none (<why>)` | `no-player-impact` |
| Data revision | `Reconvert: not needed (<why>)` | `no-reconvert` |

The offline world pack (`data/offline_ek.w3do`) ships with the game and is not converted data: changing it needs a
changelog entry but no reconvert.

Check a range locally before pushing: `python3 tools/check_release_rules.py origin/main HEAD`.
