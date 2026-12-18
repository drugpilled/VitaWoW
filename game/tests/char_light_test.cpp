// Phase 5 core: which local lights reach a moving object, and the tint they give it (char_light.hpp).
#include <cstdio>
#include <vector>
#include "char_light.hpp"

static int bad = 0;
#define CHECK(c, what) do { if (!(c)) { std::printf("FAIL %s\n", what); ++bad; } } while (0)
static bool near(float a, float b, float e = 1e-4f) { return fabsf(a - b) <= e; }

int main() {
    const float o[3] = {0, 0, 0};
    CharLightConfig cfg;
    CHECK(near(charLightFalloff(0, 2, 10), 1) && near(charLightFalloff(2, 2, 10), 1) && near(charLightFalloff(6, 2, 10), 0.5f) &&
          near(charLightFalloff(10, 2, 10), 0) && near(charLightFalloff(50, 2, 10), 0), "falloff curve");
    CHECK(near(charLightFalloff(1, 3, 3), 1) && near(charLightFalloff(4, 3, 3), 0) && near(charLightFalloff(1, 0, 0), 0), "degenerate ranges");
    CharLightResult none = charLightEvaluate(o, nullptr, 0, cfg);
    CHECK(none.used == 0 && near(none.strength, 0) && near(none.tint[0], 1), "no candidates: untouched");

    CharLightCandidate warm{{1, 0, 0}, {1.0f, 0.5f, 0.2f}, 1.0f, 2, 10};
    CharLightResult r = charLightEvaluate(o, &warm, 1, cfg);
    CHECK(r.used == 1 && near(r.strength, 1) && near(r.tint[0], 1) && near(r.tint[1], 0.5f) && near(r.tint[2], 0.2f), "a lamp beside the object tints it fully, brightest channel kept");
    warm.pos[0] = 6;   // halfway through the falloff
    r = charLightEvaluate(o, &warm, 1, cfg);
    CHECK(near(r.strength, 0.5f) && near(r.tint[0], 1) && near(r.tint[1], 0.75f), "half strength halfway: tint is halfway to white");
    warm.pos[0] = 12;
    CHECK(charLightEvaluate(o, &warm, 1, cfg).used == 0, "outside its attenuation: ignored");
    warm.pos[0] = 1; warm.attEnd = 200;
    cfg.maxReach = 0.5f;
    CHECK(charLightEvaluate(o, &warm, 1, cfg).used == 0, "past maxReach: ignored whatever its own range");
    cfg.maxReach = 40;

    std::vector<CharLightCandidate> many;
    for (int i = 0; i < 7; ++i) many.push_back({{float(i + 1), 0, 0}, {1, 1, 1}, 1.0f, 0, 20});
    cfg.maxLights = 3;
    r = charLightEvaluate(o, many.data(), many.size(), cfg);
    CHECK(r.used == 3, "only maxLights are used");
    CharLightCandidate far{{15, 0, 0}, {0, 0, 1}, 1.0f, 0, 20}, close{{1, 0, 0}, {1, 0, 0}, 1.0f, 0, 20};
    CharLightCandidate two[2] = {far, close};
    cfg.maxLights = 1;
    r = charLightEvaluate(o, two, 2, cfg);
    CHECK(r.used == 1 && near(r.tint[1], 1.0f - r.strength) && r.tint[0] > r.tint[2], "the nearer light wins the single slot (red, not blue)");
    CharLightCandidate rev[2] = {close, far};
    CharLightResult r2 = charLightEvaluate(o, rev, 2, cfg);
    CHECK(near(r.tint[0], r2.tint[0]) && near(r.tint[2], r2.tint[2]), "the order of the candidates does not matter");

    cfg.maxLights = 4; cfg.strengthCap = 0.5f;
    warm.pos[0] = 1; warm.attEnd = 10;
    CHECK(near(charLightEvaluate(o, &warm, 1, cfg).strength, 0.5f), "strengthCap limits the tint");
    CharLightCandidate dim = warm; dim.intensity = 0.25f; cfg.strengthCap = 1;
    CHECK(near(charLightEvaluate(o, &dim, 1, cfg).strength, 0.25f), "intensity scales the influence");

    float shown[3] = {1, 1, 1}; const float target[3] = {0.5f, 1, 0.9f};
    charLightSmooth(shown, target, 0.1f);
    CHECK(near(shown[0], 0.9f) && near(shown[1], 1) && near(shown[2], 0.9f), "smoothing moves by at most the step");
    for (int i = 0; i < 10; ++i) charLightSmooth(shown, target, 0.1f);
    CHECK(near(shown[0], 0.5f) && near(shown[2], 0.9f), "smoothing arrives and stops");

    std::printf("CHAR LIGHT: %s\n", bad ? "FAIL" : "PASS");
    return bad ? 1 : 0;
}
