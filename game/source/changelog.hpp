#pragma once
// Newest meaningful updates first. Add an entry here when shipping player-facing changes.
// Keep exactly five entries; CI-only rebuilds do not count.
// Entries are for players, about the player experience only, and short: what changed for
// them, e.g. "the bug which did X is gone". No internals, mechanisms, commands, file names
// or developer detail. A highly technical or developer-only change gets no entry at all.
// Every entry ends with the reconvert line: "No reconvert needed.", "Reconvert needed:
// run the update script <name>.", or "Full reconvert needed."
struct ChangelogEntry { const char* title; const char* body; };
static constexpr ChangelogEntry kChangelog[] = {
    {"More wild and dungeon scripts", "Mistress Nagmara now walks off with Rocknot after the Potion of Love quest, Annora in Uldaman stays hidden until her scorpions are dead, Jinxed Hoodoo Piles cast Will of Hakkar on anyone who comes close, Mushgog in Feralas fights with his spores, roots and thorns (and sometimes drops a Black Lotus), and the Venture Co. mobs of Mission: Possible But Not Probable answer a rogue's finishers. No reconvert needed."},
    {"Scholomance and Stratholme ghosts", "Reanimated Corpses play dead and rise again, Unstable Corpses explode, Vectus's students turn on you together, Ghost Hunting works with Egan's Blaster, and Spectral Citizens curse you with Haunting Phantoms. No reconvert needed."},
    {"More boss details", "Arlokk pulls the whole party in and her panthers leave when the fight is over, Jin'do's Banish is the real spell, Ayamiss climbs into the air instead of jumping, and the Kolkar ambushers on Cork Gizelton's caravan now fight and flee as they should. No reconvert needed."},
    {"Naxxramas trash and doors", "In Naxxramas the Loatheb maggots only notice you up close and the Diseased ones carry Retching Plague, Kel'Thuzad's Shadow Fissures explode, the Spirit of Naxxramas opens a portal, plague slimes change colour and call for help, Dark Touched Warriors run to a Skeletal Steed when hurt, and Anub'Rekhan greets whoever opens his door. Omarion teaches the Argent Dawn crafts to Revered and Exalted crafters, and Qiraji Mindslayers in Ahn'Qiraj cast their spells. No reconvert needed."},
    {"Quest helpers and toys", "Beached sea creatures hand over their item, the Thousand Needles panther cage frees its panther, Screecher Spirits, Henze and Narm Faulk, Yenniku, Threshwackonator, the Foulweald mound, the Hillsbrad rug and Felwood plants now act as in the original. The Eastern Plaguelands caravan turns on you together, Smokey's explosives work, and target dummies, land mines, bomb dispensers and the battle chicken behave properly. No reconvert needed."},
};
static_assert(sizeof(kChangelog)/sizeof(kChangelog[0]) == 5, "Keep the five latest updates");
