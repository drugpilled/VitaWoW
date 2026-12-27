// nameplates.hpp — WoWVita: toggleable NPC/mob names (Settings > Interface).
// Pure decision logic, host-tested in pad_test. Player names are never governed by this:
// the caller only asks for NPC/mob (ObjType::Unit) plates.
#pragma once

// Whether an NPC/mob name (and its subtitle) is drawn.
//   showNames   the Interface toggle; on = the old system, every name shown
//   revealed    this unit is the hard target, the C-Stick aim, or the soft interact target
inline bool npcNameVisible(bool showNames, bool revealed) {
    return showNames || revealed;
}
