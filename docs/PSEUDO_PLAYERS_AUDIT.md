# Pseudo players: audit (2026-12-28)

Audited: main at bc890942 and the unmerged branch `codex/vault-integration` at 68cf80d5 (2026-12-13).
The audit itself changed no game code. Stage 1 of the staged rollout (below) was added afterwards. **Reconvert needed: no.**

Status words: Outstanding / Confirmed defect / Source verified / Patched / Regression verified / Device verified / Complete.

## Summary

- **Main had no pseudo players at the time of the audit.** A search of `game`, `net`, `common`, `converter` and `tools` finds no actor, spawner, AI, setting or test for them.
  `docs/SINGLEPLAYER.md` already says they are not an available feature.
- **A first version exists on `codex/vault-integration`.** It has friendly travellers in towns, hostile groups in enemy cities, and rare wilderness encounters.
- **Towns failed on the Vita.** Device testing showed about 2 FPS in cities, with the travellers following the player and standing on top of them. The host simulation spawned and moved them without errors and did not show this. Causes are under "Why the first attempt failed".
- **Wilderness encounters crash:** every spawn writes past the end of an array, and the runs crashed.
- **The branch cannot be merged as it is.** It is 1,916 commits behind main and conflicts in 26 files, including the save format. The pseudo-player parts should be ported by hand.
- The replacement starts with **citizens**, which share no code with the branch. They have not been checked on a Vita yet.

## Why the first attempt failed

Device result (2026-12-28): about 2 FPS in cities; pseudo players surrounded and followed the player.

- **Following (Source verified).** Travellers were flagged as party companions (`e.bot`). A companion that cannot see its destination takes the player's newest visible footprint instead. In a city a destination is nearly always behind a wall, so they walked to the player. In capitals the whole group was also placed around the player again after every 160 yards.
- **Cost (Source verified, partly measured).** The same code asks for a line of sight, then for up to 32 more along the player's footprints, for every traveller at every step (20 a second). Host count in Stormwind with 16 travellers and views blocked beyond 15 yards: **4,579 line-of-sight checks a second, against 0 without them.** Each traveller also ran the full companion engine and drew as a player with its own composed gear textures. The drawing share of the 2 FPS was not measured.

## Staged rollout

Each stage waits for a Vita check of the one before.

### Stage 1: citizens (Regression verified, not device verified)

A citizen is a facade with one task for as long as it exists: **browse** a stall, with a talking gesture now and then, or **stroll** back and forth between two stalls. Code: `net/offline/offline_citizens.cpp`; tests: `ONLY_CITIZENS=1`.

- It is a plain creature wearing a city trader's ready-made model. It is never a companion and uses no companion code. It has no level, gear, combat, speech or services, and it cannot be attacked.
- The line of sight and the ground are checked once, when it appears. A walk is one straight line known to be clear. Beyond 45 yards it moves one step in four.
- It reads the player's position only to stop short of them and to be removed when they leave. It never picks a destination from it.
- At most 4, 8 or 12 (Settings > Realm > City citizens, **off by default**), one new one a second, 45 to 95 yards from the player, only in the capitals of the player's own faction, and none where some 28 units are within 60 yards already (busy parts of Undercity).
- When the client has more units than it can draw, citizens lose their place before real NPCs.
- Not saved. No converted data changes.

Vita check: stand in one spot in Stormwind or Ironforge, compare the frame rate with `.dbg citizens 0` and `.dbg citizens 12`, then walk the city and see that nobody follows.

Possible later tasks at a similar cost: two chatting, sitting, idling with an emote, dancing.

## What the system is meant to be

The design is in the vault ZIP on the branch (`docs/design-vault/VitaWoW_Complete_Vault_with_Quest_Chains.zip`, notes "Pseudoplayer System" and "Hostile Encounters").
Pseudo players are generated characters that make the offline world look populated:

- **Towns and cities:** same-faction characters who walk, visit vendors and chat. Numbers follow town size and races follow local lore. Trade is for show only.
- **Hostile encounters:** enemy-faction characters, alone (most common), in parties of 3 to 5, or in equal-sized skirmishes in contested zones only. They are out killing mobs, attack on sight, flee below 20% health (not warriors or tanks), give normal XP and never respawn.
- **Not saved.** An area's characters are generated again on each visit.

They are separate from companions (hired, in your party) and from the generated auction house, which `AUCTION_HOUSE_DESIGN.md` keeps independent of pseudo players.

## Where the code is

| Branch | Tip | Holds | Use |
|---|---|---|---|
| `codex/vault-integration` | 68cf80d5 | Towns, enemy cities and wilderness together, plus rewards and later fixes | Port from this one |
| `codex/pseudoplayer-test` | 6d279e04 | The first town version | Superseded by the above |
| `codex/wilderness-encounters` | 43f65a5e | The first wilderness version, and the `AREA` exporter change | Superseded by the above |
| `codex/pseudoplayer-foundation` | f4f5872a | Mercenary hire and order lines only, despite its name | Not pseudo players |

No GitHub issue or pull request covers this system. Keep `codex/vault-integration` until the port is finished; it is the only copy of the combined code and the vault.

## How it was checked

- Read the design notes and the branch code.
- Built the branch's offline engine on Linux and ran a probe against the branch's own `data/offline_ek.w3do`: 120 simulated seconds in Stormwind, Undercity, Goldshire and Brill (Brill from both factions), and forced wilderness encounters.
- The wilderness path crashed. It was run again with array bounds checks to find the cause, then in a scratch copy with those arrays enlarged to see the behaviour behind the crash (60 encounters with contested ownership and 60 without).
- Limits: the host has no terrain, collision or converted area data. The probe supplied the wilderness area's level and ownership by hand. Host timings say nothing about Vita frame rate.

The branch's CI is green, but it does not cover this. No test there calls the town or wilderness spawner; the tests only set the pseudo-player flags on existing units to check rewards.

## Status by feature

Everything here is **Outstanding on main**. The status column describes the branch.

| Feature | Branch status | Notes |
|---|---|---|
| Player-like body, class, gear, spells, talents | Source verified | Reuses the companion builder |
| Town and city travellers | **Confirmed defect** (2 FPS and following on device) | Probe: Stormwind 16, Goldshire 12, Brill 12. All spawned and nearly all moved |
| Vendor visits, gatherings, emotes, short lines | Source verified | Three vendor lines and four small-talk lines in total |
| Regenerated per visit, not saved | Source verified | |
| Enemy-city groups of 8 to 10 | Source verified | Probe: they attack; levels 55 to 60 in Undercity |
| Wilderness: lone and party | **Confirmed defect** (P1) | Crashes. Behaviour below is from the scratch copy |
| Wilderness: skirmish | **Confirmed defect** (P1, P2) | Also cannot spawn with the shipped pack |
| Level from surroundings | Source verified | Wilderness uses the median of nearby creatures, within 2 levels |
| Retreat, healing, shared targets | Source verified | |
| XP for kills, no loot, no credit for mobs they kill | Regression verified | Branch CI checks the rewards for mobs they kill and the bounty count |
| PvP quests offline | Source verified | Two invented bounties (five kills each, level 15). Original PvP quests are unchanged |
| Fighting mobs in the wild | **Confirmed defect** (P3) | |
| Races by local lore | **Confirmed defect** (P4) | |
| Visits to bank, auction house, trainers, inn rooms | Outstanding | Vendors and the inn only |
| Mounts, pets, gathering, road travel, group chat | Outstanding | |
| On/off setting, `.dbg` command | Outstanding | |
| Vita frame cost | Outstanding | Never measured |

## Defects found on the branch

| # | Defect | Evidence |
|---|---|---|
| P1 | **Every wilderness spawn writes out of bounds.** Actors use slots 39 to 50, but `givenMask_`, `companionGearDirty`, `botRes_`, `botNextShot_`, `meleeBase_`, `petOf_` and `totemsOf_` are sized for 39 group members. | Bounds check stops in `World::companionAutoGear` at slot 39 (`givenMask_`). The normal build segfaulted in all wilderness runs. Enlarging the arrays removed the crash. |
| P2 | **Skirmishes can never spawn.** Contested ownership is read from an `AREA` pack section. The exporter change exists, but neither the branch's pack nor main's contains it. | Section absent from both files; `areaTeams` loads 0 entries. |
| P3 | **Hostile players ignore mobs and go straight for you.** They spawn 45 to 60 yards away and detect you at 65, so they are never seen out killing mobs. In skirmishes the enemy side turns on you at once. | 120 of 120 encounters engaged the player, on average within 0.4 s. None fought a creature. |
| P4 | **City races are picked evenly.** The design wants Stormwind mostly Human and Undercity mostly Undead. | Code picks 1 of 4 races at random. Probe: 7 of 16 Human in Stormwind, 3 of 10 Undead in Undercity. |
| P5 | **No protection for new characters.** Hostile parties of up to five can appear in starting zones. | Probe in Northshire at level 1: 15 encounters, some with 3 to 5 enemies; an idle player died in 2. |
| P6 | **Dwarves and Undead are not enemies.** The pack's hostility list lacks the pair (faction 3 with 5), so such a pair never fights. **Main's pack has the same gap.** | `hostile(3,5)` and `attackable(5,3)` are false in both packs; the other 15 cross-faction race pairs are true. |
| P7 | **Friendly town travellers all share one level**, and in capitals that falls back to your own level. | Code uses one `localLevel` for the group. |
| P8 | **Names look generated**, such as "Aldenb", "Tinkd" and "Gorc". | Four name roots per race plus a serial letter. |

Risks seen in the code but not reproduced:

- Wilderness actors spawn at your height at a random angle, with no check for water, cliffs or buildings.
- Town actors are flagged as party companions (`e.bot`) and use raid-ally slots. Main has about 100 places that treat that flag as "in the player's party", such as judging hostility by the player's own reputation.
- There are two separate systems with nearly identical names (`pseudoPlayer` and `pseudoplayer`), each with its own AI.

## What main already offers

- The companion builder, spell engine, companion emotes and the entity pool (256) are there to reuse.
- The client draws at most 40 nearby animated units plus 30 far ones. The probe counted up to 52 units within 60 yards in Undercity and 44 in Brill, so **busy towns already reach that limit** and extra travellers would push NPCs out of view.
- Main's save format is version 45 and the branch's is 33. Pseudo players are not saved, so the port needs no save change.
- Contested ownership belongs in `data/offline_ek.w3do`, which ships with the game, so it needs no reconvert.

## Original plan (order replaced by the staged rollout above)

One change per pull request, each with its own changelog entry and tests. None of these steps should need a reconvert.

1. **Data.** Add contested-zone ownership and the missing Dwarf/Undead hostility to the shipped pack (P2, P6). The hostility fix is useful on main by itself.
2. **Foundation.** One pseudo-player actor type with its own slots, separate from companions and raid allies (P1). Add a Settings > Realm switch, a `.dbg` command to spawn, count and clear, and tests that really spawn actors.
3. **Friendly towns and cities.** Port the travellers, with local races, varied levels and better names (P4, P7, P8). Start with low numbers.
4. **Vita check.** Measure frame time in Stormwind and Goldshire with the switch on and off. This sets the population numbers and is the first step that needs a person.
5. **Lone hostile players.** They fight mobs first, notice you at a sensible range, and spawn only on valid ground (P3, P5).
6. **Parties, then skirmishes** in contested zones.
7. **Enemy cities.**
8. **Later:** PvP quest credit, more dialogue, more services, mounts and pets.

Step 3 no longer means porting the branch's travellers: see "Why the first attempt failed".

### Defaults proposed where the design is silent

- Hostile encounters start at level 10 and never appear in starting zones.
- The switch covers towns and hostile encounters separately.
- The branch's rate (about one encounter per 12 minutes of eligible play) stays until it has been played.
