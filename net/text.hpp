// text.hpp — chat text for an ASCII-only console (the 3DS bottom screen font has no Cyrillic):
// UTF-8 -> ASCII with Russian transliteration (other non-ASCII -> '?', WoW colour/link codes removed),
// and word wrapping to the console width.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace w3n {

// Length limits for server-supplied strings, near stock limits: a name, title
// or body longer than this is truncated before storage, wrapping or drawing,
// so one packet cannot make every later frame walk tens of kilobytes.
constexpr size_t kMaxNameBytes = 128;      // player / creature / pet / gameobject / guild names
constexpr size_t kMaxTitleBytes = 256;     // quest / item / mail-subject titles
constexpr size_t kMaxBodyBytes = 8192;     // quest, NPC, page and mail body texts
constexpr size_t kMaxChatBytes = 4096;     // one chat line (the stock message limit)

// Truncate to at most maxBytes without splitting a UTF-8 sequence.
inline std::string capUtf8(std::string s, size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    size_t n = maxBytes;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) --n;   // back off continuation bytes
    s.resize(n);
    return s;
}
inline void capUtf8InPlace(std::string& s, size_t maxBytes) {
    if (s.size() > maxBytes) s = capUtf8(std::move(s), maxBytes);
}

// $N / $B / $G male:female; / $C (class) / $R (race) in quest and NPC texts.
// Linear in the input and bounded in the output: the ':' / ';' searches only
// ever move forward (a packet full of "$g" with no colon used to rescan the
// tail for every one), the substituted name is capped, and expansion stops
// at maxOut instead of amplifying a 64K packet into a multi-megabyte string.
inline std::string expandQuestText(const std::string& s, const std::string& name, char breakAs = '\n',
                                   size_t maxOut = kMaxBodyBytes, bool trimGender = true) {
    const std::string who = name.empty() ? std::string("friend") : capUtf8(name, 64);
    std::string out;
    out.reserve(std::min(s.size(), maxOut));
    auto add = [&](std::string_view v) {
        if (out.size() >= maxOut) return;
        out.append(v.substr(0, maxOut - out.size()));
    };
    size_t colon = 0, semi = 0;   // first ':' / ';' at or after the scan point
    for (size_t i = 0; i < s.size() && out.size() < maxOut; ++i) {
        if (s[i] == '$' && i + 1 < s.size()) {
            const char c = s[i + 1];
            if (c == 'B' || c == 'b') { add(std::string_view(&breakAs, 1)); ++i; continue; }
            if (c == 'N' || c == 'n') { add(who); ++i; continue; }
            if (c == 'C' || c == 'c') { add("adventurer"); ++i; continue; }
            if (c == 'R' || c == 'r') { add("traveller"); ++i; continue; }
            if (c == 'G' || c == 'g') {
                if (colon < i) colon = i;
                while (colon < s.size() && s[colon] != ':') ++colon;
                if (semi < i) semi = i;
                while (semi < s.size() && s[semi] != ';') ++semi;
                if (colon < s.size() && semi < s.size() && colon < semi) {
                    size_t a = i + 2;
                    while (trimGender && a < colon && s[a] == ' ') ++a;
                    add(std::string_view(s).substr(a, colon - a));
                    i = semi;
                    continue;
                }
            }
        }
        if (s[i] == '\r') continue;
        add(std::string_view(s).substr(i, 1));
    }
    return out;
}

// |cAARRGGBB ... |r colour codes and |Hitem:...|h[Name]|h links keep only the visible text.
inline std::string stripWowCodes(const std::string& s, size_t maxOut = kMaxBodyBytes) {
    std::string o;
    o.reserve(std::min(s.size(), maxOut));
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '|' && i + 1 < s.size()) {
            char c = s[i + 1];
            if (c == 'c' && i + 10 <= s.size()) { i += 9; continue; }
            if (c == 'r') { ++i; continue; }
            if (c == 'H') {   // |Hlink|h  -> skip to the closing |h
                size_t e = s.find("|h", i + 2);
                if (e == std::string::npos) break;
                i = e + 1;
                continue;
            }
            if (c == 'h') { ++i; continue; }
            if (c == '|') { if (o.size() < maxOut) o += '|'; ++i; continue; }
        }
        if (o.size() < maxOut) o += s[i];
    }
    return o;
}

// 6.91: the item links of a chat line, in order: the entry and the visible "[Name]" (|Hitem:ENTRY:...|h[Name]|h).
struct ItemLink { uint32_t entry = 0; std::string shown; };
inline std::vector<ItemLink> itemLinks(const std::string& s) {
    std::vector<ItemLink> out;
    // One forward pass, at most 32 links: searching for "|h" from every
    // "|Hitem:" again made a line of unterminated links quadratic.
    for (size_t i = s.find("|Hitem:"); i != std::string::npos && out.size() < 32;) {
        ItemLink l;
        size_t k = i + 7;
        for (; k < s.size() && s[k] >= '0' && s[k] <= '9'; ++k)
            if (l.entry <= 0x7FFFFFFFu / 10) l.entry = l.entry * 10 + (uint32_t)(s[k] - '0');
        const size_t h = s.find("|h", i + 2);
        if (h == std::string::npos) break;
        const size_t e = s.find("|h", h + 2);
        const size_t shownEnd = e == std::string::npos ? s.size() : e;
        l.shown = capUtf8(s.substr(h + 2, shownEnd - h - 2), kMaxTitleBytes);
        if (l.entry) out.push_back(std::move(l));
        if (e == std::string::npos) break;
        i = s.find("|Hitem:", e + 2);
    }
    return out;
}

inline std::string utf8ToConsole(const std::string& in, size_t maxOut = kMaxBodyBytes) {
    static const char* kRu[64] = {   // U+0410..U+044F
        "A", "B", "V", "G", "D", "E", "Zh", "Z", "I", "Y", "K", "L", "M", "N", "O", "P",
        "R", "S", "T", "U", "F", "Kh", "Ts", "Ch", "Sh", "Shch", "\"", "Y", "'", "E", "Yu", "Ya",
        "a", "b", "v", "g", "d", "e", "zh", "z", "i", "y", "k", "l", "m", "n", "o", "p",
        "r", "s", "t", "u", "f", "kh", "ts", "ch", "sh", "shch", "\"", "y", "'", "e", "yu", "ya"};
    std::string s = stripWowCodes(in), o;
    for (size_t i = 0; i < s.size() && o.size() < maxOut;) {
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
// indented by 'indent' spaces. Index-based (no repeated substr of the tail, which made a
// long spaceless word quadratic) and capped at 512 lines.
inline std::vector<std::string> wrapText(const std::string& s, size_t width, size_t indent = 1) {
    std::vector<std::string> out;
    if (width <= indent + 1) width = indent + 2;
    std::string line;
    auto avail = [&] { return width - (out.empty() ? 0 : indent); };
    auto flush = [&] {
        out.push_back((out.empty() ? "" : std::string(indent, ' ')) + line);
        line.clear();
    };
    for (size_t i = 0; i < s.size() && out.size() < 512;) {
        while (i < s.size() && s[i] == ' ') ++i;
        if (i >= s.size()) break;
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        std::string_view w = std::string_view(s).substr(i, j - i);
        i = j;
        if (!line.empty() && line.size() + 1 + w.size() > avail()) flush();
        while (line.empty() && w.size() > avail() && out.size() < 512) {   // longer than a line: cut it
            line.assign(w.substr(0, avail()));
            w.remove_prefix(avail());
            flush();
        }
        if (w.empty()) continue;
        if (!line.empty()) line += ' ';
        line.append(w);
    }
    if ((!line.empty() || out.empty()) && out.size() < 512) flush();
    return out;
}

}  // namespace w3n
