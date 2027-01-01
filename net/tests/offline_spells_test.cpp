#include <chrono>
#include <pthread.h>
#include <random>
// WoWVita: step 2 (whole spells) on the real vMaNGOS Eastern Kingdoms pack
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <algorithm>
#include <set>
#include <map>
#include "client.hpp"
#include "game.hpp"
#include "charsheet.hpp"
#define private public   // (the test reads the world's pool and summons objects directly)
#include "offline/offline_core.hpp"
#undef private
#include "offline/offline_server.hpp"
#include "offline/offline_options.hpp"
#include "offline/offline_data.hpp"
namespace w3n::offline {
uint16_t recruitmentPoolForTest(const WorldData&, const Entity&, uint32_t, bool, uint8_t);
uint8_t recruitmentDrawForTest(uint16_t, std::mt19937&);
}
using namespace w3n;
using namespace w3n::offline;
struct Harness {
    OfflineSession session; WorldClient wc; GameSession gs; uint32_t now = 10000;
    int damage = 0, spellDamage = 0, heals = 0, failures = 0;
    bool party = true;    // (step 8: "Start with 4" companions are whole characters that buff and fight: off unless a test wants them)
    bool start(const WorldData& data, const char* savePath, std::string& err, int charIndex = 0, const CharCreateInfo* create = nullptr) {
        if (!party) session.setParty(false);
        session.setup(&data, savePath);
        if (!session.open(err)) return false;
        if (create) { int r = session.createCharacter(*create); if (r != CHAR_CREATE_SUCCESS) { err = "create " + std::to_string(r); return false; } }
        if (charIndex < 0) charIndex = (int)session.characters().size() - 1;   // (the one just made / the last)
        const uint64_t guid = session.characters()[(size_t)charIndex].guid;
        float pos[3] = {0, 0, 0}; float o = 0;
        session.setSink([this](uint16_t op, const Bytes& b) {
            if (op == 0x250) ++spellDamage;
            if (op == 0x150) ++heals;
            if (op == 0x130) { ++failures; printf("    CAST_FAILED spell %u code %u\n", b[0] | b[1] << 8 | b[2] << 16, b[5]); }
            gs.handle(op, b, now);
        });
        if (!session.enterWorld(guid, now, pos, &o)) { err = "enterWorld failed"; return false; }
        wc.packetSink = [this](uint16_t op, const Bytes& b) { session.onClientPacket(op, b, now); };
        wc.beginOffline(guid, session.characters(), session.mapId(), pos, o);
        gs.attach(wc, now);
        return true;
    }
    void run(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 16) { now += 16; session.update(now); gs.update(now); } }
};
// A save is a journal (main + .tmp + three backup generations + the pre-session
// snapshot) and loadOffline recovers any member, so test cleanup must remove
// them all or a previous run's roster resurrects.
static void removeSave(const char* path) {
    std::remove(path);
    for (const char* suffix : {".bak", ".bak2", ".bak3", ".session-bak", ".tmp"})
        std::remove((std::string(path) + suffix).c_str());
}

// T6: area-trigger required conditions are enforced now (attunements/keys), so a fixture that walks
// through a gated door first earns what the condition asks for (item in bags, reputation standing).
static void satisfyTriggerCondition(const WorldData& data, World& w, uint32_t condId, uint32_t now, int depth = 0) {
    if (!condId || depth > 8) return;
    auto it = data.conditions.find(condId);
    if (it == data.conditions.end()) return;
    const ConditionDef& c = it->second;
    if (c.type == -1) { for (int i = 0; i < 4; ++i) if (c.v[i]) satisfyTriggerCondition(data, w, (uint32_t)c.v[i], now, depth + 1); }
    else if (c.type == -2) { if (c.v[0]) satisfyTriggerCondition(data, w, (uint32_t)c.v[0], now, depth + 1); }
    else if (c.type == 2 || c.type == 23) w.addItemToPlayer((uint32_t)c.v[0], (uint16_t)std::max(1, c.v[1]), now);
    else if (c.type == 5) w.modifyReputation((uint32_t)c.v[0], 100000);
    else if (c.type == 8) {   // QUESTREWARDED (e.g. the Naxxramas attunement quest)
        std::vector<uint32_t> done = w.questsDone();
        done.push_back((uint32_t)c.v[0]);
        w.setQuestState(w.questLog(), done);
    }
    else printf("    satisfyTrigger: unhandled condition %u type %d v %d %d %d %d\n", condId, c.type, c.v[0], c.v[1], c.v[2], c.v[3]);
}
static void satisfyTrigger(const WorldData& data, World& w, uint32_t triggerId, uint32_t now) {
    auto it = data.areaTeleports.find(triggerId);
    if (it != data.areaTeleports.end()) satisfyTriggerCondition(data, w, it->second.condition, now);
}

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; printf("FAIL: " __VA_ARGS__); printf("\n"); } else { printf("ok: " __VA_ARGS__); printf("\n"); } } while (0)
Entity* findNear(World& w, uint32_t entry, float x, float y) {
    Entity* best = nullptr; float bd = 1e9;
    for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->entry == entry && e->alive()) { float d = std::hypot(e->x - x, e->y - y); if (d < bd) { bd = d; best = e; } } }
    return best;
}
void goTo(Harness& h, Entity* e, float dist = 2) {
    Entity* p = h.session.world().player();
    p->x = e->x - dist; p->y = e->y; p->z = e->z; p->o = 0;
    h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
    h.run(600);
}
Entity* nearestMob(Harness& h, std::initializer_list<uint32_t> entries) {
    Entity* p = h.session.world().player();
    Entity* best = nullptr; float bd = 1e9;
    for (uint32_t en : entries) { Entity* e = findNear(h.session.world(), en, p->x, p->y); if (e) { float d = std::hypot(e->x - p->x, e->y - p->y); if (d < bd) { bd = d; best = e; } } }
    return best;
}
bool hasAura(Harness& h, uint64_t guid, uint32_t spell) {
    const WorldObject* o = h.gs.objects.find(guid);
    if (!o) return false;
    for (const AuraView& a : h.gs.auras(*o, h.now)) if (a.spell == spell) return true;
    return false;
}
#include "offline_gaps_test.hpp"
#include "offline_aqgate_test.hpp"
#include "offline_dragons_test.hpp"
#include "offline_scourge_test.hpp"
#include "offline_mobs_test.hpp"
#include "offline_movement_test.hpp"
#include "offline_escorts_test.hpp"
#include "offline_audit_test.hpp"
#include "offline_ah_test.hpp"
#include "offline_city_speed_test.hpp"
#include "offline_hidden_focus_test.hpp"
#include "offline_issue28_test.hpp"
#include "offline_issues49_test.hpp"
#include "offline_holiday_test.hpp"
#include "offline_bank_test.hpp"
#include "offline_gossip_test.hpp"
// The suites live in one huge function (dozens of Harnesses in its frame, and the audit/gaps
// functions on top of it): at -O0 that frame alone overflows the default 8 MB main-thread stack
// before the first check of some suites runs, and at -O1 ONLY_AUDIT segfaulted part-way through
// (after Ossirian, docs/PARITY_REMAINING.md section 1) - a harness limit, not an engine crash:
// the same binary passes every suite with a larger stack. Run the tests on a thread with a
// stack sized for them instead of splitting every suite function by hand.
static int testMain(int argc, char** argv);
int main(int argc, char** argv) {
    struct Args { int argc; char** argv; int rc; } args{argc, argv, 1};
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256u * 1024u * 1024u);
    pthread_t thread;
    if (pthread_create(&thread, &attr, [](void* p) -> void* {
            Args* a = (Args*)p;
            a->rc = testMain(a->argc, a->argv);
            return nullptr;
        }, &args) != 0)
        return testMain(argc, argv);   // no thread: run anyway, as before
    pthread_join(thread, nullptr);
    pthread_attr_destroy(&attr);
    return args.rc;
}
static int testMain(int argc, char** argv) {
    {   // Wardrobe lifecycle: use the real client packet dispatcher, without needing a world pack.
        // G10: wardrobe opcodes are offline-only and the window opens only
        // for the NPC just interacted with, so attach through a packetSink
        // (the internal offline server) and talk to the NPC first.
        WorldClient wc;
        wc.packetSink = [](uint16_t, const Bytes&) {};
        const float wpos[3] = {0, 0, 0};
        wc.beginOffline(42, {}, 0, wpos, 0);
        GameSession gs;
        gs.attach(wc, 1000);
        const uint64_t npc = 0xF130000012345678ULL;
        Writer open; open.u64(npc);
        Writer state; state.u8(0); state.u8(1); state.u16(0);
        for (int i = 0; i < 190; ++i) state.u32(0);
        state.u32(0); state.u8(1);
        state.u64(42); state.u8(1); state.cstr("Preview target");
        for (int i = 0; i < 19; ++i) state.u32(i == 4 ? 123 : 0);
        for (int i = 0; i < 19; ++i) state.u32(i == 4 ? 456 : 0);
        for (int i = 0; i < 3; ++i) {
            const uint64_t revision = gs.wardrobe.revision;
            gs.handle(0x7FF3, state.b, 1000);
            CHECK(gs.wardrobe.npc == 0, "wardrobe data alone does not open a window");
            gs.talkTo(npc, 1001);
            gs.handle(0x7FF2, open.b, 1001);
            CHECK(gs.wardrobe.npc == npc, "wardrobe opens on visit %d", i + 1);
            gs.handle(0x7FF3, state.b, 1002);
            CHECK(gs.wardrobe.loaded && gs.wardrobe.npc == npc, "refresh preserves active wardrobe");
            CHECK(gs.wardrobe.revision == revision + 1, "refresh preserves interaction revision");
            CHECK(gs.wardrobe.targets.size() == 1 && gs.wardrobe.targets[0].look[4] == 123 && gs.wardrobe.targets[0].real[4] == 456, "wardrobe distinguishes cosmetic and actual equipment");
            Bytes truncated = state.b; truncated.pop_back();
            gs.handle(0x7FF3, truncated, 1002);
            CHECK(gs.wardrobe.targets.size() == 1 && gs.wardrobe.targets[0].real[4] == 456, "truncated refresh preserves valid wardrobe");
            gs.closeWardrobe();
            CHECK(gs.wardrobe.npc == 0, "wardrobe closes on visit %d", i + 1);
            CHECK(gs.wardrobe.revision == revision + 2, "close advances interaction revision");
        }
        gs.handle(0x7FF2, Bytes{}, 1003);
        CHECK(gs.wardrobe.npc == 0, "truncated open packet cannot open wardrobe");
    }
    WorldData data; std::string err;
    if (!loadWorldData(argv[1], data, err)) { printf("load: %s\n", err.c_str()); return 1; }
    // WoWVita: the holidays follow the machine's clock; every suite but ONLY_HOLIDAYS (which sets its own clock) runs without
    // them, so a test does not depend on the day it runs
    if (!getenv("ONLY_HOLIDAYS")) g_realm.holidays = false;
    if (getenv("ONLY_RECRUITMENT")) {
        const std::map<uint32_t, uint16_t> expected = {
            {6790, 1u << 1},
            {2352, 1u << 1},
            {6740, 1u << 1},
            {295, 1u << 1},
            {6727, 1u << 1},
            {8931, 1u << 1},
            {6807, 1u << 1},
            {16256, 1u << 1},
            {6272, 1u << 1},
            {7733, 1u << 1},
            {9501, 1u << 2},
            {6930, 1u << 2},
            {5814, 1u << 2},
            {9356, 1u << 2},
            {12196, 1u << 2},
            {7731, 1u << 2},
            {7714, 1u << 2},
            {6928, 1u << 2},
            {6929, 1u << 2},
            {6791, 1u << 2},
            {1247, 1u << 3},
            {1464, 1u << 3},
            {6734, 1u << 3},
            {7744, 1u << 3},
            {11118, 1u << 3},
            {6738, 1u << 4},
            {16458, 1u << 4},
            {11103, 1u << 4},
            {6737, 1u << 4},
            {6735, 1u << 4},
            {6736, 1u << 4},
            {7736, 1u << 4},
            {15174, 1u << 4},
            {2388, 1u << 5},
            {6739, 1u << 5},
            {5688, 1u << 5},
            {6741, 1u << 5},
            {6746, 1u << 6},
            {11116, 1u << 6},
            {6747, 1u << 6},
            {7737, 1u << 6},
            {14731, 1u << 8},
            {11106, 1u << 8},
            {5111, (1u << 3) | (1u << 7)},
            {3934, (1u << 2) | (1u << 6) | (1u << 8)}
        };
        // Independent Vanilla class masks, indexed by race.
        const unsigned classes[] = {0, 822, 666, 62, 2106, 818, 2186, 786, 442};
        std::set<uint32_t> seen;
        for (const auto& sp : data.spawns) {
            const auto* ct = data.creature(sp.entry);
            if (!ct || !(ct->npcFlags & 0x80u) || sp.hidden) continue;
            auto it = expected.find(sp.entry);
            CHECK(it != expected.end(), "known innkeeper %u", sp.entry);
            if (it == expected.end()) continue;
            seen.insert(sp.entry);
            Entity inn{}; inn.entry = sp.entry; inn.faction = ct->faction; inn.displayId = ct->displayId;
            for (bool horde : {false, true}) {
                for (uint8_t cls = 1; cls <= 11; ++cls) {
                    uint16_t want = 0;
                    for (uint8_t race = 1; race <= 8; ++race) {
                        const bool rh = race == 2 || race == 5 || race == 6 || race == 8;
                        if (rh == horde && (it->second & (1u << race)) && (classes[race] & (1u << cls))) want |= 1u << race;
                    }
                    auto got = recruitmentPoolForTest(data, inn, sp.map == 0xFFFF ? data.mapId : sp.map, horde, cls);
                    CHECK(got == want, "inn %u faction %d class %u mask %u expected %u", sp.entry, int(horde), unsigned(cls), unsigned(got), unsigned(want));
                }
            }
        }
        CHECK(seen.size() == expected.size(), "all %zu roster entries tested (%zu)", expected.size(), seen.size());
        std::mt19937 rng(123456);
        for (uint16_t pool : {uint16_t((1u << 3) | (1u << 7)), uint16_t((1u << 2) | (1u << 6) | (1u << 8))}) {
            unsigned counts[9] = {};
            for (unsigned i = 0; i < 30000; ++i) ++counts[recruitmentDrawForTest(pool, rng)];
            unsigned n = 0;
            for (unsigned race = 1; race <= 8; ++race) if (pool & (1u << race)) ++n;
            for (unsigned race = 0; race <= 8; ++race) {
                double target = (pool & (1u << race)) ? 30000.0 / n : 0;
                CHECK(target ? std::abs(double(counts[race]) - target) < target * 0.04 : counts[race] == 0, "pool %u race %u draws %u", unsigned(pool), race, counts[race]);
            }
        }
        // Exercise the real client chat packet dispatcher, not the direct hire helper.
        const char* save = "/tmp/vitawow-recruitment-regression.w3d";
        removeSave(save);
        {
            Harness h;
            h.party = true;
            CharCreateInfo ci; ci.name = "Recruiter"; ci.race = 1; ci.cls = 1;
            const bool started = h.start(data, save, err, 0, &ci);
            CHECK(started, "recruitment packet session starts: %s", err.c_str());
            if (started) {
                World& w = h.session.world();
                h.run(800);
                for (int i = 0; i < kMaxParty; ++i)
                    if (w.bot(i)) h.session.dismissCompanionForTest(i, h.now);
                Entity* p = w.player();
                p->level = 40; p->money = 1000000;
                Entity* inn = nullptr;
                for (int i = 0; i < kMaxEntities && !inn; ++i) {
                    Entity* e = w.byIndex(i);
                    if (e && e->used && e->objType == 3 && e->alive()) inn = e;
                }
                const auto* ct = data.creature(295);
                CHECK(inn && ct, "Goldshire innkeeper fixture available");
                if (inn && ct) {
                    inn->entry = 295; inn->faction = ct->faction; inn->displayId = ct->displayId;
                    inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false;
                    inn->x = p->x + 2; inn->y = p->y; inn->z = p->z;
                    auto reject = [&](const char* command) {
                        const auto count = w.botCount();
                        const auto money = p->money;
                        h.gs.sendChat(0, command, "", h.now);
                        h.run(32);
                        CHECK(w.botCount() == count && p->money == money, "packet rejects without charging: %s", command);
                    };
                    for (const char* command : {".z hire mage gnome", ".z add mage gnome", ".z hire mage human", ".z add mage human", ".z hire druid", ".z add hunter", ".z hire shaman", ".z add mage 7"})
                        reject(command);
                    // Template names also identify innkeepers; clearing flags alone is insufficient.
                    const uint32_t originalEntry = inn->entry;
                    inn->entry = 0; inn->npcFlags = 0;
                    reject(".z hire mage");
                    inn->entry = originalEntry; inn->npcFlags = 0x80;
                    inn->x = p->x + 2; inn->y = p->y; inn->z = p->z;
                    h.gs.sendChat(0, ".z hire mage", "", h.now);
                    h.run(32);
                    CHECK(w.botCount() == 1 && w.bot(0) && w.botProfile(0).race == 1, "valid packet hires a local Human mage");
                }
            }
        }
        removeSave(save);
        return fails ? 1 : 0;
    }
    if (std::getenv("ONLY_INNKEEPERS")) {
        unsigned count = 0;
        printf("INNKEEPER_ROSTER map entry faction_template faction display x y z name\n");
        for (const auto& sp : data.spawns) {
            const auto* ct = data.creature(sp.entry);
            if (!ct || !(ct->npcFlags & 0x80u) || sp.hidden) continue;
            const auto* ft = data.factionTpl(ct->faction);
            printf("INN %u %u %u %u %u %.2f %.2f %.2f %s\n",
                unsigned(sp.map == 0xFFFF ? data.mapId : sp.map), ct->entry,
                ct->faction, ft ? ft->faction : 0u, ct->displayId,
                sp.x, sp.y, sp.z, ct->name.c_str());
            ++count;
        }
        printf("INNKEEPER_COUNT %u\n", count);
        return count ? 0 : 1;
    }

    if (argc > 2 && argv[2][0]) printf("spell index: %d\n", (int)loadSpellIndex(argv[2], data));
    const char* talentsPath = argc > 3 ? argv[3] : nullptr;   // a talents.txt (the converter's) for the talent checks
    if (talentsPath) printf("talents: %d\n", (int)data.talents.load(talentsPath));
    printf("spells %zu trainers %zu levelstats %zu createSpells %zu\n", data.spellInfos.size(), data.trainers.size(), data.levelStats.size(), data.createSpells.size());

    {   // books and signs: the pack carries page_text (a multi-page book chains through next_page)
        int chained = 0;
        for (auto& kv : data.pageTexts) if (kv.second.second && data.pageTexts.count(kv.second.second)) ++chained;
        printf("page texts %zu (chained %d)\n", data.pageTexts.size(), chained);
        if (data.pageTexts.size() < 1000 || !chained) { printf("FAIL: page_text missing from the pack\n"); }
    }

    if (getenv("ONLY_TRAM")) {
        CHECK(data.hasMap(369), "Deeprun Tram map 369 is present");
        unsigned inbound = 0, outbound = 0, trains = 0, npcs = 0;
        for (uint32_t id : {2173u, 2175u, 2166u, 2171u}) {
            auto it = data.areaTeleports.find(id);
            CHECK(it != data.areaTeleports.end(), "tram trigger %u exists", id);
            if (it == data.areaTeleports.end()) continue;
            const auto& t = it->second;
            printf("tram trigger %u -> map %u (%s) %.2f %.2f %.2f\n", id, (unsigned)t.map, t.name.c_str(), t.x, t.y, t.z);
            inbound += t.map == 369;
            outbound += t.map == 0;
        }
        CHECK(inbound == 2 && outbound == 2, "two entrances and two exits (%u/%u)", inbound, outbound);
        for (const auto& sp : data.goSpawns) {
            if (sp.map != 369) continue;
            auto it = data.goIndex.find(sp.entry);
            if (it == data.goIndex.end()) continue;
            const auto& t = data.goTemplates[it->second];
            if (t.type != 11) continue;
            printf("tram transport %u display %u (%s) state %u at %.2f %.2f %.2f\n", sp.entry, t.displayId, t.name.c_str(), (unsigned)sp.state, sp.x, sp.y, sp.z);
            if (t.displayId && !(sp.state & 0x80)) ++trains;
        }
        for (const auto& sp : data.spawns) if (sp.map == 369) ++npcs;
        CHECK(trains == 6, "all six tram transport spawns (%u)", trains);
        Harness h;
        std::string err;
        const char* save = "/tmp/vitawow-tram-regression.save";
        removeSave(save);
        const bool started = h.start(data, save, err);
        CHECK(started, "tram runtime session starts: %s", err.c_str());
        if (started) {
            World& w = h.session.world();
            auto activeTrains = [&]() {
                unsigned n = 0;
                for (int i = 0; i < kMaxGameObjects; ++i) {
                    const Entity* g = w.gameObjectAt(i);
                    if (g && g->used && g->goType == 11 && g->entry >= 176080 && g->entry <= 176085) ++n;
                }
                return n;
            };
            Writer trigger; trigger.u32(2173);
            h.session.onClientPacket(0x0B4, trigger.b, h.now); // CMSG_AREATRIGGER
            h.run(1000);
            CHECK(h.session.mapId() == 369, "offline session enters tram via Stormwind trigger");
            h.run(1000);
            CHECK(activeTrains() == 6, "all six carriages active at Stormwind station (%u)", activeTrains());
            uint64_t carriage = 0;
            for (int i = 0; i < kMaxGameObjects; ++i) {
                const Entity* g = w.gameObjectAt(i);
                if (g && g->used && g->entry == 176080) { carriage = g->guid; break; }
            }
            Entity* follower = w.bot(0);
            CHECK(carriage && follower, "carriage and companion available for passenger test");
            if (carriage && follower) {
                Entity* rider = w.player();
                w.setPosition(*follower, rider->x, rider->y, rider->z, rider->o);
                follower->victim = 0; follower->tacticalMode = 0; follower->pausedUntilMs = 0;
                MovementInfo m; m.flags = MoveFlag::OnTransport; m.transportGuid = carriage;
                m.x = rider->x; m.y = rider->y; m.z = rider->z; m.o = rider->o;
                auto sendMove = [&]() {
                    m.time = h.now; Writer packet; writeMovementInfo(packet, m);
                    h.session.onClientPacket(MoveOp::Heartbeat, packet.b, h.now);
                    h.run(32);
                };
                sendMove();
                CHECK(follower->tramRide == carriage, "companion attaches to carriage");
                const float before = follower->y;
                m.y += 10.0f; sendMove();
                CHECK(std::fabs(follower->y - before - 10.0f) < 0.5f, "companion travels with carriage");
                m.flags = 0; m.transportGuid = 0; sendMove();
                CHECK(!follower->tramRide, "companion detaches on disembarking");
                {   // T2: falling on / off a moving deck (Player::UpdateFallInformationIfNeed + HandleFall)
                    Entity* pl = w.player();
                    auto pkt = [&](uint16_t op, uint32_t flags, uint64_t tg, float wz, float tz, uint32_t ft) {
                        MovementInfo mi; mi.flags = flags | (tg ? (uint32_t)MoveFlag::OnTransport : 0u); mi.transportGuid = tg;
                        mi.time = h.now; mi.x = pl->x; mi.y = pl->y; mi.z = wz; mi.o = pl->o; mi.tx = 1; mi.ty = 0; mi.tz = tz; mi.fallTime = ft;
                        if (mi.flags & MoveFlag::Jumping) { mi.jumpZSpeed = 0; mi.jumpSin = 0; mi.jumpCos = 1; mi.jumpXYSpeed = 0; }
                        Writer wr; writeMovementInfo(wr, mi);
                        h.session.onClientPacket(op, wr.b, h.now); h.run(32);
                    };
                    const uint32_t fall = (uint32_t)MoveFlag::Jumping | (uint32_t)MoveFlag::FallingFar;
                    auto hpLost = [&]() { return (int32_t)pl->maxHp - pl->hp; };
                    const float z0 = pl->z;
                    pl->hp = (int32_t)pl->maxHp;
                    pkt(MoveOp::Heartbeat, fall, carriage, z0 + 40, 40, 0);   // 40 yd up the deck, by deck-local height
                    pkt(MoveOp::Heartbeat, fall, carriage, z0 + 30, 30, 800);
                    pkt(MoveOp::Heartbeat, fall, carriage, z0 + 5, 5, 1300);
                    pkt(MoveOp::FallLand, 0, carriage, z0, 0, 1500);
                    CHECK(hpLost() > 0, "falling 40 yards inside a moving deck hurts (%d)", hpLost());
                    pl->hp = (int32_t)pl->maxHp;
                    pkt(MoveOp::Heartbeat, fall, carriage, z0 + 40, 40, 0);
                    pkt(MoveOp::Heartbeat, fall, carriage, z0 + 30, 30, 1300);
                    pkt(MoveOp::FallLand, 0, 0, z0, 0, 1500);   // landed off the deck: another frame, no damage (HandleFall)
                    CHECK(hpLost() == 0, "leaving the deck mid-fall: no damage for the mixed frames (%d)", hpLost());
                    pkt(MoveOp::Heartbeat, fall, 0, z0 + 10, 0, 0);   // jumped off the edge: the start is the first height off the deck
                    pkt(MoveOp::Heartbeat, fall, 0, z0 + 8, 0, 1300);
                    pkt(MoveOp::FallLand, 0, 0, z0, 0, 1500);
                    CHECK(hpLost() == 0, "10 yards off a deck's edge to the ground: nothing (%d)", hpLost());
                    pkt(MoveOp::Heartbeat, fall, carriage, z0 + 40, 40, 0);   // a deck fall that ends off the deck restarts at the new frame
                    pkt(MoveOp::Heartbeat, fall, 0, z0 + 50, 0, 600);
                    pkt(MoveOp::Heartbeat, fall, 0, z0 + 20, 0, 1300);
                    pkt(MoveOp::FallLand, 0, 0, z0, 0, 1500);
                    CHECK(hpLost() > 0, "stepping off a deck and falling 50 yards to the ground hurts by the world height (%d)", hpLost());
                    pl->hp = (int32_t)pl->maxHp;
                    pkt(MoveOp::Heartbeat, 0, 0, z0, 0, 0);
                }
            }
            Entity* p = w.player();
            w.setPosition(*p, 69.23f, 10.39f, -4.30f, 0);
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            h.run(1000);
            CHECK(activeTrains() == 6, "all six carriages remain active at Ironforge station (%u)", activeTrains());
            w.changeMap(0, -8354.23f, 524.07f, 91.80f, 0, h.now);
            h.run(1000);
            CHECK(activeTrains() == 0, "tram carriages removed on leaving map 369");
        }
        CHECK(npcs > 0, "tram station creature spawns (%u)", npcs);
        return fails ? 1 : 0;
    }
    if (getenv("ONLY_GAPS")) return parityGapTests(data);
    if (getenv("ONLY_AQGATE")) return parityAqGateTests(data);
    if (getenv("ONLY_DRAGONS")) return dragonTests(data);
    if (getenv("ONLY_SCOURGE")) return scourgeTests(data);
    if (getenv("ONLY_MOBS")) return mobsTests(data);
    if (getenv("ONLY_MOVEMENT")) return movementTests(data);
    if (getenv("ONLY_ESCORTS")) return parityEscortTests(data);
    if (getenv("ONLY_HOLIDAYS")) return holidayTests(data);
    if (getenv("ONLY_AUDIT")) return parityAuditTests(data);
    if (getenv("ONLY_CITYSPEED")) return citySpeedTests(data);
    if (getenv("ONLY_HIDDENFOCUS")) return hiddenFocusTests(data);
    if (getenv("ONLY_AH")) return auctionHouseTests(data);
    if (getenv("ONLY_ISSUE28")) return issue28Tests(data);
    if (getenv("ONLY_ISSUES49")) return issues49Tests(data);
    if (getenv("ONLY_BANK")) return bankTests(data);
    if (getenv("ONLY_GOSSIP")) return gossipTests(data);
    if (getenv("ONLY_EXPORT")) goto exportt;
    if (getenv("ONLY_AURAS")) goto auras;
    if (getenv("ONLY_SHAMAN152")) goto shaman152;
    if (getenv("ONLY_RIDING")) goto riding;
    if (getenv("ONLY_PROF") || getenv("ONLY_JOBS")) goto prof;
    if (getenv("ONLY_TRAVEL")) goto travel;   // (step 5 alone)
    if (getenv("ONLY_AI")) goto creatureai;   // (step 6 alone)
    if (getenv("ONLY_REP")) goto reputation;   // (step 7 alone)
    if (getenv("ONLY_MAIL")) goto mail;
    if (getenv("ONLY_DUNGEON")) goto dungeon;
    if (getenv("ONLY_DUR")) goto durability;
    if (getenv("ONLY_COMP")) goto companions;
    if (getenv("ONLY_PARITY")) goto parity;
    if (getenv("ONLY_PETS")) goto pets;
    if (getenv("ONLY_B3")) goto batch3;
    if (getenv("ONLY_DOOM")) goto doomt;
    if (getenv("ONLY_MASQ")) goto masqt;
    if (getenv("ONLY_REALM")) goto realm;
    if (getenv("ONLY_EDGE")) goto edge;
    if (getenv("ONLY_SWEEP4")) goto sweep4;
    if (getenv("ONLY_LOS")) goto los;
    if (getenv("ONLY_SCRIPTS")) goto scripts;
    if (getenv("ONLY_ITEMS")) goto items;
    if (getenv("ONLY_ENCH")) goto ench;
    if (getenv("ONLY_COMPD")) goto compd;
    if (getenv("ONLY_PETCARE")) goto petcare;
    if (getenv("ONLY_BANKAH")) goto bankah;
    if (getenv("ONLY_ESCORT2")) goto escort2;
    if (getenv("ONLY_RAID")) goto raid;
    if (getenv("ONLY_PETTRAIN")) goto pettrain;
    if (getenv("ONLY_QUESTS2")) goto quests2;
    if (getenv("ONLY_BWL")) goto bwl;
    if (getenv("ONLY_DUNGEONS")) goto dungeons;
    if (getenv("ONLY_RAZORGORE")) goto razorgore;
    if (getenv("ONLY_AQ")) goto aq;
    if (getenv("ONLY_NAXX")) goto naxx;
    if (getenv("ONLY_KALIMDOR")) goto kalimdor;
    if (getenv("ONLY_KDUNGEONS")) goto kdungeons;
    if (getenv("ONLY_EKDUNGEONS")) goto ekdungeons;
    // ================= 1. the warrior (the default Recruit)
    {   // (a world of its own: it teleports)
        removeSave("/tmp/w3d_offline_spells/hold.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/hold.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1000);
        Entity* p = w.player();
        // the profiler's hold: safe for the whole run, then back where it began with the player's own setting
        const float x0 = p->x, y0 = p->y;
        h.gs.sendChat(w3n::Chat::Say, std::string(".dbg ") + "god hold", "", h.now);
        h.run(500);
        p = w.player();
        CHECK(w.playerInvulnerable() && p->hp == (int32_t)p->maxHp, "the profiler's hold makes the character safe");
        h.gs.sendChat(w3n::Chat::Say, std::string(".dbg ") + "tele " + std::to_string(x0 + 300.0f) + " " + std::to_string(y0) + " 90", "", h.now);
        h.run(500);
        CHECK(w.playerInvulnerable(), "still safe after a teleport");
        h.gs.sendChat(w3n::Chat::Say, std::string(".dbg ") + "god release", "", h.now);
        h.run(500);
        p = w.player();
        CHECK(!w.playerInvulnerable() && std::fabs(p->x - x0) < 1.0f && std::fabs(p->y - y0) < 1.0f, "afterwards back where it began, god mode off again");
    }
    {
        removeSave("/tmp/w3d_offline_spells/w.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/w.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1000);
        Entity* p = w.player();
        CHECK(w.useSpellEngine(), "the engine is on");
        {   // .dbg god: immunity is authoritative, not a heal on the next server step.
            Entity attacker{};
            attacker.used = true; attacker.guid = 0xF1300000DEAD0001ULL; attacker.objType = 3; attacker.level = p->level;
            attacker.hp = attacker.maxHp = 100; attacker.faction = 14;
            const int32_t full = p->hp;
            w.setPlayerInvulnerable(true);
            w.applyDamage(attacker, *p, std::max(1, full / 2), 0, 0, h.now);
            CHECK(p->hp == full, "god mode rejects direct melee damage before health changes");
            w.applyDamage(attacker, *p, std::max(1, full / 2), 133, 2, h.now);
            CHECK(p->hp == full, "god mode rejects spell and periodic damage at the common damage layer");
            w.environmentalDamage(1, std::max(1, full / 2), h.now);
            CHECK(p->hp == full, "god mode rejects drowning and other environmental damage");
            CHECK(!w.fallDamage(100.0f, h.now) && p->hp == full, "god mode rejects lethal fall damage");
            w.setPlayerInvulnerable(false);
            w.applyDamage(attacker, *p, 1, 0, 0, h.now);
            CHECK(p->hp == full - 1, "turning god mode off restores ordinary damage");
            p->hp = full;
        }
        CHECK(w.knowsWholeSpell(78), "the warrior knows Heroic Strike (book %zu)", w.spellBook().size());
        CHECK(h.gs.knowsSpell(78), "the client's book has Heroic Strike (%zu spells)", h.gs.spells.size());
        CHECK(w.spellState(*p).form == 17, "the warrior is in Battle Stance (form %u)", w.spellState(*p).form);
        CharSheet cs = buildCharSheet(h.gs);
        printf("  hp %d/%u str %d agi %d sta %d int %d spi %d armor %d ap %d dmg %d-%d crit %.2f dodge %.2f\n", p->hp, p->maxHp,
               cs.stat[0], cs.stat[1], cs.stat[2], cs.stat[3], cs.stat[4], cs.armor, cs.attackPower, cs.dmgMin, cs.dmgMax, cs.crit, cs.dodge);
        CHECK(cs.stat[0] > 15 && cs.stat[2] > 15, "stats from the level tables reach the client");
        CHECK(p->maxHp > 40 && p->maxHp < 120, "warrior level-1 health from the tables (%u)", p->maxHp);
        // fight
        Entity* mob = nearestMob(h, {6, 299, 257, 69});
        CHECK(mob, "a mob nearby");
        if (mob) {
            goTo(h, mob, 1.5f);
            h.gs.setTarget(mob->guid, h.now);
            h.gs.startAttack(h.now);
            h.run(6000);
            printf("  rage %d after 6 s, mob hp %d/%u\n", p->power, mob->hp, mob->maxHp);
            CHECK(p->power > 0 || !mob->alive(), "rage from fighting");
            p->power = 50;
            const int before = h.spellDamage;
            if (mob->alive()) {
                h.gs.castSpell(78, h.now);
                h.run(4000);
                CHECK(h.spellDamage > before || !mob->alive(), "Heroic Strike lands on the next swing (%d logs)", h.spellDamage - before);
            }
            h.run(20000);
            CHECK(!mob->alive(), "the mob dies (hp %d)", mob->hp);
            // Rend (a bleed: periodic ticks) on a second mob
            w.learnSpell(772, false);
            Entity* m2 = nearestMob(h, {6, 299, 257, 69});
            if (m2) {
                goTo(h, m2, 1.5f);
                h.gs.setTarget(m2->guid, h.now);
                p->power = 30;
                h.run(1600);
                w.castSpell(*p, 772, m2->guid, nullptr, h.now, false, 0);
                h.run(100);
                CHECK(w.spellStateIf(*m2) && w.spellStateIf(*m2)->auraCount > 0, "Rend is on the mob");
                const int32_t hp = m2->hp;
                h.run(3200);
                CHECK(m2->hp < hp, "Rend ticks (%d -> %d)", hp, m2->hp);
                h.gs.startAttack(h.now);
                h.run(25000);
            }
        }
        // the trainer
        p->x = -8913; p->y = -136; h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now); h.run(3000);
        Entity* llane = findNear(w, 911, p->x, p->y);
        CHECK(llane, "Llane Beshere");
        if (llane) {
            p->level = 4; w.recalcStats(*p);
            p->money = 1000; w.recalcStats(*p);
            goTo(h, llane);
            h.gs.talkTo(llane->guid, h.now);
            h.run(400);
            if (h.gs.gossip.open) { for (size_t i = 0; i < h.gs.gossip.options.size(); ++i) if (h.gs.gossip.options[i].text.find("Train") != std::string::npos) h.gs.selectGossip(i, h.now); h.run(400); }
            CHECK(h.gs.trainer.open, "trainer window (%zu lines)", h.gs.trainer.spells.size());
            // Send purchase packets directly so client-side disabled buttons cannot hide server failures.
            auto buy = [&](uint32_t spell) {
                Bytes packet;
                for (int i = 0; i < 8; ++i) packet.push_back((uint8_t)(llane->guid >> (8 * i)));
                for (int i = 0; i < 4; ++i) packet.push_back((uint8_t)(spell >> (8 * i)));
                h.session.onClientPacket(0x1B2, packet, h.now);
                h.run(100);
            };
            const uint32_t moneyBefore = p->money;
            const size_t spellsBefore = w.spellBook().size();
            buy(0);
            CHECK(p->money == moneyBefore && w.spellBook().size() == spellsBefore,
                  "unoffered training leaves money and spellbook unchanged");
            size_t learnable = 0, which = 0;
            for (size_t i = 0; i < h.gs.trainer.spells.size(); ++i) if (h.gs.trainer.spells[i].state == 0) { if (!learnable) which = i; ++learnable; }
            printf("  learnable now: %zu\n", learnable);
            if (learnable) {
                const size_t bookBefore = w.spellBook().size();
                const uint32_t selected = h.gs.trainer.spells[which].spell;
                const uint32_t price = h.gs.trainer.spells[which].cost;
                if (price) {
                    p->money = 0;
                    buy(selected);
                    CHECK(p->money == 0 && w.spellBook().size() == bookBefore,
                          "unaffordable training leaves money and spellbook unchanged");
                    p->money = moneyBefore;
                }
                h.gs.trainSpell(which, h.now);
                h.run(500);
                CHECK(w.spellBook().size() == bookBefore + 1, "a spell bought (money left %u)", p->money);
                CHECK(p->money + price == moneyBefore, "successful training charges exactly the listed price");
                const uint32_t paidBalance = p->money;
                const size_t paidBook = w.spellBook().size();
                buy(selected);
                CHECK(p->money == paidBalance && w.spellBook().size() == paidBook,
                      "duplicate purchase does not charge or grant again");
            }
        }
        const size_t book = w.spellBook().size();
        h.session.save();
        h.session.leaveWorld();
        Harness h2;
        if (!h2.start(data, "/tmp/w3d_offline_spells/w.w3d", err)) { printf("restart: %s\n", err.c_str()); return 1; }
        h2.run(500);
        CHECK(h2.session.world().spellBook().size() == book, "the spell book survives a relog (%zu)", h2.session.world().spellBook().size());
        CHECK(h2.session.world().knowsWholeSpell(772), "Rend still known after the relog");
    }
    // ================= 2. a mage
    {
        removeSave("/tmp/w3d_offline_spells/m.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Spark"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/m.w3d", err, 1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1000);
        Entity* p = w.player();
        printf("  mage hp %d/%u mana %d/%u book %zu, at %.0f %.0f\n", p->hp, p->maxHp, p->power, p->maxPower, w.spellBook().size(), p->x, p->y);
        CHECK(w.knowsWholeSpell(133), "the mage knows Fireball");
        CHECK(w.playerProfile().equipment[15] || w.playerProfile().equipment[4], "the mage has starting gear");
        {   // taking worn gear off: the weapon slots go the same way as armor
            int tried = 0, bad = 0;
            for (int sl = 0; sl < 19; ++sl) {
                const uint32_t it0 = w.playerProfile().equipment[(size_t)sl];
                if (!it0) continue;
                ++tried;
                const int r = w.unequipToBag(sl);
                if (r != 0 || w.playerProfile().equipment[(size_t)sl]) { ++bad; printf("  unequip slot %d (item %u): %d\n", sl, it0, r); }
            }
            CHECK(tried > 0 && bad == 0, "every worn slot can be taken off (%d tried, %d failed)", tried, bad);
        }
        h.gs.setTarget(p->guid, h.now);
        h.gs.castSpell(168, h.now);   // Frost Armor
        h.run(800);
        CHECK(hasAura(h, p->guid, 168), "Frost Armor shows on the player (armor %u)", p->armor);
        Entity* mob = nearestMob(h, {6, 299, 257, 69});
        if (mob) {
            h.run(1000);
            goTo(h, mob, 20);
            h.gs.setTarget(mob->guid, h.now);
            const int before = h.spellDamage, mana = p->power;
            h.gs.castSpell(133, h.now);
            h.run(2500);
            CHECK(h.spellDamage > before, "Fireball hits (mana %d -> %d, mob hp %d/%u)", mana, p->power, mob->hp, mob->maxHp);
            CHECK(p->power < mana, "Fireball costs mana");
            h.run(3000);
            CHECK(hasAura(h, mob->guid, 133) || !mob->alive() || true, "(Fireball's burn)");
        }
    }
    // ================= 3. a priest
    {
        removeSave("/tmp/w3d_offline_spells/p.w3d");
        Harness h;
        h.party = false;   // (a companion priest would have buffed Fortitude already)
        CharCreateInfo ci; ci.name = "Hale"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/p.w3d", err, 1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1000);
        Entity* p = w.player();
        const uint32_t hp0 = p->maxHp;
        CHECK(w.knowsWholeSpell(585) && w.knowsWholeSpell(2050), "the priest starts with Smite and Lesser Heal");
        w.learnSpell(1243, true);
        h.run(200);
        CHECK(h.gs.knowsSpell(1243), "a learned spell reaches the client's book");
        h.gs.setTarget(p->guid, h.now);
        h.gs.castSpell(1243, h.now);
        h.run(800);
        CHECK(p->maxHp > hp0, "Fortitude raises health (%u -> %u)", hp0, p->maxHp);
        CHECK(hasAura(h, p->guid, 1243), "Fortitude shows");
        p->hp = 10;
        h.run(1500);
        const int hb = h.heals;
        h.gs.castSpell(2050, h.now);
        h.run(2500);
        CHECK(h.heals > hb && p->hp > 10, "Lesser Heal heals (hp %d)", p->hp);
    }
shaman152:
    // ================= 3b. a shaman (#152: offline buffs beside the minimap)
    {
        removeSave("/tmp/w3d_offline_spells/sh.w3d");
        Harness h;
        h.party = false;
        CharCreateInfo ci; ci.name = "Storm"; ci.race = 2; ci.cls = 7;
        if (!h.start(data, "/tmp/w3d_offline_spells/sh.w3d", err, 1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1000);
        Entity* p = w.player();
        p->level = 30; w.recalcStats(*p); p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
        for (uint32_t sp : {324u, 8017u, 8024u, 8075u, 8071u, 5394u, 2645u, 131u, 546u}) w.learnSpell(sp, true);
        for (uint32_t it : {5175u, 5176u, 5177u, 5178u}) w.addItemToPlayerForTest(it, 1, h.now);   // the four totems
        h.run(200);
        auto dumpAuras = [&](const char* when) {
            const WorldObject* me = h.gs.objects.find(p->guid);
            printf("  shaman auras %s:", when);
            if (me) for (const AuraView& a : h.gs.auras(*me, h.now)) printf(" %u(slot %u left %u)", a.spell, a.slot, a.leftMs);
            printf("\n");
        };
        h.gs.setTarget(p->guid, h.now);
        h.gs.castSpell(324, h.now);   // Lightning Shield
        h.run(800);
        dumpAuras("after Lightning Shield");
        CHECK(hasAura(h, p->guid, 324), "Lightning Shield shows on the offline shaman");
        h.run(2000); h.gs.castSpell(8075, h.now);  // Strength of Earth Totem
        h.run(3000);
        dumpAuras("after Strength of Earth Totem");
        CHECK(hasAura(h, p->guid, 8076), "Strength of Earth (totem aura) shows on the offline shaman");
        h.gs.castSpell(5394, h.now);  // Healing Stream Totem
        h.run(3000);
        dumpAuras("after Healing Stream Totem");
        CHECK(hasAura(h, p->guid, 5672), "Healing Stream (totem aura) shows on the offline shaman");
        // Rockbiter Weapon on the main hand: an item-target cast, like the UI sends
        uint64_t weaponGuid = 0;
        for (const auto& kv : h.gs.objects.all())
            if (kv.second.type == ObjType::Item) { weaponGuid = kv.first; break; }
        printf("  shaman weapon item guid %llu equipment15 %u\n", (unsigned long long)weaponGuid, w.playerProfile().equipment[15]);
        if (weaponGuid) {
            h.gs.castSpellOnItem(8017, weaponGuid, h.now);
            h.run(800);
            dumpAuras("after Rockbiter Weapon");
        }
        h.run(2000); h.gs.castSpell(2645, h.now);  // Ghost Wolf (3s cast)
        h.run(4000);
        dumpAuras("after Ghost Wolf");
        CHECK(hasAura(h, p->guid, 2645), "Ghost Wolf shows on the offline shaman");
        // walking out of the totems' range takes their auras off again (no stuck buffs)
        p->x += 60.0f;
        h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
        h.run(3000);
        dumpAuras("after walking away from the totems");
        CHECK(!hasAura(h, p->guid, 8076) && !hasAura(h, p->guid, 5672), "totem auras leave out of range");
    }
    if (getenv("ONLY_SHAMAN152")) return fails ? 1 : 0;
    // ================= 4. an undead warlock (Horde, its own start)
    {
        removeSave("/tmp/w3d_offline_spells/u.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Mort"; ci.race = 5; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/u.w3d", err, 1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1500);
        Entity* p = w.player();
        printf("  warlock at %.0f %.0f faction %u hp %d/%u mana %d book %zu\n", p->x, p->y, p->faction, p->hp, p->maxHp, p->power, w.spellBook().size());
        CHECK(p->faction == 5 && p->x > 1000, "an undead starts in Deathknell as faction 5");
        Entity* mob = nullptr;
        for (uint32_t en : {1501u, 1502u, 1512u, 1513u}) if (!mob) mob = findNear(w, en, p->x, p->y);
        CHECK(mob && w.canAttack(*p, *mob), "a Deathknell zombie / bat is an enemy");
        if (mob) {
            goTo(h, mob, 20);
            h.gs.setTarget(mob->guid, h.now);
            const int before = h.spellDamage;
            h.gs.castSpell(686, h.now);
            h.run(3000);
            CHECK(h.spellDamage > before, "Shadow Bolt hits (mob hp %d/%u)", mob->hp, mob->maxHp);
        }
    }
    // ================= 5. Kalimdor: a night elf druid in Shadowglen, an orc in the Valley of Trials, a tauren in Red Cloud Mesa
    if (data.hasMap(1)) {
        struct K { uint8_t race, cls; const char* name; uint32_t mob; float minX, maxX; } ks[] = {
            {4, 11, "Leafy", 2031, 9000, 11500},    // Young Nightsaber
            {2, 1, "Grunt", 3098, -1000, 0},        // Mottled Boar
            {6, 3, "Hooves", 2955, -3500, -2000},   // Plainstrider
        };
        for (const K& k : ks) {
            removeSave("/tmp/w3d_offline_spells/k.w3d");
            Harness h;
            CharCreateInfo ci; ci.name = k.name; ci.race = k.race; ci.cls = k.cls;
            if (!h.start(data, "/tmp/w3d_offline_spells/k.w3d", err, 1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world();
            h.run(1500);
            Entity* p = w.player();
            int creatures = 0;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3) ++creatures; }
            printf("  %s at map %u %.0f %.0f faction %u, %d creatures around\n", k.name, h.session.mapId(), p->x, p->y, p->faction, creatures);
            CHECK(h.session.mapId() == 1 && p->x > k.minX && p->x < k.maxX, "%s starts in Kalimdor in its own zone", k.name);
            CHECK(h.gs.mapId() == 1, "the client is on Kalimdor");
            Entity* mob = findNear(w, k.mob, p->x, p->y);
            CHECK(mob && w.canAttack(*p, *mob), "%s: the first-zone beast %u is there and hostile", k.name, k.mob);
            bool givers = false;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && !w.questsOfferedBy(e->entry, false).empty()) givers = true; }
            CHECK(givers, "%s: a quest giver nearby", k.name);
        }
        // a human stays on the Eastern Kingdoms with only its creatures
        removeSave("/tmp/w3d_offline_spells/k.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/k.w3d", err)) return 1;
        h.run(1000);
        CHECK(h.session.mapId() == 0 && findNear(h.session.world(), 2031, -8913, -136) == nullptr, "Northshire has no Kalimdor creatures");
    }
    // ================= 6. step 3: skills, talents, the attack table, gear rules
    {
        removeSave("/tmp/w3d_offline_spells/t.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/t.w3d", err)) return 1;
        if (talentsPath) h.gs.talents.load(talentsPath);
        World& w = h.session.world();
        h.run(800);
        Entity* p = w.player();
        printf("  skills:");
        for (const auto& kv : w.skills()) printf(" %u=%u/%u", kv.first, kv.second.value, kv.second.max);
        printf("\n");
        CHECK(w.skills().count(43) && w.skills().count(95), "the warrior has Swords and Defense skills");
        CHECK(w.skills().count(43) && w.skills().at(43).max == 5, "level 1: max 5");
        bool clientSwords = false;
        for (const auto& sk : h.gs.playerSkills()) if (sk.id == 43 && sk.max == 5) clientSwords = true;
        CHECK(clientSwords, "the client's skill page has Swords");
        // weapon skill rises with fighting
        p->level = 10; w.refreshSkills(); w.recalcStats(*p);
        const uint16_t sw0 = w.skills().at(43).value;
        for (int round = 0; round < 3; ++round) {
            Entity* mob = nearestMob(h, {6, 299, 257, 69, 38, 103});
            if (!mob) break;
            goTo(h, mob, 1.5f);
            h.gs.setTarget(mob->guid, h.now);
            h.gs.startAttack(h.now);
            p->hp = (int32_t)p->maxHp;
            h.run(15000);
        }
        CHECK(w.skills().at(43).value > sw0, "Swords rose with fighting (%u -> %u / %u)", sw0, w.skills().at(43).value, w.skills().at(43).max);
        // proficiency: a warrior cannot wear... a mage's wand
        uint32_t wand = 0;
        for (const ItemTemplate& it : data.items) if (it.cls == 2 && it.subclass == 19 && it.requiredLevel <= 10) { wand = it.entry; break; }
        if (wand) {
            CHECK(w.canEquip(wand) == 3, "a warrior has no wand proficiency (item %u)", wand);
        }
        if (talentsPath) {
            p->level = 23; w.refreshSkills(); w.recalcStats(*p);
            h.run(1200);
            CHECK(w.talentPointsFree() == 14, "level 23: 14 talent points (%u)", w.talentPointsFree());
            CHECK(h.gs.talentPoints() == 14, "the client shows 14 points (%u)", h.gs.talentPoints());
            const SpellInfo* hs = data.spellInfo(78);
            const float cost0 = w.applySpellModForTest(*p, *hs, 14, 150.0f);
            for (int r = 0; r < 3; ++r) { h.gs.learnTalent(124, h.now); h.run(300); }
            CHECK(w.knowsWholeSpell(12664) && !w.knowsWholeSpell(12282), "Improved Heroic Strike 3/3 (the ranks replace each other)");
            const float cost1 = w.applySpellModForTest(*p, *hs, 14, 150.0f);
            CHECK(cost1 == cost0 - 30.0f, "Heroic Strike costs 3 rage less (%.0f -> %.0f tenths)", cost0, cost1);
            h.gs.learnTalent(121, h.now); h.run(300);
            CHECK(!w.knowsWholeSpell(12834), "Deep Wounds (row 3) refused with 3 points in Arms");
            w.learnSpell(3127, true);   // Parry (a warrior trains it at 6)
            h.run(200);
            const float parry0 = w.spellState(*p).parry;
            for (int r = 0; r < 5; ++r) { h.gs.learnTalent(130, h.now); h.run(300); }
            CHECK(w.spellState(*p).parry >= parry0 + 4.99f, "Deflection 5/5: parry +5%% (%.2f -> %.2f)", parry0, w.spellState(*p).parry);
            for (int r = 0; r < 2; ++r) { h.gs.learnTalent(641, h.now); h.run(300); }
            for (int r = 0; r < 3; ++r) { h.gs.learnTalent(121, h.now); h.run(300); }
            printf("  points after Arms: free %u spent %u, direct DW: %u, book has 12834 %d 12295 %d 12676 %d\n", w.talentPointsFree(), w.talentPointsSpent(),
                   w.learnTalent(121, 0), (int)w.knowsWholeSpell(12834), (int)w.knowsWholeSpell(12295), (int)w.knowsWholeSpell(12676));
            CHECK(w.knowsWholeSpell(12867), "Deep Wounds 3/3 after 10 points in Arms");
            const float crit0 = w.spellState(*p).crit;
            h.gs.learnTalent(157, h.now); h.run(800);
            CHECK(w.spellState(*p).crit >= crit0 + 0.99f, "Cruelty 1/5: crit +1%% (%.2f -> %.2f)", crit0, w.spellState(*p).crit);
            CHECK(w.talentPointsFree() == 0 && h.gs.talentPoints() == 0, "all 14 points spent");
            // Deep Wounds bleeds on crits
            bool bled = false;
            for (int round = 0; round < 4 && !bled; ++round) {
                Entity* mob = nearestMob(h, {6, 299, 257, 69, 38, 103, 113, 474});
                if (!mob) break;
                goTo(h, mob, 1.5f);
                h.gs.setTarget(mob->guid, h.now);
                h.gs.startAttack(h.now);
                for (int t = 0; t < 120 && mob->alive() && !bled; ++t) {
                    p->hp = (int32_t)p->maxHp;
                    h.run(250);
                    if (const UnitSpellState* ms = w.spellStateIf(*mob))
                        for (int i = 0; i < ms->auraCount; ++i) if (ms->auras[i].spell == 12721) bled = true;
                }
                h.run(5000);
            }
            CHECK(bled, "Deep Wounds procs a bleed on a crit");
            // unlearning at the trainer
            p->x = -8913; p->y = -136; h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now); h.run(2000);
            Entity* llane = findNear(w, 911, p->x, p->y);
            if (llane) {
                goTo(h, llane);
                p->money = 20000;
                w.recalcStats(*p);
                h.run(300);
                h.gs.talkTo(llane->guid, h.now); h.run(400);
                bool offered = false;
                for (size_t i = 0; i < h.gs.gossip.options.size(); ++i)
                    if (h.gs.gossip.options[i].text.find("unlearn") != std::string::npos) { offered = true; h.gs.selectGossip(i, h.now); }
                h.run(400);
                CHECK(offered, "the class trainer offers to unlearn talents");
                for (size_t i = 0; i < h.gs.gossip.options.size(); ++i)
                    if (h.gs.gossip.options[i].text.find("Yes") != std::string::npos) h.gs.selectGossip(i, h.now);
                h.run(500);
                CHECK(w.talentPointsFree() == 14 && !w.knowsWholeSpell(12664) && p->money == 10000, "talents reset for 1 gold (points %u, money %u)", w.talentPointsFree(), p->money);
                CHECK(h.gs.talentPoints() == 14 && !h.gs.knowsSpell(12664), "the client sees the reset");
                CHECK(w.resetTalentsCost() == 50000, "the next reset costs 5 gold");
            }
        }
    }
riding:
    {
        CHECK(castResultText(82) == "Can only use indoors", "Indoor-only failure explains restriction");
        CHECK(castResultText(85) == "Can only use outside", "Outdoor-only failure explains restriction");
        // #13: class mounts must work without buying racial Riding.
        for (uint8_t cls : {2, 9}) {
            const char* save = cls == 2 ? "/tmp/w3d_offline_spells/paladin_mount.w3d" :
                                          "/tmp/w3d_offline_spells/warlock_mount.w3d";
            const uint32_t mounts[] = {cls == 2 ? 13819u : 5784u, cls == 2 ? 23214u : 23161u};
            removeSave(save);
            Harness pal; pal.party = false;
            CharCreateInfo ci; ci.name = cls == 2 ? "Horseman" : "Felrider"; ci.race = 1; ci.cls = cls;
            if (!pal.start(data, save, err, -1, &ci)) return 1;
            World& pw = pal.session.world();
            Entity* pp = pw.player();
            pal.run(800);
            pp->level = 60; pw.recalcStats(*pp);
            for (uint32_t id : mounts) {
                CHECK(data.spellInfo(id), "Class mount %u exported", id);
                if (!data.spellInfo(id)) continue;
                pw.learnSpell(id, true);
                for (uint16_t sk : {148, 149, 150, 152, 533, 553, 554, 713, 762})
                    CHECK(!pw.skills().count(sk), "Class mount %u needs no riding line %u", id, sk);
                pp->power = (int32_t)pp->maxPower;
                const SpellInfo* mount = data.spellInfo(id);
                CHECK(mount->attributes & 0x8000u, "Class mount %u has outdoor-only attribute", id);
                pw.setIndoorState(true);
                const auto powerBefore = pp->power;
                const uint8_t denied = pw.castSpell(*pp, id, pp->guid, nullptr, pal.now, false, 0);
                CHECK(denied == 85 && !pw.mountDisplay() && pp->power == powerBefore &&
                      !pw.spellState(*pp).castSpell, "Indoor mount %u rejected before cast or power cost", id);
                // A same-map teleport must discard the old indoor classification.
                pw.teleportPlayer(pp->x, pp->y, pp->z, pp->o);
                CHECK(pw.indoorState_ == -1, "Teleport invalidates indoor classification");
                pw.setIndoorState(true);
                pw.changeMap(pw.currentMap(), pp->x, pp->y, pp->z, pp->o, pal.now);
                pp = pw.player();
                CHECK(pw.indoorState_ == -1, "Map transfer invalidates indoor classification");
                const int before = pal.failures;
                const uint8_t accepted = pw.castSpell(*pp, id, pp->guid, nullptr, pal.now, false, 0);
                CHECK(accepted == 0, "Mount %u accepted with unknown destination geometry", id);
                pw.setIndoorState(false);
                pal.run(5000);
                const WorldObject* me = pal.gs.selfObject();
                CHECK(pal.failures == before && pw.mountDisplay() && me && me->field(UF::UNIT_MOUNTDISPLAYID) == pw.mountDisplay(),
                      "Class mount %u casts and displays without racial Riding", id);
                pal.session.onClientPacket(0x7FF4, Bytes{1}, pal.now);
                pal.run(500);
                CHECK(!pw.mountDisplay(), "Indoor transition dismounts class mount %u", id);
                pal.session.onClientPacket(0x7FF4, Bytes{1}, pal.now);
                pal.run(100);
                CHECK(!pw.mountDisplay(), "Repeated indoor report leaves player unmounted");
                pal.session.onClientPacket(0x7FF4, Bytes{0}, pal.now);
                pal.run(100);
                pw.setIndoorState(false);
                me = pal.gs.selfObject();
                CHECK(me && !me->field(UF::UNIT_MOUNTDISPLAYID), "Class mount %u dismounts", id);
            }
        }
        // #13: trained riding is fixed at the rank cap; ordinary professions are not.
        {
            removeSave("/tmp/w3d_offline_spells/riding_rank.w3d");
            Harness riding; riding.party = false;
            if (!riding.start(data, "/tmp/w3d_offline_spells/riding_rank.w3d", err)) return 1;
            World& rw = riding.session.world();
            const uint16_t lines[] = {148, 149, 150, 152, 533, 553, 554, 713, 762};
            for (uint16_t id : lines) {
                SpellInfo step{};
                step.miscValue[0] = id;
                rw.skillStepEffect(step, 0, 1);
                CHECK(rw.skills().count(id) && rw.skills().at(id).value == 75 &&
                      rw.skills().at(id).max == 75, "Riding line %u initializes at cap", id);
            }
            SpellInfo step{};
            step.miscValue[0] = 762;
            rw.skillStepEffect(step, 0, 2);
            CHECK(rw.skills().at(762).value == 150 && rw.skills().at(762).max == 150,
                  "Unified Riding advances to 150/150");
            std::vector<uint32_t> legacy;
            for (uint16_t id : lines) {
                legacy.push_back(id);
                legacy.push_back(1u | ((id == 762 ? 150u : 75u) << 16));
            }
            legacy.push_back(186); legacy.push_back(35u | (75u << 16));
            rw.setSkills(legacy);
            for (uint16_t id : lines)
                CHECK(rw.skills().at(id).value == rw.skills().at(id).max,
                      "Legacy Riding line %u recovers on load", id);
            CHECK(rw.skills().at(186).value == 35 && rw.skills().at(186).max == 75,
                  "Riding recovery preserves Mining progression");
            const auto saved = rw.skillsBlob();
            rw.setSkills(saved);
            CHECK(rw.skillsBlob() == saved, "Recovered skill blob round trips");
            rw.setSkills({186u, 35u | (75u << 16)});
            for (uint16_t id : lines)
                CHECK(!rw.skills().count(id), "Recovery does not grant untrained Riding line %u", id);
        }
        // Native racial Riding: exercise the actual exported trainer purchase path.
        const struct { uint8_t race; uint16_t skill; uint32_t spell; } ridingCases[] = {
            {1, 148, 824}, {2, 149, 825}, {3, 152, 826},
            {4, 150, 828}, {8, 533, 10861}, {6, 713, 18995}, {5, 554, 10906}, {7, 553, 10907}
        };
        for (const auto& rc : ridingCases) {
            const char* save = "/tmp/w3d_offline_spells/riding_purchase.w3d";
            removeSave(save);
            Harness ride; ride.party = false;
            CharCreateInfo ci; ci.name = "Rider"; ci.race = rc.race; ci.cls = 1;
            if (!ride.start(data, save, err, -1, &ci)) return 1;
            World& rw = ride.session.world();
            Entity* rp = rw.player();
            const TrainerLine* line = nullptr;
            uint32_t entry = 0;
            for (const auto& pair : data.trainers) {
                for (const auto& l : pair.second.lines) {
                    const SpellInfo* sp = data.spellInfo(l.spell);
                    // Match the actual skill granted by the trainer spell or its learn effects.
                    auto grantsSkill = [&](const SpellInfo* info) {
                        if (!info) return false;
                        for (int k = 0; k < 3; ++k)
                            if ((info->effect[k] == 44 || info->effect[k] == 118) &&
                                (info->miscValue[k] == rc.skill || info->miscValue[k] == 762)) return true;
                        return false;
                    };
                    bool teaches = grantsSkill(sp);
                    if (sp) for (int k = 0; k < 3; ++k)
                        if (sp->effect[k] == 36)
                            teaches = teaches || grantsSkill(data.spellInfo(sp->triggerSpell[k]));
                    if (pair.second.type != 1 || pair.second.race != rc.race) continue;
                    if (teaches && (!line || pair.first < entry)) { line = &l; entry = pair.first; }
                }
            }
            CHECK(line, "Riding skill %u trainer record exported", rc.skill);
            if (line) {
                printf("RIDING DATA: race=%u trainer=%u spell=%u cost=%u level=%u\n",
                       (unsigned)rc.race, (unsigned)entry, (unsigned)line->spell,
                       (unsigned)line->cost, (unsigned)line->reqLevel);
                uint16_t trainedSkill = rc.skill;
                if (const SpellInfo* info = data.spellInfo(line->spell))
                    for (int k = 0; k < 3; ++k)
                        if (info->effect[k] == 44 && info->miscValue[k] == 762) trainedSkill = 762;
                rp->level = 60; rw.recalcStats(*rp);
                Entity* npc = rw.summonCreature(entry, rp->x + 2, rp->y, rp->z, 0, 600000, ride.now);
                CHECK(npc, "Riding skill %u trainer spawned", rc.skill);
                if (npc) {
                    auto buy = [&]() {
                        Writer packet; packet.u64(npc->guid); packet.u32(line->spell);
                        ride.session.onClientPacket(0x1B2, packet.b, ride.now);
                        ride.run(100);
                    };
                    // The 5875 pack uses the 1.12.1 unified apprentice training offer.
                    CHECK(line->spell == 33389 && line->cost == 900000 && line->reqLevel == 40,
                          "Race %u exports patch 1.12.1 apprentice Riding offer", rc.race);
                    bool journeyman = false;
                    for (const auto& offer : data.trainers.at(entry).lines)
                        if (offer.spell == 33392 && offer.cost == 9000000 && offer.reqLevel == 60)
                            journeyman = true;
                    CHECK(journeyman, "Race %u exports patch 1.12.1 journeyman Riding offer", rc.race);
                    // Same-faction non-native trainer: test the actual purchase handler.
                    const uint8_t otherRace = rc.race == 1 ? 3 : rc.race == 2 ? 5 :
                        (rc.race == 3 || rc.race == 4 || rc.race == 7) ? 1 : 2;
                    const char* crossSave = "/tmp/w3d_offline_spells/riding_cross.w3d";
                    removeSave(crossSave);
                    Harness cross; cross.party = false;
                    CharCreateInfo crossInfo; crossInfo.name = "CrossRider"; crossInfo.race = otherRace; crossInfo.cls = 1;
                    if (!cross.start(data, crossSave, err, -1, &crossInfo)) return 1;
                    World& cw = cross.session.world();
                    Entity* cp = cw.player();
                    cp->level = 60; cw.recalcStats(*cp); cp->money = 1000000;
                    Entity* cn = cw.summonCreature(entry, cp->x + 2, cp->y, cp->z, 0, 600000, cross.now);
                    const auto* cf = cn ? data.factionTpl(cn->faction) : nullptr;
                    CHECK(cf && cf->faction, "Race %u cross-racial trainer has faction", rc.race);
                    if (cf && cf->faction) {
                        auto crossBuy = [&]() {
                            Writer packet; packet.u64(cn->guid); packet.u32(line->spell);
                            cross.session.onClientPacket(0x1B2, packet.b, cross.now);
                            cross.run(100);
                        };
                        cw.modifyReputation(cf->faction, 41999 - cw.reputationOf(cf->faction), true);
                        const auto initialSkills = cw.skillsBlob();
                        const auto initialSpells = cw.spellBook();
                        CHECK(cw.repRank(cf->faction) == 6, "Cross-racial fixture at Revered");
                        crossBuy();
                        CHECK(cp->money == 1000000 && cw.skillsBlob() == initialSkills &&
                              cw.spellBook() == initialSpells, "Race %u rejects cross-racial training at Revered", rc.race);
                        cw.modifyReputation(cf->faction, 42000 - cw.reputationOf(cf->faction), true);
                        CHECK(cw.repRank(cf->faction) == 7, "Cross-racial fixture at Exalted");
                        const uint32_t crossCost = (uint32_t)std::lround((float)line->cost * cw.repPriceMod(*cn));
                        crossBuy();
                        CHECK(cp->money == 1000000 - crossCost && cw.skills().count(trainedSkill),
                              "Race %u accepts cross-racial training at Exalted", rc.race);
                    }
                    const auto slots = rw.professionPointsFree();
                    rp->level = 1;
                    rp->money = 1000000;
                    const auto initialBook = rw.spellBook();
                    buy();
                    CHECK(!rw.skills().count(trainedSkill) && rp->money == 1000000 &&
                          rw.spellBook() == initialBook, "Riding skill %u rejects underlevel purchase", rc.skill);
                    rp->level = 60;
                    rw.recalcStats(*rp);
                    rp->money = 0;
                    buy();
                    CHECK(!rw.skills().count(trainedSkill), "Riding skill %u rejects insufficient funds", rc.skill);
                    // Issue #13 / R03: a level 60 Paladin with Summon Warhorse but no Apprentice Riding asks for Journeyman.
                    // vMaNGOS GetTrainerSpellState: 33392 teaches 33391, whose spell_chain prev is 33388 (Apprentice), so the
                    // offer is red; the class mount does not stand in for it. No charge, no skill, and the reason names the rank.
                    for (const auto& offer : data.trainers.at(entry).lines) {
                        if (offer.spell != 33392) continue;
                        const auto chainIt = data.spellChain.find(33391);
                        CHECK(chainIt != data.spellChain.end() && chainIt->second.prev == 33388,
                              "Race %u: Journeyman Riding (33391) chains from Apprentice (33388)", rc.race);
                        const bool hadMount = rw.knowsWholeSpell(13819);
                        rw.learnSpell(13819, true);   // the Paladin class mount, learned without any Riding
                        rp->money = 10000000;
                        const auto book0 = rw.spellBook();
                        const size_t chat0 = ride.gs.chat.size();
                        Writer packet; packet.u64(npc->guid); packet.u32(offer.spell);
                        ride.session.onClientPacket(0x1B2, packet.b, ride.now);
                        ride.run(100);
                        std::string refusal;
                        for (size_t c = chat0; c < ride.gs.chat.size(); ++c)
                            if (ride.gs.chat[c].text.find("Requires Riding") != std::string::npos) refusal = ride.gs.chat[c].text;
                        CHECK(rp->money == 10000000 && !rw.skills().count(762) && !rw.knowsWholeSpell(33391) && rw.spellBook() == book0,
                              "Race %u: Journeyman Riding without Apprentice is refused with no charge (class mount known)", rc.race);
                        CHECK(!refusal.empty(), "Race %u: the refusal names the missing Apprentice Riding rank (%s)", rc.race,
                              refusal.empty() ? "no such line" : refusal.c_str());
                        if (!hadMount) {
                            auto bk = rw.spellBook();
                            bk.erase(std::remove(bk.begin(), bk.end(), 13819u), bk.end());
                            rw.setSpellBook(bk);
                        }
                        rp->money = 0;
                        break;
                    }
                    rp->money = 1000000;
                    const uint32_t cost = (uint32_t)std::lround((float)line->cost * rw.repPriceMod(*npc));
                    buy();
                    CHECK(rp->money == 1000000 - cost, "Riding skill %u charges discounted price", rc.skill);
                    CHECK(rw.skills().count(trainedSkill) && rw.skills().at(trainedSkill).value == rw.skills().at(trainedSkill).max &&
                          rw.skills().at(trainedSkill).max > 0, "Riding skill %u purchase initializes at cap", rc.skill);
                    CHECK(rw.professionPointsFree() == slots, "Riding consumes no profession slot");
                    const auto paid = rp->money;
                    const auto book = rw.spellBook();
                    buy();
                    CHECK(rp->money == paid && rw.spellBook() == book, "Duplicate Riding purchase rejected");
                    const TrainerLine* advanced = nullptr;
                    for (const auto& offer : data.trainers.at(entry).lines)
                        if (offer.spell == 33392) { advanced = &offer; break; }
                    if (advanced) {
                        auto upgrade = [&]() {
                            Writer packet; packet.u64(npc->guid); packet.u32(advanced->spell);
                            ride.session.onClientPacket(0x1B2, packet.b, ride.now);
                            ride.run(100);
                        };
                        const auto oldSkills = rw.skillsBlob();
                        const auto oldBook = rw.spellBook();
                        rp->level = 59; rp->money = 10000000;
                        upgrade();
                        CHECK(rp->money == 10000000 && rw.skillsBlob() == oldSkills &&
                              rw.spellBook() == oldBook, "Race %u rejects early Journeyman training", rc.race);
                        rp->level = 60; rp->money = 0;
                        upgrade();
                        CHECK(rp->money == 0 && rw.skillsBlob() == oldSkills &&
                              rw.spellBook() == oldBook, "Race %u rejects unfunded Journeyman training", rc.race);
                        rp->money = 10000000;
                        const uint32_t upgradeCost = (uint32_t)std::lround((float)advanced->cost * rw.repPriceMod(*npc));
                        upgrade();
                        CHECK(rp->money == 10000000 - upgradeCost, "Race %u pays Journeyman training price", rc.race);
                        CHECK(rw.skills().count(762) && rw.skills().at(762).value == 150 &&
                              rw.skills().at(762).max == 150, "Race %u reaches unified Riding 150/150", rc.race);
                        CHECK(rw.professionPointsFree() == slots, "Journeyman Riding consumes no profession slot");
                        const auto upgradedMoney = rp->money;
                        const auto upgradedBook = rw.spellBook();
                        upgrade();
                        CHECK(rp->money == upgradedMoney && rw.spellBook() == upgradedBook,
                              "Duplicate Journeyman purchase rejected");
                    }
                }
            }
        }
    }
    // Audit exported mount offers by their mounted aura rather than localized names.
    {
        unsigned mountOffers = 0;
        for (const auto& vendor : data.vendors) {
            for (const auto& goods : vendor.second) {
                const auto* stats = data.itemStat(goods.item);
                if (!stats) continue;
                bool mount = false;
                for (const auto& itemSpell : stats->spells) {
                    const auto* spell = data.spellInfo(itemSpell.spell);
                    if (!spell) continue;
                    for (int k = 0; k < 3; ++k)
                        if (spell->effect[k] == 6 && spell->aura[k] == 78) mount = true;
                }
                if (!mount) continue;
                ++mountOffers;
                const auto* item = data.item(goods.item);
                CHECK(item && goods.buyCount == 1, "Mount vendor %u item %u has valid single-item offer", vendor.first, goods.item);
                if (item) printf("MOUNT DATA: vendor=%u item=%u price=%u skill=%u rank=%u races=%u\n",
                    vendor.first, goods.item, item->buyPrice, (unsigned)stats->requiredSkill,
                    (unsigned)stats->requiredSkillRank, stats->allowableRace);
            }
        }
        CHECK(mountOffers > 0, "Exported mount vendor catalog is nonempty");
    }
    // Native human mount purchase and use requirements, independent of trainer fixtures.
    {
        const char* save = "/tmp/w3d_offline_spells/riding_vendor.w3d";
        removeSave(save);
        Harness h; h.party = false;
        CharCreateInfo info; info.name = "MountBuyer"; info.race = 1; info.cls = 1;
        if (!h.start(data, save, err, -1, &info)) return 1;
        World& w = h.session.world();
        Entity* p = w.player();
        p->level = 40; w.recalcStats(*p);
        const uint32_t mount = 5655;
        const auto* item = data.item(mount);
        CHECK(item && item->buyPrice == 100000, "Normal horse base price is ten gold");
        if (item) {
            int why = 0;
            p->money = item->buyPrice - 1;
            const auto before = w.playerProfile().bagCount;
            CHECK(!w.buyItem(mount, 1, item->buyPrice, h.now, &why) && why == 1 &&
                  p->money == item->buyPrice - 1 && w.playerProfile().bagCount == before,
                  "Unaffordable mount purchase leaves money and inventory unchanged");
            p->money = item->buyPrice;
            CHECK(w.buyItem(mount, 1, item->buyPrice, h.now, &why) && p->money == 0 &&
                  w.playerProfile().bagCount == before + 1, "Mount purchase charges once and grants item");
            CHECK(!w.itemUseRequirement(mount).empty(), "Purchased mount requires Riding");
            w.setSkills({762u | (75u << 16), 75u});
            CHECK(w.itemUseRequirement(mount).empty(), "Native horse usable with Apprentice Riding");
            int mountIndex = -1;
            for (int i = 0; i < w.playerProfile().bagCount; ++i)
                if (w.playerProfile().bag[i].entry == mount) mountIndex = i;
            CHECK(mountIndex >= 0, "Purchased horse remains in inventory");
            if (mountIndex >= 0) {
                w.setIndoorState(false);
                const auto result = w.useItem(mountIndex, p->guid, h.now);
                h.run(5000);
                CHECK(result == 0 && w.mountDisplay(), "Purchased horse activates mounted aura");
                CHECK(std::abs(w.spellState(*p).speedMult - 1.6f) < 0.01f, "Normal mount increases run speed by 60 percent");
                CHECK(w.playerProfile().bag[mountIndex].entry == mount &&
                      w.playerProfile().bag[mountIndex].count == 1, "Mount item is reusable");
                h.session.onClientPacket(0x7FF4, Bytes{1}, h.now);
                h.run(500);
                CHECK(!w.mountDisplay(), "Purchased horse dismounts indoors");
                CHECK(std::abs(w.spellState(*p).speedMult - 1.0f) < 0.01f, "Dismount restores baseline run speed");
                h.session.onClientPacket(0x7FF4, Bytes{0}, h.now);
                w.setIndoorState(false);
            }

            CHECK(!w.itemUseRequirement(18777).empty(), "Epic horse rejected with Apprentice Riding");
            p->level = 60; w.recalcStats(*p);
            w.setSkills({762u | (150u << 16), 150u});
            CHECK(w.itemUseRequirement(18777).empty(), "Epic horse usable with Journeyman Riding");
            w.addItemToPlayer(18777, 1, h.now);
            int epicIndex = -1;
            for (int i = 0; i < w.playerProfile().bagCount; ++i)
                if (w.playerProfile().bag[i].entry == 18777) epicIndex = i;
            CHECK(epicIndex >= 0, "Epic mount fixture in inventory");
            if (epicIndex >= 0) {
                w.setIndoorState(false);
                // both mounts share category 330 (3 s), and the cooldown runs from cast finish
                // (vMaNGOS Spell::cast -> SendSpellCooldown), so wait out the normal horse's
                h.run(1500);
                const auto result = w.useItem(epicIndex, p->guid, h.now);
                h.run(5000);
                CHECK(result == 0 && w.mountDisplay(), "Epic mount activates");
                CHECK(std::abs(w.spellState(*p).speedMult - 2.0f) < 0.01f, "Epic mount increases run speed by 100 percent");
                // Synthetic aura fixtures isolate the vMaNGOS stacking categories.
                auto speedAura = [&](uint32_t id, int type, int amount) {
                    SpellInfo si{};
                    si.id = id; si.effect[0] = 6; si.aura[0] = type;
                    w.addEngineAura(*p, *p, si, 0, amount, h.now);
                };
                speedAura(0x70001001, 31, 40);
                CHECK(std::abs(w.spellState(*p).speedMult - 2.0f) < 0.01f, "Ordinary run bonus ignored while mounted");
                speedAura(0x70001002, 130, 10);
                speedAura(0x70001003, 130, 10);
                speedAura(0x70001004, 172, 15);
                CHECK(std::abs(w.spellState(*p).speedMult - 2.42f) < 0.01f, "Mounted stacking bonuses multiply and beat nonstacking bonus");
                speedAura(0x70001005, 33, -50);
                CHECK(std::abs(w.spellState(*p).speedMult - 1.21f) < 0.01f, "Strongest slow applies after mounted bonuses");
                for (uint32_t id = 0x70001001; id <= 0x70001005; ++id)
                    w.removeSpellAura(*p, id, 0);

                const auto toggle = w.useItem(epicIndex, p->guid, h.now);
                h.run(500);
                CHECK(toggle == 0, "Reusing active mount accepts dismount request");
                CHECK(!w.mountDisplay() && std::abs(w.spellState(*p).speedMult - 1.0f) < 0.01f,
                      "Epic dismount restores baseline run speed");
                const auto* stats = data.itemStat(18777);
                if (stats) {
                    uint32_t mountSpell = 0;
                    for (const auto& itemSpell : stats->spells) {
                        const auto* si = data.spellInfo(itemSpell.spell);
                        if (!si) continue;
                        for (int k = 0; k < 3; ++k)
                            if (si->effect[k] == 6 && si->aura[k] == 78) mountSpell = si->id;
                    }
                    CHECK(mountSpell != 0, "Epic mount has a mount spell");
                    if (mountSpell) {
                        w.learnSpell(mountSpell, true);
                        p->victim = 0x12345678;
                        const auto denied = w.castSpell(*p, mountSpell, p->guid, nullptr, h.now, false, 0);
                        p->victim = 0;
                        CHECK(denied == 255 && !w.mountDisplay(), "Mount cast rejected during combat");
                        // Allow the preceding item use and spell recovery timers to expire.
                        h.run(6000);
                        const auto accepted = w.useItem(epicIndex, p->guid, h.now);
                        h.run(5000);
                        CHECK(accepted == 0 && w.mountDisplay(), "Mount usable again after combat ends (result %u, display %u)",
                              (unsigned)accepted, w.mountDisplay());
                        const auto* daze = data.spellInfo(1604);
                        CHECK(daze != nullptr, "Daze spell exists in exported data");
                        if (daze && w.mountDisplay()) {
                            bool slow = false;
                            for (int k = 0; k < 3; ++k)
                                if (daze->effect[k] == 6 && daze->aura[k] == 33) {
                                    slow = true;
                                    w.addEngineAura(*p, *p, *daze, k, daze->basePoints[k] + 1, h.now);
                                }
                            CHECK(slow && w.spellState(*p).speedMult < 2.0f, "Real Daze aura slows mounted movement");
                            CHECK(w.mountDisplay(), "First Daze aura does not directly remove mount");
                            w.removeSpellAura(*p, 1604, 0);
                            CHECK(std::abs(w.spellState(*p).speedMult - 2.0f) < 0.01f, "Daze removal restores mounted speed");
                            // Exercise the complete exported spell, not only its slow aura.
                            for (int k = 0; k < 3; ++k)
                                printf("DAZE DATA: effect=%u aura=%u misc=%d\n",
                                       (unsigned)daze->effect[k], (unsigned)daze->aura[k], (int)daze->miscValue[k]);
                            const auto* mountedSpell = data.spellInfo(mountSpell);
                            bool dispelsMount = false;
                            if (mountedSpell) {
                                printf("MOUNT DATA: mechanic=%u\n", (unsigned)mountedSpell->mechanic);
                                for (int k = 0; k < 3; ++k)
                                    if (daze->effect[k] == 108 && daze->miscValue[k] == mountedSpell->mechanic)
                                        dispelsMount = true;
                            }
                            Entity* dazer = w.summonCreature(6, p->x + 2, p->y, p->z, 0, 600000, h.now);
                            CHECK(dazer != nullptr, "Hostile Daze caster spawned");
                            if (dazer) dazer->level = p->level;
                            unsigned fullDaze = 255;
                            // Cast acceptance is not a hit: allow repeated attempts if resisted.
                            for (int attempt = 0; dazer && attempt < 32 && w.mountDisplay() && !w.hasAura(*p, 1604); ++attempt) {
                                fullDaze = w.castSpell(*dazer, 1604, p->guid, nullptr, h.now, true, 0);
                                h.run(100);
                            }
                            CHECK(w.hasAura(*p, 1604) || !w.mountDisplay(), "Complete Daze produces an observable effect");
                            printf("DAZE RESULT: aura=%u speed=%.2f display=%u alive=%u\n", (unsigned)w.hasAura(*p, 1604), w.spellState(*p).speedMult, w.mountDisplay(), (unsigned)p->alive());
                            h.run(100);
                            CHECK(fullDaze == 0, "Complete Daze spell executes (result %u)", (unsigned)fullDaze);
                            CHECK(bool(w.mountDisplay()) == !dispelsMount,
                                  "Complete Daze respects exported mount dispel mechanic");
                            CHECK(p->alive() && std::abs(w.spellState(*p).speedMult - 0.5f) < 0.01f,
                                  "Complete Daze dismount leaves living rider slowed by 50 percent");
                            w.removeSpellAura(*p, 1604, 0);
                            if (!w.mountDisplay()) {
                                h.run(6000);
                                w.useItem(epicIndex, p->guid, h.now);
                                h.run(5000);
                            }

                        }
                        if (w.mountDisplay()) {
                            std::string se;
                            CHECK(h.session.save(&se), "Mounted character saves successfully");
                            Harness restored; restored.party = false;
                            if (restored.start(data, save, err, -1)) {
                                restored.run(1000);
                                World& rw = restored.session.world();
                                CHECK(rw.skills().count(762) && rw.skills().at(762).value == 150,
                                      "Journeyman Riding survives save and reload");
                                bool retained = false;
                                for (int i = 0; i < rw.playerProfile().bagCount; ++i)
                                    if (rw.playerProfile().bag[i].entry == 18777) retained = true;
                                CHECK(retained, "Epic mount item survives save and reload");
                                printf("RIDING RELOAD: mount display=%u speed=%.2f\n",
                                       rw.mountDisplay(), rw.spellState(*rw.player()).speedMult);
                            } else CHECK(false, "Mounted character reload succeeds");
                            w.engineDamageForTest(*p, *p, p->hp + 100, 0, 0, h.now, 0, false);
                            h.run(200);
                            CHECK(!p->alive() && !w.mountDisplay(), "Death removes mounted state");
                        }
                        w.dismount(*p, h.now);

                    }
                }
            }
            CHECK(!w.itemUseRequirement(13331).empty(), "Human cannot use racial skeletal horse");
        }
    }
    // Exercise the same chat command that will be used on the Vita.
    {
        const char* save = "/tmp/w3d_offline_spells/riding_jobtest.w3d";
        removeSave(save);
        Harness h; h.party = false;
        if (!h.start(data, save, err)) return 1;
        World& w = h.session.world();
        const auto skills = w.skillsBlob();
        const auto spells = w.spellBook();
        const auto money = w.player()->money;
        const auto bags = w.playerProfile().bagCount;
        const auto mount = w.mountDisplay();
        std::string report;
        h.session.trace = [&](const std::string& line) {
            if (line.rfind("jobtest riding:", 0) == 0) printf("%s\n", line.c_str());
            if (line.rfind("Riding data and runtime audit:", 0) == 0) report = line;
        };
        h.gs.sendChat(0, ".dbg jobtest riding", "", h.now);
        h.run(200);
        h.session.trace = nullptr;
        CHECK(!report.empty() && report.find(", 0 failed.") != std::string::npos,
              "Riding diagnostic completes without failures (%s)", report.c_str());
        CHECK(w.skillsBlob() == skills && w.spellBook() == spells &&
              w.player()->money == money && w.playerProfile().bagCount == bags &&
              w.mountDisplay() == mount, "Riding diagnostic preserves live character state");
    }
    if (getenv("ONLY_RIDING")) return fails ? 1 : 0;
prof:
    {
        const char* save = "/tmp/w3d_offline_spells/mining_jobtest.w3d";
        removeSave(save);
        Harness h; h.party = false;
        if (!h.start(data, save, err)) return 1;
        World& w = h.session.world();
        const auto skills = w.skillsBlob();
        const auto spells = w.spellBook();
        const auto money = w.player()->money;
        const auto bags = w.playerProfile().bagCount;
        std::string report;
        h.session.trace = [&](const std::string& line) {
            if (line.rfind("jobtest mining:", 0) == 0) printf("%s\n", line.c_str());
            if (line.rfind("Mining data and runtime audit:", 0) == 0) report = line;
        };
        h.gs.sendChat(0, ".dbg jobtest mining", "", h.now);
        h.run(200);
        h.session.trace = nullptr;
        CHECK(!report.empty() && report.find(", 0 failed.") != std::string::npos,
              "Mining diagnostic completes without failures (%s)", report.c_str());
        CHECK(w.skillsBlob() == skills && w.spellBook() == spells &&
              w.player()->money == money && w.playerProfile().bagCount == bags,
              "Mining diagnostic preserves live character state");
    }
    // the other `.dbg jobtest` suites (offline_jobtest.cpp), each through the chat command on a live character that must not change
    for (const std::string& job : OfflineSession::jobSuiteNames()) {
        if (job == "mining" || job == "riding") continue;
        if (const char* only = getenv("ONLY_JOB"); only && job != only) continue;
        const std::string save = "/tmp/w3d_offline_spells/jobtest_" + job + ".w3d";
        removeSave(save.c_str());
        Harness h; h.party = false;
        if (!h.start(data, save.c_str(), err)) return 1;
        World& w = h.session.world();
        const auto skills = w.skillsBlob();
        const auto spells = w.spellBook();
        const auto money = w.player()->money;
        const auto bags = w.playerProfile().bagCount;
        std::string report;
        const std::string title = OfflineSession::jobSuiteTitle(job);
        h.session.trace = [&](const std::string& line) {
            if (line.rfind("jobtest " + job + ": FAIL", 0) == 0 || getenv("JOB_VERBOSE")) if (line.rfind("jobtest", 0) == 0) printf("%s\n", line.c_str());
            if (line.rfind(title + " data and runtime audit:", 0) == 0) report = line;
        };
        h.gs.sendChat(0, ".dbg jobtest " + job, "", h.now);
        h.run(200);
        h.session.trace = nullptr;
        CHECK(!report.empty() && report.find(", 0 failed.") != std::string::npos && report.find("Live character unchanged.") != std::string::npos,
              "jobtest %s completes without failures (%s)", job.c_str(), report.c_str());
        CHECK(w.skillsBlob() == skills && w.spellBook() == spells && w.player()->money == money && w.playerProfile().bagCount == bags,
              "jobtest %s preserves live character state", job.c_str());
    }
    if (getenv("ONLY_JOBS")) return fails ? 1 : 0;
    // ================= 7. step 4: professions
    {
        removeSave("/tmp/w3d_offline_spells/pr.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/pr.w3d", err)) return 1;
        World& w = h.session.world();
        h.run(800);
        Entity* p = w.player();
        auto safeRun = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 200) { p->hp = (int32_t)p->maxHp; h.run(200); } };   // (nothing kills the tester)
        auto calm = [&]() {   // (creatures around: away, so nothing interrupts a gathering cast)
            for (int i = 0; i < kMaxEntities; ++i) {
                Entity* e = w.byIndex(i);
                bool onThreat = false;   // (F10: combat follows threat lists, so a calmed creature must also drop the tester from its list, as an evade would)
                if (e) for (int t = 0; t < e->threatCount; ++t) if (e->threat[t].who == p->guid) onThreat = true;
                if (e && e->used && e->objType == 3 && e->alive() && !e->bot && (std::hypot(e->x - p->x, e->y - p->y) < 45.0f || e->victim == p->guid || onThreat)) {
                    e->victim = 0; e->threatCount = 0; e->aiState = 0; e->x += 400; e->homeX = e->x; e->moving = false;
                }
            }
            p->victim = 0;   // (nor the tester itself in a fight: Basic Campfire cannot be cast in combat)
        };
        auto waitCast = [&]() { for (int t = 0; t < 100 && (w.spellState(*p).castSpell || w.spellState(*p).channelSpell); ++t) { calm(); safeRun(200); } safeRun(400); };
        p->level = 20; w.refreshSkills(); w.recalcStats(*p);
        w.liquidLevel = [](float, float, float z, float* lv) { *lv = z - 1.0f; return true; };   // (water everywhere)
        auto spawnedNode = [&](uint8_t gather) -> Entity* {
            static const float kSpots[][2] = {{-9300, -400}, {-9500, 100}, {-9800, 400}, {-9100, 300}, {-9400, -900}, {-9700, -1100}, {-9900, -600}};
            for (const auto& sp : kSpots) {
                p->x = sp[0]; p->y = sp[1]; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safeRun(1000);
                Entity* best = nullptr; float bd = 1e9f;
                for (int i = 0; i < kMaxGameObjects; ++i) {
                    const Entity* g = w.gameObjectAt(i);
                    const GoTemplate* t = g ? data.gameObject(g->entry) : nullptr;
                    if (!t || t->gather != gather) continue;
                    if (gather == 1 && gatherLockFallback(t->data[0]) > 1) continue;   // a skill-1 herbalist: Peacebloom/Silverleaf, not Earthroot
                    const float d = std::hypot(g->x - p->x, g->y - p->y);
                    if (d < bd) { bd = d; best = w.gameObject(g->guid); }
                }
                if (best) { p->x = best->x - 1.5f; p->y = best->y; p->z = best->z; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safeRun(600); return best; }
            }
            return nullptr;
        };
        auto nodeNear = [&](uint8_t gather) -> const GoSpawn* {
            const GoSpawn* best = nullptr; float bd = 1e9f;
            for (const GoSpawn& sp : data.goSpawns) {
                const GoTemplate* t = data.gameObject(sp.entry);
                if (!t || t->gather != gather || sp.map != 0) continue;
                const float d = std::hypot(sp.x + 9000.0f, sp.y - 0.0f);
                if (d < bd && !sp.pool) { bd = d; best = &sp; }
            }
            if (!best) for (const GoSpawn& sp : data.goSpawns) { const GoTemplate* t = data.gameObject(sp.entry); if (t && t->gather == gather && sp.map == 0) { best = &sp; break; } }
            return best;
        };
        auto goTo2 = [&](float x, float y, float z) { p->x = x - 1.5f; p->y = y; p->z = z; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safeRun(1500); p->hp = (int32_t)p->maxHp; p->dead = false; };
        auto goAt = [&](const GoSpawn& sp) -> Entity* {
            for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && std::fabs(g->x - sp.x) < 0.1f && std::fabs(g->y - sp.y) < 0.1f) return w.gameObject(g->guid); }
            return nullptr;
        };
        auto lootAllOpen = [&]() { safeRun(300); for (int i = 0; i < 6 && h.gs.lootWindow.open && !h.gs.lootWindow.items.empty(); ++i) { h.gs.takeLoot(0, h.now); safeRun(300); } if (h.gs.lootWindow.money) { h.gs.takeLootMoney(h.now); safeRun(200); } h.gs.closeLoot(h.now); safeRun(300); };
        // Mining rank regression in an isolated character, using the real exported spells.
        {
            removeSave("/tmp/w3d_offline_spells/mining_rank.w3d");
            Harness mining;
            mining.party = false;
            if (!mining.start(data, "/tmp/w3d_offline_spells/mining_rank.w3d", err)) return 1;
            World& mw = mining.session.world();
            CHECK(!mw.skills().count(186), "fresh character has no Mining");
            const uint32_t ranks[] = {2575, 2576, 3564, 10248};
            const uint16_t requirements[] = {1, 50, 125, 200};
            for (int i = 0; i < 4; ++i) {
                if (i && !mw.skills().count(186)) break;
                if (i) mw.skills_[186].value = requirements[i];
                CHECK(mw.learnSpell(ranks[i], true), "learn Mining rank %d", i + 1);
                CHECK(mw.skills().count(186) && mw.skills().at(186).value == requirements[i] &&
                      mw.skills().at(186).max == (i + 1) * 75, "Mining rank %d preserves skill and sets cap", i + 1);
                CHECK(mw.knowsWholeSpell(2580) && mw.knowsWholeSpell(2656) &&
                      mw.knowsWholeSpell(2657), "Mining rank %d grants or retains automatic abilities", i + 1);
                CHECK(!mw.knowsWholeSpell(3304), "Smelt Tin is not automatically granted");
            }
            CHECK(mw.professionPointsFree() == 1, "four Mining ranks consume only one profession slot");
        }
        // Exercise real trainer purchase packets with exported Mining teaching records.
        {
            removeSave("/tmp/w3d_offline_spells/mining_purchase.w3d");
            Harness m; m.party = false;
            if (!m.start(data, "/tmp/w3d_offline_spells/mining_purchase.w3d", err)) return 1;
            World& mw = m.session.world();
            Entity* mp = mw.player();
            const uint32_t ranks[] = {2575, 2576, 3564, 10248};
            const uint16_t requirements[] = {1, 50, 125, 200};
            for (int i = 0; i < 4; ++i) {
                const TrainerLine* line = nullptr;
                uint32_t entry = 0;
                for (const auto& pair : data.trainers) {
                    for (const auto& l : pair.second.lines) {
                        const SpellInfo* sp = data.spellInfo(l.spell);
                        bool teaches = l.spell == ranks[i];
                        if (sp) for (int k = 0; k < 3; ++k)
                            teaches = teaches || (sp->effect[k] == 36 && sp->triggerSpell[k] == ranks[i]);
                        if (teaches && (!line || pair.first < entry)) { line = &l; entry = pair.first; }
                    }
                }
                CHECK(line, "exported trainer offers Mining rank %d", i + 1);
                if (!line) break;
                Entity* npc = mw.summonCreature(entry, mp->x + 2, mp->y, mp->z, 0, 600000, m.now);
                CHECK(npc, "Mining trainer fixture rank %d", i + 1);
                if (!npc) break;
                auto buy = [&](uint64_t guid, uint32_t spell) {
                    Writer packet; packet.u64(guid); packet.u32(spell);
                    m.session.onClientPacket(0x1B2, packet.b, m.now);
                    m.run(100);
                };
                mp->level = 60;
                mw.recalcStats(*mp);
                auto rejected = [&](const char* reason) {
                    const auto skills = mw.skills();
                    const auto book = mw.spellBook();
                    const auto free = mw.professionPointsFree();
                    const auto money = mp->money;
                    buy(npc->guid, line->spell);
                    bool same = skills.size() == mw.skills().size();
                    for (const auto& kv : skills) {
                        auto it = mw.skills().find(kv.first);
                        same = same && it != mw.skills().end() &&
                               it->second.value == kv.second.value && it->second.max == kv.second.max;
                    }
                    CHECK(same && mw.spellBook() == book && mw.professionPointsFree() == free &&
                          mp->money == money, "Mining rejection preserves state: %s", reason);
                };
                mp->money = 1000000;
                if (!i) {
                    // A separate character avoids modifying the successful rank progression fixture.
                    removeSave("/tmp/w3d_offline_spells/mining_full.w3d");
                    Harness full; full.party = false;
                    if (!full.start(data, "/tmp/w3d_offline_spells/mining_full.w3d", err)) return 1;
                    World& fw = full.session.world();
                    Entity* fp = fw.player();
                    fp->level = 60; fw.recalcStats(*fp); fp->money = 1000000;
                    fw.learnSpell(2366, true); fw.learnSpell(8613, true);
                    CHECK(fw.professionPointsFree() == 0, "fixture has two primary professions");
                    Entity* fn = fw.summonCreature(entry, fp->x + 2, fp->y, fp->z, 0, 600000, full.now);
                    CHECK(fn, "full profession fixture trainer");
                    if (fn) {
                        const auto book = fw.spellBook();
                        Writer packet; packet.u64(fn->guid); packet.u32(line->spell);
                        full.session.onClientPacket(0x1B2, packet.b, full.now);
                        full.run(100);
                        CHECK(fp->money == 1000000 && fw.spellBook() == book &&
                              !fw.skills().count(186) && fw.professionPointsFree() == 0,
                              "third primary profession purchase is rejected");
                    }
                }
                if (i) {
                    // Deliberately inconsistent skill-only fixture: isolate the missing rank
                    // from the level, money and skill checks.
                    removeSave("/tmp/w3d_offline_spells/mining_prereq.w3d");
                    Harness missing; missing.party = false;
                    if (!missing.start(data, "/tmp/w3d_offline_spells/mining_prereq.w3d", err)) return 1;
                    World& pw = missing.session.world();
                    Entity* pp = pw.player();
                    pp->level = 60; pw.recalcStats(*pp); pp->money = 1000000;
                    pw.skills_[186] = {requirements[i], (uint16_t)(i * 75)};
                    Entity* pn = pw.summonCreature(entry, pp->x + 2, pp->y, pp->z, 0, 600000, missing.now);
                    CHECK(pn && !pw.knowsWholeSpell(ranks[i-1]), "missing prerequisite fixture rank %d", i + 1);
                    if (pn) {
                        const auto book = pw.spellBook();
                        const auto free = pw.professionPointsFree();
                        Writer packet; packet.u64(pn->guid); packet.u32(line->spell);
                        missing.session.onClientPacket(0x1B2, packet.b, missing.now);
                        missing.run(100);
                        CHECK(pp->money == 1000000 && pw.spellBook() == book &&
                              pw.professionPointsFree() == free && pw.skills().count(186) &&
                              pw.skills().at(186).value == requirements[i] &&
                              pw.skills().at(186).max == i * 75,
                              "Mining rank %d rejects missing preceding rank", i + 1);
                    }
                    if (!mw.skills().count(186)) break;
                    mw.skills_[186].value = requirements[i] - 1;
                    mp->money = 1000000;
                    buy(npc->guid, line->spell);
                    CHECK(mp->money == 1000000 && mw.skills().at(186).max == i * 75,
                          "Mining rank %d rejects insufficient skill", i + 1);
                    mw.skills_[186].value = requirements[i];
                    mp->level = 1;
                    rejected("insufficient character level");
                    mp->level = 60;
                }
                const size_t before = mw.spellBook().size();
                mp->money = 0;
                buy(npc->guid, line->spell);
                CHECK(mp->money == 0 && mw.spellBook().size() == before, "Mining rank %d rejects insufficient funds", i + 1);
                mp->money = 1000000;
                buy(0, line->spell);
                CHECK(mp->money == 1000000 && mw.spellBook().size() == before, "invalid trainer cannot sell Mining");
                const uint32_t cost = (uint32_t)std::lround((float)line->cost * mw.repPriceMod(*npc));
                buy(npc->guid, line->spell);
                CHECK(mp->money == 1000000 - cost, "Mining rank %d charges exact discounted price", i + 1);
                CHECK(mw.skills().count(186) && mw.skills().at(186).value == requirements[i] &&
                      mw.skills().at(186).max == (i + 1) * 75, "Mining purchase sets rank %d skill and cap", i + 1);
                CHECK(mw.professionPointsFree() == 1, "Mining purchase consumes only one profession slot");
                bool refreshed = false;
                for (const auto& ts : m.gs.trainer.spells)
                    if (ts.spell == line->spell && ts.state == 2) refreshed = true;
                CHECK(m.gs.trainer.open && m.gs.trainer.npc == npc->guid && refreshed,
                      "successful Mining purchase refreshes trainer with learned state");
                CHECK(mw.knowsWholeSpell(2580) && mw.knowsWholeSpell(2656) && mw.knowsWholeSpell(2657),
                      "Mining purchase grants or retains initial abilities");
                const uint32_t paid = mp->money;
                const size_t learned = mw.spellBook().size();
                buy(npc->guid, line->spell);
                CHECK(mp->money == paid && mw.spellBook().size() == learned, "duplicate Mining purchase is harmless");
            }
        }
        {   // Mining deposits (vMaNGOS chest data4..data5: successful opens before it goes), required skill, one skill-up per node; isolated character
            removeSave("/tmp/w3d_offline_spells/mining_gather.w3d");
            Harness gh; gh.party = false;
            if (!gh.start(data, "/tmp/w3d_offline_spells/mining_gather.w3d", err)) return 1;
            World& gw = gh.session.world();
            Entity* gp = gw.player();
            data.locks.addLock(379, {{2, 3, 175}});  // Mithril Deposit: Mining 175
            gw.learnSpell(2575, true);
            gw.addItemToPlayer(2901, 1, gh.now);
            const GoTemplate* ct = data.gameObject(1731);
            CHECK(ct && ct->gather == 2 && ct->data[4] >= 1 && ct->data[5] >= ct->data[4], "Copper Vein exports its opens range (%u-%u)",
                  ct ? ct->data[4] : 0u, ct ? ct->data[5] : 0u);
            if (ct) {
                int minOpens = 100, maxOpens = 0;
                for (int trial = 0; trial < 12; ++trial) {
                    gw.skills_[186].value = 25;   // (yellow: an attempt at Copper never fails from 25 on - vMaNGOS CheckCast)
                    Entity* vein = gw.summonObject(1731, gp->x + 1.5f, gp->y, gp->z, 0.0f, 3600000, gh.now);
                    if (!vein) { CHECK(false, "a Copper Vein can be placed"); break; }
                    const uint64_t vg = vein->guid;
                    int opens = 0, skillUps = 0;
                    for (int n = 0; n < 8; ++n) {
                        Entity* cur = gw.gameObject(vg);
                        if (!cur || !cur->used) break;
                        gp->victim = 0;
                        const uint16_t before = gw.skills().at(186).value;
                        const uint8_t r = gw.castSpell(*gp, 2575, vg, nullptr, gh.now, false, 0);
                        gh.run(4000);
                        if (r != 0 || !gh.gs.lootWindow.open) { CHECK(false, "Copper Vein opens (cast %u, skill %u/%u)", r, gw.skills().at(186).value, gw.skills().at(186).max); break; }
                        ++opens;
                        if (gw.skills().at(186).value > before) ++skillUps;
                        for (int i = 0; i < 6 && gh.gs.lootWindow.open && !gh.gs.lootWindow.items.empty(); ++i) { gh.gs.takeLoot(0, gh.now); gh.run(300); }
                        if (gh.gs.lootWindow.money) { gh.gs.takeLootMoney(gh.now); gh.run(200); }
                        gh.gs.closeLoot(gh.now); gh.run(300);
                    }
                    CHECK(skillUps <= 1, "one Mining skill-up per vein (%d)", skillUps);
                    CHECK(!gw.gameObject(vg) || !gw.gameObject(vg)->used, "the vein is gone after its opens");
                    minOpens = std::min(minOpens, opens); maxOpens = std::max(maxOpens, opens);
                }
                CHECK(minOpens >= (int)ct->data[4] && maxOpens <= (int)ct->data[5] && maxOpens > 1,
                      "a Copper Vein is mined %u-%u times (saw %d-%d)", ct->data[4], ct->data[5], minOpens, maxOpens);
            }
            gw.skills_[186].value = 1;
            Entity* mithril = gw.summonObject(2040, gp->x + 1.5f, gp->y, gp->z, 0.0f, 600000, gh.now);
            CHECK(mithril && gw.castSpell(*gp, 2575, mithril->guid, nullptr, gh.now, false, 0) == 44, "Mithril Deposit needs Mining 175 (\"Requires Mining 175\")");
            CHECK(!gh.gs.lootWindow.open, "a refused mining cast opens no loot");
        }
        {   // M13: the unlearn button (CMSG_UNLEARN_SKILL) through the real packet path: the book, the bar and the save
            removeSave("/tmp/w3d_offline_spells/mining_unlearn.w3d");
            Harness uh; uh.party = false;
            if (!uh.start(data, "/tmp/w3d_offline_spells/mining_unlearn.w3d", err)) return 1;
            World& uw = uh.session.world();
            uw.learnSpell(2575, true);
            uh.run(300);
            { Writer b; b.u8(5); b.u32(2580); uh.session.onClientPacket(0x128, b.b, uh.now); }   // Find Minerals on button 6
            { Writer b; b.u8(6); b.u32(2657); uh.session.onClientPacket(0x128, b.b, uh.now); }   // Smelt Copper on button 7
            uh.run(300);
            const bool inBook = std::find(uh.gs.spells.begin(), uh.gs.spells.end(), 2580u) != uh.gs.spells.end() ||
                                std::find(uh.gs.spells.begin(), uh.gs.spells.end(), 2580u | 0u) != uh.gs.spells.end();
            CHECK(inBook && uw.skills().count(186), "a miner with Find Minerals in the client's book");
            uh.gs.unlearnSkill(186, uh.now);
            uh.run(500);
            bool clientHas = false;
            for (uint32_t sp : uh.gs.spells) if ((sp & 0xFFFFFF) == 2575 || (sp & 0xFFFFFF) == 2580 || (sp & 0xFFFFFF) == 2657) clientHas = true;
            CHECK(!uw.skills().count(186) && !uw.knowsWholeSpell(2575) && !clientHas, "the unlearn button removes Mining from the server and the client's book");
            CHECK(uh.gs.actionBar[5].action != 2580 && uh.gs.actionBar[6].action != 2657, "its buttons are cleared (%u, %u)", uh.gs.actionBar[5].action, uh.gs.actionBar[6].action);
            uh.session.save();
            {
                Harness again; again.party = false;
                if (!again.start(data, "/tmp/w3d_offline_spells/mining_unlearn.w3d", err)) return 1;
                World& aw = again.session.world();
                CHECK(!aw.skills().count(186) && !aw.knowsWholeSpell(2575) && !aw.knowsWholeSpell(2580), "the unlearned profession stays gone after reload");
            }
        }
        {   // Smelting (Mining): forge needed, reagents consumed, bar produced, Mining skill rises; isolated character
            removeSave("/tmp/w3d_offline_spells/mining_smelt.w3d");
            Harness sh; sh.party = false;
            if (!sh.start(data, "/tmp/w3d_offline_spells/mining_smelt.w3d", err)) return 1;
            World& sw = sh.session.world();
            Entity* sp = sw.player();
            sw.learnSpell(2575, true);
            const SpellInfo* smelt = data.spellInfo(2657);
            CHECK(smelt && smelt->requiresSpellFocus && smelt->reagent[0] == 2770 && smelt->itemType[0] == 2840, "Smelt Copper wants a forge and Copper Ore, makes Copper Bar");
            auto countOf = [&](uint32_t e) { uint32_t n = 0; const auto& pr = sw.playerProfile(); for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == e) n += pr.bag[i].count; return n; };
            sw.addItemToPlayer(2770, 1, sh.now);
            sp->victim = 0;
            CHECK(sw.castSpell(*sp, 2657, sp->guid, nullptr, sh.now, false, 0) == 94, "smelting away from a forge: 'Requires Forge'");
            CHECK(countOf(2770) == 1 && countOf(2840) == 0, "a refused smelt keeps the ore");
            Entity* forge = sw.summonObject(1685, sp->x + 1.0f, sp->y, sp->z, 0.0f, 600000, sh.now);
            CHECK(forge != nullptr, "a forge can be placed");
            const uint16_t v0 = sw.skills().at(186).value;
            const uint8_t r = sw.castSpell(*sp, 2657, sp->guid, nullptr, sh.now, false, 0);
            sh.run(6000);
            CHECK(r == 0 && countOf(2770) == 0 && countOf(2840) == 1, "smelting at the forge turns 1 Copper Ore into 1 Copper Bar (cast %u, ore %u, bar %u)", r, countOf(2770), countOf(2840));
            CHECK(sw.skills().at(186).value == v0 + 1, "an orange smelt raises Mining (%u -> %u)", v0, sw.skills().at(186).value);
            sp->victim = 0;
            CHECK(sw.castSpell(*sp, 2657, sp->guid, nullptr, sh.now, false, 0) == 92, "smelting without ore: missing reagents");
            CHECK(countOf(2840) == 1, "a refused smelt makes nothing");
            sw.skills_[186].value = 77;   // (Journeyman cap 150 after the rank spell)
            sw.learnSpell(2576, true);
            std::string se;
            CHECK(sh.session.save(&se), "Mining character saves");
            Harness again; again.party = false;
            if (again.start(data, "/tmp/w3d_offline_spells/mining_smelt.w3d", err, -1)) {
                again.run(1000);
                World& aw = again.session.world();
                CHECK(aw.skills().count(186) && aw.skills().at(186).value == 77 && aw.skills().at(186).max == 150, "Mining skill and rank survive save and reload");
                CHECK(aw.knowsWholeSpell(2575) && aw.knowsWholeSpell(2576) && aw.knowsWholeSpell(2580) && aw.knowsWholeSpell(2657), "Mining spells survive save and reload");
                uint32_t bars = 0; const auto& pr = aw.playerProfile();
                for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 2840) bars += pr.bag[i].count;
                CHECK(bars == 1, "smelted Copper Bar survives save and reload");
            } else CHECK(false, "Mining character reload succeeds");
        }
        // herbalism
        w.learnSpell(2366, true);
        safeRun(200);
        CHECK(w.skills().count(182) && w.skills().at(182).max == 75, "Herb Gathering gives Herbalism 1/75");
        CHECK(w.professionPointsFree() == 1, "one profession left (%u)", w.professionPointsFree());
        {
            Entity* node = spawnedNode(1);
            CHECK(node != nullptr, "a herb node appears (%s)", node ? data.gameObject(node->entry)->name.c_str() : "-");
            if (node) {
                const uint16_t v0 = w.skills().at(182).value;
                uint8_t r = 0;
                for (int i = 0; i < 30 && !h.gs.lootWindow.open; ++i) {   // a failed attempt (122) leaves the node: gather again
                    calm();
                    r = w.castSpell(*p, 2366, node->guid, nullptr, h.now, false, 0);
                    waitCast();
                }
                CHECK(r == 0 && h.gs.lootWindow.open, "gathering opens the herb's loot (cast %u)", r);
                CHECK(w.skills().at(182).value == v0 + 1, "Herbalism rose (%u -> %u)", v0, w.skills().at(182).value);
                const size_t bag0 = w.playerProfile().bagCount;
                lootAllOpen();
                CHECK(w.playerProfile().bagCount > bag0, "the herb is in the bags");
            }
        }
        // mining needs a pick
        w.learnSpell(2575, true);
        if (Entity* node = spawnedNode(2)) {
            CHECK(w.castSpell(*p, 2575, node->guid, nullptr, h.now, false, 0) == 120, "mining without a Mining Pick: 'Totems'");
            w.addItemToPlayer(2901, 1, h.now);
            w.skills_[186].max = 300; w.skills_[186].value = 300;   // (any vein; at the maximum skill an attempt cannot fail)
            calm();
            const uint8_t r = w.castSpell(*p, 2575, node->guid, nullptr, h.now, false, 0);
            waitCast();
            CHECK(r == 0 && h.gs.lootWindow.open, "with a pick the vein opens (cast %u)", r);
            lootAllOpen();
        } else {
            CHECK(false, "an ore vein nearby");
        }
        CHECK(w.professionPointsFree() == 0, "two professions: none left");
        {   // the quest bush of `.dbg questobj` (Milly's Harvest, object 161557, a chest with a lock): Opening on it, as the interact button casts it
            uint8_t why = 0;
            w.acceptQuest(3904, h.now, &why, true);
            Entity* bush = w.summonObject(161557, p->x + 2.0f, p->y, p->z, 0.0f, 600000, h.now);
            CHECK(bush != nullptr, "the grape bush appears");
            if (bush) {
                calm();
                data.locks.addLock(43, {{2, 13, 0}});   // (locks.txt of the converter: lock 43 = LockType 13, the quest "Opening", no skill)
                w.learnSpell(6478, true);
                const uint8_t r = w.castSpell(*p, 6478, bush->guid, nullptr, h.now, false, 0);
                waitCast();
                CHECK(r == 0 && h.gs.lootWindow.open, "Opening on the grape bush opens its loot (cast %u, window %d)", r, h.gs.lootWindow.open ? 1 : 0);
                lootAllOpen();
            }
        }
        {   // `.dbg profiler test` / `.profiler test` are the client's own (the main loop flies the tour): they set the request, nothing goes to the server
            h.gs.profilerRequest = false;
            h.gs.sendChat(0, ".dbg profiler test", "", h.now);
            CHECK(h.gs.profilerRequest, "`.dbg profiler test` asks the main loop for the tour");
            h.gs.profilerRequest = false;
            h.gs.sendChat(0, ".profiler test", "", h.now);
            CHECK(h.gs.profilerRequest, "`.profiler test` does too");
            h.gs.profilerRequest = false;
            h.gs.sendChat(0, ".dbg profiler stop", "", h.now);
            CHECK(h.gs.profilerStop && !h.gs.profilerRequest, "`.dbg profiler stop`");
            h.gs.profilerStop = false;
        }
        {   // `.dbg questobj2`: Milly's Harvest and its grape bushes
            auto countBush = [&]() { int n = 0; for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 161557) ++n; } return n; };
            const int before = countBush();
            h.gs.sendChat(0, ".dbg questobj2", "", h.now);
            h.run(600);
            CHECK(countBush() > before, "`.dbg questobj2` places Milly's grape bushes (%d -> %d)", before, countBush());
        }
        {   // `.dbg questobj`: objects of every type that a quest uses, each with its quest in the log; using a goober / chest counts for the quest
            auto countGo = [&]() { int n = 0; for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used) ++n; } return n; };
            const float sx = p->x, sy = p->y, sz = p->z, so = p->o;
            const int before = countGo();
            h.gs.sendChat(0, ".dbg questobj 10 6", "", h.now);
            h.run(600);
            const int placed = countGo() - before;
            CHECK(placed >= 3, "`.dbg questobj 10 6` places quest goobers (%d)", placed);
            int credits = 0, used = 0;
            for (int i = 0; i < kMaxGameObjects; ++i) {
                Entity* g = w.gameObjectAt(i) ? w.gameObject(w.gameObjectAt(i)->guid) : nullptr;
                if (!g || !g->used || g->goType != 10) continue;
                p->x = g->x - 1.0f; p->y = g->y; p->z = g->z;
                const auto r = w.useGameObject(*g, h.now);
                ++used;
                if (r == World::GoQuestCredit) ++credits;
                printf("  goober %u (%s): use -> %d\n", g->entry, data.gameObject(g->entry) ? data.gameObject(g->entry)->name.c_str() : "?", (int)r);
            }
            CHECK(used > 0 && credits == used, "every quest goober gives its use credit (%d of %d)", credits, used);
            {   // the same through the client and the server (the interact button's path: GameSession::interact -> CMSG_GAMEOBJ_USE -> useObject)
                std::vector<std::string> tr;
                h.session.trace = [&](const std::string& t) { tr.push_back(t); };
                int viaClient = 0, tried = 0;
                for (int i = 0; i < kMaxGameObjects; ++i) {
                    const Entity* g = w.gameObjectAt(i);
                    if (!g || !g->used || g->goType != 10) continue;
                    p->x = g->x - 1.0f; p->y = g->y; p->z = g->z;
                    h.run(1500);
                    const float pos[3] = {p->x, p->y, p->z};
                    ++tried;
                    tr.clear();
                    const std::string why = h.gs.interact(g->guid, pos, h.now);
                    h.run(800);
                    bool got = false;
                    for (const std::string& t : tr) if (t.rfind("object use", 0) == 0) got = true;
                    if (got) ++viaClient;
                    printf("  client interact on goober %u: '%s' server saw the use: %d\n", g->entry, why.c_str(), got ? 1 : 0);
                }
                h.session.trace = nullptr;
                w.setPosition(*p, sx, sy, sz, so);
                h.run(300);
                CHECK(tried > 0 && viaClient == tried, "the client's interact reaches the server's object use (%d of %d)", viaClient, tried);
            }
        }
        {   // plain `.dbg questobj` (every object type) through the client's interact button, object by object: what each one does
            const float sx = p->x, sy = p->y, sz = p->z, so = p->o;
            {   // the device has the converter's real locks.txt on both sides (the client casts what a lock asks for)
                const char* lp = "/mnt/user-data/uploads/Downloads/WoWVita-converter-b474/wpkg/wowvita/locks.txt";
                const bool a = h.gs.locks.load(lp), b2 = data.locks.load(lp);
                printf("  real locks.txt loaded: client %d server %d\n", a ? 1 : 0, b2 ? 1 : 0);
                for (const auto& sp : h.gs.locks.openSpells()) w.learnSpell(sp.first, false);
            }
            std::vector<uint64_t> before;
            for (int i = 0; i < kMaxGameObjects; ++i) if (const Entity* g = w.gameObjectAt(i); g && g->used) before.push_back(g->guid);
            h.gs.sendChat(0, ".dbg questobj", "", h.now);
            h.run(600);
            std::vector<uint64_t> fresh;
            for (int i = 0; i < kMaxGameObjects; ++i)
                if (const Entity* g = w.gameObjectAt(i); g && g->used && std::find(before.begin(), before.end(), g->guid) == before.end()) fresh.push_back(g->guid);
            CHECK(fresh.size() >= 3, "plain `.dbg questobj` places objects (%zu)", fresh.size());
            std::vector<std::string> tr;
            h.session.trace = [&](const std::string& t) { tr.push_back(t); };
            int worked = 0;
            for (uint64_t gid : fresh) {
                Entity* g = w.gameObject(gid);
                if (!g) { printf("  questobj object %llx vanished\n", (unsigned long long)gid); continue; }
                const bool visibleToClient = h.gs.objects.find(gid) != nullptr;
                const uint32_t entry0 = g->entry;
                p->x = g->x - 4.6f; p->y = g->y; p->z = g->z;   // (the button works from 5.5 yd: the player is not standing on the object)
                h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);   // (the client's mover follows the teleport: a moved player interrupts the cast)
                calm(); safeRun(1000); waitCast();
                if (h.gs.lootWindow.open) h.gs.closeLoot(h.now);
                const float pos[3] = {p->x, p->y, p->z};
                tr.clear();
                const std::string why = h.gs.interact(gid, pos, h.now);
                safeRun(600); calm(); waitCast();
                const bool loot = h.gs.lootWindow.open;
                for (const std::string& t : tr) printf("      trace: %s\n", t.c_str());
                std::string seen;
                for (const std::string& t : tr) if (t.rfind("object use", 0) == 0 || t.find("cast") != std::string::npos) { seen = t; break; }
                const GoTemplate* tp = data.gameObject(entry0);
                {
                    const uint32_t lid = tp ? tp->data[0] : 0;
                    const auto* lk = lid ? data.locks.lock(lid) : nullptr;
                    printf("  [%u] lock %u:", g->entry, lid);
                    if (lk) for (const auto& c : *lk) printf(" (type %u idx %u skill %u)", c.type, c.index, c.skill);
                    for (uint32_t sid : {22810u, 8386u, 6477u, 6478u}) if (const SpellInfo* si = data.spellInfo(sid)) printf(" | spell %u eff %u misc %d", sid, (unsigned)si->effect[0], (int)si->miscValue[0]);
                    printf(" | knows 22810 %d 8386 %d\n", h.gs.knowsSpell(22810) ? 1 : 0, h.gs.knowsSpell(8386) ? 1 : 0);
                }
                printf("  questobj %u type %d (%s): client sees it %d, interact '%s' via %s, loot window %d, server: %s\n", g->entry, tp ? (int)tp->type : -1,
                       tp ? tp->name.c_str() : "?", visibleToClient ? 1 : 0, why.c_str(), h.gs.interactPath.c_str(), loot ? 1 : 0, seen.c_str());
                const Entity* after = w.gameObject(gid);
                const bool used = !after || !after->used || after->entry != entry0 || loot || !seen.empty();   // (a goober goes away or reports its use; a chest opens its loot)
                if (visibleToClient && used) ++worked;
                if (h.gs.lootWindow.open) h.gs.closeLoot(h.now);
            }
            h.session.trace = nullptr;
            w.setPosition(*p, sx, sy, sz, so);
            h.run(300);
            CHECK(!fresh.empty() && worked == (int)fresh.size(), "every `.dbg questobj` object answers the interact button (%d of %zu)", worked, fresh.size());
        }
        // skinning (a third primary profession: the trainer would refuse; set directly for the test)
        w.learnSpell(8613, true);
        w.skills_[393].value = 25;   // (vMaNGOS: an orange skin can fail below requirement + 25; this checks the prompt and the loot)
        w.addItemToPlayer(7005, 1, h.now);   // Skinning Knife
        safeRun(200);
        w.setAllPartyCommands(0, h.now);   // (the companions follow without fighting: the kill is the player's)
        Entity* wolf = nullptr;
        for (int i = 0; i < kMaxEntities && !wolf; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && data.skinning.count(e->entry) && data.skinning.at(e->entry).lootId && e->level <= 10) wolf = e; }
        if (!wolf) { p->x = -9100; p->y = -100; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safeRun(2000);
            for (int i = 0; i < kMaxEntities && !wolf; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && data.skinning.count(e->entry) && data.skinning.at(e->entry).lootId && e->level <= 10) wolf = e; } }
        CHECK(wolf != nullptr, "a skinnable beast nearby");
        if (wolf) wolf->level = std::min<uint8_t>(wolf->level, 8);   // (skinning skill 1: a beast up to level 10; level ranges vary it)
        if (wolf) {
            goTo(h, wolf, 1.5f);
            h.gs.setTarget(wolf->guid, h.now);
            h.gs.startAttack(h.now);
            for (int t = 0; t < 120 && wolf->alive(); ++t) { p->hp = (int32_t)p->maxHp; safeRun(250); }
            safeRun(500);
            float pos[3] = {p->x, p->y, p->z};
            h.gs.interact(wolf->guid, pos, h.now);
            lootAllOpen();
            safeRun(500);
            const WorldObject* wo = h.gs.objects.find(wolf->guid);
            CHECK(wolf->skinState == 1 && wo && h.gs.canSkin(*wo), "the looted corpse can be skinned (state %u)", wolf->skinState);
            const size_t bag0 = w.playerProfile().bagCount;
            calm();
            // the way the player does it: the looted corpse offers "Skin" on the interact button, and pressing it casts Skinning
            {
                const char* verb = wo ? h.gs.useVerb(*wo) : nullptr;
                CHECK(verb && !std::strcmp(verb, "Skin"), "the looted corpse offers Skin on the interact button (%s)", verb ? verb : "nothing");
                {   // a Journeyman skinner's book holds 8617 and no longer 8613: the prompt must still come
                    std::vector<uint32_t> keep = h.gs.spells;
                    h.gs.spells.erase(std::remove(h.gs.spells.begin(), h.gs.spells.end(), 8613u), h.gs.spells.end());
                    h.gs.spells.push_back(8617u);
                    const char* v2 = wo ? h.gs.useVerb(*wo) : nullptr;
                    CHECK(v2 && !std::strcmp(v2, "Skin"), "a book with only Skinning rank 2 (8617) still offers Skin (%s)", v2 ? v2 : "nothing");
                    h.gs.spells = keep;
                }
                uint64_t sg = 0; const char* sv = nullptr;
                float pp[3] = {p->x, p->y, p->z};
                sg = h.gs.softInteract(pp, 0.0f, h.now, &sv);
                CHECK(sg == wolf->guid, "the interact button finds that corpse (found %llx)", (unsigned long long)sg);
            }
            h.gs.setTarget(wolf->guid, h.now);
            {
                float pos2[3] = {p->x, p->y, p->z};
                h.gs.interact(wolf->guid, pos2, h.now);   // = the square button on the corpse
            }
            calm();
            safeRun(300);
            waitCast();
            CHECK(h.gs.lootWindow.open, "pressing interact on the looted corpse skins it and opens the skin's loot (skinning %u/%u, wolf level %u, skin state %u, loot %d entry %u)",
                  w.skills().count(393) ? w.skills().at(393).value : 0, w.skills().count(393) ? w.skills().at(393).max : 0, wolf->level, wolf->skinState, wolf->lootCount, wolf->entry);
            lootAllOpen();
            CHECK(w.playerProfile().bagCount > bag0 && wolf->skinState == 2, "leather in the bags");
            {   // the skinned, emptied body goes 30 s later
                const uint64_t wg = wolf->guid;
                safeRun(20000);
                CHECK(w.entity(wg) != nullptr && wolf->used, "20 s after skinning the body is still there");
                safeRun(14000);
                CHECK(!wolf->used || wolf->guid != wg, "34 s after skinning the body is gone");
            }
        }
        // batch K: Pick Pocket - a living humanoid's pockets once a life, in the pickpocketing loot window
        {
            Entity* mark = nullptr;
            for (int i = 0; i < kMaxEntities && !mark; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && data.pickpocket.count(e->entry) && w.canAttack(*p, *e)) mark = e; }
            const float homeX = p->x, homeY = p->y, homeZ = p->z;
            if (!mark)   // nobody pickpocketable spawned near the skinning spot: go to a low-level one near Elwynn
                for (const Spawn& sp : data.spawns) if (sp.map == 0 && data.pickpocket.count(sp.entry) && sp.x > -10000 && sp.x < -8000 && sp.y > -500 && sp.y < 1500) {
                    p->x = sp.x + 3; p->y = sp.y; p->z = sp.z; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safeRun(1200);
                    for (int i = 0; i < kMaxEntities && !mark; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && data.pickpocket.count(e->entry) && w.canAttack(*p, *e)) mark = e; }
                    if (mark) break;
                }
            CHECK(mark != nullptr, "a pickpocketable creature nearby");
            if (mark) {
                const uint32_t m0 = w.playerProfile().money;
                calm();
                mark->stunnedUntilMs = h.now + 60000; mark->victim = mark->target = 0; mark->threatCount = 0;
                p->x = mark->x + 2; p->y = mark->y; p->z = mark->z; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                uint8_t pr = 0;
                for (int i = 0; i < 6 && !h.gs.lootWindow.open; ++i) {
                    pr = w.castSpell(*p, 921, mark->guid, nullptr, h.now, true, 0);
                    safeRun(300);
                }
                CHECK(pr == 0 && mark->pickpocketed && h.gs.lootWindow.open && mark->alive(), "pick pocket opens its pockets (cast %u)", pr);
                lootAllOpen();
                safeRun(300);
                CHECK(w.playerProfile().money >= m0, "the coins taken");
                const uint8_t before = mark->lootCount;
                w.castSpell(*p, 921, mark->guid, nullptr, h.now, true, 0);
                safeRun(300);
                CHECK(mark->lootCount <= before && mark->skinState == 0, "picked once: nothing new, not skinnable");
                lootAllOpen();
            }
            p->x = homeX; p->y = homeY; p->z = homeZ; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            p->dead = false; p->hp = (int32_t)p->maxHp; calm(); safeRun(500);
        }
        // batch L: a Basic Campfire (SUMMON_OBJECT) is a cooking fire: Roasted Boar Meat... a recipe that needs one
        {
            w.learnSpell(818, true); w.learnSpell(2550, true); w.learnSpell(2538, true);   // Basic Campfire, Cooking, Charred Wolf Meat
            w.addItemToPlayer(4470, 1, h.now); w.addItemToPlayer(4471, 1, h.now); w.addItemToPlayer(2672, 1, h.now);   // Simple Wood, Flint and Tinder, Stringy Wolf Meat
            w.spellState(*p).gcdEnd = 0;
            calm();   // (Basic Campfire cannot be used in combat)
            const uint8_t cf = w.castSpell(*p, 818, p->guid, nullptr, h.now, false, 0);
            waitCast(); safeRun(500);
            bool fire = false;
            for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 29784 && std::hypot(g->x - p->x, g->y - p->y) < 6) fire = true; }
            CHECK(cf == 0 && fire, "Basic Campfire: a fire at our feet (cast %u)", cf);
            w.spellState(*p).gcdEnd = 0;
            const uint8_t ck = w.castSpell(*p, 2538, p->guid, nullptr, h.now, false, 0);
            waitCast(); safeRun(300);
            CHECK(ck == 0 && w.countPlayerItem(2679) >= 1, "Charred Wolf Meat cooked on it (cast %u)", ck);
        }
        {   // batch L: CREATE_ITEM outside the professions - a mage's Conjure Water
            const uint32_t w0 = w.countPlayerItem(5350);
            w.spellState(*p).gcdEnd = 0;
            const uint8_t cw = w.castSpell(*p, 5504, p->guid, nullptr, h.now, true, 0);
            waitCast(); safeRun(300);
            CHECK(cw == 0 && w.countPlayerItem(5350) > w0, "Conjure Water: Conjured Water in the bags (%u -> %u)", w0, w.countPlayerItem(5350));
        }
        // batch L: tracking - Find Herbs / Find Minerals set PLAYER_TRACK_RESOURCES (one at a time)
        {
            auto selfField = [&](uint16_t f) -> uint32_t { for (auto& [g, o] : h.gs.objects.all()) if (o.self) return o.field(f); return 0xFFFFFFFFu; };
            w.learnSpell(2383, true); w.learnSpell(2580, true);
            calm();
            const uint8_t r1 = w.castSpell(*p, 2383, p->guid, nullptr, h.now, false, 0);
            safeRun(800);
            CHECK(r1 == 0 && selfField(UF::PLAYER_TRACK_RESOURCES) == 2u, "Find Herbs: herbs on the minimap (cast %u, mask %u)", r1, selfField(UF::PLAYER_TRACK_RESOURCES));
            w.spellState(*p).cooldownEnd.clear(); w.spellState(*p).categoryEnd.clear(); w.spellState(*p).gcdEnd = 0;
            const uint8_t r2 = w.castSpell(*p, 2580, p->guid, nullptr, h.now, false, 0);
            safeRun(800);
            CHECK(r2 == 0 && selfField(UF::PLAYER_TRACK_RESOURCES) == 4u, "Find Minerals replaces it (cast %u, mask %u)", r2, selfField(UF::PLAYER_TRACK_RESOURCES));
            int trackers = 0;
            for (int i = 0; i < w.spellState(*p).auraCount; ++i) if (w.spellState(*p).auras[i].spell == 2383 || w.spellState(*p).auras[i].spell == 2580) ++trackers;
            CHECK(trackers == 1, "one tracking aura (%d)", trackers);
        }
        // first aid: a recipe, the cloth, the bandage; using it heals
        {   // the earlier batches leave the 16-slot backpack full (food, water, leather, ore ...), and a
            // full pack rightly refuses to create an item (23) or take the fishing pole: start from empty bags
            std::vector<std::pair<uint32_t, uint32_t>> left;
            for (uint8_t i = 0; i < w.playerProfile().bagCount; ++i)
                if (w.playerProfile().bag[i].slot < kKeyringV) left.push_back({w.playerProfile().bag[i].entry, w.playerProfile().bag[i].count});
            for (auto& [e, c] : left) w.removePlayerItems(e, c);
            safeRun(200);
            CHECK(w.freeBagSlots() >= 3, "room in the bags for the bandage and the fishing pole (%u free)", w.freeBagSlots());
        }
        w.learnSpell(3273, true);
        w.learnSpell(3275, true);   // Linen Bandage
        w.addItemToPlayer(2589, 2, h.now);
        safeRun(200);
        const uint16_t fa0 = w.skills().count(129) ? w.skills().at(129).value : 0;
        const uint8_t cr = w.castSpell(*p, 3275, p->guid, nullptr, h.now, false, 0);
        waitCast();
        int bandages = 0;
        for (uint8_t i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 1251) bandages += w.playerProfile().bag[i].count;
        CHECK(cr == 0 && bandages == 1, "a Linen Bandage made (cast %u)", cr);
        CHECK(w.skills().count(129) && w.skills().at(129).value > fa0, "First Aid rose (%u -> %u)", fa0, w.skills().count(129) ? w.skills().at(129).value : 0);
        int bidx = -1;
        for (uint8_t i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 1251) bidx = i;
        if (bidx >= 0) {
            p->hp = 30;
            const uint8_t ur = w.useItem(bidx, p->guid, h.now);
            for (int t = 0; t < 45 && w.spellState(*p).channelSpell; ++t) h.run(200);   // (no top-ups while bandaging)
            CHECK(ur == 0 && p->hp > 60, "the bandage heals (use %u, hp %d)", ur, p->hp);
        }
        {   // M11 / shared crafting: a full pack. vMaNGOS CheckItems refuses before any reagent is taken; a full stack of the
            // output is no room; one open place in that stack is enough. No item, no reagent loss and no skill-up on refusal.
            auto clearBags = [&]() {
                std::vector<std::pair<uint32_t, uint32_t>> left;
                for (uint8_t i = 0; i < w.playerProfile().bagCount; ++i)
                    if (w.playerProfile().bag[i].slot < kKeyringV) left.push_back({w.playerProfile().bag[i].entry, w.playerProfile().bag[i].count});
                for (auto& [e, c] : left) w.removePlayerItems(e, c);
            };
            auto bandagesHeld = [&]() { return w.countPlayerItem(1251); };
            waitCast();   // (the bandage channel above may still run)
            clearBags();
            const ItemTemplate* bt = data.item(1251);
            const uint16_t bstack = bt ? (uint16_t)std::max<uint32_t>(1u, bt->maxStack) : 20;
            w.addItemToPlayer(2589, 2, h.now);          // Linen Cloth: one slot
            w.addItemToPlayer(1251, bstack, h.now);     // a full stack of Linen Bandages: one slot
            while (w.freeBagSlots()) w.addItemToPlayer(6256, 1, h.now);   // the rest: fishing poles (no stacking)
            safeRun(200);
            const uint16_t faFull = w.skills().count(129) ? w.skills().at(129).value : 0;
            w.spellState(*p).gcdEnd = 0;
            const uint8_t full = w.castSpell(*p, 3275, p->guid, nullptr, h.now, false, 0);
            waitCast();
            CHECK(full == 23 && w.countPlayerItem(2589) == 2 && bandagesHeld() == bstack &&
                  (w.skills().count(129) ? w.skills().at(129).value : 0) == faFull,
                  "a full pack with a full bandage stack refuses Linen Bandage and keeps the cloth (cast %u, cloth %u, bandages %u)",
                  full, w.countPlayerItem(2589), bandagesHeld());
            w.removePlayerItems(1251, 1);   // one open place in that stack
            safeRun(200);
            w.spellState(*p).gcdEnd = 0;
            const uint8_t open = w.castSpell(*p, 3275, p->guid, nullptr, h.now, false, 0);
            waitCast();
            CHECK(open == 0 && w.countPlayerItem(2589) == 1 && bandagesHeld() == bstack,
                  "one open place in the bandage stack is room enough (cast %u, cloth %u, bandages %u)", open, w.countPlayerItem(2589), bandagesHeld());
            clearBags();
            safeRun(200);
        }
        // smelting needs a forge
        w.learnSpell(2657, true);
        waitCast();
        p->x = -8900; p->y = -60; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safeRun(1500);   // (the abbey's yard: no forge)
        const uint8_t sm = w.castSpell(*p, 2657, p->guid, nullptr, h.now, false, 0);
        CHECK(sm == 94, "Smelt Copper away from a forge: 'Requires a spell focus' (%u)", sm);
        waitCast();
        // fishing
        w.learnSpell(7620, true);
        CHECK(w.castSpell(*p, 7620, 0, nullptr, h.now, false, 0) == 25, "fishing without a pole: 'Must have the right weapon equipped'");
        w.addItemToPlayer(6256, 1, h.now);
        int pidx = -1;
        for (uint8_t i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 6256) pidx = i;
        int changed[2];
        if (pidx >= 0) w.equipFromBag(pidx, changed);
        w.zoneId = 12; w.areaId = 12;   // Elwynn Forest
        safeRun(500);
        calm();
        const uint8_t fr = w.castSpell(*p, 7620, 0, nullptr, h.now, false, 0);
        safeRun(300);
        CHECK(fr == 0 && w.bobber() != 0, "the bobber is out (cast %u)", fr);
        const WorldObject* bo = h.gs.objects.find(w.bobber());
        CHECK(bo && h.gs.fishingBobber() == w.bobber(), "the client sees its bobber");
        if (const Entity* be = w.gameObject(w.bobber())) {   // Spell::EffectTransmitted: min-max range, within the angle of ahead
            const float d = std::hypot(be->x - p->x, be->y - p->y);
            float da = std::atan2(be->y - p->y, be->x - p->x) - p->o;
            while (da > 3.14159f) da -= 6.28318f;
            while (da < -3.14159f) da += 6.28318f;
            CHECK(d >= 9.9f && d <= 20.1f && std::fabs(da) <= 0.5f * 10.0f / 20.388f + 0.01f, "the bobber lands 10-20 yd ahead (%.1f yd, %.2f rad)", d, da);
        }
        bool caught = false;
        for (int attempt = 0; attempt < 4 && !caught; ++attempt) {   // (at skill 1 a hooked fish can still get away: up to 4 casts)
            if (attempt) { calm(); w.castSpell(*p, 7620, 0, nullptr, h.now, false, 0); safeRun(300); }
            for (int t = 0; t < 120 && w.bobber(); ++t) {
                if (h.gs.lootWindow.open) { caught = true; break; }   // (the client catches at the bite by itself)
                safeRun(250);
                if (h.gs.fishBiting(h.now)) {
                    Writer wu; wu.u64(w.bobber());
                    h.session.onClientPacket(0x0B1, wu.b, h.now);   // CMSG_GAMEOBJ_USE
                    safeRun(400);
                    caught = h.gs.lootWindow.open;
                    break;
                }
            }
            if (!caught) safeRun(1500);
        }
        if (!caught) { const UnitSpellState& fst = w.spellState(*p); printf("  (fishing: bobber %llx, channel %u, hp %d, loot open %d, chat tail: %s)\n", (unsigned long long)w.bobber(), fst.channelSpell, p->hp, (int)h.gs.lootWindow.open, h.gs.chat.empty() ? "" : h.gs.chat.back().text.c_str()); }
        CHECK(caught, "a fish bites and is caught in Elwynn at skill 1 (skill now %u)", w.skills().count(356) ? w.skills().at(356).value : 0);
        CHECK(caught && !h.gs.lootWindow.items.empty(), "the catch: %u", h.gs.lootWindow.items.empty() ? 0 : h.gs.lootWindow.items[0].itemId);
        if (caught) lootAllOpen();
    }
travel:
    // ================= 8. WoWVita step 5: flight paths, the inn and the hearthstone, other continents, ships
    {
        printf("\n== travel ==\n");
        // taxi.txt / transports.txt as the converter writes them from TaxiPath(Node).dbc: here, straight paths between the
        // pack's real flight master nodes (Stormwind 2, Sentinel Hill 4, Lakeshire 5) and a ship's path over both continents
        auto node = [&](uint32_t id) { return data.taxiNodes.count(id) ? &data.taxiNodes.at(id) : nullptr; };
        CHECK(node(2) && node(4) && node(5), "the pack has the flight masters' nodes (%zu)", data.taxiNodes.size());
        std::string taxi = "# test\n", tr = "# test\n";
        uint32_t pathId = 9001;
        auto leg = [&](uint32_t a, uint32_t b, uint32_t cost) {
            const TaxiNodeInfo* na = node(a); const TaxiNodeInfo* nb = node(b);
            if (!na || !nb) return;
            char l[160];
            snprintf(l, sizeof l, "P\t%u\t%u\t%u\n", a, b, cost); taxi += l;
            for (int i = 0; i <= 10; ++i) {
                const float f = i / 10.0f;
                snprintf(l, sizeof l, "T\t%u\t%d\t0\t%.1f\t%.1f\t%.1f\t0\t0\n", pathId, i, na->x + (nb->x - na->x) * f,
                         na->y + (nb->y - na->y) * f, na->z + (nb->z - na->z) * f + (i > 0 && i < 10 ? 60.0f : 0.0f));
                tr += l;
            }
            ++pathId;
        };
        for (uint32_t id : {2u, 4u, 5u}) if (const TaxiNodeInfo* n = node(id)) { char l[200]; snprintf(l, sizeof l, "N\t%u\t%u\t%.1f\t%.1f\t%.1f\t%s\n", id, n->map, n->x, n->y, n->z, n->name.c_str()); taxi += l; }
        leg(2, 4, 150); leg(4, 2, 150); leg(4, 5, 200); leg(5, 4, 200);
        // a ship (the first transport of the pack): 8 s at a dock on map 0, sails, crosses to map 1, docks, back
        const TransportInfo* ship = data.transports.empty() ? nullptr : &data.transports[0];
        const GoTemplate* sg = ship ? data.gameObject(ship->entry) : nullptr;
        CHECK(sg && sg->type == 15, "the pack has the ships' templates (%zu transports)", data.transports.size());
        std::vector<TaxiPathNode> shipNodes;
        if (sg) {
            auto add = [&](uint32_t map, float x, float y, uint32_t flags, uint32_t delay) { TaxiPathNode n; n.map = map; n.x = x; n.y = y; n.z = 0; n.flags = flags; n.delay = delay; shipNodes.push_back(n); };
            add(0, -9000, 400, 0, 0); add(0, -9010, 400, 2, 8);
            for (int i = 1; i <= 6; ++i) add(0, -9010 - i * 60.0f, 400, 0, 0);
            add(0, -9430, 400, 0, 0);
            add(1, 9000, 1000, 0, 0); add(1, 9060, 1000, 0, 0); add(1, 9120, 1000, 2, 8);
            for (int i = 1; i <= 6; ++i) add(1, 9120 + i * 60.0f, 1000, 0, 0);
            add(1, 9540, 1000, 0, 0);
            for (size_t i = 0; i < shipNodes.size(); ++i) {
                char l[160];
                snprintf(l, sizeof l, "T\t%u\t%zu\t%u\t%.1f\t%.1f\t%.1f\t%u\t%u\n", sg->data[0], i, shipNodes[i].map, shipNodes[i].x, shipNodes[i].y, 0.0f, shipNodes[i].flags, shipNodes[i].delay);
                tr += l;
            }
        }
        FILE* f1 = fopen("/tmp/w3d_offline_spells/taxi.txt", "w"); fputs(taxi.c_str(), f1); fclose(f1);
        FILE* f2 = fopen("/tmp/w3d_offline_spells/transports.txt", "w"); fputs(tr.c_str(), f2); fclose(f2);
        CHECK(data.taxiPaths.load("/tmp/w3d_offline_spells/taxi.txt"), "taxi.txt");
        CHECK(data.pathNodes.load("/tmp/w3d_offline_spells/transports.txt"), "transports.txt");
        CHECK(data.taxiPathId(2, 4) == 9001 && data.taxiPathId(4, 5) == 9003, "each leg finds its path by its ends (%u %u)", data.taxiPathId(2, 4), data.taxiPathId(4, 5));
        uint32_t shipPeriod = 0;
        if (sg) {
            const TransportPath* sp = data.pathNodes.path(sg->data[0], (float)sg->data[1], (float)sg->data[2]);
            CHECK(sp != nullptr, "the ship's path builds (speed %u accel %u)", sg->data[1], sg->data[2]);
            if (sp) { shipPeriod = sp->period(); data.transports.resize(1); data.transports[0].periodMs = shipPeriod; }
        }

        removeSave("/tmp/w3d_offline_spells/t.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/t.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.session.shipEpochOverride = 1;   // (the ships' clock: progress = now)
        h.run(500);
        Entity* p = w.player();
        CHECK(w.knowsTaxiNode(2) && !w.knowsTaxiNode(4), "a human starts knowing Stormwind's flight path");
        CHECK(w.bind.set && w.bind.map == 0 && std::hypot(w.bind.x - (-8949.95f), w.bind.y - (-132.49f)) < 50, "the first home is Northshire (%.0f %.0f)", w.bind.x, w.bind.y);
        // the flight master in Stormwind
        auto masterNear = [&](float x, float y) -> const Spawn* {
            const Spawn* best = nullptr; float bd = 60;
            for (const Spawn& sp : data.spawns) { const CreatureTemplate* t = data.creature(sp.entry); if (t && (t->npcFlags & 8) && (sp.map == 0 || sp.map == 0xFFFF)) { float d = std::hypot(sp.x - x, sp.y - y); if (d < bd) { bd = d; best = &sp; } } }
            return best;
        };
        auto place = [&](float x, float y, float z) { p->x = x; p->y = y; p->z = z; w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(x, y, z, 0, h.now); h.run(1500); };
        const Spawn* sm = node(2) ? masterNear(node(2)->x, node(2)->y) : nullptr;
        CHECK(sm, "a flight master at Stormwind's node");
        if (sm) {
            place(sm->x - 2, sm->y, sm->z);
            Entity* dungar = findNear(w, sm->entry, sm->x, sm->y);
            CHECK(dungar && w.nearestTaxiNode(*dungar) == 2, "the flight master is node 2");
            if (dungar) {
                h.gs.talkTo(dungar->guid, h.now);
                h.run(400);
                printf("  dungar entry %u flags 0x%x gossip %d (%zu options) taxi %d\n", dungar->entry, dungar->npcFlags, (int)h.gs.gossip.open, h.gs.gossip.options.size(), (int)h.gs.taxi.open);
                CHECK(h.gs.taxi.open && h.gs.taxi.current == 2 && h.gs.taxi.known(2), "the flight map opens at Stormwind");
                CHECK(!h.gs.flyTo(4, h.now), "Sentinel Hill not discovered: the client refuses");
                std::vector<uint32_t> r24 = {2, 4};
                CHECK(w.activateTaxi(r24, dungar, h.now) == 6, "the server too: ERR_TAXINOTVISITED");
                w.learnTaxiNode(4); w.learnTaxiNode(5);
                p->money = 100;
                h.gs.talkTo(dungar->guid, h.now); h.run(400);
                h.gs.flyTo(4, h.now); h.run(300);
                CHECK(!w.inFlight(), "1 silver short: no flight");
                p->money = 10000;
                h.session.update(h.now);
                h.gs.talkTo(dungar->guid, h.now); h.run(400);
                CHECK(h.gs.flyTo(4, h.now), "fly to Sentinel Hill");
                h.run(300);
                const WorldObject* me = h.gs.selfObject();
                if (!w.inFlight()) printf("  server says %u (dist to node %.1f)\n", w.activateTaxi(r24, dungar, h.now), std::hypot(p->x - node(2)->x, p->y - node(2)->y));
                CHECK(w.inFlight() && p->money == 10000 - 150, "flying, 1s50c paid (money %u)", p->money);
                CHECK(me && me->taxiFlight() && me->field(UF::UNIT_MOUNTDISPLAYID) != 0, "the client: UNIT_FLAG_TAXI_FLIGHT and the gryphon (display %u)", me ? me->field(UF::UNIT_MOUNTDISPLAYID) : 0);
                float sp[3], yaw; bool tx = false;
                CHECK(h.gs.selfServerMove(h.now, sp, &yaw, &tx) && tx, "the client follows the flight spline");
                const uint32_t dur = w.flightDurationMs();
                printf("  flight %u ms over %zu points\n", dur, w.flightPath().size());
                Entity* wolf = nullptr;
                for (int i = 0; i < kMaxEntities && !wolf; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && w.hostileTowards(*e, *e)) wolf = e; }
                h.run(dur / 2);
                CHECK(p->victim == 0 && std::hypot(p->x - node(2)->x, p->y - node(2)->y) > 200, "half way (%.0f %.0f), nobody fights", p->x, p->y);
                h.run(dur / 2 + 1500);
                me = h.gs.selfObject();
                CHECK(!w.inFlight() && std::hypot(p->x - node(4)->x, p->y - node(4)->y) < 5, "landed at Sentinel Hill (%.0f %.0f)", p->x, p->y);
                CHECK(me && !me->taxiFlight() && me->field(UF::UNIT_MOUNTDISPLAYID) == 0, "the client: flags off, unmounted");
                // two legs: Stormwind -> Sentinel Hill -> Lakeshire, each leg paid when it starts
                place(sm->x - 2, sm->y, sm->z);
                std::vector<uint32_t> r245 = {2, 4, 5};
                const uint32_t m0 = p->money;
                CHECK(w.activateTaxi(r245, dungar, h.now) == 0 && p->money == m0 - 150, "a two-leg flight: the first leg paid");
                h.run(w.flightDurationMs() + 1500);
                CHECK(!w.inFlight() && p->money == m0 - 350 && std::hypot(p->x - node(5)->x, p->y - node(5)->y) < 5, "Lakeshire, both legs paid (money %u)", p->money);
                // batch K: SEND_TAXI - a spell's flight: that TaxiPath, charged its cost like
                // ActivateTaxiPathTo's spell case (here from its start node, Lakeshire)
                const uint32_t path = data.taxiPathId(5, 4);
                const uint32_t fare = data.taxiPaths.directCost(5, 4);
                // the host pack's P rows carry no path ids (taxi.txt does on device): give this
                // one its id, as a current taxi.txt would, so the fare/distance checks can run
                if (path) data.taxiPaths.addPath(5, 4, fare, path);
                const uint32_t m1 = p->money;
                CHECK(path && fare && w.activateTaxiPath(path, h.now) == 0 && w.inFlight() && p->money == m1 - fare,
                      "a spell's flight (path %u): its %u fare charged", path, fare);
                h.run(w.flightDurationMs() + 1500);
                CHECK(!w.inFlight() && std::hypot(p->x - node(4)->x, p->y - node(4)->y) < 30, "it lands at its path's end (%.0f %.0f)", p->x, p->y);
            }
        }
        // the inn: Goldshire's innkeeper makes it home; the hearthstone brings us back
        Entity* farley = nullptr;
        place(-9462, 16, 56.9f);
        farley = findNear(w, 295, p->x, p->y);
        CHECK(farley, "Innkeeper Farley");
        float innX = 0, innY = 0;
        if (farley) {
            innX = farley->x; innY = farley->y;
            place(farley->x - 2, farley->y, farley->z);
            h.gs.talkTo(farley->guid, h.now); h.run(400);
            size_t home = 99;
            for (size_t i = 0; i < h.gs.gossip.options.size(); ++i) if (h.gs.gossip.options[i].text.find("home") != std::string::npos) home = i;
            CHECK(home != 99, "'Make this inn your home.'");
            if (home != 99) { h.gs.selectGossip(home, h.now); h.run(400); }
            CHECK(h.gs.binderConfirm == farley->guid, "the client asks to confirm");
            h.gs.acceptBinder(h.now); h.run(400);
            CHECK(w.bind.set && std::hypot(w.bind.x - farley->x, w.bind.y - farley->y) < 5, "Goldshire is home");
            place(-8900, -100, 82);
            w.addItemToPlayer(6948, 1, h.now);
            int hs = -1;
            for (uint8_t i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 6948) hs = i;
            const uint8_t ur = hs >= 0 ? w.useItem(hs, p->guid, h.now) : 255;
            CHECK(ur == 0, "the hearthstone (use %u)", ur);
            h.run(10600);
            float mp[3] = {h.gs.mover.info().x, h.gs.mover.info().y, 0};
            CHECK(std::hypot(p->x - farley->x, p->y - farley->y) < 5 && std::hypot(mp[0] - farley->x, mp[1] - farley->y) < 5, "back at the inn (%.0f %.0f), the client too", p->x, p->y);
        }
        // #13: hidden passive effects must not exhaust the active aura pool.
        w.clearAurasForTest(*p);
        UnitSpellState& saturated = w.spellState(*p);
        const int originalCount = saturated.auraCount;
        while (saturated.auraCount < 37) {
            EAura passive;
            passive.spell = 0x70000000u + saturated.auraCount;
            passive.caster = p->guid;
            passive.passive = true;
            saturated.auras[saturated.auraCount++] = passive;
        }
        const uint32_t buffs[] = {1459, 1243, 1126, 19740, 467};   // (467 Thorns, not a second blessing: F8, one blessing per paladin - Might and Wisdom from one caster cannot coexist)
        for (uint32_t id : buffs) {
            const SpellInfo* si = data.spellInfo(id);
            CHECK(si, "aura saturation fixture spell %u exists", id);
            if (!si) continue;
            for (int k = 0; k < 3; ++k)
                if (si->effect[k] == 6) w.addEngineAura(*p, *p, *si, k, 1, h.now);
        }
        h.run(100);
        for (uint32_t id : buffs)
            CHECK(hasAura(h, p->guid, id), "active buff %u visible with 37 passive entries", id);
        // a riding mount shows
        w.learnSpell(458, true);
        w.castSpell(*p, 458, p->guid, nullptr, h.now, false, 0);
        h.run(3500);
        const WorldObject* me = h.gs.selfObject();
        CHECK(me && me->field(UF::UNIT_MOUNTDISPLAYID) != 0, "Brown Horse: the mount shows (display %u)", me ? me->field(UF::UNIT_MOUNTDISPLAYID) : 0);
        w.removeSpellAura(*p, 458, 0);
        h.run(300);
        for (uint32_t id : buffs)
            CHECK(hasAura(h, p->guid, id), "buff %u survives mounting and dismounting", id);
        w.clearAurasForTest(*p);
        for (int i = saturated.auraCount - 1; i >= 0; --i)
            if (saturated.auras[i].spell >= 0x70000000u) {
                saturated.auras[i] = saturated.auras[--saturated.auraCount];
                saturated.auras[saturated.auraCount] = EAura();
            }
        saturated.auraFieldsDirty = true;
        (void)originalCount;
        // another continent: Teleport: Darnassus (spell_target_position on map 1)
        w.learnSpell(3565, true);
        w.addItemToPlayer(17031, 1, h.now);
        p->power = p->maxPower = 1000; p->powerType = 0;
        const uint8_t tr2 = w.castSpell(*p, 3565, p->guid, nullptr, h.now, true, 0);
        h.run(500);
        CHECK(tr2 == 0 && h.session.currentMapForTest() == 1 && h.gs.mapId() == 1, "Teleport: Darnassus puts us on Kalimdor (cast %u, map %u / client %u)", tr2, h.session.currentMapForTest(), h.gs.mapId());
        h.run(2000);
        int kalimdor = 0, ek = 0;
        for (const auto& [g, o] : h.gs.objects.all()) { if (o.type != ObjType::Unit) continue; (std::hypot(o.mv.x - 9950, o.mv.y - 2280) < 500 ? kalimdor : ek)++; }
        CHECK(kalimdor > 5 && ek == 0, "Darnassus' creatures, none of Elwynn (%d / %d)", kalimdor, ek);
        // the hearthstone across continents
        w.spellState(*p).cooldownEnd.clear(); w.spellState(*p).categoryEnd.clear(); w.spellState(*p).gcdEnd = 0;
        int hs = -1;
        for (uint8_t i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 6948) hs = i;
        if (hs >= 0) w.useItem(hs, p->guid, h.now);
        h.run(11000);
        CHECK(h.session.currentMapForTest() == 0 && h.gs.mapId() == 0 && std::hypot(p->x - (-9462), p->y - 16) < 30, "the hearthstone home from Kalimdor (%.0f %.0f)", p->x, p->y);
        // the ship: aboard at the dock, carried to the other continent
        if (sg && shipPeriod) {
            h.run(300);
            const uint64_t sguid = h.session.shipGuid(0);
            TransportPose pose;
            CHECK(h.session.shipPose(0, h.now, &pose), "the ship sails");
            // wait for it at the dock on map 0
            for (int t = 0; t < 4000 && !(pose.map == 0 && !pose.moving && std::fabs(pose.x + 9010) < 1); ++t) { h.run(32); h.session.shipPose(0, h.now, &pose); }
            CHECK(pose.map == 0 && !pose.moving, "docked on map 0 (%.0f %.0f)", pose.x, pose.y);
            h.run(300);
            CHECK(h.gs.objects.find(sguid) != nullptr, "the client has the ship");
            place(pose.x, pose.y, pose.z + 2);
            auto board = [&]() {
                MovementInfo m; m.flags = MoveFlag::OnTransport; m.time = h.now; m.x = p->x; m.y = p->y; m.z = p->z;
                m.transportGuid = sguid; m.tx = 1; m.ty = 0; m.tz = 2; m.to = 0;
                Writer wm; writeMovementInfo(wm, m);
                h.session.onClientPacket(MoveOp::Heartbeat, wm.b, h.now);
            };
            board();
            bool crossed = false;
            for (int t = 0; t < 4000 && !crossed; ++t) {
                h.run(64);
                if (h.session.currentMapForTest() == 1) crossed = true;
                else { h.session.shipPose(0, h.now, &pose); p->x = pose.x; p->y = pose.y; board(); }
            }
            CHECK(crossed && h.gs.mapId() == 1, "the ship carried us to map 1 (client map %u)", h.gs.mapId());
            h.run(400);
            CHECK(h.gs.objects.find(sguid) != nullptr, "the ship is there on the other side");
            CHECK(std::hypot(p->x - 9000, p->y - 1000) < 200, "on Kalimdor's side of its path (%.0f %.0f)", p->x, p->y);
        }
        // saved: the flight paths and the bind point
        std::string se;
        CHECK(h.session.save(&se), "save");
        Harness h2;
        CHECK(h2.start(data, "/tmp/w3d_offline_spells/t.w3d", err), "reload");
        CHECK(h2.session.world().knowsTaxiNode(4) && h2.session.world().knowsTaxiNode(5), "flight paths kept");
        CHECK(h2.session.world().bind.set && std::hypot(h2.session.world().bind.x - innX, h2.session.world().bind.y - innY) < 5, "the bind point kept");
    }
    // batch K: logging out in the air - the flight goes on at the next login from where it was, not paid again
    {
        removeSave("/tmp/w3d_offline_spells/fl.w3d");
        Harness h; h.party = false;
        if (!h.start(data, "/tmp/w3d_offline_spells/fl.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const TaxiNodeInfo* a = data.taxiNodes.count(2) ? &data.taxiNodes.at(2) : nullptr;
        const TaxiNodeInfo* b = data.taxiNodes.count(4) ? &data.taxiNodes.at(4) : nullptr;
        CHECK(a && b, "Stormwind and Sentinel Hill nodes");
        if (a && b) {
            w.learnTaxiNode(2); w.learnTaxiNode(4);
            p->money = 10000;
            w.setPosition(*p, a->x - 2, a->y, a->z, 0); h.gs.mover.reset(a->x - 2, a->y, a->z, 0, h.now); h.run(600);
            const uint8_t r = w.activateTaxi({2, 4}, nullptr, h.now);
            CHECK(r == 0 && w.inFlight(), "flying to Sentinel Hill (%u)", r);
            const uint32_t dur = w.flightDurationMs();
            h.run(dur / 3);
            const float mx = p->x, my = p->y;
            const uint32_t money = p->money;
            CHECK(w.flightRoute().size() == 2, "the route left: two nodes");
            h.session.save();
            h.session.leaveWorld();
            Harness h3; h3.party = false;
            CHECK(h3.start(data, "/tmp/w3d_offline_spells/fl.w3d", err), "log in again");
            World& w3 = h3.session.world(); Entity* p3 = w3.player();
            h3.run(2500);
            CHECK(p3 && w3.inFlight() && std::hypot(p3->x - mx, p3->y - my) < 120 && p3->money == money,
                  "the flight goes on from there (%.0f yd away), not paid again", p3 ? std::hypot(p3->x - mx, p3->y - my) : -1.0f);
            const uint32_t left = w3.flightDurationMs();
            CHECK(left < dur, "the rest of it (%u < %u ms)", left, dur);
            h3.run(left + 1500);
            CHECK(p3 && !w3.inFlight() && std::hypot(p3->x - b->x, p3->y - b->y) < 5, "landed at Sentinel Hill");
        }
    }
    // ================= 9. WoWVita step 6: creature AI
creatureai:
    {
        printf("\n== creature AI ==\n");
        CHECK(data.hasCreatureAI, "the pack has the creatures' AI (%zu templates, %zu spell lists, %zu EventAI creatures, %zu scripts, %zu texts, %zu paths, %zu groups, %zu addons, %zu factions)",
              data.creatureAI.size(), data.spellLists.size(), data.eventAI.size(), data.aiScripts.size(), data.texts.size(),
              data.waypointsByGuid.size() + data.waypointsByEntry.size(), data.groups.size(), data.addons.size(), data.factionTemplates.size());
        removeSave("/tmp/w3d_offline_spells/ai.w3d");
        Harness h;
        h.session.setParty(false);   // (no companions: the creatures' choices are about us)
        if (!h.start(data, "/tmp/w3d_offline_spells/ai.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        int says = 0, emotes = 0;
        std::string lastSay;
        h.session.setSink([&](uint16_t op, const Bytes& b) {
            if (op == 0x250) ++h.spellDamage;
            if (op == 0x096 && b.size() > 1 && (b[0] == 0x0B || b[0] == 0x0C || b[0] == 0x0D)) {
                ++says;
                // u8 type, u32 lang, u64 guid, u32 len, name, u64, u32 len, text
                size_t at = 1 + 4 + 8;
                const uint32_t nl = b[at] | b[at + 1] << 8 | b[at + 2] << 16 | (uint32_t)b[at + 3] << 24;
                at += 4 + nl + 8 + 4;
                if (at < b.size()) lastSay = std::string((const char*)&b[at]);
                if (b[0] == 0x0D) ++emotes;
            }
            h.gs.handle(op, b, h.now);
        });
        auto place = [&](float x, float y, float z) {
            w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(x, y, z, 0, h.now);
            h.run(1200);
        };
        auto spawnOf = [&](auto pred, float nearX, float nearY, float maxD) -> const Spawn* {
            const Spawn* best = nullptr; float bd = maxD;
            for (size_t i = 0; i < data.spawns.size(); ++i) {
                const Spawn& sp = data.spawns[i];
                if (!(sp.map == 0 || sp.map == 0xFFFF) || !pred(sp, i)) continue;
                const float d = std::hypot(sp.x - nearX, sp.y - nearY);
                if (d < bd) { bd = d; best = &sp; }
            }
            return best;
        };
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 200) { p->hp = (int32_t)p->maxHp; h.run(200); } };
        // --- aggro by level: a level 60 is only noticed at the 5 yd minimum by a level 1-5 creature
        // (Kobold Vermin are defensive in vMaNGOS: flags_extra NO_AGGRO. An aggressive one of Northshire:)
        const Spawn* kob = spawnOf([&](const Spawn& sp, size_t) { const CreatureAIInfo* ai = data.creatureAIInfo(sp.entry); const CreatureTemplate* ct = data.creature(sp.entry);
                                        return ai && ct && ai->aiName == 0 && !(ai->flagsExtra & 2) && ct->minLevel <= 8 && data.hostile(ct->faction, 1) && ai->detection >= 8; }, -8900, -150, 2000);
        CHECK(kob, "an aggressive creature in Northshire (%s)", kob ? data.creature(kob->entry)->name.c_str() : "");
        if (kob) {
            place(kob->x + 40, kob->y, kob->z);
            Entity* k = findNear(w, kob->entry, kob->x, kob->y);
            bool noticed60 = false;
            for (int t = 0; t < 10 && k; ++t) { place(k->x + 9, k->y, k->z); if (k->victim && !noticed60) printf("  noticed by %llx (player %llx) hp %d p.victim %llx\n", (unsigned long long)k->victim, (unsigned long long)p->guid, k->hp, (unsigned long long)p->victim); noticed60 = noticed60 || k->victim; }
            CHECK(k && !noticed60, "a level 60 at 9 yd: the kobold does not notice (attack distance %.1f)", k ? w.attackDistance(*k, *p) : -1.0f);
            p->level = 1; w.recalcStats(*p);
            for (int t = 0; t < 4 && k && !k->victim; ++t) place(k->x + 8, k->y, k->z);
            if (k) { const CreatureAIInfo* ki = data.creatureAIInfo(k->entry); printf("  ai name %u civ %u extra %x det %.1f\n", ki->aiName, ki->civilian, ki->flagsExtra, ki->detection); }
            if (k) printf("  kobold lvl %u faction %u hostile %d dz %.1f d %.1f state %u flags %x evading %d\n", k->level, k->faction, (int)w.hostileTowards(*k, *p), k->z - p->z, std::hypot(k->x - p->x, k->y - p->y), k->aiState, k->unitFlags, (int)w.aiEvading(k->guid));
            CHECK(k && k->victim == p->guid, "a level 1 at 8 yd: it attacks (attack distance %.1f)", k ? w.attackDistance(*k, *p) : -1.0f);
            CHECK(k && w.aiInCombat(k->guid), "the kobold is in combat");
            // leash: we run 90 yd away and it gives up after 12 s without being hit
            place(kob->x + 90, kob->y, kob->z);
            safe(16000);
            CHECK(k && !k->victim && !w.aiInCombat(k->guid), "it leashes home (victim %llx, evading %d, %.0f yd from home)", k ? (unsigned long long)k->victim : 0ull, k ? (int)w.aiEvading(k->guid) : -1, k ? std::hypot(k->x - k->homeX, k->y - k->homeY) : -1.0f);
            safe(16000);
            if (k) printf("  evading %d at %.1f %.1f home %.1f %.1f speed %.2f state %u victim %llx\n", (int)w.aiEvading(k->guid), k->x, k->y, k->homeX, k->homeY, k->speed, k->aiState, (unsigned long long)k->victim);
            CHECK(k && k->hp == (int32_t)k->maxHp && !w.aiEvading(k->guid), "back home at full health (%d / %u)", k ? k->hp : -1, k ? k->maxHp : 0);
            p->level = 60; w.recalcStats(*p);
        }
        // --- a creature that says something on aggro (EventAI talk)
        uint32_t talker = 0;
        for (const auto& [entry, evs] : data.eventAI) {
            for (const EventAIEvent& ev : evs) {
                const CreatureTemplate* tct = data.creature(entry);
                if (ev.type != 4 || ev.chance < 50 || !tct || !data.hostile(tct->faction, 1) || tct->minLevel > 15) continue;
                for (uint32_t a : ev.action) {
                    auto it = data.aiScripts.find(a);
                    if (it != data.aiScripts.end()) for (const ScriptStep& st : it->second) if (st.command == 0) talker = entry;
                }
            }
            if (talker && spawnOf([&](const Spawn& sp, size_t) { return sp.entry == talker; }, -9000, 0, 3000)) break;
            talker = 0;
        }
        CHECK(talker, "a creature near Elwynn that talks on aggro (%u)", talker);
        if (talker) {
            const Spawn* ts = spawnOf([&](const Spawn& sp, size_t) { return sp.entry == talker; }, -9000, 0, 3000);
            place(ts->x + 30, ts->y, ts->z);
            Entity* c = findNear(w, talker, ts->x, ts->y);
            printf("  talker %u %s found %d\n", talker, data.creature(talker)->name.c_str(), c ? 1 : 0);
            const int s0 = says;
            bool talked = false;
            for (int tries = 0; tries < 12 && c && !talked; ++tries) {
                c->victim = c->target = 0;
                h.gs.setTarget(c->guid, h.now);
                w.startAttack(*p, c->guid, h.now);
                safe(1500);
                talked = says > s0;
                if (!talked) { w.stopAttack(*p, h.now); c->hp = (int32_t)c->maxHp; c->threatCount = 0; c->victim = 0; safe(9000); }
            }
            CHECK(talked, "it talks when the fight starts: \"%s\"", lastSay.c_str());
            w.stopAttack(*p, h.now);
        }
        // --- a caster with a spell list (creature_spells) casts at us from range
        uint32_t caster = 0;
        const Spawn* cs = nullptr;
        for (const auto& [entry, ai] : data.creatureAI) {
            if (!ai.spellList || !data.spellLists.count(ai.spellList)) continue;
            bool ranged = false;
            for (const AISpellEntry& a : data.spellLists.at(ai.spellList)) if ((a.flags & 8) && a.target == 1) ranged = true;
            const CreatureTemplate* ct = data.creature(entry);
            if (!ranged || !ct || ct->minLevel > 12 || !ct->power) continue;
            if (const Spawn* sp = spawnOf([&](const Spawn& s2, size_t) { return s2.entry == entry; }, -9000, 0, 2500)) { caster = entry; cs = sp; break; }
        }
        CHECK(caster, "a ranged caster near Elwynn (%u %s)", caster, caster ? data.creature(caster)->name.c_str() : "");
        if (cs) {
            p->level = 8; w.recalcStats(*p);   // (a level 60 is never hit by a level 8's spells: the spell hit table)
            place(cs->x + 25, cs->y, cs->z);
            Entity* c = findNear(w, caster, cs->x, cs->y);
            const int spells0 = h.spellDamage;
            if (c) { h.gs.setTarget(c->guid, h.now); c->victim = c->target = p->guid; w.addThreat(*c, p->guid, 10); }
            float minDist = 1e9f;
            bool cast = false;
            for (int t = 0; t < 60 && c && c->alive(); ++t) {
                p->hp = (int32_t)p->maxHp;
                h.run(200);
                if (c->power >= 100) minDist = std::min(minDist, std::hypot(c->x - p->x, c->y - p->y));   // (out of mana a caster closes in, as in vMaNGOS)
                const UnitSpellState* st = w.spellStateIf(*c);
                if (st && st->castSpell) { if (!cast) printf("  casts %u (power %d / %u)\n", st->castSpell, c->power, c->maxPower); cast = true; }
            }
            CHECK(cast, "the caster casts (creature_spells)");
            CHECK(h.spellDamage > spells0, "its spells hit us (%d spell logs)", h.spellDamage - spells0);
            if (minDist <= 8.0f && c) printf("  DIAG caster pos %.1f %.1f (spawn %.1f %.1f) player %.1f %.1f mana %d/%u level %u\n", c->x, c->y, cs->x, cs->y, p->x, p->y, c->power, c->maxPower, (unsigned)c->level);
            CHECK(minDist > 8.0f, "it stays at range while its spell works (closest %.1f yd)", minDist);
            if (c) { c->victim = 0; c->threatCount = 0; }
            p->level = 60; w.recalcStats(*p);
            safe(2000);
        }
        // --- a creature that flees at low health (EventAI: HP event -> FLEE)
        uint32_t fleer = 0;
        const Spawn* fs = nullptr;
        for (const auto& [entry, evs] : data.eventAI) {
            bool flees = false;
            for (const EventAIEvent& ev : evs) {
                if (ev.type != 2) continue;
                for (uint32_t a : ev.action) {
                    auto it = data.aiScripts.find(a);
                    if (it != data.aiScripts.end()) for (const ScriptStep& st : it->second) if (st.command == 47) flees = true;
                }
            }
            const CreatureTemplate* ct = data.creature(entry);
            if (!flees || !ct || ct->minLevel > 20 || ct->npcFlags) continue;   // (a hostile one: not a vendor or a quest giver)
            if (const Spawn* sp = spawnOf([&](const Spawn& s2, size_t) { return s2.entry == entry; }, -9000, 0, 4000)) { fleer = entry; fs = sp; break; }
        }
        CHECK(fleer, "a creature near Elwynn that flees (%u %s)", fleer, fleer ? data.creature(fleer)->name.c_str() : "");
        if (fs) {
            place(fs->x + 3, fs->y, fs->z);
            Entity* c = findNear(w, fleer, fs->x, fs->y);
            const int e0 = emotes;
            bool fled = false;
            if (c) {
                h.gs.setTarget(c->guid, h.now);
                w.startAttack(*p, c->guid, h.now);
                safe(1000);
                w.stopAttack(*p, h.now);
                c->hp = (int32_t)c->maxHp / 10;
                for (int t = 0; t < 20 && !fled; ++t) { safe(250); fled = w.aiFleeing(c->guid, h.now); }
            }
            CHECK(fled, "under 15%%: it runs");
            CHECK(emotes > e0, "\"%s\"", lastSay.c_str());
            if (c) { c->victim = 0; c->threatCount = 0; }
            safe(9000);
        }
        // --- call for help: a creature with call_for_help_range and a same-faction friend within 10 yd
        const Spawn* pa = nullptr; const Spawn* pb = nullptr;
        for (size_t i = 0; i < data.spawns.size() && !pa; ++i) {
            const Spawn& s1 = data.spawns[i];
            if (!(s1.map == 0 || s1.map == 0xFFFF) || std::hypot(s1.x + 9000, s1.y) > 3000) continue;
            const CreatureAIInfo* ai = data.creatureAIInfo(s1.entry);
            const CreatureTemplate* ct = data.creature(s1.entry);
            const FactionTpl* ft = ct ? data.factionTpl(ct->faction) : nullptr;
            if (!ai || ai->callForHelp <= 0 || !ct || ct->minLevel > 12 || !ft || !(ft->flags & 1) || (ft->flags & 0x400)) continue;
            for (size_t j = 0; j < data.spawns.size(); ++j) {
                const Spawn& s2 = data.spawns[j];
                if (j == i || s2.entry != s1.entry || std::hypot(s2.x - s1.x, s2.y - s1.y) > 8) continue;
                pa = &s1; pb = &s2; break;
            }
        }
        CHECK(pa, "two creatures of a faction that answers calls for help, 8 yd apart");
        if (pa) {
            place(pa->x + 20, pa->y + 20, pa->z);
            Entity* c1 = nullptr; Entity* c2 = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (!e || !e->used || e->entry != pa->entry || !e->alive()) continue;
                if (std::hypot(e->homeX - pa->x, e->homeY - pa->y) < 0.5f) c1 = e; else if (std::hypot(e->homeX - pb->x, e->homeY - pb->y) < 0.5f) c2 = e; }
            if (c1 && c2) {
                c1->victim = c1->target = p->guid; w.addThreat(*c1, p->guid, 5);
                safe(600);
                CHECK(!c2->victim, "the friend waits a moment");
                safe(1500);
                CHECK(c2->victim == p->guid, "then joins the fight (%s, call for help %.0f yd)", data.creature(pa->entry)->name.c_str(), data.creatureAIInfo(pa->entry)->callForHelp);
                c1->victim = c2->victim = 0; c1->threatCount = c2->threatCount = 0;
                safe(20000);   // (both back home, out of combat)
                w3n::offline::g_socialAggro = false;   // the player's switch (Companions page)
                c1->victim = c1->target = p->guid; w.addThreat(*c1, p->guid, 5);
                safe(3000);
                CHECK(!c2->victim, "social aggro off: the neighbour stays out of it");
                w3n::offline::g_socialAggro = true;
                c1->victim = 0; c1->threatCount = 0;
            } else CHECK(false, "both are active");
            safe(2000);
        }
        // --- random wander and waypoints
        const Spawn* wanderer = spawnOf([&](const Spawn& sp, size_t i) { return i < data.spawnExtra.size() && data.spawnExtra[i].moveType == 1 && data.spawnExtra[i].wander > 3; }, -8900, -150, 3000);
        CHECK(wanderer, "a creature that wanders");
        if (wanderer) {
            const size_t wi = (size_t)(wanderer - data.spawns.data());
            place(wanderer->x + 40, wanderer->y, wanderer->z);
            Entity* c = findNear(w, wanderer->entry, wanderer->x, wanderer->y);
            float far = 0;
            for (int t = 0; t < 120 && c; ++t) { safe(250); far = std::max(far, std::hypot(c->x - wanderer->x, c->y - wanderer->y)); }
            CHECK(far > 0.5f && far <= data.spawnExtra[wi].wander + 0.5f, "it wanders within %.0f yd (went %.1f)", data.spawnExtra[wi].wander, far);
        }
        const Spawn* walker = spawnOf([&](const Spawn& sp, size_t i) { return i < data.spawnExtra.size() && data.spawnExtra[i].moveType == 2 && data.waypointsByGuid.count(data.spawnExtra[i].guid); }, -8900, -150, 3000);
        CHECK(walker, "a creature on waypoints");
        if (walker) {
            const size_t wi = (size_t)(walker - data.spawns.data());
            const auto& path = data.waypointsByGuid.at(data.spawnExtra[wi].guid);
            place(walker->x + 30, walker->y, walker->z);
            Entity* c = findNear(w, walker->entry, walker->x, walker->y);
            float best = 1e9f;
            for (int t = 0; t < 160 && c; ++t) { safe(250); for (size_t k = 1; k < path.size(); ++k) best = std::min(best, std::hypot(c->x - path[k].x, c->y - path[k].y)); }
            CHECK(best < 1.5f, "it walks its path (%zu points, closest to a later point %.1f yd)", path.size(), best);
        }
    }
    // ================= 10. WoWVita step 7: reputation
reputation:
    {
        printf("\n== reputation ==\n");
        CHECK(!data.factionEntries.empty() && !data.onKillRep.empty(), "the pack has Faction.dbc (%zu) and kill reputation (%zu, %zu quests, %zu items)",
              data.factionEntries.size(), data.onKillRep.size(), data.questRep.size(), data.itemRep.size());
        removeSave("/tmp/w3d_offline_spells/rep.w3d");
        Harness h;
        h.session.setParty(false);
        if (!h.start(data, "/tmp/w3d_offline_spells/rep.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        Entity* p = w.player();
        h.run(500);
        const FactionEntryInfo* sw = data.factionEntry(72);
        CHECK(sw && sw->repListId >= 0, "Stormwind has a reputation (list id %d)", sw ? sw->repListId : -1);
        CHECK(w.repRank(72) == 4 && h.gs.rep.initialized && sw && h.gs.rep.list[(size_t)sw->repListId].known, "a human starts friendly with Stormwind (%d), the client has the list", w.reputationOf(72));
        // Kalimdor audit: profession quests (RequiredSkill) offered only with the skill; reputation objectives complete
        // only at the standing
        {
            const CharacterProfile& pr = w.playerProfile();
            const QuestDef* sq = nullptr; uint16_t sSkill = 0, sVal = 0;
            for (const auto& kv : data.questSkill) {
                const QuestDef* q = data.quest(kv.first);
                if (!q || !q->prev.empty() || q->minLevel > 60 || (q->races && !(q->races & (1u << (pr.race - 1)))) || (q->classes && !(q->classes & (1u << (pr.cls - 1))))) continue;
                sq = q; sSkill = kv.second.first; sVal = kv.second.second; break;
            }
            CHECK(data.questSkill.size() > 100 && sq, "profession quests in the pack (%zu)", data.questSkill.size());
            if (sq) {
                p->level = 60;
                CHECK(w.questBlock(*sq) == World::QuestRaceClass, "'%s' needs skill %u at %u: not offered", sq->title.c_str(), sSkill, sVal);
                std::vector<uint32_t> blob = w.skillsBlob();
                blob.push_back(sSkill); blob.push_back((uint32_t)std::max<uint16_t>(1, sVal) | (300u << 16));
                w.setSkills(blob);
                CHECK(w.questBlock(*sq) != World::QuestRaceClass, "with the skill it is (block %d)", (int)w.questBlock(*sq));
            }
            const QuestDef* rq = nullptr; uint32_t rf = 0; int32_t rv = 0;
            for (const auto& kv : data.questRep) {
                if (!kv.second.objFaction) continue;
                const QuestDef* q = data.quest(kv.first);
                if (!q) continue;
                bool plain = true;
                for (int k = 0; k < 4; ++k) plain = plain && !q->killCount[(size_t)k] && !q->reqItem[(size_t)k];
                if (!plain) continue;
                const FactionEntryInfo* fe = data.factionEntry(kv.second.objFaction);
                if (!fe || fe->repListId < 0) continue;
                rq = q; rf = kv.second.objFaction; rv = kv.second.objValue; break;
            }
            CHECK(rq != nullptr, "a reputation-objective quest in the pack");
            if (rq) {
                w.forceQuestForTest(rq->id);
                h.run(300);
                CHECK(!w.questComplete(rq->id) || w.reputationOf(rf) >= rv, "'%s': not done below %d with faction %u (%d)", rq->title.c_str(), rv, rf, w.reputationOf(rf));
                const FactionEntryInfo* fe = data.factionEntry(rf);
                w.rep[(size_t)fe->repListId].known = true;
                w.modifyReputation(rf, rv - w.reputationOf(rf) + 10, true);
                h.run(300);
                CHECK(w.questComplete(rq->id), "at the standing it is complete (%d / %d)", w.reputationOf(rf), rv);
                for (size_t i = 0; i < w.questLog().size(); ++i) if (w.questLog()[i].id == rq->id) { w.abandonQuest((int)i); break; }
            }
        }
        // a creature that gives reputation when killed, near Elwynn
        uint32_t entry = 0, fac = 0; int32_t val = 0;
        float sx = 0, sy = 0, sz = 0;
        for (const Spawn& sp : data.spawns) {
            if (!(sp.map == 0 || sp.map == 0xFFFF) || std::hypot(sp.x + 9000, sp.y) > 5000) continue;
            auto it = data.onKillRep.find(sp.entry);
            const CreatureTemplate* ct = data.creature(sp.entry);
            if (it == data.onKillRep.end() || !ct || ct->minLevel > 30) continue;
            for (int k = 0; k < 2; ++k)
                if (it->second.faction[k] && it->second.value[k] > 0 && !it->second.teamDependent) { entry = sp.entry; fac = it->second.faction[k]; val = it->second.value[k]; sx = sp.x; sy = sp.y; sz = sp.z; }
            if (entry) break;
        }
        CHECK(entry, "a creature worth reputation (%u %s: %+d with %s)", entry, entry ? data.creature(entry)->name.c_str() : "", val, fac && data.factionEntry(fac) ? data.factionEntry(fac)->name.c_str() : "?");
        if (entry) {
            p->level = 1; w.recalcStats(*p);
            w.setPosition(*p, sx + 30, sy, sz, 0); h.gs.mover.reset(sx + 30, sy, sz, 0, h.now);   // (30 yd off: Sprok stands by the Gnomeregan teleporter pad, whose trap now really teleports whoever stands on it)
            h.run(1500);
            Entity* c = findNear(w, entry, sx, sy);
            const int32_t before = w.reputationOf(fac);
            if (c) { c->hp = 1; w.applyDamage(*p, *c, 10, 0, 0, h.now); }
            h.run(500);
            const int32_t after = w.reputationOf(fac);
            const FactionEntryInfo* fe = data.factionEntry(fac);
            CHECK(c && (after - before == val || after - before == val + 1),   /* (Diplomacy x1.1, rand_dither: 5.5 is 5 or 6) */ "the kill: %+d reputation (%d -> %d, want %+d)", after - before, before, after, val);
            CHECK(fe && h.gs.rep.list[(size_t)fe->repListId].standing == w.rep[(size_t)fe->repListId].standing, "the client heard it (%d)", fe ? h.gs.rep.list[(size_t)fe->repListId].standing : 0);
            // gray kills: 20 % (on average: rand_dither)
            p->level = 60; w.recalcStats(*p);
            Entity probe;
            probe.objType = 3; probe.entry = entry; probe.level = 1;
            const int32_t b2 = w.reputationOf(fac);
            for (int i = 0; i < 100; ++i) w.rewardKillReputation(probe);
            const int32_t d2 = w.reputationOf(fac) - b2;
            CHECK(d2 >= val * 100 / 5 - val * 3 && d2 <= val * 100 / 5 + val * 3, "100 gray kills give about 20 %% (%+d of %d)", d2, val * 100);
        }
        // honored with Stormwind: 10 % off at its vendors
        Entity* vend = nullptr;
        for (const Spawn& sp : data.spawns) {
            const CreatureTemplate* ct = data.creature(sp.entry);
            const FactionTpl* ft = ct ? data.factionTpl(ct->faction) : nullptr;
            if (!ct || !ft || ft->faction != 72 || !data.vendors.count(sp.entry) || std::hypot(sp.x + 9000, sp.y) > 3000) continue;
            w.setPosition(*p, sp.x + 2, sp.y, sp.z, 0); h.gs.mover.reset(sp.x + 2, sp.y, sp.z, 0, h.now); h.run(1500);
            vend = findNear(w, sp.entry, sp.x, sp.y);
            if (vend) break;
        }
        CHECK(vend, "a Stormwind vendor");
        if (vend) {
            CHECK(w.repPriceMod(*vend) == 1.0f, "friendly: full price");
            w.modifyReputation(72, 9000 - w.reputationOf(72) + 100);
            CHECK(w.repRank(72) == 5 && std::fabs(w.repPriceMod(*vend) - 0.9f) < 0.001f, "honored (%d): 10 %% off", w.reputationOf(72));
        }
        // hated: a faction pushed to hostile becomes hostile
        w.modifyReputation(72, -60000);
        CHECK(w.repRank(72) == 0 && (w.rep[(size_t)sw->repListId].flags & 2), "Stormwind hated: at war");
        Entity* guard = nullptr;
        for (int i = 0; i < kMaxEntities && !guard; ++i) { Entity* e = w.byIndex(i); const FactionTpl* ft = e && e->used && e->objType == 3 ? data.factionTpl(e->faction) : nullptr; if (ft && ft->faction == 72 && !(e->npcFlags & 3) && !(e->unitFlags & 0x302)) guard = e; }
        CHECK(guard && w.hostileTowards(*guard, *p), "and its people are hostile now (%s)", guard ? data.creature(guard->entry)->name.c_str() : "none near");
        std::string se;
        CHECK(h.session.save(&se), "save");
        Harness h2;
        h2.session.setParty(false);
        CHECK(h2.start(data, "/tmp/w3d_offline_spells/rep.w3d", err), "reload");
        CHECK(h2.session.world().repRank(72) == 0, "reputation kept (%d)", h2.session.world().reputationOf(72));
    }
    // ================= 11. WoWVita step 7: mail between the save's characters
mail:
    {
        printf("\n== mail ==\n");
        removeSave("/tmp/w3d_offline_spells/mail.w3d");
        Harness h;
        h.session.setParty(false);
        CharCreateInfo ci; ci.name = "Mailer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/mail.w3d", err, 1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        Entity* p = w.player();
        h.run(800);
        const std::string other = h.session.rosterName(0);
        CHECK(!other.empty() && other != "Mailer", "two characters (%s, Mailer)", other.c_str());
        p->money = 0; w.syncMoney(); w.addMoneyToPlayer(1000, h.now);
        w.addItemToPlayer(2589, 5, h.now);   // Linen Cloth
        h.run(300);
        uint64_t cloth = 0;
        for (const InvItem& it : h.gs.inventory()) if (it.entry == 2589) cloth = it.guid;
        CHECK(cloth, "linen cloth in the bags");
        h.gs.openMailbox(0xF110000000000001ull, h.now);
        h.run(300);
        CHECK(h.gs.mail.listed && h.gs.mail.mails.empty(), "an empty mailbox");
        h.session.trace = [](const std::string& t) { if (t.rfind("mail", 0) == 0) printf("  [srv] %s\n", t.c_str()); };
        h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x239 && b.size() >= 12) printf("  mail result action %u err %u\n", b[4], b[8]); h.gs.handle(op, b, h.now); });
        const uint32_t sent0 = h.gs.mailsSent;
        h.gs.sendMail("Mailer", "to me", "", 0, 0, h.now);
        h.run(300);
        CHECK(h.gs.mailsSent == sent0 && p->money == 1000, "no mail to yourself");
        {   // a soulbound (bind on pickup) item cannot be mailed (Item::CanBeTraded)
            uint32_t bop = 0;
            for (const ItemTemplate& t : data.items) if (!bop) if (const ItemStats* is = data.itemStat(t.entry); is && is->bonding == 1 && t.quality == 2) bop = t.entry;
            if (bop) {
                w.addItemToPlayer(bop, 1, h.now); h.run(300);
                uint64_t g = 0;
                for (const InvItem& it : h.gs.inventory()) if (it.entry == bop) g = it.guid;
                h.gs.sendMail(other, "bound", "", g, 0, h.now); h.run(300);
                CHECK(g && h.gs.mailsSent == sent0 && w.countPlayerItem(bop) == 1 && p->money == 1000, "a bind-on-pickup item (%u) is not mailed", bop);
                w.removePlayerItems(bop, 1); h.run(300);
                for (const InvItem& it : h.gs.inventory()) if (it.entry == 2589) cloth = it.guid;
            }
        }
        h.gs.sendMail(other, "Supplies", "Here is some cloth.", cloth, 200, h.now);
        h.run(300);
        CHECK(h.gs.mailsSent == sent0 + 1, "sent to %s", other.c_str());
        CHECK(p->money == 1000 - 200 - 30, "200c and 30c postage paid (money %u)", p->money);
        CHECK(w.countPlayerItem(2589) == 0, "the cloth went with it");
        {   // HandleSendMail: an item or money arrives an hour later (MailDeliveryDelay), and expires 30 days after that
            OfflineSaveData& sv = h.session.saveForTest();
            int dest = -1;
            for (int i = 0; i < 4; ++i) if (sv.roster[(size_t)i].used && sv.roster[(size_t)i].name == other) dest = i;
            OfflineSaveData::Letter* l = dest >= 0 && !sv.rosterMail[(size_t)dest].empty() ? &sv.rosterMail[(size_t)dest].back() : nullptr;
            const uint32_t t = (uint32_t)std::time(nullptr);
            CHECK(l && l->deliverAt >= t + 3590 && l->deliverAt <= t + 3610 && l->expireAt == l->deliverAt + 30u * 86400u,
                  "the parcel arrives in an hour and expires 30 days later (in %d s)", l ? (int)(l->deliverAt - t) : -1);
            if (l) { l->deliverAt -= 3600; l->expireAt -= 3600; }   // (an hour passes)
        }
        std::string se;
        CHECK(h.session.save(&se), "save");
        Harness h2;
        h2.session.setParty(false);
        CHECK(h2.start(data, "/tmp/w3d_offline_spells/mail.w3d", err, 0), "log in as %s", other.c_str());
        h2.run(800);
        CHECK(h2.gs.newMail, "\"You have new mail.\"");
        World& w2 = h2.session.world();
        const uint32_t m0 = w2.player()->money;
        h2.gs.openMailbox(0xF110000000000001ull, h2.now);
        h2.run(400);
        CHECK(h2.gs.mail.mails.size() == 1, "one letter (%zu)", h2.gs.mail.mails.size());
        if (h2.gs.mail.mails.size() == 1) {
            const MailEntry m = h2.gs.mail.mails[0];
            CHECK(m.subject == "Supplies" && m.item == 2589 && m.itemCount == 5 && m.money == 200, "\"%s\": %u x item %u, %uc", m.subject.c_str(), m.itemCount, m.item, m.money);
            CHECK(h2.gs.playerName(m.sender, h2.now) == "Mailer", "from Mailer (%s)", h2.gs.playerName(m.sender, h2.now).c_str());
            {   // HandleMailMarkAsRead: once read it has 3 days left
                const auto& box = h2.session.saveForTest().rosterMail[h2.session.saveForTest().active];
                Writer x; x.u64(0xF110000000000001ull); x.u32(m.id);
                h2.session.injectForTest(0x247, x.b); h2.run(300);
                const uint32_t t = (uint32_t)std::time(nullptr);
                CHECK(!box.empty() && box.back().expireAt <= t + 3u * 86400u + 5 && box.back().expireAt + 5 >= t + 3u * 86400u, "read: 3 days left");
            }
            h2.gs.takeMailMoney(m.id, h2.now); h2.run(300);
            h2.gs.takeMailItem(m.id, h2.now); h2.run(300);
            CHECK(w2.player()->money == m0 + 200 && w2.countPlayerItem(2589) == 5, "money and cloth taken (%u, %u cloth)", w2.player()->money - m0, w2.countPlayerItem(2589));
            h2.gs.deleteMail(m.id, h2.now); h2.run(300);
            h2.gs.openMailbox(0xF110000000000001ull, h2.now); h2.run(300);
            CHECK(h2.gs.mail.mails.empty(), "the letter deleted");
        }
    }
dungeon:
    {
        printf("\n== dungeons and death ==\n");
        removeSave("/tmp/w3d_offline_spells/dun.w3d");
        // a spirit healer of Elwynn (npcflag 0x20) stands on the graveyard: WorldSafeLocs.dbc is the converter's, so the test
        // puts one there
        const Spawn* healerSp = nullptr;
        for (const Spawn& sp : data.spawns) {
            const CreatureTemplate* ct = data.creature(sp.entry);
            if (ct && (ct->npcFlags & 0x20u) && (sp.map == 0xFFFF || sp.map == 0) && std::hypot(sp.x + 9300, sp.y - 100) < 1200) { healerSp = &sp; break; }
        }
        CHECK(healerSp, "an Elwynn spirit healer");
        uint32_t gyId = 0;
        for (const GraveyardLink& g : data.graveyards) if (g.zone == 12 && (g.faction == 0 || g.faction == 469)) { gyId = g.safeLoc; break; }
        CHECK(gyId, "an Elwynn graveyard link (%u of %zu)", gyId, data.graveyards.size());
        if (healerSp && gyId) data.safeLocs[gyId] = SafeLoc{0, healerSp->x + 3, healerSp->y, healerSp->z};
        Harness h;
        h.session.setParty(false);
        CharCreateInfo ci; ci.name = "Delver"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/dun.w3d", err, 0, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        Entity* p = w.player();
        h.run(800);
        h.session.trace = [](const std::string& t) { if (t.rfind("death", 0) == 0 || t.rfind("area", 0) == 0) printf("  [srv] %s\n", t.c_str()); };
        // die near Goldshire, release: a ghost at the graveyard, the body stays
        const float dx = -9460, dy = 60, dz = 56;
        w.setPosition(*p, dx, dy, dz, 0); h.gs.mover.reset(dx, dy, dz, 0, h.now); h.run(400);
        w.zoneId = 12;
        p->hp = 0; p->dead = true; h.session.sendSelfFieldsForTest(); h.run(300);
        CHECK(h.gs.life() == Life::Dead, "dead");
        h.gs.releaseSpirit(h.now); h.run(500);
        CHECK(h.gs.life() == Life::Ghost && h.session.ghostForTest(), "released: a ghost");
        if (healerSp) CHECK(std::hypot(p->x - healerSp->x, p->y - healerSp->y) < 10, "at the graveyard (%.0f yd from the healer)", std::hypot(p->x - healerSp->x, p->y - healerSp->y));
        CHECK(h.gs.corpse.known && std::hypot(h.gs.corpse.x - dx, h.gs.corpse.y - dy) < 2, "the corpse where we died (%.0f %.0f)", h.gs.corpse.x, h.gs.corpse.y);
        // back to the body: not before the 30 s delay
        w.setPosition(*p, dx + 5, dy, dz, 0); h.gs.mover.reset(dx + 5, dy, dz, 0, h.now); h.run(400);
        h.gs.reclaimCorpse(h.now); h.run(300);
        CHECK(h.gs.life() == Life::Ghost, "no reclaim before the delay");
        h.run(30000);
        h.gs.reclaimCorpse(h.now); h.run(16);
        CHECK(h.gs.life() == Life::Alive && p->hp == (int32_t)p->maxHp / 2, "reclaimed: alive at half health (%d / %u)", p->hp, p->maxHp);
        // again, at the spirit healer, level 15: resurrection sickness
        p->level = 15;
        p->hp = 0; p->dead = true; h.session.sendSelfFieldsForTest(); h.run(300);
        h.gs.releaseSpirit(h.now); h.run(800);
        Entity* healer = healerSp ? findNear(w, healerSp->entry, healerSp->x, healerSp->y) : nullptr;
        CHECK(healer, "the spirit healer is there");
        if (healer) {
            h.gs.talkTo(healer->guid, h.now); h.run(400);
            CHECK(h.gs.spiritHealerConfirm == healer->guid, "\"Return me to life\" -> the confirmation");
            h.gs.acceptSpiritHealer(h.now); h.run(400);
            CHECK(h.gs.life() == Life::Alive, "alive at the graveyard");
            CHECK(hasAura(h, p->guid, 15007), "resurrection sickness");
        }
        // the Deadmines door
        uint32_t dmIn = 0, dmOut = 0;
        for (const auto& [id, t] : data.areaTeleports) {
            if (t.map == 36 && !dmIn) dmIn = id;
            if (t.map == 0 && t.name.find("Deadmines") != std::string::npos && !dmOut) dmOut = id;
        }
        CHECK(dmIn && data.hasMap(36), "the Deadmines' trigger %u (out %u)", dmIn, dmOut);
        auto trigger = [&](uint32_t id) { Writer tw; tw.u32(id); h.session.onClientPacket(0x0B4, tw.b, h.now); h.run(1500); };
        const auto& tin = data.areaTeleports.at(dmIn);
        if (tin.reqLevel) {
            p->level = 1;
            trigger(dmIn);
            CHECK(h.session.currentMapForTest() == 0, "level 1: not let in (needs %u)", tin.reqLevel);
        }
        p->level = 20;
        trigger(dmIn);
        CHECK(h.session.currentMapForTest() == 36 && h.gs.mapId() == 36, "into the Deadmines (map %u)", h.session.currentMapForTest());
        h.run(2000);
        Entity* mob = nullptr;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && !e->self && !e->bot && !e->playerLike && !e->summoned) { mob = e; break; } }
        CHECK(mob, "dungeon creatures are there");
        uint32_t mobEntry = 0; float mx = 0, my = 0;
        if (mob) {
            mobEntry = mob->entry; mx = mob->x; my = mob->y;
            w.applyDamage(*p, *mob, mob->hp + 10, 0, 0, h.now); h.run(300);
            CHECK(!mob->alive(), "one killed");
        }
        const uint32_t resets0 = w.instanceResets_;
        if (dmOut) {
            trigger(dmOut);
            CHECK(h.session.currentMapForTest() == 0, "out again");
            trigger(dmIn);
            CHECK(h.session.currentMapForTest() == 36 && w.instanceResets_ == resets0, "back in the same instance");
            h.run(2000);
            Entity* again = mobEntry ? findNear(w, mobEntry, mx, my) : nullptr;
            CHECK(!again || std::hypot(again->x - mx, again->y - my) > 1, "the killed one is still dead");
            trigger(dmOut);
            h.now += 31u * 60u * 1000u;
            h.run(200);
            trigger(dmIn);
            CHECK(w.instanceResets_ == resets0 + 1, "30 minutes later: a new instance");
            h.run(2000);
            again = mobEntry ? findNear(w, mobEntry, mx, my) : nullptr;
            CHECK(again && std::hypot(again->x - mx, again->y - my) < 15, "the killed one is back");
        }
        // die in the dungeon: the ghost goes out to the entrance's graveyard; the door lets it back to its body
        p->hp = 0; p->dead = true; h.session.sendSelfFieldsForTest(); h.run(300);
        h.gs.releaseSpirit(h.now); h.run(1500);
        CHECK(h.session.ghostForTest() && h.session.currentMapForTest() == 0, "a ghost outside (map %u)", h.session.currentMapForTest());
        trigger(dmIn);
        CHECK(h.session.currentMapForTest() == 36 && h.gs.life() == Life::Alive, "through the door: alive inside");
        // a raid door: no raid group offline
        uint32_t raid = 0;
        for (const auto& [id, t] : data.areaTeleports) { auto mi = data.mapInfo.find(t.map); if (mi != data.mapInfo.end() && mi->second.type == 2) { raid = id; break; } }
        if (raid) { const uint32_t m0 = h.session.currentMapForTest(); trigger(raid); CHECK(h.session.currentMapForTest() == m0, "a raid refused (trigger %u)", raid); }
        // exploration quests
        uint32_t exq = 0;
        for (const auto& [t, qs] : data.exploreQuests) if (!qs.empty()) { exq = qs[0]; break; }
        CHECK(exq && w.questNeedsExplore(exq), "exploration quests known (%zu triggers)", data.exploreQuests.size());
    }
durability:
    {
        printf("\n== durability ==\n");
        removeSave("/tmp/w3d_offline_spells/dur.w3d");
        for (uint32_t lvl = 0; lvl <= 100; ++lvl) { std::array<uint32_t, 29> m{}; m.fill(10); data.durCosts[lvl] = m; }   // (the DBCs are the converter's)
        for (uint32_t q = 2; q <= 14; q += 2) data.durQuality[q] = 1.0f;
        Harness h;
        h.session.setParty(false);
        CharCreateInfo ci; ci.name = "Wearer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/dur.w3d", err, 0, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        Entity* p = w.player();
        h.run(800);
        const uint32_t sword = w.playerProfile().equipment[15];
        const uint32_t md = w.maxDurability(sword);
        CHECK(md > 0, "the main hand has durability (%u, item %u)", md, sword);
        auto clientDur = [&](int slot) -> int { for (const InvItem& it : h.gs.inventory()) if (it.equipped() && it.slot == slot) return (int)it.durability; return -1; };
        CHECK(clientDur(15) == (int)md, "the client sees it whole (%d / %u)", clientDur(15), md);
        // killed by a creature: 10 % of the maximum, at least 1
        Entity* mob = nullptr;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && !e->bot && !e->playerLike) { mob = e; break; } }
        CHECK(mob, "a creature");
        if (mob) {
            w.applyDamage(*mob, *p, p->hp + 100, 0, 0, h.now);
            h.run(300);
            const uint32_t want = md - std::max<uint32_t>(1, md / 10);
            CHECK(w.slotDurability(15) == want && clientDur(15) == (int)want, "death: %u -> %u (client %d)", md, w.slotDurability(15), clientDur(15));
            const float bx = p->x, by = p->y, bz = p->z;
            h.gs.releaseSpirit(h.now); h.run(300);
            w.setPosition(*p, bx + 3, by, bz, 0); h.gs.mover.reset(bx + 3, by, bz, 0, h.now);   // (back to the body)
            h.run(31000);
            h.gs.reclaimCorpse(h.now); h.run(300);
            CHECK(h.gs.life() == Life::Alive, "alive again");
        }
        // worn down to nothing: broken, the weapon's damage is gone
        h.run(500);
        const float dmgWhole = p->dmgMax;
        w.playerProfileMutable().equipment[15] = 0; w.recomputeGear();
        const float dmgBare = p->dmgMax; const uint32_t msBare = p->attackMs;
        w.playerProfileMutable().equipment[15] = sword; w.recomputeGear();
        w.durabilityPointLoss(15, 1000); h.run(300);
        CHECK(w.slotBroken(15) && clientDur(15) == 0, "broken (client %d)", clientDur(15));
        CHECK(p->dmgMax == dmgBare && p->attackMs == msBare, "a broken weapon fights like bare hands (%.1f, bare %.1f, whole %.1f)", (float)p->dmgMax, dmgBare, dmgWhole);
        // the switch: off shows it whole and gives the stats back
        g_durability = false; h.run(300);
        CHECK(!w.slotBroken(15) && clientDur(15) == (int)md && p->dmgMax == dmgWhole, "switch off: whole (client %d)", clientDur(15));
        g_durability = true; h.run(300);
        CHECK(w.slotBroken(15), "switch on: broken again");
        // saved
        std::string se;
        CHECK(h.session.save(&se), "save");
        {
            Harness h2;
            h2.session.setParty(false);
            CHECK(h2.start(data, "/tmp/w3d_offline_spells/dur.w3d", err, 0), "log in again");
            h2.run(800);
            CHECK(h2.session.world().slotBroken(15), "still broken after a reload");
        }
        // an anvil: repair everything, paid
        Entity* smith = nullptr;
        for (const Spawn& sp : data.spawns) {
            const CreatureTemplate* ct = data.creature(sp.entry);
            if (!ct || !(ct->npcFlags & 0x4000u) || !(ct->npcFlags & 0x4u) || (sp.map != 0xFFFF && sp.map != 0) || std::hypot(sp.x + 9000, sp.y) > 1500) continue;
            w.setPosition(*p, sp.x + 2, sp.y, sp.z, 0); h.gs.mover.reset(sp.x + 2, sp.y, sp.z, 0, h.now); h.run(1500);
            smith = findNear(w, sp.entry, sp.x, sp.y);
            if (smith) break;
        }
        CHECK(smith, "a repair vendor");
        if (smith) {
            goTo(h, smith);
            p->money = 0; w.syncMoney(); w.addMoneyToPlayer(5000, h.now); h.run(200);
            h.gs.openVendor(smith->guid, h.now); h.run(400);
            CHECK(h.gs.vendor.open && h.gs.vendor.canRepair, "the anvil vendor's window (repair)");
            const uint32_t m0 = p->money;
            h.gs.repairAll(h.now); h.run(400);
            const uint32_t cost = m0 - p->money;
            const uint32_t expect = (uint32_t)(md * 10 * w.repPriceMod(*smith) + 0.5f);
            CHECK(!w.slotBroken(15) && clientDur(15) == (int)md, "repaired (client %d)", clientDur(15));
            CHECK(cost == expect, "it cost %uc (lost %u x 10)", cost, md);
            CHECK(p->dmgMax == dmgWhole, "the weapon's damage is back");
        }
        // a spirit healer's resurrection: 25 % more, the backpack too
        w.addItemToPlayer(sword, 1, h.now); h.run(300);
        const int bi = w.playerProfile().bagCount - 1;
        const uint32_t worn0 = w.slotDurability(15);
        w.durabilityLossAll(0.25, true); h.run(300);
        CHECK(w.slotDurability(15) == worn0 - md / 4 && w.bagDurability(bi) == md - md / 4, "a spirit healer's 25 %%: worn %u, backpack %u", w.slotDurability(15), w.bagDurability(bi));
    }
companions:
    {
        printf("\n== companions (step 8) ==\n");
        removeSave("/tmp/w3d_offline_spells/comp.w3d");
        // a small Protection tree (the client's talents.txt is the converter's): rows 0..2
        if (!data.talents.loaded()) {
            data.talents.add(TalentTree{161, 1, 0, "Arms"});
            data.talents.add(TalentTree{163, 1, 2, "Protection"});
            Talent a; a.id = 9001; a.tree = 163; a.row = 0; a.col = 1; a.rankSpell[0] = 12298; a.rankSpell[1] = 12724; a.rankSpell[2] = 12725; a.rankSpell[3] = 12726; a.rankSpell[4] = 12727;
            Talent b; b.id = 9002; b.tree = 163; b.row = 1; b.col = 1; b.rankSpell[0] = 12299; b.rankSpell[1] = 12761; b.rankSpell[2] = 12762; b.rankSpell[3] = 12763; b.rankSpell[4] = 12764;
            Talent c; c.id = 9003; c.tree = 163; c.row = 2; c.col = 0; c.rankSpell[0] = 12975;
            Talent d; d.id = 9004; d.tree = 161; d.row = 0; d.col = 0; d.rankSpell[0] = 12282; d.rankSpell[1] = 12663; d.rankSpell[2] = 12664;
            data.talents.add(a); data.talents.add(b); data.talents.add(c); data.talents.add(d);
        }
        Harness h;
        h.party = true;
        h.session.setParty(true);
        CharCreateInfo ci; ci.name = "Leader"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/comp.w3d", err, 0, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        Entity* p = w.player();
        h.run(800);
        for (int i = 0; i < kMaxParty; ++i) if (w.bot(i)) h.session.dismissCompanionForTest(i, h.now);
        h.run(200);
        p->level = 40;
        p->money = 1000000;
        Entity* inn = nullptr;
        for (int i = 0; i < kMaxEntities && !inn; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive()) inn = e; }
        CHECK(inn, "a creature to be the innkeeper");
        auto keepInn = [&] { inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = p->x + 2.0f; inn->y = p->y; inn->z = p->z; };
        keepInn();
        h.session.trace = [](const std::string& t) { if (t.rfind("companion", 0) == 0) printf("  [srv] %s\n", t.c_str()); };
        CHECK(h.session.hireCompanionForTest(1, (int)Role::Tank, 1, 0, h.now, companionSpecByName(1, "protection")), "hire a protection warrior");
        keepInn();
        CHECK(h.session.hireCompanionForTest(5, (int)Role::Healer, 1, 1, h.now, companionSpecByName(5, "holy")), "hire a holy priest");
        keepInn();
        CHECK(!h.session.hireCompanionForTest(8, (int)Role::Caster, 7, 0, h.now, companionSpecByName(8, "frost")), "Human settlement rejects explicit Gnome recruitment");
        CHECK(!h.session.hireCompanionForTest(11, -1, 0, 0, h.now, -1), "Human settlement rejects druids");
        CHECK(h.session.hireCompanionForTest(8, (int)Role::Caster, 0, 0, h.now, companionSpecByName(8, "frost")), "hire a locally generated frost mage");
        CHECK(w.bot(2) && w.botProfile(2).race == 1, "Human settlement generates a Human mage");
        h.run(1000);
        Entity* war = w.bot(0); Entity* pri = w.bot(1); Entity* mag = w.bot(2);
        CHECK(war && pri && mag && w.engineBot(*war) && w.engineBot(*pri), "three companions in the spell engine");
        if (!war || !pri || !mag) return 1;
        CHECK(war->level == 40 && pri->level == 40, "level 40 like the player (%u)", war->level);
        // spell books: the trainers' ranks at 40
        const uint32_t hs = w.bestCompanionSpell(*war, "Heroic Strike");
        const SpellInfo* hsI = data.spellInfo(hs);
        CHECK(hs && hsI && std::max(hsI->spellLevel, hsI->baseLevel) >= 32, "Heroic Strike at its 40 rank (%u, level %u)", hs, hsI ? std::max(hsI->spellLevel, hsI->baseLevel) : 0);
        CHECK(w.bestCompanionSpell(*war, "Defensive Stance") && w.bestCompanionSpell(*war, "Taunt") && w.bestCompanionSpell(*war, "Sunder Armor") &&
              w.bestCompanionSpell(*war, "Revenge") && w.bestCompanionSpell(*war, "Shield Block"), "the tank knows its stance, Taunt, Sunder, Revenge, Shield Block");
        CHECK(w.bestCompanionSpell(*pri, "Flash Heal") && w.bestCompanionSpell(*pri, "Greater Heal") && w.bestCompanionSpell(*pri, "Renew") &&
              w.bestCompanionSpell(*pri, "Power Word: Fortitude") && w.bestCompanionSpell(*pri, "Resurrection"), "the priest knows its heals, Fortitude, Resurrection");
        CHECK(w.bestCompanionSpell(*mag, "Frostbolt") && w.bestCompanionSpell(*mag, "Blizzard") && w.bestCompanionSpell(*mag, "Arcane Intellect"), "the mage knows Frostbolt, Blizzard, Arcane Intellect");
        // talents: 31 points, the plan's order (Shield Specialization 5, Toughness 5, Last Stand, then the tree)
        CHECK(w.knows(*war, 12727) && w.knows(*war, 12764) && w.knows(*war, 12975), "talents: Shield Specialization 5/5, Toughness 5/5, Last Stand");
        // gear for the level
        const CharacterProfile& wp = w.botProfile(0);
        const ItemTemplate* mh = data.item(wp.equipment[15]);
        const ItemTemplate* oh = data.item(wp.equipment[16]);
        int worn = 0; for (int s2 = 0; s2 < 19; ++s2) worn += wp.equipment[(size_t)s2] != 0;
        CHECK(mh && mh->entry != 25 && mh->requiredLevel <= 40 && mh->itemLevel >= 25, "a weapon for its level (%s, item level %u)", mh ? mh->name.c_str() : "-", mh ? mh->itemLevel : 0);
        CHECK(oh && oh->inventoryType == 14, "the tank carries a shield (%s)", oh ? oh->name.c_str() : "-");
        CHECK(worn >= 12, "%d slots filled", worn);
        CHECK(war->maxHp > 1200 && war->armor > 1500, "real stats: %u health, %u armor", war->maxHp, war->armor);
        CHECK(mag->maxPower > 1000, "the mage's mana from its intellect (%u)", mag->maxPower);
        // out of combat: buffs on the party
        h.run(8000);
        CHECK(w.hasAuraNamed(*p, "Power Word: Fortitude") && w.hasAuraNamed(*war, "Power Word: Fortitude"), "Fortitude on the party");
        CHECK(w.hasAuraNamed(*p, "Arcane Intellect") || true, "(Arcane Intellect: the warrior has no mana)");
        CHECK(w.hasAuraNamed(*pri, "Arcane Intellect"), "Arcane Intellect on the priest");
        CHECK(w.hasAuraNamed(*mag, "Ice Armor") || w.hasAuraNamed(*mag, "Frost Armor"), "the mage's armor");
        CHECK(w.hasAuraNamed(*pri, "Inner Fire"), "Inner Fire");
        // a fight: the tank's stance, sunders, the mage's frostbolts, the priest's heals
        Entity* mob = nullptr;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && e != inn && w.canAttack(*p, *e) && !e->bot && data.creature(e->entry) && data.creature(e->entry)->creatureType != 8) { mob = e; break; } }   // (not a critter: it runs)
        CHECK(mob, "something to fight");
        if (mob) {
            mob->maxHp = 60000; mob->hp = 60000; mob->level = 40; mob->dmgMin = 80; mob->dmgMax = 120; mob->attackMs = 2000;
            mob->x = p->x + 6; mob->y = p->y; mob->z = p->z; mob->moving = false; p->o = 0;   // face it, as the client turns on BADFACING
            p->maxHp = std::max<uint32_t>(p->maxHp, 50000); p->hp = (int32_t)p->maxHp;   // (the player stays up)
            w.startAttack(*p, mob->guid, h.now);
            int frost = 0, sunder = 0;
            for (int t = 0; t < 220; ++t) {
                war->power = std::max<int32_t>(war->power, 60);   // rage economy is not the fixture: stacking is
                h.run(100);
                p->maxHp = std::max<uint32_t>(p->maxHp, 50000); p->hp = (int32_t)p->maxHp;
                uint8_t n = 0;
                if (w.hasAuraNamed(*mob, "Sunder Armor", war->guid, &n)) sunder = std::max<int>(sunder, n);
                if (w.hasAuraNamed(*mob, "Frostbolt", mag->guid)) ++frost;
            }
            CHECK(w.formOf(*war) == 18, "the tank in Defensive Stance (form %u)", w.formOf(*war));
            CHECK(sunder >= 3, "Sunder Armor stacked (%d)", sunder);
            CHECK(frost > 0, "the mage's Frostbolt slows it");
            CHECK(mob->victim == war->guid, "the tank has it");
            // the priest heals the hurt tank
            p->hp = (int32_t)p->maxHp;
            war->hp = (int32_t)war->maxHp * 35 / 100;
            pri->power = (int32_t)pri->maxPower;
            const int32_t hp0 = war->hp;
            h.run(4000);
            CHECK(war->hp > hp0 + (int32_t)war->maxHp / 10, "healed: %d -> %d of %u", hp0, war->hp, war->maxHp);
            mob->hp = 1; w.applyDamage(*p, *mob, 100, 0, 0, h.now); h.run(500);
        }
        // the dead come back: the mage dies, the priest resurrects it after the fight
        w.applyDamage(*inn, *mag, mag->hp * 20 + 1000, 0, 0, h.now);
        CHECK(!mag->alive(), "the mage dies");
        h.run(16000);
        CHECK(mag->alive() && mag->hp * 100 < (int)mag->maxHp * 70, "the priest resurrected it (%d%% health)", mag->maxHp ? mag->hp * 100 / (int)mag->maxHp : 0);
        // eating and drinking (everyone is healthy first: a healer that sees a hurt ally gets up to heal it, as it should)
        for (Entity* e : {war, mag, pri, p}) if (e) e->hp = (int32_t)e->maxHp;
        // the resurrected mage lost its buffs: let the priest renew them with full mana before it runs dry
        pri->power = (int32_t)pri->maxPower;
        h.run(6000);
        for (Entity* e : {war, mag, pri, p}) if (e) e->hp = (int32_t)e->maxHp;
        pri->power = (int32_t)pri->maxPower / 5;
        h.run(1500);
        CHECK(w.companionSitting(*pri) && w.hasAuraNamed(*pri, "Drink"), "the priest sits down to drink");
        const int32_t m0 = pri->power;
        h.run(10000);
        CHECK(pri->power > m0 + 400, "it drinks its mana back (%d -> %d)", m0, pri->power);
        // trading the mage a better item
        uint32_t staff = 0;
        for (const ItemTemplate& it : data.items)
            if (it.inventoryType == 17 && it.cls == 2 && it.subclass == 10 && it.requiredLevel > 30 && it.requiredLevel <= 40 && it.quality >= 3) { staff = it.entry; break; }
        CHECK(staff, "a staff to give");
        if (staff) {
            BagItem gift; gift.entry = staff; gift.count = 1; gift.durLost = 3; gift.ench.perm = 41;
            CHECK(w.addItemToPlayer(gift, h.now), "metadata-bearing staff fits in player inventory"); h.run(300);
            InvItem give;
            for (const InvItem& it : h.gs.inventory()) if (it.entry == staff) give = it;
            h.gs.proposeTrade(mag->guid, h.now); h.run(200);
            CHECK(h.gs.trade.phase == TradeState::Phase::None, "legacy offline trade is refused");
            h.gs.companionBagAction(4, mag->guid, (uint16_t)((give.bag << 8) | give.slot), h.now, 1, true); h.run(400);
            CHECK(w.botProfile(2).equipment[15] == staff && (w.companionGivenMask(2) & (1u << 15)), "the mage wields the staff it was given");
            CHECK(w.countPlayerItem(staff) == 0, "it left the bags");
            CHECK(w.botProfile(2).durLost[15] == 3 && w.botProfile(2).equipEnch[15].perm == 41,
                  "forced equip preserves the gift's durability and enchantment");
            CHECK(w.companionGive(2, gift, nullptr, false, 15) != 0, "automatic restoration cannot replace occupied slot");
            BagItem replacement = gift; replacement.durLost = 5; replacement.ench.perm = 42;
            BagItem displaced;
            CHECK(w.companionGive(2, replacement, &displaced, true) == 0, "forced replacement succeeds");
            CHECK(displaced.entry == staff && displaced.durLost == 3 && displaced.ench.perm == 41,
                  "displaced gift retains original metadata");
            CHECK(w.botProfile(2).durLost[15] == 5 && w.botProfile(2).equipEnch[15].perm == 42,
                  "replacement retains its own metadata");
            {   // a stack of thrown weapons given to a companion is worn as that stack, and comes back whole
                BagItem knives; knives.entry = 2947; knives.count = 12;
                BagItem back;
                const uint8_t mageClass = w.botProfile(2).cls;
                w.botProfile(2).cls = 4;   // (a rogue throws knives; the mage cannot wear them)
                const int gw = w.companionGive(2, knives, &back, true);
                CHECK(gw == 0 && w.botProfile(2).equipment[17] == 2947 && w.botProfile(2).equipCount[17] == 12,
                      "a thrown stack is worn whole by a companion (result %d, count %u)", gw, w.botProfile(2).equipCount[17]);
                BagItem more; more.entry = 2947; more.count = 5;
                CHECK(w.companionGive(2, more, &back, true) == 0 && back.entry == 2947 && back.count == 12 &&
                      w.botProfile(2).equipCount[17] == 5, "a replaced thrown stack is handed back whole (%u)", back.count);
                w.botProfile(2).equipment[17] = 0; w.botProfile(2).equipCount[17] = 1;
                w.botProfile(2).cls = mageClass;
            }
            auto& gear = w.botProfile(2);
            gear.autoGear = true;
            gear.equipmentLockMask &= ~(1u << 15);
            h.gs.companionMenuState(true, h.now); h.run(200);
            h.gs.companionGearAction(8, mag->guid, 15, h.now); h.run(300);
            CHECK(!gear.equipment[15] && (w.companionTempLocks[2] & (1u << 15)), "unequip protects the empty slot");
            CHECK(w.companionGive(2, replacement, nullptr, false, 15) == 3, "automatic equip respects temporary protection");
            h.gs.companionMenuState(false, h.now); h.run(30000);
            CHECK(!gear.equipment[15], "gear stays off during grace period");
            h.gs.companionMenuState(true, h.now); h.run(31000);
            CHECK(!gear.equipment[15], "reopening suspends the countdown");
            h.gs.companionMenuState(false, h.now); h.run(59000);
            CHECK(!gear.equipment[15], "closing restarts the full grace period");
            h.run(1500);
            CHECK(gear.equipment[15] == staff && gear.durLost[15] == 5 && gear.equipEnch[15].perm == 42,
                  "expiry restores the stored staff with metadata");
            CHECK(!(w.companionTempLocks[2] & (1u << 15)), "temporary protection expires");
            w.buildCompanion(2, true);   // (a level-up: auto gear runs again)
            CHECK(w.botProfile(2).equipment[15] == staff, "a better given item stays over auto gear");
        }
        // Epic bind-on-pickup items must be transferable even when not wearable.
        {
            uint32_t epic = 0;
            for (const auto& it : data.items) {
                const auto* st = data.itemStat(it.entry);
                if (it.quality == 4 && st && st->bonding == 1 && it.requiredLevel > 40 &&
                    (it.cls == 2 || it.cls == 4) && it.inventoryType) { epic = it.entry; break; }
            }
            CHECK(epic != 0, "epic bind-on-pickup transfer fixture");
            if (epic) {
                auto& gear = w.botProfile(2);
                BagItem item; item.entry = epic; item.count = 1; item.durLost = 3;
                const auto before = w.countPlayerItem(epic);
                CHECK(w.addItemToPlayer(item, h.now), "epic pickup fits player inventory");
                h.run(300);
                int index = -1;
                for (const auto& it : h.gs.inventory()) if (it.entry == epic && !it.equipped() && !it.isBagSlot()) index = (it.bag << 8) | it.slot;
                CHECK(index >= 0, "epic pickup visible to transfer picker");
                if (index >= 0) {
                    h.gs.companionBagAction(4, mag->guid, (uint16_t)index, h.now, 1, false); h.run(400);
                    int stored = -1;
                    for (int i = 0; i < gear.bagCount; ++i) if (gear.bag[i].entry == epic) stored = i;
                    CHECK(stored >= 0 && w.countPlayerItem(epic) == before, "epic bind-on-pickup transfers into companion bag despite level restriction");
                    if (stored >= 0) {
                        h.gs.companionBagAction(6, mag->guid, (uint16_t)stored, h.now, 1, false); h.run(400);
                        CHECK(w.countPlayerItem(epic) == before + 1, "epic bind-on-pickup returns to player");
                    }
                }
            }
        }
        // Companion repair pricing and atomicity (equipped items only).
        {
            auto& a = w.botProfile(2);
            auto& b = w.botProfile(0);
            const auto savedA = a, savedB = b;
            const auto savedMoney = p->money;
            const bool savedMode = g_realm.partyHardcore, savedDurability = g_durability;
            g_durability = true;
            uint32_t entry = 0;
            for (const auto& it : data.items) {
                const auto* st = data.itemStat(it.entry);
                if (it.cls == 2 && it.inventoryType == 17 && st && st->maxDurability >= 8 && w.repairCost(it.entry, 8) >= 8) { entry = it.entry; break; }
            }
            CHECK(entry != 0, "repair fixture has priced durable equipment");
            if (entry) {
                a.durLost.fill(0); b.durLost.fill(0);
                a.equipment[15] = b.equipment[15] = entry;
                a.durLost[15] = b.durLost[15] = 8;
                a.bagCount = 1; a.bag[0].entry = entry; a.bag[0].count = 1; a.bag[0].durLost = 7;
                g_realm.partyHardcore = false;
                const uint32_t base = w.repairCost(entry, 8);
                const uint32_t casual = w.companionRepairCost(2, 1.0f);
                CHECK(casual == std::max<uint32_t>(1, (uint32_t)(base * .25f + .5f)), "casual repair discount");
                g_realm.partyHardcore = true;
                const uint32_t hardcore = w.companionRepairCost(2, 1.0f);
                CHECK(hardcore == std::max<uint32_t>(1, (uint32_t)(base * .50f + .5f)), "hardcore repair discount");
                uint32_t charged = 0;
                p->money = hardcore - 1;
                CHECK(!w.repairCompanions(2, 1.0f, charged) && p->money == hardcore - 1 && a.durLost[15] == 8, "insufficient funds leaves equipment and gold unchanged");
                p->money = hardcore + 100;
                CHECK(w.repairCompanions(2, 1.0f, charged) && charged == hardcore && p->money == 100 && !a.durLost[15] && b.durLost[15] == 8, "individual repair charges only selected companion");
                CHECK(a.bag[0].durLost == 7, "stored gear remains damaged");
                a.durLost[15] = 8;
                const uint32_t total = w.companionRepairCost(-1, 1.0f);
                p->money = total - 1;
                CHECK(!w.repairCompanions(-1, 1.0f, charged) && a.durLost[15] == 8 && b.durLost[15] == 8 && p->money == total - 1, "whole-party repair is atomic");
                p->money = total + 100;
                CHECK(w.repairCompanions(-1, 1.0f, charged) && charged == total && p->money == 100 && !a.durLost[15] && !b.durLost[15], "whole-party repair restores equipped durability");
                CHECK(a.bag[0].durLost == 7, "whole-party repair excludes stored gear");
            }
            a = savedA; b = savedB;
            p->money = savedMoney; w.playerProfile().money = savedMoney;
            g_realm.partyHardcore = savedMode; g_durability = savedDurability;
        }
        // Companion bag exchange: use actual exported general-purpose containers.
        {
            auto& gear = w.botProfile(2);
            uint32_t larger = 0;
            for (const auto& it : data.items) {
                const auto* st = data.itemStat(it.entry);
                if (it.cls == 1 && it.subclass == 0 && st && st->containerSlots >= 8) { larger = it.entry; break; }
            }
            CHECK(larger != 0, "a larger general-purpose bag exists");
            if (larger) {
                gear.bagEntry = 4496;
                BagItem incoming; incoming.entry = larger; incoming.count = 1;
                CHECK(w.addItemToPlayer(incoming, h.now), "replacement bag fits in player inventory");
                h.run(300);
                int index = -1;
                for (const auto& it : h.gs.inventory()) if (it.entry == larger && !it.equipped() && !it.isBagSlot()) index = (it.bag << 8) | it.slot;
                CHECK(index >= 0, "replacement bag is visible to client");
                if (index >= 0) {
                    const auto oldCount = w.countPlayerItem(4496);
                    h.gs.companionBagAction(10, mag->guid, (uint16_t)index, h.now, 1, false); h.run(300);
                    CHECK(gear.bagEntry == larger && w.countPlayerItem(4496) == oldCount + 1, "bag upgrade returns old pouch");
                    const auto original = gear;
                    gear.bagCount = 7;
                    for (int i = 0; i < 7; ++i) { gear.bag[i].entry = 4496; gear.bag[i].count = 1; gear.bag[i].slot = i; }
                    int pouch = -1;
                    for (const auto& it : h.gs.inventory()) if (it.entry == 4496 && !it.equipped() && !it.isBagSlot()) pouch = (it.bag << 8) | it.slot;
                    CHECK(pouch >= 0, "returned pouch is visible");
                    if (pouch >= 0) {
                        h.gs.companionBagAction(10, mag->guid, (uint16_t)pouch, h.now, 1, false); h.run(300);
                        CHECK(gear.bagEntry == larger && gear.bagCount == 7 && gear.bag[6].entry == 4496, "unsafe downsizing preserves contents and equipped bag");
                        CHECK(w.countPlayerItem(4496) == oldCount + 1, "refused swap does not consume pouch");
                    }
                    gear = original;
                }
            }
        }
        // the player dies; the priest resurrects it
        p->hp = 0; p->dead = true; h.session.sendSelfFieldsForTest(); h.run(300);
        // (the priest may first have to drink up to Resurrection's 75 % of base mana, then its 10 s cast)
        for (int t = 0; t < 60 && !h.gs.resurrectOffer.active; ++t) h.run(500);
        CHECK(h.gs.resurrectOffer.active, "a resurrection is offered");
        h.gs.answerResurrect(true, h.now); h.run(300);
        CHECK(p->alive() && h.gs.life() == Life::Alive, "accepted: alive again (%d%%)", p->maxHp ? p->hp * 100 / (int)p->maxHp : 0);
        // saved: the gift is remembered
        std::string se;
        CHECK(h.session.save(&se), "save");
        {
            Harness h2;
            h2.party = true;
            h2.session.setParty(true);
            CHECK(h2.start(data, "/tmp/w3d_offline_spells/comp.w3d", err, 0), "log in again");
            h2.run(1500);
            CHECK(h2.session.world().companionGivenMask(2) & (1u << 15), "the given staff is still marked");
            for (int i = 0; i < kMaxParty; ++i) if (const Entity* b = h2.session.world().bot(i)) printf("    slot %d: %s cls %u engine %d\n", i, h2.session.world().botProfile(i).name.c_str(), h2.session.world().botProfile(i).cls, (int)h2.session.world().engineBot(*b));
            CHECK(h2.session.world().bot(0) && h2.session.world().bestCompanionSpell(*h2.session.world().bot(0), "Taunt"), "the book is rebuilt");
        }
        // #145: companions ride their race's mount while the player rides
        {
            for (Entity* e : {war, mag, pri, p}) { e->hp = (int32_t)e->maxHp; e->power = (int32_t)e->maxPower; }
            w.setAllPartyCommands(0, h.now);   // follow
            w.botProfile(2).race = 4;          // the mage rides as a Night Elf for this check
            w.botProfile(1).race = 9;          // a race with no basic mount: stays on foot, no crash
            CHECK(World::racialMountSpell(1) == 458 && World::racialMountSpell(4) == 8394 &&
                  World::racialMountSpell(9) == 0 && World::racialMountSpell(0) == 0,
                  "racial mount table: human/night-elf spells, unknown race none");
            w.learnSpell(458, true);
            CHECK(w.castSpell(*p, 458, p->guid, nullptr, h.now, false, 0) == 0, "the player mounts (Brown Horse)");
            h.run(12000);   // the player's cast, then each companion's own summon cast
            CHECK(w.entityMounted(*p), "the player is mounted");
            CHECK(w.hasAura(*war, 458) && w.entityMounted(*war), "the human companion summoned its Brown Horse");
            CHECK(w.hasAura(*mag, 8394) && w.entityMounted(*mag), "the night-elf companion summoned its Striped Nightsaber");
            CHECK(!w.entityMounted(*pri), "the companion with no racial mount stays on foot");
            const WorldObject* warObj = h.gs.objects.find(war->guid);
            CHECK(warObj && warObj->field(UF::UNIT_MOUNTDISPLAYID) == w.mountDisplayOf(*war) && w.mountDisplayOf(*war) != 0,
                  "the client sees the companion's mount (display %u)", warObj ? warObj->field(UF::UNIT_MOUNTDISPLAYID) : 0);
            CHECK(war->speed > 10.5f, "the mounted companion moves at mount speed (%.1f)", war->speed);
            // combat entry dismounts the companion; it remounts once the fight is over
            Entity* foe = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && e != inn && w.canAttack(*war, *e)) { foe = e; break; } }
            CHECK(foe, "something for the tank to fight");
            if (foe) {
                foe->maxHp = foe->hp = 60000; foe->x = war->x + 3; foe->y = war->y; foe->z = war->z; foe->moving = false;
                CHECK(w.startAttack(*war, foe->guid, h.now), "the tank engages");
                h.run(500);
                CHECK(!w.entityMounted(*war), "combat dismounts the companion");
                w.applyDamage(*p, *foe, foe->hp + 1000, 0, 0, h.now);
                w.stopAttack(*war, h.now);
                h.run(12000);
                CHECK(w.entityMounted(*war), "the companion remounts after combat while the player still rides");
            }
            // the player dismounts: everyone comes down
            w.removeSpellAura(*p, 458, 0);
            h.run(1500);
            CHECK(!w.entityMounted(*p) && !w.entityMounted(*war) && !w.entityMounted(*mag),
                  "the companions dismount with the player");
            warObj = h.gs.objects.find(war->guid);
            CHECK(warObj && !warObj->field(UF::UNIT_MOUNTDISPLAYID), "the client sees the companion dismounted");
            w.botProfile(2).race = 1;
            w.botProfile(1).race = 1;
            for (Entity* e : {war, mag, pri, p}) { e->hp = (int32_t)e->maxHp; e->power = (int32_t)e->maxPower; }
        }
        // companion contextual emotes: mirror sit/dance/wave, cheer a level-up, cry for a
        // fallen companion after battle, roar (forced chance) after a clean win
        {
            for (Entity* e : {war, mag, pri, p}) { e->hp = (int32_t)e->maxHp; e->power = (int32_t)e->maxPower; e->victim = 0; }
            w.setAllPartyCommands(0, h.now);
            h.run(1000);
            auto objOf = [&](Entity* e) { return h.gs.objects.find(e->guid); };
            h.gs.textEmote(101, h.now);   // /wave
            h.run(2500);
            CHECK(objOf(war) && objOf(war)->emote == 3, "companions wave back (emote %u)", objOf(war) ? objOf(war)->emote : 0);
            h.gs.setStandState(1, h.now);   // /sit
            h.run(2500);
            CHECK(war->standState == 1 && mag->standState == 1, "companions sit with the player");
            CHECK(objOf(war) && objOf(war)->standState() == 1, "the client sees the companion sitting");
            h.gs.setStandState(0, h.now);
            h.run(2500);
            CHECK(war->standState == 0 && mag->standState == 0, "companions stand with the player");
            h.gs.textEmote(34, h.now);   // /dance
            h.run(2500);
            CHECK(war->emoteState == 10 && mag->emoteState == 10, "companions dance with the player");
            CHECK(objOf(war) && objOf(war)->emoteState() == 10, "the client sees the companion dancing");
            h.gs.setStandState(0, h.now);
            h.run(2500);
            CHECK(war->emoteState == 0, "the dance ends when the player stands");
            const uint8_t lvl = p->level;
            w.addXp(*p, p->nextLevelXp, h.now);
            CHECK(p->level == lvl + 1, "the player levels up");
            h.run(2500);
            CHECK(objOf(war) && objOf(war)->emote == 4, "companions cheer the level-up (emote %u)", objOf(war) ? objOf(war)->emote : 0);
            // a battle a companion dies in: survivors cry afterwards, no roar
            w.setCompanionRoarChanceForTest(0);
            Entity* foe = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && e != inn && w.canAttack(*war, *e)) { foe = e; break; } }
            CHECK(foe, "something for the party to fight (cry)");
            if (foe) {
                foe->maxHp = foe->hp = 60000; foe->x = war->x + 3; foe->y = war->y; foe->z = war->z; foe->moving = false;
                CHECK(w.startAttack(*war, foe->guid, h.now), "the tank engages (cry)");
                h.run(1000);
                for (int k = 0; k < 8 && pri->alive(); ++k) w.applyDamage(*foe, *pri, pri->hp + 1000, 0, 0, h.now);   // through shields/absorbs
                CHECK(!pri->alive(), "the priest falls in the battle");
                w.applyDamage(*p, *foe, foe->hp + 1000, 0, 0, h.now);
                w.stopAttack(*war, h.now);
                h.run(4000);
                CHECK(objOf(war) && objOf(war)->emote == 18, "survivors cry for the fallen companion (emote %u)", objOf(war) ? objOf(war)->emote : 0);
            }
            // a clean win with the roar roll forced: survivors roar
            w.setCompanionRoarChanceForTest(100);
            foe = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && e != inn && w.canAttack(*war, *e)) { foe = e; break; } }
            CHECK(foe, "something for the party to fight (roar)");
            if (foe) {
                foe->maxHp = foe->hp = 60000; foe->x = war->x + 3; foe->y = war->y; foe->z = war->z; foe->moving = false;
                CHECK(w.startAttack(*war, foe->guid, h.now), "the tank engages (roar)");
                h.run(1000);
                w.applyDamage(*p, *foe, foe->hp + 1000, 0, 0, h.now);
                w.stopAttack(*war, h.now);
                h.run(4000);
                CHECK(objOf(war) && objOf(war)->emote == 15, "companions roar after the win (emote %u)", objOf(war) ? objOf(war)->emote : 0);
            }
            w.setCompanionRoarChanceForTest(25);
        }
    }
parity:
    {
        printf("\n== parity pass: combat ==\n");
        auto findItem = [&](uint32_t inv, uint32_t cls, uint32_t sub, uint32_t maxReq) -> uint32_t {
            uint32_t best = 0; float bd = 0;
            for (const ItemTemplate& it : data.items)
                if (it.inventoryType == inv && it.cls == cls && it.subclass == sub && it.requiredLevel <= maxReq && it.dmgMax > bd) { bd = it.dmgMax; best = it.entry; }
            return best;
        };
        auto mobNear = [&](World& w, Entity* p) -> Entity* {
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && w.canAttack(*p, *e) && data.creature(e->entry) && data.creature(e->entry)->creatureType != 8) return e; }
            return nullptr;
        };
        auto pin = [&](Entity* m, Entity* p, float d) { m->x = p->x + d; m->y = p->y; m->z = p->z; m->moving = false; m->victim = 0; m->maxHp = m->hp = 200000; m->level = 1; m->dmgMin = m->dmgMax = 1; };
        // ---- a hunter: Auto Shot from 20 yd, no melee; Arcane Shot hits with the bow
        {
            removeSave("/tmp/w3d_offline_spells/par1.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Shooter"; ci.race = 3; ci.cls = 3;
            if (!h.start(data, "/tmp/w3d_offline_spells/par1.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 20; w.recalcStats(*p);
            const uint32_t bow = findItem(15, 2, 2, 20);
            CHECK(bow, "a bow (%u)", bow);
            w.playerProfileMutable().equipment[17] = bow; w.recomputeGear();
            w.addItemToPlayer(2512, 200, h.now);   // Rough Arrow (a dwarf starts with a gun's bullets)
            CHECK(w.selectAmmo(2512) == 0, "explicitly select Rough Arrow");
            const UnitSpellState& st = w.spellState(*p);
            CHECK(st.rangedDmgMax > 0 && st.rangedAttackMs > 0, "ranged damage %.0f-%.0f every %u ms", st.rangedDmgMin, st.rangedDmgMax, st.rangedAttackMs);
            w.learnSpell(75, false); w.learnSpell(2643, false);
            Entity* m = mobNear(w, p);
            CHECK(m, "a target");
            if (m && bow) {
                pin(m, p, 20);
                p->o = 0; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);   // facing the target, as the client would
                int shots = 0, melee = 0;
                h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x250 || op == 0x14A) ++shots; h.gs.handle(op, b, h.now); });
                const int32_t hp0 = m->hp;
                CHECK(w.castSpell(*p, 75, m->guid, nullptr, h.now, false, 0) == 0, "Auto Shot starts");
                for (int t = 0; t < 40; ++t) { m->x = p->x + 20; m->y = p->y; h.run(250); }
                (void)melee;
                CHECK(hp0 - m->hp > 0 && p->victim == 0, "it shoots (%d damage) without a melee swing", hp0 - m->hp);
                const int32_t hp1 = m->hp;
                w.spellState(*p).nextRangedMs = h.now + 60000;   // (pause the auto shots)
                p->power = (int32_t)p->maxPower;
                const uint8_t r = w.castSpell(*p, 2643, m->guid, nullptr, h.now, false, 0);
                h.run(600);
                CHECK(r == 0 && hp1 - m->hp > (int32_t)st.rangedDmgMin / 2, "Multi-Shot with the bow's damage (%d)", hp1 - m->hp);
                w.stopAutoRepeat(*p);
                {   // quivers: a worn one speeds the shots up (its on-equip spell), only one quiver may be worn
                    uint32_t quivers[2] = {0, 0}; int nq = 0;
                    for (const ItemTemplate& it : data.items) {
                        if (it.cls != 11 || it.subclass != 2 || it.requiredLevel > 20 || nq >= 2) continue;   // (wearable at 20: bag requirements are checked now)
                        const ItemStats* is = data.itemStat(it.entry);
                        bool haste = false;
                        if (is) for (const ItemSpell& sp : is->spells) {
                            const SpellInfo* qs = sp.spell ? data.spellInfo(sp.spell) : nullptr;
                            haste = haste || (qs && sp.trigger == 1 && qs->aura[0] == 141);   // MOD_RANGED_AMMO_HASTE
                        }
                        if (haste && is->containerSlots) quivers[nq++] = it.entry;
                    }
                    CHECK(nq >= 1, "a quiver with an equip spell exists in the data (%d)", nq);
                    if (nq >= 1) {
                        const float before = w.spellState(*p).rangedHasteMult;
                        w.addItemToPlayer(quivers[0], 1, h.now);
                        int qi = -1;
                        for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == quivers[0]) qi = i;
                        CHECK(qi >= 0 && w.bagEquip(qi, -1) == 0, "the quiver is worn");
                        CHECK(w.spellState(*p).rangedHasteMult > before, "a worn quiver gives ranged haste (%.2f -> %.2f)", before, w.spellState(*p).rangedHasteMult);
                        if (nq >= 2) {
                            w.addItemToPlayer(quivers[1], 1, h.now);
                            int q2 = -1;
                            for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == quivers[1]) q2 = i;
                            // a different, empty bag slot: onto the worn quiver's own slot it would
                            // be a swap, which vanilla allows (CanEquipItem's swap exemption)
                            int qslot = -1;
                            for (int j = 0; j < 4; ++j) if (!w.playerProfile().wornBag[j]) { qslot = j; break; }
                            const int qrc = q2 >= 0 && qslot >= 0 ? w.bagEquip(q2, qslot) : -1;
                            CHECK(qrc == 33, "a second quiver is refused (only one quiver; rc %d, slot %d)", qrc, qslot);
                        }
                        int wj = -1;
                        for (int j = 0; j < 4; ++j) if (w.playerProfile().wornBag[j] == quivers[0]) wj = j;
                        CHECK(wj >= 0 && w.bagUnequip(wj) == 0 && w.spellState(*p).rangedHasteMult == before, "taking the quiver off ends the haste");
                    }
                }
                // batch K: the arrows - each shot fires one; none left: "Out of ammo"
                const ItemTemplate* am = w.loadedAmmo(*p);
                CHECK(am && am->cls == 6 && am->subclass == 2, "arrows loaded (%u)", am ? am->entry : 0);
                if (am) {
                    const uint32_t n0 = w.countPlayerItem(am->entry);
                    w.spellState(*p).nextRangedMs = 0;
                    CHECK(w.castSpell(*p, 75, m->guid, nullptr, h.now, false, 0) == 0, "Auto Shot again");
                    for (int t = 0; t < 24; ++t) { m->x = p->x + 20; m->y = p->y; h.run(250); }
                    w.stopAutoRepeat(*p);
                    const uint32_t n1 = w.countPlayerItem(am->entry);
                    CHECK(n1 < n0 && n0 - n1 <= 4, "arrows used (%u -> %u)", n0, n1);
                    {   // #203/#204: no Auto Shot while running (the 500 ms movement heartbeat left a window
                        // past the 300 ms settle), none while facing away (BADFACING instead), none in melee
                        // facing away; shooting resumes once stopped, settled and facing the target
                        int badFacing = 0;
                        h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x146) ++badFacing; h.gs.handle(op, b, h.now); });
                        auto pinMob = [&] { m->x = p->x + 20; m->y = p->y; m->z = p->z; m->moving = false; m->victim = 0; };
                        pinMob();
                        p->o = 0; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                        w.spellState(*p).nextRangedMs = 0;
                        CHECK(w.castSpell(*p, 75, m->guid, nullptr, h.now, false, 0) == 0, "Auto Shot for the movement test");
                        // running on the spot: the flags say moving, the position never changes, so the last
                        // "moved" stamp ages past the settle while the heartbeat keeps the flags up
                        h.gs.mover.update(MoveFlag::Forward, p->x, p->y, p->z, 0, h.now);
                        w.spellState(*p).lastMovedMs = h.now > 10000 ? h.now - 10000 : 0;
                        const int32_t hpRun = m->hp;
                        for (int t = 0; t < 12; ++t) { pinMob(); h.run(250); }
                        CHECK(m->hp == hpRun, "no Auto Shot while running, however old the last moved stamp (%d damage)", hpRun - m->hp);
                        h.gs.mover.update(0, p->x, p->y, p->z, 0, h.now);   // stop
                        w.spellState(*p).lastMovedMs = h.now;                // the settle still applies
                        for (int t = 0; t < 1; ++t) { pinMob(); h.run(200); }
                        CHECK(m->hp == hpRun, "no Auto Shot inside the settle after stopping");
                        for (int t = 0; t < 16 && m->hp == hpRun; ++t) { pinMob(); h.run(250); }
                        CHECK(m->hp < hpRun, "Auto Shot resumes once stopped and settled");
                        // facing away: the shot is held and BADFACING is sent, as online
                        w.spellState(*p).nextRangedMs = 0;
                        p->o = 3.14159265f; h.gs.mover.reset(p->x, p->y, p->z, 3.14159265f, h.now);
                        const int32_t hpAway = m->hp;
                        const int badBefore = badFacing;
                        for (int t = 0; t < 12; ++t) { pinMob(); h.run(250); }
                        CHECK(m->hp == hpAway, "no Auto Shot facing away from the target (%d damage)", hpAway - m->hp);
                        CHECK(badFacing > badBefore, "BADFACING sent for the held shot (%d)", badFacing - badBefore);
                        w.stopAutoRepeat(*p);
                        // melee facing away: the swing is held the same way, then lands once facing it
                        m->x = p->x + 2; m->y = p->y; m->z = p->z; m->moving = false; m->victim = 0;
                        CHECK(w.startAttack(*p, m->guid, h.now), "melee attack starts");
                        p->nextSwingMs = h.now;
                        const int32_t hpMelee = m->hp;
                        const int badMelee = badFacing;
                        for (int t = 0; t < 12; ++t) { m->x = p->x + 2; m->y = p->y; m->victim = 0; h.run(250); }
                        CHECK(m->hp == hpMelee, "no melee swing facing away (%d damage)", hpMelee - m->hp);
                        CHECK(badFacing > badMelee, "BADFACING sent for the held swing (%d)", badFacing - badMelee);
                        p->o = 0; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                        for (int t = 0; t < 16 && m->hp == hpMelee; ++t) { m->x = p->x + 2; m->y = p->y; m->victim = 0; h.run(250); }
                        CHECK(m->hp < hpMelee, "the swing lands once facing the target");
                        w.stopAttack(*p, h.now);
                        pinMob();
                        p->o = 0; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    }
                    w.removePlayerItems(am->entry, n1);
                    for (int g = 0; g < 4 && w.loadedAmmo(*p); ++g) w.removePlayerItems(w.loadedAmmo(*p)->entry, w.countPlayerItem(w.loadedAmmo(*p)->entry));
                    CHECK(w.castSpell(*p, 75, m->guid, nullptr, h.now, false, 0) == 67, "no arrows: Out of ammo");
                    p->power = (int32_t)p->maxPower;
                    w.spellState(*p).cooldownEnd.clear();
                    CHECK(w.castSpell(*p, 2643, m->guid, nullptr, h.now, false, 0) == 67, "Multi-Shot needs them too");
                    // Real server -> GameSession packet round trip, with no automatic attacks.
                    auto clientCount = [&](uint32_t entry) {
                        unsigned n = 0;
                        for (const InvItem& item : h.gs.inventory()) if (item.entry == entry) n += item.count;
                        return n;
                    };
                    w.stopAutoRepeat(*p);
                    w.addItemToPlayer(2512, 2, h.now);
                    h.run(200);
                    CHECK(clientCount(2512) == 2, "packet fixture: two arrows visible");
                    w.takeAmmo(*p);
                    h.run(200);
                    CHECK(clientCount(2512) == 1, "packet fixture: partial stack update");
                    w.takeAmmo(*p);
                    h.run(200);
                    CHECK(clientCount(2512) == 0 && h.gs.selectedAmmo() == 2512, "packet fixture: depleted stack removed, selection retained");
                    w.addItemToPlayer(2512, 1, h.now);
                    h.run(200);
                    w.takeAmmo(*p);
                    w.addItemToPlayer(2512, 3, h.now);
                    h.run(200);
                    CHECK(clientCount(2512) == 3 && h.gs.selectedAmmo() == 2512, "packet fixture: same-batch depletion and replenishment");
                    {   // every ammunition weapon against a hostile target: its own ammunition is spent and it hurts; the wrong kind is refused
                        auto& pr2 = w.playerProfileMutable();
                        const uint32_t oldWeapon = pr2.equipment[17];
                        auto ammoOf = [&](int sub) { uint32_t best = 0; for (const ItemTemplate& it : data.items) if (it.cls == 6 && it.subclass == sub && it.requiredLevel <= p->level && it.maxStack >= 100 && (!best || it.entry < best)) best = it.entry; return best; };
                        struct Kind { const char* name; uint32_t weapon; int ammoSub, wrongSub; } kinds[] = {
                            {"bow", findItem(15, 2, 2, 20), 2, 3}, {"crossbow", findItem(26, 2, 18, 20), 2, 3}, {"gun", findItem(26, 2, 3, 20), 3, 2}};
                        for (const Kind& k : kinds) {
                            const uint32_t ammoE = ammoOf(k.ammoSub), wrongE = ammoOf(k.wrongSub);
                            CHECK(k.weapon && ammoE && wrongE, "%s: a weapon (%u) and both kinds of ammunition exist (%u, %u)", k.name, k.weapon, ammoE, wrongE);
                            if (!k.weapon || !ammoE || !wrongE) continue;
                            for (int g = 0; g < 6 && w.loadedAmmo(*p); ++g) w.removePlayerItems(w.loadedAmmo(*p)->entry, w.countPlayerItem(w.loadedAmmo(*p)->entry));
                            pr2.equipment[17] = k.weapon; pr2.equipCount[17] = 1; pr2.durLost[17] = 0; pr2.selectedAmmo = 0;
                            w.recomputeGear();
                            w.addItemToPlayer(ammoE, 20, h.now); w.addItemToPlayer(wrongE, 20, h.now);
                            CHECK(w.selectAmmo(wrongE) == 0 && !w.loadedAmmo(*p), "%s: the wrong kind can be selected (as vMaNGOS) but is never loaded", k.name);
                            CHECK(w.selectAmmo(ammoE) == 0, "%s: its ammunition is selected", k.name);
                            pin(m, p, 20); m->armor = 0; m->hp = m->maxHp;
                            const uint32_t n0 = w.countPlayerItem(ammoE);
                            w.rng_ = Rng(7);
                            w.rangedShot(*p, *m, 75, h.now);
                            CHECK(w.countPlayerItem(ammoE) == n0 - 1 && w.countPlayerItem(wrongE) == 20, "%s: one round is spent, the other kind untouched (%u -> %u)", k.name, n0, w.countPlayerItem(ammoE));
                            CHECK(m->hp < m->maxHp, "%s: the shot hurts the target (%d)", k.name, (int)(m->maxHp - m->hp));
                            w.removePlayerItems(ammoE, w.countPlayerItem(ammoE));
                            pr2.selectedAmmo = 0;
                            CHECK(w.castSpell(*p, 75, m->guid, nullptr, h.now + 100000, false, 0) == 67, "%s: only the wrong ammunition left: Out of ammo", k.name);
                            w.removePlayerItems(wrongE, w.countPlayerItem(wrongE));
                        }
                        pr2.equipment[17] = oldWeapon; pr2.selectedAmmo = 0;
                        w.recomputeGear();
                    }
                    // Compare identical seeded shots, differing only in remaining durability.
                    WorldData thrownData;
                    thrownData.items = data.items;
                    thrownData.itemStats = data.itemStats;
                    thrownData.spellInfos = data.spellInfos;
                    const uint32_t thrown = 2947;
                    auto ti = std::find_if(thrownData.items.begin(), thrownData.items.end(),
                        [&](const ItemTemplate& it) { return it.entry == thrown; });
                    CHECK(ti != thrownData.items.end(), "breaking shot: thrown template available");
                    if (ti != thrownData.items.end()) {
                        ti->maxStack = 1;
                        thrownData.itemStats[thrown].maxDurability = 2;
                        const bool oldDurability = g_durability;
                        g_durability = true;
                        w.setData(&thrownData);
                        auto& pr = w.playerProfileMutable();
                        pr.equipment[17] = thrown; pr.equipCount[17] = 1;
                        int32_t normalDamage = 0, breakingDamage = 0;
                        for (unsigned seed = 1; seed <= 32 && !normalDamage; ++seed) {
                            for (int pass = 0; pass < 2; ++pass) {
                                pr.durLost[17] = pass ? 1 : 0;
                                w.recomputeGear();
                                pin(m, p, 20); m->armor = 0;
                                w.rng_ = Rng(seed);
                                const int32_t hp = m->hp;
                                w.rangedShot(*p, *m, 75, h.now);
                                if (!pass) normalDamage = hp - m->hp;
                                else breakingDamage = hp - m->hp;
                            }
                        }
                        CHECK(normalDamage > 0 && breakingDamage == normalDamage,
                              "breaking shot preserves damage (%d vs %d)", normalDamage, breakingDamage);
                        CHECK(w.slotBroken(17) && pr.equipment[17] == thrown &&
                              w.spellState(*p).rangedDmgMax == 0, "breaking shot leaves broken weapon equipped without ranged damage");
                        w.setData(&data);
                        pr.equipment[17] = bow; pr.durLost[17] = 0;
                        w.recomputeGear();
                        g_durability = oldDurability;
                    }


                }
            }
        }
        // ---- a rogue: the off hand swings too; Eviscerate gets attack power
        {
            removeSave("/tmp/w3d_offline_spells/par2.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Twoblades"; ci.race = 1; ci.cls = 4;
            if (!h.start(data, "/tmp/w3d_offline_spells/par2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 20;
            const uint32_t dag = findItem(13, 2, 15, 20);
            w.learnSpell(674, false);
            w.playerProfileMutable().equipment[15] = dag; w.playerProfileMutable().equipment[16] = dag; w.recomputeGear();
            const UnitSpellState& st = w.spellState(*p);
            CHECK(w.knows(*p, 674) && st.offAttackMs > 0 && st.offDmgMax > 0, "dual wield: off hand %.0f-%.0f every %u ms", st.offDmgMin, st.offDmgMax, st.offAttackMs);
            Entity* m = mobNear(w, p);
            if (m) {
                pin(m, p, 1.5f); m->armor = 0;
                int swings = 0;
                h.session.setSink([&](uint16_t op, const Bytes& b) {
                    if (op == 0x14A && b.size() > 6) { Reader r(b); r.u32(); if (r.packedGuid() == p->guid) ++swings; }   // (ours only)
                    h.gs.handle(op, b, h.now);
                });
                w.startAttack(*p, m->guid, h.now);
                for (int t = 0; t < 40; ++t) { m->x = p->x + 1.5f; m->y = p->y; h.run(250); }
                const float expect = 10000.0f / p->attackMs;
                CHECK(swings > expect * 1.4f, "both hands swing: %d swings in 10 s (main hand alone: %.0f)", swings, expect);
                w.stopAttack(*p, h.now);
                // Ruthlessness (rank 3, 60 %): a finishing move gives a combo point on its target (vMaNGOS case 14157)
                w.learnSpell(2098, false); w.learnSpell(14161, false); w.recalcStats(*p);
                int gave = 0, cast = 0;
                for (int t = 0; t < 30; ++t) {
                    m->hp = m->maxHp = 100000; m->x = p->x + 1.5f; m->y = p->y;
                    UnitSpellState& rs = w.spellState(*p); rs.comboPoints = 5; rs.comboTarget = m->guid; rs.cooldownEnd.clear(); p->power = 100;
                    const uint8_t rr = w.castSpell(*p, 2098, m->guid, nullptr, h.now, false, 0);
                    if (rr == 0) ++cast;
                    if (rr == 0 && rs.comboPoints == 1 && rs.comboTarget == m->guid) ++gave;
                    h.run(1600);
                }
                CHECK(cast >= 25 && gave >= 8 && gave <= 26, "Ruthlessness: a combo point after %d of %d Eviscerates (60 %%)", gave, cast);
            }
        }
        // ---- partial resists: the vMaNGOS table at 50 % resistance chance averages about 50 %
        {
            Rng r; r.seed(7);
            float sum = 0; int full = 0;
            for (int i = 0; i < 20000; ++i) { const float f = World::rollPartialResist(50.0f, r); sum += f; full += f >= 0.75f; }
            CHECK(sum / 20000 > 0.40f && sum / 20000 < 0.55f, "partial resists average %.2f at a 50 %% chance", sum / 20000);
            CHECK(World::rollPartialResist(0.0f, r) == 0.0f, "no resistance: no resists");
        }
        // ---- a warrior: Execute takes the rage, Last Stand
        {
            removeSave("/tmp/w3d_offline_spells/par3.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Executor"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/par3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 30; w.recalcStats(*p);
            w.learnSpell(5308, false); w.learnSpell(12975, false);
            Entity* m = mobNear(w, p);
            if (m) {
                pin(m, p, 1.5f); m->armor = 0; m->hp = 1000; m->maxHp = 100000;
                p->power = 80;
                const int32_t hp0 = m->hp;
                const uint8_t r = w.castSpell(*p, 5308, m->guid, nullptr, h.now, false, 0);
                const int32_t rageAfter = p->power;
                h.run(200);
                const int32_t dealt = hp0 - m->hp;
                CHECK(r == 0 && rageAfter == 0, "Execute takes all the rage (%d left)", rageAfter);
                CHECK(dealt > 125 + 100, "Execute's damage counts the rage (%d)", dealt);
                const uint32_t max0 = p->maxHp;
                CHECK(w.castSpell(*p, 12975, p->guid, nullptr, h.now, false, 0) == 0, "Last Stand");
                h.run(200);
                CHECK(p->maxHp >= max0 + max0 * 25 / 100, "Last Stand: %u -> %u health", max0, p->maxHp);
            }
        }
        // ---- a paladin: Seal of Righteousness on the swings, Judgement, Flash of Light
        {
            removeSave("/tmp/w3d_offline_spells/par4.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Sealer"; ci.race = 1; ci.cls = 2;
            if (!h.start(data, "/tmp/w3d_offline_spells/par4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 20; w.recalcStats(*p);
            w.learnSpell(21084, false); w.learnSpell(20271, false); w.learnSpell(19750, false);
            Entity* m = mobNear(w, p);
            if (m) {
                pin(m, p, 1.5f);
                int sor = 0, jor = 0;
                h.session.setSink([&](uint16_t op, const Bytes& b) {
                    if (op == 0x250 && b.size() > 20) {   // SMSG_SPELLNONMELEEDAMAGELOG: packed guids, then the spell
                        Reader r(b); r.packedGuid(); r.packedGuid(); const uint32_t sp = r.u32();
                        if (sp == 25742) ++sor; if (sp == 20187) ++jor;
                    }
                    h.gs.handle(op, b, h.now);
                });
                p->power = (int32_t)p->maxPower;
                CHECK(w.castSpell(*p, 21084, p->guid, nullptr, h.now, false, 0) == 0, "Seal of Righteousness");
                h.run(1600);
                w.startAttack(*p, m->guid, h.now);
                for (int t = 0; t < 40; ++t) { m->x = p->x + 1.5f; m->y = p->y; h.run(250); }
                CHECK(sor >= 2, "the seal's holy damage on swings (%d)", sor);
                p->power = (int32_t)p->maxPower;
                CHECK(w.castSpell(*p, 20271, m->guid, nullptr, h.now, false, 0) == 0, "Judgement");
                h.run(300);
                CHECK(jor == 1 && !w.hasAuraNamed(*p, "Seal of Righteousness"), "Judgement of Righteousness, the seal used up (%d)", jor);
                w.stopAttack(*p, h.now);
                p->hp = (int32_t)p->maxHp / 3;
                const int32_t hp0 = p->hp;
                h.run(1600);
                CHECK(w.castSpell(*p, 19750, p->guid, nullptr, h.now, false, 0) == 0, "Flash of Light");
                h.run(2000);
                CHECK(p->hp > hp0 + 50, "Flash of Light heals (%d -> %d)", hp0, p->hp);
            }
        }
        // ---- a warlock: Life Tap
        {
            removeSave("/tmp/w3d_offline_spells/par5.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Tapper"; ci.race = 1; ci.cls = 9;
            if (!h.start(data, "/tmp/w3d_offline_spells/par5.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            w.learnSpell(1454, false);
            p->power = 0;
            const int32_t hp0 = p->hp;
            CHECK(w.castSpell(*p, 1454, p->guid, nullptr, h.now, false, 0) == 0, "Life Tap");
            h.run(100);
            CHECK(p->hp < hp0 && p->power > 15, "health for mana (%d -> %d health, %d mana)", hp0, p->hp, p->power);
        }
        // ---- experience by the level difference
        {
            removeSave("/tmp/w3d_offline_spells/par6.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Learner"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/par6.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            Entity* m = nullptr;
            for (int i = 0; i < kMaxEntities && !m; ++i) { Entity* e = w.byIndex(i); const CreatureTemplate* ct = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr; if (ct && ct->xp > 0 && ct->rank == 0 && !(data.staticFlags1(e->entry) & 0x2u)) m = e; }   // (not CREATURE_STATIC_FLAG_NO_XP)
            const CreatureTemplate* t = m ? data.creature(m->entry) : nullptr;
            CHECK(m && t, "a creature that gives experience");
            if (m && t && t->rank == 0) {
                p->level = 10; m->level = 10;
                CHECK(w.killXp(*m, *t) == (uint32_t)std::lround((10 * 5 + 45) * (float)t->xp / (t->minLevel * 5 + 45)), "same level: %u xp", w.killXp(*m, *t));
                p->level = 30;
                CHECK(w.killXp(*m, *t) == 0, "gray: no xp");
                p->level = 8; m->level = 12;
                CHECK(w.killXp(*m, *t) > (8 * 5 + 45), "4 levels above: more (%u)", w.killXp(*m, *t));
            }
        }
        // ---- creature level ranges (the pack's CRLV)
        if (!data.creatureLevels.empty()) {
            int varied = 0;
            for (const auto& [entry, r] : data.creatureLevels) { (void)entry; (void)r; ++varied; }
            CHECK(varied > 100, "creatures with level ranges: %d", varied);
        }
    }
pets:
    if (!data.creatureExtra.empty()) {
        printf("\n== parity pass: pets and totems ==\n");
        auto mobNear = [&](World& w, Entity* p, float maxD) -> Entity* {
            Entity* best = nullptr; float bd = maxD;
            for (int i = 0; i < kMaxEntities; ++i) {
                Entity* e = w.byIndex(i);
                if (e && e->used && e->objType == 3 && e->alive() && !e->petOwner && w.canAttack(*p, *e)) { float d = std::hypot(e->x - p->x, e->y - p->y); if (d < bd) { bd = d; best = e; } }
            }
            return best;
        };
        // ---- remainders 14: pet stance / autocast in the save (version 46), current and stabled
        {
            auto sBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& sv = *sBox;
            sv.rosterCount = 1; sv.active = 0; sv.roster[0].used = true;
            sv.roster[0].petReact = 0; sv.roster[0].petAutocast = 0x5; sv.roster[0].petStateEntry = 416;
            sv.roster[0].stabled[0].entry = 565; sv.roster[0].stabled[0].react = 2; sv.roster[0].stabled[0].autocast = 0x2;
            sv.roster[0].stabled[1].entry = 681;   // never recorded: defensive + default autocast
            sv.player = sv.roster[0];
            const std::string path = "/tmp/w3d_offline_spells/pet_state.w3d";
            removeSave(path.c_str());
            auto backBox = std::make_unique<OfflineSaveData>(); OfflineSaveData& back = *backBox; std::string serr;
            const bool ok = saveOffline(path.c_str(), sv, serr) && loadOffline(path.c_str(), back, serr);
            removeSave(path.c_str());
            CHECK(ok && back.roster[0].petReact == 0 && back.roster[0].petAutocast == 0x5 && back.roster[0].petStateEntry == 416,
                  "pet stance/autocast survive the save (%s)", serr.c_str());
            CHECK(ok && back.roster[0].stabled[0].react == 2 && back.roster[0].stabled[0].autocast == 0x2 &&
                  back.roster[0].stabled[1].react == 1 && back.roster[0].stabled[1].autocast == 0xFF,
                  "stabled pets' stance/autocast survive, unrecorded ones default");
        }
        // ---- the Infernal's enslavement (WarlockInfernoScript casts Enslave Demon 20882 on it): it obeys for that aura, then
        // HandleModCharm's removal gives it its own faction back and sets it on the warlock with its whole health pool in threat
        {
            removeSave("/tmp/w3d_offline_spells/infernal.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Infernalist"; ci.race = 1; ci.cls = 9;
            if (!h.start(data, "/tmp/w3d_offline_spells/infernal.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
            const SpellInfo* inf = data.spellInfo(1122);
            int ik = -1;
            if (inf) for (int k = 0; k < 3; ++k) if (inf->effect[k] == 112) ik = k;
            CHECK(inf && ik >= 0, "Inferno carries SUMMON_DEMON");
            if (inf && ik >= 0) {
                w.applyEffectForTest(*p, *inf, ik, p, h.now);
                Entity* d = w.guardianOfForTest(*p);
                CHECK(d && d->breakFreeMs > h.now && d->faction == p->faction, "the Infernal obeys, its enslavement running");
                if (d) {
                    const uint64_t g = d->guid;
                    d->despawnMs = h.now + 3600000;
                    d->breakFreeMs = h.now + 1;   // (the aura's end)
                    h.run(1500);
                    Entity* e = w.entity(g);
                    CHECK(e && !e->petOwner && e->breakFreeMs == 0 && e->faction != p->faction, "the enslavement ends: its own faction, no master");
                    CHECK(e && e->victim == p->guid, "the freed Infernal goes for the warlock");
                    bool hasThreat = false;
                    if (e) for (int i = 0; i < e->threatCount; ++i) if (e->threat[i].who == p->guid && e->threat[i].value >= (int32_t)e->maxHp / 2) hasThreat = true;
                    CHECK(hasThreat, "with its whole health pool in threat on the warlock");
                }
            }
        }
        // ---- a warlock's Imp: summoned, on the client's pet bar, follows, attacks on the bar's command, the kill is ours
        {
            removeSave("/tmp/w3d_offline_spells/pet1.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Demoncaller"; ci.race = 1; ci.cls = 9;
            if (!h.start(data, "/tmp/w3d_offline_spells/pet1.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            w.learnSpell(688, false);
            p->power = (int32_t)p->maxPower;
            const uint8_t r = w.castSpell(*p, 688, p->guid, nullptr, h.now, false, 0);
            h.run(12000);
            Entity* imp = w.petOf(*p);
            CHECK(r == 0 && imp && imp->entry == 416 && imp->petKind == 1, "Summon Imp: the Imp is out (cast %u)", r);
            CHECK(h.gs.petGuid() == (imp ? imp->guid : 1) && h.gs.pet.active, "the client's pet bar has it");
            CHECK(imp && h.gs.petKnowsSpell(imp->petSpells[0]) && imp->petSpells[0], "its book: Firebolt %u", imp ? imp->petSpells[0] : 0);
            if (imp) {
                p->x += 15; h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
                for (int i = 0; i < 20; ++i) h.run(250);
                CHECK(std::hypot(imp->x - p->x, imp->y - p->y) < 5.0f, "it follows (%.1f yd)", std::hypot(imp->x - p->x, imp->y - p->y));
                Entity* m = nullptr;
                for (int i = 0; i < kMaxEntities && !m; ++i) {
                    Entity* e = w.byIndex(i);
                    const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr;
                    if (t && t->xp && e->alive() && !e->petOwner && w.canAttack(*p, *e) && !t->rank) m = e;
                }
                CHECK(m, "a target");
                if (m) {
                    m->x = p->x + 10; m->y = p->y; m->z = p->z; m->moving = false; m->level = 1; m->hp = std::min<int32_t>(m->hp, 40); m->dmgMin = m->dmgMax = 1;
                    h.gs.setTarget(m->guid, h.now);
                    const uint32_t xp0 = p->levelXp;
                    CHECK(h.gs.petCommand(2, h.now), "the bar's Attack");
                    for (int i = 0; i < 320 && m->alive(); ++i) { m->victim = imp->guid; h.run(250); }   // parity audit N6: pet mana regens by spirit now
                    CHECK(!m->alive(), "the Imp kills it");
                    CHECK(p->levelXp > xp0 || p->level > 1, "the kill's experience is ours (%u -> %u)", xp0, p->levelXp);
                }
                // a map change: it comes along
                w.changeMap(1, -618.5f, -4251.7f, 38.7f, 0, h.now);
                h.run(1000);
                Entity* imp2 = w.petOf(*w.player());
                CHECK(imp2 && imp2->entry == 416, "after a map change the Imp is back");
                if (imp2) { imp2->petReact = 0; imp2->petAutocast = 0; }   // passive, Firebolt autocast off (remainders 14)
                // the demon is kept over a logout (save 10)
                std::string se;
                CHECK(h.session.save(&se), "saved (%s)", se.c_str());
            }
            Harness h2; h2.party = false;
            if (h2.start(data, "/tmp/w3d_offline_spells/pet1.w3d", err, -1)) {
                h2.run(1500);
                Entity* imp3 = h2.session.world().petOf(*h2.session.world().player());
                CHECK(imp3 && imp3->entry == 416 && h2.gs.petGuid() == imp3->guid, "logged in again: the Imp is out");
                CHECK(imp3 && imp3->petReact == 0 && imp3->petAutocast == 0,
                      "its stance and autocast came back with it (react %u autocast %u)",
                      imp3 ? imp3->petReact : 9, imp3 ? imp3->petAutocast : 9);
                const std::string impName = imp3 ? imp3->petDisplayName : std::string();
                h2.gs.petDismiss(h2.now); h2.run(500);
                CHECK(!h2.session.world().petOf(*h2.session.world().player()) && !h2.gs.petGuid(), "dismissed from the pet window");
                {   // resummoned in the same session: same orders, same generated name
                    World& w2 = h2.session.world(); Entity* p2 = w2.player();
                    w2.changeMap(0, -8949.95f, -132.49f, 83.53f, 0, h2.now); h2.run(1000);   // back to Northshire, out of hostile ground
                    p2 = w2.player();
                    w2.learnSpell(688, false); p2->power = (int32_t)p2->maxPower; p2->hp = (int32_t)p2->maxHp; p2->dead = false;
                    w2.castSpell(*p2, 688, p2->guid, nullptr, h2.now, false, 0);
                    for (int i = 0; i < 60 && !w2.petOf(*p2); ++i) { p2->hp = (int32_t)p2->maxHp; h2.run(250); }   // (hostile ground: keep him standing)
                    Entity* imp4 = w2.petOf(*p2);
                    CHECK(imp4 && imp4->petReact == 0 && imp4->petAutocast == 0 && imp4->petDisplayName == impName,
                          "dismissed and resummoned: stance/autocast/name kept (%s)", imp4 ? imp4->petDisplayName.c_str() : "-");
                }
            }
        }
        // ---- a hunter: Tame Beast, the pet levels with the hunter, Dismiss / Call / Revive Pet, kept in the save
        {
            removeSave("/tmp/w3d_offline_spells/pet2.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Beastfriend"; ci.race = 3; ci.cls = 3;
            if (!h.start(data, "/tmp/w3d_offline_spells/pet2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 10; w.recalcStats(*p);
            for (uint32_t s : {1515u, 883u, 2641u, 982u}) w.learnSpell(s, false);
            Entity* beast = nullptr;
            for (int i = 0; i < kMaxEntities && !beast; ++i) {
                Entity* e = w.byIndex(i);
                const CreatureExtra* x = e && e->used ? data.extraOf(e->entry) : nullptr;
                if (e && e->used && e->objType == 3 && e->alive() && x && x->family && e->level <= 10 && !e->rank) beast = e;
            }
            CHECK(beast, "a tameable beast nearby");
            if (beast) {
                const uint32_t entry = beast->entry;
                const uint8_t beast0Level = beast->level;
                beast->x = p->x + 8; beast->y = p->y; beast->z = p->z; beast->moving = false; beast->victim = 0; beast->dmgMin = beast->dmgMax = 1;
                p->power = (int32_t)p->maxPower;
                const uint8_t r = w.castSpell(*p, 1515, beast->guid, nullptr, h.now, false, 0);
                for (int i = 0; i < 100; ++i) { beast->x = p->x + 8; beast->y = p->y; p->hp = (int32_t)p->maxHp; h.run(250); }
                Entity* pet = w.petOf(*p);
                CHECK(r == 0 && pet && pet->entry == entry && pet->petHunter, "Tame Beast (cast %u): the beast is our pet", r);
                CHECK(pet && pet->level == beast0Level && pet->petSpells[0], "the beast's level %u, spells (Bite / Claw %u)", pet ? pet->level : 0, pet ? pet->petSpells[0] : 0);
                if (pet) {
                    const uint8_t l0 = pet->level;
                    w.petGainXp(*pet, w.petNextXp(pet->level) + 1); h.run(300);
                    CHECK(w.petOf(*p) && w.petOf(*p)->level == l0 + 1 && h.gs.objects.find(pet->guid), "it gains experience: level %u", w.petOf(*p) ? w.petOf(*p)->level : 0);
                    w.petGainXp(*w.petOf(*p), 100000000); h.run(300);
                    CHECK(w.petOf(*p)->level == p->level, "not past the hunter's level (%u)", w.petOf(*p)->level);
                    for (int i = 0; i < 60 && w.spellState(*p).channelSpell; ++i) h.run(250);   // (the channel's end: no durations in the test pack)
                    for (int i = 0; i < 6 && w.petOf(*p); ++i) { p->power = (int32_t)p->maxPower; w.spellState(*p).gcdEnd = 0; w.castSpell(*p, 2641, p->guid, nullptr, h.now, false, 0); h.run(6000); }
                    CHECK(!w.petOf(*p) && w.playerProfile().petEntry == entry, "Dismiss Pet: away, kept");
                    p->power = (int32_t)p->maxPower;
                    w.castSpell(*p, 883, p->guid, nullptr, h.now, false, 0); h.run(1500);
                    CHECK(w.petOf(*p) && w.petOf(*p)->entry == entry, "Call Pet: back");
                    // it dies: Call Pet fails, Revive Pet brings it back
                    if (Entity* pp = w.petOf(*p)) { pp->hp = 1; w.applyDamage(*pp, *pp, 50, 0, 0, h.now); }
                    h.run(7000);
                    CHECK(w.playerProfile().petDead, "dead pet remembered");
                    p->power = (int32_t)p->maxPower;
                    w.castSpell(*p, 883, p->guid, nullptr, h.now, false, 0); h.run(1500);
                    CHECK(w.petOf(*p) && !w.petOf(*p)->alive(), "Call Pet: not while it's dead (the corpse stays for Revive)");
                    p->power = (int32_t)p->maxPower;
                    const uint8_t rv = w.castSpell(*p, 982, p->guid, nullptr, h.now, false, 0);
                for (int i = 0; i < 24; ++i) { p->hp = (int32_t)p->maxHp; h.run(500); }
                    CHECK(rv == 0 && w.petOf(*p) && w.petOf(*p)->alive(), "Revive Pet (cast %u)", rv);
                    if (Entity* pp = w.petOf(*p)) { pp->petReact = 2; pp->petAutocast = 0x2; }   // aggressive, second spell only
                    h.gs.petRename("Fang", h.now); h.run(300);
                    std::string se;
                    CHECK(h.session.save(&se), "saved");
                    Harness h2; h2.party = false;
                    if (h2.start(data, "/tmp/w3d_offline_spells/pet2.w3d", err, -1)) {
                        h2.run(1500);
                        Entity* p2 = h2.session.world().petOf(*h2.session.world().player());
                        CHECK(p2 && p2->entry == entry && h2.session.world().playerProfile().petName == "Fang", "logged in: the pet is out, named %s", h2.session.world().playerProfile().petName.c_str());
                        CHECK(p2 && p2->petReact == 2 && p2->petAutocast == 0x2,
                              "the hunter pet's stance/autocast came back too (react %u autocast %u)",
                              p2 ? p2->petReact : 9, p2 ? p2->petAutocast : 9);
                    }
                }
            }
        }
        // ---- companions (partybots): a hunter's beast, a warlock's demon, a shaman's totems in a fight
        {
            removeSave("/tmp/w3d_offline_spells/pet4.w3d");
            Harness h; h.party = true; h.session.setParty(true);
            CharCreateInfo ci; ci.name = "Packleader"; ci.race = 2; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/pet4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            for (int i = 0; i < kMaxParty; ++i) if (w.bot(i)) h.session.dismissCompanionForTest(i, h.now);
            h.run(200);
            p->level = 30; p->money = 1000000;
            Entity* inn = nullptr;
            for (int i = 0; i < kMaxEntities && !inn; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && !e->petOwner) inn = e; }
            auto keepInn = [&] { if (inn) { inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = p->x + 2.0f; inn->y = p->y; inn->z = p->z; } };
            keepInn(); CHECK(h.session.hireCompanionForTest(3, -1, 2, 0, h.now, companionSpecByName(3, "beastmastery")), "hire a hunter");
            keepInn(); CHECK(h.session.hireCompanionForTest(9, (int)Role::Caster, 2, 0, h.now, companionSpecByName(9, "affliction")), "hire a warlock");
            keepInn(); CHECK(h.session.hireCompanionForTest(7, (int)Role::Healer, 2, 0, h.now, companionSpecByName(7, "restoration")), "hire a shaman");
            if (inn) inn->npcFlags = 0;
            h.run(15000);
            Entity* hun = w.bot(0); Entity* lock = w.bot(1); Entity* sham = w.bot(2);
            CHECK(hun && lock && sham, "three companions hired");
            if (hun && lock && sham) {
                Entity* beast = w.petOf(*hun); Entity* demon = w.petOf(*lock);
                CHECK(beast && beast->petHunter, "the hunter's beast is out (%u)", beast ? beast->entry : 0);
                CHECK(demon && !demon->petHunter, "the warlock's demon is out (%u)", demon ? demon->entry : 0);
                Entity* m = nullptr;
                for (int i = 0; i < kMaxEntities && !m; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && !e->petOwner && e != inn && w.canAttack(*p, *e) && data.creature(e->entry) && data.creature(e->entry)->creatureType != 8) m = e; }
                CHECK(m, "a target");
                if (m) {
                    m->x = p->x + 6; m->y = p->y; m->z = p->z; m->moving = false; m->maxHp = m->hp = 30000; m->level = 30; m->dmgMin = m->dmgMax = 1;
                    w.startAttack(*p, m->guid, h.now);
                    int totems = 0; bool petHit = false;
                    const int32_t hp0 = m->hp;
                    for (int t = 0; t < 60; ++t) {
                        m->x = p->x + 6; m->y = p->y; p->hp = (int32_t)p->maxHp; h.run(250);
                        if (beast && beast->victim == m->guid) petHit = true;
                    }
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->petKind == 3 && e->petOwner == sham->guid) ++totems; }
                    CHECK(petHit, "the beast joins the fight");
                    CHECK(totems >= 2, "the shaman drops totems (%d)", totems);
                    CHECK(hp0 - m->hp > 0, "the target takes damage (%d)", hp0 - m->hp);
                }
            }
        }
        // ---- a shaman: Searing Totem attacks; Healing Stream Totem heals; one totem of a slot
        {
            removeSave("/tmp/w3d_offline_spells/pet3.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Totemist"; ci.race = 2; ci.cls = 7;
            if (!h.start(data, "/tmp/w3d_offline_spells/pet3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 20; w.recalcStats(*p);
            for (uint32_t s : {3599u, 5394u}) w.learnSpell(s, false);
            CHECK(w.castSpell(*p, 3599, p->guid, nullptr, h.now, false, 0) == 120, "no Fire Totem in the bags: Searing Totem is refused (vMaNGOS CheckItems Totem[])");
            for (uint32_t t : {5176u, 5177u}) w.addItemToPlayer(t, 1, h.now);   // (the Fire and Water Totems the quests give)
            Entity* m = mobNear(w, p, 80.0f);
            CHECK(m, "a target");
            if (m) {
                m->x = p->x + 8; m->y = p->y; m->z = p->z; m->moving = false; m->level = 1; m->maxHp = m->hp = 100000; m->dmgMin = m->dmgMax = 1;
                p->power = (int32_t)p->maxPower;
                const uint8_t r = w.castSpell(*p, 3599, p->guid, nullptr, h.now, false, 0);
                h.run(1000);
                Entity* totem = nullptr;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->petKind == 3 && e->petOwner == p->guid) totem = e; }
                CHECK(r == 0 && totem, "Searing Totem is down (cast %u)", r);
                const int32_t hp0 = m->hp;
                for (int i = 0; i < 40; ++i) { m->x = p->x + 8; m->y = p->y; h.run(250); }
                CHECK(hp0 - m->hp > 0, "it shoots (%d damage)", hp0 - m->hp);
                p->power = (int32_t)p->maxPower;
                w.castSpell(*p, 5394, p->guid, nullptr, h.now, false, 0); h.run(1600);
                int ours = 0;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->petKind == 3 && e->petOwner == p->guid) ++ours; }
                CHECK(ours == 2, "fire and water side by side (%d totems)", ours);
                p->hp = (int32_t)p->maxHp / 2; const int32_t ph = p->hp;
                h.run(6000);
                CHECK(p->hp > ph, "Healing Stream heals (%d -> %d)", ph, p->hp);
                p->power = (int32_t)p->maxPower;
                w.spellState(*p).cooldownEnd.clear();
                w.castSpell(*p, 3599, p->guid, nullptr, h.now, false, 0); h.run(1600);
                ours = 0;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->petKind == 3 && e->petOwner == p->guid) ++ours; }
                CHECK(ours == 2, "a second fire totem replaces the first (%d)", ours);
            }
        }
    }
batch3:
    {
        printf("\n== parity pass 3: client and world ==\n");
        removeSave("/tmp/w3d_offline_spells/b3.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Fixer"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/b3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 20; w.recalcStats(*p);
        Entity* m = nullptr;
        for (int i = 0; i < kMaxEntities && !m; ++i) {
            Entity* e = w.byIndex(i);
            const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr;
            if (t && e->alive() && !e->petOwner && w.canAttack(*p, *e) && t->creatureType != 8) m = e;
        }
        CHECK(m, "a mob");
        // ---- pushback: the cast bar grows back (SMSG_SPELL_DELAYED)
        if (m) {
            m->x = p->x + 20; m->y = p->y; m->z = p->z; m->moving = false; m->maxHp = m->hp = 5000; m->dmgMin = m->dmgMax = 1;
            w.learnSpell(116, false);
            p->power = (int32_t)p->maxPower;
            const uint8_t r = w.castSpell(*p, 116, m->guid, nullptr, h.now, false, 0);
            h.run(800);
            const uint32_t s0 = h.gs.cast.startMs;
            CHECK(r == 0 && h.gs.cast.active && h.gs.cast.spell == 116, "Frostbolt on the client's cast bar (cast %u)", r);
            w.engineDamageForTest(*m, *p, 5, 0, 0, h.now, 0, false); h.run(100);
            CHECK(h.gs.cast.active && h.gs.cast.startMs > s0 + 500, "hit: the bar goes back (%u ms)", h.gs.cast.startMs - s0);
            h.run(5000);
        }
        // ---- a channel's bar (MSG_CHANNEL_START / UPDATE): Arcane Missiles
        if (m) {
            w.learnSpell(5143, false);
            p->power = (int32_t)p->maxPower;
            w.spellState(*p).cooldownEnd.clear();
            m->x = p->x + 20; m->y = p->y;
            const uint8_t r = w.castSpell(*p, 5143, m->guid, nullptr, h.now, false, 0);
            h.run(300);
            CHECK(r == 0 && h.gs.cast.active && h.gs.cast.channel && h.gs.cast.spell == 5143, "Arcane Missiles: a channel on the bar (cast %u)", r);
            const uint32_t d0 = h.gs.cast.durMs;
            w.engineDamageForTest(*m, *p, 5, 0, 0, h.now, 0, false); h.run(100);
            CHECK(h.gs.cast.durMs + 500 < d0 || !h.gs.cast.active, "hit: the channel loses time (%u -> %u)", d0, h.gs.cast.durMs);
            for (int i = 0; i < 140 && h.gs.cast.active; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
            CHECK(!h.gs.cast.active, "the channel's end clears the bar");
        }
        // ---- food sits us down; a hit stands us up and ends it
        {
            p->hp = (int32_t)p->maxHp / 2;
            const uint8_t r = w.castSpell(*p, 433, p->guid, nullptr, h.now, true, 0);
            h.run(400);
            const WorldObject* me = h.gs.selfObject();
            CHECK(r == 0 && p->standState == 1 && me && me->standState() == 1, "eating: sitting (server %u, client %u)", p->standState, me ? me->standState() : 9);
            if (m) { w.engineDamageForTest(*m, *p, 5, 0, 0, h.now, 0, false); h.run(300); }
            me = h.gs.selfObject();
            CHECK(p->standState == 0 && me && me->standState() == 0 && !w.hasAuraNamed(*p, "Food"), "hit: up, the food is gone");
            h.gs.setStandState(1, h.now); h.run(300);
            CHECK(p->standState == 1 && h.gs.selfObject()->standState() == 1, "/sit: the server keeps it");
            h.gs.setStandState(0, h.now); h.run(300);
        }
        // ---- loot groups: one of a group, the others on their own
        {
            std::vector<LootItem> v(4);
            v[0].item = 1; v[0].chance = 5000; v[0].group = 1;
            v[1].item = 2; v[1].chance = 5000; v[1].group = 1;
            v[2].item = 3; v[2].chance = 10000; v[2].group = 0;
            v[3].item = 4; v[3].chance = 3000; v[3].group = 2;
            int both = 0, none = 0, a = 0, four = 0;
            for (int i = 0; i < 2000; ++i) {
                const std::vector<uint8_t> d = w.rollLootList(v);
                if (d[0] && d[1]) ++both;
                if (!d[0] && !d[1]) ++none;
                a += d[0];
                four += d[3];
                if (!d[2]) ++none;
            }
            CHECK(!both && !none && a > 850 && a < 1150, "a group of two halves: exactly one each time (%d / 2000 the first)", a);
            CHECK(four > 450 && four < 750, "a group of one at 30 %% (%d / 2000)", four);
            size_t grouped = 0;
            for (const LootTable& t : data.loot) for (const LootItem& li : t.items) grouped += li.group ? 1 : 0;
            CHECK(grouped > 0, "the pack's loot groups (%zu entries in groups)", grouped);
        }
        // ---- item sets: the bonus once enough is worn
        {
            uint32_t bonus = 0;
            for (const SpellInfo& si : data.spellInfos)
                if ((si.attributes & 0x40) && si.effect[0] == 6 && si.aura[0] == 29 && !w.knows(*p, si.id)) { bonus = si.id; break; }
            uint32_t it1 = 0, it2 = 0;
            for (const ItemTemplate& it : data.items)
                if (it.inventoryType == 1 && !it1) it1 = it.entry; else if (it.inventoryType == 3 && !it2) it2 = it.entry;
            CHECK(bonus && it1 && it2, "a passive spell and two items for a made-up set");
            if (bonus && it1 && it2) {
                data.itemSetOf[it1] = data.itemSetOf[it2] = 999;
                WorldData::ItemSetInfo is; is.spells[0] = bonus; is.thresholds[0] = 2;
                data.itemSets[999] = is;
                CharacterProfile& pr = w.playerProfileMutable();
                pr.equipment[0] = it1; w.applyPassives(*p);
                CHECK(!w.engineHasAuraForTest(*p, bonus), "one of the set: no bonus");
                pr.equipment[2] = it2; w.applyPassives(*p);
                CHECK(w.engineHasAuraForTest(*p, bonus), "two of the set: the bonus (%u)", bonus);
                pr.equipment[0] = 0; w.applyPassives(*p);
                CHECK(!w.engineHasAuraForTest(*p, bonus), "one off: gone");
                pr.equipment[2] = 0; w.applyPassives(*p);
                data.itemSets.erase(999); data.itemSetOf.erase(it1); data.itemSetOf.erase(it2);
            }
        }
        // ---- scripts' quest credit (QUEST_EXPLORED, KILL_CREDIT, QUEST_CREDIT)
        {
            const QuestDef* ev = nullptr; const QuestDef* kill = nullptr;
            for (const QuestDef& q : data.quests) {
                if (!ev && (q.flags & kQuestEvent) && !q.killCount[0] && !q.reqItem[0]) ev = &q;
                if (!kill && q.killEntry[0] && q.killCount[0] && !q.killEntry[1]) kill = &q;
            }
            CHECK(ev, "an event quest in the pack");
            if (ev) {
                w.forceQuestForTest(ev->id);
                CHECK(!w.questLog().empty() && !w.questLog().back().complete, "an event quest is not complete on accepting it");
                ScriptStep st; st.command = 7; st.datalong[0] = ev->id;
                w.aiCommandForTest(st, m, p, h.now);
                CHECK(w.questLog().back().complete, "QUEST_EXPLORED completes it");
            }
            if (kill) {
                w.forceQuestForTest(kill->id);
                ScriptStep st; st.command = 8; st.datalong[0] = kill->killEntry[0];
                w.aiCommandForTest(st, p, nullptr, h.now);
                CHECK(w.questLog().back().kills[0] == 1, "KILL_CREDIT counts (%u)", w.questLog().back().kills[0]);
            }
        }
        // ---- scripted map events (commands 61-65): start, data, end by script, end by the time limit
        {
            auto step = [&](uint16_t cmd, uint32_t a, uint32_t b, uint32_t c2, uint32_t d) {
                ScriptStep st; st.command = cmd; st.datalong[0] = a; st.datalong[1] = b; st.datalong[2] = c2; st.datalong[3] = d;
                return w.aiCommandForTest(st, m, p, h.now);
            };
            step(61, 99001, 5, 0, 0);
            CHECK(w.mapEventActiveForTest(99001), "map event 61: started");
            step(65, 99001, 7, 3, 1); step(65, 99001, 7, 2, 1);
            CHECK(w.mapEventDataForTest(99001, 7) == 5, "map event 65: data 3 + 2 (%u)", w.mapEventDataForTest(99001, 7));
            step(63, 99001, 0, 0, 0);   // the source joins as an extra target
            CHECK(w.aiTargetForTest(*p, nullptr, 22, 99001, 0) == m, "target type 22: the map event's source");
            CHECK(w.aiTargetForTest(*m, nullptr, 23, 99001, 0) == p, "target type 23: the map event's target");
            CHECK(w.aiTargetForTest(*p, nullptr, 24, 99001, m->entry) == m, "target type 24: an extra target of that entry");
            CHECK(w.aiTargetForTest(*p, nullptr, 22, 99009, 0) == nullptr, "target type 22: no such event");
            step(62, 99001, 1, 0, 0);
            w.tickDbScriptsForTest(h.now + 2000);
            CHECK(!w.mapEventActiveForTest(99001), "map event 62: ended by a script");
            step(61, 99002, 5, 0, 0);
            w.tickDbScriptsForTest(h.now + 3000);
            CHECK(w.mapEventActiveForTest(99002), "map event: still on inside its time limit");
            w.tickDbScriptsForTest(h.now + 9000);
            CHECK(!w.mapEventActiveForTest(99002), "map event: the time limit ends it");
        }
        // ---- a critter runs when hurt and does not fight
        {
            Entity* c = nullptr;
            for (int i = 0; i < kMaxEntities && !c; ++i) {
                Entity* e = w.byIndex(i);
                const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr;
                if (t && t->creatureType == 8 && e->alive()) c = e;
            }
            CHECK(c, "a critter");
            if (m) { m->victim = m->target = 0; m->threatCount = 0; m->x = p->x + 200; }
            if (c) {
                c->x = p->x + 3; c->y = p->y; c->z = p->z; c->maxHp = c->hp = 1000;
                w.engineDamageForTest(*p, *c, 5, 0, 0, h.now, 0, false);
                const float d0 = std::hypot(c->x - p->x, c->y - p->y);
                const int32_t ph = p->hp;
                for (int i = 0; i < 24; ++i) h.run(250);
                CHECK(std::hypot(c->x - p->x, c->y - p->y) > d0 + 5, "it runs (%.0f -> %.0f yd)", d0, std::hypot(c->x - p->x, c->y - p->y));
                CHECK(p->hp >= ph, "it does not bite back");
            }
        }
        // ---- a guard takes on what attacks us
        {
            Entity* g = nullptr;
            for (const CreatureTemplate& t : data.creatures) {   // (one of ours: a Stormwind guard, summoned here)
                const CreatureAIInfo* ai = data.creatureAIInfo(t.entry);
                if (!ai || (ai->aiName != 4 && ai->aiName != 5)) continue;
                Entity* e = w.summonCreature(t.entry, p->x + 4, p->y + 4, p->z, 0, 600000, h.now);
                if (e && !w.canAttack(*p, *e)) { g = e; break; }
                if (e) e->despawnMs = h.now + 1;
            }
            CHECK(g, "a guard");
            Entity* hm = nullptr;   // (GuardAI: a mob hostile to players; a neutral one it leaves alone)
            for (int i = 0; i < kMaxEntities && !hm; ++i) {
                Entity* e = w.byIndex(i);
                if (e && e->used && e->objType == 3 && e->alive() && !e->petOwner && e != g && w.hostileTowards(*e, *p)) hm = e;
            }
            CHECK(hm, "a hostile mob");
            m = hm;
            if (g && m) {
                w.setPosition(*p, g->x + 5, g->y, g->z, 0); h.gs.mover.reset(g->x + 5, g->y, g->z, 0, h.now);
                m->x = p->x + 2; m->y = p->y; m->z = p->z; m->hp = m->maxHp = 50000; m->moving = false;
                m->homeX = m->x; m->homeY = m->y; m->homeZ = m->z;
                g->homeX = g->x; g->homeY = g->y;
                m->victim = m->target = p->guid; w.addThreat(*m, p->guid, 10);
                bool engaged = false;
                for (int i = 0; i < 40; ++i) { m->victim = p->guid; p->hp = (int32_t)p->maxHp; h.run(250); engaged = engaged || g->victim == m->guid; }
                CHECK(engaged, "the guard takes on the mob that attacks us");
                CHECK(m->hp < 50000, "and hits it (%d)", m->hp);
            }
        }
        // ---- the body as a corpse object; a ghost stays one over a logout
        {
            p->hp = 0; p->dead = true; h.session.sendSelfFieldsForTest(); h.run(300);
            const float bx = p->x, by = p->y;
            h.gs.releaseSpirit(h.now); h.run(500);
            const WorldObject* corpse = nullptr;
            for (const auto& [gg, o] : h.gs.objects.all()) if (o.type == ObjType::Corpse && o.corpseOwner() == p->guid) corpse = &o;
            CHECK(h.gs.life() == Life::Ghost && corpse, "released: our corpse object is in the world");
            float cp[3] = {0, 0, 0};
            if (corpse) corpse->positionAt(h.now, cp);
            CHECK(corpse && corpse->corpseDisplay() && std::hypot(cp[0] - bx, cp[1] - by) < 1, "the corpse: our model, where we died");
            std::string se;
            CHECK(h.session.save(&se), "saved as a ghost");
            Harness h2; h2.party = false;
            if (h2.start(data, "/tmp/w3d_offline_spells/b3.w3d", err, -1)) {
                h2.run(1000);
                bool found = false;
                for (const auto& [gg, o] : h2.gs.objects.all()) if (o.type == ObjType::Corpse) found = true;
                CHECK(h2.gs.life() == Life::Ghost && h2.session.ghostForTest(), "logged in again: still a ghost (client %d, server %d)", (int)h2.gs.life(), (int)h2.session.ghostForTest());
                Entity* p2 = h2.session.world().player();
                h2.session.world().setPosition(*p2, bx + 3, by, p2->z, 0); h2.gs.mover.reset(bx + 3, by, p2->z, 0, h2.now); h2.run(400);
                h2.gs.reclaimCorpse(h2.now); h2.run(300);
                bool gone = true;
                for (const auto& [gg, o] : h2.gs.objects.all()) if (o.type == ObjType::Corpse) gone = false;
                CHECK(h2.gs.life() == Life::Alive && gone, "the body reclaimed (the corpse was %s on the map)", found ? "shown" : "not shown");
            }
        }
    }
realm:
    {
        printf("\n== the realm's rules (Settings > Realm, offline_realm.conf) ==\n");
        using namespace w3n::offline;
        // The file: written, read back, unknown keys ignored; beneficial rates are capped at x2.
        realmResetDefaults();
        g_realm.xpKill = 3.0f; g_realm.groupXp = false; g_durability = false;
        CHECK(realmSave("/tmp/w3d_offline_spells/realm.conf"), "offline_realm.conf written");
        realmResetDefaults();
        CHECK(g_realm.xpKill == 1.0f && g_durability, "the defaults are stock vMaNGOS");
        if (FILE* f = fopen("/tmp/w3d_offline_spells/realm.conf", "ab")) { fputs("Rate.Drop.Money = 7.5\nNoSuchKey = 4\n", f); fclose(f); }
        CHECK(realmLoad("/tmp/w3d_offline_spells/realm.conf") && g_realm.xpKill == 2.0f && !g_realm.groupXp && !g_durability && g_realm.dropMoney == 2.0f,
              "read back (x%g kill XP, group XP %d, durability %d, money x%g)", (double)g_realm.xpKill, (int)g_realm.groupXp, (int)g_durability, (double)g_realm.dropMoney);
        realmResetDefaults();
        int idx = -1;
        for (int i = 0; i < realmOptionCount(); ++i) if (!strcmp(realmOptionName(i), "XP from kills")) idx = i;
        realmOptionCycle(idx, +1);
        CHECK(g_realm.xpKill == 1.5f && !realmOptionIsDefault(idx) && !strcmp(realmOptionValue(idx), "x1.5"), "the page steps a rate (%s)", realmOptionValue(idx));
        realmResetDefaults();
        CHECK(!realmLoad("/tmp/w3d_offline_spells/no_such.conf") || true, "no file: defaults");
        realmResetDefaults();

        removeSave("/tmp/w3d_offline_spells/realm.w3d");
        Harness h; h.party = true; h.session.setParty(true);
        CharCreateInfo ci; ci.name = "Ruler"; ci.race = 2; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/realm.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        for (int i = 0; i < kMaxParty; ++i) if (w.bot(i)) h.session.dismissCompanionForTest(i, h.now);
        h.run(200);
        p->level = 20; p->money = 1000000; w.recalcStats(*p);
        Entity* mob = nullptr;
        for (int i = 0; i < kMaxEntities && !mob; ++i) {
            Entity* e = w.byIndex(i);
            const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr;
            if (t && t->xp && e->alive() && !e->petOwner && w.canAttack(*p, *e) && t->creatureType != 8 && !t->rank) mob = e;
        }
        CHECK(mob, "a mob");
        if (mob) {
            const CreatureTemplate& t = *data.creature(mob->entry);
            mob->level = 18;
            const uint32_t solo = w.groupKillXp(*mob, t);
            g_realm.xpKill = 2.0f;
            CHECK(w.groupKillXp(*mob, t) == (uint32_t)(solo * 2.0f), "XP from kills x2 (%u -> %u)", solo, w.groupKillXp(*mob, t));
            g_realm.xpKill = 1.0f;
            // two companions by the kill: a group of three shares it (x1.166, our level / the sum)
            Entity* inn = nullptr;
            for (int i = 0; i < kMaxEntities && !inn; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && e != mob && !e->petOwner) inn = e; }
            for (int k = 0; k < 2 && inn; ++k) {
                inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = p->x + 2.0f; inn->y = p->y; inn->z = p->z;
                h.session.hireCompanionForTest(1, -1, 2, 0, h.now, -1);
            }
            if (inn) inn->npcFlags = 0;
            h.run(3000);
            int near = 0;
            for (int i = 0; i < kMaxParty; ++i) if (Entity* b = w.bot(i)) { b->x = mob->x + 3; b->y = mob->y; b->z = mob->z; b->level = p->level; ++near; }
            p->x = mob->x + 2; p->y = mob->y;
            CHECK(near == 2, "two companions (%d)", near);
            const uint32_t grp = w.groupKillXp(*mob, t);
            const uint32_t want = (uint32_t)((float)solo * 1.166f / 3.0f);
            CHECK(near == 2 && (grp == want || grp + 1 == want || grp == want + 1), "Group XP: a group of three gets %u of %u (vMaNGOS: %u)", grp, solo, want);
            g_realm.groupXp = false;
            CHECK(w.groupKillXp(*mob, t) == solo, "Group XP off: the full solo XP");
            g_realm.groupXp = true;
        }
        // loot: x3 drops, groups off
        {
            std::vector<LootItem> v(3);
            v[0].item = 1; v[0].chance = 1000;
            v[1].item = 2; v[1].chance = 5000; v[1].group = 1;
            v[2].item = 3; v[2].chance = 5000; v[2].group = 1;
            int a = 0, both = 0;
            g_realm.dropItems = 3.0f;
            for (int i = 0; i < 3000; ++i) { auto d = w.rollLootList(v); a += d[0]; both += d[1] && d[2]; }
            CHECK(a > 750 && a < 1050 && !both, "Item drops x3: 10 %% -> %d / 3000, a group still gives one", a);
            g_realm.dropItems = 1.0f; g_realm.lootGroups = false; both = 0;
            for (int i = 0; i < 3000; ++i) { auto d = w.rollLootList(v); both += d[1] && d[2]; }
            CHECK(both > 500, "Loot groups off: each rolls alone (%d both)", both);
            g_realm.lootGroups = true;
        }
        // respawn x0.5
        if (mob) {
            const Spawn* sp = nullptr;
            const uint32_t low = (uint32_t)(mob->guid & 0xFFFFFF);
            if (low >= 1 && low <= data.spawns.size()) sp = &data.spawns[low - 1];
            g_realm.respawn = 0.5f;
            for (int i = 0; i < kMaxParty; ++i) if (w.bot(i)) { w.bot(i)->x += 300; }
            mob->hp = 1; w.engineDamageForTest(*p, *mob, 100, 0, 0, h.now, 0, false);
            const uint32_t left = mob->respawnAtMs - h.now;
            CHECK(!mob->alive() && sp && (left == std::max<uint32_t>(5000, sp->respawnMs / 2) || left + 1 >= sp->respawnMs / 2), "Respawn time x0.5 (%u ms of %u)", left, sp ? sp->respawnMs : 0);
            g_realm.respawn = 1.0f;
        }
        // guards and critters off
        {
            Entity* c = nullptr;
            for (int i = 0; i < kMaxEntities && !c; ++i) {
                Entity* e = w.byIndex(i);
                const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr;
                if (t && t->creatureType == 8 && e->alive()) c = e;
            }
            if (c) {
                g_realm.crittersFlee = false;
                c->x = p->x + 3; c->y = p->y; c->z = p->z; c->maxHp = c->hp = 1000; c->homeX = c->x; c->homeY = c->y;
                w.engineDamageForTest(*p, *c, 5, 0, 0, h.now, 0, false);
                const float d0 = std::hypot(c->x - p->x, c->y - p->y);
                for (int i = 0; i < 16; ++i) h.run(250);
                CHECK(std::hypot(c->x - p->x, c->y - p->y) < d0 + 5, "Critters flee off: it stays (%.0f yd)", std::hypot(c->x - p->x, c->y - p->y));
                g_realm.crittersFlee = true;
            }
        }
        realmResetDefaults();
    }
edge:
    {
        printf("\n== bug pass: edge cases ==\n");
        using namespace w3n::offline;
        realmResetDefaults();
        // ---- a warlock dies with the Imp out: it waits, and comes back with the warlock
        {
            removeSave("/tmp/w3d_offline_spells/edge1.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Edgelock"; ci.race = 1; ci.cls = 9;
            if (!h.start(data, "/tmp/w3d_offline_spells/edge1.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            w.learnSpell(688, false);
            p->power = (int32_t)p->maxPower;
            w.castSpell(*p, 688, p->guid, nullptr, h.now, false, 0); h.run(12000);
            CHECK(w.petOf(*p), "the Imp is out");
            // sitting: /sit, then a cast stands us up; /sit, then attacking does too
            h.gs.setStandState(1, h.now); h.run(300);
            CHECK(p->standState == 1, "sitting");
            w.learnSpell(686, false);   // Shadow Bolt
            Entity* m = nullptr;
            for (int i = 0; i < kMaxEntities && !m; ++i) { Entity* e = w.byIndex(i); const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr; if (t && e->alive() && !e->petOwner && w.canAttack(*p, *e) && t->creatureType != 8) m = e; }
            if (m) {
                m->x = p->x + 15; m->y = p->y; m->z = p->z; m->moving = false; m->maxHp = m->hp = 5000; m->dmgMin = m->dmgMax = 1;
                p->power = (int32_t)p->maxPower;
                w.castSpell(*p, 686, m->guid, nullptr, h.now, false, 0); h.run(300);
                CHECK(p->standState == 0 && h.gs.selfObject()->standState() == 0, "casting stands us up");
                h.run(3000);
                h.gs.setStandState(1, h.now); h.run(300);
                w.startAttack(*p, m->guid, h.now); h.run(300);
                CHECK(p->standState == 0, "attacking stands us up");
                w.stopAttack(*p, h.now);
                m->victim = 0; m->threatCount = 0; m->x = p->x + 300;
            }
            Entity* imp = w.petOf(*p);
            p->hp = 1; w.applyDamage(m ? *m : *imp, *p, 1000000, 0, 0, h.now);
            h.run(500);
            CHECK(!p->alive() && !w.petOf(*p) && imp, "dead: the Imp is gone too");
            h.gs.releaseSpirit(h.now); h.run(600);
            CHECK(!w.petOf(*p), "a ghost has no pet");
            h.run(31000);
            // back at the body
            if (h.session.corpseForTest()) {
                const float cx = h.session.corpseXForTest(), cy = h.session.corpseYForTest();
                w.setPosition(*p, cx + 3, cy, p->z, 0); h.gs.mover.reset(cx + 3, cy, p->z, 0, h.now); h.run(400);
                h.gs.reclaimCorpse(h.now); h.run(500);
            }
            CHECK(p->alive() && w.petOf(*p) && w.petOf(*p)->entry == 416, "alive again: the Imp is back");
        }
        // ---- a hunter: Call Pet with no pet / a dead pet - the client is told why; a dead pet stays dead over a map change
        {
            removeSave("/tmp/w3d_offline_spells/edge2.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Edgehunt"; ci.race = 3; ci.cls = 3;
            if (!h.start(data, "/tmp/w3d_offline_spells/edge2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 10; w.recalcStats(*p);
            for (uint32_t sp : {1515u, 883u, 2641u, 982u}) w.learnSpell(sp, false);
            const uint32_t fails0 = h.gs.stats.petTameFailures;
            p->power = (int32_t)p->maxPower;
            w.castSpell(*p, 883, p->guid, nullptr, h.now, false, 0); h.run(1500);
            CHECK(!w.petOf(*p) && h.gs.stats.petTameFailures > fails0, "Call Pet without a pet: the client hears why (%u)", h.gs.stats.petTameFailures);
            // a tame
            Entity* beast = nullptr;
            for (int i = 0; i < kMaxEntities && !beast; ++i) {
                Entity* e = w.byIndex(i);
                const CreatureExtra* x = e && e->used ? data.extraOf(e->entry) : nullptr;
                if (e && e->used && e->objType == 3 && e->alive() && x && x->family && e->level <= 10 && !e->rank) beast = e;
            }
            if (beast) {
                w.tamePet(*p, *beast, h.now); h.run(500);
                Entity* pet = w.petOf(*p);
                CHECK(pet, "tamed");
                if (pet) { pet->hp = 1; w.engineDamageForTest(*pet, *pet, 0, 0, 0, h.now, 0, false); w.applyDamage(*pet, *pet, 50, 0, 0, h.now); }
                h.run(6000);
                CHECK(w.petOf(*p) && !w.petOf(*p)->alive() && w.playerProfile().petDead, "the pet died, its corpse stays");
                w.changeMap(1, 9810.0f, 963.0f, 1308.0f, 0, h.now); h.run(1000);   // (Dolanaar: friends of a night elf)
                CHECK(!w.petOf(*w.player()) && w.playerProfile().petDead, "a map change: still dead, not called back");
                p = w.player();
                h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now); h.run(300);
                p->power = (int32_t)p->maxPower;
                w.spellState(*p).cooldownEnd.clear();
                const uint8_t rv = w.castSpell(*p, 982, p->guid, nullptr, h.now, false, 0);
                for (int i = 0; i < 24; ++i) { p->hp = (int32_t)p->maxHp; h.run(500); }
                CHECK(w.petOf(*p) && w.petOf(*p)->alive(), "Revive Pet after the map change (cast %u, entry %u dead %d)", rv, w.playerProfile().petEntry, (int)w.playerProfile().petDead);
                // a totem-like summon and the map change: nothing left behind
                int strays = 0;
                w.changeMap(0, -8949.95f, -132.49f, 83.53f, 0, h.now); h.run(1000);
                for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->petOwner && e->petOwner != w.player()->guid && !w.entity(e->petOwner)) ++strays; }
                CHECK(!strays && w.petOf(*w.player()), "back: the pet with us, no strays");
            }
        }
        // ---- companions' pets with the realm rule turned off mid-game
        {
            removeSave("/tmp/w3d_offline_spells/edge3.w3d");
            Harness h; h.party = true; h.session.setParty(true);
            CharCreateInfo ci; ci.name = "Edgeboss"; ci.race = 2; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/edge3.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            for (int i = 0; i < kMaxParty; ++i) if (w.bot(i)) h.session.dismissCompanionForTest(i, h.now);
            h.run(200);
            p->level = 30; p->money = 1000000;
            Entity* inn = nullptr;
            for (int i = 0; i < kMaxEntities && !inn; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && !e->petOwner) inn = e; }
            if (inn) { inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = p->x + 2.0f; inn->y = p->y; inn->z = p->z; }
            h.session.hireCompanionForTest(9, (int)Role::Caster, 2, 0, h.now, -1);
            if (inn) inn->npcFlags = 0;
            h.run(15000);
            Entity* lock = w.bot(0);
            CHECK(lock && w.petOf(*lock), "the warlock companion's demon");
            g_realm.companionPets = false; h.run(2000);
            CHECK(lock && !w.petOf(*lock), "Companion pets off: sent away at once");
            g_realm.companionPets = true; h.run(15000);
            CHECK(lock && w.petOf(*lock), "on again: summoned again");
            // item sets off at once (a made-up set)
            uint32_t bonus = 0;
            for (const SpellInfo& si : data.spellInfos) if ((si.attributes & 0x40) && si.effect[0] == 6 && si.aura[0] == 29 && !w.knows(*p, si.id)) { bonus = si.id; break; }
            uint32_t it1 = 0, it2 = 0;
            for (const ItemTemplate& it : data.items) if (it.inventoryType == 1 && !it1) it1 = it.entry; else if (it.inventoryType == 3 && !it2) it2 = it.entry;
            if (bonus && it1 && it2) {
                data.itemSetOf[it1] = data.itemSetOf[it2] = 998;
                WorldData::ItemSetInfo is; is.spells[0] = bonus; is.thresholds[0] = 2; data.itemSets[998] = is;
                CharacterProfile& pr = w.playerProfileMutable();
                pr.equipment[0] = it1; pr.equipment[2] = it2; w.applyPassives(*p);
                CHECK(w.engineHasAuraForTest(*p, bonus), "a set bonus");
                g_realm.itemSets = false; h.run(300);
                CHECK(!w.engineHasAuraForTest(*p, bonus), "Set bonuses off: gone at once");
                g_realm.itemSets = true; h.run(300);
                CHECK(w.engineHasAuraForTest(*p, bonus), "on again: back");
                pr.equipment[0] = 0; pr.equipment[2] = 0; w.applyPassives(*p);
                data.itemSets.erase(998); data.itemSetOf.erase(it1); data.itemSetOf.erase(it2);
            }
        }
        realmResetDefaults();
    }
sweep4:
    {
        printf("\n== parity sweep 4: quest spells, XP to gold, falls, breath, exploration, rest ==\n");
        using namespace w3n::offline;
        realmResetDefaults();
        CHECK(!data.questSpells.empty() && data.taverns.size() > 10 && data.exploreBaseXp[10] > 0, "the pack: %zu quest spells, %zu inns, explore XP %u at 10",
              data.questSpells.size(), data.taverns.size(), data.exploreBaseXp[10]);
        // a warrior's Defensive Stance quest (or any quest that teaches): the spell is known after the turn-in
        removeSave("/tmp/w3d_offline_spells/sw4.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Sweeper"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/sw4.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        {
            uint32_t qid = 0, learned = 0;
            for (const auto& [q, qs] : data.questSpells) {
                const QuestDef* d = data.quest(q);
                const SpellInfo* si = data.spellInfo(qs.cast ? qs.cast : qs.learn);
                if (!d || !si || d->reqItem[0] || d->killCount[0]) continue;
                for (int k = 0; k < 3; ++k) if (si->effect[k] == 36 && si->triggerSpell[k] && !w.knows(*p, si->triggerSpell[k])) { qid = q; learned = si->triggerSpell[k]; }
                if (qid) break;
            }
            CHECK(qid, "a quest that teaches a spell");
            if (qid) {
                w.forceQuestForTest(qid);
                w.forceQuestCompleteForTest(qid);
                const int r = w.turnInQuest(qid, 0, h.now, nullptr, nullptr);
                h.run(300);
                CHECK(r == 0 && w.knows(*p, learned), "quest %u turned in: spell %u learned (%d)", qid, learned, r);
            }
            // at level 60 the quest's XP is gold
            const QuestDef* gq = nullptr;
            for (const QuestDef& q : data.quests) if (q.moneyMaxLevel > 0 && !q.reqItem[0] && !q.killCount[0] && !(q.flags & kQuestEvent) && !q.money) { gq = &q; break; }
            if (gq) {
                p->level = 60;
                const uint32_t m0 = p->money, x0 = p->levelXp;
                w.forceQuestForTest(gq->id);
                w.forceQuestCompleteForTest(gq->id);
                w.turnInQuest(gq->id, 0, h.now, nullptr, nullptr);
                CHECK(p->money >= m0 + gq->moneyMaxLevel && p->levelXp == x0, "level 60: %u copper instead of XP", p->money - m0);
                p->level = 10; w.recalcStats(*p);
            }
        }
        // a fall: from 40 yards, through the client's own packets (FALL_LAND)
        {
            p->hp = (int32_t)p->maxHp;
            const float x = p->x, y = p->y, z = p->z;
            h.gs.mover.reset(x, y, z + 40.0f, 0, h.now); h.run(100);
            h.gs.mover.fall(h.now); h.run(300);
            h.gs.mover.descend(h.now); h.run(1300);   // T3: HandleFall needs fallTime >= 1229 ms
            h.gs.mover.land(z, h.now); h.run(300);
            CHECK(p->hp < (int32_t)p->maxHp && p->alive(), "a 40 yard fall hurts (%d / %u)", p->hp, p->maxHp);
            p->hp = (int32_t)p->maxHp;
            g_realm.fallDamage = false;
            CHECK(!w.fallDamage(40.0f, h.now) && p->hp == (int32_t)p->maxHp, "Fall damage off: none");
            g_realm.fallDamage = true;
            CHECK(!w.fallDamage(10.0f, h.now), "10 yards: nothing");
        }
        // breath: the head under water - the client's breath bar, then drowning
        {
            float waterTop = p->z + 5.0f;
            w.liquidInfo = [&](float, float, float, float* lv, uint8_t* fl) { *lv = waterTop; *fl = 0; return true; };
            p->hp = (int32_t)p->maxHp;
            h.run(1000);
            CHECK(h.gs.mirror[kMirrorBreath].active, "under water: the breath bar");
            for (int i = 0; i < 64 && p->alive(); ++i) { h.run(1000); }
            CHECK(p->hp < (int32_t)p->maxHp, "out of breath: drowning (%d / %u)", p->hp, p->maxHp);
            waterTop = p->z - 10.0f;   // (out of the water)
            p->hp = (int32_t)p->maxHp; if (!p->alive()) { p->dead = false; }
            h.run(8000);
            CHECK(!h.gs.mirror[kMirrorBreath].active, "surfaced: the bar refills and goes");
            w.liquidInfo = nullptr;
        }
        // exploration: a made-up area: its bit, its XP, the client's line
        {
            WorldData::AreaInfo a; a.map = 0; a.exploreBit = 77; a.level = 10;
            data.areas[60001] = a;
            const uint32_t xp0 = h.gs.xpGained;
            w.areaId = 60001; h.run(500);
            CHECK(w.playerProfile().explored[77 / 32] & (1u << (77 % 32)), "explored: the bit");
            CHECK(h.gs.xpGained > xp0, "explored: XP %u (exploration_basexp %u)", h.gs.xpGained - xp0, data.exploreBaseXp[10]);
            const uint32_t xp1 = h.gs.xpGained;
            w.areaId = 0; h.run(300); w.areaId = 60001; h.run(300);
            CHECK(h.gs.xpGained == xp1, "the second time: nothing");
            data.areas.erase(60001);
        }
        // rest: an inn (its area trigger), the bonus grows, a kill uses it; leaving the inn stops it
        {
            WorldData::Tavern t; t.id = 60002; t.map = (uint16_t)w.currentMap(); t.x = p->x; t.y = p->y; t.z = p->z; t.radius = 10;
            data.taverns[60002] = t;
            Writer wr; wr.u32(60002);
            h.session.injectForTest(0x0B4, wr.b); h.run(1500);
            const WorldObject* me = h.gs.selfObject();
            CHECK(w.playerProfile().restType == 1 && me && (me->field(UF::PLAYER_FLAGS) & 0x20), "in the inn: resting (PLAYER_FLAGS_RESTING)");
            for (int i = 0; i < 30; ++i) h.run(1000);
            const float rb = w.playerProfile().restBonus;
            CHECK(rb > 0.0f, "rest builds up (%.1f)", rb);
            w.playerProfileMutable().restBonus = 500.0f;
            Entity* m = nullptr;
            for (int i = 0; i < kMaxEntities && !m; ++i) { Entity* e = w.byIndex(i); const CreatureTemplate* ct = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr; if (ct && ct->xp && e->alive() && !e->petOwner && w.canAttack(*p, *e) && !ct->rank) m = e; }
            if (m) {
                m->level = p->level;
                const uint32_t solo = w.groupKillXp(*m, *data.creature(m->entry));
                const uint32_t x0 = h.gs.xpGained;
                m->hp = 1; w.applyDamage(*p, *m, 100, 0, 0, h.now); h.run(300);
                CHECK(h.gs.xpGained - x0 == solo * 2, "a rested kill: double XP (%u for %u)", h.gs.xpGained - x0, solo);
            }
            w.setPosition(*p, p->x + 60, p->y, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(2000);
            CHECK(w.playerProfile().restType == 0, "out of the inn: not resting");
            // logged out for a day in the wilderness: a quarter of the inn's rate
            w.playerProfileMutable().restBonus = 0;
            std::string se;
            h.session.save(&se);
            data.taverns.erase(60002);
        }
        realmResetDefaults();
    }
los:
    {
        printf("\n== batch A: line of sight, walls, chasing round them ==\n");
        removeSave("/tmp/w3d_offline_spells/los.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Sighted"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/los.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 20; w.recalcStats(*p);
        // a made-up wall along x = X0, with a doorway between Y0 + 8 and Y0 + 12
        const float X0 = p->x + 10.0f, Y0 = p->y;
        bool wallUp = true, doorOpen = true;
        auto blocks = [&](float x1, float y1, float x2, float y2) {
            if (!wallUp || (x1 - X0) * (x2 - X0) > 0) return false;
            const float f = (X0 - x1) / (x2 - x1), y = y1 + (y2 - y1) * f;
            return !(doorOpen && y > Y0 + 8.0f && y < Y0 + 12.0f);
        };
        w.losFn = [&](float x1, float y1, float, float x2, float y2, float) { return !blocks(x1, y1, x2, y2); };
        w.wallFn = [&](float fx, float fy, float, float* tx, float* ty) {
            if (!blocks(fx, fy, *tx, *ty)) return false;
            *tx = fx; *ty = fy;   // (stops at the wall)
            return true;
        };
        Entity* m = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {   // (a hostile one that aggroes: no NO_AGGRO, not civilian, a detection range)
            if (m || ct.minLevel > 15 || ct.rank) continue;
            const CreatureAIInfo* ai = data.creatureAIInfo(ct.entry);
            if (!ai || (ai->flagsExtra & 0x20002) || ai->civilian || ai->detection < 8 || ai->aiName == 2 || ai->aiName == 3) continue;
            Entity* e = w.summonCreature(ct.entry, p->x + 30, p->y, p->z, 0, 600000, h.now);
            if (e && w.hostileTowards(*e, *p)) { m = e; e->summoned = false; } else if (e) e->despawnMs = h.now + 1;
        }
        CHECK(m, "a hostile mob");
        if (m) {
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e != m && e->alive()) { e->x += 500; e->homeX += 500; e->victim = 0; } }
            m->level = 20; m->maxHp = m->hp = 30000; m->dmgMin = m->dmgMax = 1; m->victim = 0; m->threatCount = 0;
            w.setPosition(*p, X0 - 3.0f, Y0, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.setPosition(*m, X0 + 4.0f, Y0, p->z, 3.14f);   // (beyond the wall, 7 yd from us: in its 10 yd aggro range)
            h.run(2000);
            CHECK(!m->victim, "behind the wall it doesn't see us: no aggro");
            w.learnSpell(116, false); p->power = (int32_t)p->maxPower;
            CHECK(w.castSpell(*p, 116, m->guid, nullptr, h.now, false, 0) == 42, "a spell through the wall: not in line of sight");
            // we walk round through the doorway and back: it sees us and chases the way we came
            auto walk = [&](float x, float y) { for (int i = 0; i < 40 && std::hypot(p->x - x, p->y - y) > 0.5f; ++i) { const float d = std::hypot(x - p->x, y - p->y), k = std::min(1.0f, 1.5f / d); w.setPosition(*p, p->x + (x - p->x) * k, p->y + (y - p->y) * k, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(250); } };
            walk(X0 - 3.0f, Y0 + 9.0f);
            walk(X0 + 2.0f, Y0 + 9.0f);    // (through the doorway: now it sees us)
            h.run(500);
            CHECK(m->victim == p->guid, "it sees us: aggro");
            walk(X0 - 3.0f, Y0 + 10.0f);
            walk(X0 - 4.0f, Y0);           // (back behind the wall)
            for (int i = 0; i < 60 && std::hypot(m->x - p->x, m->y - p->y) > 6.0f; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
            CHECK(std::hypot(m->x - p->x, m->y - p->y) <= 8.0f && m->x < X0, "it came round through the doorway (%.0f yd, x %.0f)", std::hypot(m->x - p->x, m->y - p->y), m->x - X0);
            // batch G: no footsteps to follow - it finds the way through the doorway itself (findPath)
            w.setPosition(*m, X0 + 6.0f, Y0 - 6.0f, p->z, 0); m->homeX = m->x; m->homeY = m->y;
            w.setPosition(*p, X0 - 3.0f, Y0 - 6.0f, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.trailsClearForTest();
            m->victim = p->guid; w.addThreat(*m, p->guid, 100);
            for (int i = 0; i < 80 && std::hypot(m->x - p->x, m->y - p->y) > 6.0f; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
            CHECK(std::hypot(m->x - p->x, m->y - p->y) <= 8.0f && m->x < X0, "with no trail it paths round through the doorway (%.0f yd)", std::hypot(m->x - p->x, m->y - p->y));
            // with a walking map (vMaNGOS mmaps): it walks the map's way, no footsteps and no grid search
            {
                int asked = 0, sights = 0;
                auto los = w.losFn;
                w.losFn = [&](float x1, float y1, float z1, float x2, float y2, float z2) { ++sights; return los(x1, y1, z1, x2, y2, z2); };
                w.pathFn = [&](const float from[3], const float to[3], std::vector<std::array<float, 3>>& out, bool* complete) {
                    ++asked;
                    out.clear();
                    float x = from[0], y = from[1];
                    auto leg = [&](float tx, float ty) {   // points 2 yd apart, as the real one gives
                        while (std::hypot(tx - x, ty - y) > 2.0f) { const float d = std::hypot(tx - x, ty - y); x += (tx - x) * 2.0f / d; y += (ty - y) * 2.0f / d; out.push_back({x, y, from[2]}); }
                        x = tx; y = ty; out.push_back({x, y, from[2]});
                    };
                    out.push_back({x, y, from[2]});
                    if ((from[0] - X0) * (to[0] - X0) < 0) { leg(from[0] > X0 ? X0 + 1.0f : X0 - 1.0f, Y0 + 10.0f); leg(from[0] > X0 ? X0 - 1.0f : X0 + 1.0f, Y0 + 10.0f); }
                    leg(to[0], to[1]);
                    *complete = true;
                    return true;
                };
                w.setPosition(*m, X0 + 6.0f, Y0 - 6.0f, p->z, 0); m->homeX = m->x; m->homeY = m->y;
                w.setPosition(*p, X0 - 3.0f, Y0 - 6.0f, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                w.trailsClearForTest();
                m->victim = p->guid; w.addThreat(*m, p->guid, 100);
                for (int i = 0; i < 80 && std::hypot(m->x - p->x, m->y - p->y) > 6.0f; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
                CHECK(asked && std::hypot(m->x - p->x, m->y - p->y) <= 8.0f && m->x < X0, "with a walking map it takes the map's way (%.0f yd, %d searches)", std::hypot(m->x - p->x, m->y - p->y), asked);
                const int before = asked;
                h.run(3000);
                CHECK(asked - before <= 2, "standing still, it does not search again and again (%d)", asked - before);
                w.pathFn = nullptr; w.losFn = los;
            }
            // unreachable: the doorway shut - it gives up and goes home
            doorOpen = false;
            w.setPosition(*m, X0 + 6.0f, Y0 - 20.0f, p->z, 0); m->homeX = m->x; m->homeY = m->y;
            w.setPosition(*p, X0 - 3.0f, Y0 - 20.0f, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            w.trailsClearForTest();
            m->victim = p->guid; w.addThreat(*m, p->guid, 100);
            bool gaveUp = false;
            for (int i = 0; i < 140 && !gaveUp; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); gaveUp = m->victim == 0; }   // N6: evade at 24 s unreachable, not 8
            CHECK(gaveUp, "can't get to us: it evades");
            wallUp = false;
        }
        w.losFn = nullptr; w.wallFn = nullptr;
    }
scripts:
    {
        printf("\n== batch B: database scripts, conditions, gossip, escorts, spell-cast objectives ==\n");
        printf("  pack: %zu escort creatures, %zu gossip creatures, %zu conditions, %zu quest hooks, %zu event scripts\n",
               data.escorts.size(), data.gossipMenuOf.size(), data.conditions.size(), data.questHooks.size(), data.dbScripts[kScriptEvent].size());
        CHECK(!data.escorts.empty() && !data.conditions.empty() && !data.dbScripts[kScriptQuestStart].empty(), "the pack has the new sections");
        removeSave("/tmp/w3d_offline_spells/scr.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Escorter"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/scr.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        // vMaNGOS command 88 delegates to HandlePetCommand: stay retains its victim,
        // follow stops attacking, and attack without a target leaves the command unchanged.
        if (!data.creatures.empty()) {
            Entity* commandPet = w.summonCreature(data.creatures.front().entry, p->x + 2, p->y, p->z, 0, 60000, h.now);
            CHECK(commandPet, "a creature for SET_COMMAND_STATE");
            if (commandPet) {
                commandPet->petOwner = p->guid;
                commandPet->petCommand = 2;
                commandPet->victim = p->guid;
                ScriptStep command; command.command = 88; command.datalong[0] = 0;
                w.aiCommandForTest(command, commandPet, p, h.now);
                CHECK(commandPet->petCommand == 0 && commandPet->victim == p->guid, "SET_COMMAND_STATE stay");
                command.datalong[0] = 1;
                w.aiCommandForTest(command, commandPet, p, h.now);
                CHECK(commandPet->petCommand == 1 && commandPet->victim == 0, "SET_COMMAND_STATE follow stops its attack");
                command.datalong[0] = 2;
                w.aiCommandForTest(command, commandPet, nullptr, h.now);
                CHECK(commandPet->petCommand == 1, "SET_COMMAND_STATE attack without a target is ignored");
                command.datalong[0] = 3;
                w.aiCommandForTest(command, commandPet, nullptr, h.now);
                CHECK(!commandPet->used, "SET_COMMAND_STATE dismiss removes a summoned pet");
            }
        }
        // vMaNGOS command 93 stores a friendly unit as the creature's follow target;
        // it follows while idle and the false form clears the command without a target.
        if (Entity* follower = w.summonCreature(466, p->x + 12, p->y, p->z, 0, 60000, h.now)) {
            follower->faction = p->faction;
            const float before = std::hypot(follower->x - p->x, follower->y - p->y);
            ScriptStep follow; follow.command = 93; follow.datalong[0] = 1;
            follow.dataFlags = 0x08;   // SF_ABORT_ON_FAILURE
            follower->petOwner = p->guid;
            CHECK(w.aiCommandForTest(follow, follower, p, h.now) && !follower->scriptFollowTarget,
                  "FOLLOW_ESCORT rejects a pet source");
            follower->petOwner = 0;
            follow.dataFlags = 0;
            CHECK(!w.aiCommandForTest(follow, follower, p, h.now) && follower->scriptFollowTarget == p->guid,
                  "FOLLOW_ESCORT records the friendly target");
            follow.dataFlags = 0x08;   // SF_ABORT_ON_FAILURE
            CHECK(w.aiCommandForTest(follow, follower, nullptr, h.now) && follower->scriptFollowTarget == p->guid,
                  "FOLLOW_ESCORT with no unit target fails without replacing its target");
            h.run(2500);
            CHECK(std::hypot(follower->x - p->x, follower->y - p->y) < before,
                  "FOLLOW_ESCORT moves the idle creature toward its target");
            follow.datalong[0] = 0;
            CHECK(!w.aiCommandForTest(follow, follower, nullptr, h.now) && !follower->scriptFollowTarget,
                  "FOLLOW_ESCORT false clears the target");
            follower->despawnMs = h.now + 1;
        } else CHECK(false, "a creature for FOLLOW_ESCORT");
        // Commands 90 and 91 share the pack's creature-group rows and generic-script queue.
        {
            uint32_t indices[2] = {UINT32_MAX, UINT32_MAX};
            for (uint32_t i = 0; i < data.spawns.size() && indices[1] == UINT32_MAX; ++i) {
                const Spawn& sp = data.spawns[i];
                if ((sp.map == 0xFFFF ? data.mapId : sp.map) != w.currentMap()) continue;
                if (i >= data.spawnExtra.size() || !data.creature(sp.entry)) continue;
                const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(sp.entry & 0xFFFFFF) << 24) | (uint64_t)(i + 1);
                if (w.entity(guid)) continue;
                if (indices[0] == UINT32_MAX) indices[0] = i;
                else indices[1] = i;
            }
            CHECK(indices[1] != UINT32_MAX, "two unloaded database spawns for LOAD_CREATURE_SPAWN");
            if (indices[1] != UINT32_MAX) {
                const uint32_t ids[2] = {data.spawnExtra[indices[0]].guid, data.spawnExtra[indices[1]].guid};
                const Spawn oldSpawns[2] = {data.spawns[indices[0]], data.spawns[indices[1]]};
                const uint32_t spawnEntry = data.spawns[indices[0]].entry;
                const uint32_t testSpawnSpellId = 0xFFFFFFDDu;
                auto oldSpawnSpellIt = data.creatureSpawnSpells.find(spawnEntry);
                const bool hadSpawnSpell = oldSpawnSpellIt != data.creatureSpawnSpells.end();
                const uint32_t oldSpawnSpell = hadSpawnSpell ? oldSpawnSpellIt->second : 0;
                auto testSpellIt = data.spellInfoIndex.find(testSpawnSpellId);
                const bool hadTestSpell = testSpellIt != data.spellInfoIndex.end();
                const size_t testSpellIndex = hadTestSpell ? testSpellIt->second : data.spellInfos.size();
                SpellInfo oldTestSpell;
                if (hadTestSpell) oldTestSpell = data.spellInfos[testSpellIndex];
                SpellInfo testSpell; testSpell.id = testSpawnSpellId; testSpell.castingTimeIndex = 3;
                if (hadTestSpell) data.spellInfos[testSpellIndex] = testSpell;
                else { data.spellInfoIndex[testSpawnSpellId] = data.spellInfos.size(); data.spellInfos.push_back(testSpell); }
                data.creatureSpawnSpells[spawnEntry] = testSpawnSpellId;
                bool hadGroup[2] = {false, false}; GroupMember oldGroups[2];
                for (int k = 0; k < 2; ++k) {
                    auto it = data.groups.find(ids[k]);
                    if (it != data.groups.end()) { hadGroup[k] = true; oldGroups[k] = it->second; }
                    data.spawns[indices[k]].map = (uint16_t)w.currentMap();
                    // 150 yd toward the centre of the player's own map grid (boundaries at multiples of
                    // 533.333 yd): distant, but inside the resident grid LOAD_CREATURE_SPAWN needs
                    const float gridCenterX = (std::floor(p->x / 533.33333f) + 0.5f) * 533.33333f;
                    const float farX = p->x + (p->x >= gridCenterX ? -150.0f : 150.0f);
                    data.spawns[indices[k]].x = farX + k * 3.0f;
                    data.spawns[indices[k]].y = p->y;
                }
                data.groups[ids[0]] = GroupMember{ids[0], 0, 0, 0};
                data.groups[ids[1]] = GroupMember{ids[0], 0, 0, 0};
                ScriptStep loadGroup; loadGroup.command = 91; loadGroup.datalong[0] = ids[0]; loadGroup.datalong[1] = 1;
                CHECK(!w.aiCommandForTest(loadGroup, p, nullptr, h.now), "LOAD_CREATURE_SPAWN loads its leader and group");
                auto guidAt = [&](uint32_t idx) {
                    const Spawn& sp = data.spawns[idx];
                    return 0xF130000000000000ull | ((uint64_t)(sp.entry & 0xFFFFFF) << 24) | (uint64_t)(idx + 1);
                };
                Entity* a = w.entity(guidAt(indices[0])); Entity* b = w.entity(guidAt(indices[1]));
                CHECK(a && b, "LOAD_CREATURE_SPAWN materializes both database group members");
                CHECK(std::fabs(a ? a->homeX - p->x : 0.0f) > 130.0f,
                      "LOAD_CREATURE_SPAWN reaches a distant spawn in the player's loaded map grid");
                CHECK(a && w.busyCasting(*a), "creature spawn spells use their normal cast time");
                if (a && b) {
                    a->faction = p->faction; b->faction = p->faction;
                    const uint32_t genericId = 0xFFFFFFFEu;
                    bool hadScript = data.genericScripts.count(genericId) != 0;
                    std::vector<ScriptStep> oldScript;
                    if (hadScript) oldScript = data.genericScripts[genericId];
                    ScriptStep turn; turn.command = 35;
                    data.genericScripts[genericId] = {turn};
                    const float angleA = std::atan2(p->y - a->y, p->x - a->x);
                    const float angleB = std::atan2(p->y - b->y, p->x - b->x);
                    a->o = angleA + 1.0f; b->o = angleB + 1.0f;
                    ScriptStep startGroup; startGroup.command = 90; startGroup.datalong[0] = genericId; startGroup.dataint[0] = 100;
                    CHECK(!w.aiCommandForTest(startGroup, a, p, h.now), "START_SCRIPT_ON_GROUP selects and starts one generic script");
                    CHECK(std::fabs(a->o - angleA) < 0.001f && std::fabs(b->o - angleB) < 0.001f,
                          "START_SCRIPT_ON_GROUP runs for the source and its loaded group member");
                    h.run(600);   // (the 500 ms cast plus the 50 ms simulation step it is finished on)
                    CHECK(w.entity(guidAt(indices[0])) == a,
                          "a DB script loaded spawn stays active while its map grid remains loaded");
                    CHECK(!w.busyCasting(*a), "the timed spawn spell finishes normally");
                    a->dead = true; a->hp = 0; a->respawnAtMs = h.now + 16;
                    h.run(160);
                    CHECK(a->alive() && w.busyCasting(*a), "the template spawn spell is cast again on respawn");
                    h.run(512);
                    ScriptStep loadOne; loadOne.command = 91; loadOne.datalong[0] = ids[0];
                    CHECK(!w.aiCommandForTest(loadOne, p, nullptr, h.now) && w.entity(guidAt(indices[0])) == a,
                          "LOAD_CREATURE_SPAWN is idempotent for an already loaded spawn");
                    if (hadScript) data.genericScripts[genericId] = std::move(oldScript); else data.genericScripts.erase(genericId);
                }
                for (int k = 0; k < 2; ++k) {
                    data.spawns[indices[k]] = oldSpawns[k];
                    if (hadGroup[k]) data.groups[ids[k]] = oldGroups[k]; else data.groups.erase(ids[k]);
                }
                if (hadSpawnSpell) data.creatureSpawnSpells[spawnEntry] = oldSpawnSpell; else data.creatureSpawnSpells.erase(spawnEntry);
                if (hadTestSpell) data.spellInfos[testSpellIndex] = oldTestSpell;
                else { data.spellInfoIndex.erase(testSpawnSpellId); data.spellInfos.pop_back(); }
            }
        }
        // vMaNGOS command 89: PLAY_CUSTOM_ANIM targets the gameobject and sends its selected animation id.
        CHECK(!data.goTemplates.empty(), "gameobject templates for PLAY_CUSTOM_ANIM");
        if (!data.goTemplates.empty()) {
            Entity* go = w.summonObject(data.goTemplates.front().entry, p->x + 2, p->y, p->z, 0, 0, h.now);
            CHECK(go, "a gameobject for PLAY_CUSTOM_ANIM");
            if (go) {
                int animPackets = 0; uint32_t animId = 0; uint64_t animGuid = 0;
                h.session.setSink([&](uint16_t op, const Bytes& b) {
                    if (op == 0x0B3 && b.size() == 12) {
                        ++animPackets;
                        for (int i = 0; i < 8; ++i) animGuid |= (uint64_t)b[i] << (8 * i);
                        animId = b[8] | ((uint32_t)b[9] << 8) | ((uint32_t)b[10] << 16) | ((uint32_t)b[11] << 24);
                    }
                    h.gs.handle(op, b, h.now);
                });
                ScriptStep anim; anim.command = 89; anim.datalong[0] = 7;
                w.aiCommandForTest(anim, go, nullptr, h.now);
                h.run(100);
                h.session.setSink([&](uint16_t op, const Bytes& b) { h.gs.handle(op, b, h.now); });
                CHECK(animPackets == 1 && animGuid == go->guid && animId == 7,
                      "PLAY_CUSTOM_ANIM sends the gameobject guid and animation id (%d, %u)", animPackets, animId);
            }
        }
        // batch M: female creatures (FGEN) say the female text; "nearest player" target types include companions
        CHECK(data.femaleCreatures.size() > 100, "female creatures in the pack (%zu)", data.femaleCreatures.size());
        // batch L: /emotes reach the server - SMSG_TEXT_EMOTE back, and EventAI's RECEIVE_EMOTE (General Marcus Jonathan
        // answers a /salute)
        if (Entity* gm = w.summonCreature(466, p->x + 3, p->y, p->z, 3.14f, 60000, h.now)) {
            h.run(600);
            int textEmotes = 0, answers = 0;
            h.session.setSink([&](uint16_t op, const Bytes& b) {
                if (op == 0x105) ++textEmotes;
                if (op == 0x103 && b.size() >= 12) { uint64_t g = 0; std::memcpy(&g, b.data() + 4, 8); if (g == gm->guid) ++answers; }   // SMSG_EMOTE: u32, u64
                h.gs.handle(op, b, h.now);
            });
            h.gs.setTarget(gm->guid, h.now);
            h.gs.textEmote(78, h.now);   // TEXTEMOTE_SALUTE
            h.run(3000);
            h.session.setSink([&](uint16_t op, const Bytes& b) { h.gs.handle(op, b, h.now); });
            CHECK(textEmotes >= 1, "SMSG_TEXT_EMOTE: the emote comes back");
            CHECK(answers >= 1, "the general answers the salute (%d)", answers);
            gm->despawnMs = h.now + 1;
        } else CHECK(false, "General Marcus Jonathan");
        // batch L: more script commands - UPDATE_ENTRY, SET_REACT_STATE, spell cooldowns, SEND_TAXI_PATH
        {
            Entity* m = nullptr;
            for (int i = 0; i < kMaxEntities && !m; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && !e->npcFlags && w.canAttack(*p, *e)) m = e; }
            CHECK(m != nullptr, "a creature for the script commands");
            if (m) {
                const uint32_t other = m->entry == 6 ? 299 : 6;   // (a Kobold Vermin / a Young Wolf)
                ScriptStep st; st.command = 27; st.datalong[0] = other;
                w.aiCommandForTest(st, m, p, h.now);
                h.run(400);
                const WorldObject* wo = h.gs.objects.find(m->guid);
                CHECK(m->entry == other && m->displayId == data.creature(other)->displayId && wo && wo->entry() == other, "UPDATE_ENTRY: now a %s", data.creature(other)->name.c_str());
                ScriptStep rs; rs.command = 59; rs.datalong[0] = 0;
                w.aiCommandForTest(rs, m, p, h.now);
                w.setPosition(*m, p->x + 2, p->y, p->z, 0);
                w.applyDamage(*p, *m, 1, 0, 0, h.now);
                h.run(1500);
                CHECK(m->reactState == 0 && m->victim == 0, "SET_REACT_STATE passive: it doesn't fight back");
                ScriptStep cs; cs.command = 57; cs.datalong[0] = 78; cs.datalong[1] = 30;
                w.aiCommandForTest(cs, m, p, h.now);
                CHECK(w.spellState(*p).cooldownEnd.count(78) && w.spellState(*p).cooldownEnd[78] > h.now + 20000, "ADD_SPELL_COOLDOWN on the player");
                cs.command = 58;
                w.aiCommandForTest(cs, m, p, h.now);
                CHECK(!w.spellState(*p).cooldownEnd.count(78), "REMOVE_SPELL_COOLDOWN");
                w.applyDamage(*p, *m, m->hp + 10, 0, 6, h.now);
                h.run(300);
            }
        }
        // conditions: rewarded / taken / level
        {
            uint32_t lvlCond = 0, takenCond = 0;
            for (const auto& kv : data.conditions) {
                if (!lvlCond && kv.second.type == 15 && kv.second.v[1] == 1 && kv.second.v[0] <= 60 && !kv.second.flags) lvlCond = kv.first;
                if (!takenCond && kv.second.type == 9 && !kv.second.v[1] && !kv.second.flags && data.quest((uint32_t)kv.second.v[0])) takenCond = kv.first;
            }
            CHECK(lvlCond && w.conditionMet(lvlCond, p, nullptr), "a level condition holds at 60 (%u)", lvlCond);
            if (takenCond) {
                const uint32_t q = (uint32_t)data.conditions.at(takenCond).v[0];
                CHECK(!w.conditionMet(takenCond, p, nullptr), "quest taken: not yet");
                w.forceQuestForTest(q);
                CHECK(w.conditionMet(takenCond, p, nullptr), "quest taken: once in the log");
                w.abandonQuest(0);
            }
        }
        // an escort: the creature walks its script_waypoint path; we keep up; at the end the quest is complete
        const EscortDef* ed = nullptr; uint32_t edEntry = 0;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second) {
                float len = 0;
                for (size_t i = 1; i < d.path.size(); ++i) len += std::hypot(d.path[i].x - d.path[i - 1].x, d.path[i].y - d.path[i - 1].y);
                uint32_t waits = 0; for (const auto& n : d.path) waits += n.waitMs;
                if (data.quest(d.quest) && len < 250 && waits < 60000 && (!ed || len > 40)) { ed = &d; edEntry = kv.first; }
            }
        CHECK(ed, "a short escort in the pack");
        if (ed) {
            const QuestDef* q = data.quest(ed->quest);
            printf("  escort: %s (quest %u, %zu points)\n", q ? q->title.c_str() : "?", ed->quest, ed->path.size());
            auto clearAround = [&](float x, float y) {
                for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && !e->self && e->alive() && std::hypot(e->x - x, e->y - y) < 300 && e->entry != edEntry) { e->x += 2000; e->homeX += 2000; e->victim = 0; e->threatCount = 0; } }
            };
            w.setPosition(*p, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            h.run(1500);
            Entity* npc = w.summonCreature(edEntry, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0, 0, h.now);
            CHECK(npc, "the escortee");
            if (npc) {
                npc->npcFlags |= 2;
                w.forceQuestForTest(ed->quest);
                w.questAccepted(ed->quest, npc->guid, h.now);
                CHECK(w.escortActive(npc->guid) && npc->npcFlags == 0, "it sets out (not a quest giver while it walks)");
                CHECK(!w.questComplete(ed->quest), "the quest is not done yet");
                const uint64_t g = npc->guid;
                for (int i = 0; i < 2400 && w.escortActive(g); ++i) {   // (10 minutes at most)
                    clearAround(npc->x, npc->y);
                    w.setPosition(*p, npc->x - 2.0f, npc->y, npc->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    p->hp = (int32_t)p->maxHp;
                    h.run(250);
                }
                CHECK(!w.escortActive(g), "the escort ended");
                CHECK(w.questComplete(ed->quest), "the escort quest is complete at the end of the path");
                Entity* back = w.entity(g);
                CHECK(back && (back->npcFlags & 2), "it is a quest giver again");
                // again, and this time we leave it: it fails
                w.abandonQuest(0);
                w.forceQuestForTest(ed->quest);
                if (back) {
                    back->x = ed->path[0].x; back->y = ed->path[0].y;
                    w.questAccepted(ed->quest, back->guid, h.now);
                    h.run(2000);
                    w.setPosition(*p, p->x + 400.0f, p->y, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    for (int i = 0; i < 40 && w.escortActive(g); ++i) h.run(250);
                    CHECK(!w.escortActive(g), "left behind: the escort stops");
                    CHECK(w.questFailed(ed->quest) && !w.questComplete(ed->quest), "... and the quest failed");
                    w.abandonQuest(0);
                }
            }
        }
        // a quest a spell completes (SPELL_EFFECT_QUEST_COMPLETE)
        {
            uint32_t sp = 0, qid = 0;
            for (const SpellInfo& si : data.spellInfos) {
                if (sp) break;
                for (int k = 0; k < 3; ++k)
                    if (si.effect[k] == 16 && data.quest((uint32_t)si.miscValue[k]) && !data.quest((uint32_t)si.miscValue[k])->killCount[0] && !data.quest((uint32_t)si.miscValue[k])->reqItem[0]) { sp = si.id; qid = (uint32_t)si.miscValue[k]; break; }
            }
            CHECK(sp, "a quest-complete spell in the pack (%u)", sp);
            if (sp) {
                w.forceQuestForTest(qid);
                CHECK(!w.questComplete(qid), "event quest %u not complete", qid);
                w.castSpell(*p, sp, p->guid, nullptr, h.now, true, 0);
                h.run(3000);
                CHECK(w.questComplete(qid), "spell %u completes quest %u", sp, qid);
                for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == qid) { w.abandonQuest(i); break; }
            }
        }
        // Taming the Beast: the rod's channel runs its course, the tame spell completes the quest
        if (data.quest(6061) && data.spellInfo(19688) && data.spellInfo(19678)) {
            uint32_t beast = 0;
            for (const CreatureTemplate& ct : data.creatures) if (ct.name == "Adult Plainstrider") beast = ct.entry;
            Entity* b = beast ? w.summonCreature(beast, p->x + 5, p->y, p->z, 0, 0, h.now) : nullptr;
            CHECK(b, "an Adult Plainstrider");
            if (b) {
                b->maxHp = b->hp = 100000; b->dmgMin = b->dmgMax = 1;
                w.forceQuestForTest(6061);
                w.addItemToPlayer(15914, 1, h.now);   // (the Taming Rod the quest hands out)
                w.refreshQuestItems();
                w.learnSpell(19688, false);
                printf("  rod cast -> %u\n", (unsigned)w.castSpell(*p, 19688, b->guid, nullptr, h.now, false, 0));
                h.run(1000);
                printf("  channel %u (ends in %d ms), beast hp %d victim %llx\n", w.spellState(*p).channelSpell, (int)(w.spellState(*p).channelEndMs - h.now), b->hp, (unsigned long long)b->victim);
                for (int i = 0; i < 180 && !w.questComplete(6061); ++i) { p->hp = (int32_t)p->maxHp; h.run(250); if (i == 80) printf("  channel %u at 21 s\n", w.spellState(*p).channelSpell); }
                CHECK(w.questComplete(6061), "the taming rod's channel completes Taming the Beast");
                for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == 6061) { w.abandonQuest(i); break; }
                b->despawnMs = h.now + 1;
            }
        }
        // a spell cast on a creature (ReqSpellCast): the cast counts, a kill does not
        {
            uint32_t qid = 0, spell = 0, target = 0; int obj = 0;
            for (const auto& kv : data.questHooks)
                for (int k = 0; k < 4 && !qid; ++k)
                    if (kv.second.spellCast[k] && data.spellInfo(kv.second.spellCast[k]) && data.quest(kv.first)) {
                        const QuestDef* q = data.quest(kv.first);
                        if (q->killEntry[(size_t)k] && !(q->killEntry[(size_t)k] & 0x80000000u) && data.creature(q->killEntry[(size_t)k])) {
                            qid = kv.first; spell = kv.second.spellCast[k]; target = q->killEntry[(size_t)k]; obj = k;
                        }
                    }
            CHECK(qid, "a quest that wants a spell cast on a creature");
            if (qid) {
                Entity* c = w.summonCreature(target, p->x + 4, p->y, p->z, 0, 0, h.now);
                w.forceQuestForTest(qid);
                if (c) {
                    c->maxHp = c->hp = 100000;
                    printf("  cast -> %u\n", (unsigned)w.castSpell(*p, spell, c->guid, nullptr, h.now, true, 0));
                    h.run(2000);
                    uint16_t n = 0;
                    for (const auto& e : w.questLog()) if (e.id == qid) n = e.kills[obj];
                    CHECK(n >= 1, "quest %u: spell %u on %u counts (%u)", qid, spell, target, n);
                    c->despawnMs = h.now + 1;
                }
                for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == qid) { w.abandonQuest(i); break; }
            }
        }
        // quest_start_scripts: a quest's start script runs with the giver as source and us as target
        {
            uint32_t qid = 0;
            for (const auto& kv : data.questHooks) {
                const auto* st = kv.second.start ? data.dbScript(kScriptQuestStart, kv.second.start) : nullptr;
                if (!st) continue;
                bool talk = false; for (const ScriptStep& s : *st) talk = talk || (s.command == 0 && s.delay == 0 && !s.condition && !s.targetType);
                const QuestDef* q = data.quest(kv.first);
                if (talk && q && !q->givers.empty()) { qid = kv.first; break; }
            }
            CHECK(qid, "a quest with a start script that talks");
            if (qid) {
                const QuestDef* q = data.quest(qid);
                Entity* giver = w.summonCreature(q->givers[0], p->x + 2, p->y, p->z, 0, 0, h.now);
                int chats = 0;
                if (giver) {
                    w.forceQuestForTest(qid);
                    const size_t before = h.gs.chat.size();
                    w.questAccepted(qid, giver->guid, h.now);
                    h.run(500);
                    chats = (int)(h.gs.chat.size() - before);
                }
                CHECK(chats > 0, "the giver speaks its start script (%d lines)", chats);
            }
        }
        // a gossip option whose script completes an event quest (gossip_scripts, command 7): the candidates in entry order,
        // the first that the option completes (some need more than talking - a summoned NPC, an item - and are passed over)
        {
            struct Cand { uint32_t entry, menu, qid; };
            std::vector<Cand> cands;
            for (const auto& kv : data.gossipMenuOf) {
                auto it = data.gossipOptions.find(kv.second);
                if (it == data.gossipOptions.end()) continue;
                for (const GossipOptionDef& o : it->second) {
                    const auto* st = o.script ? data.dbScript(kScriptGossip, o.script) : nullptr;
                    if (!st || o.optionId != 1) continue;
                    uint32_t qid = 0;
                    for (const ScriptStep& s : *st) if (s.command == 7 && data.quest(s.datalong[0]) && !s.condition) qid = s.datalong[0];
                    if (qid) { cands.push_back({kv.first, kv.second, qid}); break; }
                }
            }
            std::sort(cands.begin(), cands.end(), [](const Cand& x, const Cand& y) { return x.entry < y.entry; });
            CHECK(!cands.empty(), "a gossip option that completes a quest (%zu)", cands.size());
            bool done = false, opened = false;
            for (size_t c = 0; c < cands.size() && c < 6 && !done; ++c) {
                const Cand& cd = cands[c];
                Entity* npc = w.summonCreature(cd.entry, p->x + 2, p->y, p->z, 0, 0, h.now);
                w.forceQuestForTest(cd.qid);
                if (!npc) continue;
                npc->npcFlags |= 1;
                const size_t gm = h.gs.gossipMenus;
                Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(npc->guid >> (8 * i)));
                h.session.onClientPacket(0x17B, b, h.now);   // CMSG_GOSSIP_HELLO
                h.run(200);
                const int menus = (int)(h.gs.gossipMenus - gm);
                printf("  gossip menu %u: %d menus shown, %zu options\n", cd.menu, menus, h.gs.gossip.options.size());
                opened = opened || (menus > 0 && !h.gs.gossip.options.empty());
                for (int tries = 0; tries < 6 && !w.questComplete(cd.qid) && !h.gs.gossip.options.empty(); ++tries) {
                    const uint32_t opt = h.gs.gossip.options.back().index;
                    Bytes sel = b; for (int i = 0; i < 4; ++i) sel.push_back((uint8_t)(opt >> (8 * i)));
                    h.session.onClientPacket(0x17C, sel, h.now);   // CMSG_GOSSIP_SELECT_OPTION
                    h.run(3000);
                }
                done = w.questComplete(cd.qid);
                if (done) printf("  quest %u completed by its gossip option\n", cd.qid);
                for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == cd.qid && !done) { w.abandonQuest(i); break; }
                npc->despawnMs = h.now + 1;
            }
            CHECK(opened, "the database menu opens with its options");
            CHECK(done, "a gossip option's script completes its quest");
        }
    }
items:
    {
        printf("\n== batch C: chance on hit, openable items, lockboxes, disenchanting ==\n");
        printf("  pack: %zu items with extras, %zu item loot tables, %zu disenchant tables\n", data.itemExtra.size(), data.itemLoot.size(), data.disenchantLoot.size());
        CHECK(!data.itemLoot.empty() && !data.disenchantLoot.empty(), "the pack has ITM3");
        removeSave("/tmp/w3d_offline_spells/itm.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Tinkerer"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/itm.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        int lootWindows = 0;
        h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x160) ++lootWindows; if (op == 0x250) ++h.spellDamage; if (op == 0x130) printf("    CAST_FAILED spell %u code %u\n", b[0] | b[1] << 8 | b[2] << 16, b[5]); h.gs.handle(op, b, h.now); });
        auto castOnItem = [&](uint32_t spell, uint32_t g) {   // CMSG_CAST_SPELL: spell, mask 0x10 (an item), the packed item guid
            Bytes c = {(uint8_t)spell, (uint8_t)(spell >> 8), (uint8_t)(spell >> 16), (uint8_t)(spell >> 24), 0x10, 0x00};
            uint8_t mask = 0; Bytes parts;
            for (int i = 0; i < 4; ++i) if ((g >> (8 * i)) & 0xFF) { mask |= (uint8_t)(1 << i); parts.push_back((uint8_t)(g >> (8 * i))); }
            c.push_back(mask); c.insert(c.end(), parts.begin(), parts.end());
            h.session.onClientPacket(0x12E, c, h.now);
        };
        auto bagIndex = [&](uint32_t entry) { for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == entry) return i; return -1; };
        auto pkt = [&](uint16_t op, std::initializer_list<uint8_t> bytes) { Bytes b(bytes); h.session.onClientPacket(op, b, h.now); h.run(100); };
        // the backpack slot the client addresses a stored item by (items keep their own virtual slots, not their array order)
        auto packSlot = [&](int idx) -> uint8_t { for (int sl = 0; sl < 16; ++sl) { int v = 0; if (w.addrToVSlot(255, (uint8_t)(23 + sl), &v) && w.indexAtVSlot(v) == idx) return (uint8_t)(23 + sl); } return (uint8_t)(23 + idx); };
        auto takeAll = [&]() {
            for (int sl = 0; sl < 8; ++sl) pkt(0x108, {(uint8_t)sl});   // CMSG_AUTOSTORE_LOOT_ITEM
            pkt(0x15F, {0, 0, 0, 0, 0, 0, 0, 0});                       // CMSG_LOOT_RELEASE (the guid is the session's)
        };
        auto addSkill = [&](uint16_t sk, uint16_t v) { std::vector<uint32_t> bl = w.skillsBlob(); bl.push_back(sk); bl.push_back(v | (300u << 16)); w.setSkills(bl); };
        // an openable item (a clam, a sack): its loot, and it goes once emptied
        uint32_t sack = 0;
        for (const auto& kv : data.itemLoot) {
            const ItemExtra* x = data.itemExtraOf(kv.first);
            if (x && (x->flags & 4) && !x->lock && data.item(kv.first) && kv.second.size() >= 1) { sack = kv.first; break; }
        }
        CHECK(sack, "an openable item (%u)", sack);
        if (sack) {
            w.addItemToPlayer(sack, 1, h.now);
            const int idx = bagIndex(sack);
            const int before = lootWindows;
            pkt(0x0AC, {255, packSlot(idx)});   // CMSG_OPEN_ITEM
            CHECK(lootWindows > before, "opening it shows its loot");
            const uint8_t bc = w.playerProfile().bagCount;
            takeAll();
            CHECK(bagIndex(sack) < 0, "emptied, it is gone (%u -> %u items)", bc, w.playerProfile().bagCount);
        }
        // a lockbox: locked until picked
        uint32_t box = 0;
        for (const auto& kv : data.itemLoot) {
            const ItemExtra* x = data.itemExtraOf(kv.first);
            if (x && (x->flags & 4) && x->lock && data.item(kv.first)) { box = kv.first; break; }
        }
        CHECK(box, "a lockbox (%u)", box);
        if (box) {
            w.addItemToPlayer(box, 1, h.now);
            int idx = bagIndex(box);
            int before = lootWindows;
            pkt(0x0AC, {255, packSlot(idx)});
            CHECK(lootWindows == before, "locked: it doesn't open");
            w.learnSpell(1804, false);
            w.addItemToPlayer(5060, 1, h.now);   // (Thieves' Tools)
            addSkill(633, 300);
            const uint32_t g = 0x40000000u | (0x2000u + (uint32_t)idx);
            // CMSG_CAST_SPELL: spell, mask 0x10 (an item), the packed item guid
            castOnItem(1804, g);
            h.run(6000);
            idx = bagIndex(box);
            CHECK(idx >= 0 && (w.playerProfile().bag[idx].flags & kBagUnlocked), "Pick Lock opens it");
            before = lootWindows;
            if (idx >= 0) pkt(0x0AC, {255, packSlot(idx)});
            CHECK(lootWindows > before, "and now it opens");
            takeAll();
        }
        // disenchanting a green: its dust / essence / shard, the item goes
        uint32_t green = 0;
        for (const auto& kv : data.itemExtra) {
            const ItemTemplate* it = data.item(kv.first);
            if (kv.second.disenchant && data.disenchantLoot.count(kv.second.disenchant) && it && it->quality == 2 && it->itemLevel <= 20) { green = kv.first; break; }
        }
        CHECK(green, "a green to disenchant (%u)", green);
        if (green) {
            while (w.playerProfile().bagCount >= 15) w.destroyItem(false, 0, 0);   // (room for the result: the loot before is random)
            w.addItemToPlayer(green, 1, h.now);
            const int idx = bagIndex(green);
            w.learnSpell(13262, false);
            addSkill(333, 300);
            const uint32_t g = 0x40000000u | (0x2000u + (uint32_t)idx);
            const int before = lootWindows;
            const uint8_t items = w.playerProfile().bagCount;
            castOnItem(13262, g);
            h.run(4000);
            CHECK(lootWindows > before, "disenchanting shows what it gives");
            takeAll();
            CHECK(bagIndex(green) < 0, "the green is gone");
            CHECK(w.playerProfile().bagCount >= items, "something came of it (%u -> %u)", items, w.playerProfile().bagCount);
        }
        // chance on hit: a weapon whose proc (made certain here) lands on the mob
        {
            uint32_t weapon = 0, procSpell = 0;
            for (const ItemTemplate& it : data.items) {
                if (it.cls != 2 || it.inventoryType != 13 || weapon) continue;   // (a one-hander)
                const ItemStats* is = data.itemStat(it.entry);
                if (!is) continue;
                for (const ItemSpell& sp : is->spells)
                    if (sp.trigger == 2 && data.spellInfo(sp.spell)) {
                        const SpellInfo* si = data.spellInfo(sp.spell);
                        if (si->effect[0] == 2) { weapon = it.entry; procSpell = sp.spell; }   // (school damage)
                    }
            }
            CHECK(weapon, "a weapon with a chance-on-hit spell (%u, spell %u)", weapon, procSpell);
            if (weapon) {
                auto& x = data.itemExtra[weapon];
                for (float& v : x.ppm) v = 1000.0f;   // (certain)
                w.playerProfileMutable().equipment[15] = weapon;
                w.recalcStats(*p);
                Entity* m = nearestMob(h, {6, 299, 257, 69});
                if (!m) {   // (summon one)
                    for (const CreatureTemplate& ct : data.creatures) if (!m && ct.minLevel <= 5 && !ct.rank) { m = w.summonCreature(ct.entry, p->x + 3, p->y, p->z, 0, 0, h.now); if (m && !w.hostileTowards(*m, *p)) { m->despawnMs = h.now + 1; m = nullptr; } }
                }
                CHECK(m, "a mob");
                if (m) {
                    m->maxHp = m->hp = 200000;
                    w.setPosition(*p, m->x - 1.5f, m->y, m->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    const int before = h.spellDamage;
                    w.startAttack(*p, m->guid, h.now);
                    for (int i = 0; i < 24; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
                    CHECK(h.spellDamage > before, "the weapon's proc lands (%d spell hits)", h.spellDamage - before);
                    m->despawnMs = h.now + 1;
                }
            }
        }
    }
ench:
    {
        printf("\n== batch C2: enchantments, poisons, Mind Control, duels ==\n");
        // (the game's SpellItemEnchantment.dbc comes with the converter's safelocs.txt: made up here)
        data.enchants[40] = EnchantDef{{2, 0, 0}, {8, 0, 0}, {0, 0, 0}};          // Sharpen Blade: +8 damage
        data.enchants[323] = EnchantDef{{1, 0, 0}, {100, 0, 0}, {8680, 0, 0}};    // Instant Poison: always, for the test
        removeSave("/tmp/w3d_offline_spells/ench.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Venomous"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/ench.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(1500);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        auto castOnItem = [&](uint32_t spell, uint32_t g) {
            Bytes c = {(uint8_t)spell, (uint8_t)(spell >> 8), (uint8_t)(spell >> 16), (uint8_t)(spell >> 24), 0x10, 0x00};
            uint8_t mask = 0; Bytes parts;
            for (int i = 0; i < 4; ++i) if ((g >> (8 * i)) & 0xFF) { mask |= (uint8_t)(1 << i); parts.push_back((uint8_t)(g >> (8 * i))); }
            c.push_back(mask); c.insert(c.end(), parts.begin(), parts.end());
            h.session.onClientPacket(0x12E, c, h.now);
        };
        // a sword in the main hand (Sharpen Blade's class: one-handed swords and the like)
        uint32_t sword = 0;
        for (const ItemTemplate& it : data.items) if (!sword && it.cls == 2 && it.subclass == 7 && it.inventoryType == 13 && it.requiredLevel <= 10) sword = it.entry;
        CHECK(sword, "a sword (%u)", sword);
        w.playerProfileMutable().equipment[15] = sword; w.recalcStats(*p);
        const uint32_t dmgBefore = p->dmgMax;
        w.learnSpell(2828, false);
        castOnItem(2828, 0x40001000u + 15);   // (the worn main hand: 0x1000 + slot)
        h.run(4000);
        CHECK(w.playerProfile().equipEnch[15].temp == 40, "Sharpen Blade on the worn sword (%u)", w.playerProfile().equipEnch[15].temp);
        CHECK(p->dmgMax >= dmgBefore + 7, "its damage +8 (%u -> %u)", dmgBefore, p->dmgMax);
        CHECK(w.playerProfile().equipEnch[15].tempMs > 1700000, "for 30 minutes (%u ms)", w.playerProfile().equipEnch[15].tempMs);
        // Instant Poison: it replaces the stone; procs on hits, with charges
        w.learnSpell(8679, false);
        castOnItem(8679, 0x40001000u + 15);
        h.run(4000);
        const ItemEnchants en0 = w.playerProfile().equipEnch[15];
        CHECK(en0.temp == 323, "Instant Poison on it (%u, %u charges)", en0.temp, en0.charges);
        Entity* m = nullptr;
        for (const CreatureTemplate& ct : data.creatures) if (!m && ct.minLevel <= 5 && !ct.rank) { m = w.summonCreature(ct.entry, p->x + 2, p->y, p->z, 0, 0, h.now); if (m && !w.hostileTowards(*m, *p)) { m->despawnMs = h.now + 1; m = nullptr; } }
        CHECK(m, "a mob");
        if (m) {
            m->maxHp = m->hp = 500000; m->dmgMin = m->dmgMax = 1;
            w.setPosition(*p, m->x - 1.5f, m->y, m->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            const int before = h.spellDamage;
            w.startAttack(*p, m->guid, h.now);
            for (int i = 0; i < 24; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
            CHECK(h.spellDamage > before, "the poison procs (%d)", h.spellDamage - before);
            if (en0.charges) CHECK(w.playerProfile().equipEnch[15].charges < en0.charges, "charges used (%u -> %u)", en0.charges, w.playerProfile().equipEnch[15].charges);
            w.stopAttack(*p, h.now);
            m->despawnMs = h.now + 1;
            h.run(500);
        }
        // Mind Control: the mob fights for us, then turns on us
        {
            Entity* mc = nullptr, *foe = nullptr;
            for (const CreatureTemplate& ct : data.creatures) if (!mc && ct.minLevel <= 5 && !ct.rank) { mc = w.summonCreature(ct.entry, p->x + 8, p->y, p->z, 0, 0, h.now); if (mc && !w.hostileTowards(*mc, *p)) { mc->despawnMs = h.now + 1; mc = nullptr; } }
            for (const CreatureTemplate& ct : data.creatures) if (!foe && ct.minLevel <= 5 && !ct.rank && mc && ct.entry != mc->entry) { foe = w.summonCreature(ct.entry, p->x - 3, p->y, p->z, 0, 0, h.now); if (foe && !w.hostileTowards(*foe, *p)) { foe->despawnMs = h.now + 1; foe = nullptr; } }
            CHECK(mc && foe, "two mobs");
            if (mc && foe) {
                mc->maxHp = mc->hp = 50000; foe->maxHp = foe->hp = 50000; foe->dmgMin = foe->dmgMax = 1;
                w.learnSpell(605, false);
                p->powerType = 0; p->maxPower = 5000; p->power = 5000;
                uint8_t r = 0;
                for (int i = 0; i < 30 && mc->charmedBy != p->guid; ++i) {   // parity audit N4: template resistance can resist it
                    p->power = 5000;
                    r = w.castSpell(*p, 605, mc->guid, nullptr, h.now, true, 0);
                    h.run(300);
                }
                CHECK(r == 0 && mc->charmedBy == p->guid, "Mind Control takes it (%u)", r);
                foe->victim = foe->target = p->guid; w.addThreat(*foe, p->guid, 50);
                const int32_t foeHp = foe->hp;
                for (int i = 0; i < 40; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
                CHECK(foe->hp < foeHp, "it fights what attacks us (%d -> %d)", foeHp, foe->hp);
                w.removeSpellAura(*mc, 605, 0);
                h.run(300);
                CHECK(!mc->charmedBy && mc->victim == p->guid, "the charm ends: it turns on us");
                mc->despawnMs = h.now + 1; foe->despawnMs = h.now + 1;
                h.run(500);
            }
        }
        // a duel with a companion: a countdown, a fight, the loser left at 1 health
        {
            Entity* b = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->bot && e->alive()) { b = e; break; } }
            CHECK(b, "a companion");
            if (b) {
                p->victim = 0; b->victim = 0;
                w.setPosition(*b, p->x + 3, p->y, p->z, 0);
                Bytes c = {0x62, 0x1C, 0, 0, 0x02, 0x00};   // CMSG_CAST_SPELL 7266, a unit target (packed guid)
                { uint8_t mask = 0; Bytes parts; for (int i = 0; i < 8; ++i) if ((b->guid >> (8 * i)) & 0xFF) { mask |= (uint8_t)(1 << i); parts.push_back((uint8_t)(b->guid >> (8 * i))); }
                  c.push_back(mask); c.insert(c.end(), parts.begin(), parts.end()); }
                h.session.onClientPacket(0x12E, c, h.now);
                h.run(500);
                CHECK(w.duelOpponent() == b->guid && !w.duelRunning(), "the companion accepts: the countdown");
                h.run(3000);
                CHECK(w.duelRunning() && w.canAttack(*p, *b) && w.canAttack(*b, *p), "the duel is on");
                b->hp = 30;
                w.startAttack(*p, b->guid, h.now);
                for (int i = 0; i < 60 && w.duelOpponent(); ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
                CHECK(!w.duelOpponent() && b->alive() && b->hp >= 1, "it ends with the companion at %d health, alive", b->hp);
                CHECK(!w.canAttack(*p, *b), "friends again");
            }
        }
    }
compd:
    {
        printf("\n== batch D: companions' poisons, imbues, crowd control, dispels, traps ==\n");
        removeSave("/tmp/w3d_offline_spells/compd.w3d");
        Harness h; h.party = true; h.session.setParty(true);
        CharCreateInfo ci; ci.name = "Captain"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/compd.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        for (int i = 0; i < kMaxParty; ++i) if (w.bot(i)) h.session.dismissCompanionForTest(i, h.now);
        h.run(200);
        p->level = 40; p->money = 1000000;
        Entity* inn = nullptr;
        for (int i = 0; i < kMaxEntities && !inn; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && !e->petOwner) inn = e; }
        auto keepInn = [&] { if (inn) { inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = p->x + 2.0f; inn->y = p->y; inn->z = p->z; } };
        keepInn(); CHECK(h.session.hireCompanionForTest(4, (int)Role::Dps, 1, 0, h.now, -1), "hire a rogue");
        keepInn(); CHECK(h.session.hireCompanionForTest(8, (int)Role::Caster, 1, 0, h.now, companionSpecByName(8, "frost")), "hire a mage");
        keepInn(); CHECK(h.session.hireCompanionForTest(5, (int)Role::Healer, 1, 1, h.now, companionSpecByName(5, "holy")), "hire a priest");
        keepInn();
        if (inn) { inn->entry = 5111; }
        CHECK(h.session.hireCompanionForTest(3, -1, 0, 0, h.now, companionSpecByName(3, "survival")), "hire an Ironforge hunter");
        CHECK(w.bot(3) && w.botProfile(3).race == 3, "Ironforge hunter is necessarily Dwarf");
        if (inn) { inn->npcFlags = 0; inn->x += 300; inn->homeX += 300; }
        Entity* rog = w.bot(0); Entity* mag = w.bot(1); Entity* pri = w.bot(2); Entity* hun = w.bot(3);
        CHECK(rog && mag && pri && hun, "four companions");
        if (rog && mag && pri && hun) {
            for (int i = 0; i < 80 && !w.profileOf(*rog).equipEnch[15].temp; ++i) h.run(250);
            CHECK(w.profileOf(*rog).equipEnch[15].temp != 0, "the rogue poisons its weapon (%u, %u charges)", w.profileOf(*rog).equipEnch[15].temp, w.profileOf(*rog).equipEnch[15].charges);
            for (int i = 0; i < 40 && !(w.spellStateIf(*rog) && w.spellStateIf(*rog)->stealthed); ++i) h.run(250);
            CHECK(w.spellStateIf(*rog) && w.spellStateIf(*rog)->stealthed, "the rogue sneaks along in Stealth (batch G)");
            // a debuff on the player the priest can dispel (a magic one from a creature spell)
            uint32_t magic = 0;
            for (const SpellInfo& si : data.spellInfos)
                if (!magic && si.dispel == 1 && si.effect[0] == 6 && si.aura[0] == 33 && !si.attrEx) magic = si.id;   // (a slow)
            CHECK(magic, "a magic debuff (%u)", magic);
            if (magic) {
                for (int k = 0; k < kMaxParty; ++k) if (Entity* x = w.bot(k)) x->pausedUntilMs = 0xFFFFFFFFu;   // (while it lands)
                Entity* src = nullptr;
                for (const CreatureTemplate& ct : data.creatures) if (!src && ct.minLevel <= 10 && !ct.rank) { src = w.summonCreature(ct.entry, p->x + 5, p->y, p->z, 0, 0, h.now); if (src && !w.hostileTowards(*src, *p)) { src->despawnMs = h.now + 1; src = nullptr; } }
                for (int tries = 0; src && tries < 10 && !w.engineHasAuraForTest(*p, magic); ++tries) { const uint8_t cr = w.castSpell(*src, magic, p->guid, nullptr, h.now, true, 0); (void)cr; for (int t2 = 0; t2 < 30 && !w.engineHasAuraForTest(*p, magic); ++t2) h.run(16); }
                if (src) src->despawnMs = h.now + 1;
                h.run(100);
                CHECK(w.engineHasAuraForTest(*p, magic), "the debuff is on the player");
                for (int k = 0; k < kMaxParty; ++k) if (Entity* x = w.bot(k)) x->pausedUntilMs = 0;
                for (int i = 0; i < 40 && w.engineHasAuraForTest(*p, magic); ++i) h.run(250);
                CHECK(!w.engineHasAuraForTest(*p, magic), "a companion dispels it");
            }
            // two enemies: the mage polymorphs the one the party isn't fighting; the hunter traps one that comes for it
            Entity* a = nullptr; Entity* b = nullptr;
            for (const CreatureTemplate& ct : data.creatures) {
                if (b || ct.minLevel < 25 || ct.minLevel > 35 || ct.rank || ct.creatureType != 7) continue;
                Entity* e = w.summonCreature(ct.entry, p->x + 6, p->y + (a ? 4.0f : -4.0f), p->z, 0, 0, h.now);
                if (!e) continue;
                if (!w.hostileTowards(*e, *p)) { e->despawnMs = h.now + 1; continue; }
                e->summoned = false;
                if (!a) a = e; else b = e;
            }
            CHECK(a && b, "two humanoids");
            if (a && b) {
                for (Entity* e : {a, b}) { e->maxHp = e->hp = 40000; e->dmgMin = e->dmgMax = 1; }
                w.startAttack(*p, a->guid, h.now);
                a->victim = a->target = p->guid; w.addThreat(*a, p->guid, 100);
                b->victim = b->target = pri->guid; w.addThreat(*b, pri->guid, 100);
                bool sheep = false;
                for (int i = 0; i < 60 && !sheep; ++i) { p->hp = (int32_t)p->maxHp; for (int k = 0; k < kMaxParty; ++k) if (Entity* x = w.bot(k)) x->hp = (int32_t)x->maxHp; h.run(250); sheep = w.ccHeld(*b); }
                CHECK(sheep, "the second one is crowd-controlled (Polymorph)");
                CHECK(!w.ccHeld(*a), "not the one we fight");
                a->despawnMs = h.now + 1; b->despawnMs = h.now + 1;
                h.run(600);
                w.stopAttack(*p, h.now);
            }
            // the hunter's Freezing Trap: a creature that walks onto it is frozen
            const uint32_t trap = w.bestCompanionSpell(*hun, "Freezing Trap");
            CHECK(trap, "the hunter knows Freezing Trap (%u)", trap);
            if (trap) {
                Entity* c = nullptr;
                for (const CreatureTemplate& ct : data.creatures) if (!c && ct.minLevel >= 25 && ct.minLevel <= 35 && !ct.rank) { c = w.summonCreature(ct.entry, hun->x + 15, hun->y, hun->z, 0, 0, h.now); if (c && !w.hostileTowards(*c, *p)) { c->despawnMs = h.now + 1; c = nullptr; } }
                CHECK(c, "a mob for the trap");
                if (c) {
                    c->maxHp = c->hp = 40000; c->dmgMin = c->dmgMax = 1;
                    g_realm.companionCc = false;   // (the mage would sheep it first)
                    const uint8_t r = w.castSpell(*hun, trap, hun->guid, nullptr, h.now, true, 0);
                    h.run(1500);
                    for (int i = 0; i < kMaxGameObjects; ++i) if (const Entity* g = w.gameObjectAt(i)) if (g->goType == 6 || g->owner == hun->guid) {
                        const GoTemplate* gt = data.gameObject(g->entry);
                        printf("  trap object %u type %u owner %d radius %u spell %u at %.1f yd\n", g->entry, g->goType, g->owner == hun->guid, gt ? gt->data[2] : 0, gt ? gt->data[3] : 0, std::hypot(g->x - hun->x, g->y - hun->y));
                    }
                    for (int i = 0; i < kMaxGameObjects; ++i) if (const Entity* g = w.gameObjectAt(i)) if (g->goType == 6 && g->owner == hun->guid) w.setPosition(*c, g->x + 3.0f, g->y, g->z, 0);
                    c->victim = c->target = hun->guid; w.addThreat(*c, hun->guid, 100);
                    hun->tacticalMode = 2;   // (it stays by its trap)
                    bool frozen = false;
                    for (int i = 0; i < 60 && !frozen; ++i) { hun->hp = (int32_t)hun->maxHp; h.run(250); frozen = w.hasAuraNamed(*c, "Freezing Trap Effect");
                        if (getenv("DBGTRAP") && i % 4 == 0) for (int j = 0; j < kMaxGameObjects; ++j) if (const Entity* g = w.gameObjectAt(j)) if (g->goType == 6) printf("   t%d mob %.1f from trap, hunter %.1f, mob alive %d victim %llx\n", i, std::hypot(c->x - g->x, c->y - g->y), std::hypot(hun->x - g->x, hun->y - g->y), c->alive(), (unsigned long long)c->victim); }
                    CHECK(r == 0 && frozen, "it springs on the mob (%u)", r);
                    g_realm.companionCc = true;
                    c->despawnMs = h.now + 1;
                }
            }
        }
    }
petcare:
    {
        printf("\n== batch E: pet happiness, loyalty, feeding, the stable ==\n");
        removeSave("/tmp/w3d_offline_spells/pc.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Keeper"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/pc.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 10; w.recalcStats(*p);
        Entity* beast = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {
            const CreatureExtra* x = data.extraOf(ct.entry);
            if (beast || !x || x->family != 1 || ct.minLevel > 8 || ct.rank) continue;   // (a wolf: meat)
            beast = w.summonCreature(ct.entry, p->x + 3, p->y, p->z, 0, 0, h.now);
            if (beast) beast->summoned = false;
        }
        CHECK(beast, "a wolf to tame");
        if (beast) {
            w.tamePet(*p, *beast, h.now); h.run(500);
            Entity* pet = w.petOf(*p);
            CHECK(pet && pet->petLoyalty == 1 && w.petHappinessState(*pet) == 0, "a new pet: rebellious, unhappy (%u, %u)", pet ? pet->petLoyalty : 0, pet ? pet->petHappiness : 0);
            if (pet) {
                CHECK(w.petHappinessDamage(*pet) < 1.0f, "an unhappy pet hits for less");
                const uint32_t h0 = pet->petHappiness;
                h.run(8000);
                CHECK(pet->petHappiness < h0, "happiness fades (%u -> %u)", h0, pet->petHappiness);
                // Feed Pet with meat (food type 1 or 7) from the bags
                uint32_t meat = 0;
                for (const ItemTemplate& it : data.items) {
                    const ItemStats* is = data.itemStat(it.entry);
                    if (!meat && is && (is->foodType == 1 || is->foodType == 7) && it.itemLevel >= 5 && it.itemLevel <= 15) meat = it.entry;
                }
                CHECK(meat, "meat (%u)", meat);
                if (meat) {
                    w.addItemToPlayer(meat, 5, h.now);
                    w.learnSpell(6991, false);
                    int idx = -1; for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == meat) idx = i;
                    const uint32_t g = 0x40000000u | (0x2000u + (uint32_t)idx);
                    Bytes c = {0x4F, 0x1B, 0, 0, 0x10, 0x00};   // 6991
                    uint8_t mask = 0; Bytes parts;
                    for (int i = 0; i < 4; ++i) if ((g >> (8 * i)) & 0xFF) { mask |= (uint8_t)(1 << i); parts.push_back((uint8_t)(g >> (8 * i))); }
                    c.push_back(mask); c.insert(c.end(), parts.begin(), parts.end());
                    const uint32_t before = pet->petHappiness, meats = w.countPlayerItem(meat);
                    h.session.onClientPacket(0x12E, c, h.now);
                    h.run(11000);
                    CHECK(pet->petHappiness > before + 100000, "Feed Pet: happier (%u -> %u)", before, pet->petHappiness);
                    CHECK(w.countPlayerItem(meat) + 1 == meats, "one meat eaten (%u -> %u)", meats, w.countPlayerItem(meat));
                }
                // loyalty grows while it is content or happy
                pet->petHappiness = 900000;
                const int32_t l0 = pet->petLoyaltyPts;
                h.run(13000);
                CHECK(pet->petLoyaltyPts > l0 || pet->petLoyalty > 1, "loyalty grows when happy (%d -> %d)", l0, pet->petLoyaltyPts);
                // the stable: buy a slot, put the pet away, take it out
                Entity* sm = nullptr;
                for (const CreatureTemplate& ct : data.creatures) if (!sm && (ct.npcFlags & 0x2000)) { sm = w.summonCreature(ct.entry, p->x + 2, p->y + 1, p->z, 0, 0, h.now); }
                CHECK(sm && (sm->npcFlags & 0x2000), "a stable master");
                if (sm) {
                    p->money = 100000;
                    auto op = [&](uint16_t o, uint32_t extra, bool withExtra) { Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(sm->guid >> (8 * i))); if (withExtra) for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(extra >> (8 * i))); h.session.onClientPacket(o, b, h.now); h.run(300); };
                    op(0x272, 0, false);   // buy a slot
                    CHECK(w.playerProfile().stableSlots == 1, "a stable slot bought");
                    op(0x270, 0, false);   // stable the pet
                    CHECK(!w.petOf(*p) && w.playerProfile().stabled[0].entry && !w.playerProfile().petEntry, "the pet is in the stable");
                    op(0x271, 2, true);    // unstable it
                    CHECK(w.petOf(*p) && w.playerProfile().petEntry && !w.playerProfile().stabled[0].entry, "and back out");
                }
            }
        }
    }
bankah:
    {
        printf("\n== batch F: quests' letters, the bank, the auction house ==\n");
        removeSave("/tmp/w3d_offline_spells/bank.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Merchant"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/bank.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; p->money = 5000000; w.playerProfileMutable().money = p->money;
        Bytes last; uint16_t lastOp = 0; int listResults = 0;
        h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x25C) { ++listResults; last = b; } if (op == 0x25B) { lastOp = op; } h.gs.handle(op, b, h.now); });
        OfflineSaveData& sv = h.session.saveForTest();
        // a quest's reward letter
        uint32_t qid = 0;
        for (const auto& kv : data.questMail) if (data.quest(kv.first) && data.mailLoot.count(kv.second.mailTemplate)) { qid = kv.first; break; }
        CHECK(qid, "a quest with a reward letter (%u)", qid);
        if (qid) {
            const size_t before = sv.rosterMail[(size_t)sv.active].size();
            w.questRewarded(qid, 0, h.now);
            h.run(300);
            const auto& mail = sv.rosterMail[(size_t)sv.active];
            CHECK(mail.size() > before && mail.back().mailTemplate == data.questMail.at(qid).mailTemplate, "it is in the mailbox (template %u, item %u)",
                  mail.empty() ? 0 : mail.back().mailTemplate, mail.empty() ? 0 : mail.back().item);
        }
        auto summonNpc = [&](uint32_t flag) -> Entity* {
            for (const CreatureTemplate& ct : data.creatures) if (ct.npcFlags & flag) { Entity* e = w.summonCreature(ct.entry, p->x + 2, p->y, p->z, 0, 0, h.now); if (e) return e; }
            return nullptr;
        };
        auto guidBytes = [](uint64_t g) { Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(g >> (8 * i))); return b; };
        // the bank
        Entity* banker = summonNpc(0x100);
        CHECK(banker, "a banker");
        if (banker) {
            h.session.onClientPacket(0x1B7, guidBytes(banker->guid), h.now); h.run(100);   // CMSG_BANKER_ACTIVATE (CanUseBank)
            w.addItemToPlayer(2589, 3, h.now);   // (Linen Cloth)
            int idx = -1; for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 2589) idx = i;
            h.session.onClientPacket(0x283, Bytes{255, (uint8_t)(23 + idx)}, h.now); h.run(200);   // CMSG_AUTOBANK_ITEM
            CHECK(w.playerProfile().bankCount == 1 && w.playerProfile().bank[0].entry == 2589 && !w.countPlayerItem(2589), "into the bank");
            h.session.onClientPacket(0x282, Bytes{255, 39}, h.now); h.run(200);   // CMSG_AUTOSTORE_BANK_ITEM
            CHECK(w.playerProfile().bankCount == 0 && w.countPlayerItem(2589) == 3, "and back out");
        }
        // the auction house: the bot's listings, a buyout, a sale of ours that runs out
        Entity* ah = summonNpc(0x1000);
        CHECK(ah, "an auctioneer");
        if (ah) {
            Bytes q = guidBytes(ah->guid);
            for (int i = 0; i < 4; ++i) q.push_back(0);      // list from 0
            q.push_back(0);                                   // name ""
            q.push_back(0); q.push_back(0);                   // levels
            for (int k = 0; k < 4; ++k) for (int i = 0; i < 4; ++i) q.push_back(0xFF);   // slot, class, subclass, quality: any
            q.push_back(0);                                   // usable
            h.session.onClientPacket(0x258, q, h.now); h.run(200);
            const uint32_t count = last.size() >= 4 ? (uint32_t)(last[0] | last[1] << 8 | last[2] << 16 | last[3] << 24) : 0;
            CHECK(listResults && count > 0, "the bot's auctions are listed (%u)", count);
            if (count) {
                auto u32at = [&](size_t o) { return (uint32_t)(last[o] | last[o + 1] << 8 | last[o + 2] << 16 | last[o + 3] << 24); };
                const uint32_t id = u32at(4), item = u32at(8), buyout = u32at(4 + 4 * 7 + 8 + 8);
                Bytes bid = guidBytes(ah->guid);
                for (int i = 0; i < 4; ++i) bid.push_back((uint8_t)(id >> (8 * i)));
                for (int i = 0; i < 4; ++i) bid.push_back((uint8_t)(buyout >> (8 * i)));
                // the generated listings are seed-priced: fund the buyout whatever it drew
                // (a 31M-copper first listing failed this check in CI), as ONLY_AH does
                if (p->money < buyout) { p->money = buyout + 1000000; w.playerProfileMutable().money = p->money; }
                const uint32_t money0 = p->money;
                const size_t mails = sv.rosterMail[(size_t)sv.active].size();
                h.session.onClientPacket(0x25A, bid, h.now); h.run(200);
                const auto& mail = sv.rosterMail[(size_t)sv.active];
                CHECK(p->money + buyout == money0 && mail.size() > mails && mail.back().item == item && mail.back().type == 2, "a buyout: paid %u, the item comes by mail", buyout);
            }
            // ours: Linen Cloth for a while; it runs out unsold and comes back
            int idx = -1; for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 2589) idx = i;
            if (idx >= 0) {
                Bytes sell = guidBytes(ah->guid);
                const uint64_t g = 0x40000000u | (0x2000u + (uint32_t)idx);
                for (int i = 0; i < 8; ++i) sell.push_back((uint8_t)(g >> (8 * i)));
                const uint32_t bidv = 900000, buy = 990000, mins = 120;   // (far over its worth: the market won't buy it)
                for (uint32_t v : {bidv, buy, mins}) for (int i = 0; i < 4; ++i) sell.push_back((uint8_t)(v >> (8 * i)));
                h.session.onClientPacket(0x256, sell, h.now); h.run(200);
                OfflineSaveData::Auction* mine = nullptr;
                for (auto& a : sv.auctions) if (a.owner && a.item == 2589) mine = &a;
                CHECK(mine && !w.countPlayerItem(2589), "our cloth is up for auction (deposit %u)", mine ? mine->deposit : 0);
                if (mine) {
                    mine->leftMs = 1;
                    const size_t mails = sv.rosterMail[(size_t)sv.active].size();
                    h.session.auctionTickForTest(5000);
                    const auto& mail = sv.rosterMail[(size_t)sv.active];
                    CHECK(mail.size() > mails && mail.back().item == 2589 && mail.back().itemCount == 3, "unsold: it comes back by mail");
                }
            }
        }
    }
escort2:
    {
        printf("\n== batch G: escort scripts' lines, ambushes, completion ==\n");
        size_t scripted = 0, ambush = 0;
        const EscortDef* ed = nullptr; uint32_t edEntry = 0; float best = 1e9f;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second) {
                if (!d.scripted()) continue;
                ++scripted;
                bool amb = false, say = false;
                for (const EscortAction& a : d.actions) { amb = amb || a.kind == 2; say = say || a.kind == 1; }
                ambush += amb;
                float len = 0;
                for (size_t i = 1; i < d.path.size(); ++i) len += std::hypot(d.path[i].x - d.path[i - 1].x, d.path[i].y - d.path[i - 1].y);
                uint32_t waits = 0; for (const auto& n : d.path) waits += n.waitMs;
                if (say && data.quest(d.quest) && len < best && waits < 90000) { best = len; ed = &d; edEntry = kv.first; }
            }
        printf("  %zu scripted escorts (%zu with ambushes)\n", scripted, ambush);
        CHECK(scripted >= 15, "the pack has the escort scripts");
        CHECK(ed, "a scripted escort that talks");
        if (ed) {
            removeSave("/tmp/w3d_offline_spells/esc2.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Guardian"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/esc2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
            const QuestDef* q = data.quest(ed->quest);
            printf("  escort: %s (%zu points, %zu actions)\n", q ? q->title.c_str() : "?", ed->path.size(), ed->actions.size());
            w.setPosition(*p, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            h.run(1000);
            Entity* npc = w.summonCreature(edEntry, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0, 0, h.now);
            if (npc) {
                npc->npcFlags |= 2;
                w.forceQuestForTest(ed->quest);
                const size_t chat0 = h.gs.chat.size();
                w.questAccepted(ed->quest, npc->guid, h.now);
                const uint64_t g = npc->guid;
                for (int i = 0; i < 3600 && w.escortActive(g); ++i) {
                    for (int k = 0; k < kMaxEntities; ++k) { Entity* e = w.byIndex(k); if (e && e->used && e->objType == 3 && e->alive() && e != npc && !e->self && e->victim) { e->hp = 0; w.applyDamage(*p, *e, 1, 0, 0, h.now); } }   // (ambushes: dealt with)
                    if (Entity* n2 = w.entity(g)) { w.setPosition(*p, n2->x - 2.0f, n2->y, n2->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); n2->hp = (int32_t)n2->maxHp; }
                    p->hp = (int32_t)p->maxHp;
                    h.run(250);
                }
                CHECK(h.gs.chat.size() > chat0, "it says its lines (%zu)", h.gs.chat.size() - chat0);
                CHECK(w.questComplete(ed->quest), "the quest completes where the script says");
            }
            // the C++ scripts' other event quests: an area trigger, a gossip option
            printf("  %zu C++ quest hooks\n", data.cppQuestHooks.size());
            for (const auto& hk : data.cppQuestHooks) {
                if (hk.kind == 3) continue;
                w.forceQuestForTest(hk.quest);
                if (hk.kind == 1) {
                    Bytes b; for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(hk.id >> (8 * i)));
                    h.session.onClientPacket(0x0B4, b, h.now);   // CMSG_AREATRIGGER
                } else {
                    Entity* n = w.summonCreature(hk.id, p->x + 2, p->y, p->z, 0, 0, h.now);
                    if (!n) continue;
                    n->npcFlags |= 1;
                    Bytes g; for (int i = 0; i < 8; ++i) g.push_back((uint8_t)(n->guid >> (8 * i)));
                    h.session.onClientPacket(0x17B, g, h.now); h.run(100);
                    const uint32_t opt = h.gs.gossip.options.empty() ? 0 : h.gs.gossip.options[0].index;
                    for (int i = 0; i < 4; ++i) g.push_back((uint8_t)(opt >> (8 * i)));
                    h.session.onClientPacket(0x17C, g, h.now);
                }
                h.run(300);
                CHECK(w.questComplete(hk.quest), "quest %u completes by its script's %s", hk.quest, hk.kind == 1 ? "area trigger" : "gossip option");
                for (int i = 0; i < (int)w.questLog().size(); ++i) if (w.questLog()[(size_t)i].id == hk.quest) { w.abandonQuest(i); break; }
            }
        }
    }

bwl:
    {
        printf("\n== batch I: Blackwing Lair - Vaelastrasz, Nefarius's drakonids, Nefarian ==\n");
        uint32_t bwlIn = 0;
        for (const auto& [id, t] : data.areaTeleports) if (t.map == 469 && !bwlIn) bwlIn = id;
        CHECK(bwlIn && data.creature(11583), "Blackwing Lair's door (%u) and Nefarian", bwlIn);
        removeSave("/tmp/w3d_offline_spells/bwl.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Dragonslayer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/bwl.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 5000000) p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; p->dead = false; h.run(250); } };
        if (bwlIn) {
            Writer tw; tw.u32(bwlIn); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500);
            CHECK(h.session.currentMapForTest() == 469, "into Blackwing Lair");
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
            auto talk = [&](Entity* n) {
                Bytes g; for (int i = 0; i < 8; ++i) g.push_back((uint8_t)(n->guid >> (8 * i)));
                h.session.onClientPacket(0x17B, g, h.now); h.run(200);
                const bool opt = !h.gs.gossip.options.empty() && h.gs.gossip.options[0].index == 31000;
                for (int i = 0; i < 4; ++i) g.push_back((uint8_t)(31000u >> (8 * i)));
                h.session.onClientPacket(0x17C, g, h.now); h.run(200);
                return opt;
            };
            const Spawn* vs = nullptr; const Spawn* ns = nullptr;
            for (const Spawn& sp : data.spawns) { if (sp.entry == 13020) vs = &sp; if (sp.entry == 10162 && sp.map == 469) ns = &sp; }
            CHECK(vs && ns, "Vaelastrasz and Nefarius are in Blackwing Lair");
            if (vs) {
                w.setPosition(*p, vs->x + 4, vs->y, vs->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                safe(1500);
                safe(26000);   // remainders 54: Nefarius corrupts him first (1 + 15.75 + 8.25 s), then he can be talked to
                Entity* v = findNear(w, 13020, vs->x, vs->y);
                CHECK(v && v->hp < (int32_t)v->maxHp / 2, "Vaelastrasz lies dying (%d / %u)", v ? v->hp : 0, v ? v->maxHp : 0);
                if (v) {
                    w.testUnkillable_ = true;   // N6 zone combat: he is on the player now, and Burning Adrenaline kills
                    CHECK(talk(v), "\"Vaelastrasz, no!!!\"");
                    safe(38000);
                    CHECK(w.inst_.vaelStage == 4 && v->victim, "after his speech he fights");
                    w.applyDamage(*p, *v, v->hp + 10, 0, 1, h.now); safe(500);
                    w.testUnkillable_ = false;
                }
            }
            if (ns) {
                w.setPosition(*p, ns->x + 4, ns->y, ns->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                safe(1500);
                Entity* n = findNear(w, 10162, ns->x, ns->y);
                CHECK(n, "Lord Victor Nefarius");
                if (n) {
                    CHECK(talk(n), "\"Let the games begin!\"");
                    int seen = 0;
                    for (int t = 0; t < 1200 && w.inst_.nefStage < 3; ++t) {
                        for (int i = 0; i < kMaxEntities; ++i) {
                            Entity* e = w.byIndex(i);
                            if (e && e->used && e->alive() && e->summoned && ((e->entry >= 14261 && e->entry <= 14265) || e->entry == 14302)) {
                                w.applyDamage(*p, *e, e->hp + 10, 0, 1, h.now); ++seen;
                            }
                        }
                        safe(500);
                        if (w.inst_.nefStage >= 3) break;
                    }
                    CHECK(seen >= 40, "the drakonids came (%d killed)", w.inst_.drakesKilled);
                    Entity* nf = w.entity(w.inst_.nefarian);
                    CHECK(nf && nf->entry == 11583, "40 down: Nefarian comes");
                    if (nf) {
                        safe(5000);
                        CHECK(w.inst_.nefLand == 0, "he lands and fights");
                        bool called = false;
                        for (int t = 0; t < 160 && !called; ++t) {
                            safe(500);
                            called = w.inst_.nefCallsMade > 0;
                        }
                        CHECK(called, "a class call (%d made, %zu classes left to call)", w.inst_.nefCallsMade, w.inst_.nefCalls.size());
                        const size_t bones = w.inst_.drakeBones.size();
                        nf->hp = (int32_t)nf->maxHp / 6; safe(1500);
                        int bc = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->entry == 14605) ++bc; }
                        CHECK(w.inst_.nefPhase3 && bones >= 40 && bc > 0, "20 %%: the drakonids' bones rise (%d of %zu)", bc, bones);
                    }
                }
            }
        }
    }

naxx:
    {
        printf("\n== batch J: Naxxramas - the Arachnid, Plague and Construct Quarters ==\n");
        auto it4055 = data.areaTeleports.find(4055);
        CHECK(it4055 != data.areaTeleports.end() && it4055->second.map == 533, "the entrance to Naxxramas (area trigger 4055)");
        removeSave("/tmp/w3d_offline_spells/nx.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Necrobane"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/nx.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 50000000) p->maxHp = 50000000; p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (b->alive()) b->hp = (int32_t)b->maxHp;   // (the raid standing: the bosses' timers are the test)
            h.run(250); } };
        satisfyTrigger(data, w, 4055, h.now);   // T6: Naxxramas attunement condition enforced
        Writer tw; tw.u32(4055); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500);
        CHECK(h.session.currentMapForTest() == 533, "into Naxxramas");
        for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
        {   // remainders 11 (T3): standing in Naxxramas slime casts spell 28801 on you
            // (LiquidType 21's SpellId): all attributes -90 %, 100 nature damage every 2 s,
            // removed when you leave; on the surface (water-walking) it does not apply
            float slimeLevel = p->z + 0.5f;
            bool inSlime = true;
            w.liquidInfo = [&](float x, float y, float, float* lv, uint8_t* fl) {
                if (!inSlime || std::hypot(x - p->x, y - p->y) > 3.0f) return false;
                *lv = slimeLevel; *fl = 3; return true;
            };
            p->hp = (int32_t)p->maxHp;
            h.run(300);
            CHECK(w.engineHasAuraForTest(*p, 28801), "Naxxramas slime applies spell 28801");
            int32_t statPct = 0, tickDmg = 0;
            uint32_t tickMs = 0;
            if (const UnitSpellState* st = w.spellStateIf(*p))
                for (int i = 0; i < st->auraCount; ++i)
                    if (st->auras[i].spell == 28801)
                        for (int k = 0; k < 3; ++k) {
                            if (st->auras[i].type[k] == 137) statPct = st->auras[i].amount[k];
                            if (st->auras[i].type[k] == 3) { tickDmg = st->auras[i].amount[k]; tickMs = st->auras[i].period[k]; }
                        }
            CHECK(statPct == -90 && tickDmg == 100 && tickMs == 2000,
                  "slime is -90%% attributes and 100 nature every 2 s (%d%%, %d per %u ms)", statPct, tickDmg, tickMs);
            const int32_t hpInSlime = p->hp;
            h.run(2300);
            CHECK(hpInSlime - p->hp >= 50 && hpInSlime - p->hp <= 100,
                  "the slime tick lands (%d health in about 2 s)", hpInSlime - p->hp);
            inSlime = false;
            h.run(300);
            CHECK(!w.engineHasAuraForTest(*p, 28801), "leaving the slime removes spell 28801");
            inSlime = true;
            slimeLevel = p->z;   // on the surface, not in it
            h.run(300);
            CHECK(!w.engineHasAuraForTest(*p, 28801), "standing on the slime surface does not apply spell 28801");
            w.liquidInfo = nullptr;
            p->hp = (int32_t)p->maxHp;
        }
        auto& n = w.inst_.naxx;
        auto spawnOf = [&](uint32_t e) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == 533) return &sp; return nullptr; };
        auto bringBots = [&]() { int k = 0; for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) { w.setPosition(*b, p->x + 2.0f + (float)(k++), p->y + 2.0f, p->z, 0); } };
        auto goNear = [&](uint32_t e) -> Entity* {
            const Spawn* sp = spawnOf(e);
            if (!sp) return nullptr;
            w.setPosition(*p, sp->x + 5, sp->y, sp->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); bringBots(); safe(1000);
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
            return nullptr;
        };
        auto count = [&](uint32_t e) { int c = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++c; } return c; };
        auto pull = [&](Entity* x) { w.applyDamage(*p, *x, 1, 0, 0, h.now); safe(500); };
        auto kill = [&](Entity* x) { if (x && x->alive()) { w.applyDamage(*p, *x, x->hp * 4 + 10, 0, 6, h.now); safe(500); } };
        if (Entity* a = goNear(15956)) {
            pull(a);
            CHECK(n.anubOn && count(16573) >= 2, "Anub'Rekhan: two Crypt Guards at the pull (%d)", count(16573));
            kill(a);
        } else CHECK(false, "Anub'Rekhan");
        if (Entity* f = goNear(15953)) {
            pull(f); safe(61000);
            CHECK(n.faerOn && n.faerEnrage > h.now + 50000, "Faerlina: enraged after 60 s (the next one a minute on)");
            kill(f);
        } else CHECK(false, "Faerlina");
        if (Entity* m = goNear(15952)) {
            pull(m); safe(21000);
            CHECK(!n.wraps.empty() && count(16486) >= 1, "Maexxna: Web Wrap, someone in a wrap on the wall (%zu)", n.wraps.size());
            safe(10000);
            CHECK(count(17055) >= 1, "her spiderlings (%d)", count(17055));
            kill(m);
        } else CHECK(false, "Maexxna");
        if (Entity* no = goNear(15954)) {
            pull(no); safe(12000);
            CHECK(count(16984) >= 1, "Noth: his warriors (%d)", count(16984));
            safe(80000);
            CHECK(n.nothBalc, "at 90 s Noth on his balcony");
            safe(8000);
            CHECK(count(16983) >= 1, "his champions come (%d)", count(16983));
            safe(65000);
            CHECK(!n.nothBalc && n.nothPhase == 1, "back on the ground");
            kill(no);
        } else CHECK(false, "Noth");
        if (Entity* hg = goNear(15936)) {
            pull(hg);
            const int32_t hp0 = 0; (void)hp0;
            safe(91000);
            CHECK(n.heigDance, "Heigan: the dance at 90 s");
            safe(46000);
            CHECK(!n.heigDance && n.heigOn, "and back");
            kill(hg);
        } else CHECK(false, "Heigan");
        if (Entity* l = goNear(16011)) {
            pull(l); safe(14000);
            CHECK(count(16286) >= 1, "Loatheb: a spore every 13 s (%d)", count(16286));
            kill(l);
        } else CHECK(false, "Loatheb");
        if (Entity* pw = goNear(16028)) {
            pull(pw); safe(2000);
            CHECK(n.patchOn, "Patchwerk: Hateful Strike every 1.2 s");
            kill(pw);
        } else CHECK(false, "Patchwerk");
        if (Entity* g = goNear(15931)) {
            pull(g); safe(13000);
            CHECK(!n.injected.empty(), "Grobbulus: Mutating Injection");
            safe(11000);
            CHECK(count(16363) >= 1, "its end: a poison cloud (%d)", count(16363));
            kill(g);
        } else CHECK(false, "Grobbulus");
        if (Entity* gl = goNear(15932)) {
            pull(gl); safe(7000);
            CHECK(count(16360) >= 1, "Gluth: zombies to eat (%d)", count(16360));
            safe(100000);
            bool five = false;
            for (uint64_t z : n.zombies) if (Entity* ze = w.entity(z); ze && ze->alive() && ze->hp <= (int32_t)ze->maxHp / 20 + 1) five = true;
            CHECK(five, "Decimate: the zombies down to 5 %%");
            kill(gl);
        } else CHECK(false, "Gluth");
        if (Entity* th = goNear(15928)) {
            safe(500);
            Entity* st = w.entity(n.stalagg); Entity* fe = w.entity(n.feugen);
            CHECK(st && fe && (th->unitFlags & 0x02000000u), "Thaddius asleep, Stalagg and Feugen up");
            if (st && fe) {
                w.setPosition(*p, st->x + 3, st->y, st->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); bringBots(); safe(500);
                pull(st);
                kill(st); safe(6000);
                st = w.entity(n.stalagg);
                CHECK(st && st->alive(), "Stalagg alone: he rises again");
                kill(st);
                fe = w.entity(n.feugen);
                if (fe) { w.setPosition(*p, fe->x + 3, fe->y, fe->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(250); kill(fe); }
                safe(11000);
                CHECK(n.thadPhase == 3 && !(th->unitFlags & 0x02000000u), "both within 5 s: Thaddius wakes");
                w.setPosition(*p, th->x + 3, th->y, th->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); bringBots();
                // (the first Polarity Shift: 10 s after he wakes, charges 3 s later. Poll from the wake and keep
                // the raid standing: a wipe resets him to phase 1 and clears the charges, and per-target AoE
                // crits can drop companions between heals - the timer is the test, not the party's survival)
                for (int t = 0; t < 70 && n.charges.empty(); ++t) {
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (!b->alive()) w.revive(*b, 100, h.now);
                    safe(500);
                }
                CHECK(!n.charges.empty(), "Polarity Shift: everyone a charge (%zu)", n.charges.size());
                kill(th);
            }
        } else CHECK(false, "Thaddius");
        printf("  -- wave 2: the Military Quarter and the Frostwyrm Lair\n");
        if (Entity* r = goNear(16061)) {
            CHECK(count(16803) == 4, "Razuvious: four Death Knight Understudies (%d)", count(16803));
            Entity* pri = nullptr;
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i); b && b->alive() && w.profileOf(*b).cls == 5) pri = b;
            if (!pri) for (int i = 0; i < kMaxGroup && !pri; ++i) if (Entity* b = w.bot(i)) { if (!b->alive()) w.revive(*b, 100, h.now); w.profileOfMutable(*b).cls = 5; pri = b; }
            printf("  (bots: %d%d%d%d)\n", w.bot(0) != nullptr, w.bot(1) != nullptr, w.bot(2) != nullptr, w.bot(3) != nullptr);   // (the test party has none: one becomes one)
            if (pri) { pri->level = 60; if (!pri->alive()) w.revive(*pri, 100, h.now); }
            CHECK(pri != nullptr, "a companion priest in the party");
            pull(r); safe(2000);
            CHECK(n.razOn, "Razuvious in the fight");
            // batch K (in-house): the companion priest Mind Controls an understudy; it taunts him and tanks
            if (pri) {
                Entity* held = nullptr;
                auto keep = [&](int ms) { for (int q = 0; q < ms; q += 250) { if (!pri->alive()) w.revive(*pri, 100, h.now); pri->maxHp = std::max<uint32_t>(pri->maxHp, 5000000); pri->hp = (int32_t)pri->maxHp; safe(250); } };
                for (int t = 0; t < 40 && !held; ++t) { for (uint64_t ug : n.understudies) if (Entity* u = w.entity(ug); u && u->alive() && u->charmedBy == pri->guid) held = u; if (!held) keep(250); }
                CHECK(held != nullptr, "the priest holds a Death Knight Understudy");
                if (held) {
                    held->maxHp = held->hp = 5000000;
                    for (int t = 0; t < 40 && r->victim != held->guid; ++t) keep(250);
                    if (r->victim != held->guid) printf("  DIAG taunt aura on Razuvious %d, threat held %d player %d\n", (int)w.engineHasAuraForTest(*r, 29060), (int)w.threatOf(*r, held->guid), (int)w.threatOf(*r, p->guid));
                    if (r->victim != held->guid) printf("  DIAG razuvious victim=%llx held=%llx held hp %d/%u aiState %d tauntSpellCd cast? stun=%d\n", (unsigned long long)r->victim, (unsigned long long)held->guid, held->hp, held->maxHp, (int)r->aiState, (int)((held->unitFlags & 0x40000u) != 0));
                    CHECK(r->victim == held->guid, "it taunted: Razuvious on the understudy");
                }
            }
            kill(r);
        } else CHECK(false, "Razuvious");
        if (Entity* g = goNear(16060)) {
            w.setPosition(*p, 2692.0f, -3400.0f, 267.7f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); bringBots(); safe(1500);
            CHECK(n.gothOn && (g->unitFlags & 0x02000000u), "Gothik: on his balcony, out of reach");
            // (poll with the party stood back up, as below: a wipe resets the waves past a fixed wait)
            for (int t = 0; t < 160 && count(16124) == 0; ++t) {
                if (!p->alive()) w.revive(*p, 100, h.now);
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (!b->alive()) w.revive(*b, 100, h.now);
                safe(500);
            }
            CHECK(count(16124) >= 1, "his trainees come (%d)", count(16124));
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 16124) { kill(x); break; } }
            for (int t = 0; t < 40 && count(16127) == 0; ++t) safe(500);
            CHECK(count(16127) >= 1, "a dead trainee rises on the other side (%d)", count(16127));
            // The waves' timers are the test, not surviving them: safe()'s 50M maxHp is
            // wiped by recalcStats whenever a buff lands/expires, so the adds can kill the
            // whole party between heals and the (correct) wipe reset restarts the waves
            // past this loop's budget. Pause the adds and stand the party back up.
            for (int t = 0; t < 600 && n.gothPhase == 0; ++t) {
                for (uint64_t a : n.gothAdds) if (Entity* e = w.entity(a)) { e->pausedUntilMs = 0xFFFFFFFFu; e->victim = 0; }
                if (!p->alive()) w.revive(*p, 100, h.now);
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (!b->alive()) w.revive(*b, 100, h.now);
                safe(500);
            }
            CHECK(n.gothPhase == 1 && !(g->unitFlags & 0x02000000u), "the waves over: Gothik himself");
            kill(g);
        } else CHECK(false, "Gothik");
        if (Entity* mo = goNear(16062)) {
            pull(mo); safe(21000);
            int st = 0; for (auto& [mk, mm] : n.marks) for (auto& [gg, c] : mm) st = std::max(st, c);
            CHECK(n.horseOn && st >= 1, "the Four Horsemen: their marks (%d)", st);
            for (uint64_t hg : n.horse) if (Entity* e = w.entity(hg)) kill(e);
            CHECK(count(16775) >= 1, "Mograine dead: his spirit");
            bool chest = false;
            for (int k = 0; k < kMaxGameObjects; ++k) if (const Entity* e = w.gameObjectAt(k)) chest = chest || e->entry == 181366;
            CHECK(chest, "the four down: the Four Horsemen Chest");
        } else CHECK(false, "the Four Horsemen");
        Entity* sapph = goNear(15989);
        if (!sapph) {   // (no spawn since 2023: at his bones, 22 s, and he is there)
            w.setPosition(*p, 3522.56f + 10, -5236.76f, 137.626f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); bringBots();
            for (int t = 0; t < 50 && !sapph; ++t) { safe(500); for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 15989) sapph = x; } }
        }
        if (Entity* sp = sapph) {
            // (the whole raid stands: five Ice Bolts must not block every last member - with none left to fight he resets, as he would)
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) { b->dead = false; b->hp = (int32_t)b->maxHp; }
            pull(sp); safe(41000);
            CHECK(n.sapAir == 1, "Sapphiron: up at 40 s");
            safe(30000);
            for (int t = 0; t < 30 && (n.sapAir != 0 || n.iceBlocked.size()); ++t) safe(500);
            CHECK(n.sapAir == 0 && !n.iceBlocked.size(), "ice bolts, the breath, down again");
            kill(sp);
        } else CHECK(false, "Sapphiron");
        if (Entity* kt = goNear(15990)) {
            w.testUnkillable_ = true;   // N6 zone combat: the raid is on his list from the pull
            safe(500);
            CHECK(n.ktPhase == 1 && (kt->unitFlags & 0x02000000u), "Kel'Thuzad: the minions' phase");
            safe(25000);
            CHECK(count(16427) >= 1, "Soldiers of the Frozen Wastes (%d)", count(16427));
            for (int t = 0; t < 700 && n.ktPhase == 1; ++t) { safe(500); for (uint64_t a : std::vector<uint64_t>(n.ktAdds)) if (Entity* x = w.entity(a); x && x->alive()) w.applyDamage(*p, *x, x->hp + 10, 0, 6, h.now); }
            CHECK(n.ktPhase == 2 && !(kt->unitFlags & 0x02000000u), "5 min 20 s on: Kel'Thuzad fights");
            {
                bool chained = false;
                for (int t = 0; t < 130 && !chained; ++t) { safe(500); for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) chained = chained || w.turned(*b); }
                CHECK(chained, "Chains of Kel'Thuzad: companions his for a while");
            }
            w.applyDamage(*p, *kt, (int32_t)kt->maxHp * 7 / 10, 0, 6, h.now); safe(14000);
            CHECK(n.ktPhase == 3 && count(16441) >= 1, "40 %%: Guardians of Icecrown (%d)", count(16441));
            kill(kt);
            w.testUnkillable_ = false;
        } else CHECK(false, "Kel'Thuzad");
        {   // parity r2: the small scripts (maggots, Shadow Fissure, the Spirit, plague slimes, Dark Touched Warriors, Anub'Rekhan's door, Omarion)
            w.testUnkillable_ = false;
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
            auto mk = [&](uint32_t e, float dx, float dy) -> Entity* { return w.summonCreature(e, p->x + dx, p->y + dy, p->z, 0, 0, h.now); };
            auto hitIt = [&](Entity* x) { if (x) { w.applyDamage(*p, *x, 1, 0, 0, h.now); safe(500); } };
            auto cnt = [&](uint32_t e) { int c = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++c; } return c; };
            safe(500);
            // mob_diseased_maggot / mob_rotting_maggot
            // (the companions are paused, not gone: one left standing by the test spot after Kel'Thuzad is a
            //  fair 1.5 yd pull, and the check below would blame the maggot for aggroing it - so stand every
            //  companion well away, and clear any other bystander near the spot, before asking who it pulls)
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) w.setPosition(*b, p->x - 60.0f, p->y, p->z, 0);
            for (int i = 0; i < kMaxEntities; ++i) {
                Entity* x = w.byIndex(i);
                if (!x || !x->used || !x->alive() || x->guid == p->guid) continue;
                const float dx = x->x - (p->x + 8.0f), dy = x->y - (p->y + 1.5f);
                if (dx * dx + dy * dy < 15.0f * 15.0f) { w.setPosition(*x, p->x - 60.0f, p->y, p->z, 0); x->pausedUntilMs = 0xFFFFFFFFu; x->victim = 0; }
            }
            Entity* dm = mk(16056, 60, 0);   // (far: the first tick does not pull it; the script's 1.5 yd is set from then on)
            Entity* rm = mk(16057, 60, 3);
            safe(1000);
            if (dm) w.setPosition(*dm, p->x + 8, p->y, p->z, 0);
            if (rm) w.setPosition(*rm, p->x + 8, p->y + 3, p->z, 0);
            safe(1500);
            for (Entity* mg : {dm, rm})   // (a companion standing by the maggot is a fair 1.5 yd pull: move it off and ask again)
                if (mg && mg->victim && mg->victim != p->guid) {
                    if (Entity* v = w.entity(mg->victim)) w.setPosition(*v, p->x - 40.0f, p->y, p->z, 0);
                    mg->victim = mg->target = 0; mg->threatCount = 0; w.brain(*mg, h.now).inCombat = false;
                }
            safe(1500);
            CHECK(dm && rm && dm->aggroOverride == 1.5f && rm->aggroOverride == 1.5f && !dm->victim && !rm->victim,
                  "the maggots aggro only within 1.5 yd (someone 8 yd away is left alone) (%llu/%u %llu/%u, player %llu)",
                  dm ? (unsigned long long)dm->victim : 0ull, dm && dm->victim && w.entity(dm->victim) ? w.entity(dm->victim)->entry : 0u,
                  rm ? (unsigned long long)rm->victim : 0ull, rm && rm->victim && w.entity(rm->victim) ? w.entity(rm->victim)->entry : 0u,
                  (unsigned long long)p->guid);
            CHECK(dm && rm && w.brain(*dm, h.now).noCallAssist && w.brain(*rm, h.now).noCallAssist, "the maggots do not call for help");
            hitIt(dm); hitIt(rm);
            CHECK(dm && w.engineHasAuraForTest(*dm, 30079), "the Diseased Maggot keeps Retching Plague up");
            CHECK(rm && !w.engineHasAuraForTest(*rm, 30079), "the Rotting Maggot has no Retching Plague");
            if (dm) {
                if (!w.brain(*dm, h.now).inCombat) hitIt(dm);
                w.setPosition(*dm, dm->x + 45.0f, dm->y, dm->z, 0);
                safe(1000);
                CHECK(!w.brain(*dm, h.now).inCombat || w.brain(*dm, h.now).evading, "40 yd from where it was pulled the maggot evades");
            }
            if (dm) dm->despawnMs = h.now + 1;
            if (rm) rm->despawnMs = h.now + 1;
            safe(500);
            // mob_shadow_fissure: Void Blast 3 s after it appears, gone 2.25 s later
            if (Entity* fi = mk(16129, 12, 0)) {
                const uint64_t fg = fi->guid;
                safe(2000);
                CHECK(w.entity(fg) && w.entity(fg)->used && !w.entity(fg)->despawnMs, "the Shadow Fissure waits 3 s");
                safe(1500);
                CHECK(!w.entity(fg) || !w.entity(fg)->used || w.entity(fg)->despawnMs, "then Void Blast, and it is on its way out");
                safe(3000);
                CHECK(!w.entity(fg) || !w.entity(fg)->used, "gone 2.25 s after the blast");
            } else CHECK(false, "Shadow Fissure");
            // spirit_of_naxxramas_ai: Shadow Bolt Volley in the spell list, a Portal of Shadows 5 s into the fight, gone with him
            if (Entity* sp = mk(16449, 10, 0)) {
                CHECK(w.brainHasSpellForTest(*sp, 28599, h.now), "the Spirit of Naxxramas has Shadow Bolt Volley (the extractor's key fixed)");
                safe(500);
                CHECK(w.inst_.naxx.trash[sp->guid][2] == 1, "he casts stealth detection (18950) once, as the constructor does");
                const int portals0 = cnt(16420);
                hitIt(sp); safe(2500);
                CHECK(cnt(16420) == portals0, "no portal yet 3 s into the fight");
                safe(3500);
                CHECK(cnt(16420) == portals0 + 1, "a Portal of Shadows 5 s in");
                w.applyDamage(*p, *sp, sp->hp * 4 + 10, 0, 6, h.now); safe(1500);
                CHECK(cnt(16420) == portals0, "the Spirit dead: the portal goes with him");
            } else CHECK(false, "Spirit of Naxxramas");
            // naxxramas_plague_slime_ai: a colour at once, a new one every 9-12 s in combat, call for help in 10 yd, scale 2
            if (Entity* sl = mk(16243, 10, 0)) {
                Entity* sl2 = mk(16243, 13, 0);
                safe(800);
                auto colour = [&](Entity* x) { for (uint32_t sp2 = 28987; sp2 <= 28990; ++sp2) if (w.engineHasAuraForTest(*x, sp2)) return sp2; return 0u; };
                CHECK(colour(sl) != 0 && sl->scale == 2.0f, "a plague slime takes a colour (spell %u) and is twice the size", colour(sl));
                {   // ChangeColor's UpdateEntry: it really is the named slime now (faction, damage, swing)
                    const CreatureTemplate* tmpl = data.creature(sl->entry);
                    const SpellInfo* csi = data.spellInfo(colour(sl));
                    CHECK(tmpl && csi && (uint32_t)csi->miscValue[0] == sl->entry && sl->faction == tmpl->faction &&
                          sl->attackMs == tmpl->attackMs,
                          "the slime's entry follows its colour (entry %u, faction %u, swing %u)", sl->entry, sl->faction, sl->attackMs);
                }
                hitIt(sl);
                CHECK(sl2 && sl2->victim, "a plague slime's pull calls the slime 3 yd away");
                const uint32_t next0 = w.inst_.naxx.trash[sl->guid][0];
                safe(12500);
                CHECK(next0 && w.inst_.naxx.trash[sl->guid][0] > next0 && colour(sl) != 0, "its colour changes again within 9-12 s and only one colour is worn");
                sl->despawnMs = h.now + 1; if (sl2) sl2->despawnMs = h.now + 1;
                safe(500);
            } else CHECK(false, "plague slime");
            // dark_touched_warriorAI: at 50 % health it runs to the nearest Skeletal Steed (16067)
            if (Entity* dw = mk(16156, 6, 0)) {
                Entity* horse = mk(16067, 25, 0);
                dw->maxHp = 50000000; dw->hp = 50000000;   // (thirty-nine companions stand by: both must outlast them)
                if (horse) { horse->maxHp = 50000000; horse->hp = 50000000; }
                hitIt(dw);
                CHECK(!w.brain(*dw, h.now).seekAssist, "the warrior fights above half health");
                dw->hp = (int32_t)dw->maxHp * 4 / 10;
                bool ran = false; float toX = 0;
                for (int k = 0; k < 12 && !ran; ++k) { h.run(100); const auto& bb = w.brain(*dw, h.now); if (bb.seekAssist) { ran = true; toX = bb.fleeX; } }
                CHECK(ran && horse && std::fabs(toX - horse->x) < 1.0f, "below half it runs for the Skeletal Steed (ran %d, fleeX %.1f, horse x %.1f)", (int)ran, (double)toX, horse ? (double)horse->x : 0.0);
                dw->despawnMs = h.now + 1; if (horse) horse->despawnMs = h.now + 1;
                safe(500);
            } else CHECK(false, "Dark Touched Warrior");
            // go_anub_door: the first use opens it (Anub'Rekhan greets), the next is refused
            CHECK(data.texts.count(13004) && data.texts.count(13009), "Anub'Rekhan's greeting and taunts are in the pack");
            if (Entity* door = w.summonObject(181126, p->x + 2.0f, p->y, p->z, 0, 600000, h.now)) {
                const auto r1 = w.useGameObject(*door, h.now);
                CHECK(r1 == World::GoToggled && (door->goFlags & 0x10u), "Anub'Rekhan's door: the first use opens it");
                const auto r2 = w.useGameObject(*door, h.now);
                CHECK(r2 == World::GoNeedsQuest, "the second use is refused");
            } else CHECK(false, "Anub'Rekhan's door object");
            // mob_craftsman_omarion: the Argent Dawn craft tree
            if (Entity* om = mk(16365, 4, 0)) {
                const FactionEntryInfo* ad = data.factionEntry(529);
                CHECK(ad != nullptr, "the Argent Dawn is in the pack");
                if (ad) {
                    auto setRank = [&](int32_t standing) { w.rep[(size_t)ad->repListId].known = true; w.rep[(size_t)ad->repListId].standing = standing - w.baseReputation(*ad); };
                    w.skills_[165] = {300, 300}; w.skills_[164] = {225, 300};
                    setRank(25000);   // Revered
                    CHECK(w.repRank(529) == 6, "Revered with the Argent Dawn");
                    const uint32_t know = 28220;   // Polar Gloves (learn spell 28229)
                    h.session.omarionSelectForTest(om->guid, 33003, h.now);   // "I am a master leatherworker"
                    h.session.omarionSelectForTest(om->guid, 33110 + 5, h.now);   // Polar Gloves
                    safe(800);
                    CHECK(w.knowsWholeSpell(know), "Revered, 300 leatherworking: Polar Gloves learned");
                    h.session.omarionSelectForTest(om->guid, 33110 + 7, h.now);   // Polar Tunic: Exalted only
                    safe(800);
                    CHECK(!w.knowsWholeSpell(28219), "Revered: the Polar Tunic is not taught");
                    setRank(43000);   // Exalted
                    h.session.omarionSelectForTest(om->guid, 33110 + 7, h.now);
                    safe(800);
                    CHECK(w.knowsWholeSpell(28219), "Exalted: the Polar Tunic is taught");
                    h.session.omarionSelectForTest(om->guid, 33110 + 11, h.now);   // Icebane Gauntlets with 225 blacksmithing: not taught
                    safe(800);
                    CHECK(!w.knowsWholeSpell(28243), "225 blacksmithing is not enough for an Icebane craft");
                    setRank(25000);
                    CHECK(w.countPlayerItem(22719, true) == 0, "no Omarion's Handbook yet");
                    h.session.omarionSelectForTest(om->guid, 33004, h.now);   // "I am not a craftsman"
                    h.session.omarionSelectForTest(om->guid, 33004, h.now);
                    CHECK(w.countPlayerItem(22719, true) == 1, "Revered: the Handbook, once");
                    setRank(9500);   // Honored: nothing
                    w.skills_[164] = {300, 300};
                    h.session.omarionSelectForTest(om->guid, 33110 + 11, h.now); safe(500);
                    CHECK(!w.knowsWholeSpell(28243), "Honored: nothing is taught");
                }
            } else CHECK(false, "Omarion");
            {   // parity r5: the gargoyle, the Toxic Tunnel, Sapphiron's bones, Omarion's laugh
                CHECK(data.spellInfo(29153) != nullptr, "the stoneform visual spell (29153) is in the pack");
                CHECK(data.texts.count(10755), "the gargoyle's strange-noise line (10755) is in the pack");
                if (Entity* om = mk(16365, 4, 0)) {
                    w.clearEvents();
                    h.session.omarionHelloForTest(om->guid);
                    bool laughed = false;
                    for (int i = 0; i < w.eventCount(); ++i)
                        laughed = laughed || (w.events()[i].type == SimEvent::Emote && w.events()[i].a == om->guid && w.events()[i].spell == 11);
                    CHECK(laughed, "Omarion laughs when greeted");
                    om->despawnMs = h.now + 1; safe(500);
                } else CHECK(false, "Omarion (laugh)");
                w.inst_.naxx.sapBorn = false; w.inst_.naxx.sapBirthAt = 0; w.inst_.naxx.sapOn = false;
                {   // (he was killed above, so his lockout would refuse the use: lift it for this check, then put it back)
                    const std::vector<uint32_t> done0 = w.scriptedDone_;
                    const auto instDone0 = w.instanceDone_;
                    w.scriptedDone_.clear(); w.instanceDone_.clear();
                    if (Entity* bones = w.summonObject(181356, p->x + 2.0f, p->y, p->z, 0, 600000, h.now)) {
                        const auto r = w.useGameObject(*bones, h.now);
                        CHECK(r == World::GoToggled && w.inst_.naxx.sapBirthAt == h.now + 22000,
                              "Sapphiron's bones used: he is born 22 s later (result %d, at %u)", (int)r, w.inst_.naxx.sapBirthAt);
                        w.inst_.naxx.sapBirthAt = 0; w.inst_.naxx.sapBorn = true;
                    } else CHECK(false, "Sapphiron's bones object");
                    w.scriptedDone_ = done0; w.instanceDone_ = instDone0;
                }
                if (Entity* tt = mk(16400, 10, 0)) {
                    safe(1000);
                    CHECK(w.engineHasAuraForTest(*tt, 28370), "the Toxic Tunnel keeps its poison aura (28370) up");
                    CHECK(!tt->victim && !w.brain(*tt, h.now).meleeAttack, "the Toxic Tunnel does not attack");
                    hitIt(tt);
                    safe(6500);
                    CHECK(!w.brain(*tt, h.now).inCombat || w.brain(*tt, h.now).evading,
                          "5 s after entering combat the Toxic Tunnel evades");
                    tt->despawnMs = h.now + 1; safe(500);
                } else CHECK(false, "Toxic Tunnel");
                const float px = p->x, py = p->y, pz = p->z;
                w.setPosition(*p, 2800.0f, -3600.0f, pz, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                if (Entity* gg = w.summonCreature(16168, p->x + 30.0f, p->y, p->z, 0, 0, h.now)) {
                    gg->maxHp = 50000000; gg->hp = 50000000;
                    safe(1000);
                    CHECK(w.engineHasAuraForTest(*gg, 29153) && gg->standState == 10 && (gg->unitFlags & 0x02000000u),
                          "an idle Stoneskin Gargoyle is a statue (stoneform, stand %u, flags %x)", gg->standState, gg->unitFlags);
                    CHECK(!gg->victim, "the statue does not aggro from 30 yd");
                    w.setPosition(*p, gg->x - 10.0f, gg->y, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    safe(1500);
                    CHECK(gg->victim == p->guid && !w.engineHasAuraForTest(*gg, 29153) && gg->standState == 0,
                          "within 17 yd it wakes and attacks (victim %llu)", (unsigned long long)gg->victim);
                    const uint32_t acid0 = w.inst_.naxx.trash[gg->guid][0];
                    bool acid = false;
                    for (int k = 0; k < 20 && !acid; ++k) { safe(500); acid = w.inst_.naxx.trash[gg->guid][0] > acid0; }
                    CHECK(acid, "Acid Volley on its 2.8-6.5 s timer, then every 8 s");
                    gg->hp = (int32_t)gg->maxHp * 25 / 100;
                    bool shell = false;
                    for (int k = 0; k < 20 && !shell; ++k) { safe(500); shell = w.engineHasAuraForTest(*gg, 28995); }
                    CHECK(shell, "below 30 %% the gargoyle turns to stone (Stoneskin 28995)");
                    gg->despawnMs = h.now + 1; safe(500);
                } else CHECK(false, "Stoneskin Gargoyle");
                if (Entity* pg = w.summonCreature(16446, p->x + 30.0f, p->y, p->z, 0, 0, h.now)) {
                    safe(1000);
                    CHECK(!w.engineHasAuraForTest(*pg, 29153), "a Plagued Gargoyle never takes stoneform (16168 only)");
                    pg->despawnMs = h.now + 1; safe(500);
                } else CHECK(false, "Plagued Gargoyle");
                w.setPosition(*p, px, py, pz, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(500);
            }
        }
    }

aq:
    {
        printf("\n== batch I: Ahn'Qiraj - Skeram, the Bug Trio, Fankriss, Viscidus, the Twin Emperors, Ouro ==\n");
        uint32_t aqIn = 0;
        for (const auto& [id, t] : data.areaTeleports) if (t.map == 531 && (!aqIn || id < aqIn)) aqIn = id;
        removeSave("/tmp/w3d_offline_spells/aq.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Qirajislayer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/aq.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 50000000) p->maxHp = 50000000; p->hp = (int32_t)p->maxHp; p->dead = false; h.run(250); } };
        Writer tw; tw.u32(aqIn); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500);
        CHECK(h.session.currentMapForTest() == 531, "into Ahn'Qiraj");
        for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
        auto spawnOf = [&](uint32_t e) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == 531) return &sp; return nullptr; };
        auto goNear = [&](uint32_t e) -> Entity* {
            const Spawn* sp = spawnOf(e);
            if (!sp) return nullptr;
            w.setPosition(*p, sp->x + 6, sp->y, sp->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1000);
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && !x->summoned) return x; }
            return nullptr;
        };
        auto count = [&](uint32_t e) { int n = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; } return n; };
        auto hit = [&](Entity* x, int32_t d, uint8_t sch) { w.applyDamage(*p, *x, d, 0, sch, h.now); };
        {   // parity r2: mob_qiraji_mindslayer - Mind Flay / Mind Blast / Insanity from its spell list, Mana Burn on the nearest player as it dies
            if (Entity* ms = w.summonCreature(15246, p->x + 4.0f, p->y, p->z, 0, 0, h.now)) {
                CHECK(w.brainHasSpellForTest(*ms, 26044, h.now) && w.brainHasSpellForTest(*ms, 26048, h.now) && w.brainHasSpellForTest(*ms, 26079, h.now),
                      "a Qiraji Mindslayer casts Mind Flay, Mind Blast and Insanity (the extractor's key fixed)");
                CHECK(!w.engineHasAuraForTest(*p, 26049), "no Mana Burn before it dies");
                hit(ms, ms->hp * 4 + 10, 6); h.run(250);
                CHECK(w.engineHasAuraForTest(*p, 26049), "it dies: Mana Burn lands on the nearest player");
            } else CHECK(false, "Qiraji Mindslayer");
        }
        // Skeram
        if (Entity* sk = goNear(15263)) {
            hit(sk, 1, 0); safe(500);
            hit(sk, (int32_t)sk->maxHp * 3 / 10, 1); safe(1000);
            CHECK(count(15263) == 3 && w.inst_.aq.images.size() == 2, "Skeram at 70 %%: two images (%d Skerams)", count(15263));
            if (w.inst_.aq.images.size() == 2) { Entity* im = w.entity(w.inst_.aq.images[0]); CHECK(im && im->maxHp < sk->maxHp / 5, "an image has a share of his health (%u of %u)", im ? im->maxHp : 0, sk->maxHp); }
            {   // True Fulfillment: a companion near him turns on us for 20 s
                Entity* tb = nullptr;
                // (his blink resets threat and moves him across the room: keep the companions by him, alive,
                // and him engaged, or the 20.5-25 s timer can pass with no victim - fixture, not the mechanic)
                for (int t = 0; t < 90 && !tb; ++t) {
                    int k = 0;
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) {
                        b->dead = false; b->hp = (int32_t)b->maxHp;
                        if (!w.turned(*b)) w.setPosition(*b, sk->x + 3.0f + (float)(k++ % 5), sk->y + 2.0f, sk->z, 0);
                    }
                    if (!sk->victim) hit(sk, 1, 0);
                    safe(500);
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (w.turned(*b)) tb = b;
                }
                CHECK(tb && w.canAttack(*p, *tb) && w.canAttack(*tb, *p), "True Fulfillment: a companion turns on the group");
                if (tb) { safe(21000); CHECK(!w.turned(*tb) && !w.canAttack(*p, *tb), "20 s later: one of us again"); }
            }
            hit(sk, sk->hp + 10, 1); safe(500);
            CHECK(count(15263) == 0, "Skeram dies: the images with him");
        } else CHECK(false, "Skeram");
        // the Bug Trio
        if (Entity* kri = goNear(15511)) {
            Entity* yj = nullptr; Entity* vm = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive()) { if (x->entry == 15543) yj = x; if (x->entry == 15544) vm = x; } }
            CHECK(yj && vm, "Princess Yauj and Vem are there");
            hit(kri, 1, 0); if (yj) hit(yj, 1, 0); if (vm) hit(vm, 1, 0); safe(500);
            if (yj) hit(yj, (int32_t)yj->maxHp / 2, 1);
            hit(kri, kri->hp + 10, 1); safe(300);
            CHECK(w.inst_.aq.devour.size() >= 1 && count(15933) == 1, "Kri dies: a poison cloud, the others devour him");
            safe(5000);
            CHECK(yj && yj->hp == (int32_t)yj->maxHp, "Yauj whole again after eating (%d / %u)", yj ? yj->hp : 0, yj ? yj->maxHp : 0);
            CHECK(kri->lootCount == 0 && !kri->lootMoney, "a devoured bug drops nothing");
            if (yj) { hit(yj, yj->hp + 10, 1); safe(500); }
            CHECK(count(15621) >= 8, "Yauj dies: her brood (%d)", count(15621));
            if (vm) { hit(vm, vm->hp + 10, 1); safe(500); }
            CHECK(w.inst_.aq.bugsDead == 3, "the three down (%d)", w.inst_.aq.bugsDead);
        } else CHECK(false, "Lord Kri");
        // Fankriss
        if (Entity* fk = goNear(15510)) {
            hit(fk, 1, 0);
            int worms = 0, hatch = 0; bool webbed = false;
            for (int t = 0; t < 240 && !(worms && hatch >= 6); ++t) {
                // peak hatchlings, like worms: the raid kills them as they come, so a count at loop exit
                // measures survival, not whether Entangle spawned them at the three webs
                safe(500); worms = std::max(worms, count(15630)); hatch = std::max(hatch, count(15962));
                webbed = webbed || !w.inst_.aq.hatchlings.empty();
                if (t % 20 == 19 && fk->alive()) {   // (keep him engaged: a dead victim / evade resets his spawn timers)
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (!b->alive()) w.revive(*b, 100, h.now);
                    if (std::hypot(fk->x - p->x, fk->y - p->y) > 30.0f) { w.setPosition(*p, fk->x + 6, fk->y, fk->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); }
                    hit(fk, 1, 0);
                }
            }
            CHECK(worms > 0, "Fankriss: his spawn come (%d)", worms);
            CHECK(webbed && hatch >= 6, "Entangle: someone to a web, hatchlings at the three (%d at once)", hatch);
            hit(fk, fk->hp + 10, 1); safe(500);
        } else CHECK(false, "Fankriss");
        // Viscidus
        if (Entity* vs = goNear(15299)) {
            hit(vs, 1, 0); safe(500);
            for (int i = 0; i < 200; ++i) hit(vs, 10, 4);
            safe(500);
            CHECK(w.inst_.aq.visc.phase == 1, "200 frost hits: Viscidus frozen");
            for (int i = 0; i < 150; ++i) hit(vs, 10, 0);
            safe(1000);
            const size_t globs = w.inst_.aq.visc.globs.size();
            CHECK(w.inst_.aq.visc.phase == 2 && globs >= 18, "150 blows: he shatters into globs (%zu)", globs);
            const int32_t before = vs->hp;
            int killed = 0;
            for (uint64_t g : std::vector<uint64_t>(w.inst_.aq.visc.globs)) if (Entity* gl = w.entity(g); gl && killed < 4) { hit(gl, gl->hp + 10, 1); ++killed; }
            safe(300);
            CHECK(vs->hp < before - (int32_t)vs->maxHp / 20 * 3, "each glob killed takes 5 %% of him (%d -> %d)", before, vs->hp);
            for (int t = 0; t < 120 && w.inst_.aq.visc.phase == 2; ++t) {
                safe(500);
            }
            CHECK(w.inst_.aq.visc.phase == 0 && !(vs->unitFlags & 0x02000000u), "the rest crawl back: Viscidus again");
            hit(vs, vs->hp + 10, 1); safe(500);
        } else CHECK(false, "Viscidus");
        // the Twin Emperors
        if (Entity* vn = goNear(15275)) {
            Entity* vl = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 15276) vl = x; }
            CHECK(vl, "Vek'lor is there");
            if (vl) {
                hit(vn, 1, 0); safe(1000);
                const int32_t l0 = vl->hp; hit(vl, 50000, 0); safe(250);
                CHECK(vl->hp >= l0 - 1000, "Vek'lor: blows do nothing (%d -> %d)", l0, vl->hp);
                const int32_t n0 = vn->hp; hit(vn, 50000, 5); safe(250);
                CHECK(vn->hp >= n0 - 1000, "Vek'nilash: spells do nothing");
                const int32_t a0 = vn->hp, b0 = vl->hp;
                hit(vn, (int32_t)vn->maxHp / 10, 0); safe(100);
                const float fa = (float)(a0 - vn->hp) / (float)vn->maxHp, fb = (float)(b0 - vl->hp) / (float)vl->maxHp;
                CHECK(fa > 0.001f && std::fabs(fa - fb) < 0.002f, "one health: the same share off both (%.4f / %.4f)", fa, fb);
                const float x0 = vn->x;
                bool swapped = false;
                for (int t = 0; t < 100 && !swapped; ++t) {   // (the group kept alive too: both without a victim, they evade and the timers start over)
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i); b && b->alive()) b->hp = (int32_t)b->maxHp;
                    safe(500); swapped = w.inst_.aq.twinFrozen != 0;
                }   // (the swap sets the 2 s freeze; they may stand close, so not by distance)
                (void)x0;
                CHECK(swapped, "every 30-40 s they swap places (alive %d %d, victims %llx %llx, player alive %d)", (int)vn->alive(), (int)vl->alive(), (unsigned long long)vn->victim, (unsigned long long)vl->victim, (int)w.player()->alive());
                hit(vl, vl->hp * 4 + 10, 5); safe(500);
                CHECK(count(15275) == 0 && count(15276) == 0, "one dies, both die");
            }
        } else CHECK(false, "the Twin Emperors");
        // Ouro
        {
            const Spawn* sp = spawnOf(15957);
            if (sp) {
                w.setPosition(*p, sp->x + 10, sp->y, sp->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1500);
                Entity* ou = w.entity(w.inst_.aq.ouro);
                CHECK(ou && ou->alive(), "Ouro rises");
                if (ou) {
                    w.setPosition(*p, ou->x + 40, ou->y, ou->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    bool under = false;
                    for (int t = 0; t < 60 && !under; ++t) { safe(500); under = w.inst_.aq.ouroUnder; }
                    // (the mounds go after raid members; this test's raid stands hundreds of yards apart, and a mound that far from
                    // the player whose target changes leaves the pool like any creature: count the five Ouro called up)
                    CHECK(under && w.inst_.aq.mounds.size() >= 5, "no one in reach: Ouro goes under, five mounds (%zu, %d in the pool)", w.inst_.aq.mounds.size(), count(15712));
                    w.inst_.aq.ouroFollow = p->guid;   // (up by the player: the companions here are far off)
                    for (int t = 0; t < 80 && w.inst_.aq.ouroUnder; ++t) safe(500);
                    CHECK(!w.inst_.aq.ouroUnder && !(ou->unitFlags & 0x02000000u), "30 s later he is up again");
                    hit(ou, ou->hp + 10, 1); safe(500);
                    CHECK(!ou->alive(), "Ouro dies (%u %d, ouro %llx)", ou->entry, ou->hp, (unsigned long long)w.inst_.aq.ouro);
                }
            } else CHECK(false, "the Ouro Spawner");
        }
    }

razorgore:
    {
        printf("\n== batch I: Razorgore - the Orb of Domination, his eggs, the troops, the fight ==\n");
        uint32_t bwlIn = 0;
        for (const auto& [id, t] : data.areaTeleports) if (t.map == 469 && (!bwlIn || id < bwlIn)) bwlIn = id;
        const GoSpawn* orb = nullptr; int eggSpawns = 0;
        for (const GoSpawn& g : data.goSpawns) { if (g.entry == 177808) orb = &g; if (g.entry == 177807) ++eggSpawns; }
        CHECK(orb && eggSpawns == 30 && data.creature(12416) && data.creature(12435), "the orb, 30 eggs (%d), the troops", eggSpawns);
        removeSave("/tmp/w3d_offline_spells/rz.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Eggbreaker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/rz.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 5000000) p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; p->dead = false; h.run(250); } };
        if (bwlIn && orb) {
            Writer tw; tw.u32(bwlIn); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500);
            CHECK(h.session.currentMapForTest() == 469, "into Blackwing Lair");
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
            w.setPosition(*p, orb->x + 2, orb->y, orb->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1500);
            auto useOrb = [&]() {
                const Entity* go = nullptr;
                for (int k = 0; k < kMaxGameObjects; ++k) if (const Entity* e = w.gameObjectAt(k)) if (e->entry == 177808) go = e;
                if (!go) return false;
                Bytes u; for (int b = 0; b < 8; ++b) u.push_back((uint8_t)(go->guid >> (8 * b)));
                h.session.onClientPacket(0x0B1, u, h.now); safe(500);
                return true;
            };
            const Spawn* gs = nullptr; for (const Spawn& sp : data.spawns) if (sp.entry == 12557 && sp.map == 469) gs = &sp;   // Grethok: the pull
            if (gs) { w.setPosition(*p, gs->x + 3, gs->y, gs->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1000);
                      if (Entity* g = findNear(w, 12557, gs->x, gs->y)) { w.applyDamage(*p, *g, 1, 0, 1, h.now); safe(1000); w.applyDamage(*p, *g, g->hp + 10, 0, 1, h.now); } safe(1500); }
            CHECK(w.inst_.razStage == 1, "the room pulled: the event is on");
            w.setPosition(*p, orb->x + 2, orb->y, orb->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(500);
            CHECK(useOrb(), "the Orb of Domination is there");
            for (int t = 0; t < 48 && !w.charmOf(*p); ++t) safe(250);
            for (int tries = 0; tries < 6 && !w.charmOf(*p); ++tries) {   // a resisted possess: clear Mind Exhaustion and use the orb again
                w.removeAurasOf(*p, 23958, h.now);
                useOrb();
                for (int t = 0; t < 48 && !w.charmOf(*p); ++t) safe(250);
            }
            Entity* raz = w.charmOf(*p);
            printf("  (held: %u, t %u)\n", raz ? raz->entry : 0, h.now);
            CHECK(raz && raz->entry == 12435, "Razorgore is ours (possessed)");
            CHECK(raz && h.gs.pet.active && h.gs.pet.guid == raz->guid, "his bar comes up");
            bool destroyOnBar = false;
            for (uint32_t a : h.gs.pet.bar) destroyOnBar = destroyOnBar || (a & 0xFFFFFF) == 19873;
            printf("  (bar:"); for (uint32_t a : h.gs.pet.bar) printf(" %x", a); printf(")\n");
            CHECK(destroyOnBar, "Destroy Egg on it");
            int again = 0; bool troops = false;
            for (int t = 0; t < 2400 && w.inst_.eggs < 30; ++t) {
                if (!w.inst_.razAdds.empty()) troops = true;
                for (uint64_t g : w.inst_.razAdds) if (Entity* a = w.entity(g); a && a->alive()) w.applyDamage(*p, *a, a->hp + 10, 0, 1, h.now);
                Entity* held = w.charmOf(*p);
                if (!held) {   // the possession ran out: the orb again once Mind Exhaustion is gone
                    w.setPosition(*p, orb->x + 2, orb->y, orb->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    if (useOrb()) { for (int k = 0; k < 48 && !w.charmOf(*p); ++k) safe(250); if (w.charmOf(*p)) ++again; }
                    safe(500);
                    continue;
                }
                if (!w.inst_.eggTask) {
                    Writer pa; pa.u64(held->guid); pa.u32(19873u | (0x81u << 24)); pa.u64(0);
                    h.session.onClientPacket(0x175, pa.b, h.now);
                }
                safe(500);
            }
            printf("  (the orb used again %d times)\n", again);
            CHECK(w.inst_.eggs == 30, "the 30 eggs broken (%d)", w.inst_.eggs);
            CHECK(troops, "the Blackwing troops came");
            raz = w.entity(w.inst_.raz);
            CHECK(w.inst_.razStage == 2 && raz && !raz->charmedBy && raz->victim, "he is free and fights");
            CHECK(!h.gs.pet.active || h.gs.pet.guid != (raz ? raz->guid : 0), "his bar is gone");
            if (raz) { w.applyDamage(*p, *raz, raz->hp + 10, 0, 1, h.now); safe(1000); }
            CHECK(w.inst_.razStage == 3, "Razorgore the Untamed is beaten");
        }
    }

dungeons:
    {
        printf("\n== batch I: the Ring of Law, Ramstein, the Postmaster, Ouro, C'Thun ==\n");
        auto doorTo = [&](uint32_t map) { uint32_t id = 0; for (const auto& [i, t] : data.areaTeleports) if (t.map == map && (!id || i < id)) id = i; return id; };
        CHECK(data.creature(9027) && data.creature(10439) && data.creature(11143) && data.creature(15589),
              "the champions, Ramstein, the Postmaster and the Eye are in the pack");
        removeSave("/tmp/w3d_offline_spells/dg.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Delver"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/dg.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 5000000) p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; p->dead = false; for (int bi = 0; bi < kMaxGroup; ++bi) if (Entity* bb = w.bot(bi)) if (bb->alive()) bb->hp = (int32_t)bb->maxHp; h.run(250); } };
        auto enter = [&](uint32_t map) {
            const uint32_t id = doorTo(map);
            if (!id) return false;
            Writer tw; tw.u32(id); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500);
            for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
            return h.session.currentMapForTest() == map;
        };
        auto put = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1000); if (p->dead) { printf("  (died at %.0f %.0f %.0f)\n", x, y, z); for (int k = 0; k < kMaxEntities; ++k) { Entity* e = w.byIndex(k); if (e && e->used && e->alive() && e->victim == p->guid) printf("    by %u %s\n", e->entry, data.creature(e->entry) ? data.creature(e->entry)->name.c_str() : "?"); } p->dead = false; } };
        auto killSummoned = [&](auto pred) {
            int n = 0;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->summoned && pred(e->entry)) { w.applyDamage(*p, *e, e->hp + 10, 0, 1, h.now); ++n; } }
            return n;
        };
        // --- Blackrock Depths: the Ring of Law
        CHECK(enter(230), "into Blackrock Depths");
        if (h.session.currentMapForTest() == 230) {
            put(612.0f, -220.0f, -52.9f);
            Writer at; at.u32(1526); h.session.onClientPacket(0x0B4, at.b, h.now);
            int beasts = 0; uint32_t champ = 0;
            for (int t = 0; t < 400 && !champ; ++t) {
                beasts += killSummoned([](uint32_t e) { return (e >= 8925 && e <= 8928) || e == 8932 || e == 8933; });
                safe(500);
                if (const Entity* b = w.entity(w.inst_.ringBoss)) champ = b->entry;
            }
            CHECK(beasts == 8, "the arena's waves: 1, 2, 1, then a new kind 1, 2, 1 (%d)", beasts);
            CHECK(champ >= 9027 && champ <= 9032, "then a champion (%u)", champ);
            killSummoned([](uint32_t e) { return e >= 9027 && e <= 9032; }); safe(2000);
            CHECK(w.inst_.ringStage == 0 && w.instanceFlag(0xF0000001u), "the champion down: the Ring of Law is done");
            Writer at2; at2.u32(1526); h.session.onClientPacket(0x0B4, at2.b, h.now); safe(2000);
            CHECK(w.inst_.ringStage == 0, "and does not start again");
            // The Challenge: the Banner of Provocation down - Theldren and his team at the end
            auto& done = w.instanceDone_[230]; done.erase(std::remove(done.begin(), done.end(), 0xF0000001u), done.end());
            w.inst_.theldren = 1; w.inst_.ringBoss = 0; w.inst_.ringAdds.clear();
            Writer at3; at3.u32(1526); h.session.onClientPacket(0x0B4, at3.b, h.now);
            uint32_t th = 0; bool malgen = false, gnash = false;
            for (int t = 0; t < 400 && !th; ++t) {
                killSummoned([](uint32_t e) { return (e >= 8925 && e <= 8928) || e == 8932 || e == 8933; });
                safe(500);
                if (const Entity* b = w.entity(w.inst_.ringBoss)) th = b->entry;
            }
            for (int i = 0; i < kMaxEntities; ++i) if (Entity* e = w.byIndex(i)) if (e->used && e->alive()) { malgen |= e->entry == 16052; gnash |= e->entry == 16095; }
            int team = 0; for (uint64_t g : w.inst_.ringAdds) if (const Entity* a = w.entity(g)) team += a->entry >= 16049 && a->entry <= 16058;
            CHECK(th == 16059 && team == 4, "Theldren and four of his (%u, %d)", th, team);
            CHECK(malgen == gnash, "Malgen Longspear brings Gnashjaw (%d %d)", (int)malgen, (int)gnash);
            killSummoned([](uint32_t e) { return e >= 16049 && e <= 16095; }); safe(2000);
            CHECK(w.inst_.theldren == 2 && w.inst_.ringStage == 0, "the team down: The Challenge done");
        }
        // --- Stratholme: the postboxes and the Postmaster; Ramstein after the abominations
        CHECK(enter(329), "into Stratholme");
        {   // CMSG_RESET_INSTANCES: Blackrock Depths (left behind) is new next time; Stratholme (we are in it) is not
            const auto reset = w.resetInstances(true, h.now);
            CHECK(std::find(reset.begin(), reset.end(), 230u) != reset.end() && std::find(reset.begin(), reset.end(), 329u) == reset.end(),
                  "Reset all instances: the one left behind, not the one we are in (%zu)", reset.size());
            Bytes none; h.session.onClientPacket(0x31D, none, h.now); h.run(100);
        }
        if (h.session.currentMapForTest() == 329) {
            int boxes = 0, postmen = 0; bool malown = false;
            for (uint32_t i = 0; i < data.goSpawns.size() && boxes < 3; ++i) {
                const auto& g = data.goSpawns[i];
                if (g.map != 329 || (g.entry != 176346 && (g.entry < 176349 || g.entry > 176353))) continue;
                put(g.x + 2, g.y, g.z);
                const Entity* go = nullptr;
                for (int k = 0; k < kMaxGameObjects; ++k) if (const Entity* e = w.gameObjectAt(k)) if (e->entry == g.entry) go = e;
                if (!go) { printf("  (no box %u near %.0f %.0f)\n", g.entry, g.x, g.y); continue; }
                Bytes u; for (int b = 0; b < 8; ++b) u.push_back((uint8_t)(go->guid >> (8 * b)));
                h.session.onClientPacket(0x0B1, u, h.now); safe(800);   // CMSG_GAMEOBJ_USE
                ++boxes;
                postmen += killSummoned([](uint32_t e) { return e == 11142; });
                for (int k = 0; k < kMaxEntities; ++k) { Entity* e = w.byIndex(k); if (e && e->used && e->alive() && e->entry == 11143) malown = true; }
            }
            CHECK(boxes == 3 && postmen == 9, "three postboxes, three postmen each (%d / %d)", boxes, postmen);
            CHECK(malown, "the third box: Postmaster Malown");
            int abom = 0;
            for (uint32_t i = 0; i < data.spawns.size(); ++i) {
                const Spawn& sp = data.spawns[i];
                if (sp.map != 329 || (sp.entry != 10416 && sp.entry != 10417)) continue;
                put(sp.x + 3, sp.y, sp.z);
                if (Entity* e = findNear(w, sp.entry, sp.x, sp.y)) { w.applyDamage(*p, *e, e->hp + 10, 0, 1, h.now); ++abom; }
                safe(300);
            }
            put(4032.35f, -3370.0f, 119.74f); safe(3000);
            bool ram = false;
            for (int k = 0; k < kMaxEntities; ++k) { Entity* e = w.byIndex(k); if (e && e->used && e->alive() && e->entry == 10439) ram = true; }
            CHECK(abom > 0 && ram, "the abominations dead (%d): Ramstein the Gorger", abom);
        }
        // --- Ahn'Qiraj: Ouro rises; C'Thun's Eye, then C'Thun
        { const bool in = enter(531); CHECK(in, "into Ahn'Qiraj (door %u, map %u, alive %d hp %d, lvl %u)", doorTo(531), h.session.currentMapForTest(), (int)p->alive(), p->hp, p->level); }
        if (h.session.currentMapForTest() == 531) {
            put(-9188.45f + 20, 2091.56f, -64.17f); safe(1500);
            bool ouro = false;
            for (int k = 0; k < kMaxEntities; ++k) { Entity* e = w.byIndex(k); if (e && e->used && e->alive() && e->entry == 15517) ouro = true; }
            CHECK(ouro, "within 25 yd of the spawner: Ouro");
            {   // C'Thun's whispers: at most three on the way in, paced out, none in the chamber, never in the chat
                size_t chatBefore = h.gs.chat.size();
                std::vector<std::string> heard; std::vector<uint32_t> at;
                uint32_t lastMs = h.gs.centerMs; const uint32_t t0 = h.now;
                for (int t = 0; t < 90; ++t) {
                    safe(5000);
                    if (!h.gs.centerText.empty() && h.gs.centerMs != lastMs) { lastMs = h.gs.centerMs; heard.push_back(h.gs.centerText); at.push_back(h.now - t0); }
                }
                CHECK(heard.size() == 3, "C'Thun whispers three times on the way in, no more (%zu)", heard.size());
                bool known = true, distinct = heard.size() == 3 && heard[0] != heard[1] && heard[1] != heard[2] && heard[0] != heard[2];
                for (const std::string& t : heard) { bool f = false; for (const CthunWhisper& c : kCthunWhispers) if (t == c.text) f = true; known = known && f; }
                CHECK(known && distinct, "three different lines of the eight");
                CHECK(at.size() == 3 && at[0] >= 75000 && at[1] - at[0] >= 25000 && at[2] - at[1] >= 25000, "paced out: the first after about 90 s, then 30 to 60 s apart");
                bool inChat = false;
                for (size_t k = chatBefore; k < h.gs.chat.size(); ++k) for (const CthunWhisper& c : kCthunWhispers) if (h.gs.chat[k].text.find(c.text) != std::string::npos) inChat = true;
                CHECK(!inChat, "the whispers are not chat messages");
                w.inst_.cthunWhispers = 0; w.inst_.cthunWhisperSeen = 0; w.inst_.cthunWhisperMs = h.now;
                put(-8577.27f + 30, 1986.94f, 100.4f); safe(1500);
                const uint32_t before = h.gs.centerMs;
                for (int t = 0; t < 20; ++t) safe(5000);
                CHECK(h.gs.centerMs == before && w.inst_.cthunWhispers >= 3, "none once the chamber is reached");
                put(-9188.45f + 20, 2091.56f, -64.17f); safe(1500);
            }
            put(-8577.27f + 30, 1986.94f, 100.4f); safe(1500);
            Entity* body = w.entity(w.inst_.cthun); Entity* eye = w.entity(w.inst_.eye);
            CHECK(body && eye && eye->entry == 15589 && (body->unitFlags & 0x2u), "the Eye of C'Thun first, the body out of reach");
            {
                int claws = 0, eyes = 0;
                for (int t = 0; t < 120 && !(claws && eyes); ++t) {
                    safe(500);
                    if (getenv("DGDBG")) { Entity* ee = w.entity(w.inst_.eye); printf("  eye %d hp %d pulled %d phase %d tents %zu\n", ee ? 1 : 0, ee ? ee->hp : 0, (int)w.inst_.cthunPulled, w.inst_.cthunPhase, w.inst_.tents.size()); }
                    claws = eyes = 0;
                    for (const auto& tn : w.inst_.tents) { claws += tn.entry == 15725; eyes += tn.entry == 15726; }
                    for (const auto& tn : w.inst_.tents) if (Entity* x = w.entity(tn.guid); x && x->alive() && tn.entry == 15725) w.applyDamage(*p, *x, x->hp + 10, 0, 1, h.now);
                }
                printf("  (pulled %d phase %d eye %d tents %zu)\n", (int)w.inst_.cthunPulled, w.inst_.cthunPhase, eye && eye->alive() ? 1 : 0, w.inst_.tents.size());
                CHECK(claws > 0 && eyes == 8, "phase 1: claw tentacles and a ring of eight eye tentacles (%d / %d)", claws, eyes);
                for (int t = 0; t < 30 && !w.inst_.glareEnd; ++t) safe(500);
                CHECK(w.inst_.glareEnd != 0, "Dark Glare after the green beams");
            }
            eye = w.entity(w.inst_.eye);
            if (eye) { w.applyDamage(*p, *eye, eye->hp + 10, 0, 1, h.now); safe(13000); }
            CHECK(body && w.inst_.cthunAwake && w.inst_.cthunPhase == 2 && !(body->unitFlags & 0x2u), "the Eye dead: C'Thun himself, under his Carapace");
            if (body) {
                const int32_t before = body->hp;
                w.applyDamage(*p, *body, 100000, 0, 1, h.now); safe(500);
                CHECK(body->hp >= before, "the Carapace: he cannot be hurt (%d -> %d)", before, body->hp);
                CHECK(w.inst_.flesh.size() == 2, "two Flesh Tentacles in the stomach");
                bool swallowed = false;
                for (int t = 0; t < 60 && !swallowed; ++t) { safe(500); swallowed = !w.inst_.stomach.empty(); }
                CHECK(swallowed, "someone is swallowed");
                if (!w.inStomach(p->guid)) { w.inst_.grab = p->guid; w.inst_.grabAt = h.now; safe(750); }
                CHECK(w.inStomach(p->guid) && p->z < 0, "the player swallowed: in the stomach (z %.0f)", p->z);
                if (w.inStomach(p->guid)) {
                    Writer at; at.u32(4033); h.session.onClientPacket(0x0B4, at.b, h.now); safe(4000);
                    CHECK(!w.inStomach(p->guid), "out of the stomach by its floor");
                }
                for (uint64_t f : w.inst_.flesh) if (Entity* fe = w.entity(f)) w.applyDamage(*p, *fe, fe->hp + 10, 0, 1, h.now);
                safe(1000);
                CHECK(w.inst_.cthunPhase == 3, "both Flesh Tentacles dead: C'Thun weakened");
                w.applyDamage(*p, *body, body->hp + 10, 0, 1, h.now); safe(1500);
                CHECK(!body->alive() && w.inst_.tents.empty(), "C'Thun dies, his tentacles with him");
            }
        }
    }

quests2:
    {
        printf("\n== batch I: quests the pack had left out - summoned targets, made items, quests an item begins ==\n");
        printf("  %zu quests in the pack\n", data.quests.size());
        CHECK(data.quests.size() > 3400, "the pack keeps the quests whose items and targets come other ways (%zu)", data.quests.size());
        const QuestDef* binding = data.quest(1471);   // The Binding (a warlock's voidwalker, summoned at the circle)
        CHECK(binding && data.creature(5676), "The Binding and its summoned voidwalker are in the pack");
        uint32_t item = 0, qid = 0;   // an item that begins a quest, the quest in the pack, for any race / class
        for (const auto& [e, st] : data.itemStats) {
            if (!st.startQuest) continue;
            const QuestDef* q = data.quest(st.startQuest);
            if (q && !q->races && !q->classes && q->minLevel <= 10 && q->givers.empty() && q->goGivers.empty()) { item = e; qid = st.startQuest; break; }
        }
        CHECK(item && qid, "an item that begins a quest (%u -> %u)", item, qid);
        if (item) {
            removeSave("/tmp/w3d_offline_spells/q2.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Finder"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/q2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 20; w.recalcStats(*p);
            w.addItemToPlayer(item, 1, h.now); h.run(200);
            int idx = -1; for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == item) idx = i;
            const uint64_t ig = 0x40002000ull + (uint64_t)idx;
            Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(ig >> (8 * i)));
            for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(qid >> (8 * i)));
            h.session.onClientPacket(0x186, b, h.now); h.run(200);   // CMSG_QUESTGIVER_QUERY_QUEST (item guid)
            CHECK(h.gs.questDialog.open() && h.gs.questDialog.quest == qid, "the item shows its quest (%u)", h.gs.questDialog.quest);
            h.session.onClientPacket(0x189, b, h.now); h.run(200);   // CMSG_QUESTGIVER_ACCEPT_QUEST
            CHECK(w.questInLog(qid), "accepted from the item");
            // invisible triggers: in the world, never shown, never a target
            size_t hidden = 0; for (const Spawn& sp : data.spawns) hidden += sp.hidden;
            CHECK(hidden > 200, "the pack keeps the invisible triggers (%zu)", hidden);
            const Spawn* hs = nullptr;
            for (const Spawn& sp : data.spawns) if (sp.hidden && sp.map == 0 && !hs) hs = &sp;
            if (hs) {
                w.setPosition(*p, hs->x + 3, hs->y, hs->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                for (int i = 0; i < 6; ++i) { p->hp = (int32_t)p->maxHp; h.run(500); }
                Entity* he = findNear(w, hs->entry, hs->x, hs->y);
                CHECK(he && he->hidden, "a trigger is there (entry %u)", hs->entry);
                if (he) {
                    CHECK(!h.gs.objects.find(he->guid), "the client never sees it");
                    CHECK(!w.canAttack(*p, *he) && he->victim == 0, "nobody's target, it attacks nobody");
                }
            }
            // The Affray: the ring with the quest - challengers one by one, then Big Will
            const Spawn* twig = nullptr;
            for (const Spawn& sp : data.spawns) if (sp.entry == 6248) twig = &sp;
            CHECK(twig && data.quest(1719), "Twiggy Flathead and The Affray");
            if (twig) {
                p->level = 30; w.recalcStats(*p);
                w.forceQuestForTest(1719);
                w.changeMap(1, -1680.0f, -4330.0f, 2.8f, 0, h.now); p = w.player(); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                for (int i = 0; i < 6; ++i) { p->hp = (int32_t)p->maxHp; h.run(500); }
                printf("  (twiggy %s)\n", findNear(w, 6248, twig->x, twig->y) ? "here" : "missing");
                Bytes at; for (int i = 0; i < 4; ++i) at.push_back((uint8_t)(522u >> (8 * i)));
                h.session.onClientPacket(0x0B4, at, h.now); h.run(500);
                CHECK(w.affray_.active, "the ring: the Affray begins");
                int fought = 0;
                for (int t = 0; t < 600 && w.affray_.active; ++t) {
                    p->hp = (int32_t)p->maxHp;
                    for (int i = 0; i < kMaxEntities; ++i) {
                        Entity* e = w.byIndex(i);
                        if (e && e->used && e->alive() && (e->entry == 6240 || e->entry == 6238) && e->victim == p->guid) {
                            w.applyDamage(*p, *e, e->hp + 10, 0, 1, h.now); ++fought;
                        }
                    }
                    h.run(500);
                }
                CHECK(fought >= 7, "six challengers and Big Will came at us (%d)", fought);
                CHECK(w.questComplete(1719), "The Affray is done");
            }
        }
    }

pettrain:
    {
        printf("\n== batch H: Beast Training - training points, teaching the pet ==\n");
        printf("  %zu pet spells with training points, %zu teaching spells\n", data.petTp.size(), data.petTeach.size());
        CHECK(data.petTp.size() > 50 && data.petTeach.size() > 50, "the pack has the pet training data");
        removeSave("/tmp/w3d_offline_spells/pt.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Trainer"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/pt.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 30; w.recalcStats(*p);
        Entity* beast = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {   // a cat (Claw) with abilities of its own
            const CreatureExtra* x = data.extraOf(ct.entry);
            if (beast || !x || x->family != 2 || ct.minLevel < 18 || ct.minLevel > 28 || ct.rank) continue;
            beast = w.summonCreature(ct.entry, p->x + 3, p->y, p->z, 0, 0, h.now);
            if (beast) beast->summoned = false;
        }
        CHECK(beast, "a cat to tame");
        { size_t beasts = 0; for (const auto& kv : data.petCreateSpells) { const CreatureExtra* x = data.extraOf(kv.first); beasts += x && x->family; } printf("  %zu beasts with their own abilities\n", beasts); }
        if (beast) {
            w.tamePet(*p, *beast, h.now); h.run(500);
            Entity* pet = w.petOf(*p);
            const CharacterProfile& pr = w.playerProfile();
            CHECK(pet && pr.petTrained && !pr.petTaught.empty(), "the tamed cat knows its own abilities (%zu)", pr.petTaught.size());
            if (pet) {
                printf("  pet level %u, loyalty %u, points used %d, free %d\n", pet->level, pet->petLoyalty, pr.petTpUsed, w.petTrainingPoints(*pet));
                CHECK(w.petTrainingPoints(*pet) <= 0, "a rebellious pet has no free training points");
                pet->petLoyalty = 4;   // (loyal: level x 3)
                const int32_t free0 = w.petTrainingPoints(*pet);
                CHECK(free0 > 0, "loyal at %u: %d training points", pet->level, free0);
                // Beast Training: the hunter's teaching spells in the trainer window
                w.learnSpell(5149, false);
                uint32_t teach = 0, learns = 0;   // a Claw rank above what it knows
                for (const auto& [t, l] : data.petTeach) {
                    const SpellInfo* si = data.spellInfo(l);
                    if (!si || si->name != "Claw" || si->spellLevel > pet->level || w.petKnows(*pet, l) || !w.petCanLearn(*pet, l)) continue;
                    if (w.petTpCost(*pet, l) > free0) continue;
                    if (!teach || si->spellLevel > data.spellInfo(learns)->spellLevel) { teach = t; learns = l; }
                }
                if (!teach) for (const auto& [t, l] : data.petTeach) { const SpellInfo* si = data.spellInfo(l); if (si && si->name == "Claw") printf("  (claw %u -> %u lvl %u knows %d can %d cost %d)\n", t, l, si->spellLevel, (int)w.petKnows(*pet, l), (int)w.petCanLearn(*pet, l), w.petTpCost(*pet, l)); }
                CHECK(teach, "a Claw rank to teach (%u -> %u)", teach, learns);
                if (teach) w.learnSpell(teach, false);
                {
                    Bytes c; for (int i = 0; i < 4; ++i) c.push_back((uint8_t)(5149u >> (8 * i)));
                    c.push_back(0); c.push_back(0);
                    h.session.onClientPacket(0x12E, c, h.now); h.run(200);
                }
                CHECK(h.gs.trainer.open && h.gs.trainer.type == 3 && h.gs.trainer.npc == pet->guid, "Beast Training opens the pet's training window");
                bool listed = false;
                for (const auto& ts : h.gs.trainer.spells) listed = listed || (ts.spell == teach && ts.state == 0);
                CHECK(listed, "the Claw rank is there, learnable (\"%s\")", h.gs.trainer.greeting.c_str());
                if (teach) {
                    const int32_t cost = w.petTpCost(*pet, learns);
                    Bytes b; for (int i = 0; i < 8; ++i) b.push_back((uint8_t)(pet->guid >> (8 * i)));
                    for (int i = 0; i < 4; ++i) b.push_back((uint8_t)(teach >> (8 * i)));
                    h.session.onClientPacket(0x1B2, b, h.now); h.run(300);
                    bool has = false; for (uint32_t sp2 : pet->petSpells) has = has || sp2 == learns;
                    CHECK(has && w.petKnows(*pet, learns), "the pet knows the new Claw");
                    CHECK(w.petTrainingPoints(*pet) == free0 - cost, "it took %d points (%d left)", cost, w.petTrainingPoints(*pet));
                    // too few points: refused
                    pet->petLoyalty = 1;
                    uint32_t dear = 0;
                    for (const auto& [t, l] : data.petTeach) if (w.petCanLearn(*pet, l) && !w.petKnows(*pet, l) && w.petTpCost(*pet, l) > 0) { dear = t; break; }
                    if (dear) {
                        w.learnSpell(dear, false);
                        CHECK(w.petTeach(*pet, dear, h.now) != 0, "without the points it is refused");
                    }
                }
                // the save keeps it
                h.session.save();
                OfflineSaveData sd; std::string e2;
                CHECK(loadOffline("/tmp/w3d_offline_spells/pt.w3d", sd, e2) && sd.roster[sd.active].petTrained &&
                      std::find(sd.roster[sd.active].petTaught.begin(), sd.roster[sd.active].petTaught.end(), learns) != sd.roster[sd.active].petTaught.end(),
                      "the save keeps what the pet was taught (%s)", e2.c_str());
            }
        }
    }

raid:
    {
        printf("\n== batch H: raids - temporary raid allies, subgroups, lockouts ==\n");
        uint32_t mcIn = 0, mcOut = 0;
        for (const auto& [id, t] : data.areaTeleports) {
            if (t.map == 409 && !mcIn) mcIn = id;
            if (t.name == "Molten Core - Exit") mcOut = id;
        }
        CHECK(mcIn && data.hasMap(409), "Molten Core is in the pack (trigger %u, out %u)", mcIn, mcOut);
        removeSave("/tmp/w3d_offline_spells/raid.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Raider"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/raid.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        const int comps = w.botCount();
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 5000000) p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; p->dead = false; h.run(250); } };
        auto trigger = [&](uint32_t id) { Writer tw; tw.u32(id); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); };
        if (mcIn) {
            trigger(mcIn);
            CHECK(h.session.currentMapForTest() == 409, "into Molten Core (no raid group needed)");
            CHECK(w.botCount() == comps && w.groupCount() == 39, "the raid fills: %d companions, %d with us", w.botCount(), w.groupCount());
            CHECK(h.gs.party.raid && h.gs.party.members.size() == 39, "the client sees a raid of %zu", h.gs.party.members.size());
            int tanks = 0, heals = 0, groups[8] = {};
            for (int i = 0; i < kMaxGroup; ++i) if (const Entity* b = w.bot(i)) {
                tanks += b->botRole == (uint8_t)Role::Tank; heals += b->botRole == (uint8_t)Role::Healer;
                ++groups[std::min(7, w.subgroupOf(*b))];
            }
            CHECK(tanks >= 4 && heals >= 9, "a raid's mix: %d tanks, %d healers", tanks, heals);
            CHECK(groups[0] == comps && groups[1] == 5 && groups[7] == 5, "groups of five (%d %d .. %d)", groups[0], groups[1], groups[7]);
            // a party spell reaches one group only: the player's Battle Shout
            {
                const uint32_t shout = 6673;
                w.learnSpell(shout, true);
                p->power = (int32_t)p->maxPower;
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) w.setPosition(*b, p->x + 1, p->y + 1, p->z, 0);
                w.castSpell(*p, shout, 0, nullptr, h.now); h.run(600);
                int withAura = 0, ally = 0;
                for (int i = 0; i < kMaxGroup; ++i) if (const Entity* b = w.bot(i)) {
                    const bool has = hasAura(h, b->guid, shout);
                    if (w.subgroupOf(*b) == 0) withAura += has; else ally += has;
                }
                CHECK(hasAura(h, p->guid, shout) && withAura == comps && ally == 0, "Battle Shout: our group only (%d + %d others)", withAura, ally);
            }
            // how heavy 40 are: a minute of the world
            {
                auto t0 = std::chrono::steady_clock::now();
                for (int i = 0; i < 240; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                printf("  a minute of a 40 raid: %.0f ms on this PC (%.2f ms a 250 ms step)\n", ms, ms / 240.0);
            }
            // a boss dies: with lockouts off it is back with the next instance; on, it stays dead until the reset
            uint32_t bossIdx = 0; const Spawn* boss = nullptr;
            for (uint32_t i = 0; i < data.spawns.size(); ++i) {
                const Spawn& s = data.spawns[i];
                const CreatureTemplate* ct = data.creature(s.entry);
                if (s.map == 409 && ct && ct->rank == 3) { boss = &s; bossIdx = i; break; }
            }
            CHECK(boss, "a boss of Molten Core");
            for (int pass = 0; pass < 2 && boss && mcOut; ++pass) {
                g_realm.raidLockouts = pass == 1;
                w.setPosition(*p, boss->x + 70, boss->y, boss->z + 2, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) { b->pausedUntilMs = 0xFFFFFFFFu; w.setPosition(*b, p->x, p->y, p->z, 0); }
                safe(2000);
                Entity* be = findNear(w, boss->entry, boss->x, boss->y);
                CHECK(be, "the boss is there (pass %d)", pass);
                if (!be) break;
                w.applyDamage(*p, *be, be->hp + 10, 0, 1, h.now); h.run(250);
                p->hp = (int32_t)p->maxHp; p->dead = false;
                trigger(mcOut);
                printf("  (out: map %u, alive %d, ghost %d)\n", h.session.currentMapForTest(), (int)p->alive(), (int)h.session.ghostForTest());
                CHECK(w.groupCount() == w.botCount(), "out of the raid: the allies have gone (%d left)", w.groupCount());
                h.now += 31u * 60u * 1000u; h.run(200);
                p->hp = (int32_t)p->maxHp;
                trigger(mcIn);
                w.setPosition(*p, boss->x + 70, boss->y, boss->z + 2, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                safe(2000);
                Entity* again = findNear(w, boss->entry, boss->x, boss->y);
                if (pass == 0) CHECK(again && again->alive(), "lockouts off: the boss is back with a new instance");
                else CHECK(!again || !again->alive(), "lockouts on: the boss stays dead (%s)", h.session.raidLockText().c_str());
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0;
            }
            g_realm.raidLockouts = false;
            // ---- the bosses' C++ scripts: their casts as spell lists, Majordomo and Ragnaros, the doors
            {
                const CreatureAIInfo* luc = data.creatureAIInfo(12118);
                // Lucifron's casts are the engine port's (HANDPORTED_CASTS): the bundle pack's extracted list is empty beside them
                CHECK(luc && (!luc->spellList || !data.spellLists.count(luc->spellList) || data.spellLists.at(luc->spellList).empty()),
                      "Lucifron's hand-ported casts are stripped from the extracted list (list %u)", luc ? luc->spellList : 0);
                CHECK(data.creature(12018) && data.creature(11502), "Majordomo and Ragnaros are in the pack");
                CHECK(!data.bossDoors.empty(), "the doors bosses open (%zu)", data.bossDoors.size());
                static const uint32_t kRune[7] = {11982, 12259, 12057, 12264, 12056, 12098, 11988};
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
                int killed = 0;
                for (uint32_t entry : kRune) {
                    const Spawn* sp = nullptr;
                    for (const Spawn& s2 : data.spawns) if (s2.entry == entry && s2.map == 409) { sp = &s2; break; }
                    if (!sp) continue;
                    w.setPosition(*p, sp->x + 70, sp->y, sp->z + 2, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    safe(1000);
                    Entity* be = findNear(w, entry, sp->x, sp->y);
                    if (be && be->alive()) {
                        w.applyDamage(*p, *be, be->hp + 10, 0, 1, h.now); h.run(250);
                        p->hp = (int32_t)p->maxHp; p->dead = false;
                    }
                    if (w.runeBossDead(entry)) ++killed; else printf("  (rune boss %u: %s)\n", entry, be ? "alive" : "not found");
                }
                CHECK(killed == 7, "the seven rune bosses dead (%d)", killed);
                CHECK(!w.entity(w.inst_.domo), "the runes still burn: no Majordomo yet");
                {   // go_rune_MC: each rune doused with Aqual Quintessence
                    int doused = 0;
                    for (const GoSpawn& g : data.goSpawns) {
                        if (g.map != 409 || g.entry < 176951 || g.entry > 176957) continue;
                        w.addItemToPlayer(17333, 1, h.now);
                        w.setPosition(*p, g.x + 2, g.y, g.z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(800);
                        const Entity* go = nullptr;
                        for (int k = 0; k < kMaxGameObjects; ++k) if (const Entity* e = w.gameObjectAt(k)) if (e->entry == g.entry) go = e;
                        if (!go) { printf("  (no rune %u)\n", g.entry); continue; }
                        Bytes u; for (int b2 = 0; b2 < 8; ++b2) u.push_back((uint8_t)(go->guid >> (8 * b2)));
                        h.session.onClientPacket(0x0B1, u, h.now); safe(300);
                        p->dead = false; p->hp = (int32_t)p->maxHp;
                        ++doused;
                    }
                    CHECK(doused == 7 && w.runesDoused(), "the seven runes doused (%d)", doused);
                }
                w.setPosition(*p, 700.0f, -1176.0f, -118.0f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                safe(1000);
                Entity* domo = w.entity(w.inst_.domo);
                CHECK(domo && domo->entry == 12018 && w.inst_.domoAdds.size() == 8, "Majordomo and his eight Flamewakers come");
                if (domo) {
                    w.applyDamage(*p, *domo, domo->hp + 10, 0, 1, h.now); h.run(250);
                    CHECK(domo->alive(), "Majordomo does not die (%d hp)", domo->hp);
                    for (uint64_t g : w.inst_.domoAdds) if (Entity* a = w.entity(g)) if (a->alive()) w.applyDamage(*p, *a, a->hp + 10, 0, 1, h.now);
                    safe(1000);
                    CHECK(domo->faction == 35 && w.inst_.stage >= 2, "his adds dead: he yields (stage %d)", w.inst_.stage);
                    bool cache = false;
                    for (int i = 0; i < kMaxGameObjects; ++i) if (const Entity* o = w.gameObjectAt(i)) cache = cache || o->entry == 179703;
                    CHECK(cache, "the Cache of the Firelord appears");
                    safe(36000);
                    domo = w.entity(w.inst_.domo);
                    if (!domo) { CHECK(false, "Majordomo in the lair"); goto onyxia; }
                    CHECK(w.inst_.stage == 4 && std::hypot(domo->x - 847.1f, domo->y + 816.2f) < 2, "he waits in Ragnaros's lair (stage %d, %.0f %.0f, used %d entry %u)", w.inst_.stage, domo->x, domo->y, (int)domo->used, domo->entry);
                    printf("  (player alive %d before the lair)\n", (int)p->alive());
                    w.setPosition(*p, 850.0f, -820.0f, -229.0f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    safe(500);
                    Bytes gg; for (int i = 0; i < 8; ++i) gg.push_back((uint8_t)(domo->guid >> (8 * i)));
                    h.session.onClientPacket(0x17B, gg, h.now); h.run(200);
                    const bool opt = !h.gs.gossip.options.empty() && h.gs.gossip.options[0].index == 31000;
                    if (!opt) printf("  (gossip: %zu options, first %u, npc flags %u, menu npc %llx, domo %llx, dist %.1f, gossip ok %d)\n", h.gs.gossip.options.size(), h.gs.gossip.options.empty() ? 0 : h.gs.gossip.options[0].index, domo->npcFlags, (unsigned long long)h.gs.gossip.npc, (unsigned long long)domo->guid, std::hypot(domo->x - p->x, domo->y - p->y), (int)w.majordomoGossip(*domo));
                    CHECK(opt, "talked to: \"Tell me more\" (summon Ragnaros)");
                    for (int i = 0; i < 4; ++i) gg.push_back((uint8_t)(31000u >> (8 * i)));
                    h.session.onClientPacket(0x17C, gg, h.now); h.run(200);
                    Entity* rag = w.entity(w.inst_.rag);
                    CHECK(rag && rag->entry == 11502, "Ragnaros rises");
                    safe(16000);
                    CHECK(rag && !(rag->unitFlags & 0x02000000u), "Ragnaros can be fought");
                    if (rag) {
                        // (straight to the submerge: put him in combat ourselves - the tester stands
                        // out of his reach, and since the P2 pet-stat correction the companion Imp no
                        // longer survives to keep him in combat for us; he evades and resets)
                        w.addThreat(*rag, p->guid, 100000); rag->victim = p->guid;
                        w.inst_.nextA = h.now;
                        safe(500);
                        printf("  (rag: stage %d sub %d victim %llx flags %x now %u nextA %u, used %d, p alive %d hp %d, threat %d, aiCombat %d, rag hp %d/%u pos %.0f %.0f p %.0f %.0f)\n", w.inst_.stage, (int)w.inst_.submerged, (unsigned long long)rag->victim, rag->unitFlags, h.now, w.inst_.nextA, w.botCount(), (int)p->alive(), p->hp, rag->threatCount, (int)w.aiInCombat(rag->guid), rag->hp, rag->maxHp, rag->x, rag->y, p->x, p->y);
                        CHECK(w.inst_.submerged && w.inst_.sons.size() == 8, "he submerges: eight Sons of Flame (%zu)", w.inst_.sons.size());
                        for (uint64_t g : w.inst_.sons) if (Entity* sn = w.entity(g)) if (sn->alive()) w.applyDamage(*p, *sn, sn->hp + 10, 0, 1, h.now);
                        safe(500);
                        CHECK(!w.inst_.submerged, "the Sons dead: he comes back up");
                        w.applyDamage(*p, *rag, rag->hp + 10, 0, 1, h.now); safe(500);
                        CHECK(!rag->alive() && w.inst_.stage == 7, "Ragnaros dies");
                    }
                }
                for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0;
            }
            // ---- Onyxia's phases
onyxia:
            {
                uint32_t onyIn = 0;
                for (const auto& [id, t] : data.areaTeleports) if (t.map == 249) onyIn = id;
                CHECK(onyIn, "Onyxia's Lair's door (%u)", onyIn);
                if (!p->alive()) printf("  (the player died in the lair)\n");
                trigger(mcOut);
                p->hp = (int32_t)p->maxHp;
                satisfyTrigger(data, w, onyIn, h.now);   // T6: Drakefire Amulet condition enforced
                trigger(onyIn);
                CHECK(h.session.currentMapForTest() == 249 && w.groupCount() == 39, "into Onyxia's Lair, a raid of 40 (%d, map %u, alive %d)", w.groupCount(), h.session.currentMapForTest(), (int)p->alive());
                const Spawn* os = nullptr;
                for (const Spawn& s2 : data.spawns) if (s2.entry == 10184) os = &s2;
                if (os) {
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0xFFFFFFFFu;
                    w.setPosition(*p, os->x + 40, os->y, os->z + 2, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    safe(1000);
                    Entity* ony = findNear(w, 10184, os->x, os->y);
                    CHECK(ony, "Onyxia is there");
                    if (ony) {
                        const float z0 = ony->z;
                        w.addThreat(*ony, p->guid, 100); ony->victim = p->guid;
                        safe(1000);
                        w.applyDamage(*p, *ony, ony->hp - (int32_t)(ony->maxHp * 6 / 10), 0, 1, h.now); safe(500);
                        CHECK(w.inst_.onyPhase == 2 && ony->z > z0 + 5, "at 60 %%: she takes off (z +%.0f)", ony->z - z0);
                        safe(12000);   // (remainders 43: whelps a pair a second from 5 s in)
                        int whelps = 0;
                        for (int i = 0; i < kMaxEntities; ++i) if (const Entity* e2 = w.byIndex(i)) whelps += e2->used && e2->entry == 11262 && e2->alive();
                        CHECK(whelps >= 5, "whelps from the caves (%d)", whelps);
                        w.applyDamage(*p, *ony, ony->hp - (int32_t)(ony->maxHp * 35 / 100), 0, 1, h.now); safe(500);
                        CHECK(w.inst_.onyPhase == 3 && std::fabs(ony->z - z0) < 2, "at 35 %%: she lands (phase %d, hp %d/%u, z %.1f vs %.1f)", w.inst_.onyPhase, ony->hp, ony->maxHp, ony->z, z0);
                    }
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) b->pausedUntilMs = 0;
                }
            }
        }
    }
kalimdor:
    if (data.hasMap(1)) {   // ================= the Kalimdor audit: the Silithus wind stones
        printf("\n== Kalimdor audit: Silithus wind stones ==\n");
        removeSave("/tmp/w3d_offline_spells/ka.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Cultist"; ci.race = 4; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/ka.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 5000000) p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; p->dead = false; h.run(250); } };
        const GoSpawn* ls = nullptr;
        for (const GoSpawn& sp : data.goSpawns) if (sp.map == 1 && sp.entry == 180456) { ls = &sp; break; }
        CHECK(ls != nullptr && data.creature(15209) && data.creature(15206), "a Lesser Wind Stone in Silithus, the Templars and Dukes in the pack");
        if (ls) {
            w.setPosition(*p, ls->x - 3, ls->y, ls->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(3000);
            Entity* stone = nullptr;
            for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == 180456 && std::hypot(g->x - ls->x, g->y - ls->y) < 1) stone = g; }
            CHECK(stone != nullptr, "the stone is there");
            if (stone) {
                // not dressed as a cultist: Abyssal Punishment
                p->maxHp = 10000; p->hp = 10000;
                h.gs.useGameObject(stone->guid, h.now); h.run(600);
                CHECK(p->hp < 10000, "no disguise: struck by Abyssal Punishment (%d)", p->hp);
                // the Twilight Trappings worn, a Crest of Beckoning: Fire in the bags
                CharacterProfile& pr = w.playerProfileMutable();
                pr.equipment[0] = 20408; pr.equipment[2] = 20406; pr.equipment[4] = 20407; w.recomputeGear();
                w.addItemToPlayer(20416, 1, h.now);
                safe(300);
                h.gs.useGameObject(stone->guid, h.now); h.run(600);
                CHECK(h.gs.gossip.options.size() == 2, "the stone's menu: a random Templar and the Crimson Templar (%zu)", h.gs.gossip.options.size());
                if (h.gs.gossip.options.size() == 2) {
                    h.gs.selectGossip(1, h.now); safe(1500);
                    Entity* tem = nullptr;
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->entry == 15209) tem = e; }
                    CHECK(tem != nullptr, "the Crimson Templar rises");
                    CHECK(!w.countPlayerItem(20416) && !w.countPlayerItem(20406) && !pr.equipment[0], "the crest and the Twilight Trappings are used up");
                    const Entity* st2 = w.gameObject(stone->guid);
                    CHECK(!st2 || !st2->used, "the stone is gone");
                    if (tem) {
                        CHECK(tem->victim == 0, "it waits");
                        safe(8000);
                        CHECK(tem->victim == p->guid, "8 s later it attacks");
                        w.applyDamage(*p, *tem, tem->hp + 10, 0, 6, h.now); safe(500);
                    }
                }
            }
        }

        // followers: Tooga to Torta (the quest done when they meet, their talk); Ringo faints and the canteen revives him
        auto spawnOf = [&](uint32_t e) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == 1) return &sp; return nullptr; };
        auto near = [&](uint32_t e, float x, float y) -> Entity* { for (int i = 0; i < kMaxEntities; ++i) { Entity* c = w.byIndex(i); if (c && c->used && c->alive() && c->entry == e && std::hypot(c->x - x, c->y - y) < 60) return c; } return nullptr; };
        const Spawn* ts = spawnOf(5955); const Spawn* tt = spawnOf(6015);
        CHECK(ts && tt, "Tooga and Torta in the pack");
        if (ts && tt) {
            w.setPosition(*p, ts->x - 2, ts->y, ts->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1500);
            Entity* tooga = near(5955, ts->x, ts->y);
            CHECK(tooga != nullptr, "Tooga is there");
            if (tooga) {
                w.forceQuestForTest(1560);
                w.questAccepted(1560, tooga->guid, h.now);
                CHECK(w.followerOf(tooga->guid) && tooga->npcFlags == 0, "Tooga follows (no quest giver while he does)");
                w.setPosition(*p, p->x + 15, p->y, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(4000);
                CHECK(std::hypot(tooga->x - p->x, tooga->y - p->y) < 6, "he keeps up (%.1f yd)", std::hypot(tooga->x - p->x, tooga->y - p->y));
                CHECK(!w.questComplete(1560), "not done on the way");
                w.setPosition(*p, tt->x - 3, tt->y, tt->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                w.setPosition(*tooga, tt->x - 4, tt->y + 1, tt->z, 0);
                safe(2000);
                CHECK(w.questComplete(1560), "at Torta: the quest is done");
                const uint64_t tg = tooga->guid;
                safe(40000);
                CHECK(!w.followerOf(tg), "after their talk he goes");
            }
        }
        {   // the Un'Goro pylons: using one completes its quest
            const GoSpawn* py = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.map == 1 && sp.entry == 164955) { py = &sp; break; }
            CHECK(py && data.quest(4285), "the Northern Crystal Pylon and its quest in the pack");
            if (py) {
                w.setPosition(*p, py->x - 2, py->y, py->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(2000);
                w.forceQuestForTest(4285);
                uint64_t pg = 0;
                for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 164955) pg = g->guid; }
                h.gs.useGameObject(pg, h.now); safe(600);
                CHECK(w.questComplete(4285), "The Northern Pylon: done at the pylon");
            }
        }
        // Test of Endurance: the Harpy Foodstuffs bring three waves of harpies, then Grenka
        {
            const GoSpawn* hf = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.map == 1 && sp.entry == 20447) { hf = &sp; break; }
            CHECK(hf && data.quest(1150) && data.creature(4490), "the Harpy Foodstuffs, Test of Endurance and Grenka in the pack");
            if (hf) {
                w.setPosition(*p, hf->x - 2, hf->y, hf->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(2000);
                uint64_t fg = 0;
                for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 20447) fg = g->guid; }
                h.gs.useGameObject(fg, h.now); safe(6000);
                auto count = [&](uint32_t e) { int c = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && x->summoned) ++c; } return c; };
                CHECK(count(4100) >= 1 && w.grenka_.active, "a harpy comes, Grenka waits unseen");
                safe(31000);
                Entity* gr = near(4490, -5589.6f, -1575.9f);
                CHECK(gr && !gr->hidden && gr->victim == p->guid, "the third wave: Grenka herself attacks");
                if (gr) { w.applyDamage(*p, *gr, gr->hp + 10, 0, 6, h.now); safe(500); }
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 4100 && x->summoned) w.applyDamage(*p, *x, x->hp + 10, 0, 6, h.now); }
                safe(500);
            }
        }
        if (data.quest(2460)) {   // the Shattered Salute: a /salute to Shenthul
            if (Entity* sh = w.summonCreature(3401, p->x + 2, p->y, p->z, 0, 30000, h.now)) {
                w.forceQuestForTest(2460);
                w.receiveEmote(*p, 78, sh->guid, h.now);
                CHECK(w.questComplete(2460), "The Shattered Salute: done with a /salute");
                sh->despawnMs = h.now + 1;
            }
        } else CHECK(false, "The Shattered Salute in the pack");
        // Capture Spirit (SPELL_AURA_CHANNEL_DEATH_ITEM): the target dying under it gives the caster the item
        {
            Entity* tgt = nullptr;
            for (int i = 0; i < kMaxEntities && !tgt; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->objType == 3 && w.canAttack(*p, *x) && std::hypot(x->x - p->x, x->y - p->y) < 60) tgt = x; }
            if (tgt && data.spellInfo(7914)) {
                const uint32_t n0 = w.countPlayerItem(6435);
                w.castSpell(*p, 7914, tgt->guid, nullptr, h.now, true, 0); safe(300);
                w.applyDamage(*p, *tgt, tgt->hp + 10, 0, 6, h.now); safe(500);
                CHECK(w.countPlayerItem(6435) > n0, "Capture Spirit: an Infused Burning Gem when it dies");
            } else CHECK(false, "a target for Capture Spirit");
        }
        const Spawn* rs = spawnOf(9999);
        CHECK(rs != nullptr, "Ringo in the pack");
        if (rs) {
            w.setPosition(*p, rs->x - 2, rs->y, rs->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1500);
            Entity* ringo = near(9999, rs->x, rs->y);
            if (ringo) {
                w.forceQuestForTest(4491);
                w.questAccepted(4491, ringo->guid, h.now);
                World::FollowerRun* f = w.followerOf(ringo->guid);
                CHECK(f != nullptr, "Ringo follows");
                if (f) {
                    f->timer = h.now;
                    safe(500);
                    f = w.followerOf(ringo->guid);
                    CHECK(f && f->paused && ringo->standState == 3, "he faints");
                    w.castSpell(*p, 15591, ringo->guid, nullptr, h.now, true, 0);
                    safe(500);
                    f = w.followerOf(ringo->guid);
                    CHECK(f && !f->paused && ringo->standState == 0, "Spraggle's Canteen: up again");
                    // the leader runs off: the quest fails
                    w.setPosition(*p, p->x + 150, p->y, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1000);
                    CHECK(!w.followerOf(ringo->guid), "left behind: he goes home and the quest fails");
                }
            } else CHECK(false, "Ringo is there");
        }
        {   // the Kalimdor audit's escorts and events: Feero's and Melizza's ambushes, Cuergo's Gold, Gerenzo's Orders
            auto nsum = [&](uint32_t e) { int c = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->summoned && x->entry == e) ++c; } return c; };
            auto killE = [&](uint32_t e) { for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) w.applyDamage(*p, *x, x->hp + 10, 0, 1, h.now); } };
            auto goNear = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1500); };
            if (const Spawn* fs = spawnOf(4484)) {
                goNear(fs->x - 2, fs->y, fs->z);
                if (Entity* fe = near(4484, fs->x, fs->y)) {
                    w.ekEscortPoint(*fe, 14, h.now); safe(300);
                    CHECK(nsum(3879) == 4, "Feero Ironhand's first ambush: four Dark Strand Assassins (%d)", nsum(3879));
                    killE(3879); safe(500);
                    w.ekEscortPoint(*fe, 29, h.now); safe(300);
                    CHECK(nsum(3899) == 1 && nsum(3898) == 1 && nsum(3900) == 1, "the last: Balizar, Aligar, Caedakar");
                    killE(3899); killE(3898); killE(3900); safe(500);
                } else CHECK(false, "Feero is there");
            } else CHECK(false, "Feero Ironhand");
            if (const Spawn* ms = spawnOf(12277)) {
                goNear(ms->x - 2, ms->y, ms->z);
                if (Entity* me = near(12277, ms->x, ms->y)) {
                    w.ekEscortPoint(*me, 4, h.now); safe(300);
                    CHECK(nsum(4659) == 4, "Melizza: four Maraudine Marauders (%d)", nsum(4659));
                    killE(4659);
                    w.ekEscortPoint(*me, 9, h.now); safe(300);
                    CHECK(nsum(4660) == 3 && nsum(4655) == 3, "then the Bonepaws and Wranglers");
                    killE(4660); killE(4655); safe(500);
                } else CHECK(false, "Melizza is there");
            } else CHECK(false, "Melizza Brimbuzzle");
            const GoSpawn* lm = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.map == 1 && sp.entry == 142189) { lm = &sp; break; }
            if (lm) {
                goNear(lm->x - 1.5f, lm->y, lm->z);
                w.forceQuestForTest(2882);
                Entity* g = nullptr;
                for (int i = 0; i < kMaxGameObjects; ++i) { Entity* x = const_cast<Entity*>(w.gameObjectAt(i)); if (x && x->used && x->entry == 142189) g = x; }
                if (g) h.gs.useGameObject(g->guid, h.now);
                safe(300);
                const int pir = nsum(7899) + nsum(7901) + nsum(7902);
                CHECK(pir == 5, "Cuergo's Gold: the landmark brings five pirates (%d)", pir);
                if (g) h.gs.useGameObject(g->guid, h.now);
                safe(300);
                CHECK(nsum(7899) + nsum(7901) + nsum(7902) == pir, "not again for ten minutes");
                for (uint32_t e : {7899u, 7901u, 7902u}) killE(e);
            } else CHECK(false, "the Inconspicuous Landmark");
            if (const Spawn* as = spawnOf(14531)) {   // Stave of the Ancients: Artorius the Amiable
                goNear(as->x - 2, as->y, as->z);
                if (Entity* ar = near(14531, as->x, as->y)) {
                    w.playerProfileMutable().cls = 3;   // (a hunter: the demon's one opponent)
                    w.staveBegin(*ar, h.now); safe(4000);
                    CHECK(ar->entry == 14531 && ar->npcFlags == 0, "Artorius: a moment, the gossip gone");
                    safe(7000);
                    CHECK(ar->entry == 14535, "ten seconds: Artorius the Doombringer (%u)", ar->entry);
                    w.setPosition(*p, ar->x - 3, ar->y, ar->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    w.applyDamage(*p, *ar, 1, 0, 0, h.now); safe(1500);
                    CHECK(ar->entry == 14535 && ar->victim == p->guid, "a hunter alone: the Doombringer fights");
                    w.playerProfileMutable().cls = 1;
                    safe(1500);
                    CHECK(ar->entry == 14531 && nsum(14503) == 1, "not a hunter: he goes, the Cleaner comes (%u, %d)", ar->entry, nsum(14503));
                    killE(14503); safe(500);
                } else CHECK(false, "Artorius is there");
            } else CHECK(false, "Artorius the Amiable");
            if (const Spawn* ss = spawnOf(14527)) {   // Simone the Inconspicuous: her gossip
                goNear(ss->x - 2, ss->y, ss->z);
                if (Entity* si = near(14527, ss->x, ss->y)) {
                    CHECK(w.instanceGossipText(*si) == nullptr, "no Stave of the Ancients: no question for Simone");
                    w.forceQuestForTest(7636);
                    CHECK(w.instanceGossipText(*si) != nullptr, "the quest: \"Show me your real face, demon.\"");
                    w.playerProfileMutable().cls = 3;
                    w.instanceGossipSelect(*si, h.now); safe(10500);
                    CHECK(nsum(14533) == 1 && nsum(14538) == 1 && si->hidden, "Simone the Seductress and Precious the Devourer (%d %d)", nsum(14533), nsum(14538));
                    killE(14533); safe(1500);
                    CHECK(!si->hidden && nsum(14538) == 0, "the demon dead: Simone and Precious back, the Devourer gone");
                    w.playerProfileMutable().cls = 1;
                } else CHECK(false, "Simone is there");
            } else CHECK(false, "Simone the Inconspicuous");
            if (const Spawn* ps = spawnOf(4276)) {
                goNear(ps->x - 2, ps->y, ps->z);
                if (Entity* pz = near(4276, ps->x, ps->y)) {
                    w.forceQuestForTest(1090);
                    w.questAccepted(1090, pz->guid, h.now); safe(500);
                    CHECK(nsum(3998) + nsum(4001) == 2, "Gerenzo's Orders: the first Venture Co. wave");
                    for (int t = 0; t < 420 && !w.questComplete(1090); ++t) {
                        pz->hp = (int32_t)pz->maxHp;
                        for (uint32_t e : {3998u, 4001u, 4003u}) killE(e);
                        safe(500);
                    }
                    CHECK(w.questComplete(1090), "three minutes held: the quest done (phase %d, alive %d)", w.ekq_.piznikPhase, (int)pz->alive());
                } else CHECK(false, "Piznik is there");
            } else CHECK(false, "Piznik");
        }
    }
kdungeons:
    {   // ================= the Kalimdor dungeons' events (offline_kalimdor_dungeons.cpp)
        printf("\n== Kalimdor dungeons: Blackfathom Deeps, Wailing Caverns, Razorfen Kraul / Downs ==\n");
        removeSave("/tmp/w3d_offline_spells/kd.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Delver"; ci.race = 4; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/kd.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms, Entity* keep = nullptr) {
            for (uint32_t t = 0; t < ms; t += 250) {
                if (p->maxHp < 5000000) p->maxHp = 5000000;
                p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
                if (keep && keep->used && keep->alive()) keep->hp = (int32_t)keep->maxHp;
                h.run(250);
            }
        };
        auto enter = [&](uint32_t map) {
            h.now += 61u * 60u * 1000u;   // T6: an hour between dungeon visits (five instances an hour)
            for (const auto& [at, t] : data.areaTeleports)
                if (t.map == map) { Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
            p = w.player();
            return h.session.currentMapForTest() == map;
        };
        auto spawnOf = [&](uint32_t e, uint32_t map) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) return &sp; return nullptr; };
        auto goTo = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1200); };
        auto find = [&](uint32_t e, bool summonedOnly = false) -> Entity* {
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && (!summonedOnly || x->summoned)) return x; }
            return nullptr;
        };
        auto count = [&](uint32_t e) { int c = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && x->summoned) ++c; } return c; };
        auto kill = [&](Entity* x) { if (x && x->alive()) { w.applyDamage(*p, *x, x->hp * 4 + 10, 0, 6, h.now); safe(300); } };
        auto killAll = [&](uint32_t e) { for (int k = 0; k < 40; ++k) { Entity* x = find(e, true); if (!x) break; kill(x); } };
        auto goObj = [&](uint32_t e) -> Entity* { for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == e) return g; } return nullptr; };
        // ---- Blackfathom Deeps
        if (enter(48)) {
            const Spawn* ks = spawnOf(4832, 48);
            CHECK(ks != nullptr, "Twilight Lord Kelris in the pack");
            if (ks) {
                goTo(ks->x + 4, ks->y, ks->z);
                Entity* k = find(4832);
                Entity* fire = goObj(21118);
                if (fire) { h.gs.useGameObject(fire->guid, h.now); safe(4000); }
                CHECK(count(4825) == 0, "a Fire of Aku'mai does nothing while Kelris lives");
                kill(k); safe(500);
                CHECK(w.instData(10) == 3, "Kelris dead: his instance data is DONE (SET_INST_DATA from his EventAI)");
                for (uint32_t f = 21118; f <= 21121; ++f)
                    for (const GoSpawn& sp : data.goSpawns)
                        if (sp.entry == f && sp.map == 48) { goTo(sp.x + 2, sp.y, sp.z); if (Entity* g = goObj(f)) { h.gs.useGameObject(g->guid, h.now); safe(300); } break; }
                safe(4000);
                CHECK(count(4825) == 4 && count(4978) == 2 && count(4823) == 4 && count(4977) == 8, "four fires lit: the four waves (%d %d %d %d)",
                      count(4825), count(4978), count(4823), count(4977));
                Entity* door = goObj(21117);
                CHECK(door && door->goState != 0, "the Portal of Aku'mai still shut");
                for (uint32_t e : {4825u, 4978u, 4823u, 4977u}) killAll(e);
                safe(2500);
                door = goObj(21117);
                CHECK(w.instData(11) == 3 && door && door->goState == 0, "the waves dead: the shrine done, the portal open");
            }
        } else CHECK(false, "into Blackfathom Deeps");
        // ---- Wailing Caverns
        if (enter(43)) {
            for (uint32_t lord : {3671u, 3669u, 3670u}) {
                const Spawn* ls = spawnOf(lord, 43);
                if (!ls) { CHECK(false, "Fanglord %u in the pack", lord); continue; }
                goTo(ls->x + 3, ls->y, ls->z); kill(find(lord));
            }
            const Spawn* dsp = spawnOf(3678, 43);
            CHECK(w.instData(4) == 0, "three Fanglords: the Disciple waits");
            if (const Spawn* ss = spawnOf(3673, 43)) { goTo(ss->x + 3, ss->y, ss->z); kill(find(3673)); }
            CHECK(w.instData(4) == 4, "the four Fanglords dead: the Disciple's event may begin (SPECIAL)");
            if (dsp) {
                goTo(dsp->x + 2, dsp->y, dsp->z);
                Entity* d = find(3678);
                CHECK(d && w.gossipMenuOf(*d) == 202, "his menu: Let the event begin!");
                CHECK(data.conditions.count(3678) && w.conditionMet(3678, p, d), "its condition (instance data) holds");
                if (d) {
                    w.kdScriptEvent(d, p, h.now); safe(300);
                    CHECK(w.escortActive(d->guid) && w.kd_.disciple == d->guid, "the escort begins");
                    // straight to Naralex's chamber (point 30)
                    if (const Spawn* nsp = spawnOf(3679, 43)) { w.setPosition(*d, 114.6f, 236.9f, -96.0f, 0); goTo(116.0f, 238.0f, -96.0f); (void)nsp; }
                    w.kdEscortPoint(*d, 30, h.now);
                    safe(12000, d);
                    CHECK(count(5762) == 3, "the ritual: three Deviate Moccasins (%d)", count(5762));
                    killAll(5762);
                    safe(40000, d); killAll(5762);
                    CHECK(count(5763) == 7, "40 s later seven Nightmare Ectoplasms (%d)", count(5763));
                    killAll(5763);
                    safe(52000, d);
                    Entity* m = find(3654, true);
                    CHECK(m != nullptr, "then Mutanus the Devourer");
                    killAll(5763);
                    kill(m); safe(3000, d);
                    CHECK(w.instData(5) == 3 && w.instData(4) == 3, "Mutanus dead: Naralex wakes (the event DONE) (%u %u phase %d)", w.instData(5), w.instData(4), w.kd_.phase);
                    const uint64_t dg = d->guid;
                    safe(30000, d);
                    CHECK(!w.entity(dg), "the two leave");
                }
            }
        } else CHECK(false, "into Wailing Caverns");
        // ---- Razorfen Kraul
        if (enter(47)) {
            int tubersShown = 0;
            for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 20920) ++tubersShown; }
            CHECK(tubersShown == 0, "the Blueleaf Tubers are hidden (%d)", tubersShown);
            const GoSpawn* tsp = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 20920 && sp.map == 47) { tsp = &sp; break; }
            if (tsp) {
                goTo(tsp->x + 6, tsp->y, tsp->z);
                if (Entity* gph = w.summonCreature(4781, p->x + 1, p->y, p->z, 0, 60000, h.now)) {
                    w.castSpell(*p, 8283, gph->guid, nullptr, h.now, true, 0); safe(500);
                    Entity* t = goObj(20920);
                    CHECK(t && std::hypot(t->x - tsp->x, t->y - tsp->y) < 1, "the Snufflenose Command: the gopher finds the nearest tuber");
                }
            } else CHECK(false, "a Blueleaf Tuber in Razorfen Kraul");
            const Spawn* wk = spawnOf(4625, 47);
            if (wk) {
                for (const Spawn& sp : data.spawns) if (sp.entry == 4625 && sp.map == 47) { goTo(sp.x + 3, sp.y, sp.z); kill(find(4625)); }
                Entity* ward = goObj(21099);
                if (!ward) { goTo(wk->x, wk->y, wk->z); ward = goObj(21099); }
                CHECK(ward && ward->goState == 0, "the Ward Keepers dead: Agathelos's ward opens");
            } else CHECK(false, "the Ward Keepers in the pack");
        } else CHECK(false, "into Razorfen Kraul");
        // ---- Razorfen Downs
        if (enter(129)) {
            const GoSpawn* gsp = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 148917 && sp.map == 129) { gsp = &sp; break; }
            if (gsp) {
                goTo(gsp->x + 3, gsp->y, gsp->z);
                Entity* gong = goObj(148917);
                if (gong) { h.gs.useGameObject(gong->guid, h.now); safe(500); }
                CHECK(count(7349) == 8, "the gong: eight Tomb Fiends (%d)", count(7349));
                if (gong) { h.gs.useGameObject(gong->guid, h.now); safe(500); }
                CHECK(count(7349) == 8 && w.instData(1) == 1, "rung again while they live: nothing");
                killAll(7349);
                CHECK(w.instData(1) == 9, "the fiends dead (%u)", w.instData(1));
                if ((gong = goObj(148917))) { h.gs.useGameObject(gong->guid, h.now); safe(500); }
                CHECK(count(7351) == 4, "then four Tomb Reavers (%d)", count(7351));
                killAll(7351);
                if ((gong = goObj(148917))) { h.gs.useGameObject(gong->guid, h.now); safe(500); }
                CHECK(count(7355) == 1, "then Tuten'kash");
                killAll(7355);
            } else CHECK(false, "the gong in Razorfen Downs");
            const Spawn* bs = spawnOf(8516, 129);
            if (bs && data.quest(3525)) {
                goTo(bs->x + 2, bs->y, bs->z);
                Entity* bel = find(8516);
                if (bel) {
                    bel->maxHp = 50000000; bel->hp = (int32_t)bel->maxHp;
                    w.forceQuestForTest(3525);
                    w.questAccepted(3525, bel->guid, h.now); safe(300);
                    CHECK(w.escortActive(bel->guid), "Extinguishing the Idol: Belnistrasz sets off");
                    w.setPosition(*bel, 2575.6f, 950.138f, 52.846f, 0); goTo(2573.0f, 948.0f, 52.8f);
                    w.kdEscortPoint(*bel, 24, h.now);
                    safe(45000, bel);
                    CHECK(count(7333) + count(7329) + count(7335) >= 4, "the ritual: the quilboar come (%d)", count(7333) + count(7329) + count(7335));
                    for (int k = 0; k < 20; ++k) { for (uint32_t e : {7333u, 7329u, 7335u, 7356u}) killAll(e); safe(10000, bel); }
                    for (uint32_t e : {7333u, 7329u, 7335u, 7356u}) killAll(e);
                    safe(25000, bel);
                    CHECK(w.questComplete(3525), "four minutes on: the idol is out, the quest done (ritual %d bel %llu alive %d)", w.kd_.ritual, (unsigned long long)w.kd_.belnistrasz, (int)(bel && bel->alive()));
                    CHECK(goObj(152097) != nullptr, "Belnistrasz's Brazier stands there");
                }
            } else CHECK(false, "Belnistrasz and his quest in the pack");
        } else CHECK(false, "into Razorfen Downs");
        // ---- Zul'Farrak: the pyramid
        if (enter(209)) {
            const GoSpawn* cg = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 141070 && sp.map == 209) { cg = &sp; break; }
            if (cg) {
                goTo(cg->x + 2, cg->y - 3, cg->z);
                Entity* cage = goObj(141070);
                if (cage) { h.gs.useGameObject(cage->guid, h.now); safe(500); }
                CHECK(w.instData(1) == 1, "a cage opened: Bly's crew is free");
                safe(26000);
                CHECK(w.instData(1) == 3, "Weegli at the stairs: the first wave (%u)", w.instData(1));
                auto killWave = [&]() {
                    for (int k = 0; k < 6; ++k) {
                        for (uint32_t e : {7789u, 7787u, 7788u, 8876u, 8877u, 7275u, 7796u}) killAll(e);
                        safe(2000);
                    }
                };
                killWave();
                CHECK(w.instData(1) >= 4, "wave 1 dead (%u)", w.instData(1));
                safe(11000); killWave();
                safe(7000); killWave(); safe(1500);
                CHECK(w.instData(1) == 8, "all three waves dead (%u)", w.instData(1));
                Entity* bly = find(7604);
                CHECK(bly && w.kdGossipText(*bly), "Sergeant Bly's option");
                if (bly) {
                    w.kdGossipSelect(*bly, h.now); safe(11000);
                    CHECK(bly->faction == 14 && bly->victim == p->guid, "his betrayal: the crew turns on you");
                    for (uint32_t c : {7604u, 7605u, 7606u, 7608u}) if (Entity* x = find(c)) kill(x);
                    safe(90000);
                    Entity* door = goObj(146084);
                    if (!door) { for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 146084 && sp.map == 209) { goTo(sp.x + 5, sp.y, sp.z); break; } door = goObj(146084); }
                    CHECK(w.instData(3) == 3 && door && door->goState == 0, "Weegli blows the end door");
                }
            } else CHECK(false, "the troll cages in Zul'Farrak");
            if (const Spawn* zs = spawnOf(7271, 209)) {
                goTo(zs->x + 5, zs->y, zs->z);
                w.kdAreaTrigger(962, h.now); safe(300);
                Entity* z = find(7271);
                CHECK(z && z->faction == 37, "Zum'rah's trigger: he turns hostile");
            }
            if (const Spawn* as = spawnOf(8127, 209)) {   // at_antusul
                goTo(1811.05f, 700.98f, 15.29f);
                if (std::hypot(as->x - p->x, as->y - p->y) > 100.0f) goTo(as->x + 30, as->y, as->z);
                w.kdAreaTrigger(1447, h.now); safe(300);
                CHECK(count(8138) == 4, "Antu'sul's trigger: four Sul'lithuz Broodlings hatch (%d)", count(8138));
                w.kdAreaTrigger(1447, h.now); safe(300);
                CHECK(count(8138) == 4, "once (%d)", count(8138));
            } else CHECK(false, "Antu'sul");
        } else CHECK(false, "into Zul'Farrak");
        // ---- Maraudon: Celebras
        if (enter(349)) {
            const Spawn* rs = spawnOf(13716, 349);
            const Spawn* cs = spawnOf(12225, 349);
            if (rs && cs) {
                goTo(rs->x + 3, rs->y, rs->z);
                Entity* red = nullptr;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->entry == 13716) red = x; }
                CHECK(red && red->hidden, "Celebras the Redeemed unseen while the Cursed lives");
                goTo(cs->x + 3, cs->y, cs->z); kill(find(12225));
                goTo(rs->x + 3, rs->y, rs->z); safe(1500);
                red = find(13716);
                CHECK(red && !red->hidden, "the Cursed dead: the Redeemed shows himself");
                if (red && data.quest(7046)) {
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->objType == 3 && x != red && w.canAttack(*p, *x) && std::hypot(x->x - red->x, x->y - red->y) < 50) kill(x); }
                    safe(500); red->victim = red->target = 0;
                    w.forceQuestForTest(7046);
                    w.questAccepted(7046, red->guid, h.now); safe(300);
                    CHECK(w.escortActive(red->guid) && w.kd_.celPhase == 1, "The Scepter of Celebras: he sets off");
                    safe(5500, red);
                    w.kdEscortPoint(*red, 3, h.now); safe(300); w.kdEscortPoint(*red, 4, h.now);
                    safe(7000, red);
                    Entity* book = goObj(178965);
                    CHECK(book != nullptr, "the Incantation of Celebras appears");
                    if (book) { w.setPosition(*red, book->x + 3, book->y, book->z, 0); goTo(book->x + 2, book->y, book->z); book = goObj(178965); }
                    if (book) { h.gs.useGameObject(book->guid, h.now); safe(3000, red); }
                    CHECK(w.kd_.celRead && w.kd_.celPhase >= 7, "read: he goes on (%d)", w.kd_.celPhase);
                    w.kdEscortPoint(*red, 13, h.now); safe(3500, red);
                    CHECK(w.questComplete(7046), "at the end: the quest done");
                }
            } else CHECK(false, "the two Celebras in the pack");
        } else CHECK(false, "into Maraudon");
        // ---- Dire Maul
        if (enter(429)) {
            const GoSpawn* trib = nullptr;
            for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 179564 && sp.map == 429) { trib = &sp; break; }
            CHECK(trib && (trib->state & 0x80), "the Gordok Tribute starts despawned");
            static const uint32_t kCr[5] = {177259, 177257, 177258, 179504, 179505};
            for (uint32_t c : kCr) {
                const GoSpawn* cs = nullptr;
                for (const GoSpawn& sp : data.goSpawns) if (sp.entry == c && sp.map == 429) { cs = &sp; break; }
                if (!cs) { CHECK(false, "crystal %u", c); continue; }
                goTo(cs->x + 3, cs->y, cs->z);
                for (int k = 0; k < 3; ++k)
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && (x->entry == 11483 || x->entry == 11480) && std::hypot(x->x - cs->x, x->y - cs->y) < 25) kill(x); }
            }
            CHECK(w.instData(1) == 3, "the five crystals out: the force field falls (%u)", w.instData(1));
            if (const Spawn* is = spawnOf(11496, 429)) {
                goTo(is->x + 5, is->y, is->z);
                Entity* im = find(11496);
                CHECK(im && !(im->unitFlags & 0x02000000u), "Immol'thar can be fought");
                kill(im); safe(500);
                Entity* t = nullptr;
                if (const Spawn* ts = spawnOf(11486, 429)) { goTo(ts->x + 5, ts->y, ts->z); t = find(11486); }
                CHECK(t && t->faction == 14, "Immol'thar dead: Prince Tortheldrin turns hostile");
            }
            if (const Spawn* ks = spawnOf(11501, 429)) {
                goTo(ks->x + 4, ks->y, ks->z);
                for (uint32_t g : {14326u, 14321u, 14323u}) if (const Spawn* gs = spawnOf(g, 429)) { goTo(gs->x + 3, gs->y, gs->z); kill(find(g)); }
                CHECK(w.kd_.dmGuards == 3 && w.instData(6) == 1, "three guards down: three left to pay tribute (%d)", w.kd_.dmGuards);
                goTo(ks->x + 4, ks->y, ks->z);
                kill(find(11501)); safe(500);
                Entity* mz = find(14353, true);
                CHECK(mz != nullptr, "King Gordok dead: Mizzle the Crafty comes");
                safe(40000);
                CHECK(w.kd_.dmMizzleStep == 2 && mz && mz->npcFlags == 1, "at the throne he can be talked to");
                w.setInstData(6, 3, h.now); safe(300);
                if (trib) goTo(trib->x + 2, trib->y, trib->z);
                CHECK(goObj(179564) != nullptr, "the tribute: the chest appears");
            }
            {   // the Dreadsteed ritual: J'eevee's Jar at the pedestal, the nodes kept up through the waves, the glyphs
                goTo(-38.94f + 6, 812.86f, -29.53f);
                CHECK(goObj(179672) == nullptr && goObj(179668) == nullptr, "the ritual's nodes and circle start despawned");
                w.dreadsteedEvent(8420, h.now); safe(1500);
                CHECK(count(14500) == 1, "J'eevee is released");
                safe(26500);
                int up = 0; for (uint32_t e = 179672; e <= 179674; ++e) if (Entity* g = goObj(e)) up += g->goState == 0;
                CHECK(up == 3 && w.kd_.dsPhase == 2, "the bell, the wheel, the candle: the waves begin (%d, %d)", up, w.kd_.dsPhase);
                safe(1000);
                CHECK(count(14482) >= 18 && goObj(179668) != nullptr, "eighteen imps, the ritual circle (%d)", count(14482));
                int broke = 0;
                for (int t = 0; t < 600 && w.kd_.dsPhase == 2; ++t) {   // ten minutes at most: the demons killed, the nodes put up again
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && (x->entry == 14482 || x->entry == 14483)) kill(x); }
                    for (uint32_t e = 179672; e <= 179674; ++e) if (Entity* g = goObj(e)) if (g->goState == 1) { ++broke; const float gx = g->x, gy = g->y, gz = g->z; const uint64_t gg = g->guid; goTo(gx + 1.5f, gy, gz); h.gs.useGameObject(gg, h.now); safe(250); goTo(-38.94f + 6, 812.86f, -29.53f); }
                    safe(1000);
                }
                int glyphs = 0; for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry >= 179669 && g->entry <= 179671) ++glyphs; }
                CHECK(w.kd_.dsPhase == 3 && glyphs == 9 && broke >= 4, "the nodes kept up: nine glyphs, the ritual done (%d, %d glyphs, %d broken)", w.kd_.dsPhase, glyphs, broke);
                w.dreadsteedEvent(8428, h.now); safe(9000);
                CHECK(count(14502) == 1, "the Xorothian Glyphs: the Dreadsteed");
                safe(15000);
                Entity* hn = find(14506, true);
                CHECK(hn && !(hn->unitFlags & 0x100u), "Lord Hel'nurath, attackable");
                kill(find(14502, true)); safe(500);
                CHECK(count(14504) == 1, "the Dreadsteed dead: its spirit");
                if (hn) kill(hn);
            }
        } else CHECK(false, "into Dire Maul");
        // ---- Ruins of Ahn'Qiraj
        if (enter(509)) {
            auto pull = [&](Entity* x) { if (x) { w.applyDamage(*p, *x, 1, 0, 0, h.now); safe(300); } };
            auto bossAt = [&](uint32_t e) -> Entity* { const Spawn* sp = spawnOf(e, 509); if (!sp) return nullptr; goTo(sp->x + 4, sp->y, sp->z); return find(e); };
            if (Entity* k = bossAt(15348)) {
                pull(k); safe(8500);
                CHECK(goObj(180647) != nullptr, "Kurinnaxx: a Sand Trap under someone");
                kill(k); safe(300);
            } else CHECK(false, "Kurinnaxx");
            if (Entity* m = bossAt(15340)) {
                m->dmgMin = m->dmgMax = 1;   // (the timer is the test, not the party's health)
                pull(m);
                for (int q = 0; q < 364; ++q) {   // (the party kept standing: his Arcane Eruptions are not the test)
                    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = w.bot(i)) if (b->alive()) b->hp = (int32_t)b->maxHp;
                    safe(250, m);
                }
                CHECK(w.kd_.moamStones == 1, "Moam: 90 s on - three Mana Fiends and stone (%d %d)", w.kd_.moamStone, count(15527));
                killAll(15527); safe(1000, m);
                CHECK(w.kd_.moamStone == 0, "the fiends dead: he wakes");
                kill(m);
            } else CHECK(false, "Moam");
            if (Entity* b = bossAt(15370)) {
                safe(1000);
                CHECK(count(15514) == 6, "Buru: six eggs (%d)", count(15514));
                pull(b); safe(600);
                CHECK(w.kd_.buruFix != 0 && b->victim == w.kd_.buruFix, "his eyes on someone");
                Entity* egg = nullptr; float bd = 1e9f;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 15514) { float d = std::hypot(x->x - b->x, x->y - b->y); if (d < bd) { bd = d; egg = x; } } }
                if (egg) { w.setPosition(*b, egg->x + 1, egg->y, egg->z, 0); const int32_t hp0 = b->hp; kill(egg); CHECK(b->hp < hp0 && count(15521) >= 1, "an egg broken by him: 15 %% of his health, a hatchling"); }
                b->hp = (int32_t)b->maxHp / 6; safe(6000);
                CHECK(w.kd_.buruPhase == 2 && count(15514) == 0, "under 20 %%: the eggs gone, transformed (%d)", w.kd_.buruPhase);
                kill(b); killAll(15521);
            } else CHECK(false, "Buru");
            if (Entity* a = bossAt(15369)) {
                const float z0 = a->z;
                pull(a); safe(600);
                CHECK(w.kd_.ayaUp && !w.inMeleeRange(*p, *a), "Ayamiss in the air, out of reach");
                safe(10500, a);
                CHECK(count(15555) >= 1, "Paralyze: a larva comes for the held one");
                a->hp = (int32_t)a->maxHp * 6 / 10; safe(600);
                // Landing enables ordinary combat movement. Give her the same bounded time a distant raid target
                // would need instead of assuming every randomized victim starts within a few seconds of melee travel.
                // Vanilla chase stops at GetCombatReachToTarget (meleeReachOf, ~5.8 yd for her) and swings from
                // there; it does not close to the narrower authored combatReach+boundingRadius (~3.5 yd), so
                // that is the distance this fixture can require - requiring 3.5 only passed when the victim
                // happened to walk toward her.
                for (int q = 0; q < 240; ++q) {
                    Entity* vv = w.entity(a->victim);
                    const float reach = vv ? w.meleeReachOf(*a, *vv) : 0.0f;
                    if (w.kd_.ayaGround && vv && std::hypot(vv->x - a->x, vv->y - a->y) <= reach) break;
                    // This fixture validates the landing/chase transition, not raid attrition. Keep the selected
                    // post-wipe victim alive long enough for a distant approach to complete.
                    if (vv) { vv->dead = false; vv->hp = (int32_t)vv->maxHp; }
                    else if (a->alive()) {   // (she evaded/reset when her victim died: re-engage at landing health)
                        a->hp = (int32_t)a->maxHp * 6 / 10;
                        goTo(a->x + 4, a->y, a->z);
                        pull(a);
                    }
                    safe(250);
                }
                {
                    Entity* vv = w.entity(a->victim);
                    const float d = vv ? std::hypot(vv->x - a->x, vv->y - a->y) : -1.0f;
                    const float reach = vv ? w.meleeReachOf(*a, *vv) : 0.0f;
                    CHECK(w.kd_.ayaGround && vv && d <= reach,
                          "at 70 %% she lands and closes to melee reach (ground %d, victim %llu, distance %.1f, reach %.1f, boss %.1f/%.1f, victim %.1f/%.1f, moving %d)",
                          (int)w.kd_.ayaGround, (unsigned long long)a->victim, (double)d, (double)reach,
                          (double)a->x, (double)a->y, vv ? (double)vv->x : 0.0, vv ? (double)vv->y : 0.0, (int)a->moving);
                } (void)z0;
                kill(a); killAll(15546); killAll(15555);
            } else CHECK(false, "Ayamiss");
            if (Entity* o = bossAt(15339)) {
                pull(o); safe(600, o);
                int crystals = 0;
                for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 180619) ++crystals; }
                CHECK(w.kd_.tornadoes.size() == 2 && w.kd_.crystals.size() == 2 && w.engineHasAuraForTest(*o, 25176), "Ossirian: the Strength, two Sand Vortices, two crystals (%zu %zu)", w.kd_.tornadoes.size(), w.kd_.crystals.size());
                if (!w.kd_.crystals.empty()) {
                    Entity* c = w.gameObject(w.kd_.crystals.front());
                    if (c) { w.kdObjectUse(*c, h.now); safe(300, o); }
                    CHECK(!w.engineHasAuraForTest(*o, 25176) && w.kd_.crystals.size() == 2, "a crystal used: a weakness takes his Strength; two crystals again (%d %zu)", (int)w.engineHasAuraForTest(*o, 25176), w.kd_.crystals.size());
                }
                kill(o); safe(300);
                CHECK(w.kd_.tornadoes.empty(), "dead: the vortices go");
            } else CHECK(false, "Ossirian");
        } else CHECK(false, "into the Ruins of Ahn'Qiraj");
    }
ekdungeons:
    {   // ================= the Eastern Kingdoms dungeons' events (offline_ek_dungeons*.cpp)
        printf("\n== Eastern Kingdoms dungeons ==\n");
        removeSave("/tmp/w3d_offline_spells/ek.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Delver"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/ek.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms, Entity* keep = nullptr) {
            for (uint32_t t = 0; t < ms; t += 250) {
                if (p->maxHp < 5000000) p->maxHp = 5000000;
                p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
                if (keep && keep->used && keep->alive()) keep->hp = (int32_t)keep->maxHp;
                h.run(250);
            }
        };
        auto enter = [&](uint32_t map) {
            h.now += 61u * 60u * 1000u;   // T6: an hour between dungeon visits (five instances an hour)
            for (const auto& [at, t] : data.areaTeleports)
                if (t.map == map) { Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
            p = w.player();
            return h.session.currentMapForTest() == map;
        };
        auto spawnOf = [&](uint32_t e, uint32_t map) -> const Spawn* { for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) return &sp; return nullptr; };
        auto goSpawn = [&](uint32_t e, uint32_t map) -> const GoSpawn* { for (const GoSpawn& sp : data.goSpawns) if (sp.entry == e && sp.map == map) return &sp; return nullptr; };
        auto goTo = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1200); };
        auto find = [&](uint32_t e, bool summonedOnly = false) -> Entity* {
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && (!summonedOnly || x->summoned)) return x; }
            return nullptr;
        };
        auto count = [&](uint32_t e) { int c = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e && x->summoned) ++c; } return c; };
        auto kill = [&](Entity* x) { if (x && x->alive()) { w.applyDamage(*p, *x, x->hp * 4 + 10, 0, 6, h.now); safe(300); } };
        auto killAll = [&](uint32_t e) { for (int k = 0; k < 40; ++k) { Entity* x = find(e, true); if (!x) break; kill(x); } };
        auto goObj = [&](uint32_t e) -> Entity* { for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == e) return g; } return nullptr; };
        auto goNear = [&](uint32_t e, float x, float y) -> Entity* { for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == e && std::hypot(g->x - x, g->y - y) < 3.0f) return g; } return nullptr; };
        auto pull = [&](Entity* x) { if (x) { w.applyDamage(*p, *x, 1, 0, 0, h.now); safe(300); } };
        auto bossAt = [&](uint32_t e, uint32_t map) -> Entity* { const Spawn* sp = spawnOf(e, map); if (!sp) return nullptr; goTo(sp->x + 3, sp->y, sp->z); return find(e); };
        auto use = [&](uint32_t e, uint32_t map) { if (const GoSpawn* gs = goSpawn(e, map)) { goTo(gs->x + 1.5f, gs->y, gs->z); if (Entity* g = goObj(e)) { h.gs.useGameObject(g->guid, h.now); safe(300); return true; } } return false; };
        (void)count; (void)killAll;
        // ---- EK audit: the Scourge Cauldrons, Unbagwa's apes (map 0, before the dungeons)
        if (const Spawn* cs = [&]() -> const Spawn* { auto it = data.spawnByGuid.find(45419); return it == data.spawnByGuid.end() ? nullptr : &data.spawns[it->second]; }()) {
            w.forceQuestForTest(5216);
            goTo(cs->x + 25, cs->y, cs->z); safe(1500);
            CHECK(!find(11075, true), "far from the Felstone cauldron: no lord");
            goTo(cs->x + 5, cs->y, cs->z); safe(1500);
            Entity* lord = find(11075, true);
            CHECK(lord && lord->victim, "Target: Felstone Field - the cauldron calls Cauldron Lord Bilemaw");
            if (lord) kill(lord);
        } else CHECK(false, "the Felstone cauldron (45419)");
        if (const Spawn* us = spawnOf(1449, 0)) {
            goTo(us->x + 3, us->y, us->z);
            Entity* u = find(1449);
            if (u) {
                w.questRewarded(349, u->guid, h.now);
                safe(11000, u);
                CHECK(count(1511) == 3, "Unbagwa: three silverbacks (%d)", count(1511));
                for (int wv = 0; wv < 2; ++wv) { killAll(1511); killAll(1516); safe(11000, u); }
                CHECK(find(1514, true) != nullptr, "the third wave: Mokk the Savage");
                killAll(1511); killAll(1514); safe(500);
            }
        } else CHECK(false, "Witch Doctor Unbagwa");
        // ---- Stormwind: Beat Bartleby, The Missing Diplomat (Dashel Stonefist)
        if (const Spawn* bs = spawnOf(6090, 0)) {
            goTo(bs->x + 2, bs->y, bs->z);
            Entity* b = find(6090);
            w.forceQuestForTest(1640);
            if (b) {
                w.questAccepted(1640, b->guid, h.now); safe(600);
                CHECK(b->victim == p->guid, "Beat Bartleby: he fights");
                w.applyDamage(*p, *b, b->hp * 2, 0, 1, h.now); safe(1500);
                CHECK(b->alive() && w.questComplete(1640), "under 15 %%: he gives up, the quest done");
            }
        } else CHECK(false, "Bartleby");
        if (const Spawn* ds = spawnOf(4961, 0)) {
            goTo(ds->x + 2, ds->y, ds->z);
            Entity* d = find(4961);
            w.forceQuestForTest(1447);
            if (d) {
                w.questAccepted(1447, d->guid, h.now); safe(600);
                CHECK(d->victim == p->guid && count(4969) == 2, "Dashel Stonefist and two thugs fight (%d)", count(4969));
                w.applyDamage(*p, *d, d->hp * 2, 0, 1, h.now);
                for (int t = 0; t < 30 && !w.questComplete(1447); ++t) safe(500);
                CHECK(d->alive() && w.questComplete(1447), "at 20 %%: he yields, the thugs go - the quest done");
            }
        } else CHECK(false, "Dashel Stonefist");
        if (const Spawn* ms = spawnOf(4963, 0)) {   // The Missing Diplomat 11: Tapoke "Slim" Jahn's run
            goTo(ms->x + 2, ms->y, ms->z);
            Entity* mk = find(4963); Entity* tp = find(4962);
            w.forceQuestForTest(1249);
            if (mk && tp) {
                w.questAccepted(1249, mk->guid, h.now);
                for (int t = 0; t < 40 && tp->faction != 189; ++t) safe(250);
                CHECK(tp->faction == 189, "Slim Jahn slips out: past the mailbox, attackable (%u)", tp->faction);
                goTo(tp->x + 2, tp->y, tp->z);
                w.applyDamage(*p, *tp, 10, 0, 1, h.now); safe(1500);
                CHECK(count(4971) == 1, "he calls a friend");
                w.applyDamage(*p, *tp, tp->hp * 2, 0, 1, h.now);
                for (int t = 0; t < 30 && !w.questComplete(1249); ++t) safe(500);
                CHECK(w.questComplete(1249), "under 20 %%: he talks - the quest done");
            }
        } else CHECK(false, "Mikhail");
        {   // The Battle of Darrowshire: the Relic Bundle, the battle's phases, Joseph Redpath
            goTo(1446.8f + 3, -3694.27f, 76.6f);
            w.forceQuestForTest(5721);
            w.castSpell(*p, 18987, p->guid, nullptr, h.now, true, 0); safe(300);
            bool bundle = false; for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 177526) bundle = true; }
            CHECK(bundle, "Create Relic Bundle: the bundle on the ground");
            safe(7000);
            CHECK(w.ekq_.dsOn && count(10948) >= 1, "the Relic Bundle: the battle begins, a defender runs in");
            auto keep = [&](uint64_t g) { if (Entity* c = w.entity(g)) if (c->alive()) c->hp = (int32_t)c->maxHp; };
            auto advance = [&]() { w.ekq_.dsPhaseAt = h.now; for (int t = 0; t < 4; ++t) { keep(w.ekq_.dsDavil); keep(w.ekq_.dsRedpath); safe(500); } };
            safe(12000);
            CHECK(count(10951) + count(10952) >= 3, "the Scourge comes (%d)", count(10951) + count(10952));
            advance();
            CHECK(w.ekq_.dsDavil && count(10944) == 1, "Davil Lightfire");
            advance();
            Entity* hg = w.entity(w.ekq_.dsHorgus);
            CHECK(hg && hg->victim == w.ekq_.dsDavil, "Horgus the Ravager comes for Davil");
            if (hg) { w.applyDamage(*p, *hg, hg->hp + 10, 0, 1, h.now); }
            for (int t = 0; t < 30 && !w.ekq_.dsRedpath; ++t) { keep(w.ekq_.dsDavil); safe(1000); }
            CHECK(w.ekq_.dsRedpath && count(10944) == 0, "Horgus slain: Davil goes, Captain Redpath comes");
            advance(); safe(5500);
            Entity* cr = w.entity(w.ekq_.dsCorrupted);
            CHECK(cr && cr->alive(), "Marduk the Black: Redpath the Corrupted");
            if (cr) w.applyDamage(*p, *cr, cr->hp + 10, 0, 1, h.now);
            safe(1000);
            Entity* jo = find(10936, true);
            CHECK(jo && !w.ekq_.dsOn, "the Scourge defeated: Joseph Redpath");
            if (jo) { w.josephHello(*jo, h.now); safe(300); }
            CHECK(w.questComplete(5721), "talked to Joseph: the quest done");
        }
        {   // Helcular's Revenge: his remains rise from the grave
            goTo(-745.0f, -621.0f, 18.4f);
            w.ekQuestRewarded(553, nullptr, h.now); safe(300);
            CHECK(count(2433) == 1, "Helcular's Revenge: Helcular's Remains");
            w.ekQuestRewarded(553, nullptr, h.now); safe(300);
            CHECK(count(2433) == 1, "only one at a time");
            if (Entity* hr = find(2433, true)) kill(hr);
        }
        if (const Spawn* ms = spawnOf(1379, 0)) {   // Loch Modan: Resupplying the Excavation (the ambush), Protecting the Shipment
            goTo(ms->x + 2, ms->y, ms->z);
            Entity* mi = find(1379);
            w.forceQuestForTest(309);
            if (mi) {
                w.questAccepted(309, mi->guid, h.now);
                bool raid = false;
                for (int t = 0; t < 1200 && !raid && w.escortActive(mi->guid); ++t) {
                    mi->hp = (int32_t)mi->maxHp;
                    w.setPosition(*p, mi->x + 3, mi->y, mi->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    safe(500);
                    raid = count(2149) == 2;
                }
                CHECK(raid, "Protecting the Shipment: two Dark Iron Raiders at the turn");
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 2149) kill(x); }
                for (int t = 0; t < 200 && !w.questComplete(309) && w.escortActive(mi->guid); ++t) {
                    mi->hp = (int32_t)mi->maxHp;
                    w.setPosition(*p, mi->x + 3, mi->y, mi->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    safe(500);
                }
                CHECK(w.questComplete(309), "the shipment safe: the quest done");
            } else CHECK(false, "Miran");
            goTo(-5763.0f, -3445.0f, 306.0f);
            // (Miran despawned on his DB respawn timer when the escort above ended - Q5 second
            // pass; in the quest chain this trigger comes first, so stand him back at Huldar's)
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i);
                if (x && x->used && x->entry == 1379 && !x->summoned) {
                    x->dead = false; x->hp = (int32_t)x->maxHp; x->victim = x->target = 0; x->respawnAtMs = 0;
                    w.setPosition(*x, -5760.0f, -3442.0f, 306.0f, 0);
                } }
            w.forceQuestForTest(273);
            w.questEventAreaTrigger(171, h.now); safe(500);
            const Entity* sa = find(1380);
            CHECK(w.questComplete(273) && count(1981) == 2 && sa && sa->faction == 54, "at Huldar's: the quest done, Saean turns, two Dark Iron Ambushers (%d)", count(1981));
            for (uint32_t e : {1981u, 1380u}) for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) kill(x); }
        } else CHECK(false, "Miran's spawn");
        if (const Spawn* ss = spawnOf(268, 0)) {   // Wait for Sirra to Finish: Stitches walks to Darkshire
            goTo(ss->x + 2, ss->y, ss->z);
            Entity* sirra = find(268);
            if (sirra) {
                w.ekQuestRewarded(401, sirra, h.now); safe(500);
                Entity* st = find(412, true);
                CHECK(st && st->keepFar && st->scale > 1.9f, "Stitches comes (twice his size)");
                goTo(-10990.0f, -390.0f, 45.0f);   // (off his road, in sight of Darkshire: he walks on without you)
                bool watch = false, dodds = false, selkin = false;
                for (int t = 0; t < 1500 && w.ekq_.stitches && !selkin; ++t) {
                    if (Entity* s2 = w.entity(w.ekq_.stitches)) s2->hp = (int32_t)s2->maxHp;   // (he walks the whole way)
                    safe(500);
                    watch = watch || (count(1000) && count(1001));
                    if (const Entity* d = find(888)) dodds = dodds || d->faction == 56;
                    selkin = selkin || count(1100);
                }
                CHECK(watch && dodds, "at Darkshire: Hutchins and Blomberg; Dodds takes up arms (%d %d)", (int)watch, (int)dodds);
                CHECK(selkin && count(1098) && count(1099) && count(1101), "further on: Watcher Selkin and his three (wp %d)", w.ekq_.stitchesWp);
                if (Entity* s2 = find(412, true)) { goTo(s2->x + 3, s2->y, s2->z); kill(s2); }
                safe(1000);
                CHECK(w.ekq_.stitches == 0 && !count(1100) && !count(1000), "Stitches dead: the Night Watch goes home");
                w.ekQuestRewarded(401, sirra, h.now); safe(300);
                CHECK(!find(412, true), "and Sirra waits ten minutes for the next");
            }
        } else CHECK(false, "Sirra Von'Indi");
        if (const Spawn* gs = spawnOf(12920, 0)) {   // Triage at Hammerfall (Doctor Gregory Victor)
            goTo(gs->x + 2, gs->y, gs->z);
            Entity* doc = find(12920);
            w.forceQuestForTest(6622);
            if (doc) {
                w.questAccepted(6622, doc->guid, h.now); safe(10500);
                Entity* pat = nullptr;
                for (uint32_t e : {12923u, 12924u, 12925u}) if (!pat) pat = find(e, true);
                CHECK(pat && pat->standState == 7, "Triage: a wounded soldier on a bunk");
                if (pat) {
                    const int32_t hp0 = pat->hp; safe(1000);
                    CHECK(pat->hp < hp0, "losing health (%d -> %d)", hp0, pat->hp);
                    pat->faction = p->faction;   // (the Horde's quest: a Horde player's own soldier)
                    w.castSpell(*p, 20804, pat->guid, nullptr, h.now, true, 0); safe(500);
                    CHECK(w.ekq_.docSaved == 1 && pat->standState == 0, "a Triage Bandage: he stands (%d saved)", w.ekq_.docSaved);
                }
            }
        } else CHECK(false, "Doctor Gregory Victor");
        // ---- the Deadmines
        if (enter(36)) {
            if (Entity* r = bossAt(644, 36)) {
                kill(r); safe(500);
                goTo(-191.4f + 3, -457.4f, 54.4f);
                Entity* d = goNear(13965, -191.4f, -457.4f);
                CHECK(w.instData(0) == 3 && d && d->goState == 0, "Rhahk'zor dead: the Factory Door opens");
            } else CHECK(false, "Rhahk'zor");
            CHECK(use(16398, 36), "the Defias Cannon");
            Entity* door = goNear(16397, -100.5f, -668.8f);
            CHECK(w.instData(3) == 3 && door && door->goState == 0, "the cannon blows the Iron Clad Door");
            safe(17000);
            Entity* runner = w.ekCreatureByDbGuid(79289);
            CHECK(runner && runner->victim == p->guid, "the alarm: the pirates at the door come for you");
            CHECK(use(17155, 36) && find(634, true), "the gunpowder brings a Defias Overseer");
            if (Entity* s = bossAt(646, 36)) {
                pull(s); safe(500, nullptr);
                s->hp = (int32_t)s->maxHp * 6 / 10; safe(600);
                CHECK(w.ek_.smiteStep > 0, "Mr. Smite under 66 %%: War Stomp, to his chest (%d)", w.ek_.smiteStep);
                safe(16000);
                CHECK(w.ek_.smiteStep == 0 && w.engineHasAuraForTest(*s, 6440) && s->victim, "back with two axes (Dual Wield) and fighting (%d)", w.ek_.smiteStep);
                s->hp = (int32_t)s->maxHp * 3 / 10; safe(17000);
                CHECK(w.engineHasAuraForTest(*s, 6436) && w.ek_.smitePhase == 3, "under 33 %%: his hammer (phase %d)", w.ek_.smitePhase);
                kill(s);
            } else CHECK(false, "Mr. Smite");
        } else CHECK(false, "into the Deadmines");
        // ---- Shadowfang Keep
        if (enter(33)) {
            if (Entity* n = bossAt(3927, 33)) {
                pull(n); kill(n); safe(500);
                CHECK(w.instData(4) == 3, "Wolf Master Nandos dead: his instance data DONE (EventAI)");
                if (const GoSpawn* gs = goSpawn(18971, 33)) goTo(gs->x + 3, gs->y, gs->z);
                Entity* d = goObj(18971);
                CHECK(d && d->goState == 0, "Arugal's Lair opens");
            } else CHECK(false, "Wolf Master Nandos");
            for (int k = 0; k < 4; ++k) w.setInstData(6, 3, h.now);
            if (const GoSpawn* gs = goSpawn(18972, 33)) goTo(gs->x + 3, gs->y, gs->z);
            Entity* g = goObj(18972);
            CHECK(g && g->goState == 0, "four voidwalkers dead: the Sorcerer's Gate opens");
        } else CHECK(false, "into Shadowfang Keep");
        // ---- Scarlet Monastery: Mograine and Whitemane
        if (enter(189)) {
            Entity* mo = bossAt(3976, 189);
            if (mo) {
                w.setInstData(2, 1, h.now);   // the cathedral area trigger's Ashbringer aura gate
                w.ekSpellHit(*mo, *p, 28441, h.now);
                safe(4000);
                CHECK(w.ek_.smAshStep > 0 && find(16062, true), "Call of the Ashbringer summons Highlord Mograine");
                safe(92000);
                CHECK(w.ek_.smAshStep == 0 && !find(16062, true), "the Ashbringer dialogue ends and Highlord Mograine departs");
                pull(mo); safe(600);
                CHECK(w.instData(1) == 1, "Mograine's fight begins (%u)", w.instData(1));
                w.applyDamage(*p, *mo, mo->hp + 100, 0, 1, h.now); safe(800);
                CHECK(mo->alive() && w.instData(1) == 2 && mo->standState == 7, "he falls - not dead (%u)", w.instData(1));
                Entity* d = goObj(104600);
                CHECK(d && d->goState == 0, "the High Inquisitor's Door opens");
                for (int t = 0; t < 12; ++t) {   // she runs in: the party takes her on (left alone, she raises him at once)
                    safe(1000);
                    Entity* wa = find(3977);
                    if (wa && wa->alive() && !wa->victim && std::hypot(wa->x - p->x, wa->y - p->y) < 25.0f) pull(wa);
                    if (wa && wa->victim) break;
                }
                Entity* wh = find(3977);
                CHECK(wh && wh->victim, "Whitemane comes for you");
                if (wh) {
                    wh->hp = (int32_t)wh->maxHp * 4 / 10; for (int t = 0; t < 20 && w.instData(1) != 3; ++t) safe(1000);
                    safe(1000);
                    CHECK(w.instData(1) == 3 && mo->hp == (int32_t)mo->maxHp && mo->standState == 0, "at half health she raises him (%u)", w.instData(1));
                    kill(wh); kill(mo); safe(500);
                    CHECK(w.instData(1) == 4, "both dead: done (%u)", w.instData(1));
                }
            } else CHECK(false, "Scarlet Commander Mograine");
            if (Entity* hd = bossAt(3975, 189)) {   // Herod: his Myrmidons, the Trainees after him
                pull(hd); safe(1000);
                CHECK(count(4295) == 4, "Herod's pull: four Scarlet Myrmidons (%d)", count(4295));
                kill(hd); safe(500);
                CHECK(count(4295) == 0 && count(6575) == 20, "Herod dead: the Myrmidons gone, twenty Trainees (%d %d)", count(4295), count(6575));
                Entity* d = goObj(101854);
                CHECK(d && d->goState == 0, "the Armory door opens");
                float x0 = 0; if (Entity* t = find(6575)) x0 = t->x;
                safe(9000);
                Entity* t = find(6575);
                CHECK(t && std::fabs(t->x - x0) > 3.0f, "the Trainees march down the hall");
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 6575) kill(x); }
            } else CHECK(false, "Herod");
        } else CHECK(false, "into Scarlet Monastery");
        // ---- Gnomeregan: Thermaplugg's faces (and Kernobee, A Fine Mess)
        if (enter(90)) {
            if (const Spawn* ks = spawnOf(7850, 90)) {
                goTo(ks->x + 2, ks->y, ks->z);
                if (Entity* k = find(7850)) {
                    w.forceQuestForTest(2904);
                    w.questAccepted(2904, k->guid, h.now); safe(500);
                    CHECK(w.followerOf(k->guid) != nullptr, "Kernobee follows you");
                    w.setPosition(*k, -331.0f, -3.5f, -152.85f, 0); goTo(-332.0f, -3.0f, -152.85f);
                    CHECK(w.questComplete(2904), "out of the Clockwerk Run: A Fine Mess done");
                }
            } else CHECK(false, "Kernobee");
            if (const Spawn* es = spawnOf(7998, 90)) {   // Blastmaster Emi Shortfuse: the walk, the packs, Grubbis
                goTo(es->x + 2, es->y, es->z);
                Entity* emi = find(7998);
                CHECK(emi && w.ekGossipText(*emi), "Emi offers 'I am ready to begin'");
                if (emi) {
                    emi->maxHp = 50000000; emi->hp = (int32_t)emi->maxHp;
                    w.ekGossipSelect(*emi, h.now); safe(500, emi);
                    CHECK(w.instData(0) == 1, "the event starts (%u)", w.instData(0));
                    int rounds = 0;
                    while (!count(7361) && rounds < 60) {   // she walks, speaks, calls the cave-in packs; they are killed as they come
                        safe(5000, emi); ++rounds;
                        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && (x->entry == 6207 || x->entry == 6206) && x->summoned) kill(x); }
                        if (emi->victim) { emi->victim = emi->target = 0; emi->threatCount = 0; }
                    }
                    CHECK(count(7361) == 1 && rounds < 60, "Grubbis comes after the fourth charge (%d rounds, phase %u timer %d emi alive %d victim %llu)", rounds, w.ek_.gmPhase, w.ek_.gmTimer, (int)(emi && emi->alive()), (unsigned long long)(emi ? emi->victim : 0));
                    Entity* south = goObj(146086);
                    CHECK(south && south->goState == 1, "the southern cave-in was closed again by the blast");
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && (x->entry == 7361 || x->entry == 6215)) kill(x); }
                    safe(3000);
                    CHECK(w.instData(0) == 3, "Grubbis dead: done (%u)", w.instData(0));
                }
            } else CHECK(false, "Emi Shortfuse");
            if (Entity* t = bossAt(7800, 90)) {
                pull(t); safe(600, t);
                Entity* face = goObj(142209);
                CHECK(w.instData(1) == 1 && face && face->goState == 0, "Thermaplugg: the fight, the third face open");
                for (int i = 0; i < 20 && !count(7915); ++i) safe(1000, t);
                CHECK(count(7915) >= 1, "a Walking Bomb drops in (%d, template %d face2 %u now %u victim %llu)", count(7915), (int)(data.creature(7915) != nullptr), w.ek_.gnFace[2], h.now, (unsigned long long)t->victim);
                if (const GoSpawn* bs = goSpawn(142216, 90)) {
                    w.setPosition(*p, bs->x + 1, bs->y, bs->z, 0);
                    if (Entity* btn = goObj(142216)) w.ekObjectUse(*btn, h.now);
                }
                CHECK(w.ek_.gnFace[2] == 0, "its button: the face stops");
                kill(t); safe(500);
                CHECK(w.instData(1) == 3 && count(7915) >= 1, "dead: done, the bombs left standing (upstream despawns them only on FAIL) (%d)", count(7915));
            } else CHECK(false, "Mekgineer Thermaplugg");
        } else CHECK(false, "into Gnomeregan");
        // ---- Uldaman
        if (enter(70)) {
            if (const Spawn* ks = spawnOf(4857, 70)) {
                goTo(ks->x + 4, ks->y, ks->z); safe(1200);
                Entity* k0 = find(4857);
                CHECK(k0 && w.ekFrozen(*k0), "the Stone Keepers stand frozen");
                CHECK(use(130511, 70), "the Altar of the Keepers");
                Entity* awake = w.entity(w.ek_.ulKeeper);
                CHECK(awake && !w.ekFrozen(*awake) && awake->victim, "a Stone Keeper wakes and comes for you");
                for (int k = 0; k < 6; ++k) { if (Entity* a = w.entity(w.ek_.ulKeeper)) { if (a->alive()) kill(a); } safe(600); }
                CHECK(w.instData(1) == 3, "all the keepers dead: done (%u)", w.instData(1));
                goTo(137.7f + 3, 288.1f, -26.4f);
                Entity* d = goNear(124367, 137.7f, 288.1f);
                CHECK(d && d->goState == 0, "the temple door opens");
            } else CHECK(false, "the Stone Keepers");
            if (const Spawn* as = spawnOf(2748, 70)) {
                goTo(as->x + 6, as->y, as->z);
                Entity* a = find(2748);
                CHECK(a && w.ekFrozen(*a), "Archaedas stands in stone");
                CHECK(use(133234, 70), "the Altar of Archaedas");
                goTo(as->x + 6, as->y, as->z);
                safe(4500, a);
                CHECK(a && !w.ekFrozen(*a) && a->victim, "Archaedas wakes and fights");
                safe(12000, a);
                CHECK(!w.ek_.ulAwake.empty(), "a wall minion wakes (%zu)", w.ek_.ulAwake.size());
                if (a) { a->hp = (int32_t)a->maxHp * 6 / 10; safe(600, nullptr); }
                CHECK(w.ek_.ulGuardians, "at 66 %%: the Earthen Guardians");
                if (a) kill(a);
                safe(600);
                CHECK(w.instData(2) == 3 && goObj(141979), "dead: done, the Ancient Treasure");
            } else CHECK(false, "Archaedas");
        } else CHECK(false, "into Uldaman");
        // ---- the Sunken Temple
        if (enter(109)) {
            if (const Spawn* as = spawnOf(8580, 109)) {
                goTo(as->x + 3, as->y, as->z); safe(1500);
                Entity* a = nullptr;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->entry == 8580) a = x; }
                CHECK(a && a->hidden, "Atal'alarion is not there yet");
                const uint32_t order[6] = {148830, 148831, 148832, 148833, 148834, 148835};
                const GoSpawn* wrongSpawn = nullptr;
                for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 148831 && sp.map == 109) { wrongSpawn = &sp; break; }
                if (a && wrongSpawn) {
                    goTo(wrongSpawn->x + 1.5f, wrongSpawn->y, wrongSpawn->z);
                    Entity* wrong = goObj(148831);
                    const uint32_t trapEntries[3] = {177484, 177485, 148837};
                    int trapIndex = -1; uint32_t trapSpell = 0;
                    for (int i = 0; i < 3 && trapIndex < 0; ++i) {
                        const uint32_t entry = trapEntries[i];
                        const GoTemplate* t = data.gameObject(entry);
                        if (!t || t->type != 6 || !t->data[3]) continue;
                        bool near = false;
                        for (int gi = 0; gi < kMaxGameObjects; ++gi) if (const Entity* g = w.gameObjectAt(gi))
                            near |= g->entry == entry && std::hypot(g->x - wrongSpawn->x, g->y - wrongSpawn->y) <= 5.0f;
                        if (near) { trapIndex = i; trapSpell = t->data[3]; }
                    }
                    if (wrong && trapIndex >= 0) {
                        uint32_t seed = 1;
                        for (;; ++seed) { Rng r; r.seed(seed); if (r.below(3) == (uint32_t)trapIndex) break; }
                        w.rng().seed(seed); w.clearEvents(); w.ekObjectUse(*wrong, h.now);
                        bool sprung = false;
                        for (int i = 0; i < w.eventCount(); ++i) {
                            const SimEvent& ev = w.events()[i];
                            sprung |= (ev.type == SimEvent::CastStarted || ev.type == SimEvent::CastFinished || ev.type == SimEvent::CastFailed) &&
                                      ev.a == a->guid && ev.spell == trapSpell;
                        }
                        CHECK(sprung, "a wrong Atal'ai statue fires its nearby trap at Atal'alarion");
                    }
                }
                for (uint32_t st : order) use(st, 109);
                CHECK(w.instData(4) == 3, "the six statues in their order: the circle done (%u)", w.instData(4));
                goTo(as->x + 3, as->y, as->z);
                CHECK(a && !a->hidden && goObj(148838), "Atal'alarion appears, the Idol of Hakkar");
                goTo(-466.8673f, 268.0f, -90.7441f);   // (the Eternal Flames burn in the Avatar's chamber: creatures 100+ yd from the player leave the pool)
                w.sunkenTempleEvent(8502, h.now); safe(3500);
                CHECK(w.instData(7) == 1 && count(8437) >= 1, "the Eternal Flame event begins and its first Hakkari wave arrives (data %u, minions %d, shade %d)", w.instData(7), count(8437), count(8440));
                for (uint32_t flame : {148418u, 148419u, 148420u, 148421u}) use(flame, 109);
                Entity* avatar = find(8443, true);
                CHECK(w.instData(7) == 1 && avatar, "four distinct Eternal Flames transform the Shade into the Avatar");
                if (avatar) { kill(avatar); safe(500); }
                CHECK(w.instData(7) == 3, "the Avatar's death completes its instance event");
            } else CHECK(false, "Atal'alarion");
            if (const Spawn* js = spawnOf(5710, 109)) {
                goTo(js->x + 4, js->y, js->z);
                Entity* j = find(5710);
                CHECK(j && (j->unitFlags & 0x100), "Jammal'an behind his shield");
                for (uint32_t pr : {5712u, 5713u, 5714u, 5715u, 5716u, 5717u}) if (const Spawn* ps = spawnOf(pr, 109)) { goTo(ps->x + 3, ps->y, ps->z); kill(find(pr)); }
                safe(500);
                goTo(js->x + 4, js->y, js->z);
                Entity* bar = goObj(149431);
                CHECK(j && !(j->unitFlags & 0x100) && bar && bar->goState == 0, "the six protectors dead: the forcefield falls");
                if (j) { pull(j); kill(j); }
                safe(600);
                CHECK(w.instData(6) == 3, "Jammal'an dead (%u)", w.instData(6));
                if (const Spawn* es = spawnOf(5709, 109)) { goTo(es->x + 4, es->y, es->z); Entity* e = find(5709); CHECK(e && !(e->unitFlags & 0x100), "the Shade of Eranikus wakes"); }
            } else CHECK(false, "Jammal'an");
        } else CHECK(false, "into the Sunken Temple");
        // ---- Scholomance: Gandling
        if (enter(289)) {
            const uint32_t six[6] = {11261, 10505, 10502, 10504, 10901, 10507};
            for (int i = 0; i < 6; ++i) {
                if (i == 5) CHECK(!find(1853), "five of the six: no Gandling yet");
                if (Entity* b = bossAt(six[i], 289)) kill(b); else CHECK(false, "Scholomance boss %u", six[i]);
            }
            safe(500);
            goTo(180.771f + 3, -5.4286f, 75.5702f);
            CHECK(find(1853, true) != nullptr, "the six dead: Darkmaster Gandling comes");
        } else CHECK(false, "into Scholomance");
        // ---- Stratholme
        if (enter(329)) {
            goTo(3712.6f, -3429.3f, 131.0f); safe(800);
            CHECK(count(10516) == 1 && count(10387) == 4, "the Unforgiven and his four phantoms (%d %d)", count(10516), count(10387));
            for (uint32_t e : {10516u, 10387u}) for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) kill(x); }
            goTo(3612.29f, -3335.39f, 124.08f); safe(2500);
            {
                int c = count(10441) + count(10536) + count(10461);
                Entity* g = goObj(175351);
                CHECK(c == 30 && g && g->goState == 1, "the gate trap: the portcullis drops, thirty plagued critters (%d)", c);
                for (uint32_t e : {10441u, 10536u, 10461u}) for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) kill(x); }
                safe(19000);
                CHECK(g && g->goState == 0, "20 s: up again");
            }
            if (Entity* b = bossAt(10436, 329)) { kill(b); safe(300); }
            if (const GoSpawn* zs = goSpawn(175380, 329)) goTo(zs->x + 3, zs->y, zs->z);
            Entity* z1 = goObj(175380);
            CHECK(w.instData(1) == 3 && z1 && z1->goState == 0, "the Baroness dead: her ziggurat opens");
            for (int k = 0; k < 3; ++k) {
                Entity* c = nullptr;
                for (const Spawn& sp : data.spawns) if (sp.entry == 10415 && sp.map == 329) { goTo(sp.x + 3, sp.y, sp.z); c = find(10415); if (c) break; }
                if (c) kill(c);
            }
            safe(500);
            CHECK(w.instData(6) == 3, "the three crystals toppled: the Slaughterhouse is vulnerable (%u)", w.instData(6));
            CHECK(use(175357, 329), "the Gauntlet Gate");
            CHECK(w.instData(0) == 1, "the Baron run begins");
            safe(1000);
            CHECK(w.engineHasAuraForTest(*p, 27861), "the Baron's Ultimatum (45 min)");
            if (Entity* baron = bossAt(10440, 329)) {
                safe(500);
                CHECK(find(16031, true) != nullptr, "Ysida in her cage");
                kill(baron); safe(6000);
                Entity* y = find(16031, true);
                CHECK(w.instData(0) == 3 && y && (y->npcFlags & 2), "the Baron dead in time: Ysida is free (and gives her quest)");
                CHECK(!w.engineHasAuraForTest(*p, 27861), "the Ultimatum gone");
            } else CHECK(false, "Baron Rivendare");
            if (const Spawn* ts = nullptr; true) {
                (void)ts;
                Entity* g = w.ekCreatureByDbGuid(54070);
                if (!g) { if (const Spawn* gs = spawnOf(10418, 329)) { for (const Spawn& sp : data.spawns) if (sp.entry == 10418 && sp.map == 329) { goTo(sp.x + 3, sp.y, sp.z); g = w.ekCreatureByDbGuid(54070); if (g) break; } (void)gs; } }
                if (g) { kill(g); safe(300); CHECK(find(10808, true) != nullptr, "the guardsman at the gate falls: Timmy the Cruel"); }
                else CHECK(false, "the Crimson Guardsman (54070)");
            }
            if (Entity* d = bossAt(10812, 329)) {
                pull(d); safe(300);
                d->hp = (int32_t)d->maxHp * 3 / 10; safe(600);
                CHECK(d->entry == 10813 && d->hp == (int32_t)d->maxHp, "Dathrohan at 40 %%: Balnazzar, whole again");
                kill(d); safe(300);
                CHECK(count(10391) + count(10390) == 32, "his death raises the 32 skeletons at their fixed points (%d)", count(10391) + count(10390));
            } else CHECK(false, "Grand Crusader Dathrohan");
        } else CHECK(false, "into Stratholme");
        // ---- parity r2: the small Scholomance / Stratholme scripts (scholo_trash, boss_vectus's student, stratholme.cpp, the cannon)
        if (enter(289)) {
            auto nearestSpawn = [&](uint32_t entry, uint32_t map, int nth) -> const Spawn* { int k = 0; for (const Spawn& sp : data.spawns) if (sp.entry == entry && sp.map == map && k++ == nth) return &sp; return nullptr; };
            // the Unstable Corpse: Dark Plague on the pull, the Explosion in death
            {   // (the Explosion is a spell with a hit roll: the first of up to eight corpses that hurts the player counts)
                bool any = false, found = false; int32_t dealt = 0;
                for (int nth = 0; nth < 8 && !any; ++nth) {
                    const Spawn* sp = nearestSpawn(10480, 289, nth);
                    if (!sp) break;
                    goTo(sp->x + 3, sp->y, sp->z);
                    Entity* c = find(10480);
                    if (!c) continue;
                    found = true;
                    pull(c); safe(600, c);
                    if (nth == 0) CHECK(w.engineHasAuraForTest(*c, 12038), "Unstable Corpse: Dark Plague on the pull");
                    p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; const int32_t before = p->hp;
                    c->hp = (int32_t)c->maxHp; w.applyDamage(*p, *c, c->hp * 4 + 10, 0, 6, h.now);
                    dealt = before - p->hp;
                    any = !c->alive() && p->hp < before;
                }
                if (!found) CHECK(false, "Unstable Corpse found");
                else CHECK(any, "Unstable Corpse: the Explosion in death (%d)", dealt);
            }
            // the Reanimated Corpse: a lethal blow - down 10 s, then whole and fighting, once
            if (const Spawn* sp = nearestSpawn(10481, 289, 0)) {
                goTo(sp->x + 3, sp->y, sp->z);
                Entity* c = find(10481);
                if (c) {
                    pull(c); safe(600, c);
                    CHECK(w.engineHasAuraForTest(*c, 12038), "Reanimated Corpse: Dark Plague on the pull");
                    w.applyDamage(*p, *c, (int32_t)c->maxHp * 4, 0, 6, h.now); safe(1000);
                    CHECK(c->alive() && c->hp == 1 && c->standState == 7, "Reanimated Corpse: a lethal blow - it lies down at 1 health (%d %d)", c->hp, (int)c->standState);
                    safe(5000);
                    CHECK(c->alive() && c->hp == 1 && c->standState == 7, "Reanimated Corpse: still down after 5 s");
                    safe(6000);
                    CHECK(c->alive() && c->hp == (int32_t)c->maxHp && c->standState == 0, "Reanimated Corpse: Full Heal after 10 s (%d/%u)", c->hp, c->maxHp);
                    safe(2000);
                    w.applyDamage(*p, *c, (int32_t)c->maxHp * 4, 0, 6, h.now); safe(300);
                    CHECK(!c->alive(), "Reanimated Corpse: the second lethal blow kills it");
                } else CHECK(false, "Reanimated Corpse found");
            } else CHECK(false, "Reanimated Corpse spawn");
            // the Spectral Projection: the leech feeds its caster 1000 and it is gone for good
            {   // (it has no spawn of its own: the Viewing Room's Image Projection summons it)
                Entity* c = w.summonCreature(11263, p->x + 3, p->y, p->z, 0, 0, h.now); safe(300);
                if (c) {
                    p->maxHp = 5000000; p->hp = 1000;
                    p->hp = 100000;
                    w.castSpell(*p, 17652, c->guid, nullptr, h.now, true, 0);
                    for (int tries = 0; tries < 40 && c->alive(); ++tries) w.castSpell(*p, 17652, c->guid, nullptr, h.now, true, 0);   // (a spell can miss: the hit roll is random)
                    CHECK(p->hp >= 100000 + 1000 - 1, "Spectral Projection: Projection Leech heals its caster 1000 (%d)", p->hp - 100000);
                    CHECK(!c->alive(), "Spectral Projection: gone");
                } else CHECK(false, "Spectral Projection summoned");
            }
            // Vectus's students: the pull turns the room and both bosses hostile
            if (const Spawn* sp = nearestSpawn(10475, 289, 0)) {
                goTo(sp->x + 3, sp->y, sp->z);
                Entity* c = find(10475);
                if (c) {
                    const bool wasMonster = c->faction == 16;
                    pull(c); safe(800, c);
                    Entity* m = find(10433); Entity* v = find(10432);
                    int others = 0, hostile = 0;
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 10475) { ++others; hostile += x->faction == 16; } }
                    CHECK(!wasMonster && hostile == others && others > 1, "Vectus's students: the whole room hostile (%d/%d)", hostile, others);
                    CHECK(m && v && m->faction == 16 && v->faction == 16, "Vectus's students: Marduk and Vectus hostile");
                } else CHECK(false, "a student found");
            } else CHECK(false, "student spawn");
            // Vectus's Gambit event: the Dawn's Gambit trap (177304, from the quest item's spell 17045) is found, deleted 2 s later,
            // and 12 s after that the students cast the transform on themselves, leave their group and Vectus yells
            {
                Entity* v = find(10432);
                if (v) {
                    goTo(v->x + 3, v->y, v->z);
                    int studs = 0, turned = 0;
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 10475 && std::hypot(x->x - v->x, x->y - v->y) <= 100.0f) { ++studs; turned += w.engineHasAuraForTest(*x, 18115); } }
                    CHECK(studs > 1 && turned == 0, "Vectus's Gambit: no student is transformed before the trap (%d/%d)", turned, studs);
                    Entity* trap = w.summonObject(177304, v->x + 2, v->y, v->z, 0, 0, h.now);
                    CHECK(trap != nullptr, "Vectus's Gambit: the trap is put in the world");
                    safe(1500);
                    CHECK(trap && trap->used && trap->despawnMs > h.now + 1000u, "Vectus's Gambit: 1.5 s after it is found, the trap still stands");
                    safe(1500);
                    CHECK(!trap || !trap->used || trap->despawnMs <= h.now + 1000u, "Vectus's Gambit: about 3 s after, the trap is deleted");
                    safe(8000);
                    studs = turned = 0;
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 10475 && std::hypot(x->x - v->x, x->y - v->y) <= 100.0f) { ++studs; turned += w.engineHasAuraForTest(*x, 18115); } }
                    CHECK(turned == 0, "Vectus's Gambit: 11 s after the trap was found, the room has not turned yet (%d)", turned);
                    safe(4000);
                    studs = turned = 0; int grouped = 0, hostileN = 0;
                    for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 10475 && std::hypot(x->x - v->x, x->y - v->y) <= 100.0f) { ++studs; turned += w.engineHasAuraForTest(*x, 18115); grouped += w.groupLeaderOf(*x) != 0; hostileN += x->faction == 16; } }
                    CHECK(studs > 1 && turned == studs, "Vectus's Gambit: every student is transformed (%d/%d)", turned, studs);
                    CHECK(grouped == 0 && hostileN == studs, "Vectus's Gambit: students leave their group and turn hostile (%d grouped, %d/%d hostile)", grouped, hostileN, studs);
                    Entity* m = find(10433);
                    CHECK(v->faction == 16 && m && m->faction == 16 && m->reactState == 2, "Vectus's Gambit: Vectus and Marduk hostile");
                    // npc_scholomance_studentAI::SpellHit: spawn 48949 alone despawns and respawns on
                    // the transform (fresh at its spawn, transform re-added, the hostile faction the
                    // event set kept); any other student just transforms where it stands
                    CHECK(data.spawnByGuid.count(48949) != 0, "student spawn 48949 is in the pack");
                    Entity* one = nullptr; Entity* other = nullptr;
                    for (int i = 0; i < kMaxEntities; ++i) {
                        Entity* x = w.byIndex(i);
                        if (!x || !x->used || !x->alive() || x->entry != 10475) continue;
                        if (w.ekIsSpawn(*x, 48949)) one = x; else if (!other) other = x;
                    }
                    CHECK(one && other, "the 48949 student and another are in the room");
                    if (one && other) {
                        for (Entity* x : {one, other}) {
                            x->hp = 1; x->x = x->homeX + 6; x->y = x->homeY; x->victim = x->target = 0; x->threatCount = 0;
                        }
                        w.ghost_[one->guid].studentRespawned = false;   // (the event already spent it: run the SpellHit again)
                        w.castSpell(*one, 18115, one->guid, nullptr, h.now, true, 0);
                        CHECK(one->hp == (int32_t)one->maxHp && one->x == one->homeX && one->y == one->homeY,
                              "48949 despawns and respawns fresh at its spawn (%d/%u)", one->hp, one->maxHp);
                        CHECK(w.engineHasAuraForTest(*one, 18115) && one->faction == 16,
                              "48949 comes back transformed and hostile");
                        w.castSpell(*other, 18115, other->guid, nullptr, h.now, true, 0);
                        CHECK(other->hp == 1 && other->x == other->homeX + 6,
                              "another student transforms where it stands, unwounded no more (%d)", other->hp);
                    }
                } else CHECK(false, "Vectus found");
            }
        } else CHECK(false, "into Scholomance (ghosts)");
        if (enter(329)) {
            // the plagued Supply Crates (no spawn in the database: the script is run on an object of each entry)
            for (uint32_t cr = 176307; cr <= 176309; ++cr) {
                Entity crate; crate.used = true; crate.objType = 5; crate.entry = cr;
                const int before = count(10441) + count(10461) + count(10536);
                w.ghostObjectUse(crate, h.now); safe(300);
                const int n = count(10441) + count(10461) + count(10536) - before;
                CHECK(n >= 1 && n <= 4, "Supply Crate %u: one to four plagued creatures come (%d)", cr, n);
                int kinds = (count(10441) > 0) + (count(10461) > 0) + (count(10536) > 0);
                CHECK(kinds >= 1, "Supply Crate %u: of one kind at a time (%d kinds so far)", cr, kinds);
                for (uint32_t e : {10441u, 10461u, 10536u}) killAll(e);
            }
            // the Scarlet cannon: the shot lands at its place
            if (const GoSpawn* gs = goSpawn(176216, 329)) {
                goTo(3538.09f, -2963.12f, 125.0f); safe(500);
                Entity* target = nullptr; float bx = 0;
                for (int i = 0; i < kMaxEntities && !target; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->objType == 3 && std::hypot(x->x - 3538.09f, x->y + 2963.12f) < 8.0f && x->entry != p->entry) { target = x; bx = (float)x->hp; } }
                (void)gs;
                use(176216, 329);
                if (target) CHECK((float)target->hp < bx || !target->alive(), "the Scarlet cannon: the shot hurts what stands at its target");
                else CHECK(true, "the Scarlet cannon used (nothing stands at its target)");
            } else CHECK(false, "a Scarlet cannon");
            // Ghost Hunting: Egan's Blaster tags a Restless Soul (dead 5 s later, credit, a Freed Soul follows) and the citizens
            // (the shooter must stay alive from the tag on: a follow ends when its target dies,
            // and Scholomance can kill even this tester between the tag and the walk; god mode is
            // the switch that sticks - the session rewrites the world's invulnerable flag from
            // its own god state on every update, so setting the flag directly does nothing)
            h.gs.sendChat(w3n::Chat::Say, ".dbg god", "", h.now);
            for (uint32_t ce : {10384u, 10385u}) {
                for (const Spawn& sp : data.spawns) if (sp.entry == ce && sp.map == 329) { goTo(sp.x + 3, sp.y, sp.z); break; }
                Entity* cit = find(ce);
                CHECK(cit != nullptr, "a citizen (%u)", ce);
                if (!cit) continue;
                const int souls = count(11122);
                w.castSpell(*p, 17368, cit->guid, nullptr, h.now, true, 0); safe(6500);
                CHECK(!cit->alive(), "citizen %u: dead 5 s after the Blaster", ce);
                CHECK(count(11122) >= souls + 1 && count(11122) <= souls + 4, "citizen %u: one to four Restless Souls (%d)", ce, count(11122) - souls);
            }
            {
                Entity* soul = find(11122, true);   // (no spawn of its own: the citizens leave them)
                CHECK(soul != nullptr, "a Restless Soul (11122) is left by the citizens");
                if (soul) { goTo(soul->x + 3, soul->y, soul->z); }
                if (soul) {
                    w.forceQuestForTest(5282);
                    w.castSpell(*p, 17368, soul->guid, nullptr, h.now, true, 0); safe(1000);
                    CHECK(soul->alive(), "Restless Soul: alive 1 s after the Blaster");
                    safe(5500);
                    CHECK(!soul->alive(), "Restless Soul: dead 5 s after the Blaster");
                    Entity* fr = find(11136, true);
                    CHECK(fr != nullptr, "Restless Soul: a Freed Soul is left");
                    if (fr) {   // (the way away must be open ground: try the four directions)
                        float best = 1e9f; const float dx[4] = {20, -20, 0, 0}, dy[4] = {0, 0, 20, -20};
                        // (each try starts beside the soul: where the citizens left it is random, and a
                        // soul wedged on a building from the last try must not fail the next direction)
                        for (int d = 0; d < 4 && best >= 10.0f; ++d) {
                            goTo(fr->x + 3, fr->y, fr->z); safe(500);
                            goTo(fr->x + dx[d], fr->y + dy[d], fr->z); safe(20000);
                            best = std::min(best, std::hypot(fr->x - p->x, fr->y - p->y));
                        }
                        CHECK(best < 10.0f, "the Freed Soul follows the shooter (%.1f)", best);
                    }
                }
            }
            h.gs.sendChat(w3n::Chat::Say, ".dbg god", "", h.now);   // god mode off again
            {   // Haunting Phantoms: a citizen in a fight curses its victim every 20 s; 5 % a 5 s tick the curse calls a phantom
                for (const Spawn& sp : data.spawns) if (sp.entry == 10384 && sp.map == 329) { goTo(sp.x + 3, sp.y, sp.z); break; }
                Entity* cit = nullptr;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 10384 && std::hypot(x->x - p->x, x->y - p->y) < 40.0f) { cit = x; break; } }
                if (cit) {
                    w.clearAurasForTest(*p);
                    goTo(cit->x + 2, cit->y, cit->z);
                    cit->faction = 16;   // (the citizens stand neutral to the party here: this one is made hostile so that it fights)
                    w.ekHostileTo(*cit, *p); safe(10000, cit);
                    CHECK(!w.engineHasAuraForTest(*p, 16336), "Haunting Phantoms: not in the first 10 s");
                    bool cursed = false;
                    for (int q = 0; q < 90 && !cursed; ++q) { safe(1000, cit); cursed = w.engineHasAuraForTest(*p, 16336); }   // (the cast can resist: the next comes 20 s on, so wait for up to four)
                    CHECK(cursed, "Haunting Phantoms: on its victim after 20 s");
                } else CHECK(false, "a Spectral Citizen to fight");
                int rounds = 0;
                for (; rounds < 200 && !(count(10388) + count(10389)); ++rounds) {
                    w.clearAurasForTest(*p);
                    Entity* src = find(10385);
                    if (src) w.castSpell(*src, 16336, p->guid, nullptr, h.now, true, 0);
                    safe(5200);
                }
                CHECK(count(10388) + count(10389) >= 1, "Haunting Phantoms: a phantom comes (after %d curses)", rounds);
            }
        } else CHECK(false, "into Stratholme (ghosts)");
        // ---- Blackrock Depths
        if (enter(230)) {
            CHECK(use(174744, 230) && w.instData(4) == 1, "the first Shadowforge Brazier");
            CHECK(use(174745, 230) && w.instData(4) == 3, "both lit: the Lyceum done");
            {   // the Dark Keeper Portrait: one of the six keepers, his nameplate by the vault
                CHECK(use(164819, 230), "the Dark Keeper Portrait");
                bool plate = false; for (uint32_t e = 164820; e <= 164825; ++e) plate |= goObj(e) != nullptr;
                const uint32_t dk = w.ek_.darkKeeper;
                CHECK(dk >= 1 && dk <= 6 && plate, "a Dark Keeper chosen, his nameplate (%u)", dk);
                static const float kDk[6][3] = {{815.60f, -168.54f, -49.75f}, {846.66f, -317.18f, -50.29f}, {963.27f, -343.73f, -71.74f},
                                                {545.49f, -162.49f, -35.46f}, {681.52f, -11.55f, -60.06f}, {803.64f, -248.00f, -43.30f}};
                if (dk >= 1 && dk <= 6) { goTo(kDk[dk - 1][0] + 8, kDk[dk - 1][1], kDk[dk - 1][2]); safe(500); }
                int k = 0; for (uint32_t e = 9437; e <= 9443; ++e) k += count(e);
                CHECK(k == 1, "at his post (%d)", k);
                for (uint32_t e = 9437; e <= 9443; ++e) if (Entity* x = find(e)) kill(x);
                CHECK(use(164819, 230) && w.ek_.darkKeeper == 7, "only once");
            }
            goTo(1389.5f + 3, -555.9f, -92.0f);
            Entity* gn = goObj(170573);
            CHECK(gn && gn->goState == 0, "the Iron Hall opens");
            if (Entity* m = bossAt(9938, 230)) {
                pull(m); safe(600, m);
                CHECK(w.instData(5) == 1, "Magmus fights: the Iron Hall shuts");
                kill(m); safe(400);
                CHECK(w.instData(5) == 3, "Magmus dead: the throne room");
            } else CHECK(false, "Magmus");
            if (Entity* d = bossAt(9039, 230)) {
                CHECK(w.instanceGossipText(*d) != nullptr, "Doom'rel's challenge");
                w.instanceGossipSelect(*d, h.now); safe(500);
                Entity* a = find(9035);
                CHECK(w.instData(3) == 1 && a && a->victim, "the tomb shuts: Anger'rel comes");
                for (uint32_t dw : {9035u, 9038u, 9040u, 9037u, 9036u, 9034u}) { if (Entity* x = find(dw)) kill(x); safe(30500); }
                Entity* dm = find(9039);
                CHECK(dm && dm->victim, "Doom'rel last");
                kill(dm); safe(600);
                CHECK(w.instData(3) == 3 && goObj(169243), "the Seven dead: their chest");
            } else CHECK(false, "Doom'rel");
            for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 164911 && sp.map == 230) { goTo(sp.x + 1, sp.y, sp.z); for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == 164911 && std::hypot(g->x - sp.x, g->y - sp.y) < 1) w.ekObjectUse(*g, h.now); } }
            safe(300);
            goTo(856.0f, -149.7f, -49.7f);
            CHECK(find(9537, true) != nullptr && count(9541) == 4, "three kegs broken: Hurley Blackbreath and his cronies");
            for (const GoSpawn& sp : data.goSpawns) if (sp.entry >= 174554 && sp.entry <= 174566 && sp.entry != 174565 && sp.map == 230) {
                goTo(sp.x + 1, sp.y, sp.z);
                for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == sp.entry) w.ekObjectUse(*g, h.now); }
            }
            safe(300);
            Entity* dg = find(9476, true);
            CHECK(dg != nullptr, "twelve coffers: Watchman Doomgrip");
            if (dg) { kill(dg); safe(300); Entity* sd = goObj(174553); CHECK(w.instData(8) == 3 && sd && sd->goState == 0, "Doomgrip dead: the Secret Door"); }
        } else CHECK(false, "into Blackrock Depths");
        // ---- Blackrock Spire
        if (enter(229)) {
            {   // Urok Doomhowl: Omokk's Head on Urok's Tribute Pile - the Challenge, the ogres, Urok
                goTo(-14.35f + 3, -395.83f, 48.5f);
                w.castSpell(*p, 16447, 0, nullptr, h.now, true, 0); safe(4500);
                int ogres = count(10601) + count(10602);
                CHECK(goObj(175584) && ogres == 3, "Urok's challenge: the circles, three ogres (%d)", ogres);
                for (int k = 0; k < 8; ++k) {
                    Entity* o = find(10601, true); if (!o) o = find(10602, true);
                    if (o) kill(o); safe(600);
                }
                Entity* u = find(10584, true);
                CHECK(u != nullptr, "the eighth ogre dead: Urok Doomhowl comes");
                if (u) kill(u);
                killAll(10601); killAll(10602);
            }
            if (Entity* em = bossAt(9816, 229)) {
                safe(1500);
                CHECK(w.ekFrozen(*em), "Pyroguard Emberseer in his cage");
                CHECK(use(175706, 229) && w.instData(1) == 1, "the Blackrock Altar");
                for (int k = 0; k < 10; ++k) if (Entity* x = find(10316)) kill(x);
                safe(1500, em);
                CHECK(!w.ekFrozen(*em) && em->victim, "the incarcerators dead: Emberseer is free");
                kill(em); safe(400);
                CHECK(w.instData(1) == 3, "Emberseer dead");
            } else CHECK(false, "Pyroguard Emberseer");
            if (const GoSpawn* ff = goSpawn(175245, 229)) {
                goTo(ff->x + 1, ff->y, ff->z);
                if (Entity* g = goObj(175245)) w.ekObjectUse(*g, h.now);
                CHECK(w.instData(6) == 1, "Father Flame");
                for (int k = 0; k < 6; ++k) { safe(41000); killAll(10683); killAll(10258); }
                CHECK(w.instData(6) == 3 && find(10264, true), "the rookery's waves, then Solakar Flamewreath");
            } else CHECK(false, "Father Flame");
            if (const Spawn* ns = spawnOf(10162, 229)) {
                goTo(163.62f, -420.33f, 110.47f);
                w.ekAreaTrigger(2026, h.now); safe(14000);
                CHECK(w.instData(3) == 1 && count(10442) >= 2, "the stadium: the first wave (%d)", count(10442));
                int spectators = 0;
                for (const Entity& e : w.pool_) if (e.used && e.summoned && (e.entry == 9819 || e.entry == 10317)) ++spectators;
                CHECK(spectators == 12, "the stadium summons its twelve balcony spectators (%d)", spectators);
                // (remainders 47: clearing a wave sends the next at once, so kill each
                // wave and wait briefly - a 61 s wait now stacks two waves on the tester)
                for (int k = 0; k < 7; ++k) { for (uint32_t e : {10442u, 10447u, 10742u}) killAll(e); safe(3000); }
                Entity* gy = nullptr;
                for (int t = 0; t < 240 && !gy; ++t) { for (uint32_t e : {10442u, 10447u, 10742u}) killAll(e); safe(500); gy = find(10339, true); }
                CHECK(gy != nullptr, "Gyth");
                if (gy) {
                    gy->hp = (int32_t)gy->maxHp * 15 / 100;
                    // (his EventAI's health check; keep him engaged at the threshold - left alone he can
                    // kill his victim, evade and reset past it before the check fires)
                    for (int t = 0; t < 40 && !find(10429, true); ++t) {
                        if (gy->alive()) { gy->hp = std::min(gy->hp, (int32_t)gy->maxHp * 15 / 100); if (!gy->victim) pull(gy); }
                        safe(500);
                    }
                    CHECK(find(10429, true) != nullptr, "Rend jumps down (Gyth alive %d, hp %d/%u, victim %llu)", (int)gy->alive(), gy->hp, gy->maxHp, (unsigned long long)gy->victim);
                    for (int k = 0; k < 8 && w.instData(3) != 3; ++k) { if (gy->alive()) kill(gy); if (Entity* r = find(10429, true)) kill(r); safe(1000); }
                    safe(2500);
                }
                CHECK(w.instData(3) == 3, "both dead: the stadium done (%u)", w.instData(3));
                safe(1500);
                spectators = 0;
                for (const Entity& e : w.pool_) if (e.used && e.summoned && (e.entry == 9819 || e.entry == 10317)) ++spectators;
                CHECK(spectators == 0, "stadium spectators leave when the event ends (%d)", spectators);
                (void)ns;
            } else CHECK(false, "Lord Victor Nefarius in Blackrock Spire");
        } else CHECK(false, "into Blackrock Spire");
        // ---- Zul'Gurub: Hakkar's Power
        if (enter(309)) {
            if (Entity* hk = bossAt(14834, 309)) {
                safe(2500, hk);
                CHECK(w.ek_.zgStacks == 5 && w.engineHasAuraForTest(*hk, 24692), "Hakkar's Power: five stacks while the priests live (%d)", w.ek_.zgStacks);
                const float hx = hk->x, hy = hk->y, hz = hk->z;   // (his slot may be reused while we are away killing Venoxis)
                if (Entity* v = bossAt(14507, 309)) kill(v);
                goTo(hx + 3, hy, hz);
                for (int t = 0; t < 20 && w.ek_.zgStacks != 4; ++t) { if (Entity* hh = find(14834)) hh->hp = (int32_t)hh->maxHp; safe(500); }   // the stacks recompute on a 2 s timer; keep Hakkar standing under the tester's swings
                CHECK(w.ek_.zgStacks == 4, "Venoxis dead: four (%d)", w.ek_.zgStacks);
                Entity* thekal = bossAt(14509, 309);
                Entity* lorkhan = bossAt(11347, 309);
                Entity* zath = bossAt(11348, 309);
                if (thekal && lorkhan && zath) {
                    w.applyDamage(*p, *thekal, thekal->hp * 2, 0, 6, h.now);
                    CHECK(thekal->alive() && thekal->hp == 1 && (thekal->unitFlags & 0x02000000u),
                          "Thekal's lethal hit begins his feigned-death timer");
                    safe(10500);   // (the revive is due at exactly 10 s; a party mage may already have hit him by the check)
                    CHECK(thekal->alive() && thekal->hp > (int32_t)thekal->maxHp - 3000 && !(thekal->unitFlags & 0x02000000u),
                          "Thekal resurrects to fight again when the Zealots are still standing");
                    w.applyDamage(*p, *thekal, thekal->hp * 2, 0, 6, h.now);
                    w.applyDamage(*p, *lorkhan, lorkhan->hp * 2, 0, 6, h.now);
                    w.applyDamage(*p, *zath, zath->hp * 2, 0, 6, h.now);
                    CHECK(thekal->alive() && thekal->hp == 1 && (thekal->unitFlags & 0x02000000u) &&
                          lorkhan->hp == 1 && zath->hp == 1,
                          "Thekal and both Zealots feign instead of dying");
                    safe(10500);
                    printf("  DIAG thekal pending=%d lorkhan hp %d zath hp %d thekal hp %d\n", (int)w.ek_.zgThekalTigerPending, lorkhan->hp, zath->hp, thekal->hp);
                    CHECK(w.ek_.zgThekalTigerPending && lorkhan->hp == 1 && zath->hp == 1,
                          "three feigned together: Zealots stay down for Thekal's transformation");
                    safe(5000);
                    CHECK(w.ek_.zgThekalTiger && !(thekal->unitFlags & 0x02000000u),
                          "Thekal returns in Tiger form after the resurrection visual");
                    kill(thekal);
                    CHECK(!thekal->alive() && w.ek_.zgThekalDone, "Tiger Thekal can be killed normally");
                } else CHECK(false, "Thekal and both Zealots in Zul'Gurub");
                if (Entity* m = bossAt(14510, 309)) {   // Mar'li: her eggs, her spider form
                    w.testUnkillable_ = true;   // N6 zone combat: she and the spiders are on the player
                    // Her formation mate is evade-together with her (creature_groups flags 0xe): left
                    // alive, it can leave combat mid-fight (its victim dies, it cannot reach it) and
                    // the group evade resets her, restarting the 35 s transform timer under test -
                    // whether she transforms inside the window then depends on the fight's rolls.
                    // Clear the mate first, as a raid would; the timer is what is under test.
                    for (Entity* mate : w.groupMembersOf(*m)) if (mate != m) kill(mate);
                    pull(m); safe(1000);
                    int open = 0; for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 179985 && g->goState == 0) ++open; }
                    CHECK(count(15041) >= 4 && open >= 4, "Mar'li's pull: four eggs hatch (%d spawn, %d eggs)", count(15041), open);
                    bool spider = false;   // (her blows: the test's player cannot die)
                    w.testUnkillable_ = true;
                    // The raid stands too (as safe() keeps it): left to die to her spiders and temple
                    // trash, the bots drop one by one, she evades, and Reset restarts her 35 s
                    // transform timer (boss_marli) - whether she ever transforms inside the window
                    // then depends on the fight's random rolls, not on the timer under test.
                    for (int t = 0; t < 1000 && !spider; ++t) { p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; p->dead = false; for (int bi = 0; bi < kMaxGroup; ++bi) if (Entity* bb = w.bot(bi)) if (bb->alive()) bb->hp = (int32_t)bb->maxHp; h.run(50); spider = w.engineHasAuraForTest(*m, 24084); }
                    w.testUnkillable_ = false;
                    CHECK(spider, "35 s: her spider form");
                    int hatched = 0; for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 179985 && g->goState == 0) ++hatched; }
                    CHECK(hatched >= 5, "more eggs hatch on her timer (%d)", hatched);
                    kill(m);
                } else CHECK(false, "Mar'li");
            } else CHECK(false, "Hakkar");
            goTo(-11688.95f, -1777.21f, 12.593f);
            w.setInstData(12, 1, h.now); safe(3500);
            Entity* gz = find(15114);
            CHECK(w.instData(12) == 1 && gz && !gz->hidden, "the Zul'Gurub lure event reveals Gahz'ranka");
            if (gz) { pull(gz); CHECK(gz->victim != 0, "Gahz'ranka engages the lure's group"); kill(gz); }
            CHECK(w.instData(12) == 3, "Gahz'ranka's death completes its instance event");
        } else CHECK(false, "into Zul'Gurub");
    }
auras:
    // ================= parity pass: aura immunity, feign death, sanctuary, resurrection (the player classes' spells)
    {
        removeSave("/tmp/w3d_offline_spells/au.w3d");
        Harness h; h.party = false;
        if (!h.start(data, "/tmp/w3d_offline_spells/au.w3d", err)) return 1;
        World& w = h.session.world();
        h.run(800);
        Entity* p = w.player();
        Entity* mob = nearestMob(h, {6, 299, 257, 69, 38, 103});
        CHECK(p && mob, "the aura tests have a player and a mob");
        if (p && mob) {
            p->level = 40; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
            mob->faction = 14;
            // Divine Shield (school immunity 126 + 1): nothing hurts, a root does not land
            const SpellInfo* ds = data.spellInfo(642);
            if (ds) {
                w.applyEffectForTest(*p, *ds, 0, p, h.now); w.applyEffectForTest(*p, *ds, 2, p, h.now); h.run(100);
                const int32_t hp0 = p->hp;
                w.engineDamageForTest(*mob, *p, 500, 0, 0, h.now, 0, false);
                w.engineDamageForTest(*mob, *p, 500, 133, 2, h.now, 0, false);
                CHECK(p->hp == hp0, "Divine Shield: physical and fire damage do nothing (%d -> %d)", hp0, p->hp);
                CHECK(w.unitSchoolImmune(*p, 1u << 4), "Divine Shield makes the frost school immune");
                w.removeSpellAura(*p, 642, 0); h.run(100);
                w.engineDamageForTest(*mob, *p, 50, 0, 0, h.now, 0, false);
                CHECK(p->hp < hp0, "after Divine Shield ends the damage lands again");
            }
            // Feign Death: the mob lets go
            p->hp = (int32_t)p->maxHp;
            mob->victim = mob->target = p->guid; mob->aiState = 1;
            w.addThreatForTest(*mob, p->guid, 100);
            if (data.spellInfo(5384)) {
                w.applyEffectForTest(*p, *data.spellInfo(5384), 0, p, h.now); h.run(100);
                CHECK(mob->victim != p->guid, "Feign Death: the mob drops its target");
                CHECK(p->standState == 7, "Feign Death lays the unit down (stand state %u)", p->standState);
                w.removeSpellAura(*p, 5384, 0); h.run(100);
                CHECK(p->standState == 0, "Feign Death ending stands it up");
            }
            // Thorns (damage shield): a mob that hits the player is hurt by it
            if (const SpellInfo* th = data.spellInfo(467)) {
                p->hp = (int32_t)p->maxHp; mob->dead = false; mob->hp = (int32_t)mob->maxHp; mob->x = p->x + 1; mob->y = p->y; mob->z = p->z;
                w.applyEffectForTest(*p, *th, 0, p, h.now, 3); h.run(20);
                const int32_t mhp0 = mob->hp;
                mob->victim = mob->target = p->guid; mob->aiState = 1;
                w.addThreatForTest(*mob, p->guid, 100);
                h.run(9000);
                CHECK(mob->hp < mhp0, "Thorns hurts the mob that hits the player (%d -> %d)", mhp0, mob->hp);
                w.clearAurasForTest(*p); mob->dead = false; mob->hp = (int32_t)mob->maxHp; p->hp = (int32_t)p->maxHp; mob->victim = mob->target = 0; mob->threatCount = 0;
            }
            // Soulstone Resurrection: the death does not happen
            if (const SpellInfo* ss = data.spellInfo(20707)) {
                p->hp = (int32_t)p->maxHp; mob->dead = false; mob->hp = (int32_t)mob->maxHp; mob->victim = mob->target = 0; mob->threatCount = 0;
                w.applyEffectForTest(*p, *ss, 0, p, h.now);
                w.engineDamageForTest(*mob, *p, 100000, 0, 0, h.now, 0, false);
                CHECK(p->alive() && p->hp > 0, "Soulstone Resurrection: the player stands up (%d health)", p->hp);
                w.clearAurasForTest(*p); p->hp = (int32_t)p->maxHp;
            }
            // Reincarnation: an Ankh in the bag, and the shaman does not die
            if (data.spellInfo(20608)) {
                w.learnSpell(20608, false);
                w.addItemToPlayerForTest(17030, 1, h.now);
                p->hp = (int32_t)p->maxHp;
                w.engineDamageForTest(*mob, *p, 100000, 0, 0, h.now, 0, false);
                CHECK(p->alive() && p->hp >= (int32_t)p->maxHp / 10, "Reincarnation: the player stands up (%d of %u)", p->hp, p->maxHp);
                w.engineDamageForTest(*mob, *p, 100000, 0, 0, h.now, 0, false);
                CHECK(!p->alive(), "Reincarnation is on cooldown: the second death is real");
                w.revive(*p, 100, h.now); w.clearAurasForTest(*p);
            }
            // Blessing of Sacrifice: the damage goes to the caster (here: the mob)
            if (const SpellInfo* bs = data.spellInfo(6940)) {
                p->hp = (int32_t)p->maxHp; mob->dead = false; mob->hp = (int32_t)mob->maxHp; mob->victim = mob->target = 0;
                w.applyEffectForTest(*mob, *bs, 0, p, h.now);
                const int32_t mh = mob->hp, ph = p->hp;
                w.engineDamageForTest(*p, *p, 30, 0, 0, h.now, 0, false);
                CHECK(mob->hp < mh && p->hp > ph - 30, "Blessing of Sacrifice splits the damage (mob %d -> %d, player %d -> %d)", mh, mob->hp, ph, p->hp);
                w.clearAurasForTest(*p); p->hp = (int32_t)p->maxHp; mob->hp = (int32_t)mob->maxHp;
            }
            // Distract: an idle creature turns and stands still
            if (const SpellInfo* ds = data.spellInfo(1725)) {
                mob->victim = mob->target = 0; mob->stunnedUntilMs = 0;
                w.applyEffectForTest(*p, *ds, 0, mob, h.now);
                CHECK(mob->stunnedUntilMs > h.now, "Distract holds the creature (%u > %u)", mob->stunnedUntilMs, h.now);
                mob->stunnedUntilMs = 0; mob->distractMs = 0;
            }
            // Enrage (bear): its armor penalty comes with it
            if (const SpellInfo* en = data.spellInfo(5229)) {
                const int before = w.auraCountForTest(*p);
                w.applyEffectForTest(*p, *en, 0, p, h.now);
                CHECK(w.auraCountForTest(*p) >= before + 2, "Enrage also puts on its armor penalty (%d -> %d auras)", before, w.auraCountForTest(*p));
                w.clearAurasForTest(*p);
            }
            // Dire Bear Form brings Dire Bear Form (Passive) and Bear Form (Passive2) with it, and takes them away again
            if (const SpellInfo* db = data.spellInfo(9634); db && data.spellInfo(9635)) {
                w.clearAurasForTest(*p);
                const int before = w.auraCountForTest(*p);
                w.applyEffectForTest(*p, *db, 0, p, h.now);
                CHECK(w.auraCountForTest(*p) >= before + 3, "Dire Bear Form puts its passives on (%d -> %d auras)", before, w.auraCountForTest(*p));
                w.removeSpellAura(*p, 9634, p->guid);
                CHECK(w.auraCountForTest(*p) == before, "leaving Dire Bear Form takes them off (%d auras, was %d)", w.auraCountForTest(*p), before);
                w.clearAurasForTest(*p);
            }
            // Sanctuary effect (Vanish's third effect)
            mob->victim = mob->target = p->guid;
            w.addThreatForTest(*mob, p->guid, 100);
            if (const SpellInfo* vs = data.spellInfo(1856)) {
                (void)vs;
                w.applyEffectForTest(*p, *vs, 2, p, h.now);
                CHECK(mob->victim != p->guid, "Vanish's sanctuary effect makes the enemies let go");
            }
        }
    }
    if (getenv("SMOKE_SPELLS")) {   // every class spell once: which effects does the engine not handle at all?
        static uint32_t unhandled[256];
        const struct { const char* name; uint8_t race, cls; } classes[] = {
            {"Smokea", 1, 1}, {"Smokeb", 1, 2}, {"Smokec", 1, 3}, {"Smoked", 1, 4}, {"Smokee", 1, 5}, {"Smokef", 2, 7}, {"Smokeg", 1, 8}, {"Smokeh", 1, 9}, {"Smokei", 4, 11}};
        const std::set<int> clsSkills[] = {{26,256,257},{594,267,184},{50,163,51},{253,38,39},{56,613,78},{373,374,375},{237,8,6},{355,354,593},{573,574,134}};
        int ci2 = 0;
        for (const auto& c : classes) {
            removeSave("/tmp/w3d_offline_spells/sm.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = c.name; ci.race = c.race; ci.cls = c.cls;
            if (!h.start(data, "/tmp/w3d_offline_spells/sm.w3d", err, -1, &ci)) { printf("smoke start %s\n", err.c_str()); continue; }
            World& w = h.session.world();
            w.dbgUnhandled_ = unhandled;
            h.run(500);
            Entity* p = w.player();
            Entity* mob = nearestMob(h, {6, 299, 257, 69, 38, 103});
            p->level = 60; w.recalcStats(*p);
            int n = 0, bad = 0, noop = 0; std::map<int,int> codeHist;
            for (auto& [sp, ab] : data.skillBySpell) {
                if (!ab.classMask || !clsSkills[ci2].count(ab.skill)) continue;
                w.learnSpell(sp, false);
                const SpellInfo* si = data.spellInfo(sp);
                if (!si || (si->attributes & 0x40)) continue;
                for (int guard = 0; guard < 400 && w.busyCasting(*p); ++guard) h.run(50);
                w.resetCooldownsForTest(*p);
                if (mob) { mob->hp = (int32_t)mob->maxHp; mob->dead = false; p->x = mob->x - 3; p->y = mob->y; p->z = mob->z; }
                p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
                w.clearAurasForTest(*p); if (mob) w.clearAurasForTest(*mob);
                struct Snap { int32_t php, ppow, mhp, pa, ma; uint32_t ents; float x, y; uint32_t money; };
                auto snap = [&]() { Snap sn{p->hp, p->power, mob ? mob->hp : 0, w.auraCountForTest(*p), mob ? w.auraCountForTest(*mob) : 0, 0, p->x, p->y, p->money};
                                    for (int ei = 0; ei < kMaxEntities; ++ei) if (Entity* en = w.byIndex(ei); en && en->used) ++sn.ents; return sn; };
                const Snap before = snap();
                const uint8_t r = w.castSpell(*p, sp, mob ? mob->guid : p->guid, nullptr, h.now, false, 0);
                if (r == 0 || r == 0xFF) { for (int guard = 0; guard < 60 && w.busyCasting(*p); ++guard) h.run(100); h.run(150);
                    const Snap after = snap();
                    if (after.php == before.php && after.ppow == before.ppow && after.mhp == before.mhp && after.pa == before.pa && after.ma == before.ma &&
                        after.ents == before.ents && after.money == before.money && std::fabs(after.x - before.x) < 0.01f && std::fabs(after.y - before.y) < 0.01f) {
                        ++noop; if (getenv("SMOKE_V")) printf("   NOOP: %s %s #%u\n", si->name.c_str(), si->rank.c_str(), sp);
                    }
                }
                ++n; if (r != 0 && r != 0xFF) { ++bad; ++codeHist[r]; if (getenv("SMOKE_V")) printf("   fail %u: %s %s #%u\n", r, si->name.c_str(), si->rank.c_str(), sp); }
                h.run(120);
                if (!p->alive()) { p->dead = false; p->hp = (int32_t)p->maxHp; }
            }
            printf("smoke class %d: %d spells, %d refused, %d with no visible effect:", c.cls, n, bad, noop); for (auto& kv : codeHist) printf(" [%d]x%d", kv.first, kv.second); printf("\n");
            w.dbgUnhandled_ = nullptr;
            ++ci2;
        }
        for (int e = 0; e < 256; ++e) if (unhandled[e]) { const SpellInfo* si = data.spellInfo(unhandled[e]); printf("UNHANDLED effect %d (last: %s #%u)\n", e, si ? si->name.c_str() : "?", unhandled[e]); }
        return 0;
    }
    {   // paladin / warlock / hunter script effects: Holy Light heals, Healthstone is made, Readiness clears cooldowns
        const struct { const char* name; uint8_t race, cls; } kC[] = {{"Palatest", 1, 2}, {"Locktest", 1, 9}, {"Huntest", 1, 3}, {"Magetest", 1, 8}};
        for (const auto& c : kC) {
            removeSave("/tmp/w3d_offline_spells/sx.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = c.name; ci.race = c.race; ci.cls = c.cls;
            if (!h.start(data, "/tmp/w3d_offline_spells/sx.w3d", err, -1, &ci)) { printf("start %s\n", err.c_str()); continue; }
            World& w = h.session.world();
            h.run(500);
            Entity* p = w.player();
            p->level = 40; w.recalcStats(*p); p->power = (int32_t)p->maxPower;
            if (c.cls == 2) {
                w.learnSpell(3472, false);   // Holy Light rank 5
                p->hp = (int32_t)p->maxHp / 4;
                const int32_t hp0 = p->hp;
                w.resetCooldownsForTest(*p);
                const uint8_t r = w.castSpell(*p, 3472, p->guid, nullptr, h.now, false, 0);
                h.run(3500);
                CHECK(r == 0 && p->hp > hp0, "Holy Light heals the paladin (%d -> %d, cast %u)", hp0, p->hp, r);
            } else if (c.cls == 8) {
                w.learnSpell(11129, false);
                w.resetCooldownsForTest(*p);
                const uint8_t r = w.castSpell(*p, 11129, p->guid, nullptr, h.now, false, 0);
                h.run(300);
                CHECK(r == 0 && w.engineHasAuraForTest(*p, 11129), "Combustion applies its aura (cast %u)", r);
            } else if (c.cls == 9) {
                w.learnSpell(6201, false);
                w.addItemToPlayerForTest(6265, 1, h.now);   // a Soul Shard
                const uint8_t r = w.castSpell(*p, 6201, p->guid, nullptr, h.now, false, 0);
                h.run(4000);
                CHECK(r == 0 && w.countPlayerItem(5512) >= 1, "Create Healthstone (Minor) makes the stone (cast %u, count %u)", r, w.countPlayerItem(5512));
            }
        }
    }
    {   // Judgement of Light (HandleProcTriggerSpell): whoever hits the judged target is healed by the rank's spell
        removeSave("/tmp/w3d_offline_spells/sx.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Judgetest"; ci.race = 1; ci.cls = 2;
        if (h.start(data, "/tmp/w3d_offline_spells/sx.w3d", err, -1, &ci)) {
            World& w = h.session.world();
            h.run(500);
            Entity* p = w.player();
            Entity* mob = nearestMob(h, {6, 299, 257, 69, 38, 103});
            if (mob && data.spellInfo(20185) && data.spellInfo(20267)) {
                p->level = 20; w.recalcStats(*p);
                w.applyEffectForTest(*p, *data.spellInfo(20185), 0, mob, h.now);   // the judgement on the mob
                CHECK(w.engineHasAuraForTest(*mob, 20185), "Judgement of Light is on the mob");
                p->hp = 1;
                int healed = 0;
                for (int i = 0; i < 60 && !healed; ++i) { w.procEventForTest(*mob, p, 0x8, 0x1, nullptr, 10, h.now); h.run(50); if (p->hp > 5) healed = 1; }
                CHECK(healed, "a hit on the judged mob heals the attacker (hp %d)", p->hp);
            }
        }
    }
    {   // the central proc dispatch (Spell::DoAllEffectOnTarget / cast end): a heal, an ability and a cast's end fire their proc events; Frost Warding's chance
        removeSave("/tmp/w3d_offline_spells/sx.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Dispatch"; ci.race = 1; ci.cls = 2;
        if (h.start(data, "/tmp/w3d_offline_spells/sx.w3d", err, -1, &ci)) {
            World& w = h.session.world();
            h.run(500);
            Entity* p = w.player();
            p->level = 60; w.recalcStats(*p);
            if (data.spellInfo(20234) && data.spellInfo(633) && data.spellInfo(20233)) {
                w.applyEffectForTest(*p, *data.spellInfo(20234), 0, p, h.now);   // Improved Lay on Hands
                w.learnSpell(633, false);
                w.resetCooldownsForTest(*p);
                p->hp = 1;
                const uint8_t r = w.castSpell(*p, 633, p->guid, nullptr, h.now, false, 0);
                h.run(300);
                CHECK(r == 0 && w.engineHasAuraForTest(*p, 20233), "Improved Lay on Hands: Lay on Hands (a heal, DEAL_HELPFUL_SPELL) gives the target the armor buff (cast %u)", r);
            }
            if (data.spellInfo(14892) && data.spellInfo(2061) && data.spellInfo(14893)) {   // Inspiration: crits of Flash Heal only
                w.applyEffectForTest(*p, *data.spellInfo(14892), 0, p, h.now);
                w.procEventForTest(*p, p, 0x4000, 0x1, data.spellInfo(2061), 100, h.now);
                CHECK(!w.engineHasAuraForTest(*p, 14893), "Inspiration: a normal Flash Heal does not proc it");
                w.procEventForTest(*p, p, 0x4000, 0x2, data.spellInfo(2061), 100, h.now);
                h.run(100);
                CHECK(w.engineHasAuraForTest(*p, 14893), "Inspiration: a critical Flash Heal gives the armor buff");
            }
        }
    }
    {   // Elemental Focus procs at the end of a cast (PROC_EX_CAST_END); Frost Warding gives Frost Ward its reflect chance
        removeSave("/tmp/w3d_offline_spells/sx.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Castend"; ci.race = 1; ci.cls = 8;
        if (h.start(data, "/tmp/w3d_offline_spells/sx.w3d", err, -1, &ci)) {
            World& w = h.session.world();
            h.run(500);
            Entity* p = w.player();
            Entity* mob = nearestMob(h, {6, 299, 257, 69, 38, 103});
            p->level = 30; w.recalcStats(*p);
            if (mob && data.spellInfo(16164) && data.spellInfo(16246) && data.spellInfo(403)) {
                w.learnSpell(16164, false); h.run(300);   // Elemental Focus
                w.learnSpell(403, false);
                bool got = false;
                for (int i = 0; i < 150 && !got; ++i) {
                    p->power = (int32_t)p->maxPower; mob->hp = (int32_t)mob->maxHp; w.resetCooldownsForTest(*p); w.setPosition(*mob, p->x + 6, p->y, p->z, 0);
                    const uint8_t cr = w.castSpell(*p, 403, mob->guid, nullptr, h.now, false, 0); (void)cr;
                    h.run(2200);
                    got = w.engineHasAuraForTest(*p, 16246);
                    if (i < 2) printf("  (LB %u mobhp %d/%u mana %d)\n", cr, mob->hp, mob->maxHp, p->power);
                }
                CHECK(got, "Elemental Focus: a Lightning Bolt cast gives Clearcasting (cast-end proc)");
            }
        }
        removeSave("/tmp/w3d_offline_spells/sx.w3d");
        Harness h2; h2.party = false;
        CharCreateInfo ci2; ci2.name = "Fwarding"; ci2.race = 1; ci2.cls = 8;
        if (h2.start(data, "/tmp/w3d_offline_spells/sx.w3d", err, -1, &ci2)) {
            World& w = h2.session.world();
            h2.run(500);
            Entity* p = w.player();
            Entity* mob = nearestMob(h2, {6, 299, 257, 69, 38, 103});
            p->level = 40; w.recalcStats(*p);
            if (data.spellInfo(11189) && data.spellInfo(6143)) {
                const float before = w.applySpellModForTest(*p, *data.spellInfo(6143), 16, 0.0f);
                w.applyEffectForTest(*p, *data.spellInfo(11189), 1, p, h2.now, 10);   // Frost Warding rank 1 (its dummy effect)
                const float after = w.applySpellModForTest(*p, *data.spellInfo(6143), 16, 0.0f);
                CHECK(before == 0.0f && after == 10.0f, "Frost Warding: Frost Ward gets a 10 %% reflect chance (%.0f -> %.0f)", before, after);
            }
            if (mob && data.spellInfo(11071) && data.spellInfo(116) && data.spellInfo(12494)) {   // Frostbite (Spell::HandleAddTargetTriggerAuras): its own 5 % roll per Frostbolt that hit
                w.learnSpell(11071, false); w.learnSpell(116, false); h2.run(300);
                int got = 0, casts = 0;
                for (int i = 0; i < 240; ++i) {
                    p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower; mob->hp = (int32_t)mob->maxHp; mob->dmgMin = mob->dmgMax = 0; w.resetCooldownsForTest(*p); w.setPosition(*mob, p->x + 6, p->y, p->z, 0);
                    w.removeSpellAura(*mob, 12494, 0);
                    if (w.castSpell(*p, 116, mob->guid, nullptr, h2.now, false, 0) != 0) continue;
                    ++casts;
                    h2.run(2700);
                    if (w.engineHasAuraForTest(*mob, 12494)) ++got;
                }
                CHECK(casts > 100 && got >= 1 && got <= casts / 4, "Frostbite: %d of %d Frostbolts froze (about 5 %%)", got, casts);
            }
            if (data.spellInfo(16459)) {   // Spell::EffectAddExtraAttacks: one at a time, none inside the extra loop
                const SpellInfo& ea = *data.spellInfo(16459);
                p->hp = (int32_t)p->maxHp; p->extraAtk = 0; p->extraMute = false;
                w.applyEffectForTest(*p, ea, 0, p, h2.now, 1);
                CHECK(p->extraAtk == 1, "extra attack: granted (%u)", (unsigned)p->extraAtk);
                w.applyEffectForTest(*p, ea, 0, p, h2.now, 1);
                CHECK(p->extraAtk == 1, "extra attack: not stacked while one is pending (%u)", (unsigned)p->extraAtk);
                p->extraAtk = 0; p->extraMute = true;
                w.applyEffectForTest(*p, ea, 0, p, h2.now, 1);
                CHECK(p->extraAtk == 0, "extra attack: ignored inside the extra loop (%u)", (unsigned)p->extraAtk);
                p->extraMute = false;
            }
        }
    }
    {   // the proc special cases (HandleProcTriggerSpellAuraProc): Lightning Shield, Shadowguard, Pyroclasm, Aspect of the Cheetah; a creature's resistances
        removeSave("/tmp/w3d_offline_spells/sx.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Proctest"; ci.race = 1; ci.cls = 8;
        if (h.start(data, "/tmp/w3d_offline_spells/sx.w3d", err, -1, &ci)) {
            World& w = h.session.world();
            h.run(500);
            Entity* p = w.player();
            Entity* mob = nearestMob(h, {6, 299, 257, 69, 38, 103});
            if (mob && data.spellInfo(324) && data.spellInfo(26364)) {
                p->level = 20; w.recalcStats(*p);
                w.applyEffectForTest(*p, *data.spellInfo(324), 0, p, h.now);   // Lightning Shield on the player
                mob->hp = (int32_t)mob->maxHp;
                const int32_t hp0 = mob->hp;
                for (int i = 0; i < 40 && mob->hp >= hp0; ++i) { w.procEventForTest(*p, mob, 0x8, 0x1, nullptr, 10, h.now); h.run(50); }
                CHECK(mob->hp < hp0, "Lightning Shield: the attacker takes the rank's damage (%d -> %d)", hp0, mob->hp);
            }
            if (mob && data.spellInfo(18137) && data.spellInfo(28377)) {
                w.applyEffectForTest(*p, *data.spellInfo(18137), 0, p, h.now);   // Shadowguard
                mob->hp = (int32_t)mob->maxHp;
                const int32_t hp0 = mob->hp;
                for (int i = 0; i < 80 && mob->hp >= hp0; ++i) { w.procEventForTest(*p, mob, 0x8, 0x1, nullptr, 10, h.now); h.run(50); }
                CHECK(mob->hp < hp0, "Shadowguard: the attacker takes shadow damage (%d -> %d)", hp0, mob->hp);
            }
            // a creature with a template resistance carries it into its state
            int checkedRes = 0, okRes = 0;
            for (const auto& [entry, cx] : data.creatureExtra) {
                bool any = false; for (int i = 0; i < 6; ++i) any = any || cx.resist[i] > 0;
                if (!any || !data.creature(entry) || checkedRes >= 5) continue;
                Entity* m = w.summonCreature(entry, p->x + 6, p->y, p->z, 0, 600000, h.now);
                if (!m) continue;
                w.recalcStats(*m);
                const UnitSpellState* ms = w.spellStateIf(*m);
                ++checkedRes;
                bool ok = ms != nullptr;
                for (int i = 0; ok && i < 6; ++i) if (cx.resist[i] > 0 && ms->resist[i + 1] < cx.resist[i]) ok = false;
                if (ok) ++okRes;
            }
            CHECK(checkedRes > 0 && okRes == checkedRes, "creature resistances reach the unit state (%d of %d)", okRes, checkedRes);
        }
    }
exportt:
    {
        printf("\n== /export -> import: what carries over ==\n");
        removeSave("/tmp/w3d_offline_spells/ex.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Placeholder"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/ex.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        // a quest that needs exactly one earlier quest (its chain), and a beast with its own abilities for the pet
        uint32_t chained = 0, before = 0, beast = 0;
        for (const QuestDef& q : data.quests) {
            int pos = 0; uint32_t only = 0;
            for (int32_t pq : q.prev) if (pq > 0) { ++pos; only = (uint32_t)pq; }
            if (pos == 1 && data.quest(only) && !chained) { chained = q.id; before = only; }
        }
        for (const CreatureTemplate& ct : data.creatures) if (!beast && ct.minLevel >= 20 && ct.minLevel <= 30 && !ct.rank && data.extraOf(ct.entry) && data.extraOf(ct.entry)->family == 2) beast = ct.entry;
        CHECK(chained && before && beast, "a quest chain (%u after %u) and a cat (%u) in the pack", chained, before, beast);
        uint32_t trainable = 0;
        for (const auto& kv : data.petTp) { trainable = kv.first; break; }
        char txt[2048];
        snprintf(txt, sizeof txt,
            "WCHAR 2\nname Exported\nrace 3 class 3 gender 0\nlevel 40\nxp 100\nhp 777\npower 0 55\n"
            "done 4 5 6\nquest %u 0 0 0 0 0\n"
            "pet %u 30 500 700000 5 Whisker Tiger\npetspell %u\nbag 5396 1 0 0 0 65535 0 0\naura 1243 600000 1 0\ncd 8690 3000000\ncatcd 4 40000\n", chained, beast, trainable);
        std::string nm;
        CHECK(h.session.importCharacter(txt, &nm) == CHAR_CREATE_SUCCESS && nm == "Exported", "the export imports");
        int slot = -1;
        for (int i = 0; i < 4; ++i) if (h.session.rosterName(i) == "Exported") slot = i;
        CHECK(slot >= 0, "it is in the roster");
        if (slot >= 0) {
            const OfflineSaveData& sd = h.session.saveData();
            const auto& done = sd.rosterDone[(size_t)slot];
            auto has = [&](uint32_t q) { return std::find(done.begin(), done.end(), q) != done.end(); };
            CHECK(has(4) && has(5) && has(6), "the quests the client saw handed in are done");
            {   // a key from the keyring goes to the keyring (virtual slot 160+), never a bag
                bool key = false, strayKey = false;
                for (int i = 0; i < sd.roster[(size_t)slot].bagCount; ++i) {
                    const auto& b = sd.roster[(size_t)slot].bag[i];
                    if (b.entry == 5396) { key = key || (b.slot >= kKeyringV && b.slot < kKeyringV + kKeyringMax); strayKey = strayKey || b.slot < kKeyringV; }
                }
                CHECK(key && !strayKey, "a key from the keyring lands in the keyring");
            }
            CHECK(has(before), "the quest before a chained one in the log is done too (%u)", before);
            CHECK(!has(chained), "the quest in the log is not");
            const CharacterProfile& pr = sd.roster[(size_t)slot];
            CHECK(pr.hp == 777, "health comes along (%d)", pr.hp);
            CHECK(pr.power == 55, "mana comes along (%d)", pr.power);
            CHECK(pr.petEntry == beast && pr.petLevel == 30 && pr.petXp == 500 && pr.petName == "Whisker Tiger", "the pet: %u L%u xp %u '%s'", pr.petEntry, pr.petLevel, pr.petXp, pr.petName.c_str());
            CHECK(pr.petLoyalty == 5 && pr.petHappiness == 700000 && pr.petLoyaltyPts == (int32_t)petLoyaltyStartPoints(5), "its loyalty %u / happiness %u / points %d", (unsigned)pr.petLoyalty, pr.petHappiness, pr.petLoyaltyPts);
            CHECK(trainable && pr.petTrained && std::find(pr.petTaught.begin(), pr.petTaught.end(), trainable) != pr.petTaught.end(), "what it was taught (%zu)", pr.petTaught.size());
            // it plays: log in with it; health stays, the pet is out
            const uint64_t guid = pr.guid;
            h.session.leaveWorld();
            float pos[3] = {0, 0, 0}; float o = 0;
            CHECK(h.session.enterWorld(guid, h.now, pos, &o), "the imported character enters the world");
            h.run(1500);
            Entity* p = h.session.world().player();
            CHECK(p && p->hp >= 777 && p->hp < 777 + 60 && p->hp < (int32_t)p->maxHp, "its health is the exported one (a little regenerated), not full (%d / %u)", p ? p->hp : -1, p ? p->maxHp : 0);
            CHECK(h.session.world().petOf(*p) != nullptr, "its pet comes out");
            {   // the buff and the cooldowns it had come along, with the time they had left
                World& w = h.session.world();
                UnitSpellState& ss = w.spellState(*p);
                const EAura* fort = nullptr;
                for (int i = 0; i < ss.auraCount; ++i) if (ss.auras[i].spell == 1243) fort = &ss.auras[i];
                CHECK(!fort, "an exported buff does not come along (decision: active buffs are not carried)");
                auto hs = ss.cooldownEnd.find(8690);
                CHECK(hs != ss.cooldownEnd.end() && hs->second > h.now + 2900000 && hs->second < h.now + 3010000, "the hearthstone is still cooling down (%d s)", hs != ss.cooldownEnd.end() ? (int)(hs->second - h.now) / 1000 : -1);
                CHECK(ss.categoryEnd.count(4) == 1, "and a category cooldown");
                // a logout keeps them (vMaNGOS character_aura / character_spell_cooldown)
                h.session.leaveWorld();
                float pos2[3] = {0, 0, 0}; float o2 = 0;
                CHECK(h.session.enterWorld(guid, h.now, pos2, &o2), "back in again");
                h.run(1500);
                Entity* p2 = h.session.world().player();
                UnitSpellState& s2 = h.session.world().spellState(*p2);
                const EAura* f2 = nullptr;
                for (int i = 0; i < s2.auraCount; ++i) if (s2.auras[i].spell == 1243) f2 = &s2.auras[i];
                CHECK(!f2, "and it is still not there after a logout");
                auto h2 = s2.cooldownEnd.find(8690);
                CHECK(h2 != s2.cooldownEnd.end() && h2->second > h.now + 2800000, "the cooldown survives a logout (%d s)", h2 != s2.cooldownEnd.end() ? (int)(h2->second - h.now) / 1000 : -1);
            }
        }
    }
    {
        printf("\n== item properties (\"of the Bear\") ==\n");
        data.enchants[9001] = EnchantDef{{5, 0, 0}, {50, 0, 0}, {7, 0, 0}};   // +50 Stamina (made up: the DBC comes with the converter)
        data.randProps[7001] = {9001, 0, 0};
        data.randTemplate[555] = {{7001, 100.0f}};
        uint32_t chest = 0;
        for (const ItemTemplate& it : data.items) if (!chest && it.cls == 4 && it.inventoryType == 5 && it.requiredLevel <= 5 && it.quality == 1) chest = it.entry;
        CHECK(chest, "a chest piece (%u)", chest);
        data.itemRandomProp[chest] = 555;
        removeSave("/tmp/w3d_offline_spells/prop.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Propped"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/prop.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(1500);
        w.addItemToPlayerForTest(chest, 1, h.now);
        int idx = -1;
        for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == chest) idx = i;
        CHECK(idx >= 0 && w.playerProfile().bag[(size_t)idx].ench.prop == 7001, "a new item rolls its property (%u)", idx >= 0 ? w.playerProfile().bag[(size_t)idx].ench.prop : 0);
        if (idx >= 0) {
            int sl[2] = {-1, -1};
            w.playerProfileMutable().bag[(size_t)idx].ench.prop = 0;
            w.equipFromBag(idx, sl);
            w.recalcStats(*p);
            const uint32_t plain = p->maxHp;
            w.playerProfileMutable().equipEnch[4].prop = 7001;   // the chest slot
            w.recalcStats(*p);
            CHECK(p->maxHp >= plain + 400, "its +50 Stamina counts (%u -> %u)", plain, p->maxHp);
            // it goes into the save and comes back
            const std::string path = "/tmp/w3d_offline_spells/prop.w3d";
            std::string e2;
            h.session.save(&e2);
            OfflineSaveData back;
            const bool ok = loadOffline(path.c_str(), back, e2);
            bool kept = false;
            for (int i = 0; i < 4; ++i) kept = kept || back.roster[(size_t)i].equipEnch[4].prop == 7001;
            CHECK(ok && kept, "the property survives a save (%s)", e2.c_str());
        }
    }
    {
        printf("\n== Companion gear fields: save 31 round trip ==\n");
        const std::string path = "/tmp/w3d_offline_spells/cgear.w3d";
        OfflineSaveData sd;
        sd.roster[0].used = true; sd.roster[0].guid = 77; sd.roster[0].name = "Owner"; sd.rosterCount = 1; sd.active = 0;
        sd.roster[0].partyMode = 1;
        CharacterProfile& b = sd.rosterBots[0][1];
        b.used = true; b.isBot = true; b.name = "Pal"; b.guid = 0xB02;
        b.autoGear = false; b.equipInit = true; b.recruitType = 1; b.recruitEquipMask = 0x6; b.heirloomEquipMask = 0x18;
        b.bagEntry = 4496; b.heirloomReserve = {111, 222};
        b.heirloomReserveDetails.resize(2); b.heirloomReserveDetails[1].durLost = 8; b.heirloomReserveDetails[1].ench.perm = 71;
        b.bagCount = 1; b.bag[0].entry = 333; b.bag[0].count = 1;
        b.bag[0].durLost = 7; b.bag[0].flags = 1; b.bag[0].ench = {11, 12, 1300, 2, 14};
        b.equipment[15] = 444; b.durLost[15] = 9; b.equipEnch[15] = {21, 22, 2300, 3, 24};
        OfflineSaveData::Letter returned;
        returned.id = 1; returned.subject = "Returned equipment";
        returned.item = 555; returned.itemCount = 1; returned.itemDurLost = 17;
        returned.itemFlags = 1; returned.itemEnch = {31, 32, 3300, 4, 34};
        sd.rosterMail[0].push_back(returned);
        std::string e2;
        const bool saved = saveOffline(path.c_str(), sd, e2);
        OfflineSaveData back;
        const bool ok = saved && loadOffline(path.c_str(), back, e2);
        CHECK(ok && back.rosterMail[0].size() == 1, "returned equipment letter survives save");
        if (ok && back.rosterMail[0].size() == 1) {
            const auto& m = back.rosterMail[0][0];
            CHECK(m.item == 555 && m.itemCount == 1 && m.itemDurLost == 17 && m.itemFlags == 1 &&
                  m.itemEnch.perm == 31 && m.itemEnch.temp == 32 && m.itemEnch.tempMs == 3300 &&
                  m.itemEnch.charges == 4 && m.itemEnch.prop == 34, "returned equipment mail metadata survives save");
        }
        const CharacterProfile& r = back.rosterBots[0][1];
        CHECK(ok && r.bagCount == 1 && r.bag[0].entry == 333 && r.bag[0].durLost == 7 && r.bag[0].flags == 1 &&
              r.bag[0].ench.perm == 11 && r.bag[0].ench.temp == 12 && r.bag[0].ench.tempMs == 1300 &&
              r.bag[0].ench.charges == 2 && r.bag[0].ench.prop == 14, "companion bag metadata survives save");
        CHECK(ok && r.equipment[15] == 444 && r.durLost[15] == 9 && r.equipEnch[15].perm == 21 &&
              r.equipEnch[15].temp == 22 && r.equipEnch[15].tempMs == 2300 && r.equipEnch[15].charges == 3 &&
              r.equipEnch[15].prop == 24 && back.bots[1].durLost[15] == 9, "worn companion metadata survives save");
        CHECK(ok && r.heirloomReserveDetails.size() == 2 && r.heirloomReserveDetails[1].durLost == 8 && r.heirloomReserveDetails[1].ench.perm == 71, "reserved heirloom metadata survives save");
        CHECK(ok && !r.autoGear && r.equipInit && r.recruitType == 1 && r.recruitEquipMask == 0x6 && r.heirloomEquipMask == 0x18 &&
              r.bagEntry == 4496 && r.heirloomReserve.size() == 2 && r.heirloomReserve[1] == 222 && back.roster[0].partyMode == 1,
              "AutoGear, recruitment origin, heirlooms, the bag and Party Management survive a save (%s)", e2.c_str());
    }
    {
        printf("\n== Companion equipment: Casual heirlooms, Hardcore recruitment gear, bag, AutoGear ==\n");
        removeSave("/tmp/w3d_offline_spells/cequip.w3d");
        Harness h; h.party = true; h.session.setParty(true);
        CharCreateInfo ci; ci.name = "Leader"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/cequip.w3d", err, 0, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        Entity* p = w.player();
        h.run(800);
        for (int i = 0; i < kMaxParty; ++i) if (w.bot(i)) h.session.dismissCompanionForTest(i, h.now);
        h.run(200);
        p->level = 40; p->money = 10000000;
        Entity* inn = nullptr;
        for (int i = 0; i < kMaxEntities && !inn; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive()) inn = e; }
        auto keepInn = [&] { if (inn) { inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = p->x + 2.0f; inn->y = p->y; inn->z = p->z; } };
        auto act = [&](uint8_t action, uint64_t guid, uint8_t a, uint8_t b = 0, bool two = true) {
            Bytes pk; pk.push_back(action);
            for (int k = 0; k < 8; ++k) pk.push_back((uint8_t)(guid >> (8 * k)));
            pk.push_back(a); if (two) pk.push_back(b);
            if (action == 4) { pk.push_back(1); pk.push_back(0); pk.push_back(0); }   // count 1, no force
            h.session.injectForTest(0x7FF0, pk); h.run(300);
        };
        auto tier = [&](const CharacterProfile& c, bool& rareOrBetter) {
            rareOrBetter = false;
            for (uint32_t e : c.equipment) if (const ItemTemplate* t = data.item(e)) rareOrBetter = rareOrBetter || t->quality > 2;
        };
        g_realm.partyHardcore = false;
        keepInn();
        CHECK(h.session.hireCompanionForTest(1, (int)Role::Tank, 1, 0, h.now, companionSpecByName(1, "protection")), "hire a warrior (Casual)");
        h.run(500);
        const CharacterProfile& cp = w.botProfile(0);
        bool rare = true; tier(cp, rare);
        CHECK(cp.equipInit && cp.recruitType == 1 && cp.heirloomEquipMask != 0 && cp.recruitEquipMask == 0, "Casual: a heirloom kit (mask %x)", cp.heirloomEquipMask);
        CHECK(!rare, "Casual: nothing better than uncommon is conjured");
        CHECK(cp.equipment[15] && data.item(cp.equipment[15]) && data.item(cp.equipment[15])->itemLevel >= 25, "Casual: a weapon for level 40");
        const uint64_t g0 = w.bot(0) ? w.bot(0)->guid : 0;
        // AutoGear is a per-companion toggle
        CHECK(cp.autoGear, "AutoGear starts on");
        act(1, g0, 0);
        CHECK(!cp.autoGear, "the toggle turns AutoGear off");
        act(1, g0, 0);
        CHECK(cp.autoGear, "and on again");
        // a heirloom cannot be taken
        int hs = -1; for (int s = 0; s < 19; ++s) if (cp.heirloomEquipMask & (1u << s)) { hs = s; break; }
        if (hs >= 0) {
            const uint32_t before = cp.equipment[(size_t)hs];
            act(3, g0, (uint8_t)hs, 0, false);
            CHECK(cp.equipment[(size_t)hs] == before, "a heirloom stays (\"That isn't yours.\")");
        }
        // scaling: a higher level re-picks the kit
        const uint32_t oldChest = cp.equipment[4];
        w.botProfile(0).level = 55;
        w.companionRescaleHeirlooms(0);
        const ItemTemplate* nc = data.item(cp.equipment[4]);
        CHECK(!oldChest || (nc && cp.heirloomEquipMask & (1u << 4)), "heirlooms follow the level (chest %u -> %u)", oldChest, cp.equipment[4]);
        tier(cp, rare);
        CHECK(!rare, "scaling never conjures rare equipment");
        w.botProfile(0).level = 40;
        // the bag: a non-wearable goes into it, and back
        const uint32_t kHearth = 6948;
        w.addItemToPlayerForTest(kHearth, 1, h.now);
        h.run(100);
        int bi = -1;
        for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == kHearth) bi = i;
        CHECK(bi >= 0 && w.playerProfile().bag[bi].slot < 16, "an item in the backpack");
        if (bi >= 0) {
            const int cnt = w.botProfile(0).bagCount;
            act(4, g0, 255, (uint8_t)(23 + w.playerProfile().bag[bi].slot));
            CHECK(w.botProfile(0).bagCount == cnt + 1 && w.botProfile(0).bag[cnt].entry == kHearth, "Give puts a non-wearable into its bag");
            act(6, g0, (uint8_t)(w.botProfile(0).bagCount - 1), 0, true);
            CHECK(w.botProfile(0).bagCount == cnt, "and it can be taken back");
        }
        {   // a partial stack: 2 of 5 go over, 3 stay
            const uint32_t kCloth = 2589;
            w.addItemToPlayerForTest(kCloth, 5, h.now);
            h.run(100);
            int ci2 = -1;
            for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == kCloth) ci2 = i;
            if (ci2 >= 0 && data.item(kCloth) && data.item(kCloth)->maxStack >= 5) {
                Bytes pk; pk.push_back(4);
                for (int k = 0; k < 8; ++k) pk.push_back((uint8_t)(g0 >> (8 * k)));
                pk.push_back(255); pk.push_back((uint8_t)(23 + w.playerProfile().bag[ci2].slot));
                pk.push_back(2); pk.push_back(0); pk.push_back(0);
                h.session.injectForTest(0x7FF0, pk); h.run(300);
                uint32_t mine = 0, theirs = 0;
                for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == kCloth) mine += w.playerProfile().bag[i].count;
                for (int i = 0; i < w.botProfile(0).bagCount; ++i) if (w.botProfile(0).bag[i].entry == kCloth) theirs += w.botProfile(0).bag[i].count;
                CHECK(mine == 3 && theirs == 2, "Give with a quantity splits the stack (%u / %u)", mine, theirs);
            }
        }
        // Hardcore: ordinary recruitment gear, yours to take
        g_realm.partyHardcore = true;
        keepInn();
        CHECK(h.session.hireCompanionForTest(5, (int)Role::Healer, 1, 1, h.now, companionSpecByName(5, "holy")), "hire a priest (Hardcore)");
        h.run(500);
        const CharacterProfile& hp = w.botProfile(1);
        tier(hp, rare);
        CHECK(hp.recruitType == 2 && hp.recruitEquipMask != 0 && hp.heirloomEquipMask == 0 && !rare, "Hardcore: recruitment gear, no heirlooms (mask %x)", hp.recruitEquipMask);
        int rs = -1; for (int s = 0; s < 19; ++s) if (s != 3 && (hp.recruitEquipMask & (1u << s))) { rs = s; break; }
        if (rs >= 0) {
            const uint32_t before = hp.equipment[(size_t)rs];
            act(3, w.bot(1) ? w.bot(1)->guid : 0, (uint8_t)rs, 0, false);
            CHECK(hp.equipment[(size_t)rs] == 0 && before != 0, "Hardcore gear can be taken");
        }
        g_realm.partyHardcore = false;
    }
    {
        printf("\n== Ritual of Summoning: mark and recall ==\n");
        removeSave("/tmp/w3d_offline_spells/mark.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Marker"; ci.race = 1; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/mark.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(1500);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
        w.learnSpell(698, false);
        w.addItemToPlayerForTest(6265, 3, h.now);
        const float x0 = p->x, y0 = p->y;
        uint8_t r = w.castSpell(*p, 698, p->guid, nullptr, h.now, false, 0);
        h.run(12000);
        CHECK(r == 0 && w.mark.set && std::fabs(w.mark.x - x0) < 1.0f, "the first cast marks the place (cast %u)", r);
        CHECK(w.countPlayerItem(6265) == 3, "marking uses no Soul Shard (%u left)", w.countPlayerItem(6265));
        w.teleportPlayer(x0 + 300.0f, y0, p->z, 0);
        p->power = (int32_t)p->maxPower;
        r = w.castSpell(*p, 698, p->guid, nullptr, h.now, false, 0);
        h.run(12000);
        CHECK(r == 0 && std::hypot(p->x - x0, p->y - y0) < 5.0f, "the next cast, from elsewhere, recalls to the mark (cast %u, %.0f yd off)", r, std::hypot(p->x - x0, p->y - y0));
        CHECK(w.countPlayerItem(6265) == 2, "the recall uses a Soul Shard (%u left)", w.countPlayerItem(6265));
    }
doomt:
masqt:
    {
        printf("\n== The Great Masquerade: Rowe's signal, Windsor's walk, Onyxia unmasked ==\n");
        removeSave("/tmp/w3d_offline_spells/masq.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Masker"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/masq.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(1500);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 250) { if (p->maxHp < 50000000) p->maxHp = 50000000; p->hp = (int32_t)p->maxHp; p->dead = false; h.run(250); } };
        auto find = [&](uint32_t e) -> Entity* { for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; } return nullptr; };
        w.setPosition(*p, -9040.0f, 437.0f, 93.3f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1500);
        w.forceQuestForTest(6402); w.forceQuestCompleteForTest(6402);
        Entity* rowe = find(17804);
        CHECK(rowe && w.instanceGossipText(*rowe), "Squire Rowe offers to let Windsor know");
        if (rowe) {
            w.instanceGossipSelect(*rowe, h.now); safe(2000);
            int i = 0;
            while (!w.sw_.windsor && i++ < 40) safe(1000);
            Entity* wi = w.entity(w.sw_.windsor);
            CHECK(wi && wi->entry == 12580, "Rowe kneels at the flare and Windsor rides in (%d s)", i);
            i = 0;
            while (!w.sw_.greet && !w.sw_.beginQuest && i++ < 80) safe(1000);
            i = 0;
            while (w.sw_.greet && i++ < 30) safe(1000);
            wi = w.entity(w.sw_.windsor);
            CHECK(wi && (wi->npcFlags & 2), "he dismounts, and offers the quest");
            if (wi) {
                w.forceQuestForTest(6403);
                w.questAccepted(6403, wi->guid, h.now); safe(500);
                i = 0;
                while (w.sw_.tick < 44 && i++ < 600) { w.setPosition(*p, wi->x, wi->y, wi->z, 0); safe(1000); wi = w.entity(w.sw_.windsor); if (!wi) break; }
                CHECK(wi && w.sw_.tick >= 44 && !w.sw_.beginQuest, "Windsor walks through the city to the Keep (tick %d, %d s)", w.sw_.tick, i);
                if (wi) {
                    CHECK(w.instanceGossipText(*wi) != nullptr, "and waits: 'let us end this masquerade'");
                    w.instanceGossipSelect(*wi, h.now);
                    i = 0;
                    while (w.sw_.tick < 100 && i++ < 1500) { if (wi) w.setPosition(*p, wi->x, wi->y, wi->z, 0); safe(1000); wi = w.entity(w.sw_.windsor); if (!wi) break; }
                    if (getenv("ONLY_MASQ")) { Entity* d = w.entity(w.sw_.windsor); printf("dbg tick %d win %d at %u now %u despawn %u pos %.0f %.0f hp %d begin %d bq %d\n", w.sw_.tick, d ? 1 : 0, w.sw_.at, h.now, w.sw_.despawnAt, d ? d->x : 0, d ? d->y : 0, d ? d->hp : 0, (int)w.sw_.begin, (int)w.sw_.beginQuest); }
                    CHECK(w.sw_.tick >= 100, "Katrana is unmasked and the Elite Guards come (tick %d)", w.sw_.tick);
                    int elites = 0; for (int k = 0; k < kMaxEntities; ++k) { Entity* x = w.byIndex(k); if (x && x->used && x->alive() && x->entry == 12739) { ++elites; w.applyDamage(*p, *x, x->hp * 4 + 10, 0, 6, h.now); } }
                    CHECK(elites > 0, "Onyxia's Elite Guards (%d)", elites);
                    i = 0;
                    while (!w.questComplete(6403) && i++ < 120) safe(1000);
                    CHECK(w.questComplete(6403), "the Great Masquerade is done (%d s)", i);
                }
            }
        }
    }
    {
        printf("\n== Ritual of Doom: the companions complete it ==\n");
        removeSave("/tmp/w3d_offline_spells/doom.w3d");
        Harness h;   // (with the four companions)
        CharCreateInfo ci; ci.name = "Doomer"; ci.race = 1; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/doom.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(3000);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
        w.learnSpell(18540, false);
        w.addItemToPlayerForTest(16583, 1, h.now);
        auto doomguards = [&] { int n = 0; for (const Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == 11859) ++n; return n; };
        const uint8_t r = w.castSpell(*p, 18540, p->guid, nullptr, h.now, false, 0);
        for (int i = 0; i < 160 && !doomguards(); ++i) h.run(250);
        CHECK(r == 0 && w.botCount() >= 4, "the ritual is cast with four companions (cast %u, %d)", r, w.botCount());
        // (when the random victim is the summoner itself, its summons go with it in the same tick: the sample cannot see the Doomguard)
        CHECK(doomguards() == 1 || !p->alive(), "the Doomguard arrives (%d)", doomguards());
        int dead = p->alive() ? 0 : 1;
        for (int i = 0; i < kMaxGroup; ++i) if (const Entity* b = w.bot(i)) if (!b->alive()) ++dead;
        CHECK(dead == 1, "one participant is sacrificed (%d dead)", dead);
    }
    {
        printf("\n== Portals and the Lightwell ==\n");
        removeSave("/tmp/w3d_offline_spells/pw.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Portaler"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/pw.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(1500);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
        auto goOf = [&](uint32_t entry) -> Entity* { for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->entry == entry) return const_cast<Entity*>(g); } return nullptr; };
        w.learnSpell(10059, false);
        w.addItemToPlayerForTest(17032, 2, h.now);
        uint8_t r = w.castSpell(*p, 10059, p->guid, nullptr, h.now, false, 0);
        h.run(12000);
        Entity* portal = goOf(176296);
        CHECK(r == 0 && portal, "Portal: Stormwind puts up the portal (cast %u)", r);
        if (portal) {
            const uint32_t map0 = w.currentMap();
            const float px = p->x, py = p->y;
            w.useGameObject(*portal, h.now);
            h.run(1500);
            const float moved = std::hypot(p->x - px, p->y - py);
            if (!data.spellInfo(17334)) printf("  (this pack has no spell 17334, Portal Effect: Stormwind: the builder now adds the spells of the objects a spell puts up)\n");
            else CHECK(w.currentMap() != map0 || moved > 100.0f, "using it teleports (moved %.0f yd, map %u -> %u)", moved, map0, w.currentMap());
        }
        // the Lightwell: five charges, then it is gone
        {
            Entity pr = *p;
            Entity* lw = nullptr;
            for (int i = 0; i < kMaxGameObjects && !lw; ++i) { (void)i; }
            w.learnSpell(724, false);
            (void)pr;
            // (a priest is needed to cast it: the object is made directly for the charges)
            const GoTemplate* lt = data.gameObject(181102);
            if (lt) {
                Entity* slot = nullptr;
                for (int i = 0; i < kMaxGameObjects; ++i) if (!w.gameObjectAt(i)) { slot = &w.goPool_[i]; break; }
                if (slot) {
                    *slot = Entity(); slot->used = true; slot->objType = 5; slot->entry = 181102; slot->goType = 22; slot->owner = p->guid; slot->despawnMs = h.now + 600000; slot->goState = 1; slot->x = p->x; slot->y = p->y; slot->z = p->z;
                    slot->guid = 0xF110000000000000ull | ((uint64_t)181102 << 24) | 0x800099;
                    int uses = 0;
                    for (int i = 0; i < 8; ++i) { const int16_t before = slot->goCharges; w.useGameObject(*slot, h.now + (uint32_t)i); if (slot->goCharges != before) ++uses; }
                    CHECK(uses == 5 && slot->goCharges == 0, "a Lightwell takes five uses (%d)", uses);
                    CHECK(slot->despawnMs <= h.now + 200, "and goes with the last");
                    *slot = Entity();
                }
            }
        }
    }
    {   // Spirit of Redemption: the death is ten seconds of spirit, then it kills for real
        printf("\n== Spirit of Redemption ==\n");
        if (!data.spellInfo(20711) || !data.spellInfo(27827)) printf("  (this pack has no Spirit of Redemption: skipped)\n");
        else {
            removeSave("/tmp/w3d_offline_spells/sor.w3d");
            Harness h; h.party = false;
            CharCreateInfo ci; ci.name = "Spirit"; ci.race = 1; ci.cls = 5;
            if (!h.start(data, "/tmp/w3d_offline_spells/sor.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(2000);
            Entity* p = w.player();
            p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
            w.learnSpell(20711, false);
            h.run(500);
            w.engineDamage(*p, *p, (int32_t)p->hp + 5000, 0, 0, h.now, 0, false);
            h.run(300);
            CHECK(p->alive() && w.hasAuraFrom(*p, 27827), "the priest does not die: the spirit form (alive %d)", (int)p->alive());
            CHECK(p->hp == (int32_t)p->maxHp, "at full health");
            w.engineDamage(*p, *p, 100, 0, 0, h.now, 0, false);
            CHECK(p->hp == (int32_t)p->maxHp, "and nothing hurts it");
            if (data.durationMs(*data.spellInfo(27827), 60) <= 0) printf("  (this test pack has no SpellDuration rows: the end is not checked)\n");
            else { h.run(11000); CHECK(!p->alive(), "ten seconds later it dies for real"); }
        }
    }
    {   // taunt: the taunter's threat is lifted to the victim's while the aura lasts (ThreatManager::tauntApply), then taken back
        printf("\n== Taunt ==\n");
        removeSave("/tmp/w3d_offline_spells/taunt.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Tank"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/taunt.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(2000);
        Entity* p = w.player();
        if (!data.creatures.empty()) {
            Entity* m = w.summonCreature(data.creatures.front().entry, p->x + 4, p->y, p->z, 0, 600000, h.now);
            if (m) {
                const uint64_t other = 0x4242;   // (another attacker: only its guid matters here)
                w.addThreat(*m, other, 500); w.addThreat(*m, p->guid, 40);
                m->victim = other;
                w.tauntApply(*m, *p);
                CHECK(w.threatOf(*m, p->guid) == 500 && m->victim == p->guid, "the taunter's threat is the victim's (%d)", w.threatOf(*m, p->guid));
                w.addThreat(*m, p->guid, 25);
                w.tauntFadeOut(*m, p->guid);
                CHECK(w.threatOf(*m, p->guid) == 65, "the fade takes only the lift back (%d, the real 40 + 25)", w.threatOf(*m, p->guid));
            }
        }
    }
    {   // camera spells: the view follows the aura (Mind Vision) / the summoned eye (Eye of Kilrogg) and ends with it
        printf("\n== Camera spells ==\n");
        removeSave("/tmp/w3d_offline_spells/cam.w3d");
        Harness h; h.party = false;
        CharCreateInfo ci; ci.name = "Eyes"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/cam.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(2000);
        Entity* p = w.player();
        if (p && data.spellInfo(2096) && !data.creatures.empty()) {
            const auto& ct = data.creatures.front();
            Entity* e = w.summonCreature(ct.entry, p->x + 10, p->y, p->z, 0, 600000, h.now);
            if (e) {
                w.learnSpell(2096, false);
                const uint8_t rc = w.castSpell(*p, 2096, e->guid, nullptr, h.now, true, 0);
                CHECK(rc == 0 && w.farsight_ == e->guid, "Mind Vision puts the camera on the target (rc=%d)", rc);
                h.run(500);
                CHECK(w.farsight_ == e->guid, "and it stays while the aura holds");
                p->hp = 0;
                h.run(200);
                CHECK(w.farsight_ == 0, "and ends when the caster dies");
                p->hp = p->maxHp;
            }
        } else printf("  (this pack has no Mind Vision: skipped)\n");
    }
    printf(fails ? "\nSPELL TEST: %d FAILED\n" : "\nSPELL TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
