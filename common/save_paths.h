// save_paths.h — one folder for everything the player owns: saved layouts (hotbars, companion
// keys, quest watch), offline saves (profile, party model, character exports) and saved settings
// (pad.txt, login.cfg, realm rules). They used to be scattered over the data root
// (ux0:data/wowvita/), an offline/ subfolder and an export/ subfolder, mixed in with the converted
// game data packs, caches and logs — hard to back up and easy to delete by accident. Now they all
// live under saves/ (ux0:data/wowvita/saves/): shared settings flat in saves/, per-version files
// in saves/classic/ or saves/wrath/ (classic exports in saves/classic/export/). Only player files
// go there: converted data stays with its version's packs (datapaths below), logs and diagnostics
// stay at the root.
//
// Migration: a file still in its old location is moved into saves/ the first time it is needed
// (migrateSaveFile / migrateKnownSaveFiles), following the legacy-adoption pattern of #151. If
// both old and new exist, the new one wins and the old one is left untouched — nothing is ever
// overwritten. The one exception is the character-export index: when the destination index
// already exists, the old index's entries are merged into it (deduplicated) and the old index
// removed, so exports whose files were moved are never stranded unlisted. Per-character files
// whose names are not known ahead of time (bars_<key>.txt,
// quests_followed_<guid>.txt, export/<name>.*) migrate at their use site, since the platform has
// no directory listing. Pure path logic + stdio, so the PC test drives it.
//
// Settings save where they apply (docs/GAME_VERSIONS.md): what means the same in both game
// versions stays shared in saves/ (pad.txt — display/input/interface; game_version.txt — the
// picker preference itself). What belongs to one version lives in saves/classic/ or
// saves/wrath/: login.cfg (server/account/realm/character), per-character hotbars and quest
// watch, and the offline world (classic-only: profile, party, realm rules, exports). Existing
// flat saves/ files are all classic by construction and migrate into saves/classic/ the same
// safe way; a Wrath install starts with its own saves/wrath/ and never reads classic's.
#pragma once
#include <cstdio>
#include <string>
#include <sys/stat.h>
#include <vector>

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

// Which game version is running, as the word its saves folder uses ("classic" / "wrath").
// Startup records it once the data is detected (setChosenVersion); classic is the default, so
// every existing install resolves exactly as before.
inline std::string& chosenVersionWord() {
    static std::string word = "classic";
    return word;
}
inline void setChosenVersion(const std::string& word) {
    if (word == "classic" || word == "wrath") chosenVersionWord() = word;
}
// Legacy flat/root player files are all classic by construction. Only a classic run adopts
// them into saves/classic/; a Wrath run leaves them exactly where they are (they are not its
// files, and adopting them would steal classic's state into the wrong version).
inline bool runningClassic() { return chosenVersionWord() == "classic"; }
inline std::string versionSaveDirFor(const std::string& word, const std::string& root = kDataRoot) {
    return saveDir(root) + "/" + word;
}
inline std::string versionSaveDir(const std::string& root = kDataRoot) {
    return versionSaveDirFor(chosenVersionWord(), root);
}
// A per-version player file in the running version's folder: saves/classic/login.cfg etc.
inline std::string versionFile(const std::string& name, const std::string& root = kDataRoot) {
    return versionSaveDir(root) + "/" + name;
}
inline std::string versionExportDir(const std::string& root = kDataRoot) {
    return versionSaveDir(root) + "/export";
}

// Settings save where they apply: shared files mean the same in both versions; everything
// else belongs to the version that wrote it. Unknown names are per-version — the safe side,
// since a version-specific file shared by accident corrupts the other version's state, while
// a shared file split by accident only means setting it twice.
enum class Scope { Shared, PerVersion };
inline Scope classify(const std::string& name) {
    if (name == "pad.txt" || name == "game_version.txt") return Scope::Shared;
    // Per-version, for the record: login.cfg, bars_<key>.txt, companion_keys_<key>.txt,
    // quests_followed_<guid>.txt, transport_cache.txt, the offline files, export/.
    return Scope::PerVersion;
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
inline void ensureVersionSaveDir(const std::string& root = kDataRoot) {
    ensureSaveDir(root);
    mkdir(versionSaveDir(root).c_str(), 0777);
}
inline void ensureVersionExportDir(const std::string& root = kDataRoot) {
    ensureVersionSaveDir(root);
    mkdir(versionExportDir(root).c_str(), 0777);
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

inline bool readWholeFile(const std::string& path, std::string& out) {
    FILE* r = fopen(path.c_str(), "rb");
    if (!r) return false;
    char buf[512];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, r)) > 0) out.append(buf, n);
    return fclose(r) == 0;
}

// The valid entries of an export index (one file name per line), in order.
inline std::vector<std::string> exportIndexEntries(const std::string& idx) {
    std::vector<std::string> entries;
    size_t at = 0;
    while (at < idx.size()) {
        size_t e = idx.find('\n', at);
        if (e == std::string::npos) e = idx.size();
        std::string file = idx.substr(at, e - at);
        at = e + 1;
        while (!file.empty() && (file.back() == '\r' || file.back() == ' ')) file.pop_back();
        if (file.empty() || file.find('/') != std::string::npos || file.find("..") != std::string::npos) continue;
        entries.push_back(file);
    }
    return entries;
}

// Move an export index into place, merging instead of stranding it when the destination index
// already exists: destination-wins would move the listed export files but leave the old index
// behind, so the destination index would never list them and the imports would be invisible.
// Entries the destination does not list yet are appended (deduplicated, order kept; the
// destination's own lines are untouched), then the old index is removed. On any read/write
// failure the old index is left where it is, so a later run can retry the merge.
inline bool migrateExportIndex(const std::string& newPath, const std::string& legacyPath) {
    if (newPath == legacyPath || !fileExists(legacyPath)) return false;
    if (!fileExists(newPath)) return migrateSaveFile(newPath, legacyPath);
    std::string dest, legacy;
    if (!readWholeFile(newPath, dest) || !readWholeFile(legacyPath, legacy)) return false;
    std::vector<std::string> seen = exportIndexEntries(dest);
    std::string additions;
    for (const std::string& file : exportIndexEntries(legacy)) {
        bool known = false;
        for (const std::string& s : seen) known |= s == file;
        if (known) continue;
        seen.push_back(file);
        additions += file + "\n";
    }
    if (!additions.empty()) {
        FILE* w = fopen(newPath.c_str(), "ab");
        if (!w) return false;
        bool ok = true;
        if (!dest.empty() && dest.back() != '\n') ok = fputc('\n', w) != EOF;
        ok = ok && fwrite(additions.data(), 1, additions.size(), w) == additions.size();
        ok = fclose(w) == 0 && ok;
        if (!ok) return false;   // old index stays; the retry deduplicates what did land
    }
    return remove(legacyPath.c_str()) == 0;
}

// Move every export an index lists (plus its side files) from one export folder to another,
// then the index itself (merged when the destination already has one, above).
inline void migrateExportFolder(const std::string& destDir, const std::string& legacyDir) {
    if (destDir == legacyDir) return;
    std::string idx;
    if (readWholeFile(legacyDir + "/index.txt", idx)) {
        for (const std::string& file : exportIndexEntries(idx)) {
            for (const char* ext : {"", ".done", ".bad"})
                migrateSaveFile(destDir + "/" + file + ext, legacyDir + "/" + file + ext);
            // Rewarded-quest and known-taxi side files are <name>.rewarded / <name>.taxi — NOT
            // <name>.wchar.rewarded: the index lists <name>.wchar, so strip that suffix first.
            std::string base = file;
            if (base.size() > 6 && base.compare(base.size() - 6, 6, ".wchar") == 0) base.resize(base.size() - 6);
            for (const char* ext : {".rewarded", ".taxi"})
                migrateSaveFile(destDir + "/" + base + ext, legacyDir + "/" + base + ext);
        }
    }
    migrateExportIndex(destDir + "/index.txt", legacyDir + "/index.txt");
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
    // Character exports: the index is fixed-name; the .wchar files it lists migrate with it
    // (root export/ -> saves/export/, index merged if saves/export/ already has one).
    migrateExportFolder(exportDir(root), root + "/export");
    // Settings save where they apply: per-version files that used to sit flat in saves/ move
    // into saves/classic/ — everything converted/written before the split is classic. Shared
    // files (pad.txt) stay. Same safe rule: destination wins, nothing overwritten. This runs
    // whichever version is starting, so a first Wrath start still files classic's saves away
    // correctly and then writes its own under saves/wrath/.
    ensureVersionSaveDir(root);   // (the running version's folder; classic/ is made by the moves)
    const std::string classicDir = versionSaveDirFor("classic", root);
    for (const char* name : {"login.cfg", "offline_realm.conf", "offline_social_aggro_off.txt",
                             "offline_durability_off.txt", "offline_party.txt", "profile.w3d",
                             "profile.w3d.bak", "profile.w3d.corrupt", "profile.w3d.corrupt.bak",
                             "profile_lite.w3d", "profile_lite.w3d.bak", "profile_lite.w3d.corrupt",
                             "profile_lite.w3d.corrupt.bak", "party.w3nn"})
        migrateSaveFile(classicDir + "/" + name, saveFile(name, root));
    // Character exports are classic offline imports: saves/export/ -> saves/classic/export/
    // (index merged if saves/classic/export/ already has one, so moved exports stay listed).
    migrateExportFolder(classicDir + "/export", exportDir(root));
}

}  // namespace savepaths

// Converted-data side files (ui.w3dp, questdb.bin, spells.txt, sound/, sky.txt, ...): they belong
// with the chosen version's packs — ux0:data/wowvita/classic/ or .../wrath/ in the canonical
// layout, the data root itself in a legacy root install. Startup records the folder the chosen
// version's packs were found in, which version that is, and which version the root packs belong
// to (setChosenData); dataFile() then reads from the chosen folder.
//
// No silent borrowing across versions: a side file missing from the chosen folder but present
// somewhere else is an error, never quietly used — borrowing it would mask exactly the missing
// or misplaced file that needs fixing, and most side files carry no version tag to prove they
// belong to the running version. The one allowed borrow is the legacy half-moved classic
// install: classic chosen from classic/, side files still loose in the root, and the root
// packs are classic-tagged or there are no root packs at all. Wrath never borrows from the
// root or classic/; classic never borrows when the root packs are Wrath's (or unreadable /
// unknown — unprovable is not classic). A legacy root install (either version) reads its own
// root files, which is not borrowing. validateSideFiles() below is the startup check that
// turns "exists in the wrong folder, missing from the chosen one" into a plain error naming
// the file and both folders; a file absent everywhere is not an error here (several tables
// are optional, and their absence already degrades visibly at their use site).
// Player files are NOT here: player files live under saves/ (shared settings) and
// saves/classic|wrath/ (per-version) — see docs/GAME_VERSIONS.md.
namespace datapaths {

inline std::string& chosenDir() {
    static std::string dir = savepaths::kDataRoot;
    return dir;
}
// Which version the root packs belong to, as a word: "classic", "wrath", "unknown"
// (unreadable or unknown-tagged root packs), or "" when there are no root packs.
inline std::string& rootVersionWord() {
    static std::string word;
    return word;
}
inline void setChosenDataDir(const std::string& dir) { chosenDir() = dir; }
// Record the chosen data in one place: its folder, its version ("classic" / "wrath", also
// the per-version saves folder), and the root packs' version word (above).
inline void setChosenData(const std::string& dir, const std::string& versionWord,
                          const std::string& rootWord) {
    chosenDir() = dir;
    savepaths::setChosenVersion(versionWord);
    rootVersionWord() = rootWord;
}

// May a foldered install read a side file loose in the root? Only the legacy half-moved
// classic case above. Pure, so the tests drive the whole matrix.
inline bool rootBorrowAllowed(const std::string& chosenVersion, const std::string& dir,
                              const std::string& root, const std::string& rootVersion) {
    if (dir == root) return false;   // root chosen: root files are its own, not a borrow
    return chosenVersion == "classic" && (rootVersion.empty() || rootVersion == "classic");
}
inline bool rootBorrowAllowed(const std::string& root = savepaths::kDataRoot) {
    return rootBorrowAllowed(savepaths::chosenVersionWord(), chosenDir(), root, rootVersionWord());
}

// Does this converted-data file (or folder, e.g. "sound") exist? fopen first: on the Vita the
// platform layer maps fopen/open/mkdir/remove/rename (and stat, platform/src/paths.cpp) from
// the game's sdmc:/ paths to ux0:data/..., and a bare stat() here once bypassed that mapping,
// which silently killed the root fallback for side files. fopen alone cannot prove a folder
// exists on every libc, so stat (also wrapped) is the second check, for folders.
inline bool pathExists(const std::string& path) {
    if (FILE* f = fopen(path.c_str(), "rb")) { fclose(f); return true; }
    struct stat st;
    return stat(path.c_str(), &st) == 0;
}

// The path to read a converted-data file (or folder, e.g. "sound") from: the chosen version's
// folder when the file is there, else the data root only when borrowing it is allowed
// (above), else the chosen folder — so a refused borrow reads as "missing from its home"
// and validateSideFiles() has already named the wrong-folder copy at startup.
inline std::string dataFile(const std::string& name, const std::string& root = savepaths::kDataRoot) {
    const std::string& dir = chosenDir();
    if (dir == root) return root + "/" + name;
    const std::string inVersion = dir + "/" + name;
    if (pathExists(inVersion)) return inVersion;
    if (rootBorrowAllowed(root)) {
        const std::string inRoot = root + "/" + name;
        if (pathExists(inRoot)) return inRoot;
    }
    return inVersion;
}

// Every converted side file the client reads through dataFile() (keep in step with its call
// sites). spellidx.txt is classic-only — it feeds the classic offline world, which Wrath
// does not have — so a Wrath install is never faulted for lacking it beside classic's copy.
inline std::vector<std::string> knownSideFiles(const std::string& chosenVersion) {
    std::vector<std::string> files = {
        "ui.w3dp", "ui_maps.w3dp", "questdb.bin", "glue.txt", "factions.txt", "talents.txt",
        "skills.txt", "locks.txt", "taxi.txt", "transports.txt", "safelocs.txt", "spells.txt",
        "spelldesc.bin", "recipes.txt", "areatriggers.txt", "emotes.txt", "sky.txt", "sound",
        "sound/cinematics.txt", "lang_enUS.txt", "lang_ruRU.txt", "lang_esES.txt",
        "lang_deDE.txt", "lang_frFR.txt"};
    if (chosenVersion == "classic") files.push_back("spellidx.txt");
    return files;
}

// One side file in the wrong place: present in foundIn, missing from expectedDir.
struct SideFileProblem {
    std::string file;
    std::string foundIn;      // folder holding the copy that must not be borrowed
    std::string expectedDir;  // the chosen version's folder, where it belongs
};

// The startup check: every known side file missing from the chosen folder (and not an
// allowed root borrow) but present in the root, classic/ or wrath/ is a problem. Absent
// everywhere is not. A chosen folder outside the data root (the bundled test pack) is
// exempt: it has no side files of its own to be missing.
inline std::vector<SideFileProblem> validateSideFiles(const std::string& dir,
                                                      const std::string& chosenVersion,
                                                      const std::string& rootVersion,
                                                      const std::string& root = savepaths::kDataRoot) {
    std::vector<SideFileProblem> problems;
    const std::string places[] = {root, root + "/classic", root + "/wrath"};
    bool chosenIsPlace = false;
    for (const std::string& place : places) chosenIsPlace |= dir == place;
    if (!chosenIsPlace) return problems;
    const bool borrow = rootBorrowAllowed(chosenVersion, dir, root, rootVersion);
    for (const std::string& file : knownSideFiles(chosenVersion)) {
        if (pathExists(dir + "/" + file)) continue;
        if (borrow && pathExists(root + "/" + file)) continue;   // legacy half-moved classic
        for (const std::string& place : places) {
            if (place == dir) continue;
            if (pathExists(place + "/" + file)) {
                problems.push_back({file, place, dir});
                break;   // one wrong folder named per file is enough to fix it
            }
        }
    }
    return problems;
}
inline std::vector<SideFileProblem> validateSideFiles(const std::string& root = savepaths::kDataRoot) {
    return validateSideFiles(chosenDir(), savepaths::chosenVersionWord(), rootVersionWord(), root);
}

}  // namespace datapaths
