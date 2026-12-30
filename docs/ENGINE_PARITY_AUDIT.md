# Engine and world pack reconciliation — 2026-12-17

> **Superseded 2026-12-30.** This is the 2026-12-17 snapshot. Since then aura interrupts (all flags), AI target types 9 / 15 / 22-24,
> mail binding, hunter pet passives, durability, spell crit / power, fear movement and the taxi path ids were done; the pack was
> rebuilt on 2026-12-27 (Freedom for All Creatures, quests 7622 / 7632 and maps 449 / 450 are in). The current list is
> docs/PARITY_REMAINING.md.

Read-only audit of production source and committed data. No tests run.

## World pack
data/offline_ek.w3do blob 26a7f130a0fd4505cea39f9adc52dbe242fb6676: W3DO v1, 95 sections. Decoded base64, inflated QST3 (offset 3218601, compressed 1126709 bytes), parsed all 4123 records using offline_data.cpp readQuests2(v3=true). Consumed exactly 3841588 bytes.
- Present: 1090,1092 Gerenzo; Missing Diplomat 1241–1250,1264–1267,1274,1324,1447; 4506 Corrupted Sabers; 6001/6002 Body and Heart; 4322 Jail Break; 6402/6403 Stormwind; 6622/6624 Triage; 7631 Dreadsteed; 8945 Dead Man's Plea.
- Anthion's Parting Words 8951–8959 and 9016–9022; Saving the Best for Last 8999–9014. Data present, chain completion unverified.
- No title match for Freedom for All Creatures or A Pawn on the Eternal Board. Fishing contest coverage not determined by title search.
- Generated exclusion TSV unavailable at checked data paths. Cannot reconstruct all exclusions or reasons from included records alone. Exporter emits id/title/level/zone/continent/reason report; obtain matching report or reference database for complete diff.

## Engine source evidence
| Area | Confirmed current implementation | Remaining / qualification |
|---|---|---|
| Aura interrupts | offline_server.cpp turning, swim start/stop, interaction, loot, chat/emote; offline_spells.cpp mount/unmount, shapeshift, hostile damage | exact flag coverage and mount/daze acceptance |
| Creature AI targets | aiTarget cases 12,13,14,29 | 15,22–24 default nullptr; instance mapping coverage |
| Navigation | chaseTo LOS, target trail, timedFindPath grid, evade after 8s | mmaps, fear/charge pathing |
| Travel | taxiPathId cached endpoint inference, activateTaxiPath, flightPoint linear interpolation | exact path IDs, spline, quest/taxi menu |
| Mail | handleMail rejects template BoP/quest/conjured | per-instance BoE/BoU binding still not checked |
| Hunter pets | petLearnSpells, tame/call, XP, stable persistence paths; import deduplicates by rank chain and publishes full taught spellbook | device export/import, passive behavior, remaining pet parity |
| Inventory | bank container publication and import validation; selectAmmo; companion repair functions | physical bank/equipment acceptance, per-instance binding |
| Combat | charge implementation, ammo selection; template resistances documented | level-scaled creature damage, spell power/crit, durability parry/block and other historical gaps require individual source/reference comparison |

Do not interpret historical approximate rows as verified current defects. No new runtime tests. This is targeted source reconciliation, not exhaustive vMaNGOS comparison.
