# Pseudoplayers: first city build

Pseudoplayers are transient, generated player-like actors. They are not saved characters, companions, merchants, quest givers, or members of the player's group.

## Provisional settlement defaults

The first build uses the pack's tavern triggers as settlement anchors. A nearby cluster of creature spawns estimates settlement size:

- Fewer than 18 nearby spawns: 4 travelers
- 18–49 nearby spawns: 8 travelers
- 50 or more: 12 travelers
- Friendly faction capitals: 16 ambient travelers
- Hostile cities, including enemy capitals: one balanced group of 8–10 combatants

These are explicitly provisional population values for tuning. A traveler group is regenerated when the player leaves the anchor area and returns. Pseudoplayers clear when the player is more than 220 yards from every same-map tavern anchor. Travelers wander between real merchant spawn points and the inn, pause facing merchants with a talk gesture, and periodically gather with a small cohort. Rare short SAY bubbles accompany some stops; they make no purchases and do not open vendor interactions.

For non-capital towns, the faction of nearby quest and gossip NPC spawns determines whether the settlement is hostile. The eight capital zones use their known faction. A pseudoplayer's side follows the settlement owner.

## Hostile settlement actors

Hostile-city groups use eight to ten actors, with a tank and healer role when available. True enemy capitals generate levels 55–60; other towns use the AreaTable level, falling back to the player's level when the area has no recommendation. Hostile actors detect the player and hired allies within 48 yards when line of sight is clear, focus targets already engaged by their group, and use their generated class spells, talent plan, and gear when the spell data is available. They do not use consumables. Non-tank, non-warrior actors retreat below 20% health.

Friendly travelers do not respond to player interaction or join combat. Their merchant visits and conversations are visual simulations only; they do not change vendor inventory or the economy.

## Current scope and follow-up

This first slice covers settlement facades and hostile city groups. Dynamic wilderness encounters, encounter-rate tuning, and normal XP rewards for defeating pseudoplayers remain follow-up work. The current spell rotation is deliberately bounded and does not reproduce every class utility or full PvP behavior.
