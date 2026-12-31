// w3dproto — stage 3: streamed world (tiles load on the second core), sky,
// fog, water, ground collision, and a streaming benchmark.
//
// Stage 4 adds a login screen (bottom screen): server, account, realm and
// character selection; the camera then starts at the character's position.
//
// Stage 5 (online): walking moves the character on the server (MSG_MOVE_*,
// server speeds, B = jump); world objects from SMSG_UPDATE_OBJECT are drawn as
// coloured markers and listed on the bottom screen. SELECT switches to a free
// flying camera; the character stays where it stopped.
//
// Controls offline / free camera: Circle Pad move, C-Stick/D-Pad look, L/R down/up (fly), hold B fast,
//           SELECT walk/fly, X draw distance, A doodads, ZR fog, ZL doodad detail, Y 40 s streaming benchmark,
//           START quit. Online walking: the controller scheme of pad.hpp (New 3DS or Old 3DS, START menu).
#include <cstdio>
#include <cmath>
#include <ctime>
#include <unordered_map>
#include <unordered_set>
#include "w3d_water_light.h"
#include "water_color.hpp"
#include "audio.hpp"
#include "buttons.hpp"
#include "audio_core.hpp"
#include "cinematic.hpp"
#include "unit_state.hpp"
#include "npc_grounding.hpp"
#include "w3d_worldobj.h"
#include "sound_world.hpp"
#include "voice.hpp"
#include "portrait.hpp"
#include "spell_view.hpp"
#include "world.h"
#include "w3d_collision.h"
#include "terrain_guard.hpp"
#include "fall_diag.hpp"   // WoWVita: stage 0 fall trajectory diagnostics (#170)
#include "terrain_selftest.hpp"
#include "vram_guard.hpp"
#include "glue_data.hpp"
#include "login.hpp"
#include "creature_view.hpp"
#include "game_ui.hpp"
#include "hud_game.hpp"
#include "minimap_zoom.hpp"   // WoWVita: hold the minimap for its zoom slider
#include "charsheet.hpp"
#include "zone_banner.hpp"
#include "pad.hpp"
#include "../../common/save_paths.h"
#include "../../common/game_version.h"
#include "../../common/w3d_pack_reader.hpp"
#include "pacer.hpp"
#include "autodetail.hpp"
#include "stick_cal.hpp"
#include "portal.hpp"
#include "swim.hpp"
#include "action_layout.hpp"
#include "char_key.hpp"
#include "companion_keys.hpp"
#include "ui_style.hpp"
#include "ui_assets.hpp"
#include "ui_render.hpp"
#include "fsr_scene.hpp"
#include "godrays.hpp"
#include "shadows.hpp"
#include "crash.hpp"
#include "profiler.hpp"
#include "profiler_core.hpp"
#include "perflog.hpp"
#include "../../platform/include/cpu_affinity.h"   // WoWVita: optional fourth CPU core (CapUnlocker)
#include "pvs.hpp"
#include "sky.hpp"
#include "hlod.hpp"

#include <math.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include <algorithm>
#include <utility>
#include <vector>

#include <malloc.h>  // after <stdlib.h> (pulled in above): newlib declares calloc twice

#define DISPLAY_TRANSFER_FLAGS                                                                        \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |                  \
     GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |    \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))
// 6.49: the top screen's targets hold 3 bytes of colour and 3 of depth (was RGBA8 + DEPTH24_STENCIL8, 4 + 4): the frame's alpha and
// the stencil are never used (no destination-alpha blend, no stencil test), the screen shows 24-bit colour, the depth keeps its 24 bits -
// the picture is the same, the targets take 25% less VRAM (800x240: 2.25 MB instead of 3 MB with the 400x240 one) and the GPU writes
// fewer bytes per pixel.
#define TOP_COLOR_FMT GPU_RB_RGB8
#define TOP_DEPTH_FMT GPU_RB_DEPTH24
#define TOP_BYTES_PER_PIXEL 6   // colour + depth
// C3D_RenderTargetClear fills the colour with the low bytes of its value: an RGBA8 colour 0xRRGGBBAA becomes 0x00RRGGBB for RGB8
static inline u32 topClearColor(u32 rgba) { return rgba >> 8; }
static godrays::Params g_rays;
static shadows::Sun g_shadowSun;   // WoWVita: the sun for the ground shadows (set with the sky)   // WoWVita: the sun for the glare and the god rays (set with the sky, drawn after the scene)
// The touch screen keeps the console's RGB565 framebuffer (login and debug pages print to it).
#define BOTTOM_TRANSFER_FLAGS                                                                         \
    (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) |                  \
     GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB565) | \
     GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))

// Memory split: source/heaps.cpp (6.32) - heap 24 MB under the Homebrew Launcher (124 MB region), 48 MB from the CIA (178 MB);
// everything else is the linear heap, where terrain, models and texture staging live.

static const char* kOutDir = "sdmc:/3ds/w3dproto";
static const float kDrawDists[5] = {120, 250, 400, 533, 800};
static const float kHorizons[3] = {0, 800, 1200};   // 6.34b: Settings -> Interface -> Horizon (off / 800 / 1200 yd)

struct Bench {
    bool running = false;
    u64 startTick = 0;
    u32 warmup = 0;
    std::vector<float> frameMs, cpuMs, gpuMs;
    u32 maxTris = 0, maxDraws = 0, missingGroundFrames = 0;
    u32 tileLoadsAtStart = 0;
    double sumTileMsAtStart = 0;
    u32 minLinearFree = 0xFFFFFFFF;
};

// 6.46: the GPU test (/gputest in the chat): the character stands still while one thing at a time is left out, kGtSettle + kGtMeasure
// seconds each; what the GPU needs a frame (C3D_GetDrawingTime + the early kick's lead, as perf.csv f_gpu_span) and the frame, CPU,
// draws and triangles go to gputest.txt and perf_events.txt. The difference from the baseline is what that thing costs the GPU.
// rangeMul 0: unchanged (6.51). vram (6.52): 0 none, 1 a 1.5 MB VRAM reserve held empty, 2 the reserve filled with copies of the
// vertex / index buffers drawn (streamerGtVram); settle 0: kGtSettle
struct GpuTestPhase { const char* name; uint32_t off; int doodads, creatures, fog, forceLod, effects; float rangeMul; int vram; float settle; };   // -1: unchanged
static const GpuTestPhase kGpuTestPhases[] = {
    {"baseline", 0, -1, -1, -1, -1, -1},
    {"no texture fetches (all white)", kGtTextures, -1, -1, -1, -1, -1},
    {"terrain: base layer only", kGtTerrainLayers, -1, -1, -1, -1, -1},
    {"no terrain", kGtTerrain, -1, -1, -1, -1, -1},
    {"no buildings (WMO)", kGtBuildings, -1, -1, -1, -1, -1},
    {"no doodads", 0, 0, -1, -1, -1, -1},
    {"doodads: no alpha-keyed parts", kGtAlphaKey, -1, -1, -1, -1, -1},   // 6.51
    {"doodads: view distance x0.5", 0, -1, -1, -1, -1, -1, 0.5f},          // 6.51
    {"PVS off (6.54)", kGtPvsOff, -1, -1, -1, -1, -1},
    {"interiors: near only (before 6.56)", kGtInteriorNear, -1, -1, -1, -1, -1},
    {"horizon meshes off (6.57)", kGtHlodOff, -1, -1, -1, -1, -1},
    {"no units", 0, -1, 0, -1, -1, -1},
    {"no water / transparent / particles", kGtAlpha, -1, -1, -1, -1, 0},
    {"no fog", 0, -1, -1, 0, -1, -1},
    {"lightest LOD everywhere", 0, -1, -1, -1, 2, -1},
    {"baseline again", 0, -1, -1, -1, -1, -1},
    // 6.52: last, so that the textures moved out for the reserve spoil no other phase; compare the two with each other
    {"VRAM: 1.5 MB reserve, unused (control)", 0, -1, -1, -1, -1, -1, 0, 1, 1.5f},
    {"VRAM: vertex / index buffers in it", 0, -1, -1, -1, -1, -1, 0, 2, 3.0f},
};
constexpr int kGpuTestCount = (int)(sizeof kGpuTestPhases / sizeof kGpuTestPhases[0]);
constexpr float kGtSettle = 1.0f, kGtMeasure = 3.0f;
static float gtSettle(int k) { return kGpuTestPhases[k].settle > 0 ? kGpuTestPhases[k].settle : kGtSettle; }
static float gtTotalSec() { float s = 0; for (int k = 0; k < kGpuTestCount; ++k) s += gtSettle(k) + kGtMeasure; return s; }
struct GpuTest {
    bool running = false;
    int phase = 0;
    u64 phaseStart = 0;
    float cam0[3] = {0, 0, 0}, yaw0 = 0;   // where the camera was at the start (moving spoils the comparison)
    bool moved = false;
    bool baseDoodads = true, baseCreatures = true, baseFog = true;
    int baseLod = -1, baseEffects = 2;
    struct Acc { double gpu = 0, frame = 0, cpu = 0, draws = 0, tris = 0, vramTris = 0; int n = 0; bool moved = false; } acc[kGpuTestCount];
    GtVramStats vram;   // 6.52: the reserve and the copies at the end of the last VRAM phase
};
static GpuTest g_gpuTest;

struct Report {
    char packPath[128] = {0};
    int tilesInPack = 0;
    double firstFrameMs = 0;
    u32 linearAtStart = 0, vramAtStart = 0, appRegion = 0;
    // stage 5.32: frames in the world (FPS) and what the effects cost
    u32 worldFrames = 0, slowFrames = 0, fxFrames = 0, fxPeakQuads = 0, fxPeakParticles = 0;
    double worldMs = 0, fxMs = 0, fxPeakMs = 0, gpuMs = 0;
};
static Report g_report;
extern "C" void gxCmdQueueInterrupt(GSPGPU_Event irq);
extern "C" {
extern u32 __ctru_heap_size, __ctru_linear_heap_size;   // (source/heaps.cpp)
}   // libctru gxqueue.c (not in its headers): what a GX "done" does
extern bool g_unstuckRequest;   // WoWVita: game_ui.cpp - the Setup's Unstuck
extern bool g_unstuckHome;      // WoWVita: game_ui.cpp - /unstuck home
static bool g_kickBroken = false;   // stage 6.7: the GPU queue got stuck with the early kick on (see the wait in the loop)
static const SpellView* g_spellViewPtr = nullptr;   // stage 5.33: for report.txt
static LoginFlow g_login;

// Marker colours (0xAABBGGRR).
static const u32 kColUnit = 0xFF2896FF, kColNpc = 0xFF60E0A0, kColDead = 0xFF707070, kColPlayer = 0xFFFF8C3C,
                 kColSelf = 0xFF40FF40, kColObject = 0xFF3CDCE6;

// A fishing bobber (stage 5.26) rides the waves, and dips when a fish bites (SMSG_GAMEOBJECT_CUSTOM_ANIM).
static float goBob(const w3n::WorldObject& o, uint32_t nowMs) {
    if (o.field(w3n::UF::GAMEOBJECT_TYPE_ID) != 17) return 0.0f;
    float z = 0.05f * sinf((float)(nowMs % 2000) / 2000.0f * 6.2831853f);
    if (o.customAnimMs && nowMs - o.customAnimMs < 900) z -= 0.25f * sinf((float)(nowMs - o.customAnimMs) / 900.0f * 3.14159265f);
    return z;
}

// Units with a creature display in the pack, nearest first. Stage 6.12: up to kCreatureRange each is animated on its own
// (at most kMaxCreatures), beyond it - to farRange (the draw distance, at most kFarRange) - up to kMaxFar more, posed
// together with the others of their model and drawn with the lighter meshes (render.cpp); no markers in their place.
static constexpr float kCreatureRange = kCreatureFullAnimRange;
static constexpr float kFarRange = 200.0f;
static constexpr size_t kMaxCreatures = 40, kMaxFar = 30;
static float g_farRange = kCreatureRange;   // this frame's (main loop: min(draw distance, kFarRange))
// Opacity at the far edge: the last 15% of farRange.
static float farFadeAtRange(float d2, float range) {
    const float lim = range * 0.85f;
    if (d2 <= lim * lim) return 1.0f;
    return std::max(0.0f, (range - sqrtf(d2)) / (range - lim));
}
static float farFadeAt(float d2) { return farFadeAtRange(d2, g_farRange); }
// 6.83: creatures stand on OUR ground. The server's Z comes from its own height maps (or, without them, from a straight line between
// two path points), which is not the ground the client draws: mobs hung in the air or sank on slopes. A walking creature is put on the
// floor the client knows under it (terrain, building floors, platforms); its height eases there. Riders included: the unit Z is
// the ground under the mount and the seat is an offset above it, so mount and rider move together. Not for flyers, taxi flights,
// swimmers, units on a transport, or where the floor is far from the server's Z (caves, cities inside mountains: the server is right there).
// A new unit whose tile is not loaded yet is not drawn for up to 2.5 s instead of appearing at a wrong height and jumping.
struct GroundMemo {
    float z = 0, target = 0, tx = 0, ty = 0, tz = 0;
    uint32_t seenMs = 0, queryMs = 0, firstMs = 0, frame = 0;
    bool have = false, init = false, noData = false;
};
static std::unordered_map<uint64_t, GroundMemo> g_groundMemo;
static uint32_t g_groundFrame = 0;
// 6.99: the height a unit is drawn at (its snapped ground), for what is drawn at its feet - the selection circle
static float drawnZ(uint64_t guid, float serverZ) {
    auto it = g_groundMemo.find(guid);
    return it != g_groundMemo.end() && it->second.have && it->second.init && g_groundFrame - it->second.frame <= 1 ? it->second.z : serverZ;   // (snapped this frame: the counter moved on after it)
}
static bool snapToGround(const w3n::WorldObject& o, CreatureSeen& c, uint32_t nowMs) {
    GroundMemo& m = g_groundMemo[o.guid];
    const uint32_t dt = m.seenMs ? nowMs - m.seenMs : 0;
    if (!m.seenMs) m.firstMs = nowMs ? nowMs : 1;
    m.seenMs = nowMs ? nowMs : 1;
    m.frame = g_groundFrame;
    const uint32_t kNoSnap = w3n::MoveFlag::Flying | w3n::MoveFlag::CanFly | w3n::MoveFlag::Levitating | w3n::MoveFlag::Swimming |
                             w3n::MoveFlag::FixedZ | w3n::MoveFlag::OnTransport | w3n::MoveFlag::Jumping | w3n::MoveFlag::FallingFar | w3n::MoveFlag::Hover;
    if (!npc_grounding::eligible(o.carried, o.taxiFlight(), (o.mv.flags & kNoSnap) != 0,
                                  o.pathActive && o.pathSmooth, c.swimming, c.flying, c.standState)) {
        m.have = m.init = false;
        m.queryMs = 0;
        return true;
    }
    const float x = c.pos[0], y = c.pos[1];
    const float mx = x - m.tx, my = y - m.ty;
    if (!m.queryMs || mx * mx + my * my > 0.36f || std::fabs(c.pos[2]-m.tz)>0.5f || nowMs - m.queryMs > 400) {
        float g = 0;
        const bool still = !o.pathActive;
        const bool ok = streamerSupportBelow(x,y,c.pos[2]+(still?0.75f:2.5f),&g);
        m.queryMs=nowMs?nowMs:1;
        m.tx=x;m.ty=y;m.tz=c.pos[2];
        m.have=npc_grounding::target(c.pos[2],g,ok,still,m.target);
        if (still && (!ok || g < c.pos[2] - 1.5f)) {
            // The narrow still query may have missed terrain the server Z sits
            // under (huge stationary guards sank into the ground until they
            // moved and the wider moving query found the surface).
            float g2 = 0; bool building = false;
            const bool ok2 = streamerSupportBelow(x,y,c.pos[2]+2.5f,&g2,&building);
            if (npc_grounding::stillRescue(c.pos[2],g,ok,g2,ok2,building,m.target)) m.have = true;
        }
        m.noData=!streamerCollisionReadyAt(x,y);
    }
    if (!m.have) {
        m.init = false;
        return !(m.noData && nowMs - m.firstMs < 2500);   // the ground is not there yet: wait a little, hidden
    }
    if (!m.init || dt > 1000 || std::fabs(m.z - m.target) > 3.0f) m.z = m.target;
    else m.z += (m.target - m.z) * std::min(1.0f, (float)dt * 0.02f);
    m.init = true;
    c.pos[2] = m.z;
    return true;
}

// Players are included (stage 5.5): drawn from their race model + appearance when they are in
// their own shape (display == native display), else from the creature display (forms, ghosts).
// The own character only when the camera is free (in walking mode the camera is its eyes).
static void seenLook(const w3n::WorldObject& o, CreatureSeen& c) {
    c.displayId = o.displayId();
    c.look = 0;
    c.lookParts = W3dLook{};
    if (o.type == w3n::ObjType::Player && o.fields.size() > w3n::UF::PLAYER_BYTES_2 &&
        c.displayId == o.field(w3n::UF::UNIT_NATIVEDISPLAYID)) {
        c.lookParts = w3d_look_from_fields(o.field(w3n::UF::UNIT_BYTES_0), o.field(w3n::UF::PLAYER_BYTES),
                                           o.field(w3n::UF::PLAYER_BYTES_2));
        if (c.lookParts.race) c.look = w3d_look_key(&c.lookParts);
    }
}
// Everything about a unit that only a drawn one needs. False: not to be drawn (its ground is not loaded yet).
static bool fillSeenUnit(w3n::GameSession& g, const w3n::WorldObject& o, uint32_t nowMs, float d2, bool serverMove, CreatureSeen& c) {
    c.farFade = farFadeAt(d2);
    c.vanishAtOnce = o.self;
    float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
    c.scale = (scale > 0.05f && scale < 20.0f) ? scale : 1.0f;
    c.speed = o.self && !serverMove
                  ? ((g.mover.info().flags & w3n::MoveFlag::MaskMoving) ? g.mover.speeds.forFlags(g.mover.info().flags) : 0.0f)
                  : o.groundSpeedAt(nowMs);
    fillUnitState(g, o, nowMs, c);   // the animation stage: everything the unit is doing
    // Online /transmog is a render-only override: the server's real equipment fields remain untouched.
    if (o.self) {
        for (const auto& t : g.wardrobe.targets) if (t.guid == o.guid && t.active) {
            for (int slot = 0; slot < W3D_EQ_SLOTS; ++slot) {
                const uint32_t entry = t.look[(size_t)slot];
                if (!entry) { c.equip[slot] = 0; c.equipInv[slot] = 0; continue; }
                if (const w3n::ItemInfo* item = g.itemInfo(entry)) {
                    c.equip[slot] = item->displayId;
                    c.equipInv[slot] = (uint8_t)item->inventoryType;
                }
            }
            break;
        }
    }
    c.serverZ = c.pos[2];   // grounding diagnostics for the IDLE LARGE log (creature_view.cpp)
    c.pathActive = o.pathActive;
    c.still = !o.pathActive;
    if (!o.self && o.type == w3n::ObjType::Unit && !snapToGround(o, c, nowMs)) return false;   // 6.83
    c.snapDelta = c.pos[2] - c.serverZ;
    // 6.62: ghosts (PLAYER_FLAGS_GHOST: we ourselves, or another ghost we can see) and spirit healers / guides are translucent
    if (o.type == w3n::ObjType::Player) c.ghost = o.self ? g.life() == w3n::Life::Ghost : (o.field(w3n::UF::PLAYER_FLAGS) & 0x10) != 0;
    else c.ghost = (o.field(w3n::UF::UNIT_NPC_FLAGS) & 0x60) != 0 && !o.dead();
    // stealth (creep 0x02, #326) / invisibility (untrackable 0x04): translucent; a feigning
    // unit is opaque however its tracking byte reads (#327)
    c.veiled = ((o.field(w3n::UF::UNIT_BYTES_1) >> 24) & 0x06) != 0 && !o.dead() &&
               !(o.field(w3n::UF::UNIT_FLAGS) & 0x20000000u);
    return true;
}

static void collectCreatures(w3n::GameSession& g, uint32_t nowMs, const float camPos[3], bool withSelf,
                             std::vector<CreatureSeen>& out) {
    out.clear();
    // A candidate is only a place and a distance; what a drawn unit needs beyond that (its animation state, its ground) is worked
    // out after the choice, for the seventy or so that are drawn and not for everyone within 200 yards.
    struct Cand {
        float d2 = 0, pos[3] = {0, 0, 0}, yaw = 0;
        const w3n::WorldObject* o = nullptr;   // a unit still to be filled in; null: the finished one in done[at]
        int at = -1;
        bool serverMove = false, out = false;
        uint64_t guid = 0;
    };
    static std::vector<Cand> cand;
    cand.clear();
    static std::vector<CreatureSeen> done;
    done.clear();
    static std::vector<const w3n::WorldObject*> things, corpses;   // one pass over the objects sorts them by kind
    things.clear();
    corpses.clear();
    const bool alive = g.life() == w3n::Life::Alive;
    const auto finished = [&](float d2, const CreatureSeen& c) {
        Cand k;
        k.d2 = d2; k.guid = c.guid; k.at = (int)done.size();
        done.push_back(c);
        cand.push_back(k);
    };
    for (auto& [guid, o] : g.objects.all()) {
        if (o.type == w3n::ObjType::GameObject) { if (o.hasPos) things.push_back(&o); continue; }
        if (o.type == w3n::ObjType::Corpse) { if (o.hasPos) corpses.push_back(&o); continue; }
        if (!o.hasPos || (o.self && !withSelf)) continue;
        if (o.type != w3n::ObjType::Unit && o.type != w3n::ObjType::Player) continue;
        // WoWVita: spirit healers and guides are only there for a ghost - not drawn while we are alive
        if (o.type == w3n::ObjType::Unit && (o.field(w3n::UF::UNIT_NPC_FLAGS) & 0x60) != 0 && alive) continue;
        Cand k;
        k.o = &o;
        k.guid = guid;
        // On a taxi / Charge the server's spline is the truth, for us too; otherwise our own position is the one we send.
        const bool serverMove = o.self && o.pathActive;
        if (o.self && !serverMove) {
            const w3n::MovementInfo& me = g.mover.info();
            k.pos[0] = me.x; k.pos[1] = me.y; k.pos[2] = me.z;
            k.yaw = me.o;
        } else {
            o.positionAt(nowMs, k.pos, &k.yaw);
        }
        float dx = k.pos[0] - camPos[0], dy = k.pos[1] - camPos[1], dz = k.pos[2] - camPos[2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > g_farRange * g_farRange) continue;
        k.d2 = d2;
        k.serverMove = serverMove;
        if (!o.displayId()) {   // (no display: only a player with a look of their own)
            CreatureSeen c;
            c.guid = guid;
            seenLook(o, c);
            if (!c.look) continue;
        }
        cand.push_back(k);
    }
    // Ships and zeppelins (stage 5.21): GAMEOBJECT_TYPE_MO_TRANSPORT objects whose pose ObjectTable::tickTransports computed
    // from the path; their models are CDSP entries under 0x80000000 | GameObjectDisplayInfo id.
    for (auto& [guid, pose] : g.objects.transportPoses()) {
        const w3n::WorldObject* o = g.objects.find(guid);
        if (!o || !o->displayId()) continue;
        if (o->isPathTransport() && pose.map != g.mapId()) continue;
        CreatureSeen c;
        c.guid = guid;
        c.displayId = 0x80000000u | o->displayId();
        c.pos[0] = pose.x; c.pos[1] = pose.y; c.pos[2] = pose.z;
        c.yaw = pose.o;
        float dx = c.pos[0] - camPos[0], dy = c.pos[1] - camPos[1], dz = c.pos[2] - camPos[2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > 4 * kCreatureRange * kCreatureRange) continue;
        c.farFade = farFadeAtRange(d2, 2.0f * kCreatureRange);   // no hard cut at the transport range
        float scale = o->fieldF(w3n::UF::OBJECT_SCALE_X);
        c.scale = (scale > 0.05f && scale < 20.0f) ? scale : 1.0f;
        finished(d2, c);
    }
    // 7.26: a transport whose progress has no usable pose this frame (a stop between path segments, or a path that does
    // not cover the current progress) still has the server's position. Draw it there instead of hiding it until it
    // departs. Objects without transport progress are already drawn by the ordinary game-object loop below.
    for (const w3n::WorldObject* op : things) {
        const w3n::WorldObject& o = *op;
        const uint64_t guid = o.guid;
        if (o.goType() != 15 || !o.hasTransportProgress || !o.hasPos || !o.displayId()) continue;
        if (o.transportOutOfRange) continue;   // only a computed pose can place a retained ship
        if (g.objects.transportPose(guid)) continue;
        CreatureSeen c;
        c.guid = guid;
        c.displayId = 0x80000000u | o.displayId();
        c.pos[0] = o.mv.x; c.pos[1] = o.mv.y; c.pos[2] = o.mv.z;
        c.yaw = o.mv.o;
        float dx = c.pos[0] - camPos[0], dy = c.pos[1] - camPos[1], dz = c.pos[2] - camPos[2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > 4 * kCreatureRange * kCreatureRange) continue;
        c.farFade = farFadeAtRange(d2, 2.0f * kCreatureRange);
        float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
        c.scale = (scale > 0.05f && scale < 20.0f) ? scale : 1.0f;
        finished(d2, c);
    }
    // Ordinary game objects (stage 5.23: event decorations, chests, lamps ...) whose model is in the pack; the others stay markers.
    for (const w3n::WorldObject* op : things) {
        const w3n::WorldObject& o = *op;
        const uint64_t guid = o.guid;
        if (!o.displayId() || o.hasTransportProgress) continue;
        const uint32_t did = 0x80000000u | o.displayId();
        float p[3], yaw;
        o.positionAt(nowMs, p, &yaw);
        float dx = p[0] - camPos[0], dy = p[1] - camPos[1], dz = p[2] - camPos[2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > g_farRange * g_farRange) continue;
        if (g.objects.transportPose(guid) || !streamerHasDisplay(did)) continue;
        CreatureSeen c;
        c.guid = guid;
        c.displayId = did;
        c.pos[0] = p[0]; c.pos[1] = p[1]; c.pos[2] = p[2] + goBob(o, nowMs);
        c.yaw = yaw;
        c.farFade = farFadeAt(d2);
        float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
        c.scale = (scale > 0.05f && scale < 20.0f) ? scale : 1.0f;
        fillGameObjectState(o, c);   // stage 5.41: open / closed, tilt
        finished(d2, c);
    }
    // Corpses (stage 5.41): the dead body of a player, lying where it fell, with the look and gear it had.
    for (const w3n::WorldObject* op : corpses) {
        const w3n::WorldObject& o = *op;
        const uint64_t guid = o.guid;
        CreatureSeen c;
        c.guid = guid;
        if (!fillCorpse(o, c)) continue;
        c.pos[0] = o.mv.x; c.pos[1] = o.mv.y; c.pos[2] = o.mv.z;
        c.yaw = o.mv.o;
        float dx = c.pos[0] - camPos[0], dy = c.pos[1] - camPos[1], dz = c.pos[2] - camPos[2];
        float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 > kCreatureRange * kCreatureRange) continue;
        c.farFade = farFadeAtRange(d2, kCreatureRange);   // corpses fade at their edge like units
        c.scale = 1.0f;
        finished(d2, c);
    }
    if (++g_groundFrame % 120 == 0)   // 6.83: forget units that have not been seen for a while
        for (auto it = g_groundMemo.begin(); it != g_groundMemo.end();) it = g_groundFrame - it->second.frame > 60 ? g_groundMemo.erase(it) : std::next(it);
    // the nearest kMaxCreatures within kCreatureRange, then the nearest kMaxFar beyond it (ourselves always: withSelf)
    // #325 (Booty Bay): a dense multi-level town holds far more than the cap inside the range, and ranking by raw
    // distance swapped the borderline models in and out as the player moved. A unit drawn last frame counts as a
    // quarter nearer (hysteresis). Ourselves rank first outright (the portrait needs the model).
    // #358: game objects rank by the same distance as people. Counting them as farther filled their slots with animated
    // characters, each many times the work of a lamp or a crate: up to four times as many in a city.
    static crowd::Ranking ranking;
    static std::unordered_set<uint64_t> drawnLast;
    const uint64_t selfGuid = g.selfGuid();
    static std::vector<uint32_t> in;   // the candidates still in the running
    in.resize(cand.size());
    for (size_t i = 0; i < in.size(); ++i) in[i] = (uint32_t)i;
    for (;;) {
        ranking.buildRanked(in.size(), [&](size_t i) { return cand[in[i]].d2; },
                            [&](size_t i) {
                                const Cand& k = cand[in[i]];
                                return crowd::rankUnit(k.d2, k.guid, 0, selfGuid, drawnLast.count(k.guid) != 0);
                            },
                            kCreatureRange, kMaxCreatures, kMaxFar, true);
        bool dropped = false;
        ranking.emit([&](size_t i) {
            Cand& k = cand[in[i]];
            if (k.at >= 0) return;
            CreatureSeen c;
            c.guid = k.guid;
            seenLook(*k.o, c);
            memcpy(c.pos, k.pos, sizeof c.pos);
            c.yaw = k.yaw;
            if (!fillSeenUnit(g, *k.o, nowMs, k.d2, k.serverMove, c)) { k.out = dropped = true; return; }
            k.at = (int)done.size();
            done.push_back(c);
        });
        if (!dropped) break;
        // one chosen cannot be drawn yet: its place goes to the next, as if it had never been there
        in.erase(std::remove_if(in.begin(), in.end(), [&](uint32_t i) { return cand[i].out; }), in.end());
    }
    drawnLast.clear();
    ranking.emit([&](size_t i) { const Cand& k = cand[in[i]]; drawnLast.insert(k.guid); out.push_back(done[(size_t)k.at]); });
}

// Closed doors and gates near the walker (stage 5.41): GAMEOBJECT_TYPE_DOOR in state READY (closed) whose model is drawn; each is an
// oriented box from the model's bounds. The world's own collision has no doors, and the server does not stop a client that walks
// through - the original client blocks them itself.
static void collectDoorBoxes(w3n::GameSession& g, const CreatureView& view, const float pl[3], std::vector<W3dBlockBox>& out) {
    out.clear();
    for (auto& [guid, o] : g.objects.all()) {
        if (o.type != w3n::ObjType::GameObject || !o.hasPos || o.goType() != 0 || o.goState() != 1) continue;
        if (std::fabs(o.mv.x - pl[0]) > 30.0f || std::fabs(o.mv.y - pl[1]) > 30.0f) continue;
        float bmin[3], bmax[3];
        if (!view.bounds(guid, bmin, bmax)) continue;
        float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
        if (!(scale > 0.05f && scale < 20.0f)) scale = 1.0f;
        const float p[3] = {o.mv.x, o.mv.y, o.mv.z};
        out.push_back(w3d_block_from_bounds(bmin, bmax, p, o.mv.o, scale, 0.25f));
        if (out.size() >= 16) break;
    }
}

// 6.14: platforms among the ordinary objects (bridges, docks, rafts, stages) near us: the server places them, the world's own
// collision does not know them. Their model's flat collision floor (an "S" line of transports.txt) is a floor for the walker.
// WoWVita: the deck of a moving transport. An elevator whose model gave the converter no rectangular deck (Undercity's display 462:
// six of its nine lifts, the main ones among them - you fell through them) borrows the deck of another elevator in view: the
// city's lifts are one size.
// Lite hotfix (b93 still fell through them): a borrowed deck sits where the other model's floor is, which need not be where
// this model's is. The deck is now measured on the elevator itself: its drawn model's bounds (CreatureView::bounds), placed
// the way an elevator with a deck relates to its own bounds (the floor's height over the model's bottom, the rectangle's
// margins inside the box); with no such elevator in view, the bounds shrunk by a tenth at the model's bottom. Before its
// model is drawn it borrows as before. Each measured deck is logged once.
static const CreatureView* g_deckView = nullptr;
static const w3n::DeckInfo* transportDeck(w3n::GameSession& g, const w3n::WorldObject* go) {
    if (!go) return nullptr;
    if (const w3n::DeckInfo* d = g.objects.transports.deck(go->displayId())) return d;
    if (go->goType() != 11 || go->displayId() == 3831u) return nullptr;
    static std::map<uint32_t, w3n::DeckInfo> measured;   // display -> its deck from its own model
    auto m = measured.find(go->displayId());
    if (m != measured.end()) return &m->second;
    float tmin[3], tmax[3];
    const bool haveT = g_deckView && g_deckView->bounds(go->guid, tmin, tmax) && tmax[0] - tmin[0] > 1.0f && tmax[1] - tmin[1] > 1.0f;
    const w3n::DeckInfo* sib = nullptr;
    const w3n::WorldObject* sibObj = nullptr;
    float smin[3], smax[3];
    bool haveS = false;
    for (auto& [og, pose] : g.objects.transportPoses()) {
        const w3n::WorldObject* o = g.objects.find(og);
        if (!o || o == go || o->goType() != 11) continue;
        const w3n::DeckInfo* d = g.objects.transports.deck(o->displayId());
        if (!d) continue;
        if (!sib) { sib = d; sibObj = o; }
        if (haveT && g_deckView && g_deckView->bounds(o->guid, smin, smax)) { sib = d; sibObj = o; haveS = true; break; }
    }
    if (!haveT) return sib;   // (its model not drawn yet: the old borrow for now)
    w3n::DeckInfo d;
    if (haveS) {   // the sibling's deck relative to its own box, on this box
        const float sw = smax[0] - smin[0], sh = smax[1] - smin[1], tw = tmax[0] - tmin[0], th = tmax[1] - tmin[1];
        d.x0 = tmin[0] + (sib->x0 - smin[0]) / sw * tw;
        d.x1 = tmin[0] + (sib->x1 - smin[0]) / sw * tw;
        d.y0 = tmin[1] + (sib->y0 - smin[1]) / sh * th;
        d.y1 = tmin[1] + (sib->y1 - smin[1]) / sh * th;
        d.z = tmin[2] + (sib->z - smin[2]);
    } else {
        const float mx = (tmax[0] - tmin[0]) * 0.1f, my = (tmax[1] - tmin[1]) * 0.1f;
        d.x0 = tmin[0] + mx; d.x1 = tmax[0] - mx; d.y0 = tmin[1] + my; d.y1 = tmax[1] - my;
        d.z = tmin[2];
    }
    measured[go->displayId()] = d;
    perf::event("ride: elevator display %u (entry %u) has no deck of its own: measured on its model %s%u - x %.1f..%.1f y %.1f..%.1f z %.2f "
                "(its box x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f)",
                (unsigned)go->displayId(), (unsigned)go->entry(), haveS ? "like display " : "alone", haveS ? (unsigned)sibObj->displayId() : 0u,
                d.x0, d.x1, d.y0, d.y1, d.z, tmin[0], tmax[0], tmin[1], tmax[1], tmin[2], tmax[2]);
    if (haveS)
        perf::event("ride: (display %u: deck x %.1f..%.1f y %.1f..%.1f z %.2f, box x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f)",
                    (unsigned)sibObj->displayId(), sib->x0, sib->x1, sib->y0, sib->y1, sib->z, smin[0], smax[0], smin[1], smax[1], smin[2], smax[2]);
    return &measured[go->displayId()];
}

// Authored deck coordinates are model space; transport offsets are world
// yards in the moving frame. Use the same object scale as the renderer.
static float transportScale(const w3n::WorldObject* go) {
    const float scale = go->fieldF(w3n::UF::OBJECT_SCALE_X);
    return scale > 0.05f && scale < 20.0f ? scale : 1.0f;
}
static bool transportDeckAt(w3n::GameSession& g, const w3n::WorldObject* go,
                            const w3n::TransportPose& pose, float x, float y, float* z) {
    const auto* dk = transportDeck(g, go);
    if (!dk) return false;
    const float at[3] = {pose.x,pose.y,pose.z};
    return w3n::staticDeckAt(*dk, at, pose.o, transportScale(go), x,y,z) && std::isfinite(*z);
}
static bool transportDeckContact(w3n::GameSession& g,const w3n::WorldObject* go,
                                 const w3n::TransportPose& pose,float x,float y,float feet,bool air) {
    float z=0;
    if (!go || go->predicted || !pose.valid) return false;
    if (streamerObjFloorOf(go->guid,x,y,feet,air?12.0f:0.1f,&z,air?0.0f:0.1f)) return true;
    return transportDeckAt(g,go,pose,x,y,&z) &&
           (air ? feet>=z-0.1f && feet-z<12.0f : std::fabs(feet-z)<=0.1f);
}

// Is the camera in open space on the character's side of every wall? No wall between the head and the camera, and none so close before
// the camera that the near edge of the view cuts it open: through such a cut, as from inside a wall, one sees past the doors.
static bool cameraInOpen(const Camera& cam, const float head[3]) {
    if (!streamerWallsClear(head[0], head[1], head[2], cam.pos[0], cam.pos[1], cam.pos[2])) return false;
    constexpr float kAhead = 0.6f, kSide = 0.65f, kUp = 0.4f;   // yards: past the near edge, and as wide and high as the view is there
    float f[3], c[4][3];
    cam.forward(f);
    const float n = std::max(1e-4f, hypotf(f[0], f[1]));
    const float r[3] = {f[1] / n, -f[0] / n, 0}, u[3] = {r[1] * f[2], -r[0] * f[2], n};
    for (int k = 0; k < 4; ++k)
        for (int a = 0; a < 3; ++a)
            c[k][a] = cam.pos[a] + f[a] * kAhead + r[a] * (k & 1 ? kSide : -kSide) + u[a] * (k & 2 ? kUp : -kUp);
    for (int k = 0; k < 4; ++k)
        if (!streamerWallsClear(cam.pos[0], cam.pos[1], cam.pos[2], c[k][0], c[k][1], c[k][2])) return false;
    return streamerWallsClear(c[0][0], c[0][1], c[0][2], c[3][0], c[3][1], c[3][2]) &&
           streamerWallsClear(c[1][0], c[1][1], c[1][2], c[2][0], c[2][1], c[2][2]);
}

// WoWVita: the camera is in a building - the portal walk found it inside one last frame, or it is well under the terrain (Undercity's
// canals and sewers: some of their groups are outdoor ones to the walk). No horizon meshes and no city list then.
static bool cameraIndoors(const float* camPos) {
    if (rendererCameraInside()) return true;
    float ground;
    return streamerGroundHeight(camPos[0], camPos[1], &ground) && camPos[2] < ground - 6.0f;
}

struct StaticDeck { float pos[3]; float yaw, scale; const w3n::DeckInfo* deck; };
static void collectStaticDecks(w3n::GameSession& g, const float pl[3], std::vector<StaticDeck>& out) {
    out.clear();
    if (!g.objects.transports.staticDeckCount()) return;
    for (auto& [guid, o] : g.objects.all()) {
        if (o.type != w3n::ObjType::GameObject || !o.hasPos) continue;
        if (std::fabs(o.mv.x - pl[0]) > 60.0f || std::fabs(o.mv.y - pl[1]) > 60.0f) continue;
        if (g.objects.transportPose(guid)) continue;   // a ship, an elevator: its own deck, carried
        if (o.goType() == 0 && o.goState() == 1) continue;   // (a closed door is a box that blocks, not a floor)
        const w3n::DeckInfo* d = g.objects.transports.staticDeck(o.displayId());
        if (!d) continue;
        float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
        if (!(scale > 0.05f && scale < 20.0f)) scale = 1.0f;
        StaticDeck sd;
        sd.pos[0] = o.mv.x; sd.pos[1] = o.mv.y; sd.pos[2] = o.mv.z;
        sd.yaw = o.mv.o;
        sd.scale = scale;
        sd.deck = d;
        out.push_back(sd);
        if (out.size() >= 24) break;
    }
}

static float rs_markerSpin(uint32_t nowMs) { return (float)(nowMs % 3000) / 3000.0f * 6.2831853f; }

static void buildMarkers(w3n::GameSession& g, uint32_t nowMs, const float camPos[3], bool showSelf, float range,
                         const CreatureView& view, std::vector<Marker>& out) {
    out.clear();
    const float r2 = range * range;
    for (auto& [guid, o] : g.objects.all()) {
        if (!o.hasPos || o.self) continue;
        bool unit = o.isUnitLike();
        if (!unit && o.type != w3n::ObjType::GameObject) continue;
        if (view.drawn(guid)) continue;   // drawn as an animated model
        // Stage 6.12: no stand-in while a model loads or for a unit too far / over the crowd limit - only what has no model
        // in the pack at all gets a marker (near): a unit whose display is missing, an object not converted.
        if (unit ? !view.missing(guid) : (o.displayId() && (streamerHasDisplay(0x80000000u | o.displayId()) ||
                                                            streamerHasObjWmo(0x80000000u | o.displayId())))) continue;   // (6.59)
        if (!unit) {   // 6.95: scenery objects (braziers, campfires, traps, spell foci, cameras, area damage ...) are never "used": a model
            // missing from the pack leaves them invisible instead of a yellow diamond (every Orgrimmar brazier showed one)
            switch (o.field(w3n::UF::GAMEOBJECT_TYPE_ID)) {
                case 5: case 6: case 8: case 12: case 13: case 14: case 16: case 21: case 22: case 30: continue;
                default: break;
            }
        }
        Marker mk;
        float yaw;
        o.positionAt(nowMs, mk.pos, &yaw);
        if (!unit) mk.pos[2] += goBob(o, nowMs);
        float dx = mk.pos[0] - camPos[0], dy = mk.pos[1] - camPos[1];
        if (dx * dx + dy * dy > std::min(r2, kCreatureRange * kCreatureRange)) continue;
        mk.yaw = yaw;
        float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
        if (!(scale > 0.05f && scale < 20.0f)) scale = 1.0f;
        if (unit) {
            float rad = o.fieldF(w3n::UF::UNIT_BOUNDINGRADIUS);
            if (!(rad > 0.05f && rad < 10.0f)) rad = 0.4f;
            mk.height = 2.0f * scale;
            mk.width = std::max(0.35f, rad * scale);
            mk.color = o.dead() ? kColDead : o.type == w3n::ObjType::Player ? kColPlayer
                       : o.field(w3n::UF::UNIT_NPC_FLAGS) ? kColNpc : kColUnit;
        } else {
            mk.height = 0.8f * scale;
            mk.width = 0.5f * scale;
            mk.color = kColObject;
        }
        out.push_back(mk);
        if (out.size() >= 256) break;
    }
    // Ground spells of everyone (stage 5.41, DynamicObject): a ring of the spell's radius on the ground - green for ours,
    // red for a creature's, amber for another player's - and our own corpse as a tall beacon (visible from far).
    for (auto& [guid, o] : g.objects.all()) {
        if (!o.hasPos || out.size() >= 256) continue;
        if (o.type == w3n::ObjType::DynamicObject) {
            const float rad = o.dynRadius();
            if (!(rad > 0.5f && rad < 60.0f)) continue;
            Marker mk;
            mk.pos[0] = o.mv.x; mk.pos[1] = o.mv.y; mk.pos[2] = o.mv.z + 0.15f;
            const float dx = mk.pos[0] - camPos[0], dy = mk.pos[1] - camPos[1];
            if (dx * dx + dy * dy > (range + rad) * (range + rad)) continue;
            const uint64_t caster = o.dynCaster();
            const w3n::WorldObject* cw = caster ? g.objects.find(caster) : nullptr;
            mk.color = caster == g.objects.self() ? 0xFF50E050 : (cw && cw->type == w3n::ObjType::Unit) ? 0xFF3030FF : 0xFF30B0FF;
            mk.yaw = 0;
            mk.height = 0.3f;
            mk.width = rad * (1.0f + 0.03f * sinf((float)(nowMs % 1200) / 1200.0f * 6.2831853f));
            mk.shape = 2;
            out.push_back(mk);
        } else if (o.type == w3n::ObjType::Corpse && o.corpseOwner() == g.objects.self() && g.life() == w3n::Life::Ghost && !o.corpseBones()) {   // 6.79: only while we are a ghost looking for the body (the server keeps the corpse as bones after the resurrection)
            Marker mk;
            mk.pos[0] = o.mv.x; mk.pos[1] = o.mv.y; mk.pos[2] = o.mv.z;
            mk.yaw = rs_markerSpin(nowMs);
            mk.height = 7.0f;
            mk.width = 0.6f;
            mk.color = 0xFFF0F0F0;
            out.push_back(mk);
        }
    }
    if (const w3n::WorldObject* t = g.target() ? g.objects.find(g.target()) : nullptr) {   // the target: red diamond above it
        if (t->hasPos && !view.loading(t->guid)) {   // (not over an empty spot while its body loads)
            Marker mk;
            t->positionAt(nowMs, mk.pos);
            if (t->self) { const w3n::MovementInfo& me = g.mover.info(); mk.pos[0] = me.x; mk.pos[1] = me.y; mk.pos[2] = me.z; }   // ourselves: the walker's position, not the server's object (it stood where the targeting began)
            mk.pos[2] += view.drawn(g.target()) ? 2.6f : 2.3f;
            mk.yaw = rs_markerSpin(nowMs);
            mk.height = 0.5f;
            mk.width = 0.3f;
            mk.color = t->dead() ? 0xFF808080 : 0xFF2020FF;
            out.push_back(mk);
            // the selection circle on the ground (stage 5.44; WoWee's look: a thin ring and a faint disc, no pulse): under units and
            // players only - a door, a chest or a mailbox is used, not selected. Red hostile, yellow neutral, green friendly
            // and ourselves, grey dead; the radius from the bounding radius
            if (t->isUnitLike() && out.size() + 2 <= 256) {
                Marker rg;
                t->positionAt(nowMs, rg.pos);
                if (t->self) { const w3n::MovementInfo& me = g.mover.info(); rg.pos[0] = me.x; rg.pos[1] = me.y; rg.pos[2] = me.z; }
                rg.pos[2] = (t->self ? rg.pos[2] : drawnZ(t->guid, rg.pos[2])) + 0.17f;   // 6.99: where the model stands, not the server's Z
                rg.yaw = 0;
                rg.height = 1.0f;
                float br = t->fieldF(w3n::UF::UNIT_BOUNDINGRADIUS);
                if (!(br > 0.05f && br < 20.0f)) br = 0.5f;
                rg.width = std::clamp(br * 1.5f + 0.35f, 0.8f, 8.0f);
                const w3n::Rank rk = g.shownReaction(*t);
                rg.color = t->dead() ? 0xFF909090 : t->self ? 0xFF40D040 : (g.enemyLike(*t) || (uint8_t)rk <= (uint8_t)w3n::Rank::Hostile) ? 0xFF3030FF
                           : rk == w3n::Rank::Neutral ? 0xFF30D8FF : 0xFF40D040;
                rg.shape = 3;
                out.push_back(rg);
                rg.color = (rg.color & 0x00FFFFFFu) | 0x30000000u;   // the disc: the same colour, alpha ~19 % (alpha-blended), as WoWee's inner glow
                rg.shape = 4;
                out.push_back(rg);
            }
        }
    }
    if (showSelf && !view.drawn(g.objects.self()) && !view.loading(g.objects.self())) {   // (no green diamond while our body loads)
        const w3n::MovementInfo& me = g.mover.info();
        Marker mk = {{me.x, me.y, me.z}, me.o, 2.0f, 0.45f, kColSelf};
        out.push_back(mk);
    }
}

static ZoneBanner g_zoneBanner;   // stage 5.45
static std::string zoneNameOf(uint32_t id) { const std::string* z = g_login.glueTexts().zone(id); return z ? *z : std::string(); }
static uint32_t zoneParentOf(uint32_t id) { return g_login.glueTexts().zoneParent(id); }

// 7.04: the zone of the terrain at a world point (the continent map picks and lights zones by their shape): the area grid of
// the map (areas_<map>.bin, written with the sound) -> the AreaTable top parent. A table of its own - the sound thread's
// one fills its grids lazily and must not be touched from here.
static snd::MusicTable g_mapAreas;
static uint32_t zoneAtPoint(uint32_t mapId, float x, float y) {
    static bool tried = false, ok = false;
    if (!tried) { tried = true; ok = g_mapAreas.load(datapaths::dataFile("sound").c_str()); }
    if (!ok) return 0;
    uint32_t a = g_mapAreas.areaAt(mapId, x, y);
    for (int i = 0; a && i < 3; ++i) {
        const uint32_t p = zoneParentOf(a);
        if (!p || p == a) break;
        a = p;
    }
    return a;
}

// WoWVita: the area and zone at a point of the current map, for the offline server (the fishing bobber's: GetZoneAndAreaId)
static bool offlineAreaAt(float x, float y, uint32_t* area, uint32_t* zone) {
    if (!zoneAtPoint(g_login.mapId(), x, y)) return false;   // (loads the grid; 0: nothing known there)
    *area = g_mapAreas.areaAt(g_login.mapId(), x, y);
    *zone = zoneAtPoint(g_login.mapId(), x, y);
    return true;
}

// WoWVita: Undercity lies far UNDER Tirisfal Glades; the area grid is the terrain's, so down there it still says Tirisfal. Feet more than
// 20 yd below the terrain of Tirisfal (zone 85, Eastern Kingdoms) are in Undercity (zone 1497): its map, its name.
static uint32_t g_climateZone = 0;   // WoWVita: the zone we stand in (the sky's cloud cover follows its climate)
static uint32_t undercityFix(uint32_t mapId, uint32_t zone, const float p[3], uint32_t rawArea = 0) {
    if (mapId != 0 || zone != 85) return zone;
    // the Undercity map covers the Ruins of Lordaeron above and the tunnel out as well: those areas (by name, through their parents)
    for (uint32_t a = rawArea, i = 0; a && i < 4; ++i) {
        const std::string n = zoneNameOf(a);
        if (n.find("Lordaeron") != std::string::npos || n.find("Undercity") != std::string::npos) return 1497;
        const uint32_t par = zoneParentOf(a);
        if (!par || par == a) break;
        a = par;
    }
    float tz = 0;
    bool hole = false;
    if (streamerGroundHeightEx(p[0], p[1], &tz, &hole) && tz - p[2] > 20.0f) return 1497;
    return zone;
}

// Ironforge sits inside the Dun Morogh terrain, so the terrain area there reads Dun Morogh (1). The city's spawns
// (vMaNGOS creature table, map 0) lie in x -5150..-4604, y -1191..-783, z 495..512; the surface around it is z ~390-410.
// The band is a measured footprint, not a verified one: confirm on device.
static uint32_t ironforgeFix(uint32_t mapId, uint32_t zone, const float p[3]) {
    if (mapId != 0 || zone != 1) return zone;
    if (p[0] >= -5150.0f && p[0] <= -4600.0f && p[1] >= -1200.0f && p[1] <= -780.0f && p[2] >= 470.0f && p[2] <= 560.0f)
        return 1537;
    return zone;
}

// Game-version detection (docs/GAME_VERSIONS.md): one VPK, either game's converted data. The tag
// inside each pack (PINF reserved[1]; untagged legacy packs are classic) says which game the data
// belongs to — filenames and map ids are the same in both versions, so they cannot. Canonical
// layout: classic/ and wrath/ side by side under the data root, both installed at once, the
// login picker chooses. Classic data in the root itself is the legacy layout and keeps working
// untouched; if both root and classic/ classic exist the root copy wins (existing installs
// behave exactly as before — delete the root packs to use the foldered copy). Both versions
// present: saves/game_version.txt ("classic" / "wrath") chooses, classic is the default. Only
// one version's data present: that one runs, whatever a stale preference says. Broken chosen
// data (unreadable map pack, pack set refused at open, side files in the wrong folder) never
// bricks startup while usable data is on the card: the next candidate runs instead, with a
// plain notice naming what was skipped. Side files are never borrowed across versions — a
// file in the wrong folder is an error naming it, not a silent fallback (datapaths in
// common/save_paths.h). The chosen profile then drives the protocol build, offline
// availability and the minimum data revision.
static std::string g_packDir = "sdmc:/3ds/w3dproto";   // folder holding the chosen version's packs
static std::string g_initialPack;                      // its map0 pack (or a standalone test pack)
static const gamever::Profile* g_gameProfile = nullptr;
static gamever::Found g_versionsFound;   // for the login-screen picker (which versions have data here)
static std::string g_packError;   // set when no usable data could be started (names what was found/broken)
static std::string g_packNotice;  // non-fatal startup notices for the login screen (auto-switch
                                  // past broken data, shadowed classic/, preference fallback,
                                  // ignored unknown/unreadable)

// Startup candidates in the order they will be tried (gamever::orderCandidates): the chosen
// version's readable copies first, then the other version's when this build can run it. A
// candidate that cannot be used (pack set refused at open, side files in the wrong folder)
// falls through to the next with a plain notice; only when every candidate fails — or none
// exists — does startup stop, naming what was found and what was broken.
struct StartupCandidate {
    uint32_t version = 0;
    gamever::Slot slot = gamever::Slot::None;
    std::string path;
};
static std::vector<StartupCandidate> g_candidates;
static gamever::Found g_probeFound;    // the map0 probes, for notices/errors (picker uses above)
static gamever::Choice g_choice;       // preference + first-choice version (before any fallback)
static std::string g_rootVersionWord;  // root packs' version: "classic"/"wrath"/"unknown"/"" (none)
static std::string g_rootUnreadableWhy, g_folderUnreadableWhy, g_rootPoolUnreadableWhy;
static std::string g_unreadableWhy[3];   // per probe slot (root, classic/, wrath/)
static std::string g_unreadableTest, g_unreadableTestWhy;
static uint32_t g_unknownTestTag = 0;
static bool g_preferenceUnrecognised = false;   // game_version.txt held no usable word
static bool g_probed = false;

static void addPackNotice(const std::string& line) {
    if (!g_packNotice.empty()) g_packNotice += "\n\n";
    g_packNotice += line;
    perf::event("game version notice: %s", line.c_str());
}
static const char* slotFolderName(gamever::Slot s) {
    return s == gamever::Slot::ClassicFolder ? "classic/" : s == gamever::Slot::WrathFolder ? "wrath/" : "the wowvita folder";
}
// Player-facing form of an internal data path: the platform layer maps sdmc:/3ds/w3dproto to
// ux0:data/wowvita on the Vita, and that is the path players can actually find. Other paths
// (romfs:) pass through unchanged.
static std::string displayDataPath(const std::string& path) {
    static const std::string internal = "sdmc:/3ds/w3dproto";
    if (path.compare(0, internal.size(), internal) == 0 &&
        (path.size() == internal.size() || path[internal.size()] == '/'))
        return "ux0:data/wowvita" + path.substr(internal.size());
    return path;
}
// "Classic data in ux0:data/wowvita/classic/" / "... loose in ux0:data/wowvita/" — one plain
// name for a candidate in notices and errors.
static std::string describeCandidate(const StartupCandidate& c) {
    const gamever::Profile* p = gamever::profile(c.version);
    const std::string name = p ? p->name : "Unknown-version";
    if (c.slot == gamever::Slot::Bundled) return "the bundled test pack (" + name + ")";
    if (c.slot == gamever::Slot::Root) return name + " data loose in ux0:data/wowvita/";
    return name + " data in ux0:data/wowvita/" + slotFolderName(c.slot);
}
// streamer.cpp: the running version PackIndex::open must match (see there).
void packIndexSetExpectedGameVersion(uint32_t version);
// Record the chosen version everywhere it must agree: pack folder, side-file folder and
// borrowing rules, per-version saves folder, profile. One place, so map0 and test-pack
// starts (and re-adopting a fallback candidate) cannot drift.

// The login language picker options + the settings mask, from the real installed
// converted languages (base conversion + validated lang/<locale>/ folders): every UI
// language is offered, dataInstalled says which switch the whole game; the rest are
// UI-only and marked as such. Refreshed on every adopt (fallback candidate included).
static std::vector<GlueLanguageOption> g_languageOptions;
static void refreshLanguageOptions() {
    const std::vector<std::string> installed = datapaths::installedLanguages();
    g_languageOptions = glueBuiltinLanguageOptions();
    unsigned mask = 0;
    for (GlueLanguageOption& o : g_languageOptions) {
        for (const std::string& l : installed) o.dataInstalled |= l == o.code;
        if (o.dataInstalled) mask |= 1u << o.uiLanguage;
    }
    ui::setInstalledLanguages(mask);
    g_login.setLanguageOptions(&g_languageOptions);
}
static const char* adoptChosenPack(const std::string& path, uint32_t chosen) {
    g_initialPack = path;
    g_packDir = g_initialPack.substr(0, g_initialPack.rfind('/'));
    // Side files live with the chosen version's packs and are never borrowed across versions
    // (datapaths in common/save_paths.h); the root packs' version decides the one allowed
    // legacy borrow.
    datapaths::setChosenData(g_packDir, gamever::preferenceText(chosen), g_rootVersionWord);
    // The picked game language (saves/game_language.txt) against this folder's lang/
    // folders and base language: dataFile() prefers the picked language's texts and
    // interface from here on. Re-adopting a fallback candidate re-resolves it.
    const datapaths::LanguageSelection& lang = datapaths::initChosenLanguage();
    perf::event("game language: base %s, running %s%s%s", lang.base.empty() ? "(unnamed)" : lang.base.c_str(),
                lang.effective.empty() ? "(base files)" : lang.effective.c_str(),
                lang.savedInvalid ? " (saved pick unreadable, ignored)" : "",
                lang.savedNotInstalled ? " (saved pick not installed, base running)" : "");
    refreshLanguageOptions();
    packIndexSetExpectedGameVersion(chosen);   // later pack opens (dungeons) must match this version
    g_gameProfile = gamever::profile(chosen);
    perf::event("game version: %s (%s, build %u, data revision %u) data in %s%s", g_gameProfile->name,
                g_gameProfile->clientVersion, (unsigned)g_gameProfile->clientBuild,
                (unsigned)g_gameProfile->dataRevision, g_packDir.c_str(),
                g_versionsFound.classic && g_versionsFound.wrath ? " (both versions present)" : "");
    return g_initialPack.c_str();
}

// Which version the root packs belong to, for the side-file borrowing rules: the root map
// pack's tag when readable; when there is no root map pack, the root pool's tag (a root
// common.w3dp beside foldered data still says whose side files those are); "unknown" when
// root packs are there but unreadable or unknown-tagged; "" when there are none.
static std::string probeRootVersionWord(const gamever::Found& found) {
    if (found.rootPresent) {
        if (found.rootUnreadable) return "unknown";
        return found.rootTag == W3D_GAME_CLASSIC ? "classic"
               : found.rootTag == W3D_GAME_WRATH ? "wrath" : "unknown";
    }
    const std::string pool = "sdmc:/3ds/w3dproto/common.w3dp";
    FILE* present = fopen(pool.c_str(), "rb");
    if (!present) return "";
    fclose(present);
    W3dPackInfo info;
    char e[160] = {0};
    if (!readPackInfo(pool.c_str(), &info, e, sizeof e)) {
        g_rootPoolUnreadableWhy = e;
        return "unknown";
    }
    const uint32_t tag = w3d_pack_game_version(&info);
    return tag == W3D_GAME_CLASSIC ? "classic" : tag == W3D_GAME_WRATH ? "wrath" : "unknown";
}

static const char* findPack() {
    if (g_probed) return g_initialPack.empty() ? nullptr : g_initialPack.c_str();
    g_probed = true;
    // Probe order: root first (a legacy root install wins over a classic/ copy), then the
    // canonical classic/ and wrath/ folders (the profiles' subfolders). Absent and
    // present-but-unreadable are different answers, but neither bricks startup on its own:
    // a corrupt root map0 beside usable foldered data is skipped with a notice naming it,
    // and only stops startup when nothing usable remains.
    const std::string rootDir = "sdmc:/3ds/w3dproto";
    const struct { std::string path; gamever::Slot slot; } mapCandidates[] = {
        {rootDir + "/map0.w3dp", gamever::Slot::Root},
        {rootDir + "/" + gamever::profile(W3D_GAME_CLASSIC)->subfolder + "/map0.w3dp", gamever::Slot::ClassicFolder},
        {rootDir + "/" + gamever::profile(W3D_GAME_WRATH)->subfolder + "/map0.w3dp", gamever::Slot::WrathFolder}};
    gamever::Probe probes[3];
    std::string probePaths[3], probeErrors[3];
    size_t probeCount = 0;
    for (const auto& c : mapCandidates) {
        FILE* present = fopen(c.path.c_str(), "rb");
        if (!present) continue;   // absent: not this one
        fclose(present);
        W3dPackInfo info;
        char e[160] = {0};
        const bool readable = readPackInfo(c.path.c_str(), &info, e, sizeof e);
        probes[probeCount] = {c.slot, readable ? w3d_pack_game_version(&info) : 0u, true, readable};
        probePaths[probeCount] = c.path;
        probeErrors[probeCount] = e;
        ++probeCount;
    }
    const gamever::Found found = gamever::resolveProbes(probes, probeCount);
    g_probeFound = found;
    g_versionsFound = found;
    for (size_t i = 0; i < probeCount; ++i) {
        if (probes[i].readable) continue;
        g_unreadableWhy[(size_t)probes[i].slot - 1] = probeErrors[i];
        if (probes[i].slot == gamever::Slot::Root) g_rootUnreadableWhy = probeErrors[i];
        else if (probes[i].slot == found.unreadableSlot) g_folderUnreadableWhy = probeErrors[i];
    }
    g_rootVersionWord = probeRootVersionWord(found);
    // The preference file holds one word, "classic" or "wrath" (exact, case-sensitive; the
    // first whitespace-separated token in the file is read — leading blank lines included —
    // anything else is ignored and the default runs). It only ever chooses between usable
    // versions: a stale preference for absent, unsupported or broken data falls back to the
    // one usable version, with a notice.
    char preference[32] = {0};
    {
        const std::string prefPath = savepaths::saveFile("game_version.txt");
        savepaths::recoverAtomicWrite(prefPath);
        std::string text;
        if (savepaths::pathIsDirectory(prefPath)) {
            g_preferenceUnrecognised = true;   // a folder where the preference belongs
        } else if (savepaths::readWholeFile(prefPath, text)) {
            bool unrecognised = false;
            const uint32_t v = gamever::parsePreference(text.data(), text.size(), &unrecognised);
            g_preferenceUnrecognised = unrecognised;
            if (v) snprintf(preference, sizeof preference, "%s", gamever::preferenceText(v));
        } else if (savepaths::fileExists(prefPath)) {
            g_preferenceUnrecognised = true;   // there, but unreadable
        }
    }
    const char* pref = preference[0] ? preference : nullptr;
    const gamever::CandidateOrder order = gamever::orderCandidates(probes, probeCount, pref);
    g_choice = order.choice;
    for (size_t i = 0; i < order.count; ++i)
        g_candidates.push_back({order.candidates[i].version, order.candidates[i].slot,
                                probePaths[order.candidates[i].probeIndex]});
    if (!g_candidates.empty())
        return adoptChosenPack(g_candidates[0].path, g_candidates[0].version);
    // No readable map pack of a known version: the quick-test / synthetic packs.
    // convert-test and the GUI write classic/test.w3dp (a drop-in classic folder), so probe
    // the version folders as well as the root. Tag-checked like everything else: a Wrath or
    // unknown test pack must never run under classic just because it is called test.w3dp.
    // A broken or unknown map pack beside a usable test pack is skipped with a notice,
    // the same auto-switch rule as foldered data.
    const struct { const char* path; gamever::Slot slot; } fallbacks[] = {
        {"sdmc:/3ds/w3dproto/test.w3dp", gamever::Slot::Root},
        {"sdmc:/3ds/w3dproto/classic/test.w3dp", gamever::Slot::ClassicFolder},
        {"sdmc:/3ds/w3dproto/wrath/test.w3dp", gamever::Slot::WrathFolder},
        {"sdmc:/3ds/w3dproto/synth.w3dp", gamever::Slot::Root},
        {"sdmc:/3ds/w3dproto/classic/synth.w3dp", gamever::Slot::ClassicFolder},
        {"sdmc:/3ds/w3dproto/wrath/synth.w3dp", gamever::Slot::WrathFolder},
        {"romfs:/synth.w3dp", gamever::Slot::Bundled}};
    gamever::Probe testProbes[7];
    std::string testPaths[7];
    size_t testCount = 0;
    for (const auto& c : fallbacks) {
        FILE* present = fopen(c.path, "rb");
        if (!present) continue;
        fclose(present);
        W3dPackInfo info;
        char e[160] = {0};
        if (!readPackInfo(c.path, &info, e, sizeof e)) {
            if (g_unreadableTest.empty()) { g_unreadableTest = c.path; g_unreadableTestWhy = e; }
            continue;
        }
        const uint32_t tag = w3d_pack_game_version(&info);
        if (!w3d_game_version_known(tag)) {
            if (!g_unknownTestTag) g_unknownTestTag = tag;
            continue;
        }
        testProbes[testCount] = {c.slot, tag, true, true};
        testPaths[testCount] = c.path;
        ++testCount;
        // A root test pack also says whose root side files are, when no root map/pool did.
        if (c.slot == gamever::Slot::Root && g_rootVersionWord.empty())
            g_rootVersionWord = tag == W3D_GAME_WRATH ? "wrath" : "classic";
    }
    const gamever::CandidateOrder testOrder = gamever::orderCandidates(testProbes, testCount, pref);
    if (testOrder.count) {
        g_choice = testOrder.choice;
        g_versionsFound = gamever::resolveProbes(testProbes, testCount);
        for (size_t i = 0; i < testOrder.count; ++i)
            g_candidates.push_back({testOrder.candidates[i].version, testOrder.candidates[i].slot,
                                    testPaths[testOrder.candidates[i].probeIndex]});
        return adoptChosenPack(g_candidates[0].path, g_candidates[0].version);
    }
    // Nothing usable anywhere: name everything that was found and why it cannot run, so the
    // fix is obvious from the fail screen alone.
    std::string why;
    auto addWhy = [&](const std::string& line) {
        if (!why.empty()) why += "\n";
        why += line;
    };
    if (found.rootUnreadable)
        addWhy("The map pack in ux0:data/wowvita/ (map0.w3dp) is there but cannot be read (" +
               g_rootUnreadableWhy + "). It is probably corrupt or only partly copied.");
    if (found.folderUnreadable)
        addWhy(std::string("The map pack in ux0:data/wowvita/") + slotFolderName(found.unreadableSlot) +
               " (map0.w3dp) is there but cannot be read (" + g_folderUnreadableWhy +
               "). It is probably corrupt or only partly copied.");
    if (!g_rootPoolUnreadableWhy.empty())
        addWhy("The pool pack in ux0:data/wowvita/ (common.w3dp) is there but cannot be read (" +
               g_rootPoolUnreadableWhy + ").");
    if (found.unknown)
        addWhy(std::string("The converted data in ") + slotFolderName(found.unknownSlot) +
               " is from a game version this build does not know (tag " +
               std::to_string(found.unknownTag) + ").");
    if (g_unknownTestTag)
        addWhy("The test data here is from a game version this build does not know (tag " +
               std::to_string(g_unknownTestTag) + ").");
    if (!g_unreadableTest.empty())
        addWhy("The test pack " + displayDataPath(g_unreadableTest) +
               " is there but cannot be read (" + g_unreadableTestWhy +
               "). It is probably corrupt or only partly copied.");
    g_packError = why.empty()
        ? "No game data found. Copy a classic conversion into ux0:data/wowvita/classic/ "
          "(or loose into ux0:data/wowvita/), or a Wrath one into ux0:data/wowvita/wrath/."
        : why + "\nReplace the broken data with a complete conversion, or delete it and copy "
                "classic data into ux0:data/wowvita/classic/ or Wrath data into "
                "ux0:data/wowvita/wrath/.";
    return nullptr;
}

// Notices for a startup that did start: what was skipped and why (broken candidates the
// auto-switch stepped over, unreadable/unknown packs beside usable data), a preference
// that could not be honoured, duplicate copies, and pack warnings from the open (corrupt
// overlays ignored). Composed once the running candidate is known, so nothing here claims
// a skipped copy is the one running.
static void addStartupNotices(const StartupCandidate& running,
                              const std::vector<std::string>& failures,
                              const std::string& packWarnings) {
    for (const std::string& failure : failures)
        addPackNotice(failure + "\nSo " + describeCandidate(running) + " is running instead.");
    if (!packWarnings.empty()) addPackNotice(packWarnings);
    const gamever::Found& found = g_probeFound;
    for (size_t i = 0; i < found.unreadableCount; ++i) {
        const gamever::Slot slot = found.unreadableSlots[i];
        addPackNotice(std::string("The map pack in ") +
                      (slot == gamever::Slot::Root ? "ux0:data/wowvita/ (map0.w3dp)"
                                                   : std::string("ux0:data/wowvita/") + slotFolderName(slot)) +
                      " cannot be read (" + g_unreadableWhy[(size_t)slot - 1] +
                      ") and was ignored. Replace it with a complete conversion or delete it.");
    }
    if (!g_rootPoolUnreadableWhy.empty())
        addPackNotice("The pool pack loose in ux0:data/wowvita/ (common.w3dp) cannot be read (" +
                      g_rootPoolUnreadableWhy + ") and was ignored.");
    for (size_t i = 0; i < found.unknownCount; ++i)
        addPackNotice(std::string("Data in ") + slotFolderName(found.unknowns[i].slot) +
                      " is from a game version this build does not know (tag " +
                      std::to_string(found.unknowns[i].tag) + ") and was ignored.");
    if (g_unknownTestTag)
        addPackNotice("A test pack here is from a game version this build does not know (tag " +
                      std::to_string(g_unknownTestTag) + ") and was ignored.");
    if (!g_unreadableTest.empty())
        addPackNotice("A test pack here (" + displayDataPath(g_unreadableTest) +
                      ") cannot be read and was ignored.");
    if (g_preferenceUnrecognised)
        addPackNotice("Your saved game version in ux0:data/wowvita/saves/game_version.txt could not "
                      "be read (it must hold exactly \"classic\" or \"wrath\"), so it was ignored. "
                      "Pick a version on the login screen, or edit/delete that file.");
    // A saved game language this install cannot run: the base language is running
    // instead, and the notice says how to add the picked one (or unpick it).
    {
        const datapaths::LanguageSelection& lang = datapaths::languageSelection();
        const std::string baseName = lang.base.empty() ? "the conversion's own language" : lang.base;
        if (lang.savedInvalid)
            addPackNotice("Your saved game language in ux0:data/wowvita/saves/game_language.txt could not "
                          "be read (it must hold one language code, like \"deDE\"), so it was ignored and " +
                          baseName + " is running. Pick a language in Settings > Interface, or edit/delete that file.");
        else if (lang.savedNotInstalled)
            addPackNotice("Your saved game language is " + lang.saved + ", but that language is not installed "
                          "in " + displayDataPath(g_packDir) + "/lang/" + lang.saved + "/, so " + baseName +
                          " is running instead. Add it with the converter's \"Update language only\", pick an "
                          "installed language in Settings > Interface, or edit/delete "
                          "ux0:data/wowvita/saves/game_language.txt.");
    }
    // A preference for absent/unsupported data: the failure notices above already cover a
    // preferred version that was present but broken, so only add this when it never got
    // as far as being tried.
    bool preferredTried = false;
    for (const StartupCandidate& c : g_candidates) preferredTried |= c.version == g_choice.preferred;
    bool preferenceNoticeShown = false;
    if (g_choice.preferenceFellBack && running.version != g_choice.preferred && !preferredTried) {
        const gamever::Profile* pref = gamever::profile(g_choice.preferred);
        const gamever::Profile* run = gamever::profile(running.version);
        const bool prefPresent = g_choice.preferred == W3D_GAME_CLASSIC ? g_versionsFound.classic
                                                                        : g_versionsFound.wrath;
        addPackNotice(std::string("Your saved game version is ") + pref->name + ", but " +
                      (prefPresent ? "this build cannot run it yet" : "its data was not found") +
                      ", so " + run->name + " is running instead. To keep " + run->name +
                      ", pick it on the login screen; or edit/delete "
                      "ux0:data/wowvita/saves/game_version.txt.");
        preferenceNoticeShown = true;
    }
    // Wrath data present but not runnable in this build: say why its picker button is
    // disabled, instead of leaving a greyed-out control with no reason on screen.
    if (!preferenceNoticeShown && g_versionsFound.wrath && running.version != W3D_GAME_WRATH &&
        !gamever::profile(W3D_GAME_WRATH)->supportedInBuild)
        addPackNotice("Wrath of the Lich King data was found, but this build does not include Wrath "
                      "support yet, so the Wrath button is disabled and Classic is running.");
    // Duplicate copies of one version: the canonical copy runs (or the fallback that
    // worked), every other copy is named instead of silently shadowed.
    for (size_t i = 0; i < found.shadowedCount; ++i) {
        const gamever::Found::Shadow& sh = found.shadowed[i];
        const gamever::Profile* prof = gamever::profile(sh.version);
        if (sh.version == W3D_GAME_CLASSIC && sh.slot == gamever::Slot::ClassicFolder &&
            running.version == W3D_GAME_CLASSIC && running.slot == gamever::Slot::Root) {
            addPackNotice("Classic data was found both loose in ux0:data/wowvita/ and in classic/. "
                          "The loose copy is running and the classic/ copy is ignored; delete the loose "
                          "packs to use the classic/ copy.");
            continue;
        }
        addPackNotice(std::string(prof ? prof->name : "Unknown-version") + " data was also found in " +
                      (sh.slot == gamever::Slot::Root ? "ux0:data/wowvita/ (loose)"
                                                     : std::string("ux0:data/wowvita/") + slotFolderName(sh.slot)) +
                      " and is ignored while the copy in " +
                      (sh.winnerSlot == gamever::Slot::Root
                           ? "ux0:data/wowvita/ (loose)"
                           : std::string("ux0:data/wowvita/") + slotFolderName(sh.winnerSlot)) +
                      " is there; delete one copy to use the other.");
    }
}

static void writeReport(const Bench* b, float drawDist, const RenderSettings& rs) {
    mkdir("sdmc:/3ds", 0777);
    mkdir(kOutDir, 0777);
    char path[128];
    snprintf(path, sizeof path, "%s/report.txt", kOutDir);
    FILE* f = fopen(path, "w");
    if (!f) return;
    const StreamStats& s = streamerStats();
    bool n3ds = false;
    APT_CheckNew3DS(&n3ds);
    fprintf(f, "w3dproto stage-3 report\npack: %s (%d tiles)\nconsole: %s\n", g_report.packPath, g_report.tilesInPack,
            n3ds ? "New 3DS" : "Old 3DS/2DS");
    fprintf(f, "IO thread: %s\n", s.workerCore == 2 ? "core 2" : s.workerCore == 1 ? "core 1 (30%)" :
                                  s.workerCore == 0 ? "core 0 (shared)" : "synchronous");
    fprintf(f, "terrain pool: %d slots\ntextures that had to wait for memory: %u total, %d now (drawn white until it frees)\ntextures white because not in the pack: %u, because the read failed: %u\n", s.slotsTotal,
            (unsigned)s.texOomTotal, s.texOom, (unsigned)s.texNotInPack, (unsigned)s.texReadFailed);
    fprintf(f, "time to first frame: %.0f ms\n", g_report.firstFrameMs);
    fprintf(f, "far ground (6.24): %d tiles%s, %d drawn last frame, %d vertex buffers\n", s.farTiles,
            s.farTiles ? "" : " (the pack has none: convert again)", s.farDrawn, s.farCached);
    fprintf(f, "far buildings (6.29): %d in the map%s, %d drawn last frame, %d tile buffers\n", s.farObjects,
            s.farObjects ? "" : " (the pack has none: convert again)", s.farObjDrawn, s.farObjTiles);
    fprintf(f, "APPLICATION region available: %lu KB\n\n", (unsigned long)(g_report.appRegion / 1024));
    fprintf(f, "now resident: %d tiles, %d models, %d textures\n", s.tilesReady, s.models, s.textures);
    fprintf(f, "  textures %lu KB VRAM + %lu KB linear, geometry %lu KB\n", (unsigned long)(s.texVram / 1024),
            (unsigned long)(s.texLinear / 1024), (unsigned long)(s.geomBytes / 1024));
    fprintf(f, "  linear used since start %lu KB, VRAM used %lu KB\n",
            (unsigned long)((g_report.linearAtStart - linearSpaceFree()) / 1024),
            (unsigned long)((g_report.vramAtStart - vramSpaceFree()) / 1024));
    fprintf(f, "  heap (6.31): %lu KB free now, tiles kept to 3 x 3 for want of it %lu times%s, COLL in linear memory %lu times\n",
            (unsigned long)(s.heapFree / 1024), (unsigned long)s.heapShrinks, s.heapShrunk ? " (now)" : "", (unsigned long)s.collHeapMiss);
    fprintf(f, "tile loads so far: %lu, ground shown after avg %.0f ms, max %.0f ms (request -> terrain drawn)\n", (unsigned long)s.tileLoads,
            s.tileLoads ? s.sumTileMs / s.tileLoads : 0.0, s.maxTileMs);
    fprintf(f, "  complete (every model and texture): %lu tiles, avg %.0f ms, max %.0f ms; models waiting for textures now %d\n",
            (unsigned long)s.tileFullLoads, s.tileFullLoads ? s.sumTileFullMs / s.tileFullLoads : 0.0, s.maxTileFullMs,
            s.modelsWaiting);
    fprintf(f, "  read queue: longest %d, now %d; reads dropped (no longer needed) %lu\n", s.maxQueued, s.jobsQueued,
            (unsigned long)s.jobsCancelled);
    if (g_report.worldFrames)
        fprintf(f, "in the world: %lu frames, avg FPS %.1f, GPU avg %.1f ms, frames over 33 ms %lu\n", (unsigned long)g_report.worldFrames,
                1000.0 * g_report.worldFrames / std::max(g_report.worldMs, 1.0), g_report.gpuMs / g_report.worldFrames,
                (unsigned long)g_report.slowFrames);
    if (g_spellViewPtr) {
        const sfx::Stats& ss = g_spellViewPtr->stats();
        fprintf(f, "spell effects (stage 5.33): table %s, %lu started (%lu missiles, %lu impacts), %lu effect models loaded, "
                   "skipped: %lu too far, %lu over the limit\n", g_spellViewPtr->loaded() ? "loaded" : "NOT in the pack (convert again)",
                (unsigned long)ss.started, (unsigned long)ss.missiles, (unsigned long)ss.impacts, (unsigned long)g_spellViewPtr->models(),
                (unsigned long)ss.skippedFar, (unsigned long)ss.skippedFull);
        fprintf(f, "  events: %lu with a visual looked at, %lu spells without one in the table, %lu casters unknown\n",
                (unsigned long)ss.events, (unsigned long)ss.noVisual, (unsigned long)ss.noCaster);
        static const char* kKind[3] = {"start", "go", "fail"};
        static const char* kRes[7] = {"no table", "no visual", "fail", "caster unknown", "too far", "STARTED", "nothing to start"};
        for (int i = 0; i < g_spellViewPtr->logCount(); ++i) {
            const SpellView::EvLog* l = g_spellViewPtr->log(i);
            fprintf(f, "    spell %lu %s by %s, %u targets, visual %s, %.0f yd: %s\n", (unsigned long)l->spell, kKind[l->kind % 3],
                    l->self ? "me" : "other", l->targets, l->hasVisual ? "yes" : "no", l->dist, kRes[l->result % 7]);
        }
        const sfx::Lasting& la = g_spellViewPtr->lasting();
        fprintf(f, "  lasting (stage 5.34): now %lu auras, %lu channels, %lu loot sparkles; level-up flashes %lu\n",
                (unsigned long)la.auras(), (unsigned long)la.channels(), (unsigned long)la.loot(), (unsigned long)la.levelUps());
    }
    {   // 5.35i: icon / map pages of the interface (a load is a read from the SD card on the main thread)
        const UiTexStats& u = uiTexStats();
        fprintf(f, "interface pages: %d resident (%lu KB), %d loads, %d evictions, %d failed\n", u.resident,
                (unsigned long)(u.bytes / 1024), u.loads, u.evictions, u.failed);
    }
    fprintf(f, "effects (stage 5.32, level %d): %lu frames with particles / glows, CPU avg %.2f ms, max %.2f ms; peak %lu quads, %lu particles\n\n",
            rs.effects, (unsigned long)g_report.fxFrames, g_report.fxFrames ? g_report.fxMs / g_report.fxFrames : 0.0, g_report.fxPeakMs,
            (unsigned long)g_report.fxPeakQuads, (unsigned long)g_report.fxPeakParticles);
    if (g_login.authTimings().authTotal > 0) {
        const w3n::Timings& a = g_login.authTimings();
        const w3n::Timings& w = g_login.worldTimings();
        fprintf(f, "network (stage 4): login server connect %.0f ms, SRP %.0f ms, login total %.0f ms, realm list %.0f ms\n",
                a.authConnect, a.srp, a.authTotal, a.realmList);
        fprintf(f, "  world: connect %.0f ms, session auth %.0f ms, character list %.0f ms, enter world %.0f ms\n",
                w.worldConnect, w.worldAuth, w.charEnum, w.enterWorld);
        if (g_login.online()) {
            fprintf(f, "  in world as %s: map %lu, latency %lu ms, %llu bytes received, %u opcodes seen\n",
                    g_login.characterName().c_str(), (unsigned long)g_login.mapId(), (unsigned long)g_login.latencyMs(),
                    (unsigned long long)g_login.bytesReceived(), (unsigned)g_login.opcodesSeen());
            {   // 5.35d: every ping of the session (one per 30 s, as the real client; the first right after entering the world)
                const w3n::WorldClient& wc = g_login.worldClient();
                fprintf(f, "  ping: %lu samples, min %lu / avg %lu / max %lu ms (includes up to one frame of waiting); Wi-Fi exclusive: %s\n",
                        (unsigned long)wc.pongs(), (unsigned long)wc.latencyMin(), (unsigned long)wc.latencyAvg(),
                        (unsigned long)wc.latencyMax(), w3n::netRadioExclusive() ? "yes" : "no");
            }
            fprintf(f, "  UI stage 8: %s\n", portrait::status());
            w3n::GameSession& g = g_login.game();
            const w3n::ObjectStats& os = g.objects.stats;
            fprintf(f, "  stage 5: objects %u (players %u, units %u, gameobjects %u), update packets %lu + %lu compressed, failed %lu%s%s\n",
                    (unsigned)g.objects.all().size(), (unsigned)g.objects.count(w3n::ObjType::Player),
                    (unsigned)g.objects.count(w3n::ObjType::Unit), (unsigned)g.objects.count(w3n::ObjType::GameObject),
                    (unsigned long)os.updatePackets, (unsigned long)os.compressedPackets, (unsigned long)os.failedPackets,
                    os.lastError.empty() ? "" : ", last error: ", os.lastError.c_str());
            {   // stage 5.41: what the world objects are doing - the first thing to look at when a door, a lift or a corpse is missing
                unsigned doors = 0, closed = 0, doorsModel = 0, lifts = 0, liftsMoving = 0, liftsModel = 0, tilted = 0, areas = 0, corpses = 0, corpsesOwn = 0;
                for (auto& [guid, o] : g.objects.all()) {
                    if (o.type == w3n::ObjType::GameObject) {
                        float q[4];
                        tilted += o.goTilt(q);
                        const bool model = o.displayId() && streamerHasDisplay(0x80000000u | o.displayId());
                        if (o.goType() == 0) { ++doors; closed += o.goState() == 1; doorsModel += model; }
                        else if (o.goType() == 11) { ++lifts; liftsMoving += g.objects.transportPose(guid) != nullptr; liftsModel += model; }
                    } else if (o.type == w3n::ObjType::DynamicObject) ++areas;
                    else if (o.type == w3n::ObjType::Corpse) { ++corpses; corpsesOwn += o.corpseOwner() == g.objects.self(); }
                }
                fprintf(f, "  stage 5.41 world objects: doors %u (closed %u, model in the pack %u), lifts/trams %u (moving %u, model %u, key points loaded %s), "
                           "tilted objects %u, ground-spell areas %u, corpses %u (ours %u)\n", doors, closed, doorsModel, lifts, liftsMoving, liftsModel,
                        g.objects.transports.loaded() ? "yes" : "no (transports.txt missing or without A lines)", tilted, areas, corpses, corpsesOwn);
            }
            {   // 6.95: ships and zeppelins one by one: where does the chain break (template / path / pose / model)?
                int shown = 0;
                for (auto& [guid, o] : g.objects.all()) {
                    if (o.type != w3n::ObjType::GameObject || !(o.hasTransportProgress || o.goType() == 15)) continue;
                    if (o.goType() == 11 || shown >= 8) continue;
                    ++shown;
                    const w3n::ObjectTable::GoInfo* gi = g.objects.goInfo(o.entry());
                    const w3n::TransportPose* tp = g.objects.transportPose(guid);
                    const bool cdsp = o.displayId() && streamerHasDisplay(0x80000000u | o.displayId());
                    const bool owmo = o.displayId() && streamerHasObjWmo(0x80000000u | o.displayId());
                    const char* model = cdsp ? (owmo ? "CDSP+OWMO" : "CDSP") : owmo ? "OWMO" : "NO";
                    fprintf(f, "  transport entry %u display %u: progress %s (%u), template %s (type %u, path %u), path in transports.txt %s, "
                               "pose %s, model in the pack %s, files %s\n",
                            (unsigned)o.entry(), (unsigned)o.displayId(), o.hasTransportProgress ? "yes" : "NO", (unsigned)o.transportProgress,
                            gi ? "yes" : "NO", gi ? (unsigned)gi->type : 0u, gi ? (unsigned)gi->data[0] : 0u,
                            gi && g.objects.transports.loaded() && g.objects.transports.path(gi->data[0], (float)gi->data[1], (float)gi->data[2]) ? "yes" : "NO",
                            tp ? "yes" : "NO", model, g.objects.transports.loaded() ? "loaded" : "transports.txt NOT loaded");
                }
                if (!shown) fprintf(f, "  transports: none known (no GO of type 15 / with transport progress seen yet)\n");
            }
            fprintf(f, "  monster moves %lu (failed %lu), player moves %lu, own movement packets %lu, teleports %lu, speed changes %lu\n\n",
                    (unsigned long)os.monsterMoves, (unsigned long)os.monsterMoveFails, (unsigned long)os.playerMoves,
                    (unsigned long)g.mover.packetsSent, (unsigned long)g.stats.teleports, (unsigned long)g.stats.speedChanges);
        }
    }

    if (b && !b->frameMs.empty()) {
        std::vector<float> sorted = b->frameMs;
        std::sort(sorted.begin(), sorted.end());
        size_t n = sorted.size();
        double sum = 0, cpu = 0, gpu = 0;
        float cpuMax = 0, gpuMax = 0;
        u32 over33 = 0, over50 = 0;
        for (size_t i = 0; i < n; ++i) {
            sum += b->frameMs[i];
            cpu += b->cpuMs[i];
            gpu += b->gpuMs[i];
            cpuMax = std::max(cpuMax, b->cpuMs[i]);
            gpuMax = std::max(gpuMax, b->gpuMs[i]);
            over33 += b->frameMs[i] > 33.4f;
            over50 += b->frameMs[i] > 50.0f;
        }
        float p99 = sorted[std::min(n - 1, (size_t)(n * 0.99))];
        float worst = sorted.back();
        double avgFps = 1000.0 * n / sum;
        u32 loads = s.tileLoads - b->tileLoadsAtStart;
        double loadAvg = loads ? (s.sumTileMs - b->sumTileMsAtStart) / loads : 0;
        fprintf(f, "benchmark: 40 s circuit across tile borders (~59 yd/s), draw distance %.0f yd, doodads %s (range x%.0f), fog %s\n",
                drawDist, rs.doodads ? "on" : "off", rs.doodadRange, rs.fog ? "on" : "off");
        fprintf(f, "  frames %u: avg FPS %.1f, 1%% low %.1f FPS, worst frame %.1f ms\n", (unsigned)n, avgFps,
                1000.0f / p99, worst);
        fprintf(f, "  frames over 33 ms: %lu, over 50 ms: %lu\n", (unsigned long)over33, (unsigned long)over50);
        fprintf(f, "  CPU avg %.2f ms (max %.2f), GPU avg %.2f ms (max %.2f)\n", cpu / n, cpuMax, gpu / n, gpuMax);
        fprintf(f, "  peak tris/frame %lu, peak draw calls %lu\n", (unsigned long)b->maxTris, (unsigned long)b->maxDraws);
        fprintf(f, "  tiles streamed during run: %lu, avg latency %.0f ms\n", (unsigned long)loads, loadAvg);
        fprintf(f, "  frames with the camera's tile not yet loaded: %lu\n", (unsigned long)b->missingGroundFrames);
        fprintf(f, "  lowest free linear heap during run: %lu KB\n", (unsigned long)(b->minLinearFree / 1024));
        bool go = avgFps >= 25.0 && 1000.0f / p99 >= 20.0f && worst < 100.0f && b->missingGroundFrames == 0;
        fprintf(f, "\nGO/NO-GO (stage 3: avg >=25 FPS, 1%% low >=20, no frame >=100 ms, never standing on an unloaded tile): %s\n",
                go ? "GO" : "NO-GO");
        if (g_report.tilesInPack < 4)
            fprintf(f, "note: the pack has fewer than 4 tiles, so the run barely exercises streaming. Convert with --tiles.\n");

        snprintf(path, sizeof path, "%s/bench.csv", kOutDir);
        FILE* c = fopen(path, "w");
        if (c) {
            fprintf(c, "frame,frame_ms,cpu_ms,gpu_ms\n");
            for (size_t i = 0; i < n; ++i)
                fprintf(c, "%u,%.3f,%.3f,%.3f\n", (unsigned)i, b->frameMs[i], b->cpuMs[i], b->gpuMs[i]);
            fclose(c);
        }
    }
    fclose(f);
}

static void fail(const char* msg) {
    printf("\x1b[1;1HFailed:\n%s\n\nSTART to exit.", msg);
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
}

#if defined(W3D_COMPAT)
// WoWVita (platform/src/layout.cpp): a tap on the scene, in top-screen pixels (400x240); 1 once per tap
extern "C" int compatWorldTap(int* x, int* y);
extern "C" int compatSceneTouch(int* x, int* y);   // the finger on the scene now (the minimap hold)
#if defined(W3D_COMPAT)
// WoWVita (platform layout.cpp): the screen layout, its menu window (mode 3 / 2) and where L2 / R2 come from
extern "C" int compatLayoutMode(void);
extern "C" void compatLayoutSet(int mode);
extern "C" void compatPanelOpen(int anchor);
extern "C" void compatPanelEnlarged(int enabled);
extern "C" void compatWardrobeLayout(int enabled);
extern "C" void compatCharacterPreviewInput(int enabled);
extern "C" void compatWardrobeViewport(int x, int y, int w, int h, int canvasW, int canvasH);
extern "C" void compatPanelClose(void);
extern "C" int compatPanelIsOpen(void);
extern "C" int compatPanelPresent(void);   // open or folded away (mode 3 bar): still a window
extern "C" int compatEnterIsCircle(void);   // Japanese systems: Circle is enter, Cross is back
extern "C" int compatTouchDiag(char* buf, int n);   // (platform_vita.cpp: the touch panel, for the log)
extern "C" void compatSetL2R2(int source);
extern "C" void compatSetRearCompanion(int on);   // WoWVita: the rear touchpad's companion hotkey sets (layout.cpp)
extern "C" int compatRearHeld(void);              // ... its quadrants held: 1 L2, 2 R2, 4 L3, 8 R3 (#267)
extern "C" void compatSetBarOpacity(int percent);
extern "C" void compatSetInWorld(int inWorld);
extern "C" int compatDxtMode(void);
extern "C" void compatTexMemory(uint32_t* skipped, uint32_t* skippedKb, uint32_t* gpuFreeKb);
extern "C" int compatEagerUploads(float budgetMs);
extern "C" void compatFinishFrame(void);
extern "C" void compatDrawThread(int* on, double* busyMs, double* waitedMs);
extern "C" void compatDrawThreadSerial(int on);
extern "C" bool compatDirect(int on, uint32_t* direct, uint32_t* kinds, uint32_t* refused);
extern "C" float compatMemAskMs();
extern "C" int compatPrewarmShaders(float budgetMs, uint32_t* builtTotal);
extern "C" void compatGpuWork(uint32_t* compiled, uint32_t* cached, uint32_t* failedLoads, float* compileMs, float* cacheMs,
                              float* worstCompileMs, uint32_t* uploads, float* uploadMs, float* worstUploadMs);
// Where a menu window opens in the WoW-style layout, like the original's: 0 left, 1 middle, 2 right
static int menuAnchor(GameUi::Tab t) {
    switch (t) {
        case GameUi::Tab::Bags: case GameUi::Tab::Gear: return 2;
        case GameUi::Tab::Map: case GameUi::Tab::Settings: return 1;
        default: return 0;
    }
}
// Panels a bare Circle/Square answers (decline/cancel, accept): an invite, a duel
// (the Invite panel), a trade, the innkeeper's binder confirm, a yes/no question,
// and the ones Square acts on by itself - a quest dialog (accept / complete), the
// loot window (take all) and the death page (release spirit). The loot roll joins
// them: Circle/Square do not vote, but Need/Greed/Pass is a timed question that must
// be seen - it auto-opens from whatever was up and SELECT reopens it folded, like
// the rest. These must never be answered unseen - folded away, or on arrival.
static bool answerModalPanel(GameUi::Panel p) {
    return p == GameUi::Panel::Invite || p == GameUi::Panel::Trade || p == GameUi::Panel::Binder ||
           p == GameUi::Panel::Confirm || p == GameUi::Panel::Quest || p == GameUi::Panel::Loot ||
           p == GameUi::Panel::Death || p == GameUi::Panel::Roll;
}
// The panels START's menu may open over (game_ui.cpp's menuPanel, mirrored here so
// navigation only leaves for a START that will actually be consumed).
static bool menuPanelOf(GameUi::Panel p) {
    return p == GameUi::Panel::Tabs || p == GameUi::Panel::Menu || p == GameUi::Panel::Context ||
           p == GameUi::Panel::Buffs || p == GameUi::Panel::Pet || p == GameUi::Panel::Inspect ||
           p == GameUi::Panel::ItemInfo || p == GameUi::Panel::SpellInfo;
}
// Who/what an answer-modal is about: a new inviter, challenger, trader or innkeeper
// replacing the old one under the same panel is a new arrival, not the one on screen.
static uint64_t answerModalSignature(const w3n::GameSession& gs, const GameUi& ui, GameUi::Panel p) {
    uint64_t h = 1469598103934665603ull ^ (uint64_t)(uint8_t)p;
    auto mix = [&](uint64_t v) { h ^= v + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2); };
    auto mixStr = [&](const std::string& s) { for (unsigned char c : s) mix(c); mix(s.size()); };
    mixStr(gs.groupInviteFrom);
    mixStr(gs.guildInviteFrom);
    mixStr(gs.guildInviteName);   // the same inviter asking into another guild is another question
    mix(gs.duel.challenged ? 1 : 0);
    mix(gs.duel.asked ? 2 : 0);
    mix(gs.duel.opponent);
    mix(gs.duel.arbiter);
    mix((uint64_t)(uint8_t)gs.trade.phase);
    mix(gs.trade.with);
    // The offer itself: slots or gold swapped, or an accept landing, under the same
    // trade panel is a new arrival - Square must not seal an offer never seen.
    for (const w3n::TradeOffer* o : {&gs.trade.mine, &gs.trade.theirs}) {
        mix(o->gold);
        for (const w3n::TradeSlotView& sl : o->slots) {
            mix(sl.entry); mix(sl.count); mix(sl.display); mix(sl.enchant); mix(sl.randomProperty);
            mix((uint64_t)sl.durability << 32 | sl.maxDurability);
        }
    }
    for (const w3n::InvItem& it : gs.trade.myItems) mix(it.guid);
    mix((gs.trade.weAccepted ? 1 : 0) | (gs.trade.theyAccepted ? 2 : 0));
    mix(gs.binderConfirm);
    mix(ui.confirmIdentity());   // a new yes/no target under the Confirm panel likewise
    // The quest Square would act on: another giver, quest or stage (list, details,
    // request, reward) under the same Quest panel is a new arrival, as is the
    // reward / requirement set or the Continue it would press changing.
    mix((uint64_t)(uint8_t)gs.questDialog.kind);
    mix(gs.questDialog.npc);
    mix(gs.questDialog.quest);
    mix(gs.questDialog.money);
    mix(gs.questDialog.requiredMoney);
    mix(gs.questDialog.rewardSpell);
    mix(gs.questDialog.completable ? 1 : 0);
    for (const w3n::GossipQuest& q : gs.questDialog.list) { mix(q.id); mix(q.icon); mix(q.level); }
    for (const std::vector<w3n::QuestItemLine>* lines :
         {&gs.questDialog.choices, &gs.questDialog.rewards, &gs.questDialog.required})
        for (const w3n::QuestItemLine& l : *lines) { mix(l.item); mix(l.count); mix(l.displayId); }
    // The loot Square would take all of: another corpse / chest, or its money or
    // contents changing under the same Loot panel, is a new arrival.
    mix(gs.lootWindow.open ? 1 : 0);
    mix(gs.lootWindow.guid);
    mix(gs.lootWindow.money);
    for (const w3n::LootSlot& l : gs.lootWindow.items) {
        mix(l.slot); mix(l.itemId); mix(l.count); mix(l.randomProp);
    }
    // Death itself, and what replaces it on the page: a resurrection offer or the
    // spirit healer's question arriving is a new arrival - Square must not release
    // the spirit (or act under the offer) on the frame any of them lands.
    mix((uint64_t)(uint8_t)gs.life());
    mix(gs.resurrectOffer.active ? 1 : 0);
    mix(gs.resurrectOffer.from);
    mixStr(gs.resurrectOffer.name);
    mix(gs.resurrectOffer.sickness ? 1 : 0);
    mix(gs.spiritHealerConfirm);
    // The roll queue: another roll arriving, or the front one voted / timed out and
    // the next taking its place, is a new question under the same Roll panel - it
    // auto-opens again even if the last one was folded away.
    mix((uint64_t)gs.lootRolls.size());
    for (const w3n::LootRoll& r : gs.lootRolls) {
        mix(r.looted); mix(r.slot); mix(r.itemId); mix(r.randomProp); mix(r.voteMask);
    }
    return h;
}
#endif

// The unit drawn under top-screen pixel (x, y): its box from the feet to the head (by its scale), widened to a finger;
// of several the nearest to the camera, else the one whose middle is nearest within 28 px. 0: none.
static uint64_t unitAtScreen(w3n::GameSession& g, const Camera& cam, int x, int y, uint32_t now, float camDist0 = 5.0f) {
    HudInput hi;
    memcpy(hi.camPos, cam.pos, sizeof hi.camPos);
    hi.camYaw = cam.yaw;
    hi.camPitch = cam.pitch;
    uint64_t best = 0, near = 0, selfHit = 0;
    float bestDist = 1e9f, nearPx = 28.0f;
    for (auto& [guid, o] : g.objects.all()) {
        if (!o.hasPos || !o.isUnitLike() || (o.self && camDist0 < 1.0f)) continue;   // (our own character: only with the camera behind it)
        float p[3];
        o.positionAt(now, p);
        const float dx = p[0] - cam.pos[0], dy = p[1] - cam.pos[1], dz = p[2] - cam.pos[2];
        const float dist = sqrtf(dx * dx + dy * dy + dz * dz);
        if (dist > 60.0f) continue;
        float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
        if (!(scale > 0.05f && scale < 20.0f)) scale = 1.0f;
        const float feet[3] = {p[0], p[1], p[2]}, head[3] = {p[0], p[1], p[2] + 2.0f * scale};
        float fx, fy, hx, hy;
        if (!hudProject(hi, feet, &fx, &fy) || !hudProject(hi, head, &hx, &hy)) continue;
        const float h = std::max(fy - hy, 8.0f), halfW = std::max(h * 0.3f, 10.0f), cx = (fx + hx) * 0.5f;
        if (x >= cx - halfW && x <= cx + halfW && y >= hy - 6 && y <= fy + 6) {
            if (o.self) { if (!selfHit) selfHit = guid; continue; }   // (yourself only when nothing else is under the finger)
            if (dist < bestDist) { bestDist = dist; best = guid; }
        } else {
            if (o.self) continue;
            const float mx = x - cx, my = y - (fy + hy) * 0.5f, d = sqrtf(mx * mx + my * my);
            if (d < nearPx) { nearPx = d; near = guid; }
        }
    }
    return best ? best : selfHit ? selfHit : near;
}
#endif
// A common-time snapshot of server-announced ships, including their REAL GUIDs. Validate its clock against a ship
// announced this session before restoring missing ones. Legacy T lines have stale times and no GUID: do not use them.
using TransportCacheLine = w3n::ObjectTable::TransportMemory;
// Per-version: ship GUIDs/schedules belong to one version's servers. Legacy root cache is
// classic's and is adopted only by a classic run.
static std::string transportCachePath() { return savepaths::versionFile("transport_cache.txt"); }
static uint32_t cacheSavedAt = 0, cacheSaveMs = 0;
static std::vector<TransportCacheLine> cacheLines;
static bool cacheApplied = false, cacheTrusted = true;

static void loadTransportCache() {
    cacheLines.clear();
    cacheSavedAt = 0;
    if (savepaths::runningClassic()) {
        savepaths::migrateSaveFile(transportCachePath(), savepaths::saveFile("transport_cache.txt"));
        savepaths::migrateSaveFile(transportCachePath(), "sdmc:/3ds/w3dproto/transport_cache.txt");
    }
    FILE* f = fopen(transportCachePath().c_str(), "rb");
    if (!f) return;
    char line[200];
    while (fgets(line, sizeof line, f)) {
        if (line[0] == 'S') {
            unsigned t = 0;
            if (sscanf(line + 1, "%u", &t) == 1) cacheSavedAt = t;
        } else if (line[0] == 'R') {
            unsigned e = 0, d = 0, p = 0;
            unsigned long long guid = 0;
            // Ignore the obsolete guessed phase-correction column from the previous build.
            if (sscanf(line + 1, "%u %u %u %llx", &e, &d, &p, &guid) == 4 && e && d && (guid >> 48) == 0x1FC0u)
                cacheLines.push_back(TransportCacheLine{e, d, p, (uint64_t)guid});
        }
    }
    fclose(f);
}

static void saveTransportCache(w3n::GameSession* g) {
    if (!g) return;
    const auto items = g->objects.transportMemory(g_login.sessionMs());
    if (items.empty()) return;   // a failed login must not wipe what we remember
    savepaths::ensureVersionSaveDir();
    std::string text = "S " + std::to_string((unsigned)time(nullptr)) + "\n";
    char line[96];
    for (const auto& m : items) {
        snprintf(line, sizeof line, "R %u %u %u %llx\n", (unsigned)m.entry, (unsigned)m.display,
                 (unsigned)m.progress, (unsigned long long)m.guid);
        text += line;
    }
    if (!savepaths::writeFileAtomic(transportCachePath(), text))
        perf::event("transport cache could not be written");
}

// 6.59: game objects whose model is a building (OWMO entries: Turtle WoW's houses, towers, ruins) - their parts (groups and furniture)
// at the object's place, turn and scale, drawn through the scene models with the world's building light. Up to the draw distance
// (+ the building's radius); unused ones are let go by the streamer after 30 s.
static void addObjectBuildings(w3n::GameSession& g, uint32_t nowMs, const float camPos[3], float drawDist, std::vector<SceneModel>& out) {
    streamerObjWmoTick(nowMs);
    // 7.27: one line per transport per second - where the client puts it, whether its model is in the pack and loaded,
    // and how far it is from us. (7.26 wrote one line a second shared by all of them: only the first transport in the
    // table's order ever reached the log, which made a transport look absent when it was not.)
    static uint32_t lastDump = 0;
    const bool dumpNow = nowMs - lastDump > 1000;
    if (dumpNow) lastDump = nowMs;
    for (auto& [guid, o] : g.objects.all()) {
        if (o.type != w3n::ObjType::GameObject || !o.hasPos || !o.displayId()) continue;
        const uint32_t did = 0x80000000u | o.displayId();
        const bool owmo = streamerHasObjWmo(did);
        const w3n::TransportPose* shipPose = g.objects.transportPose(guid);
        if (o.isPathTransport() && shipPose && shipPose->map != g.mapId()) continue;
        if (o.transportOutOfRange && !shipPose) continue;
        float p[3], yaw;
        o.positionAt(nowMs, p, &yaw);
        const ObjWmo* w = owmo ? streamerObjWmo(did, p, nowMs) : nullptr;   // also starts the load
        if (o.predicted) {   // 7.28: our own guess - only in the map its phase puts it in
            const w3n::TransportPose* tp = g.objects.transportPose(guid);
            if (!tp || tp->map != g.mapId()) continue;
        }
        if (dumpNow && o.hasTransportProgress) {
            const float dx = p[0] - camPos[0], dy = p[1] - camPos[1], dz = p[2] - camPos[2];
            const w3n::TransportPose* tp = g.objects.transportPose(guid);
            uint32_t period = 0, generatedPeriod = 0;
            if (const w3n::ObjectTable::GoInfo* gi = g.objects.goInfo(o.entry()))
                if (const w3n::TransportPath* path = g.objects.transports.path(gi->data[0], (float)gi->data[1], (float)gi->data[2])) {
                    generatedPeriod = path->period();
                    period = g.objects.transports.period(o.entry(), generatedPeriod);
                }
            const uint32_t phase = period ? (o.transportProgress + (nowMs - o.posMs)) % period : 0;
            perf::event("transport %llx entry %u display %u at %.1f %.1f %.1f, pose map %u (we are %u), phase %u of %u, "
                        "%.0f yd, moving %d, model %s, generated period %u",
                        (unsigned long long)guid, (unsigned)o.entry(), (unsigned)o.displayId(), p[0], p[1], p[2],
                        tp ? (unsigned)tp->map : 0u, (unsigned)g.mapId(), (unsigned)phase,
                        (unsigned)period, sqrtf(dx * dx + dy * dy + dz * dz), tp && tp->moving ? 1 : 0, !w ? "NONE" : "loaded",
                        (unsigned)generatedPeriod);
        }
        float scale = o.fieldF(w3n::UF::OBJECT_SCALE_X);
        if (!(scale > 0.05f && scale < 20.0f)) scale = 1.0f;
        if (!o.predicted && owmo) {
            if (w&&std::isfinite(yaw)) streamerObjWmoPlace(w,p,yaw,scale,guid);
            else streamerObjWmoUnavailable(did,p,scale);
        }
        if (!w) continue;   // its floors and walls for this frame's walking (7.08: and whose they are)
        const float dx = p[0] - camPos[0], dy = p[1] - camPos[1], dz = p[2] - camPos[2];
        const float reach = drawDist + w->radius * scale;
        if (dx * dx + dy * dy + dz * dz > reach * reach) continue;
        const float c = cosf(yaw), s = sinf(yaw);
        for (size_t k = 0; k < w->parts.size(); ++k) {
            const ObjWmoPart& part = w->parts[k];
            SceneModel sm;
            sm.model = part.model;
            const float lx = part.pos[0] * scale, ly = part.pos[1] * scale, lz = part.pos[2] * scale;
            sm.pos[0] = p[0] + c * lx - s * ly;
            sm.pos[1] = p[1] + s * lx + c * ly;
            sm.pos[2] = p[2] + lz;
            sm.rot[0] = part.rot[0]; sm.rot[1] = part.rot[1]; sm.rot[2] = part.rot[2] + yaw;   // Rz(yaw) * Rz Ry Rx
            sm.scale = part.scale * scale;
            sm.fxKey = 0x40000000u | ((uint32_t)(guid & 0xFFFFFu) << 10) | (uint32_t)(k & 0x3FFu);   // (lamps' flames; never an address)
            sm.building = true;
            sm.light = part.light;
            out.push_back(sm);
        }
    }
}

#if defined(W3D_ELF_PAD) && W3D_ELF_PAD > 0
// (CMakeLists.txt: room for vita-elf-create's module data at the end of the code segment)
extern "C" __attribute__((used)) const unsigned char w3d_elf_pad[W3D_ELF_PAD] = {1};
#endif

// Lighting phase 4: the map's local light catalog in perf_events.txt (absent, loaded or why it was rejected; its memory)
static void logLocalLights() {
    const LocalLightStats st = streamerLocalLightStats();
    perf::event("local lights: %s; %lu lights, %lu groups, %lu tile refs; LLIT %lu B, resident %lu B, load peak %lu B",
                streamerLocalLightStatusName(st.status), (unsigned long)st.total, (unsigned long)st.groups, (unsigned long)st.tileRefs,
                (unsigned long)st.serializedBytes, (unsigned long)st.residentBytes, (unsigned long)st.peakLoadBytes);
}

int main() {
#if defined(W3D_ELF_PAD) && W3D_ELF_PAD > 0
    { volatile unsigned char keep = w3d_elf_pad[0]; (void)keep; }   // (kept by the linker)
#endif
    crashInstall();   // 6.31: crash.txt on a CPU exception
    osSetSpeedupEnable(true);  // 804 MHz + L2 on New 3DS
    gfxInitDefault();
    romfsInit();
    PrintConsole bottom;
    consoleInit(GFX_BOTTOM, &bottom);
    {   // 6.32b: the memory the system gave (a CIA in the 178 MB mode: region 182272 KB, heap 49152 KB) - on the touch screen
        // until the game draws there, so a launch that stops early still says how far it got
        printf("w3dproto: region %lu KB, heap %lu KB, linear %lu KB\n%s\n", (unsigned long)(osGetMemRegionSize(MEMREGION_APPLICATION) / 1024),
               (unsigned long)(__ctru_heap_size / 1024), (unsigned long)(__ctru_linear_heap_size / 1024),
               envIsHomebrew() ? "(3dsx)" : "(CIA)");
    }
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 8);   // 2 MB: thousands of draws per frame

    C3D_RenderTarget* top = C3D_RenderTargetCreate(240, 400, TOP_COLOR_FMT, TOP_DEPTH_FMT);
    C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
    rendererInit();
    if (!godrays::init()) perf::event("god rays: could not start (no shader or buffers)");   // WoWVita
    if (!shadows::init()) perf::event("shadows: could not start (no shader or buffers)");   // WoWVita
    // UI stages 1/7: the touch screen through the GPU while in the game; ui.w3dp (optional) gives the skin
    C3D_RenderTarget* bottomT = C3D_RenderTargetCreate(240, 320, GPU_RB_RGBA8, C3D_DEPTHTYPE(-1));
    if (bottomT) C3D_RenderTargetSetOutput(bottomT, GFX_BOTTOM, GFX_LEFT, BOTTOM_TRANSFER_FLAGS);
    uiRenderInit();
    fsrScene::init();   // 7.27: FSR-lite blit shader (no VRAM until a mode is chosen)
    portrait::init();   // UI stage 8: the unit frames' portraits (two 64x64 textures in VRAM, before the streamer fills it)
    findPack();   // probe the data and order the startup candidates (chosen version first)
    bool bottomGpu = false;   // the GPU drew the touch screen last (the console must clear it before printing)

    g_report.linearAtStart = linearSpaceFree();
    g_report.vramAtStart = vramSpaceFree();
    g_report.appRegion = osGetMemRegionSize(MEMREGION_APPLICATION);

    // Try each candidate in order until one actually starts: its pack set opens (a mixed or
    // corrupt set is refused there) and its side files are in its own folder (never borrowed
    // from the other version). A candidate that fails falls through to the next — the other
    // copy of the same version, then the other version this build can run — with the failure
    // kept for a plain notice. Startup stops only when nothing usable remains, and then the
    // fail screen names everything that was found and why it could not run.
    PackIndex index;
    char err[1024] = "No game data found. Copy a classic conversion into ux0:data/wowvita/classic/ "
                     "or a Wrath one into ux0:data/wowvita/wrath/.";
    const char* packPath = nullptr;
    bool ok = false;
    std::vector<std::string> candidateFailures;
    if (g_candidates.empty() && !g_packError.empty())
        snprintf(err, sizeof err, "%s", g_packError.c_str());
    for (size_t i = 0; i < g_candidates.size() && !ok; ++i) {
        const StartupCandidate& cand = g_candidates[i];
        if (g_initialPack != cand.path || !g_gameProfile || g_gameProfile->id != cand.version)
            adoptChosenPack(cand.path, cand.version);   // re-adopt: folder, saves, side-file rules
        index = PackIndex();
        char candErr[512] = {0};
        if (!index.open(cand.path.c_str(), candErr, sizeof candErr)) {
            candidateFailures.push_back(describeCandidate(cand) + " could not be used: " + candErr);
            perf::event("game version candidate failed: %s", candidateFailures.back().c_str());
            continue;
        }
        if (!g_gameProfile->supportedInBuild) {
            // Recognised data this build cannot run yet (Wrath, until that side merges): name
            // it plainly instead of feeding it to the classic protocol and world code. This
            // candidate is only reached when no supported version's data is present, so there
            // is nothing to fall back to.
            snprintf(err, sizeof err,
                     "%s (%s) data found in %s, but this build does not include %s support yet.%s\n"
                     "Classic (1.12.1) data runs as before; keep each version in its own folder (classic/ or wrath/).",
                     g_gameProfile->name, g_gameProfile->clientVersion,
                     displayDataPath(g_packDir).c_str(), g_gameProfile->name,
                     g_choice.preferred == cand.version
                         ? " Your saved game version (ux0:data/wowvita/saves/game_version.txt) asks for it; "
                           "with no usable Classic data on the card there is nothing to fall back to."
                         : "");
            break;
        }
        const std::vector<datapaths::SideFileProblem> sideProblems = datapaths::validateSideFiles();
        if (!sideProblems.empty()) {
            const datapaths::SideFileProblem& first = sideProblems[0];
            std::string failure = describeCandidate(cand) + " could not be used: " +
                (first.wrongType
                     ? first.file + " in " + displayDataPath(first.foundIn) + "/ is " +
                           (datapaths::sideFileIsFolder(first.file)
                                ? "a plain file, but it must be a folder"
                                : "a folder, but it must be a plain file") +
                           ". Replace it with the real " + first.file + " from the conversion."
                     : "side file " + first.file + " is in " + displayDataPath(first.foundIn) +
                           "/ but missing from " + displayDataPath(first.expectedDir) +
                           "/. Each version's side files must stay in its own folder; they are "
                           "never borrowed from the other version.");
            if (sideProblems.size() > 1) {
                failure += " (" + std::to_string(sideProblems.size() - 1) + " more in the wrong folder:";
                for (size_t k = 1; k < sideProblems.size() && k < 4; ++k)
                    failure += (k > 1 ? ", " : " ") + sideProblems[k].file;
                failure += ")";
            }
            if (!first.wrongType)
                failure += " Copy or move the file(s) into " + displayDataPath(first.expectedDir) + "/.";
            candidateFailures.push_back(failure);
            perf::event("game version candidate failed: %s", candidateFailures.back().c_str());
            index = PackIndex();
            continue;
        }
        ok = true;
        packPath = g_initialPack.c_str();
        addStartupNotices(cand, candidateFailures, index.warnings);
    }
    if (!ok && !candidateFailures.empty()) {
        std::string all = "No usable game data could be started.";
        for (const std::string& failure : candidateFailures) all += "\n" + failure;
        for (size_t i = 0; i < g_probeFound.unreadableCount; ++i) {
            const gamever::Slot slot = g_probeFound.unreadableSlots[i];
            all += std::string("\nThe map pack in ") +
                   (slot == gamever::Slot::Root ? "ux0:data/wowvita/ (map0.w3dp)"
                                                : std::string("ux0:data/wowvita/") + slotFolderName(slot)) +
                   " also cannot be read (" + g_unreadableWhy[(size_t)slot - 1] + ").";
        }
        for (size_t i = 0; i < g_probeFound.unknownCount; ++i)
            all += std::string("\nData in ") + slotFolderName(g_probeFound.unknowns[i].slot) +
                   " is from a game version this build does not know (tag " +
                   std::to_string(g_probeFound.unknowns[i].tag) + ").";
        if (g_preferenceUnrecognised)
            all += "\nYour saved game version in ux0:data/wowvita/saves/game_version.txt could not be "
                   "read (it must hold exactly \"classic\" or \"wrath\") and was ignored.";
        // The other version present but not runnable in this build is named too, so the
        // player can tell "broken" from "not in this build yet".
        for (uint32_t id : {(uint32_t)W3D_GAME_CLASSIC, (uint32_t)W3D_GAME_WRATH}) {
            const bool present = id == W3D_GAME_CLASSIC ? g_versionsFound.classic : g_versionsFound.wrath;
            const gamever::Profile* p = gamever::profile(id);
            if (present && p && !p->supportedInBuild)
                all += std::string("\n") + p->name + " (" + p->clientVersion +
                       ") data is present, but this build does not include " + p->name +
                       " support yet.";
        }
        all += "\nFix or replace the broken data, or delete it and copy a complete conversion "
               "into ux0:data/wowvita/classic/ or ux0:data/wowvita/wrath/.";
        snprintf(err, sizeof err, "%s", all.c_str());
    }
    if (ok) {
        // ui.w3dp lives with the running version's packs, so it opens only once the running
        // candidate is settled. ui packs carry a PINF tag; a wrong-version one is refused
        // (stub skin) instead of silently skinning one version with the other's interface.
        // Legacy ui packs have no PINF and read as classic.
        const uint32_t uiVersion = g_gameProfile ? g_gameProfile->id : (uint32_t)W3D_GAME_CLASSIC;
        ui::assets().open(datapaths::dataFile("ui.w3dp").c_str(), nullptr, 0, uiVersion);
        ui::assets().openMaps(datapaths::dataFile("ui_maps.w3dp").c_str(), uiVersion);   // the maps alone, converted again without the rest
    }
    if (ok) ok = streamerInit(&index, err, sizeof err);
    if (ok) pvs::load(index.path, index.buildId);   // 6.54
    if (ok) hlod::load(index.path, index.buildId);   // 6.57
    if (!ok) {
        fail(err);
        fsrScene::shutdown();
    godrays::shutdown();
    shadows::shutdown();
        rendererShutdown();
        C3D_Fini();
        romfsExit();
        gfxExit();
        return 0;
    }
    // Nonblocking modal: network and streaming continue in the normal frame loop.
    std::vector<uint32_t> acknowledgedDataRevisions;
    bool revisionReleased = false;
    auto revisionWarning = [&]() {
        return index.needsReconversion() &&
            std::find(acknowledgedDataRevisions.begin(), acknowledgedDataRevisions.end(), index.dataRevision) == acknowledgedDataRevisions.end();
    };
    auto drawRevisionWarning = [&](int w, int h) {
        HudList list;
        char revisions[96];
        snprintf(revisions, sizeof revisions, "Installed: %u   Required: %u", (unsigned)index.dataRevision, (unsigned)index.minDataRevision());
        const int y = h/2-92;
        list.rect(0, 0, w, h, ui::kBg);
        list.rect(12, y, w-24, 184, ui::kBgLight);
        list.outline(12, y, w-24, 184, ui::kFrame);
        list.textCentered(w/2, y+15, "Data Reconversion Required", ui::kGold, true, ui::Font::Normal);
        list.textCentered(w/2, y+50, "Your converted game data is outdated.", ui::kText, true, ui::Font::Normal);
        list.textCentered(w/2, y+71, "Please reconvert with the latest converter.", ui::kText, true, ui::Font::Normal);
        list.textCentered(w/2, y+98, revisions, ui::kGrey, true, ui::Font::Normal);
        list.rect(w/2-78, y+128, 156, 32, ui::kRowSel);
        list.outline(w/2-78, y+128, 156, 32, ui::kFrame);
        list.textCentered(w/2, y+137, "A: Continue", ui::kGold, true, ui::Font::Normal);
        uiDraw(list, w, h);
    };
    snprintf(g_report.packPath, sizeof g_report.packPath, "%s", packPath);
    for (const W3dEntry& e : index.entries) g_report.tilesInPack += e.type == W3D_ENTRY_TERRAIN;

    // Spawn above the centre of the region.
    int ctx = (index.minTileX + index.maxTileX) / 2, cty = (index.minTileY + index.maxTileY) / 2;
    if (!index.hasTile(ctx, cty))
        for (const W3dEntry& e : index.entries)
            if (e.type == W3D_ENTRY_TERRAIN) { ctx = (int)(e.id / 64); cty = (int)(e.id % 64); break; }
    Camera cam;
    cam.pos[0] = (32.0f - cty - 0.5f) * kTileSize;
    cam.pos[1] = (32.0f - ctx - 0.5f) * kTileSize;
    cam.pos[2] = 0;
    int distIdx = 1;
    cam.drawDist = kDrawDists[distIdx];
    rendererSetProjection(cam.drawDist);
    const float spawn[2] = {cam.pos[0], cam.pos[1]};

    // 6.37: no wait for a tile here any more. Up to 6.36 the start waited (up to 20 s) for the tile in the middle of the pack -
    // a place nobody plays at - and then streamed the world around it behind the login screens, reading the card and filling
    // VRAM the glue scene needed. The login screens now stream nothing of the world (streamerSetWorldWanted, main loop); the
    // offline flight puts the camera over the ground once that tile is in (camPlaced).
    bool camPlaced = false;
    const u64 t0 = svcGetSystemTick();
    float ground = 0;   // (scratch, used further down)
    consoleClear();

    g_login.setGameVersions(g_versionsFound.classic, g_versionsFound.wrath,
                            g_gameProfile ? (int)g_gameProfile->id : (int)W3D_GAME_CLASSIC);
    g_login.init();
    for (const std::string& problem : savepaths::migrationProblems()) {
        perf::event("save migration: %s", problem.c_str());
        addPackNotice("A saved file could not be moved into place: " + displayDataPath(problem));
    }
    if (!g_packNotice.empty()) g_login.showStartupNotice(g_packNotice);
    std::string netNote;

    RenderSettings rs;
    int detailIdx = 1;
    bool walk = false;
    // Online character state (stage 5): feet position, jump, last held direction.
    float pl[3] = {0, 0, 0}, plVz = 0;
    float fallFromZ = 0; bool airborne = false, jumped = false, wasOnlineWalk = false, onFloor = false, wasServerMove = false, wasServerMoveSent = false;
    fall_diag::Ring fallRing;   // stage 0 (#170): airborne trajectory, dumped on long falls
    swim::State swimState;           // stage 5.26: momentum of a plunge, floating back up
    bool wallHit = false;          // a wall stopped/deflected this frame's step (HUD)
    std::vector<W3dBlockBox> doorBoxes;   // stage 5.41: closed doors near us
    std::vector<StaticDeck> staticDecksNear;   // 6.14: platforms among the objects near us
    // 6.14: the last place where the character stood on solid ground for a moment: where a fall into nothing (no terrain, no
    // floor, no object under us) puts it back.
    float safePos[3] = {0, 0, 0};
    bool safeValid = false;
    float groundedFor = 0;
    uint32_t fallRescues = 0;
    uint32_t terrainHoldEvents = 0, rejectedWalkFrames = 0, verticalHoldFrames = 0, arrivalHoldFrames = 0;
    bool floorHeldLogged = false;   // 6.16
    float wallUs = 0, wallUsShown = 0;   // wall test time accumulated per HUD refresh
    uint32_t heldDir = 0;
    uint32_t standSentMs = 0;   // sitting and walking off: stand up first (CMSG_STANDSTATECHANGE 0)
    // Third-person camera (online walking): orbits the character's eyes at camDist yards along the look
    // direction; D-pad up/down zooms, 0 = first person. eye = smoothed head position.
    float camDist = 5.0f, eye[3] = {0, 0, 0};
    bool eyeValid = false;
    // Riding a ship or zeppelin (stage 5.21): offset on the transport; the world position is derived from it every frame.
    struct Ride { uint64_t guid = 0; float lx = 0, ly = 0, lz = 0, lo = 0, shipO = 0; } ride;
    uint32_t rideSeenStamp = 0;
    // WoWVita: after a zeppelin / ship carried us to another map, the passenger is held at its offset on the transport
    // until the transport's floor (its deck box, or its model's collision streamed in) is under the feet - the loading
    // screen used to let go as soon as the transport had a position, and the walker fell through a zeppelin whose model
    // had not loaded yet (into the sea below). Never release just because a timer expired.
    bool rideAwaitingFloor = false;
    bool rideEstablished = false; // distinct from a server-provided arrival awaiting its first deck
    uint32_t rideHoldFrames = 0;
    // 7.24: a zeppelin that carries us to another continent sends the position ON the transport in SMSG_NEW_WORLD. The
    // transport object arrives in the new map a little later; until it does, the ride is parked here and the world waits.
    struct PendingTransport { bool active = false; uint32_t entry = 0; float lx = 0, ly = 0, lz = 0, lo = 0; uint64_t oldGuid = 0; } pendingTransport;
    std::vector<Marker> markers;
    markers.reserve(260);
    CreatureView creatureView;
    CreatureView wardrobeView;
    std::vector<CreatureSeen> wardrobeSeen;
    std::vector<CreatureInstance> wardrobeInstances;
    g_deckView = &creatureView;   // (transportDeck: an elevator's deck from its model)
    // Stage 5.29: the 3D scene of the login screens (a GLUE entry: a static backdrop model, its camera and the character's
    // mark) and the character standing in it.
    struct GlueStage {
        uint32_t id = ~0u;
        W3dGlueScene g{};
        bool have = false;
        Model* model = nullptr;
        bool active() const { return id != ~0u; }
        void set(uint32_t sceneId) {
            if (sceneId == id) return;
            release();
            id = sceneId;
            have = streamerReadEntry(W3D_ENTRY_GLUE, sceneId, &g, sizeof g) && g.modelId;
            // 6.99: Turtle WoW's races in a pack without their scene: the nearest one (Goblin - the Orcs' Durotar, High Elf - the
            // Night Elves' forest) instead of the character alone on the clear colour
            if (!have && (sceneId == 9 || sceneId == 10))
                have = streamerReadEntry(W3D_ENTRY_GLUE, sceneId == 9 ? 2u : 4u, &g, sizeof g) && g.modelId;
            if (have) model = streamerAcquireItemModel(g.modelId);
        }
        bool ready() const { return model && model->h && model->state == AssetState::Ready && model->texturesReady(); }
        void release() {
            if (model) streamerReleaseItemModel(model);
            model = nullptr;
            have = false;
            id = ~0u;
        }
    } glueStage;
    CreatureView glueView;
    std::vector<CreatureSeen> glueSeen;
    std::vector<CreatureInstance> glueCreatures;
    std::vector<SceneModel> glueModels;
    uint32_t glueRevShown = 0;
    GameUi gameUi;
    SoundWorld soundWorld;           // melee, spells, deaths, aggro, footsteps -> positioned sounds
    VoiceDirector voices;            // UI stage 8: what NPCs and our character say
    SpellView spellView;             // stage 5.33: what spells look like
    std::vector<SceneModel> spellModels, buildingModels, combinedModels;
    g_spellViewPtr = &spellView;
    std::vector<SoundReq> soundReqs;
    // Controller (stage 5.11): scheme + settings from pad.txt (an Old 3DS without ZL/ZR/C-Stick defaults to Old 3DS),
    // hotbars per character, the character's own facing (New 3DS: separate from the camera).
    PadConfig padCfg;
#if !defined(W3D_COMPAT)
    {
        bool isNew = true;
        APT_CheckNew3DS(&isNew);
        if (!isNew) padCfg.scheme = PadScheme::Old3DS;
    }
#endif
    savepaths::migrateKnownSaveFiles();   // layouts/saves/settings into saves/ (one folder to back up)
    minimapzoom::Slider miniSlider;   // WoWVita: the minimap zoom slider (hold the minimap; minimap_zoom.hpp)
    bool g_miniZoomSlider = false;    // ... and whether it is up, for the HUD
    char padPath[96];
    snprintf(padPath, sizeof padPath, "%s/pad.txt", savepaths::saveDir().c_str());
    if (!padCfg.load(padPath)) {
        // Migration could not move a legacy pad.txt: read it where it is, so the first
        // settings write copies real values instead of sealing defaults over them.
        savepaths::recoverAtomicWrite(padPath);
        if (!padCfg.load(padPath)) padCfg.load("sdmc:/3ds/w3dproto/pad.txt");
    }
    if (!padCfg.langFromFile) {   // first run (or a pad.txt with no language line): the converted
                                  // data's language is the interface language too, not English
                                  // sealed over it by the first settings save
        const int seed = ui::languageIndex(datapaths::currentLanguage().c_str());
        if (seed >= 0) padCfg.lang = seed;
    }
#if defined(W3D_COMPAT)
    compatSetBarOpacity(padCfg.barOpacity);
    compatSetL2R2(padCfg.scheme == PadScheme::Old3DS ? 0 : padCfg.l2r2);   // (Classic: L / R are its own buttons)
    compatSetRearCompanion((padCfg.companionKeys || padCfg.l3r3Keys) ? 1 : 0);   // the rear key sections
    if (padCfg.layout >= 0) compatLayoutSet(padCfg.layout);
#endif
    rendererSetHorizon(kHorizons[std::clamp(padCfg.horizon, 0, 2)]);   // 6.34b
    distIdx = std::clamp(padCfg.drawDist, 0, 3);   // the saved draw distance from the first frame, not the default
    cam.drawDist = kDrawDists[distIdx];
    rendererSetProjection(cam.drawDist);
    ui::setDarkMode(padCfg.darkMode);   // WoWVita: dark UI theme from the first frame (login/glue too)
    ui::setLanguage(padCfg.lang);   // 6.20: the language from the first frame on (the main menu too); 7.15: loads lang_<code>.txt
    rs.effects = padCfg.effects;
    rs.doodads = padCfg.doodads;   // small scenery as saved, from the first frame
    compat::cpu::probeFourthCore();   // WoWVita: CapUnlocker? (probe thread, read-back; changes no worker's mask)
    compat::cpu::setFourthCoreEnabled(padCfg.fourthCore);   // live-applied to registered workers; fallback is structural
    perf::init(kOutDir, padCfg.perfLog);   // stage 6: perf.csv (a row a second) + perf_events.txt
    {
        const compat::cpu::Status cs = compat::cpu::status();
        perf::event("cpu: fourth core available=%s enabled=%s utilized=%s (%d workers, %d fallbacks)",
                    cs.available ? "yes" : "no", cs.enabled ? "yes" : "no", cs.utilized ? "yes" : "no",
                    cs.workers, cs.fallbacks);
        if (padCfg.fourthCore && !cs.available)
            perf::event("cpu: Fourth CPU Core is on but CapUnlocker was not detected; running on three cores");
    }
    if (FILE* lr = fopen("sdmc:/3ds/w3dproto/last_run.txt", "w")) {   // which build ran last, and whether its log files could be written
        fprintf(lr, "WoWVita build %d, compiled %s %s\n%s\n", (int)W3D_BUILD_NUM, __DATE__, __TIME__, perf::status());
        fclose(lr);
    }
#if defined(W3D_COMPAT)
#ifdef W3D_LITE
    perf::event("WoWVita Lite build %d", (int)W3D_BUILD_NUM);
#else
    perf::event("WoWVita build %d", (int)W3D_BUILD_NUM);
#endif
    perf::event("controls: layout %d (saved %d), L2/R2 from %s", compatLayoutMode(), padCfg.layout,
                padCfg.l2r2 == 1 ? "rear touchpad" : padCfg.l2r2 == 2 ? "L / R" : "touch buttons");
#endif
    perf::event("PVS: %s", pvs::status());   // 6.54
    logLocalLights();   // lighting phase 4: the LLIT catalog of this map (counts, memory, rejected / malformed)
    perf::event("horizon: %s", hlod::status());   // 6.57
    perf::event("streamer: %s", streamerIoStatus());   // WoWVita
    perf::event("pack %s: %d tiles, %lu index entries", g_report.packPath, g_report.tilesInPack, (unsigned long)index.entries.size());
    // Top screen mode (Settings): 800x240 wide, or stereoscopic 3D with a second target for the right eye.
    C3D_RenderTarget* topWide = nullptr;
    C3D_RenderTarget* topRight = nullptr;
    int topModeNow = 0;
    // Stage 6.5: no VRAM held back for the other modes any more (5.31 kept 1.5 MB free in 400x240 for switching to 800x240:
    // perf log - 476 textures, 2.4 MB, in the slower linear memory meanwhile). A target that does not fit now moves the
    // farthest textures out of VRAM (streamerEvictVram, a GX copy each) and tries again.
    constexpr size_t kWideBytes = 240 * 800 * TOP_BYTES_PER_PIXEL, kRightBytes = 240 * 400 * TOP_BYTES_PER_PIXEL;
    constexpr size_t kTopBytes = 240 * 400 * TOP_BYTES_PER_PIXEL;   // 6.49b: the 400x240 target is made again after the wide mode
    auto makeTarget = [&](int w, size_t bytes) -> C3D_RenderTarget* {
        // 6.43: never the last bytes of VRAM (vram_guard.hpp): without room it is made only after textures moved out
        C3D_RenderTarget* t = vramRoomFor((u32)bytes) ? C3D_RenderTargetCreate(240, w, TOP_COLOR_FMT, TOP_DEPTH_FMT) : nullptr;
        if (!t) {   // colour (RGB8) and depth (24): two blocks of 240 x w x 3 bytes, each in one piece (6.49; were 4 + 4)
            const uint32_t blocks[2] = {240u * (uint32_t)w * 3u, 240u * (uint32_t)w * 3u};
            const uint32_t moved = streamerEvictVram(blocks, 2);
            t = vramRoomFor((u32)bytes) ? C3D_RenderTargetCreate(240, w, TOP_COLOR_FMT, TOP_DEPTH_FMT) : nullptr;
            perf::event("VRAM for a %dx240 target: %lu KB of textures moved to linear memory - %s", w, (unsigned long)(moved / 1024),
                        t ? "created" : "STILL no room");
        }
        return t;
    };
    auto applyTopMode = [&](int want) {
        if (want == topModeNow) return;
        // leave the old mode
        if (topModeNow == 1) {
            // 6.49b: the 400x240 target was freed for the wide one; made again in the VRAM the wide one leaves (always room: 1125 KB
            // freed, 562 needed). Should it still fail, the wide target comes back and the mode stays wide.
            gfxSetWide(false);
            C3D_RenderTargetDetachOutput(topWide);
            C3D_RenderTargetDelete(topWide);
            topWide = nullptr;
            if (!top) top = makeTarget(400, kTopBytes);
            if (!top) {
                topWide = makeTarget(800, kWideBytes);
                if (topWide) {
                    gfxSetWide(true);
                    C3D_RenderTargetSetOutput(topWide, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
                    netNote = "400x240: not enough VRAM";
                    return;   // (still wide)
                }
                // neither: nothing to draw on - should not happen; the next frame retries through the menu
                netNote = "top screen: not enough VRAM";
                return;
            }
            C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
        } else if (topModeNow == 2) {
            gfxSet3D(false);
            C3D_RenderTargetDetachOutput(topRight);
            C3D_RenderTargetDelete(topRight);
            topRight = nullptr;
            rendererSetEye(0);
        }
        topModeNow = 0;
        if (want == 1) {
            topWide = makeTarget(800, kWideBytes);
            if (!topWide && top) {   // 6.49b: the 400x240 target goes anyway in wide mode - free it first and try again
                C3D_RenderTargetDetachOutput(top);
                C3D_RenderTargetDelete(top);
                top = nullptr;
                topWide = makeTarget(800, kWideBytes);
                if (!topWide) {
                    top = makeTarget(400, kTopBytes);
                    if (top) C3D_RenderTargetSetOutput(top, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
                }
            }
            if (topWide) {
                gfxSetWide(true);
                // 6.49b: the 400x240 target is not drawn on in wide mode: its 562 KB of VRAM go to textures (it was kept, idle)
                if (top) {
                    C3D_RenderTargetDetachOutput(top);
                    C3D_RenderTargetDelete(top);
                    top = nullptr;
                }
                C3D_RenderTargetSetOutput(topWide, GFX_TOP, GFX_LEFT, DISPLAY_TRANSFER_FLAGS);
                topModeNow = 1;
            } else {
                netNote = "800x240: not enough VRAM";
            }
        } else if (want == 2) {
            topRight = makeTarget(400, kRightBytes);
            if (topRight) {
                gfxSet3D(true);
                C3D_RenderTargetSetOutput(topRight, GFX_TOP, GFX_RIGHT, DISPLAY_TRANSFER_FLAGS);
                topModeNow = 2;
            } else {
                netNote = "3D: not enough VRAM";
            }
        }
    };
    // 7.27: FSR-lite scene target. The chosen width is in the 400-wide HUD
    // space; the wide 800x240 mode doubles it so the extra horizontal samples
    // are kept. A mode change is applied on the fly (outside C3D_FrameBegin).
    auto fsrUpdate = [&]() -> bool {
        const int mode = std::clamp(padCfg.fsr, 0, 4);
        if (mode == 0) {
            fsrScene::release();
            return false;
        }
        if (!fsrScene::init()) {
            netNote = "FSR: shader failed";
            return false;
        }
        static const int kLogical[5] = {0, 400, 320, 240, 200};   // sharp, 320, 240, 200
        const int logical = kLogical[mode];
        const int mul = topModeNow == 1 ? 2 : 1;   // wide: twice the horizontal samples, same aspect
        const int w = logical * mul, h = logical * 3 / 5;
        if (fsrScene::ensure(w, h)) return true;
        u32 blocks[2];
        fsrScene::vramBlocks(w, h, blocks);
        const uint32_t moved = streamerEvictVram(blocks, 2);
        if (fsrScene::ensure(w, h)) {
            perf::event("FSR %dx%d (%s): %lu KB of textures moved to linear memory", w, h,
                        topModeNow == 1 ? "wide" : "normal", (unsigned long)(moved / 1024));
            return true;
        }
        perf::event("FSR %dx%d: not enough VRAM after moving %lu KB - direct rendering", w, h, (unsigned long)(moved / 1024));
        netNote = "FSR: not enough VRAM";
        return false;
    };
    applyTopMode(padCfg.topMode);
    fsrUpdate();
    // Sound: sdmc:/3ds/w3dproto/sound/ from w3dconv --sound (else built-in blips); the DSP firmware is OpenDSP, linked in
    audio::init(datapaths::dataFile("sound").c_str());
    audio::setVolumes(padCfg.musicVol, padCfg.sfxVol, padCfg.ambVol);
    soundWorld.load(audio::soundsTxt());
    Pad pad;
    CameraFollow camFollow;   // WoWVita (#339): camera-follow smoothing / manual-orbit override state
    ActionLayout bars;
    CompanionKeys compKeys;          // WoWVita: the rear touchpad's L2 / R2 companion hotkey sets, per character
    std::string compKeysPath;
    std::string barsPath;
    bool barsAutofill = false;   // no bars file at world entry: fill once the spells arrive (below)
    float charYaw = 0;
    float portalHold = 0;   // seconds the portal has been closed without a new map
    HudList hud;   // top-screen game HUD (stage 5.9), rebuilt every frame while online
    HudList hudTouch;   // WoWVita: the top screen's touch buttons (micro menu, L2 / R2) on their own scale
    bool clearHud = false, clearHudSelect = false;   // .clearhud: clean world view until Select
    int worldGen = 0;   // bumps at every world entry: input statics from the last character must not follow
    // 7.04: intro cinematics (sound/cinematics.txt of w3dconv --sound): the camera flies the intro's path, the narration plays,
    // A or B skips; the server hears CMSG_COMPLETE_CINEMATIC when it ends. Without the file the intro is answered at once.
    cine::Table cineTable;
    const bool haveCine = cineTable.load(datapaths::dataFile("sound/cinematics.txt"));
    perf::event("cinematics: %s", haveCine ? "sound/cinematics.txt read" : "no sound/cinematics.txt - intros are skipped");
    struct CinePlay { const cine::Sequence* s = nullptr; uint32_t id = 0, startMs = 0; size_t nextSound = 0; float yaw = 0, pitch = 0; };
    CinePlay cinPlay;
    HudList cineHud;
    std::vector<CreatureSeen> seen;
    std::vector<CreatureInstance> creatures;
    CreatureInstance portraitInst[2] = {};                  // UI stage 8: ours and the target's, for the portraits
    const CreatureInstance* portraitUnit[2] = {nullptr, nullptr};
    uint64_t portraitGuid[2] = {0, 0};
    Bench bench;
    u64 lastTick = svcGetSystemTick(), fpsStart = lastTick, startTick = lastTick;
    u32 fpsFrames = 0;
    float fps = 0;
    double cpuMsLast = 0;
    FrameCounters fc;

    // Map change (Azeroth <-> Kalimdor, ship/zeppelin crossings, portals): every map is its own pack
    // Portal effect of a map change (stage 5.24). While the map pack is swapped the world cannot be drawn, so the
    // wait loops draw the swirl alone on both screens; in the normal frame it covers the top screen's world.
    PortalFx portal;
    const char* portalText = "";
    // Loading (stage 5.25): after entering the world or any teleport the character is frozen under the map's loading screen
    // until the ground and the collision under it are ready, so nobody falls through floors that are not streamed yet.
    bool loadingWorld = false;
    bool destinationPending = false; // map transfer / transport arrival latch
    float arrivalHoldSeconds = 0;   // stage 1 (#170): bounded arrival proof hold
    float profSpeed = 0, profZ = 0;   // WoWVita: `.dbg profiler test` - the tour flies the character (profiler.hpp)
    int lightDbgMode = 0;   // lighting phase 4: `.dbg lights markers` (1) / `radius` (2) over the scene
    std::vector<HudLightMarker> lightMarkers;
    uint32_t profMask = ~0u;
    float loadElapsed = 0, loadShown = 0;
    auto beginLoading = [&](uint32_t mapId, bool alreadyClosed) {
        portal.setPicture(ui::assets().loadingScreen(mapId));
        portal.setProgress(0.0f);
        portalText = "Loading...";
        if (alreadyClosed) portal.startClosed();
        else portal.start();
        loadingWorld = true;
        destinationPending = true;
        loadElapsed = 0;
        loadShown = 0;
    };
    auto drawPortalFrame = [&](float dt) {
        portal.update(dt);
        HudList a, b;
        portal.build(a, kHudW, kHudH, portalText);
        portal.build(b, kTouchW, kTouchH, portalText);
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        for (int eye = 0; eye < (topModeNow == 2 && topRight ? 2 : 1); ++eye) {
            C3D_RenderTarget* t = eye == 1 ? topRight : (topModeNow == 1 ? topWide : top);
            if (!t) continue;   // (6.49b: no top target after a failed mode switch)
            C3D_RenderTargetClear(t, C3D_CLEAR_ALL, topClearColor(0x240A0EFF), 0);
            C3D_FrameDrawOn(t);
            uiDraw(a, kHudW);
        }
        if (bottomT) {
            C3D_RenderTargetClear(bottomT, C3D_CLEAR_COLOR, 0x240A0EFF, 0);
            C3D_FrameDrawOn(bottomT);
            uiDraw(b, kTouchW);
        }
        C3D_FrameEnd(0);
        uiEndFrame();
    };
    u64 portalTick = svcGetSystemTick();
    auto portalDt = [&]() {
        u64 now = svcGetSystemTick();
        float d = std::min((float)ticksToMs(now - portalTick) / 1000.0f, 0.1f);
        portalTick = now;
        return d;
    };

    // (sdmc:/3ds/w3dproto/map<N>.w3dp; map 0 is test.w3dp or map0.w3dp). The streamer is shut down and started again on
    // the new pack. Without a pack for the map the old one stays and the HUD note says so.
    uint32_t curMap = 0;
    // issue #72: a map whose pack is missing or unusable left the camera floating over the old map with no word on screen (the
    // reason went to the debug console line only): now a notice says which file and why, until A, and the perf log keeps it
    std::string mapProblem[3];   // headline, what to do, the reader's own error (grey)
    bool mapProblemReleased = false;
    auto mapName = [](uint32_t m) { return m == 0 ? "Eastern Kingdoms" : m == 1 ? "Kalimdor" : "this dungeon"; };
    auto setMapProblem = [&](uint32_t m, bool missing, const char* why) {
        char a[96], b[96];
        if (missing) {
            snprintf(a, sizeof a, "No map%lu.w3dp (%s) in the game folder.", (unsigned long)m, mapName(m));
            snprintf(b, sizeof b, "Convert the whole game and copy every file.");
        } else {
            snprintf(a, sizeof a, "map%lu.w3dp (%s) could not be used.", (unsigned long)m, mapName(m));
            snprintf(b, sizeof b, "Copy all files of ONE conversion (map*, common*).");
        }
        mapProblem[0] = a; mapProblem[1] = b; mapProblem[2] = why ? why : "";
        mapProblemReleased = false;
        perf::event("MAP DATA PROBLEM: map %lu: %s - %s (%s)", (unsigned long)m, a, b, why ? why : "");
    };
    auto drawMapProblem = [&](int w, int h) {
        HudList list;
        const int y = h / 2 - 92;
        list.rect(0, 0, w, h, ui::kBg);
        list.rect(12, y, w - 24, 184, ui::kBgLight);
        list.outline(12, y, w - 24, 184, ui::kFrame);
        list.textCentered(w / 2, y + 15, "Map Data Missing", ui::kGold, true, ui::Font::Normal);
        list.textCentered(w / 2, y + 50, mapProblem[0].c_str(), ui::kText, true, ui::Font::Normal);
        list.textCentered(w / 2, y + 71, mapProblem[1].c_str(), ui::kText, true, ui::Font::Normal);
        list.textCentered(w / 2, y + 98, mapProblem[2].substr(0, 64).c_str(), ui::kGrey, true, ui::Font::Small);
        list.rect(w / 2 - 78, y + 128, 156, 32, ui::kRowSel);
        list.outline(w / 2 - 78, y + 128, 156, 32, ui::kFrame);
        list.textCentered(w / 2, y + 137, "A: Continue", ui::kGold, true, ui::Font::Normal);
        uiDraw(list, w, h);
    };
    auto ensureMap = [&](uint32_t m, const float at[3]) -> bool {
        if (m == curMap) return true;
        char path[128];
        snprintf(path, sizeof path, "%s/map%lu.w3dp", g_packDir.c_str(), (unsigned long)m);
        if (m == 0) {
            const char* fp = findPack();
            if (fp) snprintf(path, sizeof path, "%s", fp);
        }
        FILE* probe = fopen(path, "rb");
        if (!probe) {
            char note[96];
            snprintf(note, sizeof note, "no pack for map %lu (%s)", (unsigned long)m, path);
            netNote = note;
            setMapProblem(m, true, path);
            return false;
        }
        fclose(probe);
        perf::Scope perfScope(perf::kMapLoad);   // the whole swap is a wait of its own in the perf log
        streamerSetWorldWanted(true);   // 6.37 (its wait below streams the tile under the character)
        const u64 perfT0 = svcGetSystemTick();
        char oldPath[128];
        snprintf(oldPath, sizeof oldPath, "%s", index.path);
        creatureView.clear(); g_groundMemo.clear(); wardrobeView.clear(); wardrobeInstances.clear(); wardrobeSeen.clear();
        spellView.clear();
        spellModels.clear();
        streamerShutdown();
        index = PackIndex();
        char e[256];
        bool good = index.open(path, e, sizeof e) && streamerInit(&index, e, sizeof e);
        if (good && !index.warnings.empty()) {
            perf::event("pack warning: %s", index.warnings.c_str());
            netNote = index.warnings;
        }
        if (!good) {   // go back to the previous map's pack
            index = PackIndex();
            char e2[160];
            if (!(index.open(oldPath, e2, sizeof e2) && streamerInit(&index, e2, sizeof e2))) {
                fail(e2);
                exit(0);
            }
            pvs::load(index.path, index.buildId);   // 6.54
            hlod::load(index.path, index.buildId);   // 6.57
            netNote = std::string("map pack failed: ") + e;
            setMapProblem(m, false, e);
            return false;
        }
        revisionReleased = false;
        pvs::load(index.path, index.buildId);   // 6.54: map<ID>.pvs of the new map (or none)
        perf::event("PVS: %s", pvs::status());
        logLocalLights();   // lighting phase 4: the LLIT catalog of this map (counts, memory, rejected / malformed)
        hlod::load(index.path, index.buildId);   // 6.57: map<ID>.hlod (or none)
        perf::event("horizon: %s", hlod::status());
        curMap = m;
        snprintf(g_report.packPath, sizeof g_report.packPath, "%s", path);
        g_report.tilesInPack = 0;
        for (const W3dEntry& en : index.entries) g_report.tilesInPack += en.type == W3D_ENTRY_TERRAIN;
        // wait (briefly) for the tile under the character; the network is not serviced meanwhile
        u64 w0 = svcGetSystemTick();
        float wp[3] = {at[0], at[1], at[2]};
        // the tile and its collision (a dungeon floor is only collision: without it the character would fall through)
        portalTick = svcGetSystemTick();
        streamerSetBoost(true);
        streamerSetCollisionAnchor(wp);
        while (aptMainLoop() && !(streamerTileReadyAt(wp[0], wp[1]) && streamerCollisionReadyAt(wp[0], wp[1])) &&
               ticksToMs(svcGetSystemTick() - w0) < 10000) {
            streamerUpdate(wp, cam.drawDist);
            streamerEndFrame();
            if (portal.active()) {
                portal.setProgress(0.1f + (streamerTileReadyAt(wp[0], wp[1]) ? 0.45f : 0.0f) + (streamerCollisionReadyAt(wp[0], wp[1]) ? 0.35f : 0.0f));
                drawPortalFrame(portalDt());
            }
            else gspWaitForVBlank();
        }
        perf::event("map %lu: pack %s opened and the tile under the character waited for: %.0f ms (ground %s, collision %s); %d tiles in the pack",
                    (unsigned long)m, path, ticksToMs(svcGetSystemTick() - perfT0), streamerTileReadyAt(wp[0], wp[1]) ? "ready" : "NOT ready",
                    streamerCollisionReadyAt(wp[0], wp[1]) ? "ready" : "NOT ready", g_report.tilesInPack);
        return true;
    };

    static FramePacer pacer;   // 6.71
    static AutoDetail autoDetail;   // 6.72
    static u64 pacedAt = 0;    // the blank the last paced frame began on
    loadTransportCache();      // 7.28: where the ships were last time
    while (aptMainLoop()) {
        u64 frameStart = svcGetSystemTick();
        float frameMs = (float)ticksToMs(frameStart - lastTick);
        pacer.setMode(padCfg.pace);
        // 6.71: paced, the step is what the screen shows between frames (even movement); else the measured time
        float dt = std::min((pacer.active() && pacer.shownMs() > 0 ? pacer.shownMs() : frameMs) / 1000.0f, 0.1f);
        lastTick = frameStart;
        rs.timeSec = (float)ticksToMs(frameStart - startTick) / 1000.0f;
        // (perf log: the frame's marks start in perf::endFrame of the previous one, so nothing between frames is lost)

        perf::mark("input");
#if defined(W3D_COMPAT)
        compatCharacterPreviewInput(!revisionWarning() && mapProblem[0].empty() && (g_login.phase() == LoginFlow::Phase::CharSelect || g_login.phase() == LoginFlow::Phase::CharCreate));
#endif
        hidScanInput();
        u32 down = hidKeysDown(), held = hidKeysHeld();
        const bool revisionInputBlocked = revisionWarning();
        // A loading screen, the portal swirl and a cinematic own the buttons like a
        // modal notice: nothing reaches the game UI under them (a Circle there
        // declined invites unseen), and anything held through them stays dead
        // until let go and pressed again (modalDeadHeld below).
        const bool sceneInputBlocked = g_login.online() && (loadingWorld || portal.active() || cinPlay.s);
        const bool modalInputBlocked = revisionInputBlocked || !mapProblem[0].empty() || sceneInputBlocked;   // a notice owns the buttons: nothing leaks under it
        // Anything held through a notice is dead until let go and pressed again, in
        // every reader of held (login screens, wardrobe turn, free camera, the pad):
        // zeroing the buttons under the notice alone let a held shoulder/Cross/SELECT
        // resume the moment it was answered. A fresh press clears its own bit.
        static u32 modalDeadHeld = 0;
        if (modalInputBlocked) modalDeadHeld = ~0u;
        else { modalDeadHeld &= ~down; held &= ~modalDeadHeld; }
        // A Select press restores a .clearhud view and is consumed through release, so it cannot also open the target menu.
        if (clearHud && !modalInputBlocked && (down & KEY_SELECT)) { clearHud = false; clearHudSelect = true; }
        if (clearHudSelect) { down &= ~KEY_SELECT; held &= ~KEY_SELECT; }
#if defined(W3D_COMPAT)
        int worldTapX = 0, worldTapY = 0;   // WoWVita: a tap on the scene this frame (taken every frame: none goes stale)
        bool worldTap = compatWorldTap(&worldTapX, &worldTapY) != 0 && !modalInputBlocked && !clearHud;   // a notice (revision or map) owns touch too
        hudSetScale(padCfg.uiScale);         // WoWVita: the HUD's canvas for this frame (Settings > Interface > UI scale)
        hudSetTouchScale(padCfg.touchScale); // and the touch buttons' own (Settings > Interface > Buttons)
        int touchTapX = 0, touchTapY = 0;    // the tap in the touch buttons' canvas (micro menu, L2 / R2)
        if (worldTap) {   // the tap in the HUD's units (the canvas is 400x240 / scale; the 3D picks use the same projection)
            touchTapX = worldTapX * hudTouchW() / kHudW;
            touchTapY = worldTapY * hudTouchH() / kHudH;
            worldTapX = worldTapX * hudW() / kHudW;
            worldTapY = worldTapY * hudH() / kHudH;
        }
        compatSetInWorld(g_login.online() ? 1 : 0);   // (the WoW-style layout keeps the preview outside the world)
        const u64 gpuBlockT0 = svcGetSystemTick();   // WoWVita build 13: this block's own time (logged every 30 s)
        {   // WoWVita: textures to the GPU ahead of their first draw, and the shaders of earlier runs built ahead - a few
            // milliseconds a frame in the world, more on the login and loading screens (nobody sees those frames' rate)
            const bool calm = !g_login.online() || portal.active();
            compatEagerUploads(calm ? 12.0f : 3.0f);
            static bool prewarmDone = false;
            if (!prewarmDone) {
                uint32_t built = 0;
                const int left = compatPrewarmShaders(calm ? 12.0f : 2.0f, &built);
                static uint32_t loggedBuilt = 0;
                if (built && (left == 0 || built >= loggedBuilt + 50)) {
                    perf::event("shaders: %u built ahead from earlier runs, %d still waiting for their screen", (unsigned)built, left);
                    loggedBuilt = built;
                }
                if (left == 0 && built) prewarmDone = true;
            }
        }
        {   // Vita packs: how the DXT textures reach the GPU (once, when the first one is uploaded)
            static int dxtLogged = 0;
            const int dm = compatDxtMode();
            if (dm != dxtLogged) {
                dxtLogged = dm;
                perf::event("textures: DXT %s", dm == 1 ? "sampled natively" : "NOT supported by the GPU library - decoded to RGBA8 (4-8x memory)");
            }
        }
        {   // WoWVita: GPU memory - a line when textures had to wait for room (the first, then every 25), and every 30 s
            static uint32_t lastSkipped = 0, lastMs = 0;
            uint32_t sk = 0, skKb = 0, freeKb = 0;
            compatTexMemory(&sk, &skKb, &freeKb);
            const uint32_t nowMs = (uint32_t)(svcGetSystemTick() / CPU_TICKS_PER_MSEC);
            if ((sk && !lastSkipped) || sk >= lastSkipped + 25) {
                perf::event("GPU MEMORY FULL: %u textures could not be uploaded so far (%u KB); GPU library free %u KB - "
                            "drawn untextured until room frees up. Lower texture sizes (convert without --vita) if this repeats.",
                            (unsigned)sk, (unsigned)skKb, (unsigned)freeKb);
                lastSkipped = sk;
            }
            static float blkMax = 0, blkSum = 0;
            static uint32_t blkN = 0;
            const float blk = (float)ticksToMs(svcGetSystemTick() - gpuBlockT0);
            blkSum += blk; ++blkN;
            if (blk > blkMax) blkMax = blk;
            if (nowMs - lastMs >= 30000) {
                perf::event("GPU memory: %u KB free in the GPU library, %u textures waiting for room (asking took %.1f ms); "
                            "uploads + memory check %.1f ms a frame on average, %.1f at most", (unsigned)freeKb, (unsigned)sk,
                            compatMemAskMs(), blkN ? blkSum / blkN : 0.0f, blkMax);
                lastMs = nowMs;
                blkMax = blkSum = 0;
                blkN = 0;
            }
        }
        {   // WoWVita: shader compiles (100-500 ms each without the cache) and texture uploads, summed over a second
            static uint32_t wComp = 0, wCached = 0, wBad = 0, wUp = 0, wStart = 0;
            static float wCompMs = 0, wCacheMs = 0, wWorst = 0, wUpMs = 0, wUpWorst = 0;
            uint32_t c, k, b, u;
            float cm, km, wm, um, uw;
            compatGpuWork(&c, &k, &b, &cm, &km, &wm, &u, &um, &uw);
            wComp += c; wCached += k; wBad += b; wUp += u;
            wCompMs += cm; wCacheMs += km; wUpMs += um;
            if (wm > wWorst) wWorst = wm;
            if (uw > wUpWorst) wUpWorst = uw;
            const uint32_t nowMs = (uint32_t)(svcGetSystemTick() / CPU_TICKS_PER_MSEC);
            if (!wStart) wStart = nowMs;
            if (nowMs - wStart >= 1000) {
                if (wComp || wCached || wBad)
                    perf::event("shaders: %u compiled in %.0f ms (worst %.0f ms), %u read from the cache in %.0f ms%s", (unsigned)wComp,
                                wCompMs, wWorst, (unsigned)wCached, wCacheMs, wBad ? " - some cache files were bad and removed" : "");
                if (wUpMs >= 15.0f)
                    perf::event("textures: %u uploaded to the GPU in %.0f ms (worst %.1f ms)", (unsigned)wUp, wUpMs, wUpWorst);
                wComp = wCached = wBad = wUp = 0;
                wCompMs = wCacheMs = wWorst = wUpMs = wUpWorst = 0;
                wStart = nowMs;
            }
        }
#endif

        if (revisionWarning()) {
            if (!(held & KEY_A)) revisionReleased = true;
            if (revisionReleased && (down & KEY_A)) {
                acknowledgedDataRevisions.push_back(index.dataRevision);
                revisionReleased = false;
            }
            down = held = 0;
        } else if (!mapProblem[0].empty()) {   // issue #72: the map notice takes A, nothing else reaches the game under it
            if (!(held & KEY_A)) mapProblemReleased = true;
            if (mapProblemReleased && (down & KEY_A)) for (std::string& l : mapProblem) l.clear();
            down = held = 0;
        }
        const u32 padDown = down;   // 7.08: as pressed (the game below takes A / B from 'down' while walking: the intro's skip never saw them)
        // The scene that owns the buttons (loading / portal / cinematic) consumes
        // every press whole: padDown above is the cinematic skip's alone, so a skip
        // press is never also a jump, a cancel or an answer under the intro.
        if (sceneInputBlocked) down = held = 0;
        if ((down & KEY_START) && g_login.phase() == LoginFlow::Phase::Offline) break;   // flying offline: START quits
        // The login screens (stage 4; the original client's screens since stage 5.29) own both screens and the buttons
        // until the world: login, realms, the characters and their creation.
        touchPosition glueTouch{};
        const bool glueTouching = (held & KEY_TOUCH) != 0;
        if (glueTouching) hidTouchRead(&glueTouch);
        perf::lap(perf::kInput);
        perf::mark("login / network");
        g_login.worldClientMut().playCinematics = haveCine; // set before processing first-login packets
        const bool loginUi = g_login.update(down, held, glueTouching, glueTouch.px, glueTouch.py, dt);
        {   // the login-screen language picker mirrors Settings: interface applied there at
            // once, persist to pad.txt here, and an installed converted language is also saved
            // as the whole-game language for the next start (setChosenLanguage refuses a
            // UI-only pick, leaving the converted-data pick untouched).
            int pickedLang = 0;
            std::string pickedCode;
            if (g_login.takeLanguageChange(pickedLang, pickedCode)) {
                padCfg.lang = pickedLang;
                uiWriteFileAsync(padPath, padCfg.text());
                const bool wholeGame = datapaths::setChosenLanguage(pickedCode);
                perf::event("language: %d %s (login picker, saved to pad.txt%s)", pickedLang,
                            pickedCode.c_str(), wholeGame ? ", game data on restart" : ", UI only");
            }
        }
        perf::mark("game UI");
        perf::lap(perf::kNet);
        if (g_login.quitRequested()) break;
        if (loginUi) { down = 0; held = 0; }
        else if (glueStage.active()) {   // left the screens: their scene and character go before any map change
            glueStage.release();
            glueView.clear();
        }
        if (g_login.justEnteredWorld()) {
            fallRescues = terrainHoldEvents = rejectedWalkFrames = verticalHoldFrames = arrivalHoldFrames = 0;
            const float* p = g_login.worldPosition();
            memcpy(pl, p, sizeof pl);   // the character, whether or not its tile is in the pack
            charYaw = g_login.orientation();
            perf::event("login spawn: map %lu at %.1f %.1f %.1f, facing %.2f", (unsigned long)g_login.mapId(),
                        p[0], p[1], p[2], g_login.orientation());
            pad.reset();
            pad.suppressHeld(hidKeysHeld());   // buttons held through the login screens are login's:
            modalDeadHeld |= hidKeysHeld();    // dead in the world until let go and pressed again
            ++worldGen;
            clearHud = clearHudSelect = false;
            // Per-character UI state is keyed by scoped identity, not name alone (#151: a same-named
            // online/offline character shared hotbars). A legacy name-only file is adopted once by
            // the first character to log in, then no longer shared.
            barsPath = savepaths::versionFile("bars_" + g_login.characterKey() + ".txt");   // per-version: hotbars belong to one version's character
            // Legacy flat/root files are classic's: only a classic run adopts them (flat
            // saves/ first, then the root, then the pre-#151 name-only file). A Wrath run
            // leaves them for classic and starts with its own.
            if (savepaths::runningClassic()) {
                savepaths::migrateSaveFile(barsPath, savepaths::saveFile("bars_" + g_login.characterKey() + ".txt"));
                savepaths::migrateSaveFile(barsPath, std::string(kOutDir) + "/bars_" + g_login.characterKey() + ".txt");
                migrateLegacyCharFile(barsPath, std::string(kOutDir) + "/bars_" + g_login.characterName() + ".txt");
            }
            bars.clear();
            barsAutofill = !bars.load(barsPath.c_str());   // a file that exists (even empty: every slot
                                                           // cleared on purpose) is the player's layout
            compKeysPath = savepaths::versionFile("companion_keys_" + g_login.characterKey() + ".txt");   // per-version, like hotbars
            if (savepaths::runningClassic()) {
                savepaths::migrateSaveFile(compKeysPath, savepaths::saveFile("companion_keys_" + g_login.characterKey() + ".txt"));
                savepaths::migrateSaveFile(compKeysPath,
                                           std::string(kOutDir) + "/companion_keys_" + g_login.characterKey() + ".txt");
                migrateLegacyCharFile(compKeysPath,
                                      std::string(kOutDir) + "/companion_keys_" + g_login.characterName() + ".txt");
            }
            compKeys.load(compKeysPath.c_str());
            airborne = false;
            heldDir = 0;
            ride = Ride();
            rideSeenStamp = ~uint32_t(0);
            rideAwaitingFloor = false;
            rideEstablished = false;
            rideHoldFrames = 0;
            pendingTransport = PendingTransport();
            int ttx = (int)floorf(32.0f - p[1] / kTileSize), tty = (int)floorf(32.0f - p[0] / kTileSize);
            char note[96];
            // A valid character login must *always* leave the developer free camera. The previous
            // condition coupled player control/camera attachment to the presence of a terrain tile:
            // a missing or misindexed tile left walk=false, the previous camera position intact,
            // and A toggling doodads. That is a client state bug independent of why the tile failed.
            cam.pos[0] = p[0];   // server coordinates are render coordinates
            cam.pos[1] = p[1];
            cam.pos[2] = p[2] + 1.7f;
            cam.yaw = g_login.orientation();
            cam.pitch = -0.1f;
            walk = true;
            const bool mapOk = ensureMap(g_login.mapId(), p);
            const bool tileInPack = mapOk && index.hasTile(ttx, tty);
            if (tileInPack) {
                snprintf(note, sizeof note, "%s at tile %d_%d", g_login.characterName().c_str(), ttx, tty);
            } else {
                snprintf(note, sizeof note, "map %lu tile %d_%d not in pack",
                         (unsigned long)g_login.mapId(), ttx, tty);
                // A failed pack open has its own precise error from ensureMap. Do not replace it
                // with a guessed diagnosis; an absent tile in a successfully opened pack is distinct.
                if (mapOk) {
                    char detail[128];
                    snprintf(detail, sizeof detail, "spawn %.1f %.1f %.1f -> tile %d_%d absent in %s",
                             p[0], p[1], p[2], ttx, tty, index.path);
                    setMapProblem(g_login.mapId(), false, detail);
                }
            }
            perf::event("login map check: requested %lu active %lu, pack %s, tile %d_%d %s, walking %d",
                        (unsigned long)g_login.mapId(), (unsigned long)curMap, index.path, ttx, tty,
                        tileInPack ? "present" : "ABSENT", walk ? 1 : 0);
            netNote = note;
            eyeValid = false;
            gameUi.reset();
            miniSlider.close(); g_miniZoomSlider = false;
            audio::stopTag(SoundWorld::kWeatherTag);   // the old map's weather loop does not follow us
            soundWorld.reset();
            voices.reset();
            consoleClear();
            beginLoading(g_login.mapId(), true);   // the loading screen stays until the ground under the character is ready
        }
        // Game UI on the bottom screen and the controller scheme (stages 5.6-5.11) while online.
        circlePosition cpRaw{}, csRaw{};
        hidCircleRead(&cpRaw);
        hidCstickRead(&csRaw);
        if (modalInputBlocked) { cpRaw = {}; csRaw = {}; pad.cancelTransient(); }   // zeroing held alone read as releases (Triangle cycle, SELECT menu, aim pick) under the notice
        {   // 6.57i: a C-Stick that rests off centre (drift): its rest position is learned and taken off
            static StickCal csCal;
            int ox, oy;
            csCal.apply(csRaw.dx, csRaw.dy, dt, ox, oy);
            csRaw.dx = (s16)ox;
            csRaw.dy = (s16)oy;
        }
        PadOut po;
        GameUi::Output uiOut;
        GameUi::Input uiIn{};
        if (!g_login.online()) { audio::setPlace(0, 0, 0, false); g_zoneBanner.reset(); }   // menus: music and ambience fade out
        if (g_login.online()) {
            w3n::GameSession& gs = g_login.game();
            touchPosition tp{};
            if (held & KEY_TOUCH) hidTouchRead(&tp);
#if defined(W3D_COMPAT)
            {   // WoWVita: hold the minimap a second for its zoom slider (minimap_zoom.hpp); hold again to close.
                // A short tap still opens the Map tab below. The slider closes itself when a window opens,
                // the minimap is off, or we die; combat and zone changes leave it up.
                int sx = 0, sy = 0;
                const bool finger = compatSceneTouch(&sx, &sy) != 0 && !modalInputBlocked && !clearHud &&
                                    !(modalDeadHeld & KEY_TOUCH);   // a finger held through a notice starts no hold
                const int hx = sx * hudW() / kHudW, hy = sy * hudH() / kHudH;
                const bool onMini = finger && padCfg.minimap && compatLayoutMode() >= 2 && !compatPanelIsOpen() &&
                                    hudMinimapHit(hx, hy);
                if (compatPanelIsOpen() || !padCfg.minimap || gs.life() != w3n::Life::Alive) miniSlider.close();
                const minimapzoom::Out mo = miniSlider.update(g_login.sessionMs(), finger, hx, hy, onMini,
                                                              hudW(), hudH(), padCfg.minimapZoom);
                if (mo.suppressTap) worldTap = false;   // the long press / slider drag never reaches the world
                if (mo.toggled) perf::event("input: minimap zoom slider %s", miniSlider.open() ? "open" : "closed");
                if (mo.released) uiWriteFileAsync(padPath, padCfg.text());   // zoom persists (pad.txt minizoom)
                g_miniZoomSlider = miniSlider.open();
            }
            // WoWVita: the hotbar sets' L2 / R2 (ZL / ZR) are touch buttons over the bars (hud_game.cpp): a tap latches
            // the button on, the next tap off - no rear touch, no finger held on the screen
            static bool latchZL = false, latchZR = false;
            static int latchGen = -1;
            if (latchGen != worldGen) { latchGen = worldGen; latchZL = latchZR = false; }
            static int latchMode = -1;
            const int latchModeNow = (padCfg.toggleModifiers ? 1 : 0) | (padCfg.scheme == PadScheme::Old3DS ? 2 : 0) | (padCfg.l2r2 << 2);
            if (latchMode >= 0 && latchModeNow != latchMode) latchZL = latchZR = false;   // a mode switch starts unlatched
            latchMode = latchModeNow;
            const u32 latchedBefore = (latchZL ? KEY_ZL : 0) | (latchZR ? KEY_ZR : 0);
            // (Classic has no sets on ZL / ZR; with L2 / R2 on the rear touchpad or on L / R the buttons only show the set)
            if (padCfg.scheme == PadScheme::Old3DS || padCfg.l2r2 != 0) latchZL = latchZR = false;
            {   // a tap on the world selects the unit under the finger; a tap on the selected one interacts
                // (the buttons' boxes, generous for a finger: top-screen pixels around 2..34 / 366..398 x 151..166)
                const bool wowLayout = compatLayoutMode() == 3;
                const int micro = wowLayout && worldTap ? hudMicroMenuHit(touchTapX, touchTapY) : -1;
                const bool touchMods = padCfg.l2r2 == 0;
                const int zy = hudTouchModY();   // (the buttons' row in the touch canvas: hud_game.cpp)
                const bool onZL = touchMods && worldTap && touchTapX < 52 && touchTapY >= zy - 15 && touchTapY < zy + 29;
                const bool onZR = touchMods && worldTap && touchTapX >= hudTouchW() - 52 && touchTapY >= zy - 15 && touchTapY < zy + 29;
                if (worldTap)
                    perf::event("input: tap %d,%d layout %d panel %d micro %d", worldTapX, worldTapY, compatLayoutMode(),
                                compatPanelIsOpen(), micro);
                if (micro >= 0) {   // WoW-style layout: the micro menu opens its menu as a window (the same one again: closes)
                    const GameUi::Tab t = (GameUi::Tab)hudMicroMenuTab(micro);
                    const GameUi::Tab cur = gameUi.tab() == GameUi::Tab::Gear ? GameUi::Tab::Bags : gameUi.tab();
                    const bool same = compatPanelIsOpen() && gameUi.panel(gs) == GameUi::Panel::Tabs && cur == t;
                    if (same) compatPanelClose();
                    else {
                        gameUi.openTab(t);
                        compatPanelOpen(menuAnchor(t));
                    }
                } else if (worldTap && padCfg.minimap && compatLayoutMode() >= 2 && hudMinimapHit(worldTapX, worldTapY)) {
                    gameUi.openTab(GameUi::Tab::Map);   // WoWVita: a tap on the minimap opens the map
                    compatPanelOpen(1);
                } else if (worldTap && !compatPanelIsOpen() && hudZoomHit(worldTapX, worldTapY) != 0) {
                    camDist = std::clamp(camDist - hudZoomHit(worldTapX, worldTapY) * 2.0f, 0.0f, 15.0f);   // WoWVita: the camera zoom buttons   // WoWVita: the camera zoom buttons
                } else if (wowLayout && worldTap && compatPanelIsOpen() && !gameUi.pinned()) {
                    if (gameUi.wardrobeOpen(gs)) gs.closeWardrobe();
                    compatPanelClose();   // a tap beside the window closes it (and does nothing else)
                } else if (padCfg.scheme != PadScheme::Old3DS && (onZL || onZR)) {
                    if (padCfg.toggleModifiers) {   // Toggle: one tap, one toggle in the pad (latching here too double-toggled and stuck)
                        latchZL = latchZR = false;
                        down |= onZL ? KEY_ZL : KEY_ZR;
                        held |= onZL ? KEY_ZL : KEY_ZR;
                    } else if (onZL) latchZL = !latchZL;   // Hold: a touch button cannot be held and tapped past, so it latches
                    else latchZR = !latchZR;
                } else if (worldTap) {
                    uint64_t partyGuid = 0;
                    const int partyTap = compatLayoutMode() >= 2 && !compatPanelIsOpen() ? hudPartyTap(worldTapX, worldTapY, &partyGuid) : 0;
                    if (partyTap == 2) {
                        perf::event("input: party frames folded / unfolded");   // WoWVita: the button at the end of the pet / party stack
                    } else if (partyTap == 1) {
                        gs.setTarget(partyGuid, g_login.sessionMs());   // WoWVita: a tap on a pet / party portrait targets it
                        perf::event("input: portrait tap: target %llu", (unsigned long long)partyGuid);
                    } else
                    if (padCfg.tapPortrait && compatLayoutMode() >= 2 && hudPlayerPortraitHit(worldTapX, worldTapY) && !compatPanelIsOpen()) {
                        gs.setTarget(gs.selfGuid(), g_login.sessionMs());   // WoWVita: a tap on your own portrait targets you
                        perf::event("input: portrait tap: target self");
                    } else
                    if (const uint64_t hit = unitAtScreen(gs, cam, worldTapX, worldTapY, g_login.sessionMs(), camDist); hit && hit == gs.selfGuid()) {
                        if (hit != gs.target()) gs.setTarget(hit, g_login.sessionMs());   // a tap on your own character targets you (no interact with yourself)
                    } else if (hit && hit == gs.target()) down |= padCfg.scheme == PadScheme::Old3DS ? padPlaces(KEY_A) : KEY_Y;   // (the pad's interact)
                    else if (hit) gs.setTarget(hit, g_login.sessionMs());
                    else if (padCfg.tapClear && gs.target() && !compatPanelIsOpen()) {
                        gs.setTarget(0, g_login.sessionMs());   // WoWVita (controls: Touch taps): a tap on nothing clears the target
                        perf::event("input: empty tap: target cleared");
                    }
                }
            }
            const u32 latched = (latchZL ? KEY_ZL : 0) | (latchZR ? KEY_ZR : 0);
            held |= latched;
            down |= latched & ~latchedBefore;
#endif
            u32 upKeys = modalInputBlocked ? 0 : hidKeysUp() & ~modalDeadHeld;   // a release held through a notice acts nowhere
            if (clearHudSelect && modalInputBlocked && !(hidKeysHeld() & KEY_SELECT))
                clearHudSelect = false;   // released under the notice: the release was the notice's, and
                                          // waiting for another one left SELECT dead for good
            if (clearHudSelect) {
                const bool selectReleased = (upKeys & KEY_SELECT) != 0;
                down &= ~KEY_SELECT; held &= ~KEY_SELECT; upKeys &= ~KEY_SELECT;
                if (selectReleased) clearHudSelect = false;
            }
#if defined(W3D_COMPAT)
            bool modalArrivalThisFrame = false;   // an answer modal just arrived (or changed hands): see the tracker below
            bool answerGuardThisFrame = false;    // ...so this frame's Circle/Square must not answer it unseen
            // WoWVita: menu buttons. With a window open, Triangle puts a gold frame on one of its buttons: the D-pad moves it,
            // the enter button (Cross; Circle on Japanese systems) presses it, Square holds it (the info / tooltip),
            // Circle leaves (and goes on to close the window as usual), Triangle again leaves. The keys it uses do not
            // reach the character meanwhile.
            static bool menuMode = false;
            static int synth = 0;               // a made-up touch: 1 down, 2 held, 3 up
            static bool synthLong = false;      // Square's long press (info), not a tap
            // A queued press keeps its own aim, page, kind and the identity of the
            // button it was pressed on (act/arg/info/drag/guid), in order: it fires
            // only if that same button is still under its aim on that page, so a
            // list that changed under it drops it instead of pressing its neighbour.
            // Triangle pressed during a made-up press queues as its own entry in
            // that order - presses before it fire, presses after it do not press
            // buttons once it has left navigation. Eight deep; a ninth press drops
            // the oldest queued one, never the press just made.
            struct QueuedPress { int x, y; uint32_t gen; bool lng; bool triangle;
                                 int act, arg; uint8_t infoKind, dragKind; uint32_t infoId, dragId;
                                 uint64_t guid; bool back; bool found; };
            static QueuedPress queued[8] = {};
            static int queuedN = 0;
            // Held Cross repeats only the stepper/pager/scroll allowlist
            // (GameUi::repeatableAct): the captured aim/identity/generation must
            // still match at every repeat, so a page that changed identity, a
            // button that vanished at its limit, or a focus that moved stops it.
            // View changes the repeat itself makes (the page turn, the count) do
            // not: they no longer bump the generation.
            static QueuedPress crossRepeat{};
            static bool crossRepeatOn = false;
            static uint32_t crossRepeatAt = 0;
            static int synthAtX = 0, synthAtY = 0;   // where the made-up press went down (it does not follow the focus)
            static uint32_t synthUpAt = 0, repeatAt = 0;
            static u32 repeatOrder[4] = {0, 0, 0, 0};   // D-pad directions held, in press order (the last repeats)
            static int navGen = -1;
            static bool navWasMode = false;   // navigation was on at this frame's start (a rear touch that frame forms no section on the way out)
            navWasMode = menuMode;
            if (navGen != worldGen) {   // relog: no navigation, made-up press, queue or repeat from the last character
                navGen = worldGen; menuMode = false; navWasMode = false; synth = 0; synthLong = false; queuedN = 0; crossRepeatOn = false;
                repeatAt = 0; synthAtX = synthAtY = 0; synthUpAt = 0;
                for (u32& k : repeatOrder) k = 0;
            }
            if (modalInputBlocked) {   // the notice owns touch, the queue, a drag and Triangle: nothing of navigation leaks under or past it
                if (menuMode) { menuMode = false; gameUi.setFocus(false); }
                gameUi.cancelSynthPress();
                synth = 0; synthLong = false; queuedN = 0; repeatAt = 0; crossRepeatOn = false;
                for (u32& k : repeatOrder) k = 0;
            }
            // Panel/window tracking, before navigation and the pad read this frame's
            // buttons: a panel that changed since last frame (a server arrival, a
            // window opened by touch, last frame's own actions) is new to the player.
            //  - an arriving answer modal is not answered by this frame's
            //    Circle/Square (answerGuardThisFrame, applied to the pad's output);
            //  - the first Circle in navigation after a panel change only leaves
            //    navigation, it does not also decline/cancel/close the new panel;
            //  - a Triangle already held into a window opening or a panel change to
            //    a non-Tabs panel is that window's, not a cycle/clear waiting inside
            //    it (a fresh Triangle press still enters navigation as before).
            static GameUi::Panel trackedPanel = GameUi::Panel::Tabs;
            static uint64_t trackedModalSig = 0;
            static bool trackedOpen = false;
            static bool navCircleGuard = false;
            static int trackedGen = -1;
            {
                const GameUi::Panel curPanel = gameUi.panel(gs);
                const uint64_t curSig = answerModalSignature(gs, gameUi, curPanel);
                const bool curOpen = compatLayoutMode() >= 2 && compatPanelIsOpen();
                if (trackedGen != worldGen) {   // relog: the first panel seen is not an arrival
                    trackedGen = worldGen;
                    trackedPanel = curPanel;
                    trackedModalSig = curSig;
                    trackedOpen = curOpen;
                    navCircleGuard = false;
                } else {
                    const bool panelChanged = curPanel != trackedPanel;
                    // Death is the death page only on the Combat tab; on any other
                    // tab the panel still reads Tabs, yet Square releases the spirit
                    // - its arrival (or an offer / healer question) guards by state.
                    const bool deathArrival = (gs.life() != w3n::Life::Alive ||
                                               gs.resurrectOffer.active || gs.spiritHealerConfirm) &&
                                              curSig != trackedModalSig;
                    modalArrivalThisFrame = deathArrival ||
                                            (answerModalPanel(curPanel) &&
                                             (panelChanged || curSig != trackedModalSig));
                    answerGuardThisFrame = modalArrivalThisFrame;
                    if (panelChanged || modalArrivalThisFrame) navCircleGuard = true;
                    if (((curOpen && !trackedOpen) || modalArrivalThisFrame ||
                         (panelChanged && curPanel != GameUi::Panel::Tabs)) &&
                        (hidKeysHeld() & KEY_X))
                        pad.suppressHeld(KEY_X);
                    trackedPanel = curPanel;
                    trackedModalSig = curSig;
                    trackedOpen = curOpen;
                }
            }
            int synthX = 0, synthY = 0, synthNow = 0;   // (synthNow: the state this frame's input shows)
            {
                const uint32_t now = g_login.sessionMs();
                const u32 heldRaw = held;   // before navigation strips its own keys: what an exit must leave dead
                auto queuePush = [&](const QueuedPress& e) {
                    if (queuedN == 8) {   // full: the oldest drops, never the press just made
                        for (int qi = 1; qi < queuedN; ++qi) queued[qi - 1] = queued[qi];
                        --queuedN;
                    }
                    queued[queuedN++] = e;
                };
                auto buttonAt = [&](int x, int y) -> const GameUi::Button* {
                    const GameUi::Button* hit = nullptr;
                    for (const auto& b : gameUi.buttons())
                        if (x >= b.x && x < b.x + b.w && y >= b.y && y < b.y + b.h) hit = &b;   // last drawn wins, as hit() has it
                    return hit;
                };
                auto capturePress = [&](int x, int y, bool lng) {
                    QueuedPress e{x, y, gameUi.focusGen(), lng, false, -1, 0, 0, 0, 0, 0, 0, false, false};
                    if (const GameUi::Button* b = buttonAt(x, y)) {
                        e.act = (int)b->act; e.arg = b->arg; e.infoKind = b->infoKind; e.dragKind = b->dragKind;
                        e.infoId = b->infoId; e.dragId = b->dragId; e.guid = b->guid; e.back = b->back; e.found = true;
                    }
                    return e;
                };
                auto identityMatches = [&](const QueuedPress& e) {
                    const GameUi::Button* b = buttonAt(e.x, e.y);
                    if (!e.found) return b == nullptr;
                    return b && (int)b->act == e.act &&
                           (b->arg == e.arg || GameUi::argFollowsView((GameUi::Act)e.act)) &&   // arg derived from view (MapZoom, BookNext): same act+spot is the same intent
                           b->infoKind == e.infoKind &&
                           b->dragKind == e.dragKind && b->infoId == e.infoId && b->dragId == e.dragId &&
                           b->guid == e.guid && b->back == e.back;
                };
                bool triangleQueued = false;
                for (int qi = 0; qi < queuedN; ++qi) triangleQueued = triangleQueued || queued[qi].triangle;
                // Triangle is navigation's only with nothing else claiming it: Circle
                // pressed with it is Circle's, a set/rear section (held or toggled) or
                // an armed bind makes it that slot, SELECT/START held makes it theirs.
                const bool triangleNav = (down & KEY_X) && !(down & KEY_B) &&
                    !(held & (KEY_L | KEY_R | KEY_ZL | KEY_ZR | KEY_SELECT | KEY_START)) &&
                    !pad.anyToggledSection() && !gameUi.binding() &&
                    !((padCfg.companionKeys && (compatRearHeld() & 3)) || (padCfg.l3r3Keys && (compatRearHeld() & 12)));
                const bool windowUp = compatLayoutMode() >= 2 && compatPanelIsOpen();
                if (!windowUp || (held & KEY_TOUCH)) {   // the window closed, or a finger: off
                    if (menuMode) {
                        menuMode = false;
                        gameUi.setFocus(false);
                        pad.suppressHeld(heldRaw);   // held in navigation: no set/swim/slot on the way out
                        perf::event("input: menu buttons off (%s)", windowUp ? "a finger" : "the window closed");
                    }
                    // a made-up press still down when its window closed is let go cancelled, so it
                    // taps nothing on the folded window; a real finger cancels it and starts its own
                    if (synth == 1 || synth == 2) gameUi.cancelPress();
                    synth = (!windowUp && (synth == 1 || synth == 2)) ? 3 : 0;
                    queuedN = 0;
                    crossRepeatOn = false;
                } else if ((synth != 0 || queuedN) && triangleNav && !triangleQueued) {
                    // Not eaten, and not jumping the queue either: it toggles when the
                    // presses before it have fired. Its same-frame partner is the
                    // toggle's too (Cross/Square/D-pad pressed with Triangle neither
                    // presses a button nor jumps/interacts/slots afterwards), and a
                    // D-pad held into it repeats no further.
                    QueuedPress e = capturePress(gameUi.focusX(), gameUi.focusY(), false);
                    e.triangle = true;
                    queuePush(e);
                    triangleQueued = true;
                    for (u32& k : repeatOrder) k = 0;
                    const u32 chord = KEY_X | KEY_A | KEY_Y | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT;
                    down &= ~chord; held &= ~chord; upKeys &= ~chord;
                } else if (synth == 0 && !queuedN && triangleNav) {
                    if (menuMode) pad.suppressHeld(heldRaw);   // leaving: held buttons stay navigation's until re-pressed
                    menuMode = !menuMode;
                    // Entering navigation on a panel already on screen is deliberate:
                    // no Circle guard. Entering on the arrival frame itself (the press
                    // meant cycle-target) keeps it, so Circle then only leaves again.
                    if (menuMode && !modalArrivalThisFrame) navCircleGuard = false;
                    gameUi.setFocus(menuMode);
                    queuedN = 0;
                    perf::event("input: menu buttons %s (%d buttons, frame at %d,%d)", menuMode ? "on" : "off",
                                (int)gameUi.buttons().size(), gameUi.focusX(), gameUi.focusY());
                    // the whole chord is the toggle's: a Cross/Square/D-pad pressed with
                    // Triangle neither jumps/interacts nor presses the newly focused button
                    const u32 chord = KEY_X | KEY_A | KEY_B | KEY_Y | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT;
                    down &= ~chord;
                    held &= ~chord;
                    upKeys &= ~chord;
                }
                if (menuMode && gameUi.binding()) {   // a bind is armed: the face buttons are the bind's, navigation leaves
                    menuMode = false;
                    gameUi.setFocus(false);
                    pad.suppressHeld(heldRaw);
                    queuedN = 0;
                    perf::event("input: menu buttons off (a bind is armed)");
                }
                if (!menuMode) { for (u32& k : repeatOrder) k = 0; crossRepeatOn = false; }   // repeat never survives leaving navigation (re-entry with the D-pad/Cross still held stepped/pressed by itself)
                if (menuMode) {   // navigation owns the buttons: shoulders/rear form no set under it (pi.rear is zeroed below)
                    if (down & (KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT | KEY_CPAD_UP | KEY_CPAD_DOWN))
                        perf::event("input: menu buttons keys down 0x%08x held 0x%08x", (unsigned)down, (unsigned)held);
                    const u32 enter = KEY_A, back = KEY_B;   // (platform_vita.cpp maps the system's enter button to A)
                    if ((down & back) && !(held & (KEY_SELECT | KEY_START))) {   // Circle: leave menu buttons; the key goes on (closes the window as before). SELECT/START held + Circle is their chord, not back.
                        menuMode = false;
                        gameUi.setFocus(false);
                        pad.suppressHeld(heldRaw);   // Circle's fresh press still acts; everything else held stays dead
                        if (synth == 1 || synth == 2) { gameUi.cancelPress(); synth = 3; }   // let go cancelled: taps nothing on the way out
                        queuedN = 0;
                        const u32 chord = enter | KEY_X | KEY_Y | KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT |
                                          KEY_L | KEY_R | KEY_ZL | KEY_ZR;
                        down &= ~chord;   // enter/Square/D-pad/shoulder pressed with back do not also act (a shoulder toggled its section on the way out)
                        held &= ~chord;
                        upKeys &= ~chord;
                        if (navCircleGuard) {   // first Circle after a panel change: it only leaves navigation, never also answers/closes the new panel
                            navCircleGuard = false;
                            down &= ~back;
                            held &= ~back;
                            upKeys &= ~back;
                        }
                    } else {
                        const bool focusOk = gameUi.focusSnap();   // no focusable button: a press aims nowhere, not at the stale spot
                        const u32 dirs = KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT;
                        // SELECT held: the D-pad is SELECT's (tab switching), not the focus's -
                        // eating it here left SELECT looking like a tap, so releasing it fired
                        // the context menu instead of turning the tab
                        const bool selectTabs = (held & KEY_SELECT) != 0;
                        const bool startChord = (held & KEY_START) != 0;   // START held in navigation: the menu only, later presses are START's
                        // Navigation leaves only for a START the game UI will consume
                        // (its menu opens over menu panels only, never over a modal
                        // panel or a card/bind/drag/ground spell): an unconsumed START
                        // on an invite/trade/etc. must not throw navigation away.
                        const bool startConsumed = (down & KEY_START) && menuPanelOf(gameUi.panel(gs)) &&
                                                   !gameUi.cancelPending();
                        if (startChord && startConsumed) { menuMode = false; gameUi.setFocus(false); pad.suppressHeld(heldRaw); queuedN = 0;
                                          for (u32& k : repeatOrder) k = 0;
                                          if (synth == 1 || synth == 2) { gameUi.cancelPress(); synth = 3; } }
                        if (selectTabs || startChord || triangleQueued) for (u32& k : repeatOrder) k = 0;   // no repeat resumes after SELECT/START, or past a queued Triangle
                        for (u32& k : repeatOrder) if (!(held & k)) k = 0;   // released: out of the order
                        u32 step = 0;
                        bool stepRepeat = false;   // a repeat is not a press: it must not eat a Cross/Square pressed on its frame
                        if (!selectTabs && !startChord && !triangleQueued && (down & dirs)) {
                            for (u32 d : {KEY_DUP, KEY_DDOWN, KEY_DLEFT, KEY_DRIGHT})
                                if (down & d) {
                                    for (u32& k : repeatOrder) if (k == d) k = 0;
                                    for (u32& k : repeatOrder) if (!k) { k = d; break; }
                                    step = d;   // two at once: the last one moves, the other stays held for repeat
                                }
                            repeatAt = now + 350;
                        } else if (!selectTabs && !startChord && !triangleQueued && now >= repeatAt) {
                            for (int i = 3; i >= 0; --i) if (repeatOrder[i]) { step = repeatOrder[i]; break; }
                            if (step) { repeatAt = now + 110; stepRepeat = true; }
                        }
                        const int fx0 = gameUi.focusX(), fy0 = gameUi.focusY();
                        if (step & KEY_DUP) gameUi.focusMove(0, -1);
                        else if (step & KEY_DDOWN) gameUi.focusMove(0, 1);
                        else if (step & KEY_DLEFT) gameUi.focusMove(-1, 0);
                        else if (step & KEY_DRIGHT) gameUi.focusMove(1, 0);
                        if (step)   // (diagnostics: build 17 - the D-pad did nothing on a Vita)
                            perf::event("input: menu buttons D-pad %s: %d,%d -> %d,%d (%d buttons)",
                                        (step & KEY_DUP) ? "up" : (step & KEY_DDOWN) ? "down" : (step & KEY_DLEFT) ? "left" : "right",
                                        fx0, fy0, gameUi.focusX(), gameUi.focusY(), (int)gameUi.buttons().size());
                        // Held-Cross repeat dies on anything that re-aims or re-purposes
                        // the hold: a D-pad step, Square, a SELECT/START chord, a queued
                        // Triangle. (A fresh Cross press below may arm it again.)
                        if (step || (down & KEY_Y) || selectTabs || startChord || triangleQueued) crossRepeatOn = false;
                        // A D-pad press this frame is navigation only: enter/Square pressed
                        // with it does not also press the button just landed on. A repeat
                        // step is no press, though: enter/Square landing on its frame
                        // presses the button the focus was on before the repeat moved it.
                        // A press made while one is still down queues with its own
                        // aim/page/identity/kind - Cross during Square's info hold and
                        // Square during Cross alike, none eaten.
                        if (focusOk && (!step || stepRepeat) && !selectTabs && !startChord && !triangleQueued && (down & (enter | KEY_Y))) {
                            const int aimX = stepRepeat ? fx0 : gameUi.focusX();
                            const int aimY = stepRepeat ? fy0 : gameUi.focusY();
                            // Square is info only: on a button with no info (every Settings
                            // button) a long press never fired, so releasing it pressed the
                            // button and changed the setting instead. No info, no press.
                            const GameUi::Button* aimBtn = buttonAt(aimX, aimY);
                            const bool info = aimBtn && aimBtn->infoKind != 0;
                            // Cross+Square together: the press, then the info hold behind it - neither eaten.
                            // A press made while one is down (or queued) queues behind, in order.
                            for (int pi2 = 0; pi2 < 2; ++pi2) {
                                const bool lng = pi2 == 1;
                                if (lng ? !((down & KEY_Y) && info) : !(down & enter)) continue;
                                if (synth == 0 && !queuedN) {
                                    perf::event("input: menu buttons %s at %d,%d", lng ? "hold" : "press", aimX, aimY);
                                    synth = 1;
                                    synthAtX = aimX;
                                    synthAtY = aimY;
                                    synthLong = lng;
                                    synthUpAt = now + (synthLong ? 650 : 60);   // Square: held past the 0.5 s long press
                                    // Arm held-Cross repeat only on a direct press of an
                                    // allowlisted stepper/pager/scroll (never a queued
                                    // press, never Square's info hold).
                                    crossRepeatOn = !lng && aimBtn && GameUi::repeatableAct(aimBtn->act);
                                    if (crossRepeatOn) { crossRepeat = capturePress(aimX, aimY, false); crossRepeatAt = now + 400; }
                                } else {
                                    queuePush(capturePress(aimX, aimY, lng));
                                }
                            }
                        }
                        if (!(held & enter)) crossRepeatOn = false;   // released: the next hold is a fresh press
                        else if (crossRepeatOn && focusOk && !step && !selectTabs && !startChord && !triangleQueued &&
                                 !(down & enter) && synth == 0 && !queuedN && now >= crossRepeatAt) {
                            if (gameUi.focusX() != crossRepeat.x || gameUi.focusY() != crossRepeat.y ||
                                crossRepeat.gen != gameUi.focusGen() || !identityMatches(crossRepeat)) {
                                crossRepeatOn = false;   // focus moved, page identity changed, or the button hit its limit and vanished
                            } else {
                                perf::event("input: menu buttons repeat at %d,%d", crossRepeat.x, crossRepeat.y);
                                synth = 1;
                                synthLong = false;
                                synthAtX = crossRepeat.x;
                                synthAtY = crossRepeat.y;
                                synthUpAt = now + 60;
                                crossRepeatAt = now + 120;
                            }
                        }
                        // SELECT held: every chord button reaches the pad, which marks the
                        // chord and suppresses the button itself. Eating enter/Triangle/
                        // Square/shoulders here left SELECT looking like a tap, so its
                        // release fired the context menu after a chord in navigation.
                        const u32 mine = selectTabs ? 0 : dirs | enter | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_ZL | KEY_ZR;
                        down &= ~mine;
                        held &= ~mine;
                        upKeys &= ~mine;
                    }
                }
                if (synth) {   // the made-up touch where it went down: down, held, up (the focus may move meanwhile)
                    synthX = synthAtX;
                    synthY = synthAtY;
                    synthNow = synth;
                    if (synth == 1) synth = 2;
                    else if (synth == 2 && now >= synthUpAt) synth = 3;
                    else if (synth == 3) {
                        synth = 0;   // promotion waits a frame: this frame's release tap has not run yet,
                        synthLong = false;   // so its page change (and focusGen bump) is still ahead - checking
                    }                        // the queue now fired a stale press on the page the tap was about to open
                }
                if (synth == 0 && synthNow == 0 && queuedN) {   // the frame after the release (synthNow 3): promoting now would overwrite the release tap before it ran
                    // A queued press fires only on the page and button it was pressed
                    // on: stale ones drop in order, a later press on the new page
                    // still fires. A queued Triangle toggles in its turn, whatever
                    // page the presses before it opened, and anything queued after
                    // it was pressed after leaving was asked for, so it goes too.
                    while (queuedN) {
                        if (queued[0].triangle) {
                            if (menuMode) pad.suppressHeld(heldRaw);
                            menuMode = !menuMode;
                            if (menuMode && !modalArrivalThisFrame) navCircleGuard = false;   // as the direct Triangle entry above
                            gameUi.setFocus(menuMode);
                            queuedN = 0;
                            perf::event("input: menu buttons %s (queued Triangle)", menuMode ? "on" : "off");
                            break;
                        }
                        if (queued[0].gen != gameUi.focusGen() || !identityMatches(queued[0])) {
                            for (int qi = 1; qi < queuedN; ++qi) queued[qi - 1] = queued[qi];
                            --queuedN;
                            continue;
                        }
                        if (!menuMode) { queuedN = 0; break; }
                        synth = 1;
                        synthLong = queued[0].lng;
                        synthUpAt = now + (synthLong ? 650 : 60);
                        synthAtX = queued[0].x; synthAtY = queued[0].y;
                        for (int qi = 1; qi < queuedN; ++qi) queued[qi - 1] = queued[qi];
                        --queuedN;
                        synthX = synthAtX; synthY = synthAtY; synthNow = 1;
                        synth = 2;
                        break;
                    }
                }
            }
#endif
            {   // an armed bind owned the face/D-pad buttons: whatever is still held
                // when it ends (bound, cancelled) is dead until pressed again, so a
                // Cross held as a slot swims nowhere and a shoulder forms no set
                static bool wasBinding = false;
                if (wasBinding && !gameUi.binding()) pad.suppressHeld(held);
                wasBinding = gameUi.binding();
            }
            PadInput pi;
            pi.down = down;
            pi.held = held;
            pi.up = upKeys;
            if (gameUi.wardrobeOpen(gs)) { pi.down &= ~(KEY_L | KEY_R); pi.held &= ~(KEY_L | KEY_R); pi.up &= ~(KEY_L | KEY_R); }
#if defined(W3D_COMPAT)
            pi.up |= latchedBefore & ~latched;
#endif
            pi.lx = std::clamp(cpRaw.dx / 156.0f, -1.0f, 1.0f);
            pi.ly = std::clamp(cpRaw.dy / 156.0f, -1.0f, 1.0f);
            pi.rx = std::clamp(csRaw.dx / 156.0f, -1.0f, 1.0f);
            pi.ry = std::clamp(csRaw.dy / 156.0f, -1.0f, 1.0f);
#if defined(W3D_COMPAT)
            {   // rear sections do not form under button navigation, and a rear touch held
                // through leaving it is not a fresh press on the other side
                static bool rearThroughNav = false;
                static int rearGen = -1;
                static bool rearWasBinding = false, rearWasWardrobe = false;
                if (rearGen != worldGen) { rearGen = worldGen; rearThroughNav = true; rearWasBinding = rearWasWardrobe = false; }   // a touch held through login forms no section on entry
                const int rawRear = compatRearHeld();
                if (!rawRear) rearThroughNav = false;
                const bool bindingNow = gameUi.binding(), wardrobeNow = gameUi.wardrobeOpen(gs);
                if ((menuMode || navWasMode || modalInputBlocked || wardrobeNow) && rawRear) rearThroughNav = true;   // held through navigation (or its exit frame, a notice, the wardrobe): no fresh section on the other side
                if (rearWasBinding && !bindingNow && rawRear) rearThroughNav = true;   // held through a bind's end likewise (a touch begun during the bind still binds its section)
                if (rearWasWardrobe && !wardrobeNow) pad.suppressHeld(held | (hidKeysHeld() & (KEY_L | KEY_R | KEY_ZL | KEY_ZR)));   // shoulders held through the wardrobe form no set on the way out
                // Triangle already held when a bind arms or the wardrobe opens is that
                // window's, not a cycle/clear waiting for its release or hold inside it
                // (a fresh press still refuses / enters navigation as before).
                if (((bindingNow && !rearWasBinding) || (wardrobeNow && !rearWasWardrobe)) &&
                    (hidKeysHeld() & KEY_X))
                    pad.suppressHeld(KEY_X);
                rearWasBinding = bindingNow; rearWasWardrobe = wardrobeNow;
                // SELECT + a rear quadrant in navigation is SELECT's chord: the pad must
                // see the quadrant to mark it (it forms no section while SELECT is held),
                // or SELECT's release fired the context menu. Navigation alone still
                // zeroes the rear pad.
                const bool selectRearChord = (menuMode || navWasMode) && !modalInputBlocked && !wardrobeNow &&
                                             ((held | down | upKeys) & KEY_SELECT);
                pi.rear = modalInputBlocked || wardrobeNow || (rearThroughNav && !selectRearChord) ? 0 : rawRear;
            }
#endif
#if defined(W3D_COMPAT)
            {
                const GameUi::Panel sp = gameUi.panel(gs);
                const bool menuPanel = sp == GameUi::Panel::Tabs || sp == GameUi::Panel::Menu || sp == GameUi::Panel::Context ||
                                       sp == GameUi::Panel::Buffs || sp == GameUi::Panel::Pet || sp == GameUi::Panel::Inspect ||
                                       sp == GameUi::Panel::ItemInfo || sp == GameUi::Panel::SpellInfo;
                if (compatLayoutMode() >= 2 && !compatPanelIsOpen() && menuPanel && !gameUi.cancelPending() &&
                    (held & KEY_SELECT) && !(held & KEY_START) && (down & (KEY_DLEFT | KEY_DRIGHT)))
                    compatPanelOpen(menuAnchor(gameUi.tab()));   // SELECT + D-pad turns tabs: show them turning
            }
#endif
            {   // Square held inside a window, the keyboard or a bind/drag/card is that
                // window's button, never auto-run; opening one also stops an auto-run.
                // A window folded away is still a window: its panel is up, just unseen.
                const bool squareWindow =
#if defined(W3D_COMPAT)
                    compatPanelPresent() ||   // folded away (Tabs included) is still a window: no auto-run under its bar
#endif
                    gameUi.panel(gs) != GameUi::Panel::Tabs || gameUi.binding() || gameUi.cancelPending();
                if (squareWindow) { pi.held &= ~(u32)KEY_Y; pad.cancelAutoRun(); }
            }
            {   // SELECT's release does what its press meant: a press under a bind, the
                // wardrobe or another panel, or with a window open/closed, keeps that
                // meaning even if the window state changed while it was held.
                static int selectOwner = 0;   // 0 none, 1 window open (context), 2 window closed (reopen), 3 another owner's
                static int selectGen = -1;
                if (selectGen != worldGen) { selectGen = worldGen; selectOwner = 0; }
                if (down & KEY_SELECT) {
                    const GameUi::Panel sp2 = gameUi.panel(gs);
                    const bool menuPanel2 = sp2 == GameUi::Panel::Tabs || sp2 == GameUi::Panel::Menu ||
                                            sp2 == GameUi::Panel::Context || sp2 == GameUi::Panel::Buffs ||
                                            sp2 == GameUi::Panel::Pet || sp2 == GameUi::Panel::Inspect ||
                                            sp2 == GameUi::Panel::ItemInfo || sp2 == GameUi::Panel::SpellInfo;
#if defined(W3D_COMPAT)
                    // A folded answer modal: SELECT's tap shows it (the
                    // reopen below), it is not another owner's press.
                    const bool modalFolded = answerModalPanel(sp2) && compatLayoutMode() >= 2 &&
                                             !compatPanelIsOpen();
#else
                    const bool modalFolded = false;
#endif
                    selectOwner = (gameUi.binding() || gameUi.wardrobeOpen(gs) || gameUi.cancelPending() ||
                                   (!menuPanel2 && !modalFolded)) ? 3
#if defined(W3D_COMPAT)
                                  : compatPanelIsOpen() ? 1 : 2;
#else
                                  : 1;
#endif
                }
                po = pad.update(pi, padCfg, gs.inCombat(), cam.yaw, dt);
                if (po.context) {
#if defined(W3D_COMPAT)
                    const bool openNow = compatPanelIsOpen();
#else
                    const bool openNow = true;
#endif
                    if (selectOwner == 3 || (selectOwner == 1 && !openNow) || (selectOwner == 2 && openNow))
                        po.context = false;   // the press meant something else (or nothing): the release does not reinterpret it
                }
                if (upKeys & KEY_SELECT) selectOwner = 0;
            }
#if defined(W3D_COMPAT)
            // the pad's cancel closes an open menu window first (modes 2 / 3; an NPC window closes the game's own way)
            static GameUi::Tab lastWinTab = GameUi::Tab::Map;   // the menu window last open (SELECT brings it back)
            static bool haveWinTab = false;
            static int winGen = -1;
            if (winGen != worldGen) { winGen = worldGen; haveWinTab = false; }
            if (compatLayoutMode() >= 2 && compatPanelIsOpen() && gameUi.panel(gs) == GameUi::Panel::Tabs) { lastWinTab = gameUi.tab(); haveWinTab = true; }
            const bool backButton = gameUi.backButtonUp(gs);   // a sub-page's "< ..." button, on the page as it stands (not a stale draw): Circle goes back one level, not out
            // Circle in an open window is back/close even with a hotbar set active - the
            // menu tabs and every NPC/other panel alike: the pad made it that set's Circle
            // slot, so turn it back into the cancel here (the UI then cancels a
            // card/drag/ground spell first, goes back, or closes the panel). The one
            // exception is an armed bind: there Circle is the button being bound, and a
            // bare Circle (no set) still cancels the bind. Circle's raw key is B, or A on
            // Japanese systems; its pad slot place is 5 either way.
            // Folded away counts the same as open (bare Circle and set Circle alike),
            // but SELECT/START held + Circle is their chord: the raw key must not
            // re-add the cancel the pad suppressed for it.
            if ((compatPanelPresent() || gameUi.panel(gs) != GameUi::Panel::Tabs) && !gameUi.binding() &&
                !(held & (KEY_SELECT | KEY_START)) &&
                (down & (compatEnterIsCircle() ? KEY_A : KEY_B))) {
                // whichever slot won the chord (Circle+D-pad, Circle+Triangle, a rear
                // section's Circle): in a window Circle is back/close, and its chord
                // partner does not also fire
                po.slot = -1;
                po.compSlot = -1;
                po.cancel = true;
            }
            if (po.cancel && compatPanelPresent() && gameUi.panel(gs) == GameUi::Panel::Tabs && !backButton &&
                !gameUi.cancelPending()) {   // a card / bind / drag / ground spell is cancelled first, the window stays
                // pinned or not: the pin only stops automatic tab switching, it does not keep the window up
                compatPanelClose();
                gameUi.cancelPress();   // a finger still down on the closed window taps nothing when it lets go
                perf::event("input: cancel closed the menu window");
                po.cancel = false;
            }
            {   // Never answer an invite/duel/trade/binder/quest/loot/death/roll unseen:
                // folded away, or on the frame it arrives/changes hands, Circle
                // declines nothing and Square accepts nothing. Square and the Old
                // 3DS B (jump, there the decline/close) are guarded outright: neither
                // cancels a cover or goes back first, so a card/drag/bind/ground
                // spell or a back button up must not let them through to the modal
                // underneath. Circle alone passes for those - cancelling the cover
                // or going back answers nothing.
                const GameUi::Panel ap = gameUi.panel(gs);
                const bool foldedModal = compatLayoutMode() >= 2 && !compatPanelIsOpen() &&
                                         answerModalPanel(ap);
                if (foldedModal || answerGuardThisFrame) {
                    po.interact = false;
                    if (po.slot == 7) po.slot = -1;   // the fixed interact place
                    if (padCfg.scheme == PadScheme::Old3DS) po.jump = false;   // there jump is the decline
                    if (!gameUi.cancelPending() && !backButton) {
                        po.cancel = false;
                        if (po.slot == 5) po.slot = -1;   // the fixed cancel place
                    }
                }
            }
            if (po.context && compatLayoutMode() >= 2 && !compatPanelIsOpen()) {
                const GameUi::Panel cp = gameUi.panel(gs);
                if (cp == GameUi::Panel::Tabs && haveWinTab) {
                    gameUi.openTab(lastWinTab);   // SELECT: the last menu you had open (with a window open it is still the context menu)
                    compatPanelOpen(menuAnchor(lastWinTab));
                    po.context = false;
                    perf::event("input: select reopened the last menu window");
                } else if (cp == GameUi::Panel::Tabs && !haveWinTab) {
                    po.context = false;   // no last window yet: nothing to reopen, and no context menu toggled invisibly under the folded window
                } else if (cp == GameUi::Panel::Menu || cp == GameUi::Panel::Context || cp == GameUi::Panel::Buffs ||
                           cp == GameUi::Panel::Pet || cp == GameUi::Panel::Inspect ||
                           cp == GameUi::Panel::ItemInfo || cp == GameUi::Panel::SpellInfo ||
                           answerModalPanel(cp)) {
                    compatPanelOpen(0);   // an overlay was up but folded away: show it, do not toggle it invisibly
                    po.context = false;
                }
            }
#endif
            uiIn = {down, (down & KEY_TOUCH) != 0, tp.px, tp.py, pl, charYaw, g_login.sessionMs(),
                    g_login.characterName().c_str(), &po, &padCfg, &bars};
            uiIn.compKeys = &compKeys;
            uiIn.touchHeld = (held & KEY_TOUCH) != 0;
            uiIn.touchUp = !modalInputBlocked && (hidKeysUp() & KEY_TOUCH) != 0;
#if defined(W3D_COMPAT)
            if (synthNow && !modalInputBlocked) {   // WoWVita: menu buttons' made-up touch (see above)
                uiIn.touchX = synthX;
                uiIn.touchY = synthY;
                uiIn.touched = synthNow == 1;
                uiIn.touchHeld = synthNow <= 2;
                uiIn.touchUp = synthNow == 3;
                uiIn.down |= synthNow == 1 ? KEY_TOUCH : 0;
            }
#endif
            uiIn.mapId = g_login.mapId();
            uiIn.offline = g_login.offlineWorld();   // WoWVita: the Companions page
            {
                static int statusAge = 0;
                static std::string status;
                static int statusGen = -1;
                if (statusGen != worldGen) { statusGen = worldGen; statusAge = 0; status.clear(); }   // relog: no companion status from the last character
                if (!uiIn.offline) status.clear();
                else if (statusAge++ % 20 == 0) status = g_login.offlineCompanionStatus();
                uiIn.compStatus = status;
            }
#if defined(W3D_COMPAT)
            uiIn.layoutNow = compatLayoutMode();
#endif
            {   // 6.94: the zone we stand in: the top parent of the terrain's area (the map picks its picture by it)
                uint32_t zone = audio::area();
                if (zone == ~0u) zone = 0;
                for (int i = 0; zone && i < 3; ++i) {
                    const uint32_t p = zoneParentOf(zone);
                    if (!p || p == zone) break;
                    zone = p;
                }
                const uint32_t terrainZone = zone;
                zone = undercityFix(g_login.mapId(), zone, pl, audio::area() == ~0u ? 0 : audio::area());
                zone = ironforgeFix(g_login.mapId(), zone, pl);
                audio::setPlace(g_login.mapId(), pl[0], pl[1], true, zone != terrainZone ? zone : 0);
                uiIn.zone = zone;
                g_climateZone = zone;
                uiIn.zoneAtPoint = zoneAtPoint;
                {   // WoWVita step 4: the server hears of the zone (CMSG_ZONEUPDATE, as the stock client does); offline also of the area
                    uint32_t area = audio::area();
                    if (area == ~0u) area = 0;
                    g_login.noteArea(area, zone, offlineAreaAt);
                    if (zone && g_login.game().selfObject()) g_login.game().noteZone(zone, g_login.sessionMs());
                }
            }
            {   // UI stage 10: the ground spells' ring - the C-Stick (with its dead zone), the camera, the ground.
                // 7.21: the Old 3DS has no C-Stick: while a ring is being aimed the Circle Pad moves it instead (and the
                // character stands still, so the stick is not also walking; the camera is already frozen by uiOut.placing).
                const bool oldAim = padCfg.scheme == PadScheme::Old3DS && gameUi.placing();
                circlePosition aim = oldAim ? cpRaw : csRaw;
                const int aimDead = oldAim ? 18 : 24;
                if (aim.dx * aim.dx + aim.dy * aim.dy < aimDead * aimDead) { aim.dx = 0; aim.dy = 0; }
                const float sx = aim.dx / 156.0f, sy = aim.dy / 156.0f;
                const bool live = sx * sx + sy * sy > padCfg.stickDead * padCfg.stickDead;
                uiIn.stickX = live ? std::clamp(sx, -1.0f, 1.0f) : 0.0f;
                uiIn.stickY = live ? std::clamp(sy, -1.0f, 1.0f) * (padCfg.invertY ? -1.0f : 1.0f) : 0.0f;
                uiIn.camYaw = cam.yaw;
                uiIn.groundAt = [](float x, float y, float zRef, float* z) { return streamerFloorHeight(x, y, zRef, z); };
            }
#if !defined(__vita__)
            if (getenv("W3D_TEST_BOOK") && *getenv("W3D_TEST_BOOK") && !gs.book.open) {   // PC test: a two-page book as the server would send it
                static int shown = 0;
                if (shown++ == 600) {
                    auto page = [&](uint32_t id, const char* text, uint32_t next) {
                        w3n::Bytes b;
                        for (int k = 0; k < 4; ++k) b.push_back((uint8_t)(id >> (8 * k)));
                        for (const char* c = text; *c; ++c) b.push_back((uint8_t)*c);
                        b.push_back(0);
                        for (int k = 0; k < 4; ++k) b.push_back((uint8_t)(next >> (8 * k)));
                        gs.handle(0x05B, b, g_login.sessionMs());
                    };
                    page(7001, "Dear $N,$B$BThe Dark Lady watches over us all. This letter is long enough to need wrapping across several lines of the window, so the reader can check that words break where they should and nothing runs off the edge.$B$BOne more paragraph to fill the page, and another, and another, so that the page itself needs the Next button before the second page is reached at all. Lorem ipsum dolor sit amet, consectetur adipiscing elit.$B$B- Varimathras", 7002);
                    page(7002, "<HTML><BODY><P>Page two, written in HTML.</P><P>The end.</P></BODY></HTML>", 0);
                    gs.openBook("A Letter", 7001, g_login.sessionMs());
                }
            }
            if (getenv("W3D_TEST_REALM") && *getenv("W3D_TEST_REALM")) {   // PC test: Settings > Realm (its page number), window open
                static int framesR = 0;
                if (framesR++ == 500) {
                    gameUi.testOpenRealm(atoi(getenv("W3D_TEST_REALM")));
                    if (!compatPanelIsOpen()) compatPanelOpen(0);
                }
            }
            if (getenv("W3D_TEST_ALLIES") && *getenv("W3D_TEST_ALLIES")) {   // PC test: the Allies page (its page number), window open
                static int frames = 0;
                if (frames++ == 500) {
                    gameUi.testOpenAllies(atoi(getenv("W3D_TEST_ALLIES")));
                    if (!compatPanelIsOpen()) compatPanelOpen(0);
                }
            }
#endif
            uiOut = gameUi.update(gs, uiIn, walk);
#if defined(W3D_COMPAT)
            compatPanelEnlarged(gameUi.largeWindowActive(gs, uiIn.offline));
            {   // modes 2 / 3: an NPC window (vendor, loot, gossip ...), the START menu, death - the window opens by itself, on
                // the left like the original's, and closes again when the game is done with it (unless it was open before)
                static bool autoOpened = false;
                static GameUi::Panel lastPanel = GameUi::Panel::Tabs;
                static uint64_t lastModalSig = 0;
                static GameUi::Tab lastTab = GameUi::Tab::Map;
                static int autoGen = -1;
                if (autoGen != worldGen) { autoGen = worldGen; autoOpened = false; lastPanel = GameUi::Panel::Tabs; lastModalSig = 0; lastTab = gameUi.tab(); }
                const GameUi::Panel p = gameUi.panel(gs);
                const uint64_t modalSig = answerModalSignature(gs, gameUi, p);
                // A newly arriving answer modal opens the window from
                // whatever panel was up (folded vendor, folded tabs, another modal
                // it replaced), not only from Tabs: it must be seen to be answered.
                const bool modalArrival = answerModalPanel(p) &&
                                          (p != lastPanel || modalSig != lastModalSig);
                compatWardrobeLayout(p == GameUi::Panel::Wardrobe);
                if (gameUi.tab() != lastTab) autoOpened = false;   // (a tab chosen in the window: it stays open)
                lastTab = gameUi.tab();
                // Triangle held into this panel change is the new window's, not a
                // cycle/clear on its release or hold inside it.
                if ((modalArrival || (p != GameUi::Panel::Tabs && p != lastPanel)) &&
                    (hidKeysHeld() & KEY_X))
                    pad.suppressHeld(KEY_X);
                if (compatLayoutMode() >= 2) {
                    if (((p != GameUi::Panel::Tabs && lastPanel == GameUi::Panel::Tabs) || modalArrival) &&
                        !compatPanelIsOpen()) {
                        compatPanelOpen(0);
                        autoOpened = true;
                        perf::event("input: window %d opened the menu window", (int)p);
                    } else if (p == GameUi::Panel::Tabs && lastPanel != GameUi::Panel::Tabs && autoOpened && !gameUi.pinned()) {
                        compatPanelClose();
                        autoOpened = false;
                    }
                    if (!compatPanelIsOpen()) autoOpened = false;
                }
                lastPanel = p;
                lastModalSig = modalSig;
            }
#endif
            if (uiOut.placing && padCfg.scheme == PadScheme::Old3DS) { po.dir = 0; po.turn = 0; }   // the Circle Pad aims, not walks
            for (const char* e : uiOut.sounds) audio::play(e);
            if (uiOut.soundChanged) audio::setVolumes(padCfg.musicVol, padCfg.sfxVol, padCfg.ambVol);
            {   // stage 5.45: the zone banner and the names of explored areas (glue.txt "Z" lines, AreaTable)
                if (!gs.areaName) gs.areaName = zoneNameOf;
                if (!gs.objectBounds)   // issue #28: game objects are reached at their model's box
                    gs.objectBounds = [&creatureView](uint64_t g, float bmin[3], float bmax[3]) { return creatureView.bounds(g, bmin, bmax); };
                g_zoneBanner.update(g_login.mapId(), audio::area(), g_login.sessionMs(), zoneNameOf, zoneParentOf);
                if (g_zoneBanner.zone()) gs.updateDefaultChannels(g_zoneBanner.zone(), zoneNameOf(g_zoneBanner.zone()), g_login.sessionMs());   // the original's General / Trade / LocalDefense / LFG
            }
            if (uiOut.faceYaw && walk) {   // turn to the target (spell, loot, BADFACING); the camera follows
                charYaw = uiOut.yaw;
                cam.yaw = uiOut.yaw;
            }
            if (uiOut.keyboardShown) lastTick = svcGetSystemTick();   // the keyboard took seconds: no huge dt
            if (uiOut.configChanged) { uiWriteFileAsync(padPath, padCfg.text()); perf::setEnabled(padCfg.perfLog); }   // (6.5: in the background)
            if (compat::cpu::status().enabled != padCfg.fourthCore) {   // WoWVita: Fourth CPU Core toggle, applied live
                compat::cpu::setFourthCoreEnabled(padCfg.fourthCore);
                const compat::cpu::Status cs = compat::cpu::status();
                perf::event("cpu: fourth core %s by the setting (available=%s utilized=%s, %d workers, %d fallbacks)",
                            padCfg.fourthCore ? "enabled" : "disabled", cs.available ? "yes" : "no",
                            cs.utilized ? "yes" : "no", cs.workers, cs.fallbacks);
            }
#if defined(W3D_COMPAT)
            if (uiOut.configChanged) {   // WoWVita: L2 / R2 source and the screen layout take effect at once
                compatSetL2R2(padCfg.scheme == PadScheme::Old3DS ? 0 : padCfg.l2r2);
                compatSetRearCompanion((padCfg.companionKeys || padCfg.l3r3Keys) ? 1 : 0);   // the rear key sections
                compatSetBarOpacity(padCfg.barOpacity);
                if (padCfg.layout >= 0 && padCfg.layout != compatLayoutMode()) {
                    compatLayoutSet(padCfg.layout);
                    if (padCfg.layout >= 2) compatPanelOpen(1);   // (stay in Settings, in the new layout's window)
                }
                perf::event("controls: layout %d, L2/R2 from %d", compatLayoutMode(), padCfg.l2r2);
            }
#endif
            if (uiOut.graphicsChanged) {   // the Settings tab: draw distance, world objects
                distIdx = std::clamp(padCfg.drawDist, 0, 3);
                cam.drawDist = kDrawDists[distIdx];
                rendererSetHorizon(kHorizons[std::clamp(padCfg.horizon, 0, 2)]);   // 6.34b
                rendererSetProjection(cam.drawDist);
                rs.doodads = padCfg.doodads;
                rs.effects = padCfg.effects;
                applyTopMode(padCfg.topMode);
                fsrUpdate();   // 7.27: FSR mode or the top-screen mode changed - live
            }
            if (uiOut.layoutChanged) barsAutofill = false;   // the player bound/cleared something by hand
            if (barsAutofill && bars.empty() && !gs.spells.empty() && bars.autofill(gs)) {
                barsAutofill = false;
                uiOut.layoutChanged = true;
            }
            if (uiOut.layoutChanged && !barsPath.empty()) bars.save(barsPath.c_str());
            if (uiOut.compKeysChanged && !compKeysPath.empty()) compKeys.save(compKeysPath.c_str());
            if (uiOut.quit) break;
            if (uiOut.characters) {   // START menu: log out; the timer runs, the character list comes when it ends
                if (g_login.requestCharacterList()) gs.addSystem(ui::tr("Logging out... move to cancel.", "Выход... двиньтесь, чтобы отменить."), g_login.sessionMs());
            }
            if (g_login.logoutPending() && (po.dir || po.jump)) {   // as the original: moving cancels the logout
                g_login.cancelLogout();
                gs.addSystem(ui::tr("Logout cancelled.", "Выход отменён."), g_login.sessionMs());
            }
            if (uiOut.freeCamera) {
                walk = !walk;
                if (walk) {   // back into the character
                    cam.pos[0] = pl[0];
                    cam.pos[1] = pl[1];
                    cam.pos[2] = pl[2] + 1.7f;
                    eyeValid = false;
                }
            }
            // The game owns the buttons while walking; the developer keys work in the free camera.
            down &= ~(u32)(KEY_SELECT | KEY_START);
            if (walk) down &= ~(u32)(KEY_A | KEY_B | KEY_X | KEY_Y | KEY_L | KEY_R | KEY_ZL | KEY_ZR);
        }
        if (down & KEY_A) rs.doodads = !rs.doodads;
        if (down & KEY_ZR) rs.fog = !rs.fog;
        if (down & KEY_ZL) {   // doodad detail: near / normal / far
            detailIdx = (detailIdx + 1) % 3;   // (6.51: the range itself is set every frame, below)
        }
        if (down & KEY_SELECT) walk = !walk;   // offline (online: the game menu / SELECT via the pad)
        const bool online = g_login.online();
        w3n::GameSession* game = online ? &g_login.game() : nullptr;
        const uint32_t netMs = online ? g_login.sessionMs() : 0;

        if (game && game->terrainDbgRequest) {
            const uint8_t request = game->terrainDbgRequest;
            game->terrainDbgRequest = 0;
            char message[240];
            if (request & 4) {
                const std::string path=std::string(kOutDir)+"/collision_probe.w3dp";
                const bool ok=streamerDumpCollisionTile(pl[0],pl[1],path.c_str());
                game->addSystem(ok ? "Collision tile saved to collision_probe.w3dp" :
                                      "Collision dump unavailable: wait for collision to load and retry",netMs);
                perf::event("collision dump %s map %lu at %.3f %.3f %.3f",ok?"saved":"failed",
                            (unsigned long)curMap,pl[0],pl[1],pl[2]);
            }
            if (request & 1) {
                const auto test = terrain_guard::runSelfTest([&](const char* failure) {
                    game->addSystem(std::string("Terrain test FAIL: ") + failure, netMs);
                    perf::event("terrain test FAIL: %s", failure);
                });
                snprintf(message, sizeof message, "Terrain self-test: %d checks, %d failures (isolated; no rescue)", test.checks, test.failures);
                game->addSystem(message, netMs);
                perf::event("%s", message);
            }
            const auto& st = streamerStats();
            snprintf(message, sizeof message, "Terrain session: %u hold events, %u rejected walk frames, %u descent holds, %u arrival holds, %u automatic rescues",
                     (unsigned)terrainHoldEvents, (unsigned)rejectedWalkFrames, (unsigned)verticalHoldFrames, (unsigned)arrivalHoldFrames, (unsigned)fallRescues);
            game->addSystem(message, netMs);
            perf::event("%s", message);
            snprintf(message, sizeof message, "Collision streamer: %u rejected, %u read failures, %u allocation failures; reserve %u/%u bytes (%u hits, %u misses)",
                     (unsigned)st.integrityRejected, (unsigned)st.integrityReadFailed, (unsigned)st.integrityAllocFailed,
                     (unsigned)st.physicsReserveUsed, (unsigned)st.physicsReserveBytes, (unsigned)st.physicsReserveHits, (unsigned)st.physicsReserveMisses);
            game->addSystem(message, netMs);
            perf::event("%s", message);
        }

        if (online) {   // 7.04: an intro the server started, and the one playing
            w3n::WorldClient& wcm = g_login.worldClientMut();
            if (const uint32_t id = wcm.takeCinematic()) {
                const cine::Sequence* s = id != ~0u ? cineTable.find(id) : nullptr;
                if (s && !cinPlay.s) {
                    cinPlay = CinePlay();
                    cinPlay.s = s;
                    cinPlay.id = id;
                    cinPlay.startMs = netMs;
                    cinPlay.yaw = cam.yaw;
                    cinPlay.pitch = cam.pitch;
                    perf::event("cinematic %u: playing, %.1f s, %zu narration files", (unsigned)id, s->totalMs / 1000.0, s->sounds.size());
                } else {
                    wcm.completeCinematic();
                    perf::event("cinematic %u: not in cinematics.txt - answered at once", (unsigned)id);
                }
            }
            if (cinPlay.s && loadingWorld) cinPlay.startMs = netMs;   // (it starts when the world under the loading screen is there)
            if (cinPlay.s) {
                const uint32_t t = netMs - cinPlay.startMs;
                while (cinPlay.nextSound < cinPlay.s->sounds.size() && cinPlay.s->sounds[cinPlay.nextSound].startMs <= t) {
                    const cine::Sound& sn = cinPlay.s->sounds[cinPlay.nextSound++];
                    audio::playCinematic(sn.file.c_str(), sn.volume);
                }
                const bool skip = !loginUi && (padDown & (KEY_A | KEY_B)) && t > 500;   // 7.08: the raw press (see padDown)
                if (skip || t >= cinPlay.s->totalMs + 300) {
                    audio::playCinematic(nullptr);
                    wcm.completeCinematic();
                    perf::event("cinematic %u: %s after %.1f s", (unsigned)cinPlay.id, skip ? "skipped" : "over", t / 1000.0);
                    cam.yaw = cinPlay.yaw;
                    cam.pitch = cinPlay.pitch;
                    cinPlay = CinePlay();
                } else {
                    uiOut.blockMove = true;   // the character stays put while the camera is away (the original's too)
                    uiOut.blockJump = true;
                }
            }
        } else if (cinPlay.s) {
            audio::playCinematic(nullptr);
            cinPlay = CinePlay();
        }
        if (online) {   // the server announced a map change (instance door, portal, ship to another continent)
            uint32_t pendingMap;
            if (game->takeTransferPending(&pendingMap) && pendingMap != curMap && !loadingWorld) {
                pendingTransport = PendingTransport();   // 7.24: a new transfer supersedes one whose transport never came
                portal.setPicture(ui::assets().loadingScreen(pendingMap));
                portal.setProgress(0.0f);
                portalText = "Loading...";
                portal.start();
            }
        }
        if (portal.phase() == PortalFx::Phase::Hold && !loadingWorld) portalHold += dt;
        else portalHold = 0;
        // 7.24: a transport transfer is finished in two steps - the new world tells the offset on the transport, and the
        // transport object arrives in the new map a little later. Both helpers are used by the teleport below.
        auto transportFor = [&](uint32_t entry, uint64_t prefer) -> std::pair<uint64_t, const w3n::TransportPose*> {
            auto destinationPose = [&](uint64_t guid) -> const w3n::TransportPose* {
                const auto* go = game->objects.find(guid);
                if (!go || go->entry() != entry) return nullptr;
                const auto* p = game->objects.transportPose(guid);
                return p && p->map == game->mapId() ? p : nullptr;
            };
            if (prefer) {
                if (const auto* p = destinationPose(prefer)) return {prefer, p};
            }
            for (auto& [g, o] : game->objects.all()) {
                if (o.type != w3n::ObjType::GameObject || o.entry() != entry) continue;
                if (const auto* p = destinationPose(g)) return {g, p};
            }
            return {0, nullptr};
        };
        auto applyServerTeleport = [&](const float tp[3], float to, bool keepTransport, uint64_t guid, float lx, float ly, float lz, float lo,
                                       const w3n::TransportPose* pose) {
            const bool mapChange = game->mapId() != curMap;
            // 7.03: perf log - a server teleport drops the ride (a server that does not take our place on a zeppelin puts us back)
            perf::event("teleport by the server: map %lu -> %lu, %.1f %.1f %.1f -> %.1f %.1f %.1f, riding %llx (keep %d)",
                        (unsigned long)curMap, (unsigned long)game->mapId(), pl[0], pl[1], pl[2], tp[0], tp[1], tp[2],
                        (unsigned long long)ride.guid, keepTransport ? 1 : 0);
            if (mapChange) {   // close the loading screen over the old world first, then swap the pack under it
                portal.setPicture(ui::assets().loadingScreen(game->mapId()));
                portal.setProgress(0.0f);
                portal.start();
                portalText = "Loading...";
                portalTick = svcGetSystemTick();
                perf::Scope perfScope(perf::kMapLoad);
                while (aptMainLoop() && !portal.closed()) drawPortalFrame(portalDt());
            }
            const bool packOk = ensureMap(game->mapId(), tp);
            destinationPending = true;
            if (!packOk || mapChange || !(streamerTileReadyAt(tp[0], tp[1]) && streamerCollisionReadyAt(tp[0], tp[1])))
                beginLoading(game->mapId(), false);   // the destination is not streamed yet: wait for it
            if (keepTransport && guid && pose) {   // 7.24: the world position came from the transport's own pose
                ride = Ride{guid, lx, ly, lz, lo, pose->o};
                game->mover.reset(tp[0], tp[1], tp[2], to, netMs);   // forgets the old transport and queued packets
                game->mover.setTransport(guid, lx, ly, lz, lo, netMs);
                rideAwaitingFloor = true;   // held until a verified deck is there
                rideEstablished = false;
                rideHoldFrames = 0;
            } else {
                game->mover.reset(tp[0], tp[1], tp[2], to, netMs);
                ride.guid = 0;
                rideAwaitingFloor = false;
                rideEstablished = false;
            }
            memcpy(pl, tp, sizeof pl);
            charYaw = to;
            game->confirmMover(netMs);   // a teleport can leave the server without our mover: it would drop all movement
            safeValid = false;   // 6.14/6.16: the safe place of the fall rescue was in the old place
            groundedFor = 0;
            swimState = swim::State();   // (the mover's reset dropped the swimming flag: the water there decides again)
            airborne = jumped = false;
            plVz = 0;
            heldDir = 0;
            eyeValid = false;
            if (walk) {
                cam.yaw = to;
                cam.pos[0] = pl[0];
                cam.pos[1] = pl[1];
                cam.pos[2] = pl[2] + 1.7f;
            }
            pendingTransport = PendingTransport();
        };
        if (portalHold > 25.0f) {   // the transfer never arrived (aborted)
            if (pendingTransport.active) {   // an offset on a missing ship is NEVER a world-space fallback
                perf::event("transport transfer: still waiting for entry %u on map %u; keeping passenger offset (not world coordinates)",
                            (unsigned)pendingTransport.entry, (unsigned)game->mapId());
                portalText = "Waiting for transport...";
            } else {
                portal.finish();
            }
            portalHold = 0;
        }
        if (loadingWorld) {   // wait for the ground and its collision under the character
            const float* lp = walk ? pl : cam.pos;
            loadElapsed += dt;
            const bool mapOk = game && game->mapId() == curMap;
            const bool tileOk = mapOk && streamerTileReadyAt(lp[0], lp[1]);
            const bool collOk = mapOk && terrain_guard::corridorReady(lp[0], lp[1], lp[0], lp[1], kWalkerRadius, kTileSize, streamerCollisionReadyAt);
            const bool quiet = streamerStats().tilesLoading == 0;
            float target = 0.1f + (tileOk ? 0.45f : 0.0f) + (collOk ? 0.35f : 0.0f) + (quiet ? 0.1f : 0.0f);
            loadShown += (target - loadShown) * std::min(1.0f, dt * 6.0f);
            portal.setProgress(loadShown);
            // Stage 5.28: the tile and its collision being "ready" is not enough (the floor of a building can come from a
            // neighbouring tile's data, or the collision grid of the tile still be empty): there must be a floor under the
            // feet, water or deck. The presentation timeout only opens the screen;
            // after the screen opens, ordinary movement may escape missing support.
            float gz = 0;
            const bool groundOk = collOk && streamerArrivalSupport(lp[0], lp[1], lp[2], &gz);
            LiquidHere lq{};
            const bool liquidFound = collOk && streamerLiquidAt(lp[0], lp[1], lp[2], &lq);
            const bool waterOk = terrain_guard::arrivalLiquid(lp[2], lq.level, liquidFound, W3D_SWIM_DEPTH);
            // 7.24: on a zeppelin the deck at the feet is the floor (the terrain may be the sea far below it) - WoWVita: once
            // that floor is really there (its deck box, or its model's collision streamed in), not just its position
            bool onDeck = false;
            if (mapOk && ride.guid && game->objects.transportPose(ride.guid)) {
                float fz;
                const auto* go=game->objects.find(ride.guid);
                const auto* pose=game->objects.transportPose(ride.guid);
                float w[3];
                w3n::transportToWorld(*pose,ride.lx,ride.ly,ride.lz,ride.lo,w,nullptr);
                onDeck = go && !go->predicted && pose->valid &&
                    ((transportDeckAt(*game,go,*pose,w[0],w[1],&fz) && w[2]-fz>=-2.0f && w[2]-fz<=3.0f) ||
                    streamerObjFloorOf(ride.guid,w[0],w[1],w[2],3.0f,&fz,0.5f));
            }
            if ((tileOk && collOk && (quiet || loadElapsed > 3.0f) && (groundOk || waterOk || onDeck || loadElapsed > 10.0f)) || loadElapsed > 25.0f) {
                loadingWorld = false;
                portal.setProgress(1.0f);
                portal.finish();
                eyeValid = false;
                lastTick = svcGetSystemTick();   // no huge dt after the wait
            }
        }
        portal.update(dt);
        if (online) game->objects.tickTransports(netMs);   // ships and zeppelins along their paths, their passengers with them
        if (!online) cacheApplied = false;
        if (online && !cacheApplied) {   // 7.28: transports of the last session that the server has not sent us yet
            const uint32_t nowSec = (uint32_t)time(nullptr);
            if (cacheTrusted && !cacheLines.empty() && cacheSavedAt && nowSec >= cacheSavedAt && nowSec - cacheSavedAt < 6 * 3600) {
                const uint32_t syncMs = g_login.sessionMs();   // a loading stall may have made netMs stale
                const uint32_t elapsedMs = (nowSec - cacheSavedAt) * 1000u;
                bool validated = false;
                for (const auto& m : cacheLines) {
                    const auto* live = game->objects.find(m.guid);
                    if (!live || live->entry() != m.entry || !live->hasTransportProgress || live->restoredTransport || live->predicted) continue;
                    const int32_t off = (int32_t)((live->transportProgress + (syncMs - live->posMs)) - (m.progress + elapsedMs));
                    if (off > 10000 || off < -10000) {
                        perf::event("transport cache: clock mismatch for entry %u (%ld ms); ignoring snapshot",
                                    (unsigned)m.entry, (long)off);
                        cacheTrusted = false;
                        break;
                    }
                    validated = true;
                }
                if (!cacheTrusted) cacheApplied = true;
                else if (validated) {
                    cacheApplied = true;
                    for (auto m : cacheLines) {
                        m.progress += elapsedMs;
                        if (game->objects.restoreTransport(m, syncMs))
                            perf::event("transport restored: real guid %llx entry %u display %u progress %u (snapshot clock validated)",
                                        (unsigned long long)m.guid, (unsigned)m.entry, (unsigned)m.display, (unsigned)m.progress);
                    }
                }
            } else cacheApplied = true;
            if (cacheApplied) cacheSaveMs = netMs;
        }
        if (online && cacheApplied && netMs - cacheSaveMs > 30000) {   // 7.28: remember where everything is, for next time
            cacheSaveMs = netMs;
            saveTransportCache(game);
        }
        if (online) {   // 7.27: when the client got or lost a transport object (perf log, not the renderer)
            static const char* kTransportEvent[5] = {"create", "out of range", "destroyed", "replaced", "retained out of range"};
            for (const auto& e : game->objects.takeTransportEvents()) {
                const float dx = e.x - pl[0], dy = e.y - pl[1], dz = e.z - pl[2];
                perf::event("transport %s: guid %llx entry %u display %u progress %u at %.1f %.1f %.1f, %.0f yd from us",
                            kTransportEvent[e.kind < 5 ? e.kind : 1], (unsigned long long)e.guid, (unsigned)e.entry, (unsigned)e.display,
                            (unsigned)e.progress, e.x, e.y, e.z, sqrtf(dx * dx + dy * dy + dz * dz));
                if (!cacheTrusted || (e.kind != 0 && e.kind != 3) || !cacheSavedAt) continue;
                for (const auto& m : cacheLines) {   // 7.28: a realm restart resets the progress - drop the memory
                    if (m.entry != e.entry) continue;
                    const uint32_t nowSec = (uint32_t)time(nullptr);
                    const uint32_t expect = m.progress + (nowSec > cacheSavedAt ? (nowSec - cacheSavedAt) * 1000u : 0u);
                    const uint32_t observed = e.progress + (g_login.sessionMs() - e.ms);
                    const int32_t off = (int32_t)(observed - expect);
                    if (e.guid != m.guid || off > 10000 || off < -10000) {
                        perf::event("transport: entry %u is where the last session cannot explain it (server %u, expected %u) - "
                                    "the realm restarted, dropping the guess",
                                    (unsigned)e.entry, (unsigned)e.progress, (unsigned)expect);
                        cacheTrusted = false;
                        game->objects.dropPredictedTransports(0);
                        game->objects.dropRestoredTransports();
                    }
                    break;
                }
            }
        }
        if (online) {   // 7.28: what each SMSG_UPDATE_OBJECT really carried (block by block)
            static const char* kBlock[6] = {"values", "movement", "create", "create (2)", "out of range", "near"};
            for (const auto& b : game->objects.takeBlockNotes()) {
                if (b.kind == 1)
                    perf::event("update packet: %u blocks, %u bytes", (unsigned)b.entry, (unsigned)b.size);
                else if (b.type == 2)
                    perf::event("update create: guid %llx type %u entry %u display %u",
                                (unsigned long long)b.guid, (unsigned)b.objType, (unsigned)b.entry, (unsigned)b.display);
                else
                    perf::event("update block: %s guid %llx", kBlock[b.type & 7], (unsigned long long)b.guid);
            }
        }
        if (online) {   // the server moved us (teleport / new map), in any camera mode
            float tp[3], to;
            if (game->takeTeleport(tp, &to)) applyServerTeleport(tp, to, false, 0, 0, 0, 0, 0, nullptr);
            // 7.24: a transport carried us to another map. The new world gave the offset on it; the transport object
            // itself arrives a little later, and only then is there a world position to load the ground around.
            w3n::GameSession::TransportSpawn ts;
            if (game->takeTransportSpawn(&ts)) {
                pendingTransport = PendingTransport{true, ts.entry, ts.lx, ts.ly, ts.lz, ts.lo, ride.guid};
                perf::event("transport transfer: map %lu, entry %u, offset on it %.1f %.1f %.1f, old ride %llx",
                            (unsigned long)game->mapId(), (unsigned)ts.entry, ts.lx, ts.ly, ts.lz, (unsigned long long)ride.guid);
                uiOut.blockMove = true;
                uiOut.blockJump = true;
            }
            if (pendingTransport.active) {
                auto [guid, pose] = transportFor(pendingTransport.entry, pendingTransport.oldGuid);
                if (guid && pose) {
                    float w[3], wo;
                    w3n::transportToWorld(*pose, pendingTransport.lx, pendingTransport.ly, pendingTransport.lz, pendingTransport.lo, w, &wo);
                    perf::event("transport transfer: entry %u is %llx at %.1f %.1f %.1f; offset %.1f %.1f %.1f -> world %.1f %.1f %.1f",
                                (unsigned)pendingTransport.entry, (unsigned long long)guid, pose->x, pose->y, pose->z,
                                pendingTransport.lx, pendingTransport.ly, pendingTransport.lz, w[0], w[1], w[2]);
                    applyServerTeleport(w, wo, true, guid, pendingTransport.lx, pendingTransport.ly, pendingTransport.lz,
                                        pendingTransport.lo, pose);
                } else {
                    uiOut.blockMove = true;   // the portal is down: the character waits, not walks in the old world
                    uiOut.blockJump = true;
                }
            }
        }
        if (down & KEY_X) {
            distIdx = (distIdx + 1) % 5;
            cam.drawDist = kDrawDists[distIdx];
            rendererSetProjection(cam.drawDist);
        }
        if ((down & KEY_Y) && !bench.running) {
            bench = Bench();
            bench.running = true;
            bench.startTick = frameStart;
            bench.tileLoadsAtStart = streamerStats().tileLoads;
            bench.sumTileMsAtStart = streamerStats().sumTileMs;
            perf::event("benchmark started (40 s circuit, draw distance %.0f)", cam.drawDist);
        }

        // Refresh authoritative building/transport collision before any local
        // arrival or movement query. Rendering consumes the same pose snapshot.
        buildingModels.clear();
        if (online && game->mapId()==curMap)
            addObjectBuildings(*game,netMs,cam.pos,cam.drawDist,buildingModels);
        else if (online) streamerObjWmoTick(netMs);
        perf::lap(perf::kUi);
        perf::mark("camera / movement");
        // --- camera
        if (bench.running) {
            if (online && wasOnlineWalk) {   // the camera leaves the character: stop it on the server
                game->mover.stopAll(netMs);
                wasOnlineWalk = false;
                heldDir = 0;
            }
            float t = (float)ticksToMs(frameStart - bench.startTick) / 1000.0f;
            float a = t / 40.0f * 6.2831853f;
            cam.pos[0] = spawn[0] + cosf(a) * kTileSize * 0.7f;
            cam.pos[1] = spawn[1] + sinf(a) * kTileSize * 0.7f;
            if (streamerGroundHeight(cam.pos[0], cam.pos[1], &ground)) cam.pos[2] = ground + 15.0f;
            cam.yaw = a + 1.5707963f;
            cam.pitch = -0.12f;
            if (t >= 40.0f) {
                bench.running = false;
                writeReport(&bench, cam.drawDist, rs);
                perf::event("benchmark finished (report.txt, bench.csv)");
            }
        } else {
            circlePosition cp = cpRaw, cs = csRaw;
            // Dead zones: a resting C-Stick reads a few units off centre and turned the camera slowly.
            auto dead = [](circlePosition& c, int r) {
                if (c.dx * c.dx + c.dy * c.dy < r * r) { c.dx = 0; c.dy = 0; }
            };
            dead(cp, 18);
            dead(cs, 24);
            const bool onlineWalk = online && walk;
            if (onlineWalk) {   // camera and facing from the controller scheme
                if (!uiOut.placing) {   // (UI stage 10: while a ground spell is aimed the C-Stick moves its ring)
                    cam.yaw += po.camYaw;
                    cam.pitch = std::clamp(cam.pitch + po.camPitch, -1.4f, 1.4f);
                }
                if (po.zoom) camDist = std::clamp(camDist + po.zoom * 8.0f * dt, 0.0f, 15.0f);
                if (po.centerCamera) { cam.yaw = charYaw; cam.pitch = -0.1f; }
                if (padCfg.scheme == PadScheme::Old3DS) {
                    charYaw = cam.yaw;                       // the camera is the character
                } else if (po.faceYaw && !uiOut.blockMove) {   // turn towards the stick / camera, quickly but not in one frame
                    float d = remainderf(po.yaw - charYaw, 6.2831853f);
                    float step = 14.0f * dt;
                    charYaw += std::clamp(d, -step, step);
                }
                // WoWVita (#339): camera follow - behind the character, looking where they face, so the left
                // stick alone steers (face movement on or off, in combat too). The right stick still orbits:
                // a manual turn overrides while held and for a grace after, then the camera eases back behind.
                // Pitch stays the player's. Snap only under a loading screen (teleport / zone change).
                if (padCfg.cameraFollow && padCfg.scheme != PadScheme::Old3DS && !uiOut.placing)
                    cam.yaw = camFollow.update(cam.yaw, charYaw, dt, po.camYaw != 0.0f, loadingWorld);
                else camFollow.reset();
            } else {
                float lookX = cs.dx / 156.0f, lookY = cs.dy / 156.0f;
                if (held & KEY_DLEFT) lookX = -1;
                if (held & KEY_DRIGHT) lookX = 1;
                if (held & KEY_DUP) lookY = 1;
                if (held & KEY_DDOWN) lookY = -1;
                cam.yaw -= lookX * 1.8f * dt;
                cam.pitch = std::clamp(cam.pitch + lookY * 1.2f * dt, -1.4f, 1.4f);
            }
            if (online && !onlineWalk && wasOnlineWalk) {   // left the character: release the keys on the server
                game->mover.stopAll(netMs);
                heldDir = 0;
            }
            wasOnlineWalk = onlineWalk;
            // possession (Mind Control, Eyes of the Beast, Eye of Kilrogg): the movement is the controlled unit's. The character's place is
            // kept and given back; meanwhile pl is the unit's place and the usual walking drives it (the server moves the unit from it).
            {
                static uint64_t ctlPrev = 0;
                static float ctlSave[4] = {0, 0, 0, 0};
                const uint64_t cg = (onlineWalk && game) ? game->controlGuid() : 0;
                if (cg != ctlPrev) {
                    if (cg) {
                        if (const w3n::WorldObject* u = game->objects.find(cg)) {
                            ctlSave[0] = pl[0]; ctlSave[1] = pl[1]; ctlSave[2] = pl[2]; ctlSave[3] = charYaw;
                            float up[3], uo = charYaw;
                            u->positionAt(netMs, up, &uo);
                            game->mover.stopAll(netMs);
                            pl[0] = up[0]; pl[1] = up[1]; pl[2] = up[2]; charYaw = uo;
                            game->mover.reset(pl[0], pl[1], pl[2], charYaw, netMs);
                            game->sendActiveMoverFor(cg, netMs);
                            airborne = jumped = false;
                            plVz = 0;
                            heldDir = 0;
                            ctlPrev = cg;
                        }
                    } else {
                        game->mover.stopAll(netMs);
                        pl[0] = ctlSave[0]; pl[1] = ctlSave[1]; pl[2] = ctlSave[2]; charYaw = ctlSave[3];
                        if (game) {
                            game->mover.reset(pl[0], pl[1], pl[2], charYaw, netMs);
                            game->sendActiveMoverFor(0, netMs);   // (0: ourselves)
                        }
                        airborne = jumped = false;
                        plVz = 0;
                        heldDir = 0;
                        ctlPrev = 0;
                    }
                }
            }
            wallHit = false;
            if (onlineWalk) {
                collectDoorBoxes(*game, creatureView, pl, doorBoxes);
                collectStaticDecks(*game, pl, staticDecksNear);
            } else {
                doorBoxes.clear();
                staticDecksNear.clear();
            }
            // Server-driven movement (stage 5.20 taxi, 7.13 Charge): the server flies / charges us along a spline
            // (SMSG_MONSTER_MOVE on our own object). We send no movement, follow the spline; a taxi also puts the camera
            // behind the mount. Charge uses the normal third-person camera.
            bool serverMoveNow = false, taxiNow = false;
            float fpos[3] = {0, 0, 0}, fyaw = 0;
            if (onlineWalk) serverMoveNow = game->selfServerMove(netMs, fpos, &fyaw, &taxiNow);
            if (wasServerMove && !serverMoveNow && onlineWalk) {   // landed / charge ended: stand on the ground where it ended
                game->endSelfServerMove(pl, charYaw, netMs);   // puts the mover at the exact end of the spline
                const w3n::MovementInfo& end = game->mover.info();
                pl[0] = end.x; pl[1] = end.y; pl[2] = end.z; charYaw = end.o;
                destinationPending = true;
                safeValid = false;
                groundedFor = 0;
                float gz = 0;
                const bool ready = game->mapId() == curMap && terrain_guard::corridorReady(pl[0], pl[1], pl[0], pl[1], kWalkerRadius, kTileSize, streamerCollisionReadyAt);
                const bool floorOk = ready && streamerDynamicCorridorReady(pl[0],pl[1],pl[0],pl[1],kWalkerRadius) && streamerArrivalSupport(pl[0], pl[1], pl[2], &gz);
                if (terrain_guard::snapArrival(pl[2], gz, floorOk, kStepHeight)) pl[2] = gz;
                game->mover.reset(pl[0], pl[1], pl[2], charYaw, netMs);
                airborne = jumped = false;
                plVz = 0;
                heldDir = 0;
                eyeValid = false;
            }
            wasServerMove = serverMoveNow;
            const bool wrongMap = onlineWalk && game->mapId() != curMap;
            // Reconstruct a server-provided ride before choosing the local physics path,
            // including on login. The passenger stays at that offset until its deck is verified.
            if (onlineWalk && !wrongMap && !ride.guid && !pendingTransport.active && !serverMoveNow) {
                const auto* me = game->objects.find(game->selfGuid());
                if (me && (me->mv.flags & w3n::MoveFlag::OnTransport) && me->mv.transportGuid && me->mv.time != rideSeenStamp) {
                    const auto* pose = game->objects.transportPose(me->mv.transportGuid);
                    if (pose && pose->map == game->mapId()) {
                        rideSeenStamp = me->mv.time;
                        ride = Ride{me->mv.transportGuid, me->mv.tx, me->mv.ty, me->mv.tz, me->mv.to, pose->o};
                        rideAwaitingFloor = true;
                        rideEstablished = false;
                        rideHoldFrames = 0;
                        game->mover.setTransport(ride.guid, ride.lx, ride.ly, ride.lz, ride.lo, netMs);
                    }
                }
            }
            // Stage 1 (#170): teleport/spline arrival releases on floor proof
            // (support anywhere below, deep liquid, or deck), holds briefly
            // while data settles, then releases anyway - a permanently
            // missing floor must not soft-lock the player.
            if (onlineWalk && destinationPending && !loadingWorld && !serverMoveNow && !wrongMap && !ride.guid && !pendingTransport.active) {
                float proofZ = 0; bool proofBuilding = false;
                LiquidHere proofLiquid{};
                const bool proof = streamerSupportBelow(pl[0], pl[1], pl[2] + terrain_guard::landingTolerance, &proofZ, &proofBuilding) ||
                    terrain_guard::arrivalLiquid(pl[2], proofLiquid.level,
                        streamerLiquidAt(pl[0], pl[1], pl[2], &proofLiquid), W3D_SWIM_DEPTH);
                arrivalHoldSeconds += dt;
                const auto decision = terrain_guard::arrivalDecision(proof, arrivalHoldSeconds, 3.0f);
                if (decision != terrain_guard::ArrivalDecision::Hold) {
                    if (decision == terrain_guard::ArrivalDecision::ReleaseTimeout)
                        perf::event("terrain arrival released without floor proof after %.1f s at %.1f %.1f %.1f",
                                    arrivalHoldSeconds, pl[0], pl[1], pl[2]);
                    destinationPending = false;
                    arrivalHoldSeconds = 0;
                }
            } else if (!destinationPending) arrivalHoldSeconds = 0;
            const w3n::TransportPose* ridePose = onlineWalk && ride.guid ? game->objects.transportPose(ride.guid) : nullptr;
            const w3n::WorldObject* rideObject = ridePose ? game->objects.find(ride.guid) : nullptr;
            const bool transportMapWait = onlineWalk && (pendingTransport.active ||
                (rideObject && rideObject->isPathTransport() && ridePose->map != game->mapId()));
            static bool wasTransportMapWait = false;
            if (transportMapWait && !wasTransportMapWait)
                perf::event("ride: waiting for server map transfer, guid %llx, client map %u, path map %u; keeping passenger offset",
                            (unsigned long long)ride.guid, (unsigned)game->mapId(), ridePose ? (unsigned)ridePose->map : 0u);
            wasTransportMapWait = transportMapWait;
            // Stage 5.28: walking into a dungeon door / the tram entrance / any area trigger tells the server (CMSG_AREATRIGGER);
            // not while a map is loading, not on a taxi (the server ignores those anyway), not under the transfer screen.
            if (game && onlineWalk && !serverMoveNow && !transportMapWait && !wrongMap && !destinationPending && !loadingWorld && portal.phase() == PortalFx::Phase::Idle) game->checkAreaTriggers(pl, netMs);
            if (serverMoveNow) {
                if (!wasServerMoveSent) { game->mover.stopAll(netMs); wasServerMoveSent = true; game->stopFollow(netMs, false); }
                pl[0] = fpos[0]; pl[1] = fpos[1]; pl[2] = fpos[2];
                charYaw = fyaw;
                airborne = jumped = false;
                plVz = 0;
                heldDir = 0;
                eye[0] = pl[0]; eye[1] = pl[1]; eye[2] = pl[2] + (taxiNow ? 2.2f : 1.7f);   // above the mount's back / our head
                eyeValid = true;
                const float d = taxiNow ? std::max(camDist, 9.0f) : camDist;
                float fw[3] = {cosf(cam.pitch) * cosf(cam.yaw), cosf(cam.pitch) * sinf(cam.yaw), sinf(cam.pitch)};
                cam.pos[0] = eye[0] - fw[0] * d;
                cam.pos[1] = eye[1] - fw[1] * d;
                cam.pos[2] = eye[2] - fw[2] * d + 0.4f;
                audio::setListener(pl[0], pl[1], pl[2], cam.yaw);
            } else {
                wasServerMoveSent = false;
            }
            auto detachRide = [&]() {
                if (const auto* me = game->objects.find(game->selfGuid())) rideSeenStamp = me->mv.time;
                ride.guid = 0;
                rideEstablished = rideAwaitingFloor = false;
                rideHoldFrames = 0;
                destinationPending = false;
                game->mover.setPosition(pl[0],pl[1],pl[2],charYaw);
                game->mover.clearTransport(netMs);
            };
            auto rideHeldOnTransport = [&]() -> bool {
                if (!onlineWalk || serverMoveNow || transportMapWait || !ride.guid) return false;
                const w3n::TransportPose* tp = game->objects.transportPose(ride.guid);
                const auto* owner=game->objects.find(ride.guid);
                if (!tp||!tp->valid||!owner||owner->predicted) {
                    // An absent or merely predicted pose is not a disembark
                    // event. Keep the last world point and passenger offset
                    // until authority returns or an explicit transfer arrives.
                    rideAwaitingFloor=true;destinationPending=true;++arrivalHoldFrames;
                    return true;
                }
                if(!rideAwaitingFloor&&airborne)return false;
                float w[3], wo, fz;
                w3n::transportToWorld(*tp, ride.lx, ride.ly, ride.lz, ride.lo, w, &wo);
                float deckZ = 0;
                const bool authored = transportDeckAt(*game,owner,*tp,w[0],w[1],&deckZ);
                const bool floor = (authored && w[2]-deckZ>=-2.0f && w[2]-deckZ<=3.0f) ||
                                   streamerObjFloorOf(ride.guid,w[0],w[1],w[2],3.0f,&fz,0.5f);
                float stationZ=0;
                const bool station = !floor && rideEstablished && !airborne && game->mapId()==curMap &&
                    streamerStationarySupport(w[0],w[1],w[2],&stationZ);
                const auto support = terrain_guard::selectRideSupport(true,pendingTransport.active,
                    rideEstablished,floor,station,airborne);
                if (support == terrain_guard::RideSupport::Carriage) {
                    if (rideAwaitingFloor) {
                        destinationPending = false;
                        perf::event("ride: verified deck after %u frames", (unsigned)rideHoldFrames);
                    }
                    rideEstablished = true;
                    rideAwaitingFloor = false;
                    rideHoldFrames=0;
                    return false;
                }
                if (support == terrain_guard::RideSupport::Station) {
                    pl[0]=w[0]; pl[1]=w[1]; pl[2]=stationZ;
                    charYaw += tp->o - ride.shipO;
                    detachRide();
                    return false;
                }
                // A model may disappear after boarding, not only at arrival.
                // Retain the authoritative local offset; never inherit the
                // ground far beneath a missing deck.
                rideAwaitingFloor=true;
                destinationPending=true;
                ++arrivalHoldFrames;
                if (rideHoldFrames++ == 0)
                    perf::event("ride: transport %llx has no floor here yet (model loading) - holding the passenger at %.1f %.1f %.1f on it",
                                (unsigned long long)ride.guid, ride.lx, ride.ly, ride.lz);
                pl[0] = w[0]; pl[1] = w[1]; pl[2] = w[2];
                charYaw += tp->o - ride.shipO;
                ride.shipO = tp->o;
                // Self rendering reads mover.info(), not pl. Keep it at the
                // carried world pose without publishing unverified movement.
                game->mover.setPosition(pl[0],pl[1],pl[2],charYaw);
                return true;
            };
            if (serverMoveNow) {
                // handled above
            } else if (wrongMap || (onlineWalk && destinationPending && !ride.guid && !pendingTransport.active)) {
                ++arrivalHoldFrames;
                // This is not a fall or recovery. Keep the server's arrival coordinates
                // and continue servicing UI/network after the screen's time limit.
                airborne = jumped = false;
                plVz = 0;
                heldDir = 0;
                groundedFor = 0;
                safeValid = false;
                g_unstuckRequest = false; // never reuse a last-safe point from a different arrival
                // WoWVita: the spell effects' table is read behind the loading screen (in the first frame of the world it was
                // a 1 to 2.5 s stall). Once a map: load() answers at once after the first time.
                if (rs.effects > 0) spellView.load();
                static uint32_t lastArrivalLog = 0;
                if (netMs - lastArrivalLog >= 3000) {
                    lastArrivalLog = netMs;
                    perf::event("terrain arrival held: map %u pack %u at %.1f %.1f %.1f", (unsigned)game->mapId(), (unsigned)curMap, pl[0], pl[1], pl[2]);
                }
                if (!loadingWorld && g_unstuckHome) {
                    g_unstuckHome = false;
                    if (g_login.offlineWorld()) {
                        if (!g_login.offlineHome()) perf::event("unstuck home: no bind point yet");
                    } else game->castSpell(8690, netMs);
                }
            } else if (rideHeldOnTransport()) {
                // WoWVita: carried to a new map on a zeppelin whose floor is not there yet - stay at the offset on it
                // (moving with it), no falling, until the deck or the model's collision is under the feet
                airborne = jumped = false;
                plVz = 0;
                heldDir = 0;
                if (!loadingWorld && g_unstuckHome) {
                    g_unstuckHome = false;
                    if (g_login.offlineWorld()) {
                        if (!g_login.offlineHome()) perf::event("unstuck home: no bind point yet");
                    } else game->castSpell(8690, netMs);
                }
            } else if (transportMapWait) {
                ++arrivalHoldFrames;
                // A path changing continent is NOT permission to relocate the player. Wait for SMSG_NEW_WORLD,
                // without falling through the now-hidden deck, clearing ONTRANSPORT, or sending remote-map XYZ
                // as movement in the old world. The network/UI keep running.
                airborne = jumped = false;
                plVz = 0;
                heldDir = 0;
            } else if (onlineWalk) {
                soundReqs.clear();   // this frame's sounds (the movement below may add a splash)
                // --- ships: the server may have put us on one (login, a zeppelin transfer); we carry our offset with it.
                // 7.24: while a transport map change waits for the transport object, the old ride is meaningless.
                if (!pendingTransport.active) {
                    if (ride.guid) {
                        const w3n::TransportPose* tp = game->objects.transportPose(ride.guid);
                        if (!tp) {   // preserve transport ownership until authoritative geometry returns
                            rideAwaitingFloor = true;
                            destinationPending = true;
                        } else {
                            float w[3], wo;
                            w3n::transportToWorld(*tp, ride.lx, ride.ly, ride.lz, ride.lo, w, &wo);
                            pl[0] = w[0]; pl[1] = w[1]; pl[2] = w[2];
                            charYaw += tp->o - ride.shipO;   // the ship turns, we turn with it
                            ride.shipO = tp->o;
                        }
                    }
                }
                // Ground under (x, y): a deck at about the feet height first (also from the quay: boarding), else the world.
                // 6.14: a falling walker (or a slow frame) must not skip a deck between two samples: the deck counts down to the
                // distance fallen this frame below the usual window.
                const float fallDrop = airborne && plVz < 0 ? -plVz * dt + 0.5f : 0.0f;
                auto floorQ = [&](float x, float y, float zref, float* g, bool* onF = nullptr) -> bool {
                    float deckZ = 0;
                    bool haveDeck = false;
                    if (ride.guid) {
                        const auto* pose=game->objects.transportPose(ride.guid);
                        const auto* go=game->objects.find(ride.guid);
                        float modelZ=0;
                        if (!pose || !pose->valid || !go || go->predicted) return false;
                        if (streamerObjFloorOf(ride.guid,x,y,zref,3.0f+fallDrop,&modelZ,airborne?0.0f:kStepHeight)) {
                            *g=modelZ; if (onF) *onF=true; return true;
                        }
                        if (transportDeckAt(*game,go,*pose,x,y,&deckZ) &&
                            w3n::deckReaches(deckZ,zref,3.0f,fallDrop)) {
                            *g=deckZ; if (onF) *onF=true; return true;
                        }
                        // Outside the physical deck the only admissible standing
                        // floor is independently verified stationary geometry.
                        if (!streamerStationarySupport(x,y,zref,g)) return false;
                        if (onF) *onF=true;
                        return true;
                    }
                    for (auto& [guid, pose] : game->objects.transportPoses()) {
                        const auto* go=game->objects.find(guid);
                        if (!go || go->predicted || !pose.valid ||
                            (go->isPathTransport() && pose.map != game->mapId())) continue;
                        float dz=0;
                        if (transportDeckAt(*game,go,pose,x,y,&dz) &&
                            w3n::deckReaches(dz,zref,kStepHeight,fallDrop) &&
                            (!haveDeck || dz>deckZ)) { deckZ=dz; haveDeck=true; }
                    }
                    // platforms among the objects: the highest one the feet can reach, unless the world's own floor is higher
                    float sg = 0;
                    bool haveS = false;
                    for (const StaticDeck& sd : staticDecksNear) {
                        float dz;
                        if (!w3n::staticDeckAt(*sd.deck, sd.pos, sd.yaw, sd.scale, x, y, &dz)) continue;
                        if (!w3n::deckReaches(dz, zref, kStepHeight, fallDrop)) continue;
                        if (!haveS || dz > sg) { sg = dz; haveS = true; }
                    }
                    bool held=false;
                    bool w = streamerFloorHeight(x, y, zref, g, onF, &held);
                    if (haveS && (!w || held || sg > *g)) {
                        *g = sg;
                        if (onF) *onF = true;
                        w=true; held=false;
                    }
                    if (haveDeck && (!w || held || *g>zref+kStepHeight || deckZ>*g+0.03f)) {
                        *g=deckZ;
                        if (onF) *onF=true;
                        return true;
                    }
                    if (!airborne && (!w || held || *g>zref+kStepHeight || *g<zref-terrain_guard::walkJointHeight)) {
                        float verified=0;bool building=false;
                        if (streamerWalkSupport(x,y,zref,&verified,&building) &&
                            verified>=zref-kStepHeight) {
                            *g=verified;if(onF)*onF=building;return true;
                        }
                    }
                    return w;
                };
                // Water walking (ghosts, the spell): the surface of a liquid is a floor to walk on (stage 5.26).
                const bool waterWalker = (game->mover.info().flags & w3n::MoveFlag::WaterWalking) != 0;
                auto floorW = [&](float x, float y, float zref, float* g, bool* onF = nullptr) -> bool {
                    bool ok = floorQ(x, y, zref, g, onF);
                    if (waterWalker && !ride.guid) {
                        LiquidHere lq;
                        if (streamerLiquidAt(x, y, zref, &lq) && (!ok || lq.level > *g) && zref >= lq.level - 1.0f) {
                            *g = lq.level;
                            if (onF) *onF = false;
                            ok = true;
                        }
                    }
                    return ok;
                };
                // Unlike floorW (walking steps), a descending foot cannot land on a
                // nearby upper floor or a synthetic held height. Include independently
                // authored decks at the same vertical limit as world/object collision.
                auto supportBelow = [&](float x, float y, float upper, float* out, bool* onF) {
                    bool building = false;
                    float best = 0;
                    bool found = streamerSupportBelow(x, y, upper, &best, &building);
                    auto add = [&](float z, bool isBuilding) {
                        const bool better = !found || z > best;
                        terrain_guard::addSupport(z, upper, found, best);
                        if (better && found && best == z) building = isBuilding;
                    };
                    for (auto& [guid, pose] : game->objects.transportPoses()) {
                        const auto* go = game->objects.find(guid);
                        if (!go || go->predicted || (go->isPathTransport() && pose.map != game->mapId())) continue;
                        float dz=0;
                        if (pose.valid && transportDeckAt(*game,go,pose,x,y,&dz)) add(dz,true);
                    }
                    for (const StaticDeck& sd : staticDecksNear) {
                        float dz;
                        if (w3n::staticDeckAt(*sd.deck, sd.pos, sd.yaw, sd.scale, x, y, &dz)) add(dz, true);
                    }
                    if (waterWalker) {
                        LiquidHere lq{};
                        if (streamerLiquidAt(x, y, upper, &lq)) add(lq.level, false);
                    }
                    if (found) { *out = best; *onF = building; }
                    return found;
                };
                // A walking height is only acceptable if a genuine support query
                // independently agrees. This refuses held values and authored
                // holes without suppressing normal steps, decks or water walking.
                auto verifiedWalkSupport = [&](float x, float y, float floor) {
                    float z = 0;
                    bool building = false;
                    if (!std::isfinite(floor)) return false;
                    if (supportBelow(x, y, floor + terrain_guard::landingTolerance, &z, &building) &&
                        std::fabs(z-floor)<=0.1f) return true;
                    return !airborne && !ride.guid &&
                           streamerWalkSupport(x,y,floor,&z,&building) && std::fabs(z-floor)<=0.1f;
                };
                // UI stage 9: following another unit (the target menu's Follow): the client runs after it; any move,
                // jump or turn of our own, death, a taxi or a loading screen ends it (like the original's auto-follow)
                if (game->following) {
                    if (po.dir || po.jump || po.turn != 0 || uiOut.blockMove || loadingWorld || game->life() != w3n::Life::Alive) {
                        game->stopFollow(netMs);
                    } else {
                        float fy = charYaw;
                        if (game->followStep(pl, &fy, netMs)) {
                            po.dir = w3n::MoveFlag::Forward;
                            po.walk = false;
                        }
                        charYaw = fy;
                    }
                }
                // WoWVita: `.dbg profiler test` - a measured flight through the places of prof::kLegs (profiler.hpp)
                profSpeed = 0;
                if (game->profilerStop) {
                    game->profilerStop = false;
                    if (prof::active()) game->sendChat(0, ".dbg god release", "", netMs);
                    prof::stop();
                    game->dbgFly = game->dbgNoclip = false;
                }
                if (game->profilerRequest) {
                    game->profilerRequest = false;
                    if (!g_login.offlineWorld()) {
                        game->addSystem(".dbg: the profiler flight is for the offline world", netMs);
                    } else if (!prof::active()) {
                        profMask = 0;
                        for (int li = 0; li < prof::kLegCount; ++li) {   // which places have a pack (one without is left out)
                            const uint32_t pm = prof::kLegs[li].map;
                            if (!pm) { profMask |= 1u << li; continue; }
                            char pp[128];
                            snprintf(pp, sizeof pp, "%s/map%lu.w3dp", g_packDir.c_str(), (unsigned long)pm);
                            if (FILE* pf = fopen(pp, "rb")) { profMask |= 1u << li; fclose(pf); }
                        }
                        char st[320];
                        snprintf(st, sizeof st, "draw distance %.0f (setting %.0f), doodad range %.1f, effects %d, grass %d, fog %d, doodads %d, pace %d, auto-detail setting %d (off for the run), places with a pack: 0x%x",
                                 cam.drawDist, kDrawDists[distIdx], rs.doodadRange, rs.effects, rs.grass, (int)rs.fog, (int)rs.doodads, padCfg.pace,
                                 (int)padCfg.autoDetail, (unsigned)profMask);
                        prof::request(st, game->profilerFast, game->profilerTest, game->profilerPart);
                        game->sendChat(0, ".dbg god hold", "", netMs);
                        game->addSystem(".dbg: profiler: running through the cities, open country, a cave and a dungeon; nothing can hurt you meanwhile, and you come back here at the end. The report goes into perf_events.txt", netMs);
                    }
                }
#if defined(W3D_COMPAT)
                if (game->drawDirectRequest >= 0) {   // WoWVita: `.dbg drawdirect on|off|check` - to compare, and to rule it out
                    uint32_t direct = 0, kinds = 0, refused = 0;
                    const bool on = compatDirect(game->drawDirectRequest > 2 ? -1 : game->drawDirectRequest, &direct, &kinds, &refused);
                    game->drawDirectRequest = -1;
                    char ln[200];
                    snprintf(ln, sizeof ln, ".dbg: drawing straight to the graphics chip is %s (%u draws so far, %u kinds, %u of them left to the library)", on ? "on" : "off", (unsigned)direct, (unsigned)kinds, (unsigned)refused);
                    game->addSystem(ln, netMs);
                }
                if (game->drawThreadRequest >= 0) {   // WoWVita: `.dbg drawthread on|off` - to compare, and to rule it out
                    if (game->drawThreadRequest < 2) compatDrawThreadSerial(game->drawThreadRequest == 0);
                    game->drawThreadRequest = -1;
                    int on = 0;
                    double busy = 0, waited = 0;
                    compatDrawThread(&on, &busy, &waited);
                    game->addSystem(on == 1 ? ".dbg: the drawing runs beside the game, on its own thread"
                                    : on == 2 ? ".dbg: the game waits for every draw, as before (until `.dbg drawthread on` or a restart)"
                                              : ".dbg: there is no drawing thread here", netMs);
                }
#endif
                if (game->cpuDbgRequest) {   // WoWVita: `.dbg cpu` - fourth-core diagnostics
                    game->cpuDbgRequest = false;
                    const compat::cpu::Status cs = compat::cpu::status();
                    char ln[320];
                    snprintf(ln, sizeof ln, ".dbg: cpu fourth core available=%s enabled=%s utilized=%s (probe rc %d, mask 0x%x -> 0x%x; %d workers, %d fallbacks)",
                             cs.available ? "yes" : "no", cs.enabled ? "yes" : "no", cs.utilized ? "yes" : "no",
                             cs.probe.rc, cs.probe.original, cs.probe.readback, cs.workers, cs.fallbacks);
                    game->addSystem(ln, netMs);
                    if (cs.enabled && !cs.available)
                        game->addSystem(".dbg: cpu warning: setting is on but CapUnlocker was not detected; three-core fallback", netMs);
                    for (int i = 0, n = compat::cpu::threadCount(); i < n; ++i) {
                        compat::cpu::ThreadInfo ti;
                        if (!compat::cpu::threadInfo(i, &ti)) continue;
                        snprintf(ln, sizeof ln, ".dbg: cpu thread %u %s (asked core %d prio 0x%x): original 0x%x requested 0x%x actual 0x%x",
                                 ti.id, ti.cls == compat::cpu::ThreadClass::Pose ? "pose" : "worker", ti.core, ti.prio,
                                 ti.original, ti.requested, ti.actual);
                        game->addSystem(ln, netMs);
                    }
                    const StreamStats& ss = streamerStats();
                    snprintf(ln, sizeof ln, ".dbg: cpu streamer: queue %d (max %d), tiles loading %d, io reads %lu, io read %.0f ms, io cpu %.0f ms",
                             ss.jobsQueued, ss.maxQueued, ss.tilesLoading, (unsigned long)ss.ioReads, ss.ioReadMs, ss.ioCpuMs);
                    game->addSystem(ln, netMs);
                }
                if (game->lightsDbgRequest) {   // lighting phase 4: `.dbg lights [near|markers|radius|off]`
                    game->lightsDbgRequest = false;
                    std::string arg = game->lightsDbg;
                    game->lightsDbg.clear();
                    arg.erase(0, arg.find_first_not_of(' '));
                    arg.erase(arg.find_last_not_of(' ') + 1);
                    for (char& ch : arg) ch = (char)tolower((unsigned char)ch);
                    static const char* kLightType[4] = {"omni", "spot", "direct", "ambient"};
                    char ln[320];
                    if (arg.rfind("char", 0) == 0) {   // phase 5: `.dbg charlight [on|off]`
                        const std::string a = arg.size() > 4 ? arg.substr(4) : std::string();
                        if (a.find("off") != std::string::npos) renderSetCharLight(false);
                        else if (a.find("on") != std::string::npos) renderSetCharLight(true);
                        unsigned units = 0, indoors = 0;
                        float us = 0;
                        renderCharLightStats(&units, &indoors, &us);
                        snprintf(ln, sizeof ln, ".dbg: charlight %s (.dbg charlight on | off): %u units last frame, %u of them lit by a building's floor, %.0f us a frame",
                                 renderCharLightOn() ? "ON" : "OFF", units, indoors, us);
                        game->addSystem(ln, netMs);
                    } else if (arg.empty() || arg == "stats") {
                        const LocalLightStats st = streamerLocalLightStats();
                        snprintf(ln, sizeof ln, ".dbg: lights: %s; %lu total, %lu active; %lu groups, %lu tile refs; LLIT %.1f KB, resident %.1f KB, load peak %.1f KB, tile lists %.1f KB",
                                 streamerLocalLightStatusName(st.status), (unsigned long)st.total, (unsigned long)st.active,
                                 (unsigned long)st.groups, (unsigned long)st.tileRefs, st.serializedBytes / 1024.0, st.residentBytes / 1024.0,
                                 st.peakLoadBytes / 1024.0, st.tileListBytes / 1024.0);
                        game->addSystem(ln, netMs);
                    } else if (arg == "near") {
                        LocalLightView v[3];
                        const size_t n = streamerLocalLightsNear(pl, 200.0f, v, 3);
                        if (!n) game->addSystem(".dbg: lights near: no active local light within 200 yd", netMs);
                        for (size_t i = 0; i < n; ++i) {
                            const uint8_t ty = v[i].control[0];
                            std::string groups;
                            for (uint32_t g = 0; g < v[i].shownGroups; ++g) {
                                char gb[40];
                                snprintf(gb, sizeof gb, "%s%lu_%lu:%lu", g ? ", " : "", (unsigned long)(v[i].groups[g].tileId / 64u),
                                         (unsigned long)(v[i].groups[g].tileId % 64u), (unsigned long)v[i].groups[g].placementIndex);
                                groups += gb;
                            }
                            if (v[i].groupCount > v[i].shownGroups) groups += ", ...";
                            snprintf(ln, sizeof ln, ".dbg: light #%lu %s (type %u, flags %02x %02x %02x) RGB %u,%u,%u a%u, intensity %.2f, attenuation %.1f-%.1f yd, %.1f yd away at %.1f %.1f %.1f, %lu tiles hold it; groups %lu (tile x_y:placement) %s",
                                     (unsigned long)v[i].id, ty < 4 ? kLightType[ty] : "unknown", (unsigned)ty, (unsigned)v[i].control[1],
                                     (unsigned)v[i].control[2], (unsigned)v[i].control[3], (unsigned)v[i].rgba[0], (unsigned)v[i].rgba[1],
                                     (unsigned)v[i].rgba[2], (unsigned)v[i].rgba[3], v[i].intensity, v[i].attStart, v[i].attEnd, v[i].dist,
                                     v[i].pos[0], v[i].pos[1], v[i].pos[2], (unsigned long)v[i].refs, (unsigned long)v[i].groupCount,
                                     groups.empty() ? "none" : groups.c_str());
                            game->addSystem(ln, netMs);
                        }
                    } else if (arg == "furniture") {   // how the renderer lights the placements nearest to us
                        DoodadLightView dv[5];
                        const size_t n = streamerDoodadsNear(pl, 12.0f, dv, 5);
                        if (!n) game->addSystem(".dbg: lights furniture: no placement within 12 yd", netMs);
                        for (size_t i = 0; i < n; ++i) {
                            snprintf(ln, sizeof ln, ".dbg: model %08x %.1f yd %s%s: %s; authored colour %s %u,%u,%u, ambient %u,%u,%u; rule: %s%s; %u parts [%s] (O opaque K cut-out A alpha D additive; lower case = unlit: full brightness)",
                                     (unsigned)dv[i].modelId, dv[i].dist, dv[i].buildingGroup ? "WMO group" : "doodad",
                                     dv[i].batched ? ", batched" : "",
                                     dv[i].bakedColors ? (dv[i].bakedInterior ? "baked interior colours only" : "baked colours, outdoor group") : "no baked colours",
                                     dv[i].hasAuthoredLight ? "yes" : "none", (unsigned)dv[i].authoredLight[0], (unsigned)dv[i].authoredLight[1],
                                     (unsigned)dv[i].authoredLight[2], (unsigned)dv[i].ambientLight[0], (unsigned)dv[i].ambientLight[1], (unsigned)dv[i].ambientLight[2],
                                     dv[i].indoorRule ? "the building's ambient + its own colour" : "the zone's ambient + sun",
                                     dv[i].owner ? ", owned by a building" : "",
                                     (unsigned)dv[i].parts, dv[i].partMap);
                            game->addSystem(ln, netMs);
                        }
                    } else if (arg == "markers" || arg == "radius" || arg == "off") {
                        if (arg == "off") lightDbgMode = 0;
                        else if (arg == "markers") lightDbgMode = lightDbgMode ? 0 : 1;
                        else lightDbgMode = lightDbgMode == 2 ? 1 : 2;
                        if (!lightDbgMode) lightMarkers.clear();
                        game->addSystem(lightDbgMode == 2 ? ".dbg: light markers on, with attenuation rings (bright: end, dim: start)"
                                        : lightDbgMode ? ".dbg: light markers on (active lights within 80 yd of the camera)" : ".dbg: light markers off", netMs);
                    } else {
                        game->addSystem(".dbg: lights [stats] | lights near | lights furniture | lights markers | lights radius | lights off", netMs);
                    }
                }
                if (prof::active()) {
                    float gz = 0;
                    bool hole = false;
                    const bool gok = streamerGroundHeightEx(pl[0], pl[1], &gz, &hole) && !hole;
                    const prof::Steer ps = prof::update(dt, loadingWorld, pl, gok, gz, profMask);
                    if (ps.chat) game->sendChat(0, std::string(".dbg tele ") + ps.chat, "", netMs);
                    if (ps.look && !loadingWorld) {   // on foot, the usual camera and its walls
                        game->dbgFly = game->dbgNoclip = false;
                        charYaw = cam.yaw = ps.heading;
                        cam.pitch = -0.12f;
                        po.dir = 0;
                    }
                    if (ps.fly && !loadingWorld) {
                        game->dbgFly = game->dbgNoclip = true;
                        charYaw = ps.heading;
                        cam.yaw = ps.heading;
                        cam.pitch = -0.12f;
                        po.dir = w3n::MoveFlag::Forward;
                        profSpeed = ps.speed;
                        profZ = ps.z;
                    }
                    if (ps.finished) {
                        game->dbgFly = game->dbgNoclip = false;
                        game->sendChat(0, ".dbg god release", "", netMs);
                        game->addSystem(".dbg: profiler done - the report is in perf_events.txt", netMs);
                    }
                }
                // WoW movement is digital: keys (from the stick by pad.cpp), walk or run. Keys are frozen in the air.
                uint32_t dir = 0;
                if (!airborne) {
                    dir = po.dir;
                    heldDir = dir;
                } else {
                    dir = heldDir;
                }
                if (game->mover.rooted() || (game->selfLocked() && !game->controlGuid()) || uiOut.blockMove || loadingWorld) dir = 0;   // (the server took our character) dead bodies do not walk; nor does anyone under a loading screen
                if (dir) {
                    const w3n::WorldObject* me = game->objects.find(game->selfGuid());
                    if (me && me->standState() != 0 && netMs - standSentMs > 1000) {
                        game->setStandState(0, netMs);
                        standSentMs = netMs;
                    }
                }
                if (dir && !airborne) game->mover.setWalk(po.walk, netMs);
                uint32_t other = game->mover.info().flags & ~(uint32_t)w3n::MoveFlag::MaskMoving;
                float speed = game->mover.speeds.forFlags(dir | other);
                // Readiness is a vertical/data-streaming concern, not a
                // horizontal wall. In particular, unknown OWMO radius and
                // absent adjacent tiles cannot trap a player in place.
                auto collisionCorridor = [&](float x, float y, float nx, float ny) {
                    return std::isfinite(x) && std::isfinite(y) && std::isfinite(nx) && std::isfinite(ny);
                };
                auto reportCollisionHold = [&]() {
                    ++terrainHoldEvents;
                    static uint32_t lastHoldLog = 0;
                    if (netMs - lastHoldLog >= 3000) {
                        lastHoldLog = netMs;
                        perf::event("terrain prevention: collision/vertical constraint at %.2f %.2f %.2f (map %lu)",
                                    pl[0], pl[1], pl[2], (unsigned long)curMap);
                        const auto& integrity = streamerStats();
                        if (integrity.integrityRejected || integrity.integrityReadFailed || integrity.integrityAllocFailed)
                            perf::event("terrain integrity: rejected %lu read failures %lu allocation failures %lu, last tile %lu kind %lu error %lu",
                                        (unsigned long)integrity.integrityRejected,(unsigned long)integrity.integrityReadFailed,
                                        (unsigned long)integrity.integrityAllocFailed,(unsigned long)integrity.integrityLastTile,
                                        (unsigned long)integrity.integrityLastKind,(unsigned long)integrity.integrityLastError);
                        if (integrity.physicsReserveHits || integrity.physicsReserveMisses)
                            perf::event("terrain reserve: %lu / %lu bytes, %lu hits, %lu misses",
                                        (unsigned long)integrity.physicsReserveUsed,(unsigned long)integrity.physicsReserveBytes,
                                        (unsigned long)integrity.physicsReserveHits,(unsigned long)integrity.physicsReserveMisses);
                    }
                };
                // Each correction changes the candidate, not the player. A door or slope
                // can project it onto a different chord; that chord needs a fresh wall
                // sweep. Reject conflicting constraints rather than commit an unchecked
                // axis or alternate path. No extra geometry query on an unchanged path.
                unsigned localClipCauses=0;
                CollisionMoveTrace localWallTrace;
                auto clipLocal = [&](float fx, float fy, float z, float& tx, float& ty, bool slope) {
                    float checkedX = 0, checkedY = 0;
                    bool checked = false, available = false;
                    auto ready = [&]() {
                        if (!checked || tx != checkedX || ty != checkedY) {
                            checked = true; checkedX = tx; checkedY = ty;
                            available = collisionCorridor(fx, fy, tx, ty);
                        }
                        return available;
                    };
                    if (!ready()) { reportCollisionHold(); return false; }
                    const u64 w0 = svcGetSystemTick();
                    auto clip = [&]() {
                        const float wantedX=tx, wantedY=ty;
                        const bool wall = streamerCollideMove(fx, fy, z, &tx, &ty,0,&localWallTrace);
                        wallHit |= wall;
                        if(wall)localClipCauses|=1;
                        // Stair risers and raised cellar thresholds can be
                        // flagged as walls. Try the actual reachable floor
                        // height with a full headroom and wall check before
                        // accepting the ordinary wall projection.
                        if (wall && slope && !airborne) {
                            float stepZ=0;
                            if (floorW(wantedX,wantedY,z,&stepZ) &&
                                terrain_guard::reachableStepUp(z,stepZ,kStepHeight) &&
                                verifiedWalkSupport(wantedX,wantedY,stepZ) &&
                                collisionCorridor(fx,fy,wantedX,wantedY)) {
                                bool clear=true;
                                const float offsets[5][2]={{0,0},{kWalkerRadius,0},{-kWalkerRadius,0},
                                                          {0,kWalkerRadius},{0,-kWalkerRadius}};
                                for (const auto& off:offsets) {
                                    const float a[3]={fx+off[0],fy+off[1],z+kHeadHeight};
                                    const float b[3]={a[0],a[1],stepZ+kHeadHeight};
                                    const float c[3]={wantedX+off[0],wantedY+off[1],stepZ+kHeadHeight};
                                    TerrainSweepHit hit;
                                    if (!streamerCeilingSweep(a,b,&hit) || hit.found ||
                                        !streamerCeilingSweep(b,c,&hit) || hit.found) { clear=false; break; }
                                }
                                float sx=wantedX,sy=wantedY;
                                if (clear) {
                                    streamerCollideMove(fx,fy,stepZ,&sx,&sy,0,&localWallTrace);
                                    if (std::hypot(sx-wantedX,sy-wantedY)<=0.005f) {
                                        tx=wantedX; ty=wantedY;
                                    }
                                }
                            }
                        }
                        if (!ready()) return false;
                        const float wx = tx, wy = ty;
                        if (!doorBoxes.empty()) {
                            const bool door=w3d_block_boxes_move(doorBoxes.data(), (int)doorBoxes.size(), fx, fy, z, &tx, &ty, kWalkerRadius) != 0;
                            wallHit |= door;if(door)localClipCauses|=2;
                        }
                        if (!ready()) return false;
                        if (slope) {
                            const bool blockedSlope=streamerSlopeMove(fx,fy,z,&tx,&ty,airborne?2.4f:-1.0f);
                            wallHit|=blockedSlope;if(blockedSlope)localClipCauses|=4;
                        }
                        if (!ready()) return false;
                        if (wx == tx && wy == ty) return true;
                        // Validate the changed path without adopting another projection,
                        // which would need yet another round of constraint solving.
                        float vx = tx, vy = ty;
                        streamerCollideMove(fx, fy, z, &vx, &vy,0,&localWallTrace);
                        if (!std::isfinite(vx) || !std::isfinite(vy) || std::hypot(vx - tx, vy - ty) > 0.005f) return false;
                        if (!doorBoxes.empty()) {
                            vx = tx; vy = ty;
                            w3d_block_boxes_move(doorBoxes.data(), (int)doorBoxes.size(), fx, fy, z, &vx, &vy, kWalkerRadius);
                            if (!std::isfinite(vx) || !std::isfinite(vy) || std::hypot(vx - tx, vy - ty) > 0.005f) return false;
                        }
                        return true;
                    };
                    const bool ok = clip();
                    wallUs += (float)(ticksToMs(svcGetSystemTick() - w0) * 1000.0);
                    if (!ok) { wallHit = true; reportCollisionHold(); }
                    return ok;
                };
                auto sweptBodyClear=[&](float x,float y,float z,float nx,float ny,float nz) {
                    if(!collisionCorridor(x,y,nx,ny)||!std::isfinite(nz))return false;
                    const float low=std::min(z,nz),extra=std::fabs(nz-z);
                    float tx=nx,ty=ny;
                    streamerCollideMove(x,y,low,&tx,&ty,extra);
                    if(!std::isfinite(tx)||!std::isfinite(ty)||std::hypot(tx-nx,ty-ny)>0.005f)return false;
                    if(!doorBoxes.empty()){
                        tx=nx;ty=ny;
                        w3d_block_boxes_move(doorBoxes.data(),(int)doorBoxes.size(),x,y,low,&tx,&ty,kWalkerRadius,extra);
                        if(!std::isfinite(tx)||!std::isfinite(ty)||std::hypot(tx-nx,ty-ny)>0.005f)return false;
                    }
                    return true;
                };
                if (!ride.guid && !game->dbgFly && loadingWorld) {
                    // Preserve vertical/swim state while the loading screen is open.
                    dir = 0;
                    groundedFor = 0;
                    if (!loadingWorld) {
                        reportCollisionHold();
                        // A permanently unreadable tile must not prevent the existing
                        // explicit, server-authorized home escape.
                        if (g_unstuckHome) {
                            g_unstuckHome = false;
                            if (g_login.offlineWorld()) {
                                if (!g_login.offlineHome()) perf::event("unstuck home: no bind point yet");
                            } else {
                                game->castSpell(8690, netMs);
                            }
                        }
                    }
                } else if (game->mover.swimming() && !ride.guid && !loadingWorld) {
                    // --- swimming (stage 5.26): swim.cpp moves us; the surface, walls and the bottom bound it
                    swim::World sw;
                    sw.floor = [&](float x, float y, float z, float* g) {
                        return collisionCorridor(x, y, x, y) && floorQ(x, y, z, g) && verifiedWalkSupport(x, y, *g);
                    };
                    sw.liquid = [&](float x, float y, float z, float* lv, uint8_t* fl) {
                        LiquidHere lq;
                        if (!streamerLiquidAt(x, y, z, &lq)) return false;
                        *lv = lq.level; *fl = lq.flags;
                        return true;
                    };
                    sw.walls = [&](float fx, float fy, float z, float* tx, float* ty) {
                        const auto step = terrain_guard::chooseStep(fx, fy, *tx, *ty, 8.0f,
                            [&](float& x, float& y) { return clipLocal(fx, fy, z, x, y, false); },
                            [&](float x, float y) { return collisionCorridor(fx, fy, x, y); });
                        *tx = step.x; *ty = step.y;
                        wallHit |= !step.accepted;
                    };
                    swim::Input si;
                    si.dt = dt;
                    memcpy(si.pos, pl, sizeof si.pos);
                    si.yaw = charYaw;
                    si.dir = dir;
                    si.speed = dir ? speed : game->mover.speeds.swim;   // swimming straight up: the swim speed
                    si.camPitch = cam.pitch;
                    si.ascend = po.ascend && !uiOut.blockJump;
                    si.jump = po.jump && !uiOut.blockJump;
                    si.rooted = game->mover.rooted();
                    const swim::State beforeSwim = swimState;
                    swim::Result sr = swim::step(swimState, sw, si);
                    float exitFloor = 0;
                    bool exitBuilding = false;
                    const bool readySwim = collisionCorridor(pl[0], pl[1], sr.pos[0], sr.pos[1]) && std::isfinite(sr.pos[2]);
                    bool diveSupported = true;
                    if (readySwim && !sr.stop && !sr.jumpOut && sr.pos[2] < pl[2]) {
                        // A liquid surface alone cannot prove a bottom. Refuse
                        // downward swimming into an unbounded or unknown column.
                        float bottom=0; bool bottomBuilding=false;
                        diveSupported = supportBelow(sr.pos[0], sr.pos[1], pl[2] + terrain_guard::landingTolerance, &bottom, &bottomBuilding);
                        if (terrain_guard::crossedSupport(pl[2], sr.pos[2], bottom, diveSupported)) {
                            sr.pos[2] = bottom;
                            if (swimState.vz < 0) swimState.vz = 0;
                        }
                    }
                    const bool exitSupported = !sr.stop || (readySwim && supportBelow(sr.pos[0], sr.pos[1],
                        sr.pos[2] + terrain_guard::landingTolerance, &exitFloor, &exitBuilding));
                    if (readySwim && !diveSupported) { sr.pos[2]=pl[2]; swimState.vz=0; }
                    if (!readySwim) {
                        swimState = beforeSwim;
                        dir = 0;
                        wallHit = true;
                        reportCollisionHold();
                        if (g_unstuckHome) {
                            g_unstuckHome = false;
                            if (g_login.offlineWorld()) {
                                if (!g_login.offlineHome()) perf::event("unstuck home: no bind point yet");
                            } else game->castSpell(8690, netMs);
                        }
                    } else if (sr.jumpOut) {   // out of the water with a jump: STOP_SWIM, then JUMP
                        game->mover.stopSwim(netMs);
                        game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                        game->mover.jump(netMs);
                        airborne = jumped = true;
                        fallFromZ = pl[2]; fallRing.clear();
                        plVz = 7.9555473f;
                        heldDir = dir;
                    } else {
                        memcpy(pl, sr.pos, sizeof pl);
                        if (sr.stop) {
                            game->mover.stopSwim(netMs);
                            ground = exitSupported ? exitFloor : pl[2];
                            if (exitSupported && ground < pl[2] - 1.0f) {
                                airborne = true; jumped = false; plVz = 0; fallFromZ = pl[2]; fallRing.clear();
                                game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                                game->mover.fall(netMs);
                            }
                            else pl[2] = ground;
                            swimState = swim::State();
                        } else {
                            game->mover.setSwimPitch(sr.pitch, netMs);
                        }
                    }
                } else if (game->dbgFly && !ride.guid && !loadingWorld) {
                    // .dbg fly / .dbg noclip (offline test mode): the walker flies along the look direction; noclip passes the walls too
                    const float fx = (dir & w3n::MoveFlag::Forward) ? 1.f : (dir & w3n::MoveFlag::Backward) ? -1.f : 0.f;
                    const float sx = (dir & w3n::MoveFlag::StrafeLeft) ? 1.f : (dir & w3n::MoveFlag::StrafeRight) ? -1.f : 0.f;
                    const float cp = fx != 0 && profSpeed <= 0 ? std::clamp(cam.pitch, -1.2f, 1.2f) : 0.0f;
                    if (profSpeed > 0) speed = profSpeed;   // the profiler's tour: its own speed, height by profZ below
                    const float a = charYaw + atan2f(sx, fx);
                    const float h = dir ? speed * dt * (fx != 0 ? cosf(cp) : 1.0f) : 0.0f;
                    float nx = pl[0] + cosf(a) * h, ny = pl[1] + sinf(a) * h;
                    if (!game->dbgNoclip) wallHit |= streamerCollideMove(pl[0], pl[1], pl[2], &nx, &ny);
                    pl[0] = nx; pl[1] = ny;
                    pl[2] += (fx != 0 ? speed * sinf(cp) * fx * dt : 0.0f) + ((po.jump || po.ascend) && !uiOut.blockJump ? speed * dt : 0.0f);
                    if (profSpeed > 0) pl[2] += (profZ - pl[2]) * std::min(1.0f, 4.0f * dt);
                    airborne = jumped = false; plVz = 0;
                } else {
                const float frameFeet[3]={pl[0],pl[1],pl[2]};
                const bool wasAirborneAtStep=airborne;
                if (dir) {
                    float fx = (dir & w3n::MoveFlag::Forward) ? 1.f : (dir & w3n::MoveFlag::Backward) ? -1.f : 0.f;
                    float sx = (dir & w3n::MoveFlag::StrafeLeft) ? 1.f : (dir & w3n::MoveFlag::StrafeRight) ? -1.f : 0.f;
                    float a = charYaw + atan2f(sx, fx);
                    float nx = pl[0] + cosf(a) * speed * dt, ny = pl[1] + sinf(a) * speed * dt;
                    const float attemptedX = nx, attemptedY = ny;
                    bool acceptedStep = false;
                    if (ride.guid && airborne) {
                        // Stage 1 (#170): airborne off the deck, XY is wall-clipped
                        // only; the vertical support/sweep decides the landing.
                        const auto step = terrain_guard::chooseWallStep(pl[0], pl[1], nx, ny,
                            [&](float& x, float& y) {
                                wallHit |= streamerCollideMove(pl[0],pl[1],pl[2],&x,&y);
                                if (!doorBoxes.empty()) wallHit |= w3d_block_boxes_move(doorBoxes.data(),(int)doorBoxes.size(),pl[0],pl[1],pl[2],&x,&y,kWalkerRadius)!=0;
                                return true;
                            });
                        nx = step.x; ny = step.y; acceptedStep = step.accepted;
                    } else if (ride.guid) {
                        // Ship motion is server-authoritative. Local walking clips walls
                        // and confirms endpoint deck or stationary support.
                        auto acceptRide=[&](float x,float y){
                            // Require actual destination ownership, not a
                            // continuous strip of support between deck and station.
                            float g=0;
                            if(!floorW(x,y,pl[2],&g)||!std::isfinite(g))return false;
                            const auto* pose=game->objects.transportPose(ride.guid);
                            const auto* go=game->objects.find(ride.guid);
                            if (!(pose && transportDeckContact(*game,go,*pose,x,y,g,false))) {
                                float station=0;
                                if (!streamerStationarySupport(x,y,pl[2],&station) ||
                                    std::fabs(station-g)>0.1f) return false;
                            }
                            ground=g;return true;
                        };
                        const auto step=terrain_guard::chooseStep(pl[0],pl[1],nx,ny,terrain_guard::maxWalkStep,
                            [&](float& x,float& y){
                                wallHit|=streamerCollideMove(pl[0],pl[1],pl[2],&x,&y);
                                if(!doorBoxes.empty())wallHit|=w3d_block_boxes_move(doorBoxes.data(),(int)doorBoxes.size(),pl[0],pl[1],pl[2],&x,&y,kWalkerRadius)!=0;
                                return true;
                            },acceptRide);
                        nx=step.x;ny=step.y;acceptedStep=step.accepted;
                        if(!acceptedStep){++rejectedWalkFrames;wallHit=true;}
                    } else {
                        unsigned rejectedReasons=0;
                        // No support, gap, readiness or speculative body
                        // corridor query may veto a wall-clipped XY step.
                        // Floor selection and descent occur AFTER committing it.
                        const auto step = terrain_guard::chooseWallStep(pl[0], pl[1], nx, ny,
                            [&](float& x, float& y) {
                                const float wantedX=x,wantedY=y;
                                if(!clipLocal(pl[0],pl[1],pl[2],x,y,true)){rejectedReasons|=32;return false;}
                                if(std::hypot(x-pl[0],y-pl[1])<0.005f &&
                                   std::hypot(wantedX-pl[0],wantedY-pl[1])>=0.005f) {
                                    rejectedReasons|=64;return false;
                                }
                                return true;
                            });
                        nx = step.x; ny = step.y; acceptedStep = step.accepted;
                        if (!acceptedStep) {
                            ++rejectedWalkFrames;
                            wallHit = true;
                        }
                        // A valid tangent/axis step can still mask a blocked
                        // requested direction. Record it even when accepted.
                        if (terrain_guard::constrainedStep(attemptedX,attemptedY,step) || localWallTrace.exhausted) {
                            static uint32_t lastLiftLog = 0;
                            if (netMs - lastLiftLog > 1000) {
                                lastLiftLog = netMs;
                                perf::event("collision constrained map %lu at %.3f %.3f %.3f toward %.3f %.3f accepted=%d corrected %.3f %.3f: readiness=%d body=%d floor=%d query=%d gap=%d clip=%d noProgress=%d wall=%d door=%d slope=%d static=%d object=%d candidates=%u expanded=%d exhausted=%d",
                                    (unsigned long)curMap,pl[0],pl[1],pl[2],attemptedX,attemptedY,acceptedStep,nx,ny,
                                    !!(rejectedReasons&1),!!(rejectedReasons&2),!!(rejectedReasons&4),
                                    !!(rejectedReasons&8),!!(rejectedReasons&16),!!(rejectedReasons&32),!!(rejectedReasons&64),
                                    !!(localClipCauses&1),!!(localClipCauses&2),!!(localClipCauses&4),
                                    localWallTrace.staticHit,localWallTrace.objectHit,localWallTrace.candidates,
                                    localWallTrace.expanded,localWallTrace.exhausted);
                            }
                        }
                    }
                    // Tram entrance diagnostics: distinguish a blocked approach from missing trigger data.
                    if (wallHit && (curMap == 0 || curMap == 369)) {
                        static uint32_t lastTramProbe = 0;
                        if (netMs - lastTramProbe >= 3000) {
                            for (const auto& trigger : game->areaTriggers.all()) {
                                if (trigger.map != curMap || (trigger.id != 2173 && trigger.id != 2175 &&
                                    trigger.id != 2166 && trigger.id != 2171)) continue;
                                const float dx = trigger.x - pl[0], dy = trigger.y - pl[1], dz = trigger.z - pl[2];
                                if (dx*dx + dy*dy + dz*dz > 900.0f) continue;
                                const float attempted[3] = {attemptedX, attemptedY, pl[2]};
                                const float corrected[3] = {nx, ny, pl[2]};
                                perf::event("tram trigger %u map %u center %.2f %.2f %.2f radius %.2f box %.2f %.2f %.2f yaw %.2f; feet %.2f %.2f %.2f attempted %.2f %.2f corrected %.2f %.2f inside %d/%d/%d",
                                    (unsigned)trigger.id, (unsigned)curMap, trigger.x, trigger.y, trigger.z, trigger.radius,
                                    trigger.length, trigger.width, trigger.height, trigger.yaw, pl[0], pl[1], pl[2],
                                    attemptedX, attemptedY, nx, ny, (int)w3n::AreaTriggerTable::inside(trigger, pl),
                                    (int)w3n::AreaTriggerTable::inside(trigger, attempted), (int)w3n::AreaTriggerTable::inside(trigger, corrected));
                                lastTramProbe = netMs;
                            }
                        }
                    }
                    // The tram portal is a transfer volume, not a walkable continuation of the WMO.
                    // In singleplayer only, allow an attempted step into that exact volume to
                    // reach the trigger even if the portal's collision mesh rejects the step.
                    bool tramPortalStep = false;
                    if (g_login.offlineWorld() && !ride.guid && !loadingWorld &&
                        portal.phase() == PortalFx::Phase::Idle && (curMap == 0 || curMap == 369)) {
                        const float attempted[3] = {attemptedX, attemptedY, pl[2]};
                        for (const auto& trigger : game->areaTriggers.all()) {
                            if (trigger.map != curMap || (trigger.id != 2173 && trigger.id != 2175 &&
                                trigger.id != 2166 && trigger.id != 2171)) continue;
                            if (std::hypot(attemptedX - pl[0], attemptedY - pl[1]) <= 8.0f &&
                                !w3n::AreaTriggerTable::inside(trigger, pl) &&
                                w3n::AreaTriggerTable::inside(trigger, attempted)) {
                                nx = attemptedX; ny = attemptedY;
                                tramPortalStep = true;
                                break;
                            }
                        }
                    }
                    // The committed XY path has already been clipped against actual geometry.
                    const bool readyStep = ride.guid || collisionCorridor(pl[0], pl[1], nx, ny);
                    if (readyStep && (tramPortalStep || acceptedStep)) {
                        pl[0] = nx; pl[1] = ny;
                    }
                    else {
                        if (!readyStep) { wallHit = true; reportCollisionHold(); }
                        tramPortalStep = false;
                        if (!airborne || !readyStep) dir = 0;
                    }
                    if (tramPortalStep) {
                        // Evaluate at the accepted portal position before floor snapping or falling.
                        game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                        game->checkAreaTriggers(pl, netMs);
                    }
                }
                // Ground = terrain or a building floor within a step of the feet (stairs, upper floors).
                bool haveGround = floorW(pl[0], pl[1], pl[2], &ground, &onFloor);
                if (!ride.guid && !airborne && haveGround)
                    haveGround = ground <= pl[2] + kStepHeight + 1.0f &&
                        verifiedWalkSupport(pl[0], pl[1], ground);
                if (ride.guid && !airborne && haveGround && rideEstablished) {
                    const auto* pose=game->objects.transportPose(ride.guid);
                    const auto* go=game->objects.find(ride.guid);
                    float station=0;
                    if (pose && !transportDeckContact(*game,go,*pose,pl[0],pl[1],ground,false) &&
                        streamerStationarySupport(pl[0],pl[1],pl[2],&station) &&
                        std::fabs(station-ground)<=0.1f) {
                        pl[2]=ground=station;
                        detachRide();
                    }
                }
                {   // 6.19b: what the feet stand on, every 3 s in the perf log (the sinking-into-the-ground reports)
                    static uint32_t lastGroundLog = 0;
                    if (!ride.guid && !loadingWorld && netMs - lastGroundLog > 3000) {
                        lastGroundLog = netMs;
                        float tz = 0; bool th = false;
                        const bool haveT = streamerGroundHeightEx(pl[0], pl[1], &tz, &th);
                        perf::event("feet z %.2f at %.1f %.1f: ground used %.2f (%s), terrain(GRND) %s%.2f%s, airborne %d",
                                    pl[2], pl[0], pl[1], ground, onFloor ? "floor" : "terrain", haveT ? "" : "none ", haveT ? tz : 0.0f,
                                    th ? " HOLE" : "", (int)airborne);
                        float fz[8]; uint16_t ff[8];
                        const int nf = streamerFloorsAt(pl[0], pl[1], 8, fz, ff);
                        if (nf) {
                            char fb[200]; int o = 0;
                            for (int i = 0; i < nf && o < 170; ++i) o += snprintf(fb + o, sizeof fb - o, " %.2f%s", fz[i], (ff[i] & W3D_COLL_M2) ? "(doodad)" : "(building)");
                            perf::event("  floor triangles here:%s", fb);
                        }
                        // 6.20b: the other things that can carry the feet or stop them: platforms among the objects (static
                        // decks) and closed doors, with the objects within 6 yd (the "hanging in the air" reports)
                        for (const StaticDeck& sd : staticDecksNear) {
                            float dz;
                            if (w3n::staticDeckAt(*sd.deck, sd.pos, sd.yaw, sd.scale, pl[0], pl[1], &dz))
                                perf::event("  object platform here: z %.2f (object at %.1f %.1f %.1f)", dz, sd.pos[0], sd.pos[1], sd.pos[2]);
                        }
                        if (!doorBoxes.empty()) perf::event("  closed doors near: %d", (int)doorBoxes.size());
                        for (auto& [guid, o] : game->objects.all()) {   // 6.44c: the creatures within 15 yd and what they play (T-poses)
                            if (o.type != w3n::ObjType::Unit || !o.hasPos) continue;
                            const float ddx = o.mv.x - pl[0], ddy = o.mv.y - pl[1];
                            if (ddx * ddx + ddy * ddy > 225.0f) continue;
                            char ub[200];
                            if (creatureView.describeUnit(guid, ub, sizeof ub))
                                perf::event("  unit near: entry %u at %.1f %.1f %.1f, %s", (unsigned)o.entry(), o.mv.x, o.mv.y, o.mv.z, ub);
                        }
                        for (auto& [guid, o] : game->objects.all()) {
                            if (o.type != w3n::ObjType::GameObject || !o.hasPos) continue;
                            const float ddx = o.mv.x - pl[0], ddy = o.mv.y - pl[1];
                            if (ddx * ddx + ddy * ddy > 36.0f) continue;
                            perf::event("  object near: entry %u display %u type %u state %u at %.1f %.1f %.1f%s", (unsigned)o.entry(), (unsigned)o.displayId(),
                                        (unsigned)o.goType(), (unsigned)o.goState(), o.mv.x, o.mv.y, o.mv.z,
                                        game->objects.transports.staticDeck(o.displayId()) ? " (platform)" : "");
                        }
                    }
                }
                {   // 6.16: standing on nothing with a surface far above (a cave or a city in a mountain whose floor is missing):
                    // the height is kept; say so once per episode in the perf log, with what the streamer had there
                    float gz2;
                    bool heldNow = false;
                    if (!ride.guid) streamerFloorHeight(pl[0], pl[1], pl[2], &gz2, nullptr, &heldNow);
                    if (heldNow && !floorHeldLogged)
                        perf::event("no floor under the feet at %.1f %.1f %.1f (map %lu), a surface far above: height kept; tile %s, "
                                    "collision %s, COLL failed so far %lu",
                                    pl[0], pl[1], pl[2], (unsigned long)curMap, streamerTileReadyAt(pl[0], pl[1]) ? "ready" : "not ready",
                                    streamerCollisionReadyAt(pl[0], pl[1]) ? "ready" : "not ready", (unsigned long)streamerStats().collFailed);
                    floorHeldLogged = heldNow;
                }
                if (loadingWorld) { haveGround = false; airborne = false; plVz = 0; }   // frozen until the ground is there
                if (po.jump && !uiOut.blockJump && !airborne && (ride.guid || haveGround) && !game->mover.rooted() && !loadingWorld) {
                    if (ride.guid) if (const auto* pose=game->objects.transportPose(ride.guid)) {
                        float l[3],lo;
                        w3n::worldToTransport(*pose,pl[0],pl[1],pl[2],charYaw,l,&lo);
                        game->mover.setTransportOffset(l[0],l[1],l[2],lo);
                    }
                    game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                    game->mover.jump(netMs);
                    airborne = jumped = true;
                    fallFromZ = pl[2]; fallRing.clear();
                    plVz = 7.9555473f;
                }
                // 6.22: the ground under the feet may drop away for a frame or two while climbing - the seam between two stair
                // treads or a building's floor and the terrain, a slope's triangles at a tile edge - and the walker "fell" for
                // that moment: the jump / fall animation flashed on stairs and slopes (and a fall packet went to the server).
                // A real ledge stays a ledge: the drop must last LEDGE_HOLD seconds (the height is kept meanwhile, the walker
                // keeps moving over it) before the fall starts. A flicker that ends sooner is noted in the perf log.
                static float ledgeT = 0, ledgeDrop = 0;
                const bool dropNow = !airborne && haveGround && ground < pl[2] - 1.0f;
                bool holdLedge = false;
                if (dropNow) {
                    ledgeT += dt;
                    ledgeDrop = std::max(ledgeDrop, pl[2] - ground);
                    holdLedge = ledgeT < 0.12f;
                } else {
                    if (ledgeT > 0 && ledgeT < 0.12f)
                        perf::event("ledge flicker ignored: the ground dropped up to %.1f yd for %.0f ms at %.1f %.1f %.1f", ledgeDrop,
                                    ledgeT * 1000.0f, pl[0], pl[1], pl[2]);
                    ledgeT = 0;
                    ledgeDrop = 0;
                }
                if (dropNow && !holdLedge) {   // walked off a ledge: fall
                    ledgeT = 0;
                    ledgeDrop = 0;
                    airborne = true;
                    jumped = false;
                    plVz = 0;
                    if (!ride.guid && !loadingWorld) {   // 6.18d: the server learns of the fall (fall damage is its business)
                        game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                        game->mover.fall(netMs);
                    }
                    fallFromZ = pl[2]; fallRing.clear();
                    perf::event("fall: off a ledge at z %.1f (ground below %.1f), sent=%d", pl[2], ground, (int)game->mover.airborne());
                }
                // Into the water (stage 5.26): feet deeper than W3D_SWIM_DEPTH under a surface - walking down a lake's
                // bed, or falling / jumping in (the fall ends with START_SWIM: no landing, no fall damage).
                LiquidHere lq;
                auto deepWater = [&]() {
                    return !ride.guid && !loadingWorld && !waterWalker && !game->mover.rooted() &&
                           streamerLiquidAt(pl[0], pl[1], pl[2], &lq) && swim::deepEnough(lq.level, pl[2]);
                };
                fall_diag::Frame fallFrame;
                fallFrame.ms = netMs; fallFrame.x = frameFeet[0]; fallFrame.y = frameFeet[1]; fallFrame.z = frameFeet[2];
                fallFrame.dir = dir; fallFrame.speed = speed; fallFrame.vz = plVz;
                if (ride.guid) fallFrame.bypass |= fall_diag::kRide;
                if (airborne && !streamerCollisionReadyAt(pl[0], pl[1]) && !haveGround) {
                    fallFrame.held = true; fallFrame.reject |= fall_diag::kIncomplete;
                    fallFrame.endZ = pl[2]; fallRing.push(fallFrame);
                    plVz = 0;   // stage 5.28: the data under us is not loaded (yet): hang here instead of dropping through the world
                } else if (airborne) {
                    const float oldVz = plVz;
                    plVz = terrain_guard::applyGravity(plVz, dt);   // Classic gravity + terminal velocity
                    const float oldZ = pl[2];
                    bool landed = false, heldVertical = false;
                    if (plVz < 0) {
                        // Stage 1 (#170): a rider who lost deck contact falls
                        // through the same support/sweep path as everyone else.
                        // Select the highest actual floor below the *start* of the
                        // descent, not a step-up surface above the feet. Clamp before
                        // any packet can observe a position past the first crossing.
                        haveGround = supportBelow(pl[0], pl[1], oldZ + terrain_guard::landingTolerance, &ground, &onFloor);
                        fallFrame.supportFound = haveGround; fallFrame.supportZ = ground; fallFrame.supportBuilding = onFloor;
                        LiquidHere landingLiquid{};
                        const bool canEnterWater = !waterWalker && !game->mover.rooted() && !ride.guid &&
                            streamerLiquidAt(pl[0], pl[1], oldZ, &landingLiquid) &&
                            terrain_guard::liquidReachableBeforeFloor(oldZ, oldZ + plVz * dt,
                                landingLiquid.level, W3D_SWIM_DEPTH, haveGround, ground);
                        if (canEnterWater) fallFrame.bypass |= fall_diag::kLiquid;
                        // A ready tile can still contain a geometric void. Do
                        // not integrate an unproven column or accumulate velocity
                        // while held. A verified adjacent step or home can exit.
                        const auto descent = terrain_guard::resolveDescent(oldZ, oldVz, plVz, dt, ground, haveGround, canEnterWater);
                        pl[2] = descent.z;
                        plVz = descent.velocity;
                        landed = descent.landed;
                        heldVertical = descent.held;
                        // Sweep the footprint on the first falling frame too.
                        // The centre may already be outside a building floor
                        // while the edge of the feet still overlaps it.
                        if(plVz < 0) {
                            const float end[3]={pl[0],pl[1],oldZ+plVz*dt};
                            TerrainSweepHit hit;
                            const bool sweepComplete = streamerWalkerFloorSweep(frameFeet,end,&hit);
                            fallFrame.sweepFound = hit.found; fallFrame.sweepZ = hit.z; fallFrame.considered = hit.considered;
                            if (!hit.considered && !hit.filtered) fallFrame.reject |= fall_diag::kNeverConsidered;
                            if (hit.filtered && !hit.considered) fallFrame.reject |= fall_diag::kFiltered;
                            if (hit.noSpan) fallFrame.reject |= fall_diag::kNoSpan;
                            if (hit.underside) fallFrame.reject |= fall_diag::kUnderside;
                            if (hit.noCrossing) fallFrame.reject |= fall_diag::kNoCrossing;
                            if (hit.lostArbitration) fallFrame.reject |= fall_diag::kLostArbitration;
                            if (!sweepComplete) fallFrame.reject |= fall_diag::kIncomplete;
                            if(!sweepComplete) {
                                pl[2]=frameFeet[2];
                                plVz=0;heldVertical=true;landed=false;
                            } else if(hit.found) {
                                // An actual earlier triangle beats the endpoint
                                // column. Rectangular/legacy support is still
                                // handled by the existing vertical crossing.
                                const float endpointT=landed?(oldZ-ground)/(oldZ-end[2]):1.0f;
                                if(!landed||hit.t<=endpointT+0.0001f) {
                                    const float cx=frameFeet[0]+(end[0]-frameFeet[0])*hit.t;
                                    const float cy=frameFeet[1]+(end[1]-frameFeet[1])*hit.t;
                                    const float cz=frameFeet[2]+(end[2]-frameFeet[2])*hit.t;
                                    // A translating floor carries the remaining
                                    // frame. That extra path still needs collision
                                    // permission, not an unchecked relocation.
                                    const bool carried=std::hypot(hit.x-cx,hit.y-cy)>0.005f||std::fabs(hit.z-cz)>0.005f;
                                    if(carried&&!sweptBodyClear(cx,cy,cz,hit.x,hit.y,hit.z)){
                                        pl[2]=frameFeet[2];plVz=0;heldVertical=true;landed=false;
                                    }else{
                                        pl[0]=hit.x;pl[1]=hit.y;
                                        pl[2]=ground=hit.z;onFloor=hit.building;
                                        landed=true;heldVertical=false;
                                    }
                                }
                            }
                        }
                        if (heldVertical) { ++verticalHoldFrames; reportCollisionHold(); }
                    } else {
                        // A rising player also has a body footprint, not just one
                        // point at its centre. Use the lowest verified ceiling.
                        float ceilZ = 0;
                        bool haveCeil = false;
                        if (plVz > 0 && !ride.guid) {
                            constexpr float r = kWalkerRadius * 0.75f;
                            const float offsets[5][2]={{0,0},{r,0},{-r,0},{0,r},{0,-r}};
                            for (const auto& off : offsets) {
                                float c;
                                if (streamerCeilingAbove(pl[0]+off[0], pl[1]+off[1], oldZ+kCeilingFrom, &c) &&
                                    std::isfinite(c) && (!haveCeil || c < ceilZ)) { ceilZ=c; haveCeil=true; }
                            }
                        }
                        int hitCeil = 0;
                        pl[2] = w3d_rise_under_ceiling(oldZ, plVz * dt, kHeadHeight, haveCeil, ceilZ, &hitCeil);
                        if(wasAirborneAtStep&&!ride.guid&&plVz>0&&(frameFeet[0]!=pl[0]||frameFeet[1]!=pl[1]||streamerMovingCollision())){
                            TerrainSweepHit first;bool complete=true;
                            constexpr float r=kWalkerRadius*0.75f;
                            const float offsets[5][2]={{0,0},{r,0},{-r,0},{0,r},{0,-r}};
                            for(const auto& off:offsets){
                                const float from[3]={frameFeet[0]+off[0],frameFeet[1]+off[1],oldZ+kHeadHeight};
                                const float to[3]={pl[0]+off[0],pl[1]+off[1],oldZ+plVz*dt+kHeadHeight};
                                TerrainSweepHit h;
                                if(!streamerCeilingSweep(from,to,&h)){complete=false;break;}
                                if(h.found&&(!first.found||h.t<first.t))first=h;
                            }
                            if(!complete){
                                pl[2]=frameFeet[2];plVz=0;heldVertical=true;
                            }else if(first.found){
                                pl[0]=frameFeet[0]+(pl[0]-frameFeet[0])*first.t;
                                pl[1]=frameFeet[1]+(pl[1]-frameFeet[1])*first.t;
                                pl[2]=std::min(pl[2],std::max(oldZ,first.z-kHeadHeight));
                                hitCeil=1;
                            }
                        }
                        if (hitCeil&&!heldVertical) plVz = 0;
                        // Server transport movement retains its existing deck rules.
                        landed = ride.guid && haveGround && plVz < 0 && pl[2] <= ground;
                        if (landed) pl[2] = ground;
                        // A slope can climb faster than the jump: the feet then come down on it while still rising.
                        float slopeLand[3]; bool slopeBuilding = false, slopeComplete = true;
                        if (!ride.guid && !heldVertical && streamerRisingFloor(frameFeet, pl, slopeLand, &slopeBuilding, &slopeComplete)) {
                            memcpy(pl, slopeLand, sizeof slopeLand);
                            ground = pl[2]; onFloor = slopeBuilding;
                            plVz = 0;
                            landed = true;
                        } else if (!ride.guid && !heldVertical && !slopeComplete) {
                            // The slope sweep could not be finished (a tile seam's collision still loading,
                            // a dense city's work budget): not proof of clear air. Hold the whole step, as
                            // an unfinished ceiling/fall sweep holds the height, instead of entering a
                            // slope blind and dropping through it on the way down.
                            memcpy(pl, frameFeet, sizeof frameFeet);
                            plVz = 0;
                            heldVertical = true;
                        }
                    }
                    if (!heldVertical && plVz < 0 && !ride.guid && game->mover.airborne()) {   // 6.19b: falling: FALLINGFAR for the server's fall damage
                        game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                        game->mover.descend(netMs);
                    }
                    if (deepWater()) {
                        fallFrame.bypass |= fall_diag::kLiquid;
                        swimState = swim::State();
                        swimState.vz = std::max(plVz * 0.5f, -12.0f);   // the plunge carries on a little
                        swimState.surfacing = true;
                        game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                        game->mover.startSwim(netMs);
                        soundWorld.splash(pl, -plVz, netMs, soundReqs);
                        airborne = jumped = false;
                        plVz = 0;
                    } else if (landed) {
                        pl[2] = ground;
                        airborne = false;
                        const bool sendLand = jumped || game->mover.airborne();
                        if (sendLand) {
                            if (ride.guid) if (const auto* pose=game->objects.transportPose(ride.guid)) {
                                float l[3],lo;
                                w3n::worldToTransport(*pose,pl[0],pl[1],pl[2],charYaw,l,&lo);
                                game->mover.setTransportOffset(l[0],l[1],l[2],lo);
                            }
                            game->mover.setPosition(pl[0],pl[1],pl[2],charYaw);
                            game->mover.land(ground,netMs);
                        }   // (6.18d: a fall off a ledge too)
                        if (sendLand && fallFromZ - ground > 8.0f)
                            perf::event("land: fell %.1f yd (z %.1f -> %.1f), FALL_LAND sent", fallFromZ - ground, fallFromZ, ground);
                        {   // WoWVita stage 0 (#170): where a fall ended, what floors were there, and the
                            // airborne trajectory that got here - one repro must distinguish drift-under
                            // a floor from sweep rejection from a bypass state.
                            float fz2[8]; uint16_t ff2[8];
                            const int nf2 = streamerFloorsAt(pl[0], pl[1], 8, fz2, ff2);
                            float floorAbove = NAN;
                            for (int i = 0; i < nf2; ++i)
                                if (fz2[i] > ground + 1.0f && (!std::isfinite(floorAbove) || fz2[i] < floorAbove)) floorAbove = fz2[i];
                            if (fallFromZ - ground > 8.0f || std::isfinite(floorAbove)) {
                                char fb2[200]; int o2 = 0;
                                for (int i = 0; i < nf2 && o2 < 170; ++i) o2 += snprintf(fb2 + o2, sizeof fb2 - o2, " %.1f%s", fz2[i], (ff2[i] & W3D_COLL_M2) ? "(doodad)" : "(building)");
                                perf::event("land: ended on %s at %.1f %.1f z %.2f, collision %s, floors here:%s", onFloor ? "a floor" : "the terrain",
                                            pl[0], pl[1], ground, streamerCollisionReadyAt(pl[0], pl[1]) ? "ready" : "not ready", nf2 ? fb2 : " none");
                                fallFrame.endZ = pl[2]; fallFrame.landed = true;
                                fallRing.push(fallFrame);
                                perf::event("land: trajectory verdict %s (%u frames, floor above %.2f)",
                                            fall_diag::verdictName(fall_diag::classify(fallRing, ground, floorAbove)),
                                            (unsigned)fallRing.size(), floorAbove);
                                for (std::size_t i = 0; i < fallRing.size(); ++i) {
                                    char line[320];
                                    fall_diag::formatFrame(fallRing.at(i), line, sizeof line);
                                    perf::event("%s", line);
                                }
                                fallRing.clear();
                            } else fallRing.clear();
                        }
                        jumped = false;
                    }
                    fallFrame.endZ = pl[2]; fallFrame.held = heldVertical; fallFrame.landed = landed;
                    if (!landed) fallRing.push(fallFrame);   // landed frames were pushed (and dumped) above
                } else if (haveGround && !holdLedge) {
                    pl[2] = ground;
                    if (deepWater()) {   // waded in deep enough: float up to the surface
                        swimState = swim::State();
                        swimState.surfacing = true;
                        game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                        game->mover.startSwim(netMs);
                        soundWorld.splash(pl, 2.0f, netMs, soundReqs);
                    }
                }
                // 6.14: standing on solid ground for a moment makes a safe place; a fall into nothing (no terrain, no floor, no
                // object under us, 80 yards below the safe place) puts the character back there instead of dropping for ever.
                if (!airborne && haveGround && !holdLedge && !ride.guid && !loadingWorld) {
                    groundedFor += dt;
                    if (groundedFor >= 0.4f) {
                        // Verify the recovery point at a bounded cadence, not every frame.
                        float verifiedSafe = 0;
                        bool verifiedBuilding = false;
                        if (supportBelow(pl[0], pl[1], pl[2] + terrain_guard::landingTolerance, &verifiedSafe, &verifiedBuilding) &&
                            std::fabs(verifiedSafe - pl[2]) <= 0.1f) {
                            memcpy(safePos, pl, sizeof safePos); safeValid = true;
                        }
                        groundedFor = 0;
                    }
                } else {
                    groundedFor = 0;
                }
                if (g_unstuckHome) {   // WoWVita: /unstuck home - the hearthstone regardless of its timer
                    g_unstuckHome = false;
                    if (!loadingWorld) {
                        if (g_login.offlineWorld()) {
                            if (!g_login.offlineHome()) perf::event("unstuck home: no bind point yet");
                            else perf::event("unstuck home: bind point (offline, cooldown ignored)");
                        } else if (game) {
                            // online the server keeps the cooldown and the bind point: the hearthstone's own cast, its answer shows
                            game->castSpell(8690, netMs);
                            perf::event("unstuck home: hearthstone cast (online; the server decides the cooldown)");
                        }
                    }
                }
                if (g_unstuckRequest) {   // WoWVita: the Setup's Unstuck - the last solid ground, else 15 yards up from here
                    g_unstuckRequest = false;
                    if (!ride.guid && !loadingWorld) {
                        // 1. the highest walkable surface at this spot (terrain or a floor), 1.5 yd (5 ft) above it
                        float fz[8];
                        uint16_t ff[8];
                        const int nf = streamerFloorsAt(pl[0], pl[1], 8, fz, ff);
                        float top = 0;
                        bool haveTop = false;
                        for (int i = 0; i < nf; ++i)
                            if (!haveTop || fz[i] > top) { top = fz[i]; haveTop = true; }
                        float tz = 0;
                        bool th = false;
                        if (streamerGroundHeightEx(pl[0], pl[1], &tz, &th) && (!haveTop || tz > top)) { top = tz; haveTop = true; }
                        if (haveTop) {
                            pl[2] = top + 1.5f;
                            perf::event("unstuck: lifted to %.1f %.1f %.1f (5 ft above the highest surface %.1f)", pl[0], pl[1], pl[2], top);
                        } else {
                            // 2. nothing there at all: the safe place of the fall rescue, else the hearthstone (online), else 15 yd up
                            if (safeValid) { memcpy(pl, safePos, sizeof pl); pl[2] += 0.1f; }
                            else pl[2] += 15.0f;
                            perf::event("unstuck: no surface here - moved to %.1f %.1f %.1f", pl[0], pl[1], pl[2]);
                        }
                        airborne = jumped = false;
                        plVz = 0;
                        heldDir = 0;
                        eyeValid = false;
                        groundedFor = 0;
                    }
                }
                // (an instance map has a stand-in terrain 300 yards below its building: landing on that is no landing either)
                if (airborne && (!haveGround || (!onFloor && streamerGroundIsStandIn(pl[0], pl[1]))) && !ride.guid && !loadingWorld &&
                    safeValid && pl[2] < safePos[2] - 80.0f) {
                    ++fallRescues;
                    perf::event("fall rescue #%lu: feet at %.1f %.1f %.1f, nothing solid under them 80+ yards below the last safe place (%.1f %.1f %.1f)",
                                (unsigned long)fallRescues, pl[0], pl[1], pl[2], safePos[0], safePos[1], safePos[2]);
                    memcpy(pl, safePos, sizeof pl);
                    pl[2] += 0.1f;
                    airborne = jumped = false;
                    plVz = 0;
                    heldDir = 0;
                    eyeValid = false;
                    groundedFor = 0;
                    game->mover.reset(pl[0], pl[1], pl[2], charYaw, netMs);
                }
                }   // not swimming
                // Which ship are we on? (standing on a deck, or still in the air above the one we were on)
                if (!pendingTransport.active && (ride.guid || !destinationPending)) {   // do not reboard from provisional arrival geometry
                    uint64_t on = 0;
                    const w3n::TransportPose* onPose = nullptr;
                    // Retain the current carriage only if the very same floor
                    // that supports the feet belongs to it. Do not use a larger
                    // rectangle or a different floor layer to infer ownership.
                    if (ride.guid) {
                        const auto* pose=game->objects.transportPose(ride.guid);
                        const auto* go=game->objects.find(ride.guid);
                        if (pose && transportDeckContact(*game,go,*pose,pl[0],pl[1],pl[2],airborne)) {
                            on=ride.guid; onPose=pose;
                        } else {
                            float station=0;
                            const bool supported=!airborne && streamerStationarySupport(pl[0],pl[1],pl[2],&station);
                            const auto action=terrain_guard::selectRideSupport(pose && pose->valid && go && !go->predicted,
                                pendingTransport.active,rideEstablished,false,supported,airborne);
                            if (action==terrain_guard::RideSupport::Station) {
                                pl[2]=station;
                                detachRide();
                            } else if (pose) {
                                // Preserve the last proven offset, not an
                                // unsupported newly sampled position.
                                w3n::transportToWorld(*pose,ride.lx,ride.ly,ride.lz,ride.lo,pl,nullptr);
                                on=ride.guid; onPose=pose;
                            } else {
                                on=ride.guid;
                            }
                        }
                    }
                    if (!ride.guid && !airborne && !loadingWorld) {
                        for (auto& [guid, pose] : game->objects.transportPoses()) {
                            const auto* go=game->objects.find(guid);
                            if (!go || go->predicted || !pose.valid ||
                                (go->isPathTransport() && pose.map!=game->mapId())) continue;
                            if (!transportDeckContact(*game,go,pose,pl[0],pl[1],pl[2],false)) continue;
                            float station=0;
                            if (streamerStationarySupport(pl[0],pl[1],pl[2],&station) &&
                                std::fabs(station-pl[2])<=0.03f) continue;
                            on=guid; onPose=&pose; break;
                        }
                    }
                    if (on != ride.guid) {
                        if (on) {
                            float l[3], lo;
                            w3n::worldToTransport(*onPose, pl[0], pl[1], pl[2], charYaw, l, &lo);
                            perf::event("ride: on transport %llx (moving %d) at local %.1f %.1f %.1f", (unsigned long long)on,
                                        (int)onPose->moving, l[0], l[1], l[2]);
                            ride = Ride{on, l[0], l[1], l[2], lo, onPose->o};
                            rideEstablished=true;
                            game->mover.setPosition(pl[0],pl[1],pl[2],charYaw);
                            game->mover.setTransport(on, l[0], l[1], l[2], lo, netMs);
                        } else {
                            perf::event("ride: off transport %llx at %.1f %.1f %.1f (local %.1f %.1f %.1f), airborne %d",
                                        (unsigned long long)ride.guid, pl[0], pl[1], pl[2], ride.lx, ride.ly, ride.lz, (int)airborne);
                            detachRide();
                        }
                    }
                    if (ride.guid && onPose) {
                        const float beforeX = ride.lx, beforeY = ride.ly, beforeZ = ride.lz;
                        float l[3], lo;
                        w3n::worldToTransport(*onPose, pl[0], pl[1], pl[2], charYaw, l, &lo);
                        ride.lx = l[0]; ride.ly = l[1]; ride.lz = l[2]; ride.lo = lo;
                        if (game->mover.onTransport()) game->mover.setTransportOffset(l[0], l[1], l[2], lo);
                        else game->mover.setTransport(ride.guid, l[0], l[1], l[2], lo, netMs);   // after a reset
                        // A carried walker must keep its offset exactly: a few hundredths per frame is a slide
                        // across the deck that ends in the sea after a minute of flight.
                        static uint32_t lastRideLog = 0;
                        const float drift = std::fabs(l[0] - beforeX) + std::fabs(l[1] - beforeY) + std::fabs(l[2] - beforeZ);
                        if (netMs - lastRideLog > 1000 || drift > 0.25f) {
                            lastRideLog = netMs;
                            perf::event("ride: local %.2f %.2f %.2f (this frame moved %.3f), world %.1f %.1f %.1f, dir %u, airborne %d",
                                        l[0], l[1], l[2], drift, pl[0], pl[1], pl[2], (unsigned)dir, (int)airborne);
                        }
                    }
                }
                if (!pendingTransport.active) game->mover.update(dir, pl[0], pl[1], pl[2], charYaw, netMs);
                // Sounds of the world around the character (heard from the character, facing the camera's way)
                audio::setListener(pl[0], pl[1], pl[2], cam.yaw);
                int inWater = game->mover.swimming() ? 2 : 0;
                if (!inWater) {
                    LiquidHere lw;
                    if (streamerLiquidAt(pl[0], pl[1], pl[2], &lw) && lw.level > pl[2] + 0.15f && lw.kind() <= W3D_LIQUID_OCEAN) inWater = 1;
                }
                perf::lap(perf::kMove);
                if (rs.effects > 0) spellView.update(*game, netMs, cam.pos, spellModels, &creatureView);   // before the sounds take the events
                else spellModels.clear();
                perf::lap(perf::kSpells);
                soundWorld.update(*game, pl, dir != 0, !airborne, po.walk, netMs, soundReqs, inWater, padCfg.weather);
                voices.update(*game, soundWorld.tables(), netMs, soundReqs);   // UI stage 8: NPC greetings, our error lines, emotes
                for (const SoundReq& q : soundReqs) {
                    if (q.stop) audio::stopTag(q.tag, q.fadeMs);
                    else if (q.event && q.self) audio::play(q.event);
                    else if (q.event) audio::playEventAt(q.event, q.x, q.y, q.z, q.gain);   // #148: another unit's shot
                    else audio::playAt(q.sound, q.x, q.y, q.z, q.self, q.tag, q.gain, q.loopMs, q.fadeMs, q.ambience);
                }
                perf::lap(perf::kSound);
                // Eyes: x/y follow exactly, height smoothed on stairs (not in the air).
                float target = pl[2] + 1.7f;
                if (!eyeValid) { eye[2] = target; eyeValid = true; }
                eye[0] = pl[0];
                eye[1] = pl[1];
                eye[2] = airborne ? target : eye[2] + (target - eye[2]) * std::min(1.0f, dt * 12.0f);
                float d = camDist < 0.8f ? 0.0f : camDist;
                float fw[3] = {cosf(cam.pitch) * cosf(cam.yaw), cosf(cam.pitch) * sinf(cam.yaw), sinf(cam.pitch)};
                // (WoWVita: the closest third-person stop - up to 2 yd - turns about the waist, so the body is centred; the others as before)
                const bool waistStop = d > 0 && d <= 2.0f;
                // (the 1 yd inspection stop clipped into the character's front and cut off head and feet: at the 60 deg vertical
                // view a whole body, a tall race included, needs about 2.6 yd from the waist)
                if (waistStop) d = std::max(d, 2.6f);
                const float pivZ = waistStop ? pl[2] + 0.9f : eye[2];
                float cp3[3] = {eye[0] - fw[0] * d, eye[1] - fw[1] * d, pivZ - fw[2] * d + (d > 0 && !waistStop ? 0.4f : 0.0f)};
                if (d > 0) {
                    // Not through walls (the camera slides along them like a walker at head height)
                    // and never under the ground.
                    streamerCollideMove(eye[0], eye[1], eye[2] - 1.2f, &cp3[0], &cp3[1]);
                    // 6.16: the terrain is the ground only where it is not far above the character's head (10 yd). Inside a city under a
                    // mountain (Ironforge: the tram exit, Tinker Town), a cave, a cellar, the terrain is the mountain's surface
                    // high above: the camera was put up there. Then the floor under the camera is what it must stay above.
                    // 7.12: and not at all while the character itself is under the terrain (a cave, a crypt, a cellar: the terrain over
                    // the character more than 2 yd above the feet, or a hole in it): a shallow cave is less than 10 yd under the surface,
                    // the old rule put the camera up on the hill over it, looking down through the rock.
                    float tc;
                    bool tcHole = false;
                    const bool charUnder = !streamerGroundHeightEx(pl[0], pl[1], &tc, &tcHole) || tcHole || tc > pl[2] + 2.0f;
                    float g;
                    bool gHole = false;   // (6.17: the membrane over a terrain hole - Ironforge's gate - is not ground either)
                    if (!charUnder && streamerGroundHeightEx(cp3[0], cp3[1], &g, &gHole) && !gHole && g < eye[2] + 10.0f) {   // (a hill behind us still holds it up)
                        if (cp3[2] < g + 0.5f) cp3[2] = g + 0.5f;
                    } else {
                        float fz;
                        bool fOn = false, fHeld = false;
                        if (streamerFloorHeight(cp3[0], cp3[1], std::min(cp3[2], eye[2]), &fz, &fOn, &fHeld) && (fOn || charUnder) && !fHeld &&
                            fz <= eye[2] + 0.5f && cp3[2] < fz + 0.5f)
                            cp3[2] = fz + 0.5f;
                    }
                }
                cam.pos[0] = cp3[0];
                cam.pos[1] = cp3[1];
                cam.pos[2] = cp3[2];
            } else {
                float speed = walk ? ((held & KEY_B) ? 14.0f : 7.0f) : ((held & KEY_B) ? 80.0f : 20.0f);
                float mf = cp.dy / 156.0f, ms = cp.dx / 156.0f;
                float cy = cosf(cam.yaw), sy = sinf(cam.yaw);
                float nx = cam.pos[0] + (cy * mf + sy * ms) * speed * dt;
                float ny = cam.pos[1] + (sy * mf - cy * ms) * speed * dt;
                if (walk) {   // offline walking: the same walls (flying goes through everything)
                    u64 w0 = svcGetSystemTick();
                    wallHit = streamerCollideMove(cam.pos[0], cam.pos[1], cam.pos[2] - 1.7f, &nx, &ny);
                    wallUs += (float)(ticksToMs(svcGetSystemTick() - w0) * 1000.0);
                }
                bool haveGround = streamerGroundHeight(nx, ny, &ground);
                if (!walk || haveGround) {   // walking never steps onto an unloaded tile
                    cam.pos[0] = nx;
                    cam.pos[1] = ny;
                }
                if (walk) {
                    if (streamerFloorHeight(cam.pos[0], cam.pos[1], cam.pos[2] - 1.7f, &ground, &onFloor)) {
                        float target = ground + 1.7f;
                        cam.pos[2] += (target - cam.pos[2]) * std::min(1.0f, dt * 12.0f);
                    }
                } else {
                    if (held & KEY_R) cam.pos[2] += speed * dt;
                    if (held & KEY_L) cam.pos[2] -= speed * dt;
                    if (haveGround && cam.pos[2] < ground + 1.0f) cam.pos[2] = ground + 1.0f;
                }
            }
        }
        // camera spells (Mind Vision, Far Sight, Eyes of the Beast, Eye of Kilrogg): the camera sits on the unit PLAYER_FARSIGHT names.
        // The character stands where it is; the view follows the eye (the streamer loads around cam.pos, so the far ground comes in).
        if (game && !game->controlGuid() && !cinPlay.s && !loadingWorld) {   // (a unit we move: the usual third-person camera on it)
            float fs[3];
            if (game->farsightPos(fs, netMs)) {
                cam.pos[0] = fs[0];
                cam.pos[1] = fs[1];
                cam.pos[2] = fs[2] + 1.7f;
            }
        }
        // 7.10: not under the loading screen. The streamer loads around cam.pos, the loading screen waits for the ground under the
        // CHARACTER: with the camera already at the intro's start (often far off) that ground was never read - the wait ran to its
        // 25 s limit while the intro's clock stood at 0 ("the intro is stuck at its start, later it plays"). Now the character's place
        // loads first, then the camera flies (the intro's clock starts then too, line ~1377).
        if (cinPlay.s && !loadingWorld) {   // 7.04: the intro's camera (the streamer loads around it: cam.pos)
            float p[3], tg[3];
            cinPlay.s->at(netMs - cinPlay.startMs, p, tg);
            memcpy(cam.pos, p, sizeof p);
            cine::lookAngles(p, tg, &cam.yaw, &cam.pitch);
        }
        perf::lap(perf::kMove);
        perf::mark("game update / units");
        static double gameSplit[4] = {0, 0, 0, 0};   // 7.05: where the game phase goes (perf.csv g_update / g_collect / g_view / g_markers)
        if (online) {
            u64 gs0 = svcGetSystemTick();
            game->update(netMs);   // movement packets, name/creature queries
            u64 gs1 = svcGetSystemTick();
            gameSplit[0] = ticksToMs(gs1 - gs0);
            const bool selfVisible = !walk || camDist >= 0.8f;   // free camera or third person
            g_farRange = std::max(kCreatureRange, std::min(cam.drawDist, kFarRange));   // stage 6.12
            creatureView.fadeIn = padCfg.fadeIn;
            creatureView.fadeOut = padCfg.fadeIn;
            if (prof::off(prof::kOffCreatures)) seen.clear();
            else collectCreatures(*game, netMs, cam.pos, true, seen);   // ourselves always: the portrait needs the model
            gs0 = svcGetSystemTick();
            gameSplit[1] = ticksToMs(gs0 - gs1);
            creatureView.update(seen, netMs, creatures);
            // Bow activation draw sound, played the same frame it triggers (once per Auto Shot
            // activation / Aimed Shot cast): ours centred, anyone else's positional.
            for (const auto& p : creatureView.takeBowPulls()) {
                if (p.guid == game->selfGuid()) audio::play("shoot_bow_draw");
                else audio::playEventAt("shoot_bow_draw", p.pos[0], p.pos[1], p.pos[2], 1.0f);
            }
            // A separate streamed view owns preview assets; never modify the world unit or its equipment.
            wardrobeSeen.clear();
            static uint64_t lastPreviewTarget = 0;
            const uint64_t previewTarget = gameUi.wardrobeOpen(*game) ? (gameUi.wardrobeTarget() ? gameUi.wardrobeTarget() : game->selfGuid()) : 0;
            if (previewTarget != lastPreviewTarget) {
                wardrobeInstances.clear(); wardrobeView.clear();
                lastPreviewTarget = previewTarget;
            }
            if (gameUi.wardrobeOpen(*game)) {
                const uint64_t guid = gameUi.wardrobeTarget() ? gameUi.wardrobeTarget() : game->selfGuid();
                for (const CreatureSeen& source : seen) {
                    if (source.guid != guid || !source.look) continue;
                    CreatureSeen preview = source;
                    const auto& draft = gameUi.wardrobeDraft();
                    const w3n::WardrobeView::Target* target = nullptr;
                    for (const auto& t : game->wardrobe.targets) if (t.guid == guid) { target = &t; break; }
                    for (int slot = 0; slot < W3D_EQ_SLOTS; ++slot) {
                        const uint32_t entry = draft[slot] ? draft[slot] : target ? target->real[slot] : 0;
                        if (!entry) { if (target) { preview.equip[slot] = 0; preview.equipInv[slot] = 0; } continue; }
                        if (const w3n::ItemInfo* item = game->itemInfo(entry)) {
                            preview.equip[slot] = item->displayId;
                            preview.equipInv[slot] = (uint8_t)item->inventoryType;
                        }
                    }
                    preview.wardrobePreview = true;
                    preview.rangedStance = CastLook::Spell;
                    preview.castGoMs = 0;
                    preview.mountDisplay = 0;
                    preview.farFade = 1.0f;
                    wardrobeSeen.push_back(preview);
                    break;
                }
            }
            if (wardrobeSeen.empty()) {
                wardrobeInstances.clear();
                if (wardrobeView.tracked()) wardrobeView.clear();
            } else wardrobeView.update(wardrobeSeen, netMs, wardrobeInstances);
            gs1 = svcGetSystemTick();
            gameSplit[2] = ticksToMs(gs1 - gs0);
            for (const std::string& d : creatureView.takeDiag()) perf::event("%s", d.c_str());   // 6.36: models that cannot move
            {   // UI stage 8: the units of the two portraits (copies: the list is cut below), then ourselves out of the
                // world in first person
                const uint64_t want[2] = {game->selfGuid(), game->target()};
                for (int k = 0; k < 2; ++k) {
                    portraitUnit[k] = nullptr;
                    portraitGuid[k] = want[k];
                    for (const CreatureInstance& c : creatures)
                        if (want[k] && c.guid == want[k]) { portraitInst[k] = c; portraitUnit[k] = &portraitInst[k]; break; }
                }
                if (!selfVisible)
                    creatures.erase(std::remove_if(creatures.begin(), creatures.end(),
                                                   [&](const CreatureInstance& c) { return c.guid && c.guid == want[0]; }),
                                    creatures.end());
            }
            {   // the Settings tab's crowd limit: the nearest N creatures in total, near and far together
                // (All = everything collection gathered: kMaxCreatures near + kMaxFar far, more than 40)
                static const size_t kCrowd[4] = {10, 20, 40, kMaxCreatures + kMaxFar};
                size_t cap = kCrowd[std::clamp(padCfg.crowd, 0, 3)];
                static crowd::Ranking ranking;
                static std::vector<CreatureInstance> keep;
                static std::unordered_set<uint64_t> keptLast;   // #325: hysteresis, as in collectCreatures
                // #325: the true 3D distance, as collectCreatures partitions by - the flat XY distance let units on
                // another deck of a multi-level town (Booty Bay) count as near and evict same-level characters.
                auto distance = [&](size_t i) {
                    const float x = creatures[i].pos[0]-cam.pos[0], y = creatures[i].pos[1]-cam.pos[1],
                                z = creatures[i].pos[2]-cam.pos[2];
                    return x*x + y*y + z*z;
                };
                auto rank = [&](size_t i) {
                    const uint64_t guid = creatures[i].guid ? creatures[i].guid : creatures[i].riderGuid;   // a mount ranks with its rider
                    return crowd::rankUnit(distance(i), creatures[i].guid, creatures[i].riderGuid, game->selfGuid(),
                                           guid && keptLast.count(guid));
                };
                if (ranking.buildTotal(creatures.size(), distance, rank, kCreatureRange, cap)) {
                    keep.clear();
                    ranking.emit([&](size_t i) { keep.push_back(creatures[i]); });
                    creatures.swap(keep);
                    keep.clear();
                }
                keptLast.clear();
                for (const CreatureInstance& c : creatures) {
                    const uint64_t guid = c.guid ? c.guid : c.riderGuid;
                    if (guid) keptLast.insert(guid);
                }
            }
            buildMarkers(*game, netMs, cam.pos, selfVisible, std::min(cam.drawDist, 200.0f), creatureView, markers);
            gameSplit[3] = ticksToMs(svcGetSystemTick() - gs1);   // (the crowd limit and the markers)
            if (walk && uiOut.placing) {   // UI stage 10: where the ground spell will land - a ring of its radius
                Marker rg;
                rg.pos[0] = uiOut.placePos[0]; rg.pos[1] = uiOut.placePos[1]; rg.pos[2] = uiOut.placePos[2] + 0.15f;
                rg.yaw = 0;
                rg.height = 1.0f;
                rg.width = std::max(1.0f, uiOut.placeRadius);
                rg.color = ((netMs / 250) & 1) ? 0xFF40C0FF : 0xFF2090E0;   // amber, pulsing
                rg.shape = 2;
                markers.push_back(rg);
            }
            if (walk && po.mode != PadOut::None) {   // L / R held: a ring under the character, the arrow at the aim (or the facing)
                Marker rg;
                rg.pos[0] = pl[0]; rg.pos[1] = pl[1]; rg.pos[2] = pl[2] + 0.12f;
                rg.yaw = po.aiming ? po.aimYaw : charYaw;
                rg.height = 1.0f;
                rg.width = 1.3f;
                rg.color = po.mode == PadOut::Enemy ? 0xFF3030FF : 0xFF40D040;   // red: enemies, green: friends
                rg.shape = 1;
                markers.push_back(rg);
            }
        } else {
            markers.clear();
            creatures.clear();
            if (creatureView.tracked()) creatureView.clear(); wardrobeView.clear(); wardrobeInstances.clear(); wardrobeSeen.clear();
            if (spellView.loaded() || !spellModels.empty()) { spellView.clear(); spellModels.clear(); }
        }

        perf::lap(perf::kGame);
        if (online && !loginUi && !bench.running) {   // 7.05: the units' poses on core 2 while the HUD, the touch screen and the streamer run here
            RenderSettings prs = rs;
            prs.nowMs = streamerNowMs();
            rendererPosesStart(cam, prs, &creatures);
        }
        perf::mark("HUD lists");
        if (gameUiTakeClearHud()) {
            clearHud = true;
#if defined(W3D_COMPAT)
            compatPanelClose();
#endif
        }
        // --- top-screen HUD: unit frames, minimap, name plates, cast bar, chat
        if (online && !bench.running && !prof::off(prof::kOffHud)) {
            HudInput hi;
            hi.game = game;
            hi.nowMs = netMs;
            memcpy(hi.camPos, cam.pos, sizeof hi.camPos);
            hi.camYaw = cam.yaw;
            hi.camPitch = cam.pitch;
            hi.selfName = g_login.characterName().c_str();
            static HudPadView pv;
            pv = HudPadView();
            if (walk && gameUi.gamePage()) {   // UI stage 2: the crossbar in both schemes
                pv.show = true;
                pv.set = gameUi.shownSet();
                pv.leftHeld = (held & KEY_L) != 0 || (pv.set & 1) != 0;
                pv.rightHeld = (held & KEY_R) != 0 || (pv.set & 2) != 0;
                pv.page = bars.page;
                pv.mode = po.mode;
                pv.aim = gameUi.aimed();
                pv.binding = gameUi.binding();
                if (po.compSet) {   // WoWVita (#267): the active rear key section takes the bars (purple L2/R2, cyan L3/R3 in the HUD)
                    pv.compSet = po.compSet;
                    pv.binding = gameUi.binding();
                    for (int b = 0; b < kPadButtons; ++b) {
                        const CompanionKey& k = compKeys.at((po.compSet - 1) * kCompKeyButtons + b);
                        HudBarCell& c = pv.cells[b];
                        if (k.empty()) continue;
                        if (k.kind == 0) { c.name = companionKeyLabel(k); continue; }
                        // a spell / item / pet bind, shown like a hotbar cell
                        if (k.kind == 1) {
                            c.name = game->spellNames.name(k.id);
                            c.icon = gameUi.shownSpellIcon(k.id);
                            c.cdKey = k.id;
                            c.cdMs = game->cooldownLeftMs(k.id, netMs);
                            c.cdTotalMs = game->cooldownTotalMs(k.id);
                            if (k.id != w3n::kSpellAttack) c.gcdMs = game->gcdLeftMs(netMs);
                            c.active = (game->cast.active && game->cast.spell == k.id) ||
                                       (k.id == w3n::kSpellAttack && game->attackWanted());
                        } else if (k.kind == 2) {
                            uint32_t count = 0;
                            for (const w3n::InvItem& it : game->inventory())
                                if (it.entry == k.id && !it.equipped()) count += it.count;
                            c.name = game->itemName(k.id);
                            c.count = count;
                            const w3n::ItemInfo* info = game->itemInfoIfKnown(k.id);
                            if (info) c.icon = ui::assets().itemIcon(info->displayId);
                            c.cdKey = k.id | 0x80000000u;
                            c.cdMs = game->itemCooldownLeftMs(k.id, netMs);
                            c.cdTotalMs = game->itemCooldownTotalMs(k.id);
                        } else if (k.kind == 3) {
                            c.name = petCmdName(k.id);
                            c.icon = ui::assets().namedIcon(petCmdIcon(k.id));
                            c.active = petCmdActive(*game, k.id);
                        } else {
                            c.name = game->spellNames.name(k.id);
                            c.icon = ui::assets().spellIcon(k.id);
                            c.cdKey = k.id | 0x40000000u;
                            c.cdMs = game->petCooldownLeftMs(k.id, netMs);
                            c.cdTotalMs = game->petCooldownTotalMs(k.id);
                            c.active = game->petAutocast(k.id);
                        }
                    }
                }
                for (int b = 0; b < kPadButtons && !pv.compSet; ++b) {
                    int slot = pv.set * kPadButtons + b;
                    HudBarCell& c = pv.cells[b];
                    // set 0 of the New 3DS scheme, and every set of the Old 3DS scheme: the face buttons are the fixed actions
                    if (b >= 4 && (padCfg.scheme == PadScheme::Old3DS || pv.set == 0)) {
                        c.name = padFixedName(b, padCfg.scheme == PadScheme::Old3DS);
                        c.fixed = true;
                        continue;
                    }
                    const ActionSlot& a = bars.at(slot);
                    if (a.type == ActionSlot::Empty) continue;
                    c.name = bars.label(*game, slot);
                    if (a.type == ActionSlot::Spell) {   // UI stage 12: own cooldown and the GCD apart
                        c.cdMs = game->cooldownLeftMs(a.id, netMs);
                        c.cdTotalMs = game->cooldownTotalMs(a.id);
                        if (a.id != w3n::kSpellAttack) c.gcdMs = game->gcdLeftMs(netMs);
                    } else if (a.type == ActionSlot::PetSpell) {   // UI stage 13: the pet's spells
                        c.cdMs = game->petCooldownLeftMs(a.id, netMs);
                        c.cdTotalMs = game->petCooldownTotalMs(a.id);
                    } else if (a.type == ActionSlot::Item) {
                        c.cdMs = game->itemCooldownLeftMs(a.id, netMs);
                        c.cdTotalMs = game->itemCooldownTotalMs(a.id);
                    }
                    if (a.type == ActionSlot::Spell) {
                        c.icon = gameUi.shownSpellIcon(a.id);   // 6.99: Attack / Shoot show the weapon in hand
                        c.cdKey = a.id;
                    } else if (a.type == ActionSlot::PetCmd) {
                        c.icon = ui::assets().namedIcon(petCmdIcon(a.id));
                    } else if (a.type == ActionSlot::PetSpell) {
                        c.icon = ui::assets().spellIcon(a.id);
                        c.cdKey = a.id | 0x40000000u;
                    } else if (a.type == ActionSlot::Order || a.type == ActionSlot::Emote) {
                        // #267: a companion order / emote on the hotbar: its name is the cell (no icon)
                    } else {
                        const w3n::ItemInfo* info = game->itemInfoIfKnown(a.id);
                        if (info) c.icon = ui::assets().itemIcon(info->displayId);
                        c.cdKey = a.id | 0x80000000u;
                        size_t x = c.name.rfind(" x");
                        if (x != std::string::npos) { c.count = (uint32_t)atoi(c.name.c_str() + x + 2); c.name.resize(x); }
                    }
                    c.active = a.type == ActionSlot::Spell && ((game->cast.active && game->cast.spell == a.id) ||
                                                              (a.id == w3n::kSpellAttack && game->attackWanted()));
                    if (a.type == ActionSlot::PetCmd) c.active = petCmdActive(*game, a.id);   // the pet's current order is lit
                    if (a.type == ActionSlot::PetSpell) c.active = game->petAutocast(a.id);
                }
                {   // UI stage 12: running cooldowns (3 s and more) of actions bound elsewhere - other sets, other pages
                    hi.cooldowns.clear();
                    std::vector<uint32_t> keys;
                    for (int b = 0; b < 8; ++b) if (pv.cells[b].cdKey) keys.push_back(pv.cells[b].cdKey);
                    for (int pg = 0; pg < ActionLayout::kPages; ++pg)
                        for (int slot = 0; slot < kPadSlots; ++slot) {
                            const ActionSlot& a = bars.atPage(pg, slot);
                            if (a.type == ActionSlot::Empty || a.type > ActionSlot::Item) continue;
                            const uint32_t key = a.type == ActionSlot::Spell ? a.id : (a.id | 0x80000000u);
                            if (std::find(keys.begin(), keys.end(), key) != keys.end()) continue;
                            keys.push_back(key);
                            HudCooldown hc;
                            if (a.type == ActionSlot::Spell) {
                                hc.ms = game->cooldownLeftMs(a.id, netMs);
                                hc.totalMs = game->cooldownTotalMs(a.id);
                                hc.icon = gameUi.shownSpellIcon(a.id);
                                hc.name = game->spellNames.name(a.id);
                            } else {
                                hc.ms = game->itemCooldownLeftMs(a.id, netMs);
                                hc.totalMs = game->itemCooldownTotalMs(a.id);
                                if (const w3n::ItemInfo* info = game->itemInfoIfKnown(a.id)) { hc.icon = ui::assets().itemIcon(info->displayId); hc.name = info->name; }
                            }
                            if (hc.ms >= 3000) hi.cooldowns.push_back(hc);
                        }
                    std::sort(hi.cooldowns.begin(), hi.cooldowns.end(), [](const HudCooldown& x, const HudCooldown& y) { return x.ms < y.ms; });
                    if (hi.cooldowns.size() > 6) hi.cooldowns.resize(6);
                }
                if (game->life() == w3n::Life::Alive && !game->lootWindow.open && !game->gossip.open && !game->vendor.open &&
                    !game->questDialog.open())
                    pv.soft = game->softInteract(pl, charYaw, netMs, &pv.softVerb);
            }
            hi.pad = &pv;
            hi.old3ds = padCfg.scheme == PadScheme::Old3DS;   // 7.21: the control hints follow the scheme
            hi.interactKey = btnName(hi.old3ds ? Btn::A : Btn::Y);   // WoWVita: the Vita button names
            hi.l2r2 = padCfg.scheme == PadScheme::Old3DS ? 0 : padCfg.l2r2;
            hi.barOpacity = padCfg.barOpacity;
            hi.companionClassIcons = padCfg.companionClassIcons;
            hi.durabilityPct = game ? w3n::computeDurabilityPct(*game) : 100;
            if (game) w3n::computeDurabilityParts(*game, hi.durParts, &hi.durOffWeapon);
            hi.questTracker = padCfg.questTracker;
            hi.minimap = padCfg.minimap;   // WoWVita
            hi.minimapZoom = padCfg.minimapZoom;
            hi.minimapZoomSlider = g_miniZoomSlider;
            hi.mapId = g_login.mapId();
            hi.selfYaw = charYaw;
            {
                uint32_t zone = audio::area();
                if (zone == ~0u) zone = 0;
                const uint32_t rawArea = zone;
                std::string sub = zone ? zoneNameOf(zone) : std::string();
                for (int i = 0; zone && i < 3; ++i) {   // the zone (top parent) for the map; the name of where we stand
                    const uint32_t p = zoneParentOf(zone);
                    if (!p || p == zone) break;
                    zone = p;
                }
                const uint32_t zoneUp = zone;
                zone = undercityFix(g_login.mapId(), zone, pl, rawArea);
                zone = ironforgeFix(g_login.mapId(), zone, pl);
                if (zone != zoneUp) sub = zoneNameOf(zone);   // (Undercity, not the area of the ruins above)
                hi.zone = zone;
                hi.zoneName = !sub.empty() ? sub : zone ? zoneNameOf(zone) : std::string();
            }
#if defined(W3D_COMPAT)
            if (compatLayoutMode() == 3) {   // WoWVita: the micro menu, the open window's button lit
                hi.microMenu = 8;
                const GameUi::Tab cur = gameUi.tab() == GameUi::Tab::Gear ? GameUi::Tab::Bags : gameUi.tab();
                for (int i = 0; i < 8 && compatPanelIsOpen(); ++i)
                    if (hudMicroMenuTab(i) == (int)cur) hi.microMenu = i;
            }
#endif
            hi.compass = padCfg.compass;
            if (game && hi.compass && padCfg.compassQuest)
                hi.compassHasQuest = gameUi.questCompassBearing(*game, hi.mapId, pl, &hi.compassBearing, &hi.compassQuestTurnIn);
            hi.followed = &gameUi.followedQuests();   // 6.63
            static std::vector<QuestBlip> qBlips;
            static std::vector<uint32_t> qKills;
            if (game) gameUi.collectQuestBlips(*game, hi.mapId, qBlips, qKills);
            hi.questBlips = &qBlips;
            hi.questKillEntries = &qKills;
            hi.dim = padCfg.dimHud;
            hi.screenChat = padCfg.screenChat;
            hi.chatBubbles = padCfg.chatBubbles;   // 6.67
            hi.npcNames = padCfg.npcNames;         // WoWVita: NPC/mob nameplates
            hi.selfVisible = !walk || camDist >= 0.8f;   // 6.89: our own bubble over our head, or at the top in first person
            hi.showStats = padCfg.showStats;
            hi.fps = fps;
            hi.pingMs = g_login.latencyMs();
            hi.fading = (int)fc.fading;
            hi.drawDistYd = autoDetail.level() > 0 ? (int)lroundf(cam.drawDist) : 0;   // 6.72: shown with the FPS while trimmed
            hi.detailPct = (int)lroundf(100.0f * (1.0f - autoDetail.level()));   // stage 6.12: the last frame's (fc is reset after the HUD is built)
            if (uiOut.placing) {   // UI stage 10: how to cast the ground spell
                static std::string placeHint;
                placeHint = uiOut.placeName;
                hi.placeHint = placeHint.c_str();
            }
            hi.zoneAlpha = g_zoneBanner.alpha(netMs);
            if (game) { hi.centerText = game->centerText.c_str(); hi.centerAlpha = game->centerAlpha(netMs); }
            hi.zoneBig = g_zoneBanner.big().c_str();
            hi.zoneSmall = g_zoneBanner.small().c_str();
            hi.charSheet = gameUi.charSheetOpen(*game);   // UI stage 14: the Equipment tab = the character window up here
#if defined(W3D_COMPAT)
#endif
            hi.wardrobePreview = gameUi.wardrobeOpen(*game);
#if defined(W3D_COMPAT)
            if (hi.wardrobePreview) {
                const uint64_t guid = gameUi.wardrobeTarget() ? gameUi.wardrobeTarget() : game->selfGuid();
                for (const auto& c : wardrobeInstances)
                    if (c.guid == guid && c.disp && c.disp->ready()) hi.wardrobeDirectReady = true;
            }
#endif
#if !defined(W3D_COMPAT)
            if (hi.wardrobePreview) hi.doll = portrait::doll(gameUi.wardrobeTarget() ? gameUi.wardrobeTarget() : game->selfGuid());
            else
#endif
            if (hi.charSheet && !hi.wardrobePreview) hi.doll = portrait::doll(game->selfGuid());
            hi.portrait[0] = portrait::image(0, game->selfGuid());
            hi.portrait[1] = portrait::image(1, game->target());
            if (lightDbgMode) {   // lighting phase 4 debug markers (debug only: a linear scan of the active lights)
                LocalLightView lv[48];
                const size_t n = streamerLocalLightsNear(cam.pos, 80.0f, lv, 48);
                lightMarkers.resize(n);
                for (size_t i = 0; i < n; ++i) {
                    HudLightMarker& m = lightMarkers[i];
                    memcpy(m.pos, lv[i].pos, sizeof m.pos);
                    m.attStart = lv[i].attStart;
                    m.attEnd = lv[i].attEnd;
                    memcpy(m.rgb, lv[i].rgba, 3);
                    m.type = lv[i].control[0];
                    m.id = lv[i].id;
                }
                hi.lightMarkers = &lightMarkers;
                hi.lightRadius = lightDbgMode == 2;
            }
            hudBuildGame(hud, hi);
            // WoWVita: the touch buttons, on their own scale - not while a loading screen / portal covers the world (they would
            // be drawn over it: uiDraw(hudTouch) comes after the HUD list that holds the loading screen)
            if (portal.active()) hudTouch.clear();
            else hudBuildTouch(hudTouch, hi);
        } else {
            hud.clear();
            hudTouch.clear();
        }
        portal.build(hud, hudW(), hudH());
        if (clearHud) { hud.clear(); hudTouch.clear(); }
        perf::lap(perf::kHud);
        perf::mark("touch screen list");

        // --- the touch screen's draw list (game page: GPU; login / debug pages: the console)
        bool bottomDirty = uiPagesArrived();   // (stage 6.2: an icon page read in the background came in: draw it)
        if (loginUi) {   // the login screens' touch screen, when it changed
            bottomDirty = bottomDirty || !bottomGpu || g_login.glueRevision() != glueRevShown;
            glueRevShown = g_login.glueRevision();
            bottomGpu = true;
        } else if (g_login.online() && gameUi.gamePage()) {
            uiIn.pos = pl;
            uiIn.nowMs = g_login.sessionMs();
            bottomDirty = gameUi.draw(g_login.game(), uiIn, fps, g_login.latencyMs()) || !bottomGpu || bottomDirty;
            bottomGpu = true;
        } else {
            bottomDirty = false;   // the console's pages (debug, offline): never the GPU's list over them
            if (bottomGpu) {
                bottomGpu = false;
                consoleClear();
            }
        }

        perf::lap(perf::kTouch);
        perf::mark("liquid / glue");
        // --- under a liquid's surface? (stage 5.26: fog in the water's colour, short sight)
        {
            LiquidHere lc;
            rs.underwater = streamerLiquidAt(cam.pos[0], cam.pos[1], cam.pos[2], &lc) && cam.pos[2] < lc.level - 0.05f;
            if (rs.underwater) {
                memcpy(rs.waterFog, lc.look.fog, 3);
                rs.waterFogEnd = lc.look.fogEnd;
            }
        }
        // --- in a room with a fog of its own (WMO MFOG), that fog instead of the zone's
        {
            static RoomFog room;
            static bool have = false;
            static uint32_t frame = 0;
            if (++frame % 4 == 0 || !online) have = online && !loginUi && !rs.underwater && padCfg.zoneFog && streamerRoomFog(cam.pos, &room);
            rendererSetRoomFog(have ? &room : nullptr);
        }
        // --- 6.62: the spirit world: the sky and the fog go grey while we are a ghost (a little for the body before the spirit is released)
        float ghostAmt = 0.0f;
        if (online && !loginUi) {
            const w3n::Life lf = game->life();
            ghostAmt = lf == w3n::Life::Ghost ? 1.0f : lf == w3n::Life::Dead ? 0.35f : 0.0f;
        }
        rendererSetGhostFog(padCfg.ghostFog);   // 6.80
        rendererSetGhost(ghostAmt);
        // --- 6.60: the sky's and the fog's colours for this place and the SERVER's time of day (sky.txt from w3dconv; without it the
        // fixed sky stays). A few times a second: the dome is coloured again only when a colour moved.
        {
            static sky::SkyTable skyTab;
            static bool skyOpened = false;
            static uint32_t skyNextMs = 0, skyMap = 0xFFFFFFFFu;
            static float skyHourShown = -2.0f;
            static uint32_t skyBoxId = 0;
            static bool waterRead = false;   // the water's curves (WLIT in the pool) are in skyTab for this map
            static Model* skyBoxModel = nullptr;
            // WoWVita: my own day length (Options > Day length): the console's clock, the same formula the offline realm uses; -1 = off.
            // The sun, the moon, the sky and the light all take this one hour.
            auto ownDayHour = [&]() -> float {
                if (padCfg.dayOwn <= 0.0f) return -1.0f;
                const std::time_t tn = std::time(nullptr);
                double minuteOfDay;
                if (padCfg.dayOwn >= 23.99f) {
                    const std::tm* lt = std::localtime(&tn);
                    minuteOfDay = lt ? (double)(lt->tm_hour * 60 + lt->tm_min) : 720.0;
                } else minuteOfDay = std::fmod((double)tn * (1440.0 / ((double)padCfg.dayOwn * 3600.0)), 1440.0);
                return (float)(minuteOfDay / 60.0);
            };
            const uint32_t nowS = streamerNowMs();
            if (online && !loginUi && !rs.underwater && (int32_t)(nowS - skyNextMs) >= 0) {
                skyNextMs = nowS + 500;
                if (!skyOpened) {
                    skyOpened = true;
                    const bool ok = skyTab.open(datapaths::dataFile("sky.txt").c_str());
                    perf::event("sky: %s", ok ? "sky.txt found" : "no sky.txt (the fixed sky; run w3dconv again)");
                }
                {   // 6.61: the sun and the moon follow the same hour whether or not there is a sky.txt
                    float h = ownDayHour();   // (the Day length option, else the realm's clock)
                    if (h < 0.0f) h = padCfg.skyHour >= 0.0f ? padCfg.skyHour : game->gameHour(netMs);
                    if (h < 0.0f) h = 12.0f;
                    h = sky::displayHour(padCfg.dayLight, h);   // Noon: the sun and moon hold at midday too
                    const sky::Body sn = sky::sun(h), mn = sky::moon(h);
                    rendererSetCelestial(sn.dir, sn.strength * (1.0f - 0.85f * ghostAmt), mn.dir, mn.strength * (1.0f - 0.5f * ghostAmt));
                    for (int k = 0; k < 3; ++k) g_rays.sunDir[k] = sn.dir[k];
                    g_rays.strength = sn.strength * (1.0f - ghostAmt);   // (the weather and the hour's light: below)
                    rendererSetSunShadows(sn.dir, padCfg.shadows > 0 ? g_rays.strength : 0.0f, 0.55f);   // WoWVita: the ground's baked shadows
                }
                if (skyTab.opened()) {
                    if (game->mapId() != skyMap) {
                        skyMap = game->mapId();
                        const bool ok = skyTab.setMap(skyMap);
                        waterRead = false;
                        perf::event("sky: map %lu, %lu light volumes%s", (unsigned long)skyMap, (unsigned long)skyTab.volumes(),
                                    ok ? "" : " (none: the fixed sky)");
                    }
                    if (!waterRead) {   // (asked again while the map's packs are not open yet; older data has no entry)
                        if (const uint32_t size = streamerEntrySize(W3D_ENTRY_WATER_LIGHT, 0); size && size <= 1024 * 1024) {
                            waterRead = true;
                            std::vector<uint8_t> blob(size);
                            const bool ok = streamerReadEntry(W3D_ENTRY_WATER_LIGHT, 0, blob.data(), size) && skyTab.setWater(blob.data(), size);
                            perf::event("water: colours of the hour %s", ok ? "read" : "unusable (the noon colours stay)");
                        }
                    }
                    {   // 6.61: the sky model of the place (SKYB in the pool), kept acquired while it is the one in use
                        const uint32_t want = skyTab.skyboxAt(cam.pos[0], cam.pos[1], cam.pos[2]);
                        if (want != skyBoxId) {
                            rendererSetSkyModel(nullptr);
                            if (skyBoxModel) streamerReleaseItemModel(skyBoxModel);
                            skyBoxModel = nullptr;
                            skyBoxId = want;
                            W3dSkybox e{};
                            // WoWVita: the zone's sky models drew red and torn on the console (Goldshire: a red sheet and a blue triangle; Brill: no
                            // clouds at all), so the sky is the gradient plus the in-house clouds (render.cpp); the models stay out unless the
                            // pad setting asks for them
                            if (padCfg.skyModels && want && streamerReadEntry(W3D_ENTRY_SKYBOX, want, &e, sizeof e) && e.modelId) skyBoxModel = streamerAcquireItemModel(e.modelId);
                            perf::event("sky: model %lu %s", (unsigned long)want, skyBoxModel ? "(read)" : want ? "(not in the pack)" : "(none)");
                        }
                        rendererSetSkyModel(skyBoxModel);
                    }
                    float hour = padCfg.skyHour >= 0.0f ? padCfg.skyHour : game->gameHour(netMs);
                    const bool serverClock = hour >= 0.0f;
                    {   // each clock packet: the hour it set and how long a day it means (the realm's Time.DayLength offline)
                        static uint32_t clockSeen = 0;
                        if (game->clock.updates != clockSeen) {
                            clockSeen = game->clock.updates;
                            const float ms = game->clock.minutesPerSec;
                            perf::event("clock: packet %lu sets hour %.2f, %.4f game minutes a second = a %.2f h day", (unsigned long)clockSeen,
                                        game->clock.baseMinutes / 60.0f, ms, ms > 0 ? 1440.0f / (ms * 3600.0f) : 0.0f);
                        }
                    }
                    bool serverClockOn = serverClock;
                    if (padCfg.dayOwn > 0.0f) { hour = ownDayHour(); serverClockOn = true; }   // WoWVita: my own day length (Options)
                    if (!serverClockOn) hour = 12.0f;   // the server has not said yet
                    hour = sky::displayHour(padCfg.dayLight, hour);   // Noon: sky, fog, water and glare at midday too
                    // WoWVita: the weather (SMSG_WEATHER; offline: vMaNGOS's rolls) - the storm's light and fog mixed in, the particles; a
                    // change blends over about 20 s, entering a zone jumps (the packet's 'instant')
                    static float wxStorm = 0.0f, wxAmount = 0.0f;
                    static uint32_t wxSeen = 0, wxLastMs = 0;
                    {
                        auto wn = game->weather;
                        if (padCfg.weatherTest >= 0.0f) {   // (pad.txt weathertest: type.grade)
                            wn.type = (uint32_t)padCfg.weatherTest;
                            wn.grade = padCfg.weatherTest - (float)wn.type;
                            wn.instant = true;
                            wn.updates = 0x7FFFFFFFu;
                        }
                        const bool on = padCfg.weather && wn.type != 0;
                        const float wantStorm = on ? std::clamp(0.25f + 0.75f * wn.grade, 0.0f, 1.0f) : 0.0f;
                        const float wantAmount = on ? std::clamp(wn.grade, 0.15f, 1.0f) : 0.0f;
                        const float dt = wxLastMs ? std::min((float)(nowS - wxLastMs) / 1000.0f, 2.0f) : 0.0f;
                        wxLastMs = nowS;
                        if (wn.updates != wxSeen) {
                            wxSeen = wn.updates;
                            perf::event("weather: type %lu grade %.2f%s%s", (unsigned long)wn.type, wn.grade, wn.instant ? " (at once)" : "",
                                        padCfg.weather ? "" : " - the Weather switch is off");
                            if (wn.instant) { wxStorm = wantStorm; wxAmount = wantAmount; }
                        }
                        const float step = dt / 20.0f;
                        wxStorm += std::clamp(wantStorm - wxStorm, -step, step);
                        wxAmount += std::clamp(wantAmount - wxAmount, -step, step);
                        rendererSetWeather(wxAmount > 0.01f ? (int)wn.type : 0, wxAmount);
                    }
                    sky::Colors sc;
                    // WoWVita: cloud cover = the zone's climate, filled up by rain and snow (sand: a hazy sky, not clouds); eased over ~20 s
                    static float cover = -1.0f;
                    static uint32_t coverLastMs = 0;
                    {
                        float want = sky::climateCover(g_climateZone);
                        if (game->weather.type != 3) want += (1.0f - want) * 0.9f * wxStorm;
                        else want = std::max(want, 0.5f * wxStorm);
                        const float cdt = coverLastMs ? std::min((float)(nowS - coverLastMs) / 1000.0f, 2.0f) : 0.0f;
                        coverLastMs = (uint32_t)nowS;
                        if (cover < 0.0f) cover = want;
                        const float cstep = cdt / 20.0f;
                        cover += std::clamp(want - cover, -cstep, cstep);
                        rendererSetCloudCover(cover);
                    }
                    const bool skyKnown = skyTab.colors(cam.pos[0], cam.pos[1], cam.pos[2], hour, &sc, wxStorm);
                    {   // the water's own colours of the hour shown (Noon: midday's, as sc already is)
                        const sky::Colors& w = sc;
                        water::Hour wh{};
                        for (int c = 0; c < W3D_WC_COUNT; ++c) {
                            const float rgb[3] = {w.water[c].r, w.water[c].g, w.water[c].b};
                            for (int k = 0; k < 3; ++k) wh.color[c >> 1][c & 1][k] = rgb[k] / 255.0f;
                            wh.alpha[c >> 1][c & 1] = w.waterAlpha[c];
                        }
                        wh.haveAlpha = w.haveWaterAlpha;
                        rendererSetWater(skyKnown && w.haveWater ? &wh : nullptr);
                    }
                    if (skyKnown) {
                        rendererSetSky(&sc.top.r, &sc.mid.r, &sc.band1.r, &sc.band2.r, &sc.fog.r);
                        {   // the zone's light for the hour, its two colours as they are (day light off: the map's global light at noon)
                            static uint32_t refMap = 0xFFFFFFFFu;
                            static bool refOk = false;
                            static sky::Rgb a0, d0;
                            if (refMap != skyMap) {
                                refMap = skyMap;
                                refOk = skyTab.noonReference(&a0, &d0);
                                perf::event("light: map %lu %s", (unsigned long)skyMap,
                                            refOk ? "lit by the hour" : "no light curves (sky.txt from an older w3dconv: neutral light)");
                            }
                            const bool hourLit = padCfg.dayLight && sc.haveLight, lit = hourLit || refOk;
                            const sky::Rgb &am = hourLit ? sc.ambient : a0, &su = hourLit ? sc.diffuse : d0;
                            const float amb[3] = {am.r / 255.0f, am.g / 255.0f, am.b / 255.0f}, sun[3] = {su.r / 255.0f, su.g / 255.0f, su.b / 255.0f};
                            // (the liquids' colours were baked for noon: darker by the hour, but not by the
                            // light sum's whole fall - that put the water out at dusk, #329)
                            const auto share = [&](float now, float noon) { return hourLit && refOk ? sky::liquidLightShare(now, noon) : 1.0f; };
                            const float liquid[3] = {share(am.r + su.r, a0.r + d0.r), share(am.g + su.g, a0.g + d0.g), share(am.b + su.b, a0.b + d0.b)};
                            rendererSetWorldLight(amb, sun, liquid, lit);
                            rendererSetNightGlow(hourLit ? sky::nightGlow(hour) : 0.0f);
                            {   // WoWVita: the sun's colour for the glare and the rays: the hour's direct light, brightest channel 1
                                float c[3] = {1.0f, 0.92f, 0.75f};
                                if (sc.haveLight) {
                                    const float m = std::max({sc.diffuse.r, sc.diffuse.g, sc.diffuse.b, 1.0f});
                                    c[0] = sc.diffuse.r / m; c[1] = sc.diffuse.g / m; c[2] = sc.diffuse.b / m;
                                }
                                for (int k = 0; k < 3; ++k) g_rays.color[k] = c[k];
                                g_rays.strength *= (1.0f - std::min(1.0f, wxStorm * 1.3f)) * (1.0f - 0.75f * cover);   // (clouds: little sun; the shadows follow)
                                // the ground shadows: as dark as the sun is strong (about half the light at noon), none under storms
                                for (int k = 0; k < 3; ++k) g_shadowSun.dir[k] = g_rays.sunDir[k];
                                g_shadowSun.k = 0.5f * g_rays.strength;
                            }
                            static int lastLogged = -1;
                            const int bucket = (int)(hour * 2.0f);   // (a line every half hour of game time)
                            if (lit && bucket != lastLogged) {
                                lastLogged = bucket;
                                perf::event("light: hour %.1f ambient %.0f %.0f %.0f sun %.0f %.0f %.0f, zone fog %s %.0f-%.0f yd", hour, am.r, am.g, am.b, su.r, su.g, su.b,
                                            sc.haveFog && padCfg.zoneFog ? "on" : "off", sc.fogStart, sc.fogEnd);
                            }
                            if (padCfg.zoneFog && sc.haveFog) rendererSetAtmosphere(sc.fogStart, sc.fogEnd, 1.0f);
                            else rendererSetAtmosphere(0, 0, 0);
                        }
                        if (std::fabs(hour - skyHourShown) > 1.0f || skyHourShown < -1.0f) {
                            skyHourShown = hour;
                            perf::event("sky: hour %.1f (%s)", hour, !padCfg.dayLight ? "noon setting" : padCfg.skyHour >= 0.0f ? "pad.txt skyhour" : serverClock ? "server clock" : "no server clock yet");
                        }
                    }
                }
            }
        }
        // --- the login screens' scene (stage 5.29): the backdrop of the screen (the Dark Portal, a racial home) seen through
        // its own camera; on the character screens the character stands on the scene's mark, framed like WoWee's preview
        // (the scene camera's direction, the distance from the character's height), turned with L / R
        Camera glueCam;
        float glueFov = 50.0f, glueNear = 0.3f, glueFar = 600.0f;
        bool glueScene = false;
        glueModels.clear();
        glueCreatures.clear();
        if (loginUi) {
            perf::mark("glue: scene setup");
            const LoginFlow::Scene sc = g_login.scene();
            glueStage.set(sc.id);
            // a pack without the scenes (older conversions): the character alone, on the clear colour, seen from the front
            static const W3dGlueScene kBare = {0, {3.0f, 0.0f, 1.2f}, {0.0f, 0.0f, 1.0f}, 0.0f, 0.3f, 100.0f, {0, 0, 0},
                                               W3D_GLUE_HAS_CAMERA | W3D_GLUE_HAS_STAND, 2.0f, {0, 0, 0}};
            const bool bare = !glueStage.have && sc.character;
            if (glueStage.ready() || bare) {
                const W3dGlueScene& g = bare ? kBare : glueStage.g;
                if (!bare) {
                    SceneModel smod;
                    smod.model = glueStage.model;
                    glueModels.push_back(smod);
                }
                float dir[3] = {1, 0, 0.15f};   // from the target towards the camera
                if (g.flags & W3D_GLUE_HAS_CAMERA)
                    for (int k = 0; k < 3; ++k) dir[k] = g.camPos[k] - g.camTarget[k];
                float dl = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
                if (dl < 1e-3f) { dir[0] = 1; dir[1] = 0; dir[2] = 0; dl = 1; }
                for (float& d : dir) d /= dl;
                // the M2 camera's field of view is diagonal: the vertical one of a 400x240 screen
                if (g.fov > 0.2f && g.fov < 2.8f)
                    glueFov = 2.0f * atanf(tanf(g.fov * 0.5f) * 240.0f / 466.5f) * 180.0f / 3.14159265f;
                glueFov = std::clamp(glueFov, 25.0f, 75.0f);
                float eyePos[3], target[3];
                if (!sc.character) {   // the login screen: the artist's own camera
                    for (int k = 0; k < 3; ++k) { eyePos[k] = g.camPos[k]; target[k] = g.camTarget[k]; }
                    glueFar = std::max(600.0f, g.radius * 2.5f);
                } else {
                    const glue::RaceInfo* ri = glue::race(sc.look.race);
                    float height = ri ? ri->height[sc.look.sex & 1] : 1.9f;
                    float yaw = atan2f(dir[1], dir[0]) + sc.yaw;   // facing the camera, plus the player's turn
                    CreatureSeen c;
                    c.guid = 0xFFFF000000000001ull;
                    c.look = w3d_look_key(&sc.look);
                    c.lookParts = sc.look;
                    memcpy(c.pos, g.stand, sizeof c.pos);
                    c.yaw = yaw;
                    memcpy(c.equip, sc.equip, sizeof c.equip);
                    memcpy(c.equipInv, sc.equipInv, sizeof c.equipInv);
                    glueSeen.assign(1, c);
                    perf::mark("glue: character view");
                    glueView.update(glueSeen, (uint32_t)(ticksToMs(frameStart - startTick)), glueCreatures);
                    if (!glueCreatures.empty() && glueCreatures[0].disp && glueCreatures[0].disp->ready()) {
                        const W3dCreatureHeader* h = glueCreatures[0].disp->model->h;
                        const float sh = (h->bmax[2] - h->bmin[2]) * glueCreatures[0].disp->d.scale;
                        if (sh > 0.3f && sh < 6.0f) height = sh;
                    }
                    const float tanV = tanf(glueFov * 0.5f * 3.14159265f / 180.0f);
                    const float dist = (height * 1.3f * 0.5f) / tanV;
                    // the character list takes the right of the screen: the character stands left of the middle
                    const float shift = g_login.phase() == LoginFlow::Phase::CharCreate ? 0.0f : 0.33f;
                    const float right[3] = {-dir[1], dir[0], 0};   // the camera's right: forward (-dir) x up
                    const float hw = dist * tanV * 400.0f / 240.0f;  // half the visible width at the character
                    for (int k = 0; k < 3; ++k) {
                        target[k] = g.stand[k] + (k == 2 ? height * 0.52f : 0.0f) + right[k] * shift * hw;
                        eyePos[k] = target[k] + dir[k] * dist;
                    }
                    glueNear = std::max(0.2f, dist * 0.08f);
                    glueFar = std::max(400.0f, g.radius * 2.5f);
                }
                float f[3] = {target[0] - eyePos[0], target[1] - eyePos[1], target[2] - eyePos[2]};
                const float fl = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
                if (fl > 1e-4f) {
                    memcpy(glueCam.pos, eyePos, sizeof glueCam.pos);
                    glueCam.yaw = atan2f(f[1], f[0]);
                    glueCam.pitch = asinf(std::clamp(f[2] / fl, -1.0f, 1.0f));
                    glueCam.drawDist = glueFar;
                    glueScene = true;
                }
            }
            g_login.setSceneDrawn(glueScene);
        }

        // --- stream, then draw (stage 5.30: reads in front of the camera first; under a loading screen textures may take
        // most of the frame)
        perf::lap(perf::kGlue);
        perf::mark("streamerUpdate");
        streamerSetView(cam.yaw);
        streamerSetBoost(loadingWorld || portal.active() || (cinPlay.s && netMs - cinPlay.startMs < 4000));   // 7.10: the intro's first place
        if (loadingWorld) streamerSetCollisionAnchor(walk ? pl : cam.pos);
        else streamerSetCollisionAnchor(online && walk && !loginUi && game && !game->dbgFly ? pl : nullptr);
        streamerSetWorldWanted(!loginUi || loadingWorld);   // 6.37: the login screens read nothing of the world
        float streamDist = cam.drawDist;
        {   // 6.72: the automatic draw distance (autodetail.hpp): aims at the pacer's frame time (30 FPS with the pacer off); the
            // streamer keeps the chosen distance, the renderer gets the shortened one (fog, buildings, ground; doodads below)
            const float chosen = kDrawDists[distIdx];
            const bool on = padCfg.autoDetail && !prof::active() && !loginUi && !bench.running && !g_gpuTest.running && !loadingWorld && !portal.active();
            const float target = pacer.active() ? (float)pacer.interval() * FramePacer::kPeriodMs : 2.0f * FramePacer::kPeriodMs;
            const float cost = pacer.active() ? pacer.busyMs() : frameMs;
            const bool wasTrimming = autoDetail.level() > 0;
            autoDetail.update(cost, target, on);
            const float want = on ? std::max(std::min(chosen, 120.0f), chosen * autoDetail.distMul()) : chosen;
            if (std::fabs(want - cam.drawDist) > 0.5f || (want == chosen && cam.drawDist != chosen)) {
                cam.drawDist = want;
                rendererSetProjection(cam.drawDist);
            }
            if (wasTrimming != (autoDetail.level() > 0))
                perf::event("auto detail: %s (frame %.1f ms against %.1f)", autoDetail.level() > 0 ? "trimming starts" : "full detail again", autoDetail.cost(), target);
            streamDist = chosen;
        }
        {   // WoWVita: preload - the streamer is asked about a point ahead of the camera (3 s of the smoothed horizontal speed,
            // at most 60 yd): the tiles and models in the direction of travel are wanted before they are needed
            static float prevX = 0, prevY = 0, vx = 0, vy = 0;
            static bool havePrev = false;
            const float dx = cam.pos[0] - prevX, dy = cam.pos[1] - prevY;
            if (!havePrev || dx * dx + dy * dy > 50.0f * 50.0f || frameMs < 1.0f) { vx = vy = 0; }   // (a teleport or a first frame: no direction)
            else {
                const float k = 0.1f, inv = 1000.0f / frameMs;   // yd per second, smoothed over ~10 frames
                vx += (dx * inv - vx) * k; vy += (dy * inv - vy) * k;
            }
            prevX = cam.pos[0]; prevY = cam.pos[1]; havePrev = true;
            float ax = vx * 3.0f, ay = vy * 3.0f;
            const float len = sqrtf(ax * ax + ay * ay);
            if (len > 60.0f) { ax *= 60.0f / len; ay *= 60.0f / len; }
            const float ahead[3] = {cam.pos[0] + ax, cam.pos[1] + ay, cam.pos[2]};
            streamerUpdate(ahead, streamDist, true);   // (texture uploads: below, inside the frame)
        }
        if (!camPlaced && !loginUi && !walk) {   // 6.37: the offline flight starts 25 yd over the ground, once that tile is in
            float gz0 = 0;
            if (streamerGroundHeight(cam.pos[0], cam.pos[1], &gz0)) {
                cam.pos[2] = gz0 + 25.0f;
                camPlaced = true;
                g_report.firstFrameMs = ticksToMs(svcGetSystemTick() - t0);
            }
        }
        fc = FrameCounters();
        for (int k = 0; k < 4; ++k) fc.gameSplitMs[k] = online ? gameSplit[k] : 0.0;   // 7.05 (measured before the reset)
        perf::lap(perf::kStream);
        // Stage 6.4: what is visible, decided while the GPU still draws the previous frame (before the wait below)
        perf::mark("rendererPrepare");
        float gtRangeMul = 1.0f;   // 6.51: the GPU test's doodad distance phase
        {   // 6.46: the GPU test - start / stop, this phase's switches
            GpuTest& gt = g_gpuTest;
            if (gameUiTakeGpuTest()) {
                if (gt.running) {
                    gt.running = false;
                    perf::event("GPU test stopped by the player");
                    if (game) game->notice("GPU test stopped", netMs);
                } else if (online && !loginUi) {
                    const bool keepDood = rs.doodads, keepCre = rs.creatures, keepFog = rs.fog;
                    const int keepLod = rs.forceLod, keepFx = rs.effects;
                    gt = GpuTest();
                    gt.running = true;
                    gt.phaseStart = frameStart;
                    memcpy(gt.cam0, cam.pos, sizeof gt.cam0);
                    gt.yaw0 = cam.yaw;
                    gt.baseDoodads = keepDood; gt.baseCreatures = keepCre; gt.baseFog = keepFog; gt.baseLod = keepLod; gt.baseEffects = keepFx;
                    perf::event("GPU test started: %d phases, %.0f s, top screen %s, draw distance %.0f", kGpuTestCount, gtTotalSec(),
                                topModeNow == 1 ? "800x240" : "400x240", cam.drawDist);
                    if (game) { char gm[64]; snprintf(gm, sizeof gm, "GPU test: stand still for %d s (results: gputest.txt)", (int)(gtTotalSec() + 0.5f)); game->notice(gm, netMs); }
                }
            }
            if (gt.running && (!online || loginUi)) gt.running = false;
            // restore what the test changed, then this phase's switches
            rs.gpuTestOff = 0;
            if (gt.running || gt.phase > 0) {
                rs.doodads = gt.baseDoodads; rs.creatures = gt.baseCreatures; rs.fog = gt.baseFog;
                rs.forceLod = gt.baseLod; rs.effects = gt.baseEffects;
                if (!gt.running) gt.phase = 0;
            }
            if (gt.running) {
                const float tPh = (float)ticksToMs(frameStart - gt.phaseStart) / 1000.0f;
                if (tPh >= gtSettle(gt.phase) + kGtMeasure) {
                    const GpuTest::Acc& a = gt.acc[gt.phase];
                    const double n = a.n ? a.n : 1;
                    perf::event("GPU test %2d %-36s GPU %5.2f ms  frame %5.2f  CPU %5.2f  draws %5.0f  tris %6.0f (VRAM %6.0f)%s", gt.phase,
                                kGpuTestPhases[gt.phase].name, a.gpu / n, a.frame / n, a.cpu / n, a.draws / n, a.tris / n, a.vramTris / n,
                                a.moved ? "  (moved!)" : "");
                    if (kGpuTestPhases[gt.phase].vram) {   // 6.52
                        gt.vram = streamerGtVramStats();
                        perf::event("GPU test VRAM: reserve %lu KB (textures moved out %lu KB), %lu buffers %lu KB copied, %lu did not fit",
                                    (unsigned long)(gt.vram.reserveBytes / 1024), (unsigned long)(gt.vram.movedTexBytes / 1024),
                                    (unsigned long)gt.vram.buffers, (unsigned long)(gt.vram.bytesUsed / 1024), (unsigned long)gt.vram.misses);
                    }
                    ++gt.phase;
                    gt.phaseStart = frameStart;
                    if (gt.phase >= kGpuTestCount) {   // done: the table
                        gt.running = false;
                        char path[96];
                        snprintf(path, sizeof path, "%s/gputest.txt", kOutDir);
                        if (FILE* f = fopen(path, "w")) {
                            const GpuTest::Acc& b = gt.acc[0];
                            const double bg = b.n ? b.gpu / b.n : 0;
                            fprintf(f, "GPU test (6.46): top screen %s, draw distance %.0f, at %.1f %.1f %.1f map %lu, camera yaw %.0f pitch %.0f deg\n",
                                    topModeNow == 1 ? "800x240" : "400x240", cam.drawDist, gt.cam0[0], gt.cam0[1], gt.cam0[2], (unsigned long)curMap,
                                    cam.yaw * 57.29578f, cam.pitch * 57.29578f);   // (6.48: two runs compare only with the same view)
                            fprintf(f, "GPU ms = what the GPU needs a frame (C3D drawing time + the early kick's lead); saved = baseline - this\n\n");
                            fprintf(f, "%-40s %8s %8s %8s %8s %7s %8s %8s\n", "phase", "GPU ms", "saved", "frame", "CPU", "draws", "tris", "VRAM tri");
                            for (int k = 0; k < kGpuTestCount; ++k) {
                                const GpuTest::Acc& a = gt.acc[k];
                                const double n = a.n ? a.n : 1;
                                fprintf(f, "%-40s %8.2f %8.2f %8.2f %8.2f %7.0f %8.0f %8.0f%s\n", kGpuTestPhases[k].name, a.gpu / n, bg - a.gpu / n,
                                        a.frame / n, a.cpu / n, a.draws / n, a.tris / n, a.vramTris / n, a.moved ? "  (camera moved: not comparable)" : "");
                            }
                            {   // 6.52: the two VRAM phases against each other
                                const GpuTest::Acc* c = nullptr; const GpuTest::Acc* v = nullptr;
                                for (int k = 0; k < kGpuTestCount; ++k) {
                                    if (kGpuTestPhases[k].vram == 1) c = &gt.acc[k];
                                    if (kGpuTestPhases[k].vram == 2) v = &gt.acc[k];
                                }
                                if (c && v && c->n && v->n) {
                                    const double gc = c->gpu / c->n, gv = v->gpu / v->n, tv = v->tris / v->n, vt = v->vramTris / v->n;
                                    fprintf(f, "\nVRAM vertices (6.52): GPU %.2f -> %.2f ms (%+.2f) with %.0f of %.0f triangles (%.0f%%) drawn from VRAM\n",
                                            gc, gv, gv - gc, vt, tv, tv > 0 ? 100.0 * vt / tv : 0.0);
                                    fprintf(f, "  reserve %lu KB (textures moved out for it %lu KB), %lu buffers %lu KB copied, %lu did not fit\n",
                                            (unsigned long)(gt.vram.reserveBytes / 1024), (unsigned long)(gt.vram.movedTexBytes / 1024),
                                            (unsigned long)gt.vram.buffers, (unsigned long)(gt.vram.bytesUsed / 1024), (unsigned long)gt.vram.misses);
                                    fprintf(f, "  the control phase vs the baseline: %+.2f ms - what the textures moved out cost\n", gc - bg);
                                }
                            }
                            fclose(f);
                        }
                        perf::event("GPU test finished (gputest.txt)");
                        if (game) game->notice("GPU test finished: gputest.txt", netMs);
                    }
                }
            }
            if (gt.running) {
                const GpuTestPhase& ph = kGpuTestPhases[gt.phase];
                rs.gpuTestOff = ph.off;
                if (ph.doodads >= 0) rs.doodads = ph.doodads != 0;
                if (ph.creatures >= 0) rs.creatures = ph.creatures != 0;
                if (ph.fog >= 0) rs.fog = ph.fog != 0;
                if (ph.forceLod >= 0) rs.forceLod = ph.forceLod;
                if (ph.effects >= 0) rs.effects = ph.effects;
                if (ph.rangeMul > 0) gtRangeMul = ph.rangeMul;
            }
            streamerGtVram(gt.running ? kGpuTestPhases[gt.phase].vram : 0);   // 6.52 (outside a frame: the eviction waits for the GPU)
        }
        {   // 6.51: the doodad distance: pad.txt, less in the wide mode, the debug key's near / normal / far, the GPU test's phase
            static const float kDetailMul[3] = {25.0f / 45.0f, 1.0f, 80.0f / 45.0f};
            rs.grass = padCfg.grass;
            rs.grassDist = padCfg.grassDist;
            rs.doodadRange = padCfg.doodadRange * (topModeNow == 1 ? padCfg.doodadWide : 1.0f) * kDetailMul[detailIdx] * gtRangeMul;
            // 6.72: shortened in heavy scenes, but not under the PVS file's limit when it held before (the PVS would switch off)
            const float trimmed = rs.doodadRange * autoDetail.doodadMul(), occ = pvs::occRange();
            rs.doodadRange = (occ > 0 && rs.doodadRange >= occ) ? std::max(trimmed, occ) : trimmed;
        }
        rs.fadeIn = padCfg.fadeIn;   // stage 6.11
        rs.staticBatch = padCfg.staticBatch;   // 6.44
        rs.interiorFar = padCfg.interiorFar && !(rs.gpuTestOff & kGtInteriorNear);   // 6.56
        rs.dbgBldg = padCfg.dbgBldg;   // 6.57e
        rs.lodPixels = padCfg.lodPixels;       // 6.47
        rs.wide = topModeNow == 1;
        rs.nowMs = streamerNowMs();
        {   // 6.54: the PVS of the camera's cell (pad.txt 'pvs'; the GPU test's "PVS off" phase)
            // WoWVita: not inside a building - there the portal walk decides what is seen (Undercity is all halls: its city list
            // hid walls and floors of the canals and sewers, whose collision stayed: invisible walls, liquid seen through gaps)
            static bool pvsInside = false;
            const bool inBldg = cameraIndoors(cam.pos) && !pvs::indoorsToo();   // (a dungeon's own file applies indoors)
            if (inBldg != pvsInside) { pvsInside = inBldg; perf::event("PVS: %s", inBldg ? "off (inside a building)" : "on"); }
            const pvs::FrameInfo pf = pvs::frame(cam.pos, cam.drawDist, streamerReadyTiles(),
                                                 padCfg.pvs && !(rs.gpuTestOff & kGtPvsOff) && !loginUi && !inBldg, rs);
            fc.pvsOn = pf.on ? 1 : 0;
            fc.pvsRead = pf.read ? 1 : 0;   // (pvsBldg / pvsFar: counted by the renderer)
        }
        {   // 6.57: the horizon (pad.txt 'hlod': the switch distance; the GPU test's "horizon meshes off" phase) - after the PVS (its stamps)
            const float reach = std::max(cam.drawDist, kHorizons[std::clamp(padCfg.horizon, 0, 2)]);
            // WoWVita: not inside a building - Undercity is one huge building under the ruins: the horizon meshes stood in for its
            // far halls (and the ruins above showed through as flat green and blue)
            static bool hlodInside = false;
            static lodfade::Steady insideSteady;   // (a doorway or an arch did not switch every stand-in off and on)
            const bool inside = insideSteady.step(cameraIndoors(cam.pos), streamerNowMs(), 500);
            if (inside != hlodInside) { hlodInside = inside; perf::event("horizon: %s", inside ? "off (inside a building)" : "on"); }
            const float sw = (loginUi || inside || (rs.gpuTestOff & kGtHlodOff)) ? 0.0f : lodfade::horizonSwitch((float)padCfg.hlod, cam.drawDist);
            rs.hlodSwitch = sw;
            hlod::FrameInfo hf;
            {
                perf::Scope timed(perf::kHorizon);   // (its own column: it was part of prepare's unexplained time)
                hf = hlod::frame(cam.pos, reach, sw, streamerReadyTiles(), rs);
            }
            fc.hlodBlocks = hf.blocks; fc.hlodHidden = hf.hidden; fc.hlodTris = hf.tris + hf.cardTris; fc.hlodTiles = hf.tiles; fc.hlodKB = hf.bytes / 1024;
            {   // WoWVita: building groups in sight (draw distance) that were not drawn last frame, and why (every 5 s while any is
                // missing, and when it ends) - plus whether the ground tiles around the camera are in
                static uint32_t nearLogMs = 0;
                static bool nearWas = false;
                const NearBldgDiag& nd = rendererNearBldgDiag();
                const int missing = nd.loading + nd.closed + nd.ownerClosed + nd.hlod + nd.portal + nd.box + nd.pvs + nd.far;
                const float o = 40.0f;
                const bool tHere = streamerTileReadyAt(cam.pos[0], cam.pos[1]);
                const bool tE = streamerTileReadyAt(cam.pos[0] + o, cam.pos[1]), tW = streamerTileReadyAt(cam.pos[0] - o, cam.pos[1]);
                const bool tN = streamerTileReadyAt(cam.pos[0], cam.pos[1] + o), tS = streamerTileReadyAt(cam.pos[0], cam.pos[1] - o);
                const bool tilesOk = tHere && tE && tW && tN && tS;
                const bool now = missing > 0 || nd.bldgsClosedNear > 0 || !tilesOk;
                const uint32_t nowMs = streamerNowMs();
                if ((now && (!nearWas || (int32_t)(nowMs - nearLogMs) >= 5000)) || (!now && nearWas)) {
                    nearLogMs = nowMs;
                    static const char* kWhy[] = {"still loading", "its building held back (a group still loading)", "its building held back",
                                                 "horizon mesh stands in", "portal walk did not reach it", "inside-only, camera not in its box",
                                                 "city list", "beyond its distance", "off screen"};
                    const StreamStats& ss = streamerStats();
                    if (now)
                        perf::event("buildings in sight (draw distance %.0f yd) at %.1f %.1f %.1f%s: drawn %d, NOT drawn %d - loading %d, held back %d+%d, horizon %d, "
                                    "portal walk %d, box %d, city list %d, distance %d (off screen %d, fine); buildings waiting here %d; "
                                    "nearest missing: model %u at %.1f %.1f %.1f, %.0f yd (%s); ground tiles here %s, E %s W %s N %s S %s (ready %d, "
                                    "loading %d, slots %d/%d, queued reads %d)",
                                    cam.drawDist, cam.pos[0], cam.pos[1], cam.pos[2], rendererCameraInside() ? " (inside)" : "", nd.drawn, missing, nd.loading,
                                    nd.closed, nd.ownerClosed, nd.hlod, nd.portal, nd.box, nd.pvs, nd.far, nd.offscreen, nd.bldgsClosedNear,
                                    (unsigned)nd.exModel, nd.exPos[0], nd.exPos[1], nd.exPos[2], nd.exD, nd.exWhy >= 0 ? kWhy[nd.exWhy] : "-",
                                    tHere ? "in" : "NOT IN", tE ? "in" : "NOT IN", tW ? "in" : "NOT IN", tN ? "in" : "NOT IN", tS ? "in" : "NOT IN",
                                    ss.tilesReady, ss.tilesLoading, ss.slotsUsed, ss.slotsTotal, ss.jobsQueued);
                    else
                        perf::event("buildings in sight: all drawn again (%d)", nd.drawn);
                }
                nearWas = now;
            }
            {   // WoWVita: a far mesh standing in close because its ground tile has not loaded - when, where, and how the loading is
                // doing (once every 5 s while it lasts, and when it ends)
                static uint32_t standInLogMs = 0;
                static bool standInWas = false;
                const uint32_t nowMs = streamerNowMs();
                const bool now = hf.nearStandIns > 0;
                if ((now && (!standInWas || (int32_t)(nowMs - standInLogMs) >= 5000)) || (!now && standInWas)) {
                    standInLogMs = nowMs;
                    const StreamStats& ss = streamerStats();
                    if (now)
                        perf::event("horizon: %u far meshes stand in within %d yd - nearest tile %d_%d at %.0f yd not loaded (tiles ready %d, "
                                    "loading %d, slots %d/%d, queued reads %d, last tile %.0f ms, slowest %.0f ms, tex waiting for memory %d)",
                                    (unsigned)hf.nearStandIns, padCfg.hlod, hf.nearTx, hf.nearTy, hf.nearDist, ss.tilesReady, ss.tilesLoading,
                                    ss.slotsUsed, ss.slotsTotal, ss.jobsQueued, ss.lastTileMs, ss.maxTileMs, ss.texOom);
                    else perf::event("horizon: no far mesh stands in near any more");
                }
                standInWas = now;
            }
        }
        {   // 6.42: the character's room (a yard above the feet) seeds the portal walk too
            const float viewer[3] = {pl[0], pl[1], pl[2] + 1.0f};
            // (the camera is on the character's side of every wall: not for the free camera, an intro, a far sight or the profiler's flight)
            const float head[3] = {pl[0], pl[1], pl[2] + 1.7f};
            const bool sees = rendererCameraInside() && !loginUi && walk && !cinPlay.s && !prof::flying() && hypotf(cam.pos[0] - pl[0], cam.pos[1] - pl[1]) < 20.0f &&
                              cameraInOpen(cam, head);
            rendererSetViewer(loginUi ? nullptr : viewer, sees);
        }
        // Indoor mount restrictions use the player's position, not the camera.
        // Existing packs already carry the interior-only WMO group flag.
        if (online && !loginUi && !loadingWorld && g_login.offlineWorld()) {
            static uint32_t lastIndoorCheck = 0;
            const auto* me = game->selfObject();
            if (me && !me->taxiFlight() &&
                !game->controlGuid() && netMs - lastIndoorCheck >= 250) {
                lastIndoorCheck = netMs;
                const float point[3] = {pl[0], pl[1], pl[2] + 1.0f};
                bool interior = false, exterior = false;
                for (const Tile* tile : streamerReadyTiles()) {
                    for (const Instance& in : tile->instances) {
                        const Model* m = in.model;
                        if (!m || !m->building || !m->h || in.scale <= 0.0f) continue;
                        const float d[3] = {point[0]-in.pos[0], point[1]-in.pos[1], point[2]-in.pos[2]};
                        if (d[0]*d[0]+d[1]*d[1]+d[2]*d[2] > (in.radius+2)*(in.radius+2)) continue;
                        float local[3];
                        wmoportal::unrotate(in.rot, d, local);
                        bool inside = true;
                        for (int k = 0; k < 3; ++k) {
                            local[k] /= in.scale;
                            if (local[k] < m->h->bmin[k] || local[k] > m->h->bmax[k]) inside = false;
                        }
                        if (inside) {
                            if (m->interior) interior = true;
                            else exterior = true;
                        }
                    }
                }
                float ground;
                const bool underground = streamerGroundHeight(point[0], point[1], &ground) && point[2] < ground - 6.0f;
                // A WMO bounding box can cover open streets and courtyards.
                // Require overhead collision as corroboration, not just a group flag.
                float ceiling;
                const bool covered = streamerCeilingAbove(point[0], point[1], point[2], &ceiling);
                // Issue #28 item 1: the whole of every capital city is mountable (Undercity
                // was first: a roofed WMO below terrain). City WMOs mix interior groups,
                // gates, arches and tunnels into their streets, so the group heuristic
                // above refused mounts in patches of Stormwind, Ironforge and Orgrimmar.
                // Resolve the same area hierarchy used by the HUD, but do not use its
                // depth-only fallback here: nearby Tirisfal caves are not city streets.
                uint32_t area = audio::area();
                bool capital = false;
                for (int i = 0; area && area != ~0u && i < 8; ++i) {
                    if (area == 1497 || area == 1519 || area == 1537 ||   // Undercity, Stormwind City, Ironforge
                        area == 1637 || area == 1638 || area == 1657) {   // Orgrimmar, Thunder Bluff, Darnassus
                        capital = true; break;
                    }
                    const uint32_t parent = zoneParentOf(area);
                    if (!parent || parent == area) break;
                    area = parent;
                }
                const bool indoors = !capital && ((interior && !exterior && covered) ||
                                      (underground && !exterior));
                game->noteIndoorState(indoors, netMs);
            }
        }
        const auto* sceneModels=&spellModels;
        if(!buildingModels.empty()){
            combinedModels.assign(spellModels.begin(),spellModels.end());
            combinedModels.insert(combinedModels.end(),buildingModels.begin(),buildingModels.end());
            sceneModels=&combinedModels;
        }
        if (!loginUi && !prof::off(prof::kOffWorld)) rendererPrepare(cam, rs, fc, sceneModels, &creatures);
        perf::mark("C3D_FrameBegin (waiting for the GPU)");
        perf::lap(perf::kPrepare);
#if defined(W3D_COMPAT)
        perf::mark("waiting for the drawing thread");
        compatFinishFrame();   // WoWVita: (before the pacing below: a frame the drawing thread needs long for counts as long)
        perf::lap(perf::kDrawWait);
#endif
        u64 beforeWait = svcGetSystemTick();
        // Stage 6.4: C3D_FRAME_SYNCDRAW waits for a vertical blank before every frame: a frame of 18-20 ms of work then
        // took 33.3 ms (perf log: p50 exactly 33.4 ms for seconds, 30 FPS). Without it only the GPU is waited for; a frame
        // shorter than ~16 ms still waits for the blank (no more than 60 FPS: the screen would get two frames between blanks).
        static u64 lastBegin = 0;
        if (pacer.active()) {
            // 6.71: the frame pacer - begin on a vertical blank, a fixed number of blanks after the last frame began (pacer.hpp)
            const u64 t0 = svcGetSystemTick();
            const float busy = pacedAt ? (float)ticksToMs(t0 - pacedAt) : 0.0f;
            int k = 0;
            u64 t = t0;
            for (int guard = 0; guard < 8; ++guard) {
                gspWaitForVBlank();
                t = svcGetSystemTick();
                k = pacedAt ? (int)lroundf((float)ticksToMs(t - pacedAt) / FramePacer::kPeriodMs) : pacer.interval();
                if (k >= pacer.interval()) break;
            }
            if (pacedAt && pacer.frameDone(k, busy, padCfg.autoDetail && autoDetail.canTrim()))
                perf::event("frame pacer: %s (%.1f ms of work before the wait)", pacer.blanks() == 1 ? "60 FPS" : "30 FPS", busy);
            pacedAt = t;
        } else {
            pacedAt = 0;
            if (padCfg.vsync || (lastBegin && ticksToMs(svcGetSystemTick() - lastBegin) < 15.5)) C3D_FrameSync();
        }
        // Stage 6.7: the wait for the GPU, watched. 6f/6g froze here (perf_stall.txt: "C3D_FrameBegin (waiting for the GPU)")
        // with the early GPU kick on. After 1 s the queue's state goes into the watchdog's mark (how many commands, how many
        // sent to the GPU, how many reported done, which kind is outstanding); after 2.5 s the missing "done" is faked once:
        // if the game goes on, the GPU had finished and an interrupt was lost (logged; the early kick is switched off for the
        // session); if not, the GPU itself hangs.
        {
            const u64 w0 = svcGetSystemTick();
            bool faked = false;
            static char stuck[200];
            while (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
                const double waited = ticksToMs(svcGetSystemTick() - w0);
                gxCmdQueue_s* q = rendererGxQueue();
                if (waited > 1000.0 && q) {
                    const unsigned le = q->lastEntry, ce = q->curEntry, ne = q->numEntries;
                    const unsigned kind = le < ne ? (q->entries[le].data[0] & 0xFF) : 0xFF;
                    static const char* kKind[6] = {"DMA", "command list", "memory fill", "display transfer", "texture copy", "cache flush"};
                    snprintf(stuck, sizeof stuck, "C3D_FrameBegin: GPU queue stuck %.1f s - %u commands, %u sent, %u done, waiting on %s%s", waited / 1000.0,
                             ne, ce, le, kind < 6 ? kKind[kind] : "?", faked ? " (a done was faked: no effect)" : "");
                    perf::mark(stuck);
                    if (waited > 2500.0 && !faked && le < ce) {
                        faked = true;
                        perf::event("%s - faking its done once (early GPU kick %s)", stuck, rs.gpuKick ? "ON" : "off");
                        gxCmdQueueInterrupt(kind == 1 ? GSPGPU_EVENT_P3D : kind == 2 ? GSPGPU_EVENT_PSC0 : GSPGPU_EVENT_PPF);
                    }
                }
                gspWaitForAnyEvent();
            }
            if (faked) {
                perf::event("GPU queue moved again after the faked done: a lost interrupt, not a hung GPU; early GPU kick off for this session");
                g_kickBroken = true;
            }
        }
        crashCheckCmdBuf();   // 6.31
        lastBegin = svcGetSystemTick();
        u64 afterWait = svcGetSystemTick();
        perf::lap(perf::kWait);
        // Stage 6: players' bodies and texture uploads inside the frame - the GX copies queue ahead of this frame's drawing
        // instead of each waiting for the GPU to finish the previous frame (perf log: 15 ms a texture, 20 FPS while a
        // district's textures came in)
        perf::mark("texture uploads");
        streamerUploadTextures();
        perf::lap(perf::kStream);
        perf::mark("portraits");
        if (online && !loginUi && !bench.running) portrait::frame(portraitUnit, portraitGuid, netMs, fc);   // (its own targets)
        const CreatureInstance* directWardrobe = nullptr;
        float directWardrobeTurn = 0.0f;
        {   // UI stage 14: the figure of the character window (only while it is shown; nothing is drawn otherwise)
            static bool dollShown = false;
            static bool dollWasWardrobe = false;
            const bool wardrobe = game && gameUi.wardrobeOpen(*game);
            const bool want = online && !loginUi && !bench.running && game && (gameUi.charSheetOpen(*game) || wardrobe);
            static float wardrobeTurn = 0.0f;
            if (wardrobe) {
                if (held & KEY_L) wardrobeTurn -= dt * 2.0f;
                if (held & KEY_R) wardrobeTurn += dt * 2.0f;
            } else wardrobeTurn = 0.0f;
            if (wardrobe != dollWasWardrobe) portrait::dollForget();
            dollWasWardrobe = wardrobe;
            if (want) {
                const uint64_t guid = wardrobe && gameUi.wardrobeTarget() ? gameUi.wardrobeTarget() : portraitGuid[0];
                const CreatureInstance* unit = guid == portraitGuid[0] ? portraitUnit[0] : nullptr;
                if (!unit) for (const auto& c : creatures) if (c.guid == guid) { unit = &c; break; }
                if (wardrobe) {
                    unit = nullptr; // never substitute the live world appearance while draft assets load
                    for (const auto& c : wardrobeInstances) if (c.guid == guid) { unit = &c; break; }
                    if (!unit) portrait::dollForget();
                }
#if defined(W3D_COMPAT)
                if (wardrobe) {
                    directWardrobe = unit;
                    directWardrobeTurn = wardrobeTurn;
                } else
#endif
                portrait::frameDoll(unit, guid, wardrobeTurn, netMs, fc);
            }
            else if (dollShown) portrait::dollForget();
            dollShown = want;
        }
        perf::lap(perf::kPortrait);
        {
            C3D_RenderTarget* left = topModeNow == 1 ? topWide : top;   // wide: the 400-wide HUD layout is stretched x2 (pixels are half as wide)
            const float slider = topModeNow == 2 ? osGet3DSliderState() : 0.0f;
            const bool stereo = slider > 0.02f && topRight;
            const float iod = slider * 0.30f;   // yards (6.27: stronger, was 0.12); the zero-parallax plane is 5 yd away (render.cpp)
            rs.gpuKick = padCfg.gpuKick && !stereo && !g_kickBroken;   // stage 6.3 (two eyes share the passes' buffers: no early kick)
#if defined(W3D_COMPAT)
            rs.gpuKick = false;   // WoWVita: the early kick is a glFlush mid-frame on vitaGL - no gain, it cost FPS on the Vita
#endif
            // 7.27: FSR-lite. The scene goes into fsrScene's smaller texture and is upscaled to the top screen before the HUD,
            // so the UI stays at 400/800x240. The wide mode doubles the internal width (see fsrUpdate), the 3D mode keeps it.
            #if defined(W3D_COMPAT)
            const bool fsrOn = false;   // WoWVita: the world is drawn at the Vita's own resolution - no FSR upscale
#else
            const bool fsrOn = padCfg.fsr > 0 && fsrScene::ready();
#endif
            const int fsrOutW = topModeNow == 1 ? 800 : 400;
            const u32 clearRgba = loginUi ? 0x05080CFF : rendererClearColor(rs);
            rendererSetOffscreen(fsrOn);   // 7.27: the scene texture is landscape; the screen target is sideways (no tilt)
            for (int eye = 0; eye < (stereo ? 2 : 1); ++eye) {
                C3D_RenderTarget* t = eye == 0 ? left : topRight;
                if (!t) continue;   // (6.49b: no top target after a failed mode switch)
                if (stereo) rendererSetEye(eye == 0 ? -iod : iod);
                if (fsrOn) {   // RGBA8 scene target: the colour is used as it is (no RGB8 shift)
                    C3D_RenderTargetClear(fsrScene::target(), C3D_CLEAR_ALL, clearRgba, 0);
                    fsrScene::beginPass();
                } else {
#if defined(W3D_COMPAT)
                    // WoWVita: the ground shadows' mask (its own target, before the screen's: one switch a frame)
                    if (!loginUi && !stereo && !prof::off(prof::kOffWorld | prof::kOffShadows)) {
                        static int shadowsWas = -1;
                        static uint32_t shadowsLogMs = 0;
                        shadows::build(padCfg.shadows, cam, g_shadowSun, creatures);
                        const int now = shadows::active() ? padCfg.shadows : 0;
                        const uint32_t nowMs = streamerNowMs();
                        if (now != shadowsWas || (now && (int32_t)(nowMs - shadowsLogMs) >= 60000)) {   // (and once a minute while on)
                            shadowsWas = now;
                            shadowsLogMs = nowMs;
                            const shadows::Stats& ss = shadows::stats();
                            perf::event("shadows: %s (level %d, %.0f yd mask, %d units, %d trees, sun k %.2f)", now ? "on" : "off", padCfg.shadows,
                                        ss.size, ss.units, ss.trees, g_shadowSun.k);
                        }
                    }
                    // WoWVita: RGBA as it is (the GL target keeps alpha: the god rays' sky mask starts from the clear's 1)
                    C3D_RenderTargetClear(t, C3D_CLEAR_ALL, loginUi ? topClearColor(clearRgba) : clearRgba, 0);
#else
                    C3D_RenderTargetClear(t, C3D_CLEAR_ALL, topClearColor(clearRgba), 0);
#endif
                    C3D_FrameDrawOn(t);
                }
                if (loginUi) {   // the login screens: their scene, then their frames
                    perf::mark("glue: scene draw");
                    if (glueScene) rendererDrawScene(glueCam, glueFov, glueNear, glueFar, glueModels, &glueCreatures, fc);
                    if (fsrOn) {
                        C3D_FrameDrawOn(t);
                        fsrScene::upscale(t, fsrOutW, kHudH, padCfg.fsr == 1);
                    }
                    perf::lap(perf::kWorld);
                    perf::mark("glue: top screen UI");
                    uiDraw(g_login.glueTop(), kHudW);
                } else {
                    perf::mark("rendererDraw");
                    // WoWVita: the glare and the god rays - the sky mask only while they can show
                    g_rays.glare = padCfg.glare;
                    g_rays.rays = padCfg.godRays;
                    for (int k = 0; k < 3; ++k) g_rays.camPos[k] = cam.pos[k];
                    g_rays.yaw = cam.yaw;
                    g_rays.pitch = cam.pitch;
                    const bool raysNow = !prof::off(prof::kOffWorld | prof::kOffRays) && !fsrOn && !stereo && !rs.underwater && !rendererCameraInside() && godrays::wanted(g_rays);
                    rendererSetSkyMask(raysNow);
                    {
                        static int raysWas = -1;
                        if ((int)raysNow != raysWas) {
                            raysWas = raysNow;
                            perf::event("sun: glare / rays %s (sun strength %.2f, dir %.2f %.2f %.2f)", raysNow ? "on screen" : "off",
                                        g_rays.strength, g_rays.sunDir[0], g_rays.sunDir[1], g_rays.sunDir[2]);
                        }
                    }
                    if (!prof::off(prof::kOffWorld)) rendererDraw(fsrOn ? fsrScene::target() : t, cam, rs, fc, &markers, &creatures, sceneModels);
                    if (raysNow) {
                        perf::mark("god rays");
                        godrays::draw(t, g_rays);
                    }
                    if (fsrOn) {
                        perf::mark("FSR upscale");
                        C3D_FrameDrawOn(t);
                        fsrScene::upscale(t, fsrOutW, kHudH, padCfg.fsr == 1);
                    }
                    perf::mark("HUD draw");
                    perf::lap(perf::kWorld);
                    if (cinPlay.s) {   // 7.04: no HUD over the intro, only how to skip it
                        cineHud.clear();
                        cineHud.textRight(kHudW - 6, kHudH - 16, "A / B: skip", hudRgba(255, 255, 255, 170), true);
                        uiDraw(cineHud, kHudW);
                    } else {
                        uiDraw(hud, hudW(), hudH());
#if defined(W3D_COMPAT)
                        if (directWardrobe && directWardrobe->disp && directWardrobe->disp->ready()) {
                            // Use the actual HUD canvas, not the legacy fixed screen dimensions.
                            const int cw = hudW(), ch = hudH();
                            const int margin = 6, top = 18, bottom = 18;
                            compatWardrobeViewport(margin, top, cw - 2 * margin, ch - top - bottom, cw, ch);
                            const float upright[4] = {1, 0, 0, 1};
                            rendererDrawPortrait(*directWardrobe, upright, fc, true, directWardrobeTurn, (422.0f / 544.0f) * ((cw - 2.0f * margin) / cw) / ((ch - top - bottom) / (float)ch));
                            compatWardrobeViewport(0, 0, 0, 0, 0, 0);
                        }
#endif
                        uiDraw(hudTouch, hudTouchW(), hudTouchH());   // WoWVita
                    }
                }
                if (revisionWarning()) drawRevisionWarning(kHudW, kHudH);
                else if (!mapProblem[0].empty()) drawMapProblem(kHudW, kHudH);   // issue #72
                perf::lap(perf::kHudDraw);
            }
            if (stereo) rendererSetEye(0);
            rendererEndFrame();   // stage 6.4: the prepared visibility goes (every eye has used it)
        }
        perf::mark("touch screen draw");
        if (bottomDirty && bottomT) {   // the touch screen only when its list changed
            C3D_RenderTargetClear(bottomT, C3D_CLEAR_COLOR, 0x080B0EFF, 0);
            C3D_FrameDrawOn(bottomT);
            uiDraw(loginUi ? g_login.glueBottom() : gameUi.screen(), kTouchW);
        }
        perf::lap(perf::kTouchDraw);
        rendererBeforeFrameEnd(fc);   // stage 6.3: after an early kick the last list goes out at once - flush first
        perf::mark("C3D_FrameEnd");
        C3D_FrameEnd(fc.kicks ? GX_CMDLIST_FLUSH : 0);   // (stage 6.8: after a kick the last list must be flushed by GSP, see render.cpp)
        perf::mark("after the frame (UI pages, deferred frees, debug page)");
        uiEndFrame();
        perf::mark("after the frame: streamer (deferred frees)");
        streamerEndFrame();
        perf::mark("between frames");
        perf::lap(perf::kFlush);
        cpuMsLast = ticksToMs((beforeWait - frameStart) + (svcGetSystemTick() - afterWait));
        if (g_login.online() && !loadingWorld && dt > 0 && dt < 0.5f) {   // stage 5.32: FPS and effect costs for report.txt
            ++g_report.worldFrames;
            g_report.worldMs += dt * 1000.0;
            g_report.gpuMs += C3D_GetDrawingTime();
            g_report.slowFrames += dt > 0.0334f;
            if (fc.fxQuads) {
                ++g_report.fxFrames;
                g_report.fxMs += fc.fxMs;
                g_report.fxPeakMs = std::max(g_report.fxPeakMs, fc.fxMs);
                g_report.fxPeakQuads = std::max(g_report.fxPeakQuads, fc.fxQuads);
                g_report.fxPeakParticles = std::max(g_report.fxPeakParticles, fc.fxParticles);
            }
        }

        if (g_gpuTest.running) {   // 6.46: the GPU test - this frame into its phase (after the settling second)
            GpuTest& gt = g_gpuTest;
            const float tPh = (float)ticksToMs(frameStart - gt.phaseStart) / 1000.0f;
            const float dx = cam.pos[0] - gt.cam0[0], dy = cam.pos[1] - gt.cam0[1], dz = cam.pos[2] - gt.cam0[2];
            const bool movedNow = dx * dx + dy * dy + dz * dz > 0.25f || fabsf(cam.yaw - gt.yaw0) > 0.05f;
            if (gt.phase < kGpuTestCount && tPh >= gtSettle(gt.phase)) {
                GpuTest::Acc& a = gt.acc[gt.phase];
                a.vramTris += fc.vramTris;   // 6.52
                a.gpu += C3D_GetDrawingTime() + (fc.kicks ? fc.kickLeadMs : 0.0f);
                a.frame += frameMs;
                a.cpu += cpuMsLast;
                a.draws += fc.drawCalls;
                a.tris += fc.tris;
                ++a.n;
                a.moved |= movedNow;
            }
        }
        if (bench.running && ++bench.warmup > 3) {
            bench.frameMs.push_back(frameMs);
            bench.cpuMs.push_back((float)cpuMsLast);
            bench.gpuMs.push_back(C3D_GetDrawingTime());
            bench.maxTris = std::max(bench.maxTris, fc.tris);
            bench.maxDraws = std::max(bench.maxDraws, fc.drawCalls);
            if (!streamerTileReadyAt(cam.pos[0], cam.pos[1])) bench.missingGroundFrames++;
            bench.minLinearFree = std::min(bench.minLinearFree, (u32)linearSpaceFree());
        }

        // --- HUD (twice a second)
        ++fpsFrames;
        double windowMs = ticksToMs(svcGetSystemTick() - fpsStart);
        const bool gamePage = g_login.online() && gameUi.gamePage();
        if (windowMs >= 500.0 && !loginUi && gamePage) {   // keep the counters running
            fps = (float)(fpsFrames * 1000.0 / windowMs);
            wallUsShown = wallUs / (float)std::max<u32>(1, fpsFrames);
            wallUs = 0;
            fpsFrames = 0;
            fpsStart = svcGetSystemTick();
        } else if (windowMs >= 500.0 && !loginUi) {
            fps = (float)(fpsFrames * 1000.0 / windowMs);
            wallUsShown = wallUs / (float)std::max<u32>(1, fpsFrames);   // walls: microseconds per frame
            wallUs = 0;
            fpsFrames = 0;
            fpsStart = svcGetSystemTick();
            const StreamStats& s = streamerStats();
            int tx = (int)floorf(32.0f - cam.pos[1] / kTileSize), ty = (int)floorf(32.0f - cam.pos[0] / kTileSize);
            printf("\x1b[1;1Hw3dproto  stage 5: world          ");
            printf("\x1b[3;1HFPS %5.1f  CPU %5.2f  GPU %5.2f ms  ", fps, cpuMsLast, C3D_GetDrawingTime());
            printf("\x1b[4;1Htris %6lu draws %4lu binds %3lu     ", (unsigned long)fc.tris, (unsigned long)fc.drawCalls,
                   (unsigned long)fc.texBinds);
            printf("\x1b[5;1Hbatch %3lu wat %3lu dood %4lu bld %3lu ", (unsigned long)fc.visibleBatches,
                   (unsigned long)fc.waterBatches, (unsigned long)fc.visibleInstances, (unsigned long)fc.buildings);
            printf("\x1b[7;1Htile %d_%d  ready %d  loading %d  slots %d/%d  ", tx, ty, s.tilesReady, s.tilesLoading,
                   s.slotsUsed, s.slotsTotal);
            printf("\x1b[8;1Hjobs %3d uploads %3d (%.1f ms) core %d  ", s.jobsQueued, s.uploadsPending,
                   s.uploadMsLastFrame, s.workerCore);
            printf("\x1b[9;1Hloads %lu grd %4.0f full %5.0f wait %3d ", (unsigned long)s.tileLoads, s.lastTileMs,
                   s.lastTileFullMs, s.modelsWaiting);
            printf("\x1b[10;1Hmodels %3d tex %3d crt %2lu/%2d %4.1fms ", s.models, s.textures,
                   (unsigned long)fc.creatures, creatureView.ready(), fc.poseMs);
            printf("\x1b[11;1HVRAM tex %4lu KB  geom %5lu KB      ", (unsigned long)(s.texVram / 1024),
                   (unsigned long)(s.geomBytes / 1024));
            printf("\x1b[12;1Hlinear free %6lu KB  VRAM free %5lu KB ", (unsigned long)(linearSpaceFree() / 1024),
                   (unsigned long)(vramSpaceFree() / 1024));
            printf("\x1b[6;1Hterrain LOD 0/1/2: %3lu/%3lu/%3lu batches  ", (unsigned long)fc.lodBatches[0],
                   (unsigned long)fc.lodBatches[1], (unsigned long)fc.lodBatches[2]);
            printf("\x1b[13;1Hwalls %-7s %4.0fus coll %4luKB%s     ", walk ? (wallHit ? "CONTACT" : "clear") : "off",
                   wallUsShown, (unsigned long)(s.collBytes / 1024), s.collFailed ? " NOMEM" : "");
            static const char* kDetail[3] = {"near", "norm", "far"};
            printf("\x1b[14;1H%s dist %3.0f doodads %-3s %-4s fog %-3s  ",
                   walk ? (g_login.online() && g_login.game().mover.swimming() ? "SWIM " : onFloor ? "FLOOR" : "WALK ") : "FLY  ", cam.drawDist,
                   rs.doodads ? "on" : "off", kDetail[detailIdx], rs.fog ? "on" : "off");
            printf("\x1b[15;1Hfx %3lu prt %3lu glow %3lu %4.1fms sp %2lu ", (unsigned long)fc.fxQuads, (unsigned long)fc.fxParticles,
                   (unsigned long)fc.fxGlows, fc.fxMs, (unsigned long)spellView.active());
            if (spellView.logCount()) {   // 5.35b: the last spell event and what became of it
                static const char* kRes[7] = {"no table", "no visual", "fail", "no caster", "too far", "STARTED", "nothing"};
                const SpellView::EvLog* l = spellView.log(spellView.logCount() - 1);
                printf("\x1b[16;1Hspell %-6lu %s %-5s %3.0fyd %-10s    ", (unsigned long)l->spell, l->self ? "me" : "ot",
                       l->kind == 0 ? "start" : l->kind == 1 ? "go" : "fail", l->dist, kRes[l->result % 7]);
            }

            printf("\x1b[17;1HL-stick move/turn  R-stick look     ");
            printf("\x1b[18;1HL/R down/up  %s fast%s SELECT walk/fly", btnAscii(Btn::B), g_login.online() ? "/jump" : "     ");
            printf("\x1b[19;1H%.3s dist %.5s doodads %s fog %s detail ", btnAscii(Btn::X), btnAscii(Btn::A), btnName(Btn::ZR), btnName(Btn::ZL));
            printf("\x1b[20;1HSTART quit                             ");
            if (g_login.online()) {
                printf("\x1b[22;1HNET %-22.22s %4lu ms %5llu KB ", netNote.c_str(), (unsigned long)g_login.latencyMs(),
                       (unsigned long long)(g_login.bytesReceived() / 1024));
                w3n::GameSession& g = g_login.game();
                const w3n::ObjectStats& os = g.objects.stats;
                printf("\x1b[23;1HOBJ pl %3u npc %3u go %3u  upd %4lu bad %lu  ", (unsigned)g.objects.count(w3n::ObjType::Player),
                       (unsigned)g.objects.count(w3n::ObjType::Unit), (unsigned)g.objects.count(w3n::ObjType::GameObject),
                       (unsigned long)(os.updatePackets + os.compressedPackets), (unsigned long)os.failedPackets);
                printf("\x1b[24;1HMOVE sent %5lu tp %lu run %4.1f %s %s  ", (unsigned long)g.mover.packetsSent,
                       (unsigned long)g.stats.teleports, g.mover.speeds.run, g.mover.rooted() ? "ROOT" : "    ",
                       g_login.logging() ? "LOG" : "   ");
                // nearest units / players
                struct Near { float d; const w3n::WorldObject* o; };
                static std::vector<Near> near;
                near.clear();
                const uint32_t now = g_login.sessionMs();
                for (auto& [guid, o] : g.objects.all()) {
                    if (o.self || !o.hasPos || !o.isUnitLike()) continue;
                    float q[3];
                    o.positionAt(now, q);
                    float d = sqrtf((q[0] - pl[0]) * (q[0] - pl[0]) + (q[1] - pl[1]) * (q[1] - pl[1]) + (q[2] - pl[2]) * (q[2] - pl[2]));
                    near.push_back({d, &o});
                }
                int nn = (int)std::min<size_t>(5, near.size());
                std::partial_sort(near.begin(), near.begin() + nn, near.end(), [](const Near& x, const Near& y) { return x.d < y.d; });
                const Near* nearest = near.data();
                for (int i = 0; i < 5; ++i) {
                    if (i < nn) {
                        const w3n::WorldObject& o = *nearest[i].o;
                        unsigned pct = o.maxHealth() ? (unsigned)(100ull * o.health() / o.maxHealth()) : 0;
                        printf("\x1b[%d;1H%5.1f %-19.19s L%-2lu %3u%%%s      ", 25 + i, nearest[i].d,
                               o.name.empty() ? "..." : o.name.c_str(), (unsigned long)o.level(), pct,
                               o.type == w3n::ObjType::Player ? " P" : "  ");
                    } else {
                        printf("\x1b[%d;1H%-39s", 25 + i, "");
                    }
                }
            }
            else if (g_login.phase() == LoginFlow::Phase::Offline)
                printf("\x1b[22;1HNET offline                              ");
        }

        // --- stage 6: the perf log (perf.csv a row a second, perf_events.txt)
        perf::endFrame(fc);
        if (perf::due()) {
            perf::Context pc;
            pc.phase = bench.running ? "bench" : loginUi ? "login" : loadingWorld ? "loading" : portal.active() ? "portal" :
                       online ? "world" : "offline";
            pc.map = curMap;
            pc.tileX = (int)floorf(32.0f - cam.pos[1] / kTileSize);
            pc.tileY = (int)floorf(32.0f - cam.pos[0] / kTileSize);
            memcpy(pc.pos, walk && online ? pl : cam.pos, sizeof pc.pos);
            pc.yaw = cam.yaw;
            pc.pitch = cam.pitch;
            const bool swimming = online && game->mover.swimming();
            pc.move = !walk ? "fly" : wasServerMove ? "spline" : ride.guid ? "ship" : swimming ? "swim" : onFloor ? "floor" : "walk";
            pc.drawDist = cam.drawDist;
            pc.doodadRange = rs.doodadRange;
            pc.doodads = rs.doodads;
            pc.fog = rs.fog;
            pc.underwater = rs.underwater;
            pc.effects = rs.effects;
            {
                static const int kCrowd[4] = {10, 20, 40, (int)(kMaxCreatures + kMaxFar)};   // All: the collection maximum
                pc.crowdCap = kCrowd[std::clamp(padCfg.crowd, 0, 3)];
            }
            pc.topMode = topModeNow;
            pc.scheme = padCfg.scheme == PadScheme::Old3DS ? 1 : 0;
            pc.slider = osGet3DSliderState();
            pc.stereo = topModeNow == 2 && topRight && pc.slider > 0.02f;
            pc.gpuKick = padCfg.gpuKick;
            {
                const compat::cpu::Status cs = compat::cpu::status();
                pc.cpu4Available = cs.available; pc.cpu4Enabled = cs.enabled; pc.cpu4Utilized = cs.utilized;
            }
            pc.vsync = padCfg.vsync;
            pc.fadeIn = padCfg.fadeIn;
            pc.unitsSeen = (int)seen.size();
            pc.unitsDrawn = (int)creatures.size();
            pc.unitsReady = creatureView.ready();
            pc.unitsTracked = creatureView.tracked();
            pc.markers = (int)markers.size();
            pc.spellActive = (int)spellView.active();
            pc.spellModels = (int)spellView.models();
            pc.auras = (int)spellView.lasting().auras();
            pc.channels = (int)spellView.lasting().channels();
            pc.online = online;
            if (online) {
                const w3n::WorldClient& wc = g_login.worldClient();
                pc.netBytesIn = wc.bytesReceived();
                pc.netBytesOut = wc.bytesSent();
                pc.netPacketsIn = wc.packetsReceived();
                pc.netPacketsOut = wc.packetsSent();
                pc.netPending = (uint32_t)wc.pendingBytes();
                pc.latencyMs = g_login.latencyMs();
                pc.pongs = wc.pongs();
                pc.objects = (uint32_t)game->objects.all().size();
                pc.players = (uint32_t)game->objects.count(w3n::ObjType::Player);
                pc.units = (uint32_t)game->objects.count(w3n::ObjType::Unit);
                pc.gameObjects = (uint32_t)game->objects.count(w3n::ObjType::GameObject);
                const w3n::ObjectStats& os = game->objects.stats;
                pc.updatePackets = (uint32_t)(os.updatePackets + os.compressedPackets);
                pc.updateFailed = (uint32_t)os.failedPackets;
                pc.monsterMoves = (uint32_t)os.monsterMoves;
                pc.moveSent = (uint32_t)game->mover.packetsSent;
                pc.inCombat = game->inCombat();
            }
            // VRAM the main loop holds: the top target (colour + depth), the touch screen's, 800x240 / the right eye, the
            // reserve for the other modes, the two portraits (colour + depth24)
            pc.vramTargets = (top ? 240 * 400 * TOP_BYTES_PER_PIXEL : 0) + (bottomT ? 240 * 320 * 4 : 0) + (topWide ? 240 * 800 * TOP_BYTES_PER_PIXEL : 0) +
                             (topRight ? 240 * 400 * TOP_BYTES_PER_PIXEL : 0);
            pc.vramReserve = 0;   // (stage 6.5: no reserve any more)
            pc.vramPortraits = portrait::vramBytes();   // 6.98: what is really held (was the full size even when off)
            pc.cmdBufBytes = C3D_DEFAULT_CMDBUF_SIZE * 8;
            perf::second(pc);
            if (const int repairs = compat::cpu::reverify())   // WoWVita: masks drifted (suspend/resume?): repaired, verified
                perf::event("cpu: affinity reverify repaired %d thread mask(s)", repairs);
#if defined(W3D_COMPAT)
            {   // Lite hotfix: the touch panel's state once a minute (platform_vita.cpp), for "the touch screen went dead"
                static int touchDiagAge = 0;
                if (++touchDiagAge >= 60) {
                    touchDiagAge = 0;
                    char tb[256];
                    if (compatTouchDiag(tb, sizeof tb) > 0)
                        perf::event("%s; layout %d panel %d", tb, compatLayoutMode(), compatPanelIsOpen());
                }
            }
#endif
        }
    }

    perf::event("streamer: %s", streamerIoStatus());   // WoWVita: the reads of the session
    perf::event("quit");
    if (g_login.online()) saveTransportCache(&g_login.game());   // 7.28: where the ships were, for the next session
    perf::shutdown();
    writeReport(bench.frameMs.empty() ? nullptr : &bench, cam.drawDist, rs);
    g_login.shutdown();
    creatureView.clear(); wardrobeView.clear(); wardrobeInstances.clear(); wardrobeSeen.clear();
    spellView.clear();
    spellModels.clear();
    streamerShutdown();
    audio::shutdown();
    portrait::shutdown();
    uiRenderShutdown();
    fsrScene::shutdown();
    rendererShutdown();
    C3D_Fini();
    romfsExit();
    gfxExit();
    return 0;
}
