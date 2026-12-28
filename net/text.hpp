// text.hpp — chat text for an ASCII-only console (the 3DS bottom screen font has no Cyrillic):
// UTF-8 -> ASCII with Russian transliteration (other non-ASCII -> '?', WoW colour/link codes removed),
// and word wrapping to the console width.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace w3n {

// One received chat packet is one line: control bytes (newline, tab, NUL, DEL, C1) and the
// Unicode line/bidi controls that can forge extra lines or reorder attribution become spaces.
// WoW markup is kept (stripWowCodes / itemLinks decide what is well-formed); the byte cap, when
// given, never splits a UTF-8 sequence.
inline std::string sanitizeChatText(const std::string& in, size_t maxBytes = 0) {
    std::string o;
    o.reserve(in.size());
    for (size_t i = 0; i < in.size();) {
        const unsigned char c = (unsigned char)in[i];
        // U+0080..U+009F (C2 80..9F), U+2028/U+2029/U+202A..U+202E, U+2066..U+2069
        if (c == 0xC2 && i + 1 < in.size() && (unsigned char)in[i + 1] >= 0x80 && (unsigned char)in[i + 1] <= 0x9F) {
            o += ' '; i += 2; continue;
        }
        if (c == 0xE2 && i + 2 < in.size() && (unsigned char)in[i + 1] == 0x80 &&
            (((unsigned char)in[i + 2] >= 0xA8 && (unsigned char)in[i + 2] <= 0xAE))) {
            o += ' '; i += 3; continue;
        }
        if (c == 0xE2 && i + 2 < in.size() && (unsigned char)in[i + 1] == 0x81 &&
            (unsigned char)in[i + 2] >= 0xA6 && (unsigned char)in[i + 2] <= 0xA9) {
            o += ' '; i += 3; continue;
        }
        o += (c < 0x20 || c == 0x7F) ? ' ' : (char)c;
        ++i;
    }
    if (maxBytes && o.size() > maxBytes) {
        o.resize(maxBytes);
        size_t i = o.size(), cont = 0;
        while (i > 0 && ((unsigned char)o[i - 1] & 0xC0) == 0x80) { --i; ++cont; }
        if (i > 0) {
            const unsigned char lead = (unsigned char)o[i - 1];
            const size_t need = lead >= 0xF0 ? 3 : lead >= 0xE0 ? 2 : lead >= 0xC0 ? 1 : 0;
            if (need > cont) o.resize(i - 1);
        } else if (cont) o.clear();
    }
    return o;
}

inline bool isHexDigit(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

// |cAARRGGBB ... |r colour codes and |Hlink|h[Name]|h links keep only the visible text. Only
// well-formed codes are consumed: a |c without 8 hex digits, an unterminated |H / |T / |A, or an
// unknown code stays visible as text instead of eating the rest of the message.
inline std::string stripWowCodes(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '|' && i + 1 < s.size()) {
            const char c = s[i + 1];
            if (c == 'c' && i + 10 <= s.size()) {
                bool hex = true;
                for (size_t k = i + 2; k < i + 10; ++k) hex = hex && isHexDigit(s[k]);
                if (hex) { i += 9; continue; }
            } else if (c == 'r' || c == 'h') { ++i; continue; }
            else if (c == 'H' || c == 'T' || c == 'A') {   // |Hlink|h, |Ttexture|t, |Aatlas|a
                const char* close = c == 'H' ? "|h" : c == 'T' ? "|t" : "|a";
                const size_t e = s.find(close, i + 2);
                // A link payload is one token: no spaces/controls before its close, and bounded.
                if (e != std::string::npos && e - i <= 512 &&
                    s.find_first_of(" \t\r\n", i + 2) >= e) { i = e + 1; continue; }
            } else if (c == '|') { o += '|'; ++i; continue; }
        }
        o += s[i];
    }
    return o;
}

// A name/channel as shown inside "[name] says:" attribution: markup stripped, controls spaced,
// brackets softened so the name cannot close its own bracket and forge a "[Guild] [Officer]:"
// prefix, runs of spaces collapsed, length capped. (The stored raw name still addresses replies.)
inline std::string sanitizeChatName(const std::string& in, size_t maxBytes = 64) {
    std::string o;
    bool space = true;
    for (char c : sanitizeChatText(stripWowCodes(in))) {
        if (c == '[') c = '(';
        else if (c == ']') c = ')';
        if (c == ' ') {
            if (space) continue;
            space = true;
        } else space = false;
        o += c;
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return sanitizeChatText(o, maxBytes);
}

// 6.91: the item links of a chat line, in order: the entry and the visible "[Name]"
// (|Hitem:ENTRY:...|h[Name]|h). Strictly the 1.12 shape: decimal entry with no uint32
// wraparound, colon fields after it, a bounded shown name and its closing |h - anything else
// is not a tappable link, so a line cannot display one item and open another by overflow.
struct ItemLink { uint32_t entry = 0; std::string shown; };
inline std::vector<ItemLink> itemLinks(const std::string& s) {
    std::vector<ItemLink> out;
    for (size_t i = s.find("|Hitem:"); i != std::string::npos && out.size() < 16; i = s.find("|Hitem:", i + 1)) {
        size_t k = i + 7;
        if (k >= s.size() || s[k] < '0' || s[k] > '9') continue;
        uint64_t entry = 0;
        bool overflow = false;
        for (; k < s.size() && s[k] >= '0' && s[k] <= '9'; ++k) {
            entry = entry * 10 + (uint64_t)(s[k] - '0');
            if (entry > 0xFFFFFFFFull) overflow = true;
        }
        if (overflow || !entry || k >= s.size() || s[k] != ':') continue;
        const size_t h = s.find("|h", k);
        if (h == std::string::npos || h - i > 128) continue;
        bool fieldsOk = true;   // enchant/gem/level fields: digits, colons and minus signs only
        for (size_t f = k; f < h; ++f)
            if (!((s[f] >= '0' && s[f] <= '9') || s[f] == ':' || s[f] == '-')) fieldsOk = false;
        if (!fieldsOk) continue;
        const size_t e = s.find("|h", h + 2);
        if (e == std::string::npos || e == h + 2 || e - (h + 2) > 128) continue;
        std::string shown = s.substr(h + 2, e - h - 2);
        if (shown.find_first_of("|\r\n") != std::string::npos) continue;
        out.push_back({(uint32_t)entry, sanitizeChatText(shown)});
        i = e + 1;
    }
    return out;
}

inline std::string utf8ToConsole(const std::string& in) {
    static const char* kRu[64] = {   // U+0410..U+044F
        "A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "Y", "K", "L", "M", "N", "O", "P",
        "R", "S", "T", "U", "F", "Kh", "Ts", "Ch", "Sh", "Shch", "\"", "Y", "'", "E", "Yu", "Ya",
        "a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
        "r", "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "\"", "y", "'", "e", "yu", "ya"};
    std::string s = stripWowCodes(in), o;
    for (size_t i = 0; i < s.size();) {
        uint8_t c = (uint8_t)s[i];
        uint32_t cp;
        int n;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; }
        else { o += '?'; ++i; continue; }
        if (i + n > s.size()) { o += '?'; break; }
        bool ok = true;
        for (int k = 1; k < n; ++k) {
            uint8_t cc = (uint8_t)s[i + k];
            if ((cc & 0xC0) != 0x80) { ok = false; break; }
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (!ok) { o += '?'; ++i; continue; }
        i += n;
        if (cp < 0x20) o += ' ';
        else if (cp < 0x7F) o += (char)cp;
        else if (cp >= 0x410 && cp <= 0x44F) o += kRu[cp - 0x410];
        else if (cp == 0x401) o += "Yo";
        else if (cp == 0x451) o += "yo";
        else if (cp == 0xAB || cp == 0xBB || cp == 0x201C || cp == 0x201D) o += '"';
        else if (cp == 0x2018 || cp == 0x2019) o += '\'';
        else if (cp == 0x2013 || cp == 0x2014) o += '-';
        else o += '?';
    }
    return o;
}

// Word wrap to 'width' columns; words longer than a line are cut. Continuation lines are
// indented by 'indent' spaces.
inline std::vector<std::string> wrapText(const std::string& s, size_t width, size_t indent = 1) {
    std::vector<std::string> out, words;
    if (width <= indent + 1) width = indent + 2;
    for (size_t i = 0; i < s.size();) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        if (j > i) words.push_back(s.substr(i, j - i));
        i = j + 1;
    }
    std::string line;
    auto avail = [&] { return width - (out.empty() ? 0 : indent); };
    auto flush = [&] {
        out.push_back((out.empty() ? "" : std::string(indent, ' ')) + line);
        line.clear();
    };
    for (std::string w : words) {
        if (!line.empty() && line.size() + 1 + w.size() > avail()) flush();
        while (line.empty() && w.size() > avail()) {   // longer than a line: cut it
            line = w.substr(0, avail());
            w = w.substr(avail());
            flush();
        }
        if (w.empty()) continue;
        line += (line.empty() ? "" : " ") + w;
    }
    if (!line.empty() || out.empty()) flush();
    return out;
}

}  // namespace w3n
