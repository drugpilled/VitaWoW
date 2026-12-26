// box_cull.hpp - a placed model's box against the view (no 3DS code: box_cull_test checks it against the corners).
//
// A model's sphere is centred on its origin. A lantern on a long chain (Undercity: 3 yd wide, 84 yd tall, its origin at one end) had
// a sphere of 84-105 yd: in view from nearly everywhere, 117 of them drawn in 460 calls a frame, most behind the camera. The sphere
// stays the first, cheap test; what it lets through at the edge of the view is tested with the box the model really fills.
#pragma once
#include <math.h>

namespace boxcull {

// 1 when any point of the box may be on the inner side of every plane (n . (p - eye) + d >= 0), else 0. The box is bmin..bmax in the
// model's space, scaled, turned Rz * Ry * Rx and put at pos. margin: yards added all around.
inline bool inPlanes(const float eye[3], const float (*n)[3], const float* d, int planes, const float pos[3], const float rot[3], float scale,
                     const float bmin[3], const float bmax[3], float margin) {
    float cx = 1, sx = 0, cy = 1, sy = 0, cz = 1, sz = 0;
    if (rot[0] != 0) { cx = cosf(rot[0]); sx = sinf(rot[0]); }
    if (rot[1] != 0) { cy = cosf(rot[1]); sy = sinf(rot[1]); }
    if (rot[2] != 0) { cz = cosf(rot[2]); sz = sinf(rot[2]); }
    // the columns of Rz * Ry * Rx: the model's axes in the world
    const float ax[3][3] = {{cz * cy, sz * cy, -sy},
                            {cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx},
                            {cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx}};
    float c[3] = {pos[0] - eye[0], pos[1] - eye[1], pos[2] - eye[2]}, half[3];
    for (int k = 0; k < 3; ++k) {
        const float mid = 0.5f * (bmin[k] + bmax[k]) * scale;
        half[k] = 0.5f * (bmax[k] - bmin[k]) * scale;
        for (int i = 0; i < 3; ++i) c[i] += ax[k][i] * mid;
    }
    for (int p = 0; p < planes; ++p) {
        const float* q = n[p];
        float reach = margin;
        for (int k = 0; k < 3; ++k) reach += half[k] * fabsf(q[0] * ax[k][0] + q[1] * ax[k][1] + q[2] * ax[k][2]);
        if (q[0] * c[0] + q[1] * c[1] + q[2] * c[2] + d[p] < -reach) return false;
    }
    return true;
}

}  // namespace boxcull
