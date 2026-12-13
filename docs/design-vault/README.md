# Companion and pseudoplayer design vault

The original user-provided vault is preserved, unchanged, in [the ZIP](VitaWoW_Companion_Pseudoplayer_Complete_Vault.zip). It contains the companion roster, dialogue bank, pseudoplayer design, and party and raid rules used for this feature branch. The text is design source material; implementation status is in [VAULT_COMPLETION.md](../VAULT_COMPLETION.md).

The later [complete quest-chain vault](VitaWoW_Complete_Vault_with_Quest_Chains.zip) is also preserved unchanged. It adds 36 proposed chains and 108 quests. `tools/offline_data/generate_quest_chains.py` retains their text and objective metadata for redesign, but these chains are not currently offered in game. Each recruit instead offers one instant turn-in quest for testing. The original ZIP remains available for comparison.

## Approved changes after the vault

- The raid limit is **20 total**, including the player and the four immediate party slots. A generated raid contract now offers up to 15 reserve mercenaries; named quest companions may take reserve seats first.
- The player wanted a compact, collapsible party panel directly below the pet frame. It shows four members per page, with additional raid members on further pages.
- Tapping a party portrait targets that member when **Portrait targeting** is enabled. This setting is on by default.
- The original vault says 40 total. The 20-member decision above supersedes that number. Older 35-member contracts retain their first 15 reserves and receive a credit for the unused 20.

The vault ZIP is intentionally kept as supplied so future handoffs can compare implementation decisions with the source.

## Layout previews

These are coordinate-based mockups of the 400×240 HUD and 320×240 menus, not device screenshots. The source script is [tools/preview_party_layout.ps1](../../tools/preview_party_layout.ps1).

- [HUD with party and pet](previews/hud-party-pet.png) and [collapsed party](previews/hud-party-collapsed.png)
- [Social group](previews/social-group.png)
- [Companion orders](previews/companion-orders.png) and [companion gear](previews/companion-gear.png)

The final four-row HUD preview places the party panel at x=6..124 and y=100..163 with a pet; the left action-button ring starts at y=165. Opening a floating menu temporarily folds the panel to its header.
