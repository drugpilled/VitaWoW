// login.hpp — log into a vanilla server from the 3DS (stage 4), through the original client's screens (stage 5.29):
// login, realm list, character list and creation (glue_ui.cpp draws them, this class does what they ask: the network and
// the software keyboard). While the screens are up they own both screens and the buttons; main.cpp draws their 3D scene
// (scene()) and the two draw lists.
#pragma once
#include <3ds.h>

#include <string>

#include "client.hpp"
#include "game.hpp"
#include "glue_data.hpp"
#include "glue_ui.hpp"
#include "offline/offline_data.hpp"
#include "offline/offline_nn.hpp"
#include "offline/offline_server.hpp"
#include "w3d_character.h"

class LoginFlow {
public:
    enum class Phase { Menu, Authenticating, RealmSelect, WorldConnecting, CharSelect, CharCreate, EnteringWorld, InWorld,
                       Offline };

    void init();                       // loads sdmc:/3ds/w3dproto/login.cfg and glue.txt
    // Which game versions' data startup found, and which one is running (docs/GAME_VERSIONS.md):
    // drives the login-screen picker above Changelog and the session's per-system protocols.
    void setGameVersions(bool classicData, bool wrathData, int runningVersion);
    // A non-fatal startup notice (shadowed classic/, preference fallback, ...): shown as a
    // login-screen message once, so it is seen instead of only logged.
    void showStartupNotice(const std::string& text);
    // The login-screen language picker: true once per pick, with the UI language index and the
    // locale code chosen. The pick is already applied (ui::setLanguage, so the login chrome
    // re-rendered in it); main.cpp persists it to pad.txt and, when that language's converted
    // data is installed, saves it as the whole-game language for the next start.
    bool takeLanguageChange(int& lang, std::string& code) {
        if (!languagePending_) return false;
        languagePending_ = false;
        lang = language_;
        code = languageCode_;
        return true;
    }
    // The languages the picker offers: every UI language, dataInstalled set from the real
    // installed converted languages (main.cpp). Empty (the default) = the built-in UI languages. The
    // caller keeps the vector alive; login.cpp only points the model at it.
    void setLanguageOptions(const std::vector<GlueLanguageOption>* options) { languageOptions_ = options; }
    // This frame's buttons and touch. Returns true while the login screens own the screens and the buttons.
    bool update(u32 down, u32 held, bool touching, int tx, int ty, float dt);
    void shutdown();                   // sends logout, closes sockets
    bool quitRequested() const { return quit_; }

    Phase phase() const { return phase_; }
    bool glueActive() const { return phase_ != Phase::InWorld && phase_ != Phase::Offline; }
    // The screens' draw lists (rebuilt by update) and a counter that changes whenever the touch screen must be redrawn.
    const HudList& glueTop() const { return top_; }
    const HudList& glueBottom() const { return bottom_; }
    uint32_t glueRevision() const { return ui_.revision(); }
    // What the 3D scene behind the top screen shows: a GLUE scene id (W3D_GLUE_MAINMENU or a race) and maybe a character.
    struct Scene {
        uint32_t id = W3D_GLUE_MAINMENU;
        bool character = false;
        W3dLook look{};
        uint32_t equip[W3D_EQ_SLOTS] = {};
        uint8_t equipInv[W3D_EQ_SLOTS] = {};
        float yaw = 0;                 // turned by L / R (added to the scene's facing)
    };
    Scene scene() const;
    void setSceneDrawn(bool drawn) { model_.sceneDrawn = drawn; }

    bool justEnteredWorld() { bool v = entered_; entered_ = false; return v; }
    // Server position == render position (see WoWee core/coordinates.hpp).
    const float* worldPosition() const { return world_.position(); }
    float orientation() const { return world_.orientation(); }
    uint32_t mapId() const { return offlineWorld() && game_.mapId() ? game_.mapId() : world_.mapId(); }   // (offline: SMSG_NEW_WORLD only reaches the game session - the zone and the map followed the first continent otherwise)
    const glue::Texts& glueTexts() const { return texts_; }   // glue.txt: GlueStrings, zone names
    const w3n::Timings& authTimings() const { return auth_.timings(); }
    const w3n::Timings& worldTimings() const { return world_.timings(); }
    uint32_t latencyMs() const { return world_.lastLatencyMs(); }
    const w3n::WorldClient& worldClient() const { return world_; }
    w3n::WorldClient& worldClientMut() { return world_; }   // 7.04: the intro cinematics (playCinematics, completeCinematic)
    uint64_t bytesReceived() const { return world_.bytesReceived(); }
    size_t opcodesSeen() const { return world_.opcodeCounts().size(); }
    const std::string& characterName() const { return charName_; }
    // Scoped identity for per-character saved UI state (char_key.hpp, issue #151): mode/server/realm/
    // account/name/race/class, never the name alone.
    const std::string& characterKey() const { return charKey_; }
    bool online() const { return phase_ == Phase::InWorld; }
    // The Offline flow: one local realm/profile, four companions, no sockets. When Offline was chosen
    // and the world is entered, phase() is InWorld like an online session so the existing rendering,
    // UI, camera and combat consumers all keep working unchanged.
    bool offlineMode() const { return offline_ && phase_ != Phase::Offline; }
    bool offlineWorld() const { return offline_ && phase_ == Phase::InWorld; }
    // WoWVita step 4: where the character stands (fishing: the area's / zone's fish and skill)
    void noteArea(uint32_t area, uint32_t zone, bool (*areaAt)(float, float, uint32_t*, uint32_t*) = nullptr) {
        if (!offlineWorld()) return;
        if (areaAt && !offlineSession_.world().areaAtFn) offlineSession_.world().areaAtFn = areaAt;   // (the fishing bobber's area)
        offlineSession_.world().areaId = area;
        offlineSession_.world().zoneId = zone;
    }
    bool offlineHome() { return offlineWorld() && offlineSession_.emergencyHome(); }   // WoWVita: /unstuck home, offline
    std::string offlineCompanionStatus() const { return offlineWorld() ? offlineSession_.companionStatus() : std::string(); }   // WoWVita
    // The START menu's "Characters": log out on the server (its timer runs outside inns; the character stays in the world
    // until it ends) and come back to the character list on the same connection. False when not possible now.
    bool requestCharacterList();
    bool logoutPending() const { return logoutPending_; }
    void cancelLogout();                   // the player moved: the timer is cancelled
    // Stage 5: in-world session (objects, own movement). Valid while online().
    w3n::GameSession& game() { return game_; }
    uint32_t sessionMs() const { return (uint32_t)(w3n::nowMs() - sessionT0_); }
    bool logging() const { return logOn_; }

private:
    void saveConfig();
    bool editText(const char* hint, std::string& value, bool password, int maxLen = 64);
    void message(const std::string& text);
    void act(GlueAction a);
    void network();
    void fillModel();
    void enterWorld();
    void selectByName(const std::string& name);
    // ---- offline
    bool startOffline();               // load the pack/profile and open the local character list
    void enterWorldOffline();
    void networkOffline();
    void leaveOffline();               // save and return to the main menu
    void loadDataTables();             // spells.txt, factions.txt, ... (shared with the online path)

    Phase phase_ = Phase::Menu;
    std::string server_ = "127.0.0.1:3724", account_, password_, charName_, charKey_, lastRealm_, lastRealmAddress_, lastChar_;
    int protocol_ = 3;
    bool turtle_ = false;   // 6.58: log in as the Turtle WoW 1.18.1 client (build 7272; world 5875)
    int gameVersion_ = 1;   // running version: 1 classic, 2 Wrath (chosen once at startup)
    int language_ = -1;     // language picker: -1 = follow ui::g_lang (pad.txt at startup), else the pick
    std::string languageCode_;   // the pick's locale code (whole-game selection)
    bool languagePending_ = false;   // a pick main.cpp has not persisted to pad.txt yet
    const std::vector<GlueLanguageOption>* languageOptions_ = nullptr;   // see setLanguageOptions
    bool classicData_ = true, wrathData_ = false;
    bool logOn_ = false;           // login.cfg "log=1": record packets to session.w3dl
    std::string preservedCfg_;     // unknown keys / comments / duplicates from login.cfg, written back verbatim
    bool offline_ = false;         // the Offline local session is active
    w3n::offline::OfflineSession offlineSession_;
    w3n::offline::WorldData offlineData_;
    std::string offlineDataKey_;   // what offlineData_ was read from (empty: nothing to reuse)
    w3n::offline::NeuralPolicy offlinePolicy_;
    bool offlinePolicyLoaded_ = false;
    // Offline M8 measurements: time spent in OfflineSession::update, reported to the perf log once a second.
    uint64_t offlineSimTicks_ = 0, offlineSimMaxTicks_ = 0;
    uint32_t offlineFrames_ = 0, offlineReportMs_ = 0;
    uint64_t sessionT0_ = 0;
    w3n::GameSession game_;
    w3n::PacketLog log_;
    bool entered_ = false, quit_ = false;
    bool logoutPending_ = false;    // CMSG_LOGOUT_REQUEST sent for the character list
    w3n::AuthClient auth_;
    w3n::WorldClient world_;
    // the screens
    GlueUi ui_;
    GlueModel model_;
    glue::Texts texts_;
    HudList top_, bottom_;
    enum class Pending { None, Auth, World };   // a blocking connect runs one frame after its dialog is shown
    Pending pending_ = Pending::None;
    std::string wait_;
    bool waitFixed_ = false;
    uint64_t waitSince_ = 0;
    enum class Busy { None, Create, Delete, List };
    Busy busy_ = Busy::None;
    std::string selectAfterList_;   // the character to choose once the list arrives (a new one)
    bool touchWas_ = false;
    bool lookPending_ = false;      // a new creation: a random look once the race's choices are known
};
