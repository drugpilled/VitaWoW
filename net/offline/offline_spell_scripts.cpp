// offline_spell_scripts.cpp — the parity pass: class spells the original scripts (vMaNGOS src/scripts/spells/*.cpp,
// SpellEffects EffectScriptEffect / EffectDummy, UnitAuraProcHandler's dummy procs). Without these the spells are empty
// shells in the DBC (a dummy effect, a script effect) or do only their flat base points.
//
//   warrior: Execute (base + rage x multiplier, all rage), Bloodthirst (attack power %), Shield Slam (+ block value),
//            Last Stand (30 % health)
//   rogue / druid: Eviscerate and Ferocious Bite (+3 % attack power a combo point; Bite: + energy x multiplier, all energy)
//   paladin: Judgement (the seal's judgement), Seal of Righteousness (holy damage a swing by weapon speed), Flash of Light
//            (its heal), Holy Shock (heal or damage), Judgement of Command (half unless stunned), Forbearance
//   priest: Power Word: Shield gives Weakened Soul, Holy Nova's heal
//   warlock: Life Tap (health for mana), Conflagrate (needs and uses up Immolate)
//   mage: Cold Snap (frost cooldowns end)
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kDummyAura = 4, kPeriodicDamage = 3, kPeriodicHeal = 8;
// vMaNGOS spell_item.cpp FirstAidScript: the bandages' First Aid spells (746 ... 24414)
bool isFirstAid(uint32_t id) {
    switch (id) {
        case 746: case 1159: case 3267: case 3268: case 7926: case 7927: case 10838: case 10839: case 18608: case 18610:
        case 20803: case 23567: case 23568: case 23569: case 23696: case 24412: case 24413: case 24414: return true;
        default: return false;
    }
}
uint32_t holyShockSpell(uint32_t id, bool heal) {
    switch (id) {
        case 20473: return heal ? 25914 : 25912;
        case 20929: return heal ? 25913 : 25911;
        case 20930: return heal ? 25903 : 25902;
        default: return 0;
    }
}
uint32_t holyNovaHeal(uint32_t id) {
    switch (id) {
        case 15237: return 23455; case 15430: return 23458; case 15431: return 23459;
        case 27799: return 27803; case 27800: return 27804; case 27801: return 27805;
        default: return 0;
    }
}
uint32_t sorDamageSpell(uint32_t seal) {
    switch (seal) {
        case 20154: case 21084: return 25742; case 20287: return 25740; case 20288: return 25739; case 20289: return 25738;
        case 20290: return 25737; case 20291: return 25736; case 20292: return 25735; case 20293: return 25713;
        default: return 0;
    }
}
bool isExecute(uint32_t id) { return id == 5308 || id == 20658 || id == 20660 || id == 20661 || id == 20662; }
bool isBloodthirst(uint32_t id) { return id == 23881 || id == 23892 || id == 23893 || id == 23894; }
bool isShieldSlam(uint32_t id) { return id == 23922 || id == 23923 || id == 23924 || id == 23925; }
bool isEviscerate(uint32_t id) { return id == 2098 || id == 6760 || id == 6761 || id == 6762 || id == 8623 || id == 8624 || id == 11299 || id == 11300 || id == 31016; }
bool isFerociousBite(uint32_t id) { return id == 22568 || id == 22827 || id == 22828 || id == 22829 || id == 31018; }
bool isLifeTap(uint32_t id) { return id == 1454 || id == 1455 || id == 1456 || id == 11687 || id == 11688 || id == 11689; }
bool isConflagrate(uint32_t id) { return id == 17962 || id == 18930 || id == 18931 || id == 18932; }
bool isJudgementOfCommandDamage(uint32_t id) { return id == 20467 || id == 20963 || id == 20964 || id == 20965 || id == 20966; }
bool isBubble(uint32_t id) { return id == 642 || id == 1020 || id == 498 || id == 5573 || id == 1022 || id == 5599 || id == 10278; }
bool isPowerWordShield(const SpellInfo& s) { return s.name == "Power Word: Shield"; }
}  // namespace

// ---- a cast that needs something first (OnCheckCast): 0 fine, else the SpellCastResult
uint8_t World::scriptCheckCast(Entity& caster, const SpellInfo& s, Entity* target) {
    if (s.name == "Tame Beast" && target) {   // P1: CheckTamingSpell before the channel, not after it
        if (uint8_t why = tameCheck(caster, *target)) {
            emit(SimEvent::Message, caster.guid, 0, 0, why, 0, 0xEE);   // SMSG_PET_TAME_FAILURE
            return 23;   // SPELL_FAILED_DONT_REPORT (the tame-failure packet says why)
        }
    }
    if (isConflagrate(s.id)) {   // Immolate of ours on the target
        if (!target) return 10;
        if (!hasAuraNamed(*target, "Immolate", caster.guid)) return 103;   // TARGET_AURASTATE
    }
    if (target && (s.id == 1495 || s.id == 14269 || s.id == 14270 || s.id == 14271) && target->guid != spellState(caster).reactiveTarget[1]) return 10;   // Mongoose Bite: only on who made you dodge
    if (target && (s.id == 19306 || s.id == 20909 || s.id == 20910) && target->guid != spellState(caster).reactiveTarget[2]) return 10;   // Counterattack: only on who made you parry
    if (s.name == "Swiftmend" && target && !hasAuraNamed(*target, "Rejuvenation") && !hasAuraNamed(*target, "Regrowth")) return 103;   // TARGET_AURASTATE
    if (isLifeTap(s.id)) {
        const int32_t cost = effectValue(caster, s, 0, 0) + (int32_t)(spellState(caster).dmgDone[5] * data_->bonusCoefficient(s, 0));
        if (caster.hp <= cost) return 29;   // SPELL_FAILED_FIZZLE (WarlockLifeTapScript::OnCheckCast)
    }
    if (isBubble(s.id) && target && hasAuraNamed(*target, "Forbearance")) return 103;
    if (s.id == 20577) {   // Cannibalize (Spell::SetTargetMap, CannibalizeObjectCheck): a humanoid or undead corpse, not friendly, in range
        const float range = std::max(5.0f, data_->rangeMax(s));
        const FactionTpl* cf = data_->factionTpl(caster.faction);
        bool found = false;
        for (Entity& o : pool_) {
            if (!o.used || o.objType != 3 || !o.dead || (o.creatureType != 6 && o.creatureType != 7)) continue;
            if (std::sqrt((o.x - caster.x) * (o.x - caster.x) + (o.y - caster.y) * (o.y - caster.y) + (o.z - caster.z) * (o.z - caster.z)) > range) continue;
            const FactionTpl* of = data_->factionTpl(o.faction);   // (FactionTemplateEntry::IsFriendlyTo, by the group masks)
            const bool friendly = o.faction == caster.faction || (cf && of && ((cf->friendlyMask & of->ourMask) || (cf->ourMask & of->friendlyMask)));
            if (!friendly) { found = true; break; }
        }
        if (!found) return 134;   // SPELL_FAILED_NO_EDIBLE_CORPSES
    }
    // the item scripts (spell_item.cpp)
    if (s.id == 2833 && curItemTargetEntry_)   // Heavy Armor Kit: not on an item below level 15
        if (const ItemTemplate* it = data_->item(curItemTargetEntry_); it && it->itemLevel < 15) return 43;   // SPELL_FAILED_LOWLEVEL
    if (s.id == 25860 && !hasAuraTypeRaw(caster, 78)) return 83;   // Reindeer Transformation: SPELL_FAILED_ONLY_MOUNTED
    if (s.id == 25720 && (caster.self || caster.bot) && !hasAuraFrom(caster, 25688)) return 103;   // Bag of Gold: Narain's Turban on
    if (s.id == 18153 && hasAuraFrom(caster, 18172)) return 40;   // Kodo Kombobulator: not with the quest credit on (ITEM_NOT_READY)
    if (s.id == 21050 && (!target || target->entry != 13016)) return 10;   // Melodious Rapture: a Deeprun Rat only
    if (s.id == 16072 && mapEvents_.count(3938)) return 60;   // Purify and Place Food: not while its map event already runs (SPELL_FAILED_NOT_READY)
    if (s.id == 26656 && hasAuraTypeRaw(caster, 78)) { dismount(caster, now_); return 23; }   // Black Qiraji tank: off the mount first (DONT_REPORT)
    return 0;
}

// ---- the value an effect works with (OnEffectExecute changing spell->damage)
int32_t World::scriptEffectValue(Entity& caster, const SpellInfo& s, int k, Entity* t, int32_t value) {
    UnitSpellState& st = spellState(caster);
    const float ap = (float)std::max(0, st.attackPower + st.apMods);
    if (k == 0 && isBloodthirst(s.id)) return (int32_t)(value * ap / 100.0f);
    if (k == 1 && isShieldSlam(s.id)) return value + (int32_t)blockValueOf(caster);
    if (k == 0 && isEviscerate(s.id) && t) return value + (int32_t)(ap * comboOn(caster, t->guid) * 0.03f);
    if (k == 0 && isFerociousBite(s.id) && t) {
        const int32_t energy = caster.powerType == 3 ? caster.power : 0;
        const int32_t v = value + (int32_t)(ap * comboOn(caster, t->guid) * 0.03f) + (int32_t)(energy * s.dmgMultiplier[k]);
        if (caster.powerType == 3) caster.power = 0;
        return v;
    }
    if (k == 0 && isJudgementOfCommandDamage(s.id) && t) {
        const UnitSpellState* ts = spellStateIf(*t);
        const bool stunned = (ts && ts->stunned) || t->stunnedUntilMs > now_;
        if (!stunned) return value / 2;
    }
    if (s.id == 20647 && k == 0 && caster.powerType == 1) caster.power = 0;   // Execute's damage spell takes all the rage
    if (s.id == 25599 && k == 0 && t)   // Rajaxx's Thundercrash (spell_rajaxx_thundercrash): half the victim's health, at least 200
        return std::max(200, t->hp / 2);
    return value;
}

// ---- dummy / script effects done here: true = handled (the engine's own effect is skipped)
bool World::scriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, int32_t value, uint32_t nowMs) {
    if (dragonScriptEffect(caster, s, k, t, nowMs)) return true;   // (Aura of Nature)
    if (mobsEplScriptEffect(caster, s, k, t, nowMs)) return true;  // (parity scripts: Smokey's explosives on the Mark of Detonation)
    if (mobsScriptEffect(caster, s, k, t, nowMs)) return true;     // (parity scripts: Attract Jubjub, the Dark Iron Mug)
    if (k == 0 && t && (s.id == 19411 || s.id == 20474)) {   // Magmadar's Lava Bomb (SpellEffects.cpp EffectDummy): the victim summons the bomb at their feet
        castSpell(*t, s.id == 19411 ? 20494 : 20495, t->guid, nullptr, nowMs, true, 0);
        return true;
    }
    if (s.id == 13535 && k == 0) {   // Tame Beast's end (SpellEffects.cpp 13535): 13481 at the channel's target
        Entity* beast = entity(spellState(caster).channelTarget);
        if (!beast && t && t != &caster) beast = t;
        if (!beast) return true;
        if (data_->spellInfo(13481) && castSpell(caster, 13481, beast->guid, nullptr, nowMs, true, 0) == 0) return true;
        tamePet(caster, *beast, nowMs);   // (a pack without 13481)
        return true;
    }
    if (k == 0 && isExecute(s.id) && t) {   // base + rage x multiplier -> 20647
        const int32_t rage = caster.powerType == 1 ? caster.power * 10 : 0;   // (rage in tenths, as the original's power)
        castCustom(caster, 20647, t->guid, value + (int32_t)(rage * s.dmgMultiplier[0]), nowMs);
        return true;
    }
    if (s.id == 12975 && k == 0) {   // Last Stand
        castCustom(caster, 12976, caster.guid, (int32_t)(caster.maxHp * 0.3f), nowMs);
        return true;
    }
    if (const uint32_t hs = holyShockSpell(s.id, true); hs && k == 0 && t) {   // Holy Shock: a friend is healed, a foe hurt
        castSpell(caster, holyShockSpell(s.id, !canAttack(caster, *t)), t->guid, nullptr, nowMs, true, 0);
        return true;
    }
    if (s.name == "Judgement" && s.effect[k] == 77 && t) {   // the seal's judgement (the seal's effect 2 base points + 1)
        UnitSpellState& st = spellState(caster);
        uint32_t judgement = 0, seal = 0;
        for (int i = 0; i < st.auraCount && !judgement; ++i) {
            const SpellInfo* a = data_->spellInfo(st.auras[i].spell);
            if (!a || a->name.rfind("Seal of", 0) != 0 || a->effect[2] != 6 || a->aura[2] != kDummyAura) continue;
            const int32_t id = a->basePoints[2] + 1;
            if (id > 1 && data_->spellInfo((uint32_t)id)) { judgement = (uint32_t)id; seal = a->id; }
        }
        if (judgement) {
            removeSpellAura(caster, seal, caster.guid);
            castSpell(caster, judgement, t->guid, nullptr, nowMs, true, 0);
        }
        return true;
    }
    if (s.effect[k] == 77 && s.name == "Flash of Light" && t && t->alive()) {   // its heal (19993 with the rank's value)
        castCustom(caster, 19993, t->guid, value, nowMs);
        return true;
    }
    if (s.effect[k] == 77 && s.name == "Holy Light" && t && t->alive()) {   // its heal (19968 with the rank's value) and Blessing of Light's flat bonus
        int32_t v = value;
        if (const UnitSpellState* ts = spellStateIf(*t))
            for (int i = 0; i < ts->auraCount; ++i)
                if (const SpellInfo* bl = data_->spellInfo(ts->auras[i].spell); bl && bl->name.find("Blessing of Light") != std::string::npos) v += ts->auras[i].amount[0];
        castCustom(caster, 19968, t->guid, v, nowMs);
        return true;
    }
    if (s.effect[k] == 77 && s.name.rfind("Create Healthstone", 0) == 0 && caster.self) {   // the stone by rank, bigger with Improved Healthstone
        static const struct { const char* tag; uint32_t item, better[2]; } kStones[] = {
            {"(Minor)", 5512, {19004, 19005}}, {"(Lesser)", 5511, {19006, 19007}}, {"(Greater)", 5510, {19010, 19011}},
            {"(Major)", 9421, {19012, 19013}}, {"", 5509, {19008, 19009}}};
        for (const auto& st : kStones) {
            if (*st.tag ? s.name.find(st.tag) == std::string::npos : s.name != "Create Healthstone") continue;
            uint32_t item = st.item;
            if (knows(caster, 18693)) item = st.better[1];
            else if (knows(caster, 18692)) item = st.better[0];
            addItemToPlayer(item, 1, nowMs);
            break;
        }
        return true;
    }
    if (s.id == 14185 && k == 0) {   // Preparation (EffectDummy 14185): the rogue abilities with a cooldown are ready (SpellFamily rogue, a recovery time)
        UnitSpellState& st = spellState(caster);
        for (auto it = st.cooldownEnd.begin(); it != st.cooldownEnd.end();) {
            const SpellInfo* c = data_->spellInfo(it->first);
            if (c && c->family == 8 && (c->recoveryTime > 0 || c->categoryRecoveryTime > 0)) it = st.cooldownEnd.erase(it);
            else ++it;
        }
        st.categoryEnd.clear();
        emit(SimEvent::Message, caster.guid, 0, s.id, 0, 0, 0xF5);
        return true;
    }
    if (s.name == "Readiness" && k == 0) {   // the hunter's cooldowns end (all but its own)
        UnitSpellState& st = spellState(caster);
        for (auto it = st.cooldownEnd.begin(); it != st.cooldownEnd.end();) {
            const SpellInfo* c = data_->spellInfo(it->first);
            if (c && c->family == 9 && c->id != s.id) it = st.cooldownEnd.erase(it);
            else ++it;
        }
        st.categoryEnd.clear();
        emit(SimEvent::Message, caster.guid, 0, s.id, 0, 0, 0xF5);
        return true;
    }
    if (k == 0 && t && t->alive() && (s.id == 8026 || s.id == 8028 || s.id == 8029 || s.id == 8248 || s.id == 8253 || s.id == 10445 ||
                                      s.id == 10523 || s.id == 16343 || s.id == 16344 || s.id == 16389)) {   // Flametongue Weapon's proc (ShamanFlametongueProcDummyScript)
        // (spell damage x 3.85 + the rank's points) x weapon speed / 100, as the 10444 fire damage (the totem's proc has no weapon: its speed is 1)
        const CharacterProfile* pr = (caster.self || caster.bot) ? &profileOf(caster) : nullptr;
        const ItemTemplate* wpn = pr ? data_->item(pr->equipment[15]) : nullptr;
        const float speed = wpn && wpn->delayMs ? (float)wpn->delayMs / 1000.0f : 1.0f;
        const float sd = (float)spellState(caster).dmgDone[2];
        const float total = ((float)value + 3.85f * sd) * 0.01f * speed;
        castCustom(caster, 10444, t->guid, std::max(0, (int32_t)(total + (float)rng_.below(1000000) / 1000000.0f)), nowMs);   // rand_dither
        return true;
    }
    if (s.id == 18788 && k == 0 && t) {   // Demonic Sacrifice (WarlockDemonicSacrificeScript): the demon's gift, then it dies (the effect goes on)
        const uint32_t buff = t->entry == 416 ? 18789 : t->entry == 417 ? 18792 : t->entry == 1860 ? 18790 : t->entry == 1863 ? 18791 : 0;
        if (buff) castSpell(caster, buff, caster.guid, nullptr, nowMs, true, 0);
        return false;
    }
    if ((s.id == 1856 || s.id == 1857 || s.id == 27617) && k == 1 && t) {   // Vanish (RogueVanishScript): roots, snares and Hunter's Mark / Mind Vision go, then the best Stealth
        UnitSpellState& vs = spellState(*t);
        for (int i = vs.auraCount - 1; i >= 0; --i) {
            bool strip = false;
            for (int j = 0; j < 3; ++j)
                if ((vs.auras[i].effMask & (1 << j)) && (vs.auras[i].type[j] == 26 || vs.auras[i].type[j] == 33 || vs.auras[i].type[j] == 68)) strip = true;
            if (strip) removeEngineAura(*t, i, false, nowMs);
        }
        for (uint32_t st : {1787u, 1786u, 1785u, 1784u})
            if (knowsWholeSpell(st) || knows(*t, st)) { castSpell(*t, st, t->guid, nullptr, nowMs, true, 0); break; }
        return true;
    }
    if (s.id == 5229 && k == 1 && t) {   // Enrage (DruidEnrageScript): the base armor drops 27% in Bear Form, 16% in Dire Bear Form
        castCustom(*t, 25503, t->guid, hasAura(*t, 9634) ? -16 : -27, nowMs);
        return false;
    }
    if (s.id == 20577 && k == 0) {   // Cannibalize (CannibalizeSpellScript): the eating aura on the caster
        castSpell(caster, 20578, caster.guid, nullptr, nowMs, true, 0);
        return true;
    }
    if (s.id == 24531 && k == 0) {   // Refocus: the cooldowns of Aimed Shot, Multi-Shot, Volley and Arcane Shot end (HunterRefocusScript)
        UnitSpellState& st = spellState(caster);
        for (auto it = st.cooldownEnd.begin(); it != st.cooldownEnd.end();) {
            const SpellInfo* c = data_->spellInfo(it->first);
            if (c && c->family == 9 && c->id != s.id && (c->familyFlags & (0x800ull | 0x1000ull | 0x2000ull | 0x20000ull))) it = st.cooldownEnd.erase(it);
            else ++it;
        }
        emit(SimEvent::Message, caster.guid, 0, s.id, 0, 0, 0xF5);
        return true;
    }
    if (k == 0 && isLifeTap(s.id)) {   // health -> mana (Improved Life Tap: its dummy aura's percent more)
        UnitSpellState& st = spellState(caster);
        const int32_t dmg = std::max(0, value + (int32_t)(st.dmgDone[5] * data_->bonusCoefficient(s, 0)));
        if (caster.hp > dmg) {
            caster.hp -= dmg;
            int32_t mana = dmg;
            for (int i = 0; i < st.auraCount; ++i) {
                const SpellInfo* a = data_->spellInfo(st.auras[i].spell);
                if (a && a->name == "Improved Life Tap")
                    for (int j = 0; j < 3; ++j) if (a->aura[j] == kDummyAura) mana = (st.auras[i].amount[j] + 100) * mana / 100;
            }
            if (caster.powerType == 0) caster.power = std::min<int32_t>((int32_t)caster.maxPower, caster.power + mana);
            emit(SimEvent::PowerChanged, caster.guid, 0, 0, caster.power);
            emit(SimEvent::Heal, caster.guid, caster.guid, s.id, 0, 0);   // (the health field)
        }
        return true;
    }
    if (s.name == "Cold Snap" && k == 0) {   // the cooldowns of the mage's frost spells end
        UnitSpellState& st = spellState(caster);
        for (auto it = st.cooldownEnd.begin(); it != st.cooldownEnd.end();) {
            const SpellInfo* c = data_->spellInfo(it->first);
            if (c && c->family == 3 && c->school == 4 && c->id != s.id) it = st.cooldownEnd.erase(it);
            else ++it;
        }
        emit(SimEvent::Message, caster.guid, 0, s.id, 0, 0, 0xF5);   // 0xF5: cooldowns cleared (the client's bar)
        return true;
    }
    (void)nowMs;
    return false;
}

// ---- the item scripts (vMaNGOS spell_item.cpp OnEffectExecute): any effect; true = the engine's effect is skipped
bool World::scriptItemEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs) {
    const bool player = caster.self || caster.bot;
    auto chance = [&](uint32_t pct) { return rng_.below(100) < pct; };
    switch (s.id) {
        case 8063:   // Deviate Fish: one of six on the eater
            if (k != 0 || !player) return k == 0;
            { static const uint32_t kFish[] = {8064, 8065, 8066, 8067, 8068, 8070};
              castSpell(caster, kFish[rng_.below(6)], caster.guid, nullptr, nowMs, true, 0); }   // Sleepy, Invigorate, Shrink, Party Time!, Healthy Spirit, Rejuvenation
            return true;
        case 8213: {   // Cooked Deviate Fish (after 1.5: ninja or pirate, by gender)
            if (k != 0 || !player) return k == 0;
            const bool male = profileOf(caster).gender == 0;
            castSpell(caster, rng_.below(2) ? (male ? 8221u : 8222u) : (male ? 8219u : 8220u), caster.guid, nullptr, nowMs, true, 0);   // Yaaarrrr / Flip Out
            return true;
        }
        case 16589: {   // Noggenfogger Elixir: skeleton 60 %, smaller 20 %, slow fall 20 %
            if (k != 0 || !player) return k == 0;
            const uint32_t r = 1 + rng_.below(10);
            castSpell(caster, r <= 2 ? 16595u : r <= 4 ? 16593u : 16591u, caster.guid, nullptr, nowMs, true, 0);
            return true;
        }
        // WoWVita: the holidays' items (vMaNGOS Spell::EffectDummy / EffectScriptEffect)
        case 24930:   // Hallow's End Treat (Hallow's End Candy): one of the four candies on the eater
            if (k != 0) return true;
            { static const uint32_t kCandy[] = {24924, 24925, 24926, 24927};
              castSpell(caster, kCandy[rng_.below(4)], caster.guid, nullptr, nowMs, true, 0); }
            return true;
        case 26678:   // Bag of Candies (Create Heart Candy): one of the eight heart candies
            if (k != 0) return true;
            { static const uint32_t kHearts[] = {26668, 26670, 26671, 26672, 26673, 26674, 26675, 26676};
              castSpell(caster, kHearts[rng_.below(8)], caster.guid, nullptr, nowMs, true, 0); }
            return true;
        case 27657:   // Check end, Valentine: once Love is in the Air is over, its auras go
            if (k == 0 && !gameEventActive(8))
                for (uint32_t a : {26870u, 27742u, 26869u, 27654u, 27741u}) removeAurasOf(caster, a, nowMs);   // Amorous timers, Amorous, Love is in the Air (Test)
            return true;
        // the Hallowed Wands (vMaNGOS Spell::EffectScriptEffect): the costume for the target's gender, Random Costume one of the
        // seven wands' spells; the costumes themselves are SPELL_AURA_TRANSFORM (World::recalcStats)
        case 24717: case 24718: case 24719: case 24737: {   // Pirate, Ninja, Leper Gnome, Ghost Costume
            if (k != 0) return true;
            Entity& who = t ? *t : caster;
            const bool male = engineChar(who) ? profileOf(who).gender == 0 : true;
            uint32_t costume = 0;
            switch (s.id) {
                case 24717: costume = male ? 24708u : 24709u; break;   // Halloween Pirate Captain / Female
                case 24718: costume = male ? 24711u : 24710u; break;   // Male / Female Dark Assassin
                case 24719: costume = male ? 24712u : 24713u; break;   // Leper Gnome
                default: costume = male ? 24735u : 24736u; break;      // Halloween Male / Female Ghost
            }
            castSpell(caster, costume, who.guid, nullptr, nowMs, true, 0);
            return true;
        }
        case 24194: case 24195: {   // Uther's / Grom's Tribute (Honoring a Hero): the race's wreath spell, which places it and completes the quest
            if (k != 0) return true;
            if (!engineChar(caster)) return true;
            const uint8_t race = profileOf(caster).race;
            uint32_t tribute = 0;
            if (s.id == 24194) tribute = race == 1 ? 24105u : race == 7 ? 24106u : race == 3 ? 24107u : race == 4 ? 24108u : 0u;   // Human, Gnome, Dwarf, Night Elf
            else tribute = race == 8 ? 24101u : race == 6 ? 24102u : race == 5 ? 24103u : race == 2 ? 24104u : 0u;                // Troll, Tauren, Forsaken, Orc
            if (tribute) castSpell(caster, tribute, caster.guid, nullptr, nowMs, true, 0);
            return true;
        }
        case 24720: {   // Random Costume
            if (k != 0) return true;
            static const uint32_t kWands[] = {24717, 24741, 24724, 24719, 24718, 24737, 24733};
            castSpell(caster, kWands[rng_.below(7)], t ? t->guid : caster.guid, nullptr, nowMs, true, 0);
            return true;
        }
        case 25860:   // Reindeer Transformation: a mounted caster becomes a reindeer as fast as its mount
            if (k != 0) return true;
            if (!hasAuraOfType(caster, 78)) return true;   // SPELL_AURA_MOUNTED
            {
                const bool fast = auraTypeSum(caster, 32) >= 100;   // SPELL_AURA_MOD_INCREASE_MOUNTED_SPEED: an epic mount (run speed x2)
                dismount(caster, nowMs);
                castSpell(caster, fast ? 25859u : 25858u, caster.guid, nullptr, nowMs, true, 0);   // 100 % / 60 % ground Reindeer
            }
            return true;
        case 15712:   // Linken's Boomerang: the disarm 1 in 31, the knockdown 1 in 11
            if (k == 1) return rng_.below(31) != 0;
            if (k == 2) return rng_.below(11) != 0;
            return false;
        case 6410:   // Scorpid Surprise: the poison sac 1 in 11
            return k == 1 && rng_.below(11) != 0;
        case 29284:   // Brittle Armor (Zandalarian Hero Badge)
            if (k == 0 && t) castSpell(caster, 24575, t->guid, nullptr, nowMs, true, 0);
            return true;
        case 29286:   // Mercurial Shield (Petrified Scarab)
            if (k == 0 && t) castSpell(caster, 26464, t->guid, nullptr, nowMs, true, 0);
            return true;
        case 23442:   // Dimensional Ripper - Everlook: 4 in 12 an evil twin, 1 in 12 on fire (the teleport goes on)
            if (k == 0) {
                const uint32_t r = rng_.below(120);
                if (r >= 70) castSpell(caster, r < 100 ? 23445u : 23449u, caster.guid, nullptr, nowMs, true, 0);
            }
            return false;
        case 8342:   // Goblin Jumper Cables: 67 % they fail and shock the user
            if (k == 0 && chance(67)) { castSpell(caster, 8338, caster.guid, nullptr, nowMs, true, 0); return true; }
            return false;
        case 22999:   // Goblin Jumper Cables XL: 50 %
            if (k == 0 && chance(50)) { castSpell(caster, 23055, caster.guid, nullptr, nowMs, true, 0); return true; }
            return false;
        case 5166:   // Harvest Silithid Egg (Digging Claw): no hatchling beside another, else 1 in 5
            if ((k == 1 || k == 2) && s.miscValue[k]) {
                for (const Entity& o : pool_)
                    if (o.used && o.objType == 3 && o.alive() && o.entry == (uint32_t)s.miscValue[k] &&
                        (o.x - caster.x) * (o.x - caster.x) + (o.y - caster.y) * (o.y - caster.y) + (o.z - caster.z) * (o.z - caster.z) <= 100.0f) return true;
                return !chance(20);
            }
            return false;
        case 11759: case 11760: case 11761:   // Tanaris field sampling: half the samples are good
            return k == 0 && !chance(50);
        case 26374: {   // Elune's Candle: an Omen gets a random firework, a Minion of Omen 26624, the rest 26636
            if (k != 0) return false;
            static const uint32_t kOmen[] = {26622, 26623, 26624, 26625, 26649};
            uint32_t sp = 26636;
            if (t && t->entry == 15467) sp = kOmen[rng_.below(5)];
            else if (t && t->entry == 15466) sp = 26624;
            castSpell(caster, sp, t ? t->guid : 0, nullptr, nowMs, true, 0);
            return true;
        }
        case 17770:   // Wolfshead Helm: the energy
            if (k == 0) castSpell(caster, 29940, caster.guid, nullptr, nowMs, true, 0);
            return true;
        case 13278:   // Gnomish Death Ray: the channel starts the ray on its user (GDRChannelScript)
            if (k == 1) {
                if (t) gdr_[caster.guid] = GdrState{t->guid, 0};
                castSpell(caster, 13493, caster.guid, nullptr, nowMs, true, 0);
                return true;
            }
            return false;
        default: return false;
    }
}

// ---- after a spell landed (OnHit / OnSuccessfulFinish)
void World::scriptAfterHit(Entity& caster, const SpellInfo& s, Entity* t, uint32_t nowMs) {
    if (t && isPowerWordShield(s)) castSpell(caster, 6788, t->guid, nullptr, nowMs, true, 0);   // Weakened Soul
    if (t && isBubble(s.id)) castSpell(caster, 25771, t->guid, nullptr, nowMs, true, 0);     // Forbearance
    if (t && isFirstAid(s.id) && !unitMechanicImmune(*t, s)) castSpell(caster, 11196, t->guid, nullptr, nowMs, true, 0);   // Recently Bandaged (FirstAidScript)
    if (s.id == 2687) caster.lastDamageMs = nowMs;   // Bloodrage (WarriorBloodrageScript): SetInCombatState on the caster
    if (const uint32_t h = holyNovaHeal(s.id))  castSpell(caster, h, caster.guid, nullptr, nowMs, true, 0);
    if (isConflagrate(s.id) && t)
        if (UnitSpellState* ts = spellStateIfMutable(*t))
            for (int i = 0; i < ts->auraCount; ++i) {
                const SpellInfo* a = data_->spellInfo(ts->auras[i].spell);
                if (a && a->name == "Immolate" && ts->auras[i].caster == caster.guid) { removeEngineAura(*t, i, false, nowMs); break; }
            }
}

// ---- dummy aura procs (UnitAuraProcHandler): Seal of Righteousness
bool World::scriptDummyProc(Entity& owner, Entity& victim, const EAura& a, int k, const SpellInfo& s, uint32_t nowMs) {
    // (owner: the unit whose aura it is; victim: the other side of the hit)
    if ((s.id == 12292 || s.id == 18765) && k == 0 && victim.alive() && owner.alive()) {   // Sweeping Strikes (UnitAuraProcHandler): the blow is repeated on another enemy beside the victim
        if (curProcAmount_ <= 1) return false;   // (a hit that did no damage - Rend - does not)
        if (curProcSpell_ && (curProcSpell_->id == 26654 || curProcSpell_->id == 12723)) return false;
        const float radius = (curProcSpell_ && curProcSpell_->id == 1680) ? 8.0f : 5.0f;   // (Whirlwind's own radius is not in its data: 8 yd)
        std::vector<Entity*> cand;
        for (Entity& o : pool_)
            if (o.used && o.alive() && o.guid != victim.guid && o.guid != owner.guid && isEnemyOf(owner, o) &&
                std::hypot(o.x - victim.x, o.y - victim.y) <= radius + o.boundingRadius) cand.push_back(&o);
        if (cand.empty()) return false;
        Entity* tgt = cand[rng_.below((uint32_t)cand.size())];
        // the first victim's armor is taken back out so the second one's own armor decides (CalcArmorReducedDamage)
        const float armor = (float)victim.armor;
        const float keep = 1.0f - std::min(0.75f, armor / (armor + 400.0f + 85.0f * owner.level));
        const int32_t bp = std::max(1, (int32_t)((float)curProcAmount_ / std::max(0.25f, keep)));
        const bool exec = curProcSpell_ && curProcSpell_->id == 20647;
        const bool vLow = victim.hp * 100 <= victim.maxHp * 20, tLow = tgt->hp * 100 <= tgt->maxHp * 20;
        if (exec && vLow && !tLow && data_->spellInfo(26654)) castSpell(owner, 26654, tgt->guid, nullptr, nowMs, true, 0);   // a plain swing's worth
        else castCustom(owner, 12723, tgt->guid, bp, nowMs);
        return true;
    }
    if (s.id == 20230 && victim.alive() && owner.alive()) {   // Retaliation: the blow is answered (22858)
        castSpell(owner, 22858, victim.guid, nullptr, nowMs, true, 0);
        return true;
    }
    if (s.name == "Vampiric Embrace" && a.caster == victim.guid && curProcSpell_ && curProcSpell_->school == 5 && curProcAmount_ > 0 && victim.alive()) {   // damage taken by the target heals the priest (and the party)
        // (vMaNGOS: CastCustomSpell(pVictim, 15290, amount) - 15290 heals all party members around the priest)
        const int32_t pct = a.amount[0] > 0 ? a.amount[0] : 20;
        castCustom(victim, 15290, victim.guid, std::max(1, curProcAmount_ * pct / 100), nowMs);
        return true;
    }
    if (s.name == "Combustion" && s.aura[k] == 4 && curProcSpell_ && curProcSpell_->school == 2 && owner.alive()) {   // fire spells stack 10 % crit; a crit ends it
        // (a crit has already used its charge: at the last one both go, otherwise the stack grows)
        if ((curProcEx_ & 0x2) && a.charges == 0) { removeSpellAura(owner, 28682, 0); removeSpellAura(owner, s.id, 0); }
        else castSpell(owner, 28682, owner.guid, nullptr, nowMs, true, 0);
        return true;
    }
    if (s.name.rfind("Master of Elements", 0) == 0 && (curProcEx_ & 0x2) && curProcSpell_ && (curProcSpell_->school == 2 || curProcSpell_->school == 4) && owner.powerType == 0) {   // a crit gives mana back
        const int32_t pct = a.amount[0] > 0 ? a.amount[0] : 10;
        const int32_t cost = (int32_t)curProcSpell_->manaCost + (int32_t)(spellState(owner).baseMana * curProcSpell_->manaCostPct / 100);
        owner.power = std::min<int32_t>((int32_t)owner.maxPower, owner.power + cost * pct / 100);
        emit(SimEvent::PowerChanged, owner.guid, 0, 0, owner.power);
        return true;
    }
    // vMaNGOS HandleDummyAuraProc (9799 / 25988): only a crit by a magic spell (DmgClass MAGIC, not weapon specials); the share is
    // a.amount % of the damage, at most half the owner's max health; 25997 is a holy spell (school 1)
    if (s.name == "Eye for an Eye" && k == 0 && (curProcEx_ & 0x2) && curProcSpell_ && curProcSpell_->dmgClass == 1 && curProcAmount_ > 0 && victim.alive() && owner.alive()) {
        const int32_t share = std::min<int32_t>(std::max(1, curProcAmount_ * a.amount[0] / 100), (int32_t)owner.maxHp / 2);
        engineDamage(owner, victim, share, 25997, 1, nowMs, 0, false);
        return true;
    }
    if (s.name.rfind("Magic Absorption", 0) == 0 && k == 0 && owner.powerType == 0 && owner.alive() && owner.maxPower) {   // a harmful spell taken gives mana back
        owner.power = std::min<int32_t>((int32_t)owner.maxPower, owner.power + std::max(1, (int32_t)owner.maxPower * std::max(1, a.amount[0]) / 100));
        emit(SimEvent::PowerChanged, owner.guid, 0, 0, owner.power);
        return true;
    }
    const uint32_t dmgSpell = sorDamageSpell(s.id);
    if (!dmgSpell || k != 0 || !victim.alive() || !engineChar(owner)) return false;
    // min / max by the main-hand weapon's speed (1.5 - 4.0 s): amount / 87 .. amount / 25
    const ItemTemplate* w = data_->item(profileOf(owner).equipment[15]);
    const float speed = (w && w->delayMs ? w->delayMs : 2000) / 1000.0f;
    const float amount = (float)a.amount[0];
    const float minD = amount / 87.0f, maxD = amount / 25.0f;
    float d = (maxD - minD) * ((std::min(4.0f, std::max(1.5f, speed)) - 1.5f) / 2.5f) + minD;
    d = applySpellMod(owner, s, 8, d);   // Improved Seal of Righteousness (SPELLMOD_ALL_EFFECTS)
    {   // CalculateCustomCoefficient: Seal of Righteousness 0.10 of the spell power with a one-handed weapon, 0.125 with a two-handed
        const SpellInfo* ds = data_->spellInfo(dmgSpell);
        const float coef = (w && w->inventoryType == 17) ? 0.125f : 0.10f;
        const float pen = ds && ds->bonusCoef[0] < 0.0f && ds->spellLevel > 0 && ds->spellLevel <= 20 ? 1.0f - (20.0f - (float)ds->spellLevel) * 0.0375f : 1.0f;
        d += spellState(owner).dmgDone[1] * coef * pen;
    }
    castCustom(owner, dmgSpell, victim.guid, std::max(1, (int32_t)std::lround(d)), nowMs);
    return true;
}

// Ignite (vMaNGOS spell_mage.cpp MageIgniteScript): a fire crit puts 4 / 8 / 12 / 16 / 20 % of the damage on the target as a
// damage over time (12654, 2 ticks); another crit adds to the tick damage (up to 5 stacks) and renews it, unless every tick
// has run (then it is applied afresh)
int World::igniteRank(uint32_t spell) {
    switch (spell) { case 11119: return 1; case 11120: return 2; case 12846: return 3; case 12847: return 4; case 12848: return 5; default: return 0; }
}
void World::igniteProc(Entity& owner, Entity& victim, uint32_t talentSpell, int32_t damage, uint32_t nowMs) {
    const int rank = igniteRank(talentSpell);
    if (!rank || damage <= 0 || !victim.alive()) return;
    const SpellInfo* dot = data_->spellInfo(12654);
    if (!dot) return;
    const int32_t bp = (int32_t)(0.04f * (float)rank * (float)damage);
    UnitSpellState& vs = spellState(victim);
    for (int i = 0; i < vs.auraCount; ++i) {
        EAura& a = vs.auras[i];
        if (a.spell != 12654 || a.caster != owner.guid) continue;
        const uint32_t period = std::max<uint32_t>(1, a.period[0]);
        const uint32_t dur = a.durationMs ? a.durationMs : data_->durationMs(*dot, owner.level);
        const uint32_t ticks = (nowMs - a.startMs) / period, maxTicks = dur / period;
        if (ticks >= maxTicks) { removeEngineAura(victim, i, false, nowMs); break; }   // all the damage is done: applied afresh below
        const int32_t have = std::max<int32_t>(1, a.misc[2]);   // (the stacks of this aura: misc[2] is unused by 12654's one effect)
        if (have < 5) { a.amount[0] += bp; a.misc[2] = have + 1; }
        a.endMs = nowMs + dur;   // Refresh
        vs.auraFieldsDirty = true;
        return;
    }
    castCustom(owner, 12654, victim.guid, bp, nowMs);
}

// CastCustomSpell: a triggered spell whose first effect has this value
void World::castCustom(Entity& caster, uint32_t spell, uint64_t target, int32_t bp0, uint32_t nowMs) {
    const uint32_t savedSpell = customBpSpell_;
    const int32_t savedBp = customBp_;
    customBpSpell_ = spell;
    customBp_ = bp0;
    castSpell(caster, spell, target, nullptr, nowMs, true, 0);
    customBpSpell_ = savedSpell;
    customBp_ = savedBp;
}

}  // namespace offline
}  // namespace w3n

namespace w3n {
namespace offline {
// Ritual of Summoning (698) needs two other players to click a portal - not possible alone. Single player: the first cast marks
// the place you stand on (no Soul Shard; a cast within 20 yards of the mark moves it here), a cast from anywhere else takes you and
// the companions back to the mark (one Soul Shard, as the ritual's reagent). The mark is kept with the character.
void World::ritualOfSummoning(Entity& caster, uint32_t nowMs) {
    if (!caster.self || !player_) return;
    const uint32_t map = currentMap();
    (void)nowMs;
    if (markHere(caster)) {   // (a new mark, or the old one moved here)
        mark.set = true; mark.map = map; mark.zone = 0; mark.x = caster.x; mark.y = caster.y; mark.z = caster.z;
        emit(SimEvent::Message, caster.guid, 0, 698, 1, 0, 0xE4);   // "Mark set"
        return;
    }
    if (mark.map == map) { teleportPlayer(mark.x, mark.y, mark.z, caster.o); return; }   // (the companions come along)
    if (!data_ || !data_->hasMap(mark.map)) return;
    teleport_ = Teleport{mark.map, mark.x, mark.y, mark.z, caster.o, true};
}
}  // namespace offline
}  // namespace w3n

namespace w3n {
namespace offline {
// The camera spells. The client's camera moves to PLAYER_FARSIGHT (it is the eye of the original client's Camera::SetView).
// Mind Vision (aura BIND_SIGHT) and Eyes of the Beast (aura MOD_POSSESS_PET) look through the unit the aura is on; Far Sight (effect 72)
// and Eye of Kilrogg (73) put an eye - the Eye of Kilrogg creature - at the spot (Far Sight: where it was aimed, Eye: just ahead of the
// warlock) for the spell's duration.
void World::setFarsight(uint64_t guid) {
    if (!player_ || farsight_ == guid) return;
    farsight_ = guid;
    emit(SimEvent::UnitField, player_->guid, 0, 712, (int32_t)(uint32_t)guid, 0, 0);
    emit(SimEvent::UnitField, player_->guid, 0, 713, (int32_t)(uint32_t)(guid >> 32), 0, 0);
}

void World::cameraEyeEffect(Entity& caster, const SpellInfo& s, int k, const float* dest, uint32_t nowMs) {
    if (!caster.self || !data_) return;
    const uint32_t entry = s.effect[k] == 73 && s.miscValue[k] > 0 ? (uint32_t)s.miscValue[k] : 4277u;   // (Far Sight: the same eye)
    if (!data_->creature(entry)) return;
    float x = caster.x + std::cos(caster.o) * 3.0f, y = caster.y + std::sin(caster.o) * 3.0f, z = caster.z + 1.0f;
    if (s.effect[k] == 72 && dest) { x = dest[0]; y = dest[1]; z = dest[2]; }
    const uint32_t dur = (uint32_t)std::max<int32_t>(30000, data_->durationMs(s, caster.level));
    if (Entity* eye = summonCreature(entry, x, y, z, caster.o, dur, nowMs)) {
        eye->faction = caster.faction;
        farsightSpell_ = s.id;
        setFarsight(eye->guid);
        setSteered(eye->guid);   // (SUMMON_POSSESSED: the eye is moved by the client)
    }
}

// the view ends with its spell: the viewed unit loses the aura, the eye is gone or dies, the caster dies
void World::setSteered(uint64_t g) {
    if (steered_ == g) return;
    steered_ = g;
}
// the client's hold on a unit ends with it: dead, gone, the aura off (Mind Control, Eyes of the Beast), the caster dead
void World::steeredTick() {
    if (!steered_) return;
    Entity* v = entity(steered_);
    bool keep = player_ && player_->alive() && v && v->used && v->alive();
    if (keep && v->summoned && v->entry == 4277) keep = farsight_ == steered_;
    else if (keep && v->charmedBy != player_->guid) {   // not charmed: Eyes of the Beast on the pet while its aura holds
        keep = false;
        if (auto it = spellState_.find(v->guid); it != spellState_.end())
            for (int i = 0; i < it->second.auraCount && !keep; ++i) keep = it->second.auras[i].spell == farsightSpell_;
    }
    if (!keep) steered_ = 0;
}

void World::farsightTick(uint32_t nowMs) {
    steeredTick();
    (void)nowMs;
    if (!farsight_) return;
    Entity* v = entity(farsight_);
    bool keep = player_ && player_->alive() && v && v->alive();
    if (keep && !(v->summoned && v->entry == 4277)) {   // a viewed unit: while the aura holds
        keep = false;
        if (auto it = spellState_.find(v->guid); it != spellState_.end())
            for (int i = 0; i < it->second.auraCount && !keep; ++i) keep = it->second.auras[i].spell == farsightSpell_;
    }
    if (!keep) { farsight_ = 0; farsightSpell_ = 0; if (player_) { emit(SimEvent::UnitField, player_->guid, 0, 712, 0, 0, 0); emit(SimEvent::UnitField, player_->guid, 0, 713, 0, 0, 0); } }
}
}  // namespace offline
}  // namespace w3n
