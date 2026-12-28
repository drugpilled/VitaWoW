#include <algorithm>
#include <cstdio>
#include <cstring>
#include <set>
#include "../gui/vita_core.h"
static int bad = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++bad; } } while (0)
int main() {
    std::set<std::string> files = {"C:\\wow\\Data\\terrain.MPQ", "D:\\out\\map0.w3dp"};
    auto ex = [&](const std::string& p) { return files.count(p) > 0; };
    CHECK(w3vita::findDataDir("C:\\wow\\Data", ex) == "C:\\wow\\Data");
    CHECK(w3vita::findDataDir("C:\\wow\\Data\\", ex) == "C:\\wow\\Data");
    CHECK(w3vita::findDataDir("C:\\wow", ex) == "C:\\wow\\Data");
    CHECK(w3vita::findDataDir("C:\\wow\\Data\\terrain.MPQ", ex) == "C:\\wow\\Data");
    CHECK(w3vita::findDataDir("C:\\wow\\Data\\enUS", ex) == "C:\\wow\\Data");
    CHECK(w3vita::findDataDir("C:\\other", ex).empty());
    auto t = w3vita::steps(w3vita::Preset::Test, "C:\\wow\\Data", "D:\\out", true, true, ex);
    CHECK(t.size() == 3 && t[2].args.back() == "D:\\out\\test.w3dp");
    bool vita = false;
    for (auto& a : t[2].args) vita |= a == "--vita";
    CHECK(vita);
    auto a = w3vita::steps(w3vita::Preset::All, "C:\\wow\\Data", "D:\\out", true, true, ex);
    CHECK(a.size() == 5 && a[0].logFile == "log_all.txt");   // all + (hlod, pvs) x 2
    CHECK(w3vita::steps(w3vita::Preset::All, "C:\\wow\\Data", "D:\\out", false, false, ex).size() == 1);
    CHECK(w3vita::steps(w3vita::Preset::All, "C:\\wow\\Data", "D:\\out", true, false, ex).size() == 3);   // all + hlod x 2: no city visibility
    auto h = w3vita::steps(w3vita::Preset::Horizon, "", "D:\\out", false, false, ex);
    CHECK(h.size() == 1 && h[0].args[0] == "--hlod");   // map0 exists, map1 does not; the horizon alone
    CHECK(w3vita::steps(w3vita::Preset::Horizon, "", "D:\\out", false, true, ex).size() == 2);
    {   // the default locale is explicit enUS on the w3dconv step, right after --data
        const auto tx = w3vita::steps(w3vita::Preset::Texts, "d", "o", false, false, ex)[0].args;
        CHECK(tx.size() > 4 && tx[2] == "--locale" && tx[3] == "enUS" && tx[4] == "--texts-only");
    }
    {   // the window's texts: every row has all four translations with the same %n placeholders; a button text is found in each language
        for (const auto& r : w3vita::textRows()) {
            for (const char* t : {r.de, r.fr, r.es, r.ru}) {
                CHECK(t && *t);
                for (const char* ph : {"%1", "%2", "%3"}) CHECK((std::strstr(r.en, ph) != nullptr) == (std::strstr(t, ph) != nullptr));
            }
        }
        for (const auto& p : w3vita::presets()) for (int l = 1; l < 5; ++l) CHECK(w3vita::tr(p.button, l) != p.button && w3vita::tr(p.what, l) != p.what);
        CHECK(w3vita::tr("not a known text", 2) == "not a known text");
        CHECK(w3vita::fmt("Step %1 of %2: %3", {"1", "3", "x"}) == "Step 1 of 3: x");
        CHECK(w3vita::trTitle("Horizon meshes of map0.w3dp (report: map0.hlod.txt)", 1) == "Horizont-Meshes von map0.w3dp (Bericht: map0.hlod.txt)");
        CHECK(w3vita::trTitle("Sound and music", 4) == "Звук и музыка");
        CHECK(w3vita::languages().size() == 6);
    }
    {   // one language choice, both jobs: the window language maps to the game locale, and every w3dconv
        // step of every preset carries it as --locale (English explicitly enUS); the horizon / visibility
        // steps read packs only and carry none.
        const char* codes[6] = {"en", "de", "fr", "es", "ru", "pt"};
        const char* locales[6] = {"enUS", "deDE", "frFR", "esES", "ruRU", "ptBR"};
        auto localeOf = [](const w3gui::Step& st) {
            for (size_t i = 0; i + 1 < st.args.size(); ++i) if (st.args[i] == "--locale") return st.args[i + 1];
            return std::string();
        };
        for (int l = 0; l < 6; ++l) {
            CHECK(std::string(w3vita::languages()[(size_t)l].code) == codes[l]);
            CHECK(std::string(w3vita::languages()[(size_t)l].locale) == locales[l]);
            CHECK(std::string(w3vita::gameLocale(l)) == locales[l]);
            for (w3vita::Preset pr : {w3vita::Preset::Test, w3vita::Preset::All, w3vita::Preset::Texts, w3vita::Preset::GrassSky, w3vita::Preset::Maps, w3vita::Preset::Language, w3vita::Preset::UpdateCreatures, w3vita::Preset::UpdateGrass, w3vita::Preset::UpdatePlants, w3vita::Preset::UpdateWater, w3vita::Preset::UpdateSpells})
                for (const auto& st : w3vita::steps(pr, "d", "o", false, false, ex, false, false, w3vita::gameLocale(l)))
                    CHECK(localeOf(st) == locales[l]);
            for (const auto& st : w3vita::steps(w3vita::Preset::Horizon, "", "D:\\out", false, true, ex, false, false, w3vita::gameLocale(l)))
                CHECK(localeOf(st).empty());
        }
        CHECK(std::string(w3vita::gameLocale(-1)) == "enUS" && std::string(w3vita::gameLocale(6)) == "enUS");
        // Whole game + horizon after: only the conversion step gets --locale, the pack steps do not.
        const auto all = w3vita::steps(w3vita::Preset::All, "d", "D:\\out", true, true, ex, false, false, "deDE");
        CHECK(all.size() == 6 && localeOf(all[0]) == "deDE" && localeOf(all[1]) == "deDE");
        for (size_t i = 2; i < all.size(); ++i) CHECK(localeOf(all[i]).empty());
    }
    // Completion-message basename rule + saved-output migration. This converter makes classic
    // data only: a wrath-named output must never be blessed as the wrath folder.
    CHECK(w3vita::outputBasename("D:\\out\\classic") == "classic");
    CHECK(w3vita::outputBasename("D:\\out\\classic\\") == "classic");
    CHECK(w3vita::isClassicFolderName("D:\\out\\classic") && w3vita::isClassicFolderName("D:/out/Classic\\"));
    CHECK(w3vita::isWrathFolderName("D:/out/wrath") && w3vita::isWrathFolderName("D:\\out\\Wrath\\"));
    CHECK(!w3vita::isClassicFolderName("D:\\out\\wrath") && !w3vita::isClassicFolderName("D:\\classic2"));
    CHECK(!w3vita::isWrathFolderName("D:\\out\\classic") && !w3vita::isWrathFolderName("D:\\out\\wowvita"));
    {
        auto has = [](const char* msg, const char* part) { return std::strstr(msg, part) != nullptr; };
        using w3vita::Preset;
        // Whole-game / quick-test: only classic is copied as-is; wrath warns rename to classic.
        CHECK(has(w3vita::completionMessage(Preset::All, "D:\\out\\classic"), "Copy the output folder itself"));
        CHECK(has(w3vita::completionMessage(Preset::All, "D:\\out\\wrath"), "Rename it to classic"));
        CHECK(!has(w3vita::completionMessage(Preset::All, "D:\\out\\wrath"), "Copy the output folder itself"));
        CHECK(has(w3vita::completionMessage(Preset::Test, "D:\\out\\wrath"), "do not copy it as the wrath folder"));
        CHECK(has(w3vita::completionMessage(Preset::All, "D:\\out\\myfolder"),
                  "Copy the contents of the output folder (except log_*.txt) into ux0:data/wowvita/classic/"));
        // Partial updates merge into the existing classic folder, whatever the output is named.
        CHECK(!w3vita::isPartialUpdatePreset(Preset::All) && !w3vita::isPartialUpdatePreset(Preset::Test));
        for (Preset pr : {Preset::Texts, Preset::GrassSky, Preset::Maps, Preset::Horizon, Preset::UpdateCreatures, Preset::UpdateGrass, Preset::UpdatePlants, Preset::UpdateWater, Preset::UpdateSpells}) {
            CHECK(w3vita::isPartialUpdatePreset(pr));
            for (const char* out : {"D:\\out\\classic", "D:\\out\\myfolder"}) {
                const char* msg = w3vita::completionMessage(pr, out);
                CHECK(has(msg, "merge the contents of the output folder"));
                CHECK(has(msg, "existing ux0:data/wowvita/classic/ folder"));
                CHECK(has(msg, "do not replace that folder"));
                CHECK(!has(msg, "Copy the output folder itself"));
            }
            const char* msg = w3vita::completionMessage(pr, "D:\\out\\wrath");
            CHECK(has(msg, "merge its contents"));
            CHECK(has(msg, "existing ux0:data/wowvita/classic/ folder"));
            CHECK(has(msg, "do not copy it as wrath or replace the classic folder"));
            CHECK(!has(msg, "Copy the output folder itself"));
        }
        // Every completion message is a translated text row.
        for (Preset pr : {Preset::Test, Preset::All, Preset::Texts, Preset::GrassSky, Preset::Maps, Preset::Language, Preset::Horizon, Preset::UpdateCreatures, Preset::UpdateGrass, Preset::UpdatePlants, Preset::UpdateWater, Preset::UpdateSpells})
            for (const char* out : {"D:\\out\\classic", "D:\\out\\wrath", "D:\\out\\myfolder"})
                for (int l = 1; l < 5; ++l)
                    CHECK(w3vita::tr(w3vita::completionMessage(pr, out), l) != w3vita::completionMessage(pr, out));
    }

    {   // "Update language only": texts + interface + map pictures into lang/<locale>/ under
        // the output folder, in the picked locale, for every locale; nothing shared is remade.
        CHECK(w3vita::presets().size() == 12);
        auto hasArg = [](const w3gui::Step& st, const std::string& a) {
            return std::find(st.args.begin(), st.args.end(), a) != st.args.end();
        };
        for (const char* locale : {"enUS", "deDE", "frFR", "esES", "ruRU", "ptBR"}) {
            const auto st = w3vita::steps(w3vita::Preset::Language, "C:\\wow\\Data", "D:\\out\\classic",
                                          false, false, ex, false, false, locale);
            const std::string dir = std::string("D:\\out\\classic\\lang\\") + locale + "\\";
            CHECK(st.size() == (std::string(locale) == "enUS" ? 3u : 4u));
            if (st.size() == 4) CHECK(hasArg(st[3], "--offline-texts") && st[3].args.back() == dir + "offline_texts.ltxtz");
            CHECK(hasArg(st[0], "--texts-only") && st[0].args.back() == dir + "texts.w3dp");
            CHECK(hasArg(st[1], "--ui") && !hasArg(st[1], "--ui-maps-only") && st[1].args.back() == dir + "ui.w3dp");
            CHECK(hasArg(st[2], "--ui") && hasArg(st[2], "--ui-maps-only") && st[2].args.back() == dir + "ui_maps.w3dp");
            for (const auto& step : st) {
                CHECK(hasArg(step, "--locale") && hasArg(step, locale));
                for (const auto& a : step.args)   // no shared pack is rewritten
                    CHECK(a.find("common.w3dp") == std::string::npos && a.find("map0.w3dp") == std::string::npos &&
                          a.find("sound") == std::string::npos);
            }
        }
        // A stray locale string never becomes a folder of its own.
        CHECK(w3vita::languageFolderName("deDE") == "deDE" && w3vita::languageFolderName("") == "enUS" &&
              w3vita::languageFolderName("..\\evil") == "enUS");
        // It needs a base conversion in the output folder (pool or map pack).
        CHECK(w3vita::hasBaseConversion("D:\\out", ex));   // map0.w3dp is in the fixture set
        std::set<std::string> poolOnly = {"D:\\out\\common.w3dp"};
        CHECK(w3vita::hasBaseConversion("D:\\out", [&](const std::string& p) { return poolOnly.count(p) > 0; }));
        std::set<std::string> testOnly = {"D:\\out\\test.w3dp"};   // a quick-test-only install can add a language too
        CHECK(w3vita::hasBaseConversion("D:\\out", [&](const std::string& p) { return testOnly.count(p) > 0; }));
        CHECK(!w3vita::hasBaseConversion("D:\\empty", ex));
        CHECK(w3vita::needsData(w3vita::Preset::Language));
        CHECK(w3vita::isPartialUpdatePreset(w3vita::Preset::Language));
        const char* msg = w3vita::completionMessage(w3vita::Preset::Language, "D:\\out\\classic");
        CHECK(std::strstr(msg, "merge the lang folder") && std::strstr(msg, "pick the language in Settings > Interface and restart"));
        const char* wmsg = w3vita::completionMessage(w3vita::Preset::Language, "D:\\out\\wrath");
        CHECK(std::strstr(wmsg, "do not copy it as wrath") && !std::strstr(wmsg, "Copy the output folder itself"));
    }
    {   // The small-update buttons run the scripts' exact steps: own slot files, exact base
        // revision restated, partial updates (merge, never replace the classic folder).
        auto hasArg = [](const w3gui::Step& st, const std::string& a) {
            return std::find(st.args.begin(), st.args.end(), a) != st.args.end();
        };
        const auto cr = w3vita::steps(w3vita::Preset::UpdateCreatures, "C:\\wow\\Data", "D:\\out", false, false, ex);
        CHECK(cr.size() == 1 && cr[0].logFile == "log_update_creatures.txt" &&
              hasArg(cr[0], "--update-creatures") && hasArg(cr[0], "--from-revision") && hasArg(cr[0], "23") &&
              cr[0].args.back() == "D:\\out");
        const auto gr = w3vita::steps(w3vita::Preset::UpdateGrass, "C:\\wow\\Data", "D:\\out", false, false, ex);
        CHECK(gr.size() == 1 && gr[0].logFile == "log_update_grass.txt" &&
              hasArg(gr[0], "--update-grass") && hasArg(gr[0], "--from-revision") && hasArg(gr[0], "25") &&
              gr[0].args.back() == "D:\\out");
        const auto pl = w3vita::steps(w3vita::Preset::UpdatePlants, "C:\\wow\\Data", "D:\\out", false, false, ex);
        CHECK(pl.size() == 1 && pl[0].logFile == "log_update_plants.txt" &&
              hasArg(pl[0], "--update-plants") && hasArg(pl[0], "--from-revision") && hasArg(pl[0], "26") &&
              pl[0].args.back() == "D:\\out");
        CHECK(w3vita::needsData(w3vita::Preset::UpdatePlants) && w3vita::isPartialUpdatePreset(w3vita::Preset::UpdatePlants));
        const auto wa = w3vita::steps(w3vita::Preset::UpdateWater, "C:\\wow\\Data", "D:\\out", false, false, ex);
        CHECK(wa.size() == 1 && wa[0].logFile == "log_update_water.txt" &&
              hasArg(wa[0], "--update-water") && hasArg(wa[0], "--from-revision") && hasArg(wa[0], "27") &&
              wa[0].args.back() == "D:\\out");
        CHECK(w3vita::needsData(w3vita::Preset::UpdateWater));
        const auto se = w3vita::steps(w3vita::Preset::UpdateSpells, "C:\\wow\\Data", "D:\\out", false, false, ex);
        CHECK(se.size() == 1 && se[0].logFile == "log_update_spells.txt" &&
              hasArg(se[0], "--update-spells") && hasArg(se[0], "--from-revision") && hasArg(se[0], "28") &&
              se[0].args.back() == "D:\\out");
        CHECK(w3vita::needsData(w3vita::Preset::UpdateSpells));
        CHECK(w3vita::needsData(w3vita::Preset::UpdateCreatures) && w3vita::needsData(w3vita::Preset::UpdateGrass));
        CHECK(w3vita::isPartialUpdatePreset(w3vita::Preset::UpdateCreatures) &&
              w3vita::isPartialUpdatePreset(w3vita::Preset::UpdateGrass));
    }
    {   // G04: "Update texts" and "Quick test" copy the offline translations in too (the
        // scripts always did); English needs no payload and gets no extra step.
        auto hasArg = [](const w3gui::Step& st, const std::string& a) {
            return std::find(st.args.begin(), st.args.end(), a) != st.args.end();
        };
        const auto tx = w3vita::steps(w3vita::Preset::Texts, "d", "o", false, false, ex, false, false, "deDE", "exe");
        CHECK(tx.size() == 2 && hasArg(tx[1], "--offline-texts") && tx[1].args.back() == "o\\offline_texts.ltxtz");
        const auto te = w3vita::steps(w3vita::Preset::Test, "d", "o", false, false, ex, false, false, "deDE", "exe");
        CHECK(te.size() == 4 && hasArg(te[3], "--offline-texts") && te[3].args.back() == "o\\offline_texts.ltxtz");
        CHECK(w3vita::steps(w3vita::Preset::Texts, "d", "o", false, false, ex).size() == 1);
        CHECK(w3vita::steps(w3vita::Preset::Test, "d", "o", false, false, ex).size() == 3);
    }
    CHECK(w3vita::migrateSavedOutput("D:\\games\\wowvita") == "D:\\games\\classic");

    CHECK(w3vita::migrateSavedOutput("D:\\games\\wowvita\\") == "D:\\games\\classic");
    CHECK(w3vita::migrateSavedOutput("D:\\games\\myfolder") == "D:\\games\\myfolder");
    CHECK(w3vita::migrateSavedOutput("") == "");
    std::printf(bad ? "FAILED\n" : "vita_core ok\n");
    return bad != 0;
}
