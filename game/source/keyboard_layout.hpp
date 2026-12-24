// keyboard_layout.hpp — the on-screen keyboard's layouts per interface language (game_ui_keyboard.cpp draws
// them) and the UTF-8 codepoint handling its text field needs. Pure logic (no platform, no UI), so
// tests/keyboard_layout_test.cpp drives it on the PC.
//
// Language indices mirror ui_style.hpp (PadConfig::lang): 0 English, 1 Russian, 2 Spanish, 3 German,
// 4 French, 5 Portuguese (ptBR). Merge point: index 5 is added to ui::kLangCount / languageName /
// languageCode by the sibling language-table change; this header only assumes the index, and an
// out-of-range language falls back to the English layout.
//
// Every layout is pages of four rows in the keyboard's existing geometry: three rows of up to ten keys,
// then a row of up to seven between Shift and Backspace (the digits / space / OK rows around them are the
// drawer's). Page 0 is the language's letters; the page button cycles to the accents page (Latin
// languages), to the missing-Cyrillic-plus-Latin page (Russian: commands and names still need Latin), and
// finally to the symbols page, then back. English has no accents page: letters, then symbols, as before.
#pragma once
#include <stddef.h>
#include <stdint.h>

#include <string>

namespace kblayout {

constexpr int kLangEnglish = 0, kLangRussian = 1, kLangSpanish = 2, kLangGerman = 3, kLangFrench = 4,
              kLangPortuguese = 5;
// The pickers cycle this many languages even while ui::kLangCount has not grown to include ptBR yet
// (see the merge point above); once it has, the two agree.
constexpr int kPickerLangCount = 6;

struct Page {
    const char* rows[4];    // UTF-8, one key per codepoint; rows 0..2 up to 10 keys, row 3 up to 7
    const char* nextLabel;  // the page button's label while this page is up (what a tap goes to)
    bool symbols;           // Shift does not apply (the symbols page)
};

struct Layout {
    const Page* pages;
    int pageCount;
};

inline Layout layoutFor(int lang) {
    static const Page kSymbolsEn = {{"1234567890", "!@#$%^&*()", "-_=+[]{}:;", "~|\\\"<>`"}, "abc", true};
    static const Page kSymbolsRu = {{"1234567890", "!@#$%^&*()", "-_=+[]{}:;", "~|\\\"<>`"}, "абв", true};
    static const Page kLatin = {{"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm"}, "?123", false};
    static const Page kEnglish[] = {kLatin, kSymbolsEn};
    // Russian: the 27 letters that fit the letter rows; х ъ э б ю ё and the whole Latin alphabet share
    // the next page (Latin is not optional: slash commands and whisper names are typed in it).
    static const Page kRussian[] = {
        {{"1234567890", "йцукенгшщз", "фывапролдж", "ячсмить"}, "хъэ", false},
        {{"хъэбюё", "qwertyuiop", "asdfghjkl'", "zxcvbnm"}, "?123", false},
        kSymbolsRu,
    };
    static const Page kSpanish[] = {
        {{"1234567890", "qwertyuiop", "asdfghjklñ", "zxcvbnm"}, "ñ¡¿", false},
        {{"áéíóúñü¡¿", "àèìòùâêîôû", "äëïöçÿæœ", "«»€"}, "?123", false},
        kSymbolsEn,
    };
    static const Page kGerman[] = {
        {{"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm"}, "äöü", false},
        {{"äöüß", "àáâèéêëìíî", "ïòóôùúûçñÿ", "æœøå€"}, "?123", false},
        kSymbolsEn,
    };
    static const Page kFrench[] = {
        {{"1234567890", "qwertyuiop", "asdfghjkl'", "zxcvbnm"}, "àéç", false},
        {{"éèêëàâçùûü", "ÿîïôœæáíóú", "ñäöß", "«»€"}, "?123", false},
        kSymbolsEn,
    };
    static const Page kPortuguese[] = {
        {{"1234567890", "qwertyuiop", "asdfghjklç", "zxcvbnm"}, "ãõç", false},
        {{"ãõâêôçáéíó", "úàèìòùüñäö", "ëïÿæœ", "«»€"}, "?123", false},
        kSymbolsEn,
    };
    switch (lang) {
        case kLangRussian: return {kRussian, 3};
        case kLangSpanish: return {kSpanish, 3};
        case kLangGerman: return {kGerman, 3};
        case kLangFrench: return {kFrench, 3};
        case kLangPortuguese: return {kPortuguese, 3};
        default: return {kEnglish, 2};   // English, and anything unknown
    }
}

// The page a tap on the page button goes to (wraps; a stale page from another language lands on 0).
inline int nextPage(int lang, int page) {
    const Layout l = layoutFor(lang);
    return page >= 0 && page + 1 < l.pageCount ? page + 1 : 0;
}
inline const Page& pageFor(int lang, int page) {
    const Layout l = layoutFor(lang);
    return l.pages[page >= 0 && page < l.pageCount ? page : 0];
}

// ------------------------------------------------------------------ UTF-8 codepoints
// Decode the codepoint at s[i] (i < s.size()); returns its byte length, or 0 when the bytes there are
// not a valid sequence (truncated, overlong, a stray continuation, a surrogate, past U+10FFFF).
inline int decodeAt(const std::string& s, size_t i, uint32_t& cp) {
    if (i >= s.size()) return 0;
    const unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { cp = c; return 1; }
    int len;
    uint32_t v, min;
    if ((c & 0xE0) == 0xC0) { len = 2; v = c & 0x1F; min = 0x80; }
    else if ((c & 0xF0) == 0xE0) { len = 3; v = c & 0x0F; min = 0x800; }
    else if ((c & 0xF8) == 0xF0) { len = 4; v = c & 0x07; min = 0x10000; }
    else return 0;
    if (i + (size_t)len > s.size()) return 0;
    for (int k = 1; k < len; ++k) {
        const unsigned char cc = (unsigned char)s[i + (size_t)k];
        if ((cc & 0xC0) != 0x80) return 0;
        v = (v << 6) | (cc & 0x3F);
    }
    if (v < min || v > 0x10FFFF || (v >= 0xD800 && v < 0xE000)) return 0;
    cp = v;
    return len;
}

inline int encode(uint32_t cp, char out[4]) {
    if (cp < 0x80) { out[0] = (char)cp; return 1; }
    if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6)); out[1] = (char)(0x80 | (cp & 0x3F)); return 2;
    }
    if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12)); out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F)); return 3;
    }
    out[0] = (char)(0xF0 | (cp >> 18)); out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
    out[2] = (char)(0x80 | ((cp >> 6) & 0x3F)); out[3] = (char)(0x80 | (cp & 0x3F)); return 4;
}
inline std::string encode(uint32_t cp) {
    char b[4];
    return std::string(b, (size_t)encode(cp, b));
}

// Shift / Caps for the letters these layouts carry: ASCII, Latin-1 (à..þ, not ÷), ÿ, œ, æ, and
// Cyrillic (а..я, ё). ß stays ß (its capital is not in the game's fonts); ¡ ¿ « » € have no case.
inline uint32_t toUpper(uint32_t cp) {
    if (cp >= 'a' && cp <= 'z') return cp - 32;
    if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) return cp - 0x20;
    if (cp == 0xFF) return 0x178;          // ÿ -> Ÿ
    if (cp == 0x153) return 0x152;         // œ -> Œ
    if (cp >= 0x430 && cp <= 0x44F) return cp - 0x20;
    if (cp == 0x451) return 0x401;         // ё -> Ё
    return cp;
}

// Append one codepoint if it fits whole within the byte limit (the limit is bytes: chat and the
// protocol count bytes, so a two-byte letter needs two bytes of room, never half of one).
inline bool appendCodepoint(std::string& s, uint32_t cp, size_t maxBytes) {
    if (cp < 0x20 || cp == 0x7F || cp > 0x10FFFF || (cp >= 0xD800 && cp < 0xE000)) return false;
    char b[4];
    const int len = encode(cp, b);
    if (s.size() + (size_t)len > maxBytes) return false;
    s.append(b, (size_t)len);
    return true;
}

// Backspace: the last whole codepoint off. A trailing invalid byte (a truncated sequence a peer sent)
// comes off alone, so repeated backspaces always make progress and never eat a valid letter before it.
inline void popCodepoint(std::string& s) {
    if (s.empty()) return;
    size_t i = s.size() - 1;
    while (i > 0 && ((unsigned char)s[i] & 0xC0) == 0x80) --i;   // back to the lead byte
    uint32_t cp = 0;
    const int len = decodeAt(s, i, cp);
    if (len > 0 && i + (size_t)len == s.size()) s.erase(i);
    else s.erase(s.size() - 1);
}

// The longest prefix of s within maxBytes that does not cut a codepoint (or keep an invalid byte).
inline std::string truncateUtf8(const std::string& s, size_t maxBytes) {
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = 0;
        const int len = decodeAt(s, i, cp);
        if (len <= 0 || i + (size_t)len > maxBytes) break;
        i += (size_t)len;
    }
    return s.substr(0, i);
}

inline bool validUtf8(const std::string& s) {
    size_t i = 0;
    while (i < s.size()) {
        uint32_t cp = 0;
        const int len = decodeAt(s, i, cp);
        if (len <= 0) return false;
        i += (size_t)len;
    }
    return true;
}

}  // namespace kblayout
