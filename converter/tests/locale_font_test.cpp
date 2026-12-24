// Localized font glyphs: uiCodepoints() must add the oe ligature, curly quotes / apostrophe and the German
// low-high quotes for fr/de/es/ru/pt clients, and leave the English list exactly as it was (English packs
// byte-identical). Standalone (run_text_tests.sh compiles it with src/ui_font.cpp alone, hence the stub
// gameLocaleDir below - do not link it against w3dcore, which defines the real one).
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "conv.h"

namespace w3d {
static std::string g_dir = "enUS";
const std::string& gameLocaleDir() { return g_dir; }
}  // namespace w3d

static int fails = 0;
static bool has(const std::vector<uint32_t>& cps, uint32_t cp) {
    return std::binary_search(cps.begin(), cps.end(), cp);
}
static void check(const char* loc, bool wantExtra) {
    w3d::g_dir = loc;
    const std::vector<uint32_t> cps = w3d::uiCodepoints();
    for (uint32_t cp : {0x152u, 0x153u, 0x178u, 0x2018u, 0x2019u, 0x201Au, 0x201Cu, 0x201Du, 0x201Eu, 0x2039u, 0x203Au})
        if (has(cps, cp) != wantExtra) {
            ++fails;
            std::printf("FAIL: %s %s U+%04X\n", loc, wantExtra ? "lacks" : "unexpectedly has", cp);
        }
    if (!std::is_sorted(cps.begin(), cps.end())) { ++fails; std::printf("FAIL: %s codepoints not sorted\n", loc); }
}

int main() {
    check("enUS", false);
    check("enGB", false);
    check("auto", false);
    check("frFR", true);
    check("deDE", true);
    check("esES", true);
    check("esMX", true);
    check("ruRU", true);
    check("ptBR", true);
    std::puts(fails ? "LOCALE FONT GLYPHS: FAIL" : "LOCALE FONT GLYPHS: PASS");
    return fails ? 1 : 0;
}
