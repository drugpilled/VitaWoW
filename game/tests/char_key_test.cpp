// char_key_test.cpp — issue #151: same-name online/offline characters must not share hotbar files.
#include "../source/char_key.hpp"

#include <cstdio>
#include <string>

static bool writeFile(const std::string& path, const char* text) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return false;
    fputs(text, f);
    return fclose(f) == 0;
}
static bool exists(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    fclose(f);
    return true;
}
static std::string readFile(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return "";
    char buf[256] = {};
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    return std::string(buf, n);
}

int main() {
    unsigned count = 0, failed = 0;
    auto check = [&](bool ok, const char* msg) {
        ++count;
        if (!ok) { ++failed; std::printf("FAIL %s\n", msg); }
    };

    // The report: offline warlock "X" (race 5 undead, class 9) vs online rogue "X" (race 5, class 4).
    const std::string offlineLock = makeCharKey(true, "", "", "", "X", 5, 9);
    const std::string onlineRogue = makeCharKey(false, "play.example.com:3724", "Realm", "acct", "X", 5, 4);
    check(offlineLock != onlineRogue, "same name online vs offline: separate keys");
    check(makeCharKey(false, "play.example.com:3724", "Realm", "acct", "X", 5, 9) != onlineRogue,
          "same name/realm, different class: separate keys");
    check(makeCharKey(false, "other.example.com:3724", "Realm", "acct", "X", 5, 4) != onlineRogue,
          "same name, different server: separate keys");
    check(makeCharKey(false, "play.example.com:3724", "OtherRealm", "acct", "X", 5, 4) != onlineRogue,
          "same name, different realm: separate keys");
    check(makeCharKey(false, "play.example.com:3724", "Realm", "other", "X", 5, 4) != onlineRogue,
          "same name, different account: separate keys");
    check(makeCharKey(true, "", "", "", "X", 5, 9) == offlineLock, "same character: stable key");
    check(makeCharKey(true, "", "", "", "x", 5, 9) == offlineLock, "name case does not split the key");
    check(onlineRogue.find('/') == std::string::npos && onlineRogue.find(':') == std::string::npos,
          "key is filename-safe");

    // Legacy migration: bars_X.txt is adopted once by the first character, then gone for the other.
    const std::string dir = "char_key_test_tmp_";
    const std::string legacy = dir + "bars_X.txt";
    const std::string lockPath = dir + "bars_" + offlineLock + ".txt";
    const std::string roguePath = dir + "bars_" + onlineRogue + ".txt";
    remove(legacy.c_str()); remove(lockPath.c_str()); remove(roguePath.c_str());
    check(writeFile(legacy, "0 0 1 686\n"), "legacy fixture written");
    check(migrateLegacyCharFile(lockPath, legacy), "first character adopts the legacy layout");
    check(readFile(lockPath) == "0 0 1 686\n", "adopted layout content preserved");
    check(!exists(legacy), "legacy file moved, not copied");
    check(!migrateLegacyCharFile(roguePath, legacy), "second same-name character gets no legacy layout");
    check(!exists(roguePath), "second character starts fresh (autofill)");
    check(!migrateLegacyCharFile(lockPath, legacy), "migration is one-time");
    remove(lockPath.c_str());

    std::printf("char_key: %u checks, %u failures\n", count, failed);
    return failed != 0;
}
