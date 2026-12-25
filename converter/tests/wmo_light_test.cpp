// wmo_light.hpp: which light a batch of a WMO group takes, and how a doorway blends.
#include "../src/wmo_light.hpp"

#include <cstdio>

using namespace w3d::wmolight;
static int fails = 0;
static void check(const char* what, bool ok) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
static bool near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

int main() {
    std::vector<uint8_t> file(8 + 4 + 8 + 68, 0);
    std::memcpy(&file[0], "REVM", 4); file[4] = 4;
    std::memcpy(&file[12], "PGOM", 4); file[16] = 68;
    file[20 + 0x28] = 2; file[20 + 0x2A] = 3; file[20 + 0x2C] = 1;
    BatchRuns r;
    check("runs read", batchRuns(file, &r) && r.trans == 2 && r.interior == 3 && r.exterior == 1);
    file.resize(40);
    BatchRuns cut;
    check("a cut header is refused", !batchRuns(file, &cut));
    check("trans, int, ext in order", batchClass(r, 0, 6, 0x2000, 0, true) == Trans && batchClass(r, 1, 6, 0x2000, 0, true) == Trans &&
          batchClass(r, 2, 6, 0x2000, 0, true) == Int && batchClass(r, 4, 6, 0x2000, 0, true) == Int && batchClass(r, 5, 6, 0x2000, 0, true) == Ext);
    check("no baked colours: the sun", batchClass(r, 2, 6, 0x2000, 0, false) == Ext);
    check("the outside's window faces", batchClass(r, 2, 6, 0x2000, kMatExtLight, true) == Ext);
    check("counts that do not add up: the group's flags", batchClass(r, 0, 9, 0x2000, 0, true) == Int && batchClass(r, 3, 9, 0x8, 0, true) == Ext &&
          batchClass(r, 3, 9, 0x2040, 0, true) == Ext);

    // a door in the plane x = 0, y -1..1, z 0..3; the room is x > 0
    Portal door;
    door.poly = {{0, -1, 0}, {0, 1, 0}, {0, 1, 3}, {0, -1, 3}};
    door.n = {1, 0, 0}; door.d = 0; door.side = 1; door.outdoors = true;
    std::vector<Portal> one{door};
    check("in the doorway: daylight", near(outdoorShare({0, 0, 1}, one), 1));
    check("3 yd straight in: half", near(outdoorShare({3, 0, 1}, one), 0.5f));
    check("6 yd in: none", outdoorShare({6, 0, 1}, one) == 0);
    check("beyond the door: daylight", near(outdoorShare({-4, 0, 1}, one), 1));
    check("beside the door: by the distance to its frame", near(outdoorShare({0, 4, 1}, one), 0.5f) && near(outdoorShare({4, 1.0f + 3.0f, 1}, one), 1 - 5.0f / 6.0f));
    one[0].side = 0;
    check("side not known: no whole room outdoors", near(outdoorShare({-4, 0, 1}, one), 1 - 4.0f / 6.0f) && outdoorShare({-9, 0, 1}, one) == 0);
    one[0].side = -1; one[0].n = {-1, 0, 0};
    check("the plane turned round: the same", near(outdoorShare({3, 0, 1}, one), 0.5f) && near(outdoorShare({-4, 0, 1}, one), 1));
    Portal inner = door;
    for (Vec& v : inner.poly) v.x = 3;
    inner.d = -3; inner.side = -1; inner.outdoors = false;
    check("a portal to another room takes the daylight back", outdoorShare({2.5f, 0, 1}, {door, inner}) == 0);
    Portal second = door;
    for (Vec& v : second.poly) v.y += 2;
    check("two doors add up to at most daylight", near(outdoorShare({1, 1, 1}, {door, second}), 1));
    check("no portals", outdoorShare({0, 0, 0}, {}) == 0);
    std::printf(fails ? "WMO LIGHT TEST: %d FAILED\n" : "WMO LIGHT TEST: PASS\n", fails);
    return fails != 0;
}
