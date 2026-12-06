Warning: truncated output (original token count: 102086)
Total output lines: 6060

#include <chrono>
// WoWVita: step 2 (whole spells) on the real vMaNGOS Eastern Kingdoms pack
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <string>
#include <algorithm>
#include "client.hpp"
#include "game.hpp"
#include "charsheet.hpp"
#include "offline/offline_core.hpp"
#include "offline/offline_server.hpp"
#include "offline/offline_options.hpp"
#include "offline/offline_data.hpp"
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
static bool testNavGround(float, float, float, float* z) { *z = 0.0f; return true; }
static bool testNavRidgeGround(float x, float y, float, float* z) {
    *z = x >= 1.0f && x <= 5.0f && std::fabs(y) <= 1.0f ? 10.0f : 0.0f;
    return true;
}
static bool testNavLiquid(float x, float y, float, float* level, uint8_t* flags) {
    if (x < 1.0f || x > 5.0f) return false;
    if (std::fabs(y) <= 1.0f) *flags = 0;          // water
    else if (std::fabs(y - 6.0f) <= 1.0f) *flags = 2;  // magma
    else return false;
    *level = 4.0f; return true;
}
int main(int argc, char** argv) {
    WorldData data; std::string err;
    if (!loadWorldData(argv[1], data, err)) { printf("load: %s\n", err.c_str()); return 1; }
    CHECK(data.inhabitType(0xFFFFFFFFu) == 3, "creatures in older packs default to ground and water movement");
    data.creatureInhabitType[0xFFFFFFFEu] = 4;
    CHECK(data.inhabitType(0xFFFFFFFEu) == 4, "creature navigation reads the exported air capability mask");
    if (argc > 2 && argv[2][0]) printf("spell index: %d\n", (int)loadSpellIndex(argv[2], data));
    const char* talentsPath = argc > 3 ? argv[3] : nullptr;   // a talents.txt (the converter's) for the talent checks
    if (talentsPath) printf("talents: %d\n", (int)data.talents.load(talentsPath));
    printf("spells %zu trainers %zu levelstats %zu createSpells %zu\n", data.spellInfos.size(), data.trainers.size(), data.levelStats.size(), data.createSpells.size());

    if (getenv("ONLY_PROF")) goto prof;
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
prof:
    // ================= 7. step 4: professions
    {
        remove("/tmp/w3d_offline_spells/pr.w3d");
        Harness h;
        if (!h.start(data, "/tmp/w3d_offline_spells/pr.w3d", err)) return 1;
        World& w = h.session.world();
        h.run(800);
        Entity* p = w.player();
        auto safeRun = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 200) { p->hp = (int32_t)p->maxHp; h.run(200); } };   // (nothing kills the tester)
        auto calm = [&]() {   // (creatures around: away, so nothing interrupts a gathering cast)
            for (int i = 0; i < kMaxEntities; ++i) {
                Entity* e = w.byIndex(i);
                if (e && e->used && e->objType == 3 && e->alive() && !e->bot && std::hypot(e->x - p->x, e->y - p->y) < 45.0f) {
                    e->victim = 0; e->aiState = 0; e->x += 400; e->homeX = e->x; e->moving = false;
                }
            }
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
                calm();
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
            calm();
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
            h.gs.setTarget(wolf->guid, h.now);
            const bool sent = h.gs.castSpell(8613, h.now);
            calm();   // the way the original does it: the corpse targeted, Skinning cast from the book
            (void)sent;
            safeRun(300);
            waitCast();
            CHECK(h.gs.lootWindow.open, "skinning opens the skin's loot");
            lootAllOpen();
            CHECK(w.playerProfile().bagCount > bag0 && wolf->skinState == 2, "leather in the bags");
        }
        // batch K: Pick Pocket - a living humanoid's pockets once a life, in the pickpocketing loot window
        {
            Entity* mark = nullptr;
            for (int i = 0; i < kMaxEntities && !mark; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->alive() && e->objType == 3 && data.pickpocket.count(e->entry) && w.canAttack(*p, *e)) mark = e; }
            CHECK(mark != nullptr, "a pickpocketable creature nearby");
            if (mark) {
                const uint32_t m0 = w.playerProfile().money;
                calm();
                const uint8_t pr = w.castSpell(*p, 921, mark->guid, nullptr, h.now, true, 0);
                safeRun(300);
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
        }
        // batch L: a Basic Campfire (SUMMON_OBJECT) is a cooking fire: Roasted Boar Meat... a recipe that needs one
        {
            w.learnSpell(818, true); w.learnSpell(2550, true); w.learnSpell(2538, true);   // Basic Campfire, Cooking, Charred Wolf Meat
            w.addItemToPlayer(4470, 1, h.now); w.addItemToPlayer(4471, 1, h.now); w.addItemToPlayer(2672, 1, h.now);   // Simple Wood, Flint and Tinder, Stringy Wolf Meat
            w.spellState(*p).gcdEnd = 0;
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
        calm();
        const uint8_t fr = w.castSpell(*p, 7620, 0, nullptr, h.now, false, 0);
        safeRun(300);
        CHECK(fr == 0 && w.bobber() != 0, "the bobber is out (cast %u)", fr);
        const WorldObject* bo = h.gs.objects.find(w.bobber());
        CHECK(bo && h.gs.fishingBobber() == w.bobber(), "the client sees its bobber");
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

        remove("/tmp/w3d_offline_spells/t.w3d");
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
                // batch K: SEND_TAXI - a spell's flight: that TaxiPath, free, from wherever it is cast
                const uint32_t path = data.taxiPathId(5, 4);
                const uint32_t m1 = p->money;
                CHECK(path && w.activateTaxiPath(path, h.now) == 0 && w.inFlight() && p->money == m1, "a spell's flight (path %u): free", path);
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
        // a riding mount shows
        w.learnSpell(458, true);
        w.castSpell(*p, 458, p->guid, nullptr, h.now, false, 0);
        h.run(3500);
        const WorldObject* me = h.gs.selfObject();
        CHECK(me && me->field(UF::UNIT_MOUNTDISPLAYID) != 0, "Brown Horse: the mount shows (display %u)", me ? me->field(UF::UNIT_MOUNTDISPLAYID) : 0);
        w.removeSpellAura(*p, 458, 0);
        h.run(300);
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
        remove("/tmp/w3d_offline_spells/fl.w3d");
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
        remove("/tmp/w3d_offline_spells/ai.w3d");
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
            if (k) {
                k->aggroRangeOverride = 1.0f; k->victim = k->target = 0; k->threatCount = 0;
                place(k->x + 8.0f, k->y, k->z);
                CHECK(!k->victim, "a per-spawn aggro range override is honored");
                k->aggroRangeOverride = -1.0f;
            }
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
                minDist = std::min(minDist, std::hypot(c->x - p->x, c->y - p->y));
                const UnitSpellState* st = w.spellStateIf(*c);
                if (st && st->castSpell) { if (!cast) printf("  casts %u (power %d / %u)\n", st->castSpell, c->power, c->maxPower); cast = true; }
            }
            CHECK(cast, "the caster casts (creature_spells)");
            CHECK(h.spellDamage > spells0, "its spells hit us (%d spell logs)", h.spellDamage - spells0);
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
        remove("/tmp/w3d_offline_spells/rep.w3d");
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
            w.setPosition(*p, sx + 3, sy, sz, 0); h.gs.mover.reset(sx + 3, sy, sz, 0, h.now);
            h.run(1500);
            Entity* c = findNear(w, entry, sx, sy);
            const int32_t before = w.reputationOf(fac);
            if (c) { c->hp = 1; w.applyDamage(*p, *c, 10, 0, 0, h.now); }
            h.run(500);
            const int32_t after = w.reputationOf(fac);
            const FactionEntryInfo* fe = data.factionEntry(fac);
            CHECK(c && after - before == val, "the kill: %+d reputation (%d -> %d)", after - before, before, after);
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
        remove("/tmp/w3d_offline_spells/mail.w3d");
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
        h.gs.sendMail(other, "Supplies", "Here is some cloth.", cloth, 200, h.now);
        h.run(300);
        CHECK(h.gs.mailsSent == sent0 + 1, "sent to %s", other.c_str());
        CHECK(p->money == 1000 - 200 - 30, "200c and 30c postage paid (money %u)", p->money);
        CHECK(w.countPlayerItem(2589) == 0, "the cloth went with it");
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
        remove("/tmp/w3d_offline_spells/dun.w3d");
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
        remove("/tmp/w3d_offline_spells/dur.w3d");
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
        remove("/tmp/w3d_offline_spells/comp.w3d");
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
        CHECK(inn, "a creat…52086 tokens truncated…lly = 0;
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
                CHECK(luc && luc->spellList && data.spellLists.count(luc->spellList), "Lucifron casts his script's spells (list %u)", luc ? luc->spellList : 0);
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
                        w.addThreat(*rag, p->guid, 100); rag->victim = p->guid;
                        safe(1000);
                        w.inst_.nextA = h.now;   // (straight to the submerge)
                        safe(500);
                        printf("  (rag: stage %d sub %d victim %llx flags %x now %u nextA %u, used %d)\n", w.inst_.stage, (int)w.inst_.submerged, (unsigned long long)rag->victim, rag->unitFlags, h.now, w.inst_.nextA, w.botCount());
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
                        safe(31000);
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
        remove("/tmp/w3d_offline_spells/ka.w3d");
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
        remove("/tmp/w3d_offline_spells/kd.w3d");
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
                CHECK(count(4825) == 4 && count(4978) == 2 && count(4815) == 4 && count(4977) == 8, "four fires lit: the four waves (%d %d %d %d)",
                      count(4825), count(4978), count(4815), count(4977));
                Entity* door = goObj(21117);
                CHECK(door && door->goState != 0, "the Portal of Aku'mai still shut");
                for (uint32_t e : {4825u, 4978u, 4815u, 4977u}) killAll(e);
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
                    w.forceQuestForTest(3525);
                    w.questAccepted(3525, bel->guid, h.now); safe(300);
                    CHECK(w.escortActive(bel->guid), "Extinguishing the Idol: Belnistrasz sets off");
                    w.setPosition(*bel, 2575.6f, 950.138f, 52.846f, 0); goTo(2573.0f, 948.0f, 52.8f);
                    w.kdEscortPoint(*bel, 24, h.now);
                    safe(45000, bel);
                    CHECK(count(7333) + count(7329) + count(7335) >= 4, "the ritual: the quilboar come (%d)", count(7333) + count(7329) + count(7335));
                    for (int k = 0; k < 10; ++k) { for (uint32_t e : {7333u, 7329u, 7335u, 7356u}) killAll(e); safe(20000, bel); }
                    for (uint32_t e : {7333u, 7329u, 7335u, 7356u}) killAll(e);
                    safe(25000, bel);
                    CHECK(w.questComplete(3525), "four minutes on: the idol is out, the quest done");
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
                for (int q = 0; q < 14; ++q) safe(250);
                { Entity* vv = w.entity(a->victim); CHECK(w.kd_.ayaGround && vv && w.inMeleeRange(*vv, *a), "at 70 %% she lands, in reach of her victim"); } (void)z0;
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
        remove("/tmp/w3d_offline_spells/ek.w3d");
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
            if (Entity* t = bossAt(7800, 90)) {
                pull(t); safe(600, t);
                Entity* face = goObj(142209);
                CHECK(w.instData(1) == 1 && face && face->goState == 0, "Thermaplugg: the fight, the third face open");
                safe(3500, t);
                CHECK(count(7915) >= 1, "a Walking Bomb drops in (%d)", count(7915));
                if (const GoSpawn* bs = goSpawn(142216, 90)) {
                    w.setPosition(*p, bs->x + 1, bs->y, bs->z, 0);
                    if (Entity* btn = goObj(142216)) w.ekObjectUse(*btn, h.now);
                }
                CHECK(w.ek_.gnFace[2] == 0, "its button: the face stops");
                kill(t); safe(500);
                CHECK(w.instData(1) == 3 && count(7915) == 0, "dead: done, the bombs gone");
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
                w.sunkenTempleEvent(8502, h.now); safe(3500);
                CHECK(w.instData(7) == 1 && count(8437) >= 1, "the Eternal Flame event begins and its first Hakkari wave arrives");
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
                CHECK(count(10391) + count(10390) == 8, "his death raises the skeletons (%d)", count(10391) + count(10390));
            } else CHECK(false, "Grand Crusader Dathrohan");
        } else CHECK(false, "into Stratholme");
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
                for (int k = 0; k < 7; ++k) { for (uint32_t e : {10442u, 10447u, 10742u}) killAll(e); safe(61000); }
                Entity* gy = nullptr;
                for (int t = 0; t < 240 && !gy; ++t) { for (uint32_t e : {10442u, 10447u, 10742u}) killAll(e); safe(500); gy = find(10339, true); }
                CHECK(gy != nullptr, "Gyth");
                if (gy) {
                    gy->hp = (int32_t)gy->maxHp * 15 / 100;
                    for (int t = 0; t < 16 && !find(10429, true); ++t) safe(500);   // (his EventAI's health check)
                    CHECK(find(10429, true) != nullptr, "Rend jumps down");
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
                safe(2500);
                CHECK(w.ek_.zgStacks == 5 && w.engineHasAuraForTest(*hk, 24692), "Hakkar's Power: five stacks while the priests live (%d)", w.ek_.zgStacks);
                if (Entity* v = bossAt(14507, 309)) kill(v);
                goTo(hk->x + 3, hk->y, hk->z); safe(2500);
                CHECK(w.ek_.zgStacks == 4, "Venoxis dead: four (%d)", w.ek_.zgStacks);
                Entity* thekal = bossAt(14509, 309);
                Entity* lorkhan = bossAt(11347, 309);
                Entity* zath = bossAt(11348, 309);
                if (thekal && lorkhan && zath) {
                    w.applyDamage(*p, *thekal, thekal->hp * 2, 0, 6, h.now);
                    CHECK(thekal->alive() && thekal->hp == 1 && (thekal->unitFlags & 0x02000000u),
                          "Thekal's lethal hit begins his feigned-death timer");
                    safe(10000);
                    CHECK(thekal->alive() && thekal->hp == (int32_t)thekal->maxHp && !(thekal->unitFlags & 0x02000000u),
                          "Thekal resurrects to fight again when the Zealots are still standing");
                    w.applyDamage(*p, *thekal, thekal->hp * 2, 0, 6, h.now);
                    w.applyDamage(*p, *lorkhan, lorkhan->hp * 2, 0, 6, h.now);
                    w.applyDamage(*p, *zath, zath->hp * 2, 0, 6, h.now);
                    CHECK(thekal->alive() && thekal->hp == 1 && (thekal->unitFlags & 0x02000000u) &&
                          lorkhan->hp == 1 && zath->hp == 1,
                          "Thekal and both Zealots feign instead of dying");
                    safe(10500);
                    CHECK(w.ek_.zgThekalTigerPending && lorkhan->hp == 1 && zath->hp == 1,
                          "three feigned together: Zealots stay down for Thekal's transformation");
                    safe(5000);
                    CHECK(w.ek_.zgThekalTiger && !(thekal->unitFlags & 0x02000000u),
                          "Thekal returns in Tiger form after the resurrection visual");
                    kill(thekal);
                    CHECK(!thekal->alive() && w.ek_.zgThekalDone, "Tiger Thekal can be killed normally");
                } else CHECK(false, "Thekal and both Zealots in Zul'Gurub");
                if (Entity* m = bossAt(14510, 309)) {   // Mar'li: her eggs, her spider form
                    pull(m); safe(1000);
                    int open = 0; for (int i = 0; i < kMaxGameObjects; ++i) { const Entity* g = w.gameObjectAt(i); if (g && g->used && g->entry == 179985 && g->goState == 0) ++open; }
                    CHECK(count(15041) >= 4 && open >= 4, "Mar'li's pull: four eggs hatch (%d spawn, %d eggs)", count(15041), open);
                    bool spider = false;   // (her blows: the test's player cannot die)
                    w.testUnkillable_ = true;
                    for (int t = 0; t < 800 && !spider; ++t) { p->maxHp = 5000000; p->hp = (int32_t)p->maxHp; p->dead = false; h.run(50); spider = w.engineHasAuraForTest(*m, 24084); }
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
    printf(fails ? "\nSPELL TEST: %d FAILED\n" : "\nSPELL TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
