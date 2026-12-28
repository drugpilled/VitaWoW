# WoWVita - rules for every change (people and agents)

These are mandatory for every commit and pull request, whoever makes it. CI enforces them
(`.github/workflows/release-rules.yml`, `tools/check_release_rules.py`). AGENTS.md is an identical copy of this file
(CI checks it); CONTRIBUTING.md and `.github/pull_request_template.md` restate the rules for people.

1. **Changelog.** Any change players get (game/source, net outside net/tests, common, converter/src, data) adds or
   updates an entry in `game/source/changelog.hpp` in the same push or pull request: newest first, exactly five entries
   (drop the oldest). A change players never see (refactor, test or tool fix) puts a line
   `Changelog: none (<why>)` in its commit message instead.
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
   `tools/windows/` (named `update-<thing>-vita.cmd`, like the existing ones; a shell equivalent in `tools/` when
   practical) that updates just that data: it finds the converter and the player's game data, runs only the partial
   conversion into a new folder, touches nothing the player already has, says what it made and where to copy it, and
   fails without corrupting existing packs. The usual mechanism is an update overlay (`commonu-<category>.w3dp` /
   `map<ID>u-<category>.w3dp`, `W3D_PACK_UPDATE`): only the changed entries, laid over the existing conversion by
   the client, in the category's own slot (sequential small updates compose, never overwrite each other),
   stating the EXACT base revision it applies on top of and crediting exactly the next one - a map+common pair
   applies only whole, the map half's PINF must name its map, only the category's entry types may replace
   entries, and data at any other revision still gets the reconvert notice instead of silently skipping
   revisions. The converter GUI offers the same small updates as buttons, not only the scripts. A reconvert that genuinely changes everything
   (format change, every pack) needs no script. Either way the pull request description carries one line:
   `Reconvert scope: small (script: tools/windows/update-<thing>-vita.cmd)` or `Reconvert scope: full (<why>)`
   whenever it says `Reconvert needed: yes` (CI checks it).
6. **Wrath work** follows `docs/WRATH_MERGE.md` (design: `docs/GAME_VERSIONS.md`): PRs target the `wrath-merge`
   test branch, one system or one shared change per PR, shared-code changes first in their own PR, and
   `supportedInBuild` flips last. Classic/offline work targets `main` as before.

# Code graph (Graphify, optional)

[Graphify](https://github.com/Graphify-Labs/graphify) indexes the code locally (no API key, nothing uploaded) so that
"who calls this" and "what is in this file" can be asked without reading files. It is a lookup aid, not a required step.

- **Install once per machine or container:** `uv tool install graphifyy` (two y's). Skip `graphify install`: its skill
  and hooks tell the agent to ask the graph first for every question, which the trial below does not support.
- **Build** (about 35 s): `graphify extract . --code-only`. **Refresh** after edits or a pull: `graphify update .`.
- **Output** goes to `graphify-out/` (about 80 MB, git-ignored). Never commit it. `.graphifyignore` lists what is skipped.
- **Use** for a name you already know: `graphify def NAME`, `graphify callers NAME`, `graphify callees NAME`,
  `graphify outline FILE`. If a name is ambiguous, use `FILE:NAME`.
- **Do not use** `graphify query "<plain question>"` to find where a feature lives: it returned about 1,600 tokens of
  unrelated names in the trial. Use grep for that, and for strings and comments.
- **Do not trust it as complete.** The graph itself lacked about 80 % of the calls to 12 functions we checked (mostly
  calls in tests). `callers` finds more by text search ("graph-miss" lines); do not count on that elsewhere. Before
  changing a signature or deleting code, grep as well. `outline` of `offline_core.hpp` prints 190 KB: grep it instead.
- **Trial (2026-12-28):** locating the #358 crowd-limit fix, once each way, at 4 bytes a token: about 5,400 tokens with
  grep, 6,000 with the graph, or 4,400 without the failed plain question. The source still has to be read.
