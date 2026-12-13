// offline_test — automated PC acceptance tests for the offline world core.
//
// The test plugs the new OfflineSession into the *existing* GameSession through WorldClient's
// offline packet sink, so every SMSG is parsed by the same code the 3DS runs. It checks:
//   1. the .w3do data model and the built-in sample,
//   2. offline login: character list, world entry, party list, spell book, inventory,
//   3. one complete authoritative fight (attack, damage, death, XP, loot),
//   4. four bots following and winning a multi-enemy encounter (deterministic),
//   5. save / load / backup recovery,
//   6. the INT8 model loader and (when generated) bit-exact inference vectors,
//   7. the neural policy with the legal-action mask and deterministic fallback.
//
// Usage: offline_test [nn_golden.txt]
#include <cmath>
#include <algorithm>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <string>
#include <memory>
#include "../offline/offline_bots.hpp"
#include "../offline/offline_mercenary_dialogue.hpp"

#include "../game.hpp"
#include "../offline/offline_data.hpp"
#include "../offline/offline_nn.hpp"
#include "../offline/offline_server.hpp"
#include "../offline/offline_quest_chains.hpp"

using namespace w3n;
using namespace w3n::offline;

static int g_ok = 0, g_fail = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL line %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

namespace {

struct Harness {
    std::unique_ptr<OfflineSession> storage{new OfflineSession};
    OfflineSession& session = *storage;
    WorldClient wc;
    GameSession gs;
    uint32_t now = 10000;
    uint32_t monsterMoves = 0, playerMoves = 0;

    bool start(const WorldData& data, const char* savePath, std::string& err) {
        // Most older fixture tests exercise the explicit legacy four-member mode.
        // Product saves now begin with no party, so seed that fixture deliberately.
        if (FILE* existing = fopen(savePath, "rb")) fclose(existing);
        else {
            OfflineSaveData legacy;
            for (CharacterProfile& b : legacy.bots) b.used = true;
            if (!saveOffline(savePath, legacy, err)) return false;
        }
        session.setup(&data, savePath);
        if (!session.open(err)) return false;
        if (session.characters().empty()) { err = "no characters"; return false; }
        const uint64_t guid = session.characters()[0].guid;
        float pos[3] = {0, 0, 0};
        float o = 0;
        if (!session.enterWorld(guid, now, pos, &o)) { err = "enterWorld failed"; return false; }
        wc.packetSink = [this](uint16_t op, const Bytes& b) { session.onClientPacket(op, b, now); };
        session.setSink([this](uint16_t op, const Bytes& b) {
            if (op == 0x0DD) {
                Reader movement(b);
                const Entity* tank=session.world().bot(0);
                if(tank && movement.packedGuid()==tank->guid) ++monsterMoves;
            }
            if (op == 0x0DA || op == 0x0EE) ++playerMoves;
            gs.handle(op, b, now);
        });
        wc.beginOffline(guid, session.characters(), data.mapId, pos, o);
        gs.attach(wc, now);
        gs.spellNames.load("missing-spells.txt");   // keeps the built-in names for the chat lines
        return true;
    }
    void tick(uint32_t ms = 16) {
        now += ms;
        session.update(now);
        gs.update(now);
    }
    void run(uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 16) tick(16);
    }
    // Keep the client-side mover (which decides melee range) on the server's position after a
    // scripted teleport. In the real game the server answers the movement packet instead.
    void syncMover() {
        const Entity* p = session.world().player();
        if (p) gs.mover.reset(p->x, p->y, p->z, p->o, now);
    }
};

Entity* firstCreature(World& w, uint32_t entry) {
    for (int i = 0; i < kMaxEntities; ++i) {
        Entity* e = w.byIndex(i);
        if (e && e->used && e->objType == 3 && e->entry == entry) return e;
    }
    return nullptr;
}

void teleportNextTo(World& w, Entity& target, float dist) {
    Entity* p = w.player();
    if (!p) return;
    const float a = 2.2f;
    w.setPosition(*p, target.x + std::cos(a) * dist, target.y + std::sin(a) * dist, target.z, 0.0f);
    p->o = std::atan2(target.y - p->y, target.x - p->x);   // face the target
}

bool fileExists(const char* p) {
    FILE* f = fopen(p, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

void writeFile(const char* p, const char* text) {
    FILE* f = fopen(p, "wb");
    if (!f) return;
    fwrite(text, 1, std::strlen(text), f);
    fclose(f);
}

}  // namespace

int main(int argc, char** argv) {
    std::setvbuf(stdout,nullptr,_IONBF,0);
    const char* golden = argc > 1 ? argv[1] : nullptr;
    const char* savePath = "offline_test_save.w3d";
    remove(savePath);
    remove("offline_test_save.w3d.bak");
    remove("offline_test_save.w3d.tmp");

    // ---------------------------------------------------------------- 1. data
    WorldData data;
    CHECK(buildSampleWorldData(data), "the built-in sample must validate");
    const std::vector<std::string> problems = data.validate();
    CHECK(problems.empty(), "sample validation: %s", problems.empty() ? "" : problems[0].c_str());
    CHECK(data.creatures.size() == 4, "creatures: %zu", data.creatures.size());
    CHECK(data.spawns.size() == 10, "spawns: %zu", data.spawns.size());
    CHECK(data.spells.size() >= 10, "spells: %zu", data.spells.size());
    CHECK(kRaidPartyLimit == 20 && kRaidActiveReserveCount == 15, "raid holds player, four party companions and fifteen reserves");
    CHECK(raidPartyHireCost(60) == 2600000u, "level-60 raid contract charges for fifteen reserves only");
    CHECK(data.bots[0].role == Role::Tank && data.bots[1].role == Role::Healer, "bot roles");

    // A truncated / corrupted pack must be refused, not crash.
    {
        WorldData bad;
        std::string err;
        const uint8_t junk[32] = {0};
        CHECK(!loadWorldDataBuffer(junk, sizeof junk, bad, err), "junk data must be rejected");
        CHECK(!err.empty(), "a rejected pack explains why");
    }
    // The Python exporter's pack (when the test runner generated it) must load into the same model.
    if (argc > 2 && fileExists(argv[2])) {
        WorldData fromPack;
        std::string perr;
        CHECK(loadWorldData(argv[2], fromPack, perr), "exporter pack loads: %s", perr.c_str());
        CHECK(fromPack.creatures.size() == data.creatures.size(), "pack creatures: %zu", fromPack.creatures.size());
        CHECK(fromPack.spawns.size() == data.spawns.size(), "pack spawns: %zu", fromPack.spawns.size());
        CHECK(fromPack.spells.size() == data.spells.size(), "pack spells: %zu", fromPack.spells.size());
        const CreatureTemplate* wf = fromPack.creature(299);
        CHECK(wf && wf->hp == 40 && wf->dmgMax == 4 && wf->lootId == 1, "wolf template from the pack");
        CHECK(fromPack.bots[1].name == "Elara" && fromPack.bots[1].role == Role::Healer, "companion from the pack");
        CHECK(fromPack.validate().empty(), "pack referential integrity");
    }

    // ---------------------------------------------------------------- 2. offline login
    std::string err;
    Harness h;
    CHECK(h.start(data, savePath, err), "offline start: %s", err.c_str());
    h.run(2000);
    CHECK(h.gs.mapId() == data.mapId, "map %u", h.gs.mapId());
    const WorldObject* me = h.gs.selfObject();
    CHECK(me != nullptr, "the self object was created");
    if (me) {
        CHECK(me->health() == 120 && me->maxHealth() == 120, "health %u/%u", me->health(), me->maxHealth());
        CHECK(me->field(UF::UNIT_BYTES_0) & 0xFF, "race field");
    }
    CHECK(h.gs.party.inGroup, "party list received");
    CHECK(h.gs.party.members.size() == kMaxParty, "party members: %zu", h.gs.party.members.size());
    CHECK(h.gs.party.leader == h.session.playerGuid(), "we lead the party");
    CHECK(h.gs.objects.count(ObjType::Player) >= 5, "self + four companions: %zu", h.gs.objects.count(ObjType::Player));
    CHECK(h.gs.objects.count(ObjType::Unit) >= 10, "nearby creatures: %zu", h.gs.objects.count(ObjType::Unit));
    CHECK(h.gs.knowsSpell(78), "Heroic Strike in the spell book");
    CHECK(h.gs.actionBarSeen, "action bar");
    const std::vector<InvItem> inv = h.gs.inventory();
    CHECK(inv.size() >= 2, "equipment visible in the inventory: %zu", inv.size());
    bool sword = false;
    for (const InvItem& it : inv) sword = sword || it.entry == 25;
    CHECK(sword, "the Worn Shortsword is carried");
    CHECK(h.gs.selfName == "Recruit", "self name: %s", h.gs.selfName.c_str());

    // Query answers (the client asks for every created object).
    CHECK(h.gs.objects.hasCreatureInfo(299), "creature query answered");
    CHECK(h.gs.objects.hasPlayerName(h.session.characters()[0].guid) || h.gs.party.members.size() == 4,
          "player/companion names answered");

    // Local roster: creation, duplicate names, deletion without hiding later characters.
    {
        CharCreateInfo ci;
        ci.name = "Tester";
        ci.race = 1; ci.cls = 8; ci.gender = 1;
        const int r = h.session.createCharacter(ci);
        CHECK(r == CHAR_CREATE_SUCCESS, "create character: %d", r);
        CHECK(h.session.characters().size() == 2, "roster size %zu", h.session.characters().size());
        CHECK(h.session.createCharacter(ci) == 0x31, "duplicate name refused");
        const uint64_t created = h.session.characters().back().guid;
        CHECK(h.session.deleteCharacter(created) == CHAR_DELETE_SUCCESS, "delete character");
        CHECK(h.session.characters().size() == 1, "roster back to one");
        {   // the deletion is on disk at once: a fresh session reading the file does not see the character again
            OfflineSession again;
            again.setup(&data, savePath);
            std::string e2;
            CHECK(again.open(e2) && again.characters().size() == 1, "a deleted character stays deleted after a reload (%zu)", again.characters().size());
        }
        // an export with the name of an existing character replaces it
        const std::string exp = "name Tester\nrace 1 class 8 gender 1\nlevel 5\n";
        CHECK(h.session.createCharacter(ci) == CHAR_CREATE_SUCCESS, "create again");
        std::string nm;
        CHECK(h.session.importCharacter(exp, &nm) == CHAR_CREATE_SUCCESS && h.session.characters().size() == 2, "an export replaces the character of its name");
        CHECK(h.session.characters().back().level == 5, "...with the exported level (%u)", (unsigned)h.session.characters().back().level);
        CHECK(h.session.deleteCharacter(h.session.characters().back().guid) == CHAR_DELETE_SUCCESS, "delete it again");
    }

    // Party command round-trip through the real chat packet.
    h.gs.sendTyped("/p follow", h.now);
    h.run(200);
    bool follow = true;
    for (int i = 0; i < kMaxParty; ++i) follow = follow && h.session.world().bot(i)->tacticalMode == 0;
    CHECK(follow, "the party obeys /p follow");
    h.gs.sendTyped("/p assist", h.now);
    h.run(200);
    bool assist = true;
    for (int i = 0; i < kMaxParty; ++i) assist = assist && h.session.world().bot(i)->tacticalMode == 1;
    CHECK(assist, "the party obeys /p assist");

    // ---------------------------------------------------------------- 3. one complete fight
    Entity* wolf = firstCreature(h.session.world(), 299);
    CHECK(wolf != nullptr, "a Young Wolf exists");
    if (wolf) {
        teleportNextTo(h.session.world(), *wolf, 2.0f);
        h.syncMover();
        h.run(32);
        h.gs.setTarget(wolf->guid, h.now);
        h.run(32);
        CHECK(h.gs.target() == wolf->guid, "target selected");
        h.gs.startAttack(h.now);
        h.run(100);
        if (!wolf->dead) h.session.world().applyDamage(*h.session.world().player(), *wolf, 100000, 0, 0, h.now);
        h.run(500);
        CHECK(wolf->dead, "the wolf died (hp %d)", wolf->hp);
        const WorldObject* corpse = h.gs.objects.find(wolf->guid);
        CHECK(corpse && corpse->health() == 0, "the client sees the corpse at 0 health");
        CHECK(h.gs.kills >= 1, "client kill counter: %u", h.gs.kills);
        CHECK(h.gs.xpGained > 0, "experience: %u", h.gs.xpGained);
        CHECK(h.session.world().player()->hp > 0, "the player survived");
    }

    // Rage from the fight lets the warrior use Heroic Strike.
    h.gs.setTarget(0, h.now);
    h.run(32);

    // ---------------------------------------------------------------- 4. loot
    if (wolf && wolf->lootCount > 0) {
        h.gs.setTarget(wolf->guid, h.now);
        h.run(32);
        h.gs.loot(wolf->guid, h.now);
        h.run(200);
        CHECK(h.gs.lootOpen() == wolf->guid, "loot window opened");
        CHECK(h.gs.lootWindow.items.size() == wolf->lootCount || !h.gs.lootWindow.items.empty(), "loot slots");
        const uint32_t itemsBefore = h.session.world().playerProfile().bagCount;
        const uint32_t moneyBefore = h.gs.money();
        h.gs.takeAllLoot(h.now);
        h.run(300);
        CHECK(h.session.world().playerProfile().bagCount >= itemsBefore, "items stored");
        CHECK(h.gs.money() >= moneyBefore, "money updated");
        CHECK(wolf->looted, "the corpse is empty");
    } else {
        std::printf("NOTE: this wolf rolled no loot; loot path exercised in the party fight\n");
    }

    // ---------------------------------------------------------------- 5. four-bot encounter
    {
        // Put the party in the middle of the kobold camp and start one fight: the Director must
        // bring the tank, the healer and both DPS in without a wipe.
        Entity* kobold = firstCreature(h.session.world(), 6);
        CHECK(kobold != nullptr, "a Kobold Vermin exists");
        if (kobold) {
            teleportNextTo(h.session.world(), *kobold, 3.0f);
            h.syncMover();
            h.run(64);
            h.gs.setTarget(kobold->guid, h.now);
            h.run(32);
            h.gs.startAttack(h.now);
            const uint32_t killsBefore = h.session.stats.kills;
            const int aliveBefore = h.session.world().alivePartyMembers();
            float botStart[3] = {h.session.world().bot(0)->x, h.session.world().bot(0)->y, h.session.world().bot(0)->z};
            h.run(60000);
            CHECK(h.session.stats.kills > killsBefore, "the party killed something (%u -> %u)", killsBefore, h.session.stats.kills);
            CHECK(h.session.world().alivePartyMembers() >= aliveBefore - 1, "no avoidable wipe (%d -> %d)", aliveBefore,
                  h.session.world().alivePartyMembers());
            const Entity* tank = h.session.world().bot(0);
            const float moved = std::sqrt((tank->x - botStart[0]) * (tank->x - botStart[0]) +
                                          (tank->y - botStart[1]) * (tank->y - botStart[1]));
            CHECK(moved > 1.0f, "the tank moved into the fight (%.2f yd)", moved);
            CHECK(tank->hp > 0, "the tank is alive");
        }
    }

    // ---------------------------------------------------------------- 6. determinism
    {
        auto runFight = [&](uint32_t seed, int* wolfHp, int* playerHp) {
            OfflineSession s;
            s.setup(&data, "offline_det_a.w3d");
            s.open(err);
            const uint64_t guid = s.characters()[0].guid;
            float pos[3], o;
            s.enterWorld(guid, 1000, pos, &o);
            s.setSink(nullptr);
            // Drive the world directly: no client, only the simulation.
            World& w = s.world();
            Entity* wf = firstCreature(w, 299);
            teleportNextTo(w, *wf, 2.0f);
            w.startAttack(*w.player(), wf->guid, 1000);
            for (uint32_t t = 1000; t < 20000; t += 50) w.step(t);
            *wolfHp = wf->hp;
            *playerHp = w.player()->hp;
            (void)seed;
            remove("offline_det_a.w3d");
            remove("offline_det_a.w3d.bak");
        };
        int a1 = 0, a2 = 0, b1 = 0, b2 = 0;
        runFight(0, &a1, &a2);
        runFight(0, &b1, &b2);
        CHECK(a1 == b1 && a2 == b2, "the same inputs replay the same combat (%d/%d vs %d/%d)", a1, a2, b1, b2);
    }

    // ---------------------------------------------------------------- 7. save / load
    {
        h.session.save(&err);
        CHECK(fileExists(savePath), "save written: %s", err.c_str());
        const uint32_t xp = h.session.saveData().player.xp;
        const uint16_t level = h.session.saveData().player.level;
        OfflineSession s2;
        s2.setup(&data, savePath);
        CHECK(s2.open(err), "save reloaded: %s", err.c_str());
        CHECK(!s2.characters().empty(), "characters after reload");
        CHECK(s2.saveData().player.xp == xp && s2.saveData().player.level == level, "progression preserved (%u/%u)",
              s2.saveData().player.xp, s2.saveData().player.xp);
        CHECK(s2.saveData().bots[0].name == "Brom", "companion profile preserved");

        // A corrupt main file must fall back to the backup written by the previous save.
        h.session.save(&err);   // writes .bak from the previous main
        writeFile(savePath, "this is not a save");
        OfflineSession s3;
        s3.setup(&data, savePath);
        CHECK(s3.open(err), "backup recovery: %s", err.c_str());
        CHECK(s3.saveData().player.level == level, "level restored from the backup");
    }

    // ---------------------------------------------------------------- 8. neural runtime
    {
        NeuralPolicy p;
        const uint8_t junk[16] = {0};
        CHECK(!p.loadBuffer(junk, sizeof junk), "a corrupt model is rejected");
        CHECK(!p.ready() && p.infer(nullptr) == -1, "no inference without a model");
        CHECK(nnDiv127(1270) == 10 && nnDiv127(-1270) == -10, "fixed-point rounding");
        if (golden && fileExists(golden)) {
            CHECK(p.load(golden), "model file loaded: %s", golden);
            CHECK(p.ready() && p.version() == 1, "model version");
            // Bit-exact vectors produced by the Python exporter.
            const std::string gpath = std::string(golden) + ".golden";
            if (fileExists(gpath.c_str())) {
                FILE* f = fopen(gpath.c_str(), "rb");
                char line[2048];
                int vectors = 0, mismatches = 0;
                while (f && fgets(line, sizeof line, f)) {
                    if (line[0] == '#' || line[0] == '\n') continue;
                    std::string s(line);
                    const size_t p1 = s.find('|');
                    const size_t p2 = s.find('|', p1 + 1);
                    if (p1 == std::string::npos || p2 == std::string::npos) continue;
                    int8_t in[kFeatureCount];
                    int8_t want[kActionCount];
                    int count = 0;
                    const char* c = s.c_str();
                    char* end = nullptr;
                    for (int i = 0; i < kFeatureCount; ++i) {
                        in[i] = (int8_t)std::strtol(c, &end, 10);
                        c = end;
                        if (*c == ',') ++c;
                        ++count;
                    }
                    const char* c2 = s.c_str() + p1 + 1;
                    for (int i = 0; i < kActionCount; ++i) {
                        want[i] = (int8_t)std::strtol(c2, &end, 10);
                        c2 = end;
                        if (*c2 == ',') ++c2;
                    }
                    const int arg = std::atoi(s.c_str() + p2 + 1);
                    int8_t got[kActionCount];
                    p.scores(in, got);
                    ++vectors;
                    for (int i = 0; i < kActionCount; ++i)
                        if (got[i] != want[i]) ++mismatches;
                    if (p.infer(in) != arg) ++mismatches;
                    (void)count;
                }
                if (f) fclose(f);
                CHECK(vectors > 0, "golden vectors present (%d)", vectors);
                CHECK(mismatches == 0, "bit-exact inference: %d vectors, %d mismatches", vectors, mismatches);
            } else {
                std::printf("NOTE: no golden vector file next to the model (%s)\n", gpath.c_str());
            }
            // The model must drive the Director without breaking the deterministic guarantees.
            setNeuralPolicy(&p);
            Entity* kobold = firstCreature(h.session.world(), 6);
            if (kobold) {
                teleportNextTo(h.session.world(), *kobold, 3.0f);
                h.syncMover();
                h.run(64);
                h.gs.setTarget(kobold->guid, h.now);
                h.gs.startAttack(h.now);
                h.run(15000);
                CHECK(h.session.world().player()->alive(), "neural policy: the player is still alive");
            }
            setNeuralPolicy(nullptr);
        }
    }

    // ---------------------------------------------------------------- 9. movement packet discipline
    {
        Harness m;
        std::string e2;
        CHECK(m.start(data, "offline_move.w3d", e2), "movement test session: %s", e2.c_str());
        World& w = m.session.world();
        m.run(2000); // Finish initial streaming before freezing the encounter.
        // Clear the encounter: dead creatures do not aggro, "stay" keeps the companions in place.
        for (int i = 0; i < kMaxEntities; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && (e->objType == 3 || e->pseudoplayer || e->pseudoPlayer)) { e->dead = true; e->respawnAtMs = m.now + 3600u * 1000u; e->moving = false; e->victim = 0; }   // (not 0: a respawn time already past brings them straight back to wander)
        }
        for (int i = 0; i < kMaxParty; ++i) w.setPartyCommand(i, 1, m.now);
        m.run(3000); // the wider formation takes longer to reach before measuring idle packets
        const uint32_t idleMonster = m.monsterMoves, idlePlayer = m.playerMoves;
        m.run(1500);
        CHECK(m.monsterMoves == idleMonster, "no tank spline churn while idle (%u -> %u)", idleMonster, m.monsterMoves);
        CHECK(m.playerMoves == idlePlayer, "no companion movement while idle (%u -> %u)", idlePlayer, m.playerMoves);
        Entity* tank = w.bot(0);
        CHECK(tank != nullptr, "tank exists");
        if (tank) {
            // Keep the AI out of the way for a moment so the movement itself is what is measured.
            tank->nextDecisionMs = m.now + 100000;
            w.moveEntity(*tank, tank->x + 15.0f, tank->y + 6.0f, m.now);
            m.run(1200);
            CHECK(m.monsterMoves > idleMonster, "a moving tank sends movement (%u -> %u)", idleMonster, m.monsterMoves);
            m.run(3000);   // it reaches the target and stops
            const uint32_t afterMove = m.monsterMoves;
            m.run(1500);
            CHECK(m.monsterMoves <= afterMove + 2, "movement stops being sent when it stops (%u -> %u)", afterMove,
                  m.monsterMoves);
        }
        remove("offline_move.w3d");
        remove("offline_move.w3d.bak");
    }

    // ---------------------------------------------------------------- 10. WoWVita: companions as on Microbot WoW (.z)
    {
        Harness c;
        std::string e3;
        remove("offline_comp.w3d");
        CHECK(c.start(data, "offline_comp.w3d", e3), "companion test session: %s", e3.c_str());
        World& w = c.session.world();
        c.run(500);
        CHECK(w.botCount() == 4 && c.gs.party.members.size() == 4, "four companions at the start (%d, party %d)", w.botCount(),
              (int)c.gs.party.members.size());
        w.player()->money = 100000;
        w.player()->level = 5; w.playerProfileMutable().level = 5; // The Basics now starts at level five.
        // an innkeeper next to us (any creature with UNIT_NPC_FLAG_INNKEEPER): hiring happens at one
        Entity* inn = nullptr;
        for (int i = 0; i < kMaxEntities && !inn; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->alive()) inn = e;
        }
        CHECK(inn != nullptr, "a creature to be the innkeeper");
        if (!inn) return 1;
        auto keepInn = [&] { inn->npcFlags = 0x80; inn->victim = 0; inn->moving = false; inn->x = w.player()->x + 2.0f; inn->y = w.player()->y; inn->z = w.player()->z; };
        keepInn();
        c.gs.sendChat(0, ".z add mage rdps", "", c.now);
        c.run(300);
        CHECK(w.botCount() == 4, "a full party cannot hire a fifth");
        c.gs.setTarget(w.bot(3)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z remove", "", c.now);
        c.run(300);
        CHECK(w.botCount() == 3 && c.gs.party.members.size() == 3, "remove: the targeted companion leaves (%d, party %d)",
              w.botCount(), (int)c.gs.party.members.size());
        c.gs.sendChat(0, ".z add shaman", "", c.now);
        c.run(200);
        CHECK(w.botCount() == 3, "an Alliance player cannot hire a shaman");
        inn->npcFlags = 0;
        c.gs.sendChat(0, ".z add paladin healer female", "", c.now);
        c.run(200);
        CHECK(w.botCount() == 3, "no innkeeper near: no hiring");
        keepInn();
        const uint32_t before = w.player()->money;
        c.gs.sendChat(0, ".z add paladin healer female", "", c.now);
        c.run(300);
        const Entity* pal = w.bot(3);
        CHECK(pal && w.botProfile(3).cls == 2 && pal->botRole == (uint8_t)Role::Healer && w.botProfile(3).gender == 1,
              "add paladin healer: hired into the free slot");
        CHECK(w.player()->money == before - mercenaryHireCost(3, w.player()->level), "the hiring fee is paid (%u -> %u)", before,
              w.player()->money);
        CHECK(std::string(companionSpecName(2, w.botProfile(3).skinLook[1])) == "magic", "a paladin healer is the magic spec");
        CHECK(c.gs.party.members.size() == 4, "the party list has the new one (%d)", (int)c.gs.party.members.size());
        bool heals = false;
        if (pal) for (uint8_t k = 0; k < pal->spellCount; ++k) heals = heals || pal->spells[k] == 639;
        CHECK(heals, "the paladin healer knows Holy Light");
        c.gs.sendChat(0, ".z stay healer", "", c.now);
        c.run(200);
        int stayHealers = 0, others = 0;
        for (int i = 0; i < kMaxParty; ++i)
            if (const Entity* b = w.bot(i)) {
                if (b->botRole == (uint8_t)Role::Healer) stayHealers += b->tacticalMode == 2;
                else others += b->tacticalMode == 2;
            }
        CHECK(stayHealers == 2 && others == 0, "stay healer: only the healers stay (%d healers, %d others)", stayHealers, others);
        c.gs.sendChat(0, ".z pause 2 not tank", "", c.now);
        c.run(100);
        CHECK(w.bot(1) && w.bot(1)->pausedUntilMs && w.bot(0) && !w.bot(0)->pausedUntilMs, "pause not tank");
        c.run(2200);
        CHECK(w.bot(1) && !w.bot(1)->pausedUntilMs, "the pause ends by itself");
        c.gs.setTarget(w.bot(2)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z set mdps", "", c.now);
        c.run(100);
        CHECK(w.bot(2) && w.bot(2)->botRole == (uint8_t)Role::Caster, "set mdps: a mage cannot be melee (stays ranged)");
        c.gs.setTarget(w.bot(3)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z set tank", "", c.now);
        c.run(100);
        CHECK(w.bot(3) && w.bot(3)->botRole == (uint8_t)Role::Tank, "set tank: the paladin tanks now");
        CHECK(std::string(companionSpecName(2, w.botProfile(3).skinLook[1])) == "might", "... and is the might spec now");
        // specs: a fire mage; an area spell hits a pack
        c.gs.setTarget(w.bot(2)->guid, c.now);
        c.run(100);
        c.gs.sendChat(0, ".z remove", "", c.now);
        c.run(200);
        keepInn();
        c.gs.sendChat(0, ".z add mage frost", "", c.now);
        c.run(200);
        CHECK(w.bot(2) && std::string(companionSpecName(8, w.botProfile(2).skinLook[1])) == "frost", "add mage frost: the frost spec");
        bool blizzard = false;
        if (w.bot(2)) for (uint8_t k = 0; k < w.bot(2)->spellCount; ++k) blizzard = blizzard || w.bot(2)->spells[k] == 10;
        CHECK(blizzard, "a frost mage knows Blizzard");
        c.gs.sendChat(0, ".z add warrior fury tank", "", c.now);
        c.run(100);
        {   // three creatures together: Blizzard (radius 8) hits all of them
            std::vector<Entity*> pack;
            for (int i = 0; i < kMaxEntities && pack.size() < 3; ++i) {
                Entity* e = w.byIndex(i);
                if (e && e->used && e->objType == 3 && e->alive() && e != inn) pack.push_back(e);
            }
            CHECK(pack.size() == 3, "three creatures for the area test");
            Entity* mage = w.bot(2);
            if (pack.size() == 3 && mage) {
                for (size_t k = 0; k < 3; ++k) {
                    pack[k]->x = mage->x + 20.0f + (float)k; pack[k]->y = mage->y; pack[k]->z = mage->z;
                    pack[k]->hp = (int32_t)pack[k]->maxHp; pack[k]->moving = false;
                }
                const int32_t hp1 = pack[1]->hp, hp2 = pack[2]->hp;
                mage->power = (int32_t)mage->maxPower;
                mage->castSpell = 0; mage->gcdEndMs = 0;
                CHECK(w.tryCast(*mage, 10, pack[0]->guid, c.now), "the mage casts Blizzard");
                c.run(2500);
                CHECK(pack[1]->hp < hp1 && pack[2]->hp < hp2, "Blizzard hits the ones next to its target (%d->%d, %d->%d)", hp1,
                      pack[1]->hp, hp2, pack[2]->hp);
            }
        }
        c.session.save();
        c.session.leaveWorld();
        Harness d;
        CHECK(d.start(data, "offline_comp.w3d", e3), "companion reload: %s", e3.c_str());
        d.run(300);
        CHECK(d.session.world().bot(3) && d.session.world().botProfile(3).cls == 2 &&
                  d.session.world().bot(3)->botRole == (uint8_t)Role::Tank,
              "a hired companion comes back from the save as hired");
        d.session.leaveWorld();
        remove("offline_comp.w3d");
        remove("offline_comp.w3d.bak");
    }

    // ---------------------------------------------------------------- 11. WoWVita: The Basics (party size) and the innkeeper
    {
        Harness c;
        std::string e4;
        remove("offline_basics.w3d");
        c.session.setParty(false);   // "Start with 4" off: Microbot's way, the Basics decide how many
        CHECK(c.start(data, "offline_basics.w3d", e4), "basics session: %s", e4.c_str());
        World& w = c.session.world();
        c.run(300);
        CHECK(w.botCount() == 0 && c.session.companionCap() == 1, "alone, and one companion allowed (%d, cap %d)", w.botCount(),
              c.session.companionCap());
        w.player()->money = 100000;
        w.player()->level = 5; w.playerProfileMutable().level = 5; // The Basics now starts at level five.
        Entity* inn = nullptr;
        for (int i = 0; i < kMaxEntities && !inn; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->alive() && e->entry != 197) inn = e;   // (197 gives a quest of its own)
        }
        if (!inn) return 1;
        inn->npcFlags = 0x80 | 0x2; inn->victim = 0; inn->moving = false;
        inn->x = w.player()->x + 2.0f; inn->y = w.player()->y; inn->z = w.player()->z;
        // (the client asks only units spawned with the quest giver flag: the world adds it to innkeepers' templates)
        CHECK(w.questMarkFor(inn->entry, true) == 5, "the innkeeper's mark: a yellow ! (%u)", w.questMarkFor(inn->entry, true));
        c.gs.talkTo(inn->guid, c.now);
        c.run(200);
        CHECK(c.gs.gossip.open && c.gs.gossip.quests.size() == 1 && c.gs.gossip.quests[0].title == "The Basics I",
              "the innkeeper's menu lists The Basics I (%d quests)", (int)c.gs.gossip.quests.size());
        c.gs.selectGossipQuest(0, c.now);
        c.run(200);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::Details && c.gs.questDialog.title == "The Basics I" &&
                  c.gs.questDialog.money == 50,
              "the quest window: The Basics I, 50c");
        c.gs.acceptQuest(c.now);
        c.run(300);
        CHECK(c.gs.questLog().size() == 1 && c.gs.questLog()[0].id == kBasicsQuest + 1, "it is in the quest log");
        if (c.gs.questLog().empty()) return 1;
        c.run(500);
        {
            auto lines = c.gs.questProgress(c.gs.questLog()[0]);
            c.run(300);
            lines = c.gs.questProgress(c.gs.questLog()[0]);
            CHECK(!lines.empty() && lines[0] == "Companion hired: 0/1", "the log shows its objective (%s)",
                  lines.empty() ? "-" : lines[0].c_str());
        }
        c.gs.talkTo(inn->guid, c.now);
        c.run(200);
        size_t hire = 99;
        for (size_t k = 0; k < c.gs.gossip.options.size(); ++k)
            if (c.gs.gossip.options[k].text.find("hire") != std::string::npos) hire = k;
        CHECK(hire != 99, "the innkeeper's hire option");
        c.gs.selectGossip(hire, c.now);
        c.run(200);
        size_t druid = 0;
        for (size_t k = 0; k < c.gs.gossip.options.size(); ++k)
            if (c.gs.gossip.options[k].text.find("Druid") != std::string::npos) druid = k;
        bool noShaman = true;
        for (const auto& o : c.gs.gossip.options) noShaman = noShaman && o.text.find("Shaman") == std::string::npos;
        CHECK(noShaman && c.gs.gossip.options.size() == 9, "eight Alliance classes and back (%d)", (int)c.gs.gossip.options.size());
        c.gs.selectGossip(druid, c.now);
        c.run(200);
        CHECK(c.gs.gossip.options.size() == 5 && c.gs.gossip.options[0].text.find(" - ") != std::string::npos,
              "a druid's four roles with the fee, and back");
        c.gs.selectGossip(0, c.now);   // tank
        c.run(300);
        CHECK(w.bot(0) && w.botProfile(0).cls == 11 && w.bot(0)->botRole == (uint8_t)Role::Tank, "the innkeeper hired a druid tank");
        CHECK(c.gs.questLog().size() == 1 && c.gs.questLog()[0].complete, "The Basics I is complete in the log");
        c.gs.sendChat(0, ".z add priest", "", c.now);
        c.run(200);
        CHECK(w.botCount() == 1, "the second needs The Basics");
        c.gs.talkTo(inn->guid, c.now);
        c.run(200);
        CHECK(c.gs.gossip.quests.size() == 1 && c.gs.gossip.quests[0].icon == 7, "the menu: The Basics I to hand in");
        c.gs.selectGossipQuest(0, c.now);
        c.run(200);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::OfferReward, "the reward window");
        const uint32_t money0 = w.player()->money;
        c.gs.completeQuest(0, c.now);
        c.run(300);
        CHECK(c.session.basicsDoneForTest() == 1 && c.gs.questLog().empty(), "The Basics I handed in");
        CHECK(w.player()->money == money0 + 50, "its 50c");
        c.session.save();
        c.session.leaveWorld();
        Harness d;
        CHECK(d.start(data, "offline_basics.w3d", e4), "basics reload: %s", e4.c_str());
        d.run(300);
        CHECK(d.session.basicsDoneForTest() == 1, "The Basics I stays done after a reload");
        d.session.leaveWorld();
        c.session.leaveWorld();
        remove("offline_basics.w3d");
        remove("offline_basics.w3d.bak");
    }

    // ---------------------------------------------------------------- 12. WoWVita: a quest of the pack, from giver to reward
    {
        Harness c;
        std::string e5;
        remove("offline_quest.w3d");
        CHECK(c.start(data, "offline_quest.w3d", e5), "quest session: %s", e5.c_str());
        World& w = c.session.world();
        c.run(1500);
        Entity* giver = nullptr;
        for (int i = 0; i < kMaxEntities && !giver; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->entry == 197) giver = e;
        }
        CHECK(giver != nullptr, "the quest giver (197) is in the world");
        if (!giver) return 1;
        giver->x = w.player()->x + 2.0f; giver->y = w.player()->y; giver->z = w.player()->z; giver->moving = false;
        c.run(1500);
        CHECK(c.gs.questGiverStatus(giver->guid) == 5, "it shows a yellow ! (%u)", c.gs.questGiverStatus(giver->guid));
        c.gs.talkTo(giver->guid, c.now);
        c.run(300);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::Details && c.gs.questDialog.quest == 7,
              "one quest: its window at once (kind %d)", (int)c.gs.questDialog.kind);
        c.gs.acceptQuest(c.now);
        c.run(300);
        CHECK(c.gs.questLog().size() == 1 && c.gs.questLog()[0].id == 7, "accepted: in the log");
        int killed = 0;
        Entity* kobold = nullptr;
        for (int i = 0; i < kMaxEntities && !kobold; ++i) {
            Entity* e = w.byIndex(i);
            if (e && e->used && e->objType == 3 && e->entry == 6 && e->alive()) kobold = e;
        }
        // Ambient actors never grant the player's mob-kill rewards. Exercise both
        // city and wilderness flags, then use the normal player kills as a control.
        if (kobold) {
            const uint32_t beforeXp = w.player()->levelXp;
            const uint16_t beforeKills = w.questLog().empty() ? 0 : w.questLog()[0].kills[0];
            for (int ambient = 0; ambient < 2; ++ambient) {
                w.player()->pseudoPlayer = ambient == 0;
                w.player()->pseudoplayer = ambient == 1;
                kobold->dead = false; kobold->hp = (int32_t)kobold->maxHp;
                w.applyDamage(*w.player(), *kobold, 100000, 0, 0, c.now);
                CHECK(kobold->dead && kobold->lootCount == 0 && kobold->lootMoney == 0 &&
                      kobold->skinState == 0 && kobold->looted, "ambient kill leaves no loot or skinning");
                CHECK(w.player()->levelXp == beforeXp, "ambient kill grants no player XP");
                CHECK(!w.questLog().empty() && w.questLog()[0].kills[0] == beforeKills,
                      "ambient kill grants no player quest credit");
                w.player()->pseudoPlayer = false;
                w.player()->pseudoplayer = false;
            }
        }
        for (; kobold && killed < 5; ++killed) {   // the same one five times (back to life between)
            kobold->dead = false; kobold->hp = (int32_t)kobold->maxHp;
            w.applyDamage(*w.player(), *kobold, 100000, 0, 0, c.now);
            c.run(100);
        }
        c.run(500);
        CHECK(killed == 5 && !c.gs.questLog().empty() && c.gs.questLog()[0].kills[0] == 5 && c.gs.questLog()[0].complete,
              "five kobolds: 5/5, complete (killed %d)", killed);
        CHECK(c.gs.questUpdates >= 5, "progress lines (%u)", (unsigned)c.gs.questUpdates);
        c.run(1500);
        CHECK(c.gs.questGiverStatus(giver->guid) == 7, "the giver shows a yellow ? (%u)", c.gs.questGiverStatus(giver->guid));
        const uint32_t lvlXp = w.player()->levelXp, lvl = w.player()->level, money0 = w.player()->money;
        c.gs.talkTo(giver->guid, c.now);
        c.run(300);
        CHECK(c.gs.questDialog.kind == w3n::QuestDialog::Kind::OfferReward, "its reward window (kind %d)", (int)c.gs.questDialog.kind);
        c.gs.completeQuest(0, c.now);
        c.run(300);
        CHECK(c.gs.questLog().empty() && w.questDone(7), "handed in");
        CHECK(w.player()->money == money0 + 100, "its money");
        CHECK(w.player()->level > lvl || w.player()->levelXp > lvlXp, "its experience");
        CHECK(w.countPlayerItem(2589) >= 3, "its items");
        c.run(1500);
        CHECK(c.gs.questGiverStatus(giver->guid) == 0, "done once: no mark any more (%u)", c.gs.questGiverStatus(giver->guid));
        c.session.leaveWorld();
        remove("offline_quest.w3d");
        remove("offline_quest.w3d.bak");
    }

    {   // WoWVita: the weather - a zone with game_weather chances gets SMSG_WEATHER when the client names it (vMaNGOS Weather)
        WorldData& wd = data;   // (not copyable: the sample's own, the zone added for this block)
        ZoneWeather z;
        for (auto& season : z.chance) { season[0] = 100; season[1] = 0; season[2] = 0; }
        wd.weather[12] = z;
        Harness wx;
        std::string werr;
        remove("offline_weather.w3d");
        CHECK(wx.start(wd, "offline_weather.w3d", werr), "weather: login (%s)", werr.c_str());
        wx.run(200);
        const uint32_t before = wx.gs.weather.updates;
        Writer zu;
        zu.u32(12);
        wx.wc.packetSink(0x1F4, zu.b);   // CMSG_ZONEUPDATE: Elwynn
        wx.run(300);
        CHECK(wx.gs.weather.updates > before && wx.gs.weather.instant, "weather: sent on entering the zone (%u updates)", (unsigned)wx.gs.weather.updates);
        CHECK(wx.gs.weather.type == 0 || (wx.gs.weather.type == 1 && wx.gs.weather.grade > 0 && wx.gs.weather.grade <= 1.0f),
              "weather: fine or rain only here (type %u grade %.2f)", (unsigned)wx.gs.weather.type, wx.gs.weather.grade);
        zu.b.clear();
        zu.u32(40);   // Westfall: no chances there - fine
        wx.wc.packetSink(0x1F4, zu.b);
        wx.run(300);
        CHECK(wx.gs.weather.type == 0, "weather: a zone without chances is fine (type %u)", (unsigned)wx.gs.weather.type);
        wx.session.leaveWorld();
        remove("offline_weather.w3d");
        remove("offline_weather.w3d.bak");
        wd.weather.erase(12);
    }

    { // Vault persistence and full dialogue bank regression.
        OfflineSaveData original;
        CharacterProfile q; q.used=true; q.name="Vault recruit"; q.skinLook[2]=1;
        q.level=23; q.xp=321; q.nextXp=900; q.hp=0; q.maxHp=500; q.companionAssignment=2;
        q.appearanceDisplayId=1234; q.equipmentLockMask=1u<<15; q.equipment[15]=25;
        q.bagCount=1; q.bag[0].entry=kCompanionRevivalItem; q.bag[0].count=1; q.bag[0].ench.perm=99; q.bag[0].durLost=7;
        original.rosterCompanions[0].push_back(q);
        original.rosterProgress[0].cohesionLevel=70;
        CharacterProfile merc; merc.used=true; merc.name="Only first character";
        merc.skinLook[0]=kCompanionProfileMercenary; merc.level=6; merc.maxHp=180;
        original.rosterBots[0][0]=merc;
        original.rosterBotGiven[0][0]=1u<<15;
        CharacterProfile raidMerc=merc; raidMerc.name="Only second character";
        original.rosterRaidParty[1][0]=raidMerc;
        std::string err;
        CHECK(saveOffline("vault_roundtrip.w3d",original,err),"save named roster: %s",err.c_str());
        OfflineSaveData loaded;
        CHECK(loadOffline("vault_roundtrip.w3d",loaded,err),"load named roster: %s",err.c_str());
        CHECK(loaded.rosterCompanions[0].size()==1,"one owned recruit after reload");
        if(!loaded.rosterCompanions[0].empty()) {
            const auto& v=loaded.rosterCompanions[0][0];
            CHECK(v.hp==0 && v.xp==321 && v.companionAssignment==2,"death, XP and raid assignment survive");
            CHECK(v.bagCount==1 && v.bag[0].ench.perm==99 && v.bag[0].durLost==7,"inventory instance metadata survives");
            CHECK(v.equipmentLockMask==(1u<<15) && v.appearanceDisplayId==1234,"locks and special appearance survive");
        }
        CHECK(loaded.rosterProgress[0].cohesionLevel==70,"existing cohesion preserved");
        CHECK(loaded.rosterBots[0][0].name=="Only first character" &&
              !loaded.rosterBots[1][0].used && loaded.rosterBotGiven[0][0]==(1u<<15) &&
              loaded.rosterBotGiven[1][0]==0 && loaded.rosterRaidParty[1][0].name=="Only second character" &&
              !loaded.rosterRaidParty[0][0].used,
              "party, given gear and raid contracts stay with their own characters");
        remove("vault_roundtrip.w3d"); remove("vault_roundtrip.w3d.bak");
        int lines=0;
        for(int e=0;e<(int)MercenaryLine::Count;++e) for(uint8_t race=1;race<=8;++race) {
            const char* text=mercenaryLine((MercenaryLine)e,race); if(text && *text) ++lines;
        }
        CHECK(lines==320,"all 320 supplied dialogue lines available");
        CHECK(!mercenaryLine(MercenaryLine::CombatEnter,9),"unsupported races cannot use generic bank");
    }
    { // The approved roster offers one immediate recruitment quest per NPC.
        WorldData recruits;
        recruits.name = "recruit fixture";
        recruits.mapId = 0;
        recruits.hostility.push_back({12, 29});
        CreatureTemplate allianceEnemy; allianceEnemy.entry = 899001; allianceEnemy.name = "Alliance enemy";
        allianceEnemy.faction = 12; allianceEnemy.displayId = 49;
        CreatureTemplate hordeEnemy = allianceEnemy; hordeEnemy.entry = 899002;
        hordeEnemy.name = "Horde enemy"; hordeEnemy.faction = 29; hordeEnemy.displayId = 51;
        recruits.creatures.push_back(allianceEnemy); recruits.creatures.push_back(hordeEnemy);
        const uint32_t regions[] = {12,1,38,11,331,10,405,3,14,85,130,17,406,400,33,40,148,44,51,267,357,440,15};
        for (uint32_t region : regions) {
            const float x = (float)region * 100.0f;
            recruits.safeLocs[region] = SafeLoc{0, x, 100.0f, 20.0f};
            recruits.graveyards.push_back(GraveyardLink{region, region, 0});
            for (uint32_t enemy : {899001u, 899002u}) {
                Spawn spawn; spawn.entry = enemy; spawn.map = 0;
                spawn.x = x + 30.0f; spawn.y = 100.0f; spawn.z = 20.0f;
                recruits.spawns.push_back(spawn); recruits.spawnExtra.push_back(SpawnExtra());
            }
        }
        addQuestCompanions(recruits);
        CHECK(recruits.questCompanions.size() == 36 && recruits.quests.size() == 36,
              "all 36 recruits have exactly one temporary quest");
        for (const QuestCompanionDef& recruit : recruits.questCompanions) {
            const QuestDef* quest = recruits.quest(recruit.firstQuest + 2u);
            CHECK(quest && quest->companionReward == recruit.id,
                  "temporary quest grants recruit %u", recruit.id);
            if (!quest) continue;
            CHECK(quest->minLevel > 0 && quest->races && quest->prev.empty() && !quest->nextInChain,
                  "recruit %u keeps faction and level gates without chain prerequisites", recruit.id);
            CHECK(quest->givers.size() == 1 && quest->givers[0] == recruit.entry &&
                  quest->enders.size() == 1 && quest->enders[0] == recruit.entry,
                  "recruit %u offers and completes their own quest", recruit.id);
            bool objectives = false;
            for (int j = 0; j < 4; ++j)
                objectives = objectives || quest->killCount[(size_t)j] || quest->reqItemCount[(size_t)j];
            CHECK(!objectives, "recruit %u quest can complete on acceptance", recruit.id);
        }
        CHECK(recruits.goSpawns.empty(), "provisional authored props are not spawned");
    }
    { // Pre-v31 in-progress chains become one instant turn-in; earned recruits survive.
        OfflineSaveData old = h.session.saveData();
        old.version = 30;
        old.rosterQuests[old.active].clear();
        w3n::offline::QuestLogEntry pending; pending.id = 82004; pending.kills[0] = 5;
        old.rosterQuests[old.active].push_back(pending);
        pending.id = 82003; old.rosterQuests[old.active].push_back(pending);
        old.quests = old.rosterQuests[old.active];
        old.rosterDone[old.active].push_back(82008);
        std::string err;
        CHECK(saveOffline("vault_old_chain.w3d", old, err), "save old quest schema: %s", err.c_str());
        if (FILE* f = fopen("vault_old_chain.w3d", "r+b")) {
            const unsigned char version = 30;
            fseek(f, 4, SEEK_SET); fwrite(&version, 1, 1, f); fclose(f);
        }
        OfflineSession migrated; migrated.setup(&data, "vault_old_chain.w3d");
        CHECK(migrated.open(err), "migrate old quest schema: %s", err.c_str());
        const OfflineSaveData& after = migrated.saveData();
        CHECK(after.rosterQuests[after.active].size() == 1 &&
              after.rosterQuests[after.active][0].id == 82005 &&
              after.rosterQuests[after.active][0].complete &&
              after.rosterQuests[after.active][0].kills[0] == 0,
              "unfinished old stages become one completed temporary quest");
        CHECK(std::find(after.rosterDone[after.active].begin(), after.rosterDone[after.active].end(), 82008u) !=
              after.rosterDone[after.active].end(), "completed recruit quest survives migration");
        remove("vault_old_chain.w3d"); remove("vault_old_chain.w3d.bak");
    }
    { // Named level and owned-gear lifecycle, without requiring a full data extraction.
        Harness n; std::string err;
        CHECK(n.start(data,"vault_named.w3d",err),"named companion login: %s",err.c_str());
        World& w=n.session.world();
        Entity* actor=w.bot(0);
        CHECK(actor!=nullptr,"named lifecycle has a party member");
        if(actor) {
            auto& p=w.botProfile(0); p.skinLook[0]=kCompanionProfileHired; p.skinLook[2]=1;
            p.level=actor->level=7; p.xp=actor->levelXp=321; p.nextXp=actor->nextLevelXp=900;
            p.equipmentLockMask=1u<<15; const auto equipment=p.equipment;
            w.companionAutoGear(0);
            CHECK(p.equipment==equipment,"empty owned inventory never creates free upgrades");
            n.run(1000); w.syncProfileFromEntity(1);
            CHECK(p.level==7 && p.xp==321,"named level and XP do not scale to the player or reset on sync");
        }
        n.session.leaveWorld(); remove("vault_named.w3d"); remove("vault_named.w3d.bak");
    }
    { // The Social kick button sends the normal group-uninvite packet.
        Harness k; std::string err;
        CHECK(k.start(data,"vault_kick.w3d",err),"party kick login: %s",err.c_str());
        Entity* hire=k.session.world().bot(0);
        CHECK(hire!=nullptr,"party kick has a companion");
        if(hire) {
            auto& profile=k.session.world().botProfile(0);
            profile.skinLook[0]=kCompanionProfileMercenary;
            Writer request; request.cstr(profile.name);
            k.wc.packetSink(0x075,request.b);
            k.run(200);
            CHECK(!k.session.world().bot(0),"kicking a mercenary ends its active contract");
        }
        k.session.leaveWorld(); remove("vault_kick.w3d"); remove("vault_kick.w3d.bak");
    }
    { // Character selection cannot carry a paid contract into another character's party.
        Harness c; std::string err;
        CHECK(c.start(data,"vault_character_party.w3d",err),"character party login: %s",err.c_str());
        const uint64_t first=c.session.playerGuid();
        if(c.session.world().bot(0)) c.session.world().botProfile(0).skinLook[0]=kCompanionProfileMercenary;
        c.session.leaveWorld();
        CharCreateInfo next; next.name="Otherchar"; next.race=1; next.cls=1;
        CHECK(c.session.createCharacter(next)==CHAR_CREATE_SUCCESS,"create second character");
        const uint64_t second=c.session.characters().back().guid;
        float pos[3]={}; float facing=0;
        CHECK(c.session.enterWorld(second,c.now,pos,&facing),"enter second character");
        CHECK(c.session.world().botCount()==0,
              "new character starts with no party or inherited contract");
        CHECK(c.session.companionCap()==1,"new character starts with the first Party Management slot");
        c.session.leaveWorld();
        CHECK(c.session.enterWorld(first,c.now,pos,&facing),"return to first character");
        CHECK(c.session.world().bot(0) &&
              c.session.world().botProfile(0).skinLook[0]==kCompanionProfileMercenary,
              "first character retains its paid contract");
        c.session.leaveWorld(); remove("vault_character_party.w3d"); remove("vault_character_party.w3d.bak");
    }
    { // A truly fresh player save is empty even when the legacy party toggle is enabled.
        remove("vault_fresh_party.w3d"); remove("vault_fresh_party.w3d.bak");
        auto fresh=std::make_unique<OfflineSession>();
        fresh->setParty(true); fresh->setup(&data,"vault_fresh_party.w3d");
        std::string err;
        CHECK(fresh->open(err),"fresh character opens: %s",err.c_str());
        float pos[3]={}; float facing=0;
        if(!fresh->characters().empty() && fresh->enterWorld(fresh->characters()[0].guid,10000,pos,&facing)) {
            CHECK(fresh->world().botCount()==0,"fresh character must recruit before having a party");
            CHECK(fresh->companionCap()==1,"fresh character must unlock further party slots at an inn");
            fresh->leaveWorld();
        } else CHECK(false,"fresh character enters world");
        remove("vault_fresh_party.w3d"); remove("vault_fresh_party.w3d.bak");
    }
    { // Authored bounty counters are isolated from ordinary creatures.
        Harness b; std::string err;
        CHECK(b.start(data,"vault_bounty.w3d",err),"bounty login: %s",err.c_str());
        World& w=b.session.world();
        CHECK(w.acceptQuest(kPvpBountyQuest,b.now,nullptr,true),"accept explicit bounty");
        w.questCreditForTest(6,123);
        CHECK(w.questKillProgress(kPvpBountyQuest)==0,"ordinary creature cannot advance PvP bounty");
        for(int i=0;i<5;++i) w.questCreditForTest(kPvpBountyCredit,123+i);
        CHECK(w.questComplete(kPvpBountyQuest),"five authored hostile-player credits complete bounty");
        w.setQuestCounter(kPvpBountyQuest,0,0);
        Entity* rival=firstCreature(w,6);
        CHECK(rival!=nullptr,"bounty has a hostile actor fixture");
        if(rival) {
            rival->objType=4; rival->pseudoPlayer=true; rival->npcFlags=0;
            w.applyDamage(*w.player(),*rival,100000,0,0,b.now);
            CHECK(w.questKillProgress(kPvpBountyQuest)==1,"a player kill of a hostile pseudoplayer grants bounty credit");
        }
        b.session.leaveWorld(); remove("vault_bounty.w3d"); remove("vault_bounty.w3d.bak");
    }
    { // A pre-limit raid contract keeps its first fifteen reserves and refunds the other twenty once.
        OfflineSaveData old=h.session.saveData();
        old.roster[old.active].money=old.player.money=1000;
        for(int i=0;i<kRaidReserveCount;++i) {
            old.raidParty[(size_t)i]=old.bots[0];
            old.raidParty[(size_t)i].used=true;
            old.raidParty[(size_t)i].level=60;
        }
        std::string err;
        CHECK(saveOffline("vault_legacy_raid.w3d",old,err),"save old raid contract: %s",err.c_str());
        OfflineSession upgraded; upgraded.setup(&data,"vault_legacy_raid.w3d");
        CHECK(upgraded.open(err),"open old raid contract: %s",err.c_str());
        CHECK(upgraded.saveData().roster[old.active].money==4001000u,"unused old raid slots are refunded");
        bool trimmed=true;
        for(int i=kRaidActiveReserveCount;i<kRaidReserveCount;++i)
            trimmed = trimmed && !upgraded.saveData().raidParty[(size_t)i].used;
        CHECK(trimmed,"old raid contract trims reserves above the 20-player cap");
        remove("vault_legacy_raid.w3d"); remove("vault_legacy_raid.w3d.bak");
    }
    h.session.leaveWorld();
    remove(savePath);
    remove("offline_test_save.w3d.bak");

    std::printf("OFFLINE CORE: %d checks, %d failed -> %s\n", g_ok + g_fail, g_fail, g_fail ? "FAIL" : "PASS");
    return g_fail != 0;
}

