// char_key.hpp — identity key for per-character saved UI state (hotbar layout, companion keys).
// Issue #151: these files used to be keyed by character name alone (bars_<name>.txt), so an online
// character shared its layout with a same-named offline character (or one on another realm/server),
// regardless of class. The key now scopes by mode and, online, server + realm + account, plus the
// character's race/class, so same-name characters only collide if they are effectively the same
// character recreated. Pure logic (no platform), so the PC test drives it.
#pragma once
#include <stdint.h>
#include <stdio.h>

#include <string>

// Filename-safe form: ASCII letters/digits kept (lowercased, so case-only differences still match),
// everything else becomes '_'. Non-ASCII bytes are kept as-is (names/realms may be UTF-8).
inline std::string charKeySanitize(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c >= 'A' && c <= 'Z') out += (char)(c - 'A' + 'a');
        else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c >= 0x80) out += (char)c;
        else out += '_';
    }
    return out;
}

// "offline_<name>_r<race>c<class>" or
// "online_<server>_<realm>_<account>_<name>_r<race>c<class>".
inline std::string makeCharKey(bool offline, const std::string& server, const std::string& realm,
                               const std::string& account, const std::string& name, uint8_t race, uint8_t cls) {
    std::string key = offline ? "offline_" : "online_";
    if (!offline)
        key += charKeySanitize(server) + "_" + charKeySanitize(realm) + "_" + charKeySanitize(account) + "_";
    key += charKeySanitize(name) + "_r" + std::to_string(race) + "c" + std::to_string(cls);
    // Server-supplied realm/name lengths are capped at ingest, but a long server
    // address plus long names could still outgrow a file name: keep the key bounded
    // (with a hash of the whole key, so distinct identities stay distinct). Keys of
    // ordinary length are unchanged, so existing layout files keep matching.
    if (key.size() > 160) {
        uint32_t h = 2166136261u;
        for (unsigned char c : key) { h ^= c; h *= 16777619u; }
        char suffix[16];
        snprintf(suffix, sizeof suffix, "_h%08x", h);
        key.resize(140);
        key += suffix;
    }
    return key;
}

// One-time migration of a legacy name-only file (bars_<name>.txt) to the scoped key: if the new
// file does not exist yet and the legacy one does, the legacy file is moved to the new name, so the
// layout is kept but can no longer be shared with a same-named character. The first character to
// log in after the update adopts the legacy file; any same-named character after that starts fresh
// (the legacy file's true owner is unknowable — it was shared). Returns true when moved.
inline bool migrateLegacyCharFile(const std::string& newPath, const std::string& legacyPath) {
    if (newPath == legacyPath) return false;
    if (FILE* f = fopen(newPath.c_str(), "rb")) { fclose(f); return false; }   // already migrated
    return rename(legacyPath.c_str(), newPath.c_str()) == 0;
}
