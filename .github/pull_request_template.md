<!-- Release rules (CLAUDE.md / AGENTS.md / CONTRIBUTING.md). CI ("Release rules") fails the PR if these are missing. -->

## What changed

## Release rules (mandatory)

- [ ] **Changelog:** player-visible change, and `game/source/changelog.hpp` has a new or updated entry (newest first, five entries)
- [ ] **No player-visible effect:** every such commit has a `Changelog: none (<why>)` line, or the PR has the `no-player-impact` label
- [ ] **Converted data changed:** `W3D_DATA_REVISION` and `W3D_MIN_DATA_REVISION` are raised in `common/w3d_format.h`, and the newest changelog entry tells players to reconvert
- [ ] **Converter touched, output unchanged:** every such commit has a `Reconvert: not needed (<why>)` line, or the PR has the `no-reconvert` label

<!-- Keep exactly one of the two lines below. CI reads it: it must be "yes" when the data revision goes up. -->
Reconvert needed: yes
Reconvert needed: no
