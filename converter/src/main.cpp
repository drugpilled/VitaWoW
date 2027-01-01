// w3dconv — offline converter: WoW 1.12 loose files -> W3DP pack for the 3DS client.
#include "conv.h"
#include "w3d_pack_reader.hpp"   // w3dFileSize64 (packs pass 2 GiB)
#include "casc_source.h"

#include <chrono>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

using namespace w3d;

// 7.16: --list-locales order (the same labels the GUI shows).
static const char* const kLocaleOrder[] = {"enUS", "enGB", "koKR", "frFR", "deDE", "zhCN", "zhTW", "esES", "esMX", "ruRU", "ptBR"};

static void usage() {
    std::puts(
        "usage:\n"
        "  w3dconv --data <WoW Data dir with .MPQ, or extracted dir> [--map Azeroth] [--tile 32 48] [-o out.w3dp] [options]\n"
        "  w3dconv --synthetic [--tiles 31 47 33 49] [-o synth.w3dp] [options]\n"
        "  w3dconv --info <pack.w3dp>\n"
        "  w3dconv --data <dir> --ui [-o ui.w3dp] [ui options]   interface pack: icons, skin, fonts, maps (+ text files)\n"
        "  w3dconv --data <dir> --sound [-o sound] [--sound-events F] [--no-music] [--no-ambience] [--no-areas]\n"
        "                        [--no-world-sounds] [--sound-variants N]\n"
        "                        sounds: interface + events (sfx.w3ds), zone music, ambience, zone grid\n"
        "options:\n"
        "  --game-version V      which game the source data is, stamped into every pack: classic (1.12.1, default)\n"
        "                        or wrath (3.3.5a). The client uses the stamp to run the right game version, and\n"
        "                        --all without -o writes into a folder named after it (classic/ or wrath/),\n"
        "                        ready to drop into ux0:data/wowvita/ as-is. An explicit -o is used as given.\n"
        "  --locale CODE         game language of the DBC texts and the Data/<CODE>/ archives (default enUS):\n"
        "                        enUS, koKR, frFR, deDE, zhCN, zhTW, esES, esMX, ruRU (fan client; enGB = enUS),\n"
        "                        ptBR (no 1.12 DBC column: base column + Data/ptBR, announced to the server)\n"
        "  --tiles X0 Y0 X1 Y1   convert a rectangle of tiles into one pack (streaming test)\n"
        "  --grid 9|5|3          terrain vertices per chunk edge (default 9)\n"
        "  --terrain-tex N       max terrain texture size (default 256; 3DS 64)\n"
        "  --model-tex N         max model texture size (default 128; 3DS 64)\n"
        "  --3ds-textures        the 3DS texture sizes (terrain 64, models 64, buildings 128, creatures 128): smaller, blurrier packs\n"
        "  --format etc1|rgb565|dxt  texture format (default etc1; alpha -> etc1a4/rgba4). dxt: Vita only - WoW's DXT\n"
        "                        textures kept as they are (no re-encoding), others DXT1 / DXT5\n"
        "  --vita                Vita-only pack: --format dxt (WoW's own textures, transparency kept), the usual texture\n"
        "                        sizes, triangles models 800 / creatures 1500 / players 5000 / items 400 / building\n"
        "                        groups 4500 (later options override these; bigger textures can fill the GPU memory)\n"
        "  --max-tris N          triangle budget per model (default 400)\n"
        "  --draw-error YD       how far a simplified model's floors may move from their exact shape (default 0.15; 0 = 2% of its size)\n"
        "  --wall-error YD       the same for its walls, roofs and the rest (default 0.5; 0 = as --draw-error)\n"
        "  --wmo-lod-error A,B   yards a building's LOD 1 / 2 may lie from its full mesh (default 0.2,0.6; 0 = by share as models)\n"
        "  --wmo-lod-lock        a building's LOD levels keep every open border (no gap between pieces, little simplification)\n"
        "  --wmo-chunk YD        cut outside WMO groups wider than 1.5x this into pieces of about this size (default 64; 0 = off)\n"
        "  --max-doodads N       limit doodad placements (default all; synthetic 600)\n"
        "  --synthetic-variety N with --synthetic: N distinct models and textures per tile (streaming tests)\n"
        "  --no-wmo              skip buildings (WMO)\n"
        "  --no-wmo-doodads      buildings without the models placed inside them\n"
        "  --wmo-exterior-only   drop interior-only WMO groups\n"
        "  --wmo-tex N           max WMO texture size (default 256; 3DS 128)\n"
        "  --wmo-tris N          triangle budget per WMO group (default 3000, 0 = all)\n"
        "  --dump-placements F   write every building group / doodad placement to text file F\n"
        "  --tex-quality Q       ETC1 encoder: low (default, fast), medium (~14x slower, +0.3 dB), high\n"
        "  --no-floors           no COLL entries at all (walking ignores building floors and walls)\n"
        "  --no-walls            COLL with floors only (walking passes through walls)\n"
        "  --no-doodad-coll      no collision of doodads (fences, tree trunks, model bridges)\n"
        "  --no-fx               no particle emitters and lamp glows on doodads (stage 5.32)\n"
        "  --no-portals          WMO interiors without portals (as before 6.42: every interior group near the camera is drawn)\n"
        "  --no-uv-anim          doodad textures stand still (no M2 texture transforms: lava, falls, portals; 6.41)\n"
        "  --no-spell-fx         no spell effects with the creatures (stage 5.33)\n"
        "  --explain-spell L     print the Spell -> SpellVisual -> Kit -> EffectName chain of these spell ids (comma list)\n"
        "  --spell-fx            only the spell effects into -o pack (normally with the creatures / --all)\n"
        "  --extras              only what an older pack lacks: grass (map<ID>x.w3dp) and animated sky models (commonx.w3dp), sky.txt\n"
        "  --update-creatures    small reconvert (revision 23 -> 24): only the creature models whose baked animation\n"
        "                        variation changed, as commonu-creatures.w3dp, an update overlay for revision-23 packs\n"
        "  --update-grass        small reconvert (revision 25 -> 26): only Azeroth's grass (Silverpine filter), as\n"
        "                        map<ID>u-grass.w3dp + commonu-grass.w3dp, a pair of overlays for revision-25 packs\n"
        "  --update-plants       small reconvert (revision 26 -> 27): every map's grass (the right plants), as\n"
        "                        map<ID>u-plants.w3dp + commonu-plants.w3dp, a set of overlays for revision-26 packs\n"
        "  --update-water        small reconvert (revision 27 -> 28): the water's colours over the day and its opacity,\n"
        "                        as commonu-water.w3dp, an update overlay for revision-27 packs\n"
        "  --update-spells       small reconvert (revision 28 -> 29): only what spells look like, as commonu-spells.w3dp,\n"
        "                        an update overlay for revision-28 packs\n"
        "  --update-transports   small reconvert (revision 30 -> 31): the decks and walls of ships, zeppelins and trams, as\n"
        "                        commonu-transports.w3dp, an update overlay for revision-30 packs\n"
        "  --update-nav          small reconvert (revision 29 -> 30): the walking map offline creatures path on, as\n"
        "                        map<ID>u-nav.w3dp, made from your converted packs (--packs <folder with map*.w3dp>, no --data)\n"
        "  --from-revision N     with one of the updates above: must be that update's exact base revision\n"
        "                        (23 / 25 / 26 / 27 / 28); anything else is refused, an overlay credits only its own revision\n"
        "  --skybox              only the sky models (LightSkybox.dbc) into -o pack (normally with the creatures / --all)\n"
        "  --doodad-coll-tris N  collision triangle budget per doodad model (default 0 = all; 96 was the limit before 6.18)\n"
        "  --no-exact-ground     no GRND entries (the ground to walk on = the old 129x129 grid of the drawn corners)\n"
        "  --no-terrain-centers  do not draw the centre vertices (cheaper; the walker then sinks up to ~1 yd on rough ground)\n"
        "  --terrain-centers     (default since 6.19b) draw the centre vertex of every ground square too (the shape the walker stands on; +50% LOD 0 triangles)\n"
        "  --world               every tile of the map (0..63; missing ones are skipped), big packs go through a spill file\n"
        "  --creatures           add creature displays + skinned animated models (all of CreatureDisplayInfo)\n"
        "  --creature-displays L only these display ids (comma list), implies --creatures\n"
        "  --audit-wmo           read-only scan of every building (WMO) in the game files with the doodad / colour / lamp readers; no -o\n"
        "  --audit-collision [S] read-only scan of every building's collision faces: walkable-slope faces the MOPY filter drops\n"
        "                        (optional path substring S, e.g. orgrimmar); no conversion, no -o\n"
        "  --inspect-human-outfits  read-only Vanilla human male outfit and geoset report\n"
        "  --players             player race models + body texture layers (CharSections) for other players\n"
        "  --dungeons            every instance map of Map.dbc that is only a WDT with one building: map<ID>.w3dp into the folder of -o\n"
        "  --gameobjects [L]     models of ordinary game objects (pumpkins, banners, chests ...); L = path keywords, empty: all\n"
        "  --transports          ship and zeppelin models (GameObjectDisplayInfo) + transports.txt (paths, decks)\n"
        "  --transport-filter L  model path keywords of transports (default transport,zeppelin,ship,boat,elevator,subway,tram)\n"
        "  --default-objects L   with --creatures every game object model comes along (6.12); L = path keywords to keep only\n"
        "                        those (e.g. chest,herb,mineral,vein,mailbox,sign,door,gate - the old compact set; the log says the size)\n"
        "  --no-default-objects  leave that set out (only --gameobjects adds object models)\n"
        "  --no-items            players without worn items (armour on the body, helmets, shoulders, weapons)\n"
        "  --item-tris N         triangle budget per item model (default 300)\n"
        "  --item-tex N          max texture size of item models (default 128)\n"
        "  --creature-tex N      max creature texture size (default 256; 3DS 128)\n"
        "  --creature-tris N     triangle budget per creature model (default 800)\n"
        "  --player-tris N       triangle budget per character (race) model, all geosets together (default 3500)\n"
        "  --creature-anim-kb N  animation budget per creature model, KB (default 320; 0 = every animation)\n"
        "  --player-anim-kb N    animation budget per race model, KB (default 900)\n"
        "  --water-tex N         max size of a liquid texture frame (default 128)\n"
        "  --water-frames N      animation frames of each liquid, 1..30 (default 30; fewer = less memory)\n"
        "  --water-tint F        0..1 how much the Light.dbc water colour tints the texture (default: by the texture)\n"
        "  --no-wmo-water        leave out the liquids of buildings (canals, fountains, dungeon pools)\n"
        "  --texts-only          only write spells.txt and factions.txt next to -o (seconds, no tiles)\n"
        "  --list-locales        print the game languages this client really has (for the GUI), one code per line\n"
        "  --offline-texts F     copy bundled open-source offline translations F (offline_texts_<locale>.ltxtz)\n"
        "                        to -o, for --locale; missing F warns and succeeds, wrong language fails\n"
        "  --all                 EVERYTHING in one run into the folder of -o: ui.w3dp + texts, sound/, every map of Map.dbc\n"
        "                        (map<ID>.w3dp with the tiles only) and ONE shared asset pool common.w3dp (+ common1.w3dp ...)\n"
        "                        with all textures, models, buildings, creatures, players, items, ships (each stored once)\n"
        "  --maps L              with --all: only these Map.dbc ids (comma list; default all but test maps 13,25,29,42,169,451)\n"
        "  --no-ui / --no-sound-step   with --all: leave out the interface pack / the sound\n"
        "  --pool-part-mb N      with --all: pool part size (default 3900: FAT32 files stay below 4 GB)\n"
        "  -v                    verbose\n"
        "ui options:\n"
        "  --ui-skin F           sprite list (default: built in, same as ui_skin.txt)\n"
        "  --ui-font F           TTF for the normal / large text (default: the client's Fonts\\FRIZQT__.TTF)\n"
        "  --ui-font-fallback F  TTF for glyphs the font lacks, e.g. Cyrillic (repeatable; system Arial tried last)\n"
        "  --ui-font-small F     TTF for the small text (default: the 3DS built-in font)\n"
        "  --ui-font-sizes S N L pixel sizes (default 9 12 16)\n"
        "  --ui-icon N           icon size in the atlas, 16..64 (default 40)\n"
        "  --ui-font-scale N     render the fonts N times larger for sharp text on the Vita (default 3; 1 = 3DS fonts)\n"
        "  --ui-map-width N      map picture width (default 384)\n"
        "  --ui-no-maps / --ui-no-icons\n"
        "  --ui-maps-only        only the maps + loading screens, for -o ui_maps.w3dp next to ui.w3dp (the game lays it over the maps\n"
        "                        of ui.w3dp): update the maps without converting anything else");
}

static bool pow2ok(int v) { return v >= 8 && v <= 1024 && (v & (v - 1)) == 0; }

int main(int argc, char** argv) {
    w3d::installCrashGuard();
    Options o;
    std::string info;
    bool textsOnly = false, uiMode = false, soundMode = false, spellFxMode = false, skyboxMode = false, extrasMode = false, listLocales = false;
    bool updateCreaturesMode = false, updateGrassMode = false, updatePlantsMode = false, updateWaterMode = false, updateSpellsMode = false, updateTransportsMode = false;
    bool updateNavMode = false;
    std::string navPacks;
    std::string offlineTextsSrc;
    uint32_t fromRevision = 0;   // 0 = the update's own exact base revision (set after parsing); a given value must match it
    bool inspectOutfits = false, auditWmo = false, auditColl = false;
    std::string auditCollFilter;
    std::vector<uint32_t> explainIds;
    SoundOptions so;
    UiOptions uo;
    AllOptions ao;
    bool allMode = false;
    std::string cascDir, wdtNames;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&]() -> const char* {
            if (i + 1 >= argc) { usage(); std::exit(1); }
            return argv[++i];
        };
        if (a == "--data") o.dataDir = next();
        else if (a == "--game-version") {
            const std::string v = next();
            if (v == "classic") o.gameVersion = W3D_GAME_CLASSIC;
            else if (v == "wrath") o.gameVersion = W3D_GAME_WRATH;
            else { std::fprintf(stderr, "--game-version must be classic or wrath\n"); return 1; }
        }
        else if (a == "--locale") o.locale = next();
        else if (a == "--casc") cascDir = next();
        else if (a == "--wdt-names") wdtNames = next();
        else if (a == "--map") o.map = next();
        else if (a == "--tile") {
            o.tileX0 = o.tileX1 = std::atoi(next());
            o.tileY0 = o.tileY1 = std::atoi(next());
        } else if (a == "--tiles") {
            o.tileX0 = std::atoi(next()); o.tileY0 = std::atoi(next());
            o.tileX1 = std::atoi(next()); o.tileY1 = std::atoi(next());
            if (o.tileX0 > o.tileX1) std::swap(o.tileX0, o.tileX1);
            if (o.tileY0 > o.tileY1) std::swap(o.tileY0, o.tileY1);
        }
        else if (a == "--world") { o.tileX0 = o.tileY0 = 0; o.tileX1 = o.tileY1 = 63; }
        else if (a == "-o") { o.out = next(); if (o.out.empty()) { std::fprintf(stderr, "-o needs a non-empty output path\n"); return 1; } }
        else if (a == "--grid") o.grid = std::atoi(next());
        else if (a == "--terrain-tex") o.terrainTex = std::atoi(next());
        else if (a == "--vita") {   // WoWVita: packs for the Vita only - DXT textures at WoW's own sizes, finer meshes
            o.texFormat = W3D_TEX_DXT1;
            // (build 6 test: 512 textures filled vitaGL's memory - the sizes stay the ones the Vita has run with; DXT itself is
            // no bigger than ETC1 and half or less of the decoded ETC1A4 / RGBA4 it replaces for transparent textures)
            o.terrainTex = 256; o.modelTex = 128; o.wmoTex = 256; o.creatureTex = 256; o.itemTex = 128;
            o.maxModelTris = 800; o.creatureTris = 1500; o.playerTris = 5000; o.itemModelTris = 400; o.wmoGroupTris = 4500;
        }
        else if (a == "--3ds-textures") { o.terrainTex = 64; o.modelTex = 64; o.wmoTex = 128; o.creatureTex = 128; }
        else if (a == "--model-tex") o.modelTex = std::atoi(next());
        else if (a == "--tex-quality") {
            std::string q = next();
            setEtcQuality(q == "high" ? 2 : q == "medium" ? 1 : 0);
        }
        else if (a == "--format") {
            std::string f = next();
            if (f == "etc1") o.texFormat = W3D_TEX_ETC1;
            else if (f == "rgb565") o.texFormat = W3D_TEX_RGB565;
            else if (f == "dxt") o.texFormat = W3D_TEX_DXT1;   // WoWVita: DXT1 / DXT5 (alpha), DXT BLPs kept as they are
            else { usage(); return 1; }
        }
        else if (a == "--max-tris") o.maxModelTris = std::atoi(next());
        else if (a == "--max-doodads") o.maxDoodads = std::atoi(next());
        else if (a == "--synthetic-variety") o.syntheticVariety = std::atoi(next());
        else if (a == "--no-wmo") o.noWmo = true;
        else if (a == "--no-grass") o.noGrass = true;
        else if (a == "--no-wmo-doodads") o.noWmoDoodads = true;
        else if (a == "--wmo-exterior-only") o.wmoExteriorOnly = true;
        else if (a == "--wmo-tex") o.wmoTex = std::atoi(next());
        else if (a == "--wmo-tris") o.wmoGroupTris = std::atoi(next());
        else if (a == "--draw-error") o.drawMaxError = (float)std::atof(next());
        else if (a == "--wall-error") o.drawWallError = (float)std::atof(next());
        else if (a == "--wmo-lod-lock") o.wmoLodLockBorder = true;
        else if (a == "--wmo-chunk") o.wmoChunk = (float)std::atof(next());
        else if (a == "--wmo-chunk-min") o.wmoChunkMinTris = std::max(1, std::atoi(next()));
        else if (a == "--wmo-lod-error") {
            float e1 = 0, e2 = 0;
            const char* v = next();
            const int got = std::sscanf(v, "%f,%f", &e1, &e2);
            o.wmoLodError[0] = got >= 1 ? std::max(0.0f, e1) : 0.0f;
            o.wmoLodError[1] = got >= 2 ? std::max(o.wmoLodError[0], e2) : 3.0f * o.wmoLodError[0];
        }
        else if (a == "--dump-placements") o.dumpPlacements = next();
        else if (a == "--dump-wmo") o.dumpWmo = next();
        else if (a == "--no-floors") o.noFloors = true;
        else if (a == "--no-walls") o.noWalls = true;
        else if (a == "--no-doodad-coll") o.noDoodadColl = true;
        else if (a == "--no-fx") o.noFx = true;
        else if (a == "--no-uv-anim") o.noUvAnim = true;
        else if (a == "--no-portals") o.noPortals = true;
        else if (a == "--no-spell-fx") o.spellFx = false;
        else if (a == "--doodad-coll-tris") o.doodadCollTris = std::atoi(next());
        else if (a == "--no-exact-ground") o.exactGround = false;
        else if (a == "--no-far-lod") o.noFarLod = true;
        else if (a == "--no-far-objects") o.noFarObjects = true;
        else if (a == "--far-obj-min") o.farObjMin = (float)std::atof(next());
        else if (a == "--far-obj-tris") o.farObjTris = std::max(12, std::atoi(next()));
        else if (a == "--no-sun-shadows") o.sunShadows = false;   // WoWVita
        else if (a == "--ground-shadows" && i + 1 < argc) o.groundShadows = std::clamp((float)std::atof(argv[++i]), 0.0f, 0.9f);   // WoWVita
        else if (a == "--terrain-centers") o.terrainCenters = true;
        else if (a == "--no-terrain-centers") o.terrainCenters = false;
        else if (a == "--creatures") o.creatures = true;
        else if (a == "--inspect-human-outfits") inspectOutfits = true;
        else if (a == "--audit-wmo") auditWmo = true;
        else if (a == "--audit-collision") { auditColl = true; if (i + 1 < argc && argv[i + 1][0] != '-') auditCollFilter = argv[++i]; }
        else if (a == "--players") o.players = true;
        else if (a == "--no-items") o.noItems = true;
        else if (a == "--transports") o.transports = true;
        else if (a == "--dungeons") o.dungeons = true;
        else if (a == "--gameobjects") {
            o.gameobjects = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') o.goFilter = argv[++i];
        }
        else if (a == "--transport-filter") { o.transports = true; o.transportFilter = next(); }
        else if (a == "--default-objects") { o.defaultObjects = true; o.defaultObjectWords = next(); }
        else if (a == "--no-default-objects") o.defaultObjects = false;
        else if (a == "--item-tris") o.itemModelTris = std::atoi(next());
        else if (a == "--item-tex") o.itemTex = std::atoi(next());
        else if (a == "--creature-displays") { o.creatures = true; o.creatureDisplays = next(); }
        else if (a == "--creature-tex") o.creatureTex = std::atoi(next());
        else if (a == "--creature-tris") o.creatureTris = std::atoi(next());
        else if (a == "--player-tris") o.playerTris = std::atoi(next());
        else if (a == "--creature-anim-kb") o.creatureAnimKb = std::atoi(next());
        else if (a == "--player-anim-kb") o.playerAnimKb = std::atoi(next());
        else if (a == "--synthetic") o.synthetic = true;
        else if (a == "--all") allMode = true;
        else if (a == "--maps") {
            std::string l = next();
            for (size_t p = 0; p < l.size();) {
                size_t q = l.find(',', p);
                if (q == std::string::npos) q = l.size();
                if (q > p) ao.maps.insert((uint32_t)std::strtoul(l.substr(p, q - p).c_str(), nullptr, 10));
                p = q + 1;
            }
        }
        else if (a == "--no-ui") ao.ui = false;
        else if (a == "--no-sound-step") ao.sound = false;
        else if (a == "--pool-part-mb") ao.partBytes = (uint64_t)std::max(1, std::atoi(next())) << 20;
        else if (a == "--pool-part-kb") ao.partBytes = (uint64_t)std::max(16, std::atoi(next())) << 10;   // tests
        else if (a == "--water-tex") o.waterTex = std::atoi(next());
        else if (a == "--water-frames") o.waterFrames = std::max(1, std::min(30, std::atoi(next())));
        else if (a == "--water-tint") o.waterTint = (float)std::atof(next());
        else if (a == "--no-wmo-water") o.noWmoWater = true;
        else if (a == "--info") info = next();
        else if (a == "--texts-only") textsOnly = true;
        else if (a == "--list-locales") listLocales = true;
        else if (a == "--offline-texts") offlineTextsSrc = next();
        else if (a == "--ui") uiMode = true;
        else if (a == "--sound") soundMode = true;
        else if (a == "--spell-fx") spellFxMode = true;
        else if (a == "--skybox") skyboxMode = true;
        else if (a == "--extras") extrasMode = true;
        else if (a == "--update-creatures") updateCreaturesMode = true;
        else if (a == "--update-grass") updateGrassMode = true;
        else if (a == "--update-nav") updateNavMode = true;
        else if (a == "--packs") navPacks = next();
        else if (a == "--update-plants") updatePlantsMode = true;
        else if (a == "--update-water") updateWaterMode = true;
        else if (a == "--update-spells") updateSpellsMode = true;
        else if (a == "--update-transports") updateTransportsMode = true;
        else if (a == "--from-revision") { const char* s = next(); char* e = nullptr; const long v = std::strtol(s, &e, 10); if (!e || *e || v < 1 || v > 10000) { std::fprintf(stderr, "--from-revision must be a data revision number\n"); return 1; } fromRevision = (uint32_t)v; }
        else if (a == "--explain-spell") {   // 5.35f: comma list of Spell.dbc ids
            for (const char* q = next(); *q;) {
                char* e = nullptr;
                const unsigned long v = std::strtoul(q, &e, 10);
                if (e == q) break;
                explainIds.push_back((uint32_t)v);
                q = *e == ',' ? e + 1 : e;
            }
        }
        else if (a == "--sound-events") so.eventsFile = next();
        else if (a == "--no-music") so.music = false;
        else if (a == "--no-ambience") so.ambience = false;
        else if (a == "--no-areas") so.areas = false;
        else if (a == "--no-world-sounds") so.world = false;
        else if (a == "--sound-max-sec") so.worldMaxSec = std::max(1, std::min(60, std::atoi(next())));
        else if (a == "--sound-variants") so.worldVariants = std::max(1, std::min(10, std::atoi(next())));
        else if (a == "--ui-skin") uo.skinConfig = next();
        else if (a == "--consoleport") uo.consolePort = next();
        else if (a == "--ui-font") uo.font = next();
        else if (a == "--ui-font-fallback") uo.fallbackFonts.push_back(next());
        else if (a == "--ui-font-small") uo.fontSmall = next();
        else if (a == "--ui-font-sizes") { uo.smallPx = std::atoi(next()); uo.normalPx = std::atoi(next()); uo.largePx = std::atoi(next()); }
        else if (a == "--ui-icon") uo.iconSize = std::atoi(next());
        else if (a == "--ui-font-scale") uo.fontScale = std::atoi(next());   // WoWVita: 1 = the 3DS fonts, 3 = HD (default)
        else if (a == "--ui-map-width") uo.mapWidth = std::atoi(next());
        else if (a == "--ui-no-maps") uo.maps = false;
        else if (a == "--ui-no-icons") uo.icons = false;
        else if (a == "--ui-maps-only") { uo.mapsOnly = true; uo.icons = false; }
        else if (a == "-v") o.verbose = true;
        else { usage(); return 1; }
    }
    if ((int)updateCreaturesMode + (int)updateGrassMode + (int)updatePlantsMode + (int)updateWaterMode +
            (int)updateSpellsMode + (int)updateNavMode + (int)updateTransportsMode > 1) {
        std::fputs("--update-creatures, --update-grass, --update-plants, --update-water, --update-spells, --update-transports and --update-nav are separate small updates; run one at a time\n", stderr);
        return 1;
    }
    if (updateNavMode) {   // needs no game data: the walking map is made from the converted map packs
        if (fromRevision && fromRevision != W3D_UPDATE_NAV_FROM_REVISION) {
            std::fprintf(stderr, "--from-revision %u refused: this update applies on exactly revision %u data\n", fromRevision,
                         (unsigned)W3D_UPDATE_NAV_FROM_REVISION);
            return 1;
        }
        fromRevision = W3D_UPDATE_NAV_FROM_REVISION;
    }
    if (updateCreaturesMode || updateGrassMode || updatePlantsMode || updateWaterMode || updateSpellsMode || updateTransportsMode) {
        const char* option = updateCreaturesMode ? "--update-creatures" : updateGrassMode ? "--update-grass"
                           : updatePlantsMode ? "--update-plants" : updateWaterMode ? "--update-water" : updateTransportsMode ? "--update-transports" : "--update-spells";
        // Each small update contains exactly one revision step and is stamped with it, whatever
        // the current revision is. --from-revision may restate that step, never widen it: a
        // wider span would credit revisions the overlay does not contain.
        const uint32_t exactFrom = updateCreaturesMode ? W3D_UPDATE_CREATURES_FROM_REVISION
                                 : updateGrassMode     ? W3D_UPDATE_GRASS_FROM_REVISION
                                 : updatePlantsMode    ? W3D_UPDATE_PLANTS_FROM_REVISION
                                 : updateWaterMode     ? W3D_UPDATE_WATER_FROM_REVISION
                                 : updateTransportsMode ? W3D_UPDATE_TRANSPORTS_FROM_REVISION
                                                       : W3D_UPDATE_SPELLS_FROM_REVISION;
        const uint32_t exactTo = updateCreaturesMode ? W3D_UPDATE_CREATURES_TO_REVISION
                               : updateGrassMode     ? W3D_UPDATE_GRASS_TO_REVISION
                               : updatePlantsMode    ? W3D_UPDATE_PLANTS_TO_REVISION
                               : updateWaterMode     ? W3D_UPDATE_WATER_TO_REVISION
                               : updateTransportsMode ? W3D_UPDATE_TRANSPORTS_TO_REVISION
                                                     : W3D_UPDATE_SPELLS_TO_REVISION;
        if (o.gameVersion != W3D_GAME_CLASSIC) {
            std::fprintf(stderr, "%s is a classic small update (revision %u -> %u); there is no Wrath one\n",
                         option, exactFrom, exactTo);
            return 1;
        }
        if (fromRevision && fromRevision != exactFrom) {
            std::fprintf(stderr, "--from-revision %u refused: this update applies on exactly revision %u data "
                                 "and credits revision %u only\n", fromRevision, exactFrom, exactTo);
            return 1;
        }
        fromRevision = exactFrom;
    } else if (fromRevision && !updateNavMode) {
        std::fputs("--from-revision only goes with --update-creatures/--update-grass/--update-plants/--update-water/--update-spells/--update-transports\n", stderr);
        return 1;
    }
    if (!offlineTextsSrc.empty()) {
        // Bundled open-source offline translations: copy the picked language's payload
        // beside the conversion. No game data needed; English has no payload.
        namespace fs = std::filesystem;
        if (o.locale == "enUS" || o.locale == "enGB") { std::puts("offline texts: English needs no translation payload"); return 0; }
        std::error_code ec;
        if (!fs::exists(offlineTextsSrc, ec)) {
            // A missing payload is a broken converter folder, not a success: the scripts and the
            // GUI must not tell the player the language was copied in when it was not.
            std::fprintf(stderr, "offline texts: %s not found beside the converter - offline quest text would stay English\n",
                         offlineTextsSrc.c_str());
            return 1;
        }
        const std::string want = "offline_texts_" + o.locale + ".ltxtz";
        if (fs::path(offlineTextsSrc).filename().string() != want) {
            std::fprintf(stderr, "offline texts: %s is not the %s payload (%s)\n", offlineTextsSrc.c_str(), o.locale.c_str(), want.c_str());
            return 1;
        }
        if (o.out.empty()) { std::fprintf(stderr, "--offline-texts needs -o\n"); return 1; }
        if (fs::path(o.out).has_parent_path()) fs::create_directories(fs::path(o.out).parent_path(), ec);
        std::vector<uint8_t> payload;
        if (!readFileFast(offlineTextsSrc, payload) || payload.empty() ||
            !writeFileAtomic(o.out, payload.data(), payload.size())) {
            std::fprintf(stderr, "offline texts: cannot copy to %s\n", o.out.c_str());
            return 1;
        }
        std::printf("offline texts: %s translations -> %s\n", o.locale.c_str(), o.out.c_str());
        return 0;
    }
    if (!info.empty()) return printPackInfo(info);
    if (updateNavMode) {
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertUpdateNav(navPacks, ao, fromRevision);
    }
    if (o.grid != 9 && o.grid != 5 && o.grid != 3) { std::fputs("--grid must be 9, 5 or 3\n", stderr); return 1; }
    if (!pow2ok(o.terrainTex) || !pow2ok(o.modelTex) || !pow2ok(o.waterTex)) { std::fputs("texture sizes must be pow2 in 8..1024\n", stderr); return 1; }
    setGameLocale(o.locale);

    auto t0 = std::chrono::steady_clock::now();
    PackWriter pack;
    W3dPackInfo worldInfo{};
    worldInfo.dataRevision = w3d_data_revision_for(o.gameVersion);
    worldInfo.reserved[1] = o.gameVersion;
    pack.setInfo(worldInfo);
    ConvStats st;
    if (!o.dumpPlacements.empty()) st.dump = std::fopen(o.dumpPlacements.c_str(), "w");
    DataDir data;
    if (o.synthetic) {
        if (o.out == "test.w3dp") o.out = "synth.w3dp";
    } else {
        if (o.dataDir.empty() && cascDir.empty()) { usage(); return 1; }
        if (!cascDir.empty()) {   // WoW Forever: the modern client's CASC storage (files by FileDataID)
            std::string cerr_;
            progress(true, "opening the WoW Forever client in %s ...", cascDir.c_str());
            if (!openForever(data, cascDir, wdtNames, cerr_)) { std::fprintf(stderr, "%s\n", cerr_.c_str()); return 1; }
        } else
        progress(true, "opening the game data in %s ...", o.dataDir.c_str());
        if (cascDir.empty() && !data.open(o.dataDir)) { std::fprintf(stderr, "no files under %s\n", o.dataDir.c_str()); return 1; }
    }
    if (listLocales) {   // 7.16: the GUI's "Check available languages"
        std::vector<std::string> found;
        if (cascDir.empty()) found = availableLocales(data);
        std::error_code ec;
        for (const char* code : kLocaleOrder)
            if (!o.dataDir.empty() && std::filesystem::is_directory(std::filesystem::path(o.dataDir) / code, ec))
                found.push_back(code);
        // A ptBR fan client replaces the base column, which availableLocales can only call
        // enUS (Portuguese has no distinguishing script): with a Data/ptBR folder and no
        // Data/enUS, the base column is Portuguese, not English.
        auto has = [&](const char* c) { return std::find(found.begin(), found.end(), c) != found.end(); };
        if (has("ptBR") && !std::filesystem::is_directory(std::filesystem::path(o.dataDir) / "enUS", ec))
            found.erase(std::remove(found.begin(), found.end(), "enUS"), found.end());
        for (const char* code : kLocaleOrder)
            if (std::find(found.begin(), found.end(), code) != found.end()) std::puts(code);
        if (found.empty() && !o.dataDir.empty()) std::puts("enUS");
        return 0;
    }
    auto textDir = [&]() {
        size_t cut = o.out.find_last_of("\\/");
        return cut == std::string::npos ? std::string() : o.out.substr(0, cut + 1);
    };
    if (inspectOutfits) return inspectHumanOutfits(data);
    if (auditWmo) return auditWmos(data);
    if (auditColl) return auditCollision(data, auditCollFilter);
    if (!explainIds.empty()) {
        if (o.synthetic) { std::fputs("--explain-spell needs --data\n", stderr); return 1; }
        return explainSpells(data, explainIds);
    }
    if (extrasMode) {   // grass and animated skies for a pack made without them
        if (o.synthetic) { std::fputs("--extras needs --data\n", stderr); return 1; }
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertExtras(o, data, ao);
    }
    if (updateGrassMode) {   // small reconvert: Azeroth grass only, as the map<ID>u-grass.w3dp + commonu-grass.w3dp pair
        if (o.synthetic) { std::fputs("--update-grass needs --data\n", stderr); return 1; }
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertUpdateGrass(o, data, ao, fromRevision);
    }
    if (updatePlantsMode) {   // small reconvert: every map's grass, as map<ID>u-plants.w3dp files + commonu-plants.w3dp
        if (o.synthetic) { std::fputs("--update-plants needs --data\n", stderr); return 1; }
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertUpdatePlants(o, data, ao, fromRevision);
    }
    if (updateWaterMode) {   // small reconvert: the water's colours over the day, as a commonu-water.w3dp update overlay
        if (o.synthetic) { std::fputs("--update-water needs --data\n", stderr); return 1; }
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertUpdateWater(o, data, ao, fromRevision);
    }
    if (updateSpellsMode) {   // small reconvert: what spells look like, as a commonu-spells.w3dp update overlay
        if (o.synthetic) { std::fputs("--update-spells needs --data\n", stderr); return 1; }
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertUpdateSpells(o, data, ao, fromRevision);
    }
    if (updateTransportsMode) {   // small reconvert: the decks and walls of transports, as a commonu-transports.w3dp update overlay
        if (o.synthetic) { std::fputs("--update-transports needs --data\n", stderr); return 1; }
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertUpdateTransports(o, data, ao, fromRevision);
    }
    if (updateCreaturesMode) {   // small reconvert: changed creature models only, as a commonu-creatures.w3dp update overlay
        if (o.synthetic) { std::fputs("--update-creatures needs --data\n", stderr); return 1; }
        ao.folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertUpdateCreatures(o, data, ao, fromRevision);
    }
    if (allMode) {   // stage 5.27: everything, one shared asset pool
        if (o.synthetic) { std::fputs("--all needs --data\n", stderr); return 1; }
        // No -o: write into a folder named for the game version (classic/ or wrath/), so the
        // player drops that one folder into ux0:data/wowvita/ and both versions sit side by side.
        ao.folder = o.out == "test.w3dp" ? std::string(o.gameVersion == W3D_GAME_WRATH ? "wrath" : "classic") : o.out;
        std::error_code ec;
        std::filesystem::create_directories(ao.folder, ec);
        return convertAll(o, data, ao, uo, so);
    }
    if (spellFxMode) {   // stage 5.33: a pack with the spell effects only (tests; --all puts them into the pool)
        if (o.synthetic) { std::fputs("--spell-fx needs --data\n", stderr); return 1; }
        PackWriter pack;
        pack.setInfo(worldInfo);
        ConvStats st;
        if (!convertSpellEffects(o, data, pack, st)) return 4;
        if (!pack.write(o.out)) { std::fprintf(stderr, "cannot write %s\n", o.out.c_str()); return 3; }
        std::printf("  effects: %zu models with %zu particle emitters and %zu glow sprites (%zu animated), %zu emitters dropped (no rate / life)\n", st.fxModels, st.fxEmitters, st.fxGlows, st.fxAnimated, st.fxEmittersDropped);
        std::printf("wrote %s\n", o.out.c_str());
        return 0;
    }
    if (skyboxMode) {   // 6.61: a pack with the sky models only (tests; --all puts them into the pool)
        if (o.synthetic) { std::fputs("--skybox needs --data\n", stderr); return 1; }
        PackWriter pack;
        pack.setInfo(worldInfo);
        ConvStats st;
        if (!convertSkyboxes(o, data, pack, st)) return 4;
        if (!pack.write(o.out)) { std::fprintf(stderr, "cannot write %s\n", o.out.c_str()); return 3; }
        std::printf("wrote %s\n", o.out.c_str());
        return 0;
    }
    if (soundMode) {
        if (o.synthetic) { std::fputs("--sound needs --data\n", stderr); return 1; }
        so.outDir = o.out == "test.w3dp" ? std::string("sound") : o.out;
        bool ok = convertSound(so, data, o.verbose);
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("done in %.0f s\n", secs);
        return ok ? 0 : 4;
    }
    if (uiMode) {   // UI stage 7: the interface pack (and the text files beside it)
        if (o.synthetic) { std::fputs("--ui needs --data\n", stderr); return 1; }
        // The output folder may not exist yet ("Update language only" writes into a new
        // lang/<locale>/); create it instead of failing every write inside it.
        if (!textDir().empty()) { std::error_code ec; std::filesystem::create_directories(textDir(), ec); }
        uo.out = o.out == "test.w3dp" ? std::string(uo.mapsOnly ? "ui_maps.w3dp" : "ui.w3dp") : o.out;
        uo.gameVersion = o.gameVersion;
        o.out = uo.out;
        bool ok = convertUi(uo, data, o.verbose);
        if (uo.mapsOnly) {   // the maps pack only: no text files
            std::printf("done in %.0f s\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count());
            return ok ? 0 : 4;
        }
        // Every text export gates the step (a failed one must not leave a stale table looking fresh).
        ok = exportSpellNames(data, textDir() + "spells.txt", o.verbose) && ok;
        ok = exportEnchants(data, textDir() + "spells.txt", o.verbose) && ok;
        ok = exportRandProps(data, textDir() + "spells.txt", o.verbose) && ok;
        ok = exportSpellDescriptions(data, textDir() + "spelldesc.bin", o.verbose) && ok;
        ok = exportFactions(data, textDir() + "factions.txt", o.verbose) && ok;
        ok = exportTalents(data, textDir() + "talents.txt", o.verbose) && ok;
        ok = exportSkills(data, textDir() + "skills.txt", o.verbose) && ok;
        ok = exportRecipes(data, textDir() + "recipes.txt", o.verbose) && ok;
        ok = exportTaxi(data, textDir() + "taxi.txt", o.verbose) && ok;
        ok = exportLocks(data, textDir() + "locks.txt", o.verbose) && ok;
        ok = exportSpellIndex(data, textDir() + "spellidx.txt", o.verbose) && ok;
        ok = exportAreaTriggers(data, textDir() + "areatriggers.txt", o.verbose) && ok;
        ok = exportSafeLocs(data, textDir() + "safelocs.txt", o.verbose) && ok;
        ok = exportEmotes(data, textDir() + "emotes.txt", o.verbose) && ok;
        ok = exportSky(data, textDir() + "sky.txt", o.verbose) && ok;
        ok = exportGlueTexts(data, textDir() + "glue.txt", o.verbose) && ok;
        ok = exportGlobalStrings(data, textDir() + "globalstrings.txt", o.verbose) && ok;
        ok = exportTransports(data, textDir() + "transports.txt", o.verbose) && ok;
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("done in %.0f s\n", secs);
        if (!ok) std::fprintf(stderr, "--ui: some files failed; do not copy this set\n");
        return ok ? 0 : 4;
    }
    if (textsOnly) {   // stage 5.12: the text files of the 3DS client without converting anything else
        if (o.synthetic) { std::fputs("--texts-only needs --data\n", stderr); return 1; }
        if (!textDir().empty()) { std::error_code ec; std::filesystem::create_directories(textDir(), ec); }   // as --ui above
        bool ok = true;   // every export gates the step, not only spells and factions
        ok = exportSpellNames(data, textDir() + "spells.txt", o.verbose) && ok;
        ok = exportEnchants(data, textDir() + "spells.txt", o.verbose) && ok;
        ok = exportRandProps(data, textDir() + "spells.txt", o.verbose) && ok;
        ok = exportSpellDescriptions(data, textDir() + "spelldesc.bin", o.verbose) && ok;
        ok = exportFactions(data, textDir() + "factions.txt", o.verbose) && ok;
        ok = exportTalents(data, textDir() + "talents.txt", o.verbose) && ok;
        ok = exportSkills(data, textDir() + "skills.txt", o.verbose) && ok;
        ok = exportRecipes(data, textDir() + "recipes.txt", o.verbose) && ok;
        ok = exportTaxi(data, textDir() + "taxi.txt", o.verbose) && ok;
        ok = exportLocks(data, textDir() + "locks.txt", o.verbose) && ok;
        ok = exportSpellIndex(data, textDir() + "spellidx.txt", o.verbose) && ok;
        ok = exportAreaTriggers(data, textDir() + "areatriggers.txt", o.verbose) && ok;
        ok = exportEmotes(data, textDir() + "emotes.txt", o.verbose) && ok;
        ok = exportSky(data, textDir() + "sky.txt", o.verbose) && ok;
        ok = exportGlueTexts(data, textDir() + "glue.txt", o.verbose) && ok;
        ok = exportGlobalStrings(data, textDir() + "globalstrings.txt", o.verbose) && ok;
        ok = exportTransports(data, textDir() + "transports.txt", o.verbose) && ok;
        if (!ok) std::fprintf(stderr, "--texts-only: some text files failed; do not copy this set\n");
        return ok ? 0 : 4;
    }
    if (o.dungeons) {   // stage 5.24: one pack per instance map, same texture/creature options as the world run
        if (o.synthetic) { std::fputs("--dungeons needs --data\n", stderr); return 1; }
        std::string folder = o.out == "test.w3dp" ? std::string(".") : o.out;
        if (!folder.empty() && folder.back() != '/' && folder.back() != '\\') folder += '/';
        std::vector<DungeonMap> list = listDungeonMaps(data);
        if (list.empty()) { std::fputs("no instance maps (WDT with a global building) found in Map.dbc\n", stderr); return 2; }
        int okCount = 0, dungeonNo = 0;
        std::vector<std::string> failedDungeons;
        for (const DungeonMap& d : list) {
            std::printf("@progress %d %zu\n", ++dungeonNo, list.size()); std::fflush(stdout);   // (the GUI's progress bar)
            Options m = o;
            m.dungeons = false;
            m.map = d.dir;
            m.out = folder + "map" + std::to_string(d.id) + ".w3dp";
            std::printf("dungeon map %u (%s) -> %s\n", d.id, d.dir.c_str(), m.out.c_str());
            resetWmoCache();
            PackWriter dp;
            W3dPackInfo dungeonInfo = worldInfo;
            dungeonInfo.mapId = d.id;
            dp.setInfo(dungeonInfo);
            ConvStats ds;
            if (!dp.setSpillPath(m.out + ".spill")) std::fprintf(stderr, "note: cannot create %s.spill\n", m.out.c_str());
            if (!convertDungeon(m, data, dp, ds)) {
                std::printf("  dungeon map %u (%s): FAILED to convert, not shipped\n", d.id, d.dir.c_str());
                failedDungeons.push_back(std::to_string(d.id) + " (" + d.dir + ")");
                continue;
            }
            emitLocalLights(dp, ds);
            emitCollision(m, dp, ds);
            emitLiquids(m, &data, dp, ds);
            if (m.creatures || m.players || m.gameobjects) convertCreatures(m, data, dp, ds);
            if (!dp.write(m.out)) {
                std::fprintf(stderr, "cannot write %s\n", m.out.c_str());
                failedDungeons.push_back(std::to_string(d.id) + " (" + d.dir + ")");
                continue;
            }
            std::printf("  wrote %s: %zu buildings, %zu models, %zu textures, floors %zu triangles\n", m.out.c_str(), ds.wmoOk,
                        ds.modelsOk, ds.texturesOk, ds.collSource);
            ++okCount;
        }
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
        std::printf("done: %d of %zu dungeon packs in %.0f s\n", okCount, list.size(), secs);
        for (const std::string& f : failedDungeons)
            std::printf("  MISSING dungeon map %s: not shipped\n", f.c_str());
        return failedDungeons.empty() && okCount ? 0 : 4;
    }
    if (!o.synthetic && !pack.setSpillPath(o.out + ".spill"))
        std::fprintf(stderr, "note: cannot create %s.spill, the pack is built in memory\n", o.out.c_str());
    int failed = 0;
    if (!o.synthetic && isDungeonMap(data, o.map)) {   // an instance map named with --map: the same as one --dungeons pack
        std::printf("%s is an instance map (a single building)\n", o.map.c_str());
        if (!convertDungeon(o, data, pack, st)) return 2;
        o.tileX0 = o.tileY0 = o.tileX1 = o.tileY1 = 32;
    } else {
    const int tileTotal = (o.tileX1 - o.tileX0 + 1) * (o.tileY1 - o.tileY0 + 1);
    int tileNo = 0;
    for (int tx = o.tileX0; tx <= o.tileX1; ++tx)
        for (int ty = o.tileY0; ty <= o.tileY1; ++ty) {
            o.tileX = tx;
            o.tileY = ty;
            ++tileNo;
            progress(true, "tile %d/%d (%d_%d): %zu models, %zu buildings, %zu textures so far", tileNo, tileTotal, tx, ty,
                     st.modelsOk, st.wmoOk, st.texturesOk);
            std::printf("@progress %d %d\n", tileNo, tileTotal); std::fflush(stdout);   // (the GUI's progress bar)
            std::printf("tile %d_%d...\n", tx, ty);
            bool ok = o.synthetic ? buildSynthetic(o, pack, st) : convertTile(o, data, pack, st);
            if (!ok) ++failed;   // missing tiles (ocean, map edge) are skipped
        }
    }
    progressDone("tiles: %zu converted, %d skipped, %zu models, %zu buildings", st.tiles, failed, st.modelsOk, st.wmoOk);
    if (st.tiles == 0) { std::fputs("no tiles converted\n", stderr); return 2; }
    if (st.dump) std::fclose(st.dump);
    emitCollision(o, pack, st);
    progress(true, "liquids of %zu tiles ...", st.liquids.size());
    emitLiquids(o, o.synthetic ? nullptr : &data, pack, st);
    emitFarLod(o, o.synthetic ? nullptr : &data, pack, st);
    emitFarObjects(o, pack, st);
    emitLocalLights(pack, st);
    bool textsOk = true;
    if ((o.creatures || o.players || o.transports || o.gameobjects) && !o.synthetic) {
        std::printf(o.creatures ? "creatures...\n" : "players...\n");
        textsOk = convertCreatures(o, data, pack, st) && textsOk;
        if (o.players) convertGlueScenes(o, data, pack, st);   // stage 5.29: the login / character screen scenes
        if (o.spellFx) textsOk = convertSpellEffects(o, data, pack, st) && textsOk;   // stage 5.33
        convertSkyboxes(o, data, pack, st);   // 6.61
        convertWaterLight(o, data, pack);
    }
    if (o.creatures && !o.synthetic) {   // the 3DS action bar reads spells.txt next to the pack, the reactions factions.txt
        textsOk = exportSpellNames(data, textDir() + "spells.txt", o.verbose) && textsOk;
        textsOk = exportEnchants(data, textDir() + "spells.txt", o.verbose) && textsOk;
        textsOk = exportRandProps(data, textDir() + "spells.txt", o.verbose) && textsOk;
        textsOk = exportSpellDescriptions(data, textDir() + "spelldesc.bin", o.verbose) && textsOk;
        textsOk = exportFactions(data, textDir() + "factions.txt", o.verbose) && textsOk;
        textsOk = exportTalents(data, textDir() + "talents.txt", o.verbose) && textsOk;
        textsOk = exportSkills(data, textDir() + "skills.txt", o.verbose) && textsOk;
        textsOk = exportRecipes(data, textDir() + "recipes.txt", o.verbose) && textsOk;
        textsOk = exportTaxi(data, textDir() + "taxi.txt", o.verbose) && textsOk;
        textsOk = exportLocks(data, textDir() + "locks.txt", o.verbose) && textsOk;
        textsOk = exportSpellIndex(data, textDir() + "spellidx.txt", o.verbose) && textsOk;
        textsOk = exportAreaTriggers(data, textDir() + "areatriggers.txt", o.verbose) && textsOk;
        textsOk = exportEmotes(data, textDir() + "emotes.txt", o.verbose) && textsOk;
        textsOk = exportSky(data, textDir() + "sky.txt", o.verbose) && textsOk;
        textsOk = exportGlueTexts(data, textDir() + "glue.txt", o.verbose) && textsOk;
        textsOk = exportGlobalStrings(data, textDir() + "globalstrings.txt", o.verbose) && textsOk;
    }
    if ((o.creatures || o.transports) && !o.synthetic)
        textsOk = exportTransports(data, textDir() + "transports.txt", o.verbose) && textsOk;
    progress(true, "writing %s ...", o.out.c_str());
    if (!pack.write(o.out)) { std::fprintf(stderr, "cannot write %s\n", o.out.c_str()); return 3; }

    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    {
        FILE* f = std::fopen(o.out.c_str(), "rb");
        uint64_t sz = 0;
        if (f) { w3dFileSize64(f, sz); std::fclose(f); }
        progressDone("wrote %s (%.1f MB) in %d min %02d s", o.out.c_str(), sz / 1048576.0, (int)secs / 60, (int)secs % 60);
    }
    std::printf("wrote %s in %.1fs\n", o.out.c_str(), secs);
    std::printf("  tiles: %zu converted, %d skipped\n", st.tiles, failed);
    std::printf("  draw error (6.19b): %.2f yd; %zu models kept more triangles than their budget to stay on their collision\n", o.drawMaxError, g_errorBoundModels);
    std::printf("  model LODs (6.12): %zu submeshes, level 1 for %zu (%zu of %zu tris), level 2 for %zu (%zu tris), %zu levels refused (a part would vanish)\n", (size_t)g_lodStats.subs,
                (size_t)g_lodStats.lod1, (size_t)g_lodStats.tris1, (size_t)g_lodStats.tris0, (size_t)g_lodStats.lod2, (size_t)g_lodStats.tris2, (size_t)g_lodStats.rejected);
    std::printf("  wall error (6.47): %.2f yd; building LOD errors %.2f / %.2f yd, borders %s\n", o.drawWallError, o.wmoLodError[0],
                o.wmoLodError[1], o.wmoLodLockBorder ? "locked" : "free (6.47b)");
    std::printf("  big WMO groups (6.48): %zu outside groups cut into %zu pieces of about %.0f yd\n", st.wmoGroupsCut, st.wmoChunks, o.wmoChunk);
    printSimplifyReport();
    printHeavyGroups(15);
    std::printf("  terrain: %zu verts, %zu tris (grid %d); water: %zu tris\n", st.terrainVerts, st.terrainTris, o.grid,
                st.waterTris);
    std::printf("  ground (6.18a): GRND for %zu tiles, %.1f MB%s\n", st.groundTiles, st.groundBytes / 1048576.0,
                o.terrainCenters ? "; the centre vertices are drawn too" : "");
    std::printf("  liquids: %zu tiles, %zu MCLQ layers, %zu cells (%zu deep), %zu building cells from %zu groups; %zu texture frames"
                " (%zu missing), LIQD %.0f KB%s\n", st.liquidTiles, st.liquidLayers, st.liquidCells, st.liquidDeepCells,
                st.liquidQuads, st.liquidWmoGroups, st.liquidFramesOk, st.liquidFramesMissing, st.liquidBytes / 1024.0,
                st.liquidMclqBad ? " (some MCLQ layers cut short)" : "");
    if (st.wmoSkipped) std::printf("  note: %zu WMO placements skipped (--no-wmo)\n", st.wmoSkipped);
    if (st.wmoPlacements || st.wmoFailed)
        std::printf("  buildings: %zu placed (%zu distinct WMO ok, %zu failed), %zu groups converted (%zu failed, %zu interior skipped),\n"
                    "             %zu group instances, %zu WMO tris, %zu doodads inside buildings\n",
                    st.wmoPlacements, st.wmoOk, st.wmoFailed, st.wmoGroups, st.wmoGroupsFailed, st.wmoGroupsSkipped,
                    st.wmoPlacedGroups, st.wmoTris, st.wmoDoodads);
    if (st.mdRoots)
        std::printf("  WMO doodad lighting: %zu WMO roots, %zu with an unreadable group; doodads: %zu indoor-only, %zu exterior-only, %zu shared / ambiguous / undecided, %zu referenced by no group\n",
                    st.mdRoots, st.mdRootsIncomplete, st.mdIndoor, st.mdExterior, st.mdMixed, st.mdUnreferenced);
    if (st.mdRoots)
        std::printf("  WMO group readers: %zu group files read; %zu groups without a file, %zu flagged vertex colours unread, %zu lamp-reference lists unread\n",
                st.mdGroups, st.mdGroupsNoFile, st.mdColorsLost, st.mdRefsLost);
        std::printf("  WMO group readers: %zu group files padded to their declared size, %zu groups rejected by the geometry loader\n", st.mdGroupsRepaired, st.mdLoaderRejected);
    if (st.doodadsPosed)
        std::printf("  posed doodads (6.45): %zu models with a skeleton stand in their Stand pose (roosts' gryphons / wind riders)\n", st.doodadsPosed);
    if (st.doodadsFlying)
        std::printf("  flying doodads (#23): %zu models whose parts fly about (birds circling) are animated\n", st.doodadsFlying);
    if (g_m2TracksFixed)
        std::printf("  M2 key ranges (6.43): %zu bone tracks of 1.12 models read again (held poses / closing keys WoWee dropped)\n",
                    (size_t)g_m2TracksFixed);
    if (st.wmoFogGroups)
        std::printf("  room fogs: %zu indoor groups\n", st.wmoFogGroups);
    if (st.wmoPortals)
        std::printf("  portals (6.42): %zu portal sides in %zu groups\n", st.wmoPortals, st.wmoPortalGroups);
    if (st.collSource || st.m2CollSource)
        std::printf("  floors: %zu collision triangles in buildings, %zu walkable, %zu walls; doodads: %zu models with\n"
                    "          collision (%zu simplified), %zu placements, %zu triangles (%zu walkable, %zu walls); %zu pieces after clipping\n"
                    "          to tiles, COLL %.1f MB (largest tile %.0f KB)\n",
                    st.collSource, st.collWalkable, st.collWalls, st.m2CollModels, st.m2CollSimplified, st.m2CollPlaced, st.m2CollSource,
                    st.m2CollWalkable, st.m2CollWalls, st.collPieces, st.collBytes / 1048576.0, st.collMaxTileBytes / 1024.0);
    if (st.caTris)   // stage 2b inclusion split (distinct buildings converted this run)
        std::printf("  collision audit: %zu building faces: regular %zu floors + %zu walls; floor-only %zu walkable-slope "
                    "(%zu detail-flagged), dropped %zu steep; %zu detail-only groups, %zu groups whose only floors are floor-only, "
                    "%zu buildings warned; %zu floor-only pieces baked, %zu exact duplicates removed\n",
                    st.caTris, st.caKeptFloor, st.caKeptWall, st.caDroppedFloor, st.caDroppedFloorDetail, st.caDroppedWall,
                    st.caDetailOnlyGroups, st.caZeroKeptFloorGroups, st.caRootsWarned, st.collFloorOnlyPieces, st.collDupRemoved);
    if (st.collSource || st.m2CollSource)   // 6.14 audit: what is solid
        std::printf("  collision audit: %zu of %zu models have a collision mesh (the rest are not solid in the game either: grass, banners,\n"
                    "          flowers), %zu of them invisible walls / floors kept as stand-ins; %zu transport decks (%zu from the drawn mesh),\n"
                    "          %zu platforms among the objects\n",
                    st.m2CollModels, st.modelsOk, st.m2CollOnly, st.transportDecks, st.transportDecksFromMesh, st.staticDecks);
    if (o.creatures)
        std::printf("  creatures: %zu displays (%zu failed), %zu models (%zu failed), %zu tris, %zu bones, %zu palettes,\n"
                    "             %zu animations, %.1f MB of animation keys; %zu of %zu vertices lose >10%% weight (2 bones kept)\n",
                    st.displaysOk, st.displaysFailed, st.creatureModelsOk, st.creatureModelsFailed, st.creatureTris,
                    st.creatureBones, st.creaturePalettes, st.creatureSeqs, st.creatureKeyBytes / 1048576.0,
                    st.creatureLossyVerts, st.creatureSrcVerts);
    if (o.creatures) std::printf("  creature sizes (6.60): %zu of %zu displays take the model's own scale (CreatureModelData.ModelScale) on top of the display's\n",
                                 st.displaysModelScaled, st.displaysOk);
    if (o.creatures) std::printf("  npc equipment: %zu humanoid displays with geometry from their items (robes, boots, gloves...)\n",
                                 st.npcEquipGeosets);
    if (o.players)
        std::printf("  players: %zu race/sex models (%zu failed), %zu CharSections rows, %zu layers (%zu failed), %.1f MB\n",
                    st.charRaces, st.charRacesFailed, st.charSections, st.charImages, st.charImagesFailed,
                    st.charImageBytes / 1048576.0);
    if (o.players && !o.noItems)
        std::printf("  items: %zu displays, %zu body layers (%.1f MB), %zu models (%zu failed, %zu tris), %zu helmets, %zu cloaks\n",
                    st.itemDisplays, st.itemLayers, st.itemLayerBytes / 1048576.0, st.itemModels, st.itemModelsFailed,
                    st.itemModelTris, st.itemHelms, st.itemCapes);
    std::printf("  moving textures: %zu texture transforms baked into doodad models\n", st.uvAnims);
    std::printf("  winding: %zu M2 and %zu WMO submeshes flipped to match their normals\n", st.m2SubsFlipped, st.wmoSubsFlipped);
    std::printf("  ground shadows: %zu chunks with the ADT's baked shadows (MCSH) in their light (--ground-shadows %.2f)\n", st.groundShadowChunks, (double)o.groundShadows);
    std::printf("  effects: %zu models with %zu particle emitters and %zu glow sprites (%zu animated), %zu emitters dropped (no rate / life)\n", st.fxModels, st.fxEmitters, st.fxGlows, st.fxAnimated, st.fxEmittersDropped);
    if (st.duplicatesSkipped) std::printf("  %zu duplicate placements skipped (same uniqueId listed by several tiles)\n", st.duplicatesSkipped);
    std::printf("  models: %zu ok, %zu failed, %zu tris total (unique)\n", st.modelsOk, st.modelsFailed, st.modelTrisTotal);
    std::printf("  placements: %zu\n", st.placements);
    {
        const TexTiming& tt = textureTiming();
        std::printf("  timing: %.0f s total; game textures %zu: read+decode %.1f s, encode %.1f s; creature models %.1f s\n",
                    secs, tt.count, tt.readDecodeSec, tt.encodeSec, st.creatureSec);
        if (tt.dxtKept) std::printf("  DXT: %zu of %zu game textures kept as stored in their BLP\n", tt.dxtKept, tt.count);
    }
    std::printf("  WMO batches by light: %zu indoors, %zu doorway blend, %zu outdoors (%zu of them glow at night)\n", st.wmoBatchesRoom,
                st.wmoBatchesDoor, st.wmoBatchesOutdoor, st.wmoBatchesGlow);
    std::printf("  WMO batches drawn untextured (material texture did not resolve): %zu\n", st.wmoBatchesUntextured);
    std::printf("  textures: %zu ok, %zu failed; %.1f KB in pack\n", st.texturesOk, st.texturesFailed,
                pack.totalBytes(W3D_ENTRY_TEXTURE) / 1024.0);
    const int infoRc = printPackInfo(o.out);
    if (!textsOk) std::fprintf(stderr, "some text files failed; do not copy this set\n");
    return textsOk ? infoRc : 4;
}
