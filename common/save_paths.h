// save_paths.h — one folder for everything the player owns: saved layouts (hotbars, companion
// keys, quest watch), offline saves (profile, party model, character exports) and saved settings
// (pad.txt, login.cfg, realm rules). They used to be scattered over the data root
// (ux0:data/wowvita/), an offline/ subfolder and an export/ subfolder, mixed in with the converted
// game data packs, caches and logs — hard to back up and easy to delete by accident. Now they all
// live under saves/ (ux0:data/wowvita/saves/, exports in saves/export/), and only player files go
// there: converted data, caches, logs and diagnostics stay where they were.
//
// Migration: a file still in its old location is moved into saves/ the first time it is needed
// (migrateSaveFile / migrateKnownSaveFiles), following the legacy-adoption pattern of #151. If
// both old and new exist, the new one wins and the old one is left untouched — nothing is ever
// overwritten. Per-character files whose names are not known ahead of time (bars_<key>.txt,
// quests_followed_<guid>.txt, export/<name>.*) migrate at their use site, since the platform has
// no directory listing. Pure path logic + stdio, so the PC test drives it.
#pragma once
#include <cstdio>
#include <string>
#include <sys/stat.h>

namespace savepaths {

constexpr const char* kDataRoot = "sdmc:/3ds/w3dproto";   // ux0:data/wowvita on the Vita

inline std::string saveDir(const std::string& root = kDataRoot) { return root + "/saves"; }
inline std::string exportDir(const std::string& root = kDataRoot) { return saveDir(root) + "/export"; }
inline std::string saveFile(const std::string& name, const std::string& root = kDataRoot) {
    return saveDir(root) + "/" + name;
}
inline std::string exportFile(const std::string& name, const std::string& root = kDataRoot) {
    return exportDir(root) + "/" + name;
}

inline bool fileExists(const std::string& path) {
    if (FILE* f = fopen(path.c_str(), "rb")) { fclose(f); return true; }
    return false;
}

// Create root/saves (and root itself). Safe to call repeatedly; mkdir of an existing dir fails
// harmlessly. On the Vita the platform layer maps sdmc:/3ds/w3dproto to ux0:data/wowvita.
inline void ensureSaveDir(const std::string& root = kDataRoot) {
    mkdir("sdmc:/3ds", 0777);
    mkdir(root.c_str(), 0777);
    mkdir(saveDir(root).c_str(), 0777);
}
inline void ensureExportDir(const std::string& root = kDataRoot) {
    ensureSaveDir(root);
    mkdir(exportDir(root).c_str(), 0777);
}

// Move one legacy file into place: only when the new file does not exist yet (new wins, old left
// untouched) and the legacy one does. Returns true when moved.
inline bool migrateSaveFile(const std::string& newPath, const std::string& legacyPath) {
    if (newPath == legacyPath || fileExists(newPath) || !fileExists(legacyPath)) return false;
    const size_t slash = newPath.rfind('/');
    if (slash != std::string::npos) {
        // create the destination folder chain one level at a time (saves/, saves/export/)
        for (size_t at = newPath.find('/', 1); at != std::string::npos && at < slash; at = newPath.find('/', at + 1))
            mkdir(newPath.substr(0, at).c_str(), 0777);
        mkdir(newPath.substr(0, slash).c_str(), 0777);
    }
    return rename(legacyPath.c_str(), newPath.c_str()) == 0;
}

// Every fixed-name player file, moved from its old location into saves/. Idempotent; call early
// (before settings/saves are first read) and anywhere a category is first touched.
inline void migrateKnownSaveFiles(const std::string& root = kDataRoot) {
    ensureSaveDir(root);
    ensureExportDir(root);
    // Saved settings (were in the data root)
    for (const char* name : {"pad.txt", "login.cfg", "offline_realm.conf", "offline_social_aggro_off.txt",
                             "offline_durability_off.txt", "offline_party.txt"})
        migrateSaveFile(saveFile(name, root), root + "/" + name);
    // Offline saves (were in offline/)
    for (const char* name : {"profile.w3d", "profile.w3d.bak", "profile.w3d.corrupt", "profile.w3d.corrupt.bak",
                             "profile_lite.w3d", "profile_lite.w3d.bak", "profile_lite.w3d.corrupt",
                             "profile_lite.w3d.corrupt.bak", "party.w3nn"})
        migrateSaveFile(saveFile(name, root), root + "/offline/" + name);
    // Character exports: the index is fixed-name; the .wchar files it lists migrate with it.
    const std::string legacyIndex = root + "/export/index.txt";
    std::string idx;
    if (FILE* r = fopen(legacyIndex.c_str(), "rb")) {
        char buf[512];
        size_t n;
        while ((n = fread(buf, 1, sizeof buf, r)) > 0) idx.append(buf, n);
        fclose(r);
    }
    size_t at = 0;
    while (at < idx.size()) {
        size_t e = idx.find('\n', at);
        if (e == std::string::npos) e = idx.size();
        std::string file = idx.substr(at, e - at);
        at = e + 1;
        while (!file.empty() && (file.back() == '\r' || file.back() == ' ')) file.pop_back();
        if (file.empty() || file.find('/') != std::string::npos || file.find("..") != std::string::npos) continue;
        migrateSaveFile(exportFile(file, root), root + "/export/" + file);
        migrateSaveFile(exportFile(file + ".done", root), root + "/export/" + file + ".done");
        migrateSaveFile(exportFile(file + ".bad", root), root + "/export/" + file + ".bad");
    }
    migrateSaveFile(exportFile("index.txt", root), legacyIndex);
}

}  // namespace savepaths

// Converted-data side files (ui.w3dp, questdb.bin, spells.txt, sound/, sky.txt, ...): they belong
// with the chosen version's packs — ux0:data/wowvita/classic/ or .../wrath/ in the canonical
// layout, the data root itself in a legacy classic install. Startup records the folder the
// chosen version's packs were found in (setChosenDataDir); dataFile() then looks there first
// and falls back to the root, so a foldered install whose side files are still in the root (or
// the reverse) keeps working, and a legacy root install resolves exactly as before. Player
// files are NOT here: saves/ stays shared at the root (see docs/GAME_VERSIONS.md).
namespace datapaths {

inline std::string& chosenDir() {
    static std::string dir = savepaths::kDataRoot;
    return dir;
}
inline void setChosenDataDir(const std::string& dir) { chosenDir() = dir; }

inline bool pathExists(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

// The path to read a converted-data file (or folder, e.g. "sound") from: the chosen version's
// folder when the file is there, else the data root when it is there, else the chosen folder
// (so "not found" messages name the canonical home).
inline std::string dataFile(const std::string& name, const std::string& root = savepaths::kDataRoot) {
    const std::string& dir = chosenDir();
    if (dir == root) return root + "/" + name;
    const std::string inVersion = dir + "/" + name;
    if (pathExists(inVersion)) return inVersion;
    const std::string inRoot = root + "/" + name;
    if (pathExists(inRoot)) return inRoot;
    return inVersion;
}

}  // namespace datapaths
