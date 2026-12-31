// save_paths_test.cpp — layouts, offline saves and settings live in one saves/ folder, and
// pre-consolidation files are adopted into it without loss (new file wins, old left untouched).
#include "../../common/save_paths.h"

#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

static bool writeFile(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    fputs(text, f);
    return fclose(f) == 0;
}
static std::string readFile(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return "";
    char buf[256] = {};
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    return std::string(buf, n);
}
static bool underSaves(const std::string& path, const std::string& root) {
    return path.rfind(root + "/saves/", 0) == 0;
}

int main() {
    unsigned count = 0, failed = 0;
    auto check = [&](bool ok, const char* msg) {
        ++count;
        if (!ok) { ++failed; std::printf("FAIL %s\n", msg); }
    };
    using namespace savepaths;

    // Path construction: every category under the one folder.
    check(saveDir() == "sdmc:/3ds/w3dproto/saves", "default save dir");
    check(underSaves(saveFile("bars_offline_x_r5c9.txt"), kDataRoot), "layout under saves/");
    check(underSaves(saveFile("profile.w3d"), kDataRoot), "offline save under saves/");
    check(underSaves(saveFile("pad.txt"), kDataRoot), "settings under saves/");
    check(exportDir() == "sdmc:/3ds/w3dproto/saves/export", "exports under saves/export/");

    // Migration against a scratch data root.
    const std::string root = "save_paths_test_tmp";
    mkdir(root.c_str(), 0777);
    mkdir((root + "/offline").c_str(), 0777);
    mkdir((root + "/export").c_str(), 0777);
    // clean slate from any earlier run
    for (const char* p : {"/pad.txt", "/login.cfg", "/offline_realm.conf", "/offline_party.txt",
                          "/offline/profile.w3d", "/offline/profile.w3d.bak", "/offline/party.w3nn",
                          "/export/index.txt", "/export/X.wchar", "/saves/pad.txt", "/saves/login.cfg",
                          "/saves/offline_realm.conf", "/saves/offline_party.txt", "/saves/profile.w3d",
                          "/saves/profile.w3d.bak", "/saves/party.w3nn", "/saves/export/index.txt",
                          "/saves/export/X.wchar", "/saves/bars_offline_x_r5c9.txt", "/bars_offline_x_r5c9.txt", "/saves/classic/login.cfg",
                          "/saves/classic/profile.w3d", "/saves/classic/profile.w3d.bak", "/saves/classic/party.w3nn",
                          "/saves/classic/offline_realm.conf", "/saves/classic/offline_party.txt",
                          "/saves/classic/export/index.txt", "/saves/classic/export/X.wchar",
                          "/export/X.rewarded", "/export/X.taxi", "/saves/export/X.rewarded",
                          "/saves/export/X.taxi", "/saves/classic/export/X.rewarded",
                          "/saves/classic/export/X.taxi", "/saves/classic/export/X.wchar.rewarded",
                          "/saves/classic/bars_flat.txt", "/saves/bars_flat.txt", "/saves/wrath/login.cfg",
                          "/export/Y.wchar", "/export/Z.wchar", "/export/Z.rewarded",
                          "/saves/export/Y.wchar", "/saves/export/Y.rewarded", "/saves/export/Z.wchar",
                          "/saves/export/Z.rewarded", "/saves/classic/export/Y.wchar",
                          "/saves/classic/export/Y.rewarded", "/saves/classic/export/Z.wchar",
                          "/saves/classic/export/Z.rewarded"})
        remove((root + p).c_str());

    check(writeFile(root + "/pad.txt", "lang=1\n"), "legacy pad fixture");
    check(writeFile(root + "/login.cfg", "server=s\n"), "legacy login fixture");
    check(writeFile(root + "/offline/profile.w3d", "PROFILE"), "legacy profile fixture");
    check(writeFile(root + "/offline/profile.w3d.bak", "BAK"), "legacy profile bak fixture");
    check(writeFile(root + "/offline/party.w3nn", "PARTY"), "legacy party fixture");
    check(writeFile(root + "/export/index.txt", "X.wchar\n"), "legacy export index fixture");
    check(writeFile(root + "/export/X.wchar", "WCHAR"), "legacy export fixture");
    // Rewarded/taxi side files are <name>.rewarded / <name>.taxi, not <name>.wchar.*.
    check(writeFile(root + "/export/X.rewarded", "1 2\n"), "legacy rewarded fixture");
    check(writeFile(root + "/export/X.taxi", "3 4\n"), "legacy taxi fixture");
    // both exist: the new file must win and the old one stay untouched
    ensureSaveDir(root);
    check(writeFile(saveFile("offline_realm.conf", root), "new\n"), "new realm fixture");
    check(writeFile(root + "/offline_realm.conf", "old\n"), "old realm fixture");

    migrateKnownSaveFiles(root);
    check(readFile(saveFile("pad.txt", root)) == "lang=1\n", "pad.txt adopted with content");
    check(!fileExists(root + "/pad.txt"), "pad.txt moved, not copied");
    // Settings save where they apply: shared stays in saves/, per-version files land in
    // saves/classic/ (everything pre-split is classic), exports in saves/classic/export/.
    check(classify("pad.txt") == Scope::Shared, "pad.txt shared");
    check(classify("game_version.txt") == Scope::Shared, "picker preference shared");
    check(classify("login.cfg") == Scope::PerVersion, "login per-version");
    check(classify("bars_x.txt") == Scope::PerVersion, "hotbars per-version");
    check(classify("profile.w3d") == Scope::PerVersion, "offline save per-version");
    check(classify("companion_keys_x.txt") == Scope::PerVersion, "companion keys per-version");
    check(classify("transport_cache.txt") == Scope::PerVersion, "transport cache per-version");
    check(classify("quests_followed_1.txt") == Scope::PerVersion, "quest watch per-version");
    check(readFile(saveFile("pad.txt", root)) == "lang=1\n", "shared pad.txt stays in saves/");
    check(readFile(versionSaveDirFor("classic", root) + "/login.cfg") == "server=s\n", "login.cfg in saves/classic/");
    check(!fileExists(saveFile("login.cfg", root)), "login.cfg moved out of flat saves/");
    check(readFile(versionSaveDirFor("classic", root) + "/profile.w3d") == "PROFILE", "offline profile in saves/classic/");
    check(readFile(versionSaveDirFor("classic", root) + "/profile.w3d.bak") == "BAK", "profile backup adopted");
    check(readFile(versionSaveDirFor("classic", root) + "/party.w3nn") == "PARTY", "party model adopted");
    check(readFile(versionSaveDirFor("classic", root) + "/export/index.txt") == "X.wchar\n", "export index in saves/classic/export/");
    check(readFile(versionSaveDirFor("classic", root) + "/export/X.wchar") == "WCHAR", "listed export adopted");
    check(readFile(versionSaveDirFor("classic", root) + "/export/X.rewarded") == "1 2\n", "rewarded adopted by base name");
    check(readFile(versionSaveDirFor("classic", root) + "/export/X.taxi") == "3 4\n", "taxi adopted by base name");
    check(!fileExists(versionSaveDirFor("classic", root) + "/export/X.wchar.rewarded"), "no wchar.rewarded invented");
    check(readFile(versionSaveDirFor("classic", root) + "/offline_realm.conf") == "new\n", "new file wins over legacy");
    check(readFile(root + "/offline_realm.conf") == "old\n", "legacy file left untouched when new exists");

    // Idempotent: a second pass changes nothing and loses nothing.
    migrateKnownSaveFiles(root);
    check(readFile(versionSaveDirFor("classic", root) + "/profile.w3d") == "PROFILE", "second migration is a no-op");

    // Per-character layout adopted at its use site (scoped name in the old root).
    check(writeFile(root + "/bars_offline_x_r5c9.txt", "bar\n"), "legacy layout fixture");
    check(migrateSaveFile(saveFile("bars_offline_x_r5c9.txt", root), root + "/bars_offline_x_r5c9.txt"),
          "layout adopted into saves/");
    check(readFile(saveFile("bars_offline_x_r5c9.txt", root)) == "bar\n", "layout content preserved");
    check(!migrateSaveFile(saveFile("bars_offline_x_r5c9.txt", root), root + "/bars_offline_x_r5c9.txt"),
          "layout adoption is one-time");

    // Flat per-character file (pre-split) adopted into the version folder at its use site.
    check(writeFile(saveFile("bars_flat.txt", root), "flat\n"), "flat layout fixture");
    check(migrateSaveFile(versionSaveDirFor("classic", root) + "/bars_flat.txt", saveFile("bars_flat.txt", root)),
          "flat layout adopted into saves/classic/");
    // Wrath writes its own login; classic's is untouched, and vice versa.
    setChosenVersion("wrath");
    check(versionFile("login.cfg", root) == root + "/saves/wrath/login.cfg", "wrath login path");
    ensureVersionSaveDir(root);
    check(writeFile(versionFile("login.cfg", root), "server=w\n"), "wrath login fixture");
    migrateKnownSaveFiles(root);   // a Wrath start must not disturb either version's files
    check(readFile(root + "/saves/wrath/login.cfg") == "server=w\n", "wrath login untouched");
    check(readFile(root + "/saves/classic/login.cfg") == "server=s\n", "classic login untouched");
    check(readFile(saveFile("pad.txt", root)) == "lang=1\n", "shared pad.txt still shared");
    setChosenVersion("classic");
    check(versionFile("login.cfg", root) == root + "/saves/classic/login.cfg", "classic login path");
    check(runningClassic(), "classic run adopts legacy files");
    setChosenVersion("wrath");
    check(!runningClassic(), "wrath run leaves legacy files for classic");
    check(versionFile("companion_keys_k.txt", root) == root + "/saves/wrath/companion_keys_k.txt",
          "companion keys per-version path");
    check(versionFile("transport_cache.txt", root) == root + "/saves/wrath/transport_cache.txt",
          "transport cache per-version path");
    setChosenVersion("classic");
    // Destination index already exists: flat and root indexes must merge into it, not strand.
    // Classic index has X (no trailing newline); flat lists X + Y (twice), root lists Z + X.
    // The Y/Z files move, so the classic index must end up listing X, Y and Z exactly once,
    // and neither old index may be left behind.
    check(writeFile(versionSaveDirFor("classic", root) + "/export/index.txt", "X.wchar"), "classic index fixture");
    check(writeFile(exportFile("index.txt", root), "X.wchar\nY.wchar\nY.wchar\n"), "flat index fixture");
    check(writeFile(exportFile("Y.wchar", root), "YWCHAR"), "flat export fixture");
    check(writeFile(exportFile("Y.rewarded", root), "5 6\n"), "flat rewarded fixture");
    check(writeFile(root + "/export/index.txt", "Z.wchar\nX.wchar\n"), "root index fixture");
    check(writeFile(root + "/export/Z.wchar", "ZWCHAR"), "root export fixture");
    check(writeFile(root + "/export/Z.rewarded", "7 8\n"), "root rewarded fixture");
    migrateKnownSaveFiles(root);
    check(readFile(versionSaveDirFor("classic", root) + "/export/index.txt") == "X.wchar\nY.wchar\nZ.wchar\n",
          "flat and root index entries merged into classic index, deduplicated");
    check(!fileExists(exportFile("index.txt", root)), "flat index not left behind");
    check(!fileExists(root + "/export/index.txt"), "root index not left behind");
    check(readFile(versionSaveDirFor("classic", root) + "/export/Y.wchar") == "YWCHAR", "flat export moved and listed");
    check(readFile(versionSaveDirFor("classic", root) + "/export/Z.wchar") == "ZWCHAR", "root export moved and listed");
    check(readFile(versionSaveDirFor("classic", root) + "/export/Y.rewarded") == "5 6\n", "flat rewarded moved with merge");
    check(readFile(versionSaveDirFor("classic", root) + "/export/Z.rewarded") == "7 8\n", "root rewarded moved with merge");
    check(!fileExists(exportFile("Y.wchar", root)) && !fileExists(exportFile("Z.wchar", root)),
          "merged exports not left in flat folder");
    migrateKnownSaveFiles(root);
    check(readFile(versionSaveDirFor("classic", root) + "/export/index.txt") == "X.wchar\nY.wchar\nZ.wchar\n",
          "index merge is idempotent");
    // datapaths::pathExists sees files and folders (the side-file root fallback).
    check(datapaths::pathExists(root + "/saves/classic/login.cfg"), "pathExists file");
    check(datapaths::pathExists(root + "/saves/classic"), "pathExists folder");
    check(!datapaths::pathExists(root + "/saves/classic/nope.txt"), "pathExists missing");

    // Side files: no silent borrowing across versions. A file missing from the chosen
    // folder but present in the root or the other version's folder is a plain problem
    // naming the file and both folders; absent everywhere is not (optional tables).
    {
        const std::string side = "save_paths_side_tmp";
        const std::string classicDir = side + "/classic", wrathDir = side + "/wrath";
        mkdir(side.c_str(), 0777);
        mkdir(classicDir.c_str(), 0777);
        mkdir(wrathDir.c_str(), 0777);
        for (const char* p : {"/questdb.bin", "/classic/questdb.bin", "/wrath/questdb.bin",
                              "/classic/spells.txt", "/wrath/ui.w3dp", "/classic/spellidx.txt",
                              "/spellidx.txt", "/lang_ruRU.txt", "/sound/cinematics.txt",
                              "/classic/sound/cinematics.txt", "/wrath/sound/cinematics.txt"})
            remove((side + p).c_str());
        rmdir((wrathDir + "/sound").c_str());   // clean slate from any earlier run (after the files inside)
        rmdir((classicDir + "/sound").c_str());
        auto hasProblem = [](const std::vector<datapaths::SideFileProblem>& problems,
                             const std::string& file, const std::string& foundIn) {
            for (const auto& p : problems)
                if (p.file == file && p.foundIn == foundIn) return true;
            return false;
        };
        // Absent everywhere: no problems for either version, nothing borrowed.
        check(datapaths::validateSideFiles(wrathDir, "wrath", "classic", side).empty(),
              "absent side files are not problems (wrath)");
        check(datapaths::validateSideFiles(classicDir, "classic", "wrath", side).empty(),
              "absent side files are not problems (classic)");
        check(!datapaths::rootBorrowAllowed("wrath", wrathDir, side, "wrath"),
              "wrath never borrows from the root");
        check(datapaths::rootBorrowAllowed("classic", classicDir, side, ""),
              "classic borrows root with no root packs");
        check(datapaths::rootBorrowAllowed("classic", classicDir, side, "classic"),
              "classic borrows root with classic root packs");
        check(!datapaths::rootBorrowAllowed("classic", classicDir, side, "wrath"),
              "classic never borrows from a wrath root");
        check(!datapaths::rootBorrowAllowed("classic", classicDir, side, "unknown"),
              "classic never borrows from an unreadable/unknown root");
        check(!datapaths::rootBorrowAllowed("classic", side, side, "classic"),
              "root chosen is not a borrow");
        // Wrath foldered: questdb only in the root, spells only in classic/ — both are
        // named problems, and dataFile refuses both copies.
        check(writeFile(side + "/questdb.bin", "Q"), "root questdb fixture");
        check(writeFile(classicDir + "/spells.txt", "S"), "classic spells fixture");
        check(writeFile(wrathDir + "/ui.w3dp", "U"), "wrath ui fixture");
        datapaths::setChosenData(wrathDir, "wrath", "classic");
        check(datapaths::dataFile("questdb.bin", side) == wrathDir + "/questdb.bin",
              "wrath does not borrow root questdb");
        check(datapaths::dataFile("ui.w3dp", side) == wrathDir + "/ui.w3dp",
              "wrath reads its own ui.w3dp");
        auto problems = datapaths::validateSideFiles(wrathDir, "wrath", "classic", side);
        check(hasProblem(problems, "questdb.bin", side), "wrath: root questdb named as problem");
        check(hasProblem(problems, "spells.txt", classicDir),
              "wrath: classic spells named as problem");
        check(!hasProblem(problems, "ui.w3dp", side), "wrath: own ui.w3dp is fine");
        // spellidx.txt is classic-only (offline): classic's copy never faults Wrath.
        check(writeFile(classicDir + "/spellidx.txt", "I"), "classic spellidx fixture");
        problems = datapaths::validateSideFiles(wrathDir, "wrath", "classic", side);
        check(!hasProblem(problems, "spellidx.txt", classicDir),
              "wrath: classic-only spellidx is not a problem");
        // Classic foldered with a Wrath root: root questdb refused and named; with no
        // root packs (or classic root packs) the same file is the allowed legacy borrow.
        datapaths::setChosenData(classicDir, "classic", "wrath");
        check(datapaths::dataFile("questdb.bin", side) == classicDir + "/questdb.bin",
              "classic does not borrow questdb from a wrath root");
        check(hasProblem(datapaths::validateSideFiles(classicDir, "classic", "wrath", side),
                         "questdb.bin", side),
              "classic: wrath-root questdb named as problem");
        datapaths::setChosenData(classicDir, "classic", "");
        check(datapaths::dataFile("questdb.bin", side) == side + "/questdb.bin",
              "classic borrows questdb with no root packs");
        check(!hasProblem(datapaths::validateSideFiles(classicDir, "classic", "", side),
                          "questdb.bin", side),
              "classic: allowed borrow is not a problem");
        datapaths::setChosenData(classicDir, "classic", "classic");
        check(datapaths::dataFile("questdb.bin", side) == side + "/questdb.bin",
              "classic borrows questdb with classic root packs");
        // Legacy root chosen (either version): root files are its own; a file only in a
        // version folder is still the wrong place and is named.
        datapaths::setChosenData(side, "wrath", "wrath");
        check(datapaths::dataFile("questdb.bin", side) == side + "/questdb.bin",
              "wrath root install reads its own questdb");
        check(hasProblem(datapaths::validateSideFiles(side, "wrath", "wrath", side),
                         "spells.txt", classicDir),
              "root chosen: folder-only side file named as problem");
        // Nested and language files follow the same rule.
        check(writeFile(side + "/lang_ruRU.txt", "L"), "root lang fixture");
        check(hasProblem(datapaths::validateSideFiles(wrathDir, "wrath", "classic", side),
                         "lang_ruRU.txt", side),
              "wrath: root language table named as problem");
        mkdir((classicDir + "/sound").c_str(), 0777);
        check(writeFile(classicDir + "/sound/cinematics.txt", "C"), "classic cinematics fixture");
        check(hasProblem(datapaths::validateSideFiles(wrathDir, "wrath", "classic", side),
                         "sound/cinematics.txt", classicDir),
              "wrath: classic cinematics named as problem");
        check(hasProblem(datapaths::validateSideFiles(wrathDir, "wrath", "classic", side),
                         "sound", classicDir),
              "wrath: classic sound folder named as problem");
        // The bundled test pack has no side files of its own: exempt from validation.
        check(datapaths::validateSideFiles("romfs:", "classic", "", side).empty(),
              "bundled pack exempt from side-file validation");
        datapaths::setChosenData(kDataRoot, "classic", "");
        setChosenVersion("classic");
    }


    // Hardening: atomic writes, empty-destination adoption, shadow reporting, export
    // index safety, side-file types, transport cache migration.
    {
        const std::string r2 = "save_paths_harden_tmp";
        mkdir(r2.c_str(), 0777);
        mkdir((r2 + "/saves").c_str(), 0777);
        mkdir((r2 + "/saves/classic").c_str(), 0777);
        mkdir((r2 + "/saves/classic/export").c_str(), 0777);
        mkdir((r2 + "/export").c_str(), 0777);
        mkdir((r2 + "/classic").c_str(), 0777);
        for (const char* pth : {"/saves/classic/login.cfg", "/saves/login.cfg", "/saves/classic/profile.w3d",
                                "/saves/profile.w3d", "/saves/transport_cache.txt",
                                "/saves/classic/transport_cache.txt", "/transport_cache.txt",
                                "/export/index.txt", "/export/A.wchar", "/export/B.wchar",
                                "/saves/classic/export/index.txt", "/saves/classic/export/A.wchar",
                                "/saves/classic/export/B.wchar", "/atomic.txt", "/atomic.txt.tmp",
                                "/atomic.txt.old", "/classic/ui.w3dp", "/classic/sound"})
            remove((r2 + pth).c_str());
        rmdir((r2 + "/classic/ui.w3dp").c_str());
        rmdir((r2 + "/classic/sound").c_str());

        // Atomic write: replaces whole, checked, leaves no temp; recovery restores .old.
        check(writeFileAtomic(r2 + "/atomic.txt", "one\n"), "atomic write creates");
        check(writeFileAtomic(r2 + "/atomic.txt", "two\n"), "atomic write replaces");
        check(readFile(r2 + "/atomic.txt") == "two\n" && !fileExists(r2 + "/atomic.txt.tmp"),
              "atomic write content, no temp left");
        check(writeFile(r2 + "/atomic.txt.old", "old\n"), "stepped-aside fixture");
        check(writeFile(r2 + "/atomic.txt", ""), "empty shell fixture");
        recoverAtomicWrite(r2 + "/atomic.txt");
        check(readFile(r2 + "/atomic.txt") == "old\n", "recovery restores stepped-aside file");
        // Files whose empty form is a saved state (cleared hotbars, no quests followed):
        // an empty destination wins over a stale .old; an absent one still recovers it.
        check(writeFile(r2 + "/atomic.txt.old", "cleared-away\n"), "stale stepped-aside fixture");
        check(writeFile(r2 + "/atomic.txt", ""), "intentionally empty fixture");
        recoverAtomicWriteKeepingEmpty(r2 + "/atomic.txt");
        check(readFile(r2 + "/atomic.txt").empty() && !fileExists(r2 + "/atomic.txt.old"),
              "empty saved state is not resurrected from .old");
        check(writeFile(r2 + "/atomic.txt.old", "kept\n"), "stepped-aside fixture again");
        remove((r2 + "/atomic.txt").c_str());
        recoverAtomicWriteKeepingEmpty(r2 + "/atomic.txt");
        check(readFile(r2 + "/atomic.txt") == "kept\n", "absent file still recovers .old");
        check(!writeFileAtomic(r2 + "/classic", "x"), "atomic write refuses a folder");

        // Empty destination does not shadow a good legacy file.
        check(writeFile(r2 + "/saves/classic/login.cfg", ""), "empty login fixture");
        check(writeFile(r2 + "/saves/login.cfg", "server=good\n"), "flat login fixture");
        check(migrateSaveFile(r2 + "/saves/classic/login.cfg", r2 + "/saves/login.cfg"),
              "empty destination adopts legacy");
        check(readFile(r2 + "/saves/classic/login.cfg") == "server=good\n", "adopted login content");
        // Differing destination shadows, but is reported.
        const size_t problemsBefore = migrationProblems().size();
        check(writeFile(r2 + "/saves/classic/profile.w3d", "NEW"), "dest profile fixture");
        check(writeFile(r2 + "/saves/profile.w3d", "OLDER-BUT-DIFFERENT"), "flat profile fixture");
        check(!migrateSaveFile(r2 + "/saves/classic/profile.w3d", r2 + "/saves/profile.w3d"),
              "differing destination wins");
        check(migrationProblems().size() > problemsBefore, "shadowed legacy reported");
        check(readFile(r2 + "/saves/profile.w3d") == "OLDER-BUT-DIFFERENT", "shadowed legacy kept");

        // Transport cache: flat saves/ and root both adopt into saves/classic/.
        check(writeFile(r2 + "/saves/transport_cache.txt", "S 1\n"), "flat transport fixture");
        migrateKnownSaveFiles(r2);
        check(readFile(r2 + "/saves/classic/transport_cache.txt") == "S 1\n",
              "flat transport cache adopted");
        remove((r2 + "/saves/classic/transport_cache.txt").c_str());
        check(writeFile(r2 + "/transport_cache.txt", "S 2\n"), "root transport fixture");
        migrateKnownSaveFiles(r2);
        check(readFile(r2 + "/saves/classic/transport_cache.txt") == "S 2\n",
              "root transport cache adopted");

        // Export index: a listed file blocked by a different destination keeps the
        // legacy index (and file) for a retry; identical destination settles.
        check(writeFile(r2 + "/saves/classic/export/index.txt", "A.wchar\n"), "dest index fixture");
        check(writeFile(r2 + "/saves/classic/export/A.wchar", "DEST"), "dest export fixture");
        check(writeFile(r2 + "/export/index.txt", "A.wchar\nB.wchar\n"), "legacy index fixture");
        check(writeFile(r2 + "/export/A.wchar", "NEWER-LEGACY"), "blocked export fixture");
        check(writeFile(r2 + "/export/B.wchar", "B"), "moving export fixture");
        migrateExportFolder(r2 + "/saves/classic/export", r2 + "/export");
        check(fileExists(r2 + "/export/index.txt"), "blocked export keeps legacy index");
        check(readFile(r2 + "/export/A.wchar") == "NEWER-LEGACY", "blocked export kept");
        check(readFile(r2 + "/saves/classic/export/B.wchar") == "B", "unblocked export moved");
        check(writeFile(r2 + "/export/A.wchar", "DEST"), "identical export fixture");
        migrateExportFolder(r2 + "/saves/classic/export", r2 + "/export");
        check(!fileExists(r2 + "/export/index.txt"), "identical export settles, index retired");
        // Invalid index lines are counted and keep the legacy index.
        size_t dropped = 0;
        check(exportIndexEntries("A.wchar\n../evil.wchar\nsub/B.wchar\n", &dropped).size() == 1 &&
              dropped == 2, "invalid index lines counted");
        check(writeFile(r2 + "/export/index.txt", "../evil.wchar\n"), "invalid legacy index fixture");
        migrateExportFolder(r2 + "/saves/classic/export", r2 + "/export");
        check(fileExists(r2 + "/export/index.txt"), "invalid line keeps legacy index");
        remove((r2 + "/export/index.txt").c_str());

        // Side-file types: a folder where ui.w3dp belongs and a file where sound/
        // belongs are plain problems, not silent degradation.
        mkdir((r2 + "/classic/ui.w3dp").c_str(), 0777);
        check(writeFile(r2 + "/classic/sound", "not a folder"), "sound-as-file fixture");
        const auto typeProblems = datapaths::validateSideFiles(r2 + "/classic", "classic", "", r2);
        bool uiType = false, soundType = false;
        for (const auto& pr : typeProblems) {
            uiType |= pr.file == "ui.w3dp" && pr.wrongType;
            soundType |= pr.file == "sound" && pr.wrongType;
        }
        check(uiType, "ui.w3dp folder named as wrong type");
        check(soundType, "sound file named as wrong type");
        rmdir((r2 + "/classic/ui.w3dp").c_str());
        remove((r2 + "/classic/sound").c_str());
        datapaths::setChosenData(kDataRoot, "classic", "");
        setChosenVersion("classic");
    }


    // Added languages: lang/<locale>/ beside the base conversion, picked in
    // saves/game_language.txt, applied per file with base fallback.
    {
        const std::string lang = "save_paths_lang_tmp";
        const std::string classicDir = lang + "/classic";
        const std::string deDir = classicDir + "/lang/deDE";
        const std::string frDir = classicDir + "/lang/frFR";
        mkdir(lang.c_str(), 0777);
        mkdir(classicDir.c_str(), 0777);
        mkdir((classicDir + "/lang").c_str(), 0777);
        mkdir(deDir.c_str(), 0777);
        mkdir(frDir.c_str(), 0777);
        mkdir((lang + "/saves").c_str(), 0777);
        mkdir((lang + "/wrath").c_str(), 0777);
        rmdir((deDir + "/ui.w3dp").c_str());   // clean slate from any earlier run
        for (const char* pth : {"/classic/glue.txt", "/classic/spells.txt", "/classic/ui.w3dp",
                                "/classic/talents.txt", "/classic/questdb.bin",
                                "/classic/lang/deDE/glue.txt", "/classic/lang/deDE/spells.txt",
                                "/classic/lang/deDE/ui.w3dp", "/classic/lang/deDE/recipes.txt",
                                "/classic/lang/frFR/glue.txt", "/wrath/recipes.txt",
                                "/saves/game_language.txt"})
            remove((lang + pth).c_str());
        check(classify("game_language.txt") == Scope::Shared, "language pick shared");
        check(writeFile(classicDir + "/glue.txt", "# glue\nL\tenUS\n"), "base glue fixture");
        check(writeFile(classicDir + "/spells.txt", "EN"), "base spells fixture");
        check(writeFile(classicDir + "/ui.w3dp", "ENUI"), "base ui fixture");
        check(writeFile(classicDir + "/talents.txt", "ENTAL"), "base talents fixture");
        check(writeFile(classicDir + "/questdb.bin", "Q"), "shared questdb fixture");
        check(writeFile(deDir + "/glue.txt", "# glue\nL\tdeDE\n"), "de glue fixture");
        check(writeFile(deDir + "/spells.txt", "DE"), "de spells fixture");
        check(writeFile(deDir + "/ui.w3dp", "DEUI"), "de ui fixture");
        check(writeFile(deDir + "/recipes.txt", "DEREC"), "de-only recipes fixture");
        // A lang folder whose glue names another language is not that language.
        check(writeFile(frDir + "/glue.txt", "# glue\nL\tesES\n"), "mismatched fr glue fixture");
        datapaths::setChosenData(classicDir, "classic", "");
        check(datapaths::baseLanguage(lang) == "enUS", "base language from base glue");
        check(datapaths::installedLanguages(lang) ==
                  std::vector<std::string>({"enUS", "deDE"}),
              "installed: base + validated lang folder, mismatched folder excluded");
        // No pick saved: base language, base files (single-language installs unchanged).
        datapaths::initChosenLanguage(lang);
        check(datapaths::currentLanguage() == "enUS", "no pick runs base language");
        check(datapaths::dataFile("spells.txt", lang) == classicDir + "/spells.txt",
              "no pick reads base spells");
        // Pick deDE: its files win per file, missing ones fall back to the base copy,
        // shared files never come from lang/.
        check(writeFile(saveFile("game_language.txt", lang), "deDE\n"), "de pick fixture");
        datapaths::initChosenLanguage(lang);
        check(datapaths::currentLanguage() == "deDE", "de pick runs deDE");
        check(datapaths::dataFile("spells.txt", lang) == deDir + "/spells.txt", "de spells win");
        check(datapaths::dataFile("ui.w3dp", lang) == deDir + "/ui.w3dp", "de ui wins");
        check(datapaths::dataFile("glue.txt", lang) == deDir + "/glue.txt", "de glue wins");
        check(datapaths::dataFile("recipes.txt", lang) == deDir + "/recipes.txt",
              "file only in lang folder is read there");
        check(datapaths::dataFile("talents.txt", lang) == classicDir + "/talents.txt",
              "file missing from lang folder falls back to base");
        check(datapaths::dataFile("questdb.bin", lang) == classicDir + "/questdb.bin",
              "questdb stays shared");
        check(datapaths::dataFile("sound", lang) == classicDir + "/sound", "sound stays shared");
        // A file present only in the picked language is settled for validation, even
        // with a copy in the other version's folder; a wrong-kind lang copy is named.
        check(writeFile(lang + "/wrath/recipes.txt", "WREC"), "wrath recipes fixture");
        auto langProblems = datapaths::validateSideFiles(classicDir, "classic", "", lang);
        bool recipesProblem = false;
        for (const auto& pr : langProblems) recipesProblem |= pr.file == "recipes.txt";
        check(!recipesProblem, "lang-only file is not a wrong-folder problem");
        remove((deDir + "/ui.w3dp").c_str());
        mkdir((deDir + "/ui.w3dp").c_str(), 0777);
        langProblems = datapaths::validateSideFiles(classicDir, "classic", "", lang);
        bool uiType = false;
        for (const auto& pr : langProblems)
            uiType |= pr.file == "ui.w3dp" && pr.wrongType && pr.foundIn == deDir;
        check(uiType, "lang ui.w3dp folder named as wrong type");
        rmdir((deDir + "/ui.w3dp").c_str());
        check(writeFile(deDir + "/ui.w3dp", "DEUI"), "de ui restored");
        // The picker write: installed locales only, and it applies on the next start.
        check(!datapaths::setChosenLanguage("frFR", lang), "picker refuses uninstalled frFR");
        check(!datapaths::setChosenLanguage("xxYY", lang), "picker refuses unknown locale");
        check(readFile(saveFile("game_language.txt", lang)) == "deDE\n",
              "refused picks leave the saved pick alone");
        check(datapaths::setChosenLanguage("enUS", lang), "picker saves enUS");
        check(datapaths::currentLanguage() == "deDE", "running language unchanged until restart");
        check(datapaths::savedLanguage(lang) == "enUS", "saved pick is the pending language");
        check(datapaths::pendingLanguage() == "enUS", "pending language follows the switch write");
        datapaths::initChosenLanguage(lang);
        check(datapaths::currentLanguage() == "enUS", "restart applies the saved pick");
        check(datapaths::dataFile("spells.txt", lang) == classicDir + "/spells.txt",
              "base pick with no lang folder reads base files");
        // A pick that is not installed, and a garbage pick, both fall back to base.
        check(writeFile(saveFile("game_language.txt", lang), "ruRU\n"), "ru pick fixture");
        datapaths::initChosenLanguage(lang);
        check(datapaths::languageSelection().savedNotInstalled, "uninstalled pick flagged");
        check(datapaths::currentLanguage() == "enUS", "uninstalled pick runs base");
        check(datapaths::dataFile("spells.txt", lang) == classicDir + "/spells.txt",
              "uninstalled pick reads base files");
        check(writeFile(saveFile("game_language.txt", lang), "german please\n"), "garbage pick fixture");
        datapaths::initChosenLanguage(lang);
        check(datapaths::languageSelection().savedInvalid, "garbage pick flagged invalid");
        check(datapaths::currentLanguage() == "enUS", "garbage pick runs base");
        // Legacy root install: lang/ sits in the root beside the loose packs.
        mkdir((lang + "/lang").c_str(), 0777);
        mkdir((lang + "/lang/deDE").c_str(), 0777);
        check(writeFile(lang + "/lang/deDE/glue.txt", "# glue\nL\tdeDE\n"), "root de glue fixture");
        check(writeFile(lang + "/lang/deDE/spells.txt", "DE"), "root de spells fixture");
        check(writeFile(saveFile("game_language.txt", lang), "deDE\n"), "de pick again");
        datapaths::setChosenData(lang, "classic", "classic");
        datapaths::initChosenLanguage(lang);
        check(datapaths::currentLanguage() == "deDE", "root install runs picked language");
        check(datapaths::dataFile("spells.txt", lang) == lang + "/lang/deDE/spells.txt",
              "root install reads lang folder in the root");
        datapaths::setChosenData(kDataRoot, "classic", "");
        setChosenVersion("classic");
    }

    // Language pick file shapes + lang/ in the wrong place + a fresh Wrath start
    // filing classic's flat saves away.
    {
        const std::string r3 = "save_paths_lang2_tmp";
        const std::string classicDir = r3 + "/classic";
        mkdir(r3.c_str(), 0777);
        mkdir(classicDir.c_str(), 0777);
        mkdir((r3 + "/wrath").c_str(), 0777);
        mkdir((r3 + "/wrath/lang").c_str(), 0777);
        mkdir((r3 + "/wrath/lang/deDE").c_str(), 0777);
        mkdir((r3 + "/lang").c_str(), 0777);
        mkdir((r3 + "/lang/deDE").c_str(), 0777);
        mkdir((r3 + "/saves").c_str(), 0777);
        rmdir((r3 + "/saves/game_language.txt").c_str());
        for (const char* pth : {"/classic/glue.txt", "/classic/spells.txt", "/saves/game_language.txt",
                                "/wrath/lang/deDE/glue.txt", "/wrath/lang/deDE/spells.txt",
                                "/lang/deDE/glue.txt", "/lang/deDE/spells.txt"})
            remove((r3 + pth).c_str());
        check(writeFile(classicDir + "/glue.txt", "L\tenUS\n"), "lang2 base glue fixture");
        check(writeFile(classicDir + "/spells.txt", "EN"), "lang2 base spells fixture");
        // A language folder in the OTHER version's folder is never borrowed: deDE
        // there does not make deDE installed for classic.
        check(writeFile(r3 + "/wrath/lang/deDE/glue.txt", "L\tdeDE\n"), "wrath de glue fixture");
        check(writeFile(r3 + "/wrath/lang/deDE/spells.txt", "DE"), "wrath de spells fixture");
        datapaths::setChosenData(classicDir, "classic", "wrath");
        check(datapaths::installedLanguages(r3) == std::vector<std::string>({"enUS"}),
              "lang folder in wrath/ is not classic's language");
        check(writeFile(saveFile("game_language.txt", r3), "deDE\n"), "de pick, wrong folder");
        datapaths::initChosenLanguage(r3);
        check(datapaths::languageSelection().savedNotInstalled &&
              datapaths::currentLanguage() == "enUS",
              "pick whose lang folder is in wrath/ falls back to base, named");
        // The legacy half-moved classic borrow covers lang/ too: classic/ chosen,
        // side files and lang/ still loose in the root, no root packs.
        check(writeFile(r3 + "/lang/deDE/glue.txt", "L\tdeDE\n"), "root de glue fixture");
        check(writeFile(r3 + "/lang/deDE/spells.txt", "DE"), "root de spells fixture");
        datapaths::setChosenData(classicDir, "classic", "");
        check(datapaths::installedLanguages(r3) == std::vector<std::string>({"enUS", "deDE"}),
              "half-moved classic: root lang folder installed");
        datapaths::initChosenLanguage(r3);
        check(datapaths::currentLanguage() == "deDE", "half-moved classic runs root lang pick");
        check(datapaths::dataFile("spells.txt", r3) == r3 + "/lang/deDE/spells.txt",
              "half-moved classic reads root lang spells");
        // Pick file shapes, read like game_version.txt: BOM and UTF-16 hold the word;
        // an empty or blanks-only file is a broken pick, named, base runs.
        auto writeRaw = [](const std::string& path, const std::string& bytes) {
            FILE* f = fopen(path.c_str(), "wb");
            if (!f) return false;
            fwrite(bytes.data(), 1, bytes.size(), f);
            return fclose(f) == 0;
        };
        check(writeRaw(saveFile("game_language.txt", r3), "\xEF\xBB\xBF" "deDE\n"), "BOM pick fixture");
        datapaths::initChosenLanguage(r3);
        check(datapaths::currentLanguage() == "deDE" && !datapaths::languageSelection().savedInvalid,
              "UTF-8 BOM language pick read");
        check(datapaths::savedLanguage(r3) == "deDE", "savedLanguage reads BOM pick");
        check(writeRaw(saveFile("game_language.txt", r3),
                       std::string("\xFF\xFE" "d\0e\0D\0E\0\r\0\n\0", 14)), "UTF-16 pick fixture");
        datapaths::initChosenLanguage(r3);
        check(datapaths::currentLanguage() == "deDE" && !datapaths::languageSelection().savedInvalid,
              "UTF-16 language pick read");
        check(writeRaw(saveFile("game_language.txt", r3), ""), "empty pick fixture");
        datapaths::initChosenLanguage(r3);
        check(datapaths::languageSelection().savedInvalid && datapaths::currentLanguage() == "enUS",
              "empty language pick is named invalid, base runs");
        check(writeRaw(saveFile("game_language.txt", r3), "  \n"), "blanks pick fixture");
        datapaths::initChosenLanguage(r3);
        check(datapaths::languageSelection().savedInvalid, "blanks-only language pick is named invalid");
        remove(saveFile("game_language.txt", r3).c_str());
        datapaths::initChosenLanguage(r3);
        check(!datapaths::languageSelection().savedInvalid && datapaths::currentLanguage() == "enUS",
              "no language pick file is no pick, not an error");
        mkdir(saveFile("game_language.txt", r3).c_str(), 0777);
        datapaths::initChosenLanguage(r3);
        check(datapaths::languageSelection().savedInvalid, "folder where language pick belongs is named");
        rmdir(saveFile("game_language.txt", r3).c_str());
        datapaths::setChosenData(kDataRoot, "classic", "");
        setChosenVersion("classic");
    }
    {
        // A first Wrath start with only flat classic saves on the card: classic's
        // files are filed into saves/classic/, shared files stay, Wrath gets none
        // of classic's login.
        const std::string r4 = "save_paths_wrathfirst_tmp";
        mkdir(r4.c_str(), 0777);
        mkdir((r4 + "/saves").c_str(), 0777);
        for (const char* pth : {"/saves/login.cfg", "/saves/pad.txt", "/saves/game_version.txt",
                                "/saves/classic/login.cfg", "/saves/wrath/login.cfg", "/login.cfg"})
            remove((r4 + pth).c_str());
        check(writeFile(r4 + "/saves/login.cfg", "server=classic\n"), "flat classic login fixture");
        check(writeFile(r4 + "/saves/pad.txt", "lang=3\n"), "flat shared pad fixture");
        check(writeFile(r4 + "/saves/game_version.txt", "wrath\n"), "shared preference fixture");
        setChosenVersion("wrath");
        migrateKnownSaveFiles(r4);
        check(readFile(r4 + "/saves/classic/login.cfg") == "server=classic\n",
              "wrath first start files classic login away");
        check(!fileExists(r4 + "/saves/wrath/login.cfg"), "wrath does not inherit classic login");
        check(readFile(r4 + "/saves/pad.txt") == "lang=3\n", "shared pad stays flat on wrath start");
        check(readFile(r4 + "/saves/game_version.txt") == "wrath\n", "shared preference stays flat");
        check(versionFile("login.cfg", r4) == r4 + "/saves/wrath/login.cfg", "wrath login path is its own");
        setChosenVersion("classic");
        datapaths::setChosenData(kDataRoot, "classic", "");
    }

    {
        // BoundedLineReader: a file exactly at the byte cap is whole, not truncated;
        // a lone UTF-16 surrogate eats neither the next character nor its newline
        const std::string rp = "save_paths_reader_tmp.txt";
        check(writeFile(rp, "ab\ncd"), "reader fixture");
        FILE* rf = std::fopen(rp.c_str(), "rb");
        BoundedLineReader exact(rf, 5, 10);
        char lb[64];
        check(exact.next(lb, sizeof lb) && std::string(lb) == "ab\n", "exact-cap first line");
        check(exact.next(lb, sizeof lb) && std::string(lb) == "cd", "exact-cap last line without newline kept");
        check(!exact.next(lb, sizeof lb), "exact-cap EOF");
        std::fclose(rf);
        rf = std::fopen(rp.c_str(), "rb");
        BoundedLineReader over(rf, 4, 10);
        check(over.next(lb, sizeof lb) && std::string(lb) == "ab\n", "over-cap first line");
        check(!over.next(lb, sizeof lb), "past the cap: partial line dropped");
        std::fclose(rf);
        std::string u16 = "\xFF\xFE";
        auto unit = [&](unsigned u) { u16 += (char)(u & 0xFF); u16 += (char)(u >> 8); };
        unit(0xD800); unit('A'); unit('\n'); unit('b'); unit(0xDC00); unit('c');
        { FILE* wf = std::fopen(rp.c_str(), "wb"); check(wf != nullptr, "lone surrogate fixture"); std::fwrite(u16.data(), 1, u16.size(), wf); std::fclose(wf); }
        rf = std::fopen(rp.c_str(), "rb");
        BoundedLineReader sur(rf, 1024, 10);
        check(sur.next(lb, sizeof lb) && std::string(lb) == "?A\n", "lone high surrogate: next char and newline survive");
        check(sur.next(lb, sizeof lb) && std::string(lb) == "b?c", "lone low surrogate: neighbours survive");
        std::fclose(rf);
        // UTF-16 without a BOM whose first characters are non-ASCII (a Russian
        // note) still decodes, both byte orders; plain UTF-8 Russian stays plain
        for (int be = 0; be <= 1; ++be) {
            std::string nb;
            auto put = [&](unsigned u) {
                if (be) { nb += (char)(u >> 8); nb += (char)(u & 0xFF); }
                else { nb += (char)(u & 0xFF); nb += (char)(u >> 8); }
            };
            for (unsigned u : {0x0416u, 0x0443u, 0x043Au, 0x0020u, 0x043Du, 0x043Eu, 0x0442u, 0x0430u, 0x000Au})
                put(u);
            for (const char* q = "dist 3\n"; *q; ++q) put((unsigned char)*q);
            { FILE* wf = std::fopen(rp.c_str(), "wb"); check(wf != nullptr, "no-BOM UTF-16 fixture");
              std::fwrite(nb.data(), 1, nb.size(), wf); std::fclose(wf); }
            rf = std::fopen(rp.c_str(), "rb");
            BoundedLineReader nr(rf, 4096, 10);
            std::string line;
            check(nr.nextLine(line) && line.find("\xD0\x96") != std::string::npos,
                  "UTF-16 no BOM, non-ASCII first: note decodes");
            check(nr.nextLine(line) && line == "dist 3\n", "UTF-16 no BOM: the key line after it reads");
            std::fclose(rf);
        }
        check(writeFile(rp, "\xD0\x96\xD1\x83\xD0\xBA \xD0\xBD\xD0\xBE\xD1\x82\xD0\xB0\ndist 3\n"),
              "plain UTF-8 fixture");
        rf = std::fopen(rp.c_str(), "rb");
        BoundedLineReader pr(rf, 4096, 10);
        std::string line;
        check(pr.nextLine(line) && line.find("\xD0\x96") != std::string::npos, "plain UTF-8 Russian stays plain");
        check(pr.nextLine(line) && line == "dist 3\n", "plain UTF-8: key line reads");
        std::fclose(rf);
        // a line longer than the old 511-char login.cfg buffer reads whole
        check(writeFile(rp, (std::string(511, 'a') + "\nprotocol=8junk\n").c_str()), "long line fixture");
        rf = std::fopen(rp.c_str(), "rb");
        BoundedLineReader lr(rf, 4096, 10);
        check(lr.nextLine(line) && line.size() == 512, "511-char line reads whole, newline included");
        check(lr.nextLine(line) && line == "protocol=8junk\n", "the line after it is its own line");
        std::fclose(rf);
        // tab-separated plain text is not UTF-16 (the tab is not a high byte),
        // and drainTail returns everything past the caps, probed byte included
        check(writeFile(rp, "music\t7\nsfx\t3\nambience\t2\ndist\t3\n"), "tab-separated fixture");
        rf = std::fopen(rp.c_str(), "rb");
        BoundedLineReader tr(rf, 4096, 10);
        check(tr.nextLine(line) && line == "music\t7\n", "tab-separated line reads plain");
        check(tr.nextLine(line) && line == "sfx\t3\n", "tab-separated second line reads plain");
        std::fclose(rf);
        check(writeFile(rp, "0123456789abcdef"), "drain fixture");
        rf = std::fopen(rp.c_str(), "rb");
        BoundedLineReader dr(rf, 4, 10);
        check(!dr.nextLine(line) && dr.byteCapped() && line == "0123", "byte cap stops parsing mid-line");
        check(line + dr.drainTail() == "0123456789abcdef", "drainTail keeps the rest whole");
        std::fclose(rf);
        // UTF-16 at the cap: mid-unit and mid-surrogate-pair splits rejoin in the
        // tail instead of shifting every pair / garbling the character
        {
            std::string u = "\xFF\xFE";
            auto put = [&](unsigned x) { u += (char)(x & 0xFF); u += (char)(x >> 8); };
            for (unsigned x : {(unsigned)'a', (unsigned)'b', (unsigned)'\n', (unsigned)'c', (unsigned)'d', (unsigned)'\n'}) put(x);
            { FILE* wf = std::fopen(rp.c_str(), "wb"); check(wf != nullptr, "UTF-16 cap fixture");
              std::fwrite(u.data(), 1, u.size(), wf); std::fclose(wf); }
            rf = std::fopen(rp.c_str(), "rb");
            BoundedLineReader mid(rf, 9, 10);   // cap lands between c's two bytes
            check(mid.nextLine(line) && line == "ab\n", "UTF-16 cap: first line whole");
            check(!mid.nextLine(line) && mid.byteCapped(), "UTF-16 cap: mid-unit stops parsing");
            check(line + mid.drainTail() == "cd\n", "UTF-16 cap: tail pairs do not shift");
            std::fclose(rf);
            u = "\xFF\xFE";
            put('a'); put(0xD83D); put(0xDE00); put('\n'); put('b');
            { FILE* wf = std::fopen(rp.c_str(), "wb"); check(wf != nullptr, "UTF-16 surrogate cap fixture");
              std::fwrite(u.data(), 1, u.size(), wf); std::fclose(wf); }
            for (size_t cap : {(size_t)6, (size_t)7}) {   // cap after the high half / inside the low half
                rf = std::fopen(rp.c_str(), "rb");
                BoundedLineReader sp(rf, cap, 10);
                check(!sp.nextLine(line) && sp.byteCapped() && line == "a", "UTF-16 surrogate cap: partial line");
                check(line + sp.drainTail() == "a\xF0\x9F\x98\x80\nb", "UTF-16 surrogate cap: pair rejoins whole");
                std::fclose(rf);
            }
        }
        remove(rp.c_str());
    }
    std::printf("save_paths: %u checks, %u failures\n", count, failed);
    return failed != 0;
}
