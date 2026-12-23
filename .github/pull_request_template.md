<!-- Release rules (CLAUDE.md / AGENTS.md / CONTRIBUTING.md). CI ("Release rules") fails the PR if these are missing. -->

## What changed

## Release rules (mandatory)

- [ ] **Changelog:** player-visible change, and `game/source/changelog.hpp` has a new or updated entry (newest first, five entries)
- [ ] **No player-visible effect:** every such commit has a `Changelog: none (<why>)` line, or the PR has the `no-player-impact` label
- [ ] **Converted data changed:** `W3D_DATA_REVISION` and `W3D_MIN_DATA_REVISION` are raised in `common/w3d_format.h`
- [ ] **Converter touched, output unchanged:** every such commit has a `Reconvert: not needed (<why>)` line, or the PR has the `no-reconvert` label
- [ ] **Small reconvert** (one data category / subset of packs): an update script ships in this PR (`tools/windows/update-<thing>-vita.cmd`) that updates just that data, and the scope line below names it
- [ ] **Full reconvert** (everything changes): the scope line below says why, and no script is needed

<!-- Keep exactly one of the two lines below. CI reads it: it must be "yes" when the data revision goes up. -->
Reconvert needed: yes
Reconvert needed: no

<!-- When the line above is "yes", keep exactly one of these two scope lines (delete both when it is "no").
     Small = one data category or a subset of the packs: ship the update script in this PR.
     Full = the reconvert genuinely changes everything: say why. -->
Reconvert scope: small (script: tools/windows/update-<thing>-vita.cmd)
Reconvert scope: full (<why everything changes>)
