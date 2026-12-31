// sky_test — 6.60: sky.txt (w3dconv --texts-only over converter/tests/gen_sky_data.py's Light.dbc) through the client's sky::SkyTable:
//   the map's global light at midnight / dawn / noon / dusk (a curve wrapping through the day), the zone light inside and between its
//   radii (the even share), outside it, another map, a map without lights; the server's clock (sky::clockHour) across midnight.
//   sky_test <sky.txt> [the --update-water file: the water's own colours]
#include "../source/sky.hpp"

#include "w3d_pack_reader.hpp"
#include "w3d_water_light.h"

#include <cmath>
#include <cstdio>
#include <string>

static int g_fail = 0, g_checks = 0;
#define CHECK(c, ...) do { ++g_checks; if (!(c)) { ++g_fail; std::printf("FAIL %d: ", __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)
static bool near3(const sky::Rgb& c, float r, float g, float b, float tol = 1.0f) {
    return std::fabs(c.r - r) <= tol && std::fabs(c.g - g) <= tol && std::fabs(c.b - b) <= tol;
}

int main(int argc, char** argv) {
    if (argc < 2) { std::puts("usage: sky_test <sky.txt> [commonu-water.w3dp]"); return 2; }
    sky::SkyTable t;
    CHECK(!t.opened() && !t.setMap(0), "nothing before open");
    CHECK(t.open(argv[1]), "open");
    CHECK(!sky::SkyTable().open("/nonexistent/sky.txt"), "a missing file");
    CHECK(t.setMap(0) && t.volumes() == 2, "map 0: %zu volumes", t.volumes());
    sky::Colors c;
    // the global light (far from the zone): the top goes midnight (0, 0, 16) -> noon (70, 120, 200) -> midnight again
    CHECK(t.colors(0, 0, 0, 12.0f, &c) && near3(c.top, 70, 120, 200) && near3(c.fog, 190, 210, 230), "noon: top %.0f %.0f %.0f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(0, 0, 0, 0.0f, &c) && near3(c.top, 0, 0, 16) && near3(c.mid, 110, 155, 215), "midnight: top %.0f %.0f %.0f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(0, 0, 0, 6.0f, &c) && near3(c.top, 35, 60, 108), "dawn (halfway up): %.0f %.0f %.0f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(0, 0, 0, 18.0f, &c) && near3(c.top, 35, 60, 108), "dusk (halfway down, through the wrap): %.0f %.0f %.0f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(0, 0, 0, 21.0f, &c) && near3(c.top, 17.5f, 30, 62), "21:00: %.1f %.1f %.1f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(0, 0, 0, 36.0f, &c) && near3(c.top, 70, 120, 200), "an hour past 24 wraps (36 = noon)");
    // the zone light at (-8800, -100): inner 100, outer 300 (constant red)
    CHECK(t.colors(-8800, -100, 40, 0.0f, &c) && near3(c.top, 200, 40, 40) && near3(c.fog, 120, 80, 80), "inside the zone: %.0f %.0f %.0f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(-8800 + 80, -100, 40, 3.0f, &c) && near3(c.top, 200, 40, 40), "inside the inner radius");
    // 200 yd from the centre: halfway between the radii, evenly -> half the zone, half the global light (at noon 70 120 200)
    CHECK(t.colors(-8800 + 200, -100, 40, 12.0f, &c) && near3(c.top, 135, 80, 120, 1.5f), "between the radii: %.1f %.1f %.1f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(-8800 + 250, -100, 40, 12.0f, &c) && near3(c.top, 102.5f, 100, 160, 1.5f), "three quarters of the way out: %.1f %.1f %.1f", c.top.r, c.top.g, c.top.b);
    CHECK(t.colors(-8800, -100, 240, 12.0f, &c) && near3(c.top, 135, 80, 120, 1.5f), "200 yd above it: the same as beside it (%.1f)", c.top.r);
    CHECK(t.colors(-8800, -100, -400, 12.0f, &c) && near3(c.top, 70, 120, 200), "far under it: the global light");
    CHECK(t.colors(-8800 + 400, -100, 40, 12.0f, &c) && near3(c.top, 70, 120, 200), "outside the zone: the global light");
    // 6.61: the sky models: the zone's light has one (LightSkybox 5), the global light of the map none
    CHECK(t.skyboxAt(-8800, -100, 40) == 5, "the zone's sky model: %u", t.skyboxAt(-8800, -100, 40));
    CHECK(t.skyboxAt(-8800 + 100, -100, 40) == 5, "at the inner radius");
    CHECK(t.skyboxAt(-8800 + 400, -100, 40) == 0, "outside the zone: the global light has none");
    CHECK(t.skyboxAt(-8800 + 250, -100, 40) == 0, "less than half inside the zone: the global light");
    // another map
    CHECK(t.setMap(1) && t.volumes() == 1, "map 1");
    CHECK(t.skyboxAt(0, 0, 0) == 6, "map 1: its global light's sky model");
    CHECK(t.colors(-8800, -100, 40, 9.0f, &c) && near3(c.top, 20, 200, 20) && near3(c.fog, 60, 120, 60), "map 1: its own global light");
    sky::Colors dflt;
    CHECK(t.setMap(0) && t.colors(30000, 0, 0, 12.0f, &dflt), "map 0, far from its zones: its global light");
    CHECK(t.setMap(5) && t.volumes() == 1 && t.colors(0, 0, 0, 12.0f, &c) && near3(c.top, dflt.top.r, dflt.top.g, dflt.top.b) && near3(c.fog, dflt.fog.r, dflt.fog.g, dflt.fog.b),
          "a map without lights: the global light of map 0, as the original");
    CHECK(t.setMap(0) && t.colors(0, 0, 0, 12.0f, &c), "back to map 0");
    // the server's clock: 23:30 and the speed of 1 game minute per minute (1/60 per second)
    const float base = 23 * 60 + 30;
    CHECK(std::fabs(sky::clockHour(base, 0, 1.0f / 60) - 23.5f) < 1e-3f, "at the packet");
    CHECK(std::fabs(sky::clockHour(base, 1800, 1.0f / 60) - 0.0f) < 1e-3f, "30 minutes later: midnight (%.3f)", sky::clockHour(base, 1800, 1.0f / 60));
    CHECK(std::fabs(sky::clockHour(base, 7200, 1.0f / 60) - 1.5f) < 1e-3f, "two hours later: 1:30");
    CHECK(std::fabs(sky::clockHour(base, 86400.0 * 3, 1.0f / 60) - 23.5f) < 1e-2f, "three days later: the same time");
    CHECK(std::fabs(sky::clockHour(0, 60, 0.0f) - 1.0f / 60.0f) < 1e-4f, "a nonsense speed falls back to 1/60");
    // 6.61: the sun and the moon
    {
        const sky::Body noon = sky::sun(12.0f), rise = sky::sun(6.0f), set = sky::sun(18.0f), night = sky::sun(0.0f);
        CHECK(noon.dir[2] > 0.9f && noon.strength == 1.0f, "the sun is high at noon (z %.2f)", noon.dir[2]);
        CHECK(rise.dir[1] < -0.95f && std::fabs(rise.dir[2]) < 0.02f && rise.strength < 0.5f, "sunrise in the east (y %.2f, z %.2f, s %.2f)", rise.dir[1], rise.dir[2], rise.strength);
        CHECK(set.dir[1] > 0.95f && std::fabs(set.dir[2]) < 0.02f, "sunset in the west");
        CHECK(night.dir[2] < -0.5f && night.strength == 0.0f, "the sun is under the ground at midnight");
        CHECK(noon.dir[0] < 0.0f, "tilted to the south");
        const sky::Body m0 = sky::moon(0.0f), m12 = sky::moon(12.0f), m6 = sky::moon(6.0f);
        CHECK(m0.dir[2] > 0.9f && m0.strength > 0.99f, "the moon is high at midnight");
        CHECK(m12.strength == 0.0f && m12.dir[2] < -0.5f, "no moon at noon");
        CHECK(m6.strength < 0.2f, "the moon is on the horizon at dawn (%.2f)", m6.strength);
        const sky::Body m5 = sky::moon(5.8f);   // low, the light starting: fainter
        CHECK(m5.strength > 0.0f && m5.strength < 0.8f, "the moon dims in the early light (%.2f)", m5.strength);
        for (float h = 0; h < 24.0f; h += 0.5f) {
            const sky::Body b = sky::sun(h);
            const float l = b.dir[0] * b.dir[0] + b.dir[1] * b.dir[1] + b.dir[2] * b.dir[2];
            CHECK(std::fabs(l - 1.0f) < 1e-4f && b.strength >= 0.0f && b.strength <= 1.0f, "unit direction at %.1f", h);
        }
    }
    // Noon (Lighting): the shown hour is midday whatever the clock says, so the
    // sky, fog, sun, moon and night glow all hold at noon, not just the light
    {
        CHECK(sky::displayHour(true, 0.0f) == 0.0f && sky::displayHour(true, 23.5f) == 23.5f, "day/night: the clock's hour");
        for (float h : {0.0f, 5.0f, 18.5f, 23.9f})
            CHECK(sky::displayHour(false, h) == 12.0f, "noon at %.1f", h);
        const float shown = sky::displayHour(false, 0.0f);   // midnight on the clock
        CHECK(sky::sun(shown).strength == 1.0f && sky::moon(shown).strength == 0.0f, "noon: sun up, no moon");
        CHECK(sky::nightGlow(shown) == 0.0f, "noon: no night glow");
        sky::Colors noonC, midC;
        CHECK(t.colors(0, 0, 0, shown, &noonC) && t.colors(0, 0, 0, 12.0f, &midC) &&
              near3(noonC.top, midC.top.r, midC.top.g, midC.top.b, 0.01f) &&
              near3(noonC.fog, midC.fog.r, midC.fog.g, midC.fog.b, 0.01f), "noon: sky and fog are midday's");
    }
    // 6.62: the spirit world's grade
    {
        const sky::Rgb blue{70, 120, 200};
        const sky::Rgb alive = sky::ghostGrade(blue, 0.0f), ghost = sky::ghostGrade(blue, 1.0f), half = sky::ghostGrade(blue, 0.5f);
        CHECK(near3(alive, 70, 120, 200, 0.01f), "alive: unchanged");
        const float satAlive = 200.0f - 70.0f, satGhost = ghost.b - ghost.r, satHalf = half.b - half.r;
        CHECK(satGhost < satAlive * 0.25f && satGhost > 0.0f, "a ghost's sky is nearly grey but still cold (%.1f of %.1f)", satGhost, satAlive);
        CHECK(satHalf < satAlive && satHalf > satGhost, "half way: in between");
        CHECK(ghost.r + ghost.g + ghost.b < blue.r + blue.g + blue.b + 40.0f, "not brighter than the living sky");
        const sky::Rgb white = sky::ghostGrade({255, 255, 255}, 1.0f);
        CHECK(white.r <= 255.0f && white.b <= 255.0f && white.b >= white.r, "clamped, cold");
        CHECK(near3(sky::ghostGrade(blue, -3.0f), 70, 120, 200, 0.01f) && near3(sky::ghostGrade(blue, 9.0f), ghost.r, ghost.g, ghost.b, 0.01f), "amount clamped");
    }
    // #329: the liquids' share of their noon colour over the day
    {
        CHECK(sky::liquidLightShare(300, 300) == 1.0f, "noon: the baked colour as it is");
        CHECK(sky::liquidLightShare(600, 300) == 1.0f, "brighter than noon: never above the baked colour");
        const float dusk = sky::liquidLightShare(75, 300);   // a quarter of noon's light sum at sunset
        CHECK(dusk > 0.45f && dusk < 0.55f, "dusk: about half kept, not a quarter (%.2f)", dusk);
        CHECK(sky::liquidLightShare(15, 300) == 0.35f, "night: the floor, dark but still blue");
        CHECK(sky::liquidLightShare(0, 300) == 0.35f, "no light at all: the floor");
        CHECK(sky::liquidLightShare(50, 0) == 1.0f && sky::liquidLightShare(50, 8) == 1.0f, "no noon reference: unchanged");
        float prev = 0;
        for (float now = 0; now <= 300; now += 10) {
            const float s = sky::liquidLightShare(now, 300);
            CHECK(s >= prev && s >= 0.35f && s <= 1.0f, "monotone within the floor and noon at %.0f", now);
            prev = s;
        }
    }
    {   // the outdoor light: channel 0 is the sun, 1 the ambient light (a real zone's noon: a warm sun, violet shade)
        const std::string path = std::string(argv[1]) + ".light";
        std::FILE* f = std::fopen(path.c_str(), "w");
        CHECK(f, "write %s", path.c_str());
        if (f) {
            std::fputs("L\t0\t0\t0\t0\t0\t1\t0\t0\n", f);
            for (int ch : {2, 3, 4, 5, 7}) std::fprintf(f, "C\t1\t%d\t1\t0:808080\n", ch);
            std::fputs("C\t1\t0\t1\t0:ffcc94\nC\t1\t1\t1\t0:8c6f8e\n", f);
            std::fclose(f);
            sky::SkyTable l;
            sky::Rgb am, di;
            CHECK(l.open(path.c_str()) && l.setMap(0) && l.colors(0, 0, 0, 12.0f, &c) && c.haveLight, "the light's curves");
            CHECK(near3(c.diffuse, 255, 204, 148) && near3(c.ambient, 140, 111, 142), "sun %.0f %.0f %.0f ambient %.0f %.0f %.0f",
                  c.diffuse.r, c.diffuse.g, c.diffuse.b, c.ambient.r, c.ambient.g, c.ambient.b);
            CHECK(l.noonReference(&am, &di) && near3(di, 255, 204, 148) && near3(am, 140, 111, 142), "noon's reference the same way round");
            std::remove(path.c_str());
        }
    }
    if (argc > 2) {   // the water's own colours and opacities (--update-water's file)
        std::vector<uint8_t> blob;
        std::vector<W3dEntry> entries;
        W3dPackInfo pi;
        char err[160];
        CHECK(readPackIndex(argv[2], entries, &pi, err, sizeof err) && pi.kind == W3D_PACK_UPDATE && pi.part == W3D_UPDATE_WATER &&
              pi.dataRevision == W3D_UPDATE_WATER_TO_REVISION, "the update file");
        for (const W3dEntry& e : entries)
            if (e.type == W3D_ENTRY_WATER_LIGHT)
                if (std::FILE* f = std::fopen(argv[2], "rb")) {
                    blob.resize(e.size);
                    CHECK(!std::fseek(f, (long)e.offset, SEEK_SET) && std::fread(blob.data(), 1, blob.size(), f) == blob.size(), "read");
                    std::fclose(f);
                }
        sky::SkyTable w;
        CHECK(w.open(argv[1]) && w.setMap(0) && w.colors(0, 0, 0, 12.0f, &c) && !c.haveWater && !c.haveWaterAlpha, "without the entry: none");
        CHECK(w.setWater(blob.data(), (uint32_t)blob.size()), "the entry");
        CHECK(w.colors(0, 0, 0, 12.0f, &c) && c.haveWater && c.haveWaterAlpha && near3(c.water[0], 80, 100, 120) && near3(c.water[1], 40, 50, 60) &&
              near3(c.water[2], 10, 20, 30) && near3(c.water[3], 0, 10, 20), "noon: lake shallow, deep, sea shallow, deep");
        CHECK(std::fabs(c.waterAlpha[0] - 0.25f) < 0.01f && std::fabs(c.waterAlpha[1] - 0.75f) < 0.01f && std::fabs(c.waterAlpha[2] - 0.5f) < 0.01f &&
              std::fabs(c.waterAlpha[3] - 1.0f) < 0.01f, "the opacities");
        CHECK(w.colors(0, 0, 0, 6.0f, &c) && near3(c.water[0], 40, 50, 60) && near3(c.water[1], 40, 50, 60), "6:00: half way there");
        CHECK(w.colors(-8800, -100, 40, 12.0f, &c) && near3(c.water[0], 180, 100, 120) && std::fabs(c.waterAlpha[0] - 0.75f) < 0.01f, "in the zone");
        CHECK(w.colors(-8800, 100, 40, 12.0f, &c) && near3(c.water[0], 130, 100, 120) && std::fabs(c.waterAlpha[0] - 0.5f) < 0.01f, "half way out: half of each");
        CHECK(w.setMap(1) && w.setWater(blob.data(), (uint32_t)blob.size()) && w.colors(0, 0, 0, 12.0f, &c) && !c.haveWater, "a map whose light has no water colours");
        for (size_t n = 0; n < blob.size(); n += 7) CHECK(!w.setWater(blob.data(), (uint32_t)n), "cut short at %zu", n);
    }
    std::printf("SKY: %d checks, %d failed\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
