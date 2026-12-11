# Mercenary contracts

Mercenaries are generated paid hires offered at innkeepers. Everyday mercenaries share the four standard companion
slots and use existing class kits, roles, party commands, and combat AI. They are separate from permanent quest companions.

## Current feature-branch behavior

- Innkeepers offer hires at the player's level. If the current AreaTable zone has a lower level, the menu also offers a
  lower-level local contract at a discounted price.
- Contracts cost gold once, when hired. There are no recurring wages in this provisional economy model.
- The provisional fee is four times the existing Microbot hire curve. At level 60 the four slot prices are 4g, 6g,
  10g, and 20g. The price scales with mercenary level, so the local lower-level option costs less.
- Mercenaries use the chosen class and role but do not level with the player, auto-equip upgrades, or accept traded gear.
- Temporary race-specific `/say` lines are triggered by hires, accepted orders, normal / elite / boss combat, kill outcomes,
  direct healing, quest completion, zone changes, capital entry, and entering a tavern. A provisional six-second group-wide
  debounce caps chatter. Dialogue is event-driven, never idle-timer driven, and cannot change combat behavior. The full
  temporary bank is included in the repo; other lines await well-defined triggers.
- Dismissal ends the contract. A dead mercenary stays dead unless the player resurrects them; companions do not revive
  mercenaries automatically. Active contracts and dead bodies persist through saves.
- The Party Management questline begins at level 5, is available from any innkeeper, and progressively unlocks the four
  standard slots as it teaches recruiting, orders, focus marks, and leading a full party.
- A separate innkeeper option hires one generated 35-member raiding-party contract. It costs 660g at level 60 under the
  provisional per-member curve. Its members use a mixed tank / healer / damage build, keep the hire level, and appear only
  at raid instances. A raid can deploy only the number allowed by its configured `Raid.Size` and instance cap. The four
  everyday companion slots remain available in the raid, making a 40-person group with the player.
- The raid reserve persists across saves and raid exits; health and death state are saved. Dismissing an active raider with
  `.z remove` ends that member's contract. Ending the group contract at any inn clears the whole reserve.

The price multiplier, full-party package size, and no-wage contract are marked provisional for balancing. Contract
expiration by elapsed time is not implemented; contracts end on dismissal or death, or by ending the raid-party contract.

## Remaining scope

Permanent quest companions will be able to occupy the raid reserve in a later step. Regional hire rosters, authored
additional circumstances from the temporary dialogue bank, specific regional and enemy dialogue, regional hire rosters, and cosmetic gear visuals remain future work. The full bank is preserved in [MERCENARY_TEMPORARY_LINES.txt](MERCENARY_TEMPORARY_LINES.txt). The current blank gear profile avoids
giving mercenaries the player's equipment progression.

