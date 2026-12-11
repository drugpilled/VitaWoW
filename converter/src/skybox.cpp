// skybox.cpp — 6.61: the sky models of LightSkybox.dbc (the original's clouds, stars and horizon of a zone: Light.dbc -> LightParams ->
// LightSkybox -> an M2 dome around the viewer) as MODL entries, found by SKYB entries (id = the LightSkybox id).
#include <algorithm>
#include <cstdio>

#include "conv.h"

namespace w3d {

size_t convertSkyboxes(const Options& o, const DataDir& data, PackWriter& pack, ConvStats& st) {
    DbcTable sb;
    if (!sb.load(data, "LightSkybox.dbc") || sb.fields < 2) return 0;
    // The sky is converted like a spell effect: its bones are baked (birds cross, a layer swings) and its textures scroll (clouds),
    // a few matrices a part at run time - not a skinned mesh.
    Options so = o;
    so.fxSpell = true;
    so.noFx = false;
    so.noFloors = true;         // (a dome has no floor to walk on)
    so.maxModelTris = 1500;
    so.itemModelTris = 1500;
    so.itemTex = std::max(o.itemTex, 256);     // a dome is a few hundred triangles
    so.modelTex = std::max(std::min(o.modelTex, 256), 128);
    size_t ok = 0, failed = 0;
    for (uint32_t r = 0; r < sb.records; ++r) {
        const uint32_t id = sb.u32(r, 0);
        const std::string name = sb.str(r, 1);
        if (!id || name.empty()) continue;
        uint32_t model = addModelFromGame(pack, data, name, so, st);
        if (!model) model = addItemModel(pack, data, name, "", so, st);   // (a model the animated path refuses: still, as before)
        if (!model) { ++failed; if (o.verbose) std::fprintf(stderr, "  sky model missing or empty: %s\n", name.c_str()); continue; }
        W3dSkybox e{};
        e.modelId = model;
        Blob b;
        b.put(e);
        if (pack.add(W3D_ENTRY_SKYBOX, id, std::move(b.data))) ++ok;
    }
    std::printf("  sky models: %zu written (%zu failed)\n", ok, failed);
    return ok;
}

}  // namespace w3d
