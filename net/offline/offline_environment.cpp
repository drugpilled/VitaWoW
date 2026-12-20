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
    Entity* p = player_;
    if (!p || !p->alive() || !damage || playerInvulnerable_) return;
    if (type == 3 || type == 5) {   // lava, fire: fire resistance takes some (CalculateDamageAbsorbAndResist)
        const float res = spellResistChance(*p, *p, 2, false);
        damage = (uint32_t)((float)damage * (1.0f - rollPartialResist(res * 100.0f, rng_)));
    }
    damage = std::min<uint32_t>(damage, (uint32_t)std::max(0, p->hp));
    emit(SimEvent::Message, p->guid, 0, type, (int32_t)damage, 0, 0xEC);   // SMSG_ENVIRONMENTALDAMAGELOG
    p->hp -= (int32_t)damage;
    p->lastDamageMs = nowMs;
    if (p->hp <= 0) {
        p->hp = 0;
        durabilityLossAll(0.10, false);   // (a death to the world costs durability too)
        durabilityDeathMsg_ = g_durability;
        onDeath(*p, *p, nowMs);
    }
}

bool World::fallDamage(float zDiff, uint32_t nowMs) {
    Entity* p = player_;
    if (!g_realm.fallDamage || !p || !p->alive() || playerInvulnerable_ || p->flying || zDiff < 14.57f) return false;
    const UnitSpellState* st = spellStateIf(*p);
    if (hasAuraType(st, 105) || hasAuraType(st, 106)) return false;   // SPELL_AURA_FEATHER_FALL (Slow Fall, Levitate), HOVER (Player::HandleFall)
    const float safe = auraSum(st, 144);                              // SPELL_AURA_SAFE_FALL (yards: Safe Fall, Feline Grace)
    const float perc = 0.018f * (zDiff - safe) - 0.2426f;
    if (perc <= 0.0f) return false;
    const float taken = st ? st->dmgTakenMult[0] : 1.0f;                // SPELL_AURA_MOD_DAMAGE_PERCENT_TAKEN on physical
    const uint32_t dmg = std::min<uint32_t>(p->maxHp, (uint32_t)(perc * (float)p->maxHp * taken));
    if (!dmg) return false;
    environmentalDamage(2, dmg, nowMs);
    return true;
}

bool World::waterBreathing() const {
    return player_ && hasAuraType(spellStateIf(*player_), 82);   // SPELL_AURA_WATER_BREATHING
}

}  // namespace offline
}  // namespace w3n
