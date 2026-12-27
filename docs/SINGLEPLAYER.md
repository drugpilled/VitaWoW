# VitaWoW — Single-player features

VitaWoW's offline mode runs a local Vanilla world on the PS Vita without a private server or internet connection. Alongside the original game's systems, it includes custom features designed to make solo progression, group content and trading practical without other players.

Use the full VitaWoW VPK, convert your own WoW 1.12.1 client data and select **Offline** at the login screen. See the [installation guide](../README.md#first-time-installation). Lite does not include the full offline world.

## Recruit your own party

Hire AI-controlled companions by speaking to innkeepers. You can travel alone or form a five-character party with up to four companions. Choose the classes and roles you need for your group; companions can tank, heal or deal damage according to their abilities.

Recruitment is regional: the settlement determines the available race, subject to faction and Vanilla race/class restrictions. Ironforge recruits Dwarves and Gnomes, the Crossroads recruits Orcs, Trolls and Tauren, and other settlements recruit their assigned local race. You cannot directly select a companion's race.

Your recruited companions are saved with your character. They follow you, fight alongside you and develop as you progress.

## Casual and Hardcore party management

Under **Settings → Realm → Party Management**, choose how newly recruited companions are equipped:

- **Casual:** companions receive special scaling heirloom equipment. Generated heirlooms have reduced stats (30% below the corresponding ordinary equipment) and cannot be taken for personal use.
- **Hardcore:** companions start with ordinary level-appropriate recruitment equipment, making finding and distributing upgrades more important.

Changing the setting affects new hires rather than converting the equipment of existing companions.

## Companion equipment and inventory

The Companions menu provides party management, equipment and orders. Inspect a companion's gear and carried items, give them suitable upgrades, equip or unequip items, and take eligible items back.

Each companion has its own AutoGear setting. Lock individual equipment slots to prevent automatic replacement. Ordinary equipment remains subject to class and level eligibility. Companion heirlooms are reserved for their owner and cannot be taken by the player.

## Companion orders and controls

Issue orders through the companion interface. For quick access during combat, enable the rear-touchpad key sections under **Settings → Controls → Back touch** (**L2/R2 keys** for the top quadrants, **L3/R3 keys** for the bottom quadrants; each has its own toggle).

Pressing a section key (shoulders L1/R1, rear L2/R2, rear L3/R3) switches to that section, most recent press wins, with no cross-section combinations; hold-versus-toggle follows the existing modifier setting. Each section has three sets (left, right, both) of eight D-pad/face-button bindings. Anything hotkeyable binds to any section — companion orders and emotes included. Open **Companions → Orders**, activate the desired section, select an order and press the button to bind it. Bindings are saved per character, and existing companion key binds keep working. On the bars the shoulder section is gold, L2/R2 is purple and L3/R3 is cyan.

## Solo dungeons and raids

Bring your companions into group content. Raid instances can provide additional temporary AI allies, allowing larger encounters to be attempted without assembling a group of real players. Temporary raid allies leave when you leave the raid.

Encounter scripts and class mechanics are still being refined. Not every Vanilla encounter is guaranteed to work correctly; see [parity gaps](PARITY_GAPS.md).

## Transmogrification

Customize your character's appearance without sacrificing equipment stats. The offline wardrobe is accessed through repurposed tabard designer NPCs acting as Transmogrifiers.

- Eligible armour and weapon appearances unlock through ownership and remain in your wardrobe after the original item is sold.
- Save up to ten outfits per character.
- Apply outfits to yourself or eligible player-model companions.
- Saving an outfit costs 1 gold; applying one costs 1 gold.
- Restore the real equipment appearance whenever desired.

Transmogrification changes visible equipment only, not stats or actual gear. A nearby Transmogrifier is required for wardrobe transactions.

## Offline auction house

The offline auction house provides a generated marketplace without requiring real buyers or sellers.

Alliance, Horde and neutral auction houses have separate markets. Each market generates up to 400 listings from a weighted item catalog, with prices based on historical valuations and estimated values where necessary.

The market refreshes every two hours of active play by default. The interval is configurable in **Settings → Realm**. Reopening the auction house, zoning or restarting the game does not refresh the market.

List your own items using the normal auction interface. At each scheduled refresh, active auctions are evaluated against the market value:

- Asking at or below the determined market value guarantees a sale at that evaluation.
- Asking above market value reduces the probability of a sale as the price increases.
- Unsold auctions remain available until another evaluation or expiration.
- Successful sales and expired-item returns use the normal mail system.

Items genuinely crafted through professions receive a randomized 10–20% market valuation bonus during sale evaluation. This does not increase vendor prices or guarantee a sale at any arbitrary markup. Gathered, looted and purchased goods do not receive the crafting bonus.

Market stock, purchases and refresh timing persist across saves. Time spent outside the game does not advance the market.

## Customize your realm

Open **Settings → Realm** to adjust offline gameplay rules. Available options include:

| Category | Options |
|---|---|
| Progression | Kill, quest and exploration XP; rested XP; group XP |
| Loot | Item and money drops, loot groups |
| World | Creature respawn time, guard assistance, critter behaviour |
| Combat | Durability, resurrection sickness, item set bonuses |
| Companions | Pets, crowd control, Casual/Hardcore recruitment |
| Economy | Generated auction market, refresh interval |
| Raids | Molten Core rune requirements, raid lockouts |
| Time and events | Day/night cycle length, holidays |

Beneficial XP, rested XP and drop multipliers are capped at 2×. The day/night cycle defaults to two real hours; holidays follow the console's calendar when enabled.

## Import an online character

While connected to a compatible online server, type `/export` in chat. The exported character becomes available on the offline character screen with its appearance, level, equipment, bags, spells, skills, reputation, quest log and action bar.

Completed quest history, bound hearthstone and discovered flight paths are not available to the client for export and start fresh. Offline progression is local; this is not a way to transfer modified characters back to an online server.

## Saves and development status

Offline progression is stored locally. Back up `ux0:data/wowvita/saves/` before updating or replacing data — it holds the offline saves, hotbar layouts and settings in one folder.

This guide describes features present in the current source, not a promise that every feature has passed physical Vita testing. Named quest-companion recruitment, simulated independent players roaming the world, and expanded mercenary dialogue are not advertised as available features. They remain separate development work.

For installation, controls and reporting problems, return to the [main README](../README.md).
