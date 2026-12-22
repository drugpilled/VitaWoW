// Worn items (stage 5.19): ItemDisplayInfo -> ITEM entries.
//
// A display is everything the client needs to show one worn item on a character:
//   * body layers - the eight texture regions (Item\TextureComponents\<Region>Texture\<name>_M/_F/_U.blp) as CIMG
//     entries placed on the 128x128 body atlas (the 3DS paints them over the skin in slot order, like WoWee
//     compositeWithRegions);
//   * GeosetGroup1..3 - which sleeve / boot / glove / trouser / kilt / cloak variant the model shows;
//   * hideHair - helmets that take the hair off (HelmetGeosetVisData);
//   * cloak texture (Item\ObjectComponents\Cape or Item\TextureComponents\Cape);
//   * models: weapons and shields (Item\ObjectComponents\Weapon / Shield), shoulders (Shoulder, left + right),
//     helmets (Head, one model per race and sex: <name>_HuM.m2 ...), baked as static MODL with the display's texture.
//
// ItemDisplayInfo (vanilla, 23 fields; WoWee classic dbc_layouts): ID 0, LeftModel 1, RightModel 2, LeftModelTexture 3,
// RightModelTexture 4, Icon 5, GeosetGroup1..3 6..8, Flags 9, SpellVisualID 10, GroupSoundID 11, HelmetGeosetVis 12/13,
// textures ArmUpper..Foot 14..21, ItemVisual 22.
#include "conv.h"
#include "creature_model.h"
#include "w3d_character.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

namespace w3d {

namespace {

struct Rect { int x, y, w, h; };
// Regions on the game's 256x256 body atlas (WoWee compositeWithRegions).
const Rect kRegion[W3D_ITEM_REGIONS] = {{0, 0, 128, 64},    {0, 64, 128, 64},   {0, 128, 128, 32},  {128, 0, 128, 64},
                                       {128, 64, 128, 32}, {128, 96, 128, 64}, {128, 160, 128, 64}, {128, 224, 128, 32}};
const char* const kRegionDir[W3D_ITEM_REGIONS] = {"ArmUpperTexture", "ArmLowerTexture", "HandTexture",       "TorsoUpperTexture",
                                                  "TorsoLowerTexture", "LegUpperTexture", "LegLowerTexture", "FootTexture"};
const uint32_t kColTex[W3D_ITEM_REGIONS] = {14, 15, 16, 17, 18, 19, 20, 21};

// Suffix of the racial models and textures (Helm_Plate_B_01_HuM.m2 ...), races 1..8.
const char* const kRaceSuffix[9][2] = {{"", ""},        {"_HuM", "_HuF"}, {"_OrM", "_OrF"}, {"_DwM", "_DwF"}, {"_NiM", "_NiF"},
                                      {"_ScM", "_ScF"}, {"_TaM", "_TaF"}, {"_GnM", "_GnF"}, {"_TrM", "_TrF"}};

std::string stripExt(std::string n) {
    size_t d = n.rfind('.');
    if (d != std::string::npos) n.resize(d);
    return n;
}

bool exists(const DataDir& data, const std::string& path) {
    std::vector<uint8_t> b;
    return data.read(path, b);
}

// Columns of HelmetGeosetVis in ItemDisplayInfo: the columns whose non-zero values are all ids of HelmetGeosetVisData
// (WoWee findVisColumns); 12 and 13 in the 23-field vanilla table.
void findVisColumns(const DbcTable& idi, const DbcTable& vis, uint32_t& male, uint32_t& female) {
    male = female = 0xFFFFFFFFu;
    std::set<uint32_t> ids;
    for (uint32_t r = 0; r < vis.records; ++r) ids.insert(vis.u32(r, 0));
    if (ids.empty()) return;
    const uint32_t step = std::max(1u, idi.records / 400u);
    for (uint32_t c = 0; c < idi.fields; ++c) {
        uint32_t nonZero = 0, valid = 0;
        for (uint32_t r = 0; r < idi.records; r += step) {
            uint32_t v = idi.u32(r, c);
            if (!v) continue;
            ++nonZero;
            valid += ids.count(v) ? 1 : 0;
        }
        if (nonZero >= 8 && valid == nonZero) {
            if (male == 0xFFFFFFFFu) male = c;
            else { female = c; break; }
        }
    }
}

}  // namespace

int inspectHumanOutfits(const DataDir& data) {
    DbcTable outfits, idi;
    const bool haveOutfits = outfits.load(data, "CharStartOutfit.dbc");
    const bool haveDisplays = idi.load(data, "ItemDisplayInfo.dbc");
    std::printf("CharStartOutfit: loaded=%d fields=%u records=%u\n", (int)haveOutfits, outfits.fields, outfits.records);
    std::printf("ItemDisplayInfo: loaded=%d fields=%u records=%u\n", (int)haveDisplays, idi.fields, idi.records);
    if (!haveOutfits || !startOutfitLayout(outfits) ||
        !haveDisplays || idi.fields < 22) {
        std::fprintf(stderr, "Missing DBC or unsupported field layout\n");
        return 1;
    }
    const std::string path = "Character\\Human\\Male\\HumanMale.m2";
    std::vector<uint8_t> bytes;
    if (!data.read(path, bytes)) { std::fprintf(stderr, "Missing %s\n", path.c_str()); return 1; }
    auto model = loadM2(bytes);
    if (model.batches.empty() || model.indices.empty()) {
        std::vector<uint8_t> skin;
        if (data.read(wowee::pipeline::skinPathForM2(path), skin))
            wowee::pipeline::M2Loader::loadSkin(skin, model);
    }
    std::set<uint16_t> ids;
    for (const auto& b : model.batches)
        if (!b.submeshLevel && b.indexCount >= 3 &&
            (size_t)b.indexStart + b.indexCount <= model.indices.size()) ids.insert(b.submeshId);
    if (ids.empty()) { std::fprintf(stderr, "No model geometry\n"); return 1; }
    std::vector<uint16_t> all(ids.begin(), ids.end());
    std::printf("Source M2 LOD0 geosets:");
    for (auto id : all) std::printf(" %u", (unsigned)id);
    std::puts("\nSelection uses source geometry and default hair, not a converted pack.");
    // Where each lower-body geoset sits and which regions of the 256x256 body atlas it samples (triangle centroids), so
    // the starting trousers can be matched to the geometry that shows them (shorts vs long legs, bare skin).
    {
        static const char* const kName[W3D_ITEM_REGIONS] = {"ArmU", "ArmL", "Hand", "TorsoU", "TorsoL", "LegU", "LegL", "Foot"};
        std::puts("\nHuman male source geometry by geoset (model units; UV share by body atlas region, % of triangles):");
        std::map<uint16_t, std::vector<size_t>> tris;   // geoset -> first index of each triangle
        for (const auto& b : model.batches) {
            if (b.submeshLevel || b.indexCount < 3 || (size_t)b.indexStart + b.indexCount > model.indices.size()) continue;
            const unsigned g = b.submeshId / 100;
            if (g != 4 && g != 5 && g != 9 && g != 10 && g != 11 && g != 12 && g != 13 && g != 18 && g != 20) continue;
            for (size_t i = b.indexStart; i + 2 < (size_t)b.indexStart + b.indexCount; i += 3) tris[b.submeshId].push_back(i);
        }
        for (const auto& [id, list] : tris) {
            float lo = 1e30f, hi = -1e30f;
            unsigned hit[W3D_ITEM_REGIONS] = {}, none = 0;
            std::set<uint32_t> vs;
            for (size_t i : list) {
                float cu = 0, cv = 0;
                for (int k = 0; k < 3; ++k) {
                    const uint32_t vi = model.indices[i + k];
                    if (vi >= model.vertices.size()) continue;
                    vs.insert(vi);
                    const auto& v = model.vertices[vi];
                    lo = std::min(lo, v.position.z); hi = std::max(hi, v.position.z);
                    cu += v.texCoords[0].x / 3.0f; cv += v.texCoords[0].y / 3.0f;
                }
                const float px = cu * 256.0f, py = cv * 256.0f;
                int reg = -1;
                for (int r = 0; r < W3D_ITEM_REGIONS && reg < 0; ++r)
                    if (px >= kRegion[r].x && px < kRegion[r].x + kRegion[r].w && py >= kRegion[r].y && py < kRegion[r].y + kRegion[r].h) reg = r;
                if (reg >= 0) ++hit[reg]; else ++none;
            }
            std::printf(" geoset %4u: %zu tris %zu verts z=%.3f..%.3f  atlas:", (unsigned)id, list.size(), vs.size(), lo, hi);
            for (int r = 0; r < W3D_ITEM_REGIONS; ++r) if (hit[r]) std::printf(" %s %u%%", kName[r], (unsigned)(hit[r] * 100 / list.size()));
            if (none) std::printf(" other %u%%", (unsigned)(none * 100 / list.size()));
            std::puts("");
        }
    }
    // Measure source Night Elf female boot variants, independently of the outfit report.
    {
        const std::string elfPath = "Character\\NightElf\\Female\\NightElfFemale.m2";
        std::vector<uint8_t> elfBytes;
        if (data.read(elfPath, elfBytes)) {
            auto elf = loadM2(elfBytes);
            if (elf.batches.empty() || elf.indices.empty()) {
                std::vector<uint8_t> skin;
                if (data.read(wowee::pipeline::skinPathForM2(elfPath), skin))
                    wowee::pipeline::M2Loader::loadSkin(skin, elf);
            }
            std::map<uint16_t, std::set<uint32_t>> verts;
            std::set<uint16_t> elfIds;
            for (const auto& b : elf.batches) {
                if (b.submeshLevel || b.indexCount < 3 ||
                    (size_t)b.indexStart + b.indexCount > elf.indices.size()) continue;
                elfIds.insert(b.submeshId);
                if (b.submeshId / 100 != 5) continue;
                for (size_t i=b.indexStart; i<(size_t)b.indexStart+b.indexCount; ++i)
                    if (elf.indices[i] < elf.vertices.size()) verts[b.submeshId].insert(elf.indices[i]);
            }
            std::puts("\nNight Elf female source boot geometry (bind pose, model units):");
            for (const auto& [id, vv] : verts) {
                if (vv.empty()) continue;
                float lo[3]={1e30f,1e30f,1e30f}, hi[3]={-1e30f,-1e30f,-1e30f};
                for (auto i : vv) for (int axis=0;axis<3;++axis) {
                    float v=elf.vertices[i].position[axis];
                    lo[axis]=std::min(lo[axis],v); hi[axis]=std::max(hi[axis],v);
                }
                std::printf(" geoset=%u vertices=%zu bounds xyz=(%.4f,%.4f,%.4f)..(%.4f,%.4f,%.4f)\n",
                    (unsigned)id,vv.size(),lo[0],lo[1],lo[2],hi[0],hi[1],hi[2]);
                for (int side : {-1,1}) {
                    float mn[2]={1e30f,1e30f}, mx[2]={-1e30f,-1e30f};
                    unsigned count=0;
                    for (auto i : vv) {
                        const auto& v=elf.vertices[i].position;
                        if (v.y*side<0) continue;
                        ++count;
                        for (int a=0;a<2;++a) {mn[a]=std::min(mn[a],v[a]);mx[a]=std::max(mx[a],v[a]);}
                    }
                    if (count) std::printf("  side=%d horizontal spans x=%.4f y=%.4f\n",side,mx[0]-mn[0],mx[1]-mn[1]);
                }
            }
            // Decode the actual serialized CMDL, including every distance LOD.
            for (int budget : {Options{}.playerTris, 0}) {
                CreatureBuildInfo info;
                auto blob = buildCreatureBlob(elf, budget,
                    [](const std::string&, bool) -> uint32_t { return 1; },
                    info, (size_t)Options{}.playerAnimKb * 1024, true);
                std::printf("\nConverted Night Elf female: budget=%d bytes=%zu\n",budget,blob.size());
                if (!w3d_creature_valid(blob.data(), (uint32_t)blob.size())) {
                    std::printf(" INVALID CMDL: %s\n",info.error.c_str()); return 1;
                }
                const auto* h = reinterpret_cast<const W3dCreatureHeader*>(blob.data());
                if ((uint64_t)h->offVertices+(uint64_t)h->vertexCount*sizeof(W3dSkinVertex)>blob.size()) return 1;
                const auto* sv = reinterpret_cast<const W3dSkinVertex*>(blob.data()+h->offVertices);
                const auto* sm = reinterpret_cast<const W3dSkinSubmesh*>(blob.data()+h->offSubmeshes);
                const auto* ix = reinterpret_cast<const uint16_t*>(blob.data()+h->offIndices);
                const auto* lod = w3d_creature_lods(blob.data(),(uint32_t)blob.size());
                if (h->lodCount && !lod) { std::puts(" INVALID LOD table"); return 1; }
                std::set<uint16_t> convertedIds;
                for (uint32_t i=0;i<h->submeshCount;++i) if(sm[i].geoset/100==5) convertedIds.insert(sm[i].geoset);
                std::printf(" converted group5 IDs:");
                for(auto id:convertedIds) std::printf(" %u",(unsigned)id);
                std::puts("");
                bool valid=true;
                for(auto id:convertedIds) if(!verts.count(id)) valid=false;
                for(const auto& [id,source]:verts) {
                    if(!convertedIds.count(id)) {std::printf(" MISSING geoset %u\n",(unsigned)id);valid=false;continue;}
                    for(int level=0;level<=W3D_MODEL_LODS;++level) {
                        std::set<uint16_t> used;
                        unsigned ranges=0, fallback=0;
                        for(uint32_t i=0;i<h->submeshCount;++i) {
                            if(sm[i].geoset!=id) continue;
                            uint32_t first=sm[i].firstIndex,count=sm[i].indexCount;
                            int actual=0;
                            if(lod) for(int k=level;k>0;--k) if(lod[i].indexCount[k-1]) {
                                first=lod[i].firstIndex[k-1];count=lod[i].indexCount[k-1];actual=k;break;
                            }
                            fallback+=actual!=level;
                            ++ranges;
                            std::printf("  geo=%u LOD=%d piece=%u actualLOD=%d first=%u count=%u\n",(unsigned)id,level,i,actual,first,count);
                            if((uint64_t)first+count>h->indexCount || count%3) {valid=false;continue;}
                            for(uint32_t j=0;j<count;++j) {
                                if(ix[first+j]>=h->vertexCount) {valid=false;continue;}
                                used.insert(ix[first+j]);
                            }
                        }
                        float lo[3]={1e30f,1e30f,1e30f},hi[3]={-1e30f,-1e30f,-1e30f};
                        float sideLo[2][2]={{1e30f,1e30f},{1e30f,1e30f}},sideHi[2][2]={{-1e30f,-1e30f},{-1e30f,-1e30f}};
                        unsigned sideN[2]={},unmatched=0;
                        for(auto v:used) {
                            float q[3]={(float)sv[v].x,(float)sv[v].y,(float)sv[v].z},p[3];
                            for(int a=0;a<3;++a) {p[a]=q[a]*h->posScale[a]+h->posOffset[a];lo[a]=std::min(lo[a],p[a]);hi[a]=std::max(hi[a],p[a]);}
                            int side=p[1]>=0; ++sideN[side];
                            for(int a=0;a<2;++a) {sideLo[side][a]=std::min(sideLo[side][a],p[a]);sideHi[side][a]=std::max(sideHi[side][a],p[a]);}
                            bool match=false;
                            for(auto j:source) {
                                const auto& orig=elf.vertices[j].position;
                                bool same=true;
                                for(int a=0;a<3;++a) {
                                    float delta=p[a]-orig[a]; if(delta<0)delta=-delta;
                                    if(delta>h->posScale[a]*0.51f+0.00001f) same=false;
                                }
                                if(same){match=true;break;}
                            }
                            if(!match)++unmatched;
                        }
                        std::printf(" geo=%u LOD=%d sourceVerts=%zu convertedVerts=%zu ranges=%u fallback=%u unmatchedPositions=%u\n",(unsigned)id,level,source.size(),used.size(),ranges,fallback,unmatched);
                        if(used.empty()||unmatched)valid=false;
                        if(!used.empty())std::printf("  bounds xyz=(%.4f,%.4f,%.4f)..(%.4f,%.4f,%.4f)\n",lo[0],lo[1],lo[2],hi[0],hi[1],hi[2]);
                        for(int side=0;side<2;++side)if(sideN[side])std::printf("  side=%d horizontal spans x=%.4f y=%.4f\n",side?1:-1,sideHi[side][0]-sideLo[side][0],sideHi[side][1]-sideLo[side][1]);
                    }
                }
                std::printf(" converted geometry membership: %s\n",valid?"PASS":"FAIL");
                if(!valid)return 1;
            }
            std::vector<uint16_t> available(elfIds.begin(),elfIds.end());
            W3dItemDisplay boot{};
            const W3dItemDisplay* worn[W3D_EQ_SLOTS]{};
            for (int gg=-1;gg<=20;++gg) {
                worn[W3D_EQ_FEET]=gg<0?nullptr:&boot;
                boot.gg[0]=(uint8_t)std::max(0,gg);
                W3dEquipResolved er; w3d_equip_resolve(worn,1,&er);
                uint16_t selected[W3D_DISPLAY_GEOSETS];
                int n=w3d_humanoid_geosets(available.data(),(int)available.size(),4,1,0,0,0,&er.geo,selected,W3D_DISPLAY_GEOSETS);
                std::printf(" boot GG1=%d selected group5:",gg);
                for(int i=0;i<n;++i) if(selected[i]/100==5) std::printf(" %u",(unsigned)selected[i]);
                std::puts("");
            }
            worn[W3D_EQ_FEET]=nullptr;
            W3dEquipResolved er; w3d_equip_resolve(worn,1,&er);
            uint16_t selected[W3D_DISPLAY_GEOSETS];
            int n=w3d_humanoid_geosets(available.data(),(int)available.size(),4,1,0,0,0,&er.geo,selected,W3D_DISPLAY_GEOSETS);
            std::printf(" after removal selected group5:");
            for(int i=0;i<n;++i) if(selected[i]/100==5) std::printf(" %u",(unsigned)selected[i]);
            std::puts("");
        } else std::fprintf(stderr,"Night Elf female model unavailable\n");
    }
    std::map<uint32_t, uint32_t> rows;
    for (uint32_t r = 0; r < idi.records; ++r) rows[idi.u32(r, 0)] = r;
    const unsigned classes[] = {1, 2, 4, 5, 8, 9};
    const char* names[] = {"Warrior", "Paladin", "Rogue", "Priest", "Mage", "Warlock"};
    bool ok = true;
    for (int c = 0; c < 6; ++c) {
        bool found = false;
        for (uint32_t r = 0; r < outfits.records; ++r) {
            if ((outfits.u32(r, 1) & 0xffffffu) != (1u | (classes[c] << 8))) continue;
            found = true;
            std::printf(" Raw row:");
            for (unsigned col=0; col<outfits.fields; ++col) std::printf(" [%u]=%u",col,outfits.u32(r,col));
            std::puts("");
            std::printf("\n%s outfit row=%u key=%u\n", names[c], outfits.u32(r, 0), outfits.u32(r, 1));
            W3dItemDisplay items[W3D_EQ_SLOTS]{};
            const W3dItemDisplay* worn[W3D_EQ_SLOTS]{};
            std::vector<uint8_t> atlas(256 * 256 * 4, 0);   // composited leg/foot layers only (no base skin)
            auto blend = [&](const std::string& file, int reg) {
                std::vector<uint8_t> raw; Image im;
                if (!data.read(file, raw) || !decodeBlp(raw, im)) return;
                const Rect& rg = kRegion[reg];
                if (im.w != rg.w || im.h != rg.h) im = resizeImage(im, rg.w, rg.h);
                for (int y = 0; y < rg.h; ++y) for (int x = 0; x < rg.w; ++x) {
                    const uint8_t* sp = &im.rgba[((size_t)y * rg.w + x) * 4];
                    uint8_t* dp = &atlas[((size_t)(rg.y + y) * 256 + rg.x + x) * 4];
                    const unsigned a = sp[3];
                    for (int c = 0; c < 3; ++c) dp[c] = (uint8_t)((sp[c] * a + dp[c] * (255 - a)) / 255);
                    dp[3] = (uint8_t)(a + dp[3] * (255 - a) / 255);
                }
            };
            for (unsigned i = 0; i < 12; ++i) {
                StartOutfitItem entry{};
                if (!startOutfitItem(outfits, r, i, entry)) continue;
                unsigned item = entry.item, display = entry.display, inv = entry.inventory;
                int slot = -1;
                switch (inv) {
                    case 1: slot=W3D_EQ_HEAD; break;
                    case 4: slot=W3D_EQ_SHIRT; break;
                    case 5: case 20: slot=W3D_EQ_CHEST; break;
                    case 6: slot=W3D_EQ_WAIST; break;
                    case 7: slot=W3D_EQ_LEGS; break;
                    case 8: slot=W3D_EQ_FEET; break;
                    case 9: slot=W3D_EQ_WRISTS; break;
                    case 10: slot=W3D_EQ_HANDS; break;
                    case 16: slot=W3D_EQ_BACK; break;
                    case 19: slot=W3D_EQ_TABARD; break;
                }
                std::printf(" item=%u display=%u inventory=%u", item, display, inv);
                auto it = rows.find(display);
                if (it == rows.end()) { std::puts(" missing display record"); if (slot >= 0) ok=false; continue; }
                auto d = it->second;
                std::printf(" GG=(%u,%u,%u)\n", idi.u32(d,6), idi.u32(d,7), idi.u32(d,8));
                for (int reg=5; reg<8; ++reg) {
                    auto name=idi.str(d,kColTex[reg]);
                    std::printf("  %s: %s", kRegionDir[reg], name.empty() ? "(none)" : name.c_str());
                    if (!name.empty()) {
                        auto base=std::string("Item\\TextureComponents\\")+kRegionDir[reg]+"\\"+name;
                        bool present=false;
                        for (const char* suffix : {"_M.blp","_U.blp",".blp"}) {
                            auto p=base+suffix;
                            if (exists(data,p)) { std::printf(" -> %s",p.c_str()); present=true; blend(p,reg); break; }
                        }
                        if (!present) std::printf(" -> MISSING");
                    }
                    std::puts("");
                }
                if (slot >= 0) {
                    for (int k=0;k<3;++k) items[slot].gg[k]=(uint8_t)std::min<uint32_t>(idi.u32(d,6+k),20);
                    worn[slot]=&items[slot];
                }
            }
            W3dEquipResolved er;
            w3d_equip_resolve(worn,0,&er);
            uint16_t selected[W3D_DISPLAY_GEOSETS];
            int n=w3d_humanoid_geosets(all.data(),(int)all.size(),1,1,0,0,0,&er.geo,selected,W3D_DISPLAY_GEOSETS);
            {
                static const char* const rn[3] = {"LegU", "LegL", "Foot"};
                std::printf(" atlas layer coverage (alpha>=128, share of region):");
                for (int k = 0; k < 3; ++k) {
                    const Rect& rg = kRegion[5 + k];
                    unsigned on = 0, part = 0;
                    for (int y = 0; y < rg.h; ++y) for (int x = 0; x < rg.w; ++x) {
                        const uint8_t a = atlas[((size_t)(rg.y + y) * 256 + rg.x + x) * 4 + 3];
                        on += a >= 128; part += a > 0 && a < 128;
                    }
                    std::printf(" %s %u%% (+%u%% faint)", rn[k], on * 100 / (rg.w * rg.h), part * 100 / (rg.w * rg.h));
                }
                std::puts("");
                std::vector<uint8_t> rgb(256 * 256 * 3);
                for (int i = 0; i < 256 * 256; ++i) {   // uncovered = magenta, so bare skin shows up as a hole
                    const uint8_t* q = &atlas[(size_t)i * 4]; const unsigned a = q[3];
                    rgb[i*3+0] = (uint8_t)((q[0] * a + 255 * (255 - a)) / 255);
                    rgb[i*3+1] = (uint8_t)((q[1] * a) / 255);
                    rgb[i*3+2] = (uint8_t)((q[2] * a + 255 * (255 - a)) / 255);
                }
                const std::string png = std::string("outfit-atlas-") + names[c] + ".png";
                stbi_write_png(png.c_str(), 256, 256, 3, rgb.data(), 256 * 3);
                std::printf(" wrote %s\n", png.c_str());
            }
            std::printf(" VitaWoW selected:");
            for (int i=0;i<n;++i) std::printf(" %u",(unsigned)selected[i]);
            std::puts("");
            {   // Textured preview of exactly the selected geosets: magenta = atlas pixels no layer covers (bare skin / hole).
                const int VW = 280, VH = 560;
                std::vector<uint8_t> img((size_t)VW * 3 * VH * 3, 255);
                std::vector<float> depth((size_t)VW * 3 * VH, -1e30f);
                std::set<uint16_t> sel(selected, selected + n);
                for (int view = 0; view < 3; ++view) {   // 0 front (+x), 1 back, 2 side
                    for (const auto& b : model.batches) {
                        if (b.submeshLevel || !sel.count(b.submeshId) || (size_t)b.indexStart + b.indexCount > model.indices.size()) continue;
                        for (size_t t = b.indexStart; t + 2 < (size_t)b.indexStart + b.indexCount; t += 3) {
                            float px[3], py[3], pd[3], pu[3], pv[3];
                            bool okv = true;
                            for (int k = 0; k < 3; ++k) {
                                const uint32_t vi = model.indices[t + k];
                                if (vi >= model.vertices.size()) { okv = false; break; }
                                const auto& v = model.vertices[vi];
                                const float h = view == 2 ? v.position.x : v.position.y;
                                const float sgn = view == 1 ? 1.0f : -1.0f;   // back view mirrors the horizontal axis
                                px[k] = view * VW + VW * 0.5f + h * sgn * 330.0f;
                                py[k] = VH - 20 - v.position.z * 400.0f;
                                pd[k] = view == 2 ? v.position.y : (view == 1 ? -v.position.x : v.position.x);
                                pu[k] = v.texCoords[0].x; pv[k] = v.texCoords[0].y;
                            }
                            if (!okv) continue;
                            const float den = (py[1]-py[2])*(px[0]-px[2]) + (px[2]-px[1])*(py[0]-py[2]);
                            if (std::fabs(den) < 1e-6f) continue;
                            const int x0 = std::max(0, (int)std::floor(std::min({px[0],px[1],px[2]}))), x1 = std::min(VW*3-1, (int)std::ceil(std::max({px[0],px[1],px[2]})));
                            const int y0 = std::max(0, (int)std::floor(std::min({py[0],py[1],py[2]}))), y1 = std::min(VH-1, (int)std::ceil(std::max({py[0],py[1],py[2]})));
                            for (int y = y0; y <= y1; ++y) for (int x = x0; x <= x1; ++x) {
                                const float l0 = ((py[1]-py[2])*(x-px[2]) + (px[2]-px[1])*(y-py[2])) / den;
                                const float l1 = ((py[2]-py[0])*(x-px[2]) + (px[0]-px[2])*(y-py[2])) / den;
                                const float l2 = 1.0f - l0 - l1;
                                if (l0 < 0 || l1 < 0 || l2 < 0) continue;
                                const float d = l0*pd[0] + l1*pd[1] + l2*pd[2];
                                float& zb = depth[(size_t)y * VW * 3 + x];
                                if (d <= zb) continue;
                                zb = d;
                                const int au = std::min(255, std::max(0, (int)((l0*pu[0] + l1*pu[1] + l2*pu[2]) * 256.0f)));
                                const int av = std::min(255, std::max(0, (int)((l0*pv[0] + l1*pv[1] + l2*pv[2]) * 256.0f)));
                                const uint8_t* q = &atlas[((size_t)av * 256 + au) * 4];
                                uint8_t* o = &img[((size_t)y * VW * 3 + x) * 3];
                                if (q[3] < 128) { o[0] = 255; o[1] = 0; o[2] = 255; } else { o[0] = q[0]; o[1] = q[1]; o[2] = q[2]; }
                            }
                        }
                    }
                }
                const std::string png = std::string("outfit-preview-") + names[c] + ".png";
                stbi_write_png(png.c_str(), VW * 3, VH, 3, img.data(), VW * 3 * 3);
                std::printf(" wrote %s (front, back, side; magenta = no layer covers that texel)\n", png.c_str());
            }
        }
        if (!found) { std::printf("%s: missing outfit\n",names[c]); ok=false; }
    }
    return ok ? 0 : 1;
}

bool convertItems(const Options& o, const DataDir& data, PackWriter& pack, ConvStats& st) {
    DbcTable idi, vis;
    if (!idi.load(data, "ItemDisplayInfo.dbc") || idi.fields < 22) {
        std::fprintf(stderr, "items: ItemDisplayInfo.dbc not found (or not the vanilla layout), no worn items\n");
        return false;
    }
    const bool haveVis = vis.load(data, "HelmetGeosetVisData.dbc");
    uint32_t visCol[2] = {12, 13};
    if (haveVis) {
        uint32_t m, f;
        findVisColumns(idi, vis, m, f);
        if (m != 0xFFFFFFFFu) { visCol[0] = m; visCol[1] = f != 0xFFFFFFFFu ? f : m; }
    }
    std::map<uint32_t, bool> visHidesHair;   // HelmetGeosetVisData id -> any mask set (WoWee helmHidesHair)
    for (uint32_t r = 0; haveVis && r < vis.records; ++r) {
        bool any = false;
        for (uint32_t f = 1; f < vis.fields; ++f) any |= vis.u32(r, f) != 0;
        visHidesHair[vis.u32(r, 0)] = any;
    }

    const int A = W3D_CHAR_ATLAS;
    auto addLayer = [&](const std::string& path, int region) -> uint32_t {
        const Rect& rg = kRegion[region];
        uint32_t id = pack.keyId(W3D_ENTRY_CHARIMG, DataDir::normalize(path) + "@" + std::to_string(rg.x) + "," + std::to_string(rg.y) + "," +
                                                     std::to_string(rg.w) + "," + std::to_string(rg.h));
        if (pack.has(W3D_ENTRY_CHARIMG, id)) return id;
        std::vector<uint8_t> bytes;
        Image im;
        if (!data.read(path, bytes) || !decodeBlp(bytes, im)) { ++st.itemLayersMissing; return 0; }
        int w = rg.w * A / 256, h = rg.h * A / 256;
        if (im.w != w || im.h != h) im = resizeImage(im, w, h);
        W3dCharImage ci{(uint16_t)w, (uint16_t)h, (uint16_t)(rg.x * A / 256), (uint16_t)(rg.y * A / 256)};
        Blob b;
        b.put(ci);
        std::vector<uint16_t> px((size_t)w * h);
        bool any = false;
        for (size_t i = 0; i < px.size(); ++i) {
            const uint8_t* p = &im.rgba[i * 4];
            auto q = [](uint8_t v) { return (uint16_t)((v * 15 + 127) / 255); };
            px[i] = (uint16_t)((q(p[0]) << 12) | (q(p[1]) << 8) | (q(p[2]) << 4) | q(p[3]));
            any |= q(p[3]) != 0;
        }
        if (!any) return 0;   // fully transparent art: nothing to paint
        b.putArray(px);
        st.itemLayerBytes += b.data.size();
        pack.add(W3D_ENTRY_CHARIMG, id, std::move(b.data));
        ++st.itemLayers;
        return id;
    };
    // <region dir>\<name>_M|_F, then _U, then the bare name (WoWee resolveItemRegionTexture)
    auto regionLayer = [&](int region, const std::string& name, int sex) -> uint32_t {
        const std::string base = std::string("Item\\TextureComponents\\") + kRegionDir[region] + "\\" + name;
        for (const std::string& p : {base + (sex ? "_F.blp" : "_M.blp"), base + "_U.blp", base + ".blp"})
            if (exists(data, p)) return addLayer(p, region);
        return 0;
    };

    auto capeTexture = [&](const std::string& name, int sex) -> uint32_t {
        if (name.empty()) return 0;
        const std::string baseObj = "Item\\ObjectComponents\\Cape\\" + name, baseTex = "Item\\TextureComponents\\Cape\\" + name;
        const char* sfx = sex ? "_F.blp" : "_M.blp";
        for (const std::string& p : {baseObj + ".blp", baseTex + ".blp", baseObj + sfx, baseObj + "_U.blp", baseTex + sfx,
                                     baseTex + "_U.blp"})
            if (exists(data, p)) {
                uint32_t t = addTextureFromGame(pack, data, p, o.itemTex, o.texFormat, true, o.verbose);
                if (t) ++st.texturesOk; else ++st.texturesFailed;
                return t;
            }
        return 0;
    };

    // A model file of an item: Weapon, Shield, Shoulder (plain name) or Head (racial); returns its game path or "".
    auto findModel = [&](const std::string& name, const char* dir) -> std::string {
        std::string p = std::string("Item\\ObjectComponents\\") + dir + "\\" + name + ".m2";
        return exists(data, p) ? p : std::string();
    };
    auto findTexture = [&](const std::string& name, const char* dir, const std::string& suffix = "") -> std::string {
        if (name.empty()) return {};
        std::string base = std::string("Item\\ObjectComponents\\") + dir + "\\" + name;
        if (!suffix.empty() && exists(data, base + suffix + ".blp")) return base + suffix + ".blp";
        return exists(data, base + ".blp") ? base + ".blp" : std::string();
    };

    for (uint32_t r = 0; r < idi.records; ++r) {
        progress(false, "items: display %u/%u, %zu layers, %zu models", r + 1, idi.records, st.itemLayers, st.itemModels);
        const uint32_t displayId = idi.u32(r, 0);
        if (!displayId) continue;
        W3dItemDisplay d{};
        bool any = false;
        for (int k = 0; k < 3; ++k) {
            d.gg[k] = (uint8_t)std::min<uint32_t>(idi.u32(r, 6 + k), 20);
            any |= d.gg[k] != 0;
        }
        for (int reg = 0; reg < W3D_ITEM_REGIONS; ++reg) {
            std::string tex = idi.str(r, kColTex[reg]);
            if (tex.empty()) continue;
            for (int sex = 0; sex < 2; ++sex) {
                d.img[sex][reg] = regionLayer(reg, tex, sex);
                any |= d.img[sex][reg] != 0;
            }
        }
        const std::string modelL = stripExt(idi.str(r, 1)), modelR = stripExt(idi.str(r, 2));
        const std::string texL = idi.str(r, 3), texR = idi.str(r, 4);
        // cloak: its texture name is in either texture column (a woman's first the right one, as WoWee)
        for (int sex = 0; sex < 2; ++sex) {
            const std::string& first = sex ? texR : texL;
            const std::string& second = sex ? texL : texR;
            d.cape[sex] = capeTexture(first, sex);
            if (!d.cape[sex] && second != first) d.cape[sex] = capeTexture(second, sex);
            any |= d.cape[sex] != 0;
        }
        if (d.cape[0] || d.cape[1]) ++st.itemCapes;
        // models
        if (!modelL.empty() || !modelR.empty()) {
            // weapons, shields: the left model, else the right one
            const std::string weaponName = !modelL.empty() ? modelL : modelR;
            const std::string weaponTex = !modelL.empty() ? texL : texR;
            std::string m2 = findModel(weaponName, "Weapon"), tex;
            if (!m2.empty()) tex = findTexture(weaponTex, "Weapon");
            if (m2.empty()) {
                m2 = findModel(weaponName, "Shield");
                if (!m2.empty()) tex = findTexture(weaponTex, "Shield");
            }
            // Issue #148: a quiver / ammo pouch display. Which ObjectComponents directory holds its model is
            // unverified (no game data here): try the plausible names after Weapon/Shield, so a display whose
            // model lives in one of them is packed instead of dropped. A miss is harmless (no entry, as before).
            if (m2.empty()) {
                for (const char* dir : {"Quiver", "AmmoPouch", "Pouch", "Ammo"}) {
                    m2 = findModel(weaponName, dir);
                    if (!m2.empty()) { tex = findTexture(weaponTex, dir); break; }
                }
            }
            if (!m2.empty()) {
                d.model[0] = addItemModel(pack, data, m2, tex, o, st);
                any |= d.model[0] != 0;
                // Issue #148: a bow (model names carry the type: Bow_..., Crossbow_...; the display row alone does
                // not say the inventory type) also gets its drawn pose in model[1], unused for ranged displays.
                // The name heuristic is unverified against real data; a bow named otherwise just keeps the old
                // static model, and a non-bow with "bow" in its name only wastes one extra MODL if it animates.
                std::string lowerName = weaponName;
                for (char& ch : lowerName) ch = (char)std::tolower((unsigned char)ch);
                if (d.model[0] && lowerName.find("bow") != std::string::npos)
                    d.model[1] = addItemModelDrawn(pack, data, m2, tex, o, st);
            } else {
                // shoulders: left and right models, never racial in vanilla (the Human male one is the fallback)
                for (int side = 0; side < 2; ++side) {
                    const std::string& name = side ? modelR : modelL;
                    if (name.empty()) continue;
                    std::string sm = findModel(name, "Shoulder");
                    if (sm.empty()) sm = findModel(name + kRaceSuffix[1][0], "Shoulder");
                    if (sm.empty()) continue;
                    std::string shTex = findTexture(side ? texR : texL, "Shoulder");
                    d.model[side] = addItemModel(pack, data, sm, shTex, o, st);
                    any |= d.model[side] != 0;
                }
                // helmets: Head\<name><_HuM>.m2 per race and sex; the texture <tex><_HuM>.blp, else <tex>.blp
                if (!d.model[0] && !d.model[1] && !modelL.empty()) {
                    bool haveAny = false;
                    for (uint32_t race = 1; race <= 8; ++race)
                        for (uint32_t sex = 0; sex < 2; ++sex) {
                            const std::string sfx = kRaceSuffix[race][sex];
                            std::string hm = findModel(modelL + sfx, "Head");
                            if (hm.empty()) hm = findModel(modelL, "Head");
                            if (hm.empty()) continue;
                            std::string ht = findTexture(texL, "Head", sfx);
                            uint32_t id = addItemModel(pack, data, hm, ht, o, st);
                            d.helm[(race - 1) * 2 + sex] = id;
                            haveAny |= id != 0;
                        }
                    if (haveAny) {
                        any = true;
                        ++st.itemHelms;
                        // a helmet that hides the hair: HelmetGeosetVis[male / female] -> HelmetGeosetVisData
                        for (int sex = 0; sex < 2; ++sex) {
                            bool hide = true;   // no table: WoWee's old behaviour
                            if (haveVis) {
                                uint32_t v = idi.u32(r, visCol[sex]);
                                hide = v != 0 && visHidesHair.count(v) && visHidesHair[v];
                            }
                            if (hide) d.hideHair |= (uint8_t)(1 << sex);
                        }
                    }
                }
            }
        }
        if (!any) continue;
        Blob b;
        b.put(d);
        pack.add(W3D_ENTRY_ITEM, displayId, std::move(b.data));
        ++st.itemDisplays;
    }
    progressDone("items: %zu displays, %zu body layers (%.1f MB, %zu art files missing), %zu models (%zu failed), %zu helmets, %zu cloaks",
                 st.itemDisplays, st.itemLayers, st.itemLayerBytes / 1048576.0, st.itemLayersMissing, st.itemModels,
                 st.itemModelsFailed, st.itemHelms, st.itemCapes);
    return true;
}

}  // namespace w3d
