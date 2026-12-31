#include "../offline/offline_options.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <initializer_list>
#include <string>
using namespace w3n::offline;
int main() {
    const char* path = "realm_options_test.tmp";
    FILE* f = std::fopen(path, "w");
    assert(f);
    std::fputs("SocialAggro=0\nDamage.Fall=0\nDrowning=0\nRaid.Allies=0\nRaid.Size=10\nRate.XP.Kill=5\nRate.XP.Quest=3\nRate.XP.Explore=9\nRate.Drop.Item=5\nRate.Drop.Money=3\nRate.Rest=3\nAuctionHouse.Refresh=8\nTime.DayLength=24\nRate.Respawn=0.25\n", f);
    std::fclose(f);
    assert(realmLoad(path));
    assert(g_socialAggro && g_realm.fallDamage && g_realm.drowning && g_realm.raidAllies && g_realm.raidSize == 40);
    assert(g_realm.xpKill == 2 && g_realm.xpQuest == 2 && g_realm.xpExplore == 2 && g_realm.dropItems == 2 && g_realm.dropMoney == 2 && g_realm.rest == 2);
    assert(g_realm.auctionRefresh == 8 && g_realm.dayLength == 24 && g_realm.respawn == 0.25f);
    assert(realmOptionCount() == 23);
    for (int i=0; i<realmOptionCount(); ++i) {
        const char* name = realmOptionName(i);
        for (const char* removed : {"Social aggro","Fall damage","Drowning","Raid allies","Raid size"})
            assert(std::strcmp(name, removed) != 0);
        if (!std::strncmp(name,"XP ",3) || !std::strcmp(name,"Item drops") || !std::strcmp(name,"Money drops") || !std::strcmp(name,"Rested XP")) {
            for (int j=0;j<12;++j) {
                realmOptionCycle(i,1);
                assert(std::atof(realmOptionValue(i)+1) <= 2);
            }
        }
    }
    g_realm.xpKill = 8;
    g_realm.rest = 5;
    g_socialAggro = false;
    g_realm.raidSize = 10;
    assert(realmSave(path));
    assert(g_realm.xpKill == 8 && g_realm.rest == 5);
    assert(realmLoad(path));
    assert(g_realm.xpKill == 2 && g_realm.rest == 2);
    assert(g_socialAggro && g_realm.raidSize == 40);
    // Map grid residency keys are conf-only (no Settings > Realm row): stock defaults, vMaNGOS clamps
    assert(g_realm.gridUnload && g_realm.gridCleanUpDelayMs == 300000 &&
           g_realm.visibilityContinents == 100 && g_realm.visibilityInstances == 170);
    f = std::fopen(path, "w"); assert(f);
    std::fputs("GridUnload=0\nGridCleanUpDelay=1000\nVisibility.Distance.Continents=90\nVisibility.Distance.Instances=9999\n", f);
    std::fclose(f);
    assert(realmLoad(path));
    assert(!g_realm.gridUnload && g_realm.gridCleanUpDelayMs == 60000 &&
           g_realm.visibilityContinents == 90 && g_realm.visibilityInstances > 532 && g_realm.visibilityInstances < 533);
    assert(realmOptionCount() == 23);
    assert(realmSave(path));
    assert(realmLoad(path));
    assert(!g_realm.gridUnload && g_realm.gridCleanUpDelayMs == 60000 && g_realm.visibilityContinents == 90);
    // Tier0 G11: a huge realm file is capped; rules past the cap keep their defaults.
    f = std::fopen(path, "w"); assert(f);
    for (int i = 0; i < 9000; ++i) std::fputs("# junk\n", f);
    std::fputs("GridUnload=0\n", f);
    std::fclose(f);
    assert(realmLoad(path));
    assert(g_realm.gridUnload);   // past the 8192-line cap: not read
    assert(realmSave(path));     // ...and a save keeps it commented, not live
    assert(realmLoad(path));
    assert(g_realm.gridUnload);   // still not read after the save: no override
    {
        FILE* rf2 = std::fopen(path, "r"); assert(rf2);
        std::string all2; char buf2[512];
        while (std::fgets(buf2, sizeof buf2, rf2)) all2 += buf2;
        std::fclose(rf2);
        assert(all2.find("# GridUnload=0") != std::string::npos);
    }
    // a hand-edited value between choices steps to the next choice, not nearest-plus-one;
    // the hour values clamp to what the world uses, so the page shows the truth
    f = std::fopen(path, "w"); assert(f);
    std::fputs("Rate.XP.Kill=1.4\nAuctionHouse.Refresh=100\nTime.DayLength=100\nRate.Respawn=0.3\n", f);
    std::fclose(f);
    assert(realmLoad(path));
    assert(g_realm.auctionRefresh == 12 && g_realm.dayLength == 24);
    for (int i = 0; i < realmOptionCount(); ++i) {
        if (!std::strcmp(realmOptionName(i), "XP from kills")) {
            realmOptionCycle(i, 1);
            assert(g_realm.xpKill == 1.5f);
            realmOptionCycle(i, -1);
            assert(g_realm.xpKill == 1.0f);
        }
        if (!std::strcmp(realmOptionName(i), "Respawn time")) {
            realmOptionCycle(i, 1);
            assert(g_realm.respawn == 0.5f);
        }
    }
    // a hand-edited respawn rate clamps to the page's range, like the hour values
    f = std::fopen(path, "w"); assert(f);
    std::fputs("Rate.Respawn=100\n", f); std::fclose(f);
    assert(realmLoad(path)); assert(g_realm.respawn == 2.0f);
    f = std::fopen(path, "w"); assert(f);
    std::fputs("Rate.Respawn=0\n", f); std::fclose(f);
    assert(realmLoad(path)); assert(g_realm.respawn == 0.25f);
    // past 0..100 clamps to the nearest end, not back to the default; a switch word that
    // is not a switch value keeps its default instead of reading as off
    f = std::fopen(path, "w"); assert(f);
    std::fputs("Rate.XP.Kill=1000\nRate.Respawn=-5\nTime.DayLength=1000\nAuctionHouse.Refresh=-2\n"
               "Durability=banana\nGroup.XP=off\nCompanion.Pets=yes\nDeathSickness=maybe\n", f); std::fclose(f);
    assert(realmLoad(path));
    assert(g_realm.xpKill == 2 && g_realm.respawn == 0.25f && g_realm.dayLength == 24 && g_realm.auctionRefresh == 0.5f);
    assert(g_durability && !g_realm.groupXp && g_realm.companionPets && g_realm.deathSickness);
    // hand-edited shapes: a BOM, tabs, comments and quotes around a switch word, a
    // semicolon note, a quoted key, and numbers too long for any integer type
    f = std::fopen(path, "wb"); assert(f);
    std::fputs("\xEF\xBB\xBF" "Durability = 0\t# off for now\n"
               "Group.XP = \"off\"\n"
               "Companion.Pets = no; the note\n"
               "\"DeathSickness\" = 00000001\n"
               "Guards.Help = 00000000\n"
               "Critters.Flee = 99999999999999999999999\n"
               "ItemSets = -0000001\n"
               "Loot.Groups = OFF # shouty\n", f); std::fclose(f);
    assert(realmLoad(path));
    assert(!g_durability && !g_realm.groupXp && !g_realm.companionPets && g_realm.deathSickness &&
           !g_realm.guardsHelp && g_realm.crittersFlee && g_realm.itemSets && !g_realm.lootGroups);

    // switch words as written: 0.0 / 0,0 off, GridUnload takes words, comma decimals,
    // an overflowing exponent clamps instead of dropping to the default, keys any case
    f = std::fopen(path, "w"); assert(f);
    std::fputs("durability=0.0\nGroup.XP=0,0\nCompanion.Pets=1.0\nGridUnload=off\n"
               "Rate.XP.Kill=1,5\nRate.Respawn=1e999\nTime.DayLength=-1e999\n"
               "Visibility.Distance.Continents=1e999\nGridCleanUpDelay=1e999\n", f); std::fclose(f);
    assert(realmLoad(path));
    assert(!g_durability && !g_realm.groupXp && g_realm.companionPets && !g_realm.gridUnload);
    assert(g_realm.xpKill == 1.5f && g_realm.respawn == 2.0f && g_realm.dayLength == 0.25f);
    assert(g_realm.visibilityContinents > 532 && g_realm.gridCleanUpDelayMs == 2147483647u);
    // quoted numbers read as written, comma decimal and conf-only keys included
    f = std::fopen(path, "w"); assert(f);
    std::fputs("Rate.XP.Kill = \"1,5\"\nRate.Drop.Money = '0,5'\nGridCleanUpDelay = \"90000\"\n"
               "Visibility.Distance.Continents = \"90,5\" # quoted\nGroup.XP = 'off'\n", f); std::fclose(f);
    assert(realmLoad(path));
    assert(g_realm.xpKill == 1.5f && g_realm.dropMoney == 0.5f && !g_realm.groupXp);
    assert(g_realm.gridCleanUpDelayMs == 90000u && g_realm.visibilityContinents == 90.5f);
    // a UTF-16 conf (a Windows editor's save, either byte order) reads whole
    for (int be = 0; be <= 1; ++be) {
        f = std::fopen(path, "wb"); assert(f);
        const char* txt = "Durability=0\nRate.XP.Kill=1.5\nGridUnload=no\n";
        std::fputc(be ? 0xFE : 0xFF, f); std::fputc(be ? 0xFF : 0xFE, f);
        for (const char* q = txt; *q; ++q) {
            if (be) std::fputc(0, f);
            std::fputc(*q, f);
            if (!be) std::fputc(0, f);
        }
        std::fclose(f);
        assert(realmLoad(path));
        assert(!g_durability && g_realm.xpKill == 1.5f && !g_realm.gridUnload);
    }
    // precision: a hand-edited visibility distance survives save/reload as written
    f = std::fopen(path, "w"); assert(f);
    std::fputs("Visibility.Distance.Continents=123.456\n", f); std::fclose(f);
    assert(realmLoad(path));
    const float vis = g_realm.visibilityContinents;
    assert(realmSave(path)); assert(realmLoad(path));
    assert(g_realm.visibilityContinents == vis);
    // unknown keys and the player's comments survive a save, once; a leading comma
    // decimal and the short switch words read like pad.txt's
    f = std::fopen(path, "w"); assert(f);
    std::fputs("# my realm notes\nFuture.Key = 7\nRate.XP.Kill = 1,5 # faster\n"
               "Durability = n\nGridUnload = y\nRate.Drop.Money = ,5\n", f);
    std::fclose(f);
    assert(realmLoad(path));
    assert(g_realm.xpKill == 1.5f && !g_durability && g_realm.gridUnload && g_realm.dropMoney == 0.5f);
    assert(realmSave(path));
    {
        FILE* rf = std::fopen(path, "r"); assert(rf);
        std::string all; char buf[512];
        while (std::fgets(buf, sizeof buf, rf)) all += buf;
        std::fclose(rf);
        assert(all.find("# my realm notes") != std::string::npos);
        assert(all.find("Future.Key = 7") != std::string::npos);
        assert(all.find("# faster") != std::string::npos);
        assert(realmLoad(path)); assert(realmSave(path));
        rf = std::fopen(path, "r"); assert(rf);
        std::string again;
        while (std::fgets(buf, sizeof buf, rf)) again += buf;
        std::fclose(rf);
        assert(again == all);   // preserved lines and generated comments do not duplicate
    }
    // retired rules come back as marked comments, once, never live-looking
    f = std::fopen(path, "w"); assert(f);
    std::fputs("SocialAggro = 0\nRaid.Size = 10\nCity.Citizens = 1\n", f); std::fclose(f);
    assert(realmLoad(path));
    assert(g_socialAggro && g_realm.raidSize == 40.0f);   // retired lines change nothing
    assert(realmSave(path));
    {
        FILE* rf = std::fopen(path, "r"); assert(rf);
        std::string all; char buf[512];
        while (std::fgets(buf, sizeof buf, rf)) all += buf;
        std::fclose(rf);
        assert(all.find("# retired (no longer used): SocialAggro = 0") != std::string::npos);
        assert(all.find("# retired (no longer used): Raid.Size = 10") != std::string::npos);
        assert(all.find("\nSocialAggro") == std::string::npos);
        assert(realmLoad(path)); assert(realmSave(path));
        rf = std::fopen(path, "r"); assert(rf);
        std::string again;
        while (std::fgets(buf, sizeof buf, rf)) again += buf;
        std::fclose(rf);
        assert(again == all);   // the retired comments do not duplicate
    }
    // unreadable known lines, switch words on numbers, a >255-char note and UTF-16
    // without a BOM all survive; the stock reset resets AutoGear; tiny rates write plain
    f = std::fopen(path, "w"); assert(f);
    std::fputs("Durability=banana\nRate.XP.Kill=on\nGridCleanUpDelay=yes\nCompanion.AutoGear=maybe\n# ", f);
    for (int i = 0; i < 300; ++i) std::fputc('y', f);
    std::fputs("\nRate.Drop.Money=0.00001\n", f);
    std::fclose(f);
    assert(realmLoad(path));
    assert(g_durability && g_realm.xpKill == 1 && g_realm.gridCleanUpDelayMs == 300000 && g_legacyCompanionAutoGear);
    assert(realmSave(path));
    {
        FILE* rf = std::fopen(path, "r"); assert(rf);
        std::string all; char buf[1024];
        while (std::fgets(buf, sizeof buf, rf)) all += buf;
        std::fclose(rf);
        assert(all.find("Durability=banana") != std::string::npos);
        assert(all.find("Rate.XP.Kill=on") != std::string::npos);
        assert(all.find("GridCleanUpDelay=yes") != std::string::npos);
        assert(all.find("Companion.AutoGear=maybe") != std::string::npos);
        assert(all.find(std::string(300, 'y')) != std::string::npos);
        assert(all.find("Rate.Drop.Money = 0.00001") != std::string::npos);
        assert(all.find("1e-05") == std::string::npos);
        assert(realmLoad(path)); assert(realmSave(path));
        rf = std::fopen(path, "r"); assert(rf);
        std::string again;
        while (std::fgets(buf, sizeof buf, rf)) again += buf;
        std::fclose(rf);
        assert(again == all);   // preserved unreadable lines do not duplicate
    }
    {   // trailing junk is not a value; underflow is still nonzero; the older,
        // longer generated Party Management help does not ride beside the new one
        f = std::fopen(path, "w"); assert(f);
        std::fputs("# mine\n"
                   "# Casual: new hires get scaling companion heirlooms. Hardcore: ordinary level gear to upgrade. Changes only affect newly hired companions.\n"
                   "# Casual: scaling heirlooms for new hires. Hardcore: ordinary gear to upgrade. New hires only.\n"
                   "# Casual: scaling heirlooms for new hires, companion repairs 1/4. Hardcore: ordinary gear, repairs 1/2.\n"
                   "# Multiplies ungrouped loot chances (kills, chests, pockets, gathering, quest drops); group shares unchanged\n"
                   "Rate.XP.Kill=2banana\nDurability=off banana\nParty.Hardcore=1e-9999\n", f);
        std::fclose(f);
        realmResetDefaults();
        assert(realmLoad(path));
        assert(g_realm.xpKill == 1 && g_durability);   // junk kept the defaults
        assert(g_realm.partyHardcore);   // 1e-9999 is on, not underflowed off
        assert(realmSave(path));
        FILE* rf = std::fopen(path, "r"); assert(rf);
        std::string all; char buf[512];
        while (std::fgets(buf, sizeof buf, rf)) all += buf;
        std::fclose(rf);
        assert(all.find("Rate.XP.Kill=2banana") != std::string::npos);
        assert(all.find("Durability=off banana") != std::string::npos);
        assert(all.find("# mine") != std::string::npos);
        assert(all.find("new hires get scaling") == std::string::npos);   // stale generated help gone
        assert(all.find("New hires only") == std::string::npos);   // the next wording too (repairs reprice everyone)
        assert(all.find("Casual: heirlooms for new hires, repairs 1/4. Hardcore: ordinary gear for new hires") != std::string::npos);
        assert(all.find("group shares unchanged while Loot groups is on") != std::string::npos);
        assert(all.find("group shares unchanged\n") == std::string::npos);   // the caveat-less wording is gone
    }
    for (int be = 0; be <= 1; ++be) {
        f = std::fopen(path, "wb"); assert(f);
        const char* txt = "# mine\nDurability=0\nCompanion.AutoGear=0\n";
        for (const char* q = txt; *q; ++q) {
            if (be) std::fputc(0, f);
            std::fputc(*q, f);
            if (!be) std::fputc(0, f);
        }
        std::fclose(f);
        assert(realmLoad(path));
        assert(!g_durability && !g_legacyCompanionAutoGear);
        assert(realmSave(path));
        FILE* rf = std::fopen(path, "r"); assert(rf);
        std::string all; char buf[512];
        while (std::fgets(buf, sizeof buf, rf)) all += buf;
        std::fclose(rf);
        assert(all.find("# mine") != std::string::npos);   // preserved as text
    }
    {   // a player's own "# Switches:" note is not generated text; a conf with no
        // Durability row still honours the legacy durability switch file
        f = std::fopen(path, "w"); assert(f);
        std::fputs("# Switches: mine, hands off\nRate.XP.Kill=1.5\n", f);
        std::fclose(f);
        assert(std::system("mkdir -p 'sdmc:/3ds/w3dproto/saves/classic' && "
                           "touch 'sdmc:/3ds/w3dproto/saves/classic/offline_durability_off.txt'") == 0);
        assert(realmLoad(path));
        assert(!g_durability);   // no Durability row: the legacy switch file still counts
        std::remove("sdmc:/3ds/w3dproto/saves/classic/offline_durability_off.txt");
        assert(realmSave(path));
        FILE* rf = std::fopen(path, "r"); assert(rf);
        std::string all; char buf[512];
        while (std::fgets(buf, sizeof buf, rf)) all += buf;
        std::fclose(rf);
        assert(all.find("# Switches: mine, hands off") != std::string::npos);
        // the tail past the reader caps rides through a save
        f = std::fopen(path, "w"); assert(f);
        std::fputs("Rate.XP.Kill=1.5\n", f);
        for (int i = 0; i < 9000; ++i) std::fprintf(f, "# filler %d\n", i);
        std::fputs("# the tail note\n", f);
        std::fclose(f);
        assert(realmLoad(path));
        assert(realmSave(path));
        rf = std::fopen(path, "r"); assert(rf);
        all.clear();
        while (std::fgets(buf, sizeof buf, rf)) all += buf;
        std::fclose(rf);
        assert(all.find("# the tail note") != std::string::npos);
        assert(!realmLoad("/tmp"));   // a folder is not an empty conf
    }
    realmResetDefaults();
    assert(g_legacyCompanionAutoGear);   // the stock reset resets AutoGear too
    std::remove(path);
    realmResetDefaults();
    assert(g_realm.gridUnload && g_realm.gridCleanUpDelayMs == 300000 && g_realm.visibilityContinents == 100);
    assert(g_realm.xpKill == 1 && g_realm.rest == 1);
}
