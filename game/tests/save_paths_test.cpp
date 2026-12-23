// save_paths_test.cpp — layouts, offline saves and settings live in one saves/ folder, and
// pre-consolidation files are adopted into it without loss (new file wins, old left untouched).
#include "../../common/save_paths.h"

#include <cstdio>
#include <string>
#include <sys/stat.h>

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

    std::printf("save_paths: %u checks, %u failures\n", count, failed);
    return failed != 0;
}
