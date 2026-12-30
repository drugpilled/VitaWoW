<!-- Release rules (CLAUDE.md / AGENTS.md / CONTRIBUTING.md). CI ("Release rules") fails the PR if these are missing. -->

## Target branch

<!-- Pick the base branch when you open the PR (GitHub lets you change it at the top):
     - Classic / offline work -> main
     - Wrath work -> wrath-merge (the test branch; it merges to main when both versions pass)
     - Shared code: a classic bugfix -> main; a change made to enable Wrath -> wrath-merge.
       Say which below. See docs/WRATH_MERGE.md. -->

- [ ] This PR targets the right branch (classic -> `main`, Wrath -> `wrath-merge`)

## Game version

- [ ] Classic (1.12.1)
- [ ] Wrath of the Lich King (3.3.5a)
- [ ] Both / shared code

<!-- Shared code only: a change both versions run must be checked with both data sets.
     Tick what you actually booted; say plainly what you could not test. -->

- [ ] Shared code: booted classic data (online and offline) after this change
- [ ] Shared code: booted Wrath data after this change
- [ ] Not shared code, or a version above could not be tested (say which, and why, below)

## What changed

<!-- Plainly: what changed, what is deliberately left out, what is unverified,
     and what to check on device. -->

## Release rules (mandatory)

- [ ] **Changelog:** player-visible change, and `game/source/changelog.hpp` has a new or updated entry (newest first, five entries), short and about the player experience only - no internals or developer detail
- [ ] **No player-visible effect:** every such commit has a `Changelog: none (<why>)` line, or the PR has the `no-player-impact` label
- [ ] **Converted data changed:** that version's revision pair is raised in `common/w3d_format.h` — classic: `W3D_CLASSIC_DATA_REVISION`/`W3D_CLASSIC_MIN_DATA_REVISION`; Wrath: `W3D_WRATH_DATA_REVISION`/`W3D_WRATH_MIN_DATA_REVISION`. (The unversioned `W3D_DATA_REVISION` names are classic aliases — never raise those for Wrath.)
- [ ] **Converter touched, output unchanged:** every such commit has a `Reconvert: not needed (<why>)` line, or the PR has the `no-reconvert` label
- [ ] **Small reconvert** (one data category / subset of packs): an update script ships in this PR (`tools/windows/updates/update-<thing>-r<revision>-vita.cmd`) that updates just that data, and the scope line below names it
- [ ] **Full reconvert** (everything changes): the scope line below says why, and no script is needed

<!-- Keep exactly one of the two lines below. CI reads it: it must be "yes" when the data revision goes up. -->
Reconvert needed: yes
Reconvert needed: no

<!-- When the line above is "yes", keep exactly one of these two scope lines (delete both when it is "no").
     Small = one data category or a subset of the packs: ship the update script in this PR.
     Full = the reconvert genuinely changes everything: say why. -->
Reconvert scope: small (script: tools/windows/updates/update-<thing>-r<revision>-vita.cmd)
Reconvert scope: full (<why everything changes>)
