// hud_game.hpp — the in-game HUD on the top screen, laid out like the original client (stage 5.9, UI stage 8):
// player frame (top left: portrait, level, name, health and power, combat / resting state, party leader), target frame
// (portrait, level in its difficulty colour, elite / rare dragon, name on its reaction colour, auras and cast under it),
// our auras (top right), name plates and floating combat numbers over the units, the red error lines (UIErrorsFrame),
// cast bar, the controller bars in the bottom corners and the experience bar along the bottom edge (rested part,
// 20 segments). No chat frame (stage 5.11): chat and the combat log are on the touch screen; so are the bags and menus.
#pragma once
#include <string>
#include "game.hpp"
#include "hud.hpp"

// The controller bars and prompts of the New 3DS scheme (stage 5.11), filled by main.cpp from the pad state.
struct HudBarCell {
    std::string name;                 // "" = empty slot
    uint32_t cdMs = 0;                // cooldown left (its own, without the global cooldown)
    uint32_t cdTotalMs = 0;           // UI stage 12: how long that cooldown is (the sweep's 100 %), 0 = unknown
    uint32_t gcdMs = 0;               // UI stage 12: the global cooldown left (a lighter sweep, no numbers)
    bool fixed = false;               // a fixed action (set 0 face buttons)
    bool active = false;              // casting / auto-attack on
    ui::Image icon;                   // UI stage 2: the spell / item icon (none in the stub skin)
    uint32_t cdKey = 0;               // the action (spell id, item entry | 0x80000000) for the cooldown sweep
    uint32_t count = 0;               // items: how many we carry
};
struct HudPadView {
    bool show = false;
    int set = 0, page = 0;            // the set the modifiers select, the hotbar page
    HudBarCell cells[8];              // D-pad up, right, down, left; face X, A, B, Y
    int mode = 0;                     // 1 enemy / 2 friendly targeting mode (R / L held)
    uint64_t aim = 0;                 // unit under the C-Stick ring
    uint64_t soft = 0;                // what the interact button would use now
    const char* softVerb = "";
    bool leftHeld = false, rightHeld = false;
    bool binding = false;             // the next button press binds a spell / item
    int compSet = 0;                  // WoWVita (#267): the active rear key section's set (1 L2, 2 R2, 3 both, 4 L3, 5 R3,
                                      // 6 both): the cells are its binds; purple indicator L2/R2, cyan L3/R3, gold L1/R1
};

// UI stage 12: a cooldown running on an action that is not on the crossbars shown now (other sets / pages): the strip
// under the player frame, so a long cooldown is never out of sight.
struct HudCooldown { ui::Image icon; std::string name; uint32_t ms = 0, totalMs = 0; };

// Lighting phase 4 (`.dbg lights markers` / `radius`): an active local light drawn over the scene.
struct HudLightMarker {
    float pos[3] = {0, 0, 0};
    float attStart = 0, attEnd = 0;   // yards
    uint8_t rgb[3] = {255, 255, 255};
    uint8_t type = 0;                 // MOLT type: 0 omni, 1 spot, 2 direct, 3 ambient
    uint32_t id = 0;
};

// Quest objective blip for the minimap. kind: 0 = location, 1 = kill-mob marker.
struct QuestBlip { float x = 0, y = 0; uint32_t color = 0; uint8_t kind = 0; uint32_t entry = 0; };

struct HudInput {
    const w3n::GameSession* game = nullptr;
    bool companionClassIcons = false;
    int barOpacity = 100;                 // WoWVita: the party / pet frames are as solid as a folded window's bar (25..100 %)
    uint32_t nowMs = 0;
    float camPos[3] = {0, 0, 0};
    float camYaw = 0, camPitch = 0;       // the 3D camera (radians, yaw 0 = +x)
    const char* selfName = "";
    bool showSelfPlate = false;           // third person: the character's own name over its head
    bool selfVisible = false;             // 6.89: the character is on screen (third person / free camera); else first person
    const std::vector<HudLightMarker>* lightMarkers = nullptr;   // lighting phase 4 debug markers (null: off)
    bool lightRadius = false;             // ... with their attenuation start / end rings
    const HudPadView* pad = nullptr;      // controller bars (both schemes): crossbars, aim ring, interact prompt
    bool old3ds = false;                  // 7.21: the Old 3DS scheme: no ZL/ZR, no C-Stick, A interacts, Y chats
    int l2r2 = 0;                         // WoWVita: where L2 / R2 come from (pad.txt l2r2): 0 these touch buttons, 1 rear touchpad, 2 L / R
    bool durOffWeapon = false;             // a weapon (not a shield) in the off hand: the figure draws the weapon art there
    uint8_t durParts[11] = {255,255,255,255,255,255,255,255,255,255,255};   // per-part durability % for the figure (255 = none)
    uint32_t durabilityPct = 100;          // WoWVita: the worn gear's durability (computeDurabilityPct), shown by the L2 / R2 row
    const char* interactKey = "Y";        // the interact button's name ("Y" on the New 3DS, "A" on the Old 3DS)
    const std::vector<uint32_t>* followed = nullptr;   // 6.63: the followed quests (up to five), in the order they were followed
    bool questTracker = false;            // stage 5.14: objectives of the quest log (UI stage 2: right, under the buffs)
    // Quest objective blips for the minimap (world coords, current map only). kind: 0=location, 1=kill mob marker.
    const std::vector<QuestBlip>* questBlips = nullptr;
    const std::vector<uint32_t>* questKillEntries = nullptr;   // creature entries that satisfy a tracked kill objective
    bool chatBubbles = true;              // 6.67: say / yell / party lines in a bubble over the speaker
    bool screenChat = false;              // WoWVita: the latest five chat lines on the left, level with the durability figure
    bool npcNames = true;                 // WoWVita: NPC/mob nameplates shown (off: target/aim/interact unit only)
    bool dim = true;                      // UI stage 2: frames fade out of combat
    bool showStats = false;               // 5.35e: FPS and ping at the bottom centre
    float fps = 0;
    uint32_t pingMs = 0;                  // the last pong (0 = none yet)
    int drawDistYd = 0, detailPct = 100;  // 6.72: the automatic draw distance while it trims (0: not trimming)
    int fading = -1;                      // stage 6.12: objects / units drawn fading last frame (shown with the FPS; -1 = hide)
    ui::Image portrait[2];                // UI stage 8: the rendered portraits, ours and the target's (!ok(): a fallback)
    bool charSheet = false;               // UI stage 14: the Equipment tab is open: the character window instead of the HUD
    bool wardrobePreview = false;
    bool wardrobeDirectReady = false; // native preview is drawn after the HUD
    ui::Image doll;                       // ... its figure, rendered from the model (!ok(): "loading")
    bool xpBar = true;                    // UI stage 8: the experience bar along the bottom edge
    const char* placeHint = nullptr;      // UI stage 10: a ground spell is being aimed (its name): the controls under it
    const char* zoneBig = nullptr;        // stage 5.45: the zone banner (ZoneBanner): the zone / subzone name, the subzone under it
    const char* zoneSmall = nullptr;
    int zoneAlpha = 0;                    // 0..255
    const char* centerText = nullptr;     // offline: C'Thun's whispers, purple and slimy in the middle of the screen
    int centerAlpha = 0;                  // 0..255
    std::vector<HudCooldown> cooldowns;   // UI stage 12: running cooldowns of the actions not on the shown crossbars
    // WoWVita, the WoW-style layout: the micro menu along the bottom centre (the touch screen's tabs as buttons).
    // -1 hidden; else the lit button (0..7 in hudMicroMenuTab's order, 8 none). The cast bar moves up over it.
    int microMenu = -1;
    // WoWVita minimap (top right): on / off, our map, zone (AreaTable top parent; 0 = unknown), facing, the zone's name
    bool compass = false, compassHasQuest = false, compassQuestTurnIn = false;
    float compassBearing = 0;
    bool minimap = true;
    float minimapZoom = 1.0f;   // WoWVita: minimap zoom 0.5..3 (1 = 110 yd to the edge; minimap_zoom.hpp)
    bool minimapZoomSlider = false;   // WoWVita: the zoom slider is up (hold the minimap)
    uint32_t mapId = 0, zone = 0;
    float selfYaw = 0;
    std::string zoneName;
};

// WoWVita micro menu: the button under a top-screen point (0..7) or -1, and what each one opens (GameUi::Tab values,
// in the touch screen's tab bar order: Fight, Map, Bags, Spells, Quests, Chat, Social, Setup).
int hudMicroMenuHit(int x, int y);   // (x, y in the touch canvas: hudTouchW x hudTouchH)
void hudBuildTouch(HudList& out, const HudInput& in);   // WoWVita: L2 / R2 and the micro menu, on the touch canvas
int hudTouchModY();                                     // WoWVita: the L2 / R2 buttons' top in the touch canvas
int hudZoomHit(int x, int y);                           // WoWVita: the camera zoom buttons beside the player frame: +1 in, -1 out, 0 none (HUD canvas)
int hudPartyTap(int x, int y, uint64_t* guid);   // WoWVita: a tap on the pet / party frames: 1 = a portrait (its guid), 2 = the fold button (toggled), 0 = neither
bool hudPlayerPortraitHit(int x, int y);                // WoWVita: (x, y on the HUD canvas) is on the player's portrait
bool hudMinimapHit(int x, int y);                       // WoWVita: (x, y on the HUD canvas) is on the minimap
int hudMicroMenuTab(int i);

// Fills 'out' (cleared first) for the current frame.
void hudBuildGame(HudList& out, const HudInput& in);
// World point -> top-screen pixel with the renderer's camera (60 deg vertical FOV, 400:240). False when behind it.
bool hudProject(const HudInput& in, const float world[3], float* sx, float* sy);
