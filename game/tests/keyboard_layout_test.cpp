// keyboard_layout_test — the on-screen keyboard's per-language layouts and its UTF-8 codepoint
// handling (keyboard_layout.hpp): every language's letters are reachable, rows fit the keyboard's
// geometry, insertion/backspace/truncation never split a codepoint, and the byte limit is byte-safe.
//   g++ -std=c++20 -I game/source game/tests/keyboard_layout_test.cpp -o /tmp/keyboard_layout_test
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "keyboard_layout.hpp"

using namespace kblayout;

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

static std::vector<uint32_t> cps(const std::string& s) {
    std::vector<uint32_t> v;
    for (size_t i = 0; i < s.size();) {
        uint32_t cp = 0;
        const int len = decodeAt(s, i, cp);
        if (len <= 0) { v.push_back(0xFFFFFFFFu); break; }
        v.push_back(cp);
        i += (size_t)len;
    }
    return v;
}
static std::set<uint32_t> layoutCps(int lang) {
    std::set<uint32_t> all;
    const Layout l = layoutFor(lang);
    for (int p = 0; p < l.pageCount; ++p)
        for (const char* row : l.pages[p].rows)
            for (uint32_t cp : cps(row)) all.insert(cp);
    return all;
}
static bool hasAll(int lang, const std::string& want) {
    const std::set<uint32_t> all = layoutCps(lang);
    for (uint32_t cp : cps(want))
        if (!all.count(cp)) { std::printf("lang %d lacks U+%04X\n", lang, cp); return false; }
    return true;
}

int main() {
    // Geometry and validity: every page of every language fits 10/10/10/7, is valid UTF-8, has no
    // duplicate key on a page, and the page button always has a label.
    for (int lang = 0; lang < kPickerLangCount; ++lang) {
        const Layout l = layoutFor(lang);
        CHECK(l.pageCount >= 2, "lang %d has a symbols page", lang);
        CHECK(l.pages[l.pageCount - 1].symbols, "lang %d ends on the symbols page", lang);
        for (int p = 0; p < l.pageCount; ++p) {
            std::set<uint32_t> seen;
            for (int r = 0; r < 4; ++r) {
                const std::string row = l.pages[p].rows[r];
                CHECK(validUtf8(row), "lang %d page %d row %d valid UTF-8", lang, p, r);
                const std::vector<uint32_t> v = cps(row);
                CHECK((int)v.size() <= (r < 3 ? 10 : 7), "lang %d page %d row %d fits (%d keys)", lang, p, r, (int)v.size());
                CHECK(!v.empty(), "lang %d page %d row %d not empty", lang, p, r);
                for (uint32_t cp : v) {
                    CHECK(cp >= 0x21 && cp != 0x7F, "lang %d key U+%04X printable", lang, cp);
                    CHECK(seen.insert(cp).second, "lang %d page %d key U+%04X once", lang, p, cp);
                }
            }
            CHECK(l.pages[p].nextLabel && l.pages[p].nextLabel[0], "lang %d page %d button label", lang, p);
        }
        // Page cycling wraps and recovers from a stale page index.
        int page = 0;
        for (int i = 0; i < l.pageCount; ++i) page = nextPage(lang, page);
        CHECK(page == 0, "lang %d page cycle wraps", lang);
        CHECK(nextPage(lang, 99) == 0 && nextPage(lang, -1) == 0, "lang %d stale page recovers", lang);
    }
    // Coverage: the letters each language actually types (lower case; Shift makes the capitals).
    CHECK(hasAll(kLangEnglish, "abcdefghijklmnopqrstuvwxyz1234567890"), "English letters+digits");
    CHECK(hasAll(kLangRussian, "абвгдеёжзийклмнопрстуфхцчшщъыьэюя"), "Russian: all 33 letters");
    CHECK(hasAll(kLangRussian, "abcdefghijklmnopqrstuvwxyz"), "Russian: Latin for commands/names");
    CHECK(hasAll(kLangSpanish, "áéíóúñü¡¿"), "Spanish accents");
    CHECK(hasAll(kLangGerman, "äöüß"), "German accents");
    CHECK(hasAll(kLangFrench, "éèêàçùûüÿîïôœæ"), "French accents");
    CHECK(hasAll(kLangPortuguese, "ãõâêôçáéíóúàü"), "Portuguese accents");
    for (int lang = 0; lang < kPickerLangCount; ++lang)
        CHECK(hasAll(lang, "1234567890!@#$%^&*()-_=+[]{}:;~|\"<>`"), "lang %d keeps the symbols", lang);
    // Unknown languages fall back to English, never to a broken layout.
    CHECK(layoutFor(99).pages == layoutFor(kLangEnglish).pages, "unknown lang -> English");
    CHECK(layoutFor(-1).pages == layoutFor(kLangEnglish).pages, "negative lang -> English");

    // Shift / Caps mapping.
    CHECK(toUpper('a') == 'A' && toUpper('z') == 'Z' && toUpper('5') == '5', "ASCII upper");
    CHECK(toUpper(0xE4) == 0xC4 && toUpper(0xF1) == 0xD1 && toUpper(0xE7) == 0xC7, "ä ñ ç upper");
    CHECK(toUpper(0xE3) == 0xC3 && toUpper(0xF5) == 0xD5, "ã õ upper");
    CHECK(toUpper(0xFF) == 0x178 && toUpper(0x153) == 0x152, "ÿ œ upper");
    CHECK(toUpper(0xDF) == 0xDF && toUpper(0xA1) == 0xA1 && toUpper(0xBF) == 0xBF, "ß ¡ ¿ unchanged");
    CHECK(toUpper(0x430) == 0x410 && toUpper(0x44F) == 0x42F && toUpper(0x451) == 0x401, "а я ё upper");

    // Insertion: UTF-8 bytes, byte limit enforced whole-codepoint.
    std::string s;
    CHECK(appendCodepoint(s, 0xE4, 255) && s == "ä", "append ä as UTF-8");
    CHECK(appendCodepoint(s, 0x44F, 255) && s == "äя", "append я as UTF-8");
    CHECK(appendCodepoint(s, 'x', 255) && s == "äяx", "append ASCII");
    std::string t = "ab";
    CHECK(!appendCodepoint(t, 0xE4, 3) && t == "ab", "two-byte letter refused with one byte left");
    CHECK(appendCodepoint(t, 0xE4, 4) && t == "abä", "two-byte letter fits in two bytes");
    CHECK(!appendCodepoint(t, 'x', 4) && t == "abä", "full field refuses more");
    CHECK(!appendCodepoint(s, 0x1F, 255) && !appendCodepoint(s, 0xD800, 255) && !appendCodepoint(s, 0x110000, 255),
          "control/surrogate/out-of-range refused");

    // Backspace deletes a whole codepoint, and makes progress through invalid trailing bytes.
    std::string b = "aäя";
    popCodepoint(b); CHECK(b == "aä", "backspace removes я whole");
    popCodepoint(b); CHECK(b == "a", "backspace removes ä whole");
    popCodepoint(b); CHECK(b.empty(), "backspace removes a");
    popCodepoint(b); CHECK(b.empty(), "backspace on empty is a no-op");
    std::string bad = "ok\xC3";            // truncated two-byte sequence
    popCodepoint(bad); CHECK(bad == "ok", "backspace drops a truncated lead byte alone");
    std::string stray = "ok\x80\x80";      // stray continuations
    popCodepoint(stray); CHECK(stray == "ok\x80", "backspace drops one stray byte");
    popCodepoint(stray); CHECK(stray == "ok", "backspace drops the next stray byte");
    std::string emoji = "a\xF0\x9F\x98\x80";
    popCodepoint(emoji); CHECK(emoji == "a", "backspace removes a four-byte codepoint whole");

    // Truncation (the initial text) cuts at a codepoint boundary.
    CHECK(truncateUtf8("aäяb", 5) == "aäя", "truncate keeps whole codepoints");
    CHECK(truncateUtf8("aäяb", 4) == "aä", "truncate drops a codepoint that does not fit");
    CHECK(truncateUtf8("aäяb", 2) == "a", "truncate never halves ä");
    CHECK(truncateUtf8("abc", 0).empty() && truncateUtf8("", 5).empty(), "truncate to nothing");
    CHECK(truncateUtf8(std::string("ab\xFF" "c"), 10) == "ab", "truncate stops at an invalid byte");

    // Decode validation.
    uint32_t cp = 0;
    CHECK(decodeAt("я", 0, cp) == 2 && cp == 0x44F, "decode я");
    CHECK(decodeAt("\xC0\x80", 0, cp) == 0, "overlong rejected");
    CHECK(decodeAt("\xED\xA0\x80", 0, cp) == 0, "surrogate rejected");
    CHECK(decodeAt("\xF4\x90\x80\x80", 0, cp) == 0, "past U+10FFFF rejected");
    CHECK(validUtf8("Привет, мир! äöüß ãõç") && !validUtf8("\xC3"), "validUtf8");

    std::printf("KEYBOARD: %d checks, %d failed\n", g_ok, g_fail);
    return g_fail ? 1 : 0;
}
