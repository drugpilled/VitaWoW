# Vault integration status

Branch: `codex/vault-integration` (separate from main). The original user-provided design vault is preserved in [docs/design-vault](design-vault/README.md). The implementation below is provisional until the feature branch's offline and Vita builds pass and it is played on a device.

1. **Quest companions.** The approved 36-character design roster is generated from available world data. Each generated recruit offers one temporary quest at their current regional NPC; accepting it completes it immediately, and turning it in recruits that companion. Faction and intended level gates remain. Dismissed recruits retain their level, XP, health, equipment, bag, and slot locks. The innkeeper roster controls the four immediate party seats and raid reserve assignments. Reserve recruits deploy only in raid instances; inactive recruits appear and socialize around the player's Hearthstone inn. The companion engine supplies class spells and preset talent builds. The current placement generator requires regional graveyard data and may omit a recruit if that data is absent.

2. **Gear and revival.** Active named recruits own real bag items, with inspect, give by trade, take, auto-equip from owned inventory, and equipment slot locks in Social > Allies. Loot cards can mark a clear best match among active named recruits; 15% is a provisional margin. Gear instance metadata is saved. Innkeepers revive a selected dead named recruit for a provisional 1 silver per player level. At level 15, a reusable 1-gold charm can be given to one named recruit; it grants that recruit an automatic return after one minute and free inn revival. Mercenary contracts retain cosmetic gear and are excluded from this inventory/revival system.

3. **Dialogue.** The supplied 320 lines are generated into a 40-event, eight-race lookup table. Combat, commands, healing, pets, zones, dungeon entrances, settlement visits, hostile targets, and several enemy families have hooks and a six-second shared throttle. Ordinary named recruits use the generic bank; unusual creature-model recruits do not. Pet-dismiss, region observation and landmark lines lack confirmed triggers; those entries are available but do not fire. Region and enemy specifics are present where data identifies them.

4. **Pseudoplayer rewards and PvP quests.** Mobs killed by autonomous pseudoplayers produce no player loot, XP, quest credit, reputation, skinning, or cohesion. Two explicit level-15 faction road bounties ask for five hostile pseudoplayer kills and are offered by innkeepers. Retail `Type = 41` quests retain their existing objective definitions because the source lacks player-kill counts.

5. **Cities and names.** Travelers use tavern anchors and nearby vendor hubs. In capitals, the populated district follows the player across the city with a bounded 260-yard vendor scan; noncapital towns keep the 220-yard tavern radius. Race-family name roots with serial suffixes prevent reused names within a session. Existing population caps remain provisional.

## Three bug reviews

- **Persistence and lifecycle:** checked save v29 round trip, old-save migration paths, active/inactive/raid assignment, death state, XP sync, and inventory metadata. Fixed named companions scaling to player level, live XP being overwritten by profile sync, and named recruits overwriting paid raid contracts.
- **Gameplay and rewards:** checked reward-owner attribution, hostility checks, bounty objectives, auto-equip ownership and slot locks, trade item transfer, revival fees and charm scope. Fixed a quest validation rejection of the authored bounty marker and a contract menu option collision.
- **Build and UI:** checked generated dialogue count and client/server gear packet layout, active-only gear controls, friend interaction, branch source upload integrity, and CI compiler output. Source truncation during the first GitHub upload was corrected; the final build checks are reported in the handoff below.

## Validation and remaining device checks

`net/tests/run_offline.sh` is the feature branch CI gate. The local Windows sandbox has no C++ compiler. CI compiles the full offline engine, runs sample export, deterministic combat, neural policy, and integration tests. The Vita workflow checks compilation and packaging. A device playtest is still needed for actual recruit placement, city density, UI readability, raid performance, and economy tuning.

## Raid and party HUD update

Raids are capped at 20 total including the player, four immediate party companions and up to 15 reserves. New one-time raid contracts generate and charge for 15 mercenaries. Existing 35-member contracts retain the first 15 and credit the other 20 when the save opens. The realm's old 30/40 setting is clamped to 20. The top-screen party panel sits directly below the pet frame, shows four members per page, includes health and power, collapses to a header (also temporarily while a floating menu is open), and lets a portrait tap target the member when Portrait targeting is enabled (on by default). The supplied vault ZIP remains unchanged; its 40-member limit is superseded by the player's later 20-member decision.

The coordinate-based [HUD and menu previews](design-vault/README.md#layout-previews) are included for handoff; they are not device screenshots.

## Temporary recruitment while chains are redesigned

The later [quest-chain vault](design-vault/VitaWoW_Complete_Vault_with_Quest_Chains.zip) supplies text and proposed objectives for all 36 recruits and 108 quests. The vault and generated source are retained for future design work. Those chains are currently disabled: no provisional combat targets, evidence items, props, contacts, escorts, or defense encounters are added to the world. Each recruit offers one objective-free quest using the former final-stage quest ID, so already completed recruits stay earned. Save v31 converts an unfinished old stage into its recruit's immediately turn-in-ready quest.

The recruits retain their existing regional spawn-point selection. Those points have not been checked against the playable maps. The detailed chains need redesign against real map, NPC, and object data before they are enabled. A full-world export and Vita playtest are still needed to verify that all 36 temporary recruitment NPCs are reachable.

## Build #672 companion follow-up

The feature branch incorporates main source commit 2b0d220b2c9d1a85d2c924e9eed34b4c52d31938 for build #672; main is unchanged. Party kick packets now dismiss the selected member. A kicked mercenary's contract ends; a named recruit remains owned. Save v33 stores active mercenary party slots, their player-given gear masks, and raid contracts per character, migrating the old shared contract to the previously selected character. New characters have no party and never inherit another character's contracts. Fresh saves suppress legacy starter templates even when the old party toggle is on; further slots follow innkeeper Party Management quests. Legacy existing starter parties retain their earned slots and contracts. Immediate-party companion health is bounded by the player's health, and a single companion hit cannot exceed 35% of an equal-level creature's maximum health. Follower formation has wider spacing and recovers when more than 55 yards away or stalled for eight seconds. The party side panel uses the folded-window opacity setting. These balance thresholds require device playtesting.

