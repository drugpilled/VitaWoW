// offline_pets.cpp — the parity pass: pets, demons, totems and guardians (vMaNGOS Pet / Totem / TemporarySummon,
// Spell::EffectSummon*, EffectTameCreature, PetAI, TotemAI).
//
//   - warlock demons (Summon Imp / Voidwalker / Succubus / Felhunter): pet_levelstats at the owner's level, their
//     petcreateinfo_spell spells (Firebolt, Torment, Lash of Pain ...), autocast
//   - hunter pets: Tame Beast (the channel ends: the beast becomes the pet, at its level), Call Pet, Dismiss Pet, Revive
//     Pet; the pet is kept with the character (its entry, level, name, health) and levels with the hunter
//   - totems: one a slot (earth / fire / water / air), they cast their spell (an aura for the party, a bolt at enemies,
//     a periodic pulse), they last the spell's duration, they die when hit hard enough
//   - guardians (and Summon Wild / Demon): a temporary creature on the owner's side
// PetAI: follow the owner, defensive (help the owner, defend itself), aggressive, passive; attack / stay / follow commands;
// its spells: autocast (taunts when its target is on someone else, damage spells when ready, Sacrifice-like left off).
#include <algorithm>
#include <cmath>
#include <cstring>
#include <ctime>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
uint16_t familySkill(uint8_t fam);   // (below: CreatureFamily -> its skill line)
inline float d3(const Entity& a, const Entity& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
inline float sq2(float ax, float ay, float bx, float by) { return (ax - bx) * (ax - bx) + (ay - by) * (ay - by); }
constexpr uint32_t kHunterPetStatsEntry = 1;   // pet_levelstats: the standard hunter pet
// Growl / Claw / Bite by level (hunter pets know their family's abilities from the Beast Training; here: by level)
const uint32_t kGrowl[][2] = {{1, 2649}, {10, 14916}, {20, 14917}, {30, 14918}, {40, 14919}, {50, 14920}, {60, 14921}};
const uint32_t kClaw[][2] = {{1, 16827}, {8, 16828}, {16, 16829}, {24, 16830}, {32, 16831}, {40, 16832}, {48, 3010}, {56, 3009}};
const uint32_t kBite[][2] = {{1, 17253}, {8, 17255}, {16, 17256}, {24, 17257}, {32, 17258}, {40, 17259}, {48, 17260}, {56, 17261}};
uint32_t byLevel(const uint32_t (*t)[2], size_t n, uint32_t level) {
    uint32_t s = 0;
    for (size_t i = 0; i < n; ++i) if (level >= t[i][0]) s = t[i][1];
    return s;
}
bool clawFamily(uint8_t fam) { return fam == 2 || fam == 4 || fam == 7 || fam == 8 || fam == 11 || fam == 20; }   // cat, bear, crab, raptor, scorpid ...
// remainders 14 (save 46): the pet's stance / autocast in its owner's profile, so they
// survive a dismiss, a map change and a relog (upstream: pet_spell.active + reactstate).
void recordPetState(CharacterProfile& pr, const Entity& pet) {
    pr.petReact = pet.petReact > 2 ? 1 : pet.petReact;
    pr.petAutocast = (uint8_t)(pet.petAutocast & 0xF);
    pr.petStateEntry = pet.entry;
}
void applyPetState(const CharacterProfile& pr, Entity& pet) {
    if (pr.petStateEntry != pet.entry) return;   // another pet's orders: the defaults stand
    pet.petReact = pr.petReact > 2 ? 1 : pr.petReact;
    if (pr.petAutocast != 0xFF) pet.petAutocast = (uint8_t)(pr.petAutocast & 0xF);
}
void clearPetState(CharacterProfile& pr) { pr.petReact = 1; pr.petAutocast = 0xFF; pr.petStateEntry = 0; }
}  // namespace

int World::ownerSlotOf(const Entity& owner) const {
    if (owner.self) return 0;
    if (owner.bot && owner.botIndex >= 0 && owner.botIndex < kMaxGroup) return 1 + owner.botIndex;
    return -1;
}

Entity* World::petOf(const Entity& owner) {
    const int s = ownerSlotOf(owner);
    if (s < 0 || !petOf_[(size_t)s]) return nullptr;
    Entity* p = entity(petOf_[(size_t)s]);
    if (!p || p->petOwner != owner.guid) { petOf_[(size_t)s] = 0; return nullptr; }
    return p;
}

const Entity& World::sideOf(const Entity& e) const {
    if (!e.petOwner) return e;
    if (player_ && player_->guid == e.petOwner) return *player_;   // (the usual owners first: this is asked a lot)
    for (const Entity* b : bots_) if (b && b->guid == e.petOwner) return *b;
    for (const Entity& o : pool_) if (o.used && o.guid == e.petOwner) return o;
    return e;
}

// ---- stats of a pet / demon at its level (Pet::InitStatsForLevel + Pet::UpdateArmor /
// UpdateAttackPowerAndDamage / UpdateDamagePhysical, parity audit P2)
// pet_levelstats health/mana are CREATE values: Creature::UpdateMaxHealth adds only the stamina
// CHANGE from create (x10), so max health is the table value itself - stamina/intellect are not
// added on top (before, every pet had (sta-20)*10 extra health and demons (int-20)*15 extra mana).
// Armor is the table value plus agility (x2 hunter pet, x1 demon). Base damage already carries
// its attack-power share (UpdateDamagePhysical rescales 70% + 30% by AP now / AP create), so no
// AP/14 term is added (before, hunter pets hit far too hard). Attack time is the template's
// base_attack_time, and a hunter pet's base damage scales with it.
void World::petStatsForLevel(Entity& p, uint32_t level) {
    p.level = (uint8_t)std::max<uint32_t>(1, std::min<uint32_t>(level, 63));
    const bool hunter = p.petKind == 1 && p.petHunter;
    const PetLevelStats* ls = nullptr;
    if (data_) {
        auto it = data_->petLevelStats.find(((hunter ? kHunterPetStatsEntry : p.entry) << 8) | p.level);
        if (it != data_->petLevelStats.end()) ls = &it->second;
    }
    const float lvl = (float)p.level;
    // No pet_levelstats row (a pack built before the exporter read the table has none): vMaNGOS's fallback is the
    // creature class-level stats - hunter pet disregards template multipliers, a demon applies
    // them (InitStatsForLevel HUNTER_PET / SUMMON_PET else-branches)
    const WorldData::CreatureClassStats* cs = nullptr;
    const WorldData::CreatureStatMods* mod = nullptr;
    if (data_) {   // also with a levelstats row: a demon whose row has no armor falls back to class armor
        if (auto m = data_->creatureStatMods.find(hunter ? kHunterPetStatsEntry : p.entry); m != data_->creatureStatMods.end()) mod = &m->second;
        else if (auto m2 = data_->creatureStatMods.find(p.entry); m2 != data_->creatureStatMods.end()) mod = &m2->second;
        cs = data_->creatureStatsAt(mod ? mod->unitClass : (uint8_t)1, p.level);
    }
    const float str = ls ? (float)ls->str : cs ? cs->str : 20.0f + lvl;
    const float agi = ls ? (float)ls->agi : cs ? cs->agi : 20.0f + lvl * 0.5f;
    const float sta = ls ? (float)ls->sta : cs ? cs->sta : 20.0f + lvl;
    const float inte = ls ? (float)ls->inte : cs ? cs->intel : 20.0f + lvl * 0.5f;
    p.createStr = str; p.createAgi = agi; p.createSta = sta; p.createInt = inte;
    p.createSpi = ls ? (float)ls->spi : cs ? cs->spi : 20.0f + lvl * 0.5f;
    if (ls) p.maxHp = std::max<uint32_t>(1, ls->hp);
    else if (cs) p.maxHp = std::max<uint32_t>(1, (uint32_t)std::lround(cs->health * (hunter || !mod ? 1.0f : mod->health)));
    else p.maxHp = (uint32_t)(lvl * 25 + 40);
    // vMaNGOS: a hunter pet's armor is the row's; a demon's is the row's only when the row has one,
    // else class armor x the template multiplier (SUMMON_PET: pInfo && pInfo->armor)
    const uint32_t baseArmor = ls && (hunter || ls->armor) ? ls->armor
        : cs ? (uint32_t)std::lround(cs->armor * (hunter || !mod ? 1.0f : mod->armor)) : (uint32_t)(lvl * 20);
    p.armor = baseArmor + (uint32_t)(agi * (hunter ? 2.0f : 1.0f));
    if (p.powerType == 0) {
        p.maxPower = ls ? ls->mana : cs ? (uint32_t)std::lround(cs->mana * (mod ? mod->mana : 1.0f)) : (uint32_t)(lvl * 15);
        p.baseMana = p.maxPower;
    }
    if (hunter) { const bool fresh = p.powerType != 2; p.powerType = 2; p.maxPower = 100; if (fresh) p.power = 100; }   // focus (full when it becomes a pet)
    if (data_) if (const CreatureTemplate* t = data_->creature(p.entry); t && t->attackMs >= 500) p.attackMs = t->attackMs;
    if (p.attackMs < 500) p.attackMs = 2000;
    p.dbAp = std::max(0.0f, p.entry == 416 ? str - 10.0f : str * 2.0f - 20.0f);   // Pet::UpdateAttackPowerAndDamage (the Imp: str - 10)
    float mn, mx;
    if (hunter) {
        const float scale = (float)p.attackMs / 2000.0f;
        mn = lvl * 1.15f * 1.05f * scale;
        mx = lvl * 1.45f * 1.05f * scale;
    } else if (ls && ls->dmgMin && ls->dmgMax) {
        mn = ls->dmgMin; mx = ls->dmgMax;   // SUMMON_PET: the pet_levelstats damage columns, when the pack carries them
    } else {
        // SUMMON_PET without pet_levelstats damage: class-level melee x the template's damage
        // multiplier, +/- its variance
        mn = mx = 0;
        if (data_) if (auto mod = data_->creatureStatMods.find(p.entry); mod != data_->creatureStatMods.end())
            if (const WorldData::CreatureClassStats* cs = data_->creatureStatsAt(mod->second.unitClass, p.level)) {
                const float avg = cs->melee * mod->second.damage, var = avg * mod->second.variance;
                mn = std::max(0.0f, avg - var); mx = avg + var;
            }
        if (mx <= 0) {   // no class row in the pack: the old level scale, the Imp weak (it casts, never melees)
            mn = lvl * 1.15f * 1.05f; mx = lvl * 1.45f * 1.05f;
            if (p.entry == 416) { mn *= 0.4f; mx *= 0.4f; }
        }
    }
    p.dmgMin = std::max(0.0f, mn);
    p.dmgMax = std::max(p.dmgMin, mx);
    if (hunter && data_) {   // CreatureFamily scale by level (Pet::InitStatsForLevel, hunter pets only;
        const CreatureExtra* x = data_->extraOf(p.entry);   // safelocs.txt "F" columns - absent in older
        auto fs = x ? data_->petFamilyScale.find(x->family) : data_->petFamilyScale.end();   // conversions, then the template scale stands)
        if (fs != data_->petFamilyScale.end() && fs->second.minScale > 0.0f && fs->second.maxScaleLevel) {
            const PetFamilyScale& f = fs->second;
            p.scale = p.level >= f.maxScaleLevel ? f.maxScale
                : p.level <= f.minScaleLevel ? f.minScale
                : f.minScale + float(p.level - f.minScaleLevel) / (float)f.maxScaleLevel * (f.maxScale - f.minScale);
        }
    }
    if (p.dmgMax <= 0.0f) p.dmgMax = 5.0f;
    p.aiNoMelee = p.entry == 416;   // PetAI: the warlock Imp has no melee attack
    // the aura recompute snapshots base stats once; a re-init at another level (Call Pet below the
    // owner's level, a level-up) must re-snapshot or the old level's numbers come back
    if (auto it = spellState_.find(p.guid); it != spellState_.end()) it->second.baseKnown = false;
    p.hp = std::min<int32_t>(p.hp > 0 ? p.hp : (int32_t)p.maxHp, (int32_t)p.maxHp);
    if (p.powerType == 0) p.power = std::min<int32_t>(p.power > 0 ? p.power : (int32_t)p.maxPower, (int32_t)p.maxPower);
}

// ---- its spells: petcreateinfo_spell (demons), the template's (totems, guardians), Growl + Claw / Bite (hunter pets)
void World::petLearnSpells(Entity& p) {
    // remainders 25 (P3): the player's autocast toggles survive relearning - upstream keeps them
    // in pet_spell.active and a rank replacement inherits the old rank's state, but here every
    // level sync / pet level-up reset them to the defaults (Firebolt switched back on, a
    // switched-on Phase Shift back off, the moment the owner dinged). Snapshot by spell name
    // (ranks share it) and reapply below; a fresh summon has no spells yet, so defaults stand.
    std::vector<std::pair<std::string, bool>> keptAutocast;
    if (data_)
        for (int i = 0; i < 4; ++i)
            if (p.petSpells[i]) if (const SpellInfo* s = data_->spellInfo(p.petSpells[i]))
                keptAutocast.push_back({s->name, (p.petAutocast & (1u << i)) != 0});
    for (uint32_t& s : p.petSpells) s = 0;
    int n = 0;
    auto add = [&](uint32_t s) { if (s && n < 4 && data_ && data_->spellInfo(s)) p.petSpells[(size_t)n++] = s; };
    const Entity* owner = p.petOwner ? entity(p.petOwner) : nullptr;
    if (p.petHunter && owner && owner->self && profiles_[0].petTrained) {   // batch H: Beast Training - what it was taught
        std::vector<uint32_t> passives;
        for (uint32_t sp : profiles_[0].petTaught) {
            const SpellInfo* si = data_ ? data_->spellInfo(sp) : nullptr;
            if (!si) continue;
            if (si->attributes & 0x40u) passives.push_back(sp);   // SPELL_ATTR_PASSIVE: an aura it keeps
            else add(sp);
        }
        if (!passives.empty() && useSpellEngine()) {
            spellState(p);
            for (uint32_t sp : passives) {
                const SpellInfo& si = *data_->spellInfo(sp);
                for (int k = 0; k < 3; ++k)
                    if (si.effect[k] == 6 || si.effect[k] == 35) addEngineAura(p, p, si, k, effectValue(p, si, k, 0), now_, false, false);
                UnitSpellState& st = spellState(p);
                for (int i = 0; i < st.auraCount; ++i)
                    if (st.auras[i].spell == sp) { st.auras[i].passive = true; st.auras[i].endMs = 0; }
            }
        }
    } else if (p.petHunter) {
        const CreatureExtra* x = data_ ? data_->extraOf(p.entry) : nullptr;
        add(byLevel(kGrowl, 7, p.level));
        add(clawFamily(x ? x->family : 0) ? byLevel(kClaw, 8, p.level) : byLevel(kBite, 8, p.level));
    } else if (data_) {
        // (bundle rebuild: petcreateinfo_spell now ships a partial row per demon - the Imp's is
        // Firebolt alone - so the demon book below must win over it, not only fill an empty list)
        const bool demonBook = p.petKind == 1 && (p.entry == 416 || p.entry == 1860 || p.entry == 1863 || p.entry == 417);
        if (!demonBook) if (auto it = data_->petCreateSpells.find(p.entry); it != data_->petCreateSpells.end())
            for (uint32_t s : it->second) add(s);
        if (!n && p.petKind == 1) {
            // parity audit P3: the shipped pack has no petcreateinfo_spell rows for demons, so a
            // demon knew only its template spell (the Imp: Firebolt alone, no Blood Pact / Fire
            // Shield / Phase Shift). Its book is the demon's abilities at the highest rank its
            // level allows (grimoire ranks carry their pet level in Spell.dbc).
            static const struct { uint32_t entry; const char* names[4]; } kDemonBooks[] = {
                {416, {"Firebolt", "Blood Pact", "Fire Shield", "Phase Shift"}},
                {1860, {"Torment", "Sacrifice", "Consume Shadows", "Suffering"}},
                {1863, {"Lash of Pain", "Soothing Kiss", "Seduction", "Lesser Invisibility"}},
                {417, {"Devour Magic", "Spell Lock", "Paranoia", "Tainted Blood"}},
            };
            for (const auto& book : kDemonBooks) if (book.entry == p.entry) {
                for (const char* name : book.names) {
                    // remainders 26 (P3): name + spell level alone picks same-name strangers
                    // at high level - a level-60 Voidwalker's Sacrifice was 22651 (a teleport/
                    // stun NPC spell, not the shield) and the Imp's Phase Shift 8611 (an NPC
                    // phase), because both out-level the real ranks. The demon's own spells
                    // are warlock-family (5) where the family exists, ranked where ranks
                    // exist (Tainted Blood), and never the grimoire learn spells (57/36).
                    bool anyWarlock = false, anyRanked = false;
                    for (const SpellInfo& si : data_->spellInfos) {
                        if (si.name != name || si.effect[0] == 57 || si.effect[0] == 36) continue;
                        anyWarlock = anyWarlock || si.family == 5;
                        anyRanked = anyRanked || !si.rank.empty();
                    }
                    uint32_t best = 0, bestLvl = 0;
                    for (const SpellInfo& si : data_->spellInfos) {
                        if (si.name != name || si.spellLevel > p.level) continue;
                        if (si.effect[0] == 57 || si.effect[0] == 36) continue;
                        if (anyWarlock && si.family != 5) continue;
                        if (!anyWarlock && anyRanked && si.rank.empty()) continue;
                        // unranked and family-less (Phase Shift): the lowest id is the pet's
                        if (!anyWarlock && !anyRanked) { if (!best || si.id < best) best = si.id; continue; }
                        if (si.spellLevel > bestLvl) { best = si.id; bestLvl = si.spellLevel; }
                    }
                    add(best);
                }
                break;
            }
        }
        if (!n) if (const CreatureExtra* x = data_->extraOf(p.entry)) for (uint32_t s : x->spells) add(s);
    }
    if (p.petHunter && data_ && useSpellEngine()) {   // Pet::LearnPetPassives: the family's passive spells (sPetFamilySpellsStore:
        const CreatureExtra* x = data_->extraOf(p.entry);   // SkillLineAbility of its CreatureFamily skill lines, learned on getting the
        const uint16_t fsk = x ? familySkill(x->family) : 0;   // skill, passive) - Tamed Pet Passive, which Unleashed Fury and the rest modify
        if (fsk) {
            spellState(p);
            for (const auto& kv : data_->skillBySpell) {
                const SkillAbility& a = kv.second;
                if ((a.skill != fsk && a.skill != 270) || a.learnOnGet != 2) continue;
                const SpellInfo* si = data_->spellInfo(a.spell);
                if (!si || !(si->attributes & 0x40u) || hasAuraFrom(p, si->id)) continue;
                for (int k = 0; k < 3; ++k)
                    if (si->effect[k] == 6 || si->effect[k] == 35) addEngineAura(p, p, *si, k, effectValue(p, *si, k, 0), now_, false, false);
                UnitSpellState& st = spellState(p);
                for (int i = 0; i < st.auraCount; ++i)
                    if (st.auras[i].spell == si->id) { st.auras[i].passive = true; st.auras[i].endMs = 0; }
            }
        }
    }
    p.petAutocast = 0xF;
    for (int i = 0; i < 4; ++i) {   // (Sacrifice, Seduction-like CC and Suffering stay manual)
        const SpellInfo* s = p.petSpells[i] && data_ ? data_->spellInfo(p.petSpells[i]) : nullptr;
        if (s && (s->name == "Sacrifice" || s->name == "Seduction" || s->name == "Suffering" || s->name == "Devour Magic" ||
                  s->name == "Spell Lock" || s->name == "Phase Shift" || s->name == "Paranoia" || s->name == "Soothing Kiss" ||
                  s->name == "Lesser Invisibility"))
            p.petAutocast &= ~(1u << i);
    }
    for (int i = 0; i < 4; ++i) {   // remainders 25 (P3): reapply the toggles kept above
        const SpellInfo* s = p.petSpells[i] && data_ ? data_->spellInfo(p.petSpells[i]) : nullptr;
        if (!s) continue;
        for (const auto& [name, on] : keptAutocast)
            if (name == s->name) { if (on) p.petAutocast |= (1u << i); else p.petAutocast &= ~(1u << i); }
    }
}

// ---- a summon of the owner's (pet, guardian, totem)
Entity* World::summonFor(Entity& owner, uint32_t entry, uint8_t kind, uint32_t durationMs, int totemSlot, uint32_t nowMs) {
    if (!data_ || !data_->creature(entry)) return nullptr;
    const int os = ownerSlotOf(owner);
    if (kind == 1 && os >= 0) unsummonPet(owner, true, nowMs);   // one pet at a time
    if (kind == 3 && os >= 0 && totemSlot >= 0 && totemSlot < 4)
        if (Entity* old = entity(totemsOf_[(size_t)os][(size_t)totemSlot])) despawnSummon(*old, nowMs);
    float x = owner.x, y = owner.y;
    if (kind == 3) {   // totems: in front of the shaman, one a slot side by side; a slotless ward
                      // (SUMMON_TOTEM, TOTEM_SLOT_NONE) stands straight ahead (EffectSummonTotem angle 0)
        const float a = totemSlot >= 0 ? owner.o + (totemSlot - 1.5f) * 0.6f : owner.o;
        x += std::cos(a) * 2.0f; y += std::sin(a) * 2.0f;
    } else {   // CreatureCreatePos(owner, PET_FOLLOW_DIST, PET_FOLLOW_ANGLE): beside the owner (P4 second pass)
        const float fa = owner.o + (kind == 4 ? 0.78539816f : 1.57079633f);   // MINI_PET_SUMMON_ANGLE pi/4
        x += std::cos(fa) * 2.0f; y += std::sin(fa) * 2.0f;
    }
    Entity* p = summonCreature(entry, x, y, owner.z, owner.o, durationMs, nowMs);
    if (!p) return nullptr;
    p->petOwner = owner.guid;
    p->summoner = owner.guid;   // (so SUMMONED_JUST_DIED / _DESPAWN reach a spell summon's caster too)
    // CreatureEventAI::JustSummoned: a creature that summons by spell (pet, guardian, totem,
    // critter) hears SUMMONED_UNIT - only the DB-script TEMP_SUMMON path raised it before (N8)
    auto justSummoned = [&] {
        if (owner.objType == 3 && !owner.self && !owner.bot) aiEventsOf(owner, brain(owner, nowMs), 17, p, nowMs);
    };
    p->petKind = kind;
    p->owner = owner.guid;
    p->faction = owner.faction ? owner.faction : (player_ ? player_->faction : p->faction);
    p->npcFlags = 0;
    p->aiState = 0;
    p->victim = 0;
    p->petReact = 1;      // defensive
    p->petCommand = 1;    // follow
    p->petStaySet = false;
    p->petCommandAttack = p->petReturning = p->petCommandFollow = false;
    p->totemSlot = (int8_t)totemSlot;
    if (kind == 3) {   // a totem: it stands; its health from the template
        p->speed = 0;
        p->moving = false;
        p->petCommand = 0;
        p->level = owner.level;
        if (os >= 0 && totemSlot >= 0 && totemSlot < 4) totemsOf_[(size_t)os][(size_t)totemSlot] = p->guid;
        petLearnSpells(*p);
        // a passive totem's spell goes on once (an area aura, a periodic trigger); attack totems cast in tickPet
        for (uint32_t s : p->petSpells) {
            const SpellInfo* si = s && data_ ? data_->spellInfo(s) : nullptr;
            if (si && spellIsPositive(*si)) castSpell(*p, s, p->guid, nullptr, nowMs, true, 0);
        }
        justSummoned();
        return p;
    }
    if (kind == 4) { p->petReact = 0; justSummoned(); return p; }
    if (kind == 1) {
        if (os >= 0) petOf_[(size_t)os] = p->guid;
        // pack6: a warlock's demon gets a generated name (ObjectMgr::GeneratePetName over
        // pet_name_generation, PNGN): a random half-0 + half-1 word for its entry, kept in the
        // profile (petName/petDemon already save) so the same demon keeps it across a map change
        // or a relog; an entry with either half missing keeps the template name, as upstream.
        // A hunter's pet is named by its profile instead (callHunterPet), never generated here.
        if (os >= 0 && profileOfMutable(owner).cls == 9) {
            CharacterProfile& pr = profileOfMutable(owner);
            if ((pr.petDemon == entry || pr.petStateEntry == entry) && !pr.petName.empty()) {   // remainders 18: its name survives a dismiss too
                p->petDisplayName = pr.petName;
            } else if (auto np = data_->petNameParts.find(entry);
                       np != data_->petNameParts.end() && !np->second[0].empty() && !np->second[1].empty()) {
                p->petDisplayName = np->second[0][rng_.below((uint32_t)np->second[0].size())] +
                                    np->second[1][rng_.below((uint32_t)np->second[1].size())];
                pr.petName = p->petDisplayName;
                pr.petDemon = entry;
            }
        }
        p->petNumber = ++petNumberCounter_;
        if (profileOfMutable(owner).cls == 9) p->petNameTimestamp = (uint32_t)std::time(nullptr);   // EffectSummonDemon
        p->dead = false;
        p->hp = 0;
        petStatsForLevel(*p, owner.level);
        p->hp = (int32_t)p->maxHp;
        petLearnSpells(*p);
        if (os >= 0) applyPetState(profileOfMutable(owner), *p);   // remainders 14: its stance / autocast from before
    } else {
        p->level = std::max<uint8_t>(p->level, 1);
        petLearnSpells(*p);
    }
    if (useSpellEngine()) spellState(*p);
    petDirty_ = true;
    justSummoned();
    return p;
}

// A cosmetic companion toggles: asking for the same one again dismisses it, another replaces it.
bool World::toggleCosmeticCompanion(Entity& owner, uint32_t entry, uint32_t durationMs, uint32_t nowMs) {
    if (!entry || !data_ || !data_->creature(entry)) return false;
    bool toggle = false;
    for (Entity& p : pool_) if (p.used && p.petOwner == owner.guid && p.petKind == 4) {
        toggle = toggle || p.entry == entry;
        despawnSummon(p, nowMs);
    }
    return toggle || summonFor(owner, entry, 4, durationMs, -1, nowMs) != nullptr;
}

void World::despawnSummon(Entity& p, uint32_t nowMs) {
    if (!p.used) return;
    if (p.petKind == 3)   // (#152: a totem's area aura leaves the party with the totem, not at its own duration)
        for (auto& kv : spellState_) {
            Entity* e = entity(kv.first);
            if (!e || e == &p) continue;
            for (int i = kv.second.auraCount - 1; i >= 0; --i)
                if (kv.second.auras[i].caster == p.guid && !kv.second.auras[i].passive)
                    removeEngineAura(*e, i, false, nowMs);
        }
    for (auto& per : totemsOf_) for (uint64_t& g : per) if (g == p.guid) g = 0;
    for (uint64_t& g : petOf_) if (g == p.guid) { g = 0; petDirty_ = true; }
    emit(SimEvent::Vanish, p.guid, 0, 0, 0);
    spellState_.erase(p.guid);
    brains_.erase(p.guid); chase_.erase(p.guid);
    p = Entity();
}

// Dismiss Pet / a new pet / Abandon: a hunter's pet is kept (its level, health, whether dead) unless abandoned
void World::unsummonPet(Entity& owner, bool store, uint32_t nowMs) {
    Entity* p = petOf(owner);
    if (!p) return;
    if (p->petHunter) {
        CharacterProfile& pr = profileOfMutable(owner);
        if (store) {
            recordPetState(pr, *p);
            pr.petEntry = p->entry;
            pr.petLevel = p->level;
            pr.petXp = p->petXp;
            pr.petHpPct = p->maxHp ? (uint8_t)std::min<uint32_t>(100, (uint32_t)std::max(0, p->hp) * 100 / p->maxHp) : 100;
            pr.petDead = !p->alive();
            pr.petHappiness = p->petHappiness; pr.petLoyalty = p->petLoyalty; pr.petLoyaltyPts = p->petLoyaltyPts;
        } else {
            pr.petEntry = 0; pr.petLevel = 0; pr.petDead = false; pr.petName.clear(); pr.petHappiness = 0; pr.petLoyalty = 0; pr.petLoyaltyPts = 0;
            pr.petTrained = false; pr.petTaught.clear(); pr.petTpUsed = 0;
            clearPetState(pr);
        }
    } else if (store && p->petKind == 1) {
        recordPetState(profileOfMutable(owner), *p);   // a dismissed demon keeps its orders for its resummon
    }
    despawnSummon(*p, nowMs);
}

// vMaNGOS Creature::IsTameable: type Beast, a pet family, and CREATURE_STATIC_FLAG_TAMEABLE (0x10).
// Rank is not part of it - a tameable rare/elite can be tamed, a family beast without the flag cannot.
// Old packs without CSTF rows fall back to family+type so taming does not break on stale data.
bool World::isTameableBeast(const Entity& beast) const {
    if (!data_ || beast.objType != 3) return false;
    const CreatureTemplate* t = data_->creature(beast.entry);
    const CreatureExtra* x = data_->extraOf(beast.entry);
    if (!t || !x || !x->family || t->creatureType != 1) return false;
    if (data_->staticFlags.empty()) return true;
    return (data_->staticFlags1(beast.entry) & 0x10u) != 0;
}

// vMaNGOS Spell::CheckTamingSpell: checked before the channel and again at its end. A hunter with a
// pet already - summoned, dismissed or dead in the profile - must stable/abandon it first; taming
// must never silently delete a loyal trained pet.
uint8_t World::tameCheck(Entity& owner, Entity& beast) const {
    if (beast.objType != 3) return 1;                       // INVALIDCREATURE
    if (!beast.alive()) return 10;                          // DEAD
    if (beast.petOwner || beast.charmedBy) return 3;        // CREATUREALREADYOWNED
    if (!isTameableBeast(beast)) return 4;                  // NOTTAMEABLE
    if (beast.level > owner.level) return 9;                // TOOHIGHLEVEL
    const CharacterProfile& pr = profileOf(owner);
    if (const_cast<World*>(this)->petOf(owner) || const_cast<World*>(this)->charmOf(owner) || pr.petEntry)
        return 5;                                           // ANOTHERSUMMONACTIVE
    return 0;
}

// Tame Beast's channel finished: the beast becomes the pet (only with no pet already - see tameCheck)
bool World::tamePet(Entity& owner, Entity& beast, uint32_t nowMs) {
    if (tameCheck(owner, beast)) return false;
    CharacterProfile& pr = profileOfMutable(owner);
    pr.petEntry = beast.entry;
    pr.petLevel = beast.level;
    pr.petXp = 0;
    pr.petDead = false;
    pr.petHpPct = 100;
    pr.petHappiness = 166500; pr.petLoyalty = 1; pr.petLoyaltyPts = 1000;   // (batch E: a new pet - unhappy, rebellious)
    pr.petRenamed = false; pr.petResetCost = 0; pr.petResetTime = 0;
    clearPetState(pr); pr.petStateEntry = beast.entry;   // a new pet: defensive, default autocast
    pr.petName = data_ ? data_->petDefaultName(beast.entry) : std::string("Pet");   // pack8: the family name
    if (owner.self) initPetTraining(pr, beast.entry, beast.level, true);   // batch H: its own abilities, the points they take
    const float bx = beast.x, by = beast.y, bz = beast.z, bo = beast.o;
    // P1: the wild spawn comes back on its own respawn timer (spawntimesecs), not a flat five minutes
    if (!despawnUntilRespawn(beast, nowMs)) {
        beast.respawnAtMs = nowMs + 300000;
        beast.dead = true; beast.hp = 0;   // (the wild one is gone: it comes back as a pet)
        emit(SimEvent::Vanish, beast.guid, 0, 0, 0);
    }
    beast.x = beast.homeX; beast.y = beast.homeY;
    Entity* p = callHunterPet(owner, nowMs);
    if (p) { p->x = bx; p->y = by; p->z = bz; p->o = bo; }
    return p != nullptr;
}

Entity* World::callHunterPet(Entity& owner, uint32_t nowMs) {
    CharacterProfile& pr = profileOfMutable(owner);
    if (!pr.petEntry || pr.petDead) return nullptr;
    if (Entity* cur = petOf(owner)) return cur;
    // Pet level never above the hunter's (stale/imported state clamps down on call, as on load)
    const uint32_t lvl = std::min<uint32_t>(pr.petLevel ? pr.petLevel : owner.level, owner.level);
    pr.petLevel = lvl;
    Entity* p = summonFor(owner, pr.petEntry, 1, 0, -1, nowMs);
    if (!p) return nullptr;
    p->petHunter = true;
    p->petXp = pr.petXp;
    // batch E: happiness and loyalty (an old save / a companion's: a happy best friend)
    p->petHappiness = pr.petLoyalty ? pr.petHappiness : 999000;
    p->petLoyalty = pr.petLoyalty ? pr.petLoyalty : 6;
    p->petLoyaltyPts = pr.petLoyalty ? pr.petLoyaltyPts : (int32_t)17500;
    { const CreatureTemplate* t = data_->creature(pr.petEntry);
      // save 41 flag, old saves inferred: neither the family name (pack8) nor the template
      // name (what an older build called a fresh tame) counts as a rename
      p->petRenamed = pr.petRenamed || (t && !pr.petName.empty() && pr.petName != t->name &&
                                        (!data_ || pr.petName != data_->petDefaultName(pr.petEntry))); }
    p->hp = 0;
    petStatsForLevel(*p, lvl);
    p->hp = std::max<int32_t>(1, (int32_t)p->maxHp * std::max<int>(1, pr.petHpPct) / 100);
    if (owner.self && !pr.petTrained && data_ && !data_->petTp.empty()) initPetTraining(pr, pr.petEntry, lvl, false);   // (batch H: an older save)
    if (owner.self && data_)   // P1: pending "learn from pet" actives are derived, not session-only: a taught
        for (uint32_t sp : pr.petTaught)   // active whose teaching spell the hunter lacks can still teach it
            if (auto t = data_->petTeachOf.find(sp); t != data_->petTeachOf.end() && !knowsWholeSpell(t->second))
                if (const SpellInfo* si = data_->spellInfo(sp); si && !(si->attributes & 0x40u))
                    petTeachPending_.emplace(sp, t->second);
    petLearnSpells(*p);
    applyPetState(pr, *p);   // remainders 14: after the hunter spell list, so the slots line up
    if (useSpellEngine()) spellState(*p);
    petDirty_ = true;
    return p;
}

// the effects (Spell::EffectSummon*, EffectTameCreature, EffectDismissPet, EffectSummonDeadPet)
bool World::summonEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs, int32_t value) {
    const uint32_t eff = s.effect[k];
    const uint32_t entry = (uint32_t)std::max<int32_t>(0, s.miscValue[k]);
    const uint32_t dur = data_ ? (uint32_t)std::max<int32_t>(0, data_->durationMs(s, caster.level)) : 0;
    switch (eff) {
        case 97: // SUMMON_CRITTER: independent cosmetic companion
            toggleCosmeticCompanion(caster, entry, dur, nowMs);
            return true;
        case 56: {   // SUMMON_PET: a demon, or (entry 0) Call Pet
            if (!entry) {
                if (!petOf(caster) && !callHunterPet(caster, nowMs))   // (no pet / dead: SMSG_PET_TAME_FAILURE NOPETAVAILABLE / DEAD)
                    emit(SimEvent::Message, caster.guid, 0, 0, profileOf(caster).petEntry ? 10 : 7, 0, 0xEE);
                return true;
            }
            if (Entity* demon = summonFor(caster, entry, 1, 0, -1, nowMs)) demon->petSummonSpell = s.id;
            return true;
        }
        case 74:   // SUMMON_TOTEM: the slotless totem/ward (Ward of Zum'rah, Healing Ward, Battle
                   // Chicken, Battle Standard) - no slot to replace, straight ahead of the caster.
                   // It was never dispatched, so those spells summoned nothing at all (pack5).
        case 87: case 88: case 89: case 90: {   // SUMMON_TOTEM_SLOT1-4 (fire, earth, water, air)
            Entity* totem = summonFor(caster, entry, 3, dur, eff == 74 ? -1 : (int)(eff - 87), nowMs);
            // EffectSummonTotem: the spell's damage value is the totem's health when set
            // (Ward of Zum'rah 5, Atal'ai Skeleton Totem 50, Battle Chicken 800)
            if (totem && value > 0) { totem->maxHp = (uint32_t)value; totem->hp = value; }
            return true;
        }
        case 28: case 41: case 42: case 112: {   // a guardian on the caster's side (Summon Wild, Guardian, Demon)
            if (eff == 41 && launchFirework(caster, entry, t != &caster ? t : nullptr, nowMs)) return true;   // (the Lunar Festival's rockets: offline_events.cpp)
            if (eff == 41 && escortsSummonWild(caster, entry, nowMs)) return true;   // (the Plains Vision: offline_escorts.cpp)
            if (eff == 41 && entry == 10290) {   // (Releasing Corrupt Ooze: a wild Captured Felwood Ooze - offline_ek_quests.cpp)
                const float a = caster.o;
                if (Entity* m = summonCreature(entry, caster.x + std::cos(a) * 2.0f, caster.y + std::sin(a) * 2.0f, caster.z, a, dur ? dur : 60000, nowMs))
                    if (caster.objType == 3 && !caster.self && !caster.bot) aiEventsOf(caster, brain(caster, nowMs), 17, m, nowMs);
                return true;
            }
            if (caster.objType == 5 && !caster.owner && entry) {   // an object's summon (a trap: the Serpentbloom's snake, Onyxia's eggs) - wild, after whoever sprang it
                const int count = std::max(1, effectValue(caster, s, k, 0));
                for (int i = 0; i < std::min(count, 5); ++i)
                    if (Entity* m = summonCreature(entry, caster.x, caster.y, caster.z, caster.o, dur ? dur : 60000, nowMs))
                        if (t && t != &caster && t->alive() && canAttack(*m, *t)) sendAt(*m, *t);
                return true;
            }
            if (inst_.map && caster.objType == 3 && !caster.petOwner && !caster.charmedBy && entry) {   // (in a dungeon or raid)
                // batch I: a creature's summon (Noth's skeletons, Maexxna's spiderlings ...): where the spell says, on its side
                const int count = std::max(1, effectValue(caster, s, k, 0));
                float cx = caster.x, cy = caster.y, cz = caster.z;
                if (s.targetA[k] == 17 && data_) {
                    auto it = data_->spellTargets.find(s.id);
                    if (it != data_->spellTargets.end() && it->second.map == currentMap()) { cx = it->second.x; cy = it->second.y; cz = it->second.z; }
                }
                const float r = data_ ? std::max(1.0f, data_->radius(s, k)) : 3.0f;
                // Spell::EffectSummonWild: a timed summon that can die (TEMPSUMMON_TIMED_DEATH_AND_DEAD_DESPAWN) is not timed out while
                // it lives - only an UNKILLABLE one (static flag 0x8) is (issue #49: Sneed must not vanish mid-fight, his door needs his death)
                const uint32_t life = eff == 41 && data_ && !(data_->staticFlags1(entry) & 0x8u) ? 0 : dur;
                for (int i = 0; i < std::min(count, 12); ++i) {
                    const float a = (float)rng_.below(628) / 100.0f, d = (float)rng_.below(1000) / 1000.0f * r;
                    if (Entity* m = summonCreature(entry, cx + std::cos(a) * d, cy + std::sin(a) * d, cz, a, life, nowMs)) {
                        m->faction = caster.faction;
                        m->summoner = caster.guid;
                        if (caster.victim) { if (Entity* v = entity(caster.victim)) sendAt(*m, *v); }
                        aiEventsOf(caster, brain(caster, nowMs), 17, m, nowMs);   // JustSummoned (SUMMONED_UNIT)
                    }
                }
                return true;
            }
            const int count = std::max(1, effectValue(caster, s, k, 0));
            for (int i = 0; i < std::min(count, 5); ++i) {
                Entity* sm = summonFor(caster, entry, 2, dur ? dur : 60000, -1, nowMs);
                if (sm && (s.id == 4071 || s.id == 4072 || s.id == 19805)) {   // TargetDummyScript: the caster's faction, UNIT_FLAG_PLAYER_CONTROLLED
                    sm->faction = caster.faction;
                    sm->unitFlags = 0x8;
                    sm->petCommand = 0;
                }
                if (sm && s.id == 26391) sm->petCommand = 0;   // VanquishedTentacleofCthunScript: it stays where it was called
                // pack2: ChainedEssenceOfEranikusScript (12766): the summon whispers one of texts
                // 4438-4445 to its caster. The texts ride the pack now (ITEM_SCRIPT_TEXTS); on an
                // older pack aiSay finds none and stays silent, as before.
                if (sm && s.id == 12766) aiSay(*sm, 4438 + (int32_t)rng_.below(8), -1, &caster);
                // pack2: ReleaseUmisYetiScript (17166): the yeti emotes and says its lines, then
                // trails the quest NPC it was released beside (Quixxil in Un'Goro, Sprinkle in
                // Tanaris, Legacki in Winterspring - upstream switches on the summon's area and
                // finds that NPC within 30 yd; those NPCs only stand in those areas, so the
                // nearest-of-the-three search is the same observable), who answers and runs his
                // waypoint path. npc_umi_yetiAI never fights: passive, following the NPC.
                if (sm && s.id == 17166) {
                    aiSay(*sm, 6327, -1, nullptr);   // MonsterTextEmote
                    aiSay(*sm, 9055, -1, nullptr);   // MonsterSay
                    sm->petReact = 0;
                    struct YetiNpc { uint32_t entry; int32_t text; };
                    Entity* npc = nullptr; int32_t npcText = 0; float bestD = 30.0f;
                    for (const YetiNpc yn : {YetiNpc{10977, 6314}, YetiNpc{7583, 6301}, YetiNpc{10978, 6306}})
                        for (Entity& o : pool_)
                            if (o.used && o.objType == 3 && o.entry == yn.entry && o.alive() && !o.petOwner) {
                                const float d = d3(*sm, o);
                                if (d < bestD) { bestD = d; npc = &o; npcText = yn.text; }
                            }
                    if (npc) {
                        sm->petFollowGuid = npc->guid;   // MoveFollow(npc, 0.6, pi)
                        sm->petCommand = 1;
                        aiSay(*npc, npcText, -1, nullptr);
                        if (data_) {   // SetWalk(false); MoveWaypoint: his packed path, once, running
                            Brain& b = brain(*npc, nowMs);
                            const uint32_t idx = (uint32_t)(npc->guid & 0xFFFFFF);
                            const SpawnExtra* sx = (!npc->summoned && idx >= 1 && idx <= data_->spawnExtra.size()) ? &data_->spawnExtra[idx - 1] : nullptr;
                            auto pick = [&](const std::unordered_map<uint32_t, std::vector<WaypointNode>>& m, uint32_t key) {
                                auto it = m.find(key);
                                return it == m.end() || it->second.empty() ? nullptr : &it->second;
                            };
                            const std::vector<WaypointNode>* path = sx ? pick(data_->waypointsByGuid, sx->guid) : nullptr;
                            if (!path) path = pick(data_->waypointsByEntry, npc->entry);
                            if (path) { b.path = path; b.wp = 0; b.pathOnce = true; b.pathRun = true; b.wpWaitUntil = nowMs; b.idleMoving = false; }
                        }
                    }
                }
                // P3 second pass (Spell::EffectSummonDemon): a summoned demon (Infernal, Doomguard)
                // takes the caster's level, with guardian stats at that level - it kept its template
                // level (60) for a lower-level warlock before.
                if (sm && eff == 112) { petStatsForLevel(*sm, caster.level); sm->hp = (int32_t)sm->maxHp; sm->power = (int32_t)sm->maxPower; }
                // Inferno (WarlockInfernoScript::OnSummon): the infernal lands with Inferno Effect (22703: the damage and the stun round it);
                // Enslave Demon 20882 is the guardian here already; the short root (22707) first, then Inferno Effect
                if (sm && (s.id == 1122 || s.id == 24670)) {
                    castSpell(*sm, 22707, sm->guid, nullptr, nowMs, true);
                    castSpell(*sm, 22703, 0, nullptr, nowMs, true);
                    // WarlockInfernoScript casts Enslave Demon 20882 (MOD_CHARM, no heartbeat flag) on it: it obeys for that
                    // aura's duration, then HandleModCharm's removal restores its faction and sets it on the caster
                    if (const SpellInfo* es = data_ ? data_->spellInfo(20882) : nullptr)
                        if (const int32_t d = data_->durationMs(*es, caster.level); d > 0) sm->breakFreeMs = nowMs + (uint32_t)d;
                }
            }
            return true;
        }
        case 102:   // DISMISS_PET
            unsummonPet(caster, true, nowMs);
            return true;
        case 109: {   // SUMMON_DEAD_PET (Revive Pet): at 15 % / the effect's percent
            CharacterProfile& pr = profileOfMutable(caster);
            // vMaNGOS Spell::CheckCast summon-dead-pet: no pet 7, alive summoned 5, alive dismissed 11 (NOTDEAD).
            // Revive must not double as Call or overwrite a living pet's health.
            if (!pr.petEntry) { emit(SimEvent::Message, caster.guid, 0, 0, 7, 0, 0xEE); return true; }
            if (Entity* cur = petOf(caster); cur && cur->alive()) { emit(SimEvent::Message, caster.guid, 0, 0, 5, 0, 0xEE); return true; }
            if (!pr.petDead) { emit(SimEvent::Message, caster.guid, 0, 0, 11, 0, 0xEE); return true; }
            pr.petDead = false;
            pr.petHpPct = (uint8_t)std::max(1, std::min(100, effectValue(caster, s, k, 0) > 0 && effectValue(caster, s, k, 0) <= 100 ? effectValue(caster, s, k, 0) : 15));
            if (Entity* p = petOf(caster)) if (!p->alive()) despawnSummon(*p, nowMs);
            callHunterPet(caster, nowMs);
            return true;
        }
        case 55:   // TAMECREATURE (13481 at Tame Beast's end)
            if (t && !tamePet(caster, *t, nowMs))   // (why not: SMSG_PET_TAME_FAILURE)
                emit(SimEvent::Message, caster.guid, 0, 0, tameCheck(caster, *t) ? tameCheck(caster, *t) : 12, 0, 0xEE);
            return true;
        default: return false;
    }
}

// Aura::HandleModCharm (removal) for a creature a warlock held with Enslave Demon: its own faction back, charm info gone,
// and AttackedBy + AddThreat(caster, max health) - the demon turns on the warlock. A summoned Infernal's enslavement is the
// 20882 cast by WarlockInfernoScript (no heartbeat-resist flag, so only its duration ends it). The creature then fights on
// as any hostile summon: it stays out its own despawn timer.
void World::infernalBreakFree(Entity& p, Entity& owner, uint32_t nowMs) {
    p.breakFreeMs = 0;
    p.petOwner = 0; p.owner = 0; p.petKind = 0;
    p.petReact = 0; p.petCommand = 0; p.petStaySet = false; p.petDisabled = false;
    p.petCommandAttack = p.petReturning = p.petCommandFollow = false;
    if (data_) if (const CreatureTemplate* t = data_->creature(p.entry)) p.faction = t->faction;
    p.victim = p.target = 0; p.threatCount = 0; p.moving = false;
    for (int i = 0; i < 4; ++i) p.petSpells[i] = 0;
    p.petAutocast = 0;
    emit(SimEvent::UnitField, p.guid, 0, 35, (int32_t)p.faction, 0, 0);   // UNIT_FIELD_FACTIONTEMPLATE
    if (owner.alive() && canAttack(p, owner)) {
        addThreat(p, owner.guid, (int32_t)p.maxHp);
        p.victim = p.target = owner.guid;
    }
    emit(SimEvent::ThreatChanged, p.guid, 0, 0, 0);
    (void)nowMs;
}

// ---- PetAI / TotemAI
void World::tickPet(Entity& p, uint32_t nowMs) {
    Entity* owner = entity(p.petOwner);
    if (!owner || (!owner->alive() && p.petKind != 1)) { despawnSummon(p, nowMs); return; }   // (totems, guardians: with the owner)
    if (p.breakFreeMs && nowMs >= p.breakFreeMs) { infernalBreakFree(p, *owner, nowMs); return; }
    if (p.despawnMs && nowMs >= p.despawnMs) { despawnSummon(p, nowMs); return; }
    // remainders 24 (P4): Pet::Update - a pet (controlled, guardian or mini; not a totem)
    // more than 120 yd from its owner is unsummoned, PET_SAVE_REAGENTS: the summon spell's
    // reagents come back (a demon's soul shard), a hunter's pet is kept for Call Pet, a
    // demon must be resummoned. It teleported at 60 yd in follow before, so this only
    // bites on Stay, a far fight, or the owner leaving it behind. Exempt upstream: the
    // same transport, and a possessed pet (Eyes of the Beast - the owner is steering it);
    // here also a scripted follower trailing an NPC (Umi's Yeti), whose "owner" is not
    // who it follows. Distance is IsWithinDistInMap's: 3D centre less both bounding radii.
    if (p.petKind != 3 && !p.petFollowGuid && !(p.tramRide && p.tramRide == owner->tramRide) &&
        !hasAuraTypeRaw(p, 128)) {   // SPELL_AURA_MOD_POSSESS_PET: the aura is on the pet (spell 1002, target pet), not the owner
        const float dx = p.x - owner->x, dy = p.y - owner->y, dz = p.z - owner->z;
        if (std::sqrt(dx * dx + dy * dy + dz * dz) - p.boundingRadius - owner->boundingRadius > 120.0f) {
            if (p.petKind == 1) {
                if (owner->self && data_)
                    if (const SpellInfo* ss = data_->spellInfo(p.petSummonSpell))
                        for (int i = 0; i < 8; ++i)
                            if (ss->reagent[i] && ss->reagentCount[i])
                                addItemToPlayer(ss->reagent[i], (uint16_t)ss->reagentCount[i], nowMs);
                if (!p.petHunter) profileOfMutable(*owner).petDemon = 0;   // resummon it (the shard came back)
                unsummonPet(*owner, true, nowMs);
            } else despawnSummon(p, nowMs);
            return;
        }
    }
    if (owner->pausedUntilMs > nowMs) { p.moving = false; return; }   // a paused companion's pet pauses too (it taunted bosses the raid was scripted around)
    if (p.dead) {
        if (p.petKind == 1 && p.petHunter) {   // a hunter's dead pet: kept dead (Revive Pet)
            CharacterProfile& pr = profileOfMutable(*owner);
            if (!pr.petDead && owner->self) {   // Pet::SetDeathState: dying costs a level of happiness, battlegrounds excepted
                const auto mi = data_ ? data_->mapInfo.find(currentMap()) : decltype(data_->mapInfo.end()){};
                if (!data_ || mi == data_->mapInfo.end() || mi->second.type != 3) {
                    p.petHappiness = p.petHappiness > 333000 ? p.petHappiness - 333000 : 0;
                    pr.petHappiness = p.petHappiness;
                    emit(SimEvent::Message, owner->guid, p.guid, 0, 0, 0, 0xE7);   // the client hears about it
                }
            }
            pr.petDead = true; pr.petHpPct = 0;
        }
        if (!p.deadSinceMs) p.deadSinceMs = nowMs;
        // Pet::SetDeathState corpse timers: a hunter pet's body stays an hour (Revive Pet), a demon's 15 s
        const uint32_t corpseMs = p.petKind == 1 ? (p.petHunter ? 3600000u : 15000u) : 5000u;
        if (nowMs - p.deadSinceMs > corpseMs) despawnSummon(p, nowMs);
        return;
    }
    if (useSpellEngine()) { engineTick(p, nowMs); engineCastTick(p, nowMs); }
    if (p.petHunter) { petCareTick(p, nowMs); if (!p.used) return; }   // batch E
    if (useSpellEngine() && (spellState(p).castSpell || spellState(p).channelSpell)) {
        p.moving = false;
        const UnitSpellState& cst = spellState(p);   // #204: a caster pet tracks its cast's target
        if (Entity* ct = entity(cst.castSpell ? cst.castTarget : cst.channelTarget); ct && ct->alive() && ct->guid != p.guid)
            p.o = std::atan2(ct->y - p.y, ct->x - p.x);
        return;
    }
    const bool think = nowMs >= p.petNextThinkMs;   // (choices four times a second, the steps every tick)
    if (think) p.petNextThinkMs = nowMs + 250;
    // P4 second pass (CharmInfo::SetEnabled, Player::Mount/Unmount; PetAI::_needToStop / CanAttack):
    // while the owner is mounted the pet is disabled - it stops attacking and picks no targets,
    // but still follows; the pet bar greys out (enabledFlags 0x8, sent on the change). Before,
    // it kept fighting beside a mounted owner.
    const bool disabled = p.petKind == 1 && hasAuraTypeRaw(*owner, 78);   // SPELL_AURA_MOUNTED
    if (disabled != p.petDisabled) { p.petDisabled = disabled; petDirty_ = true; }
    if (disabled && p.victim) { stopAttack(p, nowMs); p.victim = 0; }
    // remainders 24 (P4): a possessed pet (Eyes of the Beast) is the owner's to move -
    // PetAI does not run it, and the follow catch-up must not teleport it back mid-possession.
    // PetAI::UpdateAI's possessed part still runs: _needToStop drops a victim that is no
    // longer a valid attack target, and the melee swing itself is tickEntity's, so a victim
    // the owner steers into reach is still hit. No autocast, no taunt switch, no return
    // movement, no target of its own while possessed.
    if (p.petKind == 1 && hasAuraTypeRaw(p, 128)) {
        p.moving = false;
        if (p.victim) {
            Entity* v = entity(p.victim);
            if (!v || !v->alive() || !canAttack(p, *v)) { stopAttack(p, nowMs); p.petCommandAttack = false; }
        }
        return;
    }
    // the target: the owner's command, or (defensive) whoever attacks the owner or the pet, or (aggressive) anything near
    Entity* t = p.victim ? entity(p.victim) : nullptr;
    if (t && (!t->alive() || !canAttack(p, *t))) { t = nullptr; p.victim = 0; }
    if (p.petKind == 3) {   // a totem: attack totems cast at the nearest enemy in range
        if (!think) return;
        if (nowMs >= p.totemPulseMs) {   // the weapon-buff totems (Flametongue, Windfury): every 2 s, for the owner's party in 20 yd
            p.totemPulseMs = nowMs + 2000;
            for (int i = 0; i < 4; ++i) {
                const SpellInfo* s = p.petSpells[i] && data_ ? data_->spellInfo(p.petSpells[i]) : nullptr;
                if (!s) continue;
                for (int k = 0; k < 3; ++k)
                    if (s->effect[k] == 92 && player_ && player_->alive() && d3(p, *player_) <= 20.0f) applyEffect(p, *s, k, player_, nullptr, nowMs, false, 0);
            }
        }
        for (int i = 0; i < 4; ++i) {
            const SpellInfo* s = p.petSpells[i] && data_ ? data_->spellInfo(p.petSpells[i]) : nullptr;
            if (!s || spellIsPositive(*s)) continue;
            Entity* best = nullptr;
            float bd = std::max(5.0f, data_->rangeMax(*s));
            for (Entity& o : pool_)
                if (o.used && o.objType == 3 && o.alive() && !o.petOwner && canAttack(p, o)) {
                    const float d = d3(p, o);
                    if (d < bd) { bd = d; best = &o; }
                }
            if (best && castSpell(p, s->id, best->guid, nullptr, nowMs, false, 0) == 0) petCheckLearning(p, s->id);
        }
        return;
    }
    // parity audit P4 (PetAI): a target the pet picks itself is never one under breakable crowd
    // control (HasAuraPetShouldAvoidBreaking: confuse/stun/transform auras damage cancels - a
    // polymorphed mob is left alone); a commanded target is the owner's choice and stands
    auto breakableCc = [&](const Entity& o) {
        const UnitSpellState* st = spellStateIf(o);
        if (!st || !data_) return false;
        for (int i = 0; i < st->auraCount; ++i) {
            const SpellInfo* si = data_->spellInfo(st->auras[i].spell);
            if (!si || !(si->auraInterruptFlags & 0x2u)) continue;   // AURA_INTERRUPT_DAMAGE_CANCELS
            for (int k = 0; k < 3; ++k)
                if ((st->auras[i].effMask & (1 << k)) && (st->auras[i].type[k] == 5 || st->auras[i].type[k] == 12 || st->auras[i].type[k] == 56))
                    return true;
        }
        return false;
    };
    if (!t && !disabled && p.petReact != 0 && think && !(p.petReturning && p.petCommandFollow)) {   // (returning under a Follow order picks no fight: PetAI::CanAttack)
        for (Entity& o : pool_) {
            if (!o.used || o.objType != 3 || !o.alive() || o.petOwner) continue;
            if ((o.victim == owner->guid || o.victim == p.guid) && canAttack(p, o)) { t = &o; break; }
        }
        // PetAI::OwnerAttacked: the owner attacking a mob does NOT send a defensive pet in - it
        // engages once it or its owner is damaged by that mob (or it is already in the fight, as
        // SelectNextTarget after a kill). Before, the pet assisted the owner's target at once.
        if (!t && p.petReact >= 1) {
            uint64_t og = owner->victim;
            if (!og && useSpellEngine()) og = spellState(*owner).autoRepeatTarget;
            if (!og && owner->bot && owner->target) if (const Entity* ot = entity(owner->target)) if (ot->victim) og = owner->target;
            if (Entity* ov = og ? entity(og) : nullptr)
                if (ov->alive() && canAttack(p, *ov) && !breakableCc(*ov) &&
                    (ov->victim == owner->guid || ov->victim == p.guid || inCombatWith(p) || !owner->self))   // (companion/raid-ally pets still assist their companion)
                    t = ov;
        }
        // PetAI::MoveInLineOfSight (aggressive): the nearest hostile inside its attack distance
        // (detection range adjusted by level), in line of sight, never a civilian (patch 1.8)
        if (!t && p.petReact == 2) {
            float bd = 1e9f;
            for (Entity& o : pool_) {
                if (!o.used || o.objType != 3 || !o.alive() || o.petOwner || !canAttack(p, o) || !hostileTowards(o, *owner)) continue;
                if (data_) if (const CreatureAIInfo* ai = data_->creatureAIInfo(o.entry); ai && ai->civilian) continue;
                if (breakableCc(o)) continue;
                const float d = d3(p, o);
                if (d >= bd || d > attackDistance(p, o)) continue;
                if (losFn && !losFn(p.x, p.y, p.z + 1.6f, o.x, o.y, o.z + 1.6f)) continue;
                bd = d; t = &o;
            }
        }
    }
    // PetAI::CanAttack / SelectNextTarget at stay: a target it picks itself is taken
    // only within melee reach (CanReachWithMeleeAutoAttack: GetCombatReachToTarget,
    // floored at ATTACK_DISTANCE 5 yd, horizontal), not a flat 5 yd in 3D - a big
    // pet's reach is longer, and one a step above/below is judged by the flat
    // distance; a commanded attack (or the victim it is already fighting) stands
    if (t && (p.petCommand == 0 || p.petStaySet) && !p.petCommandAttack && p.victim != t->guid &&
        std::hypot(p.x - t->x, p.y - t->y) > meleeReachOf(p, *t)) t = nullptr;
    // parity audit P3/P4 (PetAI autocast + Spell::CanAutoCast): positive autocast spells are
    // evaluated in and out of combat (Blood Pact kept up, Consume Shadows when hurt, Fire Shield
    // on whoever is being hit). Not recast over its own aura; a heal not at full health.
    // Remainders 26 (P3): the classification is upstream's, not the engine's simplified
    // positivity - Sacrifice is a positive spell there (IsPositiveEffect's INSTAKILL case) and
    // its real ranks carry NO_AUTOCAST_AI, so it never autocasts however toggled; the
    // same-name stranger the demon book used to pick lacked that flag and was cast at the
    // pet's enemy like a damage spell. Combat-only is PetAI's castOnlyInCombat: INSTAKILL, a cooldown
    // outlasting the duration, Tainted Blood's icon, a MOD_DAMAGE_DONE aura - Furious Howl;
    // Fire Shield is the named exception). A non-combat spell (Phase Shift, Prowl, Lesser
    // Invisibility) never autocasts in combat, a CANCELS_AUTO_ATTACK_COMBAT spell never while
    // the pet has a victim, and a NO_AUTOCAST_AI / passive spell never autocasts at all
    // (IsAutocastable) however its toggle sits. The ally set is PetAI::UpdateAllies - the pet,
    // the owner and the party (here the companions) - so Fire Shield lands on a companion
    // being melee-attacked, not only ever on the owner, and a buff missing on a companion is
    // cast for them. Self spells stay on the pet, Sacrifice on the owner.
    // P4 second pass (PetAI::UpdateAI): every ready autocast spell is a candidate and one is
    // picked at random - a fixed order meant the first spell always won. The start slot rotates
    // by think tick (not rng_: consuming the shared RNG shifts every later roll in the world).
    const int autoRot = (int)(((nowMs / 250) + p.petNumber) % 4);
    auto autocastable = [](const SpellInfo& s) {   // SpellEntry::IsAutocastable
        return !(s.attrEx & 0x00020000u) && !(s.attributes & 0x40u);   // NO_AUTOCAST_AI, PASSIVE
    };
    auto positiveAutocast = [&]() -> bool {
        if (!useSpellEngine() || !think || p.petKind != 1) return false;
        for (int n = 0; n < 4; ++n) { const int i = (autoRot + n) % 4;
            if (!(p.petAutocast & (1u << i)) || !p.petSpells[i]) continue;
            const SpellInfo* s = data_->spellInfo(p.petSpells[i]);
            if (!s || !autocastable(*s) || !spellIsPositiveVm(*s)) continue;
            if (t && (s->attributes & 0x10000000u)) continue;   // IsNonCombatSpell: not in combat
            if (t && (s->attributes & 0x00100000u)) continue;   // CANCELS_AUTO_ATTACK_COMBAT with a victim
            bool instakill = false, damageDone = false, heal = false;
            for (int k = 0; k < 3; ++k) {
                instakill = instakill || s->effect[k] == 1;                    // SPELL_EFFECT_INSTAKILL (Sacrifice)
                damageDone = damageDone || (s->effect[k] == 6 && s->aura[k] == 13);   // MOD_DAMAGE_DONE (Furious Howl)
                heal = heal || s->effect[k] == 10;                             // SPELL_EFFECT_HEAL
            }
            const bool fireShield = s->family == 5 && s->visual == 289;   // PetAI/CanAutoCast's Fire Shield test
            bool combatOnly = instakill || damageDone || s->icon == 153;   // 153: Tainted Blood
            if (!combatOnly && s->recoveryTime > 0 && (int32_t)s->recoveryTime > data_->durationMs(*s, p.level))
                combatOnly = true;   // a buff whose cooldown outlasts its duration is kept for combat (Dash)
            if (fireShield) combatOnly = false;
            if (combatOnly && !t) continue;
            if (t && inMeleeRange(p, *t)) {   // CanAutoCast (1.7): no Dash/Dive once it can already reach
                bool speedAura = false;
                for (int k = 0; k < 3; ++k) speedAura = speedAura || (s->effect[k] == 6 && s->aura[k] == 31);
                if (speedAura) continue;
            }
            // PetAI::UpdateAI, positive spells: the enemy case comes first - the pet's
            // GetAttackerForHelper (its victim, else someone attacking it), else the
            // owner's - for a positive spell that can be aimed at any unit
            // (TARGET_UNIT, Devour Magic / Dispel Magic: CanAutoCast's target map
            // holds the enemy). Before, Devour Magic on autocast only ever went to
            // the ally set and never stripped an enemy's buff. A dispel is only
            // spent where there is something to dispel (CheckCast's
            // SPELL_FAILED_NOTHING_TO_DISPEL, patch 1.10), enemy or ally.
            const bool selfSpell = s->targetA[0] == 1 && s->targetB[0] == 0;
            auto dispellable = [&](const Entity& dst, bool enemy) {
                bool dispel = false;
                for (int k = 0; k < 3; ++k) if (s->effect[k] == 38) {   // SPELL_EFFECT_DISPEL
                    dispel = true;
                    const UnitSpellState* dstSt = spellStateIf(dst);
                    if (!dstSt) continue;
                    for (int i = 0; i < dstSt->auraCount; ++i) {
                        if (dstSt->auras[i].passive || dstSt->auras[i].positive != enemy) continue;
                        const SpellInfo* as = data_->spellInfo(dstSt->auras[i].spell);
                        if (as && (int32_t)as->dispel == s->miscValue[k]) return true;
                    }
                }
                return !dispel;
            };
            bool unitTarget = false;
            for (int k = 0; k < 3; ++k) unitTarget = unitTarget || s->targetA[k] == 25 || s->targetB[k] == 25;   // TARGET_UNIT
            if (unitTarget && !selfSpell && !instakill) {
                auto attackerForHelper = [&](const Entity& who) -> Entity* {
                    if (Entity* v = who.victim ? entity(who.victim) : nullptr; v && v->alive()) return v;
                    for (Entity& o : pool_)
                        if (o.used && o.objType == 3 && o.alive() && o.victim == who.guid) return &o;
                    return nullptr;
                };
                Entity* enemy = attackerForHelper(p);
                if (!enemy) enemy = attackerForHelper(*owner);
                if (enemy && enemy->alive() && canAttack(p, *enemy) && dispellable(*enemy, true) &&
                    castSpell(p, s->id, enemy->guid, nullptr, nowMs, false, 0) == 0) { petCheckLearning(p, s->id); return true; }
            }
            // the ally set (UpdateAllies): self spells on the pet, Sacrifice on the owner, the
            // rest on the first ally who needs it - Fire Shield only on one being melee-attacked
            Entity* allies[2 + kMaxGroup]; int nAllies = 0;
            if (selfSpell) allies[nAllies++] = &p;
            else if (instakill) allies[nAllies++] = owner;
            else {
                allies[nAllies++] = owner;
                for (Entity* b : bots_) if (b && b->alive() && b != owner) allies[nAllies++] = b;
                allies[nAllies++] = &p;
            }
            for (int a = 0; a < nAllies; ++a) {
                Entity* dst = allies[a];
                if (!dst->alive()) continue;
                if (fireShield) {   // CanAutoCast: only on someone with a melee attacker on them
                    bool attacked = false;
                    for (const Entity& o : pool_) if (o.used && o.alive() && o.victim == dst->guid) { attacked = true; break; }
                    if (!attacked) continue;
                }
                if (heal && dst->hp >= (int32_t)dst->maxHp) continue;
                if (hasAuraFrom(*dst, s->id)) continue;
                if (!dispellable(*dst, false)) continue;
                if (castSpell(p, s->id, dst->guid, nullptr, nowMs, false, 0) == 0) { petCheckLearning(p, s->id); return true; }
            }
        }
        return false;
    };
    if (p.petFollowGuid) {   // pack2: MoveFollow a creature (Umi's Yeti): no fight of its own
        if (p.victim) stopAttack(p, nowMs);
        t = nullptr;
    }
    if (t && disabled) t = nullptr;
    if (t) {
        if (p.victim != t->guid) startAttack(p, t->guid, nowMs);
        // its spells: taunt when the target is on someone else, the rest when ready (the engine
        // checks power and cooldowns). PetAI collects every ready autocast spell and picks one at
        // random - a fixed order meant Firebolt always beat Fire Shield; a coin flip between the
        // harmful and helpful sets approximates it.
        auto harmfulAutocast = [&]() {
            for (int n = 0; n < 4 && useSpellEngine() && think; ++n) { const int i = (autoRot + n) % 4;
                if (!(p.petAutocast & (1u << i)) || !p.petSpells[i]) continue;
                const SpellInfo* s = data_->spellInfo(p.petSpells[i]);
                if (!s || !autocastable(*s) || spellIsPositiveVm(*s)) continue;
                if (s->attributes & 0x10000000u) continue;   // IsNonCombatSpell: never in combat
                if (s->attributes & 0x00100000u) continue;   // CANCELS_AUTO_ATTACK_COMBAT with a victim
                // CanAutoCast (1.7): no Seduction on a target already stunned
                bool stunAura = false;
                for (int k = 0; k < 3; ++k) stunAura = stunAura || (s->effect[k] == 6 && s->aura[k] == 12);
                if (stunAura && (t->stunnedUntilMs > nowMs || hasAuraTypeRaw(*t, 12))) continue;
                const bool taunt = s->name == "Growl" || s->name == "Torment" || s->name == "Suffering";
                if (taunt && t->victim == p.guid) continue;
                if (taunt && owner->bot && owner->botRole != (uint8_t)Role::Tank) continue;   // a companion DPS pet does not taunt the raid boss off the tank
                if (castSpell(p, s->id, t->guid, nullptr, nowMs, false, 0) == 0) { petCheckLearning(p, s->id); return true; }   // (batch H)
            }
            return false;
        };
        // (rotation by think tick, not rng_: consuming the shared RNG here shifts every later
        // roll in the world and broke deterministic raid fixtures)
        if (((nowMs / 1000) + p.petNumber) % 2) { if (!positiveAutocast()) harmfulAutocast(); }
        else if (!harmfulAutocast()) positiveAutocast();
        const bool caster = p.entry == 416;   // the Imp stays back and casts
        // at stay without a commanded attack it fights where it stands, no chase
        // (PetAI::DoAttack chase off; Stay clicked mid-fight keeps the victim)
        if (p.petStaySet && !p.petCommandAttack) p.moving = false;
        else if (caster) { if (d3(p, *t) > 28.0f) moveAround(p, t->x, t->y, t->z, nowMs, 25.0f); else p.moving = false; }   // (round walls, as a creature's chase does)
        else if (!inMeleeRange(p, *t)) chaseTo(p, *t, nowMs, std::max(1.0f, p.combatReach));   // (the creature chase: footsteps, then a way round the walls)
        else p.moving = false;
        if (!p.moving) p.o = std::atan2(t->y - p.y, t->x - p.x);   // #204: standing (a caster pet at range) faces its target
        return;
    }
    if (p.victim) stopAttack(p, nowMs);
    p.petCommandAttack = false;
    positiveAutocast();
    // PetAI::HandleReturnMovement: stay returns to the spot where Stay was clicked (also after a
    // commanded attack from stay); follow: beside the owner (PET_FOLLOW_DIST 2 yd at
    // PET_FOLLOW_ANGLE pi/2 from the owner's facing; a cosmetic mini-pet behind, angle pi),
    // run to catch up. P4 second pass: it followed directly behind before.
    if (Entity* follow = p.petFollowGuid ? entity(p.petFollowGuid) : nullptr; follow && follow->alive()) {
        // pack2: MoveFollow(follow, 0.6, pi): 0.6 yd behind it, at its pace
        const float fx = follow->x - std::cos(follow->o) * 0.6f, fy = follow->y - std::sin(follow->o) * 0.6f;
        if (sq2(p.x, p.y, fx, fy) > 0.7f * 0.7f) { p.speed = std::max(p.speed, follow->speed > 0 ? follow->speed : 7.0f); moveAround(p, fx, fy, follow->z, nowMs, 0.5f); }
        else { p.moving = false; p.o = follow->o; }
    } else if (p.petStaySet) {
        if (sq2(p.x, p.y, p.petStayX, p.petStayY) > 1.0f) moveAround(p, p.petStayX, p.petStayY, p.z, nowMs, 0.5f);
        else p.moving = false;
    } else if (p.petCommand == 1) {
        const float fa = owner->o + (p.petKind == 4 ? 3.14159265f : 1.57079633f);
        const float fx = owner->x + std::cos(fa) * 2.0f, fy = owner->y + std::sin(fa) * 2.0f;
        if (sq2(p.x, p.y, owner->x, owner->y) > 60.0f * 60.0f) { p.x = fx; p.y = fy; p.z = owner->z; p.moving = false; p.netMoveState = 2; p.petReturning = p.petCommandFollow = false; }
        else if (sq2(p.x, p.y, fx, fy) > 1.5f * 1.5f) { p.speed = std::max(p.speed, owner->speed > 0 ? owner->speed : 7.0f); moveAround(p, fx, fy, owner->z, nowMs, 0.5f); }   // (follow round corners instead of grinding on the wall)
        else { p.moving = false; p.petReturning = p.petCommandFollow = false; }
    } else p.moving = false;
}

// the hunter's pet levels with the hunter (vMaNGOS: pets gain experience up to their owner's level; here: a level-up
// of the owner brings the pet up to it)
void World::petOwnerLeveled(Entity& owner, uint32_t nowMs) {
    (void)nowMs;
    Entity* p = petOf(owner);
    if (p && !p->petHunter && p->level < owner.level) { petStatsForLevel(*p, owner.level); petLearnSpells(*p); petDirty_ = true; }   // a demon: the owner's level
}

uint32_t World::petNextXp(uint32_t level) const { return std::max<uint32_t>(1, xpToNext(level) / 4); }

// Pet::GivePetXP: up to the owner's level; a level-up's stats and spells
void World::petGainXp(Entity& p, uint32_t xp) {
    Entity* owner = entity(p.petOwner);
    // Pet::GivePetXP returns at the owner's level cap before the kill loyalty bonus: a capped pet
    // gains no loyalty from kills, and the bonus uses the level after any level-up.
    if (!owner || !p.petHunter || !p.alive() || !xp || p.level >= owner->level) return;
    uint32_t level = p.level, cur = p.petXp + xp;
    while (cur >= petNextXp(level) && level < owner->level) { cur -= petNextXp(level); ++level; }
    if (level >= owner->level) cur = 0;
    p.petXp = cur;
    if (level != p.level) {
        petStatsForLevel(p, level);
        p.hp = (int32_t)p.maxHp;
        petLearnSpells(p);
        profileOfMutable(*owner).petLevel = level;
        emit(SimEvent::LevelUp, p.guid, 0, 0, level);
    }
    profileOfMutable(*owner).petXp = p.petXp;
    if (owner->self)   // batch E: Pet::KillLoyaltyBonus, at the final level
        petModifyLoyalty(p, (int32_t)((100 - std::min<uint32_t>(100, p.level)) / 10 + (6 - std::min<uint8_t>(6, p.petLoyalty))));
    petDirty_ = true;
}

// ---- pets across map changes and sessions (vMaNGOS: the current pet is saved; a hunter's stays with him)
void World::recordPet(Entity& owner) {
    CharacterProfile& pr = profileOfMutable(owner);
    Entity* p = petOf(owner);
    if (!p) { if (owner.alive()) pr.petDemon = 0; return; }
    recordPetState(pr, *p);
    if (p->petHunter) {
        pr.petEntry = p->entry; pr.petLevel = p->level; pr.petDead = !p->alive(); pr.petXp = p->petXp;
        pr.petHappiness = p->petHappiness; pr.petLoyalty = p->petLoyalty; pr.petLoyaltyPts = p->petLoyaltyPts;
        pr.petHpPct = p->maxHp ? (uint8_t)std::min<uint32_t>(100, (uint32_t)std::max(0, p->hp) * 100 / p->maxHp) : 100;
        pr.petDemon = 0;
    } else {
        pr.petDemon = p->alive() ? p->entry : 0;
        if (!p->petDisplayName.empty()) pr.petName = p->petDisplayName;   // pack6: its generated name rides the save
    }
}

void World::stashPets(uint32_t nowMs) {
    for (int s = 0; s <= kMaxGroup; ++s) {
        Entity* owner = s == 0 ? player_ : bots_[s - 1];
        if (!owner) continue;
        recordPet(*owner);
        if (petOf(*owner)) unsummonPet(*owner, true, nowMs);
        for (uint64_t& g : totemsOf_[(size_t)s]) if (Entity* t = entity(g)) despawnSummon(*t, nowMs); else g = 0;
    }
    for (Entity& e : pool_) if (e.used && e.petOwner) despawnSummon(e, nowMs);   // guardians
    petOf_.fill(0);
    petDirty_ = true;
}

void World::restorePets(uint32_t nowMs) {
    for (int s = 0; s <= kMaxGroup; ++s) {
        Entity* owner = s == 0 ? player_ : bots_[s - 1];
        if (!owner || !owner->alive() || petOf(*owner)) continue;   // (one already out stays as it is)
        CharacterProfile& pr = profileOfMutable(*owner);
        if (pr.petDemon) { summonFor(*owner, pr.petDemon, 1, 0, -1, nowMs); continue; }
        if (pr.petEntry && !pr.petDead) callHunterPet(*owner, nowMs);
    }
}

// vMaNGOS CombatBotBaseAI::SummonPetIfNeeded: a hunter companion gets a random beast of its level, a warlock its demon
void World::companionPets(Entity& b, uint32_t nowMs) {
    if (!b.alive() || !engineBot(b) || b.botIndex < 0) return;
    if (!g_realm.companionPets) { if (petOf(b)) unsummonPet(b, true, nowMs); return; }   // (realm rule)
    CharacterProfile& pr = profileOfMutable(b);
    Entity* pet = petOf(b);
    auto best = [&](const char* n) -> uint32_t { return bestCompanionSpell(b, n); };
    if (pr.cls == 3) {
        if (pet || !best("Call Pet")) return;
        if (!pr.petEntry) {
            static const uint32_t kBeasts[] = {565, 681, 822, 831, 1108, 1109, 1190, 1554, 1693, 1781, 1997, 2322, 3127, 3247, 3254, 3461, 4127};
            std::vector<uint32_t> ok;
            for (uint32_t e : kBeasts) if (data_ && data_->creature(e)) ok.push_back(e);
            if (ok.empty()) return;
            pr.petEntry = ok[(size_t)rng_.below((uint32_t)ok.size())];
            clearPetState(pr); pr.petStateEntry = pr.petEntry;
            pr.petLevel = b.level; pr.petHpPct = 100; pr.petDead = false;
            if (data_ && data_->creature(pr.petEntry)) pr.petName = data_->petDefaultName(pr.petEntry);   // pack8: family name
        }
        if (pr.petDead) { pr.petDead = false; pr.petHpPct = 100; }   // (out of combat: Revive Pet)
        if (!b.inCombat()) callHunterPet(b, nowMs);
    } else if (pr.cls == 9) {
        if (pet || b.inCombat()) return;
        static const char* kDemons[] = {"Summon Felhunter", "Summon Succubus", "Summon Voidwalker", "Summon Imp"};
        for (const char* n : kDemons) {
            const uint32_t sp = best(n);
            if (!sp) continue;
            const uint8_t r = castSpell(b, sp, b.guid, nullptr, nowMs, true, 0);   // (instant for companions: no shards kept)
            if (r) emit(SimEvent::CastFailed, b.guid, 0, sp, 0, 0, r);
            return;
        }
    }
}

// vMaNGOS CombatBotBaseAI::SummonShamanTotems: a totem of each element when the slot is empty, in combat, near the fight
bool World::companionTotems(Entity& b, Entity* target, uint32_t nowMs) {
    if (!g_realm.companionPets || !b.alive() || !engineBot(b) || profileOf(b).cls != 7 || !target) return false;
    const int os = ownerSlotOf(b);
    if (os < 0) return false;
    const bool tank = b.botRole == (uint8_t)Role::Tank, healer = b.botRole == (uint8_t)Role::Healer, melee = b.botRole == (uint8_t)Role::Dps;
    // fire, earth, water, air (the slot order of the summon effects)
    const std::vector<const char*> lists[4] = {
        {"Searing Totem", "Magma Totem"},
        {tank ? "Stoneskin Totem" : "Strength of Earth Totem", "Stoneskin Totem"},
        {healer || !melee ? "Mana Spring Totem" : "Healing Stream Totem", "Healing Stream Totem"},
        {melee || tank ? "Windfury Totem" : "Grace of Air Totem", "Grace of Air Totem"},
    };
    for (int slot = 0; slot < 4; ++slot) {
        Entity* cur = entity(totemsOf_[(size_t)os][(size_t)slot]);
        if (cur && cur->alive() && d3(*cur, b) < 30.0f) continue;
        for (const char* n : lists[slot]) {
            const uint32_t sp = bestCompanionSpell(b, n);
            if (!sp) continue;
            if (slot == 0 && d3(b, *target) > 20.0f) break;   // (an attack totem: only near the target)
            if (castSpell(b, sp, b.guid, nullptr, nowMs, false, 0) == 0) return true;
            break;
        }
    }
    return false;
}

// ---------------------------------------------------------------- batch H: Beast Training (vMaNGOS Pet::GetTPForSpell,
// Pet::InitPetCreateSpells, Pet::CheckLearning; Spell::EffectLearnPetSpell)
namespace {
// CreatureFamily -> its skill line (the pet spells of that family: SkillLineAbility's skill)
uint16_t familySkill(uint8_t fam) {
    static const uint16_t k[28] = {0, 208, 209, 203, 210, 211, 212, 213, 214, 215, 0, 217, 218, 0, 0, 0, 0, 0, 0, 0,
                                   236, 251, 0, 0, 653, 654, 655, 656};
    return fam < 28 ? k[fam] : 0;
}
bool familyLine(uint16_t sk) {
    for (uint16_t s : {208, 209, 203, 210, 211, 212, 213, 214, 215, 217, 218, 236, 251, 653, 654, 655, 656}) if (sk == s) return true;
    return false;
}
}  // namespace

bool World::petCanLearn(const Entity& pet, uint32_t petSpell) const {
    if (!data_) return false;
    auto it = data_->petTp.find(petSpell);
    if (it == data_->petTp.end()) return true;   // (no line: every pet)
    const CreatureExtra* x = data_->extraOf(pet.entry);
    const uint16_t mine = x ? familySkill(x->family) : 0;
    bool anyFamily = false;
    for (uint16_t sk : it->second.skills) {
        if (sk == mine && mine) return true;
        anyFamily = anyFamily || familyLine(sk);
    }
    return !anyFamily;   // general pet skills (Growl, resistances, Natural Armor ...): every pet
}

bool World::petKnows(const Entity& pet, uint32_t petSpell) const {
    (void)pet;
    if (!data_) return false;
    auto first = [&](uint32_t s) { auto c = data_->spellChain.find(s); return c != data_->spellChain.end() && c->second.first ? c->second.first : s; };
    auto rank = [&](uint32_t s) { auto c = data_->spellChain.find(s); return c != data_->spellChain.end() ? c->second.rank : (uint8_t)1; };
    const uint32_t f = first(petSpell);
    for (uint32_t k : profiles_[0].petTaught)
        if (first(k) == f && rank(k) >= rank(petSpell)) return true;
    return false;
}

int32_t World::petTpCost(const Entity& pet, uint32_t petSpell) const {
    (void)pet;
    if (!data_) return 0;
    auto it = data_->petTp.find(petSpell);
    if (it == data_->petTp.end()) return 0;
    auto first = [&](uint32_t s) { auto c = data_->spellChain.find(s); return c != data_->spellChain.end() && c->second.first ? c->second.first : s; };
    int32_t spent = 0;
    const uint32_t f = first(petSpell);
    for (uint32_t k : profiles_[0].petTaught)
        if (first(k) == f) { auto t = data_->petTp.find(k); if (t != data_->petTp.end()) spent = std::max<int32_t>(spent, t->second.tp); }
    return (int32_t)it->second.tp - spent;
}

int32_t World::petTrainingPoints(const Entity& pet) const {
    const int32_t total = (int32_t)pet.level * std::max<int32_t>(0, (int32_t)pet.petLoyalty - 1);
    return total - profiles_[0].petTpUsed;
}

// P1: Pet::SetTP/GetDispTP - the field the Beast Training window reads. The remaining points are
// stored negated (remaining < 0, e.g. a fresh tame whose abilities cost more than loyalty 1 earns,
// sends -remaining; otherwise -(remaining + 1)).
uint32_t World::petTrainingPointsField(const Entity& pet) const {
    if (!pet.petHunter) return 0;
    const int32_t tp = petTrainingPoints(pet);
    return (uint32_t)(tp < 0 ? -tp : -(tp + 1));
}

// a teaching spell cast on the pet: SPELL_EFFECT_LEARN_PET_SPELL (the rank it replaces gives its points back)
uint8_t World::petTeach(Entity& pet, uint32_t teachSpell, uint32_t nowMs) {
    (void)nowMs;
    if (!data_ || !pet.petHunter) return 12;   // SPELL_FAILED_BAD_TARGETS
    auto tt = data_->petTeach.find(teachSpell);
    if (tt == data_->petTeach.end()) return 12;
    const uint32_t sp = tt->second;
    if (!petCanLearn(pet, sp)) return 12;
    if (petKnows(pet, sp)) return 12;
    const SpellInfo* si = data_->spellInfo(sp);
    if (si && si->spellLevel > pet.level) return 0x4F;   // SPELL_FAILED_LOWLEVEL
    const int32_t cost = petTpCost(pet, sp);
    if (cost < 0) return 12;   // HasTPForSpell: teaching a lower rank never refunds points or downgrades
    if (cost > petTrainingPoints(pet)) return 121;   // SPELL_FAILED_TRAINING_POINTS
    if (si && !(si->attributes & 0x40u)) {   // ACTIVE_SPELLS_MAX 4: distinct active chains, passives free,
        auto first0 = [&](uint32_t s) { auto c = data_->spellChain.find(s); return c != data_->spellChain.end() && c->second.first ? c->second.first : s; };
        std::vector<uint32_t> chains;
        for (uint32_t k : profiles_[0].petTaught) {
            const SpellInfo* ks = data_->spellInfo(k);
            if (ks && (ks->attributes & 0x40u)) continue;
            if (std::find(chains.begin(), chains.end(), first0(k)) == chains.end()) chains.push_back(first0(k));
        }
        if (chains.size() >= 4 && std::find(chains.begin(), chains.end(), first0(sp)) == chains.end())
            return 12;   // a fifth active would sit in the spellbook unusable
    }
    auto first = [&](uint32_t s) { auto c = data_->spellChain.find(s); return c != data_->spellChain.end() && c->second.first ? c->second.first : s; };
    CharacterProfile& pr = profiles_[0];
    const uint32_t f = first(sp);
    pr.petTaught.erase(std::remove_if(pr.petTaught.begin(), pr.petTaught.end(), [&](uint32_t k) { return first(k) == f; }), pr.petTaught.end());
    pr.petTaught.push_back(sp);
    pr.petTpUsed += cost;
    if (useSpellEngine()) {   // (the old rank's passive aura goes)
        UnitSpellState& st = spellState(pet);
        for (int i = st.auraCount - 1; i >= 0; --i)
            if (st.auras[i].passive && first(st.auras[i].spell) == f) { st.auras[i] = st.auras[--st.auraCount]; st.auras[st.auraCount] = EAura(); }
    }
    petLearnSpells(pet);
    petDirty_ = true;
    return 0;
}

// a new pet (or an older save's): its abilities (petcreateinfo_spell: the teaching spells of the beast; else what it
// casts), the points they take; the hunter learns the passive ones now, an active one as the pet uses it (10 %)
void World::initPetTraining(CharacterProfile& pr, uint32_t beastEntry, uint32_t level, bool fromTame) {
    pr.petTrained = true;
    pr.petTaught.clear();
    pr.petTpUsed = 0;
    petTeachPending_.clear();
    if (!data_) return;
    std::vector<uint32_t> spells;
    if (fromTame) {
        if (auto it = data_->petCreateSpells.find(beastEntry); it != data_->petCreateSpells.end())
            for (uint32_t s : it->second) {
                auto t = data_->petTeach.find(s);
                spells.push_back(t != data_->petTeach.end() ? t->second : s);
                if (t != data_->petTeach.end()) {
                    const SpellInfo* si = data_->spellInfo(t->second);
                    if (si && (si->attributes & 0x40u)) learnSpell(s, true);
                    else petTeachPending_[t->second] = s;
                }
            }
        if (spells.empty()) if (const CreatureExtra* x = data_->extraOf(beastEntry)) for (uint32_t s : x->spells) if (s && data_->petTp.count(s)) spells.push_back(s);
    } else {   // an older save's pet: what it knew (Growl, Claw / Bite at its level) - and the hunter can train those
        const CreatureExtra* x = data_->extraOf(beastEntry);
        spells.push_back(byLevel(kGrowl, 7, level));
        spells.push_back(clawFamily(x ? x->family : 0) ? byLevel(kClaw, 8, level) : byLevel(kBite, 8, level));
        for (uint32_t s : spells) if (auto t = data_->petTeachOf.find(s); t != data_->petTeachOf.end()) learnSpell(t->second, false);
    }
    if (std::find(spells.begin(), spells.end(), 2649u) == spells.end() && level >= 1) {   // every hunter pet growls (rank 1)
        bool growl = false;
        for (uint32_t s : spells) if (const SpellInfo* si = data_->spellInfo(s)) growl = growl || si->name == "Growl";
        if (!growl) spells.push_back(2649);
    }
    for (uint32_t s : spells) {
        if (!s || !data_->spellInfo(s)) continue;
        if (std::find(pr.petTaught.begin(), pr.petTaught.end(), s) != pr.petTaught.end()) continue;
        pr.petTaught.push_back(s);
        if (auto t = data_->petTp.find(s); t != data_->petTp.end()) pr.petTpUsed += t->second.tp;
    }
}

void World::petCheckLearning(Entity& pet, uint32_t spell) {
    if (petTeachPending_.empty() || !pet.petHunter) return;
    const Entity* owner = entity(pet.petOwner);
    if (!owner || !owner->self) return;
    auto it = petTeachPending_.find(spell);
    if (it == petTeachPending_.end()) return;
    if (rng_.below(100) < 10) {
        learnSpell(it->second, true);
        petTeachPending_.erase(it);
    }
}

}  // namespace offline
}  // namespace w3n

namespace w3n {
namespace offline {

// ================================================================= batch E: a hunter's pet's happiness and loyalty
// (vMaNGOS Pet::LooseHappiness every 7.5 s, TickLoyaltyChange every 12 s, ModifyLoyalty, GetCurrentFoodBenefitLevel,
// EffectFeedPet; the stable: WorldSession::HandleStablePet / HandleUnstablePet / HandleBuyStableSlot)
namespace {
constexpr uint32_t kHappinessMax = 1050000, kHappinessLevel = 333000;
constexpr uint32_t kLevelUpLoyalty[6] = {5500, 11500, 17000, 23500, 31000, 39500};
constexpr uint32_t kLevelStartLoyalty[6] = {2000, 4500, 7000, 10000, 13500, 17500};
// 1.12 CreatureFamily.dbc petFoodMask when the converter's safelocs.txt has none: meat 1, fish 2, cheese 4, bread 8,
// fungus 16, fruit 32, raw meat 64, raw fish 128
uint32_t defaultDiet(uint32_t family) {
    switch (family) {
        case 1: case 3: case 11: case 20: case 26: return 0x41;   // wolf, spider, raptor, scorpid, owl
        case 2: case 6: case 7: return 0xC3;                     // cat, crocolisk, carrion bird
        case 4: case 5: return 0xFF;                             // bear, boar
        case 8: return 0xBA;                                     // crab
        case 9: case 24: return 0x30;                            // gorilla, bat
        case 12: return 0x34;                                    // tallstrider
        case 21: return 0xB2;                                    // turtle
        case 25: return 0x61;                                    // hyena
        case 27: return 0x8E;                                    // wind serpent
        default: return 0x41;
    }
}
}  // namespace
uint32_t petLoyaltyStartPoints(uint8_t loyalty) { return kLevelStartLoyalty[std::max<int>(1, std::min<int>(loyalty, 6)) - 1]; }

void World::petModifyLoyalty(Entity& pet, int32_t add) {
    uint32_t lvl = std::max<uint32_t>(1, std::min<uint32_t>(6, pet.petLoyalty));
    if (lvl >= 6 && add + pet.petLoyaltyPts > (int32_t)kLevelUpLoyalty[5]) return;
    pet.petLoyaltyPts += add;
    if (pet.petLoyaltyPts < 0) {
        if (lvl > 1) { --lvl; pet.petLoyalty = (uint8_t)lvl; pet.petLoyaltyPts = (int32_t)kLevelStartLoyalty[lvl - 1]; }
        else {   // rebellious and out of loyalty: it runs away (SMSG_PET_BROKEN)
            pet.petLoyaltyPts = 0;
            Entity* owner = entity(pet.petOwner);
            if (owner) {
                emit(SimEvent::Message, owner->guid, pet.guid, 0, 0, 0, 0xE6);   // 0xE6: the pet ran away
                unsummonPet(*owner, false, now_);
            }
            return;
        }
    } else if (pet.petLoyaltyPts > (int32_t)kLevelUpLoyalty[lvl - 1] && lvl < 6) {
        ++lvl;
        pet.petLoyalty = (uint8_t)lvl;
        pet.petLoyaltyPts = (int32_t)kLevelStartLoyalty[lvl - 1];
    }
    petDirty_ = true;
    emit(SimEvent::Message, pet.petOwner, pet.guid, 0, 0, 0, 0xE7);   // 0xE7: the pet's happiness / loyalty fields
}

void World::petCareTick(Entity& p, uint32_t nowMs) {
    if (!p.petHunter || !p.alive()) return;
    Entity* owner = entity(p.petOwner);
    if (!owner || !owner->self) return;   // (the player's pet: the companions feed theirs themselves)
    if (!p.petHappyAt) { p.petHappyAt = nowMs + 7500; p.petLoyalAt = nowMs + 12000; }
    bool changed = false;
    if (p.petFeedLeft && nowMs >= p.petFeedAt) {   // Feed Pet Effect: happiness every 2 s
        p.petFeedAt = nowMs + 2000;
        --p.petFeedLeft;
        p.petHappiness = std::min(kHappinessMax, p.petHappiness + p.petFeedAmount);
        changed = true;
    }
    if (nowMs >= p.petHappyAt) {
        p.petHappyAt = nowMs + 7500;
        int32_t loss = (140 >> std::max<uint8_t>(1, p.petLoyalty)) * 125;   // 70/35/17/8/4 a minute
        if (inCombatWith(p)) loss = loss * 3 / 2;   // Pet::LooseHappiness: the pet's combat, not the hunter's
        p.petHappiness = p.petHappiness > (uint32_t)loss ? p.petHappiness - (uint32_t)loss : 0;
        changed = true;
    }
    if (nowMs >= p.petLoyalAt) {
        p.petLoyalAt = nowMs + 12000;
        const uint8_t st = petHappinessState(p);
        petModifyLoyalty(p, st == 2 ? 20 : st == 1 ? 10 : -20);
        if (!p.used) return;
    }
    if (changed) {
        CharacterProfile& pr = profileOfMutable(*owner);
        pr.petHappiness = p.petHappiness; pr.petLoyalty = p.petLoyalty; pr.petLoyaltyPts = p.petLoyaltyPts;
        emit(SimEvent::Message, owner->guid, p.guid, 0, 0, 0, 0xE7);
    }
}

// Spell::CheckCast for Feed Pet: a living pet, food of its diet, not too low a level (SPELL_FAILED_WRONG_PET_FOOD 0x86,
// FOOD_LOWLEVEL 0x2A in 1.12: here 108 / 43 as the engine's codes)
uint8_t World::feedPetCheck(int bagIndex) const {
    const CharacterProfile& p = profiles_[0];
    if (bagIndex < 0 || bagIndex >= p.bagCount || !player_) return 10;
    const Entity* pet = const_cast<World*>(this)->petOf(*player_);
    if (!pet || !pet->petHunter) return 61;   // NO_PET
    if (!pet->alive()) return 101;            // TARGETS_DEAD
    if (const_cast<World*>(this)->inCombatWith(*pet)) return 44;   // SPELL_FAILED_AFFECTING_COMBAT: no feeding mid-fight
    {   // EffectFeedPet checks range to the pet and line of sight (the generic cast targets the item)
        const float dx = pet->x - player_->x, dy = pet->y - player_->y, dz = pet->z - player_->z;
        if (dx * dx + dy * dy + dz * dz > 30.0f * 30.0f) return 84;   // SPELL_FAILED_OUT_OF_RANGE
        if (!const_cast<World*>(this)->lineOfSight(*player_, *pet)) return 70;   // SPELL_FAILED_LINE_OF_SIGHT
    }
    const ItemStats* is = data_ ? data_->itemStat(p.bag[bagIndex].entry) : nullptr;
    const ItemTemplate* it = data_ ? data_->item(p.bag[bagIndex].entry) : nullptr;
    const CreatureExtra* x = data_ ? data_->extraOf(pet->entry) : nullptr;
    if (!is || !it || !is->foodType || !x) return 108;
    auto fm = data_->petFoodMask.find(x->family);
    const uint32_t diet = fm != data_->petFoodMask.end() ? fm->second : defaultDiet(x->family);
    if (!(diet & (1u << (is->foodType - 1)))) return 108;   // WRONG_PET_FOOD
    if (pet->level > it->itemLevel + 14) return 43;           // FOOD_LOWLEVEL
    return 0;
}

void World::feedPetEffect(Entity& caster, uint32_t nowMs) {
    if (!caster.self || curItemTarget_ < 0 || curItemTarget_ >= 100) return;
    if (feedPetCheck(curItemTarget_)) return;
    Entity* pet = petOf(caster);
    const ItemTemplate* it = data_->item(profiles_[0].bag[curItemTarget_].entry);
    if (!pet || !it) return;
    const uint32_t lvl = pet->level;
    const uint32_t benefit = lvl <= it->itemLevel + 5 ? 35000 : lvl <= it->itemLevel + 10 ? 17000 : 8000;
    removeBagItemAt(curItemTarget_, 1);
    emit(SimEvent::Message, caster.guid, 0, 0, 0, 0, 0xEA);   // (the bags changed)
    pet->petFeedAmount = benefit;
    pet->petFeedLeft = 5;   // (Feed Pet Effect: 10 s, a tick every 2 s)
    pet->petFeedAt = nowMs + 2000;
    if (data_->spellInfo(1539)) castSpell(*pet, 1539, pet->guid, nullptr, nowMs, true, 0);   // (its aura, for the client)
}

// Pet::GetResetTalentsCost: 10s first (and again after a day), 50s, 1g, then +1g to a 10g cap
uint32_t World::petResetTalentsCost() const {
    const CharacterProfile& pr = profiles_[0];
    const uint32_t days = pr.petResetTime ? (uint32_t)std::max<int64_t>(0, (int64_t)std::time(nullptr) - (int64_t)pr.petResetTime) / 86400u : 1;
    if (pr.petResetCost < 1000 || days > 0) return 1000;
    if (pr.petResetCost < 5000) return 5000;
    if (pr.petResetCost < 10000) return 10000;
    return std::min<uint32_t>(100000, pr.petResetCost + 10000);
}

// HandlePetUnlearnOpcode: every taught spell goes, training points come back in full, the family's
// passives are relearned (petLearnSpells). False: no hunter pet out, nothing taught, or can't pay.
bool World::petUnlearn(uint32_t nowMs) {
    (void)nowMs;
    if (!player_) return false;
    Entity* pet = petOf(*player_);
    CharacterProfile& pr = profiles_[0];
    if (!pet || !pet->petHunter || pr.petTaught.empty()) return false;
    const uint32_t cost = petResetTalentsCost();
    if (player_->money < cost) return false;
    player_->money -= cost;
    pr.money = player_->money;
    pr.petTaught.clear();
    pr.petTpUsed = 0;
    pr.petResetCost = cost;
    pr.petResetTime = (uint32_t)std::time(nullptr);
    petTeachPending_.clear();
    petLearnSpells(*pet);
    petDirty_ = true;
    return true;
}

// ---- the stable: two slots to buy, a pet put away / taken out (the current one: the profile's pet)
// pack8 (P1): Pet::InitializeDefaultName - a hunter's (or summon) pet of a player owner is
// named for its CreatureFamily ("Cat"), falling back to the template name with no family row
// (an older conversion's safelocs.txt has no name column, so those pets keep the template name
// until a texts update - no reconvert is forced for this).
std::string WorldData::petDefaultName(uint32_t entry) const {
    if (const CreatureExtra* x = extraOf(entry); x && x->family)
        if (auto it = petFamilyName.find(x->family); it != petFamilyName.end() && !it->second.empty())
            return it->second;
    if (const CreatureTemplate* t = creature(entry)) return t->name;
    return "Pet";
}

uint32_t World::stableSlotPrice(uint8_t slot) const {
    if (data_) if (auto it = data_->stablePrices.find(slot); it != data_->stablePrices.end()) return it->second;
    return slot == 1 ? 500u : 5000u;   // (without the converter's StableSlotPrices.dbc)
}

// ValidateName's DBC patterns are regexes, but the Vita build is -fno-exceptions (and
// std::regex throws on a bad pattern / missing locale facet), so they run on this small
// Thompson-NFA matcher instead: literals, ., classes/ranges/negation, \d\w\s (+negations),
// groups, alternation, ^ $, and * + ? {n} {n,} {n,m}, case-insensitive. A pattern it
// cannot parse is skipped (upstream asserts at load; offline must not refuse every rename
// over one bad row). Names are at most 12 letters, so the simulation is trivially bounded.
struct NamePattern {
    struct Pred {   // one character test
        uint8_t kind = 0;   // 0 literal, 1 any, 2 class
        uint32_t lit = 0;
        bool neg = false;
        uint8_t sets = 0;   // bit0 digit, bit1 word, bit2 space (negated forms via negSets)
        uint8_t negSets = 0;
        std::vector<std::pair<uint32_t, uint32_t>> ranges;
        bool test(uint32_t cp) const {
            if (kind == 0) return cp == lit;
            if (kind == 1) return cp != '\n';
            bool in = false;
            for (const auto& r : ranges) if (cp >= r.first && cp <= r.second) in = true;
            const bool dig = cp >= '0' && cp <= '9';
            const bool word = dig || (cp >= 'a' && cp <= 'z') || cp == '_' || cp >= 0xC0;
            const bool space = cp == ' ' || cp == '\t' || cp == '\n' || cp == '\r';
            if ((sets & 1) && dig) in = true;
            if ((sets & 2) && word) in = true;
            if ((sets & 4) && space) in = true;
            if ((negSets & 1) && !dig) in = true;
            if ((negSets & 2) && !word) in = true;
            if ((negSets & 4) && !space) in = true;
            return neg ? !in : in;
        }
    };
    struct State {
        uint8_t kind = 0;   // 0 char, 1 split, 2 assert-start, 3 assert-end, 4 match
        Pred pred;
        int out = -1, out2 = -1;
    };
    std::vector<State> st;
    int start = -1;
    static uint32_t fold(uint32_t cp) {
        if (cp >= 'A' && cp <= 'Z') return cp + 32;
        if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 32;   // Latin-1 capitals
        if ((cp >= 0x391 && cp <= 0x3A1) || (cp >= 0x3A3 && cp <= 0x3AB)) return cp + 32;
        if (cp >= 0x410 && cp <= 0x42F) return cp + 32;   // Cyrillic capitals
        return cp;
    }
    int add(State s) { if (st.size() >= 16384) { ok = false; return 0; } st.push_back(std::move(s)); return (int)st.size() - 1; }
    // Parser over codepoints; a fragment is (start state, dangling out-slots to patch).
    struct Frag { int start; std::vector<std::pair<int, int>> outs; };   // (state, 0=out 1=out2)
    const std::vector<uint32_t>* p = nullptr;
    size_t at = 0;
    bool ok = true;
    uint32_t peek() const { return at < p->size() ? (*p)[at] : 0; }
    void patch(const Frag& f, int to) {
        for (const auto& o : f.outs) (o.second ? st[(size_t)o.first].out2 : st[(size_t)o.first].out) = to;
    }
    Frag chr(Pred pred) { State s; s.pred = std::move(pred); const int i = add(std::move(s)); return {i, {{i, 0}}}; }
    Frag eps() { State s; s.kind = 1; const int i = add(s); return {i, {{i, 0}}}; }   // split with one arm used
    Frag cat(Frag a, Frag b) { patch(a, b.start); return {a.start, std::move(b.outs)}; }
    Frag alt(Frag a, Frag b) {
        State s; s.kind = 1; s.out = a.start; s.out2 = b.start; const int i = add(s);
        a.outs.insert(a.outs.end(), b.outs.begin(), b.outs.end());
        return {i, std::move(a.outs)};
    }
    Frag star(Frag a, bool plus) {
        State s; s.kind = 1; s.out = a.start; const int i = add(s);
        patch(a, i);
        if (plus) return {a.start, {{i, 1}}};
        return {i, {{i, 1}}};
    }
    Frag quest(Frag a) {
        State s; s.kind = 1; s.out = a.start; const int i = add(s);
        a.outs.push_back({i, 1});
        return {i, std::move(a.outs)};
    }
    bool parseClass(Pred& pred) {   // at '[', consumes through ']'
        ++at; pred.kind = 2;
        if (peek() == '^') { pred.neg = true; ++at; }
        bool first = true;
        while (at < p->size() && (peek() != ']' || first)) {
            first = false;
            uint32_t lo = 0;
            if (peek() == '\\') {
                ++at; if (at >= p->size()) return false;
                const uint32_t e = (*p)[at++];
                if (e == 'd' || e == 'w' || e == 's') { pred.sets |= e == 'd' ? 1 : e == 'w' ? 2 : 4; continue; }
                if (e == 'D' || e == 'W' || e == 'S') { pred.negSets |= e == 'D' ? 1 : e == 'W' ? 2 : 4; continue; }
                lo = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e;
            } else lo = (*p)[at++];
            if (peek() == '-' && at + 1 < p->size() && (*p)[at + 1] != ']') {
                at += 2;
                uint32_t hi = (*p)[at - 1];
                if (hi == '\\') { if (at >= p->size()) return false; hi = (*p)[at++]; }
                pred.ranges.push_back({fold(lo), fold(hi)});
            } else pred.ranges.push_back({fold(lo), fold(lo)});
        }
        if (peek() != ']') return false;
        ++at;
        return true;
    }
    Frag parseAtom() {
        const uint32_t c = peek();
        if (c == '(') {
            ++at;
            if (peek() == '?') {   // (?:...) / (?i) and friends: flags carry no meaning here
                ++at;
                while (at < p->size() && peek() != ':' && peek() != ')') ++at;
                if (peek() == ')') { ++at; return eps(); }
                if (peek() != ':') { ok = false; return eps(); }
                ++at;
            }
            Frag f = parseAlt();
            if (peek() != ')') { ok = false; return f; }
            ++at;
            return f;
        }
        if (c == '[') { Pred pred; if (!parseClass(pred)) ok = false; return chr(std::move(pred)); }
        if (c == '^' || c == '$') {
            ++at; State s; s.kind = c == '^' ? 2 : 3; const int i = add(s); return {i, {{i, 0}}};
        }
        if (c == '.') { ++at; Pred pred; pred.kind = 1; return chr(pred); }
        if (c == '\\') {
            ++at; if (at >= p->size()) { ok = false; return eps(); }
            const uint32_t e = (*p)[at++];
            if (e == 'd' || e == 'w' || e == 's' || e == 'D' || e == 'W' || e == 'S') {
                Pred pred; pred.kind = 2;
                const uint32_t l = e >= 'A' && e <= 'Z' ? e + 32 : e;
                (e >= 'A' && e <= 'Z' ? pred.negSets : pred.sets) |= l == 'd' ? 1 : l == 'w' ? 2 : 4;
                return chr(pred);
            }
            Pred pred; pred.lit = fold(e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : e);
            return chr(pred);
        }
        if (c == '*' || c == '+' || c == '?' || c == '{' || c == '|' || c == ')' || c == 0) { ok = false; return eps(); }
        ++at; Pred pred; pred.lit = fold(c); return chr(pred);
    }
    // One atom with its quantifier. The atom's source span is re-parsed for {n,m} copies.
    Frag parseRepeat() {
        const size_t spanBegin = at;
        Frag f = parseAtom();
        if (!ok) return f;
        const size_t spanEnd = at;
        int lo = 1, hi = 1;   // hi -1: unbounded
        const uint32_t c = peek();
        if (c == '*') { ++at; lo = 0; hi = -1; }
        else if (c == '+') { ++at; lo = 1; hi = -1; }
        else if (c == '?') { ++at; lo = 0; hi = 1; }
        else if (c == '{') {
            size_t j = at + 1; long a = -1, b = -2;
            while (j < p->size() && (*p)[j] >= '0' && (*p)[j] <= '9') { a = (a < 0 ? 0 : a) * 10 + (long)((*p)[j] - '0'); ++j; }
            if (j < p->size() && (*p)[j] == ',') {
                ++j; b = -1;
                while (j < p->size() && (*p)[j] >= '0' && (*p)[j] <= '9') { b = (b < 0 ? 0 : b) * 10 + (long)((*p)[j] - '0'); ++j; }
            }
            if (a < 0 || j >= p->size() || (*p)[j] != '}' || a > 64 || b > 64 || (b >= 0 && b < a)) return f;   // not a quantifier: '{' is a literal next round
            at = j + 1; lo = (int)a; hi = b == -2 ? (int)a : (int)b;
        } else return f;
        if (peek() == '?') ++at;   // lazy marker: same language for a search
        const size_t afterQuant = at;   // {n,m} copies re-parse the atom span; restore past the quantifier after
        if (lo == 0 && hi == -1) return star(std::move(f), false);
        if (lo == 1 && hi == -1) return star(std::move(f), true);
        if (lo == 0 && hi == 1) return quest(std::move(f));
        // {n,m}: n copies, then (m-n) optional copies or a star. First copy is f itself.
        Frag out = lo > 0 ? std::move(f) : eps();
        for (int i = 1; i < lo && ok; ++i) { at = spanBegin; Frag g = parseAtom(); at = spanEnd; out = cat(std::move(out), std::move(g)); }
        if (hi < 0) {
            at = spanBegin; Frag g = parseAtom(); at = spanEnd;
            out = cat(std::move(out), star(std::move(g), false));
        } else for (int i = lo; i < hi && ok; ++i) {
            at = spanBegin; Frag g = parseAtom(); at = spanEnd;
            out = cat(std::move(out), quest(std::move(g)));
        }
        at = afterQuant;
        if (lo == 0 && hi == 0) return eps();
        return out;
    }
    Frag parseSeq() {
        Frag f = eps();
        bool any = false;
        while (at < p->size() && peek() != '|' && peek() != ')') {
            Frag g = parseRepeat();
            if (!ok) return f;
            f = any ? cat(std::move(f), std::move(g)) : std::move(g);
            any = true;
        }
        return f;
    }
    Frag parseAlt() {
        Frag f = parseSeq();
        while (ok && peek() == '|') { ++at; Frag g = parseSeq(); f = alt(std::move(f), std::move(g)); }
        return f;
    }
    bool compile(const std::vector<uint32_t>& pat) {
        if (pat.empty() || pat.size() > 512) return false;
        p = &pat; at = 0; ok = true; st.clear();
        Frag f = parseAlt();
        if (!ok || at != pat.size()) return false;
        State m; m.kind = 4; const int mi = add(m);
        patch(f, mi);
        start = f.start;
        return true;
    }
    bool search(const std::vector<uint32_t>& name) const {
        std::vector<uint32_t> folded;
        for (uint32_t cp : name) folded.push_back(fold(cp));
        for (size_t from = 0; from <= folded.size(); ++from) {
            std::vector<int> cur, next;
            std::vector<char> seen(st.size(), 0);
            auto closure = [&](std::vector<int>& list, int s, size_t pos, auto&& self) -> void {
                if (s < 0 || seen[(size_t)s]) return;
                seen[(size_t)s] = 1;
                const State& q = st[(size_t)s];
                if (q.kind == 1) { self(list, q.out, pos, self); self(list, q.out2, pos, self); }
                else if (q.kind == 2) { if (pos == 0) self(list, q.out, pos, self); }
                else if (q.kind == 3) { if (pos == folded.size()) self(list, q.out, pos, self); }
                else list.push_back(s);
            };
            closure(cur, start, from, closure);
            for (size_t pos = from;; ++pos) {
                for (int s : cur) if (st[(size_t)s].kind == 4) return true;
                if (pos >= folded.size()) break;
                next.clear();
                std::fill(seen.begin(), seen.end(), 0);
                for (int s : cur) {
                    const State& q = st[(size_t)s];
                    if (q.kind == 0 && q.pred.test(folded[pos])) closure(next, q.out, pos + 1, closure);
                }
                cur = next;
                if (cur.empty()) break;
            }
        }
        return false;
    }
};

// P1: ObjectMgr::CheckPetName - 2..12 letters (UTF-8 aware), no digits/spaces/punctuation, no
// three of the same letter running, then ValidateName: the NamesProfanity / NamesReserved DBC
// regex lists (pack8, safelocs X/Y; an older conversion has none and those reasons stay off),
// and (pack7, RSVN) not a reserved_name. The mixed-languages strictness check (isValidString)
// is still not ported.
uint8_t World::petNameInvalid(const std::string& name, const std::vector<std::string>* profane,
                              const std::vector<std::string>* reservedPatterns,
                              const std::unordered_set<std::string>* reserved) {
    std::vector<uint32_t> w;
    for (size_t i = 0; i < name.size();) {
        const uint8_t c = (uint8_t)name[i];
        uint32_t cp = 0; size_t len = 0;
        if (c < 0x80) { cp = c; len = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; len = 4; }
        else return 1;   // PET_NAME_INVALID (not UTF-8)
        if (i + len > name.size()) return 1;
        for (size_t k = 1; k < len; ++k) {
            const uint8_t cc = (uint8_t)name[i + k];
            if ((cc & 0xC0) != 0x80) return 1;
            cp = (cp << 6) | (cc & 0x3F);
        }
        w.push_back(cp);
        i += len;
    }
    if (w.size() > 12) return 4;   // PET_NAME_TOO_LONG
    if (w.size() < 2) return 3;    // PET_NAME_TOO_SHORT
    auto letter = [](uint32_t cp) {
        return (cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z') ||
               (cp >= 0xC0 && cp <= 0x24F && cp != 0xD7 && cp != 0xF7) ||   // Latin-1 / Latin Extended letters
               (cp >= 0x370 && cp <= 0x3FF) || (cp >= 0x400 && cp <= 0x4FF);   // Greek, Cyrillic
    };
    for (size_t i = 0; i < w.size(); ++i) {
        if (!letter(w[i])) return 1;   // PET_NAME_INVALID
        if (i >= 2 && w[i] == w[i - 1] && w[i] == w[i - 2]) return 11;   // PET_NAME_THREE_CONSECUTIVE
    }
    // ValidateName: profane first, then reserved, each pattern a case-insensitive regex
    // search; the DBC writes emacs anchors (\` \'), translated once each as vMaNGOS does.
    // A pattern that will not compile (or is not UTF-8) is skipped rather than refusing
    // every rename - upstream asserts at load, which offline must not do on player data.
    auto matchesAny = [&w](const std::vector<std::string>* patterns) {
        if (!patterns) return false;
        for (const std::string& raw : *patterns) {
            std::vector<uint32_t> pat;
            bool bad = false;
            for (size_t i = 0; i < raw.size() && !bad;) {
                const uint8_t c = (uint8_t)raw[i];
                uint32_t cp = 0; size_t len = 0;
                if (c < 0x80) { cp = c; len = 1; }
                else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; len = 2; }
                else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; len = 3; }
                else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; len = 4; }
                else { bad = true; break; }
                if (i + len > raw.size()) { bad = true; break; }
                for (size_t k = 1; k < len; ++k) {
                    const uint8_t cc = (uint8_t)raw[i + k];
                    if ((cc & 0xC0) != 0x80) { bad = true; break; }
                    cp = (cp << 6) | (cc & 0x3F);
                }
                if (!bad) { pat.push_back(cp); i += len; }
            }
            if (bad || pat.empty()) continue;
            auto anchorOnce = [&pat](uint32_t second, uint32_t repl) {
                for (size_t i = 0; i + 1 < pat.size(); ++i)
                    if (pat[i] == '\\' && pat[i + 1] == second) { pat[i] = repl; pat.erase(pat.begin() + (long)i + 1); return; }
            };
            anchorOnce('`', '^');
            anchorOnce('\'', '$');
            NamePattern np;   // exception-free matcher: the Vita build is -fno-exceptions
            if (np.compile(pat) && np.search(w)) return true;   // an unparseable pattern is skipped
        }
        return false;
    };
    if (matchesAny(profane)) return 7;            // PET_NAME_PROFANE
    if (matchesAny(reservedPatterns)) return 8;   // PET_NAME_RESERVED
    if (reserved && !reserved->empty()) {   // IsReservedName: lowercased compare (ASCII + Latin-1 capitals)
        std::string low = name;
        for (size_t i = 0; i < low.size(); ++i) {
            const uint8_t c = (uint8_t)low[i];
            if (c >= 'A' && c <= 'Z') low[i] = (char)(c + 32);
            else if (c == 0xC3 && i + 1 < low.size()) {   // U+00C0..U+00DE (except x) -> +0x20
                const uint8_t d = (uint8_t)low[i + 1];
                if (d >= 0x80 && d <= 0x9E && d != 0x97) low[i + 1] = (char)(d + 0x20);
            }
        }
        if (reserved->count(low)) return 8;   // PET_NAME_RESERVED
    }
    return 0;
}

uint8_t World::petNameInvalid(const std::string& name, const std::unordered_set<std::string>* reserved) {
    return petNameInvalid(name, nullptr, nullptr, reserved);
}

uint8_t World::buyStableSlot() {
    CharacterProfile& p = profiles_[0];
    if (!player_ || p.stableSlots >= 2) return 6;   // STABLE_ERR_STABLE
    const uint32_t price = stableSlotPrice((uint8_t)(p.stableSlots + 1));
    if (player_->money < price) return 1;            // STABLE_ERR_MONEY
    player_->money -= price;
    p.money = player_->money;
    ++p.stableSlots;
    return 0;
}

uint8_t World::stablePet(uint32_t nowMs) {
    CharacterProfile& p = profiles_[0];
    if (!player_ || !player_->alive()) return 6;
    if (Entity* pet = petOf(*player_)) { if (!pet->petHunter) return 6; recordPet(*player_); unsummonPet(*player_, true, nowMs); }
    if (!p.petEntry) return 6;
    int slot = -1;
    for (int i = 0; i < (int)p.stableSlots && i < 2; ++i) if (!p.stabled[(size_t)i].entry) { slot = i; break; }
    if (slot < 0) return 6;
    CharacterProfile::StabledPet& s = p.stabled[(size_t)slot];
    s.entry = p.petEntry; s.level = p.petLevel; s.xp = p.petXp; s.name = p.petName; s.hpPct = p.petDead ? 0 : p.petHpPct;
    s.happiness = p.petHappiness; s.loyalty = p.petLoyalty; s.loyaltyPts = p.petLoyaltyPts;
    s.trained = p.petTrained; s.taught = p.petTaught; s.tpUsed = p.petTpUsed;
    s.renamed = p.petRenamed; s.resetCost = p.petResetCost; s.resetTime = p.petResetTime;
    s.react = p.petReact; s.autocast = p.petAutocast;
    clearPetState(p);
    p.petEntry = 0; p.petLevel = 0; p.petXp = 0; p.petName.clear(); p.petDead = false; p.petHpPct = 100;
    p.petHappiness = 0; p.petLoyalty = 0; p.petLoyaltyPts = 0;
    p.petTrained = false; p.petTaught.clear(); p.petTpUsed = 0;
    p.petRenamed = false; p.petResetCost = 0; p.petResetTime = 0;
    petDirty_ = true;
    return 0;
}

// petNumber: 2 / 3 the stable's slots (1: the current pet). P1: the two opcodes differ -
// CMSG_UNSTABLE_PET refuses while a pet is summoned (stable or dismiss it first; a dismissed
// current pet still swaps, as vMaNGOS handles it), CMSG_STABLE_SWAP_PET needs a current pet.
uint8_t World::unstablePet(uint32_t petNumber, uint32_t nowMs, bool swap) {
    CharacterProfile& p = profiles_[0];
    if (!player_ || petNumber < 2 || petNumber > 3) return 6;
    CharacterProfile::StabledPet& s = p.stabled[petNumber - 2];
    if (!s.entry) return 6;
    if (swap && !p.petEntry) return 6;
    if (!swap) if (Entity* cur = petOf(*player_)) if (cur->petHunter) return 6;
    if (Entity* pet = petOf(*player_)) { if (!pet->petHunter) return 6; recordPet(*player_); unsummonPet(*player_, true, nowMs); }
    const CharacterProfile::StabledPet taken = s;
    s = CharacterProfile::StabledPet();
    if (p.petEntry) {   // (swap)
        s.entry = p.petEntry; s.level = p.petLevel; s.xp = p.petXp; s.name = p.petName; s.hpPct = p.petDead ? 0 : p.petHpPct;
        s.happiness = p.petHappiness; s.loyalty = p.petLoyalty; s.loyaltyPts = p.petLoyaltyPts;
        s.trained = p.petTrained; s.taught = p.petTaught; s.tpUsed = p.petTpUsed;
        s.renamed = p.petRenamed; s.resetCost = p.petResetCost; s.resetTime = p.petResetTime;
        s.react = p.petReact; s.autocast = p.petAutocast;
    }
    p.petReact = taken.react; p.petAutocast = taken.autocast; p.petStateEntry = taken.entry;
    p.petTrained = taken.trained; p.petTaught = taken.taught; p.petTpUsed = taken.tpUsed;
    p.petRenamed = taken.renamed; p.petResetCost = taken.resetCost; p.petResetTime = taken.resetTime;
    p.petEntry = taken.entry; p.petLevel = taken.level; p.petXp = taken.xp; p.petName = taken.name;
    p.petDead = taken.hpPct == 0; p.petHpPct = taken.hpPct ? taken.hpPct : 100;
    p.petHappiness = taken.happiness; p.petLoyalty = taken.loyalty; p.petLoyaltyPts = taken.loyaltyPts;
    if (!p.petDead) callHunterPet(*player_, nowMs);
    petDirty_ = true;
    return 0;
}

}  // namespace offline
}  // namespace w3n
