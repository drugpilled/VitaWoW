# Parity audit: implemented systems vs. vMaNGOS (1.12)

A second, system-by-system pass over everything the offline world already implements, to confirm it plays like a 1.12
server. The reference is vMaNGOS (`github.com/vmangos/core`, `src/game`, `src/scripts`). Professions are not in scope:
their audit is finished (docs/PROFESSIONS_CHECKLIST.md). Known, already listed differences live in docs/PARITY_GAPS.md;
anything new this audit finds that it does not fix here is sent there.

Acceptance rule (owner, 2026-12-17): the only acceptable gaps are holiday events, multiplayer-only features and custom
in-house features. Missing maps, quests or content are real gaps.

Status words: **Outstanding** (not inspected), **Confirmed defect** (differs, not fixed yet), **Source verified** (read
against vMaNGOS, matches, not run), **Patched** (fix committed), **Regression verified** (host test passes),
**Device verified** (checked on the Vita), **Complete**.

Host tests for this audit: `ONLY_AUDIT=1 /tmp/offline_spells_test data/offline_ek.w3do` (net/tests/offline_audit_test.hpp).
Device checks the owner needs to run are collected at the end.

## Character

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| C1 | Base stats, health and mana by race / class / level | offline_spells.cpp `initPlayerFromTables`, offline_data.cpp | Player::InitStatsForLevel, player_levelstats, player_classlevelstats | Source verified | recalcStats takes base stats from player_levelstats and base health/mana from player_classlevelstats; all 2,940 pack rows compared equal to the vMaNGOS dump (one-off check). Stamina/intellect: first 20 points give 1, the rest 10 / 15 (GetHealthBonusFromStamina / GetManaBonusFromIntellect). |
| C2 | Derived stats: attack power, ranged AP, armor from agility, health / mana from stamina / intellect | offline_spells.cpp | StatSystem.cpp UpdateAttackPowerAndDamage, UpdateMaxHealth, UpdateMaxPower, UpdateArmor | Regression verified | Attack power and ranged AP per class/form (incl. Predatory Strikes, cat agility), weapon damage + AP/14 x speed, feral claw damage, ammo DPS and off-hand half match StatSystem.cpp. Defect fixed: armor/resistance modifier order. Now ((items + MOD_BASE_RESISTANCE) x MOD_BASE_RESISTANCE_PCT + MOD_RESISTANCE + strongest MOD_RESISTANCE_EXCLUSIVE + agility x 2) x MOD_RESISTANCE_PCT; before, Toughness also scaled buffs, and exclusive buffs stacked. Test: C2 in ONLY_AUDIT. |
| C3 | Crit, dodge, parry, block from stats and skill | offline_spells.cpp | StatSystem.cpp UpdateCritPercentage, UpdateDodgePercentage, GetMeleeCritFromAgility, GetDodgeFromAgility | Source verified | Melee/ranged crit (class base + agility / AGIR rate + auras + weapon skill diff x 0.04), dodge (class base + agility rate + defense diff), parry 5 % with the Parry passive, block 5 % with Block and a shield: match UpdateCritPercentage / UpdateDodgePercentage / UpdateParryPercentage / UpdateBlockPercentage. |
| C4 | Spell crit from intellect | offline_spells.cpp | GetSpellCritFromIntellect, UpdateSpellCritChance | Regression verified | Intellect table matches Unit::GetSpellCritFromIntellect. Defect fixed: MOD_SPELL_CRIT_CHANCE_SCHOOL (e.g. Fire Power) raised crit for every school; now only its own schools (spellCritSchool). Test: C4 in ONLY_AUDIT. |
| C5 | Health and mana regeneration (spirit, five-second rule, in combat) | offline_world.cpp | Player::RegenerateHealth, RegenerateMana, OCTRegenMPPerSpirit, OCTRegenHPPerSpirit | Source verified | Spirit regen per class (GetRegenHPPerSpirit / GetRegenMPPerSpirit), the 2 s tick, the five-second rule with MOD_MANA_REGEN_INTERRUPT (capped 100 %), mp5 outside the rule, sitting x 1.5, food, MOD_REGEN_DURING_COMBAT, MOD_HEALTH_REGEN_IN_COMBAT, health fraction carry and polymorph regen match Player::RegenerateAll. |
| C6 | Rage generation and decay, energy regeneration | offline_spells.cpp, offline_world.cpp | Unit::RewardRage, Player::Regenerate(POWER_RAGE / ENERGY) | Source verified | Rage: RewardRage conversion (7.5 dealt / 2.5 taken, Berserker Rage x1.3, kept in tenths), only white DIRECT_DAMAGE swings and 75 % on dodge/parry give the attacker rage; decay 2 rage a 2 s tick out of combat unless INTERRUPT_REGEN; energy 20 a tick x MOD_POWER_REGEN_PERCENT. Matches Player::Regenerate / RegenerateAll. |
| C7 | Weapon and defense skill gain | offline_talents.cpp | Player::UpdateCombatSkills, UpdateWeaponSkill, UpdateDefenseSkill | Regression verified | combatSkillGain matches Player::UpdateCombatSkills line for line (5 x level cap, weapon 90 % curve, int bonus capped 10, defense grey-level formula, no gain in feral/bear/cat/tree forms, none from players' pets). Covered by the weapons jobtest suite (ONLY_JOBS). |
| C8 | XP table and level up | offline_world.cpp | player_xp_for_level, Player::GiveXP | Regression verified | XP per level matches player_xp_for_level (all 59 levels). Defects fixed: a dead player still gained XP and a kill used up rested XP while dead or at level 60 (Player::GiveXP returns first); level up refilled only mana, vMaNGOS also fills energy and caps rage. Test: ONLY_AUDIT. Also fixed the skinning jobtest, which claimed Skinning 1 on a level 9 beast can't fail (vMaNGOS fails it 24 times in 63). |
| C9 | Kill XP, group split, rested XP | offline_world.cpp, offline_environment.cpp | XP::Gain, Player::GetXPRestBonus | Regression verified | Defects fixed: the damage-origin rule was missing (players and their pets must deal over 35 % of the damage for loot, and get that share of the XP; CREATURE_STATIC_FLAG_CORPSE_RAID exempt); a guard's killing blow on the player's kill gave nothing (the loot recipient now gets XP, reputation and quest credit); raid elites gave the dungeon x 2.5 (only non-raid dungeons); CREATURE_STATIC_FLAG_NO_XP creatures (4,018 in the pack: guards, vendors) gave XP. Base gain, gray / green / +5 % a level, group split, rested XP match XP::Gain. Test: ONLY_AUDIT. |
| C10 | Movement speeds (run, walk, swim, backwards, mounted) | offline_world.cpp, offline_travel.cpp | baseMoveSpeed, Unit::UpdateSpeed | Regression verified | Base speeds match baseMoveSpeed (2.5 / 7 / 4.5 / 4.72 / 2.5). Defects fixed: only the run speed was ever sent; now swim speed auras (58) and slows reach swimming and running back too (SMSG_FORCE_SWIM / RUN_BACK_SPEED_CHANGE), aura 191 caps run and swim; a hurt creature slows to 70 / 60 / 50 % under 16 / 11 / 6 % health (not pets, world bosses or NO_WOUNDED_SLOWDOWN). Test: ONLY_AUDIT. Device: see the device checks. |

## Combat

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| F1 | Melee attack table (miss, dodge, parry, glancing, block, crit, crushing) | offline_spells.cpp | Unit::RollMeleeOutcomeAgainst, MeleeMissChanceCalc | Regression verified | Defects fixed: ranged attacks could be dodged and blocked (vMaNGOS rolls only miss and crit for them); a sitting victim could be missed; the dual wield +19 % stayed while Heroic Strike / Cleave was queued; CANT_CRIT read the wrong attribute word (Attributes instead of AttributesEx2) and spells without a damage or heal effect could crit; spells were blockable when ON_NEXT_SWING instead of EX3_COMPLETELY_BLOCKED; NO_ACTIVE_DEFENSE spells could be dodged; pets did not glance and could crush; NO_PARRY / NO_BLOCK / ALWAYS_CRUSH creature flags, NO_CRUSHING_BLOWS static flag, totems and broken shields were ignored. Not done: the mechanic resistance roll of melee spells. Test: ONLY_AUDIT. |
| F2 | Dual wield: off-hand damage and miss penalty | offline_spells.cpp | Unit::CalculateMeleeDamage, SpellCaster::GetMeleeMissChance | Regression verified | Off-hand damage half of (weapon + AP/14 x speed + flat done) x percent done, Dual Wield Specialization multiplying that half (UNIT_MOD_DAMAGE_OFFHAND total percent 0.5 x (1 + spec %)), its own swing timer and haste, +19 % miss on white swings of both hands only (not yellow, not while a next-swing spell is queued or a physical spell is cast; +hit counters it, first 1 % ignored past -10 skill) already matched. Defects fixed: the off hand crit by the main hand's weapon skill (now its own, UpdateCritPercentage(OFF_ATTACK)); the off-hand/ranged damage and swing-time update fields (136/137, 171/172, 127/128) were never sent, so the character sheet had no off-hand or ranged numbers offline. Test: F2 in ONLY_AUDIT (miss penalty itself covered in F1). |
| F3 | Armor mitigation | offline_spells.cpp | Unit::CalcArmorReducedDamage | Patched | Fixed: the reduced damage was rounded up instead of down, and the attacker's MOD_TARGET_RESISTANCE on physical (armor ignored) was not applied. Formula armor / (armor + 85 x level + 400), cap 75 %, match CalcArmorReducedDamage. |
| F4 | Weapon damage, swing timer, haste | offline_spells.cpp | Unit::CalculateDamage, AttackerStateUpdate | Regression verified | Defect fixed: attack-speed and cast-speed modifiers multiplied by 1 + v % for slows (vMaNGOS: 1 / (1 - v %)). Bonuses divide by 1 + v %. MOD_RANGED_AMMO_HASTE only with ammo. Test F4 in ONLY_AUDIT. |
| F5 | Spell hit, resists, spell crit, spell damage coefficients | offline_spells.cpp `engineDamage` | Unit::MagicSpellHitResult, SpellDamageBonusDone | Outstanding | |
| F6 | Threat (damage, healing, spells, stances), aggro switching 110 / 130 % | offline_creature_ai.cpp | ThreatManager, Unit::CalculateThreat | Patched | Damage and healing threat already matched. Threat switch (World::selectNextVictim: taunt first, then 110 % melee / 130 % range, CC'd and non-damage totems second) runs in World::tick and, since issue #51 (2026-12-18), in the creature brain too (before, a creature with EventAI kept its first target whatever the threat: Growl, Torment and tank threat did nothing). ONLY_AQ passes with it (its Ouro check now counts the mounds Ouro summoned; the test's raid stands hundreds of yards apart). Tests: F6 in ONLY_AUDIT, ONLY_ISSUES49. |
| F7 | Global cooldown, spell cooldowns and categories | offline_spells.cpp | Spell::CheckCast, SpellCooldowns | Regression verified | GCD (StartRecoveryTime with SPELLMOD 21), spell and category cooldowns, item use cooldowns matched. Defects fixed: SPELL_ATTR_COOLDOWN_ON_EVENT spells (Stealth, Prowl, Feign Death, Phase Shift ...) started their cooldown at the cast; vMaNGOS holds them while the aura lasts and starts it when it fades, with SMSG_COOLDOWN_EVENT for the client (also on death). Item spell cooldown / category override (Player::AddCooldown) and SPELLMOD_COOLDOWN on the category time only when the spell has none. Simplification: an on-event spell whose event is a summon or object (not an aura on the caster) starts at once. Test: ONLY_AUDIT. Device: see the device checks. |
| F8 | Aura stacking, same-spell / same-category rules | offline_spells.cpp | SpellMgr::IsNoStackSpellDueToSpell, Unit::AddSpellAuraHolder | Regression verified | Same-spell refresh/stack counts, paladin area auras, shapeshift/tracking replacement already matched. Defects fixed: ranks from different casters stacked and a lower rank overwrote a higher one; exclusive groups coexisted. Now strongest rank stays, one HoT chain per target (different HoTs coexist), DoTs from different casters coexist, one curse/sting per caster, one blessing per paladin (same spell/rank strongest only across casters), one seal/aspect/mage or warlock armor/elemental shield/polymorph/well-fed/food-drink/snare/negative haste, weaker snare/negative haste refused, generic same-chain and same icon+family+visual / identical-effect no-stack rules, triggered auras do not remove parent. Not done: spell-group DB rules and elixir specifics (not in pack), passive/area-party aura exclusivity beyond paladin auras, visible buff/debuff slot limits, individual hardcoded exceptions. Test: F8 in ONLY_AUDIT. |
| F9 | Diminishing returns | offline_spells.cpp | Unit::ApplyDiminishingToDuration, GetDiminishingReturnsGroupForSpell | Regression verified | There was no DR implementation: repeated stuns landed full duration forever. Now vMaNGOS groups/levels: stuns and Kidney Shot diminish on all targets; sleep/root/fear/charm/polymorph/silence/disarm/freeze/knockout/banish/death coil/warlock fear only player-vs-player (Fear/Polymorph/root on creatures keep full PvE duration); full, half, quarter, immune; reset 15 s after last group aura leaves; multi-effect application counts once. Not done: triggered-vs-controlled stun/root only for spells vMaNGOS names (Impact, Pyroclasm, Charge, Intercept), generic proc stuns/roots count as controlled; friendly exemption approximated by enemy check. Test: F9 in ONLY_AUDIT. |
| F10 | Combat state, leaving combat, evade | offline_creature_ai.cpp | Unit::ClearInCombat, CreatureAI::EnterEvadeMode | Regression verified | Leashing/evade triggers, threat/victim clearing, return home and heal, EventAI hooks already matched. Defects fixed: combat state derived only from swing targets, so stopping your attack while on a creature threat list (it hitting companion/pet) dropped combat at once; now threat-list based. UNIT_FLAG_IN_COMBAT was never sent for player; now sent. Evade erased whole spell state (DR levels, cooldowns, base-stat snapshot) and removed player-cast positive auras; now selective RemoveAurasAtReset-style removal keeping player non-permanent positive auras. Not done: PvP combat timer (no PvP opponent offline); custom not-removed-on-evade flag not in pack. Test: F10 in ONLY_AUDIT. |
| F11 | Stealth and detection | offline_creature_ai.cpp `canDetectStealth` | Unit::IsVisibleForOrDetect | Outstanding | |

## Creatures

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| N1 | Aggro radius by level difference | offline_creature_ai.cpp | Creature::GetAttackDistance | Regression verified | detection_range minus the level difference (capped at 25 under), at least min(detection, 5) matched. Defects fixed: SPELL_AURA_MOD_DETECT_RANGE (Soothe Animal, within MaxTargetLevel) and MOD_DETECTED_RANGE on the target were ignored; a pet now counts with its owner's level. Line of sight required. Test: ONLY_AUDIT. |
| N2 | Call for help, assistance, social aggro | offline_creature_ai.cpp | Creature::CallForHelp, CallAssistance | Outstanding | |
| N3 | Fleeing at low health | offline_creature_ai.cpp | Creature::DoFleeToGetAssistance, CreatureAI flee | Outstanding | |
| N4 | Creature stats for level, damage, armor, elite multipliers | offline_world.cpp | Creature::InitStatsForLevel, creature_classlevelstats | Outstanding | |
| N5 | Respawn timers, corpse decay | offline_world.cpp | Creature::Respawn, corpse_decay | Regression verified | Defect fixed: a creature came back spawntimesecs after death whatever its corpse did. vMaNGOS keeps an unlooted corpse for the rank's Corpse.Decay (normal 300 s, elite 600, rare 900, rare elite 1200, world boss 3600) and respawns only once it is gone; an emptied corpse goes after a third of spawntimesecs (at once when skinned), a skinnable one waits for the skinner (AllLootRemovedFromCorpse). Not done: SPAWN_FLAG_RANDOM_RESPAWN_TIME (90-110 %). Test: ONLY_AUDIT. |
| N6 | Creature regeneration and leash | offline_creature_ai.cpp | Creature::RegenerateHealth, IsOutOfThreatArea | Outstanding | |
| N7 | Idle movement: random, waypoints, formations | offline_creature_ai.cpp | RandomMovementGenerator, WaypointMovementGenerator, CreatureGroups | Outstanding | |
| N8 | EventAI / creature_ai_scripts events and actions | offline_creature_ai.cpp `aiProcessEvent` | CreatureEventAI.cpp | Outstanding | |
| N9 | DB script commands | offline_creature_ai.cpp `aiCommand` | ScriptCommands.cpp | Outstanding | |
| N10 | Creature loot: tables, groups, money, quest drops, conditions | offline_world.cpp | LootMgr.cpp | Outstanding | |
| N11 | Skinning / pickpocket loot ownership | offline_world.cpp | LootMgr, Creature::SetLootRecipient | Outstanding | |

## Items and gear

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| I1 | Equip rules (class, race, level, skill, proficiency, unique) | offline_items.cpp | Player::CanEquipItem, CanUseItem | Regression verified | Class, race, level, required skill and proficiency matched. Defects fixed: armor could be changed in combat and anything while stunned (CanEquipItem: only weapons, shields, held off-hands, relics and ammo in combat; nothing stunned; same for taking off); item_template.required_spell was ignored (99 items: engineers' goggles etc., new IRSP pack section, tools/offline_data/add_item_spells.py); required reputation wasn't checked to equip (CanUseItem(Item*)). Honor rank requirements are PvP (accepted). Test: ONLY_AUDIT. |
| I2 | Item stats, armor, resistances applied | offline_items.cpp | Player::_ApplyItemMods | Outstanding | |
| I3 | Item sets | offline_items.cpp | Player::AddItemsSetItem | Regression verified | Defects fixed: a broken piece dropped out of its set and two identical pieces counted once; vMaNGOS counts every worn piece whatever its state (_ApplyAllItemMods: set bonuses don't depend on broken state). Thresholds and the required skill (ItemSet.dbc) match AddItemsSetItem. Test: ONLY_AUDIT. |
| I4 | Random properties (of the Bear ...) | offline_items.cpp | ItemEnchantmentMgr, Item::GenerateItemRandomPropertyId | Outstanding | |
| I5 | Use spells, on-equip spells, chance on hit | offline_items.cpp | Player::CastItemUseSpell, ApplyItemEquipSpell | Outstanding | |
| I6 | Bags, stacking, splitting, bag families | offline_world.cpp | Player::CanStoreItem | Outstanding | |
| I7 | Durability loss and repair cost | offline_durability.cpp | Player::DurabilityLoss*, DurabilityRepair, durability_costs / quality mods | Regression verified | Defect fixed: the spirit healer's 25 % loss and repair all only reached the first 20 bag items (an old bag limit); now every bag. Death 10 % (not to players, also to the world), 0.5 % a hit taken / done on a random slot, broken items lose stats, repair cost (DurabilityCosts x DurabilityQuality, discount, at least 1c, per item) match. Test: ONLY_AUDIT. |
| I8 | Food and drink | offline_spells.cpp | aura 23 / 24 periodic, interrupt flags | Regression verified | Defect fixed: food spells with no period in Spell.dbc (39 of them, the basic Food 433 among them) healed nothing; vMaNGOS HandleModRegen takes 5 s then, and RegenerateHealth adds amount x 2 s / period out of combat. Eating sits you down, standing or damage ends it (NOT_SEATED interrupt), drink via MOD_POWER_REGEN. Test: ONLY_AUDIT. |
| I9 | Temporary enchants, poisons, sharpening stones | offline_items.cpp | Spell::EffectEnchantItemTmp | Outstanding | |

## Economy and services

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| S1 | Vendor buy / sell prices, reputation discount, limited stock | offline_server.cpp, game_vendor.cpp | WorldSession::HandleBuyItemOpcode, Player::GetReputationPriceDiscount | Regression verified | Defects fixed: limited-stock goods (npc_vendor maxcount / incrtime: 890 items such as rare recipes) were left out of the pack; the new VND2 section (tools/offline_data/add_vendor_stock.py) carries whole vendor lists with stock, restock time, item flags and conditions, and the engine counts and restocks stock per vendor (Creature::Get / UpdateVendorItemCurrentCount, random restock flag, sold out error, window refresh). Vendors now hide what Player::IsVendorItemVisible hides (other classes' bind-on-pickup items, other races' items, reputation rank against the vendor's faction, vendor conditions). A purchase of several bundles is rounded once after the discount. Discount (honored: 10 %) matches; honor rank discounts are PvP, out of scope. Test: ONLY_AUDIT. |
| S2 | Buyback | offline_server.cpp | Player::AddItemToBuyBackSlot | Regression verified | Defect fixed: the server had no buyback at all (the client's buyback tab stayed empty). Now 12 slots like AddItemToBuyBackSlot (next slot, then first free, else the oldest; price = what was paid; 30 h timestamp), CMSG_BUYBACK_ITEM like HandleBuybackItem (vendor in reach, money, bag space; durability and enchants kept), cleared on entering the world as vMaNGOS drops them at logout. Test: ONLY_AUDIT (checks the client's tab too). Device: see the device checks. |
| S3 | Trainers: costs, requirements, discount | offline_talents.cpp | WorldSession::HandleTrainerBuySpellOpcode | Regression verified | Defects fixed: the trainer listed every line; vMaNGOS leaves out spells that don't fit the race and class (IsSpellFitByClassAndRace: SkillLineAbility masks, SkillRaceClassInfo row, NONTRAINABLE 0x100, its minimum level at train). The level is the taught spell's spellLevel (we used max with baseLevel). Trainer list now sends the primary profession confirmation fields and the chain requirements in the client's order. Cost rounding and reputation discount match. skills.txt R rows gain the minLevel column (converter). Test: ONLY_AUDIT. Device: see the device checks. |
| S4 | Talent reset cost | offline_talents.cpp | Player::resetTalentsCost | Regression verified | Defect fixed: the cost decayed back to 1 gold and the multiplier went up to 50. vMaNGOS caps it at 10 and, once it reached 2, decays to 10 gold at the lowest (Rate.RespecMinMultiplier). Test: ONLY_AUDIT. |
| S5 | Bank and bank bag slot prices | offline_bank.cpp | BankBagSlotPrices.dbc | Source verified | Prices come from BankBagSlotPrices.dbc (safelocs.txt K lines), slot n+1, six bags at most, like WorldSession::HandleBuyBankSlotOpcode. |
| S6 | Mail: postage, delivery delay, expiry, COD, returns | game_mail.cpp, offline_server.cpp | MailHandler.cpp, Mail.cpp | Regression verified | Defects fixed: a letter with an item or money arrived at once; vMaNGOS delays it an hour (MailDeliveryDelay, every character, alts too) and counts the 30 / 3 day expiry from arrival; a letter once read now has at most 3 days left (HandleMailMarkAsRead). Postage 30c, COD only with an item, COD payment letter, return of expired letters, 100 letter cap match. Test: ONLY_MAIL. |
| S7 | Auction house: deposit, cut, durations, neutral house | offline_server.cpp, game_auction.cpp | AuctionHouseMgr::GetAuctionDeposit, GetAuctionCut | Regression verified | Defect fixed: faction houses charged a 15 % deposit; AuctionHouse.dbc says 5 (5 / 20 / 60 % of the vendor price for 2 / 8 / 24 h), goblins 25. No 1 copper minimum (Auction.Deposit.Min 0). Cut 5 / 15 %, outbid step, cancel cut and the seller's mail (bid + deposit - cut) match. Test: ONLY_AUDIT. |
| S8 | Innkeeper bind, hearthstone | offline_travel.cpp | Spell::EffectBind, Hearthstone cooldown | Regression verified | Defects fixed: binding sent the zone, vMaNGOS EffectBind sends and keeps the area; a dead player or one inside an instance could bind (HandleBinderActivateOpcode / SendBindPoint refuse both); the gossip now closes. The hearthstone teleports to the bind point (TARGET 9) and its 1 h cooldown survives a save (full suite). Test: ONLY_AUDIT. |
| S9 | Spirit healer, resurrection sickness, corpse run | offline_world.cpp | Player::RepopAtGraveyard, ResurrectPlayer, SPELL_ID_PASSIVE_RESURRECTION_SICKNESS | Regression verified | Defect fixed: a rogue came back at full energy; ResurrectPlayer restores energy by the same percent as health and mana (rage 0). Resurrection sickness (level 11+, level - 10 minutes below 20), 25 % durability at the spirit healer (also below level 11, as vMaNGOS), 30 s reclaim delay match. Test: ONLY_AUDIT. |
| S10 | Money from quests at max level | offline_quests.cpp | Quest::GetRewMoneyMaxLevel | Source verified | Matches Player::RewardQuest / Quest::GetRewMoneyMaxLevelAtComplete: at level 60 no XP, RewMoneyMaxLevel x Rate.Drop.Money paid on top of RewOrReqMoney (patch 1.10 behaviour); a negative RewOrReqMoney is taken. |

## Quests

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| Q1 | Availability: level, race, class, prerequisites, exclusive groups, reputation, skill | offline_quests.cpp | Player::CanTakeQuest, SatisfyQuest* | Outstanding | |
| Q2 | Objectives: kills, items, explore, spell casts, timers | offline_quests.cpp | Player::KilledMonster, ItemAddedQuestCheck | Outstanding | |
| Q3 | Rewards: XP by level difference, money, items, choice, spells, reputation | offline_quests.cpp | Player::RewardQuest, Quest::XPValue | Regression verified | Defect fixed: quest XP was derived from RewMoneyMaxLevel / 0.6 with rounding, which differed from vMaNGOS for 2,316 of 4,258 quests (Kobold Camp Cleanup 150 instead of 170) and gave 0 to 76 quests. The pack now carries quest_template.RewXP (new section QRXP, tools/offline_data/add_quest_xp.py) and Quest::XPValue's 6+ level scaling with ceilf. Max-level gold, Rate.XP.Quest match. Test: ONLY_AUDIT. |
| Q4 | Repeatable and daily-style quests, abandon | offline_quests.cpp | Quest::IsRepeatable | Outstanding | |
| Q5 | Escorts and quest events | offline_db_scripts.cpp | escort scripts | Outstanding | |
| Q6 | Quest greeting, gossip menus, conditions | offline_server.cpp | GossipDef, Conditions.cpp | Outstanding | |

## Reputation

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| R1 | Kill reputation, level cap, spillover | offline_reputation.cpp | Player::RewardReputation, creature_onkill_reputation, ReputationMgr | Regression verified | Patched: a pet's kill gave reputation (none since patch 1.10). Gray creatures at 20 %, the rank cap (end of the rank, patch 1.9), team award at half without spillover, spillover rates and ranks match RewardReputation / SetReputation. reputation_reward_rate is empty in the vMaNGOS world. Test: ONLY_AUDIT (R3 covers the gain path). |
| R2 | Ranks, at war, racial starting values | offline_reputation.cpp | ReputationMgr::Initialize, FactionEntry | Source verified | Base standing by race / class, flags, the at-war rule (hostile or worse, peace-forced only from hated), visibility and rank thresholds match ReputationMgr. |
| R3 | Human Diplomacy and reputation rate modifiers | offline_reputation.cpp | Player::CalculateReputationGain | Regression verified | Defect fixed: Human Diplomacy (MOD_REPUTATION_GAIN, +10 %) and faction-specific MOD_FACTION_REPUTATION_GAIN (kills only) were ignored; now applied to gains before the level rate, not to losses (CalculateReputationGain). Test: ONLY_AUDIT. |

## Travel and world

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| T1 | Flight paths: discovery, cost, reputation discount | offline_travel.cpp | WorldSession::HandleActivateTaxiOpcode, ObjectMgr::GetTaxiPathNode | Source verified | Matches ActivateTaxiPathTo: the checks and ERR_TAXI codes (busy, mounted, shapeshifted, not visited, too far 2x interaction distance cubed), each leg priced with the flight master's reputation discount rounded per leg, legs paid as reached, taxi_path_transitions joins (default n-2 / 1), race start nodes = ChrRaces startingTaxiMask, a flight master teaches its node (SendLearnNewTaxiNode). Honor rank taxi discounts are PvP only (accepted). |
| T2 | Boats, zeppelins, Deeprun Tram | transport.cpp, offline_travel.cpp | Transport | Outstanding | |
| T3 | Falling, drowning, fatigue, lava | offline_environment.cpp | Player::HandleFall, EnvironmentalDamage | Outstanding | |
| T4 | Exploration and area triggers | offline_world.cpp | Player::CheckAreaExploreAndOutdoor, areatrigger_* | Outstanding | |
| T5 | Game objects: doors, chests, traps, buttons | offline_objects.cpp | GameObject::Use | Outstanding | |
| T6 | Instances: entry rules, resets, lockouts | offline_instances.cpp | MapManager::CanPlayerEnter, InstanceSaveManager | Outstanding | |
| T7 | Maps shipped (every 1.12 map with content) | converter, offline_data.cpp | Map.dbc | Outstanding | |

## Pets

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| P1 | Hunter pets: taming, happiness, loyalty, training points | offline_pets.cpp | Pet::GiveXP, Pet::ModifyLoyalty, HandlePetHappiness | Outstanding | |
| P2 | Pet stats and scaling | offline_pets.cpp | Pet::InitStatsForLevel | Outstanding | |
| P3 | Warlock and other summoned pets | offline_pets.cpp | Pet | Outstanding | |
| P4 | Pet AI: commands, autocast, follow | offline_pets.cpp | PetAI.cpp | Outstanding | |

## Content scripts

| # | System | Where | vMaNGOS reference | Status | Notes |
|---|---|---|---|---|---|
| D1 | Eastern Kingdoms dungeons | offline_ek_dungeons*.cpp | src/scripts/eastern_kingdoms | Outstanding | |
| D2 | Kalimdor dungeons | offline_kalimdor_dungeons.cpp | src/scripts/kalimdor | Outstanding | |
| D3 | Raids (MC, Onyxia, BWL, ZG, AQ, Naxx) | offline_raid.cpp, offline_aq.cpp, offline_naxx.cpp | src/scripts/*/ raids | Outstanding | |
| D4 | World scripts (quests, NPCs) | offline_ek_quests.cpp, offline_kalimdor.cpp, offline_quest_events.cpp | src/scripts/world, zones | Outstanding | |

## Out of scope (accepted)

- Professions: audited separately (docs/PROFESSIONS_CHECKLIST.md).
- Multiplayer only: honor, battlegrounds, guilds, real players in groups / raids, trade with players, LFG, chat channels.
- Holiday events (game_event).
- In-house features: companions, recruitment, realm settings.

## Device checks for the owner

- S3 trainers: as a human priest, open a priest trainer. The list should have no Starshards, Shadowguard or other races' spells, and the usual spells should still be there. (On the Vita, SkillRaceClassInfo rows from skills.txt decide; the host pack has none.)
- S2 buyback: sell two items to a vendor, open the Buyback tab, buy one back. It should cost what you were paid, come back with its durability, and the other should stay in the tab.
- C10 speeds: get hit by a slow (Frostbolt, Hamstring) and walk backwards and swim. Both should be slower too. Drink a Swim Speed Potion and swim: faster. Bring a fleeing mob to low health: it should run noticeably slower.
- I1 equip rules: in a fight, try to put on a piece of armor (refused, "You can't do that while in combat") and swap a weapon (allowed).
- I8 food: eat basic bread (Tough Hunk of Bread). Health should climb every 2 s while sitting.
- F7 cooldowns: as a rogue, stay in Stealth for over 10 s, then come out. The Stealth button should show its 10 s cooldown starting only when you leave stealth.
