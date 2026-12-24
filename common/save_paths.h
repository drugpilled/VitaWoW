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
// overwritten — except that an empty destination adopts a non-empty legacy file, and a legacy
// file shadowed by a different destination is named in migrationProblems() instead of being
// silently ignored. The character-export index merges instead: when the destination index
// already exists, the old index's entries are merged into it (deduplicated) and the old index
// removed only once every file it lists has settled in the destination, so exports are never
// stranded unlisted. Player-file writes are checked and atomic (writeFileAtomic). Per-character files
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
    // migrateKnownSaveFiles() consults this for the flat-to-classic move, so the split
    // has one definition; unknown names stay per-version (the safe side, above).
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

// What a path is, when it is there at all. Existence alone is not enough: a folder where
// a file belongs (or a file where sound/ belongs) passes fopen/stat on some libcs and then
// degrades silently at the use site, so type is checked where it matters.
inline bool pathIsDirectory(const std::string& path) {
    struct stat st;
    return stat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}
inline bool pathIsFile(const std::string& path) {
    struct stat st;
    if (stat(path.c_str(), &st) == 0) return S_ISREG(st.st_mode);
    return fileExists(path);   // stat unavailable for it: fopen is the evidence there is
}
inline long fileSize(const std::string& path) {   // -1: absent or not a plain file
    struct stat st;
    if (stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) return -1;
    return (long)st.st_size;
}

// Migration trouble is recorded, not swallowed: a file that could not move, or a legacy
// file shadowed by a different destination, is named here (deduplicated) for the log and
// the login-screen notice. Silent migration failure plus the first destination write used
// to seal the loss in; now the player at least hears about it and the legacy file stays.
inline std::vector<std::string>& migrationProblems() {
    static std::vector<std::string> problems;
    return problems;
}
inline void noteMigrationProblem(const std::string& problem) {
    for (const std::string& p : migrationProblems())
        if (p == problem) return;
    migrationProblems().push_back(problem);
}

inline bool readWholeFile(const std::string& path, std::string& out) {
    FILE* r = fopen(path.c_str(), "rb");
    if (!r) return false;
    char buf[512];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, r)) > 0) out.append(buf, n);
    // A short read is an error, not a shorter file: merging a truncated export index and
    // then deleting the legacy one would strand every entry past the truncation.
    const bool ok = ferror(r) == 0;
    return fclose(r) == 0 && ok;
}

// Checked, atomic player-file write: the new contents go to <path>.tmp, are flushed and
// closed with every step checked, then renamed over the destination. A failed or
// interrupted write therefore never truncates the previous good file (the old unchecked
// "wb" writes did exactly that). Rename-over is tried first; where the platform refuses
// to rename over an existing file, the old file steps aside to <path>.old first and is
// removed once the new one is in place — recoverAtomicWrite() below puts it back if
// power died in between. Returns false, leaving the destination untouched, on any failure.
inline bool writeFileAtomic(const std::string& path, const std::string& data) {
    const size_t slash = path.rfind('/');
    if (slash != std::string::npos) {
        for (size_t at = path.find('/', 1); at != std::string::npos && at < slash; at = path.find('/', at + 1))
            mkdir(path.substr(0, at).c_str(), 0777);
        mkdir(path.substr(0, slash).c_str(), 0777);
    }
    if (pathIsDirectory(path)) return false;
    const std::string tmp = path + ".tmp";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) return false;
    bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
    ok = fflush(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok) { remove(tmp.c_str()); return false; }
    if (rename(tmp.c_str(), path.c_str()) == 0) return true;
    if (!fileExists(path) && !pathIsDirectory(path)) { remove(tmp.c_str()); return false; }
    const std::string old = path + ".old";
    remove(old.c_str());
    if (rename(path.c_str(), old.c_str()) != 0) { remove(tmp.c_str()); return false; }
    if (rename(tmp.c_str(), path.c_str()) != 0) {
        rename(old.c_str(), path.c_str());   // put the previous file back
        remove(tmp.c_str());
        return false;
    }
    remove(old.c_str());
    return true;
}
// The other half of writeFileAtomic: if a previous atomic write died with the old file
// stepped aside (<path>.old) and nothing (or an empty file) in place, put the old file
// back. If a good destination is in place, the stepped-aside copy is stale and goes.
inline void recoverAtomicWrite(const std::string& path) {
    const std::string old = path + ".old";
    if (!pathIsFile(old)) return;
    if (fileSize(path) > 0) { remove(old.c_str()); return; }
    remove(path.c_str());   // absent, or an empty shell the interrupted write left
    rename(old.c_str(), path.c_str());
}

// Move one legacy file into place. The destination wins when it holds anything, and the
// legacy file is left untouched — but not silently when the two differ: that is a newer
// or better legacy file being shadowed (a rollback's flat saves, say), and it is named in
// migrationProblems(). An empty destination does not shadow a non-empty legacy file: an
// empty login.cfg/profile left by an interrupted write adopts the good legacy copy
// instead of starting fresh over it. Returns true when moved.
inline bool migrateSaveFile(const std::string& newPath, const std::string& legacyPath) {
    if (newPath == legacyPath) return false;
    recoverAtomicWrite(newPath);
    if (!fileExists(legacyPath) && !pathIsDirectory(legacyPath)) return false;
    if (pathIsDirectory(legacyPath) || pathIsDirectory(newPath)) {
        noteMigrationProblem(legacyPath + " could not be moved to " + newPath +
                             ": one of them is a folder, not a file");
        return false;
    }
    if (fileExists(newPath)) {
        if (fileSize(newPath) == 0 && fileSize(legacyPath) > 0) {
            remove(newPath.c_str());   // the empty shell gives way to the good legacy file
        } else {
            std::string dest, legacy;
            if (fileSize(newPath) != fileSize(legacyPath) ||
                (readWholeFile(newPath, dest) && readWholeFile(legacyPath, legacy) && dest != legacy))
                noteMigrationProblem(legacyPath + " was not adopted: " + newPath +
                                     " already exists and differs; the older file is kept where it is");
            return false;
        }
    }
    const size_t slash = newPath.rfind('/');
    if (slash != std::string::npos) {
        // create the destination folder chain one level at a time (saves/, saves/export/)
        for (size_t at = newPath.find('/', 1); at != std::string::npos && at < slash; at = newPath.find('/', at + 1))
            mkdir(newPath.substr(0, at).c_str(), 0777);
        mkdir(newPath.substr(0, slash).c_str(), 0777);
    }
    if (rename(legacyPath.c_str(), newPath.c_str()) != 0) {
        noteMigrationProblem(legacyPath + " could not be moved to " + newPath +
                             "; it is kept where it is and will be retried next start");
        return false;
    }
    return true;
}

// Is the destination already holding exactly the legacy file's contents? Then the legacy
// copy is redundant and an index merge may retire it; anything else must not be deleted.
inline bool sameFileContents(const std::string& a, const std::string& b) {
    if (fileSize(a) < 0 || fileSize(a) != fileSize(b)) return false;
    std::string x, y;
    return readWholeFile(a, x) && readWholeFile(b, y) && x == y;
}

// The valid entries of an export index (one file name per line), in order. Lines that are
// not usable names (a path, "..") are counted in *dropped when asked: dropping one
// silently and then deleting the legacy index would strand the file it named.
inline std::vector<std::string> exportIndexEntries(const std::string& idx, size_t* dropped = nullptr) {
    std::vector<std::string> entries;
    size_t at = 0;
    while (at < idx.size()) {
        size_t e = idx.find('\n', at);
        if (e == std::string::npos) e = idx.size();
        std::string file = idx.substr(at, e - at);
        at = e + 1;
        while (!file.empty() && (file.back() == '\r' || file.back() == ' ')) file.pop_back();
        if (file.empty()) continue;
        if (file.find('/') != std::string::npos || file.find("..") != std::string::npos) {
            if (dropped) ++*dropped;
            continue;
        }
        entries.push_back(file);
    }
    return entries;
}

// Move an export index into place, merging instead of stranding it when the destination index
// already exists: destination-wins would move the listed export files but leave the old index
// behind, so the destination index would never list them and the imports would be invisible.
// Entries the destination does not list yet are appended (deduplicated, order kept; the
// destination's own lines are untouched), then the old index is removed — only when nothing
// was dropped on the way: an invalid line, or a listed file that did not move (the caller
// checks that), keeps the legacy index for a retry instead of stranding what it names. On
// any read/write failure the old index is left where it is, so a later run can retry.
inline bool migrateExportIndex(const std::string& newPath, const std::string& legacyPath,
                               bool listedFilesSettled = true) {
    if (newPath == legacyPath || !fileExists(legacyPath)) return false;
    if (!listedFilesSettled) {
        noteMigrationProblem(legacyPath + " was kept: a file it lists could not be moved yet");
        return false;
    }
    if (!fileExists(newPath)) return migrateSaveFile(newPath, legacyPath);
    std::string dest, legacy;
    if (!readWholeFile(newPath, dest) || !readWholeFile(legacyPath, legacy)) {
        noteMigrationProblem(legacyPath + " could not be read to merge it into " + newPath +
                             "; it is kept for a retry next start");
        return false;
    }
    size_t dropped = 0;
    std::vector<std::string> seen = exportIndexEntries(dest);
    std::string additions;
    for (const std::string& file : exportIndexEntries(legacy, &dropped)) {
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
        ok = fflush(w) == 0 && ok;
        ok = fclose(w) == 0 && ok;
        if (!ok) return false;   // old index stays; the retry deduplicates what did land
    }
    if (dropped) {
        noteMigrationProblem(legacyPath + " was kept: it holds " + std::to_string(dropped) +
                             " line(s) that are not plain file names");
        return false;
    }
    return remove(legacyPath.c_str()) == 0;
}

// Move every export an index lists (plus its side files) from one export folder to another,
// then the index itself (merged when the destination already has one, above). The legacy
// index is retired only when every listed file actually settled in the destination —
// moved, or already there byte-identical (the redundant legacy copy then goes). A listed
// file blocked by a different destination, or one that would not move, keeps the legacy
// index (and the file) for the next start instead of stranding a newer export unlisted.
inline void migrateExportFolder(const std::string& destDir, const std::string& legacyDir) {
    if (destDir == legacyDir) return;
    std::string idx;
    bool settled = true;
    if (fileExists(legacyDir + "/index.txt") && !readWholeFile(legacyDir + "/index.txt", idx)) {
        noteMigrationProblem(legacyDir + "/index.txt could not be read; its exports were not moved");
        return;
    }
    auto settle = [&](const std::string& dest, const std::string& legacy) {
        if (!fileExists(legacy)) return;   // a side file that was never there settles nothing
        if (migrateSaveFile(dest, legacy)) return;
        if (sameFileContents(dest, legacy)) { remove(legacy.c_str()); return; }
        settled = false;
    };
    for (const std::string& file : exportIndexEntries(idx)) {
        for (const char* ext : {"", ".done", ".bad"})
            settle(destDir + "/" + file + ext, legacyDir + "/" + file + ext);
        // Rewarded-quest and known-taxi side files are <name>.rewarded / <name>.taxi — NOT
        // <name>.wchar.rewarded: the index lists <name>.wchar, so strip that suffix first.
        std::string base = file;
        if (base.size() > 6 && base.compare(base.size() - 6, 6, ".wchar") == 0) base.resize(base.size() - 6);
        for (const char* ext : {".rewarded", ".taxi"})
            settle(destDir + "/" + base + ext, legacyDir + "/" + base + ext);
    }
    migrateExportIndex(destDir + "/index.txt", legacyDir + "/index.txt", settled);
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
    // The transport cache also sat flat in saves/ (pre-split) and loose in the root; both
    // are classic's and adopt into saves/classic/ below / at its use site.
    migrateSaveFile(saveFile("transport_cache.txt", root), root + "/transport_cache.txt");
    // Character exports: the index is fixed-name; the .wchar files it lists migrate with it
    // (root export/ -> saves/export/, index merged if saves/export/ already has one).
    migrateExportFolder(exportDir(root), root + "/export");
    // Settings save where they apply: per-version files that used to sit flat in saves/ move
    // into saves/classic/ — everything converted/written before the split is classic. Shared
    // files (pad.txt, game_version.txt) stay, by classify(). Same safe rule: destination
    // wins, nothing overwritten. This runs whichever version is starting, so a first Wrath
    // start still files classic's saves away correctly and then writes its own under
    // saves/wrath/. (Per-character and unknown flat files cannot be listed on this
    // platform; the known patterns adopt at their use sites, and an unknown flat file is
    // left exactly where it is rather than guessed into a version.)
    ensureVersionSaveDir(root);   // (the running version's folder; classic/ is made by the moves)
    const std::string classicDir = versionSaveDirFor("classic", root);
    for (const char* name : {"login.cfg", "offline_realm.conf", "offline_social_aggro_off.txt",
                             "offline_durability_off.txt", "offline_party.txt", "profile.w3d",
                             "profile.w3d.bak", "profile.w3d.corrupt", "profile.w3d.corrupt.bak",
                             "profile_lite.w3d", "profile_lite.w3d.bak", "profile_lite.w3d.corrupt",
                             "profile_lite.w3d.corrupt.bak", "party.w3nn", "transport_cache.txt"})
        if (classify(name) == Scope::PerVersion)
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
        "spelldesc.bin", "recipes.txt", "areatriggers.txt", "emotes.txt", "sky.txt", "globalstrings.txt", "sound",
        "sound/cinematics.txt", "lang_enUS.txt", "lang_ruRU.txt", "lang_esES.txt",
        "lang_deDE.txt", "lang_frFR.txt", "lang_ptBR.txt"};
    if (chosenVersion == "classic") files.push_back("spellidx.txt");
    return files;
}

// One side file in the wrong place: present in foundIn, missing from expectedDir — or
// present in the chosen folder but the wrong kind of thing (a folder where ui.w3dp
// belongs, a plain file where the sound/ folder belongs): existence alone passed those,
// and the use site then degraded silently. wrongType says which, foundIn == expectedDir.
struct SideFileProblem {
    std::string file;
    std::string foundIn;      // folder holding the copy that must not be borrowed
    std::string expectedDir;  // the chosen version's folder, where it belongs
    bool wrongType = false;   // present in expectedDir, but a file/folder of the wrong kind
};
// "sound" is the one known side folder; everything else is a plain file.
inline bool sideFileIsFolder(const std::string& file) { return file == "sound"; }
inline bool sideFileTypeOk(const std::string& path, const std::string& file) {
    return sideFileIsFolder(file) ? savepaths::pathIsDirectory(path) : savepaths::pathIsFile(path);
}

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
        if (pathExists(dir + "/" + file)) {
            if (!sideFileTypeOk(dir + "/" + file, file))
                problems.push_back({file, dir, dir, true});
            continue;
        }
        if (borrow && pathExists(root + "/" + file)) {
            if (!sideFileTypeOk(root + "/" + file, file))
                problems.push_back({file, root, dir, true});
            continue;   // legacy half-moved classic
        }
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
