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
        remove("/tmp/w3d_offline_spells/gaps_chicken.w3d");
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
                w.forceQuestCompleteForTest(3861);
                w.receiveEmote(*p, 21, cg, h.now);
                CHECK((c->npcFlags & 2u) && c->faction == 35, "a /cheer with the quest complete opens it at once");
            }
        }
    }
    {   // creature weapons: creature_equip_template (CEQP), the spawn's override, SET_EQUIPMENT (script command 19)
        printf("\n== Creature weapons ==\n");
        remove("/tmp/w3d_offline_spells/gaps_equip.w3d");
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
        remove("/tmp/w3d_offline_spells/gaps_groups.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Grouper"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_groups.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        Entity* a = w.summonCreature(68, p->x + 30, p->y, p->z, 0, 600000, h.now);
        Entity* b = w.summonCreature(68, p->x + 34, p->y + 3, p->z, 0, 600000, h.now);
        if (a && b) {
            CHECK(!w.groupLeaderOf(*a) && !w.groupLeaderOf(*b), "two summoned guards are in no group");
            ScriptStep st; st.command = 78; st.x = 3; st.o = 3.14159265f;
            w.aiCommandForTest(st, a, b, h.now);
            CHECK(w.groupLeaderOf(*a) == b->guid && w.groupLeaderOf(*b) == b->guid, "JOIN_CREATURE_GROUP makes the target the leader");
            CHECK(w.groupMembersOf(*b).size() == 2, "the group has two members");
            w.setPosition(*b, p->x + 50, p->y + 10, p->z, 0);
            h.run(8000);
            const float d = std::hypot(a->x - (b->x - 3), a->y - b->y);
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
        ScriptStep pv; pv.command = 86; pv.datalong[0] = 1;
        w.aiCommandForTest(pv, p, nullptr, h.now); h.run(200);
        const WorldObject* po = h.gs.objects.find(p->guid);
        CHECK((p->unitFlags & 0x1000u) && po && (po->field(UF::UNIT_FLAGS) & 0x1000u), "SET_PVP flags the player for PvP (client too)");
        pv.datalong[0] = 0; w.aiCommandForTest(pv, p, nullptr, h.now); h.run(200);
        CHECK(!(p->unitFlags & 0x1000u), "and off again");
    }
    {   // stealth: Unit::CanDetectStealthOf (detection range, the alert band 5 yd past it, from behind 9 yd less)
        printf("\n== Stealth detection and alerts ==\n");
        remove("/tmp/w3d_offline_spells/gaps_stealth.w3d");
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
        remove("/tmp/w3d_offline_spells/gaps_scripts.w3d");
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
    printf(fails ? "\nGAPS TEST: %d FAILED\n" : "\nGAPS TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
