// offline_travel.cpp — WoWVita step 5: flight paths, the hearthstone's bind point, teleports, other continents.
//
// Ports of vMaNGOS:
//   - PlayerTaxi::InitTaxiNodes (the race's first flight path) and the taximask (bit node - 1, as SMSG_SHOWTAXINODES has it)
//   - ObjectMgr::GetNearestTaxiNode / GetTaxiMountDisplayId (the flight master's node, the mount of the player's side)
//   - Player::ActivateTaxiPathTo (the checks and their ERR_TAXI* codes, the route over several paths with
//     taxi_path_transitions, paying each leg when it starts) and FlightPathMovementGenerator (32 yd/s, flying spline:
//     MoveSplineInit::SetFly is Catmull-Rom, so the server's place is on the same curve the client draws -
//     net/spline.hpp, the port of Movement/spline/spline.cpp both sides share; at the end: unmounted,
//     UNIT_FLAG_TAXI_FLIGHT off)
//   - Spell::EffectTeleportUnits: TARGET_TABLE_X_Y_Z_COORDINATES (17, spell_target_position) and
//     TARGET_INNKEEPER_COORDINATES (9, the bind point: the hearthstone, Astral Recall)
// taxi.txt carries each TaxiPath.dbc row's id ("P from to cost pathId"), so a leg's TaxiPathNode path is known
// exactly; an older taxi.txt without the id falls back to the path whose first and last points are at the two
// nodes (transports.txt has every TaxiPathNode row).
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr float kFlightSpeed = 32.0f;            // vMaNGOS PLAYER_FLIGHT_SPEED
constexpr float kInteractionDistance = 5.0f;     // vMaNGOS INTERACTION_DISTANCE
constexpr uint32_t kAuraMounted = 78, kAuraShapeshift = 36, kAuraTransform = 56, kAuraStealth = 16;
// SMSG_ACTIVATETAXIREPLY (vMaNGOS ActivateTaxiReply)
enum : uint8_t {
    ERR_TAXIOK = 0, ERR_TAXIUNSPECIFIEDSERVERERROR = 1, ERR_TAXINOSUCHPATH = 2, ERR_TAXINOTENOUGHMONEY = 3,
    ERR_TAXITOOFARAWAY = 4, ERR_TAXINOVENDORNEARBY = 5, ERR_TAXINOTVISITED = 6, ERR_TAXIPLAYERBUSY = 7,
    ERR_TAXIPLAYERALREADYMOUNTED = 8, ERR_TAXIPLAYERSHAPESHIFTED = 9, ERR_TAXIPLAYERMOVING = 10, ERR_TAXISAMENODE = 11,
    ERR_TAXINOTSTANDING = 12,
};
bool hordeRace(uint8_t race) { return race == 2 || race == 5 || race == 6 || race == 8; }
// Unit::IsInDisallowedMountForm: forms with their own model (stances, shadowform, stealth may fly)
bool disallowedMountForm(uint8_t form) {
    switch (form) {
        case 1: case 2: case 3: case 4: case 5: case 8: case 16: case 31: return true;
        default: return false;
    }
}
float dist3(float ax, float ay, float az, float bx, float by, float bz) {
    const float dx = ax - bx, dy = ay - by, dz = az - bz;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}
// Cumulative distance along the flight at each point: the Catmull-Rom segment lengths (3 steps a segment,
// SplineBase::SegLengthCatmullRom) the client's positionAt times by, so server and drawn place agree and the
// duration is the curve's length at 32 yd/s (MoveSpline::CommonInitializer). Two points have no curve: straight,
// as the client draws them.
void buildFlightDist(const std::vector<Vec3f>& pts, std::vector<float>& dist) {
    dist.assign(pts.size(), 0.0f);
    for (size_t i = 1; i < pts.size(); ++i)
        dist[i] = dist[i - 1] + (pts.size() >= 3 ? crSegLength(pts, i - 1)
                                                 : dist3(pts[i].x, pts[i].y, pts[i].z, pts[i - 1].x, pts[i - 1].y, pts[i - 1].z));
}
}  // namespace

uint32_t WorldData::taxiPathId(uint32_t from, uint32_t to) const {
    const uint64_t key = ((uint64_t)from << 32) | to;
    auto c = taxiPathCache_.find(key);
    if (c != taxiPathCache_.end()) return c->second;
    // the exact TaxiPath id from taxi.txt, when it has one and transports.txt carries that path's points
    if (const uint32_t id = taxiPaths.directPathId(from, to)) {
        const std::vector<TaxiPathNode>* nodes = pathNodes.nodes(id);
        if (nodes && nodes->size() >= 2) {
            taxiPathCache_[key] = id;
            return id;
        }
    }
    uint32_t best = 0;
    auto a = taxiNodes.find(from), b = taxiNodes.find(to);
    const TaxiNode* ta = taxiPaths.node(from);
    const TaxiNode* tb = taxiPaths.node(to);
    float ax, ay, az, bx, by, bz;
    uint32_t amap, bmap;
    bool have = false;
    if (a != taxiNodes.end() && b != taxiNodes.end()) {
        ax = a->second.x; ay = a->second.y; az = a->second.z; amap = a->second.map;
        bx = b->second.x; by = b->second.y; bz = b->second.z; bmap = b->second.map;
        have = true;
    } else if (ta && tb) {
        ax = ta->x; ay = ta->y; az = ta->z; amap = ta->map;
        bx = tb->x; by = tb->y; bz = tb->z; bmap = tb->map;
        have = true;
    }
    if (have && taxiPaths.directCost(from, to) + 1 > 0) {
        float bestScore = 1e30f;
        for (const auto& [id, nodes] : pathNodes.allPaths()) {
            if (nodes.size() < 2) continue;
            const TaxiPathNode& f = nodes.front();
            const TaxiPathNode& l = nodes.back();
            if (f.map != amap || l.map != bmap) continue;
            const float df = dist3(f.x, f.y, f.z, ax, ay, az), dl = dist3(l.x, l.y, l.z, bx, by, bz);
            if (df > 120.0f || dl > 120.0f) continue;
            if (df + dl < bestScore) { bestScore = df + dl; best = id; }
        }
    }
    taxiPathCache_[key] = best;
    return best;
}

void World::initTaxiNodes() {
    taxiMask.fill(0);
    switch (profiles_[0].race) {   // vMaNGOS PlayerTaxi::InitTaxiNodes
        case 1: learnTaxiNode(2); break;                      // human: Stormwind
        case 2: case 8: learnTaxiNode(23); break;             // orc, troll: Orgrimmar
        case 3: case 7: learnTaxiNode(6); break;              // dwarf, gnome: Ironforge
        case 4: learnTaxiNode(26); learnTaxiNode(27); break;  // night elf: Auberdine, Rut'theran Village
        case 5: learnTaxiNode(11); break;                     // undead: Undercity
        case 6: learnTaxiNode(22); break;                     // tauren: Thunder Bluff
        default: break;
    }
}

uint32_t World::nearestTaxiNode(const Entity& npc) const {   // ObjectMgr::GetNearestTaxiNode
    if (!data_) return 0;
    const bool horde = hordeRace(profiles_[0].race);
    const uint32_t map = currentMap();
    uint32_t best = 0;
    float bestD = 1e30f;
    for (const auto& [id, n] : data_->taxiNodes) {
        if (n.map != map) continue;
        if (!(horde ? n.mountHorde : n.mountAlliance)) continue;   // a node of the other side
        const float d = dist3(n.x, n.y, n.z, npc.x, npc.y, npc.z);
        if (d < bestD) { bestD = d; best = id; }
    }
    return best;
}

void World::trackMasks(uint32_t* creatures, uint32_t* resources) const {
    *creatures = *resources = 0;
    const UnitSpellState* st = player_ ? spellStateIf(*player_) : nullptr;
    if (!st) return;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k) {
            const int32_t m = st->auras[i].misc[k];
            if (m < 1 || m > 32) continue;
            if (st->auras[i].type[k] == 44) *creatures = 1u << (m - 1);   // (vMaNGOS sets, not ors: one tracking at a time)
            if (st->auras[i].type[k] == 45) *resources = 1u << (m - 1);
        }
}

uint32_t World::mountDisplayOf(const Entity& e) const {
    if (!data_) return 0;
    const UnitSpellState* st = spellStateIf(e);
    if (!st) return 0;
    for (int i = 0; i < st->auraCount; ++i)
        for (int k = 0; k < 3; ++k)
            if ((st->auras[i].effMask & (1 << k)) && st->auras[i].type[k] == kAuraMounted) {
                auto it = data_->mountDisplays.find((uint32_t)st->auras[i].misc[k]);
                if (it != data_->mountDisplays.end()) return it->second;
            }
    return 0;
}

uint32_t World::mountDisplay() const {
    if (!player_ || !data_) return 0;
    if (flightActive_) return flightMount_;
    return mountDisplayOf(*player_);
}

// The basic racial mount of each 1.12 race (the same table the .dbg mount command uses).
// A race without one (or an unknown race) returns 0: that companion simply stays on foot.
uint32_t World::racialMountSpell(uint8_t race) {
    switch (race) {
        case 1: return 458;    // Human: Brown Horse
        case 2: return 580;    // Orc: Timber Wolf
        case 3: return 6899;   // Dwarf: Gray Ram
        case 4: return 8394;   // Night Elf: Striped Nightsaber
        case 5: return 8980;   // Undead: Skeletal Horse
        case 6: return 18990;  // Tauren: Kodo
        case 7: return 10793;  // Gnome: Mechanostrider
        case 8: return 8395;   // Troll: Raptor
        default: return 0;
    }
}

// #145: when the player rides, companions summon their own race's mount; when the player
// dismounts (or the companion enters combat), they come down too. Reconciled every bot tick,
// so hiring/summoning/map transfer while the player is already mounted all settle by themselves:
// a fresh companion has no mount aura and summons one, a transferred one keeps its aura.
void World::syncCompanionMount(Entity& bot, uint32_t nowMs) {
    if (!bot.bot || !data_ || !useSpellEngine()) return;
    const bool mounted = entityMounted(bot);
    // A taxi flight is not riding: companions stay on the ground (they rejoin at the landing).
    const bool playerRiding = player_ && player_->alive() && !flightActive_ && entityMounted(*player_);
    const bool combat = bot.victim != 0 || inCombatWith(bot);
    if (!bot.alive() || combat || !playerRiding || bot.tacticalMode == 2 || bot.tacticalMode == 3) {
        if (mounted) dismount(bot, nowMs);
        return;
    }
    if (mounted || busyCasting(bot) || nowMs < bot.companionMountRetryMs) return;
    if (companionSitting(bot)) companionStand(bot);   // eating/drinking: up and ride
    if (disallowedMountForm(formOf(bot))) {           // bear/cat/moonkin: the rotation leaves the form out of combat
        bot.companionMountRetryMs = nowMs + 3000;
        return;
    }
    const uint32_t spell = racialMountSpell(profileOf(bot).race);
    if (!spell || !data_->spellInfo(spell)) {         // no racial mount in this pack: stay on foot, don't retry often
        bot.companionMountRetryMs = nowMs + 30000;
        return;
    }
    // The ordinary cast path: its cast time, not-in-combat and shapeshift rules all apply.
    // A refusal (form, silence, ...) is retried on a slow cadence, never spammed.
    bot.companionMountRetryMs = nowMs + 3000;
    if (castSpell(bot, spell, bot.guid, nullptr, nowMs, false, 0) == 0) bot.moving = false;
}

uint8_t World::activateTaxi(const std::vector<uint32_t>& nodes, const Entity* npc, uint32_t nowMs) {
    Entity* p = player_;
    if (!p || !data_ || nodes.size() < 2) return ERR_TAXIUNSPECIFIEDSERVERERROR;
    if (flightActive_) return ERR_TAXIPLAYERBUSY;
    bool combat = p->victim != 0;
    for (const Entity& e : pool_)
        if (e.used && !e.dead && e.objType == 3 && e.victim == p->guid) combat = true;
    if (combat) return ERR_TAXIPLAYERBUSY;
    for (uint32_t n : nodes)
        if (!knowsTaxiNode(n) && !resumingFlight_) return ERR_TAXINOTVISITED;
    UnitSpellState& st = spellState(*p);
    if (npc) {
        for (int i = 0; i < st.auraCount; ++i)
            for (int k = 0; k < 3; ++k)
                if (st.auras[i].type[k] == kAuraMounted) return ERR_TAXIPLAYERALREADYMOUNTED;
        if (disallowedMountForm(st.form)) return ERR_TAXIPLAYERSHAPESHIFTED;
        if (st.castSpell || st.channelSpell) return ERR_TAXIPLAYERBUSY;
    }
    if (nodes[0] == nodes[1]) return ERR_TAXISAMENODE;
    auto src = data_->taxiNodes.find(nodes[0]);
    if (src == data_->taxiNodes.end()) return ERR_TAXINOSUCHPATH;
    const TaxiNodeInfo& sn = src->second;
    if (resumingFlight_) {
    } else if (sn.x != 0 || sn.y != 0 || sn.z != 0) {
        const float dx = sn.x - p->x, dy = sn.y - p->y, dz = sn.z - p->z;
        const float lim = 2 * kInteractionDistance;
        if (sn.map != currentMap() || dx * dx + dy * dy + dz * dz > lim * lim * lim) return ERR_TAXITOOFARAWAY;
    } else if (npc) {
        return ERR_TAXIUNSPECIFIEDSERVERERROR;
    }
    // the route: each leg's path, joined where taxi_path_transitions says (default: leave at n-2, join at 1)
    std::vector<uint32_t> paths;
    std::vector<uint32_t> costs;
    for (size_t i = 0; i + 1 < nodes.size(); ++i) {
        const uint32_t cost = data_->taxiPaths.directCost(nodes[i], nodes[i + 1]);
        const uint32_t path = data_->taxiPathId(nodes[i], nodes[i + 1]);
        const auto* pn = path ? data_->pathNodes.nodes(path) : nullptr;
        if (!path || !pn || pn->size() < 2) return i == 0 ? ERR_TAXINOSUCHPATH : ERR_TAXIUNSPECIFIEDSERVERERROR;
        paths.push_back(path);
        // (vMaNGOS: the flight master's GetReputationPriceDiscount for every leg)
        costs.push_back(npc ? (uint32_t)std::lround((float)cost * repPriceMod(*npc)) : cost);
    }
    std::vector<Vec3f> pts;
    std::vector<FlightLeg> legs;
    pts.push_back({p->x, p->y, p->z});
    uint32_t total = 0;
    uint32_t lastOut = 0;
    for (size_t i = 0; i < paths.size(); ++i) {
        const auto& pn = *data_->pathNodes.nodes(paths[i]);
        uint32_t inNode = (uint32_t)pn.size() - 1;   // the last leg: to its end
        uint32_t nextOut = 0;
        if (i + 1 < paths.size()) {
            inNode = 0; nextOut = 0;
            auto t = data_->taxiTransitions.find(((uint64_t)paths[i] << 32) | paths[i + 1]);
            if (t != data_->taxiTransitions.end()) { inNode = t->second.inNode; nextOut = t->second.outNode; }
            if (!inNode) inNode = (uint32_t)pn.size() - 2;
            if (!nextOut) nextOut = 1;
        }
        FlightLeg leg;
        leg.node = nodes[i];
        leg.cost = costs[i];
        leg.point = (uint32_t)pts.size() - 1;
        legs.push_back(leg);
        for (uint32_t k = lastOut; k <= inNode && k < pn.size(); ++k) {
            if (pn[k].map != currentMap()) break;   // (no flight crosses a continent in 1.12)
            pts.push_back({pn[k].x, pn[k].y, pn[k].z});
        }
        lastOut = nextOut;
        total += costs[i];
    }
    if (pts.size() < 2) return ERR_TAXINOSUCHPATH;
    const bool horde = hordeRace(profiles_[0].race);
    const uint32_t display = horde ? sn.mountHorde : sn.mountAlliance;   // (the pack has the mount creatures' displays)
    if (!display) return ERR_TAXIUNSPECIFIEDSERVERERROR;
    if (!resumingFlight_ && p->money < total) return ERR_TAXINOTENOUGHMONEY;
    // flight: combat ends, the mount / forms / casts go (the cast case of vMaNGOS does that; the flight master case
    // refused them above), stealth goes; the first leg is paid now, the others when the flight gets to them
    for (int i = st.auraCount - 1; i >= 0; --i) {
        bool drop = false;
        for (int k = 0; k < 3; ++k) {
            const uint16_t t = st.auras[i].type[k];
            if (t == kAuraMounted || t == kAuraStealth || (disallowedMountForm(st.form) && (t == kAuraShapeshift || t == kAuraTransform)))
                drop = true;
        }
        if (drop) removeAura(*p, i);
    }
    p->victim = 0;
    if (!resumingFlight_) p->money -= legs[0].cost;   // (taken up again: that leg was paid)
    legs[0].paid = true;
    flightPts_ = std::move(pts);
    buildFlightDist(flightPts_, flightDist_);
    flightLegs_ = std::move(legs);
    flightEndNode_ = nodes.back();
    flightPathId_ = 0;
    if (resumingFlight_) trimFlightToPlayer();
    flightMount_ = display;
    flightStartMs_ = nowMs;
    flightDurMs_ = (uint32_t)(flightDist_.back() / kFlightSpeed * 1000.0f) + 1;
    flightActive_ = true;
    p->flying = true;
    if (useSpellEngine()) stashPets(nowMs);   // (bug pass: vMaNGOS unsummons the pet for the flight; it comes back on landing)
    p->moving = false;
    for (Entity& e : pool_)   // nothing keeps chasing a flying player (vMaNGOS: hostile references go offline)
        if (e.used && e.objType == 3 && e.victim == p->guid) { e.victim = 0; e.target = 0; e.aiState = 3; }
    emit(SimEvent::Message, p->guid, 0, 0, (int32_t)flightDurMs_, 0, 0xF3);   // 0xF3: the flight began (the server sends it)
    return ERR_TAXIOK;
}

uint8_t World::activateTaxiPath(uint32_t pathId, uint32_t nowMs) {
    Entity* p = player_;
    if (!p || !data_ || flightActive_) return ERR_TAXIPLAYERBUSY;
    // ActivateTaxiPathTo(pathId, spellid, nocheck=true) - the spell (EffectSendTaxi) and script
    // (SEND_TAXI_PATH) case: nocheck only skips the known-node check. Combat still refuses
    // (ERR_TAXIPLAYERBUSY), the start node must be near (below), and the path's TaxiPath cost is
    // charged at full price (discount is 1 with no flight master) - a quest flight can fail for
    // distance or money, answered with SMSG_ACTIVATETAXIREPLY like the flight master's (0xF8 here).
    // A flight taken up again after a login (ContinueTaxiFlight) is neither checked nor charged.
    auto reply = [&](uint8_t code) {
        if (!resumingFlight_) emit(SimEvent::Message, p->guid, 0, 0, (int32_t)code, 0, 0xF8);
        return code;
    };
    if (!resumingFlight_) {
        bool combat = p->victim != 0;
        for (const Entity& e : pool_)
            if (e.used && !e.dead && e.objType == 3 && e.victim == p->guid) combat = true;
        if (combat) return reply(ERR_TAXIPLAYERBUSY);
    }
    const auto* pn = data_->pathNodes.nodes(pathId);
    if (!pn || pn->size() < 2) return ERR_TAXINOSUCHPATH;
    uint32_t fromNode = 0, toNode = 0;
    const bool endsKnown = data_->taxiPaths.pathEnds(pathId, &fromNode, &toNode);
    uint32_t cost = 0;
    if (!resumingFlight_ && endsKnown) {
        // the start node's place (the pack's, else taxi.txt's N line): vMaNGOS compares the squared
        // distance with (2 * INTERACTION_DISTANCE) cubed - 1000, so about 31.6 yd, not 10 - and a
        // node on another map is too far whatever the coordinates say. A node with no place set
        // (all zeroes) skips the check, as there. An older taxi.txt without path ids knows neither
        // the start node nor the cost, so its spell flights stay free and from wherever cast.
        float nx = 0, ny = 0, nz = 0;
        uint32_t nmap = currentMap();
        auto src = data_->taxiNodes.find(fromNode);
        if (src != data_->taxiNodes.end()) { nx = src->second.x; ny = src->second.y; nz = src->second.z; nmap = src->second.map; }
        else if (const TaxiNode* n = data_->taxiPaths.node(fromNode)) { nx = n->x; ny = n->y; nz = n->z; nmap = n->map; }
        if (nx != 0 || ny != 0 || nz != 0) {
            const float dx = nx - p->x, dy = ny - p->y, dz = nz - p->z;
            const float lim = 2 * kInteractionDistance;
            if (nmap != currentMap() || dx * dx + dy * dy + dz * dz > lim * lim * lim) return reply(ERR_TAXITOOFARAWAY);
        }
        cost = data_->taxiPaths.directCost(fromNode, toNode);   // the P line's TaxiPath cost
        if (p->money < cost) return reply(ERR_TAXINOTENOUGHMONEY);
    }
    std::vector<Vec3f> pts;
    pts.push_back({p->x, p->y, p->z});
    for (const auto& n : *pn) {
        if (n.map != currentMap()) break;
        pts.push_back({n.x, n.y, n.z});
    }
    if (pts.size() < 2) return ERR_TAXINOSUCHPATH;
    // The mount and the landing node are the path's own: ActivateTaxiPathTo(pathId) flies nodes
    // {TaxiPath.from, TaxiPath.to} and GetTaxiMountDisplayId(from, team, allowed_alt_team) - the start
    // node's mount, the other side's when it has none of ours (a quest flight from the other side's
    // master). taxi.txt's P lines carry the path id since #231, so the ends are known exactly; an older
    // taxi.txt without ids (or a start node with no mount either side) keeps the nearest-node guess.
    const bool horde = hordeRace(profiles_[0].race);
    uint32_t display = 0, endNode = 0;
    float be = 1e18f;
    if (endsKnown) {
        endNode = toNode;
        auto src = data_->taxiNodes.find(fromNode);
        if (src != data_->taxiNodes.end()) {
            display = horde ? src->second.mountHorde : src->second.mountAlliance;
            if (!display) display = horde ? src->second.mountAlliance : src->second.mountHorde;
        }
    }
    if (!display || !endNode) {
        float bd = 1e18f;
        uint32_t nearEnd = 0;
        for (const auto& kv : data_->taxiNodes) {
            const TaxiNodeInfo& n = kv.second;
            if (n.map != currentMap()) continue;
            const uint32_t d = horde ? n.mountHorde : n.mountAlliance;
            const float ds = dist3(n.x, n.y, n.z, pts[1].x, pts[1].y, pts[1].z), de = dist3(n.x, n.y, n.z, pts.back().x, pts.back().y, pts.back().z);
            if (!display && d && ds < bd) { bd = ds; display = d; }
            if (de < be) { be = de; nearEnd = n.id; }
        }
        if (!endNode && be < 60.0f) endNode = nearEnd;
    }
    if (!display) display = horde ? 295 : 1149;   // (wind rider / gryphon; vMaNGOS flies unmounted, the client needs a mount)
    UnitSpellState& st = spellState(*p);
    for (int i = st.auraCount - 1; i >= 0; --i) {
        bool drop = false;
        for (int k = 0; k < 3; ++k) {
            const uint16_t t = st.auras[i].type[k];
            if (t == kAuraMounted || t == kAuraStealth || (disallowedMountForm(st.form) && (t == kAuraShapeshift || t == kAuraTransform))) drop = true;
        }
        if (drop) removeAura(*p, i);
    }
    p->victim = 0;
    p->money -= cost;   // ModifyMoney(-sourceCost), once the flight is really going
    flightPts_ = std::move(pts);
    buildFlightDist(flightPts_, flightDist_);
    flightLegs_.clear();
    flightEndNode_ = endNode;
    flightPathId_ = pathId;
    if (resumingFlight_) trimFlightToPlayer();
    flightMount_ = display;
    flightStartMs_ = nowMs;
    flightDurMs_ = (uint32_t)(flightDist_.back() / kFlightSpeed * 1000.0f) + 1;
    flightActive_ = true;
    p->flying = true;
    if (useSpellEngine()) stashPets(nowMs);
    p->moving = false;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.victim == p->guid) { e.victim = 0; e.target = 0; e.aiState = 3; }
    if (!resumingFlight_) emit(SimEvent::Message, p->guid, 0, 0, ERR_TAXIOK, 0, 0xF8);   // the reply, then the flight
    emit(SimEvent::Message, p->guid, 0, 0, (int32_t)flightDurMs_, 0, 0xF3);
    return ERR_TAXIOK;
}

// the flight starts at the route point nearest the character (the points before it dropped), the legs' points moved with it
void World::trimFlightToPlayer() {
    const Entity* p = player_;
    if (!p || flightPts_.size() < 3) return;
    size_t k = 1;
    float bd = 1e18f;
    for (size_t i = 1; i < flightPts_.size(); ++i) {
        const float d = dist3(flightPts_[i].x, flightPts_[i].y, flightPts_[i].z, p->x, p->y, p->z);
        if (d < bd) { bd = d; k = i; }
    }
    if (k <= 1) return;
    flightPts_.erase(flightPts_.begin() + 1, flightPts_.begin() + (long)k);
    const uint32_t cut = (uint32_t)(k - 1);
    for (FlightLeg& l : flightLegs_) l.point = l.point >= k ? l.point - cut : 0;
    buildFlightDist(flightPts_, flightDist_);
    flightDurMs_ = (uint32_t)(flightDist_.back() / kFlightSpeed * 1000.0f) + 1;
}

std::vector<uint32_t> World::flightRoute() const {
    std::vector<uint32_t> r;
    if (!flightActive_) return r;
    if (flightPathId_) return {0u, flightPathId_};
    size_t cur = 0;   // the leg flown now: the last one paid
    for (size_t i = 0; i < flightLegs_.size(); ++i) if (flightLegs_[i].paid) cur = i;
    for (size_t i = cur; i < flightLegs_.size(); ++i) r.push_back(flightLegs_[i].node);
    if (flightEndNode_) r.push_back(flightEndNode_);
    return r.size() >= 2 ? r : std::vector<uint32_t>();
}

bool World::resumeFlight(const std::vector<uint32_t>& route, uint32_t nowMs) {
    if (route.size() < 2 || !player_) return false;
    resumingFlight_ = true;
    const uint8_t r = route[0] == 0 ? activateTaxiPath(route[1], nowMs) : activateTaxi(route, nullptr, nowMs);
    resumingFlight_ = false;
    if (r == ERR_TAXIOK) return true;
    // (vMaNGOS: a route it can't take up again - the character goes to its start node)
    if (route[0] && data_) {
        auto n = data_->taxiNodes.find(route[0]);
        if (n != data_->taxiNodes.end() && n->second.map == currentMap()) setPosition(*player_, n->second.x, n->second.y, n->second.z, player_->o);
    }
    return false;
}

void World::flightPoint(uint32_t nowMs, float* x, float* y, float* z, float* o) const {
    // On the Catmull-Rom curve, timed as MoveSpline::ComputePosition and the client's positionAt time it:
    // a segment takes its curve length at 32 yd/s and the parameter runs evenly through that time.
    const float travelled = std::min(flightDist_.back(), (float)flightElapsed(nowMs) * kFlightSpeed / 1000.0f);
    size_t i = 1;
    while (i + 1 < flightDist_.size() && flightDist_[i] < travelled) ++i;
    const float seg = flightDist_[i] - flightDist_[i - 1];
    const float f = seg > 0.001f ? std::min(1.0f, std::max(0.0f, (travelled - flightDist_[i - 1]) / seg)) : 1.0f;
    const Vec3f& a = flightPts_[i - 1];
    const Vec3f& b = flightPts_[i];
    if (flightPts_.size() >= 3) {
        Vec3f p[4];
        crSegment(flightPts_, i - 1, p);
        float w[4], dw[4];
        crWeights(f, w);
        crDerivWeights(f, dw);
        const Vec3f at = crEval(p, w), d = crEval(p, dw);
        *x = at.x; *y = at.y; *z = at.z;
        if (o) *o = std::fabs(d.x) + std::fabs(d.y) > 1e-4f ? std::atan2(d.y, d.x) : std::atan2(b.y - a.y, b.x - a.x);
        return;
    }
    *x = a.x + (b.x - a.x) * f; *y = a.y + (b.y - a.y) * f; *z = a.z + (b.z - a.z) * f;
    if (o) *o = std::atan2(b.y - a.y, b.x - a.x);
}

void World::tickFlight(Entity& p, uint32_t nowMs) {
    if (!flightActive_) return;
    float x, y, z, o;
    flightPoint(nowMs, &x, &y, &z, &o);
    if (o < 0) o += 6.2831853f;
    setPosition(p, x, y, z, o);
    // the next leg is paid when the flight gets to its node (vMaNGOS: each path's cost at its start)
    for (FlightLeg& l : flightLegs_) {
        if (l.paid || l.point >= flightDist_.size()) continue;
        if ((float)flightElapsed(nowMs) * kFlightSpeed / 1000.0f + 0.01f < flightDist_[l.point]) continue;
        l.paid = true;
        p.money = p.money >= l.cost ? p.money - l.cost : 0;
        emit(SimEvent::Message, p.guid, 0, 0, (int32_t)l.cost, 0, 0xF1);   // 0xF1: money changed (a leg paid)
    }
    if (flightElapsed(nowMs) < flightDurMs_) return;
    flightActive_ = false;
    p.flying = false;
    flightMount_ = 0;
    const Vec3f& end = flightPts_.back();
    setPosition(p, end.x, end.y, end.z, o);
    for (int i = 0; i < kMaxGroup; ++i)   // the companions are waiting where we land
        if (Entity* b = bots_[i]) setPosition(*b, end.x + std::cos((float)i * 1.57f) * 2.0f, end.y + std::sin((float)i * 1.57f) * 2.0f, end.z, o);
    emit(SimEvent::Message, p.guid, 0, flightEndNode_, 0, 0, 0xF2);   // 0xF2: landed (flags off, unmounted)
    if (useSpellEngine()) restorePets(nowMs);
}

void World::teleportEffect(Entity& caster, Entity& unit, const SpellInfo& s, int k, uint32_t nowMs) {
    (void)nowMs;
    // remainders 19: EffectTeleportUnits moves its unit target - for a portal that is the
    // user, while the caster is the portal object itself
    if (unit.objType == 3 && !unit.bot && data_) {   // batch I: a creature's own teleport (Noth to his balcony ...): on this map, the client told
        auto it = data_->spellTargets.find(s.id);
        if (it == data_->spellTargets.end() || it->second.map != currentMap()) return;
        setPosition(unit, it->second.x, it->second.y, it->second.z, it->second.o);
        unit.netMoveState = 1;
        unit.moving = false;
        return;
    }
    const uint32_t tb = s.targetB[k], ta = s.targetA[k];
    if (unit.bot && data_ && caster.objType == 3 && !caster.bot) {   // a creature teleports a party member (companion): put where the table says, on this map
        auto it = data_->spellTargets.find(s.id);
        if (it != data_->spellTargets.end() && it->second.map == currentMap() && tb != 9 && ta != 9) {
            setPosition(unit, it->second.x, it->second.y, it->second.z, it->second.o);
            unit.netMoveState = 1; unit.moving = false; unit.victim = 0; unit.target = 0;
        }
        return;
    }
    if (!unit.self) return;
    Teleport t;
    if (tb == 9 || ta == 9) {   // TARGET_INNKEEPER_COORDINATES: the bind point
        if (!bind.set) return;
        t.map = bind.map; t.x = bind.x; t.y = bind.y; t.z = bind.z; t.o = unit.o;
    } else {                     // TARGET_TABLE_X_Y_Z_COORDINATES (17): spell_target_position
        auto it = data_ ? data_->spellTargets.find(s.id) : decltype(data_->spellTargets.end()){};
        if (!data_ || it == data_->spellTargets.end()) return;
        t.map = it->second.map; t.x = it->second.x; t.y = it->second.y; t.z = it->second.z; t.o = it->second.o;
    }
    t.pending = true;
    teleport_ = t;
}

bool World::isCompanion(uint64_t guid) const {
    for (int i = 0; i < kMaxGroup; ++i)
        if (bots_[i] && bots_[i]->guid == guid) return true;
    return false;
}

void World::teleportPlayer(float x, float y, float z, float o) {
    if (!player_) return;
    if (useSpellEngine()) removeAurasByInterrupt(*player_, 0x80000u | 0x8u | 0x10u);   // Player::TeleportTo: LEAVE_WORLD | MOVING | TURNING
    indoorState_ = -1; // destination geometry must be classified afresh
    setPosition(*player_, x, y, z, o);
    profiles_[0].x = x; profiles_[0].y = y; profiles_[0].z = z; profiles_[0].o = o;
    for (int i = 0; i < kMaxGroup; ++i)
        if (Entity* b = bots_[i]) {
            setPosition(*b, x + std::cos((float)i * 1.57f) * 2.0f, y + std::sin((float)i * 1.57f) * 2.0f, z, o);
            b->victim = 0; b->target = 0; b->moving = false;
        }
    player_->victim = 0;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && (e.victim == player_->guid || isCompanion(e.victim))) { e.victim = 0; e.target = 0; e.aiState = 3; }
}

void World::changeMap(uint32_t map, float x, float y, float z, float o, uint32_t nowMs) {
    if (!player_) return;
    if (useSpellEngine()) removeAurasByInterrupt(*player_, 0x80000u | 0x8u | 0x10u);   // Player::TeleportTo: LEAVE_WORLD | MOVING | TURNING
    indoorState_ = -1; // destination geometry must be classified afresh
    const uint32_t oldMap = currentMap();
    stashPets(nowMs);   // parity pass: the pets come along (summoned again on the other side)
    // everything of the old continent goes (creatures, objects); the player and the companions come along. The dead
    // keep their respawn time (WoWVita step 7: a dungeon left and entered again is as it was)
    for (Entity& e : pool_) {
        if (!e.used || e.self || e.bot || e.playerLike) continue;
        const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
        if (!e.summoned && e.objType == 3 && idx >= 1 && idx <= spawnRespawnAt_.size())
            spawnRespawnAt_[idx - 1] = e.dead ? std::max(e.respawnAtMs, nowMs + 5000) : 0;
        spellState_.erase(e.guid);
        brains_.erase(e.guid); chase_.erase(e.guid);
        e = Entity();
    }
    // vMaNGOS: a dungeon is unloaded (reset) 30 minutes after the last player left it
    if (data_ && data_->isInstance(oldMap)) instanceResetAt_[oldMap] = nowMs + 30u * 60u * 1000u;
    if (data_ && data_->isInstance(map)) {
        auto it = instanceResetAt_.find(map);
        const bool manualReset = it != instanceResetAt_.end() && it->second == 0;   // resetInstances marks 0
        const bool newInstance = it == instanceResetAt_.end() || nowMs >= it->second;
        if (oldMap != map) {   // T6: the hourly limit counts distinct instances; re-entering the same one is free
            if (newInstance) ++instanceGen_[map];
            if (!instanceGen_[map]) instanceGen_[map] = 1;
            const uint64_t identity = ((uint64_t)map << 32) | instanceGen_[map];
            instanceEnterTimes_.erase(std::remove_if(instanceEnterTimes_.begin(), instanceEnterTimes_.end(),
                [&](const std::pair<uint64_t, uint32_t>& e) { return (int32_t)(nowMs - e.second) > 3600000; }),
                instanceEnterTimes_.end());
            bool known = false;
            for (const auto& e : instanceEnterTimes_) known = known || e.first == identity;
            if (!known) instanceEnterTimes_.push_back({identity, nowMs});
        }
        if (newInstance) {
            for (size_t i = 0; i < data_->spawns.size() && i < spawnRespawnAt_.size(); ++i)
                if (data_->spawns[i].map == map) spawnRespawnAt_[i] = 0;   // a new instance: everything is back
            instanceResetAt_.erase(map);
            instanceResets_++;
            goEntryState_.erase(map);   // (batch H: its doors shut again)
            goSpawnState_.erase(map);
            // A raid's soft reset (trash back after 30 min out) is not a new raid: encounter flags and
            // script data live until the lockout/manual reset, or MC runes would need re-dousing while
            // their bosses stay locked dead. Dungeons start over whole.
            const auto mi = data_->mapInfo.find(map);
            if (manualReset || mi == data_->mapInfo.end() || mi->second.type != 2) {
                instanceDone_.erase(map);
                instData_.erase(map);   // (Kalimdor dungeons: the instance script's data)
            }
        }
    }
    for (Entity& e : goPool_) e = Entity();
    profiles_[0].mapId = map;
    teleportPlayer(x, y, z, o);
    flightActive_ = false;
    player_->flying = false;
    updateActivation(nowMs, true);
    updateGoActivation(nowMs, true);
    restorePets(nowMs);
    inst_ = InstanceRun();
    if (data_ && data_->isInstance(map)) instanceEnter(map, nowMs);   // every instance, scripted or not (inst_.map, leash, died/tick dispatch)
}

// T6: vMaNGOS MapManager::CanPlayerEnter + AccountMgr::CheckInstanceCount - at most 5 distinct
// instances entered in an hour (MAX_INSTANCE_PER_ACCOUNT_PER_HOUR); the same instance again is free,
// a reset one is a new instance and counts again.
bool World::instanceEntryTooMany(uint32_t map, uint32_t nowMs) {
    if (!data_ || !data_->isInstance(map)) return false;
    instanceEnterTimes_.erase(std::remove_if(instanceEnterTimes_.begin(), instanceEnterTimes_.end(),
        [&](const std::pair<uint64_t, uint32_t>& e) { return (int32_t)(nowMs - e.second) > 3600000; }),
        instanceEnterTimes_.end());
    const auto it = instanceResetAt_.find(map);
    const bool live = it != instanceResetAt_.end() && it->second != 0 && nowMs < it->second;   // still the same instance
    if (live) {
        const uint64_t identity = ((uint64_t)map << 32) | instanceGen_[map];
        for (const auto& e : instanceEnterTimes_) if (e.first == identity) return false;
    }
    return instanceEnterTimes_.size() >= 5;
}

// Parity item 9 (vMaNGOS `instance` / creature_respawn / gameobject_respawn): the instances' state as the save keeps it.
// A dungeon left (or logged out of) is saved until 30 minutes after it was left - the engine's own rule, kept - on the
// WALL clock: offline time counts, the save is gone when you come back late. A raid's script data, bosses and flags stay
// to its reset day (the session sets resetAt); its trash and doors stay only to the 30 minute soft time (softAt).
std::vector<SavedInstance> World::exportInstances(uint32_t nowMs, int64_t unixNow) const {
    std::vector<SavedInstance> out;
    if (!data_) return out;
    const uint32_t cur = currentMap();
    std::set<uint32_t> maps;
    for (const auto& [m, at] : instanceResetAt_) if (at != 0 && data_->isInstance(m)) maps.insert(m);   // (0: reset by hand)
    if (data_->isInstance(cur)) maps.insert(cur);
    for (uint32_t map : maps) {
        const auto mi = data_->mapInfo.find(map);
        const bool raid = mi != data_->mapInfo.end() && mi->second.type == 2;
        SavedInstance s;
        s.map = map;
        if (map == cur) s.softAt = unixNow + 30 * 60;
        else s.softAt = unixNow + (int64_t)(int32_t)(instanceResetAt_.at(map) - nowMs) / 1000;
        s.resetAt = s.softAt;
        if (!raid && s.softAt <= unixNow) continue;   // a dungeon past its reset is gone
        if (auto it = instanceDone_.find(map); it != instanceDone_.end()) s.done = it->second;
        if (auto it = instData_.find(map); it != instData_.end())
            for (const auto& [t, v] : it->second) s.data.push_back({t, v});
        std::sort(s.data.begin(), s.data.end());
        if (s.softAt > unixNow) {
            if (auto it = goEntryState_.find(map); it != goEntryState_.end())
                for (const auto& [k, v] : it->second) s.goEntry.push_back({k, v});
            if (auto it = goSpawnState_.find(map); it != goSpawnState_.end())
                for (const auto& [k, v] : it->second) s.goSpawn.push_back({k, v});
            std::sort(s.goEntry.begin(), s.goEntry.end()); std::sort(s.goSpawn.begin(), s.goSpawn.end());
            std::vector<uint32_t> at(spawnRespawnAt_.size());   // per spawn: engine ms it comes back (0: alive)
            for (size_t i = 0; i < spawnRespawnAt_.size(); ++i) at[i] = spawnRespawnAt_[i];
            if (map == cur)   // the dead ones lying here have not gone through changeMap yet
                for (const Entity& e : pool_) {
                    if (!e.used || e.self || e.bot || e.playerLike || e.summoned || e.objType != 3) continue;
                    const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
                    if (idx >= 1 && idx <= at.size()) at[idx - 1] = e.dead ? std::max(e.respawnAtMs, nowMs + 5000) : 0;
                }
            for (size_t i = 0; i < data_->spawns.size() && i < at.size(); ++i) {
                if (!at[i] || data_->spawns[i].map != map) continue;
                const int32_t left = (int32_t)(at[i] - nowMs);
                if (left <= 0) continue;
                s.respawn.push_back({(uint32_t)i, (uint32_t)std::min<int64_t>(unixNow + left / 1000, 0xFFFFFFFFll)});
            }
        }
        if (s.done.empty() && s.data.empty() && s.goEntry.empty() && s.goSpawn.empty() && s.respawn.empty()) continue;
        out.push_back(std::move(s));
    }
    return out;
}

void World::importInstances(const std::vector<SavedInstance>& saved, uint32_t nowMs, int64_t unixNow, uint32_t curMap) {
    if (!data_) return;
    if (spawnRespawnAt_.size() != data_->spawns.size()) spawnRespawnAt_.assign(data_->spawns.size(), 0);
    for (const SavedInstance& s : saved) {
        if (!data_->isInstance(s.map) || s.resetAt <= unixNow) continue;   // the save has expired: a new instance
        if (!s.done.empty()) instanceDone_[s.map] = s.done;
        for (const auto& [t, v] : s.data) instData_[s.map][t] = v;
        if (s.softAt <= unixNow) continue;   // (a raid's trash and doors are fresh again)
        if (s.map != curMap) instanceResetAt_[s.map] = nowMs + (uint32_t)std::min<int64_t>((s.softAt - unixNow) * 1000, 3600000);   // (inside: set when it is left)
        for (const auto& [k, v] : s.goEntry) goEntryState_[s.map][k] = v;
        for (const auto& [k, v] : s.goSpawn) goSpawnState_[s.map][k] = v;
        for (const auto& [i, at] : s.respawn)
            if (i < spawnRespawnAt_.size() && data_->spawns[i].map == s.map && (int64_t)at > unixNow)
                spawnRespawnAt_[i] = nowMs + (uint32_t)std::min<int64_t>(((int64_t)at - unixNow) * 1000, 0x7FFFFFFFll);
    }
}

// batch J: CMSG_RESET_INSTANCES (vMaNGOS Player::ResetInstances): the instances left behind are new next time; not the
// one we are in, not a raid that binds us
std::vector<uint32_t> World::resetInstances(bool raidsToo, uint32_t nowMs) {
    (void)nowMs;
    std::vector<uint32_t> done;
    for (auto it = instanceResetAt_.begin(); it != instanceResetAt_.end();) {
        const uint32_t map = it->first;
        const MapInfo* mi = data_ ? [&]() -> const MapInfo* { auto m = data_->mapInfo.find(map); return m == data_->mapInfo.end() ? nullptr : &m->second; }() : nullptr;
        if (map == currentMap() || it->second == 0 || (mi && mi->type == 2 && !raidsToo)) { ++it; continue; }   // already reset: not reported again
        done.push_back(map);
        it->second = 0;   // (gone: the next entry is a new instance)
        ++it;
    }
    return done;
}

// ---- WoWVita step 7: exploration (areatrigger_involvedrelation), graveyards
bool World::questNeedsExplore(uint32_t quest) const {
    if (!data_ || data_->exploreQuests.empty()) return false;
    static const WorldData* built = nullptr;
    static std::unordered_map<uint32_t, bool> needs;
    if (built != data_) {
        needs.clear();
        for (const auto& [t, qs] : data_->exploreQuests) for (uint32_t q : qs) needs[q] = true;
        built = data_;
    }
    return needs.count(quest) != 0;
}

void World::exploreTrigger(uint32_t trigger) {
    if (!data_) return;
    // remainders 12 (Q2): HandleAreaTriggerOpcode ignores triggers on a taxi flight, and the
    // quest credit needs a living player - enforced here as well as at the packet handler, so
    // no other caller can credit exploration mid-flight or while dead/a ghost.
    if (player_ && (!player_->alive() || player_->flying)) return;
    auto it = data_->exploreQuests.find(trigger);
    if (it == data_->exploreQuests.end()) return;
    for (uint32_t q : it->second)
        for (QuestLogEntry& e : questLog_)
            if (e.id == q && !e.explored && !e.failed) {   // parity audit Q2: a failed quest gains no progress
                e.explored = true;
                if (const QuestDef* d = data_->quest(q)) updateQuestComplete(e, *d);
            }
}

// ObjectMgr::GetClosestGraveYard: a graveyard of the zone (and our side, or both), the nearest on our map; in a dungeon
// the entrance's (map_template ghost_entrance) on the continent outside
const SafeLoc* World::closestGraveyard(uint32_t map, float x, float y, uint32_t zone) const {
    if (!data_ || data_->safeLocs.empty()) return nullptr;
    if (data_->isInstance(map)) {
        const MapInfo& mi = data_->mapInfo.at(map);
        if (mi.ghostMap >= 0) { map = (uint32_t)mi.ghostMap; x = mi.ghostX; y = mi.ghostY; }
        if (mi.linkedZone) zone = mi.linkedZone;   // (the zone the dungeon lies in: Westfall for the Deadmines)
    }
    const uint8_t race = profiles_[0].race;
    const uint32_t team = (race == 2 || race == 5 || race == 6 || race == 8) ? 67 : 469;
    const SafeLoc* best = nullptr;
    float bd = 1e30f;
    const SafeLoc* far = nullptr;   // GetClosestGraveYard's entryFar: a linked graveyard on another map (Naxxramas -> Eastern Plaguelands)
    auto consider = [&](const SafeLoc& s) {
        if (s.map != map) { if (!far) far = &s; return; }
        const float d = (s.x - x) * (s.x - x) + (s.y - y) * (s.y - y);
        if (d < bd) { bd = d; best = &s; }
    };
    for (const GraveyardLink& g : data_->graveyards) {
        if (g.zone != zone || (g.faction && g.faction != team)) continue;
        auto it = data_->safeLocs.find(g.safeLoc);
        if (it != data_->safeLocs.end()) consider(it->second);
    }
    if (best) return best;
    const SafeLoc* zoneFar = far;
    far = nullptr;
    for (const GraveyardLink& g : data_->graveyards) {   // (no graveyard for the zone: the nearest of our side on the map)
        if (g.faction && g.faction != team) continue;
        auto it = data_->safeLocs.find(g.safeLoc);
        if (it != data_->safeLocs.end()) consider(it->second);
    }
    return best ? best : zoneFar;
}

}  // namespace offline
}  // namespace w3n
