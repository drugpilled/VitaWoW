# WoWVita - rules for every change (people and agents)

These are mandatory for every commit and pull request, whoever makes it. CI enforces them
(`.github/workflows/release-rules.yml`, `tools/check_release_rules.py`). AGENTS.md is an identical copy of this file
(CI checks it); CONTRIBUTING.md and `.github/pull_request_template.md` restate the rules for people.

1. **Changelog.** Any change players get (game/source, net outside net/tests, common, converter/src, data) adds or
   updates an entry in `game/source/changelog.hpp` in the same push or pull request: newest first, exactly five entries
   (drop the oldest). A change players never see (refactor, test or tool fix) puts a line
   `Changelog: none (<why>)` in its commit message instead.
2. **"Data outdated, please reconvert".** Any change to what the converter writes (converter/src, common/w3d_format.h)
   raises both `W3D_DATA_REVISION` and `W3D_MIN_DATA_REVISION` in `common/w3d_format.h`. The client then shows
   "Your converted game data is outdated. Please reconvert with the latest converter." to anyone on older data. The
   newest changelog entry must then say the data must be reconverted. A converter change that leaves its output
   unchanged puts a line `Reconvert: not needed (<why>)` in its commit message instead.
3. **Reports.** Every report of shipped work says whether a reconvert is needed. A pull request says it in one line of
   its description, `Reconvert needed: yes` or `Reconvert needed: no` (CI checks it; yes is required when
   `W3D_MIN_DATA_REVISION` goes up). The offline world pack
   (`data/offline_ek.w3do`) ships with the game and is not converted data: changing it needs no reconvert.
4. **Opt-outs** are only for changes players cannot notice. In a pull request the labels `no-player-impact` (rule 1)
   and `no-reconvert` (rule 2) work like the commit-message lines. Check before pushing:
   `python3 tools/check_release_rules.py origin/main HEAD`.
5. **Branches.** Commit straight to `main` when a change is done; do not open long-lived feature branches. If a
   session's tooling forces a working branch (for example `claude/...`), merge it into `main` as soon as the work is
   pushed and delete the branch afterwards. Never leave a branch behind whose work is already on `main`. The only
   standing branches besides `main` are the CI output branches `builds` and `builds-converter`, which the workflows
   force-push.
