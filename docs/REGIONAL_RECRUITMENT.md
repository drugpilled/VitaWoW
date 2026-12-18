# Regional mercenary recruitment — implementation and verification

## Phase A checklist
- [x] A.01 Regional recruitment on main.
- [x] A.02 Remove explicit race selection and nearby NPC sampling; uniformly select among eligible local races.
- [x] A.03 Enumerate actual innkeepers using the existing world-pack loader.
- [x] A.04 Apply verified settlement assignments.
- [x] A.05 Isolated host regressions, including processed chat packets.
- [x] A.06 Vita build confirmation (b1266, run 50206228331; recruitment commit is an ancestor). Physical recruitment testing remains pending.
- [ ] Phase B: integrate approved mercenary dialogue assets/hooks only; do not merge the vault branch.

## Rules
Players choose class/role, not race. Settlement population determines race, filtered by player faction and Vanilla class eligibility. Ironforge (5111) allows Dwarf/Gnome; Crossroads (3934) allows Orc/Tauren/Troll. All other verified settlements are single-race. Neutral services do not imply recruitment for both factions. Existing contracts, pricing, gear and automatic raid allies are not changed by regional selection.

Overrides in net/offline/offline_server.cpp: Revantusk 14731 and Shadowprey 11106 Troll; Aerie Peak 7744 and Everlook 11118 Dwarf; Booty Bay 6807, Light's Hope 16256, Theramore 6272 and Gadgetzan 7733 Human; Ratchet 6791 Orc; Taurajo 6747 and Mojache 7737 Tauren; Cenarion Hold 15174 Night Elf. Remaining entries use racial faction mapping.

## Verification
Host run 50141321974 at c31c657: compilation and ONLY_RECRUITMENT passed; all 45 roster entries, faction/class masks, seeded mixed-pool draws and chat command rejection/positive hire passed. Run with ONLY_RECRUITMENT=1 /tmp/offline_spells_test data/offline_ek.w3do.

Immediate pre-recruitment parent ce7c0d7ad5393dbc2a48bc3305051e6b0e00526b, host run 50134209721: exact same nine failing assertions as current host run:
1. it drinks its mana back (627 -> 338)
2. the timed spawn spell finishes normally
3. the template spawn spell is cast again on respawn
4. and now it opens (lockbox loot window after Pick Lock)
5. and back (Heigan returns from dance phase)
6. the Eternal Flame event begins and its first Hakkari wave arrives (data 1, minions 0, shade 0)
7. four distinct Eternal Flames transform the Shade into the Avatar
8. the Avatar's death completes its instance event
9. Tiger Thekal can be killed normally

All nine predate recruitment. Do not suppress or mark them fixed. Track separately; ONLY_PROF currently reaches unrelated tests.

Vita run 50140103740 at 37bb2dc was still compiling when checked. GitHub compare confirms only net/tests/offline_spells_test.cpp and .github/workflows/host-regression.yml changed between that production revision and c31c657. The Vita workflow ignores these test-only paths. Confirm the VitaWoW.vpk step before closing A.06. No on-device validation claimed.

## Dialogue scope
Only approved existing gameplay events, race-specific mercenary lines; no pet dismissal, regional or landmark observations, or new UI. Import only required assets/hooks from codex/vault-integration after Phase A verification.

## Current acceptance (2026-12-17)
Recruitment commit c31c657 is contained in the successfully built b1266 tree (bf3662e1). Phase A host and compilation acceptance complete; no physical recruitment test claimed. Phase B dialogue remains open. The nine historical failures above are not a current full-suite result.
