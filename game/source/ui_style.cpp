#include "ui_style.hpp"
#include "../../common/save_paths.h"   // datapaths: lang tables live with the chosen version's packs

#include <stdio.h>
#include <string.h>

#include <algorithm>
#include <unordered_map>
#include <utility>
#include <vector>

// The platform's text-entry dialog (the Vita IME behind the login screens) follows the interface
// language: setLanguage tells it, weakly, so PC tests linking ui_style alone need no stub.
extern "C" __attribute__((weak)) void compatSetImeLanguage(int lang);
// The frame/bar the platform draws around the menu window follow the theme too (panel_chrome.hpp).
extern "C" __attribute__((weak)) void compatSetDarkMode(int on);

namespace ui {

int g_lang = 0;
namespace { bool g_dark = false; }
bool darkMode() { return g_dark; }
void setDarkMode(bool on) {
    g_dark = on;
    if (compatSetDarkMode) compatSetDarkMode(on ? 1 : 0);
    if (on) {
        kBg = hudRgba(10, 11, 13); kBgLight = hudRgba(24, 27, 32); kPanel = hudRgba(18, 20, 24, 240);
        kRow = hudRgba(32, 36, 42, 220); kRowAlt = hudRgba(25, 28, 33, 220); kRowSel = hudRgba(54, 62, 72, 240);
        kFrame = hudRgba(108, 118, 130); kFrameDim = hudRgba(64, 70, 78);
        kFrameArtTint = hudRgba(95, 120, 255);   // gold frame art x this = steel grey (blue channel kept, red/green cut)
        kGold = hudRgba(206, 215, 225); kText = hudRgba(232, 235, 238); kGrey = hudRgba(156, 163, 171);
        kYellow = hudRgba(192, 206, 222);
    } else {
        kBg = hudRgba(14, 11, 8); kBgLight = hudRgba(30, 24, 17); kPanel = hudRgba(22, 18, 13, 240);
        kRow = hudRgba(36, 29, 20, 220); kRowAlt = hudRgba(28, 23, 16, 220); kRowSel = hudRgba(78, 60, 22, 240);
        kFrame = hudRgba(176, 140, 64); kFrameDim = hudRgba(96, 78, 40);
        kFrameArtTint = hudRgba(255, 255, 255);
        kGold = hudRgba(255, 209, 0); kText = hudRgba(238, 232, 214); kGrey = hudRgba(150, 146, 136);
        kYellow = hudRgba(255, 230, 60);
    }
}   // 6.20: English by default (0), also in the main menu

namespace {
const char* const kLangCodes[kLangCount] = {"enUS", "ruRU", "esES", "deDE", "frFR", "ptBR"};
const char* const kLangNames[kLangCount] = {"English", "Русский", "Español", "Deutsch", "Français", "Português (BR)"};
std::unordered_map<std::string, std::string> g_tr;
void rebuildTemplates();   // below, with trText
std::unordered_map<std::string, std::string> g_global;    // globalstrings.txt by GlobalStrings key (raw values)
std::unordered_map<std::string, std::string> g_fallback;  // curated GlobalStrings values by our English tr() key
int g_loadedLang = -1;

// --- Tier0 G11: a hand-placed/updated language table is untrusted input. Entries are
// validated at load against their English key (the same specifier check the bundled-table
// checker runs), files are size/entry/line capped, and table text is never a printf format
// (trFormat substitutes into it). A bad entry is dropped, so that line falls back to English
// instead of crashing on draw or losing the name/number it carries.
struct FmtSpec { int pos = 0; char conv = 0; std::string text; };   // pos: 0 sequential, else %N$

bool parseFmtSpecs(const std::string& s, std::vector<FmtSpec>& specs, int& percents) {
    specs.clear();
    percents = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '%') continue;
        if (i + 1 < s.size() && s[i + 1] == '%') { ++percents; ++i; continue; }
        size_t j = i + 1;
        int pos = 0;
        size_t digits = j;
        while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
        if (j > digits && j < s.size() && s[j] == '$') {   // positional %2$s
            pos = 0;
            for (size_t k = digits; k < j; ++k) { pos = pos * 10 + (s[k] - '0'); if (pos > 16) return false; }
            if (pos < 1 || pos > 16) return false;
            ++j;
        } else j = digits;
        while (j < s.size() && strchr("-+ #0", s[j])) ++j;
        int width = 0;
        while (j < s.size() && s[j] >= '0' && s[j] <= '9') { width = width * 10 + (s[j++] - '0'); if (width > 32) return false; }
        if (j < s.size() && s[j] == '.') {
            ++j;
            int prec = 0;
            bool any = false;
            while (j < s.size() && s[j] >= '0' && s[j] <= '9') { prec = prec * 10 + (s[j++] - '0'); any = true; if (prec > 9) return false; }
            if (!any || prec > 9) return false;
        }
        if (j >= s.size() || !strchr("sdiufFeEgGxXoc", s[j])) return false;   // no %n, %*, %ls, stray %
        specs.push_back({pos, s[j], s.substr(i, j - i + 1)});
        i = j;
    }
    return true;
}

std::vector<std::string> buttonPlaceholders(const std::string& s) {
    std::vector<std::string> out;
    for (size_t i = 0; i + 1 < s.size(); ++i) {
        if (s[i] != '{') continue;
        size_t j = i + 1;
        while (j < s.size() && ((s[j] >= 'A' && s[j] <= 'Z') || (s[j] >= 'a' && s[j] <= 'z'))) ++j;
        if (j > i + 1 && j < s.size() && s[j] == '}') out.push_back(s.substr(i, j - i + 1));
    }
    std::sort(out.begin(), out.end());
    return out;
}

// A translation may reorder with positional specifiers (%2$s %1$s) or keep the English order,
// but it must carry exactly the English placeholders: none dropped, none extra, none retyped.
bool validTranslation(const std::string& key, const std::string& value) {
    std::vector<FmtSpec> ks, vs;
    int kp = 0, vp = 0;
    if (!parseFmtSpecs(key, ks, kp) || !parseFmtSpecs(value, vs, vp)) return false;
    if (kp != vp || ks.size() != vs.size()) return false;
    for (const FmtSpec& k : ks) if (k.pos) return false;   // English keys are sequential
    bool positional = false, sequential = false;
    std::vector<bool> seen(ks.size(), false);
    for (size_t i = 0; i < vs.size(); ++i) {
        if (vs[i].pos) {
            positional = true;
            const size_t at = (size_t)vs[i].pos - 1;
            if (at >= ks.size() || seen[at] || vs[i].conv != ks[at].conv) return false;
            seen[at] = true;
        } else {
            sequential = true;
            if (vs[i].conv != ks[i].conv) return false;
        }
    }
    if (positional && sequential) return false;
    return buttonPlaceholders(key) == buttonPlaceholders(value);
}

// \\n \\t \\r \\ddd escapes, checked: \\000 and other controls, \\ddd past 255, and raw control
// bytes (including an embedded NUL) reject the entry instead of truncating/masking the label.
bool unescapeChecked(const std::string& s, std::string& o) {
    o.clear();
    for (size_t i = 0; i < s.size(); ++i) {
        const unsigned char raw = (unsigned char)s[i];
        if (raw < 0x20 || raw == 0x7F) return false;
        if (s[i] != '\\' || i + 1 >= s.size()) { o += s[i]; continue; }
        const char c = s[++i];
        if (c == 'n') o += '\n';
        else if (c == 't') o += '\t';
        else if (c == 'r') o += '\r';
        else if (c >= '0' && c <= '9') {
            int v = c - '0';
            for (int n = 1; n < 3 && i + 1 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '9'; ++n)
                v = v * 10 + (s[++i] - '0');
            if (v > 255 || v == 0x7F || (v < 0x20 && v != '\n' && v != '\t' && v != '\r')) return false;
            o += (char)v;
        } else o += c;
    }
    return true;
}

// Read a whole table file under hard caps. An overlong line is skipped whole (never split
// into a fragment that becomes a bogus key); a file past the byte/entry caps is refused
// whole (false) so the caller keeps the previous table / falls back to the bundled one.
bool readTableLines(const char* path, size_t maxBytes, size_t maxLines, size_t maxLine,
                    std::vector<std::string>& lines) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    lines.clear();
    std::string line;
    bool skipLine = false;
    size_t total = 0;
    char buf[8192];
    size_t got;
    while ((got = fread(buf, 1, sizeof buf, f)) > 0) {
        total += got;
        if (total > maxBytes) { fclose(f); return false; }
        for (size_t i = 0; i < got; ++i) {
            if (buf[i] == '\n') {
                if (!skipLine) {
                    while (!line.empty() && line.back() == '\r') line.pop_back();
                    lines.push_back(line);
                    if (lines.size() > maxLines) { fclose(f); return false; }
                }
                line.clear();
                skipLine = false;
            } else if (!skipLine) {
                line += buf[i];
                if (line.size() > maxLine) { skipLine = true; line.clear(); }
            }
        }
    }
    const bool readError = ferror(f) != 0;
    fclose(f);
    if (readError) return false;
    if (!skipLine && !line.empty()) {
        while (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
        if (lines.size() > maxLines) return false;
    }
    return true;
}

bool loadLangFile(const char* path) {
    std::vector<std::string> lines;
    if (!readTableLines(path, 4u << 20, 20000, 8192, lines)) return false;
    std::unordered_map<std::string, std::string> table;
    for (const std::string& line : lines) {
        const size_t tab = line.find('\t');
        if (tab == std::string::npos) continue;
        std::string key, value;
        if (!unescapeChecked(line.substr(0, tab), key) || !unescapeChecked(line.substr(tab + 1), value)) continue;
        if (key.empty() || value.empty() || key.size() > 4096 || value.size() > 4096) continue;
        if (!validTranslation(key, value)) continue;   // bad specifiers: English for that line
        table.emplace(std::move(key), std::move(value));   // first wins, as before
    }
    if (table.empty()) return false;
    g_tr = std::move(table);
    rebuildTemplates();
    return true;
}

// The GlobalStrings keys whose text this interface actually shows, mapped to the English key tr() / trText()
// look up. A key the client's file does not have (or whose value carries a %s placeholder) simply never
// fills anything, so an entry here can only help; the first key listed for an English text wins.
struct GlobalKey { const char* key; const char* en; };
const GlobalKey kGlobalKeys[] = {
    {"CANCEL", "Cancel"}, {"ACCEPT", "Accept"}, {"CLOSE", "Close"}, {"OKAY", "Okay"}, {"YES", "Yes"}, {"NO", "No"},
    {"CONTINUE", "Continue"}, {"DELETE", "Delete"}, {"APPLY", "Apply"}, {"SAVE", "Save"}, {"CREATE", "Create"},
    {"REMOVE", "Remove"}, {"ADD", "Add"}, {"CLEAR", "Clear"}, {"OPEN", "Open"}, {"USE", "Use"}, {"READ", "Read"},
    {"EQUIP", "Equip"}, {"SPLIT", "Split"}, {"MOVE", "Move"}, {"LEARN", "Learn"}, {"REPAIR", "Repair"},
    {"INVITE", "Invite"}, {"INSPECT", "Inspect"}, {"DUEL", "Duel"}, {"FOLLOW", "Follow"}, {"ABANDON", "Abandon"},
    {"COMPLETE", "Complete"}, {"NAME", "Name"}, {"ITEM", "Item"}, {"RANK", "Rank"}, {"QUANTITY", "Quantity:"},
    {"SPELLBOOK_ABILITIES_BUTTON", "Spellbook"}, {"TALENTS_BUTTON", "Talents"}, {"TALENTS", "Talents"},
    {"QUESTLOG_BUTTON", "Quest log"}, {"SOCIAL_BUTTON", "Social"}, {"QUESTS_LABEL", "Quests"}, {"QUEST", "Quest"},
    {"SKILLS", "Skills"}, {"REPUTATION", "Reputation"}, {"EQUIPMENT", "Equipment"}, {"CHARACTER_BUTTON", "Characters"},
    {"GROUP", "Group"}, {"GUILD", "Guild"}, {"PARTY", "Party"}, {"RAID", "Raid"}, {"FRIENDS", "Friends"},
    {"IGNORE", "Ignore"}, {"WHO", "Who"}, {"CHANNELS", "Channels"}, {"EMOTES", "Emotes"}, {"ADD_FRIEND", "Add friend"},
    {"LEAVE_PARTY", "Leave party"}, {"SAY", "Say"}, {"YELL", "Yell"}, {"WHISPER", "Whisper"},
    {"COMBAT", "Combat"}, {"CHAT", "Chat"}, {"MESSAGE", "Message"}, {"SYSTEM", "System"}, {"ZONE", "Zone"},
    {"TARGET", "Target"}, {"LEVEL", "Level"}, {"ARMOR", "Armor"}, {"DAMAGE", "Damage"}, {"DEFENSE", "Defense"},
    {"BLOCK", "Block"}, {"DODGE", "Dodge"}, {"PARRY", "Parry"}, {"ATTACK", "Attack"}, {"ATTACK_POWER", "Attack power"},
    {"DURABILITY", "Durability"}, {"PASSIVE", "Passive"}, {"GOLD", "Gold"}, {"AMMO", "Ammo"},
    {"BAG_NAME_BACKPACK", "Backpack"}, {"KEYRING", "Keyring"}, {"PET", "Pet"}, {"DISMISS_PET", "Dismiss"},
    {"RENAME_PET", "Rename"}, {"ABANDON_PET", "Abandon"},
    {"BUY", "Buy"}, {"SELL", "Sell"}, {"BANK", "Bank"}, {"TRADE", "Trade"}, {"BID", "Bid"}, {"BROWSE", "Browse"},
    {"LOOT_NEED", "Need"}, {"LOOT_GREED", "Greed"}, {"PASS", "Pass"}, {"LOOT_ROLL", "Loot roll"},
    {"MALE", "Male"}, {"FEMALE", "Female"}, {"RACE", "Race"}, {"CLASS", "Class"},
    {"FACTION_ALLIANCE", "Alliance"}, {"FACTION_HORDE", "Horde"}, {"REALM", "Realm"}, {"PASSWORD", "Password"},
    {"ACCOUNT_NAME", "Account Name"}, {"LOGIN", "Login"}, {"QUIT", "Quit"}, {"LANGUAGE", "Language"},
    {"CAMERA_LABEL", "Camera"}, {"ENTER_WORLD", "Enter World"}, {"CREATE_NEW_CHARACTER", "Create New Character"},
    {"ERR_OUT_OF_RANGE", "Out of range"}, {"ERR_SPELL_OUT_OF_RANGE", "Out of range"},
    {"ERR_INV_FULL", "Inventory is full"}, {"ERR_NOT_ENOUGH_MANA", "Not enough mana"},
    {"ERR_NOT_ENOUGH_RAGE", "Not enough rage"}, {"ERR_NOT_ENOUGH_ENERGY", "Not enough energy"},
    {"ERR_SPELL_COOLDOWN", "Spell is not ready yet"}, {"ERR_ABILITY_COOLDOWN", "Ability is not ready yet"},
    {"ERR_ITEM_COOLDOWN", "Item is not ready yet"}, {"ERR_QUEST_LOG_FULL", "Your quest log is full."},
    {"ERR_TRADE_CANCELLED", "Trade cancelled."}, {"ERR_TRADE_COMPLETE", "Trade complete."},
    {"ERR_MAIL_SENT", "Mail sent."}, {"ERR_INVALID_TARGET", "Invalid target"},
    {"DECLINE", "Decline"}, {"ALL", "All"}, {"NONE", "none"}, {"BACK", "Back"}, {"TRADE_SKILLS", "Crafting"},
    {"LOOT", "Loot"}, {"MAIL_LABEL", "Mail"}, {"TRAINER", "Trainer"}, {"STACK_SPLIT", "Split"},
};

// A GlobalStrings value fit to show as a plain label: colour codes (|cffxxxxxx ... |r) stripped, and
// rejected when it still carries markup or a % placeholder (those need arguments we do not have).
bool plainGlobalValue(const std::string& raw, std::string& out) {
    out.clear();
    if (raw.size() > 256) return false;
    for (size_t i = 0; i < raw.size(); ++i) {
        const unsigned char c = (unsigned char)raw[i];
        if (c < 0x20 || c == 0x7F) return false;   // a plain label is one line, no controls/NUL
        if (raw[i] != '|') { out += raw[i]; continue; }
        if (i + 1 < raw.size() && raw[i + 1] == 'r') { ++i; continue; }
        if (i + 9 < raw.size() && raw[i + 1] == 'c') {
            bool hex = true;
            for (size_t k = i + 2; k < i + 10; ++k) {
                const char h = raw[k];
                hex = hex && ((h >= '0' && h <= '9') || (h >= 'a' && h <= 'f') || (h >= 'A' && h <= 'F'));
            }
            if (!hex) return false;   // |c without 8 hex digits eats nothing: not a plain label
            i += 9;
            continue;
        }
        return false;   // a hyperlink / texture / escaped pipe: not a plain label
    }
    return !out.empty() && out.find('%') == std::string::npos;
}

bool localeMatchesUi(const std::string& fileLocale) {
    if (fileLocale.empty() || fileLocale == "auto") return true;   // no locale recorded: the file was placed by hand
    const std::string ui = kLangCodes[g_lang >= 0 && g_lang < kLangCount ? g_lang : 0];
    if (fileLocale == ui) return true;
    const bool fileEs = fileLocale == "esES" || fileLocale == "esMX";
    return fileEs && ui == "esES";   // the two Spanish clients share one interface table
}
}  // namespace

bool loadLanguageTable(const char* path) { return loadLangFile(path); }

bool loadGlobalStrings(const char* path) {
    std::vector<std::string> lines;
    if (!readTableLines(path, 8u << 20, 40000, 16384, lines)) return false;   // absent/oversized: previous stays
    std::unordered_map<std::string, std::string> table;
    std::string fileLocale;
    for (const std::string& line : lines) {
        if (!line.empty() && line[0] == '#') {   // the converter's header: "... (locale deDE); ..."
            const size_t at = line.find("(locale ");
            if (at != std::string::npos) {
                size_t b = at + 8, e = b;
                while (e < line.size() && line[e] != ')' && line[e] != ' ' && line[e] != ';') ++e;
                fileLocale = line.substr(b, e - b);
            }
            continue;
        }
        const size_t tab = line.find('\t');
        if (tab == std::string::npos || tab == 0 || tab > 128) continue;
        const std::string key = line.substr(0, tab);
        bool keyOk = true;
        for (char c : key)
            keyOk = keyOk && ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
                              c == '_' || c == '.' || c == '-');
        std::string value;
        if (!keyOk || !unescapeChecked(line.substr(tab + 1), value) || value.size() > 8192) continue;
        table[key] = std::move(value);   // a repeated key: the last value, as in Lua
    }
    if (table.empty()) return false;
    g_global = std::move(table);
    g_fallback.clear();
    if (!localeMatchesUi(fileLocale)) return true;   // another language's file: raw lookups only, no UI fallback
    for (const GlobalKey& gk : kGlobalKeys) {
        if (g_fallback.count(gk.en)) continue;
        auto it = g_global.find(gk.key);
        if (it == g_global.end()) continue;
        std::string value;
        if (plainGlobalValue(it->second, value) && value != gk.en) g_fallback.emplace(gk.en, value);
    }
    return true;
}

const char* globalString(const char* key) {
    auto it = g_global.find(key);
    return it == g_global.end() ? nullptr : it->second.c_str();
}
int globalStringsCount() { return (int)g_global.size(); }

void setLanguage(int lang) {
    if (lang < 0) lang = 0;
    if (lang >= kLangCount) lang = kLangCount - 1;
    g_lang = lang;
    if (compatSetImeLanguage) compatSetImeLanguage(lang);
    if (lang == g_loadedLang) return;
    g_loadedLang = lang;
    g_tr.clear();
    rebuildTemplates();
    g_global.clear();
    g_fallback.clear();
    loadGlobalStrings(datapaths::dataFile("globalstrings.txt").c_str());   // absent: no fallback, nothing breaks
    if (lang <= 1) return;
    char path[128];
    if (loadLangFile(datapaths::dataFile(std::string("lang_") + kLangCodes[lang] + ".txt").c_str())) return;
    snprintf(path, sizeof path, "romfs:/lang_%s.txt", kLangCodes[lang]);
    loadLangFile(path);   // no file: English texts, the chosen language is kept in pad.txt
}

const char* languageCode(int lang) { return lang >= 0 && lang < kLangCount ? kLangCodes[lang] : kLangCodes[0]; }
int languageIndex(const char* code) {
    if (!code) return -1;
    for (int i = 0; i < kLangCount; ++i) if (!strcmp(code, kLangCodes[i])) return i;
    return -1;
}
namespace { unsigned g_installedLangs = (1u << kLangCount) - 1; }
void setInstalledLanguages(unsigned mask) { g_installedLangs = mask ? mask : (1u << kLangCount) - 1; }
bool languageDataInstalled(int lang) { return lang >= 0 && lang < kLangCount && (g_installedLangs & (1u << lang)); }
const char* languageName(int lang) { return lang >= 0 && lang < kLangCount ? kLangNames[lang] : kLangNames[0]; }

const char* tr(const char* en, const char* ru) {
    if (g_lang == 1) return ru;
    if (g_lang <= 0) return en;
    auto it = g_tr.find(en);   // the language table wins; globalstrings.txt only fills its gaps
    if (it != g_tr.end()) return it->second.c_str();
    auto fb = g_fallback.find(en);
    return fb == g_fallback.end() ? en : fb->second.c_str();
}

std::string trFormat(const char* en, const char* ru, std::initializer_list<TrArg> args) {
    const std::string key = en ? en : "";
    std::string trans = tr(en, ru);
    std::vector<FmtSpec> ks;
    int percents = 0;
    if (!parseFmtSpecs(key, ks, percents) || ks.size() != args.size() || !validTranslation(key, trans))
        trans = key;
    std::vector<FmtSpec> vs;
    parseFmtSpecs(trans, vs, percents);
    const std::vector<TrArg> argv(args);
    std::string out;
    size_t specAt = 0;
    for (size_t i = 0; i < trans.size();) {
        if (trans[i] != '%') { out += trans[i++]; continue; }
        if (i + 1 < trans.size() && trans[i + 1] == '%') { out += '%'; i += 2; continue; }
        if (specAt >= vs.size()) { out += trans[i++]; continue; }   // unreachable after validation
        const FmtSpec& spec = vs[specAt++];
        const size_t argAt = spec.pos ? (size_t)spec.pos - 1 : specAt - 1;
        i += spec.text.size();
        if (argAt >= argv.size() || argAt >= ks.size()) continue;
        // Format by the English specifier (never the table's), with the argument's own type.
        const std::string& fmt = ks[argAt].text;
        const TrArg& a = argv[argAt];
        char buf[512];
        int n = -1;
        switch (ks[argAt].conv) {
            case 's': n = snprintf(buf, sizeof buf, fmt.c_str(), a.s.c_str()); break;
            case 'd': case 'i': case 'c': n = snprintf(buf, sizeof buf, fmt.c_str(), (int)a.i); break;
            case 'u': case 'x': case 'X': case 'o': n = snprintf(buf, sizeof buf, fmt.c_str(), (unsigned)a.u); break;
            default: n = snprintf(buf, sizeof buf, fmt.c_str(), a.d); break;
        }
        if (n > 0) out.append(buf, (size_t)std::min(n, (int)sizeof buf - 1));
    }
    return out;
}

uint32_t qualityColor(uint32_t q) {
    switch (q) {
        case 0: return hudRgba(157, 157, 157);
        case 1: return hudRgba(255, 255, 255);
        case 2: return hudRgba(30, 255, 0);
        case 3: return hudRgba(0, 140, 255);
        case 4: return hudRgba(190, 90, 255);
        case 5: return hudRgba(255, 128, 0);
        default: return kText;
    }
}

uint32_t classColor(uint32_t cls) {
    switch (cls) {
        case 1: return hudRgba(199, 156, 110);
        case 2: return hudRgba(245, 140, 186);
        case 3: return hudRgba(171, 212, 115);
        case 4: return hudRgba(255, 245, 105);
        case 5: return hudRgba(255, 255, 255);
        case 7: return hudRgba(0, 112, 222);
        case 8: return hudRgba(105, 204, 240);
        case 9: return hudRgba(148, 130, 201);
        case 11: return hudRgba(255, 125, 10);
        default: return hudRgba(180, 180, 180);
    }
}

uint32_t powerColor(uint8_t type) {
    switch (type) {
        case 1: return hudRgba(220, 40, 40);
        case 2: return hudRgba(220, 130, 40);
        case 3: return hudRgba(240, 225, 40);
        default: return hudRgba(50, 100, 245);
    }
}

const char* className(uint32_t cls) {
    switch (cls) {
        case 1: return tr("Warrior", "Воин");
        case 2: return tr("Paladin", "Паладин");
        case 3: return tr("Hunter", "Охотник");
        case 4: return tr("Rogue", "Разбойник");
        case 5: return tr("Priest", "Жрец");
        case 7: return tr("Shaman", "Шаман");
        case 8: return tr("Mage", "Маг");
        case 9: return tr("Warlock", "Чернокнижник");
        case 11: return tr("Druid", "Друид");
        default: return "";
    }
}

// ------------------------------------------------------------------ session / result lines (trText)
// The network layer writes its lines in English; they are translated here, where they are shown.
// Three kinds of key, all with the English text as the key (the lang_<code>.txt tables use the same
// keys, so a table entry for any of these wins for its language):
//   exact    - the whole line ("You are dead.")
//   template - the line with %s where a name / number / item goes ("You gain %s experience."); the
//              captures are substituted into the translation in order, so word order may change
//   prefix   - a known opening plus the server's own rest ("Quest accepted: " + title)
// A line none of them knows stays English (server / player text is never guessed at), except that a
// known exact tail after ": " is translated ("Fireball: Out of range" -> the reason in our language).
namespace {
struct Pair { const char* en; const char* ru; };
static const Pair kExact[] = {
    {"No target", "Нет цели"}, {"Loot", "Обыскать"},
    {"Talk", "Говорить"}, {"Quest", "Задание"},
    {"Buy", "Купить"}, {"Train", "Учиться"},
    {"Open", "Открыть"}, {"Use", "Использовать"},
    {"Mail", "Почта"}, {"Bank", "Банк"},
    {"Auction", "Аукцион"}, {"Fly", "Полёт"},
    {"Herb", "Собрать"}, {"Mine", "Добыть"},
    {"Pick", "Взломать"}, {"Requires Herbalism", "Нужно травничество"},
    {"Requires Mining", "Нужно горное дело"}, {"Requires Lockpicking", "Нужно умение взлома"},
    {"Requires a key", "Нужен ключ"}, {"You can't open that", "Это не открыть"},
    {"Too far away", "Слишком далеко"}, {"You are too far away", "Вы слишком далеко"},
    {"You are too far away to loot that corpse", "Слишком далеко, чтобы обыскать"}, {"Nothing to loot", "Нечего добыть"},
    {"It is hostile to you", "Он враждебен к вам"}, {"Ghosts can only talk to spirit healers", "Призрак может говорить только с целителем душ"},
    {"You are dead (release your spirit first)", "Вы мертвы (сначала освободите дух)"}, {"Your bags are full.", "Ваши сумки полны."},
    {"You don't have enough money.", "Недостаточно денег."}, {"Trade cancelled.", "Обмен отменён."},
    {"Trade complete.", "Обмен завершён."}, {"Mail sent.", "Письмо отправлено."},
    {"You have new mail.", "У вас новое письмо."}, {"Auction created.", "Лот выставлен."},
    {"Auction cancelled.", "Лот снят."}, {"Bid accepted.", "Ставка принята."},
    {"You take a flight.", "Вы отправляетесь в полёт."}, {"New flight path discovered!", "Открыт новый маршрут полёта!"},
    {"You have no talent points.", "Нет очков талантов."}, {"You need the talent before it first.", "Сначала изучите предыдущий талант."},
    {"You already know every rank of that talent.", "Все ранги таланта уже изучены."}, {"You bought a bank slot.", "Ячейка банка куплена."},
    {"You are already there.", "Вы уже здесь."}, {"You haven't learned that flight path yet.", "Этот маршрут ещё не открыт."},
    {"There is no flight path to that destination.", "Туда нет маршрута."}, {"Your bid is too low.", "Ставка слишком мала."},
    {"You cannot bid on your own auction.", "Нельзя делать ставку на свой лот."}, {"Unequip it first.", "Сначала снимите предмет."},
    {"You are already trading.", "Вы уже торгуете."}, {"Whom to send it to?", "Кому отправить?"},
    {"A letter needs a subject.", "У письма должна быть тема."}, {"You don't have enough money (postage is 30c).", "Недостаточно денег (почтовый сбор 30м)."},
    {"Choose a reward first.", "Сначала выберите награду."}, {"Choose a reward first (tap it)", "Сначала выберите награду (нажмите на неё)"},
    {"Your target is dead", "Ваша цель мертва"}, {"You cannot attack that target", "Эту цель нельзя атаковать"},
    {"Already casting", "Уже произносится"}, {"You are dead.", "Вы мертвы."},
    {"You are alive again.", "Вы снова живы."}, {"Friend added", "Друг добавлен"},
    {"Friend removed", "Друг удалён"}, {"Player not found", "Игрок не найден"},
    {"Player ignored", "Игрок в списке игнора"}, {"No longer ignored", "Игрок убран из игнора"},
    {"Already on your friend list", "Уже в списке друзей"}, {"Trade declined", "Обмен отклонён"},
    {"That player is busy", "Игрок занят"}, {"Trade target is too far away", "Игрок слишком далеко"},
    {"Your corpse could not be found.", "Ваше тело не найдено."}, {"This vendor has nothing to sell.", "Торговцу нечего продать."},
    {"Nothing to repair.", "Нечего чинить."}, {"Your quest log is full.", "Журнал заданий полон."},
    {"That item is sold out.", "Товар распродан."}, {"No recent enemy", "Нет недавнего врага"},
    {"Your target has no target", "У вашей цели нет цели"}, {"Target a player first", "Сначала выберите игрока"},
    {"Binding cancelled", "Привязка отменена"}, {"You are dead", "Вы мертвы"},
    {"You have no target", "Нет цели"}, {"Invalid target", "Неверная цель"},
    {"Out of range", "Слишком далеко"}, {"Not enough mana", "Недостаточно маны"},
    {"Not enough rage", "Недостаточно ярости"}, {"Not enough energy", "Недостаточно энергии"},
    {"Not enough focus", "Недостаточно концентрации"}, {"Spell is not ready yet", "Заклинание ещё не готово"},
    {"Ability is not ready yet", "Способность ещё не готова"}, {"Item is not ready yet", "Предмет ещё не готов"},
    {"Another action is in progress", "Выполняется другое действие"}, {"Interrupted", "Прервано"},
    {"You are facing the wrong way", "Вы смотрите не в ту сторону"}, {"You must be standing", "Нужно встать"},
    {"Inventory is full", "Инвентарь полон"}, {"That bag is full", "Сумка полна"},
    {"Out of ammo", "Нет боеприпасов"}, {"Target not in line of sight", "Цель вне поля зрения"},
    {"Can't do that while moving", "Нельзя делать это на ходу"}, {"You can't do that yet", "Пока нельзя"},
    {"You can't carry any more of those items", "Больше таких предметов не унести"}, {"You can't carry any more of those items.", "Больше таких предметов не унести."},
    {"You can't learn that yet.", "Пока нельзя изучить."}, {"You don't have permission to loot that corpse.", "Вы не можете обыскать это тело."},
    {"You are too far away to loot that corpse.", "Слишком далеко, чтобы обыскать."}, {"You cannot loot that.", "Это нельзя обыскать."},
    {"Someone is already looting that corpse.", "Тело уже обыскивают."}, {"You must be facing the corpse to loot it.", "Повернитесь к телу, чтобы обыскать."},
    {"You need to be standing up to loot something!", "Чтобы обыскать, нужно встать!"}, {"Target is friendly", "Цель дружественна"},
    {"Target is hostile", "Цель враждебна"}, {"Target needs to be in front of you", "Цель должна быть перед вами"},
    {"You must be in front of your target", "Встаньте перед целью"}, {"Target too close", "Цель слишком близко"},
    {"You are already in a duel", "Вы уже участвуете в дуэли"}, {"You decline the duel.", "Вы отказались от дуэли."},
    {"The duel was cancelled.", "Дуэль отменена."}, {"Empty slot", "Пустая ячейка"},
    {"You are in combat", "Вы в бою"}, {"You are already at full Health", "Ваше здоровье уже полное"},
    {"You are already at full power", "Ваша энергия уже полная"}, {"That creature is already being tamed", "Это существо уже приручают"},
    {"You already control a charmed creature", "Вы уже управляете очарованным существом"}, {"You already control a summoned creature", "Вы уже управляете призванным существом"},
    {"Already open", "Уже открыто"}, {"A more powerful spell is already active", "Более сильное заклинание уже действует"},
    {"Autotrack interrupted", "Автовыбор прерван"}, {"Target can't be charmed", "Цель нельзя очаровать"},
    {"Item cannot be disenchanted", "Предмет нельзя распылить"}, {"There are no gems in this", "Здесь нет самоцветов"},
    {"Target is tapped", "Цель уже занята другим игроком"}, {"You can't start a duel while invisible", "Нельзя начать дуэль, будучи невидимым"},
    {"You can't start a duel while stealthed", "Нельзя начать дуэль в незаметности"}, {"You are too close to enemies", "Вы слишком близко к врагам"},
    {"Can't do that while charmed", "Нельзя делать это под очарованием"}, {"That is already being used", "Это уже используется"},
    {"Can't do that while confused", "Нельзя делать это в замешательстве"}, {"Dont report", "Не сообщать"},
    {"Must have the proper item equipped", "Нужен подходящий предмет в экипировке"}, {"Must have the right weapon equipped", "Нужно подходящее оружие в экипировке"},
    {"Must have the right weapon in the main hand", "Нужно подходящее оружие в правой руке"}, {"Must have the right item in the off hand", "Нужен подходящий предмет в левой руке"},
    {"Internal error", "Внутренняя ошибка"}, {"Fizzled", "Заклинание не удалось"},
    {"Can't do that while fleeing", "Нельзя делать это в бегстве"}, {"That food's level is not high enough for your pet", "Уровень этой еды слишком низок для вашего питомца"},
    {"Target is too high level", "Уровень цели слишком высок"}, {"Hunger satiated", "Голод утолён"},
    {"Immune", "Невосприимчивость"}, {"Item is already enchanted", "Предмет уже зачарован"},
    {"Item is gone", "Предмет исчез"}, {"Tried to enchant an item that didn't exist", "Попытка зачаровать несуществующий предмет"},
    {"You are not high enough level", "Ваш уровень недостаточно высок"}, {"Target is too low level", "Уровень цели слишком низок"},
    {"Skill not high enough", "Навык недостаточно высок"}, {"Your weapon hand is empty", "Ваша рука с оружием пуста"},
    {"Ammo needs to be in the paper doll ammo slot before it can be fired", "Боеприпасы должны лежать в ячейке боеприпасов, чтобы стрелять"}, {"Requires an ammo pouch", "Нужен подсумок для боеприпасов"},
    {"Requires exotic ammo", "Нужны особые боеприпасы"}, {"No path available", "Нет доступного пути"},
    {"You must be behind your target", "Встаньте позади цели"}, {"Your cast didn't land in fishable water", "Поплавок не попал в воду, где есть рыба"},
    {"You can't use that here", "Здесь это использовать нельзя"}, {"You are not in control of your actions", "Вы не контролируете свои действия"},
    {"Spell not learned", "Заклинание не изучено"}, {"You are mounted", "Вы верхом"},
    {"You are in flight", "Вы в полёте"}, {"You are on a transport", "Вы на транспорте"},
    {"You are in shapeshift form", "Вы в облике зверя"}, {"You must be standing to do that", "Нужно встать, чтобы сделать это"},
    {"You can only use this on an object you own", "Это можно использовать только на своём предмете"}, {"Tried to enchant a trade item, but not trading", "Попытка зачаровать предмет обмена вне обмена"},
    {"You have to be unsheathed to do that!", "Сначала достаньте оружие!"}, {"Can't cast as ghost", "Призрак не может колдовать"},
    {"No charges remain", "Зарядов не осталось"}, {"You haven't selected a champion", "Вы не выбрали чемпиона"},
    {"That ability requires combo points", "Для этой способности нужны очки серии"}, {"Dueling isn't allowed here", "Здесь дуэли запрещены"},
    {"Not enough endurance", "Недостаточно выносливости"}, {"There aren't any fish here", "Здесь нет рыбы"},
    {"Can't use items while shapeshifted", "В облике зверя предметами пользоваться нельзя"}, {"You can't mount here", "Здесь нельзя сесть верхом"},
    {"You do not have a pet", "У вас нет питомца"}, {"Not enough power", "Недостаточно энергии"},
    {"Nothing to dispel", "Нечего рассеивать"}, {"Nothing to steal", "Нечего украсть"},
    {"Cannot use while swimming", "Нельзя использовать во время плавания"}, {"Can only use during the day", "Можно использовать только днём"},
    {"Can only use indoors", "Можно использовать только в помещении"}, {"Can only use while mounted", "Можно использовать только верхом"},
    {"Can only use during the night", "Можно использовать только ночью"}, {"Can only use outside", "Можно использовать только на улице"},
    {"Must be in the right form", "Нужен правильный облик"}, {"You must be in stealth mode", "Нужно быть в незаметности"},
    {"Can only use while swimming", "Можно использовать только во время плавания"}, {"Can't use that ability while pacified", "Нельзя использовать эту способность в умиротворении"},
    {"You are possessed", "Вы одержимы"}, {"Reagents", "Нужны реагенты"},
    {"You need to be in a certain area", "Нужно находиться в определённой области"}, {"Requires a spell focus nearby", "Рядом нужен фокус заклинаний"},
    {"You are unable to move", "Вы не можете двигаться"}, {"Can't do that while silenced", "Нельзя делать это под немотой"},
    {"You have already learned the spell", "Вы уже изучили это заклинание"}, {"The spell is not available to you", "Это заклинание вам недоступно"},
    {"Can't do that while stunned", "Нельзя делать это в оглушении"}, {"Target is in combat", "Цель в бою"},
    {"Target is currently dueling", "Цель сейчас участвует в дуэли"}, {"Target is too enraged to be charmed", "Цель слишком разъярена, чтобы её очаровать"},
    {"The target can't be in combat", "Цель не должна быть в бою"}, {"Can't target players", "Нельзя выбирать игроков целью"},
    {"Target is alive", "Цель жива"}, {"Target is not in your party", "Цель не в вашей группе"},
    {"Creature must be looted first", "Сначала обыщите существо"}, {"Target is not a player", "Цель не является игроком"},
    {"No pockets to pick", "Карманы пусты"}, {"Target has no weapons equipped", "У цели нет оружия в экипировке"},
    {"Creature is not skinnable", "С этого существа нельзя снять шкуру"}, {"Thirst satiated", "Жажда утолена"},
    {"You have too many of that item already", "У вас уже слишком много таких предметов"}, {"Totems", "Нужны тотемы"},
    {"Not enough training points", "Недостаточно очков обучения"}, {"Failed attempt", "Попытка не удалась"},
    {"Target needs to be behind you", "Цель должна быть позади вас"}, {"Your pet doesn't like that food", "Вашему питомцу не нравится эта еда"},
    {"Can't cast while fatigued", "Нельзя колдовать в изнеможении"}, {"Target must be in this instance", "Цель должна быть в этом подземелье"},
    {"Can't cast while trading", "Нельзя колдовать во время обмена"}, {"Target is not in your party or raid group", "Цель не в вашей группе или рейде"},
    {"Cannot disenchant while looting", "Нельзя распылять во время обыска"}, {"Cannot prospect while looting", "Нельзя просеивать во время обыска"},
    {"Prospect need more", "Для просеивания нужно больше руды"}, {"Target is currently in free-for-all PvP combat", "Цель сейчас в бою «каждый сам за себя»"},
    {"There are no nearby corpses to eat", "Рядом нет тел, которые можно съесть"}, {"Can only use in battlegrounds", "Можно использовать только на полях боя"},
    {"Target is not a ghost", "Цель не является призраком"}, {"Your pet can't learn any more skills", "Ваш питомец не может выучить больше навыков"},
    {"You can't use the new item", "Вы не можете использовать новый предмет"}, {"The weather isn't right for that", "Погода для этого не подходит"},
    {"You can't do that while you are immune", "Нельзя делать это, будучи невосприимчивым"}, {"Can't do that right now", "Сейчас это сделать нельзя"},
    {"Maximum play time exceeded", "Превышено максимальное время игры"}, {"Your reputation isn't high enough", "Ваша репутация недостаточно высока"},
    {"Your skill is not high enough", "Ваш навык недостаточно высок"}, {"Unknown reason", "Неизвестная причина"},
    {"You must reach a higher level to use that", "Чтобы использовать это, нужен более высокий уровень"}, {"You lack the skill to use that", "Вам не хватает навыка, чтобы использовать это"},
    {"That item doesn't go in that slot", "Этот предмет не подходит в эту ячейку"}, {"Can't put non-empty bags in other bags", "Непустые сумки нельзя класть в другие сумки"},
    {"Can't trade equipped bags", "Надетые сумки нельзя передавать"}, {"Only ammo can go there", "Туда можно класть только боеприпасы"},
    {"You do not have the required proficiency for that item", "У вас нет нужного умения для этого предмета"}, {"No equipment slot is available for that item", "Для этого предмета нет свободной ячейки экипировки"},
    {"You can never use that item", "Вы никогда не сможете использовать этот предмет"}, {"Cannot equip that with a two-handed weapon", "Нельзя надеть это с двуручным оружием"},
    {"You cannot dual-wield", "Вы не можете сражаться двумя оружиями"}, {"That item doesn't go in that container", "Этот предмет не помещается в эту сумку"},
    {"This item cannot stack", "Этот предмет не складывается в стопку"}, {"This item cannot be equipped", "Этот предмет нельзя надеть"},
    {"These items can't be swapped", "Эти предметы нельзя поменять местами"}, {"That slot is empty", "Эта ячейка пуста"},
    {"The item was not found", "Предмет не найден"}, {"You can't drop a soulbound item", "Персональный предмет нельзя выбросить"},
    {"Tried to split more than number in stack", "Попытка разделить больше, чем есть в стопке"}, {"Couldn't split those items", "Не удалось разделить эти предметы"},
    {"Missing reagent", "Не хватает реагента"}, {"You don't have enough money", "Недостаточно денег"},
    {"Not a bag", "Это не сумка"}, {"You can only do that with empty bags", "Это можно делать только с пустыми сумками"},
    {"You don't own that item", "Этот предмет вам не принадлежит"}, {"You can only equip one quiver", "Можно надеть только один колчан"},
    {"You must purchase that bag slot first", "Сначала купите эту ячейку для сумки"}, {"You are too far away from a bank", "Вы слишком далеко от банка"},
    {"Item is locked", "Предмет заблокирован"}, {"You are stunned", "Вы оглушены"},
    {"You can't do that when you're dead", "Мёртвым это делать нельзя"}, {"You can't do that right now", "Сейчас это сделать нельзя"},
    {"Internal bag error", "Внутренняя ошибка сумки"}, {"You can only equip one bolt pouch", "Можно надеть только один подсумок для болтов"},
    {"You can only equip one ammo pouch", "Можно надеть только один подсумок для боеприпасов"}, {"Stackable cant be wrapped", "Складывающиеся предметы нельзя завернуть"},
    {"Equipped cant be wrapped", "Надетые предметы нельзя завернуть"}, {"Wrapped cant be wrapped", "Завернутые предметы нельзя завернуть ещё раз"},
    {"Bound cant be wrapped", "Персональные предметы нельзя завернуть"}, {"Unique cant be wrapped", "Уникальные предметы нельзя завернуть"},
    {"Bags cant be wrapped", "Сумки нельзя завернуть"}, {"Already looted", "Уже обыскано"},
    {"Your bank is full", "Ваш банк полон"}, {"That item is currently sold out", "Этот предмет распродан"},
    {"That object is busy", "Этот объект занят"}, {"None", "Нет"},
    {"You can't do that while in combat", "Нельзя делать это в бою"}, {"You can't do that while disarmed", "Нельзя делать это без оружия"},
    {"You don't have the required rank for that item", "У вас нет нужного звания для этого предмета"}, {"You don't have the required reputation for that item", "У вас нет нужной репутации для этого предмета"},
    {"You cannot equip another bag of that type", "Нельзя надеть ещё одну сумку этого типа"}, {"You can't loot that item now", "Сейчас этот предмет обыскать нельзя"},
    {"You can't loot anything while stunned!", "В оглушении обыскивать нельзя!"}, {"Your target has already had its pockets picked.", "Карманы вашей цели уже обчищены."},
    {"You can't do that while shapeshifted.", "В облике зверя это делать нельзя."}, {"Friend list error", "Ошибка списка друзей"},
    {"Your friend list is full", "Ваш список друзей полон"}, {"You cannot be your own friend", "Нельзя добавить в друзья самого себя"},
    {"That player is of the other faction", "Этот игрок из другой фракции"}, {"Your ignore list is full", "Ваш список игнора полон"},
    {"You cannot ignore yourself", "Нельзя игнорировать самого себя"}, {"Already ignored", "Уже в списке игнора"},
    {"Internal guild error", "Внутренняя ошибка гильдии"}, {"You are already in a guild", "Вы уже в гильдии"},
    {"That player is already in a guild", "Этот игрок уже в гильдии"}, {"You have been invited to a guild already", "Вас уже пригласили в гильдию"},
    {"That player has already been invited", "Этот игрок уже приглашён"}, {"Invalid guild name", "Неверное название гильдии"},
    {"That name is taken", "Это название уже занято"}, {"You lack the permission", "У вас нет разрешения"},
    {"You are not in a guild", "Вы не в гильдии"}, {"That player is not in your guild", "Этот игрок не в вашей гильдии"},
    {"Not allied", "Не союзник"}, {"Rank too high", "Звание слишком высокое"},
    {"Rank too low", "Звание слишком низкое"}, {"The guild has been disbanded.", "Гильдия распущена."},
    {"Your party is full.", "Ваша группа полна."}, {"You aren't in a party.", "Вы не в группе."},
    {"You are not the party leader.", "Вы не лидер группы."}, {"Target is not part of your alliance.", "Цель не входит в ваш союз."},
    {"Only the party leader can reset the dungeons.", "Сбрасывать подземелья может только лидер группы."}, {"An instance has been reset.", "Подземелье сброшено."},
    {"Cannot reset an instance: there are players still inside.", "Нельзя сбросить подземелье: внутри ещё есть игроки."}, {"Cannot reset an instance: a member is offline.", "Нельзя сбросить подземелье: участник не в сети."},
    {"Cannot reset an instance: a member is zoning in.", "Нельзя сбросить подземелье: участник входит в зону."}, {"You leave the group.", "Вы покинули группу."},
    {"You joined a party.", "Вы присоединились к группе."}, {"You have been removed from the group.", "Вас исключили из группы."},
    {"Your group has been disbanded.", "Ваша группа распущена."}, {"Your pet is dead", "Ваш питомец мёртв"},
    {"Your pet has nothing to attack", "Вашему питомцу некого атаковать"}, {"Your pet can't attack that target", "Ваш питомец не может атаковать эту цель"},
    {"Your pet can't find a path to the target", "Ваш питомец не может найти путь к цели"}, {"Invalid creature", "Неверное существо"},
    {"You have too many pets", "У вас слишком много питомцев"}, {"That creature already has an owner", "У этого существа уже есть хозяин"},
    {"That creature is not tameable", "Это существо нельзя приручить"}, {"You already have a pet", "У вас уже есть питомец"},
    {"You cannot tame creatures", "Вы не можете приручать существ"}, {"You do not have a pet to call (it ran away, was abandoned or is in the stable)", "Вам некого призвать (питомец сбежал, отпущен или в стойле)"},
    {"Internal pet error", "Внутренняя ошибка питомца"}, {"That creature is too high level", "Уровень этого существа слишком высок"},
    {"Your pet is dead: use Revive Pet", "Ваш питомец мёртв: используйте «Воскрешение питомца»"}, {"Your pet is not dead", "Ваш питомец не мёртв"},
    {"Unknown taming error", "Неизвестная ошибка приручения"}, {"The stable master can't do that now", "Смотритель стойл сейчас не может это сделать"},
    {"Your pet has been stabled", "Ваш питомец помещён в стойло"}, {"Your pet has been taken out of the stable", "Ваш питомец забран из стойла"},
    {"You bought a stable slot", "Вы купили ячейку в стойле"}, {"You have no pet", "У вас нет питомца"},
    {"You do not know Dismiss Pet.", "Вы не знаете «Отпустить питомца»."}, {"Your pet cannot do that now", "Ваш питомец сейчас не может это сделать"},
    {"You cannot rename this pet", "Этого питомца нельзя переименовать"}, {"A pet's name has 2 to 12 letters.", "Имя питомца — от 2 до 12 букв."},
    {"A pet's name has letters only.", "В имени питомца только буквы."}, {"Your pet is unhappy and will run away! Feed it (Feed Pet).", "Ваш питомец несчастлив и сбежит! Покормите его («Кормление питомца»)."},
    {"Your pet is unhappy: feed it (Feed Pet).", "Ваш питомец несчастлив: покормите его («Кормление питомца»)."}, {"That pet name is not allowed.", "Такое имя питомца запрещено."},
    {"Your pet was unhappy for too long and has run away.", "Ваш питомец слишком долго был несчастлив и сбежал."}, {"You are not high enough level for that quest.", "Ваш уровень недостаточно высок для этого задания."},
    {"Inventory is full.", "Инвентарь полон."}, {"That quest is not available to your race.", "Это задание недоступно вашей расе."},
    {"You can only be on one timed quest at a time.", "Одновременно можно выполнять только одно задание на время."}, {"You are already on that quest.", "Вы уже выполняете это задание."},
    {"Duplicate item found.", "Найден дубликат предмета."}, {"You don't have the required items with you. Check storage.", "У вас с собой нет нужных предметов. Проверьте хранилище."},
    {"You don't have enough money for that quest.", "У вас недостаточно денег для этого задания."}, {"You don't meet the requirements for that quest.", "Вы не отвечаете требованиям этого задания."},
    {"You haven't finished that quest yet.", "Вы ещё не закончили это задание."}, {"Trade target not found", "Цель обмена не найдена"},
    {"You can't trade with the other faction", "Нельзя торговать с другой фракцией"}, {"That player is ignoring you", "Этот игрок вас игнорирует"},
    {"You can't trade while stunned", "Нельзя торговать в оглушении"}, {"That player is stunned", "Этот игрок оглушён"},
    {"You can't trade while dead", "Нельзя торговать мёртвым"}, {"That player is dead", "Этот игрок мёртв"},
    {"You are logging out", "Вы выходите из игры"}, {"That player is logging out", "Этот игрок выходит из игры"},
    {"Trade failed", "Обмен не удался"}, {"That item is already offered.", "Этот предмет уже предложен."},
    {"Set a starting bid.", "Укажите начальную ставку."}, {"The buyout must not be below the bid.", "Цена выкупа не должна быть ниже ставки."},
    {"Take it off first.", "Сначала снимите предмет."}, {"The merchant doesn't want that item.", "Торговец не хочет этот предмет."},
    {"This merchant cannot repair.", "Этот торговец не ремонтирует."}, {"You already know that.", "Вы уже это знаете."},
    {"You can't learn that.", "Вы не можете это изучить."}, {"You can't make this place your home.", "Это место нельзя сделать домом."},
    {"This inn is now your home.", "Эта таверна теперь ваш дом."}, {"You can't buy more bank slots.", "Больше ячеек банка купить нельзя."},
    {"You are not at a banker.", "Вы не у банкира."}, {"You are a ghost: return to your corpse or talk to a spirit healer.", "Вы призрак: вернитесь к телу или поговорите с целителем душ."},
    {"You have died. Release your spirit to return as a ghost.", "Вы погибли. Освободите дух, чтобы вернуться призраком."}, {"Resurrection failed.", "Воскрешение не удалось."},
    {"Your equipment has lost durability.", "Ваше снаряжение потеряло прочность."}, {"(guild window: not supported yet)", "(окно гильдии: пока не поддерживается)"},
    {"You can't read that.", "Это нельзя прочитать."}, {"You can't cancel that.", "Это нельзя отменить."},
    {"There is no one to reply to.", "Некому отвечать."}, {"You are not in any channel (/join Name).", "Вы не состоите ни в одном канале (/join Имя)."},
    {"Usage: /roll [min] max", "Использование: /roll [мин] макс"}, {"Usage: /roll [min] max (1 .. 1000000)", "Использование: /roll [мин] макс (1 .. 1000000)"},
    {"Usage: /promote Name", "Использование: /promote Имя"}, {"Server shutdown cancelled.", "Выключение сервера отменено."},
    {"Server restart cancelled.", "Перезапуск сервера отменён."}, {"You cannot speak to members of the opposing faction.", "Нельзя говорить с членами враждебной фракции."},
    {"You cannot chat right now: your chat is restricted.", "Сейчас писать нельзя: чат ограничен."}, {"Ambiguous player name.", "Неоднозначное имя игрока."},
    {"You are saved to this instance.", "Вы сохранены в этом подземелье."}, {"No fish are hooked.", "Рыба не клюёт."},
    {"Your fish got away!", "Рыба сорвалась!"}, {"Loot: nothing", "Добыча: ничего"},
    {"Invalid channel name.", "Неверное название канала."}, {"The number of messages that can be sent to this channel is limited, please wait to send another message.", "Число сообщений в этот канал ограничено, подождите перед следующим."},
    {"bad server address", "неверный адрес сервера"}, {"bad realm address", "неверный адрес мира"},
    {"connection lost", "соединение потеряно"}, {"server closed the connection", "сервер закрыл соединение"},
    {"timed out waiting for the login server", "истекло время ожидания сервера входа"}, {"timed out waiting for the world server", "истекло время ожидания игрового сервера"},
    {"unexpected reply to logon challenge", "неожиданный ответ на запрос входа"}, {"unexpected reply to logon proof", "неожиданный ответ на подтверждение входа"},
    {"unexpected reply to realm list", "неожиданный ответ со списком миров"}, {"the account needs a PIN/authenticator, not supported yet", "учётной записи нужен PIN/аутентификатор, пока не поддерживается"},
    {"no random source", "нет источника случайности"}, {"invalid SRP parameters from server", "неверные параметры SRP от сервера"},
    {"server proof mismatch (wrong server?)", "подтверждение сервера не совпало (не тот сервер?)"}, {"corrupt packet header", "повреждён заголовок пакета"},
    {"logged out", "вы вышли из игры"}, {"account banned", "учётная запись заблокирована"},
    {"unknown account", "неизвестная учётная запись"}, {"incorrect password", "неверный пароль"},
    {"account already online", "учётная запись уже в сети"}, {"no game time", "нет оплаченного времени игры"},
    {"server busy", "сервер занят"}, {"client version not accepted (try the other Protocol setting: 1.12 / Turtle 1.18)", "версия клиента не принята (попробуйте другую настройку протокола: 1.12 / Turtle 1.18)"},
    {"client needs an update", "клиенту нужно обновление"}, {"account suspended", "учётная запись приостановлена"},
    {"access denied", "доступ запрещён"}, {"login failed", "вход не удался"},
    {"Creating character...", "Создание персонажа..."}, {"Character created", "Персонаж создан"},
    {"Error creating character", "Ошибка создания персонажа"}, {"Character creation failed", "Создание персонажа не удалось"},
    {"That name is unavailable", "Это имя недоступно"}, {"Creation of that race and/or class is currently disabled", "Создание этой расы и/или класса сейчас отключено"},
    {"You cannot have characters of both factions on a PvP realm", "На PvP-сервере нельзя иметь персонажей обеих фракций"}, {"The server has reached its character limit", "Сервер достиг предела персонажей"},
    {"You already have the maximum number of characters", "У вас уже максимальное число персонажей"}, {"The server is currently queued", "На сервере сейчас очередь"},
    {"Only players who have characters on this realm may create here", "Создавать здесь могут только игроки с персонажами на этом сервере"}, {"Enter a name for your character", "Введите имя персонажа"},
    {"Names must be at least 2 characters long", "Имена должны быть не короче 2 символов"}, {"Names must be no more than 12 characters long", "Имена должны быть не длиннее 12 символов"},
    {"Names can only contain letters", "Имена могут содержать только буквы"}, {"Names must contain only one language", "Имена должны быть на одном языке"},
    {"That name contains mature language", "Это имя содержит ненормативную лексику"}, {"You cannot use an apostrophe", "Апостроф использовать нельзя"},
    {"You can only have one apostrophe", "Можно использовать только один апостроф"}, {"You cannot use the same letter three times consecutively", "Нельзя использовать одну букву три раза подряд"},
    {"You cannot use spaces in names", "В именах нельзя использовать пробелы"}, {"Character deleted", "Персонаж удалён"},
    {"Character deletion failed", "Удаление персонажа не удалось"}, {"Character is locked for transfer", "Персонаж заблокирован для переноса"},
    {"auth failed", "проверка не удалась"}, {"rejected", "отклонено"},
    {"bad server proof", "неверное подтверждение сервера"}, {"realm unavailable", "мир недоступен"},
    {"system error", "системная ошибка"}, {"version mismatch", "несоответствие версий"},
    {"session expired", "сеанс истёк"}, {"server shutting down", "сервер выключается"},
    {"already logging in", "вход уже выполняется"}, {"banned", "заблокировано"},
    {"already online", "уже в сети"}, {"database busy", "база данных занята"},
    {"suspended", "приостановлено"}, {"refused", "отказано"},
    {"Export: no character in the world yet.", "Экспорт: персонажа в мире ещё нет."}, {"Export: flight paths are not in it - open any flight master once and export again.", "Экспорт: маршрутов полёта в нём нет — откройте любого распорядителя полётов и экспортируйте снова."},
    {"Export: cannot write the file.", "Экспорт: не удалось записать файл."}, {"Export: the file was written but could not be listed in index.txt.", "Экспорт: файл записан, но не удалось добавить его в index.txt."},
    {"Chat: /s /y /p /g /o /raid /rw /e text, /w Name text, /r text, /1 .. /9 text", "Чат: /s /y /p /g /o /raid /rw /e текст, /w Имя текст, /r текст, /1 .. /9 текст"}, {"Channels: /join Name [password], /leave Name, /chatlist [N], /cinvite N Name, /ckick N Name, /cban N Name, /cmod N Name", "Каналы: /join Имя [пароль], /leave Имя, /chatlist [N], /cinvite N Имя, /ckick N Имя, /cban N Имя, /cmod N Имя"},
    {"Offline: /export (save this character for the offline mode), /dbg help (offline test commands: fly noclip speed tele skill rep mount fall home kit)", "Офлайн: /export (сохранить персонажа для офлайн-режима), /dbg help (офлайн-команды: fly noclip speed tele skill rep mount fall home kit)"}, {"Info: /who [text], /roll [max], /emotes, /afk [text], /dnd [text]", "Инфо: /who [текст], /roll [макс], /emotes, /afk [текст], /dnd [текст]"},
    {"Social: /friend Name, /unfriend Name, /ignore Name, /unignore Name, /invite Name, /uninvite Name, /leaveparty, /promote Name, /resetinstances", "Общение: /friend Имя, /unfriend Имя, /ignore Имя, /unignore Имя, /invite Имя, /uninvite Имя, /leaveparty, /promote Имя, /resetinstances"}, {"Guild: /ginvite Name, /gquit, /groster. Other: /target Name, /duel, /sit /stand /sleep", "Гильдия: /ginvite Имя, /gquit, /groster. Прочее: /target Имя, /duel, /sit /stand /sleep"},
    {"(the server does not know this item)", "(сервер не знает этот предмет)"}, {"Binds when picked up", "Персональный при поднятии"},
    {"Binds when equipped", "Персональный при надевании"}, {"Binds when used", "Персональный при использовании"},
    {"Quest Item", "Предмет задания"}, {"Quest item", "Предмет задания"},
    {"Unique", "Уникальный"}, {"This Item Begins a Quest", "Этот предмет начинает задание"},
    {"Locked", "Заперто"}, {"Right Click to Open", "Нажмите, чтобы открыть"},
    {"<Right Click to Read>", "<Нажмите, чтобы прочитать>"}, {"No sell price", "Не продаётся"},
    {"Heirloom - You cannot take this item.", "Наследие — этот предмет взять нельзя."}, {"Head", "Голова"},
    {"Neck", "Шея"}, {"Shoulder", "Плечи"},
    {"Shirt", "Рубашка"}, {"Chest", "Грудь"},
    {"Waist", "Пояс"}, {"Legs", "Ноги"},
    {"Feet", "Ступни"}, {"Wrist", "Запястья"},
    {"Hands", "Кисти рук"}, {"Finger", "Палец"},
    {"Trinket", "Аксессуар"}, {"One-Hand", "Одноручное"},
    {"Off Hand", "Левая рука"}, {"Ranged", "Дальний бой"},
    {"Back", "Спина"}, {"Two-Hand", "Двуручное"},
    {"Bag", "Сумка"}, {"Tabard", "Гербовая накидка"},
    {"Main Hand", "Правая рука"}, {"Held In Off-hand", "Левая рука"},
    {"Ammo", "Боеприпасы"}, {"Thrown", "Метательное"},
    {"Quiver", "Колчан"}, {"Relic", "Реликвия"},
    {"Backpack", "Рюкзак"}, {"Axe", "Топор"},
    {"Bow", "Лук"}, {"Gun", "Ружьё"},
    {"Mace", "Булава"}, {"Polearm", "Древковое"},
    {"Sword", "Меч"}, {"Staff", "Посох"},
    {"Fist Weapon", "Кистевое оружие"}, {"Dagger", "Кинжал"},
    {"Spear", "Копьё"}, {"Crossbow", "Арбалет"},
    {"Wand", "Жезл"}, {"Fishing Pole", "Удочка"},
    {"Cloth", "Ткань"}, {"Leather", "Кожа"},
    {"Plate", "Латы"}, {"Buckler", "Баклер"},
    {"Shield", "Щит"}, {"Libram", "Манускрипт"},
    {"Idol", "Идол"}, {"Totem", "Тотем"},
    {"Poor", "Низкое"}, {"Common", "Обычное"},
    {"Uncommon", "Необычное"}, {"Rare", "Редкое"},
    {"Epic", "Эпическое"}, {"Legendary", "Легендарное"},
    {"Artifact", "Артефакт"}, {"Mana", "Мана"},
    {"Health", "Здоровье"}, {"Agility", "Ловкость"},
    {"Strength", "Сила"}, {"Intellect", "Интеллект"},
    {"Spirit", "Дух"}, {"Stamina", "Выносливость"},
    {"Holy", "Свет"}, {"Fire", "Огонь"},
    {"Nature", "Природа"}, {"Frost", "Лёд"},
    {"Shadow", "Тьма"}, {"Arcane", "Тайная магия"},
    {"Rage", "Ярость"}, {"Focus", "Концентрация"},
    {"Energy", "Энергия"}, {"Happiness", "Счастье"},
    {"Someone", "Кто-то"}, {"You", "Вы"},
    {"your target", "ваша цель"}, {"Your victim", "Ваша жертва"},
    {"You cannot carry that", "Вы не можете это нести"}, {"You cannot send mail to yourself", "Нельзя отправить письмо самому себе"},
    {"Recipient not found", "Получатель не найден"}, {"You can't send mail to the other faction", "Нельзя отправлять почту другой фракции"},
    {"The recipient's mailbox is full", "Почтовый ящик получателя полон"}, {"The mail could not be sent", "Письмо не удалось отправить"},
    {"Fatigue", "Изнеможение"}, {"Breath", "Дыхание"}, {"Feign Death", "Притвориться мёртвым"},
    {"Catch", "Поймать"}, {"Reel in", "Подсечь"},
    {"Use the companion Gear menu instead", "Используйте меню снаряжения спутников"},
    {"Close", "Закрыть"}, {"Read", "Читать"}, {"Skin", "Снять шкуру"},
    {"Only the dead can speak to a spirit healer", "С целителем душ могут говорить только мёртвые"},
};
static const Pair kTemplate[] = {
    {"Repaired for %s.", "Ремонт: %s."}, {"You need %s points in this tree first.", "Сначала нужно %s очков в этой ветке."},
    {"[%s] says: %s", "[%s] говорит: %s"}, {"[%s] yells: %s", "[%s] кричит: %s"},
    {"[%s] whispers: %s", "[%s] шепчет: %s"}, {"To [%s]: %s", "Кому [%s]: %s"},
    {"[Party] [%s]: %s", "[Группа] [%s]: %s"}, {"[Raid] [%s]: %s", "[Рейд] [%s]: %s"},
    {"[Raid Warning] [%s]: %s", "[Предупреждение рейду] [%s]: %s"}, {"[Guild] [%s]: %s", "[Гильдия] [%s]: %s"},
    {"[Officer] [%s]: %s", "[Офицеры] [%s]: %s"}, {"%s is Away from Keyboard", "%s отошёл от клавиатуры"},
    {"%s is Away from Keyboard: %s", "%s отошёл от клавиатуры: %s"}, {"%s is Do Not Disturb", "%s просит не беспокоить"},
    {"%s is Do Not Disturb: %s", "%s просит не беспокоить: %s"}, {"%s is ignoring you.", "%s вас игнорирует."},
    {"You receive loot: [%s].", "Вы получаете добычу: [%s]."}, {"You receive loot: [%s]x%s.", "Вы получаете добычу: [%s]x%s."},
    {"You receive item: [%s].", "Вы получаете предмет: [%s]."}, {"You receive item: [%s]x%s.", "Вы получаете предмет: [%s]x%s."},
    {"You create: [%s].", "Вы создаёте: [%s]."}, {"You create: [%s]x%s.", "Вы создаёте: [%s]x%s."},
    {"Your share of the loot is %s.", "Ваша доля добычи: %s."}, {"You loot %s.", "Добыча: %s."},
    {"You passed on: [%s]", "Вы отказались от: [%s]"}, {"%s passed on: [%s]", "%s отказался от: [%s]"},
    {"You have selected Need for: [%s]", "Вы выбрали «Нужно» для: [%s]"}, {"You have selected Greed for: [%s]", "Вы выбрали «Не откажусь» для: [%s]"},
    {"%s has selected Need for: [%s]", "%s выбрал «Нужно» для: [%s]"}, {"%s has selected Greed for: [%s]", "%s выбрал «Не откажусь» для: [%s]"},
    {"Need Roll - %s for [%s] by %s", "Бросок «Нужно» — %s за [%s]: %s"}, {"Greed Roll - %s for [%s] by %s", "Бросок «Не откажусь» — %s за [%s]: %s"},
    {"You won: [%s]", "Вы выиграли: [%s]"}, {"%s won: [%s]", "%s выиграл: [%s]"},
    {"You won: [%s] (Need %s)", "Вы выиграли: [%s] («Нужно» %s)"}, {"You won: [%s] (Greed %s)", "Вы выиграли: [%s] («Не откажусь» %s)"},
    {"%s won: [%s] (Need %s)", "%s выиграл: [%s] («Нужно» %s)"}, {"%s won: [%s] (Greed %s)", "%s выиграл: [%s] («Не откажусь» %s)"},
    {"You gain %s experience.", "Получено опыта: %s."}, {"%s dies, you gain %s experience.", "%s погибает, получено опыта: %s."},
    {"%s dies, you gain %s experience (+%s exp Rested bonus).", "%s погибает, получено опыта: %s (+%s бонус отдыха)."}, {"Discovered %s", "Открыто: %s"},
    {"Discovered %s: %s experience gained", "Открыто: %s, получено опыта: %s"}, {"%s %s hits %s for %s.", "%s: «%s» наносит %s урона: %s."},
    {"%s %s heals %s for %s.", "%s: «%s» лечит %s на %s."}, {"Reputation with %s increased by %s.", "Репутация с фракцией «%s» повысилась на %s."},
    {"Reputation with %s decreased by %s.", "Репутация с фракцией «%s» понизилась на %s."}, {"You are now %s with %s.", "Теперь вы — %s с фракцией «%s»."},
    {"You have been outbid on %s.", "Вашу ставку на %s перебили."}, {"You won an auction for %s.", "Вы выиграли аукцион: %s."},
    {"Your auction of %s sold.", "Ваш лот продан: %s."}, {"Your auction of %s got a bid.", "На ваш лот сделана ставка: %s."},
    {"Sold %s.", "Продано: %s."}, {"Sold %s for %s.", "Продано: %s за %s."},
    {"Bought %s for %s.", "Куплено: %s за %s."}, {"You must be level %s to learn that.", "Чтобы изучить это, нужен уровень %s."},
    {"You must reach level %s to use that item.", "Чтобы использовать этот предмет, нужен уровень %s."}, {"%s has come online.", "%s в сети."},
    {"%s has gone offline.", "%s не в сети."}, {"%s invites you to join %s.", "%s приглашает вас в гильдию «%s»."},
    {"%s declines your guild invitation.", "%s отклонил приглашение в гильдию."}, {"%s has joined the guild.", "%s вступил в гильдию."},
    {"%s has left the guild.", "%s покинул гильдию."}, {"%s has been kicked out of the guild by %s.", "%s исключён из гильдии игроком %s."},
    {"%s invites you to a group.", "%s приглашает вас в группу."}, {"%s declines your group invitation.", "%s отклонил приглашение в группу."},
    {"%s joins the party.", "%s присоединился к группе."}, {"%s leaves the party.", "%s покинул группу."},
    {"%s is now the group leader.", "%s теперь лидер группы."}, {"Cannot find '%s'.", "Не удалось найти «%s»."},
    {"%s is not in your party.", "%s не в вашей группе."}, {"%s is already in a group.", "%s уже в группе."},
    {"You have invited %s to join your group.", "Вы пригласили %s в свою группу."}, {"%s wants to resurrect you.", "%s хочет вас воскресить."},
    {"%s wants to trade with you.", "%s хочет с вами торговать."}, {"You have requested a duel with %s.", "Вы вызвали на дуэль: %s."},
    {"%s has challenged you to a duel.", "%s вызвал вас на дуэль."}, {"%s has fled from %s in a duel.", "%s сбежал от %s в дуэли."},
    {"%s has defeated %s in a duel.", "%s победил %s в дуэли."}, {"%s has fled from %s in a duel", "%s сбежал от %s в дуэли"},
    {"%s has defeated %s in a duel", "%s победил %s в дуэли"}, {"Following %s.", "Следование: %s."},
    {"You are no longer following %s.", "Вы больше не следуете за %s."}, {"%s is too far away to follow.", "%s слишком далеко, чтобы следовать."},
    {"%s is not on your friends list.", "%s нет в вашем списке друзей."}, {"%s is not on your ignore list.", "%s нет в вашем списке игнора."},
    {"No unit named '%s' in view.", "Существа с именем «%s» в поле зрения нет."}, {"Unknown command /%s (/help lists the commands, /emotes the emotes)", "Неизвестная команда /%s (/help — команды, /emotes — эмоции)"},
    {"Not in channel %s.", "Вы не в канале %s."}, {"Not in channel %s (/join Name first)", "Вы не в канале %s (сначала /join Имя)"},
    {"Ambiguous player name '%s'.", "Неоднозначное имя игрока «%s»."}, {"No player named '%s' is currently playing.", "Игрок «%s» сейчас не в игре."},
    {"%s is under attack!", "%s под атакой!"}, {"Server shutdown in %s.", "Выключение сервера через %s."},
    {"Server restart in %s.", "Перезапуск сервера через %s."}, {"The instance you are in will reset in %s hour(s).", "Подземелье, в котором вы находитесь, сбросится через %s ч."},
    {"The instance you are in will reset in %s minute(s).", "Подземелье, в котором вы находитесь, сбросится через %s мин."}, {"%s players total.", "Всего игроков: %s."},
    {"%s players total, %s shown.", "Всего игроков: %s, показано: %s."}, {"1 player total.", "Всего игроков: 1."},
    {"1 player total, %s shown.", "Всего игроков: 1, показано: %s."}, {"[%s] - Level %s %s %s", "[%s] — уровень %s, %s %s"},
    {"[%s] <%s> - Level %s %s %s", "[%s] <%s> — уровень %s, %s %s"}, {"%s roll %s (%s-%s)", "Ваш бросок: %s (%s-%s)"},
    {"%s rolls %s (%s-%s)", "%s бросает: %s (%s-%s)"}, {"Players in [%s. %s] (%s): %s", "Игроки в канале [%s. %s] (%s): %s"},
    {"Players in [%s] (%s): %s", "Игроки в канале [%s] (%s): %s"}, {"[%s] %s joined the channel.", "[%s] %s вошёл в канал."},
    {"[%s] %s left the channel.", "[%s] %s покинул канал."}, {"Joined Channel: [%s. %s]", "Вы вошли в канал: [%s. %s]"},
    {"Left Channel: [%s. %s]", "Вы покинули канал: [%s. %s]"}, {"Left Channel: [%s]", "Вы покинули канал: [%s]"},
    {"Wrong password for %s.", "Неверный пароль для канала %s."}, {"Not on channel %s.", "Вы не в канале %s."},
    {"Not a moderator of %s.", "Вы не модератор канала %s."}, {"[%s] Password changed by %s.", "[%s] Пароль изменён игроком %s."},
    {"[%s] Owner changed to %s.", "[%s] Владелец канала теперь %s."}, {"[%s] Player %s was not found.", "[%s] Игрок %s не найден."},
    {"[%s] You are not the channel owner.", "[%s] Вы не владелец канала."}, {"[%s] Channel owner is %s.", "[%s] Владелец канала: %s."},
    {"[%s] Channel announcements enabled by %s.", "[%s] Объявления канала включены игроком %s."}, {"[%s] Channel announcements disabled by %s.", "[%s] Объявления канала выключены игроком %s."},
    {"[%s] Channel moderation enabled by %s.", "[%s] Модерация канала включена игроком %s."}, {"[%s] Channel moderation disabled by %s.", "[%s] Модерация канала выключена игроком %s."},
    {"[%s] You do not have permission to speak.", "[%s] У вас нет права говорить."}, {"[%s] Player %s kicked by %s.", "[%s] Игрок %s исключён игроком %s."},
    {"[%s] You are banned from that channel.", "[%s] Вы забанены в этом канале."}, {"[%s] Player %s banned by %s.", "[%s] Игрок %s забанен игроком %s."},
    {"[%s] Player %s unbanned by %s.", "[%s] Игрок %s разбанен игроком %s."}, {"[%s] Player %s is not banned.", "[%s] Игрок %s не забанен."},
    {"[%s] Player %s is already on the channel.", "[%s] Игрок %s уже в канале."}, {"%s has invited you to join the channel '%s'.", "%s пригласил вас в канал «%s»."},
    {"Target is in the wrong alliance for %s.", "Цель из другого союза для канала %s."}, {"Wrong alliance for %s.", "Не тот союз для канала %s."},
    {"%s is not moderated.", "Канал %s не модерируется."}, {"[%s] You invited %s to join the channel.", "[%s] Вы пригласили %s в канал."},
    {"[%s] %s has been banned.", "[%s] %s забанен."}, {"[%s] Channel notice 0x%s.", "[%s] Уведомление канала 0x%s."},
    {"You do not know %s", "Вы не знаете: %s"}, {"You have learned a new spell: %s", "Изучено новое заклинание: %s"},
    {"You have learned a new spell: %s (%s)", "Изучено новое заклинание: %s (%s)"}, {"Quest accepted: %s", "Задание принято: %s"},
    {"%s (Complete)", "%s (выполнено)"}, {"%s failed.", "Задание провалено: %s."},
    {"%s failed: out of time.", "Задание провалено (время вышло): %s."}, {"login refused: %s", "вход отклонён: %s"},
    {"world server refused: %s", "игровой сервер отклонил вход: %s"}, {"the login server does not answer (%s s)", "сервер входа не отвечает (%s с)"},
    {"the realm does not answer (%s s)", "мир не отвечает (%s с)"}, {"character login failed (code %s)", "вход персонажа не удался (код %s)"},
    {"Guild error %s", "Ошибка гильдии %s"}, {"Exported %s (level %s) to saves/%s/%s. Start offline mode and it appears on the character screen.", "Экспортировано: %s (уровень %s) в saves/%s/%s. Запустите офлайн-режим — персонаж появится на экране выбора."},
    {"Unknown reason (%s)", "Неизвестная причина (%s)"}, {"Item %s", "Предмет %s"},
    {"Enchant %s", "Чары %s"}, {"%s Slot Bag", "Сумка на %s ячеек"},
    {"%s - %s Damage  Speed %s", "Урон: %s–%s  Скорость %s"}, {"(%s damage per second)", "(%s ед. урона в секунду)"},
    {"%s Armor", "Броня: %s"}, {"Durability %s / %s", "Прочность: %s / %s"},
    {"Requires Level %s", "Требуется уровень: %s"}, {"Sell price: %s", "Цена продажи: %s"},
    {"Enchant: %s", "Чары: %s"}, {"Enchant: %s (%s charge)", "Чары: %s (%s заряд)"},
    {"Enchant: %s (%s charges)", "Чары: %s (%s зарядов)"}, {"Enchant: %s (%s left)", "Чары: %s (осталось %s)"},
    {"Enchant: %s (%s charge, %s left)", "Чары: %s (%s заряд, осталось %s)"}, {"Enchant: %s (%s charges, %s left)", "Чары: %s (%s зарядов, осталось %s)"},
    {"Set: %s (%s/%s)", "Комплект: %s (%s/%s)"}, {"Set: %s (%s)", "Комплект: %s (%s)"},
    {"(%s) Set: %s", "(%s) Комплект: %s"}, {"[+] (%s) Set: %s", "[+] (%s) Комплект: %s"},
    {"[-] (%s) Set: %s", "[-] (%s) Комплект: %s"}, {"No game data found. Copy a classic conversion into ux0:data/wowvita/classic/ (or loose into ux0:data/wowvita/), or a Wrath one into ux0:data/wowvita/wrath/.", "Игровые данные не найдены. Скопируйте конвертацию Classic в ux0:data/wowvita/classic/ (или просто в ux0:data/wowvita/), а Wrath — в ux0:data/wowvita/wrath/."},
    {"The map pack in ux0:data/wowvita/ (map0.w3dp) is there but cannot be read (%s). It is probably corrupt or only partly copied.", "Пакет карты в ux0:data/wowvita/ (map0.w3dp) есть, но не читается (%s). Вероятно, он повреждён или скопирован частично."}, {"The map pack in ux0:data/wowvita/%s (map0.w3dp) is there but cannot be read (%s). It is probably corrupt or only partly copied.", "Пакет карты в ux0:data/wowvita/%s (map0.w3dp) есть, но не читается (%s). Вероятно, он повреждён или скопирован частично."},
    {"The pool pack in ux0:data/wowvita/ (common.w3dp) is there but cannot be read (%s).", "Общий пакет в ux0:data/wowvita/ (common.w3dp) есть, но не читается (%s)."}, {"The converted data in %s is from a game version this build does not know (tag %s).", "Конвертированные данные в %s — от версии игры, которую эта сборка не знает (метка %s)."},
    {"The test data here is from a game version this build does not know (tag %s).", "Тестовые данные здесь — от версии игры, которую эта сборка не знает (метка %s)."}, {"The test pack %s is there but cannot be read (%s). It is probably corrupt or only partly copied.", "Тестовый пакет %s есть, но не читается (%s). Вероятно, он повреждён или скопирован частично."},
    {"Replace the broken data with a complete conversion, or delete it and copy classic data into ux0:data/wowvita/classic/ or Wrath data into ux0:data/wowvita/wrath/.", "Замените повреждённые данные полной конвертацией или удалите их и скопируйте данные Classic в ux0:data/wowvita/classic/, а Wrath — в ux0:data/wowvita/wrath/."}, {"So %s is running instead.", "Поэтому запущена другая копия: %s."},
    {"The map pack in %s cannot be read (%s) and was ignored. Replace it with a complete conversion or delete it.", "Пакет карты в %s не читается (%s) и был пропущен. Замените его полной конвертацией или удалите."}, {"The pool pack loose in ux0:data/wowvita/ (common.w3dp) cannot be read (%s) and was ignored.", "Общий пакет в ux0:data/wowvita/ (common.w3dp) не читается (%s) и был пропущен."},
    {"Data in %s is from a game version this build does not know (tag %s) and was ignored.", "Данные в %s — от версии игры, которую эта сборка не знает (метка %s), и были пропущены."}, {"A test pack here is from a game version this build does not know (tag %s) and was ignored.", "Тестовый пакет здесь — от версии игры, которую эта сборка не знает (метка %s), и был пропущен."},
    {"A test pack here (%s) cannot be read and was ignored.", "Тестовый пакет здесь (%s) не читается и был пропущен."}, {"Your saved game version in ux0:data/wowvita/saves/game_version.txt could not be read (it must hold exactly \"classic\" or \"wrath\"), so it was ignored. Pick a version on the login screen, or edit/delete that file.", "Сохранённую версию игры в ux0:data/wowvita/saves/game_version.txt не удалось прочитать (там должно быть ровно «classic» или «wrath»), поэтому она пропущена. Выберите версию на экране входа или исправьте/удалите этот файл."},
    {"Your saved game version is %s, but this build cannot run it yet, so %s is running instead. To keep %s, pick it on the login screen; or edit/delete ux0:data/wowvita/saves/game_version.txt.", "Сохранённая версия игры — %s, но эта сборка пока не может её запустить, поэтому запущена %s. Чтобы сохранить %s, выберите её на экране входа или исправьте/удалите ux0:data/wowvita/saves/game_version.txt."}, {"Your saved game version is %s, but its data was not found, so %s is running instead. To keep %s, pick it on the login screen; or edit/delete ux0:data/wowvita/saves/game_version.txt.", "Сохранённая версия игры — %s, но её данные не найдены, поэтому запущена %s. Чтобы сохранить %s, выберите её на экране входа или исправьте/удалите ux0:data/wowvita/saves/game_version.txt."},
    {"Wrath of the Lich King data was found, but this build does not include Wrath support yet, so the Wrath button is disabled and Classic is running.", "Данные Wrath of the Lich King найдены, но эта сборка пока не поддерживает Wrath, поэтому кнопка Wrath отключена и запущена Classic."}, {"Classic data was found both loose in ux0:data/wowvita/ and in classic/. The loose copy is running and the classic/ copy is ignored; delete the loose packs to use the classic/ copy.", "Данные Classic найдены и в ux0:data/wowvita/, и в classic/. Запущена копия из корня, копия в classic/ пропущена; удалите пакеты из корня, чтобы использовать копию из classic/."},
    {"%s data was also found in %s and is ignored while the copy in %s is there; delete one copy to use the other.", "Данные %s также найдены в %s и пропускаются, пока там есть копия в %s; удалите одну копию, чтобы использовать другую."}, {"A saved file could not be moved into place: %s", "Не удалось переместить файл сохранения на место: %s"},
    {"%s could not be used: %s", "Не удалось использовать: %s (%s)"}, {"You are exhausted and lose %s health.", "Вы изнемогаете и теряете %s здоровья."},
    {"You are drowning and lose %s health.", "Вы тонете и теряете %s здоровья."}, {"You fall and lose %s health.", "Вы падаете и теряете %s здоровья."},
    {"You lose %s health for swimming in lava.", "Вы теряете %s здоровья, плавая в лаве."}, {"You lose %s health for swimming in slime.", "Вы теряете %s здоровья, плавая в слизи."},
    {"You suffer %s points of fire damage.", "Вы получаете %s урона от огня."}, {"%s is exhausted and loses %s health.", "%s изнемогает и теряет %s здоровья."},
    {"%s is drowning and loses %s health.", "%s тонет и теряет %s здоровья."}, {"%s falls and loses %s health.", "%s падает и теряет %s здоровья."},
    {"%s loses %s health for swimming in lava.", "%s теряет %s здоровья, плавая в лаве."}, {"%s loses %s health for swimming in slime.", "%s теряет %s здоровья, плавая в слизи."},
    {"%s suffers %s points of fire damage.", "%s получает %s урона от огня."}, {"%s (%s absorbed)", "%s (поглощено %s)"},
    {"%s (%s resisted)", "%s (сопротивление %s)"},
    {"Your corpse is %s yards away", "Ваше тело в %s м от вас"},
    {"You can resurrect in %s s", "Воскреснуть можно через %s с"},
};
static const Pair kPrefix[] = {
    {"Usage: ", "Использование: "}, {"Guild Message of the Day: ", "Сообщение дня гильдии: "},
    {"You receive loot: ", "Вы получаете добычу: "}, {"You receive item: ", "Вы получаете предмет: "},
    {"You create: ", "Вы создаёте: "}, {"Use: ", "Использование: "},
    {"Equip: ", "Если надето: "}, {"Chance on hit: ", "Шанс при ударе: "},
    {"Enchant: ", "Чары: "}, {"Sell price: ", "Цена продажи: "},
    {"Set: ", "Комплект: "}, {"[Server] ", "[Сервер] "},
    {"Pet: ", "Питомец: "}, {"login refused: ", "вход отклонён: "},
    {"world server refused: ", "игровой сервер отклонил вход: "}, {"You loot ", "Добыча: "},
    {"Following ", "Следование: "}, {"You are no longer following ", "Вы больше не следуете за "},
    {"You have requested a duel with ", "Вы вызвали на дуэль: "}, {"Quest accepted: ", "Задание принято: "},
    {"You have learned a new spell: ", "Изучено заклинание: "}, {"You gain ", "Получено "},
    {"Sold ", "Продано: "}, {"Bought ", "Куплено: "},
    {"Your corpse is ", "Ваше тело: "}, {"You can resurrect in ", "Воскрешение через "},
    {"Nothing to do with ", "Нечего делать с "}, {"None left: ", "Больше нет: "},
    {"Hotbar page ", "Страница панели "}, {"Bound to ", "Привязано: "},
    {"Cleared ", "Очищено: "}, {"Press a button (or tap a bar cell) for ", "Нажмите кнопку (или ячейку) для: "},
    {"You need ", "Нужно "},
};

// Companion dialogue (net/offline/offline_companion_dialogue.hpp) and the offline server's own
// generated lines (chat / system / error, gossip options, the Basics quests, realm options),
// machine-translated; native-speaker review needed. The lang_<code>.txt tables carry the same
// English keys for de/es/fr/pt (tools/check_lang_tables.py enforces it).
static const Pair kExactOffline[] = {
    {"Right, weapons out.", "Так, оружие к бою."},
    {"Face me!", "Сразись со мной!"},
    {"Here they come!", "Вот они идут!"},
    {"Steel and spell, ready.", "Сталь и заклинания готовы."},
    {"Ah, something to do.", "А, есть чем заняться."},
    {"Stand firm.", "Держитесь стойко."},
    {"Bit late for negotiations.", "Поздновато для переговоров."},
    {"Time to earn our coin.", "Пора заработать наши монеты."},
    {"Here we go again.", "Опять начинается."},
    {"To arms!", "К оружию!"},
    {"Axes ready!", "Топоры готовы!"},
    {"Stand together.", "Держитесь вместе."},
    {"How tiresome.", "Как утомительно."},
    {"Prepare yourselves.", "Приготовьтесь."},
    {"Right! Combat positions!", "Так! Боевые позиции!"},
    {"Trouble coming our way.", "К нам идут неприятности."},
    {"Watch yourselves.", "Берегитесь."},
    {"Show your strength!", "Покажите свою силу!"},
    {"Come on, then!", "Ну, давайте!"},
    {"Be swift and watchful.", "Будьте быстры и бдительны."},
    {"More volunteers, I see.", "Ещё добровольцы, вижу."},
    {"We must stand as one.", "Мы должны стоять как один."},
    {"This could get messy.", "Может стать грязно."},
    {"Keep your weapons ready.", "Держите оружие наготове."},
    {"Ready when you are.", "Готов, когда будете готовы вы."},
    {"Stand your ground!", "Держите позицию!"},
    {"Mind your footing!", "Следите за ногами!"},
    {"Our enemy approaches.", "Наш враг приближается."},
    {"Shall we get this over with?", "Покончим с этим?"},
    {"Let courage guide us.", "Пусть мужество ведёт нас."},
    {"Oh, bother. Here we go.", "Ох, чёрт. Начинается."},
    {"Here they come again.", "Вот они снова."},
    {"We've got trouble.", "У нас неприятности."},
    {"Let them come!", "Пусть идут!"},
    {"Let's get stuck in.", "Давайте ввяжемся."},
    {"Let none catch us unprepared.", "Пусть никто не застанет нас врасплох."},
    {"Here comes the unpleasant part.", "Вот и неприятная часть."},
    {"Hold your ground.", "Держите позицию."},
    {"Everyone ready?", "Все готовы?"},
    {"Time for a little fighting.", "Пора немного подраться."},
    {"That one looks more dangerous than the others.", "Этот выглядит опаснее остальных."},
    {"Save your strength for this one.", "Берегите силы для этого."},
    {"That's a hefty brute. Mind its reach.", "Крупный громила. Осторожно, у него длинные руки."},
    {"Do not underestimate this one.", "Не недооценивайте этого."},
    {"I doubt it'll fall as easily as the rest.", "Сомневаюсь, что он упадёт так же легко, как остальные."},
    {"This will take patience.", "Тут понадобится терпение."},
    {"Oh, that's a rather alarming specimen.", "О, весьма тревожный экземпляр."},
    {"Keep an eye on that one.", "Присматривайте за тем."},
    {"So this is what we've come for.", "Так вот ради чего мы пришли."},
    {"Now we fight in earnest.", "Теперь сражаемся всерьёз."},
    {"Let's see what all the fuss was about.", "Посмотрим, из-за чего весь шум."},
    {"Be ready for anything.", "Будьте готовы ко всему."},
    {"How impressive. Let's spoil it.", "Как впечатляюще. Давайте всё испортим."},
    {"Watch its every movement.", "Следите за каждым его движением."},
    {"All right. The big one.", "Хорошо. Большой."},
    {"This one thinks it rules the place.", "Этот думает, что правит здесь."},
    {"One less to trouble us.", "Одним меньше, кто нас беспокоит."},
    {"Broken.", "Сломлен."},
    {"Down it goes.", "Вот он падает."},
    {"It will trouble us no longer.", "Он больше нас не побеспокоит."},
    {"A pity it didn't run.", "Жаль, что не убежал."},
    {"Its struggle is ended.", "Его борьба окончена."},
    {"Well, that worked.", "Ну, это сработало."},
    {"There, that's dealt with.", "Вот, с этим разобрались."},
    {"That's dealt with.", "С этим разобрались."},
    {"Another falls.", "Ещё один падает."},
    {"That'll teach the brute.", "Это научит громилу."},
    {"Its threat has passed.", "Его угроза миновала."},
    {"How very final.", "Как окончательно."},
    {"Its fight is over.", "Его бой окончен."},
    {"Threat eliminated.", "Угроза устранена."},
    {"That one's finished.", "С этим покончено."},
    {"No more trouble from that one.", "Больше неприятностей от него не будет."},
    {"Our enemy is broken.", "Наш враг сломлен."},
    {"And stay down!", "И не вставай!"},
    {"The danger is diminished.", "Опасность уменьшилась."},
    {"Well, that's that.", "Ну вот и всё."},
    {"The danger has passed.", "Опасность миновала."},
    {"That went rather well.", "Вышло довольно хорошо."},
    {"Won't be bothering us again.", "Больше нас не побеспокоит."},
    {"Down and out.", "Повержен."},
    {"Weakness has its price.", "Слабость имеет свою цену."},
    {"There's another gone.", "Вот ещё один."},
    {"Another foe falls.", "Ещё один враг падает."},
    {"Another corpse for the road.", "Ещё один труп у дороги."},
    {"Another struggle ends.", "Ещё одна борьба заканчивается."},
    {"One problem solved.", "Одна проблема решена."},
    {"There goes another.", "Вот ещё один."},
    {"Good. One fewer.", "Хорошо. Одним меньше."},
    {"They fall before us.", "Они падают перед нами."},
    {"Ha! Down at last.", "Ха! Наконец-то повержен."},
    {"It can harm us no longer.", "Он больше не может нам навредить."},
    {"It won't be complaining now.", "Теперь он жаловаться не будет."},
    {"Let it lie in peace.", "Пусть лежит с миром."},
    {"Excellent. Moving on.", "Отлично. Идём дальше."},
    {"Not so fierce now.", "Теперь не такой свирепый."},
    {"Got them.", "Поймал их."},
    {"I have struck the killing blow!", "Я нанёс смертельный удар!"},
    {"That's mine.", "Этот мой."},
    {"My work is done.", "Моя работа сделана."},
    {"Stay down this time.", "В этот раз не вставай."},
    {"I have brought it down.", "Я его свалил."},
    {"And finished.", "И покончил."},
    {"I got that one.", "Я достал того."},
    {"That one's mine.", "Тот мой."},
    {"My blow ends it!", "Мой удар всё заканчивает!"},
    {"Ha! Got the blighter.", "Ха! Достал негодяя."},
    {"My strike was true.", "Мой удар был точен."},
    {"Allow me to finish that.", "Позвольте мне закончить это."},
    {"My strike has ended it.", "Мой удар всё закончил."},
    {"Precisely as intended!", "Точно как задумано!"},
    {"I got them good.", "Я их хорошо достал."},
    {"Finished it.", "Покончил с ним."},
    {"I claim this victory.", "Я заявляю эту победу."},
    {"A clean finish!", "Чистый финал!"},
    {"It falls by my hand.", "Он падает от моей руки."},
    {"Dead. Properly, this time.", "Мёртв. В этот раз по-настоящему."},
    {"I have prevailed.", "Я одержал верх."},
    {"Oh, excellent shot!", "О, отличный выстрел!"},
    {"That one's all mine.", "Тот полностью мой."},
    {"My blade found its mark.", "Мой клинок нашёл цель."},
    {"My strength prevailed.", "Моя сила взяла верх."},
    {"That's another for me.", "Ещё один на мой счёт."},
    {"My aim did not fail.", "Мой прицел не подвёл."},
    {"My handiwork.", "Моё рукоделие."},
    {"My strength was sufficient.", "Моей силы хватило."},
    {"I've finished that one.", "Я покончил с тем."},
    {"My aim was true.", "Мой прицел был точен."},
    {"I've dealt with that one.", "Я разобрался с тем."},
    {"Fall before me!", "Пади передо мной!"},
    {"My work's done here.", "Моя работа здесь сделана."},
    {"The deed is done.", "Дело сделано."},
    {"There. Permanently inconvenienced.", "Вот. Навсегда выведен из строя."},
    {"Its struggle ends by my hand.", "Его борьба заканчивается моей рукой."},
    {"Quite effective, wasn't it?", "Довольно эффективно, не правда ли?"},
    {"Finished that one for us.", "Покончил с тем за нас."},
    {"Nicely done.", "Хорошо сделано."},
    {"You fight well.", "Вы хорошо сражаетесь."},
    {"Ha! Good hit.", "Ха! Хороший удар."},
    {"A fine strike.", "Отличный удар."},
    {"Efficient. I approve.", "Эффективно. Одобряю."},
    {"A worthy blow.", "Достойный удар."},
    {"Oh, neatly handled!", "О, аккуратно сделано!"},
    {"You've got a good hand for this.", "У вас к этому хорошая рука."},
    {"Good work.", "Хорошая работа."},
    {"A strong blow!", "Сильный удар!"},
    {"Fine bit of fighting!", "Отличный бой!"},
    {"Your strike was true.", "Ваш удар был точен."},
    {"Rather effective.", "Довольно эффективно."},
    {"Your courage serves us well.", "Ваша храбрость хорошо нам служит."},
    {"Excellent execution!", "Отличное исполнение!"},
    {"Good fighting, friend.", "Хороший бой, друг."},
    {"That's how it's done.", "Вот так это делается."},
    {"You bring honor to this fight.", "Вы приносите честь этому бою."},
    {"That's a proper hit!", "Вот это настоящий удар!"},
    {"You fought with skill.", "Вы сражались умело."},
    {"You have a talent for this.", "У вас талант к этому."},
    {"A skillful strike.", "Умелый удар."},
    {"Very neatly done.", "Очень аккуратно сделано."},
    {"You got that one proper.", "Того вы достали как следует."},
    {"Well struck.", "Хорошо ударили."},
    {"Well fought!", "Хорошо сражались!"},
    {"Nicely finished.", "Аккуратно закончено."},
    {"Well done, friend.", "Молодец, друг."},
    {"Delightfully decisive.", "Восхитительно решительно."},
    {"You have fought well.", "Вы хорошо сражались."},
    {"Remarkably effective!", "Замечательно эффективно!"},
    {"Fine work there.", "Отличная работа там."},
    {"You've got the better of them.", "Вы их превзошли."},
    {"Your enemy falls before you.", "Ваш враг падает перед вами."},
    {"Ha! You've done it.", "Ха! Вы это сделали."},
    {"Your strength serves us well.", "Ваша сила хорошо нам служит."},
    {"I couldn't have done much better.", "Я вряд ли сделал бы намного лучше."},
    {"Your strength has prevailed.", "Ваша сила взяла верх."},
    {"Good technique!", "Хорошая техника!"},
    {"That's a strike worth seeing.", "Вот удар, достойный того, чтобы его видеть."},
    {"Looks clear. Take a breath.", "Похоже, чисто. Передохните."},
    {"Keep your guard until we're clear.", "Держите оборону, пока мы не в безопасности."},
    {"Right, anyone still standing over there?", "Так, там ещё кто-нибудь стоит?"},
    {"Listen. All is still.", "Слушайте. Всё тихо."},
    {"Silence at last.", "Наконец тишина."},
    {"We may rest a moment.", "Мы можем немного отдохнуть."},
    {"No more incoming? Good.", "Больше никого? Хорошо."},
    {"That's the last of them, then.", "Значит, это был последний из них."},
    {"We're clear for now.", "Пока мы в безопасности."},
    {"The battle is won.", "Битва выиграна."},
    {"That's quietened things down.", "Это успокоило обстановку."},
    {"Peace and quiet. How unusual.", "Мир и тишина. Как необычно."},
    {"Let us gather our strength.", "Соберём наши силы."},
    {"No further threats detected.", "Других угроз не обнаружено."},
    {"Looks quiet now.", "Теперь выглядит тихо."},
    {"Check your equipment.", "Проверьте своё снаряжение."},
    {"Gather your strength.", "Соберите свои силы."},
    {"Right, check your wounds.", "Так, проверьте свои раны."},
    {"Gather yourselves.", "Соберитесь."},
    {"Nothing left to kill, apparently.", "Похоже, больше некого убивать."},
    {"The fighting has ceased.", "Бой прекратился."},
    {"Well, we survived that.", "Ну, мы это пережили."},
    {"Everyone still with us?", "Все ещё с нами?"},
    {"Everyone all right?", "Все в порядке?"},
    {"Remain ready for the next fight.", "Оставайтесь готовы к следующему бою."},
    {"Time to catch our wind.", "Пора перевести дух."},
    {"We may lower our weapons.", "Мы можем опустить оружие."},
    {"Well, that was invigorating.", "Ну, это было бодряще."},
    {"We have earned a moment of peace.", "Мы заслужили момент мира."},
    {"Everyone still in one piece?", "Все ещё целы?"},
    {"Time to rest those arms.", "Пора дать этим рукам отдохнуть."},
    {"Hold still a moment.", "Постойте спокойно минутку."},
    {"You are not done fighting yet.", "Вы ещё не закончили сражаться."},
    {"Let me see to that.", "Дайте мне посмотреть."},
    {"Let me ease your wounds.", "Дайте мне облегчить ваши раны."},
    {"I can put that right.", "Я могу это исправить."},
    {"Be still; let your strength return.", "Будьте спокойны; пусть ваши силы вернутся."},
    {"Just a little mending.", "Всего лишь небольшое латание."},
    {"Give me a moment to patch you up.", "Дайте мне минутку вас подлатать."},
    {"Let me tend those wounds.", "Дайте мне заняться этими ранами."},
    {"Hold still, will you?", "Постойте спокойно, ладно?"},
    {"May your pain be eased.", "Пусть ваша боль утихнет."},
    {"Let's keep you among the living.", "Сохраним вас среди живых."},
    {"May your strength return.", "Пусть ваши силы вернутся."},
    {"A little restorative magic!", "Немного восстанавливающей магии!"},
    {"Let me fix you up.", "Дайте мне вас починить."},
    {"This should help.", "Это должно помочь."},
    {"Rise and fight again.", "Встаньте и сражайтесь снова."},
    {"Let's patch that up.", "Подлатаем это."},
    {"Let your wounds mend.", "Пусть ваши раны заживут."},
    {"That looks rather painful.", "Выглядит довольно больно."},
    {"Let the pain pass.", "Пусть боль пройдёт."},
    {"Let's repair some of that damage.", "Исправим часть этого ущерба."},
    {"A little healing coming your way.", "Немного исцеления идёт к вам."},
    {"You'll be fighting again shortly.", "Скоро вы снова будете сражаться."},
    {"Your battle is not yet over.", "Ваша битва ещё не окончена."},
    {"A bit of healing for you.", "Немного исцеления для вас."},
    {"May strength return to you.", "Пусть сила вернётся к вам."},
    {"A little less bloodshed, perhaps.", "Немного меньше кровопролития, пожалуй."},
    {"Your wounds shall mend.", "Ваши раны заживут."},
    {"That should improve things.", "Это должно улучшить положение."},
    {"You'll be standing strong again.", "Вы снова будете стоять крепко."},
    {"I'm nearly out of mana.", "У меня почти закончилась мана."},
    {"My power is nearly spent.", "Моя сила почти исчерпана."},
    {"Can't keep this up much longer.", "Не могу так долго продолжать."},
    {"My magic wanes. I need a moment.", "Моя магия слабеет. Мне нужна минутка."},
    {"I'm running dry.", "Я высыхаю."},
    {"My strength must be replenished.", "Мои силы нужно восполнить."},
    {"My reserves are just about spent.", "Мои запасы почти исчерпаны."},
    {"Not much magic left in me.", "Во мне осталось немного магии."},
    {"I haven't much magic left.", "У меня осталось немного магии."},
    {"My magic is nearly exhausted.", "Моя магия почти исчерпана."},
    {"Nearly spent, I am.", "Почти исчерпан я."},
    {"My power is fading.", "Моя сила угасает."},
    {"Even my magic has its limits.", "Даже у моей магии есть пределы."},
    {"My reserves grow thin.", "Мои запасы истощаются."},
    {"My magical reserves are dangerously low.", "Мои магические запасы опасно низки."},
    {"Running short on magic.", "Магия заканчивается."},
    {"I'll need to replenish my mana.", "Мне нужно восполнить ману."},
    {"I need time to recover my power.", "Мне нужно время восстановить силу."},
    {"Running short on magic here.", "Здесь магия заканчивается."},
    {"I must restore my magical strength.", "Я должен восстановить магическую силу."},
    {"I'm nearly spent.", "Я почти исчерпан."},
    {"I must renew my strength.", "Я должен обновить силы."},
    {"I need to replenish my reserves.", "Мне нужно восполнить запасы."},
    {"Need a little time to get my power back.", "Нужно немного времени вернуть силу."},
    {"There you go!", "Вот так!"},
    {"Make them regret it!", "Заставьте их пожалеть!"},
    {"Get after them!", "За ними!"},
    {"Go, my companion.", "Иди, мой спутник."},
    {"Go on, then. Do your worst.", "Давайте же. Делайте худшее."},
    {"Fight beside me.", "Сражайся рядом со мной."},
    {"Right on cue!", "Как раз вовремя!"},
    {"Go get them.", "Иди достань их."},
    {"Get them, friend!", "Достань их, друг!"},
    {"Show your fury!", "Покажи свою ярость!"},
    {"That's the spirit!", "Вот это дух!"},
    {"With me, faithful one.", "Со мной, верный."},
    {"Make yourself useful.", "Сделай себя полезным."},
    {"Stand beside me, companion.", "Стой рядом со мной, спутник."},
    {"Excellent! Engage!", "Отлично! В бой!"},
    {"At my side!", "Рядом со мной!"},
    {"Tear into them!", "Разорви их!"},
    {"Show them your teeth!", "Покажи им свои зубы!"},
    {"Strike true, my friend.", "Бей точно, мой друг."},
    {"Try not to get killed.", "Постарайся не погибнуть."},
    {"Fight with courage.", "Сражайся храбро."},
    {"That's my little helper!", "Это мой маленький помощник!"},
    {"Give them something to worry about.", "Дай им повод для беспокойства."},
    {"Damn it.", "Чёрт."},
    {"You served well.", "Ты хорошо послужил."},
    {"Ah, poor thing.", "Ах, бедняга."},
    {"You fought bravely.", "Ты храбро сражался."},
    {"Hmph. That was unfortunate.", "Хм. Это было неудачно."},
    {"Rest now.", "Теперь отдыхай."},
    {"Oh no!", "О нет!"},
    {"Ah, blasted luck.", "Ах, проклятая удача."},
    {"That's enough for now.", "Пока достаточно."},
    {"Your task is done.", "Твоя задача выполнена."},
    {"Away with you for a bit.", "Уходи ненадолго."},
    {"Go now, in peace.", "Иди теперь с миром."},
    {"Begone, for now.", "Исчезни пока."},
    {"You have earned your rest.", "Ты заслужил свой отдых."},
    {"You're off duty.", "Ты свободен от службы."},
    {"Off you go.", "Иди."},
    {"Understood.", "Понял."},
    {"It will be done.", "Будет сделано."},
    {"Aye.", "Да."},
    {"As you wish.", "Как пожелаете."},
    {"Very well.", "Очень хорошо."},
    {"I hear you.", "Я слышу вас."},
    {"Right away!", "Немедленно!"},
    {"Got it.", "Понял."},
    {"On it.", "Занимаюсь."},
    {"As you command.", "Как прикажете."},
    {"Right you are.", "Именно так."},
    {"It shall be done.", "Будет сделано."},
    {"If you insist.", "Если настаиваете."},
    {"I shall do so.", "Я так и сделаю."},
    {"Certainly!", "Конечно!"},
    {"Right away.", "Немедленно."},
    {"Consider it done.", "Считайте сделанным."},
    {"I shall see it done.", "Я прослежу, чтобы это было сделано."},
    {"Aye, on my way.", "Да, уже иду."},
    {"I understand.", "Я понимаю."},
    {"As requested.", "Как просили."},
    {"Your words are heard.", "Ваши слова услышаны."},
    {"Already on it!", "Уже занимаюсь!"},
    {"Leave it to me.", "Предоставьте мне."},
    {"My strength is yours.", "Моя сила — ваша."},
    {"Leave it with me.", "Предоставьте мне."},
    {"Very well, friend.", "Очень хорошо, друг."},
    {"Naturally.", "Естественно."},
    {"As you ask.", "Как просите."},
    {"Consider it handled.", "Считайте решённым."},
    {"I'll see to it.", "Я займусь этим."},
    {"So be it.", "Да будет так."},
    {"Can do.", "Могу."},
    {"I shall attend to it.", "Я займусь этим."},
    {"I'll attend to it.", "Я займусь этим."},
    {"I will see to it.", "Я прослежу за этим."},
    {"Not a problem!", "Не проблема!"},
    {"Sure thing.", "Конечно."},
    {"Payment's good. Lead the way.", "Плата хорошая. Ведите."},
    {"My strength is yours for the price we agreed.", "Моя сила — ваша за оговорённую цену."},
    {"You've hired the right one.", "Вы наняли кого надо."},
    {"I will honor our agreement.", "Я почту наше соглашение."},
    {"You've purchased my time. Use it wisely.", "Вы купили моё время. Используйте его мудро."},
    {"I will stand at your side.", "Я буду рядом с вами."},
    {"Excellent! Where are we going?", "Отлично! Куда идём?"},
    {"Coin first, trouble after. Let's go.", "Сначала монеты, потом неприятности. Пошли."},
    {"Let's get our bearings before we go too far.", "Осмотримся, прежде чем зайдём слишком далеко."},
    {"I wonder what lives here.", "Интересно, что здесь живёт."},
    {"New ground. Keep an eye out for a good road.", "Новая земля. Смотрите в оба в поисках хорошей дороги."},
    {"A different land. We should learn its ways.", "Другая земля. Нам стоит изучить её обычаи."},
    {"Somewhere else to get killed, then.", "Значит, ещё одно место, где можно погибнуть."},
    {"We have much to learn of this place.", "Нам многому предстоит научиться об этом месте."},
    {"I ought to make a proper map of this.", "Мне стоит составить настоящую карту этого."},
    {"New country. Wonder what's good to eat here.", "Новая страна. Интересно, что здесь вкусного поесть."},
    {"It's good to see the streets busy.", "Приятно видеть оживлённые улицы."},
    {"Plenty of people here. Keep moving.", "Здесь много людей. Продолжайте идти."},
    {"Look at the crowds! Best not lose each other.", "Посмотрите на толпы! Лучше не потеряться."},
    {"So much stone and so many voices.", "Столько камня и столько голосов."},
    {"Everywhere you turn, someone wants your money.", "Куда ни повернись, кто-то хочет ваших денег."},
    {"There is not much sky between these buildings.", "Между этими зданиями не так много неба."},
    {"Look at all those shops!", "Посмотрите на все эти лавки!"},
    {"Stay close. Easy to lose somebody in a place like this.", "Держитесь рядом. В таком месте легко кого-нибудь потерять."},
    {"We should find whatever we need among these merchants.", "Мы должны найти всё нужное у этих торговцев."},
    {"A strong city must have strong defenders.", "У сильного города должны быть сильные защитники."},
    {"Plenty of work for the smiths in a place this size.", "Много работы для кузнецов в месте такого размера."},
    {"Such a gathering of people changes the land around it.", "Такое скопление людей меняет землю вокруг."},
    {"All these people, and scarcely a moment's peace.", "Все эти люди, и едва ли момент покоя."},
    {"So many lives gathered within a single place.", "Столько жизней собрано в одном месте."},
    {"Think of all the goods moving through these streets!", "Подумайте о всех товарах, движущихся по этим улицам!"},
    {"Mind your coin purse in these crowds.", "Следите за кошельком в этих толпах."},
    {"At least there's somewhere to ask directions.", "По крайней мере, есть где спросить дорогу."},
    {"See whether they have need of anything.", "Посмотрите, не нужно ли им чего."},
    {"Small place. Might know a good smith here.", "Маленькое место. Может, знаю здесь хорошего кузнеца."},
    {"Few dwellings, but a welcome sight.", "Мало жилищ, но приятный вид."},
    {"How quaint. Everyone will know we've arrived.", "Как живописно. Все будут знать, что мы прибыли."},
    {"A modest shelter is better than none.", "Скромное убежище лучше, чем никакого."},
    {"I wonder if they have supplies.", "Интересно, есть ли у них припасы."},
    {"Bet the folk here know all the local gossip.", "Спорим, местные знают все здешние сплетни."},
    {"Let's see whether the locals need anything.", "Посмотрим, не нужно ли местным чего."},
    {"Find out who leads this settlement.", "Выясните, кто возглавляет это поселение."},
    {"Wonder if there's a decent forge about.", "Интересно, есть ли здесь приличная кузница."},
    {"Let us respect the peace of this place.", "Уважайте мир этого места."},
    {"Not much of a place, is it?", "Невелико место, правда?"},
    {"Let us greet these people peacefully.", "Поприветствуем этих людей мирно."},
    {"Perhaps someone here sells spare parts.", "Может, кто-то здесь продаёт запчасти."},
    {"Let's see what the locals are selling.", "Посмотрим, что продают местные."},
    {"Might be worth replenishing our supplies here.", "Может, стоит пополнить здесь припасы."},
    {"We should see what supplies they have.", "Нам стоит посмотреть, какие у них припасы."},
    {"A welcome sight after all that walking.", "Приятный вид после всей этой ходьбы."},
    {"Perhaps its inhabitants can guide us.", "Может, его жители смогут нас направить."},
    {"I wonder what passes for entertainment here.", "Интересно, что здесь считается развлечением."},
    {"Every settlement has something to teach a traveler.", "Каждому поселению есть чему научить путника."},
    {"Small settlements can have surprisingly good merchants.", "В маленьких поселениях могут быть удивительно хорошие торговцы."},
    {"Good place to find out what's happening nearby.", "Хорошее место узнать, что происходит поблизости."},
    {"A roof and a dry bed. What more could I ask?", "Крыша и сухая кровать. Чего ещё желать?"},
    {"A place to eat and sharpen my blade.", "Место поесть и наточить клинок."},
    {"Smells like supper. Now we're talking.", "Пахнет ужином. Вот это разговор."},
    {"A quiet corner would suit me well.", "Тихий уголок мне подошёл бы."},
    {"I'm told the food here is edible.", "Мне сказали, еда здесь съедобная."},
    {"I welcome the chance to sit a while.", "Я рад возможности посидеть немного."},
    {"I hope they have a chair my feet can reach.", "Надеюсь, у них есть стул, до которого достанут мои ноги."},
    {"Let's see what they're serving.", "Посмотрим, что они подают."},
    {"A proper meal would be welcome.", "Настоящая трапеза была бы кстати."},
    {"Even a warrior needs shelter.", "Даже воину нужно убежище."},
    {"Wonder what's on tap.", "Интересно, что там на разлив."},
    {"A little shelter from the road is welcome.", "Немного укрытия от дороги кстати."},
    {"I suppose the living need their comforts.", "Полагаю, живым нужны их удобства."},
    {"A warm hearth brings travelers together.", "Тёплый очаг собирает путников."},
    {"I could use a table to sort my equipment.", "Мне пригодился бы стол разобрать снаряжение."},
    {"Wonder what's cooking in there.", "Интересно, что там готовится."},
    {"Let's see what the innkeeper has to offer.", "Посмотрим, что может предложить трактирщик."},
    {"We can replenish our provisions here.", "Мы можем пополнить здесь провизию."},
    {"A good fire and a sturdy chair. Lovely.", "Хороший огонь и крепкий стул. Прелестно."},
    {"Let us enjoy the warmth while we can.", "Насладимся теплом, пока можем."},
    {"Hopefully nobody objects to my presence.", "Надеюсь, никто не против моего присутствия."},
    {"Let us rest our weary feet.", "Дадим отдых нашим усталым ногам."},
    {"Hopefully the beds aren't all human-sized.", "Надеюсь, кровати не все человеческого размера."},
    {"Good place to get out of the weather.", "Хорошее место укрыться от погоды."},
    {"Much of a people can be learned from their capital.", "Многое о народе можно узнать по его столице."},
    {"You can see the strength of its people in these halls.", "В этих залах видна сила его людей."},
    {"They've put generations of work into this place.", "Они вложили в это место поколения труда."},
    {"The heart of a people lies here.", "Здесь лежит сердце народа."},
    {"They certainly want visitors to be impressed.", "Они определённо хотят, чтобы посетители были впечатлены."},
    {"A place that carries the memory of its people.", "Место, несущее память своего народа."},
    {"Imagine how much planning went into all of this!", "Представьте, сколько планирования во всё это вложено!"},
    {"This is where all the important folk gather, eh?", "Здесь собираются все важные люди, да?"},
    {"Good to see another face from home.", "Приятно видеть ещё одно лицо из дома."},
    {"Strength to you, orc.", "Силы тебе, орк."},
    {"Ho there, kinsfolk!", "Эй там, родичи!"},
    {"Greetings, kin of the kaldorei.", "Приветствую, родичи калдорай."},
    {"Another of the Forsaken. Good.", "Ещё один из Отрекшихся. Хорошо."},
    {"Walk with the Earth Mother, kin.", "Иди с Матерью-Землёй, родич."},
    {"Ah, another gnome! Splendid.", "Ах, ещё один гном! Великолепно."},
    {"Always good to see another troll out here.", "Всегда приятно видеть здесь ещё одного тролля."},
    {"Horde. Keep your eyes open.", "Орда. Держите глаза открытыми."},
    {"Alliance. Stay alert.", "Альянс. Будьте настороже."},
    {"Horde ahead. Watch your flank.", "Орда впереди. Следите за флангом."},
    {"The Horde approaches. Be vigilant.", "Орда приближается. Будьте бдительны."},
    {"Alliance scum. Don't turn your back on them.", "Отребье Альянса. Не поворачивайтесь к ним спиной."},
    {"Alliance ahead. We must be ready.", "Альянс впереди. Мы должны быть готовы."},
    {"Oh, wonderful. Horde company.", "О, замечательно. Компания Орды."},
    {"Alliance over there. Watch them.", "Альянс вон там. Следите за ними."},
    {"Watch those creatures. They look ready to charge.", "Следите за этими существами. Они выглядят готовыми к атаке."},
    {"There is prey ahead, and it has seen us.", "Впереди добыча, и она нас видела."},
    {"Keep your distance till we're ready.", "Держите дистанцию, пока мы не готовы."},
    {"Let us not disturb them needlessly.", "Не будем беспокоить их без нужды."},
    {"Charming fauna. Really.", "Очаровательная фауна. Правда."},
    {"Give them space unless we mean to fight.", "Дайте им пространство, если только мы не собираемся сражаться."},
    {"Those don't look like the friendly sort.", "Те не выглядят дружелюбными."},
    {"These beasts don't want company.", "Эти звери не хотят компании."},
    {"Best keep our distance until we're ready.", "Лучше держать дистанцию, пока мы не готовы."},
    {"Do not let them catch us unprepared.", "Не дайте им застать нас врасплох."},
    {"Careful. We might draw the whole lot.", "Осторожно. Мы можем привлечь всю стаю."},
    {"Give these creatures a wide berth.", "Обходите этих существ широко."},
    {"They look unpleasantly eager.", "Они выглядят неприятно жадными."},
    {"Let us pass without bloodshed if we can.", "Пройдём без кровопролития, если сможем."},
    {"I doubt they're interested in a peaceful exchange.", "Сомневаюсь, что они заинтересованы в мирном обмене."},
    {"Those beasts look hungry.", "Те звери выглядят голодными."},
    {"Those creatures look territorial.", "Те существа выглядят территориальными."},
    {"Choose your prey carefully.", "Выбирайте добычу осторожно."},
    {"Keep your weapons handy around these beasts.", "Держите оружие под рукой рядом с этими зверями."},
    {"They defend their territory. Be mindful.", "Они защищают свою территорию. Будьте внимательны."},
    {"I'd rather not discover what they eat.", "Я предпочёл бы не выяснять, что они едят."},
    {"These creatures are warning us away.", "Эти существа предупреждают нас держаться подальше."},
    {"We should avoid provoking more than one at a time.", "Нам стоит избегать провоцировать больше одного за раз."},
    {"Watch where you're walking around them.", "Следите, куда идёте рядом с ними."},
    {"Looks like there's more beyond that entrance.", "Похоже, за этим входом есть ещё что-то."},
    {"Something has made its lair here.", "Что-то устроило здесь своё логово."},
    {"Wonder how far down that goes.", "Интересно, как далеко вниз это идёт."},
    {"There is darkness within. Be wary.", "Внутри темнота. Будьте осторожны."},
    {"Well. That looks invitingly dreadful.", "Ну. Выглядит приглашающе ужасно."},
    {"Many paths lead beneath the earth. Be careful.", "Многие пути ведут под землю. Будьте осторожны."},
    {"Oh, an entrance! I wonder what's behind it.", "О, вход! Интересно, что за ним."},
    {"You reckon there's something worth taking inside?", "Думаете, внутри есть что-то стоящее?"},
    {"Keep together; we don't know the way out yet.", "Держитесь вместе; мы ещё не знаем выхода."},
    {"No wandering. We move together.", "Не бродить. Мы движемся вместе."},
    {"Mind the corners. No use getting split up.", "Следите за углами. Нет смысла разделяться."},
    {"Stay within sight of one another.", "Оставайтесь в поле зрения друг друга."},
    {"Try not to leave any of us down here.", "Постарайтесь никого из нас здесь не оставить."},
    {"Our safety lies in staying together.", "Наша безопасность — в том, чтобы держаться вместе."},
    {"Everyone accounted for? Excellent.", "Все на месте? Отлично."},
    {"Stick close. This place could get ugly.", "Держитесь рядом. Это место может стать уродливым."},
    {"That'll make a good point of reference.", "Это будет хорошей точкой отсчёта."},
    {"Remember this place. We may need it again.", "Запомните это место. Оно может нам ещё понадобиться."},
    {"I'll remember this spot.", "Я запомню это место."},
    {"Take note of this place as we pass.", "Отметьте это место, проходя мимо."},
    {"At least it stands out amid all the scenery.", "По крайней мере, оно выделяется среди пейзажа."},
    {"A place such as this helps guide the traveler.", "Такое место помогает направлять путника."},
    {"Oh, that's worth marking on the map.", "О, это стоит отметить на карте."},
    {"Hard to miss that on the way back.", "Трудно пропустить это на обратном пути."},
    {"Now there's something you don't see every day.", "Вот то, что не видишь каждый день."},
    {"I have not seen its like often.", "Я нечасто видел подобное."},
    {"Well, that's a rare sight!", "Ну, это редкое зрелище!"},
    {"Hold. Look at that creature.", "Стойте. Посмотрите на это существо."},
    {"An oddity. I wonder what it's worth.", "Диковина. Интересно, сколько оно стоит."},
    {"Let us take care. Such creatures are uncommon.", "Будем осторожны. Такие существа редки."},
    {"Wait! That one's rather unusual.", "Подождите! Тот довольно необычен."},
    {"Look at that! Fine specimen, that one.", "Посмотрите на это! Отличный экземпляр, тот."},
    {"That should settle the matter.", "Это должно уладить дело."},
    {"We have done what we came to do.", "Мы сделали то, ради чего пришли."},
    {"There, that's another job done.", "Вот, ещё одна работа сделана."},
    {"Our task is fulfilled.", "Наша задача выполнена."},
    {"At last. One obligation fewer.", "Наконец. Одним обязательством меньше."},
    {"Our labor has borne fruit.", "Наш труд принёс плоды."},
    {"Another successful undertaking!", "Ещё одно успешное предприятие!"},
    {"Done and done. What's next?", "Сделано и сделано. Что дальше?"},
    {"That's our business finished.", "Наше дело закончено."},
    {"We have honored our task.", "Мы почли нашу задачу."},
    {"Another job off the books.", "Ещё одна работа из книг вычеркнута."},
    {"Our promise is fulfilled.", "Наше обещание выполнено."},
    {"One fewer errand to endure.", "Одним поручением меньше терпеть."},
    {"Our efforts have borne fruit.", "Наши усилия принесли плоды."},
    {"Objective accomplished!", "Цель достигнута!"},
    {"That's another job finished.", "Ещё одна работа закончена."},
    {"We've kept our word.", "Мы сдержали слово."},
    {"Our work here is finished.", "Наша работа здесь закончена."},
    {"Good day's work, that.", "Хорошая дневная работа, это."},
    {"We have accomplished our purpose.", "Мы достигли нашей цели."},
    {"Another satisfied employer, presumably.", "Ещё один довольный работодатель, предположительно."},
    {"We have fulfilled our duty.", "Мы выполнили свой долг."},
    {"That worked out rather nicely.", "Это вышло довольно хорошо."},
    {"We've done what we promised.", "Мы сделали то, что обещали."},
    {"I think the cold has got right through my boots.", "Думаю, холод пробрался прямо сквозь мои сапоги."},
    {"The snow will hide tracks. Watch where we tread.", "Снег скроет следы. Следите, куда мы ступаем."},
    {"Ah, snow on the peaks. That's as it should be.", "Ах, снег на вершинах. Так и должно быть."},
    {"Even the air here has the stillness of winter.", "Даже воздух здесь имеет зимнюю тишину."},
    {"For once, being cold scarcely bothers me.", "В кои-то веки холод меня едва беспокоит."},
    {"Life is stubborn to take root in such a place.", "Жизнь упряма, чтобы пустить корни в таком месте."},
    {"Remind me to fit better insulation into these gloves.", "Напомните мне поставить лучшую изоляцию в эти перчатки."},
    {"Nobody told me to bring another coat.", "Никто не сказал мне принести ещё одно пальто."},
    {"I can see why the dwarves build their homes beneath the mountains.", "Я понимаю, почему дворфы строят дома под горами."},
    {"The dwarves know how to defend these narrow mountain passes.", "Дворфы знают, как защищать эти узкие горные перевалы."},
    {"Nothing like the mountain air around Kharanos.", "Ничто не сравнится с горным воздухом вокруг Караноса."},
    {"Even beneath this snow, the mountain forests endure.", "Даже под этим снегом горные леса сохраняются."},
    {"At least the cold keeps the smell of decay down.", "По крайней мере, холод сдерживает запах разложения."},
    {"The creatures of these mountains must endure bitter winters.", "Существа этих гор должны терпеть суровые зимы."},
    {"Snow is getting into every moving part of my equipment.", "Снег попадает в каждую подвижную часть моего снаряжения."},
    {"Those snowy roads make it hard to keep your footing.", "На этих снежных дорогах трудно устоять."},
    {"Dust everywhere. How do they keep water out here?", "Пыль повсюду. Как они хранят здесь воду?"},
    {"Hard country breeds hard people.", "Суровая земля рождает суровых людей."},
    {"This rock looks as though it'd break a poor pickaxe.", "Эта скала выглядит так, будто сломает бедную кирку."},
    {"What little shade this land offers is precious.", "Та малая тень, что даёт эта земля, драгоценна."},
    {"I can taste the dust. I wish I couldn't.", "Я чувствую вкус пыли. Хотел бы не чувствовать."},
    {"There is strength in the life that endures this heat.", "В жизни, выдерживающей эту жару, есть сила."},
    {"The thermal expansion on my gear is dreadful here.", "Тепловое расширение моего снаряжения здесь ужасно."},
    {"Hot enough to fry something right on a stone.", "Достаточно жарко, чтобы поджарить что-нибудь прямо на камне."},
    {"Orgrimmar must depend heavily on the water from these rivers.", "Оргриммар, должно быть, сильно зависит от воды этих рек."},
    {"Every stone of Durotar reminds us what we fought to build.", "Каждый камень Дуротара напоминает нам, за что мы сражались, чтобы построить."},
    {"Not much timber for building in this red country.", "Не так много леса для строительства в этой красной стране."},
    {"The land bears the marks of heat and hardship.", "Земля несёт следы жары и лишений."},
    {"Even the earth here looks thoroughly parched.", "Даже земля здесь выглядит совершенно пересохшей."},
    {"The beasts of Durotar have adapted well to this harsh land.", "Звери Дуротара хорошо приспособились к этой суровой земле."},
    {"These dry gullies would make excellent channels for irrigation.", "Эти сухие овраги стали бы отличными каналами для орошения."},
    {"Good thing the sea is never too far from these dry hills.", "Хорошо, что море никогда не бывает слишком далеко от этих сухих холмов."},
    {"It's hard to imagine these fields before the ruin.", "Трудно представить эти поля до руин."},
    {"Something foul has taken root in this soil.", "Что-то мерзкое пустило корни в этой почве."},
    {"Not a healthy-looking bit of woodland, is it?", "Нездоровый на вид лесок, правда?"},
    {"The land bears terrible wounds.", "Земля несёт ужасные раны."},
    {"It's the smell of home, such as it is.", "Это запах дома, какой он есть."},
    {"I hope that in time this earth may heal.", "Надеюсь, со временем эта земля сможет исцелиться."},
    {"I don't like the look of those trees one bit.", "Мне совсем не нравится вид тех деревьев."},
    {"Even the birds sound wrong here.", "Даже птицы здесь звучат неправильно."},
    {"The old farmhouses are a sad reminder of Lordaeron.", "Старые фермы — печальное напоминание о Лордероне."},
    {"The Forsaken have claimed a wounded land as their home.", "Отрекшиеся заявили раненую землю как свой дом."},
    {"These ruined farms must once have supplied a great kingdom.", "Эти разрушенные фермы когда-то, должно быть, снабжали великое королевство."},
    {"The forests still bear the shadow of the Scourge.", "Леса всё ещё несут тень Плети."},
    {"Some of these roads are more familiar than I'd like.", "Некоторые из этих дорог знакомее, чем мне хотелось бы."},
    {"The earth remembers the suffering that took place here.", "Земля помнит страдания, происходившие здесь."},
    {"The contamination here appears to have affected nearly everything.", "Загрязнение здесь, похоже, затронуло почти всё."},
    {"Even the water in these glades looks sick.", "Даже вода в этих полянах выглядит больной."},
    {"These trees make our forests look like gardens.", "Эти деревья заставляют наши леса выглядеть садами."},
    {"In these woods even the trees seem to watch us.", "В этих лесах даже деревья, кажется, наблюдают за нами."},
    {"Wouldn't fancy felling a tree that size.", "Не хотелось бы рубить дерево такого размера."},
    {"Walk softly. The woods have long memories.", "Идите тихо. У лесов долгая память."},
    {"A rather ostentatious amount of foliage.", "Довольно показное количество листвы."},
    {"Old forests ought to be treated with respect.", "К старым лесам следует относиться с уважением."},
    {"The canopy must be hundreds of feet above us!", "Кроны должны быть в сотнях футов над нами!"},
    {"Feels like something's looking down at us from the branches.", "Кажется, что-то смотрит на нас с ветвей."},
    {"These woods make the roads of Elwynn seem remarkably open.", "Эти леса заставляют дороги Элвинна казаться заметно открытыми."},
    {"The kaldorei will not surrender these forests easily.", "Калдорай не отдадут эти леса легко."},
    {"Hard to believe there's enough sunlight beneath these branches.", "Трудно поверить, что под этими ветвями достаточно солнечного света."},
    {"Every glade of Ashenvale carries a memory of our people.", "Каждая поляна Ясеневого леса несёт память нашего народа."},
    {"These ancient trees seem rather difficult to kill.", "Эти древние деревья кажутся довольно трудными для убийства."},
    {"The forests of Ashenvale deserve careful stewardship.", "Леса Ясеневого леса заслуживают тщательной заботы."},
    {"The root systems here must extend for enormous distances.", "Корневые системы здесь должны простираться на огромные расстояния."},
    {"Keep your eyes on the trees. The kaldorei know these woods well.", "Следите за деревьями. Калдорай хорошо знают эти леса."},
    {"Murlocs. Watch the shallows; there's rarely just one.", "Мурлоки. Следите за мелководьем; редко бывает только один."},
    {"Cut them off before the others come.", "Отрежьте их, прежде чем придут остальные."},
    {"Slippery wee pests. Mind the ones behind you.", "Скользкие мелкие вредители. Следите за теми, кто позади вас."},
    {"Be wary near the water. They gather quickly.", "Будьте осторожны у воды. Они быстро собираются."},
    {"Must they all make that infernal noise?", "Неужели все они должны издавать этот адский шум?"},
    {"Best not to approach their waters lightly.", "Лучше не приближаться к их водам легкомысленно."},
    {"If I never hear that noise again, it'll be too soon.", "Если я никогда больше не услышу этот шум, это будет слишком скоро."},
    {"I hate when they start calling to one another.", "Ненавижу, когда они начинают звать друг друга."},
    {"Watch the waterline. Their camps are rarely far apart.", "Следите за линией воды. Их лагеря редко далеко друг от друга."},
    {"Keep them away from their huts.", "Держите их подальше от их хижин."},
    {"Rotten little fish-men. Always in groups.", "Гнилые маленькие рыболюди. Всегда группами."},
    {"Their numbers make them dangerous.", "Их число делает их опасными."},
    {"Even death would be preferable to that noise.", "Даже смерть была бы предпочтительнее этого шума."},
    {"Respect their numbers, however small they appear.", "Уважайте их число, какими бы малыми они ни казались."},
    {"I wonder how that dreadful noise travels underwater.", "Интересно, как этот ужасный шум путешествует под водой."},
    {"One murloc means plenty more nearby.", "Один мурлок означает много ещё поблизости."},
    {"Try not to let one run back to its friends.", "Постарайтесь не дать одному убежать обратно к друзьям."},
    {"They are small, but their numbers are many.", "Они малы, но их число велико."},
    {"Mind those spears coming out of the water.", "Следите за теми копьями, выходящими из воды."},
    {"Do not let them drive us toward the water.", "Не дайте им загнать нас к воде."},
    {"I suppose they smell better underwater.", "Полагаю, под водой они пахнут лучше."},
    {"Their waters are best crossed with caution.", "Их воды лучше пересекать с осторожностью."},
    {"Their settlements seem remarkably difficult to clear.", "Их поселения кажутся заметно трудными для зачистки."},
    {"Keep clear of those little huts.", "Держитесь подальше от тех маленьких хижин."},
    {"Gnolls ahead. Don't get caught among the pack.", "Гноллы впереди. Не дайте поймать себя среди стаи."},
    {"Break their pack and the rest will follow.", "Разбейте их стаю, и остальные последуют."},
    {"Ugly brutes. They stink like a wet dog.", "Уродливые громилы. Они воняют, как мокрая собака."},
    {"They hunt together. Be mindful of the others.", "Они охотятся вместе. Следите за остальными."},
    {"Somehow they smell worse alive.", "Каким-то образом живые они пахнут хуже."},
    {"Do not let the pack surround us.", "Не дайте стае окружить нас."},
    {"Those claws would ruin any decent piece of machinery.", "Те когти испортили бы любую приличную машину."},
    {"Look out for the rest of the pack.", "Следите за остальной стаей."},
    {"Those gnolls will call for help if we let them.", "Те гноллы позовут на помощь, если мы позволим."},
    {"Separate them and they will fall.", "Разделите их, и они падут."},
    {"More mangy hyenas with weapons.", "Ещё паршивые гиены с оружием."},
    {"The pack will defend its own. Be careful.", "Стая будет защищать своих. Будьте осторожны."},
    {"An entire camp of walking fleas.", "Целый лагерь ходячих блох."},
    {"Their hunger makes them dangerous.", "Их голод делает их опасными."},
    {"They appear to organize themselves into quite effective packs.", "Они, похоже, организуются в довольно эффективные стаи."},
    {"Those gnolls always bring their friends.", "Те гноллы всегда приводят друзей."},
    {"Watch the paths around their camp.", "Следите за тропами вокруг их лагеря."},
    {"Their pack is their strength. Break it.", "Их стая — их сила. Разбейте её."},
    {"Don't let the hairy brutes get behind us.", "Не дайте волосатым громилам зайти нам за спину."},
    {"Watch for others concealed near their camp.", "Следите за другими, скрывающимися рядом с их лагерем."},
    {"Their manners are scarcely better than their smell.", "Их манеры едва лучше их запаха."},
    {"We must not allow their pack to encircle us.", "Мы не должны позволить их стае окружить нас."},
    {"I'd prefer not to test the strength of those jaws.", "Я предпочёл бы не проверять силу тех челюстей."},
    {"Watch for more coming out of the camp.", "Следите за ещё выходящими из лагеря."},
    {"The dead ought to be resting, not shambling about.", "Мёртвые должны покоиться, а не бродить."},
    {"There is no honor in tormenting the dead. End it.", "Нет чести в том, чтобы мучить мёртвых. Покончите с этим."},
    {"Let's put them back in the ground.", "Давайте вернём их в землю."},
    {"May their spirits find peace at last.", "Пусть их духи наконец найдут покой."},
    {"Look at them. No thought of their own.", "Посмотрите на них. Никакой собственной мысли."},
    {"Release them from this existence.", "Освободите их от этого существования."},
    {"I really dislike anything that keeps moving when it shouldn't.", "Мне действительно не нравится всё, что продолжает двигаться, когда не должно."},
    {"Keep your distance from those rotting things.", "Держитесь подальше от тех гниющих вещей."},
    {"Whatever they once were, they're beyond reasoning now.", "Чем бы они ни были когда-то, теперь они вне разума."},
    {"These dead have no will of their own.", "У этих мёртвых нет собственной воли."},
    {"Mind the walking corpses. They're tougher than they look.", "Осторожно с ходячими трупами. Они крепче, чем выглядят."},
    {"Their souls deserve release from this torment.", "Их души заслуживают освобождения от этого мучения."},
    {"Mindless servants. I know their kind too well.", "Бездумные слуги. Я слишком хорошо знаю их род."},
    {"The spirits should not be bound to such forms.", "Духи не должны быть привязаны к таким формам."},
    {"Their bodies shouldn't function at all. Fascinating, in a dreadful way.", "Их тела вообще не должны функционировать. Завораживает, ужасным образом."},
    {"Those dead things won't listen to reason.", "Те мёртвые вещи не послушают разума."},
    {"We should give those restless dead their peace.", "Нам следует дать тем беспокойным мёртвым их покой."},
    {"End their torment with a swift blow.", "Покончите с их мучением быстрым ударом."},
    {"No use asking those bones to surrender.", "Нет смысла просить те кости сдаться."},
    {"Such corruption must not be allowed to spread.", "Такой порче нельзя позволять распространяться."},
    {"There is a difference between being dead and being free.", "Есть разница между быть мёртвым и быть свободным."},
    {"May we return these poor creatures to their rest.", "Да вернём мы этих бедных существ к их покою."},
    {"I would rather not examine one up close.", "Я предпочёл бы не рассматривать одного вблизи."},
    {"Best put those restless bones to sleep.", "Лучше уложить те беспокойные кости спать."},
    {"How does one go about fighting something like that?", "Как вообще сражаться с чем-то таким?"},
    {"Respect its power. Do not fear it.", "Уважайте его силу. Не бойтесь его."},
    {"Can't exactly count on common armor against that.", "Нельзя особо рассчитывать на обычную броню против этого."},
    {"The elements are not ours to command without consequence.", "Стихии не наши, чтобы командовать ими без последствий."},
    {"No flesh to rot. How inconvenient.", "Нет плоти, чтобы гнить. Как неудобно."},
    {"The spirits here are greatly disturbed.", "Духи здесь сильно потревожены."},
    {"Fascinating. Rather dangerous, but fascinating.", "Завораживает. Довольно опасно, но завораживает."},
    {"Don't get too close to that thing until we know what it does.", "Не подходите слишком близко к той вещи, пока мы не знаем, что она делает."},
    {"Keep clear until we know what we're dealing with.", "Держитесь подальше, пока мы не знаем, с чем имеем дело."},
    {"The elements are powerful foes.", "Стихии — могущественные враги."},
    {"Hard to crack something that hasn't got proper bones.", "Трудно разбить что-то, у чего нет настоящих костей."},
    {"The elements have taken an unsettled form.", "Стихии приняли беспокойную форму."},
    {"At least there'll be no corpse to dispose of.", "По крайней мере, не будет трупа, который нужно убирать."},
    {"The balance of the elements is disturbed here.", "Равновесие стихий здесь нарушено."},
    {"Living elemental matter. Remarkable!", "Живая стихийная материя. Замечательно!"},
    {"That thing's made of trouble itself.", "Та вещь сделана из самих неприятностей."},
    {"Ordinary defenses may not help against that creature.", "Обычная защита может не помочь против того существа."},
    {"Do not mistake its strange form for weakness.", "Не принимайте его странную форму за слабость."},
    {"I'd not trust a shield against the likes of that.", "Я не доверился бы щиту против такого."},
    {"Approach with respect, but remain prepared.", "Приближайтесь с уважением, но оставайтесь готовы."},
    {"I wonder what it considers a fatal wound.", "Интересно, что оно считает смертельной раной."},
    {"We must be cautious when facing such spirits.", "Мы должны быть осторожны, сталкиваясь с такими духами."},
    {"I suspect ordinary mechanical defenses will be inadequate.", "Подозреваю, обычная механическая защита будет недостаточна."},
    {"Don't expect ordinary armor to stop all of that.", "Не ожидайте, что обычная броня остановит всё это."},
    {"These woods supply half of Stormwind's timber.", "Эти леса поставляют половину древесины Штормграда."},
    {"Too many human patrols for my liking.", "Слишком много человеческих патрулей на мой вкус."},
    {"Fine woodland. Shame about the kobolds.", "Хороший лес. Жаль кобольдов."},
    {"These forests have suffered much from human settlement.", "Эти леса много страдали от человеческих поселений."},
    {"Such pleasant countryside. I almost remember enjoying it.", "Такая приятная сельская местность. Я почти помню, как наслаждался ею."},
    {"The farms sit well among these trees.", "Фермы хорошо стоят среди этих деревьев."},
    {"The mills here could use some better machinery.", "Мельницам здесь не помешало бы лучшее оборудование."},
    {"Even the little rivers here have murlocs.", "Даже в маленьких реках здесь есть мурлоки."},
    {"Goldshire has always been a welcome stop on the road to Stormwind.", "Златоземье всегда было приятной остановкой на дороге в Штормград."},
    {"Stormwind's farms would be difficult to defend across all these woods.", "Фермы Штормграда было бы трудно защищать через все эти леса."},
    {"The mines around here ought to produce some decent copper.", "Шахты здесь должны давать приличную медь."},
    {"The woodland creatures have learned to live beside the human farms.", "Лесные существа научились жить рядом с человеческими фермами."},
    {"The sound of the mills brings back memories of Lordaeron.", "Звук мельниц возвращает воспоминания о Лордероне."},
    {"These streams keep the surrounding farmland fertile.", "Эти ручьи сохраняют плодородие окрестных пахотных земель."},
    {"Those kobolds certainly know how to excavate a tunnel.", "Те кобольды определённо умеют рыть туннель."},
    {"Watch the ponds. The murlocs seem to claim every one.", "Следите за прудами. Мурлоки, похоже, претендуют на каждый."},
    {"Westfall used to feed Stormwind. Look at it now.", "Западный Край раньше кормил Штормград. Посмотрите на него теперь."},
    {"Stormwind cannot even protect its own farmers.", "Штормград даже не может защитить собственных фермеров."},
    {"Good farmland going to waste. Bloody shame.", "Хорошая пахотная земля пропадает. Проклятый позор."},
    {"The soil is exhausted, and its people suffer with it.", "Почва истощена, и её люди страдают вместе с ней."},
    {"Starvation makes people remarkably desperate.", "Голод делает людей замечательно отчаявшимися."},
    {"These fields need tending, not more bloodshed.", "Этим полям нужен уход, а не ещё кровопролитие."},
    {"Those harvest machines weren't built to chase people.", "Те уборочные машины не были построены гоняться за людьми."},
    {"Best watch those scarecrows. Some of them move.", "Лучше следите за теми пугалами. Некоторые из них движутся."},
    {"The people here deserve better than what Stormwind has given them.", "Люди здесь заслуживают лучшего, чем дал им Штормград."},
    {"The Defias have made good use of Stormwind's neglect.", "Братство Справедливости хорошо воспользовалось пренебрежением Штормграда."},
    {"Those old windmills could still serve a purpose with a little work.", "Те старые ветряные мельницы ещё могли бы служить цели при небольшой работе."},
    {"The winds carry the dust of fields that once flourished.", "Ветры несут пыль полей, которые когда-то процветали."},
    {"These abandoned farms remind me of the early days of the plague.", "Эти заброшенные фермы напоминают мне ранние дни чумы."},
    {"The land could recover if its people were given peace.", "Земля могла бы восстановиться, если бы её людям дали мир."},
    {"I wonder how many of those harvest machines can be salvaged.", "Интересно, сколько тех уборочных машин можно спасти."},
    {"Plenty of trouble hiding among those old farm buildings.", "Много неприятностей прячется среди тех старых фермерских зданий."},
    {"The roads were safer here before the darkness came.", "Дороги здесь были безопаснее до прихода тьмы."},
    {"Keep a fire burning. The dead walk these woods.", "Держите огонь горящим. Мёртвые ходят по этим лесам."},
    {"I'd not fancy spending a night in Raven Hill.", "Не хотелось бы провести ночь в Вороньем Холме."},
    {"Something has twisted the life of this forest.", "Что-то исказило жизнь этого леса."},
    {"Rather reminds me of Tirisfal, only with more spiders.", "Скорее напоминает Тирисфаль, только с большим количеством пауков."},
    {"Even the living trees seem troubled here.", "Даже живые деревья здесь кажутся встревоженными."},
    {"How do these trees grow with so little sunlight?", "Как эти деревья растут при таком малом солнечном свете?"},
    {"Nothing good comes out of those graveyards.", "Ничего хорошего не выходит из тех кладбищ."},
    {"Darkshire's watch must have a difficult time keeping these roads safe.", "Дозору Тёмнолесья, должно быть, трудно держать эти дороги безопасными."},
    {"The creatures here seem to hunt without fear of daylight.", "Существа здесь, похоже, охотятся без страха дневного света."},
    {"These woods could make even a dwarf afraid of the dark.", "Эти леса могли бы заставить даже дворфа бояться темноты."},
    {"The darkness around these ancient trees is deeply unnatural.", "Тьма вокруг этих древних деревьев глубоко неестественна."},
    {"How thoughtful. An entire forest suited to my complexion.", "Как заботливо. Целый лес, подходящий моему цвету лица."},
    {"The spirits of these woods are restless.", "Духи этих лесов беспокойны."},
    {"I'd like to measure how much daylight actually reaches the ground here.", "Я хотел бы измерить, сколько дневного света действительно достигает земли здесь."},
    {"Best keep away from the shadows around those old tombs.", "Лучше держаться подальше от теней вокруг тех старых гробниц."},
    {"That's an impressive dam. Must have taken years to build.", "Это впечатляющая плотина. Должно быть, годы ушли на строительство."},
    {"The dwarves have made a fortress of these mountains.", "Дворфы сделали крепость из этих гор."},
    {"Ah, the Loch. Now there's a proper view.", "Ах, Лок. Вот это настоящий вид."},
    {"The waters here are remarkably still.", "Воды здесь замечательно тихи."},
    {"A great deal of effort to hold back some water.", "Много усилий, чтобы сдержать немного воды."},
    {"The Loch gives life to all these valleys.", "Лок даёт жизнь всем этим долинам."},
    {"The Stonewrought Dam is a marvel of engineering.", "Плотина Каменной Ковки — чудо инженерии."},
    {"Wonder what sort of fish grow that big up here.", "Интересно, какая рыба вырастает такой большой здесь наверху."},
    {"The road around the Loch offers a fine view of the mountains.", "Дорога вокруг Лока предлагает хороший вид на горы."},
    {"These valleys give the dwarves excellent natural defenses.", "Эти долины дают дворфам отличную естественную защиту."},
    {"Thelsamar's a good place to find a warm meal after a day's mining.", "Телсамар — хорошее место найти тёплую еду после дня добычи."},
    {"The mountain waters bring life to these quiet woodlands.", "Горные воды приносят жизнь в эти тихие леса."},
    {"Rather peaceful, if one ignores the troggs.", "Довольно мирно, если игнорировать троггов."},
    {"The waters of the Loch sustain many creatures.", "Воды Лока поддерживают многих существ."},
    {"The dam's masonry has held up remarkably well under all that pressure.", "Каменная кладка плотины замечательно хорошо держалась под всем этим давлением."},
    {"Those troggs have made themselves at home in these hills.", "Те трогги обосновались в этих холмах."},
    {"I can see why the Horde needs its caravans.", "Я понимаю, почему Орде нужны её караваны."},
    {"The Crossroads keeps our people supplied across these plains.", "Перекрёсток снабжает наш народ через эти равнины."},
    {"A long road without a decent bit of shade.", "Долгая дорога без приличного клочка тени."},
    {"These plains bear the scars of an ancient forest.", "Эти равнины несут шрамы древнего леса."},
    {"All this dry grass, and not a comfortable grave in sight.", "Вся эта сухая трава, и никакой удобной могилы в поле зрения."},
    {"Our hunters know the paths of these great herds.", "Наши охотники знают пути этих больших стад."},
    {"Keeping machinery free of dust here must be impossible.", "Держать машины свободными от пыли здесь должно быть невозможно."},
    {"Keep away from the quillboar thickets.", "Держитесь подальше от зарослей иглошкуров."},
    {"These roads seem to stretch forever between settlements.", "Эти дороги, кажется, тянутся вечно между поселениями."},
    {"These roads are the lifeblood of the Horde in Kalimdor.", "Эти дороги — жизненная кровь Орды в Калимдоре."},
    {"I'd give a good coin for a cold drink out on these plains.", "Я дал бы хорошую монету за холодный напиток здесь, на этих равнинах."},
    {"The great herds still thrive despite the dryness of these plains.", "Большие стада всё ещё процветают, несмотря на сухость этих равнин."},
    {"The vultures here appear to be doing exceptionally well.", "Стервятники здесь, похоже, чувствуют себя исключительно хорошо."},
    {"The migration of the herds follows paths older than the roads.", "Миграция стад следует путями старше дорог."},
    {"The distances between settlements here make supply transport quite a problem.", "Расстояния между поселениями здесь делают перевозку припасов значительной проблемой."},
    {"Ratchet's a welcome sight after walking these dusty plains.", "Кабестан — приятный вид после ходьбы по этим пыльным равнинам."},
    {"I've rarely seen pastures so green.", "Я редко видел такие зелёные пастбища."},
    {"The tauren chose their homeland well.", "Таурены хорошо выбрали свою родину."},
    {"Thunder Bluff looks like a long climb.", "Громовой Утёс выглядит как долгий подъём."},
    {"The tauren have preserved the beauty of these plains.", "Таурены сохранили красоту этих равнин."},
    {"A pleasant enough place, provided one avoids the sunlight.", "Довольно приятное место, если избегать солнечного света."},
    {"These plains are the heart of our people.", "Эти равнины — сердце нашего народа."},
    {"Those lifts must carry an astonishing amount of weight.", "Те подъёмники должны нести поразительное количество веса."},
    {"Good hunting here, if the tauren permit it.", "Хорошая охота здесь, если таурены позволят."},
    {"The mesas around Thunder Bluff make impressive natural defenses.", "Столовые горы вокруг Громового Утёса делают впечатляющую естественную защиту."},
    {"The tauren have earned the peace of these green valleys.", "Таурены заслужили мир этих зелёных долин."},
    {"Those tauren know how to make good use of hides and timber.", "Те таурены умеют хорошо использовать шкуры и лес."},
    {"The grasses of Mulgore move like water beneath the wind.", "Травы Мулгора движутся, как вода под ветром."},
    {"The abundance of living things here is almost excessive.", "Изобилие живых существ здесь почти чрезмерно."},
    {"The winds of Mulgore carry the voices of our ancestors.", "Ветры Мулгора несут голоса наших предков."},
    {"The suspension bridges of Thunder Bluff are quite ingenious.", "Подвесные мосты Громового Утёса довольно изобретательны."},
    {"Those big plains beasts could feed a whole village.", "Те большие равнинные звери могли бы накормить целую деревню."},
    {"The old roads still lead toward Gilneas.", "Старые дороги всё ещё ведут к Гилнеасу."},
    {"The Forsaken have dangerous neighbors in this forest.", "У Отрекшихся опасные соседи в этом лесу."},
    {"Those worgen make a poor substitute for ordinary wolves.", "Те воргены — плохая замена обычным волкам."},
    {"The sickness of Tirisfal has spread into these woods.", "Болезнь Тирисфаля распространилась в эти леса."},
    {"The old villages are quieter than I remember.", "Старые деревни тише, чем я помню."},
    {"There is little peace left beneath these trees.", "Под этими деревьями осталось мало мира."},
    {"I'd rather not investigate what happened at Pyrewood.", "Я предпочёл бы не расследовать, что случилось в Пирвуде."},
    {"Keep an eye on the wolves. Some walk on two legs.", "Следите за волками. Некоторые ходят на двух ногах."},
    {"The ruins around Ambermill show how far Lordaeron has fallen.", "Руины вокруг Янтарной Мельницы показывают, как далеко пал Лордерон."},
    {"Silverpine is a hard frontier for the Forsaken to hold.", "Серебряный Бор — трудная граница для Отрекшихся."},
    {"There's no shortage of timber here, though I'd not fancy cutting it.", "Здесь нет недостатка в лесе, хотя я не хотел бы его рубить."},
    {"The corruption has left these forests deeply unsettled.", "Порча оставила эти леса глубоко встревоженными."},
    {"The road toward the Sepulcher is one I know well.", "Дорога к Гробнице — та, что я хорошо знаю."},
    {"Even the wolves of these woods seem troubled.", "Даже волки этих лесов кажутся встревоженными."},
    {"The roads here could use considerable repair after all that fighting.", "Дорогам здесь не помешал бы значительный ремонт после всех тех боёв."},
    {"Something nasty has taken hold around that old keep.", "Что-то мерзкое обосновалось вокруг той старой крепости."},
    {"Between the pirates and the jungle, it's a wonder Booty Bay survives.", "Между пиратами и джунглями чудо, что Пиратская Бухта выживает."},
    {"The Gurubashi still hold much of this jungle.", "Гурубаши всё ещё держат большую часть этих джунглей."},
    {"The humidity will rust a good axe overnight.", "Влажность заржавит хороший топор за ночь."},
    {"The jungle has nearly swallowed these ancient troll ruins.", "Джунгли почти поглотили эти древние руины троллей."},
    {"Everything here seems determined to eat the living.", "Всё здесь, похоже, решило съесть живых."},
    {"The beasts of this jungle are magnificent, but dangerous.", "Звери этих джунглей великолепны, но опасны."},
    {"I'd love to examine the machinery down in Booty Bay.", "Я хотел бы осмотреть машины внизу в Пиратской Бухте."},
    {"Those old Gurubashi stones have seen plenty of blood.", "Те старые камни Гурубаши видели много крови."},
    {"The roads to Booty Bay are scarcely safer than the sea.", "Дороги в Пиратскую Бухту едва безопаснее моря."},
    {"These jungles demand a warrior's constant attention.", "Эти джунгли требуют постоянного внимания воина."},
    {"There's enough wildlife here to keep a hunter busy for years.", "Здесь достаточно дикой природы, чтобы занять охотника на годы."},
    {"The old troll cities have become part of the living forest.", "Старые города троллей стали частью живого леса."},
    {"The insects here are persistent, even with someone like me.", "Насекомые здесь настойчивы, даже с кем-то вроде меня."},
    {"The great cats of this jungle are patient and powerful hunters.", "Большие кошки этих джунглей — терпеливые и могущественные охотники."},
    {"The goblins have done remarkably well building a port in this jungle.", "Гоблины замечательно хорошо построили порт в этих джунглях."},
    {"The Gurubashi still remember when these jungles were theirs alone.", "Гурубаши всё ещё помнят, когда эти джунгли были только их."},
    {"Good to see another of Stormwind's folk.", "Приятно видеть ещё одного из народа Штормграда."},
    {"I remember fighting humans. Strange to meet one without drawing steel.", "Я помню, как сражался с людьми. Странно встретить одного, не обнажая сталь."},
    {"Humans have always been good trading partners.", "Люди всегда были хорошими торговыми партнёрами."},
    {"Humans build quickly, though they seldom consider what stood there before.", "Люди строят быстро, хотя редко задумываются, что стояло там раньше."},
    {"Looking at humans sometimes brings back unpleasant memories.", "Взгляд на людей иногда возвращает неприятные воспоминания."},
    {"Humans could learn much from the land if they listened.", "Люди могли бы многому научиться у земли, если бы слушали."},
    {"Human-sized furniture again, I suppose.", "Снова мебель человеческого размера, полагаю."},
    {"Humans always seem to be building another fortress.", "Люди, кажется, всегда строят ещё одну крепость."},
    {"Stormwind's people have endured more than most realize.", "Народ Штормграда вынес больше, чем большинство понимает."},
    {"Humans have courage. I have seen enough battles to know that.", "У людей есть храбрость. Я видел достаточно битв, чтобы знать это."},
    {"Humans make fine companions, once you get past the long legs.", "Люди — хорошие спутники, если не обращать внимания на длинные ноги."},
    {"The younger races have much to learn, yet humans learn quickly.", "Младшим расам многому предстоит научиться, но люди учатся быстро."},
    {"Once, I might have known a face like that in Lordaeron.", "Когда-то я мог знать такое лицо в Лордероне."},
    {"The humans' devotion to their homes is worthy of respect.", "Преданность людей своим домам достойна уважения."},
    {"Humans certainly have a talent for building things on a grand scale.", "У людей определённо талант строить вещи в большом масштабе."},
    {"Humans never seem short of soldiers or merchants.", "Людям, кажется, никогда не не хватает солдат или торговцев."},
    {"I'd trust a dwarven smith with my best blade.", "Я доверил бы дворфийскому кузнецу свой лучший клинок."},
    {"Dwarven warriors are harder to move than they look.", "Дворфийских воинов труднее сдвинуть, чем кажется."},
    {"Ho there! For Khaz Modan!", "Эй там! За Каз Модан!"},
    {"The dwarves possess a remarkable curiosity about the ancient world.", "Дворфы обладают замечательным любопытством к древнему миру."},
    {"Dwarves. Stubborn in life, and probably afterward.", "Дворфы. Упрямые в жизни и, вероятно, после."},
    {"The mountain folk have a great respect for their ancestors.", "Горный народ глубоко уважает своих предков."},
    {"A dwarf! Finally, someone who understands proper stonework.", "Дворф! Наконец-то кто-то, кто понимает настоящую каменную кладку."},
    {"Never underestimate a dwarf with an axe.", "Никогда не недооценивайте дворфа с топором."},
    {"The dwarves of Ironforge have stood beside us through much.", "Дворфы Стальгорна стояли рядом с нами во многом."},
    {"A dwarf rarely backs away from a challenge.", "Дворф редко отступает перед вызовом."},
    {"Good to see another child of the mountain.", "Приятно видеть ещё одного сына горы."},
    {"The dwarves search the earth for memories older than their own people.", "Дворфы ищут в земле воспоминания старше их собственного народа."},
    {"I imagine a dwarf's stubbornness survives even the grave.", "Представляю, упрямство дворфа переживает даже могилу."},
    {"The dwarves understand the strength of stone.", "Дворфы понимают силу камня."},
    {"Dwarven craftsmanship makes an excellent foundation for gnomish improvements.", "Дворфийское мастерство — отличная основа для гномских улучшений."},
    {"Dwarves and their thundersticks. Always making noise.", "Дворфы и их громовые палки. Всегда шумят."},
    {"A gnome's inventions can be worth their weight in gold.", "Изобретения гнома могут стоить своего веса в золоте."},
    {"I have seen what gnomish machines can do. Keep clear of the moving parts.", "Я видел, что могут гномские машины. Держитесь подальше от движущихся частей."},
    {"Ah, one of our little cousins from Gnomeregan.", "Ах, один из наших маленьких кузенов из Гномрегана."},
    {"Such small hands, yet capable of reshaping so much.", "Такие маленькие руки, но способны переделать так много."},
    {"I wonder whether gnomes ever tire of inventing things.", "Интересно, устают ли гномы когда-нибудь изобретать вещи."},
    {"The gnomes see possibilities where others see only stone and metal.", "Гномы видят возможности там, где другие видят только камень и металл."},
    {"Splendid! Perhaps they have news of Gnomeregan.", "Великолепно! Может, у них есть новости из Гномрегана."},
    {"Always watch what a gnome is carrying. Might explode.", "Всегда следите, что несёт гном. Может взорваться."},
    {"There's usually a clever solution wherever a gnome is involved.", "Обычно есть умное решение везде, где замешан гном."},
    {"Their size tells you little of what they are capable of.", "Их размер мало говорит о том, на что они способны."},
    {"Hope they've had better news from Gnomeregan.", "Надеюсь, у них были новости получше из Гномрегана."},
    {"The loss of Gnomeregan weighs heavily upon their people.", "Потеря Гномрегана тяжело лежит на их народе."},
    {"Gnomes approach catastrophe with an alarming amount of enthusiasm.", "Гномы подходят к катастрофе с тревожным количеством энтузиазма."},
    {"Such a small people carry a remarkable strength of spirit.", "Такой маленький народ несёт замечательную силу духа."},
    {"Another gnome! We should compare notes sometime.", "Ещё один гном! Нам стоит как-нибудь сравнить заметки."},
    {"Never know what a gnome might pull out of their pockets.", "Никогда не знаешь, что гном может вытащить из карманов."},
    {"The kaldorei remember things our histories have forgotten.", "Калдорай помнят вещи, которые наши истории забыли."},
    {"The kaldorei have not forgotten our battles in Ashenvale.", "Калдорай не забыли наши битвы в Ясеневом лесу."},
    {"Wouldn't mind hearing what those elves know of the ancient ruins.", "Не против услышать, что те эльфы знают о древних руинах."},
    {"Elune light your path, kin.", "Элуна осветит твой путь, родич."},
    {"Imagine living that long only to lose your immortality.", "Представьте жить так долго, только чтобы потерять бессмертие."},
    {"The night elves share our reverence for the living world.", "Ночные эльфы разделяют наше благоговение перед живым миром."},
    {"Imagine having thousands of years to perfect an invention.", "Представьте иметь тысячи лет, чтобы усовершенствовать изобретение."},
    {"The kaldorei and our people have a long, troubled history.", "У калдорай и нашего народа долгая, беспокойная история."},
    {"The night elves have guarded Kalimdor since before our kingdoms existed.", "Ночные эльфы охраняли Калимдор с тех пор, как наших королевств ещё не было."},
    {"The night elves are fierce defenders of their homeland.", "Ночные эльфы — свирепые защитники своей родины."},
    {"I wonder what those elves remember of the world's ancient mountains.", "Интересно, что те эльфы помнят о древних горах мира."},
    {"May the stars guide another of our people.", "Пусть звёзды ведут ещё одного из нашего народа."},
    {"The kaldorei must find the passing of time rather different now.", "Калдорай, должно быть, теперь находят течение времени довольно другим."},
    {"The kaldorei know the voices of the forest well.", "Калдорай хорошо знают голоса леса."},
    {"A kaldorei could spend centuries studying a single problem!", "Калдорай мог бы провести века, изучая одну проблему!"},
    {"Those night elves move through the woods without making a sound.", "Те ночные эльфы движутся по лесам, не издавая звука."},
    {"Not every orc serves the old Horde. Best remember that.", "Не каждый орк служит старой Орде. Лучше помнить это."},
    {"Strength and honor, brother.", "Сила и честь, брат."},
    {"An orc's strength is plain enough to see.", "Силу орка достаточно ясно видно."},
    {"The orcs must learn to respect the forests they now border.", "Орки должны научиться уважать леса, с которыми теперь граничат."},
    {"The orcs value honor. A useful quality in an ally.", "Орки ценят честь. Полезное качество в союзнике."},
    {"The orcs stood with us when the centaur threatened our people.", "Орки стояли с нами, когда кентавры угрожали нашему народу."},
    {"Orcish construction favors strength over precision, I've noticed.", "Оркское строительство предпочитает силу точности, я заметил."},
    {"The Darkspear owe Thrall and his orcs much.", "Тёмные Копья многим обязаны Траллу и его оркам."},
    {"The orcs of Durotar seem determined to build something lasting.", "Орки Дуротара, похоже, решительно настроены построить что-то прочное."},
    {"Lok'tar, friend. May your strength never fail you.", "Лок'тар, друг. Пусть твоя сила никогда тебя не подведёт."},
    {"Orcs make formidable opponents. Better to have one beside you.", "Орки — грозные противники. Лучше иметь одного рядом."},
    {"The orcs have broken old bonds, though their actions still matter.", "Орки разорвали старые узы, хотя их действия всё ещё важны."},
    {"Orcs have fought hard for the freedom they possess.", "Орки упорно сражались за свободу, которой обладают."},
    {"The friendship between our peoples was forged in difficult times.", "Дружба между нашими народами была выкована в трудные времена."},
    {"Orcish armor is surprisingly practical, if somewhat heavy.", "Оркская броня удивительно практична, хоть и несколько тяжела."},
    {"An orc's word is worth something among the Darkspear.", "Слово орка что-то значит среди Тёмных Копий."},
    {"It's strange to hear the voices of Lordaeron in the mouths of the dead.", "Странно слышать голоса Лордерона в устах мёртвых."},
    {"The Forsaken chose freedom. I can respect that.", "Отрекшиеся выбрали свободу. Я могу это уважать."},
    {"I'd rather not ask how a Forsaken takes their ale.", "Я предпочёл бы не спрашивать, как Отрекшийся пьёт свой эль."},
    {"The Forsaken have escaped the Scourge, but their suffering remains.", "Отрекшиеся сбежали от Плети, но их страдание остаётся."},
    {"Another free soul from Lordaeron. Good.", "Ещё одна свободная душа из Лордерона. Хорошо."},
    {"I still hope the Forsaken will find peace in their existence.", "Я всё ещё надеюсь, Отрекшиеся найдут покой в своём существовании."},
    {"I have several questions about Forsaken anatomy. Perhaps another time.", "У меня несколько вопросов об анатомии Отрекшихся. Может, в другой раз."},
    {"The Forsaken don't sleep much. Good folk to have on watch.", "Отрекшиеся мало спят. Хорошие люди для караула."},
    {"The Forsaken must remember a Lordaeron that many of us never knew.", "Отрекшиеся, должно быть, помнят Лордерон, которого многие из нас никогда не знали."},
    {"They broke the chains of the Scourge. That took strength.", "Они разорвали цепи Плети. Это потребовало силы."},
    {"Can't imagine what it takes to crawl out of your own grave.", "Не могу представить, что нужно, чтобы выползти из собственной могилы."},
    {"The Forsaken walk a path unlike any other people.", "Отрекшиеся идут путём, не похожим ни на один другой народ."},
    {"Another who escaped the Lich King's grasp. We endure.", "Ещё один, кто сбежал из хватки Короля-лича. Мы держимся."},
    {"The Forsaken have suffered a great separation from the natural world.", "Отрекшиеся пережили большое отделение от природного мира."},
    {"The Forsaken challenge nearly everything I know about living organisms.", "Отрекшиеся бросают вызов почти всему, что я знаю о живых организмах."},
    {"The Forsaken have their own ways of dealing with death.", "У Отрекшихся свои способы справляться со смертью."},
    {"The tauren are far more peaceful than their size suggests.", "Таурены гораздо миролюбивее, чем предполагает их размер."},
    {"The tauren are steadfast allies. Their word carries weight.", "Таурены — стойкие союзники. Их слово имеет вес."},
    {"Now there's someone who could carry a proper anvil.", "Вот кто мог бы нести настоящую наковальню."},
    {"The tauren understand the sacred balance of nature.", "Таурены понимают священное равновесие природы."},
    {"Remarkably patient creatures, considering what they could do with those horns.", "Замечательно терпеливые существа, учитывая, что они могли бы сделать теми рогами."},
    {"May the Earth Mother guide you, kin.", "Пусть Мать-Земля ведёт тебя, родич."},
    {"I should ask how they constructed the lifts at Thunder Bluff.", "Мне стоит спросить, как они построили подъёмники в Громовом Утёсе."},
    {"The tauren are good folk to stand beside when trouble comes.", "Таурены — хорошие люди, рядом с которыми стоять, когда приходят неприятности."},
    {"The tauren seem to carry themselves with remarkable dignity.", "Таурены, похоже, держатся с замечательным достоинством."},
    {"A tauren's friendship is not something to take lightly.", "Дружба таурена — не то, к чему стоит относиться легкомысленно."},
    {"A tauren could swing a mining pick all day without tiring.", "Таурен мог бы махать горной киркой весь день, не уставая."},
    {"The tauren remember traditions that reach deep into Kalimdor's past.", "Таурены помнят традиции, уходящие глубоко в прошлое Калимдора."},
    {"Such gentle manners for creatures of that size.", "Такие мягкие манеры для существ такого размера."},
    {"May the winds carry you safely, friend.", "Пусть ветры несут тебя безопасно, друг."},
    {"I wonder how much weight a tauren-sized chair must support.", "Интересно, какой вес должен выдерживать стул размера таурена."},
    {"Always good to have a tauren watching your back.", "Всегда хорошо иметь таурена, прикрывающего твою спину."},
    {"The Darkspear are not the same as the jungle tribes.", "Тёмные Копья — не то же самое, что племена джунглей."},
    {"The Darkspear have fought beside us since the islands.", "Тёмные Копья сражались рядом с нами с островов."},
    {"Trolls heal from wounds that would finish most folk.", "Тролли исцеляются от ран, которые прикончили бы большинство людей."},
    {"The Darkspear have chosen a different path from their ancient kin.", "Тёмные Копья выбрали иной путь, чем их древние родичи."},
    {"Trolls possess an interesting talent for refusing to die.", "Тролли обладают интересным талантом отказываться умирать."},
    {"The Darkspear carry traditions older than many kingdoms.", "Тёмные Копья несут традиции старше многих королевств."},
    {"Troll regeneration is quite extraordinary, medically speaking.", "Регенерация троллей довольно необычна, с медицинской точки зрения."},
    {"Good to see another of the Darkspear.", "Приятно видеть ещё одного из Тёмных Копий."},
    {"The Darkspear have traveled far from their old island home.", "Тёмные Копья путешествовали далеко от своего старого островного дома."},
    {"The Darkspear earned their place beside us.", "Тёмные Копья заслужили своё место рядом с нами."},
    {"Those trolls know more about jungle survival than most.", "Те тролли знают о выживании в джунглях больше большинства."},
    {"The Darkspear carry an ancient heritage into an uncertain future.", "Тёмные Копья несут древнее наследие в неопределённое будущее."},
    {"I envy the trolls' ability to repair themselves.", "Я завидую способности троллей чинить себя."},
    {"The Darkspear hold a deep connection to their ancestral spirits.", "Тёмные Копья держат глубокую связь со своими духами предков."},
    {"Their ability to recover from injury deserves serious study.", "Их способность восстанавливаться после травм заслуживает серьёзного изучения."},
    {"May the spirits watch over you, Darkspear.", "Пусть духи смотрят за тобой, Тёмное Копьё."},
    {"You have no talents to unlearn.", "У вас нет талантов, чтобы разучить."},
    {"Your talents have been reset.", "Ваши таланты сброшены."},
    {"You are too far away.", "Вы слишком далеко."},
    {"This NPC has nothing to say offline yet.", "Этому НИПу пока нечего сказать офлайн."},
    {"This NPC does not sell items.", "Этот НИП не продаёт предметы."},
    {"This vendor does not sell that item.", "Этот торговец не продаёт тот предмет."},
    {"That item is currently sold out.", "Тот предмет сейчас распродан."},
    {"Your reputation is too low to purchase this item.", "Ваша репутация слишком низка, чтобы купить этот предмет."},
    {"You do not have enough money.", "У вас недостаточно денег."},
    {"Your inventory is full.", "Ваш инвентарь полон."},
    {"There is nothing here for you now.", "Здесь сейчас для вас ничего нет."},
    {"You can't use that yet.", "Вы пока не можете это использовать."},
    {"You do not have a pet.", "У вас нет питомца."},
    {"You must be alive and near the trainer.", "Вы должны быть живы и рядом с тренером."},
    {"This NPC does not offer training.", "Этот НИП не предлагает обучение."},
    {"This trainer does not offer that ability.", "Этот тренер не предлагает ту способность."},
    {"You already know this ability.", "Вы уже знаете эту способность."},
    {"Training requirements not met.", "Требования обучения не выполнены."},
    {"Not enough money.", "Недостаточно денег."},
    {"Training data is incomplete.", "Данные обучения неполны."},
    {"Requires a prerequisite ability or rank.", "Требуется предварительная способность или ранг."},
    {"You are a ghost: reclaim your corpse to return to life.", "Вы призрак: верните свой труп, чтобы вернуться к жизни."},
    {"You can only duel your companions here.", "Здесь вы можете драться на дуэли только со своими спутниками."},
    {"You can't duel that.", "Вы не можете драться на дуэли с этим."},
    {"You are already in a duel.", "Вы уже в дуэли."},
    {"You can't duel while in combat.", "Вы не можете драться на дуэли в бою."},
    {"You are not dead.", "Вы не мертвы."},
    {"You are a ghost. Reclaim your corpse to return to life.", "Вы призрак. Верните свой труп, чтобы вернуться к жизни."},
    {"Companions: Select a general-purpose bag.", "Спутники: Выберите сумку общего назначения."},
    {"Companions: Remove items before equipping a smaller bag.", "Спутники: Уберите предметы, прежде чем надевать меньшую сумку."},
    {"Companions: No room to unequip that item.", "Спутники: Нет места, чтобы снять тот предмет."},
    {"Invalid companion repair target.", "Неверная цель ремонта спутника."},
    {"No equipped companion items need repair.", "Никакие надетые предметы спутников не нуждаются в ремонте."},
    {"You do not have enough money to repair companion equipment.", "У вас недостаточно денег, чтобы отремонтировать снаряжение спутников."},
    {"You can't enter while dead.", "Вы не можете войти, пока мертвы."},
    {"That place is not in this world pack.", "Того места нет в этом пакете мира."},
    {"You have died. Release your spirit, then reclaim your corpse.", "Вы умерли. Освободите дух, затем верните свой труп."},
    {"There are no instances to reset.", "Нет подземелий для сброса."},
    {"You can't take that off.", "Вы не можете это снять."},
    {"You cannot ride a mount indoors.", "Вы не можете ездить на маунте в помещении."},
    {"There is no flight path here.", "Здесь нет маршрута полёта."},
    {"The bank slot prices are missing: run the converter's text export again (safelocs.txt).", "Цены на банковские ячейки отсутствуют: запустите экспорт текста конвертера снова (safelocs.txt)."},
    {"Offline world ready", "Офлайн-мир готов"},
    {"The party acknowledges with a moon.", "Группа подтверждает луной."},
    {"Party commands: follow, assist, stay, retreat.", "Команды группы: следовать, помогать, стоять, отступать."},
    {"Unknown talent.", "Неизвестный талант."},
    {"You must spend more points in this tree first.", "Сначала вы должны потратить больше очков в этой ветке."},
    {"You need the talent it builds on first.", "Сначала вам нужен талант, на котором он строится."},
    {"You already have that rank.", "У вас уже есть этот ранг."},
    {"That is not one of your talents.", "Это не один из ваших талантов."},
    {"That creature is still alive.", "То существо ещё живо."},
    {"There is nothing left to loot.", "Больше нечего грабить."},
    {"You can't open that.", "Вы не можете это открыть."},
    {"Item is locked.", "Предмет заперт."},
    {"Item data is unavailable.", "Данные предмета недоступны."},
    {"Your race cannot use this item.", "Ваша раса не может использовать этот предмет."},
    {"Your class cannot use this item.", "Ваш класс не может использовать этот предмет."},
    {"This trainer teaches a different class.", "Этот тренер учит другому классу."},
    {"This Riding trainer cannot train your race.", "Этот тренер верховой езды не может тренировать вашу расу."},
    {"Only hunters can use this pet trainer.", "Только охотники могут использовать этого тренера питомцев."},
    {"You already have two primary professions.", "У вас уже есть две основные профессии."},
    {"Requires the previous profession rank.", "Требуется предыдущий ранг профессии."},
    {"Companions: no such class.", "Спутники: нет такого класса."},
    {"Companions: paladins are Alliance only.", "Спутники: паладины только Альянса."},
    {"Companions: shamans are Horde only.", "Спутники: шаманы только Орды."},
    {"Companions: hire them at an innkeeper (stand next to one).", "Спутники: нанимайте их у трактирщика (стойте рядом с одним)."},
    {"Companions: that contract is not available here.", "Спутники: тот контракт здесь недоступен."},
    {"Companions: your party is full (four companions). Dismiss one first: target it, .z remove.", "Спутники: ваша группа полна (четыре спутника). Сначала отпустите одного: нацельтесь на него, .z remove."},
    {"Companions: cannot make that companion.", "Спутники: нельзя создать того спутника."},
    {"Companions: no room in the world for another one.", "Спутники: нет места в мире для ещё одного."},
    {"Companions: race is determined by the settlement.", "Спутники: раса определяется поселением."},
    {"Companions: .z add <class> [tank|healer|mdps|rdps] [spec] [male|female]", "Спутники: .z add <class> [tank|healer|mdps|rdps] [spec] [male|female]"},
    {"Companions: target the companion to dismiss first.", "Спутники: сначала нацельтесь на спутника, которого отпустить."},
    {"Companions: none. Hire one at an innkeeper or with .z add <class> <role>.", "Спутники: нет. Наймите одного у трактирщика или с .z add <class> <role>."},
    {"Companions (.z): start, stop, pull, aoe, come, stay, comestay, move, follow, unfollow, pause [sec], unpause, set <role>, focusmark, ccmark, clear, toggle aoe, add <class> <role>, remove, who. Orders take a role or class: .z stay healer, .z come not tank. In a raid they reach the raid's allies too; .z lockouts lists your raid lockouts.", "Спутники (.z): start, stop, pull, aoe, come, stay, comestay, move, follow, unfollow, pause [sec], unpause, set <role>, focusmark, ccmark, clear, toggle aoe, add <class> <role>, remove, who. Приказы принимают роль или класс: .z stay healer, .z come not tank. В рейде они достигают и союзников рейда; .z lockouts перечисляет ваши рейдовые блокировки."},
    {"Raid lockouts are off (Settings > Realm).", "Рейдовые блокировки выключены (Настройки > Мир)."},
    {"No raid lockouts.", "Нет рейдовых блокировок."},
    {"Companions: single player has no other players to give them to.", "Спутники: у одиночного игрока нет других игроков, чтобы отдать их."},
    {"Companions: done.", "Спутники: готово."},
    {"Companions: you have none. Hire one at an innkeeper or with .z add <class> <role>.", "Спутники: у вас нет ни одного. Наймите одного у трактирщика или с .z add <class> <role>."},
    {"Companions: target the companion first, then .z set <tank|healer|mdps|rdps>.", "Спутники: сначала нацельтесь на спутника, затем .z set <tank|healer|mdps|rdps>."},
    {"Companions: roles are tank, healer, dps, mdps, rdps.", "Спутники: роли — tank, healer, dps, mdps, rdps."},
    {"Companions: target an enemy first (single player marks your target).", "Спутники: сначала нацельтесь на врага (одиночный игрок помечает вашу цель)."},
    {"Companions: marks cleared.", "Спутники: метки очищены."},
    {"Companions: focus cleared.", "Спутники: фокус очищен."},
    {"Companions: crowd control cleared.", "Спутники: контроль толпы очищен."},
    {"Companions: area spells on.", "Спутники: заклинания по площади включены."},
    {"Companions: area spells off.", "Спутники: заклинания по площади выключены."},
    {"Companions: area spells now.", "Спутники: заклинания по площади сейчас."},
    {"Companions: area spells are off (.z toggle aoe).", "Спутники: заклинания по площади выключены (.z toggle aoe)."},
    {"Companions: there is nothing for them to use here.", "Спутники: здесь нет ничего для них использовать."},
    {"Companions: fighting with you.", "Спутники: сражаются с вами."},
    {"Companions: stopping (they follow and only defend themselves; .z start to fight again).", "Спутники: останавливаются (они следуют и только защищаются; .z start, чтобы снова сражаться)."},
    {"Companions: target what to pull first.", "Спутники: сначала нацельтесь, что тянуть."},
    {"Companions: you have no tank to pull.", "Спутники: у вас нет танка тянуть."},
    {"Companions: coming to you (.z move or .z start lets them fight again).", "Спутники: идут к вам (.z move или .z start позволяет им снова сражаться)."},
    {"Companions: coming here, then staying.", "Спутники: идут сюда, затем остаются."},
    {"Companions: staying here.", "Спутники: остаются здесь."},
    {"Companions: following you again (and fighting with you).", "Спутники: снова следуют за вами (и сражаются с вами)."},
    {"Companions: paused (.z unpause).", "Спутники: на паузе (.z unpause)."},
    {"Companions: unpaused.", "Спутники: пауза снята."},
    {"Companions: none of them is that role / class.", "Спутники: ни один из них не та роль / класс."},
    {"Return me to life.", "Верните меня к жизни."},
    {"Let me browse your goods.", "Дайте мне посмотреть ваши товары."},
    {"Train me.", "Обучите меня."},
    {"I seek training.", "Я ищу обучение."},
    {"I wish to unlearn my talents.", "Я желаю разучить свои таланты."},
    {"I would like to check my deposit box.", "Я хотел бы проверить свой депозитный ящик."},
    {"Never mind.", "Неважно."},
    {"Make this inn your home.", "Сделайте этот трактир своим домом."},
    {"I'd like to hire a companion.", "Я хотел бы нанять спутника."},
    {"I want to dismiss a companion.", "Я хочу отпустить спутника."},
    {"Who travels with me?", "Кто путешествует со мной?"},
    {"< Back", "< Назад"},
    {"To protect us (tank).", "Чтобы защищать нас (tank)."},
    {"To heal us (healer).", "Чтобы лечить нас (healer)."},
    {"To fight up close (melee damage).", "Чтобы сражаться вблизи (урон в ближнем бою)."},
    {"To fight from range (ranged damage).", "Чтобы сражаться издалека (урон на расстоянии)."},
    {"Who would you like to take with you?", "Кого вы хотели бы взять с собой?"},
    {"Fine. Which of them goes?", "Хорошо. Кто из них уходит?"},
    {"Missing Text", "Отсутствующий текст"},
    {"I will follow you out of this cell.", "Я последую за вами из этой камеры."},
    {"Come with us, Tobias.", "Идите с нами, Тобиас."},
    {"Your bondage is at an end, Doom'rel. I challenge you!", "Ваше рабство подошло к концу, Дум'рел. Я бросаю вам вызов!"},
    {"Show me your real face, demon.", "Покажите мне своё настоящее лицо, демон."},
    {"Let Marshal Windsor know that I am ready.", "Дайте маршалу Виндзору знать, что я готов."},
    {"I am ready, as are my forces. Let us end this masquerade!", "Я готов, как и мои силы. Давайте покончим с этим маскарадом!"},
    {"Tell me more.", "Расскажите мне больше."},
    {"Vaelastrasz, no!!!", "Веластрас, нет!!!"},
    {"Let the games begin!", "Пусть начнутся игры!"},
    {"That's it! I'm tired of helping you out.  It's time we settled things on the battlefield!", "Хватит! Я устал помогать вам.  Пора уладить дела на поле боя!"},
    {"Will you blow up that door now?", "Вы взорвёте ту дверь сейчас?"},
    {"I am ready to begin.", "Я готов начать."},
    {"The Basics I", "Основы I"},
    {"The Basics II", "Основы II"},
    {"The Basics III", "Основы III"},
    {"The Basics IV", "Основы IV"},
    {"Hire a companion at an innkeeper.", "Наймите спутника у трактирщика."},
    {"Give your companions an order, then defeat 5 enemies with a companion at your side.", "Дайте своим спутникам приказ, затем победите 5 врагов со спутником рядом."},
    {"Mark an enemy for your companions (Focus it), then defeat 8 enemies with two companions at your side.", "Пометьте врага для своих спутников (сфокусируйтесь на нём), затем победите 8 врагов с двумя спутниками рядом."},
    {"Defeat 12 enemies with three companions at your side.", "Победите 12 врагов с тремя спутниками рядом."},
    {"Companion hired", "Спутник нанят"},
    {"Order given", "Приказ дан"},
    {"Enemies defeated with a companion", "Враги побеждены со спутником"},
    {"Enemy marked", "Враг помечен"},
    {"Enemies defeated with two companions", "Враги побеждены с двумя спутниками"},
    {"Enemies defeated with three companions", "Враги побеждены с тремя спутниками"},
    {"A companion does what you tell it. Give yours an order - Social > Allies, or .z come, .z stay, .z move - and then win a few fights together.", "Спутник делает то, что вы ему говорите. Дайте своему приказ - Социальное > Союзники, или .z come, .z stay, .z move - а затем выиграйте несколько боёв вместе."},
    {"Do that and I will trust you with a second one.", "Сделайте это, и я доверю вам второго."},
    {"With two at your back you must tell them what matters. Mark an enemy for them - Allies > Marks > Focus it, or .z focusmark - and they kill it first.", "С двумя за спиной вы должны говорить им, что важно. Пометьте врага для них - Союзники > Метки > Сфокусироваться, или .z focusmark - и они убьют его первым."},
    {"Mark one, then show me you can lead two.", "Пометьте одного, затем покажите мне, что можете вести двоих."},
    {"XP from kills", "Опыт за убийства"},
    {"Multiplies the experience for killing creatures", "Умножает опыт за убийство существ"},
    {"XP from quests", "Опыт за задания"},
    {"Multiplies the experience quests give", "Умножает опыт, который дают задания"},
    {"Item drops", "Выпадение предметов"},
    {"Multiplies ungrouped loot chances (kills, chests, pockets, gathering, quest drops); group shares unchanged while Loot groups is on", "Умножает добычу вне групп (убийства, сундуки, карманы, сбор, задания); доли групп те же, пока «Группы добычи» включены"},
    {"Money drops", "Выпадение денег"},
    {"Multiplies loot money (kills, chests, pickpocketing) and max-level quest gold; quest money rewards unchanged", "Умножает деньги добычи (убийства, сундуки, карманы) и золото заданий на макс. уровне; награды заданий те же"},
    {"Respawn time", "Время возрождения"},
    {"x0.5 = creatures come back twice as fast", "x0.5 = существа возвращаются вдвое быстрее"},
    {"Group XP", "Групповой опыт"},
    {"Companions share kill XP like a group; off: full solo XP", "Спутники делят опыт за убийства, как группа; выкл: полный соло-опыт"},
    {"Companion pets", "Питомцы спутников"},
    {"Hunters and warlocks keep a pet, shamans drop totems", "Охотники и чернокнижники держат питомца, шаманы ставят тотемы"},
    {"Auction house market", "Рынок аукционного дома"},
    {"Stocked auction houses that buy your fairly priced auctions", "Аукционные дома с товарами; они покупают ваши лоты по справедливой цене"},
    {"Market refresh", "Обновление рынка"},
    {"Hours of play between auction house restocks (and sales)", "Часов игры между пополнениями аукционного дома (и продажами лотов)"},
    {"Companion crowd control", "Контроль толпы спутников"},
    {"Companions sheep, shackle, banish or trap a second enemy", "Спутники превращают в овцу, сковывают, изгоняют или ловят второго врага"},
    {"Res. sickness", "Болезнь воскрешения"},
    {"Spirit healer resurrection weakens you (level 11+)", "Воскрешение целителем душ ослабляет вас (уровень 11+)"},
    {"Guards help", "Помощь стражников"},
    {"Guards attack hostile mobs that attack you", "Стражники атакуют враждебных мобов, которые атакуют вас"},
    {"Critters flee", "Зверьки убегают"},
    {"A hurt critter runs instead of standing there", "Испуганный зверёк убегает, а не стоит на месте"},
    {"Set bonuses", "Бонусы за комплект"},
    {"Wearing enough of an item set gives its bonus", "Достаточно предметов комплекта — и действует его бонус"},
    {"Loot groups", "Группы добычи"},
    {"One item of a loot group per kill; off: each rolls alone", "Один предмет из группы добычи за убийство; выкл: каждый разыгрывается отдельно"},
    {"XP exploring", "Опыт за исследование"},
    {"Multiplies the experience for discovering places", "Умножает опыт за открытие мест"},
    {"Rested XP", "Бонус отдыха"},
    {"How fast rest builds up (inns, capitals, logged out); x0 = none", "Как быстро накапливается отдых (трактиры, столицы, выход из игры); x0 = нет"},
    {"Molten Core runes", "Руны Огненных Недр"},
    {"Majordomo comes only once the seven runes are doused with Aqual Quintessence", "Мажордом приходит только после того, как семь рун погашены Водной квинтэссенцией"},
    {"Day length", "Длина дня"},
    {"Real hours one day and night take (24 = the real clock, like a realm)", "Сколько реальных часов длятся день и ночь (24 = реальное время, как в игровом мире)"},
    {"Raid lockouts", "Рейдовые блокировки"},
    {"Raid bosses stay dead until the raid resets (7 / 5 / 3 days)", "Рейдовые боссы остаются мёртвыми до сброса рейда (через 7, 5 или 3 дня)"},
    {"Holidays", "Праздники"},
    {"Winter Veil, Hallow's End, the Darkmoon Faire ... come and go by the console's date and time", "Зимний Покров, Тыквовин, Ярмарка Новолуния ... приходят и уходят по дате и времени консоли"},
    {"Party Management", "Управление отрядом"},
    {"Casual: heirlooms for new hires, repairs 1/4. Hardcore: ordinary gear for new hires, repairs 1/2.", "Лёгкое: реликвии новичкам, ремонт 1/4. Строгое: обычное снаряжение новичкам, ремонт 1/2."},
    {"Gear wears on death and in combat; repairs cost", "Снаряжение изнашивается при смерти и в бою; ремонт стоит денег"},
    {"Hardcore", "Строгое"},
    {"Casual", "Лёгкое"},
    {"Durability", "Прочность"},
    {"On", "Вкл"},
    {"Off", "Выкл"},
    {"warrior", "воин"},
    {"paladin", "паладин"},
    {"hunter", "охотник"},
    {"rogue", "разбойник"},
    {"priest", "жрец"},
    {"shaman", "шаман"},
    {"mage", "маг"},
    {"warlock", "чернокнижник"},
    {"druid", "друид"},
    {"protection", "защита"},
    {"arms", "оружие"},
    {"fury", "неистовство"},
    {"might", "мощь"},
    {"magic", "магия"},
    {"marksmanship", "стрельба"},
    {"beastmastery", "повелитель зверей"},
    {"combat", "бой"},
    {"holy", "свет"},
    {"shadow", "тьма"},
    {"enhancement", "совершенствование"},
    {"elemental", "стихии"},
    {"restoration", "исцеление"},
    {"fire", "огонь"},
    {"frost", "лёд"},
    {"arcane", "тайная магия"},
    {"destruction", "разрушение"},
    {"feral", "зверь"},
    {"balance", "баланс"},
    {"tank", "танк"},
    {"healer", "целитель"},
    {"mdps", "mdps"},
    {"rdps", "rdps"},
    {"paused", "на паузе"},
    {"coming, then staying", "идёт, затем остаётся"},
    {"following, not fighting", "следует, не сражаясь"},
    {"following and fighting", "следует и сражается"},
    {"staying", "остаётся"},
    {"falling back", "отступает"},
    {"Warriors", "Воины"},
    {"Paladins", "Паладины"},
    {"Hunters", "Охотники"},
    {"Rogues", "Разбойники"},
    {"Priests", "Жрецы"},
    {"Shamans", "Шаманы"},
    {"Mages", "Маги"},
    {"Warlocks", "Чернокнижники"},
    {"Druids", "Друиды"},
    {"Humans", "Люди"},
    {"Orcs", "Орки"},
    {"Dwarves", "Дворфы"},
    {"Night Elves", "Ночные эльфы"},
    {"the Undead", "Отрекшиеся"},
    {"Tauren", "Таурены"},
    {"Gnomes", "Гномы"},
    {"Trolls", "Тролли"},
    {"cloth", "ткань"},
    {"leather", "кожа"},
    {"mail", "кольчуга"},
    {"plate", "латы"},
    {"shields", "щиты"},
    {"Hated", "Ненависть"},
    {"Hostile", "Враждебность"},
    {"Unfriendly", "Неприязнь"},
    {"Neutral", "Нейтральность"},
    {"Friendly", "Дружелюбие"},
    {"Honored", "Уважение"},
    {"Revered", "Почтение"},
    {"Exalted", "Превознесение"},
    {"a new ability", "новая способность"},
    {"unnamed", "безымянный"},
    {"An instance", "Подземелье"},
    {"that", "то"},
    {"Requires a prerequisite ability or rank. ", "Требуется предварительная способность или ранг. "},
    {"Requires the previous profession rank. ", "Требуется предыдущий ранг профессии. "},
    {"You already have two primary professions. ", "У вас уже есть две основные профессии. "},
    {"Your reputation is not high enough to use that item.", "Ваша репутация недостаточно высока, чтобы использовать тот предмет."},
    {"Talk to me and choose a class and a role, or use Social > Allies > Hire while you stand near an innkeeper. The first one costs next to nothing.", "Поговорите со мной и выберите класс и роль или используйте Социальное > Союзники > Нанять, пока стоите рядом с трактирщиком. Первый стоит почти ничего."},
};
static const Pair kTemplateOffline[] = {
    {"Your pet has learned %s.", "Ваш питомец выучил %s."},
    {"Offline world: %s. Companions: Social > Allies, or .z commands (.z help).", "Офлайн-мир: %s. Спутники: Социальное > Союзники, или команды .z (.z help)."},
    {"Offline world: %s. Hire companions at an innkeeper, or with .z add <class> <role>.", "Офлайн-мир: %s. Нанимайте спутников у трактирщика или с .z add <class> <role>."},
    {"Companions: %s leaves your party.", "Спутники: %s покидает вашу группу."},
    {"Companions: you can lead %s for now. The Basics quests (innkeepers) let you lead more.", "Спутники: пока вы можете вести %s. Задания Основы (трактирщики) позволят вести больше."},
    {"Companions: a %s cannot be a %s.", "Спутники: %s не может быть %s."},
    {"Companions: a %s %s is not a %s.", "Спутники: %s %s не является %s."},
    {"Companions: the hiring fee is %s; you do not have enough.", "Спутники: плата за найм %s; у вас недостаточно."},
    {"Companions: %s the %s %s (%s) joins you for %s.", "Спутники: %s %s %s (%s) присоединяется к вам за %s."},
    {"Companions: '%s' is not a %s spec.", "Спутники: '%s' не является специализацией %s."},
    {"Focus: %s", "Фокус: %s"},
    {"Focus: (dead) %s", "Фокус: (мёртв) %s"},
    {"Crowd control: %s", "Контроль толпы: %s"},
    {"%s cannot be a %s (%s).", "%s не может быть %s (%s)."},
    {"%s is now your %s.", "%s теперь ваш %s."},
    {"Companions: focusing %s.", "Спутники: фокусируются на %s."},
    {"Companions: leaving alone %s.", "Спутники: оставляют %s в покое."},
    {"Companions: '%s' is not a role or a class.", "Спутники: '%s' не является ролью или классом."},
    {"Companions: attacking %s.", "Спутники: атакуют %s."},
    {"%s pulls %s; the others wait %s s.", "%s тянет %s; остальные ждут %s с."},
    {"Companions: paused for %s s.", "Спутники: на паузе на %s с."},
    {"Companions: unknown command '%s'. .z help lists them.", "Спутники: неизвестная команда '%s'. .z help перечисляет их."},
    {"Companions: %s found something better and gives you back your item.", "Спутники: %s нашёл что-то лучше и возвращает вам ваш предмет."},
    {"Companions: %s mailed you back an item it replaced (your bags are full).", "Спутники: %s отправил вам обратно предмет, который заменил (ваши сумки полны)."},
    {"Companions: %s is too low a level for %s.", "Спутники: %s слишком низкого уровня для %s."},
    {"Companions: %s has that slot locked, so %s stays in the bag.", "Спутники: у %s тот слот заблокирован, поэтому %s остаётся в сумке."},
    {"Companions: %s has AutoGear on and %s is no real upgrade.", "Спутники: у %s включён AutoGear, а %s не настоящее улучшение."},
    {"Companions: %s can't use %s.", "Спутники: %s не может использовать %s."},
    {"Companions: %s now wears %s.", "Спутники: %s теперь носит %s."},
    {"Companions: %s keeps %s in its bag.", "Спутники: %s держит %s в своей сумке."},
    {"You must be at least level %s to enter.", "Вы должны быть как минимум уровня %s, чтобы войти."},
    {"You have reached level %s!", "Вы достигли уровня %s!"},
    {"%s has been reset.", "%s сброшено."},
    {"Offline save failed (%s). The SD card may be full or removed.", "Офлайн-сохранение не удалось (%s). SD-карта может быть полной или извлечена."},
    {"You loot %s copper.", "Вы добываете %s меди."},
    {"Raid: %s allies join you for this raid (%s of %s). They leave when you leave.", "Рейд: %s союзников присоединяются к вам для этого рейда (%s из %s). Они уходят, когда уходите вы."},
    {"%s: %s boss dead, resets in %sd %sh", "%s: %s босс мёртв, сброс через %sд %sч"},
    {"%s: %s bosses dead, resets in %sd %sh", "%s: %s боссов мертво, сброс через %sд %sч"},
    {"Requires Exalted reputation with %s.", "Требуется репутация Превознесение с %s."},
    {"Requires character level %s.", "Требуется уровень персонажа %s."},
    {"Requires character level %s. ", "Требуется уровень персонажа %s. "},
    {"Requires profession skill %s. ", "Требуется навык профессии %s. "},
    {"Requires %s. ", "Требуется %s. "},
    {"Requires %s (%s). ", "Требуется %s (%s). "},
    {"Only %s can use that item (your class cannot).", "Только %s могут использовать тот предмет (ваш класс не может)."},
    {"Only %s can use that item (your race cannot).", "Только %s могут использовать тот предмет (ваша раса не может)."},
    {"You need %s %s to use that item.", "Вам нужно %s %s, чтобы использовать тот предмет."},
    {"Requires %s.", "Требуется %s."},
    {"Requires %s (%s).", "Требуется %s (%s)."},
    {"Your reputation with %s is not high enough to use that item.", "Ваша репутация с %s недостаточно высока, чтобы использовать тот предмет."},
    {"You have not learned to wear %s armor.", "Вы не научились носить броню %s."},
    {"You have not learned %s.", "Вы не выучили %s."},
    {"Requires %s reputation with %s.", "Требуется репутация %s с %s."},
    {"Yes, unlearn all my talents for %s gold.", "Да, разучите все мои таланты за %s золота."},
    {"Yes, unlearn all my talents for %s silver.", "Да, разучите все мои таланты за %s серебра."},
    {"Route: %s", "Маршрут: %s"},
    {"Greetings, %s.", "Приветствую, %s."},
    {"Looking for company on the road, %s? There are always adventurers here looking for work. Hire up to four; they follow you, fight at your side and answer to .z commands.", "Ищете компанию в дороге, %s? Здесь всегда есть авантюристы, ищущие работу. Наймите до четырёх; они следуют за вами, сражаются рядом и отвечают на команды .z."},
    {"A %s.", "%s."},
    {"To protect us (tank). - %s", "Чтобы защищать нас (tank). - %s"},
    {"To heal us (healer). - %s", "Чтобы лечить нас (healer). - %s"},
    {"To fight up close (melee damage). - %s", "Чтобы сражаться вблизи (урон в ближнем бою). - %s"},
    {"To fight from range (ranged damage). - %s", "Чтобы сражаться издалека (урон на расстоянии). - %s"},
    {"%s - level %s %s %s, %s: %s, %s%% health", "%s - уровень %s %s %s, %s: %s, %s%% здоровья"},
    {"%s - level %s %s, %s: %s, %s%% health", "%s - уровень %s %s, %s: %s, %s%% здоровья"},
    {"Party: %s of %s", "Группа: %s из %s"},
    {"Party: %s of %s; next hire %s", "Группа: %s из %s; следующий найм %s"},
    {"Party: %s of %s. %s: done - return to an innkeeper.", "Группа: %s из %s. %s: готово - вернитесь к трактирщику."},
    {"Party: %s of %s; next hire %s. %s: done - return to an innkeeper.", "Группа: %s из %s; следующий найм %s. %s: готово - вернитесь к трактирщику."},
    {"Party: %s of %s. The Basics: all done.", "Группа: %s из %s. Основы: всё готово."},
    {"Party: %s of %s; next hire %s. The Basics: all done.", "Группа: %s из %s; следующий найм %s. Основы: всё готово."},
    {"Party: %s of %s. Next: %s", "Группа: %s из %s. Следующее: %s"},
    {"Party: %s of %s; next hire %s. Next: %s", "Группа: %s из %s; следующий найм %s. Следующее: %s"},
    {"Party: %s of %s. %s: %s", "Группа: %s из %s. %s: %s"},
    {"Party: %s of %s; next hire %s. %s: %s", "Группа: %s из %s; следующий найм %s. %s: %s"},
    {"%s returns your item", "%s возвращает ваш предмет"},
    {"Adventurers looking for work pass through every inn, %s. Hire one and they will follow you, fight beside you and heal you.", "Авантюристы, ищущие работу, проходят через каждый трактир, %s. Наймите одного, и они будут следовать за вами, сражаться рядом и лечить вас."},
    {"One last lesson, %s: a full party. Lead three companions through twelve fights and the fourth seat is yours.", "Последний урок, %s: полная группа. Проведите трёх спутников через двенадцать боёв, и четвёртое место ваше."},
    {"Well, %s? How do your companions fare?", "Ну, %s? Как поживают ваши спутники?"},
    {"Well done, %s. You lead them well.", "Молодец, %s. Вы хорошо их ведёте."},
    {"Companion hired: %s/%s", "Спутник нанят: %s/%s"},
    {"Order given: %s/%s", "Приказ дан: %s/%s"},
    {"Enemies defeated with a companion: %s/%s", "Враги побеждены со спутником: %s/%s"},
    {"Enemy marked: %s/%s", "Враг помечен: %s/%s"},
    {"Enemies defeated with two companions: %s/%s", "Враги побеждены с двумя спутниками: %s/%s"},
    {"Enemies defeated with three companions: %s/%s", "Враги побеждены с тремя спутниками: %s/%s"},
    {"Party: %s of %s. %s: %s %s/%s", "Группа: %s из %s. %s: %s %s/%s"},
    {"Party: %s of %s; next hire %s. %s: %s %s/%s", "Группа: %s из %s; следующий найм %s. %s: %s %s/%s"},
    {"Party: %s of %s. %s: %s %s/%s, %s %s/%s", "Группа: %s из %s. %s: %s %s/%s, %s %s/%s"},
    {"Party: %s of %s; next hire %s. %s: %s %s/%s, %s %s/%s", "Группа: %s из %s; следующий найм %s. %s: %s %s/%s, %s %s/%s"},
};

bool isPlaceholder(const std::string& s, size_t i, size_t* len, int* pos = nullptr) {
    if (pos) *pos = 0;
    if (s[i] != '%' || i + 1 >= s.size()) return false;
    if (s[i + 1] == '%') { *len = 2; return true; }
    size_t j = i + 1;
    size_t digits = j;
    while (j < s.size() && s[j] >= '0' && s[j] <= '9') ++j;
    if (j > digits && j < s.size() && s[j] == '$') {   // positional %2$s (some locales reorder)
        int v = 0;
        for (size_t k = digits; k < j; ++k) { v = v * 10 + (s[k] - '0'); if (v > 16) return false; }
        if (v < 1 || v > 16) return false;
        if (pos) *pos = v;
        ++j;
    } else j = digits;
    while (j < s.size() && strchr("-+ #0123456789.", s[j])) ++j;
    if (j >= s.size() || !strchr("sdiufxX", s[j])) return false;
    *len = j - i + 1;
    return true;
}

// Match text against a %s template; on success captures holds the substituted pieces and
// *literal is how much of the key was literal text (the most literal match wins).
bool matchTemplate(const std::string& key, const std::string& text, std::vector<std::string>* captures,
                   size_t* literal) {
    captures->clear();
    *literal = 0;
    size_t kp = 0, tp = 0;
    bool anyCapture = false;
    while (kp < key.size()) {
        size_t plen = 0;
        if (isPlaceholder(key, kp, &plen) && key[kp + 1] != '%') {
            anyCapture = true;
            const size_t next = kp + plen;
            if (next >= key.size()) {   // trailing capture takes the rest (but not nothing)
                if (tp >= text.size()) return false;
                captures->push_back(text.substr(tp));
                tp = text.size();
                kp = next;
                break;
            }
            // the literal run after the capture, up to the next capture placeholder (%% is a
            // literal % in the run, e.g. "%s%% health" - stopping there would leave an empty run)
            std::string run;
            for (size_t runEnd = next; runEnd < key.size();) {
                size_t dummy = 0;
                if (isPlaceholder(key, runEnd, &dummy) && key[runEnd + 1] != '%') break;
                if (key[runEnd] == '%' && runEnd + 1 < key.size() && key[runEnd + 1] == '%') {
                    run += '%';
                    runEnd += 2;
                } else {
                    run += key[runEnd++];
                }
            }
            const size_t at = text.find(run, tp + 1);   // capture is never empty
            if (at == std::string::npos) return false;
            captures->push_back(text.substr(tp, at - tp));
            tp = at;
            kp = next;
            continue;
        }
        // literal character (%% is one literal %)
        const char kc = key[kp] == '%' ? '%' : key[kp];
        const size_t adv = key[kp] == '%' ? 2 : 1;
        if (tp >= text.size() || text[tp] != kc) return false;
        ++tp;
        kp += adv;
        ++*literal;
    }
    return anyCapture && tp == text.size() && *literal >= 4;
}

// Callers validate the translation against its key first (validTranslation), so every
// placeholder has its capture: positional ones pick theirs, sequential ones take the next.
std::string applyTemplate(const std::string& trans, const std::vector<std::string>& captures) {
    std::string out;
    size_t used = 0;
    for (size_t i = 0; i < trans.size();) {
        size_t plen = 0;
        int pos = 0;
        if (isPlaceholder(trans, i, &plen, &pos)) {
            if (trans[i + 1] == '%') { out += '%'; i += 2; continue; }
            const size_t at = pos ? (size_t)pos - 1 : used++;
            if (at < captures.size()) out += captures[at];
            i += plen;
            continue;
        }
        out += trans[i++];
    }
    return out;
}

// The loaded table's template entries, rebuilt whenever a table loads or clears.
std::vector<std::pair<std::string, std::string>> g_templates;
void rebuildTemplates() {
    g_templates.clear();
    for (const auto& kv : g_tr)
        if (kv.first.find('%') != std::string::npos) g_templates.push_back(kv);
}

std::string trLine(const std::string& en) {
    if (g_lang >= 2) {   // the loaded language table; lines it does not know stay English
        auto it = g_tr.find(en);
        if (it != g_tr.end()) return it->second;
        if (en.size() > 1024) return en;   // no template/prefix scan over a hostile-length line
        std::vector<std::string> caps, bestCaps;
        size_t lit = 0, bestLit = 0;
        auto fb = g_fallback.find(en);   // exact GlobalStrings matches only (no prefix guessing on these)
        if (fb != g_fallback.end()) return fb->second;
        // a known prefix ("You receive loot: ", "Your corpse: " ...) + the server's numbers / names
        const std::string* best = nullptr;
        const std::string* bestKey = nullptr;
        for (const auto& kv : g_templates)
            if (matchTemplate(kv.first, en, &caps, &lit) && lit > bestLit) {
                best = &kv.second; bestKey = &kv.first; bestLit = lit; bestCaps = caps;
            }
        if (best && !validTranslation(*bestKey, *best)) return en;   // dropped/extra placeholder: English, whole line
        if (best) {
            // a capture that is itself a known line (the login refusal reason, a class name) translates too
            for (std::string& c : bestCaps) {
                auto cap = g_tr.find(c);
                if (cap != g_tr.end()) c = cap->second;
            }
            return applyTemplate(*best, bestCaps);
        }
        const std::string* bestPre = nullptr;
        size_t bestPreLen = 0;
        for (const auto& kv : g_tr) {
            const std::string& k = kv.first;
            if (k.size() < 4 || k.size() <= bestPreLen || k[0] != en[0] || (k.back() != ' ' && k.back() != ':')) continue;
            if (en.compare(0, k.size(), k) == 0) { bestPre = &kv.second; bestPreLen = k.size(); }
        }
        if (bestPre) return *bestPre + en.substr(bestPreLen);
        for (size_t at = en.find(": "); at != std::string::npos; at = en.find(": ", at + 2)) {
            auto tail = g_tr.find(en.substr(at + 2));
            if (tail != g_tr.end()) return en.substr(0, at + 2) + tail->second;
        }
        return en;
    }
    // exact lookup over both arrays, hashed once (the offline dialogue alone is ~1200 lines)
    static const std::unordered_map<std::string, const char*> exactRu = [] {
        std::unordered_map<std::string, const char*> m;
        for (const Pair& p : kExact) m.emplace(p.en, p.ru);
        for (const Pair& p : kExactOffline) m.emplace(p.en, p.ru);
        return m;
    }();
    if (auto it = exactRu.find(en); it != exactRu.end())
        return validTranslation(en, it->second) ? std::string(it->second) : en;
    if (en.size() > 1024) return en;   // no template/prefix scan over a hostile-length line
    std::vector<std::string> caps, bestCaps;
    size_t lit = 0, bestLit = 0;
    const char* best = nullptr;
    const char* bestKey = nullptr;
    for (const Pair& p : kTemplate)
        if (matchTemplate(p.en, en, &caps, &lit) && lit > bestLit) {
            best = p.ru; bestKey = p.en; bestLit = lit; bestCaps = caps;
        }
    for (const Pair& p : kTemplateOffline)
        if (matchTemplate(p.en, en, &caps, &lit) && lit > bestLit) {
            best = p.ru; bestKey = p.en; bestLit = lit; bestCaps = caps;
        }
    if (best && !validTranslation(bestKey, best)) return en;
    if (best) {
        for (std::string& c : bestCaps)
            if (auto it = exactRu.find(c); it != exactRu.end()) c = it->second;
        return applyTemplate(best, bestCaps);
    }
    const Pair* bestPre = nullptr;
    size_t bestPreLen = 0;
    for (const Pair& p : kPrefix) {
        const size_t n = strlen(p.en);
        if (n > bestPreLen && en.compare(0, n, p.en) == 0) { bestPre = &p; bestPreLen = n; }
    }
    if (bestPre && validTranslation(bestPre->en, bestPre->ru)) return std::string(bestPre->ru) + en.substr(bestPreLen);
    for (size_t at = en.find(": "); at != std::string::npos; at = en.find(": ", at + 2)) {
        if (auto it = exactRu.find(en.substr(at + 2)); it != exactRu.end())
            return validTranslation(en.substr(at + 2), it->second) ? en.substr(0, at + 2) + it->second : en;
    }
    return en;
}
}  // namespace

std::string trText(const std::string& en) {
    if (!g_lang) return en;
    if (g_lang >= 2) {
        auto it = g_tr.find(en);
        if (it != g_tr.end()) return it->second;
    }
    if (en.find('\n') == std::string::npos) return trLine(en);
    // a multi-line notice (startup): each line on its own
    std::string out;
    size_t a = 0;
    while (a <= en.size()) {
        const size_t b = en.find('\n', a);
        const std::string line = en.substr(a, b == std::string::npos ? std::string::npos : b - a);
        if (!out.empty() || a) out += '\n';
        out += line.empty() ? line : trLine(line);
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

}  // namespace ui
