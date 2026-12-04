// offline_ek_dungeons2.cpp - the Eastern Kingdoms dungeons' events, part 2 (see offline_ek_dungeons.cpp)
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

bool World::ekMap2(uint32_t map) { (void)map; return false; }
void World::ekInstanceData2(uint32_t type, uint32_t value, uint32_t nowMs) { (void)type; (void)value; (void)nowMs; }
void World::ekObjectUse2(Entity& go, uint32_t nowMs) { (void)go; (void)nowMs; }
void World::ekDied2(Entity& e, uint32_t nowMs) { (void)e; (void)nowMs; }
void World::ekTick2(uint32_t nowMs) { (void)nowMs; }
const char* World::ekGossipText2(const Entity& e) const { (void)e; return nullptr; }
bool World::ekGossipSelect2(Entity& e, uint32_t nowMs) { (void)e; (void)nowMs; return false; }
void World::ekAreaTrigger2(uint32_t id, uint32_t nowMs) { (void)id; (void)nowMs; }

}  // namespace offline
}  // namespace w3n
