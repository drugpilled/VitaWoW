# Mercenary contracts

Mercenaries are generated paid hires offered at innkeepers. They share the four standard companion slots and use the
existing class kits, roles, party commands, and combat AI. They are separate from permanent quest companions.

## Current feature-branch behavior

- Innkeepers offer hires at the player's level. If the current AreaTable zone has a lower level, the menu also offers a
  lower-level local contract at a discounted price.
- Contracts cost gold once, when hired. There are no recurring wages in this provisional economy model.
- The provisional fee is four times the existing Microbot hire curve. At level 60 the four slot prices are 4g, 6g,
  10g, and 20g. The price scales with mercenary level, so the local lower-level option costs less.
- Mercenaries use the chosen class and role but do not level with the player, auto-equip upgrades, or accept traded gear.
- Dismissal ends the contract. A dead mercenary stays dead unless the player resurrects them; companions do not revive
  mercenaries automatically. Active contracts and dead bodies persist through saves.
- The Party Management questline begins at level 5, is available from any innkeeper, and progressively unlocks the four
  standard slots as it teaches recruiting, orders, focus marks, and leading a full party.

The price multiplier and no-wage contract are marked provisional for balancing. Contract expiration by elapsed time is
not implemented; the current contract ends on dismissal or death.

## Remaining scope

The standard party is implemented first. Mercenaries filling the additional raid slots up to 40 total, regional hire
rosters, authored racial and area dialogue, and fully cosmetic gear visuals remain future work. The current blank gear
profile avoids giving mercenaries the player's equipment progression.

