#pragma once
#include <algorithm>
#include <cmath>

namespace terrain_guard {

// Cover every tile intersecting the walker's swept bounding box for an ordinary
// frame. The box must be shorter than one tile on each axis; otherwise corner
// samples cannot prove readiness of intermediate tiles. Transfers are handled
// separately by the caller, not treated as a long walking step.
template<class Ready>
bool corridorReady(float x, float y, float nx, float ny, float radius, float tileSize, Ready ready) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(nx) || !std::isfinite(ny) ||
        !std::isfinite(radius) || !std::isfinite(tileSize) || radius < 0 || tileSize <= 0) return false;
    const float loX = std::min(x, nx) - radius, hiX = std::max(x, nx) + radius;
    const float loY = std::min(y, ny) - radius, hiY = std::max(y, ny) + radius;
    if (hiX - loX >= tileSize || hiY - loY >= tileSize) return false;
    return ready(loX, loY) && ready(loX, hiY) && ready(hiX, loY) && ready(hiX, hiY);
}

// Try the original input, then independent axis alternatives. Never reuse a
// coordinate from a rejected/corrected path as though it had been swept on a
// different path. Callbacks see local candidate coordinates, never player state.
struct Step { float x, y; bool accepted; };
// Even successful axis fallbacks and wall slides can conceal a failed
// intended direction. The intended endpoint, not merely accepted, is key.
inline bool constrainedStep(float wantedX,float wantedY,const Step& step) {
    return !step.accepted || std::hypot(wantedX-step.x,wantedY-step.y)>0.005f;
}
template<class Clip, class Accept>
Step chooseStep(float x, float y, float nx, float ny, float maxStep, Clip clip, Accept accept) {
    auto bounded = [&](float tx, float ty) {
        return std::isfinite(x) && std::isfinite(y) && std::isfinite(tx) && std::isfinite(ty) &&
               std::isfinite(maxStep) && maxStep > 0 && std::hypot(tx - x, ty - y) <= maxStep;
    };
    if (!bounded(nx, ny)) return {x, y, false};
    auto attempt = [&](float tx, float ty) -> Step {
        if (!bounded(tx, ty) || !clip(tx, ty) || !bounded(tx, ty) || !accept(tx, ty))
            return {x, y, false};
        return {tx, ty, true};
    };
    Step s = attempt(nx, ny);
    if (s.accepted) return s;
    if (nx != x && ny != y) {
        s = attempt(nx, y);
        if (s.accepted) return s;
        s = attempt(x, ny);
        if (s.accepted) return s;
    }
    return {x, y, false};
}

// Emergency rollback of support-based XY vetoes. A clipped step is a
// horizontal decision only: no proof of floor continuity is required.
template<class Clip>
Step chooseWallStep(float x,float y,float nx,float ny,Clip clip) {
    return chooseStep(x,y,nx,ny,8.0f,clip,[](float,float){return true;});
}

// Bound extra floor queries to longer moves (ordinary short walking frames
// still make one endpoint query). This samples the chord, not a continuous
// capsule proof: cracks smaller than the spacing require geometric checks.
constexpr float supportSpacing = 0.35f;
// A walker can straddle a narrow joint between authored floor meshes.
// Keep the bound below the diameter of the player's collision footprint.
// A centreline gap may be spanned only if both sides are within the
// physical radius of the walker and are independently real floor surfaces.
constexpr float walkJointMaxGap = 0.25f;
constexpr float walkJointHeight = 0.30f;
// Independently quantized WMO edges can be separated by a few code units.
// A microscopic seam may connect ordinary steps, but a wider open gap
// must still connect nearly level surfaces.
constexpr float walkQuantizedGap = 0.025f;
inline float jointHeightLimit(double gap,float step) {
    return gap<=walkQuantizedGap ? step : walkJointHeight;
}
inline bool walkJointHeightAt(float a, float b, float upper, bool haveA, bool haveB,
                              bool buildingA, bool buildingB, float& out,float maxHeight=walkJointHeight) {
    if (!haveA || !haveB || !(buildingA || buildingB) ||
        !std::isfinite(a) || !std::isfinite(b) || !std::isfinite(upper) ||
        a > upper || b > upper || std::fabs(a-b) > maxHeight) return false;
    out = std::min(a,b);
    return true;
}
constexpr float maxWalkStep = 8.0f;
template<class Probe>
bool sampleSupportPath(float x, float y, float nx, float ny, Probe probe) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(nx) || !std::isfinite(ny)) return false;
    const float length = std::hypot(nx-x, ny-y);
    if (!std::isfinite(length) || length > maxWalkStep) return false;
    const int count = std::max(1, static_cast<int>(std::ceil(length/supportSpacing)));
    for (int i=1; i<=count; ++i) {
        const float t = static_cast<float>(i)/count;
        // Use the exact requested endpoint, not a rounded reconstruction.
        if (!probe(i==count ? nx : x+(nx-x)*t, i==count ? ny : y+(ny-y)*t)) return false;
    }
    return true;
}

// Downward sweeps may only land on a real surface crossed from above.
// The small shared tolerance accommodates quantisation at existing contact,
// not the ordinary walker's step-up allowance.
constexpr float landingTolerance = 0.03f;
inline bool reachableStepUp(float feet, float floor, float step) {
    return std::isfinite(feet) && std::isfinite(floor) && std::isfinite(step) &&
           floor > feet + landingTolerance && floor <= feet + step && step > 0;
}
inline void addSupport(float candidate, float upper, bool& found, float& best) {
    if (std::isfinite(candidate) && std::isfinite(upper) && candidate <= upper &&
        (!found || candidate > best)) { found = true; best = candidate; }
}
inline bool crossedSupport(float from, float to, float support, bool found) {
    return found && std::isfinite(from) && std::isfinite(to) && std::isfinite(support) &&
           to < from && support <= from + landingTolerance && to <= support;
}

// Classic gravity and terminal velocity (AzerothCore MovementUtil:
// gravity 19.291105, terminalVelocity 60.148003 yd/s). The cap bounds
// per-frame dz on hitches and keeps fall timing Classic-like.
constexpr float kGravity = 19.291105f;
constexpr float kTerminalVelocity = 60.148003f;
inline float applyGravity(float velocity, float dt) {
    if (!std::isfinite(velocity) || !std::isfinite(dt) || dt <= 0) return velocity;
    return std::max(velocity - kGravity * dt, -kTerminalVelocity);
}
// Liquid may carry a descent only if deep water is actually reached this
// frame and no floor crossing comes first: a floor above the deep-water
// threshold is landed on, never plunged through.
inline bool liquidReachableBeforeFloor(float fromZ, float nextZ, float level, float swimDepth,
                                       bool supportFound, float supportZ) {
    if (!std::isfinite(fromZ) || !std::isfinite(nextZ) || !std::isfinite(level) ||
        !std::isfinite(swimDepth) || swimDepth < 0) return false;
    const float deep = level - swimDepth;
    if (nextZ >= deep) return false;              // not deep enough this frame
    if (supportFound && std::isfinite(supportZ) && supportZ > deep &&
        supportZ <= fromZ + landingTolerance) return false;   // floor first
    return true;
}
// Teleport/spline arrival: release on proof (support anywhere below, deep
// liquid, or deck), hold briefly while data settles, then release anyway
// so a permanently missing floor cannot soft-lock the player.
enum class ArrivalDecision { Hold, ReleaseProof, ReleaseTimeout };
inline ArrivalDecision arrivalDecision(bool proof, float heldSeconds, float timeoutSeconds) {
    if (proof) return ArrivalDecision::ReleaseProof;
    if (std::isfinite(heldSeconds) && std::isfinite(timeoutSeconds) &&
        timeoutSeconds > 0 && heldSeconds >= timeoutSeconds) return ArrivalDecision::ReleaseTimeout;
    return ArrivalDecision::Hold;
}

struct Descent { float z, velocity; bool landed, held; };
inline Descent resolveDescent(float z, float oldVelocity, float nextVelocity, float dt,
                              float support, bool supported, bool liquid) {
    const bool realSupport = supported && std::isfinite(support) && std::isfinite(z) &&
                             support <= z + landingTolerance;
    const float next = z + nextVelocity * dt;
    if ((!realSupport && !liquid) || !std::isfinite(z) || !std::isfinite(next) ||
        !std::isfinite(nextVelocity) || nextVelocity >= 0 || !std::isfinite(dt) || dt <= 0)
        return {z, oldVelocity, false, true};
    const bool landed = crossedSupport(z,next,support,realSupport);
    return {landed ? support : next, nextVelocity, landed, false};
}

// A quantisation-sized crack at a tile seam may be spanned only if both
// sides supply the same kind of real support at almost the same height.
// Never extrapolate from one side of a cliff or across different floor layers.
inline bool seamSupport(float a, float b, bool haveA, bool haveB, bool sameKind, float& out) {
    if (!haveA || !haveB || !sameKind || !std::isfinite(a) || !std::isfinite(b) ||
        std::fabs(a-b) > 0.15f) return false;
    out = std::min(a,b);
    return true;
}

// A real floor below the arrival is also valid for an airborne arrival: do
// not teleport the player down to it. A provisional height, a dungeon's
// dummy terrain or an overhead surface is not proof of a safe destination.
inline bool arrivalFloor(float feet, float floor, bool found, bool held, bool standIn, bool building, float step) {
    return found && !held && (!standIn || building) && std::isfinite(feet) &&
           std::isfinite(floor) && std::isfinite(step) && step >= 0 && floor - feet <= step;
}
inline bool arrivalLiquid(float feet, float surface, bool found, float swimDepth) {
    return found && std::isfinite(feet) && std::isfinite(surface) &&
           std::isfinite(swimDepth) && swimDepth >= 0 && surface - feet > swimDepth;
}
inline bool arrivalReady(bool mapMatches, bool footprintReady, bool floor, bool liquid) {
    return mapMatches && footprintReady && (floor || liquid);
}
// The footprint is physical support, not a retention halo. Arrival,
// walking and ownership must agree at the actual edge of a rectangle.
inline bool deckFootprint(float x,float y,float x0,float x1,float y0,float y1) {
    return std::isfinite(x) && std::isfinite(y) && std::isfinite(x0) &&
           std::isfinite(x1) && std::isfinite(y0) && std::isfinite(y1) &&
           x0 <= x1 && y0 <= y1 && x >= x0 && x <= x1 && y >= y0 && y <= y1;
}
inline bool arrivalDeck(float x, float y, float z, float x0, float x1, float y0, float y1, float deckZ) {
    return deckFootprint(x,y,x0,x1,y0,y1) && std::isfinite(z) && std::isfinite(deckZ) &&
           z-deckZ >= -2.0f && z-deckZ <= 3.0f;
}
inline bool retainDeck(float x,float y,float z,float x0,float x1,float y0,float y1,float deckZ,bool airborne) {
    if (!airborne) return arrivalDeck(x,y,z,x0,x1,y0,y1,deckZ);
    return std::isfinite(z) && std::isfinite(deckZ) && z-deckZ >= -2.0f &&
           z-deckZ < 12.0f && deckFootprint(x,y,x0,x1,y0,y1);
}
// Never interpret loss of collision as a disembarkation. A previously
// verified passenger may leave only with independent stationary support;
// a server arrival still requires its own deck, even at a station.
enum class RideSupport { Hold, Carriage, Station };
inline RideSupport selectRideSupport(bool authoritative,bool transfer,bool established,bool deck,
                                     bool station,bool airborne) {
    if (!authoritative || transfer) return RideSupport::Hold;
    if (deck) return RideSupport::Carriage;
    if (established && station && !airborne) return RideSupport::Station;
    return RideSupport::Hold;
}
inline bool snapArrival(float feet, float floor, bool validFloor, float step) {
    return validFloor && std::isfinite(feet) && std::isfinite(floor) &&
           std::isfinite(step) && step >= 0 && std::fabs(floor - feet) <= step;
}

} // namespace terrain_guard
