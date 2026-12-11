#pragma once

#include <cstdint>

namespace w3n {
namespace offline {

enum class MercenaryLine : uint8_t {
    HireAccepted,
    CommandAffirmative,
    CombatEnter,
    CombatElite,
    CombatBoss,
    CombatDefeat,
    CombatSelfKill,
    CombatPlayerKill,
    AbilityHeal,
    NewZone,
    MajorCity,
    InnEntered,
    QuestComplete,
};

// Race order is the client race ID order used by the eight playable races.
inline bool hasGenericCompanionVoice(uint8_t race) { return race >= 1 && race <= 8; }

inline const char* mercenaryLine(MercenaryLine event, uint8_t race) {
    // Oddball/custom races have their own identity; never silently give them Human lines.
    if (!hasGenericCompanionVoice(race)) return nullptr;
    const unsigned r = race - 1;
    static const char* const lines[][8] = {
        {"Payment's good. Lead the way.", "My strength is yours for the price we agreed.", "You've hired the right one.",
         "I will honor our agreement.", "You've purchased my time. Use it wisely.", "I will stand at your side.",
         "Excellent! Where are we going?", "Coin first. Trouble after. Let's go."},
        {"Understood.", "It will be done.", "Aye.", "As you wish.", "Very well.", "I hear you.", "Right away!", "Got it."},
        {"Right, weapons out.", "Face me!", "Here they come!", "Steel and spell, ready.", "Ah, something to do.", "Stand firm.",
         "Bit late for negotiations.", "Time to earn our coin."},
        {"That one looks more dangerous than the others.", "Save your strength for this one.", "That's a hefty brute. Mind its reach.", "Do not underestimate this one.", "I doubt it'll fall as easily as the rest.", "This will take patience.", "Oh, that's a rather alarming specimen.", "Keep an eye on that one."},
        {"So this is what we've come for.", "Now we fight in earnest.", "Let's see what all the fuss was about.", "Be ready for anything.", "How impressive. Let's spoil it.", "Watch its every movement.", "All right. The big one.", "This one thinks it rules the place."},
        {"One less to trouble us.", "Broken.", "Down it goes.", "It will trouble us no longer.", "A pity it didn't run.",
         "Its struggle is ended.", "Well, that worked.", "There, that's dealt with."},
        {"Got them.", "I have struck the killing blow!", "That's mine.", "My work is done.", "Stay down this time.",
         "I have brought it down.", "And finished.", "I got that one."},
        {"Nicely done.", "You fight well.", "Ha! Good hit.", "A fine strike.", "Efficient. I approve.", "A worthy blow.",
         "Oh, neatly handled!", "You've got a good hand for this."},
        {"Hold still a moment.", "You are not done fighting yet.", "Let me see to that.", "Let me ease your wounds.",
         "I can put that right.", "Be still; let your strength return.", "Just a little mending.", "Give me a moment to patch you up."},
        {"Let's get our bearings before we go too far.", "I wonder what lives here.", "New ground. Keep an eye out for a good road.",
         "A different land. We should learn its ways.", "Somewhere else to get killed, then.", "We have much to learn of this place.",
         "I ought to make a proper map of this.", "New country. Wonder what's good to eat here."},
        {"It's good to see the streets busy.", "Plenty of people here. Keep moving.", "Look at the crowds! Best not lose each other.", "So much stone and so many voices.", "Everywhere you turn, someone wants your money.", "There is not much sky between these buildings.", "Look at all those shops!", "Stay close. Easy to lose somebody in a place like this."},
        {"A roof and a dry bed. What more could I ask?", "A place to eat and sharpen my blade.", "Smells like supper. Now we're talking.", "A quiet corner would suit me well.", "I'm told the food here is edible.", "I welcome the chance to sit a while.", "I hope they have a chair my feet can reach.", "Let's see what they're serving."},
        {"That should settle the matter.", "We have done what we came to do.", "There, that's another job done.", "Our task is fulfilled.", "At last. One obligation fewer.", "Our labor has borne fruit.", "Another successful undertaking!", "Done and done. What's next?"},
    };
    return lines[static_cast<unsigned>(event)][r];
}

}  // namespace offline
}  // namespace w3n

