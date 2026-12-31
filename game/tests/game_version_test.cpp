// Game-version detection: the tag in each pack (PINF reserved[1]; untagged legacy = classic)
// decides which game the data belongs to. Synthetic packs through real PackIndex::open, plus the
// pure startup choice (common/game_version.h). Mixed sets must fail with a plain message, never
// open and render the other version's assets.
#include "../source/world.h"
#include "../../common/game_version.h"
#include "../../common/w3d_pack_reader.hpp"
#include "../../common/save_paths.h"
#include "../../net/protocol_systems.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <cstdlib>

void pcTestIoDelay(int, uint32_t, uint32_t) {}
// streamer.cpp: the running version PackIndex::open must match (main.cpp sets it at startup).
void packIndexSetExpectedGameVersion(uint32_t version);

static int checks = 0, failures = 0;
static void check(const char* label, bool ok) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL %s\n", label); }
}

struct Blob { uint32_t type, id; std::string bytes; };
static void writePack(const std::string& path, const W3dPackInfo& info, const std::vector<Blob>& blobs) {
    FILE* f = std::fopen(path.c_str(), "wb");
    W3dPackHeader h{};
    std::fwrite(&h, sizeof h, 1, f);
    std::vector<W3dEntry> index;
    auto put = [&](uint32_t type, uint32_t id, const void* data, size_t n) {
        long at = std::ftell(f);
        while (at % 4) { std::fputc(0, f); ++at; }
        index.push_back(W3dEntry{type, id, (uint32_t)at, (uint32_t)n});
        std::fwrite(data, 1, n, f);
    };
    put(W3D_ENTRY_PACKINFO, 0, &info, sizeof info);
    for (const Blob& b : blobs) put(b.type, b.id, b.bytes.data(), b.bytes.size());
    long at = std::ftell(f);
    while (at % 4) { std::fputc(0, f); ++at; }
    std::fwrite(index.data(), sizeof(W3dEntry), index.size(), f);
    h.magic = W3DP_MAGIC; h.version = W3DP_VERSION;
    h.entryCount = (uint32_t)index.size(); h.indexOffset = (uint32_t)at;
    std::fseek(f, 0, SEEK_SET);
    std::fwrite(&h, sizeof h, 1, f);
    std::fclose(f);
}

static W3dPackInfo info(uint16_t kind, uint32_t revision, uint32_t gameVersion, uint32_t fromRevision = 0) {
    W3dPackInfo i{};
    i.buildId = 7;
    i.kind = kind;
    i.partCount = kind == W3D_PACK_POOL ? 1 : 0;
    i.dataRevision = revision;
    i.reserved[0] = fromRevision;
    i.reserved[1] = gameVersion;
    return i;
}

// One conversion in dir: map0 + common at the given tags/revision, creature 42 = "old".
static void writeSet(const std::string& dir, uint32_t mapTag, uint32_t poolTag, uint32_t revision) {
    writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, revision, mapTag),
              {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
    writePack(dir + "/common.w3dp", info(W3D_PACK_POOL, revision, poolTag),
              {{W3D_ENTRY_CREATURE, 42, "old"}});
    std::remove((dir + "/commonu.w3dp").c_str());
    std::remove((dir + "/commonx.w3dp").c_str());
    std::remove((dir + "/map0x.w3dp").c_str());
    std::remove((dir + "/map0u.w3dp").c_str());
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    char err[256];

    // Tag reading: legacy untagged is classic; known tags pass through; unknown stays raw.
    {
        W3dPackInfo i = info(W3D_PACK_MAP, 24, W3D_GAME_LEGACY);
        check("legacy reads classic", w3d_pack_game_version(&i) == W3D_GAME_CLASSIC);
        i = info(W3D_PACK_MAP, 1, W3D_GAME_WRATH);
        check("wrath reads wrath", w3d_pack_game_version(&i) == W3D_GAME_WRATH);
        i = info(W3D_PACK_MAP, 1, 99);
        check("unknown stays raw", w3d_pack_game_version(&i) == 99 && !w3d_game_version_known(99));
    }
    // Profiles: per-version revision numbering, offline classic-only, wrath recognised not run.
    check("classic profile", gamever::profile(W3D_GAME_CLASSIC)->clientBuild == 5875 &&
          gamever::profile(W3D_GAME_CLASSIC)->offlineSupported &&
          gamever::profile(W3D_GAME_CLASSIC)->supportedInBuild &&
          gamever::profile(W3D_GAME_CLASSIC)->dataRevision == W3D_CLASSIC_DATA_REVISION &&
          gamever::profile(W3D_GAME_CLASSIC)->minDataRevision == W3D_CLASSIC_MIN_DATA_REVISION);
    check("wrath profile", gamever::profile(W3D_GAME_WRATH)->clientBuild == 12340 &&
          !gamever::profile(W3D_GAME_WRATH)->offlineSupported &&
          !gamever::profile(W3D_GAME_WRATH)->supportedInBuild &&
          gamever::profile(W3D_GAME_WRATH)->dataRevision == W3D_WRATH_DATA_REVISION &&
          gamever::profile(W3D_GAME_WRATH)->minDataRevision == W3D_WRATH_MIN_DATA_REVISION);
    // Per-version revision constants: each version's minimum rises with its current
    // revision (release rules), the numberings are separate (classic ahead of wrath),
    // and the converter stamps by version. Derived, not pinned, so a revision bump
    // does not leave this asserting last revision's numbers.
    check("revision constants", W3D_CLASSIC_MIN_DATA_REVISION == W3D_CLASSIC_DATA_REVISION &&
          W3D_WRATH_MIN_DATA_REVISION == W3D_WRATH_DATA_REVISION &&
          W3D_CLASSIC_DATA_REVISION > W3D_WRATH_DATA_REVISION);
    check("stamp by version", w3d_data_revision_for(W3D_GAME_CLASSIC) == W3D_CLASSIC_DATA_REVISION &&
          w3d_data_revision_for(W3D_GAME_WRATH) == W3D_WRATH_DATA_REVISION &&
          w3d_min_data_revision_for(W3D_GAME_CLASSIC) == W3D_CLASSIC_MIN_DATA_REVISION &&
          w3d_min_data_revision_for(W3D_GAME_WRATH) == W3D_WRATH_MIN_DATA_REVISION);
    // Side-pack (ui.w3dp) tag matching: legacy/no PINF is classic only.
    check("ui tag legacy classic", w3d_tag_matches_version(W3D_GAME_LEGACY, W3D_GAME_CLASSIC) &&
          !w3d_tag_matches_version(W3D_GAME_LEGACY, W3D_GAME_WRATH));
    check("ui tag wrath", w3d_tag_matches_version(W3D_GAME_WRATH, W3D_GAME_WRATH) &&
          !w3d_tag_matches_version(W3D_GAME_WRATH, W3D_GAME_CLASSIC) &&
          !w3d_tag_matches_version(99, W3D_GAME_CLASSIC));
    check("unknown profile is null", gamever::profile(99) == nullptr);

    // Startup choice: preference wins when present, classic default, wrath alone runs wrath.
    {
        gamever::Found both; both.classic = both.wrath = true;
        check("both: classic by default", gamever::choose(both, nullptr) == W3D_GAME_CLASSIC);
        // Preference wrath, but this build cannot run Wrath yet and classic is present:
        // fall back to classic with the fallback reported, never trap on the error screen.
        check("both: preference wrath falls back while unsupported",
              gamever::choose(both, "wrath") == W3D_GAME_CLASSIC);
        const gamever::Choice fb = gamever::chooseWithFallback(both, "wrath");
        check("fallback reported", fb.preferenceFellBack && fb.preferred == W3D_GAME_WRATH &&
              fb.version == W3D_GAME_CLASSIC);
        check("both: preference classic", gamever::choose(both, "classic") == W3D_GAME_CLASSIC);
        check("preference parsing is exact", gamever::choose(both, "Wrath") == W3D_GAME_CLASSIC &&
              !gamever::chooseWithFallback(both, "Wrath").preferenceFellBack &&
              gamever::chooseWithFallback(both, "nonsense").preferred == 0);
        gamever::Found wrathOnly; wrathOnly.wrath = true;
        check("wrath only", gamever::choose(wrathOnly, nullptr) == W3D_GAME_WRATH);
        check("wrath only, stale classic preference", gamever::choose(wrathOnly, "classic") == W3D_GAME_WRATH);
        // Only one version's data present: it runs automatically, whatever a stale
        // preference says, and the fallback is reported for the notice.
        gamever::Found classicOnly; classicOnly.classic = true;
        const gamever::Choice stale = gamever::chooseWithFallback(classicOnly, "wrath");
        check("classic only, stale wrath preference auto-runs classic",
              stale.version == W3D_GAME_CLASSIC && stale.preferenceFellBack);
        gamever::Found none;
        check("nothing found", gamever::choose(none, nullptr) == 0);
    }

    // The login picker: selectable only with data present and supported in this build. Wrath
    // data alone does not make Wrath selectable until its code merges (supportedInBuild).
    {
        gamever::Found both; both.classic = both.wrath = true;
        check("picker: classic selectable with data", gamever::selectable(both, W3D_GAME_CLASSIC));
        check("picker: wrath not selectable until supported", !gamever::selectable(both, W3D_GAME_WRATH));
        gamever::Found wrathOnly; wrathOnly.wrath = true;
        check("picker: classic not selectable without data", !gamever::selectable(wrathOnly, W3D_GAME_CLASSIC));
        check("picker: unknown version not selectable", !gamever::selectable(both, 99));
        check("preference text classic", std::strcmp(gamever::preferenceText(W3D_GAME_CLASSIC), "classic") == 0);
        check("preference text wrath", std::strcmp(gamever::preferenceText(W3D_GAME_WRATH), "wrath") == 0);
        check("preference text unknown", gamever::preferenceText(99) == nullptr);
        // A pick round-trips: preferenceText written by the picker is what choose() reads back.
        check("picker pick round-trips", gamever::choose(both, gamever::preferenceText(W3D_GAME_CLASSIC)) == W3D_GAME_CLASSIC);
        // Undo: tapping the running version writes its preferenceText over a stale Wrath
        // choice, so the next start runs Classic directly with no fallback notice.
        check("picker undo clears fallback",
              !gamever::chooseWithFallback(both, gamever::preferenceText(W3D_GAME_CLASSIC)).preferenceFellBack);
    }

    // Canonical layout: classic/ and wrath/ side by side, both installed, picker chooses.
    // Legacy root classic keeps working and wins over a classic/ copy (existing installs
    // behave exactly as before); the tag, not the folder, is the authority.
    {
        using gamever::Slot;
        const gamever::Probe bothFoldered[] = {{Slot::ClassicFolder, W3D_GAME_CLASSIC},
                                               {Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::Found f = gamever::resolveProbes(bothFoldered, 2);
        check("both foldered: both found", f.classic && f.wrath);
        check("both foldered: slots", f.classicSlot == Slot::ClassicFolder && f.wrathSlot == Slot::WrathFolder);
        check("both foldered: classic selectable", gamever::selectable(f, W3D_GAME_CLASSIC));
        check("both foldered: wrath preference falls back until supported",
              gamever::choose(f, "wrath") == W3D_GAME_CLASSIC &&
              gamever::chooseWithFallback(f, "wrath").preferenceFellBack);
        check("both foldered: preference persists classic", gamever::choose(f, "classic") == W3D_GAME_CLASSIC);

        const gamever::Probe rootLegacy[] = {{Slot::Root, W3D_GAME_CLASSIC}};   // untagged legacy reads classic before probing
        const gamever::Found r = gamever::resolveProbes(rootLegacy, 1);
        check("root legacy: classic from root", r.classic && !r.wrath && r.classicSlot == Slot::Root);
        check("root legacy: runs classic", gamever::choose(r, nullptr) == W3D_GAME_CLASSIC);

        const gamever::Probe rootAndFolder[] = {{Slot::Root, W3D_GAME_CLASSIC},
                                                {Slot::ClassicFolder, W3D_GAME_CLASSIC},
                                                {Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::Found rf = gamever::resolveProbes(rootAndFolder, 3);
        check("root+classic/: root copy wins", rf.classicSlot == Slot::Root);
        check("root+classic/: wrath still found", rf.wrath && rf.wrathSlot == Slot::WrathFolder);

        const gamever::Probe wrathFolderOnly[] = {{Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::Found w = gamever::resolveProbes(wrathFolderOnly, 1);
        check("wrath folder only", w.wrath && !w.classic && w.wrathSlot == Slot::WrathFolder);
        check("wrath folder only: chosen", gamever::choose(w, nullptr) == W3D_GAME_WRATH);

        // No folders at all: the tag in root data decides, either version.
        const gamever::Probe rootWrath[] = {{Slot::Root, W3D_GAME_WRATH}};
        const gamever::Found rw = gamever::resolveProbes(rootWrath, 1);
        check("root wrath: detected as wrath", rw.wrath && !rw.classic && rw.wrathSlot == Slot::Root);
        check("root wrath: chosen as wrath", gamever::choose(rw, nullptr) == W3D_GAME_WRATH);
        check("root wrath: picker shows it, disabled until supported",
              !gamever::selectable(rw, W3D_GAME_WRATH) && !gamever::selectable(rw, W3D_GAME_CLASSIC));

        const gamever::Probe misplaced[] = {{Slot::WrathFolder, W3D_GAME_CLASSIC}};
        const gamever::Found m = gamever::resolveProbes(misplaced, 1);
        check("tag beats folder", m.classic && !m.wrath && m.classicSlot == Slot::WrathFolder);

        // Root classic shadows classic/: reported, root still wins.
        check("root shadows classic/ reported", rf.classicShadowed);
        check("no shadow without both", !f.classicShadowed && !r.classicShadowed);
        // Unknown tag beside classic: classic is found/chosen, unknown is recorded for a notice.
        const gamever::Probe unknownBeside[] = {{Slot::Root, W3D_GAME_CLASSIC}, {Slot::WrathFolder, 99}};
        const gamever::Found ub = gamever::resolveProbes(unknownBeside, 2);
        check("unknown beside classic recorded", ub.classic && ub.unknown && ub.unknownTag == 99 &&
              ub.unknownSlot == Slot::WrathFolder);
        check("unknown beside classic still runs classic", gamever::choose(ub, nullptr) == W3D_GAME_CLASSIC);
        // Present-but-unreadable is not absent: recorded for the notice/error, but usable
        // data elsewhere still runs — a corrupt root pack must not brick startup.
        const gamever::Probe corruptRoot[] = {{Slot::Root, 0, true, false}, {Slot::ClassicFolder, W3D_GAME_CLASSIC}};
        const gamever::Found cr = gamever::resolveProbes(corruptRoot, 2);
        check("corrupt root recorded", cr.rootUnreadable && cr.classic);
        check("corrupt root: root tag unknown", cr.rootPresent && cr.rootTag == 0);
        check("root tag recorded", rf.rootPresent && rf.rootTag == W3D_GAME_CLASSIC &&
              rw.rootTag == W3D_GAME_WRATH && !f.rootPresent);
        const gamever::Probe corruptFolder[] = {{Slot::ClassicFolder, 0, true, false}};
        const gamever::Found cf = gamever::resolveProbes(corruptFolder, 1);
        check("corrupt folder recorded, nothing chosen", cf.folderUnreadable &&
              cf.unreadableSlot == Slot::ClassicFolder && gamever::choose(cf, nullptr) == 0);
        const gamever::Probe absent[] = {{Slot::Root, 0, false, false}};
        check("absent is not unreadable", !gamever::resolveProbes(absent, 1).rootUnreadable);
    }

    // Candidate order for the startup auto-switch: broken chosen data falls through to the
    // next usable copy instead of bricking startup. The supported flags are passed in so
    // the both-supported future is covered before supportedInBuild flips.
    {
        using gamever::Slot;
        // Corrupt root map pack beside usable foldered data: the foldered copy is the
        // candidate, the broken root is reported from Found (notice), never tried.
        const gamever::Probe corruptRoot[] = {{Slot::Root, 0, true, false},
                                              {Slot::ClassicFolder, W3D_GAME_CLASSIC},
                                              {Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::CandidateOrder co = gamever::orderCandidates(corruptRoot, 3, nullptr);
        check("corrupt root: foldered classic is the candidate",
              co.count == 1 && co.candidates[0].version == W3D_GAME_CLASSIC &&
              co.candidates[0].slot == Slot::ClassicFolder);
        check("corrupt root: unsupported wrath is not a fallback", co.choice.version == W3D_GAME_CLASSIC);
        // Both supported (simulated): the chosen version's copies first in probe order —
        // a broken loose root classic falls back to classic/ before switching versions —
        // then the other version, for when the chosen set is refused at open.
        const gamever::Probe all[] = {{Slot::Root, W3D_GAME_CLASSIC},
                                      {Slot::ClassicFolder, W3D_GAME_CLASSIC},
                                      {Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::CandidateOrder both = gamever::orderCandidates(all, 3, "classic", true, true);
        check("both supported: chosen copies then other version",
              both.count == 3 && both.candidates[0].slot == Slot::Root &&
              both.candidates[1].slot == Slot::ClassicFolder &&
              both.candidates[2].version == W3D_GAME_WRATH);
        const gamever::CandidateOrder prefWrath = gamever::orderCandidates(all, 3, "wrath", true, true);
        check("both supported: preference first, then fallback",
              prefWrath.count == 3 && prefWrath.candidates[0].version == W3D_GAME_WRATH &&
              prefWrath.candidates[1].version == W3D_GAME_CLASSIC &&
              prefWrath.candidates[2].version == W3D_GAME_CLASSIC);
        // Preference for broken-at-open data is just ordering: the preferred version is
        // tried first and the other version is next, so startup can step over the failure.
        const gamever::Probe foldered[] = {{Slot::ClassicFolder, W3D_GAME_CLASSIC},
                                           {Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::CandidateOrder brokenPref =
            gamever::orderCandidates(foldered, 2, "wrath", true, true);
        check("broken preferred version steps over to the other",
              brokenPref.count == 2 && brokenPref.candidates[0].version == W3D_GAME_WRATH &&
              brokenPref.candidates[1].version == W3D_GAME_CLASSIC);
        // Only one version present, stale preference: that version is the sole candidate.
        const gamever::Probe classicOnly[] = {{Slot::ClassicFolder, W3D_GAME_CLASSIC}};
        const gamever::CandidateOrder stale =
            gamever::orderCandidates(classicOnly, 1, "wrath", true, true);
        check("only classic present: auto-runs despite stale preference",
              stale.count == 1 && stale.candidates[0].version == W3D_GAME_CLASSIC &&
              stale.choice.preferenceFellBack);
        // Unsupported sole data is still the candidate, so it gets its named message;
        // unknown/unreadable packs are never candidates.
        const gamever::Probe wrathOnly[] = {{Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::CandidateOrder unsupported = gamever::orderCandidates(wrathOnly, 1, nullptr);
        check("unsupported wrath only: still the candidate",
              unsupported.count == 1 && unsupported.candidates[0].version == W3D_GAME_WRATH);
        const gamever::Probe junk[] = {{Slot::Root, 99}, {Slot::ClassicFolder, 0, true, false}};
        check("unknown/unreadable: no candidates",
              gamever::orderCandidates(junk, 2, nullptr, true, true).count == 0);
    }

    // Side files follow the chosen version's folder; the only root borrow is the legacy
    // half-moved classic install (full matrix in save_paths_test).
    {
        const std::string root = dir + "/layout";
        const std::string classicDir = root + "/classic";
        std::string cmd = "mkdir -p " + classicDir + " " + root + "/wrath";
        check("layout dirs made", std::system(cmd.c_str()) == 0);
        auto touch = [](const std::string& path) {
            FILE* f = std::fopen(path.c_str(), "wb");
            if (f) std::fclose(f);
        };
        touch(classicDir + "/ui.w3dp");
        touch(root + "/questdb.bin");   // side file left in the root of a foldered install
        // Legacy half-moved classic: no root packs, so the root copy may be borrowed.
        datapaths::setChosenData(classicDir, "classic", "");
        check("side file from classic/", datapaths::dataFile("ui.w3dp", root) == classicDir + "/ui.w3dp");
        check("legacy half-moved classic borrows root side file",
              datapaths::dataFile("questdb.bin", root) == root + "/questdb.bin");
        check("missing side file names classic/", datapaths::dataFile("sky.txt", root) == classicDir + "/sky.txt");
        check("allowed borrow is not a side-file problem",
              datapaths::validateSideFiles(classicDir, "classic", "", root).empty());
        // Root packs are Wrath's: the same root file must not be borrowed, and validation
        // names it instead of masking the missing classic copy.
        datapaths::setChosenData(classicDir, "classic", "wrath");
        check("classic never borrows from a wrath root",
              datapaths::dataFile("questdb.bin", root) == classicDir + "/questdb.bin");
        const auto problems = datapaths::validateSideFiles(classicDir, "classic", "wrath", root);
        check("wrong-folder side file is a named problem",
              problems.size() == 1 && problems[0].file == "questdb.bin" &&
              problems[0].foundIn == root && problems[0].expectedDir == classicDir);
        datapaths::setChosenData(root, "classic", "classic");   // legacy root install: as before
        check("legacy root side file", datapaths::dataFile("questdb.bin", root) == root + "/questdb.bin");
        check("legacy root missing side file", datapaths::dataFile("ui.w3dp", root) == root + "/ui.w3dp");
        datapaths::setChosenData(savepaths::kDataRoot, "classic", "");
    }

    // Per-system protocol variants: classic runs all four classic; Wrath declares all four
    // Wrath so its packets are never fed to classic parsers while that side merges.
    {
        using gamever::SystemProtocol;
        const gamever::Systems& c = gamever::profile(W3D_GAME_CLASSIC)->systems;
        check("classic systems all classic", c.loot == SystemProtocol::Classic && c.trade == SystemProtocol::Classic &&
              c.gossip == SystemProtocol::Classic && c.quest == SystemProtocol::Classic &&
              c.item == SystemProtocol::Classic);
        const gamever::Systems& w = gamever::profile(W3D_GAME_WRATH)->systems;
        check("wrath systems all wrath", w.loot == SystemProtocol::Wrath && w.trade == SystemProtocol::Wrath &&
              w.gossip == SystemProtocol::Wrath && w.quest == SystemProtocol::Wrath &&
              w.item == SystemProtocol::Wrath);
        // Opcode classification for the seam (classic numbers from the handlers).
        check("loot opcodes classified", w3n::protoSystemOf(0x15D) == w3n::ProtoSystem::Loot &&
              w3n::protoSystemOf(0x160) == w3n::ProtoSystem::Loot && w3n::protoSystemOf(0x2A1) == w3n::ProtoSystem::Loot);
        check("trade opcodes classified", w3n::protoSystemOf(0x116) == w3n::ProtoSystem::Trade &&
              w3n::protoSystemOf(0x121) == w3n::ProtoSystem::Trade);
        check("gossip opcodes classified", w3n::protoSystemOf(0x17B) == w3n::ProtoSystem::Gossip &&
              w3n::protoSystemOf(0x17D) == w3n::ProtoSystem::Gossip);
        check("quest opcodes classified", w3n::protoSystemOf(0x184) == w3n::ProtoSystem::Quest &&
              w3n::protoSystemOf(0x05D) == w3n::ProtoSystem::Quest);
        check("item opcodes classified", w3n::protoSystemOf(0x056) == w3n::ProtoSystem::Item &&
              w3n::protoSystemOf(0x058) == w3n::ProtoSystem::Item &&
              w3n::protoSystemOf(0x166) == w3n::ProtoSystem::Item &&
              w3n::protoSystemOf(0x19F) == w3n::ProtoSystem::Item &&
              w3n::protoSystemOf(0x1A2) == w3n::ProtoSystem::Item &&
              w3n::protoSystemOf(0x290) == w3n::ProtoSystem::Item &&
              w3n::protoSystemOf(0x2A8) == w3n::ProtoSystem::Item);
        check("open item is loot", w3n::protoSystemOf(0x0AC) == w3n::ProtoSystem::Loot);
        check("other opcodes unclassified", w3n::protoSystemOf(0x03E) == w3n::ProtoSystem::Other);
    }

    // Pool matching across the tag boundary: legacy pool + tagged classic map still match.
    check("legacy pool matches tagged classic map",
          w3dMatchingPool(info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC), info(W3D_PACK_POOL, 24, W3D_GAME_LEGACY)));
    check("wrath pool does not match classic map",
          !w3dMatchingPool(info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC), info(W3D_PACK_POOL, 24, W3D_GAME_WRATH)));
    // Update overlays are version-scoped: revision numbers alone must not apply one.
    check("classic update applies to classic",
          w3dUpdateApplies(23, W3D_GAME_CLASSIC, info(W3D_PACK_UPDATE, 24, W3D_GAME_CLASSIC, 23)));
    check("wrath update does not apply to classic",
          !w3dUpdateApplies(23, W3D_GAME_CLASSIC, info(W3D_PACK_UPDATE, 24, W3D_GAME_WRATH, 23)));
    check("legacy update applies to classic",
          w3dUpdateApplies(23, W3D_GAME_CLASSIC, info(W3D_PACK_UPDATE, 24, W3D_GAME_LEGACY, 23)));

    {   // legacy untagged set (every existing install): opens as classic, unchanged behaviour
        writeSet(dir, W3D_GAME_LEGACY, W3D_GAME_LEGACY, W3D_CLASSIC_DATA_REVISION);
        PackIndex index;
        check("legacy set opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("legacy set is classic", index.gameVersion == W3D_GAME_CLASSIC);
        check("legacy set needs no reconvert", !index.needsReconversion());
    }
    {   // tagged classic set, and legacy pool beside tagged map (partially re-copied install)
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        PackIndex index;
        check("tagged classic opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("tagged classic is classic", index.gameVersion == W3D_GAME_CLASSIC);
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_LEGACY, 24);
        check("tagged map + legacy pool opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
    }
    {   // wrath set: opens and identifies as wrath (main then dispatches on the profile);
        // its revision 1 is current in wrath numbering, not "outdated classic"
        writeSet(dir, W3D_GAME_WRATH, W3D_GAME_WRATH, W3D_WRATH_DATA_REVISION);
        PackIndex index;
        check("wrath set opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("wrath set is wrath", index.gameVersion == W3D_GAME_WRATH);
        check("current wrath revision needs no reconvert", !index.needsReconversion());
        check("wrath minimum is its own", index.minDataRevision() == W3D_WRATH_MIN_DATA_REVISION);
    }
    {   // mixed: classic map + wrath pool (same filenames, same buildId/revision numbers)
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_WRATH, 24);
        PackIndex index;
        check("classic map + wrath pool refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("mixed message names both", std::strstr(err, "mixed game versions") != nullptr &&
              std::strstr(err, "classic") != nullptr && std::strstr(err, "Wrath") != nullptr);
    }
    {   // mixed the other way: wrath map + classic pool
        writeSet(dir, W3D_GAME_WRATH, W3D_GAME_CLASSIC, 1);
        PackIndex index;
        check("wrath map + classic pool refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("mixed message again", std::strstr(err, "mixed game versions") != nullptr);
    }
    {   // unknown future tag: refused by number, never guessed
        writeSet(dir, 99, 99, 1);
        PackIndex index;
        check("unknown tag refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("unknown message", std::strstr(err, "does not know") != nullptr);
    }
    {   // wrong-version update overlay where this version's update belongs: plain refusal.
        // A stale one (revisions do not apply) stays ignored, as before.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 23);
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_UPDATE, 24, W3D_GAME_WRATH, 23),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        PackIndex index;
        check("wrath update over classic refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("update mixed message", std::strstr(err, "mixed game versions") != nullptr);
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_UPDATE, 24, W3D_GAME_WRATH, 25),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        check("stale wrong-version update ignored", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("stale update not credited", index.dataRevision == 23);
    }
    {   // wrong-version extras (classic grass over wrath, or the reverse): ignored + logged,
        // like a stale update overlay — extras only add entries, so a leftover file must not
        // brick startup. Its entries must not appear either.
        writeSet(dir, W3D_GAME_WRATH, W3D_GAME_WRATH, W3D_WRATH_DATA_REVISION);
        writePack(dir + "/commonx.w3dp", info(W3D_PACK_POOL, 0, W3D_GAME_LEGACY),
                  {{W3D_ENTRY_CREATURE, 43, "grass"}});
        PackIndex index;
        check("legacy extras over wrath ignored, opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("ignored extras entries absent", index.find(W3D_ENTRY_CREATURE, 43) == nullptr);
        writePack(dir + "/commonx.w3dp", info(W3D_PACK_POOL, 0, W3D_GAME_WRATH),
                  {{W3D_ENTRY_CREATURE, 43, "grass"}});
        check("wrath extras over wrath opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("matching extras entries present", index.find(W3D_ENTRY_CREATURE, 43) != nullptr);
        // Unknown-tag extras are ignored the same way.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        writePack(dir + "/commonx.w3dp", info(W3D_PACK_POOL, 0, 99),
                  {{W3D_ENTRY_CREATURE, 44, "grass"}});
        check("unknown extras ignored, opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("unknown extras entries absent", index.find(W3D_ENTRY_CREATURE, 44) == nullptr);
    }

    {   // Standalone packs (a dungeon/test pack with everything inside, no pool beside it)
        // skip the mixed-set checks, so the running-version guard is the only thing between
        // a wrong-version pack in this folder and running it under the other version.
        auto writeStandalone = [&](uint32_t tag, uint32_t revision) {
            writePack(dir + "/map999.w3dp", info(W3D_PACK_STANDALONE, revision, tag),
                      {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
        };
        PackIndex index;
        packIndexSetExpectedGameVersion(W3D_GAME_CLASSIC);   // Classic is running
        writeStandalone(W3D_GAME_WRATH, 1);
        check("standalone wrath refused under classic", !index.open((dir + "/map999.w3dp").c_str(), err, sizeof err));
        check("standalone refusal names both versions", std::strstr(err, "wrong game version") != nullptr &&
              std::strstr(err, "wrath data") != nullptr && std::strstr(err, "classic is running") != nullptr);
        writeStandalone(W3D_GAME_CLASSIC, 24);
        check("standalone classic opens under classic", index.open((dir + "/map999.w3dp").c_str(), err, sizeof err));
        writeStandalone(W3D_GAME_LEGACY, 24);   // untagged legacy standalone is classic
        check("standalone legacy opens under classic", index.open((dir + "/map999.w3dp").c_str(), err, sizeof err) &&
              index.gameVersion == W3D_GAME_CLASSIC);
        packIndexSetExpectedGameVersion(W3D_GAME_WRATH);   // and the reverse once Wrath runs
        writeStandalone(W3D_GAME_CLASSIC, 24);
        check("standalone classic refused under wrath", !index.open((dir + "/map999.w3dp").c_str(), err, sizeof err));
        writeStandalone(W3D_GAME_WRATH, 1);
        check("standalone wrath opens under wrath", index.open((dir + "/map999.w3dp").c_str(), err, sizeof err) &&
              index.gameVersion == W3D_GAME_WRATH);
        packIndexSetExpectedGameVersion(0);   // no running profile: open-and-identify, as before
        writeStandalone(W3D_GAME_CLASSIC, 24);
        check("standalone opens with no running version set", index.open((dir + "/map999.w3dp").c_str(), err, sizeof err));
    }


    // Duplicate copies: canonical copy wins, every loser is recorded for a notice;
    // second unknown/unreadable copies are recorded too, not dropped.
    {
        using gamever::Slot;
        const gamever::Probe wrathDup[] = {{Slot::ClassicFolder, W3D_GAME_WRATH},
                                           {Slot::WrathFolder, W3D_GAME_WRATH}};
        const gamever::Found f = gamever::resolveProbes(wrathDup, 2);
        check("wrath duplicate: wrath/ copy wins", f.wrathSlot == Slot::WrathFolder);
        check("wrath duplicate: classic/ copy recorded shadowed",
              f.shadowedCount == 1 && f.shadowed[0].slot == Slot::ClassicFolder &&
              f.shadowed[0].winnerSlot == Slot::WrathFolder);
        const gamever::CandidateOrder co = gamever::orderCandidates(wrathDup, 2, nullptr, true, true);
        check("wrath duplicate: candidate order canonical first",
              co.count == 2 && co.candidates[0].slot == Slot::WrathFolder &&
              co.candidates[1].slot == Slot::ClassicFolder);
        const gamever::Probe classicDup[] = {{Slot::WrathFolder, W3D_GAME_CLASSIC},
                                             {Slot::ClassicFolder, W3D_GAME_CLASSIC},
                                             {Slot::Root, W3D_GAME_CLASSIC}};
        const gamever::Found cf = gamever::resolveProbes(classicDup, 3);
        check("classic duplicates: root wins, both losers recorded",
              cf.classicSlot == Slot::Root && cf.shadowedCount == 2);
        const gamever::Probe unknowns[] = {{Slot::Root, 99}, {Slot::ClassicFolder, 100},
                                           {Slot::WrathFolder, W3D_GAME_CLASSIC}};
        const gamever::Found uf = gamever::resolveProbes(unknowns, 3);
        check("two unknown copies both recorded",
              uf.unknownCount == 2 && uf.unknowns[0].tag == 99 && uf.unknowns[1].tag == 100);
        const gamever::Probe unreadable[] = {{Slot::Root, 0, true, false},
                                             {Slot::ClassicFolder, 0, true, false},
                                             {Slot::WrathFolder, W3D_GAME_CLASSIC}};
        const gamever::Found rf = gamever::resolveProbes(unreadable, 3);
        check("two unreadable copies both recorded",
              rf.unreadableCount == 2 && rf.rootUnreadable && rf.folderUnreadable);
    }
    // Preference file parsing: exact word, BOM and UTF-16 read as the word they hold,
    // wrong case / garbage / empty reported unrecognised instead of silently defaulting.
    {
        bool bad = false;
        check("preference classic", gamever::parsePreference("classic\n", 8, &bad) == W3D_GAME_CLASSIC && !bad);
        check("preference wrath with blanks", gamever::parsePreference("  wrath \n", 9, &bad) == W3D_GAME_WRATH && !bad);
        check("preference wrong case unrecognised", gamever::parsePreference("Wrath\n", 6, &bad) == 0 && bad);
        check("preference garbage unrecognised", gamever::parsePreference("banana", 6, &bad) == 0 && bad);
        check("preference empty unrecognised", gamever::parsePreference("", 0, &bad) == 0 && bad);
        const char bom[] = "\xEF\xBB\xBFwrath\n";
        check("preference UTF-8 BOM", gamever::parsePreference(bom, sizeof bom - 1, &bad) == W3D_GAME_WRATH && !bad);
        const char utf16[] = "\xFF\xFEw\0r\0a\0t\0h\0\r\0\n\0";
        check("preference UTF-16LE", gamever::parsePreference(utf16, sizeof utf16 - 1, &bad) == W3D_GAME_WRATH && !bad);
        const char utf16be[] = "\xFE\xFF\0c\0l\0a\0s\0s\0i\0c\0";
        check("preference UTF-16BE", gamever::parsePreference(utf16be, sizeof utf16be - 1, &bad) == W3D_GAME_CLASSIC && !bad);
    }
    // Pool integrity: part/partCount must describe the set on disk, the map pack's PINF
    // must name the map its filename claims, duplicates and absurd revisions refuse.
    {
        PackIndex index;
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        W3dPackInfo pool = info(W3D_PACK_POOL, 24, W3D_GAME_CLASSIC);
        pool.part = 1; pool.partCount = 2;   // common.w3dp claiming to be part 1
        writePack(dir + "/common.w3dp", pool, {{W3D_ENTRY_CREATURE, 42, "old"}});
        check("pool part mismatch refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("pool part message plain", std::strstr(err, "part 1 of 2") != nullptr);
        pool.part = 0; pool.partCount = 2;
        writePack(dir + "/common.w3dp", pool, {{W3D_ENTRY_CREATURE, 42, "old"}});
        pool.part = 1; pool.partCount = 3;   // parts disagree on the count
        writePack(dir + "/common1.w3dp", pool, {{W3D_ENTRY_CREATURE, 43, "x"}});
        check("pool partCount disagreement refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        pool.partCount = 2;
        writePack(dir + "/common1.w3dp", pool, {{W3D_ENTRY_CREATURE, 43, "x"}});
        check("two-part pool opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err) &&
              index.find(W3D_ENTRY_CREATURE, 43) != nullptr);
        writePack(dir + "/common2.w3dp", pool, {{W3D_ENTRY_CREATURE, 44, "y"}});
        check("extra part beyond count refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        std::remove((dir + "/common1.w3dp").c_str());
        std::remove((dir + "/common2.w3dp").c_str());
        // Map pack whose PINF names another map than its filename.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        W3dPackInfo map = info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC);
        map.mapId = 1;
        writePack(dir + "/map0.w3dp", map, {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
        check("mapId/filename mismatch refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("mapId message plain", std::strstr(err, "holds map 1") != nullptr);
        // Duplicate (type, id) entries in one pack: corruption, not first-wins.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        writePack(dir + "/common.w3dp", info(W3D_PACK_POOL, 24, W3D_GAME_CLASSIC),
                  {{W3D_ENTRY_CREATURE, 42, "old"}, {W3D_ENTRY_CREATURE, 42, "new!"}});
        check("duplicate entries refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        // Absurd revision: refused, never "newer than required" forever.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 0xFFFFFFFFu);
        check("huge revision refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        // Corrupt overlay/extras: ignored, but named in warnings, never silent.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        { FILE* f = std::fopen((dir + "/commonu.w3dp").c_str(), "wb"); std::fputs("junk", f); std::fclose(f); }
        { FILE* f = std::fopen((dir + "/commonx.w3dp").c_str(), "wb"); std::fputs("junk", f); std::fclose(f); }
        check("corrupt overlays do not brick open", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("corrupt update overlay named", index.warnings.find("commonu.w3dp") != std::string::npos);
        check("corrupt extras named", index.warnings.find("commonx.w3dp") != std::string::npos);
        std::remove((dir + "/commonu.w3dp").c_str());
        std::remove((dir + "/commonx.w3dp").c_str());
        // Exactly ten pool parts still leaves room for both overlays and both extras.
        writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC),
                  {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
        for (int k = 0; k < 10; ++k) {
            W3dPackInfo part = info(W3D_PACK_POOL, 24, W3D_GAME_CLASSIC);
            part.part = (uint16_t)k; part.partCount = 10;
            writePack(dir + (k ? "/common" + std::to_string(k) + ".w3dp" : "/common.w3dp"), part,
                      {{W3D_ENTRY_CREATURE, (uint32_t)(42 + k), "old"}});
        }
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_UPDATE, 25, W3D_GAME_CLASSIC, 24),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        check("ten-part pool + overlay opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        const W3dEntry* e42 = index.find(W3D_ENTRY_CREATURE, 42);
        check("overlay applies over ten parts", e42 && e42->size == 4 && index.dataRevision == 25);
        for (int k = 1; k < 10; ++k) std::remove((dir + "/common" + std::to_string(k) + ".w3dp").c_str());
        std::remove((dir + "/commonu.w3dp").c_str());
    }

    // State matrix, the corners: preference file shapes, quick-test candidate order,
    // missing/corrupt packs, old data revisions, a wrong-version second map, map extras.
    {
        bool bad = false;
        check("preference first token wins", gamever::parsePreference("classic wrath\n", 14, &bad) == W3D_GAME_CLASSIC && !bad);
        check("preference tabs/CRLF", gamever::parsePreference("\t wrath\r\n", 9, &bad) == W3D_GAME_WRATH && !bad);
        check("preference long token unrecognised",
              gamever::parsePreference("classicclassicclassicclassicclassicclassic", 42, &bad) == 0 && bad);
        check("preference blanks only unrecognised", gamever::parsePreference("  \n", 3, &bad) == 0 && bad);
        const char nulTail[] = "classic\0junk";
        check("preference NUL tail unrecognised", gamever::parsePreference(nulTail, sizeof nulTail - 1, &bad) == 0 && bad);
        const char utf16Junk[] = "\xFF\xFEc\0l\0a\0s\0s\0i\0c\0\xE9\x00";
        check("preference UTF-16 non-ASCII tail unrecognised",
              gamever::parsePreference(utf16Junk, sizeof utf16Junk - 1, &bad) == 0 && bad);
        // Quick-test packs (findPack's fallback list, incl. wrath/synth.w3dp and the
        // bundled synth): duplicates are all candidates in canonical order, so a test
        // pack that fails at open falls through to the next copy, bundled last.
        using gamever::Slot;
        const gamever::Probe tests[] = {{Slot::Root, W3D_GAME_CLASSIC},          // root test.w3dp
                                        {Slot::ClassicFolder, W3D_GAME_CLASSIC}, // classic/test.w3dp
                                        {Slot::WrathFolder, W3D_GAME_WRATH},     // wrath/test.w3dp
                                        {Slot::Root, W3D_GAME_CLASSIC},          // root synth.w3dp
                                        {Slot::ClassicFolder, W3D_GAME_CLASSIC}, // classic/synth.w3dp
                                        {Slot::WrathFolder, W3D_GAME_WRATH},     // wrath/synth.w3dp
                                        {Slot::Bundled, W3D_GAME_CLASSIC}};      // romfs synth
        const gamever::CandidateOrder co = gamever::orderCandidates(tests, 7, nullptr);
        check("test packs: classic copies in order, bundled last, wrath not a fallback",
              co.count == 5 && co.candidates[0].probeIndex == 0 && co.candidates[1].probeIndex == 3 &&
              co.candidates[2].probeIndex == 1 && co.candidates[3].probeIndex == 4 &&
              co.candidates[4].slot == Slot::Bundled);
        const gamever::Probe wrathTests[] = {{Slot::WrathFolder, W3D_GAME_WRATH},
                                             {Slot::Bundled, W3D_GAME_CLASSIC}};
        const gamever::CandidateOrder wo = gamever::orderCandidates(wrathTests, 2, "wrath");
        check("wrath test + bundled classic: bundled classic runs, preference fell back",
              wo.count == 1 && wo.candidates[0].slot == Slot::Bundled && wo.choice.preferenceFellBack);
    }
    {
        PackIndex index;
        // Missing pool: plain refusal naming the missing file, never a half-open set.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        std::remove((dir + "/common.w3dp").c_str());
        check("missing pool refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("missing pool named", std::strstr(err, "common.w3dp") != nullptr);
        // Pool claiming two parts with the second part absent.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        W3dPackInfo pool = info(W3D_PACK_POOL, 24, W3D_GAME_CLASSIC);
        pool.partCount = 2;
        writePack(dir + "/common.w3dp", pool, {{W3D_ENTRY_CREATURE, 42, "old"}});
        std::remove((dir + "/common1.w3dp").c_str());
        check("missing pool part refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        // A map pack with no terrain (partly copied / wrong file) refuses plainly.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC),
                  {{W3D_ENTRY_CREATURE, 42, "old"}});
        check("map pack without terrain refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("no-terrain message plain", std::strstr(err, "no terrain") != nullptr);
        // Corrupt map packs are unreadable at probe time (empty, junk, truncated,
        // duplicate PINF), so startup records them instead of choosing them.
        W3dPackInfo pi;
        auto writeRaw = [&](const std::string& path, const std::string& bytes) {
            FILE* f = std::fopen(path.c_str(), "wb");
            std::fwrite(bytes.data(), 1, bytes.size(), f);
            std::fclose(f);
        };
        writeRaw(dir + "/map0.w3dp", "");
        check("empty map pack unreadable", !readPackInfo((dir + "/map0.w3dp").c_str(), &pi, err, sizeof err));
        writeRaw(dir + "/map0.w3dp", "not a pack at all, just some text padding........");
        check("junk map pack unreadable", !readPackInfo((dir + "/map0.w3dp").c_str(), &pi, err, sizeof err));
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        {
            FILE* f = std::fopen((dir + "/map0.w3dp").c_str(), "rb");
            std::string bytes;
            char buf[256];
            size_t n;
            while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) bytes.append(buf, n);
            std::fclose(f);
            writeRaw(dir + "/map0.w3dp", bytes.substr(0, bytes.size() / 2));
        }
        check("truncated map pack unreadable", !readPackInfo((dir + "/map0.w3dp").c_str(), &pi, err, sizeof err));
        check("truncated map pack refused at open", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC),
                  {{W3D_ENTRY_PACKINFO, 0, std::string(sizeof(W3dPackInfo), '\0')},
                   {W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
        check("duplicate PINF unreadable", !readPackInfo((dir + "/map0.w3dp").c_str(), &pi, err, sizeof err));
        // Old data (below the minimum): opens, reconvert notice exactly below the minimum.
        // Data newer than this build understands (converted by a newer converter) is named
        // and refused instead of running silently, in each version's own numbering.
        for (uint32_t rev : {0u, W3D_CLASSIC_MIN_DATA_REVISION - 2, W3D_CLASSIC_MIN_DATA_REVISION - 1,
                             W3D_CLASSIC_MIN_DATA_REVISION}) {
            writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, rev);
            check("old classic data opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
            check("classic reconvert notice below minimum only",
                  index.needsReconversion() == (rev < W3D_CLASSIC_MIN_DATA_REVISION));
        }
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, W3D_CLASSIC_DATA_REVISION + 1);
        check("newer-than-known classic data refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("classic downgrade refusal named",
              std::strstr(err, "newer than this build understands") != nullptr);
        for (uint32_t rev : {0u, W3D_WRATH_MIN_DATA_REVISION - 1, W3D_WRATH_MIN_DATA_REVISION}) {
            writeSet(dir, W3D_GAME_WRATH, W3D_GAME_WRATH, rev);
            check("wrath data opens by its own numbering", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
            check("wrath reconvert notice below minimum only",
                  index.needsReconversion() == (rev < W3D_WRATH_MIN_DATA_REVISION));
        }
        writeSet(dir, W3D_GAME_WRATH, W3D_GAME_WRATH, W3D_WRATH_DATA_REVISION + 1);
        check("newer-than-known wrath data refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        // A second continent from the other version in the running folder: refused by
        // the running-version guard when its map is opened, classic pool beside it or not.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        W3dPackInfo map1 = info(W3D_PACK_MAP, 1, W3D_GAME_WRATH);
        map1.mapId = 1;
        writePack(dir + "/map1.w3dp", map1, {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
        packIndexSetExpectedGameVersion(W3D_GAME_CLASSIC);
        check("wrath map1 refused under classic", !index.open((dir + "/map1.w3dp").c_str(), err, sizeof err));
        check("wrath map1 refusal names versions", std::strstr(err, "wrong game version") != nullptr);
        packIndexSetExpectedGameVersion(0);
        std::remove((dir + "/map1.w3dp").c_str());
        // The map's own extras (map0x.w3dp): wrong-version and corrupt copies are
        // ignored and named, like commonx; matching extras add their entries.
        writePack(dir + "/map0x.w3dp", info(W3D_PACK_POOL, 0, W3D_GAME_WRATH),
                  {{W3D_ENTRY_CREATURE, 45, "grass"}});
        check("wrath map extras ignored, opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("wrath map extras entries absent", index.find(W3D_ENTRY_CREATURE, 45) == nullptr);
        check("wrath map extras named", index.warnings.find("map0x.w3dp") != std::string::npos);
        writeRaw(dir + "/map0x.w3dp", "junk");
        check("corrupt map extras ignored, opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("corrupt map extras named", index.warnings.find("map0x.w3dp") != std::string::npos);
        writePack(dir + "/map0x.w3dp", info(W3D_PACK_POOL, 0, W3D_GAME_CLASSIC),
                  {{W3D_ENTRY_CREATURE, 45, "grass"}});
        check("matching map extras opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("matching map extras entries present", index.find(W3D_ENTRY_CREATURE, 45) != nullptr);
        std::remove((dir + "/map0x.w3dp").c_str());
    }

    std::printf("game_version_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
