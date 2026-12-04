// shadows.hpp — WoWVita: ground shadows (docs: the "WoWVita far tree shadows: design" doc, near mask).
//
// A top-down mask around the camera (white = lit) is stamped each frame before the scene: a round dark disc straight under every
// unit's feet, day and night (Low and up), and each tree's canopy (a leafy blot) and trunk, moved and stretched along the sun (Medium: 256 texels
// over 160 yd; High: 512 over 220 yd). One draw for all of them, MIN-blended so overlaps stay one shadow deep, the casters fading
// out towards the mask's edge. After the terrain is drawn, the ground batches inside the mask are drawn once more with shadow.v.pica,
// multiplying the ground by 1 - k * darkness (k: the sun's height, the hour's direct light, the weather).
#pragma once

#include <citro3d.h>
#include <vector>

struct Camera;
struct CreatureInstance;

namespace shadows {

struct Sun {
    float dir[3] = {0, 0, 1};   // towards the sun (world)
    float k = 0;                // 0..1 how dark a full shadow is (0: no shadows at all)
};

bool init();
void shutdown();
// Before the frame's top screen is cleared (the mask is its own render target). level 0..3 (pad.txt 'shadows').
void build(int level, const Camera& cam, const Sun& sun, const std::vector<CreatureInstance>& units);
// This frame's mask: false when there is none (level 0, no sun, not built).
bool active();
C3D_Tex* texture();
void square(float origin[2], float* size);   // world x, y of the mask's corner, its side (yd)
float strength();
struct Stats { int units = 0, trees = 0, quads = 0, batches = 0; float size = 0; };
Stats& stats();

}  // namespace shadows
