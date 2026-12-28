// offline_citizens.cpp — WoWVita: citizens, stage 1 of the pseudo players (docs/PSEUDO_PLAYERS_AUDIT.md). In-house, off by default.
//
// A citizen is a facade: a creature with a name and one task it keeps for as long as it exists - browse a vendor's stall, or
// walk back and forth between two stalls. Everything that costs anything (which stall, is the way clear) is worked out once,
// when it appears. After that a tick is a timer and, for a walker, one step along a line already known to be clear.
//
// The first attempt (codex/vault-integration) ran them as companions: every step asked for the line of sight, thousands of times
// a second in a city, and one that could not see its goal took the player's own footsteps. Citizens share none of that code,
// never look for the player, and are never companions (Entity::bot), group members or raid allies.
#include "offline_core.hpp"
#include "offline_options.hpp"

#include <algorithm>
#include <cmath>

namespace w3n {
namespace offline {

namespace {

constexpr float kAppearMin = 45.0f, kAppearMax = 95.0f;   // not in the player's face, not further than the city's own people
constexpr float kGone = 130.0f;                           // as the spawn grid's kVanishDist
constexpr float kCrowdRange = 60.0f;
constexpr int kCrowdFull = 28;       // units this near the player already: no more citizens (the client animates 40)
constexpr float kStall = 3.0f;       // how far in front of the vendor a citizen stands
constexpr float kWalkSpeed = 2.5f;
constexpr float kLegMin = 10.0f, kLegMax = 40.0f;
constexpr float kPlayerRoom = 3.0f;  // a walker waits rather than walk into the player

struct City { uint32_t zone; bool horde; const char* names[12]; };
constexpr City kCities[] = {
    {1519, false, {"Aldric", "Marian", "Osbert", "Elsbeth", "Rowan", "Tilda", "Corwin", "Hestia", "Edmund", "Lenora", "Garrick", "Sabine"}},
    {1537, false, {"Borgrim", "Hildra", "Durnan", "Brenna", "Thorgas", "Magda", "Keldric", "Ragna", "Orrin", "Dalla", "Hargan", "Signa"}},
    {1657, false, {"Aelthir", "Sylara", "Thaldis", "Nyrea", "Celorn", "Ilyana", "Faelis", "Maeriel", "Loreth", "Ashara", "Vaelon", "Elunis"}},
    {1637, true, {"Grukar", "Shagra", "Morgash", "Zugra", "Drokar", "Urzula", "Karthok", "Mogra", "Nazgrim", "Gharza", "Torgun", "Rokha"}},
    {1638, true, {"Tahoma", "Winona", "Kuruk", "Sahale", "Honaw", "Chenoa", "Motega", "Aiyana", "Hakan", "Nashoba", "Takoda", "Oneida"}},
    {1497, true, {"Mortimer", "Agatha", "Silas", "Drusilla", "Cedric", "Ophelia", "Ambrose", "Wilhelma", "Percival", "Morgana", "Lucius", "Edith"}},
};

const City* cityOf(uint32_t zone) {
    for (const City& c : kCities) if (c.zone == zone) return &c;
    return nullptr;
}

float flat(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }

}  // namespace

// The name goes with the entry: the client keeps creature names by entry, so an entry is never used for a second name.
std::string World::citizenName(uint32_t entry) const {
    const City& c = kCities[((entry - kCitizenEntry) >> 16) % (sizeof kCities / sizeof kCities[0])];
    return c.names[(entry & 0xFFFFu) % 12];
}

int World::citizenCount() const {
    int n = 0;
    for (const Entity& e : pool_) n += e.used && e.citizen;
    return n;
}

void World::removeCitizen(Entity& e) {
    const uint64_t guid = e.guid;
    emit(SimEvent::Vanish, guid, 0, 0, 0);
    spellState_.erase(guid);   // (a buff someone put on it)
    for (Entity& o : pool_) if (o.used && o.target == guid) o.target = 0;
    e = Entity();
}

// Once a second: the ones left behind go, and at most one new one comes.
void World::updateCitizens(uint32_t nowMs) {
    if (!data_ || !player_ || (int32_t)(nowMs - nextCitizenMs_) < 0) return;
    nextCitizenMs_ = nowMs + 1000;
    const uint8_t race = profiles_[0].race;
    const bool horde = race == 2 || race == 5 || race == 6 || race == 8;
    const City* city = cityOf(zoneId);
    const int want = city && city->horde == horde && !player_->flying && !data_->isInstance(currentMap())
                         ? std::min(kMaxCitizens, (int)g_realm.cityCitizens) : 0;
    int have = 0, crowd = 0, used = 0;
    for (Entity& e : pool_) {
        if (!e.used) continue;
        const float d = flat(e.x, e.y, player_->x, player_->y);
        if (e.citizen && (have >= want || d > kGone)) { removeCitizen(e); continue; }
        ++used;
        have += e.citizen;
        crowd += !e.self && !e.hidden && d < kCrowdRange;
    }
    if (have >= want || crowd >= kCrowdFull || used >= kMaxEntities - kSummonReserve || (int32_t)(nowMs - citizenLookMs_) < 0) return;
    if (!spawnCitizen((uint32_t)(city - kCities), nowMs)) citizenLookMs_ = nowMs + 4000;   // (nowhere to stand here)
}

// Where a customer of this vendor stands
void World::citizenStall(const Spawn& sp, float* x, float* y, float* z) const {
    // (more than a step up or down from the vendor is a counter or a drop: the callers turn it down)
    *x = sp.x + std::cos(sp.o) * kStall;
    *y = sp.y + std::sin(sp.o) * kStall;
    *z = sp.z;
    if (groundFn_) { float g = *z; if (groundFn_(*x, *y, *z, &g)) *z = g; }
}

// A straight walk that is clear of walls and has ground all the way (no canal, no ledge)
bool World::citizenWayClear(float ax, float ay, float az, float bx, float by, float bz) const {
    if (losFn && !losFn(ax, ay, az + 1.0f, bx, by, bz + 1.0f)) return false;
    const int n = std::max(1, (int)(flat(ax, ay, bx, by) / 2.0f));
    float z = az;
    for (int i = 1; i <= n && groundFn_; ++i) {
        const float k = (float)i / (float)n;
        float g = z;
        if (!groundFn_(ax + (bx - ax) * k, ay + (by - ay) * k, z, &g) || std::fabs(g - z) > 1.2f) return false;
        z = g;
    }
    return std::fabs(z - bz) < 2.0f;
}

bool World::spawnCitizen(uint32_t city, uint32_t nowMs) {
    // the stalls about: the vendors and trainers the city has around the player (the Forsaken are undead, type 6)
    std::vector<const Spawn*> stalls;
    const int cx0 = (int)std::floor(player_->x / 64.0f), cy0 = (int)std::floor(player_->y / 64.0f);   // (the spawn grid's cells)
    for (int cy = cy0 - 2; cy <= cy0 + 2; ++cy)
        for (int cx = cx0 - 2; cx <= cx0 + 2; ++cx) {
            auto it = spawnCells_.find(((int64_t)cx << 32) ^ (int64_t)(uint32_t)cy);
            if (it == spawnCells_.end()) continue;
            for (uint32_t idx : it->second) {
                const Spawn& sp = data_->spawns[idx];
                const CreatureTemplate* t = data_->creature(sp.entry);
                if (!t || !(t->npcFlags & 0x14u) || (t->creatureType != 7 && t->creatureType != 6) || t->rank || !t->displayId || sp.hidden || sp.disabled ||
                    !spawnEventOpen(idx) || std::fabs(sp.z - player_->z) > 25.0f) continue;
                const float d = flat(sp.x, sp.y, player_->x, player_->y);
                if (d <= kAppearMax) stalls.push_back(&sp);
            }
        }
    if (stalls.size() < 2) return false;
    auto taken = [&](float x, float y) {
        for (const Entity& e : pool_)
            if (e.used && e.citizen && (flat(e.homeX, e.homeY, x, y) < 5.0f || flat(e.moveX, e.moveY, x, y) < 5.0f)) return true;
        return false;
    };
    const size_t first = citizenRng_.below((uint32_t)stalls.size());
    const Spawn* at = nullptr;
    float x = 0, y = 0, z = 0;
    for (size_t k = 0; k < stalls.size() && !at; ++k) {
        const Spawn& sp = *stalls[(first + k) % stalls.size()];
        if (flat(sp.x, sp.y, player_->x, player_->y) < kAppearMin) continue;
        citizenStall(sp, &x, &y, &z);
        if (std::fabs(z - sp.z) > 0.6f || taken(x, y)) continue;
        if (losFn && !losFn(sp.x, sp.y, sp.z + 1.0f, x, y, z + 1.0f)) return false;   // (one look a pass: another stall next time)
        at = &sp;
    }
    if (!at) return false;
    // its looks: another trader's of this district, whose model the client has or is about to have
    const Spawn* like = nullptr;
    for (size_t k = 0; k < stalls.size(); ++k) {
        const Spawn* s = stalls[(first + 1 + k) % stalls.size()];
        if (s->entry != at->entry && (!like || flat(s->x, s->y, at->x, at->y) > 30.0f)) {
            like = s;
            if (flat(s->x, s->y, at->x, at->y) > 30.0f) break;
        }
    }
    if (!like) return false;
    const CreatureTemplate* look = data_->creature(like->entry);
    const uint32_t entry = kCitizenEntry + (city << 16) + (citizenSerial_++ & 0xFFFFu);
    const uint64_t guid = 0xF130000000000000ull | ((uint64_t)entry << 24) | 0x800000ull;
    if (entity(guid)) return false;
    Entity& e = allocate(guid);
    if (!e.used) return false;
    e.objType = 3;
    e.citizen = true;
    e.entry = entry;
    e.displayId = look->displayId;
    e.scale = look->scale;
    e.faction = look->faction;
    e.level = (uint8_t)(10 + citizenRng_.below(51));
    e.hp = (int32_t)(e.maxHp = 100);
    e.unitFlags = 0x2u | 0x100u | 0x200u;   // not attackable, by players or creatures
    e.speed = kWalkSpeed;
    e.x = e.homeX = e.moveX = x; e.y = e.homeY = e.moveY = y; e.z = e.homeZ = z;
    e.o = e.homeO = std::atan2(at->y - y, at->x - x);
    // its one task: half of them walk to a second stall and back, if there is one with a clear way; the rest browse
    if (citizenRng_.below(2))
        for (size_t k = 0, looked = 0; k < stalls.size() && looked < 4; ++k) {
            const Spawn& sp = *stalls[(first + k) % stalls.size()];
            const float d = flat(sp.x, sp.y, at->x, at->y);
            if (&sp == at || d < kLegMin || d > kLegMax || std::fabs(sp.z - at->z) > 3.0f) continue;
            float bx, by, bz;
            citizenStall(sp, &bx, &by, &bz);
            if (std::fabs(bz - sp.z) > 0.6f || taken(bx, by)) continue;
            ++looked;
            if (!citizenWayClear(x, y, z, bx, by, bz)) continue;
            e.citizenWalks = true;
            e.citizenX = bx; e.citizenY = by;
            break;
        }
    e.citizenNextMs = nowMs + 3000 + citizenRng_.below(9000);
    emit(SimEvent::Appear, guid, 0, 0, 0);
    return true;
}

void World::tickCitizen(Entity& e, uint32_t nowMs) {
    if (e.moving) {
        const float d = flat(e.x, e.y, player_->x, player_->y);
        const float ahead = (e.moveX - e.x) * (player_->x - e.x) + (e.moveY - e.y) * (player_->y - e.y);
        if ((int32_t)(nowMs - e.citizenNextMs) >= 0 || (d < kPlayerRoom && ahead > 0)) {   // (stuck, or the player is in the way)
            e.moving = false;
            e.netMoveSpeed = 0;
            e.citizenNextMs = nowMs + 5000;
            return;
        }
        // far off: a step in four, four steps long (as the city's own idle people)
        const bool far = d > 45.0f;
        if (far && (((nowMs / kSimStepMs) + (uint32_t)((e.guid >> 24) & 3)) & 3u)) return;
        stepMul_ = far ? 4.0f : 1.0f;
        moveToward(e, e.moveX, e.moveY, nowMs, 0.3f);
        stepMul_ = 1.0f;
        if (!e.moving) e.citizenNextMs = nowMs + 10000 + citizenRng_.below(15000);
        return;
    }
    if ((int32_t)(nowMs - e.citizenNextMs) < 0) return;
    if (!e.citizenWalks) {   // browsing: a word with the vendor now and then
        emit(SimEvent::Emote, e.guid, 0, 1, 0);
        e.citizenNextMs = nowMs + 12000 + citizenRng_.below(20000);
        return;
    }
    const bool atHome = flat(e.x, e.y, e.homeX, e.homeY) < flat(e.x, e.y, e.citizenX, e.citizenY);
    // (stopped halfway by the player: on to where it was going; arrived: the other end)
    if (flat(e.x, e.y, e.moveX, e.moveY) < 1.0f) {
        e.moveX = atHome ? e.citizenX : e.homeX;
        e.moveY = atHome ? e.citizenY : e.homeY;
    }
    if (flat(e.moveX, e.moveY, player_->x, player_->y) < kPlayerRoom) { e.citizenNextMs = nowMs + 5000; return; }   // (you are standing there)
    e.moving = true;
    e.citizenNextMs = nowMs + 5000 + (uint32_t)(flat(e.x, e.y, e.moveX, e.moveY) / kWalkSpeed * 1500.0f);
}

}  // namespace offline
}  // namespace w3n
