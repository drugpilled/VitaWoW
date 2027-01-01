# Parity: what is left (verified against main, 2026-12-30)

This is the single list of every known remaining difference between the offline world and vMaNGOS 1.12. It was
rebuilt from the code, the shipped pack and the tests of main at `68592a5`, not copied from older notes. The long
per-row detail stays in docs/PARITY_GAPS.md (rows) and docs/PARITY_AUDIT.md (system audit); where those two disagree
with this file, this file is newer.

Owner's rule (2026-12-17): the only acceptable gaps are holiday events, multiplayer-only features and custom in-house
features. Everything else on this page is work, except what the owner has explicitly **skipped** (section 2).

## The list: behaviour that differs from vMaNGOS

Only things a player or the world would see behave differently. Nothing here is a test, an audit-coverage note, a device check,
or about companions (companions are in-house and not a parity target). Accepted (battlegrounds, AQ war-effort quests,
holidays, in-house features, converter-data rows) and skipped by the owner (pathfinding, zone sky models) are not on it.

1. ~~Shakes O'Breen escort~~ DONE 2026-12-31 (net/offline/offline_escorts.cpp, tests ONLY_ESCORTS): yell on accept, three waves 20 s apart (raiders + sorceress, raiders, raiders + sorceress), naga yell and say before wave 3, naga despawn after 60 s, no XP or loot, quest done when wave 3 is dead; he does not walk; leaving fails it.
2. ~~Captured Arko'narin escort~~ DONE 2026-12-31 (net/offline/offline_escorts.cpp, tests ONLY_ESCORTS): cage opens on accept, chest at point 38, change into Arko'narin at 40, three legionnaires at 41, Spirit of Trey at 105 (Arko attacks it), Mortal Strike and Cleave, aggro lines. Not ported: vMaNGOS's own UpdateEscortAI quirk; cage/chest reset DONE 2027-01-01 (parity/r12-escorts, test ONLY_ESCORTS): both are goobers with a 10 s auto-close in the pack, and the script now uses them (`scriptUseObject`, upstream's `pCage->Use` / `pChest->Use`) so they shut on their own GO timer instead of when the escort ends.
3. ~~Cork Gizelton escort~~ DONE 2026-12-31 (net/offline/offline_escorts.cpp, tests ONLY_ESCORTS): the whole caravan loop (kodos, Rigger, camp with vendors, announcements, 6 ambushes, completion swap, despawn at the end; quests 5821 and 5943, which is now in the pack with Rigger 11626 and the Kolkar). The top route's Kolkar Ambusher / Waylayer now have their EventAI (DONE 2027-01-01, tools/offline_data/add_creature_ai.py: Battle Stance on spawn, Heroic Strike, the Waylayer flees at 15 %); the caravan only runs while the world holds it.
4. ~~Plains Vision escort~~ DONE 2026-12-31 (net/offline/offline_escorts.cpp, tests ONLY_ESCORTS): Inducing Vision (4981) summons it, it walks its 19-point path alone and vanishes at the end.
5. ScriptNames with no reference in the engine: triaged in `docs/PARITY_SCRIPTS_TRIAGE.md` (131 scripts: 69 real gaps, 62 not gaps).
   DONE: the four world dragons Ysondre, Lethon, Emeriss, Taerar with their Shades of Taerar, druid spirits, spirit shades,
   dream fogs and Putrid Mushroom (`offline_dragons.cpp`, `ONLY_DRAGONS`). Event 66 DONE 2027-01-01 (parity/r10-leftovers,
   `ONLY_DRAGONS`): the saved permutation (variables 30004-30007) decides which dragon stands at each spawn, applied at
   spawn and respawn; once all four are dead the event stops after its 20 checks, rolls a fresh permutation and a 4-7 day
   absence (30002), and the spawns stay empty until then. Adaptations: one check a minute here (upstream's cadence is the
   game-event scheduler's), so the 20 checks are a 20-minute loot window; a partial kill is session state only, so logging
   out with some dragons alive brings the dead ones back. Host tests only; nothing has run on a Vita. DONE 2027-01-01 (parity/r2-ghosts; `offline_ek_dungeons3.cpp`, `ONLY_EKDUNGEONS`): the Scholomance and
   Stratholme small scripts - Unstable Corpse (Dark Plague, Explosion), Reanimated Corpse (feigns death at a lethal blow, Full Heal after
   10 s, once), Spectral Projection (Projection Leech), Vectus's students (the room, Marduk and Vectus turn hostile; a transformed
   student's last death breaks the group), Ghost Hunting (Restless Soul, Freed Soul, Spectral / Ghostly Citizen with Haunting Phantoms
   and emote replies), the plagued Supply Crates and the player's Scarlet cannon. DONE 2027-01-01 (parity/r3-rest): the Vectus gambit (boss_vectus: Dawn's Gambit trap 177304 found within 100 yd, deleted 2 s later, 12 s after
   that Marduk and every student within 100 yd turn hostile, the students cast 18115 on themselves and leave their group, Vectus yells 6883;
   `ONLY_EKDUNGEONS`). The 48949 student's despawn-and-respawn on the transform is DONE 2027-01-01 (parity/r9-leftovers:
   SpellHit despawns and respawns that one spawn fresh at its place, transform re-added, hostile faction kept; `ONLY_EKDUNGEONS`).
   Not ported: the crates have no
   spawn in the dump, so no player meets one. The citizens' faction (7) is neutral to the party in the engine, so a citizen only
   fights when a test makes it hostile.
   DONE 2027-01-01 (r2, branch parity/r2-naxx, tests ONLY_NAXX and ONLY_AQ): `mob_diseased_maggot` /
   `mob_rotting_maggot` (1.5 yd aggro, no call for help, Retching Plague, evade 40 yd from the pull), `mob_shadow_fissure` (Void Blast),
   `spirit_of_naxxramas_ai` (Shadow Bolt Volley from the spell list, Portal of Shadows), `naxxramas_plague_slime_ai` (colours, scale 2,
   call for help), `dark_touched_warriorAI` (runs to the Skeletal Steed at 50 %), `go_anub_door` (greeting, one use), `mob_craftsman_omarion`
   (Argent Dawn craft tree and Handbook), `mob_qiraji_mindslayer` (spell list and Mana Burn on death); extractor key bug fixed
   (`add_boss_script_casts.py` patches the pack). The slimes' UpdateEntry, Omarion's hello laugh and the spirit's
   summoner visual 28383 are DONE 2027-01-01 (r5, below); the extractor's other re-keyed scripts: DONE 2027-01-01 (parity/r3-rest): `add_boss_script_casts.py` now gives the timed casts of the nine
   re-keyed scripts (npc_watchman_doomgrip, npc_death_talon, npc_solenor, npc_simone_seductress, npc_twilight_corrupter; boss_arlokk and
   npc_reste_mana are fully the engine's port, ward_zumrah is a totem, npc_pallid_horror has no creature in the pack) to the shipped pack,
   with `tools/offline_data/test_add_boss_script_casts.py`; their aggro / death lines (EventAI texts) still arrive only with a full rebuild.
   DONE 2027-01-01 (mobs worker; `offline_mobs*.cpp`, test ONLY_MOBS, pack patch `tools/offline_data/add_mobs_data.py`): beached sea creatures' items,
   Panther Cage, Screecher Spirit, Henze / Narm Faulk, Yenniku, Hillsbrad Dusty Rug, Felwood corrupted plants, Threshwackonator, King of the
   Foulweed (mound + Enraged Foulweald + Murgut), Shahram, EPL caravan (mule / Didier) and Mark of Detonation, Sandworm Base, seals,
   containment coffer, Deadmines lever, Transpolyporters, Totem of Glebe, target dummies, land mine, bomb dispenser, battle chicken, emerald
   whelp, Jubjub, Pat's Hellfire guy. The escorts' leftovers DONE 2027-01-01 (parity/r12-escorts; see section 3 item 5 and item 2 above). Rug keg "respawn" and the Foulweald banner-destroy spell chain are approximations; nothing has run on a Vita.
   DONE 2027-01-01 (Silithus worker; offline_mobs_silithus.cpp, test ONLY_MOBS, pack patch add_mobs_data.py + add_script_texts.py):
   Geologist Larksbane (15183: "The Calling" turned in, three Glyphed Crystal Prisms, his 26 timed lines with Baristolth's answer, flags
   back) and Krug Skullsplit's Field Duty Papers event (15612: gossip starts it, nine lines, Merok and Shai step to their posts, the
   Hunter-Killer 15620 walks its 16 points and attacks Krug with Thunderclap / Charge / Cleave / Fear, Shai's Flash Heal, its death
   completes the event, 30 min reset, Hunter-Killer gone or Krug dead resets). Krug's two gossip pages ("Continue." then "Very
   well, let's go!", only the second starts the event; a fresh talk starts on the first page) are DONE 2027-01-01
   (parity/r9-leftovers, test ONLY_MOBS). NOT exact: the Hunter-Killer waits for arrival at each point instead of upstream's distance timer; Merok has no
   script upstream either (commented out); the prisms' Use does nothing (no spell); Krug's script_texts ride in the pack as broadcast
   texts 1780131-1780139. Nothing has run on a Vita.
   DONE 2026-12-31 (r2 world scripts; `offline_world_scripts.cpp`, tests ONLY_MOBS, pack spells 17743/24178 + texts
   5774/9502): Lazy Peons (sleep aura, Awaken Peon credit for 5441, walk to the lumber pile, work 2 min, back to
   sleep), Mushgog (Spore Cloud / Roots / Thorn Volley timers, Invocation pull, Enrage, Griniblix's yell, 1-in-6 Black
   Lotus) and the Jinxed Hoodoo Pile (Will of Hakkar on a player within 5 yd, zone combat, dies when the charm ends;
   the earlier refusal root-caused: `canAttack` checked the attacker's own not-selectable/immune flags as well as the
   target's, so the pile could not cast on anyone - a script's cast now checks only the target's targetability
   (`canCastOn`, as upstream), while `canAttack` stays symmetric so a scripted out-of-reach boss's generic AI
   stays quiet, and
   24178 was also missing from the pack; the dump has no spawn of 15047, so it is tested by summoning it). Not
   modelled: a mind-controlled player
   keeps their own hands (a charmed companion turns, as with the other boss mind controls).
   DONE 2027-01-01 (round 3, `offline_mobs_wild.cpp`, test ONLY_MOBS, pack patch `tools/offline_data/add_wild_data.py`): Mistress Nagmara
   (the Potion of Love gossip once quest 4201 is done, or the hand-in itself; she goes to Rocknot, says her lines, gives him the potion, they
   walk to the stair (his points 0 and 9-33, the bar door opens at 16) and kiss for ever) and the Mission: Possible mobs (7288, 7307, 7308,
   7310).
   The event state in the instance save is DONE 2027-01-01 (branch parity/r11-leftovers, test ONLY_MOBS): TYPE_NAGMARA (32)
   goes SPECIAL at the potion, IN_PROGRESS as Rocknot starts, DONE under the stair, and rides the bound instance's save
   (instData_); a restored DONE re-opens the bar door (the lovers stand at their spawns with their flags again and the
   event can re-run, as upstream after a restart), a loaded IN_PROGRESS resets to NOT_STARTED and a loaded SPECIAL starts
   the walk, as instance_blackrock_depths Load / npc_rocknot UpdateEscortAI leave them. Nothing has run on a Vita.
   Maws (15571, mob_maws) DONE 2027-01-01 (parity/r11-leftovers, test ONLY_MOBS): only the extracted spell list ran him
   before (Frenzy 25 s and Dark Water 15 s from the pull at any health, no Rampage, no patrol); now the script is hand-run -
   the ronde patrol points 1-14 round the Swirling Maelstrom (faction to monster 14 at point 14, back to point 1; walk
   pace while monster, as SetWalk), Rampage at his victim first in urand(20, 120) s then re-rolled the same, Frenzy 25 s,
   under 20 % phase two (Rampage 12 s, Frenzy 15 s, timers clamped, Dark Water 15 s only then), 30 s without taking damage
   (or no victim) resets him - auras and threat gone, patrol resumed from the last point - and his death sends the world
   broadcast 11160. Not done: deleting the Bay of Storms object (180670, now in the pack) on his death / removal, and
   DamageTaken is seen as a health drop between ticks, so a charge's own damage also refreshes the 30 s here.
   DONE 2027-01-01 (parity/r10-leftovers, `offline_mobs_wild.cpp`, test ONLY_MOBS, pack texts via `add_wild_data.py`):
   Rocknot's quest-4295 barrel walk (three hand-ins: cheer, cheer, then points 0-8 with his empty-barrel lines, Drunken
   Rage at the keg, the keg breaking, the bar door to its alternative state, the trap, patrons near the barrel complaining,
   TYPE_ROCKNOT done), mob_phalanx (Activate once: yell, faction 14, walk to his post; Thunderclap / Fireball Volley under
   51 % / Mighty Blow timers) and Plugger's death in full (TYPE_PLUGGER in progress, patrons Dark Iron and standing,
   Rocknot's despawn line unless he wears the kissing aura, Nagmara's vanish, Phalanx called and the patrol - a Fireguard
   Destroyer and two Anvilrage Officers through the bar door with their two yells, TYPE_PATROL done). The ale count and
   Phalanx's once-only activation are session state, as upstream's are instance-session state; the encounter types ride in
   the instance data. Host tests only; nothing has run on a Vita.
   DONE 2027-01-01 (parity/r10-leftovers, `offline_mobs_misc.cpp`, test ONLY_MOBS): `go_bay_of_storms`. The triage note
   was wrong about a summon spell: event script 9542 (Place Arcanite Buoy) was already in the pack and summons object
   180670 with command 76, which the engine already implements - only the object template was missing (the exporter never
   collected DB-script summon-object entries; 180670 now rides in MOBS_OBJECTS and in the shipped pack). The storm cycles
   custom animations 0, 1, 2 (first after 1 s, then every 3-8 s), and the client now stores the custom animation id and
   plays the model's matching sequence when the converted blob carries it. NOT proven: whether converted model blobs
   retain the AnimateCustom sequences (the converter keep-list is AnimationData-based), so the storm may still stand
   still on device until that is checked with real client data; fixing it if absent would be converter work and a
   reconvert, so it is not silently bundled here. Host tests only; nothing has run on a Vita.
   DONE (r2 minor gaps; `offline_mobs_misc.cpp`, test ONLY_MOBS, no pack change - templates, spawns and spell 22247 were
   already in the pack): `go_suppression` (Blackwing Lair's devices vent 22247 every 5 s; use disables one for 30-120 s,
   and for the instance's lifetime once Broodlord Lashlayer is dead - TYPE_LASHLAYER is now set DONE on his death),
   `go_herod_lever` (toggles Herod's door 101854, which also still opens at his death) and `mob_annora` (invisible and
   immune until the 7078 scorpions within 30 yd are dead, then walks out; her immune flags stay, as upstream never
   clears them). The Suppression Aura's stealth exclusion (`spell_bwl_suppression_aura`) DONE 2027-01-01
   (branch parity/r8-leftovers, test ONLY_MOBS): 22247's OnCheckTarget excludes a unit with a MOD_STEALTH aura,
   so a vent never lands on a stealthed player and one already up is not refreshed once they stealth.
   DONE 2027-01-01 (r5, branch parity/r5-scripts, test ONLY_NAXX, pack spell 29153 + coloured-slime factions via tools/offline_data/add_naxx_trash.py): the
   Naxxramas trash the triage scan had missed because their names sat in instance_naxxramas.cpp -
   `naxxramas_gargoyle_ai` (16168 Stoneskin / 16446 Plagued: an idle 16168 stands in stoneform 29153, not
   selectable, stealth detection up, wakes for a player within 17 yd in sight who is not feigning or
   unattackable; Acid Volley 29325 first in 2.8-6.5 s then every 8 s, db guid 88095 exempt; Stoneskin 28995
   under 30 % with the strange-noise line 10755; it evades if it leaves the plague wing) with
   `spell_gargoyle_stoneform`, and `toxic_tunnel_ai` (16400: never attacks, poison aura 28370 kept up every
   5 s, evades 5 s after entering combat); plus the r2 leftovers - the plague slimes' UpdateEntry (the named
   slime's faction / damage / swing, health percent kept), Omarion's laugh on hello, the Spirit's 28383
   summoner visual (visual only, no second portal), and `go_sapphiron_birth` (using the bones 181356 starts
   the 22 s birth and the bones go; the proximity start stays as a fallback because the pack template is a
   trap, so a use cursor on device is unproven). The triage table's five GAP rows were the escorts of items
   1-4, already done; they now read PORTED. The 48949 student and Krug's gossip pages closed 2027-01-01
   (parity/r9-leftovers); dragons' event 66 rotation, Rocknot's barrel walk and `go_bay_of_storms` closed
   2027-01-01 (parity/r10-leftovers). STILL OPEN in item 5: Maws' AI, and whether converted blobs retain the
   Bay of Storms custom-animation sequences.
   Nothing has run on a Vita.
6. ~~AQ gate event~~ DONE 2026-12-31: "A Pawn on the Eternal Board" (8519) plays the whole Anachronos scene (the dragons fly, Merithra's
   Wake lies on the conquerors) and the Scarab Gong (8743) announces the champion and opens the gate for good (offline_kalimdor.cpp,
   tests ONLY_AQGATE, pack patch tools/offline_data/add_aq_gate.py; scripted movement can now climb to a height: Brain::scriptZ).
   "Scouring the Desert" (9422) is Silithus's outdoor PvP (OutdoorPvPSI: Silithyst; the extractor's turn-in creature 18199 is made
   by that code and has no spawn in the dump): multiplayer-only, accepted. The war-effort game events the gong starts are the
   realm-wide event (zone -365): multiplayer-only, accepted.
   C'Thun's whispers (UpdateCThunWhisper) DONE 2026-12-31, in-house change by Ace's order: the eight lines are script texts, not
   broadcast texts, so they live in the engine (kCthunWhispers); offline only the player hears at most three, the first 90 s in,
   then 30-60 s apart, none once in C'Thun's chamber or after the pull / his death; shown as purple text in a slimy font (Nosifer,
   tools/gen_whisper_font.py) in the middle of the screen, not in the chat. Test: ONLY_DUNGEONS.
7. "Call of Water" (2986) DONE 2026-12-31: it was not in the pack at all - vMaNGOS has no ender relation for it, so the
   exporter dropped it. It is Narm Skychaser's breadcrumb to Islen Waterseer's 1530, and its siblings 1528 / 1529 / 2985
   all end at Islen; the exporter now supplies that ender (and the giver, for older dumps) and the pack carries the quest
   (tools/offline_data/add_call_of_water.py). Test: ONLY_GAPS.
8. Scourge Invasion at level 60 (owner's decision), the six low-level quests (9260-9265) cut: stage 1 built 2027-01-01
   (branch parity/r15-scourge, test ONLY_SCOURGE; detail and what remains in section 3, item 10), stage 2 (Cultist
   Engineers and the Shadow of Doom ritual) built 2027-01-01 (branch parity/r18-scourge2), stage 3 (city attacks)
   and stage 4 (Argent Dawn emissaries and champions) built 2027-01-01 (branches parity/r19-scourge3,
   parity/r20-scourge4).
9. Instances persist across logout and restart: DONE 2026-12-31 (save 48, per character: SavedInstance, vMaNGOS `instance`
   + creature_respawn rows). Kept: the script's data values (instData_), boss / event flags (instanceDone_), doors and objects
   left in a state, dead creatures' respawn times; also while logged out inside the dungeon. Reset rule: wall clock (offline
   time counts, as the vMaNGOS server clock does). A dungeon's save lasts 30 min after it was left or logged out of (the engine's
   existing live rule, kept; vMaNGOS' is creation + 2 h, extended by loot kills); a raid's data and bosses last to its reset day,
   its trash and doors only to the 30 min soft time. NOT kept: a fight in progress (inst_), 64-bit guids (instData64_),
   the 5-instances-an-hour history, summoned creatures; a character logged out in a dungeon whose save expired stays at its
   saved spot in a fresh instance (vMaNGOS puts it at the entrance). Test: ONLY_GAPS.
10. Transports: multi-level deck collision, tram and ship walls. DONE 2027-01-01 (data revision 31, a small reconvert,
    approved by the owner): until now a transport model carried only ONE flat rectangle (the "deck" of transports.txt): no lower
    hold, no cabin roof, no rail, no cabin or car wall, and the offline servers' riders walked through all of it. The
    converter now writes each transport model's own collision mesh (the M2 collision: GameObjectDisplayInfo models matching
    the transport filter - ships, elevators, the Deeprun Tram car; ZEPPELINS ARE EXCLUDED: they already work and are left exactly as they were, owner decision 2027-01-01) as an OWMO entry with no parts under the
    display's id; the client already placed OWMO collision at an object's pose every frame (floors, walls, ceilings, the
    object's own floor boards the walker), so decks at every level and the walls now hold a rider in the moving frame.
    A collision mesh of 12 triangles or fewer (a bare box) is not used (it would wall the ship in or put the floor on its
    roof) and a tram whose deck was corrected to the visible floor keeps that floor and takes only the mesh's walls; the
    deck rectangle stays as the fallback. Delivered as the update overlay commonu-transports.w3dp (revision 30 -> 31,
    `update-transports-r31-vita.cmd`, tools/update-transports.sh, w3dconv --update-transports). Tests: the synthetic ship
    (decks at three levels, rail, cabin walls) through the converter and the streamer at two poses
    (game/tests/run_transport_coll.sh), the overlay contract (update_overlay_test), TRAM, TRAVEL. NOT verified: real
    Blizzard ship / tram collision meshes (no game data here: whether a real mesh is a box, is open at a gangplank, or
    exceeds the 531 yd / 200000 triangle limits is decided by the converter log lines "transport collision display ..."
    on a real conversion), and nothing has run on a Vita. Not done: creatures walking aboard on the offline server are not
    checked against the model's collision (server side; not looked at here). Earlier, DONE 2026-12-31: falling on / off a moving deck (UpdateFallInformationIfNeed: a change of
    transport restarts the fall at that packet's height, HandleFall's on-transport and start-height checks) and the ship
    position taken from the ship's pose + deck offset on every movement packet (HandleMoverRelocation).
11. Breath threshold: DONE 2027-01-01 (branch parity/r4-breath): no longer a fixed 2.0 yd - the surface must be
    past the liquid gate (LIQUID_MAP_UNDER_WATER, about 2.11 yd over the feet) and above the model's collision
    height (Unit::GetCollisionHeight from CreatureModelData, per race / form / transform, pack COLH section).
    Handler order DONE 2027-01-01 (branch parity/r8-leftovers, test ONLY_AUDIT T3): the breath multiplier is
    stored and set by HandleWaterBreathing / HandleModWaterBreathing in order, so gaining (or losing) a
    MOD_WATER_BREATHING aura while Water Breathing is up restarts the bar at the MOD interval, and an interval
    change mid-drain keeps upstream's elapsed time (MirrorTimer::SetDuration), for the player and companions.
    Login order DONE 2027-01-01 (branch parity/r11-leftovers, test ONLY_AUDIT T3): restoreAuras replays the breath
    handlers in stored order, effect by effect, as Player::_LoadAuras / LoadAura do, so the last breath aura stored
    decides the multiplier - a MOD aura stored after Water Breathing leaves the bar running at the MOD interval. (Naxxramas slime damage is done: spell 28801 is in the pack and standing in
    the slime applies it, removed on leaving.)
12. Objects: (chair sit action DONE 2026-12-31: using a chair or bench seats you at its nearest slot, sitting low / medium / high by
    the chair's height, and moving stands you up; GameObject::Use CHAIR, MAX_SITCHAIRUSE_DISTANCE 3 yd. Used-object state across
    logout is done: respawn timers and pool draws of open-world objects persist, save 47; instances reset, as upstream. Not saved,
    as upstream does not: a half-mined vein, an opened chest's loot, door states.)
13. Gossip: (NPCs pause while you talk: DONE 2026-12-31, Creature::PauseOutOfCombatMovement,
    180 s from the last hello / quest hello / list inventory / gossip select, random and waypoint movement only, not in combat, not
    for creatures flagged NO_MOVEMENT_PAUSE; escorting NPCs are not paused (engine escorts are not generators). The battlemaster
    hello is not ported - no battlegrounds offline. Object gossip options and map POIs: DONE 2026-12-31. Gossip menus of questgiver
    (data3) and goober (data19) objects, plain gossip options only, as PrepareGossipMenu(GameObject); a menu with quests shows its
    quests, not its options, here. SMSG_GOSSIP_POI is sent from the options' action_poi_id (GPOI section, 250 points); the client
    announces the place's name and keeps the spot, but the world map has no pin layer, so no marker is drawn. Pack:
    tools/offline_data/add_gossip_pois.py.)
14. Pets: charmed creatures and pet AI - largely DONE 2027-01-01 (branch parity/r4-charmed, test ONLY_R4CHARMED;
    compared line by line against PetAI.cpp, HandleModCharm, HandlePetCommand/PetHandler): returning under a
    Follow order (fresh charm included) picks no fight until it arrives; defensive picks in SelectNextTarget's
    order (own attackers, holder's victim once in the fight, holder's attackers) and never a breakable-CC target;
    stay fights only what it can reach and does not chase unless commanded; feared/confused/stunned held
    creatures do not fight or follow through it; a cast is finished standing still; autocast follows the pet
    classification and ally set; charm end clears every attacker's threat (not only the current swinger's),
    interrupts its cast, and dismiss/abandon uncharms; attack/stay/follow orders keep HandlePetCommand's
    semantics (shared with real pets, which gain the same stay/returning rules). Eyes of the Beast control
    depth DONE 2027-01-01 (branch parity/r7-eyes-of-the-beast, test ONLY_R7EOTB; spell 1002 compared against
    HandleModPossessPet/ModPossessPet, PetAI::UpdateAI's possessed part, Spell::CheckCast's MOD_POSSESS_PET
    case and HandlePetCommand): the possess aura sits on the pet, and the far-despawn exemption and PetAI
    suppression now read it there (they read the owner, so neither ever fired on a real cast; the old test
    faked the aura on the owner); no pet is SPELL_FAILED_NO_PET instead of a channel at nothing, and not
    while charmed / holding another creature / the pet held by another; possession sets UNIT_FLAG_POSSESSED,
    stops the pet and clears its return movement (command state and stay spot stand), its victim stands and
    is still melee-swung in reach, with no autocast, taunt switch, return movement or target of its own;
    a Follow order while possessed changes only the command state; cancelling the buff or the channel, or
    the channel ending early under damage pushback, ends possession at once (the pet aura goes with the
    channel). Already matching: steering and camera (PLAYER_FARSIGHT + client control), 30 s channel with
    pushback on damage to the hunter, manual pet-bar spells and attack orders while possessed, far steering
    with no range break, release on aura end / pet or hunter death. Not modelled: the pet's walk/run state
    following the hunter's (ModPossessPet SetWalk - the client drives the steered unit at the character's
    speed either way here), and upstream's release-time grid-distance dismiss (HandleSetActiveMoverOpcode
    removes a pet left beyond grid activation; the 120 yd far-despawn takes it on the next tick instead).
    Leftovers closed 2027-01-01
    (branch parity/r6-pet-leftovers, test ONLY_R4CHARMED): pet stay picks only melee-reach targets
    (PetAI::CanAttack / SelectNextTarget, was 5 yd; a commanded attack still chases); charm/possess strips the
    dummy summon-possessed auras 126/6272/11403 on apply (HandleModCharm / ModPossess); positive autocast tries
    the enemy first (GetAttackerForHelper: the pet's victim or attacker, else the owner's) for a spell that can
    be aimed at any unit, so Devour Magic on autocast strips an enemy buff, and a dispel is only spent where
    there is something to dispel. Default autocast states per demon spell verified against Pet::AddSpell:
    upstream has no per-spell default table (ACT_DECIDE resolves disabled for every non-passive), so the manual
    list in petLearnSpells (damage/taunt/buff spells on; Sacrifice, Seduction, Suffering, Devour Magic, Spell
    Lock, Phase Shift, Paranoia, Soothing Kiss, Lesser Invisibility off) stays as the deliberate approximation
    PARITY_AUDIT P3 recorded, now pinned by test. DONE 2027-01-01 (parity/r9-leftovers, test ONLY_AUDIT
    r4charmed): charm end clears the PvP flag unless the creature is PvP-flagged by default
    (CREATURE_STATIC_FLAG_PVP_ENABLING, in the pack's static flags); a warlock's charmed demon gets a pet
    number and a name timestamp on the charm and loses the number when it ends, and a summoned demon's
    name timestamp is the summon time instead of a constant. The class byte upstream fixes up with the
    pet number has no field here (wild-creature create blocks carry no class byte).
    (Autocast and react persist across dismiss and relog, save 46, current and stabled pets; Ritual of Doom /
    Infernal break-free timers are not a gap - see section 3 item 18.)
15. Known encounter differences: ~~Valthalak, Kurinnaxx's Sand Trap object, Ayamiss's air phase and larva path, Arlokk details~~
    DONE 2026-12-31 (compared line by line against boss_arlokk / boss_hakkar / boss_jindo / boss_kurinnaxx / boss_ayamiss):
    Valthalak was already closed (PARITY_GAPS: the Brazier of Invocation summons him, test "Valthalak"); Kurinnaxx's Sand
    Trap (GO 180647 is in the pack) arms 4-5 s after it is put down (startDelay 4 on whole seconds), is deleted at 5 s,
    fires on a player within 15 yd (+ bounding radius, 3D; was 3 yd at 0.5 s) and casts 25656 as an area at the trap's own
    place; Ayamiss rises 20 yd and flies (scriptFly) five seconds into the fight and lands at 70 % (it was only out of
    reach; the climb is one jump, vMaNGOS moves 20 yd at her speed), her Paralyze picks a random threat-list member (was a
    raid pick) and the larva stands 2 s before it walks (the four-point path was already in); Arlokk keeps the panther's
    +35 % damage and 1.7 scale after turning back to the troll (boss_arlokk never restores them in UpdateAI), the prowlers
    drop their victim's threat every 2 s whether or not someone is marked and cast Sneak when they appear. Hakkar and
    Jin'do compared: timers, threat holds, totem / ward / shade rules and the banish interval (15-35 s) match.
    DONE 2027-01-01 (branch parity/r2-bossleft): Arlokk's SetInCombatWithZone on aggro and the prowlers' 15 s out-of-combat
    despawn (the clock holds while they fight); Jin'do's Banish is the real spell 24466 (TELEPORT_UNITS_FACE_CASTER to
    spell_target_position, effect 43 now handled; a companion is moved, the player goes through the normal teleport), its timer
    rearms only on a landed cast; Hakkar and Jin'do re-read line by line against boss_hakkar / boss_jindo: two differences
    fixed (Jin'do's Delusions rearm and record their target only when the cast lands), every other timer matches; one open
    doubt: the script casts Aspect of Arlokk on Hakkar himself (DoCastSpellIfCan(m_creature, ...)) although the spell targets an
    enemy and the engine refuses that self-cast, so it stays on his victim; Ayamiss's 20 yd climb is a timed move at her speed (the client gets a spline to the end
    height, not one jump). Shade of Jin'do DONE 2027-01-01 (branch parity/r8-leftovers, test ONLY_AUDIT):
    Shadow Shock is hand-run on mob_shade_of_jindo's timer (1 s from Reset, then 2 s rearmed on the attempt
    whether it lands or not, holding while it has no victim, at its own victim, hexed victim's threat wiped,
    invisible aura from Reset) instead of the extracted list's casting-delay gate and retries.
    Edge of Madness DONE as best-fit (remainders 57, completed r16 2027-01-01, branch parity/r16-madness, test ONLY_AUDIT
    rem57): vMaNGOS's SpawnRandomBoss is deactivated and its fragments contradict each other, so Gurubashi Mojo Madness at
    the Brazier of Madness summons one of Gri'lek / Hazza'rah / Renataki / Wushoolay at random, one per lockout, the mojo
    spent only when a boss comes and a wipe leaving him standing to re-pull. Renataki runs boss_renataki; the other three
    run their database EventAI / spell lists (Avatar + Stun, Ground Tremor, Roots; illusions, Chain Burn, Sleep, Earth
    Shock; Chain / Forked Lightning, Lightning Cloud) - remainders 57's hand copies of those casts on invented timers
    landed everything twice and are removed, leaving Gri'lek's Avatar fixate (root + threat wipe, once per Avatar),
    Hazza'rah's illusions despawning on reset as on death, and Renataki resetting instead of Ambushing after a wipe
    during his vanish.
16. ~~Creature swim, shoreline, slope and vertical-pursuit movement~~ DONE 2026-12-31 for inhabit types (slope not ported). The pack
    carries INHB (creature_template.inhabit_type, tools/offline_data/add_inhabit_types.py, also written by a full export;
    1806 creatures off the default 3; no reconvert), read into WorldData::inhabit, with Creature::CanWalk / CanSwim / CanFly
    (a pet always swims, never flies). Engine: (a) Unit::IsInAccessablePlaceFor - a ground-only (or flying) creature does not
    aggro a target in the water, a water-only one none on land (both aggro paths; a flyer has no 3 yd height limit);
    (b) a ground-only creature does not step into water deeper than 1.5 yd (GetMinSwimDepth) and a water-only one does not
    leave the water (moveToward; one already in the wrong place may step out), so a chase ends at the shoreline and the existing
    unreachable timer (3 s evade mode, 24 s EnterEvadeMode) takes over; (c) CanFly creatures spawn and respawn flying
    (SetFly(CanFly)), keep their spawn height, fly straight (no walking map), pursue the target's height in the chase and on
    the way home (melee reach is 3D for them), and a dead flyer falls to the ground (FallGround); (d) a water-only swimmer moves
    freely between the sea floor and its float line and pursues the target's depth. Cost: liquid + ground lookups only for
    creatures of a restricted inhabit type (ground-only ~2100 entries), cached per 0.4 yd; nothing for the default type.
    Not ported: the slope limit (MOVE_EXCLUDE_STEEP_SLOPES) and magma/slime avoidance - they need the navmesh (skipped);
    random flyer wander is the horizontal circle at the spawn height (no 3D random point); a flyer's spline flight packets
    are the existing scriptFly ones; summoned creatures do not take SetFly(CanFly). Test: ONLY_MOVEMENT.
17. ~~Positive and passive auras are still exempt from diminishing returns.~~ DONE 2026-12-31: verified against vMaNGOS - Spell::DoTarget assigns the group by mechanic alone (GetDiminishingReturnsGroup) with no IsPositiveSpell/IsPassiveSpell gate, so a cast positive aura counts (a costume's polymorph mechanic counts on the wearer; the friendly cast itself is still never shortened) and only the Unit::AddAura paths (passives, form/pet auras, area copies) carry no group. No passive spell in the pack has a diminishing group at all, and the 14 positive ones are costumes, Dropped Weapon, Stoned and War Stomp (whose stun is a triggered spell), so no player-visible duration changes. Test: remainders-17 block in ONLY_AUDIT.
18. ~~Spells missing from the pack behind features~~ DONE 2026-12-31: Gordok ogre-suit learn spells 22814 / 22816 and
    Skeram's auras 2313 / 26525 / 26526 are in the pack (tools/offline_data/add_spells.py). Skeram's turned companion
    now really gets its cast-speed / resistance / run-speed, healing-done and root / snare / stun immunity auras
    (they silently failed to cast before); Knot Thimblejack teaches the suit recipe through the learn spells.
    Tests: ONLY_AUDIT (remainders-20 Skeram block, remainders-52 Knot block).

Everything below is the supporting detail and the bookkeeping behind that list. Sections 1, 4 and 5 are notes, not gaps.

## How it was checked

- Built main with the host build (`g++ -std=c++20 -O1`, all of net/) and ran every host suite against `data/offline_ek.w3do`:
  GAPS, AUDIT, PARITY, AURAS, SCRIPTS, EKDUNGEONS, KDUNGEONS, ITEMS, AI, PETS, RAID, NAXX, AQ, BWL, TRAM, MAIL, DUR, PROF,
  HOLIDAYS. Not run: BANK and the sound / glue tests, the Vita build, and anything that needs the converter's texts files
  (the host pack has no spellidx / skills / locks / taxi data).
- Loaded the shipped pack with the engine's own loader and probed it (maps, quests, spells, creatures, objects, sections).
- Exported a fresh pack from the vMaNGOS dump (`/tmp` scratch, not committed) and diffed its quest exclusion report against
  the shipped pack.
- Scanned every `ScriptName` in the dump against the engine sources.
- Nothing was run on a Vita. Every "device check" below is still owed.

## 1. Test state of main (host)

| Suite | Result |
|---|---|
| AI, AQ, AURAS, BWL, DUR, EKDUNGEONS, HOLIDAYS, ITEMS, KDUNGEONS, MAIL, NAXX, PARITY, PETS, PROF, RAID, SCRIPTS, TRAM | No failing check. |
| GAPS | No failing check (fixed 2027-01-01, parity/r4-testfailures: a formation leader with no `creature_groups` row of its own was not recognised as leading, so leader-leaves and leader-death succession silently did nothing - engine fix; the Lightning Shield check fought a level ~11 creature at level 60, where its proc damage spell lands only at the 22 % spell-hit floor and its three charges usually all resist - test now fights it at its own level). |
| AUDIT | No failing check (fixed 2027-01-01, parity/r4-testfailures: the SIGSEGV after Ossirian was the test harness overflowing the default 8 MB main-thread stack at -O0/-O1, not an engine crash - the same binary passed with a larger stack; the host tests now run on a thread with a 256 MB stack, so the blocks after Ossirian run again). |

The two older flaky checks ("at 70 % she lands", "Polarity Shift") did not fail in this run.

## 2. Accepted and skipped (not work)

**Accepted by the owner's rule**

- Multiplayer only: meeting stones / LFG (script command 36), the auction economy with other players, duels and Mind Control
  against players, battlegrounds (30 Warsong, 489, 529 Arathi / Alterac: no maps, no quests: 66 Alterac, 8 Arathi and 3
  Warsong quest ids stay out), social-aggro realm config. The Alterac / Arathi / Warsong quests, the AQ war-effort
  contribution quests (zone -365: 8530, 8617, 8793, 8794, 8796, 8797) are realm-wide contribution events.
- Holiday events: the calendar, seasonal spawns and quests run offline from the console clock (GEVT, 23 events); what
  stays out is the holiday scripts not ported (city fireworks, Riggle Bassbait's fishing contest announcement, Kwee's vote,
  firecracker / cheer / music objects).
- In-house: companions, raid allies, export / import, old-save migrations, `Time.DayLength`, equip refusal texts, the talent
  reset prompt, the Vita aspect ratio.
- Converter data (not code): spellidx, skills, locks, taxi, transports, safelocs, talents come from the converter on the device.

**Skipped by the owner on 2026-12-18**

- Navigation meshes / pathfinding: chase, charge and blink path search, cliff-edge stops, NOPATH, fleeing along paths, the
  grid A* budget. Rows in PARITY_GAPS that name a navmesh (`chaseTo`, `findPath` / `timedFindPath`, charge / leap, the fear
  row) stay as they are and are not worked.
- Zone sky models (LightSkybox).

## 3. Open: gameplay logic

Each line says what is missing and where the detail lives.

**Escorts and world scripts (vMaNGOS ScriptDev C++ with no port)**

1. Shakes O'Breen, "Death From Below" (667): DONE 2026-12-31, see the list above.
2. Captured Arko'narin (5203), Cork (5821 / 5943) and Plains Vision: DONE 2026-12-31, see the list above.
5. The generic escort lacks the extractor hooks listed in the Q5 row of PARITY_AUDIT (pause / unpause, WaypointStart
   timers, conditional / random actions, summon count and duration, distance setters, instant-respawn / loop-path flags,
   gossip-start escorts, restart after logout, the escortee waiting for turn-in, CanAssistPlayers).
   DONE 2027-01-01 (parity/r12-escorts, test ONLY_ESCORTS) for the hooks the shipped pack can carry, named in the engine
   where ESC2 cannot: Keeper Remulos's `SetMaxPlayerDistance(0)` on quest 8736 (the range check is off), instant respawn
   for Therylune (945) and Daphne Stilwell (1651), Galen Goodward's cage opening/closing, immune-flag clearing/setting,
   faction 495 and attacked lines, and Wizzlecrank's WaypointStart lines and run (at the previous point's arrival, the
   closest the generic walk gets). Their lines (1032, 1033, 1628, 1629, 1856, 7124) are not in the shipped pack - wired
   in the engine and added to the exporter's ESCORT_PORT_TEXTS, so they speak from the next pack rebuild; until then
   those moments are silent. Still open: pause/unpause dialogues (Melizza's is hand-ported), conditional/random actions,
   summon count/duration/target, assist-distance and first-waypoint-delay setters beyond the defaults, loop-path,
   gossip-start escorts, restart after logout, the escortee waiting for turn-in, CanAssistPlayers - these need ESC2 to
   carry the hook (extractor + pack rebuild), so they are bundle work, not piecemeal. The extractor
   `tools/offline_data/extract_escorts.py` now also accepts `struct X : npc_escortAI` without `public` (DONE 2026-12-31); the
   scripts it newly finds (Dughal, both Windsors, Tobias, Stitches, Selkin, plus the four ported above) are in
   escort_scripts.json. Checked 2027-01-01 against vMaNGOS: none of the six is unported - Dughal, Marshal Windsor, Reginald Windsor
   and Tobias run as Jail Break! in offline_ek_dungeons4.cpp (cell doors, Windsor's stops, the three prisoner fights, Frenzy,
   the credit; a test now covers the start and the failure, ONLY_ESCORTS), Stitches and Selkin in offline_ek_quests.cpp
   (the whole walk, the watchmen, Aura of Rot). Not verified line by line: Reginald's facing / emote states (cosmetic).
6. Other ScriptNames with no reference in the engine (a static scan by entry id and name, so a hit does not prove a gap and a
   miss may be handled generically; each needs a one-line check): world bosses `boss_dragon_of_nightmare` (Ysondre,
   Lethon, Emeriss, Taerar and Shade of Taerar `npc_shade_of_taerar`, their corrupted whelps / dream fog / demented druids /
   spirit shades: 14887-14890, 14022-14025, 15224, 15260, 15261, 15302); Naxxramas trash (`mob_diseased_maggot`,
   `mob_rotting_maggot`, `npc_unstable_corpse`, `npc_reanimated_corpse`, `npc_scholomance_student`, `npc_pallid_horror`,
   `spirit_of_naxxramas_ai`, `spell_anchor`, `go_anub_door`, `go_sapphiron_birth`, `go_suppression`); Scholomance ghosts
   (`mob_restless_soul`, `mob_freed_soul`, `mobs_spectral_ghostly_citizen`, `npc_spectral_projection`); Silithus / AQ
   (`mob_qiraji_mindslayer`, `mob_HiveRegal_HunterKiller`, `npc_resonating_Crystal`, `go_silithyste`, `go_scarab_gong`,
   `npc_creeping_doom`, `npc_aqwar_ch_attack`); quest and town NPCs (`TotemGlebe`, `mob_annora`,
   `mob_yenniku`, `npc_Balinda`-class, `npc_cannonball_runner`, `npc_death_talon_Captain` / `Seether`, `npc_enraged_foulweald`,
   `npc_goblin_bomb_dispenser`, `npc_goblin_land_mine`, `npc_gnomish_battle_chicken`, `npc_henze_faulk`, `npc_narm_faulk`,
   `npc_mission_possible_but_not_probable`, `npc_oozeling_jubjub`, `npc_pats_hellfire_guy`,
   `npc_screecher_spirit`, `npc_shahram`, `npc_threshwackonator`, `npc_steam_tonk`, `npc_tonk_mine`, `npc_caravan_mule`,
   `npc_guard_didier`, `npc_emerald_dragon_whelp`, `mob_craftsman_omarion`, `dark_touched_warriorAI`); objects
   (`go_beached_quest`, `go_bells`, `go_containment_coffer`, `go_corrupted_plant`, `go_dusty_rug`, `go_forged_seal` /
   `go_unforged_seal`, `go_foulweald_totem_mound`, `go_helcular_s_grave`, `go_mark_of_detonation`, `go_panther_cage`,
   `go_putrid_shroom`, `go_sandworm_base`, `go_scarlet_cannon`, `go_arathi_cannon_fire`, `go_supply_crate`,
   `go_transpolyporter`, `go_door_lever_dm`, `go_herod_lever`, `go_bay_of_storms`, `go_elemental_invasion_rift_*`).
   Battleground and event scripts in the same scan are accepted (Alterac `npc_AV_*`, `npc_DrekThar` and friends,
   `npc_worldboss_*_av`, Lunar / Darkmoon / fireworks objects, `npc_riggle_bassbait`, the Scourge Invasion set
   `scourge_invasion_*`).

**Quests not in the pack** (the exporter's own exclusion report, checked against the dump; 301 quest ids are left out; 208 of
them are placeholders (`<UNUSED>`, `<NYI>`, tests), battlegrounds, or have no giver or ender spawned in the dump at all, so
they cannot be done on vMaNGOS either). The ones that are real content:

7. 5943 "Gizelton Caravan" (the Rigger Gizelton quest, needs item 3 above).
8. (done 2026-12-31) 8519 "A Pawn on the Eternal Board" is in the pack and runs; 9422 "Scouring the Desert" is Silithus outdoor
   PvP (accepted, multiplayer-only).
9. (done 2026-12-31) 2986 "Call of Water" is in the pack: Narm Skychaser gives it and Islen Waterseer ends it, like its
   siblings 1528 / 1529 / 2985 - vMaNGOS simply has no ender relation row for it (no event completes it), so the exporter
   supplies one (QUEST_ENDER_FIXES) and add_call_of_water.py patched the shipped pack.
10. The Scourge Invasion (owner's decision, 2026-12-30: open work, not an accepted gap): implement it as a level 60 event.
    The six low-level "Investigate the Scourge of ..." quests (9260-9265, levels 6-10) are cut and never offered; the rest of
    the event (zone -368) shows up for level 60 characters only. It is code in vMaNGOS, not data: the hardcoded event
    `ScourgeInvasionEvent` (HardcodedEvents.cpp, game events 17, 81, 90-99, 129, 130, all flagged hardcoded + disabled; a
    21-day window recurring every 365 days with no start date in the dump) and `src/scripts/world/scourge_invasion.cpp/.h`
    (about 1,450 + 490 lines: six attacked zones in rotation, Necropolis objects with their health, relay and proxy NPCs,
    Necrotic Shards and minion spawners, Cultist Engineers, Shadow of Doom, Marks of the Dawn, city attacks with Pallid
    Horrors). Stage 1 DONE 2027-01-01 (branch parity/r15-scourge, test ONLY_SCOURGE): the six attacked zones in
    rotation for a level 60 character only (first enable attacks all six; after a victory at most two at once, never
    the last zone attacked again, next attack rolled 45-60 min; upstream saved variables, persisted), the Mouth of
    Kel'Thuzad's zone yells, Necropolises overhead with health/relay/proxy helpers, and the Necrotic Shard camps
    (camp type rolled per camp, minions at the finder points every 5 s up to three, a rare 1 in 217, finder gone
    150-200 s; only same-faction damage hurts a shard, a dead minion zaps it for 15; shard -> Damaged Necrotic
    Shard -> death bolt, the third camp brings its Necropolis down, the last one wins the zone). The camps' spawns
    (game events 90-95) ride in the pack's SCIN section (tools/offline_data/add_scourge_invasion.py; the exporter
    rebuilds it), materialized near the player only - a camp's stage persists, its shard's health is session state.
    The six low-level quests are absent from the pack and hard-gated never offered. Stage 2 DONE 2027-01-01
    (branch parity/r18-scourge2, test ONLY_SCOURGE): the Cultist Engineers at a damaged shard (four in the circle,
    a Summoner Shield each, channeling Buttress Channel on the shard; every hour the shard is refilled to full,
    an idle Shadow of Doom is dismissed and the cultists are summoned afresh; a dead cultist hurts the shard for
    100 and ends the channel aura) and the Shadow of Doom ritual (the database gossip menu 7166, offered with 8
    Necrotic Runes: the Shadow is summoned at the cultist, immune to players for 5 s with its line and smoke, the
    runes are taken, the cultist kills himself; the Shadow attacks its summoner with Mind Flay and Fear, drops
    30 runes, and its death zaps the damaged shard for a quarter of its maximum health). The cultists and their
    Shadow materialize with their camp, like the rest of stage 1. Stage 3 DONE 2027-01-01
    (branch parity/r19-scourge3, test ONLY_SCOURGE): the Stormwind/Undercity Pallid Horror city attacks
    (events 129/130 in the database; HardcodedEvents runs them on saved variables 171497/171519) - a Pallid
    Horror or Patchwork Terror at one of each city's two spots walking its special path, Aura of Fear, zone
    yells, Damage vs Guards, a 5-9 Flameshocker ring in formation and more beside random defenders every 2 s
    up to 30 (those fade after a minute out of combat), Flameshocker touch/revenge, guards and bosses turning
    on sight, and on death its Flameshockers killed, a Cracked/Faint Necrotic Crystal left, Bolvar's or
    Sylvanas's all-clear, and the next attack rolled 45-60 min. The attack materializes when the player nears
    a summoning spot, like the camps. Stage 4 DONE 2027-01-01 (branch parity/r20-scourge4, test ONLY_SCOURGE):
    the Argent Dawn emissaries (event 17's 16285/16359 only - the rest of event 17 is the cut low-level set) with
    npc_argent_emissary's gossip tree action for action (what's happening / what can I do / where are we battling,
    per zone in upstream's order, answered from the remaining counts or free-of-Scourge / how many battles won,
    one of its three random lines), and the victory tiers of HandleDefendedZones: event 96 at 50 victories, 97 at
    100, 98 at 150, each replacing the last, plus event 99's quartermasters, outfitters and banners once done. The
    champions keep the database's own menu 7230, whose three options are gated by source entry (conditions
    7200-7202, scripts 72301-72303 casting Create (Lesser/Greater) Mark of the Dawn on the player; the dumped
    pairing is asymmetric against the spawn tiers and is reproduced as-is). At 150 victories the invasions end:
    zone attacks stop and clear, no new city attack, the emissaries leave. The world-state counts (2219 battles
    won, 2279-2284 remaining) are substituted into the emissary's npc texts server-side, since this client has no
    world-state layer; the invaded map icons (2259-2264) and the storm weather over an attacked zone are not
    modelled. Spawns ride in SCIN like the camps (2515 rows) and materialize near a level 60 player. Still
    Outstanding (later stages): the instance bosses of event 81, minion combat abilities beyond their EventAI,
    and the quests (23 ids: 9085, 9153, 9154, 9247, 9292, 9295, 9299-9304, 9310, 9341, 9343 and the Argent Dawn
    turn-ins 9094, 9317-9321, 9333-9337, the quartermasters'/outfitters' included), which need that machinery
    (and pack rows) to be completable.
11. iCoke promotion vouchers (8021-8026, 9273, 9353), test quests (7681, 7682, 8274), "Anthion's Parting Words" 9030 (a stray
    duplicate; the 16 real ones are in): no giver spawns in the dump, nothing to do.

**Engine and systems (from the PARITY_AUDIT rows still marked Outstanding)**

12. Instances (T6): DONE 2027-01-01 (branch parity/r7-instance-leftovers, test ONLY_GAPS). Persistent instance save: item 9
    above. Encounter-in-progress zoning block: DungeonMap::CanEnter ported - a living player may not zone into a raid
    while an encounter is in progress (only the seven raid scripts that override IsEncounterInProgress upstream: Molten
    Core, Blackwing Lair slots 0-7 so the scepter run never counts, Onyxia's Lair, Zul'Gurub, both Ahn'Qiraj raids,
    Naxxramas; SPECIAL counts except in Blackwing Lair and Onyxia's Lair) and a group member is in combat inside
    (Group::InCombatToInstance); the transfer aborts with TRANSFER_ABORT_ZONE_IN_COMBAT, at the door and on a spell
    teleport alike. Zoning out and combat resurrection / soulstone / reincarnate are not gated, as upstream. Offline the
    companions leave with the player, so nobody is left fighting inside while the player is out and the block does not
    fire in ordinary play - it is the upstream rule, ready if that ever changes, and a stale encounter slot with nobody
    inside does not lock the raid. Ghost inner-entrance landing: a ghost at the Blackrock Depths / Upper Blackrock Spire
    door whose body is in the Molten Core / Blackwing Lair now lands alive at half health at the raid's own entrance
    (HandleAreaTriggerOpcode's parent-chain walk and GetMapEntranceTrigger swap, then TeleportTo's revive - so a ghost
    blocked by the encounter rule would be left alive at the outside entrance, as upstream); it used to come back alive
    in the parent dungeon. The pack's parent field is 0 for every map (checked in the shipped pack), so the two nested
    pairs are named in code - they are the only nested instances in Vanilla, and the walk uses the pack field first if a
    future pack carries it. A ghost refused another dungeon gets upstream's "You cannot enter <name> while in ghost
    form.", and the swapped trigger's level / required condition gate ghosts as upstream (no corpse-inside exemption).
    Not modelled: the engine does not maintain m_auiEncounter slots for most raids, so encounter-in-progress also counts
    a boss-rank creature in combat with the party; nothing has run on a Vita.
13. Transports (T2): jumping / falling off a moving deck, multi-level deck collision, tram and ship walls, schedule drift
    against the client, mounting aboard; Deeprun Tram timing (PARITY_GAPS "Deeprun Tram").
14. Environment (T3): breath threshold DONE 2027-01-01 (parity/r4-breath, item 11 above: per-model collision
    height from the pack's COLH section, liquid gate and all); one liquid surface per cell.
    Naxxramas slime is done: spell 28801 is in the pack, and in/under slime on map 533 casts it triggered on the
    player and companions (LiquidType 21's SpellId, the only liquid entry that has one; the converted liquid data
    keeps only the kind, so map 533 is what tells the Naxxramas entry from generic slime), removed on leaving.
    Checked against vMaNGOS 2027-01-01 (parity/r3-rest): the core never tests a map - the liquid ENTRY 21 carries the spell
    (GridMap.cpp, Player::UpdateTerainEnvironmentFlags), and the vmap extractor gives it to slime in the WMO with root id 4489 (per the
    converter's `wmoLiquidKind`); the map 533 gate stands for that as long as Naxxramas is the only slime of that WMO (not checkable
    here: no client data). Real difference fixed: the core's environmental timer hurts in slime like lava (DAMAGE_LAVA) unless the entry
    has a spell, so slime outside Naxxramas now burns like lava (player and companions).
15. Triggers (T4): server-side validation of trigger geometry (quest and teleport trigger shapes are client-side only in the
    pack); WMO interior area credit unverified. (Ghost parent-chain: done with item 12 above - MC-in-BRD and BWL-in-UBRS
    are the only nested instances in Vanilla.)
16. Objects (T5): touched state (loot, half-mined) is session-only, as upstream; display-box interaction
    distance and LOS (no bounds in the pack). DONE 2027-01-01 (parity/r17-itemchecks, test ONLY_R17ITEMS):
    `script_name` (GOSN, 207 templates), use-requirement (GORQ, all 19 gameobject_requirement rows -
    dead-creature and active-object kinds gate use as IsUseRequirementMet), pool chance (GPL2: explicit
    chances draw in one-at-a-time pools as PoolGroup::RollOne, 28 pools whose chances sum to 80 can draw
    nothing, as upstream) and pool/respawn delay (spawntimesecsmax rolls the return inside min..max) are
    packed (add_item_checks.py patched the shipped pack; the exporter writes them on a rebuild). The
    script behaviours themselves stay item 6 above.
17. Gossip and quest windows (Q6): battlemaster options (accepted with the battlegrounds), condition types
    cant-path / instance-script / last-waypoint DONE 2027-01-01 (parity/r12-escorts, test ONLY_ESCORTS:
    cant-path reads the chase unreachable clock, last-waypoint the last point reached (escort point ids where the pack
    carries them, else the 1-based path index - WPS2 keeps no point ids), instance-script covers Blackwing Lair's
    scepter, Zul'Gurub's Thekal brothers and the Temple of Ahn'Qiraj encounter-DONE rows and no longer fails open;
    Thekal's 10 s waits stay with the hand port's timer, as conditionMet carries no clock).
    Menu-0 defaults, `npc_gossip`, the has-flag field set, gender for NPC targets, vendor menu types and
    coded-option entry DONE 2027-01-01 (parity/r13-gossip, test ONLY_GOSSIP): a default menu with no option
    rows falls back to menu 0 (PrepareGossipMenu) and a menu with rows no longer gains synthetic services it
    does not list; a text-only menu now greets with its own text and quests instead of the generic greeting
    (305 such creature menus in the pack); gender reads the target (the pack's rows swap, so the NPC - female
    exactly when FGEN names the entry; a gender-2 "none" model reads male, the pack carries no third value);
    has-flag answers every update field the sim keeps (field <= OBJECT_FIELD_ENTRY always false, as upstream;
    fields the sim does not keep read false); a vendor option's action menu is its menu type (1 normal /
    2 template - the ten "seasonal fare" menus), and a coded option asks for its entry on the keyboard,
    refused in silence without one (no coded options in the shipped pack). Waiting on the next pack rebuild
    (exporter done, engine reads them, shipped pack predates them): menu 0's own rows and `npc_gossip`
    greetings in GOSP, and the VNDK vendor-kind section - until then synthetic flag services stand in for
    menu 0 and vendor lists show both lists merged (with VNDK, normal goods list first, as upstream).
    Still open: interaction distance and combat / ghost checks (needs a click-range check on the device).
18. Pets (P1-P4): Eyes of the Beast control depth done 2027-01-01
    (section 1 item 14, test ONLY_R7EOTB; walk-state following and the release-time grid dismiss not modelled,
    named there); charmed-creature PetAI
    parity done 2027-01-01, the leftovers named in section 1 item 14 (PvP flag, demon pet number) closed
    2027-01-01 in parity/r9-leftovers;
    dummy auras, positive-autocast enemy target and pet stay radius closed 2027-01-01, default autocast
    verified - upstream has no per-spell table, the manual list is deliberate). Done (remainders 14): react / autocast persist across dismiss and
    relog for the current pet (tagged by entry, so a different demon starts from the defaults) and both stable slots
    (save 46; older saves load defensive with default autocast), and a demon's generated name is kept across a dismiss and
    resummon in one session. Infernal enslavement is a gap, now closed: vMaNGOS's WarlockInfernoScript (src/scripts/spells/spell_warlock.cpp:239-257)
    casts Enslave Demon 20882 on the summoned Infernal (MOD_CHARM, no heartbeat-resist attribute, so no early-break roll); when
    that aura ends HandleModCharm (SpellAuras.cpp:3330-3420) restores its faction and AttackedBy + AddThreat(caster, max
    health) turn it on the warlock. The engine now does the same at 20882's duration (World::infernalBreakFree). Enslave
    Demon 1098 itself carries SPELL_ATTR_HEARTBEAT_RESIST: the PvE heartbeat (SpellAuras.cpp:7332-7350, a 5 s re-roll of the
    hit chance) was already ported. Ritual of Doom's Doomguard (18541, SUMMON_DEMON) has no OnSummon script upstream, and
    the Infernal (89) / Doomguard (11859) have no script_name (the Doomguard's ai_name is EventAI: one Cripple event).
19. Dungeons and raids (D1-D4): the audit sampled boss by boss and fixed what differed, it did not prove every encounter equal
    to ScriptDev. The Edge of Madness uses best-fit behaviour (upstream is deactivated and contradicts itself; item 15,
    closed r16); the encounter differences of item 15 are closed, Rajaxx's waves and Andorov are not scripted
    upstream either. Spell-by-spell and item-by-item parity was never audited (the audit covers categories: C, F, N, I, S,
    Q, R, T, P, D).
20. Capability-aware movement (rows "INHB" and "applyGround/moveToward"): done with item 16 except the slope and magma / slime
    restrictions, which belong to the skipped navmesh work.
21. Script command 91 (`LOAD_CREATURE_SPAWN`): the active-object unload lock is modelled for what the pack carries
    (r14, test ONLY_R14SPELL): a formation member or leader (OPTION_FORMATION_MOVE, group-wide) and a
    CREATURE_STATIC_FLAG_LARGE_AOI creature are active objects as in Creature::AddToWorld / LoadFromDB - kept in
    the pool however far the player goes, and their grid does not unload under them. The pool is fixed where a
    server's grids are not (the pack holds ~1600 formation spawns and ~1700 large-AOI ones), so under pool
    pressure the farthest pinned creatures go back to the list first and form up again on the player's return;
    a dead pinned creature still leaves by the corpse/respawn rules. Still bundle work, no pack field: SPAWN_FLAG_ACTIVE
    itself, the gigantic/infinite-AOI extra flags, game-object active flags (large/infinite), and the 200 yd
    large-AOI visibility distance (activation stays 100/130 yd).
22. `Spell` details the rows still carry: Charge path details owned by the skipped navmesh. Item honor-rank and
    weapon-proficiency checks DONE 2027-01-01 (parity/r17-itemchecks, test ONLY_R17ITEMS): required_honor_rank /
    required_city_rank are packed (IRNK, 462 items) and enforced as CanUseItem / BuyItemFromVendor do - equip,
    use and vendor purchase refuse (no honor ranks offline, so rank gear is unusable; the item tooltip now
    carries required spell / honor / city / reputation too). Proficiency follows GetProficiencySkill line for
    line: fist weapons equip on Fist Weapons but fight and train on Unarmed, spears read Assassination as
    upstream's table has it, and using an item from the bags checks proficiency and rank as equipping does. Closed r14 (test ONLY_R14SPELL): one stored charge counter per item is
    the same counter upstream's per-slot counters would move - no pack item has two charged slots (2911 charged
    items) and none is stackable and multi-charge; the wire field now goes out at the charged slot's own index
    (the four deprecated bloodstones charge from slot 1). Aura 191 / positive-aura DR: the F9 note was stale -
    positive/passive DR closed with section 1 item 17, no passive pack spell has a diminishing mechanic, and
    aura 191 (the Silithyst flag speed limit, 29894/29895, cap 7) caps run and swim in Unit::UpdateSpeed order
    as upstream; the flag spells themselves arrive with the accepted Silithus outdoor-PvP gap.
23. Weather: indoor muffling of rain sound has no usable indoor signal.
24. Social aggro (`callAssistance`): stock vMaNGOS values are used; Microbot's realm config is unknown, so parity with that
    particular server cannot be confirmed from here. Compare on the server by pulling one of two neighbouring creatures.
25. Auction house bot numbers and companion AI priorities are guesses (the originals are not public). Companion rotations are in-house.

## 4. Open: pack and converter data

The 2026-12-27 bundle rebuild (`e27ce1f`) landed most of what the older notes call "lands with the next pack rebuild". The
pack now carries QGRT, TGRT, ATRG, RSVN, PNGN, PETL (21,739 bytes), BTSN, CSTF and the rest; maps 449 and 450 (hasMap is
true; 30, 489, 529 are not, as accepted); quests 2969, 7622, 7632 and the Deeprun Tram quests; the Sun spells and
templates 24065, 25039, 25681, 12038, 9435, 18951, 19502, 25228, 15112, 7785, 16236 (eye stalk), 14337 and the object
templates 179512, 178404, 177749, 180647. Spells 2313, 22814, 22816, 26525 and 26526 were added to the pack
2026-12-31 with tools/offline_data/add_spells.py (item 18 above), and spell 28801 with the same tool (item 11 above).
Still absent from the pack (checked):

| Item | Used by |
|---|---|
| spell 18163, creatures 11141 and 11018 | Arko'narin (done, item 2 above) |
| `ESC2` actions for 11016, 11625, 2610 | the three escorts above |
| `INHB` (creature inhabit type) | now in the pack (item 16) |
| battlemaster entries | accepted (battlegrounds) |

Not re-verified one by one: the other ids the older rows name ("rides EK_SPELLS / EK_TEXTS for the rebuild"); the ones probed
are in the pack. Texts (broadcast ids) were not probed. The reconvert rule applies to any future change that alters converted data.

## 5. Device checks still owed

None have been run since the audit started; the list is in docs/PARITY_AUDIT.md ("Device checks for the owner") and the
per-row notes (click range against the 5 yd rule, falling companions, WMO interior credit, a hall entrance, boats and
trams aboard, the Vita draw of pet and transport details, trainer / buyback / speed / equip / food / cooldown checks).

## 6. Corrections made to the older docs on 2026-12-30

- The "Still to fix" list of 2026-12-18 was stale: taxi path ids, curves and SEND_TAXI details are done, the Deeprun Tram
  progress was audited, weather sounds exist, and mail / hunter pet / durability / fear rows are done. It is replaced by
  sections 2 to 4.
- PARITY_AUDIT T7 said Champions' Hall and the Hall of Legends refuse until a pack rebuild; the rebuild landed and both
  answer `hasMap`.
- Rows in PARITY_GAPS and PARITY_AUDIT that say a pack section or spell "lands with the bundle rebuild" are marked with the
  result of the check above.
- docs/ENGINE_PARITY_AUDIT.md and docs/QUEST_ENCOUNTER_AUDIT.md were snapshots of 2026-12-17; they now point here.
