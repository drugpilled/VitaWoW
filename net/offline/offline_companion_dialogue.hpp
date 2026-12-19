#pragma once
#include <cstdint>
#include <unordered_set>
namespace w3n { namespace offline {
// Verbatim text from codex/merc-party-management: docs/MERCENARY_TEMPORARY_LINES.txt.
enum class CompanionDialogue : uint8_t {
    CombatEnter,
    CombatElite,
    CombatBoss,
    CombatDefeat,
    CombatSelfKill,
    CombatPlayerKill,
    CombatEnd,
    AbilityHeal,
    AbilityLowMana,
    AbilityPetEngage,
    AbilityPetDeath,
    AbilityPetDismiss,
    CommandAffirmative,
    HireAccepted,
    WorldNewZone,
    WorldMajorCity,
    WorldSettlement,
    WorldInn,
    WorldRacialCapital,
    WorldOwnRace,
    WorldEnemyFaction,
    WorldHostileCreature,
    WorldDungeonFound,
    WorldDungeonEnter,
    WorldLandmark,
    WorldRareCreature,
    QuestComplete,
    RegionDunMorogh,
    RegionDurotar,
    RegionTirisfal,
    RegionAshenvale,
    EnemyMurloc,
    EnemyGnoll,
    EnemyUndead,
    EnemyElemental,
    RegionElwynn,
    RegionWestfall,
    RegionDuskwood,
    RegionLochModan,
    RegionBarrens,
    RegionMulgore,
    RegionSilverpine,
    RegionStranglethorn,
    RaceHuman,
    RaceDwarf,
    RaceGnome,
    RaceNightElf,
    RaceOrc,
    RaceUndead,
    RaceTauren,
    RaceTroll,
    Count
};
// Pure encounter rules shared by runtime and deterministic regression tests.
inline bool racialEncounterEligible(bool fighting, bool alreadySeen) {
    return !fighting && !alreadySeen;
}
inline bool racialEncounterSpeaks(unsigned roll, bool hasSpoken, uint32_t now, uint32_t last) {
    return roll == 0 && (!hasSpoken || uint32_t(now - last) >= 120000u);
}
// Session-local visit tracking, shared with the encounter simulation.
// Independent chatter categories; explicit commands never use this gate.
struct DialogueFrequency {
    uint32_t last[4]{};
    bool spoken[4]{};
    bool allow(unsigned category, uint32_t now) {
        if (category >= 4) return true;
        const uint32_t interval = category == 0 ? 30000u : 15000u;
        if (spoken[category] && uint32_t(now - last[category]) < interval) return false;
        spoken[category] = true;
        last[category] = now;
        return true;
    }
};
inline unsigned dialogueFrequencyCategory(CompanionDialogue event) {
    switch (event) {
        case CompanionDialogue::AbilityHeal: return 0;
        case CompanionDialogue::CombatEnter:
        case CompanionDialogue::CombatElite:
        case CompanionDialogue::EnemyMurloc:
        case CompanionDialogue::EnemyGnoll:
        case CompanionDialogue::EnemyUndead:
        case CompanionDialogue::EnemyElemental: return 1;
        case CompanionDialogue::AbilityPetEngage: return 2;
        case CompanionDialogue::CombatBoss: return 3;
        default: return 4;
    }
}
// Suppress simultaneous unsolicited remarks across the party.
struct DialoguePartyGate {
    uint32_t last = 0;
    unsigned priority = 0;
    bool spoken = false;
    bool allow(unsigned p, uint32_t now) {
        if (!p) return true;
        if (spoken && uint32_t(now - last) < 2000u && p <= priority) return false;
        spoken = true; last = now; priority = p;
        return true;
    }
};
inline unsigned dialoguePartyPriority(CompanionDialogue event) {
    if (event == CompanionDialogue::CombatBoss) return 3;
    if (dialogueFrequencyCategory(event) < 4) return 1;
    switch (event) {
        case CompanionDialogue::WorldEnemyFaction:
        case CompanionDialogue::WorldHostileCreature:
        case CompanionDialogue::WorldRareCreature:
        case CompanionDialogue::WorldSettlement:
        case CompanionDialogue::WorldLandmark:
        case CompanionDialogue::WorldDungeonFound:
        case CompanionDialogue::WorldInn:
        case CompanionDialogue::WorldNewZone:
        case CompanionDialogue::WorldMajorCity:
        case CompanionDialogue::CombatEnd:
        case CompanionDialogue::CombatDefeat:
        case CompanionDialogue::CombatSelfKill:
        case CompanionDialogue::CombatPlayerKill: return 1;
        case CompanionDialogue::WorldRacialCapital:
        case CompanionDialogue::RegionDunMorogh:
        case CompanionDialogue::RegionDurotar:
        case CompanionDialogue::RegionTirisfal:
        case CompanionDialogue::RegionAshenvale:
        case CompanionDialogue::RegionElwynn:
        case CompanionDialogue::RegionWestfall:
        case CompanionDialogue::RegionDuskwood:
        case CompanionDialogue::RegionLochModan:
        case CompanionDialogue::RegionBarrens:
        case CompanionDialogue::RegionMulgore:
        case CompanionDialogue::RegionSilverpine:
        case CompanionDialogue::RegionStranglethorn:
        case CompanionDialogue::WorldDungeonEnter: return 2;
        default: return 0;
    }
}
// FactionTemplate membership bits: Alliance=2, Horde=4 (net/factions.hpp).
inline unsigned dialogueChoiceCount(unsigned count, unsigned last) {
    return count - (count > 1 && last > 0 && last <= count ? 1u : 0u);
}
inline unsigned dialogueChoice(unsigned count, unsigned last, unsigned draw) {
    return draw + (count > 1 && last > 0 && last <= count && draw >= last - 1 ? 1u : 0u);
}
inline bool dialogueSettlement(uint32_t flags, uint32_t zoneFlags) {
    return (flags & 0x200u) && !((flags | zoneFlags) & 0x100u);
}
inline bool dialogueLandmark(uint32_t area, uint32_t zone, uint32_t parent, uint32_t flags, bool instance) {
    return area && parent && area != zone && !(flags & 0x300u) && !instance;
}
inline bool dialogueDungeonFound(bool sourceInstance, bool destinationInstance, bool available) {
    return !sourceInstance && destinationInstance && available;
}
inline bool dialogueOpposingFaction(uint32_t playerMask, uint32_t npcMask) {
    const uint32_t player = playerMask & 6u, npc = npcMask & 6u;
    return (player == 2u && npc == 4u) || (player == 4u && npc == 2u);
}
inline bool dialogueRacialCapital(uint32_t zone, uint8_t race) {
    switch (zone) {
        case 1519: return race == 1;
        case 1637: return race == 2 || race == 8;
        case 1537: return race == 3 || race == 7;
        case 1657: return race == 4;
        case 1497: return race == 5;
        case 1638: return race == 6;
        default: return false;
    }
}
struct RacialEncounterState {
    std::unordered_set<uint64_t> seen;
    uint32_t map = ~uint32_t(0), zone = ~uint32_t(0), last = 0;
    bool spoken = false;
    void visit(uint32_t m, uint32_t z) {
        if (map != m || zone != z) { seen.clear(); map = m; zone = z; }
    }
    bool encounter(uint64_t guid, bool fighting, uint8_t race = 1) {
        return race >= 1 && race <= 8 && !fighting && seen.insert(guid).second;
    }
    bool speak(unsigned roll, uint32_t now) {
        if (!racialEncounterSpeaks(roll, spoken, now, last)) return false;
        spoken = true; last = now; return true;
    }
};
inline uint8_t racialEncounterDisplayRace(uint64_t display) {
    const uint32_t bases[] = {49, 51, 53, 55, 57, 59, 1563, 1478};
    for (uint8_t i = 0; i < 8; ++i)
        if (display == bases[i] || display == bases[i] + 1) return i + 1;
    return 0;
}
constexpr unsigned kMaxDialogueVariants = 5;
inline const char* const (*companionDialoguePool(CompanionDialogue event))[8] {
    static const char* const lines[][kMaxDialogueVariants][8] = {
        {{"Right, weapons out.", "Face me!", "Here they come!", "Steel and spell, ready.", "Ah, something to do.", "Stand firm.", "Bit late for negotiations.", "Time to earn our coin."}, {"Here we go again.", "To arms!", "Axes ready!", "Stand together.", "How tiresome.", "Prepare yourselves.", "Right! Combat positions!", "Trouble coming our way."}, {"Watch yourselves.", "Show your strength!", "Come on, then!", "Be swift and watchful.", "More volunteers, I see.", "We must stand as one.", "This could get messy.", "Keep your weapons ready."}, {"Ready when you are.", "Stand your ground!", "Mind your footing!", "Our enemy approaches.", "Shall we get this over with?", "Let courage guide us.", "Oh, bother. Here we go.", "Here they come again."}, {"We've got trouble.", "Let them come!", "Let's get stuck in.", "Let none catch us unprepared.", "Here comes the unpleasant part.", "Hold your ground.", "Everyone ready?", "Time for a little fighting."}},
        {{"That one looks more dangerous than the others.", "Save your strength for this one.", "That's a hefty brute. Mind its reach.", "Do not underestimate this one.", "I doubt it'll fall as easily as the rest.", "This will take patience.", "Oh, that's a rather alarming specimen.", "Keep an eye on that one."}},
        {{"So this is what we've come for.", "Now we fight in earnest.", "Let's see what all the fuss was about.", "Be ready for anything.", "How impressive. Let's spoil it.", "Watch its every movement.", "All right. The big one.", "This one thinks it rules the place."}},
        {{"One less to trouble us.", "Broken.", "Down it goes.", "It will trouble us no longer.", "A pity it didn't run.", "Its struggle is ended.", "Well, that worked.", "There, that's dealt with."}, {"That's dealt with.", "Another falls.", "That'll teach the brute.", "Its threat has passed.", "How very final.", "Its fight is over.", "Threat eliminated.", "That one's finished."}, {"No more trouble from that one.", "Our enemy is broken.", "And stay down!", "The danger is diminished.", "Well, that's that.", "The danger has passed.", "That went rather well.", "Won't be bothering us again."}, {"Down and out.", "Weakness has its price.", "There's another gone.", "Another foe falls.", "Another corpse for the road.", "Another struggle ends.", "One problem solved.", "There goes another."}, {"Good. One fewer.", "They fall before us.", "Ha! Down at last.", "It can harm us no longer.", "It won't be complaining now.", "Let it lie in peace.", "Excellent. Moving on.", "Not so fierce now."}},
        {{"Got them.", "I have struck the killing blow!", "That's mine.", "My work is done.", "Stay down this time.", "I have brought it down.", "And finished.", "I got that one."}, {"That one's mine.", "My blow ends it!", "Ha! Got the blighter.", "My strike was true.", "Allow me to finish that.", "My strike has ended it.", "Precisely as intended!", "I got them good."}, {"Finished it.", "I claim this victory.", "A clean finish!", "It falls by my hand.", "Dead. Properly, this time.", "I have prevailed.", "Oh, excellent shot!", "That one's all mine."}, {"My blade found its mark.", "My strength prevailed.", "That's another for me.", "My aim did not fail.", "My handiwork.", "My strength was sufficient.", "I've finished that one.", "My aim was true."}, {"I've dealt with that one.", "Fall before me!", "My work's done here.", "The deed is done.", "There. Permanently inconvenienced.", "Its struggle ends by my hand.", "Quite effective, wasn't it?", "Finished that one for us."}},
        {{"Nicely done.", "You fight well.", "Ha! Good hit.", "A fine strike.", "Efficient. I approve.", "A worthy blow.", "Oh, neatly handled!", "You've got a good hand for this."}, {"Good work.", "A strong blow!", "Fine bit of fighting!", "Your strike was true.", "Rather effective.", "Your courage serves us well.", "Excellent execution!", "Good fighting, friend."}, {"That's how it's done.", "You bring honor to this fight.", "That's a proper hit!", "You fought with skill.", "You have a talent for this.", "A skillful strike.", "Very neatly done.", "You got that one proper."}, {"Well struck.", "Well fought!", "Nicely finished.", "Well done, friend.", "Delightfully decisive.", "You have fought well.", "Remarkably effective!", "Fine work there."}, {"You've got the better of them.", "Your enemy falls before you.", "Ha! You've done it.", "Your strength serves us well.", "I couldn't have done much better.", "Your strength has prevailed.", "Good technique!", "That's a strike worth seeing."}},
        {{"Looks clear. Take a breath.", "Keep your guard until we're clear.", "Right, anyone still standing over there?", "Listen. All is still.", "Silence at last.", "We may rest a moment.", "No more incoming? Good.", "That's the last of them, then."}, {"We're clear for now.", "The battle is won.", "That's quietened things down.", "The danger has passed.", "Peace and quiet. How unusual.", "Let us gather our strength.", "No further threats detected.", "Looks quiet now."}, {"Check your equipment.", "Gather your strength.", "Right, check your wounds.", "Gather yourselves.", "Nothing left to kill, apparently.", "The fighting has ceased.", "Well, we survived that.", "Everyone still with us?"}, {"Everyone all right?", "Remain ready for the next fight.", "Time to catch our wind.", "We may lower our weapons.", "Well, that was invigorating.", "We have earned a moment of peace.", "Everyone still in one piece?", "Time to rest those arms."}},
        {{"Hold still a moment.", "You are not done fighting yet.", "Let me see to that.", "Let me ease your wounds.", "I can put that right.", "Be still; let your strength return.", "Just a little mending.", "Give me a moment to patch you up."}, {"Let me tend those wounds.", "Gather your strength.", "Hold still, will you?", "May your pain be eased.", "Let's keep you among the living.", "May your strength return.", "A little restorative magic!", "Let me fix you up."}, {"This should help.", "Rise and fight again.", "Let's patch that up.", "Let your wounds mend.", "That looks rather painful.", "Let the pain pass.", "Let's repair some of that damage.", "A little healing coming your way."}, {"You'll be fighting again shortly.", "Your battle is not yet over.", "A bit of healing for you.", "May strength return to you.", "A little less bloodshed, perhaps.", "Your wounds shall mend.", "That should improve things.", "You'll be standing strong again."}},
        {{"I'm nearly out of mana.", "My power is nearly spent.", "Can't keep this up much longer.", "My magic wanes. I need a moment.", "I'm running dry.", "My strength must be replenished.", "My reserves are just about spent.", "Not much magic left in me."}, {"I haven't much magic left.", "My magic is nearly exhausted.", "Nearly spent, I am.", "My power is fading.", "Even my magic has its limits.", "My reserves grow thin.", "My magical reserves are dangerously low.", "Running short on magic."}, {"I'll need to replenish my mana.", "I need time to recover my power.", "Running short on magic here.", "I must restore my magical strength.", "I'm nearly spent.", "I must renew my strength.", "I need to replenish my reserves.", "Need a little time to get my power back."}},
        {{"There you go!", "Make them regret it!", "Get after them!", "Go, my companion.", "Go on, then. Do your worst.", "Fight beside me.", "Right on cue!", "Go get them."}, {"Get them, friend!", "Show your fury!", "That's the spirit!", "With me, faithful one.", "Make yourself useful.", "Stand beside me, companion.", "Excellent! Engage!", "Get after them!"}, {"At my side!", "Tear into them!", "Show them your teeth!", "Strike true, my friend.", "Try not to get killed.", "Fight with courage.", "That's my little helper!", "Give them something to worry about."}},
        {{"Damn it.", "You served well.", "Ah, poor thing.", "You fought bravely.", "Hmph. That was unfortunate.", "Rest now.", "Oh no!", "Ah, blasted luck."}},
        {{"That's enough for now.", "Your task is done.", "Away with you for a bit.", "Go now, in peace.", "Begone, for now.", "You have earned your rest.", "You're off duty.", "Off you go."}},
        {{"Understood.", "It will be done.", "Aye.", "As you wish.", "Very well.", "I hear you.", "Right away!", "Got it."}, {"On it.", "As you command.", "Right you are.", "It shall be done.", "If you insist.", "I shall do so.", "Certainly!", "Right away."}, {"Consider it done.", "I shall see it done.", "Aye, on my way.", "I understand.", "As requested.", "Your words are heard.", "Already on it!", "Leave it to me."}, {"Very well.", "My strength is yours.", "Leave it with me.", "Very well, friend.", "Naturally.", "As you ask.", "Consider it handled.", "I hear you."}, {"I'll see to it.", "So be it.", "Can do.", "I shall attend to it.", "I'll attend to it.", "I will see to it.", "Not a problem!", "Sure thing."}},
        {{"Payment's good. Lead the way.", "My strength is yours for the price we agreed.", "You've hired the right one.", "I will honor our agreement.", "You've purchased my time. Use it wisely.", "I will stand at your side.", "Excellent! Where are we going?", "Coin first, trouble after. Let's go."}},
        {{"Let's get our bearings before we go too far.", "I wonder what lives here.", "New ground. Keep an eye out for a good road.", "A different land. We should learn its ways.", "Somewhere else to get killed, then.", "We have much to learn of this place.", "I ought to make a proper map of this.", "New country. Wonder what's good to eat here."}},
        {{"It's good to see the streets busy.", "Plenty of people here. Keep moving.", "Look at the crowds! Best not lose each other.", "So much stone and so many voices.", "Everywhere you turn, someone wants your money.", "There is not much sky between these buildings.", "Look at all those shops!", "Stay close. Easy to lose somebody in a place like this."}, {"We should find whatever we need among these merchants.", "A strong city must have strong defenders.", "Plenty of work for the smiths in a place this size.", "Such a gathering of people changes the land around it.", "All these people, and scarcely a moment's peace.", "So many lives gathered within a single place.", "Think of all the goods moving through these streets!", "Mind your coin purse in these crowds."}},
        {{"At least there's somewhere to ask directions.", "See whether they have need of anything.", "Small place. Might know a good smith here.", "Few dwellings, but a welcome sight.", "How quaint. Everyone will know we've arrived.", "A modest shelter is better than none.", "I wonder if they have supplies.", "Bet the folk here know all the local gossip."}, {"Let's see whether the locals need anything.", "Find out who leads this settlement.", "Wonder if there's a decent forge about.", "Let us respect the peace of this place.", "Not much of a place, is it?", "Let us greet these people peacefully.", "Perhaps someone here sells spare parts.", "Let's see what the locals are selling."}, {"Might be worth replenishing our supplies here.", "We should see what supplies they have.", "A welcome sight after all that walking.", "Perhaps its inhabitants can guide us.", "I wonder what passes for entertainment here.", "Every settlement has something to teach a traveler.", "Small settlements can have surprisingly good merchants.", "Good place to find out what's happening nearby."}},
        {{"A roof and a dry bed. What more could I ask?", "A place to eat and sharpen my blade.", "Smells like supper. Now we're talking.", "A quiet corner would suit me well.", "I'm told the food here is edible.", "I welcome the chance to sit a while.", "I hope they have a chair my feet can reach.", "Let's see what they're serving."}, {"A proper meal would be welcome.", "Even a warrior needs shelter.", "Wonder what's on tap.", "A little shelter from the road is welcome.", "I suppose the living need their comforts.", "A warm hearth brings travelers together.", "I could use a table to sort my equipment.", "Wonder what's cooking in there."}, {"Let's see what the innkeeper has to offer.", "We can replenish our provisions here.", "A good fire and a sturdy chair. Lovely.", "Let us enjoy the warmth while we can.", "Hopefully nobody objects to my presence.", "Let us rest our weary feet.", "Hopefully the beds aren't all human-sized.", "Good place to get out of the weather."}},
        {{"Much of a people can be learned from their capital.", "You can see the strength of its people in these halls.", "They've put generations of work into this place.", "The heart of a people lies here.", "They certainly want visitors to be impressed.", "A place that carries the memory of its people.", "Imagine how much planning went into all of this!", "This is where all the important folk gather, eh?"}},
        {{"Good to see another face from home.", "Strength to you, orc.", "Ho there, kinsfolk!", "Greetings, kin of the kaldorei.", "Another of the Forsaken. Good.", "Walk with the Earth Mother, kin.", "Ah, another gnome! Splendid.", "Always good to see another troll out here."}},
        {{"Horde. Keep your eyes open.", "Alliance. Stay alert.", "Horde ahead. Watch your flank.", "The Horde approaches. Be vigilant.", "Alliance scum. Don't turn your back on them.", "Alliance ahead. We must be ready.", "Oh, wonderful. Horde company.", "Alliance over there. Watch them."}},
        {{"Watch those creatures. They look ready to charge.", "There is prey ahead, and it has seen us.", "Keep your distance till we're ready.", "Let us not disturb them needlessly.", "Charming fauna. Really.", "Give them space unless we mean to fight.", "Those don't look like the friendly sort.", "These beasts don't want company."}, {"Best keep our distance until we're ready.", "Do not let them catch us unprepared.", "Careful. We might draw the whole lot.", "Give these creatures a wide berth.", "They look unpleasantly eager.", "Let us pass without bloodshed if we can.", "I doubt they're interested in a peaceful exchange.", "Those beasts look hungry."}, {"Those creatures look territorial.", "Choose your prey carefully.", "Keep your weapons handy around these beasts.", "They defend their territory. Be mindful.", "I'd rather not discover what they eat.", "These creatures are warning us away.", "We should avoid provoking more than one at a time.", "Watch where you're walking around them."}},
        {{"Looks like there's more beyond that entrance.", "Something has made its lair here.", "Wonder how far down that goes.", "There is darkness within. Be wary.", "Well. That looks invitingly dreadful.", "Many paths lead beneath the earth. Be careful.", "Oh, an entrance! I wonder what's behind it.", "You reckon there's something worth taking inside?"}},
        {{"Keep together; we don't know the way out yet.", "No wandering. We move together.", "Mind the corners. No use getting split up.", "Stay within sight of one another.", "Try not to leave any of us down here.", "Our safety lies in staying together.", "Everyone accounted for? Excellent.", "Stick close. This place could get ugly."}},
        {{"That'll make a good point of reference.", "Remember this place. We may need it again.", "I'll remember this spot.", "Take note of this place as we pass.", "At least it stands out amid all the scenery.", "A place such as this helps guide the traveler.", "Oh, that's worth marking on the map.", "Hard to miss that on the way back."}},
        {{"Now there's something you don't see every day.", "I have not seen its like often.", "Well, that's a rare sight!", "Hold. Look at that creature.", "An oddity. I wonder what it's worth.", "Let us take care. Such creatures are uncommon.", "Wait! That one's rather unusual.", "Look at that! Fine specimen, that one."}},
        {{"That should settle the matter.", "We have done what we came to do.", "There, that's another job done.", "Our task is fulfilled.", "At last. One obligation fewer.", "Our labor has borne fruit.", "Another successful undertaking!", "Done and done. What's next?"}, {"That's our business finished.", "We have honored our task.", "Another job off the books.", "Our promise is fulfilled.", "One fewer errand to endure.", "Our efforts have borne fruit.", "Objective accomplished!", "That's another job finished."}, {"We've kept our word.", "Our work here is finished.", "Good day's work, that.", "We have accomplished our purpose.", "Another satisfied employer, presumably.", "We have fulfilled our duty.", "That worked out rather nicely.", "We've done what we promised."}},
        {{"I think the cold has got right through my boots.", "The snow will hide tracks. Watch where we tread.", "Ah, snow on the peaks. That's as it should be.", "Even the air here has the stillness of winter.", "For once, being cold scarcely bothers me.", "Life is stubborn to take root in such a place.", "Remind me to fit better insulation into these gloves.", "Nobody told me to bring another coat."}, {"I can see why the dwarves build their homes beneath the mountains.", "The dwarves know how to defend these narrow mountain passes.", "Nothing like the mountain air around Kharanos.", "Even beneath this snow, the mountain forests endure.", "At least the cold keeps the smell of decay down.", "The creatures of these mountains must endure bitter winters.", "Snow is getting into every moving part of my equipment.", "Those snowy roads make it hard to keep your footing."}},
        {{"Dust everywhere. How do they keep water out here?", "Hard country breeds hard people.", "This rock looks as though it'd break a poor pickaxe.", "What little shade this land offers is precious.", "I can taste the dust. I wish I couldn't.", "There is strength in the life that endures this heat.", "The thermal expansion on my gear is dreadful here.", "Hot enough to fry something right on a stone."}, {"Orgrimmar must depend heavily on the water from these rivers.", "Every stone of Durotar reminds us what we fought to build.", "Not much timber for building in this red country.", "The land bears the marks of heat and hardship.", "Even the earth here looks thoroughly parched.", "The beasts of Durotar have adapted well to this harsh land.", "These dry gullies would make excellent channels for irrigation.", "Good thing the sea is never too far from these dry hills."}},
        {{"It's hard to imagine these fields before the ruin.", "Something foul has taken root in this soil.", "Not a healthy-looking bit of woodland, is it?", "The land bears terrible wounds.", "It's the smell of home, such as it is.", "I hope that in time this earth may heal.", "I don't like the look of those trees one bit.", "Even the birds sound wrong here."}, {"The old farmhouses are a sad reminder of Lordaeron.", "The Forsaken have claimed a wounded land as their home.", "These ruined farms must once have supplied a great kingdom.", "The forests still bear the shadow of the Scourge.", "Some of these roads are more familiar than I'd like.", "The earth remembers the suffering that took place here.", "The contamination here appears to have affected nearly everything.", "Even the water in these glades looks sick."}},
        {{"These trees make our forests look like gardens.", "In these woods even the trees seem to watch us.", "Wouldn't fancy felling a tree that size.", "Walk softly. The woods have long memories.", "A rather ostentatious amount of foliage.", "Old forests ought to be treated with respect.", "The canopy must be hundreds of feet above us!", "Feels like something's looking down at us from the branches."}, {"These woods make the roads of Elwynn seem remarkably open.", "The kaldorei will not surrender these forests easily.", "Hard to believe there's enough sunlight beneath these branches.", "Every glade of Ashenvale carries a memory of our people.", "These ancient trees seem rather difficult to kill.", "The forests of Ashenvale deserve careful stewardship.", "The root systems here must extend for enormous distances.", "Keep your eyes on the trees. The kaldorei know these woods well."}},
        {{"Murlocs. Watch the shallows; there's rarely just one.", "Cut them off before the others come.", "Slippery wee pests. Mind the ones behind you.", "Be wary near the water. They gather quickly.", "Must they all make that infernal noise?", "Best not to approach their waters lightly.", "If I never hear that noise again, it'll be too soon.", "I hate when they start calling to one another."}, {"Watch the waterline. Their camps are rarely far apart.", "Keep them away from their huts.", "Rotten little fish-men. Always in groups.", "Their numbers make them dangerous.", "Even death would be preferable to that noise.", "Respect their numbers, however small they appear.", "I wonder how that dreadful noise travels underwater.", "One murloc means plenty more nearby."}, {"Try not to let one run back to its friends.", "They are small, but their numbers are many.", "Mind those spears coming out of the water.", "Do not let them drive us toward the water.", "I suppose they smell better underwater.", "Their waters are best crossed with caution.", "Their settlements seem remarkably difficult to clear.", "Keep clear of those little huts."}},
        {{"Gnolls ahead. Don't get caught among the pack.", "Break their pack and the rest will follow.", "Ugly brutes. They stink like a wet dog.", "They hunt together. Be mindful of the others.", "Somehow they smell worse alive.", "Do not let the pack surround us.", "Those claws would ruin any decent piece of machinery.", "Look out for the rest of the pack."}, {"Those gnolls will call for help if we let them.", "Separate them and they will fall.", "More mangy hyenas with weapons.", "The pack will defend its own. Be careful.", "An entire camp of walking fleas.", "Their hunger makes them dangerous.", "They appear to organize themselves into quite effective packs.", "Those gnolls always bring their friends."}, {"Watch the paths around their camp.", "Their pack is their strength. Break it.", "Don't let the hairy brutes get behind us.", "Watch for others concealed near their camp.", "Their manners are scarcely better than their smell.", "We must not allow their pack to encircle us.", "I'd prefer not to test the strength of those jaws.", "Watch for more coming out of the camp."}},
        {{"The dead ought to be resting, not shambling about.", "There is no honor in tormenting the dead. End it.", "Let's put them back in the ground.", "May their spirits find peace at last.", "Look at them. No thought of their own.", "Release them from this existence.", "I really dislike anything that keeps moving when it shouldn't.", "Keep your distance from those rotting things."}, {"Whatever they once were, they're beyond reasoning now.", "These dead have no will of their own.", "Mind the walking corpses. They're tougher than they look.", "Their souls deserve release from this torment.", "Mindless servants. I know their kind too well.", "The spirits should not be bound to such forms.", "Their bodies shouldn't function at all. Fascinating, in a dreadful way.", "Those dead things won't listen to reason."}, {"We should give those restless dead their peace.", "End their torment with a swift blow.", "No use asking those bones to surrender.", "Such corruption must not be allowed to spread.", "There is a difference between being dead and being free.", "May we return these poor creatures to their rest.", "I would rather not examine one up close.", "Best put those restless bones to sleep."}},
        {{"How does one go about fighting something like that?", "Respect its power. Do not fear it.", "Can't exactly count on common armor against that.", "The elements are not ours to command without consequence.", "No flesh to rot. How inconvenient.", "The spirits here are greatly disturbed.", "Fascinating. Rather dangerous, but fascinating.", "Don't get too close to that thing until we know what it does."}, {"Keep clear until we know what we're dealing with.", "The elements are powerful foes.", "Hard to crack something that hasn't got proper bones.", "The elements have taken an unsettled form.", "At least there'll be no corpse to dispose of.", "The balance of the elements is disturbed here.", "Living elemental matter. Remarkable!", "That thing's made of trouble itself."}, {"Ordinary defenses may not help against that creature.", "Do not mistake its strange form for weakness.", "I'd not trust a shield against the likes of that.", "Approach with respect, but remain prepared.", "I wonder what it considers a fatal wound.", "We must be cautious when facing such spirits.", "I suspect ordinary mechanical defenses will be inadequate.", "Don't expect ordinary armor to stop all of that."}},
        {{"These woods supply half of Stormwind's timber.", "Too many human patrols for my liking.", "Fine woodland. Shame about the kobolds.", "These forests have suffered much from human settlement.", "Such pleasant countryside. I almost remember enjoying it.", "The farms sit well among these trees.", "The mills here could use some better machinery.", "Even the little rivers here have murlocs."}, {"Goldshire has always been a welcome stop on the road to Stormwind.", "Stormwind's farms would be difficult to defend across all these woods.", "The mines around here ought to produce some decent copper.", "The woodland creatures have learned to live beside the human farms.", "The sound of the mills brings back memories of Lordaeron.", "These streams keep the surrounding farmland fertile.", "Those kobolds certainly know how to excavate a tunnel.", "Watch the ponds. The murlocs seem to claim every one."}},
        {{"Westfall used to feed Stormwind. Look at it now.", "Stormwind cannot even protect its own farmers.", "Good farmland going to waste. Bloody shame.", "The soil is exhausted, and its people suffer with it.", "Starvation makes people remarkably desperate.", "These fields need tending, not more bloodshed.", "Those harvest machines weren't built to chase people.", "Best watch those scarecrows. Some of them move."}, {"The people here deserve better than what Stormwind has given them.", "The Defias have made good use of Stormwind's neglect.", "Those old windmills could still serve a purpose with a little work.", "The winds carry the dust of fields that once flourished.", "These abandoned farms remind me of the early days of the plague.", "The land could recover if its people were given peace.", "I wonder how many of those harvest machines can be salvaged.", "Plenty of trouble hiding among those old farm buildings."}},
        {{"The roads were safer here before the darkness came.", "Keep a fire burning. The dead walk these woods.", "I'd not fancy spending a night in Raven Hill.", "Something has twisted the life of this forest.", "Rather reminds me of Tirisfal, only with more spiders.", "Even the living trees seem troubled here.", "How do these trees grow with so little sunlight?", "Nothing good comes out of those graveyards."}, {"Darkshire's watch must have a difficult time keeping these roads safe.", "The creatures here seem to hunt without fear of daylight.", "These woods could make even a dwarf afraid of the dark.", "The darkness around these ancient trees is deeply unnatural.", "How thoughtful. An entire forest suited to my complexion.", "The spirits of these woods are restless.", "I'd like to measure how much daylight actually reaches the ground here.", "Best keep away from the shadows around those old tombs."}},
        {{"That's an impressive dam. Must have taken years to build.", "The dwarves have made a fortress of these mountains.", "Ah, the Loch. Now there's a proper view.", "The waters here are remarkably still.", "A great deal of effort to hold back some water.", "The Loch gives life to all these valleys.", "The Stonewrought Dam is a marvel of engineering.", "Wonder what sort of fish grow that big up here."}, {"The road around the Loch offers a fine view of the mountains.", "These valleys give the dwarves excellent natural defenses.", "Thelsamar's a good place to find a warm meal after a day's mining.", "The mountain waters bring life to these quiet woodlands.", "Rather peaceful, if one ignores the troggs.", "The waters of the Loch sustain many creatures.", "The dam's masonry has held up remarkably well under all that pressure.", "Those troggs have made themselves at home in these hills."}},
        {{"I can see why the Horde needs its caravans.", "The Crossroads keeps our people supplied across these plains.", "A long road without a decent bit of shade.", "These plains bear the scars of an ancient forest.", "All this dry grass, and not a comfortable grave in sight.", "Our hunters know the paths of these great herds.", "Keeping machinery free of dust here must be impossible.", "Keep away from the quillboar thickets."}, {"These roads seem to stretch forever between settlements.", "These roads are the lifeblood of the Horde in Kalimdor.", "I'd give a good coin for a cold drink out on these plains.", "The great herds still thrive despite the dryness of these plains.", "The vultures here appear to be doing exceptionally well.", "The migration of the herds follows paths older than the roads.", "The distances between settlements here make supply transport quite a problem.", "Ratchet's a welcome sight after walking these dusty plains."}},
        {{"I've rarely seen pastures so green.", "The tauren chose their homeland well.", "Thunder Bluff looks like a long climb.", "The tauren have preserved the beauty of these plains.", "A pleasant enough place, provided one avoids the sunlight.", "These plains are the heart of our people.", "Those lifts must carry an astonishing amount of weight.", "Good hunting here, if the tauren permit it."}, {"The mesas around Thunder Bluff make impressive natural defenses.", "The tauren have earned the peace of these green valleys.", "Those tauren know how to make good use of hides and timber.", "The grasses of Mulgore move like water beneath the wind.", "The abundance of living things here is almost excessive.", "The winds of Mulgore carry the voices of our ancestors.", "The suspension bridges of Thunder Bluff are quite ingenious.", "Those big plains beasts could feed a whole village."}},
        {{"The old roads still lead toward Gilneas.", "The Forsaken have dangerous neighbors in this forest.", "Those worgen make a poor substitute for ordinary wolves.", "The sickness of Tirisfal has spread into these woods.", "The old villages are quieter than I remember.", "There is little peace left beneath these trees.", "I'd rather not investigate what happened at Pyrewood.", "Keep an eye on the wolves. Some walk on two legs."}, {"The ruins around Ambermill show how far Lordaeron has fallen.", "Silverpine is a hard frontier for the Forsaken to hold.", "There's no shortage of timber here, though I'd not fancy cutting it.", "The corruption has left these forests deeply unsettled.", "The road toward the Sepulcher is one I know well.", "Even the wolves of these woods seem troubled.", "The roads here could use considerable repair after all that fighting.", "Something nasty has taken hold around that old keep."}},
        {{"Between the pirates and the jungle, it's a wonder Booty Bay survives.", "The Gurubashi still hold much of this jungle.", "The humidity will rust a good axe overnight.", "The jungle has nearly swallowed these ancient troll ruins.", "Everything here seems determined to eat the living.", "The beasts of this jungle are magnificent, but dangerous.", "I'd love to examine the machinery down in Booty Bay.", "Those old Gurubashi stones have seen plenty of blood."}, {"The roads to Booty Bay are scarcely safer than the sea.", "These jungles demand a warrior's constant attention.", "There's enough wildlife here to keep a hunter busy for years.", "The old troll cities have become part of the living forest.", "The insects here are persistent, even with someone like me.", "The great cats of this jungle are patient and powerful hunters.", "The goblins have done remarkably well building a port in this jungle.", "The Gurubashi still remember when these jungles were theirs alone."}},
        {{"Good to see another of Stormwind's folk.", "I remember fighting humans. Strange to meet one without drawing steel.", "Humans have always been good trading partners.", "Humans build quickly, though they seldom consider what stood there before.", "Looking at humans sometimes brings back unpleasant memories.", "Humans could learn much from the land if they listened.", "Human-sized furniture again, I suppose.", "Humans always seem to be building another fortress."}, {"Stormwind's people have endured more than most realize.", "Humans have courage. I have seen enough battles to know that.", "Humans make fine companions, once you get past the long legs.", "The younger races have much to learn, yet humans learn quickly.", "Once, I might have known a face like that in Lordaeron.", "The humans' devotion to their homes is worthy of respect.", "Humans certainly have a talent for building things on a grand scale.", "Humans never seem short of soldiers or merchants."}},
        {{"I'd trust a dwarven smith with my best blade.", "Dwarven warriors are harder to move than they look.", "Ho there! For Khaz Modan!", "The dwarves possess a remarkable curiosity about the ancient world.", "Dwarves. Stubborn in life, and probably afterward.", "The mountain folk have a great respect for their ancestors.", "A dwarf! Finally, someone who understands proper stonework.", "Never underestimate a dwarf with an axe."}, {"The dwarves of Ironforge have stood beside us through much.", "A dwarf rarely backs away from a challenge.", "Good to see another child of the mountain.", "The dwarves search the earth for memories older than their own people.", "I imagine a dwarf's stubbornness survives even the grave.", "The dwarves understand the strength of stone.", "Dwarven craftsmanship makes an excellent foundation for gnomish improvements.", "Dwarves and their thundersticks. Always making noise."}},
        {{"A gnome's inventions can be worth their weight in gold.", "I have seen what gnomish machines can do. Keep clear of the moving parts.", "Ah, one of our little cousins from Gnomeregan.", "Such small hands, yet capable of reshaping so much.", "I wonder whether gnomes ever tire of inventing things.", "The gnomes see possibilities where others see only stone and metal.", "Splendid! Perhaps they have news of Gnomeregan.", "Always watch what a gnome is carrying. Might explode."}, {"There's usually a clever solution wherever a gnome is involved.", "Their size tells you little of what they are capable of.", "Hope they've had better news from Gnomeregan.", "The loss of Gnomeregan weighs heavily upon their people.", "Gnomes approach catastrophe with an alarming amount of enthusiasm.", "Such a small people carry a remarkable strength of spirit.", "Another gnome! We should compare notes sometime.", "Never know what a gnome might pull out of their pockets."}},
        {{"The kaldorei remember things our histories have forgotten.", "The kaldorei have not forgotten our battles in Ashenvale.", "Wouldn't mind hearing what those elves know of the ancient ruins.", "Elune light your path, kin.", "Imagine living that long only to lose your immortality.", "The night elves share our reverence for the living world.", "Imagine having thousands of years to perfect an invention.", "The kaldorei and our people have a long, troubled history."}, {"The night elves have guarded Kalimdor since before our kingdoms existed.", "The night elves are fierce defenders of their homeland.", "I wonder what those elves remember of the world's ancient mountains.", "May the stars guide another of our people.", "The kaldorei must find the passing of time rather different now.", "The kaldorei know the voices of the forest well.", "A kaldorei could spend centuries studying a single problem!", "Those night elves move through the woods without making a sound."}},
        {{"Not every orc serves the old Horde. Best remember that.", "Strength and honor, brother.", "An orc's strength is plain enough to see.", "The orcs must learn to respect the forests they now border.", "The orcs value honor. A useful quality in an ally.", "The orcs stood with us when the centaur threatened our people.", "Orcish construction favors strength over precision, I've noticed.", "The Darkspear owe Thrall and his orcs much."}, {"The orcs of Durotar seem determined to build something lasting.", "Lok'tar, friend. May your strength never fail you.", "Orcs make formidable opponents. Better to have one beside you.", "The orcs have broken old bonds, though their actions still matter.", "Orcs have fought hard for the freedom they possess.", "The friendship between our peoples was forged in difficult times.", "Orcish armor is surprisingly practical, if somewhat heavy.", "An orc's word is worth something among the Darkspear."}},
        {{"It's strange to hear the voices of Lordaeron in the mouths of the dead.", "The Forsaken chose freedom. I can respect that.", "I'd rather not ask how a Forsaken takes their ale.", "The Forsaken have escaped the Scourge, but their suffering remains.", "Another free soul from Lordaeron. Good.", "I still hope the Forsaken will find peace in their existence.", "I have several questions about Forsaken anatomy. Perhaps another time.", "The Forsaken don't sleep much. Good folk to have on watch."}, {"The Forsaken must remember a Lordaeron that many of us never knew.", "They broke the chains of the Scourge. That took strength.", "Can't imagine what it takes to crawl out of your own grave.", "The Forsaken walk a path unlike any other people.", "Another who escaped the Lich King's grasp. We endure.", "The Forsaken have suffered a great separation from the natural world.", "The Forsaken challenge nearly everything I know about living organisms.", "The Forsaken have their own ways of dealing with death."}},
        {{"The tauren are far more peaceful than their size suggests.", "The tauren are steadfast allies. Their word carries weight.", "Now there's someone who could carry a proper anvil.", "The tauren understand the sacred balance of nature.", "Remarkably patient creatures, considering what they could do with those horns.", "May the Earth Mother guide you, kin.", "I should ask how they constructed the lifts at Thunder Bluff.", "The tauren are good folk to stand beside when trouble comes."}, {"The tauren seem to carry themselves with remarkable dignity.", "A tauren's friendship is not something to take lightly.", "A tauren could swing a mining pick all day without tiring.", "The tauren remember traditions that reach deep into Kalimdor's past.", "Such gentle manners for creatures of that size.", "May the winds carry you safely, friend.", "I wonder how much weight a tauren-sized chair must support.", "Always good to have a tauren watching your back."}},
        {{"The Darkspear are not the same as the jungle tribes.", "The Darkspear have fought beside us since the islands.", "Trolls heal from wounds that would finish most folk.", "The Darkspear have chosen a different path from their ancient kin.", "Trolls possess an interesting talent for refusing to die.", "The Darkspear carry traditions older than many kingdoms.", "Troll regeneration is quite extraordinary, medically speaking.", "Good to see another of the Darkspear."}, {"The Darkspear have traveled far from their old island home.", "The Darkspear earned their place beside us.", "Those trolls know more about jungle survival than most.", "The Darkspear carry an ancient heritage into an uncertain future.", "I envy the trolls' ability to repair themselves.", "The Darkspear hold a deep connection to their ancestral spirits.", "Their ability to recover from injury deserves serious study.", "May the spirits watch over you, Darkspear."}},
    };
    static_assert(sizeof(lines)/sizeof(lines[0]) == static_cast<unsigned>(CompanionDialogue::Count), "dialogue coverage");
    const unsigned index = static_cast<unsigned>(event);
    if (index >= static_cast<unsigned>(CompanionDialogue::Count)) return nullptr;
    return lines[index];
}
inline unsigned companionDialogueVariantCount(CompanionDialogue event, uint8_t race) {
    const auto pool = companionDialoguePool(event);
    if (!pool || race < 1 || race > 8) return 0;
    unsigned n = 0;
    while (n < kMaxDialogueVariants && pool[n][race-1]) ++n;
    return n;
}
inline const char* companionDialogue(CompanionDialogue event, uint8_t race, unsigned variant = 0) {
    const auto pool = companionDialoguePool(event);
    if (!pool || race < 1 || race > 8 || variant >= kMaxDialogueVariants) return nullptr;
    return pool[variant][race-1];
}
} }
