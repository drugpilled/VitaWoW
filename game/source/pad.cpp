#include "pad.hpp"
#include "buttons.hpp"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include "movement.hpp"
#include "../../common/save_paths.h"

extern "C" int compatEnterIsCircle(void);
namespace {
constexpr u32 kDpad[4] = {KEY_DUP, KEY_DRIGHT, KEY_DDOWN, KEY_DLEFT};
constexpr u32 kFace[4] = {KEY_X, KEY_A, KEY_B, KEY_Y};   // top, right, bottom, left
constexpr float kDirCut = 0.38f;                         // ~22.5 deg: a direction counts from this share of the push
}  // namespace

const char* padButtonGlyph(int b) {
    static const char* n[4] = {"Up", "Rt", "Dn", "Lt"};
    return b >= 0 && b < 4 ? n[b] : b < 8 ? btnSlotGlyph(b) : "?";
}

const char* padSetName(int set) {
    static std::string n[4];   // (made on use: the platform knows the system's enter button only after start-up)
    n[1] = btnName(Btn::ZL);
    n[2] = btnName(Btn::ZR);
    n[3] = btnText("{ZL}+{ZR}");
    return set >= 1 && set < 4 ? n[set].c_str() : "";
}

// ------------------------------------------------------------------ config file: "key value" lines

namespace {
// After a value, only blanks, a closing quote and a comment may follow: "1banana",
// "1.2.3", "1e" and "on banana" are not values as written, so the line is kept
// whole instead of the number being taken and the rest sealed away by a save.
bool trailingOk(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '"') ++p;
    return !*p || *p == '#' || *p == ';';
}
// A hand-edited number as written: a comma decimal ("1,2" in most of the game's
// languages), and an exponent past float range ("1e999") is a huge number to clamp,
// not a non-number to drop for the default. One past the small end ("1e-999") is
// still the nonzero number written - a switch stays on, a day length clamps to its
// shortest - not the zero strtof underflows to. Literal nan/inf stay non-values.
bool parseValue(const char* s, float& out, bool switchWord = true) {
    while (*s == ' ' || *s == '\t' || *s == '=' || *s == '"') ++s;
    std::string t(s);
    {   // a leading comma decimal (",5" / "-,5" = 0.5 in most of the game's languages)
        size_t i = 0;
        if (i < t.size() && (t[i] == '+' || t[i] == '-')) ++i;
        if (i + 1 < t.size() && t[i] == ',' && t[i + 1] >= '0' && t[i + 1] <= '9') t[i] = '.';
    }
    for (size_t i = 1; i + 1 < t.size(); ++i)
        if (t[i] == ',' && t[i - 1] >= '0' && t[i - 1] <= '9' && t[i + 1] >= '0' && t[i + 1] <= '9') { t[i] = '.'; break; }
    char* end = nullptr;
    errno = 0;
    const float v = strtof(t.c_str(), &end);
    if (end != t.c_str()) {
        if (!trailingOk(end)) return false;
        if (errno == ERANGE && v == 0.0f) { out = t[0] == '-' ? -1e-30f : 1e-30f; return true; }   // underflow: nonzero as written
        if (isfinite(v)) { out = v; return true; }
        if (errno == ERANGE) { out = v < 0 ? -1e30f : 1e30f; return true; }   // overflow: clamp like any past-range value
        return false;
    }
    if (!switchWord) return false;   // "language on" is not a choice: only a switch key takes a switch word
    std::string w;
    const char* q = s;
    for (; *q && *q != ' ' && *q != '\t' && *q != '\r' && *q != '\n' && *q != '#' && *q != ';' && *q != '"'; ++q)
        w += (char)tolower((unsigned char)*q);
    if (!trailingOk(q)) return false;
    if (w == "on" || w == "true" || w == "yes" || w == "y" || w == "t") { out = 1.0f; return true; }
    if (w == "off" || w == "false" || w == "no" || w == "n" || w == "f") { out = 0.0f; return true; }
    return false;
}
// The shortest decimal that reads back as the same float: a hand-edited 0.123456
// survives a save instead of being rounded to the two places the file used to keep.
std::string fmtFloat(float v) {
    char b[96];
    for (int prec = 1; prec <= 9; ++prec) {
        snprintf(b, sizeof b, "%.*g", prec, (double)v);
        if (strtof(b, nullptr) == v) break;
    }
    std::string out(b);
    if (out.find_first_of("eE") != std::string::npos) {
        // A settings file a player edits by hand says 0.00001, not 1e-05: expand the
        // scientific form when a plain decimal still reads back as the same float.
        for (int prec = 0; prec <= 15; ++prec) {
            snprintf(b, sizeof b, "%.*f", prec, (double)v);
            std::string plain(b);
            if (plain.find('.') != std::string::npos) {
                while (!plain.empty() && plain.back() == '0') plain.pop_back();
                if (!plain.empty() && plain.back() == '.') plain.pop_back();
            }
            if (strtof(plain.c_str(), nullptr) == v) return plain;
        }
    }
    return out;
}
}  // namespace
bool PadConfig::load(const char* path) {
    savepaths::recoverAtomicWrite(path);   // power died mid-write: the stepped-aside copy is the settings
    if (savepaths::pathIsDirectory(path)) return false;   // a folder is not an empty pad.txt: legacy/defaults, and no save seals it
    FILE* f = fopen(path, "r");
    if (!f) return false;
    preserved.clear();   // unknown keys and comments ride through a save instead of being wiped by it
    langFromFile = false;
    auto keepLine = [&](const std::string& l) {   // no size cap of its own: the reader caps what is parsed, drainTail keeps the rest
        preserved += l; if (l.empty() || l.back() != '\n') preserved += '\n';
    };
    // One "key value" a line, a bad line skipped: the old fscanf loop stopped at the first
    // line it could not read, so one hand-edited or torn line silently dropped every setting
    // below it (and the next save sealed the loss). nan/inf are not values either: %f read
    // them, and (int)nan is undefined.
    std::string line;
    savepaths::BoundedLineReader reader(f, 64 * 1024, 4096);
    // A hand-edited value past its range clamps to the nearest end, instead of being
    // dropped so the default silently takes its place (uiscale 2 read as 1.0, not 1.2).
    auto clampF = [](float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; };
    // An integer choice/stepper: a whole number past its range clamps, a fractional
    // one is no choice and is ignored (layout/l2r2 always were; the rest rounded) -
    // and its line is kept whole below, so a save does not seal the hand edit away
    // behind the default it fell back to.
    bool choiceInvalid = false;
    auto setI = [&](int& dst, float v, int lo, int hi) {
        if (v == floorf(v)) dst = (int)clampF(v, (float)lo, (float)hi);
        else choiceInvalid = true;
    };
    auto processLine = [&](std::string line, bool tail) {   // whole, past 255 chars too: a long note is preserved, not skipped
        const std::string rawLine(line);
        char* s = line.data();
        if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
            s += 3;   // a UTF-8 BOM (a Windows editor's save) is not part of the first key
        char key[32];
        // "key value" or "key=value", quoted or shouty, a switch word or a number:
        // a hand edit in any of those shapes reads the same
        int klen = 0;
        while (*s == ' ' || *s == '\t' || *s == '"') ++s;
        while (s[klen] && s[klen] != ' ' && s[klen] != '\t' && s[klen] != '=' && s[klen] != '"' && klen < 31) {
            key[klen] = (char)tolower((unsigned char)s[klen]);
            ++klen;
        }
        key[klen] = 0;
        if (!klen) {   // a comment (or a torn line): kept verbatim
            const char* q = s;
            while (*q == ' ' || *q == '\t') ++q;
            if (*q && *q != '\r' && *q != '\n') keepLine(rawLine);
            return;
        }
        float v = 0;
        static const char* const kSwitchKeys[] = {
            "face", "camfollow", "toggle", "companionclassicons", "companionkeys", "l3r3keys", "npcnames",
            "bigwindows", "spellranks", "compass", "compassquest", "minimap", "tapportrait", "tapclear",
            "invert", "tracker", "doodads", "stats", "bigtext", "darkmode", "dimhud", "bubbles", "screenchat",
            "autotabs", "perflog", "fourthcore", "gpuearly", "vsync", "autodetail", "fadein", "staticbatch",
            "pvs", "interiors", "skymodels", "daylight", "weather", "glare", "godrays", "zonefog"};
        bool switchKey = false;
        for (const char* k : kSwitchKeys) switchKey = switchKey || !strcmp(key, k);
        if (!parseValue(s + klen, v, switchKey)) { keepLine(rawLine); return; }   // unreadable (or a switch word on a number/choice): kept, not sealed away
        bool known = true;
        choiceInvalid = false;
        // The test keys (dbgbldg / weathertest / skymodels / skyhour) are hand-written
        // only: the game never adds them to pad.txt, but a line the player wrote is
        // preserved verbatim through a save like an unknown key, so changing an
        // unrelated setting does not silently end their test at the next start.
        const bool testKey = !strcmp(key, "dbgbldg") || !strcmp(key, "weathertest") ||
                             !strcmp(key, "skymodels") || !strcmp(key, "skyhour");
        if (!strcmp(key, "scheme")) { int sc = scheme == PadScheme::Old3DS ? 1 : 0; setI(sc, v, 0, 1); scheme = sc ? PadScheme::Old3DS : PadScheme::New3DS; }
        else if (!strcmp(key, "dead")) stickDead = clampF(v, 0.02f, 0.4f);
        else if (!strcmp(key, "run")) runThreshold = clampF(v, 0.1f, 1.0f);
        else if (!strcmp(key, "back")) backThreshold = clampF(v, 0.1f, 1.0f);
        else if (!strcmp(key, "face")) faceMovement = v != 0;
        else if (!strcmp(key, "camfollow")) cameraFollow = v != 0;   // WoWVita (#339): missing key (old files) stays off
        else if (!strcmp(key, "toggle")) toggleModifiers = v != 0;
        else if (!strcmp(key, "l2r2")) { if (v >= 0 && v <= 2 && v == floorf(v)) l2r2 = (int)v; else choiceInvalid = true; }   // WoWVita: a choice, not a range: fractional/out of range is no choice, kept whole, not clamped to another source
        else if (!strcmp(key, "companionclassicons")) companionClassIcons = v != 0;
        else if (!strcmp(key, "companionkeys")) companionKeys = v != 0;   // WoWVita (#267): L2 / R2 key section (old key, same meaning)
        else if (!strcmp(key, "l3r3keys")) l3r3Keys = v != 0;             // WoWVita (#267): L3 / R3 key section; missing key (old files) stays off
        else if (!strcmp(key, "npcnames")) npcNames = v != 0;             // WoWVita: missing key (old files) keeps names shown
        // (the old 'l2r2names' key is ignored: that option was removed, old files still load)
        else if (!strcmp(key, "bigwindows")) enlargedWindows = v != 0;   // WoWVita (#184): missing key (old files) stays off
        else if (!strcmp(key, "spellranks")) spellAllRanks = v != 0;      // WoWVita (#175): missing key keeps all ranks
        else if (!strcmp(key, "baropacity")) setI(barOpacity, v, 25, 100);   // WoWVita
        else if (!strcmp(key, "layout")) { if (v >= -1 && v <= 3 && v == floorf(v)) layout = (int)v; else choiceInvalid = true; }   // WoWVita: -1 is the platform default; fractional/out of range is no choice, kept whole
        else if (!strcmp(key, "uiscale")) uiScale = clampF(v, 0.59f, 1.21f);   // WoWVita
        else if (!strcmp(key, "compass")) compass = v != 0;
        else if (!strcmp(key, "compassquest")) compassQuest = v != 0;
        else if (!strcmp(key, "minimap")) minimap = v != 0;   // WoWVita
        else if (!strcmp(key, "minizoom")) minimapZoom = clampF(v, 0.5f, 3.0f);   // WoWVita: missing key (old files) stays 1
        else if (!strcmp(key, "tapportrait")) tapPortrait = v != 0;   // WoWVita
        else if (!strcmp(key, "tapclear")) tapClear = v != 0;
        else if (!strcmp(key, "touchscale")) touchScale = clampF(v, 0.79f, 1.31f);
        else if (!strcmp(key, "invert")) invertY = v != 0;
        else if (!strcmp(key, "camspeed")) camSpeed = clampF(v, 0.3f, 6.0f);
        else if (!strcmp(key, "tracker")) questTracker = v != 0;
        else if (!strcmp(key, "language")) { setI(lang, v, 0, 5); if (!choiceInvalid) langFromFile = true; }   // 7.15: 0 en, 1 ru, 2 es, 3 de, 4 fr, 5 ptBR; fractional ignored, past range clamps
        else if (!strcmp(key, "dist")) setI(drawDist, v, 0, 3);
        else if (!strcmp(key, "horizon")) setI(horizon, v, 0, 2);
        else if (!strcmp(key, "crowd")) setI(crowd, v, 0, 3);
        else if (!strcmp(key, "topmode")) setI(topMode, v, 0, 2);
        else if (!strcmp(key, "fsr")) setI(fsr, v, 0, 4);   // 7.27: off / sharp / 320 / 240 / 200
        else if (!strcmp(key, "doodads")) doodads = v != 0;
        else if (!strcmp(key, "stats")) showStats = v != 0;
        else if (!strcmp(key, "effects")) setI(effects, v, 0, 2);   // "nan" in a hand-edited file must not propagate
        else if (!strcmp(key, "bigtext")) bigText = v != 0;
        else if (!strcmp(key, "darkmode")) darkMode = v != 0;   // WoWVita: missing key (old files) stays classic gold
        else if (!strcmp(key, "dimhud")) dimHud = v != 0;
        else if (!strcmp(key, "bubbles")) chatBubbles = v != 0;
        else if (!strcmp(key, "screenchat")) screenChat = v != 0;   // WoWVita: missing key (old files) stays off
        else if (!strcmp(key, "autotabs")) autoTabs = v != 0;
        else if (!strcmp(key, "music")) setI(musicVol, v, 0, 10);
        else if (!strcmp(key, "sfx")) setI(sfxVol, v, 0, 10);
        else if (!strcmp(key, "ambience")) setI(ambVol, v, 0, 10);
        else if (!strcmp(key, "ground")) setI(groundCast, v, 0, 1);
        else if (!strcmp(key, "perflog")) perfLog = v != 0;
        else if (!strcmp(key, "fourthcore")) fourthCore = v != 0;   // WoWVita: missing key (old files) stays off
        else if (!strcmp(key, "gpuearly")) gpuKick = v != 0;   // (6.7: a new key - 'gpukick' files start with it off)
        else if (!strcmp(key, "vsync")) vsync = v != 0;
        else if (!strcmp(key, "pace")) setI(pace, v, 0, 2);
        else if (!strcmp(key, "autodetail")) autoDetail = v != 0;
        else if (!strcmp(key, "fadein")) fadeIn = v != 0;
        else if (!strcmp(key, "staticbatch")) staticBatch = v != 0;
        else if (!strcmp(key, "lodpx")) lodPixels = clampF(v, 0.25f, 16.0f);
        else if (!strcmp(key, "doodadrange")) doodadRange = clampF(v, 10.0f, 120.0f);   // 6.51
        else if (!strcmp(key, "doodadwide")) doodadWide = clampF(v, 0.3f, 1.5f);
        else if (!strcmp(key, "ghostfog")) ghostFog = clampF(v, 0.25f, 1.0f);   // 6.80
        else if (!strcmp(key, "pvs")) pvs = v != 0;   // 6.54
        else if (!strcmp(key, "interiors")) interiorFar = v != 0;   // 6.56d
        else if (!strcmp(key, "dbgbldg")) setI(dbgBldg, v, 0, 4);   // 6.57e (a test key: preserved verbatim, above)
        else if (!strcmp(key, "weathertest")) weatherTest = v < 0 ? -1.0f : clampF(v, 0.0f, 3.99f);   // WoWVita (a test key): -1 is its off sentinel, not weather type 0
        else if (!strcmp(key, "skymodels")) skyModels = v != 0;   // a switch like the rest: any nonzero is on (a test key)
        else if (!strcmp(key, "skyhour")) skyHour = v < 0 ? -1.0f : clampF(v, 0.0f, 23.99f);   // 6.60 (a test key): -1 is its off sentinel, not midnight
        else if (!strcmp(key, "daylight")) dayLight = v != 0;                      // WoWVita
        else if (!strcmp(key, "dayown")) dayOwn = v <= 0.0f ? 0.0f : clampF(v, 0.25f, 24.0f);   // 0 = the realm's day                  // WoWVita
        else if (!strcmp(key, "weather")) weather = v != 0;                         // WoWVita
        else if (!strcmp(key, "glare")) glare = v != 0;                             // WoWVita
        else if (!strcmp(key, "godrays")) godRays = v != 0;                         // WoWVita
        else if (!strcmp(key, "shadows")) setI(shadows, v, 0, 3);   // WoWVita
        else if (!strcmp(key, "grass")) setI(grass, v, 0, 3);       // WoWVita
        else if (!strcmp(key, "grassdist")) setI(grassDist, v, 0, 3);   // WoWVita
        else if (!strcmp(key, "zonefog")) zoneFog = v != 0;     // WoWVita
        else if (!strcmp(key, "hlod")) { if (v == floorf(v)) hlod = v <= 0 ? 0 : (int)clampF(v, 80.0f, 600.0f); else choiceInvalid = true; }   // 6.57
        else if (!strcmp(key, "hlodon")) setI(hlodOn, v, 80, 600);
        else known = false;
        if (tail && known && !choiceInvalid && !testKey) keepLine("# " + rawLine);   // past the cap it never applied; commented, a save cannot make it live over the settings above it (a test key is the exception: hand-written only, it rides through verbatim below like anywhere else)
        else if (!known || choiceInvalid || testKey) keepLine(rawLine);   // unknown / no-choice / test line: written back as-is
        else {   // a known key's trailing comment survives too, as its own line
            for (const char* q = s + klen; *q; ++q)
                if (*q == '#' || *q == ';') { keepLine(std::string(q)); break; }
        }
    };
    while (reader.nextLine(line)) processLine(line, false);
    {
        // Past the caps: notes and unknown lines ride through whole, but a valid
        // known-key line there was never read - preserved verbatim after the
        // generated settings, the next load would read it and it would override
        // what the player set in game. It is kept as a comment instead (above),
        // and the values it would have set are rolled back: the cap still bounds
        // what is read, exactly as the realm conf has it.
        std::string tailText = reader.byteCapped() ? line : std::string();
        tailText += reader.drainTail();
        if (!tailText.empty()) {
            const PadConfig before = *this;
            for (size_t at = 0; at < tailText.size();) {
                const size_t e = tailText.find('\n', at);
                const size_t n = e == std::string::npos ? tailText.size() - at : e - at + 1;
                processLine(tailText.substr(at, n), true);
                at += n;
            }
            std::string kept = preserved;
            *this = before;
            preserved = kept;
        }
    }
#if defined(W3D_COMPAT)
    scheme = PadScheme::New3DS;
    l2r2 = 2;
    layout = 3;
    topMode = 0;   // 3DS-only display modes: a carried/hand-edited value is normalised away on the Vita,
    fsr = 0;       // like the scheme above, instead of riding through every save as a live-looking setting
    vsync = false;
#endif
    fclose(f);
    return true;
}

std::string PadConfig::text() const {
    char b[2048];
    int n = snprintf(b, sizeof b, "scheme %d\ndead %s\nrun %s\nback %s\nface %d\ntoggle %d\ninvert %d\ncamspeed %s\ntracker %d\n",
            scheme == PadScheme::Old3DS ? 1 : 0, fmtFloat(stickDead).c_str(), fmtFloat(runThreshold).c_str(), fmtFloat(backThreshold).c_str(), faceMovement ? 1 : 0,
            toggleModifiers ? 1 : 0, invertY ? 1 : 0, fmtFloat(camSpeed).c_str(), questTracker ? 1 : 0);
    n += snprintf(b + n, sizeof b - (size_t)n, "language %d\ndist %d\ncrowd %d\ndoodads %d\nbigtext %d\ndimhud %d\nautotabs %d\nbubbles %d\n", lang, drawDist, crowd, doodads ? 1 : 0,
            bigText ? 1 : 0, dimHud ? 1 : 0, autoTabs ? 1 : 0, chatBubbles ? 1 : 0);
    n += snprintf(b + n, sizeof b - (size_t)n, "music %d\nsfx %d\nambience %d\ntopmode %d\nfsr %d\neffects %d\nstats %d\nground %d\nperflog %d\ngpuearly %d\nvsync %d\nfadein %d\nhorizon %d\nstaticbatch %d\nlodpx %s\ndoodadrange %s\ndoodadwide %s\npvs %d\ninteriors %d\nhlod %d\n", musicVol, sfxVol,
            ambVol, topMode, fsr, effects, showStats ? 1 : 0, groundCast, perfLog ? 1 : 0, gpuKick ? 1 : 0, vsync ? 1 : 0, fadeIn ? 1 : 0, horizon,
            staticBatch ? 1 : 0, fmtFloat(lodPixels).c_str(), fmtFloat(doodadRange).c_str(), fmtFloat(doodadWide).c_str(), pvs ? 1 : 0, interiorFar ? 1 : 0, hlod);
    if (n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "grass %d\ngrassdist %d\n", grass, grassDist);   // WoWVita
    if (n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "pace %d\nautodetail %d\nghostfog %s\n", pace, autoDetail ? 1 : 0, fmtFloat(ghostFog).c_str());   // 6.71
    if (n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "l2r2 %d\nuiscale %s\ntouchscale %s\nminimap %d\ndaylight %d\nzonefog %d\nshadows %d\nweather %d\nglare %d\ngodrays %d\ndayown %s\n", l2r2, fmtFloat(uiScale).c_str(), fmtFloat(touchScale).c_str(), minimap ? 1 : 0,
                                             dayLight ? 1 : 0, zoneFog ? 1 : 0, shadows, weather ? 1 : 0, glare ? 1 : 0, godRays ? 1 : 0, fmtFloat(dayOwn).c_str());   // WoWVita
    if (n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "companionclassicons %d\ncompanionkeys %d\nl3r3keys %d\nbaropacity %d\ntapportrait %d\ntapclear %d\n", companionClassIcons ? 1 : 0, companionKeys ? 1 : 0, l3r3Keys ? 1 : 0, barOpacity, tapPortrait ? 1 : 0, tapClear ? 1 : 0);
    if (n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "compass %d\ncompassquest %d\nminizoom %s\nhlodon %d\n", compass ? 1 : 0, compassQuest ? 1 : 0, fmtFloat(minimapZoom).c_str(), hlodOn);
    if (n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "fourthcore %d\nscreenchat %d\n", fourthCore ? 1 : 0, screenChat ? 1 : 0);   // WoWVita
    if (n < (int)sizeof b) n += snprintf(b + n, sizeof b - (size_t)n, "npcnames %d\nspellranks %d\nbigwindows %d\ncamfollow %d\ndarkmode %d\n", npcNames ? 1 : 0, spellAllRanks ? 1 : 0, enlargedWindows ? 1 : 0, cameraFollow ? 1 : 0, darkMode ? 1 : 0);   // WoWVita
    if (n < (int)sizeof b && layout >= 0) n += snprintf(b + n, sizeof b - (size_t)n, "layout %d\n", layout);
    std::string out(b, (size_t)std::max(0, std::min(n, (int)sizeof b - 1)));
    out += preserved;
    return out;
}

bool PadConfig::save(const char* path) const {
    return savepaths::writeFileAtomic(path, text());   // checked; never truncates the old pad.txt
}

float CameraFollow::update(float camYaw, float charYaw, float dt, bool manualTurn, bool snap) {
    if (snap) { overrideSec = 0; return charYaw; }
    if (manualTurn) { overrideSec = 2.0f; return camYaw; }   // the player is orbiting by hand: don't fight them
    if (overrideSec > 0) { overrideSec -= dt; return camYaw; }
    const float d = remainderf(charYaw - camYaw, 6.2831853f);   // shortest way round, no full-spin catch-up
    if (fabsf(d) < 0.001f) return charYaw;
    // Exponential ease (frame-rate independent), capped so a 180-degree turn swings round instead of snapping.
    const float step = d * (1.0f - expf(-7.0f * dt));
    const float cap = 6.0f * dt;
    return camYaw + std::clamp(step, -cap, cap);
}

// ------------------------------------------------------------------ schemes
// SELECT (both schemes, UI stage 3): held + D-pad left/right turns the touch screen's tabs; a tap with
// nothing else pressed with it is the target menu, on release. Any other button pressed while SELECT is
// held (D-pad up/down, a face button, START, a shoulder) is part of the chord: it does nothing of its
// own (update strips it) and the release opens no menu. A button already held when SELECT goes down
// counts too, so pressing D-pad first and then SELECT is still a chord, not a tap.
constexpr u32 kSelectChord = KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT | KEY_X | KEY_A | KEY_B | KEY_Y |
                             KEY_START | KEY_L | KEY_R | KEY_ZL | KEY_ZR;
void Pad::selectKeys(const PadInput& in, PadOut& o) {
    const bool start = (in.down & KEY_START) || (in.held & KEY_START);   // START beats SELECT: the menu only, no tab turn or target menu rides along
    if (in.down & KEY_SELECT) { selectCombo_ = (in.held & kSelectChord) != 0; selectSeenDown_ = true; }
    if (start && ((in.held & KEY_SELECT) || (in.down & KEY_SELECT) || (in.up & KEY_SELECT))) selectCombo_ = true;
    if ((in.held & KEY_SELECT) && !start) {
        if (in.down & kSelectChord) selectCombo_ = true;
        if (in.down & KEY_DLEFT) { o.tabDelta = -1; selectCombo_ = true; }
        if (in.down & KEY_DRIGHT) { o.tabDelta = 1; selectCombo_ = true; }
    }
    if ((in.up & KEY_SELECT) && (in.down & kSelectChord)) selectCombo_ = true;   // let go as another button lands: still a chord
    // WoWVita: a tap of SELECT (no D-pad with it) opens / closes the target's menu (Triangle's old job)
    if ((in.up & KEY_SELECT) && selectSeenDown_ && !selectCombo_ && !start) o.context = true;
    if (in.up & KEY_SELECT) selectSeenDown_ = false;
    // Stage 5.31: a tap no longer switches to the free camera (it went on by accident, the user asked for it gone).
    o.freeCamera = false;
}

// WoWVita: the game's A / B are places (3DS: A right, B bottom). The Vita maps its enter button to A - Cross, at the bottom -
// so with Cross as enter the two are swapped back here: Circle (right) works as the 3DS's A (cancel), Cross (bottom) as its
// B (jump). Menus outside the pad (login, windows) keep Cross as enter.
u32 padPlaces(u32 k) {
    if (compatEnterIsCircle()) return k;
    const u32 a = k & KEY_A, b = k & KEY_B;
    return (k & ~(u32)(KEY_A | KEY_B)) | (a ? KEY_B : 0) | (b ? KEY_A : 0);
}

void Pad::suppressHeld(u32 rawKeys) {
    deadHeld_ |= padPlaces(rawKeys);
    // A held Triangle/Square made dead here must not fire on the way out: xArmed_
    // read the stripped held state as a release and cycled the target when a bind
    // or the wardrobe ended under a held Triangle.
    if (rawKeys & KEY_X) { xArmed_ = false; xHeldMs_ = 0; }
    if (rawKeys & KEY_Y) { sqArmed_ = false; sqHeldMs_ = 0; }
}

PadOut Pad::update(const PadInput& in0, const PadConfig& cfg, bool inCombat, float camYaw, float dt) {
    PadInput in = in0;
    in.down = padPlaces(in.down);
    in.held = padPlaces(in.held);
    in.up = padPlaces(in.up);
    // Held through a notice / navigation / an armed bind: invisible until pressed
    // again (a fresh press clears its own bit first, so it acts normally).
    deadHeld_ &= ~in.down;
    in.down &= ~deadHeld_;
    in.held &= ~deadHeld_;
    in.up &= ~deadHeld_;
    // START+anything is START's alone - not only on the frame START lands: a button
    // pressed while START is held, or held into it, stays dead until it is let go,
    // even if START is released first. (START held through a notice is deadHeld_
    // above and suppresses nothing: it never opened the menu.)
    if (in.held & KEY_START) startSuppress_ |= in.held & ~(u32)KEY_START;
    in.down &= ~startSuppress_;
    in.held &= ~startSuppress_;
    in.up &= ~startSuppress_;
    startSuppress_ &= in0.held ? padPlaces(in0.held) : 0;
    PadInput i = in;
    // A mode switch (Hold/Toggle, scheme, L2/R2 source, rear sections on/off) starts from no
    // section: a toggled-on set from the old mode must not survive into the new one and
    // reappear when the setting is flipped back.
    const int modeSig = (cfg.toggleModifiers ? 1 : 0) | (cfg.scheme == PadScheme::Old3DS ? 2 : 0) |
                        (cfg.l2r2 << 2) | (cfg.companionKeys ? 16 : 0) | (cfg.l3r3Keys ? 32 : 0);
    if (modeSig_ >= 0 && modeSig != modeSig_) {
        toggled_ = 0; rearToggled_ = 0; selectRear_ = false; ascendSuppress_ = false; sectionSeq_[1] = sectionSeq_[2] = sectionSeq_[3] = 0;
        // A quadrant already touched when its section is enabled (or the mode/source
        // changes under it) is a grip that predates the setting: dead until let go,
        // not a fresh press that forms/toggles a section the moment it is switched on.
        rearSuppress_ = in.rear & 15;
        rearPrev_ = rearRawPrev_ = in.rear & 15;
        xArmed_ = false; sqHeldMs_ = 0; sqDone_ = false; sqArmed_ = false; autoRun_ = false;
        deadHeld_ |= in.held & ~in.down;   // a shoulder held across the switch forms no set in the new mode
        in.held &= ~deadHeld_;
        i = in;
    }
    modeSig_ = modeSig;
    PadOut tabs;
    selectKeys(in, tabs);
    const bool rearOnCfg = cfg.scheme != PadScheme::Old3DS && cfg.l2r2 != 1 && (cfg.companionKeys || cfg.l3r3Keys);
    if (rearOnCfg && in.rear && (in.held & KEY_SELECT || in.down & KEY_SELECT)) selectRear_ = true;
    if (rearOnCfg && in.rear && (in.up & KEY_SELECT)) selectRear_ = true;
    if (selectRear_) tabs.context = false;   // SELECT with a rear section is that section's chord, no target menu,
                                             // even if the rear touch let go before SELECT did
    if (in.up & KEY_SELECT) selectRear_ = false;
    if (in.held & KEY_SELECT) {   // the chord buttons belong to SELECT: none of them acts on its own (START excepted: it beats SELECT)
        selectSuppress_ |= in.held & kSelectChord & ~(u32)KEY_START;
        xArmed_ = false;   // a Triangle held into SELECT is not "next enemy" on its release
    }
    // ...and a chord button still held after SELECT is released stays dead until it is let go,
    // so its held state (ascend, Square's auto-run timer, a shoulder set) cannot leak out.
    i.down &= ~selectSuppress_;
    i.held &= ~selectSuppress_;
    i.up &= ~selectSuppress_;
    selectSuppress_ &= in.held;
    // WoWVita (#267): key sections (L1/R1 shoulders, L2/R2 rear top, L3/R3 rear bottom). Pressing a section key
    // activates that section, most recent press wins, no cross-section combos; hold vs toggle follows the existing
    // toggleModifiers setting. Start at zero: nothing is active until a section key is pressed. Each rear section
    // has its own settings toggle; with both off this is exactly the old behaviour.
    const bool rearOn = rearOnCfg;
    const int rearRaw = rearOn ? (in.rear & ((cfg.companionKeys ? 3 : 0) | (cfg.l3r3Keys ? 12 : 0))) : 0;
    // A quadrant pressed while SELECT is held (or landing as SELECT lets go) is SELECT's
    // chord: it stays dead until let go instead of forming its section the moment
    // SELECT is released. A quadrant already held when SELECT went down resumes.
    const int rearDownRaw = rearRaw & ~rearRawPrev_;
    if ((in.held & KEY_SELECT) || (in.up & KEY_SELECT)) rearSuppress_ |= rearDownRaw;
    rearSuppress_ &= rearRaw;
    rearRawPrev_ = rearRaw;
    const int rearMask = ((in.held & KEY_SELECT) ? 0 : rearRaw) & ~rearSuppress_;   // SELECT + rear quadrant: no section switch
    // Grip fingers rest on the bottom quadrants and their contact flickers: a section that was touched
    // a moment ago re-touching is the same grip, not a new press, so it must not steal the active
    // section back (on device that read as "L3/R3 only, top and bottom"). A deliberate switch lets
    // go for longer than the debounce first. Simultaneous top+bottom contact prefers the top section
    // for the same reason: the bottom contact is usually the grip, the top one the intention.
    const float offMs[4] = {0, 0, rearOffMs_[2], rearOffMs_[3]};   // untouched time before this frame
    for (int s = 2; s <= 3; ++s)
        rearOffMs_[s] = (rearMask & (s == 2 ? 3 : 12)) ? 0.0f : rearOffMs_[s] + dt * 1000.0f;
    const bool startHeld = (i.held & KEY_START) != 0;   // START+anything is the menu only, on its frame or pressed later while it is held
    int rearDown = startHeld ? 0 : rearMask & ~rearPrev_;   // START+rear quadrant: the menu only, no section toggle
    if (startHeld) rearSuppress_ |= rearMask;   // and it stays dead until let go, not a fresh press after START
    if (in.held & KEY_SELECT) rearPrev_ = rearRaw;   // held through SELECT: not a fresh press on release
    if ((rearDown & 3) && offMs[2] < 250.0f && (rearMask & 12)) rearDown &= ~3;
    if ((rearDown & 12) && offMs[3] < 250.0f && (rearMask & 3)) rearDown &= ~12;
    if (!(in.held & KEY_SELECT)) rearPrev_ = rearMask;
    // the L1/R1 section's keys: the shoulders, and ZL/ZR however they arrive (touch buttons / rear / shoulders)
    const bool shL = (i.held & (KEY_L | KEY_ZL)) != 0, shR = (i.held & (KEY_R | KEY_ZR)) != 0;
    const bool shDown = !startHeld && (i.down & (KEY_L | KEY_R | KEY_ZL | KEY_ZR)) != 0;   // (i, not in: a shoulder held with SELECT/START is theirs)
    if (rearOn) {
        if (shDown) sectionSeq_[1] = ++sectionClock_;
        if (rearDown & 12) sectionSeq_[3] = ++sectionClock_;
        if (rearDown & 3) sectionSeq_[2] = ++sectionClock_;   // simultaneous: top (L2/R2) wins over grip-bottom
        if (cfg.toggleModifiers) {
            if (rearDown) {   // tapping a rear quadrant toggles its bit; one section at a time, shoulders cleared
                if ((rearDown & 3) && (rearDown & 12)) rearToggled_ = 0;   // both at once: top (L2/R2) wins
                rearToggled_ ^= rearDown & ((rearDown & 3) ? 3 : 12);
                rearToggled_ &= (rearDown & 3) ? 3 : 12;
                toggled_ = 0;
            }
            if (shDown && !rearDown) rearToggled_ = 0;   // tapping a shoulder switches back to the L1/R1 section
        } else rearToggled_ = 0;
    } else { rearToggled_ = 0; sectionSeq_[2] = sectionSeq_[3] = 0; }
    // which section is active: the most recently pressed one that is still on (held, or toggled on)
    int keySection = 0, compSet = 0;
    if (rearOn) {
        const int rearActive = cfg.toggleModifiers ? rearToggled_ : rearMask;
        const bool on[4] = {false, cfg.toggleModifiers ? toggled_ != 0 || shDown : (shL || shR),
                            (rearActive & 3) != 0, (rearActive & 12) != 0};
        for (int s = 1; s <= 3; ++s)
            if (on[s] && (!keySection || sectionSeq_[s] >= sectionSeq_[keySection])) keySection = s;
        if (keySection == 2) compSet = rearActive & 3;
        else if (keySection == 3) compSet = 3 + ((rearActive >> 2) & 3);
    }
    int compSlot = -1;
    if (compSet) {
        for (int b = 0; b < 4 && compSlot < 0; ++b)
            if (i.down & kDpad[b]) compSlot = (compSet - 1) * 8 + b;
        for (int b = 0; b < 4 && compSlot < 0; ++b)
            if (i.down & kFace[b]) compSlot = (compSet - 1) * 8 + 4 + b;
        const u32 mine = KEY_DUP | KEY_DRIGHT | KEY_DDOWN | KEY_DLEFT | KEY_X | KEY_A | KEY_B | KEY_Y;
        i.down &= ~mine;
        i.held &= ~mine;
        i.up &= ~mine;
        xArmed_ = false;   // (a Triangle that went down before the section is not "next enemy" on its release)
    }
    // Cross held out of a chord is not swim-up: Circle+Cross cancelled, START+Cross
    // opened the menu, SELECT+Cross was SELECT's, and Cross pressed as a set/rear
    // slot (shoulder held, a toggled set, a rear section active - compSet strips
    // Cross from i, so this reads in) stays that slot's when the set/section lets
    // go under it. A set/section joining mid-hold is the same. It stays dead until
    // Cross is let go and pressed on its own; that fresh press swims again.
    if (!(in.held & KEY_B)) ascendSuppress_ = false;
    const bool setChord = cfg.scheme != PadScheme::Old3DS &&
                          ((in.held & (KEY_L | KEY_R | KEY_ZL | KEY_ZR)) || toggled_ != 0 || compSet != 0);
    const bool crossChord = (in.held & (KEY_A | KEY_START | KEY_SELECT)) || setChord;
    if ((in.down & KEY_B) && crossChord) ascendSuppress_ = true;
    if ((in.held & KEY_B) && ((in.down & (KEY_A | KEY_START | KEY_SELECT)) ||
                              (cfg.scheme != PadScheme::Old3DS &&
                               ((in.down & (KEY_L | KEY_R | KEY_ZL | KEY_ZR)) || rearDownRaw || compSet != 0))))
        ascendSuppress_ = true;
    if ((in.down & KEY_B) && !crossChord) ascendSuppress_ = false;   // pressed on its own again
    PadOut o = cfg.scheme == PadScheme::Old3DS ? old3ds(i, cfg, camYaw, dt) : new3ds(i, cfg, inCombat, camYaw, dt);
    if (ascendSuppress_) o.ascend = false;
    if (compSet) { o.set = 0; if (cfg.toggleModifiers) toggled_ = 0; }   // the rear section is what the buttons do now
    if (o.menu) compSlot = -1;   // START with a rear-section button: the menu only
    o.keySection = compSet ? keySection : (o.set ? 1 : 0);
    o.compSet = compSet;
    o.compSlot = compSlot;
    // WoWVita: holding Square (alone) for more than a second toggles auto run; any stick movement ends it.
    // Alone means no key section either: the shoulders arrive as ZL / ZR, and a toggled-on section
    // holds nothing down, so both have to be named or holding a bound Square slot also starts auto-run.
    {
        const bool alone = cfg.scheme != PadScheme::Old3DS && (i.held & KEY_Y) &&
                           !(i.held & (kSelectChord & ~(u32)KEY_Y)) && !(i.held & KEY_SELECT) && !toggled_ && !compSet;
        if (i.down & KEY_Y) { sqArmed_ = alone; sqHeldMs_ = 0; sqDone_ = false; }
        if (!alone) sqArmed_ = false;   // a chord/section joined the hold: dead until Square is let go and pressed alone again
        if (alone && sqArmed_) {
            sqHeldMs_ += (uint32_t)(dt * 1000.0f);
            if (!sqDone_ && sqHeldMs_ > 1000) { sqDone_ = true; autoRun_ = !autoRun_; }
        } else sqHeldMs_ = 0;
        if (!(i.held & KEY_Y)) { sqArmed_ = false; sqDone_ = false; }
    }
    if (autoRun_) {
        if (o.dir != 0) autoRun_ = false;
        else { o.dir = w3n::MoveFlag::Forward; o.faceYaw = true; o.yaw = camYaw; o.walk = false; }
    }
    o.tabDelta = tabs.tabDelta;
    o.freeCamera = tabs.freeCamera;
    if (cfg.scheme != PadScheme::Old3DS && tabs.context) o.context = true;   // WoWVita: SELECT (the Old 3DS keeps X held)
    return o;
}

PadOut Pad::new3ds(const PadInput& in, const PadConfig& cfg, bool inCombat, float camYaw, float dt) {
    PadOut o;
    const u32 d = in.down, h = in.held;
    // modifiers: held (default) or press-to-toggle
    if (cfg.toggleModifiers) {
        if ((d & KEY_ZL) && !(d & KEY_START)) toggled_ ^= 1;   // START+shoulder: the menu only
        if ((d & KEY_ZR) && !(d & KEY_START)) toggled_ ^= 2;
        o.set = toggled_;
    } else {
        o.set = ((h & KEY_ZL) ? 1 : 0) | ((h & KEY_ZR) ? 2 : 0);
    }
    auto pressed = [&](u32 k) { return (d & k) != 0; };
#if defined(W3D_COMPAT)
    // WoWVita: shoulder buttons select hotbar sets, including the Triangle slot. Hold/Toggle
    // governs them like ZL/ZR: in Toggle a tap of L1/R1 switches the set and it stays, instead
    // of the set following the held shoulder whatever the setting says. (ZL/ZR themselves
    // already toggled above, whichever source they arrive from.)
    if (cfg.toggleModifiers) {
        if ((d & KEY_L) && !(d & KEY_START)) toggled_ ^= 1;
        if ((d & KEY_R) && !(d & KEY_START)) toggled_ ^= 2;
        o.set = toggled_;
    } else {
        const bool sL = (h & KEY_L) || (cfg.l2r2 == 2 && (h & KEY_ZL)), sR = (h & KEY_R) || (cfg.l2r2 == 2 && (h & KEY_ZR));
        o.set |= (sL ? 1 : 0) | (sR ? 2 : 0);
    }
    const bool L = false, R = false, both = false;
#else
    const bool L = (h & KEY_L) != 0, R = (h & KEY_R) != 0, both = L && R;
#endif
    {
        o.mode = both ? PadOut::None : R ? PadOut::Enemy : L ? PadOut::Friend : PadOut::None;
        if (lastMode_ != PadOut::None && !L && !R) o.released = lastMode_;
        if (!both) lastMode_ = o.mode;
    }

    if (both || o.mode != PadOut::None) xArmed_ = false;   // Triangle held into L/R: its release cycles nothing
    if (both) {
        if (pressed(KEY_DLEFT)) o.pageDelta = -1;
        if (pressed(KEY_DRIGHT)) o.pageDelta = 1;
        if (h & KEY_DUP) o.zoom = -1;
        if (h & KEY_DDOWN) o.zoom = 1;
        if (pressed(KEY_A)) o.centerCamera = true;
    } else if (o.mode == PadOut::Enemy) {
        o.lastHostile = pressed(KEY_B);
        o.assist = pressed(KEY_A);
        o.attack = pressed(KEY_Y);
        o.cycle = pressed(KEY_X) || pressed(KEY_DUP) || pressed(KEY_DRIGHT) || pressed(KEY_DDOWN) || pressed(KEY_DLEFT);
    } else if (o.mode == PadOut::Friend) {
        o.selfTarget = pressed(KEY_B);
        o.assist = pressed(KEY_A);
        o.cycle = pressed(KEY_X);
        for (int b = 0; b < 4 && o.partyPick < 0; ++b)   // stage 5.17: party frames (the game falls back to cycling)
            if (pressed(kDpad[b])) o.partyPick = b;
    } else {
        for (int b = 0; b < 4 && o.slot < 0; ++b)
            if (pressed(kDpad[b])) o.slot = o.set * kPadButtons + b;
        if (o.set == 0) {
            o.cancel = pressed(KEY_A);
            o.jump = pressed(KEY_B) && !o.cancel;        // simultaneous face buttons: one meaning, cancel first
            o.ascend = (in.held & KEY_B) != 0 && !o.cancel;
            o.interact = pressed(KEY_Y) && !o.cancel && !o.jump;
            if (o.cancel || o.jump || o.interact) o.slot = -1;   // D-pad + face: the face button, not both
            // WoWVita: Triangle - a tap takes the next enemy, held 0.5 s clears the target
            // (the target's menu moved to SELECT). Pressed with anything else it is that
            // chord's button, not a tap waiting to fire on release.
            if (pressed(KEY_X) && !(d & (KEY_A | KEY_B | KEY_Y | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT | KEY_START)))
                { xArmed_ = true; xHeldMs_ = 0; }
        }
        if (xArmed_ && (o.set != 0 || (d & (KEY_A | KEY_B | KEY_Y | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT | KEY_START))))
            xArmed_ = false;   // a set or another button joined the hold: no cycle/clear residue on release
        if (xArmed_) {
            if (h & KEY_X) {
                xHeldMs_ += (uint32_t)(dt * 1000.0f);
                if (xHeldMs_ >= 500) { o.clearTarget = true; xArmed_ = false; }
            } else {
                if (o.set == 0) o.cycle = true;
                xArmed_ = false;
            }
        }
        if (o.set != 0) {
            for (int b = 0; b < 4 && o.slot < 0; ++b)
                if (pressed(kFace[b])) o.slot = o.set * kPadButtons + 4 + b;
        }
    }
    o.menu = pressed(KEY_START);
    if (o.menu) {   // START with anything else: the menu only, no jump/slot/cancel under it
        o.jump = o.cancel = o.interact = o.ascend = false;
        o.slot = -1;
        o.cycle = o.clearTarget = o.lastHostile = o.assist = o.attack = o.selfTarget = false;
        o.partyPick = -1; o.pageDelta = 0; o.zoom = 0; o.centerCamera = false;
        xArmed_ = false;
    }

    // C-Stick: aim while a targeting mode is held, else the camera
    float rm = sqrtf(in.rx * in.rx + in.ry * in.ry);
    if (o.mode != PadOut::None && rm > 0.3f) {
        o.aiming = true;
        o.aimYaw = camYaw + atan2f(-in.rx, in.ry);
    } else if (rm > cfg.stickDead) {
        o.camYaw = -in.rx * cfg.camSpeed * dt;
        o.camPitch = (cfg.invertY ? -in.ry : in.ry) * cfg.camSpeed * 0.66f * dt;
    }

    // Circle Pad: digital WoW movement from an analog stick
    float m = sqrtf(in.lx * in.lx + in.ly * in.ly);
    if (m < cfg.stickDead) {
        // "turn player with camera" in combat, and always in strafe mode (#339): standing still, the right
        // stick turns character and camera together instead of orbiting then snapping on the first step.
        if (inCombat || !cfg.faceMovement) { o.faceYaw = true; o.yaw = camYaw; }
        return o;
    }
    o.walk = m < cfg.runThreshold;
    if (cfg.faceMovement) {                       // run where the stick points, in combat too: the walk animation
                                                  // and the turning follow the stick (strafing only with faceMovement off)
        o.dir = w3n::MoveFlag::Forward;
        o.faceYaw = true;
        o.yaw = camYaw + atan2f(-in.lx, in.ly);
        return o;
    }
    o.faceYaw = true;                            // strafe mode: face the camera
    o.yaw = camYaw;
    float nx = in.lx / m, ny = in.ly / m;
    if (ny > kDirCut) o.dir |= w3n::MoveFlag::Forward;
    else if (ny < -kDirCut) o.dir |= w3n::MoveFlag::Backward;   // #339: any deliberate pull backpedals (walk below
    // runThreshold); gating on backThreshold made a slight pull dead input while still face-locking
    if (nx > kDirCut) o.dir |= w3n::MoveFlag::StrafeRight;
    else if (nx < -kDirCut) o.dir |= w3n::MoveFlag::StrafeLeft;
    return o;
}

PadOut Pad::old3ds(const PadInput& in, const PadConfig& cfg, float camYaw, float dt) {
    PadOut o;
    const u32 d = in.down, h = in.held;
    o.jump = d & KEY_B;
    o.ascend = (h & KEY_B) != 0;
    o.toggleAttack = d & KEY_R;
    o.interact = d & KEY_A;
    o.menu = d & KEY_START;
    // 7.25: X is the hotbar set on a tap and the target's menu on a hold (the New 3DS has X for that menu in set 0).
    // The set changes on release so a hold does not also switch it.
    if (d & KEY_X) { xHeldMs_ = 0; xMenu_ = false; }
    if (h & KEY_X) {
        xHeldMs_ += (uint32_t)(dt * 1000.0f);
        if (!xMenu_ && xHeldMs_ >= 400) { o.context = true; xMenu_ = true; }
    }
    if ((in.up & KEY_X) && !xMenu_) oldSet_ = (oldSet_ + 1) % kPadSets;
    if (!(h & KEY_X) && !(d & KEY_X)) { xHeldMs_ = 0; xMenu_ = false; }
    o.set = oldSet_;
    // 7.26: L + Y aims the target ring with the Circle Pad, as L / R + C-Stick does on the New 3DS. Releasing Y (or L)
    // takes the aimed unit; a plain L is still "next target" and a plain Y-hold is still the camera.
    const bool aim = (h & KEY_L) && (h & KEY_Y);
    o.mode = aim ? PadOut::Enemy : PadOut::None;
    if (lastMode_ != PadOut::None && !aim) o.released = lastMode_;
    lastMode_ = o.mode;
    const float aimLen = sqrtf(in.lx * in.lx + in.ly * in.ly);
    if (aim && aimLen > 0.3f) {
        o.aiming = true;
        o.aimYaw = camYaw + atan2f(-in.lx, in.ly);
    }
    // The camera is the character: the D-pad is the hotbar. Hold Y to look around with the Circle Pad (the D-pad then
    // looks / zooms as before), a tap of Y is chat; with L held, Y aims instead.
    float look = 0, lookY = 0;
    if (fabsf(in.rx) > cfg.stickDead) look = in.rx;   // (the C-Stick is absent on a real Old 3DS; harmless)
    if (fabsf(in.ry) > cfg.stickDead) lookY = in.ry;
    const bool holdLook = (h & KEY_Y) != 0;
    if (holdLook) {
        if (aim) {
            yLook_ = true;   // the Y-held aim moved the target ring: its release is not chat
        } else {
            if (fabsf(in.lx) > cfg.stickDead) { look = in.lx; yLook_ = true; }
            if (fabsf(in.ly) > cfg.stickDead) { lookY = in.ly; yLook_ = true; }
            if (h & KEY_DLEFT) { look = -1; yLook_ = true; }
            if (h & KEY_DRIGHT) { look = 1; yLook_ = true; }
            if (h & KEY_DUP) { o.zoom = -1; yLook_ = true; }
            if (h & KEY_DDOWN) { o.zoom = 1; yLook_ = true; }
        }
    } else if (d & KEY_Y) {
        yLook_ = false;
    }
    if (aim) { look = lookY = 0; }   // aiming takes the Circle Pad, not the camera
    o.nextTarget = aim ? false : (d & KEY_L);
    if ((in.up & KEY_Y) && yDown_) {
        if (!yLook_) o.clearTarget = true;   // 7.26: a tap of Y clears the target (chat stays in START / touch)
        yLook_ = false;
    }
    yDown_ = holdLook;
    float turn = fabsf(in.lx) > cfg.stickDead ? in.lx : 0.0f;
    if (holdLook) turn = 0;   // the stick is the camera (or the aimed unit), not the character
    o.camYaw = aim ? 0.0f : -look * cfg.camSpeed * dt - turn * 2.2f * dt;
    o.camPitch = aim ? 0.0f : (cfg.invertY ? -lookY : lookY) * 1.2f * dt;
    o.turn = aim ? 0.0f : -turn;
    if (holdLook) return o;
    if (!o.jump && !o.interact && !o.toggleAttack && !o.nextTarget)
        for (int b = 0; b < 4 && o.slot < 0; ++b)   // D-pad = spells: 4 slots of the set X picked (D-pad + face: the face)
            if (d & kDpad[b]) o.slot = o.set * kPadButtons + b;
    if (in.ly > kDirCut) o.dir = w3n::MoveFlag::Forward;
    else if (in.ly < -kDirCut) o.dir = w3n::MoveFlag::Backward;
    return o;
}
