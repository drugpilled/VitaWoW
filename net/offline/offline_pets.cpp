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

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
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
}  // namespace

int World::ownerSlotOf(const Entity& owner) const {
    if (owner.self) return 0;
    if (owner.bot && owner.botIndex >= 0 && owner.botIndex < kMaxParty) return 1 + owner.botIndex;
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

// ---- stats of a pet / demon at its level (Pet::InitStatsForLevel)
void World::petStatsForLevel(Entity& p, uint32_t level) {
    p.level = (uint8_t)std::max<uint32_t>(1, std::min<uint32_t>(level, 63));
    const bool hunter = p.petKind == 1 && p.petHunter;
    const PetLevelStats* ls = nullptr;
    if (data_) {
        auto it = data_->petLevelStats.find(((hunter ? kHunterPetStatsEntry : p.entry) << 8) | p.level);
        if (it != data_->petLevelStats.end()) ls = &it->second;
    }
    const float lvl = (float)p.level;
    float str = ls ? (float)ls->str : 20.0f + lvl, agi = ls ? (float)ls->agi : 20.0f + lvl * 0.5f;
    float sta = ls ? (float)ls->sta : 20.0f + lvl, inte = ls ? (float)ls->inte : 20.0f + lvl * 0.5f;
    p.maxHp = ls ? ls->hp + (uint32_t)std::max(0.0f, sta - 20.0f) * 10 : (uint32_t)(lvl * 25 + 40);
    p.armor = ls ? ls->armor : (uint32_t)(lvl * 20);
    if (p.powerType == 0) p.maxPower = ls ? ls->mana + (uint32_t)std::max(0.0f, inte - 20.0f) * 15 : (uint32_t)(lvl * 15);
    if (hunter) { p.powerType = 2; p.maxPower = 100; }   // focus
    p.attackMs = 2000;
    const float ap = std::max(0.0f, str * 2.0f - 20.0f);
    float mn = lvl * 1.15f * 1.05f, mx = lvl * 1.45f * 1.05f;   // (vMaNGOS hunter pets; demons: the same scale)
    if (!hunter && p.entry == 416) { mn *= 0.4f; mx *= 0.4f; }   // the Imp hits weakly (it casts)
    p.dmgMin = (uint32_t)std::max(1.0f, mn + ap / 14.0f * 2.0f);
    p.dmgMax = (uint32_t)std::max((float)p.dmgMin, mx + ap / 14.0f * 2.0f);
    (void)agi;
    p.hp = std::min<int32_t>(p.hp > 0 ? p.hp : (int32_t)p.maxHp, (int32_t)p.maxHp);
    if (p.powerType == 0) p.power = std::min<int32_t>(p.power > 0 ? p.power : (int32_t)p.maxPower, (int32_t)p.maxPower);
}

// ---- its spells: petcreateinfo_spell (demons), the template's (totems, guardians), Growl + Claw / Bite (hunter pets)
void World::petLearnSpells(Entity& p) {
    for (uint32_t& s : p.petSpells) s = 0;
    int n = 0;
    auto add = [&](uint32_t s) { if (s && n < 4 && data_ && data_->spellInfo(s)) p.petSpells[(size_t)n++] = s; };
    if (p.petHunter) {
        const CreatureExtra* x = data_ ? data_->extraOf(p.entry) : nullptr;
        add(byLevel(kGrowl, 7, p.level));
        add(clawFamily(x ? x->family : 0) ? byLevel(kClaw, 8, p.level) : byLevel(kBite, 8, p.level));
    } else if (data_) {
        if (auto it = data_->petCreateSpells.find(p.entry); it != data_->petCreateSpells.end())
            for (uint32_t s : it->second) add(s);
        if (!n) if (const CreatureExtra* x = data_->extraOf(p.entry)) for (uint32_t s : x->spells) add(s);
    }
    p.petAutocast = 0xF;
    for (int i = 0; i < 4; ++i) {   // (Sacrifice, Seduction-like CC and Suffering stay manual)
        const SpellInfo* s = p.petSpells[i] && data_ ? data_->spellInfo(p.petSpells[i]) : nullptr;
        if (s && (s->name == "Sacrifice" || s->name == "Seduction" || s->name == "Suffering" || s->name == "Devour Magic" ||
                  s->name == "Spell Lock" || s->name == "Phase Shift" || s->name == "Paranoia" || s->name == "Soothing Kiss"))
            p.petAutocast &= ~(1u << i);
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
    if (kind == 3) {   // totems: in front of the shaman, one a slot side by side
        const float a = owner.o + (totemSlot - 1.5f) * 0.6f;
        x += std::cos(a) * 2.0f; y += std::sin(a) * 2.0f;
    } else { x -= std::cos(owner.o) * 2.0f; y -= std::sin(owner.o) * 2.0f; }
    Entity* p = summonCreature(entry, x, y, owner.z, owner.o, durationMs, nowMs);
    if (!p) return nullptr;
    p->petOwner = owner.guid;
    p->petKind = kind;
    p->owner = owner.guid;
    p->faction = owner.faction ? owner.faction : (player_ ? player_->faction : p->faction);
    p->npcFlags = 0;
    p->aiState = 0;
    p->victim = 0;
    p->petReact = 1;      // defensive
    p->petCommand = 1;    // follow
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
        return p;
    }
    if (kind == 1) {
        if (os >= 0) petOf_[(size_t)os] = p->guid;
        p->petNumber = ++petNumberCounter_;
        p->dead = false;
        p->hp = 0;
        petStatsForLevel(*p, owner.level);
        p->hp = (int32_t)p->maxHp;
        petLearnSpells(*p);
    } else {
        p->level = std::max<uint8_t>(p->level, 1);
        petLearnSpells(*p);
    }
    if (useSpellEngine()) spellState(*p);
    petDirty_ = true;
    return p;
}

void World::despawnSummon(Entity& p, uint32_t nowMs) {
    (void)nowMs;
    if (!p.used) return;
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
            pr.petEntry = p->entry;
            pr.petLevel = p->level;
            pr.petXp = p->petXp;
            pr.petHpPct = p->maxHp ? (uint8_t)std::min<uint32_t>(100, (uint32_t)std::max(0, p->hp) * 100 / p->maxHp) : 100;
            pr.petDead = !p->alive();
        } else { pr.petEntry = 0; pr.petLevel = 0; pr.petDead = false; pr.petName.clear(); }
    }
    despawnSummon(*p, nowMs);
}

// Tame Beast's channel finished: the beast (not elite, not above the hunter's level, tameable) becomes the pet
bool World::tamePet(Entity& owner, Entity& beast, uint32_t nowMs) {
    const CreatureExtra* x = data_ ? data_->extraOf(beast.entry) : nullptr;
    if (!beast.alive() || beast.petOwner || beast.objType != 3 || !x || !x->family || beast.level > owner.level || beast.rank) return false;
    unsummonPet(owner, false, nowMs);
    CharacterProfile& pr = profileOfMutable(owner);
    pr.petEntry = beast.entry;
    pr.petLevel = beast.level;
    pr.petXp = 0;
    pr.petDead = false;
    pr.petHpPct = 100;
    const CreatureTemplate* t = data_->creature(beast.entry);
    pr.petName = t ? t->name : std::string("Pet");
    const float bx = beast.x, by = beast.y, bz = beast.z, bo = beast.o;
    beast.respawnAtMs = nowMs + 300000;
    beast.dead = true; beast.hp = 0;   // (the wild one is gone: it comes back as a pet)
    emit(SimEvent::Vanish, beast.guid, 0, 0, 0);
    beast.x = beast.homeX; beast.y = beast.homeY;
    Entity* p = callHunterPet(owner, nowMs);
    if (p) { p->x = bx; p->y = by; p->z = bz; p->o = bo; }
    return p != nullptr;
}

Entity* World::callHunterPet(Entity& owner, uint32_t nowMs) {
    CharacterProfile& pr = profileOfMutable(owner);
    if (!pr.petEntry || pr.petDead) return nullptr;
    if (Entity* cur = petOf(owner)) return cur;
    const uint32_t lvl = pr.petLevel ? pr.petLevel : owner.level;
    Entity* p = summonFor(owner, pr.petEntry, 1, 0, -1, nowMs);
    if (!p) return nullptr;
    p->petHunter = true;
    p->petXp = pr.petXp;
    { const CreatureTemplate* t = data_->creature(pr.petEntry); p->petRenamed = t && !pr.petName.empty() && pr.petName != t->name; }
    p->hp = 0;
    petStatsForLevel(*p, lvl);
    p->hp = std::max<int32_t>(1, (int32_t)p->maxHp * std::max<int>(1, pr.petHpPct) / 100);
    petLearnSpells(*p);
    if (useSpellEngine()) spellState(*p);
    petDirty_ = true;
    return p;
}

// the effects (Spell::EffectSummon*, EffectTameCreature, EffectDismissPet, EffectSummonDeadPet)
bool World::summonEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs) {
    const uint32_t eff = s.effect[k];
    const uint32_t entry = (uint32_t)std::max<int32_t>(0, s.miscValue[k]);
    const uint32_t dur = data_ ? (uint32_t)std::max<int32_t>(0, data_->durationMs(s, caster.level)) : 0;
    switch (eff) {
        case 56: {   // SUMMON_PET: a demon, or (entry 0) Call Pet
            if (!entry) {
                if (!petOf(caster) && !callHunterPet(caster, nowMs))   // (no pet / dead: SMSG_PET_TAME_FAILURE NOPETAVAILABLE / DEAD)
                    emit(SimEvent::Message, caster.guid, 0, 0, profileOf(caster).petEntry ? 10 : 7, 0, 0xEE);
                return true;
            }
            summonFor(caster, entry, 1, 0, -1, nowMs);
            return true;
        }
        case 87: case 88: case 89: case 90:   // SUMMON_TOTEM_SLOT1-4 (fire, earth, water, air)
            summonFor(caster, entry, 3, dur, (int)(eff - 87), nowMs);
            return true;
        case 28: case 41: case 42: case 112: {   // a guardian on the caster's side (Summon Wild, Guardian, Demon)
            const int count = std::max(1, effectValue(caster, s, k, 0));
            for (int i = 0; i < std::min(count, 5); ++i) summonFor(caster, entry, 2, dur ? dur : 60000, -1, nowMs);
            return true;
        }
        case 102:   // DISMISS_PET
            unsummonPet(caster, true, nowMs);
            return true;
        case 109: {   // SUMMON_DEAD_PET (Revive Pet): at 15 % / the effect's percent
            CharacterProfile& pr = profileOfMutable(caster);
            if (!pr.petEntry) return true;
            pr.petDead = false;
            pr.petHpPct = (uint8_t)std::max(1, std::min(100, effectValue(caster, s, k, 0) > 0 && effectValue(caster, s, k, 0) <= 100 ? effectValue(caster, s, k, 0) : 15));
            if (Entity* p = petOf(caster)) if (!p->alive()) despawnSummon(*p, nowMs);
            callHunterPet(caster, nowMs);
            return true;
        }
        case 55:   // TAMECREATURE (13481 at Tame Beast's end)
            if (t && !tamePet(caster, *t, nowMs)) {   // (why not: SMSG_PET_TAME_FAILURE)
                const CreatureExtra* x = data_ ? data_->extraOf(t->entry) : nullptr;
                const int why = t->petOwner ? 3 : (!x || !x->family || t->rank) ? 4 : t->level > caster.level ? 9 : !t->alive() ? 10 : 12;
                emit(SimEvent::Message, caster.guid, 0, 0, why, 0, 0xEE);
            }
            return true;
        default: return false;
    }
}

// ---- PetAI / TotemAI
void World::tickPet(Entity& p, uint32_t nowMs) {
    Entity* owner = entity(p.petOwner);
    if (!owner || (!owner->alive() && p.petKind != 1)) { despawnSummon(p, nowMs); return; }   // (totems, guardians: with the owner)
    if (p.despawnMs && nowMs >= p.despawnMs) { despawnSummon(p, nowMs); return; }
    if (p.dead) {
        if (p.petKind == 1 && p.petHunter) {   // a hunter's dead pet: kept dead (Revive Pet)
            CharacterProfile& pr = profileOfMutable(*owner);
            pr.petDead = true; pr.petHpPct = 0;
        }
        if (!p.deadSinceMs) p.deadSinceMs = nowMs;
        if (nowMs - p.deadSinceMs > 5000) despawnSummon(p, nowMs);
        return;
    }
    if (useSpellEngine()) { engineTick(p, nowMs); engineCastTick(p, nowMs); }
    if (useSpellEngine() && (spellState(p).castSpell || spellState(p).channelSpell)) { p.moving = false; return; }
    const bool think = nowMs >= p.petNextThinkMs;   // (choices four times a second, the steps every tick)
    if (think) p.petNextThinkMs = nowMs + 250;
    // the target: the owner's command, or (defensive) whoever attacks the owner or the pet, or (aggressive) anything near
    Entity* t = p.victim ? entity(p.victim) : nullptr;
    if (t && (!t->alive() || !canAttack(p, *t))) { t = nullptr; p.victim = 0; }
    if (p.petKind == 3) {   // a totem: attack totems cast at the nearest enemy in range
        if (!think) return;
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
            if (best) castSpell(p, s->id, best->guid, nullptr, nowMs, false, 0);
        }
        return;
    }
    if (!t && p.petReact != 0 && think) {
        for (Entity& o : pool_) {
            if (!o.used || o.objType != 3 || !o.alive() || o.petOwner) continue;
            if ((o.victim == owner->guid || o.victim == p.guid) && canAttack(p, o)) { t = &o; break; }
        }
        // what the owner fights: its melee target, its Auto Shot's / wand's, a companion's chosen target once it's in the fight
        if (!t && p.petReact >= 1) {
            uint64_t og = owner->victim;
            if (!og && useSpellEngine()) og = spellState(*owner).autoRepeatTarget;
            if (!og && owner->bot && owner->target) if (const Entity* ot = entity(owner->target)) if (ot->victim) og = owner->target;
            if (Entity* ov = og ? entity(og) : nullptr) if (ov->alive() && canAttack(p, *ov)) t = ov;
        }
        if (!t && p.petReact == 2)
            for (Entity& o : pool_)
                if (o.used && o.objType == 3 && o.alive() && !o.petOwner && canAttack(p, o) && hostileTowards(o, *owner) && d3(p, o) < 15.0f) { t = &o; break; }
    }
    if (t && p.petCommand == 0 && d3(p, *t) > 5.0f && p.victim != t->guid) t = nullptr;   // (stay: only what comes to it)
    if (t) {
        if (p.victim != t->guid) startAttack(p, t->guid, nowMs);
        // its spells: taunt when the target is on someone else, the rest when ready (the engine checks power and cooldowns)
        for (int i = 0; i < 4 && useSpellEngine() && think; ++i) {
            if (!(p.petAutocast & (1u << i)) || !p.petSpells[i]) continue;
            const SpellInfo* s = data_->spellInfo(p.petSpells[i]);
            if (!s) continue;
            const bool taunt = s->name == "Growl" || s->name == "Torment" || s->name == "Suffering";
            if (taunt && t->victim == p.guid) continue;
            if (spellIsPositive(*s)) { if (s->name == "Phase Shift" || s->name == "Fire Shield") continue; castSpell(p, s->id, owner->guid, nullptr, nowMs, false, 0); continue; }
            if (castSpell(p, s->id, t->guid, nullptr, nowMs, false, 0) == 0) break;
        }
        const bool caster = p.entry == 416;   // the Imp stays back and casts
        if (caster) { if (d3(p, *t) > 28.0f) moveToward(p, t->x, t->y, nowMs, 25.0f); else p.moving = false; }
        else if (!inMeleeRange(p, *t)) moveToward(p, t->x, t->y, nowMs, std::max(1.0f, p.combatReach));
        else p.moving = false;
        return;
    }
    if (p.victim) stopAttack(p, nowMs);
    // follow: behind the owner (2 yd), run to catch up; stay: stand
    if (p.petCommand == 1) {
        const float fx = owner->x - std::cos(owner->o) * 2.0f, fy = owner->y - std::sin(owner->o) * 2.0f;
        if (sq2(p.x, p.y, owner->x, owner->y) > 60.0f * 60.0f) { p.x = fx; p.y = fy; p.z = owner->z; p.moving = false; p.netMoveState = 2; }
        else if (sq2(p.x, p.y, fx, fy) > 3.0f * 3.0f) { p.speed = std::max(p.speed, owner->speed > 0 ? owner->speed : 7.0f); moveToward(p, fx, fy, nowMs, 0.5f); }
        else p.moving = false;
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
    petDirty_ = true;
}

// ---- pets across map changes and sessions (vMaNGOS: the current pet is saved; a hunter's stays with him)
void World::recordPet(Entity& owner) {
    CharacterProfile& pr = profileOfMutable(owner);
    Entity* p = petOf(owner);
    if (!p) { if (owner.alive()) pr.petDemon = 0; return; }
    if (p->petHunter) {
        pr.petEntry = p->entry; pr.petLevel = p->level; pr.petDead = !p->alive(); pr.petXp = p->petXp;
        pr.petHpPct = p->maxHp ? (uint8_t)std::min<uint32_t>(100, (uint32_t)std::max(0, p->hp) * 100 / p->maxHp) : 100;
        pr.petDemon = 0;
    } else pr.petDemon = p->alive() ? p->entry : 0;
}

void World::stashPets(uint32_t nowMs) {
    for (int s = 0; s <= kMaxParty; ++s) {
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
    for (int s = 0; s <= kMaxParty; ++s) {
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
            pr.petLevel = b.level; pr.petHpPct = 100; pr.petDead = false;
            if (const CreatureTemplate* t = data_->creature(pr.petEntry)) pr.petName = t->name;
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

}  // namespace offline
}  // namespace w3n
