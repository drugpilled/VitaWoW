// The ground effect tables' cross reference (ground_effects.hpp). The first rows are GroundEffectDoodad.dbc's own, from a
// 1.12.1 client's converter log: id, tag, name.
#include <cstdio>
#include <map>
#include <string>

#include "../src/ground_effects.hpp"

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (!(cond)) { ++failures; std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); } } while (0)

int main() {
    using namespace w3d::groundfx;
    struct Row { uint32_t col[2]; const char* name; };
    const Row rows[] = {{{1, 0}, "ElwFlo01.mdl"}, {{2, 1}, "ElwFlo02.mdl"}, {{3, 2}, "ElwFlo03.mdl"},
                        {{4, 3}, "ElwGra01.mdl"}, {{5, 4}, "ElwGra02.mdl"}, {{6, 5}, "ElwGra03.mdl"}};
    CHECK(keyColumn(2) == 1);   // 1.12: id, tag, name
    CHECK(keyColumn(1) == 0);   // Wrath: id, name, flags
    std::map<uint32_t, std::string> plant;
    for (const Row& r : rows) plant[r.col[keyColumn(2)]] = r.name;
    CHECK(plant[3] == "ElwGra01.mdl");   // by id it was ElwFlo03, the row before
    CHECK(plant[0] == "ElwFlo01.mdl");

    CHECK(zeroIsAPlant({"", "ElwGra01.mdl", "", ""}));
    CHECK(zeroIsAPlant({"World\\NoDXT\\Detail\\elwgra01.mdl", "", "", ""}));
    CHECK(!zeroIsAPlant({"", "", "SivFlo03.mdx", "SivFlo03.mdx"}));   // Silverpine's effect 1381: two slots are empty
    CHECK(!zeroIsAPlant({"", "", "", ""}));
    std::printf("ground_effects: %d checks, %d failed\n", checks, failures);
    return failures ? 1 : 0;
}
