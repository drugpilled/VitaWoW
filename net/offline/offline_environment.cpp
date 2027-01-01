// offline_environment.cpp — parity sweep 4: what the world does to the player by itself (vMaNGOS Player.cpp):
//   - exploration: a place's explore bit (PLAYER_EXPLORED_ZONES) and its XP (CheckAreaExploreAndOutdoor, exploration_basexp)
//   - rested XP: inns (areatrigger_tavern) and capitals build it up, a kill uses it up (ComputeRest, GetXPRestBonus)
//   - falls (HandleFall) and EnvironmentalDamage; breath, fatigue and lava are timed by the server (offline_server.cpp)
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"
#include "offline_options.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMaxLevel = 60;
float auraSum(const UnitSpellState* st, uint16_t type) {
    float s = 0;
    if (!st) return 0;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == type) s += (float)st->auras[i].amount[k];
    return s;
}
bool hasAuraType(const UnitSpellState* st, uint16_t type) {
    if (!st) return false;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == type) return true;
    return false;
}
}  // namespace

// ---- exploration
void World::exploreArea(uint32_t area, uint32_t nowMs) {
    if (!player_ || !player_->alive() || player_->flying || !data_ || !area) return;
    const WorldData::AreaInfo* a = data_->areaInfo(area);
    if (!a || a->exploreBit >= 64 * 32) return;
    std::array<uint32_t, 64>& ex = profiles_[0].explored;
    const uint32_t word = a->exploreBit / 32, bit = 1u << (a->exploreBit % 32);
    if (ex[word] & bit) return;
    ex[word] |= bit;
    if (!a->exploreBit) return;   // T4: flag 0 sets the bit but discovers nothing (GetByAreaFlagAndMap skips it)
    uint32_t xp = 0;
    if (a->level > 0 && player_->level < kMaxLevel) {
        auto base = [&](int l) { return data_->exploreBaseXp[(size_t)std::max(0, std::min(l, 63))]; };
        const int diff = (int)player_->level - a->level;
        float x;
        if (diff < -5) x = (float)base((int)player_->level + 5);
        else if (diff > 5) x = (float)base(a->level) * (float)std::max(0, std::min(100, 100 - (diff - 5) * 5)) / 100.0f;
        else x = (float)base(a->level);
        xp = (uint32_t)(x * g_realm.xpExplore);
        if (xp) addXp(*player_, xp, nowMs);
    }
    // the field and SMSG_EXPLORATION_EXPERIENCE (sent even with no XP)
    emit(SimEvent::Message, player_->guid, 0, area, (int32_t)xp, 0, 0xEB);
}

// ---- rested XP
static float restMax(const Entity& p) { return (float)p.nextLevelXp * 1.5f / 2.0f; }

uint32_t World::restedBonusFor(uint32_t xp) {
    CharacterProfile& pr = profiles_[0];
    if (!player_ || pr.restBonus < 1.0f) return 0;
    const uint32_t r = std::min<uint32_t>((uint32_t)pr.restBonus, xp);
    pr.restBonus = std::max(0.0f, pr.restBonus - (float)r);
    restDirty_ = true;
    return r;
}

void World::restTick(uint32_t dtMs) {
    CharacterProfile& pr = profiles_[0];
    if (!player_ || !pr.restType || player_->level >= kMaxLevel || g_realm.rest <= 0.0f) return;
    const float before = pr.restBonus;
    pr.restBonus = std::min(restMax(*player_), pr.restBonus + (float)dtMs / 1000.0f * (float)player_->nextLevelXp / 1152000.0f * g_realm.rest);
    if ((uint32_t)pr.restBonus != (uint32_t)before) restDirty_ = true;
}

void World::restOffline(int64_t seconds) {
    CharacterProfile& pr = profiles_[0];
    if (!player_ || seconds <= 0 || player_->level >= kMaxLevel || g_realm.rest <= 0.0f) return;
    seconds = std::min<int64_t>(seconds, 60LL * 60 * 24 * 30);   // (a clock gone wrong cannot give more than a month)
    const float place = pr.restType ? 1.0f : 0.25f;   // (Rate.Rest.Offline.InTavernOrCity / InWilderness / 4)
    pr.restBonus = std::min(restMax(*player_), pr.restBonus + (float)seconds * (float)player_->nextLevelXp / 1152000.0f * place * g_realm.rest);
    restDirty_ = true;
}

bool World::inTavern(uint32_t trigger) const {
    if (!player_ || !data_) return false;
    auto it = data_->taverns.find(trigger);
    if (it == data_->taverns.end()) return false;
    const WorldData::Tavern& t = it->second;
    if (t.map != currentMap()) return false;
    const float dx = player_->x - t.x, dy = player_->y - t.y, dz = player_->z - t.z;
    if (t.radius > 0.0f) return std::sqrt(dx * dx + dy * dy + dz * dz) <= t.radius + 2.0f;   // (IsPointInAreaTriggerZone, a little slack)
    const float c = std::cos(-t.bo), s = std::sin(-t.bo);
    const float rx = dx * c - dy * s, ry = dx * s + dy * c;
    return std::fabs(rx) <= t.bx / 2.0f + 2.0f && std::fabs(ry) <= t.by / 2.0f + 2.0f && std::fabs(dz) <= t.bz / 2.0f + 2.0f;
}

// ---- falls and the world's own damage
void World::environmentalDamage(uint8_t type, uint32_t damage, uint32_t nowMs) {
    if (player_) environmentalDamage(*player_, type, damage, nowMs);
}

// remainders 24 (T3): Player::EnvironmentalDamage for any player-like victim - the player
// or a companion. Before, companions took no environmental damage at all: a companion
// could stand in lava, swim the fatigue ocean or drop off a cliff forever. The log packet
// is the player's own (the server filters it to self); durability is the player's own too
// (a companion's gear wear is its own system, and upstream bots do not save).
void World::environmentalDamage(Entity& victim, uint8_t type, uint32_t damage, uint32_t nowMs) {
    Entity* p = &victim;
    if (!p->alive() || !damage || (p->self && playerInvulnerable_)) return;
    if (hasAuraFrom(*p, 27827)) return;   // T3: Spirit of Redemption takes no damage (DealDamageMods)
    // T3: Player::EnvironmentalDamage - immune to the school means no damage and no log packet at all
    const uint8_t school = (type == 3 || type == 5) ? 2 : type == 4 ? 3 : 0;   // lava/fire, slime, else normal
    if (unitSchoolImmune(*p, 1u << school)) return;
    uint32_t absorb = 0, resist = 0;
    if (type == 3 || type == 4 || type == 5) {   // lava, slime, fire: resistance and absorbs count (CalculateDamageAbsorbAndResist)
        const float res = spellResistChance(*p, *p, school, false);
        const uint32_t resisted = (uint32_t)((float)damage * rollPartialResist(res * 100.0f, rng_));
        resist = resisted;
        damage -= resisted;
        if (UnitSpellState* ds = spellStateIfMutable(*p)) {
            for (int i = 0; i < ds->auraCount && damage > 0; ++i) {
                EAura& a = ds->auras[i];
                for (int k = 0; k < 3 && damage > 0; ++k) {
                    if (!(a.effMask & (1 << k)) || a.amount[k] <= 0) continue;
                    if (a.type[k] == 69 && (a.misc[k] & (1 << school))) {          // SPELL_AURA_SCHOOL_ABSORB
                        const uint32_t take = std::min<uint32_t>(damage, (uint32_t)a.amount[k]);
                        a.amount[k] -= (int32_t)take; damage -= take; absorb += take;
                        if (a.amount[k] <= 0) a.endMs = nowMs;
                    } else if (a.type[k] == 97 && (a.misc[k] & (1 << school)) && p->powerType == 0) {   // mana shield
                        const uint32_t take = std::min({damage, (uint32_t)a.amount[k], (uint32_t)std::max(0, p->power / 2)});
                        a.amount[k] -= (int32_t)take; p->power -= (int32_t)take * 2; damage -= take; absorb += take;
                        if (a.amount[k] <= 0) a.endMs = nowMs;
                    }
                }
            }
        }
    }
    // T3: the log shows post-resist/absorb damage unclamped; only the HP subtraction clamps
    emit(SimEvent::Message, p->guid, (uint64_t)absorb | ((uint64_t)resist << 32), type, (int32_t)damage, 0, 0xEC);
    const uint32_t dealt = std::min<uint32_t>(damage, (uint32_t)std::max(0, p->hp));
    p->hp -= (int32_t)dealt;
    // T3: DealDamage side effects - stealth breaks, sitting ends, DAMAGE_CANCELS auras go; self damage
    // does not enter combat, so lastDamageMs (the regen proxy) is deliberately not refreshed
    if (dealt > 0) {
        if (UnitSpellState* ds = spellStateIfMutable(*p))
            for (int i = ds->auraCount - 1; i >= 0; --i)
                for (int k = 0; k < 3; ++k)
                    if ((ds->auras[i].effMask & (1 << k)) && ds->auras[i].type[k] == 16) { removeEngineAura(*p, i, false, nowMs); break; }
        if (p->standState) { setStandState(*p, 0); removeAurasByInterrupt(*p, 0x40000u); }
        removeAurasByInterrupt(*p, 0x2u);
        if (UnitSpellState* cs = spellStateIfMutable(*p)) {
            if (cs->castSpell) {
                const SpellInfo* cs_s = data_ ? data_->spellInfo(cs->castSpell) : nullptr;
                if (cs_s && (cs_s->interruptFlags & 0x10)) cancelSpellCast(*p, 35, nowMs);
                else if (cs_s && (cs_s->interruptFlags & 0x02) && !((float)rng_.below(10000) / 100.0f < applySpellMod(*p, *cs_s, 9, 0.0f))) {
                    uint32_t delay = cs->delayCount < 5 ? 1000u - cs->delayCount++ * 200u : 200u;
                    delay = (uint32_t)(delay * (100.0f - std::min(100.0f, std::max(0.0f, auraTypeSum(*p, 149)))) / 100.0f);
                    const uint32_t total = cs->castEndMs > cs->castStartMs ? cs->castEndMs - cs->castStartMs : 0;
                    const uint32_t left = cs->castEndMs > nowMs ? cs->castEndMs - nowMs : 0;
                    cs->castEndMs = nowMs + std::min(total, left + delay);
                    emit(SimEvent::Message, p->guid, 0, cs->castSpell, (int32_t)delay, 0, 0xF4);
                }
            } else if (cs->channelSpell) {
                const SpellInfo* ch = data_ ? data_->spellInfo(cs->channelSpell) : nullptr;
                if (ch && (ch->channelInterruptFlags & 0x4000)) {
                    const uint32_t delay = cs->delayCount < 5 ? 1000u - cs->delayCount++ * 200u : 200u;
                    cs->channelEndMs = cs->channelEndMs > nowMs + delay ? cs->channelEndMs - delay : nowMs;
                    emit(SimEvent::Message, p->guid, 0, cs->channelSpell, (int32_t)(cs->channelEndMs - nowMs), 0, 0xED);
                } else if (ch && (ch->channelInterruptFlags & 0x2)) cancelSpellCast(*p, 35, nowMs);
            }
        }
    }
    if (p->hp <= 0) {
        p->hp = 0;
        onDeath(*p, *p, nowMs);
        if (p->self && p->dead) {   // T3: a soulstone/reincarnation save costs no durability (checked after DealDamage upstream)
            durabilityLossAll(0.10, false);
            durabilityDeathMsg_ = g_durability;
        }
    }
}

// remainders 11 (T3): Player::UpdateTerainEnvironmentFlags - a liquid entry with a SpellId
// casts that spell triggered on the player while in or under the liquid (LIQUID_MAP_IN_WATER /
// UNDER_WATER, not water-walking on the surface) and removes it on leaving. Only the
// Naxxramas entry (LiquidType 21) has a SpellId, 28801 "Slime": all attributes -90 % and
// 100 nature damage every 2 s (spell_template: school 3, aura 137 misc -1 amount -90,
// periodic aura 3 amount 100 amplitude 2000), so nature resistance and absorbs take their
// usual cut through the periodic-damage path. The converted liquid data keeps only the
// kind (3 = slime, generic entry 4 and Naxxramas 21 alike), so the callers gate on map 533,
// where every slime cell is the Naxxramas entry; slime elsewhere keeps no spell, as upstream.
void World::naxxSlimeTick(Entity& e, bool inSlime, uint32_t nowMs) {
    if (inSlime && e.alive()) {
        if (!hasAuraFrom(e, 28801)) castSpell(e, 28801, e.guid, nullptr, nowMs, true, 0);
    } else if (hasAuraFrom(e, 28801)) {
        removeSpellAura(e, 28801, 0);
    }
}

bool World::fallDamage(float zDiff, uint32_t nowMs) {
    return player_ && fallDamage(*player_, zDiff, nowMs);
}

bool World::fallDamage(Entity& victim, float zDiff, uint32_t nowMs) {
    Entity* p = &victim;
    if (!g_realm.fallDamage || !p->alive() || (p->self && playerInvulnerable_) || p->flying || zDiff < 14.57f) return false;
    const UnitSpellState* st = spellStateIf(*p);
    if (hasAuraType(st, 105) || hasAuraType(st, 106)) return false;   // SPELL_AURA_FEATHER_FALL (Slow Fall, Levitate), HOVER (Player::HandleFall)
    const float safe = auraSum(st, 144);                              // SPELL_AURA_SAFE_FALL (yards: Safe Fall, Feline Grace)
    const float perc = 0.018f * (zDiff - safe) - 0.2426f;
    if (perc <= 0.0f) return false;
    const float taken = st ? st->dmgTakenMult[0] : 1.0f;                // SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN on physical
    const uint32_t dmg = std::min<uint32_t>(p->maxHp, (uint32_t)(perc * (float)p->maxHp * taken));
    if (!dmg) return false;
    environmentalDamage(*p, 2, dmg, nowMs);
    return true;
}

// T3: HandleMovementOpcodes' anti-undermap rule - a position below z -500 has fallen through the
// world: DAMAGE_FALL_TO_VOID for half the current health (never lethal, no durability loss), and
// the session then repops at the nearest graveyard, alive or ghost. Returns true when it applies.
bool World::voidFall(float z, uint32_t nowMs) {
    Entity* p = player_;
    if (!p || z >= -500.0f || playerInvulnerable_) return false;   // (the game-master exemption)
    if (p->alive() && !playerGhost) environmentalDamage(6, (uint32_t)std::max(0, p->hp) / 2, nowMs);
    return true;
}

bool World::waterBreathing() const {
    return player_ && hasAuraType(spellStateIf(*player_), 82);   // SPELL_AURA_WATER_BREATHING
}

void World::stripOutdoorAuras(uint32_t nowMs) {
    if (!player_ || !data_) return;
    UnitSpellState* ds = spellStateIfMutable(*player_);
    if (!ds) return;
    for (int i = ds->auraCount - 1; i >= 0; --i) {
        const SpellInfo* si = data_->spellInfo(ds->auras[i].spell);
        if (si && (si->attributes & 0x8000u)) removeEngineAura(*player_, i, false, nowMs);
    }
}

// T3: Player::GetMirrorTimerBuff(FEIGNDEATH) - the bar mirrors the feign aura itself (the longest
// one, if several), so it empties exactly when the aura does; expiration then kills (offline_spells.cpp).
bool World::feignMirror(uint32_t nowMs, uint32_t* spell, uint32_t* remainingMs, uint32_t* durationMs) const {
    if (!player_ || !player_->alive()) return false;
    const UnitSpellState* st = spellStateIf(*player_);
    if (!st) return false;
    const EAura* best = nullptr;
    for (int i = 0; i < st->auraCount; ++i) {
        const EAura& a = st->auras[i];
        if (a.passive || !a.endMs || nowMs >= a.endMs) continue;
        bool feign = false;
        for (int k = 0; k < 3; ++k) feign = feign || ((a.effMask & (1 << k)) && a.type[k] == 66);
        if (feign && (!best || a.durationMs > best->durationMs)) best = &a;
    }
    if (!best) return false;
    if (spell) *spell = best->spell;
    if (remainingMs) *remainingMs = best->endMs - nowMs;
    if (durationMs) *durationMs = best->durationMs ? best->durationMs : best->endMs - nowMs;
    return true;
}

uint32_t World::breathIntervalMs() const {
    return player_ ? breathIntervalMs(*player_) : 0;
}

namespace {
// Unit::GetTotalAuraMultiplier(SPELL_AURA_MOD_WATER_BREATHING): one factor per holder
// (a stack here is several holders)
float modWaterBreathingMult(const UnitSpellState* st) {
    float mult = 1.0f;
    if (st)
        for (int i = 0; i < st->auraCount; ++i)
            for (int k = 0; k < 3; ++k)
                if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == 155)
                    for (int s = 0; s < std::max<uint8_t>(1, st->auras[i].stacks); ++s)
                        mult *= (100.0f + (float)st->auras[i].amount[k]) / 100.0f;
    return mult;
}
}  // namespace

// Player::GetWaterBreathingInterval: 60 s times the stored multiplier. The multiplier is set
// by the aura handlers (breathAuraChanged), so it is not simply derived from the auras up:
// gaining a MOD_WATER_BREATHING aura while Water Breathing is up puts the multiplier back to
// the MOD total and the bar runs again, and losing one does the same. Auras restored at login
// replay the handlers in stored order (restoreAuras), so the last breath aura loaded wins,
// as upstream's LoadAura leaves it. Until any handler has run it is derived from the set.
uint32_t World::breathIntervalMs(const Entity& e) const {
    const UnitSpellState* st = spellStateIf(e);
    if (st && st->breathMultSet) return (uint32_t)(60000.0f * st->breathMult);
    if (hasAuraType(st, 82)) return 0;   // SPELL_AURA_WATER_BREATHING
    return (uint32_t)(60000.0f * modWaterBreathingMult(st));
}

// Aura::HandleWaterBreathing / HandleModWaterBreathing (called with the aura already added
// or already removed, as upstream's handlers read the aura set): Water Breathing applied, or
// still up when one leaves, zeroes the multiplier; otherwise it is the MOD total - and the
// MOD handler sets that total whether Water Breathing is up or not, on apply and on remove.
void World::breathAuraChanged(Entity& e, uint16_t type, bool apply) {
    if (!e.self && !e.bot) return;   // the handlers only run for a player
    UnitSpellState& st = spellState(e);
    if (type == 82)   // SPELL_AURA_WATER_BREATHING
        st.breathMult = (apply || hasAuraType(&st, 82)) ? 0.0f : modWaterBreathingMult(&st);
    else if (type == 155)   // SPELL_AURA_MOD_WATER_BREATHING
        st.breathMult = modWaterBreathingMult(&st);
    else
        return;
    st.breathMultSet = true;
}

// PARITY_REMAINING item 11: Unit::GetCollisionHeight for a player (or companion), following
// Unit::UpdateModelData and the shapeshift / transform scale handling in SpellAuras.cpp:
//   m_modelCollisionHeight = collisionHeight / modelScale * (objectScale / nativeScale(display))
//   GetCollisionHeight     = m_modelCollisionHeight * nativeScaleOverride
// A player's object scale starts at its race display's native scale (InitPlayerDisplayIds) and the
// override at 1. A form with a display first SetTransformScale(mod) - object scale and override both
// take the mod (cat / travel / aquatic / ghost wolf 0.8, the rest 1) - then SetDisplayId(form display).
// A transform (aura 56) SetDisplayId first, at the object scale it already had, then
// SetTransformScale(the template's display scale), so the override is that scale. MOD_SCALE (61)
// scales the object and recomputes the model height, so it multiplies the result either way.
// The per-display numbers are the pack's COLH section (CreatureModelData / CreatureDisplayInfo of
// 1.12.1); a display with no row keeps upstream's 2.0 yd default (Unit's constructor, and
// UpdateModelData's fallback when the model has no usable collision height).
float World::collisionHeightOf(const Entity& e) const {
    const CharacterProfile& pr = profileOf(e);
    const uint32_t nativeDisplay = nativeDisplayOf(pr.race, pr.gender);
    const WorldData::CollisionHeight* native = data_ ? data_->collisionHeight(nativeDisplay) : nullptr;
    const float baseScale = native ? native->nativeScale : 1.0f;
    const UnitSpellState* st = spellStateIf(e);
    const uint8_t form = st ? st->form : 0;
    const bool tauren = pr.race == 6;
    uint32_t formDisplay = 0;
    float formMod = 1.0f;
    switch (form) {   // GetShapeshiftDisplayInfo (the displays offline_spells.cpp formDisplay uses)
        case 1: formDisplay = tauren ? 8571 : 892; formMod = 0.80f; break;    // cat
        case 3: formDisplay = 632; formMod = 0.80f; break;                     // travel
        case 4: formDisplay = 2428; formMod = 0.80f; break;                    // aquatic
        case 5: case 8: formDisplay = tauren ? 2289 : 2281; break;             // bear / dire bear
        case 16: formDisplay = 4613; formMod = 0.80f; break;                   // ghost wolf
        case 31: formDisplay = tauren ? 15375 : 15374; break;                  // moonkin
        case 32: formDisplay = 16031; break;                                   // Spirit of Redemption
        default: break;
    }
    float scaleAura = 1.0f;   // SPELL_AURA_MOD_SCALE (61): HandleAuraModScale
    uint32_t transformEntry = 0;
    if (st)
        for (int i = 0; i < st->auraCount; ++i)
            for (int k = 0; k < 3; ++k) {
                if (!(st->auras[i].effMask & (1 << k))) continue;
                if (st->auras[i].type[k] == 61)
                    for (int s = 0; s < std::max<uint8_t>(1, st->auras[i].stacks); ++s)
                        scaleAura *= 1.0f + (float)st->auras[i].amount[k] / 100.0f;
                if (st->auras[i].type[k] == 56 && st->auras[i].misc[k] > 0)
                    transformEntry = (uint32_t)st->auras[i].misc[k];
            }
    if (transformEntry && data_) {
        if (const CreatureTemplate* t = data_->creature(transformEntry)) {
            const float objectScale = baseScale * (formDisplay ? formMod : 1.0f);
            const float overrideScale = t->scale > 0.0f ? t->scale : 1.0f;
            if (const WorldData::CollisionHeight* c = data_->collisionHeight(t->displayId))
                return c->ratio * (objectScale / c->nativeScale) * overrideScale * scaleAura;
            return 2.0f * overrideScale * scaleAura;
        }
    }
    if (formDisplay) {
        if (const WorldData::CollisionHeight* c = data_ ? data_->collisionHeight(formDisplay) : nullptr)
            return c->ratio * (baseScale * formMod / c->nativeScale) * formMod * scaleAura;
        return 2.0f * formMod * scaleAura;
    }
    if (native) return native->ratio * scaleAura;   // objectScale == nativeScale, override 1
    return 2.0f * scaleAura;
}

// Player::UpdateTerainEnvironmentFlags: ENVIRONMENT_FLAG_UNDERWATER needs the liquid status
// LIQUID_MAP_UNDER_WATER - GridMap::getLiquidStatus at z + 0.01, int((level - z) * 10) > 20, so the
// surface more than about 2.1 yd over the feet - and the surface above z + GetCollisionHeight.
// Either one alone is not enough: a gnome is gate-bound, a night elf man (2.438 yd) or a moonkin
// (about 2.62 yd) keeps breathing deeper than the gate.
bool World::underwaterForBreath(const Entity& e, float liquidLevel) const {
    if ((int)((liquidLevel - (e.z + 0.01f)) * 10.0f) <= 20) return false;
    return liquidLevel > e.z + collisionHeightOf(e);
}

// remainders 24 (T3): a companion's mirror timers, the player's rules (offline_server.cpp
// environmentTick / Player::UpdateMirrorTimers) without the bar: breath 60 s with the head
// under any liquid (aura 155 scales it, Water Breathing removes it), refilling 10x at the
// surface and stopping out of the liquid; fatigue 60 s in deep water, surface included;
// lava first pulse at 1 s, then every 2 s, regenerating 10x out of it. Expiry pulses are
// immediate, then every 2 s, for maxHp/5 plus the level roll. A swimming companion floats
// with its head clear, so breath only runs when it is held under (deep water below the
// swim band, a scripted depth); fatigue and lava are the ones that bite in ordinary play.
// Falls: a bot has no falling physics - it ground-snaps - so a drop past the 14.57 yd gate
// in one tick while barely moving sideways is its fall (a rejoin/teleport moves it far
// sideways and is not; landing in water is not; flight and transports are not).
void World::companionEnvironmentTick(Entity& bot, uint32_t nowMs, uint32_t dtMs) {
    if (!bot.bot) return;
    if (!bot.alive()) {
        naxxSlimeTick(bot, false, nowMs);
        bot.envBreathMs = bot.envBreathMaxMs ? bot.envBreathMaxMs : 60000;
        bot.envFatigueMs = 60000;
        bot.envBreathPulseMs = bot.envFatiguePulseMs = 0;
        bot.envLavaMs = 0;
        bot.envPrevSet = false;
        return;
    }
    float lvl = 0.0f;
    uint8_t lf = 0xFF;
    const bool liquid = !bot.flying && !bot.tramRide && liquidInfo &&
                        liquidInfo(bot.x, bot.y, bot.z + 2.0f, &lvl, &lf) && lf != 0xFF;
    const uint8_t kind = liquid ? (lf & 0x03) : 0xFF;
    const bool water = liquid && (kind == 0 || kind == 1);
    if (bot.envPrevSet && !bot.flying && !bot.scriptFly && !bot.tramRide && !bot.pausedUntilMs) {
        const float dx = bot.x - bot.envPrevX, dy = bot.y - bot.envPrevY;
        const float drop = bot.envPrevZ - bot.z;
        if (drop >= 14.57f && dx * dx + dy * dy < 36.0f && !(water && lvl > bot.z))
            fallDamage(bot, drop, nowMs);
        if (!bot.alive()) { bot.envPrevSet = false; return; }   // the fall killed it
    }
    bot.envPrevX = bot.x; bot.envPrevY = bot.y; bot.envPrevZ = bot.z; bot.envPrevSet = true;
    // remainders 11 (T3): a companion is a player upstream, so Naxxramas slime casts 28801 on
    // it too (surface above its feet: in/under, not water-walking); not gated on drowning
    naxxSlimeTick(bot, liquid && kind == 3 && lvl > bot.z && currentMap() == 533, nowMs);
    if (!g_realm.drowning || bot.flying || bot.tramRide) return;
    const uint32_t breathMax = breathIntervalMs(bot);
    const bool under = liquid && underwaterForBreath(bot, lvl) && breathMax > 0;
    const bool deep = liquid && water && (lf & 0x04);
    const bool lava = liquid && (kind == 2 || (kind == 3 && currentMap() != 533)) && lvl > bot.z - 0.1f;   // (slime hurts as lava, except Naxxramas's own: its spell does it)
    const uint32_t lvlRand = (uint32_t)std::max(1, (int)bot.level - 1);
    auto timer = [&](uint32_t& ms, uint32_t& pulseMs, bool on, uint32_t maxMs, uint8_t type) {
        if (on) {
            if (ms > maxMs) ms = maxMs;
            if (ms > dtMs) ms -= dtMs;
            else {
                const bool first = ms > 0;   // the expiration pulse is immediate, then every 2 s
                ms = 0;
                if (first) { pulseMs = 0; environmentalDamage(bot, type, bot.maxHp / 5 + rng_.below(lvlRand + 1), nowMs); }
                else if ((pulseMs += dtMs) >= 2000) { pulseMs = 0; environmentalDamage(bot, type, bot.maxHp / 5 + rng_.below(lvlRand + 1), nowMs); }
            }
        } else if (!liquid) {   // out of the liquid: the bar stops, it does not refill on land
            ms = maxMs; pulseMs = 0;
        } else {   // in the liquid with the head clear: refill 10x
            pulseMs = 0;
            ms = std::min(maxMs, ms + dtMs * 10);
        }
    };
    // MirrorTimer::SetDuration keeps the elapsed time, not the remaining: an interval change
    // mid-drain (or a MOD aura gained under Water Breathing, whose bar had refilled) moves the
    // remaining by the whole change in duration. With no interval (Water Breathing) the old
    // duration stands and the bar refills toward it.
    const uint32_t breathDur = breathMax ? breathMax : (bot.envBreathMaxMs ? bot.envBreathMaxMs : 60000);
    if (bot.envBreathMaxMs && bot.envBreathMaxMs != breathDur) {
        const uint32_t elapsed = bot.envBreathMaxMs > bot.envBreathMs ? bot.envBreathMaxMs - bot.envBreathMs : 0;
        bot.envBreathMs = breathDur > elapsed ? breathDur - elapsed : 0;
        if (!bot.envBreathMs) bot.envBreathPulseMs = 2000;   // elapsed past the new duration: pulse due
    }
    bot.envBreathMaxMs = breathDur;
    timer(bot.envBreathMs, bot.envBreathPulseMs, under, breathDur, 1);
    if (!bot.alive()) { bot.envPrevSet = false; return; }
    timer(bot.envFatigueMs, bot.envFatiguePulseMs, deep, 60000, 0);
    if (!bot.alive()) { bot.envPrevSet = false; return; }
    if (lava) {   // first tick at 1 s, then every 2 s
        bot.envLavaMs += (int32_t)dtMs;
        if (bot.envLavaMs >= 1000) { bot.envLavaMs -= 2000; environmentalDamage(bot, 3, 605 + rng_.below(6), nowMs); }
    } else bot.envLavaMs = std::max<int32_t>(0, bot.envLavaMs - (int32_t)dtMs * 10);
}

}  // namespace offline
}  // namespace w3n
