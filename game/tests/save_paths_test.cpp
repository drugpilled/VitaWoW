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
                          "/saves/export/X.wchar", "/saves/bars_offline_x_r5c9.txt", "/bars_offline_x_r5c9.txt"})
        remove((root + p).c_str());

    check(writeFile(root + "/pad.txt", "lang=1\n"), "legacy pad fixture");
    check(writeFile(root + "/login.cfg", "server=s\n"), "legacy login fixture");
    check(writeFile(root + "/offline/profile.w3d", "PROFILE"), "legacy profile fixture");
    check(writeFile(root + "/offline/profile.w3d.bak", "BAK"), "legacy profile bak fixture");
    check(writeFile(root + "/offline/party.w3nn", "PARTY"), "legacy party fixture");
    check(writeFile(root + "/export/index.txt", "X.wchar\n"), "legacy export index fixture");
    check(writeFile(root + "/export/X.wchar", "WCHAR"), "legacy export fixture");
    // both exist: the new file must win and the old one stay untouched
    ensureSaveDir(root);
    check(writeFile(saveFile("offline_realm.conf", root), "new\n"), "new realm fixture");
    check(writeFile(root + "/offline_realm.conf", "old\n"), "old realm fixture");

    migrateKnownSaveFiles(root);
    check(readFile(saveFile("pad.txt", root)) == "lang=1\n", "pad.txt adopted with content");
    check(!fileExists(root + "/pad.txt"), "pad.txt moved, not copied");
    check(readFile(saveFile("login.cfg", root)) == "server=s\n", "login.cfg adopted");
    check(readFile(saveFile("profile.w3d", root)) == "PROFILE", "offline profile adopted");
    check(readFile(saveFile("profile.w3d.bak", root)) == "BAK", "profile backup adopted");
    check(readFile(saveFile("party.w3nn", root)) == "PARTY", "party model adopted");
    check(readFile(exportFile("index.txt", root)) == "X.wchar\n", "export index adopted");
    check(readFile(exportFile("X.wchar", root)) == "WCHAR", "listed export adopted");
    check(readFile(saveFile("offline_realm.conf", root)) == "new\n", "new file wins over legacy");
    check(readFile(root + "/offline_realm.conf") == "old\n", "legacy file left untouched when new exists");

    // Idempotent: a second pass changes nothing and loses nothing.
    migrateKnownSaveFiles(root);
    check(readFile(saveFile("profile.w3d", root)) == "PROFILE", "second migration is a no-op");

    // Per-character layout adopted at its use site (scoped name in the old root).
    check(writeFile(root + "/bars_offline_x_r5c9.txt", "bar\n"), "legacy layout fixture");
    check(migrateSaveFile(saveFile("bars_offline_x_r5c9.txt", root), root + "/bars_offline_x_r5c9.txt"),
          "layout adopted into saves/");
    check(readFile(saveFile("bars_offline_x_r5c9.txt", root)) == "bar\n", "layout content preserved");
    check(!migrateSaveFile(saveFile("bars_offline_x_r5c9.txt", root), root + "/bars_offline_x_r5c9.txt"),
          "layout adoption is one-time");

    std::printf("save_paths: %u checks, %u failures\n", count, failed);
    return failed != 0;
}
