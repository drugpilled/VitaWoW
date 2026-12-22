// nameplates.hpp — WoWVita: toggleable NPC/mob names (Settings > Interface).
// Pure decision logic, host-tested in pad_test. Player names are never governed by this:
// the caller only asks for NPC/mob (ObjType::Unit) plates.
#pragma once

// Whether an NPC/mob name (and its subtitle) is drawn.
//   showNames   the Interface toggle; on = the old system, every name shown
//   revealed    this unit is the hard target, the C-Stick aim, or the soft interact target
//   l2r2Show    the "L2/R2 show names" option
//   l2r2Held    a rear-touchpad half (L2 or R2) is held right now; purely additive — the
//               companion hotkey sets arm exactly as before, no input is consumed
inline bool npcNameVisible(bool showNames, bool revealed, bool l2r2Show, bool l2r2Held) {
    return showNames || revealed || (l2r2Show && l2r2Held);
}
