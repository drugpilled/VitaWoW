# Mercenary contracts

Mercenaries are generated hires from innkeepers. They occupy the four everyday companion slots and use the existing class kits, roles, party orders, and combat AI. Quest companions remain free recruits with their own persistent roster.

## Everyday contracts

- Hires are available at any innkeeper after the Party Management quests unlock the relevant slot.
- A hire uses the player's level; the menu also offers a lower local-area level when the zone's recommended level is lower.
- The fee is a one-time four-times multiplier on the existing hire curve. Contracts have no recurring wages.
- Mercenaries keep the level they were hired at. They do not auto-level, auto-equip replacement items, or accept traded gear.
- Death does not end a contract, but the mercenary stays dead until the player resurrects them. Dismissal ends the contract.
- Race-specific temporary lines are event-driven for hires, party orders, combat entry (normal / elite / boss), kill outcomes, direct heals, quest completion, zone changes, capital entry, innkeeper visits. Chatter has a provisional six-second party-wide debounce. The speaker is keyed so active standard-race quest companions can share this generic line table when that feature is ported; custom or oddball races receive no fallback voice.

## Raid contract

A separate innkeeper option hires one generated 35-member party as a single contract. It costs 660g at level 60 under the provisional per-member curve. The party uses a mixed tank / healer / damage composition and remains at its hire level. It deploys only inside raid instances, up to the instance's Raid.Size limit; the four everyday slots remain available. Health and death state persist through saves and raid exits. Dismissing one raider ends that member's contract; ending the contract at an inn clears the reserve.

The fee, 35-member reserve size, and no-wage model are provisional balance defaults. Entry checks do not enforce dungeon keys, attunements, or area-trigger conditions.

## Remaining work

Quest companions do not yet occupy the raid reserve. Regional hire rosters, additional authored circumstances and enemy-specific dialogue, and cosmetic gear appearances remain future work.
