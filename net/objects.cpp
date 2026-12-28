#include "objects.hpp"

#include <cmath>
#include <cstring>

#include "inflate.hpp"
#include "text.hpp"

namespace w3n {

namespace {

// Classic UpdateFlags (u8). 1.12 values: these differ from TBC/WotLK (see WoWee comments).
enum : uint8_t {
    UPDATEFLAG_SELF = 0x01, UPDATEFLAG_TRANSPORT = 0x02, UPDATEFLAG_MELEE_ATTACKING = 0x04,
    UPDATEFLAG_HIGHGUID = 0x08, UPDATEFLAG_ALL = 0x10, UPDATEFLAG_LIVING = 0x20, UPDATEFLAG_HAS_POSITION = 0x40,
};
enum : uint8_t { UPD_VALUES = 0, UPD_MOVEMENT = 1, UPD_CREATE = 2, UPD_CREATE2 = 3, UPD_OUT_OF_RANGE = 4, UPD_NEAR = 5 };
// Pre-WotLK spline flags.
enum : uint32_t {
    SPLINE_FLYING = 0x00000200, SPLINE_FINAL_POINT = 0x00010000, SPLINE_FINAL_TARGET = 0x00020000,
    SPLINE_FINAL_ANGLE = 0x00040000, SPLINE_CATMULLROM = 0x00080000, SPLINE_CYCLIC = 0x00100000,
    SPLINE_ENTER_CYCLE = 0x00200000,
};

// mangos appendPackXYZ: 11-bit x, 11-bit y, 10-bit z, signed, quarter-yard units,
// stored as (middle - point).
Vec3f unpackDelta(uint32_t p, const Vec3f& mid) {
    int32_t x = (int32_t)(p & 0x7FF); if (x & 0x400) x -= 0x800;
    int32_t y = (int32_t)((p >> 11) & 0x7FF); if (y & 0x400) y -= 0x800;
    int32_t z = (int32_t)((p >> 22) & 0x3FF); if (z & 0x200) z -= 0x400;
    return {mid.x - x * 0.25f, mid.y - y * 0.25f, mid.z - z * 0.25f};
}

Vec3f readVec(Reader& r) {
    Vec3f v;
    v.x = r.f32(); v.y = r.f32(); v.z = r.f32();
    return v;
}

bool finite3(const Vec3f& v) { return validPosition(v.x, v.y, v.z); }   // finite and in range (coords.hpp)

}  // namespace

const char* objTypeName(ObjType t) {
    static const char* n[] = {"object", "item", "container", "unit", "player", "gameobject", "dynobject", "corpse"};
    return (uint8_t)t < 8 ? n[(uint8_t)t] : "?";
}

float WorldObject::fieldF(uint16_t i) const {
    uint32_t v = field(i);
    float f;
    memcpy(&f, &v, 4);
    return f;
}

float WorldObject::groundSpeedAt(uint32_t nowMs) const {
    if (pathActive && path.size() >= 2 && pathDurMs) {
        int32_t dt = (int32_t)(nowMs - pathStartMs);
        if (dt < 0 || (uint32_t)dt >= pathDurMs) return 0;
        float total = 0;
        for (size_t i = 1; i < path.size(); ++i) total += dist3(path[i - 1], path[i]);
        return total * 1000.0f / (float)pathDurMs;
    }
    if (type == ObjType::Player && (mv.flags & MoveFlag::MaskMoving) && !(mv.flags & MoveFlag::Root))
        return speeds.forFlags(mv.flags);
    return 0;
}

void WorldObject::positionAt(uint32_t nowMs, float out[3], float* orient) const {
    out[0] = mv.x; out[1] = mv.y; out[2] = mv.z;
    float o = mv.o;
    if (carried) {   // on a transport: tickTransports already put mv where the unit is now
        if (orient) *orient = normalizeAngle(o);
        return;
    }
    if (pathActive && pathSmooth && path.size() >= 3) {
        const size_t segs = path.size() - 1;
        std::vector<float> cum(segs + 1, 0.0f);
        for (size_t s = 0; s < segs; ++s) cum[s + 1] = cum[s] + crSegLength(path, s);
        float t = pathDurMs ? (float)(int32_t)(nowMs - pathStartMs) / (float)pathDurMs : 1.0f;
        t = std::fmin(std::fmax(t, 0.0f), 1.0f);
        const float want = t * cum[segs];
        size_t seg = 0;
        while (seg + 1 < segs && cum[seg + 1] < want) ++seg;
        float len = cum[seg + 1] - cum[seg];
        float u = len > 1e-5f ? std::fmin(1.0f, std::fmax(0.0f, (want - cum[seg]) / len)) : 1.0f;
        Vec3f p[4];
        crSegment(path, seg, p);
        float w[4], dw[4];
        crWeights(u, w);
        crDerivWeights(u, dw);
        Vec3f at = crEval(p, w), d = crEval(p, dw);
        out[0] = at.x; out[1] = at.y; out[2] = at.z;
        if (std::fabs(d.x) + std::fabs(d.y) > 1e-4f) o = std::atan2(d.y, d.x);
        if (t >= 1.0f && pathHasFinalO) o = pathFinalO;
    } else if (pathActive && path.size() >= 2) {
        float total = 0;
        for (size_t i = 1; i < path.size(); ++i)
            total += dist3(path[i - 1], path[i]);
        float t = pathDurMs ? (float)(int32_t)(nowMs - pathStartMs) / (float)pathDurMs : 1.0f;
        if (t < 0) t = 0;
        float want = t >= 1.0f ? total : t * total;
        size_t seg = 1;
        float acc = 0;
        for (; seg < path.size(); ++seg) {
            const Vec3f &a = path[seg - 1], &b = path[seg];
            float len = dist3(a, b);
            if (acc + len >= want || seg + 1 == path.size()) {
                float k = len > 1e-4f ? std::fmin(1.0f, (want - acc) / len) : 1.0f;
                out[0] = a.x + (b.x - a.x) * k;
                out[1] = a.y + (b.y - a.y) * k;
                out[2] = a.z + (b.z - a.z) * k;
                if (std::fabs(b.x - a.x) + std::fabs(b.y - a.y) > 1e-3f) o = std::atan2(b.y - a.y, b.x - a.x);
                break;
            }
            acc += len;
        }
        if (t >= 1.0f && pathHasFinalO) o = pathFinalO;
    } else if (type == ObjType::Player && (mv.flags & MoveFlag::MaskMoving) && !(mv.flags & MoveFlag::Root)) {
        // Players: dead-reckon from the last relayed key state (heartbeats arrive every 0.5 s).
        uint32_t dtMs = nowMs - posMs;
        if ((int32_t)dtMs < 0) dtMs = 0;
        if (dtMs > 1500) dtMs = 1500;
        float speed = speeds.forFlags(mv.flags);
        float fx = (mv.flags & MoveFlag::Forward) ? 1.f : (mv.flags & MoveFlag::Backward) ? -1.f : 0.f;
        float sx = (mv.flags & MoveFlag::StrafeLeft) ? 1.f : (mv.flags & MoveFlag::StrafeRight) ? -1.f : 0.f;
        float a = mv.o + std::atan2(sx, fx);
        float d = speed * dtMs / 1000.0f;
        out[0] += std::cos(a) * d;
        out[1] += std::sin(a) * d;
    }
    if (blendMs) {   // 6.83
        const uint32_t age = nowMs - blendMs;
        if ((int32_t)age >= 0 && age < kBlendMs) {
            const float k = 1.0f - (float)age / (float)kBlendMs;
            const float e = k * k;   // eases out
            out[0] += blend[0] * e; out[1] += blend[1] * e; out[2] += blend[2] * e;
        }
    }
    if (orient) *orient = normalizeAngle(o);
}

bool WorldObject::goRotation(float q[4]) const {
    if (type != ObjType::GameObject || fields.size() <= (size_t)UF::GAMEOBJECT_ROTATION + 3) return false;
    for (int i = 0; i < 4; ++i) {
        q[i] = fieldF((uint16_t)(UF::GAMEOBJECT_ROTATION + i));
        if (!std::isfinite(q[i]) || std::fabs(q[i]) > 1.5f) return false;
    }
    const float n2 = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
    if (n2 < 0.5f || n2 > 1.5f) return false;   // not a unit quaternion (all zero before the server sets it)
    const float inv = 1.0f / std::sqrt(n2);
    for (int i = 0; i < 4; ++i) q[i] *= inv;
    return true;
}

bool WorldObject::goTilt(float q[4]) const {
    if (!goRotation(q)) return false;
    return std::fabs(q[0]) > 0.02f || std::fabs(q[1]) > 0.02f;   // ~2.3 degrees
}

void ObjectTable::tickTransports(uint32_t nowMs) {
    if (!transports.loaded() && !transportsTried_ && !transportsFile_.empty()) {
        transportsTried_ = true;
        transports.load(transportsFile_);
    }
    poses_.clear();
    if (!transports.loaded()) return;
    for (auto& [g, o] : objs_) {
        if (o.type != ObjType::GameObject || !o.hasTransportProgress) continue;
        if (o.goType() == 11) {   // elevators and trams (stage 5.41): the key points of TransportAnimation.dbc, not a taxi path
            const ElevatorAnim* ea = transports.elevator(o.entry());
            if (!ea) continue;
            float q[4] = {0, 0, 0, 1};
            o.goRotation(q);
            TransportPose p = elevatorPose(*ea, o.transportProgress + (nowMs - o.posMs), o.stationary, q);
            if (!p.valid) continue;
            poses_[g] = p;
            o.mv.x = p.x; o.mv.y = p.y; o.mv.z = p.z; o.mv.o = p.o;
            o.hasPos = true;
            continue;
        }
        const GoInfo* gi = goInfo(o.entry());
        if (!gi || gi->type != 15) continue;
        float speed, accel;
        { float s = (float)gi->data[1], a = (float)gi->data[2]; speed = s; accel = a; }
        const TransportPath* path = transports.path(gi->data[0], speed, accel);
        if (!path) continue;
        const uint32_t progress = o.transportProgress + (nowMs - o.posMs);
        TransportPose p = path->at(progress, transports.period(o.entry(), path->period()));
        if (!p.valid) continue;
        poses_[g] = p;
        o.mv.x = p.x; o.mv.y = p.y; o.mv.z = p.z; o.mv.o = p.o;
        o.hasPos = true;
    }
    if (poses_.empty()) {
        for (auto& [g, o] : objs_) o.carried = false;
        return;
    }
    for (auto& [g, o] : objs_) {
        if (g == self_ || o.self) continue;
        if (!(o.mv.flags & MoveFlag::OnTransport) || !o.isUnitLike()) { o.carried = false; continue; }
        auto it = poses_.find(o.mv.transportGuid);
        if (it == poses_.end()) { o.carried = false; continue; }
        if (!o.carried || o.carriedStamp != o.mv.time) {   // a fresh packet: its offsets are the new base
            o.carriedStamp = o.mv.time;
            o.carriedBaseMs = nowMs;
            o.carriedBase[0] = o.mv.tx; o.carriedBase[1] = o.mv.ty; o.carriedBase[2] = o.mv.tz;
            o.carriedO = o.mv.to;
            o.carried = true;
        }
        float lx = o.carriedBase[0], ly = o.carriedBase[1];
        if (o.mv.flags & MoveFlag::MaskMoving) {   // walking on deck between packets
            float dtMs = (float)std::min<uint32_t>(nowMs - o.carriedBaseMs, 1500);
            float speed = o.speeds.forFlags(o.mv.flags);
            float fx = (o.mv.flags & MoveFlag::Forward) ? 1.f : (o.mv.flags & MoveFlag::Backward) ? -1.f : 0.f;
            float sx = (o.mv.flags & MoveFlag::StrafeLeft) ? 1.f : (o.mv.flags & MoveFlag::StrafeRight) ? -1.f : 0.f;
            float a = o.carriedO + std::atan2(sx, fx);
            lx += std::cos(a) * speed * dtMs / 1000.0f;
            ly += std::sin(a) * speed * dtMs / 1000.0f;
        }
        float w[3], wo;
        transportToWorld(it->second, lx, ly, o.carriedBase[2], o.carriedO, w, &wo);
        o.mv.x = w[0]; o.mv.y = w[1]; o.mv.z = w[2]; o.mv.o = wo;
    }
}

void ObjectTable::clear() {
    poses_.clear();
    objs_.clear();
    objOrder_.clear();
    created_.clear();
    petNameAsks_.clear();
    stats = ObjectStats{};
}

void ObjectTable::queueCreated(uint64_t g) {
    if (created_.size() < kMaxObjects) created_.push_back(g);
}

// Past kMaxObjects distinct GUIDs the oldest evictable object goes (never
// ourselves, never a path transport / predicted / restored ship): a server
// minting GUIDs forever then churns its own oldest creations instead of
// growing memory and per-frame iteration without bound. False only when
// nothing at all is evictable, and the caller then parses-and-discards.
bool ObjectTable::makeObjectRoom(uint64_t incoming) {
    if (objs_.size() < kMaxObjects || objs_.count(incoming)) return true;
    auto protectedObj = [&](uint64_t g, const WorldObject& o) {
        return o.self || g == self_ || o.predicted || o.restoredTransport || o.isPathTransport();
    };
    // First pass: oldest unit/gameobject/etc. Players and item/container
    // objects (our bags) go last — a GUID flood should churn its own
    // creations before it eats the inventory.
    size_t scanned = 0;
    const size_t limit = objOrder_.size();
    while (objs_.size() >= kMaxObjects && scanned < limit && !objOrder_.empty()) {
        const uint64_t g = objOrder_.front();
        objOrder_.pop_front();
        ++scanned;
        auto it = objs_.find(g);
        if (it == objs_.end() || g == incoming) continue;
        const WorldObject& o = it->second;
        if (protectedObj(g, o) || o.type == ObjType::Player || o.type == ObjType::Item || o.type == ObjType::Container) {
            objOrder_.push_back(g);
            continue;
        }
        touchObject(g);   // S6-A08: a damaged packet restores what it evicted
        poses_.erase(g);
        objs_.erase(it);
    }
    // Second pass: anything evictable at all, oldest first.
    scanned = 0;
    const size_t limit2 = objOrder_.size();
    while (objs_.size() >= kMaxObjects && scanned < limit2 && !objOrder_.empty()) {
        const uint64_t g = objOrder_.front();
        objOrder_.pop_front();
        ++scanned;
        auto it = objs_.find(g);
        if (it == objs_.end() || g == incoming) continue;
        if (protectedObj(g, it->second)) {
            objOrder_.push_back(g);
            continue;
        }
        touchObject(g);
        poses_.erase(g);
        objs_.erase(it);
    }
    if (objs_.size() >= kMaxObjects) {   // order exhausted (all protected): scan once
        for (auto it = objs_.begin(); it != objs_.end() && objs_.size() >= kMaxObjects;) {
            if (it->first == incoming || protectedObj(it->first, it->second)) { ++it; continue; }
            touchObject(it->first);
            poses_.erase(it->first);
            it = objs_.erase(it);
        }
    }
    return objs_.size() < kMaxObjects;
}

void ObjectTable::touchObject(uint64_t g) {
    if (!undo_ || undo_->objs.count(g)) return;
    auto it = objs_.find(g);
    if (it == objs_.end()) undo_->objs.emplace(g, std::nullopt);
    else undo_->objs.emplace(g, it->second);
}

void ObjectTable::touchPetNameAsked(uint32_t num) {
    if (!undo_ || undo_->petNameAsked.count(num)) return;
    auto it = petNameAsked_.find(num);
    if (it == petNameAsked_.end()) undo_->petNameAsked.emplace(num, std::nullopt);
    else undo_->petNameAsked.emplace(num, it->second);
}

WorldObject* ObjectTable::find(uint64_t g) {
    auto it = objs_.find(g);
    return it == objs_.end() ? nullptr : &it->second;
}

const WorldObject* ObjectTable::find(uint64_t g) const {
    auto it = objs_.find(g);
    return it == objs_.end() ? nullptr : &it->second;
}

size_t ObjectTable::count(ObjType t) const {
    size_t n = 0;
    for (auto& [g, o] : objs_) n += o.type == t;
    return n;
}

void ObjectTable::remove(uint64_t g) {
    if (g != self_) { touchObject(g); objs_.erase(g); poses_.erase(g); }
}

// 7.28: the transports this session has, for the next one (only the path-driven ships and zeppelins)
std::vector<ObjectTable::TransportMemory> ObjectTable::transportMemory(uint32_t nowMs) const {
    std::vector<TransportMemory> out;
    for (const auto& [g, o] : objs_) {
        if (o.type != ObjType::GameObject || o.predicted || !o.hasTransportProgress || !o.displayId() || !o.entry()) continue;
        const GoInfo* gi = goInfo(o.entry());
        if (!gi || gi->type != 15) continue;   // elevators / trams live on TransportAnimation, not on a path
        out.push_back(TransportMemory{o.entry(), o.displayId(), o.transportProgress + (nowMs - o.posMs), g});
    }
    return out;
}

uint64_t ObjectTable::restoreTransport(const TransportMemory& m, uint32_t nowMs) {
    // Only a GUID actually saved from a server's ship can carry the player. Never invent one from an entry.
    if (!m.entry || !m.display || (m.guid >> 48) != 0x1FC0u || find(m.guid) || hasTransportEntry(m.entry)) return 0;
    if (!makeObjectRoom(m.guid)) return 0;
    WorldObject o;
    o.guid = m.guid;
    o.type = ObjType::GameObject;
    o.restoredTransport = true;
    o.transportOutOfRange = true;
    o.fields.resize(32);
    o.fields[UF::OBJECT_ENTRY] = m.entry;
    o.fields[UF::GAMEOBJECT_DISPLAYID] = m.display;
    o.fields[UF::GAMEOBJECT_TYPE_ID] = 15;
    o.transportProgress = m.progress;
    o.hasTransportProgress = true;
    o.posMs = nowMs;
    objs_[m.guid] = o;
    objOrder_.push_back(m.guid);
    queueCreated(m.guid);
    return m.guid;
}

void ObjectTable::dropRestoredTransports() {
    for (auto it = objs_.begin(); it != objs_.end();) {
        if (it->second.restoredTransport) {
            poses_.erase(it->first);
            it = objs_.erase(it);
        } else ++it;
    }
}

bool ObjectTable::hasTransportEntry(uint32_t entry) const {
    for (const auto& [g, o] : objs_)
        if (o.type == ObjType::GameObject && o.entry() == entry && !o.predicted) return true;
    return false;
}

// Put a transport of the previous session on its path now: the phase is the remembered progress plus the time between the
// sessions, and the server's create (when it comes) replaces it. Its template is queried like any other object's, so
// tickTransports finds the path by itself.
uint64_t ObjectTable::addPredictedTransport(uint32_t entry, uint32_t display, uint32_t progressMs, uint32_t nowMs) {
    if (!entry || !display || hasTransportEntry(entry)) return 0;
    uint64_t g = 0xFFF0000000000000ull | (uint64_t)(entry & 0xFFFFFF);
    if (!find(g) && !makeObjectRoom(g)) return 0;
    for (auto& [gg, oo] : objs_) if (oo.predicted && oo.entry() == entry) return 0;
    WorldObject o;
    o.guid = g;
    o.type = ObjType::GameObject;
    o.predicted = true;
    o.fields.resize(32);
    o.fields[UF::OBJECT_ENTRY] = entry;
    o.fields[UF::GAMEOBJECT_DISPLAYID] = display;
    o.transportProgress = progressMs;
    o.hasTransportProgress = true;
    o.posMs = nowMs;
    objs_[g] = o;
    objOrder_.push_back(g);
    queueCreated(g);   // sendQueries asks the server for the template (type 15, path, speed)
    return g;
}

void ObjectTable::dropPredictedTransports(uint32_t entry) {
    for (auto it = objs_.begin(); it != objs_.end();) {
        if (it->second.predicted && (!entry || it->second.entry() == entry)) {
            touchObject(it->first);
            it = objs_.erase(it);
        } else ++it;
    }
}

// 7.28: what an update packet carried, block by block (the perf log)
void ObjectTable::noteBlock(const BlockNote& n) {
    if (blockNotes_.size() >= 900) return;
    blockNotes_.push_back(n);
}

// 7.27: a transport object came or went (the perf log: the client's own view, with the GUID the server used)
void ObjectTable::noteTransport(uint8_t kind, const WorldObject& o, uint64_t guid) {
    if (transportEvents_.size() >= 64) return;   // a stuck server must not grow it without end
    TransportEvent e;
    e.ms = nowMs_;
    e.kind = kind;
    e.guid = guid;
    e.entry = o.entry();
    e.display = o.displayId();
    e.progress = o.transportProgress;
    e.x = o.mv.x; e.y = o.mv.y; e.z = o.mv.z;
    transportEvents_.push_back(e);
}

uint32_t ObjectTable::fieldCap(const WorldObject& o) const {
    // S6-A10: the wide player field range belongs to the logged-in GUID
    // with player type only, whatever a SELF flag claimed.
    if (o.self && o.guid == self_ && o.type == ObjType::Player) return UF::PLAYER_END;
    switch (o.type) {
        case ObjType::Item: return 64;
        case ObjType::Container: return 128;
        case ObjType::Unit: return UF::UNIT_END;
        case ObjType::Player: return maxFieldsOther;
        case ObjType::GameObject: return 32;
        case ObjType::DynamicObject: return 32;
        case ObjType::Corpse: return 64;
        default: return 8;
    }
}

std::string ObjectTable::nameOf(uint64_t g) const {
    auto pn = playerNames_.find(g);
    if (pn != playerNames_.end()) return pn->second;
    auto it = objs_.find(g);
    return it != objs_.end() ? it->second.name : std::string();
}

bool ObjectTable::setPetName(uint32_t number, const std::string& name) {
    if (!number || name.empty()) return false;
    if (!pendingPetNames_.erase(number)) return false;   // unsolicited: cannot mint or rename a pet
    const std::string capped = capUtf8(name, kMaxNameBytes);
    petNames_.put(number, capped);   // a solicited answer after a rename (timestamp changed) may replace
    for (auto& [g, o] : objs_)
        if (o.type == ObjType::Unit && o.field(UF::UNIT_FIELD_PETNUMBER) == number) o.name = capped;
    return true;
}

void ObjectTable::applyNames(WorldObject& o) {
    if (o.type == ObjType::Player) {
        auto it = playerNames_.find(o.guid);
        if (it != playerNames_.end()) o.name = it->second;
    } else if (o.type == ObjType::Unit) {
        auto it = creatureNames_.find(o.entry());
        if (it != creatureNames_.end()) { o.name = it->second.first; o.subname = it->second.second; }
        auto rk = creatureRank_.find(o.entry());
        if (rk != creatureRank_.end()) { o.rank = rk->second.first; o.creatureType = rk->second.second; }
        if (const uint32_t num = o.field(UF::UNIT_FIELD_PETNUMBER)) {   // a pet goes by its own name
            auto pn = petNames_.find(num);
            if (pn != petNames_.end()) o.name = pn->second;
            const uint32_t stamp = o.field(UF::UNIT_FIELD_PET_NAME_TIMESTAMP);
            touchPetNameAsked(num);
            auto asked = petNameAsked_.find(num);
            if (asked == petNameAsked_.end() || asked->second != stamp) {
                petNameAsked_.put(num, stamp);
                if (petNameAsks_.size() < 1024) petNameAsks_.push_back(o.guid);
            }
        }
    } else if (o.type == ObjType::GameObject) {
        auto it = goNames_.find(o.entry());
        if (it != goNames_.end()) o.name = it->second;
    }
}

bool ObjectTable::parseFields(Reader& r, WorldObject* o) {
    uint8_t maskCount = r.u8();
    if (r.bad) return false;
    if (maskCount > 64) { stats.lastError = "update mask too long"; return false; }
    uint32_t mask[64];
    for (int i = 0; i < maskCount; ++i) mask[i] = r.u32();
    if (r.bad) return false;
    uint32_t cap = o ? fieldCap(*o) : 0;
    for (int b = 0; b < maskCount; ++b) {
        uint32_t m = mask[b];
        while (m) {
            int bit = __builtin_ctz(m);
            m &= m - 1;
            uint32_t idx = (uint32_t)b * 32 + (uint32_t)bit;
            uint32_t v = r.u32();
            if (o && idx < cap) {
                const bool known = o->fields.size() > UF::GAMEOBJECT_TYPE_ID;   // false while a create block is still being read
                if (o->fields.size() <= idx) o->fields.resize(idx + 1, 0);
                if (idx == UF::GAMEOBJECT_STATE && o->type == ObjType::GameObject && known && o->fields[idx] != v)
                    o->stateChangeMs = nowMs_ ? nowMs_ : 1;   // a change we saw happen (not the first value of a new object)
                o->fields[idx] = v;
            }
        }
    }
    return !r.bad;
}

bool ObjectTable::parseMovementBlock(Reader& r, WorldObject& o, uint32_t nowMs, bool transportTime) {
    bool speedsRead = false;
    bool coordsOk = true;
    // A block with a non-finite/absurd pose or speeds is consumed whole (so the
    // rest of the packet still parses) but never applied: the object's last good
    // movement state is restored instead of being poisoned.
    const MovementInfo keepMv = o.mv;
    const MoveSpeeds keepSpeeds = o.speeds;
    const bool keepHasPos = o.hasPos, keepPathActive = o.pathActive, keepPathHasFinalO = o.pathHasFinalO;
    const bool keepPathSmooth = o.pathSmooth, keepHasTransport = o.hasTransportProgress, keepSpeedsFresh = o.speedsFresh;
    const uint32_t keepPosMs = o.posMs, keepPathStart = o.pathStartMs, keepPathDur = o.pathDurMs;
    const uint32_t keepPathSpline = o.pathSplineId, keepTransportProgress = o.transportProgress;
    const float keepPathFinalO = o.pathFinalO;
    const std::vector<Vec3f> keepPath = o.path;
    float keepStationary[4];
    for (int i = 0; i < 4; ++i) keepStationary[i] = o.stationary[i];
    auto restore = [&]() {
        const bool self = o.self;
        o.mv = keepMv; o.speeds = keepSpeeds; o.hasPos = keepHasPos; o.posMs = keepPosMs;
        o.path = keepPath; o.pathStartMs = keepPathStart; o.pathDurMs = keepPathDur;
        o.pathSplineId = keepPathSpline; o.pathActive = keepPathActive;
        o.pathHasFinalO = keepPathHasFinalO; o.pathSmooth = keepPathSmooth; o.pathFinalO = keepPathFinalO;
        o.transportProgress = keepTransportProgress; o.hasTransportProgress = keepHasTransport;
        o.speedsFresh = keepSpeedsFresh; o.self = self;
        for (int i = 0; i < 4; ++i) o.stationary[i] = keepStationary[i];
    };
    uint8_t uf = r.u8();
    // S6-A10: UPDATEFLAG_SELF is honoured only for the logged-in GUID with
    // player type. Any other object claiming it is simply not self (its
    // field cap, relayed-move and transport handling stay ordinary). When
    // no self GUID is known yet (a replay fed without attach), the first
    // player-typed SELF claim adopts that GUID and locks it in, so later
    // claims for other GUIDs are rejected the same way.
    if (uf & UPDATEFLAG_SELF) {
        if (o.type == ObjType::Player && o.guid && (o.guid == self_ || !self_)) {
            self_ = o.guid;
            o.self = true;
        } else if (o.guid != self_) {
            o.self = false;
        }
    } else if (o.guid != self_ || o.type != ObjType::Player) {
        o.self = false;
    }
    if (uf & UPDATEFLAG_LIVING) {
        MovementInfo& m = o.mv;
        m.flags = r.u32();
        m.time = r.u32();
        m.x = r.f32(); m.y = r.f32(); m.z = r.f32(); m.o = r.f32();
        if (m.flags & MoveFlag::OnTransport) {
            m.transportGuid = transportTime ? r.packedGuid() : r.u64();
            // A packed-layout trial on a full Vanilla GUID can otherwise look like an empty / player GUID and
            // consume a plausible but misaligned field block, preventing the Turtle -> Vanilla fallback.
            if (!m.transportGuid || (m.transportGuid >> 48) == 0) return false;
            m.tx = r.f32(); m.ty = r.f32(); m.tz = r.f32(); m.to = r.f32();
            if (transportTime) r.u32();   // 6.58: Turtle
        }
        if (m.flags & MoveFlag::Swimming) m.pitch = r.f32();
        m.fallTime = r.u32();
        if (m.flags & MoveFlag::Jumping) {
            m.jumpZSpeed = r.f32(); m.jumpSin = r.f32(); m.jumpCos = r.f32(); m.jumpXYSpeed = r.f32();
        }
        if (m.flags & MoveFlag::SplineElevation) m.splineElevation = r.f32();
        o.speeds.walk = r.f32(); o.speeds.run = r.f32(); o.speeds.runBack = r.f32();
        o.speeds.swim = r.f32(); o.speeds.swimBack = r.f32(); o.speeds.turn = r.f32();
        coordsOk = validMovementInfo(m) && validMoveSpeeds(o.speeds);
        speedsRead = !r.bad && coordsOk;
        o.hasPos = true;
        o.posMs = nowMs;
        o.pathActive = false;
        if ((m.flags & MoveFlag::SplineEnabled) || (turtle && (m.flags & 0x08000000u))) {   // (6.58: Turtle may use TBC's bit)
            uint32_t sf = r.u32();
            o.pathHasFinalO = false;
            Vec3f faceSpot{}; uint64_t faceTarget = 0;
            if (sf & SPLINE_FINAL_POINT) faceSpot = readVec(r);
            else if (sf & SPLINE_FINAL_TARGET) faceTarget = r.u64();
            else if (sf & SPLINE_FINAL_ANGLE) { o.pathFinalO = r.f32(); o.pathHasFinalO = validOrientation(o.pathFinalO); }
            uint32_t passed = r.u32(), dur = r.u32();
            o.pathSplineId = r.u32();   // spline id (7.20: echoed back in CMSG_MOVE_SPLINE_DONE)
            uint32_t count = r.u32();
            if (r.bad || count > 256) { stats.lastError = "bad spline in movement block"; restore(); return false; }
            std::vector<Vec3f> pts;
            pts.reserve(count + 1);
            for (uint32_t i = 0; i < count; ++i) pts.push_back(readVec(r));
            Vec3f end = readVec(r);
            if (r.bad) { restore(); return false; }
            // Path: where the unit is now, then the remaining points to the end point.
            o.path.clear();
            o.path.push_back({m.x, m.y, m.z});
            for (auto& p : pts) if (finite3(p)) o.path.push_back(p);
            if (finite3(end)) o.path.push_back(end);
            if ((sf & (SPLINE_FINAL_POINT | SPLINE_FINAL_TARGET)) && o.path.size() >= 2) {   // #204, as in parseMonsterMove
                Vec3f at = faceSpot;
                bool have = (sf & SPLINE_FINAL_POINT) && finite3(faceSpot);
                if (sf & SPLINE_FINAL_TARGET) {
                    if (const WorldObject* t = find(faceTarget); t && t->hasPos) {
                        float q[3];
                        t->positionAt(nowMs, q);
                        at = {q[0], q[1], q[2]};
                        have = finite3(at);
                    }
                }
                const Vec3f& tail = o.path.back();
                if (have && std::fabs(at.x - tail.x) + std::fabs(at.y - tail.y) > 1e-4f) {
                    o.pathFinalO = std::atan2(at.y - tail.y, at.x - tail.x);
                    o.pathHasFinalO = true;
                }
            }
            if (o.path.size() >= 2 && dur > passed) {
                // The unit is already 'passed' ms into the spline; from its current position
                // we only need the rest. Approximate by running the full path over the remaining time
                // from the reported position (the first point is the current position).
                o.pathStartMs = nowMs;
                o.pathDurMs = dur - passed;
                o.pathSmooth = (sf & SPLINE_FLYING) != 0;
                o.pathActive = true;
            }
        }
    } else if (uf & UPDATEFLAG_HAS_POSITION) {
        const float x = r.f32(), y = r.f32(), z = r.f32(), oo = r.f32();
        if (validPose(x, y, z, oo)) {
            o.mv.x = x; o.mv.y = y; o.mv.z = z; o.mv.o = oo;
            o.hasPos = true;
            o.posMs = nowMs;
        } else coordsOk = false;
    }
    if (uf & UPDATEFLAG_HIGHGUID) r.u32();
    if (uf & UPDATEFLAG_ALL) r.u32();
    if (uf & UPDATEFLAG_MELEE_ATTACKING) r.packedGuid();
    if (uf & UPDATEFLAG_TRANSPORT) {
        o.transportProgress = r.u32();
        o.hasTransportProgress = true;
        o.stationary[0] = o.mv.x; o.stationary[1] = o.mv.y; o.stationary[2] = o.mv.z; o.stationary[3] = o.mv.o;   // the create block carries the resting place
    }
    if (speedsRead && !r.bad) o.speedsFresh = true;   // #331: only a block that parsed whole (a failed trial restores the object)
    if (!coordsOk && !r.bad) restore();   // consumed but refused: last good pose/speeds stand
    return !r.bad;
}

bool ObjectTable::parseMovementOrCreate(Reader& r, WorldObject& o, uint32_t nowMs, bool withFields) {
    if (!turtle) return parseMovementBlock(r, o, nowMs) && (!withFields || parseFields(r, &o));
    // 6.58: Turtle's layout first (a u32 after the transport position), then 1.12's, as WoWee (TurtlePacketParsers::parseUpdateObject).
    // They differ only for a unit on a transport; the whole block (with its fields) decides.
    const size_t at = r.pos;
    const WorldObject keep = o;
    if (parseMovementBlock(r, o, nowMs, true) && (!withFields || parseFields(r, &o))) return true;
    o = keep;
    r.pos = at;
    r.bad = false;
    stats.lastError.clear();
    ++stats.turtleFallbacks;
    return parseMovementBlock(r, o, nowMs, false) && (!withFields || parseFields(r, &o));
}

bool ObjectTable::parseUpdate(const uint8_t* p, size_t n, uint32_t nowMs) {
    if (undo_) return parseUpdateInner(p, n, nowMs);   // already inside a packet transaction
    UpdateUndo undo;
    undo.created = created_.size();
    undo.petNameAsks = petNameAsks_.size();
    undo.transportEvents = transportEvents_.size();
    undo.blockNotes = blockNotes_.size();
    undo.self = self_;
    undo.stats = stats;
    undo_ = &undo;
    const bool ok = parseUpdateInner(p, n, nowMs);
    undo_ = nullptr;
    if (!ok) {
        // S6-A08: roll the whole packet back; prior object state survives.
        const std::string err = stats.lastError;
        for (auto& [g, prior] : undo.objs) {
            if (prior) objs_[g] = std::move(*prior);
            else objs_.erase(g);
        }
        for (auto& [num, prior] : undo.petNameAsked) {
            if (prior) petNameAsked_[num] = *prior;
            else petNameAsked_.erase(num);
        }
        created_.resize(undo.created);
        petNameAsks_.resize(undo.petNameAsks);
        transportEvents_.resize(undo.transportEvents);
        blockNotes_.resize(undo.blockNotes);
        self_ = undo.self;
        stats = undo.stats;
        stats.lastError = err.empty() ? "update packet rejected" : err;
    }
    return ok;
}

bool ObjectTable::parseUpdateInner(const uint8_t* p, size_t n, uint32_t nowMs) {
    nowMs_ = nowMs;
    Reader r(p, n);
    uint32_t count = r.u32();
    r.u8();   // has transport
    if (r.bad || count > 4096) { stats.lastError = "bad update header"; return false; }
    {   // 7.28: packet summary for the perf log
        BlockNote s;
        s.kind = 1;
        s.entry = count;              // blocks announced
        s.size = (uint32_t)n;         // bytes of the body
        noteBlock(s);
    }
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t type = r.u8();
        if (r.bad || type > UPD_NEAR) { stats.lastError = "bad update block type " + std::to_string(type); return false; }
        stats.blocks[type]++;
        switch (type) {
            case UPD_VALUES: {
                uint64_t g = r.packedGuid();
                { BlockNote bn; bn.type = 0; bn.guid = g; noteBlock(bn); }   // 7.28
                WorldObject* o = find(g);
                if (o) touchObject(g);
                const uint32_t entryWas = o ? o->entry() : 0;
                if (!parseFields(r, o)) { stats.lastError = "VALUES block truncated"; return false; }
                if (o) applyNames(*o);
                if (o && o->entry() != entryWas && entryWas) queueCreated(g);   // (Creature::UpdateEntry: ask for the new template)
                break;
            }
            case UPD_MOVEMENT: {
                uint64_t g = r.u64();   // full GUID here, unlike every other block
                { BlockNote bn; bn.type = 1; bn.guid = g; noteBlock(bn); }   // 7.28
                WorldObject tmp;
                WorldObject* o = find(g);
                if (o) touchObject(g);
                if (!parseMovementOrCreate(r, o ? *o : tmp, nowMs, false)) { stats.lastError = "MOVEMENT block truncated"; return false; }
                break;
            }
            case UPD_CREATE:
            case UPD_CREATE2: {
                uint64_t g = r.packedGuid();
                uint8_t ot = r.u8();
                if (r.bad || ot > 7 || !g) { stats.lastError = "bad object type"; return false; }
                // S6-A10: the logged-in GUID is a player; a CREATE that
                // morphs it into something else rejects the whole packet.
                if (g == self_ && (ObjType)ot != ObjType::Player) { stats.lastError = "self object is not a player"; return false; }
                bool existed = objs_.count(g) != 0;
                const uint32_t entryWas = existed ? objs_[g].entry() : 0;
                const bool admitted = existed || makeObjectRoom(g);
                if (admitted) touchObject(g);
                WorldObject discarded;
                WorldObject& o = admitted ? objs_[g] : discarded;   // full of protected objects: parse and drop
                // S6-A10: a re-create starts from clean fields/movement, so
                // values absent from the new mask cannot linger as ghosts.
                // Names come back from the query caches in applyNames().
                o = WorldObject{};
                o.guid = g;
                o.type = (ObjType)ot;
                o.self = g == self_ && (ObjType)ot == ObjType::Player;
                if (!parseMovementOrCreate(r, o, nowMs, true)) {
                    if (stats.lastError.empty()) stats.lastError = "CREATE block truncated";
                    return false;   // S6-A08: the undo log restores/erases as needed
                }
                if (const uint32_t num = existed ? 0 : o.field(UF::UNIT_FIELD_PETNUMBER); num && !petNames_.count(num)) {
                    touchPetNameAsked(num);
                    petNameAsked_.erase(num);   // back in view and the last question went unanswered: ask again
                }
                applyNames(o);
                BlockNote bn;   // 7.28
                bn.type = (uint8_t)(type == UPD_CREATE ? 2 : type);
                bn.objType = ot;
                bn.guid = g;
                bn.entry = o.entry();
                bn.display = o.displayId();
                noteBlock(bn);
                if (!existed && admitted) {
                    objOrder_.push_back(g);
                    if (objOrder_.size() > kMaxObjects * 2 + 64) {   // drop stale GUIDs
                        std::deque<uint64_t> kept;
                        for (uint64_t x : objOrder_) if (objs_.count(x)) kept.push_back(x);
                        objOrder_.swap(kept);
                    }
                }
                if (admitted && (!existed || (o.entry() && o.entry() != entryWas))) queueCreated(g);   // (re-)query the template
                if (admitted && o.type == ObjType::GameObject && o.hasTransportProgress) {
                    o.transportOutOfRange = false;
                    o.restoredTransport = false;
                    noteTransport(existed ? 3 : 0, o, g);
                    if (!existed) dropPredictedTransports(o.entry());   // 7.28: the server's object replaces our guess
                }
                break;
            }
            case UPD_OUT_OF_RANGE:
            case UPD_NEAR: {
                uint32_t k = r.u32();
                if (r.bad || k > 65536) { stats.lastError = "bad out-of-range block"; return false; }
                for (uint32_t j = 0; j < k; ++j) {
                    uint64_t g = r.packedGuid();
                    { BlockNote bn; bn.type = (uint8_t)(type == UPD_OUT_OF_RANGE ? 3 : 4); bn.guid = g; noteBlock(bn); }   // 7.28
                    if (type == UPD_OUT_OF_RANGE) {
                        // Unlike units / elevators, a ship has a complete multi-map path. Forgetting it here
                        // makes it invisible on its next approach if the server only re-announces it on departure.
                        // The initial create may be followed by OUT_OF_RANGE before its template query is sent.
                        if (WorldObject* ship = find(g); ship && ship->isPathTransport() && !ship->predicted) {
                            touchObject(g);
                            ship->transportOutOfRange = true;
                            noteTransport(4, *ship, g);
                            continue;
                        }
                        if (const WorldObject* gone = find(g))
                            if (gone->type == ObjType::GameObject && gone->hasTransportProgress) noteTransport(1, *gone, g);
                        remove(g);
                    }
                }
                if (r.bad) return false;
                break;
            }
        }
    }
    return true;
}

bool ObjectTable::parseMonsterMove(Reader& r, uint32_t nowMs) {
    uint64_t g = r.packedGuid();
    Vec3f start = readVec(r);
    const uint32_t splineId = r.u32();   // 7.20: echoed back in CMSG_MOVE_SPLINE_DONE
    uint8_t kind = r.u8();
    if (r.bad || !finite3(start)) return false;
    WorldObject tmp;
    WorldObject* op = find(g);
    WorldObject& o = op ? *op : tmp;
    float drawn[3] = {start.x, start.y, start.z};   // 6.83: where it was drawn a moment ago
    float drawnYaw = o.mv.o;
    const bool hadPos = op && o.hasPos && !o.carried &&
                        (o.type == ObjType::Unit || (o.type == ObjType::Player && !o.self));
    if (hadPos) o.positionAt(nowMs, drawn, &drawnYaw);
    // Parse and validate the whole spline before touching the object: a bad
    // point must leave the last good pose/path standing, not half-apply.
    Vec3f faceSpot{}; uint64_t faceTarget = 0;
    float finalO = 0;
    bool hasFinalO = false;
    switch (kind) {
        case 0: break;                                   // normal
        case 1: break;                                   // stop: nothing follows
        case 2: faceSpot = readVec(r); break;            // face a spot at the end of the spline
        case 3: faceTarget = r.u64(); break;             // face a target at the end of the spline
        case 4: finalO = r.f32(); hasFinalO = validOrientation(finalO); break;   // final angle
        default: return false;
    }
    if (r.bad) return false;
    std::vector<Vec3f> path;
    uint32_t flags = 0, dur = 0;
    if (kind != 1) {
        flags = r.u32();
        if (turtle && (flags & 0x00400000u)) { r.u8(); r.u32(); }   // 6.58: Turtle's Animation: type, start time (WoWee readSplineBodyHead)
        dur = r.u32();
        if (turtle && (flags & 0x00000800u)) { r.f32(); r.u32(); }  // Parabolic: vertical acceleration, start time
        uint32_t count = r.u32();
        if (r.bad || count == 0 || count > 1000) return false;
        // Uncompressed (Catmull-Rom/flying/cyclic): count absolute points.
        // Linear: destination, then count-1 packed offsets from the midpoint.
        size_t left = r.left();
        bool uncompressed;
        if (left == (size_t)count * 12) uncompressed = true;
        else if (left == 12 + (size_t)(count - 1) * 4) uncompressed = false;
        else uncompressed = (flags & (SPLINE_FLYING | SPLINE_CATMULLROM | SPLINE_CYCLIC | SPLINE_ENTER_CYCLE)) != 0;
        path.push_back(start);
        if (uncompressed) {
            for (uint32_t i = 0; i < count; ++i) path.push_back(readVec(r));
        } else {
            Vec3f dest = readVec(r);
            if (!finite3(dest)) return false;
            Vec3f mid{(start.x + dest.x) * 0.5f, (start.y + dest.y) * 0.5f, (start.z + dest.z) * 0.5f};
            for (uint32_t i = 1; i < count; ++i) path.push_back(unpackDelta(r.u32(), mid));
            path.push_back(dest);
        }
        if (r.bad) return false;
        for (auto& pt : path) if (!finite3(pt)) return false;
        if (kind == 2 || kind == 3) {   // #204: the end facing is toward the spot / target, from where the spline ends
            Vec3f at = faceSpot;
            bool have = kind == 2 && finite3(faceSpot);
            if (kind == 3) {
                if (const WorldObject* t = find(faceTarget); t && t->hasPos) {
                    float q[3];
                    t->positionAt(nowMs, q);
                    at = {q[0], q[1], q[2]};
                    have = finite3(at);
                }
            }
            const Vec3f& end = path.back();
            if (have && std::fabs(at.x - end.x) + std::fabs(at.y - end.y) > 1e-4f) {
                finalO = std::atan2(at.y - end.y, at.x - end.x);
                hasFinalO = true;
            }
        }
    }
    o.pathSplineId = splineId;
    o.mv.x = start.x; o.mv.y = start.y; o.mv.z = start.z;
    // #204: the facing it was last drawn with becomes its standing facing. Without this a stop packet
    // (pathActive off) fell back to the create block's orientation, however it had turned since.
    if (hadPos) o.mv.o = drawnYaw;
    if (hadPos) {
        const float bx = drawn[0] - start.x, by = drawn[1] - start.y, bz = drawn[2] - start.z;
        const float d = std::sqrt(bx * bx + by * by + bz * bz);
        if (d > 0.05f && d < 8.0f) { o.blend[0] = bx; o.blend[1] = by; o.blend[2] = bz; o.blendMs = nowMs ? nowMs : 1; }
        else o.blendMs = 0;   // (a teleport, or nothing to hide)
    }
    o.posMs = nowMs;
    o.hasPos = true;
    o.pathHasFinalO = hasFinalO;
    if (hasFinalO) o.pathFinalO = finalO;
    if (kind == 1) { o.pathActive = false; return true; }   // stop (mv.o keeps the spline's last facing)
    o.path = std::move(path);
    o.pathSmooth = (flags & SPLINE_FLYING) != 0;
    o.pathStartMs = nowMs;
    o.pathDurMs = dur;
    o.pathActive = true;
    return true;
}

bool ObjectTable::handle(uint16_t op, const Bytes& data, uint32_t nowMs) {
    switch (op) {
        case ObjOp::SMSG_UPDATE_OBJECT:
            stats.updatePackets++;
            if (!parseUpdate(data.data(), data.size(), nowMs)) stats.failedPackets++;
            return true;
        case ObjOp::SMSG_COMPRESSED_UPDATE_OBJECT: {
            stats.compressedPackets++;
            Reader r(data);
            uint32_t size = r.u32();
            Bytes out;
            // S6-A07: cap the announced decompressed size near real update
            // sizes (a crowded login burst is far below 1 MiB) before any
            // allocation or inflate work follows it.
            if (r.bad || size == 0 || size > (1u << 20) ||
                !zlibInflate(data.data() + 4, data.size() - 4, out, size, 1u << 20)) {
                stats.failedPackets++;
                stats.lastError = "inflate failed";
                return true;
            }
            stats.inflatedIn += data.size();
            stats.inflatedOut += out.size();
            if (!parseUpdate(out.data(), out.size(), nowMs)) stats.failedPackets++;
            return true;
        }
        case ObjOp::SMSG_DESTROY_OBJECT: {
            Reader r(data);
            uint64_t g = r.u64();
            if (!r.bad) {
                if (const WorldObject* gone = find(g))
                    if (gone->type == ObjType::GameObject && gone->hasTransportProgress) noteTransport(2, *gone, g);
                remove(g); stats.destroys++;
            }
            return true;
        }
        case ObjOp::SMSG_MONSTER_MOVE: {
            // 6.58: a Turtle server may send the body zlib-compressed (u32 size, then a zlib stream) and wrapped as a sub-packet
            // (u8 size, u16 opcode, body) - WoWee MovementHandler::handleMonsterMove
            if (turtle && data.size() >= 6 && data[4] == 0x78 && (data[5] == 0x01 || data[5] == 0x9C || data[5] == 0xDA || data[5] == 0x5E)) {
                const uint32_t size = data[0] | (data[1] << 8) | (data[2] << 16) | ((uint32_t)data[3] << 24);
                Bytes out;
                if (size == 0 || size > 65536 || !zlibInflate(data.data() + 4, data.size() - 4, out, size)) {
                    stats.monsterMoveFails++;
                    return true;
                }
                ++stats.turtleCompressedMoves;
                if (out.size() >= 3 && (size_t)out[0] + 1 == out.size() && (uint16_t)(out[1] | (out[2] << 8)) == ObjOp::SMSG_MONSTER_MOVE)
                    out.erase(out.begin(), out.begin() + 3);
                Reader r(out);
                if (parseMonsterMove(r, nowMs)) stats.monsterMoves++;
                else stats.monsterMoveFails++;
                return true;
            }
            Reader r(data);
            if (parseMonsterMove(r, nowMs)) stats.monsterMoves++;
            else stats.monsterMoveFails++;
            return true;
        }
        case ObjOp::SMSG_COMPRESSED_MOVES: {
            Reader r(data);
            uint32_t size = r.u32();
            Bytes out;
            // S6-A07: as compressed updates, capped near real move batches.
            if (r.bad || size == 0 || size > (256u << 10) ||
                !zlibInflate(data.data() + 4, data.size() - 4, out, size, 256u << 10)) {
                stats.lastError = "inflate failed (moves)";
                return true;
            }
            // S6-A08: validate the sub-packet framing whole before applying
            // any of it; a truncated tail drops the batch, not half of it.
            {
                Reader scan(out);
                bool framingOk = true;
                while (scan.left() > 0) {
                    if (scan.left() < 3) { framingOk = false; break; }
                    const uint8_t len = scan.u8();
                    scan.u16();
                    if (len < 2 || scan.left() < (size_t)len - 2) { framingOk = false; break; }
                    scan.skip(len - 2);
                }
                if (!framingOk || scan.bad) { stats.lastError = "compressed moves framing truncated"; return true; }
            }
            stats.compressedMoves++;
            Reader in(out);
            while (in.left() >= 3) {
                uint8_t len = in.u8();
                uint16_t sub = in.u16();
                Bytes body(out.begin() + (long)in.pos, out.begin() + (long)(in.pos + len - 2));
                in.skip(len - 2);
                if (sub == ObjOp::SMSG_MONSTER_MOVE) handle(sub, body, nowMs);
            }
            return true;
        }
        case ObjOp::SMSG_NAME_QUERY_RESPONSE: {
            Reader r(data);
            uint64_t g = r.u64();
            std::string name = capUtf8(r.cstr(), kMaxNameBytes);
            if (r.bad || !g || name.empty()) return true;
            if (!pendingNames_.erase(g)) return true;   // unsolicited: no minting, no renaming
            if (!playerNames_.putIfAbsent(g, name)) return true;   // first answer stands
            if (WorldObject* o = find(g)) o->name = name;
            stats.nameAnswers++;
            return true;
        }
        case ObjOp::SMSG_CREATURE_QUERY_RESPONSE: {
            Reader r(data);
            uint32_t entry = r.u32();
            if (r.bad) return true;
            if (entry & 0x80000000u) { pendingCreatures_.erase(entry & 0x7FFFFFFFu); return true; }   // unknown entry
            std::string name = capUtf8(r.cstr(), kMaxNameBytes);
            r.cstr(); r.cstr(); r.cstr();
            std::string sub = capUtf8(r.cstr(), kMaxNameBytes);
            const uint32_t tflags = r.u32();   // type flags (0x1 tameable, 0x100 herb, 0x200 mine)
            const bool tflagsOk = !r.bad;
            const uint32_t ctype = r.u32();
            r.u32();   // family
            const uint32_t rank = r.u32();
            if (!pendingCreatures_.erase(entry)) return true;   // unsolicited
            if (!creatureNames_.putIfAbsent(entry, {name, sub})) return true;   // first answer stands
            if (tflagsOk) creatureTypeFlags_.put(entry, tflags);
            const uint8_t rk = r.bad || rank > 4 ? 0 : (uint8_t)rank, ct = r.bad || ctype > 255 ? 0 : (uint8_t)ctype;
            creatureRank_.put(entry, {rk, ct});
            for (auto& [g, o] : objs_)
                if (o.type == ObjType::Unit && o.entry() == entry) applyNames(o);
            stats.creatureAnswers++;
            return true;
        }
        case ObjOp::SMSG_GAMEOBJECT_QUERY_RESPONSE: {
            Reader r(data);
            uint32_t entry = r.u32();
            if (r.bad) return true;
            if (entry & 0x80000000u) { pendingGos_.erase(entry & 0x7FFFFFFFu); return true; }
            GoInfo gi;
            gi.type = r.u32();
            r.u32();   // display id
            std::string name = capUtf8(r.cstr(), kMaxNameBytes);
            r.cstr(); r.cstr(); r.cstr();   // name2..4
            if (r.left() > 96) r.cstr();     // 1.12.1: the icon name
            for (int k = 0; k < 24 && r.left() >= 4; ++k) gi.data[k] = r.u32();
            if (!pendingGos_.erase(entry)) return true;   // unsolicited
            if (!goNames_.putIfAbsent(entry, name)) return true;   // first answer stands
            goInfo_.putIfAbsent(entry, gi);
            for (auto& [g, o] : objs_)
                if (o.type == ObjType::GameObject && o.entry() == entry) o.name = name;
            stats.gameobjectAnswers++;
            return true;
        }
        default:
            break;
    }
    if (MoveOp::isRelayedMove(op)) {
        Reader r(data);
        uint64_t g = r.packedGuid();
        MovementInfo m;
        const size_t start = r.pos;
        if (turtle) {
            if (!readMovementInfo(r, m, true) || r.left() != 0) {
                r.pos = start; r.bad = false; m = MovementInfo{};
                if (!readMovementInfo(r, m)) return true;
            }
        } else if (!readMovementInfo(r, m)) return true;
        if (WorldObject* o = find(g)) {
            if (o->self) return true;   // our own echo (should not happen)
            o->mv = m;
            o->posMs = nowMs;
            o->hasPos = true;
            o->pathActive = false;
            stats.playerMoves++;
        }
        return true;
    }
    return false;
}

}  // namespace w3n
