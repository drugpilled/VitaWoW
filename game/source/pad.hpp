// pad.hpp — controller schemes: turns the buttons and sticks into game intents. Pure logic
// (only the KEY_* bits), so the PC test drives it with a stub. Buttons are named by their
// places (A right, B bottom, X top, Y left; the Vita's Circle/Cross/Triangle/Square in the
// usual layout, swapped where the system enter button is Circle - platform_vita.cpp maps
// that before this code sees it).
//
// Vita scheme (W3D_COMPAT, the supported one):
//   left stick   move (past runThreshold = run, less = walk; face movement or strafe per setting).
//   right stick  camera; while a targeting mode is held it aims the target ring instead.
//   face buttons, no set active: Cross jump / swim up (held), Circle cancel, Square interact
//                (held alone about a second: auto-run, never in a window), Triangle tap cycles
//                enemies, held clears the target. Simultaneous presses have one meaning:
//                Circle, then Cross, then Square, then the D-pad slot.
//   D-pad        action slots 0..3 of set 0.
//   L / R / L+R  held (or tapped, with toggle modifiers): sets 1 / 2 / 3 on D-pad + face
//                buttons, 28 bindable slots in all. In a window Circle still goes back or
//                closes it (main.cpp), unless a bind is armed.
//   rear pad     optional L2/R2 (top quadrants) and L3/R3 (bottom) key sections, each its
//                own settings toggle, hold or toggle with the same setting as the shoulders.
//                A quadrant pressed under SELECT is SELECT's chord and forms no section.
//   SELECT       tap: the target's context menu / reopen the last menu window. SELECT +
//                D-pad left/right turns menu tabs. Chord buttons act for SELECT only, and
//                stay dead while held after it lets go.
//   START        the main menu; START+anything is START's alone, and so is anything
//                pressed while START is held - held buttons stay dead until re-pressed.
//   Held through navigation, a bind or a modal notice, a button is dead until it is
//   let go and pressed again (suppressHeld / cancelTransient).
//   Triangle with a window open and no set/section active enters button navigation
//   (main.cpp owns that; this file only reports the intents).
// The legacy schemes below the Vita path (New/Old 3DS layouts) are kept for the PC tests
// and old pad.txt files; the Vita normalises them away on load.
#pragma once
#include <3ds.h>
#include <stdint.h>

#include <string>

enum class PadScheme : uint8_t { New3DS = 0, Old3DS = 1 };

struct PadConfig {
    PadScheme scheme = PadScheme::New3DS;
    float stickDead = 0.12f;          // fraction of the full stick throw
    float runThreshold = 0.5f;        // New 3DS "Stick Run Threshold"
    float backThreshold = 0.6f;       // legacy pad.txt key, kept so old files round-trip; since #339 any pull back backpedals
    bool faceMovement = true;         // true: character faces stick direction; false: strafe mode, faces camera, right stick turns (#339)
    bool cameraFollow = false;        // WoWVita (#339): camera stays behind the character (pad.txt 'camfollow'; off by default)
    bool toggleModifiers = false;     // New 3DS "HUD Modifier, Press to Toggle": tap ZL/ZR instead of holding
#if defined(W3D_COMPAT)
    int l2r2 = 2;
#else
    int l2r2 = 0;                     // WoWVita: L2 / R2 from 0 the touch buttons over the bars, 1 the rear touchpad, 2 L / R
                                      // (then targeting is by tapping the world)
#endif
    float uiScale = 1.0f;             // WoWVita: size of the in-world HUD, 0.6..1.2 (Settings > Interface > UI scale)
    bool tapClear = false;            // WoWVita: a tap on empty ground / sky clears the target (off by default: finicky touch screens)
    bool tapPortrait = true;          // WoWVita: a tap on your own portrait targets yourself
    bool compass = false, compassQuest = true;
    bool minimap = true;              // WoWVita: the minimap at the top right
    float minimapZoom = 1.0f;         // WoWVita: minimap zoom (pad.txt 'minizoom', 0.5..3; hold the minimap for the slider)
    float touchScale = 1.0f;          // WoWVita: size of the top screen's touch buttons, 0.8..1.3, apart from the HUD
    bool companionClassIcons = false;
    bool companionKeys = false;       // WoWVita (#267): the rear touchpad's top quadrants are the L2 / R2 key section
                                      // (companion_keys.hpp); its own settings toggle, off by default
    bool l3r3Keys = false;            // WoWVita (#267): the rear touchpad's bottom quadrants are the L3 / R3 key section;
                                      // its own settings toggle, off by default. Hold vs toggle follows toggleModifiers
    bool npcNames = true;             // WoWVita: NPC/mob nameplates (pad.txt 'npcnames'; on = the old system, every name shown.
                                      // Off: only the target / aimed / interact unit shows its name; player names unaffected)
    bool enlargedWindows = false;     // WoWVita (#184): enlarged in-game windows (pad.txt 'bigwindows'); a display
                                      // preference, so it persists across logout/login and restarts like bigText
    bool spellAllRanks = true;        // WoWVita (#175): the spellbook's Book tab lists every rank of a spell, like the
                                      // original game (pad.txt 'spellranks'); off = only the highest known rank of each
    int barOpacity = 75;              // WoWVita: how solid a folded window's bar stays, 25..100 %
#if defined(W3D_COMPAT)
    int layout = 3;
#else
    int layout = -1;                  // WoWVita: screen layout (platform layout.cpp): 0 side by side, 1 big world + small
                                      // touch screen, 2 one screen + preview, 3 WoW style; -1 = the platform's default
#endif
    bool invertY = false;
    float camSpeed = 1.8f;            // radians per second at full C-Stick
    bool questTracker = true;         // stage 5.14: the followed quests' objectives on the top screen (6.63: on)
    // UI stages 3/6 (the Settings tab)
    int lang = 0;                     // language: 0 English, 1 Russian, 2 Spanish, 3 German, 4 French, 5 Portuguese (BR); the settings switch also picks the converted-data language (save_paths.h)
    int drawDist = 1;                 // index into the draw distances (main.cpp kDrawDists)
    int horizon = 0;                  // 6.34b: the ground and far buildings past the draw distance: 0 off, 1 to 800 yd, 2 to 1200 yd
    int crowd = 2;                    // creatures drawn at most in total: 0 = 10, 1 = 20, 2 = 40, 3 = all collected (70)
    int topMode = 0;                  // top screen: 0 normal 400x240, 1 wide 800x240, 2 stereoscopic 3D (the slider)
    int fsr = 0;                      // 7.27: 0 off, 1 sharp (1:1), 2 320, 3 240, 4 200 logical internal width
                                      // (the scene is drawn lower and upscaled by the PICA TEV; wide doubles it)
    bool doodads = true;              // scenery: every world object (trees, rocks, furniture), buildings stay
    bool showStats = false;          // 5.35e: FPS and ping, small, at the bottom centre of the top screen
    int effects = 2;                  // particles, lamp glows and spell effects: 0 off (all), 1 few, 2 many
    bool bigText = false;
    bool darkMode = false;            // WoWVita: dark UI theme (pad.txt 'darkmode'; missing key = classic gold)             // chat and lists on the touch screen in the bigger font
    bool chatBubbles = true;          // 6.67: say / yell / party lines in a bubble over the speaker
    bool screenChat = false;          // WoWVita: the latest chat messages on the left of the world (pad.txt 'screenchat')
    bool dimHud = true;               // the top HUD fades out of combat
    bool autoTabs = true;             // combat -> the Combat tab, after it -> the Map tab (unless a tab is pinned)
    int musicVol = 5, sfxVol = 8, ambVol = 5;   // sound volumes 0..10 (Settings, Graphics & sound page)
    // UI stage 10: ground spells (Blizzard, Flamestrike, bombs): 0 aim a ring with the C-Stick and press again to cast,
    // 1 straight at the target when there is one in range (like a [@target] macro), else aim
    int groundCast = 0;
    bool perfLog = true;             // stage 6: perf.csv / perf_events.txt (a row a second)
    bool fourthCore = false;         // WoWVita: optional fourth CPU core via CapUnlocker (pad.txt 'fourthcore';
                                     // off by default, never required - cpu_affinity.h)
    bool gpuKick = true;             // stage 6.3: the GPU starts on the ground / opaque models before the frame is built
                                     // (with VSync off: Stormwind 44.5 -> 57 FPS). 6f/6g froze with it - the lists' last words were
                                     // not flushed (fixed in 6.8): on by default again (6.9). pad.txt key 'gpuearly'.
    bool staticBatch = true;         // 6.44: small static doodads drawn merged (pad.txt 'staticbatch')
    int dbgBldg = 0;                 // 6.57e: a test - 1 no interior WMO groups at all (but the rooms the camera is in), 2 no outdoor ones,
                                     // 3 no interior groups with portals, 4 none without (pad.txt 'dbgbldg'; a hand-written
                                     // test key is preserved verbatim on save, never added by the game - see load())
    float weatherTest = -1.0f;       // WoWVita: a test - type.grade (1.8 = rain at 0.8) instead of the server's (pad.txt 'weathertest'; preserved as above)
    bool skyModels = false;          // WoWVita: draw the zone's sky models (pad.txt 'skymodels 1'; off: the gradient and the in-house clouds)
    float skyHour = -1.0f;           // 6.60: a test - the sky at this hour (0..24) instead of the server's (pad.txt 'skyhour'; preserved as above)
    bool dayLight = true;            // WoWVita: true = day/night by the hour; false = Noon (sky, sun, fog, water and light at midday; pad.txt 'daylight')
    // WoWVita: shadow quality (pad.txt 'shadows'): 0 Off, 1 Low (soft discs under units), 2 Medium (+ tree shadows near you, coarse),
    // 3 High (+ sharp near tree shadows, far tree shadows) - each switches on as it is built
    int shadows = 2;
    int grass = 2;                   // WoWVita: ground effects (grass, flowers) density: 0 Off, 1 Low, 2 Medium, 3 High (pad.txt 'grass')
    int grassDist = 2;               // WoWVita: grass render distance, apart from its density above: 0 Near, 1 Medium, 2 Far, 3 Max (pad.txt 'grassdist')
    bool glare = true;               // WoWVita: the sun's glare, hidden by what stands in front of it (pad.txt 'glare')
    bool godRays = true;             // WoWVita: god rays through trees and gaps (pad.txt 'godrays')
    float dayOwn = 0.0f;             // WoWVita: 0 = the realm's day length (online) / the Realm page's (offline); else my own, in real hours (pad.txt 'dayown')
    bool weather = true;             // WoWVita: rain, snow and sandstorms (their light, fog and particles; pad.txt 'weather')
    bool zoneFog = true;             // WoWVita: the zone's own fog distance for the hour (Light.dbc floats; pad.txt 'zonefog')
    int hlod = 160;                  // 6.57: the horizon's switch distance (yd): blocks farther are drawn as one mesh (pad.txt 'hlod', 0 off)
    int hlodOn = 160;                // the distance One mesh switches back on at: a hand-edited 'hlod' survives an off/on in Settings (pad.txt 'hlodon')
    bool interiorFar = true;         // 6.56d: interior WMO groups with portals from outside to the draw distance (pad.txt 'interiors';
                                     // the 6.56 key 'interiorfar' is ignored: it also drew the unreachable ones - inside-only scenery)
    bool pvs = true;                 // 6.54: the precomputed visibility (map<ID>.pvs) skips what cannot be seen (pad.txt 'pvs')
    float doodadRange = 45.0f;       // 6.51: a doodad is drawn up to 40 yd + doodadRange * its radius (pad.txt 'doodadrange', 10..120)
    float ghostFog = 0.55f;          // 6.80: the spirit world's sight as a share of the zone's fog distance (pad.txt 'ghostfog', 0.25..1)
    float doodadWide = 1.0f;         // 6.51: times that in the 800x240 mode (pad.txt 'doodadwide', 0.3..1.5)
    float lodPixels = 2.0f;          // 6.47: a building's lighter level once its error spans fewer pixels (pad.txt 'lodpx')
    bool fadeIn = true;              // stage 6.11: new objects fade in, far doodads dissolve (pad.txt 'fadein')
    bool autoDetail = true;          // 6.72: the draw distance comes down by itself in heavy scenes (autodetail.hpp)
    int pace = 2;                    // 6.71: the frame pacer - 0 off (then 'vsync' as before), 1 a steady 30 FPS, 2 auto 60 / 30
    bool vsync = false;              // stage 6.4: wait for a vertical blank before every frame (frames snap to 16.7 / 33.3 ms)
    std::string preserved;   // unknown keys / comments from the loaded file, written back verbatim on save
    bool langFromFile = false;   // a usable 'language' line was read (else main seeds it from the converted data)
    bool load(const char* path);
    bool save(const char* path) const;
    std::string text() const;        // what save() writes (stage 6.5: written by a background thread)
};

// Hotbar addressing: slot = set * 8 + button; button 0..3 = D-pad up, right, down, left; 4..7 = face X (top),
// A (right), B (bottom), Y (left). In set 0 the face buttons are the fixed actions (jump, cancel, interact,
// context), so set 0 has only the D-pad slots: 4 + 3 * 8 = 28 bindable slots per page.
constexpr int kPadSets = 4, kPadButtons = 8, kPadSlots = kPadSets * kPadButtons;
inline bool padSlotBindable(int slot) { return slot >= 0 && slot < kPadSlots && !(slot < kPadButtons && slot >= 4); }
const char* padButtonGlyph(int button);   // "Up" "Rt" "Dn" "Lt" "X" "A" "B" "Y"
const char* padSetName(int set);          // "", "ZL", "ZR", "ZL+ZR"

struct PadInput {
    u32 down = 0, held = 0, up = 0;
    float lx = 0, ly = 0;             // Circle Pad, -1..1 (up and right positive)
    float rx = 0, ry = 0;             // C-Stick, -1..1
    int rear = 0;                     // WoWVita (#267): rear quadrants held: 1 top-left L2, 2 top-right R2,
                                      // 4 bottom-left L3, 8 bottom-right R3 (platform_vita.cpp)
};

struct PadOut {
    enum Mode : uint8_t { None = 0, Enemy = 1, Friend = 2 };
    // movement (applied by the caller with the server speeds)
    uint32_t dir = 0;                 // w3n::MoveFlag Forward / Backward / StrafeLeft / StrafeRight
    bool walk = false;                // stick only partly pushed
    bool faceYaw = false;             // turn the character to 'yaw' (face movement, or the camera in combat)
    float yaw = 0;
    float turn = 0;                   // classic: turn rate, -1..1 (left positive)
    // camera (deltas for this frame)
    float camYaw = 0, camPitch = 0, zoom = 0;
    bool centerCamera = false;
    // fixed actions
    bool jump = false, cancel = false, interact = false, context = false, menu = false, freeCamera = false;
    bool ascend = false;              // the jump button held: swims up (stage 5.26)
    // Old 3DS extras
    int cycleDir = 1;   // WoWVita: +1 next / -1 previous in the target list
    bool nextTarget = false, toggleAttack = false, chat = false, clearTarget = false;
    // hotbar
    int slot = -1;                    // pressed this frame (see addressing above)
    // WoWVita (#267): the active key section (0 base, 1 L1/R1 shoulders, 2 L2/R2 rear top, 3 L3/R3 rear bottom).
    // Pressing a section key activates that section, most recent press wins, no cross-section combos. compSet is the
    // rear section's set (0 none, 1 L2, 2 R2, 3 both, 4 L3, 5 R3, 6 both) and compSlot the slot pressed this frame
    // (companion_keys.hpp); while a rear section is active it takes the D-pad and face buttons.
    int keySection = 0;
    int compSet = 0;
    int compSlot = -1;
    int set = 0;                      // the set the modifiers select (New 3DS) or X chose (Old 3DS); bars highlight it
    int pageDelta = 0;
    // targeting modes
    Mode mode = None;                 // held now
    bool aiming = false;              // the C-Stick points somewhere
    float aimYaw = 0;                 // world yaw it points to
    Mode released = None;             // the mode button went up this frame (take the aimed unit)
    bool lastHostile = false, assist = false, selfTarget = false, cycle = false, attack = false;
    int partyPick = -1;               // friendly mode: D-pad up/right/down/left = party member 0..3 (stage 5.17)
    int tabDelta = 0;                 // SELECT + D-pad left / right: the previous / next tab of the touch screen
};

// WoWVita (#339): camera follow - the camera yaw eases to behind the character's facing (same yaw: the
// camera looks where the character faces). A manual right-stick turn overrides it while held and for a
// short grace after, then it eases back; snap is for teleports / zone changes. Pure logic, pad_test drives it.
struct CameraFollow {
    float overrideSec = 0;            // manual-orbit grace left
    float update(float camYaw, float charYaw, float dt, bool manualTurn, bool snap = false);
    void reset() { overrideSec = 0; }
};

u32 padPlaces(u32 keys);   // WoWVita: raw keys -> the game's A / B by place (pad.cpp); its own inverse

class Pad {
public:
    // camYaw: the camera's yaw; inCombat switches New 3DS face movement to strafing.
    PadOut update(const PadInput& in, const PadConfig& cfg, bool inCombat, float camYaw, float dt);
    int toggledSet() const { return toggled_; }
    int rearToggledSet() const { return rearToggled_; }   // a toggled rear section: Triangle is its slot, not navigation
    bool anyToggledSection() const { return toggled_ != 0 || rearToggled_ != 0; }
    void cancelAutoRun() { autoRun_ = false; sqArmed_ = false; sqHeldMs_ = 0; }   // a window/keyboard opened: Square's hold is the window's now
    // Buttons held through a stretch that owned them (button navigation, an armed bind)
    // are dead until let go and pressed again: a shoulder held in navigation forms no
    // set on the way out, Cross held as "enter" swims nowhere. Raw keys, as main.cpp
    // holds them; a fresh press of a named button is its own again.
    void suppressHeld(u32 rawKeys);
    // A modal notice zeroes the buttons: held-state timers must not read that as releases
    // (Triangle cycle/clear, SELECT menu, Square auto-run, an aim-mode pick) under it,
    // and anything still held when it is answered stays dead until pressed again -
    // a shoulder forms no set, SELECT turns no tab, Cross swims nowhere.
    void cancelTransient() { xArmed_ = false; xMenu_ = false; xHeldMs_ = 0; sqArmed_ = false; sqDone_ = false; sqHeldMs_ = 0;
                             autoRun_ = false; selectCombo_ = true; lastMode_ = PadOut::None; yDown_ = false; yLook_ = false;
                             deadHeld_ = ~0u; selectSeenDown_ = false; }
    void reset() { selectSeenDown_ = false; toggled_ = 0; lastMode_ = PadOut::None; selectCombo_ = false; xHeldMs_ = 0; xMenu_ = false; xArmed_ = false; sqHeldMs_ = 0; sqDone_ = false; sqArmed_ = false; autoRun_ = false; rearPrev_ = 0; rearRawPrev_ = 0; rearSuppress_ = 0; selectRear_ = false; ascendSuppress_ = false; rearToggled_ = 0; rearOffMs_[0] = rearOffMs_[1] = rearOffMs_[2] = rearOffMs_[3] = 1e9f; sectionSeq_[0] = sectionSeq_[1] = sectionSeq_[2] = sectionSeq_[3] = 0; sectionClock_ = 0; selectSuppress_ = 0; startSuppress_ = 0; deadHeld_ = 0; modeSig_ = -1; oldSet_ = 0; yLook_ = false; yDown_ = false; }

private:
    PadOut new3ds(const PadInput& in, const PadConfig& cfg, bool inCombat, float camYaw, float dt);
    PadOut old3ds(const PadInput& in, const PadConfig& cfg, float camYaw, float dt);
    int toggled_ = 0;                 // press-to-toggle modifier state (the L1/R1 section's set bits)
    int rearPrev_ = 0;                // #267: rear quadrants held last frame (press edges)
    int rearRawPrev_ = 0;             // rear quadrants as touched last frame, SELECT or not
    int rearSuppress_ = 0;            // quadrants pressed under SELECT: dead until let go, no section on SELECT's release
    bool selectRear_ = false;         // SELECT was chorded with the rear pad: no target menu on release
    bool ascendSuppress_ = false;     // Cross went down as a chord (Circle/START/set): holding it swims nowhere
    float rearOffMs_[4] = {1e9f, 1e9f, 1e9f, 1e9f};   // how long each rear section has been untouched (grip-flicker debounce)
    int rearToggled_ = 0;             // #267: toggled rear quadrant bits (toggleModifiers on; one section at a time)
    uint32_t sectionSeq_[4] = {};     // #267: when each section was last pressed (most recent wins; 0 = never / start at zero)
    uint32_t sectionClock_ = 0;
    int oldSet_ = 0;                  // Old 3DS: the hotbar set X selected
    bool yLook_ = false;              // Old 3DS: the Y-held look moved the camera, so its tap is not chat
    uint32_t sqHeldMs_ = 0;           // WoWVita: how long Square (Y) has been held alone: past 1 s it toggles auto run
    bool sqDone_ = false, autoRun_ = false;
    bool sqArmed_ = false;            // Square went down alone and stayed alone: only then can its hold toggle auto run
    bool yDown_ = false;              // Old 3DS: Y was held last frame (a real tap, not a stale key-up after a pause)
    uint32_t xHeldMs_ = 0;            // Old 3DS: how long X has been held (tap = next set, hold = target menu)
    bool xMenu_ = false;              // ... this hold opened the menu, so the release does not change the set
    bool xArmed_ = false;             // WoWVita (New 3DS scheme, set 0): X (Triangle) went down - the next enemy on release, a 0.5 s hold clears the target
    bool selectCombo_ = false;        // SELECT was used as a chord while held (no target menu on release)
    bool selectSeenDown_ = false;     // this SELECT press went down where the pad could see it: a release
                                      // whose press belonged to login/a notice/a reset fires no menu
    u32 selectSuppress_ = 0;          // chord buttons held with SELECT: dead until each is let go
    u32 startSuppress_ = 0;           // buttons pressed/held with START: START's alone, dead until each is let go
    u32 deadHeld_ = 0;                // buttons held through a notice/navigation/bind: dead until pressed again
    int modeSig_ = -1;                // Hold/Toggle, scheme, L2/R2 source, rear sections: a change clears section state
    void selectKeys(const PadInput& in, PadOut& o);
    PadOut::Mode lastMode_ = PadOut::None;
};
