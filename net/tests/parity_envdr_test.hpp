// WoWVita: parity envdr (ONLY_ENVDR=1): the Naxxramas slime aura, the head-under-liquid breath test and the
// positive / passive diminishing-returns rules. Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>
#define ENVDR_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int parity_envdr_tests(const WorldData& data) {
    std::string err;
    {   // Naxxramas slime: LiquidTypeEntry 21 -> spell 28801 while in or under the surface; plain slime is harmless
        printf("\n== envdr: Naxxramas slime (spell 28801) and the breath head test ==\n");
        removeSave("/tmp/w3d_offline_spells/envdr_slime.w3d");
        ENVDR_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Slimed"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/envdr_slime.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        CHECK(w.collisionHeightOf(*p) == 2.0f, "the collision height falls back to 2.0 (the model table is not in the pack)");
        float level = 0; uint8_t flags = 0; bool on = false;
        w.liquidInfo = [&](float, float, float, float* lv, uint8_t* fl) { if (!on) return false; *lv = level; *fl = flags; return true; };
        const bool haveSlime = data.spellInfo(28801) != nullptr;
        if (!haveSlime) printf("  (this pack has no spell 28801: run tools/offline_data/add_spells.py --ids 28801; aura checks skipped)\n");
        // plain slime (any map but Naxxramas): no aura, no damage
        p->hp = (int32_t)p->maxHp;
        on = true; flags = 3; level = p->z + 1.0f;
        h.run(3500);
        CHECK(!w.engineHasAuraForTest(*p, 28801), "slime outside map 533 casts nothing");
        CHECK(p->hp == (int32_t)p->maxHp, "plain slime does no environmental damage (Player::EnvironmentalDamage is magma only)");
        if (haveSlime) {
            h.session.setMapForTest(533);
            h.run(1500);
            CHECK(w.engineHasAuraForTest(*p, 28801), "standing in Naxxramas slime applies Slime (28801)");
            level = p->z + 0.05f;   // walking on the surface is not in the water
            h.run(1500);
            CHECK(!w.engineHasAuraForTest(*p, 28801), "level within 0.1 above the feet: the aura leaves");
            level = p->z + 1.0f; h.run(1500);
            CHECK(w.engineHasAuraForTest(*p, 28801), "back in the slime: Slime is applied again");
            on = false; h.run(1500);
            CHECK(!w.engineHasAuraForTest(*p, 28801), "leaving the slime removes Slime");
            h.session.setMapForTest(0);
        }
        // breath: the head is under when level > z + collision height (2.0)
        h.session.setMapForTest(0);
        on = true; flags = 0; level = p->z + 1.9f; h.run(1500);
        CHECK(!h.gs.mirror[kMirrorBreath].active, "water 1.9 yd over the feet: head clear, no breath bar");
        level = p->z + 2.1f; h.run(1500);
        CHECK(h.gs.mirror[kMirrorBreath].active, "water 2.1 yd over the feet: head under, breath bar runs");
        on = false; w.liquidInfo = nullptr;
    }
    {   // diminishing returns: no positive / passive exemption, friendly casters never cut, duration -1 never immune
        printf("\n== envdr: diminishing returns on positive / passive auras ==\n");
        removeSave("/tmp/w3d_offline_spells/envdr_dr.w3d");
        ENVDR_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Diminisher"; ci.race = 1; ci.cls = 2;
        if (!h.start(data, "/tmp/w3d_offline_spells/envdr_dr.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        const SpellInfo* hoj = data.spellInfo(853);
        CHECK(m && hoj, "a kobold and Hammer of Justice");
        if (m && hoj) {
            m->faction = 14; m->hp = m->maxHp = 100000;
            auto apply = [&](Entity& caster, Entity& target, const SpellInfo& si) {
                for (int k = 0; k < 3; ++k)
                    if (si.effect[k] == 6) w.addEngineAura(caster, target, si, k, w.effectValue(caster, si, k, 0), h.now);
            };
            auto durOf = [&](Entity& t, uint32_t id) -> uint32_t {
                const UnitSpellState& st = w.spellState(t);
                for (int i = 0; i < st.auraCount; ++i) if (st.auras[i].spell == id) return st.auras[i].durationMs;
                return 0;
            };
            // a passive-flagged copy of the stun: upstream picks the group by mechanic alone
            SpellInfo pas = *hoj; pas.id = 990853; pas.attributes |= 0x40u;
            apply(*p, *m, pas);
            const uint32_t base = durOf(*m, 990853);
            w.clearAurasForTest(*m);
            apply(*p, *m, pas);
            CHECK(base > 0 && durOf(*m, 990853) == base / 2, "a passive-flagged stun still diminishes (%u then %u ms)", base, durOf(*m, 990853));
            w.clearAurasForTest(*m);
            // a duration -1 stun is never cut and never immune, however many times it lands
            SpellInfo inf = *hoj; inf.id = 990854; inf.durationIndex = 0;
            for (int i = 0; i < 6; ++i) { apply(*p, *m, inf); }
            bool landed = false;
            { const UnitSpellState& st = w.spellState(*m); for (int i = 0; i < st.auraCount; ++i) landed = landed || st.auras[i].spell == 990854; }
            CHECK(landed, "an infinite-duration stun lands even at the immune level");
            w.clearAurasForTest(*m);
            // a friendly caster is never cut (a self-cast stun of the group counts but lasts in full)
            h.run(16000);
            apply(*p, *p, *hoj);
            const uint32_t self1 = durOf(*p, 853);
            w.clearAurasForTest(*p);
            apply(*p, *p, *hoj);
            CHECK(self1 > 0 && durOf(*p, 853) == self1, "a friendly caster's own stun is not cut (%u ms twice)", self1);
            w.clearAurasForTest(*p);
            // 15 s after the group empties, the level is back
            h.run(16000);
            apply(*p, *m, *hoj);
            const uint32_t again = durOf(*m, 853);
            CHECK(again == base, "the level resets 15 s after the group empties (%u of %u)", again, base);
            w.clearAurasForTest(*m);
        }
    }
    return 0;
}
