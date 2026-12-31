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

// Bounded line reader for the small startup config files (pad.txt, login.cfg, realm rules,
// hotbar/companion-key layouts): a huge or torn hand-placed file is truncated plainly at the
// byte/line caps instead of streaming to EOF on the boot path, and a line longer than the
// caller's buffer is skipped whole so its tail is never parsed as a different setting.
struct BoundedLineReader {
    FILE* f;
    size_t bytesLeft;
    int linesLeft;
    BoundedLineReader(FILE* file, size_t maxBytes, int maxLines) : f(file), bytesLeft(maxBytes), linesLeft(maxLines) {}
    // A Windows editor's UTF-16 save (either byte order) reads as the same lines: without
    // this every key hid behind NUL bytes, the defaults showed, and the next save sealed
    // the loss. A UTF-8 BOM is skipped too. Decoded to UTF-8; the caps count source bytes.
    int enc_ = 0;          // 0 undecided, 1 plain/UTF-8, 2 UTF-16LE, 3 UTF-16BE
    int pend_[8] = {};
    int pendN_ = 0, pendPos_ = 0;
    int pendUnit_ = -1;    // a UTF-16 unit read past a lone high surrogate: it is the next character, not eaten
    int rawPend_[512] = {}; // bytes peeked to tell UTF-16 without a BOM from plain text
    int rawPendN_ = 0, rawPendPos_ = 0;
    bool capped_ = false, eof_ = false, draining_ = false;
    int capStash_ = -1;     // a byte consumed at the cap (half a UTF-16 unit): drainTail replays it first, or every tail pair shifts and garbles
    int capStashUnit_ = -1; // a high surrogate read at the cap: drainTail pairs it with its low half instead of two '?'s
    int raw() {
        if (draining_ && capStash_ >= 0) { const int c = capStash_; capStash_ = -1; return c; }
        if (rawPendPos_ < rawPendN_) return rawPend_[rawPendPos_++];
        if (eof_) return EOF;
        if (!bytesLeft && !draining_) {   // exactly at the cap: EOF there is a whole file, not a truncated one
            const int probe = fgetc(f);
            if (probe == EOF) { eof_ = true; return EOF; }
            capped_ = true;
            rawPend_[0] = probe; rawPendN_ = 1; rawPendPos_ = 0;   // drainTail still owes this byte
            return EOF;
        }
        const int ch = fgetc(f);
        if (ch == EOF) eof_ = true;
        else --bytesLeft;
        return ch;
    }
    void push(int ch) { if (ch != EOF && pendN_ < 8) pend_[pendN_++] = ch; }
    int unit() {   // one UTF-16 code unit, or EOF
        if (pendUnit_ >= 0) { const int u = pendUnit_; pendUnit_ = -1; return u; }
        const int a = raw(), b = raw();
        if (a == EOF || b == EOF) {
            // Half a unit at the cap, either half consumed (the probe byte can
            // land in b): the tail owes it, first, or every pair shifts.
            if (capped_ && !draining_ && (a != EOF || b != EOF)) capStash_ = a != EOF ? a : b;
            return EOF;
        }
        return enc_ == 2 ? a | (b << 8) : (a << 8) | b;
    }
    int decoded() {
        if (pendPos_ < pendN_) return pend_[pendPos_++];
        pendN_ = pendPos_ = 0;
        if (!enc_) {
            // Peek at the first pairs: a UTF-16 save without a BOM (some editors write
            // one) has a NUL beside every ASCII byte, all on the same side. The first
            // characters need not be ASCII, though - a note in Russian/Greek/etc.
            // first has neither byte NUL - so peek far enough to reach its spaces,
            // its newline or the first key, and count the small high bytes those
            // scripts share (Cyrillic U+04xx, Greek U+03xx) on one side too. Plain
            // text has no NULs and no such run, so it cannot be mistaken for it;
            // the peeked bytes go back through raw() and decode like a BOM'd file,
            // and preserved lines are written back as UTF-8 text, whole.
            int peek[512], pn = 0;
            while (pn < 512 && bytesLeft) { const int c = raw(); if (c == EOF) break; peek[pn++] = c; }   // never peek past the cap: that probe alone marked the file truncated
            if (pn >= 2 && peek[0] == 0xFF && peek[1] == 0xFE) { enc_ = 2; rawPendN_ = pn - 2; }
            else if (pn >= 2 && peek[0] == 0xFE && peek[1] == 0xFF) { enc_ = 3; rawPendN_ = pn - 2; }
            else if (pn >= 3 && peek[0] == 0xEF && peek[1] == 0xBB && peek[2] == 0xBF) { enc_ = 1; rawPendN_ = pn - 3; }
            else {
                int leAscii = 0, beAscii = 0, leHigh = 0, beHigh = 0;
                auto ascii = [](int c) { return c == '\t' || c == '\n' || c == '\r' || (c >= 0x20 && c < 0x7F); };
                for (int i = 0; i + 1 < pn; i += 2) {
                    if (ascii(peek[i]) && !peek[i + 1]) ++leAscii;
                    else if (!peek[i] && ascii(peek[i + 1])) ++beAscii;
                    // A tab/newline beside a printable byte is plain tab-separated text,
                    // not a UTF-16 high byte (U+09xx/U+0Axx/U+0Dxx): counting it misread
                    // a tab-separated config as UTF-16 and every key hid behind NULs.
                    auto high = [](int c) { return c >= 1 && c <= 0x0F && c != '\t' && c != '\n' && c != '\r'; };
                    if (peek[i] >= 0x20 && high(peek[i + 1])) ++leHigh;
                    if (high(peek[i]) && peek[i + 1] >= 0x20) ++beHigh;
                }
                enc_ = leAscii && !beAscii ? 2 : beAscii && !leAscii ? 3
                     : leHigh >= 4 && !beHigh ? 2 : beHigh >= 4 && !leHigh ? 3 : 1;
                rawPendN_ = pn;
            }
            const int skip = pn - rawPendN_;
            for (int i = 0; i < rawPendN_; ++i) rawPend_[i] = peek[skip + i];
            rawPendPos_ = 0;
            if (enc_ == 1) return raw();
        }
        if (enc_ == 1) return raw();
        int cp;
        if (draining_ && capStashUnit_ >= 0) { cp = capStashUnit_; capStashUnit_ = -1; }
        else cp = unit();
        if (cp == EOF) return EOF;
        if (cp >= 0xD800 && cp <= 0xDBFF) {
            const int lo = unit();
            if (lo >= 0xDC00 && lo <= 0xDFFF) cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            else if (lo == EOF && capped_ && !draining_) { capStashUnit_ = cp; return EOF; }   // pair split by the cap: drainTail rejoins it
            else { if (lo != EOF) pendUnit_ = lo; cp = '?'; }   // lone surrogate: the next unit (a newline included) survives
        } else if (cp >= 0xDC00 && cp <= 0xDFFF) cp = '?';
        if (cp < 0x80) return cp;
        if (cp < 0x800) { push(0xC0 | (cp >> 6)); push(0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { push(0xE0 | (cp >> 12)); push(0x80 | ((cp >> 6) & 0x3F)); push(0x80 | (cp & 0x3F)); }
        else { push(0xF0 | (cp >> 18)); push(0x80 | ((cp >> 12) & 0x3F)); push(0x80 | ((cp >> 6) & 0x3F)); push(0x80 | (cp & 0x3F)); }
        return decoded();
    }
    // A whole line, however long (a hand note past 255 chars is still the player's
    // line: the fixed-buffer next() skipped it, and the next save sealed the loss).
    bool nextLine(std::string& out) {
        if (linesLeft <= 0) return false;
        out.clear();
        bool any = false;
        int ch;
        while ((ch = decoded()) != EOF) {
            any = true;
            out += (char)ch;
            if (ch == '\n') break;
        }
        if (capped_ || !any) return false;
        --linesLeft;
        return true;
    }
    bool next(char* buf, size_t cap) {
        while (linesLeft > 0) {
            size_t n = 0;
            bool over = false, any = false;
            int ch;
            while ((ch = decoded()) != EOF) {
                any = true;
                if (ch == '\n') {
                    if (n + 1 < cap) buf[n++] = '\n';
                    break;
                }
                if (n + 1 < cap) buf[n++] = (char)ch;
                else over = true;
            }
            if (capped_) return false;   // past the cap mid-line: the partial line is not a setting
            if (!any) return false;
            --linesLeft;
            if (over) continue;
            buf[n] = 0;
            return true;
        }
        return false;
    }
    bool byteCapped() const { return capped_; }
    // Everything past the caps, decoded the same way, for the caller to preserve
    // verbatim: the caps bound what is parsed, never what a save may keep. Without
    // this a file past the byte/line cap lost its tail to the first save. Bounded
    // only against a pathological file (8 MiB of decoded text).
    std::string drainTail(size_t maxOut = 8u << 20) {
        draining_ = true;
        std::string out;
        int ch;
        while (out.size() < maxOut && (ch = decoded()) != EOF) out += (char)ch;
        return out;
    }
};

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
    if (name == "pad.txt" || name == "game_version.txt" || name == "game_language.txt") return Scope::Shared;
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
// For files whose empty form is a real saved state (every hotbar slot cleared, no quests
// followed): an empty destination is that state, not a shell, so only an absent destination
// recovers the stepped-aside copy. Otherwise power dying after the empty file landed but
// before the .old was removed would resurrect what the player just cleared.
inline void recoverAtomicWriteKeepingEmpty(const std::string& path) {
    if (pathIsFile(path)) { remove((path + ".old").c_str()); return; }
    recoverAtomicWrite(path);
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

// Is one export-index line a plain file name that stays inside the export folder?
// No separators of either kind, no drive/ADS colon, no controls, no "..", no leading
// dot, bounded length. The index is player-writable text; a hostile line must not be
// able to point the importer (or the retire rename) outside the folder.
inline bool exportIndexEntrySafe(const std::string& file) {
    if (file.empty() || file.size() > 80 || file.front() == '.') return false;
    if (file.find("..") != std::string::npos) return false;
    for (unsigned char c : file)
        if (c < 0x20 || c == 0x7F || c == '/' || c == '\\' || c == ':') return false;
    return true;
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
        if (!exportIndexEntrySafe(file)) {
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
    for (const char* name : {"profile.w3d", "profile.w3d.bak", "profile.w3d.bak2", "profile.w3d.bak3",
                             "profile.w3d.session-bak", "profile.w3d.corrupt", "profile.w3d.corrupt.bak",
                             "profile_lite.w3d", "profile_lite.w3d.bak", "profile_lite.w3d.bak2",
                             "profile_lite.w3d.bak3", "profile_lite.w3d.session-bak",
                             "profile_lite.w3d.corrupt", "profile_lite.w3d.corrupt.bak", "party.w3nn"})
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
                             "profile.w3d.bak", "profile.w3d.bak2", "profile.w3d.bak3",
                             "profile.w3d.session-bak", "profile.w3d.corrupt", "profile.w3d.corrupt.bak",
                             "profile_lite.w3d", "profile_lite.w3d.bak", "profile_lite.w3d.bak2",
                             "profile_lite.w3d.bak3", "profile_lite.w3d.session-bak",
                             "profile_lite.w3d.corrupt", "profile_lite.w3d.corrupt.bak", "party.w3nn",
                             "transport_cache.txt"})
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

// The path to read a converted-data file (or folder, e.g. "sound") from, ignoring any
// added language (below): the chosen version's folder when the file is there, else the
// data root only when borrowing it is allowed (above), else the chosen folder — so a
// refused borrow reads as "missing from its home" and validateSideFiles() has already
// named the wrong-folder copy at startup. This is the base conversion's own copy.
inline std::string baseDataFile(const std::string& name, const std::string& root = savepaths::kDataRoot) {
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

// ---- Added languages -------------------------------------------------------
// A conversion is made in one language (its base language: the L line of its glue.txt);
// its language-dependent files sit in the version folder beside the shared packs.
// More languages can be added beside it, one folder each, without reconverting the
// shared data: <version folder>/lang/<locale>/ holds that language's texts side files
// plus ui.w3dp / ui_maps.w3dp (the converter's "Update language only"). The packs, maps,
// common pool, sound and questdb.bin stay shared, once, in the version folder — so
// voiced lines and the sign textures baked into the shared packs stay in the base
// language whichever language is picked. An install with no lang/ folder (every
// single-language install) resolves exactly as before.
//
// The picked language is saved in saves/game_language.txt (one locale code, shared
// between versions like game_version.txt) and read once at startup
// (initChosenLanguage, from adoptChosenPack): dataFile() then prefers
// lang/<picked>/<name> for language-dependent files when that copy is there, and falls
// back per file to the base copy when it is not — a partial language folder degrades
// file by file instead of failing. A missing/invalid pick, or a pick whose language is
// not installed, runs the base language (the last is named in a startup notice).
// There is one language switch, in Settings > Interface (pad.txt's language index:
// the interface table, switched at once). When the switched-to language is installed
// converted data, the switch also saves it here (setChosenLanguage) for the next
// start, since the texts and interface packs are already loaded; the login
// announcement then follows that language's glue.txt. A language that is not
// converted is UI-only: the switch leaves this file alone and the settings row says
// so. So pad.txt and this file can differ only in that explained case (or by hand
// editing); at startup pad.txt drives the interface and this file the game data.
inline const std::vector<std::string>& knownLanguages() {
    static const std::vector<std::string> v = {"enUS", "deDE", "frFR", "esES", "ruRU", "ptBR"};
    return v;
}
inline bool isKnownLanguage(const std::string& locale) {
    for (const std::string& l : knownLanguages())
        if (l == locale) return true;
    return false;
}
// Every converted side file whose contents depend on the conversion language (keep in
// step with what --texts-only / --ui write). Not here, deliberately: the shared packs,
// sound/ (voices stay base-language), questdb.bin, and lang_<code>.txt (the interface
// tables are already one file per language).
inline const std::vector<std::string>& languageDependentFiles() {
    static const std::vector<std::string> v = {
        "spells.txt", "spelldesc.bin", "factions.txt", "talents.txt", "skills.txt",
        "recipes.txt", "taxi.txt", "locks.txt", "spellidx.txt", "areatriggers.txt",
        "emotes.txt", "transports.txt", "safelocs.txt", "glue.txt", "sky.txt", "globalstrings.txt",
        "ui.w3dp", "ui_maps.w3dp", "offline_texts.ltxtz"};
    return v;
}
inline bool isLanguageDependent(const std::string& name) {
    for (const std::string& f : languageDependentFiles())
        if (f == name) return true;
    return false;
}
// The L line of a glue.txt ("L\tdeDE"), as a known locale; "" when the file is absent,
// has no L line (a conversion from before it), or names a language not known here.
inline std::string glueLanguage(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return "";
    std::string found;
    char line[1024];
    for (int lines = 0; lines < 4096 && fgets(line, sizeof line, f); ++lines) {
        if (line[0] != 'L' || (line[1] != '\t' && line[1] != ' ')) continue;
        std::string token;
        for (const char* p = line + 2; *p && *p != '\t' && *p != ' ' && *p != '\r' && *p != '\n'; ++p)
            token += *p;
        if (isKnownLanguage(token)) found = token;
        break;   // the first L line is the one the converter wrote
    }
    fclose(f);
    return found;
}
// The base conversion's language, from its own glue.txt (never an added language's).
inline std::string baseLanguage(const std::string& root = savepaths::kDataRoot) {
    return glueLanguage(baseDataFile("glue.txt", root));
}
inline std::string languageDir(const std::string& locale, const std::string& dir = chosenDir()) {
    return dir + "/lang/" + locale;
}
// Is this locale's language folder really that language? Its glue.txt must say so: a
// folder copied into the wrong place (or half-copied, glue missing) is not installed,
// rather than silently running another language's texts under this one's name. The
// legacy half-moved classic borrow applies to lang/ too (side files loose in the root).
inline bool languageFolderInstalled(const std::string& locale, const std::string& root = savepaths::kDataRoot) {
    if (glueLanguage(languageDir(locale) + "/glue.txt") == locale) return true;
    return rootBorrowAllowed(root) && glueLanguage(languageDir(locale, root) + "/glue.txt") == locale;
}
// Every language this install can run, in knownLanguages() order: each validated
// lang/<locale>/ folder, plus the base conversion's language (its files are the ones
// in the version folder itself). Empty only when no glue.txt anywhere names a language
// (an old conversion): the base files still run, unnamed.
inline std::vector<std::string> installedLanguages(const std::string& root = savepaths::kDataRoot) {
    // The settings row asks every frame, so the default-root answer is cached per
    // chosen folder (language folders only take effect at the next start anyway);
    // an explicit root (tests) always probes fresh.
    static std::string cachedDir;
    static std::vector<std::string> cached;
    static bool cacheReady = false;
    if (root == savepaths::kDataRoot && cacheReady && cachedDir == chosenDir()) return cached;
    const std::string base = baseLanguage(root);
    std::vector<std::string> out;
    for (const std::string& locale : knownLanguages())
        if (locale == base || languageFolderInstalled(locale, root)) out.push_back(locale);
    if (root == savepaths::kDataRoot) {
        cachedDir = chosenDir();
        cached = out;
        cacheReady = true;
    }
    return out;
}

// What the startup pick resolved to. `effective` is the language running now (the
// picked one, else the base, else "" for an unnamed old conversion); `overlay` is the
// locale whose lang/ folder dataFile() prefers ("" = base files only, which is also
// the case when the pick is the base language with no lang/ folder of its own).
struct LanguageSelection {
    std::string saved;              // the token in saves/game_language.txt ("" = none)
    std::string base;               // the base conversion's language ("" = unnamed)
    std::string effective;
    std::string overlay;
    bool savedInvalid = false;      // a token that is not a known locale
    bool savedNotInstalled = false; // a known locale this install does not have
};
inline LanguageSelection& languageSelection() {
    static LanguageSelection sel;
    return sel;
}
// The language running now (the settings row compares its choice against this).
inline const std::string& currentLanguage() { return languageSelection().effective; }
// The converted-data language the next start will run: the saved pick when it is a
// known locale (setChosenLanguage keeps this current), else "".
inline std::string pendingLanguage() {
    const std::string& saved = languageSelection().saved;
    return isKnownLanguage(saved) ? saved : "";
}
// The first token of a saved pick file, read the same way as saves/game_version.txt
// (gamever::parsePreference): a UTF-8 BOM and a UTF-16 file (what Notepad writes) are
// read as the word they hold, so hand-editing either pick file behaves the same.
inline std::string savedPickToken(const std::string& text) {
    auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f'; };
    std::string token;
    if (text.size() >= 2 && (((unsigned char)text[0] == 0xFF && (unsigned char)text[1] == 0xFE) ||
                             ((unsigned char)text[0] == 0xFE && (unsigned char)text[1] == 0xFF))) {
        const bool littleEndian = (unsigned char)text[0] == 0xFF;
        for (size_t i = 2; i + 1 < text.size(); i += 2) {
            const unsigned char lo = (unsigned char)text[littleEndian ? i : i + 1];
            const unsigned char hi = (unsigned char)text[littleEndian ? i + 1 : i];
            if (hi != 0 || lo == 0) {   // not an ASCII word character: the token is not a locale
                if (!token.empty()) token += '?';
                else if (hi != 0) token = "?";
                break;
            }
            const char c = (char)lo;
            if (blank(c)) {
                if (!token.empty()) break;
                continue;
            }
            if (token.size() < 32) token += c;
        }
        return token;
    }
    size_t i = 0;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB &&
        (unsigned char)text[2] == 0xBF)
        i = 3;   // UTF-8 BOM
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (blank(c)) {
            if (!token.empty()) break;
            continue;
        }
        if (c == 0) {   // UTF-16 without a BOM, or other binary junk: not a locale word
            token += '?';
            break;
        }
        if (token.size() < 32) token += c;
    }
    return token;
}
// The saved pick as a known locale ("" = none/invalid): what the next start will try,
// which differs from currentLanguage() after the picker writes a new pick.
inline std::string savedLanguage(const std::string& root = savepaths::kDataRoot) {
    std::string text;
    if (!savepaths::readWholeFile(savepaths::saveFile("game_language.txt", root), text)) return "";
    const std::string token = savedPickToken(text);
    return isKnownLanguage(token) ? token : "";
}
// Read the pick once the chosen data is known (adoptChosenPack, so a fallback candidate
// re-resolves against its own folder). A chosen folder outside the data root (the
// bundled test pack) has no languages of its own: base files, and no complaint about a
// pick it cannot honour.
inline const LanguageSelection& initChosenLanguage(const std::string& root = savepaths::kDataRoot) {
    LanguageSelection& sel = languageSelection();
    sel = LanguageSelection();
    sel.base = baseLanguage(root);
    sel.effective = sel.base;
    const std::string& dir = chosenDir();
    if (dir != root && dir != root + "/classic" && dir != root + "/wrath") return sel;
    const std::string path = savepaths::saveFile("game_language.txt", root);
    savepaths::recoverAtomicWrite(path);
    std::string text;
    if (savepaths::pathIsDirectory(path) ||
        (savepaths::fileExists(path) && !savepaths::readWholeFile(path, text))) {
        sel.savedInvalid = true;   // there, but not a readable pick
        return sel;
    }
    sel.saved = savedPickToken(text);
    if (sel.saved.empty()) {
        // No file is no pick; a file that is there but holds no word (empty, blanks
        // only) is a broken pick and is named, like an empty game_version.txt.
        if (savepaths::fileExists(path)) sel.savedInvalid = true;
        return sel;
    }
    if (!isKnownLanguage(sel.saved)) {
        sel.savedInvalid = true;
        return sel;
    }
    for (const std::string& locale : installedLanguages(root))
        if (locale == sel.saved) {
            sel.effective = sel.saved;
            sel.overlay = sel.saved;
            return sel;
        }
    sel.savedNotInstalled = true;
    return sel;
}
// The settings switch's write: save the locale for the next start (restart applies;
// the running language does not change). Refuses a locale this install does not have
// — that choice is UI-only and leaves the saved converted-data pick untouched — so
// the file never names a language the next start would only fall back from.
inline bool setChosenLanguage(const std::string& locale, const std::string& root = savepaths::kDataRoot) {
    if (!isKnownLanguage(locale)) return false;
    bool installed = false;
    for (const std::string& l : installedLanguages(root)) installed |= l == locale;
    if (!installed) return false;
    savepaths::ensureSaveDir(root);
    if (!savepaths::writeFileAtomic(savepaths::saveFile("game_language.txt", root), locale + "\n"))
        return false;
    languageSelection().saved = locale;   // pendingLanguage() follows without a re-read
    languageSelection().savedInvalid = false;
    languageSelection().savedNotInstalled = false;
    return true;
}

// The path to read a converted-data file from: an added language's copy first when one
// is picked and present, else the base conversion's copy (baseDataFile above).
inline std::string dataFile(const std::string& name, const std::string& root = savepaths::kDataRoot) {
    const std::string& overlay = languageSelection().overlay;
    if (!overlay.empty() && isLanguageDependent(name)) {
        const std::string inLanguage = languageDir(overlay) + "/" + name;
        if (pathExists(inLanguage)) return inLanguage;
        if (rootBorrowAllowed(root)) {
            const std::string inRootLanguage = languageDir(overlay, root) + "/" + name;
            if (pathExists(inRootLanguage)) return inRootLanguage;
        }
    }
    return baseDataFile(name, root);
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
        // An added language's copy is this file's home when that language is picked:
        // present there (right kind) settles it even when the base copy is missing,
        // and a wrong-kind copy there is named instead of degrading at the use site.
        const std::string& overlay = languageSelection().overlay;
        if (!overlay.empty() && isLanguageDependent(file)) {
            const std::string langDir = languageDir(overlay, dir);
            const std::string rootLangDir = languageDir(overlay, root);
            const std::string* foundDir = nullptr;
            if (pathExists(langDir + "/" + file)) foundDir = &langDir;
            else if (borrow && pathExists(rootLangDir + "/" + file)) foundDir = &rootLangDir;
            if (foundDir) {
                if (!sideFileTypeOk(*foundDir + "/" + file, file))
                    problems.push_back({file, *foundDir, dir, true});
                continue;
            }
        }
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
