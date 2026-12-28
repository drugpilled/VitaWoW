// WoWVita: quest spots the original never shows (a server-only spell focus), ONLY_HIDDENFOCUS=1. The Undercity's "Mana Rift
// Disturbance" was drawn as its placeholder, a red jewel with a white star. Included by offline_spells_test.cpp after its helpers.
#pragma once
#include <memory>

static int hiddenFocusTests(const WorldData& data) {
    std::string err;
    const char* save = "/tmp/w3d_offline_spells/hiddenfocus.w3d";
    printf("\n== server-only spell focuses: there, but not shown ==\n");
    removeSave(save);
    auto hb = std::make_unique<Harness>(); Harness& h = *hb;
    CharCreateInfo ci; ci.name = "Gazer"; ci.race = 5; ci.cls = 8;
    if (!h.start(data, save, err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world();
    auto goTo = [&](float x, float y, float z) { Entity* p = w.player(); w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(x, y, z, 0, h.now); h.run(1500); };
    auto placed = [&](uint32_t entry) -> const Entity* {
        for (int i = 0; i < kMaxGameObjects; ++i) if (const Entity* g = w.gameObjectAt(i); g && g->entry == entry) return g;
        return nullptr;
    };
    auto spellWith = [&](uint32_t focus) -> const SpellInfo* {
        for (const SpellInfo& s : data.spellInfos) if (s.requiresSpellFocus == focus) return &s;
        return nullptr;
    };
    constexpr uint8_t kNeedsFocus = 94;   // SPELL_FAILED_REQUIRES_SPELL_FOCUS
    const SpellInfo* cantation = spellWith(183);
    CHECK(cantation, "a spell asks for the mana rift");
    auto cast = [&]() -> int { Entity* p = w.player(); return cantation ? w.castSpell(*p, cantation->id, p->guid, nullptr, h.now, false, 7247) : -1; };   // (cast from its item)

    goTo(1595.0f, 240.0f, -52.0f);
    CHECK(cast() == kNeedsFocus, "the trade quarter is too far from the rift for the spell");
    goTo(1406.0f, 365.0f, -66.0f);
    const Entity* rift = placed(103708);
    CHECK(rift && rift->hidden, "the mana rift is in the world, hidden");
    CHECK(rift && !h.gs.objects.find(rift->guid), "and the client never hears of it");
    const int r = cast();
    CHECK(r >= 0 && r != kNeedsFocus, "the spell still finds the rift (%d)", r);

    int shown = 0, wrong = 0;
    for (const auto& [guid, o] : h.gs.objects.all()) {
        if (o.type != ObjType::GameObject) continue;
        const GoTemplate* t = data.gameObject(o.entry());
        ++shown;
        wrong += t && t->neverSeen();
    }
    CHECK(shown > 0 && !wrong, "%d objects shown around it, %d of them should not be", shown, wrong);
    for (const GoSpawn& s : data.goSpawns)   // an ordinary focus stays in sight
        if (s.entry == 52175) { goTo(s.x + 3, s.y, s.z); break; }
    const Entity* forge = placed(52175);
    CHECK(forge && h.gs.objects.find(forge->guid), "a forge is still shown");
    return fails ? 1 : 0;
}
