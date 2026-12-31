// ui_style.hpp — the interface's palette (dark gold, after the original but with more contrast) and its
// languages (UI stage 7): tr("Bags", "Сумки") picks by PadConfig::lang; texts the network layer writes (English) are
// translated where they are common (trText). 7.15: Spanish / German / French / Brazilian Portuguese come from lang_<code>.txt.
#pragma once
#include <stdint.h>

#include <initializer_list>
#include <string>

#include "hud.hpp"

namespace ui {

extern int g_lang;   // 0 English, 1 Russian, 2 Spanish, 3 German, 4 French, 5 Brazilian Portuguese
// 7.15: the interface languages. Russian is built in (the second argument of tr); the others are loaded from
// sdmc:/3ds/w3dproto/lang_<code>.txt (or romfs:/lang_<code>.txt), a table of English<TAB>translation.
constexpr int kLangCount = 6;
constexpr int kLangSpanish = 2, kLangGerman = 3, kLangFrench = 4, kLangPortuguese = 5;
void setLanguage(int lang);                 // switches g_lang and loads that language's table
bool loadLanguageTable(const char* path);   // loads one lang_<code>.txt (tests / tools; setLanguage uses it)
// globalstrings.txt (the converter's copy of the client's GlobalStrings.lua, in the conversion language):
// a fallback layer UNDER lang_<code>.txt - the language table always wins, this only fills its gaps for a
// curated set of GlobalStrings keys mapped to the English texts tr() shows. Applied only when the file's
// header locale matches the interface language (esES/esMX count as one); no file = no fallback, no failure.
bool loadGlobalStrings(const char* path);   // loads one globalstrings.txt (tests / tools; setLanguage uses it)
const char* globalString(const char* key);  // the raw GlobalStrings value by key, or nullptr (future lookups)
int globalStringsCount();                   // raw entries loaded (0 = no file); diagnostics / tests
const char* languageCode(int lang);         // "enUS", "ruRU", "esES", ...
int languageIndex(const char* code);        // "deDE" -> its index, -1 when not a known locale
const char* languageName(int lang);         // "English", "Русский", "Español", ...
// Which languages have converted data installed (bit per language index, from the base
// conversion + lang/<locale>/ folders; main.cpp supplies the real list at startup). The
// settings switch and login picker offer every UI language; installed ones switch the whole
// game, the rest are marked UI-only. Default: all installed, until the real list arrives.
void setInstalledLanguages(unsigned mask);
bool languageDataInstalled(int lang);
const char* tr(const char* en, const char* ru);
// One argument for trFormat. Table text is never a printf format: trFormat validates the
// translation's placeholders against the English key (positional reordering allowed) and
// substitutes each argument formatted by the English specifier; a mismatched translation
// falls back to English for that line.
struct TrArg {
    enum Kind { Int, UInt, Double, Str } kind;
    long long i = 0;
    unsigned long long u = 0;
    double d = 0;
    std::string s;
    TrArg(int v) : kind(Int), i(v) {}
    TrArg(long v) : kind(Int), i(v) {}
    TrArg(long long v) : kind(Int), i(v) {}
    TrArg(unsigned v) : kind(UInt), u(v) {}
    TrArg(unsigned long v) : kind(UInt), u(v) {}
    TrArg(unsigned long long v) : kind(UInt), u(v) {}
    TrArg(double v) : kind(Double), d(v) {}
    TrArg(float v) : kind(Double), d(v) {}
    TrArg(const char* v) : kind(Str), s(v ? v : "") {}
    TrArg(const std::string& v) : kind(Str), s(v) {}
};
std::string trFormat(const char* en, const char* ru, std::initializer_list<TrArg> args);
std::string trText(const std::string& en);   // known server / session lines in the interface language

// palette (mutable: Settings > Interface > Dark mode swaps the gold/brown chrome for dark
// grey/black/dark steel via setDarkMode; semantic colours - red/green/blue/cyan/orange,
// quality/class/power/chat - keep their meaning in both themes)
inline uint32_t kBg = hudRgba(14, 11, 8), kBgLight = hudRgba(30, 24, 17), kPanel = hudRgba(22, 18, 13, 240);
inline uint32_t kRow = hudRgba(36, 29, 20, 220), kRowAlt = hudRgba(28, 23, 16, 220), kRowSel = hudRgba(78, 60, 22, 240);
inline uint32_t kFrame = hudRgba(176, 140, 64), kFrameDim = hudRgba(96, 78, 40);
// Tint for the gold window-frame artwork (dialog/panel 9-slice): white keeps it gold; dark mode
// multiplies it down to steel grey, keeping the frame's shape and shading, only the colour changes.
inline uint32_t kFrameArtTint = hudRgba(255, 255, 255);
inline uint32_t kGold = hudRgba(255, 209, 0), kText = hudRgba(238, 232, 214), kGrey = hudRgba(150, 146, 136);
inline uint32_t kYellow = hudRgba(255, 230, 60);
// Quest marks (! and ?) and the titles of quests on offer: gold in every theme, because grey already means "not yet" there.
constexpr uint32_t kQuestGold = hudRgba(255, 209, 0), kQuestTitle = hudRgba(255, 230, 60);
constexpr uint32_t kRed = hudRgba(255, 84, 70), kGreen = hudRgba(96, 230, 96), kBlue = hudRgba(110, 170, 255);
constexpr uint32_t kCyan = hudRgba(110, 220, 255), kOrange = hudRgba(255, 140, 40);
constexpr uint32_t kWhite = hudRgba(255, 255, 255), kBlack = hudRgba(0, 0, 0);
void setDarkMode(bool on);   // dark: steel frames/selection, gold text becomes pale steel (never dark-on-dark)
bool darkMode();

uint32_t qualityColor(uint32_t q);          // grey, white, green, blue, purple, orange
uint32_t classColor(uint32_t cls);
uint32_t powerColor(uint8_t type);
const char* className(uint32_t cls);

}  // namespace ui
