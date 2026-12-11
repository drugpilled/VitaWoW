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
- [ ] Pet-modifying talents (Unleashed Fury, Improved Imp, ...).
- [~] Procs: Judgement of Light / Wisdom (the attacker gets the heal / mana; Wisdom's spells 20268 / 20352 / 20353 arrive with the next pack rebuild), Nightfall, Improved Mend Pet, Corrupted Healing and the druid T3 bonuses (class-script procs, aura 112) added; test for Judgement of Light in the suite. Seal Fate, Ruthlessness, Setup are data-driven (trigger spell present). Off-hand and ranged weapons' own proc swings are in (checked: `procHand_`, `itemCombatProcs`). Also in now: Pyroclasm (only Soul Fire / Hellfire / Rain of Fire, chance split over the ticks), Shadowguard, Blessed Recovery (a third of the share of damage taken), Aspect of the Cheetah / Pack (ignored at amount <= 1). Not yet tested in game; no suite test. Not yet: Vampiric Embrace and the remaining trinket / set ids.
- [~] Aura interrupts as vMaNGOS: ACTION (0x4, start of a cast, stealth/invisibility rules of ShouldRemoveStealthAuras), ACTION_LATE (0x10000) + ATTACKING (0x1000) at cast end, ITEM_USE (0x2000, item use only), TURNING, mount / dismount, entering / leaving water, interacting (NPC), looting (objects / corpses), shapeshifting. Needs the full suite and in-game test. Not done: sheathing (no sheath state offline).
- [~] Druid forms: Heart of the Wild's form spells 24899 / 24900 (done; the spells must be in the pack: a pack rebuild adds them) (checked against vMaNGOS HandleShapeshiftBoosts: this is the only form modifier missing; the form passives, Furor, Leader of the Pack are in); form display ids diffed against vMaNGOS (all match; Spirit of Redemption's 16031 added; there is only one table). Not done: the form's model scale (0.8 for cat / travel / aquatic / ghost wolf).
- [~] Far Sight aimed spot: the cast's destination reaches the eye (effect 72); needs an in-game test with `.dbg learn 6196`.
- [~] Offline possession steering (Mind Control, Eyes of the Beast, Eye of Kilrogg): written, never run against a client.
### B2. Combat numbers
- [~] Partial resists as vMaNGOS (resist table, vulnerability, level difference: in `spellResistChance` / `rollPartialResist`). Still open: creature template resistances in the pack (PETX) - needs the world dump.
- [ ] Creature spell power, crit and resistances.
- [~] Creature stats per level / AP / regen (pack needs `creature_classlevelstats` from a world dump).
### B3. Items, skills, durability
- [x] Durability: fall / lava / drowning / fatigue deaths already take 10 % (environmentalDamage); there is no ammo wear in vMaNGOS (only thrown weapons, done).
- [x] Skills: mono-value skills as vMaNGOS `GetSkillRangeType`: armor and languages are fixed (1/1, 300/300); weapons, defense and class lines follow the level (max = level x 5; ALWAYS_MAX lines start at the maximum); Dual Wield stays 1/1. Old saves get their class lines raised on the next refresh.
- [x] Hand-written handlers diffed against vMaNGOS: Spirit of Redemption, Berserker Rage (rage x1.3), Slaying (melee and spell crit multiplier), Hammer of Wrath (spell power bonus as a melee swing) all match. Predatory Strikes, Shatter: match. Not diffed: the taken-damage mods on Hammer of Wrath (SpellDamageBonusTaken).

## C. Online -> offline export (1:1)
- [x] Random-suffix item properties are carried (`prop` per item, from ITEM_FIELD_RANDOM_PROPERTIES_ID); the offline side keeps one only when the pack has `ItemRandomProperties` (needs your data, section E).
- [~] Pet: level, xp, happiness, loyalty, name, taught abilities, health percent (new) are carried. Offline does not save autocast / stance, so there is nothing to carry them into.
- [x] Active buffs are no longer exported or imported (decision: they don't carry over).
- Accepted as is: quest history beyond chains (a DB dump adds `done` lines), played time, mail / auction / bank history.

## D. Playtester bugs (need in-game testing; owner will return to them)
Fixed, awaiting confirmation: buff / mount durations, take-off and delete items, bags, item stats, hearthstone, `/unstuck`, white-gnome mage, units sinking or flying, chests, Charge, Deadmines second-boss doors.
- [ ] Loot window opens about every other kill (lead: 6 yd 2D range check; need a log).
- [ ] No bow-draw animation (SPELL_GO trace in; need a log).
- [ ] Gather nodes / quest items: Square shows, nothing happens; quest items unusable from bag or world.
- [ ] Companion quests do not always count kills (re-login fixes).
- [ ] Gryphon flight clears the target and only works after a menu re-entry (need a log).
- [ ] Falling through textures / stuck in corners (fall log in; need log + coordinates).
- [ ] Stormwind - Ironforge tram.
- [ ] Weapon cannot be taken off when both hand slots are full.
- [ ] Rogue stealth and warrior Charge: retest.
- [ ] Pirate Cove FPS (about 1 fps).
- [ ] Silverpine wall (65.8, 26.2): re-convert and test.

## E. Needs data from the owner
- [ ] `spellidx.txt` (exact aura durations), `talents.txt` (talents), `ItemRandomProperties.dbc` + pack rebuild (random properties).
- [ ] World dump with `creature_classlevelstats`, `spell_threat`, `spell_pet_auras`, `item_enchantment_template`, then rebuild the pack.
