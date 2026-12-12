#include <algorithm>
#include <cstdio>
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
    CHECK(w3vita::steps(w3vita::Preset::Texts, "d", "o", false, false, ex)[0].args[2] == "--texts-only");
    {   // the language button: --locale on every step, none for English
        auto de = w3vita::steps(w3vita::Preset::Test, "d", "o", false, false, ex, "deDE");
        bool all = !de.empty();
        for (const auto& st : de) all = all && st.args.size() >= 2 && st.args[st.args.size() - 2] == "--locale" && st.args.back() == "deDE";
        CHECK(all);
        for (const auto& st : w3vita::steps(w3vita::Preset::Test, "d", "o", false, false, ex)) CHECK(std::find(st.args.begin(), st.args.end(), "--locale") == st.args.end());
        CHECK(w3vita::languages().size() == 5);
    }
    std::printf(bad ? "FAILED\n" : "vita_core ok\n");
    return bad != 0;
}
