#pragma once
#include <algorithm>
#include <cmath>

// A box-shaped collision proxy may place the deck below the rendered walking
// surface. Accept a visible correction only when it describes substantially
// the same floor, not a separate roof, side ledge or undercarriage.
template<class Deck>
inline bool w3d_visible_deck_correction(const Deck& collision,const Deck& visible,Deck& result) {
    const float area=(collision.x1-collision.x0)*(collision.y1-collision.y0);
    const float x0=std::max(collision.x0,visible.x0), x1=std::min(collision.x1,visible.x1);
    const float y0=std::max(collision.y0,visible.y0), y1=std::min(collision.y1,visible.y1);
    if (!std::isfinite(area)||!std::isfinite(visible.z)||!std::isfinite(collision.z)||
        area<=0||x1<=x0||y1<=y0||(x1-x0)*(y1-y0)<0.7f*area||
        visible.fill<0.65f||visible.z<=collision.z+0.03f||visible.z>collision.z+1.5f) return false;
    result=visible;
    // Never enlarge the already exported collision-supported footprint.
    result.x0=x0; result.x1=x1; result.y0=y0; result.y1=y1;
    return true;
}
