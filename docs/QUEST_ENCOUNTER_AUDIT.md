# Quest and encounter audit — 2026-12-17

> **Superseded 2026-12-30.** This is the 2026-12-17 snapshot. The quests it lists as unknown are settled: Freedom for All
> Creatures, Balance of Light and Shadow, the Ancient Leaf, the Deeprun Tram quests, Stormwind Rendezvous, Ysida's chain and the
> Anthion / Saving the Best for Last chains are in the pack; still not in the pack are A Pawn on the Eternal Board and the AQ
> war-effort quests, Gizelton Caravan (5943) and the Scourge Invasion set. Remaining quest and encounter work is in
> docs/PARITY_REMAINING.md (sections 3 and 4).

Target: main at 32587d2. Source inspection, not a fresh playthrough or test run. Implemented means runtime code found, not complete parity or verified pack inclusion.

| Historical gap | Current evidence | Remaining |
|---|---|---|
| Gerenzo's Orders | offline_ek_quests.cpp ekQuestAccepted/tickPiznik, quest 1090; host fixture | device acceptance |
| Triage | both 6622/6624 and tickTriage; exporter admits both | device acceptance |
| Missing Diplomat | 1249 exporter and tickTapoke; other stages documented in PARITY_GAPS | audit remaining stages individually |
| Stormwind Rendezvous / Great Masquerade | offline_ek_stormwind.cpp 6402/6403, swGossipSelect, swUpdate, questEventHappens; fixture for 6403; exporter admits 6403 | confirm actual pack inclusion and complete chain |
| Ysida | offline_ek_dungeons3.cpp Baron run, cage, timer, Dead Man's Plea credit | Anthion and Saving the Best for Last availability not established |
| Dreadsteed | offline_kalimdor_dungeons.cpp dreadsteedEvent/tickDreadsteed; host fixture | device acceptance |
| Grubbis | offline_ek_dungeons.cpp gmPhaseStep/tickGrubbis | device acceptance |
| Avatar of Hakkar | offline_ek_dungeons2.cpp ST_AVATAR, flame and wave state; host fixtures | latest full suite and device acceptance |
| Thekal | offline_ek_dungeons5.cpp tickThekal and damage interception; tiger invincibleHp cleared | latest full suite and device acceptance |
| Molten Core / Blackwing Lair | offline_instances.cpp rune, Majordomo, Ragnaros, Razorgore, Nefarian handlers | per-encounter parity |
| AQ | offline_aq.cpp tickAQ, damage/death handlers; offline_kalimdor_dungeons.cpp tickRuinsAQ | per-encounter parity |
| Naxxramas | offline_naxx.cpp tickNaxx/tickNaxx2, Heigan, Thaddius, Gothik and other handlers | per-encounter parity |

Generic escorts and hand-port dispatch are present in offline_db_scripts.cpp. Main world calls instanceTick and tickEkQuests; instanceTick dispatches AQ and Naxx. Historical blanket claims that C++ boss scripts are absent are obsolete.

## Outstanding candidates (not newly confirmed missing)
- Freedom for All Creatures, Corrupted Sabers, Body and Heart, A Pawn on the Eternal Board; remaining Missing Diplomat stages.
- Anthion's Parting Words, Saving the Best for Last, fishing contest: inspect actual pack and generated .quests_out.tsv. Exporter source alone is insufficient.
- Dire Maul tribute conditional loot, Kromcrush, Slip'kik, Knot; AQ20 Rajaxx/Andorov, Valthalak and Edge of Madness: historical gaps or upstream data limitations, not individually reverified in this pass.
- Remaining generic escort bespoke actions, encounter movement/visuals, targeting, reset and loot details.

## Historical regression corrections
168a2e6 is merged; source confirms Thekal tiger HP floor removal. Commit also addresses Heigan and spawn/lockbox/event/drink fixtures. Vita 50145039756 passed. Host 50145039578 passed, but job 154627272630 lists isolated suite steps and no explicit full-suite step. Do not infer all nine assertions passed from workflow conclusion. Obtain current full-suite evidence before closing regression debt.

## Subsequent binary pack and engine verification
See ENGINE_PARITY_AUDIT.md. Current committed QST3 contains 4123 quest definitions; 6402/6403, Anthion's Parting Words (16), Saving the Best for Last (16), Corrupted Sabers and both Body and Heart variants are present. Chain/script acceptance remains separate. Freedom for All Creatures and A Pawn on the Eternal Board have no title match. Complete exclusion report unavailable. AI target types 12/13/14/29 and expanded aura interrupts implemented; remaining engine parity candidates narrowed in the new audit. No gameplay changes or tests.
