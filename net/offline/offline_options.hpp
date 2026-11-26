// offline_options.hpp — WoWVita: single-player switches the game's menus can flip while playing.
#pragma once

namespace w3n {
namespace offline {

// Social aggro (vMaNGOS CallAssistance / CallForHelp): a pulled creature's same-faction neighbours within 10 yd join
// 1.5 s later, and a creature dragged 10 yd from home calls for help. On by default (stock vMaNGOS); off: single pulls
// stay single (calls for help in a creature's own script still happen). The game keeps it in
// offline_social_aggro_off.txt (present = off); Companions page.
inline bool g_socialAggro = true;
constexpr const char* kSocialAggroOffPath = "sdmc:/3ds/w3dproto/offline_social_aggro_off.txt";

}  // namespace offline
}  // namespace w3n
