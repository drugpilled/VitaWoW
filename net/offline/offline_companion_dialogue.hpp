#pragma once
#include <cstdint>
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
        {{"I'm nearly out of mana.", "My power is nearly spent.", "Can't keep this up much longer.", "My magic wanes. I need a moment.", "I'm running dry.", "My strength must be replenished.", "My reserves are just about spent.", "Not much magic left in me."}},
        {{"There you go!", "Make them regret it!", "Get after them!", "Go, my companion.", "Go on, then. Do your worst.", "Fight beside me.", "Right on cue!", "Go get them."}},
        {{"Damn it.", "You served well.", "Ah, poor thing.", "You fought bravely.", "Hmph. That was unfortunate.", "Rest now.", "Oh no!", "Ah, blasted luck."}},
        {{"That's enough for now.", "Your task is done.", "Away with you for a bit.", "Go now, in peace.", "Begone, for now.", "You have earned your rest.", "You're off duty.", "Off you go."}},
        {{"Understood.", "It will be done.", "Aye.", "As you wish.", "Very well.", "I hear you.", "Right away!", "Got it."}, {"On it.", "As you command.", "Right you are.", "It shall be done.", "If you insist.", "I shall do so.", "Certainly!", "Right away."}, {"Consider it done.", "I shall see it done.", "Aye, on my way.", "I understand.", "As requested.", "Your words are heard.", "Already on it!", "Leave it to me."}, {"Very well.", "My strength is yours.", "Leave it with me.", "Very well, friend.", "Naturally.", "As you ask.", "Consider it handled.", "I hear you."}, {"I'll see to it.", "So be it.", "Can do.", "I shall attend to it.", "I'll attend to it.", "I will see to it.", "Not a problem!", "Sure thing."}},
        {{"Payment's good. Lead the way.", "My strength is yours for the price we agreed.", "You've hired the right one.", "I will honor our agreement.", "You've purchased my time. Use it wisely.", "I will stand at your side.", "Excellent! Where are we going?", "Coin first, trouble after. Let's go."}},
        {{"Let's get our bearings before we go too far.", "I wonder what lives here.", "New ground. Keep an eye out for a good road.", "A different land. We should learn its ways.", "Somewhere else to get killed, then.", "We have much to learn of this place.", "I ought to make a proper map of this.", "New country. Wonder what's good to eat here."}},
        {{"It's good to see the streets busy.", "Plenty of people here. Keep moving.", "Look at the crowds! Best not lose each other.", "So much stone and so many voices.", "Everywhere you turn, someone wants your money.", "There is not much sky between these buildings.", "Look at all those shops!", "Stay close. Easy to lose somebody in a place like this."}},
        {{"At least there's somewhere to ask directions.", "See whether they have need of anything.", "Small place. Might know a good smith here.", "Few dwellings, but a welcome sight.", "How quaint. Everyone will know we've arrived.", "A modest shelter is better than none.", "I wonder if they have supplies.", "Bet the folk here know all the local gossip."}},
        {{"A roof and a dry bed. What more could I ask?", "A place to eat and sharpen my blade.", "Smells like supper. Now we're talking.", "A quiet corner would suit me well.", "I'm told the food here is edible.", "I welcome the chance to sit a while.", "I hope they have a chair my feet can reach.", "Let's see what they're serving."}},
        {{"Much of a people can be learned from their capital.", "You can see the strength of its people in these halls.", "They've put generations of work into this place.", "The heart of a people lies here.", "They certainly want visitors to be impressed.", "A place that carries the memory of its people.", "Imagine how much planning went into all of this!", "This is where all the important folk gather, eh?"}},
        {{"Good to see another face from home.", "Strength to you, orc.", "Ho there, kinsfolk!", "Greetings, kin of the kaldorei.", "Another of the Forsaken. Good.", "Walk with the Earth Mother, kin.", "Ah, another gnome! Splendid.", "Always good to see another troll out here."}},
        {{"Horde. Keep your eyes open.", "Alliance. Stay alert.", "Horde ahead. Watch your flank.", "The Horde approaches. Be vigilant.", "Alliance scum. Don't turn your back on them.", "Alliance ahead. We must be ready.", "Oh, wonderful. Horde company.", "Alliance over there. Watch them."}},
        {{"Watch those creatures. They look ready to charge.", "There is prey ahead, and it has seen us.", "Keep your distance till we're ready.", "Let us not disturb them needlessly.", "Charming fauna. Really.", "Give them space unless we mean to fight.", "Those don't look like the friendly sort.", "These beasts don't want company."}},
        {{"Looks like there's more beyond that entrance.", "Something has made its lair here.", "Wonder how far down that goes.", "There is darkness within. Be wary.", "Well. That looks invitingly dreadful.", "Many paths lead beneath the earth. Be careful.", "Oh, an entrance! I wonder what's behind it.", "You reckon there's something worth taking inside?"}},
        {{"Keep together; we don't know the way out yet.", "No wandering. We move together.", "Mind the corners. No use getting split up.", "Stay within sight of one another.", "Try not to leave any of us down here.", "Our safety lies in staying together.", "Everyone accounted for? Excellent.", "Stick close. This place could get ugly."}},
        {{"That'll make a good point of reference.", "Remember this place. We may need it again.", "I'll remember this spot.", "Take note of this place as we pass.", "At least it stands out amid all the scenery.", "A place such as this helps guide the traveler.", "Oh, that's worth marking on the map.", "Hard to miss that on the way back."}},
        {{"Now there's something you don't see every day.", "I have not seen its like often.", "Well, that's a rare sight!", "Hold. Look at that creature.", "An oddity. I wonder what it's worth.", "Let us take care. Such creatures are uncommon.", "Wait! That one's rather unusual.", "Look at that! Fine specimen, that one."}},
        {{"That should settle the matter.", "We have done what we came to do.", "There, that's another job done.", "Our task is fulfilled.", "At last. One obligation fewer.", "Our labor has borne fruit.", "Another successful undertaking!", "Done and done. What's next?"}},
        {{"I think the cold has got right through my boots.", "The snow will hide tracks. Watch where we tread.", "Ah, snow on the peaks. That's as it should be.", "Even the air here has the stillness of winter.", "For once, being cold scarcely bothers me.", "Life is stubborn to take root in such a place.", "Remind me to fit better insulation into these gloves.", "Nobody told me to bring another coat."}},
        {{"Dust everywhere. How do they keep water out here?", "Hard country breeds hard people.", "This rock looks as though it'd break a poor pickaxe.", "What little shade this land offers is precious.", "I can taste the dust. I wish I couldn't.", "There is strength in the life that endures this heat.", "The thermal expansion on my gear is dreadful here.", "Hot enough to fry something right on a stone."}},
        {{"It's hard to imagine these fields before the ruin.", "Something foul has taken root in this soil.", "Not a healthy-looking bit of woodland, is it?", "The land bears terrible wounds.", "It's the smell of home, such as it is.", "I hope that in time this earth may heal.", "I don't like the look of those trees one bit.", "Even the birds sound wrong here."}},
        {{"These trees make our forests look like gardens.", "In these woods even the trees seem to watch us.", "Wouldn't fancy felling a tree that size.", "Walk softly. The woods have long memories.", "A rather ostentatious amount of foliage.", "Old forests ought to be treated with respect.", "The canopy must be hundreds of feet above us!", "Feels like something's looking down at us from the branches."}},
        {{"Murlocs. Watch the shallows; there's rarely just one.", "Cut them off before the others come.", "Slippery wee pests. Mind the ones behind you.", "Be wary near the water. They gather quickly.", "Must they all make that infernal noise?", "Best not to approach their waters lightly.", "If I never hear that noise again, it'll be too soon.", "I hate when they start calling to one another."}},
        {{"Gnolls ahead. Don't get caught among the pack.", "Break their pack and the rest will follow.", "Ugly brutes. They stink like a wet dog.", "They hunt together. Be mindful of the others.", "Somehow they smell worse alive.", "Do not let the pack surround us.", "Those claws would ruin any decent piece of machinery.", "Look out for the rest of the pack."}},
        {{"The dead ought to be resting, not shambling about.", "There is no honor in tormenting the dead. End it.", "Let's put them back in the ground.", "May their spirits find peace at last.", "Look at them. No thought of their own.", "Release them from this existence.", "I really dislike anything that keeps moving when it shouldn't.", "Keep your distance from those rotting things."}},
        {{"How does one go about fighting something like that?", "Respect its power. Do not fear it.", "Can't exactly count on common armor against that.", "The elements are not ours to command without consequence.", "No flesh to rot. How inconvenient.", "The spirits here are greatly disturbed.", "Fascinating. Rather dangerous, but fascinating.", "Don't get too close to that thing until we know what it does."}},
        {{"These woods supply half of Stormwind's timber.", "Too many human patrols for my liking.", "Fine woodland. Shame about the kobolds.", "These forests have suffered much from human settlement.", "Such pleasant countryside. I almost remember enjoying it.", "The farms sit well among these trees.", "The mills here could use some better machinery.", "Even the little rivers here have murlocs."}},
        {{"Westfall used to feed Stormwind. Look at it now.", "Stormwind cannot even protect its own farmers.", "Good farmland going to waste. Bloody shame.", "The soil is exhausted, and its people suffer with it.", "Starvation makes people remarkably desperate.", "These fields need tending, not more bloodshed.", "Those harvest machines weren't built to chase people.", "Best watch those scarecrows. Some of them move."}},
        {{"The roads were safer here before the darkness came.", "Keep a fire burning. The dead walk these woods.", "I'd not fancy spending a night in Raven Hill.", "Something has twisted the life of this forest.", "Rather reminds me of Tirisfal, only with more spiders.", "Even the living trees seem troubled here.", "How do these trees grow with so little sunlight?", "Nothing good comes out of those graveyards."}},
        {{"That's an impressive dam. Must have taken years to build.", "The dwarves have made a fortress of these mountains.", "Ah, the Loch. Now there's a proper view.", "The waters here are remarkably still.", "A great deal of effort to hold back some water.", "The Loch gives life to all these valleys.", "The Stonewrought Dam is a marvel of engineering.", "Wonder what sort of fish grow that big up here."}},
        {{"I can see why the Horde needs its caravans.", "The Crossroads keeps our people supplied across these plains.", "A long road without a decent bit of shade.", "These plains bear the scars of an ancient forest.", "All this dry grass, and not a comfortable grave in sight.", "Our hunters know the paths of these great herds.", "Keeping machinery free of dust here must be impossible.", "Keep away from the quillboar thickets."}},
        {{"I've rarely seen pastures so green.", "The tauren chose their homeland well.", "Thunder Bluff looks like a long climb.", "The tauren have preserved the beauty of these plains.", "A pleasant enough place, provided one avoids the sunlight.", "These plains are the heart of our people.", "Those lifts must carry an astonishing amount of weight.", "Good hunting here, if the tauren permit it."}},
        {{"The old roads still lead toward Gilneas.", "The Forsaken have dangerous neighbors in this forest.", "Those worgen make a poor substitute for ordinary wolves.", "The sickness of Tirisfal has spread into these woods.", "The old villages are quieter than I remember.", "There is little peace left beneath these trees.", "I'd rather not investigate what happened at Pyrewood.", "Keep an eye on the wolves. Some walk on two legs."}},
        {{"Between the pirates and the jungle, it's a wonder Booty Bay survives.", "The Gurubashi still hold much of this jungle.", "The humidity will rust a good axe overnight.", "The jungle has nearly swallowed these ancient troll ruins.", "Everything here seems determined to eat the living.", "The beasts of this jungle are magnificent, but dangerous.", "I'd love to examine the machinery down in Booty Bay.", "Those old Gurubashi stones have seen plenty of blood."}},
        {{"Good to see another of Stormwind's folk.", "I remember fighting humans. Strange to meet one without drawing steel.", "Humans have always been good trading partners.", "Humans build quickly, though they seldom consider what stood there before.", "Looking at humans sometimes brings back unpleasant memories.", "Humans could learn much from the land if they listened.", "Human-sized furniture again, I suppose.", "Humans always seem to be building another fortress."}},
        {{"I'd trust a dwarven smith with my best blade.", "Dwarven warriors are harder to move than they look.", "Ho there! For Khaz Modan!", "The dwarves possess a remarkable curiosity about the ancient world.", "Dwarves. Stubborn in life, and probably afterward.", "The mountain folk have a great respect for their ancestors.", "A dwarf! Finally, someone who understands proper stonework.", "Never underestimate a dwarf with an axe."}},
        {{"A gnome's inventions can be worth their weight in gold.", "I have seen what gnomish machines can do. Keep clear of the moving parts.", "Ah, one of our little cousins from Gnomeregan.", "Such small hands, yet capable of reshaping so much.", "I wonder whether gnomes ever tire of inventing things.", "The gnomes see possibilities where others see only stone and metal.", "Splendid! Perhaps they have news of Gnomeregan.", "Always watch what a gnome is carrying. Might explode."}},
        {{"The kaldorei remember things our histories have forgotten.", "The kaldorei have not forgotten our battles in Ashenvale.", "Wouldn't mind hearing what those elves know of the ancient ruins.", "Elune light your path, kin.", "Imagine living that long only to lose your immortality.", "The night elves share our reverence for the living world.", "Imagine having thousands of years to perfect an invention.", "The kaldorei and our people have a long, troubled history."}},
        {{"Not every orc serves the old Horde. Best remember that.", "Strength and honor, brother.", "An orc's strength is plain enough to see.", "The orcs must learn to respect the forests they now border.", "The orcs value honor. A useful quality in an ally.", "The orcs stood with us when the centaur threatened our people.", "Orcish construction favors strength over precision, I've noticed.", "The Darkspear owe Thrall and his orcs much."}},
        {{"It's strange to hear the voices of Lordaeron in the mouths of the dead.", "The Forsaken chose freedom. I can respect that.", "I'd rather not ask how a Forsaken takes their ale.", "The Forsaken have escaped the Scourge, but their suffering remains.", "Another free soul from Lordaeron. Good.", "I still hope the Forsaken will find peace in their existence.", "I have several questions about Forsaken anatomy. Perhaps another time.", "The Forsaken don't sleep much. Good folk to have on watch."}},
        {{"The tauren are far more peaceful than their size suggests.", "The tauren are steadfast allies. Their word carries weight.", "Now there's someone who could carry a proper anvil.", "The tauren understand the sacred balance of nature.", "Remarkably patient creatures, considering what they could do with those horns.", "May the Earth Mother guide you, kin.", "I should ask how they constructed the lifts at Thunder Bluff.", "The tauren are good folk to stand beside when trouble comes."}},
        {{"The Darkspear are not the same as the jungle tribes.", "The Darkspear have fought beside us since the islands.", "Trolls heal from wounds that would finish most folk.", "The Darkspear have chosen a different path from their ancient kin.", "Trolls possess an interesting talent for refusing to die.", "The Darkspear carry traditions older than many kingdoms.", "Troll regeneration is quite extraordinary, medically speaking.", "Good to see another of the Darkspear."}},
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
