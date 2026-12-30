#pragma once
// Distance fades that cannot flicker (docs/audit/lod-fade.md). The old dissolve recomputed
// opacity from the raw camera distance every frame, so a camera hovering on the boundary
// made objects blink; it was removed in 942cc18a and everything hard-popped instead.
// Here the target opacity is a smoothstep over a wide band (a yard of camera jitter moves
// it by almost nothing) AND the shown opacity is state that eases toward the target at a
// bounded rate, so it is continuous however the camera or the auto-detail range moves.
// The same state idea drives the LOD cross-fade: a continuous level position easing toward
// the wanted level (chosen with hysteresis), never restarted by re-crossing a threshold.
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace lodfade {

inline float clamp01(float x) { return std::min(1.0f, std::max(0.0f, x)); }
inline float smooth(float x) { x = clamp01(x); return x * x * (3.0f - 2.0f * x); }

// Opacity of a doodad at distance d whose range line is `range`: solid to 75% of the
// range (where the merged static batches hand over to single instances), gone at the line.
inline float dissolveTarget(float d, float range) {
    if (range <= 0.0f) return 0.0f;
    return 1.0f - smooth((d - 0.75f * range) / (0.25f * range));
}

// Opacity of the horizon stand-in for a block at distance d, switch line `sw`, band
// `band` wide centred on the line; the real building takes 1 - this.
inline float horizonTarget(float d, float sw, float band) {
    if (sw <= 0.0f || band <= 0.0f) return 0.0f;
    return smooth((d - (sw - 0.5f * band)) / band);
}

// A change from one thing to another (x 0..1) without a moment where the sky shows through both: the new one comes in over the
// solid old one, then the old one goes from under the solid new one. Whichever is solid is drawn first (it writes the depth).
inline float comingIn(float x) { return clamp01(2.0f * x); }
inline float goingOut(float x) { return clamp01(2.0f - 2.0f * x); }

// Opacity of a block's stand-in for buildings one of which reaches out of the block to 'nearest' yards: none within the line's
// near edge, all of it 16 yards on (so a member coming near takes the stand-in away gradually).
inline float memberTarget(float nearest, float sw, float band) { return smooth((nearest - (sw - 0.5f * band)) / 16.0f); }

// The horizon's switch line: the chosen one, but inside the draw distance, or a shortened view (auto-detail, a short setting)
// leaves a ring with neither the real thing nor its stand-in. In steps, so an easing draw distance does not move it every frame.
inline float horizonSwitch(float chosen, float drawDist) {
    if (chosen <= 0.0f) return 0.0f;
    return std::min(chosen, std::max(80.0f, 4.0f * std::floor((drawDist - 14.0f) / 4.0f)));
}

// A yes / no that only changes once the other answer has held for holdMs (a doorway, a camera under an arch).
struct Steady {
    bool state = false, started = false;
    uint32_t since = 0;
    bool step(bool want, uint32_t nowMs, uint32_t holdMs) {
        if (!started) { started = true; state = want; since = nowMs; }
        if (want == state) since = nowMs;
        else if (nowMs - since >= holdMs) { state = want; since = nowMs; }
        return state;
    }
};

// Eased opacity state. step() low-passes `alpha` toward the target (time constant
// kEaseMs), so frame-to-frame target jitter is averaged away; a long gap since the last step (off screen, merged, teleported) snaps to
// the target instead of fading in view of nobody / from a stale value.
struct Ease {
    float alpha = 1.0f;
    uint32_t ms = 0;   // last step, streamerNowMs clock (0 = never)
    static constexpr uint32_t kEaseMs = 90;     // low-pass time constant: jitter is averaged away
    static constexpr uint32_t kSnapMs = 600;    // unseen this long: take the target as-is
    float step(float target, uint32_t nowMs) {
        target = clamp01(target);
        const uint32_t dt = ms ? nowMs - ms : kSnapMs + 1;
        ms = nowMs ? nowMs : 1;
        if (dt > kSnapMs) { alpha = target; return alpha; }
        alpha += (target - alpha) * std::min(1.0f, (float)dt * (1.0f / (float)kEaseMs));
        if (alpha > 0.97f && target >= 1.0f) alpha = 1.0f;   // solid means the opaque pass
        return alpha;
    }
};

// The level wanted at distance d for thresholds t1 < t2, with hysteresis around the
// level already shown (`prev`): going farther switches 6% past a threshold, coming
// nearer switches 6% before it, so hovering on a threshold changes nothing.
inline uint8_t lodWant(float d, float t1, float t2, uint8_t prev) {
    const float up1 = t1 * 1.06f, up2 = t2 * 1.06f, dn1 = t1 * 0.94f, dn2 = t2 * 0.94f;
    if (prev == 0) return d > up2 ? 2 : d > up1 ? 1 : 0;
    if (prev == 1) return d > up2 ? 2 : d < dn1 ? 0 : 1;
    return d < dn1 ? 0 : d < dn2 ? 1 : 2;
}

// Continuous level position (0..2) easing toward the wanted level over kLodFadeMs per
// level. Re-crossing a threshold only reverses the ease; it never restarts it.
struct LodPos {
    float pos = 0.0f;
    uint32_t ms = 0;
    static constexpr uint32_t kLodFadeMs = 300;
    static constexpr uint32_t kSnapMs = 600;
    // Returns {from, to, blend}: draw `from` at (1-blend), `to` at blend; from == to and
    // blend 1 when settled. A jump of more than one level settles at once (a teleport,
    // not a fade worth two meshes for half a second).
    struct Out { uint8_t from, to; float blend; };
    Out step(uint8_t want, uint32_t nowMs) {
        const uint32_t dt = ms ? nowMs - ms : kSnapMs + 1;
        ms = nowMs ? nowMs : 1;
        if (dt > kSnapMs || std::fabs((float)want - pos) > 1.5f) pos = (float)want;
        else {
            const float most = (float)dt * (1.0f / (float)kLodFadeMs);
            pos += std::clamp((float)want - pos, -most, most);
        }
        const uint8_t lo = (uint8_t)std::min(2.0f, std::floor(pos));
        const float frac = pos - (float)lo;
        if (frac < 0.03f || lo >= 2) return {(uint8_t)std::min(2.0f, std::round(pos)), (uint8_t)std::min(2.0f, std::round(pos)), 1.0f};
        return {lo, (uint8_t)(lo + 1), frac};
    }
    uint8_t settled() const { return (uint8_t)std::min(2.0f, std::round(pos)); }
};

// Cap hysteresis for grass clumps / units: one drawn last frame competes as if this
// much nearer (squared-distance factor), so the cap boundary does not swap frame to
// frame. Units already rank this way (crowd::rankDistance, 0.75^2); grass uses the same.
inline float capRankD2(float d2, bool drawnLast) { return drawnLast ? d2 * 0.5625f : d2; }

}  // namespace lodfade
