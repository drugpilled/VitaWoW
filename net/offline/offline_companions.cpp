// offline_companions.cpp — WoWVita step 8: hired companions as whole characters.
//
// Microbot WoW's companions (playerbots) are real characters of their class: they know every rank their trainers teach
// at their level, spend talent points for their spec as they level, wear gear for their level (and better items the
// player trades them), and fight with the same spells, stats and attack table as the player. Here:
//   - buildCompanion: the spell book (playercreateinfo spells, class trainers' spells up to the level with their rank
//     chains, the spec's talents), gear, then the whole-spell engine's passives and stats
//   - companionTalentPlan: a standard build per spec (talent names, the client's talents.txt; any talent of the main
//     tree when the plan runs out)
//   - companionAutoGear: the best item per slot among the pack's obtainable items (loot, quest rewards, vendors) the
//     class can wear at its level, scored for its role; a better item the player gave stays until something better
//   - companionGive: a traded item goes on (vMaNGOS CanUseItem rules for the class: armor, weapons, level)
#include <algorithm>
#include <cmath>
#include <cctype>
#include <cstring>
#include <unordered_set>

#include "offline_core.hpp"
#include "offline_options.hpp"


namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kAttrPassive = 0x40;
inline float frand01(Rng& r) { return (float)r.below(1000000) / 1000000.0f; }

// remainders 24 (I6): Player::CanEquipUniqueItem for a companion - a unique-equipped item
// (ITEM_FLAG_UNIQUE_EQUIPPED) already worn in another slot cannot go on a second time; the
// destination slot itself is excepted, so swapping the worn copy still works. The generated
// kit (companionPickGear) never picks the same entry twice, but applying it over gear the
// player gave, and companionGive itself, could still double a unique ring/trinket/weapon.
bool uniqueEquippedWornElsewhere(const WorldData& data, const CharacterProfile& p, uint32_t entry, int exceptSlot) {
    const ItemStats* is = data.itemStat(entry);
    if (!is || !(is->flags & 0x80000u)) return false;
    for (int s = 0; s < 19; ++s)
        if (s != exceptSlot && p.equipment[(size_t)s] == entry) return true;
    return false;
}

// ---- talent builds by spec (Microbot's specs, see offline_data.cpp kitOf): talents by name, most wanted first
struct Plan { uint8_t cls; const char* spec; int role; const char* talents; };   // role -1: any
const Plan kPlans[] = {
    {1, "protection", -1, "Shield Specialization|Toughness|Anticipation|Defiance|Last Stand|Improved Revenge|Improved Sunder Armor|"
                          "Improved Taunt|Improved Shield Block|Concussion Blow|One-Handed Weapon Specialization|Shield Slam|"
                          "Improved Shield Wall|Iron Will|Improved Bloodrage|Improved Shield Bash|Improved Disarm|Deflection|"
                          "Tactical Mastery|Improved Heroic Strike"},
    {1, "arms", -1, "Improved Heroic Strike|Deflection|Tactical Mastery|Improved Rend|Improved Charge|Improved Overpower|"
                    "Anger Management|Deep Wounds|Two-Handed Weapon Specialization|Impale|Sweeping Strikes|Axe Specialization|"
                    "Sword Specialization|Mace Specialization|Polearm Specialization|Mortal Strike|Improved Hamstring|"
                    "Improved Thunder Clap|Cruelty|Unbridled Wrath|Booming Voice|Improved Battle Shout"},
    {1, "fury", -1, "Cruelty|Unbridled Wrath|Booming Voice|Improved Battle Shout|Piercing Howl|Blood Craze|Enrage|"
                    "Dual Wield Specialization|Improved Execute|Death Wish|Flurry|Improved Berserker Rage|Bloodthirst|"
                    "Improved Cleave|Improved Heroic Strike|Tactical Mastery|Deflection|Improved Rend|Anger Management|"
                    "Deep Wounds|Impale"},
    {2, "might", 0, "Redoubt|Toughness|Improved Devotion Aura|Shield Specialization|Precision|Blessing of Kings|"
                    "Improved Righteous Fury|Reckoning|One-Handed Weapon Specialization|Holy Shield|Blessing of Sanctuary|"
                    "Improved Hammer of Justice|Guardian's Favor|Divine Strength|Divine Intellect|Spiritual Focus|Consecration"},
    {2, "might", -1, "Benediction|Improved Judgement|Improved Seal of the Crusader|Deflection|Conviction|Seal of Command|"
                     "Pursuit of Justice|Two-Handed Weapon Specialization|Sanctity Aura|Vengeance|Vindication|Eye for an Eye|"
                     "Improved Retribution Aura|Repentance|Divine Strength|Divine Intellect|Improved Devotion Aura|Precision"},
    {2, "magic", -1, "Divine Intellect|Spiritual Focus|Healing Light|Consecration|Illumination|Improved Lay on Hands|"
                     "Divine Favor|Lasting Judgement|Holy Power|Improved Blessing of Wisdom|Holy Shock|Unyielding Faith|"
                     "Divine Strength|Improved Devotion Aura|Redoubt|Toughness|Blessing of Kings|Guardian's Favor"},
    {3, "marksmanship", -1, "Lethal Shots|Improved Concussive Shot|Efficiency|Improved Hunter's Mark|Aimed Shot|"
                            "Improved Arcane Shot|Mortal Shots|Hawk Eye|Improved Serpent Sting|Scatter Shot|Barrage|"
                            "Ranged Weapon Specialization|Trueshot Aura|Improved Stings|Improved Aspect of the Hawk|"
                            "Endurance Training|Thick Hide"},
    {3, "beastmastery", -1, "Improved Aspect of the Hawk|Endurance Training|Thick Hide|Improved Revive Pet|Pathfinding|"
                            "Unleashed Fury|Improved Mend Pet|Ferocity|Spirit Bond|Intimidation|Bestial Discipline|Frenzy|"
                            "Bestial Wrath|Lethal Shots|Efficiency|Aimed Shot|Improved Hunter's Mark"},
    {4, "combat", -1, "Improved Sinister Strike|Lightning Reflexes|Precision|Deflection|Sword Specialization|Riposte|"
                      "Dual Wield Specialization|Blade Flurry|Weapon Expertise|Aggression|Adrenaline Rush|Improved Backstab|"
                      "Endurance|Mace Specialization|Fist Weapon Specialization|Malice|Ruthlessness|Murder|"
                      "Improved Slice and Dice|Relentless Strikes|Lethality|Improved Eviscerate"},
    {5, "holy", -1, "Healing Focus|Improved Renew|Holy Specialization|Divine Fury|Inspiration|Holy Nova|Improved Healing|"
                    "Holy Reach|Spiritual Guidance|Spirit of Redemption|Spiritual Healing|Improved Prayer of Healing|"
                    "Searing Light|Spell Warding|Blessed Recovery|Lightwell|Wand Specialization|Improved Power Word: Shield|"
                    "Meditation|Inner Focus|Mental Agility|Mental Strength|Divine Spirit"},
    {5, "shadow", -1, "Spirit Tap|Blackout|Improved Shadow Word: Pain|Shadow Focus|Improved Mind Blast|Mind Flay|"
                      "Shadow Reach|Shadow Weaving|Vampiric Embrace|Improved Vampiric Embrace|Darkness|Shadowform|Silence|"
                      "Improved Psychic Scream|Improved Fade|Wand Specialization|Improved Power Word: Shield|"
                      "Improved Power Word: Fortitude|Meditation"},
    {7, "enhancement", -1, "Ancestral Knowledge|Thundering Strikes|Two-Handed Axes and Maces|Anticipation|Flurry|"
                           "Toughness|Improved Weapon Totems|Elemental Weapons|Parry|Weapon Mastery|Stormstrike|"
                           "Improved Lightning Shield|Enhancing Totems|Shield Specialization|Guardian Totems|Convection|"
                           "Concussion"},
    {7, "elemental", -1, "Convection|Concussion|Call of Thunder|Elemental Focus|Reverberation|Elemental Fury|"
                         "Lightning Mastery|Elemental Mastery|Improved Fire Totems|Eye of the Storm|Call of Flame|"
                         "Earth's Grasp|Elemental Warding|Storm Reach|Improved Healing Wave|Tidal Focus|Nature's Guidance"},
    {7, "restoration", -1, "Improved Healing Wave|Tidal Focus|Ancestral Healing|Totemic Focus|Nature's Guidance|"
                           "Healing Focus|Tidal Mastery|Restorative Totems|Purification|Healing Way|Nature's Swiftness|"
                           "Healing Grace|Mana Tide Totem|Totemic Mastery|Improved Reincarnation|Ancestral Knowledge|"
                           "Shield Specialization"},
    {8, "fire", -1, "Improved Fireball|Impact|Ignite|Flame Throwing|Improved Fire Blast|Incineration|Improved Flamestrike|"
                    "Pyroblast|Burning Soul|Improved Scorch|Master of Elements|Critical Mass|Blast Wave|Fire Power|"
                    "Combustion|Improved Fire Ward|Arcane Subtlety|Arcane Focus|Improved Arcane Missiles|Arcane Concentration"},
    {8, "frost", -1, "Improved Frostbolt|Elemental Precision|Ice Shards|Frostbite|Improved Frost Nova|Permafrost|"
                     "Piercing Ice|Cold Snap|Improved Blizzard|Arctic Reach|Frost Channeling|Shatter|Ice Block|"
                     "Improved Cone of Cold|Winter's Chill|Ice Barrier|Frost Warding|Arcane Subtlety|Arcane Focus|"
                     "Arcane Concentration"},
    {8, "arcane", -1, "Arcane Subtlety|Arcane Focus|Improved Arcane Missiles|Wand Specialization|Magic Absorption|"
                      "Arcane Concentration|Magic Attunement|Improved Arcane Explosion|Arcane Resilience|Improved Mana Shield|"
                      "Improved Counterspell|Arcane Meditation|Presence of Mind|Arcane Mind|Arcane Instability|Arcane Power|"
                      "Improved Frostbolt|Elemental Precision|Ice Shards"},
    {9, "destruction", -1, "Improved Shadow Bolt|Cataclysm|Bane|Aftermath|Devastation|Shadowburn|Intensity|"
                           "Destructive Reach|Improved Searing Pain|Pyroclasm|Improved Immolate|Ruin|Emberstorm|Conflagrate|"
                           "Improved Firebolt|Improved Lash of Pain|Suppression|Improved Corruption|Improved Life Tap|"
                           "Improved Curse of Agony"},
    {11, "feral", -1, "Ferocity|Feral Aggression|Feral Instinct|Brutal Impact|Thick Hide|Sharpened Claws|Predatory Strikes|"
                      "Blood Frenzy|Primal Fury|Savage Fury|Faerie Fire (Feral)|Heart of the Wild|Leader of the Pack|"
                      "Feline Swiftness|Improved Shred|Furor|Improved Mark of the Wild|Natural Shapeshifter"},
    {11, "balance", -1, "Improved Wrath|Nature's Grasp|Improved Nature's Grasp|Improved Moonfire|Natural Weapons|"
                        "Natural Shapeshifter|Improved Thorns|Omen of Clarity|Nature's Reach|Vengeance|Improved Starfire|"
                        "Nature's Grace|Moonglow|Moonfury|Moonkin Form|Improved Entangling Roots|Furor|"
                        "Improved Mark of the Wild"},
    {11, "restoration", -1, "Improved Mark of the Wild|Furor|Improved Healing Touch|Nature's Focus|Reflection|Insect Swarm|"
                            "Subtlety|Tranquil Spirit|Improved Rejuvenation|Nature's Swiftness|Gift of Nature|"
                            "Improved Tranquility|Improved Regrowth|Swiftmend|Improved Enrage|Improved Wrath|Natural Weapons"},
};

std::vector<std::string> splitNames(const char* s) {
    std::vector<std::string> out;
    std::string cur;
    for (const char* p = s; *p; ++p) {
        if (*p == '|') { if (!cur.empty()) out.push_back(cur); cur.clear(); }
        else cur += *p;
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// ---- gear
// armor: 1 cloth 2 leather 3 mail 4 plate 6 shield; weapons: 0 axe 1 axe2 2 bow 3 gun 4 mace 5 mace2 6 polearm 7 sword
// 8 sword2 10 staff 13 fist 15 dagger 16 thrown 18 crossbow 19 wand
bool classWears(uint8_t cls, uint32_t sub, uint16_t level) {
    switch (sub) {
        case 0: return true;   // misc (rings, necks, cloaks, trinkets, off-hand frills)
        case 1: return true;
        case 2: return cls != 5 && cls != 8 && cls != 9;
        case 3: return cls == 1 || cls == 2 || ((cls == 3 || cls == 7) && level >= 40);
        case 4: return (cls == 1 || cls == 2) && level >= 40;
        case 6: return cls == 1 || cls == 2 || cls == 7;
        case 7: return cls == 2;    // libram: paladin
        case 8: return cls == 11;   // idol: druid
        case 9: return cls == 7;    // totem: shaman
        default: return false;
    }
}
bool classWields(uint8_t cls, uint32_t sub) {
    static const uint32_t kMask[12] = {
        0,
        0x7FFFFu & ~(1u << 19),                                                       // warrior: all but wands
        (1u << 0) | (1u << 1) | (1u << 4) | (1u << 5) | (1u << 6) | (1u << 7) | (1u << 8),   // paladin
        (1u << 0) | (1u << 1) | (1u << 2) | (1u << 3) | (1u << 6) | (1u << 7) | (1u << 8) | (1u << 10) | (1u << 13) |
            (1u << 15) | (1u << 16) | (1u << 18),                                     // hunter
        (1u << 2) | (1u << 3) | (1u << 4) | (1u << 7) | (1u << 13) | (1u << 15) | (1u << 16) | (1u << 18),   // rogue
        (1u << 4) | (1u << 10) | (1u << 15) | (1u << 19),                             // priest
        0,
        (1u << 0) | (1u << 1) | (1u << 4) | (1u << 5) | (1u << 10) | (1u << 13) | (1u << 15),   // shaman
        (1u << 7) | (1u << 10) | (1u << 15) | (1u << 19),                             // mage
        (1u << 7) | (1u << 10) | (1u << 15) | (1u << 19),                             // warlock
        0,
        (1u << 4) | (1u << 5) | (1u << 10) | (1u << 13) | (1u << 15),                 // druid
    };
    return cls < 12 && sub < 32 && (kMask[cls] & (1u << sub));
}
// what goes in each equipment slot (inventory types)
int slotForInvType(uint32_t inv) {
    switch (inv) {
        case 1: return 0; case 2: return 1; case 3: return 2; case 5: case 20: return 4; case 6: return 5; case 7: return 6;
        case 8: return 7; case 9: return 8; case 10: return 9; case 11: return 10; case 12: return 12; case 16: return 14;
        default: return -1;
    }
}

struct Weights { float str, agi, sta, intel, spi, armor, dps, ranged, spell, heal, mp5; };
Weights weightsFor(uint8_t cls, Role role) {
    switch (role) {
        case Role::Tank:
            if (cls == 11) return {0.6f, 1.0f, 1.5f, 0.0f, 0.0f, 0.08f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f};
            return {1.0f, 0.6f, 1.5f, 0.0f, 0.0f, 0.1f, 2.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        case Role::Healer: return {0.0f, 0.0f, 0.3f, 1.0f, 0.8f, 0.01f, 0.0f, 0.0f, 0.2f, 0.8f, 2.0f};
        case Role::Caster:
            if (cls == 3) return {0.1f, 1.2f, 0.4f, 0.3f, 0.1f, 0.02f, 0.5f, 6.0f, 0.0f, 0.0f, 0.0f};
            return {0.0f, 0.0f, 0.4f, 1.0f, 0.4f, 0.01f, 0.0f, 0.5f, 1.0f, 0.1f, 1.0f};
        case Role::Dps: default:
            if (cls == 4) return {0.5f, 1.0f, 0.4f, 0.0f, 0.0f, 0.02f, 6.0f, 0.5f, 0.0f, 0.0f, 0.0f};
            if (cls == 11) return {0.8f, 1.0f, 0.4f, 0.0f, 0.0f, 0.02f, 0.5f, 0.0f, 0.0f, 0.0f, 0.0f};
            return {1.0f, 0.7f, 0.4f, 0.0f, 0.0f, 0.03f, 6.0f, 0.5f, 0.0f, 0.0f, 0.0f};
    }
}

// Seasonal costumes are not ordinary generated companion equipment.
bool seasonalCompanionGear(const ItemTemplate& t) {
    if (t.entry == 21524 || t.entry == 21525 || t.entry == 21154 ||
        t.entry == 21541 || t.entry == 21542 || t.entry == 21543 ||
        t.entry == 21544 || t.entry == 21538 || t.entry == 21539) return true;
    std::string name = t.name + " " + t.description;
    std::transform(name.begin(), name.end(), name.begin(),
                   [](unsigned char c) { return (char)std::tolower(c); });
    for (const char* tag : {"winter hat", "winter veil", "winter's veil", "hallow's end",
                            "hallow's", "lunar festival", "festival dress", "festival suit",
                            "midsummer", "noblegarden", "love is in the air",
                            "lovely dress", "dinner suit", "santa hat", "holiday hat",
                            "pilgrim's", "brewfest", "pumpkin head"})
        if (name.find(tag) != std::string::npos) return true;
    return false;
}

// every item a character can come by in this pack: creature / chest loot, quest rewards, vendors
const std::vector<uint32_t>& obtainableItems(const WorldData& d) {
    static const WorldData* built = nullptr;
    static std::vector<uint32_t> list;
    if (built == &d) return list;
    built = &d;
    std::unordered_set<uint32_t> s;
    // batch H: loot that only raid creatures drop is not "obtainable" for auto gear (companions and raid allies come in
    // pre-raid gear, as before the raids were in the pack)
    std::unordered_set<uint32_t> raidOnly, elsewhere;
    for (const Spawn& sp : d.spawns) {
        const CreatureTemplate* ct = d.creature(sp.entry);
        if (!ct || !ct->lootId) continue;
        auto mi = d.mapInfo.find(sp.map);
        (mi != d.mapInfo.end() && mi->second.type == 2 ? raidOnly : elsewhere).insert(ct->lootId);
    }
    for (uint32_t l : elsewhere) raidOnly.erase(l);
    for (const LootTable& t : d.loot) {
        if (raidOnly.count(t.id)) continue;
        for (const LootItem& li : t.items) s.insert(li.item);
    }
    for (const auto& kv : d.goLoot) for (const LootItem& li : kv.second.items) s.insert(li.item);
    for (const QuestDef& q : d.quests) {
        for (uint32_t it : q.rewardItems) if (it) s.insert(it);
        for (uint32_t it : q.choiceItem) if (it) s.insert(it);
    }
    for (const auto& kv : d.vendors) for (const VendorGoods& g : kv.second) s.insert(g.item);
    list.clear();
    for (uint32_t e : s) {
        const ItemTemplate* t = d.item(e);
        if (!t || t->quality < 1 || t->quality > 2 || !t->inventoryType) continue;
        if (t->cls != 2 && t->cls != 4) continue;
        if (seasonalCompanionGear(*t)) continue;
        list.push_back(e);
    }
    std::sort(list.begin(), list.end());
    return list;
}
}  // namespace

uint32_t World::bestCompanionSpell(const Entity& e, const char* name) const {
    if (!e.bot || e.botIndex < 0 || e.botIndex >= kMaxGroup) return 0;
    const auto& m = botBest_[(size_t)e.botIndex];
    auto it = m.find(name);
    return it == m.end() ? 0 : it->second;
}

// ---------------------------------------------------------------- gear
float World::companionItemScore(int slot, uint32_t entry) const {
    if (!data_ || slot < 0 || slot >= kMaxGroup) return -1;
    const CharacterProfile& p = profiles_[1 + slot];
    const ItemTemplate* t = data_->item(entry);
    if (!t) return -1;
    const Weights wt = weightsFor(p.cls, (Role)p.role);
    float s = 0;
    if (const ItemStats* is = data_->itemStat(entry)) {
        for (int k = 0; k < 10; ++k) {
            const float v = (float)is->statValue[k];
            switch (is->statType[k]) {
                case 3: s += v * wt.agi; break;
                case 4: s += v * wt.str; break;
                case 5: s += v * wt.intel; break;
                case 6: s += v * wt.spi; break;
                case 7: s += v * wt.sta; break;
                case 1: s += v * wt.sta / 10.0f; break;
                case 0: s += v * wt.intel / 15.0f; break;
                default: break;
            }
        }
        for (const ItemSpell& sp : is->spells) {   // equip effects: spell damage, healing, mana per 5
            if (!sp.spell || sp.trigger != 1) continue;
            const SpellInfo* si = data_->spellInfo(sp.spell);
            if (!si) continue;
            for (int k = 0; k < 3; ++k) {
                const float v = (float)(si->basePoints[k] + 1);
                if (si->aura[k] == 13) s += v * wt.spell;
                else if (si->aura[k] == 135 || si->aura[k] == 115) s += v * wt.heal;
                else if (si->aura[k] == 85) s += v * wt.mp5;
                else if (si->aura[k] == 99) s += v * (wt.str + wt.agi) * 0.5f;   // attack power
            }
        }
        if (t->cls == 2 && t->delayMs > 0 && (t->dmgMax > 0)) {
            const float dps = (t->dmgMin + t->dmgMax) * 0.5f / (t->delayMs / 1000.0f);
            const bool ranged = t->inventoryType == 15 || t->inventoryType == 25 || t->inventoryType == 26;
            s += dps * (ranged ? wt.ranged : wt.dps);
        }
        if (is->block) s += is->block * wt.armor * 2.0f;
    }
    s += (float)t->armor * wt.armor;
    s += t->itemLevel * 0.05f;   // (ties: the better item)
    return s;
}

namespace {
bool fitsCompanion(const WorldData& d, const CharacterProfile& p, uint32_t entry, uint16_t level) {
    const ItemTemplate* t = d.item(entry);
    if (!t || t->requiredLevel > level) return false;
    // level-equal gear only: end-game set pieces and raid items carry required level 0 in the data (a level-6 hire wore Zandalar and
    // Chromatic Flight armour: 2000+ health, one-shot kills). Real items run at item level = required level + 0..5 (checked against the
    // vMaNGOS item_template), so level + 5 keeps everything of its own tier and drops the rest.
    // At the Classic level cap, raid gear progression exceeds character level.
    if (level < 60 && t->itemLevel > (uint32_t)level + 5u) return false;
    if (const ItemStats* is = d.itemStat(entry)) {
        const uint32_t cm = is->allowableClass & 0x7FF, rm = is->allowableRace & 0xFF;
        if (cm && cm != 0x7FF && !(cm & (1u << (p.cls - 1)))) return false;
        if (rm && rm != 0xFF && !(rm & (1u << (p.race - 1)))) return false;
        if (is->requiredSkill) return false;   // (profession items)
    }
    if (t->cls == 4) return classWears(p.cls, t->subclass, level);
    if (t->cls == 2) return classWields(p.cls, t->subclass);
    return false;
}
}  // namespace

// The level-appropriate kit the pack's own items offer this companion (never rare or better: the catalog is common and
// uncommon only). starter: recruitment gear (commons plus a few greens); otherwise the best of each slot (heirlooms).
// Pure: it changes nothing; companionGenerateStart / companionRescaleHeirlooms are what wear it.
std::array<uint32_t, 19> World::companionPickGear(int slot, bool starter) const {
    if (!data_ || slot < 0 || slot >= kMaxGroup) return {};
    const CharacterProfile& p = profiles_[1 + slot];
    const uint16_t level = p.level;
    const Role role = (Role)p.role;
    const std::vector<uint32_t>& items = obtainableItems(*data_);
    std::array<uint32_t, 19> best{};
    std::array<float, 19> bestScore;
    bestScore.fill(-1e9f);
    uint32_t best1h[2] = {0, 0}; float best1hS[2] = {-1e9f, -1e9f};   // the two best one-handers (dual wield)
    uint32_t best2h = 0; float best2hS = -1e9f;
    uint32_t bestMh = 0; float bestMhS = -1e9f;   // main-hand-only
    uint32_t bestShield = 0, bestHeld = 0, bestOh = 0; float bestShieldS = -1e9f, bestHeldS = -1e9f, bestOhS = -1e9f;
    uint32_t bestRanged = 0; float bestRangedS = -1e9f;
    uint32_t ring[2] = {0, 0}, trinket[2] = {0, 0}; float ringS[2] = {-1e9f, -1e9f}, trinketS[2] = {-1e9f, -1e9f};
    auto keepTwo = [](uint32_t* ids, float* sc, uint32_t e, float s) {
        if (s > sc[0]) { ids[1] = ids[0]; sc[1] = sc[0]; ids[0] = e; sc[0] = s; }
        else if (s > sc[1] && e != ids[0]) { ids[1] = e; sc[1] = s; }
    };
    for (uint32_t e : items) {
        if (!fitsCompanion(*data_, p, e, level)) continue;
        const ItemTemplate* t = data_->item(e);
        if (starter && t->quality != 1) continue;   // common baseline; limited green upgrades below
        const float s = companionItemScore(slot, e);
        switch (t->inventoryType) {
            case 13: keepTwo(best1h, best1hS, e, s); break;
            case 21: if (s > bestMhS) { bestMhS = s; bestMh = e; } break;
            case 17: if (s > best2hS) { best2hS = s; best2h = e; } break;
            case 14: if (s > bestShieldS) { bestShieldS = s; bestShield = e; } break;
            case 23: if (s > bestHeldS) { bestHeldS = s; bestHeld = e; } break;
            case 22: if (s > bestOhS) { bestOhS = s; bestOh = e; } break;
            case 28:   // a relic takes the ranged slot for its own class
                if (s > bestRangedS) { bestRangedS = s; bestRanged = e; }
                break;
            case 15: case 25: case 26: {
                const bool wand = t->subclass == 19;
                const bool wantRanged = p.cls == 3 ? !wand && t->subclass != 16
                                       : (p.cls == 5 || p.cls == 8 || p.cls == 9) ? wand
                                       : (p.cls == 1 || p.cls == 4) ? !wand : false;
                if (wantRanged && s > bestRangedS) { bestRangedS = s; bestRanged = e; }
                break;
            }
            case 11: keepTwo(ring, ringS, e, s); break;
            case 12: keepTwo(trinket, trinketS, e, s); break;
            default: {
                const int sl = slotForInvType(t->inventoryType);
                if (sl >= 0 && s > bestScore[(size_t)sl]) { bestScore[(size_t)sl] = s; best[(size_t)sl] = e; }
            }
        }
    }
    // the weapons: the setup its spec fights with
    const char* spec = companionSpecName(p.cls, p.skinLook[1]);
    const bool shieldUser = (role == Role::Tank && p.cls != 11) || (p.cls == 7 && role != Role::Dps) || (p.cls == 2 && role == Role::Healer);
    const std::vector<uint32_t>& bk = botBook_[(size_t)slot];
    const bool dualKnown = std::find(bk.begin(), bk.end(), 674u) != bk.end();   // Dual Wield
    const bool dual = (p.cls == 4) || (p.cls == 1 && !std::strcmp(spec, "fury") && dualKnown) || (p.cls == 3 && level >= 20);
    const float mainS = std::max(best1hS[0], bestMhS);
    const uint32_t main = best1hS[0] >= bestMhS ? best1h[0] : bestMh;
    uint32_t mh = 0, oh = 0;
    if (shieldUser && (main || bestShield)) { mh = main; oh = bestShield; }
    else if (dual && main) {
        mh = main;
        oh = best1hS[0] >= bestMhS ? best1h[1] : best1h[0];
        if (bestOhS > (oh ? companionItemScore(slot, oh) : -1e9f)) oh = bestOh;
        if (best2hS > mainS + (oh ? companionItemScore(slot, oh) : 0.0f)) { mh = best2h; oh = 0; }
    } else {
        const float withHeld = mainS + (bestHeld ? bestHeldS : 0.0f);
        if (best2h && best2hS >= withHeld) { mh = best2h; oh = 0; }
        else { mh = main; oh = (role == Role::Healer || role == Role::Caster) ? bestHeld : 0; }
    }
    best[15] = mh; best[16] = oh; best[17] = bestRanged;
    best[10] = ring[0]; best[11] = ring[1]; best[12] = trinket[0]; best[13] = trinket[1];
    if (starter) {
    // Recruitment gear: every armour slot and the weapons from the start, jewellery from level 20, trinkets from 30.
    if (level < 20) best[10] = best[11] = 0;
    if (level < 30) best[12] = best[13] = 0;
    int greens = level <= 5 ? 1 : level < 30 ? 2 + (slot % 2) : 3 + (slot % 2);
    // Upgrade compatible occupied slots first; use empty accessory slots if no common exists.
    const int order[] = {4, 15, 7, 6, 9, 5, 2, 8, 14, 0, 1, 10, 11, 12, 13, 16, 17};
    for (int sl : order) {
        if (!greens) break;
        if (level < 20 && (sl == 10 || sl == 11)) continue;
        if (level < 30 && (sl == 12 || sl == 13)) continue;
        const ItemTemplate* base = data_->item(best[sl]);
        if (!base && (sl < 10 || sl >= 15)) continue;
        uint32_t pick = 0; float score = -1e9f;
        for (uint32_t e : items) {
            const ItemTemplate* t = data_->item(e);
            if (!t || t->quality != 2 || !fitsCompanion(*data_, p, e, level)) continue;
            if (base ? t->inventoryType != base->inventoryType :
                (sl == 10 || sl == 11) ? t->inventoryType != 11 :
                (sl == 12 || sl == 13) ? t->inventoryType != 12 : slotForInvType(t->inventoryType) != sl) continue;
            if (base && t->cls == 2 && t->subclass != base->subclass) continue;
            if (std::find(best.begin(), best.end(), e) != best.end()) continue;
            const float v = companionItemScore(slot, e);
            if (v > score) { score = v; pick = e; }
        }
        if (pick) { best[sl] = pick; --greens; }
    }
    }
    best[3] = best[18] = 0;   // shirt, tabard: never generated
    return best;
}

// A new hire's starting equipment, once (equipInit): the character's Party Management decides what it is. Casual: heirlooms
// (kept level-appropriate, not tradeable or sellable); Hardcore: ordinary recruitment gear. Empty slots only.
void World::companionGenerateStart(int slot) {
    if (!data_ || slot < 0 || slot >= kMaxGroup) return;
    CharacterProfile& p = profiles_[1 + slot];
    if (!p.bagEntry) p.bagEntry = 4496;   // Small Brown Pouch, six slots
    if (p.equipInit) return;
    p.equipInit = true;
    const bool casual = !g_realm.partyHardcore;
    profiles_[0].partyMode = casual ? 0 : 1;
    p.recruitType = casual ? 1 : 2;
    const std::array<uint32_t, 19> best = companionPickGear(slot, !casual);
    for (int s = 0; s < 19; ++s) {
        if (!best[(size_t)s] || p.equipment[(size_t)s] || uniqueEquippedWornElsewhere(*data_, p, best[(size_t)s], s)) continue;
        p.equipment[(size_t)s] = best[(size_t)s];
        p.durLost[(size_t)s] = 0;
        p.equipEnch[(size_t)s].prop = data_->rollRandomProperty(best[(size_t)s], rng_);   // parity audit I4: generated greens roll their property
        (casual ? p.heirloomEquipMask : p.recruitEquipMask) |= 1u << s;
    }
    if (!p.equipment[3] && data_->item(38)) { p.equipment[3] = 38; p.equipEnch[3].prop = data_->rollRandomProperty(38, rng_); }   // a shirt
    companionGearDirty[(size_t)slot] = true;
}

// Heirlooms follow the companion's level: each worn heirloom becomes the level's best for its slot. Nothing else is touched.
void World::companionRescaleHeirlooms(int slot) {
    if (!data_ || slot < 0 || slot >= kMaxGroup) return;
    CharacterProfile& p = profiles_[1 + slot];
    if (p.recruitType != 1 || !p.heirloomEquipMask) return;
    const std::array<uint32_t, 19> best = companionPickGear(slot, false);
    for (int s = 0; s < 19; ++s) {
        if (!(p.heirloomEquipMask & (1u << s)) || (p.equipmentLockMask & (1u << s))) continue;
        if (!best[(size_t)s] || best[(size_t)s] == p.equipment[(size_t)s] || uniqueEquippedWornElsewhere(*data_, p, best[(size_t)s], s)) continue;
        p.equipment[(size_t)s] = best[(size_t)s];
        p.durLost[(size_t)s] = 0;
        p.equipEnch[(size_t)s] = ItemEnchants();
        p.equipEnch[(size_t)s].prop = data_->rollRandomProperty(best[(size_t)s], rng_);   // I4: a changed heirloom re-rolls
    }
    companionGearDirty[(size_t)slot] = true;
}

// The AutoGear button used to conjure the best of the pack's catalog. It now only restores what the companion's own
// recruitment grants would give an empty slot (a heirloom whose slot was emptied by taking a gift back).
void World::companionAutoGear(int slot, bool) {
    if (!data_ || slot < 0 || slot >= kMaxGroup) return;
    CharacterProfile& p = profiles_[1 + slot];
    if (p.recruitType != 1) return;
    const std::array<uint32_t, 19> best = companionPickGear(slot, false);
    for (int s = 0; s < 19; ++s) {
        if (((p.equipmentLockMask | companionTempLocks[(size_t)slot]) & (1u << s)) || p.equipment[(size_t)s] || !best[(size_t)s] || !(p.heirloomEquipMask & (1u << s)) || uniqueEquippedWornElsewhere(*data_, p, best[(size_t)s], s)) continue;
        p.equipment[(size_t)s] = best[(size_t)s];
        p.equipEnch[(size_t)s].prop = data_->rollRandomProperty(best[(size_t)s], rng_);   // I4
    }
    companionGearDirty[(size_t)slot] = true;
}

// A traded item (Microbot: trade a companion an item and it wears it). 0 worn; 1 it can't use that; 2 its level is too low;
// 3 the slot is locked; 4 AutoGear is on and it is no real upgrade
int World::companionGive(int slot, const BagItem& given, BagItem* returnedOut, bool force, int emptySlot) {
    const uint32_t entry = given.entry;
    if (returnedOut) *returnedOut = BagItem();
    if (!data_ || slot < 0 || slot >= kMaxGroup || !bots_[(size_t)slot]) return 1;
    CharacterProfile& p = profiles_[1 + slot];
    const ItemTemplate* t = data_->item(entry);
    if (!t) return 1;
    if (t->requiredLevel > p.level) return 2;
    if (!fitsCompanion(*data_, p, entry, p.level)) return 1;
    int s = -1;
    switch (t->inventoryType) {
        case 13: case 21: case 17: s = 15; break;
        case 14: case 22: case 23: s = 16; break;
        case 15: case 25: case 26: case 28: s = 17; break;
        case 11: s = companionItemScore(slot, p.equipment[10]) <= companionItemScore(slot, p.equipment[11]) ? 10 : 11; break;
        case 12: s = companionItemScore(slot, p.equipment[12]) <= companionItemScore(slot, p.equipment[13]) ? 12 : 13; break;
        default: s = slotForInvType(t->inventoryType);
    }
    if (t->inventoryType == 4) s = 3;
    if (t->inventoryType == 19) s = 18;
    if (emptySlot >= 0) {
        if (emptySlot >= 19 || (!force && p.equipment[emptySlot])) return 1;
        if (t->inventoryType == 11 && (emptySlot == 10 || emptySlot == 11)) s = emptySlot;
        else if (t->inventoryType == 12 && (emptySlot == 12 || emptySlot == 13)) s = emptySlot;
        else if (s != emptySlot) return 1;
        if (!force && t->inventoryType == 17 && p.equipment[16]) return 1;
        const ItemTemplate* main = data_->item(p.equipment[15]);
        if (!force && s == 16 && main && main->inventoryType == 17) return 1;
    }
    if (s < 0) return 1;
    if (s == 16 && t->inventoryType == 22) {   // a second weapon: only who can dual wield
        const std::vector<uint32_t>& bk = botBook_[(size_t)slot];
        const bool dualKnown = std::find(bk.begin(), bk.end(), 674u) != bk.end();
        if (!(p.cls == 4 || p.cls == 3 || (p.cls == 1 && dualKnown))) return 1;
    }
    if ((p.equipmentLockMask | (force ? 0u : companionTempLocks[(size_t)slot])) & (1u << s)) return 3;
    if (uniqueEquippedWornElsewhere(*data_, p, entry, s)) return 1;   // remainders 24 (I6): one worn already
    const uint32_t old = p.equipment[(size_t)s];
    if (!force && p.autoGear && old && companionItemScore(slot, entry) < companionItemScore(slot, old) * 1.05f) return 4;   // (AutoGear: only a real upgrade)
    // whatever the new item replaces: the player's own gift goes back (with its wear and enchants), a heirloom is set aside
    // for good, recruitment gear is simply replaced
    auto displace = [&](int sl) {
        const uint32_t was = p.equipment[(size_t)sl];
        if (!was) return;
        const uint32_t bit = 1u << sl;
        if (givenMask_[(size_t)slot] & bit) {
            if (returnedOut && !returnedOut->entry && sl == s) {
                returnedOut->entry = was; returnedOut->count = p.equipCount[(size_t)sl];
                returnedOut->durLost = p.durLost[(size_t)sl]; returnedOut->ench = p.equipEnch[(size_t)sl];
            } else {
                BagItem item; item.entry = was; item.count = p.equipCount[(size_t)sl];
                item.durLost = p.durLost[(size_t)sl]; item.ench = p.equipEnch[(size_t)sl];
                companionReturns.push_back({slot, item});
            }
            givenMask_[(size_t)slot] &= ~bit;
        } else if ((p.heirloomEquipMask & bit) && p.heirloomReserve.size() < 19) {
            p.heirloomReserveDetails.resize(p.heirloomReserve.size());
            BagItem item; item.entry = was; item.count = 1; item.durLost = p.durLost[sl]; item.ench = p.equipEnch[sl];
            p.heirloomReserve.push_back(was); p.heirloomReserveDetails.push_back(item);
        }
        p.heirloomEquipMask &= ~bit;
        p.recruitEquipMask &= ~bit;
        p.equipment[(size_t)sl] = 0;
        p.equipCount[(size_t)sl] = 1;
        p.durLost[(size_t)sl] = 0;
        p.equipEnch[(size_t)sl] = ItemEnchants();
    };
    displace(s);
    p.equipment[(size_t)s] = entry;
    // a thrown weapon is worn as the stack it was given as (the whole gift, never one knife of it)
    p.equipCount[(size_t)s] = t->inventoryType == 25 && t->maxStack > 1
        ? (uint16_t)std::max<int>(1, std::min<int>(given.count ? given.count : 1, t->maxStack)) : 1;
    p.durLost[(size_t)s] = given.durLost;
    p.equipEnch[(size_t)s] = given.ench;
    givenMask_[(size_t)slot] |= 1u << s;
    if (t->inventoryType == 17) displace(16);
    if (s == 16) {
        const ItemTemplate* mt = data_->item(p.equipment[15]);
        if (mt && mt->inventoryType == 17) displace(15);
    }
    companionGearDirty[(size_t)slot] = true;
    if (Entity* b = bots_[(size_t)slot]) applyPassives(*b);
    return 0;
}

// ---------------------------------------------------------------- the whole companion
void World::buildCompanion(int slot, bool regear, bool starter) {
    if (!data_ || slot < 0 || slot >= kMaxGroup || !useSpellEngine()) return;
    Entity* e = bots_[(size_t)slot];
    CharacterProfile& p = profiles_[1 + slot];
    if (p.skinLook[0] != 1 && p.skinLook[0] != 3) return;   // (1 hired, 3 a "Start with 4" companion)
    if (!p.bagEntry) p.bagEntry = 4496;
    const uint8_t cls = p.cls, race = p.race;
    const uint16_t level = std::max<uint16_t>(1, std::min<uint16_t>(60, p.level));
    std::vector<uint32_t>& book = botBook_[(size_t)slot];
    book.clear();
    std::unordered_set<uint32_t> have;
    auto add = [&](uint32_t s) { if (s && have.insert(s).second) book.push_back(s); };
    // playercreateinfo: weapon skills' passives, racials, the first spells
    if (auto it = data_->createSpells.find(((uint32_t)race << 8) | cls); it != data_->createSpells.end())
        for (uint32_t s : it->second) add(s);
    // talents: the spec's build, a point a level from 10
    const uint32_t points = level >= 10 ? level - 9u : 0u;
    if (points && data_->talents.loaded()) {
        const char* specName = companionSpecName(cls, p.skinLook[1]);
        const Plan* plan = nullptr;
        for (const Plan& pl : kPlans)
            if (pl.cls == cls && !std::strcmp(pl.spec, specName) && (pl.role < 0 || pl.role == (int)p.role) && !plan) plan = &pl;
        const std::vector<const TalentTree*> trees = data_->talents.treesFor(cls);
        std::vector<std::pair<const Talent*, const TalentTree*>> all;
        for (const TalentTree* tr : trees)
            for (const Talent* t : data_->talents.talentsOf(tr->id)) all.push_back({t, tr});
        auto nameOf = [&](const Talent* t) -> std::string {
            const SpellInfo* s = data_->spellInfo(t->rankSpell[0]);
            return s ? s->name : std::string();
        };
        std::vector<const Talent*> order;
        if (plan)
            for (const std::string& n : splitNames(plan->talents))
                for (auto& [t, tr] : all) if (nameOf(t) == n) { order.push_back(t); break; }
        const uint32_t mainTree = order.empty() ? (trees.empty() ? 0 : trees[0]->id) : order[0]->tree;
        std::unordered_map<uint32_t, int> rank, spent;   // talent -> rank, tree -> points
        auto canTake = [&](const Talent* t) {
            if (rank[t->id] >= t->maxRank()) return false;
            if (spent[t->tree] < (int)t->row * 5) return false;
            if (t->reqTalent && rank[t->reqTalent] < (int)t->reqRank + 1) return false;
            return true;
        };
        for (uint32_t pt = 0; pt < points; ++pt) {
            const Talent* pick = nullptr;
            for (const Talent* t : order) if (canTake(t)) { pick = t; break; }
            if (!pick)   // the plan is done (or waits for a tier): any talent of the main tree, top first
                for (auto& [t, tr] : all) if (t->tree == mainTree && canTake(t)) { pick = t; break; }
            if (!pick) for (auto& [t, tr] : all) if (canTake(t)) { pick = t; break; }
            if (!pick) break;
            ++rank[pick->id];
            ++spent[pick->tree];
        }
        for (auto& [t, tr] : all) {
            const int r = rank[t->id];
            if (r > 0 && t->rankSpell[r - 1]) add(t->rankSpell[r - 1]);   // (a talent's rank spell replaces the ones below)
        }
    }
    // the class quests' spells (no trainer teaches them): Defensive / Berserker Stance, Taunt, Bear Form, Growl, Redemption
    static const uint32_t kQuestSpells[][3] = {{1, 10, 71}, {1, 10, 355}, {1, 30, 2458}, {11, 10, 5487}, {11, 10, 6795},
                                               {11, 16, 1066}, {2, 12, 7328},
                                               // (parity pass) the hunter's taming quests, the warlock's demon quests
                                               {3, 10, 1515}, {3, 10, 883}, {3, 10, 2641}, {3, 10, 982}, {3, 10, 6991},
                                               {9, 1, 688}, {9, 10, 697}, {9, 20, 712}, {9, 30, 691}};
    for (const auto& q : kQuestSpells)
        if (q[0] == cls && level >= q[1] && data_->spellInfo(q[2])) add(q[2]);
    // the class trainers: every spell up to the level, in level order (rank chains and talent prerequisites)
    struct L { uint32_t spell, level; };
    std::vector<L> lines;
    std::unordered_set<uint32_t> seen;
    for (const auto& kv : data_->trainers) {
        const TrainerInfo& t = kv.second;
        if (t.type != 0 || (t.cls && t.cls != cls)) continue;
        if (!t.cls) continue;
        for (const TrainerLine& l : t.lines) {
            uint32_t learned = l.spell;
            if (const SpellInfo* s = data_->spellInfo(l.spell))
                for (int k = 0; k < 3; ++k)
                    if (s->effect[k] == 36 && s->triggerSpell[k]) learned = s->triggerSpell[k];
            const SpellInfo* ls = data_->spellInfo(learned);
            if (!ls || l.reqSkill) continue;
            const uint32_t req = l.reqLevel ? l.reqLevel : std::max(ls->spellLevel, ls->baseLevel);
            if (req > level || !seen.insert(learned).second) continue;
            // race-only spells (Desperate Prayer, Shadowguard, ...): skill_line_ability's race mask
            bool raceOk = true;
            auto range = data_->skillBySpell.equal_range(learned);
            for (auto it = range.first; it != range.second; ++it)
                if (it->second.raceMask && !(it->second.raceMask & (1u << (race - 1)))) raceOk = false;
            if (raceOk) lines.push_back({learned, req});
        }
    }
    std::sort(lines.begin(), lines.end(), [](const L& a, const L& b) { return a.level != b.level ? a.level < b.level : a.spell < b.spell; });
    for (int pass = 0; pass < 3; ++pass)
        for (const L& l : lines) {
            if (have.count(l.spell)) continue;
            auto ch = data_->spellChain.find(l.spell);
            if (ch != data_->spellChain.end()) {
                if (ch->second.prev && !have.count(ch->second.prev)) continue;
                if (ch->second.req && !have.count(ch->second.req)) continue;
            }
            add(l.spell);
        }
    // the highest rank of each spell it knows, by name (its rotation asks by name)
    auto& best = botBest_[(size_t)slot];
    best.clear();
    std::unordered_map<std::string, uint32_t> bestLevel;
    for (uint32_t s : book) {
        const SpellInfo* si = data_->spellInfo(s);
        if (!si || si->name.empty() || (si->attributes & kAttrPassive)) continue;
        const uint32_t lv = std::max(si->spellLevel, si->baseLevel);
        auto it = bestLevel.find(si->name);
        if (it == bestLevel.end() || lv >= it->second) { bestLevel[si->name] = lv; best[si->name] = s; }
    }
    if (regear) {
        if (starter) companionGenerateStart(slot);
        else companionRescaleHeirlooms(slot);
    }
    if (e) {
        e->level = (uint8_t)level;
        const float hpF = e->maxHp && e->alive() ? (float)e->hp / (float)e->maxHp : 1.0f;
        const float pwF = e->maxPower ? (float)e->power / (float)e->maxPower : 1.0f;
        applyPassives(*e);   // (recalculates the stats from the race / class / level tables and the gear)
        if (e->alive()) e->hp = std::max<int32_t>(1, (int32_t)(hpF * e->maxHp));
        if (e->powerType == 0) e->power = (int32_t)(pwF * e->maxPower);
        p.maxHp = e->maxHp;
        p.maxPower = e->maxPower;
        p.powerType = e->powerType;
    }
}

// ---------------------------------------------------------------- the companion AI's actions
bool World::hasAuraNamed(const Entity& e, const std::string& name, uint64_t caster, uint8_t* stacks) const {
    const UnitSpellState* st = spellStateIf(e);
    if (!st || !data_) return false;
    for (int i = 0; i < st->auraCount; ++i) {
        const EAura& a = st->auras[i];
        if (caster && a.caster != caster) continue;
        const SpellInfo* s = data_->spellInfo(a.spell);
        if (s && s->name == name) { if (stacks) *stacks = std::max<uint8_t>(1, a.stacks); return true; }
    }
    return false;
}

bool World::companionHasRanged(const Entity& bot) const {
    const ItemTemplate* t = data_ ? data_->item(profileOf(bot).equipment[17]) : nullptr;
    return t && t->cls == 2 && t->dmgMax > 0;
}

// Auto Shot / Shoot (wands): a shot every weapon speed. Bows, guns, crossbows and thrown: weapon damage + ranged attack
// power / 14 per second of speed, physical, can't be used inside 8 yd; wands: their school, no attack power.
bool World::companionShoot(Entity& bot, Entity& t, uint32_t nowMs) {
    if (bot.botIndex < 0 || bot.botIndex >= kMaxGroup || !t.alive()) return false;
    const ItemTemplate* w = data_ ? data_->item(profileOf(bot).equipment[17]) : nullptr;
    UnitSpellState& st = spellState(bot);
    if (!w || st.rangedDmgMax <= 0) return false;
    const bool wand = w->subclass == 19;
    const float d = std::hypot(t.x - bot.x, t.y - bot.y);
    if (d > 35.0f || (!wand && d < 8.0f)) return false;
    if (nowMs < st.nextRangedMs) return true;   // (between shots: still shooting)
    rangedShot(bot, t, wand ? 5019u : w->subclass == 16 ? 2764u : 75u, nowMs);   // the same shot as the player's
    return true;
}

// Resurrection, Redemption, Ancestral Spirit, Rebirth: the cast (its time, the cast bar), then the target comes back
bool World::companionStartResurrect(Entity& bot, uint64_t target, uint32_t spell, uint32_t nowMs) {
    if (bot.botIndex < 0 || bot.botIndex >= kMaxGroup || !data_) return false;
    const SpellInfo* s = data_->spellInfo(spell);
    if (!s) return false;
    uint32_t cost = s->manaCost + s->manaCostPerLevel * bot.level;
    if (s->manaCostPct) cost += spellState(bot).baseMana * s->manaCostPct / 100;
    if (bot.powerType == 0 && bot.power < (int32_t)cost) return false;
    UnitSpellState& st = spellState(bot);
    auto cd = st.cooldownEnd.find(spell);
    if (cd != st.cooldownEnd.end() && nowMs < cd->second) return false;   // (Rebirth: 30 minutes)
    bot.power -= (int32_t)cost;
    st.lastManaSpendMs = nowMs;
    if (s->recoveryTime) st.cooldownEnd[spell] = nowMs + s->recoveryTime;
    const uint32_t castMs = std::max<uint32_t>(1000, data_->castTimeMs(*s, bot.level));
    BotRes& r = botRes_[(size_t)bot.botIndex];
    r.spell = spell; r.target = target; r.endMs = nowMs + castMs;
    bot.moving = false;
    emit(SimEvent::CastStarted, bot.guid, target, spell, (int32_t)castMs, (uint8_t)s->school);
    return true;
}

void World::companionStand(Entity& bot) {
    if (bot.standState == 0) return;
    bot.standState = 0;
    emit(SimEvent::UnitField, bot.guid, 0, 138, 0, 0, 0);   // UNIT_FIELD_BYTES_1: standing
    for (uint32_t s : {430u, 431u, 432u, 1133u, 1135u, 1137u, 22734u, 433u, 434u, 435u, 1127u, 1129u, 1131u, 22731u})
        removeSpellAura(bot, s, 0);
}

// Out of combat, playerbots sit down to eat and drink (Food / Drink of their level: health / mana per 5 s for 30 s)
bool World::companionEat(Entity& bot, bool drink, uint32_t nowMs) {
    static const uint32_t kDrink[][2] = {{55, 1137}, {45, 1135}, {35, 1133}, {25, 432}, {15, 431}, {1, 430}};
    static const uint32_t kFood[][2] = {{55, 1131}, {45, 1129}, {35, 1127}, {25, 435}, {15, 434}, {1, 433}};
    uint32_t spell = 0;
    for (const auto& r : drink ? kDrink : kFood)
        if (bot.level >= r[0] && data_ && data_->spellInfo(r[1])) { spell = r[1]; break; }
    if (!spell) return false;
    if (hasAuraNamed(bot, drink ? "Drink" : "Food")) return true;
    bot.moving = false;
    if (bot.standState != 1) {
        bot.standState = 1;
        emit(SimEvent::UnitField, bot.guid, 0, 138, 1, 0, 0);   // sitting
    }
    castSpell(bot, spell, bot.guid, nullptr, nowMs, true, 0);
    return true;
}

void World::companionTick(Entity& bot, uint32_t nowMs) {
    if (bot.botIndex < 0 || bot.botIndex >= kMaxGroup) return;
    BotRes& r = botRes_[(size_t)bot.botIndex];
    if (!r.spell) return;
    if (!bot.alive() || bot.moving) { emit(SimEvent::CastFailed, bot.guid, 0, r.spell, 0, 0, 35); r = BotRes(); return; }
    if (nowMs < r.endMs) return;
    const uint32_t spell = r.spell;
    const uint64_t target = r.target;
    r = BotRes();
    emit(SimEvent::CastFinished, bot.guid, target, spell, 0, 0);
    // how much it brings back: Rebirth / Redemption ranks by their base points, about a third to two thirds
    const SpellInfo* s = data_ ? data_->spellInfo(spell) : nullptr;
    int pct = 35;
    if (s) {
        const uint32_t lv = std::max(s->spellLevel, s->baseLevel);
        pct = lv >= 50 ? 60 : lv >= 40 ? 50 : 35;
        if (s->name == "Rebirth") pct = 50;
    }
    if (player_ && target == player_->guid) {   // the player is asked (SMSG_RESURRECT_REQUEST)
        playerResOffer = ResOffer{bot.guid, spell, pct, bot.x, bot.y, bot.z};
        return;
    }
    Entity* t = entity(target);
    if (t && t->bot && !t->alive()) {
        revive(*t, pct, nowMs);
        if (engineBot(*t)) { applyPassives(*t); t->hp = std::max<int32_t>(1, (int32_t)t->maxHp * pct / 100); t->power = t->powerType == 0 ? (int32_t)t->maxPower * pct / 100 : 0; }
    }
}

}  // namespace offline
}  // namespace w3n
