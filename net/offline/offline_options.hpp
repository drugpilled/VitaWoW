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

// Durability (vMaNGOS Player::DurabilityLoss*): gear loses 10 % on death, 25 % more at a spirit healer, a point now and
// then in combat; at 0 it is broken (no stats) until repaired at an anvil vendor. On by default (as the server); off:
// gear never wears and shows full. offline_durability_off.txt (present = off); Companions page.
inline bool g_durability = true;
constexpr const char* kDurabilityOffPath = "sdmc:/3ds/w3dproto/offline_durability_off.txt";

}  // namespace offline
}  // namespace w3n
