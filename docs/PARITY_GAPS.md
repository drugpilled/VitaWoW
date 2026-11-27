# Single player vs. the multiplayer original: the gaps

The goal is single player that plays 1:1 like a 1.12 server (vMaNGOS is the reference). This file collects every place where
the offline world knowingly differs - guessed numbers, simplified rules, missing scripts, things the data does not have - so a
final pass can go over them. Each line says where the code is, what differs, and what a fix would need.

Status: **open** (not done), **approx** (works, numbers or rules simplified), **data** (blocked on data we do not have).

## Data and tables


**Realm rules.** Where the server owner's choice decides (or Microbot's setup is unknown), single player has a rule
instead of a guess: Settings > Realm (offline_realm.conf, key = value like mangosd.conf). The defaults are stock
vMaNGOS: Social aggro, Durability, Rate.XP.Kill / Quest, Rate.Drop.Item / Money, Rate.Respawn, Group.XP (companions
share kill XP like a group), Companion.AutoGear, Companion.Pets, DeathSickness, Guards.Help, Critters.Flee, ItemSets,
Loot.Groups, Rate.XP.Explore, Rate.Rest, Damage.Fall, Drowning.


**Parity sweep 4** (not in the list before): quests now teach / cast their reward spells (RewSpell / RewSpellCast: Defensive
Stance, Tame Beast and Call Pet, Summon Voidwalker, Bear Form ...); falls hurt (HandleFall from the client's FALL_LAND:
0.018 x (height - Safe Fall) - 0.2426 of max health past 14.57 yd, Feather Fall / hover protect); breath (60 s under water,
then drowning every 2 s), deep-water fatigue and lava (605-610 every 2 s, fire resistance) with the client's mirror timers
and SMSG_ENVIRONMENTALDAMAGELOG; a death to the world costs durability. The area data (AreaTable.dbc) comes from the
converter's safelocs.txt "A" lines: re-run the converter once for exploration and the capitals' rest.

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| data | offline_data.cpp `castTimeMs` / `durationMs` / `rangeMax` / `radius` | Without the converter's spellidx.txt the cast times, durations, ranges and radii are guesses. | Nothing - re-run update-texts-vita.cmd once (perf_events.txt says "spell index MISSING" until then). |
| data | offline_talents.cpp `skillCategory` | Without skills.txt the skill line categories come from a built-in list (weapons, armor, languages). Class skill lines need skills.txt. | Nothing (the converter writes skills.txt). |
| approx | offline_talents.cpp `grantSkillsOf` | vMaNGOS decides which spells give a skill with SkillRaceClassInfo.dbc flags (always-max, mono). We use the skill_line_ability `learn_on_get_skill` flag and the skill category instead. | Export SkillRaceClassInfo.dbc in the converter. |
| approx | offline_talents.cpp `grantSkillsOf` | New weapon / defense skills start at 1 (vMaNGOS default). The SkillRaceClassInfo "always max" flag (some races / classes start at max) is not read. | Same as above. |
| approx | offline_spells.cpp `initPlayerFromTables` | Characters made before skills existed get their weapon skills and defense at the level's maximum (fair migration, not original behavior). | Nothing - only old saves. |
| open | tools/offline_data/export_world_sql.py | The vMaNGOS dump is from 2021; newer vMaNGOS fixes (spells, creatures, quests) are missing. The agility tables come from 2026 migrations. | A newer full dump. |

## Combat

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| approx | offline_spells.cpp `engineDamage` | Partial resists roll vMaNGOS's 0 / 25 / 50 / 75 % table (DoTs a tenth as likely; binary spells resisted whole by the hit roll instead). Creatures' innate resistance by level is in; their template resistances are not exported. | Creature resistances in the pack. |
| approx | offline_spells.cpp `executeSpell` | Spell hit is vMaNGOS MagicSpellHitChance (96 % - level difference, 7 / 11 a level past +2, at least 22 %, spell hit, talents' hit mods, binary spells x resistance). Boss-specific rules are not. | Nothing usually. |
| done | client (net/game_spells.cpp) | Pushback: SMSG_SPELL_DELAYED grows the cast bar back (capped at the cast's length, vMaNGOS Spell::Delayed); channels: MSG_CHANNEL_START / UPDATE, the bar drains and loses time when hit. | |
| approx | offline_professions.cpp `playerMoved` | Moving, attacking and casting end the auras that end on them (stealth, food, ...). Turning, talking, mounting and entering water are not checked. | The rest of vMaNGOS RemoveAurasWithInterruptFlags. |
| approx | offline_spell_scripts.cpp | Class spell scripts (vMaNGOS src/scripts/spells) done: Execute, Bloodthirst, Shield Slam, Last Stand, Eviscerate, Ferocious Bite, Judgement, Seal of Righteousness, Flash of Light, Holy Shock, Judgement of Command, Forbearance, Weakened Soul, Holy Nova's heal, Life Tap, Conflagrate, Cold Snap (and Deep Wounds). Not yet: Ignite, Combustion, Preparation, Mana Tide, Flametongue, Wyvern Sting, Mongoose Bite / Counterattack checks, item and quest scripts. | Port the rest of the scripts. |
| open | offline_spells.cpp | Spells with SPELL_AURA_MOD_SHAPESHIFT model swaps: the native / form display ids table in the server differs from nativeDisplayOf (two tables). | One table of the 1.12 display ids. |
| approx | offline_pvp.cpp | Mind Control (batch C2: MOD_POSSESS / MOD_CHARM on a creature): it takes your side's faction and fights what you fight or what attacks you, then turns on you when it ends. You don't steer it (no possess bar or its spells); it breaks past 100 yd or when you die. | The possess bar. |
| approx | offline_pvp.cpp | Duels (batch C2): the Duel spell on a companion - it accepts, a 3 s countdown, the two fight (each can attack the other) until one would die: it's left at 1 health, SMSG_DUEL_WINNER / COMPLETE, the opponent's harmful auras go. Yield with the client's cancel. Out of bounds at 60 yd from the start, at once (the original warns for 10 s). No duel flag object. Only companions can be dueled (there are no other players). | |
| open | offline_spells.cpp | Create-item from spells outside professions. (Summons, teleports, resurrection by others: done.) | |
| approx | offline_talents.cpp `procEvent`, offline_items.cpp `itemCombatProcs` | Procs: the flags, outcomes, chances, PPM, cooldowns and charges of spell_proc_event; items' chance-on-hit spells (batch C: the item's PPM rate x weapon speed / 600, else the spell's chance), the player's and companions'. Not: PROC_EX "only once", the off hand's and ranged weapon's own swings (the main hand's speed counts), creatures' procs. | The rest of vMaNGOS ProcDamageAndSpellFor. |
| approx | offline_talents.cpp `procEvent` | The trigger target of a proc is guessed from the triggered spell's effects (harmful -> the other unit). vMaNGOS decides per aura (HandleProcTriggerSpell special cases). | Port the special cases. |
| approx | offline_spells.cpp `rangedShot` | Auto Shot, Shoot (wands) and Throw: auto-repeat every weapon speed, not while moving or casting, 8 yd minimum for bows / guns, the ranged table (no parry), the ranged crit. Ammo is not used up and adds no damage; no quiver haste. | Ammo. |
| done | offline_world.cpp, offline_environment.cpp | Kill XP is vMaNGOS XP::Gain (gray / green / +5 % a level, elites x 2 / x 2.5 in dungeons), the group split with companions (RewardGroupAtKill), rested XP (inns from areatrigger_tavern, capitals, logged-out time at a quarter in the wilderness; a kill uses it up, SMSG_LOG_XPGAIN shows it), exploration XP (exploration_basexp, PLAYER_EXPLORED_ZONES), quest XP as gold at 60 (RewMoneyMaxLevel, patch 1.10). | |
| approx | offline_world.cpp `spawnCreature` | Creatures with a level range get a random level, health and mana between (vMaNGOS SelectLevel); their damage is the template's at any level. | Nothing usually. |
| approx | offline_world.cpp `tickEntity` | The off hand swings on its own timer (half damage, +19 % miss) with Dual Wield. | Nothing. |
| approx | offline_world.cpp `tickCreature` | Feared / confused creatures run in random 4-yard steps; the original runs away from the caster along paths. | Pathing (step 6). |
| approx | offline_spells.cpp `executeSpell` E_CHARGE | Charge / leaps move straight to the target (no path - creatures' chases do path, batch G, no speed, no stun on arrival unless the spell's own effect). | Pathing (step 6). |

## Stats

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| approx | offline_spells.cpp `recalcStats` | Health / mana regeneration per tick uses the classic per-class formulas (mana from spirit, health from spirit) without the in-combat health regen rules of vMaNGOS (OCTRegenHPPerSpirit with the 1.12 table values). | vMaNGOS Player::RegenerateHealth / OCTRegen tables. |
| approx | offline_spells.cpp `recalcStats` | Druid forms: armor / health bonuses of bear form (dire bear armor x2.5 / +health) come only from the form spells' own auras; the original adds the form's built-in modifiers. | The form-specific bonuses. |
| done | offline_spells.cpp `applyPassives` | Item set bonuses (item_template set_id, ItemSet.dbc spells and thresholds from the converter's safelocs.txt "S" lines; re-run the converter once). | |

## Talents

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| approx | offline_server.cpp `sendTalentResetMenu` | The original asks with MSG_TALENT_WIPE_CONFIRM (a yes / no box with the price); this client has no box for it, so a second gossip menu asks. | A confirm box in the client. |
| open | offline_talents.cpp | Talents whose effect is a dummy / script (see "Dummy effects") do nothing; talents that change pets (Unleashed Fury, Improved Imp ...) do nothing yet. | The scripts; pets. |

## Gear

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| approx | offline_world.cpp `equipFromBag` | With Dual Wield a one-hander goes to the off hand when the main hand is taken (vMaNGOS FindEquipSlot); dragging to a chosen slot (CMSG_SWAP_INV_ITEM) is not done. | Swap by slot. |
| open | offline_server.cpp | Equip errors are chat lines, not SMSG_INVENTORY_CHANGE_FAILURE (the client's red error text and sound). | The packet with EQUIP_ERR codes. |

## Professions (step 4)

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| done | export_world_sql.py `entries_of`, LGRP | Loot groups: one entry of a group per kill / chest / skinning (vMaNGOS LootGroup: explicit chances, then equal shares), references keep their groups. | |
| approx | offline_professions.cpp `useItem` | An item is used up when its spell starts, not when it lands (a cancelled bandage or food still costs the item). Item RequiredSpell and item cooldowns shared by category with the spell's own cooldown are simplified. | Consume at the spell's finish; RequiredSpell in ITM2. |
| done | client, offline_server.cpp | Food and drink sit the character down (SMSG_STANDSTATE_UPDATE, UNIT_FIELD_BYTES_1); a hit stands it up and ends them; /sit /sleep are kept by the server (CMSG_STANDSTATECHANGE is a uint32, as vMaNGOS reads it - the client used to send a byte). | |
| done | client `canSkin` | Herb / Mine on creatures with type flags 0x100 / 0x200 (the creature query now carries the type flags and the beast family). | |
| done | offline_items.cpp | Batch C: spells cast on a bag item (TARGET_FLAG_ITEM); items that hold loot (CMSG_OPEN_ITEM, item_loot_template: clams, sacks, satchels); lockboxes (locked until Pick Lock opens them - ITEM_FIELD_FLAGS 0x4, saved - with a Lockpicking skill-up); Disenchanting (disenchant_loot_template, its loot groups; the item goes when the window closes). The Enchanting a disenchant needs is by item level and quality (1.12 has no column for it). | |
| done | offline_items.cpp, offline_spells.cpp | Enchantments (batch C2): ENCHANT_ITEM / _TEMPORARY on a worn or backpack item (enchanting, sharpening stones, oils, poisons, their item-class checks); kept on the item (ITEM_FIELD_ENCHANTMENT, saved, moved with it); worn: damage, totem (Rockbiter), resistance, stat, equip-spell enchants count, combat-spell enchants proc on the main hand's hits (spell_proc_item_enchant PPM, else the enchant's chance, else 1 PPM) using the poison's charges (spell_enchant_charges); temporary ones run out (in the bags too). What an enchant does comes from the game's SpellItemEnchantment.dbc - the converter writes it to safelocs.txt (\"E\" lines): **run the new converter** for enchants to have effects (without it they show on the item but do nothing). Poisons' 1.12 points are 0: they last 30 minutes. | |
| open | offline_professions.cpp | Pick Pocket, Find Herbs / Minerals tracking on the minimap. | Tracking. |
| approx | offline_professions.cpp `summonObjectEffect` | The bobber lands 10-20 yards straight ahead on the game's water surface at that spot (the original picks a point in the spell's range). Without water there "Your cast didn't land in fishable water". | Nothing more needed for most spots. |
| approx | offline_professions.cpp | The fishing zone is the one the client reports (CMSG_ZONEUPDATE) and the area the game's terrain says (offline only); vMaNGOS takes both from the bobber's own position. | Nothing, unless a bobber lands across a border. |
| data | offline_professions.cpp `lockSkillReq` | Without the converter's locks.txt every herb / vein opens at skill 1. | Nothing (the converter writes locks.txt). |
| open | offline | The Secondary skill "Cooking" needs campfires (works where the world has them; a player-made Basic Campfire is a summon not done). | Summoned campfires. |

## Travel (step 5)

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| data | login.cpp | Flights and ships need the converter's taxi.txt and transports.txt (TaxiPath / TaxiPathNode.dbc). Without them a flight master opens its map but every flight fails ("no such path") and no ship sails. | Nothing (the converter writes both). |
| approx | offline_travel.cpp `taxiPathId` | taxi.txt has no TaxiPath ids, so a leg's path is the TaxiPathNode path whose first / last points are within 120 yd of the two nodes. A wrong match is possible where two paths share both ends. | Path ids in taxi.txt (converter). |
| approx | offline_travel.cpp `flightPoint` | The server follows the flight path in straight lines between the points; the client draws the smooth (Catmull-Rom) curve. Both arrive at the same time, the server's place in between can be some yards off the drawn one. | The client's spline on the server. |
| approx | offline_travel.cpp `activateTaxi` | Flight masters that are also quest givers show their quests first; their map opens when there are none (vMaNGOS puts "Show me where I can fly" in the same menu). | The taxi option in the quest menu. |
| approx | offline_server.cpp `travelTick` | Ships run on the wall clock (where they would be on a realm), and are shown on their whole map like vMaNGOS. Their DB period is used for the cycle; a TaxiPathNode path much shorter than it would wait at the end. | Nothing. |
| open | offline | No taxi via spells (EffectSendTaxi: quest flights). | SPELL_EFFECT_SEND_TAXI. |
| open | offline | No logout while flying (vMaNGOS continues the flight at login): a save during a flight puts the player where the flight was. | Save the route. |

## Creature AI (step 6)

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| unverified | offline_creature_ai.cpp `callAssistance` | Social aggro uses stock vMaNGOS: nearly every creature has call_for_help_range 5, so same-faction neighbours within 10 yd join 1.5 s after a pull (CreatureFamilyAssistanceRadius / Delay defaults), and a creature dragged 10 yd from home calls for help every second. Microbot's own config is unknown: it may set a smaller radius or turn it off. A switch on the Companions page ("Social aggro", default on) turns it off offline. | Compare on the server: pull one of two creatures standing side by side. |
| done | offline_server.cpp `dbGossipSend` | Gossip menus (batch B): a creature whose gossip_menu has a scripted or sub-menu option opens the database menu - npc_text greeting, options by condition, sub-menus, box money, gossip_scripts, SET_GOSSIP_MENU - with its vendor / trainer options and quests. Other creatures keep the built-in menus; option types beyond gossip / vendor / trainer (banker, auctioneer, stable ...) are not shown. | |
| done | offline_db_scripts.cpp `conditionMet` | Conditions (batch B): the `conditions` table is in the pack (COND) and evaluated as ConditionEntry::Meets for script steps, gossip menus and options - auras, items, quests taken / rewarded / available, level, race / class, team, skills, spells, reputation, nearby creatures / objects, distance, health, line of sight, database guids, AND / OR / NOT, the reverse and swap flags. Game events and holidays never run (false); instance data, map events and saved variables count as met. | |
| approx | offline_db_scripts.cpp escorts | Escort quests (batch B): the escortee walks its script_waypoint path once the quest is accepted (npc_escortAI: not a quest giver while it walks, waits at each point, fights what attacks it or the player within 40 yd, nearby enemies come for it), the quest completes at the end of the path and fails if it dies or the party is 100 yd away; then it is back where it stood. Batch G: 37 ScriptDev escorts' waypoint actions are extracted from the C++ (ESC2: lines at points and on aggro, ambush summons, mid-path completions, running, casts); the rest walk as the generic escort; the escortee takes the player's side's faction (the pack's hostility table is the players' view). ScriptDev's other C++ scripts (bosses, named NPCs) are not ported. | The other escorts' bespoke logic; bosses. |
| done | offline_db_scripts.cpp | The database script tables (batch B, SCR2): event_scripts (SEND_EVENT spells, goobers' and chests' events), gossip_scripts (menus and options), quest_start / quest_end_scripts (StartScript / CompleteScript), spell_scripts (dummy / script effects), gameobject_scripts (objects used, by database guid), creature_movement_scripts (waypoints). SPELL_EFFECT_QUEST_COMPLETE, the taming rods (Taming the Beast), spell-cast objectives (ReqSpellCast: Apply Salve ...), failed quests (QUEST_STATE_FAIL, saved). Event quests left out: 145 -> 33 (batch G adds the C++ hooks HOOK: area triggers, gossip options and objects that complete quests; still out: holidays, battlegrounds, Triage, the pylons, other bespoke events). | Port those C++ scripts. |
| open | offline_creature_ai.cpp `aiCommand` | Script commands still not done (batch B did teleport 6, objects 9 / 11-13 / 76 / 80-82 / 87, items 17 / 40, set run 25, terminate condition 32, start waypoints 60, fail quest 70, gossip menu 84): equipment (19), update entry (27), taxi (30), meeting stone (36), map events and instance data (37, 61-69), react state (59), group join / leave (78, 79), script events (85), PvP (86). No-ops. | Port them as dungeons need them. |
| open | offline_creature_ai.cpp | EventAI events not raised offline: RECEIVE_EMOTE (the client's /emotes are not sent to the server yet), QUEST_ACCEPT / COMPLETE, SUMMONED_JUST_DESPAWN, MOVEMENT_INFORM, SCRIPT, STEALTH_ALERT. | Hook them as their sources exist. |
| approx | offline_creature_ai.cpp `aiTarget` | Target types 12-15, 22-24, 29 (instance data, objects, map events) find nothing; "nearest player" types only know the player (not companions). | With dungeons (step 7) / objects. |
| done | offline_creature_ai.cpp, streamer.cpp | Line of sight (vmaps): the terrain and buildings' collision the client streams (doodads' boxes aside). Creatures aggro and come to help only what they see; spells, Auto Shot and wands need it (SPELL_FAILED_LINE_OF_SIGHT, IGNORE_LINE_OF_SIGHT spells aside). Where nothing is loaded (far from the camera) everything is in sight, as on a server without vmaps. Batch G: a chasing creature that can't see a footstep of the player's trail paths round the walls itself (A* on a 2 yd grid through the same collision, ~60 yd across; no navmesh: steep slopes and water aren't weighed). | mmaps navmesh. |
| approx | offline_creature_ai.cpp `chaseTo` | No navigation meshes: creatures slide along walls and, when they can't see their target, follow its footsteps (the way it went round); one that gets nowhere for 8 s evades (unreachable). Companions do the same behind the player. Fleeing still runs straight. | Navigation meshes (mmaps). |
| approx | offline_creature_ai.cpp `aiIdleMovement` | Formation members follow the leader's spot and angle but the leader does not wait for them; per-point wander is not run (waypoint scripts are, batch B). | |
| done | offline_creature_ai.cpp | GuardAI: guards attack mobs hostile to players within 30 yd (neutral ones they leave alone, as vMaNGOS); CritterAI: a hurt critter runs for 30 s and does not fight, then evades. | |
| approx | offline_creature_ai.cpp | Creatures' own spell power, crit and resistances are not modelled (their spells' damage is the spell's base points); the spell hit table does apply. | Creature spell stats. |
| approx | offline_server.cpp `MonsterChat` | Creature texts use the male text, LANG_UNIVERSAL, and $n / $c / $r for the player; sounds of texts (broadcast_text sound_id) are not played. | Gendered texts, SMSG_PLAY_SOUND. |
| data | export_world_sql.py | The pack grew by about 1 MB (waypoints are about 1.3 MB of it, uncompressed). | Pack compression. |

## Reputation, mail, dungeons and death (step 7)

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| approx | offline_world.cpp `canAttack` | A neutral NPC with a gossip or quest flag is never attackable, even at hostile standing (vMaNGOS lets you attack it). | Nothing usually; port the exact check if it matters. |
| approx | offline_server.cpp `handleMail` | Batch F: quests' reward letters (RewMailTemplateId: from the quest ender after RewMailDelaySecs, mail_loot_template's items - one a letter - and RewMailMoney; the text is the client's MailTemplate.dbc) and the auction house's letters. Not: a character's first letters; no soulbound check on mailed items. | The item's bind flags. |
| done | offline_bank.cpp, offline_server.cpp | The bank (batch F): 24 slots at a banker (SMSG_SHOW_BANK), items moved whole with CMSG_AUTOBANK_ITEM / AUTOSTORE_BANK_ITEM or a drag between the backpack and the bank (kept packed, like the backpack). Not: bank bag slots (the backpack has no bags either), the guild bank (there are no guilds). | Bags. |
| approx | offline_server.cpp `handleAuction` | The auction house (batch F): listing with the client's filters, selling (deposit: vendor price x stack x time / 2 h x 15 % - 25 % at the goblins'), bids and buyouts (the outbid step of vMaNGOS), cancelling (the bid back, a cut kept), its letters (won, sold - less 5 % / 15 % - expired, cancelled). The Alliance houses share a market, the Horde's another, the goblins' a third. The auction house bot (realm rule AuctionHouseBot) keeps about 250 auctions in each, picked from what the pack's items are worth (vendor price, else 4 x what a vendor pays; whites more than greens, blues, purples), and now and then buys a player's auction whose buyout is up to 1.5 x its worth. vMaNGOS's own AuctionHouseBot reads a config of its own; these numbers are guesses. | Compare with the server's bot settings. |
| approx | offline_raid.cpp | Raids (batch H): companions stay four; a raid fills, as you enter it, with temporary raid allies (realm rule Raid.Allies) to its size (Raid.Size: 10 / 20 / 30 / 40, the raid's own limit at most) - tanks (a tenth), healers (a quarter), then melee and ranged, at your level in pre-raid gear (raid-only loot is left out of auto gear), in groups of five after yours; the client sees a raid (SMSG_GROUP_LIST, a compact grid on the Combat tab, Social > Group by group); party spells reach one group, raid spells all. They are not saved and leave when you leave (a wipe and a run back in: a fresh raid). Lockouts are a realm rule (Raid.Lockouts, off): on, a raid's dead bosses stay dead until its 7 / 5 / 3 day reset (.z lockouts). Microbot's own raid rules aren't known. Dungeon keys, attunement quests and areatrigger conditions aren't checked; only the level is. | Compare with the server; conditions. |
| approx | offline_instances.cpp, extract_boss_scripts.py | A dungeon has one instance; it resets 30 minutes after you leave (vMaNGOS unload time). Batch H: ScriptDev's boss scripts - their timed casts (Reset / UpdateAI timers, EventMaps), casts under a health share and aggro / death / kill lines become spell lists and EventAI for 143 creatures; doors their instance scripts open on a boss's death (11 objects). Hand-ported: Molten Core (the seven rune bosses dead -> Majordomo and his Flamewakers; he yields, the Cache of the Firelord, in Ragnaros's lair he summons Ragnaros; Ragnaros submerges for the Sons of Flame) and Onyxia (takes off at 65 %, fireballs, Deep Breath, whelps; lands at 40 %, Bellowing Roar). Not ported: other bosses' phases and bespoke logic (Nefarian's class calls, Vaelastrasz's event, AQ, Naxxramas ...), MC's runes need no Aqual Quintessence here, no "reset all instances". | The other bosses' scripts. |
| done | offline_server.cpp `handleDeath` | The body is a corpse object in the world (CORPSE_FIELD_*, our model and gear); logging out as a ghost comes back as a ghost (save 11). | |
| approx | offline_durability.cpp | Durability follows vMaNGOS (10 % on death, 25 % more at a spirit healer, 0.5 % a hit for a point, broken = no stats, DurabilityCosts x DurabilityQuality repairs, reputation discount). A switch on the Companions page ("Durability", default on) turns it off. Not done: fall / drowning deaths (the offline world has neither), the 0.05 % parry / block wear, ranged ammo wear, companions' gear never wears (Microbot's playerbots: unknown). | Compare on the server. |
| data | converter `exportSafeLocs` | Graveyards need safelocs.txt (WorldSafeLocs.dbc): re-run the converter once. It also carries the repair cost tables. Without it, a ghost stays where it died and repairs are free. | Re-run the converter. |

## Companions (step 8)

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| unverified | offline_bots.cpp `companionThink` | Rotations are playerbot-style priority lists per spec (stances / forms, taunts, interrupts, debuffs kept up, combo finishers, area spells on packs, healers by how hurt the party is). Microbot's own AI isn't public, so the exact priorities, thresholds and when they use cooldowns can differ. | Watch companions on the server and tune the lists. |
| done | offline_pets.cpp | Pets, demons, totems, guardians (vMaNGOS PetAI / TotemAI / Pet.cpp): Summon Imp..Felhunter, Tame Beast (13535 -> 13481), Call / Dismiss / Revive Pet, TARGET_PET spells (Mend Pet, Health Funnel), the client pet bar (SMSG_PET_SPELLS, CMSG_PET_ACTION / AUTOCAST / ABANDON / RENAME / NAME_QUERY), react / command states, hunter pet XP (GivePetXP, a quarter of a player's, up to the owner's level), pet_levelstats, pets follow across map changes and logouts (save 10), the kill is the owner's. Companions: a random beast for hunters (SummonPetIfNeeded's list), a demon for warlocks, a totem a slot for shamans (SummonShamanTotems). | |
| approx | offline_pets.cpp | Batch E: the player's hunter pet has happiness (it fades every 7.5 s by loyalty, faster in combat; dying costs a level; happy +25 % damage, unhappy -25 %) and loyalty (every 12 s: +20 happy / +10 content / -20 unhappy, kills add a bonus; levels 1-6 by vMaNGOS's tables; at rebellious with none left it runs away - SMSG_PET_BROKEN). A new pet starts unhappy and rebellious; pets from older saves are happy best friends. Feed Pet: food of the family's diet (the converter's CreatureFamily.dbc \"F\" lines; a 1.12 table otherwise), its level against the pet's (35000 / 17000 / 8000 happiness a tick, five ticks). The stable: two slots to buy (StableSlotPrices.dbc \"T\" lines; 5s / 50s otherwise), stable / unstable / swap at a stable master. Batch H: training points (level x (loyalty - 1)) and Beast Training: a tamed beast keeps its own abilities (pet_spell_data, as the teaching spells; the hunter learns a passive one at once, an active one 10 % a time the pet uses it), Beast Training opens the trainer window for the pet (TP costs, the rank it replaces gives its points back), saved with the pet and in the stable; pets from older saves keep Growl and Claw / Bite at their level. Companions' pets keep their abilities by level and stay happy; pet talents (Unleashed Fury ...) do nothing yet. Totem choice for companions is by role (vMaNGOS picks at random). | Pet talents. |
| approx | offline_bots.cpp | Batch D: rogues keep Instant Poison (the rank for their level) on the main hand and shamans their imbue (enhancement: Windfury, else Rockbiter; the others Flametongue / Rockbiter), out of combat when it has run out; companions cure the party (Dispel Magic, Cure / Abolish Disease, Cleanse, Purify, Cure / Abolish Poison, Remove Curse, Remove Lesser Curse - healers first thing, the others between casts); mages Polymorph, priests Shackle Undead, warlocks Banish / Fear, druids Hibernate a second enemy on the party (the `.z ccmark` one first; never the one the tank or player fights; the party leaves it alone); hunters drop a Freezing Trap at their feet when something they aren't fighting comes for them. Realm rule Companion.CrowdControl turns the crowd control off. Microbot's exact rules aren't known (playerbots-like guesses). Batch G: rogues Stealth out of combat, open with Cheap Shot and Sap the crowd-control mark. Not done: Soulstones, other poisons on the off hand, the hunter's ranged / melee dance. | Compare with companions on the server. |
| done | offline_professions.cpp `tickSummonedObjects` | Traps (batch D): a trap object (GAMEOBJECT_TYPE_TRAP) a spell set (SUMMON_OBJECT_SLOT1: Freezing / Immolation / Frost / Explosive Trap) arms after its start delay and springs on the first enemy within its radius with its spell, from its owner; one of an owner's traps at a time. | |
| approx | offline_companions.cpp `buildCompanion` | Talents are a standard leveling build per spec (by talent name). They need the converter's talents.txt; without it, companions have no talents. | Nothing (the converter writes it). |
| approx | offline_companions.cpp `companionAutoGear` | Auto gear is the best item per slot among the pack's obtainable items (creature / chest loot, quest rewards, vendors) for the class, level and role, scored by simple stat weights. Set bonuses, enchants and random-suffix items aren't considered. Microbot's own gearing rule isn't known. | Compare with companions on the server. |
| approx | offline_server.cpp `handleCompanionTrade` | Trading a companion puts what it can wear on at once (an earlier gift it replaces comes back). Items it can't use refuse the whole trade; it takes no gold. | Compare on the server. |
| approx | offline_world.cpp `onDeath` | A dead companion with no healer in the party gets up by itself a minute later. | Microbot's rule. |
| approx | offline_bots.cpp | Out of combat, companions eat and drink without carrying food (the Food / Drink of their level). | Nothing. |
| approx | offline_travel.cpp | Companions don't fly: they wait and are put next to the player where the flight lands (and when the player steps off a ship). | Companions riding along. |

## World and the client

| Status | Where | Gap | A fix needs |
|---|---|---|---|
| open | offline_test.cpp:410 | "no creature spline churn while idle" fails (6 -> 9 moves): idle creatures send more splines than the test expects. It failed before the spell work too. | Look at the idle wander timing. |
| approx | offline_server.cpp | Characters of Kalimdor's races made before b36 stay in Northshire. | Nothing (new characters start right). |
