# Parity: the ScriptNames the static scan flagged, confirmed one by one

Item 5 of `PARITY_REMAINING.md` listed about 100 ScriptNames with no reference in the engine. This is the confirmation: every ScriptName on a `creature_template` / `gameobject_template` row of the 2021 vMaNGOS dump whose script name, and whose entry numbers, appear nowhere in `net/`, `tools/offline_data/*.py` or the extracted JSON files (131 scripts: 95 creature, 36 object), checked against the vMaNGOS C++ in `src/scripts`.

Verdicts: **PORTED** (done on this branch), **GAP** (the engine lacks it; a player can notice), **GAP (minor)** (cosmetic, a pet item, a rarely used object), **ESCORT (ESC2)** (an escort / quest-hook script `extract_escorts.py` already carries into the pack's ESC2 section; what it lacks is the generic-escort list of item 5 of the parity list, not a script), **FALSE POSITIVE** (the engine does it by another mechanism, or there is nothing to do), **ACCEPTED** (holiday, battleground, war effort, multiplayer-only or GM tool).

Counts: PORTED 71, GAP 0, GAP (minor) 1, ESCORT (ESC2) 16, FALSE POSITIVE 5, ACCEPTED 40 (total 133; r5 added the gargoyle and toxic-tunnel rows the scan missed and closed the stale escort GAPs).

Real gaps (PORTED + GAP + GAP (minor)): 72. Not gaps (ESCORT + FALSE POSITIVE + ACCEPTED): 61.

## Method and two findings about the extractors

* A name or entry number in the engine was only taken as proof when the code it sits in does what the vMaNGOS script does; many number hits are coincidences (a quest id that is also a spell id).
* `extract_boss_scripts.py` keyed the scripts it reads by the **file name** for instance scripts (`instance_naxxramas`, `instance_temple_of_ahnqiraj`, and a dozen more: its `Name = ...; GetAI = ...` pattern ran on across `RegisterSelf()` into the next script's block), while `export_world_sql.py` looks a creature's list up by its script name. FIXED 2027-01-01: the pattern stops at `RegisterSelf()` (boss_scripts.json regenerated: `spirit_of_naxxramas_ai`, `mob_qiraji_mindslayer`, `npc_pallid_horror`, `npc_simone_seductress`, `npc_solenor`, `npc_watchman_doomgrip`, `npc_twilight_corrupter`, `npc_reste_mana`, `npc_death_talon`, `ward_zumrah`, `boss_arlokk` now carry their own lists) and `tools/offline_data/add_boss_script_casts.py` writes the two Naxxramas / AQ lists into the shipped pack without a rebuild. The other regenerated entries reach their creatures at the next full pack rebuild; they are not in the pack yet.
* `escort_scripts.json`'s `__hooks__` carries gossip / quest hooks for `npc_plucky_johnson`, `go_table_theka` and two area triggers, so those are not gaps.

## The table

| script | entries | vMaNGOS does | engine status | verdict |
|---|---|---|---|---|
| `boss_dragon_of_nightmare` | 14887, 14888, 14889, 14890 | Ysondre / Lethon / Emeriss / Taerar: Mark + Aura of Nature, Seeping Fog, Noxious Breath, Tail Sweep, Summon Player, a special at 75 / 50 / 25 % | nothing: the four stood as plain creatures (no spells in the pack) | PORTED |
| `go_putrid_shroom` | 180517 | Putrid Mushroom (Emeriss's dead): trap object, deleted after 2 min 1 s | the object is in the pack, nothing summons it; the trap spell was missing | PORTED |
| `npc_demented_druid` | 15260 | Ysondre's druid spirit: Curse of Thorns, Moonfire, Silence | no AI | PORTED |
| `npc_dream_fog` | 15224 | Dream Fog guardian: aura 24777 (sleeps what it touches), retargets the dragon's threat every 6-10 s | no AI | PORTED |
| `npc_shade_of_taerar` | 15302 | Shade of Taerar: Acid Breath, Poison Cloud; three dead end Taerar's banishment | no AI | PORTED |
| `npc_spirit_shade` | 15261 | Lethon's Spirit Shade: after 2.5 s runs to him, Dark Offering heals him, gone | no AI | PORTED |
| `boss_mushgog` | 11447 | Mushgog (Feralas): Spore Cloud, Roots, Thorn Volley, Invocation, Enrage; Griniblix announces; 1 in 6 a Black Lotus | PORTED 2026-12-31: offline_world_scripts.cpp (timers rearm only on CAST_OK, Invocation pulls a player above z 142 down with the 25681 visual, Enrage under 20 %, Griniblix yells 9502 on the pull, 1-in-6 Black Lotus 176589 at y-5); texts/spells added to the pack | PORTED |
| `go_beached_quest` | 175226, 175227, 175230, 175233, 176190, 176191 ... | Darkshore beached sea creatures: accepting quests 4722-4733 gives the item (12289 / 12292 / 12242) | no script | PORTED |
| `go_dusty_rug` | 1728 | Hillsbrad Dusty Rug: on quest reward the farmers walk to the tainted keg and drink | no script | PORTED |
| `go_foulweald_totem_mound` | 178206 | Ashenvale totem mound: starts the Foulweald event (two Foulweald, 170 s timer) | no script | PORTED |
| `go_mark_of_detonation` | 177668 | EPL Mark of Detonation: the explosives spell kills the nearest scourge structure trigger, credit, fires | no script | PORTED |
| `go_supply_crate` | 176307, 176308, 176309 | Stratholme plagued supply crates (176307-9): opening spawns 1-4 plagued critters / insects / worms at random | no script | PORTED |
| `go_suppression` | 179784 | Blackwing Lair's Suppression Device: vents its trap spell (22247) every 5 s; used, disables for 30-120 s, and for the instance's lifetime once Broodlord Lashlayer is dead | PORTED: offline_mobs_misc.cpp (vent timer, use disables, TYPE_LASHLAYER DONE on his death); the aura's stealth exclusion (`spell_bwl_suppression_aura`) in offline_spells.cpp | PORTED |
| `LazyPeons` | 10556 | Lazy Peons (Durotar, Lazy Peons 5441): sleep aura, wake_up spell gives credit and the peon walks to the lumber pile, works 2 min, goes back to sleep | PORTED 2026-12-31: offline_world_scripts.cpp (Peon Sleeping 17743 kept up, Awaken Peon 19938 credits 5441 only on a sleeping peon, 3 s + 2 s, line 5774, walks to the nearest Lumber Pile 175784 within 20 yd, works 2 min at emote 234, walks home, sleeps); spell/text added to the pack | PORTED |
| `mob_craftsman_omarion` | 16365 | Master Craftsman Omarion: gossip trees for the Argent Dawn Naxxramas crafts (Icebane, Glacial, Polar), requirement skill 225 + rank | PORTED 2027-01-01: gossip tree in offline_server.cpp (skill 225 options, Revered gloves / wrists / Handbook, Exalted chests / cloak, skill 300 + learn spell 28212 ... 28249); the laugh emote on hello DONE 2027-01-01 (r5); not ported: the unused spit line | PORTED |
| `mob_diseased_maggot` | 16056 | Loatheb's Diseased Maggot: Retching Plague aura kept up, evades 40 yd from its pull, aggro only within 1.5 yd, no call for help | PORTED 2027-01-01: offline_naxx.cpp tickNaxxTrash: 1.5 yd aggro, no call for help, Retching Plague 30079 kept up, evades 40 yd from the pull; spell added to the pack (add_spells.py) | PORTED |
| `mob_qiraji_mindslayer` | 15246 | Qiraji Mindslayer (AQ40): Mind Flay / Mind Blast / Insanity on timers; on death casts 26049 on the nearest player | PORTED 2027-01-01: spell list now reaches it (extractor fixed, add_boss_script_casts.py); Mana Burn 26049 on the nearest player as it dies (offline_aq.cpp) | PORTED |
| `mob_restless_soul` | 11122 | Stratholme Restless Soul (Ghost Hunting): hit by the Egan's Blaster 17368 it dies 5 s later, credits the shooter, leaves a Freed Soul that follows him | no script | PORTED |
| `mob_rotting_maggot` | 16057 | same struct without the Retching Plague | PORTED 2027-01-01: as the Diseased Maggot without the plague | PORTED |
| `mob_shadow_fissure` | 16129 | Kel'Thuzad's Shadow Fissure: 3 s after it appears Void Blast, gone 2.25 s later | PORTED 2027-01-01: Void Blast 27812 (added to the pack) 3 s after it appears, despawn 2.25 s later | PORTED |
| `mob_yenniku` | 2530 | Yenniku (Stranglethorn 592): hit by the Bloodscalp's... spell 3607 under quest 592, stunned friendly 60 s, then hostile again | no script | PORTED |
| `mobs_spectral_ghostly_citizen` | 10384, 10385 | Spectral / Ghostly Citizen: Haunting Phantoms every 20 s; tagged by the Blaster it dies in 5 s and 1 in n leaves a Restless Soul; emotes (dance, rude, wave, ...) get replies | no script | PORTED |
| `npc_captured_arkonarin` | 11016 | Captured Arko'narin (Felwood) escort | PORTED: item 2 in PARITY_REMAINING (offline_escorts.cpp) | PORTED |
| `npc_caravan_mule` | 16232 | EPL Caravan mule: passive until attacked; the whole caravan turns hostile together | no script | PORTED |
| `npc_cork_gizelton` | 11625 | Cork Gizelton (Desolace): caravan escort | PORTED: item 3 in PARITY_REMAINING (offline_escorts.cpp) | PORTED |
| `npc_enraged_foulweald` | 12921 | Ashenvale Enraged Foulweald (Totem Mound event): Corrupted Strength, walks to Karang's banner and destroys it | no script | PORTED |
| `npc_Geologist_Larksbane` | 15183 | Silithus Geologist Larksbane: the Field Duty / crystal quest talk, ~15 timed lines and the crystal objects | no script | PORTED (offline_mobs_silithus.cpp; the prisms' GameObject::Use is a spell-less trap: nothing to show) |
| `npc_guard_didier` | 16226 | EPL Guard Didier: when the mule dies he walks home, says and leaves | no script | PORTED |
| `npc_henze_faulk` | 6172 | Henze Faulk: lies dead; Symbol of Life 8593 stands him up, line, evades after 2 min | no script | PORTED |
| `npc_jinxed_voodoo_pile` | 15047 | Zul'Gurub Jinxed Hoodoo Pile: Will of Hakkar on a player within 5 yd, dies after | PORTED 2026-12-31: offline_world_scripts.cpp (Will of Hakkar 24178 on the nearest player within 5 yd, zone combat, dies once the charm is gone; a charmed companion turns, the player keeps their hands); spell added to the pack; a script's cast checks only the target's targetability (`canCastOn`, as upstream), so the not-selectable pile can still cast on the player while `canAttack` stays symmetric for AI/melee. The dump has no spawn of 15047, so it is tested by summoning it | PORTED |
| `npc_Krug_SkullSplit` | 15612 | Silithus Krug Skullsplit's Field Duty Papers event (Shai, Merok, hunter killers walk and talk) | no script | PORTED (offline_mobs_silithus.cpp, with mob_HiveRegal_HunterKiller 15620 and npc_Shai 15615; Merok's AI is commented out upstream) |
| `npc_mistress_nagmara` | 9500 | BRD Nagmara: Potion of Love gossip, she and Rocknot walk off together | offline_mobs_wild.cpp: the potion gossip (quest 4201 done) or the hand-in; she follows Rocknot, two lines, the potion, his walk of points 0 and 9-33 (the bar door opens), the kiss loop. Rocknot's own quest-4295 barrel walk is not ported | PORTED |
| `npc_narm_faulk` | 6177 | Narm Faulk (Dun Morogh): same as Henze | no script | PORTED |
| `npc_plains_vision` | 2983 | Plains Vision (Mulgore) escort | PORTED: item 4 in PARITY_REMAINING (offline_escorts.cpp) | PORTED |
| `npc_reanimated_corpse` | 10481 | Scholomance Reanimated Corpse: Dark Plague aura; on lethal damage feigns death 10 s, then Full Heal and fights on, once | no script | PORTED |
| `npc_rigger_gizelton` | 11626 | Rigger Gizelton: quest accept resumes Cork's path | PORTED: item 3 in PARITY_REMAINING (offline_escorts.cpp) | PORTED |
| `npc_shakes_o_breen` | 2610 | Shakes O'Breen (Arathi) escort | PORTED: item 1 in PARITY_REMAINING (offline_escorts.cpp, not ESC2) | PORTED |
| `npc_threshwackonator` | 6669 | Threshwackonator (Darkshore): follower - gossip starts it, hostile at Gelkak | no script | PORTED |
| `npc_unstable_corpse` | 10480 | Scholomance Unstable Corpse: Dark Plague aura on aggro (12038), Explosion on death | no script | PORTED |
| `spirit_of_naxxramas_ai` | 16164, 16449 | Spirit of Naxxramas: Shadow Bolt Volley every 10 s, a portal 5 s into the fight (summon 16420 + 28384), leaves with it | PORTED 2027-01-01: Shadow Bolt Volley from the pack spell list (extractor fixed, add_boss_script_casts.py), stealth detection, Portal of Shadows 5 s into the fight (gone with him); the summoner visual 28383 DONE 2027-01-01 (r5, visual only) | PORTED |
| `dark_touched_warriorAI` | 16156 | Dark Touched Warrior (Naxxramas horse riders): at 50 % health flees to the nearest 16067 horse | PORTED 2027-01-01: at 50 % health runs once to the nearest Skeletal Steed within 100 yd (offline_naxx.cpp) | PORTED |
| `go_anub_door` | 181126 | Anub'Rekhan's door: the first use makes him greet / taunt, the door then cannot be used | PORTED 2027-01-01: first use: Anub'Rekhan greets or taunts (random of five lines), then the door takes no more uses (offline_objects.cpp / offline_naxx.cpp) | PORTED |
| `go_bay_of_storms` | 180670 | Azshara Bay of Storms object: plays an animation 0..2 every 3-8 s | PORTED 2027-01-01 (parity/r10-leftovers): event script 9542 already summoned it (command 76, not a spell - the old note was wrong); only the template was missing, now in the pack and in MOBS_OBJECTS. Engine cycles custom anims 0,1,2; client stores the id and plays the matching model sequence if the converted blob carries it (unproven on device). Maws (15571) still has no AI | PORTED |
| `go_containment_coffer` | 122088 | Containment coffer: despawns after 20 s | object stays up (cosmetic) | PORTED |
| `go_corrupted_plant` | 164885, 164886, 164887, 164888, 171939, 171942 ... | Felwood corrupted plants: quest reward lets the plant be cleansed | no script | PORTED |
| `go_door_lever_dm` | 101833 | Deadmines lever: refuses when the Defias door is open | no script | PORTED |
| `go_forged_seal` | 175322 | Dustwallow forged seal: despawns after 3 min | no script (objects stay) | PORTED |
| `go_herod_lever` | 101855 | Scarlet Monastery lever: toggles Herod's door 101854 | PORTED: offline_mobs_misc.cpp (UseDoorOrButton / ResetDoorOrButton on the nearest door within 40 yd); the door also still opens at Herod's death (offline_ek_dungeons.cpp) | PORTED |
| `go_panther_cage` | 176195 | Thousand Needles cage: opening during quest 5151 frees an Enraged Panther that attacks | no script | PORTED |
| `go_sandworm_base` | 180795 | AQ sandworm base: first use plays the animation, the second removes it | no script | PORTED |
| `go_scarlet_cannon` | 176216, 176217 | Stratholme's Scarlet cannon: spawns the cannonball object and uses it | FALSE POSITIVE for the boss: Cannon Master Willey's gate is done by the dungeon script; the player-used cannon is not (now: Cannon Fire 17278 lands at its spell_target_position, `offline_ek_dungeons3.cpp`) | PORTED |
| `go_transpolyporter` | 142172, 142176 | Gnomish Transpolyporter: only works with item 9173 | no script | PORTED |
| `go_unforged_seal` | 175321 | Dustwallow unforged seal: despawns on use or after 3 min | no script | PORTED |
| `mob_annora` | 11073 | Annora (Uldaman): invisible and immune until the 7078 scorpions within 30 yd are dead, then walks out | PORTED: offline_mobs_misc.cpp (hidden + immune to player/NPC, walks to (-164.3657, 210.7687, -49.572); the immune flags stay, as upstream never clears them) | PORTED |
| `mob_freed_soul` | 11136 | Freed Soul: says one of five lines on spawning | no script | PORTED |
| `naxxramas_plague_slime_ai` | 16243, 16783, 16784, 16785 | Plague slimes: every 9-12 s change colour (28987-28990, scale 2), call for help in 10 yd | PORTED 2027-01-01: colour at once and every 9-12 s in combat (spells 28987-28990, added to the pack), scale 2, call for help 10 yd; UpdateEntry DONE 2027-01-01 (r5: faction / damage / swing of the named slime, health percent kept) | PORTED |
| `naxxramas_gargoyle_ai` | 16168, 16446 | Stoneskin / Plagued Gargoyle: an idle 16168 stands in stoneform (29153, not selectable, stealth detection), wakes for a player within 17 yd in sight; Acid Volley 29325 (2.8-6.5 s, then 8 s; db guid 88095 exempt), Stoneskin 28995 under 30 % with line 10755; cannot leave the plague wing | PORTED 2027-01-01 (r5, offline_naxx.cpp tickNaxxTrash; spell 29153 added to the pack by add_naxx_trash.py, text 10755 already there); with `spell_gargoyle_stoneform` (stand state 10 + not selectable on apply) | PORTED |
| `toxic_tunnel_ai` | 16400 | Toxic Tunnel: never attacks, poison aura 28370 kept up, evades 5 s after entering combat | PORTED 2027-01-01 (r5, offline_naxx.cpp tickNaxxTrash) | PORTED |
| `npc_emerald_dragon_whelp` | 8776 | Emerald Whelpling pet: Acid Spit every 2 s | no script | PORTED |
| `npc_gnomish_battle_chicken` | 8836 | Gnomish Battle Chicken pet: Chicken Fury when hurt (25 s), Battle Squawk once after 30-80 s | no script (the item's pet fights as a plain pet) | PORTED |
| `npc_goblin_bomb_dispenser` | 8937 | Goblin Bomb Dispenser pet: passive bomb, explodes after 1 min | no script | PORTED |
| `npc_goblin_land_mine` | 7527 | Goblin Land Mine: armed after 10 s, detonates within 5 yd of an enemy, gone in 70 s | no script | PORTED |
| `npc_mission_possible_but_not_probable` | 7288, 7307, 7308, 7310 | Barrens Venture Co. mobs: take extra spells from rogue Garrote / Rupture / Ambush (Mission: Possible) | offline_mobs_wild.cpp (mobsWildSpellHit): the four mobs cast their extra spell when hit by the rogue finishers | PORTED |
| `npc_oozeling_jubjub` | 14878, 15429 | Jubjub the oozeling pet: runs to a Dark Iron Mug, guzzles it | no script | PORTED |
| `npc_pats_hellfire_guy` | 15073 | Pat's Hellfire guy: casts Hellfire visual 2 s after spawn | cosmetic | PORTED |
| `npc_scholomance_student` | 10475 | Vectus's students: Aggro turns Marduk / Vectus hostile; transform aura on respawn; the last one dead breaks the group | no script | PORTED |
| `npc_screecher_spirit` | 8612 | Feralas Screecher Spirit: gossip text 2039, credit, becomes unselectable | no script | PORTED |
| `npc_shahram` | 10718 | Shahram: casts a blessing / curse of Shahram on the player, then leaves | no script (the Shahram quest item summon) | PORTED |
| `npc_spectral_projection` | 11263 | Scholomance Spectral Projection (Viewing Room): when hit by Projection Leech the caster heals 1000 and it vanishes | no script | PORTED |
| `npc_target_dummy` | 2673, 2674, 12426, 16111 | Engineering target dummies: spawn effect, passive spell, vanish after 15 s | no script | PORTED |
| `TotemGlebe` | 5925 | Totem of Glebe: removes any aura but its own buff | no script | PORTED |
| `npc_ame01` | 9623 | Ame 01 (Un'Goro): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_arei` | 9598 | Arei (Felwood) escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_dalinda_malem` | 5644 | Dalinda Malem (Desolace): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_daphne_stilwell` | 6182 | Daphne Stilwell (Westfall): escort quest 1651 | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_grark_lorkrub` | 9520 | Grark Lorkrub (Burning Steppes 4121): escort with three ambushes | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_keeper_remulos` | 11832 | Keeper Remulos (Moonglade): the Eranikus event | ESCORT / events: in escort_scripts.json (the long event is only partly there) | ESCORT (ESC2) |
| `npc_kinelory` | 2713 | Kinelory (Arathi): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_lakota_windsong` | 10646 | Lakota Windsong (Thousand Needles): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_paoka_swiftmountain` | 10427 | Paoka Swiftmountain: escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_rinji` | 7780 | Rin'ji (Hinterlands): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_rocknot` | 9503 | Rocknot (BRD): escort to the barrel with ale quest | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_ruul_snowhoof` | 12818 | Ruul Snowhoof (Ashenvale): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_stinky_ignatz` | 4880 | Stinky Ignatz (Dustwallow): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_therylune` | 3584 | Therylune (Darkshore): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_wizzlecranks_shredder` | 3439 | Wizzlecrank's Shredder (Barrens): escort | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `npc_yehkinya` | 8579 | Yehkinya (Tanaris): escort after the Hakkar quest | ESCORT: in escort_scripts.json | ESCORT (ESC2) |
| `go_arathi_cannon_fire` | 113529 | Arathi cannon: use returns true, nothing | FALSE POSITIVE: nothing to port | FALSE POSITIVE |
| `go_sapphiron_birth` | 181356 | Sapphiron's bones: used by a player - he is born (TYPE_SAPPHIRON SPECIAL) | PORTED 2027-01-01 (r5): using the bones starts the 22 s birth and the bones go; the proximity start stays as a fallback (the pack template is a trap, a use cursor on device is unproven) | PORTED |
| `go_table_theka` | 142715 | Zul'Farrak table: quest 2936 credit, gossip text 1653 | FALSE POSITIVE: HOOK in escort_scripts.json (go / quest 2936) | FALSE POSITIVE |
| `npc_corrupted_whelp` | 14022, 14023, 14024, 14025 | BWL Corrupted Whelps (14022-25): plain melee, no AI beyond ScriptedAI | FALSE POSITIVE: nothing to port (melee only; the database's spells apply) | FALSE POSITIVE |
| `npc_plucky_johnson` | 6626 | Plucky Johnson: chicken form, the phrase quest 1950 | FALSE POSITIVE: HOOK in escort_scripts.json (gossip, quest 1950) | FALSE POSITIVE |
| `spell_anchor` | 16137 | Gothik's anchor triggers: the three anchor spells hop trigger to trigger and spawn the spectral trainee / death knight / rider on a random skull | FALSE POSITIVE: Gothik is hand-ported (offline_naxx.cpp) and spawns the spectral waves directly | FALSE POSITIVE |
| `go_av_beacon` | 178545, 178547, 178549, 178605, 178724, 178725 ... | Alterac Valley | ACCEPTED: battleground | ACCEPTED |
| `go_av_landmine` | 179324, 179325 | Alterac Valley | ACCEPTED: battleground | ACCEPTED |
| `go_bells` | 175885, 176573 | Hourly bells (Hourly Bells event): plays the city bell sound, n rings by the hour | ACCEPTED: holiday-like event, sound only | ACCEPTED |
| `go_cheer_speaker` | 180749 | Fireworks show cheers | ACCEPTED: sound only (PARITY_GAPS holidays row) | ACCEPTED |
| `go_darkmoon_faire_music` | 180335 | Darkmoon music | ACCEPTED: sound only | ACCEPTED |
| `go_elemental_invasion_rift_air` | 179667 | Elemental Invasion rift (world event) | ACCEPTED: world event not run offline | ACCEPTED |
| `go_elemental_invasion_rift_earth` | 179664 | Elemental Invasion rift | ACCEPTED: world event | ACCEPTED |
| `go_elemental_invasion_rift_fire` | 179666 | Elemental Invasion rift | ACCEPTED: world event | ACCEPTED |
| `go_elemental_invasion_rift_water` | 179665 | Elemental Invasion rift | ACCEPTED: world event | ACCEPTED |
| `go_firework_rocket` | 180851, 180854, 180855, 180856, 180857, 180858 ... | Firework rocket | ACCEPTED: holiday visual | ACCEPTED |
| `go_lunar_festival_firecracker` | 180763, 180764, 180870, 180871, 180872, 180873 | Lunar firecracker | ACCEPTED: holiday visual (PARITY_GAPS holidays row) | ACCEPTED |
| `go_silithyste` | 181597 | Silithyst mound: gives the Silithyst aura (29519) and removes the mound | ACCEPTED: part of the Silithus outdoor PvP (multiplayer only) | ACCEPTED |
| `npc_aqwar_ch_attack` | 15878 | Cenarion Hold Qiraji attack waves of the AQ war effort | ACCEPTED: realm-wide war-effort event (multiplayer only), see item 6 in PARITY_REMAINING | ACCEPTED |
| `npc_av_trigger_for_quest` | 14026, 14027, 14028, 14029, 14030, 14031 | Alterac Valley | ACCEPTED: battleground | ACCEPTED |
| `npc_AV_troops_chief` | 13446, 13449 | Alterac Valley troop chiefs | ACCEPTED: battleground | ACCEPTED |
| `npc_cannonball_runner` | 11199 | Darkmoon cannonball runner (cannon pet): fires 24832 at random targets | ACCEPTED: Darkmoon Faire pet | ACCEPTED |
| `npc_etendard` | 14465, 14466, 14751, 14752 | Battleground banner | ACCEPTED: battleground | ACCEPTED |
| `npc_ironforge_infantry` | 15861 | War effort infantry: plain AI | ACCEPTED: war-effort event | ACCEPTED |
| `npc_kwee_peddlefeet` | 16075 | Kwee Q. Peddlefeet: Love is in the Air popularity contest, /kiss smitten | ACCEPTED: multiplayer vote (PARITY_GAPS holidays row) | ACCEPTED |
| `npc_orgrimmar_infantry` | 15853 | war effort infantry | ACCEPTED: war-effort event | ACCEPTED |
| `npc_orgrimmar_rifleman` | 15855 | war effort rifleman | ACCEPTED: war-effort event | ACCEPTED |
| `npc_pallid_horror` | 16382, 16394 | Scourge Invasion Pallid Horror | ACCEPTED: Scourge Invasion event (holiday-like, multiplayer pacing) | ACCEPTED |
| `npc_priestess` | 15634 | war effort priestess | ACCEPTED: war-effort event | ACCEPTED |
| `npc_ram_wolf_master` | 13616, 13617 | Alterac Valley | ACCEPTED: battleground | ACCEPTED |
| `npc_res_fixes` | 13856, 13857 | Resurrection Fixer (GM tool): clears sickness, repairs | ACCEPTED: GM utility | ACCEPTED |
| `npc_resonating_Crystal` | 15769 | Resonating Crystal (war effort): Whisperings of C'Thun when more than one player is near | ACCEPTED: war-effort event | ACCEPTED |
| `npc_riggle_bassbait` | 15077 | Riggle Bassbait: Stranglethorn Fishing Extravaganza announcements | ACCEPTED: holiday tournament (PARITY_GAPS holidays row) | ACCEPTED |
| `npc_spirit_guide` | 13116, 13117 | Battleground spirit guide | ACCEPTED: battleground | ACCEPTED |
| `npc_steam_tonk` | 15328 | Darkmoon Steam Tonk: dies when not possessed | ACCEPTED: Darkmoon Faire | ACCEPTED |
| `npc_tonk_mine` | 15368 | Darkmoon Tonk mine: armed after 3 s, blows up on a tonk | ACCEPTED: Darkmoon Faire | ACCEPTED |
| `npc_worldboss_a_av` | 13419 | Alterac Valley world boss (Ivus) | ACCEPTED: battleground | ACCEPTED |
| `npc_worldboss_h_av` | 13256 | Alterac Valley world boss (Lokholar) | ACCEPTED: battleground | ACCEPTED |
| `scourge_invasion_cultist_engineer` | 16230 | Scourge Invasion | ACCEPTED: Scourge Invasion event | ACCEPTED |
| `scourge_invasion_go_circle` | 181136 | Scourge Invasion | Scourge Invasion stage 1 (offline_scourge.cpp) | DONE |
| `scourge_invasion_go_necropolis` | 181154, 181215, 181223, 181373, 181374 | Scourge Invasion | Scourge Invasion stage 1 (offline_scourge.cpp) | DONE |
| `scourge_invasion_minion_spawner` | 16306, 16336, 16338 | Scourge Invasion | Scourge Invasion stage 1 (offline_scourge.cpp) | DONE |
| `scourge_invasion_mouth` | 16995 | Scourge Invasion | Scourge Invasion stage 1 (offline_scourge.cpp) | DONE |
| `scourge_invasion_necropolis` | 16401 | Scourge Invasion | Scourge Invasion stage 1 (offline_scourge.cpp) | DONE |
| `scourge_invasion_necropolis_health` | 16421 | Scourge Invasion | Scourge Invasion stage 1 (offline_scourge.cpp) | DONE |
| `scourge_invasion_necropolis_relay` | 16386 | Scourge Invasion | Scourge Invasion stage 1 (offline_scourge.cpp) | DONE |
