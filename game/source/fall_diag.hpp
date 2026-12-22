#pragma once
// Stage 0 (#170): per-airborne-frame trajectory ring so one fell-through
// repro distinguishes drift-under-a-floor from sweep rejection from a
// bypass state (ride/liquid/teleport). Diagnostics only: nothing here
// feeds back into movement.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace fall_diag {

// Sweep candidate outcomes, aggregated over centre + footprint offsets.
enum Reject : uint32_t {
    kNone = 0,
    kNeverConsidered = 1u << 0,  // no floor triangle was visited at all
    kFiltered = 1u << 1,         // visited only as wall/detail-flagged
    kNoSpan = 1u << 2,           // chord never entered the triangle footprint
    kUnderside = 1u << 3,        // entered footprint already below the plane
    kNoCrossing = 1u << 4,       // plane never crossed inside the footprint
    kLostArbitration = 1u << 5,  // crossed, but a nearer hit won
    kIncomplete = 1u << 6,       // sweep could not complete (work/readiness)
};

enum Bypass : uint32_t {
    kBypassNone = 0,
    kRide = 1u << 0,
    kLiquid = 1u << 1,
    kArrivalHold = 1u << 2,
    kServerMove = 1u << 3,
};

struct Frame {
    uint32_t ms = 0;
    float x = 0, y = 0, z = 0;      // feet at frame start
    float endZ = 0;                 // feet after vertical resolution
    uint32_t dir = 0;               // held movement flags
    float speed = 0;                // horizontal speed (mounted shows here)
    float vz = 0;
    bool supportFound = false;
    float supportZ = 0;
    bool supportBuilding = false;
    bool sweepFound = false;
    float sweepZ = 0;
    uint32_t considered = 0;
    uint32_t reject = kNone;
    uint32_t bypass = kBypassNone;
    bool held = false;
    bool landed = false;
};

class Ring {
public:
    static constexpr std::size_t kCapacity = 256;
    void clear() { head_ = 0; count_ = 0; }
    void push(const Frame& f) {
        frames_[head_] = f;
        head_ = (head_ + 1) % kCapacity;
        if (count_ < kCapacity) ++count_;
    }
    std::size_t size() const { return count_; }
    // Oldest first.
    const Frame& at(std::size_t i) const {
        return frames_[(head_ + kCapacity - count_ + i) % kCapacity];
    }
private:
    Frame frames_[kCapacity]{};
    std::size_t head_ = 0, count_ = 0;
};

inline const char* rejectName(uint32_t r) {
    switch (r) {
        case kNeverConsidered: return "never-considered";
        case kFiltered: return "filtered";
        case kNoSpan: return "no-span";
        case kUnderside: return "underside";
        case kNoCrossing: return "no-crossing";
        case kLostArbitration: return "lost-arbitration";
        case kIncomplete: return "incomplete";
        default: return "none";
    }
}

// One compact line per frame for perf_events.txt.
inline int formatFrame(const Frame& f, char* buf, std::size_t cap) {
    char rej[96] = "";
    std::size_t o = 0;
    for (uint32_t bit = 1; bit <= kIncomplete; bit <<= 1) {
        if (!(f.reject & bit)) continue;
        o += std::snprintf(rej + o, sizeof rej - o, "%s%s", o ? "+" : "", rejectName(bit));
        if (o >= sizeof rej) break;
    }
    return std::snprintf(buf, cap,
        "fallframe t=%u pos=%.2f %.2f %.2f endz=%.2f dir=%u speed=%.2f vz=%.2f "
        "support=%s%.2f%s sweep=%s%.2f considered=%u reject=%s bypass=%u held=%d landed=%d",
        (unsigned)f.ms, f.x, f.y, f.z, f.endZ, (unsigned)f.dir, f.speed, f.vz,
        f.supportFound ? "" : "none/", f.supportZ, f.supportBuilding ? "(building)" : "",
        f.sweepFound ? "" : "none/", f.sweepZ, (unsigned)f.considered,
        rej[0] ? rej : "none", (unsigned)f.bypass, (int)f.held, (int)f.landed);
}

enum class Verdict { Unknown, DriftUnderSuspect, SweepRejected, BypassState };

// floorAboveZ: a floor found over the landing point after the fall (the
// #170 log's "floors here: 28.3(building)"), or NaN if none.
inline Verdict classify(const Ring& ring, float landingZ, float floorAboveZ) {
    bool bypass = false, sawFloorAbove = false, rejectedWhileAbove = false;
    for (std::size_t i = 0; i < ring.size(); ++i) {
        const Frame& f = ring.at(i);
        if (f.bypass != kBypassNone) bypass = true;
        if (std::isfinite(floorAboveZ) && f.z > floorAboveZ) {
            if ((f.supportFound && std::fabs(f.supportZ - floorAboveZ) < 1.0f) ||
                (f.sweepFound && std::fabs(f.sweepZ - floorAboveZ) < 1.0f))
                sawFloorAbove = true;
            if (f.reject & (kUnderside | kNoCrossing | kIncomplete)) rejectedWhileAbove = true;
        }
    }
    if (bypass) return Verdict::BypassState;
    if (sawFloorAbove || rejectedWhileAbove) return Verdict::SweepRejected;
    if (std::isfinite(floorAboveZ) && floorAboveZ > landingZ + 1.0f)
        return Verdict::DriftUnderSuspect;
    return Verdict::Unknown;
}

inline const char* verdictName(Verdict v) {
    switch (v) {
        case Verdict::DriftUnderSuspect: return "drift-under-suspect";
        case Verdict::SweepRejected: return "sweep/support-rejected";
        case Verdict::BypassState: return "bypass-state";
        default: return "unknown";
    }
}

} // namespace fall_diag
