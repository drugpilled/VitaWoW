# Companion progression, cohesion, and transmog

This is the accepted first implementation scope for the single-player integration branch. Prices and XP amounts are marked provisional so they can be tuned after playtesting.

## NPC services

- Reuse the guild-petitioner (guild-charter) NPC flag for Party Trainers and tabard-designer NPCs for Transmogrifiers. vMaNGOS 1.12 has no separate guild-master interaction flag.
- These services apply to the offline single-player world.

## Transmog

- The wardrobe is per character.
- Unlock a visible gear appearance when that character acquires the item. Keep the appearance unlocked after the item is sold, consumed, deleted, or traded.
- Seed the first wardrobe from currently retained visible gear on the character (worn, bags, bank, mail) and eligible player-model quest companions. Older items no longer present in saved character data cannot be reconstructed.
- Let the player build and save 10 outfit presets from unlocked appearances. Saving costs 1 gold, including replacing a preset.
- Applying a saved outfit costs 1 gold. It can be applied to the player or an active, eligible quest companion.
- Outfits are aesthetic only. Applying one never equips or replaces real gear, changes stats, or changes the actual equipment shown in bags or the paper doll. Use separate display-only appearance overrides; empty outfit slots remain empty.
- Allow appearances from gear restricted to other classes. Open a custom outfit editor from the Transmogrifier, with the player character visible in a live 3D preview as selections change.
- Companion outfit management remains limited to active quest companions that use player-character models. Creature-model recruits cannot be transmog targets: Grumthar Rootbound (Furbolg), Glub (Murloc), Mokthar (Ogre), and Rakka (Gnoll) keep their authored creature appearances.
- Enforce model eligibility in both the editor/target list and the server-side apply request, so a crafted request cannot bypass the restriction.

## Party Trainer

The trainer sells five consumables:

| Item | Effect | Provisional price |
| --- | --- | ---: |
| Companion experience tonic I | Grants 250 XP to one active quest companion | 2g |
| Companion experience tonic II | Grants 1,000 XP to one active quest companion | 10g |
| Companion experience tonic III | Grants 4,000 XP to one active quest companion | 40g |
| Companion learning draught | +50% quest-companion XP for the active quest-companion party for 1 hour | 20g |
| Cohesion draught | +50% cohesion XP for 1 hour | 20g |

The first three effects target one active quest companion. Between potion uses, active quest companions gain 50% of the player's kill and quest XP; the 1-hour companion draught raises this provisional rate to 75%. The two timed effects apply party-wide as stated. Mercenary contracts do not gain companion XP.

## Cohesion

- Cohesion belongs to each player character and is capped at level 100.
- Award cohesion XP for mob kills and completed quests, including after the player's ordinary XP cap. Quest XP follows the quest reward, with a small minimum for completed quests that award no character XP.
- Use a provisional XP curve about 15% slower than ordinary character leveling. Continue awarding kill XP to cohesion after character level 60.
- At levels 25, 50, and 70, unlock one companion-ability quickbind each. Each bind belongs to one active quest companion; it is disabled while that companion is inactive. Activating it asks that companion to use the ability on the player's selected target.
- At level 100, increase quest-companion XP and cohesion XP gains for the active party by 10%. The two temporary draughts combine multiplicatively with this bonus.

## Integration order and validation

The integration branch needs the permanent quest-companion roster and its Social controls before trainer targeting, companion outfits, and ability quickbinds can be exercised. Port that work selectively from its existing branch, then connect these features without merging stale engine files wholesale.

No build or in-game validation has been run for this scope yet. Economy values, XP pacing, NPC coverage, appearance updates, and quickbind targeting need device playtests.


## Permanent quest-companion roster (implementation status)

The approved vault roster is present in the world data builder: 36 recruits, each with three regional quests and a final quest tagged with that recruit's permanent ID. The authored NPCs are placed near related regional encounters rather than at innkeepers.

This is the data foundation only. Quest completion does not yet add a companion, the innkeeper roster menu is not connected, and recruited profiles are not yet persisted. The four creature-model recruits must remain ineligible for transmog when runtime recruitment is added. Until those runtime steps land, the roster is not playable end to end.
