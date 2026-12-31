#include "navwalk.h"
#include "login.hpp"
#include "offline/offline_options.hpp"

#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <string.h>
#include <sys/stat.h>

#include <algorithm>

#include "char_key.hpp"
#include "../../common/game_version.h"
#include "../../common/identity_sanitize.h"
#include "../../common/save_paths.h"
#include "glue_data.hpp"
#include "perflog.hpp"
#include "profiler.hpp"
#include "profiler_core.hpp"
#include "ui_style.hpp"
#include "world.h"

static std::string cfgPath() { return savepaths::versionFile("login.cfg"); }   // per-version: server/account/realm/character
// glue.txt is converted data: it lives with the chosen version's packs (classic/ or the legacy root)
static std::string gluePath() { return datapaths::dataFile("glue.txt"); }
static const char* kOfflinePackPath = "sdmc:/3ds/w3dproto/offline.w3do";
static const char* kOfflineSamplePath = "sdmc:/3ds/w3dproto/offline_sample.w3do";
static const char* kOfflineBundledPath = "romfs:/offline_ek.w3do";   // WoWVita: Eastern Kingdoms with quests, in the VPK
#ifdef W3D_LITE   // WoWVita Lite: its own characters (the full game's single-player saves are never touched)
static std::string offlineSavePath() { return savepaths::versionFile("profile_lite.w3d"); }
#else
static std::string offlineSavePath() { return savepaths::versionFile("profile.w3d"); }
#endif
static std::string offlineModelPath() { return savepaths::versionFile("party.w3nn"); }
// The walking maps in memory now, handed to the path search before the world steps.
static void syncNavTiles() {
    static uint32_t ids[32], sizes[32];
    static const uint8_t* blobs[32];
    static navwalk::TileBlob tiles[32];
    const size_t n = streamerNavTiles(ids, blobs, sizes, 32);
    for (size_t i = 0; i < n; ++i) tiles[i] = {ids[i], blobs[i], sizes[i]};
    navwalk::setTiles(tiles, n);
}
static const char* kOfflineTracePath = "sdmc:/3ds/w3dproto/offline_trace.txt";
static const char* kOfflineAutoPath = "sdmc:/3ds/w3dproto/offline_start.txt";
static const char* kOfflineBuildTag = "offline-2026-11-17-b";

static bool fileExists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

// A crash that leaves no frame of evidence is expensive: every offline step appends one line to a
// small file and closes it at once, so even a hard fault leaves a trace on the SD card.
static void offlineTrace(const char* fmt, ...) {
    FILE* f = fopen(kOfflineTracePath, "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

void LoginFlow::init() {
    savepaths::migrateKnownSaveFiles();   // old scattered saves/settings into saves/ before anything reads them
    remove(kOfflineTracePath);
    offlineTrace("boot %s build %d", kOfflineBuildTag, (int)W3D_BUILD_NUM);
    savepaths::recoverAtomicWrite(cfgPath());
    preservedCfg_.clear();
    // Seen state lives across the destination and any legacy read: the legacy file
    // only fills what the destination never validly said, never overrides it.
    bool seenProtocol = false, seenClient = false, seenLog = false;
    bool haveServer = false, haveAccount = false, haveRealm = false, haveRealmAddr = false, haveChar = false;
    bool emptyServer = false, emptyAccount = false, emptyRealm = false, emptyRealmAddr = false, emptyChar = false;
    auto readConfig = [&](FILE* f, bool legacy) {
        // First valid occurrence of each key wins and every value is validated/capped:
        // a realm or character name a server supplied can never add a later
        // server=/account= line that overrides the player's own (and a hand-edited
        // or corrupted file cannot smuggle an unbounded or malformed value in).
        // Unknown keys, comments, duplicates and unreadable lines are preserved
        // verbatim through a save (after the generated lines, where first-wins
        // keeps a preserved duplicate inert), like pad.txt and the realm conf.
        auto keepLine = [&](const std::string& l) {
            if (legacy) return;   // the legacy file's notes stay with it; only its values fill gaps
            preservedCfg_ += l;
            if (l.empty() || l.back() != '\n') preservedCfg_ += '\n';
        };
        // A whole integer as written: "8junk" is not protocol 8, "1junk" is not log on.
        auto wholeInt = [](const std::string& v, long& out) {
            size_t i = 0;
            bool neg = false;
            if (i < v.size() && (v[i] == '+' || v[i] == '-')) { neg = v[i] == '-'; ++i; }
            if (i >= v.size()) return false;
            long n = 0;
            for (; i < v.size(); ++i) {
                if (v[i] < '0' || v[i] > '9') return false;
                if (n < 100000000L) n = n * 10 + (v[i] - '0');
            }
            out = neg ? -n : n;
            return true;
        };
        // Whole lines, however long (the byte/line caps still bound what is parsed;
        // drainTail preserves the rest): values are validated/capped below, so a
        // long line can only be a long note or a value that fails validation.
        std::string s;
        savepaths::BoundedLineReader reader(f, 64 * 1024, 1024);
        while (reader.nextLine(s)) {
            const std::string rawLine(s);
            while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
            // Hand shapes read the same: "server = host", "SERVER=host",
            // "\"server\" = \"host\"", "server host", a trailing comment.
            size_t b = s.find_first_not_of(" \t\"");
            if (b == std::string::npos || s[b] == '#' || s[b] == ';') { keepLine(rawLine); continue; }
            size_t kend = b;
            while (kend < s.size() && s[kend] != '=' && s[kend] != ' ' && s[kend] != '\t' && s[kend] != '"') ++kend;
            std::string k = s.substr(b, kend - b);
            for (char& c : k) c = (char)tolower((unsigned char)c);
            size_t vb = s.find_first_not_of(" \t=\"", kend);
            std::string v = vb == std::string::npos ? std::string() : s.substr(vb);
            while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '"')) v.pop_back();
            std::string comment;
            if (k != "realm" && k != "character") {   // a name may hold '#'; the rest may not
                const size_t hash = v.find_first_of("#;");
                if (hash != std::string::npos) {
                    comment = v.substr(hash);
                    v = v.substr(0, hash);
                    while (!v.empty() && (v.back() == ' ' || v.back() == '\t' || v.back() == '"')) v.pop_back();
                }
            }
            bool known = true, applied = false;
            if (k == "server") {
                if (v.empty()) { if (!legacy) { emptyServer = applied = true; } }   // legacy empty: no identity, a later legacy value still fills the gap
                else if (!haveServer && !emptyServer && identity::validHostPort(v, 3724)) { server_ = v; haveServer = applied = true; }
            } else if (k == "account") {
                if (v.empty()) { if (!legacy) { emptyAccount = applied = true; } }   // legacy empty: no identity, a later legacy value still fills the gap
                else if (!haveAccount && !emptyAccount && identity::validAccount(v)) { account_ = v; haveAccount = applied = true; }
            } else if (k == "protocol") {
                // Only an applied line counts as seen (here and client/log below):
                // a junk line is kept whole but neither forces the default nor
                // blocks a later valid line, in the destination or a legacy file.
                long n = 0;
                if (!seenProtocol && wholeInt(v, n)) { protocol_ = n == 8 ? 8 : 3; seenProtocol = applied = true; }
            } else if (k == "client") {   // 6.58
                if (!seenClient && (v == "turtle" || v == "vanilla")) { turtle_ = v == "turtle"; seenClient = applied = true; }
            } else if (k == "log") {
                long n = 0;
                if (!seenLog && wholeInt(v, n)) { logOn_ = n != 0; seenLog = applied = true; }
            } else if (k == "realm") {
                if (v.empty()) { if (!legacy) { emptyRealm = applied = true; } }   // legacy empty: no identity, a later legacy value still fills the gap
                else if (!haveRealm && !emptyRealm) {
                    std::string clean = identity::sanitizeDisplayName(v, identity::kMaxRealmNameBytes);
                    if (!clean.empty()) { lastRealm_ = clean; haveRealm = applied = true; }
                }
            } else if (k == "realm_address") {
                std::string canonical;
                if (v.empty()) { if (!legacy) { emptyRealmAddr = applied = true; } }   // legacy empty: no identity, a later legacy value still fills the gap
                else if (!haveRealmAddr && !emptyRealmAddr && identity::canonicalHostPort(v, 8085, canonical)) {
                    lastRealmAddress_ = canonical; haveRealmAddr = applied = true;
                }
            } else if (k == "character") {
                if (v.empty()) { if (!legacy) { emptyChar = applied = true; } }   // legacy empty: no identity, a later legacy value still fills the gap
                else if (!haveChar && !emptyChar) {
                    std::string clean = identity::sanitizeDisplayName(v, identity::kMaxCharacterNameBytes);
                    if (!clean.empty()) { lastChar_ = clean; haveChar = applied = true; }
                }
            } else known = false;
            if (!known || !applied) keepLine(rawLine);   // unknown / duplicate / unreadable: kept whole, inert after the generated lines
            else if (!comment.empty()) keepLine(comment + "\n");
        }
        if (!legacy) {
            if (reader.byteCapped()) preservedCfg_ += s;   // the partial line at the cap, then the rest whole
            preservedCfg_ += reader.drainTail();
        }
        fclose(f);
        return haveServer || haveAccount || haveRealm || haveChar;
    };
    bool haveConfig = false;
    if (!savepaths::pathIsDirectory(cfgPath()))
        if (FILE* f = fopen(cfgPath().c_str(), "r")) haveConfig = readConfig(f, false);
    if (!haveConfig && savepaths::runningClassic()) {
        // The destination is missing, a folder, empty or holds no usable identity
        // while a legacy login.cfg still holds the player's server/account: fill
        // the gaps from it instead of defaults, so the first saveConfig() copies
        // real values across rather than sealing a failed migration with blanks.
        // Flat first, then the root, until one yields an identity. Classic only:
        // flat/root files are classic's, never a Wrath run's.
        for (const std::string& legacyPath : {savepaths::saveFile("login.cfg"),
                                              std::string("sdmc:/3ds/w3dproto/login.cfg")}) {
            if (savepaths::pathIsDirectory(legacyPath)) continue;
            if (FILE* f = fopen(legacyPath.c_str(), "r")) {
                perf::event("login.cfg read from its legacy location; migration will retry next start");
                if (readConfig(f, true)) break;
            }
        }
    }
    texts_.load(gluePath().c_str());   // optional: the game's own texts, clothes of new characters, zone names
    phase_ = Phase::Menu;
    offlineTrace("init done");
    // Debug hook (also used by the emulator tests): jump straight into offline mode, optionally world.
    if (fileExists(kOfflineAutoPath)) {
        char buf[64] = {0};
        FILE* a = fopen(kOfflineAutoPath, "r");
        if (a) { if (!fgets(buf, sizeof buf, a)) buf[0] = 0; fclose(a); }
        offlineTrace("auto-start: %s", buf);
        if (startOffline()) {
            ui_.character = 0;
            if (strstr(buf, "world")) enterWorldOffline();
        }
    }
}

void LoginFlow::setGameVersions(bool classicData, bool wrathData, int runningVersion) {
    classicData_ = classicData;
    wrathData_ = wrathData;
    gameVersion_ = runningVersion == 2 ? 2 : 1;
    if (const gamever::Profile* p = gamever::profile((uint32_t)gameVersion_))
        game_.setSystemProtocols(p->systems);
}

void LoginFlow::showStartupNotice(const std::string& text) {
    if (!text.empty() && model_.message.empty()) message(text);
}

void LoginFlow::saveConfig() {
    savepaths::ensureVersionSaveDir();
    // The password is never stored. Checked and atomic: a failed write keeps the
    // previous login.cfg instead of truncating it. Every field is sanitized/capped
    // again here (defence in depth) and the text is built dynamically, so a long
    // server-supplied name can neither inject a line nor push another field out
    // of a fixed buffer or cut it mid-UTF-8.
    lastRealm_ = identity::sanitizeDisplayName(lastRealm_, identity::kMaxRealmNameBytes);
    lastChar_ = identity::sanitizeDisplayName(lastChar_, identity::kMaxCharacterNameBytes);
    std::string realmAddress;
    if (!identity::canonicalHostPort(lastRealmAddress_, 8085, realmAddress)) realmAddress.clear();
    lastRealmAddress_ = realmAddress;
    const std::string server = identity::validHostPort(server_, 3724) ? server_ : std::string();
    const std::string account = identity::validAccount(account_) ? account_ : std::string();
    std::string text = "server=" + server + "\naccount=" + account +
                       "\nprotocol=" + std::to_string(protocol_) +
                       "\nclient=" + (turtle_ ? "turtle" : "vanilla") +
                       "\nlog=" + (logOn_ ? "1" : "0") +
                       "\nrealm=" + lastRealm_ +
                       "\nrealm_address=" + lastRealmAddress_ +
                       "\ncharacter=" + lastChar_ + "\n" + preservedCfg_;
    if (!savepaths::writeFileAtomic(cfgPath(), text))
        perf::event("login.cfg could not be written; previous settings kept");
}

bool LoginFlow::editText(const char* hint, std::string& value, bool password, int maxLen) {
    SwkbdState kb;
    char buf[128];
    swkbdInit(&kb, SWKBD_TYPE_WESTERN, 2, std::min<int>(maxLen, (int)sizeof(buf) - 1));
    swkbdSetHintText(&kb, hint);
    if (!password) swkbdSetInitialText(&kb, value.c_str());
    swkbdSetPasswordMode(&kb, password ? SWKBD_PASSWORD_HIDE_DELAY : SWKBD_PASSWORD_NONE);
    swkbdSetValidation(&kb, SWKBD_NOTEMPTY_NOTBLANK, 0, 0);
    SwkbdButton b = swkbdInputText(&kb, buf, sizeof buf);
    ui_.touched();
    if (b != SWKBD_BUTTON_RIGHT) return false;
    value = buf;
    memset(buf, 0, sizeof buf);
    return true;
}

void LoginFlow::message(const std::string& text) {
    model_.message = text;
    wait_.clear();
    waitFixed_ = false;
    busy_ = Busy::None;
    ui_.touched();
}

// ----------------------------------------------------------------- what the screens ask for
void LoginFlow::act(GlueAction a) {
    using ui::tr;
    switch (a) {
        case GlueAction::None: break;
        case GlueAction::EditServer: {
            std::string v = server_;
            if (editText(tr("Server: host or host:port (3724 by default)", "Сервер: адрес или адрес:порт (по умолчанию 3724)"), v, false)) {
                if (identity::validHostPort(v, 3724)) { server_ = v; saveConfig(); }
                else message(tr("That server address is not valid.", "Этот адрес сервера недействителен."));
            }
            break;
        }
        case GlueAction::EditAccount: {
            std::string v = account_;
            if (editText(tr("Account name", "Учётная запись"), v, false, 32)) {
                if (identity::validAccount(v)) { account_ = v; saveConfig(); }
                else message(tr("That account name is not valid.", "Это имя учётной записи недействительно."));
            }
            break;
        }
        case GlueAction::EditPassword: {
            std::string p;
            if (editText(tr("Password", "Пароль"), p, true, 32)) { std::fill(password_.begin(), password_.end(), '\0'); password_ = p; }
            std::fill(p.begin(), p.end(), '\0');
            break;
        }
        case GlueAction::Login:
            if (account_.empty() && !editText(tr("Account name", "Учётная запись"), account_, false, 32)) break;
            saveConfig();
            if (password_.empty()) {
                std::string p;
                if (!editText(tr("Password", "Пароль"), p, true, 32)) break;
                password_ = p;
                std::fill(p.begin(), p.end(), '\0');
            }
            wait_ = tr("Connecting...", "Соединение...");
            waitFixed_ = false;
            pending_ = Pending::Auth;   // next frame (the dialog is on the screen): the connect starts; polled from then on (6.55)
            break;
        case GlueAction::Offline:
            startOffline();
            break;
        case GlueAction::Explore:
            phase_ = Phase::Offline;   // the developer's free-camera flight of the current map
            break;
        case GlueAction::Quit:
            quit_ = true;
            break;
        case GlueAction::ToggleProtocol:
            // 6.58: 1.12 protocol 3 -> 1.12 protocol 8 -> Turtle 1.18 (Turtle WoW clones: OctoWoW ...) -> back
            if (turtle_) { turtle_ = false; protocol_ = 3; }
            else if (protocol_ == 3) protocol_ = 8;
            else { turtle_ = true; protocol_ = 3; }
            saveConfig();
            break;
        case GlueAction::ToggleLog:
            logOn_ = !logOn_;
            saveConfig();
            break;
        case GlueAction::SelectGameVersion: {
            // The version is chosen once at startup, before the packs open, so a pick here is a
            // preference for the next start — say so plainly instead of pretending to switch.
            // Picking the running version is meaningful too: it writes that version over a
            // stale or changed-mind preference (e.g. Wrath saved while this build cannot run
            // it yet, so Classic fell back at startup), which is the fallback notice's remedy.
            const int v = ui_.versionChoice;
            const char* text = gamever::preferenceText((uint32_t)v);
            const bool selectable = v == 1 ? (classicData_ && gamever::profile(W3D_GAME_CLASSIC)->supportedInBuild)
                                    : v == 2 ? (wrathData_ && gamever::profile(W3D_GAME_WRATH)->supportedInBuild)
                                             : false;
            if (!text || (v != gameVersion_ && !selectable)) break;
            savepaths::ensureSaveDir();
            if (!savepaths::writeFileAtomic(savepaths::saveFile("game_version.txt"),
                                            std::string(text) + "\n")) {
                message(tr("Could not save the game version choice.", "Не удалось сохранить выбор версии игры."));
                break;
            }
            if (v == gameVersion_)
                message(v == 2 ? tr("Wrath of the Lich King is already running, and will run next time you start the game.",
                                    "Wrath of the Lich King уже запущен и запустится при следующем старте игры.")
                               : tr("Classic is already running, and will run next time you start the game.",
                                    "Classic уже запущена и запустится при следующем старте игры."));
            else
                message(v == 2 ? tr("Wrath of the Lich King will run next time you start the game.\nRestart to switch.",
                                    "Wrath of the Lich King запустится при следующем старте игры.\nПерезапустите игру, чтобы переключиться.")
                               : tr("Classic will run next time you start the game.\nRestart to switch.",
                                    "Classic запустится при следующем старте игры.\nПерезапустите игру, чтобы переключиться."));
            break;
        }
        case GlueAction::CycleLanguage:
            // Apply at once: the login chrome re-renders in the chosen language this frame, the
            // keyboard/IME follow it, and main.cpp persists the pick to pad.txt (takeLanguageChange).
            language_ = ui_.languageChoice;
            languageCode_ = ui_.languageChoiceCode;
            languagePending_ = true;
            ui::setLanguage(language_);
            ui_.touched();
            break;
        case GlueAction::DismissMessage:
            model_.message.clear();
            break;
        case GlueAction::CancelWait:
            pending_ = Pending::None;
            wait_.clear();
            if (phase_ == Phase::Authenticating || phase_ == Phase::Menu) { auth_.close(); phase_ = Phase::Menu; }
            else if (phase_ == Phase::WorldConnecting || phase_ == Phase::RealmSelect) { world_.close(); phase_ = Phase::RealmSelect; }
            break;
        case GlueAction::RealmAccept: {
            const auto& rs = auth_.realms();
            if (ui_.realm < 0 || ui_.realm >= (int)rs.size()) break;
            const w3n::Realm& r = rs[(size_t)ui_.realm];
            if (r.flags & 0x02) { message(tr("That realm is offline.", "Этот мир сейчас не в сети.")); break; }
            lastRealm_ = r.name;
            lastRealmAddress_ = r.address;   // canonical at ingest; saveConfig re-checks it
            saveConfig();
            wait_ = std::string(tr("Connecting to ", "Соединение с ")) + r.name + "...";
            waitFixed_ = false;
            pending_ = Pending::World;
            break;
        }
        case GlueAction::RealmCancel:
            auth_.close();
            phase_ = Phase::Menu;
            break;
        case GlueAction::EnterWorld: {
            if (offline_) { enterWorldOffline(); break; }
            const auto& cs = world_.characters();
            if (ui_.character < 0 || ui_.character >= (int)cs.size() || busy_ != Busy::None) break;
            enterWorld();
            break;
        }
        case GlueAction::CreateNew: {
            const auto& cs = world_.characters();
            uint8_t race = 1, sex = 0;
            if (ui_.character >= 0 && ui_.character < (int)cs.size()) { race = cs[(size_t)ui_.character].race; sex = cs[(size_t)ui_.character].gender; }
            phase_ = Phase::CharCreate;
            model_.appearanceKnown = false;
            ui_.startCreate(race, sex, model_);
            lookPending_ = true;
            break;
        }
        case GlueAction::DeleteCharacter: {
            const auto& cs = world_.characters();
            if (ui_.character < 0 || ui_.character >= (int)cs.size()) break;
            if (offline_) {
                const int r = offlineSession_.deleteCharacter(cs[(size_t)ui_.character].guid);
                world_.offlineSetDeleteResult(r);
                if (r == w3n::CHAR_DELETE_SUCCESS) {
                    world_.offlineSetCharacters(offlineSession_.characters());
                    ui_.character = 0;
                    phase_ = Phase::CharSelect;
                    ui_.touched();
                } else {
                    message(w3n::charDeleteResultText((uint8_t)r));
                }
                break;
            }
            world_.deleteCharacter(cs[(size_t)ui_.character].guid);
            busy_ = Busy::Delete;
            wait_ = tr("Deleting character...", "Удаление персонажа...");
            waitFixed_ = true;
            waitSince_ = w3n::nowMs();
            break;
        }
        case GlueAction::ChangeRealm:
            if (offline_) { leaveOffline(); break; }
            world_.close();
            phase_ = Phase::RealmSelect;
            break;
        case GlueAction::Back:
            if (offline_) { leaveOffline(); break; }
            world_.close();
            auth_.close();
            phase_ = Phase::Menu;
            break;
        case GlueAction::EditName: {
            std::string n = ui_.create.name;
            if (editText(tr("Name (2 to 12 letters)", "Имя (от 2 до 12 букв)"), n, false, 12)) {
                // the game's form: the first letter capital, the rest small (Latin)
                for (size_t i = 0; i < n.size(); ++i)
                    if ((unsigned char)n[i] < 128) n[i] = (char)(i ? tolower((unsigned char)n[i]) : toupper((unsigned char)n[i]));
                ui_.create.name = n;
            }
            break;
        }
        case GlueAction::CreateAccept: {
            if (ui_.create.name.empty()) { act(GlueAction::EditName); if (ui_.create.name.empty()) break; }
            w3n::CharCreateInfo ci;
            ci.name = ui_.create.name;
            ci.race = ui_.create.race;
            ci.cls = ui_.create.cls;
            ci.gender = ui_.create.sex;
            ci.skin = ui_.create.skin;
            ci.face = ui_.create.face;
            ci.hairStyle = ui_.create.hairStyle;
            ci.hairColor = ui_.create.hairColor;
            ci.facialHair = ui_.create.facial;
            if (offline_) {
                const int r = offlineSession_.createCharacter(ci);
                world_.offlineSetCreateResult(r);
                if (r == w3n::CHAR_CREATE_SUCCESS) {
                    world_.offlineSetCharacters(offlineSession_.characters());
                    selectAfterList_ = ci.name;
                    selectByName(ci.name);
                    phase_ = Phase::CharSelect;
                    ui_.touched();
                } else {
                    message(w3n::charCreateResultText((uint8_t)r));
                }
                break;
            }
            world_.createCharacter(ci);
            busy_ = Busy::Create;
            wait_ = tr("Creating character...", "Создание персонажа...");
            waitFixed_ = true;
            waitSince_ = w3n::nowMs();
            break;
        }
        case GlueAction::CreateBack:
            phase_ = Phase::CharSelect;
            break;
    }
}

void LoginFlow::selectByName(const std::string& name) {
    const auto& cs = world_.characters();
    for (size_t i = 0; i < cs.size(); ++i)
        if (cs[i].name == name) { ui_.character = (int)i; ui_.modelYaw = 0; ui_.touched(); return; }
}

void LoginFlow::enterWorld() {
    const w3n::Character& c = world_.characters()[(size_t)ui_.character];
    charName_ = c.name;
    charKey_ = makeCharKey(false, server_, lastRealm_, account_, c.name, c.race, c.cls);
    game_.setExportIdentity(false, server_, lastRealm_, account_);   // S4-B05: export side files scoped like the hotbars
    lastChar_ = c.name;
    saveConfig();
    world_.login(c.guid);
    phase_ = Phase::EnteringWorld;
    wait_ = ui::tr("Entering world...", "Вход в мир...");
    waitFixed_ = true;
}

// ----------------------------------------------------------------- offline
bool LoginFlow::startOffline() {
    using ui::tr;
    // The guard lives here, not only in the button state: the auto-start file and any future
    // caller must not enter the classic offline world under a version that has none.
    const gamever::Profile* prof = gamever::profile((uint32_t)gameVersion_);
    if (!prof || !prof->offlineSupported) {
        offlineTrace("startOffline: refused, offline not supported for game version %d", gameVersion_);
        message(tr("Offline mode is classic-only for now; it is not available with this game version's data.",
                   "Автономный режим пока только для classic; с данными этой версии игры он недоступен."));
        return false;
    }
    offlineTrace("startOffline: entry");
    perf::event("offline: build %s", kOfflineBuildTag);
    mkdir("sdmc:/3ds", 0777);            // (bug pass: a fresh install has no game folder yet - the save needs both)
    mkdir("sdmc:/3ds/w3dproto", 0777);
    savepaths::ensureVersionSaveDir();
    std::string err;
    // WoWVita: the tables of an earlier entry are still in memory (leaving never freed them) and the session only reads
    // them: entering again with the same language and the same packs takes them as they are instead of reading ~16 s of files.
    std::string key = std::to_string(gameVersion_) + "/" + ui::languageCode(ui::g_lang);
    for (const char* f : {kOfflinePackPath, kOfflineBundledPath, kOfflineSamplePath}) {
        struct stat st {};
        const bool there = stat(f, &st) == 0;
        key += "/" + (there ? std::to_string((long long)st.st_size) + "," + std::to_string((long long)st.st_mtime) : std::string("-"));
    }
    const bool reuse = !offlineDataKey_.empty() && key == offlineDataKey_;
    bool loaded = reuse;
    auto packQuests = [&] {   // the pack's own quests (The Basics are added to every pack)
        size_t n = 0;
        for (const auto& q : offlineData_.quests) n += q.basics ? 0 : 1;
        return n;
    };
    if (reuse) {
        perf::event("offline world: kept from the last visit");
    } else {
        offlineDataKey_.clear();
        offlineData_ = w3n::offline::WorldData();
#ifdef W3D_LITE
        // WoWVita Lite: the small built-in sample only (no Eastern Kingdoms / Kalimdor packs, none of the single-player steps)
        if (false) {
#else
        if (fileExists(kOfflinePackPath)) {
#endif
            loaded = w3n::offline::loadWorldData(kOfflinePackPath, offlineData_, err, ui::g_lang);
            // WoWVita: a pack made before quests were exported: the one in the VPK has them
            if (loaded && packQuests() == 0 && fileExists(kOfflineBundledPath)) {
                w3n::offline::WorldData bundled;
                std::string err2;
                if (w3n::offline::loadWorldData(kOfflineBundledPath, bundled, err2, ui::g_lang)) {
                    offlineTrace("startOffline: %s has no quests: the bundled pack instead", kOfflinePackPath);
                    offlineData_ = std::move(bundled);
                }
            }
#ifndef W3D_LITE
        } else if (fileExists(kOfflineBundledPath)) {
            loaded = w3n::offline::loadWorldData(kOfflineBundledPath, offlineData_, err, ui::g_lang);
        } else if (fileExists(kOfflineSamplePath)) {
            loaded = w3n::offline::loadWorldData(kOfflineSamplePath, offlineData_, err, ui::g_lang);
#endif
        } else {
            loaded = w3n::offline::buildSampleWorldData(offlineData_);
            if (!loaded) err = "the built-in offline sample is invalid";
        }
        // WoWVita: who is hostile comes from this game's own FactionTemplate (factions.txt, the converter's), not from the
        // table the pack was made with: the pack only needs each creature's faction template id
        if (loaded) {
            if (!game_.factions.loaded()) game_.factions.load(datapaths::dataFile("factions.txt").c_str());
            const w3n::FactionTemplate* me = game_.factions.tmpl(1);   // the offline player's (and companions') template: Human
            if (me && game_.factions.templateCount() > 100) {
                static const uint32_t kPlayerTemplates[8] = {1, 2, 3, 4, 5, 6, 115, 116};   // WoWVita step 2: every race's
                std::vector<uint32_t> used;
                for (const auto& c : offlineData_.creatures) used.push_back(c.faction);
                std::sort(used.begin(), used.end());
                used.erase(std::unique(used.begin(), used.end()), used.end());
                std::vector<w3n::offline::HostilePair> host;
                unsigned hostile = 0, neutral = 0, unknown = 0;
                for (uint32_t pf : kPlayerTemplates) {
                    const w3n::FactionTemplate* mine = game_.factions.tmpl(pf);
                    if (!mine) continue;
                    for (uint32_t f : used) {
                        if (!f || f == pf) continue;
                        const w3n::FactionTemplate* t = game_.factions.tmpl(f);
                        if (!t) { unknown += pf == 1; continue; }
                        if (t->hostileTo(*mine) || mine->hostileTo(*t)) { host.push_back({f, pf}); hostile += pf == 1; }
                        else if (!t->friendlyTo(*mine) && !mine->friendlyTo(*t)) { host.push_back({f | w3n::offline::WorldData::kNeutralFlag, pf}); neutral += pf == 1; }
                    }
                }
                offlineData_.setHostility(std::move(host));
                perf::event("offline world: hostility from factions.txt: %u hostile, %u neutral, %u unknown factions", hostile, neutral, unknown);
            } else {
                perf::event("offline world: no factions.txt (or a tiny one): the pack's own hostility");
            }
        }
        offlineTrace("startOffline: pack=%d creatures=%u spawns=%u quests=%u err=%s", loaded ? 1 : 0,
                     (unsigned)offlineData_.creatures.size(), (unsigned)offlineData_.spawns.size(), (unsigned)packQuests(), err.c_str());
        // WoWVita step 2: cast times / durations / ranges / radii from this game's own Spell*.dbc (the converter's spellidx.txt)
        if (!offlineData_.spellInfos.empty()) {
            // WoWVita step 3: this game's talent trees and skill lines (the same files the talent / skill windows read)
            const bool tal = offlineData_.talents.load(datapaths::dataFile("talents.txt").c_str());
            const bool skl = offlineData_.skillLines.load(datapaths::dataFile("skills.txt").c_str());
            const bool lck = offlineData_.locks.load(datapaths::dataFile("locks.txt").c_str());   // step 4: herbs / ore / lock skills
            perf::event("offline world: locks.txt %s, skinning %u, fishing tables %u", lck ? "loaded" : "MISSING (herbs / ore at skill 1)",
                        (unsigned)offlineData_.skinning.size(), (unsigned)offlineData_.fishLoot.size());
            perf::event("offline world: talents.txt %s, skills.txt %s, spell modifiers %u, proc events %u, spell skills %u",
                        tal ? "loaded" : "MISSING", skl ? "loaded" : "MISSING (built-in categories)",
                        (unsigned)offlineData_.spellAffect.size(), (unsigned)offlineData_.procEvents.size(),
                        (unsigned)offlineData_.skillBySpell.size());
            // WoWVita step 5: flight paths (TaxiPath.dbc: taxi.txt) and their points / the ships' paths (TaxiPathNode.dbc: transports.txt)
            const bool txi = offlineData_.taxiPaths.load(datapaths::dataFile("taxi.txt").c_str());
            const bool trn = offlineData_.pathNodes.load(datapaths::dataFile("transports.txt").c_str());
            perf::event("offline world: taxi.txt %s, transports.txt %s (%u paths), flight masters' nodes %u, ships %u, teleports %u, mounts %u",
                        txi ? "loaded" : "MISSING (no flights)", trn ? "loaded" : "MISSING (no flights, no ships)",
                        (unsigned)offlineData_.pathNodes.allPaths().size(), (unsigned)offlineData_.taxiNodes.size(),
                        (unsigned)offlineData_.transports.size(), (unsigned)offlineData_.spellTargets.size(),
                        (unsigned)offlineData_.mountDisplays.size());
            // WoWVita step 7: graveyards (WorldSafeLocs.dbc: safelocs.txt), dungeon doors, map types
            const bool sfl = offlineData_.loadSafeLocs(datapaths::dataFile("safelocs.txt").c_str());
            perf::event("offline world: safelocs.txt %s (%u, repair cost levels %u), graveyard links %u, area teleports %u, maps %u, explore triggers %u",
                        sfl ? "loaded" : "MISSING (ghosts stay where they died, repairs free; re-run the converter)",
                        (unsigned)offlineData_.safeLocs.size(), (unsigned)offlineData_.durCosts.size(), (unsigned)offlineData_.graveyards.size(),
                        (unsigned)offlineData_.areaTeleports.size(), (unsigned)offlineData_.mapInfo.size(),
                        (unsigned)offlineData_.exploreQuests.size());
            const bool idx = w3n::offline::loadSpellIndex(datapaths::dataFile("spellidx.txt").c_str(), offlineData_);
            w3n::offline::loadRandPropNames(datapaths::dataFile("spells.txt").c_str(), offlineData_);   // remainders 22 (I4): auction search by suffix
            perf::event("offline world: spells %u, trainers %u, spell index %s", (unsigned)offlineData_.spellInfos.size(),
                        (unsigned)offlineData_.trainers.size(), idx ? "loaded" : "MISSING (re-run updates/update-texts-r29-vita.cmd): guessed values");
            if (!idx || !txi || !trn || !lck)   // the testers never saw perf_events.txt: say it on screen
                message(tr("Some data files are missing (spell durations / flights / ships / locks). Run updates/update-texts-r29-vita.cmd again.",
                           "Не хватает файлов данных (длительности, полёты, корабли, замки). Запустите updates/update-texts-r29-vita.cmd ещё раз."));
        }
        perf::event("offline world: creatures %u, spawns %u, quests %u", (unsigned)offlineData_.creatures.size(),
                    (unsigned)offlineData_.spawns.size(), (unsigned)packQuests());
        if (!loaded) {
            message(std::string(tr("Cannot open the offline world: ", "Не удалось открыть офлайн-мир: ")) + err);
            phase_ = Phase::Offline;   // fall back to the free-camera map flight
            return false;
        }
        // The offline server answers in the chosen language where the pack carries translations
        // (LTXT), English per entry otherwise. The UI pick is the chosen language; the converted
        // data's language (datapaths::currentLanguage) only differs for a UI-only pick or until a
        // restart, and offline texts are the server's to give, like online.
        {
            // Bundled open-source offline translations the converter copied in for the picked
            // language (lang/<locale>/offline_texts.ltxtz), merged over the pack's English.
            const std::string uiLocale = ui::languageCode(ui::g_lang);
            size_t merged = w3n::offline::loadLocalizedTextsFile(
                (datapaths::languageDir(uiLocale) + "/offline_texts.ltxtz").c_str(), offlineData_, ui::g_lang);
            if (!merged)
                merged = w3n::offline::loadLocalizedTextsFile(datapaths::dataFile("offline_texts.ltxtz").c_str(),
                                                              offlineData_, ui::g_lang);
            perf::event("offline world: bundled %s translations merged %u (total %u)", uiLocale.c_str(),
                        (unsigned)merged, (unsigned)offlineData_.locTextCount());
        }
        offlineDataKey_ = key;
    }
    offlineSession_.setup(&offlineData_, offlineSavePath().c_str(), ui::languageCode(ui::g_lang));
    offlineSession_.dialogueDisplayRace = streamerDisplayRace;
    // WoWVita step 4: the offline server asks the game for water (where the fishing bobber floats)
    offlineSession_.world().liquidLevel = [](float x, float y, float z, float* level) {
        LiquidHere lq;
        if (!streamerLiquidAt(x, y, z, &lq)) return false;
        *level = lq.level;
        return true;
    };
    // batch A: line of sight and walls from the game's collision (where it is loaded; elsewhere: in sight, no walls)
    offlineSession_.world().losFn = [this](float x1, float y1, float z1, float x2, float y2, float z2) {
        const w3n::offline::SimCost::Timer timed(offlineSession_.world().cost, w3n::offline::SimCost::Sight);
        return streamerLineOfSight(x1, y1, z1, x2, y2, z2);
    };
    // the walking map (NAVM): where creatures walk, as the vanilla server's movement maps have it
    offlineSession_.world().pathFn = [](const float from[3], const float to[3], std::vector<std::array<float, 3>>& out, bool* complete) {
        static std::vector<navwalk::Point> way;
        if (!navwalk::findPath({from[0], from[1], from[2]}, {to[0], to[1], to[2]}, way, complete)) return false;
        out.clear();
        for (const navwalk::Point& p : way) out.push_back({p.x, p.y, p.z});
        return true;
    };
    offlineSession_.world().wallFn = [this](float fx, float fy, float z, float* tx, float* ty) {
        const w3n::offline::SimCost::Timer timed(offlineSession_.world().cost, w3n::offline::SimCost::Walls);
        return streamerCollideMove(fx, fy, z, tx, ty);
    };
    // units walk on the game's ground (floors of buildings and terrain), not at the height they were spawned at
    static w3n::offline::SimCost* floorCost = nullptr;   // (the query is a plain function: it cannot carry this)
    floorCost = &offlineSession_.world().cost;
    offlineSession_.setGroundQuery([](float x, float y, float z, float* out) {
        const w3n::offline::SimCost::Timer timed(*floorCost, w3n::offline::SimCost::Floor);
        float g = 0;
        bool onF = false, held = false;
        if (!streamerFloorHeight(x, y, z + 1.0f, &g, &onF, &held) || held) return false;
        if (std::fabs(g - z) > 15.0f) return false;   // (nothing believable: keep the height)
        LiquidHere lq;   // swimmers stay at the surface, not on the bottom
        if (streamerLiquidAt(x, y, g, &lq) && lq.level > g + 1.5f) return false;
        *out = g;
        return true;
    });
    // parity sweep 4: and its kind (breath, deep-water fatigue, lava)
    offlineSession_.world().liquidInfo = [](float x, float y, float z, float* level, uint8_t* flags) {
        LiquidHere lq;
        if (!streamerLiquidAt(x, y, z, &lq)) return false;
        *level = lq.level;
        *flags = lq.flags;
        return true;
    };
    // WoWVita: alone by default; an (empty) offline_party.txt next to the save brings the four companions back
    offlineSession_.setParty(fileExists(savepaths::versionFile("offline_party.txt").c_str()));
    // WoWVita: the realm's rules (Settings > Realm; offline_realm.conf, or the old switch files before it exists)
    w3n::offline::realmLoad();
    offlineSession_.trace = [](const std::string& line) {
        offlineTrace("%s", line.c_str());
        // WoWVita: companion orders / hiring also go to the one run log (perf_events.txt)
        if (line.rfind(".dbg", 0) == 0) perf::event("dbg: %s", line.c_str());
        if (line.rfind("companion", 0) == 0 || line.rfind(".z", 0) == 0 || line.rfind("innkeeper", 0) == 0)
            perf::event("companions: %s", line.c_str());
        else if (line.rfind("cooldown", 0) == 0 || line.rfind("flight", 0) == 0 || line.rfind("quest", 0) == 0 || line.rfind("object use", 0) == 0 || line.rfind("cast ", 0) == 0)
            perf::event("offline %s", line.c_str());   // quest accepted / done / abandoned
    };
    offlineTrace("startOffline: setup done");
    if (!offlineSession_.open(err)) {
        // A6-18: only a genuinely unreadable save (every copy corrupt) is
        // quarantined. A save from a newer build, a card that cannot be read
        // right now, or missing world data leaves the save untouched and says
        // which it was — starting a fresh profile over a healthy save is the
        // data loss this guards against.
        using w3n::offline::OfflineOpenFailure;
        const OfflineOpenFailure cause = offlineSession_.openFailure();
        offlineTrace("startOffline: open failed cause=%d %s", (int)cause, err.c_str());
        if (cause == OfflineOpenFailure::NewerVersion) {
            message(tr("Your offline save was made by a newer version of the game, so this build cannot open it. "
                       "The save was left untouched; update the game to keep playing it.",
                       "Сохранение создано более новой версией игры, поэтому эта сборка не может его открыть. "
                       "Файл не тронут; обновите игру, чтобы продолжить."));
            return false;
        }
        if (cause == OfflineOpenFailure::Unavailable) {
            message(tr("The offline save could not be read right now (SD card full, removed or busy). "
                       "Nothing was changed; check the card and try again.",
                       "Сейчас не удалось прочитать сохранение (карта заполнена, извлечена или занята). "
                       "Ничего не изменено; проверьте карту и попробуйте ещё раз."));
            return false;
        }
        if (cause == OfflineOpenFailure::NoWorldData) {
            message(std::string(tr("Cannot open the offline world: ", "Не удалось открыть офлайн-мир: ")) + err);
            phase_ = Phase::Offline;
            return false;
        }
        // A corrupt save must not lock the player out: move every copy aside
        // (never over an earlier .corrupt copy — each is kept, numbered) and try
        // again. Before a fresh profile, a good legacy flat/root save gets its
        // chance: a corrupt destination must not shadow it forever.
        const std::string first = err;
        const std::string sp = offlineSavePath();   // (Lite: its own file, never the full game's)
        auto moveAsideUnique = [](const std::string& from, const std::string& base) {
            if (!savepaths::fileExists(from)) return;
            std::string to = base;
            for (int n = 1; savepaths::fileExists(to); ++n) to = base + "." + std::to_string(n);
            rename(from.c_str(), to.c_str());
        };
        moveAsideUnique(sp, sp + ".corrupt");
        moveAsideUnique(sp + ".bak", sp + ".corrupt.bak");
        moveAsideUnique(sp + ".bak2", sp + ".corrupt.bak2");
        moveAsideUnique(sp + ".bak3", sp + ".corrupt.bak3");
        moveAsideUnique(sp + ".session-bak", sp + ".corrupt.session-bak");
        moveAsideUnique(sp + ".tmp", sp + ".corrupt.tmp");
        if (savepaths::runningClassic()) {
            const std::string name = sp.substr(sp.rfind('/') + 1);
            savepaths::migrateSaveFile(sp, savepaths::saveFile(name));
            savepaths::migrateSaveFile(sp, "sdmc:/3ds/w3dproto/offline/" + name);
            savepaths::migrateSaveFile(sp + ".bak", savepaths::saveFile(name + ".bak"));
            savepaths::migrateSaveFile(sp + ".bak", "sdmc:/3ds/w3dproto/offline/" + name + ".bak");
        }
        if (!offlineSession_.open(err)) {
            offlineTrace("startOffline: open failed %s / %s", first.c_str(), err.c_str());
            message(std::string(tr("Offline profile: ", "Офлайн-профиль: ")) + first + " / " + err);
            phase_ = Phase::Offline;
            return false;
        }
        message(tr("The offline save was unreadable; a new profile was started (profile.w3d.corrupt kept).",
                   "Файл сохранения повреждён: создан новый профиль (profile.w3d.corrupt)."));
    } else if (!offlineSession_.openNotice().empty()) {
        // Restored from a backup generation: say so, plainly, before play.
        message(tr("The main offline save was unreadable, so an older backup copy was restored. "
                   "Progress since that backup may be missing.",
                   "Основной файл сохранения повреждён, поэтому восстановлена более старая резервная копия. "
                   "Прогресс после неё мог потеряться."));
    }
    offlineTrace("startOffline: open ok chars=%u", (unsigned)offlineSession_.characters().size());
    offlinePolicyLoaded_ = offlinePolicy_.load(offlineModelPath().c_str());
    offlineTrace("startOffline: model=%d", offlinePolicyLoaded_ ? 1 : 0);
    w3n::offline::setNeuralPolicy(offlinePolicyLoaded_ ? &offlinePolicy_ : nullptr);
    offline_ = true;
    streamerSetNavWanted(true);
    phase_ = Phase::CharSelect;
    busy_ = Busy::None;
    pending_ = Pending::None;
    wait_.clear();
    waitFixed_ = false;
    {   // /export files from the online mode become characters
        std::vector<std::string> imported;
        if (offlineSession_.importExports(&imported) > 0) {
            std::string m = tr("Imported from online: ", "Импортировано из онлайна: ");
            for (size_t i = 0; i < imported.size(); ++i) m += (i ? ", " : "") + imported[i];
            message(m);
            lastChar_ = imported[0];
        }
    }
    world_.offlineSetCharacters(offlineSession_.characters());
    ui_.character = 0;
    selectByName(lastChar_);
    offlineTrace("startOffline: mirrored=%u", (unsigned)world_.characters().size());
    ui_.touched();
    offlineTrace("startOffline: done");
    return true;
}

void LoginFlow::enterWorldOffline() {
    const auto& cs = world_.characters();
    if (ui_.character < 0 || ui_.character >= (int)cs.size()) return;
    offlineTrace("enterWorldOffline: %s", cs[(size_t)ui_.character].name.c_str());
    charName_ = cs[(size_t)ui_.character].name;
    charKey_ = makeCharKey(true, "", "", "", charName_, cs[(size_t)ui_.character].race, cs[(size_t)ui_.character].cls);
    game_.setExportIdentity(true, "", "", "");   // S4-B05: offline side files never merge with the online character's
    lastChar_ = charName_;
    saveConfig();
    phase_ = Phase::EnteringWorld;
    wait_ = ui::tr("Entering world...", "Вход в мир...");
    waitFixed_ = true;
}

void LoginFlow::leaveOffline() {
    std::string saveErr;
    bool saved = true;
    if (offline_ && phase_ == Phase::InWorld) {
        saved = offlineSession_.leaveWorld(&saveErr);   // S6-D08: reported below, not swallowed
        game_.detach();
        world_.packetSink = nullptr;
        offlineSession_.setSink(nullptr);
    }
    w3n::offline::setNeuralPolicy(nullptr);
    offlinePolicyLoaded_ = false;
    offline_ = false;
    streamerSetNavWanted(false);
    navwalk::clear();
    world_.offlineSetCharacters(std::vector<w3n::Character>());
    phase_ = Phase::Menu;
    wait_.clear();
    waitFixed_ = false;
    busy_ = Busy::None;
    if (!saved)
        message(std::string(ui::tr("Your offline progress could not be saved (",
                                   "Не удалось сохранить офлайн-прогресс (")) +
                saveErr +
                ui::tr("). Progress since the last successful save may be lost; check the SD card.",
                       "). Прогресс после последнего успешного сохранения мог потеряться; проверьте карту."));
}

void LoginFlow::loadDataTables() {
    if (game_.tooltipItemSets.empty()) game_.loadTooltipItemSets(datapaths::dataFile("safelocs.txt").c_str());
    game_.spellNames.load(datapaths::dataFile("spells.txt").c_str());   // optional, from w3dconv
    if (!game_.factions.loaded()) game_.factions.load(datapaths::dataFile("factions.txt").c_str());
    if (!game_.talents.loaded()) game_.talents.load(datapaths::dataFile("talents.txt").c_str());
    if (!game_.spellDesc.loaded()) game_.spellDesc.load(datapaths::dataFile("spelldesc.bin").c_str());
    perf::event("data: spells.txt %u spells (%u cast times, %u cooldowns), spelldesc.bin %u descriptions",   // WoWVita
                (unsigned)game_.spellNames.size(), (unsigned)game_.spellNames.castMsCount(), (unsigned)game_.spellNames.cooldownCount(),
                (unsigned)game_.spellDesc.size());
    if (!game_.skills.loaded()) game_.skills.load(datapaths::dataFile("skills.txt").c_str());
    if (!game_.recipes.loaded()) game_.recipes.load(datapaths::dataFile("recipes.txt").c_str());
    if (!game_.taxiTable.loaded()) game_.taxiTable.load(datapaths::dataFile("taxi.txt").c_str());
    if (!game_.locks.loaded()) game_.locks.load(datapaths::dataFile("locks.txt").c_str());
    if (!game_.areaTriggers.loaded()) game_.areaTriggers.load(datapaths::dataFile("areatriggers.txt").c_str());
    if (!game_.emotes.loaded()) game_.emotes.load(datapaths::dataFile("emotes.txt").c_str());
    game_.objects.setTransportsFile(datapaths::dataFile("transports.txt").c_str());
}

// ----------------------------------------------------------------- the network
void LoginFlow::network() {
    if (offline_) { networkOffline(); return; }
    using ui::tr;
    w3n::ClientVersion ver = turtle_ ? w3n::ClientVersion::turtle() : w3n::ClientVersion();
    ver.authProtocol = (uint8_t)protocol_;
    // 7.18: the game language the server localizes quests, NPC names and gossip by. The converter's glue.txt carries the
    // one it was built with; an older pack of a vanilla client falls back to the interface language (Settings > Interface
    // > Language). A Turtle client keeps its own enUS unless glue.txt names a language.
    const std::string& gameLocale = texts_.gameLocale();
    ver.locale = !gameLocale.empty() ? gameLocale : (turtle_ ? std::string("enUS") : std::string(ui::languageCode(ui::g_lang)));
    if (pending_ == Pending::Auth) {   // the "Connecting..." dialog was drawn last frame
        pending_ = Pending::None;
        bool ok = auth_.start(server_, account_, password_, ver);
        std::fill(password_.begin(), password_.end(), '\0');
        password_.clear();
        if (!ok) { message(auth_.error()); phase_ = Phase::Menu; return; }
        phase_ = Phase::Authenticating;   // (6.55: "Connecting..." stays up until the server answers; Cancel works meanwhile)
    } else if (pending_ == Pending::World) {
        pending_ = Pending::None;
        const w3n::Realm& r = auth_.realms()[(size_t)ui_.realm];
        if (!world_.start(r.address, auth_.account(), auth_.sessionKey(), ver)) {
            message(world_.error());
            phase_ = Phase::RealmSelect;
            return;
        }
        phase_ = Phase::WorldConnecting;
        model_.realmName = r.name;
    }
    switch (phase_) {
        case Phase::Authenticating:
            auth_.update();
            if (auth_.state() == w3n::AuthClient::State::Failed) { message(auth_.error()); phase_ = Phase::Menu; }
            else if (auth_.state() == w3n::AuthClient::State::Connecting) {}
            else if (auth_.state() != w3n::AuthClient::State::Done) wait_ = tr("Authenticating...", "Проверка учётной записи...");
            else {
                wait_.clear();
                phase_ = Phase::RealmSelect;
                ui_.realm = 0;
                const auto& rs = auth_.realms();
                for (size_t i = 0; i < rs.size(); ++i)
                    if (rs[i].name == lastRealm_) ui_.realm = (int)i;
                // Straight to the realm played last, as the game does — but only the
                // exact endpoint picked before (name and address). A realm that is
                // merely the only one listed, or one reusing the saved name at a
                // different address, is shown in the list for the player to pick.
                bool known = false;
                for (size_t i = 0; i < rs.size(); ++i) {
                    if (rs[i].name == lastRealm_ && rs[i].address == lastRealmAddress_ &&
                        !(rs[i].flags & 0x02)) {
                        ui_.realm = (int)i;
                        known = true;
                    }
                }
                if (known) act(GlueAction::RealmAccept);
            }
            break;
        case Phase::WorldConnecting:
            world_.update();
            if (world_.state() == w3n::WorldClient::State::Failed) { message(world_.error()); phase_ = Phase::RealmSelect; }
            else if (world_.state() == w3n::WorldClient::State::InQueue) {
                char b[96];
                snprintf(b, sizeof b, "%s %u", tr("Position in queue:", "Место в очереди:"), (unsigned)world_.queuePosition());
                wait_ = b;
            } else if (world_.state() == w3n::WorldClient::State::CharSelect) {
                wait_.clear();
                phase_ = Phase::CharSelect;
                ui_.character = 0;
                selectByName(lastChar_);
            } else if (world_.state() != w3n::WorldClient::State::Connecting) {   // (6.55: "Connecting to ..." until then)
                wait_ = tr("Retrieving character list...", "Получение списка персонажей...");
            }
            break;
        case Phase::CharSelect:
        case Phase::CharCreate: {
            world_.update();
            if (world_.state() == w3n::WorldClient::State::Failed) {
                message(std::string(tr("Disconnected: ", "Соединение потеряно: ")) + world_.error());
                phase_ = Phase::Menu;
                break;
            }
            int r = world_.takeCreateResult();
            if (r >= 0 && busy_ == Busy::Create) {
                if (r == w3n::CHAR_CREATE_SUCCESS) {
                    selectAfterList_ = ui_.create.name;
                    busy_ = Busy::List;
                    wait_ = tr("Retrieving character list...", "Получение списка персонажей...");
                } else {
                    message(w3n::charCreateResultText((uint8_t)r));
                }
            }
            r = world_.takeDeleteResult();
            if (r >= 0 && busy_ == Busy::Delete) {
                if (r == w3n::CHAR_DELETE_SUCCESS) {
                    busy_ = Busy::List;
                    selectAfterList_.clear();
                    ui_.character = 0;
                } else {
                    message(w3n::charDeleteResultText((uint8_t)r));
                }
            }
            if (busy_ == Busy::List && world_.state() == w3n::WorldClient::State::CharSelect) {
                busy_ = Busy::None;
                wait_.clear();
                waitFixed_ = false;
                phase_ = Phase::CharSelect;
                if (!selectAfterList_.empty()) selectByName(selectAfterList_);
                selectAfterList_.clear();
                ui_.touched();
            }
            if ((busy_ == Busy::Create || busy_ == Busy::Delete) && w3n::nowMs() - waitSince_ > 15000)
                message(tr("The server did not answer.", "Сервер не ответил."));
            break;
        }
        case Phase::EnteringWorld:
            world_.update();
            if (world_.state() == w3n::WorldClient::State::Failed) {
                message(world_.error());
                phase_ = Phase::Menu;
            } else if (world_.state() == w3n::WorldClient::State::InWorld) {
                wait_.clear();
                sessionT0_ = w3n::nowMs();
                if (logOn_ && log_.open("sdmc:/3ds/w3dproto/session.w3dl")) {
                    // LOGIN_VERIFY_WORLD is consumed by WorldClient: keep a copy for replays.
                    w3n::Writer w;
                    const float* p = world_.position();
                    w.u32(world_.mapId());
                    w.f32(p[0]); w.f32(p[1]); w.f32(p[2]); w.f32(world_.orientation());
                    log_.write(0, 0, 0x236, w.b);
                    game_.tap = [this](uint32_t ms, int dir, uint16_t op, const w3n::Bytes& d) { log_.write(ms, dir, op, d); };
                } else {
                    game_.tap = nullptr;
                }
                loadDataTables();
                game_.localWorld = false;
                game_.attach(world_, sessionMs());
                phase_ = Phase::InWorld;
                entered_ = true;
            }
            break;
        case Phase::InWorld:
            world_.update();   // keep-alive pings, drain server packets
            if (world_.state() == w3n::WorldClient::State::Failed) {
                game_.detach();
                log_.close();
                logoutPending_ = false;
                message(std::string(tr("Disconnected: ", "Соединение потеряно: ")) + world_.error());
                phase_ = Phase::Menu;
            } else if (logoutPending_) {
                const auto st = world_.state();
                if (world_.takeLogoutRefused()) {   // in combat, for example
                    logoutPending_ = false;
                    game_.addSystem(tr("You can't log out now.", "Сейчас нельзя выйти."), sessionMs());
                } else if (st == w3n::WorldClient::State::CharSelect) {   // the list is here: the character screen
                    logoutPending_ = false;
                    game_.detach();
                    log_.close();
                    wait_.clear();
                    waitFixed_ = false;
                    busy_ = Busy::None;
                    pending_ = Pending::None;
                    phase_ = Phase::CharSelect;
                    ui_.character = 0;
                    selectByName(charName_);
                    ui_.touched();
                } else if (st == w3n::WorldClient::State::Done) {   // the server did not answer in time
                    logoutPending_ = false;
                    game_.detach();
                    log_.close();
                    message(tr("The server did not answer.", "Сервер не ответил."));
                    phase_ = Phase::Menu;
                }
            }
            break;
        default:
            break;
    }
}

// ----------------------------------------------------------------- offline session driver
void LoginFlow::networkOffline() {
    using ui::tr;
    switch (phase_) {
        case Phase::EnteringWorld: {
            offlineTrace("networkOffline: entering world");
            const auto& cs = world_.characters();
            if (ui_.character < 0 || ui_.character >= (int)cs.size()) {
                message(tr("No character selected.", "Персонаж не выбран."));
                phase_ = Phase::CharSelect;
                break;
            }
            const w3n::Character& c = cs[(size_t)ui_.character];
            sessionT0_ = w3n::nowMs();
            float pos[3] = {0, 0, 0};
            float o = 0;
            if (!offlineSession_.enterWorld(c.guid, 0, pos, &o)) {
                offlineTrace("networkOffline: enterWorld failed");
                message(tr("The offline character could not enter the world.", "Персонаж не смог войти в мир."));
                phase_ = Phase::CharSelect;
                break;
            }
            offlineTrace("networkOffline: world reset at %.1f %.1f %.1f", pos[0], pos[1], pos[2]);
            // The same logical message boundary as a network session: CMSG out, SMSG in.
            world_.packetSink = [this](uint16_t op, const w3n::Bytes& d) {
                offlineSession_.onClientPacket(op, d, sessionMs());
            };
            offlineSession_.setSink([this](uint16_t op, const w3n::Bytes& d) {
                if (op == 0x0FA) world_.receiveCinematic(d); // SMSG_TRIGGER_CINEMATIC: session-level packet
                game_.handle(op, d, sessionMs());
            });
            world_.beginOffline(c.guid, offlineSession_.characters(), offlineSession_.mapId(), pos, o);
            offlineTrace("networkOffline: beginOffline map=%u", offlineSession_.mapId());
            loadDataTables();
            offlineTrace("networkOffline: tables loaded");
            game_.tap = nullptr;
            game_.localWorld = true;
            game_.attach(world_, 0);
            offlineTrace("networkOffline: attached");
            offlineSimTicks_ = offlineSimMaxTicks_ = 0;
            offlineFrames_ = 0;
            offlineReportMs_ = sessionMs();
            {
                const w3n::offline::WorldData* d = offlineSession_.world().data();
                perf::event("offline: pack '%s', map %u | %u creatures, %u spawns, %u items, %u spells | policy %d",
                            d ? d->name.c_str() : "?", offlineSession_.mapId(),
                            d ? (unsigned)d->creatures.size() : 0u, d ? (unsigned)d->spawns.size() : 0u,
                            d ? (unsigned)d->items.size() : 0u, d ? (unsigned)d->spells.size() : 0u,
                            offlinePolicyLoaded_ ? 1 : 0);
            }
            phase_ = Phase::InWorld;
            wait_.clear();
            waitFixed_ = false;
            entered_ = true;
            break;
        }
        case Phase::InWorld: {
            // Fixed-step simulation, bot director, packets and (optionally) the tiny policy.
            const uint64_t t0 = svcGetSystemTick();
            if (!prof::off(prof::kOffServer)) {
                syncNavTiles();   // (what a path may cross: the tiles in memory now)
                offlineSession_.update(sessionMs());
            }   // (the floor test stands without it for a few seconds)
            const uint64_t dt = svcGetSystemTick() - t0;
            offlineSimTicks_ += dt;
            if (dt > offlineSimMaxTicks_) offlineSimMaxTicks_ = dt;
            ++offlineFrames_;
            if (sessionMs() - offlineReportMs_ >= 1000) {
                const double avg = offlineFrames_ ? (double)offlineSimTicks_ * 1000.0 / (double)SYSCLOCK_ARM11 / (double)offlineFrames_ : 0.0;
                const double mx = (double)offlineSimMaxTicks_ * 1000.0 / (double)SYSCLOCK_ARM11;
                int used = 0;
                for (int i = 0; i < w3n::offline::kMaxEntities; ++i) {
                    const w3n::offline::Entity* e = offlineSession_.world().byIndex(i);
                    if (e && e->used) ++used;
                }
                perf::event("offline: %u frames, sim avg %.2f ms max %.2f ms | %u packets in / %u out | %d entities | policy %d",
                            offlineFrames_, avg, mx, offlineSession_.stats.packetsIn, offlineSession_.stats.packetsOut, used,
                            offlinePolicyLoaded_ ? 1 : 0);
                {   // where it went (ms in all over those frames, the longest single call, calls); creatures are inside step; sight, paths,
                    // walls (collision tests) and floor searches lie mostly inside creatures, and overlap (a path asks the walls)
                    auto& k = offlineSession_.world().cost;
                    using C = w3n::offline::SimCost;
                    static const char* const kName[C::Parts] = {"step", "creatures", "sight", "paths", "companions", "walls", "floor"};
                    char line[384];
                    int at = 0;
                    for (int i = 0; i < C::Parts && at < (int)sizeof line - 1; ++i)
                        at += snprintf(line + at, sizeof line - at, "%s%s %.1f (max %.1f, %u)", i ? " | " : "", kName[i], k.us[i] / 1000.0, k.worst[i] / 1000.0, k.n[i]);
                    perf::event("offline parts: %s", line);
                    k = C();
                }
                offlineSimTicks_ = offlineSimMaxTicks_ = 0;
                offlineFrames_ = 0;
                offlineReportMs_ = sessionMs();
            }
            break;
        }
        default:
            break;
    }
}

// ----------------------------------------------------------------- the screens
void LoginFlow::fillModel() {
    switch (phase_) {
        case Phase::Menu: case Phase::Authenticating: model_.screen = GlueScreen::Login; break;
        case Phase::RealmSelect: model_.screen = GlueScreen::RealmList; break;
        case Phase::WorldConnecting:
            model_.screen = world_.state() == w3n::WorldClient::State::CharSelect ? GlueScreen::CharSelect : GlueScreen::RealmList;
            break;
        case Phase::CharSelect: case Phase::EnteringWorld: model_.screen = GlueScreen::CharSelect; break;
        case Phase::CharCreate: model_.screen = GlueScreen::CharCreate; break;
        default: break;
    }
    model_.server = server_;
    model_.account = account_;
    model_.havePassword = !password_.empty();
    model_.protocol = protocol_;
    model_.turtle = turtle_;
    glue::setTurtle(turtle_);
    model_.packetLog = logOn_;
    model_.wait = wait_;
    model_.waitFixed = waitFixed_;
    model_.realms = &auth_.realms();
    model_.chars = &world_.characters();
    model_.texts = &texts_;
    model_.offline = offline_;
    model_.gameVersion = gameVersion_;
    model_.classicData = classicData_;
    model_.wrathData = wrathData_;
    model_.classicSupported = gamever::profile(W3D_GAME_CLASSIC)->supportedInBuild;
    model_.wrathSupported = gamever::profile(W3D_GAME_WRATH)->supportedInBuild;
    model_.offlineSupported = gamever::profile((uint32_t)gameVersion_) &&
                              gamever::profile((uint32_t)gameVersion_)->offlineSupported;
    // Follow ui::g_lang again if the language changed elsewhere since the pick (Settings in-game);
    // a ptBR pick still shows as ptBR while setLanguage clamps its table load (merge point).
    if (language_ >= 0 && ui::g_lang != std::min(language_, ui::kLangCount - 1)) { language_ = -1; languageCode_.clear(); }
    model_.language = language_ >= 0 ? language_ : ui::g_lang;
    model_.languageCode = languageCode_.empty() ? ui::languageCode(model_.language) : languageCode_;   // the picker is the UI language; the data language may differ (UI-only pick)
    model_.languages = languageOptions_;
    if (phase_ == Phase::CharCreate) {   // the choices of the chosen race / sex, from its CHRS entry
        const uint8_t* blob = nullptr;
        uint32_t size = 0;
        const int st = streamerCharInfo(ui_.create.race, ui_.create.sex, &blob, &size);
        model_.appearanceKnown = st == 1;
        if (st == 1) {
            glue::appearanceFrom(blob, size, ui_.create.skin, ui_.create.hairStyle, model_.appearance);
            if (lookPending_) {   // as the game: a new character starts with a random look
                ui_.randomize(model_);
                glue::appearanceFrom(blob, size, ui_.create.skin, ui_.create.hairStyle, model_.appearance);
                lookPending_ = false;
            }
            ui_.clampLook(model_.appearance);
            glue::appearanceFrom(blob, size, ui_.create.skin, ui_.create.hairStyle, model_.appearance);   // after the clamp
        }
    }
}

bool LoginFlow::update(u32 down, u32 held, bool touching, int tx, int ty, float dt) {
    if (phase_ == Phase::Offline) return false;
    network();
    if (phase_ == Phase::InWorld) return false;
    fillModel();
    GlueInput in;
    in.down = down;
    in.held = held;
    in.touching = touching;
    in.touchDown = touching && !touchWas_;
    touchWas_ = touching;
    in.tx = tx;
    in.ty = ty;
    in.dt = dt;
    const GlueAction a = ui_.update(model_, in);
    if (a != GlueAction::None) {
        act(a);
        fillModel();
    }
    if (phase_ == Phase::Offline || phase_ == Phase::InWorld) return false;
    ui_.buildTop(top_, model_);
    ui_.buildBottom(bottom_, model_);
    return true;
}

LoginFlow::Scene LoginFlow::scene() const {
    Scene s;
    const auto& cs = world_.characters();
    if (phase_ == Phase::CharCreate) {
        const GlueCreate& c = ui_.create;
        s.id = c.race;
        s.character = true;
        s.look = W3dLook{c.race, c.sex, c.skin, c.face, c.hairStyle, c.hairColor, c.facial};
        uint32_t disp[19];
        uint8_t inv[19];
        if (texts_.outfit(c.race, c.cls, c.sex, disp, inv))
            for (int k = 0; k < W3D_EQ_SLOTS && k < 19; ++k) { s.equip[k] = disp[k]; s.equipInv[k] = inv[k]; }
        s.yaw = ui_.modelYaw;
    } else if ((phase_ == Phase::CharSelect || phase_ == Phase::EnteringWorld) && model_.screen == GlueScreen::CharSelect) {
        if (ui_.character >= 0 && ui_.character < (int)cs.size()) {
            const w3n::Character& c = cs[(size_t)ui_.character];
            s.id = c.race;
            s.character = true;
            s.look = W3dLook{c.race, c.gender, c.skin, c.face, c.hairStyle, c.hairColor, c.facialHair};
            for (int k = 0; k < W3D_EQ_SLOTS; ++k) { s.equip[k] = c.equipDisplay[k]; s.equipInv[k] = c.equipInv[k]; }
            s.yaw = ui_.modelYaw;
        } else {
            s.id = 1;   // an empty list: the human scene without anyone
        }
    }
    return s;
}

bool LoginFlow::requestCharacterList() {
    if (offline_) {
        if (phase_ != Phase::InWorld) return false;
        std::string saveErr;
        const bool saved = offlineSession_.leaveWorld(&saveErr);   // S6-D08
        game_.detach();
        world_.packetSink = nullptr;
        offlineSession_.setSink(nullptr);
        world_.offlineSetCharacters(offlineSession_.characters());
        phase_ = Phase::CharSelect;
        ui_.character = 0;
        selectByName(charName_);
        ui_.touched();
        if (!saved)
            message(std::string(ui::tr("Your offline progress could not be saved (",
                                       "Не удалось сохранить офлайн-прогресс (")) +
                    saveErr +
                    ui::tr("). Progress since the last successful save may be lost; check the SD card.",
                           "). Прогресс после последнего успешного сохранения мог потеряться; проверьте карту."));
        return false;   // no server-side logout timer in offline mode
    }
    if (phase_ != Phase::InWorld || logoutPending_ || world_.state() != w3n::WorldClient::State::InWorld) return false;
    game_.mover.stopAll(sessionMs());
    game_.update(sessionMs());   // the stop packets leave before the request
    world_.logout(true);
    logoutPending_ = true;
    return true;
}

void LoginFlow::cancelLogout() {
    if (logoutPending_ && world_.cancelLogout()) logoutPending_ = false;
}

void LoginFlow::shutdown() {
    w3n::offline::setNeuralPolicy(nullptr);
    if (offline_) {
        if (phase_ == Phase::InWorld) {
            offlineSession_.leaveWorld();
            game_.detach();
            world_.packetSink = nullptr;
        }
        offline_ = false;
        log_.close();
        world_.close();
        auth_.close();
        w3n::netShutdown();
        return;
    }
    if (world_.state() == w3n::WorldClient::State::InWorld) {
        game_.mover.stopAll(sessionMs());
        game_.update(sessionMs());
        game_.detach();
        world_.logout();
        u64 until = osGetTime() + 1000;   // give the request a moment to leave
        while (osGetTime() < until) { world_.update(); svcSleepThread(10 * 1000000LL); }
    }
    log_.close();
    world_.close();
    auth_.close();
    w3n::netShutdown();
}
