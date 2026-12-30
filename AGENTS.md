# WoWVita - rules for every change (people and agents)

These are mandatory for every commit and pull request, whoever makes it. CI enforces them
(`.github/workflows/release-rules.yml`, `tools/check_release_rules.py`). AGENTS.md is an identical copy of this file
(CI checks it); CONTRIBUTING.md and `.github/pull_request_template.md` restate the rules for people.

1. **Changelog.** Any change players get (game/source, net outside net/tests, common, converter/src, data) adds or
   updates an entry in `game/source/changelog.hpp` in the same push or pull request: newest first, exactly five entries
   (drop the oldest). A change players never see (refactor, test or tool fix) puts a line
   `Changelog: none (<why>)` in its commit message instead.
   Entries are for players, about the player experience only, and short: what changed for them,
   e.g. "the bug which did X is gone". No internals, mechanisms, commands, file names or
   developer detail. A highly technical or developer-only change gets no entry at all -
   `Changelog: none (<why>)` - never a litany explaining it to players.
   Every entry ends with the reconvert line, in player words: "No reconvert needed.",
   "Reconvert needed: run the update script <name>." for a small reconvert, or
   "Full reconvert needed." when everything must be reconverted.
2. **"Data outdated, please reconvert".** Data revisions are per game version. Any change to what the converter
   writes (converter/src, common/w3d_format.h) raises both constants of the affected version's pair in
   `common/w3d_format.h` - classic: `W3D_CLASSIC_DATA_REVISION` / `W3D_CLASSIC_MIN_DATA_REVISION`; Wrath:
   `W3D_WRATH_DATA_REVISION` / `W3D_WRATH_MIN_DATA_REVISION` (both pairs when both versions' output changes; the
   checker requires at least one pair to rise together, naming the right pair is on the author). That is the whole
   mechanism: the client shows its pop-up "Your converted game data is outdated. Please reconvert with the latest
   converter." to that version's players on older data (the changelog does not carry this notice). A converter change
   that leaves its output unchanged puts a line `Reconvert: not needed (<why>)` in its commit message instead.
3. **Reports.** Every report of shipped work says whether a reconvert is needed. A pull request says it in one line of
   its description, `Reconvert needed: yes` or `Reconvert needed: no` (CI checks it; yes is required when either
   version's minimum data revision goes up). The offline world pack
   (`data/offline_ek.w3do`) ships with the game and is not converted data: changing it needs no reconvert.
4. **Opt-outs** are only for changes players cannot notice. In a pull request the labels `no-player-impact` (rule 1)
   and `no-reconvert` (rule 2) work like the commit-message lines. Check before pushing:
   `python3 tools/check_release_rules.py origin/main HEAD`.
5. **Small reconverts ship an update script.** When a reconvert changes only one data category or a subset of the
   packs (creature models, texts, maps, grass - not the whole world), the same pull request provides a script in
   `tools/windows/updates/` (named `update-<thing>-r<revision>-vita.cmd` for the data revision it updates to, like the existing ones; only the five newest update scripts are kept there - adding one past five removes the oldest, so the download zip carries them in their own `updates/` folder; a shell equivalent in `tools/` when
   practical) that updates just that data: it finds the converter and the player's game data, runs only the partial
   conversion into a new folder, touches nothing the player already has, says what it made and where to copy it, and
   fails without corrupting existing packs. The usual mechanism is an update overlay (`commonu-<category>.w3dp` /
   `map<ID>u-<category>.w3dp`, `W3D_PACK_UPDATE`): only the changed entries, laid over the existing conversion by
   the client, in the category's own slot (sequential small updates compose, never overwrite each other),
   stating the EXACT base revision it applies on top of and crediting exactly the next one - a map+common pair
   applies only whole, the map half's PINF must name its map, only the category's entry types may replace
   entries, and data at any other revision still gets the reconvert notice instead of silently skipping
   revisions. Small updates are scripts only: no button or other control for them in the converter GUI. A reconvert that genuinely changes everything
   (format change, every pack) needs no script. Either way the pull request description carries one line:
   `Reconvert scope: small (script: tools/windows/updates/update-<thing>-r<revision>-vita.cmd)` or `Reconvert scope: full (<why>)`
   whenever it says `Reconvert needed: yes` (CI checks it).
6. **Wrath work** follows `docs/WRATH_MERGE.md` (design: `docs/GAME_VERSIONS.md`): PRs target the `wrath-merge`
   test branch, one system or one shared change per PR, shared-code changes first in their own PR, and
   `supportedInBuild` flips last. Classic/offline work targets `main` as before.
