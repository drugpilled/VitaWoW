// minimap_zoom.hpp — WoWVita: hold the minimap for a second to get a zoom slider in the middle of the
// screen; hold it for a second again to put the slider away. A short tap keeps its old meaning (the Map
// tab, main.cpp). Pure logic: main.cpp feeds it the scene finger each frame and suppresses the world tap
// when this says the press was ours, so a long press never also opens the map on release and slider
// touches never reach the world.
#pragma once
#include <cmath>
#include <cstdint>

namespace minimapzoom {

constexpr float kZoomMin = 0.5f, kZoomMax = 3.0f, kZoomDefault = 1.0f;   // 1 = the old fixed view
constexpr float kBaseYards = 110.0f;                                     // yards centre -> edge at zoom 1
constexpr uint32_t kHoldMs = 1000;

inline float clampZoom(float z) { return z < kZoomMin ? kZoomMin : z > kZoomMax ? kZoomMax : z; }
inline float yards(float zoom) { return kBaseYards / clampZoom(zoom); }

// The slider panel, centred on the HUD canvas (hudW x hudH units, hud.hpp). The track is inset for the
// - / + labels; the whole panel is the drag area, so a finger need not land on the thin track.
struct Geo { int x, y, w, h, trackX, trackW, trackY; };
inline Geo geo(int hudW, int hudH) {
    const int w = hudW * 3 / 5 < 170 ? 170 : hudW * 3 / 5, h = 52;
    Geo g{(hudW - w) / 2, (hudH - h) / 2, w, h, 0, 0, 0};
    g.trackX = g.x + 22;
    g.trackW = w - 44;
    g.trackY = g.y + 26;
    return g;
}
inline bool hit(const Geo& g, int x, int y) { return x >= g.x && y >= g.y && x < g.x + g.w && y < g.y + g.h; }
// Log scale: equal finger travel, equal zoom ratio. x outside the track clamps to the ends.
inline float zoomAtX(const Geo& g, int x) {
    float t = g.trackW > 0 ? (float)(x - g.trackX) / (float)g.trackW : 0.5f;
    t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
    return clampZoom(kZoomMin * std::pow(kZoomMax / kZoomMin, t));
}
inline int xForZoom(const Geo& g, float zoom) {
    const float t = std::log(clampZoom(zoom) / kZoomMin) / std::log(kZoomMax / kZoomMin);
    return g.trackX + (int)std::lround(t * (float)g.trackW);
}

struct Out {
    bool suppressTap = false;   // this release's world tap was ours (long press, slider drag, tap while open)
    bool toggled = false;       // the slider opened or closed this frame
    bool zoomChanged = false;   // zoom moved (live, while dragging)
    bool released = false;      // a press that changed the zoom ended (persist now, not every frame)
};

class Slider {
public:
    bool open() const { return open_; }
    void close() { open_ = false; dragging_ = false; }

    // One frame of the scene finger. (x, y) in HUD units; onMinimap: the finger is on the minimap now.
    // Call every frame while in the world, finger up included (down=false), so releases are seen.
    Out update(uint32_t nowMs, bool down, int x, int y, bool onMinimap, int hudW, int hudH, float& zoom) {
        Out out;
        if (down && !wasDown_) {   // press starts
            pressStart_ = nowMs;
            pressOnMini_ = onMinimap;
            fired_ = false;
            dragging_ = open_ && hit(geo(hudW, hudH), x, y);
            changed_ = false;
            if (dragging_) apply(x, hudW, hudH, zoom, out);
        } else if (down) {
            if (dragging_) apply(x, hudW, hudH, zoom, out);
            else if (pressOnMini_ && !onMinimap) pressOnMini_ = false;   // slid off: no long press
            else if (pressOnMini_ && !fired_ && nowMs - pressStart_ >= kHoldMs) {
                open_ = !open_;
                fired_ = true;   // this press toggles once, however long it stays down
                out.toggled = true;
            }
        } else if (wasDown_) {   // release
            out.suppressTap = fired_ || dragging_ || open_;
            out.released = changed_;
            dragging_ = false;
            pressOnMini_ = false;
            fired_ = false;
            changed_ = false;
        }
        wasDown_ = down;
        return out;
    }

private:
    void apply(int x, int hudW, int hudH, float& zoom, Out& out) {
        const float z = zoomAtX(geo(hudW, hudH), x);
        if (z != zoom) { zoom = z; changed_ = true; out.zoomChanged = true; }
    }
    bool open_ = false, wasDown_ = false, pressOnMini_ = false, fired_ = false, dragging_ = false, changed_ = false;
    uint32_t pressStart_ = 0;
};

}  // namespace minimapzoom
