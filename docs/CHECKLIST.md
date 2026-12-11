# VitaWoW checklist (living)

Order: player-facing first. `[ ]` open, `[~]` code done, needs in-game test, `[x]` done and verified.
Rules: playtester feature requests are NOT listed (only bugs). Update this file in the same commit as the work.
Mandate: everything about the player character matches vanilla 1:1, except camera spells and what can't work in single player or on the Vita.

## A. Debug / test mode (so the owner can reach everything)
- [~] `.dbg` chat commands offline (type in chat): help, tele (named places and coordinates), level, money, item (by id or name), learn (spell id / all of a class), cd, heal, god, skill, rep, mount, fall, home. Spec in `docs/DEBUG.md`.
- [ ] Test kit command: `.dbg kit <class>` - gear, bags, consumables, reagents for that class's spells.

## B. Character parity (player-facing)
### B1. Talents and spells
- [ ] Dummy / script talents that still do nothing (re-verify the gap row first, then fix each).
- [ ] Pet-modifying talents (Unleashed Fury, Improved Imp, ...).
- [ ] Procs: "only once" extended flags, off-hand and ranged weapons' own proc swings, per-aura special cases of HandleProcTriggerSpellAura.
- [ ] Aura interrupts on turning, talking, mounting, entering water (vMaNGOS RemoveAurasWithInterruptFlags).
- [ ] Druid forms: built-in form modifiers (bear / dire bear armor and health); one display-id table instead of two.
- [ ] Far Sight aimed spot (offline and online camera).
- [~] Offline possession steering (Mind Control, Eyes of the Beast, Eye of Kilrogg): written, never run against a client.
### B2. Combat numbers
- [ ] Partial resists exactly as vMaNGOS; creature template resistances in the pack (PETX).
- [ ] Creature spell power, crit and resistances.
- [~] Creature stats per level / AP / regen (pack needs `creature_classlevelstats` from a world dump).
### B3. Items, skills, durability
- [ ] Durability: fall and drowning deaths, ranged ammo wear.
- [ ] Skills: mono-value skills.
- [ ] Hand-written handlers diffed against vMaNGOS: Spirit of Redemption, Berserker Rage, Slaying, Hammer of Wrath. (Predatory Strikes, Shatter: match.)

## C. Online -> offline export (1:1)
- [ ] Random-suffix item properties from the online client (item query / item fields name the suffix; read them, store `prop`).
- [ ] Pet details (name, talent points / training points, spell autocast state) from the online client.
- Accepted as is: quest history beyond chains (a DB dump adds `done` lines), played time, mail / auction / bank history, active buffs (not carried).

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
