// panel_chrome.hpp — colours of the frame the platform draws around the menu window (c3d_gl.cpp
// compose): the border, the drag bar above it, its grip lines and the fold square. This frame is
// NOT part of the game's UI drawing, so the game's dark theme cannot reach it by itself: the game
// tells the platform the theme (compatSetDarkMode) and compose picks the set here. Light is the
// original gold, unchanged; dark is the game's dark steel (ui_style.cpp kFrame/kBgLight/kGrey).
#pragma once

namespace compat {

struct PanelChrome {
    float frame[3];   // border around the window, and the bar's outer edge
    float bar[3];     // the drag bar's face
    float grip[3];    // the three grip lines on the bar
    float hide[3];    // the fold square on the bar
};

inline PanelChrome panelChrome(bool dark) {
    if (dark)
        return {{108 / 255.0f, 118 / 255.0f, 130 / 255.0f},   // steel frame
                {24 / 255.0f, 27 / 255.0f, 32 / 255.0f},      // bar face
                {156 / 255.0f, 163 / 255.0f, 171 / 255.0f},   // grip
                {54 / 255.0f, 62 / 255.0f, 72 / 255.0f}};     // fold square
    return {{0.55f, 0.42f, 0.16f}, {0.16f, 0.12f, 0.06f}, {0.75f, 0.6f, 0.3f}, {0.35f, 0.26f, 0.1f}};
}

}  // namespace compat
