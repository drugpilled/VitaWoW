# Vault completion worklist

Branch: `codex/vault-integration`. Keep separate from main.
The user authorized completing every item below, followed by three bug-review passes over the completed integration.

## Current work

- Fixed ambient city and wilderness actors (including pet-owner attribution) granting player mob rewards. Their mob kills suppress loot, skinning, XP, cohesion, quest credit, reputation and channel death items.
- Added regression cases in `net/tests/offline_test.cpp`; not executed locally (no C++ compiler or bash available).
- Fixed recruit data generation retaining pointers across creature-vector growth.
- Reject incomplete three-quest chains instead of exposing an unreachable final quest.
- The roster generator contains 36 seeds, but creates recruits only when regional data and targets exist. Its current objectives are generic kill counts, not the full vault encounter scripts.
- The generator is currently called by the sample-world builder; full-world initialization and runtime recruitment remain unwired.

## Remaining implementation

1. Per-character permanent recruit profiles and save migration, reward recruitment, duplicate prevention, dismiss/reinvite without losing health, XP, items or locks. Preserve current version-27 wardrobe/cohesion fields.
2. Named recruit leveling and preset builds; special creature appearances and transmog exclusions; inactive Hearthstone-city placement, movement and dialogue; party and raid roster assignment.
3. Real active-companion inventories, give/take, inspect, auto-equip, item locks, spec-relative suitable-gear alerts, loot markers, and player-selected revival.
4. Import and connect the supplied 320-line generic dialogue bank, regional and enemy-specific events, with suitable throttling. Generic dialogue also applies to ordinary quest companions; oddball races keep their special dialogue.
5. Author explicit pseudoplayer kill objectives for suitable PvP quests. User approved this approach; do not infer required kill counts from quest Type 41. Add explicit counts and targeted tests.
6. Expand city coverage beyond one 220-yard tavern area; generate race-appropriate names with duplicate avoidance while keeping population and update work bounded.

## Required completion checks

After implementation, perform three distinct reviews: persistence/lifecycle; gameplay/reward rules; integration/build and UI regressions. Fix findings and rerun relevant tests. Do not mark these reviews completed based only on reading the partial changes above.
Vita CI is a compile/package check, not an in-game playtest. Keep outstanding device checks explicit.
