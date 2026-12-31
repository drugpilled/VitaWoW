// sky.hpp — 6.60: the colours of the sky and the fog over the day, from sky.txt (w3dconv: Light.dbc + LightIntBand.dbc).
// Pure maths (no 3DS headers), shared with the PC test.
//
// What the original does (and WoWee after it): Light.dbc lists light volumes (a centre, an inner and an outer radius, a LightParams
// id); each LightParams id has colour curves over the day (LightIntBand: a few keys in half minutes of the day, linear between
// them, the last key wrapping to the first of the next day) for the sky's top, middle and two horizon bands and for the fog. The
// colours at a spot are those of the volumes around it, weighted by how deep inside each the spot is; the map's global volume (no
// radius) fills what the others leave. The time is the SERVER's: SMSG_LOGIN_SETTIMESPEED and the game time packets (net/game.hpp
// GameClock), not the console's clock.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace sky {

struct Rgb { float r = 0, g = 0, b = 0; };

// WoWVita: how cloudy a zone is on a fair day, 0..1 (vanilla zone ids): the haunted and misty ones are overcast, the deserts and
// jungles nearly clear. The weather (rain, snow) adds to it. Anything not listed is partly cloudy.
inline float climateCover(uint32_t zone) {
    switch (zone) {
        case 41: case 10: case 85: case 28: case 139: case 8: case 15: case 148: return 0.85f;   // Deadwind, Duskwood, Tirisfal, Plaguelands, Swamp of Sorrows, Dustwallow, Darkshore
        case 130: case 11: case 618: case 36: case 361: case 4: case 1497: case 46: case 51: return 0.65f;   // Silverpine, Wetlands, Winterspring, Alterac, Felwood, Blasted Lands, Undercity, Burning Steppes, Searing Gorge
        case 440: case 1377: case 14: case 3: case 400: case 490: return 0.10f;   // Tanaris, Silithus, Durotar, Badlands, Thousand Needles, Un'Goro
        case 17: case 33: case 405: case 16: case 357: case 215: return 0.20f;   // Barrens, Stranglethorn, Desolace, Azshara, Feralas, Mulgore
        case 12: case 40: return 0.45f;   // Elwynn Forest, Westfall: fair-weather cloud, plenty of it
        default: return 0.35f;
    }
}

struct Colors {
    Rgb top, mid, band1, band2, fog;   // 0..255
    // WoWVita: the light of the place and hour (LightIntBand 1 / 0; 0..255) and its fog (LightFloatBand 0 / 1); have* false: the
    // sky.txt is older or the place has none (the caller keeps what it had)
    Rgb ambient, diffuse;
    float fogEnd = 0, fogStart = 0;   // yards; fogStart = fogEnd * the band's multiplier
    bool haveLight = false, haveFog = false;
    // the water's own colours (0..255) and opacities (0..1) of the place and hour, by W3dWaterCurve; have* false: the data has none
    Rgb water[4];
    float waterAlpha[4] = {};
    bool haveWater = false, haveWaterAlpha = false;
};

// A colour curve over the day: n keys (half minutes 0..2879), linear between, wrapping.
struct Curve {
    uint8_t n = 0;
    uint16_t t[16] = {};
    uint8_t rgb[16][3] = {};
    bool sample(float halfMinutes, Rgb* out) const;
};
// WoWVita: a number over the day (LightFloatBand), the same way
struct FCurve {
    uint8_t n = 0;
    uint16_t t[16] = {};
    float v[16] = {};
    bool sample(float halfMinutes, float* out) const;
};

class SkyTable {
public:
    // Remembers the file; nothing is read until setMap.
    bool open(const char* path);
    bool opened() const { return !path_.empty(); }
    // Reads the light volumes of 'map' and the curves they use (two passes over the file; at a map change only).
    // false: no file / no volume on that map (colours() then says false and the caller keeps its default sky).
    bool setMap(uint32_t map);
    // The water's curves of the sets setMap found, from the pack's WLIT entry (w3d_water_light.h); after setMap. False: unusable.
    bool setWater(const uint8_t* blob, uint32_t size);
    uint32_t map() const { return map_; }
    // 6.61: the LightSkybox id (SKYB entry of the pool) of the place: the smallest volume the spot lies at least half inside, else the
    // map's global light; 0: that light has no sky model (or nothing is known)
    uint32_t skyboxAt(float x, float y, float z) const;
    size_t volumes() const { return vols_.size(); }
    // The colours at world (x, y, z) (server yards) at 'hour' (0..24, the server's clock). false: nothing known for the spot.
    // storm 0..1: towards the volumes' storm parameters (rain, snow, sand), where they have them
    bool colors(float x, float y, float z, float hour, Colors* out, float storm = 0.0f) const;
    // WoWVita: the map's global light at noon (the reference the day's light is measured against); false: none
    bool noonReference(Rgb* ambient, Rgb* diffuse) const;

private:
    struct Vol {
        float x, y, inner, outer; uint32_t params, storm = 0; float z = 0; bool ball = false;   // ball: the file has its height
        // how much of it there is at a point: all within the inner radius, evenly less to none at the outer one (as the original)
        float share(float px, float py, float pz) const;
    };
    struct Set { uint32_t params; Curve c[7]; FCurve f[2]; uint32_t skybox = 0; Curve water[4]; float waterAlpha[4] = {-1, -1, -1, -1}; };   // top, middle, band 1, band 2, fog, ambient, diffuse; fog end, fog multiplier
    const Set* find(uint32_t params) const;
    std::string path_;
    uint32_t map_ = 0xFFFFFFFFu;
    std::vector<Vol> vols_;
    std::vector<Set> sets_;
};

// The hour of day (0..24) of a game clock: 'baseMinutes' (minutes since midnight) at the packet, + elapsedSec * minutesPerSec.
float clockHour(float baseMinutes, double elapsedSec, float minutesPerSec);

// #329: how much of its noon colour a liquid keeps at this hour, from one channel of the hour's light
// (ambient + diffuse) against noon's. The original's liquid colours are their own LightIntBand curves and
// fall far less over the day than the light sum does; taking the sum's ratio straight crushed the baked
// noon colour (already multiplied by the liquid's dark texture) to a solid black plane at dusk. The root
// of the ratio, held above a floor, keeps the water blue at sunset and dark-but-visible at night.
inline float liquidLightShare(float now, float noon) {
    if (!(noon > 8.0f)) return 1.0f;
    const float ratio = now / noon;
    if (!(ratio > 0.0f)) return 0.35f;
    const float root = ratio >= 1.0f ? 1.0f : std::sqrt(ratio);
    return root < 0.35f ? 0.35f : root;
}

// 6.61: the sun and the moon. dir: unit vector from the viewer (world x = north, y = west, z = up); strength 0..1: 0 below the horizon, 1
// well above it (the moon is also dimmed by daylight). The sun rises in the east (6:00), is highest at noon, tilted a little to the
// south, and sets in the west (18:00); the moon is on the opposite side of the day.
struct Body { float dir[3]; float strength; };
// The hour the world is shown at: the clock's, or noon all day when the Lighting
// setting says Noon (sky, sun, moon, fog and water follow it, not just the light).
inline float displayHour(bool dayLight, float hour) { return dayLight ? hour : 12.0f; }
Body sun(float hour);
Body moon(float hour);
// How brightly the windows that glow at night (F_SIDN materials) do at this hour, 0..1: from dusk to dawn, an hour's change at each end.
float nightGlow(float hour);

// 6.62: the colour of the spirit world: 'amount' 0 (alive) .. 1 (a ghost): towards grey, a little darker and blue.
Rgb ghostGrade(const Rgb& c, float amount);

}  // namespace sky
