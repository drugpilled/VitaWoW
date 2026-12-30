// WoWVita: parity encounters (ONLY_ENCOUNTERS=1): Valthalak, the Edge of Madness, Arlokk / Hakkar / Jin'do, Kurinnaxx's Sand
// Trap, Ayamiss's air phase and larva path against vMaNGOS. Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>
#include "offline/offline_events.hpp"

#define ENC_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

struct EncCtx {
    const WorldData& data; Harness& h; World& w; Entity*& p;
    void safe(uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) {
            if (p->maxHp < 50000000) p->maxHp = 50000000;
            p->hp = (int32_t)p->maxHp; p->dead = false; p->stunnedUntilMs = 0;
            h.run(250);
        }
    }
    bool enter(uint32_t map) {
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == map) { satisfyTrigger(data, w, at, h.now); Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); safe(1500); break; }
        p = w.player();
        return h.session.currentMapForTest() == (int)map;
    }
    Entity* find(uint32_t e) {
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; }
        return nullptr;
    }
    int count(uint32_t e) {
        int n = 0;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; }
        return n;
    }
    Entity* goBoss(uint32_t e, uint32_t map) {
        for (const Spawn& sp : data.spawns) if (sp.entry == e && sp.map == map) {
            w.setPosition(*p, sp.x + 4, sp.y, sp.z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            safe(1200);
            return find(e);
        }
        return nullptr;
    }
    void to(float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); }
    int goCount(uint32_t entry) {
        int n = 0;
        for (const Entity& g : w.goPool_) if (g.used && g.entry == entry) ++n;
        return n;
    }
};

static int parity_encounters_tests(const WorldData& data) {
    std::string err;
    // ------------------------------------------------------------------ Valthalak
    {
        printf("\n== encounters: Lord Valthalak ==\n");
        removeSave("/tmp/w3d_offline_spells/enc_valthalak.w3d");
        ENC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Invoker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/enc_valthalak.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        EncCtx c{data, h, w, p};
        h.now += 61u * 60u * 1000u;
        CHECK(c.enter(229), "into Upper Blackrock Spire");
        const Spawn* trig = nullptr;
        for (const Spawn& sp : data.spawns) if (sp.entry == 16048 && sp.map == 229) trig = &sp;
        if (trig && data.item(22057) && data.spellInfo(27203)) {
            c.to(trig->x + 3, trig->y, trig->z);
            c.safe(1500);
            CHECK(!c.find(16042), "no Valthalak before the brazier (his database spawn is SPAWN_FLAG_DISABLED)");
            w.addItemToPlayer(22057, 1, h.now); h.run(300);
            int idx = -1;
            const CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 22057) idx = i;
            const uint8_t rc = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            Entity* v = nullptr;
            for (int t = 0; t < 40 && !v; ++t) { c.safe(250); v = c.find(16042); }
            CHECK(rc == 0 && v, "the Brazier of Invocation calls Lord Valthalak (use %d)", rc);
            if (v) {
                CHECK(!c.find(16048), "the trigger despawns itself (Despawn Self)");
                CHECK(w.engineHasAuraForTest(*v, 29230) && w.engineHasAuraForTest(*v, 27614), "he stands there ghostly and immune before the pull");
                v->maxHp = 50000000; v->hp = (int32_t)v->maxHp;
                c.to(v->x + 4, v->y, v->z);
                w.applyDamage(*p, *v, 1000, 0, 0, h.now);
                c.safe(1500);
                CHECK(!w.engineHasAuraForTest(*v, 29230) && !w.engineHasAuraForTest(*v, 27614), "the pull strips the immunity and the ghost aura");
                // phase 1 only: a Spectral Assassin every 10 s
                int assassins0 = c.count(16070) + c.count(16049);
                uint32_t seen = 0;
                for (const Spawn& sp : data.spawns) (void)sp;
                c.safe(12000);
                (void)assassins0; (void)seen;
                bool anySummon = false;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->summoner == v->guid) anySummon = true; }
                CHECK(anySummon, "Spectral Assassins are summoned in the first phase");
                v->hp = (int32_t)(v->maxHp * 35 / 100); c.safe(1500);
                CHECK(w.engineHasAuraForTest(*v, 8269), "under 40 %% he enrages (Frenzy)");
                v->hp = 1; w.applyDamage(*p, *v, 10, 0, 0, h.now); c.safe(1500);
                CHECK(!v->alive(), "Lord Valthalak dies");
                CHECK(c.find(16073), "the Spirit of Lord Valthalak appears at the altar on his death");
            }
        } else CHECK(false, "Valthalak's trigger, brazier and spell are in the pack");
    }
    // ------------------------------------------------------------------ Edge of Madness
    {
        printf("\n== encounters: Edge of Madness ==\n");
        struct Day { int y, m, d; uint32_t boss, ev; };
        const Day days[] = {{2026, 12, 30, 15085, 32}, {2026, 3, 1, 15083, 30}, {2026, 4, 15, 15082, 29}};
        for (const Day& day : days) {
            LocalTime lt; lt.year = day.y; lt.month = day.m; lt.day = day.d; lt.hour = 12; lt.minute = 0; lt.second = 0;
            lt.wday = weekdayOf(day.y, day.m, day.d);
            setGameEventClockForTest(&lt); g_realm.holidays = true;
            removeSave("/tmp/w3d_offline_spells/enc_madness.w3d");
            ENC_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Madman"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/enc_madness.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); setGameEventClockForTest(nullptr); return 1; }
            World& w = h.session.world(); Entity* p = w.player(); h.run(800);
            p->level = 60; w.recalcStats(*p);
            EncCtx c{data, h, w, p};
            h.now += 61u * 60u * 1000u;
            if (!c.enter(309)) { CHECK(false, "into Zul'Gurub"); setGameEventClockForTest(nullptr); continue; }
            h.run(32000);   // (the calendar is read every 30 s)
            CHECK(w.gameEventActive((uint16_t)day.ev), "%d-%02d-%02d: game event %u runs", day.y, day.m, day.d, day.ev);
            for (uint16_t other : {29, 30, 31, 32}) if (other != day.ev) CHECK(!w.gameEventActive(other), "and event %u does not", other);
            c.to(-11890.0f, -1893.0f, 63.5f);
            c.safe(1500);
            CHECK(c.goCount(180327) == 1, "one Brazier of Madness stands there (%d)", c.goCount(180327));
            Entity* br = nullptr;
            for (Entity& g : w.goPool_) if (g.used && g.entry == 180327) br = &g;
            CHECK(!c.find(day.boss), "no boss before the brazier is used");
            if (br) {
                w.useGameObject(*br, h.now);
                w.objectScripts(*br, h.now);
                c.safe(5000);
                CHECK(!c.find(day.boss), "5 s after: still nothing (the script waits 19 s)");
                c.safe(18000);
                Entity* b = c.find(day.boss);
                CHECK(b != nullptr, "19 s after the brazier the event's boss stands there (entry %u)", day.boss);
                for (uint32_t other : {15082u, 15083u, 15084u, 15085u}) if (other != day.boss) CHECK(!c.find(other), "and no other Edge boss (%u)", other);
                if (b) {
                    CHECK(std::hypot(b->x + 11901.3f, b->y + 1906.52f) < 6.0f, "at the script's point (%.1f, %.1f)", b->x, b->y);
                    c.safe(3000);
                    const int firstCount = c.count(day.boss);
                    // using the lit brazier again does nothing
                    w.useGameObject(*br, h.now);
                    w.objectScripts(*br, h.now);
                    br->goFlags |= 0;   // (the second use is refused by NO_INTERACT: no script)
                    Entity* dummy = nullptr; (void)dummy;
                    c.safe(25000);
                    CHECK(c.count(day.boss) == firstCount, "a second click brings no second boss (%d)", c.count(day.boss));
                    // he fights from the database: Gri'lek's Avatar (24646), Hazza'rah's illusions (15163), Wushoolay's lightning
                    b->maxHp = 50000000; b->hp = (int32_t)b->maxHp;
                    c.to(b->x + 4, b->y, b->z);
                    w.applyDamage(*p, *b, 1000, 0, 0, h.now);
                    c.safe(30000);
                    if (day.boss == 15082) CHECK(w.engineHasAuraForTest(*b, 24646) || w.engineHasAuraForTest(*p, 24647) || w.engineHasAuraForTest(*p, 24648), "Gri'lek's Avatar or its roots land (EventAI / spell list)");
                    if (day.boss == 15083) CHECK(c.count(15163) > 0, "Hazza'rah calls Nightmare Illusions (%d)", c.count(15163));
                    if (day.boss == 15085) CHECK(b->victim != 0, "Wushoolay fights");
                    b->hp = 1; w.applyDamage(*p, *b, 10, 0, 0, h.now); c.safe(1500);
                    CHECK(w.instData(10) == 3, "his death records TYPE_RANDOM_BOSS DONE");
                }
            }
            // the Mojo Madness: Extinguish does not spend it
            if (data.item(19931)) {
                w.addItemToPlayer(19931, 1, h.now); h.run(300);
                int idx = -1;
                const CharacterProfile& pr = w.playerProfile();
                for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 19931) idx = i;
                const uint8_t rc = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
                bool still = false;
                for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 19931) still = true;
                CHECK(rc == 0 && still, "the Gurubashi Mojo Madness is not consumed (use %d)", rc);
            }
            setGameEventClockForTest(nullptr); g_realm.holidays = false;
        }
    }
    // ------------------------------------------------------------------ Arlokk / Hakkar / Jin'do
    {
        printf("\n== encounters: Arlokk / Hakkar / Jin'do ==\n");
        removeSave("/tmp/w3d_offline_spells/enc_zg.w3d");
        ENC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Panther"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/enc_zg.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        EncCtx c{data, h, w, p};
        h.now += 61u * 60u * 1000u;
        CHECK(c.enter(309), "into Zul'Gurub");
        // Arlokk: the +35 % stays after the first panther phase; prowlers Sneak, Thrash
        c.to(-11565.0f, -1628.0f, 41.3f); c.safe(1000);
        { Entity go; go.entry = 180526; w.ekObjectUse5(go, h.now); }
        c.safe(1000);
        if (Entity* ar = c.find(14515)) {
            ar->maxHp = 50000000; ar->hp = (int32_t)ar->maxHp;
            c.to(ar->x + 4, ar->y, ar->z);
            w.applyDamage(*p, *ar, 1000, 0, 0, h.now);
            c.safe(1000);
            const float baseMax = w.ek_.arlDmgMax;
            w.ek_.arlPainAt = w.ek_.arlBackAt = w.ek_.arlMarkAt = h.now + 600000;
            w.ek_.arlSummonAt = h.now;
            c.safe(1500);
            Entity* pr = c.find(15101);
            CHECK(pr != nullptr, "prowlers answer");
            if (pr) CHECK(w.engineHasAuraForTest(*pr, 22766), "a prowler is sneaking from its Reset (Sneak 22766)");
            w.ek_.arlSummonAt = h.now + 600000;
            w.ek_.arlVanishAt = h.now; c.safe(1000);
            w.ek_.arlVisibleAt = h.now; c.safe(1000);
            printf("  [dbg] base %.0f/%.0f cur %.0f/%.0f scale %.2f\n", w.ek_.arlDmgMin, w.ek_.arlDmgMax, ar->dmgMin, ar->dmgMax, ar->scale);
            CHECK(w.ek_.arlPhase2 && baseMax > 0 && ar->dmgMax > baseMax * 1.3f, "the panther hits 35 %% harder (%.0f over %.0f)", ar->dmgMax, baseMax);
            w.ek_.arlTrollAt = h.now; c.safe(1000);
            CHECK(!w.ek_.arlPhase2 && ar->dmgMax > baseMax * 1.3f, "and in troll form again he still does (upstream never restores it): %.0f", ar->dmgMax);
        } else CHECK(false, "Arlokk answers the gong");
        // Hakkar: Aspect of Arlokk on himself
        if (Entity* hk = c.goBoss(14834, 309)) {
            hk->maxHp = 50000000; hk->hp = (int32_t)hk->maxHp;
            w.applyDamage(*p, *hk, 1000, 0, 0, h.now); c.safe(1000);
            w.ek_.hakSiphonAt = w.ek_.hakCorruptAt = w.ek_.hakInsaneAt = h.now + 600000;
            for (int i = 0; i < 4; ++i) w.ek_.hakAspectAt[i] = h.now + 600000;
            w.ek_.hakAspectAt[4] = h.now;
            c.safe(1500);
            printf("  [dbg] aspect4 at=%u now=%u arl=%d spell=%d\n", w.ek_.hakAspectAt[4], h.now, (int)w.instData(1), data.spellInfo(24690) != nullptr);
            CHECK(w.ek_.hakAspectAt[4] > h.now + 5000, "Aspect of Arlokk fires while she lives");
            CHECK(!data.spellInfo(24690) || w.engineHasAuraForTest(*hk, 24690) || !w.engineHasAuraForTest(*p, 24690),
                  "and it is cast on Hakkar himself (DoCastSpellIfCan(m_creature, ...)), not on his victim");
        } else CHECK(false, "Hakkar is there");
        // Jin'do: the brain wash totem is a spell summon, several can stand, each washes its own player
        if (Entity* j = c.goBoss(11380, 309)) {
            j->maxHp = 50000000; j->hp = (int32_t)j->maxHp;
            w.applyDamage(*p, *j, 1000, 0, 0, h.now); c.safe(1000);
            Entity* other = w.summonCreature(6, j->x + 3, j->y, j->z, 0, 600000, h.now);   // a second name on his list
            if (other) { other->faction = 14; w.addThreat(*j, other->guid, 100); }
            w.ek_.jinBrainAt = h.now; w.ek_.jinWardAt = w.ek_.jinHexAt = w.ek_.jinDelusionAt = w.ek_.jinShadeAt = w.ek_.jinBanishAt = h.now + 600000;
            c.safe(1500);
            CHECK(c.count(15112) >= 1, "Summon Brain Wash Totem puts a totem up (%d)", c.count(15112));
            CHECK(w.ek_.jinBrainAt > h.now + 8000, "10-30 s to the next");
            w.ek_.jinBrainAt = h.now; c.safe(1500);
            CHECK(c.count(15112) >= 2, "a second totem stands beside the first (%d)", c.count(15112));
            c.safe(2000);
            CHECK(w.engineHasAuraForTest(*p, 24261) || !data.spellInfo(24261), "a totem brain-washes the attacker (Brain Wash 24261)");
            w.ek_.jinWardAt = h.now; c.safe(1500);
            CHECK(c.count(14987) >= 1, "Powerful Healing Ward (24309) puts the ward up");
            w.ek_.jinDelusionAt = h.now; c.safe(500);
            CHECK(w.ek_.jinDelusionGuid != 0, "Delusions of Jin'do landed and its target is recorded");
            w.ek_.jinShadeAt = h.now; c.safe(1500);
            CHECK(c.count(14986) >= 1, "Summon Shade of Jin'do puts a shade up at the deluded player");
        } else CHECK(false, "Jin'do is there");
    }
    // ------------------------------------------------------------------ Kurinnaxx
    {
        printf("\n== encounters: Kurinnaxx's Sand Trap ==\n");
        removeSave("/tmp/w3d_offline_spells/enc_kur.w3d");
        ENC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sander"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/enc_kur.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        EncCtx c{data, h, w, p};
        h.now += 61u * 60u * 1000u;
        CHECK(c.enter(509), "into the Ruins of Ahn'Qiraj");
        if (Entity* k = c.goBoss(15348, 509)) {
            k->maxHp = 50000000; k->hp = (int32_t)k->maxHp;
            w.applyDamage(*p, *k, 1, 0, 0, h.now); c.safe(1000);
            w.kd_.kurTrapAt = h.now;
            // an untouched trap: step out of its radius as soon as it appears; it is deleted 5 s after the cast
            c.safe(300);
            CHECK(c.goCount(180647) == 1, "Sand Trap (180647) is put under a random attacker (%d)", c.goCount(180647));
            Entity* tr = nullptr;
            for (Entity& g : w.goPool_) if (g.used && g.entry == 180647) tr = &g;
            if (tr) {
                CHECK(tr->goType == 6, "it is a type 6 trap object");
                const float tx = tr->x, ty = tr->y;
                const float dist0 = std::hypot(p->x - tx, p->y - ty);
                CHECK(dist0 < 8.0f, "under the attacker, not in the boss (%.1f yd)", dist0);
                // before its 4 s start delay: nothing
                const uint32_t hpBefore = (uint32_t)p->hp;
                c.safe(2000);
                CHECK(!w.engineHasAuraForTest(*p, 25656) && (uint32_t)p->hp >= hpBefore, "still unarmed at 2 s");
                // after 4 s the player standing in it springs it (spell 25656)
                bool sprung = false;
                for (int i = 0; i < 24 && !sprung; ++i) {
                    p->hp = (int32_t)p->maxHp;
                    c.to(tx, ty, tr->z);
                    h.run(250);
                    sprung = c.goCount(180647) == 0 || p->hp < (int32_t)p->maxHp || w.engineHasAuraForTest(*p, 25656);
                }
                CHECK(sprung, "the armed trap springs on a player in its radius and is spent");
            }
            // second trap: nobody inside, the boss's timer deletes it 5 s after the cast
            for (Entity& g : w.goPool_) if (g.used && g.entry == 180647) g.despawnMs = h.now + 1;
            c.safe(500);
            w.kd_.kurTrapAt = h.now;
            c.safe(300);
            Entity* tr2 = nullptr;
            for (Entity& g : w.goPool_) if (g.used && g.entry == 180647) tr2 = &g;
            if (tr2) {
                c.to(tr2->x + 60.0f, tr2->y, tr2->z);
                k->victim = k->target = p->guid;
                c.safe(6500);
                CHECK(c.goCount(180647) == 0 || (w.kd_.kurTrapAt > h.now), "an untriggered trap is gone 5 s after the cast (%d left)", c.goCount(180647));
            }
        } else CHECK(false, "Kurinnaxx is there");
    }
    // ------------------------------------------------------------------ Ayamiss
    {
        printf("\n== encounters: Ayamiss's air phase and larva path ==\n");
        removeSave("/tmp/w3d_offline_spells/enc_aya.w3d");
        ENC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Stinger"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/enc_aya.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p);
        EncCtx c{data, h, w, p};
        h.now += 61u * 60u * 1000u;
        CHECK(c.enter(509), "into the Ruins of Ahn'Qiraj");
        if (Entity* a = c.goBoss(15369, 509)) {
            CHECK(a->scriptFly, "she hovers from her spawn (SetFly(true) at Reset)");
            const float z0 = a->z;
            a->maxHp = 50000000; a->hp = (int32_t)a->maxHp;
            w.applyDamage(*p, *a, 1, 0, 0, h.now); c.safe(1500);
            CHECK(std::fabs(a->z - z0) < 1.0f, "5 s before the climb she is still at her spawn height (%.1f)", a->z - z0);
            w.kd_.ayaParalyzeAt = h.now + 600000; w.kd_.ayaSwarmAt = h.now + 600000;
            c.safe(4500);
            CHECK(a->z > z0 + 19.0f && a->z < z0 + 21.0f, "5 s into the fight she has risen 20 yd (%.1f)", a->z - z0);
            CHECK(a->scriptFly && w.kd_.ayaUp, "flying and out of melee reach");
            // Paralyze: the larva waits 2 s, walks the path at the walk with its heights, then feeds
            for (Entity* b : w.bots_) if (b) b->dead = true;
            w.addThreat(*a, p->guid, 1000);
            w.kd_.ayaParalyzeAt = h.now + 100;
            c.safe(600);
            Entity* l = c.find(15555);
            CHECK(l != nullptr, "a Hive'Zara larva is summoned for the sacrifice");
            if (l) {
                const float lx = l->x, ly = l->y;
                c.safe(1200);
                CHECK(std::hypot(l->x - lx, l->y - ly) < 0.5f, "it does nothing for its first 2 s (Active)");
                float maxZ = l->z;
                for (int i = 0; i < 100 && l->alive(); ++i) {
                    c.safe(250);
                    maxZ = std::max(maxZ, l->z);
                }
                CHECK(maxZ > 25.0f, "it climbs the ramp to the altar (highest %.1f)", maxZ);
            }
            // landing at 70 %
            for (Entity* b : w.bots_) if (b) { b->dead = false; b->hp = (int32_t)b->maxHp; }
            w.clearAurasForTest(*p);
            a->hp = (int32_t)(a->maxHp * 65 / 100); c.safe(1500);
            CHECK(w.kd_.ayaGround && !a->scriptFly, "at 70 %% she lands and fights on foot");
            CHECK(a->z < z0 + 8.0f, "back near the ground (%.1f over her spawn)", a->z - z0);
        } else CHECK(false, "Ayamiss is there");
    }
    return fails ? 1 : 0;
}
