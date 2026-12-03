// godrays.hpp — WoWVita: sun glare and god rays (crepuscular rays), after the 3D scene and before the HUD.
//
// The sky mask costs no extra drawing: while rendererSetSkyMask is on, the sky passes keep the cleared alpha (1) and every world pass
// writes alpha 0 (compatAlphaMode), so the top screen's alpha says where the sky shows through, leaves and gaps included. Then, in
// small textures (256x128): the mask times a soft disc around the sun (pass 1), a zoom blur about the sun as six stacked, slightly
// larger copies (pass 2), the same with bigger steps (pass 3: the effect of 36 samples), added over the screen. The glare is one
// disc on the screen at the sun, as bright as the mask is at the sun (so trees and walls in front of it hide it, on the GPU).
#pragma once

#include <citro3d.h>

namespace godrays {

struct Params {
    bool glare = true, rays = true;
    float sunDir[3] = {0, 0, 1};   // world, towards the sun (sky::sun)
    float strength = 0;            // 0..1: the sun's height, the hour's light, the weather (0: nothing at all)
    float color[3] = {1, 0.92f, 0.75f};   // 0..1
    float camPos[3] = {0, 0, 0};
    float yaw = 0, pitch = 0;      // the camera's (Camera::forward)
};

bool init();
void shutdown();
// Whether the next frame needs the sky mask (the sun on or near the screen, a switch on): rendererSetSkyMask with it.
bool wanted(const Params& p);
// After rendererDraw into 'screen', before the HUD. Draws nothing when wanted() was false.
void draw(C3D_RenderTarget* screen, const Params& p);

}  // namespace godrays
