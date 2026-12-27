#pragma once
// A building's furniture that is listed by a room and by the outside at once is packed as furniture of the room, lit by its own
// colour (MODD) and the building's ambient (MOHD). A few such pieces stand outside and were never given a colour: black under a
// black ambient, so they drew as black shapes (issue #306: the sails over the way into Booty Bay). They take the daylight.
// The pack does not say which furniture is shared, and black furniture that belongs to rooms alone is meant to be dark, so the
// pieces are named here: every one the 1.12.1 buildings have, except two crypt props that really lie in the dark.
#include <stdint.h>

#include "w3d_format.h"

inline bool furnitureInDaylight(uint32_t modelId, const W3dPlacementLight& l) {
    if (l.rgba[0] | l.rgba[1] | l.rgba[2] | l.ambient[0] | l.ambient[1] | l.ambient[2]) return false;
    static const uint32_t kOutside[] = {   // model ids are the hashes of the model paths
        w3d_fnv1a("world/azeroth/bootybay/passivedoodad/bootyentrance/bootybayentrance_02.m2"),
        w3d_fnv1a("world/generic/passivedoodads/ships/shipanimation/transportship_sails.m2"),
        w3d_fnv1a("world/generic/human/passive doodads/oilrigstacks/oilrigstack01.m2"),
        w3d_fnv1a("world/azeroth/burningsteppes/passivedoodads/smoke/ashtreesmoke01.m2"),
    };
    for (uint32_t id : kOutside)
        if (id == modelId) return true;
    return false;
}
