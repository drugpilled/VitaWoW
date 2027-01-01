// WoWVita: regressions for the docs/PARITY_GAPS.md rows (ONLY_GAPS=1). Included by offline_spells_test.cpp after its
// Harness / CHECK helpers.
#pragma once
#include <memory>
// (main's frame already holds dozens of Harnesses: these live on the heap, or the stack overflows)
#define GAP_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int parityGapTests(const WorldData& data) {
    std::string err;
    {   // npc_chicken_cluck (quest 3861 CLUCK!): a quest giver only after the emote, reset after 20 s
        printf("\n== CLUCK!: the chicken after /chicken and /cheer ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_chicken.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Clucker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_chicken.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        Entity* c = data.creature(620) ? w.summonCreature(620, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        if (!c) printf("  (this pack has no chicken 620: skipped)\n");
        else {
            const uint64_t cg = c->guid;
            CHECK(!(c->npcFlags & 2u), "a fresh chicken is no quest giver");
            int tries = 0;
            while (!(c->npcFlags & 2u) && tries < 400) { w.receiveEmote(*p, 22, cg, h.now); ++tries; }
            CHECK((c->npcFlags & 2u) && c->faction == 35, "a /chicken opens it now and then (%d emotes, faction %u)", tries, c->faction);
            CHECK(tries > 1, "not on the first emote every time (1 in 30)");
            const auto offered = w.questsOfferedBy(620, false);
            const bool has = std::find(offered.begin(), offered.end(), 3861u) != offered.end();
            if (data.quest(3861)) CHECK(has, "and it offers CLUCK! (%zu quests)", offered.size());
            h.run(21000);
            c = w.entity(cg);
            CHECK(c && !(c->npcFlags & 2u) && c->faction == 31, "20 s later it is a plain chicken again");
            if (c && data.quest(3861)) {
                w.forceQuestForTest(3861);
                tries = 0;
                while (!(c->npcFlags & 2u) && tries < 400) { w.receiveEmote(*p, 22, cg, h.now); ++tries; }
                CHECK(!(c->npcFlags & 2u), "with the quest taken a /chicken does nothing");
                w.receiveEmote(*p, 21, cg, h.now);
                CHECK(!(c->npcFlags & 2u), "a /cheer before the quest is complete does nothing");
                w.forceQuestCompleteForTest(3861);   // (the Special Chicken Feed objective met, as a player who bought it)
                CHECK(w.questComplete(3861), "the quest reads complete with its feed objective met");
                w.receiveEmote(*p, 21, cg, h.now);
                CHECK((c->npcFlags & 2u) && c->faction == 35, "a /cheer with the quest complete opens it at once");
            }
        }
    }
    {   // creature weapons: creature_equip_template (CEQP), the spawn's override, SET_EQUIPMENT (script command 19)
        printf("\n== Creature weapons ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_equip.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Armsman"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_equip.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        CHECK(!data.equipTemplates.empty() && !data.creatureEquipment.empty(), "the pack has the equipment (%zu templates, %zu creatures, %zu spawns)",
              data.equipTemplates.size(), data.creatureEquipment.size(), data.spawnEquipment.size());
        Entity* g = data.creature(68) ? w.summonCreature(68, p->x + 4, p->y, p->z, 0, 600000, h.now) : nullptr;   // Stormwind City Guard
        CHECK(g && g->virtDisplay[0] && g->virtDisplay[1], "a Stormwind guard holds a sword and a shield (%u / %u / %u)",
              g ? g->virtDisplay[0] : 0, g ? g->virtDisplay[1] : 0, g ? g->virtDisplay[2] : 0);
        h.run(500);
        if (g) {
            const WorldObject* o = h.gs.objects.find(g->guid);
            CHECK(o && o->field(UF::UNIT_VIRTUAL_ITEM_SLOT_DISPLAY) == g->virtDisplay[0] && (o->field(UF::UNIT_VIRTUAL_ITEM_INFO) & 0xFF) == 2,
                  "the client sees the main hand (display %u, class %u)", o ? o->field(UF::UNIT_VIRTUAL_ITEM_SLOT_DISPLAY) : 0,
                  o ? o->field(UF::UNIT_VIRTUAL_ITEM_INFO) & 0xFF : 0);
            ScriptStep st; st.command = 19; st.dataint[0] = 0; st.dataint[1] = -1; st.dataint[2] = -1;
            const uint32_t off = g->virtDisplay[1];
            w.aiCommandForTest(st, g, nullptr, h.now); h.run(300);
            CHECK(!g->virtDisplay[0] && g->virtDisplay[1] == off, "SET_EQUIPMENT empties the main hand and keeps the shield");
            CHECK(o && o->field(UF::UNIT_VIRTUAL_ITEM_SLOT_DISPLAY) == 0, "and the client's field follows");
            st = ScriptStep(); st.command = 19; st.datalong[0] = 1;
            w.aiCommandForTest(st, g, nullptr, h.now); h.run(300);
            CHECK(g->virtDisplay[0] != 0 && o && o->field(UF::UNIT_VIRTUAL_ITEM_SLOT_DISPLAY) == g->virtDisplay[0], "reset_default puts the template's weapons back");
        }
        size_t withOverride = 0, checked = 0;
        for (size_t i = 0; i < data.spawnExtra.size() && checked < 1; ++i) {
            auto se = data.spawnEquipment.find(data.spawnExtra[i].guid);
            if (se == data.spawnEquipment.end()) continue;
            ++withOverride;
            const Spawn& sp = data.spawns[i];
            w.spawnCreature(sp, h.now, (int)i);
            Entity* c = w.entity(0xF130000000000000ull | ((uint64_t)(sp.entry & 0xFFFFFF) << 24) | (uint64_t)(uint32_t)(i + 1));
            static const std::vector<WorldData::EquipChoice> none;
            auto chi = data.equipTemplates.find((uint32_t)std::max(0, se->second));
            const auto& ch = chi != data.equipTemplates.end() ? chi->second : none;
            bool match = se->second == 0 ? (c && !c->virtDisplay[0] && !c->virtDisplay[1] && !c->virtDisplay[2]) : false;
            if (c && se->second > 0) for (const auto& x : ch) match |= x.slot[0].display == c->virtDisplay[0] && x.slot[1].display == c->virtDisplay[1];
            CHECK(c && match, "spawn %u (creature %u) uses its creature_addon equipment %d", data.spawnExtra[i].guid, sp.entry, se->second);
            ++checked;
        }
        if (!withOverride) printf("  (no spawn with its own equipment in this pack)\n");
    }
    {   // creature groups at run time: JOIN / LEAVE_CREATURE_GROUP (78 / 79), creature_groups disbanded by the leader, SET_PVP (86)
        printf("\n== Creature groups and script commands 78 / 79 / 86 ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_groups.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Grouper"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_groups.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        Entity* a = w.summonCreature(68, p->x + 30, p->y, p->z, 0, 600000, h.now);
        Entity* b = w.summonCreature(68, p->x + 34, p->y + 3, p->z, 0, 600000, h.now);
        if (a && b) {
            CHECK(!w.groupLeaderOf(*a) && !w.groupLeaderOf(*b), "two summoned guards are in no group");
            // vMaNGOS CreatureGroups: formation following needs OPTION_FORMATION_MOVE (0x001) in the
            // join options (datalong); PatrolMovementGenerator::InitPatrol refuses a group without it,
            // and JoinCreatureGroup only re-initialises movement for a formation. Options 0 (aggro /
            // evade / respawn together only) keeps the member on its own post (parity audit N7).
            ScriptStep st; st.command = 78; st.x = 3; st.o = 3.14159265f;
            w.aiCommandForTest(st, a, b, h.now);
            CHECK(w.groupLeaderOf(*a) == b->guid && w.groupLeaderOf(*b) == b->guid, "JOIN_CREATURE_GROUP makes the target the leader");
            CHECK(w.groupMembersOf(*b).size() == 2, "the group has two members");
            w.setPosition(*b, p->x + 50, p->y + 10, p->z, 0);
            h.run(8000);
            float d = std::hypot(a->x - (b->x - 3), a->y - b->y);
            CHECK(d > 10.0f, "without OPTION_FORMATION_MOVE the member keeps its own post (%.1f yd off)", d);
            st = ScriptStep(); st.command = 79;
            w.aiCommandForTest(st, a, nullptr, h.now);
            CHECK(!w.groupLeaderOf(*a) && !w.groupLeaderOf(*b), "LEAVE_CREATURE_GROUP: no group is left");
            st = ScriptStep(); st.command = 78; st.x = 3; st.o = 3.14159265f; st.datalong[0] = 1;   // OPTION_FORMATION_MOVE
            w.aiCommandForTest(st, a, b, h.now);
            CHECK(w.groupLeaderOf(*a) == b->guid, "rejoined with OPTION_FORMATION_MOVE");
            h.run(12000);
            d = std::hypot(a->x - (b->x - 3), a->y - b->y);
            CHECK(d < 3.0f, "the member walks to its place behind the leader (%.1f yd off)", d);
            st = ScriptStep(); st.command = 79;
            w.aiCommandForTest(st, a, nullptr, h.now);
            CHECK(!w.groupLeaderOf(*a) && !w.groupLeaderOf(*b), "LEAVE_CREATURE_GROUP: no group is left");
        }
        // a creature_groups formation whose leader leaves: disbanded
        uint32_t memberSpawn = 0, leaderSpawn = 0;
        for (const auto& kv : data.groups)
            if (kv.first != kv.second.leader && data.spawnByGuid.count(kv.first) && data.spawnByGuid.count(kv.second.leader)) { memberSpawn = kv.first; leaderSpawn = kv.second.leader; break; }
        if (memberSpawn) {
            const uint32_t mi = data.spawnByGuid.at(memberSpawn), li = data.spawnByGuid.at(leaderSpawn);
            w.spawnCreature(data.spawns[li], h.now, (int)li); w.spawnCreature(data.spawns[mi], h.now, (int)mi);
            Entity* m = w.spawnEntity(memberSpawn); Entity* l = w.spawnEntity(leaderSpawn);
            CHECK(m && l && w.groupLeaderOf(*m) == l->guid, "creature_groups: spawn %u follows %u", memberSpawn, leaderSpawn);
            if (m && l) {
                ScriptStep st; st.command = 79;
                w.aiCommandForTest(st, l, nullptr, h.now);
                CHECK(!w.groupLeaderOf(*m) && !w.groupLeaderOf(*l), "its leader leaves: the formation is disbanded");
            }
        } else printf("  (no creature_groups formation in this pack)\n");
        {   // a patrol (the leader on waypoints): the member keeps its place round the leader (PatrolMovementGenerator)
            bool tested = false;
            int tries = 0;
            for (const auto& kv : data.groups) {
                if (tested || tries >= 6) break;
                if (kv.first == kv.second.leader || !data.spawnByGuid.count(kv.first) || !data.spawnByGuid.count(kv.second.leader)) continue;
                const uint32_t li = data.spawnByGuid.at(kv.second.leader);
                if (!data.waypointsByGuid.count(kv.second.leader) || data.waypointsByGuid.at(kv.second.leader).size() < 4 || kv.second.dist <= 1.0f) continue;
                if (data.spawns[li].map != w.currentMap() || data.spawnExtra.size() <= li || data.spawnExtra[li].moveType != 2) continue;
                ++tries;
                const uint32_t pm = kv.first, pl = kv.second.leader;
                w.setPosition(*p, data.spawns[li].x + 5, data.spawns[li].y + 5, data.spawns[li].z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                h.run(3000);
                Entity* m = w.spawnEntity(pm); Entity* l = w.spawnEntity(pl);
                if (!m || !l || !m->alive() || !l->alive()) continue;
                const float want = kv.second.dist;
                float worst = 0, moved = 0, sum = 0, lx = l->x, ly = l->y;
                bool lost = false;
                for (int i = 0; i < 40; ++i) {
                    h.run(250);
                    m = w.spawnEntity(pm); l = w.spawnEntity(pl);
                    if (!m || !l) { lost = true; break; }
                    if (l->victim || m->victim) { lost = true; break; }
                    const float off = std::fabs(std::hypot(m->x - l->x, m->y - l->y) - want);
                    worst = std::max(worst, off); sum += off;
                    moved += std::hypot(l->x - lx, l->y - ly); lx = l->x; ly = l->y;
                }
                if (lost || moved < 3.0f) continue;
                tested = true;
                // (heading for its place round the leader's next point, it is off by more while the leader turns, as on vMaNGOS)
                CHECK(sum / 40.0f < 2.0f && worst < want + 4.0f, "a patrol member keeps its place (spawn %u by %u: leader walked %.1f yd, off by %.1f yd on average, %.1f at worst)", pm, pl, moved, sum / 40.0f, worst);
            }
            if (!tested) printf("  (no walking patrol formation found to test)\n");
        }
        ScriptStep pv; pv.command = 86; pv.datalong[0] = 1;
        w.aiCommandForTest(pv, p, nullptr, h.now); h.run(200);
        const WorldObject* po = h.gs.objects.find(p->guid);
        CHECK((p->unitFlags & 0x1000u) && po && (po->field(UF::UNIT_FLAGS) & 0x1000u), "SET_PVP flags the player for PvP (client too)");
        pv.datalong[0] = 0; w.aiCommandForTest(pv, p, nullptr, h.now); h.run(200);
        CHECK(!(p->unitFlags & 0x1000u), "and off again");
    }
    {   // stealth: Unit::CanDetectStealthOf (detection range, the alert band 5 yd past it, from behind 9 yd less)
        printf("\n== Stealth detection and alerts ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_stealth.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sneaky"; ci.race = 1; ci.cls = 4;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_stealth.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        uint32_t mob = 0;   // a hostile creature that aggroes (no NO_AGGRO / NO_TARGET, not civilian, a detection range)
        for (const CreatureTemplate& ct : data.creatures) {
            if (mob || ct.minLevel > 15 || ct.rank) continue;
            const CreatureAIInfo* ai = data.creatureAIInfo(ct.entry);
            if (!ai || (ai->flagsExtra & 0x20002) || ai->civilian || ai->detection < 8 || ai->aiName != 0 || !data.hostile(ct.faction, 1)) continue;
            mob = ct.entry;
        }
        if (!data.spellInfo(1784) || !mob) printf("  (no Stealth or no aggressive creature in this pack: skipped)\n");
        else {
            p->level = 10; w.recalcStats(*p);
            w.learnSpell(1784, false);
            const uint8_t rc = w.castSpell(*p, 1784, p->guid, nullptr, h.now, true, 0);
            h.run(300);
            CHECK(rc == 0 && w.spellState(*p).stealthed, "the rogue is in Stealth (rc=%d)", rc);
            const float stealth = w.auraTypeSum(*p, 16) + w.auraTypeSum(*p, 154);
            auto place = [&](float dist, bool front) -> Entity* {   // a kobold dist yd away, facing the rogue (or turned away)
                const float ang = 0.0f;
                const float cx = p->x + std::cos(ang) * dist, cy = p->y + std::sin(ang) * dist;
                Entity* k = w.summonCreature(mob, cx, cy, p->z, front ? ang + 3.14159265f : ang, 600000, h.now);
                if (k) { k->level = 10; k->summoned = false; w.setPosition(*k, cx, cy, p->z, front ? ang + 3.14159265f : ang); }
                return k;
            };
            // a level-10 creature against a level-10 rogue: 5/6 + (50 - stealth) / 6 yd
            const float vis = std::min(30.0f, std::max(0.0f, 5.0f / 6.0f + (50.0f - stealth) * (5.0f / 6.0f) / 5.0f));
            printf("  stealth %.0f -> detection range %.2f yd\n", stealth, vis);
            Entity* far = place(vis + 2.5f, true);
            bool alert = false;
            CHECK(far && !w.canDetectStealth(*far, *p, &alert, h.now) && alert, "%.1f yd in front: not detected, but alerted", vis + 2.5f);
            if (far) {
                for (int i = 0; i < 20 && !far->victim; ++i) h.run(100);
                CHECK(!far->victim && far->lastAlertMs != 0, "the kobold does not attack, it turns to look (alert)");
                const float wantO = std::atan2(p->y - far->y, p->x - far->x);
                CHECK(std::fabs(std::remainder(far->o - wantO, 6.2831853f)) < 0.05f, "and faces the rogue");
                far->summoned = true; far->despawnMs = h.now; h.run(100);
            }
            Entity* behind = place(std::max(1.6f, vis - 4.0f), false);
            CHECK(behind && !w.canDetectStealth(*behind, *p, nullptr, h.now), "%.1f yd behind it: 9 yd less, not seen", std::max(1.6f, vis - 4.0f));
            if (behind) { behind->summoned = true; behind->despawnMs = h.now; h.run(100); }
            Entity* near = place(1.2f, false);
            CHECK(near && w.canDetectStealth(*near, *p, nullptr, h.now), "within 1.5 yd it is always found");
            if (near) { for (int i = 0; i < 20 && !near->victim; ++i) h.run(100); CHECK(near->victim == p->guid, "and attacks"); }
        }
    }
    {   // racial and class spell scripts: Cannibalize, Shadowmeld, Stoneform, Curse of Idiocy, Life Tap
        printf("\n== Spell scripts: Cannibalize, Shadowmeld, Stoneform, Curse of Idiocy, Life Tap ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_scripts.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Forsaken"; ci.race = 5; ci.cls = 9;   // an undead warlock
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_scripts.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        p->level = 20; w.recalcStats(*p); p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
        auto aurasOf = [&](Entity& e, uint32_t spell) { int n = 0; const UnitSpellState* st = w.spellStateIf(e); if (st) for (int i = 0; i < st->auraCount; ++i) n += st->auras[i].spell == spell; return n; };
        // Cannibalize: nothing to eat, then a humanoid body at our feet
        if (data.spellInfo(20577) && data.spellInfo(20578)) {
            w.learnSpell(20577, false);
            uint8_t rc = w.castSpell(*p, 20577, p->guid, nullptr, h.now, false, 0);
            CHECK(rc == 134, "Cannibalize with no body near: no edible corpses (rc=%d)", rc);
            uint32_t hum = 0;
            for (const CreatureTemplate& ct : data.creatures) if (!hum && ct.creatureType == 7 && ct.minLevel <= 20 && data.hostile(ct.faction, 1) && data.hostile(ct.faction, 2)) hum = ct.entry;
            Entity* body = hum ? w.summonCreature(hum, p->x + 2, p->y, p->z, 0, 600000, h.now) : nullptr;
            if (body) {
                body->hp = 0; body->dead = true; body->victim = 0;
                p->hp = (int32_t)p->maxHp / 2;
                rc = w.castSpell(*p, 20577, p->guid, nullptr, h.now, false, 0);
                CHECK(rc == 0, "a hostile humanoid's body 2 yd away: Cannibalize goes (rc=%d)", rc);
                h.run(2600);
                CHECK(aurasOf(*p, 20578) == 1, "the eating aura is on");
                CHECK(p->emoteState == 398, "and the character eats (EMOTE_STATE_CANNIBALIZE, %u)", p->emoteState);
                w.removeSpellAura(*p, 20578, 0); h.run(100);
                CHECK(p->emoteState == 0, "the animation stops with the aura");
            }
        } else printf("  (no Cannibalize in this pack)\n");
        // Shadowmeld and Elusiveness
        if (data.spellInfo(20580) && data.spellInfo(21009)) {
            w.castSpell(*p, 20580, p->guid, nullptr, h.now, true, 0); h.run(200);
            CHECK(aurasOf(*p, 20580) && aurasOf(*p, 21009), "Shadowmeld brings Elusiveness");
            w.removeSpellAura(*p, 20580, 0); h.run(100);
            CHECK(!aurasOf(*p, 21009), "and takes it away");
        }
        // Stoneform: poisons and diseases go, new ones don't land
        if (data.spellInfo(20594)) {
            uint32_t poison = 0, disease = 0;
            for (const SpellInfo& si : data.spellInfos) {
                if (si.effect[0] != 6 || si.targetA[0] != 6 || si.castingTimeIndex > 1 || (si.attributes & 0x40)) continue;
                if (!poison && si.dispel == 4 && si.aura[0] == 3) poison = si.id;
                if (!disease && si.dispel == 3 && si.aura[0] == 3) disease = si.id;
            }
            Entity* caster = w.summonCreature(68, p->x + 3, p->y, p->z, 0, 600000, h.now);
            if (caster) { caster->reactState = 0; caster->victim = 0; }
            if (caster && poison && disease) {
                w.castSpell(*caster, poison, p->guid, nullptr, h.now, true, 0); h.run(100);
                const bool had = aurasOf(*p, poison) > 0;
                w.castSpell(*p, 20594, p->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(had && !aurasOf(*p, poison), "Stoneform takes the poison (%u) away (it had landed: %d)", poison, (int)had);
                w.castSpell(*caster, disease, p->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(!aurasOf(*p, disease), "and a disease (%u) does not land", disease);
            } else printf("  (no poison / disease spell found)\n");
        }
        // Curse of Idiocy: the curse stacks until Intellect and Spirit are each 90 down, then stops
        if (data.spellInfo(1010)) {
            Entity* caster = w.summonCreature(68, p->x + 3, p->y, p->z, 0, 600000, h.now);
            if (caster) {
                caster->reactState = 0; caster->victim = 0;
                w.removeSpellAura(*p, 20594, 0);
                w.castSpell(*caster, 1010, p->guid, nullptr, h.now, true, 0);
                for (int i = 0; i < 24; ++i) { p->hp = (int32_t)p->maxHp; p->dead = false; h.run(1000); }   // (the host pack's durations are 30 s)
                int32_t intLoss = 0, spiLoss = 0;
                if (const UnitSpellState* st = w.spellStateIf(*p))
                    for (int i = 0; i < st->auraCount; ++i) if (st->auras[i].spell == 1010)
                        for (int m = 0; m < 3; ++m) if ((st->auras[i].effMask & (1 << m)) && st->auras[i].type[m] == 29) {
                            const int32_t a = st->auras[i].amount[m] * std::max<int32_t>(1, st->auras[i].stacks);
                            if (st->auras[i].misc[m] == 3) intLoss += a; else if (st->auras[i].misc[m] == 4) spiLoss += a;
                        }
                CHECK(intLoss <= -90 && spiLoss <= -90 && intLoss > -100 && spiLoss > -100, "Curse of Idiocy stops at 90 down (Int %d, Spi %d)", intLoss, spiLoss);
            }
        }
        // Life Tap: not with less health than it costs
        if (data.spellInfo(1454)) {
            w.learnSpell(1454, false);
            p->hp = 5; p->dead = false;
            const uint8_t rc = w.castSpell(*p, 1454, p->guid, nullptr, h.now, false, 0);
            CHECK(rc == 29, "Life Tap at 5 health: fizzles (rc=%d)", rc);
            p->hp = (int32_t)p->maxHp;
        }
    }
    {   // item spell scripts (spell_item.cpp)
        printf("\n== Item spell scripts ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_items.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Tinker"; ci.race = 7; ci.cls = 1; ci.gender = 0;   // a gnome warrior, male
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_items.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        auto has = [&](Entity& e, uint32_t spell) { const UnitSpellState* st = w.spellStateIf(e); if (st) for (int i = 0; i < st->auraCount; ++i) if (st->auras[i].spell == spell) return true; return false; };
        auto clear = [&](Entity& e, std::initializer_list<uint32_t> ids) { for (uint32_t id : ids) w.removeSpellAura(e, id, 0); };
        auto heal = [&]() { p->hp = (int32_t)p->maxHp; p->dead = false; };
        if (data.spellInfo(8063) && data.spellInfo(8064)) {   // Deviate Fish: several of its six
            int kinds = 0; bool seen[4] = {};
            const uint32_t ids[4] = {8064, 8066, 8067, 8068};
            for (int i = 0; i < 40; ++i) {
                w.castSpell(*p, 8063, p->guid, nullptr, h.now, true, 0); h.run(50);
                for (int j = 0; j < 4; ++j) if (has(*p, ids[j])) seen[j] = true;
                clear(*p, {8064, 8066, 8067, 8068}); heal();
            }
            for (bool b : seen) kinds += b;
            CHECK(kinds >= 3, "Deviate Fish: %d of the four aura results seen in 40 meals", kinds);
        }
        if (data.spellInfo(8213) && data.spellInfo(8219)) {   // Cooked Deviate Fish: ninja or pirate, the male forms
            int male = 0, female = 0;
            for (int i = 0; i < 20; ++i) {
                w.castSpell(*p, 8213, p->guid, nullptr, h.now, true, 0); h.run(50);
                male += has(*p, 8219) || has(*p, 8221); female += has(*p, 8220) || has(*p, 8222);
                clear(*p, {8219, 8220, 8221, 8222});
            }
            CHECK(male == 20 && female == 0, "Cooked Deviate Fish: a male gnome flips out or turns pirate as a man (%d / %d)", male, female);
        }
        if (data.spellInfo(16589) && data.spellInfo(16591)) {   // Noggenfogger: skeleton 60 %, small 20 %, slow fall 20 %
            int n[3] = {};
            for (int i = 0; i < 200; ++i) {
                w.castSpell(*p, 16589, p->guid, nullptr, h.now, true, 0); h.run(20);
                n[0] += has(*p, 16591); n[1] += has(*p, 16595); n[2] += has(*p, 16593);
                clear(*p, {16591, 16595, 16593});
            }
            CHECK(n[0] > 95 && n[0] < 145 && n[1] > 20 && n[2] > 20 && n[0] + n[1] + n[2] == 200,
                  "Noggenfogger: skeleton %d, smaller %d, slow fall %d of 200", n[0], n[1], n[2]);
        }
        Entity* dummy = nullptr;   // a target that does nothing back
        for (const CreatureTemplate& ct : data.creatures)
            if (ct.minLevel >= 50 && ct.minLevel <= 60 && ct.creatureType == 7 && data.hostile(ct.faction, 1)) {
                dummy = w.summonCreature(ct.entry, p->x + 4, p->y, p->z, 0, 900000, h.now); break; }
        if (dummy) { dummy->reactState = 0; dummy->victim = 0; dummy->level = 60; }
        if (dummy && data.spellInfo(15712) && data.spellInfo(15752) && data.spellInfo(15753)) {   // Linken's Boomerang
            // Knockdown (15753) is a stun (mechanic 12), and vMaNGOS stun diminishing returns apply to
            // every target (DRTYPE_ALL; disarm is DRTYPE_PLAYER, so it does not diminish on a creature):
            // 310 throws inside a few seconds land the knockdown full, half, quarter, then immune -
            // exactly the 3 this check used to see. Clear the dummy's DR state between throws so each
            // throw measures the script's 1-in-31 / 1-in-11 rolls on its own (DR itself is pinned by
            // the F9 audit test).
            int disarm = 0, down = 0;
            for (int i = 0; i < 310; ++i) {
                dummy->hp = (int32_t)dummy->maxHp; dummy->dead = false;
                w.castSpell(*p, 15712, dummy->guid, nullptr, h.now, true, 0); h.run(20);
                disarm += has(*dummy, 15752); down += has(*dummy, 15753);
                clear(*dummy, {15752, 15753});
                UnitSpellState& dst = w.spellState(*dummy);
                for (int g = 0; g < 18; ++g) { dst.drLevel[g] = 0; dst.drActive[g] = 0; dst.drResetMs[g] = 0; }
                dst.drStampMs = 0;
            }
            CHECK(disarm >= 2 && disarm <= 25 && down >= 12 && down <= 50, "Linken's Boomerang: disarm %d, knockdown %d of 310 throws", disarm, down);
        }
        if (data.spellInfo(6410) && data.spellInfo(6411)) {   // Scorpid Surprise: the poison sac 1 in 11
            int sac = 0;
            for (int i = 0; i < 220; ++i) {
                w.castSpell(*p, 6410, p->guid, nullptr, h.now, true, 0); h.run(20);
                sac += has(*p, 6411);
                clear(*p, {6410, 6411}); heal();
            }
            CHECK(sac >= 8 && sac <= 40, "Scorpid Surprise: a poison sac in %d of 220 meals", sac);
        }
        if (data.spellInfo(29284) && data.spellInfo(24575)) {
            w.castSpell(*p, 29284, p->guid, nullptr, h.now, true, 0); h.run(50);
            CHECK(has(*p, 24575), "Zandalarian Hero Badge: Brittle Armor");
        }
        if (data.spellInfo(29286) && data.spellInfo(26464)) {
            w.castSpell(*p, 29286, p->guid, nullptr, h.now, true, 0); h.run(50);
            CHECK(has(*p, 26464), "Petrified Scarab: Mercurial Shield");
        }
        if (data.spellInfo(8342) && data.spellInfo(8338)) {   // Goblin Jumper Cables: two in three shock the user
            int shock = 0;
            for (int i = 0; i < 60; ++i) {
                w.castSpell(*p, 8342, p->guid, nullptr, h.now, true, 0); h.run(20);
                shock += has(*p, 8338); clear(*p, {8338}); heal();
            }
            CHECK(shock >= 30 && shock <= 52, "Goblin Jumper Cables: %d shocks in 60 uses", shock);
        }
        // the checks before the cast
        for (uint32_t id : {25860u, 21050u, 18153u, 13278u}) if (data.spellInfo(id)) w.learnSpell(id, false);
        if (data.spellInfo(25860)) CHECK(w.castSpell(*p, 25860, p->guid, nullptr, h.now, false, 0) == 83, "Reindeer Transformation on foot: only while mounted");
        if (data.spellInfo(21050)) CHECK(w.castSpell(*p, 21050, p->guid, nullptr, h.now, false, 0) == 10, "Rat Catcher's Flute on yourself: invalid target");
        if (data.spellInfo(18153) && data.spellInfo(18172)) {
            w.castSpell(*p, 18172, p->guid, nullptr, h.now, true, 0); h.run(50);
            if (has(*p, 18172)) { const uint8_t kr = w.castSpell(*p, 18153, dummy ? dummy->guid : p->guid, nullptr, h.now, false, 0); CHECK(kr == 40, "Kodo Kombobulator with the credit on: item not ready (rc=%d)", kr); }
        }
        // Discombobulate: off the mount
        if (data.spellInfo(4060) && data.spellInfo(458) && dummy) {
            w.castSpell(*p, 458, p->guid, nullptr, h.now, true, 0); h.run(50);
            const bool mounted = has(*p, 458);
            w.castSpell(*dummy, 4060, p->guid, nullptr, h.now, true, 0); h.run(50);
            CHECK(mounted && !has(*p, 458) && has(*p, 4060), "Discombobulator Ray throws the target off its mount (was mounted: %d)", (int)mounted);
            clear(*p, {4060});
        }
        // Target Dummy: on the user's side, player controlled
        if (data.spellInfo(4071)) {
            w.castSpell(*p, 4071, p->guid, nullptr, h.now, true, 0); h.run(100);
            Entity* td = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) if (Entity* e = w.byIndex(i); e && e->used && e->entry == 2673 && e->alive()) td = e;
            CHECK(td && td->faction == p->faction && (td->unitFlags & 0x8), "Target Dummy: the user's faction, player controlled (%u / %u)", td ? td->faction : 0, td ? td->unitFlags : 0);
        }
        // Gnomish Death Ray: the ray hurts its user while channelled, then that much hits the target
        if (dummy && data.spellInfo(13278) && data.spellInfo(13493) && data.spellInfo(13279)) {
            dummy->maxHp = 200000; dummy->hp = 200000; heal();
            const int32_t before = dummy->hp;
            const uint8_t rc = w.castSpell(*p, 13278, dummy->guid, nullptr, h.now, false, 0);
            int32_t lost = 0;
            for (int i = 0; i < 40 && (has(*p, 13493)); ++i) { const int32_t hp0 = p->hp; h.run(1000); lost += std::max(0, hp0 - p->hp); if (p->hp < 2000) p->hp = (int32_t)p->maxHp; }
            h.run(500);
            CHECK(rc == 0 && lost > 0 && dummy->hp < before, "Gnomish Death Ray: the user lost %d, the target %d (rc=%d)", lost, before - dummy->hp, rc);
        }
    }
    {   // neutral NPCs (issue #209): vMaNGOS GetReactionTo is friendly for a reputation faction unless
        // At War is ticked, so its neutral NPCs (Booty Bay, Gadgetzan, Timbermaw) refuse attacks until
        // then; a neutral creature with no reputation faction (a wolf, a bat) stays attackable
        printf("\n== Neutral NPCs ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_neutral.w3d");
        GAP_HARNESS(h); h.party = false;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_neutral.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        int repNeutral = 0, noRep = 0, friendlyHit = 0;
        bool atWarChecked = false, flagsChecked = false;
        for (const CreatureTemplate& ct : data.creatures) {
            if (repNeutral >= 6 && noRep >= 6 && friendlyHit >= 3) break;
            const bool neutral = data.attackable(ct.faction, p->faction) && !data.hostile(ct.faction, p->faction);
            const bool friendly = !data.attackable(ct.faction, p->faction);
            if (!neutral && !(friendly && (ct.npcFlags & 3) && friendlyHit < 3)) continue;
            Entity* n = w.summonCreature(ct.entry, p->x + 5, p->y, p->z, 0, 60000, h.now);
            if (!n) continue;
            if (n->unitFlags & (0x2u | 0x80u | 0x100u | 0x10000u | 0x100000u | 0x02000000u)) { w.despawnSummon(*n, h.now); continue; }
            const int r = w.repReaction(*n);
            if (neutral && r == 3 && repNeutral < 6) {   // neutral standing with a reputation faction
                ++repNeutral;
                CHECK(!w.repAtWar(*n) && !w.canAttack(*p, *n) && !w.canAttack(*n, *p),
                      "a neutral reputation NPC (%u) is not attackable without At War", ct.entry);
                if (!atWarChecked) {   // tick At War for its faction: now it can be fought, both ways
                    const FactionTpl* t = data.factionTpl(n->faction);
                    const FactionEntryInfo* fe = t ? data.factionEntry(t->faction) : nullptr;
                    if (fe && fe->repListId >= 0 && fe->repListId < (int)w.rep.size()) {
                        auto& s = w.rep[(size_t)fe->repListId];
                        const uint8_t was = s.flags; const bool known = s.known;
                        s.known = true; s.flags |= 0x02;   // FACTION_FLAG_AT_WAR
                        CHECK(w.repAtWar(*n) && w.canAttack(*p, *n) && w.canAttack(*n, *p),
                              "with At War ticked the same NPC (%u) is attackable", ct.entry);
                        s.flags = was; s.known = known;
                        atWarChecked = true;
                    }
                }
            } else if (neutral && r < 0 && noRep < 6) {   // no reputation faction: an ordinary neutral mob
                ++noRep;
                CHECK(w.canAttack(*p, *n), "a neutral creature with no reputation faction (%u) stays attackable", ct.entry);
                if (!flagsChecked) {   // IsTargetableBy's harmful flags refuse the attack (MOD_UNATTACKABLE, NOT_ATTACKABLE_1)
                    n->unitFlags |= 0x10000u;
                    CHECK(!w.canAttack(*p, *n), "UNIT_FLAG_NON_ATTACKABLE_2 refuses the attack (%u)", ct.entry);
                    n->unitFlags &= ~0x10000u; n->unitFlags |= 0x80u;
                    CHECK(!w.canAttack(*p, *n), "UNIT_FLAG_NOT_ATTACKABLE_1 refuses the attack (%u)", ct.entry);
                    n->unitFlags &= ~0x80u;
                    flagsChecked = true;
                }
            } else if (friendly && (ct.npcFlags & 3) && (r < 0 || r >= 4) && friendlyHit < 3) {
                ++friendlyHit;
                CHECK(!w.canAttack(*p, *n), "a friendly quest giver (%u) is not attackable", ct.entry);
            }
            w.despawnSummon(*n, h.now);
        }
        CHECK(repNeutral > 0 && atWarChecked, "neutral reputation NPCs checked: %d, At War checked: %d", repNeutral, (int)atWarChecked);
        CHECK(noRep > 0 && flagsChecked, "neutral no-reputation creatures checked: %d, unit flags checked: %d", noRep, (int)flagsChecked);
    }
    {   // spawn spells: UNIT_FLAG_SPAWNING until the SPAWN effect lands
        printf("\n== Spawn spells ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_spawn.w3d");
        GAP_HARNESS(h); h.party = false;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_spawn.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        int n = 0;
        for (const auto& [entry, spell] : data.creatureSpawnSpells) {
            if (n >= 6) break;
            const SpellInfo* si = data.spellInfo(spell);
            if (!si) continue;
            Entity* c = w.summonCreature(entry, p->x + 6, p->y, p->z, 0, 60000, h.now);
            if (!c) continue;
            ++n;
            const int32_t castMs = data.castTimeMs(*si, c->level);
            const bool during = (c->unitFlags & 0x2u) != 0;
            h.run((uint32_t)std::max(0, castMs) + 600);
            CHECK((castMs <= 0 || during) && !(c->unitFlags & 0x2u), "%u (spawn spell %u, %d ms): spawning while it casts (%d), then not (flags %x)", entry, spell, castMs, (int)during, c->unitFlags);
            w.despawnSummon(*c, h.now);
        }
        CHECK(n > 0, "spawn-spell creatures tried: %d", n);
    }
    {   // creatures' procs: Lightning Shield hit back, Thrash's extra attacks
        printf("\n== Creature procs ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_procs.w3d");
        GAP_HARNESS(h); h.party = false;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_procs.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        uint32_t entry = 0;
        for (const CreatureTemplate& ct : data.creatures) if (!entry && ct.minLevel >= 10 && ct.minLevel <= 15 && ct.creatureType == 7 && data.hostile(ct.faction, p->faction)) entry = ct.entry;
        int lsHits = 0, swings = 0, thrashes = 0;
        if (entry && data.spellInfo(324) && data.spellInfo(26545)) {
            Entity* c = w.summonCreature(entry, p->x + 2, p->y, p->z, 0, 600000, h.now);
            if (c) {
                c->maxHp = c->hp = 100000; c->reactState = 0; c->victim = 0;
                // the shield's damage spell rolls the spell hit table like any cast: a level ~11
                // creature's proc against a level 60 player lands only at the 22 % floor, so its
                // three charges usually all resist and the check measured the level gap, not the
                // proc. Fight it at its own level, where the proc lands as it does in game.
                p->level = c->level; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
                w.castSpell(*c, 324, c->guid, nullptr, h.now, true, 0); h.run(50);
                const bool on = w.hasAura(*c, 324);
                h.session.setSink([&](uint16_t op, const Bytes& b) {   // SMSG_SPELLNONMELEEDAMAGELOG 0x250: who was hit by which spell
                    if (op == 0x250 && b.size() >= 20) { uint32_t sp; memcpy(&sp, b.data() + 16, 4); if (sp == 26545 || sp == 26364) ++lsHits; }
                    h.gs.handle(op, b, h.now); });
                p->o = std::atan2(c->y - p->y, c->x - p->x);   // face it: #204 holds swings at a target behind the player, and no client here turns
                w.startAttack(*p, c->guid, h.now);
                const int32_t hp0 = p->hp;
                for (int i = 0; i < 12; ++i) { h.run(500); c->hp = c->maxHp; }
                CHECK(on && p->hp < hp0, "a creature's Lightning Shield hurts who hits it (on %d, %d damage, %d logs; entry %u faction %u rep %d atWar %d canAttack %d)",
                      (int)on, hp0 - p->hp, lsHits, entry, c->faction, w.repReaction(*c), (int)w.repAtWar(*c), (int)w.canAttack(*p, *c));
                p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
                w.despawnSummon(*c, h.now);
            }
        }
        if (entry && data.spellInfo(8876) && data.spellInfo(3391)) {
            Entity* c = w.summonCreature(entry, p->x + 2, p->y, p->z, 0, 600000, h.now);
            if (c) {
                const uint8_t trc = w.castSpell(*c, 8876, c->guid, nullptr, h.now, true, 0); h.run(50); (void)trc;
                h.session.setSink([&](uint16_t op, const Bytes& b) {   // SMSG_ATTACKERSTATEUPDATE 0x14A from the creature
                    if (op == 0x14A) ++swings;
                    if (op == 0x2F2 || op == 0x250) { if (b.size() >= 20) { uint32_t sp; memcpy(&sp, b.data() + 16, 4); thrashes += sp == 3391; } }
                    h.gs.handle(op, b, h.now); });
                w.startAttack(*c, p->guid, h.now);
                w.startAttack(*p, 0, h.now); p->victim = 0;
                uint8_t prevX = 0;
                for (int i = 0; i < 400; ++i) { h.run(50); p->hp = (int32_t)p->maxHp; if (c->extraAtk && !prevX) ++thrashes; prevX = c->extraAtk; }
                CHECK(w.hasAura(*c, 8876) && thrashes > 0, "Thrash on a creature gives it extra swings (%d in 20 s, %d swings logged)", thrashes, swings);
                w.despawnSummon(*c, h.now);
            }
        }
    }
    {   // talents' triggered effects (the "not audited line by line" list): the proc gives the right spell to the right unit
        printf("\n== Talent procs ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_talents.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Talents"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_talents.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        uint32_t entry = 0;
        for (const CreatureTemplate& ct : data.creatures) if (!entry && ct.minLevel >= 50 && ct.minLevel <= 60 && ct.creatureType == 7 && data.hostile(ct.faction, p->faction)) entry = ct.entry;
        Entity* mob = entry ? w.summonCreature(entry, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        if (mob) { mob->reactState = 0; mob->victim = 0; mob->maxHp = mob->hp = 1000000; }
        auto give = [&](uint32_t id) { if (const SpellInfo* si = data.spellInfo(id)) for (int k = 0; k < 3; ++k) if (si->effect[k] == 6) w.applyEffectForTest(*p, *si, k, p, h.now); };
        auto take = [&](uint32_t id) { w.removeSpellAura(*p, id, 0); };
        // run the event up to n times; true when the spell 'want' lands on 'on' (and never on the other one)
        auto procs = [&](uint32_t talent, uint32_t want, Entity& on, Entity& other, uint32_t flags, uint32_t ex, const SpellInfo* sp, int n, bool actorIsMob = false) {
            if (!mob || !data.spellInfo(talent) || !data.spellInfo(want)) return -1;
            give(talent);
            int got = 0, wrong = 0;
            for (int i = 0; i < n && !got; ++i) {
                if (actorIsMob) w.procEventForTest(*p, mob, flags, ex, sp, 100, h.now);
                else w.procEventForTest(*p, mob, flags, ex, sp, 100, h.now);
                h.run(20);
                got += w.hasAura(on, want); wrong += w.hasAura(other, want);
                w.resetCooldownsForTest(*p);
            }
            take(talent); w.removeSpellAura(on, want, 0); w.removeSpellAura(other, want, 0);
            return wrong ? 0 : got;
        };
        if (mob) {
            int r;
            r = procs(15326, 15269, *mob, *p, 0x10000, 0x1, data.spellInfo(589), 300);   // Blackout: a shadow spell stuns the victim
            CHECK(r != 0, "Blackout: Shadow Word: Pain's hit stuns the victim (%d)", r);
            r = procs(11180, 12579, *mob, *p, 0x10000, 0x1, data.spellInfo(116), 300);   // Winter's Chill
            CHECK(r != 0, "Winter's Chill: Frostbolt's hit puts it on the victim (%d)", r);
            r = procs(30160, 30165, *p, *mob, 0x10000, 0x2, data.spellInfo(403), 50);   // Elemental Devastation: a spell crit, the melee crit buff on self
            CHECK(r != 0, "Elemental Devastation: a Lightning Bolt crit gives the buff (%d)", r);
            r = procs(12284, 5530, *mob, *p, 0x4, 0x1, nullptr, 400);   // Mace Specialization: a melee hit stuns
            CHECK(r != 0, "Mace Specialization: a melee hit can stun the victim (%d)", r);
            r = procs(20049, 20050, *p, *mob, 0x4, 0x2, nullptr, 50);   // Vengeance: a melee crit
            CHECK(r != 0, "Vengeance: a melee crit gives the damage buff (%d)", r);
            r = procs(14531, 14743, *p, *mob, 0x8, 0x2, nullptr, 50);   // Martyrdom: crit by a blow
            CHECK(r != 0, "Martyrdom: a melee crit taken gives Focused Casting (%d)", r);
            r = procs(14144, 14143, *p, *mob, 0x2, 0x0, nullptr, 50);   // Remorseless Attacks: a kill that gives XP
            CHECK(r != 0, "Remorseless Attacks: a kill gives the crit buff (%d)", r);
            r = procs(19184, 19185, *mob, *p, 0x200000, 0x1, data.spellInfo(13810), 200);   // Entrapment: Frost Trap's aura roots
            CHECK(r != 0, "Entrapment: Frost Trap roots the victim (%d)", r);
            // Unbridled Wrath / Shield Specialization: rage
            if (data.spellInfo(12322) && data.spellInfo(12964)) {
                give(12322); p->powerType = 1; p->power = 0; int got = 0;
                for (int i = 0; i < 300 && !got; ++i) { w.procEventForTest(*p, mob, 0x4, 0x1, nullptr, 100, h.now); h.run(20); got = p->power > 0; }
                take(12322);
                CHECK(got && p->power == 1, "Unbridled Wrath: a melee hit can give 1 rage (power %d)", p->power);
            }
            if (data.spellInfo(12298) && data.spellInfo(23602)) {
                give(12298); p->powerType = 1; p->power = 0; int got = 0;
                for (int i = 0; i < 300 && !got; ++i) { w.procEventForTest(*p, mob, 0x8, 0x40, nullptr, 100, h.now); h.run(20); got = p->power > 0; }
                take(12298);
                CHECK(got && p->power == 1, "Shield Specialization: a block can give 1 rage (power %d)", p->power);
            }
            // Blessing of Sanctuary / Holy Shield: a block hurts the attacker (PROC_TRIGGER_DAMAGE)
            for (uint32_t id : {20914u, 20925u}) {
                if (!data.spellInfo(id)) continue;
                give(id); const int32_t before = mob->hp; int got = 0;
                for (int i = 0; i < 20 && !got; ++i) { w.procEventForTest(*p, mob, 0x8, 0x40, nullptr, 100, h.now); h.run(20); got = mob->hp < before; }
                take(id);
                CHECK(got, "%s: a block hurts the attacker (%d)", id == 20914 ? "Blessing of Sanctuary" : "Holy Shield", before - mob->hp);
            }
        }
    }
    {   // Furor (a druid's form change) and Tactical Mastery (a warrior's stance change)
        printf("\n== Furor, Tactical Mastery ==\n");
        for (int cls : {11, 1}) {
            removeSave("/tmp/w3d_offline_spells/gaps_forms.w3d");
            GAP_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = cls == 11 ? "Furor" : "Tactics"; ci.race = cls == 11 ? 4 : 1; ci.cls = (uint8_t)cls;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_forms.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(500);
            Entity* p = w.player();
            p->level = 60; w.recalcStats(*p);
            if (cls == 11 && data.spellInfo(17061) && data.spellInfo(5487) && data.spellInfo(768)) {
                w.applyEffectForTest(*p, *data.spellInfo(17061), 0, p, h.now);   // Furor rank 5: always
                w.castSpell(*p, 5487, p->guid, nullptr, h.now, true, 0); h.run(200);
                CHECK(p->powerType == 1 && p->power == 10, "Furor: Bear Form starts with 10 rage (type %u, %d)", p->powerType, p->power);
                w.removeSpellAura(*p, 5487, 0); h.run(200);
                w.castSpell(*p, 768, p->guid, nullptr, h.now, true, 0); h.run(200);
                CHECK(p->powerType == 3 && p->power == 40, "Furor: Cat Form starts with 40 energy (type %u, %d)", p->powerType, p->power);
            }
            if (cls == 1 && data.spellInfo(12677) && data.spellInfo(71) && data.spellInfo(2458)) {
                w.applyEffectForTest(*p, *data.spellInfo(12677), 0, p, h.now);   // Tactical Mastery rank 3: 15 rage kept
                w.castSpell(*p, 2458, p->guid, nullptr, h.now, true, 0); h.run(200);
                p->power = 50;
                w.castSpell(*p, 71, p->guid, nullptr, h.now, true, 0); h.run(200);
                CHECK(p->power == 15, "Tactical Mastery 3: a stance change keeps 15 of 50 rage (%d)", p->power);
            }
        }
    }
    {   // Valthalak: the Brazier of Invocation (22057, Summon Various DND 27203) at his trigger in Upper Blackrock Spire
        printf("\n== Valthalak ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_valthalak.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Invoker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_valthalak.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 60; w.recalcStats(*p);
        for (const auto& [at, t] : data.areaTeleports)
            if (t.map == 229) { Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); h.run(1500); break; }
        p = w.player();
        const Spawn* trig = nullptr;
        for (const Spawn& sp : data.spawns) if (sp.entry == 16048 && sp.map == 229) trig = &sp;
        if (h.session.currentMapForTest() == 229 && trig && data.item(22057) && data.spellInfo(27203)) {
            w.setPosition(*p, trig->x + 3, trig->y, trig->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(1500);
            bool early = false;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 16042) early = true; }
            CHECK(!early, "no Valthalak before the brazier (his database spawn is SPAWN_FLAG_DISABLED)");
            w.addItemToPlayer(22057, 1, h.now); h.run(300);
            int idx = -1;
            const CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 22057) idx = i;
            const uint8_t rc = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            Entity* v = nullptr;
            for (int t = 0; t < 40 && !v; ++t) {
                p->hp = (int32_t)p->maxHp; h.run(250);
                for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == 16042) v = x; }
            }
            CHECK(rc == 0 && v, "the Brazier of Invocation calls Lord Valthalak (use %d, found %d)", rc, (int)(v != nullptr));
        }
    }
    {   // Dungeon Set 2: the Braziers of Beckoning call the ghosts (spell_script_target: each spell's trigger NPC, its EventAI summons)
        printf("\n== Dungeon Set 2 braziers ==\n");
        struct Ghost { uint32_t item, map, trigger, boss, boss2; const char* name; };
        const Ghost ghosts[] = {{22049, 229, 16044, 16080, 0, "Mor Grayhoof"}, {22050, 429, 16045, 16097, 0, "Isalien"},
                                {22051, 329, 16046, 16101, 16102, "Jarien and Sothos"}, {22052, 289, 16047, 16118, 0, "Kormok"},
                                {22056, 229, 16048, 16042, 0, "Lord Valthalak"}};
        for (const Ghost& gh : ghosts) {
            removeSave("/tmp/w3d_offline_spells/gaps_ds2.w3d");
            GAP_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Beckoner"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_ds2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(800);
            Entity* p = w.player(); p->level = 60; w.recalcStats(*p);
            for (const auto& [at, t] : data.areaTeleports)
                if (t.map == gh.map) { Writer tw; tw.u32(at); h.session.onClientPacket(0x0B4, tw.b, h.now); h.run(1500); break; }
            p = w.player();
            const Spawn* trig = nullptr;
            for (const Spawn& sp : data.spawns) if (sp.entry == gh.trigger && sp.map == gh.map) trig = &sp;
            CHECK(h.session.currentMapForTest() == gh.map && trig, "%s: in map %u by the trigger (%d)", gh.name, gh.map, trig != nullptr);
            if (h.session.currentMapForTest() != gh.map || !trig) continue;
            w.setPosition(*p, trig->x + 3, trig->y, trig->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(1500);
            auto found = [&](uint32_t e) { for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return true; } return false; };
            CHECK(!found(gh.boss), "%s: not there before the brazier", gh.name);
            w.addItemToPlayer(gh.item, 1, h.now); h.run(300);
            int idx = -1;
            const CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == gh.item) idx = i;
            const bool aliveBefore = p->alive();
            p->hp = (int32_t)p->maxHp; p->dead = false;
            const uint8_t rc = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            (void)aliveBefore;
            bool ok = false;
            for (int t = 0; t < 60 && !ok; ++t) { p->hp = (int32_t)p->maxHp; h.run(250); ok = found(gh.boss) && (!gh.boss2 || found(gh.boss2)); }
            CHECK(rc == 0 && ok, "the Brazier of Beckoning calls %s (use %d, found %d %d)", gh.name, rc, (int)found(gh.boss), gh.boss2 ? (int)found(gh.boss2) : -1);
        }
    }
    {   // Bodley (Dungeon Set 2) is a ghost: invisible (27614, type 5) until the Extra-Dimensional Ghost Revealer (27616)
        printf("\n== Bodley and the Ghost Revealer ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_bodley.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Seer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_bodley.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 60; w.recalcStats(*p);
        const Spawn* bs = nullptr;
        for (const Spawn& sp : data.spawns) if (sp.entry == 16033 && sp.map == 0) bs = &sp;
        CHECK(bs != nullptr, "Bodley is spawned");
        if (bs) {
            w.setPosition(*p, bs->x + 3, bs->y, bs->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(2000);
            Entity* b = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->entry == 16033) b = x; }
            CHECK(b && b->hidden, "unseen without the Revealer");
            w.addItemToPlayer(22115, 1, h.now); h.run(300);
            int idx = -1;
            const CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 22115) idx = i;
            const uint8_t rc = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            h.run(1500);
            CHECK(rc == 0 && b && !b->hidden, "the Extra-Dimensional Ghost Revealer shows him (use %d)", rc);
        }
        const Spawn* ms = nullptr;   // the Caer Darrow ghosts (17622, type 4): seen with the Spectral Essence equipped (17623)
        for (const Spawn& sp : data.spawns) if (sp.entry == 11278 && sp.map == 0) ms = &sp;
        if (ms) {
            w.setPosition(*p, ms->x + 3, ms->y, ms->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(2000);
            Entity* m = nullptr;
            for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->entry == 11278) m = x; }
            CHECK(m && m->hidden, "Magnus Frostwake unseen without the Spectral Essence");
            w.addItemToPlayer(13544, 1, h.now); h.run(300);
            int idx = -1;
            const CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 13544) idx = i;
            int changed[2] = {-1, -1}; if (idx >= 0) w.equipFromBag(idx, changed);
            h.run(1500);
            CHECK(m && !m->hidden, "the Spectral Essence shows him");
        }
    }
    {   // Pet::LearnPetPassives: a tamed wolf keeps its family's passive (Tamed Pet Passive 8875), which Unleashed Fury raises
        printf("\n== Hunter pet family passives ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_petpass.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Packlead"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_petpass.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 10; w.recalcStats(*p);
        Entity* beast = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {
            const CreatureExtra* x = data.extraOf(ct.entry);
            if (beast || !x || x->family != 1 || ct.minLevel > 8 || ct.rank) continue;   // (a wolf)
            beast = w.summonCreature(ct.entry, p->x + 3, p->y, p->z, 0, 0, h.now);
            if (beast) beast->summoned = false;
        }
        if (beast) {
            w.tamePet(*p, *beast, h.now); h.run(500);
            Entity* pet = w.petOf(*p);
            CHECK(pet && w.hasAuraFrom(*pet, 8875), "the wolf has Tamed Pet Passive (8875)");
        }
    }
    {   // feared / confused creatures: vMaNGOS FleeingMovementGenerator / ConfusedMovementGenerator
        printf("\n== Fear and confusion movement ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_fear.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Terror"; ci.race = 1; ci.cls = 9;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_fear.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 60; w.recalcStats(*p);
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        Entity* c = data.creature(6) ? w.summonCreature(6, p->x - 3, p->y + 6, p->z, 0, 600000, h.now) : nullptr;
        if (m && c) {
            m->level = c->level = 60; m->reactState = c->reactState = 0;
            const float mx = m->x, my = m->y, cx = c->x, cy = c->y;
            w.castSpell(*p, 5782, m->guid, nullptr, h.now, true, 0);   // Fear
            w.castSpell(*p, 118, c->guid, nullptr, h.now, true, 0);    // Polymorph
            float far = 0, cfar = 0;
            for (int i = 0; i < 20; ++i) {
                h.run(250);
                far = std::max(far, std::hypot(m->x - mx, m->y - my));
                cfar = std::max(cfar, std::hypot(c->x - cx, c->y - cy));
            }
            CHECK(far > 8.0f, "the feared one runs out of the quiet range (%.1f yd from where it stood)", far);
            CHECK(cfar > 0.3f && cfar <= 4.5f, "the confused one wanders within 4 yd of its spot (%.1f yd)", cfar);
        }
    }
    {   // per-item soulbound state: bind on equip / use (Item::SetBinding), refused by the mail and the auction house
        printf("\n== Soulbound by wearing ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_bound.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Binder"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_bound.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 60; w.recalcStats(*p);
        uint32_t boe = 0;   // a bind-on-equip cloak a warrior can wear
        for (const auto& kv : data.itemStats)
            if (kv.second.bonding == 2) if (const ItemTemplate* t = data.item(kv.first); t && t->inventoryType == 16 && t->requiredLevel <= 60 && !w.canEquip(kv.first)) { boe = kv.first; break; }
        CHECK(boe != 0, "a bind-on-equip cloak");
        if (boe) {
            w.addItemToPlayer(boe, 1, h.now); w.addItemToPlayer(boe, 1, h.now);
            int idx = -1;
            for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == boe) { idx = i; break; }
            CHECK(idx >= 0 && !w.itemBound(boe, w.playerProfile().bag[idx].flags), "in the bag, not yet bound");
            int changed[2] = {-1, -1};
            const int er = idx >= 0 ? w.equipFromBag(idx, changed) : -1;
            CHECK(er == 0 && (w.playerProfile().equipBound & (1u << 14)), "worn, it is soulbound (equip %d)", er);
            CHECK(w.unequipToBag(14) == 0, "taken off again");
            int bound = 0, free_ = 0;
            for (int i = 0; i < w.playerProfile().bagCount; ++i)
                if (w.playerProfile().bag[i].entry == boe) (w.itemBound(boe, w.playerProfile().bag[i].flags) ? bound : free_)++;
            CHECK(bound == 1 && free_ == 1, "the worn one stays soulbound in the bag, the other does not (%d / %d)", bound, free_);
            OfflineSaveData sd; sd.rosterCount = 1; sd.roster[0] = w.playerProfile(); sd.roster[0].used = true; sd.roster[0].equipBound = 0x4000; sd.player = sd.roster[0];
            OfflineSaveData back; std::string serr;
            const bool rt = saveOffline("/tmp/w3d_offline_spells/gaps_bound_rt.w3d", sd, serr) && loadOffline("/tmp/w3d_offline_spells/gaps_bound_rt.w3d", back, serr);
            CHECK(rt && back.roster[0].equipBound == 0x4000, "the worn items' soulbound marks are saved (%s)", serr.c_str());
        }
    }
    {   // creature_movement wander_distance (WPWD): random moves round the point during its wait
        printf("\n== Waypoint wander ==\n");
        int withWander = 0;
        for (auto* m : {&data.waypointsByGuid, &data.waypointsByEntry, &data.waypointsSpecial})
            for (auto& kv : *m) for (const WaypointNode& n : kv.second) if (n.wander > 0) ++withWander;
        CHECK(withWander > 50, "waypoints with a wander distance are in the pack (%d)", withWander);
    }
    {   // stealthed creatures (Unit::CanDetectStealthOf, player detector): 21 yd + 1.5 a level of difference, 9 less behind
        printf("\n== Stealthed creatures are hidden until detected ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_stealth.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Watcher"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_stealth.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 60; w.recalcStats(*p);
        Entity* m = data.creature(6) ? w.summonCreature(6, p->x + 25, p->y, p->z, 3.14f, 600000, h.now) : nullptr;
        CHECK(m != nullptr, "a creature to stealth");
        if (m) {
            m->level = 60; m->reactState = 0;
            w.castSpell(*m, 1784, m->guid, nullptr, h.now, true, 0);   // Stealth
            const float cx = m->x, cy = m->y, cz = m->z;
            auto at = [&](float dx, float o) { w.setPosition(*p, cx - dx, cy, cz, o); h.gs.mover.reset(p->x, p->y, p->z, o, h.now); h.run(1200); };
            at(25, 0); CHECK(m->hidden, "unseen at 25 yd in front");
            at(15, 0); CHECK(!m->hidden, "seen at 15 yd in front");
            at(15, 3.14f); CHECK(m->hidden, "unseen at 15 yd behind the player");
            at(1, 3.14f); CHECK(!m->hidden, "always seen within 1.5 yd");
        }
    }
    {   // the Deeprun Tram quests: Monty's Deeprun Rat Roundup (6661) and Me Brother, Nipsy (6662)
        printf("\n== Deeprun Tram quests ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_tram.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Ratcatcher"; ci.race = 3; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_tram.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 20; w.recalcStats(*p);
        CHECK(data.questIndex.count(6661) && data.questIndex.count(6662), "both quests are in the pack");
        Writer tw; tw.u32(2173); h.session.onClientPacket(0x0B4, tw.b, h.now); h.run(1500);   // the Stormwind entrance
        p = w.player();
        auto find = [&](uint32_t e) -> Entity* { for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; } return nullptr; };
        auto go = [&](Entity* t) { if (t) { w.setPosition(*p, t->x + 1.5f, t->y, t->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(800); } };
        CHECK(h.session.mapId() == 369, "in the tram (map %u)", h.session.mapId());
        Entity* monty = nullptr;
        for (int t = 0; t < 4 && !monty; ++t) { monty = find(12997); if (!monty) { const Spawn* sp = nullptr; for (const Spawn& s2 : data.spawns) if (s2.entry == 12997 && s2.map == 369) sp = &s2; if (sp) { w.setPosition(*p, sp->x + 2, sp->y, sp->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(1000); } } }
        CHECK(monty != nullptr, "Monty is there");
        if (monty && data.questIndex.count(6661)) {
            go(monty);
            const auto offered = w.questsOfferedBy(12997, false);
            CHECK(std::find(offered.begin(), offered.end(), 6661u) != offered.end(), "Monty offers Deeprun Rat Roundup");
            CHECK(w.acceptQuest(6661, h.now), "accepted");
            h.run(300);
            CHECK(w.countPlayerItem(17117) == 1, "with the Rat Catcher's Flute (%u)", w.countPlayerItem(17117));
            int caught = 0;
            for (int n = 0; n < 12 && w.questKillProgress(6661) < 5; ++n) {
                Entity* rat = find(13016);
                if (!rat) { h.run(2000); continue; }
                go(rat);
                int idx = -1;
                const CharacterProfile& pr = w.playerProfile();
                for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == 17117) idx = i;
                const uint8_t rc = idx >= 0 ? w.useItem(idx, rat->guid, h.now) : 255;
                h.run(3000);
                caught += rc == 0 && rat->entry == 13017;
                w.resetCooldownsForTest(*p);
            }
            CHECK(w.questKillProgress(6661) >= 5 && w.questComplete(6661), "five rats follow the flute (%d, progress %d)", caught, w.questKillProgress(6661));
            go(monty);
            const int r = w.turnInQuest(6661, 0, h.now);
            if (r == 0) w.questRewarded(6661, monty->guid, h.now);
            h.run(9000);
            CHECK(r == 0 && w.questDone(6661), "handed in to Monty (%d)", r);
            const auto next = w.questsOfferedBy(12997, false);
            CHECK(std::find(next.begin(), next.end(), 6662u) != next.end() && w.acceptQuest(6662, h.now), "then Me Brother, Nipsy");
            Entity* nipsy = find(13018);
            if (!nipsy) for (const Spawn& s2 : data.spawns) if (s2.entry == 13018 && s2.map == 369) { w.setPosition(*p, s2.x + 2, s2.y, s2.z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(1500); nipsy = find(13018); }
            const auto ends = w.questsEndedBy(13018, false);
            CHECK(nipsy && std::find(ends.begin(), ends.end(), 6662u) != ends.end() && w.turnInQuest(6662, 0, h.now) == 0, "Nipsy takes it");
        }
    }
    {   // the database's traps (GameObject::Update, TRAP) and fishing holes: spawned at last
        printf("\n== Database traps ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_traps.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Firewalker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_traps.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 30; w.recalcStats(*p);
        int traps = 0, schools = 0;
        for (const GoSpawn& sp : data.goSpawns) if (const GoTemplate* t = data.gameObject(sp.entry)) { traps += t->type == 6; schools += t->type == 25; }
        CHECK(traps > 3000 && schools > 1000, "traps and fishing schools are spawned (%d / %d)", traps, schools);
        auto goTo = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(x, y, z, 0, h.now); h.run(600); };
        const GoSpawn* fire = nullptr;   // a campfire's flames (Campfire 2061: radius 2, Flames 7897, every 3 s)
        for (const GoSpawn& sp : data.goSpawns) if (sp.entry == 2061 && sp.map == 0 && (!fire || std::hypot(sp.x - p->x, sp.y - p->y) < std::hypot(fire->x - p->x, fire->y - p->y))) fire = &sp;
        CHECK(fire != nullptr, "a campfire in the Eastern Kingdoms");
        if (fire) {
            goTo(fire->x + 20, fire->y, fire->z);
            p->hp = p->maxHp;
            Entity* trap = nullptr;
            for (int i = 0; i < kMaxGameObjects; ++i) if (Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); g && g->entry == 2061 && std::hypot(g->x - fire->x, g->y - fire->y) < 0.1f) trap = g;
            CHECK(trap && trap->hidden, "the flames are there, unseen by the client");
            h.run(4000);
            const int32_t away = p->hp;
            goTo(fire->x, fire->y, fire->z);
            p->hp = p->maxHp;
            h.run(3500);
            CHECK(away == p->maxHp, "no burn 20 yd away (%d / %d)", away, p->maxHp);
            CHECK(p->hp < p->maxHp, "standing in the campfire burns (%d / %d)", p->hp, p->maxHp);
        }
    }
    {   // a linked trap (GameObject::TriggerLinkedGameObject): the Serpentbloom (13891) springs its snake (trap 19535)
        removeSave("/tmp/w3d_offline_spells/gaps_traps2.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Snakebit"; ci.race = 6; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_traps2.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 30; w.recalcStats(*p);
        auto goTo = [&](float x, float y, float z) { w.setPosition(*p, x, y, z, 0); h.gs.mover.reset(x, y, z, 0, h.now); h.run(600); };
        const GoSpawn* bloom = nullptr;
        for (const GoSpawn& sp : data.goSpawns)
            if (sp.entry == 13891 && sp.map == h.session.mapId())
                for (const GoSpawn& tp : data.goSpawns) if (tp.entry == 19535 && tp.map == sp.map && std::hypot(tp.x - sp.x, tp.y - sp.y) < 0.5f) bloom = &sp;
        if (bloom) {
            goTo(bloom->x + 1, bloom->y, bloom->z);
            Entity* chest = nullptr;
            for (int i = 0; i < kMaxGameObjects; ++i) if (Entity* g = const_cast<Entity*>(w.gameObjectAt(i)); g && g->entry == 13891 && std::hypot(g->x - bloom->x, g->y - bloom->y) < 0.1f) chest = g;
            auto snakes = [&] { int n = 0; for (int i = 0; i < kMaxEntities; ++i) if (Entity* x = w.byIndex(i); x && x->used && x->alive() && x->entry == 3680) ++n; return n; };
            const int before = snakes();
            if (chest) w.triggerLinkedTrap(*chest, *p, h.now);
            h.run(500);
            CHECK(chest && snakes() == before + 1, "the Serpentbloom springs its snake (%d -> %d)", before, snakes());
        } else printf("(no Serpentbloom on map %u)\n", h.session.mapId());
    }
    {   // issue #209, reporter's actual case: an Undead (Neutral with Orgrimmar at creation) in
        // Orgrimmar and at the Crossroads. Horde city/town NPCs must refuse melee and harmful spells
        // without At War, exactly like the neutral-reputation NPCs above; a plain neutral wolf must not.
        printf("\n== Neutral NPCs: Undead vs Orgrimmar / Crossroads ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_neutral_undead.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Forsaken"; ci.race = 5; ci.cls = 9;   // undead warlock
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_neutral_undead.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp; p->power = (int32_t)p->maxPower;
        w.learnSpell(686, false);   // Shadow Bolt rank 1
        auto byName = [&](const char* name) -> const CreatureTemplate* {
            for (const CreatureTemplate& ct : data.creatures) if (ct.name == name) return &ct;
            return nullptr;
        };
        const char* cases[] = {"Orgrimmar Grunt", "Sergra Darkthorn", "Mankrik", "Thork",
                               "Undercity Guardian", "Booty Bay Bruiser"};
        int checked = 0;
        for (const char* name : cases) {
            const CreatureTemplate* ct = byName(name);
            if (!ct) { printf("  (no template named \"%s\" in this pack)\n", name); continue; }
            Entity* n = w.summonCreature(ct->entry, p->x + 3, p->y, p->z, 0, 60000, h.now);
            if (!n) { printf("  (summon failed for %u \"%s\")\n", ct->entry, name); continue; }
            ++checked;
            n->maxHp = n->hp = 100000;
            const FactionTpl* t = data.factionTpl(n->faction);
            const FactionEntryInfo* fe = t ? data.factionEntry(t->faction) : nullptr;
            const bool ca = w.canAttack(*p, *n), caRev = w.canAttack(*n, *p);
            p->o = std::atan2(n->y - p->y, n->x - p->x);
            const bool melee = w.startAttack(*p, n->guid, h.now);
            const uint64_t victim = p->victim;
            h.run(2500);
            const int32_t afterMelee = n->hp;
            w.startAttack(*p, 0, h.now); p->victim = 0;
            p->power = (int32_t)p->maxPower;
            const uint8_t castRc = w.castSpell(*p, 686, n->guid, nullptr, h.now);
            h.run(3000);
            const int32_t afterSpell = n->hp;
            printf("  %u \"%s\" factionTpl %u faction %u \"%s\" repList %d repReaction %d atWar %d canAttack %d/%d melee %d victim %d hp %d castRc %u hp %d unitFlags %x npcFlags %u\n",
                   ct->entry, name, n->faction, t ? t->faction : 0, fe ? fe->name.c_str() : "-",
                   fe ? fe->repListId : -99, w.repReaction(*n), (int)w.repAtWar(*n), (int)ca, (int)caRev,
                   (int)melee, (int)(victim == n->guid), afterMelee, castRc, afterSpell, n->unitFlags, n->npcFlags);
            CHECK(!ca && !caRev && !melee && victim != n->guid && castRc != 0 && afterMelee == 100000 && afterSpell == 100000,
                  "Undead vs %s (%u): attacks refuse (canAttack %d, melee hp %d, spell hp %d)",
                  name, ct->entry, (int)ca, afterMelee, afterSpell);
            w.despawnSummon(*n, h.now);
            p->hp = (int32_t)p->maxHp; p->victim = 0;
            h.run(100);
        }
        CHECK(checked >= 4, "named Horde/Booty Bay NPCs checked: %d", checked);
        // control: an ordinary neutral wolf (no reputation faction) stays attackable
        const CreatureTemplate* wolf = nullptr;
        for (const CreatureTemplate& ct : data.creatures)
            if (ct.name.find("Wolf") != std::string::npos && !ct.npcFlags &&
                data.attackable(ct.faction, p->faction) && !data.hostile(ct.faction, p->faction)) { wolf = &ct; break; }
        if (wolf) {
            Entity* n = w.summonCreature(wolf->entry, p->x + 3, p->y, p->z, 0, 60000, h.now);
            if (n) {
                n->maxHp = n->hp = 100000;
                printf("  control %u \"%s\" factionTpl %u repReaction %d canAttack %d\n",
                       wolf->entry, wolf->name.c_str(), n->faction, w.repReaction(*n), (int)w.canAttack(*p, *n));
                CHECK(w.repReaction(*n) < 0 && w.canAttack(*p, *n),
                      "a neutral wolf (%u) stays attackable for the Undead", wolf->entry);
                w.despawnSummon(*n, h.now);
            }
        } else printf("  (no neutral wolf template in this pack)\n");
        // sweep: every template whose faction is a Horde city / the Horde itself (a generic-template
        // hole, e.g. a Crossroads NPC on a no-reputation Horde template, would show here)
        int hordeTotal = 0, hordeAttackable = 0;
        for (const CreatureTemplate& ct : data.creatures) {
            const FactionTpl* t = data.factionTpl(ct.faction);
            const FactionEntryInfo* fe = t ? data.factionEntry(t->faction) : nullptr;
            if (!fe || !(fe->id == 76 || fe->id == 68 || fe->id == 81 || fe->id == 530 || fe->id == 67)) continue;
            ++hordeTotal;
            Entity e; e.used = true; e.objType = 3; e.entry = ct.entry; e.faction = ct.faction;
            e.guid = 0xF130000000000000ULL + ct.entry; e.hp = e.maxHp = 1000; e.npcFlags = ct.npcFlags;
            if (w.canAttack(*p, e)) ++hordeAttackable;
        }
        CHECK(hordeTotal > 0 && hordeAttackable == 0,
              "no Horde-faction NPC is attackable by the Undead (%d of %d)", hordeAttackable, hordeTotal);
    }
    {   // partial resists / spell hit / Mind Control (vMaNGOS GetLevelForTarget, CalculateDamageAbsorbAndResist,
        // MagicSpellHitChance, Spell::CheckCast charm rules, SpellAuraHolder::CalculateHeartBeat)
        printf("\n== Boss spell rolls and Mind Control rules ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_mc.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Controller"; ci.race = 1; ci.cls = 5;   // priest
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_mc.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        Entity* boss = data.creature(6) ? w.summonCreature(6, p->x + 8, p->y, p->z, 0, 600000, h.now) : nullptr;
        const SpellInfo* fireball = data.spellInfo(133);
        CHECK(boss && fireball, "a stand-in boss and Fireball");
        if (boss && fireball) {
            p->level = 63; boss->level = 63; boss->rank = 3; boss->reactState = 0;
            // a rank-3 boss counts at opponent + 3, not its template level: 94 - 11 = 83 for us,
            // and its own spells meet a target three levels under it (the 99 cap)
            const float ours = w.magicSpellHitChance(*p, *fireball, *boss);
            const float theirs = w.magicSpellHitChance(*boss, *fireball, *p);
            CHECK(ours > 82.5f && ours < 83.5f, "spell hit on a world boss is 83%% at even template level (%.1f)", ours);
            CHECK(theirs > 98.5f, "a world boss's spells land at the 99%% cap (%.1f)", theirs);
            // innate resistance reads the same levels: 8 x 3 x 63/63 = 24 resist, x 0.15/63
            const float innate = w.spellResistChance(*p, *boss, 2, true);
            CHECK(innate > 0.04f && innate < 0.07f, "a boss has innate resistance against an even-level caster (%.3f)", innate);
            boss->rank = 0;
            CHECK(w.spellResistChance(*p, *boss, 2, true) == 0.0f, "the same creature unranked has none");
            // vulnerability amplifies even a binary spell (Frost Nova's root makes it binary):
            // Curse of Elements takes frost resistance negative, and the partial-resist roll
            // then adds damage instead of the binary gate skipping it altogether
            boss->level = 60; p->level = 60;
            boss->maxHp = boss->hp = 1000000;
            if (const SpellInfo* coe = data.spellInfo(1490))
                for (int k = 0; k < 3; ++k)
                    if (coe->effect[k] == 6) w.addEngineAura(*p, *boss, *coe, k, w.effectValue(*p, *coe, k, 0), h.now);
            w.recalcStats(*boss);
            CHECK(w.spellResistChance(*p, *boss, 4, false) < 0.0f, "Curse of Elements makes frost resistance negative (%.3f)",
                  w.spellResistChance(*p, *boss, 4, false));
            int32_t most = 0, least = 1 << 30;
            for (int i = 0; i < 200; ++i) {
                boss->hp = (int32_t)boss->maxHp;
                w.engineDamage(*p, *boss, 1000, 122, 4, h.now, 0, false);   // Frost Nova, binary
                const int32_t dealt = (int32_t)boss->maxHp - boss->hp;
                most = std::max(most, dealt); least = std::min(least, dealt);
            }
            CHECK(most > 1000 && least >= 1000, "vulnerability amplifies a binary spell and never resists it (%d..%d of 1000)", least, most);
            boss->despawnMs = h.now + 1; h.run(300);
        }
        // Mind Control: the level cap, one charm at a time, the heartbeat break, end threat
        Entity* mc = nullptr;
        for (const CreatureTemplate& ct : data.creatures)
            if (!mc && ct.minLevel <= 5 && !ct.rank) {
                mc = w.summonCreature(ct.entry, p->x + 8, p->y, p->z, 0, 600000, h.now);
                if (mc && !w.hostileTowards(*mc, *p)) { mc->despawnMs = h.now + 1; mc = nullptr; }
            }
        const SpellInfo* mcSpell = data.spellInfo(605);
        CHECK(mc && mcSpell, "a mind to control");
        if (mc && mcSpell) {
            int32_t cap = 0;
            for (int k = 0; k < 3; ++k) if (mcSpell->aura[k] == 2) cap = w.effectValue(*p, *mcSpell, k, 0);
            CHECK(cap > 0, "Mind Control rank 1 has a level cap (%d)", cap);
            w.learnSpell(605, false);
            p->level = 60; p->powerType = 0; p->maxPower = 5000; p->power = 5000;
            p->maxHp = p->hp = 100000;
            mc->maxHp = mc->hp = 50000; mc->dmgMin = mc->dmgMax = 1;
            mc->level = (uint32_t)(cap + 5);
            const uint8_t high = w.castSpell(*p, 605, mc->guid, nullptr, h.now, false, 0);
            CHECK(high == 32 && !mc->charmedBy, "above the cap it is refused as too high level (%u)", high);
            mc->level = (uint32_t)std::max(1, cap - 2);
            uint8_t r = 0;
            for (int i = 0; i < 20 && mc->charmedBy != p->guid; ++i) {
                p->power = 5000;
                r = w.castSpell(*p, 605, mc->guid, nullptr, h.now, false, 0);
                h.run(300);
                if (mc->charmedBy != p->guid) { w.cancelSpellCast(*p, 35, h.now); h.run(1600); }
            }
            CHECK(r == 0 && mc->charmedBy == p->guid, "under the cap Mind Control takes it (%u)", r);
            // a second charm while holding one is refused (the channel is set aside by hand:
            // casting through it would break the first control before the check is reached)
            Entity* foe = w.summonCreature(mc->entry, p->x - 3, p->y, p->z, 0, 600000, h.now);
            if (foe) {
                foe->level = (uint32_t)std::max(1, cap - 2); foe->maxHp = foe->hp = 50000;
                w.resetCooldownsForTest(*p);
                w.spellState(*p).channelSpell = 0;
                p->power = 5000;
                const uint8_t again = w.castSpell(*p, 605, foe->guid, nullptr, h.now, false, 0);
                CHECK(again == 4 && !foe->charmedBy, "a second charm is refused: already have a charm (%u)", again);
                foe->despawnMs = h.now + 1;
            }
            // the PvE heartbeat: armed at apply, and a missed re-roll breaks the control
            EAura* held = nullptr;
            UnitSpellState& ms = w.spellState(*mc);
            for (int i = 0; i < ms.auraCount; ++i) if (ms.auras[i].spell == 605) held = &ms.auras[i];
            CHECK(held && held->heartbeatMs > h.now && held->heartbeatHit > 0.0f,
                  "the heartbeat re-roll is armed (hit %.1f%%)", held ? held->heartbeatHit : 0.0f);
            if (held) {
                held->heartbeatHit = 0.0f;   // a certain miss at the next heartbeat
                held->heartbeatMs = h.now + 1;
                h.run(600);
                CHECK(!mc->charmedBy && mc->victim == p->guid, "a missed heartbeat breaks Mind Control and it turns on us");
                CHECK(w.threatOf(*mc, p->guid) >= (int32_t)mc->maxHp,
                      "the freed creature holds threat equal to its whole health (%d of %u)",
                      w.threatOf(*mc, p->guid), mc->maxHp);
            }
            mc->despawnMs = h.now + 1; h.run(500);
        }
    }

    {   // DB script command 91 grid timers (vMaNGOS GridStates / GridCleanUpDelay): a creature a script
        // loaded into a resident grid stays for the grid's unload grace after the player leaves, then goes
        // with the grid; a disabled spawn so loaded does not come back by ordinary activation afterwards
        printf("\n== LOAD_CREATURE_SPAWN grid unload timer ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_grid91.w3d");
        const uint32_t oldDelay = g_realm.gridCleanUpDelayMs;
        g_realm.gridCleanUpDelayMs = 10000;   // (the conf clamps to 60000; the timer itself takes the value)
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Gridtimer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_grid91.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); g_realm.gridCleanUpDelayMs = oldDelay; return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        WorldData& mut = const_cast<WorldData&>(data);
        // 150 yd toward the centre of the player's own map grid: outside ordinary activation, inside the grid
        const float gridCenterX = (std::floor(p->x / 533.33333f) + 0.5f) * 533.33333f;
        const float tx = p->x + (p->x >= gridCenterX ? -150.0f : 150.0f), ty = p->y;
        uint32_t idx = UINT32_MAX;
        for (uint32_t i = 0; i < data.spawns.size(); ++i) {   // an unloaded spawn whose own cell is near the spot
            const Spawn& sp = data.spawns[i];
            if ((sp.map == 0xFFFF ? data.mapId : sp.map) != w.currentMap()) continue;
            if (i >= data.spawnExtra.size() || !data.creature(sp.entry)) continue;
            if (std::hypot(sp.x - tx, sp.y - ty) > 60.0f) continue;
            const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(sp.entry & 0xFFFFFF) << 24) | (uint64_t)(i + 1);
            if (!w.entity(guid)) { idx = i; break; }
        }
        CHECK(idx != UINT32_MAX, "an unloaded spawn near the grid-timer spot");
        if (idx != UINT32_MAX) {
            const Spawn oldSpawn = data.spawns[idx];
            const uint32_t dbGuid = data.spawnExtra[idx].guid;
            mut.spawns[idx].map = (uint16_t)w.currentMap();
            mut.spawns[idx].x = tx; mut.spawns[idx].y = ty; mut.spawns[idx].z = p->z;
            mut.spawns[idx].disabled = 1;   // SPAWN_FLAG_DISABLED: only a script loads it
            const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(data.spawns[idx].entry & 0xFFFFFF) << 24) | (uint64_t)(idx + 1);
            ScriptStep load; load.command = 91; load.datalong[0] = dbGuid;
            CHECK(!w.aiCommandForTest(load, p, nullptr, h.now) && w.entity(guid),
                  "command 91 loads a disabled spawn 150 yd away in the resident grid");
            if (Entity* c = w.entity(guid)) { c->faction = p->faction; c->hp = c->maxHp = 100000; }
            const float homeX = p->x, homeY = p->y, homeZ = p->z;
            p->x = tx + 1000.0f; p->y = ty + 1000.0f;   // far outside the grid and its near band
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            h.run(9000);
            CHECK(w.entity(guid) != nullptr,
                  "the script-loaded creature is still there 9 s after leaving (grid unload grace, not instant vanish)");
            h.run(4000);
            CHECK(w.entity(guid) == nullptr,
                  "and it unloads with its grid once the 10 s GridCleanUpDelay runs out");
            p->x = tx - 50.0f; p->y = ty; p->hp = (int32_t)p->maxHp; p->dead = false;
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            h.run(2000);
            CHECK(w.entity(guid) == nullptr,
                  "walking back does not resurrect the disabled spawn by ordinary activation");
            CHECK(!w.aiCommandForTest(load, p, nullptr, h.now) && w.entity(guid),
                  "command 91 loads it again");
            p->x = homeX; p->y = homeY; p->z = homeZ;
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            mut.spawns[idx] = oldSpawn;
        }
        g_realm.gridCleanUpDelayMs = oldDelay;
    }


    {   // VisitCircle's corner cut (CellImpl.h): 90 yd short of a grid corner both ways, the 100 yd
        // activation square reaches 10 yd into the diagonal grid, but only in its corner cells, which
        // the octagon cuts - so that grid does not load, while both edge neighbours do. At 30 yd short
        // the visit reaches cells of the diagonal grid outside the cut and it loads.
        printf("\n== Grid loading corner cut (VisitCircle) ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_gridcorner.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Cornercut"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_gridcorner.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        const float bx = (std::floor(p->x / 533.33333f) + 4.0f) * 533.33333f;   // a grid corner far from the start
        const float by = (std::floor(p->y / 533.33333f) + 4.0f) * 533.33333f;
        p->x = bx - 90.0f; p->y = by - 90.0f; p->hp = (int32_t)p->maxHp; p->dead = false;
        h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
        h.run(1500);
        CHECK(w.gridResidentAtForTest(bx - 10.0f, by - 10.0f), "the player's own grid is resident at the corner");
        CHECK(w.gridResidentAtForTest(bx + 10.0f, by - 90.0f) && w.gridResidentAtForTest(bx - 90.0f, by + 10.0f),
              "both edge-neighbour grids load");
        CHECK(!w.gridResidentAtForTest(bx + 10.0f, by + 10.0f),
              "the diagonal grid, touched only by the square's corner cells, does not load");
        p->x = bx - 30.0f; p->y = by - 30.0f;
        h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
        h.run(1500);
        CHECK(w.gridResidentAtForTest(bx + 10.0f, by + 10.0f),
              "30 yd from the corner the diagonal grid loads");
    }

    {   // script commands 51 sheath / 77 set fly / 54 server variable / 38 inst data64 (+ 21 / 53):
        // the last unhandled aiCommand rows. Sheath and fly reach the client (UNIT_FIELD_BYTES_2,
        // MOVEFLAG_FLYING), saved-variable conditions evaluate instead of counting as met, and a
        // guid stored by SET_INST_DATA64 is found by the instance-data target types.
        printf("\n== Script commands sheath / fly / variables / inst data64 ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_scriptcmds.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sheather"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_scriptcmds.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        Entity* g = data.creature(68) ? w.summonCreature(68, p->x + 4, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(g != nullptr, "a guard to sheath and fly");
        if (g) {
            const uint64_t gg = g->guid;
            auto cmd = [&](uint32_t command, uint32_t d0, uint32_t d1, uint32_t d2) {
                ScriptStep st; st.command = (uint16_t)command; st.datalong[0] = d0; st.datalong[1] = d1; st.datalong[2] = d2;
                return w.aiCommandForTest(st, w.entity(gg), nullptr, h.now);
            };
            h.run(500);
            const WorldObject* o = h.gs.objects.find(gg);
            CHECK(o && o->sheathState() == 1, "a fresh creature's sheath is melee on the client (field %u)",
                  o ? o->field(UF::UNIT_BYTES_2) : 99);
            cmd(51, 0, 0, 0); h.run(300);
            CHECK(w.entity(gg)->sheathState == 0 && o && o->sheathState() == 0,
                  "SET_SHEATH 0 sheathes it and the client field follows");
            cmd(51, 2, 0, 0); h.run(300);
            CHECK(w.entity(gg)->sheathState == 2 && o && o->sheathState() == 2, "SET_SHEATH 2 is ranged sheath");
            cmd(51, 7, 0, 0); h.run(300);
            CHECK(w.entity(gg)->sheathState == 2, "an out-of-range sheath state is ignored");
            cmd(51, 1, 0, 0);
            // set fly: the client is told (facing packet movement flags) and told again when it lands
            cmd(77, 1, 0, 0); h.run(900);
            CHECK(w.entity(gg)->scriptFly && o && (o->mv.flags & MoveFlag::Flying),
                  "SET_FLY 1: flying on the server and MOVEFLAG_FLYING on the client (flags %x)", o ? o->mv.flags : 0);
            cmd(77, 0, 0, 0); h.run(900);
            CHECK(!w.entity(gg)->scriptFly && o && !(o->mv.flags & MoveFlag::Flying), "SET_FLY 0 lands it on both sides");
            // server variable + saved-variable condition (type 11: index, value, 0 == / 1 >= / 2 <=)
            WorldData& mut = const_cast<WorldData&>(data);
            ConditionDef cd; cd.type = 11; cd.v[0] = 990001; cd.v[1] = 3; cd.v[2] = 0;
            mut.conditions[990101] = cd;
            CHECK(!w.conditionMet(990101, p, w.entity(gg)), "saved variable unset (0) does not meet == 3");
            cmd(54, 990001, 3, 0);
            CHECK(w.conditionMet(990101, p, w.entity(gg)), "SET_SERVER_VARIABLE 3 meets == 3");
            cd.v[2] = 1; cd.v[1] = 4; mut.conditions[990101] = cd;
            CHECK(!w.conditionMet(990101, p, w.entity(gg)), "3 does not meet >= 4");
            cd.v[2] = 2; mut.conditions[990101] = cd;
            CHECK(w.conditionMet(990101, p, w.entity(gg)), "3 meets <= 4");
            mut.conditions.erase(990101);
            // inst data64: raw value, then the source's guid, read back by target type 12
            cmd(38, 990002, 4242, 0);
            CHECK(w.instData64(990002) == 4242, "SET_INST_DATA64 raw stores the value");
            cmd(38, 990002, 0, 1);
            CHECK(w.instData64(990002) == gg, "SET_INST_DATA64 source-guid stores the source");
            Entity* found = w.aiTargetForTest(*p, nullptr, 12, 990002, 0);
            CHECK(found && found->guid == gg, "target type 12 finds the stored creature");
            // set active object / game event (no pack rows): keepFar pin, scripted event start/stop
            cmd(21, 1, 0, 0);
            CHECK(w.entity(gg)->keepFar, "SET_ACTIVE_OBJECT pins the creature in the world");
            cmd(21, 0, 0, 0);
            CHECK(!w.entity(gg)->keepFar, "and unpins it");
            const uint16_t ev = 9900;   // no such holiday in the pack: start/stop still track it
            ScriptStep ge; ge.command = 53; ge.datalong[0] = ev; ge.datalong[1] = 1;
            w.aiCommandForTest(ge, p, nullptr, h.now);
            CHECK(w.gameEventActive(ev), "GAME_EVENT start runs the event");
            ge.datalong[1] = 0;
            w.aiCommandForTest(ge, p, nullptr, h.now);
            CHECK(!w.gameEventActive(ev), "GAME_EVENT stop ends it");
        }
    }

    {   // item spell scripts, the rest (spell_item.cpp): Purify and Place Food's map-event check and the
        // Corrupted Ashbringer's forced Scarlet Crusade reaction
        printf("\n== Purify and Place Food / Corrupted Ashbringer ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_ashbringer.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Ashbearer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_ashbringer.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        if (data.spellInfo(16072)) {   // Purify and Place Food: not while map event 3938 already runs
            w.learnSpell(16072, false);
            ScriptStep start; start.command = 61; start.datalong[0] = 3938; start.datalong[1] = 60;
            w.aiCommandForTest(start, p, p, h.now);
            CHECK(w.mapEventActiveForTest(3938), "map event 3938 running for the Purify check");
            const uint8_t rc = w.castSpell(*p, 16072, p->guid, nullptr, h.now, false, 0);
            CHECK(rc == 60, "Purify and Place Food while its event runs: not ready (rc=%d)", rc);
            ScriptStep end; end.command = 62; end.datalong[0] = 3938; end.datalong[1] = 1;
            w.aiCommandForTest(end, p, p, h.now);
            w.tickDbScriptsForTest(h.now + 2000);
            const uint8_t rc2 = w.castSpell(*p, 16072, p->guid, nullptr, h.now, false, 0);
            CHECK(rc2 != 60, "and no longer refused for that reason once the event ends (rc=%d)", rc2);
        }
        // a Scarlet Crusade creature (faction 56, no reputation list): hostile until the Ashbringer aura
        Entity* sc = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {
            const FactionTpl* ft = data.factionTpl(ct.faction);
            if (!ft || ft->faction != 56 || (ct.npcFlags & 3u)) continue;
            if (!data.attackable(ct.faction, p->faction)) continue;
            sc = w.summonCreature(ct.entry, p->x + 4, p->y, p->z, 0, 900000, h.now);
            if (sc) break;
        }
        CHECK(sc != nullptr, "a Scarlet Crusade creature to force the reaction of");
        if (sc && data.spellInfo(28282)) {
            sc->reactState = 0; sc->level = 60; sc->maxHp = sc->hp = 100000;
            CHECK(w.canAttack(*p, *sc) && w.hostileTowards(*sc, *p),
                  "Scarlet Crusade is attackable and hostile without the Ashbringer");
            const int32_t repBefore = w.reputationOf(56);
            sc->victim = p->guid; p->victim = sc->guid;
            int forcedPackets = 0; size_t forcedSize = 0;
            h.session.setSink([&](uint16_t op, const Bytes& b) {
                if (op == 0x2A5) { ++forcedPackets; forcedSize = b.size(); }
            });
            w.castSpell(*p, 28282, p->guid, nullptr, h.now, true, 0);
            h.run(700);   // the activation-cadence poll notices the aura
            CHECK(w.hasAura(*p, 28282), "the Ashbringer aura is on");
            CHECK(!w.canAttack(*p, *sc) && !w.canAttack(*sc, *p) && !w.hostileTowards(*sc, *p) && !w.hostileTowards(*p, *sc),
                  "wearing it, the Scarlet Crusade neither attacks nor can be attacked");
            CHECK(sc->victim == 0 && p->victim == 0, "and the fight in progress is stopped both ways");
            CHECK(w.reputationOf(56) == repBefore, "the forced reaction changes no standing (%d)", w.reputationOf(56));
            // two entries: the script's Scarlet Crusade (56, rank 7) and the aura's own
            // SPELL_AURA_FORCE_REACTION effect, Argent Dawn (529) at rank 1 (hostile), as vMaNGOS
            // runs both HandleForceReaction and the script ("friendly with Scarlet Crusade too")
            CHECK(forcedPackets >= 1 && forcedSize == 20,
                  "the client is sent SMSG_SET_FORCED_REACTIONS with both entries (%d packets, %zu bytes)", forcedPackets, forcedSize);
            CHECK(w.repReaction(*sc) == 7, "the Scarlet Crusade is forced to the script's rank 7 (%d)", w.repReaction(*sc));
            w.removeSpellAura(*p, 28282, 0);
            h.run(700);
            CHECK(w.canAttack(*p, *sc) && w.hostileTowards(*sc, *p),
                  "taking it off makes the Scarlet Crusade hostile again");
            CHECK(forcedSize == 4, "and the forced list is sent empty (%zu bytes)", forcedSize);
            h.session.setSink(nullptr);
            w.despawnSummon(*sc, h.now);
        }
    }


    {   // SPELL_AURA_FORCE_REACTION (139) in general (vMaNGOS HandleForceReaction): Scarlet Illusion
        // forces the Scarlet Crusade Friendly (misc 56, amount 4), the fight in progress stops both
        // ways, the client gets the list, and it all comes off with the aura. The Ashbringer's script
        // rank 7 for the same faction wins over the illusion's 4 and survives the illusion ending;
        // its own 139 effect forces the Argent Dawn (529) Hostile (1).
        printf("\n== Force reaction aura: Scarlet Illusion / Ashbringer precedence ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_forcereaction.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Illusionist"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_forcereaction.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        Entity* sc = nullptr;   // a Scarlet Crusade creature (faction 56)
        Entity* ad = nullptr;   // an Argent Dawn creature (faction 529)
        for (const CreatureTemplate& ct : data.creatures) {
            const FactionTpl* ft = data.factionTpl(ct.faction);
            if (!ft || (ct.npcFlags & 3u)) continue;
            if (!sc && ft->faction == 56 && data.attackable(ct.faction, p->faction))
                sc = w.summonCreature(ct.entry, p->x + 4, p->y, p->z, 0, 900000, h.now);
            if (!ad && ft->faction == 529)
                ad = w.summonCreature(ct.entry, p->x - 4, p->y, p->z, 0, 900000, h.now);
            if (sc && ad) break;
        }
        CHECK(sc && ad && data.spellInfo(19690) && data.spellInfo(28282),
              "a Scarlet Crusade and an Argent Dawn creature, Scarlet Illusion and the Ashbringer aura in the pack");
        if (sc && ad && data.spellInfo(19690) && data.spellInfo(28282)) {
            sc->reactState = 0; sc->level = 60; sc->maxHp = sc->hp = 100000;
            ad->reactState = 0; ad->level = 60; ad->maxHp = ad->hp = 100000;
            Bytes forced;
            h.session.setSink([&](uint16_t op, const Bytes& b) { if (op == 0x2A5) forced = b; });
            auto forcedEntry = [&](uint32_t faction) -> int {
                if (forced.size() < 4) return -1;
                const uint32_t n = forced[0] | forced[1] << 8 | forced[2] << 16 | (uint32_t)forced[3] << 24;
                for (uint32_t i = 0; i < n && 4 + i * 8 + 8 <= forced.size(); ++i) {
                    const uint8_t* e = &forced[4 + i * 8];
                    const uint32_t f = e[0] | e[1] << 8 | e[2] << 16 | (uint32_t)e[3] << 24;
                    if (f == faction) return (int)(e[4] | e[5] << 8 | e[6] << 16 | (uint32_t)e[7] << 24);
                }
                return -1;
            };
            CHECK(w.canAttack(*p, *sc) && w.hostileTowards(*sc, *p), "the Scarlet Crusade is hostile before the illusion");
            const int adBefore = w.repReaction(*ad);
            sc->victim = p->guid; p->victim = sc->guid;
            w.castSpell(*p, 19690, p->guid, nullptr, h.now, true, 0);   // Scarlet Illusion
            h.run(700);
            CHECK(w.hasAura(*p, 19690) && w.repReaction(*sc) == 4,
                  "Scarlet Illusion forces the Scarlet Crusade Friendly (%d)", w.repReaction(*sc));
            CHECK(!w.canAttack(*p, *sc) && !w.canAttack(*sc, *p) && !w.hostileTowards(*sc, *p),
                  "under the illusion they neither attack nor can be attacked");
            CHECK(sc->victim == 0 && p->victim == 0, "and the fight in progress is stopped both ways");
            CHECK(forcedEntry(56) == 4, "the client list carries (56, 4)");
            // the Ashbringer on top: its script rank 7 wins for 56, its 139 effect makes the Argent Dawn hostile
            w.castSpell(*p, 28282, p->guid, nullptr, h.now, true, 0);
            h.run(700);
            CHECK(w.repReaction(*sc) == 7 && forcedEntry(56) == 7,
                  "with the Ashbringer too, the script's rank 7 wins over the illusion's 4 (%d)", w.repReaction(*sc));
            CHECK(w.repReaction(*ad) == 1 && forcedEntry(529) == 1 && w.canAttack(*p, *ad) && w.hostileTowards(*ad, *p),
                  "and its own force-reaction effect makes the Argent Dawn hostile (was %d, now %d)", adBefore, w.repReaction(*ad));
            w.removeSpellAura(*p, 19690, 0);
            h.run(700);
            CHECK(w.repReaction(*sc) == 7 && forcedEntry(56) == 7,
                  "the illusion coming off leaves the Ashbringer's rank 7 in place");
            w.removeSpellAura(*p, 28282, 0);
            h.run(700);
            CHECK(w.canAttack(*p, *sc) && w.hostileTowards(*sc, *p) && w.repReaction(*ad) == adBefore,
                  "both off: the Scarlet Crusade is hostile again and the Argent Dawn is back to its standing");
            CHECK(forced.size() == 4, "and the forced list is sent empty (%zu bytes)", forced.size());
            h.session.setSink(nullptr);
            w.despawnSummon(*sc, h.now);
            w.despawnSummon(*ad, h.now);
        }
    }

    {   // Mind Control remainder: no 100 yd range break (vMaNGOS HandleModCharm ends on the aura,
        // the holder's death or a heartbeat miss only), and AOE_CHARM (177) - the only spell with
        // it in the pack is Chains of Kel'Thuzad (28410), the one HandleAuraAoeCharm routes to
        // HandleModCharm, so it charms and frees like Mind Control does
        printf("\n== Charm: no range break, Chains of Kel'Thuzad AOE_CHARM ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_charm.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Chainer"; ci.race = 1; ci.cls = 5;   // priest
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_charm.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        Entity* mc = nullptr;
        Entity* ch = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {
            if (ct.minLevel > 5 || ct.rank) continue;
            if (!mc) { mc = w.summonCreature(ct.entry, p->x + 8, p->y, p->z, 0, 600000, h.now); if (mc && !w.hostileTowards(*mc, *p)) { mc->despawnMs = h.now + 1; mc = nullptr; } }
            else if (!ch) { ch = w.summonCreature(ct.entry, p->x - 8, p->y, p->z, 0, 600000, h.now); if (ch && !w.hostileTowards(*ch, *p)) { ch->despawnMs = h.now + 1; ch = nullptr; } }
            if (mc && ch) break;
        }
        CHECK(mc && ch && data.spellInfo(605) && data.spellInfo(28410), "two minds and the charm spells in the pack");
        if (mc && ch && data.spellInfo(605) && data.spellInfo(28410)) {
            mc->maxHp = mc->hp = 50000; mc->dmgMin = mc->dmgMax = 1; mc->reactState = 0;
            ch->maxHp = ch->hp = 50000; ch->dmgMin = ch->dmgMax = 1; ch->reactState = 0;
            const uint64_t mcg = mc->guid, chg = ch->guid;
            w.castSpell(*p, 605, mcg, nullptr, h.now, true, 0);   // Mind Control
            h.run(300);
            mc = w.entity(mcg);
            CHECK(mc && mc->charmedBy == p->guid, "Mind Control takes it");
            // 120 yd away (past the old in-house 100 yd break, inside the 130 yd vanish range):
            // still held, and it sets off back toward its holder instead of turning on them
            const float hx = p->x, hy = p->y;
            w.setPosition(*p, hx + 120.0f, hy, p->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            h.run(1000);
            mc = w.entity(mcg);
            const float dist = mc ? std::hypot(mc->x - p->x, mc->y - p->y) : 0.0f;
            CHECK(mc && mc->charmedBy == p->guid && dist > 100.0f,
                  "120 yd from its holder it is still charmed, no range break (%.0f yd)", dist);
            w.setPosition(*p, hx, hy, p->z, 0);
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            w.removeSpellAura(*mc, 605, 0);   // (checked at once: 112 yd from home its AI then evades and forgets)
            mc = w.entity(mcg);
            CHECK(mc && !mc->charmedBy && mc->victim == p->guid, "the aura ending frees it onto its holder, as before");
            mc->victim = mc->target = 0; mc->threatCount = 0; mc->despawnMs = h.now + 1; h.run(300);
            // Chains of Kel'Thuzad (AOE_CHARM): charms through HandleModCharm, frees the same way
            ch = w.entity(chg);
            w.castSpell(*p, 28410, chg, nullptr, h.now, true, 0);
            h.run(300);
            ch = w.entity(chg);
            CHECK(ch && ch->charmedBy == p->guid, "Chains of Kel'Thuzad (AOE_CHARM) charms its target");
            if (ch && ch->charmedBy == p->guid) {
                w.removeSpellAura(*ch, 28410, 0);
                ch = w.entity(chg);
                CHECK(ch && !ch->charmedBy && ch->victim == p->guid,
                      "and its ending frees it onto its holder with the usual threat");
                CHECK(ch && w.threatOf(*ch, p->guid) >= (int32_t)ch->maxHp,
                      "threat equal to its whole health (%d of %u)", ch ? w.threatOf(*ch, p->guid) : 0, ch ? ch->maxHp : 0);
            }
            if (ch) { ch->victim = ch->target = 0; ch->threatCount = 0; ch->despawnMs = h.now + 1; }
            h.run(300);
        }
    }

    {   // SET_SERVER_VARIABLE persistence (save v42): vMaNGOS keeps saved variables in its database,
        // server-wide, so a variable a script sets is still there after logging out and back in, and
        // CONDITION_SAVED_VARIABLE evaluates the restored value. An older/fresh save reads empty.
        printf("\n== Saved variables survive save/load ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_savedvars.w3d");
        WorldData& mut = const_cast<WorldData&>(data);
        ConditionDef cd; cd.type = 11; cd.v[0] = 990001; cd.v[1] = 3; cd.v[2] = 0;   // == 3
        mut.conditions[990101] = cd;
        {
            GAP_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Varsetter"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_savedvars.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); mut.conditions.erase(990101); return 1; }
            World& w = h.session.world(); h.run(1000);
            Entity* p = w.player();
            CHECK(!w.conditionMet(990101, p, p), "the variable starts unset (0), == 3 unmet");
            ScriptStep st; st.command = 54; st.datalong[0] = 990001; st.datalong[1] = 3;
            w.aiCommandForTest(st, p, nullptr, h.now);
            st.datalong[0] = 990002; st.datalong[1] = 7;
            w.aiCommandForTest(st, p, nullptr, h.now);
            CHECK(w.conditionMet(990101, p, p), "SET_SERVER_VARIABLE 3 meets == 3 in the session");
            std::string serr;
            CHECK(h.session.save(&serr), "the session saves (%s)", serr.c_str());
        }
        {   // the file itself carries both variables, and a plain save/load round-trip keeps them
            auto sd = std::make_unique<OfflineSaveData>();
            std::string serr;
            const bool loaded = loadOffline("/tmp/w3d_offline_spells/gaps_savedvars.w3d", *sd, serr);
            CHECK(loaded && sd->savedVariables.size() == 2 && sd->savedVariables[990001] == 3 && sd->savedVariables[990002] == 7,
                  "the save file holds both saved variables (%zu, %s)", sd->savedVariables.size(), serr.c_str());
            auto back = std::make_unique<OfflineSaveData>();
            const bool rt = loaded && saveOffline("/tmp/w3d_offline_spells/gaps_savedvars_rt.w3d", *sd, serr) &&
                            loadOffline("/tmp/w3d_offline_spells/gaps_savedvars_rt.w3d", *back, serr);
            CHECK(rt && back->savedVariables == sd->savedVariables, "and they survive a save/load round-trip");
            auto fresh = std::make_unique<OfflineSaveData>();
            CHECK(fresh->savedVariables.empty(), "a fresh (pre-v42) save data reads empty, every variable zero");
        }
        {
            GAP_HARNESS(h); h.party = false;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_savedvars.w3d", err)) { printf("restart: %s\n", err.c_str()); mut.conditions.erase(990101); return 1; }
            World& w = h.session.world(); h.run(1000);
            Entity* p = w.player();
            CHECK(w.conditionMet(990101, p, p), "after logging back in, CONDITION_SAVED_VARIABLE still sees 3");
            ConditionDef cd2; cd2.type = 11; cd2.v[0] = 990002; cd2.v[1] = 7; cd2.v[2] = 1;   // >= 7
            mut.conditions[990101] = cd2;
            CHECK(w.conditionMet(990101, p, p), "and the second variable restored as 7 (>= 7)");
            cd2.v[0] = 990003; cd2.v[1] = 0; cd2.v[2] = 0;   // never set: == 0
            mut.conditions[990101] = cd2;
            CHECK(w.conditionMet(990101, p, p), "a variable never set still reads zero");
        }
        mut.conditions.erase(990101);
    }

    {   // procEvent pre-gates (Unit::HandleTriggers / IsAreaOfEffectSpell / TriggerProccedSpell): Deadly
        // Swiftness only below 20 % victim health, Talisman of Ascendance not on area spells whose area
        // target sits in targetB, and a killing blow does not waste a charged proc
        printf("\n== Proc pre-gates: Deadly Swiftness / Talisman / Intimidation ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_procgates.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Proccer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_procgates.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        uint32_t entry = 0;
        for (const CreatureTemplate& ct : data.creatures) if (!entry && ct.minLevel >= 50 && ct.minLevel <= 60 && ct.creatureType == 7 && data.hostile(ct.faction, p->faction)) entry = ct.entry;
        Entity* mob = entry ? w.summonCreature(entry, p->x + 3, p->y, p->z, 0, 900000, h.now) : nullptr;
        CHECK(mob != nullptr, "a mob for the proc pre-gates");
        if (mob) {
            mob->reactState = 0; mob->victim = 0; mob->maxHp = mob->hp = 1000000;
            auto give = [&](uint32_t id) { if (const SpellInfo* si = data.spellInfo(id)) for (int k = 0; k < 3; ++k) if (si->effect[k] == 6) w.applyEffectForTest(*p, *si, k, p, h.now); };
            if (data.spellInfo(31255) && data.spellInfo(22588)) {   // Deadly Swiftness -> 22588, victim below 20 % only
                give(31255);
                for (int i = 0; i < 3; ++i) { w.procEventForTest(*p, mob, 0x4, 0x1, nullptr, 100, h.now); h.run(20); }
                CHECK(!w.hasAura(*p, 22588), "Deadly Swiftness does not proc on a full-health victim");
                mob->hp = (int32_t)mob->maxHp / 5;   // exactly 20 %: still no (the state is strictly below)
                w.procEventForTest(*p, mob, 0x4, 0x1, nullptr, 100, h.now); h.run(20);
                CHECK(!w.hasAura(*p, 22588), "nor at exactly 20 %% victim health");
                mob->hp = (int32_t)mob->maxHp / 10;
                w.procEventForTest(*p, mob, 0x4, 0x1, nullptr, 100, h.now); h.run(20);
                CHECK(w.hasAura(*p, 22588), "and procs at once below 20 %% (the gated hits spent no cooldown)");
                w.removeSpellAura(*p, 31255, 0); w.removeSpellAura(*p, 22588, 0);
                mob->hp = (int32_t)mob->maxHp;
            }
            if (data.spellInfo(28200) && data.spellInfo(28204) && data.spellInfo(122) && data.spellInfo(116)) {
                give(28200);   // Talisman of Ascendance -> 28204, not on area spells
                w.procEventForTest(*p, mob, 0x10000, 0x80001, data.spellInfo(122), 1, h.now); h.run(20);   // Frost Nova: area in targetB
                CHECK(!w.hasAura(*p, 28204), "Talisman of Ascendance does not proc on Frost Nova (area target in targetB)");
                w.procEventForTest(*p, mob, 0x10000, 0x80001, data.spellInfo(116), 1, h.now); h.run(20);   // Frostbolt: single target
                CHECK(w.hasAura(*p, 28204), "and procs on Frostbolt");
                w.removeSpellAura(*p, 28200, 0); w.removeSpellAura(*p, 28204, 0);
            }
            if (data.spellInfo(19577) && data.spellInfo(24394)) {   // Intimidation: one charge, stun on the victim
                give(19577);
                mob->level = 1; mob->hp = 0; mob->dead = true;
                w.procEventForTest(*p, mob, 0x4, 0x1, nullptr, 100, h.now); h.run(20);
                CHECK(w.hasAura(*p, 19577) && !w.hasAura(*mob, 24394),
                      "a killing blow does not waste Intimidation's charge");
                mob->dead = false; mob->hp = (int32_t)mob->maxHp;
                w.procEventForTest(*p, mob, 0x4, 0x1, nullptr, 100, h.now); h.run(100);
                CHECK(w.hasAura(*mob, 24394), "the next living target is stunned");
                CHECK(!w.hasAura(*p, 19577), "and the charge is spent");
            }
            w.despawnSummon(*mob, h.now);
        }
    }

    {   // gaps5: taxi path ids, Deeprun Tram/elevator create block, item-use consumption
        printf("\n== gaps5: taxi ids / tram / item use ==\n");
        {   // taxi.txt path ids: the exact TaxiPath wins over a closer-ends path; an old file falls back to ends
            WorldData td;
            td.taxiNodes[2] = TaxiNodeInfo{2, 0, 0, 0, 0, 0, 0, "A"};
            td.taxiNodes[4] = TaxiNodeInfo{4, 0, 0, 0, 1000, 0, 0, "B"};
            const char* tr = "# t\nT\t9001\t0\t0\t0\t0\t0\t0\t0\nT\t9001\t1\t0\t1000\t0\t0\t0\t0\n"
                             "T\t9002\t0\t0\t50\t0\t0\t0\t0\nT\t9002\t1\t0\t950\t0\t0\t0\t0\n";
            FILE* f = fopen("/tmp/w3d_offline_spells/gaps5_transports.txt", "w"); fputs(tr, f); fclose(f);
            CHECK(td.pathNodes.load("/tmp/w3d_offline_spells/gaps5_transports.txt"), "synthetic transports.txt");
            auto writeTaxi = [&](const char* pLine) {
                FILE* tf = fopen("/tmp/w3d_offline_spells/gaps5_taxi.txt", "w");
                fputs("# t\nN\t2\t0\t0\t0\t0\tA\nN\t4\t0\t1000\t0\t0\tB\n", tf); fputs(pLine, tf); fclose(tf);
                td.taxiPathCache_.clear();
                return td.taxiPaths.load("/tmp/w3d_offline_spells/gaps5_taxi.txt");
            };
            CHECK(writeTaxi("P\t2\t4\t150\t9002\n") && td.taxiPathId(2, 4) == 9002,
                  "the taxi.txt path id wins over the path whose ends are closer (%u)", td.taxiPathId(2, 4));
            CHECK(writeTaxi("P\t2\t4\t150\n") && td.taxiPathId(2, 4) == 9001,
                  "an old taxi.txt without ids still matches by ends (%u)", td.taxiPathId(2, 4));
            CHECK(writeTaxi("P\t2\t4\t150\t9999\n") && td.taxiPathId(2, 4) == 9001,
                  "an id transports.txt does not carry falls back to ends (%u)", td.taxiPathId(2, 4));
        }
        {   // elevator/tram animation math (ElevatorTransport::Update): modulo total, segment lerp, pose sign flip
            ElevatorAnim anim;
            anim.add(ElevatorNode{0, 0, 0, 0});
            anim.add(ElevatorNode{5000, 10, 4, 2});
            anim.add(ElevatorNode{10000, 20, 4, 2});
            float off[3] = {-1, -1, -1};
            CHECK(anim.total() == 10000 && anim.offsetAt(12500, off) && off[0] == 5 && off[1] == 2 && off[2] == 1,
                  "progress wraps modulo the total time and lerps the segment (%.1f %.1f %.1f)", off[0], off[1], off[2]);
            CHECK(anim.offsetAt(7500, off) && off[0] == 15 && off[1] == 4, "mid-segment (%.1f %.1f)", off[0], off[1]);
            anim.add(ElevatorNode{5000, 12, 4, 2});   // a repeated TimeSeg: the later row wins, as Path[timeSeg] does
            CHECK(anim.size() == 3 && anim.offsetAt(5000, off) && off[0] == 12, "a repeated key time replaces (%.1f)", off[0]);
            const float stationary[4] = {100, 200, 50, 0.5f};
            const float identity[4] = {0, 0, 0, 1};
            const TransportPose pose = elevatorPose(anim, 5000, stationary, identity);
            CHECK(pose.valid && pose.x == 112 && pose.y == 196 && pose.z == 52 && pose.o == 0.5f,
                  "the pose is stationary + rotated offset with Y negated (%.0f %.0f %.0f)", pose.x, pose.y, pose.z);
        }
        removeSave("/tmp/w3d_offline_spells/gaps5.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Gapsfive"; ci.race = 1; ci.cls = 8;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps5.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player();
        auto bagIdx = [&](uint32_t entry) {
            const CharacterProfile& pr = w.playerProfile();
            for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[i].entry == entry) return i;
            return -1;
        };
        if (data.item(10938) && data.spellInfo(13361)) {   // Lesser Magic Essence: its spell's reagent is itself x2, charges -1
            w.addItemToPlayer(10938, 2, h.now); h.run(200);
            int idx = bagIdx(10938);
            const uint8_t rc2 = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            CHECK(rc2 == 92 && w.countPlayerItem(10938) == 2,
                  "two essences are not enough: the used one is spent on top of the two reagents (use %u, left %u)",
                  rc2, w.countPlayerItem(10938));
            w.addItemToPlayer(10938, 1, h.now); h.run(200);
            idx = bagIdx(10938);
            const uint8_t rc3 = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            h.run(3000);
            CHECK(rc3 == 0 && w.countPlayerItem(10938) == 0,
                  "three essences convert and all three go (use %u, left %u)", rc3, w.countPlayerItem(10938));
        }
        if (data.item(1267) && data.spellInfo(431)) {   // Deprecated Cask of Merlot: item category 4, category cooldown -1
            w.addItemToPlayer(1267, 2, h.now); h.run(200);
            p->hp = 1; p->power = 0;
            int idx = bagIdx(1267);
            const uint8_t rc1 = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            h.run(2000);
            idx = bagIdx(1267);
            const uint8_t rcAgain = idx >= 0 ? w.useItem(idx, 0, h.now) : 255;
            CHECK(rc1 == 0 && rcAgain == 40 && w.countPlayerItem(1267) == 1,
                  "the potion category cooldown gates the second drink even with category cooldown -1 (use %u then %u, left %u)",
                  rc1, rcAgain, w.countPlayerItem(1267));
        }
        {   // the tram create block: UPDATEFLAG_TRANSPORT progress, GO_FLAG_TRANSPORT|NODESPAWN, level/animprogress
            Writer trigger; trigger.u32(2173);
            h.session.onClientPacket(0x0B4, trigger.b, h.now);   // CMSG_AREATRIGGER: Stormwind tram entrance
            h.run(2000);
            CHECK(h.session.mapId() == 369, "in the Deeprun Tram (map %u)", h.session.mapId());
            const WorldObject* carriage = nullptr;
            for (const auto& [g, o] : h.gs.objects.all())
                if (o.type == ObjType::GameObject && o.entry() >= 176080 && o.entry() <= 176085) { carriage = &o; break; }
            const GoTemplate* tpl = carriage ? data.gameObject(carriage->entry()) : nullptr;
            CHECK(carriage && carriage->hasTransportProgress, "a carriage create carries the transport progress");
            CHECK(carriage && (carriage->field(UF::GAMEOBJECT_FLAGS) & 0x28u) == 0x28u,
                  "and GO_FLAG_TRANSPORT | GO_FLAG_NODESPAWN (flags 0x%x)", carriage ? carriage->field(UF::GAMEOBJECT_FLAGS) : 0);
            CHECK(carriage && tpl && carriage->field(UF::GAMEOBJECT_LEVEL) == tpl->data[0] &&
                  carriage->field(UF::GAMEOBJECT_ANIMPROGRESS) == 100,
                  "and GAMEOBJECT_LEVEL is the template pause, animprogress the default (%u / %u)",
                  carriage ? carriage->field(UF::GAMEOBJECT_LEVEL) : 0,
                  carriage ? carriage->field(UF::GAMEOBJECT_ANIMPROGRESS) : 0);
        }
    }
    {   // dual wield / Charge / Blink (UpdateMeleeAttackingState, Spell::OnSpellLaunch, EffectLeapForward):
        // a creature with an off-hand weapon swings it, parry haste follows DealMeleeDamage, Charge delays
        // both swing timers from their remaining time and lands at melee reach, Blink leaps ahead
        printf("\n== Dual wield, Charge and Blink ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_dwcharge.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Charger"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_dwcharge.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 60; w.recalcStats(*p); p->maxHp = p->hp = 1000000;
        uint32_t entry = 0;
        for (const CreatureTemplate& ct : data.creatures) if (!entry && ct.minLevel >= 50 && ct.minLevel <= 60 && data.hostile(ct.faction, p->faction)) entry = ct.entry;
        Entity* mob = entry ? w.summonCreature(entry, p->x + 20, p->y, p->z, 0, 900000, h.now) : nullptr;
        CHECK(mob != nullptr, "a mob for the charge");
        if (mob && data.spellInfo(100)) {
            mob->reactState = 0; mob->maxHp = mob->hp = 1000000;
            p->victim = 0; p->nextSwingMs = h.now - 5000;   // both timers long ready
            UnitSpellState& pst = w.spellState(*p);
            pst.offAttackMs = 2000; pst.nextOffSwingMs = h.now - 5000;
            const float reach = w.meleeReachOf(*p, *mob);
            w.applyEffectForTest(*p, *data.spellInfo(100), 0, mob, h.now);   // Charge
            const float landed = std::hypot(p->x - mob->x, p->y - mob->y);
            CHECK(std::fabs(landed - (reach - 0.5f)) < 0.1f, "Charge lands at melee reach - 0.5 (%.2f yd, reach %.2f)", landed, reach);
            CHECK(p->nextSwingMs >= h.now + 950 && pst.nextOffSwingMs >= h.now + 950,
                  "both swing timers wait 200 + 40 ms/yd from ready (main +%u, off +%u)",
                  p->nextSwingMs - h.now, pst.nextOffSwingMs - h.now);
            CHECK(p->victim == mob->guid, "and auto-attack starts on the charge target");
            // Blink: straight ahead of the facing, not east to a target's side
            if (data.spellInfo(1953)) {
                const float bx = p->x, by = p->y, bz = p->z;
                p->o = 1.5707963f;   // north
                w.applyEffectForTest(*p, *data.spellInfo(1953), 0, p, h.now);
                CHECK(p->y - by > 5.0f && std::fabs(p->x - bx) < 0.1f,
                      "Blink leaps ahead of the facing (dx %.2f, dy %.2f)", p->x - bx, p->y - by);
                // and lands on the ground at the destination (GetWalkHitPosition's height), up
                // and down a slope - not at the height it left from, inside the hill or above it
                w.setGroundQuery([](float, float y, float, float* out) { *out = 50.0f + (y - 1000.0f) * 0.5f; return true; });
                w.setPosition(*p, 1000.0f, 1000.0f, 50.0f, 1.5707963f);
                w.applyEffectForTest(*p, *data.spellInfo(1953), 0, p, h.now);
                CHECK(p->y > 1005.0f && std::fabs(p->z - (50.0f + (p->y - 1000.0f) * 0.5f)) < 0.1f && p->z > 52.0f,
                      "Blink uphill lands on the slope (y %.1f, z %.1f)", p->y, p->z);
                p->o = -1.5707963f;   // back south, downhill
                const float topZ = p->z;
                w.applyEffectForTest(*p, *data.spellInfo(1953), 0, p, h.now);
                CHECK(std::fabs(p->z - (50.0f + (p->y - 1000.0f) * 0.5f)) < 0.1f && p->z < topZ - 2.0f,
                      "Blink downhill lands on the lower ground (y %.1f, z %.1f)", p->y, p->z);
                // no believable floor (the query refuses a cliff edge / deep water): the old
                // height stands, as before - the navmesh's edge stop stays out of scope
                w.setGroundQuery([](float, float, float, float*) { return false; });
                w.setPosition(*p, 1000.0f, 1000.0f, 50.0f, 1.5707963f);
                w.applyEffectForTest(*p, *data.spellInfo(1953), 0, p, h.now);
                CHECK(p->y > 1005.0f && p->z == 50.0f, "Blink with no floor answer keeps its height (z %.1f)", p->z);
                w.setGroundQuery(nullptr);
                w.setPosition(*p, bx, by + 10.0f, bz, 0);   // back where the mob section expects us
            }
            // creature dual wield: a weapon in the virtual off hand swings on its own timer
            w.setPosition(*mob, p->x + 3, p->y, p->z, 0);
            mob->virtInfo[1][0] = 2;   // ITEM_CLASS_WEAPON
            mob->reactState = 2; mob->spellCount = 0;
            mob->level = 60; mob->attackMs = 2000; mob->dmgMin = mob->dmgMax = 400;
            mob->victim = mob->target = p->guid; mob->nextSwingMs = h.now + 100;
            p->victim = 0;
            int offTimers = 0; uint32_t lastOff = 0;
            for (int i = 0; i < 100; ++i) {
                h.run(50);
                if (!mob->victim) mob->victim = mob->target = p->guid;
                const uint32_t off = w.spellState(*mob).nextOffSwingMs;
                if (off && off != lastOff) { ++offTimers; lastOff = off; }
            }
            CHECK(offTimers >= 2 && p->hp < 1000000, "the creature's off hand swings too (%d off timers in 5 s, victim %d cast %u dist %.1f hp %d)",
                  offTimers, mob->victim == p->guid, mob->castSpell, std::hypot(mob->x - p->x, mob->y - p->y), p->hp);
            // parry haste: remaining 50 % of a 2 s swing drops to 20 %; the sooner timer is the one hasted
            mob->virtInfo[1][0] = 0; mob->victim = 0;
            UnitSpellState& bs = w.spellState(*p);
            bs.parry = 100; bs.dodge = 0; bs.block = 0; p->attackMs = 2000;
            bool parried = false;
            for (int i = 0; i < 30 && !parried; ++i) {
                bs.parry = 100; bs.dodge = 0; bs.block = 0;   // (a recalc inside meleeHit may reset these)
                p->nextSwingMs = h.now + 1000; bs.nextOffSwingMs = h.now + 3000; bs.offAttackMs = 2000;
                w.meleeHit(*mob, *p, 10, nullptr, 0, h.now);
                parried = p->nextSwingMs == h.now + 400 && bs.nextOffSwingMs == h.now + 3000;
            }
            CHECK(parried, "a parry hastes the main timer from 50 %% to 20 %% of the swing");
            parried = false;
            for (int i = 0; i < 30 && !parried; ++i) {
                bs.parry = 100; bs.dodge = 0; bs.block = 0;
                p->nextSwingMs = h.now + 3000; bs.nextOffSwingMs = h.now + 1000; bs.offAttackMs = 2000;
                w.meleeHit(*mob, *p, 10, nullptr, 0, h.now);
                parried = bs.nextOffSwingMs == h.now + 400 && p->nextSwingMs == h.now + 3000;
            }
            CHECK(parried, "and the off timer instead when it is sooner");
            w.despawnSummon(*mob, h.now);
        }
    }
    {   // pet-modifying talents: an APPLY_AREA_AURA_PET aura (Spirit Bond, Master Demonologist) is held by
        // the pet and reaches the owner in radius; both copies go when the talent or the pet goes
        printf("\n== Pet talent auras reach the owner ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_petaura.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Bonded"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_petaura.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player(); p->level = 60; w.recalcStats(*p);
        Entity* beast = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {
            const CreatureExtra* x = data.extraOf(ct.entry);
            if (beast || !x || x->family != 1 || ct.minLevel > 8 || ct.rank) continue;
            beast = w.summonCreature(ct.entry, p->x + 3, p->y, p->z, 0, 0, h.now);
            if (beast) beast->summoned = false;
        }
        if (beast && data.spellInfo(19579)) {
            w.tamePet(*p, *beast, h.now); h.run(500);
            Entity* pet = w.petOf(*p);
            CHECK(pet != nullptr, "the wolf is tamed");
            if (pet) {
                w.learnSpell(19578);   // Spirit Bond rank 1
                h.run(2500);
                pet = w.petOf(*p);
                CHECK(pet && w.hasAura(*pet, 19579) && w.hasAura(*p, 19579),
                      "Spirit Bond regenerates pet and hunter");
                w.forgetSpell(19578);
                h.run(2500);
                pet = w.petOf(*p);
                CHECK(pet && !w.hasAura(*pet, 19579) && !w.hasAura(*p, 19579),
                      "unlearning it takes both copies off");
                if (data.spellInfo(23759)) {   // Master Demonologist with an Imp: the owner gets the threat aura
                    pet->entry = 416;
                    w.learnSpell(23785);
                    h.run(2500);
                    pet = w.petOf(*p);
                    CHECK(pet && w.hasAura(*pet, 23759) && w.hasAura(*p, 23759),
                          "Master Demonologist reaches the owner, not just the demon");
                    w.setPosition(*pet, p->x + 60, p->y, p->z, 0);
                    h.run(2500);
                    CHECK(!w.hasAura(*p, 23759), "and leaves the owner when the pet is out of its radius");
                }
            }
        }
    }

    {   // gaps7: flight curve, flight master quest menu, spell flight mount/end node
        printf("\n== gaps7: taxi curve / gossip / send-taxi mount ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps7.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Gapsseven"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps7.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        WorldData& md = const_cast<WorldData&>(data);
        {   // a flight master who also gives a quest: "Show me where I can fly" beside the quest, and it opens the map
            const Spawn* fm = nullptr;
            uint32_t fmQuest = 0;
            for (const Spawn& sp : data.spawns) {
                const CreatureTemplate* t = data.creature(sp.entry);
                if (!t || sp.map != 0 || !(t->npcFlags & 0x8u) || !(t->npcFlags & 0x2u) || (t->npcFlags & 0x80u)) continue;
                bool hook = false;
                for (const auto& hk : data.cppQuestHooks) hook = hook || (hk.kind == 2 && hk.id == sp.entry);
                if (hook) continue;
                for (const QuestDef& q : data.quests)
                    if (std::find(q.enders.begin(), q.enders.end(), sp.entry) != q.enders.end()) { fmQuest = q.id; break; }
                if (!fmQuest) continue;
                fm = &sp;
                break;
            }
            CHECK(fm != nullptr, "the pack has a flight master who ends a quest (quest %u)", fmQuest);
            if (fm) {
                md.gossipMenuOf[fm->entry] = 0;   // the built-in quest menu path (a database menu already added a taxi option)
                w.forceQuestForTest(fmQuest);   // in the log, so its menu lists the quest beside the flights
                Entity* npc = w.summonCreature(fm->entry, fm->x, fm->y, fm->z, 0, 600000, h.now);
                CHECK(npc && (npc->npcFlags & 0x8u), "summoned flight master %u", fm->entry);
                if (npc) {
                    w.setPosition(*p, fm->x + 2, fm->y, fm->z, 0);
                    h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                    h.run(600);
                    h.gs.talkTo(npc->guid, h.now);
                    h.run(400);
                    size_t fly = 99;
                    for (size_t i = 0; i < h.gs.gossip.options.size(); ++i)
                        if (h.gs.gossip.options[i].text == "Show me where I can fly") fly = i;
                    CHECK(h.gs.gossip.open && fly != 99 && !h.gs.gossip.quests.empty(),
                          "its menu holds the flights beside %zu quest(s) (%zu options)", h.gs.gossip.quests.size(),
                          h.gs.gossip.options.size());
                    if (fly != 99) {
                        h.gs.selectGossip(fly, h.now);
                        h.run(400);
                        CHECK(h.gs.taxi.open, "choosing it opens the flight map (node %u)", h.gs.taxi.current);
                    }
                }
            }
        }
        {   // a bent spell flight: on the Catmull-Rom curve, timed by its length; mount/end from the path's own nodes
            const float bx = -20000.0f, by = 20000.0f;
            char tr[1024];
            std::snprintf(tr, sizeof tr,
                          "T\t990001\t0\t0\t%.0f\t%.0f\t100\t0\t0\nT\t990001\t1\t0\t%.0f\t%.0f\t100\t0\t0\n"
                          "T\t990001\t2\t0\t%.0f\t%.0f\t100\t0\t0\nT\t990001\t3\t0\t%.0f\t%.0f\t100\t0\t0\n"
                          "T\t990002\t0\t0\t%.0f\t%.0f\t100\t0\t0\nT\t990002\t1\t0\t%.0f\t%.0f\t100\t0\t0\n"
                          "T\t990002\t2\t0\t%.0f\t%.0f\t100\t0\t0\nT\t990002\t3\t0\t%.0f\t%.0f\t100\t0\t0\n",
                          bx, by, bx + 100, by, bx + 100, by + 100, bx + 200, by + 100,
                          bx, by, bx + 100, by, bx + 100, by + 100, bx + 200, by + 100);
            CHECK(md.pathNodes.parse(tr), "synthetic taxi paths");
            // the path's start node has only a Horde mount; a nearer Alliance node must not win over it
            md.taxiNodes[9901] = TaxiNodeInfo{9901, 0, 777, 0, bx, by, 100, "Horde only"};
            md.taxiNodes[9902] = TaxiNodeInfo{9902, 0, 0, 888, bx + 5000, by + 5000, 100, "Far end"};
            md.taxiNodes[9903] = TaxiNodeInfo{9903, 0, 0, 555, bx, by, 100, "Nearest"};
            md.taxiPaths.addPath(9901, 9902, 250, 990001);   // the P row's TaxiPath cost: 2s50c
            uint32_t from = 0, to = 0;
            CHECK(md.taxiPaths.pathEnds(990001, &from, &to) && from == 9901 && to == 9902, "pathEnds reads the P row's ends");
            CHECK(!md.taxiPaths.pathEnds(990002, &from, &to), "a path with no P row (old taxi.txt) has no known ends");
            // ActivateTaxiPathTo's spell/script checks (nocheck skips only the known-node check):
            // too far from the start node (squared distance over (2*5)^3 = 1000, about 31.6 yd),
            // then short of the fare; both answered, neither flies nor charges
            p->money = 1000;
            w.setPosition(*p, bx - 100, by, 100, 0);
            CHECK(w.activateTaxiPath(990001, h.now) == 4 && !w.inFlight() && p->money == 1000,
                  "a spell flight from 100 yd away is refused too-far, uncharged");
            h.run(200);
            CHECK(!h.gs.uiErrors.empty() && h.gs.uiErrors.back().text.find("too far") != std::string::npos,
                  "and the player is told (%s)", h.gs.uiErrors.empty() ? "nothing" : h.gs.uiErrors.back().text.c_str());
            w.setPosition(*p, bx - 20, by, 100, 0);   // inside the 31.6 yd the cubed check allows
            p->money = 100;
            CHECK(w.activateTaxiPath(990001, h.now) == 3 && !w.inFlight() && p->money == 100,
                  "near the start node but short of the 250 fare: refused, uncharged");
            h.run(200);
            CHECK(!h.gs.uiErrors.empty() && h.gs.uiErrors.back().text.find("enough money") != std::string::npos,
                  "and the player is told (%s)", h.gs.uiErrors.empty() ? "nothing" : h.gs.uiErrors.back().text.c_str());
            p->money = 1000;
            w.setPosition(*p, bx - 10, by, 100, 0);
            const uint32_t t0 = h.now;
            CHECK(w.activateTaxiPath(990001, t0) == 0 && w.inFlight() && p->money == 750,
                  "the spell flight starts and charges the path's 250 (money %u)", p->money);
            CHECK(w.flightMountDisplay() == 777, "its mount is the start node's, other side allowed (%u)", w.flightMountDisplay());
            CHECK(w.flightEndNode() == 9902, "its landing node is the path's own end (%u)", w.flightEndNode());
            const std::vector<Vec3f>& pts = w.flightPath();
            float curve = 0, straight = 0;
            for (size_t i = 1; i < pts.size(); ++i) { curve += crSegLength(pts, i - 1); straight += dist3(pts[i - 1], pts[i]); }
            CHECK(pts.size() == 5 && w.flightDurationMs() == (uint32_t)(curve / 32.0f * 1000.0f) + 1 &&
                      w.flightDurationMs() != (uint32_t)(straight / 32.0f * 1000.0f) + 1,
                  "the duration is the curve's length at 32 yd/s (%u ms, curve %.1f yd, straight %.1f yd)",
                  w.flightDurationMs(), curve, straight);
            // mid-flight the server's place is off the straight polyline (the curve cuts the corner), on the drawn curve
            float worst = 0;
            for (uint32_t t = 0; t <= w.flightDurationMs(); t += 100) {
                float x, y, z, o;
                w.flightPoint(t0 + t, &x, &y, &z, &o);
                float best = 1e18f;
                for (size_t i = 1; i < pts.size(); ++i) {
                    const float vx = pts[i].x - pts[i - 1].x, vy = pts[i].y - pts[i - 1].y;
                    const float vv = vx * vx + vy * vy;
                    float f = vv > 0 ? ((x - pts[i - 1].x) * vx + (y - pts[i - 1].y) * vy) / vv : 0;
                    f = std::min(1.0f, std::max(0.0f, f));
                    best = std::min(best, std::hypot(x - (pts[i - 1].x + vx * f), y - (pts[i - 1].y + vy * f)));
                }
                worst = std::max(worst, best);
            }
            CHECK(worst > 2.0f, "mid-flight it is on the curve, %.1f yd off the straight lines at the corner", worst);
            float x, y, z, o;
            w.flightPoint(t0 + w.flightDurationMs(), &x, &y, &z, &o);
            CHECK(std::hypot(x - pts.back().x, y - pts.back().y) < 0.5f, "and it still lands on the last point");
            h.run(w.flightDurationMs() + 1000);
            CHECK(!w.inFlight(), "landed");
            // the same path with no P row: the old nearest-node guess still flies it, free and from
            // wherever cast (neither end nor cost is known without the path id)
            w.setPosition(*p, bx - 100, by, 100, 0);
            CHECK(w.activateTaxiPath(990002, h.now) == 0 && w.inFlight() && p->money == 750,
                  "an old taxi.txt's spell flight still starts, uncharged");
            CHECK(w.flightMountDisplay() == 555, "with the nearest node's mount as before (%u)", w.flightMountDisplay());
            CHECK(w.flightEndNode() == 0, "and no landing node guessed from far away (%u)", w.flightEndNode());
            h.run(w.flightDurationMs() + 1000);
        }
    }

    {   // gaps6: escorts - abandoned and left behind, the escortee resets (npc_escortAI UpdateAI:
        // JustDied + ResetEscort on the player-distance check, quest in the log or not)
        printf("\n== Escort abandoned and left behind ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_escort.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Escorter"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_escort.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const EscortDef* ed = nullptr; uint32_t edEntry = 0;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second) {
                float len = 0;
                for (size_t i = 1; i < d.path.size(); ++i) len += std::hypot(d.path[i].x - d.path[i - 1].x, d.path[i].y - d.path[i - 1].y);
                if (data.quest(d.quest) && len > 400 && !ed) { ed = &d; edEntry = kv.first; }
            }
        CHECK(ed != nullptr, "a long escort in the pack");
        if (ed) {
            w.setPosition(*p, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0);
            Entity* npc = w.summonCreature(edEntry, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0, 0, h.now);
            CHECK(npc != nullptr, "the escortee");
            if (npc) {
                const uint64_t g = npc->guid;
                w.forceQuestForTest(ed->quest);
                w.questAccepted(ed->quest, g, h.now);
                h.run(1500);
                CHECK(w.escortActive(g), "the escort sets out");
                w.abandonQuest(0);
                h.run(1000);
                CHECK(w.escortActive(g), "abandoning beside it does not stop the walk");
                w.setPosition(*p, p->x + 400, p->y, p->z, 0);
                for (int i = 0; i < 8 && w.escortActive(g); ++i) h.run(250);
                CHECK(!w.escortActive(g) && !w.questInLog(ed->quest),
                      "left 400 yd behind after abandoning: it resets at once, not at the path's end");
            }
        }
    }
    {   // gaps6: script commands MOVEMENT (20), PLAY_SOUND (16), REMOVE_GUARDIANS (56),
        // SET_DEFAULT_MOVEMENT (67); creature chat $n/$c by the companion it addresses
        printf("\n== Script movement, sounds, guardians, chat names ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_scriptmove.w3d");
        GAP_HARNESS(h);   // party on: a companion to address
        CharCreateInfo ci; ci.name = "Scripted"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_scriptmove.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(1500);
        Entity* c = data.creature(68) ? w.summonCreature(68, p->x + 6, p->y, p->z, 0, 600000, h.now) : nullptr;
        CHECK(c != nullptr, "a creature to script");
        if (c) {
            const uint64_t cg = c->guid;
            auto cmd = [&](uint32_t command, uint32_t d0, uint32_t d1, uint32_t d2, float x, Entity* tgt) {
                ScriptStep st; st.command = command; st.datalong[0] = d0; st.datalong[1] = d1; st.datalong[2] = d2; st.x = x;
                return w.aiCommandForTest(st, w.entity(cg), tgt, h.now);
            };
            // PLAY_SOUND reaches the client as a DirectSound world sound (direct and distance)
            h.gs.worldSounds.clear();
            cmd(16, 6250, 0, 0, 0, p); h.run(300);
            bool direct = false;
            for (const auto& ws : h.gs.worldSounds)
                if (ws.kind == GameSession::WorldSound::DirectSound && ws.spell == 6250 && !ws.src) direct = true;
            CHECK(direct, "PLAY_SOUND sends SMSG_PLAY_SOUND to the client");
            h.gs.worldSounds.clear();
            cmd(16, 6251, 2, 0, 0, p); h.run(300);
            bool dist = false;
            for (const auto& ws : h.gs.worldSounds)
                if (ws.kind == GameSession::WorldSound::DirectSound && ws.spell == 6251 && ws.src == cg) dist = true;
            CHECK(dist, "PLAY_SOUND distance sends SMSG_PLAY_OBJECT_SOUND from the source");
            // MOVEMENT random: it wanders round where it stands; idle: it stops and stays
            c = w.entity(cg);
            const float sx = c->x, sy = c->y;
            cmd(20, 1, 1, 0, 6.0f, nullptr);
            float far = 0;
            for (int i = 0; i < 40; ++i) { h.run(250); c = w.entity(cg); if (c) far = std::max(far, std::hypot(c->x - sx, c->y - sy)); }
            CHECK(far > 1.0f && far < 9.0f, "MOVEMENT random wanders round its spot (%.1f yd)", far);
            cmd(20, 0, 0, 0, 0, nullptr); h.run(500);
            c = w.entity(cg);
            const float ix = c->x, iy = c->y;
            h.run(4000);
            c = w.entity(cg);
            CHECK(c && std::hypot(c->x - ix, c->y - iy) < 0.6f, "MOVEMENT idle stops it and it stays");
            // SET_DEFAULT_MOVEMENT random changes only the default underneath: the
            // current scripted idle keeps running until HOME clears back to it
            cmd(67, 1, 1, 6, 0, nullptr);
            h.run(4000);
            c = w.entity(cg);
            CHECK(c && std::hypot(c->x - ix, c->y - iy) < 0.6f &&
                  w.brain(*c, h.now).curMove == 0 && w.brain(*c, h.now).defaultMove == 1,
                  "SET_DEFAULT_MOVEMENT random leaves the current idle running");
            cmd(20, 7, 0, 0, 0, nullptr);   // HOME: back to the random default
            far = 0;
            for (int i = 0; i < 80; ++i) { h.run(250); c = w.entity(cg); if (c) far = std::max(far, std::hypot(c->x - c->homeX, c->y - c->homeY)); }
            c = w.entity(cg);
            CHECK(c && w.brain(*c, h.now).curMove == -1 && far > 1.0f,
                  "after HOME the random default wanders again (%.1f yd)", far);
            cmd(67, 0, 1, 0, 0, nullptr); h.run(500);
            // REMOVE_GUARDIANS: its guardians go, a totem of its stays
            Entity* gd = w.summonCreature(68, p->x + 8, p->y, p->z, 0, 600000, h.now);
            Entity* tt = w.summonCreature(68, p->x + 9, p->y, p->z, 0, 600000, h.now);
            CHECK(gd && tt, "a guardian and a totem to remove");
            if (gd && tt) {
                const uint64_t gg = gd->guid, tg = tt->guid;
                gd->petOwner = cg; gd->petKind = 2;
                tt->petOwner = cg; tt->petKind = 3;
                cmd(56, 0, 0, 0, 0, nullptr); h.run(500);
                Entity* g2 = w.entity(gg);
                CHECK(!g2 || !g2->used, "REMOVE_GUARDIANS dismisses the guardian");
                Entity* t2 = w.entity(tg);
                CHECK(t2 && t2->used, "and leaves the totem");
            }
            // creature chat addressed to a companion names the companion, not the player / nobody
            Entity* bot = nullptr;
            for (int i = 0; i < kMaxParty && !bot; ++i) if (Entity* b = w.bot(i); b && b->alive()) bot = b;
            uint32_t textId = 0;
            for (const auto& kv : data.texts)
                if (kv.second.male.find("$n") != std::string::npos && kv.second.chatType == 0) { textId = kv.first; break; }
            CHECK(bot && textId, "a companion and a $n text (%u)", textId);
            if (bot && textId) {
                const std::string botName = w.profileOf(*bot).name;
                h.gs.chat.clear();
                c = w.entity(cg);
                w.aiSayForTest(*c, (int32_t)textId, bot);
                h.run(300);
                bool named = false;
                for (const auto& line : h.gs.chat) if (line.text.find(botName) != std::string::npos) named = true;
                CHECK(named && !botName.empty(), "the line names the companion it addresses (%s)", botName.c_str());
            }
        }
    }


    {   // gaps11: escort distance is 3D (IsWithinDistInMap) and a questless escort resets too
        // (npc_escortAI checks the escorted player, not m_pQuestForEscort)
        printf("\n== Escort distance: 3D, and questless escorts reset ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps11_escort.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Escortee"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps11_escort.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        const EscortDef* ed = nullptr; uint32_t edEntry = 0;
        for (const auto& kv : data.escorts)
            for (const EscortDef& d : kv.second) {
                float len = 0;
                for (size_t i = 1; i < d.path.size(); ++i) len += std::hypot(d.path[i].x - d.path[i - 1].x, d.path[i].y - d.path[i - 1].y);
                if (data.quest(d.quest) && len > 400 && !ed) { ed = &d; edEntry = kv.first; }
            }
        CHECK(ed != nullptr, "a long escort in the pack");
        if (ed) {
            w.setPosition(*p, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0);
            Entity* npc = w.summonCreature(edEntry, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0, 0, h.now);
            CHECK(npc != nullptr, "the escortee");
            if (npc) {
                const uint64_t g = npc->guid;
                w.forceQuestForTest(ed->quest);
                w.questAccepted(ed->quest, g, h.now);
                h.run(1500);
                CHECK(w.escortActive(g), "the escort sets out");
                w.setPosition(*p, p->x, p->y, p->z + 150.0f, 0);   // same spot on the map, 150 yd above it
                for (int i = 0; i < 8 && w.escortActive(g); ++i) h.run(250);
                CHECK(!w.escortActive(g), "150 yd straight above it is out of range: it resets (a 2D check kept it walking)");
            }
            // a questless escort (the Disciple of Naralex kind): no quest to fail, still resets
            WorldData& md = const_cast<WorldData&>(data);
            EscortDef qd = *ed; qd.quest = 0;
            md.escorts[68].push_back(qd);
            w.setPosition(*p, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0);
            Entity* npc2 = w.summonCreature(68, ed->path[0].x, ed->path[0].y, ed->path[0].z, 0, 0, h.now);
            CHECK(npc2 != nullptr, "a questless escortee");
            if (npc2) {
                const uint64_t g2 = npc2->guid;
                w.questAccepted(0, g2, h.now);
                h.run(1500);
                CHECK(w.escortActive(g2), "the questless escort sets out");
                w.setPosition(*p, p->x + 400, p->y, p->z, 0);
                for (int i = 0; i < 8 && w.escortActive(g2); ++i) h.run(250);
                CHECK(!w.escortActive(g2), "left 400 yd behind, a questless escort resets too");
            }
            md.escorts[68].pop_back();
            if (md.escorts[68].empty()) md.escorts.erase(68);
        }
    }
    {   // gaps11: Plagued Lands - the captured Thistle Bear follows you for 500 s (npc_rabid_thistle_bear)
        printf("\n== Captured Thistle Bear follows ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps11_bear.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Bearfriend"; ci.race = 4; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps11_bear.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        Entity* bear = data.creature(2164) ? w.summonCreature(2164, p->x + 3, p->y, p->z, 0, 0, h.now) : nullptr;
        CHECK(bear != nullptr, "a Rabid Thistle Bear");
        if (bear) {
            const uint64_t bg = bear->guid;
            w.questEventSpellHit(*bear, *p, 9439, h.now);   // the trap's spell
            bear = w.entity(bg);
            CHECK(bear && bear->entry == 11836 && bear->scriptFollowTarget == p->guid,
                  "captured, and set to follow the player");
            CHECK(bear && bear->despawnMs > h.now + 490000 && bear->despawnMs <= h.now + 500000,
                  "for 500 s, not two minutes (%u ms)", bear ? bear->despawnMs - h.now : 0);
            w.setPosition(*p, p->x + 20, p->y, p->z, 0);
            const float before = std::hypot(bear->x - p->x, bear->y - p->y);
            h.run(6000);
            bear = w.entity(bg);
            const float after = bear ? std::hypot(bear->x - p->x, bear->y - p->y) : 999.0f;
            CHECK(bear && after < before - 5.0f, "it trails after you (%.0f -> %.0f yd)", before, after);
        }
    }
    {   // gaps11: pets and charmed creatures path round walls (the creature chase / moveAround),
        // instead of grinding straight at the wall on moveToward
        printf("\n== Pet and charmed creature path round a wall ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps11_petpath.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Pathfinder"; ci.race = 3; ci.cls = 3;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps11_petpath.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(800);
        p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        Entity* beast = nullptr;
        for (const CreatureTemplate& ct : data.creatures) {
            const CreatureExtra* x = data.extraOf(ct.entry);
            if (beast || !x || x->family != 1 || ct.minLevel > 8 || ct.rank) continue;
            beast = w.summonCreature(ct.entry, p->x + 3, p->y, p->z, 0, 0, h.now);
            if (beast) beast->summoned = false;
        }
        CHECK(beast != nullptr, "a wolf to tame");
        if (beast) {
            w.tamePet(*p, *beast, h.now); h.run(500);
            Entity* pet = w.petOf(*p);
            CHECK(pet != nullptr, "the wolf is tamed");
            if (pet) {
                const uint64_t pg = pet->guid;
                const float X0 = p->x + 10.0f, Y0 = p->y;   // a wall along x = X0, doorway Y0+8..Y0+12
                auto blocks = [&](float x1, float y1, float x2, float y2) {
                    if ((x1 - X0) * (x2 - X0) > 0) return false;
                    const float f = (X0 - x1) / (x2 - x1), y = y1 + (y2 - y1) * f;
                    return !(y > Y0 + 8.0f && y < Y0 + 12.0f);
                };
                w.losFn = [&](float x1, float y1, float, float x2, float y2, float) { return !blocks(x1, y1, x2, y2); };
                w.wallFn = [&](float fx, float fy, float, float* tx, float* ty) {
                    if (!blocks(fx, fy, *tx, *ty)) return false;
                    *tx = fx; *ty = fy;
                    return true;
                };
                for (int i = 0; i < kMaxEntities; ++i) {   // nobody else picks a fight mid-test
                    Entity* e = w.byIndex(i);
                    if (e && e->used && e->objType == 3 && e->guid != pg && e->alive()) { e->x += 500; e->homeX += 500; e->victim = 0; }
                }
                w.setPosition(*p, X0 - 3.0f, Y0, p->z, 0);
                pet = w.entity(pg);
                w.setPosition(*pet, X0 + 4.0f, Y0, p->z, 3.14f);
                pet->victim = 0; pet->petCommand = 1;   // follow
                for (int i = 0; i < 80; ++i) {
                    h.run(250);
                    pet = w.entity(pg);
                    if (pet && pet->x < X0 && std::hypot(pet->x - p->x, pet->y - p->y) < 6.0f) break;
                }
                pet = w.entity(pg);
                CHECK(pet && pet->x < X0 && std::hypot(pet->x - p->x, pet->y - p->y) < 6.0f,
                      "the pet comes round through the doorway to its owner (x %.0f past the wall, %.0f yd away)",
                      pet ? pet->x - X0 : 0.0f, pet ? std::hypot(pet->x - p->x, pet->y - p->y) : 0.0f);
                // a charmed creature follows the same way
                Entity* c = w.summonCreature(68, X0 + 4.0f, Y0, p->z, 3.14f, 600000, h.now);
                CHECK(c != nullptr, "a creature to charm");
                if (c) {
                    const uint64_t cg = c->guid;
                    w.charmApplied(*p, *c, h.now);
                    for (int i = 0; i < 80; ++i) {
                        h.run(250);
                        c = w.entity(cg);
                        if (c && c->x < X0 && std::hypot(c->x - p->x, c->y - p->y) < 7.0f) break;
                    }
                    c = w.entity(cg);
                    CHECK(c && c->x < X0 && std::hypot(c->x - p->x, c->y - p->y) < 7.0f,
                          "the charmed creature comes round through the doorway too (x %.0f, %.0f yd)",
                          c ? c->x - X0 : 0.0f, c ? std::hypot(c->x - p->x, c->y - p->y) : 0.0f);
                }
                w.losFn = nullptr; w.wallFn = nullptr;
            }
        }
    }

    {   // Call of Water (2986): Narm Skychaser's breadcrumb to Islen Waterseer. vMaNGOS has no ender
        // relation for it, so it was missing from the pack; its siblings 1528 / 1529 / 2985 end at Islen.
        printf("\n== Call of Water (2986) ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_callofwater.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Watercaller"; ci.race = 6; ci.cls = 7;   // Tauren shaman
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_callofwater.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        p->level = 20; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        const QuestDef* q = data.quest(2986);
        CHECK(q != nullptr, "the pack has Call of Water (2986)");
        if (q) {
            CHECK(std::find(q->givers.begin(), q->givers.end(), 3066u) != q->givers.end(),
                  "Narm Skychaser (3066) gives it");
            CHECK(std::find(q->enders.begin(), q->enders.end(), 5901u) != q->enders.end(),
                  "Islen Waterseer (5901) ends it, like 1528 / 1529 / 2985");
            CHECK(q->nextInChain == 1530, "and it leads to her Call of Water (1530, next %u)", q->nextInChain);
            const auto offered = w.questsOfferedBy(3066, false);
            CHECK(std::find(offered.begin(), offered.end(), 2986u) != offered.end(),
                  "a level 20 Tauren shaman is offered it by Narm (%zu quests)", offered.size());
            CHECK(w.acceptQuest(2986, h.now), "and can take it");
            CHECK(w.questComplete(2986), "a talk-to quest: complete on arrival, no objectives");
            const auto ended = w.questsEndedBy(5901, false);
            CHECK(std::find(ended.begin(), ended.end(), 2986u) != ended.end(),
                  "Islen takes it in (%zu quests in the log for her)", ended.size());
            CHECK(w.questMarkFor(5901, false) == 7, "she shows the gold ? for it (mark %u)", w.questMarkFor(5901, false));
            uint32_t xp = 0;
            CHECK(w.turnInQuest(2986, 0, h.now, &xp) == 0 && xp == 780,
                  "turning it in works and pays its 780 xp (got %u)", xp);
            CHECK(w.questDone(2986) && !w.questInLog(2986), "and it is done, out of the log");
            const auto next = w.questsOfferedBy(5901, false);
            CHECK(std::find(next.begin(), next.end(), 1530u) != next.end(),
                  "Islen then offers the next Call of Water (1530)");
        }
    }

    {   // parity item 9: instances persist across logout (vMaNGOS instance + creature_respawn rows)
        printf("\n== instance saves: the Deadmines survive a logout ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_instsave.w3d");
        uint32_t dmIn = 0;
        for (const auto& [id, t] : data.areaTeleports) if (t.map == 36 && !dmIn) dmIn = id;
        if (!dmIn || !data.hasMap(36)) printf("  (this pack has no Deadmines: skipped)\n");
        else {
            CharCreateInfo ci; ci.name = "Delver"; ci.race = 1; ci.cls = 1;
            uint32_t mobEntry = 0; float mx = 0, my = 0;
            {
                GAP_HARNESS(h); h.party = false;
                if (!h.start(data, "/tmp/w3d_offline_spells/gaps_instsave.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
                World& w = h.session.world(); h.run(1500);
                Entity* p = w.player();
                p->level = 20;
                Writer tw; tw.u32(dmIn); h.session.onClientPacket(0x0B4, tw.b, h.now); h.run(2500);
                CHECK(h.session.currentMapForTest() == 36, "into the Deadmines");
                Entity* mob = nullptr;
                for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->objType == 3 && e->alive() && !e->self && !e->bot && !e->playerLike && !e->summoned) { mob = e; break; } }
                CHECK(mob, "dungeon creatures are there");
                if (mob) { mobEntry = mob->entry; mx = mob->x; my = mob->y; w.applyDamage(*p, *mob, mob->hp + 10, 0, 0, h.now); h.run(300); }
                w.instData_[36][4242] = 3;
                w.instanceDone_[36].push_back(424242);
                w.goEntryState_[36][13579] = 0;
                const auto ex = w.exportInstances(h.now, 1000000);
                CHECK(ex.size() == 1 && ex[0].map == 36 && ex[0].resetAt == 1000000 + 1800 && !ex[0].respawn.empty(),
                      "a dungeon's save: gone 30 minutes after, with the kill (%zu saves)", ex.size());
                std::string se; CHECK(h.session.save(&se), "save");
                h.session.leaveWorld();
            }
            {
                GAP_HARNESS(h2);  h2.party = false;
                CHECK(h2.start(data, "/tmp/w3d_offline_spells/gaps_instsave.w3d", err, -1), "login again");
                World& w = h2.session.world(); h2.run(2500);
                CHECK(h2.session.currentMapForTest() == 36, "still in the Deadmines (map %u, %zu chars)", h2.session.currentMapForTest(), h2.session.characters().size());
                CHECK(w.instData_[36][4242] == 3, "the script's data is kept");
                CHECK(std::find(w.instanceDone_[36].begin(), w.instanceDone_[36].end(), 424242u) != w.instanceDone_[36].end(), "the boss flags are kept");
                CHECK(w.goEntryState_[36].count(13579) && w.goEntryState_[36][13579] == 0, "a door left open stays open");
                Entity* again = mobEntry ? findNear(w, mobEntry, mx, my) : nullptr;
                CHECK(!again || std::hypot(again->x - mx, again->y - my) > 1, "the killed one is still dead");
                // the wall clock decides: 31 minutes later the save has expired
                const auto ex = w.exportInstances(h2.now, (int64_t)std::time(nullptr));
                GAP_HARNESS(h3); h3.party = false;
                removeSave("/tmp/w3d_offline_spells/gaps_instsave2.w3d");
                if (h3.start(data, "/tmp/w3d_offline_spells/gaps_instsave2.w3d", err, -1, &ci)) {
                    h3.session.world().importInstances(ex, h3.now, (int64_t)std::time(nullptr) + 31 * 60, 0);
                    CHECK(h3.session.world().instData_.count(36) == 0, "31 minutes later the save has expired: a new instance");
                    h3.session.world().importInstances(ex, h3.now, (int64_t)std::time(nullptr) + 5 * 60, 0);
                    CHECK(h3.session.world().instData_.count(36) && h3.session.world().instData_[36][4242] == 3, "5 minutes later it is still there");
                }
            }
        }
    }

    {   // T6 leftovers: the encounter-in-progress zoning block and the ghost's inner-entrance landing
        printf("\n== instance entry: encounter block, ghost inner entrance ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_instentry.w3d");
        uint32_t brdIn = 0, mcIn = 0, dmIn2 = 0;
        for (const auto& [id, t] : data.areaTeleports) {
            if (t.map == 230 && !brdIn) brdIn = id;
            if (t.map == 409 && !t.condition && !mcIn) mcIn = id;   // the Blackrock Depths portal
            if (t.map == 36 && !dmIn2) dmIn2 = id;
        }
        if (!brdIn || !mcIn || !data.hasMap(409)) printf("  (this pack has no Molten Core: skipped)\n");
        else {
            GAP_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Raider"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_instentry.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(1500);
            Entity* p = w.player();
            p->level = 60;
            std::vector<std::pair<uint16_t, Bytes>> got;
            h.session.setSink([&](uint16_t op, const Bytes& b) { got.push_back({op, b}); h.gs.handle(op, b, h.now); });
            auto trigger = [&](uint32_t id) { Writer tw; tw.u32(id); h.session.onClientPacket(0x0B4, tw.b, h.now); h.run(2000); };
            trigger(brdIn);
            CHECK(h.session.currentMapForTest() == 230, "into Blackrock Depths");
            trigger(mcIn);
            CHECK(h.session.currentMapForTest() == 409, "into the Molten Core (map %u)", h.session.currentMapForTest());
            for (int i = 0; i < kMaxEntities; ++i)   // the entrance giants may have noticed us: start the checks out of combat
                if (Entity* e = w.byIndex(i); e && e->used) { e->victim = 0; e->threatCount = 0; }
            // IsEncounterInProgress: only the seven raid scripts, their slot ranges and states
            CHECK(!w.encounterInProgress(409) && !w.encounterBlocksEntry(409), "no encounter yet");
            w.instData_[409][0] = 1;   // TYPE_SULFURON IN_PROGRESS
            CHECK(w.encounterInProgress(409), "an encounter slot in progress");
            CHECK(!w.encounterBlocksEntry(409), "but nobody in combat inside: entry not blocked");
            p->victim = 424242;   // the group is in combat inside (InCombatToInstance)
            CHECK(w.encounterBlocksEntry(409), "encounter + group in combat inside blocks entry");
            p->victim = 0;
            w.instData_.erase(409);
            w.instData_[469][9] = 1;   // Blackwing Lair's scepter run is not an encounter
            CHECK(!w.encounterInProgress(469), "the scepter run does not count");
            w.instData_[469][9] = 0; w.instData_[469][0] = 4;   // SPECIAL does not count in Blackwing Lair
            CHECK(!w.encounterInProgress(469), "SPECIAL does not count in Blackwing Lair");
            w.instData_[469][0] = 1;
            CHECK(w.encounterInProgress(469), "IN_PROGRESS counts in Blackwing Lair");
            w.instData_.erase(469);
            w.instData_[249][0] = 4;
            CHECK(!w.encounterInProgress(249), "SPECIAL does not count in Onyxia's Lair");
            w.instData_[249][0] = 1;
            CHECK(w.encounterInProgress(249), "IN_PROGRESS counts in Onyxia's Lair");
            w.instData_.erase(249);
            w.instData_[36][0] = 1;   // the Deadmines script has no IsEncounterInProgress override
            CHECK(!w.encounterInProgress(36) && !w.encounterBlocksEntry(36), "a plain dungeon never blocks");
            w.instData_.erase(36);
            // die in the Core, release, run back: the Depths door lands the ghost at the
            // Core's own entrance, alive at half health (not alive in the Depths). The host
            // pack has no graveyard safe-locs (the converter's), so lend the Core's linked
            // zone one at its ghost entrance, and take it back after.
            const auto& mcDoor = data.areaTeleports.at(mcIn);
            WorldData& mut = const_cast<WorldData&>(data);
            uint32_t gyId = 0;
            const auto mcInfo = data.mapInfo.find(409);
            if (mcInfo != data.mapInfo.end())
                for (const GraveyardLink& g : data.graveyards)
                    if (g.zone == mcInfo->second.linkedZone && (g.faction == 0 || g.faction == 469)) { gyId = g.safeLoc; break; }
            const bool hadGy = gyId && mut.safeLocs.count(gyId);
            const SafeLoc oldGy = hadGy ? mut.safeLocs[gyId] : SafeLoc{};
            if (gyId && mcInfo != data.mapInfo.end())
                mut.safeLocs[gyId] = SafeLoc{(uint32_t)mcInfo->second.ghostMap, mcInfo->second.ghostX, mcInfo->second.ghostY, 0};
            p->hp = 0; p->dead = true; h.session.sendSelfFieldsForTest(); h.run(300);
            h.gs.releaseSpirit(h.now); h.run(2000);
            CHECK(h.session.ghostForTest() && h.session.currentMapForTest() != 409,
                  "a ghost outside the Core (map %u)", h.session.currentMapForTest());
            trigger(brdIn);
            CHECK(h.session.currentMapForTest() == 409 && !h.session.ghostForTest() && p->alive(),
                  "through the Depths door: alive in the Core (map %u)", h.session.currentMapForTest());
            CHECK(std::hypot(p->x - mcDoor.x, p->y - mcDoor.y) < 5,
                  "at the Core's inner entrance (%.0f %.0f)", p->x, p->y);
            CHECK(p->hp > 0 && p->hp <= (int32_t)p->maxHp * 3 / 5, "at half health (%d / %u)", p->hp, p->maxHp);
            // a ghost whose corpse is elsewhere is refused another dungeon, by name
            p->hp = 0; p->dead = true; h.session.sendSelfFieldsForTest(); h.run(300);
            h.gs.releaseSpirit(h.now); h.run(2000);
            CHECK(h.session.ghostForTest(), "a ghost again");
            const uint32_t ghostMap = h.session.currentMapForTest();
            got.clear();
            if (dmIn2) {
                trigger(dmIn2);
                bool named = false;
                for (const auto& [op, b] : got)
                    if (op == 0x2B8 && std::string((const char*)b.data(), b.size()).find("while in ghost form") != std::string::npos) named = true;
                CHECK(h.session.currentMapForTest() == ghostMap && h.session.ghostForTest(),
                      "the Deadmines door refuses a ghost whose body is in the Core");
                CHECK(named, "refused with the ghost-form message");
            }
            // a stale encounter slot with nobody inside does not lock the raid
            w.instData_[409][0] = 1;
            trigger(brdIn);
            CHECK(h.session.currentMapForTest() == 409 && p->alive(),
                  "back in with a stale encounter slot and nobody fighting inside (map %u)", h.session.currentMapForTest());
            w.instData_.erase(409);
            if (gyId) { if (hadGy) mut.safeLocs[gyId] = oldGy; else mut.safeLocs.erase(gyId); }
        }
    }

    {   // 13b / 13c: an object's gossip menu, and a point of interest an option names (SMSG_GOSSIP_POI)
        printf("\n== Object gossip and map POIs ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_gpoi.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Asker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_gpoi.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1000);
        Entity* p = w.player();
        CHECK(!data.pois.empty() && !data.gossipPoi.empty(), "the pack carries points of interest (%zu) and the options naming them (%zu)", data.pois.size(), data.gossipPoi.size());
        std::vector<std::pair<uint16_t, Bytes>> got;
        h.session.setSink([&](uint16_t op, const Bytes& b) { got.push_back({op, b}); h.gs.handle(op, b, h.now); });
        Entity* npc = data.creature(620) ? w.summonCreature(620, p->x + 2, p->y, p->z, 0, 600000, h.now) : nullptr;
        bool poiSeen = false; std::string poiName;
        int tried = 0;
        for (const auto& [key, poi] : data.gossipPoi) {
            if (!npc || poiSeen || tried >= 60) break;
            const uint32_t menu = (uint32_t)(key >> 32);
            auto mo = data.gossipOptions.find(menu);
            if (mo == data.gossipOptions.end()) continue;
            bool plain = false;
            for (const GossipOptionDef& o : mo->second) if (o.id == (uint32_t)key && o.optionId == 1 && !o.condition) { plain = true; npc->npcFlags |= o.npcFlag; }
            if (!plain) continue;
            ++tried;
            for (uint32_t idx = 0; idx < 15 && !poiSeen; ++idx) {
                h.session.dbGossipSendForTest(npc->guid, *npc, menu, h.now);
                got.clear();
                if (!h.session.dbGossipSelectForTest(npc->guid, *npc, idx, h.now)) break;
                h.run(50);
                for (const auto& pk : got) if (pk.first == 0x224) { poiSeen = true; poiName.assign((const char*)pk.second.data() + 20, pk.second.size() > 21 ? pk.second.size() - 21 : 0); }
            }
        }
        CHECK(poiSeen, "choosing an option that names a point of interest sends SMSG_GOSSIP_POI (%s)", poiName.c_str());
        CHECK(h.gs.gossipPoi.set && h.gs.gossipPoi.name == poiName, "and the client keeps it (%s)", h.gs.gossipPoi.name.c_str());
        // an object's menu: a goober or questgiver object whose menu has a plain gossip option
        uint32_t goEntry = 0, goMenu = 0;
        for (const GoTemplate& t : data.goTemplates) {
            const uint32_t m = t.type == 10 ? t.data[19] : t.type == 2 ? t.data[3] : 0;
            auto mo = data.gossipOptions.find(m);
            if (!m || mo == data.gossipOptions.end()) continue;
            for (const GossipOptionDef& o : mo->second) if (o.optionId == 1 && !o.condition) { goEntry = t.entry; goMenu = m; }
            if (goEntry) break;
        }
        CHECK(goEntry != 0, "an object with a gossip menu is in the pack (%u, menu %u)", goEntry, goMenu);
        if (goEntry) {
            Entity* go = w.summonObject(goEntry, p->x + 1.0f, p->y, p->z, 0, 600000, h.now);
            got.clear();
            const bool sent = go && h.session.goGossipSendForTest(go->guid, *go, goMenu, h.now);
            h.run(50);
            bool menuSeen = false;
            for (const auto& pk : got) menuSeen = menuSeen || pk.first == 0x17D;
            CHECK(sent && menuSeen, "using it opens its gossip window");
            got.clear();
            CHECK(go && h.session.goGossipSelectForTest(go->guid, *go, 0, h.now), "and its option can be chosen");
        }
    }

    {   // 13a: an NPC stops while a player talks to it (Creature::PauseOutOfCombatMovement, 180 s)
        printf("\n== NPCs pause while you talk ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_pause.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Talker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_pause.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1000);
        Entity* p = w.player();
        Entity* c = data.creature(620) ? w.summonCreature(620, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        h.run(300);
        CHECK(c != nullptr, "an NPC is there");
        if (c) {
            const uint64_t g = c->guid;
            w.pauseOutOfCombatMovement(*c, h.now);
            auto it = w.brains_.find(g);
            CHECK(it != w.brains_.end() && it->second.talkPauseUntil == h.now + 180000u, "its movement is paused for 180 s");
            c->victim = p->guid;
            if (it != w.brains_.end()) it->second.talkPauseUntil = 0;
            w.pauseOutOfCombatMovement(*c, h.now);
            CHECK(it != w.brains_.end() && it->second.talkPauseUntil == 0, "in combat it is not paused");
            c->victim = 0;
        }
    }

    {   // 12b: a chair seats the player at its nearest slot (GameObject::Use, GAMEOBJECT_TYPE_CHAIR)
        printf("\n== Chairs ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_chair.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sitter"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_chair.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1000);
        WorldData& md = const_cast<WorldData&>(data);
        GoTemplate t; t.entry = 990701; t.type = 7; t.displayId = 1; t.name = "bench"; t.size = 1.0f; t.data[0] = 2; t.data[1] = 1;
        md.goIndex[t.entry] = (uint32_t)md.goTemplates.size(); md.goTemplates.push_back(t);
        Entity* p = w.player();
        Entity* bench = w.summonObject(990701, p->x + 1.0f, p->y, p->z, 0, 600000, h.now);
        CHECK(bench && bench->goType == 7, "a two-seat bench is placed");
        if (bench) {
            p->y = bench->y + 0.4f;   // nearer the slot at +0.5
            CHECK(w.useGameObject(*bench, h.now) == World::GoNothing, "using it is accepted");
            CHECK(p->standState == 5, "the player sits on a chair of medium height (state %u)", (unsigned)p->standState);
            CHECK(std::fabs(p->y - (bench->y + 0.5f)) < 0.02f && std::fabs(p->x - bench->x) < 0.02f, "on the nearest slot (%.2f, %.2f of %.2f, %.2f)", p->y, p->x, bench->y + 0.5f, bench->x);
            w.setStandState(*p, 0);
            p->x = bench->x + 10.0f;
            w.useGameObject(*bench, h.now);
            CHECK(p->standState == 0, "out of reach it does nothing");
        }
    }

    {   // 12a: used objects (a respawn timer, a pool draw) survive logout (save v47); instances reset, as upstream
        printf("\n== Used objects survive save/load ==\n");
        removeSave("/tmp/w3d_offline_spells/gaps_gostate.w3d");
        uint32_t idx = 0xFFFFFFFFu, poolIdx = 0xFFFFFFFFu;
        {
            GAP_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Gatherer"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_gostate.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(1500);
            const uint32_t cm = w.currentMap();
            for (uint32_t i = 0; i < (uint32_t)data.goSpawns.size() && idx == 0xFFFFFFFFu; ++i) {
                const GoSpawn& sp = data.goSpawns[i];
                if (!sp.pool && (sp.map == 0xFFFF ? data.mapId : sp.map) == cm && !data.isInstance(cm)) idx = i;
            }
            CHECK(idx != 0xFFFFFFFFu, "an open-world object spawn exists (%u)", idx);
            if (idx == 0xFFFFFFFFu) return 1;
            w.goRespawnAt_[idx] = w.now_ + 600000u;   // used 10 minutes of respawn ago... still 10 minutes to go
            std::string serr;
            CHECK(h.session.save(&serr), "the session saves (%s)", serr.c_str());
        }
        {
            auto sd = std::make_unique<OfflineSaveData>();
            std::string serr;
            const bool loaded = loadOffline("/tmp/w3d_offline_spells/gaps_gostate.w3d", *sd, serr);
            bool found = false; uint32_t exp = 0;
            for (const SavedGoState& g : sd->goState) if (g.spawn == idx) { found = true; exp = g.expireUnix; }
            const int64_t left = (int64_t)exp - (int64_t)std::time(nullptr);
            CHECK(loaded && found && left > 500 && left < 700, "the save holds the object's respawn, due in about 10 minutes (%lld s)", (long long)left);
            auto back = std::make_unique<OfflineSaveData>();
            const bool rt = loaded && saveOffline("/tmp/w3d_offline_spells/gaps_gostate_rt.w3d", *sd, serr) &&
                            loadOffline("/tmp/w3d_offline_spells/gaps_gostate_rt.w3d", *back, serr);
            CHECK(rt && back->goState.size() == sd->goState.size(), "and it survives a save/load round-trip");
            auto fresh = std::make_unique<OfflineSaveData>();
            CHECK(fresh->goState.empty(), "an older save reads empty: every object fresh");
        }
        {
            GAP_HARNESS(h); h.party = false;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_gostate.w3d", err)) { printf("restart: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(1500);
            CHECK(idx < w.goRespawnAt_.size() && w.goRespawnAt_[idx] > w.now_ + 500000u && w.goRespawnAt_[idx] < w.now_ + 700000u,
                  "after logging back in the object is still waiting to respawn (%u ms left)", idx < w.goRespawnAt_.size() && w.goRespawnAt_[idx] > w.now_ ? w.goRespawnAt_[idx] - w.now_ : 0u);
        }
        {   // an instance's objects are not saved
            GAP_HARNESS(h); h.party = false;
            if (!h.start(data, "/tmp/w3d_offline_spells/gaps_gostate.w3d", err)) { printf("restart: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(500);
            uint32_t inst = 0xFFFFFFFFu;
            for (uint32_t i = 0; i < (uint32_t)data.goSpawns.size(); ++i) {
                const uint16_t m = data.goSpawns[i].map;
                if (m != 0xFFFF && data.isInstance(m)) { inst = i; break; }
            }
            if (inst != 0xFFFFFFFFu) {
                w.goRespawnAt_[inst] = w.now_ + 600000u;
                bool in = false;
                for (const SavedGoState& g : w.savedGoState((int64_t)std::time(nullptr))) in = in || g.spawn == inst;
                CHECK(!in, "an instance object's respawn is not saved");
            }
        }
    }

    printf(fails ? "\nGAPS TEST: %d FAILED\n" : "\nGAPS TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
