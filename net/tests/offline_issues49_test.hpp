// WoWVita: regressions for issues #49 (Deadmines doors), #51 (pet taunts) (ONLY_ISSUES49=1). Included by
// offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>

static int issues49Tests(const WorldData& data) {
    std::string err;
    {
        printf("\n== issue 49: the Deadmines doors ==\n");
        removeSave("/tmp/w3d_offline_spells/i49.w3d");
        auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
        CharCreateInfo ci; ci.name = "Delver"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/i49.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        auto safe = [&](uint32_t ms) {
            for (uint32_t t = 0; t < ms; t += 250) {
                if (p->maxHp < 5000000) p->maxHp = 5000000;
                p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
                h.run(250);
            }
        };
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == 36) { Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        CHECK(h.session.currentMapForTest() == 36, "into the Deadmines");
        auto goTo = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); safe(1200); };
        auto find = [&](uint32_t e) -> Entity* {
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
            return nullptr;
        };
        auto goNear = [&](uint32_t e, float x, float y) -> Entity* { for (int i = 0; i < kMaxGameObjects; ++i) { Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); if (g && g->used && g->entry == e && std::hypot(g->x - x, g->y - y) < 3.0f) return g; } return nullptr; };
        auto fight = [&](Entity* x) {   // (melee it down the ordinary way)
            if (!x) return;
            h.gs.setTarget(x->guid, h.now);
            for (int i = 0; i < 20 && x->used && x->alive(); ++i) { w.applyDamage(*p, *x, std::max<int32_t>(1, (int32_t)x->maxHp / 8), 0, 0, h.now); safe(500); }
            printf("  fought %u: %s (inst data %u %u %u)\n", x->entry, x->alive() ? "alive" : "dead", w.instData(0), w.instData(1), w.instData(2));
        };
        auto clientState = [&](Entity* g) -> int { const WorldObject* o = g ? h.gs.objects.find(g->guid) : nullptr; return o ? (int)o->goState() : -1; };
        auto doorCheck = [&](uint32_t e, float x, float y, float z, const char* what) {
            goTo(x + 3, y, z); safe(500);
            Entity* d = goNear(e, x, y);
            CHECK(d && d->goState == 0, "%s: the door opens (server state %d)", what, d ? d->goState : -1);
            CHECK(clientState(d) == 0, "%s: and the client sees it open (%d)", what, clientState(d));
        };
        goTo(-191.7f + 3, -453.2f, 54.6f);
        fight(find(644)); safe(500);
        doorCheck(13965, -191.4f, -457.4f, 54.4f, "Rhahk'zor dead");
        goTo(-309.3f + 3, -508.9f, 57.3f);
        Entity* shredder = find(642);
        CHECK(shredder, "Sneed's Shredder");
        fight(shredder); safe(1500);
        Entity* sneed = find(643);
        CHECK(sneed, "the Shredder down: Sneed jumps out (Eject Sneed, cast by the dead Shredder)");
        if (sneed) {   // a long fight: he is not timed out while he lives
            w.applyDamage(*p, *sneed, 1, 0, 0, h.now);
            safe(65000);
            CHECK(sneed->used && sneed->entry == 643 && sneed->alive(), "Sneed is still there a minute into the fight");
        }
        fight(sneed); safe(500);
        doorCheck(16400, -290.3f, -537.0f, 49.4f, "Sneed dead");
        goTo(-177.4f + 3, -574.5f, 19.3f);
        fight(find(1763)); safe(500);
        doorCheck(16399, -168.5f, -579.9f, 19.3f, "Gilnid dead");
        // issue #70: the doors open and close by hand too (GO_FLAG_NODESPAWN / LOCKED do not stop it; vMaNGOS checks NO_INTERACT alone)
        struct Door { uint32_t e; float x, y, z; };
        for (const Door& dd : {Door{13965, -191.4f, -457.4f, 54.4f}, Door{16400, -290.3f, -537.0f, 49.4f}, Door{16399, -168.5f, -579.9f, 19.3f}}) {
            goTo(dd.x + 3, dd.y, dd.z); safe(500);
            Entity* d = goNear(dd.e, dd.x, dd.y);
            const GoTemplate* gt = data.gameObject(dd.e);
            printf("  door %u: flags 0x%x lock %u\n", dd.e, gt ? gt->flags : 0, gt ? gt->data[1] : 0);
            const WorldObject* o = d ? h.gs.objects.find(d->guid) : nullptr;
            const char* v = o ? h.gs.objectAction(*o).verb : nullptr;
            CHECK(v && !strcmp(v, "Close"), "issue 70: door %u open: the client offers Close (%s)", dd.e, v ? v : "nothing");
            if (!d) continue;
            h.gs.useGameObject(d->guid, h.now); safe(800);
            CHECK(d->goState == 1 && clientState(d) == 1, "issue 70: door %u closed by hand (server %d, client %d)", dd.e, d->goState, clientState(d));
            v = o ? h.gs.objectAction(*o).verb : nullptr;
            CHECK(v && !strcmp(v, "Open"), "issue 70: door %u closed: the client offers Open (%s)", dd.e, v ? v : "nothing");
            h.gs.useGameObject(d->guid, h.now); safe(800);
            CHECK(d->goState == 0 && clientState(d) == 0, "issue 70: door %u opened by hand (server %d, client %d)", dd.e, d->goState, clientState(d));
        }
    }
    {
        printf("\n== issue 51: a hunter pet's Growl pulls the mob off the hunter ==\n");
        removeSave("/tmp/w3d_offline_spells/i51.w3d");
        auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
        CharCreateInfo ci; ci.name = "Growler"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/i51.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 10; w.recalcStats(*p);
        w.learnSpell(1515, false);
        Entity* beast = nullptr;
        for (int i = 0; i < kMaxEntities && !beast; ++i) {
            Entity* e = w.byIndex(i);
            const CreatureExtra* x = e && e->used ? data.extraOf(e->entry) : nullptr;
            if (e && e->used && e->objType == 3 && e->alive() && x && x->family && e->level <= 10 && !e->rank) beast = e;
        }
        CHECK(beast, "a tameable beast");
        if (!beast) return 1;
        beast->x = p->x + 8; beast->y = p->y; beast->z = p->z; beast->moving = false; beast->victim = 0; beast->dmgMin = beast->dmgMax = 1;
        p->power = (int32_t)p->maxPower;
        w.castSpell(*p, 1515, beast->guid, nullptr, h.now, false, 0);
        for (int i = 0; i < 100; ++i) { beast->x = p->x + 8; beast->y = p->y; p->hp = (int32_t)p->maxHp; h.run(250); }
        Entity* pet = w.petOf(*p);
        CHECK(pet, "the pet");
        if (!pet) return 1;
        pet->petAutocast = 0;   // (the bar's cast first)
        for (int i = 0; i < 20 && pet->power < 100; ++i) h.run(1000);
        Entity* m = nullptr;
        for (int i = 0; i < kMaxEntities && !m; ++i) {
            Entity* e = w.byIndex(i);
            const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr;
            if (t && t->xp && e->alive() && !e->petOwner && w.canAttack(*p, *e) && !t->rank && e != pet) m = e;
        }
        CHECK(m, "a mob");
        if (!m) return 1;
        m->x = p->x + 3; m->y = p->y; m->z = p->z; m->moving = false; m->level = pet->level; m->hp = m->maxHp = 100000; m->dmgMin = m->dmgMax = 1;
        pet->x = p->x + 2; pet->y = p->y + 1; pet->z = p->z;
        w.addThreatForTest(*m, p->guid, 120); m->victim = p->guid; m->target = p->guid;
        h.run(500);
        uint32_t growl = 0;
        for (uint32_t sp : pet->petSpells) if (const SpellInfo* si = sp ? data.spellInfo(sp) : nullptr) if (si->name == "Growl") growl = sp;
        CHECK(growl, "it knows Growl (%u)", growl);
        CHECK(pet->powerType == 2 && pet->maxPower == 100 && pet->power == 100, "the pet has full focus (%d / %u, type %u)", pet->power, pet->maxPower, pet->powerType);
        h.gs.setTarget(m->guid, h.now);
        // Growl is a magic-class spell: at equal level it lands 96% of the time (MagicSpellHitResult),
        // so a single cast can be resisted depending on the pack's spawn/RNG stream. Retry until one
        // lands (waiting out the 5 s category cooldown, focus refilled) and measure that cast.
        int32_t petThreat0 = w.threatOf(*m, pet->guid);
        bool castOk = false, sawCost = false;
        int failures0 = h.failures;
        for (int attempt = 0; attempt < 8; ++attempt) {
            pet->power = 100;
            petThreat0 = w.threatOf(*m, pet->guid);
            failures0 = h.failures;
            castOk = h.gs.petCastSpell(growl, h.now);
            h.run(300);
            sawCost = sawCost || pet->power == 85;
            if (w.threatOf(*m, pet->guid) >= petThreat0 + 50) break;
            printf("  (Growl resisted, threat %d -> %d; retrying)\n", petThreat0, w.threatOf(*m, pet->guid));
            for (int i = 0; i < 11; ++i) { p->hp = (int32_t)p->maxHp; pet->hp = (int32_t)pet->maxHp; h.run(500); }
        }
        CHECK(castOk, "the bar casts Growl");
        CHECK(h.failures == failures0, "no cast failure");
        CHECK(w.threatOf(*m, pet->guid) >= petThreat0 + 50, "Growl rank 1 adds its 50 threat (%d -> %d)", petThreat0, w.threatOf(*m, pet->guid));
        CHECK(sawCost, "and costs 15 focus (%d)", pet->power);
        h.run(4100);
        CHECK(pet->power > 85, "focus comes back: Pet::RegenerateFocus, 25 a 4 s (%d)", pet->power);
        // autocast: it growls by itself while the mob is on the hunter, until the mob turns on it
        pet->petAutocast = 0xF;
        for (int i = 0; i < 40 && m->victim != pet->guid; ++i) { p->hp = (int32_t)p->maxHp; pet->hp = (int32_t)pet->maxHp; h.run(500); }
        CHECK(m->victim == pet->guid, "autocast Growl takes the mob off the hunter (threat hunter %d pet %d)", w.threatOf(*m, p->guid), w.threatOf(*m, pet->guid));
    }
    {
        printf("\n== issue 51: a Voidwalker's Torment ==\n");
        removeSave("/tmp/w3d_offline_spells/i51b.w3d");
        auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
        CharCreateInfo ci; ci.name = "Tormentor"; ci.race = 1; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/i51b.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 10; w.recalcStats(*p);
        w.learnSpell(697, false);
        p->power = (int32_t)p->maxPower;
        w.castSpell(*p, 697, p->guid, nullptr, h.now, true, 0);   // (triggered: no Soul Shard needed)
        for (int i = 0; i < 48; ++i) { p->hp = (int32_t)p->maxHp; h.run(250); }
        Entity* vw = w.petOf(*p);
        CHECK(vw && vw->entry == 1860, "Summon Voidwalker");
        if (!vw) return 1;
        uint32_t torment = 0;
        for (uint32_t sp : vw->petSpells) if (const SpellInfo* si = sp ? data.spellInfo(sp) : nullptr) if (si->name == "Torment") torment = sp;
        CHECK(torment, "it knows Torment (%u)", torment);
        Entity* m = nullptr;
        for (int i = 0; i < kMaxEntities && !m; ++i) {
            Entity* e = w.byIndex(i);
            const CreatureTemplate* t = e && e->used && e->objType == 3 ? data.creature(e->entry) : nullptr;
            if (t && t->xp && e->alive() && !e->petOwner && w.canAttack(*p, *e) && !t->rank) m = e;
        }
        if (!m || !torment) return 1;
        m->x = p->x + 3; m->y = p->y; m->z = p->z; m->moving = false; m->level = vw->level; m->hp = m->maxHp = 100000; m->dmgMin = m->dmgMax = 1;
        vw->x = p->x + 2; vw->y = p->y + 1; vw->z = p->z;
        w.addThreatForTest(*m, p->guid, 30); m->victim = p->guid; m->target = p->guid;
        vw->power = (int32_t)vw->maxPower;
        const int32_t t0 = w.threatOf(*m, vw->guid);
        const uint8_t r = w.castSpell(*vw, torment, m->guid, nullptr, h.now, false, 0);
        h.run(300);
        CHECK(r == 0 && w.threatOf(*m, vw->guid) >= t0 + 45, "Torment (cast %u) adds its threat (%d -> %d)", r, t0, w.threatOf(*m, vw->guid));
        h.run(1000);
        CHECK(m->victim == vw->guid, "and the mob turns on the Voidwalker");
    }
    {
        printf("\n== issue 382: no casting of our own while only auto-attacking ==\n");
        removeSave("/tmp/w3d_offline_spells/i382.w3d");
        auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
        CharCreateInfo ci; ci.name = "Swinger"; ci.race = 2; ci.cls = 1;   // an orc warrior: dodges, parries and blocks
        if (!h.start(data, "/tmp/w3d_offline_spells/i382.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(3000);
        w.testUnkillable_ = true;
        Entity* m = nullptr; float bd = 1e9f;
        for (int i = 0; i < kMaxEntities; ++i) {
            Entity* e = w.byIndex(i);
            if (!e || !e->used || e->objType != 3 || !e->alive() || !w.canAttack(*p, *e)) continue;
            const float d = std::hypot(e->x - p->x, e->y - p->y);
            if (d < bd) { bd = d; m = e; }
        }
        CHECK(m, "something to fight");
        if (!m) return 1;
        goTo(h, m);
        m->hp = m->maxHp = 1000000;
        auto goMs = [&] { const WorldObject* o = h.gs.objects.find(p->guid); return o ? o->castGoMs : 0u; };
        const uint32_t casts0 = h.gs.spellCount, go0 = goMs();
        h.gs.setTarget(m->guid, h.now);
        h.gs.castSpell(kSpellAttack, h.now);
        bool gcd = false, defended = false;
        // (at least the 30 s, then on until a dodge, parry or block actually lands: those are
        // chance rolls, and 30 s of them can all miss the table through no fault of the code)
        for (int i = 0; i < 3000 && (i < 300 || !defended); ++i) { h.run(100); gcd |= h.gs.gcdLeftMs(h.now) != 0; defended |= h.now < w.spellState(*p).reactiveEnd[1]; }
        CHECK(m->hp < 1000000 && defended, "30 s of swings, with a dodge, parry or block among them");
        CHECK(h.gs.spellCount == casts0 && goMs() == go0 && !gcd, "no spell, no casting gesture, no global cooldown (%u casts)", h.gs.spellCount - casts0);
        // a proc with a visual (Flametongue Attack) shows its effect, but is still no cast of ours
        const SpellInfo* ft = data.spellInfo(10444);
        CHECK(ft && ft->visual, "Flametongue Attack has a visual");
        w.castSpell(*p, 10444, m->guid, nullptr, h.now, true, 0); h.run(100);
        CHECK(h.gs.spellCount == casts0 + 1 && goMs() == go0 && !h.gs.gcdLeftMs(h.now), "a visible proc: told to the client, no gesture, no global cooldown");
        // and a real cast still does both
        w.learnSpell(6673, false); p->power = 1000;
        const uint8_t r = w.castSpell(*p, 6673, p->guid, nullptr, h.now, false, 0); h.run(100);
        CHECK(r == 0 && goMs() != go0 && h.gs.gcdLeftMs(h.now), "Battle Shout (cast %u) still has its gesture and global cooldown", r);
    }
    printf("\n%d failure(s)\n", fails);
    return fails ? 1 : 0;
}
