// A character or creature whose model could not be loaded on arrival (a failed read, no memory) is loaded again while it
// stays in view: the real streamer and CreatureView over a small pack, with reads made to fail.
#include "creature_view.hpp"
#include "collision_fixtures.hpp"
#include "w3d_character.h"
#include <chrono>
#include <cstdio>
#include <fstream>
#include <string>
#include <thread>

size_t stubLinearUsed();
size_t stubTexturesLive();
void pcTestIoDelay(int, uint32_t, uint32_t) {}
namespace perf { void event(const char*, ...) {} }

static int checks = 0, failures = 0;
static void check(const std::string& label, bool ok) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL %s\n", label.c_str()); }
}

static constexpr uint32_t kDisplay = 5, kModel = 7;

static void writePack(const std::string& path) {
    std::vector<uint8_t> b(sizeof(W3dPackHeader));
    std::vector<W3dEntry> index;
    auto add = [&](uint32_t type, uint32_t id, const void* data, size_t size) {
        while (b.size() % 16) b.push_back(0);
        index.push_back({type, id, uint32_t(b.size()), uint32_t(size)});
        b.insert(b.end(), (const uint8_t*)data, (const uint8_t*)data + size);
    };
    const auto terrain = terrainFixture();
    add(W3D_ENTRY_TERRAIN, w3d_tile_id(31, 31), terrain.data(), terrain.size());
    W3dCreatureHeader model{};   // no geometry, one still bone: enough to become ready
    model.transScale = 1;
    model.boneCount = 1;
    model.seatBone = -1;
    model.offTex = model.offSubmeshes = model.offVertices = model.offIndices = model.offPalettes = sizeof model;
    model.offBones = model.offSeqs = model.offKeys = sizeof model;
    std::vector<uint8_t> blob(sizeof model + sizeof(W3dBone));
    memcpy(blob.data(), &model, sizeof model);
    ((W3dBone*)(blob.data() + sizeof model))->parent = -1;
    add(W3D_ENTRY_CREATURE, kModel, blob.data(), blob.size());
    W3dDisplay display{};
    display.modelId = kModel;
    display.scale = 1;
    add(W3D_ENTRY_DISPLAY, kDisplay, &display, sizeof display);
    W3dCharHeader chr{};
    chr.modelId = kModel;
    chr.scale = 1;
    chr.offSections = chr.offStyles = sizeof chr;
    add(W3D_ENTRY_CHARACTER, w3d_char_id(1, 0), &chr, sizeof chr);
    std::sort(index.begin(), index.end(), [](const W3dEntry& x, const W3dEntry& y) { return x.type != y.type ? x.type < y.type : x.id < y.id; });
    const W3dPackHeader head{W3DP_MAGIC, W3DP_VERSION, uint32_t(index.size()), uint32_t(b.size())};
    b.insert(b.end(), (const uint8_t*)index.data(), (const uint8_t*)(index.data() + index.size()));
    memcpy(b.data(), &head, sizeof head);
    std::ofstream(path, std::ios::binary).write((const char*)b.data(), (std::streamsize)b.size());
}

// Every frame lists the same units, as the game lists our own character. Returns the game time all were drawn at (0: never).
static uint32_t drawnAfter(const std::string& path, uint32_t failType, unsigned fails, bool player, size_t units) {
    PackIndex index;
    char err[256]{};
    if (!index.open(path.c_str(), err, sizeof err) || !streamerInit(&index, err, sizeof err)) { std::printf("init: %s\n", err); return 0; }
    streamerSetWorldWanted(false);
    streamerTestCollisionFaults(failType, fails, 0, 0);
    std::vector<CreatureSeen> seen(units);
    for (size_t i = 0; i < units; ++i) {
        seen[i].guid = i + 1;
        seen[i].displayId = kDisplay;
        if (!player) continue;
        seen[i].lookParts = W3dLook{};
        seen[i].lookParts.race = 1;
        seen[i].look = w3d_look_key(&seen[i].lookParts);
    }
    uint32_t at = 0;
    {
        CreatureView view;
        std::vector<CreatureInstance> out;
        const float cam[3] = {100, 100, 10};
        for (uint32_t now = 1000; now < 21000 && !at; now += 50) {
            streamerUpdate(cam, 300);
            view.update(seen, now, out);
            streamerEndFrame();
            std::this_thread::sleep_for(std::chrono::microseconds(500));
            if (out.size() == units) at = now;
        }
        view.clear();
    }
    streamerTestCollisionFaults(0, 0, 0, 0);
    streamerShutdown();
    check("all linear buffers freed", stubLinearUsed() == 0);
    check("all textures freed", stubTexturesLive() == 0);
    return at;
}

int main(int argc, char** argv) {
    const std::string path = std::string(argc > 1 ? argv[1] : "/tmp") + "/display-retry.w3dp";
    writePack(path);
    for (bool player : {true, false}) {
        const std::string who = player ? "player" : "creature";
        const uint32_t normal = drawnAfter(path, 0, 0, player, 1);
        check(who + " drawn at once when nothing fails", normal && normal < 2000);
        for (uint32_t type : {(uint32_t)W3D_ENTRY_CREATURE, (uint32_t)(player ? W3D_ENTRY_CHARACTER : W3D_ENTRY_DISPLAY)}) {
            const uint32_t once = drawnAfter(path, type, 1, player, 1);
            check(who + " drawn after one failed read", once >= 2000 && once < 4000);
            check(who + " drawn after three failed reads", drawnAfter(path, type, 3, player, 1) != 0);
            check(who + " drawn when several share the failed model", drawnAfter(path, type, 1, player, 3) != 0);
        }
    }
    std::remove(path.c_str());
    std::printf("Display retry: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
