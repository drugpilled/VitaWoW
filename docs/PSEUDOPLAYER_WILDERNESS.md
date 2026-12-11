# Wilderness pseudoplayer encounters

## User-facing rules

The pseudoplayer vault is authoritative for encounter behavior. Wilderness encounters are generated while the player is in the world; they are not fixed database spawns and do not persist as named characters after leaving the area. A killed pseudoplayer is not respawned in the same visit.

- Lone opposing-faction pseudoplayers are the most common encounter.
- Parties are less common; three to five players, with four most common and mixed classes / roles.
- Skirmishes are limited to contested zones. Two equal-sized parties start fighting each other before the player arrives; the player may intervene for their own faction.
- Opposing pseudoplayers attack the player on sight wherever they appear. Use LOS for acquisition.
- Level from the zone range. In the wild, use the area's normal range; the upper-end 50–60 rule is only for true enemy capitals.
- Use the spells, talents, gear, and group tactics of player characters. Do not use consumables.
- Parties coordinate healing and support. They retreat below 20% health except Warriors / tanks.
- Pseudoplayer kills grant normal XP. Kills made by pseudoplayers grant no loot.

The user selected **rare** encounter frequency. Exact numeric rates are provisional because the vault specifies relative frequency only. Lone encounters must remain more common than skirmishes, which must remain more common than parties.

## Repository baseline (2026-12-11)

This branch starts at latest `main` (`93cb32c04089a98c61302785e816bb250c7c2378`). Main has no pseudoplayer encounter implementation. Its offline engine already supplies fixed-pool entities, factions, player-like create packets for companions, character profile generation, companion spell/talent/gear builders, LOS, creature activation and combat actions. Those systems are useful building blocks, but companions are registered in the party and their AI assumes party slots. Reusing a party slot for an encounter would expose the encounter as a companion and can collide with mercenary / raid-party state.

## Implementation constraints

- Keep encounters transient, isolated from saved characters and party slots.
- Represent them as player-like units so race, class, gear, and spells are visible to the client.
- Add a separate encounter director and actor AI, or refactor shared character generation / combat into slot-independent helpers. Do not attach encounter actors to `bots_`.
- Allow creatures and pseudoplayers of opposing factions to acquire and fight one another. Existing creature LOS acquisition currently checks only the real player and registered companions.
- Run encounters only in the current outdoor map; clear them when leaving their active area, and never run them in instances, friendly cities, or capitals.
- Keep actor counts bounded by the existing fixed entity pool and do not add per-tick heap allocation.
- Add deterministic tests for encounter selection, faction targeting, group size / roles, despawn, and no-respawn behavior.

## Suggested first tuning defaults

Rates should be centralized and named, with comments marking them provisional. A rare baseline should roll only after a substantial interval without combat, choose a lone encounter most often, and suppress additional encounter groups while one is already active. Keep the frequency constants easy to tune from playtest feedback. Avoid introducing a data extraction requirement.


## Implemented on this branch

The implementation uses centralized, provisional balance defaults:

- The director checks every 30 seconds and rolls a 1-in-24 chance when all world, area, and combat gates allow a spawn (about 12 minutes average between rolls in eligible play).
- Contested areas select lone / skirmish / party encounters at 70% / 20% / 10%; other wilderness areas select lone / party at 85% / 15%.
- Party sizes are 3, 4, or 5, with four selected half the time. A skirmish has two equal parties, capped at ten actors.
- Actor levels use the median level of nearby creature spawns, within two levels. If no nearby spawns are available, use the area's suggested level, then the player's level.
- Actors spawn 45–60 yards from the player, use the player-like create packet and shared character builder, and remain separate from companion / mercenary slots. Hostile actors prioritize a visible player within 65 yards; generated allies share party targets and heal.
- The encounter director despawns the group after the player moves over 150 yards away, changes map, or kills every member. Pseudoplayers do not respawn or roll creature loot. Player-side kills use the normal group XP calculation.

Contested-area eligibility is loaded from vMaNGOS `area_template` ownership records in the offline data pack. If the pack lacks an ownership record, skirmishes are disabled there until the data is exported.

## Validation status

The feature is integrated into character creation, both creature-acquisition paths, combat ticking, player-object visibility/name queries, and XP/death handling. GitHub Actions on this branch is the next compilation/runtime validation. Deterministic encounter tests are still outstanding; the rates and distance thresholds need playtesting.