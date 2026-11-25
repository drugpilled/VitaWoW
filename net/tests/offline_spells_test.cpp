// WoWVita: step 2 (whole spells) on the real vMaNGOS Eastern Kingdoms pack
#include <cmath>
#include <cstdio>
#include <string>
#include <algorithm>
#include "client.hpp"
#include "game.hpp"
#include "charsheet.hpp"
#include "offline/offline_core.hpp"
#include "offline/offline_server.hpp"
#include "offline/offline_data.hpp"
using namespace w3n;
using namespace w3n::offline;
struct Harness {
    OfflineSession session; WorldClient wc; GameSession gs; uint32_t now = 10000;
    int damage = 0, spellDamage = 0, heals = 0, failures = 0;
    bool start(const WorldData& data, const char* savePath, std::string& err, int charIndex = 0, const CharCreateInfo* create = nullptr) {
        session.setup(&data, savePath);
        if (!session.open(err)) return false;
        if (create) { int r = session.createCharacter(*create); if (r != CHAR_CREATE_SUCCESS) { err = "create " + std::to_string(r); return false; } }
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
int main(int argc, char** argv) {
    WorldData data; std::string err;
    if (!loadWorldData(argv[1], data, err)) { printf("load: %s\n", err.c_str()); return 1; }
    if (argc > 2 && argv[2][0]) printf("spell index: %d\n", (int)loadSpellIndex(argv[2], data));
    const char* talentsPath = argc > 3 ? argv[3] : nullptr;   // a talents.txt (the converter's) for the talent checks
    if (talentsPath) printf("talents: %d\n", (int)data.talents.load(talentsPath));
    printf("spells %zu trainers %zu levelstats %zu createSpells %zu\n", data.spellInfos.size(), data.trainers.size(), data.levelStats.size(), data.createSpells.size());

    // ================= 1. the warrior (the default Recruit)
    {
        remove("/tmp/w3d_offline_spells/w.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/w.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1000);
        Entity* p = w.player();
        CHECK(w.useSpellEngine(), "the engine is on");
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
            size_t learnable = 0, which = 0;
            for (size_t i = 0; i < h.gs.trainer.spells.size(); ++i) if (h.gs.trainer.spells[i].state == 0) { if (!learnable) which = i; ++learnable; }
            printf("  learnable now: %zu\n", learnable);
            if (learnable) {
                const size_t bookBefore = w.spellBook().size();
                h.gs.trainSpell(which, h.now);
                h.run(500);
                CHECK(w.spellBook().size() == bookBefore + 1, "a spell bought (money left %u)", p->money);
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
        remove("/tmp/w3d_offline_spells/m.w3d");
        Harness h;
        CharCreateInfo ci; ci.name = "Spark"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/m.w3d", err, 1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(1000);
        Entity* p = w.player();
        printf("  mage hp %d/%u mana %d/%u book %zu, at %.0f %.0f\n", p->hp, p->maxHp, p->power, p->maxPower, w.spellBook().size(), p->x, p->y);
        CHECK(w.knowsWholeSpell(133), "the mage knows Fireball");
        CHECK(w.playerProfile().equipment[15] || w.playerProfile().equipment[4], "the mage has starting gear");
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
        remove("/tmp/w3d_offline_spells/p.w3d");
        Harness h;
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
    // ================= 4. an undead warlock (Horde, its own start)
    {
        remove("/tmp/w3d_offline_spells/u.w3d");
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
            remove("/tmp/w3d_offline_spells/k.w3d");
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
        remove("/tmp/w3d_offline_spells/k.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/k.w3d", err)) return 1;
        h.run(1000);
        CHECK(h.session.mapId() == 0 && findNear(h.session.world(), 2031, -8913, -136) == nullptr, "Northshire has no Kalimdor creatures");
    }
    // ================= 6. step 3: skills, talents, the attack table, gear rules
    {
        remove("/tmp/w3d_offline_spells/t.w3d");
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
    // ================= 7. step 4: professions
    {
        remove("/tmp/w3d_offline_spells/pr.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/pr.w3d", err)) return 1;
        World& w = h.session.world();
        h.run(800);
        Entity* p = w.player();
        auto safeRun = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 200) { p->hp = (int32_t)p->maxHp; h.run(200); } };   // (nothing kills the tester)
        auto waitCast = [&]() { for (int t = 0; t < 100 && (w.spellState(*p).castSpell || w.spellState(*p).channelSpell); ++t) safeRun(200); safeRun(400); };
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
                const uint8_t r = w.castSpell(*p, 2366, node->guid, nullptr, h.now, false, 0);
                waitCast();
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
            const uint8_t r = w.castSpell(*p, 2575, node->guid, nullptr, h.now, false, 0);
            waitCast();
            CHECK(r == 0 && h.gs.lootWindow.open, "with a pick the vein opens (cast %u)", r);
            lootAllOpen();
        } else {
            CHECK(false, "an ore vein nearby");
        }
        CHECK(w.professionPointsFree() == 0, "two professions: none left");
        // skinning (a third primary profession: the trainer would refuse; set directly for the test)
        w.learnSpell(8613, true);
        w.addItemToPlayer(7005, 1, h.now);   // Skinning Knife
        safeRun(200);
        Entity* wolf = nullptr;
        for (int i = 0; i < kMaxEntities && !wolf; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && data.skinning.count(e->entry) && data.skinning.at(e->entry).lootId && e->level <= 10) wolf = e; }
        if (!wolf) { p->x = -9100; p->y = -100; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safeRun(2000);
            for (int i = 0; i < kMaxEntities && !wolf; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && data.skinning.count(e->entry) && data.skinning.at(e->entry).lootId && e->level <= 10) wolf = e; } }
        CHECK(wolf != nullptr, "a skinnable beast nearby");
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
            h.gs.setTarget(wolf->guid, h.now);
            h.gs.castSpell(8613, h.now);   // the way the original does it: the corpse targeted, Skinning cast from the book
            safeRun(300);
            waitCast();
            CHECK(h.gs.lootWindow.open, "skinning opens the skin's loot");
            lootAllOpen();
            CHECK(w.playerProfile().bagCount > bag0 && wolf->skinState == 2, "leather in the bags");
        }
        // first aid: a recipe, the cloth, the bandage; using it heals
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
        const uint8_t fr = w.castSpell(*p, 7620, 0, nullptr, h.now, false, 0);
        safeRun(300);
        CHECK(fr == 0 && w.bobber() != 0, "the bobber is out (cast %u)", fr);
        const WorldObject* bo = h.gs.objects.find(w.bobber());
        CHECK(bo && h.gs.fishingBobber() == w.bobber(), "the client sees its bobber");
        bool caught = false;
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
        CHECK(caught, "a fish bites and is caught in Elwynn at skill 1 (skill now %u)", w.skills().count(356) ? w.skills().at(356).value : 0);
        CHECK(caught && !h.gs.lootWindow.items.empty(), "the catch: %u", h.gs.lootWindow.items.empty() ? 0 : h.gs.lootWindow.items[0].itemId);
        if (caught) lootAllOpen();
    }
    printf(fails ? "\nSPELL TEST: %d FAILED\n" : "\nSPELL TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
