// text.hpp: transliteration, WoW codes, wrapping.
#include "../text.hpp"

#include <cstdio>

using namespace w3n;

int main() {
    int bad = 0;
    auto eq = [&](const std::string& got, const std::string& want, const char* what) {
        bool ok = got == want;
        if (!ok) std::printf("FAIL %s: '%s' != '%s'\n", what, got.c_str(), want.c_str());
        bad += !ok;
    };
    eq(utf8ToConsole("\xD0\x9F\xD1\x80\xD0\xB8\xD0\xB2\xD0\xB5\xD1\x82, \xD1\x89\xD1\x83\xD0\xBA\xD0\xB0!"), "Privet, shchuka!", "cyrillic");
    eq(utf8ToConsole("\xD0\x81\xD0\xB6 \xD1\x91"), "Yozh yo", "yo");
    eq(utf8ToConsole("caf\xC3\xA9 \xE2\x80\x94 ok"), "caf? - ok", "latin-1 + dash");
    eq(utf8ToConsole("bad \xC3"), "bad ?", "truncated sequence");
    eq(utf8ToConsole("\xFF\xFEx"), "??x", "invalid bytes");
    eq(utf8ToConsole("|cff1eff00|Hitem:7073:0:0:0|h[Broken Fang]|h|r x1"), "[Broken Fang] x1", "item link");
    eq(utf8ToConsole("a||b"), "a|b", "escaped bar");
    auto w = wrapText("the quick brown fox jumps over the lazy dog", 12, 1);
    eq(std::to_string(w.size()), "5", "wrap count");
    eq(w[0], "the quick", "wrap 0");
    eq(w[1], " brown fox", "wrap 1");
    eq(w[2], " jumps over", "wrap 2");
    eq(w[4], " dog", "wrap 4");
    auto w2 = wrapText("abcdefghijklmnopqrstuvwxyz", 10, 2);
    eq(w2[0], "abcdefghij", "cut 0");
    eq(w2[1], "  klmnopqr", "cut 1");
    eq(std::to_string(wrapText("", 40).size()), "1", "empty");
    for (size_t width = 3; width < 50; ++width)   // every line fits
        for (auto& l : wrapText("Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor", width, 1))
            if (l.size() > width) { std::printf("FAIL width %zu: '%s'\n", width, l.c_str()); ++bad; break; }
    // Tier0 G11: markup spoofing - only well-formed codes are consumed, the rest always shows
    eq(stripWowCodes("hi |Hitem:1:0|h[Ax]|h bye"), "hi [Ax] bye", "well-formed link");
    eq(stripWowCodes("hi |Hitem:1:0 unfinished"), "hi |Hitem:1:0 unfinished", "unterminated |H keeps the rest");
    eq(stripWowCodes("|cZZZZZZZZred|r"), "|cZZZZZZZZred", "non-hex |c eats nothing");
    eq(stripWowCodes("|cffff0000red|r plain"), "red plain", "hex colour stripped");
    eq(stripWowCodes("a |TInterface\\Icons\\x:16|t b"), "a  b", "texture code stripped");
    eq(stripWowCodes("a |Aatlas-name:16:16|a b"), "a  b", "atlas code stripped");
    eq(stripWowCodes("a |Tunterminated b"), "a |Tunterminated b", "unterminated |T keeps the rest");
    // item links: no wraparound, colon fields required, closing |h required
    if (itemLinks("|Hitem:4294967297:0:0:0|h[Fake]|h").size() != 0) { std::printf("FAIL overflow link\n"); ++bad; }
    if (itemLinks("|Hitem:1|h[Fake]|h").size() != 0) { std::printf("FAIL link without colon fields\n"); ++bad; }
    if (itemLinks("|Hitem:1:0|h[Fake]").size() != 0) { std::printf("FAIL unclosed link\n"); ++bad; }
    if (itemLinks("|Hitem:0:0|h[Fake]|h").size() != 0) { std::printf("FAIL entry 0 link\n"); ++bad; }
    {
        auto ls = itemLinks("x |Hitem:1959:0:0:0|h[Cold Iron Pick]|h y");
        if (ls.size() != 1 || ls[0].entry != 1959 || ls[0].shown != "[Cold Iron Pick]") { std::printf("FAIL good link\n"); ++bad; }
    }
    // one packet, one line: controls/bidi become spaces, names cannot forge attribution
    eq(sanitizeChatText("hi\n[Guild] [Officer]: forged\ttab\x01\x7f"), "hi [Guild] [Officer]: forged tab  ", "controls spaced");
    eq(sanitizeChatText(std::string("a\0b", 3)), "a b", "interior NUL spaced");
    eq(sanitizeChatName("Evil]\n[Guild] [Officer"), "Evil) (Guild) (Officer", "name brackets softened");
    eq(sanitizeChatName("|cffff0000Red|r Name"), "Red Name", "name markup stripped");
    // G09 hostile text: expansion/wrap/links are linear-shaped and bounded
    {
        std::string g;
        for (int i = 0; i < 16000; ++i) g += "$g";
        if (expandQuestText(g, "Hero").size() > kMaxBodyBytes) { std::printf("FAIL $g flood\n"); ++bad; }
        std::string n;
        for (int i = 0; i < 16000; ++i) n += "$N";
        if (expandQuestText(n, std::string(64000, 'x')).size() > kMaxBodyBytes) { std::printf("FAIL $N flood\n"); ++bad; }
        eq(expandQuestText("Hi $N $g brother:sister;.$BGo", "Hero"), "Hi Hero brother.\nGo", "expand normal");
        auto wl = wrapText(std::string(100000, 'x'), 40, 1);
        if (wl.size() > 512) { std::printf("FAIL wrap lines %zu\n", wl.size()); ++bad; }
        for (auto& l : wl) if (l.size() > 40) { std::printf("FAIL wrap width\n"); ++bad; break; }
        std::string links;
        for (int i = 0; i < 4000; ++i) links += "|Hitem:123";
        if (!itemLinks(links).empty()) { std::printf("FAIL unterminated links\n"); ++bad; }
    }
    std::printf("TEXT: %s\n", bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
