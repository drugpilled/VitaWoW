#pragma once
// Models the buildings place only to be walked on. AuctioneerCollision is three plain quads with a developer's placeholder
// texture, laid exactly on the floor of the platforms Ironforge's auctioneers stand on (and by the ones in Gadgetzan): drawn,
// the two surfaces flicker through each other. Its collision is in the map's COLL entries and does not depend on the drawing.
#include <stdint.h>

#include "w3d_format.h"

inline bool helperModel(uint32_t modelId) {   // model ids are the hashes of the model paths
    static const uint32_t kAuctioneer = w3d_fnv1a("world/khazmodan/ironforge/passivedoodads/auctionhouse/auctioneercollision.m2");
    return modelId == kAuctioneer;
}
