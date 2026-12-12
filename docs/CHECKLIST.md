# VitaWoW checklist (living)

Order: player-facing first. `[ ]` open, `[~]` code done, needs in-game test, `[x]` done and verified.
Rules: playtester feature requests are NOT listed (only bugs). Update this file in the same commit as the work.
Mandate: everything about the player character matches vanilla 1:1, except camera spells and what can't work in single player or on the Vita.

## A. Debug / test mode (so the owner can reach everything)
- [~] `.dbg` chat commands offline (type in chat): help, tele (named places: `.dbg places`, and coordinates), speed, fly, noclip, level, money, item (by id or name), learn (spell id / all of a class), cd, heal, god, skill, rep, mount, fall, home. Spec in `docs/DEBUG.md`.
- [ ] Test kit command: `.dbg kit <class>` - gear, bags, consumables, reagents for that class's spells.

## B. Character parity (player-facing)
### B1. Talents and spells
- [~] Dummy / script talents: audited with the converter's `talents.txt` (all 460 lines; every talent whose spell is a dummy / class script, or a proc whose trigger spell is missing). Found and added: Preparation (rogue cooldowns), Improved Drain Mana (15 / 30 % shadow damage), Improved Scorpid Sting (Stamina share, spell 19486 arrives with the pack), Nightfall. Soul Link has no vMaNGOS code either (nothing to match). The rest are data-driven or already scripted. Needs an in-game pass per class with `.dbg learnall`.
- [~] Pet-modifying talents (Unleashed Fury, Improved Imp, ...): pets take their owner's spell mods; stale pet auras (old ranks, unlearned talents) are removed on refresh. Needs an in-game check.
- [~] Procs: Judgement of Light / Wisdom (the attacker gets the heal / mana; Wisdom's spells 20268 / 20352 / 20353 arrive with the next pack rebuild), Nightfall, Improved Mend Pet, Corrupted Healing and the druid T3 bonuses (class-script procs, aura 112) added; test for Judgement of Light in the suite. Seal Fate, Ruthlessness, Setup are data-driven (trigger spell present). Off-hand and ranged weapons' own proc swings are in (checked: `procHand_`, `itemCombatProcs`). Also in now: Pyroclasm (only Soul Fire / Hellfire / Rain of Fire, chance split over the ticks), Shadowguard, Blessed Recovery (a third of the share of damage taken), Aspect of the Cheetah / Pack (ignored at amount <= 1). Also in: Lightning Shield (rank table), The Ten Storms / Earthfury / Scarab Brooch / Mana Drain / Deadly Swiftness / Illumination / Cheat Death / Setup, Talisman of Ascendance and Consequences gates; Vampiric Embrace only heals for its caster's own damage. Suite tests: Lightning Shield, Shadowguard.
- [~] Aura interrupts as vMaNGOS: ACTION (0x4, start of a cast, stealth/invisibility rules of ShouldRemoveStealthAuras), ACTION_LATE (0x10000) + ATTACKING (0x1000) at cast end, ITEM_USE (0x2000, item use only), TURNING, mount / dismount, entering / leaving water, interacting (NPC), looting (objects / corpses), shapeshifting. Needs the full suite and in-game test. Not done: sheathing (no sheath state offline).
- [~] Druid forms: Heart of the Wild's form spells 24899 / 24900 (done; the spells must be in the pack: a pack rebuild adds them) (checked against vMaNGOS HandleShapeshiftBoosts: this is the only form modifier missing; the form passives, Furor, Leader of the Pack are in); form display ids diffed against vMaNGOS (all match; Spirit of Redemption's 16031 added; there is only one table). Not done: the form's model scale (0.8 for cat / travel / aquatic / ghost wolf).
- [~] Far Sight aimed spot: the cast's destination reaches the eye (effect 72); needs an in-game test with `.dbg learn 6196`.
- [~] Offline possession steering (Mind Control, Eyes of the Beast, Eye of Kilrogg): written, never run against a client.
### B2. Combat numbers
- [~] Partial resists as vMaNGOS (resist table, vulnerability, level difference: in `spellResistChance` / `rollPartialResist`). Still open: creature template resistances in the pack (PETX) - needs the world dump.
- [x] Creature spell power, crit and resistances: the template's resistances (PETX) now reach the unit state; mobs never crit with spells (totems and pets of a player do); spell power on creatures is only from auras (vMaNGOS pets' bonus damage is always 0; the rank rates default to 1). Flat damage-taken auras (Judgement of the Crusader ...) now apply to spell damage by the spell's coefficient (SpellDamageBonusTaken), including Hammer of Wrath. Pets and totems now take their owner's spell modifiers (GetSpellModOwner).
- [~] Creature stats per level / AP / regen (pack needs `creature_classlevelstats` from a world dump).
### B3. Items, skills, durability
- [x] Durability: fall / lava / drowning / fatigue deaths already take 10 % (environmentalDamage); there is no ammo wear in vMaNGOS (only thrown weapons, done).
- [x] Skills: mono-value skills as vMaNGOS `GetSkillRangeType`: armor and languages are fixed (1/1, 300/300); weapons, defense and class lines follow the level (max = level x 5; ALWAYS_MAX lines start at the maximum); Dual Wield stays 1/1. Old saves get their class lines raised on the next refresh.
- [x] Hand-written handlers diffed against vMaNGOS: Spirit of Redemption, Berserker Rage (rage x1.3), Slaying (melee and spell crit multiplier), Hammer of Wrath (spell power bonus as a melee swing) all match. Predatory Strikes, Shatter: match. Hammer of Wrath's taken-damage mods (SpellDamageBonusTaken) are in too. Judgement of Command is unchanged (its taken mods go through the plain spell path).

## C. Online -> offline export (1:1)
- [x] Random-suffix item properties are carried (`prop` per item, from ITEM_FIELD_RANDOM_PROPERTIES_ID); the offline side keeps one only when the pack has `ItemRandomProperties` (needs your data, section E).
- [~] Pet: level, xp, happiness, loyalty, name, taught abilities, health percent (new) are carried. Offline does not save autocast / stance, so there is nothing to carry them into.
- [x] Active buffs are no longer exported or imported (decision: they don't carry over).
- Accepted as is: quest history beyond chains (a DB dump adds `done` lines), played time, mail / auction / bank history.

## D. Playtester bugs (need in-game testing; owner will return to them)
Fixed, awaiting confirmation: buff / mount durations, take-off and delete items, bags, item stats, hearthstone, `/unstuck`, white-gnome mage, units sinking or flying, chests, Charge, Deadmines second-boss doors.
- [~] Loot window opens about every other kill: the server's corpse range check was 6 yd (2D); now 12 yd, the client's own reach check decides. Needs an in-game check.
- [ ] No bow-draw animation (SPELL_GO trace in; need a log).
- [~] Gather nodes / quest items: Square shows, nothing happens; quest items unusable from bag or world. b433 (Milly's Harvest): "cannot attack that target" - the interact button started an attack whenever the in-combat flag lingered with no enemy / lootable corpse selected; it now uses what is in reach first (`game_ui.cpp`). Needs a device check; if it still fails, the `use:` lines of `offline_trace.txt`.
- [~] Books, signs and plaques (type 9 / goober pages, readable items): page_text is in the pack, the server answers page queries and READ_ITEM. Chairs (type 7): sit on use. Both need an in-game check.
- [ ] Companion quests do not always count kills (re-login fixes).
- [~] Gryphon flight (b433 log): the server landed the player at the destination at once while the client never saw a flight. Cause: `tickFlight`/`flightPoint` took `nowMs - flightStartMs_` unsigned; a packet clock 1 ms past the step clock wrapped it to ~49 days. Fixed with `flightElapsed()` (clamped at 0). Needs a device check.
- [~] Equip refusals say why (b433 tester: "You can never use this"): `World::equipWhy` names the level, the classes or races that can use it, the skill rank, or the armor / weapon proficiency not learned; sent after the standard SMSG_INVENTORY_CHANGE_FAILURE fields as a C string (our client shows it, a stock client ignores it). Needs a device check.
- [~] Booty Bay ~1 fps (b433 log): world steps of 0.7-1.5 s on the main thread, GPU fine. Suspect grid A* (`findPath`, the client wallFn per cell). Now one search a world step, a cooldown of 8x the last search's time (max 4 s), 5 s back-off after a failed search, grid 25x25 and 220 cells. Not confirmed on a device; the next log's `offline: ... sim avg` shows it.
- [ ] Stormwind - Ironforge tram.
- [~] b433: a mounted player is now thrown off when hit or when starting an attack (`World::dismount`); stealth / invisibility sets UNIT_FIELD_BYTES_1 byte 3 and the client draws the unit translucent. Both need a device check.
- [ ] b433: sky texture red and fixed; accessory "You can never use this" (needs the item's name: class / race mask of the item vs the character); both need the tester's logs.
- [~] b433 request (feature, asked for by the owner): black strips at the sides on the Vita - the world picture is now stretched to the full 960x544 (`platform/src/layout.cpp`, Vita only); needs a device check (HUD proportions, taps).
- [ ] Weapon cannot be taken off when both hand slots are full.
- [ ] Rogue stealth and warrior Charge: retest.
- [ ] Pirate Cove / Booty Bay FPS: see the Booty Bay entry above (same area).

## E. Needs data from the owner
- [ ] `spellidx.txt` (exact aura durations), `talents.txt` (talents), `ItemRandomProperties.dbc` + pack rebuild (random properties).
- [ ] World dump with `creature_classlevelstats`, `spell_threat`, `spell_pet_auras`, `item_enchantment_template`, then rebuild the pack.
- [~] Pinned menu tab: tapping beside the window or pressing cancel no longer closes it; SELECT reopens the last menu window (context menu when a window is already open). Vita-only, needs an in-game check.
- [~] Chromaggus (two random breaths, Brood Afflictions), Arlokk (troll/panther phases), Jin'do (Hex, Delusions, totems, ward, Shade) and Buru (Dismember) cast their spell rotations in-house (`offline_inhouse_bosses.cpp`); timings and mechanics follow cmangos's ScriptDev (public mangos-classic: the same vanilla fights, not vMaNGOS's own scripts): Chromaggus's Shimmer every 45 s, Frenzy, Enrage; Arlokk's threat reset on Transform, Vanish and prowlers every 5 s; Buru's fixation, Gathering/Full Speed, Creeping Plague below 20 %, and eggs that burst (100-500 damage by nearness, 15 % off Buru, a Hatchling). Jin'do's skeleton room is not ported.
- [~] Scripted map events (quest escort / defence timers, success / failure scripts): in the core and the exporter; needs the pack rebuilt (`data/offline_ek.w3do`) and an in-game check on a quest such as The Missing Diplomat.

- [~] `.dbg tele` / `.dbg places` without a name opens the places as a pageable list (the flight-master panel, opcode 0x7F0 from the server); pick one and Teleport. Needs a device check.

- [~] b459 round: (1) the sky models are off by default (pad.txt `skymodels 1` turns them on): the gradient sky plus in-house cloud puffs (`rendererSetCelestial`, render.cpp) replace them (Goldshire's red sheet and blue triangle, Brill without clouds); (2) the Goldshire chickens (entry 620, npc_chicken_cluck) carry no quest-giver flag or mark (vMaNGOS clears it at reset; the CLUCK! quest starts after the /chicken emote, not done here); (3) the living cannot talk to spirit healers; (4) a quest giver with no quest for you (grey mark) answers with its greeting window instead of silence; (5) `.dbg tele <place>` takes spaces and partial names ("booty bay"), and a miss opens the list; (6) `.dbg questobj` puts Milly's Harvest in the log and four of its grape bushes in front of you. All need a device check.

- [~] Climate sky: cloud cover = the zone's climate (`sky::climateCover`: Duskwood, Deadwind, Tirisfal, the Plaguelands, Swamp of Sorrows, Dustwallow, Darkshore overcast; Tanaris, Silithus, Durotar, Badlands, Un'Goro nearly clear) filled up by rain and snow, eased over ~20 s. More cover: more and wider puffs, faster drift, a greyer and darker sky, closer fog, weaker god rays and shadows (x(1-0.75 cover)). No extra draw cost (fixed vertex count). pad.txt weathertest (e.g. 1.8) previews rain. Storm clouds: from cover 0.5 up, 14 dark slate puffs (alpha-blended in a second draw of the same buffer, drawn over the sun's disc) darken the sky: overcast zones and rain/snow. Device check needed (is the blend right, is it dark enough, is it too much?).

- [~] Argent Dawn everywhere: the pack carried the Scourge Invasion's spawns (game event 17 and its phases, disabled in the database but not flagged as a holiday); the exporter now drops all disabled events' spawns. New pack (no reconvert). Check the capitals and Stormwind/Orgrimmar gates for Argent Dawn NPCs outside Light's Hope, the Chapel and Chillwind.

- [~] w3dvita progress bar: w3dconv prints `@progress done total` (one line per tile; --all / --extras plan the total tiles up front, an instance counts as one, --dungeons counts maps) and the window shows a counting bar plus "41% (n of N)" for the running step; steps that report nothing (sound, interface, texts) keep the moving bar. Needs the new w3dconv.exe next to w3dvita.exe (an old one just keeps the moving bar). Never run on Windows.

- [~] Converter: the horizon meshes (hlod) are separate from the capitals' visibility lists (pvs, up to an hour): the "Horizon meshes" button and the after-Whole-game box make only the horizon; a second box adds the visibility lists; tools/windows/make-horizon.cmd is the script for the horizon alone. Never run on Windows.

## F. Test queue for the next device build (b450 and later)
Send the consolidated log after each item that fails.
1. Gryphon flight from Morgan's Vigil to Booty Bay: does the flight show, and does it end at the destination (not instantly)?
2. Booty Bay: fps while walking the docks and the town; the log's `offline: ... sim avg` lines should be well under 100 ms.
3. Mounted: take a hit, and start an attack - you should dismount.
4. Rogue Stealth / Vanish / invisibility potions: the unit should look translucent.
5. Milly's Harvest and other ground quest items: Square picks them up, no "cannot attack that target". The owner reproduces it OUT of combat, so the in-combat theory (b433 fix) is not the whole cause. The next log has `interact:` lines (selected target, which branch fired, what the server answered).
6. The accessory refusal: the message now says why; report it with the item name.
7. Screen: no black strips on the Vita; HUD proportions and touch still line up.
8. Red / static sky: send a log from a daytime spot and a sunset spot.

- [x] Talent diff against vMaNGOS (class by class): spell-mod ops 3/4/12/18/19/23/28 and auras 98, 132, 150, 166/167, 174/175, 184-188 now have consumers (details in PARITY_GAPS.md). Premeditation (148) and stealth level (154) too. Not device-tested.

## G. Tools
- [~] `w3dvita.exe` (converter/gui/w3dvita.cpp, core in vita_core.h): a window with a drop target for the WoW Data folder (also drop on the .exe, the client folder works too), one button per script (quick test, whole game, texts, grass and sky, map pictures, horizon and visibility), log, cancel, settings in w3dvita.ini. Compiled with MinGW here, never run on Windows. The .cmd scripts also accept the client folder above Data.

- Converter: grass was never made for a 1.12.1 client. Its GroundEffectTexture.dbc has 7 fields (ID, doodad[4], amount, terrain); the reader wanted 9+ and skipped silently ("not found (no grass)"). Now reads both layouts (equal weights without the weight columns), and the log line says rows x fields. Verified only up to the table read (no terrain MPQ here): check the grass counts in the log of the next "Update grass and sky" run.

- Running NPCs stuttered (patrolling Stormwind guards): idle creatures > 45 yd away step one tick in four with 4x the distance (the Booty Bay perf thinning); at run speed that is a 1.4 yd jump 5 times a second. Creatures running along a waypoint path are now exempt (a first, broader exemption of every runner made the spell suite fail Thaddius's Polarity Shift, so it is limited to paths). Cause not confirmed on the device; check the same guards again.

- Gnomeregan: Emi Shortfuse's Grubbis event ported from vMaNGOS (gossip, 19 waypoints, cave-ins, charges, 7 ambush packs, Grubbis/Chomper, red rockets); the pack was missing the Grubbis/Chomper templates (EK_SUMMONS). Test: the fourth charge brings Grubbis, killing him completes it. Blackrock Depths Jailbreak: Windsor aggro lines, Reginald's Frenzy, freed prisoners vanish (untested). Edge of Madness: not ported, vMaNGOS has it deactivated and no spawn rows. Valthalak: no trigger in the core.

- Stormwind Rendezvous / The Great Masquerade: Rowe gossip -> Windsor rides in -> quest 6403 -> the walk, the salutes, Marcus, the unmasking, the Elite Guards, quest done (test: 'The Great Masquerade'). Needs the pack's new templates (12580, 12581, 12739, 12756) and the texts. Katrana is gone for 30 minutes after it. Untested on device.

- Talent audit sample (Master of Elements, Ignite, Eye for an Eye): Eye for an Eye now needs a magic crit, caps at half max health, and deals holy damage (as 25997 does). Untested. The other talents are unaudited.

- [x] Talent audit: Improved Blizzard, override-class procs to the victim (1173578)
- [x] Talent audit: Combustion charges and stacking; Vampiric Embrace heals the party (untested in game)
- [x] Talent audit: central proc dispatch (heals, abilities, cast end), proc gate per vMaNGOS, Frost Warding / Improved Fire Ward
- [ ] Talent audit: triggered effects of the talents listed under "Not audited" in docs/PARITY_GAPS.md

- [x] Extra attacks (pending/locked rule, Flurry exclusion), Improved Sap never procs, vMaNGOS IsPositiveSpell for proc target/flags (2026-12-12)

- [x] Login screen: the build number in the bottom left corner (own line under the client version); CI retries the link with W3D_TEXT_PAD when vita-elf-create runs out of room after the code segment (builds 576 and 579 failed that way) (2026-12-12)

- [x] Quest objects / herbs / ore / locked chests: the interact button casts Opening at the object; the offline server dropped the object guid of the cast (TARGET_FLAG_OBJECT) and used the selection, so "invalid target / can't attack that target" (the `.dbg questobj` bush). Suite: Opening on the grape bush (2026-12-12)
- [~] Grass: b574 log shows tiles with ground effects but no clumps built; the grass diagnostic now logs per tile (effects, models asked for / loaded) and the build counters (cells, no model, no ground height) to find why (2026-12-12)
- [x] `.dbg questobj [type] [n]`: spawns quest objects of every type (goobers, chests, buttons, doors, texts, spell casters, rituals) with their quests in the log. Engine test: all 6 sampled quest goobers give use credit (via `useGameObject`). Not verified: the on-device interact path for each type.
- [x] Clouds: 10 banks (was 6), a fair sky shows ~6 of them instead of ~3 (cover 0.35); Elwynn and Westfall cover 0.45 (still below the 0.5 where storm clouds start). Look only, not verified on the device.
- [x] Diagnostics: perf_events.txt "interact: ... via <path>" (cast spell N / CMSG_GAMEOBJ_USE / quest item), "offline object use: request <guid> found|NOT FOUND" and the use result; the converter prints each grass model it adds or fails ("grass effect N model k ... NOT ADDED"). b585 log: the pack has grass effects with no models (every grass model failed to convert) - no grass until the pack is reconverted with the fixed models.
- [x] Converter window (w3dvita.exe): the window text itself in English, Deutsch, Français, Español, Русский (button bottom right, live, remembered in w3dvita.ini; gui/gui_text.h). No --locale. Texts tested for completeness; the window not run, long German/Russian lines not seen on screen.
- [ ] Converter grass: the 1443551 log showed the model names cut at the front (column 1 of GroundEffectDoodad is not the name offset on this client). The converter now picks the column whose strings are .mdl/.m2 names and prints the raw rows. Names tried as given, then World\NoDXT\Detail\. Syntax-checked only; needs a converter run + log_extras.txt.
- [x] Converter grass (12e9708 log): GroundEffectDoodad name column is 2; 8.1M cells, 292 models. Missing: ArathiScr01, SilverPineBus01.
- [ ] Grass: collectGrass gave up the WHOLE frame at the instance cap (return before the visible lists were filled), so with a dense pack grass showed only in one spot / direction. Now every candidate is collected and the nearest cap are drawn. PC build only; needs the device.
- [x] EventAI events' own condition (creature_ai_events.condition_id, vMaNGOS CreatureEventAI::ProcessEvent) was never evaluated: 289 events in the pack carry one. Undercity civilians (4549, 4551, 4575, Innkeeper Norman 6741) said the Scourge Invasion line "How dare the Scourge attack Undercity!" at anything in line of sight; their condition 3322 (OR of 3319-3321, SWAP_TARGETS: the unit in sight must be an invasion creature 16394 / 16382 / 16383) is now checked. Not verified on the device; the suite shows no change.
- [x] Item loot plays the pick-up sound: the offline server sent a chat line but never SMSG_ITEM_PUSH_RESULT (the client's "lootitem" sound and its own "You receive loot" line hang on it); every item gain now sends it instead of the chat line (also vendor buys, quest rewards, crafts, as they already said "You receive loot").
- [x] Run log: `update block:` label for CREATE2 was "out of range" (kBlock lacked the CREATE2 entry), so created objects looked like removals; "offline cast N at object G started | failed: code | ended with result | opened the loot" lines now in perf_events.txt. Engine test: `.dbg questobj` (all types) through the interact button with the converter's real locks.txt on both sides, from 4.6 yd - all 6 respond (chests open, goobers used, the altar's quest item path).
- [ ] Stormwind patrol guards stutter while running (reported twice): not diagnosed. sendMovementToClient sends every moving unit as a straight run spline along its facing every 400 ms (never a walk flag, z flat); the city also runs at ~17-20 FPS on the 3DS (every frame a hitch). Needs a look at what a patrolling guard sends.
- [ ] Skinning prompt after looting (regression report): engine + client flow passes in the suite (useVerb "Skin", softInteract, interact, skin loot) when the character knows 8613 and carries a Skinning Knife; the reason it does not show on the device is not found yet.
- [x] Skinning prompt: GameSession::canSkin required the base spell 8613 in the book; a skinner who learned a higher rank (8617 / 8618 / 10768) keeps only that one, so the "Skin" prompt never came although the hotkey (the rank's own spell) worked. canSkin and skin() now use the highest rank the book holds (herb 2366..11993, mining 2575..10248 likewise). Suite: a book with only 8617 still offers Skin. Not verified on the device.
- [x] Leaving single player untracked every quest: the quest watch synced against an empty log (the character is gone once the session ends) and saved that. It now syncs only while our own character exists.
- [x] Run log header: the Vita build says PS Vita / VPK / game heap instead of New 3DS / .3dsx / Homebrew Launcher; settings line without the 3DS top screen; interact line says twinstick (was new3ds). Vita branch compiles only in the Vita CI.
- [ ] Spell suite: Noth's balcony check ("at 90 s Noth on his balcony", "back on the ground", "his champions come") fails at 99f9d75 as well on a rerun; it passed an hour earlier on the same code. Not caused by these changes; not investigated (time of day?).
- [ ] Target self (UNVERIFIED on device, tap code is Vita-only so not compiled in the PC build): a tap on your own character in the world targets you (only with the camera out, exact box hit, never the near fallback; no interact on a second tap); Controls > "Tap portrait: Target self" (default on, saved as tapportrait) makes a tap on the player frame portrait target you (WoW layout only). Log line: "input: portrait tap: target self".
- [ ] Triangle + L / R target cycling (UNVERIFIED on device): R + Triangle = next target, L + Triangle = previous, through one list of enemies within 40 yd ordered by distance only; the press no longer sets the old hold-L/R targeting mode (ring + aim flashed for a frame) (the old key included the angle to our facing, so the list re-sorted under every press and the cycle bounced between a few units; L used to cycle friends instead). Friends: touch, or L + Circle (self), L + D-pad (party).
- [x] `.dbg questobj2 [quest id | title]`: one quest + its objects (use-object objectives, chests whose loot or quest loot holds its items); default Milly's Harvest. Suite: places 6 grape bushes.
- [ ] Controls page (Vita): the Tap portrait row sat under the Debug page / Quit buttons (b612). Rows are now 19 px (start 2 px higher) and Debug / Quit 20 px high, so seven rows end at 175 and the buttons start at 176. UNVERIFIED on device.
- [x] Corpses: a body with nothing left to take (no loot and not skinnable, or skinned and emptied) despawns 30 s later (Vanish; the spawn keeps its respawn time and comes back through the activation pass). Skinnable and unlooted bodies stay. Suite: skinned wolf there at 20 s, gone at 34 s. Not seen on device.
- [ ] `.dbg profiler test` (UNVERIFIED on device): measured flight over Goldshire, Undercity, Orgrimmar (profiler.cpp, profiler_core.hpp; unit test game/tests/profiler_test.cpp passes on the PC); GL layer counters (draws, program switches, uniform uploads, bind calls, buffer lookups / uploads, time inside the draw calls) in c3d_gl.cpp (compatGlStats). Needs a real Vita run: send perf_events.txt (first lines say PS Vita; PROFILE lines have the report).
